/* SPDX-License-Identifier: BSD-2-Clause OR CC0-1.0

HTTP.H: one small plain HTTP request, for nxdk (lwIP, after nxNetInit) and for
Linux. It waits, up to HTTP_PATIENCE seconds, so call it from a loading screen
or a thread of its own. Not for big files. */

#ifndef HTTP_H
#define HTTP_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef NXDK
#include <lwip/netdb.h>
#include <lwip/sockets.h>
#include <windows.h>
#define HTTP_CLOSE lwip_close
#define HTTP_SELECT lwip_select
#define HTTP_FLAGS(line) lwip_fcntl(line, F_SETFL, O_NONBLOCK)
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#define HTTP_CLOSE close
#define HTTP_SELECT select
#define HTTP_FLAGS(line) fcntl(line, F_SETFL, O_NONBLOCK)
#endif

#define HTTP_PATIENCE 10
/* (or whoever includes this says what makes it give up at once) */
#ifndef HTTP_STOPPED
#define HTTP_STOPPED 0
#endif

static long http_seconds(void)
{
#ifdef NXDK
	return (long)(GetTickCount() / 1000);
#else
	struct timespec now;

	clock_gettime(CLOCK_MONOTONIC, &now);
	return (long)now.tv_sec;
#endif
}

/* until there is something to read, or room to write. 0: it took too long */
static int http_wait(int line, int writing, long until)
{
	fd_set set;
	struct timeval patience;
	int there = 0;

	while (!there && !(HTTP_STOPPED) && until - http_seconds() > 0)
	{
		patience.tv_sec = 0;
		patience.tv_usec = 200000;
		FD_ZERO(&set);
		FD_SET(line, &set);
		there = HTTP_SELECT(line + 1, writing ? 0 : &set, writing ? &set : 0, 0, &patience);
	}
	return there > 0;
}

/* body: 0 for a GET, else what to POST. The answer goes to out as text, cut
off at size (out may be body too). The status (200, 404...), or 0 when there was no answer */
static int http_ask(const unsigned char address[4], int port, const char *host, const char *path,
	const char *body, char *out, int size)
{
	struct sockaddr_in to;
	char head[512], *start;
	int line, got, length = 0, status = 0, sent = 0, all, wrong = 0, in_head = 1;
	socklen_t wrong_size = sizeof(wrong);
	long until = http_seconds() + HTTP_PATIENCE;

	all = snprintf(head, sizeof(head), "%s %s HTTP/1.0\r\nHost: %s\r\nUser-Agent: xboxgames-online\r\nConnection: close\r\n",
		body ? "POST" : "GET", path, host);
	if (body && all < (int)sizeof(head))
		all += snprintf(head + all, sizeof(head) - all, "Content-Type: text/plain\r\nContent-Length: %d\r\n", (int)strlen(body));
	if (all < (int)sizeof(head))
		all += snprintf(head + all, sizeof(head) - all, "\r\n%s", body ? body : "");
	/* only now: body and out may be the same memory */
	out[0] = 0;
	if (all >= (int)sizeof(head))
		return 0;
	memset(&to, 0, sizeof(to));
	to.sin_family = AF_INET;
	to.sin_port = htons((unsigned short)port);
	memcpy(&to.sin_addr, address, 4);
	line = socket(AF_INET, SOCK_STREAM, 0);
	if (line < 0)
		return 0;
	/* (it says that it is still busy, so the answer to connect means nothing) */
	HTTP_FLAGS(line);
	connect(line, (struct sockaddr *)&to, sizeof(to));
	if (http_wait(line, 1, until) && !getsockopt(line, SOL_SOCKET, SO_ERROR, &wrong, &wrong_size) && !wrong)
	{
		while (sent < all && http_wait(line, 1, until) && (got = (int)send(line, head + sent, (size_t)(all - sent), 0)) > 0)
			sent += got;
		/* (the head goes through out too, and away as it comes: cloudflare's alone is over 1000 letters) */
		while (sent == all && length < size - 1 && http_wait(line, 0, until) &&
			(got = (int)recv(line, out + length, (size_t)(size - 1 - length), 0)) > 0)
		{
			length += got;
			out[length] = 0;
			if (!in_head)
				continue;
			if (!status && length > 12)
				status = strncmp(out, "HTTP/1.", 7) ? -1 : atoi(out + 9);
			if ((start = strstr(out, "\r\n\r\n")))
			{
				in_head = 0;
				length -= (int)(start + 4 - out);
				memmove(out, start + 4, (size_t)length + 1);
			}
			else if (status && length > 3)
			{
				/* (the empty line can come in two parts) */
				memmove(out, out + length - 3, 4);
				length = 3;
			}
		}
	}
	HTTP_CLOSE(line);
	out[length] = 0;
	if (status <= 0 || in_head)
	{
		out[0] = 0;
		return 0;
	}
	return status;
}

#endif
