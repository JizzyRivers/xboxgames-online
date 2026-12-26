/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

ONLINE_HOST.H

Direct play: no server anywhere. The console that hosts answers for its own room,
so the guest needs its address besides the code. For two players.

Host: bind UDP port ONLINE_HOST_PORT, fill in np_config as usual, then call
online_host_begin(&config) just before online_np_host.
Guest: put the host's address and port in np_config.server. Nothing else changes. */

#ifndef ONLINE_HOST_H
#define ONLINE_HOST_H

#include "online_netplay.h"

#define ONLINE_HOST_PORT 7475

#ifdef __cplusplus
extern "C" {
#endif

void online_host_begin(np_config *config);

#ifdef __cplusplus
}
#endif
#endif
