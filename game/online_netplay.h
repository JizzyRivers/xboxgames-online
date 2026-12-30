/* Made by game/make_source.py from client/: change that, not this. */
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

#ifndef ONLINE_NETPLAY_TYPES
#define ONLINE_NETPLAY_TYPES
#include <stddef.h>
#if defined(_MSC_VER) && _MSC_VER < 1600
typedef unsigned char uint8_t;
typedef unsigned short uint16_t;
typedef unsigned int uint32_t;
typedef unsigned __int64 uint64_t;
typedef signed char int8_t;
typedef short int16_t;
typedef int int32_t;
typedef __int64 int64_t;
#else
#include <stdint.h>
#endif
#endif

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
int online_np_host(netplay *net, const np_config *config, void *work, char code[NP_CODE_SIZE]);
/* Enter one. Case, spaces and dashes do not matter. */
int online_np_join(netplay *net, const np_config *config, void *work, const char *code);

/* Call until it returns 0, every frame, even while the game is paused. */
int online_np_poll(netplay *net, np_event *event);

/* Reliable messages arrive once and in order; the others at most once, in any
order. Zero when it cannot be taken now (no such peer, or a reliable window
that is full: try again next frame). */
int online_np_send(netplay *net, int peer, int reliable, const void *data, int size);

void online_np_leave(netplay *net);

int online_np_slot(const netplay *net);
/* nonzero if this peer's packets go straight to it, not through the server */
int online_np_is_direct(const netplay *net, int peer);
uint32_t online_np_rtt(const netplay *net, int peer);

#ifdef __cplusplus
}
#endif
#endif

/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

LOCKSTEP.H

Two consoles running the same game from the same start, telling each other
only what their players press. An update runs when both players' input for it
is there, and not before; so both games stay the same as long as the game
itself is repeatable. Checksums say when it was not.

Each frame:

	while (np_poll(net, &event))
		if (!np_lockstep_receive(&lock, &event)) ...the game's own messages...
	np_lockstep_input(&lock, my_pad);        what is pressed now
	if (np_lockstep_step(&lock, pads))       both players' for this update
	{
		update(pads);
		np_lockstep_check(&lock, checksum_of_the_game());
	}
	np_lockstep_send(&lock);                 also while waiting, or loading
	draw();

What is pressed takes effect `delay` updates later, on both consoles, which is
the time it has to reach the other one. */

#ifndef NETPLAY_LOCKSTEP_H
#define NETPLAY_LOCKSTEP_H


#ifdef __cplusplus
extern "C" {
#endif

#define NP_LOCKSTEP_INPUT 16     /* the most bytes of input per update */
#define NP_LOCKSTEP_DELAY 20     /* the most updates of delay */
#define NP_LOCKSTEP_RING 64      /* a power of two, over twice the delay */

typedef struct np_lockstep
{
	netplay *net;
	int peer, size, delay;
	uint32_t round;              /* which start: a level, a restart */
	uint32_t tick;               /* the next update */
	uint32_t given;              /* our input is in for every update below */
	uint32_t taken;              /* the peer has ours for every one below */
	uint32_t heard;              /* we have the peer's for every one below */
	uint32_t checked;            /* our checksums are in for every one below */
	int desynced;
	uint32_t desync_tick;        /* the first update that differed */
	uint8_t ours[NP_LOCKSTEP_RING][NP_LOCKSTEP_INPUT];
	uint8_t theirs[NP_LOCKSTEP_RING][NP_LOCKSTEP_INPUT];
	uint32_t our_sums[NP_LOCKSTEP_RING];
	uint32_t their_sums[NP_LOCKSTEP_RING];
	uint32_t their_sum_ticks[NP_LOCKSTEP_RING]; /* plus one; 0 for none */
} np_lockstep;

/* The delay that suits a connection. The two consoles' may differ. */
int online_np_lockstep_delay(uint32_t rtt, int milliseconds_per_update);

/* At every start both consoles make together (a level loaded, a checkpoint
restarted), with the same round, one more each time. Loading may take longer
on one: the other waits in np_lockstep_step. No input is all zeros, and that
is what both players press for the first `delay` updates. */
int online_np_lockstep_start(np_lockstep *lock, netplay *net, int peer, int input_size, int delay, uint32_t round);

/* Nonzero if the message was lockstep's own (they start with 0xFF). */
int online_np_lockstep_receive(np_lockstep *lock, const np_event *event);
/* Once a frame: ignored while enough is already given, so a console that waits
does not pile up input. */
void online_np_lockstep_input(np_lockstep *lock, const void *input);
/* Nonzero when the update can run: inputs[0] is the host's (slot 0). */
int online_np_lockstep_step(np_lockstep *lock, uint8_t inputs[2][NP_LOCKSTEP_INPUT]);
/* After each update that ran. */
void online_np_lockstep_check(np_lockstep *lock, uint32_t checksum);
void online_np_lockstep_send(np_lockstep *lock);

#ifdef __cplusplus
}
#endif
#endif

/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

LINK.H

Links a console to somebody's account on xboxhomebrew.store, once, for every
game on it. The console shows six letters, its owner types them in at
xboxhomebrew.store/account, and both ends work out the same secret. What the
console sends in is signed with it from then on.

No allocation, sockets or files in here: this writes what to send and reads
what came back (plain HTTP will do, see client/http.h for a small one), and
the text of LINK_FILE. Wire format: ../LINKING.md. */

#ifndef LINK_H
#define LINK_H


#ifdef __cplusplus
extern "C" {
#endif

/* where every game looks for it. The folder has to be made first */
#define LINK_FOLDER "E:\\XboxHomebrew"
#define LINK_FILE LINK_FOLDER "\\link.txt"
#define LINK_HOST "api.xboxhomebrew.store"
#define LINK_START "/api/link/v1/start"   /* POST, link_ask's text */
#define LINK_POLL "/api/link/v1/poll/"    /* GET, link_try.ticket after it */
/* seconds between polls; a code is good for ten minutes */
#define LINK_WAIT 3

typedef struct link_account
{
	char id[5];           /* the console's name with the store */
	char secret[17];
	char user[64];        /* whose it is, UTF-8 */
} link_account;

typedef struct link_try
{
	uint8_t secret[32], seal[32];
	char account_secret[17];
	char code[7];         /* to show */
	char ticket[33];
} link_try;

enum { LINK_BAD = -1, LINK_WAITING, LINK_DONE };

/* The name its owner gave this Xbox, as games with system link know it: out of
the whole of LINK_NAMES, in UTF-8. 0 if it has none (no such file, or empty) */
#define LINK_NAMES "E:\\UDATA\\NICKNAME.XBN"
#define LINK_NAMES_SIZE 3400
int online_link_name(const uint8_t *file, int file_size, char *name, int size);

/* random: 32 bytes from a cryptographic source, wiped here. store: the
store's public key, 32 bytes. name: what to call this console. text: what to
send, 168 bytes are enough */
void online_link_ask(link_try *link, uint8_t *random, const uint8_t *store, const char *name, char *text, int size);
/* the answer to that: 1 and link->code is there, or 0 */
int online_link_answer(link_try *link, const char *text);
/* the answer to a poll. LINK_BAD: not the store's, or the code has run out */
int online_link_poll(link_try *link, const char *text, link_account *account);

/* the file's text (160 bytes are enough), and back. 0 for not one */
int online_link_write(const link_account *account, char *text, int size);
int online_link_read(link_account *account, const char *text);
/* a long key from the website, typed in by hand: XXXX-XXXX-XXXX-XXXX-XXXX */
int online_link_typed(link_account *account, const char *key);

/* 64 hex digits that show it came from this console. what: which kind of
thing it is, "tsfp upload" for a TimeSplitters map. hash: its SHA-256 in hex */
void online_link_sign(const link_account *account, const char *what, const char *hash, char signature[65]);

/* "error<TAB>word<TAB>message": the message, or 0 if it is not one */
const char *online_link_error(const char *text);

#ifdef __cplusplus
}
#endif

#endif

/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

SOCIAL.H

Friends, who is playing what, invites, match results, achievements, messages,
game nights and what people wear, with the account on xboxhomebrew.store that the console is linked to (link.h).

No allocation, sockets or files in here: social_request writes what to POST,
social_answer reads what came back, and plain HTTP will do as both are sealed
with the console's key. All of it from one thread, or with a lock.
Wire format: docs/SOCIAL.md of the store. */

#ifndef SOCIAL_H
#define SOCIAL_H


#ifdef __cplusplus
extern "C" {
#endif

#define SOCIAL_HOST LINK_HOST
#define SOCIAL_TEXT 4400      /* room for a request or an answer */
#define SOCIAL_FRIENDS 50
#define SOCIAL_ASKS 10
#define SOCIAL_CALLS 4
#define SOCIAL_EVENTS 8
#define SOCIAL_QUEUE 2048
#define SOCIAL_NAME 21
#define SOCIAL_NOTES 3        /* messages kept here: the newest that were not read */
#define SOCIAL_NOTE 256       /* bytes of one; the store cuts a longer one at 120 letters */
#define SOCIAL_SAY 400        /* bytes one may send */
#define SOCIAL_PLANS 2
#define SOCIAL_CODE 32        /* what an invite carries: a room's code */
#define SOCIAL_LOOKS (SOCIAL_FRIENDS + 1)
#define SOCIAL_FACE 64        /* a picture is so wide and high */
#define SOCIAL_FACE_BYTES 2048

enum { SOCIAL_OFF, SOCIAL_CONNECTING, SOCIAL_ON, SOCIAL_NOT_LINKED, SOCIAL_REFUSED };
enum { SOCIAL_AWAY, SOCIAL_HERE, SOCIAL_ELSEWHERE };     /* a friend: not there, in this game, in another one */
enum { SOCIAL_MENU, SOCIAL_LOBBY, SOCIAL_PLAYING };
enum
{
	SOCIAL_EVENT_NONE,
	SOCIAL_EVENT_DONE,        /* text: ask, yes, no, drop or call; name; note: asked, friends, gone, sent */
	SOCIAL_EVENT_ERROR,       /* text: the words for the player */
	SOCIAL_EVENT_COUNTED,     /* a match is in */
	SOCIAL_EVENT_BEST,        /* a new best of this player: name the board, note the map, number, was */
	SOCIAL_EVENT_AWARD,       /* name its id, text its title, note what for, number points */
	SOCIAL_EVENT_MET,         /* name: somebody of that match who is no friend yet */
	SOCIAL_EVENT_CALL,        /* name invites: see calls */
	SOCIAL_EVENT_ASKED,       /* name wants to be friends: see asks */
	/* only after social_messages */
	SOCIAL_EVENT_NOTE,        /* name wrote: text how it starts, number its id. A voice message: was its seconds, text empty */
	SOCIAL_EVENT_PLAN         /* a game night this player goes to: text its title, note the game, number the minutes left. Once when it is near, once when it starts (0) */
};

typedef struct social_friend
{
	char name[SOCIAL_NAME];
	int online, state, open;  /* SOCIAL_AWAY.., SOCIAL_MENU.., whether there is room for you */
	char game[32], text[64];
	uint8_t key[32];
} social_friend;

typedef struct social_invite
{
	char id[9], from[SOCIAL_NAME], code[SOCIAL_CODE];
	uint32_t at;
} social_invite;

typedef struct social_note
{
	int id, seconds;          /* seconds: of a voice message, which only the website plays; 0: text */
	char from[SOCIAL_NAME], text[SOCIAL_NOTE];
} social_note;

typedef struct social_plan
{
	char id[17], title[96], game[64];
	int minutes;              /* until it starts, 0: it is on */
} social_plan;

/* what somebody wears */
typedef struct social_look
{
	char name[SOCIAL_NAME];
	char title[32];           /* empty: none */
	uint32_t color;           /* of the name, 0xFFRRGGBB; 0: none */
	int pictured;
	uint8_t face[8];          /* the picture's id: the start of its BLAKE2b */
} social_look;

/* room for one picture, the game's to give: see social_faces */
typedef struct social_face
{
	int state;
	uint32_t used, due;
	uint8_t id[8];
	uint8_t data[SOCIAL_FACE_BYTES];
} social_face;

typedef struct social_event
{
	int type;
	char name[32], text[64], note[96];
	int number, was;
} social_event;

typedef struct social_config
{
	void *user;
	int (*random)(void *user, void *buffer, int size);   /* cryptographic; 0 when it failed */
	const char *game, *version;                          /* kept, not copied: the store's name for the game */
} social_config;

typedef struct social_client
{
	int state;
	char user[64];                   /* whose console this is */
	int count, more, asked;
	social_friend friends[SOCIAL_FRIENDS];       /* those who are there first */
	char asks[SOCIAL_ASKS][SOCIAL_NAME];         /* want to be friends */
	int invites;
	social_invite calls[SOCIAL_CALLS];           /* the newest last */

	int unread, notes, plans;                    /* unread: all of them, also those not in here */
	social_note note[SOCIAL_NOTES];              /* the newest last */
	social_plan plan[SOCIAL_PLANS];              /* the next one first */

	/* not for the game */
	social_config config;
	link_account account;
	uint8_t secret[32], pub[32], session[32];
	char nonce[33], id[17];
	uint32_t number, due, last, failures, waiting;
	int said, open, quick;
	char text[49];
	char queue[SOCIAL_QUEUE];
	int queued, sent;                /* bytes; the first `sent` are on their way */
	social_event events[SOCIAL_EVENTS];
	int event_first, event_count;
	char heard[8][9];
	int heard_at;
	int mail, noted;                             /* noted: the newest message the game was told of */
	struct { char name[SOCIAL_NAME]; int id; } read[4];
	int read_at;
	social_look looks[SOCIAL_LOOKS];
	int looked;
	social_face *faces;
	int face_count, face_asked;                  /* asked: which one the request on its way is for */
} social_client;

/* 0 when there is no account (state SOCIAL_NOT_LINKED) or no random number */
int online_social_start(social_client *social, const social_config *config, const link_account *account, uint32_t now);
/* what to POST now, or 0: nothing yet. path is set to where. Until
social_answer has been called there is nothing more */
int online_social_request(social_client *social, uint32_t now, char *text, int size, const char **path);
/* status 0: no answer came. text ends with a zero */
void online_social_answer(social_client *social, uint32_t now, int status, const char *text);
int online_social_next(social_client *social, social_event *event);

/* what friends see */
void online_social_at(social_client *social, int state, const char *text, int open);
/* somebody is looking: the next answer is wanted by then, not in the usual 15 or 30 seconds */
void online_social_soon(social_client *social, uint32_t when);
/* the rest is sent as soon as it can be, and again until it has arrived. 0: too much is waiting */
int online_social_friend_word(social_client *social, const char *word, const char *name);    /* "ask", "yes", "no", "drop" */
int online_social_invite_friend(social_client *social, const social_friend *who, const char *code);
void online_social_invite_done(social_client *social, const char *id);        /* taken or turned down */
/* messages and game nights: this game can show them. Once, after social_start; without it none come */
void online_social_messages(social_client *social);
/* to a friend. 0: nothing in it, longer than SOCIAL_SAY, or too much is waiting. SOCIAL_EVENT_DONE says when it
is there, SOCIAL_EVENT_ERROR why not */
int online_social_say(social_client *social, const char *name, const char *text);
/* the player has seen this one: it and what the same friend wrote before it are read, and leave `note` */
int online_social_read(social_client *social, const social_note *note);
/* what people wear: this game can draw it. Once, after social_start; without it nothing comes. faces: room for
`count` pictures that stays the game's, all zero before the first time and left alone after it, so a picture is there
again at once when the client starts again. At least as many as are drawn at the same time, 2 KB each */
void online_social_faces(social_client *social, social_face *faces, int count);
/* of a friend or of this player; 0: wears nothing */
const social_look *online_social_look_of(const social_client *social, const char *name);
/* the picture of a look, avatar and frame in one: 64 x 64 in DXT1, in the order the Xbox itself has it (D3DFMT_DXT1).
0: has none, or it is not here yet: call it again whenever it is drawn, that is also how it is asked for and kept */
const uint8_t *online_social_face_of(social_client *social, const social_look *look, uint32_t now);
/* for a game that draws with the CPU: the picture as size x size pixels, 0xFFRRGGBB, size 1 to 64. pitch: pixels from
one line to the next */
void online_social_face_draw(const uint8_t *data, uint32_t *to, int pitch, int size);
/* 32 hex digits that all consoles of the match get alike from what they
share, and nobody else can guess: the room's code and a number for each match */
void online_social_match_id(char id[33], const void *shared, int size);
/* rows: count texts like "score=12,kills=3", in order of the slots; one that is empty was not there */
int online_social_match(social_client *social, const char *id, const char *mode, const char *map, int won, int seconds, int slot, const char *const *rows, int count);
/* the console goes to another program: one last social_request is due at once */
void online_social_bye(social_client *social);

#ifdef __cplusplus
}
#endif

#endif
