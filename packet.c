#include "ft_ping.h"

/*
** Everything recvfrom() hands us is untrusted: a raw ICMP socket receives a
** copy of every ICMP packet reaching this host. Each function below checks
** that the bytes exist before reading them.
*/

/*
** Locates the ICMP header inside a received IPv4 packet.
** Returns NULL, with the same stderr message as inetutils, when the packet is
** too short to hold an IP header plus the 8-byte ICMP header.
** On success *hlen holds the IP header length.
*/
struct icmphdr	*icmp_header(char *buf, ssize_t len, int *hlen, const char *from)
{
	struct ip	*ip;

	*hlen = 0;
	if (len >= (ssize_t)sizeof(struct ip))
	{
		ip = (struct ip *)buf;
		*hlen = ip->ip_hl * 4;
	}
	if (*hlen < (int)sizeof(struct ip) || len < *hlen + ICMP_MINLEN)
	{
		fprintf(stderr, "packet too short (%zd bytes) from %s\n", len, from);
		return (NULL);
	}
	return ((struct icmphdr *)(buf + *hlen));
}

/*
** Decides whether an ICMP error (Time Exceeded, Dest Unreachable) is about a
** packet this process sent. An ICMP error quotes the IP header of the packet
** that caused it, plus at least its first 8 bytes:
**
**   icmp -> [ error hdr: 8 ][ quoted IP hdr: orig_hlen ][ quoted ICMP: 8 ]
**
** len is the length of the whole ICMP message. The quote must be complete,
** and the quoted packet must be ICMP, sent to our target, an echo request,
** and carry our identifier.
*/
bool	is_our_error(char *icmp, ssize_t len, struct in_addr dst, uint16_t ident)
{
	struct ip		*orig_ip;
	struct icmphdr	*orig_icmp;
	int				orig_hlen;

	if (len < ICMP_MINLEN + (ssize_t)sizeof(struct ip))
		return (false);
	orig_ip = (struct ip *)(icmp + ICMP_MINLEN);
	orig_hlen = orig_ip->ip_hl * 4;
	if (orig_hlen < (int)sizeof(struct ip)
		|| len < ICMP_MINLEN + orig_hlen + ICMP_MINLEN)
		return (false);
	orig_icmp = (struct icmphdr *)((char *)orig_ip + orig_hlen);
	return (orig_ip->ip_p == IPPROTO_ICMP
		&& orig_ip->ip_dst.s_addr == dst.s_addr
		&& orig_icmp->type == ICMP_ECHO
		&& orig_icmp->un.echo.id == ident);
}

/*
** Dumps an IP header the way inetutils does under -v: the raw bytes in pairs,
** then the fields. Two quirks of the reference are reproduced on purpose:
** ip_len is byte-swapped only when it looks too large to be host order, and
** the spacing around the addresses leaves a trailing space on the line.
*/
static void	print_ip_header(const struct ip *ip)
{
	const unsigned char	*p;
	size_t				hlen;
	size_t				j;

	p = (const unsigned char *)ip;
	hlen = ip->ip_hl << 2;
	printf("IP Hdr Dump:\n ");
	j = 0;
	while (j < sizeof(*ip))
	{
		printf("%02x%s", p[j], (j % 2) ? " " : "");
		j++;
	}
	printf("\n");
	printf("Vr HL TOS  Len   ID Flg  off TTL Pro  cks      Src\tDst\tData\n");
	printf(" %1x  %1x  %02x", ip->ip_v, ip->ip_hl, ip->ip_tos);
	printf(" %04x %04x",
		(ip->ip_len > 0x2000) ? ntohs(ip->ip_len) : ip->ip_len,
		ntohs(ip->ip_id));
	printf("   %1x %04x", (ntohs(ip->ip_off) & 0xe000) >> 13,
		ntohs(ip->ip_off) & 0x1fff);
	printf("  %02x  %02x %04x", ip->ip_ttl, ip->ip_p, ntohs(ip->ip_sum));
	printf(" %s ", inet_ntoa(ip->ip_src));
	printf(" %s ", inet_ntoa(ip->ip_dst));
	j = sizeof(*ip);
	while (j < hlen)					/* IP options, if any */
		printf("%02x", p[j++]);
	printf("\n");
}

/*
** -v output after an ICMP error line: dumps the packet the error quotes.
** is_our_error() has already established that the quote is complete and that
** it is an ICMP echo request, so only that case is handled here (inetutils
** also prints TCP and UDP ports, which its own filtering makes unreachable).
*/
void	print_quoted_packet(const char *icmp)
{
	const struct ip		*ip;
	const unsigned char	*cp;
	int					hlen;
	int					type;

	ip = (const struct ip *)(icmp + ICMP_MINLEN);
	print_ip_header(ip);
	hlen = ip->ip_hl << 2;
	cp = (const unsigned char *)ip + hlen;
	type = cp[0];
	printf("ICMP: type %u, code %u, size %u", type, cp[1],
		(unsigned)(ntohs(ip->ip_len) - hlen));
	if (type == ICMP_ECHOREPLY || type == ICMP_ECHO)
		printf(", id 0x%04x, seq 0x%04x", cp[4] * 256 + cp[5],
			cp[6] * 256 + cp[7]);
	printf("\n");
}
