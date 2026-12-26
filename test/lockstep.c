/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

LOCKSTEP.C: two pretend games in lockstep through a real server and a bad
network. lockstep <server port> <scenario>; exits 0 if it went right. */

#include "../client/platform_posix.h"
#include "../client/lockstep.h"

#include <stdio.h>
#include <stdlib.h>

#define PAD 9
#define CHECK(what) do { if (!(what)) { fprintf(stderr, "failed: %s (line %d)\n", #what, __LINE__); exit(1); } } while (0)

typedef struct game
{
	posix_net socket;
	netplay net;
	np_config config;
	np_lockstep lock;
	int ready, joined, left, playing;
	uint32_t state, updates, loaded_at, pressed;   /* the pretend game */
	uint32_t history[4000];
} game;

static game games[2];
static uint32_t work[NP_WORK_SIZE / 4];
static int drop_percent, late;
static uint16_t server_port;

/* packets lost, and some held back and sent after later ones */
static void bad_send(void *user, const np_address *to, const void *data, int size)
{
	static struct { np_address to; int size; void *user; uint8_t data[1500]; } held;

	if (rand() % 100 < drop_percent)
		return;
	if (late && !held.size && rand() % 5 == 0)
	{
		held.to = *to; held.size = size; held.user = user;
		memcpy(held.data, data, (size_t)size);
		return;
	}
	posix_send(user, to, data, size);
	if (held.size && rand() % 3 == 0)
	{
		posix_send(held.user, &held.to, held.data, held.size);
		held.size = 0;
	}
}

static uint32_t mix(uint32_t state, const uint8_t *bytes, int size)
{
	while (size--)
		state = (state ^ *bytes++) * 16777619u + 1;
	return state;
}

static void frame(game *g, int break_at)
{
	np_event event;
	uint8_t pads[2][NP_LOCKSTEP_INPUT], pad[PAD];
	int index;

	while (np_poll(&g->net, &event))
	{
		if (event.type == NP_EVENT_READY) g->ready = 1;
		else if (event.type == NP_EVENT_PEER_JOINED) g->joined = 1;
		else if (event.type == NP_EVENT_PEER_LEFT) g->left = 1;
		else if (event.type == NP_EVENT_MESSAGE) CHECK(np_lockstep_receive(&g->lock, &event));
	}
	if (!g->playing || posix_milliseconds(NULL) < g->loaded_at)
		return;
	for (index = 0; index < PAD; index++)
		pad[index] = (uint8_t)rand();
	np_lockstep_input(&g->lock, pad);
	if (np_lockstep_step(&g->lock, pads))
	{
		g->state = mix(g->state, pads[0], PAD);
		g->state = mix(g->state, pads[1], PAD);
		if (break_at && g->updates == (uint32_t)break_at)
			g->state++;
		g->history[g->updates++ % 4000] = g->state;
		np_lockstep_check(&g->lock, g->state);
	}
	np_lockstep_send(&g->lock);
}

static void run(int milliseconds, int break_at)
{
	uint32_t end = posix_milliseconds(NULL) + (uint32_t)milliseconds;

	while ((int32_t)(end - posix_milliseconds(NULL)) > 0)
	{
		frame(&games[0], 0);
		frame(&games[1], break_at);
		usleep(3000);
	}
}

/* a level: both start it, the second loads for longer */
static void level(uint32_t round, int load, int delay0, int delay1)
{
	int index;

	for (index = 0; index < 2; index++)
	{
		game *g = &games[index];

		CHECK(np_lockstep_start(&g->lock, &g->net, 1 - index, PAD, index ? delay1 : delay0, round));
		g->state = 12345 + round;
		g->updates = 0;
		g->loaded_at = posix_milliseconds(NULL) + (uint32_t)(index ? load : 0);
		g->playing = 1;
	}
}

static uint32_t compare(void)
{
	uint32_t least = games[0].updates < games[1].updates ? games[0].updates : games[1].updates, index;
	uint32_t most = games[0].updates + games[1].updates - least;

	CHECK(least < 4000 && most - least <= NP_LOCKSTEP_DELAY + 1);
	for (index = 0; index < least; index++)
		CHECK(games[0].history[index] == games[1].history[index]);
	return least;
}

int main(int argc, char **argv)
{
	static const uint8_t home[4] = { 127, 0, 0, 1 };
	const char *scenario = argc > 2 ? argv[2] : "clean";
	char code[NP_CODE_SIZE];
	uint32_t done;
	int index;

	server_port = (uint16_t)atoi(argc > 1 ? argv[1] : "7475");
	srand(3);
	CHECK(np_lockstep_delay(10, 16) >= 2 && np_lockstep_delay(200, 16) <= 10 && np_lockstep_delay(9000, 16) == NP_LOCKSTEP_DELAY);
	for (index = 0; index < 2; index++)
	{
		game *g = &games[index];

		CHECK(posix_open(&g->socket, &g->config.platform));
		g->config.platform.send = bad_send;
		memcpy(g->config.server.ip, home, 4);
		g->config.server.port = server_port;
		posix_local(&g->socket, &g->config);
		g->config.title = g->config.build = 1;
		g->config.players = 2;
	}
	CHECK(np_host(&games[0].net, &games[0].config, work, code));
	for (index = 0; index < 400 && !games[0].ready; index++) run(10, 0);
	CHECK(np_join(&games[1].net, &games[1].config, work, code));
	for (index = 0; index < 400 && !(games[0].joined && games[1].joined); index++) run(10, 0);
	CHECK(games[0].joined && games[1].joined);

	if (!strcmp(scenario, "bad-network")) { drop_percent = 25; late = 1; }
	if (!strcmp(scenario, "desync"))
	{
		level(1, 0, 3, 3);
		run(3000, 200);
		CHECK(games[0].lock.desynced && games[1].lock.desynced);
		printf("found at %u and %u\n", games[0].lock.desync_tick, games[1].lock.desync_tick);
		/* the very update, or, as only the newest is sent, one soon after */
		CHECK(games[0].lock.desync_tick >= 200 && games[0].lock.desync_tick < 210);
		CHECK(games[1].lock.desync_tick >= 200 && games[1].lock.desync_tick < 210);
	}
	else
	{
		level(1, 700, 3, 5);
		run(500, 0);
		/* it waits for the one still loading, past what the delay covers */
		CHECK(games[0].updates == 0 && games[1].updates == 0);
		run(4000, 0);
		done = compare();
		CHECK(done > 300 && !games[0].lock.desynced && !games[1].lock.desynced);
		/* another level, while the last one's packets are still about */
		level(2, 300, 5, 2);
		run(3000, 0);
		printf("%u updates, then %u\n", done, compare());
		CHECK(compare() > 200 && !games[0].lock.desynced && !games[1].lock.desynced);
	}
	CHECK(!games[0].left && !games[1].left);
	printf("ok\n");
	return 0;
}
