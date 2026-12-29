/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

ONLINE_NET.C: see online_net.h. C89, for the SDK's own compiler. */

#include <xtl.h>
#include <winsockx.h>

#include "online_net.h"

#define ONLINE_NET_ADDRESS_MS 15000
#define ONLINE_NET_DNS_MS 8000

typedef struct online_net_state
{
	int state;
	SOCKET socket;
	XNDNS *lookup;
	DWORD since;
	XNADDR address;
	np_address server;
	uint8_t fallback[4];
	uint16_t local_port;
	const char *name;
} online_net_state;

online_net_state online_net = { 0 };

uint32_t online_net_milliseconds(void *user)
{
	(void)user;
	return GetTickCount();
}

int online_net_random(void *user, void *buffer, int size)
{
	(void)user;
	return XNetRandom((BYTE *)buffer, (UINT)size) == 0;
}

void online_net_send(void *user, const np_address *to, const void *data, int size)
{
	SOCKADDR_IN address;

	(void)user;
	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_port = htons(to->port);
	memcpy(&address.sin_addr, to->ip, 4);
	sendto(online_net.socket, (const char *)data, size, 0, (const struct sockaddr *)&address, sizeof(address));
}

int online_net_receive(void *user, np_address *from, void *buffer, int capacity)
{
	SOCKADDR_IN address;
	int length, size, tries;

	(void)user;
	/* A datagram that could not be delivered may come back as an error on the
	next call: that is not an empty queue. */
	for (tries = 0; tries < 8; tries++)
	{
		length = sizeof(address);
		size = recvfrom(online_net.socket, (char *)buffer, capacity, 0, (struct sockaddr *)&address, &length);
		if (size > 0)
		{
			memcpy(from->ip, &address.sin_addr, 4);
			from->port = ntohs(address.sin_port);
			return size;
		}
		if (size < 0 && WSAGetLastError() == WSAEWOULDBLOCK)
			return 0;
	}
	return 0;
}

int online_net_fail(int state)
{
	online_net_stop();
	online_net.state = state;
	return state;
}

int online_net_open(void)
{
	SOCKADDR_IN address;
	int length = sizeof(address);
	u_long yes = 1;

	online_net.socket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	if (online_net.socket == INVALID_SOCKET)
		return 0;
	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_port = htons(online_net.local_port);
	if (bind(online_net.socket, (const struct sockaddr *)&address, sizeof(address)) ||
		ioctlsocket(online_net.socket, FIONBIO, &yes) ||
		getsockname(online_net.socket, (struct sockaddr *)&address, &length))
		return 0;
	online_net.local_port = ntohs(address.sin_port);
	return 1;
}

/* the console's network, for whoever needs it: started with the first, stopped after the last */
int online_net_users = 0;

int online_net_up(void)
{
	XNetStartupParams parameters;
	WSADATA data;

	if (online_net_users)
	{
		online_net_users++;
		return 1;
	}
	memset(&parameters, 0, sizeof(parameters));
	parameters.cfgSizeOfStruct = sizeof(parameters);
	parameters.cfgFlags = XNET_STARTUP_BYPASS_SECURITY;
	if (XNetStartup(&parameters))
		return 0;
	if (WSAStartup(MAKEWORD(2, 2), &data))
	{
		XNetCleanup();
		return 0;
	}
	online_net_users = 1;
	return 1;
}

void online_net_down(void)
{
	if (!online_net_users || --online_net_users)
		return;
	WSACleanup();
	XNetCleanup();
}

int online_net_start(const char *server, uint16_t port, const uint8_t fallback[4], uint16_t local_port)
{
	if (online_net.state == ONLINE_NET_STARTING || online_net.state == ONLINE_NET_READY)
		return online_net.state;
	memset(&online_net, 0, sizeof(online_net));
	online_net.socket = INVALID_SOCKET;
	online_net.name = server;
	online_net.server.port = port;
	online_net.local_port = local_port;
	memcpy(online_net.fallback, fallback, 4);

	if (!online_net_up())
	{
		online_net.state = ONLINE_NET_FAILED;
		return online_net.state;
	}
	online_net.since = GetTickCount();
	online_net.state = ONLINE_NET_STARTING;
	return online_net.state;
}

int online_net_poll(void)
{
	DWORD waited, kind;

	if (online_net.state != ONLINE_NET_STARTING)
		return online_net.state;
	waited = GetTickCount() - online_net.since;

	if (online_net.socket == INVALID_SOCKET)
	{
		if (!(XNetGetEthernetLinkStatus() & XNET_ETHERNET_LINK_ACTIVE))
			return waited > 3000 ? online_net_fail(ONLINE_NET_NO_CABLE) : online_net.state;
		kind = XNetGetTitleXnAddr(&online_net.address);
		if (kind == XNET_GET_XNADDR_PENDING || !online_net.address.ina.s_addr)
			return waited > ONLINE_NET_ADDRESS_MS ? online_net_fail(ONLINE_NET_NO_ADDRESS) : online_net.state;
		if (!online_net_open())
			return online_net_fail(ONLINE_NET_FAILED);
		online_net.since = GetTickCount();
		if (!online_net.name[0] || XNetDnsLookup(online_net.name, NULL, &online_net.lookup))
			online_net.lookup = NULL;
		return online_net.state;
	}

	if (online_net.lookup && online_net.lookup->iStatus == WSAEINPROGRESS && waited < ONLINE_NET_DNS_MS)
		return online_net.state;
	if (online_net.lookup && online_net.lookup->iStatus == 0 && online_net.lookup->cina)
		memcpy(online_net.server.ip, &online_net.lookup->aina[0], 4);
	else
		memcpy(online_net.server.ip, online_net.fallback, 4);
	if (online_net.lookup)
	{
		XNetDnsRelease(online_net.lookup);
		online_net.lookup = NULL;
	}
	if (!online_net.server.ip[0])
		return online_net_fail(ONLINE_NET_NO_NAME);
	online_net.state = ONLINE_NET_READY;
	return online_net.state;
}

void online_net_config(np_config *config)
{
	config->platform.user = NULL;
	config->platform.milliseconds = online_net_milliseconds;
	config->platform.random = online_net_random;
	config->platform.send = online_net_send;
	config->platform.receive = online_net_receive;
	config->server = online_net.server;
	memcpy(config->local.ip, &online_net.address.ina, 4);
	config->local.port = online_net.local_port;
}

void online_net_stop(void)
{
	if (online_net.state != ONLINE_NET_STARTING && online_net.state != ONLINE_NET_READY)
		return;
	if (online_net.lookup)
		XNetDnsRelease(online_net.lookup);
	online_net.lookup = NULL;
	if (online_net.socket != INVALID_SOCKET)
		closesocket(online_net.socket);
	online_net.socket = INVALID_SOCKET;
	online_net_down();
	online_net.state = ONLINE_NET_OFF;
}
