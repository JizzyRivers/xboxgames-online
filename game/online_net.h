/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

ONLINE_NET.H

The internet for a game built with the Xbox SDK, for online_netplay.h.

Link the SDK's xnet.lib with it, not the game's own network code: retail games
have the secure version, which only talks to other Xboxes that share its keys
(it has no ARP, and ignores XNET_STARTUP_BYPASS_SECURITY). Only one of the two
may be started at a time.

Nothing waits: start it when the player opens the online menu, and poll. */

#ifndef ONLINE_NET_H
#define ONLINE_NET_H

#include "online_netplay.h"

#ifdef __cplusplus
extern "C" {
#endif

enum
{
	ONLINE_NET_OFF,
	ONLINE_NET_STARTING,  /* an address, then the server's */
	ONLINE_NET_READY,     /* online_net_config, then online_np_host or _join */
	ONLINE_NET_NO_CABLE,
	ONLINE_NET_NO_ADDRESS,
	ONLINE_NET_FAILED,
	ONLINE_NET_NO_NAME    /* the server's name is not known */
};

/* server is a name, or "" for none; fallback its address when DNS does not answer, or zeros;
local_port the port here, or 0 for any */
int online_net_start(const char *server, uint16_t port, const uint8_t fallback[4], uint16_t local_port);
int online_net_poll(void);
/* the platform, the server and this console's address: the rest is the game's */
void online_net_config(np_config *config);
/* the platform itself, for what stands between it and the library */
uint32_t online_net_milliseconds(void *user);
int online_net_random(void *user, void *buffer, int size);
void online_net_send(void *user, const np_address *to, const void *data, int size);
int online_net_receive(void *user, np_address *from, void *buffer, int capacity);
/* the console's network alone, counted: 0 failed. online_net_start does it itself */
int online_net_up(void);
void online_net_down(void);
/* after online_np_leave */
void online_net_stop(void);

#ifdef __cplusplus
}
#endif
#endif
