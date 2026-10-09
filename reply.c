#include "ft_ping.h"

/*
** Handling of packets that arrive on the raw socket, and the closing
** statistics. Kept out of main() so the send loop there stays readable.
*/

/*
** An echo reply that carries our identifier. A reply whose sequence number
** has already been answered is a duplicate: it is reported, but it does not
** count as received, otherwise two replies to one request would produce a
** negative packet loss.
*/
static void	handle_echo_reply(ping_ctx *ctx, struct ip *ip_hdr,
				struct icmphdr *icmp, int len, const char *fromstr)
{
	struct timeval	sent;
	int				rseq;
	int				dupflag;
	int				timed;

	if (checksum(icmp, len) != 0)
		fprintf(stderr, "checksum mismatch from %s\n", fromstr);
	ctx->nresp++;
	rseq = ntohs(icmp->un.echo.sequence);
	dupflag = seq_is_set(ctx->cktab, rseq);
	if (dupflag)
		ctx->ndup++;
	else
	{
		seq_set(ctx->cktab, rseq);
		ctx->nrecv++;
	}
	/* Time the reply only if it still carries our full timestamp. memcpy,
	   because that offset is not aligned for a struct timeval. */
	timed = (len >= ICMP_MINLEN + (int)sizeof(sent));
	if (timed)
	{
		memcpy(&sent, (char *)icmp + ICMP_MINLEN, sizeof(sent));
		calc_rtt(sent, &ctx->rtts);
	}
	printf("%d bytes from %s: icmp_seq=%d", len, fromstr, rseq);
	printf(" ttl=%d", ip_hdr->ip_ttl);
	if (timed)
		printf(" time=%.3f ms", ctx->rtts.rtt);
	if (dupflag)
		printf(" (DUP!)");
	printf("\n");
}

/*
** Time Exceeded or Destination Unreachable. No reverse DNS here: the subject
** asks for FQDN support "without doing the DNS resolution in the packet
** return", and getnameinfo() would block the send loop on a resolver.
*/
static void	handle_icmp_error(ping_ctx *ctx, struct icmphdr *icmp, int len,
				const char *fromstr)
{
	char		buf[DIAG_BUF];
	const char	*diag_msg;

	if (!is_our_error((char *)icmp, len, ctx->dest->sin_addr, ctx->ident))
		return ;
	diag_msg = icmp_diag(icmp->type, icmp->code, buf, sizeof(buf));
	printf("%d bytes from %s: %s\n", len, fromstr, diag_msg);
	if (ctx->verbose)
		print_quoted_packet((char *)icmp);
	ctx->nresp++;
}

/*
** Dispatches one received packet. Anything too short, or not addressed to
** this process, is ignored.
*/
void	handle_packet(ping_ctx *ctx, char *buf, ssize_t nread,
			const char *fromstr)
{
	struct icmphdr	*icmp;
	int				hlen;
	int				len;

	icmp = icmp_header(buf, nread, &hlen, fromstr);
	if (icmp == NULL)
		return ;
	len = nread - hlen;				/* length of the ICMP message */
	if (icmp->type == ICMP_ECHOREPLY && icmp->un.echo.id == ctx->ident)
		handle_echo_reply(ctx, (struct ip *)buf, icmp, len, fromstr);
	else if (icmp->type == ICMP_TIME_EXCEEDED || icmp->type == ICMP_DEST_UNREACH)
		handle_icmp_error(ctx, icmp, len, fromstr);
}

/*
** The closing summary, assembled the same way inetutils' ping_finish() does:
** the duplicate count appears only when there were duplicates, and the loss
** clause is left out entirely when nothing was sent.
*/
void	print_statistics(const ping_ctx *ctx, const char *host)
{
	double	mean;
	double	variance;

	printf("--- %s ping statistics ---\n", host);
	printf("%d packets transmitted, ", ctx->nsent);
	printf("%d packets received, ", ctx->nrecv);
	if (ctx->ndup)
		printf("+%d duplicates, ", ctx->ndup);
	if (ctx->nsent)
	{
		if (ctx->nrecv > ctx->nsent)
			printf("-- somebody is printing forged packets!");
		else
			printf("%d%% packet loss",
				((ctx->nsent - ctx->nrecv) * 100) / ctx->nsent);
	}
	printf("\n");
	/* averaged over timed replies only: a reply too short to carry our
	   timestamp counts as received but has no round-trip time */
	if (ctx->rtts.count == 0)
		return ;
	mean = ctx->rtts.total_rtt / ctx->rtts.count;
	variance = ctx->rtts.total_rttsq / ctx->rtts.count - (mean * mean);
	if (variance < 0.0)
		variance = 0.0;
	printf("round-trip min/avg/max/stddev = %.3f/%.3f/%.3f/%.3f ms\n",
		ctx->rtts.min, mean, ctx->rtts.max, sqrt(variance));
}
