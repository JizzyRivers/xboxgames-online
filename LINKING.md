# linkin an xbox to an account

one link per xbox, every game on it uses the same one. after that wat the console sends in (custom maps n such) is under ur name on xboxhomebrew.store

## wat the player does

1. pick **link this xbox** in proteus, or in a game that has it. it shows 6 letters
2. go to [xboxhomebrew.store/account](https://xboxhomebrew.store/account/) on a phone or pc, sign in, type em
3. the xbox says ur name. done, for every game

## wat a game does

- read `E:\XboxHomebrew\link.txt` (`link_read`). no file = not linked, thats fine, everything still works
- sign wat u send w `link_sign`, put the `id` n the signature next to it. which headers is up to the thing ur sending to, for timesplitters maps its `X-Tsfp-Key` n `X-Tsfp-Sign`
- the store says `account` 401? it got unlinked on the website. tell em, dont delete the file on ur own

wanna have the linkin itself in ur game too? `link_ask` > POST > `link_answer` > show `code` > GET every 3 secs > `link_poll` > `link_write`. proteus does exactly that, `src/linking.c`

## the xbox's name

every xbox can have a name, the one u typed in for system link. its in `E:\UDATA\NICKNAME.XBN`: 50 times a title id (4 bytes) + 32 utf-16 letters, last used one first, 3400 bytes. `link_name` reads it, send that w `link_ask` so ppl can tell their consoles apart on the website. no file = it never got a name

## the file

```
key=PFNY766L9Q2GVDZGJXHJ
user=JizzyRivers
```

first 4 letters name the console, the other 16 are the secret. so dont hand that file out. unlinkin on the website kills it

## on the wire

plain http cause the xbox cant do https. so no secret ever goes over it. text, tab separated, `\n` at the end

| | |
|---|---|
| `POST /api/link/v1/start` | body: console public key (x25519, 64 hex) TAB a name. answer: `code` TAB 6 letters TAB ticket TAB seal |
| `GET /api/link/v1/poll/TICKET` | `waiting`, or `linked` TAB id TAB user TAB seal |
| `GET /api/link/v1/key` | the stores public key. get it once over https n build it in, never ask for it from the console |

```
k      = BLAKE2b-512( "xbhs link\n" + X25519(own secret, their public) + console public + store public )
secret = first 16 bytes of k, low 5 bits of each is a letter of 23456789ABCDEFGHJKLMNPQRSTUVWXYZ
seal   = first 32 bytes of BLAKE2b-512( "xbhs seal\n" + bytes 32..63 of k + the line without its seal ), hex
sign   = first 32 bytes of BLAKE2b-512( what + "\n" + secret + "\n" + sha256 of the thing in hex ), hex
```

the seal is why somebody in the middle cant show ur xbox a code of their own: only the real store can make it, cause its public key is built in. a code is good for 10 mins n once.

errors: a status n `error` TAB word TAB message. `code` 404 it ran out · `slow` 429 · `full` 503 · `key` 400

wat it dont do: if somebody talks u into typin THEIR code, their xbox is linked as u. only type a code u see on ur own tv
