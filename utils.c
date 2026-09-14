#include "ft_ping.h"

int	my_isdigit(int d)
{
	if ((d >= '0' && d <= '9') || d == '-')
		return (1);
	return (0);
}

int all_digits(const char *str) {
    // Empty string is considered not all digits
    if (*str == '\0') {
        return 1;
    }

    while (*str != '\0') {
        if (!my_isdigit((unsigned char)*str)) {
            return 2;  // Found a non-digit
        }
        str++;
    }

    return 0;
}

long long	now_usec(void)
{

	long long	now;
	struct timespec tp;

	clock_gettime(CLOCK_MONOTONIC, &tp);
	now = (tp.tv_sec * 1000000LL) + (tp.tv_nsec / 1000);

	return (now);
}

void	init_hints(struct addrinfo *hints)
{
	memset(hints, 0, sizeof(*hints));
	hints->ai_family = AF_INET;    /* Allow IPv4 */
	hints->ai_socktype = SOCK_RAW;
	hints->ai_flags = 0;
	hints->ai_protocol = IPPROTO_ICMP;
}
void	init_rtts(rtt_data *rtts)
{
	rtts->min = -1;
	rtts->max = 0;
	rtts->mean = 0;
	rtts->total_rtt = 0;
	rtts->total_rttsq = 0;
}

void calc_rtt(struct timeval start, rtt_data *rtts)
{
	struct timeval end;
	long long us;

	gettimeofday(&end, NULL);
	us = (end.tv_sec - start.tv_sec) * 1000000LL + (end.tv_usec - start.tv_usec);
	rtts->rtt = us / 1000.0;

	rtts->total_rtt += rtts->rtt;
	rtts->total_rttsq +=  rtts->rtt * rtts->rtt;
	
	if (rtts->min == -1)
		rtts->min = rtts->rtt;
	else if (rtts->rtt < rtts->min)
		rtts->min = rtts->rtt;
		
	if (rtts->rtt > rtts->max)
		rtts->max = rtts->rtt;
}

void	build_icmp_echo(struct icmp_packet *pkt, int seq)
{
	struct timeval tv;

	memset(pkt, 0, sizeof(*pkt));
	pkt->hdr.type = ICMP_ECHO;
	pkt->hdr.code = 0;
	pkt->hdr.un.echo.id = htons(getpid() & 0XFFFF);
	pkt->hdr.un.echo.sequence = htons(seq);

	memset(pkt->msg, 0xA5, sizeof(pkt->msg));

	gettimeofday(&tv, NULL);
	memcpy(pkt->msg, &tv, sizeof(tv));
	
	pkt->hdr.checksum = 0;
	pkt->hdr.checksum = checksum(pkt, sizeof(*pkt));
	// printf("checksum = %d, rechecksum == %d\n", pkt->hdr.checksum, checksum(pkt, sizeof(*pkt)));
}

unsigned short checksum(void *b, int len)
{
    unsigned short *buf = b;
    unsigned int sum = 0;
    unsigned short result;

    for (sum = 0; len > 1; len -= 2)
        sum += *buf++;

    if (len == 1)
        sum += *(unsigned char *)buf;

    sum = (sum >> 16) + (sum & 0xFFFF);  // fold carry bits
    sum += (sum >> 16);                   // add any carry from folding
    result = ~sum;                        // one's complement
    return result;
}