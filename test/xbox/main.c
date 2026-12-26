/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

MAIN.C: the netplay test program for the Xbox (nxdk). Host or join with a
code, then: is it direct or relayed, the ping, the loss, and a square for each
player that its left stick moves on both televisions.

Built with AUTO_JOIN (build.sh <code>), it joins that room by itself, moves
its square in a figure and presses A each second: for running several xemus
unattended. If it fails or is dropped, it tries again. */

#include "../../client/platform_nxdk.h"
#include "../tester.h"
#include "font8x8_basic.h"

#include <SDL.h>
#include <hal/video.h>
#include <hal/xbox.h>
#include <nxdk/net.h>
#include <pbkit/pbkit.h>
#include <stdio.h>
#include <stdlib.h>

enum
{
	LEFT = 48, RIGHT = 592,
	BACKGROUND = 0x050B18, PANEL = 0x0C1E40, LINE = 0x2A62C8, SELECTED = 0x2052B0,
	TITLE = 0x3D8CFF, TEXT = 0xE6EDFC, DIM = 0x8FA6C7, WARN = 0xF08A4A, GOOD = 0x5FD068,
	SMALL = 1, BIG = 2,
	CODE_LETTERS = 12,
	FIELD_TOP = 262, FIELD_BOTTOM = 410, SQUARE = 16
};

enum { MENU, TYPING, SESSION };

static const int player_colors[4] = { 0x5FD068, 0xF08A4A, 0x3D8CFF, 0xF0D04A };
static const char keys[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";

static netplay net;
static tester test;
static np_config config;
static nxdk_net net_socket;
static int screen = MENU, network_up, dns_failed, running = 1, hosting, key;
static char code[NP_CODE_SIZE], typed[CODE_LETTERS + 1], notice[80];
static SDL_GameController *pad;

/* ---------- drawing: filled rectangles, text included */

static void begin_frame(void)
{
	pb_wait_for_vbl();
	pb_target_back_buffer();
	pb_reset();
	pb_fill(0, 0, 640, 480, BACKGROUND);
}

static void end_frame(void)
{
	while (pb_busy())
		;
	while (pb_finished())
		;
}

static int text(int x, int y, int color, int size, const char *string)
{
	int wide = size == BIG ? 2 : 1, tall = size == BIG ? 3 : 2, row, bit, from;

	for (; *string; string++, x += 9 * wide)
	{
		const char *glyph = font8x8_basic[*string & 127];

		for (row = 0; row < 8; row++)
		{
			for (bit = 0; bit < 8; bit++)
			{
				if (!(glyph[row] >> bit & 1))
					continue;
				for (from = bit; bit < 8 && (glyph[row] >> bit & 1); bit++)
					;
				pb_fill(x + from * wide, y + row * tall, (bit - from) * wide, tall, color);
			}
		}
	}
	return x;
}

static void heading(const char *right)
{
	text(LEFT, 36, TITLE, BIG, "NETPLAY TEST");
	text(RIGHT - (int)strlen(right) * 9, 44, DIM, SMALL, right);
	pb_fill(LEFT, 66, RIGHT - LEFT, 2, LINE);
}

static void prompts(const char *string)
{
	text(LEFT, 424, DIM, SMALL, string);
}

static void draw_menu(void)
{
	char line[80];

	begin_frame();
	heading(TESTER_SERVER);
	text(LEFT, 110, TEXT, BIG, "A  HOST A ROOM");
	text(LEFT, 150, TEXT, BIG, "X  JOIN WITH A CODE");
	text(LEFT, 190, TEXT, BIG, "Y  HOST, RELAY ONLY");
	text(LEFT, 218, DIM, SMALL, "(relay only: players never see each other's address)");
	if (notice[0])
		text(LEFT, 280, WARN, SMALL, notice);
	if (network_up)
	{
		/* (ip4addr_ntoa has one buffer: a line each) */
		snprintf(line, sizeof(line), "this console  %s", ip4addr_ntoa(netif_ip4_addr(g_pnetif)));
		text(LEFT, 354, DIM, SMALL, line);
		snprintf(line, sizeof(line), "router        %s", ip4addr_ntoa(netif_ip4_gw(g_pnetif)));
		text(LEFT, 372, DIM, SMALL, line);
		snprintf(line, sizeof(line), "DNS           %s%s", ipaddr_ntoa(dns_getserver(0)),
			dns_failed ? "   (not answering)" : "");
		text(LEFT, 390, dns_failed ? WARN : DIM, SMALL, line);
	}
	else
		text(LEFT, 390, WARN, SMALL, "no network (xemu: Settings, Network, enable, NAT)");
	prompts("BACK  dashboard");
	end_frame();
}

static void draw_typing(void)
{
	char letter[2] = "";
	int index, x = LEFT;

	begin_frame();
	heading("JOIN");
	for (index = 0; index < CODE_LETTERS; index++)
	{
		if (index == 4 || index == 8)
			x = text(x, 92, DIM, BIG, "-");
		letter[0] = typed[index] ? typed[index] : '_';
		if (index == (int)strlen(typed))
			pb_fill(x - 1, 118, 18, 3, TITLE);
		x = text(x, 92, typed[index] ? TEXT : DIM, BIG, letter);
		if (!typed[index])
			letter[0] = 0;
	}
	for (index = 0; index < 32; index++)
	{
		int column = index % 8, row = index / 8;

		x = 160 + column * 40;
		if (index == key)
			pb_fill(x, 150 + row * 40, 36, 36, SELECTED);
		else
			pb_fill(x, 150 + row * 40, 36, 36, PANEL);
		letter[0] = keys[index];
		text(x + 10, 156 + row * 40, TEXT, BIG, letter);
	}
	if (notice[0])
		text(LEFT, 330, WARN, SMALL, notice);
	prompts("A  type    X  erase    START  join    B  menu");
	end_frame();
}

static void draw_square(int slot, int x, int y)
{
	pb_fill(LEFT + 2 + x * (RIGHT - LEFT - 4 - SQUARE) / 1000,
		FIELD_TOP + 2 + y * (FIELD_BOTTOM - FIELD_TOP - 4 - SQUARE) / 1000, SQUARE, SQUARE, player_colors[slot & 3]);
}

static void draw_session(void)
{
	char line[96];
	int slot, y = 134, others = 0;

	begin_frame();
	heading(config.relay_only ? "RELAY ONLY" : hosting ? "HOST" : "JOINED");
	if (!test.ready)
		text(LEFT, 90, TEXT, BIG, "ASKING THE SERVER...");
	else if (hosting)
	{
		text(text(LEFT, 90, DIM, BIG, "CODE "), 90, TEXT, BIG, code);
	}
	else
		text(LEFT, 90, TEXT, BIG, "IN THE ROOM");

	for (slot = 0; slot <= NP_MAX_PEERS; slot++)
	{
		const tester_peer *peer = &test.peers[slot];
		int direct = np_is_direct(&net, slot), x;

		if (!peer->here)
			continue;
		others++;
		pb_fill(LEFT, y + 2, 10, 12, player_colors[slot & 3]);
		snprintf(line, sizeof(line), "PLAYER %d  ", slot + 1);
		x = text(LEFT + 18, y, TEXT, SMALL, line);
		x = text(x, y, direct ? GOOD : WARN, SMALL, direct ? "DIRECT   " : "RELAYED  ");
		if (!peer->received)
			snprintf(line, sizeof(line), "connecting...");
		else
			snprintf(line, sizeof(line), "ping %u ms   loss %d%%", (unsigned)np_rtt(&net, slot), peer->loss);
		text(x, y, TEXT, SMALL, line);
		snprintf(line, sizeof(line), "%u updates   pressed A %u times%s", (unsigned)peer->received,
			(unsigned)peer->presses, peer->bad ? "   BAD MESSAGES" : "");
		text(LEFT + 18, y + 18, peer->bad ? WARN : DIM, SMALL, line);
		y += 38;
	}
	if (test.ready && !others)
		text(LEFT, 134, DIM, SMALL, hosting ? "waiting for the other player to join" : "waiting for the host");
	if (test.failed)
		text(LEFT, 242, WARN, SMALL, tester_error(test.failed));

	pb_fill(LEFT, FIELD_TOP, RIGHT - LEFT, FIELD_BOTTOM - FIELD_TOP, PANEL);
	for (slot = 0; slot <= NP_MAX_PEERS; slot++)
	{
		if (test.peers[slot].here && test.peers[slot].received)
			draw_square(slot, test.peers[slot].x, test.peers[slot].y);
	}
	if (test.ready)
		draw_square(np_slot(&net), test.x, test.y);
	snprintf(line, sizeof(line), "LEFT STICK  move    A  press (%u)    B  leave", (unsigned)test.presses);
	prompts(line);
	end_frame();
}

static void draw_wait(const char *what)
{
	int buffer;

	for (buffer = 0; buffer < 2; buffer++)
	{
		begin_frame();
		heading("");
		text(LEFT, 110, TEXT, BIG, what);
		end_frame();
	}
}

/* ---------- doing */

#ifdef AUTO_JOIN
static uint32_t auto_at, auto_pressed;
#endif

static void start_session(int host, int relay_only)
{
	void *work;
	int begun;

	notice[0] = 0;
	if (!network_up)
		return;
	draw_wait(host ? "OPENING A ROOM..." : "JOINING...");
	memset(&config, 0, sizeof(config));
	memset(&test, 0, sizeof(test));
	test.x = host ? 300 : 700;
	test.y = 500;
	config.title = TESTER_TITLE;
	config.build = TESTER_BUILD;
	config.players = host ? 4 : 2;
	config.relay_only = relay_only;
	hosting = host;
	dns_failed = !nxdk_find(TESTER_SERVER, TESTER_PORT, &config.server);
	if (dns_failed)
	{
		snprintf(notice, sizeof(notice), "can't find " TESTER_SERVER);
		return;
	}
	if (!nxdk_open(&net_socket, &config))
	{
		snprintf(notice, sizeof(notice), "can't open a socket");
		return;
	}
	work = malloc(NP_WORK_SIZE);
	begun = work && (host ? np_host(&net, &config, work, code) : np_join(&net, &config, work, typed));
	free(work);
	if (!begun)
	{
		snprintf(notice, sizeof(notice), work ? "that is not a whole code" : "out of memory");
		nxdk_close(&net_socket);
		return;
	}
	screen = SESSION;
}

static void end_session(void)
{
	np_leave(&net);
	nxdk_close(&net_socket);
	screen = MENU;
}

static void press(int button)
{
	int length = (int)strlen(typed);

	nxdk_random_stir();
	if (screen == MENU)
	{
		switch (button)
		{
		case SDL_CONTROLLER_BUTTON_A: start_session(1, 0); break;
		case SDL_CONTROLLER_BUTTON_Y: start_session(1, 1); break;
		case SDL_CONTROLLER_BUTTON_X: screen = TYPING; notice[0] = 0; break;
		case SDL_CONTROLLER_BUTTON_BACK: running = 0; break;
		}
	}
	else if (screen == TYPING)
	{
		switch (button)
		{
		case SDL_CONTROLLER_BUTTON_DPAD_LEFT: key = (key & ~7) | ((key - 1) & 7); break;
		case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: key = (key & ~7) | ((key + 1) & 7); break;
		case SDL_CONTROLLER_BUTTON_DPAD_UP: key = (key + 24) & 31; break;
		case SDL_CONTROLLER_BUTTON_DPAD_DOWN: key = (key + 8) & 31; break;
		case SDL_CONTROLLER_BUTTON_A:
			if (length < CODE_LETTERS)
			{
				typed[length] = keys[key];
				typed[length + 1] = 0;
			}
			break;
		case SDL_CONTROLLER_BUTTON_X:
			if (length)
				memset(typed + length - 1, 0, sizeof(typed) - (size_t)length + 1);
			break;
		case SDL_CONTROLLER_BUTTON_START:
			if (length == CODE_LETTERS)
				start_session(0, 0);
			else
				snprintf(notice, sizeof(notice), "the code has %d characters", CODE_LETTERS);
			break;
		case SDL_CONTROLLER_BUTTON_B: screen = MENU; notice[0] = 0; break;
		}
	}
	else if (button == SDL_CONTROLLER_BUTTON_A)
		tester_press(&test);
	else if (button == SDL_CONTROLLER_BUTTON_B)
		end_session();
}

static int stick(int axis, int at, uint32_t milliseconds)
{
	int value = pad ? SDL_GameControllerGetAxis(pad, axis) : 0;

	if (value > -8000 && value < 8000)
		return at;
	at += value / 1024 * (int)milliseconds / 40;
	return at < 0 ? 0 : at > 1000 ? 1000 : at;
}

int main(void)
{
	uint32_t now, before;

	XVideoSetMode(640, 480, 32, REFRESH_DEFAULT);
	SDL_Init(SDL_INIT_GAMECONTROLLER);
	pb_size(2 * 1024 * 1024);
	if (pb_init())
	{
		Sleep(3000);
		XReboot();
	}
	pb_show_front_screen();
	draw_wait("STARTING THE NETWORK...");
	nxdk_random_start();
	network_up = nxNetInit(NULL) == 0;

	before = GetTickCount();
	while (running)
	{
		SDL_Event event;

		while (SDL_PollEvent(&event))
		{
			if (event.type == SDL_CONTROLLERDEVICEADDED && !pad)
				pad = SDL_GameControllerOpen(event.cdevice.which);
			else if (event.type == SDL_CONTROLLERDEVICEREMOVED && pad)
			{
				SDL_GameControllerClose(pad);
				pad = NULL;
			}
			else if (event.type == SDL_CONTROLLERBUTTONDOWN)
				press(event.cbutton.button);
		}
		now = GetTickCount();
		if (screen == SESSION)
		{
			test.x = stick(SDL_CONTROLLER_AXIS_LEFTX, test.x, now - before);
			test.y = stick(SDL_CONTROLLER_AXIS_LEFTY, test.y, now - before);
			tester_run(&test, &net, now);
			if (test.failed && !test.ready)
			{
				snprintf(notice, sizeof(notice), "%s", tester_error(test.failed));
				end_session();
			}
		}
		before = now;
#ifdef AUTO_JOIN
		if (screen != SESSION && now - auto_at > 5000)
		{
			strcpy(typed, AUTO_JOIN);
			start_session(0, 0);
			auto_at = now;
		}
		else if (screen == SESSION)
		{
			int phase = (int)(now / 4 % 2000);

			test.x = phase < 1000 ? phase : 2000 - phase;
			test.y = (test.x * 3 + np_slot(&net) * 200) % 1000;
			if (test.ready && now - auto_pressed >= 1000)
			{
				auto_pressed = now;
				tester_press(&test);
			}
			/* the host went: leave, and ask again in five seconds */
			if (now - auto_at > 30000 && !test.peers[0].here)
			{
				end_session();
				auto_at = now;
			}
		}
#endif
		if (screen == MENU)
			draw_menu();
		else if (screen == TYPING)
			draw_typing();
		else
			draw_session();
	}
	pb_kill();
	XReboot();
	return 0;
}
