/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

LOCKSTEP.C: see lockstep.h.

One unreliable message, sent every frame: all the input the other console has
not said it has, so that a lost packet costs nothing but the time to the next.

  0xFF, round 4, next input wanted 4, checksum's update plus one 4 (0: none),
  checksum 4, first input's update 4, inputs 1, bytes in each 1, the inputs */

#include "lockstep.h"

#include <string.h>

enum
{
	LOCKSTEP_MARK = 0xFF,
	LOCKSTEP_HEADER = 23,
	LOCKSTEP_MASK = NP_LOCKSTEP_RING - 1
};

typedef char lockstep_ring_is_large_enough[NP_LOCKSTEP_RING > 2 * NP_LOCKSTEP_DELAY + 2 &&
	(NP_LOCKSTEP_RING & (NP_LOCKSTEP_RING - 1)) == 0 ? 1 : -1];
typedef char lockstep_message_fits[LOCKSTEP_HEADER + (NP_LOCKSTEP_DELAY + 1) * 2 * NP_LOCKSTEP_INPUT <= NP_MAX_MESSAGE ? 1 : -1];

static void lockstep_put(uint8_t *to, uint32_t value)
{
	to[0] = (uint8_t)value;
	to[1] = (uint8_t)(value >> 8);
	to[2] = (uint8_t)(value >> 16);
	to[3] = (uint8_t)(value >> 24);
}

static uint32_t lockstep_get(const uint8_t *from)
{
	return (uint32_t)from[0] | (uint32_t)from[1] << 8 | (uint32_t)from[2] << 16 | (uint32_t)from[3] << 24;
}

int np_lockstep_delay(uint32_t rtt, int milliseconds_per_update)
{
	/* one way, a little over for unevenness, and the frame it waits to be sent */
	int delay = (int)(rtt / 2 + 10) / milliseconds_per_update + 2;

	return delay > NP_LOCKSTEP_DELAY ? NP_LOCKSTEP_DELAY : delay;
}

int np_lockstep_start(np_lockstep *lock, netplay *net, int peer, int input_size, int delay, uint32_t round)
{
	if (input_size < 1 || input_size > NP_LOCKSTEP_INPUT || delay < 1 || delay > NP_LOCKSTEP_DELAY)
		return 0;
	memset(lock, 0, sizeof(*lock));
	lock->net = net;
	lock->peer = peer;
	lock->size = input_size;
	lock->delay = delay;
	lock->round = round;
	lock->given = (uint32_t)delay;
	return 1;
}

static void lockstep_compare(np_lockstep *lock, uint32_t tick)
{
	uint32_t at = tick & LOCKSTEP_MASK;

	if (tick >= lock->checked || lock->checked - tick > NP_LOCKSTEP_RING || lock->their_sum_ticks[at] != tick + 1)
		return;
	if (lock->our_sums[at] != lock->their_sums[at] && (!lock->desynced || tick < lock->desync_tick))
	{
		lock->desynced = 1;
		lock->desync_tick = tick;
	}
}

int np_lockstep_receive(np_lockstep *lock, const np_event *event)
{
	const uint8_t *data = event->data;
	uint32_t first, wanted, sum_tick, tick;
	int count, index;

	if (event->type != NP_EVENT_MESSAGE || event->reliable || event->size < 1 || data[0] != LOCKSTEP_MARK)
		return 0;
	if (event->size < LOCKSTEP_HEADER || event->peer != lock->peer || lockstep_get(data + 1) != lock->round ||
		data[22] != lock->size || event->size != LOCKSTEP_HEADER + data[21] * data[22])
		return 1;

	wanted = lockstep_get(data + 5);
	if (wanted > lock->taken && wanted <= lock->given)
		lock->taken = wanted;

	first = lockstep_get(data + 17);
	count = data[21];
	for (index = 0; index < count; index++)
	{
		tick = first + (uint32_t)index;
		/* only the next one, and never one that would write over input not
		used yet: a console that keeps the rules is not that far ahead */
		if (tick != lock->heard || tick - lock->tick >= NP_LOCKSTEP_RING)
			continue;
		memcpy(lock->theirs[tick & LOCKSTEP_MASK], data + LOCKSTEP_HEADER + index * lock->size, (size_t)lock->size);
		lock->heard++;
	}

	sum_tick = lockstep_get(data + 9);
	if (sum_tick)
	{
		lock->their_sums[(sum_tick - 1) & LOCKSTEP_MASK] = lockstep_get(data + 13);
		lock->their_sum_ticks[(sum_tick - 1) & LOCKSTEP_MASK] = sum_tick;
		lockstep_compare(lock, sum_tick - 1);
	}
	return 1;
}

void np_lockstep_input(np_lockstep *lock, const void *input)
{
	if (lock->given > lock->tick + (uint32_t)lock->delay)
		return;
	memcpy(lock->ours[lock->given & LOCKSTEP_MASK], input, (size_t)lock->size);
	lock->given++;
}

int np_lockstep_step(np_lockstep *lock, uint8_t inputs[2][NP_LOCKSTEP_INPUT])
{
	uint32_t at = lock->tick & LOCKSTEP_MASK;
	int us = np_slot(lock->net) < lock->peer ? 0 : 1;

	if (lock->tick >= lock->given || lock->tick >= lock->heard)
		return 0;
	memset(inputs, 0, 2 * NP_LOCKSTEP_INPUT);
	memcpy(inputs[us], lock->ours[at], (size_t)lock->size);
	memcpy(inputs[1 - us], lock->theirs[at], (size_t)lock->size);
	lock->tick++;
	return 1;
}

void np_lockstep_check(np_lockstep *lock, uint32_t checksum)
{
	uint32_t tick = lock->tick - 1;

	if (!lock->tick)
		return;
	lock->our_sums[tick & LOCKSTEP_MASK] = checksum;
	lock->checked = lock->tick;
	lockstep_compare(lock, tick);
}

void np_lockstep_send(np_lockstep *lock)
{
	uint8_t message[LOCKSTEP_HEADER + (NP_LOCKSTEP_DELAY + 1) * 2 * NP_LOCKSTEP_INPUT];
	uint32_t count = lock->given - lock->taken, index;

	message[0] = LOCKSTEP_MARK;
	lockstep_put(message + 1, lock->round);
	lockstep_put(message + 5, lock->heard);
	lockstep_put(message + 9, lock->checked);
	lockstep_put(message + 13, lock->checked ? lock->our_sums[(lock->checked - 1) & LOCKSTEP_MASK] : 0);
	lockstep_put(message + 17, lock->taken);
	if (count > (NP_LOCKSTEP_DELAY + 1) * 2)
		count = (NP_LOCKSTEP_DELAY + 1) * 2;
	message[21] = (uint8_t)count;
	message[22] = (uint8_t)lock->size;
	for (index = 0; index < count; index++)
	{
		memcpy(message + LOCKSTEP_HEADER + index * (uint32_t)lock->size,
			lock->ours[(lock->taken + index) & LOCKSTEP_MASK], (size_t)lock->size);
	}
	np_send(lock->net, lock->peer, 0, message, LOCKSTEP_HEADER + (int)count * lock->size);
}
