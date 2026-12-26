/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

NETPLAY.C: see netplay.h, and ../PROTOCOL.md for the wire format. */

#include "netplay.h"
#include "monocypher/monocypher.h"

#include <string.h>

enum
{
	VERSION = 1,
	HELLO = 1, CHALLENGE, ENTER, ENTERED, ERROR_, KEEP, STATE, LEAVE, RELAY, RELAYED, DIRECT,

	HELLO_SIZE = 64, CHALLENGE_SIZE = 34, ENTER_SIZE = 97, ENTERED_SIZE = 30, ERROR_SIZE = 13,
	KEEP_SIZE = 36, STATE_SIZE = 13, STATE_PEER_SIZE = 46, LEAVE_SIZE = 20,

	/* sealed: source, destination, counter, tag; then the ciphertext */
	SEAL_AD = 10, SEAL_SIZE = SEAL_AD + 16,
	RELAY_HEADER = 21, RELAYED_HEADER = 5, DIRECT_HEADER = 4,

	/* sealed messages' kinds, each followed by the acknowledgements */
	PING = 0, PONG, UNRELIABLE, RELIABLE, ACKNOWLEDGE, BYE,
	INNER_HEADER = 7,

	IDLE = 0, ENTERING, IN_ROOM,

	ENTER_TIMEOUT = 10000, ASK_INTERVAL = 500, KEEP_INTERVAL = 2000, SERVER_TIMEOUT = 20000,
	PEER_TIMEOUT = 10000, DIRECT_TIMEOUT = 3000,
	PROBE_INTERVAL = 250, PROBE_TIME = 10000, SLOW_PROBE_INTERVAL = 5000, PING_INTERVAL = 1000,
	DATAGRAMS_PER_POLL = 64
};

typedef char window_fits_acknowledgement_bits[NP_WINDOW >= 1 && NP_WINDOW <= 32 ? 1 : -1];

/* 32 characters: no I, O, 0 or 1 to misread off a television */
static const char alphabet[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
static const char key_label[] = "hxnp1 keys";

/* ---------- bytes */

static void put16(uint8_t *to, uint16_t value)
{
	to[0] = (uint8_t)value;
	to[1] = (uint8_t)(value >> 8);
}

static void put32(uint8_t *to, uint32_t value)
{
	put16(to, (uint16_t)value);
	put16(to + 2, (uint16_t)(value >> 16));
}

static uint16_t get16(const uint8_t *from)
{
	return (uint16_t)(from[0] | from[1] << 8);
}

static uint32_t get32(const uint8_t *from)
{
	return (uint32_t)get16(from) | (uint32_t)get16(from + 2) << 16;
}

static int same_address(const np_address *a, const np_address *b)
{
	return a->port == b->port && !memcmp(a->ip, b->ip, 4);
}

static uint32_t now_of(const netplay *net)
{
	return net->config.platform.milliseconds(net->config.platform.user);
}

static uint8_t *begin(netplay *net, int type, int size)
{
	memset(net->packet, 0, (size_t)size);
	net->packet[0] = 'H';
	net->packet[1] = 'X';
	net->packet[2] = VERSION;
	net->packet[3] = (uint8_t)type;
	return net->packet;
}

static void transmit(netplay *net, const np_address *to, int size)
{
	net->config.platform.send(net->config.platform.user, to, net->packet, size);
}

/* ---------- the code */

static int code_value(char character)
{
	int index;

	if (character >= 'a' && character <= 'z')
		character = (char)(character - 'a' + 'A');
	for (index = 0; index < 32; index++)
	{
		if (alphabet[index] == character)
			return index;
	}
	return -1;
}

/* The first four characters name the room; the server is never told the other
eight. What it holds instead (the verifier) and what goes into the consoles'
keys both come out of Argon2, so that guessing the eight is slow. */
static void stretch_code(netplay *net, const char *characters, void *work)
{
	crypto_argon2_config config;
	crypto_argon2_inputs inputs;
	uint8_t salt[16], secret[8], output[48];

	memset(salt, 0, sizeof(salt));
	memcpy(salt, "hxnp1", 5);
	memcpy(salt + 5, characters, 4);
	put32(salt + 9, net->config.title);
	memcpy(secret, characters + 4, 8);
	memcpy(net->room, characters, 4);

	config.algorithm = CRYPTO_ARGON2_ID;
	config.nb_blocks = NP_WORK_SIZE / 1024;
	config.nb_passes = 3;
	config.nb_lanes = 1;
	inputs.pass = secret;
	inputs.salt = salt;
	inputs.pass_size = sizeof(secret);
	inputs.salt_size = sizeof(salt);
	crypto_argon2(output, sizeof(output), work, config, inputs, crypto_argon2_no_extras);
	memcpy(net->join_secret, output, 32);
	memcpy(net->verifier, output + 32, 16);
	crypto_wipe(secret, sizeof(secret));
	crypto_wipe(output, sizeof(output));
}

static int start(netplay *net, const np_config *config)
{
	const np_platform *platform = &config->platform;

	memset(net, 0, sizeof(*net));
	if (!platform->milliseconds || !platform->random || !platform->send || !platform->receive)
		return 0;
	net->config = *config;
	if (!platform->random(platform->user, net->secret_key, 32) || !platform->random(platform->user, net->nonce, 8))
		return 0;
	crypto_x25519_public_key(net->public_key, net->secret_key);
	return 1;
}

static void enter(netplay *net)
{
	net->state = ENTERING;
	net->started = now_of(net);
	net->asked = net->started - ASK_INTERVAL;
}

int np_host(netplay *net, const np_config *config, void *work, char code[NP_CODE_SIZE])
{
	uint8_t bytes[12];
	char characters[12];
	int index, at = 0;

	if (config->players < 2 || config->players > NP_MAX_PEERS + 1 || !start(net, config))
		return 0;
	if (!config->platform.random(config->platform.user, bytes, sizeof(bytes)))
		return 0;
	for (index = 0; index < 12; index++)
	{
		characters[index] = alphabet[bytes[index] & 31];
		if (index == 4 || index == 8)
			code[at++] = '-';
		code[at++] = characters[index];
	}
	code[at] = 0;
	net->hosting = 1;
	stretch_code(net, characters, work);
	enter(net);
	return 1;
}

int np_join(netplay *net, const np_config *config, void *work, const char *code)
{
	char characters[12];
	int count = 0, value;

	for (; *code; code++)
	{
		if (*code == '-' || *code == ' ')
			continue;
		value = code_value(*code);
		if (value < 0 || count == 12)
			return 0;
		characters[count++] = alphabet[value];
	}
	if (count != 12 || !start(net, config))
		return 0;
	stretch_code(net, characters, work);
	enter(net);
	return 1;
}

/* ---------- peers */

static np_peer *find_peer(netplay *net, int slot)
{
	int index;

	for (index = 0; index < NP_MAX_PEERS; index++)
	{
		np_peer *peer = &net->peers[index];

		if (peer->used && !peer->dead && peer->slot == slot)
			return peer;
	}
	return NULL;
}

static void lose_peer(np_peer *peer)
{
	peer->dead = 1;
	peer->left_due = peer->joined;
	peer->joined = 0;
	/* (the public key stays: the same one is not taken a second time) */
	crypto_wipe(peer->send_key, 32);
	crypto_wipe(peer->receive_key, 32);
}

/* Both keys go in with the shared secret, and so does what only holders of
the whole code know: a server that swapped the public keys for its own would
derive different keys from both consoles. */
static void agree_keys(netplay *net, np_peer *peer)
{
	crypto_blake2b_ctx hash;
	uint8_t shared[32], keys[64], title[4];
	int first = net->slot < peer->slot;

	crypto_x25519(shared, net->secret_key, peer->public_key);
	put32(title, net->config.title);
	crypto_blake2b_init(&hash, 64);
	crypto_blake2b_update(&hash, (const uint8_t *)key_label, sizeof(key_label) - 1);
	crypto_blake2b_update(&hash, shared, 32);
	crypto_blake2b_update(&hash, net->join_secret, 32);
	crypto_blake2b_update(&hash, first ? net->public_key : peer->public_key, 32);
	crypto_blake2b_update(&hash, first ? peer->public_key : net->public_key, 32);
	crypto_blake2b_update(&hash, (const uint8_t *)net->room, 4);
	crypto_blake2b_update(&hash, title, 4);
	crypto_blake2b_final(&hash, keys);
	memcpy(peer->send_key, first ? keys : keys + 32, 32);
	memcpy(peer->receive_key, first ? keys + 32 : keys, 32);
	crypto_wipe(shared, sizeof(shared));
	crypto_wipe(keys, sizeof(keys));
}

/* size bytes of net->plain from INNER_HEADER on; to is NULL for the relay */
static void send_sealed(netplay *net, np_peer *peer, int kind, int size, const np_address *to)
{
	int header = to ? DIRECT_HEADER : RELAY_HEADER;
	uint8_t *packet = begin(net, to ? DIRECT : RELAY, header + SEAL_SIZE), *sealed = packet + header;
	uint8_t nonce[24];
	uint32_t bits = 0;
	int index;

	for (index = 0; index < NP_WINDOW; index++)
	{
		uint16_t sequence = (uint16_t)(peer->receive_next + index);
		const np_message *message = &peer->incoming[sequence % NP_WINDOW];

		if (message->used && message->sequence == sequence)
			bits |= (uint32_t)1 << index;
	}
	net->plain[0] = (uint8_t)kind;
	put16(net->plain + 1, peer->receive_next);
	put32(net->plain + 3, bits);
	peer->acknowledge_due = 0;

	if (!to)
	{
		memcpy(packet + 4, net->token, 16);
		packet[20] = peer->slot;
	}
	net->send_counter++;
	sealed[0] = (uint8_t)net->slot;
	sealed[1] = peer->slot;
	put32(sealed + 2, (uint32_t)net->send_counter);
	put32(sealed + 6, (uint32_t)(net->send_counter >> 32));
	memset(nonce, 0, sizeof(nonce));
	memcpy(nonce, sealed + 2, 8);
	crypto_aead_lock(sealed + SEAL_SIZE, sealed + SEAL_AD, peer->send_key, nonce, sealed, SEAL_AD,
		net->plain, (size_t)(INNER_HEADER + size));
	transmit(net, to ? to : &net->config.server, header + SEAL_SIZE + INNER_HEADER + size);
}

static const np_address *path_of(const np_peer *peer)
{
	return peer->direct ? &peer->path : NULL;
}

static void send_ping(netplay *net, np_peer *peer, uint32_t now, const np_address *to)
{
	put32(net->plain + INNER_HEADER, now);
	send_sealed(net, peer, PING, 4, to);
}

static void send_message(netplay *net, np_peer *peer, np_message *message, uint32_t now)
{
	message->sent = now;
	if (message->tries < 255)
		message->tries++;
	put16(net->plain + INNER_HEADER, message->sequence);
	memcpy(net->plain + INNER_HEADER + 2, message->data, message->size);
	send_sealed(net, peer, RELIABLE, 2 + message->size, path_of(peer));
}

static void take_acknowledgements(np_peer *peer, uint16_t next, uint32_t bits)
{
	int index;

	/* (one that claims what was never sent is ignored) */
	if ((uint16_t)(next - peer->remote_next) <= (uint16_t)(peer->send_next - peer->remote_next))
		peer->remote_next = next;
	for (index = 0; index < NP_WINDOW; index++)
	{
		np_message *message = &peer->outgoing[index];
		uint16_t ahead = (uint16_t)(message->sequence - next);

		if (message->used && ((int16_t)ahead < 0 || (ahead < 32 && (bits >> ahead & 1))))
			message->used = 0;
	}
}

static int already_received(np_peer *peer, uint64_t counter)
{
	uint64_t behind;

	if (counter > peer->receive_counter)
	{
		uint64_t ahead = counter - peer->receive_counter;

		peer->replay = ahead < 64 ? peer->replay << ahead | 1 : 1;
		peer->receive_counter = counter;
		return 0;
	}
	behind = peer->receive_counter - counter;
	if (behind >= 64 || (peer->replay >> behind & 1))
		return 1;
	peer->replay |= (uint64_t)1 << behind;
	return 0;
}

/* from is NULL when it came through the relay. Nonzero for an event. */
static int receive_sealed(netplay *net, const uint8_t *sealed, int size, const np_address *from, np_event *event)
{
	uint32_t now = now_of(net);
	uint8_t nonce[24];
	np_peer *peer;
	uint8_t *body = net->plain + INNER_HEADER;
	int kind;

	if (size < SEAL_SIZE + INNER_HEADER || sealed[1] != net->slot)
		return 0;
	peer = find_peer(net, sealed[0]);
	if (!peer)
		return 0;
	memset(nonce, 0, sizeof(nonce));
	memcpy(nonce, sealed + 2, 8);
	size -= SEAL_SIZE;
	if (crypto_aead_unlock(net->plain, sealed + SEAL_AD, peer->receive_key, nonce, sealed, SEAL_AD,
		sealed + SEAL_SIZE, (size_t)size))
		return 0;
	if (already_received(peer, (uint64_t)get32(sealed + 6) << 32 | get32(sealed + 2)))
		return 0;

	kind = net->plain[0];
	size -= INNER_HEADER;
	peer->heard = now;
	if (from && peer->direct && same_address(from, &peer->path))
		peer->direct_heard = now;
	take_acknowledgements(peer, get16(net->plain + 1), get32(net->plain + 3));

	if (kind == PING && size == 4)
	{
		/* back the way it came, which is what proves a way works */
		send_sealed(net, peer, PONG, 4, from);
		/* An address the server did not know of: a router that gives its
		console another port for each destination. Only this end can find out
		whether it works both ways, by asking there itself. */
		if (from && !peer->direct)
			send_ping(net, peer, now, from);
	}
	else if (kind == PONG && size == 4)
	{
		uint32_t rtt = now - get32(body);

		if (rtt < PEER_TIMEOUT)
			peer->rtt = peer->rtt ? (peer->rtt * 7 + rtt) / 8 : rtt;
		if (from && !peer->direct)
		{
			peer->direct = 1;
			peer->path = *from;
			peer->direct_heard = now;
		}
	}
	else if (kind == RELIABLE && size >= 2 && size <= 2 + NP_MAX_MESSAGE)
	{
		uint16_t sequence = get16(body);

		if ((uint16_t)(sequence - peer->receive_next) < NP_WINDOW)
		{
			np_message *message = &peer->incoming[sequence % NP_WINDOW];

			if (!message->used)
			{
				message->used = 1;
				message->sequence = sequence;
				message->size = (uint16_t)(size - 2);
				memcpy(message->data, body + 2, message->size);
			}
		}
		peer->acknowledge_due = 1;
	}
	else if (kind == BYE)
	{
		lose_peer(peer);
		return 0;
	}

	if (!peer->joined)
	{
		peer->joined = 1;
		event->type = NP_EVENT_PEER_JOINED;
		event->peer = peer->slot;
		return 1;
	}
	if (kind == UNRELIABLE && size <= NP_MAX_MESSAGE)
	{
		/* (its own copy, so that the game can answer while it reads it) */
		memcpy(net->delivered, body, (size_t)size);
		event->type = NP_EVENT_MESSAGE;
		event->peer = peer->slot;
		event->data = net->delivered;
		event->size = size;
		return 1;
	}
	return 0;
}

/* ---------- the server */

static void send_enter(netplay *net)
{
	uint8_t *packet;

	if (!net->have_cookie)
	{
		packet = begin(net, HELLO, HELLO_SIZE);
		memcpy(packet + 4, net->nonce, 8);
		transmit(net, &net->config.server, HELLO_SIZE);
		return;
	}
	packet = begin(net, ENTER, ENTER_SIZE);
	memcpy(packet + 4, net->nonce, 8);
	memcpy(packet + 12, net->cookie, 16);
	packet[28] = net->hosting ? 1 : 2;
	packet[29] = net->config.relay_only ? 1 : 0;
	put32(packet + 30, net->config.title);
	put32(packet + 34, net->config.build);
	memcpy(packet + 38, net->room, 4);
	memcpy(packet + 42, net->verifier, 16);
	memcpy(packet + 58, net->public_key, 32);
	memcpy(packet + 90, net->config.local.ip, 4);
	put16(packet + 94, net->config.local.port);
	packet[96] = (uint8_t)net->config.players;
	transmit(net, &net->config.server, ENTER_SIZE);
}

static void send_keep(netplay *net, uint32_t now)
{
	uint8_t *packet = begin(net, KEEP, KEEP_SIZE);

	net->kept = now;
	memcpy(packet + 4, net->cookie, 16);
	memcpy(packet + 20, net->token, 16);
	transmit(net, &net->config.server, KEEP_SIZE);
}

static void read_address(np_address *address, const uint8_t *from)
{
	memcpy(address->ip, from, 4);
	address->port = get16(from + 4);
}

static void receive_state(netplay *net, const uint8_t *packet, int size, uint32_t now)
{
	int count = packet[12], index, other;

	if (size < STATE_SIZE + count * STATE_PEER_SIZE)
		return;
	net->stated = now;
	net->server_lost = 0;
	/* Only ever adds: a peer that leaves says so itself or goes quiet, so
	losing the server does not end a game between two that reach each other. */
	for (index = 0; index < count; index++)
	{
		const uint8_t *entry = packet + STATE_SIZE + index * STATE_PEER_SIZE;
		np_peer *known = NULL, *room = NULL, *occupant;

		if (entry[0] == net->slot)
			continue;
		for (other = 0; other < NP_MAX_PEERS; other++)
		{
			np_peer *peer = &net->peers[other];

			if (peer->used && !memcmp(peer->public_key, entry + 2, 32))
				known = peer;
			else if (!room && (!peer->used || (peer->dead && !peer->left_due)))
				room = peer;
		}
		if (!known)
		{
			occupant = find_peer(net, entry[0]);
			if (occupant)
			{
				/* somebody new in its place: added by the next STATE */
				lose_peer(occupant);
				continue;
			}
			if (!room)
				continue;
			known = room;
			memset(known, 0, sizeof(*known));
			known->used = 1;
			known->slot = entry[0];
			memcpy(known->public_key, entry + 2, 32);
			known->added = known->heard = now;
			known->pinged = now - PROBE_INTERVAL;
			agree_keys(net, known);
		}
		read_address(&known->outside, entry + 34);
		read_address(&known->inside, entry + 40);
	}
}

static int receive_server(netplay *net, const uint8_t *packet, int size, np_event *event)
{
	uint32_t now = now_of(net);

	if (packet[3] == RELAYED)
	{
		if (net->state != IN_ROOM || size <= RELAYED_HEADER || packet[4] != packet[RELAYED_HEADER])
			return 0;
		return receive_sealed(net, packet + RELAYED_HEADER, size - RELAYED_HEADER, NULL, event);
	}
	/* the rest repeat a number only the server was told */
	if (size < 12 || memcmp(packet + 4, net->nonce, 8))
		return 0;
	if (packet[3] == CHALLENGE && size >= CHALLENGE_SIZE)
	{
		memcpy(net->cookie, packet + 12, 16);
		net->have_cookie = 1;
		if (net->state == ENTERING)
		{
			net->asked = now;
			send_enter(net);
		}
		else
			send_keep(net, now);
	}
	else if (packet[3] == ENTERED && size >= ENTERED_SIZE && net->state == ENTERING)
	{
		net->slot = packet[12];
		memcpy(net->token, packet + 14, 16);
		net->state = IN_ROOM;
		net->stated = now;
		send_keep(net, now);
		event->type = NP_EVENT_READY;
		return 1;
	}
	else if (packet[3] == ERROR_ && size >= ERROR_SIZE && net->state == ENTERING)
	{
		net->state = IDLE;
		event->type = NP_EVENT_FAILED;
		event->error = (np_error)packet[12];
		return 1;
	}
	else if (packet[3] == STATE && size >= STATE_SIZE && net->state == IN_ROOM)
		receive_state(net, packet, size, now);
	return 0;
}

/* ---------- each frame */

static int real_address(const np_address *address)
{
	return address->port != 0;
}

static void tend_peer(netplay *net, np_peer *peer, uint32_t now)
{
	int index;
	uint32_t interval;

	if (now - peer->heard > PEER_TIMEOUT)
	{
		lose_peer(peer);
		return;
	}
	if (peer->direct && now - peer->direct_heard > DIRECT_TIMEOUT)
	{
		/* the relay again, and look for a way through afresh */
		peer->direct = 0;
		peer->added = now;
	}

	if (peer->direct)
	{
		if (now - peer->pinged >= PING_INTERVAL)
		{
			peer->pinged = now;
			send_ping(net, peer, now, &peer->path);
		}
	}
	else
	{
		interval = now - peer->added < PROBE_TIME ? PROBE_INTERVAL : PING_INTERVAL;
		if (now - peer->pinged >= interval)
		{
			peer->pinged = now;
			if (interval == PROBE_INTERVAL || now % SLOW_PROBE_INTERVAL < PING_INTERVAL)
			{
				if (real_address(&peer->inside))
					send_ping(net, peer, now, &peer->inside);
				if (real_address(&peer->outside))
					send_ping(net, peer, now, &peer->outside);
			}
			send_ping(net, peer, now, NULL);
		}
	}

	for (index = 0; index < NP_WINDOW; index++)
	{
		np_message *message = &peer->outgoing[index];
		uint32_t wait = peer->rtt * 2 < 100 ? 100 : peer->rtt * 2;

		wait <<= message->tries > 4 ? 3 : message->tries > 1 ? message->tries - 1 : 0;
		if (message->used && now - message->sent >= (wait > 1000 ? 1000 : wait))
			send_message(net, peer, message, now);
	}
	if (peer->acknowledge_due)
		send_sealed(net, peer, ACKNOWLEDGE, 0, path_of(peer));
}

int np_poll(netplay *net, np_event *event)
{
	/* (its own buffer: net->packet is what replies are built in) */
	uint8_t datagram[1500];
	np_address from;
	uint32_t now;
	int index, count, size;

	memset(event, 0, sizeof(*event));
	if (net->state == IDLE)
		return 0;

	for (index = 0; index < NP_MAX_PEERS; index++)
	{
		np_peer *peer = &net->peers[index];
		np_message *message = &peer->incoming[peer->receive_next % NP_WINDOW];

		if (peer->left_due)
		{
			peer->left_due = 0;
			event->type = NP_EVENT_PEER_LEFT;
			event->peer = peer->slot;
			return 1;
		}
		if (peer->used && peer->joined && message->used && message->sequence == peer->receive_next)
		{
			message->used = 0;
			peer->receive_next++;
			peer->acknowledge_due = 1;
			event->type = NP_EVENT_MESSAGE;
			event->peer = peer->slot;
			event->reliable = 1;
			event->data = message->data;
			event->size = message->size;
			return 1;
		}
	}

	for (count = 0; count < DATAGRAMS_PER_POLL; count++)
	{
		int happened = 0;

		size = net->config.platform.receive(net->config.platform.user, &from, datagram, sizeof(datagram));
		if (size <= 0)
			break;
		if (size < 4 || datagram[0] != 'H' || datagram[1] != 'X' || datagram[2] != VERSION)
			continue;
		if (same_address(&from, &net->config.server))
			happened = receive_server(net, datagram, size, event);
		else if (datagram[3] == DIRECT && net->state == IN_ROOM)
			happened = receive_sealed(net, datagram + DIRECT_HEADER, size - DIRECT_HEADER, &from, event);
		if (happened)
			return 1;
	}

	now = now_of(net);
	if (net->state == ENTERING)
	{
		if (now - net->started > ENTER_TIMEOUT)
		{
			net->state = IDLE;
			event->type = NP_EVENT_FAILED;
			event->error = NP_ERROR_NO_SERVER;
			return 1;
		}
		if (now - net->asked >= ASK_INTERVAL)
		{
			net->asked = now;
			send_enter(net);
		}
		return 0;
	}

	if (now - net->kept >= KEEP_INTERVAL)
		send_keep(net, now);
	for (index = 0; index < NP_MAX_PEERS; index++)
	{
		if (net->peers[index].used && !net->peers[index].dead)
			tend_peer(net, &net->peers[index], now);
	}
	if (!net->server_lost && now - net->stated > SERVER_TIMEOUT)
	{
		net->server_lost = 1;
		event->type = NP_EVENT_FAILED;
		event->error = NP_ERROR_GONE;
		return 1;
	}
	/* what the receive loop left ready to hand out */
	for (index = 0; index < NP_MAX_PEERS; index++)
	{
		np_peer *peer = &net->peers[index];
		const np_message *message = &peer->incoming[peer->receive_next % NP_WINDOW];

		if (peer->left_due || (peer->used && peer->joined && message->used && message->sequence == peer->receive_next))
			return np_poll(net, event);
	}
	return 0;
}

int np_send(netplay *net, int slot, int reliable, const void *data, int size)
{
	np_peer *peer = net->state == IN_ROOM ? find_peer(net, slot) : NULL;

	if (!peer || !peer->joined || size < 0 || size > NP_MAX_MESSAGE)
		return 0;
	if (reliable)
	{
		np_message *message = &peer->outgoing[peer->send_next % NP_WINDOW];

		if ((uint16_t)(peer->send_next - peer->remote_next) >= NP_WINDOW || message->used)
			return 0;
		message->used = 1;
		message->tries = 0;
		message->sequence = peer->send_next++;
		message->size = (uint16_t)size;
		memcpy(message->data, data, (size_t)size);
		send_message(net, peer, message, now_of(net));
		return 1;
	}
	memcpy(net->plain + INNER_HEADER, data, (size_t)size);
	send_sealed(net, peer, UNRELIABLE, size, path_of(peer));
	return 1;
}

void np_leave(netplay *net)
{
	int index, times;

	if (net->state == IN_ROOM)
	{
		/* (three times, as nothing answers it; lost all the same, the
		others notice the silence) */
		for (times = 0; times < 3; times++)
		{
			for (index = 0; index < NP_MAX_PEERS; index++)
			{
				if (net->peers[index].used && !net->peers[index].dead)
					send_sealed(net, &net->peers[index], BYE, 0, path_of(&net->peers[index]));
			}
		}
		memcpy(begin(net, LEAVE, LEAVE_SIZE) + 4, net->token, 16);
		transmit(net, &net->config.server, LEAVE_SIZE);
	}
	crypto_wipe(net, sizeof(*net));
}

int np_slot(const netplay *net)
{
	return net->slot;
}

int np_is_direct(const netplay *net, int slot)
{
	const np_peer *peer = find_peer((netplay *)net, slot);

	return peer && peer->direct;
}

uint32_t np_rtt(const netplay *net, int slot)
{
	const np_peer *peer = find_peer((netplay *)net, slot);

	return peer ? peer->rtt : 0;
}
