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

#define BUF_SIZE 1024
#define ONE_SEC 1000000
#define TEN_SEC 10000000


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

// typedef struct ping_data {



// } ping_data;

long long			now_usec(void);
void				init_rtts(rtt_data *rtts);
unsigned short		checksum(void *b, int len);
int					all_digits(const char *str);
void				init_hints(struct addrinfo *hints);
void 				calc_rtt(struct timeval start, rtt_data *rtts);
void				build_icmp_echo(struct icmp_packet *pkt, int seq);
short int					parser(int argc, char **argv, input_data *data);

#endif