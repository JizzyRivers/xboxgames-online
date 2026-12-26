/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

ONLINE_HOST.C: see online_host.h. The packets are those of ../PROTOCOL.md. What
the library here sends to "the server" is answered at once and waits in
online_host_queue; the guest's library takes this console for its server. C89. */
#include <string.h>
#include "online_host.h"

enum { HELLO = 1, CHALLENGE, ENTER, ENTERED, PROBLEM, KEEP, STATE, LEAVE, RELAY, RELAYED };
#define COOKIES 8
#define QUEUE 6
#define SILENCE 12000                           /* ms: longer than the 10 s after which the library gives up */
#define WRONG 30                                /* wrong codes a minute, from everybody together */

typedef struct Member { int used; np_address from; uint8_t nonce[8], token[16], key[32]; uint32_t seen; } Member;

static struct { np_address from; uint8_t cookie[16]; } online_host_cookies[COOKIES] = { 0 };
static struct { int size; uint8_t data[1500]; } online_host_queue[QUEUE] = { 0 };
static np_platform online_host_platform = { 0 };  /* the real one */
static uint8_t online_host_relayed[1500] = { 0 };
static Member online_host_members[2] = { 0 };        /* the host, the guest */
static struct { int first, count, cookie, wrong; uint32_t since; uint8_t room[4], verifier[16], title[4], build[4]; } online_host_room = { 0 };

static np_address self(void)
{
	np_address a;

	a.ip[0] = 127;
	a.ip[1] = a.ip[2] = 0;
	a.ip[3] = 1;
	a.port = ONLINE_HOST_PORT;
	return a;
}

static uint32_t now_of(void) { return online_host_platform.milliseconds(online_host_platform.user); }

static int same(const np_address *a, const np_address *b) { return a->port == b->port && !memcmp(a->ip, b->ip, 4); }

/* in the same time wherever the difference is */
static int equal(uint8_t *a, uint8_t *b, int size)
{
	int i, other = 0;

	for (i = 0; i < size; i++)
		other |= a[i] ^ b[i];
	return !other;
}

static void answer(np_address *to, uint8_t *data, int type, int size)
{
	np_address me = self();
	int at;

	data[0] = 'H';
	data[1] = 'X';
	data[2] = 1;
	data[3] = type;
	if (!same(to, &me)) {
		online_host_platform.send(online_host_platform.user, to, data, size);
		return;
	}
	if (online_host_room.count == QUEUE)             /* lost, as on the way */
		return;
	at = (online_host_room.first + online_host_room.count++) % QUEUE;
	online_host_queue[at].size = size;
	memcpy(online_host_queue[at].data, data, size);
}

static uint8_t *cookieOf(np_address *from)
{
	int i;

	for (i = 0; i < COOKIES; i++)
		if (online_host_cookies[i].from.port && same(&online_host_cookies[i].from, from))
			return online_host_cookies[i].cookie;
	return 0;
}

/* proves that somebody receives at the address he writes from. The guest's stays while others ask */
static void challenge(np_address *from, uint8_t *nonce)
{
	uint8_t out[34], *cookie = cookieOf(from);
	int i;

	if (!cookie) {
		for (i = 0; i < COOKIES; i++) {
			online_host_room.cookie = (online_host_room.cookie + 1) % COOKIES;
			if (!(online_host_members[0].used && same(&online_host_cookies[online_host_room.cookie].from, &online_host_members[0].from)) &&
				!(online_host_members[1].used && same(&online_host_cookies[online_host_room.cookie].from, &online_host_members[1].from)))
				break;
		}
		cookie = online_host_cookies[online_host_room.cookie].cookie;
		if (!online_host_platform.random(online_host_platform.user, cookie, 16))
			return;
		online_host_cookies[online_host_room.cookie].from = *from;
	}
	memcpy(out + 4, nonce, 8);
	memcpy(out + 12, cookie, 16);
	memcpy(out + 28, from->ip, 4);
	out[32] = (uint8_t)from->port;
	out[33] = (uint8_t)(from->port >> 8);
	answer(from, out, CHALLENGE, sizeof(out));
}

static void problem(np_address *from, uint8_t *nonce, int code)
{
	uint8_t out[13];

	memcpy(out + 4, nonce, 8);
	out[12] = code;
	answer(from, out, PROBLEM, sizeof(out));
}

/* the other one's key. No addresses: they need not look for a way, this is it */
static void sendState(int slot)
{
	Member *to = &online_host_members[slot], *other = &online_host_members[1 - slot];
	uint8_t out[59];

	if (!to->used)
		return;
	memset(out, 0, sizeof(out));
	memcpy(out + 4, to->nonce, 8);
	out[12] = other->used;
	out[13] = 1 - slot;
	memcpy(out + 15, other->key, 32);
	answer(&to->from, out, STATE, other->used ? 59 : 13);
}

static void sendEntered(int slot)
{
	uint8_t out[30];

	memcpy(out + 4, online_host_members[slot].nonce, 8);
	out[12] = slot;
	out[13] = 2;
	memcpy(out + 14, online_host_members[slot].token, 16);
	answer(&online_host_members[slot].from, out, ENTERED, sizeof(out));
}

static void enter(np_address *from, uint8_t *p, int here)
{
	uint8_t *cookie = cookieOf(from), *nonce = p + 4;
	int slot = here ? 0 : 1;
	uint32_t now = now_of();
	Member *m = &online_host_members[slot];

	if (!cookie || !equal(cookie, p + 12, 16)) {
		challenge(from, nonce);
		return;
	}
	if (here) {
		memcpy(online_host_room.title, p + 30, 4);
		memcpy(online_host_room.build, p + 34, 4);
		memcpy(online_host_room.room, p + 38, 4);
		memcpy(online_host_room.verifier, p + 42, 16);
	} else {
		if (now - online_host_room.since > 60000) {
			online_host_room.since = now;
			online_host_room.wrong = 0;
		}
		if (online_host_room.wrong >= WRONG) {
			problem(from, nonce, NP_ERROR_BUSY);
			return;
		}
		if (p[28] != 2 || !online_host_members[0].used || !(equal(online_host_room.room, p + 38, 4) & equal(online_host_room.verifier, p + 42, 16))) {
			online_host_room.wrong++;
			problem(from, nonce, NP_ERROR_BAD_CODE);
			return;
		}
		if (memcmp(online_host_room.title, p + 30, 4) || memcmp(online_host_room.build, p + 34, 4)) {
			problem(from, nonce, memcmp(online_host_room.title, p + 30, 4) ? NP_ERROR_TITLE : NP_ERROR_BUILD);
			return;
		}
	}
	if (m->used && equal(m->nonce, nonce, 8) && equal(m->key, p + 58, 32)) {        /* the answer was lost: once more */
		m->from = *from;
		m->seen = now;
		sendEntered(slot);
		return;
	}
	if (m->used) {
		problem(from, nonce, NP_ERROR_FULL);
		return;
	}
	if (!online_host_platform.random(online_host_platform.user, m->token, 16))
		return;
	m->used = 1;
	m->from = *from;
	m->seen = now;
	memcpy(m->nonce, nonce, 8);
	memcpy(m->key, p + 58, 32);
	sendEntered(slot);
	sendState(0);
	sendState(1);
}

/* a packet for the server, from the guest or (here) from the library of this console */
static void serve(np_address *from, uint8_t *p, int size, int here)
{
	int slot = here ? 0 : 1;
	Member *m = &online_host_members[slot];
	uint8_t *cookie;

	if (p[2] != 1) {
		if (p[3] == HELLO && size >= 64)
			problem(from, p + 4, NP_ERROR_VERSION);
		return;
	}
	switch (p[3]) {
	case HELLO:
		if (size >= 64)
			challenge(from, p + 4);
		break;
	case ENTER:
		if (size >= 97)
			enter(from, p, here);
		break;
	case KEEP:
		if (size < 36 || !m->used || !equal(m->token, p + 20, 16))
			break;
		cookie = cookieOf(from);
		if (!cookie || !equal(cookie, p + 4, 16)) {     /* its router gave it another port */
			challenge(from, m->nonce);
			break;
		}
		m->from = *from;
		m->seen = now_of();
		sendState(slot);
		break;
	case RELAY:
		if (size < 22 || size > (int)sizeof(online_host_relayed) || !m->used || !equal(m->token, p + 4, 16) || !same(&m->from, from) || p[20] != 1 - slot || !online_host_members[1 - slot].used)
			break;
		online_host_relayed[4] = slot;
		memcpy(online_host_relayed + 5, p + 21, size - 21);
		answer(&online_host_members[1 - slot].from, online_host_relayed, RELAYED, size - 16);
		break;
	case LEAVE:
		if (size >= 20 && m->used && equal(m->token, p + 4, 16)) {
			m->used = 0;
			sendState(1 - slot);
		}
		break;
	}
}

static void hostSend(void *user, const np_address *to, const void *data, int size)
{
	np_address me = self();

	if (same(to, &me))
		serve(&me, (uint8_t *)data, size, 1);
	else
		online_host_platform.send(user, to, data, size);
}

static int hostReceive(void *user, np_address *from, void *buffer, int capacity)
{
	int tries, size;
	uint8_t *p = buffer;

	if (online_host_members[1].used && now_of() - online_host_members[1].seen > SILENCE)
		online_host_members[1].used = 0;
	for (tries = 0; tries < 16; tries++) {
		if (online_host_room.count) {
			size = online_host_queue[online_host_room.first].size;
			if (size > capacity)
				size = capacity;
			memcpy(buffer, online_host_queue[online_host_room.first].data, size);
			online_host_room.first = (online_host_room.first + 1) % QUEUE;
			online_host_room.count--;
			*from = self();
			return size;
		}
		size = online_host_platform.receive(user, from, buffer, capacity);
		if (size <= 0)
			return 0;
		if (size >= 4 && p[0] == 'H' && p[1] == 'X' && !same(from, &online_host_members[0].from))
			serve(from, p, size, 0);
	}
	return 0;
}

void online_host_begin(np_config *config)
{
	memset(online_host_cookies, 0, sizeof(online_host_cookies));
	memset(online_host_members, 0, sizeof(online_host_members));
	memset(&online_host_room, 0, sizeof(online_host_room));
	online_host_members[0].from = self();
	online_host_platform = config->platform;
	online_host_room.since = now_of();
	config->server = self();
	config->platform.send = hostSend;
	config->platform.receive = hostReceive;
}
