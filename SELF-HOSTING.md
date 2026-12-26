# run ur own relay

`play.xboxhomebrew.store` is just one box running `server/server.js`. u can run the same thing. a 5 dollar vps does it, an old pc in the closet does it, a pi does it

it introduces the two xboxes n passes packets along when their routers wont let them talk straight. it never sees whats in the packets

## u need

- node 18 or newer. thats it, no npm install
- **udp** port 7475 open. udp, not tcp, everybody gets this one wrong
- the `server/` folder from here

## just run it

```
node server/server.js
```

it says `[netplay] listening on UDP 7475`. leave it open. then from another machine

```
node server/check.js ur.address
```

n it tells u if its up n how many ms away. do this one from **outside** ur house if friends are joinin from outside, from inside it proves nothin

## open the port

- **linux with ufw**: `sudo ufw allow 7475/udp`
- **windows**: powershell as admin, `New-NetFirewallRule -DisplayName "xbox relay" -Direction Inbound -Protocol UDP -LocalPort 7475 -Action Allow`
- **vps**: lots of em have a second firewall on their website, open udp 7475 there too
- **at home**: forward udp 7475 on the router to the pc thats runnin it. if ur isp has u behind cgnat that cant work, get a vps

## a name instead of an ip

make an `A` record like `play.ursite.com` pointin at the box. on cloudflare it has to be **dns only** (the grey cloud), the orange one dont carry udp

## keep it runnin on a linux box

from ur own pc, with ssh to a 64 bit intel / amd linux box that has systemd:

```
server/deploy/deploy.sh root@ur.server
```

it puts its own copy of node n the server in `/opt/homebrew-netplay`, makes a service called `homebrew-netplay`, starts it n checks it. run it again to update. restartin closes the open rooms, but games that already connected straight keep goin

- logs: `journalctl -u homebrew-netplay`
- settings: `systemctl edit homebrew-netplay` n put `Environment=` lines under `[Service]`
- not x64 (a pi)? put node on it urself n run `server.js` however u like

## settings

all environment variables, all optional

| name | what | normally |
|---|---|---|
| `NETPLAY_PORT` | the udp port | 7475 |
| `NETPLAY_HOST` | which address of the box it listens on | all of em |
| `NETPLAY_STATUS_PORT` | a little json page with room n player counts, only on the box itself. 0 is off | 7476 |
| `NETPLAY_TITLES` | path to a json file with the only games allowed, like `{ "45410066": "TimeSplitters: Future Perfect" }` | any game |

each xbox gets 64 kB a second thru the relay. lockstep co-op uses a tiny bit of that

## point the game at it

in the game its **online co-op > connection > own server**, type the address, both of u, once. port aint 7475? put it behind the address like `play.ursite.com:7480`. the xbox keyboard hides the `:` under symbols so a `,` works too

then host n join with a code like normal

## it dont work

- **check.js says no answer**: its not running, or udp 7475 aint open, or u opened tcp
- **check.js is fine but the game cant reach it**: look at the address on both consoles again
- **says relay n u wanted direct**: one of the routers is strict. it still works, just a bit slower. a relay close to both of u is the fix
- **the relay runs in the same house as one of the players**: outside friends will always go thru the relay, cuz it only knows that xbox by its home address. thats fine, the relay is right there anyway
- **somebody dropped n cant get back**: give it 12 seconds, then the relay lets go of their seat

## what the owner can see

ip addresses, which game, how much traffic. not the game itself n not the secret half of the code. still, only use a relay from somebody u trust with ur ip
