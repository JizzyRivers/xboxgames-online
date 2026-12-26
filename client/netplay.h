/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

NETPLAY.H

Online co-op for original Xbox games: a room code, an encrypted channel
between every pair of consoles, straight to each other when their routers
allow it and through the netplay server when they do not.

No allocation, threads or OS calls: the game gives it a socket, a clock and
random bytes (np_platform) and calls np_poll once a frame from one thread.
C89 apart from <stdint.h>. Wire format: ../PROTOCOL.md. */

#ifndef NETPLAY_H
#define NETPLAY_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the other consoles in a room: raise for more than four players */
#ifndef NP_MAX_PEERS
#define NP_MAX_PEERS 3
#endif
/* reliable messages in flight per peer (at most 32) */
#ifndef NP_WINDOW
#define NP_WINDOW 16
#endif

#define NP_MAX_MESSAGE 1024   /* bytes in one np_send */
#define NP_CODE_SIZE 15       /* "ABCD-EFGH-JKLM" and its terminator */
/* scratch for np_host and np_join only, 4-byte aligned; free it afterwards */
#define NP_WORK_SIZE (1024 * 1024)

typedef struct np_address
{
	uint8_t ip[4];
	uint16_t port;        /* host byte order */
} np_address;

typedef struct np_platform
{
	void *user;
	uint32_t (*milliseconds)(void *user);
	/* must be a cryptographic source (XNetRandom, /dev/urandom): the
	encryption is only as good as this. Nonzero for success. */
	int (*random)(void *user, void *buffer, int size);
	void (*send)(void *user, const np_address *to, const void *data, int size);
	/* must not block; the datagram's size, or 0 for none waiting */
	int (*receive)(void *user, np_address *from, void *buffer, int capacity);
} np_platform;

typedef struct np_config
{
	np_platform platform;
	np_address server;
	np_address local;     /* this console's LAN address and port, or zeros */
	uint32_t title;       /* the game's title ID */
	uint32_t build;       /* consoles with different builds cannot meet */
	int players;          /* the room's size, this console included */
	int relay_only;       /* the host's choice: hide players' addresses */
} np_config;

typedef enum np_event_type
{
	NP_EVENT_NONE,
	NP_EVENT_READY,       /* in the room; the code can be given out */
	/* could not enter; or, in a room, NP_ERROR_GONE: the server was lost, so
	nobody new can join, but peers reached directly carry on */
	NP_EVENT_FAILED,
	NP_EVENT_PEER_JOINED, /* peer can be sent to */
	NP_EVENT_PEER_LEFT,   /* peer left, or was not heard from */
	NP_EVENT_MESSAGE      /* data, size: valid until the next np_poll */
} np_event_type;

typedef enum np_error
{
	NP_OK = 0,
	NP_ERROR_VERSION = 1, NP_ERROR_BAD_CODE, NP_ERROR_FULL, NP_ERROR_BUSY,
	NP_ERROR_ROOM_TAKEN, NP_ERROR_TITLE, NP_ERROR_BUILD, NP_ERROR_GONE,
	NP_ERROR_NO_SERVER = 100
} np_error;

typedef struct np_event
{
	np_event_type type;
	int peer;             /* its slot: the host is always 0 */
	int reliable;
	const uint8_t *data;
	int size;
	np_error error;
} np_event;

typedef struct np_message
{
	uint32_t sent;
	uint16_t sequence;
	uint16_t size;
	uint8_t used;
	uint8_t tries;
	uint8_t data[NP_MAX_MESSAGE];
} np_message;

typedef struct np_peer
{
	uint8_t used, joined, slot, direct;
	uint8_t dead, left_due;   /* gone, and the game yet to be told */
	uint8_t public_key[32], send_key[32], receive_key[32];
	np_address outside, inside, path;
	uint64_t receive_counter, replay;
	uint32_t added, heard, direct_heard, pinged, rtt;
	uint16_t send_next, remote_next, receive_next;
	uint8_t acknowledge_due;
	np_message outgoing[NP_WINDOW], incoming[NP_WINDOW];
} np_peer;

typedef struct netplay
{
	np_config config;
	int state, hosting, slot, server_lost;
	uint32_t started, asked, kept, stated;
	/* one count for every packet sealed with this key pair, whoever it is for:
	a nonce can then never repeat, whatever the server says */
	uint64_t send_counter;
	uint8_t nonce[8], cookie[16], token[16];
	uint8_t secret_key[32], public_key[32];
	uint8_t join_secret[32], verifier[16];
	char room[4];
	int have_cookie;
	np_peer peers[NP_MAX_PEERS];
	uint8_t packet[1500], plain[1500], delivered[NP_MAX_MESSAGE];
} netplay;

/* Open a room. code is what the other players type in. Nonzero if it began;
NP_EVENT_READY or NP_EVENT_FAILED follows from np_poll. Takes a moment (the
code is stretched on purpose): call it from a loading screen. */
int np_host(netplay *net, const np_config *config, void *work, char code[NP_CODE_SIZE]);
/* Enter one. Case, spaces and dashes do not matter. */
int np_join(netplay *net, const np_config *config, void *work, const char *code);

/* Call until it returns 0, every frame, even while the game is paused. */
int np_poll(netplay *net, np_event *event);

/* Reliable messages arrive once and in order; the others at most once, in any
order. Zero when it cannot be taken now (no such peer, or a reliable window
that is full: try again next frame). */
int np_send(netplay *net, int peer, int reliable, const void *data, int size);

void np_leave(netplay *net);

int np_slot(const netplay *net);
/* nonzero if this peer's packets go straight to it, not through the server */
int np_is_direct(const netplay *net, int peer);
uint32_t np_rtt(const netplay *net, int peer);

#ifdef __cplusplus
}
#endif
#endif
