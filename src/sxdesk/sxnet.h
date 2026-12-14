/*
 * sxnet.h - open a TCP connection to a server on the network, for the
 * programs that talk to tools/store-server.py on a PC: the Store
 * (sxstore) and Backup (sxbackup).
 *
 * On ELKS, ktcp gives programs TCP only; names are looked up with
 * in_gethostbyname (an address like 192.168.1.20 works without DNS). The
 * host build (the X11 preview) uses getaddrinfo instead.
 *
 * Include it after <sys/socket.h>, <netinet/in.h>, <arpa/inet.h> (and
 * <netdb.h> on the host).
 */
#ifndef SXNET_H
#define SXNET_H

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

#endif
