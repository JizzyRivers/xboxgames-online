/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

HOST.C: direct play. The host answers for its own room (game/online_host.c), with
no server. host <scenario>; exits 0 if it went right. */

#define main consoles_main
#include "consoles.c"
#undef main
#include "../game/online_host.h"

static char code[NP_CODE_SIZE];

static void open_room(void)
{
	struct sockaddr_in address;
	socklen_t length = sizeof(address);

	server_port = 1;
	set_up(&host, 1, 1);
	CHECK(!getsockname(host.socket.socket, (struct sockaddr *)&address, &length));
	server_port = ntohs(address.sin_port);
	online_host_begin(&host.config);
	CHECK(np_host(&host.net, &host.config, work, code));
	UNTIL(host.ready, 1000);
}

static void enter_as(console *c, uint32_t title, uint32_t build, const char *with)
{
	set_up(c, title, build);
	CHECK(np_join(&c->net, &c->config, work, with));
}

/* packets that only look right, of every kind and many sizes */
static void rubbish(posix_net *from, int count)
{
	uint8_t data[1500];
	np_address to;
	int i, size;

	memcpy(to.ip, guest.config.server.ip, 4);
	to.port = server_port;
	while (count--)
	{
		size = rand() % 3 ? rand() % 120 : rand() % 1500;
		for (i = 0; i < size; i++)
			data[i] = (uint8_t)rand();
		data[0] = 'H';
		data[1] = 'X';
		data[2] = rand() % 8 ? 1 : 2;
		data[3] = (uint8_t)(rand() % 13);
		posix_send(from, &to, data, size);
	}
}

int main(int argc, char **argv)
{
	const char *scenario = argc > 1 ? argv[1] : "clean";

	srand(7);
	open_room();
	if (!strcmp(scenario, "clean") || !strcmp(scenario, "bad-network"))
	{
		if (scenario[0] == 'b')
		{
			drop_percent = 20;
			tamper = replay = 1;
		}
		enter_as(&guest, 1, 1, code);
		UNTIL(host.joined && guest.joined, 12000);
		CHECK(np_slot(&host.net) == 0 && np_slot(&guest.net) == 1);
		talk(60000);
		drop_percent = 0;
		np_leave(&guest.net);
		UNTIL(host.left == 1, 1000);
	}
	else if (!strcmp(scenario, "refusals"))
	{
		char wrong[NP_CODE_SIZE];

		strcpy(wrong, code);
		wrong[13] = wrong[13] == 'A' ? 'B' : 'A';
		enter_as(&guest, 1, 1, wrong);
		UNTIL(guest.failed == NP_ERROR_BAD_CODE, 3000);
		enter_as(&guest, 1, 2, code);
		UNTIL(guest.failed == NP_ERROR_BUILD, 3000);
		CHECK(!host.joined);
		enter_as(&guest, 1, 1, code);
		UNTIL(host.joined == 1 && guest.joined, 3000);
		enter_as(&third, 1, 1, code);
		UNTIL(third.failed == NP_ERROR_FULL, 3000);
		talk(20000);
	}
	else if (!strcmp(scenario, "again"))
	{
		/* a guest leaves and comes back, then one that vanishes without a word */
		enter_as(&guest, 1, 1, code);
		UNTIL(host.joined == 1 && guest.joined, 3000);
		np_leave(&guest.net);
		UNTIL(host.left == 1, 1000);
		enter_as(&guest, 1, 1, code);
		UNTIL(host.joined == 2 && guest.joined, 3000);
		memset(&guest.net, 0, sizeof(guest.net));
		UNTIL(host.left == 2, 14000);
		run(3000);
		enter_as(&guest, 1, 1, code);
		UNTIL(host.joined == 3 && guest.joined, 3000);
		host.got = host.sent = 0;
		talk(20000);
	}
	else if (!strcmp(scenario, "rubbish"))
	{
		posix_net stranger;
		np_platform unused;
		int spent;

		CHECK(posix_open(&stranger, &unused));
		set_up(&guest, 1, 1);
		rubbish(&stranger, 300);
		run(100);
		enter_as(&guest, 1, 1, code);
		UNTIL(host.joined && guest.joined, 6000);
		for (spent = 0; spent < 400; spent++)
		{
			rubbish(&stranger, 20);
			rubbish(&guest.socket, 2);
			run(5);
		}
		CHECK(!host.left && !guest.left);
		talk(20000);
	}
	else if (!strcmp(scenario, "guessing"))
	{
		/* many wrong codes: then nobody gets in for a while, with the right one either */
		static uint8_t secret[NP_CODE_SIZE];
		int tries;

		memcpy(secret, code, sizeof(secret));
		for (tries = 0; tries < 30; tries++)
		{
			secret[13] = (uint8_t)(code[13] == 'A' ? 'B' : 'A');
			enter_as(&guest, 1, 1, (char *)secret);
			UNTIL(guest.failed == NP_ERROR_BAD_CODE, 3000);
			close(guest.socket.socket);
		}
		enter_as(&guest, 1, 1, code);
		UNTIL(guest.failed == NP_ERROR_BUSY, 3000);
		CHECK(!host.joined);
	}
	else return 2;
	printf("ok\n");
	return 0;
}
