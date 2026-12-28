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

#include <stdint.h>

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
int link_name(const uint8_t *file, int file_size, char *name, int size);

/* random: 32 bytes from a cryptographic source, wiped here. store: the
store's public key, 32 bytes. name: what to call this console. text: what to
send, 168 bytes are enough */
void link_ask(link_try *link, uint8_t *random, const uint8_t *store, const char *name, char *text, int size);
/* the answer to that: 1 and link->code is there, or 0 */
int link_answer(link_try *link, const char *text);
/* the answer to a poll. LINK_BAD: not the store's, or the code has run out */
int link_poll(link_try *link, const char *text, link_account *account);

/* the file's text (160 bytes are enough), and back. 0 for not one */
int link_write(const link_account *account, char *text, int size);
int link_read(link_account *account, const char *text);
/* a long key from the website, typed in by hand: XXXX-XXXX-XXXX-XXXX-XXXX */
int link_typed(link_account *account, const char *key);

/* 64 hex digits that show it came from this console. what: which kind of
thing it is, "tsfp upload" for a TimeSplitters map. hash: its SHA-256 in hex */
void link_sign(const link_account *account, const char *what, const char *hash, char signature[65]);

/* "error<TAB>word<TAB>message": the message, or 0 if it is not one */
const char *link_error(const char *text);

#ifdef __cplusplus
}
#endif

#endif
