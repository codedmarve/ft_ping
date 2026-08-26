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

	struct			addrinfo hints;
	struct			addrinfo *result;
	struct			sockaddr_in *dest;
	struct			sockaddr_in from;
	struct			icmp_packet pkt;
	struct			icmphdr *icmp_hdr;
	struct			ip *ip_hdr;
	struct			timeval timeout;
	struct			timeval *tv;
	struct			sigaction sa;

	rtt_data		rtts;
	long long		timeleft;
	socklen_t		fromlen;
	ssize_t			nread;
	fd_set			readfds;
	size_t			seq;

	char			buf[BUF_SIZE];
	char			ipstr[INET_ADDRSTRLEN];
	char			fromstr[INET_ADDRSTRLEN];

	int				status;
	int				nsent;
	int				nrecv;
	int				loss;
	int				ret;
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
	
	init_hints(&hints);
	
	status = getaddrinfo(argv[1], NULL, &hints, &result);
	if (status != 0) {
		fprintf(stderr, "%s: unknown host\n", argv[0]);
		return 1;
	}
	
	
	dest = (struct sockaddr_in *)result->ai_addr;
	inet_ntop(AF_INET, &(dest->sin_addr), ipstr, sizeof(ipstr));
	
	
	int socketfd = socket(AF_INET, SOCK_RAW, IPPROTO_ICMP);
	if (socketfd == -1) {
		perror("socket");
		freeaddrinfo(result);
		return 1;
	}
	printf("PING %s (%s): 56 data bytes\n", argv[1], ipstr);

	// int ttl = 1;
	// setsockopt(socketfd, IPPROTO_IP, IP_TTL, &ttl, sizeof(ttl));
	
	nrecv = 0;
	nsent = 0;
	loss = 0;
	seq = -1;
	init_rtts(&rtts);
	
	int i = 0;
	
	while (!stop)
	{
		
		if (i == 5) {
			int ttl = 1;
			setsockopt(socketfd, IPPROTO_IP, IP_TTL, &ttl, sizeof(ttl));
		}

		build_icmp_echo(&pkt, ++seq);
		status = sendto(socketfd, &pkt, sizeof(pkt), 0, (struct sockaddr *)dest, sizeof(*dest));
		if (status == -1)
		{
			perror("sendto");
			continue;
		}
		nsent++;
		
		FD_ZERO(&readfds);
		FD_SET(socketfd, &readfds);
		timeout.tv_sec = 1;      // reset every iteration
    	timeout.tv_usec = 0;
		
		ret = select(socketfd + 1, &readfds, NULL, NULL, &timeout);
		
		if (ret == 0) {
			// printf("Request timeout for icmp_seq %zu\n", seq);
        	continue;
		}
		else if (ret == -1) {
			// perror("select");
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
		
		ip_hdr = (struct ip *)buf;
		ip_header_len = ip_hdr->ip_hl * 4;
		icmp_hdr = (struct icmphdr *)(buf + ip_header_len);
		
		if (icmp_hdr->type == ICMP_ECHOREPLY && icmp_hdr->un.echo.id == pkt.hdr.un.echo.id \
			&& icmp_hdr->un.echo.sequence == pkt.hdr.un.echo.sequence
			&& checksum(icmp_hdr, nread - ip_header_len) == 0)
			{
				
				tv = (struct timeval *)(buf + ip_header_len + sizeof(struct icmphdr));
				calc_rtt(*tv, &rtts);
				reply_len = nread - ip_header_len;
				nrecv++;
				printf("%d bytes from %s: icmp_seq=%d ttl=%d time=%.3f ms\n", reply_len, ipstr, ntohs(icmp_hdr->un.echo.sequence), ip_hdr->ip_ttl, rtts.rtt);
			}
			else if (icmp_hdr->type == ICMP_TIME_EXCEEDED || icmp_hdr->type == ICMP_DEST_UNREACH)
			{
				ip_hdr = (struct ip *)(buf + ip_header_len + sizeof(struct icmphdr));
				embd_len = ip_hdr->ip_hl * 4;
				icmp_hdr = (struct icmphdr *)(buf + ip_header_len + sizeof(struct icmphdr) + embd_len);		
				
				if (icmp_hdr->un.echo.id == pkt.hdr.un.echo.id \
					&& icmp_hdr->un.echo.sequence == pkt.hdr.un.echo.sequence)
				{
						
					icmp_hdr = (struct icmphdr *)(buf + ip_header_len);
					inet_ntop(AF_INET, &(from.sin_addr), fromstr, sizeof(fromstr));
					
					if (icmp_hdr->type == ICMP_TIME_EXCEEDED)
						printf("From %s icmp_seq=%d Time to live exceeded\n", fromstr, ntohs(pkt.hdr.un.echo.sequence));
					else if (icmp_hdr->type == ICMP_DEST_UNREACH)
						printf("From %s icmp_seq=%d Destination Host Unreachable\n", fromstr, ntohs(pkt.hdr.un.echo.sequence));
				}
			}
		timeleft = timeout.tv_sec * 1000000LL + timeout.tv_usec;
		usleep(timeleft);
		i++;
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
	

	(void)ip_hdr;

	freeaddrinfo(result);
	close(socketfd);
	return (0);
}
