/* uc_review_fix_part12 */
/* uc_review_fix_part10b */
/* uc_review_fix_part10a */
/* uc_review_fix_part9c */
/* uc_review_fix_part9b */
/* uc_review_fix_part9a */
#include "mermaid_parser.h"
#include "mermaid_chart_common.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

typedef struct {
    const char *s;
    size_t len;
    size_t pos;
    MmdDiagnostic *diag;
    MmdUsecaseNode *nodes;
    size_t node_count, node_cap;
    MmdUsecaseBoundary *boundaries;
    size_t boundary_count, boundary_cap;
    MmdUsecaseRelation *relations;
    size_t relation_count, relation_cap;
    MmdUsecaseNote *notes;
    size_t note_count, note_cap;
    MmdUsecaseStyleRecord *styles;
    size_t style_count, style_cap;
    MmdUsecaseMetadataRecord *metadata;
    size_t metadata_count, metadata_cap;
    MmdUsecaseStatement *statements;
    size_t statement_count, statement_cap;
    size_t current_boundary;
    size_t current_boundary_begin;
    int failed;
} UsecaseParser;

static int uc_reserve(void **pp, size_t *cap, size_t need, size_t elem_size) {
    if (*cap >= need) return 1;
    if (elem_size == 0 || need > SIZE_MAX / elem_size) return 0;
    size_t newcap = *cap ? *cap : 8;
    while (newcap < need) {
        if (newcap > SIZE_MAX / 2) {
            newcap = need;
            break;
        }
        newcap *= 2;
    }
    if (newcap < need) newcap = need;
    if (newcap > SIZE_MAX / elem_size) newcap = need;
    if (newcap > SIZE_MAX / elem_size) return 0;
    void *np = realloc(*pp, newcap * elem_size);
    if (!np) return 0;
    *pp = np;
    *cap = newcap;
    return 1;
}

#define UC_RESERVE(arr, cap, need) uc_reserve((void **)&(arr), &(cap), (need), sizeof *(arr))

static MmdStatus uc_fail(UsecaseParser *p, MmdStatus status, size_t begin, size_t end, const char *message) {
    p->failed = 1;
    if (p->diag) {
        p->diag->span.begin = begin;
        p->diag->span.end = end;
        p->diag->message = message;
    }
    return status;
}

static MmdStatus uc_add_statement(UsecaseParser *p, MmdUsecaseStatementKind kind, MmdSpan span, size_t record_index, size_t record_count) {
    if (p->statement_count >= MMD_MAX_USECASE_STATEMENTS) return uc_fail(p, MMD_LIMIT, span.begin, span.end, "too many usecase statements");
    if (!UC_RESERVE(p->statements, p->statement_cap, p->statement_count + 1)) return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    MmdUsecaseStatement *st = &p->statements[p->statement_count];
    memset(st, 0, sizeof *st);
    st->kind = kind;
    st->span = span;
    st->record_index = record_index;
    st->record_count = record_count;
    p->statement_count++;
    return MMD_OK;
}

static MmdStatus uc_add_node(UsecaseParser *p, MmdUsecaseNodeKind kind, const char *id, MmdSpan id_span, const char *label, MmdLabelFormat label_format, MmdSpan label_span, MmdUsecaseShape shape, MmdUsecaseActorKind actor_kind, int business, const char *stereotype, MmdSpan stereotype_span, size_t boundary, int is_explicit, const char *json, MmdSpan json_span, MmdSpan first_span, MmdSpan span, size_t *out_index) {
    if (p->node_count >= MMD_MAX_USECASE_NODES) return uc_fail(p, MMD_LIMIT, span.begin, span.end, "too many usecase nodes");
    if (!UC_RESERVE(p->nodes, p->node_cap, p->node_count + 1)) return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    MmdUsecaseNode *n = &p->nodes[p->node_count];
    memset(n, 0, sizeof *n);
    n->id = id;
    n->id_span = id_span;
    n->label = label;
    n->label_format = label_format;
    n->label_span = label_span;
    n->kind = kind;
    n->shape = shape;
    n->actor_kind = actor_kind;
    n->business = business;
    n->stereotype = stereotype;
    n->stereotype_span = stereotype_span;
    n->boundary = boundary;
    n->is_explicit = is_explicit;
    n->json = json;
    n->json_span = json_span;
    n->first_span = first_span;
    n->span = span;
    if (out_index) *out_index = p->node_count;
    p->node_count++;
    return MMD_OK;
}

static MmdStatus uc_add_boundary(UsecaseParser *p, const char *id, MmdSpan id_span, const char *title, MmdLabelFormat title_format, MmdSpan title_span, MmdUsecaseBoundaryKind kind, MmdSpan span, size_t *out_index) {
    if (p->boundary_count >= MMD_MAX_USECASE_BOUNDARIES) return uc_fail(p, MMD_LIMIT, span.begin, span.end, "too many usecase boundaries");
    if (!UC_RESERVE(p->boundaries, p->boundary_cap, p->boundary_count + 1)) return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    MmdUsecaseBoundary *b = &p->boundaries[p->boundary_count];
    memset(b, 0, sizeof *b);
    b->id = id;
    b->id_span = id_span;
    b->title = title;
    b->title_format = title_format;
    b->title_span = title_span;
    b->kind = kind;
    b->span = span;
    if (out_index) *out_index = p->boundary_count;
    p->boundary_count++;
    return MMD_OK;
}

static char *uc_copy_range(const UsecaseParser *p, size_t begin, size_t end) {
    if (begin > end || end > p->len) return NULL;
    size_t n = end - begin;
    char *out = (char *)malloc(n + 1);
    if (!out) return NULL;
    if (n) memcpy(out, p->s + begin, n);
    out[n] = '\0';
    return out;
}

static char *uc_copy_unquoted_range(const UsecaseParser *p, size_t begin, size_t end) {
    if (begin < end && p->s[begin] == '"' && p->s[end - 1] == '"' && end - begin >= 2)
        return uc_copy_range(p, begin + 1, end - 1);
    return uc_copy_range(p, begin, end);
}

static int uc_is_space(char c) { return c == ' ' || c == '\t'; }

static size_t uc_line_end_at(const UsecaseParser *p, size_t at) {
    while (at < p->len && p->s[at] != '\n' && p->s[at] != '\r') at++;
    return at;
}

static void uc_skip_spaces(UsecaseParser *p) {
    while (p->pos < p->len && uc_is_space(p->s[p->pos])) p->pos++;
}

static void uc_skip_line(UsecaseParser *p) {
    while (p->pos < p->len && p->s[p->pos] != '\n' && p->s[p->pos] != '\r') p->pos++;
}

static int uc_starts_with_at(const UsecaseParser *p, size_t at, const char *lit) {
    size_t i = 0;
    while (lit[i] && at + i < p->len && p->s[at + i] == lit[i]) i++;
    return lit[i] == '\0';
}

static int uc_is_id_char(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

static void uc_free_attributes(MmdAttribute *attrs, size_t count) {
    if (!attrs) return;
    for (size_t i = 0; i < count; ++i) {
        free((void *)(uintptr_t)attrs[i].key);
        free((void *)(uintptr_t)attrs[i].value);
    }
    free(attrs);
}

static MmdStatus uc_add_relation(UsecaseParser *p, const MmdUsecaseRelation *init, size_t *out_index) {
    if (p->relation_count >= MMD_MAX_USECASE_RELATIONS) {
        free((void *)(uintptr_t)init->id);
        free((void *)(uintptr_t)init->label);
        return uc_fail(p, MMD_LIMIT, init->span.begin, init->span.end, "too many usecase relations");
    }
    if (!UC_RESERVE(p->relations, p->relation_cap, p->relation_count + 1)) {
        free((void *)(uintptr_t)init->id);
        free((void *)(uintptr_t)init->label);
        return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    }
    MmdUsecaseRelation *r = &p->relations[p->relation_count];
    *r = *init;
    if (out_index) *out_index = p->relation_count;
    p->relation_count++;
    return MMD_OK;
}

static MmdStatus uc_add_note(UsecaseParser *p, const MmdUsecaseNote *init, size_t *out_index) {
    if (p->note_count >= MMD_MAX_USECASE_NOTES) {
        free((void *)(uintptr_t)init->label);
        return uc_fail(p, MMD_LIMIT, init->span.begin, init->span.end, "too many usecase notes");
    }
    if (!UC_RESERVE(p->notes, p->note_cap, p->note_count + 1)) {
        free((void *)(uintptr_t)init->label);
        return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    }
    MmdUsecaseNote *n = &p->notes[p->note_count];
    *n = *init;
    if (out_index) *out_index = p->note_count;
    p->note_count++;
    return MMD_OK;
}

static MmdStatus uc_add_style(UsecaseParser *p, const MmdUsecaseStyleRecord *init, size_t *out_index) {
    if (p->style_count >= MMD_MAX_USECASE_STYLE_RECORDS) {
        free((void *)(uintptr_t)init->target_name);
        free((void *)(uintptr_t)init->class_name);
        uc_free_attributes((MmdAttribute *)(uintptr_t)init->properties, init->property_count);
        return uc_fail(p, MMD_LIMIT, init->span.begin, init->span.end, "too many usecase style records");
    }
    if (!UC_RESERVE(p->styles, p->style_cap, p->style_count + 1)) {
        free((void *)(uintptr_t)init->target_name);
        free((void *)(uintptr_t)init->class_name);
        uc_free_attributes((MmdAttribute *)(uintptr_t)init->properties, init->property_count);
        return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    }
    MmdUsecaseStyleRecord *r = &p->styles[p->style_count];
    *r = *init;
    if (out_index) *out_index = p->style_count;
    p->style_count++;
    return MMD_OK;
}

static MmdStatus uc_add_metadata(UsecaseParser *p, const MmdUsecaseMetadataRecord *init, size_t *out_index) {
    if (p->metadata_count >= MMD_MAX_USECASE_METADATA) {
        free((void *)(uintptr_t)init->target_name);
        uc_free_attributes((MmdAttribute *)(uintptr_t)init->attributes, init->attribute_count);
        return uc_fail(p, MMD_LIMIT, init->span.begin, init->span.end, "too many usecase metadata records");
    }
    if (!UC_RESERVE(p->metadata, p->metadata_cap, p->metadata_count + 1)) {
        free((void *)(uintptr_t)init->target_name);
        uc_free_attributes((MmdAttribute *)(uintptr_t)init->attributes, init->attribute_count);
        return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    }
    MmdUsecaseMetadataRecord *r = &p->metadata[p->metadata_count];
    *r = *init;
    if (out_index) *out_index = p->metadata_count;
    p->metadata_count++;
    return MMD_OK;
}

static int uc_utf8_decode(const char *s, size_t len, size_t *pos, unsigned *cp) {
    size_t i = *pos;
    if (i >= len) return 0;
    unsigned char c = (unsigned char)s[i];
    if (c < 0x80) { *cp = c; *pos = i + 1; return 1; }
    if ((c & 0xE0) == 0xC0) {
        if (i + 1 >= len || (s[i + 1] & 0xC0) != 0x80) return 0;
        *cp = ((c & 0x1F) << 6) | (s[i + 1] & 0x3F);
        *pos = i + 2;
        return 2;
    }
    if ((c & 0xF0) == 0xE0) {
        if (i + 2 >= len || (s[i + 1] & 0xC0) != 0x80 || (s[i + 2] & 0xC0) != 0x80) return 0;
        *cp = ((c & 0x0F) << 12) | ((s[i + 1] & 0x3F) << 6) | (s[i + 2] & 0x3F);
        *pos = i + 3;
        return 3;
    }
    if ((c & 0xF8) == 0xF0) {
        if (i + 3 >= len || (s[i + 1] & 0xC0) != 0x80 || (s[i + 2] & 0xC0) != 0x80 || (s[i + 3] & 0xC0) != 0x80) return 0;
        *cp = ((c & 0x07) << 18) | ((s[i + 1] & 0x3F) << 12) | ((s[i + 2] & 0x3F) << 6) | (s[i + 3] & 0x3F);
        *pos = i + 4;
        return 4;
    }
    return 0;
}

static char *uc_convert_refs(const char *raw) {
    if (!raw) return NULL;
    size_t n = strlen(raw);
    char *out = (char *)malloc(n + 1);
    if (!out) return NULL;
    size_t i = 0, j = 0;
    while (i < n) {
        if (raw[i] == '#') {
            if (i + 5 < n && memcmp(raw + i, "#quot;", 6) == 0) { out[j++] = '"'; i += 6; continue; }
            if (i + 4 < n && memcmp(raw + i, "#39;", 5) == 0) { out[j++] = '\''; i += 5; continue; }
            if (i + 4 < n && memcmp(raw + i, "#40;", 5) == 0) { out[j++] = '('; i += 5; continue; }
            if (i + 4 < n && memcmp(raw + i, "#41;", 5) == 0) { out[j++] = ')'; i += 5; continue; }
            if (i + 4 < n && memcmp(raw + i, "#91;", 5) == 0) { out[j++] = '['; i += 5; continue; }
            if (i + 4 < n && memcmp(raw + i, "#93;", 5) == 0) { out[j++] = ']'; i += 5; continue; }
            if (i + 4 < n && memcmp(raw + i, "#96;", 5) == 0) { out[j++] = '`'; i += 5; continue; }
        }
        out[j++] = raw[i++];
    }
    out[j] = '\0';
    return out;
}

static char *uc_generate_id(const char *label) {
    if (!label) return NULL;
    size_t n = strlen(label);
    char *out = (char *)malloc(n + 1);
    if (!out) return NULL;
    size_t i = 0, j = 0;
    while (i < n) {
        unsigned cp = 0;
        size_t adv = uc_utf8_decode(label, n, &i, &cp);
        if (!adv) { free(out); return NULL; }
        if (cp < 128) {
            char c = (char)cp;
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') out[j++] = c;
            else out[j++] = '_';
        } else {
            out[j++] = '_';
        }
    }
    if (j == 0) { free(out); return NULL; }
    out[j] = '\0';
    return out;
}

static int uc_plain_label_has_reserved(const UsecaseParser *p, size_t b, size_t e) {
    const char *n[] = {"-->", "<--", "..>", "--|>", "%%"};
    for (size_t i = 0; i < 5; ++i) {
        size_t l = strlen(n[i]);
        if (e < b + l) continue;
        for (size_t j = b; j + l <= e; ++j) if (memcmp(p->s + j, n[i], l) == 0) return 1;
    }
    return 0;
}

static MmdStatus uc_parse_label(UsecaseParser *p, size_t begin, size_t end, char **out, MmdLabelFormat *fmt, MmdSpan *span) {
    if (begin > end || end > p->len) return uc_fail(p, MMD_SYNTAX, begin, end, "invalid label");
    size_t b = begin, e = end;
    while (b < e && uc_is_space(p->s[b])) b++;
    while (e > b && uc_is_space(p->s[e - 1])) e--;
    size_t ib = b, ie = e;
    if (b < e && p->s[b] == '"') {
        size_t qi = b + 1;
        while (qi < e && p->s[qi] != '"') qi++;
        if (qi >= e) return uc_fail(p, MMD_SYNTAX, begin, end, "unclosed quoted label");
        size_t after = qi + 1;
        while (after < e && uc_is_space(p->s[after])) after++;
        if (after != e) return uc_fail(p, MMD_SYNTAX, begin, end, "invalid quoted label");
        ib = b + 1; ie = qi;
        if (ie - ib >= 2 && p->s[ib] == '`' && p->s[ie - 1] == '`') {
            ib++; ie--;
            *fmt = MMD_LABEL_MARKDOWN;
        } else {
            *fmt = MMD_LABEL_QUOTED;
            for (size_t k = ib; k < ie; k++) {
                if (p->s[k] == 10 || p->s[k] == 13) return uc_fail(p, MMD_SYNTAX, begin, end, "quoted label cannot contain line break");
            }
        }
    } else if (b < e && p->s[b] == '`') {
        size_t qi = b + 1;
        while (qi < e && p->s[qi] != '`') qi++;
        if (qi >= e) return uc_fail(p, MMD_SYNTAX, begin, end, "unclosed markdown label");
        size_t after = qi + 1;
        while (after < e && uc_is_space(p->s[after])) after++;
        if (after != e) return uc_fail(p, MMD_SYNTAX, begin, end, "invalid markdown label");
        ib = b + 1; ie = qi;
        *fmt = MMD_LABEL_MARKDOWN;
    } else {
        *fmt = MMD_LABEL_PLAIN;
        for (size_t k = b; k < e; k++) {
            if (p->s[k] == 10 || p->s[k] == 13 || p->s[k] == '"' || p->s[k] == '`') return uc_fail(p, MMD_SYNTAX, begin, end, "plain label cannot contain line break or quote");
        }
        if (uc_plain_label_has_reserved(p, b, e)) return uc_fail(p, MMD_SYNTAX, begin, end, "plain label contains reserved symbol");
    }
    char *raw = uc_copy_range(p, ib, ie);
    if (!raw) return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    if (strlen(raw) > MMD_MAX_LABEL_BYTES) { free(raw); return uc_fail(p, MMD_LIMIT, begin, end, "label too long"); }
    char *disp = uc_convert_refs(raw);
    free(raw);
    if (!disp) return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    if (strlen(disp) > MMD_MAX_LABEL_BYTES) { free(disp); return uc_fail(p, MMD_LIMIT, begin, end, "label too long"); }
    *out = disp;
    if (span) { span->begin = ib; span->end = ie; }
    return MMD_OK;
}
static MmdStatus uc_scan_quoted(UsecaseParser *p, size_t start, size_t *end) {
    if (start >= p->len || p->s[start] != '"') return uc_fail(p, MMD_SYNTAX, start, start, "expected quoted string");
    size_t i = start + 1;
    while (i < p->len) {
        if (p->s[i] == '"') { *end = i + 1; return MMD_OK; }
        i++;
    }
    return uc_fail(p, MMD_SYNTAX, start, p->len, "unclosed quoted string");
}

static MmdStatus uc_parse_id(UsecaseParser *p, size_t *out_begin, size_t *out_end) {
    uc_skip_spaces(p);
    size_t b = p->pos;
    if (b >= p->len || !uc_is_id_char(p->s[b])) return uc_fail(p, MMD_SYNTAX, b, b, "expected identifier");
    while (p->pos < p->len && uc_is_id_char(p->s[p->pos])) p->pos++;
    if (p->pos - b > MMD_MAX_ID_BYTES) return uc_fail(p, MMD_LIMIT, b, p->pos, "identifier too long");
    if (out_begin) *out_begin = b;
    if (out_end) *out_end = p->pos;
    return MMD_OK;
}

static int uc_hex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
static int uc_digit(char c) { return c >= '0' && c <= '9'; }
static void uc_json_skip_ws(UsecaseParser *p, size_t *pos) { while (*pos < p->len && (p->s[*pos] == ' ' || p->s[*pos] == 9 || p->s[*pos] == 10 || p->s[*pos] == 13)) (*pos)++; }
static MmdStatus uc_json_parse_string(UsecaseParser *p, size_t *pos) { if (*pos >= p->len || p->s[*pos] != '"') return uc_fail(p, MMD_SYNTAX, *pos, *pos, "invalid JSON string"); size_t i = *pos + 1; while (i < p->len) { unsigned char c = (unsigned char)p->s[i]; if (c == '"') { *pos = i + 1; return MMD_OK; } if (c == '\\') { i++; if (i >= p->len) break; char e = p->s[i]; if (e == '"' || e == '\\' || e == '/' || e == 'b' || e == 'f' || e == 'n' || e == 'r' || e == 't') { i++; continue; } if (e == 'u') { if (i + 4 >= p->len) return uc_fail(p, MMD_SYNTAX, *pos, p->len, "invalid JSON escape"); if (!uc_hex(p->s[i + 1]) || !uc_hex(p->s[i + 2]) || !uc_hex(p->s[i + 3]) || !uc_hex(p->s[i + 4])) return uc_fail(p, MMD_SYNTAX, *pos, p->len, "invalid JSON escape"); i += 5; continue; } return uc_fail(p, MMD_SYNTAX, *pos, p->len, "invalid JSON escape"); } if (c < 0x20) return uc_fail(p, MMD_SYNTAX, *pos, p->len, "invalid JSON string"); i++; } return uc_fail(p, MMD_SYNTAX, *pos, p->len, "unclosed JSON string"); }

static MmdStatus uc_json_parse_number(UsecaseParser *p, size_t *pos) {
    size_t i = *pos;
    if (i < p->len && p->s[i] == '-') i++;
    if (i >= p->len || !uc_digit(p->s[i])) return uc_fail(p, MMD_SYNTAX, *pos, p->len, "invalid JSON number");
    if (p->s[i] == '0') {
        i++;
    } else {
        while (i < p->len && uc_digit(p->s[i])) i++;
    }
    if (i < p->len && p->s[i] == '.') {
        i++;
        if (i >= p->len || !uc_digit(p->s[i])) return uc_fail(p, MMD_SYNTAX, *pos, p->len, "invalid JSON number");
        while (i < p->len && uc_digit(p->s[i])) i++;
    }
    if (i < p->len && (p->s[i] == 'e' || p->s[i] == 'E')) {
        i++;
        if (i < p->len && (p->s[i] == '+' || p->s[i] == '-')) i++;
        if (i >= p->len || !uc_digit(p->s[i])) return uc_fail(p, MMD_SYNTAX, *pos, p->len, "invalid JSON number");
        while (i < p->len && uc_digit(p->s[i])) i++;
    }
    *pos = i;
    return MMD_OK;
}

static MmdStatus uc_json_parse_value(UsecaseParser *p, size_t *pos, unsigned depth);

static MmdStatus uc_json_parse_object(UsecaseParser *p, size_t *pos, unsigned depth) {
    if (*pos >= p->len || p->s[*pos] != '{') return uc_fail(p, MMD_SYNTAX, *pos, *pos, "invalid JSON object");
    (*pos)++;
    uc_json_skip_ws(p, pos);
    if (*pos < p->len && p->s[*pos] == '}') { (*pos)++; return MMD_OK; }
    while (*pos < p->len) {
        MmdStatus st = uc_json_parse_string(p, pos);
        if (st != MMD_OK) return st;
        uc_json_skip_ws(p, pos);
        if (*pos >= p->len || p->s[*pos] != ':') return uc_fail(p, MMD_SYNTAX, *pos, *pos, "invalid JSON object");
        (*pos)++;
        uc_json_skip_ws(p, pos);
        st = uc_json_parse_value(p, pos, depth);
        if (st != MMD_OK) return st;
        uc_json_skip_ws(p, pos);
        if (*pos < p->len && p->s[*pos] == ',') { (*pos)++; uc_json_skip_ws(p, pos); continue; }
        if (*pos < p->len && p->s[*pos] == '}') { (*pos)++; return MMD_OK; }
        return uc_fail(p, MMD_SYNTAX, *pos, p->len, "invalid JSON object");
    }
    return uc_fail(p, MMD_SYNTAX, *pos, p->len, "unclosed JSON object");
}

static MmdStatus uc_json_parse_array(UsecaseParser *p, size_t *pos, unsigned depth) {
    if (*pos >= p->len || p->s[*pos] != '[') return uc_fail(p, MMD_SYNTAX, *pos, *pos, "invalid JSON array");
    (*pos)++;
    uc_json_skip_ws(p, pos);
    if (*pos < p->len && p->s[*pos] == ']') { (*pos)++; return MMD_OK; }
    while (*pos < p->len) {
        MmdStatus st = uc_json_parse_value(p, pos, depth);
        if (st != MMD_OK) return st;
        uc_json_skip_ws(p, pos);
        if (*pos < p->len && p->s[*pos] == ',') { (*pos)++; uc_json_skip_ws(p, pos); continue; }
        if (*pos < p->len && p->s[*pos] == ']') { (*pos)++; return MMD_OK; }
        return uc_fail(p, MMD_SYNTAX, *pos, p->len, "invalid JSON array");
    }
    return uc_fail(p, MMD_SYNTAX, *pos, p->len, "unclosed JSON array");
}

static MmdStatus uc_json_parse_value(UsecaseParser *p, size_t *pos, unsigned depth) {
    if (depth > MMD_MAX_NESTING_DEPTH) return uc_fail(p, MMD_LIMIT, *pos, *pos, "JSON nesting too deep");
    if (*pos >= p->len) return uc_fail(p, MMD_SYNTAX, *pos, *pos, "invalid JSON value");
    char c = p->s[*pos];
    if (c == '"') return uc_json_parse_string(p, pos);
    if (c == '{') return uc_json_parse_object(p, pos, depth + 1);
    if (c == '[') return uc_json_parse_array(p, pos, depth + 1);
    if (c == 't') {
        if (*pos + 4 <= p->len && memcmp(p->s + *pos, "true", 4) == 0) { *pos += 4; return MMD_OK; }
        return uc_fail(p, MMD_SYNTAX, *pos, p->len, "invalid JSON value");
    }
    if (c == 'f') {
        if (*pos + 5 <= p->len && memcmp(p->s + *pos, "false", 5) == 0) { *pos += 5; return MMD_OK; }
        return uc_fail(p, MMD_SYNTAX, *pos, p->len, "invalid JSON value");
    }
    if (c == 'n') {
        if (*pos + 4 <= p->len && memcmp(p->s + *pos, "null", 4) == 0) { *pos += 4; return MMD_OK; }
        return uc_fail(p, MMD_SYNTAX, *pos, p->len, "invalid JSON value");
    }
    if (c == '-' || uc_digit(c)) return uc_json_parse_number(p, pos);
    return uc_fail(p, MMD_SYNTAX, *pos, *pos, "invalid JSON value");
}

static MmdStatus uc_json_validate(UsecaseParser *p, size_t begin, size_t end) {
    if (begin > end) return uc_fail(p, MMD_SYNTAX, begin, end, "invalid JSON range");
    UsecaseParser q = *p;
    q.len = end;
    size_t pos = begin;
    uc_json_skip_ws(&q, &pos);
    if (pos >= end || q.s[pos] != '{') return uc_fail(p, MMD_SYNTAX, pos < end ? pos : begin, pos < end ? pos : end, "invalid JSON root");
    MmdStatus st = uc_json_parse_object(&q, &pos, 1);
    if (st != MMD_OK) { p->failed = 1; return st; }
    uc_json_skip_ws(&q, &pos);
    if (pos != end) return uc_fail(p, MMD_SYNTAX, pos, end, "trailing JSON content");
    return MMD_OK;
}
static char *uc_copy_css_value(const UsecaseParser *p, size_t begin, size_t end) {
    if (begin > end || end > p->len) return NULL;
    char *out = (char *)malloc(end - begin + 1);
    if (!out) return NULL;
    size_t i = begin, j = 0;
    while (i < end) {
        if (p->s[i] == 92 && i + 1 < end && p->s[i + 1] == ',') {
            out[j++] = ',';
            i += 2;
        } else {
            out[j++] = p->s[i++];
        }
    }
    out[j] = 0;
    return out;
}

static int uc_is_blank_char(char c);
static MmdStatus uc_parse_css_raw(UsecaseParser *p, size_t begin, size_t end, MmdAttribute **out_attrs, size_t *out_count);
static MmdStatus uc_parse_css(UsecaseParser *p, size_t begin, size_t end, MmdAttribute **out_attrs, size_t *out_count) {
    if (begin >= end) return uc_fail(p, MMD_SYNTAX, begin, end, "empty CSS declaration");
    for (size_t i = begin; i < end; ++i) {
        if (p->s[i] == ';') return uc_fail(p, MMD_SYNTAX, i, i + 1, "semicolon not allowed in CSS");
        if (p->s[i] == '%' && i + 1 < end && p->s[i + 1] == '%') return uc_fail(p, MMD_SYNTAX, i, i + 2, "comment not allowed in CSS");
    }
    MmdAttribute *attrs = NULL;
    size_t count = 0;
    MmdStatus st = uc_parse_css_raw(p, begin, end, &attrs, &count);
    if (st != MMD_OK) return st;
    if (count == 0) return uc_fail(p, MMD_SYNTAX, begin, end, "empty CSS declaration");
    *out_attrs = attrs;
    *out_count = count;
    return MMD_OK;
}

static MmdStatus uc_parse_css_raw(UsecaseParser *p, size_t begin, size_t end, MmdAttribute **out_attrs, size_t *out_count) {
    MmdAttribute *attrs = NULL;
    size_t count = 0, cap = 0;
    size_t i = begin;
    while (i < end) {
        while (i < end && uc_is_blank_char(p->s[i])) i++;
        if (i >= end) break;
        size_t kb = i;
        while (i < end && p->s[i] != ':' && p->s[i] != ',' && p->s[i] != ';') i++;
        if (i >= end || p->s[i] != ':') { uc_free_attributes(attrs, count); return uc_fail(p, MMD_SYNTAX, kb, i < end ? i : end, NULL); }
        size_t ke = i;
        while (ke > kb && uc_is_space(p->s[ke - 1])) ke--;
        while (kb < ke && uc_is_space(p->s[kb])) kb++;
        if (kb == ke) { uc_free_attributes(attrs, count); return uc_fail(p, MMD_SYNTAX, kb, ke, NULL); }
        i++;
        size_t vb = i;
        while (i < end) {
            if (p->s[i] == 92) {
                if (i + 1 >= end) break;
                i += 2;
                continue;
            }
            if (p->s[i] == ',' || p->s[i] == ';') break;
            if (p->s[i] == '%' && i + 1 < end && p->s[i + 1] == '%') break;
            i++;
        }
        size_t ve = i;
        while (ve > vb && uc_is_space(p->s[ve - 1])) ve--;
        while (vb < ve && uc_is_space(p->s[vb])) vb++;
        if (vb == ve) { uc_free_attributes(attrs, count); return uc_fail(p, MMD_SYNTAX, vb, ve, NULL); }
        if (i < end && p->s[i] == ';') { uc_free_attributes(attrs, count); return uc_fail(p, MMD_SYNTAX, i, i + 1, NULL); }
        if (i < end && p->s[i] != ',') { uc_free_attributes(attrs, count); return uc_fail(p, MMD_SYNTAX, i, i + 1, NULL); }
        char *key = uc_copy_range(p, kb, ke);
        char *val = uc_copy_css_value(p, vb, ve);
        if (!key || !val) { free(key); free(val); uc_free_attributes(attrs, count); return uc_fail(p, MMD_NO_MEMORY, 0, 0, NULL); }
        if (!UC_RESERVE(attrs, cap, count + 1)) { free(key); free(val); uc_free_attributes(attrs, count); return uc_fail(p, MMD_NO_MEMORY, 0, 0, NULL); }
        attrs[count].key = key;
        attrs[count].value = val;
        attrs[count].kind = MMD_ATTR_STRING;
        attrs[count].quoted = 0;
        attrs[count].span.begin = kb;
        attrs[count].span.end = ve;
        count++;
        if (i < end && p->s[i] == ',') i++;
    }
    *out_attrs = attrs;
    *out_count = count;
    return MMD_OK;
}

static size_t uc_find_brace_end(const UsecaseParser *p, size_t start) {
    if (start + 1 >= p->len || p->s[start] != '@' || p->s[start + 1] != '{') return p->len;
    size_t i = start + 2;
    int inq = 0;
    while (i < p->len) {
        char c = p->s[i];
        if (inq) { if (c == '"') inq = 0; }
        else { if (c == '"') inq = 1; else if (c == '}') return i; }
        i++;
    }
    return p->len;
}

static int uc_is_blank_char(char c) { return c == 9 || c == 10 || c == 13 || c == 32; }

static MmdStatus uc_parse_metadata_block(UsecaseParser *p, size_t begin, size_t end, MmdAttribute **out_attrs, size_t *out_count) {
    MmdAttribute *attrs = NULL;
    size_t count = 0, cap = 0;
    size_t i = begin;
    while (i < end) {
        while (i < end && uc_is_blank_char(p->s[i])) i++;
        if (i >= end) break;
        size_t kb = i;
        while (i < end && uc_is_id_char(p->s[i])) i++;
        size_t ke = i;
        if (kb == ke) { uc_free_attributes(attrs, count); return uc_fail(p, MMD_SYNTAX, kb, ke, "invalid metadata key"); }
        while (i < end && uc_is_blank_char(p->s[i])) i++;
        if (i >= end || p->s[i] != ':') { uc_free_attributes(attrs, count); return uc_fail(p, MMD_SYNTAX, kb, i < end ? i : end, "invalid metadata key"); }
        i++;
        while (i < end && uc_is_blank_char(p->s[i])) i++;
        char *val = NULL;
        MmdAttributeKind kind = MMD_ATTR_NAME;
        int quoted = 0;
        size_t vb = i, ve = i;
        if (i < end && p->s[i] == '"') {
            size_t qe = 0;
            MmdStatus st = uc_scan_quoted(p, i, &qe);
            if (st != MMD_OK) { uc_free_attributes(attrs, count); return st; }
            val = uc_copy_range(p, i + 1, qe - 1);
            kind = MMD_ATTR_STRING;
            quoted = 1;
            vb = i + 1;
            ve = qe - 1;
            i = qe;
        } else {
            vb = i;
            while (i < end && p->s[i] != ',' && p->s[i] != '}' && p->s[i] != 10 && p->s[i] != 13) i++;
            ve = i;
            while (ve > vb && uc_is_blank_char(p->s[ve - 1])) ve--;
            while (vb < ve && uc_is_blank_char(p->s[vb])) vb++;
            if (vb == ve) { uc_free_attributes(attrs, count); return uc_fail(p, MMD_SYNTAX, vb, ve, "invalid metadata value"); }
            val = uc_copy_range(p, vb, ve);
            if (ve - vb == 4 && memcmp(p->s + vb, "true", 4) == 0) kind = MMD_ATTR_BOOL;
            else if (ve - vb == 5 && memcmp(p->s + vb, "false", 5) == 0) kind = MMD_ATTR_BOOL;
        }
        if (!val) { uc_free_attributes(attrs, count); return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        char *key = uc_copy_range(p, kb, ke);
        if (!key) { free(val); uc_free_attributes(attrs, count); return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        for (size_t k = 0; k < count; ++k) {
            if (strcmp(attrs[k].key, key) == 0) { free(key); free(val); uc_free_attributes(attrs, count); return uc_fail(p, MMD_SYNTAX, kb, ke, "duplicate metadata key"); }
        }
        if (!UC_RESERVE(attrs, cap, count + 1)) { free(key); free(val); uc_free_attributes(attrs, count); return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        attrs[count].key = key;
        attrs[count].value = val;
        attrs[count].kind = kind;
        attrs[count].quoted = quoted;
        attrs[count].span.begin = kb;
        attrs[count].span.end = ve;
        count++;
        while (i < end && uc_is_blank_char(p->s[i])) i++;
        if (i < end && p->s[i] == ',') i++;
        else if (i < end) { uc_free_attributes(attrs, count); return uc_fail(p, MMD_SYNTAX, i, i + 1, "invalid metadata separator"); }
    }
    *out_attrs = attrs;
    *out_count = count;
    return MMD_OK;
}

static MmdStatus uc_parse_suffixes(UsecaseParser *p, MmdAttribute **attrs, size_t *attr_count, char **stereotype, MmdSpan *stereotype_span, char **class_name, MmdSpan *class_span) {
    MmdAttribute *ma = NULL;
    size_t mc = 0;
    char *st = NULL;
    char *cn = NULL;
    if (attrs) *attrs = NULL;
    if (attr_count) *attr_count = 0;
    if (stereotype) *stereotype = NULL;
    if (class_name) *class_name = NULL;
    uc_skip_spaces(p);
    if (p->pos < p->len && p->s[p->pos] == '@' && p->pos + 1 < p->len && p->s[p->pos + 1] == '{') {
        size_t close = uc_find_brace_end(p, p->pos);
        if (close >= p->len) return uc_fail(p, MMD_SYNTAX, p->pos, p->len, "unclosed metadata");
        MmdStatus mst = uc_parse_metadata_block(p, p->pos + 2, close, &ma, &mc);
        if (mst != MMD_OK) return mst;
        p->pos = close + 1;
    }
    uc_skip_spaces(p);
    if (p->pos + 1 < p->len && p->s[p->pos] == '<' && p->s[p->pos + 1] == '<') {
        size_t start = p->pos;
        size_t i = start + 2;
        while (i + 1 < p->len && !(p->s[i] == '>' && p->s[i + 1] == '>')) i++;
        if (i + 1 >= p->len) { uc_free_attributes(ma, mc); return uc_fail(p, MMD_SYNTAX, start, p->len, "unclosed stereotype"); }
        st = uc_copy_range(p, start + 2, i);
        if (!st) { uc_free_attributes(ma, mc); return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        if (stereotype_span) { stereotype_span->begin = start + 2; stereotype_span->end = i; }
        p->pos = i + 2;
    }
    uc_skip_spaces(p);
    if (p->pos + 2 < p->len && p->s[p->pos] == ':' && p->s[p->pos + 1] == ':' && p->s[p->pos + 2] == ':') {
        p->pos += 3;
        size_t b = 0, e = 0;
        MmdStatus cst = uc_parse_id(p, &b, &e);
        if (cst != MMD_OK) { uc_free_attributes(ma, mc); free(st); return cst; }
        cn = uc_copy_range(p, b, e);
        if (!cn) { uc_free_attributes(ma, mc); free(st); return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        if (class_span) { class_span->begin = b; class_span->end = e; }
        p->pos = e;
    }
    if (attrs) *attrs = ma;
    else uc_free_attributes(ma, mc);
    if (attr_count) *attr_count = mc;
    if (stereotype) *stereotype = st;
    else free(st);
    if (class_name) *class_name = cn;
    else free(cn);
    return MMD_OK;
}

typedef struct {
    UsecaseParser *p;
    const char **left_names;
    size_t left_cap;
    const char **right_names;
    size_t right_cap;
    const char **note_names;
    size_t note_cap;
} UsecaseCtx;

static int uc_reserve_ptr(void **pp, size_t *cap, size_t need) {
    return uc_reserve(pp, cap, need, sizeof(char *));
}

static MmdStatus uc_add_relation_named(UsecaseCtx *c, const MmdUsecaseRelation *init, const char *left_name, const char *right_name, size_t *out_index) {
    size_t idx = c->p->relation_count;
    size_t need = idx + 1;
    if (!uc_reserve_ptr((void **)&c->left_names, &c->left_cap, need) ||
        !uc_reserve_ptr((void **)&c->right_names, &c->right_cap, need)) {
        free((void *)(uintptr_t)left_name);
        free((void *)(uintptr_t)right_name);
        free((void *)(uintptr_t)init->id); /* uc_review_fix_part12 */
        free((void *)(uintptr_t)init->label); /* uc_review_fix_part12 */
        return uc_fail(c->p, MMD_NO_MEMORY, 0, 0, "out of memory");
    }
    MmdStatus st = uc_add_relation(c->p, init, out_index);
    if (st != MMD_OK) {
        free((void *)(uintptr_t)left_name);
        free((void *)(uintptr_t)right_name);
        return st;
    }
    c->left_names[idx] = left_name;
    c->right_names[idx] = right_name;
    return MMD_OK;
}

static MmdStatus uc_add_note_named(UsecaseCtx *c, const MmdUsecaseNote *init, const char *target_name, size_t *out_index) {
    size_t idx = c->p->note_count;
    size_t need = idx + 1;
    if (!uc_reserve_ptr((void **)&c->note_names, &c->note_cap, need)) {
        free((void *)(uintptr_t)target_name);
        free((void *)(uintptr_t)init->label); /* uc_review_fix_part12 */
        return uc_fail(c->p, MMD_NO_MEMORY, 0, 0, "out of memory");
    }
    MmdStatus st = uc_add_note(c->p, init, out_index);
    if (st != MMD_OK) {
        free((void *)(uintptr_t)target_name);
        return st;
    }
    c->note_names[idx] = target_name;
    return MMD_OK;
}

static size_t uc_find_node_by_name(const UsecaseParser *p, const char *name) {
    if (!name) return SIZE_MAX;
    for (size_t i = 0; i < p->node_count; ++i) {
        if (p->nodes[i].id && strcmp(p->nodes[i].id, name) == 0) return i;
    }
    return SIZE_MAX;
}

static size_t uc_find_boundary_by_name(const UsecaseParser *p, const char *name) {
    if (!name) return SIZE_MAX;
    for (size_t i = 0; i < p->boundary_count; ++i) {
        if (p->boundaries[i].id && strcmp(p->boundaries[i].id, name) == 0) return i;
    }
    return SIZE_MAX;
}

static size_t uc_find_relation_by_id(const UsecaseParser *p, const char *id) {
    if (!id) return SIZE_MAX;
    for (size_t i = 0; i < p->relation_count; ++i) {
        if (p->relations[i].id && strcmp(p->relations[i].id, id) == 0) return i;
    }
    return SIZE_MAX;
}

static char *uc_copy_string(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s);
    char *out = (char *)malloc(n + 1);
    if (!out) return NULL;
    memcpy(out, s, n + 1);
    return out;
}

static MmdStatus uc_add_boundary_member(UsecaseParser *p, size_t boundary_index, size_t node_index) {
    if (boundary_index >= p->boundary_count || node_index >= p->node_count) {
        return uc_fail(p, MMD_SYNTAX, 0, 0, "invalid boundary member");
    }
    MmdUsecaseBoundary *b = &p->boundaries[boundary_index];
    MmdUsecaseNode *n = &p->nodes[node_index];
    if (n->boundary != SIZE_MAX && n->boundary != boundary_index) {
        return uc_fail(p, MMD_SYNTAX, n->span.begin, n->span.end, "node belongs to another boundary");
    }
    for (size_t i = 0; i < b->member_count; ++i) {
        if (b->members[i] == node_index) {
            n->boundary = boundary_index;
            return MMD_OK;
        }
    }
    size_t *nm = (size_t *)realloc((void *)b->members, (b->member_count + 1) * sizeof(size_t));
    if (!nm) return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    b->members = nm;
    nm[b->member_count++] = node_index;
    n->boundary = boundary_index;
    return MMD_OK;
}

static const MmdAttribute *uc_find_attr(const MmdAttribute *attrs, size_t count, const char *key) {
    if (!attrs || !key) return NULL;
    for (size_t i = 0; i < count; ++i) {
        if (attrs[i].key && strcmp(attrs[i].key, key) == 0) return &attrs[i];
    }
    return NULL;
}

static int uc_attr_is_name(const MmdAttribute *a) {
    return a && (a->kind == MMD_ATTR_NAME || a->kind == MMD_ATTR_STRING);
}

static int uc_attr_is_bool(const MmdAttribute *a) {
    return a && a->kind == MMD_ATTR_BOOL;
}

static MmdStatus uc_apply_node_metadata(UsecaseParser *p, size_t node_index, const MmdAttribute *attrs, size_t count, MmdSpan span) {
    if (node_index >= p->node_count) return uc_fail(p, MMD_SYNTAX, span.begin, span.end, "invalid metadata target");
    MmdUsecaseNode *n = &p->nodes[node_index];
    for (size_t i = 0; i < count; ++i) {
        const MmdAttribute *a = &attrs[i];
        if (!a->key || !a->value) return uc_fail(p, MMD_SYNTAX, span.begin, span.end, "invalid metadata attribute");
        if (strcmp(a->key, "type") == 0) {
            if (!uc_attr_is_name(a)) return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "invalid metadata type value");
            if (n->kind != MMD_USECASE_NODE_ACTOR) return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "type is only valid for actors");
            if (strcmp(a->value, "normal") == 0) n->actor_kind = MMD_USECASE_ACTOR_NORMAL;
            else if (strcmp(a->value, "hollow") == 0) n->actor_kind = MMD_USECASE_ACTOR_HOLLOW;
            else if (strcmp(a->value, "awesome") == 0) n->actor_kind = MMD_USECASE_ACTOR_AWESOME;
            else return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "invalid actor type");
            if (n->icon && strcmp(a->value, "normal") != 0) return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "icon conflicts with actor type");
            n->type_span = a->span;
        } else if (strcmp(a->key, "icon") == 0) {
            if (!uc_attr_is_name(a)) return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "invalid metadata icon value");
            if (n->kind != MMD_USECASE_NODE_ACTOR) return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "icon is only valid for actors");
            if (n->type_span.begin != 0 && n->actor_kind != MMD_USECASE_ACTOR_NORMAL) return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "icon conflicts with actor type");
            char *copy = uc_copy_string(a->value);
            if (!copy) return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
            free((void *)(uintptr_t)n->icon);
            n->icon = copy;
            n->icon_span = a->span;
        } else if (strcmp(a->key, "business") == 0) {
            if (!uc_attr_is_bool(a)) return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "invalid metadata business value");
            if (n->kind == MMD_USECASE_NODE_JSON) return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "business is not valid for JSON nodes");
            int val = strcmp(a->value, "true") == 0;
            if (!val && strcmp(a->value, "false") != 0) return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "invalid metadata business value");
            n->business = val;
            n->business_span = a->span;
        } else {
            return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "unknown metadata key");
        }
    }
    if (n->icon) n->actor_kind = MMD_USECASE_ACTOR_ICON;
    return MMD_OK;
}

static MmdStatus uc_apply_boundary_metadata(UsecaseParser *p, size_t boundary_index, const MmdAttribute *attrs, size_t count, MmdSpan span) {
    if (boundary_index >= p->boundary_count) return uc_fail(p, MMD_SYNTAX, span.begin, span.end, "invalid metadata target");
    MmdUsecaseBoundary *b = &p->boundaries[boundary_index];
    for (size_t i = 0; i < count; ++i) {
        const MmdAttribute *a = &attrs[i];
        if (!a->key || !a->value) return uc_fail(p, MMD_SYNTAX, span.begin, span.end, "invalid metadata attribute");
        if (strcmp(a->key, "type") == 0) {
            if (!uc_attr_is_name(a)) return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "invalid boundary type value");
            if (strcmp(a->value, "package") == 0) b->kind = MMD_USECASE_BOUNDARY_PACKAGE;
            else if (strcmp(a->value, "rect") == 0) b->kind = MMD_USECASE_BOUNDARY_RECT;
            else return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "invalid boundary type");
            b->type_span = a->span;
        } else {
            return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "unknown metadata key");
        }
    }
    return MMD_OK;
}

static MmdStatus uc_apply_relation_metadata(UsecaseParser *p, size_t relation_index, const MmdAttribute *attrs, size_t count, MmdSpan span) {
    if (relation_index >= p->relation_count) return uc_fail(p, MMD_SYNTAX, span.begin, span.end, "invalid metadata target");
    MmdUsecaseRelation *r = &p->relations[relation_index];
    for (size_t i = 0; i < count; ++i) {
        const MmdAttribute *a = &attrs[i];
        if (!a->key || !a->value) return uc_fail(p, MMD_SYNTAX, span.begin, span.end, "invalid metadata attribute");
        if (strcmp(a->key, "animate") == 0) {
            if (!uc_attr_is_bool(a)) return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "invalid animate value");
            if (strcmp(a->value, "true") == 0) r->animation_enabled = 1;
            else if (strcmp(a->value, "false") == 0) r->animation_enabled = 0;
            else return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "invalid animate value");
            r->animation_span = a->span;
        } else if (strcmp(a->key, "animation") == 0) {
            if (!uc_attr_is_name(a)) return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "invalid animation value");
            if (strcmp(a->value, "fast") == 0) {
                r->animation_speed = MMD_USECASE_ANIMATION_FAST;
                r->animation_enabled = 1;
            } else if (strcmp(a->value, "slow") == 0) {
                r->animation_speed = MMD_USECASE_ANIMATION_SLOW;
                r->animation_enabled = 1;
            } else {
                return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "invalid animation speed");
            }
            r->animation_span = a->span;
        } else {
            return uc_fail(p, MMD_SYNTAX, a->span.begin, a->span.end, "unknown metadata key");
        }
    }
    return MMD_OK;
}

void mmd_usecase_free(MmdUsecaseDiagram *usecase) {
    if (!usecase) return;
    free((void *)(uintptr_t)usecase->meta.title);
    free((void *)(uintptr_t)usecase->meta.acc_title);
    free((void *)(uintptr_t)usecase->meta.acc_descr);
    free((void *)(uintptr_t)usecase->meta.frontmatter);
    for (size_t i = 0; i < usecase->node_count; ++i) {
        const MmdUsecaseNode *n = &usecase->nodes[i];
        free((void *)(uintptr_t)n->id);
        free((void *)(uintptr_t)n->label);
        free((void *)(uintptr_t)n->stereotype);
        free((void *)(uintptr_t)n->icon);
        free((void *)(uintptr_t)n->json);
    }
    free((void *)(uintptr_t)usecase->nodes);
    for (size_t i = 0; i < usecase->boundary_count; ++i) {
        const MmdUsecaseBoundary *b = &usecase->boundaries[i];
        free((void *)(uintptr_t)b->id);
        free((void *)(uintptr_t)b->title);
        free((void *)(uintptr_t)b->members);
    }
    free((void *)(uintptr_t)usecase->boundaries);
    for (size_t i = 0; i < usecase->relation_count; ++i) {
        const MmdUsecaseRelation *r = &usecase->relations[i];
        free((void *)(uintptr_t)r->id);
        free((void *)(uintptr_t)r->label);
    }
    free((void *)(uintptr_t)usecase->relations);
    for (size_t i = 0; i < usecase->note_count; ++i) {
        free((void *)(uintptr_t)usecase->notes[i].label);
    }
    free((void *)(uintptr_t)usecase->notes);
    for (size_t i = 0; i < usecase->style_count; ++i) {
        const MmdUsecaseStyleRecord *s = &usecase->styles[i];
        free((void *)(uintptr_t)s->target_name);
        free((void *)(uintptr_t)s->class_name);
        uc_free_attributes((MmdAttribute *)(uintptr_t)s->properties, s->property_count);
    }
    free((void *)(uintptr_t)usecase->styles);
    for (size_t i = 0; i < usecase->metadata_count; ++i) {
        const MmdUsecaseMetadataRecord *m = &usecase->metadata[i];
        free((void *)(uintptr_t)m->target_name);
        uc_free_attributes((MmdAttribute *)(uintptr_t)m->attributes, m->attribute_count);
    }
    free((void *)(uintptr_t)usecase->metadata);
    free((void *)(uintptr_t)usecase->statements);
    free(usecase);
}

static int uc_exact_at(const UsecaseParser *p, size_t at, const char *lit) {
    if (!uc_starts_with_at(p, at, lit)) return 0;
    size_t n = strlen(lit);
    if (at + n < p->len && uc_is_id_char(p->s[at + n])) return 0;
    return 1;
}

static MmdStatus uc_skip_newline(UsecaseParser *p) {
    if (p->pos < p->len && p->s[p->pos] == 13) p->pos++;
    if (p->pos < p->len && p->s[p->pos] == 10) p->pos++;
    return MMD_OK;
}

static size_t uc_find_block_end(const UsecaseParser *p, size_t start) {
    if (start >= p->len || p->s[start] != '{') return p->len;
    size_t i = start + 1;
    int depth = 1;
    int inq = 0;
    while (i < p->len) {
        char c = p->s[i];
        if (inq) {
            if (c == '"') inq = 0;
        } else {
            if (c == '"') inq = 1;
            else if (c == '{') depth++;
            else if (c == '}') {
                depth--;
                if (depth == 0) return i;
            }
        }
        i++;
    }
    return p->len;
}

static MmdStatus uc_parse_direction(UsecaseParser *p, MmdUsecaseDiagram *uc, MmdSpan stmt_span) {
    if (!uc_exact_at(p, p->pos, "direction")) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid direction");
    p->pos += 9;
    uc_skip_spaces(p);
    size_t b = p->pos;
    if (b >= p->len) return uc_fail(p, MMD_SYNTAX, b, b, "missing direction");
    size_t e = b;
    while (e < p->len && uc_is_id_char(p->s[e])) e++;
    if (e == b) return uc_fail(p, MMD_SYNTAX, b, b, "invalid direction");
    MmdDirection d;
    if (e - b == 2) {
        if (memcmp(p->s + b, "TB", 2) == 0) d = MMD_TB;
        else if (memcmp(p->s + b, "BT", 2) == 0) d = MMD_BT;
        else if (memcmp(p->s + b, "LR", 2) == 0) d = MMD_LR;
        else if (memcmp(p->s + b, "RL", 2) == 0) d = MMD_RL;
        else if (memcmp(p->s + b, "TD", 2) == 0) d = MMD_TB;
        else return uc_fail(p, MMD_SYNTAX, b, e, "invalid direction");
    } else {
        return uc_fail(p, MMD_SYNTAX, b, e, "invalid direction");
    }
    uc->direction = d;
    uc->direction_span.begin = b;
    uc->direction_span.end = e;
    p->pos = e;
    return uc_add_statement(p, MMD_USECASE_STATEMENT_DIRECTION, stmt_span, SIZE_MAX, 0);
}

static MmdStatus uc_parse_acc_title(UsecaseParser *p, MmdUsecaseDiagram *uc, MmdSpan stmt_span) {
    if (!uc_exact_at(p, p->pos, "accTitle")) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid accTitle");
    p->pos += 8;
    uc_skip_spaces(p);
    if (p->pos >= p->len || p->s[p->pos] != ':') return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "missing accTitle colon");
    p->pos++;
    uc_skip_spaces(p);
    size_t line_end = uc_line_end_at(p, p->pos);
    char *label = NULL;
    MmdLabelFormat fmt = MMD_LABEL_PLAIN;
    MmdSpan span;
    span.begin = 0; span.end = 0;
    MmdStatus st = uc_parse_label(p, p->pos, line_end, &label, &fmt, &span);
    if (st != MMD_OK) return st;
    if (!label) return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    free((void *)uc->meta.acc_title);
    uc->meta.acc_title = label;
    uc->meta.acc_title_span = span;
    p->pos = uc_line_end_at(p, p->pos);
    return uc_add_statement(p, MMD_USECASE_STATEMENT_ACC_TITLE, stmt_span, SIZE_MAX, 0);
}

static MmdStatus uc_parse_acc_descr(UsecaseParser *p, MmdUsecaseDiagram *uc, MmdSpan stmt_span) {
    if (!uc_exact_at(p, p->pos, "accDescr")) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid accDescr");
    p->pos += 8;
    uc_skip_spaces(p);
    if (p->pos >= p->len) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "missing accDescr");
    char *label = NULL;
    MmdSpan span;
    span.begin = 0; span.end = 0;
    if (p->s[p->pos] == '{') {
        size_t close = uc_find_block_end(p, p->pos);
        if (close >= p->len) return uc_fail(p, MMD_SYNTAX, p->pos, p->len, "unclosed accDescr block");
        label = uc_copy_range(p, p->pos + 1, close);
        span.begin = p->pos + 1;
        span.end = close;
        p->pos = close + 1;
    } else {
        if (p->s[p->pos] != ':') return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "missing accDescr colon");
        p->pos++;
        uc_skip_spaces(p);
        size_t line_end = uc_line_end_at(p, p->pos);
        MmdLabelFormat fmt = MMD_LABEL_PLAIN;
        MmdStatus st = uc_parse_label(p, p->pos, line_end, &label, &fmt, &span);
        if (st != MMD_OK) return st;
    }
    if (!label) return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    free((void *)uc->meta.acc_descr);
    uc->meta.acc_descr = label;
    uc->meta.acc_descr_span = span;
    p->pos = uc_line_end_at(p, p->pos);
    return uc_add_statement(p, MMD_USECASE_STATEMENT_ACC_DESCR, stmt_span, SIZE_MAX, 0);
}

static size_t uc_find_close(const UsecaseParser *p, size_t open, char close) {
    size_t i = open + 1;
    int inq = 0, inbt = 0;
    while (i < p->len) {
        char c = p->s[i];
        if (inq) { if (c == '"') inq = 0; }
        else if (inbt) { if (c == '`') inbt = 0; }
        else {
            if (c == '"') inq = 1;
            else if (c == '`') inbt = 1;
            else if (c == close) return i;
        }
        i++;
    }
    return p->len;
}

static int uc_name_exists(const UsecaseParser *p, const char *name) {
    if (!name) return 0;
    return uc_find_node_by_name(p, name) != SIZE_MAX ||
           uc_find_boundary_by_name(p, name) != SIZE_MAX ||
           uc_find_relation_by_id(p, name) != SIZE_MAX;
}

static MmdStatus uc_add_class_assignment(UsecaseParser *p, MmdUsecaseTargetKind target_kind, size_t target_index, const char *target_name, MmdSpan target_span, char *class_name, MmdSpan class_span, MmdSpan stmt_span) {
    if (!class_name) return MMD_OK;
    MmdUsecaseStyleRecord init;
    memset(&init, 0, sizeof init);
    init.kind = MMD_USECASE_STYLE_CLASS_ASSIGNMENT;
    init.target_kind = target_kind;
    init.target_index = target_index;
    init.target_name = uc_copy_string(target_name);
    init.target_span = target_span;
    init.class_name = class_name;
    init.class_name_span = class_span;
    init.span = stmt_span;
    if (!init.target_name) { free(class_name); return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    size_t idx = 0;
    MmdStatus st = uc_add_style(p, &init, &idx);
    if (st != MMD_OK) return st;
    return uc_add_statement(p, MMD_USECASE_STATEMENT_CLASS_ASSIGNMENT, stmt_span, idx, 1);
}

static MmdStatus uc_finish_node(UsecaseParser *p, size_t node_idx, const char *id, MmdSpan id_span, MmdAttribute *attrs, size_t attr_count, char *class_name, MmdSpan class_span, MmdSpan stmt_span, MmdUsecaseStatementKind stmt_kind) {
    MmdStatus st = MMD_OK;
    if (attr_count) st = uc_apply_node_metadata(p, node_idx, attrs, attr_count, stmt_span);
    uc_free_attributes(attrs, attr_count);
    if (st != MMD_OK) { free(class_name); return st; }
    if (class_name) {
        st = uc_add_class_assignment(p, MMD_USECASE_TARGET_NODE, node_idx, id, id_span, class_name, class_span, stmt_span);
        if (st != MMD_OK) return st;
    }
    if (p->current_boundary != SIZE_MAX) {
        MmdStatus bst = uc_add_boundary_member(p, p->current_boundary, node_idx);
        if (bst != MMD_OK) return bst;
    }
    return uc_add_statement(p, stmt_kind, stmt_span, node_idx, 1);
}

static MmdStatus uc_parse_actor(UsecaseParser *p, MmdUsecaseDiagram *uc, MmdSpan stmt_span) {
    (void)uc;
    if (!uc_exact_at(p, p->pos, "actor")) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid actor");
    p->pos += 5;
    uc_skip_spaces(p);
    size_t id_b = 0, id_e = 0;
    MmdStatus st = uc_parse_id(p, &id_b, &id_e);
    if (st != MMD_OK) return st;
    MmdSpan id_span = {id_b, id_e};
    char *id = uc_copy_range(p, id_b, id_e);
    if (!id) return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    if (uc_name_exists(p, id)) { free(id); return uc_fail(p, MMD_SYNTAX, id_b, id_e, "duplicate name"); }
    char *label = NULL;
    MmdLabelFormat fmt = MMD_LABEL_PLAIN;
    MmdSpan label_span = {0, 0};
    uc_skip_spaces(p);
    if (p->pos < p->len && p->s[p->pos] == '(') {
        size_t close = uc_find_close(p, p->pos, ')');
        if (close >= p->len) { free(id); return uc_fail(p, MMD_SYNTAX, p->pos, p->len, "unclosed label"); }
        st = uc_parse_label(p, p->pos + 1, close, &label, &fmt, &label_span);
        if (st != MMD_OK) { free(id); return st; }
        p->pos = close + 1;
    } else {
        label = uc_copy_string(id);
        if (!label) { free(id); return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        label_span.begin = id_b;
        label_span.end = id_e;
    }
    MmdAttribute *attrs = NULL;
    size_t attr_count = 0;
    char *stereotype = NULL;
    MmdSpan stereotype_span = {0, 0};
    char *class_name = NULL;
    MmdSpan class_span = {0, 0};
    st = uc_parse_suffixes(p, &attrs, &attr_count, &stereotype, &stereotype_span, &class_name, &class_span);
    if (st != MMD_OK) { free(id); free(label); free(stereotype); free(class_name); uc_free_attributes(attrs, attr_count); return st; }
    size_t stmt_end = p->pos;
    while (stmt_end > stmt_span.begin && (p->s[stmt_end - 1] == 13 || p->s[stmt_end - 1] == 10 || uc_is_space(p->s[stmt_end - 1]))) stmt_end--;
    stmt_span.end = stmt_end;
    size_t node_idx = SIZE_MAX;
    st = uc_add_node(p, MMD_USECASE_NODE_ACTOR, id, id_span, label, fmt, label_span, MMD_USECASE_SHAPE_ELLIPSE, MMD_USECASE_ACTOR_NORMAL, 0, stereotype, stereotype_span, p->current_boundary, 1, NULL, (MmdSpan){0, 0}, id_span, stmt_span, &node_idx);
    if (st != MMD_OK) { free(id); free(label); free(stereotype); free(class_name); uc_free_attributes(attrs, attr_count); return st; }
    return uc_finish_node(p, node_idx, id, id_span, attrs, attr_count, class_name, class_span, stmt_span, MMD_USECASE_STATEMENT_ACTOR);
}

static MmdStatus uc_parse_usecase(UsecaseParser *p, MmdUsecaseDiagram *uc, MmdSpan stmt_span) {
    (void)uc;
    char *id = NULL;
    MmdSpan id_span = {0, 0};
    char *label = NULL;
    MmdLabelFormat fmt = MMD_LABEL_PLAIN;
    MmdSpan label_span = {0, 0};
    MmdUsecaseShape shape = MMD_USECASE_SHAPE_ELLIPSE;
    MmdStatus st;
    if (p->pos < p->len && p->s[p->pos] == '"') {
        size_t qe = 0;
        st = uc_scan_quoted(p, p->pos, &qe);
        if (st != MMD_OK) return st;
        st = uc_parse_label(p, p->pos, qe, &label, &fmt, &label_span);
        if (st != MMD_OK) return st;
        id = uc_generate_id(label);
        if (!id) { free(label); return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        if (id[0] == 0) { free(id); free(label); return uc_fail(p, MMD_SYNTAX, p->pos, qe, "empty generated id"); }
        if (strlen(id) > MMD_MAX_ID_BYTES) { free(id); free(label); return uc_fail(p, MMD_LIMIT, p->pos, qe, "identifier too long"); }
        if (uc_name_exists(p, id)) { free(id); free(label); return uc_fail(p, MMD_SYNTAX, p->pos, qe, "duplicate name"); }
        id_span.begin = p->pos;
        id_span.end = qe;
        p->pos = qe;
    } else {
        size_t id_b = 0, id_e = 0;
        st = uc_parse_id(p, &id_b, &id_e);
        if (st != MMD_OK) return st;
        id = uc_copy_range(p, id_b, id_e);
        if (!id) return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        if (uc_name_exists(p, id)) { free(id); return uc_fail(p, MMD_SYNTAX, id_b, id_e, "duplicate name"); }
        id_span.begin = id_b;
        id_span.end = id_e;
        uc_skip_spaces(p);
        if (p->pos < p->len && (p->s[p->pos] == '(' || p->s[p->pos] == '[')) {
            char close = p->s[p->pos] == '(' ? ')' : ']';
            if (p->s[p->pos] == '[') shape = MMD_USECASE_SHAPE_RECT;
            size_t close_pos = uc_find_close(p, p->pos, close);
            if (close_pos >= p->len) { free(id); return uc_fail(p, MMD_SYNTAX, p->pos, p->len, "unclosed label"); }
            st = uc_parse_label(p, p->pos + 1, close_pos, &label, &fmt, &label_span);
            if (st != MMD_OK) { free(id); return st; }
            p->pos = close_pos + 1;
        } else {
            label = uc_copy_string(id);
            if (!label) { free(id); return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
            label_span = id_span;
        }
    }
    MmdAttribute *attrs = NULL;
    size_t attr_count = 0;
    char *stereotype = NULL;
    MmdSpan stereotype_span = {0, 0};
    char *class_name = NULL;
    MmdSpan class_span = {0, 0};
    st = uc_parse_suffixes(p, &attrs, &attr_count, &stereotype, &stereotype_span, &class_name, &class_span);
    if (st != MMD_OK) { free(id); free(label); free(stereotype); free(class_name); uc_free_attributes(attrs, attr_count); return st; }
    size_t stmt_end = p->pos;
    while (stmt_end > stmt_span.begin && (p->s[stmt_end - 1] == 13 || p->s[stmt_end - 1] == 10 || uc_is_space(p->s[stmt_end - 1]))) stmt_end--;
    stmt_span.end = stmt_end;
    size_t node_idx = SIZE_MAX;
    st = uc_add_node(p, MMD_USECASE_NODE_USECASE, id, id_span, label, fmt, label_span, shape, MMD_USECASE_ACTOR_NORMAL, 0, stereotype, stereotype_span, p->current_boundary, 1, NULL, (MmdSpan){0, 0}, id_span, stmt_span, &node_idx);
    if (st != MMD_OK) { free(id); free(label); free(stereotype); free(class_name); uc_free_attributes(attrs, attr_count); return st; }
    return uc_finish_node(p, node_idx, id, id_span, attrs, attr_count, class_name, class_span, stmt_span, MMD_USECASE_STATEMENT_USECASE);
}

static int uc_at_line_end(const UsecaseParser *p) {
    return p->pos >= p->len || p->s[p->pos] == 10 || p->s[p->pos] == 13;
}

static MmdStatus uc_parse_boundary_start(UsecaseParser *p, MmdUsecaseDiagram *uc, MmdSpan stmt_span) {
    (void)uc;
    if (p->current_boundary != SIZE_MAX) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "nested boundary");
    if (!uc_exact_at(p, p->pos, "systemBoundary")) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid systemBoundary");
    p->pos += 14;
    uc_skip_spaces(p);
    char *id = NULL;
    MmdSpan id_span = {0, 0};
    char *title = NULL;
    MmdLabelFormat title_fmt = MMD_LABEL_PLAIN;
    MmdSpan title_span = {0, 0};
    MmdStatus st;
    if (p->pos < p->len && p->s[p->pos] == '"') {
        size_t qe = 0;
        st = uc_scan_quoted(p, p->pos, &qe);
        if (st != MMD_OK) return st;
        st = uc_parse_label(p, p->pos, qe, &title, &title_fmt, &title_span);
        if (st != MMD_OK) return st;
        p->pos = qe;
        id = uc_generate_id(title);
        if (!id || id[0] == 0) { free(id); free(title); return uc_fail(p, MMD_SYNTAX, title_span.begin, title_span.end, "invalid generated id"); }
    } else {
        size_t ib = 0, ie = 0;
        st = uc_parse_id(p, &ib, &ie);
        if (st != MMD_OK) return st;
        id_span.begin = ib; id_span.end = ie;
        id = uc_copy_range(p, ib, ie);
        if (!id) return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        uc_skip_spaces(p);
        if (p->pos < p->len && (p->s[p->pos] == '[' || p->s[p->pos] == '(')) {
            char close = p->s[p->pos] == '[' ? ']' : ')';
            size_t ce = uc_find_close(p, p->pos, close);
            if (ce >= p->len) { free(id); return uc_fail(p, MMD_SYNTAX, p->pos, p->len, "unclosed label"); }
            st = uc_parse_label(p, p->pos + 1, ce, &title, &title_fmt, &title_span);
            if (st != MMD_OK) { free(id); return st; }
            p->pos = ce + 1;
        } else if (p->pos < p->len && p->s[p->pos] == '"') {
            size_t qe = 0;
            st = uc_scan_quoted(p, p->pos, &qe);
            if (st != MMD_OK) { free(id); return st; }
            st = uc_parse_label(p, p->pos, qe, &title, &title_fmt, &title_span);
            if (st != MMD_OK) { free(id); return st; }
            p->pos = qe;
        } else {
            title = uc_copy_string(id);
            if (!title) { free(id); return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
            title_fmt = MMD_LABEL_PLAIN;
            title_span = id_span;
        }
    }
    if (uc_name_exists(p, id)) { free(id); free(title); return uc_fail(p, MMD_SYNTAX, id_span.begin, id_span.end, "duplicate name"); }
    char *stereotype = NULL;
    MmdSpan stereotype_span = {0, 0};
    char *class_name = NULL;
    MmdSpan class_span = {0, 0};
    MmdAttribute *attrs = NULL;
    size_t attr_count = 0;
    st = uc_parse_suffixes(p, &attrs, &attr_count, &stereotype, &stereotype_span, &class_name, &class_span);
    if (st != MMD_OK) { free(id); free(title); free(stereotype); free(class_name); uc_free_attributes(attrs, attr_count); return st; }
    if (stereotype) {
        free(stereotype);
        free(id);
        free(title);
        free(class_name);
        uc_free_attributes(attrs, attr_count);
        return uc_fail(p, MMD_SYNTAX, stereotype_span.begin, stereotype_span.end, "stereotype not allowed for boundary");
    }
    size_t bidx = SIZE_MAX;
    st = uc_add_boundary(p, id, id_span, title, title_fmt, title_span, MMD_USECASE_BOUNDARY_RECT, stmt_span, &bidx);
    if (st != MMD_OK) { free(id); free(title); free(class_name); uc_free_attributes(attrs, attr_count); return st; }
    if (attr_count) {
        st = uc_apply_boundary_metadata(p, bidx, attrs, attr_count, stmt_span);
        uc_free_attributes(attrs, attr_count);
        if (st != MMD_OK) return st;
    } else {
        uc_free_attributes(attrs, attr_count);
    }
    if (class_name) {
        st = uc_add_class_assignment(p, MMD_USECASE_TARGET_BOUNDARY, bidx, id, id_span, class_name, class_span, stmt_span);
        if (st != MMD_OK) return st;
    }
    st = uc_add_statement(p, MMD_USECASE_STATEMENT_BOUNDARY_START, stmt_span, bidx, 1);
    if (st != MMD_OK) return st;
    p->current_boundary = bidx;
    p->current_boundary_begin = stmt_span.begin;
    return MMD_OK;
}

static MmdStatus uc_parse_boundary_end(UsecaseParser *p, MmdSpan stmt_span) {
    if (p->current_boundary == SIZE_MAX) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "unexpected end");
    if (!uc_exact_at(p, p->pos, "end")) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid end");
    p->pos += 3;
    uc_skip_spaces(p);
    if (!uc_at_line_end(p)) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid end");
    MmdStatus st = uc_add_statement(p, MMD_USECASE_STATEMENT_BOUNDARY_END, stmt_span, p->current_boundary, 1);
    if (st != MMD_OK) return st;
    p->current_boundary = SIZE_MAX;
    return MMD_OK;
}

static size_t uc_dash_count(const UsecaseParser *p, size_t at) {
    size_t n = 0;
    while (at + n < p->len && p->s[at + n] == '-') n++;
    return n;
}

static MmdStatus uc_parse_endpoint(UsecaseParser *p, char **out_name, MmdSpan *out_span) {
    uc_skip_spaces(p);
    if (p->pos >= p->len) return uc_fail(p, MMD_SYNTAX, p->pos, p->len, "missing endpoint");
    if (p->s[p->pos] == '"') {
        size_t start = p->pos, end = 0;
        MmdStatus st = uc_scan_quoted(p, start, &end);
        if (st != MMD_OK) return st;
        char *label = NULL;
        MmdLabelFormat fmt = MMD_LABEL_PLAIN;
        MmdSpan lspan = {0, 0};
        st = uc_parse_label(p, start, end, &label, &fmt, &lspan);
        if (st != MMD_OK) return st;
        char *id = uc_generate_id(label);
        free(label);
        if (!id || id[0] == 0) { free(id); return uc_fail(p, MMD_SYNTAX, start, end, "invalid generated id"); }
        *out_name = id;
        if (out_span) { out_span->begin = start; out_span->end = end; }
        return MMD_OK;
    }
    size_t b = 0, e = 0;
    MmdStatus st = uc_parse_id(p, &b, &e);
    if (st != MMD_OK) return st;
    char *id = uc_copy_range(p, b, e);
    if (!id) return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    *out_name = id;
    if (out_span) { out_span->begin = b; out_span->end = e; }
    return MMD_OK;
}

static MmdStatus uc_parse_optional_edge_id(UsecaseParser *p, char **out_id, MmdSpan *out_span) {
    size_t saved = p->pos;
    int saved_failed = p->failed;
    MmdDiagnostic saved_diag;
    memset(&saved_diag, 0, sizeof saved_diag);
    if (p->diag) saved_diag = *p->diag;
    *out_id = NULL;
    if (out_span) { out_span->begin = 0; out_span->end = 0; }
    uc_skip_spaces(p);
    size_t b = 0, e = 0;
    MmdStatus pst = uc_parse_id(p, &b, &e);
    if (pst == MMD_LIMIT || pst == MMD_NO_MEMORY) return pst;
    if (pst != MMD_OK || p->pos >= p->len || p->s[p->pos] != '@') {
        p->pos = saved;
        p->failed = saved_failed;
        if (p->diag) *p->diag = saved_diag;
        return MMD_OK;
    }
    char *id = uc_copy_range(p, b, e);
    if (!id) return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    p->pos++;
    *out_id = id;
    if (out_span) { out_span->begin = b; out_span->end = e; }
    return MMD_OK;
}
static MmdStatus uc_parse_relation_operator(UsecaseParser *p, MmdUsecaseRelation *init, char **out_label, MmdLabelFormat *out_fmt, MmdSpan *out_label_span) {
    uc_skip_spaces(p);
    size_t tok = p->pos;
    size_t tok_end = tok;
    while (tok_end < p->len && !uc_is_space(p->s[tok_end]) && p->s[tok_end] != 10 && p->s[tok_end] != 13) tok_end++;
    size_t tok_len = tok_end - tok;
    *out_label = NULL;
    *out_fmt = MMD_LABEL_PLAIN;
    if (out_label_span) { out_label_span->begin = 0; out_label_span->end = 0; }
    /* uc_review_fix_part12: validate operator form and dash count */
    if (tok_len == 0) return uc_fail(p, MMD_SYNTAX, tok, tok, "missing relation operator");
    if (tok_len == 3 && memcmp(p->s + tok, "..>", 3) == 0) {
        p->pos = tok_end;
        uc_skip_spaces(p);
        if (p->pos >= p->len || p->s[p->pos] != ':') return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "missing include/extend");
        p->pos++;
        uc_skip_spaces(p);
        size_t b = 0, e = 0;
        MmdStatus st = uc_parse_id(p, &b, &e);
        if (st != MMD_OK) return st;
        if (e - b == 7 && memcmp(p->s + b, "include", 7) == 0) init->kind = MMD_USECASE_RELATION_INCLUDE;
        else if (e - b == 6 && memcmp(p->s + b, "extend", 6) == 0) init->kind = MMD_USECASE_RELATION_EXTEND;
        else return uc_fail(p, MMD_SYNTAX, b, e, "invalid include/extend");
        init->left_marker = MMD_USECASE_MARKER_NONE;
        init->right_marker = MMD_USECASE_MARKER_ARROW;
        init->minlen = 0;
        init->operator_span.begin = tok;
        init->operator_span.end = p->pos;
        return MMD_OK;
    }
    if (tok_len == 4 && memcmp(p->s + tok, "--|>", 4) == 0) {
        p->pos = tok_end;
        init->kind = MMD_USECASE_RELATION_GENERALIZATION;
        init->left_marker = MMD_USECASE_MARKER_NONE;
        init->right_marker = MMD_USECASE_MARKER_GENERALIZATION;
        init->minlen = 1;
        init->operator_span.begin = tok;
        init->operator_span.end = tok_end;
        return MMD_OK;
    }
    /* uc_review_fix_part13 */
    if (tok_len >= 3 && p->s[tok] == '-' && p->s[tok_end - 1] == '>') {
        size_t dashes = 0;
        int ok = 1;
        for (size_t q = tok; q + 1 < tok_end; ++q) {
            if (p->s[q] == '-') dashes++;
            else { ok = 0; break; }
        }
        if (ok && dashes >= 2) {
            p->pos = tok_end;
            init->kind = MMD_USECASE_RELATION_ASSOCIATION;
            init->left_marker = MMD_USECASE_MARKER_NONE;
            init->right_marker = MMD_USECASE_MARKER_ARROW;
            init->minlen = dashes - 1;
            init->operator_span.begin = tok;
            init->operator_span.end = tok_end;
            return MMD_OK;
        }
    }
    if (tok_len >= 3 && p->s[tok] == '<' && p->s[tok_end - 1] == '-') {
        size_t dashes = 0;
        int ok = 1;
        for (size_t q = tok + 1; q < tok_end; ++q) {
            if (p->s[q] == '-') dashes++;
            else { ok = 0; break; }
        }
        if (ok && dashes >= 2) {
            p->pos = tok_end;
            init->kind = MMD_USECASE_RELATION_ASSOCIATION;
            init->left_marker = MMD_USECASE_MARKER_ARROW;
            init->right_marker = MMD_USECASE_MARKER_NONE;
            init->minlen = dashes - 1;
            init->operator_span.begin = tok;
            init->operator_span.end = tok_end;
            return MMD_OK;
        }
    }
    if (tok_len == 3 && memcmp(p->s + tok, "--o", 3) == 0) {
        p->pos = tok_end;
        init->kind = MMD_USECASE_RELATION_ASSOCIATION;
        init->left_marker = MMD_USECASE_MARKER_NONE;
        init->right_marker = MMD_USECASE_MARKER_CIRCLE;
        init->minlen = 1;
        init->operator_span.begin = tok;
        init->operator_span.end = tok_end;
        return MMD_OK;
    }
    if (tok_len == 3 && memcmp(p->s + tok, "o--", 3) == 0) {
        p->pos = tok_end;
        init->kind = MMD_USECASE_RELATION_ASSOCIATION;
        init->left_marker = MMD_USECASE_MARKER_CIRCLE;
        init->right_marker = MMD_USECASE_MARKER_NONE;
        init->minlen = 1;
        init->operator_span.begin = tok;
        init->operator_span.end = tok_end;
        return MMD_OK;
    }
    if (tok_len == 3 && memcmp(p->s + tok, "--x", 3) == 0) {
        p->pos = tok_end;
        init->kind = MMD_USECASE_RELATION_ASSOCIATION;
        init->left_marker = MMD_USECASE_MARKER_NONE;
        init->right_marker = MMD_USECASE_MARKER_CROSS;
        init->minlen = 1;
        init->operator_span.begin = tok;
        init->operator_span.end = tok_end;
        return MMD_OK;
    }
    if (tok_len == 3 && memcmp(p->s + tok, "x--", 3) == 0) {
        p->pos = tok_end;
        init->kind = MMD_USECASE_RELATION_ASSOCIATION;
        init->left_marker = MMD_USECASE_MARKER_CROSS;
        init->right_marker = MMD_USECASE_MARKER_NONE;
        init->minlen = 1;
        init->operator_span.begin = tok;
        init->operator_span.end = tok_end;
        return MMD_OK;
    }
    if (tok_len == 2 && memcmp(p->s + tok, "--", 2) == 0 && tok_end < p->len && uc_is_space(p->s[tok_end])) {
        p->pos = tok_end;
        size_t after = tok_end;
        uc_skip_spaces(p);
        size_t label_b = p->pos;
        if (label_b < p->len && (p->s[label_b] == '"' || p->s[label_b] == '`')) {
            char close = p->s[label_b];
            size_t label_e = label_b + 1;
            while (label_e < p->len && p->s[label_e] != close) label_e++;
            if (label_e >= p->len) return uc_fail(p, MMD_SYNTAX, label_b, p->len, "unclosed relation label");
            label_e++;
            MmdStatus st = uc_parse_label(p, label_b, label_e, out_label, out_fmt, out_label_span);
            if (st != MMD_OK) return st;
            p->pos = label_e;
            uc_skip_spaces(p);
            /* uc_review_fix_part13 */
            size_t op_b = p->pos;
            size_t op_e = op_b;
            while (op_e < p->len && p->s[op_e] == '-') op_e++;
            size_t dash_n = op_e - op_b;
            if (dash_n < 2 || op_e >= p->len || p->s[op_e] != '>') {
                return uc_fail(p, MMD_SYNTAX, op_b, op_e, "invalid labeled relation operator");
            }
            op_e++;
            init->kind = MMD_USECASE_RELATION_ASSOCIATION;
            init->left_marker = MMD_USECASE_MARKER_NONE;
            init->right_marker = MMD_USECASE_MARKER_ARROW;
            init->minlen = dash_n - 1;
            init->operator_span.begin = op_b;
            init->operator_span.end = op_e;
            p->pos = op_e;
            return MMD_OK;
        }
        size_t line_end = uc_line_end_at(p, label_b);
        size_t gt = label_b;
        size_t dash_end = label_b;
        while (gt < line_end) {
            while (gt < line_end && p->s[gt] != '>') gt++;
            if (gt >= line_end) break;
            dash_end = gt;
            while (dash_end > label_b && p->s[dash_end - 1] == '-') dash_end--;
            if (gt - dash_end >= 2) break;
            gt++;
        }
        if (gt < line_end && gt - dash_end >= 2) {
            size_t label_e = dash_end;
            while (label_e > label_b && uc_is_space(p->s[label_e - 1])) label_e--;
            while (label_b < label_e && uc_is_space(p->s[label_b])) label_b++;
            if (label_b == label_e) return uc_fail(p, MMD_SYNTAX, label_b, label_e, "missing relation label");
            MmdStatus st = uc_parse_label(p, label_b, label_e, out_label, out_fmt, out_label_span);
            if (st != MMD_OK) return st;
            p->pos = gt + 1;
            init->kind = MMD_USECASE_RELATION_ASSOCIATION;
            init->left_marker = MMD_USECASE_MARKER_NONE;
            init->right_marker = MMD_USECASE_MARKER_ARROW;
            init->minlen = gt - dash_end - 1;
            init->operator_span.begin = dash_end;
            init->operator_span.end = gt + 1;
            return MMD_OK;
        }
        p->pos = after;
        init->kind = MMD_USECASE_RELATION_ASSOCIATION;
        init->left_marker = MMD_USECASE_MARKER_NONE;
        init->right_marker = MMD_USECASE_MARKER_NONE;
        init->minlen = 1;
        init->operator_span.begin = tok;
        init->operator_span.end = tok_end;
        return MMD_OK;
    }
    if (tok_len >= 2 && uc_dash_count(p, tok) == tok_len) {
        p->pos = tok_end;
        init->kind = MMD_USECASE_RELATION_ASSOCIATION;
        init->left_marker = MMD_USECASE_MARKER_NONE;
        init->right_marker = MMD_USECASE_MARKER_NONE;
        init->minlen = tok_len - 1;
        init->operator_span.begin = tok;
        init->operator_span.end = tok_end;
        return MMD_OK;
    }
    return uc_fail(p, MMD_SYNTAX, tok, tok_end, "invalid relation operator");
}

static MmdStatus uc_parse_relation(UsecaseParser *p, UsecaseCtx *ctx, MmdUsecaseDiagram *uc, MmdSpan stmt_span) {
    (void)uc;
    char *left = NULL, *right = NULL, *edge_id = NULL;
    MmdSpan left_span = {0, 0}, right_span = {0, 0}, edge_span = {0, 0};
    MmdStatus st = uc_parse_endpoint(p, &left, &left_span);
    if (st != MMD_OK) return st;
    st = uc_parse_optional_edge_id(p, &edge_id, &edge_span);
    if (st != MMD_OK) { free(left); return st; }
    if (edge_id && uc_name_exists(p, edge_id)) {
        free(left); free(edge_id);
        return uc_fail(p, MMD_SYNTAX, edge_span.begin, edge_span.end, "duplicate name");
    }
    MmdUsecaseRelation init;
    memset(&init, 0, sizeof init);
    init.left = SIZE_MAX;
    init.right = SIZE_MAX;
    init.left_span = left_span;
    init.right_span = right_span;
    init.id = edge_id;
    init.id_span = edge_span;
    init.kind = MMD_USECASE_RELATION_ASSOCIATION;
    init.left_marker = MMD_USECASE_MARKER_NONE;
    init.right_marker = MMD_USECASE_MARKER_NONE;
    init.minlen = 0;
    init.animation_enabled = -1;
    init.animation_speed = MMD_USECASE_ANIMATION_NONE;
    init.span = stmt_span;
    char *label = NULL;
    MmdLabelFormat fmt = MMD_LABEL_PLAIN;
    MmdSpan label_span = {0, 0};
    st = uc_parse_relation_operator(p, &init, &label, &fmt, &label_span);
    if (st != MMD_OK) { free(left); free(edge_id); free(label); return st; } /* uc_review_fix_part12 */
    init.label = label;
    init.label_format = fmt;
    init.label_span = label_span;
    st = uc_parse_endpoint(p, &right, &right_span);
    if (st != MMD_OK) { free(left); free(edge_id); free(label); return st; }
    init.right_span = right_span;
    size_t idx = 0;
    st = uc_add_relation_named(ctx, &init, left, right, &idx);
    if (st != MMD_OK) return st;
    return uc_add_statement(p, MMD_USECASE_STATEMENT_RELATION, stmt_span, idx, 1);
}

static void uc_free_name_array(char **names, size_t count) {
    if (!names) return;
    for (size_t i = 0; i < count; ++i) free(names[i]);
    free(names);
}

static MmdStatus uc_parse_name_list(UsecaseParser *p, char ***out_names, MmdSpan **out_spans, size_t *out_count) {
    char **names = NULL;
    MmdSpan *spans = NULL;
    size_t count = 0, ncap = 0, scap = 0;
    while (1) {
        size_t b = 0, e = 0;
        MmdStatus st = uc_parse_id(p, &b, &e);
        if (st != MMD_OK) { uc_free_name_array(names, count); free(spans); return st; }
        char *name = uc_copy_range(p, b, e);
        if (!name) { uc_free_name_array(names, count); free(spans); return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        if (!uc_reserve_ptr((void **)&names, &ncap, count + 1) || !uc_reserve((void **)&spans, &scap, count + 1, sizeof *spans)) {
            free(name); uc_free_name_array(names, count); free(spans); return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        }
        names[count] = name;
        spans[count].begin = b;
        spans[count].end = e;
        count++;
        uc_skip_spaces(p);
        if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; uc_skip_spaces(p); continue; }
        break;
    }
    if (count == 0) { uc_free_name_array(names, count); free(spans); return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "expected name"); }
    *out_names = names; *out_spans = spans; *out_count = count; return MMD_OK;
}

static MmdStatus uc_parse_note(UsecaseParser *p, UsecaseCtx *ctx, MmdSpan stmt_span) {
    if (p->current_boundary != SIZE_MAX) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "note inside boundary");
    if (!uc_exact_at(p, p->pos, "note")) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid note");
    p->pos += 4;
    uc_skip_spaces(p);
    if (!uc_exact_at(p, p->pos, "for")) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid note");
    p->pos += 3;
    char *target_name = NULL;
    MmdSpan target_span = {0, 0};
    MmdStatus st = uc_parse_endpoint(p, &target_name, &target_span);
    if (st != MMD_OK) return st;
    uc_skip_spaces(p);
    size_t label_end = uc_line_end_at(p, p->pos);
    if (p->pos < p->len && (p->s[p->pos] == '"' || p->s[p->pos] == '`')) {
        char close = p->s[p->pos];
        size_t qi = p->pos + 1;
        while (qi < p->len && p->s[qi] != close) qi++;
        if (qi >= p->len) { free(target_name); return uc_fail(p, MMD_SYNTAX, p->pos, p->len, "unclosed note label"); }
        label_end = qi + 1;
        size_t le = uc_line_end_at(p, label_end);
        size_t trail = label_end;
        while (trail < le && uc_is_space(p->s[trail])) trail++;
        if (trail < le) { free(target_name); return uc_fail(p, MMD_SYNTAX, trail, le, "invalid note label"); }
    }
    char *label = NULL;
    MmdLabelFormat fmt = MMD_LABEL_PLAIN;
    MmdSpan label_span = {0, 0};
    if (p->pos >= label_end) { free(target_name); return uc_fail(p, MMD_SYNTAX, p->pos, label_end, "missing note label"); }
    st = uc_parse_label(p, p->pos, label_end, &label, &fmt, &label_span);
    if (st != MMD_OK) { free(target_name); return st; }
    if (!label || label[0] == 0) { free(target_name); free(label); return uc_fail(p, MMD_SYNTAX, label_span.begin, label_span.end, "missing note label"); }
    MmdUsecaseNote init;
    memset(&init, 0, sizeof init);
    init.target = SIZE_MAX;
    init.target_span = target_span;
    init.label = label;
    init.label_format = fmt;
    init.label_span = label_span;
    init.span = stmt_span;
    size_t idx = 0;
    st = uc_add_note_named(ctx, &init, target_name, &idx);
    if (st != MMD_OK) return st;
    p->pos = uc_line_end_at(p, label_end);
    return uc_add_statement(p, MMD_USECASE_STATEMENT_NOTE, stmt_span, idx, 1);
}

static MmdStatus uc_parse_json(UsecaseParser *p, MmdUsecaseDiagram *uc, MmdSpan stmt_span) {
    (void)uc;
    if (p->current_boundary != SIZE_MAX) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "json inside boundary");
    if (!uc_exact_at(p, p->pos, "json")) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid json");
    p->pos += 4;
    uc_skip_spaces(p);
    size_t id_b = 0, id_e = 0;
    MmdStatus st = uc_parse_id(p, &id_b, &id_e);
    if (st != MMD_OK) return st;
    MmdSpan id_span = {id_b, id_e};
    char *id = uc_copy_range(p, id_b, id_e);
    if (!id) return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    if (uc_name_exists(p, id)) { free(id); return uc_fail(p, MMD_SYNTAX, id_b, id_e, "duplicate name"); }
    uc_skip_spaces(p);
    if (p->pos >= p->len || p->s[p->pos] != '@') { free(id); return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "expected json block"); }
    p->pos++;
    if (p->pos >= p->len || p->s[p->pos] != '{') { free(id); return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "expected json block"); }
    size_t open = p->pos;
    size_t close = uc_find_block_end(p, open);
    if (close >= p->len) { free(id); return uc_fail(p, MMD_SYNTAX, open, p->len, "unclosed json"); }
    st = uc_json_validate(p, open, close + 1);
    if (st != MMD_OK) { free(id); return st; }
    char *json = uc_copy_range(p, open, close + 1);
    if (!json) { free(id); return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    p->pos = close + 1;
    char *label = uc_copy_string(id);
    if (!label) { free(id); free(json); return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    MmdSpan label_span = id_span;
    MmdAttribute *attrs = NULL;
    size_t attr_count = 0;
    char *stereotype = NULL;
    MmdSpan stereotype_span = {0, 0};
    char *class_name = NULL;
    MmdSpan class_span = {0, 0};
    st = uc_parse_suffixes(p, &attrs, &attr_count, &stereotype, &stereotype_span, &class_name, &class_span);
    if (st != MMD_OK) { free(id); free(label); free(json); return st; }
    if (stereotype) {
        uc_free_attributes(attrs, attr_count);
        free(class_name);
        free(stereotype);
        return uc_fail(p, MMD_SYNTAX, stereotype_span.begin, stereotype_span.end, "stereotype not allowed for json");
    }
    MmdSpan zero_span = {0, 0};
    MmdSpan json_span = {open, close + 1};
    MmdSpan first_span = {id_b, close + 1};
    size_t node_idx = 0;
    st = uc_add_node(p, MMD_USECASE_NODE_JSON, id, id_span, label, MMD_LABEL_PLAIN, label_span, MMD_USECASE_SHAPE_ELLIPSE, MMD_USECASE_ACTOR_NORMAL, 0, NULL, zero_span, p->current_boundary, 1, json, json_span, first_span, stmt_span, &node_idx);
    if (st != MMD_OK) { free(id); free(label); free(json); uc_free_attributes(attrs, attr_count); free(class_name); return st; }
    if (attrs) {
        MmdUsecaseMetadataRecord m;
        memset(&m, 0, sizeof m);
        m.target_name = uc_copy_string(id);
        if (!m.target_name) { uc_free_attributes(attrs, attr_count); free(class_name); return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        m.target_span = id_span;
        m.target_kind = MMD_USECASE_TARGET_NODE;
        m.target_index = node_idx;
        m.attributes = attrs;
        m.attribute_count = attr_count;
        m.span = stmt_span;
        size_t midx = 0;
        st = uc_add_metadata(p, &m, &midx);
        if (st != MMD_OK) { free(class_name); return st; }
        st = uc_add_statement(p, MMD_USECASE_STATEMENT_METADATA, stmt_span, midx, 1);
        if (st != MMD_OK) { free(class_name); return st; }
    } else {
        uc_free_attributes(attrs, attr_count);
    }
    if (class_name) {
        st = uc_add_class_assignment(p, MMD_USECASE_TARGET_NODE, node_idx, id, id_span, class_name, class_span, stmt_span);
        if (st != MMD_OK) return st;
    }
    p->pos = uc_line_end_at(p, p->pos);
    return uc_add_statement(p, MMD_USECASE_STATEMENT_JSON, stmt_span, node_idx, 1);
}

static MmdStatus uc_parse_class_def(UsecaseParser *p, MmdSpan stmt_span) {
    if (!uc_exact_at(p, p->pos, "classDef")) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid classDef");
    p->pos += 8;
    uc_skip_spaces(p);
    char **names = NULL;
    MmdSpan *spans = NULL;
    size_t count = 0;
    MmdStatus st = uc_parse_name_list(p, &names, &spans, &count);
    if (st != MMD_OK) return st;
    uc_skip_spaces(p);
    size_t css_b = p->pos;
    size_t css_e = uc_line_end_at(p, p->pos);
    size_t first = p->style_count;
    for (size_t i = 0; i < count; ++i) {
        MmdAttribute *attrs = NULL;
        size_t ac = 0;
        st = uc_parse_css(p, css_b, css_e, &attrs, &ac);
        if (st != MMD_OK) { uc_free_name_array(names, count); free(spans); return st; }
        MmdUsecaseStyleRecord init;
        memset(&init, 0, sizeof init);
        init.kind = MMD_USECASE_STYLE_CLASS_DEF;
        init.target_kind = MMD_USECASE_TARGET_NODE;
        init.target_index = SIZE_MAX;
        init.target_name = uc_copy_string(names[i]);
        init.class_name = uc_copy_string(names[i]);
        init.target_span = spans[i];
        init.class_name_span = spans[i];
        init.properties = attrs;
        init.property_count = ac;
        init.span = stmt_span;
        if (!init.target_name || !init.class_name) {
            free((void *)(uintptr_t)init.target_name);
            free((void *)(uintptr_t)init.class_name);
            uc_free_attributes(attrs, ac);
            uc_free_name_array(names, count);
            free(spans);
            return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        }
        size_t idx = 0;
        st = uc_add_style(p, &init, &idx);
        if (st != MMD_OK) { uc_free_name_array(names, count); free(spans); return st; }
    }
    uc_free_name_array(names, count);
    free(spans);
    p->pos = uc_line_end_at(p, p->pos);
    return uc_add_statement(p, MMD_USECASE_STATEMENT_CLASS_DEF, stmt_span, first, count);
}

static MmdStatus uc_parse_class_assign(UsecaseParser *p, MmdSpan stmt_span) {
    if (!uc_exact_at(p, p->pos, "class")) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid class");
    p->pos += 5;
    uc_skip_spaces(p);
    char **targets = NULL;
    MmdSpan *tspans = NULL;
    size_t tcount = 0;
    MmdStatus st = uc_parse_name_list(p, &targets, &tspans, &tcount);
    if (st != MMD_OK) return st;
    uc_skip_spaces(p);
    char **classes = NULL;
    MmdSpan *cspans = NULL;
    size_t ccount = 0;
    st = uc_parse_name_list(p, &classes, &cspans, &ccount);
    if (st != MMD_OK) { uc_free_name_array(targets, tcount); free(tspans); return st; }
    if (tcount && ccount > SIZE_MAX / tcount) { uc_free_name_array(targets, tcount); free(tspans); uc_free_name_array(classes, ccount); free(cspans); return uc_fail(p, MMD_LIMIT, stmt_span.begin, stmt_span.end, "too many class assignments"); }
    size_t first = p->style_count;
    for (size_t ti = 0; ti < tcount; ++ti) {
        for (size_t ci = 0; ci < ccount; ++ci) {
            MmdUsecaseStyleRecord init;
            memset(&init, 0, sizeof init);
            init.kind = MMD_USECASE_STYLE_CLASS_ASSIGNMENT;
            init.target_kind = MMD_USECASE_TARGET_NODE;
            init.target_index = SIZE_MAX;
            init.target_name = uc_copy_string(targets[ti]);
            init.class_name = uc_copy_string(classes[ci]);
            init.target_span = tspans[ti];
            init.class_name_span = cspans[ci];
            init.span = stmt_span;
            if (!init.target_name || !init.class_name) {
                free((void *)(uintptr_t)init.target_name);
                free((void *)(uintptr_t)init.class_name);
                uc_free_name_array(targets, tcount); free(tspans);
                uc_free_name_array(classes, ccount); free(cspans);
                return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
            }
            size_t idx = 0;
            st = uc_add_style(p, &init, &idx);
            if (st != MMD_OK) { uc_free_name_array(targets, tcount); free(tspans); uc_free_name_array(classes, ccount); free(cspans); return st; }
        }
    }
    uc_free_name_array(targets, tcount); free(tspans);
    uc_free_name_array(classes, ccount); free(cspans);
    return uc_add_statement(p, MMD_USECASE_STATEMENT_CLASS_ASSIGNMENT, stmt_span, first, tcount * ccount);
}

static MmdStatus uc_parse_style_raw(UsecaseParser *p, MmdSpan stmt_span);
static MmdStatus uc_parse_style(UsecaseParser *p, MmdSpan stmt_span) {
    size_t line_end = p->pos;
    while (line_end < p->len && p->s[line_end] != 10 && p->s[line_end] != 13) line_end++;
    for (size_t i = p->pos; i < line_end; ++i) {
        if (p->s[i] == '%' && i + 1 < line_end && p->s[i + 1] == '%') return uc_fail(p, MMD_SYNTAX, i, i + 2, "comment not allowed in style");
    }
    return uc_parse_style_raw(p, stmt_span);
}

static MmdStatus uc_parse_style_raw(UsecaseParser *p, MmdSpan stmt_span) {
    if (!uc_exact_at(p, p->pos, "style")) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid style");
    p->pos += 5;
    uc_skip_spaces(p);
    size_t b = 0, e = 0;
    MmdStatus st = uc_parse_id(p, &b, &e);
    if (st != MMD_OK) return st;
    char *target = uc_copy_range(p, b, e);
    if (!target) return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    uc_skip_spaces(p);
    size_t css_b = p->pos;
    size_t css_e = uc_line_end_at(p, p->pos);
    MmdAttribute *attrs = NULL;
    size_t ac = 0;
    st = uc_parse_css(p, css_b, css_e, &attrs, &ac);
    if (st != MMD_OK) { free(target); return st; }
    if (ac == 0) { free(target); return uc_fail(p, MMD_SYNTAX, css_b, css_e, "empty style"); }
    MmdUsecaseStyleRecord init;
    memset(&init, 0, sizeof init);
    init.kind = MMD_USECASE_STYLE_DIRECT;
    init.target_kind = MMD_USECASE_TARGET_NODE;
    init.target_index = SIZE_MAX;
    init.target_name = target;
    init.target_span.begin = b;
    init.target_span.end = e;
    init.properties = attrs;
    init.property_count = ac;
    init.span = stmt_span;
    size_t idx = 0;
    st = uc_add_style(p, &init, &idx);
    if (st != MMD_OK) return st;
    p->pos = uc_line_end_at(p, p->pos);
    return uc_add_statement(p, MMD_USECASE_STATEMENT_STYLE, stmt_span, idx, 1);
}

static MmdStatus uc_parse_postfix_metadata(UsecaseParser *p, MmdSpan stmt_span) {
    size_t b = 0, e = 0;
    MmdStatus st = uc_parse_id(p, &b, &e);
    if (st != MMD_OK) return st;
    char *target = uc_copy_range(p, b, e);
    if (!target) return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    uc_skip_spaces(p);
    if (p->pos >= p->len || p->s[p->pos] != '@' || p->pos + 1 >= p->len || p->s[p->pos + 1] != '{') {
        free(target);
        return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, "expected metadata");
    }
    size_t close = uc_find_brace_end(p, p->pos);
    if (close >= p->len) { free(target); return uc_fail(p, MMD_SYNTAX, p->pos, p->len, "unclosed metadata"); }
    MmdAttribute *attrs = NULL;
    size_t ac = 0;
    st = uc_parse_metadata_block(p, p->pos + 2, close, &attrs, &ac);
    if (st != MMD_OK) { free(target); return st; }
    p->pos = close + 1;
    MmdUsecaseMetadataRecord init;
    memset(&init, 0, sizeof init);
    init.target_name = target;
    init.target_span.begin = b;
    init.target_span.end = e;
    init.target_kind = MMD_USECASE_TARGET_NODE;
    init.target_index = SIZE_MAX;
    init.attributes = attrs;
    init.attribute_count = ac;
    init.span = stmt_span;
    size_t idx = 0;
    st = uc_add_metadata(p, &init, &idx);
    if (st != MMD_OK) return st;
    return uc_add_statement(p, MMD_USECASE_STATEMENT_METADATA, stmt_span, idx, 1);
}

static MmdStatus uc_skip_blank_and_comments(UsecaseParser *p) {
    while (p->pos < p->len) {
        uc_skip_spaces(p);
        if (p->pos >= p->len) break;
        if (p->s[p->pos] == 37 && p->pos + 1 < p->len && p->s[p->pos + 1] == 37) {
            size_t stmt_b = p->pos;
            size_t le = uc_line_end_at(p, stmt_b);
            MmdSpan span = {stmt_b, le};
            MmdStatus st = uc_add_statement(p, MMD_USECASE_STATEMENT_COMMENT, span, SIZE_MAX, 0);
            if (st != MMD_OK) return st;
            p->pos = le;
        } else if (p->s[p->pos] == 10 || p->s[p->pos] == 13) {
            size_t stmt_b = p->pos;
            size_t le = uc_line_end_at(p, stmt_b);
            if (le == stmt_b) {
                MmdSpan span = {stmt_b, le};
                MmdStatus st = uc_add_statement(p, MMD_USECASE_STATEMENT_BLANK, span, SIZE_MAX, 0);
                if (st != MMD_OK) return st;
            }
            p->pos = le;
        } else {
            break;
        }
        if (p->pos < p->len && p->s[p->pos] == 13) p->pos++;
        if (p->pos < p->len && p->s[p->pos] == 10) p->pos++;
    }
    return MMD_OK;
}
static int uc_is_relation_start(const UsecaseParser *p, size_t at) {
    if (at >= p->len) return 0;
    char c = p->s[at];
    if (c == '-' || c == '.' || c == '<' || c == 'x' || c == 'o') return 1;
    return 0;
}

static int uc_relation_follows_at(const UsecaseParser *p, size_t at) {
    size_t i = at;
    while (i < p->len && (p->s[i] == ' ' || p->s[i] == '	')) i++;
    if (i >= p->len) return 0;
    const char *s = p->s;
    if (i + 1 < p->len && s[i] == '-' && s[i+1] == '-') return 1;
    if (i + 2 < p->len && s[i] == '.' && s[i+1] == '.' && s[i+2] == '>') return 1;
    if (i + 2 < p->len && s[i] == '<' && s[i+1] == '-' && s[i+2] == '-') return 1;
    if (i + 1 < p->len && s[i] == 'o' && s[i+1] == '-') return 1;
    if (i + 1 < p->len && s[i] == 'x' && s[i+1] == '-') return 1;
    return 0;
}

static int uc_edge_id_at(const UsecaseParser *p, size_t at, size_t *out_after) {
    size_t i = at;
    while (i < p->len && uc_is_space(p->s[i])) i++;
    if (i >= p->len || !uc_is_id_char(p->s[i])) return 0;
    while (i < p->len && uc_is_id_char(p->s[i])) i++;
    if (i < p->len && p->s[i] == '@') {
        if (out_after) *out_after = i + 1;
        return 1;
    }
    return 0;
}

static int uc_statement_is_postfix_metadata(const UsecaseParser *p, size_t at) {
    size_t i = at;
    if (i >= p->len || !uc_is_id_char(p->s[i])) return 0;
    while (i < p->len && uc_is_id_char(p->s[i])) i++;
    while (i < p->len && uc_is_space(p->s[i])) i++;
    if (i + 1 < p->len && p->s[i] == '@' && p->s[i + 1] == '{') return 1;
    return 0;
}

static int uc_statement_is_relation(const UsecaseParser *p, size_t at) {
    size_t i = at;
    if (i >= p->len) return 0;
    if (p->s[i] == 34) {
        size_t j = i + 1;
        while (j < p->len && p->s[j] != 34) j++;
        if (j >= p->len) return 0;
        i = j + 1;
    } else {
        while (i < p->len) {
            char c = p->s[i];
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') i++;
            else break;
        }
    }
    if (i < p->len && (p->s[i] == '(' || p->s[i] == '[')) {
        char close = p->s[i] == '(' ? ')' : ']';
        size_t j = i + 1;
        int inq = 0, inbt = 0;
        while (j < p->len) {
            char c = p->s[j];
            if (inq) { if (c == 34) inq = 0; }
            else if (inbt) { if (c == '`') inbt = 0; }
            else {
                if (c == 34) inq = 1;
                else if (c == '`') inbt = 1;
                else if (c == close) break;
            }
            j++;
        }
        if (j >= p->len) return 0;
        i = j + 1;
    }
    size_t after_edge = i;
    if (uc_edge_id_at(p, i, &after_edge)) i = after_edge;
    return uc_relation_follows_at(p, i);
}
static MmdStatus uc_parse_statement(UsecaseParser *p, UsecaseCtx *ctx, MmdUsecaseDiagram *uc) {
    size_t stmt_b = p->pos;
    if (uc_exact_at(p, stmt_b, "systemBoundary")) return uc_parse_boundary_start(p, uc, (MmdSpan){stmt_b, SIZE_MAX});
    if (p->current_boundary != SIZE_MAX && uc_exact_at(p, stmt_b, "end")) return uc_parse_boundary_end(p, (MmdSpan){stmt_b, SIZE_MAX});
    if (p->current_boundary != SIZE_MAX) {
        if (uc_exact_at(p, stmt_b, "direction") || uc_exact_at(p, stmt_b, "accTitle") || uc_exact_at(p, stmt_b, "accDescr") || uc_exact_at(p, stmt_b, "systemBoundary") || uc_exact_at(p, stmt_b, "json") || uc_exact_at(p, stmt_b, "note") || uc_exact_at(p, stmt_b, "classDef") || uc_exact_at(p, stmt_b, "class") || uc_exact_at(p, stmt_b, "style") || uc_statement_is_postfix_metadata(p, stmt_b) || uc_statement_is_relation(p, stmt_b)) return uc_fail(p, MMD_SYNTAX, stmt_b, stmt_b, "statement inside boundary");
    }
    if (uc_exact_at(p, stmt_b, "direction")) return uc_parse_direction(p, uc, (MmdSpan){stmt_b, SIZE_MAX});
    if (uc_exact_at(p, stmt_b, "accTitle")) return uc_parse_acc_title(p, uc, (MmdSpan){stmt_b, SIZE_MAX});
    if (uc_exact_at(p, stmt_b, "accDescr")) return uc_parse_acc_descr(p, uc, (MmdSpan){stmt_b, SIZE_MAX});
    if (uc_exact_at(p, stmt_b, "actor")) return uc_parse_actor(p, uc, (MmdSpan){stmt_b, SIZE_MAX});
    if (uc_exact_at(p, stmt_b, "json")) return uc_parse_json(p, uc, (MmdSpan){stmt_b, SIZE_MAX});
    if (uc_exact_at(p, stmt_b, "note")) return uc_parse_note(p, ctx, (MmdSpan){stmt_b, SIZE_MAX});
    if (uc_exact_at(p, stmt_b, "classDef")) return uc_parse_class_def(p, (MmdSpan){stmt_b, SIZE_MAX});
    if (uc_exact_at(p, stmt_b, "class")) return uc_parse_class_assign(p, (MmdSpan){stmt_b, SIZE_MAX});
    if (uc_exact_at(p, stmt_b, "style")) return uc_parse_style(p, (MmdSpan){stmt_b, SIZE_MAX});
    if (p->pos < p->len && p->s[p->pos] == '@') return uc_parse_postfix_metadata(p, (MmdSpan){stmt_b, SIZE_MAX});
    if (uc_statement_is_postfix_metadata(p, stmt_b)) return uc_parse_postfix_metadata(p, (MmdSpan){stmt_b, SIZE_MAX});
    if (uc_statement_is_relation(p, stmt_b)) return uc_parse_relation(p, ctx, uc, (MmdSpan){stmt_b, SIZE_MAX});
    return uc_parse_usecase(p, uc, (MmdSpan){stmt_b, SIZE_MAX});
}

static MmdStatus uc_add_implicit_node(UsecaseParser *p, const char *name, MmdSpan span, size_t *out_index) {
    if (!name) return uc_fail(p, MMD_SYNTAX, span.begin, span.end, "invalid endpoint");
    if (strlen(name) > MMD_MAX_ID_BYTES) return uc_fail(p, MMD_LIMIT, span.begin, span.end, "identifier too long");
    char *id = uc_copy_string(name);
    char *label = uc_copy_string(name);
    if (!id || !label) { free(id); free(label); return uc_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    MmdStatus st = uc_add_node(p, MMD_USECASE_NODE_USECASE, id, span, label, MMD_LABEL_PLAIN, span, MMD_USECASE_SHAPE_ELLIPSE, MMD_USECASE_ACTOR_NORMAL, 0, NULL, (MmdSpan){0,0}, SIZE_MAX, 0, NULL, (MmdSpan){0,0}, span, span, out_index);
    if (st != MMD_OK) { free(id); free(label); }
    return st;
}

static size_t uc_find_style_target(const UsecaseParser *p, const char *name, MmdUsecaseTargetKind *kind, size_t *index) {
    if (!name || !kind || !index) return SIZE_MAX;
    size_t ni = uc_find_node_by_name(p, name);
    if (ni != SIZE_MAX) { *kind = MMD_USECASE_TARGET_NODE; *index = ni; return ni; }
    size_t bi = uc_find_boundary_by_name(p, name);
    if (bi != SIZE_MAX) { *kind = MMD_USECASE_TARGET_BOUNDARY; *index = bi; return bi; }
    size_t ri = uc_find_relation_by_id(p, name);
    if (ri != SIZE_MAX) { *kind = MMD_USECASE_TARGET_RELATION; *index = ri; return ri; }
    return SIZE_MAX;
}

static MmdStatus uc_validate_node_metadata(UsecaseParser *p, size_t node_index, MmdSpan span) {
    if (node_index >= p->node_count) return uc_fail(p, MMD_SYNTAX, span.begin, span.end, "invalid metadata target");
    MmdUsecaseNode *n = &p->nodes[node_index];
    if (n->kind == MMD_USECASE_NODE_ACTOR) {
        if (n->icon && (n->actor_kind != MMD_USECASE_ACTOR_ICON || n->business)) {
            return uc_fail(p, MMD_SYNTAX, span.begin, span.end, "icon conflicts with actor type or business");
        }
        if (n->actor_kind == MMD_USECASE_ACTOR_AWESOME && n->business) {
            return uc_fail(p, MMD_SYNTAX, span.begin, span.end, "awesome actor cannot be business");
        }
    } else if (n->kind == MMD_USECASE_NODE_USECASE) {
        if (n->icon) return uc_fail(p, MMD_SYNTAX, span.begin, span.end, "icon is only valid for actors");
        if (n->shape == MMD_USECASE_SHAPE_RECT && n->business) {
            return uc_fail(p, MMD_SYNTAX, span.begin, span.end, "business is only valid for ellipse usecases");
        }
    } else if (n->kind == MMD_USECASE_NODE_JSON) {
        if (n->icon) return uc_fail(p, MMD_SYNTAX, span.begin, span.end, "icon is only valid for actors");
        if (n->business) return uc_fail(p, MMD_SYNTAX, span.begin, span.end, "business is not valid for JSON nodes");
    }
    return MMD_OK;
}

static MmdStatus uc_resolve_names(UsecaseParser *p, UsecaseCtx *ctx) {
    for (size_t i = 0; i < p->relation_count; ++i) {
        const char *ln = ctx->left_names[i];
        const char *rn = ctx->right_names[i];
        size_t li = uc_find_node_by_name(p, ln);
        if (li == SIZE_MAX) {
            MmdSpan sp = p->relations[i].left_span;
            if (uc_name_exists(p, ln)) return uc_fail(p, MMD_SYNTAX, sp.begin, sp.end, "invalid endpoint");
            MmdStatus st = uc_add_implicit_node(p, ln, sp, &li);
            if (st != MMD_OK) return st;
        }
        size_t ri = uc_find_node_by_name(p, rn);
        if (ri == SIZE_MAX) {
            MmdSpan sp = p->relations[i].right_span;
            if (uc_name_exists(p, rn)) return uc_fail(p, MMD_SYNTAX, sp.begin, sp.end, "invalid endpoint");
            MmdStatus st = uc_add_implicit_node(p, rn, sp, &ri);
            if (st != MMD_OK) return st;
        }
        p->relations[i].left = li;
        p->relations[i].right = ri;
        MmdUsecaseRelation *rel = &p->relations[i];
        MmdUsecaseNode *lnode = &p->nodes[li];
        MmdUsecaseNode *rnode = &p->nodes[ri];
        if (rel->kind == MMD_USECASE_RELATION_INCLUDE || rel->kind == MMD_USECASE_RELATION_EXTEND) {
            if (lnode->kind != MMD_USECASE_NODE_USECASE || rnode->kind != MMD_USECASE_NODE_USECASE)
                return uc_fail(p, MMD_SYNTAX, rel->operator_span.begin, rel->operator_span.end, "include/extend endpoints must be usecases");
        }
        if (rel->kind == MMD_USECASE_RELATION_GENERALIZATION) {
            if (lnode->kind != rnode->kind || lnode->kind == MMD_USECASE_NODE_JSON)
                return uc_fail(p, MMD_SYNTAX, rel->operator_span.begin, rel->operator_span.end, "generalization endpoints must be same kind");
        }
        if (lnode->kind == MMD_USECASE_NODE_JSON || rnode->kind == MMD_USECASE_NODE_JSON) {
            if (rel->kind != MMD_USECASE_RELATION_ASSOCIATION ||
                (rel->left_marker != MMD_USECASE_MARKER_NONE && rel->left_marker != MMD_USECASE_MARKER_ARROW) ||
                (rel->right_marker != MMD_USECASE_MARKER_NONE && rel->right_marker != MMD_USECASE_MARKER_ARROW))
                return uc_fail(p, MMD_SYNTAX, rel->operator_span.begin, rel->operator_span.end, "invalid JSON endpoint relation");
        }
    }
    for (size_t i = 0; i < p->note_count; ++i) {
        const char *tn = ctx->note_names[i];
        size_t ti = uc_find_node_by_name(p, tn);
        if (ti == SIZE_MAX) {
            MmdSpan sp = p->notes[i].target_span;
            return uc_fail(p, MMD_SYNTAX, sp.begin, sp.end, "undefined note target");
        }
        p->notes[i].target = ti;
        if (p->nodes[ti].kind == MMD_USECASE_NODE_JSON)
            return uc_fail(p, MMD_SYNTAX, p->notes[i].target_span.begin, p->notes[i].target_span.end, "note target must be actor or usecase");
    }
    for (size_t i = 0; i < p->metadata_count; ++i) {
        MmdUsecaseMetadataRecord *m = &p->metadata[i];
        if (!m->target_name) return uc_fail(p, MMD_SYNTAX, m->span.begin, m->span.end, "undefined metadata target");
        size_t ni = uc_find_node_by_name(p, m->target_name);
        if (ni != SIZE_MAX) {
            m->target_kind = MMD_USECASE_TARGET_NODE;
            m->target_index = ni;
            MmdStatus st = uc_apply_node_metadata(p, ni, m->attributes, m->attribute_count, m->span);
            if (st != MMD_OK) return st;
            continue;
        }
        size_t bi = uc_find_boundary_by_name(p, m->target_name);
        if (bi != SIZE_MAX) {
            m->target_kind = MMD_USECASE_TARGET_BOUNDARY;
            m->target_index = bi;
            MmdStatus st = uc_apply_boundary_metadata(p, bi, m->attributes, m->attribute_count, m->span);
            if (st != MMD_OK) return st;
            continue;
        }
        size_t ri = uc_find_relation_by_id(p, m->target_name);
        if (ri != SIZE_MAX) {
            m->target_kind = MMD_USECASE_TARGET_RELATION;
            m->target_index = ri;
            MmdStatus st = uc_apply_relation_metadata(p, ri, m->attributes, m->attribute_count, m->span);
            if (st != MMD_OK) return st;
            continue;
        }
        return uc_fail(p, MMD_SYNTAX, m->target_span.begin, m->target_span.end, "undefined metadata target");
    }
    for (size_t i = 0; i < p->node_count; ++i) {
        MmdStatus vst = uc_validate_node_metadata(p, i, p->nodes[i].span);
        if (vst != MMD_OK) return vst;
    }
    for (size_t i = 0; i < p->style_count; ++i) {
        MmdUsecaseStyleRecord *s = &p->styles[i];
        if (s->kind == MMD_USECASE_STYLE_CLASS_DEF) continue;
        if (!s->target_name) continue;
        MmdUsecaseTargetKind kind;
        size_t idx;
        if (uc_find_style_target(p, s->target_name, &kind, &idx) == SIZE_MAX) {
            return uc_fail(p, MMD_SYNTAX, s->target_span.begin, s->target_span.end, "undefined style target");
        }
        s->target_kind = kind;
        s->target_index = idx;
    }
    return MMD_OK;
}
/* uc_review_fix_part1 */
/* uc_review_fix_part2 */
/* uc_review_fix_part3 */
/* uc_review_fix_part4 */
/* uc_review_fix_part5a */
/* uc_review_fix_part5b */
/* uc_review_fix_part5c */
/* uc_review_fix_part6a */
#define UC_FIX_SPAN(arr,cnt) for (size_t i = 0; i < (cnt); ++i) if ((arr)[i].span.begin == begin && (arr)[i].span.end == SIZE_MAX) (arr)[i].span.end = end;
static void uc_fix_statement_span(UsecaseParser *p, size_t begin, size_t end) {
    if (begin > end || end > p->len) return;
    UC_FIX_SPAN(p->statements, p->statement_count);
    UC_FIX_SPAN(p->nodes, p->node_count);
    UC_FIX_SPAN(p->boundaries, p->boundary_count);
    UC_FIX_SPAN(p->relations, p->relation_count);
    UC_FIX_SPAN(p->notes, p->note_count);
    UC_FIX_SPAN(p->styles, p->style_count);
    UC_FIX_SPAN(p->metadata, p->metadata_count);
}
#undef UC_FIX_SPAN
#define UC_CHECK_SPAN(s) do { if ((s).begin > (s).end || (s).end > p->len) return uc_fail(p, MMD_SYNTAX, (s).begin, (s).end, "invalid public span"); } while (0)
static MmdStatus uc_validate_public_spans(UsecaseParser *p, MmdUsecaseDiagram *uc) {
    UC_CHECK_SPAN(uc->meta.header_span);
    UC_CHECK_SPAN(uc->meta.title_span);
    UC_CHECK_SPAN(uc->meta.acc_title_span);
    UC_CHECK_SPAN(uc->meta.acc_descr_span);
    UC_CHECK_SPAN(uc->meta.frontmatter_span);
    UC_CHECK_SPAN(uc->direction_span);
    for (size_t i = 0; i < p->node_count; ++i) {
        MmdUsecaseNode *n = &p->nodes[i];
        UC_CHECK_SPAN(n->id_span);
        UC_CHECK_SPAN(n->label_span);
        UC_CHECK_SPAN(n->type_span);
        UC_CHECK_SPAN(n->icon_span);
        UC_CHECK_SPAN(n->business_span);
        UC_CHECK_SPAN(n->stereotype_span);
        UC_CHECK_SPAN(n->json_span);
        UC_CHECK_SPAN(n->first_span);
        UC_CHECK_SPAN(n->span);
    }
    for (size_t i = 0; i < p->boundary_count; ++i) {
        MmdUsecaseBoundary *b = &p->boundaries[i];
        UC_CHECK_SPAN(b->id_span);
        UC_CHECK_SPAN(b->title_span);
        UC_CHECK_SPAN(b->type_span);
        UC_CHECK_SPAN(b->span);
    }
    for (size_t i = 0; i < p->relation_count; ++i) {
        MmdUsecaseRelation *r = &p->relations[i];
        UC_CHECK_SPAN(r->left_span);
        UC_CHECK_SPAN(r->right_span);
        UC_CHECK_SPAN(r->id_span);
        UC_CHECK_SPAN(r->left_marker_span);
        UC_CHECK_SPAN(r->right_marker_span);
        UC_CHECK_SPAN(r->operator_span);
        UC_CHECK_SPAN(r->label_span);
        UC_CHECK_SPAN(r->animation_span);
        UC_CHECK_SPAN(r->span);
    }
    for (size_t i = 0; i < p->note_count; ++i) {
        MmdUsecaseNote *n = &p->notes[i];
        UC_CHECK_SPAN(n->target_span);
        UC_CHECK_SPAN(n->label_span);
        UC_CHECK_SPAN(n->span);
    }
    for (size_t i = 0; i < p->style_count; ++i) {
        MmdUsecaseStyleRecord *s = &p->styles[i];
        UC_CHECK_SPAN(s->target_span);
        UC_CHECK_SPAN(s->class_name_span);
        UC_CHECK_SPAN(s->span);
        for (size_t j = 0; j < s->property_count; ++j) UC_CHECK_SPAN(s->properties[j].span);
    }
    for (size_t i = 0; i < p->metadata_count; ++i) {
        MmdUsecaseMetadataRecord *m = &p->metadata[i];
        UC_CHECK_SPAN(m->target_span);
        UC_CHECK_SPAN(m->span);
        for (size_t j = 0; j < m->attribute_count; ++j) UC_CHECK_SPAN(m->attributes[j].span);
    }
    for (size_t i = 0; i < p->statement_count; ++i) UC_CHECK_SPAN(p->statements[i].span);
    return MMD_OK;
}
#undef UC_CHECK_SPAN

static MmdStatus uc_finish_statement(UsecaseParser *p, size_t begin) {
    uc_skip_spaces(p);
    if (p->pos < p->len && p->s[p->pos] != 10 && p->s[p->pos] != 13) return uc_fail(p, MMD_SYNTAX, p->pos, p->pos, NULL);
    size_t end = uc_line_end_at(p, p->pos);
    uc_fix_statement_span(p, begin, end);
    p->pos = end;
    if (p->pos < p->len && p->s[p->pos] == 13) p->pos++;
    if (p->pos < p->len && p->s[p->pos] == 10) p->pos++;
    return MMD_OK;
}

static void uc_touch_unused_helpers(void) {
    (void)uc_skip_newline;
    (void)uc_skip_line;
    (void)uc_copy_unquoted_range;
    (void)uc_find_attr;
    (void)uc_apply_relation_metadata;
    (void)uc_is_relation_start;
}

static void uc_attach_parser_to_diagram(UsecaseParser *p, MmdUsecaseDiagram *uc) {
    uc->nodes = p->nodes; uc->node_count = p->node_count; p->nodes = NULL; p->node_count = 0; p->node_cap = 0;
    uc->boundaries = p->boundaries; uc->boundary_count = p->boundary_count; p->boundaries = NULL; p->boundary_count = 0; p->boundary_cap = 0;
    uc->relations = p->relations; uc->relation_count = p->relation_count; p->relations = NULL; p->relation_count = 0; p->relation_cap = 0;
    uc->notes = p->notes; uc->note_count = p->note_count; p->notes = NULL; p->note_count = 0; p->note_cap = 0;
    uc->styles = p->styles; uc->style_count = p->style_count; p->styles = NULL; p->style_count = 0; p->style_cap = 0;
    uc->metadata = p->metadata; uc->metadata_count = p->metadata_count; p->metadata = NULL; p->metadata_count = 0; p->metadata_cap = 0;
    uc->statements = p->statements; uc->statement_count = p->statement_count; p->statements = NULL; p->statement_count = 0; p->statement_cap = 0;
}

MmdStatus mmd_usecase_parse(const char *utf8, size_t length, size_t header_pos,
                            MmdUsecaseDiagram **out, MmdDiagnostic *diag) {
    if (out) *out = NULL;
    if (!utf8 || !out) return MMD_INVALID_ARGUMENT;
    uc_touch_unused_helpers();
    UsecaseParser p;
    memset(&p, 0, sizeof p);
    p.s = utf8; p.len = length; p.pos = header_pos; p.diag = diag;
    p.current_boundary = SIZE_MAX;
    p.current_boundary_begin = SIZE_MAX;

    MmdUsecaseDiagram *uc = (MmdUsecaseDiagram *)calloc(1, sizeof *uc);
    if (!uc) { uc_fail(&p, MMD_NO_MEMORY, 0, 0, "out of memory"); return MMD_NO_MEMORY; }
    uc->direction = MMD_TB;

    UsecaseCtx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.p = &p;

    MmdStatus st = MMD_OK;
    size_t le = uc_line_end_at(&p, header_pos);
    {
        size_t hlen = 0;
        if (header_pos + 12 <= le && memcmp(p.s + header_pos, "usecase-beta", 12) == 0) hlen = 12;
        else if (header_pos + 7 <= le && memcmp(p.s + header_pos, "usecase", 7) == 0) hlen = 7;
        if (hlen == 0) { uc_fail(&p, MMD_SYNTAX, header_pos, le, "invalid usecase header"); mmd_usecase_free(uc); return MMD_SYNTAX; }
        size_t q = header_pos + hlen;
        while (q < le && uc_is_space(p.s[q])) q++;
        if (q != le) { uc_fail(&p, MMD_SYNTAX, q, le, "invalid usecase header"); mmd_usecase_free(uc); return MMD_SYNTAX; }
    }
    uc->meta.header_span.begin = header_pos;
    uc->meta.header_span.end = le;
    p.pos = le;
    if (p.pos < p.len && p.s[p.pos] == 13) p.pos++;
    if (p.pos < p.len && p.s[p.pos] == 10) p.pos++;

    while (!p.failed && p.pos < p.len) {
        st = uc_skip_blank_and_comments(&p);
        if (st != MMD_OK) { p.failed = 1; break; }
        if (p.pos >= p.len) break;
        size_t stmt_b = p.pos;
        st = uc_parse_statement(&p, &ctx, uc);
        if (st != MMD_OK) { p.failed = 1; break; }
        st = uc_finish_statement(&p, stmt_b);
        if (st != MMD_OK) { p.failed = 1; break; }
    }

    if (!p.failed && p.current_boundary != SIZE_MAX) {
        size_t bb = p.current_boundary_begin;
        size_t be = bb == SIZE_MAX ? 0 : bb + 14;
        if (be > p.len) be = p.len;
        uc_fail(&p, MMD_UNCLOSED_BLOCK, bb == SIZE_MAX ? 0 : bb, be, "unclosed systemBoundary");
        st = MMD_UNCLOSED_BLOCK;
        p.failed = 1;
    }

    if (!p.failed) st = uc_resolve_names(&p, &ctx);
    if (!p.failed && st == MMD_OK) st = uc_validate_public_spans(&p, uc);

    uc_free_name_array((char **)ctx.left_names, p.relation_count);
    uc_free_name_array((char **)ctx.right_names, p.relation_count);
    uc_free_name_array((char **)ctx.note_names, p.note_count);
    uc_attach_parser_to_diagram(&p, uc);
    if (p.failed || st != MMD_OK) {
        mmd_usecase_free(uc);
        return st;
    }
    *out = uc;
    return MMD_OK;
}
/* uc_review_fix_part8 */
