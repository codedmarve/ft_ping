#include "ft_ping.h"

volatile sig_atomic_t stop = 0;

void handle_signal(int sig)
{
    if (sig == SIGINT) {
        stop = 1;
    }
}

int main(int argc, char** argv)
{

	struct			sockaddr_in *dest;
	struct			sockaddr_in from;
	struct			icmp_packet pkt;
	struct			icmphdr *icmp_hdr;
	struct			ip *ip_hdr;
	struct			timeval timeout;
	struct			timeval *tv;
	struct			sigaction sa;
	
	input_data		data;
	rtt_data		rtts;

	long long		last;
	long long		remaining;
	socklen_t		fromlen;
	ssize_t			nread;
	fd_set			readfds;
	size_t			seq;

	char			buf[BUF_SIZE];
	char			ipstr[INET_ADDRSTRLEN];
	char			fromstr[INET_ADDRSTRLEN];
	char			host[NI_MAXHOST];

	bool			finishing;

	int				interval;
	int				status;
	int				nsent;
	int				nrecv;
	int				nresp;
	int				loss;
	int				ret;
	// int				ttl;
	int				ip_header_len;
	int				embd_len;
	int				reply_len;
	
	
	setvbuf(stdout, NULL, _IOLBF, 0);
	
	sa.sa_handler = handle_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;

    sigaction(SIGINT, &sa, NULL);

	if (argc < 2) {
		fprintf(stderr, "ping: missing host operand\nTry 'ping --help' or 'ping --usage' for more information.\n");
		return 64;
	}
	
	if (parser(argc, argv, &data) != 0)
		return 1;


	dest = (struct sockaddr_in *)data.result->ai_addr;
	inet_ntop(AF_INET, &(dest->sin_addr), ipstr, sizeof(ipstr));

	int socketfd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
	if (socketfd == -1) {
		perror("socket");
		freeaddrinfo(data.result);
		return 1;
	}
	printf("PING %s (%s): 56 data bytes\n", data.addr, ipstr);

	if (data.ttl)
		setsockopt(socketfd, IPPROTO_IP, IP_TTL, &data.ttl, sizeof(data.ttl));
	
	finishing = false;
	nrecv = 0;
	nsent = 0;
	nresp = 0;
	loss = 0;
	seq = -1;
	init_rtts(&rtts);
	interval = ONE_SEC;

	last = now_usec() - interval;
	
	while (!stop)
	{

		remaining = (last + interval) - now_usec();
		if (remaining < 0)
			remaining = 0;
		timeout.tv_sec = remaining / 1000000;
		timeout.tv_usec = remaining % 1000000;
		
		FD_ZERO(&readfds);
		FD_SET(socketfd, &readfds);

		ret = select(socketfd + 1, &readfds, NULL, NULL, &timeout);
		// printf("sec remaining = %llu, ret_select = %d\n", remaining / 1000000, ret);

		if (ret < 0 ) {
			if (errno != EINTR)
				perror("select");
			continue;
		}
		if (ret == 0) {
			// printf("Request timeout for icmp_seq %zu\n", seq);	
			if (data.c_flag &&  nsent >= data.c) {

				if (finishing == true)
					break;

				finishing = true;
				interval = TEN_SEC;
				last = now_usec();
				continue;
			}
			
			build_icmp_echo(&pkt, ++seq);
			status = sendto(socketfd, &pkt, sizeof(pkt), 0, (struct sockaddr *)dest, sizeof(*dest));
			if (status == -1)
			{
				perror("sendto");
				return 1;
			}
			nsent++;
	
			last = now_usec();

			continue;
		}

		fromlen = sizeof(from);
		nread = recvfrom(socketfd, buf, sizeof(buf), 0, (struct sockaddr *)&from, &fromlen);
		if (nread == -1)
		{
			// perror("recvfrom");
			continue;
			// exit?
		}
		inet_ntop(AF_INET, &(from.sin_addr), fromstr, sizeof(fromstr));

		ip_hdr = (struct ip *)buf;
		ip_header_len = ip_hdr->ip_hl * 4;
		icmp_hdr = (struct icmphdr *)(buf + ip_header_len);
		
		if (icmp_hdr->type == ICMP_ECHOREPLY && icmp_hdr->un.echo.id == pkt.hdr.un.echo.id)
		{
			if (checksum(icmp_hdr, nread - ip_header_len) != 0)
				fprintf(stderr, "checksum mismatch from %s\n", fromstr);

			tv = (struct timeval *)(buf + ip_header_len + sizeof(struct icmphdr));
			calc_rtt(*tv, &rtts);
			reply_len = nread - ip_header_len;
			nrecv++;
			nresp++;
			printf("%d bytes from %s: icmp_seq=%d ttl=%d time=%.3f ms\n", reply_len, ipstr, ntohs(icmp_hdr->un.echo.sequence), ip_hdr->ip_ttl, rtts.rtt);
			
		}
		else if (icmp_hdr->type == ICMP_TIME_EXCEEDED || icmp_hdr->type == ICMP_DEST_UNREACH)
		{
			ip_hdr = (struct ip *)(buf + ip_header_len + sizeof(struct icmphdr));
			embd_len = ip_hdr->ip_hl * 4;
			icmp_hdr = (struct icmphdr *)(buf + ip_header_len + sizeof(struct icmphdr) + embd_len);	
			reply_len = nread - ip_header_len;
			
			if (icmp_hdr->un.echo.id == pkt.hdr.un.echo.id)
			{
				
				icmp_hdr = (struct icmphdr *)(buf + ip_header_len);
				ret = getnameinfo((struct sockaddr *)&from, fromlen, host, sizeof(host), NULL, 0,  NI_NAMEREQD);
				
				if (icmp_hdr->type == ICMP_TIME_EXCEEDED) {
					if (icmp_hdr->code == ICMP_EXC_TTL) {
						if (ret == 0)
						printf("%d bytes from %s (%s): Time to live exceeded\n", reply_len, host, fromstr);
						else
						printf("%d bytes from %s: Time to live exceeded\n", reply_len, fromstr);
					}
					else if (icmp_hdr->code == ICMP_EXC_FRAGTIME) {
						if (ret == 0)
						printf("%d bytes from %s (%s): Frag reassembly time exceeded\n", reply_len, host, fromstr);
						else 
						printf("%d bytes from %s: Frag reassembly time exceeded\n", reply_len, fromstr);
					}
				}
				else if (icmp_hdr->type == ICMP_DEST_UNREACH) {
					// printf("icmp_seq = %d\n", ntohs(icmp_hdr->un.echo.sequence));
					printf("%d bytes from %s (%s): Destination Host Unreachable\n", reply_len, host, fromstr);
					
				}
				nresp++;
			}
		}
		if (data.c_flag == true && nresp >= data.c)
			break;
	}

	if (nsent != 0)
		loss = ((nsent - nrecv) * 100) / nsent;
		
	printf("--- %s ping statistics ---\n", ipstr);
	printf("%d packets transmitted, %d packets received, %d%% packet loss\n", nsent, nrecv, loss);
		
	if (nrecv != 0) {

		rtts.mean = rtts.total_rtt /nrecv;
		rtts.m_sqr = rtts.total_rttsq / nrecv;
		rtts.variance = rtts.m_sqr - (rtts.mean * rtts.mean);
		if (rtts.variance < 0.0)
			rtts.variance = 0.0;
		rtts.stddev = sqrt(rtts.variance);
		printf("round-trip min/avg/max/stddev = %.3f/%.3f/%.3f/%.3f ms\n", rtts.min, rtts.mean, rtts.max, rtts.stddev);
	}

	freeaddrinfo(data.result);
	close(socketfd);
	
	if (nrecv == 0)
		return (1);

	return (0);
}
