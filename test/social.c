/* A console for test/social.test.js: a line on stdin is a command, or the
answer to the request it printed. */
#include "../client/social.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static social_client social;
static social_face faces[3];

static int randoms(void *user, void *buffer, int size)
{
	static unsigned int seed;
	int i;

	if (!seed)
		seed = *(unsigned int *)user;
	for (i = 0; i < size; i++)
		((unsigned char *)buffer)[i] = (unsigned char)((seed = seed * 1103515245u + 12345u) >> 16);
	return 1;
}

int main(int argc, char **argv)
{
	static char line[20000], text[SOCIAL_TEXT], name[64], rest[1000];
	unsigned int seed = (unsigned int)atoi(argv[2]);
	social_config config = { 0, randoms, "bruteforce", "test" };
	link_account account;
	social_event event;
	uint32_t now = 0xfffffff0u;       /* the clock runs over */
	int i, j, status;
	const social_look *look;
	const uint8_t *data;

	(void)argc;
	config.user = &seed;
	if (!link_read(&account, argv[1]))
		return 1;
	social_start(&social, &config, &account, now);
	setvbuf(stdout, 0, _IONBF, 0);
	while (fgets(line, sizeof(line), stdin))
	{
		line[strcspn(line, "\r\n")] = 0;
		if (sscanf(line, "wait %d", &i) == 1)
			now += (uint32_t)i;
		else if (sscanf(line, "at %d %d %[^\n]", &i, &j, rest) == 3)
			social_at(&social, i, rest, j);
		else if (sscanf(line, "word %63s %63s", rest, name) == 2)
			printf("queued %d\n", social_friend_word(&social, rest, name));
		else if (!strcmp(line, "messages"))
			social_messages(&social);
		else if (!strcmp(line, "faces"))
			social_faces(&social, faces, 3);
		else if (sscanf(line, "face %63s", name) == 1)
		{
			look = social_look_of(&social, name);
			data = social_face_of(&social, look, now);
			printf("face ");
			for (i = 0; data && i < SOCIAL_FACE_BYTES; i++)
				printf("%02x", data[i]);
			printf("\n");
		}
		else if (sscanf(line, "draw %63s %d", name, &j) == 2)
		{
			static uint32_t pixels[64 * 64];

			social_face_draw(social_face_of(&social, social_look_of(&social, name), now), pixels, j, j);
			for (i = 0; i < j * j; i++)
				printf("%08x", (unsigned int)pixels[i]);
			printf("\n");
		}
		else if (sscanf(line, "say %63s %999[^\n]", name, rest) == 2)
			printf("queued %d\n", social_say(&social, name, rest));
		else if (sscanf(line, "read %d", &i) == 1)
			printf("queued %d\n", i < social.notes ? social_read(&social, &social.note[i]) : -1);
		else if (sscanf(line, "invite %63s %63s", name, rest) == 2)
		{
			for (i = 0; i < social.count; i++)
				if (!strcmp(social.friends[i].name, name))
					printf("queued %d\n", social_invite_friend(&social, &social.friends[i], rest));
		}
		else if (sscanf(line, "match %63s %d %d", name, &i, &j) == 3)
		{
			const char *rows[3] = { "score=30,kills=30,heads=11,lost=0", "", "score=12,kills=12,heads=2,lost=1" };
			char id[33];

			social_match_id(id, name, (int)strlen(name));
			printf("queued %d\n", social_match(&social, id, "mission", "3", i, 600, j, rows, 3));
		}
		else if (!strcmp(line, "bye"))
			social_bye(&social);
		else if (!strcmp(line, "request"))
		{
			const char *path;

			i = social_request(&social, now, text, sizeof(text), &path);
			if (i != (i ? (int)strlen(text) : 0))
				return 2;
			printf("request %s ", i ? path : "none");
			for (j = 0; j < i; j++)
				printf("%02x", (unsigned char)text[j]);
			printf("\n");
		}
		else if (sscanf(line, "answer %d", &status) == 1)
		{
			const char *hex = strrchr(line, ' ') + 1;

			for (i = 0; hex[i * 2] && hex[i * 2 + 1] && i < SOCIAL_TEXT - 1; i++)
			{
				unsigned int value;

				sscanf(hex + i * 2, "%2x", &value);
				text[i] = (char)value;
			}
			text[i] = 0;
			social_answer(&social, now, status, text);
		}
		else if (!strcmp(line, "show"))
		{
			printf("state %d\nuser %s\n", social.state, social.user);
			for (i = 0; i < social.count; i++)
				printf("friend %s %d %d %d %s|%s\n", social.friends[i].name, social.friends[i].online, social.friends[i].state, social.friends[i].open, social.friends[i].game, social.friends[i].text);
			for (i = 0; i < social.asked; i++)
				printf("asks %s\n", social.asks[i]);
			for (i = 0; i < social.invites; i++)
				printf("invite %s %s\n", social.calls[i].from, social.calls[i].code);
			printf("unread %d\n", social.unread);
			for (i = 0; i < social.notes; i++)
				printf("note %s %d|%s\n", social.note[i].from, social.note[i].seconds, social.note[i].text);
			for (i = 0; i < social.plans; i++)
				printf("plan %s|%s|%d\n", social.plan[i].title, social.plan[i].game, social.plan[i].minutes);
			for (i = 0; i < social.looked; i++)
				printf("look %s %d %06x|%s\n", social.looks[i].name, social.looks[i].pictured, (unsigned int)social.looks[i].color, social.looks[i].title);
			while (social_next(&social, &event))
				printf("event %d %s|%s|%s|%d|%d\n", event.type, event.name, event.text, event.note, event.number, event.was);
			printf("queue %d %d\n", social.queued, social.event_count);
		}
		printf(".\n");
	}
	return 0;
}
