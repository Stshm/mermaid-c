#include "mermaid_chart_common.h"
MmdStatus mmd_chart_parse_meta_value(MmdChartParser *p, char **out, MmdSpan *span);
MmdStatus mmd_chart_parse_acc_descr_block(MmdChartParser *p, char **out, MmdSpan *span);

#include <stdlib.h>
#include <string.h>

static int pie_keyword_at(const MmdChartParser *p, size_t at, const char *kw) {
    size_t i = 0;
    while (kw[i]) {
        if (at + i >= p->len || p->s[at + i] != kw[i]) return 0;
        i++;
    }
    if (at + i < p->len) {
        char c = p->s[at + i];
        return c == ':' || c == ' ' || c == 9 || c == 10 || c == 13 || c == '{' || c == ';';
    }
    return 1;
}

static int pie_header_keyword_at(const MmdChartParser *p, size_t at, const char *kw, int allow_colon) {
    size_t i = 0;
    while (kw[i]) {
        if (at + i >= p->len || p->s[at + i] != kw[i]) return 0;
        i++;
    }
    if (at + i >= p->len) return 1;
    char c = p->s[at + i];
    if (c == ' ' || c == 9 || c == 10 || c == 13) return 1;
    if ((allow_colon && c == ':') || c == ';') return 1;
    return 0;
}

static size_t pie_statement_end(const MmdChartParser *p, size_t begin, size_t line_end) {
    int inq = 0;
    size_t end = line_end;
    for (size_t i = begin; i < line_end; i++) {
        char c = p->s[i];
        if (inq) {
            if (c == 92 && i + 1 < line_end) i++;
            else if (c == 34) inq = 0;
        } else {
            if (c == 34) inq = 1;
            else if (c == ';' || (c == '%' && i + 1 < line_end && p->s[i + 1] == '%')) {
                end = i;
                break;
            }
        }
    }
    while (end > begin && (p->s[end - 1] == ' ' || p->s[end - 1] == 9)) end--;
    return end;
}

static size_t pie_token_end(const MmdChartParser *p, size_t begin, size_t line_end) {
    size_t i = begin;
    while (i < line_end) {
        char c = p->s[i];
        if (c == ' ' || c == 9 || c == 10 || c == 13 || c == ';') break;
        if (c == '%' && i + 1 < line_end && p->s[i + 1] == '%') break;
        i++;
    }
    return i;
}

static MmdStatus pie_skip_separators(MmdChartParser *p) {
    while (p->pos < p->len) {
        MmdStatus st = mmd_chart_skip_blank_and_comments(p);
        if (st != MMD_OK) return st;
        if (p->pos < p->len && p->s[p->pos] == ';') {
            p->pos++;
            continue;
        }
        break;
    }
    return MMD_OK;
}

static int pie_is_digit(char c) {
    return c >= '0' && c <= '9';
}

static MmdStatus pie_parse_value(MmdChartParser *p, size_t begin, size_t end, double *out) {
    if (begin >= end) return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "missing value");
    size_t i = begin;
    while (i < end && pie_is_digit(p->s[i])) i++;
    if (i == begin) return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "invalid number");
    size_t frac_digits = 0;
    if (i < end && p->s[i] == '.') {
        i++;
        while (i < end && pie_is_digit(p->s[i])) { i++; frac_digits++; }
        if (frac_digits == 0 || frac_digits > 2) return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "invalid decimal");
    }
    if (i != end) return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "trailing garbage in value");
    double v = 0.0;
    MmdStatus st = mmd_chart_parse_decimal(p, begin, end, &v);
    if (st != MMD_OK) return st;
    if (!(v > 0.0)) return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "value must be positive");
    *out = v;
    return MMD_OK;
}

static int pie_label_equal(const char *a, const char *b) {
    if (!a || !b) return 0;
    return strcmp(a, b) == 0;
}

static void pie_free_slices(MmdPieSlice *slices, size_t count) {
    if (!slices) return;
    for (size_t i = 0; i < count; i++) free((void*)slices[i].label);
    free((void*)slices);
}

MmdStatus mmd_pie_parse(const char *utf8, size_t length, size_t header_pos,
                        MmdPie **out, MmdDiagnostic *diag) {
    if (!utf8 || !out) return MMD_INVALID_ARGUMENT;
    *out = NULL;
    MmdChartParser p;
    mmd_chart_parser_init(&p, utf8, length, diag);
    p.pos = header_pos + 3; /* after "pie" */

    MmdPie *pie = (MmdPie *)calloc(1, sizeof(MmdPie));
    if (!pie) return mmd_chart_fail(&p, MMD_NO_MEMORY, 0, 0, "out of memory");
    pie->meta.header_span.begin = header_pos;
    pie->meta.header_span.end = header_pos + 3;

    int saw_show_data = 0;
    int saw_title = 0;
    mmd_chart_skip_spaces(&p);
    while (p.pos < p.len && p.s[p.pos] != '\n' && p.s[p.pos] != '\r' && p.s[p.pos] != ';') {
        if (pie_keyword_at(&p, p.pos, "showData")) {
            if (saw_show_data) { mmd_pie_free(pie); return mmd_chart_fail(&p, MMD_SYNTAX, p.pos, p.pos + 8, "duplicate showData"); }
            saw_show_data = 1;
            pie->show_data = 1;
            pie->show_data_span.begin = p.pos;
            pie->show_data_span.end = p.pos + 8;
            p.pos += 8;
        } else if (pie_header_keyword_at(&p, p.pos, "title", 1)) {
            if (saw_title) { mmd_pie_free(pie); return mmd_chart_fail(&p, MMD_SYNTAX, p.pos, p.pos + 5, "duplicate title"); }
            saw_title = 1;
            p.pos += 5;
            mmd_chart_skip_spaces(&p);
            if (p.pos < p.len && p.s[p.pos] == ':') { p.pos++; mmd_chart_skip_spaces(&p); }
            char *title = NULL; MmdSpan ts = {0,0};
            MmdStatus pst = mmd_chart_parse_meta_value(&p, &title, &ts);
            if (pst != MMD_OK) { if (title) free(title); mmd_pie_free(pie); return pst; }
            size_t header_line_end = mmd_chart_line_end_at(&p, p.pos);
            mmd_chart_skip_spaces(&p);
            if (p.pos < header_line_end && p.s[p.pos] != ';' && !(p.s[p.pos] == '%' && p.pos + 1 < header_line_end && p.s[p.pos + 1] == '%')) {
                if (title) free(title);
                mmd_pie_free(pie);
                return mmd_chart_fail(&p, MMD_SYNTAX, p.pos, header_line_end, "trailing text after header title");
            }
            pie->meta.title = title;
            pie->meta.title_span = ts;
        } else {
            size_t tok_end = pie_token_end(&p, p.pos, mmd_chart_line_end_at(&p, p.pos));
            if (tok_end == p.pos) tok_end = p.pos + 1;
            mmd_pie_free(pie);
            return mmd_chart_fail(&p, MMD_SYNTAX, p.pos, tok_end, "unknown header option");
        }
        mmd_chart_skip_spaces(&p);
    }

    /* body */
    MmdStatus st = pie_skip_separators(&p);
    if (st != MMD_OK) { mmd_pie_free(pie); return st; }

    MmdPieSlice *slices = NULL;
    size_t slice_count = 0, slice_cap = 0;

    MmdStatus mmd_chart_parse_meta_lines(MmdChartParser *p, MmdChartMeta *meta);
    while (p.pos < p.len) {
        st = pie_skip_separators(&p);
        if (st != MMD_OK) { pie_free_slices(slices, slice_count); mmd_pie_free(pie); return st; }
        if (p.pos >= p.len) break;

        st = mmd_chart_parse_meta_lines(&p, &pie->meta);
        if (st != MMD_OK) { pie_free_slices(slices, slice_count); mmd_pie_free(pie); return st; }
        st = pie_skip_separators(&p);
        if (st != MMD_OK) { pie_free_slices(slices, slice_count); mmd_pie_free(pie); return st; }
        if (p.pos >= p.len) break;

        char c = p.s[p.pos];
        if (c == '\n' || c == '\r') { mmd_chart_skip_line(&p); continue; }

        /* slice: "label" : value */
        if (c != '"') {
            size_t line_end = mmd_chart_line_end_at(&p, p.pos);
            size_t tok_end = pie_token_end(&p, p.pos, line_end);
            if (tok_end == p.pos) tok_end = p.pos + 1;
            pie_free_slices(slices, slice_count);
            mmd_pie_free(pie);
            return mmd_chart_fail(&p, MMD_SYNTAX, p.pos, tok_end, "expected quoted label");
        }
        size_t lab_begin = p.pos;
        p.pos++;
        while (p.pos < p.len && p.s[p.pos] != '"') {
            if (p.s[p.pos] == 92) {
                if (p.pos + 1 >= p.len) { pie_free_slices(slices, slice_count); mmd_pie_free(pie); return mmd_chart_fail(&p, MMD_SYNTAX, lab_begin, p.len, "unterminated label"); }
                if (p.s[p.pos + 1] == 10 || p.s[p.pos + 1] == 13) { pie_free_slices(slices, slice_count); mmd_pie_free(pie); return mmd_chart_fail(&p, MMD_SYNTAX, lab_begin, p.pos + 1, "newline in quoted label"); }
                p.pos += 2;
            } else if (p.s[p.pos] == 10 || p.s[p.pos] == 13) { pie_free_slices(slices, slice_count); mmd_pie_free(pie); return mmd_chart_fail(&p, MMD_SYNTAX, lab_begin, p.pos, "newline in quoted label"); }
            else p.pos++;
        }
        if (p.pos >= p.len) { pie_free_slices(slices, slice_count); mmd_pie_free(pie); return mmd_chart_fail(&p, MMD_SYNTAX, lab_begin, p.len, "unterminated label"); }
        size_t lab_end = p.pos + 1;
        char *label = mmd_chart_copy_unquoted_range(&p, lab_begin, lab_end);
        if (!label) { pie_free_slices(slices, slice_count); mmd_pie_free(pie); return mmd_chart_fail(&p, MMD_NO_MEMORY, lab_begin, lab_end, "out of memory"); }
        if (label[0] == 0) { free(label); pie_free_slices(slices, slice_count); mmd_pie_free(pie); return mmd_chart_fail(&p, MMD_SYNTAX, lab_begin, lab_end, "empty label"); }
        if (strlen(label) > MMD_MAX_LABEL_BYTES) { free(label); pie_free_slices(slices, slice_count); mmd_pie_free(pie); return mmd_chart_fail(&p, MMD_LIMIT, lab_begin, lab_end, "label too long"); }

        /* duplicate check */
        for (size_t i = 0; i < slice_count; i++) {
            if (pie_label_equal(slices[i].label, label)) { free(label); pie_free_slices(slices, slice_count); mmd_pie_free(pie); return mmd_chart_fail(&p, MMD_SYNTAX, lab_begin, lab_end, "duplicate label"); }
        }

        p.pos = lab_end;
        mmd_chart_skip_spaces(&p);
        if (p.pos >= p.len || p.s[p.pos] != ':') { free(label); pie_free_slices(slices, slice_count); mmd_pie_free(pie); return mmd_chart_fail(&p, MMD_SYNTAX, p.pos, p.pos, "missing colon"); }
        p.pos++;
        mmd_chart_skip_spaces(&p);

        size_t val_begin = p.pos;
        while (p.pos < p.len && (pie_is_digit(p.s[p.pos]) || p.s[p.pos] == '.')) p.pos++;
        size_t val_end = p.pos;
        double value = 0.0;
        st = pie_parse_value(&p, val_begin, val_end, &value);
        if (st != MMD_OK) { free(label); pie_free_slices(slices, slice_count); mmd_pie_free(pie); return st; }

        size_t stmt_end = pie_statement_end(&p, val_begin, mmd_chart_line_end_at(&p, val_begin));
        mmd_chart_skip_spaces(&p);
        if (p.pos < stmt_end) { free(label); pie_free_slices(slices, slice_count); mmd_pie_free(pie); return mmd_chart_fail(&p, MMD_SYNTAX, p.pos, stmt_end, "trailing garbage"); }

        if (slice_count >= MMD_MAX_PIE_SLICES) { free(label); pie_free_slices(slices, slice_count); mmd_pie_free(pie); return mmd_chart_fail(&p, MMD_LIMIT, lab_begin, val_end, "too many slices"); }
        if (slice_count == slice_cap) {
            size_t nc = slice_cap ? slice_cap * 2 : 8;
            if (nc > MMD_MAX_PIE_SLICES) nc = MMD_MAX_PIE_SLICES;
            MmdPieSlice *na = (MmdPieSlice *)realloc(slices, nc * sizeof(MmdPieSlice));
            if (!na) { free(label); pie_free_slices(slices, slice_count); mmd_pie_free(pie); return mmd_chart_fail(&p, MMD_NO_MEMORY, lab_begin, val_end, "out of memory"); }
            slices = na; slice_cap = nc;
        }
        slices[slice_count].label = label;
        slices[slice_count].value = value;
        slices[slice_count].span.begin = lab_begin;
        slices[slice_count].span.end = val_end;
        slices[slice_count].label_span.begin = lab_begin;
        slices[slice_count].label_span.end = lab_end;
        slices[slice_count].value_span.begin = val_begin;
        slices[slice_count].value_span.end = val_end;
        slice_count++;

        p.pos = stmt_end;
    }

    if (slice_count == 0) { pie_free_slices(slices, slice_count); mmd_pie_free(pie); return mmd_chart_fail(&p, MMD_SYNTAX, p.len, p.len, "no slices"); }

    pie->slices = slices;
    pie->slice_count = slice_count;
    *out = pie;
    return MMD_OK;
}

void mmd_pie_free(MmdPie *pie) {
    if (!pie) return;
    for (size_t i = 0; i < pie->slice_count; i++) free((void*)pie->slices[i].label);
    free((void*)pie->slices);
    mmd_chart_free_meta(&pie->meta);
    free(pie);
}
