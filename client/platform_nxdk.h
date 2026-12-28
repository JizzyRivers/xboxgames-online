/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

PLATFORM_NXDK.H: np_platform on the Xbox with nxdk (lwIP). Call nxNetInit
first, nxdk_random_start once, and nxdk_random_stir with every button press.

The console has no random number generator, and nxdk's rand_s is the EEPROM
and a timer: a console that starts its game by itself takes much the same
numbers every time. So this keeps a pool of its own: what is particular to the
console, and the processor's cycle counter each time something happens that the
console does not time (memory and disk jitter, packets, the player's thumbs). */

#ifndef PLATFORM_NXDK_H
#define PLATFORM_NXDK_H

#include "netplay.h"
#include "monocypher/monocypher.h"

#include <lwip/dns.h>
#include <lwip/netdb.h>
#include <lwip/netif.h>
#include <lwip/sockets.h>
#include <lwip/tcpip.h>
#include <string.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>

extern struct netif *g_pnetif;

typedef struct nxdk_net { int socket; } nxdk_net;

static uint8_t nxdk_pool[64];

static uint64_t nxdk_cycles(void)
{
	uint32_t low, high;

	__asm__ __volatile__("rdtsc" : "=a"(low), "=d"(high));
	return (uint64_t)high << 32 | low;
}

static void nxdk_random_add(const void *data, int size)
{
	crypto_blake2b_ctx hash;
	uint64_t cycles = nxdk_cycles();

	crypto_blake2b_init(&hash, 64);
	crypto_blake2b_update(&hash, nxdk_pool, 64);
	crypto_blake2b_update(&hash, (const uint8_t *)&cycles, 8);
	crypto_blake2b_update(&hash, (const uint8_t *)data, (size_t)size);
	crypto_blake2b_final(&hash, nxdk_pool);
}

static void nxdk_random_stir(void)
{
	nxdk_random_add(NULL, 0);
}

static void nxdk_random_start(void)
{
	static uint8_t scratch[256 * 1024];
	uint64_t samples[64];
	uint8_t eeprom[256];
	ULONG type, size = 0;
	FILETIME time;
	uint32_t at = 0;
	int round, index;

	if (ExQueryNonVolatileSetting(0xFFFF, &type, eeprom, sizeof(eeprom), &size) >= 0)
		nxdk_random_add(eeprom, sizeof(eeprom));
	crypto_wipe(eeprom, sizeof(eeprom));
	nxdk_random_add(XboxHDKey, sizeof(XBOX_KEY_DATA));
	GetSystemTimeAsFileTime(&time);
	nxdk_random_add(&time, sizeof(time));
	/* reads past the cache, against refresh, video and interrupts; and the
	scheduler's wake-ups against the processor's own clock */
	for (round = 0; round < 64; round++)
	{
		for (index = 0; index < 64; index++)
		{
			at = (at * 1103515245u + 12345u + scratch[at % sizeof(scratch)]) & 0x7fffffff;
			scratch[at % sizeof(scratch)]++;
			samples[index] = nxdk_cycles();
		}
		nxdk_random_add(samples, sizeof(samples));
		if (round % 4 == 0)
			Sleep(1);
	}
}

static uint32_t nxdk_milliseconds(void *user)
{
	(void)user;
	return GetTickCount();
}

static int nxdk_random(void *user, void *buffer, int size)
{
	uint8_t *to = buffer, block[64];
	static const uint8_t label[] = "out";

	(void)user;
	while (size > 0)
	{
		int part = size < 64 ? size : 64;

		/* what comes out does not show the pool, and the pool moves on */
		nxdk_random_stir();
		crypto_blake2b_keyed(block, 64, nxdk_pool, 64, label, sizeof(label));
		memcpy(to, block, (size_t)part);
		to += part;
		size -= part;
	}
	nxdk_random_stir();
	crypto_wipe(block, sizeof(block));
	return 1;
}

static void nxdk_send(void *user, const np_address *to, const void *data, int size)
{
	struct sockaddr_in address;

	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_port = lwip_htons(to->port);
	memcpy(&address.sin_addr, to->ip, 4);
	lwip_sendto(((nxdk_net *)user)->socket, data, (size_t)size, 0, (struct sockaddr *)&address, sizeof(address));
}

static int nxdk_receive(void *user, np_address *from, void *buffer, int capacity)
{
	struct sockaddr_in address;
	socklen_t length = sizeof(address);
	int size = lwip_recvfrom(((nxdk_net *)user)->socket, buffer, (size_t)capacity, MSG_DONTWAIT,
		(struct sockaddr *)&address, &length);

	if (size <= 0)
		return 0;
	nxdk_random_stir();
	memcpy(from->ip, &address.sin_addr, 4);
	from->port = lwip_ntohs(address.sin_port);
	return size;
}

/* Fills in the platform and this console's own address. */
__attribute__((unused)) static int nxdk_open(nxdk_net *net, np_config *config)
{
	struct sockaddr_in address;
	socklen_t length = sizeof(address);

	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	net->socket = lwip_socket(AF_INET, SOCK_DGRAM, 0);
	if (net->socket < 0)
		return 0;
	if (lwip_bind(net->socket, (struct sockaddr *)&address, sizeof(address)) ||
		lwip_getsockname(net->socket, (struct sockaddr *)&address, &length))
	{
		lwip_close(net->socket);
		return 0;
	}
	memcpy(config->local.ip, netif_ip4_addr(g_pnetif), 4);
	config->local.port = lwip_ntohs(address.sin_port);
	config->platform.user = net;
	config->platform.milliseconds = nxdk_milliseconds;
	config->platform.random = nxdk_random;
	config->platform.send = nxdk_send;
	config->platform.receive = nxdk_receive;
	return 1;
}

__attribute__((unused)) static void nxdk_close(nxdk_net *net)
{
	lwip_close(net->socket);
	net->socket = -1;
}

static int nxdk_ask(const char *name, np_address *address)
{
	struct addrinfo hints, *found = NULL;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_DGRAM;
	if (lwip_getaddrinfo(name, NULL, &hints, &found) || !found)
		return 0;
	memcpy(address->ip, &((struct sockaddr_in *)found->ai_addr)->sin_addr, 4);
	lwip_freeaddrinfo(found);
	return 1;
}

/* Waits for DNS: ask from a loading screen.

A console set up by hand often has an address but no DNS server that nxdk can
see (the dashboard keeps its own), and then no name is ever found: so failing
the console's own servers, the router is asked, and Cloudflare's. */
static int nxdk_find(const char *name, uint16_t port, np_address *address)
{
	ip_addr_t router, open;

	address->port = port;
	if (nxdk_ask(name, address))
		return 1;
	ip_addr_copy_from_ip4(router, *netif_ip4_gw(g_pnetif));
	IP_ADDR4(&open, 1, 1, 1, 1);
	LOCK_TCPIP_CORE();
	dns_setserver(0, ip_addr_isany(&router) ? &open : &router);
	dns_setserver(1, &open);
	UNLOCK_TCPIP_CORE();
	return nxdk_ask(name, address);
}

#endif
