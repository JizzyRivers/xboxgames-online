/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

SOCIAL.C: see social.h and docs/SOCIAL.md of the store */

#include "social.h"
#include "monocypher/monocypher.h"

#include <string.h>

#define SOCIAL_BOX (24 + 16 + SOCIAL_CODE)
#define SOCIAL_FACE_TEXT 2732          /* a picture in base64 */

enum { SOCIAL_FACE_NONE, SOCIAL_FACE_WANTED, SOCIAL_FACE_MISSING, SOCIAL_FACE_HERE = 0x46414345 };

static const char social_digits[] = "0123456789abcdef";

static void social_hex(char *to, const uint8_t *from, int size)
{
	int i;

	for (i = 0; i < size; i++)
	{
		to[i * 2] = social_digits[from[i] >> 4];
		to[i * 2 + 1] = social_digits[from[i] & 15];
	}
	to[size * 2] = 0;
}

static int social_unhex(uint8_t *to, const char *from, int size)
{
	int i, value = 0;

	for (i = 0; i < size * 2; i++)
	{
		const char *at = from[i] ? strchr(social_digits, from[i]) : 0;

		if (!at)
			return 0;
		value = (value << 4 | (int)(at - social_digits)) & 255;
		if (i & 1)
			to[i / 2] = (uint8_t)value;
	}
	return from[size * 2] == 0;
}

/* ---------- writing: at is kept below size - 1, and what does not fit is left out */

static int social_put(char *text, int at, int size, const char *what)
{
	while (*what && at < size - 1)
		text[at++] = *what++;
	text[at] = 0;
	return at;
}

/* no tab or line may get into a field */
static int social_put_field(char *text, int at, int size, const char *what)
{
	int from = at;

	at = social_put(text, at, size, what);
	for (; from < at; from++)
		if ((unsigned char)text[from] < ' ')
			text[from] = ' ';
	return at;
}

static int social_put_number(char *text, int at, int size, uint32_t value)
{
	char digits[11];
	int i = 10;

	digits[10] = 0;
	do
	{
		digits[--i] = (char)('0' + value % 10);
		value /= 10;
	} while (value);
	return social_put(text, at, size, digits + i);
}

static void social_hash(uint8_t out[32], const char *what, const uint8_t *key, int key_size, const char *text, int size)
{
	crypto_blake2b_ctx hash;
	uint8_t all[64];

	crypto_blake2b_init(&hash, 64);
	crypto_blake2b_update(&hash, (const uint8_t *)what, strlen(what));
	crypto_blake2b_update(&hash, key, (size_t)key_size);
	crypto_blake2b_update(&hash, (const uint8_t *)text, (size_t)size);
	crypto_blake2b_final(&hash, all);
	memcpy(out, all, 32);
	crypto_wipe(all, 64);
}

/* ---------- reading */

/* takes the next field out of a line, and the line's end: the text is cut up */
static char *social_field(char **line)
{
	char *field = *line, *at = field;

	while (*at && *at != '\t')
		at++;
	if (*at)
		*at++ = 0;
	*line = at;
	return field;
}

/* as much as fits, and no half of a letter in UTF-8 */
static void social_copy(char *to, int size, const char *from)
{
	int length = (int)strlen(from);

	if (length >= size)
	{
		length = size - 1;
		while (length > 0 && ((unsigned char)from[length] & 0xC0) == 0x80)
			length--;
	}
	memcpy(to, from, (size_t)length);
	to[length] = 0;
}

static int social_number(const char *text)
{
	int value = 0, i;

	for (i = 0; i < 9 && text[i] >= '0' && text[i] <= '9'; i++)
		value = value * 10 + text[i] - '0';
	return value;
}

static void social_tell(social_client *social, int type, const char *name, const char *text, const char *note, int number, int was)
{
	social_event *event;

	if (social->event_count == SOCIAL_EVENTS)      /* the oldest is lost */
	{
		social->event_first = (social->event_first + 1) % SOCIAL_EVENTS;
		social->event_count--;
	}
	event = &social->events[(social->event_first + social->event_count++) % SOCIAL_EVENTS];
	event->type = type;
	social_copy(event->name, sizeof(event->name), name);
	social_copy(event->text, sizeof(event->text), text);
	social_copy(event->note, sizeof(event->note), note);
	event->number = number;
	event->was = was;
}

static int social_queue(social_client *social, const char *line, int size)
{
	if (social->queued + size >= SOCIAL_QUEUE)
		return 0;
	memcpy(social->queue + social->queued, line, (size_t)size);
	social->queued += size;
	social->quick = 1;
	return 1;
}

/* ---------- invites: only the friend's console can read the code */

static void social_box_key(uint8_t key[32], social_client *social, const uint8_t other[32], int ours)
{
	uint8_t shared[32], both[64];

	crypto_x25519(shared, social->secret, other);
	memcpy(both, ours ? social->pub : other, 32);
	memcpy(both + 32, ours ? other : social->pub, 32);
	social_hash(key, "xbhs call\n", shared, 32, (const char *)both, 64);
	crypto_wipe(shared, 32);
}

int social_invite_friend(social_client *social, const social_friend *who, const char *code)
{
	uint8_t box[SOCIAL_BOX], key[32];
	char plain[SOCIAL_CODE], line[16 + SOCIAL_NAME + 64 + SOCIAL_BOX * 2 + 4];
	int at;

	if (strlen(code) >= SOCIAL_CODE || !social->config.random(social->config.user, box, 24))
		return 0;
	memset(plain, 0, sizeof(plain));
	memcpy(plain, code, strlen(code));
	social_box_key(key, social, who->key, 1);
	crypto_aead_lock(box + 40, box + 24, key, box, 0, 0, (const uint8_t *)plain, SOCIAL_CODE);
	crypto_wipe(key, 32);
	at = social_put(line, 0, sizeof(line), "call\t");
	at = social_put_field(line, at, sizeof(line), who->name);
	at = social_put(line, at, sizeof(line), "\t");
	social_hex(line + at, who->key, 32);
	at = social_put(line, at + 64, sizeof(line), "\t");
	social_hex(line + at, box, SOCIAL_BOX);
	at = social_put(line, at + SOCIAL_BOX * 2, sizeof(line), "\n");
	return social_queue(social, line, at);
}

static void social_heard(social_client *social, uint32_t now, char *line)
{
	const char *id = social_field(&line), *from = social_field(&line);
	char text[24];
	uint8_t other[32], box[SOCIAL_BOX], key[32];
	social_invite *call;
	int i, at;

	social_field(&line);     /* the game: always this one */
	if (strlen(id) != 8)
		return;
	for (i = 0; i < 8; i++)
		if (!strcmp(social->heard[i], id))
			return;
	at = social_put(text, 0, sizeof(text), "heard\t");
	at = social_put_field(text, at, sizeof(text), id);
	at = social_put(text, at, sizeof(text), "\n");
	if (social->queued + at >= SOCIAL_QUEUE)
		return;              /* it comes again */
	memcpy(social->queue + social->queued, text, (size_t)at);
	social->queued += at;
	strcpy(social->heard[social->heard_at], id);
	social->heard_at = (social->heard_at + 1) % 8;

	if (!social_unhex(other, social_field(&line), 32) || !social_unhex(box, social_field(&line), SOCIAL_BOX))
		return;
	if (social->invites == SOCIAL_CALLS)
	{
		memmove(social->calls, social->calls + 1, sizeof(social->calls[0]) * (SOCIAL_CALLS - 1));
		social->invites--;
	}
	call = &social->calls[social->invites];
	social_box_key(key, social, other, 0);
	i = crypto_aead_unlock((uint8_t *)call->code, box + 24, key, box, 0, 0, box + 40, SOCIAL_CODE);
	crypto_wipe(key, 32);
	if (i || call->code[SOCIAL_CODE - 1])
		return;
	strcpy(call->id, id);
	social_copy(call->from, SOCIAL_NAME, from);
	call->at = now;
	social->invites++;
	social_tell(social, SOCIAL_EVENT_CALL, from, "", "", 0, 0);
}

void social_invite_done(social_client *social, const char *id)
{
	int i;

	for (i = 0; i < social->invites; i++)
		if (!strcmp(social->calls[i].id, id))
		{
			memmove(&social->calls[i], &social->calls[i + 1], sizeof(social->calls[0]) * (size_t)(social->invites - i - 1));
			social->invites--;
			return;
		}
}

/* ---------- what people wear */

void social_faces(social_client *social, social_face *faces, int count)
{
	int i;

	social->faces = faces;
	social->face_count = count;
	social->quick = 1;
	for (i = 0; i < count; i++)
	{
		if (faces[i].state != SOCIAL_FACE_HERE)
			faces[i].state = SOCIAL_FACE_NONE;
		faces[i].used = faces[i].due = 0;
	}
}

const social_look *social_look_of(const social_client *social, const char *name)
{
	int i;

	for (i = 0; i < social->looked; i++)
		if (!strcmp(social->looks[i].name, name))
			return &social->looks[i];
	return 0;
}

static void social_wears(social_client *social, char *line)
{
	const char *name = social_field(&line), *face = social_field(&line), *color = social_field(&line), *title = social_field(&line);
	social_look look;
	uint8_t rgb[3];
	int i, k;

	memset(&look, 0, sizeof(look));
	social_copy(look.name, SOCIAL_NAME, name);
	social_copy(look.title, sizeof(look.title), title);
	look.pictured = social_unhex(look.face, face, 8);
	if (social_unhex(rgb, color, 3))
		look.color = 0xFF000000u | (uint32_t)rgb[0] << 16 | (uint32_t)rgb[1] << 8 | rgb[2];
	for (i = 0; i < social->looked && strcmp(social->looks[i].name, look.name); i++)
		;
	if (!look.pictured && !look.color && !look.title[0])
	{
		if (i < social->looked)
			social->looks[i] = social->looks[--social->looked];
		return;
	}
	if (i == SOCIAL_LOOKS)           /* somebody in here is no friend any more */
	{
		for (i = 0; i < SOCIAL_LOOKS; i++)
		{
			for (k = 0; k < social->count && strcmp(social->friends[k].name, social->looks[i].name); k++)
				;
			if (k == social->count && strcmp(social->looks[i].name, social->user))
				break;
		}
		if (i == SOCIAL_LOOKS)
			return;
	}
	else if (i == social->looked)
		social->looked++;
	social->looks[i] = look;
}

const uint8_t *social_face_of(social_client *social, const social_look *look, uint32_t now)
{
	social_face *face, *oldest = 0;
	int i;

	if (!look || !look->pictured)
		return 0;
	for (i = 0; i < social->face_count; i++)
	{
		face = &social->faces[i];
		if (face->state != SOCIAL_FACE_NONE && !memcmp(face->id, look->face, 8))
		{
			face->used = now;
			return face->state == SOCIAL_FACE_HERE ? face->data : 0;
		}
		if (social->waiting == 2 && i == social->face_asked)
			continue;
		if (!oldest || (oldest->state != SOCIAL_FACE_NONE && (face->state == SOCIAL_FACE_NONE || now - face->used > now - oldest->used)))
			oldest = face;
	}
	/* (one that is being drawn too stays: with too little room some have none, and nothing is fetched over and over) */
	if (!oldest || (oldest->state != SOCIAL_FACE_NONE && now - oldest->used < 5000))
		return 0;
	oldest->state = SOCIAL_FACE_WANTED;
	oldest->used = oldest->due = now;
	memcpy(oldest->id, look->face, 8);
	return 0;
}

static int social_face_request(social_client *social, uint32_t now, char *text, int size, const char **path)
{
	int i;

	for (i = 0; i < social->face_count && size > 16; i++)
		if (social->faces[i].state == SOCIAL_FACE_WANTED && (int32_t)(now - social->faces[i].due) >= 0 && now - social->faces[i].used < 20000)
		{
			social->face_asked = i;
			social->waiting = 2;
			social_hex(text, social->faces[i].id, 8);
			*path = "/api/social/v1/face";
			return 16;
		}
	return 0;
}

static int social_digit(char c)
{
	return c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
}

/* anybody on the way may have changed it: only what has the right id is a picture */
static void social_face_answer(social_client *social, uint32_t now, int status, const char *text)
{
	social_face *face = &social->faces[social->face_asked];
	uint8_t all[64];
	int i, k, value, at = 0;

	if (status == 404)
	{
		face->state = SOCIAL_FACE_MISSING;
		return;
	}
	face->due = now + 30000;
	if (status != 200 || strlen(text) != SOCIAL_FACE_TEXT || text[SOCIAL_FACE_TEXT - 1] != '=')
		return;
	for (i = 0; i < SOCIAL_FACE_TEXT; i += 4)
	{
		for (value = k = 0; k < 4; k++)
		{
			int digit = i + k == SOCIAL_FACE_TEXT - 1 ? 0 : social_digit(text[i + k]);

			if (digit < 0)
				return;
			value = value << 6 | digit;
		}
		for (k = 16; k >= 0 && at < SOCIAL_FACE_BYTES; k -= 8)
			face->data[at++] = (uint8_t)(value >> k);
	}
	crypto_blake2b(all, 64, face->data, SOCIAL_FACE_BYTES);
	if (!memcmp(all, face->id, 8))
		face->state = SOCIAL_FACE_HERE;
}

/* one pixel, times 3 so that nothing is lost */
static void social_face_pixel(const uint8_t *data, int x, int y, int rgb[3])
{
	const uint8_t *block = data + (y / 4 * (SOCIAL_FACE / 4) + x / 4) * 8;
	int one = block[0] | block[1] << 8, two = block[2] | block[3] << 8, pick = block[4 + y % 4] >> x % 4 * 2 & 3;
	int first = pick == 0 ? 3 : pick == 1 ? 0 : pick == 2 ? 2 : 1;

	rgb[0] += ((one >> 11) * first + (two >> 11) * (3 - first)) * 255 / 31;
	rgb[1] += ((one >> 5 & 63) * first + (two >> 5 & 63) * (3 - first)) * 255 / 63;
	rgb[2] += ((one & 31) * first + (two & 31) * (3 - first)) * 255 / 31;
}

void social_face_draw(const uint8_t *data, uint32_t *to, int pitch, int size)
{
	int x, y, i, j;

	for (y = 0; y < size; y++)
		for (x = 0; x < size; x++)
		{
			int left = x * SOCIAL_FACE / size, right = (x + 1) * SOCIAL_FACE / size, top = y * SOCIAL_FACE / size, low = (y + 1) * SOCIAL_FACE / size;
			int rgb[3] = { 0, 0, 0 }, count = (right - left) * (low - top) * 3;

			for (j = top; j < low; j++)
				for (i = left; i < right; i++)
					social_face_pixel(data, i, j, rgb);
			to[y * pitch + x] = 0xFF000000u | (uint32_t)(rgb[0] / count) << 16 | (uint32_t)(rgb[1] / count) << 8 | (uint32_t)(rgb[2] / count);
		}
}

/* ---------- the talk with the store */

int social_start(social_client *social, const social_config *config, const link_account *account, uint32_t now)
{
	memset(social, 0, sizeof(*social));
	social->config = *config;
	if (!account->id[0])
	{
		social->state = SOCIAL_NOT_LINKED;
		return 0;
	}
	if (!config->random(config->user, social->secret, 32))
		return 0;
	crypto_x25519_public_key(social->pub, social->secret);
	social->account = *account;
	social_copy(social->user, sizeof(social->user), account->user);
	social->state = SOCIAL_CONNECTING;
	social->due = now;
	return 1;
}

static int social_seal(char *text, int at, int size, const char *what, const uint8_t *key, int key_size, int length)
{
	uint8_t seal[32];

	if (at + 72 > size)
		return 0;
	social_hash(seal, what, key, key_size, text, length);
	at = social_put(text, at, size, "seal\t");
	social_hex(text + at, seal, 32);
	return social_put(text, at + 64, size, "\n");
}

int social_request(social_client *social, uint32_t now, char *text, int size, const char **path)
{
	int at = 0;
	uint8_t random[16], key[17];

	if ((social->state != SOCIAL_CONNECTING && social->state != SOCIAL_ON) || social->waiting)
		return 0;
	if ((int32_t)(now - social->due) < 0 && !(social->quick && !social->failures && now - social->last >= 1000))
		return social->state == SOCIAL_ON && !social->failures ? social_face_request(social, now, text, size, path) : 0;
	if (social->state == SOCIAL_CONNECTING)
	{
		if (!social->config.random(social->config.user, random, 16))
			return 0;
		social_hex(social->nonce, random, 16);
		at = social_put(text, at, size, "hello\t");
		at = social_put(text, at, size, social->account.id);
		at = social_put(text, at, size, "\t");
		at = social_put(text, at, size, social->nonce);
		at = social_put(text, at, size, "\t");
		if (at + 200 > size)
			return 0;
		social_hex(text + at, social->pub, 32);
		at = social_put(text, at + 64, size, "\t");
		at = social_put(text, at, size, social->config.game);
		at = social_put(text, at, size, "\t");
		at = social_put_field(text, at, size, social->config.version);
		memcpy(key, social->account.secret, 16);
		key[16] = '\n';
		text[at] = '\n';
		at = social_seal(text, at + 1, size, "xbhs hello\n", key, 17, at);
		*path = "/api/social/v1/hello";
	}
	else
	{
		/* the same number again gets the same answer: so it has to say the same */
		if (!social->sent)
		{
			social->number++;
			social->sent = social->queued ? social->queued : -1;
		}
		social->quick = 0;
		at = social_put(text, at, size, social->id);
		at = social_put(text, at, size, "\t");
		at = social_put_number(text, at, size, social->number);
		at = social_put(text, at, size, social->said == SOCIAL_PLAYING ? "\nat\tplaying\t" : social->said == SOCIAL_LOBBY ? "\nat\tlobby\t" : "\nat\tmenu\t");
		at = social_put_field(text, at, size, social->text);
		at = social_put(text, at, size, social->open ? "\t1\n" : "\t0\n");
		if (social->mail)
			at = social_put(text, at, size, "mail\n");
		if (social->faces)
			at = social_put(text, at, size, "looks\n");
		if (social->sent > 0)
		{
			if (at + social->sent + 80 > size)
				return 0;
			memcpy(text + at, social->queue, (size_t)social->sent);
			at += social->sent;
		}
		text[at] = 0;
		at = social_seal(text, at, size, "xbhs up\n", social->session, 32, at);
		*path = "/api/social/v1/turn";
	}
	social->waiting = at ? 1 : 0;
	return at;
}

/* the length without the seal's line, or 0 */
static int social_opened(const uint8_t *key, const char *text)
{
	uint8_t seal[32], theirs[32];
	char hex[65];
	int length = (int)strlen(text), i, wrong = 0;

	if (length < 72 || length >= SOCIAL_TEXT || text[length - 1] != '\n')
		return 0;
	length -= 70;
	if (memcmp(text + length, "seal\t", 5) || text[length - 1] != '\n')
		return 0;
	memcpy(hex, text + length + 5, 64);
	hex[64] = 0;
	if (!social_unhex(theirs, hex, 32))
		return 0;
	social_hash(seal, "xbhs down\n", key, 32, text, length);
	for (i = 0; i < 32; i++)
		wrong |= seal[i] ^ theirs[i];
	return wrong ? 0 : length;
}

static void social_fail(social_client *social, uint32_t now, uint32_t least)
{
	uint32_t wait = 2000u << (social->failures < 5 ? social->failures : 5);

	social->failures++;
	social->due = now + (wait > least ? wait : least);
}

static int social_welcome(social_client *social, const char *text)
{
	char id[17], nonce[33];
	uint8_t key[128];
	int at;

	/* session TAB 16 hex TAB 32 hex TAB name */
	if (strncmp(text, "session\t", 8) || strlen(text) < 60 || text[24] != '\t' || text[57] != '\t')
		return 0;
	memcpy(id, text + 8, 16);
	memcpy(nonce, text + 25, 32);
	id[16] = nonce[32] = 0;
	at = social_put((char *)key, 0, sizeof(key), social->account.secret);
	at = social_put((char *)key, at, sizeof(key), "\n");
	at = social_put((char *)key, at, sizeof(key), social->nonce);
	at = social_put((char *)key, at, sizeof(key), "\n");
	at = social_put((char *)key, at, sizeof(key), nonce);
	social_hash(social->session, "xbhs social\n", key, at, "", 0);
	crypto_wipe(key, sizeof(key));
	at = social_opened(social->session, text);
	if (!at || at - 59 >= (int)sizeof(social->user))
		return 0;
	memcpy(social->user, text + 58, (size_t)(at - 59));
	social->user[at - 59] = 0;
	strcpy(social->id, id);
	social->number = 0;
	social->looked = 0;              /* it says all of them again */
	social->sent = 0;                /* what was on its way goes again: the store knows a match that comes twice */
	return 1;
}

static void social_noted(social_client *social, char *line)
{
	social_note *note = &social->note[social->notes];
	const char *kind;
	int i;

	if (social->notes == SOCIAL_NOTES)
		return;
	memset(note, 0, sizeof(*note));
	note->id = social_number(social_field(&line));
	social_copy(note->from, SOCIAL_NAME, social_field(&line));
	kind = social_field(&line);
	if (!strcmp(kind, "voice"))
		note->seconds = social_number(line) > 0 ? social_number(line) : 1;
	else
		social_copy(note->text, SOCIAL_NOTE, social_field(&line));
	/* read here, and the store had not heard of it yet */
	for (i = 0; i < 4; i++)
		if (note->id <= social->read[i].id && !strcmp(note->from, social->read[i].name))
		{
			if (social->unread > 0)
				social->unread--;
			return;
		}
	social->notes++;
	if (note->id > social->noted)
	{
		social->noted = note->id;
		social_tell(social, SOCIAL_EVENT_NOTE, note->from, note->text, "", note->id, note->seconds);
	}
}

static void social_planned(social_client *social, char *line, const social_plan *old, int olds)
{
	social_plan *plan = &social->plan[social->plans];
	int i;

	if (social->plans == SOCIAL_PLANS)
		return;
	social_copy(plan->id, sizeof(plan->id), social_field(&line));
	social_copy(plan->title, sizeof(plan->title), social_field(&line));
	plan->minutes = social_number(social_field(&line));
	social_copy(plan->game, sizeof(plan->game), social_field(&line));
	social->plans++;
	for (i = 0; i < olds; i++)
		if (!strcmp(old[i].id, plan->id) && (plan->minutes || !old[i].minutes))
			return;
	social_tell(social, SOCIAL_EVENT_PLAN, plan->id, plan->title, plan->game, plan->minutes, 0);
}

static void social_line(social_client *social, uint32_t now, char *line, char old[][SOCIAL_NAME], int olds, const social_plan *plan, int plans)
{
	const char *word = social_field(&line), *a, *b, *c, *d;
	int i;

	if (!strcmp(word, "friend"))
	{
		social_friend *f = &social->friends[social->count];

		if (social->count == SOCIAL_FRIENDS)
			return;
		memset(f, 0, sizeof(*f));
		social_copy(f->name, SOCIAL_NAME, social_field(&line));
		f->online = social_number(social_field(&line));
		social_copy(f->game, sizeof(f->game), social_field(&line));
		a = social_field(&line);
		f->state = !strcmp(a, "playing") ? SOCIAL_PLAYING : !strcmp(a, "lobby") ? SOCIAL_LOBBY : SOCIAL_MENU;
		social_copy(f->text, sizeof(f->text), social_field(&line));
		f->open = social_number(social_field(&line));
		if (f->online && !social_unhex(f->key, social_field(&line), 32))
			f->online = SOCIAL_AWAY;
		social->count++;
	}
	else if (!strcmp(word, "asks"))
	{
		if (social->asked == SOCIAL_ASKS)
			return;
		a = social_field(&line);
		social_copy(social->asks[social->asked], SOCIAL_NAME, a);
		for (i = 0; i < olds; i++)
			if (!strcmp(old[i], social->asks[social->asked]))
				break;
		if (i == olds)
			social_tell(social, SOCIAL_EVENT_ASKED, a, "", "", 0, 0);
		social->asked++;
	}
	else if (!strcmp(word, "call"))
		social_heard(social, now, line);
	else if (!strcmp(word, "more"))
		social->more = social_number(line);
	else if (!strcmp(word, "done"))
	{
		a = social_field(&line);
		b = social_field(&line);
		social_tell(social, SOCIAL_EVENT_DONE, b, a, social_field(&line), 0, 0);
	}
	else if (!strcmp(word, "error"))
	{
		a = social_field(&line);
		social_tell(social, SOCIAL_EVENT_ERROR, a, social_field(&line), "", 0, 0);
	}
	else if (!strcmp(word, "counted"))
	{
		a = social_field(&line);
		if (social_number(social_field(&line)))
			social_tell(social, SOCIAL_EVENT_COUNTED, a, "", "", 0, 0);
	}
	else if (!strcmp(word, "best"))
	{
		a = social_field(&line);
		b = social_field(&line);
		c = social_field(&line);
		social_tell(social, SOCIAL_EVENT_BEST, a, "", b, social_number(c), social_number(social_field(&line)));
	}
	else if (!strcmp(word, "won"))
	{
		a = social_field(&line);
		b = social_field(&line);
		c = social_field(&line);
		d = social_field(&line);
		social_tell(social, SOCIAL_EVENT_AWARD, a, b, c, social_number(d), 0);
	}
	else if (!strcmp(word, "unread"))
		social->unread = social_number(line);
	else if (!strcmp(word, "note"))
		social_noted(social, line);
	else if (!strcmp(word, "event"))
		social_planned(social, line, plan, plans);
	else if (!strcmp(word, "look"))
		social_wears(social, line);
	else if (!strcmp(word, "met"))
		social_tell(social, SOCIAL_EVENT_MET, social_field(&line), "", "", 0, 0);
}

static void social_lines(social_client *social, uint32_t now, const char *text, int length)
{
	char line[600], old[SOCIAL_ASKS][SOCIAL_NAME];
	social_plan plan[SOCIAL_PLANS];
	int olds = social->asked, plans = social->plans, at = 0, size;

	memcpy(old, social->asks, sizeof(old));
	memcpy(plan, social->plan, sizeof(plan));
	social->count = social->more = social->asked = 0;
	social->unread = social->notes = social->plans = 0;
	while (at < length)
	{
		for (size = 0; text[at + size] != '\n'; size++)
			;
		if (size < (int)sizeof(line))
		{
			memcpy(line, text + at, (size_t)size);
			line[size] = 0;
			social_line(social, now, line, old, olds, plan, plans);
		}
		at += size + 1;
	}
}

void social_answer(social_client *social, uint32_t now, int status, const char *text)
{
	int length, i;

	if (!social->waiting)
		return;
	if (social->waiting == 2)
	{
		social->waiting = 0;
		social_face_answer(social, now, status, text);
		return;
	}
	social->waiting = 0;
	social->last = now;
	for (i = social->invites - 1; i >= 0; i--)
		if (now - social->calls[i].at > 5 * 60000)
			social_invite_done(social, social->calls[i].id);
	if (status == 200 && social->state == SOCIAL_CONNECTING && social_welcome(social, text))
	{
		social->state = SOCIAL_ON;
		social->failures = 0;
		social->due = now;
		return;
	}
	if (status == 200 && social->state == SOCIAL_ON && (length = social_opened(social->session, text)) != 0
		&& !strncmp(text, "ok\t", 3) && (uint32_t)social_number(text + 3) == social->number)
	{
		if (social->sent > 0)
		{
			social->queued -= social->sent;
			memmove(social->queue, social->queue + social->sent, (size_t)social->queued);
		}
		social->sent = 0;
		social->failures = 0;
		social->due = now + (social->said == SOCIAL_PLAYING ? 30000 : 15000);
		social->quick = social->queued > 0;
		social_lines(social, now, text, length);
		return;
	}
	/* errors are not sealed: they can only make it try again, or later */
	if (!strncmp(text, "error\tsession\t", 14) || !strncmp(text, "error\told\t", 10))
	{
		social->state = SOCIAL_CONNECTING;
		social_fail(social, now, 0);
	}
	else if (!strncmp(text, "error\taccount\t", 14) && social->state == SOCIAL_CONNECTING)
		social->state = SOCIAL_NOT_LINKED;
	else if (!strncmp(text, "error\taccount\t", 14))
	{
		social->state = SOCIAL_CONNECTING;
		social->due = now;
	}
	else if (!strncmp(text, "error\tgame\t", 11))
		social->state = SOCIAL_REFUSED;
	else
		social_fail(social, now, status ? 30000 : 0);
	if (social->failures > 2)        /* nobody knows any more who is there */
		social->count = social->more = 0;
}

int social_next(social_client *social, social_event *event)
{
	if (!social->event_count)
		return 0;
	*event = social->events[social->event_first];
	social->event_first = (social->event_first + 1) % SOCIAL_EVENTS;
	social->event_count--;
	return 1;
}

/* ---------- what the game says */

void social_at(social_client *social, int state, const char *text, int open)
{
	char clean[sizeof(social->text)];

	social_copy(clean, sizeof(clean), text);
	if (state == social->said && open == social->open && !strcmp(clean, social->text))
		return;
	social->said = state;
	social->open = open;
	strcpy(social->text, clean);
	social->quick = 1;
}

void social_soon(social_client *social, uint32_t when)
{
	if (!social->failures && social->state == SOCIAL_ON && (int32_t)(social->due - when) > 0 && when - social->last >= 4000)
		social->due = when;
}

int social_friend_word(social_client *social, const char *word, const char *name)
{
	char line[48];
	int at = social_put(line, 0, sizeof(line), word);

	at = social_put(line, at, sizeof(line), "\t");
	at = social_put_field(line, at, sizeof(line), name);
	at = social_put(line, at, sizeof(line), "\n");
	if (at >= (int)sizeof(line) - 1)
		return 0;
	return social_queue(social, line, at);
}

void social_messages(social_client *social)
{
	social->mail = 1;
	social->quick = 1;
}

int social_say(social_client *social, const char *name, const char *text)
{
	char line[8 + SOCIAL_NAME + SOCIAL_SAY];
	int at, i;

	for (i = 0; text[i] && (unsigned char)text[i] <= ' '; i++)
		;
	if (!text[i] || strlen(text) > SOCIAL_SAY || strlen(name) >= SOCIAL_NAME)
		return 0;
	at = social_put(line, 0, sizeof(line), "say\t");
	at = social_put_field(line, at, sizeof(line), name);
	at = social_put(line, at, sizeof(line), "\t");
	at = social_put_field(line, at, sizeof(line), text);
	at = social_put(line, at, sizeof(line), "\n");
	return social_queue(social, line, at);
}

int social_read(social_client *social, const social_note *note)
{
	char line[8 + SOCIAL_NAME + 12], name[SOCIAL_NAME];
	int id = note->id, at, i, left = 0;

	social_copy(name, sizeof(name), note->from);         /* (it may be one of those that move) */
	at = social_put(line, 0, sizeof(line), "read\t");
	at = social_put_field(line, at, sizeof(line), name);
	at = social_put(line, at, sizeof(line), "\t");
	at = social_put_number(line, at, sizeof(line), (uint32_t)id);
	at = social_put(line, at, sizeof(line), "\n");
	if (!social_queue(social, line, at))
		return 0;
	strcpy(social->read[social->read_at].name, name);
	social->read[social->read_at].id = id;
	social->read_at = (social->read_at + 1) % 4;
	for (i = 0; i < social->notes; i++)
	{
		if (social->note[i].id <= id && !strcmp(social->note[i].from, name))
			continue;
		if (left != i)
			social->note[left] = social->note[i];
		left++;
	}
	social->unread -= social->notes - left;
	if (social->unread < left)
		social->unread = left;
	social->notes = left;
	return 1;
}

void social_match_id(char id[33], const void *shared, int size)
{
	uint8_t hash[32];

	social_hash(hash, "xbhs match\n", (const uint8_t *)shared, size, "", 0);
	social_hex(id, hash, 16);
}

int social_match(social_client *social, const char *id, const char *mode, const char *map, int won, int seconds, int slot, const char *const *rows, int count)
{
	char line[1024];
	int at, i;

	at = social_put(line, 0, sizeof(line), "match\t");
	at = social_put(line, at, sizeof(line), id);
	at = social_put(line, at, sizeof(line), "\t");
	at = social_put(line, at, sizeof(line), mode);
	at = social_put(line, at, sizeof(line), "\t");
	at = social_put(line, at, sizeof(line), map);
	at = social_put(line, at, sizeof(line), won ? "\t1\t" : "\t0\t");
	at = social_put_number(line, at, sizeof(line), seconds > 0 ? (uint32_t)seconds : 0);
	at = social_put(line, at, sizeof(line), "\t");
	at = social_put_number(line, at, sizeof(line), (uint32_t)slot);
	at = social_put(line, at, sizeof(line), "\n");
	for (i = 0; i < count; i++)
	{
		if (!rows[i] || !rows[i][0])
			continue;
		at = social_put(line, at, sizeof(line), "row\t");
		at = social_put_number(line, at, sizeof(line), (uint32_t)i);
		at = social_put(line, at, sizeof(line), "\t");
		at = social_put_field(line, at, sizeof(line), rows[i]);
		at = social_put(line, at, sizeof(line), "\n");
	}
	if (at >= (int)sizeof(line) - 1)
		return 0;
	return social_queue(social, line, at);
}

void social_bye(social_client *social)
{
	if (social->queued + 5 < SOCIAL_QUEUE)
	{
		memcpy(social->queue + social->queued, "bye\n", 4);
		social->queued += 4;
	}
	social->failures = 0;
	social->waiting = 0;
	social->last -= 1000;
	social->quick = 1;
}
