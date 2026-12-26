/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

LOCKSTEP.H

Two consoles running the same game from the same start, telling each other
only what their players press. An update runs when both players' input for it
is there, and not before; so both games stay the same as long as the game
itself is repeatable. Checksums say when it was not.

Each frame:

	while (np_poll(net, &event))
		if (!np_lockstep_receive(&lock, &event)) ...the game's own messages...
	np_lockstep_input(&lock, my_pad);        what is pressed now
	if (np_lockstep_step(&lock, pads))       both players' for this update
	{
		update(pads);
		np_lockstep_check(&lock, checksum_of_the_game());
	}
	np_lockstep_send(&lock);                 also while waiting, or loading
	draw();

What is pressed takes effect `delay` updates later, on both consoles, which is
the time it has to reach the other one. */

#ifndef NETPLAY_LOCKSTEP_H
#define NETPLAY_LOCKSTEP_H

#include "netplay.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NP_LOCKSTEP_INPUT 16     /* the most bytes of input per update */
#define NP_LOCKSTEP_DELAY 20     /* the most updates of delay */
#define NP_LOCKSTEP_RING 64      /* a power of two, over twice the delay */

typedef struct np_lockstep
{
	netplay *net;
	int peer, size, delay;
	uint32_t round;              /* which start: a level, a restart */
	uint32_t tick;               /* the next update */
	uint32_t given;              /* our input is in for every update below */
	uint32_t taken;              /* the peer has ours for every one below */
	uint32_t heard;              /* we have the peer's for every one below */
	uint32_t checked;            /* our checksums are in for every one below */
	int desynced;
	uint32_t desync_tick;        /* the first update that differed */
	uint8_t ours[NP_LOCKSTEP_RING][NP_LOCKSTEP_INPUT];
	uint8_t theirs[NP_LOCKSTEP_RING][NP_LOCKSTEP_INPUT];
	uint32_t our_sums[NP_LOCKSTEP_RING];
	uint32_t their_sums[NP_LOCKSTEP_RING];
	uint32_t their_sum_ticks[NP_LOCKSTEP_RING]; /* plus one; 0 for none */
} np_lockstep;

/* The delay that suits a connection. The two consoles' may differ. */
int np_lockstep_delay(uint32_t rtt, int milliseconds_per_update);

/* At every start both consoles make together (a level loaded, a checkpoint
restarted), with the same round, one more each time. Loading may take longer
on one: the other waits in np_lockstep_step. No input is all zeros, and that
is what both players press for the first `delay` updates. */
int np_lockstep_start(np_lockstep *lock, netplay *net, int peer, int input_size, int delay, uint32_t round);

/* Nonzero if the message was lockstep's own (they start with 0xFF). */
int np_lockstep_receive(np_lockstep *lock, const np_event *event);
/* Once a frame: ignored while enough is already given, so a console that waits
does not pile up input. */
void np_lockstep_input(np_lockstep *lock, const void *input);
/* Nonzero when the update can run: inputs[0] is the host's (slot 0). */
int np_lockstep_step(np_lockstep *lock, uint8_t inputs[2][NP_LOCKSTEP_INPUT]);
/* After each update that ran. */
void np_lockstep_check(np_lockstep *lock, uint32_t checksum);
void np_lockstep_send(np_lockstep *lock);

#ifdef __cplusplus
}
#endif
#endif
