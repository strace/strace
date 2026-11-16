/*
 * Copyright (c) 2016-2017 Dmitry V. Levin <ldv@strace.io>
 * Copyright (c) 2017-2026 The strace developers.
 * All rights reserved.
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 */

#include "defs.h"
#include "color.h"
#include "hyperlink.h"
#include "print_fields.h"
#include "print_utils.h"
#include "static_assert.h"

/*
 * Group printers by purpose and keep begin/next/end families together.
 * When adding or moving a non-static printer, update its declaration
 * in print_fields.h to match this order.
 */

void
tprints_object_type(const char *type)
{
	(void) type;
}

void
tprintf_object_field_string(const char *field, const char *fmt, ...)
{
	va_list args;

	(void) field;
	va_start(args, fmt);
	tvprintf(fmt, args);
	va_end(args);
}

void
tprint_object_begin(void)
{
}

void
tprint_object_end(void)
{
}

void
tprint_type_const(void)
{
}

void
tprints_object_field_begin(const char *field)
{
	(void) field;
}

void
tprint_object_field_end(void)
{
}

static void
tprints_object_field_string(const char *field, const char *s)
{
	(void) field;
	tprints_string(s);
}

static void
tprints_object_field_bool(const char *field, bool val)
{
	(void) field;
	(void) val;
}

void
tprints_string_value(const char *str)
{
	tprints_string(str);
}

/* Aggregate framing. */

void
tprint_struct_begin(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("{");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_struct_next(void)
{
	tprint_object_end();
	tprint_color_seq(COLOR_PUNCT);
	tprints_string(", ");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_struct_end(void)
{
	tprint_object_end();
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("}");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_union_begin(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("{");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_union_next(void)
{
	tprint_object_end();
	tprint_color_seq(COLOR_PUNCT);
	tprints_string(", ");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_union_end(void)
{
	tprint_object_end();
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("}");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_array_begin(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("[");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_array_next(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string(", ");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_array_element_next(void)
{
	tprint_object_end();
	tprint_array_next();
	tprint_object_begin();
}

void
tprint_array_end(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("]");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_array_element_fetch_failed(unsigned long long addr)
{
	tprint_more_data_follows();
	printaddr_comment(addr);
}

void
tprint_array_index_begin(void)
{
	if (structured_output) {
		tprints_object_field_begin("index");
		tprint_object_begin();
	} else {
		tprint_color_seq(COLOR_PUNCT);
		tprints_string("[");
		tprint_color_seq(COLOR_ARGVAL);
	}
}

void
tprint_array_index_equal(void)
{
	if (structured_output) {
		tprint_object_end();
		tprint_object_field_end();
		tprints_object_field_begin("value");
		tprint_object_begin();
	} else {
		tprint_color_seq(COLOR_PUNCT);
		tprints_string("]=");
		tprint_color_seq(COLOR_ARGVAL);
	}
}

void
tprint_array_index_end(void)
{
	if (structured_output) {
		tprint_object_end();
		tprint_object_field_end();
	}
}

void
tprint_list_begin(void)
{
}

void
tprint_list_element_begin(void)
{
}

void
tprint_list_element_end(void)
{
}

void
tprint_list_end(void)
{
}

/* Syscall and function calls. */

void
tprints_syscall_name(const char *name)
{
	if (!name) {
		tprintf_string("%s", "system call");
		return;
	}

	if (hyperlink_mode != HYPERLINK_ALWAYS) {
		tprintf_string("%s", name);
		return;
	}

	char *url = make_hyperlink_url_for_syscall(name);
	if (!url) {
		tprintf_string("%s", name);
		return;
	}

	tprint_hyperlink_begin(url);
	tprintf_string("%s", name);
	tprint_hyperlink_end();
	free(url);
}

void
tprints_arg_begin(const char *name)
{
	tprint_color_seq(COLOR_SYSCALL);
	tprints_syscall_name(name);
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("(");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_arg_next(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string(", ");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_arg_end(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string(")");
	tprint_color_seq(COLOR_RESET);
}

void
tprints_arg_name_unconditionally(const char *name)
{
	tprint_color_seq(COLOR_ARGNAME);
	tprintf_string("%s", name);
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("=");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprints_arg_next_name_unconditionally(const char *name)
{
	tprint_arg_next();
	tprints_arg_name_unconditionally(name);
}

void
tprints_arg_name(const char *name)
{
	if (Nflag)
		tprints_arg_name_unconditionally(name);
}

void
tprints_arg_next_name(const char *name)
{
	tprint_arg_next();
	tprints_arg_name(name);
}

void
tprints_fn_begin(const char *name)
{
	tprint_color_seq(COLOR_CALL);
	tprintf_string("%s", name);
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("(");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_fn_next(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string(", ");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_fn_end(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string(")");
	tprint_color_seq(COLOR_RESET);
}

/* Text delimiters and markers. */

void
tprint_bitset_begin(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("[");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_bitset_next(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string(" ");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_bitset_end(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("]");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_comment_begin(void)
{
	tprint_color_seq(COLOR_COMMENT);
	tprints_string(" /* ");
}

void
tprint_comment_end(void)
{
	tprint_color_seq(COLOR_COMMENT);
	tprints_string(" */");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_indirect_begin(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("[");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_indirect_end(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("]");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_attribute_begin(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("[");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_attribute_end(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("]");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_associated_info_begin(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("<");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_associated_info_end(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string(">");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_more_data_follows(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("...");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_value_changed(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string(" => ");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_alternative_value(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string(" or ");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_unavailable(void)
{
	tprint_color_seq(COLOR_ERROR);
	tprints_string("???");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_shift_begin(void)
{
}

void
tprint_shift(void)
{
	tprints_string("<<");
}

void
tprint_shift_end(void)
{
}

void
tprint_flags_begin(void)
{
}

void
tprint_flags_or(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("|");
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprint_flags_end(void)
{
}

void
tprint_plus(void)
{
	tprints_string("+");
}

void
tprint_space(void)
{
	tprints_string(" ");
}

void
tprint_newline(void)
{
	tprint_color_seq(COLOR_RESET);
	tprints_string("\n");
}

void
tprints_field_name(const char *name)
{
	tprint_color_seq(COLOR_ARGNAME);
	tprintf_string("%s", name);
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("=");
	tprint_color_seq(COLOR_ARGVAL);
	tprint_object_begin();
}

/* Symbolic constants. */

void
tprints_xlat_const(const char *str)
{
	if (!str || !*str)
		return;

	tprint_color_seq(COLOR_CONST);
	tprints_string(str);
	tprint_color_seq(COLOR_ARGVAL);
}

void
tprints_xlat_sym(const char *str)
{
	if (!str || !*str)
		return;

	if (structured_output)
		tprints_object_field_string("sym", str);
	else
		tprints_comment(str);
}

/*
 * sym_pattern carries the decoder's fallback verbatim, including any
 * placeholder such as "???".  Without a fallback, only raw is emitted.
 */
void
tprints_xlat_dflt(const char *dflt)
{
	if (!dflt || !*dflt)
		return;

	if (structured_output)
		tprints_object_field_string("sym_pattern", dflt);
	else
		tprints_comment(dflt);
}

/* Typed values. */

/* Print a resource limit `lim' followed by its symbolic form `str', if any. */
void
tprint_rlim(unsigned long long lim, const char *str)
{
	const enum xlat_style style = xlat_verbose(xlat_verbosity);

	if (!str || style != XLAT_STYLE_ABBREV)
		PRINT_VAL_U(lim);
	if (str && style == XLAT_STYLE_VERBOSE)
		tprints_comment(str);
	else if (str && style == XLAT_STYLE_ABBREV)
		tprints_string(str);
}

/*
 * raw is the signed value as stored; value is the decoded form of its
 * negation, printed by the caller between begin and end.
 */
void
tprint_negated_begin(long long raw)
{
	if (structured_output) {
		tprints_object_type("negated");
		tprintf_object_field_string("raw", "%lld", raw);
		tprints_object_field_begin("value");
		tprint_object_begin();
	} else {
		tprints_string("-");
	}
}

void
tprint_negated_end(void)
{
	if (structured_output) {
		tprint_object_end();
		tprint_object_field_end();
	}
}

void
tprint_char(unsigned char c)
{
	if (structured_output) {
		/* Encode the byte as unsigned decimal, not a character. */
		tprints_object_type("char");
		tprintf_object_field_string("raw", "%u", c);
	} else {
		print_char(c, SCF_QUOTES | SCF_ESC_WS);
	}
}

static void
tprints_object_field_null(const char *field)
{
	(void) field;
}

void
tprint_null(void)
{
	if (structured_output) {
		tprints_object_type("addr");
		/* Use JSON null, not the string "NULL". */
		tprints_object_field_null("raw");
	} else {
		tprints_string("NULL");
	}
}

void
tprint_addr(unsigned long long addr)
{
	PRINT_VAL_ADDR(addr);
}

void
tprint_sun_path_abstract(void)
{
	if (structured_output)
		tprints_object_field_bool("abstract", true);
	else
		tprints_string("@");
}

/*
 * Print up to `size' bytes of `str': quoted according to `style' and
 * `escape_chars' in traditional output, as an array of byte values in
 * structured output, where QUOTE_0_TERMINATED and QUOTE_OMIT_TRAILING_0
 * are the only `style' flags that have an effect.
 * With QUOTE_0_TERMINATED, str[size] may also be read to check for
 * a terminating NUL.
 *
 * The shared quote buffer grows as needed and is retained between calls.
 * If the size check or allocation fails, print `???' and return -1
 * without discarding the buffer.  Otherwise, return 0 if the string ends
 * with a NUL byte that is not printed, 1 otherwise.  This function does
 * not append a truncation marker.
 */
int
tprints_quoted_string(const char *str, unsigned int size, unsigned int style,
		      const char *escape_chars)
{
	int rc = 1;

	if (structured_output) {
		const unsigned char *bytes = (const unsigned char *) str;
		unsigned int len = size;

		if (style & QUOTE_0_TERMINATED) {
			len = strnlen(str, size);
			/* Like string_quote, look one byte ahead. */
			rc = bytes[len] != '\0';
		} else if ((style & QUOTE_OMIT_TRAILING_0) && size
			   && bytes[size - 1] == '\0') {
			--len;
			rc = 0;
		}

		tprints_object_field_begin("value");
		tprint_list_begin();
		for (unsigned int i = 0; i < len; ++i) {
			tprint_list_element_begin();
			tprintf_string("%u", bytes[i]);
			tprint_list_element_end();
		}
		tprint_list_end();
		tprint_object_field_end();
	} else {
		static char *outstr;
		static unsigned int outstr_size;
		unsigned int alloc_size = 4 * size;

		if (alloc_size / 4 != size) {
			error_func_msg("requested %u bytes exceeds %u bytes"
				       " limit", size, -1U / 4);
			tprint_unavailable();
			return -1;
		}
		alloc_size += 1 +
			(style & QUOTE_OMIT_LEADING_TRAILING_QUOTES ? 0 : 2) +
			(style & QUOTE_EMIT_COMMENT ? 7 : 0);

		if (alloc_size > outstr_size) {
			char *buf = realloc(outstr, alloc_size);

			if (!buf) {
				error_func_msg("memory exhausted when tried to"
					       " allocate %u bytes",
					       alloc_size);
				tprint_unavailable();
				return -1;
			}
			outstr = buf;
			outstr_size = alloc_size;
		}

		rc = string_quote(str, outstr, size, style, escape_chars);
		tprints_string(outstr);
	}

	return rc;
}

/* Syscall return values. */

void
tprint_sysret_begin(void)
{
	tprint_color_seq(COLOR_PUNCT);
	tprints_string("=");
	tprint_color_seq(COLOR_RESET);
}

void
tprints_sysret_next(const char *name)
{
	tprint_color_seq(COLOR_RESET);
	tprint_space();
	if (color_is_enabled && name) {
		if (!strcmp(name, "error") ||
		    !strcmp(name, "errno") ||
		    !strcmp(name, "strerror")) {
			tprint_color_seq(COLOR_ERROR);
			return;
		}
	}
	tprint_color_seq(COLOR_RETVAL);
}

void
tprints_sysret_string(const char *name, const char *str)
{
	tprints_sysret_next(name);
	if (structured_output)
		tprints_object_field_string(name, str);
	else
		tprintf_string("(%s)", str);
}

void
tprint_sysret_pseudo_rval(void)
{
	tprints_string("?");
}

void
tprint_sysret_interrupted(void)
{
	tprints_string("?");
}

void
tprint_sysret_errno(unsigned long u_error, const char *sym, const char *str)
{
	if (sym) {
		tprints_sysret_next("error");
		tprints_string(sym);
		tprints_sysret_string("strerror", str);
	} else {
		tprints_sysret_next("strerror");
		tprintf_string("(errno %lu)", u_error);
	}
}

void
tprint_sysret_end(void)
{
}

/* Syscall event tail. */

void
tprint_syscall_duration(long long sec, long nsec)
{
	const int width = timescale_width(Tflag_scale);

	if (structured_output) {
		tprints_object_field_begin("duration");
		tprint_object_begin();
		tprints_object_type("duration");
		tprintf_object_field_string("seconds", "%lld", sec);
		tprintf_object_field_string("nanoseconds", "%ld", nsec);
		tprintf_object_field_string("precision", "%d", width);
		tprint_object_end();
		tprint_object_field_end();
		return;
	}

	tprints_sysret_next("time");
	tprint_associated_info_begin();
	PRINT_VAL_D(sec);
	if (width) {
		tprintf_string(".%0*ld", width,
			       nsec / (long) Tflag_scale);
	}
	tprint_associated_info_end();
}

void
tprint_event_end(void)
{
	tprint_color_seq(COLOR_RESET);
}

void
tprint_syscall_exit_line_end(void)
{
	if (!structured_output) {
		tprint_event_end();
		tprint_newline();
	}
}

void
tprint_syscall_exit_event_end(void)
{
	if (structured_output) {
		tprint_event_end();
		tprint_newline();
	}
}

/* Other events and data dumps. */

static struct {
	bool iov;
	bool fetch_failed;
	unsigned long long size;
	unsigned long long addr;
} io_dump;

void
tprint_io_dump_begin(void)
{
	if (structured_output) {
		if (io_dump.iov)
			tprint_list_element_begin();
		else
			tprints_object_field_begin("io_dump");
		tprint_object_begin();
		tprints_object_type("bytes");
		tprints_object_field_begin("value");
		tprint_list_begin();
	}
}

static void
print_hex_dump_line(const unsigned char *data, unsigned int size,
		    unsigned long long offset, unsigned long long total_size)
{
	/* xx xx xx xx xx xx xx xx  xx xx xx xx xx xx xx xx  1234567890123456 */
	enum {
		HEX_BIT = 4,

		DUMPSTR_GROUP_BYTES = 8,
		DUMPSTR_WIDTH_BYTES = IO_DUMP_LINE_BYTES,
		DUMPSTR_GROUPS = DUMPSTR_WIDTH_BYTES / DUMPSTR_GROUP_BYTES,

		/** Width of formatted dump in characters.  */
		DUMPSTR_WIDTH_CHARS = DUMPSTR_WIDTH_BYTES +
			sizeof("xx") * DUMPSTR_WIDTH_BYTES + DUMPSTR_GROUPS,

		DUMPSTR_GROUP_MASK = DUMPSTR_GROUP_BYTES - 1,

		/** Minimal width of the offset field in the output.  */
		DUMPSTR_OFFS_MIN_CHARS = 5,
	};

	static_assert(!(DUMPSTR_GROUP_BYTES & DUMPSTR_GROUP_MASK),
		      "DUMPSTR_GROUP_BYTES is not power of 2");
	static_assert(!(DUMPSTR_WIDTH_BYTES & DUMPSTR_GROUP_MASK),
		      "DUMPSTR_WIDTH_BYTES is not divisible "
		      "by DUMPSTR_GROUP_BYTES");

	/**
	 * Characters needed in order to print the offset field. We calculate
	 * it this way in order to avoid ilog2_64 call most of the time.
	 */
	const int offs_chars =
		total_size > (1 << (DUMPSTR_OFFS_MIN_CHARS * HEX_BIT))
		? 1 + ilog2_64(total_size - 1) / HEX_BIT
		: DUMPSTR_OFFS_MIN_CHARS;
	/*
	 * It is important to overwrite all the byte values, as we
	 * re-use the buffer in order to avoid its re-initialisation.
	 */
	static char outbuf[] = {
		[0 ... DUMPSTR_WIDTH_CHARS - 1] = ' ',
		'\0'
	};
	char *dst = outbuf;
	unsigned int i;

	/* hex dump */
	for (i = 0; i < DUMPSTR_WIDTH_BYTES; ++i) {
		if (i < size) {
			dst = sprint_byte_hex(dst, data[i]);
		} else {
			*dst++ = ' ';
			*dst++ = ' ';
		}
		dst++; /* space is there */
		if (((i + 1) & DUMPSTR_GROUP_MASK) == 0)
			dst++; /* space is there */
	}

	/* ASCII dump */
	for (i = 0; i < DUMPSTR_WIDTH_BYTES; ++i) {
		if (i < size) {
			if (is_print(data[i]))
				*dst++ = data[i];
			else
				*dst++ = '.';
		} else {
			*dst++ = ' ';
		}
	}

	tprintf_string(" | %0*llx  %s |\n", offs_chars, offset, outbuf);
}

/*
 * Print a line of a hex dump of `total_size' bytes: up to
 * IO_DUMP_LINE_BYTES bytes of `data' that start at `offset' of the dump.
 */
void
tprint_io_dump_line(const unsigned char *data, unsigned int size,
		    unsigned long long offset, unsigned long long total_size)
{
	if (structured_output) {
		for (unsigned int i = 0; i < size; ++i) {
			tprint_list_element_begin();
			tprintf_string("%u", data[i]);
			tprint_list_element_end();
		}
	} else {
		print_hex_dump_line(data, size, offset, total_size);
	}
}

void
tprint_io_dump_fetch_failed(unsigned long long size,
			    unsigned long long fetch_size, int pid,
			    unsigned long long addr, unsigned long long fetched)
{
	if (structured_output) {
		io_dump.fetch_failed = true;
		io_dump.size = size;
		io_dump.addr = addr;
	} else if (fetched) {
		/*
		 * Don't silently abort if something has been printed already.
		 */
		tprintf_string(" | <Cannot fetch %llu byte%s from pid %d"
			       " @%#llx>\n",
			       fetch_size, fetch_size == 1 ? "" : "s",
			       pid, addr);
	}
}

void
tprint_io_dump_end(void)
{
	if (structured_output) {
		tprint_list_end();
		tprint_object_field_end();
		if (io_dump.fetch_failed) {
			tprintf_object_field_string("size", "%llu",
						    io_dump.size);
			tprintf_object_field_string("fetch_failed_addr",
						    "%#llx", io_dump.addr);
			io_dump.fetch_failed = false;
		}
		tprint_object_end();
		if (io_dump.iov)
			tprint_list_element_end();
		else
			tprint_object_field_end();
	}
}

void
tprint_io_dump_iov_begin(void)
{
	if (structured_output) {
		tprints_object_field_begin("io_dump");
		tprint_object_begin();
		tprint_array_begin();
		io_dump.iov = true;
	}
}

void
tprint_io_dump_iov_buffer(unsigned long long size, unsigned int index)
{
	if (!structured_output) {
		/*
		 * Include the buffer number to make it easy to match up
		 * the trace with the source.
		 */
		tprintf_string(" * %llu bytes in buffer %u\n", size, index);
	}
}

void
tprint_io_dump_iov_end(void)
{
	if (structured_output) {
		io_dump.iov = false;
		tprint_array_end();
		tprint_object_end();
		tprint_object_field_end();
	}
}
