#include "mermaid_parser.h"
#include "mermaid_chart_common.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

void mmd_packet_free(MmdPacketDiagram *d);

static int is_sp(char c) { return c == ' ' || c == 9; }
static size_t line_end_at(const MmdChartParser *p, size_t at) { return mmd_chart_line_end_at(p, at); }
static void skip_spaces(MmdChartParser *p) { while (p->pos < p->len && is_sp(p->s[p->pos])) p->pos++; }
static size_t skip_comment(const MmdChartParser *p, size_t at) { if (at + 1 < p->len && p->s[at] == '%' && p->s[at + 1] == '%') { while (at < p->len && p->s[at] != 10 && p->s[at] != 13) at++; } return at; }
static int directive_comment(const MmdChartParser *p, size_t at) { return at + 2 < p->len && p->s[at] == '%' && p->s[at + 1] == '%' && p->s[at + 2] == '{'; }
static MmdStatus fail(MmdChartParser *p, MmdStatus st, size_t b, size_t e, const char *m) { return mmd_chart_fail(p, st, b, e, m); }
static MmdStatus skip_blank(MmdChartParser *p) { while (p->pos < p->len) { skip_spaces(p); if (p->pos + 1 < p->len && p->s[p->pos] == '%' && p->s[p->pos + 1] == '%') { if (directive_comment(p, p->pos)) return fail(p, MMD_UNSUPPORTED, p->pos, line_end_at(p, p->pos), "unsupported directive"); p->pos = skip_comment(p, p->pos); } if (p->pos >= p->len) break; if (p->s[p->pos] == 10 || p->s[p->pos] == 13) { mmd_chart_skip_line(p); continue; } break; } return MMD_OK; }
static MmdStatus parse_u32(const MmdChartParser *p, size_t b, size_t e, uint32_t *out) { if (b >= e) return MMD_SYNTAX; uint64_t v = 0; for (; b < e; b++) { char c = p->s[b]; if (c < '0' || c > '9') return MMD_SYNTAX; uint32_t d = (uint32_t)(c - '0'); if (v > (UINT32_MAX - d) / 10) return MMD_LIMIT; v = v * 10 + d; } *out = (uint32_t)v; return MMD_OK; }
static MmdStatus parse_u32_checked(MmdChartParser *p, size_t b, size_t e, uint32_t *out) { MmdStatus st = parse_u32(p, b, e, out); if (st != MMD_OK) return fail(p, st, b, e, "invalid bit number"); return MMD_OK; }
static char *copy_label(const MmdChartParser *p, size_t b, size_t e) { size_t n = e - b; char *o = (char *)malloc(n + 1); if (!o) return NULL; size_t j = 0; for (size_t i = b; i < e; i++) { char c = p->s[i]; if (c == 92 && i + 1 < e) { char d = p->s[i + 1]; if (d == '"' || d == 92) { o[j++] = d; i++; continue; } } o[j++] = c; } o[j] = 0; return o; }
static int is_space_char(char c) { return c == ' ' || c == 9; }
static size_t skip_eol(const MmdChartParser *p, size_t at) { if (at < p->len && p->s[at] == 13) at++; if (at < p->len && p->s[at] == 10) at++; return at; }
static int is_dashes_line(const MmdChartParser *p, size_t ls, size_t le) { if (le - ls < 3) return 0; if (p->s[ls] != '-' || p->s[ls + 1] != '-' || p->s[ls + 2] != '-') return 0; for (size_t i = ls + 3; i < le; i++) if (!is_space_char(p->s[i])) return 0; return 1; }
static MmdStatus extract_config(MmdChartParser *p, MmdPacketDiagram *d, size_t limit) {
    size_t start = 0;
    if (p->len >= 3 && (unsigned char)p->s[0] == 0xEF && (unsigned char)p->s[1] == 0xBB && (unsigned char)p->s[2] == 0xBF) start = 3;
    while (start < limit) {
        while (start < limit && (p->s[start] == 10 || p->s[start] == 13 || is_space_char(p->s[start]))) start++;
        if (start + 1 < limit && p->s[start] == '%' && p->s[start + 1] == '%') {
            if (directive_comment(p, start)) return fail(p, MMD_UNSUPPORTED, start, line_end_at(p, start), "unsupported directive");
            start = skip_comment(p, start);
            continue;
        }
        break;
    }
    if (start + 2 >= limit || p->s[start] != '-' || p->s[start + 1] != '-' || p->s[start + 2] != '-') return MMD_OK;
    size_t first_end = mmd_chart_line_end_at(p, start);
    size_t q = start + 3;
    while (q < first_end && is_space_char(p->s[q])) q++;
    if (q != first_end) return MMD_OK;
    size_t content_begin = skip_eol(p, first_end);
    size_t front_end = limit;
    size_t cur = content_begin;
    while (cur < limit) {
        size_t ls = cur;
        size_t le = mmd_chart_line_end_at(p, ls);
        if (is_dashes_line(p, ls, le)) { front_end = ls; break; }
        cur = skip_eol(p, le);
    }
    if (front_end >= limit) return MMD_OK;
    cur = content_begin;
    while (cur < front_end) {
        size_t ls = cur;
        size_t le = mmd_chart_line_end_at(p, ls);
        size_t j = ls;
        while (j < le && is_space_char(p->s[j])) j++;
        if (j + 6 < le && p->s[j] == 'c' && p->s[j + 1] == 'o' && p->s[j + 2] == 'n' && p->s[j + 3] == 'f' && p->s[j + 4] == 'i' && p->s[j + 5] == 'g' && p->s[j + 6] == ':') {
            size_t after = j + 7;
            while (after < le && is_space_char(p->s[after])) after++;
            if (after == le) {
                size_t block_end = le;
                size_t k = skip_eol(p, le);
                while (k < front_end) {
                    size_t kls = k;
                    size_t kle = mmd_chart_line_end_at(p, kls);
                    size_t kj = kls;
                    while (kj < kle && is_space_char(p->s[kj])) kj++;
                    if (kj == kle) { block_end = kle; k = skip_eol(p, kle); continue; }
                    if (kj == kls) break;
                    block_end = kle;
                    k = skip_eol(p, kle);
                }
                size_t n = block_end - ls;
                char *cfg = (char *)malloc(n + 1);
                if (!cfg) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
                memcpy(cfg, p->s + ls, n);
                cfg[n] = 0;
                d->config_yaml = cfg;
                d->config_span.begin = ls;
                d->config_span.end = block_end;
                return MMD_OK;
            }
        }
        cur = skip_eol(p, le);
    }
    return MMD_OK;
}

static MmdStatus parse_header(MmdChartParser *p) { size_t at = p->pos; if (mmd_chart_starts_with_at(p, at, "packet-beta")) at += 11; else if (mmd_chart_starts_with_at(p, at, "packet")) at += 6; else return fail(p, MMD_SYNTAX, p->pos, line_end_at(p, p->pos), "bad packet header"); p->pos = at; skip_spaces(p); if (p->pos + 1 < p->len && p->s[p->pos] == '%' && p->s[p->pos + 1] == '%') { if (directive_comment(p, p->pos)) return fail(p, MMD_UNSUPPORTED, p->pos, line_end_at(p, p->pos), "unsupported directive"); p->pos = skip_comment(p, p->pos); } skip_spaces(p); if (p->pos < p->len && p->s[p->pos] != 10 && p->s[p->pos] != 13) return fail(p, MMD_SYNTAX, p->pos, line_end_at(p, p->pos), "extra header text"); mmd_chart_skip_line(p); return MMD_OK; }

MmdStatus mmd_packet_parse(const char *utf8, size_t length, size_t header_pos, MmdPacketDiagram **out, MmdDiagnostic *diag) {
    if (!out) return MMD_INVALID_ARGUMENT;
    *out = NULL;
    MmdPacketDiagram *d = (MmdPacketDiagram *)malloc(sizeof(*d));
    if (!d) { if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; }
    memset(d, 0, sizeof(*d));
    MmdChartParser p;
    mmd_chart_parser_init(&p, utf8, length, diag);
    p.pos = header_pos;
    MmdStatus st = parse_header(&p);
    if (st != MMD_OK) { mmd_packet_free(d); return st; }
    st = extract_config(&p, d, header_pos);
    if (st != MMD_OK) { mmd_packet_free(d); return st; }
    st = mmd_chart_parse_meta_lines(&p, &d->meta);
    if (st != MMD_OK) { mmd_packet_free(d); return st; }
    MmdPacketField *fields = NULL;
    size_t cap = 0, n = 0;
    uint32_t next = 0;
    while (p.pos < p.len) {
        st = skip_blank(&p);
        if (st != MMD_OK) { mmd_packet_free(d); return st; }
        if (p.pos >= p.len) break;
        st = mmd_chart_parse_meta_lines(&p, &d->meta);
        if (st != MMD_OK) { mmd_packet_free(d); return st; }
        if (p.pos >= p.len) break;
        size_t ls = p.pos;
        size_t line = line_end_at(&p, p.pos);
        if (line == ls) { mmd_chart_skip_line(&p); continue; }
        size_t at = p.pos;
        int rel = 0;
        if (p.s[at] == '+') { rel = 1; at++; while (at < line && is_sp(p.s[at])) at++; }
        size_t d1 = at;
        while (at < line && p.s[at] >= '0' && p.s[at] <= '9') at++;
        if (d1 == at) { mmd_packet_free(d); return fail(&p, MMD_SYNTAX, ls, line, "missing bit spec"); }
        uint32_t a = 0, b = 0;
        int had_dash = 0;
        st = parse_u32_checked(&p, d1, at, &a);
        if (st != MMD_OK) { mmd_packet_free(d); return st; }
        if (rel) {
            if (a == 0) { mmd_packet_free(d); return fail(&p, MMD_SYNTAX, ls, line, "zero relative width"); }
            b = 0;
        } else {
            size_t dash_at = at;
            while (dash_at < line && is_sp(p.s[dash_at])) dash_at++;
            if (dash_at < line && p.s[dash_at] == '-') {
                had_dash = 1;
                at = dash_at + 1;
                while (at < line && is_sp(p.s[at])) at++;
                size_t d2 = at;
                while (at < line && p.s[at] >= '0' && p.s[at] <= '9') at++;
                if (d2 == at) { mmd_packet_free(d); return fail(&p, MMD_SYNTAX, d2, line, "missing end bit"); }
                st = parse_u32_checked(&p, d2, at, &b);
                if (st != MMD_OK) { mmd_packet_free(d); return st; }
                if (b < a) { mmd_packet_free(d); return fail(&p, MMD_SYNTAX, d1, at, "reversed bit range"); }
            } else {
                b = a;
            }
        }
        size_t spec_end = at;
        while (at < line && is_sp(p.s[at])) at++;
        if (at >= line || p.s[at] != ':') { mmd_packet_free(d); return fail(&p, MMD_SYNTAX, at, line, "missing colon"); }
        at++;
        while (at < line && is_sp(p.s[at])) at++;
        if (at >= line || p.s[at] != '"') { mmd_packet_free(d); return fail(&p, MMD_SYNTAX, at, line, "missing quoted label"); }
        size_t quote = at;
        size_t q = quote + 1;
        while (q < line) {
            if (p.s[q] == 92 && q + 1 < line) q += 2;
            else if (p.s[q] == '"') break;
            else q++;
        }
        if (q >= line) { mmd_packet_free(d); return fail(&p, MMD_SYNTAX, quote, line, "unclosed label"); }
        size_t label_end = q + 1;
        at = label_end;
        while (at < line && is_sp(p.s[at])) at++;
        if (at + 1 < line && p.s[at] == '%' && p.s[at + 1] == '%') {
            if (directive_comment(&p, at)) { d->fields = fields; d->field_count = n; mmd_packet_free(d); return fail(&p, MMD_UNSUPPORTED, ls, line, "unsupported directive"); }
            at = skip_comment(&p, at);
        }
        while (at < line && is_sp(p.s[at])) at++;
        if (at < line) { mmd_packet_free(d); return fail(&p, MMD_SYNTAX, at, line, "extra field text"); }
        uint32_t start = 0, end = 0;
        if (rel) {
            if (a > UINT32_MAX - next) { mmd_packet_free(d); return fail(&p, MMD_LIMIT, ls, line, "packet bit limit"); }
            start = next;
            end = next + a - 1;
        } else {
            start = a;
            end = b;
            if (end > UINT32_MAX - 1) { mmd_packet_free(d); return fail(&p, MMD_LIMIT, ls, line, "packet bit limit"); }
            if (start != next) { mmd_packet_free(d); return fail(&p, MMD_SYNTAX, ls, line, "bit gap or overlap"); }
        }
        if (n >= MMD_MAX_PACKET_FIELDS) { mmd_packet_free(d); return fail(&p, MMD_LIMIT, ls, line, "too many packet fields"); }
        if (n == cap) {
            cap = cap ? cap * 2 : 8;
            if (cap > MMD_MAX_PACKET_FIELDS) cap = MMD_MAX_PACKET_FIELDS;
            MmdPacketField *tmp = (MmdPacketField *)realloc(fields, cap * sizeof(*tmp));
            if (!tmp) { d->fields = fields; d->field_count = n; mmd_packet_free(d); return fail(&p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
            fields = tmp;
            d->fields = fields;
        }
        char *label = copy_label(&p, quote + 1, q);
        if (!label) { d->fields = fields; d->field_count = n; mmd_packet_free(d); return fail(&p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        fields[n].spec = rel ? MMD_PACKET_SPEC_RELATIVE : (had_dash ? MMD_PACKET_SPEC_ABSOLUTE : MMD_PACKET_SPEC_SINGLE);
        fields[n].start_bit = start;
        fields[n].end_bit = end;
        fields[n].bit_count = end - start + 1;
        fields[n].label = label;
        fields[n].span.begin = ls;
        fields[n].span.end = label_end;
        fields[n].spec_span.begin = ls;
        fields[n].spec_span.end = spec_end;
        fields[n].label_span.begin = quote;
        fields[n].label_span.end = label_end;
        n++;
        d->field_count = n;
        next = end + 1;
        p.pos = line;
        mmd_chart_skip_line(&p);
    }
    if (n == 0) { mmd_packet_free(d); return fail(&p, MMD_SYNTAX, header_pos, line_end_at(&p, header_pos), "empty packet"); }
    d->fields = fields;
    d->field_count = n;
    d->total_bits = next;
    *out = d;
    return MMD_OK;
}

void mmd_packet_free(MmdPacketDiagram *d) {
    if (!d) return;
    for (size_t i = 0; i < d->field_count; i++) free((void *)d->fields[i].label);
    free((void *)d->fields);
    if (d->config_yaml) free((void *)d->config_yaml);
    mmd_chart_free_meta(&d->meta);
    free(d);
}
