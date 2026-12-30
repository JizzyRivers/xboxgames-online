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

#include "link.h"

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
int social_start(social_client *social, const social_config *config, const link_account *account, uint32_t now);
/* what to POST now, or 0: nothing yet. path is set to where. Until
social_answer has been called there is nothing more */
int social_request(social_client *social, uint32_t now, char *text, int size, const char **path);
/* status 0: no answer came. text ends with a zero */
void social_answer(social_client *social, uint32_t now, int status, const char *text);
int social_next(social_client *social, social_event *event);

/* what friends see */
void social_at(social_client *social, int state, const char *text, int open);
/* somebody is looking: the next answer is wanted by then, not in the usual 15 or 30 seconds */
void social_soon(social_client *social, uint32_t when);
/* the rest is sent as soon as it can be, and again until it has arrived. 0: too much is waiting */
int social_friend_word(social_client *social, const char *word, const char *name);    /* "ask", "yes", "no", "drop" */
int social_invite_friend(social_client *social, const social_friend *who, const char *code);
void social_invite_done(social_client *social, const char *id);        /* taken or turned down */
/* messages and game nights: this game can show them. Once, after social_start; without it none come */
void social_messages(social_client *social);
/* to a friend. 0: nothing in it, longer than SOCIAL_SAY, or too much is waiting. SOCIAL_EVENT_DONE says when it
is there, SOCIAL_EVENT_ERROR why not */
int social_say(social_client *social, const char *name, const char *text);
/* the player has seen this one: it and what the same friend wrote before it are read, and leave `note` */
int social_read(social_client *social, const social_note *note);
/* what people wear: this game can draw it. Once, after social_start; without it nothing comes. faces: room for
`count` pictures that stays the game's, all zero before the first time and left alone after it, so a picture is there
again at once when the client starts again. At least as many as are drawn at the same time, 2 KB each */
void social_faces(social_client *social, social_face *faces, int count);
/* of a friend or of this player; 0: wears nothing */
const social_look *social_look_of(const social_client *social, const char *name);
/* the picture of a look, avatar and frame in one: 64 x 64 in DXT1, in the order the Xbox itself has it (D3DFMT_DXT1).
0: has none, or it is not here yet: call it again whenever it is drawn, that is also how it is asked for and kept */
const uint8_t *social_face_of(social_client *social, const social_look *look, uint32_t now);
/* for a game that draws with the CPU: the picture as size x size pixels, 0xFFRRGGBB, size 1 to 64. pitch: pixels from
one line to the next */
void social_face_draw(const uint8_t *data, uint32_t *to, int pitch, int size);
/* 32 hex digits that all consoles of the match get alike from what they
share, and nobody else can guess: the room's code and a number for each match */
void social_match_id(char id[33], const void *shared, int size);
/* rows: count texts like "score=12,kills=3", in order of the slots; one that is empty was not there */
int social_match(social_client *social, const char *id, const char *mode, const char *map, int won, int seconds, int slot, const char *const *rows, int count);
/* the console goes to another program: one last social_request is due at once */
void social_bye(social_client *social);

#ifdef __cplusplus
}
#endif

#endif
