# Netplay protocol, version 1

Everything is UDP over IPv4, integers are little-endian, and every packet
starts `'H' 'X' version type`. The server's side is `server/server.js`, the
console's `client/netplay.c`.

## How two consoles meet

1. The host makes a 12-character code, `ABCD-EFGH-JKLM`. The first four name
   the room. The other eight are the secret, and never leave the consoles.
2. Both consoles run the code through Argon2id (1 MB, 3 passes; salt: label,
   room, title ID). That gives a *join secret*, which stays on the console,
   and a *verifier*, which the server compares to let a joiner in.
3. Each sends `HELLO`, gets a cookie for its address, and sends `ENTER` with
   the cookie, the verifier and an X25519 public key made for this room.
4. The server sends each console the others' public keys and addresses
   (`STATE`), and again whenever a console says it is still there (`KEEP`,
   every 2 s). Nothing in the exchange needs acknowledging: it all repeats.
5. The consoles ping each other sealed, at the public address, at the LAN
   address if they are behind one router, and through the relay. A console also
   pings back to wherever a sealed ping came from, which finds the ports of
   routers that use another for each destination. The game can
   start as soon as any of them gets through, normally the relay first. When a
   ping's answer comes back over a direct path, traffic moves there; if that
   path goes quiet for 3 s, it moves back to the relay.

## Server packets

| Type | Name | From | After the 4-byte header |
|---|---|---|---|
| 1 | HELLO | console | nonce 8, padding to 64 bytes in all |
| 2 | CHALLENGE | server | nonce 8, cookie 16, the console's public IP 4, port 2 |
| 3 | ENTER | console | nonce 8, cookie 16, kind 1 (1 host, 2 join), flags 1 (1 relay only), title 4, build 4, room 4, verifier 16, public key 32, LAN IP 4, port 2, players 1 |
| 4 | ENTERED | server | nonce 8, slot 1, players 1, token 16 |
| 5 | ERROR | server | nonce 8, code 1 (`np_error`) |
| 6 | KEEP | console | cookie 16, token 16 |
| 7 | STATE | server | nonce 8, count 1, then for each: slot 1, zero 1, public key 32, public IP 4, port 2, LAN IP 4, port 2 |
| 8 | LEAVE | console | token 16 |
| 9 | RELAY | console | token 16, destination slot 1, sealed message |
| 10 | RELAYED | server | source slot 1, sealed message |
| 11 | DIRECT | console to console | sealed message |

## Sealed messages

`source slot 1, destination slot 1, counter 8, tag 16, ciphertext`:
XChaCha20-Poly1305, the first ten bytes authenticated too. The nonce is the
counter, padded with zeros. A console has one counter for all it sends in a
room, so no nonce repeats under a key.

The two keys of a pair, one for each direction, are BLAKE2b-512 of
`"hxnp1 keys", X25519 secret, join secret, lower slot's public key, higher
slot's, room, title`. The lower slot sends with the first half.

The plaintext is `kind 1, next reliable number expected 2, received beyond it
4 (bits)`, then by kind: 0 ping and 1 pong (time 4), 2 unreliable (data),
3 reliable (number 2, data), 4 acknowledgement, 5 bye.

## What this protects, and what it does not

- **The server and the network cannot read or change what is sent.** To get in
  the middle, a hostile server would have to guess the eight-character secret
  (40 bits, slowed by Argon2) before the consoles finish connecting.
- **Old packets are useless.** Each is taken once. A new key pair for every
  room means keys leaked later do not open recorded games. (A hostile server
  that forged enough fake players could make a console forget one that had
  left, and replay that player's packets.)
- **The server cannot be used to flood others.** Until an address proves it
  receives, it is sent less than it sent. Rooms, attempts and relayed bytes
  are limited.
- **Players who connect directly learn each other's IP address.** A host can
  set `relay_only` to prevent that, at the cost of some latency. The server
  always knows the addresses.
- **It is not anti-cheat.** Whoever has the code is trusted, and a modified
  console can send anything. A game must check every field it receives as it
  would a file off the internet: an overflow in its parser is code running on
  the other player's console.
