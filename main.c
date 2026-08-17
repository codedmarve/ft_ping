#include "ft_ping.h"

int main(int argc, char** argv)
{

	struct addrinfo hints;
	struct addrinfo *result;
	struct sockaddr_in *dest;
	struct sockaddr_in from;
	struct icmp_packet pkt;
	struct icmphdr *icmp_hdr;
	struct ip *ip_hdr;
	struct timeval *tv;
	char ipstr[INET_ADDRSTRLEN];
	double rtt;
	size_t seq;
	socklen_t fromlen;
	int status;
	int ip_header_len;
	// size_t len;
	ssize_t nread;
	char buf[BUF_SIZE];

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
	
	seq = 0;
	while (1)
	{

		build_icmp_echo(&pkt, ++seq);
		sendto(socketfd, &pkt, sizeof(pkt), 0, (struct sockaddr *)dest, sizeof(*dest));
	
		
		fromlen = sizeof(from);
		nread = recvfrom(socketfd, buf, sizeof(buf), 0, (struct sockaddr *)&from, &fromlen);
		ip_hdr = (struct ip *)buf;
		ip_header_len = ip_hdr->ip_hl * 4;
		icmp_hdr = (struct icmphdr *)(buf + ip_header_len);
		tv = (struct timeval *)(buf + ip_header_len + sizeof(struct icmphdr));
		calc_rtt(*tv, &rtt);
		
		if (icmp_hdr->type == ICMP_ECHOREPLY && icmp_hdr->un.echo.id == pkt.hdr.un.echo.id \
				&& icmp_hdr->un.echo.sequence == pkt.hdr.un.echo.sequence
				&& checksum(icmp_hdr, nread - ip_header_len) == 0) {
	
					printf("%lu bytes from %s: icmp_seq=%d time= %.2f ms\n", nread - ip_header_len, ipstr, ntohs(icmp_hdr->un.echo.sequence), rtt);
		}
		
		sleep(1);
	}

	// printf("rechecksum = %d\n", checksum(icmp_hdr, sizeof(*icmp_hdr)));
	(void)ip_hdr;
	
	// printf("PING %s (%s): 56 data bytes\n", argv[1], ipstr);

	freeaddrinfo(result);
	close(socketfd);
	return (0);
}
