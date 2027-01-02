# Adding netplay to a recompiled game

Add `client/netplay.c`, `client/netplay.h` and `client/monocypher/` to the
build. For the default four players a `netplay` struct is about 100 KB; compile
with `NP_MAX_PEERS=1` for two-player co-op to cut that to about a third.
Joining and hosting also need 1 MB for a moment (`NP_WORK_SIZE`).

## The platform

Four functions (`np_platform`). `client/platform_nxdk.h` is the Xbox's with nxdk,
`client/platform_posix.h` Linux's, and `test/xbox/main.c` a whole small program.

- `send`, `receive`: one non-blocking UDP socket. On XNet, start it with
  `XNET_STARTUP_BYPASS_SECURITY`, or it only talks to other secured Xboxes.
- `milliseconds`: `GetTickCount`.
- `random`: `XNetRandom` with Microsoft's SDK. nxdk has nothing good enough
  (`rand_s` is the EEPROM and a timer), so its platform keeps a pool: call
  `nxdk_random_stir` with every button press. Never `rand`: the keys come from
  this.

Look up `play.xboxhomebrew.store` once and pass its address and port 7475 in
`np_config.server`. Fill in `np_config.local` too, or two consoles behind one
router may have to go through the relay.

## The game

```c
np_host(net, &config, work, code);       /* or np_join(net, &config, work, typed) */

/* every frame, paused or not */
while (np_poll(net, &event))
{
	switch (event.type)
	{
	case NP_EVENT_READY:       show(code); break;
	case NP_EVENT_PEER_JOINED: begin_co_op(event.peer); break;
	case NP_EVENT_PEER_LEFT:   end_co_op(event.peer); break;
	case NP_EVENT_MESSAGE:     receive(event.peer, event.data, event.size); break;
	case NP_EVENT_FAILED:      explain(event.error); break;
	}
}
```

Messages are at most 1024 bytes. Use reliable ones for what must arrive (level
loads, checkpoints, cutscene skips) and unreliable ones for what the next
packet replaces. A player who drops out has to join again with the code.

## A game linked into its original executable

`game/online_netplay.cpp` and `.h` are the whole library as one file for Visual
C++ 7.1: made by `game/make_source.py` (never edit them), every name at file
scope starts with `online_`, no statics inside functions, no `<stdint.h>`.
Compile it as C++ (`/TP`); what it exports is `extern "C"`. It needs `memcpy`,
`memset`, `memcmp` and the compiler's 64-bit helpers (`__allmul`, `__allshl`,
`__aullshr`, `__aullrem`: which ones depends on the compiler), and nothing else.

`game/online_net.c` is the connection, over the SDK's `xnet.lib`. Link that
library, not the game's own network code: the retail version cannot talk to
anything but Xboxes that share its keys. It adds about 57 KB of code, plus what
it allocates when started, which has not been measured. Never start both.

A game may not contain everything `xnet.lib` calls. TimeSplitters: Future
Perfect lacked `GetTickCount`, `SetLastError` and `WaitForMultipleObjectsEx`,
which had to be written; the kernel functions it needs were all there.

`game/online_host.c` is direct play, without a server, for two players: see its
header. `online_net_start` then takes port 7475 as its own, and a guest gives it
the host's address with an empty name.

`game/test/build.sh <code>` makes a program of just these, to try on a console.

## Which kind of co-op

**Lockstep**, when the campaign already has split-screen co-op. The game
already simulates two players, so each console runs all of it and only the
controllers' state is sent, a few ticks ahead. It needs very little bandwidth,
but both consoles must compute exactly the same thing: a fixed time step, the
same random seed, no game logic that depends on frame rate, disc timing or
uninitialized memory. Send a checksum of the game state every second from the
first day, or the first desync will take weeks to find. Put each tick's input
in an unreliable message along with the last several ticks' inputs.

**Host authority**, when the game cannot be made to repeat itself. The host
runs the game and sends what changed; the guest sends its controller and draws
what it is told. No determinism needed, but every kind of object needs its
state found in memory, packed and applied.

`client/lockstep.h` does the exchanging: the input of both players for each
update, resent until it has arrived, a wait when it has not, and checksums that
tell both consoles the first update they know differed. What it leaves to the
game:

- Agreeing on each start, with reliable messages: the level, settings, a random
  seed, and the `round` number, one more for every start or restart.
- Calling `np_poll` while loading. A console not heard from for 10 seconds is
  taken to have left.
- Only letting synchronized input change the game. Pause, too, is something a
  player presses, and has to go through `np_lockstep_step`.
- Ending a round. The other console may still need our last inputs to reach the
  same update, so keep calling `np_poll`, `np_lockstep_receive` and
  `np_lockstep_send` until `lock.taken >= lock.tick`, or until it has moved on
  to the next round or left. Only then start the next round or leave the room.
- What to do about a desync: reload the checkpoint on both, say.

Test lockstep first without a network: two copies of the game from the same
save, fed the same recorded input, comparing checksums.

## Friends, records and achievements

`client/social.c` (in `online_netplay.cpp` too) talks to xboxhomebrew.store with
the account the console is linked to: who is playing, friends, invites with a
room code, match results. `game/online_store.c` is its connection on an Xbox.

- The store must know the game. A homebrew game brings a `harbor.json` with its
  modes, maps, stats, boards and achievements when it is sent in: see
  https://xboxhomebrew.store/developers/. A patch for a game that was sold gets an
  entry in the server's `src/social/games.js`. The store works out records and
  achievements itself; the game only reports what happened.
- `online_store_start`, then `online_store_poll` often, from the thread that has
  the `online_net` calls. Both may run at once, they share the console's network.
  Stop the store before the game's own network code (System Link) starts.
- Nothing of it may reach the simulation of a lockstep game. Report a match once,
  on every console, with the same seed: two accounts that say the same make the
  result a sure one.
- A console that is not linked never opens a connection for this.

What people wear (an avatar with its frame, a color for the name, a title) comes
only to a game that says it can draw it:

- `social_faces` once after `social_start`, with room for as many pictures as are
  drawn at the same time and a few more, 2 KB each. Not from the stack, and all
  zero at first.
- `social_look_of` a name, `social_face_of` that look, each time it is drawn: the
  first time gives nothing, a moment later there is the picture. Draw a letter
  until then, and for those who have none.
- The picture is DXT1 in the Xbox's own order, 64 x 64: copy it into a texture
  and it is done. `social_face_draw` is for a game that draws with the CPU.
- What `social_face_of` gives is good only as long as the lock is held.

Messages and game nights come only to a game that says it can show them:

- `social_messages` once after `social_start` (`online_social_messages` after
  each `online_store_start`).
- `unread` is how many wait, `note` the newest of them. `SOCIAL_EVENT_NOTE`
  comes once for each, and again for those still unread when the game starts.
- `social_read` when the player has really seen one, not when it arrives: the
  friend sees "seen" on the website.
- `social_say` answers, with whatever the game has for typing: a keyboard on the
  screen, or a few ready lines. Friends only, 400 bytes at most, text in UTF-8.
  When a restart of the store comes just between sending and its answer, a
  message can arrive twice.
- A voice message is only its length here; the website plays it.
- `plan` has the game nights this player said yes to, from an hour before.
  `SOCIAL_EVENT_PLAN` comes when one is near, and when it starts.
- What people write has any letter there is: draw something for those the game's
  font does not have.

`test/social.test.js` needs the store's folder in `STORE`, and is left out without.

## A dedicated server

Whoever hosts runs the game; the netplay server only connects people. A game
that can be built to run on Linux without a screen can host rooms from a server
by using this same library as an ordinary player in slot 0. That is a job for
each game's port.

## Checking a relay

`node server/check.js <address> [port]` says whether one answers.
