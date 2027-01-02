/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

LINK.C: see link.h and ../LINKING.md */

#include "link.h"
#include "monocypher/monocypher.h"

#include <string.h>

/* no I, O, 0 or 1 */
static const char letters[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
static const char digits[] = "0123456789abcdef";

static void add(crypto_blake2b_ctx *hash, const char *text)
{
	crypto_blake2b_update(hash, (const uint8_t *)text, strlen(text));
}

static void to_hex(char *to, const uint8_t *from, int size)
{
	int i;

	for (i = 0; i < size; i++)
	{
		to[i * 2] = digits[from[i] >> 4];
		to[i * 2 + 1] = digits[from[i] & 15];
	}
	to[size * 2] = 0;
}

static int all_letters(const char *text, int count)
{
	int i;

	for (i = 0; i < count; i++)
		if (!text[i] || !strchr(letters, text[i]))
			return 0;
	return 1;
}

/* strcspn and strspn, which a game may not have */
static int link_line(const char *text)
{
	int n = 0;

	while (text[n] && text[n] != '\r' && text[n] != '\n')
		n++;
	return n;
}

/* the length of the line without its seal, or 0: not from the store */
static int sealed(const link_try *link, const char *text)
{
	crypto_blake2b_ctx hash;
	uint8_t seal[64];
	char hex[65];
	int length = link_line(text), i, wrong = 0;

	if (length < 66 || length > 400 || text[length - 65] != '\t')
		return 0;
	crypto_blake2b_init(&hash, 64);
	add(&hash, "xbhs seal\n");
	crypto_blake2b_update(&hash, link->seal, 32);
	crypto_blake2b_update(&hash, (const uint8_t *)text, (size_t)(length - 65));
	crypto_blake2b_final(&hash, seal);
	to_hex(hex, seal, 32);
	for (i = 0; i < 64; i++)
		wrong |= hex[i] ^ text[length - 64 + i];
	return wrong ? 0 : length - 65;
}

/* 50 of these, the one used last first: the title id of the game it was typed
in, then 32 UTF-16 letters. Unused ones are zeros */
int link_name(const uint8_t *file, int file_size, char *name, int size)
{
	int i, at = 0, spaces = 1;
	unsigned c;

	name[0] = 0;
	if (file_size != LINK_NAMES_SIZE)
		return 0;
	for (i = 4; i < 68 && at < size - 3; i += 2)
	{
		c = file[i] | (unsigned)file[i + 1] << 8;
		if (!c)
			break;
		if (c < ' ' || (c >= 0x7F && c < 0xA0) || c >= 0xD800)
			continue;	/* not a letter, or half of one */
		spaces &= c == ' ';
		if (c < 0x80)
			name[at++] = (char)c;
		else if (c < 0x800)
		{
			name[at++] = (char)(0xC0 | c >> 6);
			name[at++] = (char)(0x80 | (c & 63));
		}
		else
		{
			name[at++] = (char)(0xE0 | c >> 12);
			name[at++] = (char)(0x80 | (c >> 6 & 63));
			name[at++] = (char)(0x80 | (c & 63));
		}
	}
	name[spaces ? 0 : at] = 0;
	return !spaces;
}

void link_ask(link_try *link, uint8_t *random, const uint8_t *store, const char *name, char *text, int size)
{
	crypto_blake2b_ctx hash;
	uint8_t shared[32], mine[32], both[64];
	int i, at;

	memset(link, 0, sizeof(*link));
	memcpy(link->secret, random, 32);
	crypto_wipe(random, 32);
	crypto_x25519_public_key(mine, link->secret);
	crypto_x25519(shared, link->secret, store);
	crypto_wipe(link->secret, 32);
	crypto_blake2b_init(&hash, 64);
	add(&hash, "xbhs link\n");
	crypto_blake2b_update(&hash, shared, 32);
	crypto_blake2b_update(&hash, mine, 32);
	crypto_blake2b_update(&hash, store, 32);
	crypto_blake2b_final(&hash, both);
	for (i = 0; i < 16; i++)
		link->account_secret[i] = letters[both[i] & 31];
	memcpy(link->seal, both + 32, 32);
	crypto_wipe(shared, 32);
	crypto_wipe(both, 64);

	text[0] = 0;
	if (size < 68)
		return;
	to_hex(text, mine, 32);
	at = 64;
	text[at++] = '\t';
	for (i = 0; name[i] && i < 96 && at < size - 1; i++)
		text[at++] = (unsigned char)name[i] < ' ' ? ' ' : name[i];
	/* never half a letter */
	if (name[i] && (name[i] & 0xC0) == 0x80)
	{
		while (at > 65 && (text[at - 1] & 0xC0) == 0x80)
			at--;
		if (at > 65)
			at--;
	}
	text[at] = 0;
}

int link_answer(link_try *link, const char *text)
{
	/* code <TAB> ABCDEF <TAB> 32 hex digits */
	if (sealed(link, text) != 5 + 7 + 32 || memcmp(text, "code\t", 5) || !all_letters(text + 5, 6) || text[11] != '\t')
		return 0;
	memcpy(link->code, text + 5, 6);
	link->code[6] = 0;
	memcpy(link->ticket, text + 12, 32);
	link->ticket[32] = 0;
	return 1;
}

int link_poll(link_try *link, const char *text, link_account *account)
{
	int length, user;

	if (!strncmp(text, "waiting", 7))
		return LINK_WAITING;
	/* linked <TAB> ABCD <TAB> user */
	length = sealed(link, text);
	user = length - 12;
	if (user < 1 || user >= (int)sizeof(account->user) || memcmp(text, "linked\t", 7) || !all_letters(text + 7, 4) || text[11] != '\t')
		return LINK_BAD;
	memset(account, 0, sizeof(*account));
	memcpy(account->id, text + 7, 4);
	memcpy(account->secret, link->account_secret, 16);
	memcpy(account->user, text + 12, (size_t)user);
	crypto_wipe(link, sizeof(*link));
	return LINK_DONE;
}

int link_write(const link_account *account, char *text, int size)
{
	if (size < (int)(5 + 4 + 16 + 7 + strlen(account->user) + 3))
		return 0;
	strcpy(text, "key=");
	strcat(text, account->id);
	strcat(text, account->secret);
	strcat(text, "\r\nuser=");
	strcat(text, account->user);
	strcat(text, "\r\n");
	return (int)strlen(text);
}

int link_typed(link_account *account, const char *key)
{
	char all[21];
	int count = 0;

	for (; *key && *key != '\r' && *key != '\n'; key++)
	{
		char c = *key >= 'a' && *key <= 'z' ? (char)(*key - 32) : *key;

		if (c == '-' || c == ' ')
			continue;
		if (count == 20 || !strchr(letters, c))
			return 0;
		all[count++] = c;
	}
	if (count != 20)
		return 0;
	memset(account, 0, sizeof(*account));
	memcpy(account->id, all, 4);
	memcpy(account->secret, all + 4, 16);
	return 1;
}

int link_read(link_account *account, const char *text)
{
	link_account found;
	const char *line, *user = 0;
	int have = 0;

	memset(&found, 0, sizeof(found));
	for (line = text; *line;)
	{
		if (!strncmp(line, "key=", 4))
			have = link_typed(&found, line + 4);
		else if (!strncmp(line, "user=", 5))
			user = line + 5;
		line += link_line(line);
		while (*line == '\r' || *line == '\n')
			line++;
	}
	if (!have)
		return 0;
	if (user)
	{
		size_t length = (size_t)link_line(user);

		if (length >= sizeof(found.user))
			length = sizeof(found.user) - 1;
		memcpy(found.user, user, length);
	}
	*account = found;
	return 1;
}

void link_sign(const link_account *account, const char *what, const char *hash, char signature[65])
{
	crypto_blake2b_ctx sum;
	uint8_t out[64];

	crypto_blake2b_init(&sum, 64);
	add(&sum, what);
	add(&sum, "\n");
	add(&sum, account->secret);
	add(&sum, "\n");
	add(&sum, hash);
	crypto_blake2b_final(&sum, out);
	to_hex(signature, out, 32);
}

const char *link_error(const char *text)
{
	const char *word;

	if (strncmp(text, "error\t", 6))
		return 0;
	word = strchr(text + 6, '\t');
	return word ? word + 1 : text + 6;
}
