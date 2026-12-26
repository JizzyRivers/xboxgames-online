/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

PLATFORM_POSIX.H: np_platform over BSD sockets, for tests and for native
(Linux) builds of a game. The console's is the same few calls over XNet or
nxdk's lwIP: see INTEGRATING.md. */

#ifndef PLATFORM_POSIX_H
#define PLATFORM_POSIX_H

#include "netplay.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <string.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

typedef struct posix_net { int socket; } posix_net;

static uint32_t posix_milliseconds(void *user)
{
	struct timespec now;

	(void)user;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (uint32_t)((uint64_t)now.tv_sec * 1000 + (uint64_t)now.tv_nsec / 1000000);
}

static int posix_random(void *user, void *buffer, int size)
{
	(void)user;
	return getrandom(buffer, (size_t)size, 0) == size;
}

static void posix_send(void *user, const np_address *to, const void *data, int size)
{
	struct sockaddr_in address;

	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_port = htons(to->port);
	memcpy(&address.sin_addr, to->ip, 4);
	(void)!sendto(((posix_net *)user)->socket, data, (size_t)size, 0, (struct sockaddr *)&address, sizeof(address));
}

static int posix_receive(void *user, np_address *from, void *buffer, int capacity)
{
	struct sockaddr_in address;
	socklen_t length = sizeof(address);
	ssize_t size = recvfrom(((posix_net *)user)->socket, buffer, (size_t)capacity, MSG_DONTWAIT,
		(struct sockaddr *)&address, &length);

	if (size <= 0)
		return 0;
	memcpy(from->ip, &address.sin_addr, 4);
	from->port = ntohs(address.sin_port);
	return (int)size;
}

static int posix_open(posix_net *net, np_platform *platform)
{
	struct sockaddr_in address;

	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	net->socket = socket(AF_INET, SOCK_DGRAM, 0);
	if (net->socket < 0 || bind(net->socket, (struct sockaddr *)&address, sizeof(address)))
		return 0;
	platform->user = net;
	platform->milliseconds = posix_milliseconds;
	platform->random = posix_random;
	platform->send = posix_send;
	platform->receive = posix_receive;
	return 1;
}

/* This machine's LAN address, for consoles behind the same router; once the
server's address is in. */
static void posix_local(const posix_net *net, np_config *config)
{
	struct sockaddr_in address;
	socklen_t length = sizeof(address);
	int probe = socket(AF_INET, SOCK_DGRAM, 0);

	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_port = htons(config->server.port);
	memcpy(&address.sin_addr, config->server.ip, 4);
	/* (connecting a UDP socket sends nothing: it picks the interface) */
	if (!connect(probe, (struct sockaddr *)&address, length) && !getsockname(probe, (struct sockaddr *)&address, &length))
		memcpy(config->local.ip, &address.sin_addr, 4);
	close(probe);
	length = sizeof(address);
	if (!getsockname(net->socket, (struct sockaddr *)&address, &length))
		config->local.port = ntohs(address.sin_port);
}

#endif
