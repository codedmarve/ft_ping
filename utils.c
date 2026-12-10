#include "ft_ping.h"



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
	hints->ai_flags = AI_CANONNAME;	/* so we can print the canonical name */
	hints->ai_protocol = IPPROTO_ICMP;
}
void	init_rtts(rtt_data *rtts)
{
	rtts->count = 0;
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
	rtts->count++;

	rtts->total_rtt += rtts->rtt;
	rtts->total_rttsq +=  rtts->rtt * rtts->rtt;
	
	if (rtts->min == -1)
		rtts->min = rtts->rtt;
	else if (rtts->rtt < rtts->min)
		rtts->min = rtts->rtt;
		
	if (rtts->rtt > rtts->max)
		rtts->max = rtts->rtt;
}

/* ident is already in network byte order */
void	build_icmp_echo(struct icmp_packet *pkt, int seq, uint16_t ident)
{
	struct timeval tv;

	memset(pkt, 0, sizeof(*pkt));
	pkt->hdr.type = ICMP_ECHO;
	pkt->hdr.code = 0;
	pkt->hdr.un.echo.id = ident;
	pkt->hdr.un.echo.sequence = htons(seq);

	memset(pkt->msg, 0xA5, sizeof(pkt->msg));

	gettimeofday(&tv, NULL);
	memcpy(pkt->msg, &tv, sizeof(tv));
	
	pkt->hdr.checksum = 0;
	pkt->hdr.checksum = checksum(pkt, sizeof(*pkt));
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

/*
** Returns the text describing an ICMP error. Never returns NULL.
** Known (type, code) pairs return the table string. Anything else is
** formatted into buf, the way inetutils reports it:
**   "Dest Unreachable, Unknown Code: 9"
**   "Bad ICMP type: 5"
**
** The table lives inside the function, not at file scope, so the signal flag
** in main.c stays the program's only global. Row 0 = ICMP_DEST_UNREACH,
** row 1 = ICMP_TIME_EXCEEDED. Static storage guarantees every slot not listed
** here is NULL, so codes 9 and 10 (deliberately absent, as in inetutils) and
** any code with no entry fall through to the "Unknown Code" text below.
*/
const char	*icmp_diag(int type, int code, char *buf, size_t size)
{
	static const char *const	diag[2][DIAG_CODES] = {

	[0] = {

		[ICMP_NET_UNREACH] 		= 	"Destination Net Unreachable",
		[ICMP_HOST_UNREACH] 	= 	"Destination Host Unreachable",
		[ICMP_PROT_UNREACH] 	= 	"Destination Protocol Unreachable",
		[ICMP_PORT_UNREACH] 	= 	"Destination Port Unreachable",
		[ICMP_FRAG_NEEDED] 		= 	"Fragmentation needed and DF set",
		[ICMP_SR_FAILED] 		= 	"Source Route Failed",
		[ICMP_NET_UNKNOWN] 		= 	"Network Unknown",
		[ICMP_HOST_UNKNOWN] 	= 	"Host Unknown",
		[ICMP_HOST_ISOLATED] 	= 	"Host Isolated",
		[ICMP_NET_UNR_TOS] 		= 	"Destination Network Unreachable At This TOS",
		[ICMP_HOST_UNR_TOS] 	= 	"Destination Host Unreachable At This TOS",
		[ICMP_PKT_FILTERED] 	= 	"Packet Filtered",
		[ICMP_PREC_VIOLATION] 	= 	"Precedence Violation",
		[ICMP_PREC_CUTOFF] 		= 	"Precedence Cutoff"
	},
	[1] = {

		[ICMP_EXC_TTL] = "Time to live exceeded",
		[ICMP_EXC_FRAGTIME] = "Frag reassembly time exceeded"
	}

	};
	int			row;
	const char	*prefix;

	if (type == ICMP_DEST_UNREACH)
	{
		row = 0;
		prefix = "Dest Unreachable";
	}
	else if (type == ICMP_TIME_EXCEEDED)
	{
		row = 1;
		prefix = "Time exceeded";
	}
	else
	{
		snprintf(buf, size, "Bad ICMP type: %d", type);
		return (buf);
	}
	if (code >= 0 && code < DIAG_CODES && diag[row][code] != NULL)
		return (diag[row][code]);
	snprintf(buf, size, "%s, Unknown Code: %d", prefix, code);
	return (buf);
}
/*
** Sequence bitmap used to spot duplicate replies, like inetutils' ping_cktab.
** 128 bytes = 1024 sequence numbers, indexed modulo that, so a very long run
** eventually reuses a bit. The bit is cleared when a sequence is sent and set
** when its reply arrives; a reply whose bit is already set is a duplicate.
*/
void	seq_clear(unsigned char *tab, size_t seq)
{
	size_t	n;

	n = seq % CKTAB_BITS;
	tab[n >> 3] &= ~(1 << (n & 7));
}

void	seq_set(unsigned char *tab, size_t seq)
{
	size_t	n;

	n = seq % CKTAB_BITS;
	tab[n >> 3] |= (1 << (n & 7));
}

bool	seq_is_set(const unsigned char *tab, size_t seq)
{
	size_t	n;

	n = seq % CKTAB_BITS;
	return ((tab[n >> 3] & (1 << (n & 7))) != 0);
}
