#include "ft_ping.h"

volatile sig_atomic_t	stop = 0;

static void	handle_signal(int sig)
{
	if (sig == SIGINT)
		stop = 1;
}

static void	install_handler(void)
{
	struct sigaction	sa;

	sa.sa_handler = handle_signal;
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = 0;
	sigaction(SIGINT, &sa, NULL);
}

/*
** Microseconds until the next packet is due. select() waits for that long, so
** receiving a packet never costs us a send slot and waiting never closes the
** receive window. Clamped at zero when the deadline has already passed.
*/
static void	time_until_send(long long last, int interval, struct timeval *tv)
{
	long long	remaining;

	remaining = (last + interval) - now_usec();
	if (remaining < 0)
		remaining = 0;
	tv->tv_sec = remaining / ONE_SEC;
	tv->tv_usec = remaining % ONE_SEC;
}

int	main(int argc, char **argv)
{
	ping_ctx			ctx;
	input_data			data;
	struct icmp_packet	pkt;
	struct sockaddr_in	from;
	struct timeval		timeout;
	socklen_t			fromlen;
	fd_set				readfds;
	ssize_t				nread;
	long long			last;
	size_t				seq;
	int					socketfd;
	int					interval;
	int					status;
	bool				finishing;
	char				buf[BUF_SIZE];
	char				ipstr[INET_ADDRSTRLEN];
	char				fromstr[INET_ADDRSTRLEN];

	setvbuf(stdout, NULL, _IOLBF, 0);
	install_handler();
	status = parser(argc, argv, &data);
	if (status == PARSE_DONE)			/* --help or --usage was printed */
		return (0);
	if (status != 0)
		return (status);

	memset(&ctx, 0, sizeof(ctx));
	ctx.dest = (struct sockaddr_in *)data.result->ai_addr;
	ctx.ident = htons(getpid() & 0xFFFF);	/* network order, compared as-is */
	ctx.verbose = data.verbose;
	init_rtts(&ctx.rtts);
	inet_ntop(AF_INET, &(ctx.dest->sin_addr), ipstr, sizeof(ipstr));

	/* A raw ICMP socket needs CAP_NET_RAW. Say so plainly, the way the
	   reference does, instead of leaving the user with a bare errno. */
	socketfd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
	if (socketfd == -1)
	{
		if (errno == EPERM || errno == EACCES)
			fprintf(stderr, "%s: Lacking privilege for icmp socket.\n",
				argv[0]);
		else
			perror("socket");
		freeaddrinfo(data.result);
		return (1);
	}
	printf("PING %s (%s): 56 data bytes", data.addr, ipstr);
	if (ctx.verbose)
		printf(", id 0x%04x = %u", ntohs(ctx.ident), ntohs(ctx.ident));
	printf("\n");
	/* like the reference, a failing IP_TTL is reported but is not fatal */
	if (data.ttl && setsockopt(socketfd, IPPROTO_IP, IP_TTL, &data.ttl,
			sizeof(data.ttl)) < 0)
		fprintf(stderr, "%s: setsockopt(IP_TTL): %s\n", argv[0],
			strerror(errno));

	finishing = false;
	seq = -1;
	interval = ONE_SEC;
	last = now_usec() - interval;		/* so the first packet goes out now */
	while (!stop)
	{
		time_until_send(last, interval, &timeout);
		FD_ZERO(&readfds);
		FD_SET(socketfd, &readfds);
		status = select(socketfd + 1, &readfds, NULL, NULL, &timeout);
		if (status < 0)
		{
			if (errno != EINTR)
				perror("select");
			continue;
		}
		if (status == 0)				/* the deadline arrived: send */
		{
			if (data.c_flag && ctx.nsent >= data.c)
			{
				if (finishing)			/* the linger wait is over */
					break;
				finishing = true;		/* wait once more for stragglers */
				interval = TEN_SEC;
				last = now_usec();
				continue;
			}
			seq_clear(ctx.cktab, ++seq);
			build_icmp_echo(&pkt, seq, ctx.ident);
			if (sendto(socketfd, &pkt, sizeof(pkt), 0,
					(struct sockaddr *)ctx.dest, sizeof(*ctx.dest)) == -1)
			{
				perror("sendto");
				freeaddrinfo(data.result);
				close(socketfd);
				return (1);
			}
			ctx.nsent++;
			last = now_usec();
			continue;
		}
		fromlen = sizeof(from);
		nread = recvfrom(socketfd, buf, sizeof(buf), 0,
				(struct sockaddr *)&from, &fromlen);
		if (nread == -1)
			continue;
		inet_ntop(AF_INET, &(from.sin_addr), fromstr, sizeof(fromstr));
		handle_packet(&ctx, buf, nread, fromstr);
		if (data.c_flag && ctx.nresp >= data.c)
			break;
	}
	print_statistics(&ctx, data.addr);
	freeaddrinfo(data.result);
	close(socketfd);
	return (ctx.nrecv == 0);
}
