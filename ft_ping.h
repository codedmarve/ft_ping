#ifndef FT_PING
# define FT_PING

#define _POSIX_C_SOURCE 200112L
#define _DEFAULT_SOURCE

#include <sys/types.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/ip_icmp.h>
#include <netinet/ip.h>
#include <sys/time.h>
#include <math.h>
#include <netdb.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <signal.h>
#include <errno.h>
#include <ctype.h>
#include <stdbool.h>
#include <time.h>
#include <limits.h>

#define BUF_SIZE 1024
#define ONE_SEC 1000000
#define TEN_SEC 10000000
#define DIAG_CODES 16		/* width of each row of the ICMP error table */
#define DIAG_BUF 64			/* fits "Dest Unreachable, Unknown Code: 255" */
#define EX_USAGE 64			/* exit status for a command line error */
#define PARSE_DONE (-1)		/* parser handled everything: exit successfully */
#define CKTAB_SIZE 128		/* bytes of sequence bitmap, as in inetutils */
#define CKTAB_BITS (CKTAB_SIZE * 8)


/* visual for the icmphdr struct defined in <netinet/ip_icmp.h

struct icmphdr {
    uint8_t  type;
    uint8_t  code;
    uint16_t checksum;
    union {
        struct {
            uint16_t id;
            uint16_t sequence;
        } echo;
        uint32_t gateway;
        struct {
            uint16_t unused;
            uint16_t mtu;
        } frag;
    } un;
};

visual for the icmphdr struct defined in <netinet/ip.h>

struct ip {
#if __BYTE_ORDER == __LITTLE_ENDIAN
    unsigned int ip_hl:4;        // header length (in 32-bit words)
    unsigned int ip_v:4;         // version
#elif __BYTE_ORDER == __BIG_ENDIAN
    unsigned int ip_v:4;         // version
    unsigned int ip_hl:4;        // header length (in 32-bit words)
#endif
    uint8_t  ip_tos;             // type of service
    unsigned short ip_len;       // total length (header + data)
    unsigned short ip_id;        // identification (for fragmentation)
    unsigned short ip_off;       // fragment offset field
    uint8_t  ip_ttl;             // time to live
    uint8_t  ip_p;               // protocol (TCP=6, UDP=17, ICMP=1...)
    unsigned short ip_sum;       // header checksum
    struct in_addr ip_src, ip_dst; // source and dest address
}; */


typedef struct input_data {
	
	int		c;
	int		ttl;
	bool	c_flag;
	bool	verbose;
	
	char	*addr;

	int				status;
	struct			addrinfo hints;
	struct			addrinfo *result;
	

} input_data;


struct icmp_packet {
    struct icmphdr hdr;
    char msg[56];   // arbitrary payload, real ping uses 56 bytes of data
};

typedef struct rtt_data {

	int				count;		/* replies that carried a timestamp */
	float			rtt;
	float			min;
	float			max;
	double			mean;
	double			m_sqr;
	double			variance;
	double			stddev;
	double			total_rtt;
	double			total_rttsq;

} rtt_data;

/*
** Everything the receive path needs: where we are pinging, how to recognise
** our own packets, and the running totals.
*/
typedef struct ping_ctx {

	struct sockaddr_in	*dest;
	uint16_t			ident;
	bool				verbose;
	unsigned char		cktab[CKTAB_SIZE];	/* seen sequence numbers */
	rtt_data			rtts;
	int					nsent;	/* packets sent */
	int					nrecv;	/* echo replies accepted, duplicates excluded */
	int					nresp;	/* any accepted packet, errors included */
	int					ndup;	/* duplicate echo replies */

} ping_ctx;

long long			now_usec(void);
void				init_rtts(rtt_data *rtts);
unsigned short		checksum(void *b, int len);
void				init_hints(struct addrinfo *hints);
const char			*icmp_diag(int type, int code, char *buf, size_t size);
void 				calc_rtt(struct timeval start, rtt_data *rtts);
void				build_icmp_echo(struct icmp_packet *pkt, int seq, uint16_t ident);
struct icmphdr		*icmp_header(char *buf, ssize_t len, int *hlen, const char *from);
bool				is_our_error(char *icmp, ssize_t len, struct in_addr dst, uint16_t ident);
void				print_quoted_packet(const char *icmp);
void				seq_clear(unsigned char *tab, size_t seq);
void				seq_set(unsigned char *tab, size_t seq);
bool				seq_is_set(const unsigned char *tab, size_t seq);
int					parser(int argc, char **argv, input_data *data);
void				handle_packet(ping_ctx *ctx, char *buf, ssize_t nread,
						const char *fromstr);
void				print_statistics(const ping_ctx *ctx, const char *host);

#endif