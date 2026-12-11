/*
 * nettime - set the clock from the internet.
 *
 *   nettime [-n] [-q] [host[:port]]
 *
 * ELKS's network stack (ktcp) only gives programs TCP, so NTP (UDP) can't
 * be used. Instead nettime asks a web server for its front page header
 * ("HEAD / HTTP/1.0") and reads the time from its "Date:" line, which
 * every web server sends, in UTC, to the second. That is plenty for a
 * clock that shows minutes.
 *
 * The system clock is set to that time and written to the hardware clock
 * in UTC ("clock -w -u"; /etc/rc.sys reads it back with "clock -s -u").
 * The local time zone is the TZ= line in /bootopts.
 *
 *   -n   only print the time, don't set the clock
 *   -q   print nothing (for the desktop's start-up)
 *   host default: the word in /etc/nettime.host, else google.com
 *
 * Exit status: 0 set (or printed), 1 no answer, 2 bad answer, 3 not set.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <time.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#ifndef ELKS
#include <netdb.h>
#endif

#define DEFAULT_HOST	"google.com"
#define HOST_FILE	"/etc/nettime.host"

static int quiet;

static void say(const char *s)
{
	if (!quiet)
		write(2, s, strlen(s));
}

#ifdef ELKS
static int net_connect(const char *host, int port)
{
	struct sockaddr_in a;
	int fd = socket(AF_INET, SOCK_STREAM, 0);

	if (fd < 0)
		return -1;
	a.sin_family = AF_INET;
	a.sin_port = PORT_ANY;
	a.sin_addr.s_addr = INADDR_ANY;
	if (bind(fd, (struct sockaddr *)&a, sizeof(a)) < 0)
		goto error;
	a.sin_family = AF_INET;
	a.sin_port = htons(port);
	a.sin_addr.s_addr = in_gethostbyname((char *)host);
	if (!a.sin_addr.s_addr)
		goto error;
	if (in_connect(fd, (struct sockaddr *)&a, sizeof(a), 10) < 0)
		goto error;
	return fd;
error:
	close(fd);
	return -1;
}
#else
/* for testing on a PC */
static int net_connect(const char *host, int port)
{
	struct addrinfo hints, *res;
	char ps[8];
	int fd;

	memset(&hints, 0, sizeof(hints));
	hints.ai_family = AF_INET;
	hints.ai_socktype = SOCK_STREAM;
	snprintf(ps, sizeof(ps), "%d", port);
	if (getaddrinfo(host, ps, &hints, &res))
		return -1;
	fd = socket(AF_INET, SOCK_STREAM, 0);
	if (fd >= 0 && connect(fd, res->ai_addr, res->ai_addrlen) < 0) {
		close(fd);
		fd = -1;
	}
	freeaddrinfo(res);
	return fd;
}
#endif

/* days from 1970-01-01 to y-m-d (m 1-12), for any Gregorian date */
static long days_from_civil(int y, int m, int d)
{
	long era, yoe, doy, doe;

	y -= m <= 2;
	era = (y >= 0 ? y : y - 399) / 400;
	yoe = y - era * 400;
	doy = (153L * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
	doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
	return era * 146097L + doe - 719468L;
}

/*
 * "Date: Thu, 10 Dec 2026 02:41:00 GMT" -> seconds since 1970, or -1.
 */
static long parse_date(const char *p)
{
	static const char months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
	char mon[4];
	int d, y, h, mi, s, m;
	const char *q;

	while (*p == ' ')
		p++;
	q = strchr(p, ',');		/* skip the day name */
	if (q)
		p = q + 1;
	if (sscanf(p, "%d %3s %d %d:%d:%d", &d, mon, &y, &h, &mi, &s) != 6)
		return -1;
	mon[3] = '\0';
	q = strstr(months, mon);
	if (!q || (q - months) % 3)
		return -1;
	m = (q - months) / 3 + 1;
	if (y < 2000 || y > 2099 || d < 1 || d > 31 || h > 23 || mi > 59 || s > 60)
		return -1;
	return days_from_civil(y, m, d) * 86400L + h * 3600L + mi * 60L + s;
}

/* the Date: line from a HEAD answer; t gets the time */
static int ask(const char *host, int port, long *t)
{
	static char buf[1024];
	char *p, *e;
	int fd, n, len = 0;

	fd = net_connect(host, port);
	if (fd < 0)
		return 1;
	snprintf(buf, sizeof(buf), "HEAD / HTTP/1.0\r\nHost: %s\r\n"
		"User-Agent: nettime\r\nConnection: close\r\n\r\n", host);
	if (write(fd, buf, strlen(buf)) < 0) {
		close(fd);
		return 1;
	}
	/* the headers are small: read until the blank line or the end */
	while (len < (int)sizeof(buf) - 1 &&
	    (n = read(fd, buf + len, sizeof(buf) - 1 - len)) > 0) {
		len += n;
		buf[len] = '\0';
		if (strstr(buf, "\r\n\r\n") || strstr(buf, "\n\n"))
			break;
	}
	close(fd);
	buf[len] = '\0';
	if (strncmp(buf, "HTTP/", 5))
		return 2;
	for (p = buf; p && *p; p = e) {
		e = strchr(p, '\n');
		if (e)
			*e++ = '\0';
		if (!strncasecmp(p, "Date:", 5)) {
			*t = parse_date(p + 5);
			return *t < 0 ? 2 : 0;
		}
	}
	return 2;
}

static void read_host(char *host, int size)
{
	int fd = open(HOST_FILE, O_RDONLY), n, i;

	if (fd < 0)
		return;
	n = read(fd, host, size - 1);
	close(fd);
	if (n <= 0)
		return;
	host[n] = '\0';
	for (i = 0; host[i] > ' '; i++)
		continue;
	host[i] = '\0';
	if (!i)
		strcpy(host, DEFAULT_HOST);
}

int main(int argc, char **argv)
{
	static char host[64] = DEFAULT_HOST;
	struct timeval tv;
	time_t tt;
	long t;
	int dry = 0, port = 80, i, r, pid;
	char *c;

	read_host(host, sizeof(host));
	for (i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-n"))
			dry = 1;
		else if (!strcmp(argv[i], "-q"))
			quiet = 1;
		else if (argv[i][0] == '-') {
			say("usage: nettime [-n] [-q] [host[:port]]\n");
			return 3;
		} else {
			strncpy(host, argv[i], sizeof(host) - 1);
			host[sizeof(host) - 1] = '\0';
		}
	}
	c = strchr(host, ':');
	if (c) {
		*c = '\0';
		port = atoi(c + 1);
	}

	r = ask(host, port, &t);
	if (r == 1) {
		say("nettime: no answer from ");
		say(host);
		say(" (is the network up?)\n");
		return 1;
	}
	if (r) {
		say("nettime: no time in the answer\n");
		return 2;
	}
	tt = t;
#ifndef ELKS
	dry = 1;		/* a test build on a PC never sets the PC's clock */
#endif
	if (!dry) {
		tv.tv_sec = t;
		tv.tv_usec = 0;
		if (settimeofday(&tv, NULL) < 0) {
			say("nettime: can't set the clock\n");
			return 3;
		}
		/* and the hardware clock, in UTC */
		pid = fork();
		if (pid == 0) {
			int fd = open("/dev/null", O_WRONLY);
			if (fd >= 0) {
				dup2(fd, 1);
				dup2(fd, 2);
			}
			execl("/bin/clock", "clock", "-w", "-u", (char *)NULL);
			_exit(1);
		}
		if (pid > 0)
			waitpid(pid, NULL, 0);
	}
	if (!quiet) {
		printf("%s%s", dry ? "" : "Clock set: ", ctime(&tt));
		fflush(stdout);
	}
	return 0;
}
