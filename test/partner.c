/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

PARTNER.C: the other player for the Xbox test program, on Linux, for whoever
has one Xbox. Its square goes round in circles and it presses A every second.

  partner host [seconds] [relay]
  partner join ABCD-EFGH-JKLM [seconds]
NETPLAY_SERVER=<name> and NETPLAY_PORT=<port> try another server. */

#define _GNU_SOURCE
#include "../client/platform_posix.h"
#include "tester.h"

#include <math.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>

static uint32_t work[NP_WORK_SIZE / 4];

int main(int argc, char **argv)
{
	static netplay net;
	static tester test;
	static np_config config;
	const char *name = getenv("NETPLAY_SERVER"), *port = getenv("NETPLAY_PORT");
	struct addrinfo hints, *found;
	char code[NP_CODE_SIZE] = "";
	posix_net socket;
	int hosting = argc > 1 && !strcmp(argv[1], "host"), at = hosting ? 2 : 3, seconds, shown = 0, met = 0, bad = 0;
	uint32_t start, last = 0, pressed = 0;

	if (!hosting && (argc < 3 || strcmp(argv[1], "join")))
	{
		fprintf(stderr, "partner host [seconds] [relay] | partner join CODE [seconds]\n");
		return 2;
	}
	seconds = argc > at ? atoi(argv[at]) : 600;
	setvbuf(stdout, NULL, _IOLBF, 0);
	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_DGRAM;
	if (getaddrinfo(name ? name : TESTER_SERVER, NULL, &hints, &found) || !posix_open(&socket, &config.platform))
	{
		fprintf(stderr, "no network, or no such server\n");
		return 1;
	}
	memcpy(config.server.ip, &((struct sockaddr_in *)found->ai_addr)->sin_addr, 4);
	config.server.port = (uint16_t)(port ? atoi(port) : TESTER_PORT);
	freeaddrinfo(found);
	posix_local(&socket, &config);
	config.title = TESTER_TITLE;
	config.build = TESTER_BUILD;
	config.players = NP_MAX_PEERS + 1;
	config.relay_only = argc > at + 1 && !strcmp(argv[at + 1], "relay");
	if (!(hosting ? np_host(&net, &config, work, code) : np_join(&net, &config, work, argv[2])))
	{
		fprintf(stderr, "that is not a code\n");
		return 2;
	}

	start = posix_milliseconds(NULL);
	while (posix_milliseconds(NULL) - start < (uint32_t)seconds * 1000)
	{
		uint32_t now = posix_milliseconds(NULL);
		int slot, any = 0;

		test.x = 500 + (int)(350 * cos(now / 700.0));
		test.y = 500 + (int)(350 * sin(now / 700.0));
		if (now - pressed >= 1000)
		{
			pressed = now;
			tester_press(&test);
		}
		tester_run(&test, &net, now);
		if (test.failed)
		{
			printf("%s\n", tester_error(test.failed));
			if (test.failed != NP_ERROR_GONE)
				return 1;
			test.failed = 0;
		}
		if (test.ready && !shown)
		{
			shown = 1;
			printf("%s %s\n", hosting ? "code:" : "in the room,", hosting ? code : "waiting for the host");
		}
		for (slot = 0; slot <= NP_MAX_PEERS; slot++)
			any |= test.peers[slot].here;
		if (any)
			met = 1;
		/* (a host stays for the next one) */
		if (met && !any && !hosting)
		{
			printf("the other player left\n");
			break;
		}
		for (slot = 0; slot <= NP_MAX_PEERS && now - last >= 1000; slot++)
		{
			const tester_peer *peer = &test.peers[slot];

			if (!peer->here)
				continue;
			bad = (int)peer->bad;
			printf("player %d: %s, ping %u ms, loss %d%%, at %d,%d, %u updates, pressed A %u times%s\n", slot + 1,
				np_is_direct(&net, slot) ? "DIRECT" : "relayed", np_rtt(&net, slot), peer->loss, peer->x, peer->y,
				peer->received, peer->presses, bad ? ", BAD MESSAGES" : "");
		}
		if (now - last >= 1000)
			last = now;
		usleep(4000);
	}
	np_leave(&net);
	return met && !bad ? 0 : 1;
}
