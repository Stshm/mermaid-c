#include "mermaid_chart_common.h"

#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <math.h>

void mmd_chart_parser_init(MmdChartParser *p, const char *utf8, size_t length, MmdDiagnostic *diag) {
    if (!p) return;
    p->s = utf8;
    p->len = length;
    p->pos = 0;
    p->diag = diag;
    p->frontmatter = NULL;
    p->frontmatter_span.begin = 0;
    p->frontmatter_span.end = 0;
    p->meta_line_end_is_line_end = 0;
    p->xy_title_one_word = 0;
}

MmdStatus mmd_chart_fail(MmdChartParser *p, MmdStatus status, size_t begin, size_t end, const char *message) {
    int oom_seen = 0;
    if (p && p->diag && p->diag->message) {
        const char *m = p->diag->message;
        if (m[0] == 'o' && m[1] == 'u' && m[2] == 't' && m[3] == ' ' && m[4] == 'o' && m[5] == 'f' && m[6] == ' ' && m[7] == 'm' && m[8] == 'e' && m[9] == 'm' && m[10] == 'o' && m[11] == 'r' && m[12] == 'y' && m[13] == '\0') {
            oom_seen = 1;
        }
    }
    if (status == MMD_NO_MEMORY || oom_seen) {
        begin = 0;
        end = 0;
        status = MMD_NO_MEMORY;
        message = "out of memory";
    }
    if (p && p->diag) {
        p->diag->span.begin = begin;
        p->diag->span.end = end;
        p->diag->message = message;
    }
    return status;
}

size_t mmd_chart_line_end_at(const MmdChartParser *p, size_t at) {
    if (!p || at > p->len) return p ? p->len : 0;
    while (at < p->len) {
        char c = p->s[at];
        if (c == 10 || c == 13) break;
        at++;
    }
    return at;
}

int mmd_chart_is_space(char c) {
    return c == ' ' || c == 9;
}

void mmd_chart_skip_spaces(MmdChartParser *p) {
    if (!p) return;
    while (p->pos < p->len && mmd_chart_is_space(p->s[p->pos])) p->pos++;
}

void mmd_chart_skip_line(MmdChartParser *p) {
    if (!p) return;
    while (p->pos < p->len) {
        char c = p->s[p->pos];
        if (c == 10) { p->pos++; break; }
        if (c == 13) {
            p->pos++;
            if (p->pos < p->len && p->s[p->pos] == 10) p->pos++;
            break;
        }
        p->pos++;
    }
}

MmdStatus mmd_chart_skip_blank_and_comments(MmdChartParser *p) {
    if (!p) return MMD_INVALID_ARGUMENT;
    while (p->pos < p->len) {
        mmd_chart_skip_spaces(p);
        if (p->pos >= p->len) break;
        char c = p->s[p->pos];
        if (c == 10 || c == 13) { mmd_chart_skip_line(p); continue; }
        if (c == '%' && p->pos + 1 < p->len && p->s[p->pos + 1] == '%') {
            if (p->pos + 2 < p->len && p->s[p->pos + 2] == '{') {
                size_t end = mmd_chart_line_end_at(p, p->pos);
                return mmd_chart_fail(p, MMD_UNSUPPORTED, p->pos, end, "unsupported config directive");
            }
            mmd_chart_skip_line(p);
            continue;
        }
        break;
    }
    return MMD_OK;
}

int mmd_chart_is_separator_at(const MmdChartParser *p, size_t at) {
    if (!p || at >= p->len) return 0;
    char c = p->s[at];
    return c == ' ' || c == 9 || c == 13 || c == 10;
}

int mmd_chart_starts_with_at(const MmdChartParser *p, size_t at, const char *lit) {
    if (!p || !lit) return 0;
    size_t i = 0;
    while (lit[i] != 0) {
        if (at + i >= p->len) return 0;
        if (p->s[at + i] != lit[i]) return 0;
        i++;
    }
    return 1;
}

int mmd_chart_known_header_at(const MmdChartParser *p, size_t at, const char *lit) {
    if (!mmd_chart_starts_with_at(p, at, lit)) return 0;
    size_t after = at + strlen(lit);
    if (after >= p->len) return 1;
    return mmd_chart_is_separator_at(p, after);
}

char *mmd_chart_copy_range(const MmdChartParser *p, size_t begin, size_t end) {
    if (!p || begin > end || end > p->len) return NULL;
    size_t n = end - begin;
    char *out = (char *)malloc(n + 1);
    if (!out) return NULL;
    if (n) memcpy(out, p->s + begin, n);
    out[n] = 0;
    return out;
}

static int mmd_chart_ci_char(char a, char b) {
    if (a >= 'A' && a <= 'Z') a = (char)(a + 32);
    if (b >= 'A' && b <= 'Z') b = (char)(b + 32);
    return a == b;
}

static int mmd_chart_is_br_tag_at(const char *s, size_t len, size_t i, size_t *out_len) {
    if (!s || !out_len || i >= len) return 0;
    if (i + 3 < len && s[i] == '<' && mmd_chart_ci_char(s[i + 1], 'b') && mmd_chart_ci_char(s[i + 2], 'r') && s[i + 3] == '>') {
        *out_len = 4;
        return 1;
    }
    if (i + 4 < len && s[i] == '<' && mmd_chart_ci_char(s[i + 1], 'b') && mmd_chart_ci_char(s[i + 2], 'r') && s[i + 3] == '/' && s[i + 4] == '>') {
        *out_len = 5;
        return 1;
    }
    if (i + 5 < len && s[i] == '<' && mmd_chart_ci_char(s[i + 1], 'b') && mmd_chart_ci_char(s[i + 2], 'r') && s[i + 3] == ' ' && s[i + 4] == '/' && s[i + 5] == '>') {
        *out_len = 6;
        return 1;
    }
    return 0;
}

char *mmd_chart_copy_unquoted_range(const MmdChartParser *p, size_t begin, size_t end) {
    if (!p || begin > end || end > p->len) return NULL;
    size_t b = begin;
    size_t e = end;
    while (b < e && (p->s[b] == ' ' || p->s[b] == 9)) b++;
    while (e > b && (p->s[e - 1] == ' ' || p->s[e - 1] == 9)) e--;
    int quoted = 0;
    if (e - b >= 2 && p->s[b] == 34 && p->s[e - 1] == 34) {
        b++;
        e--;
        quoted = 1;
    }
    if (!quoted) return mmd_chart_copy_range(p, b, e);
    size_t n = e - b;
    char *out = (char *)malloc(n + 1);
    if (!out) return NULL;
    size_t o = 0;
    for (size_t i = b; i < e; i++) {
        char c = p->s[i];
        if (c == '\\' && i + 1 < e) {
            char nx = p->s[i + 1];
            if (nx == '"' || nx == '\\') {
                out[o++] = nx;
                i++;
                continue;
            }
        }
        out[o++] = c;
    }
    out[o] = 0;
    return out;
}
int mmd_chart_label_is_markdown(const char *s, size_t begin, size_t end) {
    if (!s || end <= begin) return 0;
    for (size_t i = begin; i < end; i++) if (s[i] == '`') return 1;
    return 0; }

MmdStatus mmd_chart_copy_display_checked(const MmdChartParser *p, size_t begin, size_t end, int markdown, char **out) {
    if (!p || !out) return MMD_INVALID_ARGUMENT;
    *out = NULL;
    char *v = mmd_chart_copy_display_range(p, begin, end, markdown);
    if (!v) return MMD_NO_MEMORY;
    size_t n = 0;
    while (v[n] != '\0') n++;
    if (n > MMD_MAX_LABEL_BYTES) {
        free(v);
        return mmd_chart_fail((MmdChartParser *)p, MMD_LIMIT, begin, end, "string too long");
    }
    *out = v;
    return MMD_OK;
}

char *mmd_chart_copy_display_range(const MmdChartParser *p, size_t begin, size_t end, int markdown) {
    if (!p || begin > end || end > p->len) return NULL;
    size_t b = begin, e = end, n, o = 0, w = 0, i = 0;
    while (b < e && (p->s[b] == ' ' || p->s[b] == 9)) b++;
    while (e > b && (p->s[e - 1] == ' ' || p->s[e - 1] == 9)) e--;
    int quoted = 0;
    if (e - b >= 2 && p->s[b] == 34 && p->s[e - 1] == 34) { b++; e--; quoted = 1; }
    if (markdown && e - b >= 2 && p->s[b] == '`' && p->s[e - 1] == '`') {
        int has_inner_backtick = 0;
        for (size_t k = b + 1; k + 1 < e; k++) {
            if (p->s[k] == '`') { has_inner_backtick = 1; break; }
        }
        if (has_inner_backtick) { b++; e--; }
    }
    n = e - b;
    char *tmp = (char *)malloc(n + 1);
    if (!tmp) return NULL;
    for (i = b; i < e; i++) {
        char c = p->s[i];
        if (quoted && c == '\\' && i + 1 < e) {
            char nx = p->s[i + 1];
            if (nx == '"' || nx == '\\') { tmp[o++] = nx; i++; continue; }
        }
        tmp[o++] = c;
    }
    tmp[o] = 0;

    char *out = (char *)malloc(o + 1);
    if (!out) { free(tmp); return NULL; }
    unsigned char *inside = o ? (unsigned char *)calloc(o, 1) : NULL;
    if (o && !inside) { free(tmp); free(out); return NULL; }

    i = 0;
    while (markdown && i < o) {
        if (tmp[i] != '`') { i++; continue; }
        size_t start = i, len = 0;
        while (i < o && tmp[i] == '`') { len++; i++; }
        size_t j = i, found = 0;
        while (j < o) {
            if (tmp[j] != '`') { j++; continue; }
            size_t run = 0, k = j;
            while (k < o && tmp[k] == '`') { run++; k++; }
            if (run == len) {
                for (size_t m = start + len; m < j; m++) inside[m] = 1;
                i = k;
                found = 1;
                break;
            }
            j = k;
        }
        if (!found) continue;
    }

    for (i = 0; i < o; ) {
        unsigned char c = (unsigned char)tmp[i];
        if (inside[i]) { out[w++] = (char)c; i++; continue; }
        if (c == '`') { out[w++] = (char)c; i++; continue; }
        if (c == '\r') {
            out[w++] = '\n';
            i++;
            if (i < o && tmp[i] == '\n') i++;
            continue;
        }
        if (c == '\n') { out[w++] = '\n'; i++; continue; }
        size_t br_len = 0;
        if (mmd_chart_is_br_tag_at(tmp, o, i, &br_len)) { out[w++] = '\n'; i += br_len; continue; }
        out[w++] = (char)c;
        i++;
    }

    out[w] = 0;
    free(inside);
    free(tmp);
    return out;
}

#include <locale.h>

MmdStatus mmd_chart_parse_decimal(const MmdChartParser *p, size_t begin, size_t end, double *out) {
    if (!p || !out || begin > end || end > p->len) return MMD_INVALID_ARGUMENT;
    size_t b = begin;
    size_t e = end;
    while (b < e && (p->s[b] == ' ' || p->s[b] == '\t')) b++;
    while (e > b && (p->s[e - 1] == ' ' || p->s[e - 1] == '\t')) e--;
    if (b >= e) return mmd_chart_fail((MmdChartParser *)p, MMD_SYNTAX, begin, end, "invalid decimal");

    size_t i = b;
    int negative = 0;
    if (p->s[i] == '+' || p->s[i] == '-') {
        negative = (p->s[i] == '-');
        i++;
    }
    if (i >= e || (p->s[i] != '.' && (p->s[i] < '0' || p->s[i] > '9'))) {
        return mmd_chart_fail((MmdChartParser *)p, MMD_SYNTAX, begin, end, "invalid decimal");
    }

    int int_len = 0;
    int frac_len = 0;
    int seen_point = 0;
    int first_pos = -1;
    int pos = 0;

    while (i < e) {
        char c = p->s[i];
        if (c == '.') {
            if (seen_point) return mmd_chart_fail((MmdChartParser *)p, MMD_SYNTAX, begin, end, "invalid decimal");
            seen_point = 1;
            i++;
            continue;
        }
        if (c >= '0' && c <= '9') {
            int d = c - '0';
            if (d != 0 && first_pos < 0) first_pos = pos;
            if (!seen_point) int_len++;
            else frac_len++;
            pos++;
            i++;
            continue;
        }
        break;
    }

    if (i != e) return mmd_chart_fail((MmdChartParser *)p, MMD_SYNTAX, begin, end, "invalid decimal");
    if (int_len + frac_len == 0) return mmd_chart_fail((MmdChartParser *)p, MMD_SYNTAX, begin, end, "invalid decimal");
    if (seen_point && frac_len == 0) return mmd_chart_fail((MmdChartParser *)p, MMD_SYNTAX, begin, end, "invalid decimal");

    if (first_pos < 0) {
        *out = negative ? -0.0 : 0.0;
        return MMD_OK;
    }

    const struct lconv *lc = localeconv();
    const char *dec = (lc && lc->decimal_point && lc->decimal_point[0]) ? lc->decimal_point : ".";
    size_t dec_len = strlen(dec);
    size_t raw_len = e - b;
    size_t buf_len = raw_len + (seen_point ? dec_len - 1 : 0);
    char *buf = (char *)malloc(buf_len + 1);
    if (!buf) return mmd_chart_fail((MmdChartParser *)p, MMD_NO_MEMORY, begin, end, "out of memory");

    size_t o = 0;
    for (size_t k = b; k < e; k++) {
        char c = p->s[k];
        if (c == '.' && seen_point) {
            for (size_t d = 0; d < dec_len; d++) buf[o++] = dec[d];
        } else {
            buf[o++] = c;
        }
    }
    buf[o] = '\0';

    errno = 0;
    char *endptr = NULL;
    double d = strtod(buf, &endptr);
    if (!endptr || *endptr != '\0' || d == 0.0 || !isfinite(d)) {
        free(buf);
        return mmd_chart_fail((MmdChartParser *)p, MMD_SYNTAX, begin, end, "invalid decimal");
    }
    free(buf);
    *out = d;
    return MMD_OK;
}

static MmdStatus mmd_chart_parse_line_value(MmdChartParser *p, char **out, MmdSpan *span, int require_nonempty) {
    size_t begin = p->pos;
    size_t end = mmd_chart_line_end_at(p, begin);
    while (end > begin && mmd_chart_is_space(p->s[end - 1])) end--;
    char *v = mmd_chart_copy_unquoted_range(p, begin, end);
    if (!v) return mmd_chart_fail(p, MMD_NO_MEMORY, begin, end, "out of memory");
    if (strlen(v) > MMD_MAX_LABEL_BYTES) {
        free(v);
        return mmd_chart_fail(p, MMD_LIMIT, begin, end, "string too long");
    }
    if (require_nonempty && v[0] == '\0') { free(v); return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "empty value"); }
    *out = v;
    span->begin = begin;
    span->end = end;
    p->pos = end;
    return MMD_OK;
}

static int mmd_chart_is_blank(char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

static int mmd_chart_keyword_at(const MmdChartParser *p, size_t at, const char *kw) {
    size_t i = 0;
    while (kw[i]) {
        if (at + i >= p->len || p->s[at + i] != kw[i]) return 0;
        i++;
    }
    if (at + i < p->len) {
        char c = p->s[at + i];
        return c == ':' || c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '{';
    }
    return 1;
}

static MmdStatus mmd_chart_find_meta_value_end(MmdChartParser *p, size_t begin, size_t line_end, size_t *value_end) {
    size_t b = begin;
    while (b < line_end && mmd_chart_is_space(p->s[b])) b++;
    if (b < line_end && p->s[b] == '"') {
        size_t i = b + 1;
        while (i < line_end) {
            char c = p->s[i];
            if (c == 92 && i + 1 < line_end) { i += 2; continue; }
            if (c == '"') { *value_end = i + 1; return MMD_OK; }
            i++;
        }
        return mmd_chart_fail(p, MMD_SYNTAX, begin, line_end, "unterminated quoted value");
    }
    if (p->meta_line_end_is_line_end) {
        *value_end = line_end;
        return MMD_OK;
    }
    size_t i = begin;
    while (i < line_end) {
        char c = p->s[i];
        if (c == ';' || (c == '%' && i + 1 < line_end && p->s[i + 1] == '%')) break;
        i++;
    }
    *value_end = i;
    return MMD_OK;
}

MmdStatus mmd_chart_parse_acc_descr_block(MmdChartParser *p, char **out, MmdSpan *span) {
    if (!p || !out || !span) return MMD_INVALID_ARGUMENT;
    if (p->pos >= p->len || p->s[p->pos] != '{') return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "missing { in accDescr block");
    size_t open = p->pos;
    p->pos++;
    size_t begin = p->pos;
    while (p->pos < p->len && p->s[p->pos] != '}') p->pos++;
    if (p->pos >= p->len) return mmd_chart_fail(p, MMD_SYNTAX, p->len, p->len, "unclosed accDescr block");
    size_t close = p->pos;
    size_t end = close;
    while (begin < end && mmd_chart_is_blank(p->s[begin])) begin++;
    while (end > begin && mmd_chart_is_blank(p->s[end - 1])) end--;
    if (begin == end) return mmd_chart_fail(p, MMD_SYNTAX, open, close + 1, "empty accDescr");
    if (end - begin > MMD_MAX_LABEL_BYTES) return mmd_chart_fail(p, MMD_LIMIT, begin, end, "string too long");
    char *v = mmd_chart_copy_range(p, begin, end);
    if (!v) return mmd_chart_fail(p, MMD_NO_MEMORY, begin, end, "out of memory");
    *out = v;
    span->begin = begin;
    span->end = end;
    p->pos = close + 1;
    return MMD_OK;
}

MmdStatus mmd_chart_parse_meta_value(MmdChartParser *p, char **out, MmdSpan *span) {
    size_t begin = p->pos;
    size_t line_end = mmd_chart_line_end_at(p, begin);
    size_t value_end = 0;
    MmdStatus st = mmd_chart_find_meta_value_end(p, begin, line_end, &value_end);
    if (st != MMD_OK) return st;
    size_t saved_len = p->len;
    p->len = value_end;
    st = mmd_chart_parse_line_value(p, out, span, 1);
    p->len = saved_len;
    if (st != MMD_OK) return st;
    p->pos = value_end;
    return MMD_OK;
}

static MmdStatus mmd_chart_check_meta_line_end(MmdChartParser *p) {
    mmd_chart_skip_spaces(p);
    if (p->pos >= p->len) return MMD_OK;
    char c = p->s[p->pos];
    if (c == 10 || c == 13) return MMD_OK;
    if (!p->meta_line_end_is_line_end) {
        if (c == ';') return MMD_OK;
        if (c == '%' && p->pos + 1 < p->len && p->s[p->pos + 1] == '%') return MMD_OK;
    }
    size_t end = mmd_chart_line_end_at(p, p->pos);
    return mmd_chart_fail(p, MMD_SYNTAX, p->pos, end, "trailing text after metadata");
}

MmdStatus mmd_chart_parse_meta_lines(MmdChartParser *p, MmdChartMeta *meta) {
    if (!p || !meta) return MMD_INVALID_ARGUMENT;
    while (p->pos < p->len) {
        MmdStatus st = mmd_chart_skip_blank_and_comments(p);
        if (st != MMD_OK) return st;
        if (p->pos >= p->len) break;
        size_t line_start = p->pos;
        if (mmd_chart_keyword_at(p, line_start, "title")) {
            p->pos = line_start + 5;
            mmd_chart_skip_spaces(p);
            if (p->pos < p->len && p->s[p->pos] == ':') {
                p->pos++;
                mmd_chart_skip_spaces(p);
            }
            char *v = NULL; MmdSpan sp = {0, 0}; int quoted = (p->pos < p->len && p->s[p->pos] == '\"');
            st = mmd_chart_parse_meta_value(p, &v, &sp); if (st != MMD_OK) return st;
            if (p->xy_title_one_word && !quoted) { if (sp.begin >= sp.end) { free(v); return mmd_chart_fail(p, MMD_SYNTAX, sp.begin, sp.end, "empty title"); } for (size_t i = sp.begin; i < sp.end; i++) { char c = p->s[i]; if (c == ' ' || c == '\t' || c == '\"' || c == ',' || c == ';' || c == '[' || c == ']' || (c == '%' && i + 1 < p->len && p->s[i + 1] == '%') || (c == '-' && i + 1 < p->len && p->s[i + 1] == '-' && i + 2 < p->len && p->s[i + 2] == '>')) { free(v); return mmd_chart_fail(p, MMD_SYNTAX, sp.begin, sp.end, "invalid title"); } } if (sp.end < p->len) { char c = p->s[sp.end]; if (!(c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\"' || c == ',' || c == ';' || c == '[' || c == ']' || (c == '%' && sp.end + 1 < p->len && p->s[sp.end + 1] == '%') || (c == '-' && sp.end + 1 < p->len && p->s[sp.end + 1] == '-' && sp.end + 2 < p->len && p->s[sp.end + 2] == '>'))) { free(v); return mmd_chart_fail(p, MMD_SYNTAX, sp.begin, sp.end, "invalid title"); } } }
            free((void *)meta->title);
            meta->title = v;
            meta->title_span = sp;
            st = mmd_chart_check_meta_line_end(p);
            if (st != MMD_OK) return st;
            continue;
        }
        if (mmd_chart_keyword_at(p, line_start, "accTitle")) {
            p->pos = line_start + 8;
            mmd_chart_skip_spaces(p);
            if (p->pos >= p->len || p->s[p->pos] != ':') return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "missing : after accTitle");
            p->pos++;
            mmd_chart_skip_spaces(p);
            char *v = NULL;
            MmdSpan sp = {0, 0};
            st = mmd_chart_parse_meta_value(p, &v, &sp);
            if (st != MMD_OK) return st;
            free((void *)meta->acc_title);
            meta->acc_title = v;
            meta->acc_title_span = sp;
            st = mmd_chart_check_meta_line_end(p);
            if (st != MMD_OK) return st;
            continue;
        }
        if (mmd_chart_keyword_at(p, line_start, "accDescr")) {
            p->pos = line_start + 8;
            mmd_chart_skip_spaces(p);
            if (p->pos < p->len && p->s[p->pos] == '{') {
                char *v = NULL;
                MmdSpan sp = {0, 0};
                st = mmd_chart_parse_acc_descr_block(p, &v, &sp);
                if (st != MMD_OK) return st;
                free((void *)meta->acc_descr);
                meta->acc_descr = v;
                meta->acc_descr_span = sp;
                st = mmd_chart_check_meta_line_end(p);
                if (st != MMD_OK) return st;
                continue;
            }
            if (p->pos < p->len && p->s[p->pos] == ':') {
                p->pos++;
                mmd_chart_skip_spaces(p);
                if (p->pos < p->len && p->s[p->pos] == '{') {
                    char *v = NULL;
                    MmdSpan sp = {0, 0};
                    st = mmd_chart_parse_acc_descr_block(p, &v, &sp);
                    if (st != MMD_OK) return st;
                    free((void *)meta->acc_descr);
                    meta->acc_descr = v;
                    meta->acc_descr_span = sp;
                    st = mmd_chart_check_meta_line_end(p);
                    if (st != MMD_OK) return st;
                    continue;
                }
                char *v = NULL;
                MmdSpan sp = {0, 0};
                st = mmd_chart_parse_meta_value(p, &v, &sp);
                if (st != MMD_OK) return st;
                free((void *)meta->acc_descr);
                meta->acc_descr = v;
                meta->acc_descr_span = sp;
                st = mmd_chart_check_meta_line_end(p);
                if (st != MMD_OK) return st;
                continue;
            }
            return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "missing value after accDescr");
        }
        break;
    }
    return MMD_OK;
}

void mmd_chart_take_frontmatter(MmdChartParser *p, MmdChartMeta *meta) {
    if (!p || !meta) return;
    if (meta->frontmatter && meta->frontmatter != p->frontmatter) free((void *)meta->frontmatter);
    meta->frontmatter = p->frontmatter;
    meta->frontmatter_span = p->frontmatter_span;
    p->frontmatter = NULL;
    p->frontmatter_span.begin = 0;
    p->frontmatter_span.end = 0;
}

void mmd_chart_free_meta(MmdChartMeta *meta) {
    if (!meta) return;
    free((void *)meta->title);
    free((void *)meta->acc_title);
    free((void *)meta->acc_descr);
    free((void *)meta->frontmatter);
    meta->title = NULL;
    meta->acc_title = NULL;
    meta->acc_descr = NULL;
    meta->frontmatter = NULL;
    meta->title_span.begin = meta->title_span.end = 0;
    meta->acc_title_span.begin = meta->acc_title_span.end = 0;
    meta->acc_descr_span.begin = meta->acc_descr_span.end = 0;
    meta->frontmatter_span.begin = meta->frontmatter_span.end = 0;
}

/* NEXT_CHUNK */


MmdStatus mmd_chart_validate_utf8(const char *utf8, size_t length) {
    if (!utf8) return MMD_INVALID_ARGUMENT;
    size_t i = 0;
    while (i < length) {
        unsigned char c = (unsigned char)utf8[i];
        if (c == 0) return MMD_SYNTAX;
        if (c < 0x80) { i++; continue; }
        int extra = 0;
        unsigned int cp = 0;
        if (c >= 0xC2 && c <= 0xDF) { extra = 1; cp = c & 0x1F; }
        else if (c >= 0xE0 && c <= 0xEF) { extra = 2; cp = c & 0x0F; }
        else if (c >= 0xF0 && c <= 0xF4) { extra = 3; cp = c & 0x07; }
        else return MMD_SYNTAX;
        if (i + (size_t)extra >= length) return MMD_SYNTAX;
        for (int k = 1; k <= extra; k++) {
            unsigned char cc = (unsigned char)utf8[i + (size_t)k];
            if ((cc & 0xC0) != 0x80) return MMD_SYNTAX;
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (extra == 1 && cp < 0x80) return MMD_SYNTAX;
        if (extra == 2 && cp < 0x800) return MMD_SYNTAX;
        if (extra == 3 && cp < 0x10000) return MMD_SYNTAX;
        if (cp > 0x10FFFF) return MMD_SYNTAX;
        if (cp >= 0xD800 && cp <= 0xDFFF) return MMD_SYNTAX;
        i += (size_t)extra + 1;
    }
    return MMD_OK;
}
