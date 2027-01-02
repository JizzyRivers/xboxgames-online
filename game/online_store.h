/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

ONLINE_STORE.H

client/social.h for a game: reads whose console this is, and talks to the
store when there is something to say. One user of the console's network beside
online_net.c, so both may run at once. Nothing waits: call online_store_poll
often, from the thread that has online_net's calls (or with the same lock).

The game mounts E: before online_store_start, for LINK_FILE. */

#ifndef ONLINE_STORE_H
#define ONLINE_STORE_H

#include "online_net.h"

#ifdef __cplusplus
extern "C" {
#endif

/* friends, asks, invites, notes, plans and state are for reading; the rest by
online_social_... For messages and game nights call online_social_messages
after each online_store_start, for what people wear online_social_faces */
extern social_client online_store;

/* game: the store's name for it, version: of the build; both kept, not copied.
host 0: the real store. address: that of the host when DNS does not answer, or
instead of DNS when host is ""; may be 0. key: LINK_FILE's text, or 0 to read
it. 0: not linked (online_store.state says so), nothing runs */
int online_store_start(const char *game, const char *version, const char *host, const uint8_t *address, uint16_t port, const char *key);
void online_store_poll(void);
/* the network is needed for something else, or the game ends. Friends and all are gone; start again later */
void online_store_stop(void);
int online_store_running(void);

#ifdef __cplusplus
}
#endif
#endif
