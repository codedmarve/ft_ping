#include "ft_ping.h"

/*
** Command line parsing. Diagnostics follow inetutils-2.0: every message goes
** to stderr, usage errors exit with 64 (EX_USAGE) and bad option values with
** 1. Unlike the reference, which prefixes usage errors with the short program
** name and other errors with argv[0], we use argv[0] throughout.
*/

static void	try_line(const char *prog)
{
	fprintf(stderr, "Try '%s --help' or '%s --usage' for more information.\n",
		prog, prog);
}

/*
** Help and usage text. The layout and column alignment are argp's, so these
** lines line up exactly like inetutils', but only the options ft_ping really
** supports are listed.
*/
static void	print_help(const char *prog)
{
	printf("Usage: %s [OPTION...] HOST\n", prog);
	printf("Send ICMP ECHO_REQUEST packets to network hosts.\n");
	printf("\n");
	printf("  -c, --count=NUMBER         stop after sending NUMBER packets\n");
	printf("      --ttl=N                specify N as time-to-live\n");
	printf("  -v, --verbose              verbose output\n");
	printf("\n");
	printf("  -?, --help                 give this help list\n");
	printf("      --usage                give a short usage message\n");
	printf("\n");
	printf("Mandatory or optional arguments to long options are also mandatory or optional\n");
	printf("for any corresponding short options.\n");
}

static void	print_usage(const char *prog)
{
	printf("Usage: %s [-v?] [-c NUMBER] [--count=NUMBER] [--ttl=N] [--verbose]\n",
		prog);
	printf("            [--help] [--usage] HOST\n");
}

/*
** Converts an option value the way inetutils' ping_cvt_number() does:
** strtoul, then the same three diagnostics in the same order.
** maxval 0 means "no maximum". Returns 0 on success, 1 on a bad value.
*/
static int	cvt_number(const char *prog, const char *arg, unsigned long maxval,
				int allow_zero, unsigned long *out)
{
	char			*end;
	unsigned long	n;

	n = strtoul(arg, &end, 0);
	if (*end != '\0')
	{
		fprintf(stderr, "%s: invalid value (`%s' near `%s')\n", prog, arg, end);
		return (1);
	}
	if (n == 0 && !allow_zero)
	{
		fprintf(stderr, "%s: option value too small: %s\n", prog, arg);
		return (1);
	}
	if (maxval && n > maxval)
	{
		fprintf(stderr, "%s: option value too big: %s\n", prog, arg);
		return (1);
	}
	*out = n;
	return (0);
}

/*
** Value of a short option: either glued on ("-c3") or the next argument
** ("-c 3"). Returns -1, after printing the diagnostic, when it is missing.
*/
static int	short_value(int argc, char **argv, int *i, const char **val)
{
	if (argv[*i][2] != '\0')
		*val = &argv[*i][2];
	else if (*i + 1 < argc)
		*val = argv[++(*i)];
	else
	{
		fprintf(stderr, "%s: option requires an argument -- '%c'\n",
			argv[0], argv[*i][1]);
		try_line(argv[0]);
		return (-1);
	}
	return (0);
}

/*
** Value of a long option: "--name=value" or "--name value".
** Returns 1 when argv[*i] only shares a prefix with name ("--counts"), so the
** caller keeps looking, and -1 when the value is missing.
*/
static int	long_value(int argc, char **argv, int *i, const char *name,
				const char **val)
{
	size_t	len;

	len = strlen(name);
	if (strncmp(argv[*i], name, len) != 0)
		return (1);
	if (argv[*i][len] == '=')
		*val = &argv[*i][len + 1];
	else if (argv[*i][len] != '\0')
		return (1);
	else if (*i + 1 < argc)
		*val = argv[++(*i)];
	else
	{
		fprintf(stderr, "%s: option '%s' requires an argument\n",
			argv[0], name);
		try_line(argv[0]);
		return (-1);
	}
	return (0);
}

static int	set_count(const char *prog, const char *val, input_data *data)
{
	unsigned long	n;

	if (cvt_number(prog, val, INT_MAX, 1, &n) != 0)
		return (1);
	data->c = (int)n;
	data->c_flag = (n != 0);	/* 0 means "no limit", as in the reference */
	return (0);
}

static int	set_ttl(const char *prog, const char *val, input_data *data)
{
	unsigned long	n;

	if (cvt_number(prog, val, 255, 0, &n) != 0)
		return (1);
	data->ttl = (int)n;
	return (0);
}

static int	set_host(char **argv, int i, input_data *data)
{
	int	status;

	if (data->result != NULL)	/* only the first operand is pinged */
		return (0);
	init_hints(&data->hints);
	status = getaddrinfo(argv[i], NULL, &data->hints, &data->result);
	if (status != 0)
	{
		fprintf(stderr, "%s: unknown host\n", argv[0]);
		data->result = NULL;
		return (1);
	}
	/* the reference prints the canonical name in the banner and the
	   statistics header; fall back to the operand when there is none */
	data->addr = data->result->ai_canonname;
	if (data->addr == NULL)
		data->addr = argv[i];
	return (0);
}

int	parser(int argc, char **argv, input_data *data)
{
	const char	*val;
	int			i;
	int			rc;

	data->c = 0;
	data->ttl = 0;
	data->c_flag = false;
	data->verbose = false;
	data->addr = NULL;
	data->result = NULL;
	i = 0;
	while (++i < argc)
	{
		val = NULL;
		/* "-" alone is a host operand, not an option */
		if (argv[i][0] != '-' || argv[i][1] == '\0')
		{
			if (set_host(argv, i, data) != 0)
				return (1);
			continue;
		}
		/* The subject and the reference both spell this "-?", but that is a
		   glob character in most shells, so "-h" is accepted as an alias.
		   The help text itself stays identical to the reference's. */
		if (strcmp(argv[i], "-?") == 0 || strcmp(argv[i], "-h") == 0
			|| strcmp(argv[i], "--help") == 0)
		{
			print_help(argv[0]);
			return (PARSE_DONE);
		}
		if (strcmp(argv[i], "--usage") == 0)
		{
			print_usage(argv[0]);
			return (PARSE_DONE);
		}
		if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0)
		{
			data->verbose = true;
			continue;
		}
		if (argv[i][1] == 'c')
		{
			if (short_value(argc, argv, &i, &val) != 0)
				return (EX_USAGE);
			if (set_count(argv[0], val, data) != 0)
				return (1);
			continue;
		}
		rc = long_value(argc, argv, &i, "--count", &val);
		if (rc == -1)
			return (EX_USAGE);
		if (rc == 0)
		{
			if (set_count(argv[0], val, data) != 0)
				return (1);
			continue;
		}
		rc = long_value(argc, argv, &i, "--ttl", &val);
		if (rc == -1)
			return (EX_USAGE);
		if (rc == 0)
		{
			if (set_ttl(argv[0], val, data) != 0)
				return (1);
			continue;
		}
		if (argv[i][1] == '-')
			fprintf(stderr, "%s: unrecognized option '%s'\n", argv[0], argv[i]);
		else
			fprintf(stderr, "%s: invalid option -- '%c'\n", argv[0], argv[i][1]);
		try_line(argv[0]);
		return (EX_USAGE);
	}
	if (data->result == NULL)
	{
		fprintf(stderr, "%s: missing host operand\n", argv[0]);
		try_line(argv[0]);
		return (EX_USAGE);
	}
	return (0);
}
