#include "mermaid_parser.h"
#include "mermaid_chart_common.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

void mmd_block_free(MmdBlockDiagram *d);

typedef struct {
    char *from_id;
    char *to_id;
    char *label;
    MmdBlockEdgeKind kind;
    size_t from_idx;
    size_t to_idx;
    MmdSpan span;
    MmdSpan from_span;
    MmdSpan to_span;
    MmdSpan op_span;
    MmdSpan label_span;
} PendingEdge;

typedef struct {
    MmdChartParser p;
    MmdBlockDiagram *d;
    MmdBlockItem *items;
    size_t item_count, item_cap;
    MmdBlockEdge *edges;
    size_t edge_count, edge_cap;
    MmdBlockStyle *styles;
    size_t style_count, style_cap;
    PendingEdge *pending_edges;
    size_t pending_edge_count, pending_edge_cap;
    size_t scope_stack[MMD_MAX_NESTING_DEPTH];
    MmdBlockColumns scope_columns[MMD_MAX_NESTING_DEPTH];
    int depth;
} BlockParser;

static int is_sp(char c) { return c == ' ' || c == 9; }
static size_t line_end_at(const MmdChartParser *p, size_t at) { return mmd_chart_line_end_at(p, at); }
static void skip_spaces(MmdChartParser *p) { while (p->pos < p->len && is_sp(p->s[p->pos])) p->pos++; }
static int directive_comment(const MmdChartParser *p, size_t at) { return at + 2 < p->len && p->s[at] == '%' && p->s[at + 1] == '%' && p->s[at + 2] == '{'; }
static size_t skip_comment(const MmdChartParser *p, size_t at) { if (at + 1 < p->len && p->s[at] == '%' && p->s[at + 1] == '%') { while (at < p->len && p->s[at] != 10 && p->s[at] != 13) at++; } return at; }
static MmdStatus fail(BlockParser *bp, MmdStatus st, size_t b, size_t e, const char *m) { return mmd_chart_fail(&bp->p, st, b, e, m); }
static int is_id_start(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; }
static int is_id_char(char c) { return is_id_start(c) || c == '-' || c == '.'; }
static int starts_word_at(const MmdChartParser *p, size_t at, const char *word) { size_t i = 0; while (word[i]) { if (at + i >= p->len || p->s[at + i] != word[i]) return 0; i++; } size_t after = at + i; if (after < p->len && is_id_char(p->s[after])) return 0; return 1; }
static MmdStatus parse_size(BlockParser *bp, size_t b, size_t e, size_t *out, size_t max) { if (b >= e) return MMD_SYNTAX; size_t v = 0; for (; b < e; b++) { char c = bp->p.s[b]; if (c < '0' || c > '9') return MMD_SYNTAX; size_t d = (size_t)(c - '0'); if (v > (max - d) / 10) return MMD_LIMIT; v = v * 10 + d; } *out = v; return MMD_OK; }
static char *copy_quoted(const MmdChartParser *p, size_t b, size_t e) { size_t n = e - b; char *o = (char *)malloc(n + 1); if (!o) return NULL; size_t j = 0; for (size_t i = b; i < e; i++) { char c = p->s[i]; if (c == 92 && i + 1 < e) { char d = p->s[i + 1]; if (d == 34 || d == 92) { o[j++] = d; i++; continue; } } o[j++] = c; } o[j] = 0; return o; }
static int match_at(const MmdChartParser *p, size_t at, const char *lit) { size_t i = 0; while (lit[i]) { if (at + i >= p->len || p->s[at + i] != lit[i]) return 0; i++; } return 1; }
static int find_close(const MmdChartParser *p, size_t at, size_t limit, const char *close, size_t *close_at) { size_t i = at; int in_q = 0; while (i < limit) { char c = p->s[i]; if (in_q) { if (c == 92 && i + 1 < limit) { i += 2; continue; } if (c == 34) in_q = 0; i++; continue; } if (c == 34) { in_q = 1; i++; continue; } if (match_at(p, i, close)) { *close_at = i; return 1; } i++; } return 0; }
static int ensure_item(BlockParser *bp) {
    if (bp->item_count >= MMD_MAX_BLOCK_ITEMS) return 0;
    if (bp->item_count == bp->item_cap) {
        size_t cap = bp->item_cap ? bp->item_cap * 2 : 8;
        if (cap > MMD_MAX_BLOCK_ITEMS) cap = MMD_MAX_BLOCK_ITEMS;
        MmdBlockItem *tmp = (MmdBlockItem *)realloc(bp->items, cap * sizeof(*tmp));
        if (!tmp) return 0;
        bp->items = tmp;
        bp->item_cap = cap;
        bp->d->items = bp->items;
    }
    return 1;
}

static int ensure_edge(BlockParser *bp) {
    if (bp->edge_count >= MMD_MAX_BLOCK_EDGES) return 0;
    if (bp->edge_count == bp->edge_cap) {
        size_t cap = bp->edge_cap ? bp->edge_cap * 2 : 8;
        if (cap > MMD_MAX_BLOCK_EDGES) cap = MMD_MAX_BLOCK_EDGES;
        MmdBlockEdge *tmp = (MmdBlockEdge *)realloc(bp->edges, cap * sizeof(*tmp));
        if (!tmp) return 0;
        bp->edges = tmp;
        bp->edge_cap = cap;
        bp->d->edges = bp->edges;
    }
    return 1;
}

static int ensure_style(BlockParser *bp) {
    if (bp->style_count >= MMD_MAX_BLOCK_STYLES) return 0;
    if (bp->style_count == bp->style_cap) {
        size_t cap = bp->style_cap ? bp->style_cap * 2 : 8;
        if (cap > MMD_MAX_BLOCK_STYLES) cap = MMD_MAX_BLOCK_STYLES;
        MmdBlockStyle *tmp = (MmdBlockStyle *)realloc(bp->styles, cap * sizeof(*tmp));
        if (!tmp) return 0;
        bp->styles = tmp;
        bp->style_cap = cap;
        bp->d->styles = bp->styles;
    }
    return 1;
}

static size_t find_item(BlockParser *bp, const char *id) {
    if (!id) return MMD_BLOCK_NO_PARENT;
    for (size_t i = 0; i < bp->item_count; i++) {
        if (bp->items[i].id && strcmp(bp->items[i].id, id) == 0) return i;
    }
    return MMD_BLOCK_NO_PARENT;
}

static MmdStatus parse_id(BlockParser *bp, size_t at, size_t limit, char **out, MmdSpan *span) {
    if (at >= limit || !is_id_start(bp->p.s[at])) return fail(bp, MMD_SYNTAX, at, limit, "invalid id");
    size_t b = at;
    while (at < limit && is_id_char(bp->p.s[at])) {
        if (bp->p.s[at] == '-' && (match_at(&bp->p, at, "-->") || match_at(&bp->p, at, "---") || (at + 1 < limit && bp->p.s[at + 1] == '-' && (at + 2 >= limit || bp->p.s[at + 2] == ' ' || bp->p.s[at + 2] == 9 || bp->p.s[at + 2] == '"' || bp->p.s[at + 2] == '>')))) break;
        at++;
    }
    if (at - b > MMD_MAX_ID_BYTES) return fail(bp, MMD_LIMIT, b, at, "id too long");
    char *id = mmd_chart_copy_range(&bp->p, b, at);
    if (!id) return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory");
    *out = id;
    span->begin = b;
    span->end = at;
    bp->p.pos = at;
    return MMD_OK;
}

static MmdStatus parse_quoted_label(BlockParser *bp, size_t at, size_t limit, char **out, MmdSpan *span) {
    if (at >= limit || bp->p.s[at] != '"') return fail(bp, MMD_SYNTAX, at, limit, "missing quoted label");
    size_t q = at + 1;
    while (q < limit) {
        if (bp->p.s[q] == 92 && q + 1 < limit) q += 2;
        else if (bp->p.s[q] == '"') break;
        else q++;
    }
    if (q >= limit) return fail(bp, MMD_SYNTAX, at, limit, "unclosed label");
    if (q - at > MMD_MAX_LABEL_BYTES) return fail(bp, MMD_LIMIT, at, q + 1, "label too long");
    char *label = copy_quoted(&bp->p, at + 1, q);
    if (!label) return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory");
    *out = label;
    span->begin = at;
    span->end = q + 1;
    return MMD_OK;
}

static MmdStatus parse_arrow_directions(BlockParser *bp, size_t at, size_t limit, MmdBlockArrowDirection *dirs, size_t *count) {
    if (at >= limit || bp->p.s[at] != '(') return fail(bp, MMD_SYNTAX, at, limit, "missing arrow directions");
    bp->p.pos = at + 1;
    *count = 0;
    int after_comma = 0;
    while (bp->p.pos < limit) {
        skip_spaces(&bp->p);
        at = bp->p.pos;
        if (after_comma && (at >= limit || bp->p.s[at] == ')')) return fail(bp, MMD_SYNTAX, at, limit, "empty arrow direction");
        after_comma = 0;
        if (at >= limit || bp->p.s[at] == ')') break;
        if (*count >= MMD_MAX_BLOCK_DIRECTIONS) return fail(bp, MMD_LIMIT, at, limit, "too many arrow directions");
        MmdBlockArrowDirection dir;
        size_t len = 0;
        if (starts_word_at(&bp->p, at, "left")) { dir = MMD_BLOCK_ARROW_LEFT; len = 4; }
        else if (starts_word_at(&bp->p, at, "right")) { dir = MMD_BLOCK_ARROW_RIGHT; len = 5; }
        else if (starts_word_at(&bp->p, at, "up")) { dir = MMD_BLOCK_ARROW_UP; len = 2; }
        else if (starts_word_at(&bp->p, at, "down")) { dir = MMD_BLOCK_ARROW_DOWN; len = 4; }
        else if (starts_word_at(&bp->p, at, "x")) { dir = MMD_BLOCK_ARROW_X; len = 1; }
        else if (starts_word_at(&bp->p, at, "y")) { dir = MMD_BLOCK_ARROW_Y; len = 1; }
        else return fail(bp, MMD_SYNTAX, at, limit, "invalid arrow direction");
        for (size_t i = 0; i < *count; i++) if (dirs[i] == dir) return fail(bp, MMD_SYNTAX, at, limit, "duplicate arrow direction");
        dirs[(*count)++] = dir;
        bp->p.pos = at + len;
        skip_spaces(&bp->p);
        at = bp->p.pos;
        if (at < limit && bp->p.s[at] == ',') { bp->p.pos = at + 1; after_comma = 1; continue; }
        if (at < limit && bp->p.s[at] == ')') break;
        return fail(bp, MMD_SYNTAX, at, limit, "invalid arrow direction list");
    }
    if (*count == 0) return fail(bp, MMD_SYNTAX, at, limit, "empty arrow directions");
    if (bp->p.pos >= limit || bp->p.s[bp->p.pos] != ')') return fail(bp, MMD_SYNTAX, bp->p.pos, limit, "missing arrow direction close");
    bp->p.pos++;
    return MMD_OK;
}static MmdStatus parse_shape_label(BlockParser *bp, size_t at, size_t line, MmdShape *shape, char **label, MmdSpan *label_span, MmdSpan *shape_span);
static MmdStatus parse_columns(BlockParser *bp, size_t at, size_t line, MmdBlockColumns *out);
static MmdStatus parse_space(BlockParser *bp, size_t at, size_t line);
static MmdStatus parse_block_start(BlockParser *bp, size_t at, size_t line);
static MmdStatus parse_end(BlockParser *bp, size_t at, size_t line);
static MmdStatus parse_style(BlockParser *bp, size_t at, size_t line);
static MmdStatus parse_edge_statement(BlockParser *bp, size_t at, size_t line, int *found);
static MmdStatus parse_node(BlockParser *bp, size_t at, size_t line);
static MmdStatus parse_statement(BlockParser *bp, size_t at, size_t line);
static MmdStatus parse_body(BlockParser *bp);
static MmdStatus parse_header(BlockParser *bp);

typedef struct { const char *open; const char *close; MmdShape shape; } ShapeCandidate;
static const ShapeCandidate shape_candidates[] = {
    {"(((", ")))" , MMD_DOUBLE_CIRCLE},
    {"([", "])" , MMD_STADIUM},
    {"[[", "]]" , MMD_SUBROUTINE},
    {"[(", ")]" , MMD_CYLINDER},
    {"((", "))" , MMD_CIRCLE},
    {"{{", "}}" , MMD_HEXAGON},
    {"[/", "/]" , MMD_PARALLELOGRAM},
    {"[/", "\\]" , MMD_TRAPEZOID},
    {"[\\", "\\]" , MMD_PARALLELOGRAM_ALT},
    {"[\\", "/]" , MMD_TRAPEZOID_ALT},
    {">", "]" , MMD_ASYMMETRIC},
    {"{", "}" , MMD_DIAMOND},
    {"(", ")" , MMD_ROUNDED_RECT},
    {"[", "]" , MMD_RECT}
};

static MmdStatus parse_shape_label(BlockParser *bp, size_t at, size_t line, MmdShape *shape, char **label, MmdSpan *label_span, MmdSpan *shape_span) {
    int multi_open = 0;
    int have_fail = 0;
    size_t fail_at = 0;
    for (size_t ci = 0; ci < sizeof(shape_candidates) / sizeof(shape_candidates[0]); ci++) {
        const ShapeCandidate *c = &shape_candidates[ci];
        if (!match_at(&bp->p, at, c->open)) continue;
        if (strlen(c->open) > 1) multi_open = 1;
        else if (multi_open) continue;
        if (!have_fail) { have_fail = 1; fail_at = at; }
        size_t content = at + strlen(c->open);
        size_t close_at = 0;
        if (content < line && bp->p.s[content] == '"') {
            size_t q = content + 1;
            while (q < line) {
                if (bp->p.s[q] == 92 && q + 1 < line) q += 2;
                else if (bp->p.s[q] == '"') break;
                else q++;
            }
            if (q >= line) return fail(bp, MMD_SYNTAX, at, line, "unclosed label");
            size_t label_end = q + 1;
            if (!match_at(&bp->p, label_end, c->close)) continue;
            char *lab = copy_quoted(&bp->p, content + 1, q);
            if (!lab) return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory");
            *label = lab; label_span->begin = content; label_span->end = label_end; shape_span->begin = at; shape_span->end = label_end + strlen(c->close); *shape = c->shape; return MMD_OK;
        }
        if (!find_close(&bp->p, content, line, c->close, &close_at)) continue;
        size_t label_end = close_at;
        while (label_end > content && is_sp(bp->p.s[label_end - 1])) label_end--;
        size_t n = label_end - content;
        char *lab = (char *)malloc(n + 1);
        if (!lab) return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory");
        if (n) memcpy(lab, bp->p.s + content, n);
        lab[n] = 0;
        *label = lab; label_span->begin = content; label_span->end = label_end; shape_span->begin = at; shape_span->end = close_at + strlen(c->close); *shape = c->shape; return MMD_OK;
    }
    if (multi_open || have_fail) return fail(bp, MMD_SYNTAX, fail_at, line, "missing shape close");
    return fail(bp, MMD_SYNTAX, at, line, "unknown shape");
}
static MmdStatus skip_trailing_comment(BlockParser *bp, size_t line) { skip_spaces(&bp->p); if (bp->p.pos + 1 < line && bp->p.s[bp->p.pos] == '%' && bp->p.s[bp->p.pos + 1] == '%') { if (directive_comment(&bp->p, bp->p.pos)) return fail(bp, MMD_UNSUPPORTED, bp->p.pos, line, "unsupported directive"); bp->p.pos = skip_comment(&bp->p, bp->p.pos); } skip_spaces(&bp->p); if (bp->p.pos < line && bp->p.s[bp->p.pos] == ';') return MMD_OK; if (bp->p.pos < line) return fail(bp, MMD_SYNTAX, bp->p.pos, line, "extra text"); return MMD_OK; }

static MmdStatus parse_columns(BlockParser *bp, size_t at, size_t line, MmdBlockColumns *out) {
    size_t start = at;
    bp->p.pos = at + 7;
    skip_spaces(&bp->p);
    size_t val = bp->p.pos;
    if (val < line && starts_word_at(&bp->p, val, "auto")) {
        out->has_spec = 1;
        out->is_auto = 1;
        out->count = 0;
        out->span.begin = start;
        out->span.end = val + 4;
        bp->p.pos = val + 4;
        return MMD_OK;
    }
    size_t b = val;
    while (val < line && bp->p.s[val] >= '0' && bp->p.s[val] <= '9') val++;
    if (b == val) return fail(bp, MMD_SYNTAX, start, line, "missing columns value");
    size_t n = 0;
    MmdStatus st = parse_size(bp, b, val, &n, MMD_MAX_BLOCK_COLUMNS);
    if (st != MMD_OK) return fail(bp, st, b, val, "invalid columns value");
    if (n == 0) return fail(bp, MMD_SYNTAX, b, val, "columns must be positive");
    out->has_spec = 1;
    out->is_auto = 0;
    out->count = n;
    out->span.begin = start;
    out->span.end = val;
    bp->p.pos = val;
    return MMD_OK;
}

static MmdStatus parse_space(BlockParser *bp, size_t at, size_t line) {
    size_t start = at;
    bp->p.pos = at + 5;
    skip_spaces(&bp->p);
    size_t width = 1;
    int width_spec = 0;
    MmdSpan width_span = {0, 0};
    if (bp->p.pos < line && bp->p.s[bp->p.pos] == ':') {
        bp->p.pos++;
        skip_spaces(&bp->p);
        size_t b = bp->p.pos;
        while (bp->p.pos < line && bp->p.s[bp->p.pos] >= '0' && bp->p.s[bp->p.pos] <= '9') bp->p.pos++;
        if (b == bp->p.pos) return fail(bp, MMD_SYNTAX, b, line, "missing space width");
        size_t n = 0;
        MmdStatus st = parse_size(bp, b, bp->p.pos, &n, MMD_MAX_BLOCK_WIDTH);
        if (st != MMD_OK) return fail(bp, st, b, bp->p.pos, "invalid space width");
        if (n == 0) return fail(bp, MMD_SYNTAX, b, bp->p.pos, "space width must be positive");
        width = n;
        width_spec = 1;
        width_span.begin = b;
        width_span.end = bp->p.pos;
    }
    if (bp->item_count >= MMD_MAX_BLOCK_ITEMS) return fail(bp, MMD_LIMIT, start, line, "too many block items");
    if (!ensure_item(bp)) return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory");
    size_t idx = bp->item_count++;
    memset(&bp->items[idx], 0, sizeof(bp->items[idx]));
    bp->items[idx].kind = MMD_BLOCK_ITEM_SPACE;
    bp->items[idx].parent = bp->depth > 0 ? bp->scope_stack[bp->depth - 1] : MMD_BLOCK_NO_PARENT;
    bp->items[idx].width = width;
    bp->items[idx].width_specified = width_spec;
    bp->items[idx].span.begin = start;
    bp->items[idx].span.end = bp->p.pos;
    bp->items[idx].width_span = width_span;
    bp->d->item_count = bp->item_count;
    return MMD_OK;
}
static MmdStatus parse_block_start(BlockParser *bp, size_t at, size_t line) {
    if (bp->depth >= (int)MMD_MAX_NESTING_DEPTH) return fail(bp, MMD_LIMIT, at, line, "nesting too deep");
    bp->p.pos = at + 5;
    skip_spaces(&bp->p);
    char *id = NULL;
    MmdSpan id_span = {0, 0};
    if (bp->p.pos < line && bp->p.s[bp->p.pos] == ':') {
        bp->p.pos++;
        skip_spaces(&bp->p);
        MmdStatus st = parse_id(bp, bp->p.pos, line, &id, &id_span);
        if (st != MMD_OK) return st;
    }
    if (id && find_item(bp, id) != MMD_BLOCK_NO_PARENT) { free(id); return fail(bp, MMD_SYNTAX, id_span.begin, id_span.end, "duplicate block id"); }
    char *label = NULL;
    MmdSpan label_span = {0, 0};
    if (bp->p.pos < line && bp->p.s[bp->p.pos] == '[') {
        bp->p.pos++;
        skip_spaces(&bp->p);
        MmdStatus st = parse_quoted_label(bp, bp->p.pos, line, &label, &label_span);
        if (st != MMD_OK) { free(id); return st; }
        bp->p.pos = label_span.end;
        skip_spaces(&bp->p);
        if (bp->p.pos >= line || bp->p.s[bp->p.pos] != ']') { free(id); free(label); return fail(bp, MMD_SYNTAX, bp->p.pos, line, "missing block label close"); }
        bp->p.pos++;
    }
    size_t width = 1; int width_spec = 0; MmdSpan width_span = {0, 0};
    if (bp->p.pos < line && bp->p.s[bp->p.pos] == ':') {
        bp->p.pos++;
        skip_spaces(&bp->p);
        size_t b = bp->p.pos;
        while (bp->p.pos < line && bp->p.s[bp->p.pos] >= '0' && bp->p.s[bp->p.pos] <= '9') bp->p.pos++;
        if (b == bp->p.pos) { free(id); free(label); return fail(bp, MMD_SYNTAX, b, line, "missing block width"); }
        MmdStatus st = parse_size(bp, b, bp->p.pos, &width, MMD_MAX_BLOCK_WIDTH);
        if (st != MMD_OK) { free(id); free(label); return fail(bp, st, b, bp->p.pos, "invalid block width"); }
        if (width == 0) { free(id); free(label); return fail(bp, MMD_SYNTAX, b, bp->p.pos, "block width must be positive"); }
        width_spec = 1; width_span.begin = b; width_span.end = bp->p.pos;
    }
    if (bp->item_count >= MMD_MAX_BLOCK_ITEMS) { free(id); free(label); return fail(bp, MMD_LIMIT, at, line, "too many block items"); }
    if (!ensure_item(bp)) { free(id); free(label); return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    size_t idx = bp->item_count++;
    memset(&bp->items[idx], 0, sizeof(bp->items[idx]));
    bp->items[idx].kind = MMD_BLOCK_ITEM_COMPOSITE;
    bp->items[idx].shape = MMD_RECT;
    bp->items[idx].id = id;
    bp->items[idx].label = label;
    bp->items[idx].parent = bp->depth ? bp->scope_stack[bp->depth - 1] : MMD_BLOCK_NO_PARENT;
    bp->items[idx].width = width;
    bp->items[idx].width_specified = width_spec;
    bp->items[idx].span.begin = at;
    bp->items[idx].span.end = line;
    bp->items[idx].id_span = id_span;
    bp->items[idx].label_span = label_span;
    bp->items[idx].width_span = width_span;
    bp->d->item_count = bp->item_count;
    if (bp->depth >= (int)MMD_MAX_NESTING_DEPTH) return fail(bp, MMD_LIMIT, at, line, "nesting too deep");
    MmdBlockColumns *cols = (MmdBlockColumns *)malloc(sizeof(*cols));
    if (!cols) return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory");
    memset(cols, 0, sizeof(*cols));
    bp->scope_stack[bp->depth] = idx;
    memset(&bp->scope_columns[bp->depth], 0, sizeof(bp->scope_columns[bp->depth]));
    bp->items[idx].columns = cols;
    bp->depth++;
    return MMD_OK;
}

static MmdStatus parse_end(BlockParser *bp, size_t at, size_t line) {
    if (bp->depth == 0) return fail(bp, MMD_SYNTAX, at, line, "unexpected end");
    bp->depth--;
    size_t idx = bp->scope_stack[bp->depth];
    MmdBlockColumns *cols = (MmdBlockColumns *)bp->items[idx].columns;
    if (!cols) {
        cols = (MmdBlockColumns *)malloc(sizeof(*cols));
        if (!cols) return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory");
        memset(cols, 0, sizeof(*cols));
        bp->items[idx].columns = cols;
    }
    *cols = bp->scope_columns[bp->depth];
    bp->items[idx].columns_span = bp->scope_columns[bp->depth].span;
    bp->items[idx].end_span.begin = at;
    bp->items[idx].end_span.end = at + 3;
    bp->items[idx].span.end = at + 3;
    bp->p.pos = at + 3;
    return MMD_OK;
}
static size_t style_body_end(BlockParser *bp, size_t start, size_t line) {
    size_t i = start; int q = 0;
    while (i < line) {
        char c = bp->p.s[i];
        if (q) { if (c == 92 && i + 1 < line) { i += 2; continue; } if (c == 34) q = 0; i++; continue; }
        if (c == 34) { q = 1; i++; continue; }
        if (c == 59) break;
        if (c == 37 && i + 1 < line && bp->p.s[i + 1] == 37) break;
        i++;
    }
    while (i > start && is_sp(bp->p.s[i - 1])) i--;
    return i;
}

static MmdStatus parse_style(BlockParser *bp, size_t at, size_t line) {
    if (bp->style_count >= MMD_MAX_BLOCK_STYLES) return fail(bp, MMD_LIMIT, at, line, "too many styles");
    if (!ensure_style(bp)) return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory");
    MmdBlockStyle st; memset(&st, 0, sizeof(st)); st.span.begin = at;
    bp->p.pos = at + 5; skip_spaces(&bp->p);
    if (bp->p.pos >= line) return fail(bp, MMD_SYNTAX, at, line, "missing style target");
    char *target = NULL; MmdSpan tspan = {0, 0};
    MmdStatus s = parse_id(bp, bp->p.pos, line, &target, &tspan); if (s != MMD_OK) return s;
    if (bp->p.pos >= line || !is_sp(bp->p.s[bp->p.pos])) { free(target); return fail(bp, MMD_SYNTAX, at, line, "missing style body"); }
    skip_spaces(&bp->p); size_t body_start = bp->p.pos; size_t body_end = style_body_end(bp, body_start, line);
    if (body_start >= line || body_end == body_start) { free(target); return fail(bp, MMD_SYNTAX, at, line, "missing style body"); }
    char *text = mmd_chart_copy_range(&bp->p, body_start, body_end); if (!text) { free(target); return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    st.target = target; st.target_span = tspan; st.text = text; st.text_span.begin = body_start; st.text_span.end = body_end; st.kind = MMD_BLOCK_STYLE_STYLE; st.span.end = body_end;
    bp->styles[bp->style_count++] = st; bp->d->style_count = bp->style_count; bp->p.pos = body_end; return MMD_OK;
}

static MmdStatus parse_class_def(BlockParser *bp, size_t at, size_t line) {
    if (bp->style_count >= MMD_MAX_BLOCK_STYLES) return fail(bp, MMD_LIMIT, at, line, "too many styles");
    if (!ensure_style(bp)) return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory");
    MmdBlockStyle st; memset(&st, 0, sizeof(st)); st.span.begin = at;
    bp->p.pos = at + 8; skip_spaces(&bp->p);
    char *name = NULL; MmdSpan nspan = {0, 0};
    MmdStatus s = parse_id(bp, bp->p.pos, line, &name, &nspan); if (s != MMD_OK) return s;
    if (bp->p.pos >= line || !is_sp(bp->p.s[bp->p.pos])) { free(name); return fail(bp, MMD_SYNTAX, at, line, "missing classDef body"); }
    skip_spaces(&bp->p); size_t body_start = bp->p.pos; size_t body_end = style_body_end(bp, body_start, line);
    if (body_start >= line || body_end == body_start) { free(name); return fail(bp, MMD_SYNTAX, at, line, "missing classDef body"); }
    char *text = mmd_chart_copy_range(&bp->p, body_start, body_end); if (!text) { free(name); return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    st.class_name = name; st.class_span = nspan; st.text = text; st.text_span.begin = body_start; st.text_span.end = body_end; st.kind = MMD_BLOCK_STYLE_CLASS_DEF; st.span.end = body_end;
    bp->styles[bp->style_count++] = st; bp->d->style_count = bp->style_count; bp->p.pos = body_end; return MMD_OK;
}

static MmdStatus parse_class_assign(BlockParser *bp, size_t at, size_t line) {
    bp->p.pos = at + 5; skip_spaces(&bp->p);
    size_t first = bp->style_count;
    while (1) {
        char *id = NULL; MmdSpan id_span = {0, 0};
        MmdStatus s = parse_id(bp, bp->p.pos, line, &id, &id_span); if (s != MMD_OK) return s;
        if (bp->style_count >= MMD_MAX_BLOCK_STYLES) { free(id); return fail(bp, MMD_LIMIT, id_span.begin, id_span.end, "too many styles"); }
        if (!ensure_style(bp)) { free(id); return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        MmdBlockStyle st; memset(&st, 0, sizeof(st)); st.kind = MMD_BLOCK_STYLE_CLASS_ASSIGN; st.target = id; st.target_span = id_span; st.span.begin = at; st.span.end = id_span.end;
        bp->styles[bp->style_count++] = st; bp->d->style_count = bp->style_count;
        skip_spaces(&bp->p);
        if (bp->p.pos < line && bp->p.s[bp->p.pos] == 44) { bp->p.pos++; skip_spaces(&bp->p); continue; }
        break;
    }
    skip_spaces(&bp->p);
    char *cname = NULL; MmdSpan cspan = {0, 0};
    MmdStatus s = parse_id(bp, bp->p.pos, line, &cname, &cspan); if (s != MMD_OK) return s;
    for (size_t i = first; i < bp->style_count; i++) {
        bp->styles[i].span.end = cspan.end; bp->styles[i].class_span = cspan;
        bp->styles[i].class_name = mmd_chart_copy_range(&bp->p, cspan.begin, cspan.end);
        if (!bp->styles[i].class_name) { free(cname); return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    }
    free(cname); bp->p.pos = cspan.end; return MMD_OK;
}
typedef struct { char *id; MmdSpan id_span; int has_shape; MmdShape shape; char *label; MmdSpan label_span; MmdSpan shape_span; size_t idx; } Endpoint;

static void endpoint_clear(Endpoint *e) { if (!e) return; free(e->id); free(e->label); e->id = NULL; e->label = NULL; }

static int edge_operator_at(BlockParser *bp, size_t at, size_t line) { if (at >= line) return 0; return match_at(&bp->p, at, "<-->") || match_at(&bp->p, at, "-->") || match_at(&bp->p, at, "---") || match_at(&bp->p, at, "--"); }

static MmdStatus parse_endpoint(BlockParser *bp, size_t at, size_t line, Endpoint *e) {
    memset(e, 0, sizeof(*e)); e->idx = MMD_BLOCK_NO_PARENT;
    MmdStatus s = parse_id(bp, at, line, &e->id, &e->id_span); if (s != MMD_OK) return s;
    skip_spaces(&bp->p);
    if (bp->p.pos < line) { char c = bp->p.s[bp->p.pos]; if (c == '(' || c == '[' || c == '{' || c == '>') { s = parse_shape_label(bp, bp->p.pos, line, &e->shape, &e->label, &e->label_span, &e->shape_span); if (s != MMD_OK) { free(e->id); e->id = NULL; return s; } e->has_shape = 1; bp->p.pos = e->shape_span.end; } }
    return MMD_OK;
}

static MmdStatus register_endpoint(BlockParser *bp, Endpoint *e, size_t line) { (void)line;
    if (!e->has_shape) return MMD_OK;
    size_t fi = find_item(bp, e->id);
    if (fi == MMD_BLOCK_NO_PARENT) {
        if (bp->item_count >= MMD_MAX_BLOCK_ITEMS) { free(e->id); free(e->label); e->id = NULL; e->label = NULL; return fail(bp, MMD_LIMIT, e->id_span.begin, e->id_span.end, "too many block items"); }
        if (!ensure_item(bp)) { free(e->id); free(e->label); e->id = NULL; e->label = NULL; return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        MmdBlockItem it; memset(&it, 0, sizeof(it));
        it.kind = MMD_BLOCK_ITEM_NORMAL; it.shape = e->shape; it.id = e->id; it.label = e->label;
        it.parent = bp->depth > 0 ? bp->scope_stack[bp->depth - 1] : MMD_BLOCK_NO_PARENT;
        it.width = 1; it.width_specified = 0;
        it.span.begin = e->id_span.begin; it.span.end = e->shape_span.end;
        it.id_span = e->id_span; it.label_span = e->label_span; it.shape_span = e->shape_span;
        e->idx = bp->item_count; bp->items[bp->item_count++] = it; bp->d->item_count = bp->item_count;
        e->id = NULL; e->label = NULL;
    } else {
        size_t current_parent = bp->depth > 0 ? bp->scope_stack[bp->depth - 1] : MMD_BLOCK_NO_PARENT;
        if (bp->items[fi].kind == MMD_BLOCK_ITEM_COMPOSITE || bp->items[fi].parent != current_parent) { free(e->id); free(e->label); e->id = NULL; e->label = NULL; return fail(bp, MMD_SYNTAX, e->id_span.begin, e->id_span.end, "conflicting block item"); }
        if (bp->items[fi].kind == MMD_BLOCK_ITEM_ARROW || bp->items[fi].direction_count > 0) { free(e->id); free(e->label); e->id = NULL; e->label = NULL; return fail(bp, MMD_SYNTAX, e->shape_span.begin, e->shape_span.end, "conflicting block item"); }
        if (bp->items[fi].label && e->label && strcmp(bp->items[fi].label, e->label) != 0) { free(e->id); free(e->label); e->id = NULL; e->label = NULL; return fail(bp, MMD_SYNTAX, e->label_span.begin, e->label_span.end, "conflicting block item"); }
        if (bp->items[fi].shape_span.begin != bp->items[fi].shape_span.end && bp->items[fi].shape != e->shape) { free(e->id); free(e->label); e->id = NULL; e->label = NULL; return fail(bp, MMD_SYNTAX, e->shape_span.begin, e->shape_span.end, "conflicting block item"); }
        if (bp->items[fi].label) { free(e->label); e->label = NULL; } else { bp->items[fi].label = e->label; e->label = NULL; }
        bp->items[fi].kind = MMD_BLOCK_ITEM_NORMAL; bp->items[fi].shape = e->shape;
        bp->items[fi].label_span = e->label_span; bp->items[fi].shape_span = e->shape_span;
        free(e->id); e->id = NULL; e->idx = fi;
    }
    return MMD_OK;
}

static int ensure_pending_edge(BlockParser *bp) {
    if (bp->pending_edge_count >= MMD_MAX_BLOCK_EDGES) return 0;
    if (bp->pending_edge_count == bp->pending_edge_cap) {
        size_t cap = bp->pending_edge_cap ? bp->pending_edge_cap * 2 : 8;
        if (cap > MMD_MAX_BLOCK_EDGES) cap = MMD_MAX_BLOCK_EDGES;
        PendingEdge *tmp = (PendingEdge *)realloc(bp->pending_edges, cap * sizeof(*tmp));
        if (!tmp) return 0;
        bp->pending_edges = tmp; bp->pending_edge_cap = cap;
    }
    return 1;
}

static void free_pending_edges(BlockParser *bp) {
    if (!bp->pending_edges) return;
    for (size_t i = 0; i < bp->pending_edge_count; i++) {
        free(bp->pending_edges[i].from_id); free(bp->pending_edges[i].to_id); free(bp->pending_edges[i].label);
    }
    free(bp->pending_edges); bp->pending_edges = NULL; bp->pending_edge_count = 0; bp->pending_edge_cap = 0;
}

static MmdStatus parse_edge_operator(BlockParser *bp, size_t at, size_t line, MmdBlockEdgeKind *kind, char **label, MmdSpan *label_span, size_t *op_end) {
    *label = NULL; label_span->begin = label_span->end = 0;
    if (match_at(&bp->p, at, "<-->")) { *kind = MMD_BLOCK_EDGE_BIDIRECTIONAL; bp->p.pos = at + 4; }
    else if (match_at(&bp->p, at, "-->")) {
        *kind = MMD_BLOCK_EDGE_DIRECTED; bp->p.pos = at + 3;
        if (bp->p.pos < line && bp->p.s[bp->p.pos] == '|') {
            size_t open = bp->p.pos++; size_t q = bp->p.pos;
            while (q < line && bp->p.s[q] != '|') q++;
            if (q >= line) return fail(bp, MMD_SYNTAX, open, line, "unclosed edge label");
            *label = mmd_chart_copy_range(&bp->p, open + 1, q);
            if (!*label) return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory");
            label_span->begin = open; label_span->end = q + 1; bp->p.pos = q + 1;
        }
    }
    else if (match_at(&bp->p, at, "---")) { *kind = MMD_BLOCK_EDGE_UNDIRECTED; bp->p.pos = at + 3; }
    else if (match_at(&bp->p, at, "--")) {
        *kind = MMD_BLOCK_EDGE_DIRECTED; bp->p.pos = at + 2; skip_spaces(&bp->p);
        if (bp->p.pos < line && bp->p.s[bp->p.pos] == '"') { MmdStatus s = parse_quoted_label(bp, bp->p.pos, line, label, label_span); if (s != MMD_OK) return s; bp->p.pos = label_span->end; skip_spaces(&bp->p); }
        if (bp->p.pos >= line || !match_at(&bp->p, bp->p.pos, "-->")) { free(*label); return fail(bp, MMD_SYNTAX, bp->p.pos, line, "invalid edge operator"); }
        bp->p.pos += 3;
    }
    else return fail(bp, MMD_SYNTAX, at, line, "invalid edge operator");
    *op_end = bp->p.pos; return MMD_OK;
}

static MmdStatus parse_edge_statement(BlockParser *bp, size_t at, size_t line, int *found) {
    *found = 0;
    size_t old = bp->p.pos;
    Endpoint cur; memset(&cur, 0, sizeof(cur)); cur.idx = MMD_BLOCK_NO_PARENT;
    MmdStatus s = parse_endpoint(bp, at, line, &cur);
    if (s != MMD_OK) { endpoint_clear(&cur); if (s == MMD_NO_MEMORY) return s; bp->p.pos = old; return MMD_OK; }
    skip_spaces(&bp->p);
    if (!edge_operator_at(bp, bp->p.pos, line)) { endpoint_clear(&cur); bp->p.pos = old; return MMD_OK; }
    *found = 1;
    if (cur.has_shape) { s = register_endpoint(bp, &cur, line); if (s != MMD_OK) { endpoint_clear(&cur); return s; } }
    while (1) {
        if (bp->pending_edge_count >= MMD_MAX_BLOCK_EDGES) { endpoint_clear(&cur); return fail(bp, MMD_LIMIT, at, line, "too many edges"); }
        size_t op_start = bp->p.pos;
        char *label = NULL; MmdSpan label_span = {0, 0}; MmdBlockEdgeKind kind; size_t op_end = 0;
        s = parse_edge_operator(bp, op_start, line, &kind, &label, &label_span, &op_end);
        if (s != MMD_OK) { endpoint_clear(&cur); return s; }
        skip_spaces(&bp->p);
        Endpoint next; memset(&next, 0, sizeof(next)); next.idx = MMD_BLOCK_NO_PARENT;
        s = parse_endpoint(bp, bp->p.pos, line, &next);
        if (s != MMD_OK) { free(label); endpoint_clear(&cur); endpoint_clear(&next); return s; }
        if (next.has_shape) { s = register_endpoint(bp, &next, line); if (s != MMD_OK) { free(label); endpoint_clear(&cur); endpoint_clear(&next); return s; } }
        if (!ensure_pending_edge(bp)) { free(label); endpoint_clear(&cur); endpoint_clear(&next); return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        PendingEdge pe; memset(&pe, 0, sizeof(pe));
        pe.kind = kind; pe.label = label; pe.label_span = label_span; pe.span.begin = at;
        pe.span.end = next.has_shape ? next.shape_span.end : next.id_span.end;
        pe.op_span.begin = op_start; pe.op_span.end = op_end;
        pe.from_idx = cur.has_shape ? cur.idx : MMD_BLOCK_NO_PARENT;
        pe.to_idx = next.has_shape ? next.idx : MMD_BLOCK_NO_PARENT;
        pe.from_span = cur.id_span; pe.to_span = next.id_span;
        if (!cur.has_shape) { pe.from_id = mmd_chart_copy_range(&bp->p, cur.id_span.begin, cur.id_span.end); if (!pe.from_id) { free(label); endpoint_clear(&cur); endpoint_clear(&next); return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory"); } }
        if (!next.has_shape) { pe.to_id = mmd_chart_copy_range(&bp->p, next.id_span.begin, next.id_span.end); if (!pe.to_id) { free(pe.from_id); free(label); endpoint_clear(&cur); endpoint_clear(&next); return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory"); } }
        bp->pending_edges[bp->pending_edge_count++] = pe;
        skip_spaces(&bp->p);
        if (edge_operator_at(bp, bp->p.pos, line)) { endpoint_clear(&cur); cur = next; memset(&next, 0, sizeof(next)); continue; }
        endpoint_clear(&cur); endpoint_clear(&next); break;
    }
    return skip_trailing_comment(bp, line);
}

static MmdStatus resolve_pending_edges(BlockParser *bp) {
    for (size_t i = 0; i < bp->pending_edge_count; i++) {
        PendingEdge *pe = &bp->pending_edges[i];
        size_t fi = pe->from_idx;
        if (fi == MMD_BLOCK_NO_PARENT) { fi = find_item(bp, pe->from_id); if (fi == MMD_BLOCK_NO_PARENT) return fail(bp, MMD_SYNTAX, pe->from_span.begin, pe->from_span.end, "undefined block id"); }
        size_t ti = pe->to_idx;
        if (ti == MMD_BLOCK_NO_PARENT) { ti = find_item(bp, pe->to_id); if (ti == MMD_BLOCK_NO_PARENT) return fail(bp, MMD_SYNTAX, pe->to_span.begin, pe->to_span.end, "undefined block id"); }
        if (bp->edge_count >= MMD_MAX_BLOCK_EDGES) return fail(bp, MMD_LIMIT, pe->span.begin, pe->span.end, "too many edges");
        if (!ensure_edge(bp)) return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory");
        MmdBlockEdge e; memset(&e, 0, sizeof(e));
        e.from = fi; e.to = ti; e.kind = pe->kind; e.label = pe->label; e.span = pe->span;
        e.from_span = pe->from_span; e.to_span = pe->to_span; e.operator_span = pe->op_span; e.label_span = pe->label_span;
        bp->edges[bp->edge_count++] = e; bp->d->edge_count = bp->edge_count; pe->label = NULL;
    }
    free_pending_edges(bp); return MMD_OK;
}

static MmdStatus parse_inline_class(BlockParser *bp, size_t fi, MmdSpan id_span, size_t at, size_t line, int created) { /* part71_block_p2_84 */
    if (bp->style_count >= MMD_MAX_BLOCK_STYLES) return fail(bp, MMD_LIMIT, at, line, "too many styles");
    bp->p.pos = at;
    skip_spaces(&bp->p);
    at = bp->p.pos;
    char *class_name = NULL;
    MmdSpan class_span = {0, 0};
    MmdStatus s = parse_id(bp, at, line, &class_name, &class_span);
    if (s != MMD_OK) return s;
    if (!ensure_style(bp)) { free(class_name); return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    MmdBlockStyle st;
    memset(&st, 0, sizeof(st));
    st.kind = MMD_BLOCK_STYLE_INLINE_CLASS;
    st.target = mmd_chart_copy_range(&bp->p, id_span.begin, id_span.end); if (!st.target) { free(class_name); return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    st.class_name = class_name;
    st.text = NULL;
    st.span.begin = id_span.begin;
    st.span.end = class_span.end;
    st.target_span = id_span;
    st.class_span = class_span;
    bp->styles[bp->style_count++] = st;
    bp->d->style_count = bp->style_count;
    bp->p.pos = class_span.end;
    if (created) bp->items[fi].span.end = class_span.end;
    return MMD_OK;
}

static MmdStatus parse_node(BlockParser *bp, size_t at, size_t line) {
    char *id = NULL;
    MmdSpan id_span = {0, 0};
    MmdStatus s = parse_id(bp, at, line, &id, &id_span);
    if (s != MMD_OK) return s;
    size_t fi = find_item(bp, id);
    int created = 0; /* part70b_block_same_id */
    if (fi == MMD_BLOCK_NO_PARENT) {
        created = 1;
        if (bp->item_count >= MMD_MAX_BLOCK_ITEMS) { free(id); return fail(bp, MMD_LIMIT, id_span.begin, id_span.end, "too many block items"); }
        if (!ensure_item(bp)) { free(id); return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        MmdBlockItem it;
        memset(&it, 0, sizeof(it));
        it.kind = MMD_BLOCK_ITEM_NORMAL;
        it.shape = MMD_RECT;
        it.id = id;
        it.label = NULL;
        it.parent = bp->depth > 0 ? bp->scope_stack[bp->depth - 1] : MMD_BLOCK_NO_PARENT;
        it.width = 1;
        it.width_specified = 0;
        it.span.begin = id_span.begin;
        it.span.end = id_span.end;
        it.id_span = id_span;
        fi = bp->item_count;
        bp->items[bp->item_count++] = it;
        bp->d->item_count = bp->item_count;
    } else {
        size_t current_parent = bp->depth > 0 ? bp->scope_stack[bp->depth - 1] : MMD_BLOCK_NO_PARENT;
        if (bp->items[fi].kind == MMD_BLOCK_ITEM_COMPOSITE || bp->items[fi].parent != current_parent) { free(id); return fail(bp, MMD_SYNTAX, id_span.begin, id_span.end, "conflicting block item"); }
        free(id);
    }
    skip_spaces(&bp->p);
    if (bp->p.pos < line && bp->p.s[bp->p.pos] == '<') {
        size_t arrow_start = bp->p.pos;
        bp->p.pos++;
        skip_spaces(&bp->p);
        if (bp->p.pos >= line || bp->p.s[bp->p.pos] != '[') return fail(bp, MMD_SYNTAX, arrow_start, line, "missing arrow label bracket");
        bp->p.pos++;
        skip_spaces(&bp->p);
        char *label = NULL;
        MmdSpan label_span = {0, 0};
        s = parse_quoted_label(bp, bp->p.pos, line, &label, &label_span);
        if (s != MMD_OK) return s;
        bp->p.pos = label_span.end;
        skip_spaces(&bp->p);
        if (bp->p.pos >= line || bp->p.s[bp->p.pos] != ']') { free(label); return fail(bp, MMD_SYNTAX, bp->p.pos, line, "missing arrow label close"); }
        bp->p.pos++;
        skip_spaces(&bp->p);
        if (bp->p.pos >= line || bp->p.s[bp->p.pos] != '>') { free(label); return fail(bp, MMD_SYNTAX, bp->p.pos, line, "missing arrow close"); }
        bp->p.pos++;
        skip_spaces(&bp->p);
        MmdBlockArrowDirection dirs[MMD_MAX_BLOCK_DIRECTIONS];
        size_t dir_count = 0;
        s = parse_arrow_directions(bp, bp->p.pos, line, dirs, &dir_count);
        if (s != MMD_OK) { free(label); return s; }
        MmdBlockArrowDirection *alloc_dirs = NULL;
        if (dir_count > 0) {
            alloc_dirs = (MmdBlockArrowDirection *)malloc(dir_count * sizeof(*alloc_dirs));
            if (!alloc_dirs) { free(label); return fail(bp, MMD_NO_MEMORY, 0, 0, "out of memory"); }
            memcpy(alloc_dirs, dirs, dir_count * sizeof(*alloc_dirs));
        }
        if (bp->items[fi].shape_span.begin != bp->items[fi].shape_span.end) { free(label); free(alloc_dirs); return fail(bp, MMD_SYNTAX, arrow_start, bp->p.pos, "conflicting block item"); }
        int had_label = bp->items[fi].label != NULL;
        int had_dirs = bp->items[fi].direction_count > 0;
        if (had_label && label && strcmp(bp->items[fi].label, label) != 0) { free(label); free(alloc_dirs); return fail(bp, MMD_SYNTAX, label_span.begin, label_span.end, "conflicting block item"); }
        if (had_dirs && dir_count > 0) {
            int same = bp->items[fi].direction_count == dir_count;
            if (same) {
                for (size_t di = 0; di < dir_count; di++) {
                    int found = 0;
                    for (size_t dj = 0; dj < bp->items[fi].direction_count; dj++) {
                        if (bp->items[fi].directions[dj] == dirs[di]) { found = 1; break; }
                    }
                    if (!found) { same = 0; break; }
                }
            }
            if (!same) { free(label); free(alloc_dirs); return fail(bp, MMD_SYNTAX, arrow_start, bp->p.pos, "conflicting block item"); }
        }
        if (had_label) { free(label); label = NULL; }
        if (had_dirs) { free(alloc_dirs); alloc_dirs = NULL; }
        bp->items[fi].kind = MMD_BLOCK_ITEM_ARROW;
        bp->items[fi].shape = MMD_RECT;
        if (label) bp->items[fi].label = label;
        if (!had_label) bp->items[fi].label_span = label_span;
        if (alloc_dirs) { bp->items[fi].directions = alloc_dirs; bp->items[fi].direction_count = dir_count; }
        if (created) bp->items[fi].span.end = bp->p.pos;
    }
    skip_spaces(&bp->p);
    if (bp->p.pos < line) {
        char c = bp->p.s[bp->p.pos];
        if (c == '(' || c == '[' || c == '{' || c == '>') {
            MmdShape shape = MMD_RECT;
            char *label = NULL;
            MmdSpan label_span = {0, 0};
            MmdSpan shape_span = {0, 0};
            s = parse_shape_label(bp, bp->p.pos, line, &shape, &label, &label_span, &shape_span);
            if (s != MMD_OK) return s;
            bp->p.pos = shape_span.end;
            int had_label = bp->items[fi].label != NULL;
            if (bp->items[fi].direction_count > 0) { free(label); return fail(bp, MMD_SYNTAX, shape_span.begin, shape_span.end, "conflicting block item"); }
            if (had_label && label && strcmp(bp->items[fi].label, label) != 0) { free(label); return fail(bp, MMD_SYNTAX, label_span.begin, label_span.end, "conflicting block item"); }
            if (bp->items[fi].shape_span.begin != bp->items[fi].shape_span.end && bp->items[fi].shape != shape) { free(label); return fail(bp, MMD_SYNTAX, shape_span.begin, shape_span.end, "conflicting block item"); }
            if (had_label) { free(label); label = NULL; }
            bp->items[fi].kind = MMD_BLOCK_ITEM_NORMAL;
            bp->items[fi].shape = shape;
            if (label) bp->items[fi].label = label;
            if (!had_label) bp->items[fi].label_span = label_span;
            if (bp->items[fi].shape_span.begin == bp->items[fi].shape_span.end) bp->items[fi].shape_span = shape_span;
            if (created) bp->items[fi].span.end = shape_span.end;
        }
    }
    skip_spaces(&bp->p);
    if (bp->p.pos + 2 < line && bp->p.s[bp->p.pos] == ':' && bp->p.s[bp->p.pos + 1] == ':' && bp->p.s[bp->p.pos + 2] == ':') {
        s = parse_inline_class(bp, fi, id_span, bp->p.pos + 3, line, created);
        if (s != MMD_OK) return s;
    }
    skip_spaces(&bp->p);
    if (bp->p.pos < line && bp->p.s[bp->p.pos] == ':') {
        bp->p.pos++;
        skip_spaces(&bp->p);
        size_t b = bp->p.pos;
        while (bp->p.pos < line && bp->p.s[bp->p.pos] >= '0' && bp->p.s[bp->p.pos] <= '9') bp->p.pos++;
        if (b == bp->p.pos) return fail(bp, MMD_SYNTAX, b, line, "missing width");
        size_t w = 0;
        s = parse_size(bp, b, bp->p.pos, &w, MMD_MAX_BLOCK_WIDTH);
        if (s != MMD_OK) return fail(bp, s, b, bp->p.pos, "invalid width");
        if (w == 0) return fail(bp, MMD_SYNTAX, b, bp->p.pos, "width must be positive");
        if (bp->items[fi].width_specified && bp->items[fi].width != w) return fail(bp, MMD_SYNTAX, b, bp->p.pos, "conflicting block item");
        bp->items[fi].width = w;
        bp->items[fi].width_specified = 1;
        bp->items[fi].width_span.begin = b;
        bp->items[fi].width_span.end = bp->p.pos;
        if (created) bp->items[fi].span.end = bp->p.pos;
    }
    skip_spaces(&bp->p);
    if (bp->p.pos + 2 < line && bp->p.s[bp->p.pos] == ':' && bp->p.s[bp->p.pos + 1] == ':' && bp->p.s[bp->p.pos + 2] == ':') {
        s = parse_inline_class(bp, fi, id_span, bp->p.pos + 3, line, created);
        if (s != MMD_OK) return s;
    }
    return MMD_OK;
}

/* part61_block_multi_statement */
static MmdStatus parse_statement(BlockParser *bp, size_t at, size_t line) {
    if (starts_word_at(&bp->p, at, "columns")) {
        MmdBlockColumns cols;
        memset(&cols, 0, sizeof(cols));
        MmdStatus s = parse_columns(bp, at, line, &cols);
        if (s != MMD_OK) return s;
        if (bp->depth > 0) bp->scope_columns[bp->depth - 1] = cols;
        else bp->d->root_columns = cols;
        return skip_trailing_comment(bp, line);
    }
    if (starts_word_at(&bp->p, at, "space")) {
        MmdStatus s = parse_space(bp, at, line);
        if (s != MMD_OK) return s;
        return MMD_OK;
    }
    if (starts_word_at(&bp->p, at, "block")) {
        MmdStatus s = parse_block_start(bp, at, line);
        if (s != MMD_OK) return s;
        return skip_trailing_comment(bp, line);
    }
    if (starts_word_at(&bp->p, at, "end")) {
        MmdStatus s = parse_end(bp, at, line);
        if (s != MMD_OK) return s;
        return skip_trailing_comment(bp, line);
    }
    if (starts_word_at(&bp->p, at, "style")) {
        MmdStatus s = parse_style(bp, at, line);
        if (s != MMD_OK) return s;
        return skip_trailing_comment(bp, line);
    }
    if (starts_word_at(&bp->p, at, "classDef")) {
        MmdStatus s = parse_class_def(bp, at, line);
        if (s != MMD_OK) return s;
        return skip_trailing_comment(bp, line);
    }
    if (starts_word_at(&bp->p, at, "class")) {
        MmdStatus s = parse_class_assign(bp, at, line);
        if (s != MMD_OK) return s;
        return skip_trailing_comment(bp, line);
    }

    int found = 0;
    MmdStatus s = parse_edge_statement(bp, at, line, &found);
    if (s != MMD_OK) return s;
    if (found) return MMD_OK;
    size_t old = bp->p.pos;
    s = parse_node(bp, at, line);
    if (s != MMD_OK) return s;
    if (bp->p.pos == old) return fail(bp, MMD_SYNTAX, at, line, "empty statement");
    return MMD_OK;
}

static MmdStatus parse_body(BlockParser *bp) {
    while (bp->p.pos < bp->p.len) {
        MmdStatus ms = mmd_chart_parse_meta_lines(&bp->p, &bp->d->meta);
        if (ms != MMD_OK) return ms;
        if (bp->p.pos >= bp->p.len) break;
        skip_spaces(&bp->p);
        if (bp->p.pos + 1 < bp->p.len && bp->p.s[bp->p.pos] == '%' && bp->p.s[bp->p.pos + 1] == '%') {
            if (directive_comment(&bp->p, bp->p.pos)) return fail(bp, MMD_UNSUPPORTED, bp->p.pos, line_end_at(&bp->p, bp->p.pos), "unsupported directive");
            bp->p.pos = skip_comment(&bp->p, bp->p.pos);
        }
        if (bp->p.pos >= bp->p.len) break;
        if (bp->p.s[bp->p.pos] == 10 || bp->p.s[bp->p.pos] == 13) { mmd_chart_skip_line(&bp->p); continue; }
        size_t ls = bp->p.pos;
        size_t le = line_end_at(&bp->p, ls);
        while (bp->p.pos < le) {
            skip_spaces(&bp->p);
            if (bp->p.pos >= le) break;
            if (bp->p.pos + 1 < le && bp->p.s[bp->p.pos] == '%' && bp->p.s[bp->p.pos + 1] == '%') {
                if (directive_comment(&bp->p, bp->p.pos)) return fail(bp, MMD_UNSUPPORTED, bp->p.pos, le, "unsupported directive");
                bp->p.pos = skip_comment(&bp->p, bp->p.pos);
                continue;
            }
            if (bp->p.s[bp->p.pos] == ';') {
                bp->p.pos++;
                MmdStatus ms = mmd_chart_parse_meta_lines(&bp->p, &bp->d->meta);
                if (ms != MMD_OK) return ms;
                if (bp->p.pos >= bp->p.len) break;
                if (bp->p.pos > le) le = line_end_at(&bp->p, bp->p.pos);
                continue;
            }
            size_t old = bp->p.pos;
            MmdStatus s = parse_statement(bp, bp->p.pos, le);
            if (s != MMD_OK) return s;
            if (bp->p.pos == old) return fail(bp, MMD_SYNTAX, old, le, "empty statement");
        }
        if (bp->p.pos >= bp->p.len) break;
        bp->p.pos = le;
        mmd_chart_skip_line(&bp->p);
    }
    if (bp->depth > 0) return fail(bp, MMD_SYNTAX, bp->p.pos, bp->p.len, "unclosed block");
    return MMD_OK;
}

static MmdStatus parse_header(BlockParser *bp) {
    size_t at = bp->p.pos;
    if (match_at(&bp->p, at, "block-beta")) at += 10;
    else if (match_at(&bp->p, at, "block")) at += 5;
    else return fail(bp, MMD_SYNTAX, bp->p.pos, line_end_at(&bp->p, bp->p.pos), "bad block header");
    bp->p.pos = at;
    skip_spaces(&bp->p);
    if (bp->p.pos + 1 < bp->p.len && bp->p.s[bp->p.pos] == '%' && bp->p.s[bp->p.pos + 1] == '%') {
        if (directive_comment(&bp->p, bp->p.pos)) return fail(bp, MMD_UNSUPPORTED, bp->p.pos, line_end_at(&bp->p, bp->p.pos), "unsupported directive");
        bp->p.pos = skip_comment(&bp->p, bp->p.pos);
    }
    skip_spaces(&bp->p);
    if (bp->p.pos < bp->p.len && bp->p.s[bp->p.pos] != 10 && bp->p.s[bp->p.pos] != 13) return fail(bp, MMD_SYNTAX, bp->p.pos, line_end_at(&bp->p, bp->p.pos), "extra header text");
    mmd_chart_skip_line(&bp->p);
    return MMD_OK;
}

static MmdStatus resolve_styles(BlockParser *bp) {
    for (size_t i = 0; i < bp->style_count; i++) {
        if ((bp->styles[i].kind == MMD_BLOCK_STYLE_STYLE || bp->styles[i].kind == MMD_BLOCK_STYLE_CLASS_ASSIGN) && bp->styles[i].target) {
            if (find_item(bp, bp->styles[i].target) == MMD_BLOCK_NO_PARENT) return fail(bp, MMD_SYNTAX, bp->styles[i].target_span.begin, bp->styles[i].target_span.end, "undefined block id");
        }
    }
    return MMD_OK;
}

MmdStatus mmd_block_parse(const char *utf8, size_t length, size_t header_pos, MmdBlockDiagram **out, MmdDiagnostic *diag) {
    if (!out) return MMD_INVALID_ARGUMENT;
    *out = NULL;
    MmdBlockDiagram *d = (MmdBlockDiagram *)malloc(sizeof(*d));
    if (!d) { if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; }
    memset(d, 0, sizeof(*d));
    BlockParser bp;
    memset(&bp, 0, sizeof(bp));
    mmd_chart_parser_init(&bp.p, utf8, length, diag);
    bp.d = d;
    bp.p.pos = header_pos;
    MmdStatus s = parse_header(&bp);
    if (s != MMD_OK) { mmd_block_free(d); return s; }
    s = mmd_chart_parse_meta_lines(&bp.p, &d->meta);
    if (s != MMD_OK) { mmd_block_free(d); return s; }
    s = parse_body(&bp);
    if (s != MMD_OK) { free_pending_edges(&bp); mmd_block_free(d); return s; }
    if (bp.item_count == 0) { free_pending_edges(&bp); mmd_block_free(d); return mmd_chart_fail(&bp.p, MMD_SYNTAX, bp.p.pos, bp.p.len, "empty block"); }
    s = resolve_pending_edges(&bp);
    if (s != MMD_OK) { free_pending_edges(&bp); mmd_block_free(d); return s; }
    free_pending_edges(&bp);
    s = resolve_styles(&bp);
    if (s != MMD_OK) { mmd_block_free(d); return s; }
    *out = d;
    return MMD_OK;
}

void mmd_block_free(MmdBlockDiagram *d) {
    if (!d) return;
    for (size_t i = 0; i < d->item_count; i++) {
        free((void *)d->items[i].id);
        free((void *)d->items[i].label);
        free((void *)d->items[i].directions);
        free((void *)d->items[i].columns);
    }
    free((void *)d->items);
    for (size_t i = 0; i < d->edge_count; i++) free((void *)d->edges[i].label);
    free((void *)d->edges);
    for (size_t i = 0; i < d->style_count; i++) {
        free((void *)d->styles[i].target);
        free((void *)d->styles[i].class_name);
        free((void *)d->styles[i].text);
    }
    free((void *)d->styles);
    mmd_chart_free_meta(&d->meta);
    free(d);
}
