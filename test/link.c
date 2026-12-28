/* the console's side of linking against a store on this machine:
link <port> <store key in hex>. Prints what it does, for link.test.js */

#include "../client/http.h"
#include "../client/link.h"

#include <sys/random.h>

int main(int count, char **args)
{
	static const unsigned char here[4] = { 127, 0, 0, 1 };
	link_try try;
	link_account account, again;
	uint8_t random[32], store[32];
	char text[512], path[128], sign[65];
	int port = atoi(args[1]), i, state, tries;
	unsigned value;

	if (count != 3)
		return 2;
	for (i = 0; i < 32; i++)
	{
		sscanf(args[2] + i * 2, "%2x", &value);
		store[i] = (uint8_t)value;
	}
	if (getrandom(random, 32, 0) != 32)
		return 2;
	link_ask(&try, random, store, "Test Xbox\t2", text, sizeof(text));
	i = http_ask(here, port, "localhost", LINK_START, text, text, sizeof(text));
	if (!link_answer(&try, text))
	{
		printf("refused %d\n", i);
		return 1;
	}
	/* one letter of it changed: not the store's any more */
	text[5] = text[5] == 'A' ? 'B' : 'A';
	if (link_answer(&try, text))
		return 3;
	printf("code %s\n", try.code);
	fflush(stdout);
	snprintf(path, sizeof(path), LINK_POLL "%s", try.ticket);
	for (tries = 0; tries < 100; tries++)
	{
		if (!http_ask(here, port, "localhost", path, 0, text, sizeof(text)))
			return 4;
		state = link_poll(&try, text, &account);
		if (state != LINK_WAITING)
			break;
		usleep(50000);
	}
	if (state != LINK_DONE)
	{
		printf("bad %s\n", link_error(text) ? link_error(text) : text);
		return 1;
	}
	if (!link_write(&account, text, sizeof(text)) || !link_read(&again, text) || memcmp(&account, &again, sizeof(account)))
		return 5;
	if (link_read(&again, "") || link_read(&again, "key=ABC\r\n") || link_read(&again, "user=x") || link_write(&account, text, 20))
		return 6;
	link_sign(&account, "tsfp upload", "c35020473aed1b4642cd726cad727b63fff2824ad68cedd7ffb73c7cbd890479", sign);
	printf("linked %s %s %s\n", account.id, account.user, sign);
	/* the numbers in the store's own TSFP-MAPS.md */
	if (!link_typed(&account, "pfny-766L-9Q2G-VDZG-JXHJ"))
		return 7;
	link_sign(&account, "tsfp upload", "c35020473aed1b4642cd726cad727b63fff2824ad68cedd7ffb73c7cbd890479", sign);
	return strcmp(sign, "bfeb02f019bbb891c673d40964627a0cc38597d4cd05485e8a915c472a2495ce") ? 8 : 0;
}
