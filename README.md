# xboxgames-online

online play for og xbox games that never had it, or only had system link. one library, one relay, every game plugs into the same thing

the idea: somebody decomps a game, we bolt this on, two xboxes on two different couches play the campaign together. first one in is [timesplitters future perfect story co-op](https://github.com/JizzyRivers/timesplitters-dx) (built on [nrgst183s decomp](https://github.com/nrgst183/timesplitters-fp-xbox-decomp), go star it), whole first level played on a real xbox with an xemu on the other end, 41,603 updates, zero drift

## whats in here

| folder | what it does |
|---|---|
| `client/` | the c library. room codes, encryption, direct connection, relay fallback, lockstep |
| `client/link.c` | link an xbox to an xboxhomebrew.store account once, every game uses it |
| `client/social.c` | friends, invites, whos playin what, records n achievements, messages n game nights, thru that same account |
| `game/` | same library squished into one file for the xbox sdk's own ancient compiler, plus the xbox socket stuff n direct play |
| `server/` | the relay. one node file, no npm install, no dependencies |
| `test/` | real clients beating on real servers over a bad network. runs on every push |

- [ROADMAP.md](ROADMAP.md) **every game we wanna do, grab one**
- [xbhs-social](https://github.com/JizzyRivers/xbhs-social) the server behind friends, records n achievements, n [its open api](https://github.com/JizzyRivers/xbhs-social/blob/main/docs/API.md) if u wanna build somethin on it
- [GAMES.md](GAMES.md) which games are in, n how to add urs
- [SELF-HOSTING.md](SELF-HOSTING.md) run ur own relay, its like 2 commands
- [INTEGRATING.md](INTEGRATING.md) the boring exact version for whoever is wiring it into a game
- [LINKING.md](LINKING.md) link an xbox to an account, so custom maps n such are urs
- [PROTOCOL.md](PROTOCOL.md) every byte on the wire, n what it does n dont protect

**makin a homebrew game?** [harbor-starter](https://github.com/JizzyRivers/harbor-starter) is a whole example game w all of this in it, n how to get 1,000 gamerscore for urs

## how two xboxes find each other

1. **thru a relay** (default is `play.xboxhomebrew.store`). host gets a code like `ABCD-EFGH-JKLM`, friend types it in. the relay introduces them, they talk straight to each other if the routers let em. if not the relay passes the packets along
2. **thru ur own relay**. same thing, ur box
3. **direct play**. no server at all, the xbox that hosts answers for its own room. friend types the ip n the code. best one for the same house

its all sealed end to end. the relay cant read ur game or mess with it, it only sees who is talkin to who. half the code never even leaves the consoles

## try it

```
node server/server.js                     the relay, udp 7475
node server/check.js                      is the public one up?
node --test test/*.test.js                the tests, needs linux, gcc n python 3
```

## what dont work / heads up

- lockstep n direct play are for **2 players**. rooms take up to 4. [gauntlet dx](https://github.com/JizzyRivers/gauntlet-dx) plays w 4 but its lockstep is its own (`src/gd_lock.c`), it aint in here yet
- both xboxes need the exact same build of the game
- its not anti cheat. whoever has the code is trusted, so give it to friends n not the internet
- needs a modded xbox or xemu, this aint xbox live n it dont talk to insignia

## licence

bsd 2 clause or cc0, take ur pick. the crypto is [monocypher](https://monocypher.org), its licence is in `client/monocypher/`. no game code, no sdk code, no isos in here, n keep it that way
