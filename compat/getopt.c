/*
 * Copyright © 2026 the Wayland CMake port contributors
 *
 * Permission is hereby granted, free of charge, to any person obtaining
 * a copy of this software and associated documentation files (the
 * "Software"), to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to
 * permit persons to whom the Software is furnished to do so, subject to
 * the following conditions:
 *
 * The above copyright notice and this permission notice (including the
 * next paragraph) shall be included in all copies or substantial
 * portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
 * EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
 * MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND
 * NONINFRINGEMENT.  IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS
 * BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN
 * ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
 * CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/*
 * getopt and getopt_long in ISO C99, following the GNU interface:
 *
 *  - options and operands may be mixed; operands are permuted to the end
 *    of argv, unless optstring starts with '+' (stop at the first operand);
 *  - "--" ends option processing;
 *  - a leading ':' in optstring (after any '+') suppresses diagnostics and
 *    reports a missing argument as ':';
 *  - long options may be abbreviated to any unambiguous prefix and take
 *    their argument as "--name=value" or, when required, as the next
 *    argument;
 *  - setting optind to 0 restarts scanning.
 */

#include "getopt.h"

#include <stdio.h>
#include <string.h>

char *optarg;
int optind = 1;
int opterr = 1;
int optopt = '?';

/* Position of the next short option inside argv[optind], or NULL when the
 * next call starts on a fresh argument. */
static const char *next_short;
/* The operands skipped so far, which permutation moves behind the options. */
static int first_operand = 1;
static int last_operand = 1;

static int
is_option(const char *arg)
{
	return arg[0] == '-' && arg[1] != '\0';
}

static void
reverse(char **argv, int begin, int end)
{
	while (begin < --end) {
		char *swap = argv[begin];
		argv[begin++] = argv[end];
		argv[end] = swap;
	}
}

/* Moves the skipped operands [first_operand, last_operand) behind the
 * options processed since [last_operand, optind). */
static void
permute(char **argv)
{
	reverse(argv, first_operand, last_operand);
	reverse(argv, last_operand, optind);
	reverse(argv, first_operand, optind);
	first_operand += optind - last_operand;
	last_operand = optind;
}

static int
missing_argument(const char *optstring)
{
	return optstring[0] == ':' ? ':' : '?';
}

static int
parse_long(int argc, char **argv, const char *optstring,
	   const struct option *longopts, int *longindex)
{
	const char *name = argv[optind] + 2;
	const char *value = strchr(name, '=');
	size_t length = value ? (size_t)(value - name) : strlen(name);
	const struct option *match = NULL;
	int ambiguous = 0;
	int index;

	for (index = 0; longopts[index].name; index++) {
		const struct option *candidate = &longopts[index];

		if (strncmp(candidate->name, name, length) != 0)
			continue;
		if (strlen(candidate->name) == length) {
			match = candidate;
			ambiguous = 0;
			break;
		}
		if (match)
			ambiguous = 1;
		else
			match = candidate;
	}

	optind++;
	optopt = 0;
	if (!match || ambiguous) {
		if (opterr && optstring[0] != ':')
			fprintf(stderr, "%s: %s option '--%.*s'\n", argv[0],
				ambiguous ? "ambiguous" : "unrecognized",
				(int)length, name);
		return '?';
	}
	if (longindex)
		*longindex = (int)(match - longopts);

	optarg = NULL;
	if (value) {
		if (match->has_arg == no_argument) {
			if (opterr && optstring[0] != ':')
				fprintf(stderr, "%s: option '--%s' doesn't allow an argument\n",
					argv[0], match->name);
			optopt = match->val;
			return '?';
		}
		optarg = (char *)value + 1;
	} else if (match->has_arg == required_argument) {
		if (optind >= argc) {
			if (opterr && optstring[0] != ':')
				fprintf(stderr, "%s: option '--%s' requires an argument\n",
					argv[0], match->name);
			optopt = match->val;
			return missing_argument(optstring);
		}
		optarg = argv[optind++];
	}

	if (match->flag) {
		*match->flag = match->val;
		return 0;
	}
	return match->val;
}

static int
parse_short(int argc, char **argv, const char *optstring)
{
	int option = (unsigned char)*next_short++;
	const char *spec = option == ':' ? NULL : strchr(optstring, option);
	int last = *next_short == '\0';

	optarg = NULL;
	if (!spec) {
		if (last) {
			next_short = NULL;
			optind++;
		}
		if (opterr && optstring[0] != ':')
			fprintf(stderr, "%s: invalid option -- '%c'\n", argv[0], option);
		optopt = option;
		return '?';
	}

	if (spec[1] != ':') {
		if (last) {
			next_short = NULL;
			optind++;
		}
		return option;
	}

	/* The option takes an argument: the rest of this argument or, when
	 * required, the next one. */
	if (!last) {
		optarg = (char *)next_short;
		next_short = NULL;
		optind++;
		return option;
	}
	next_short = NULL;
	optind++;
	if (spec[2] == ':')
		return option;
	if (optind >= argc) {
		if (opterr && optstring[0] != ':')
			fprintf(stderr, "%s: option requires an argument -- '%c'\n",
				argv[0], option);
		optopt = option;
		return missing_argument(optstring);
	}
	optarg = argv[optind++];
	return option;
}

int
getopt_long(int argc, char *const argv_in[], const char *optstring,
	    const struct option *longopts, int *longindex)
{
	/* Like glibc, permutation rearranges the caller's argv. */
	char **argv = (char **)argv_in;
	int in_order = 0;

	if (optstring[0] == '+') {
		in_order = 1;
		optstring++;
	}
	if (optind == 0) {
		optind = 1;
		next_short = NULL;
	}
	if (optind == 1 && !next_short)
		first_operand = last_operand = 1;

	if (next_short && *next_short != '\0')
		return parse_short(argc, argv, optstring);
	next_short = NULL;

	if (!in_order) {
		if (first_operand != last_operand && last_operand != optind)
			permute(argv);
		else if (last_operand != optind)
			first_operand = optind;
		while (optind < argc && !is_option(argv[optind]))
			optind++;
		last_operand = optind;
	}

	if (optind < argc && strcmp(argv[optind], "--") == 0) {
		optind++;
		if (in_order)
			return -1;
		if (first_operand != last_operand && last_operand != optind)
			permute(argv);
		else if (first_operand == last_operand)
			first_operand = optind;
		last_operand = argc;
		optind = argc;
	}

	if (optind >= argc || !is_option(argv[optind])) {
		/* Point optind at the first operand. */
		if (!in_order && first_operand != last_operand)
			optind = first_operand;
		return -1;
	}

	if (longopts && argv[optind][1] == '-')
		return parse_long(argc, argv, optstring, longopts, longindex);

	next_short = argv[optind] + 1;
	return parse_short(argc, argv, optstring);
}

int
getopt(int argc, char *const argv[], const char *optstring)
{
	return getopt_long(argc, argv, optstring, NULL, NULL);
}
