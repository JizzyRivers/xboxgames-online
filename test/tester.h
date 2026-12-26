/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

TESTER.H: what the Xbox test program and its Linux partner say to each other.
Each sends where its square is 30 times a second (unreliable) and how many
times A was pressed (reliable), and measures what arrives. */

#ifndef TESTER_H
#define TESTER_H

#include "../client/netplay.h"

#include <string.h>

#define TESTER_SERVER "play.xboxhomebrew.store"
#define TESTER_PORT 7475
#define TESTER_TITLE 0x48584E50 /* "HXNP" */
#define TESTER_BUILD 1
#define TESTER_SEND_MS 33
#define TESTER_SQUARE_SIZE 48   /* bytes: about what lockstep co-op sends */

typedef struct tester_peer
{
	int here;
	int x, y;                /* 0..1000 */
	uint32_t received, last; /* square updates: how many, the newest's number */
	uint32_t presses, bad;   /* its presses of A; messages that made no sense */
	uint32_t owed, told;     /* ours that it is to hear of, and has been sent */
	uint32_t window_at, window_first, window_received;
	int loss;                /* percent, over the last two seconds */
} tester_peer;

typedef struct tester
{
	int x, y;
	uint32_t number, sent_at, presses;
	int ready, failed;
	tester_peer peers[NP_MAX_PEERS + 1];
} tester;

static const char *tester_error(int error)
{
	switch (error)
	{
	case NP_ERROR_VERSION: return "this test program is too old for the server";
	case NP_ERROR_BAD_CODE: return "no room with that code";
	case NP_ERROR_FULL: return "that room is full";
	case NP_ERROR_BUSY: return "too many tries: wait a minute";
	case NP_ERROR_ROOM_TAKEN: return "code already in use: host again";
	case NP_ERROR_TITLE: return "that room is another game's";
	case NP_ERROR_BUILD: return "the other console has another version";
	case NP_ERROR_GONE: return "lost the server (direct peers carry on)";
	case NP_ERROR_NO_SERVER: return "the server does not answer";
	}
	return "something went wrong";
}

static void tester_put(uint8_t *to, uint32_t value)
{
	to[0] = (uint8_t)value;
	to[1] = (uint8_t)(value >> 8);
	to[2] = (uint8_t)(value >> 16);
	to[3] = (uint8_t)(value >> 24);
}

static uint32_t tester_get(const uint8_t *from)
{
	return (uint32_t)from[0] | (uint32_t)from[1] << 8 | (uint32_t)from[2] << 16 | (uint32_t)from[3] << 24;
}

static void tester_message(tester_peer *peer, const np_event *event, uint32_t now)
{
	if (event->reliable && event->size == 5 && event->data[0] == 'A')
	{
		/* in order and once each, or the library is broken */
		if (tester_get(event->data + 1) != peer->presses + 1)
			peer->bad++;
		peer->presses = tester_get(event->data + 1);
	}
	else if (!event->reliable && event->size == TESTER_SQUARE_SIZE && event->data[0] == 'S')
	{
		uint32_t number = tester_get(event->data + 1);
		int x = (int)(tester_get(event->data + 5) & 0xffff), y = (int)(tester_get(event->data + 5) >> 16);

		if (x > 1000 || y > 1000)
		{
			peer->bad++;
			return;
		}
		if (!peer->received++)
		{
			peer->last = peer->window_first = number;
			peer->window_at = now;
		}
		peer->window_received++;
		if ((int32_t)(number - peer->last) >= 0)
		{
			peer->last = number;
			peer->x = x;
			peer->y = y;
		}
	}
	else
		peer->bad++;
}

static void tester_press(tester *test)
{
	int slot;

	test->presses++;
	for (slot = 0; slot <= NP_MAX_PEERS; slot++)
	{
		if (test->peers[slot].here)
			test->peers[slot].owed++;
	}
}

/* Once a frame. */
static void tester_run(tester *test, netplay *net, uint32_t now)
{
	uint8_t message[TESTER_SQUARE_SIZE];
	np_event event;
	int slot;

	while (np_poll(net, &event))
	{
		tester_peer *peer = event.peer >= 0 && event.peer <= NP_MAX_PEERS ? &test->peers[event.peer] : &test->peers[0];

		switch (event.type)
		{
		case NP_EVENT_READY: test->ready = 1; break;
		case NP_EVENT_FAILED: test->failed = event.error; break;
		case NP_EVENT_PEER_JOINED:
			memset(peer, 0, sizeof(*peer));
			peer->here = 1;
			break;
		case NP_EVENT_PEER_LEFT: peer->here = 0; break;
		case NP_EVENT_MESSAGE: tester_message(peer, &event, now); break;
		default: break;
		}
	}

	for (slot = 0; slot <= NP_MAX_PEERS; slot++)
	{
		tester_peer *peer = &test->peers[slot];

		if (peer->here && peer->received && now - peer->window_at >= 2000)
		{
			uint32_t expected = peer->last - peer->window_first;

			peer->loss = !expected ? 100 : peer->window_received >= expected ? 0 :
				(int)((expected - peer->window_received) * 100 / expected);
			peer->window_first = peer->last;
			peer->window_received = 0;
			peer->window_at = now;
		}
	}

	for (slot = 0; slot <= NP_MAX_PEERS; slot++)
	{
		tester_peer *peer = &test->peers[slot];

		while (peer->here && peer->told < peer->owed)
		{
			message[0] = 'A';
			tester_put(message + 1, peer->told + 1);
			if (!np_send(net, slot, 1, message, 5))
				break;
			peer->told++;
		}
	}

	if (now - test->sent_at < TESTER_SEND_MS)
		return;
	test->sent_at = now;
	memset(message, 0, sizeof(message));
	message[0] = 'S';
	tester_put(message + 1, ++test->number);
	tester_put(message + 5, (uint32_t)test->x | (uint32_t)test->y << 16);
	for (slot = 0; slot <= NP_MAX_PEERS; slot++)
	{
		if (test->peers[slot].here)
			np_send(net, slot, 0, message, sizeof(message));
	}
}

#endif
