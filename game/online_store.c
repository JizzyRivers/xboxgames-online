/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

ONLINE_STORE.C: see online_store.h. C89, for the SDK's own compiler. */

#include <xtl.h>
#include <winsockx.h>

#include "online_store.h"

#define ONLINE_STORE_CONNECT_MS 8000
#define ONLINE_STORE_QUIET_MS 10000
#define ONLINE_STORE_NAME_MS 8000
#define ONLINE_STORE_HEAD 2048

enum { STORE_OFF, STORE_ADDRESS, STORE_NAME, STORE_IDLE, STORE_CONNECT, STORE_SEND, STORE_READ };

social_client online_store = { 0 };

static struct
{
	int step, up, failures;
	SOCKET socket;
	XNDNS *lookup;
	DWORD since;
	const char *host;
	uint8_t fallback[4], address[4];
	uint16_t port;
	int size, at;
	char out[SOCIAL_TEXT + 256];
	char in[SOCIAL_TEXT + ONLINE_STORE_HEAD + 1];
} online_store_work = { 0 };

static void put(const char *what) { strcpy(online_store_work.out + online_store_work.size, what); online_store_work.size += strlen(what); }

static void put_number(int value)
{
	char text[12], *p = text + 11;

	*p = 0;
	do
		*--p = (char)('0' + value % 10);
	while ((value /= 10) != 0);
	put(p);
}

static void hang_up(void)
{
	if (online_store_work.socket != INVALID_SOCKET)
		closesocket(online_store_work.socket);
	online_store_work.socket = INVALID_SOCKET;
	online_store_work.step = STORE_IDLE;
}

static void answered(int status, const char *text)
{
	hang_up();
	online_social_answer(&online_store, GetTickCount(), status, text);
	online_store_work.failures = status ? 0 : online_store_work.failures + 1;
	if (online_store_work.failures >= 3)          /* it may have moved */
	{
		online_store_work.failures = 0;
		online_store_work.since = GetTickCount();
		online_store_work.step = STORE_ADDRESS;
	}
}

static int read_key(char *text, int size)
{
	DWORD got = 0;
	HANDLE file = CreateFile(LINK_FILE, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);

	if (file != INVALID_HANDLE_VALUE)
	{
		if (!ReadFile(file, text, size - 1, &got, NULL))
			got = 0;
		CloseHandle(file);
	}
	text[got] = 0;
	return got != 0;
}

int online_store_start(const char *game, const char *version, const char *host, const uint8_t *address, uint16_t port, const char *key)
{
	social_config config;
	link_account account;
	char text[161];

	online_store_stop();
	memset(&account, 0, sizeof(account));
	text[0] = 0;
	if (key || read_key(text, sizeof(text)))
		online_link_read(&account, key ? key : text);
	memset(text, 0, sizeof(text));
	memset(&config, 0, sizeof(config));
	config.random = online_net_random;
	config.game = game;
	config.version = version;
	if (!account.id[0])
	{
		online_social_start(&online_store, &config, &account, GetTickCount());
		return 0;
	}
	if (!online_net_up())
		return 0;
	online_store_work.up = 1;
	if (!online_social_start(&online_store, &config, &account, GetTickCount()))
	{
		online_store_stop();
		return 0;
	}
	memset(&account, 0, sizeof(account));
	online_store_work.host = host ? host : SOCIAL_HOST;
	online_store_work.port = port ? port : 80;
	memset(online_store_work.fallback, 0, 4);
	if (address)
		memcpy(online_store_work.fallback, address, 4);
	online_store_work.failures = 0;
	online_store_work.since = GetTickCount();
	online_store_work.step = STORE_ADDRESS;
	return 1;
}

int online_store_running(void) { return online_store_work.step != STORE_OFF; }

void online_store_stop(void)
{
	if (online_store_work.step != STORE_OFF)
	{
		if (online_store_work.lookup)
			XNetDnsRelease(online_store_work.lookup);
		online_store_work.lookup = NULL;
		hang_up();
	}
	if (online_store_work.up)
		online_net_down();
	online_store_work.up = 0;
	online_store_work.step = STORE_OFF;
	online_store_work.socket = INVALID_SOCKET;
	online_store.state = SOCIAL_OFF;
	online_store.count = online_store.asked = online_store.invites = 0;
	online_store.unread = online_store.notes = online_store.plans = online_store.looked = 0;
}

static void begin(void)
{
	char *body = online_store_work.in;             /* nothing is read now */
	SOCKADDR_IN address;
	const char *path;
	u_long yes = 1;
	int size = online_social_request(&online_store, GetTickCount(), body, SOCIAL_TEXT, &path);

	if (!size)
		return;
	online_store_work.size = online_store_work.at = 0;
	put("POST ");
	put(path);
	put(" HTTP/1.0\r\nHost: ");
	put(online_store_work.host[0] ? online_store_work.host : SOCIAL_HOST);
	put("\r\nContent-Type: text/plain\r\nContent-Length: ");
	put_number(size);
	put("\r\n\r\n");
	put(body);
	body[0] = 0;
	online_store_work.since = GetTickCount();
	online_store_work.socket = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (online_store_work.socket == INVALID_SOCKET)
	{
		answered(0, "");
		return;
	}
	online_store_work.step = STORE_CONNECT;
	memset(&address, 0, sizeof(address));
	address.sin_family = AF_INET;
	address.sin_port = htons(online_store_work.port);
	memcpy(&address.sin_addr, online_store_work.address, 4);
	if (ioctlsocket(online_store_work.socket, FIONBIO, &yes) ||
		connect(online_store_work.socket, (const struct sockaddr *)&address, sizeof(address)) && WSAGetLastError() != WSAEWOULDBLOCK)
		answered(0, "");
}

/* 1 when the answer is complete, -1 when it makes no sense */
static int complete(int closed, int *status, char **body)
{
	char *end, *line;
	int have, want = -1, i;

	online_store_work.in[online_store_work.at] = 0;
	end = strstr(online_store_work.in, "\r\n\r\n");
	if (!end)
		return closed || online_store_work.at > ONLINE_STORE_HEAD * 2 ? -1 : 0;
	if (memcmp(online_store_work.in, "HTTP/1.", 7) || online_store_work.in[8] != ' ')
		return -1;
	*status = (online_store_work.in[9] - '0') * 100 + (online_store_work.in[10] - '0') * 10 + online_store_work.in[11] - '0';
	*body = end + 4;
	have = online_store_work.at - (*body - online_store_work.in);
	for (line = strstr(online_store_work.in, "\r\n"); line && line < end; line = strstr(line + 2, "\r\n"))
		if (!_strnicmp(line + 2, "content-length:", 15))
			for (want = 0, i = 17; line[i] == ' ' || line[i] >= '0' && line[i] <= '9' && want < 100000; i++)
				if (line[i] != ' ')
					want = want * 10 + line[i] - '0';
	if (want >= SOCIAL_TEXT)
		return -1;
	if (want >= 0 ? have < want : !closed)
		return closed ? -1 : 0;
	if (want >= 0)
		(*body)[want] = 0;
	else if (have >= SOCIAL_TEXT)
		return -1;
	return 1;
}

void online_store_poll(void)
{
	DWORD waited = GetTickCount() - online_store_work.since;
	XNADDR own;
	char *body;
	int n, status, tries;

	switch (online_store_work.step)
	{
	case STORE_ADDRESS:
		if (waited > 0x7FFFFFFF)         /* waits before the next try */
			return;
		n = XNetGetTitleXnAddr(&own);
		if (n == XNET_GET_XNADDR_PENDING || !own.ina.s_addr)
			return;
		online_store_work.since = GetTickCount();
		online_store_work.step = STORE_NAME;
		if (!online_store_work.host[0] || XNetDnsLookup(online_store_work.host, NULL, &online_store_work.lookup))
			online_store_work.lookup = NULL;
		return;
	case STORE_NAME:
		if (online_store_work.lookup && online_store_work.lookup->iStatus == WSAEINPROGRESS && waited < ONLINE_STORE_NAME_MS)
			return;
		if (online_store_work.lookup && online_store_work.lookup->iStatus == 0 && online_store_work.lookup->cina)
			memcpy(online_store_work.address, &online_store_work.lookup->aina[0], 4);
		else
			memcpy(online_store_work.address, online_store_work.fallback, 4);
		if (online_store_work.lookup)
			XNetDnsRelease(online_store_work.lookup);
		online_store_work.lookup = NULL;
		online_store_work.step = online_store_work.address[0] ? STORE_IDLE : STORE_ADDRESS;
		online_store_work.since = GetTickCount() + (online_store_work.address[0] ? 0 : 30000);
		return;
	case STORE_IDLE:
		begin();
		return;
	case STORE_CONNECT:
	{
		struct timeval none = { 0, 0 };
		fd_set can, bad;

		FD_ZERO(&can);
		FD_ZERO(&bad);
		FD_SET(online_store_work.socket, &can);
		FD_SET(online_store_work.socket, &bad);
		n = select(0, NULL, &can, &bad, &none);
		if (n < 0 || n && FD_ISSET(online_store_work.socket, &bad) || waited > ONLINE_STORE_CONNECT_MS)
			answered(0, "");
		else if (n)
		{
			online_store_work.step = STORE_SEND;
			online_store_work.since = GetTickCount();
		}
		return;
	}
	case STORE_SEND:
		n = send(online_store_work.socket, online_store_work.out + online_store_work.at, online_store_work.size - online_store_work.at, 0);
		if (n > 0)
		{
			online_store_work.since = GetTickCount();
			online_store_work.at += n;
			if (online_store_work.at == online_store_work.size)
			{
				online_store_work.at = 0;
				online_store_work.step = STORE_READ;
			}
		}
		else if (waited > ONLINE_STORE_QUIET_MS || n < 0 && WSAGetLastError() != WSAEWOULDBLOCK)
			answered(0, "");
		return;
	case STORE_READ:
		for (tries = 0; tries < 8; tries++)
		{
			n = recv(online_store_work.socket, online_store_work.in + online_store_work.at, sizeof(online_store_work.in) - 1 - online_store_work.at, 0);
			if (n < 0 && WSAGetLastError() == WSAEWOULDBLOCK)
			{
				if (waited > ONLINE_STORE_QUIET_MS)
					answered(0, "");
				return;
			}
			if (n > 0)
			{
				online_store_work.since = GetTickCount();
				online_store_work.at += n;
			}
			switch (complete(n <= 0, &status, &body))
			{
			case 1: answered(status, body); return;
			case -1: answered(0, ""); return;
			}
			if (online_store_work.at >= (int)sizeof(online_store_work.in) - 1)
			{
				answered(0, "");
				return;
			}
		}
		return;
	}
}
