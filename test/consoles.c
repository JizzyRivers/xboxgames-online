/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

CONSOLES.C: consoles meeting through a real server, over a network that can
be made bad. consoles <server port> <scenario>; exits 0 if it went right.
NETPLAY_SERVER=<IPv4> tries a server elsewhere. */

#define _GNU_SOURCE
#include "../client/platform_posix.h"

#include <stdio.h>
#include <stdlib.h>

#define COUNT 400

static int drop_percent, tamper, replay, no_direct;
static uint16_t server_port;
static char seen_plain;

typedef struct console
{
	posix_net socket;
	netplay net;
	np_config config;
	int ready, failed, joined, left, sent, got, loose, bad, wrong_order;
} console;

static console host, guest, third;
static uint32_t work[NP_WORK_SIZE / 4];

#define CHECK(what) do { if (!(what)) { fprintf(stderr, "failed: %s (line %d)\n", #what, __LINE__); exit(1); } } while (0)

static void bad_send(void *user, const np_address *to, const void *data, int size)
{
	uint8_t copy[1500];

	/* the marker each message carries must never be on the wire */
	if (memmem(data, (size_t)size, "TOPSECRET", 9))
		seen_plain = 1;
	if (no_direct && to->port != server_port)
		return;
	if (rand() % 100 < drop_percent)
		return;
	memcpy(copy, data, (size_t)size);
	if (tamper && size > 60 && rand() % 4 == 0 && (copy[3] == 9 || copy[3] == 11))
		copy[31 + rand() % (size - 31)] ^= (uint8_t)(1 << rand() % 8);
	posix_send(user, to, copy, size);
	if (replay && rand() % 2)
		posix_send(user, to, copy, size);
}

/* A router that gives its console another port for each destination, and lets
in only answers: one socket for the server, another for everybody else. */
static posix_net other_port;

static void strict_send(void *user, const np_address *to, const void *data, int size)
{
	posix_send(to->port == server_port ? user : &other_port, to, data, size);
}

static int strict_receive(void *user, np_address *from, void *buffer, int capacity)
{
	int size;

	while ((size = posix_receive(user, from, buffer, capacity)) > 0)
	{
		if (from->port == server_port)
			return size;
	}
	return posix_receive(&other_port, from, buffer, capacity);
}

static void set_up(console *c, uint32_t title, uint32_t build)
{
	const char *server = getenv("NETPLAY_SERVER");
	uint8_t home[4];

	CHECK(inet_pton(AF_INET, server ? server : "127.0.0.1", home) == 1);
	memset(c, 0, sizeof(*c));
	CHECK(posix_open(&c->socket, &c->config.platform));
	c->config.platform.send = bad_send;
	memcpy(c->config.server.ip, home, 4);
	c->config.server.port = server_port;
	posix_local(&c->socket, &c->config);
	c->config.title = title;
	c->config.build = build;
	c->config.players = 2;
}

static void pump(console *c)
{
	np_event event;

	while (np_poll(&c->net, &event))
	{
		int number;

		switch (event.type)
		{
		case NP_EVENT_READY: c->ready = 1; break;
		case NP_EVENT_FAILED: c->failed = event.error; break;
		case NP_EVENT_PEER_JOINED: c->joined++; break;
		case NP_EVENT_PEER_LEFT: c->left++; break;
		case NP_EVENT_MESSAGE:
			if (event.size < 13 || memcmp(event.data + 4, "TOPSECRET", 9)) { c->bad++; break; }
			memcpy(&number, event.data, 4);
			if (!event.reliable) c->loose++;
			else if (number != c->got++) c->wrong_order++;
			break;
		default: break;
		}
	}
}

static void run(int milliseconds)
{
	uint32_t end = posix_milliseconds(NULL) + (uint32_t)milliseconds;

	while ((int32_t)(end - posix_milliseconds(NULL)) > 0)
	{
		if (host.net.state) pump(&host);
		if (guest.net.state) pump(&guest);
		if (third.net.state) pump(&third);
		usleep(2000);
	}
}

#define UNTIL(what, limit) do { int spent; for (spent = 0; !(what) && spent < (limit); spent += 20) run(20); CHECK(what); } while (0)

static void meet(void)
{
	char code[NP_CODE_SIZE];

	set_up(&host, 1, 1);
	set_up(&guest, 1, 1);
	CHECK(np_host(&host.net, &host.config, work, code));
	UNTIL(host.ready, 9000);
	CHECK(np_join(&guest.net, &guest.config, work, code));
	UNTIL(host.joined && guest.joined, 12000);
	CHECK(np_slot(&host.net) == 0 && np_slot(&guest.net) == 1);
}

static int offer(console *c, int peer)
{
	uint8_t message[NP_MAX_MESSAGE];
	int size = 13 + rand() % (NP_MAX_MESSAGE - 13);

	memset(message, 0x55, sizeof(message));
	memcpy(message, &c->sent, 4);
	memcpy(message + 4, "TOPSECRET", 9);
	np_send(&c->net, peer, 0, message, 60);
	if (c->sent < COUNT && np_send(&c->net, peer, 1, message, size)) c->sent++;
	return c->sent == COUNT;
}

static void talk(int limit)
{
	int spent;

	for (spent = 0; spent < limit && (host.got < COUNT || guest.got < COUNT); spent += 5)
	{
		offer(&host, 1);
		offer(&guest, 0);
		run(5);
	}
	printf("reliable %d/%d and %d/%d, loose %d and %d of ~%d, rtt %u ms, direct %d\n", host.got, COUNT, guest.got,
		COUNT, host.loose, guest.loose, spent / 5, np_rtt(&host.net, 1), np_is_direct(&host.net, 1));
	CHECK(host.got == COUNT && guest.got == COUNT);
	CHECK(!host.wrong_order && !guest.wrong_order && !host.bad && !guest.bad);
	CHECK(host.loose <= spent / 5 && guest.loose <= spent / 5);
	CHECK(!seen_plain);
}

int main(int argc, char **argv)
{
	const char *scenario = argc > 2 ? argv[2] : "direct";
	char code[NP_CODE_SIZE];

	server_port = (uint16_t)atoi(argc > 1 ? argv[1] : "7475");
	srand(7);
	if (!strcmp(scenario, "direct"))
	{
		meet();
		UNTIL(np_is_direct(&host.net, 1) && np_is_direct(&guest.net, 0), 3000);
		talk(20000);
		np_leave(&guest.net);
		UNTIL(host.left == 1, 500);
	}
	else if (!strcmp(scenario, "strict-router"))
	{
		np_platform unused;

		set_up(&host, 1, 1);
		set_up(&guest, 1, 1);
		CHECK(posix_open(&other_port, &unused));
		guest.config.platform.send = strict_send;
		guest.config.platform.receive = strict_receive;
		CHECK(np_host(&host.net, &host.config, work, code));
		UNTIL(host.ready, 3000);
		CHECK(np_join(&guest.net, &guest.config, work, code));
		UNTIL(np_is_direct(&host.net, 1) && np_is_direct(&guest.net, 0), 3000);
		talk(20000);
	}
	else if (!strcmp(scenario, "relay"))
	{
		no_direct = 1;
		meet();
		talk(20000);
		CHECK(!np_is_direct(&host.net, 1));
	}
	else if (!strcmp(scenario, "relay-only"))
	{
		set_up(&host, 1, 1);
		set_up(&guest, 1, 1);
		host.config.relay_only = 1;
		CHECK(np_host(&host.net, &host.config, work, code));
		UNTIL(host.ready, 3000);
		CHECK(np_join(&guest.net, &guest.config, work, code));
		UNTIL(host.joined && guest.joined, 3000);
		talk(20000);
		CHECK(!np_is_direct(&host.net, 1) && !host.net.peers[0].outside.port && !guest.net.peers[0].outside.port);
	}
	else if (!strcmp(scenario, "bad-network"))
	{
		drop_percent = 20;
		tamper = replay = 1;
		meet();
		talk(60000);
	}
	else if (!strcmp(scenario, "falls-back"))
	{
		/* the straight way closes mid-game */
		meet();
		UNTIL(np_is_direct(&host.net, 1) && np_is_direct(&guest.net, 0), 3000);
		no_direct = 1;
		UNTIL(!np_is_direct(&host.net, 1) && !np_is_direct(&guest.net, 0), 6000);
		talk(20000);
		CHECK(!host.left && !guest.left);
	}
	else if (!strcmp(scenario, "refusals"))
	{
		char wrong[NP_CODE_SIZE];

		meet();
		/* meet() used its own code; open another room to be refused by */
		np_leave(&host.net);
		np_leave(&guest.net);
		set_up(&host, 1, 1);
		CHECK(np_host(&host.net, &host.config, work, code));
		UNTIL(host.ready, 3000);
		strcpy(wrong, code);
		wrong[13] = wrong[13] == 'A' ? 'B' : 'A';
		set_up(&guest, 1, 1);
		CHECK(np_join(&guest.net, &guest.config, work, wrong));
		UNTIL(guest.failed == NP_ERROR_BAD_CODE, 3000);
		set_up(&guest, 1, 2);
		CHECK(np_join(&guest.net, &guest.config, work, code));
		UNTIL(guest.failed == NP_ERROR_BUILD, 3000);
		set_up(&guest, 1, 1);
		CHECK(np_join(&guest.net, &guest.config, work, code));
		UNTIL(host.joined == 1 && guest.joined, 3000);
		set_up(&third, 1, 1);
		CHECK(np_join(&third.net, &third.config, work, code));
		UNTIL(third.failed == NP_ERROR_FULL, 3000);
		CHECK(!np_join(&third.net, &third.config, work, "ABCD-EFGH"));
		CHECK(!np_join(&third.net, &third.config, work, "ABCD-EFGH-JKL!"));
	}
	else if (!strcmp(scenario, "swapped-key"))
	{
		set_up(&host, 1, 1);
		set_up(&guest, 1, 1);
		CHECK(np_host(&host.net, &host.config, work, code));
		UNTIL(host.ready, 3000);
		run(50);
		CHECK(np_join(&guest.net, &guest.config, work, code));
		UNTIL(guest.ready, 3000);
		run(3000);
		CHECK(guest.net.peers[0].used && host.net.peers[0].used);
		CHECK(!host.joined && !guest.joined);
	}
	else if (!strcmp(scenario, "three"))
	{
		int spent;

		set_up(&host, 1, 1);
		set_up(&guest, 1, 1);
		set_up(&third, 1, 1);
		host.config.players = 3;
		CHECK(np_host(&host.net, &host.config, work, code));
		UNTIL(host.ready, 3000);
		CHECK(np_join(&guest.net, &guest.config, work, code));
		UNTIL(guest.ready, 3000);
		CHECK(np_join(&third.net, &third.config, work, code));
		UNTIL(host.joined == 2 && guest.joined == 2 && third.joined == 2, 6000);
		/* the third to the host only, and the host back */
		for (spent = 0; spent < 20000 && (host.got < COUNT || third.got < COUNT); spent += 5)
		{
			offer(&third, 0);
			offer(&host, 2);
			run(5);
		}
		CHECK(host.got == COUNT && third.got == COUNT && guest.got == 0 && guest.loose == 0);
	}
	else if (!strcmp(scenario, "server-lost"))
	{
		/* the test stops the server when it reads this line */
		meet();
		UNTIL(np_is_direct(&host.net, 1) && np_is_direct(&guest.net, 0), 3000);
		printf("STOP SERVER\n");
		fflush(stdout);
		UNTIL(host.failed == NP_ERROR_GONE, 24000);
		CHECK(!host.left && !guest.left);
		talk(20000);
	}
	else return 2;
	printf("ok\n");
	return 0;
}
