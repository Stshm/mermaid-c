#include "mermaid_parser.h"
#include "mermaid_chart_common.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    const char *s;
    size_t len;
    size_t pos;
    MmdDiagnostic *diag;
    MmdGraph *graph;
    MmdNode *nodes;
    MmdEdge *edges;
    size_t node_count, edge_count;
    size_t node_cap, edge_cap;
    MmdSubgraph *subgraphs;
    size_t subgraph_count, subgraph_cap;
    size_t subgraph_stack[MMD_MAX_NESTING_DEPTH];
    size_t subgraph_depth;
    size_t *subgraph_members[MMD_MAX_NODES];
    size_t subgraph_member_cap[MMD_MAX_NODES];
    MmdEndpointKind pending_from_kind;
    MmdEndpointKind pending_to_kind;
    size_t pending_from_subgraph;
    size_t pending_to_subgraph;
    MmdEdgeStyle pending_style;
    MmdArrowHead pending_arrow;
    size_t pending_length;
    char *pending_edge_id;
    MmdArrowHead pending_start_marker;
    MmdArrowHead pending_end_marker;
    int pending_invisible;
    MmdAttribute *pending_edge_attributes;
    size_t pending_edge_attribute_count;
    MmdSpan pending_label_span;
    MmdDirection top_direction;
    MmdStyle *styles;
    size_t style_count, style_cap;
    MmdClassDef *class_defs;
    size_t class_def_count, class_def_cap;
    MmdClassAssignment *class_assignments;
    size_t class_assignment_count, class_assignment_cap;
    MmdLinkStyle *link_styles;
    size_t link_style_count, link_style_cap;
    MmdClick *clicks;
    size_t click_count, click_cap;
    const char *frontmatter;
    MmdSpan frontmatter_span;
} P;

static void set_diag(P *p, size_t begin, size_t end, const char *msg) {
    if (p->diag) {
        p->diag->span.begin = begin;
        p->diag->span.end = end;
        p->diag->message = msg;
    }
}

static MmdStatus fail(P *p, MmdStatus st, size_t begin, size_t end, const char *msg) {
    set_diag(p, begin, end, msg);
    return st;
}

static char *copy_span(const char *s, size_t begin, size_t end) {
    size_t n = end - begin;
    char *t = (char *)malloc(n + 1);
    if (!t) return NULL;
    if (n) memcpy(t, s + begin, n);
    t[n] = '\0';
    return t;
}

static int is_id_start(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}

static int is_id_char(unsigned char c) {
    return is_id_start(c) || (c >= '0' && c <= '9');
}

static size_t scan_id_end(const P *p, size_t at) {
    while (at < p->len) {
        unsigned char c = (unsigned char)p->s[at];
        if (is_id_char(c)) {
            at++;
            continue;
        }
        if (c == '-' && at + 1 < p->len && is_id_char((unsigned char)p->s[at + 1])) {
            at++;
            continue;
        }
        break;
    }
    return at;
}

static int starts_with(const P *p, const char *lit) {
    size_t n = strlen(lit);
    if (p->pos + n > p->len) return 0;
    return memcmp(p->s + p->pos, lit, n) == 0;
}

static inline int starts_with_at(const P *p, size_t at, const char *lit) {
    size_t n = strlen(lit);
    if (at + n > p->len) return 0;
    return memcmp(p->s + at, lit, n) == 0;
}

static int is_separator_at(const P *p, size_t at) {
    if (at >= p->len) return 0;
    unsigned char c = (unsigned char)p->s[at];
    return c == '\n' || c == ';' || (c == '\r' && at + 1 < p->len && p->s[at + 1] == '\n');
}

static void skip_spaces(P *p) {
    while (p->pos < p->len) {
        unsigned char c = (unsigned char)p->s[p->pos];
        if (c == ' ' || c == '\t') p->pos++;
        else break;
    }
}

static int consume_separator(P *p) {
    if (p->pos >= p->len) return 0;
    unsigned char c = (unsigned char)p->s[p->pos];
    if (c == '\n') { p->pos++; return 1; }
    if (c == ';') { p->pos++; return 1; }
    if (c == '\r' && p->pos + 1 < p->len && p->s[p->pos + 1] == '\n') { p->pos += 2; return 1; }
    return 0;
}

static void skip_line_space(P *p) {
    skip_spaces(p);
    while (is_separator_at(p, p->pos) && p->s[p->pos] != ';') {
        consume_separator(p);
        skip_spaces(p);
    }
}

static size_t line_end_at(const P *p, size_t at) {
    while (at < p->len) {
        unsigned char c = (unsigned char)p->s[at];
        if (c == '\n' || c == '\r') break;
        at++;
    }
    return at;
}

static MmdStatus skip_blank_and_comments(P *p) {
    for (;;) {
        skip_spaces(p);
        if (p->pos >= p->len) return MMD_OK;
        if (consume_separator(p)) continue;
        if (p->pos + 1 < p->len && p->s[p->pos] == '%' && p->s[p->pos + 1] == '%') {
            if (p->pos + 2 < p->len && p->s[p->pos + 2] == '{') {
                size_t end = line_end_at(p, p->pos);
                return fail(p, MMD_UNSUPPORTED, p->pos, end, "unsupported config directive");
            }
            p->pos = line_end_at(p, p->pos);
            continue;
        }
        return MMD_OK;
    }
}
static MmdStatus validate_input(P *p) {
    size_t i = 0;
    if (p->len >= 3 && (unsigned char)p->s[0] == 0xEF && (unsigned char)p->s[1] == 0xBB && (unsigned char)p->s[2] == 0xBF) {
        i = 3;
    }
    while (i < p->len) {
        unsigned char c = (unsigned char)p->s[i];
        if (c == 0) {
            return fail(p, MMD_SYNTAX, i, i + 1, "embedded NUL");
        }
        if (c < 0x80) {
            if (c == '\r') {
                if (i + 1 < p->len && p->s[i + 1] == '\n') {
                    i += 2;
                } else {
                    i++;
                }
                continue;
            }
            if (c == '\n' || c == '\t') {
                i++;
                continue;
            }
            if (c < 0x20 || c == 0x7F) {
                return fail(p, MMD_SYNTAX, i, i + 1, "control character");
            }
            i++;
            continue;
        }
        size_t n;
        unsigned cp;
        if (c < 0xC2) {
            return fail(p, MMD_INVALID_UTF8, i, i + 1, "invalid UTF-8");
        }
        if (c < 0xE0) {
            n = 2;
            cp = c & 0x1F;
        } else if (c < 0xF0) {
            n = 3;
            cp = c & 0x0F;
        } else if (c < 0xF5) {
            n = 4;
            cp = c & 0x07;
        } else {
            return fail(p, MMD_INVALID_UTF8, i, i + 1, "invalid UTF-8");
        }
        if (i + n > p->len) {
            return fail(p, MMD_INVALID_UTF8, i, p->len, "truncated UTF-8");
        }
        for (size_t j = 1; j < n; j++) {
            unsigned char cc = (unsigned char)p->s[i + j];
            if ((cc & 0xC0) != 0x80) {
                return fail(p, MMD_INVALID_UTF8, i, i + j + 1, "invalid UTF-8");
            }
            cp = (cp << 6) | (cc & 0x3F);
        }
        if ((n == 2 && cp < 0x80) || (n == 3 && cp < 0x800) || (n == 4 && cp < 0x10000)) {
            return fail(p, MMD_INVALID_UTF8, i, i + n, "overlong UTF-8");
        }
        if (cp >= 0xD800 && cp <= 0xDFFF) {
            return fail(p, MMD_INVALID_UTF8, i, i + n, "surrogate UTF-8");
        }
        if (cp > 0x10FFFF) {
            return fail(p, MMD_INVALID_UTF8, i, i + n, "invalid UTF-8");
        }
        i += n;
    }
    return MMD_OK;
}

static inline void skip_bom(P *p) {
    if (p->len >= 3 && (unsigned char)p->s[0] == 0xEF && (unsigned char)p->s[1] == 0xBB && (unsigned char)p->s[2] == 0xBF) {
        p->pos = 3;
    }
}

static int ensure_node_cap(P *p) {
    if (p->node_count < p->node_cap) return 0;
    if (p->node_count >= MMD_MAX_NODES) return 1;
    size_t new_cap = p->node_cap ? p->node_cap * 2 : 16;
    if (new_cap > MMD_MAX_NODES) new_cap = MMD_MAX_NODES;
    MmdNode *nn = (MmdNode *)realloc(p->nodes, new_cap * sizeof(MmdNode));
    if (!nn) return 2;
    p->nodes = nn;
    p->node_cap = new_cap;
    return 0;
}

static int find_node(P *p, const char *id, size_t id_len, size_t *idx) {
    for (size_t i = 0; i < p->node_count; i++) {
        if (strlen(p->nodes[i].id) == id_len && memcmp(p->nodes[i].id, id, id_len) == 0) {
            *idx = i;
            return 1;
        }
    }
    return 0;
}

static int is_syntax_delim(unsigned char c) {
    return c == '[' || c == ']' || c == '(' || c == ')' || c == '{' || c == '}' || c == '|' || c == '"';
}

static int mmd_lower_eq(unsigned char a, unsigned char b) {
    if (a >= 'A' && a <= 'Z') a = (unsigned char)(a + 32);
    if (b >= 'A' && b <= 'Z') b = (unsigned char)(b + 32);
    return a == b;
}

static int mmd_is_br_tag_at(const char *s, size_t end, size_t i, size_t *out_len) {
    if (i >= end || s[i] != '<') return 0;
    size_t j = i + 1;
    if (j >= end || !mmd_lower_eq((unsigned char)s[j], 'b')) return 0;
    j++;
    if (j >= end || !mmd_lower_eq((unsigned char)s[j], 'r')) return 0;
    j++;
    if (j < end && s[j] == '/') {
        j++;
    } else if (j + 1 < end && s[j] == ' ' && s[j + 1] == '/') {
        j += 2;
    }
    if (j >= end || s[j] != '>') return 0;
    if (out_len) *out_len = j - i + 1;
    return 1;
}

static int mmd_label_has_unsupported_html(const char *s, size_t begin, size_t end) {
    for (size_t k = begin; k < end; k++) {
        if (s[k] != '<') continue;
        size_t br_len = 0;
        if (mmd_is_br_tag_at(s, end, k, &br_len)) {
            k += br_len - 1;
            continue;
        }
        if (k + 1 < end) {
            unsigned char n = (unsigned char)s[k + 1];
            if (n == '/' || (n >= 'A' && n <= 'Z') || (n >= 'a' && n <= 'z')) return 1;
        }
    }
    return 0;
}

static int mmd_label_is_markdown(const char *s, size_t begin, size_t end) {
    if (end < begin + 2) return 0;
    return s[begin] == '`' && s[end - 1] == '`';
}

static char *mmd_normalize_label_copy(const char *src, size_t begin, size_t end, int markdown) {
    size_t len = end > begin ? end - begin : 0;
    char *out = (char *)malloc(len + 1);
    if (!out) return NULL;
    size_t w = 0;
    int in_code = 0;
    for (size_t i = begin; i < end; ) {
        unsigned char c = (unsigned char)src[i];
        if (c == '`') {
            if (markdown) in_code = !in_code;
            out[w++] = (char)c;
            i++;
            continue;
        }
        if (c == '\r') {
            out[w++] = '\n';
            i++;
            if (i < end && src[i] == '\n') i++;
            continue;
        }
        if (c == '\n') {
            out[w++] = '\n';
            i++;
            continue;
        }
        if (!markdown || !in_code) {
            size_t br_len = 0;
            if (mmd_is_br_tag_at(src, end, i, &br_len)) {
                out[w++] = '\n';
                i += br_len;
                continue;
            }
        }
        out[w++] = (char)c;
        i++;
    }
    out[w] = '\0';
    return out;
}

static MmdStatus parse_node_label_seq(P *p, const char *close_seq, size_t close_len, char **out_label, size_t *out_end) {
    if (p->pos >= p->len) return fail(p, MMD_SYNTAX, p->pos, p->pos, "missing label");
    if (p->s[p->pos] == '"') {
        size_t start = p->pos + 1;
        size_t q = start;
        while (q < p->len) {
            unsigned char c = (unsigned char)p->s[q];
            if (c == '"') break;
            q++;
        }
        if (q >= p->len || p->s[q] != '"') return fail(p, MMD_SYNTAX, start, line_end_at(p, start), "unterminated quoted label");
        if (q - start > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, start, q, "label too long");
        if (mmd_label_has_unsupported_html(p->s, start, q)) return fail(p, MMD_UNSUPPORTED, start, q, "HTML label not supported");
        int markdown = mmd_label_is_markdown(p->s, start, q);
        char *t = mmd_normalize_label_copy(p->s, start, q, markdown);
        if (!t) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        p->pending_label_span.begin = start;
        p->pending_label_span.end = q;
        p->pos = q + 1;
        if (p->pos + close_len > p->len || memcmp(p->s + p->pos, close_seq, close_len) != 0) {
            free(t);
            return fail(p, MMD_SYNTAX, p->pos, p->pos, "missing closing delimiter");
        }
        p->pos += close_len;
        *out_label = t;
        *out_end = p->pos;
        return MMD_OK;
    }
    size_t start = p->pos;
    size_t i = start;
    size_t end = p->len;
    int found = 0;
    while (i < p->len) {
        unsigned char c = (unsigned char)p->s[i];
        if (i + close_len <= p->len && memcmp(p->s + i, close_seq, close_len) == 0) {
            end = i;
            p->pos = i + close_len;
            found = 1;
            break;
        }
        if (is_syntax_delim(c)) return fail(p, MMD_SYNTAX, i, i + 1, "syntax delimiter in unquoted label");
        i++;
    }
    if (!found) return fail(p, MMD_SYNTAX, start, line_end_at(p, start), "missing closing delimiter");
    while (start < end && (p->s[start] == ' ' || p->s[start] == '\t')) start++;
    while (end > start && (p->s[end - 1] == ' ' || p->s[end - 1] == '\t')) end--;
    if (end - start > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, start, end, "label too long");
    if (mmd_label_has_unsupported_html(p->s, start, end)) return fail(p, MMD_UNSUPPORTED, start, end, "HTML label not supported");
    int markdown = mmd_label_is_markdown(p->s, start, end);
    char *lab = mmd_normalize_label_copy(p->s, start, end, markdown);
    if (!lab) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    p->pending_label_span.begin = start;
    p->pending_label_span.end = end;
    *out_label = lab;
    *out_end = p->pos;
    return MMD_OK;
}

static MmdStatus parse_node_label(P *p, char close, int double_close, char **out_label, size_t *out_end) {
    if (p->pos >= p->len) return fail(p, MMD_SYNTAX, p->pos, p->pos, "missing label");
    if (p->s[p->pos] == '"') {
        size_t start = p->pos + 1;
        size_t q = start;
        while (q < p->len) {
            unsigned char c = (unsigned char)p->s[q];
            if (c == '\"') break;
            q++;
        }
        if (q >= p->len || p->s[q] != '\"') return fail(p, MMD_SYNTAX, start, line_end_at(p, start), "unterminated quoted label");
        if (q - start > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, start, q, "label too long");
        if (mmd_label_has_unsupported_html(p->s, start, q)) return fail(p, MMD_UNSUPPORTED, start, q, "HTML label not supported");
        int markdown = mmd_label_is_markdown(p->s, start, q);
        char *lab = mmd_normalize_label_copy(p->s, start, q, markdown);
        if (!lab) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        p->pos = q + 1;
        if (double_close) {
            if (p->pos + 1 >= p->len || p->s[p->pos] != close || p->s[p->pos + 1] != close) { free(lab); return fail(p, MMD_SYNTAX, p->pos, p->pos, "missing closing delimiter"); }
            p->pos += 2;
        } else {
            if (p->pos >= p->len || p->s[p->pos] != close) { free(lab); return fail(p, MMD_SYNTAX, p->pos, p->pos, "missing closing delimiter"); }
            p->pos++;
        }
        p->pending_label_span.begin = start;
        p->pending_label_span.end = q;
        *out_label = lab;
        *out_end = p->pos;
        return MMD_OK;
    }
    size_t start = p->pos;
    size_t i = start;
    size_t end = p->len;
    int found = 0;
    while (i < p->len) {
        unsigned char c = (unsigned char)p->s[i];
        if (double_close) {
            if (c == (unsigned char)close && i + 1 < p->len && p->s[i + 1] == close) {
                end = i;
                p->pos = i + 2;
                found = 1;
                break;
            }
        } else {
            if (c == (unsigned char)close) {
                end = i;
                p->pos = i + 1;
                found = 1;
                break;
            }
        }
        if (is_syntax_delim(c)) return fail(p, MMD_SYNTAX, i, i + 1, "syntax delimiter in unquoted label");
        i++;
    }
    if (!found) return fail(p, MMD_SYNTAX, start, line_end_at(p, start), "missing closing delimiter");
    while (start < end && (p->s[start] == ' ' || p->s[start] == '\t')) start++;
    while (end > start && (p->s[end - 1] == ' ' || p->s[end - 1] == '\t')) end--;
    if (end - start > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, start, end, "label too long");
    if (mmd_label_has_unsupported_html(p->s, start, end)) return fail(p, MMD_UNSUPPORTED, start, end, "HTML label not supported");
    int markdown = mmd_label_is_markdown(p->s, start, end);
    char *lab = mmd_normalize_label_copy(p->s, start, end, markdown);
    if (!lab) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    p->pending_label_span.begin = start;
    p->pending_label_span.end = end;
    *out_label = lab;
    *out_end = p->pos;
    return MMD_OK;
}

static int resolve_named_shape(const char *name, size_t len, MmdShape *out) {
    static const struct { const char *n; MmdShape s; } table[] = {
        { "rect", MMD_RECT }, { "proc", MMD_RECT }, { "process", MMD_RECT }, { "rectangle", MMD_RECT },
        { "stadium", MMD_STADIUM }, { "pill", MMD_STADIUM }, { "terminal", MMD_STADIUM },
        { "subroutine", MMD_SUBROUTINE }, { "fr-rect", MMD_SUBROUTINE }, { "framed-rectangle", MMD_SUBROUTINE }, { "subproc", MMD_SUBROUTINE }, { "subprocess", MMD_SUBROUTINE },
        { "cyl", MMD_CYLINDER }, { "cylinder", MMD_CYLINDER }, { "database", MMD_CYLINDER }, { "db", MMD_CYLINDER },
        { "diam", MMD_DIAMOND }, { "decision", MMD_DIAMOND }, { "diamond", MMD_DIAMOND }, { "question", MMD_DIAMOND },
        { "hex", MMD_HEXAGON }, { "hexagon", MMD_HEXAGON }, { "prepare", MMD_HEXAGON },
        { "rounded", MMD_ROUNDED_RECT }, { "event", MMD_ROUNDED_RECT },
        { "circle", MMD_CIRCLE }, { "circ", MMD_CIRCLE },
        { "dbl-circ", MMD_DOUBLE_CIRCLE }, { "double-circle", MMD_DOUBLE_CIRCLE },
        { "ellipse", MMD_ELLIPSE },
        { "lean-r", MMD_PARALLELOGRAM }, { "in-out", MMD_PARALLELOGRAM }, { "lean-right", MMD_PARALLELOGRAM },
        { "lean-l", MMD_PARALLELOGRAM_ALT }, { "lean-left", MMD_PARALLELOGRAM_ALT }, { "out-in", MMD_PARALLELOGRAM_ALT },
        { "trap-t", MMD_TRAPEZOID }, { "inv-trapezoid", MMD_TRAPEZOID }, { "manual", MMD_TRAPEZOID }, { "trapezoid-top", MMD_TRAPEZOID },
        { "trap-b", MMD_TRAPEZOID_ALT }, { "priority", MMD_TRAPEZOID_ALT }, { "trapezoid", MMD_TRAPEZOID_ALT }, { "trapezoid-bottom", MMD_TRAPEZOID_ALT },
        { "asymmetric", MMD_ASYMMETRIC },
        { "bang", MMD_NAMED },
        { "browser", MMD_NAMED }, { "window", MMD_NAMED },
        { "bucket", MMD_NAMED },
        { "notch-rect", MMD_NAMED }, { "card", MMD_NAMED }, { "notched-rectangle", MMD_NAMED },
        { "cloud", MMD_NAMED },
        { "hourglass", MMD_NAMED }, { "collate", MMD_NAMED },
        { "bolt", MMD_NAMED }, { "com-link", MMD_NAMED }, { "lightning-bolt", MMD_NAMED },
        { "brace", MMD_NAMED }, { "brace-l", MMD_NAMED }, { "comment", MMD_NAMED },
        { "brace-r", MMD_NAMED },
        { "braces", MMD_NAMED },
        { "console", MMD_NAMED },
        { "datastore", MMD_NAMED }, { "data-store", MMD_NAMED },
        { "delay", MMD_NAMED }, { "half-rounded-rectangle", MMD_NAMED },
        { "h-cyl", MMD_NAMED }, { "das", MMD_NAMED }, { "horizontal-cylinder", MMD_NAMED },
        { "lin-cyl", MMD_NAMED }, { "disk", MMD_NAMED }, { "lined-cylinder", MMD_NAMED },
        { "curv-trap", MMD_NAMED }, { "curved-trapezoid", MMD_NAMED }, { "display", MMD_NAMED },
        { "div-rect", MMD_NAMED }, { "div-proc", MMD_NAMED }, { "divided-process", MMD_NAMED }, { "divided-rectangle", MMD_NAMED },
        { "doc", MMD_NAMED }, { "document", MMD_NAMED },
        { "tri", MMD_NAMED }, { "extract", MMD_NAMED }, { "triangle", MMD_NAMED },
        { "folder", MMD_NAMED }, { "directory", MMD_NAMED },
        { "fork", MMD_NAMED }, { "join", MMD_NAMED },
        { "win-pane", MMD_NAMED }, { "internal-storage", MMD_NAMED }, { "window-pane", MMD_NAMED },
        { "f-circ", MMD_NAMED }, { "filled-circle", MMD_NAMED }, { "junction", MMD_NAMED },
        { "lin-doc", MMD_NAMED }, { "lined-document", MMD_NAMED },
        { "lin-rect", MMD_NAMED }, { "lin-proc", MMD_NAMED }, { "lined-process", MMD_NAMED }, { "lined-rectangle", MMD_NAMED }, { "shaded-process", MMD_NAMED },
        { "notch-pent", MMD_NAMED }, { "loop-limit", MMD_NAMED }, { "notched-pentagon", MMD_NAMED },
        { "flip-tri", MMD_NAMED }, { "flipped-triangle", MMD_NAMED }, { "manual-file", MMD_NAMED },
        { "sl-rect", MMD_NAMED }, { "manual-input", MMD_NAMED }, { "sloped-rectangle", MMD_NAMED },
        { "docs", MMD_NAMED }, { "documents", MMD_NAMED }, { "st-doc", MMD_NAMED }, { "stacked-document", MMD_NAMED },
        { "st-rect", MMD_NAMED }, { "processes", MMD_NAMED }, { "procs", MMD_NAMED }, { "stacked-rectangle", MMD_NAMED },
        { "odd", MMD_NAMED },
        { "flag", MMD_NAMED }, { "paper-tape", MMD_NAMED },
        { "person", MMD_NAMED },
        { "sm-circ", MMD_NAMED }, { "small-circle", MMD_NAMED }, { "start", MMD_NAMED },
        { "fr-circ", MMD_NAMED }, { "framed-circle", MMD_NAMED }, { "stop", MMD_NAMED },
        { "bow-rect", MMD_NAMED }, { "bow-tie-rectangle", MMD_NAMED }, { "stored-data", MMD_NAMED },
        { "cross-circ", MMD_NAMED }, { "crossed-circle", MMD_NAMED }, { "summary", MMD_NAMED },
        { "tag-doc", MMD_NAMED }, { "tagged-document", MMD_NAMED },
        { "tag-rect", MMD_NAMED }, { "tag-proc", MMD_NAMED }, { "tagged-rectangle", MMD_NAMED }, { "tagged-process", MMD_NAMED },
        { "text", MMD_NAMED },
        { NULL, MMD_RECT }
    };
    for (size_t i = 0; table[i].n; i++) {
        if (strlen(table[i].n) == len && memcmp(table[i].n, name, len) == 0) {
            *out = table[i].s;
            return 1;
        }
    }
    return 0;
}

static void free_node_attributes(MmdNode *n) {
    MmdAttribute *a = (MmdAttribute *)n->attributes;
    if (!a) return;
    for (size_t i = 0; i < n->attribute_count; i++) {
        if (a[i].key) free((void *)a[i].key);
        if (a[i].value) free((void *)a[i].value);
    }
    free(a);
    n->attributes = NULL;
    n->attribute_count = 0;
}

static MmdAttributeKind classify_attr_value(const char *s, size_t begin, size_t end, int quoted) {
    if (quoted) return MMD_ATTR_STRING;
    size_t n = end - begin;
    if (n == 4 && memcmp(s + begin, "true", 4) == 0) return MMD_ATTR_BOOL;
    if (n == 5 && memcmp(s + begin, "false", 5) == 0) return MMD_ATTR_BOOL;
    if (n > 0) {
        size_t i = begin;
        if (s[i] == '-' || s[i] == '+') i++;
        int digits = 0;
        for (; i < end; i++) {
            if (s[i] >= '0' && s[i] <= '9') digits = 1;
            else break;
        }
        if (digits && i == end) return MMD_ATTR_NUMBER;
    }
    return MMD_ATTR_NAME;
}

static int add_node_attribute(P *p, size_t idx, size_t key_begin, size_t key_end, size_t value_begin, size_t value_end, int quoted, size_t span_begin, size_t span_end) {
    MmdNode *n = &p->nodes[idx];
    size_t old_count = n->attribute_count;
    MmdAttribute *old = (MmdAttribute *)n->attributes;
    MmdAttribute *arr = (MmdAttribute *)malloc((old_count + 1) * sizeof(MmdAttribute));
    if (!arr) return 2;
    if (old_count) memcpy(arr, old, old_count * sizeof(MmdAttribute));
    char *kc = copy_span(p->s, key_begin, key_end);
    if (!kc) { free(arr); return 2; }
    char *vc = copy_span(p->s, value_begin, value_end);
    if (!vc) { free(kc); free(arr); return 2; }
    arr[old_count].key = kc;
    arr[old_count].value = vc;
    arr[old_count].kind = classify_attr_value(p->s, value_begin, value_end, quoted);
    arr[old_count].quoted = quoted;
    arr[old_count].span.begin = span_begin;
    arr[old_count].span.end = span_end;
    if (old) free(old);
    n->attributes = arr;
    n->attribute_count = old_count + 1;
    return 0;
}

static MmdStatus parse_inline_class(P *p, size_t node_idx);
static MmdStatus parse_node_impl(P *p, size_t *out_idx);
static MmdStatus parse_node(P *p, size_t *out_idx) {
    MmdStatus st = parse_node_impl(p, out_idx);
    if (st != MMD_OK) return st;
    return parse_inline_class(p, *out_idx);
}

static MmdStatus parse_node_impl(P *p, size_t *out_idx) {
    skip_spaces(p);
    if (p->pos >= p->len) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected node");
    size_t id_begin = p->pos;
    if (!is_id_start((unsigned char)p->s[p->pos])) return fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid node id");
    p->pos = scan_id_end(p, p->pos);
    size_t id_end = p->pos;
    size_t id_len = id_end - id_begin;
    if (id_len > MMD_MAX_ID_BYTES) return fail(p, MMD_LIMIT, id_begin, id_end, "id too long");
    if (id_len == 3 && memcmp(p->s + id_begin, "end", 3) == 0) return fail(p, MMD_UNSUPPORTED, id_begin, id_end, "reserved id");
    size_t idx = 0;
    if (!find_node(p, p->s + id_begin, id_len, &idx)) {
        int ec = ensure_node_cap(p);
        if (ec == 1) return fail(p, MMD_LIMIT, id_begin, id_end, "too many nodes");
        if (ec == 2) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        char *id = copy_span(p->s, id_begin, id_end);
        if (!id) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        char *default_label = copy_span(p->s, id_begin, id_end);
        if (!default_label) { free(id); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        idx = p->node_count++;
        if (p->subgraph_depth > 0) {
            size_t sg_idx = p->subgraph_stack[p->subgraph_depth - 1];
            size_t count = p->subgraphs[sg_idx].member_count;
            size_t cap = p->subgraph_member_cap[sg_idx];
            if (count >= cap) {
                size_t new_cap = cap ? cap * 2 : 16;
                if (new_cap > MMD_MAX_NODES) new_cap = MMD_MAX_NODES;
                if (count >= new_cap) { free(id); free(default_label); p->node_count--; return fail(p, MMD_LIMIT, id_begin, id_end, "too many subgraph members"); }
                size_t *nm = (size_t *)realloc(p->subgraph_members[sg_idx], new_cap * sizeof(size_t));
                if (!nm) { free(id); free(default_label); p->node_count--; return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
                p->subgraph_members[sg_idx] = nm;
                p->subgraph_member_cap[sg_idx] = new_cap;
            }
            p->subgraph_members[sg_idx][p->subgraphs[sg_idx].member_count++] = idx;
        }
        p->nodes[idx].id = id;
        p->nodes[idx].label = default_label;
        p->nodes[idx].shape = MMD_RECT;
        p->nodes[idx].shape_name = NULL;
        p->nodes[idx].label_format = MMD_LABEL_PLAIN;
        p->nodes[idx].first_span.begin = id_begin;
        p->nodes[idx].first_span.end = id_end;
        p->nodes[idx].definition_span.begin = id_begin;
        p->nodes[idx].definition_span.end = id_end;
        p->nodes[idx].attributes = NULL;
        p->nodes[idx].attribute_count = 0;
        p->nodes[idx].label_span.begin = id_begin;
        p->nodes[idx].label_span.end = id_end;
        p->nodes[idx].shape_span.begin = id_begin;
        p->nodes[idx].shape_span.end = id_end;
    }
    if (p->subgraph_depth > 0) {
        size_t sg_idx = p->subgraph_stack[p->subgraph_depth - 1];
        int already = 0;
        for (size_t mi = 0; mi < p->subgraphs[sg_idx].member_count; mi++) {
            if (p->subgraph_members[sg_idx] && p->subgraph_members[sg_idx][mi] == idx) { already = 1; break; }
        }
        if (!already) {
            size_t count = p->subgraphs[sg_idx].member_count;
            size_t cap = p->subgraph_member_cap[sg_idx];
            if (count >= cap) {
                size_t new_cap = cap ? cap * 2 : 16;
                if (new_cap > MMD_MAX_NODES) new_cap = MMD_MAX_NODES;
                if (count >= new_cap) return fail(p, MMD_LIMIT, id_begin, id_end, "too many subgraph members");
                size_t *nm = (size_t *)realloc(p->subgraph_members[sg_idx], new_cap * sizeof(size_t));
                if (!nm) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
                p->subgraph_members[sg_idx] = nm;
                p->subgraph_member_cap[sg_idx] = new_cap;
            }
            p->subgraph_members[sg_idx][count] = idx;
            p->subgraphs[sg_idx].member_count++;
        }
    }
    *out_idx = idx;
    if (p->pos < p->len) {
        unsigned char c = (unsigned char)p->s[p->pos];
        char *label = NULL;
        size_t end = p->pos;
        MmdShape shape = MMD_RECT;
        MmdStatus st;
        if (c == '>') {
            p->pos++;
            st = parse_node_label_seq(p, "]", 1, &label, &end);
            if (st != MMD_OK) return st;
            shape = MMD_ASYMMETRIC;
        } else if (c == '[') {
            if (p->pos + 1 < p->len && p->s[p->pos + 1] == '[') {
                p->pos += 2;
                st = parse_node_label_seq(p, "]]", 2, &label, &end);
                if (st != MMD_OK) return st;
                shape = MMD_SUBROUTINE;
            } else if (p->pos + 1 < p->len && p->s[p->pos + 1] == '(') {
                p->pos += 2;
                st = parse_node_label_seq(p, ")]", 2, &label, &end);
                if (st != MMD_OK) return st;
                shape = MMD_CYLINDER;
            } else if (p->pos + 1 < p->len && (p->s[p->pos + 1] == '/' || p->s[p->pos + 1] == (char)92)) {
                char open = p->s[p->pos + 1];
                char close_buf[3];
                const char *close_seq;
                if (open == '/') {
                    close_seq = "/]";
                } else {
                    close_buf[0] = (char)92;
                    close_buf[1] = ']';
                    close_buf[2] = 0;
                    close_seq = close_buf;
                }
                size_t q = p->pos + 2;
                int in_quote = 0;
                while (q < p->len) {
                    unsigned char qc = (unsigned char)p->s[q];
                    if (qc == (char)10 || qc == (char)13) break;
                    if (qc == (char)34) { in_quote = !in_quote; q++; continue; }
                    if (!in_quote && q + 1 < p->len) {
                        if (p->s[q] == (char)92 && p->s[q + 1] == ']') {
                            close_buf[0] = (char)92;
                            close_buf[1] = ']';
                            close_buf[2] = 0;
                            close_seq = close_buf;
                            break;
                        }
                        if (p->s[q] == '/' && p->s[q + 1] == ']') {
                            close_seq = "/]";
                            break;
                        }
                    }
                    q++;
                }
                p->pos += 2;
                st = parse_node_label_seq(p, close_seq, 2, &label, &end);
                if (st != MMD_OK) return st;
                if (open == '/') {
                    shape = (close_seq[0] == '/') ? MMD_PARALLELOGRAM : MMD_TRAPEZOID;
                } else {
                    shape = (close_seq[0] == (char)92) ? MMD_PARALLELOGRAM_ALT : MMD_TRAPEZOID_ALT;
                }
            } else {
                p->pos++;
                st = parse_node_label(p, ']', 0, &label, &end);
                if (st != MMD_OK) return st;
                shape = MMD_RECT;
            }
        } else if (c == '{') {
            if (p->pos + 1 < p->len && p->s[p->pos + 1] == '{') {
                p->pos += 2;
                st = parse_node_label_seq(p, "}}", 2, &label, &end);
                if (st != MMD_OK) return st;
                shape = MMD_HEXAGON;
            } else {
                p->pos++;
                st = parse_node_label(p, '}', 0, &label, &end);
                if (st != MMD_OK) return st;
                shape = MMD_DIAMOND;
            }
        } else if (c == '(') {
            if (p->pos + 2 < p->len && p->s[p->pos + 1] == '(' && p->s[p->pos + 2] == '(') {
                p->pos += 3;
                st = parse_node_label_seq(p, ")))", 3, &label, &end);
                if (st != MMD_OK) return st;
                shape = MMD_DOUBLE_CIRCLE;
            } else if (p->pos + 1 < p->len && p->s[p->pos + 1] == '(') {
                p->pos += 2;
                st = parse_node_label(p, ')', 1, &label, &end);
                if (st != MMD_OK) return st;
                shape = MMD_CIRCLE;
            } else if (p->pos + 1 < p->len && p->s[p->pos + 1] == '[') {
                p->pos += 2;
                st = parse_node_label_seq(p, "])", 2, &label, &end);
                if (st != MMD_OK) return st;
                shape = MMD_STADIUM;
            } else if (p->pos + 1 < p->len && p->s[p->pos + 1] == '-') {
                p->pos += 2;
                st = parse_node_label_seq(p, "-)", 2, &label, &end);
                if (st != MMD_OK) return st;
                shape = MMD_ELLIPSE;
            } else {
                p->pos++;
                st = parse_node_label(p, ')', 0, &label, &end);
                if (st != MMD_OK) return st;
                shape = MMD_ROUNDED_RECT;
            }
        } else if (c == '@') {
            p->pos++;
            if (p->pos >= p->len || p->s[p->pos] != '{') return fail(p, MMD_INVALID_NAMED_SHAPE, p->pos, p->pos, "expected '{' after '@'");
            p->pos++;
            int have_shape = 0;
            int label_quoted = 0;
            MmdShape named_shape = MMD_RECT;
            char *named_label = NULL;
            size_t name_begin = 0, name_end = 0;
            for (;;) {
                skip_spaces(p);
                if (p->pos >= p->len) { if (named_label) free(named_label); return fail(p, MMD_INVALID_NAMED_SHAPE, p->pos, p->pos, "expected '}'"); }
                if (p->s[p->pos] == '}') { p->pos++; break; }
                size_t key_begin = p->pos;
                while (p->pos < p->len && (is_id_char((unsigned char)p->s[p->pos]) || p->s[p->pos] == '-')) p->pos++;
                size_t key_end = p->pos;
                if (key_end == key_begin) { if (named_label) free(named_label); return fail(p, MMD_INVALID_NAMED_SHAPE, p->pos, p->pos, "expected key"); }
                skip_spaces(p);
                if (p->pos >= p->len || p->s[p->pos] != ':') { if (named_label) free(named_label); return fail(p, MMD_INVALID_NAMED_SHAPE, p->pos, p->pos, "expected ':'"); }
                p->pos++;
                skip_spaces(p);
                size_t val_begin = p->pos;
                size_t val_end;
                int quoted = 0;
                if (p->pos < p->len && p->s[p->pos] == '"') {
                    quoted = 1;
                    p->pos++;
                    val_begin = p->pos;
                    while (p->pos < p->len && p->s[p->pos] != '"') p->pos++;
                    if (p->pos >= p->len) { if (named_label) free(named_label); return fail(p, MMD_INVALID_NAMED_SHAPE, val_begin, p->pos, "unterminated string"); }
                    val_end = p->pos;
                    p->pos++;
                } else {
                    while (p->pos < p->len && p->s[p->pos] != ',' && p->s[p->pos] != '}' && p->s[p->pos] != ' ' && p->s[p->pos] != '\t') p->pos++;
                    val_end = p->pos;
                    while (val_end > val_begin && (p->s[val_end - 1] == ' ' || p->s[val_end - 1] == '\t')) val_end--;
                }
                if (add_node_attribute(p, idx, key_begin, key_end, val_begin, val_end, quoted, key_begin, val_end) != 0) {
                    if (named_label) free(named_label);
                    return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
                }
                size_t key_len = key_end - key_begin; if (key_len == 1 && (p->s[key_begin] == 'w' || p->s[key_begin] == 'h')) { size_t vi = 0; if (val_end > val_begin && (p->s[val_begin] == '-' || p->s[val_begin] == '+')) vi = 1; if (vi >= val_end - val_begin) { if (named_label) free(named_label); return fail(p, MMD_INVALID_NAMED_SHAPE, val_begin, val_end, "numeric attribute expected"); } for (; vi < val_end - val_begin; vi++) { if (p->s[val_begin + vi] < '0' || p->s[val_begin + vi] > '9') { if (named_label) free(named_label); return fail(p, MMD_INVALID_NAMED_SHAPE, val_begin, val_end, "numeric attribute expected"); } } }
                if (key_len == 5 && memcmp(p->s + key_begin, "shape", 5) == 0) {
                    if (!resolve_named_shape(p->s + val_begin, val_end - val_begin, &named_shape)) { if (named_label) free(named_label); return fail(p, MMD_UNKNOWN_SHAPE, val_begin, val_end, "unknown shape name"); }
                    have_shape = 1;
                    name_begin = val_begin;
                    name_end = val_end;
                    p->nodes[idx].shape_span.begin = val_begin;
                    p->nodes[idx].shape_span.end = val_end;
                } else if (key_len == 5 && memcmp(p->s + key_begin, "label", 5) == 0) {
                    if (named_label) { free(named_label); named_label = NULL; }
                    if (mmd_label_has_unsupported_html(p->s, val_begin, val_end)) return fail(p, MMD_UNSUPPORTED, val_begin, val_end, "HTML label not supported");
                    int label_markdown = mmd_label_is_markdown(p->s, val_begin, val_end);
                    named_label = mmd_normalize_label_copy(p->s, val_begin, val_end, label_markdown);
                    if (!named_label) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
                    label_quoted = quoted;
                    p->nodes[idx].label_span.begin = quoted ? val_begin - 1 : val_begin;
                    p->nodes[idx].label_span.end = quoted ? val_end + 1 : val_end;
                }
                skip_spaces(p);
                if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; continue; }
                if (p->pos < p->len && p->s[p->pos] == '}') { p->pos++; break; }
                if (named_label) free(named_label);
                return fail(p, MMD_INVALID_NAMED_SHAPE, p->pos, p->pos, "expected ',' or '}'");
            }
            if (!have_shape) {
                const MmdAttribute *attrs = p->nodes[idx].attributes;
                size_t attr_count = p->nodes[idx].attribute_count;
                const MmdAttribute *icon_attr = NULL;
                for (size_t ai = 0; ai < attr_count; ai++) {
                    if (attrs[ai].key && (strcmp(attrs[ai].key, "icon") == 0 || strcmp(attrs[ai].key, "img") == 0)) {
                        icon_attr = &attrs[ai];
                        break;
                    }
                }
                if (icon_attr) {
                    char *sn = copy_span(icon_attr->value, 0, strlen(icon_attr->value));
                    if (!sn) { if (named_label) free(named_label); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
                    if (p->nodes[idx].shape_name) free((void *)p->nodes[idx].shape_name);
                    p->nodes[idx].shape_name = sn;
                    p->nodes[idx].shape = MMD_NAMED;
                    p->nodes[idx].shape_span.begin = icon_attr->span.begin;
                    p->nodes[idx].shape_span.end = icon_attr->span.end;
                    if (named_label) {
                        if (p->nodes[idx].label) free((void *)p->nodes[idx].label);
                        p->nodes[idx].label = named_label;
                        size_t nl_len = strlen(named_label);
                        p->nodes[idx].label_format = (nl_len >= 2 && named_label[0] == '`' && named_label[nl_len - 1] == '`') ? MMD_LABEL_MARKDOWN : (label_quoted ? MMD_LABEL_QUOTED : MMD_LABEL_PLAIN);
                    }
                    p->nodes[idx].definition_span.begin = id_begin;
                    p->nodes[idx].definition_span.end = p->pos;
                    return MMD_OK;
                }
                if (p->nodes[idx].id) {
                    for (size_t si = 0; si < p->subgraph_count; si++) {
                        if (p->subgraphs[si].id && strcmp(p->subgraphs[si].id, p->nodes[idx].id) == 0) {
                            if (p->subgraphs[si].attributes) {
                                MmdAttribute *old = (MmdAttribute *)p->subgraphs[si].attributes;
                                for (size_t oi = 0; oi < p->subgraphs[si].attribute_count; oi++) {
                                    if (old[oi].key) free((void *)old[oi].key);
                                    if (old[oi].value) free((void *)old[oi].value);

                                }
                                free(old);
                            }
                            p->subgraphs[si].attributes = p->nodes[idx].attributes;
                            p->subgraphs[si].attribute_count = p->nodes[idx].attribute_count;
                            p->nodes[idx].attributes = NULL;
                            p->nodes[idx].attribute_count = 0;
                            if (named_label) {
                                if (p->nodes[idx].label) free((void *)p->nodes[idx].label);
                                p->nodes[idx].label = named_label;
                                size_t nl_len = strlen(named_label);
                                p->nodes[idx].label_format = (nl_len >= 2 && named_label[0] == '`' && named_label[nl_len - 1] == '`') ? MMD_LABEL_MARKDOWN : (label_quoted ? MMD_LABEL_QUOTED : MMD_LABEL_PLAIN);
                            }
                            p->nodes[idx].definition_span.begin = id_begin;
                            p->nodes[idx].definition_span.end = p->pos;
                            return MMD_OK;
                        }
                    }
                }
                if (named_label) free(named_label);
                return fail(p, MMD_UNSUPPORTED, id_begin, p->pos, "named shape without shape not supported");
            }
            char *sn = copy_span(p->s, name_begin, name_end);
            if (!sn) { if (named_label) free(named_label); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
            if (p->nodes[idx].shape_name) free((void *)p->nodes[idx].shape_name);
            p->nodes[idx].shape_name = sn;
            p->nodes[idx].shape = named_shape;
            if (named_label) {
                if (p->nodes[idx].label) free((void *)p->nodes[idx].label);
                p->nodes[idx].label = named_label;
                size_t nl_len = strlen(named_label);
                p->nodes[idx].label_format = (nl_len >= 2 && named_label[0] == '`' && named_label[nl_len - 1] == '`') ? MMD_LABEL_MARKDOWN : (label_quoted ? MMD_LABEL_QUOTED : MMD_LABEL_PLAIN);
            }
            p->nodes[idx].definition_span.begin = id_begin;
            p->nodes[idx].definition_span.end = p->pos;
            return MMD_OK;
        }
        if (label) {
            if (p->nodes[idx].label) free((void *)p->nodes[idx].label);
            p->nodes[idx].label = label;
            p->nodes[idx].shape = shape;
            p->nodes[idx].shape_name = NULL;
            size_t label_len = strlen(label);
            p->nodes[idx].label_format = (label_len >= 2 && label[0] == '`' && label[label_len - 1] == '`') ? MMD_LABEL_MARKDOWN : MMD_LABEL_PLAIN;
            p->nodes[idx].label_span.begin = p->pending_label_span.begin;
            p->nodes[idx].label_span.end = p->pending_label_span.end;
            p->nodes[idx].definition_span.begin = id_begin;
            p->nodes[idx].definition_span.end = end;
        }
    }
    return MMD_OK;
}
static int ensure_edge_cap(P *p) {
    if (p->edge_count < p->edge_cap) return 0;
    if (p->edge_count >= MMD_MAX_EDGES) return 1;
    size_t new_cap = p->edge_cap ? p->edge_cap * 2 : 16;
    if (new_cap > MMD_MAX_EDGES) new_cap = MMD_MAX_EDGES;
    MmdEdge *ne = (MmdEdge *)realloc(p->edges, new_cap * sizeof(MmdEdge));
    if (!ne) return 2;
    p->edges = ne;
    p->edge_cap = new_cap;
    return 0;
}

static void free_parser(P *p) {
    for (size_t i = 0; i < p->node_count; i++) {
        if (p->nodes[i].id) free((void *)p->nodes[i].id);
        if (p->nodes[i].label) free((void *)p->nodes[i].label);
        if (p->nodes[i].shape_name) free((void *)p->nodes[i].shape_name);
        free_node_attributes(&p->nodes[i]);
    }
    for (size_t i = 0; i < p->edge_count; i++) {
        if (p->edges[i].label) free((void *)p->edges[i].label);
        if (p->edges[i].edge_id) free((void *)p->edges[i].edge_id);
        MmdAttribute *ea = (MmdAttribute *)p->edges[i].attributes;
        if (ea) {
            for (size_t j = 0; j < p->edges[i].attribute_count; j++) {
                if (ea[j].key) free((void *)ea[j].key);
                if (ea[j].value) free((void *)ea[j].value);
            }
            free(ea);
            p->edges[i].attributes = NULL;
            p->edges[i].attribute_count = 0;
        }
    }
    for (size_t i = 0; i < p->subgraph_count; i++) {
        if (p->subgraphs[i].id) free((void *)p->subgraphs[i].id);
        if (p->subgraphs[i].label) free((void *)p->subgraphs[i].label);
        MmdAttribute *sga = (MmdAttribute *)p->subgraphs[i].attributes;
        if (sga) {
            for (size_t j = 0; j < p->subgraphs[i].attribute_count; j++) {
                if (sga[j].key) free((void *)sga[j].key);
                if (sga[j].value) free((void *)sga[j].value);
            }
            free(sga);
            p->subgraphs[i].attributes = NULL;
            p->subgraphs[i].attribute_count = 0;
        }
    }
    if (p->frontmatter) free((void *)p->frontmatter);
    p->frontmatter = NULL;
    if (p->pending_edge_id) free(p->pending_edge_id);
    if (p->pending_edge_attributes) {
        for (size_t i = 0; i < p->pending_edge_attribute_count; i++) {
            if (p->pending_edge_attributes[i].key) free((void *)p->pending_edge_attributes[i].key);
            if (p->pending_edge_attributes[i].value) free((void *)p->pending_edge_attributes[i].value);
        }
        free(p->pending_edge_attributes);
        p->pending_edge_attributes = NULL;
        p->pending_edge_attribute_count = 0;
    }
    for (size_t i = 0; i < p->style_count; i++) {
        if (p->styles[i].target) free((void *)p->styles[i].target);
        MmdAttribute *sa = (MmdAttribute *)p->styles[i].attributes;
        if (sa) {
            for (size_t j = 0; j < p->styles[i].attribute_count; j++) {
                if (sa[j].key) free((void *)sa[j].key);
                if (sa[j].value) free((void *)sa[j].value);
            }
            free(sa);
            p->styles[i].attributes = NULL;
            p->styles[i].attribute_count = 0;
        }
    }
    if (p->styles) free(p->styles);
    for (size_t i = 0; i < p->class_def_count; i++) {
        if (p->class_defs[i].name) free((void *)p->class_defs[i].name);
        MmdAttribute *ca = (MmdAttribute *)p->class_defs[i].attributes;
        if (ca) {
            for (size_t j = 0; j < p->class_defs[i].attribute_count; j++) {
                if (ca[j].key) free((void *)ca[j].key);
                if (ca[j].value) free((void *)ca[j].value);
            }
            free(ca);
            p->class_defs[i].attributes = NULL;
            p->class_defs[i].attribute_count = 0;
        }
    }
    if (p->class_defs) free(p->class_defs);
    for (size_t i = 0; i < p->class_assignment_count; i++) {
        if (p->class_assignments[i].class_name) free((void *)p->class_assignments[i].class_name);
        if (p->class_assignments[i].target) free((void *)p->class_assignments[i].target);
    }
    if (p->class_assignments) free(p->class_assignments);
    for (size_t i = 0; i < p->link_style_count; i++) {
        if (p->link_styles[i].selector) free((void *)p->link_styles[i].selector);
        MmdAttribute *la = (MmdAttribute *)p->link_styles[i].attributes;
        if (la) {
            for (size_t j = 0; j < p->link_styles[i].attribute_count; j++) {
                if (la[j].key) free((void *)la[j].key);
                if (la[j].value) free((void *)la[j].value);
            }
            free(la);
            p->link_styles[i].attributes = NULL;
            p->link_styles[i].attribute_count = 0;
        }
    }
    if (p->link_styles) free(p->link_styles);
    for (size_t i = 0; i < p->click_count; i++) {
        if (p->clicks[i].target) free((void *)p->clicks[i].target);
        if (p->clicks[i].url) free((void *)p->clicks[i].url);
        if (p->clicks[i].callback) free((void *)p->clicks[i].callback);
        if (p->clicks[i].call) free((void *)p->clicks[i].call);
        if (p->clicks[i].tooltip) free((void *)p->clicks[i].tooltip);
        if (p->clicks[i].target_attr) free((void *)p->clicks[i].target_attr);
    }
    if (p->clicks) free(p->clicks);
    if (p->nodes) free(p->nodes);
    if (p->edges) free(p->edges);
    for (size_t i = 0; i < p->subgraph_count; i++) {
        if (p->subgraphs && p->subgraphs[i].display_name) free((void *)p->subgraphs[i].display_name);
        if (p->subgraphs && p->subgraphs[i].members) free((void *)p->subgraphs[i].members);
        if (p->subgraph_members[i]) free(p->subgraph_members[i]);
    }
    if (p->subgraphs) free(p->subgraphs);
    if (p->graph) free(p->graph);
}

static MmdStatus parse_edge_label(P *p, char **out_label, size_t *out_end) {
    if (p->pos >= p->len || p->s[p->pos] != '|') return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected edge label");
    size_t start = p->pos + 1;
    size_t q = start;
    while (q < p->len) {
        unsigned char c = (unsigned char)p->s[q];
        if (c == '"') {
            q++;
            while (q < p->len && p->s[q] != '"') {
                q++;
            }
            if (q >= p->len) return fail(p, MMD_SYNTAX, start, line_end_at(p, start), "unterminated quoted edge label");
            q++;
            continue;
        }
        if (c == '|') break;
        q++;
    }
    if (q >= p->len || p->s[q] != '|') return fail(p, MMD_SYNTAX, start, line_end_at(p, start), "missing closing edge label");
    size_t lab_begin = start;
    size_t lab_end = q;
    int quoted = 0;
    while (lab_begin < lab_end && (p->s[lab_begin] == ' ' || p->s[lab_begin] == '\t')) lab_begin++;
    while (lab_end > lab_begin && (p->s[lab_end - 1] == ' ' || p->s[lab_end - 1] == '\t')) lab_end--;
    if (lab_end > lab_begin && p->s[lab_begin] == '"') {
        size_t close_quote = lab_begin + 1;
        while (close_quote < lab_end && p->s[close_quote] != '"') close_quote++;
        if (close_quote >= lab_end) return fail(p, MMD_SYNTAX, lab_begin, lab_end, "unterminated quoted edge label");
        if (close_quote + 1 < lab_end) return fail(p, MMD_SYNTAX, lab_begin, lab_end, "extra text after quoted edge label");
        lab_begin++;
        lab_end = close_quote;
        quoted = 1;
    }
    if (lab_end - lab_begin > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, lab_begin, lab_end, "edge label too long");
    if (mmd_label_has_unsupported_html(p->s, lab_begin, lab_end)) return fail(p, MMD_UNSUPPORTED, lab_begin, lab_end, "HTML label not supported");
    int markdown = mmd_label_is_markdown(p->s, lab_begin, lab_end);
    char *lab = mmd_normalize_label_copy(p->s, lab_begin, lab_end, markdown);
    if (!lab) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    p->pending_label_span.begin = lab_begin;
    p->pending_label_span.end = lab_end;
    p->pos = q + 1;
    *out_label = lab;
    *out_end = p->pos;
    (void)quoted;
    return MMD_OK;
}

static MmdStatus parse_edge_operator(P *p, MmdEdgeKind *kind, char **mid_label, size_t *op_begin, size_t *op_end) {
    skip_spaces(p);
    if (p->pos >= p->len) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected edge operator");
    *op_begin = p->pos;
    *mid_label = NULL;
    p->pending_style = MMD_EDGE_SOLID;
    p->pending_arrow = MMD_ARROW_NONE;
    p->pending_length = 0;
    p->pending_start_marker = MMD_ARROW_NONE;
    p->pending_end_marker = MMD_ARROW_NONE;
    p->pending_invisible = 0;
    p->pending_label_span.begin = 0;
    p->pending_label_span.end = 0;
    int lead_both = 0;
    if (starts_with(p, "o--o") || starts_with(p, "o--x") || starts_with(p, "x--o") || starts_with(p, "x--x")) {
        char lead = p->s[p->pos];
        char trail = p->s[p->pos + 3];
        p->pos += 4;
        *kind = MMD_LINE;
        p->pending_style = MMD_EDGE_SOLID;
        p->pending_start_marker = (lead == 'o') ? MMD_ARROW_CIRCLE : MMD_ARROW_CROSS;
        p->pending_end_marker = (trail == 'o') ? MMD_ARROW_CIRCLE : MMD_ARROW_CROSS;
        p->pending_arrow = p->pending_end_marker;
    } else if (starts_with(p, "<-->")) {
        p->pos += 4;
        *kind = MMD_ARROW;
        p->pending_start_marker = MMD_ARROW_NORMAL;
        p->pending_end_marker = MMD_ARROW_NORMAL;
        lead_both = 1;
    } else if (starts_with(p, "<-.->")) {
        p->pos += 5;
        *kind = MMD_ARROW;
        p->pending_style = MMD_EDGE_DOTTED;
        p->pending_start_marker = MMD_ARROW_NORMAL;
        p->pending_end_marker = MMD_ARROW_NORMAL;
        lead_both = 1;
    } else if (starts_with(p, "<==>")) {
        p->pos += 4;
        *kind = MMD_ARROW;
        p->pending_style = MMD_EDGE_THICK;
        p->pending_start_marker = MMD_ARROW_NORMAL;
        p->pending_end_marker = MMD_ARROW_NORMAL;
        lead_both = 1;
    } else if (starts_with(p, "-.->")) {
        p->pos += 4;
        *kind = MMD_ARROW;
        p->pending_style = MMD_EDGE_DOTTED;
        p->pending_arrow = MMD_ARROW_NORMAL;
        p->pending_start_marker = MMD_ARROW_NONE;
        p->pending_end_marker = MMD_ARROW_NORMAL;
    } else if (starts_with(p, "-.- ")) {
        p->pos += 3;
        *kind = MMD_LINE;
        p->pending_style = MMD_EDGE_DOTTED;
        p->pending_arrow = MMD_ARROW_NONE;
        p->pending_start_marker = MMD_ARROW_NONE;
        p->pending_end_marker = MMD_ARROW_NONE;
    } else if (starts_with(p, "==>")) {
        p->pos += 3;
        *kind = MMD_ARROW;
        p->pending_style = MMD_EDGE_THICK;
        p->pending_arrow = MMD_ARROW_NORMAL;
        p->pending_start_marker = MMD_ARROW_NONE;
        p->pending_end_marker = MMD_ARROW_NORMAL;
    } else if (starts_with(p, "===")) {
        p->pos += 3;
        size_t extra = 0;
        while (p->pos < p->len && p->s[p->pos] == '=') { p->pos++; extra++; }
        *kind = MMD_LINE;
        p->pending_style = MMD_EDGE_THICK;
        p->pending_arrow = MMD_ARROW_NONE;
        p->pending_start_marker = MMD_ARROW_NONE;
        p->pending_end_marker = MMD_ARROW_NONE;
        p->pending_length = extra;
        if (p->pos < p->len) {
            unsigned char c = (unsigned char)p->s[p->pos];
            if (c == 'o' || c == 'x') {
                p->pending_arrow = (c == 'o') ? MMD_ARROW_CIRCLE : MMD_ARROW_CROSS;
                p->pending_end_marker = p->pending_arrow;
                p->pos++;
            } else if (c == '>') {
                *kind = MMD_ARROW;
                p->pending_arrow = MMD_ARROW_NORMAL;
                p->pending_end_marker = MMD_ARROW_NORMAL;
                p->pos++;
            }
        }
    } else if (starts_with(p, "==") && !starts_with(p, "==>") && !starts_with(p, "===")) {
        p->pos += 2;
        skip_spaces(p);
        size_t lab_begin = p->pos;
        size_t close = p->len;
        int arrow = 0;
        while (p->pos < p->len) {
            unsigned char c = (unsigned char)p->s[p->pos];
            if (c == '\n' || c == '\r') break;
            if (c == ';') break;
            if (c == '"') {
                size_t q = p->pos + 1;
                while (q < p->len && p->s[q] != '"') {
                    if (p->s[q] == '\n' || p->s[q] == '\r') return fail(p, MMD_SYNTAX, lab_begin, line_end_at(p, lab_begin), "newline in quoted edge label");
                    q++;
                }
                if (q >= p->len) return fail(p, MMD_SYNTAX, lab_begin, line_end_at(p, lab_begin), "unterminated quoted edge label");
                p->pos = q + 1;
                continue;
            }
            if (starts_with(p, "==>")) { close = p->pos; arrow = 1; break; }
            if (starts_with(p, "===")) { close = p->pos; arrow = 0; break; }
            p->pos++;
        }
        if (close >= p->len) return fail(p, MMD_SYNTAX, lab_begin, line_end_at(p, lab_begin), "missing edge operator");
        size_t lab_end = close;
        int quoted = 0;
        size_t quote_end = lab_begin;
        if (lab_end > lab_begin && p->s[lab_begin] == 34) {
            size_t q = lab_begin + 1;
            while (q < lab_end && p->s[q] != 34) q++;
            if (q < lab_end && p->s[q] == 34) {
                lab_begin++;
                lab_end = q;
                quote_end = q;
                quoted = 1;
            }
        }
        if (quoted) {
            for (size_t i = quote_end + 1; i < close; i++) {
                unsigned char c = (unsigned char)p->s[i];
                if (c != ' ' && c != '\t') return fail(p, MMD_SYNTAX, quote_end + 1, close, "unexpected text after quoted edge label");
            }
        }
        if (!quoted) {
            while (lab_begin < lab_end && (p->s[lab_begin] == ' ' || p->s[lab_begin] == '\t')) lab_begin++;
            while (lab_end > lab_begin && (p->s[lab_end - 1] == ' ' || p->s[lab_end - 1] == '\t')) lab_end--;
        }
        (void)quoted;
        if (lab_end - lab_begin > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, lab_begin, lab_end, "edge label too long");
        if (mmd_label_has_unsupported_html(p->s, lab_begin, lab_end)) return fail(p, MMD_UNSUPPORTED, lab_begin, lab_end, "HTML label not supported");
        int edge_markdown = mmd_label_is_markdown(p->s, lab_begin, lab_end);
        char *lab = mmd_normalize_label_copy(p->s, lab_begin, lab_end, edge_markdown);
        if (!lab) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        p->pos = close + 3;
        *kind = arrow ? MMD_ARROW : MMD_LINE;
        p->pending_style = MMD_EDGE_THICK;
        p->pending_arrow = arrow ? MMD_ARROW_NORMAL : MMD_ARROW_NONE;
        p->pending_start_marker = MMD_ARROW_NONE;
        p->pending_end_marker = arrow ? MMD_ARROW_NORMAL : MMD_ARROW_NONE;
        p->pending_label_span.begin = lab_begin;
        p->pending_label_span.end = lab_end;
        *mid_label = lab;
        *op_end = p->pos;
        return MMD_OK;
    } else if (starts_with(p, "-->")) {
        p->pos += 3;
        *kind = MMD_ARROW;
        p->pending_style = MMD_EDGE_SOLID;
        p->pending_arrow = MMD_ARROW_NORMAL;
        p->pending_start_marker = MMD_ARROW_NONE;
        p->pending_end_marker = MMD_ARROW_NORMAL;
    } else if (starts_with(p, "--o")) {
        p->pos += 3;
        *kind = MMD_LINE;
        p->pending_style = MMD_EDGE_SOLID;
        p->pending_arrow = MMD_ARROW_CIRCLE;
        p->pending_start_marker = MMD_ARROW_NONE;
        p->pending_end_marker = MMD_ARROW_CIRCLE;
    } else if (starts_with(p, "--x")) {
        p->pos += 3;
        *kind = MMD_LINE;
        p->pending_style = MMD_EDGE_SOLID;
        p->pending_arrow = MMD_ARROW_CROSS;
        p->pending_start_marker = MMD_ARROW_NONE;
        p->pending_end_marker = MMD_ARROW_CROSS;
    } else if (starts_with(p, "---")) {
        p->pos += 3;
        size_t extra = 0;
        while (p->pos < p->len && p->s[p->pos] == '-') { p->pos++; extra++; }
        *kind = MMD_LINE;
        p->pending_style = MMD_EDGE_SOLID;
        p->pending_arrow = MMD_ARROW_NONE;
        p->pending_start_marker = MMD_ARROW_NONE;
        p->pending_end_marker = MMD_ARROW_NONE;
        p->pending_length = extra;
        if (p->pos < p->len) {
            unsigned char c = (unsigned char)p->s[p->pos];
            if (c == 'o' || c == 'x') {
                p->pending_arrow = (c == 'o') ? MMD_ARROW_CIRCLE : MMD_ARROW_CROSS;
                p->pending_end_marker = p->pending_arrow;
                p->pos++;
            } else if (c == '>') {
                *kind = MMD_ARROW;
                p->pending_arrow = MMD_ARROW_NORMAL;
                p->pending_end_marker = MMD_ARROW_NORMAL;
                p->pos++;
            } else if (c == '-') {
                return fail(p, MMD_UNSUPPORTED, *op_begin, p->pos + 1, "unsupported edge operator");
            }
        }
    } else if (starts_with(p, "--")) {
        p->pos += 2;
        if (p->pos < p->len && p->s[p->pos] == '-') return fail(p, MMD_UNSUPPORTED, *op_begin, p->pos + 1, "unsupported edge operator");
        skip_spaces(p);
        size_t lab_begin = p->pos;
        size_t close = p->len;
        int arrow = 0;
        while (p->pos < p->len) {
            unsigned char c = (unsigned char)p->s[p->pos];
            if (c == ';') break;
            if (c == 34) {
                size_t q = p->pos + 1;
                while (q < p->len && p->s[q] != 34) q++;
                if (q >= p->len) return fail(p, MMD_SYNTAX, lab_begin, line_end_at(p, lab_begin), "unterminated quoted edge label");
                p->pos = q + 1;
                continue;
            }
            if (starts_with(p, "-->")) { close = p->pos; arrow = 1; break; }
            if (starts_with(p, "---")) { close = p->pos; arrow = 0; break; }
            p->pos++;
        }
        if (close >= p->len) return fail(p, MMD_SYNTAX, lab_begin, line_end_at(p, lab_begin), "missing edge operator");
        size_t lab_end = close;
        int quoted = 0;
        size_t quote_end = lab_begin;
        if (lab_end > lab_begin && p->s[lab_begin] == 34) {
            size_t q = lab_begin + 1;
            while (q < lab_end && p->s[q] != 34) q++;
            if (q < lab_end && p->s[q] == 34) {
                lab_begin++;
                lab_end = q;
                quote_end = q;
                quoted = 1;
            }
        }
        if (quoted) {
            for (size_t i = quote_end + 1; i < close; i++) {
                unsigned char c = (unsigned char)p->s[i];
                if (c != ' ' && c != '\t') return fail(p, MMD_SYNTAX, quote_end + 1, close, "unexpected text after quoted edge label");
            }
        }
        if (!quoted) {
            while (lab_begin < lab_end && (p->s[lab_begin] == ' ' || p->s[lab_begin] == '\t')) lab_begin++;
            while (lab_end > lab_begin && (p->s[lab_end - 1] == ' ' || p->s[lab_end - 1] == '\t')) lab_end--;
        }
        (void)quoted;
        if (lab_end - lab_begin > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, lab_begin, lab_end, "edge label too long");
        if (mmd_label_has_unsupported_html(p->s, lab_begin, lab_end)) return fail(p, MMD_UNSUPPORTED, lab_begin, lab_end, "HTML label not supported");
        int edge_markdown = mmd_label_is_markdown(p->s, lab_begin, lab_end);
        char *lab = mmd_normalize_label_copy(p->s, lab_begin, lab_end, edge_markdown);
        if (!lab) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        p->pos = close + 3;
        size_t extra_len = 0;
        if (arrow == 0 && p->pos < p->len) {
            unsigned char c = (unsigned char)p->s[p->pos];
            if (c == '-') {
                while (p->pos < p->len && p->s[p->pos] == '-') { p->pos++; extra_len++; }
                if (p->pos < p->len && p->s[p->pos] == '>') {
                    arrow = 1;
                    p->pos++;
                } else {
                    free(lab);
                    return fail(p, MMD_UNSUPPORTED, *op_begin, p->pos + 1, "unsupported edge operator");
                }
            } else if (c == '>' || c == 'o' || c == 'x') {
                free(lab);
                return fail(p, MMD_UNSUPPORTED, *op_begin, p->pos + 1, "unsupported edge operator");
            }
        }
        p->pending_length = extra_len;
        *kind = arrow ? MMD_ARROW : MMD_LINE;
        p->pending_style = MMD_EDGE_SOLID;
        p->pending_arrow = arrow ? MMD_ARROW_NORMAL : MMD_ARROW_NONE;
        p->pending_start_marker = MMD_ARROW_NONE;
        p->pending_end_marker = arrow ? MMD_ARROW_NORMAL : MMD_ARROW_NONE;
        p->pending_label_span.begin = lab_begin;
        p->pending_label_span.end = lab_end;
        *mid_label = lab;
        *op_end = p->pos;
        return MMD_OK;
    } else if (starts_with(p, "-.")) {
        p->pos += 2;
        skip_spaces(p);
        size_t lab_begin = p->pos;
        size_t close = p->len;
        int arrow = 0;
        while (p->pos < p->len) {
            unsigned char c = (unsigned char)p->s[p->pos];
            if (c == ';') break;
            if (c == 34) {
                size_t q = p->pos + 1;
                while (q < p->len && p->s[q] != 34) q++;
                if (q >= p->len) return fail(p, MMD_SYNTAX, lab_begin, line_end_at(p, lab_begin), "unterminated quoted edge label");
                p->pos = q + 1;
                continue;
            }
            if (starts_with(p, ".->")) { close = p->pos; arrow = 1; break; }
            if (starts_with(p, ".-")) { close = p->pos; arrow = 0; break; }
            p->pos++;
        }
        if (close >= p->len) return fail(p, MMD_SYNTAX, lab_begin, line_end_at(p, lab_begin), "missing edge operator");
        size_t lab_end = close;
        int quoted = 0;
        size_t quote_end = lab_begin;
        if (lab_end > lab_begin && p->s[lab_begin] == 34) {
            size_t q = lab_begin + 1;
            while (q < lab_end && p->s[q] != 34) q++;
            if (q < lab_end && p->s[q] == 34) {
                lab_begin++;
                lab_end = q;
                quote_end = q;
                quoted = 1;
            }
        }
        if (quoted) {
            for (size_t i = quote_end + 1; i < close; i++) {
                unsigned char c = (unsigned char)p->s[i];
                if (c != ' ' && c != '\t') return fail(p, MMD_SYNTAX, quote_end + 1, close, "unexpected text after quoted edge label");
            }
        }
        if (!quoted) {
            while (lab_begin < lab_end && (p->s[lab_begin] == ' ' || p->s[lab_begin] == '\t')) lab_begin++;
            while (lab_end > lab_begin && (p->s[lab_end - 1] == ' ' || p->s[lab_end - 1] == '\t')) lab_end--;
        }
        (void)quoted;
        if (lab_end - lab_begin > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, lab_begin, lab_end, "edge label too long");
        if (mmd_label_has_unsupported_html(p->s, lab_begin, lab_end)) return fail(p, MMD_UNSUPPORTED, lab_begin, lab_end, "HTML label not supported");
        int edge_markdown = mmd_label_is_markdown(p->s, lab_begin, lab_end);
        char *lab = mmd_normalize_label_copy(p->s, lab_begin, lab_end, edge_markdown);
        if (!lab) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        p->pos = close + (arrow ? 3 : 2);
        if (arrow == 0 && p->pos < p->len) {
            unsigned char c = (unsigned char)p->s[p->pos];
            if (c == '-' || c == '>' || c == 'o' || c == 'x') {
                free(lab);
                return fail(p, MMD_UNSUPPORTED, *op_begin, p->pos + 1, "unsupported edge operator");
            }
        }
        *kind = arrow ? MMD_ARROW : MMD_LINE;
        p->pending_style = MMD_EDGE_DOTTED;
        p->pending_arrow = arrow ? MMD_ARROW_NORMAL : MMD_ARROW_NONE;
        p->pending_start_marker = MMD_ARROW_NONE;
        p->pending_end_marker = arrow ? MMD_ARROW_NORMAL : MMD_ARROW_NONE;
        p->pending_label_span.begin = lab_begin;
        p->pending_label_span.end = lab_end;
        *mid_label = lab;
        *op_end = p->pos;
        return MMD_OK;
    } else if (starts_with(p, "~~~")) {
        p->pos += 3;
        *kind = MMD_LINE;
        p->pending_style = MMD_EDGE_SOLID;
        p->pending_arrow = MMD_ARROW_NONE;
        p->pending_length = 0;
        p->pending_invisible = 1;
        p->pending_start_marker = MMD_ARROW_NONE;
        p->pending_end_marker = MMD_ARROW_NONE;
    } else {
        unsigned char c0 = (unsigned char)p->s[p->pos];
        if (c0 == '=' || c0 == '<' || (c0 == '-' && p->pos + 1 < p->len && p->s[p->pos + 1] == '>')) {
            return fail(p, MMD_UNSUPPORTED, p->pos, p->pos + 1, "unsupported edge operator");
        }
        return fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid edge operator");
    }
    if (lead_both) p->pending_arrow = MMD_ARROW_BOTH;
    skip_spaces(p);
    if (p->pos < p->len && p->s[p->pos] == '|') {
        char *lab = NULL;
        size_t end = 0;
        MmdStatus st = parse_edge_label(p, &lab, &end);
        if (st != MMD_OK) return st;
        *mid_label = lab;
    }
    *op_end = p->pos;
    return MMD_OK;
}
static MmdStatus add_edge(P *p, size_t from, size_t to, MmdEdgeKind kind, char *label, size_t span_begin, size_t span_end) {
    int ec = ensure_edge_cap(p);
    if (ec == 1) { if (label) free(label); return fail(p, MMD_LIMIT, span_begin, span_end, "too many edges"); }
    if (ec == 2) { if (label) free(label); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    size_t idx = p->edge_count++;
    p->edges[idx].from = from;
    p->edges[idx].to = to;
    p->edges[idx].kind = kind;
    p->edges[idx].line_style = p->pending_style;
    p->edges[idx].arrow_head = p->pending_arrow;
    p->edges[idx].length_hint = p->pending_length;
    p->edges[idx].edge_id = p->pending_edge_id;
    p->edges[idx].label = label;
    p->edges[idx].span.begin = span_begin;
    p->edges[idx].span.end = span_end;
    p->edges[idx].start_marker = p->pending_start_marker;
    p->edges[idx].end_marker = p->pending_end_marker;
    p->edges[idx].invisible = p->pending_invisible;
    p->edges[idx].attributes = p->pending_edge_attributes;
    p->edges[idx].attribute_count = p->pending_edge_attribute_count;
    p->edges[idx].label_span = p->pending_label_span;
    p->edges[idx].from_kind = p->pending_from_kind;
    p->edges[idx].from_subgraph = p->pending_from_subgraph;
    p->edges[idx].to_kind = p->pending_to_kind;
    p->edges[idx].to_subgraph = p->pending_to_subgraph;
    p->pending_style = MMD_EDGE_SOLID;
    p->pending_arrow = (kind == MMD_ARROW) ? MMD_ARROW_NORMAL : MMD_ARROW_NONE;
    p->pending_length = 0;
    p->pending_edge_id = NULL;
    p->pending_start_marker = MMD_ARROW_NONE;
    p->pending_end_marker = MMD_ARROW_NONE;
    p->pending_invisible = 0;
    p->pending_edge_attributes = NULL;
    p->pending_edge_attribute_count = 0;
    p->pending_label_span.begin = 0;
    p->pending_label_span.end = 0;
    p->pending_from_kind = MMD_ENDPOINT_NODE;
    p->pending_from_subgraph = 0;
    p->pending_to_kind = MMD_ENDPOINT_NODE;
    p->pending_to_subgraph = 0;
    return MMD_OK;
}

#define MMD_MAX_GROUP 64

static MmdStatus collect_node_group(P *p, size_t first, size_t *out, size_t *out_count) {
    size_t n = 0;
    out[n++] = first;
    for (;;) {
        size_t save = p->pos;
        skip_spaces(p);
        if (p->pos < p->len && p->s[p->pos] == '&') {
            p->pos++;
            skip_spaces(p);
            if (n >= MMD_MAX_GROUP) return fail(p, MMD_LIMIT, p->pos, p->pos, "too many nodes in group");
            size_t idx = 0;
            MmdStatus st = parse_node(p, &idx);
            if (st != MMD_OK) return st;
            out[n++] = idx;
        } else {
            p->pos = save;
            break;
        }
    }
    *out_count = n;
    return MMD_OK;
}

static int find_subgraph_by_id(const P *p, const char *id, size_t len, size_t *out_idx) {
    for (size_t i = 0; i < p->subgraph_count; i++) {
        if (p->subgraphs[i].id && strlen(p->subgraphs[i].id) == len && memcmp(p->subgraphs[i].id, id, len) == 0) {
            if (out_idx) *out_idx = i;
            return 1;
        }
    }
    return 0;
}

static void skip_to_continued_edge(P *p) {
    if (!is_separator_at(p, p->pos) || p->s[p->pos] == ';') return;
    size_t separator = p->pos;
    skip_line_space(p);
    if (starts_with(p, "--") || starts_with(p, "-.") || starts_with(p, "==") ||
        starts_with(p, "<--") || starts_with(p, "<-.") || starts_with(p, "<==") ||
        starts_with(p, "~~~") || starts_with(p, "o--o") || starts_with(p, "o--x") ||
        starts_with(p, "x--o") || starts_with(p, "x--x")) return;
    p->pos = separator;
}

static MmdStatus parse_edge(P *p, const size_t *sources, size_t source_count) {
    size_t cur[MMD_MAX_GROUP];
    MmdEndpointKind cur_kind[MMD_MAX_GROUP];
    size_t cur_subgraph[MMD_MAX_GROUP];
    size_t cur_count = source_count;
    for (size_t i = 0; i < source_count; i++) {
        cur[i] = sources[i];
        cur_kind[i] = p->pending_from_kind;
        cur_subgraph[i] = p->pending_from_subgraph;
    }
    for (;;) {
        skip_spaces(p);
        if (p->pos < p->len && is_id_start((unsigned char)p->s[p->pos])) {
            size_t q = p->pos;
            q = scan_id_end(p, q);
            if (q < p->len && p->s[q] == '@') {
                size_t id_begin = p->pos;
                size_t id_end = q;
                if (id_end - id_begin > MMD_MAX_ID_BYTES) return fail(p, MMD_LIMIT, id_begin, id_end, "edge id too long");
                char *eid = copy_span(p->s, id_begin, id_end);
                if (!eid) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
                if (p->pending_edge_id) free(p->pending_edge_id);
                p->pending_edge_id = eid;
                p->pos = q + 1;
                skip_spaces(p);
                if (p->pos < p->len && p->s[p->pos] == '{') {
                    p->pos++;
                    for (;;) {
                        skip_spaces(p);
                        if (p->pos >= p->len) return fail(p, MMD_SYNTAX, p->pos, p->pos, "unterminated edge attribute block");
                        if (p->s[p->pos] == '}') { p->pos++; break; }
                        size_t key_begin = p->pos;
                        while (p->pos < p->len && p->s[p->pos] != ':' && p->s[p->pos] != ',' && p->s[p->pos] != '}' && p->s[p->pos] != ' ' && p->s[p->pos] != 9 && p->s[p->pos] != 10 && p->s[p->pos] != 13) p->pos++;
                        size_t key_end = p->pos;
                        if (key_end == key_begin) return fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid edge attribute key");
                        skip_spaces(p);
                        if (p->pos >= p->len || p->s[p->pos] != ':') return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected ':' in edge attribute");
                        p->pos++;
                        skip_spaces(p);
                        int quoted = 0;
                        size_t value_begin = p->pos;
                        size_t value_end = p->pos;
                        if (p->pos < p->len && p->s[p->pos] == '"') {
                            quoted = 1;
                            p->pos++;
                            value_begin = p->pos;
                            while (p->pos < p->len && p->s[p->pos] != '"') {
                                if (p->s[p->pos] == 10 || p->s[p->pos] == 13) return fail(p, MMD_SYNTAX, value_begin, line_end_at(p, value_begin), "newline in quoted edge attribute value");
                                p->pos++;
                            }
                            if (p->pos >= p->len) return fail(p, MMD_SYNTAX, value_begin, line_end_at(p, value_begin), "unterminated quoted edge attribute value");
                            value_end = p->pos;
                            p->pos++;
                        } else {
                            while (p->pos < p->len && p->s[p->pos] != ',' && p->s[p->pos] != '}' && p->s[p->pos] != ' ' && p->s[p->pos] != 9 && p->s[p->pos] != 10 && p->s[p->pos] != 13) p->pos++;
                            value_end = p->pos;
                            if (value_end == value_begin) return fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid edge attribute value");
                        }
                        MmdAttribute *old = (MmdAttribute *)p->pending_edge_attributes;
                        size_t old_count = p->pending_edge_attribute_count;
                        MmdAttribute *arr = (MmdAttribute *)malloc((old_count + 1) * sizeof(MmdAttribute));
                        if (!arr) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
                        if (old_count && old) memcpy(arr, old, old_count * sizeof(MmdAttribute));
                        char *kc = copy_span(p->s, key_begin, key_end);
                        if (!kc) { free(arr); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
                        char *vc = copy_span(p->s, value_begin, value_end);
                        if (!vc) { free(kc); free(arr); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
                        arr[old_count].key = kc;
                        arr[old_count].value = vc;
                        arr[old_count].kind = classify_attr_value(p->s, value_begin, value_end, quoted);
                        arr[old_count].quoted = quoted;
                        arr[old_count].span.begin = key_begin;
                        arr[old_count].span.end = p->pos;
                        if (old) free(old);
                        p->pending_edge_attributes = arr;
                        p->pending_edge_attribute_count = old_count + 1;
                        skip_spaces(p);
                        if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; continue; }
                        if (p->pos < p->len && p->s[p->pos] == '}') { p->pos++; break; }
                        return fail(p, MMD_INVALID_NAMED_SHAPE, p->pos, p->pos, "missing comma or '}' in edge attribute block");
                    }
                    skip_spaces(p);
                }
            }
        }
        MmdEdgeKind kind;
        char *mid_label = NULL;
        size_t op_begin = 0, op_end = 0;
        MmdStatus st = parse_edge_operator(p, &kind, &mid_label, &op_begin, &op_end);
        if (st != MMD_OK) return st;
        skip_line_space(p);
        size_t first_to = 0;
        int to_is_subgraph = 0;
        size_t to_sg_idx = 0;
        if (p->pos < p->len && is_id_start((unsigned char)p->s[p->pos])) {
            size_t q = p->pos;
            while (q < p->len && is_id_char((unsigned char)p->s[q])) q++;
            int boundary = 0;
            if (q >= p->len) boundary = 1;
            else {
                unsigned char c = (unsigned char)p->s[q];
                if (c == ' ' || c == 9 || c == 10 || c == 13 || c == '-' || c == '=' || c == '~' || c == '&' || c == ';') boundary = 1;
                else if (c == '<' && q + 1 < p->len && p->s[q + 1] == '-') boundary = 1;
            }
            if (boundary && find_subgraph_by_id(p, p->s + p->pos, q - p->pos, &to_sg_idx)) {
                to_is_subgraph = 1;
                p->pos = q;
                p->pending_to_kind = MMD_ENDPOINT_SUBGRAPH;
                p->pending_to_subgraph = to_sg_idx;
                first_to = to_sg_idx;
            }
        }
        MmdSpan edge_label_span = p->pending_label_span; if (!to_is_subgraph) {
            st = parse_node(p, &first_to);
            if (st != MMD_OK) { if (mid_label) free(mid_label); return st; }
        }
        size_t targets[MMD_MAX_GROUP];
        size_t target_count = 0;
        if (to_is_subgraph) {
            targets[target_count++] = first_to;
        } else {
            st = collect_node_group(p, first_to, targets, &target_count);
            if (st != MMD_OK) { if (mid_label) free(mid_label); return st; }
        }
        MmdEdgeStyle sv_style = p->pending_style;
        MmdArrowHead sv_arrow = p->pending_arrow;
        size_t sv_length = p->pending_length;
        char *sv_id = p->pending_edge_id;
        MmdArrowHead sv_start_marker = p->pending_start_marker;
        MmdArrowHead sv_end_marker = p->pending_end_marker;
        int sv_invisible = p->pending_invisible;
        MmdAttribute *sv_edge_attributes = p->pending_edge_attributes;
        size_t sv_edge_attribute_count = p->pending_edge_attribute_count;
        MmdSpan sv_label_span = mid_label ? edge_label_span : (MmdSpan){0, 0};
        MmdEndpointKind sv_to_kind = p->pending_to_kind;
        size_t sv_to_subgraph = p->pending_to_subgraph;
        int first_edge = 1;
        for (size_t si = 0; si < cur_count; si++) {
            for (size_t ti = 0; ti < target_count; ti++) {
                p->pending_style = sv_style;
                p->pending_arrow = sv_arrow;
                p->pending_length = sv_length;
                p->pending_edge_id = first_edge ? sv_id : NULL;
                p->pending_start_marker = sv_start_marker;
                p->pending_end_marker = sv_end_marker;
                p->pending_invisible = sv_invisible;
                p->pending_edge_attributes = first_edge ? sv_edge_attributes : NULL;
                p->pending_edge_attribute_count = first_edge ? sv_edge_attribute_count : 0;
                p->pending_label_span = sv_label_span;
                p->pending_from_kind = cur_kind[si];
                p->pending_from_subgraph = cur_subgraph[si];
                p->pending_to_kind = sv_to_kind;
                p->pending_to_subgraph = sv_to_subgraph;
                char *lab = NULL;
                if (mid_label) {
                    lab = copy_span(mid_label, 0, strlen(mid_label));
                    if (!lab) { if (mid_label) free(mid_label); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
                }
                st = add_edge(p, cur[si], targets[ti], kind, lab, op_begin, op_end);
                if (st != MMD_OK) { if (mid_label) free(mid_label); return st; }
                first_edge = 0;
            }
        }
        if (mid_label) free(mid_label);
        cur_count = target_count;
        for (size_t i = 0; i < target_count; i++) {
            cur[i] = targets[i];
            cur_kind[i] = sv_to_kind;
            cur_subgraph[i] = sv_to_subgraph;
        }
        skip_spaces(p);
        skip_to_continued_edge(p);
        if (p->pos >= p->len || is_separator_at(p, p->pos)) break;
    }
    return MMD_OK;
}
static int keyword_at(const P *p, const char *kw) {
    size_t n = strlen(kw);
    if (p->pos + n > p->len) return 0;
    if (memcmp(p->s + p->pos, kw, n) != 0) return 0;
    if (p->pos + n < p->len && is_id_char((unsigned char)p->s[p->pos + n])) return 0;
    return 1;
}

static MmdStatus parse_header(P *p, MmdDirection *dir) {
    MmdStatus st = skip_blank_and_comments(p);
    if (st != MMD_OK) return st;
    if (p->pos >= p->len) return fail(p, MMD_SYNTAX, p->pos, p->pos, "missing header");
    if (keyword_at(p, "stateDiagram-v2") || keyword_at(p, "sequenceDiagram") || keyword_at(p, "subgraph") || keyword_at(p, "direction") || keyword_at(p, "style") || keyword_at(p, "classDef") || keyword_at(p, "class") || keyword_at(p, "linkStyle") || keyword_at(p, "click")) return fail(p, MMD_UNSUPPORTED, p->pos, line_end_at(p, p->pos), "unsupported syntax");
    if (keyword_at(p, "flowchart-elk")) return fail(p, MMD_UNSUPPORTED, p->pos, line_end_at(p, p->pos), "unsupported diagram type");
    if (p->pos + 2 < p->len && p->s[p->pos] == '%' && p->s[p->pos + 1] == '%' && p->s[p->pos + 2] == '{') return fail(p, MMD_UNSUPPORTED, p->pos, line_end_at(p, p->pos), "unsupported config directive");
    if (p->pos < p->len && (p->s[p->pos] == '@' || p->s[p->pos] == '&' || p->s[p->pos] == '<' || p->s[p->pos] == '-')) return fail(p, MMD_UNSUPPORTED, p->pos, line_end_at(p, p->pos), "unsupported syntax");
    if (keyword_at(p, "flowchart")) p->pos += 9;
    else if (keyword_at(p, "graph")) p->pos += 5;
    else return fail(p, MMD_SYNTAX, p->pos, line_end_at(p, p->pos), "missing flowchart header");
    skip_spaces(p);
    if (p->pos + 1 >= p->len) return fail(p, MMD_SYNTAX, p->pos, p->pos, "missing direction");
    char a = p->s[p->pos], b = p->s[p->pos + 1];
    if (p->pos + 2 < p->len && is_id_char((unsigned char)p->s[p->pos + 2])) return fail(p, MMD_SYNTAX, p->pos, line_end_at(p, p->pos), "invalid direction");
    if (a == 'T' && (b == 'B' || b == 'D')) *dir = MMD_TB;
    else if (a == 'B' && b == 'T') *dir = MMD_BT;
    else if (a == 'L' && b == 'R') *dir = MMD_LR;
    else if (a == 'R' && b == 'L') *dir = MMD_RL;
    else return fail(p, MMD_SYNTAX, p->pos, line_end_at(p, p->pos), "invalid direction");
    p->pos += 2;
    skip_spaces(p);
    if (p->pos + 1 < p->len && p->s[p->pos] == '%' && p->s[p->pos + 1] == '%') {
        if (p->pos + 2 < p->len && p->s[p->pos + 2] == '{') return fail(p, MMD_UNSUPPORTED, p->pos, line_end_at(p, p->pos), "unsupported config directive");
        p->pos = line_end_at(p, p->pos);
        skip_spaces(p);
    }
    if (p->pos >= p->len) return MMD_OK;
    if (!is_separator_at(p, p->pos)) return fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid header");
    consume_separator(p);
    return MMD_OK;
}

static int ensure_subgraph_cap(P *p) {
    if (p->subgraph_count < p->subgraph_cap) return 0;
    if (p->subgraph_count >= MMD_MAX_NODES) return 1;
    size_t new_cap = p->subgraph_cap ? p->subgraph_cap * 2 : 16;
    if (new_cap > MMD_MAX_NODES) new_cap = MMD_MAX_NODES;
    MmdSubgraph *ns = (MmdSubgraph *)realloc(p->subgraphs, new_cap * sizeof(MmdSubgraph));
    if (!ns) return 2;
    p->subgraphs = ns;
    p->subgraph_cap = new_cap;
    return 0;
}

static MmdStatus parse_subgraph(P *p) {
    size_t span_begin = p->pos;
    p->pos += 8;
    skip_spaces(p);
    char *id = NULL;
    char *label = NULL;
    char *display_name = NULL;
    size_t label_begin = 0;
    size_t label_end = 0;
    if (p->pos >= p->len) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected subgraph id or title");
    if (p->s[p->pos] == 34) {
        p->pos++;
        label_begin = p->pos;
        while (p->pos < p->len && p->s[p->pos] != 34) p->pos++;
        if (p->pos >= p->len) return fail(p, MMD_SYNTAX, label_begin, line_end_at(p, label_begin), "unterminated subgraph title");
        label_end = p->pos;
        p->pos++;
        if (label_end - label_begin > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, label_begin, label_end, "subgraph title too long");
        if (mmd_label_has_unsupported_html(p->s, label_begin, label_end)) return fail(p, MMD_UNSUPPORTED, label_begin, label_end, "HTML label not supported");
        int title_markdown = mmd_label_is_markdown(p->s, label_begin, label_end);
        label = mmd_normalize_label_copy(p->s, label_begin, label_end, title_markdown);
        if (!label) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        if (label_end - label_begin > MMD_MAX_ID_BYTES) { free(label); return fail(p, MMD_LIMIT, label_begin, label_end, "subgraph id too long"); }
        id = copy_span(p->s, label_begin, label_end);
        if (!id) { free(label); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        display_name = mmd_normalize_label_copy(p->s, label_begin, label_end, title_markdown);
        if (!display_name) { free(id); free(label); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    } else {
        if (!is_id_start((unsigned char)p->s[p->pos])) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected subgraph id");
        size_t id_begin = p->pos;
        while (p->pos < p->len && is_id_char((unsigned char)p->s[p->pos])) p->pos++;
        size_t id_end = p->pos;
        if (id_end - id_begin > MMD_MAX_ID_BYTES) return fail(p, MMD_LIMIT, id_begin, id_end, "subgraph id too long");
        id = copy_span(p->s, id_begin, id_end);
        if (!id) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        skip_spaces(p);
        if (p->pos < p->len && p->s[p->pos] == '[') {
            p->pos++;
            label_begin = p->pos;
            size_t q = p->pos;
            while (q < p->len && p->s[q] != ']') q++;
            if (q >= p->len) { free(id); return fail(p, MMD_SYNTAX, label_begin, line_end_at(p, label_begin), "unterminated subgraph label"); }
            if (q - label_begin > MMD_MAX_LABEL_BYTES) { free(id); return fail(p, MMD_LIMIT, label_begin, q, "subgraph label too long"); }
            if (mmd_label_has_unsupported_html(p->s, label_begin, q)) { free(id); return fail(p, MMD_UNSUPPORTED, label_begin, q, "HTML label not supported"); }
            int label_markdown = mmd_label_is_markdown(p->s, label_begin, q);
            label = mmd_normalize_label_copy(p->s, label_begin, q, label_markdown);
            if (!label) { free(id); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
            label_end = q; p->pos = q + 1;
            display_name = mmd_normalize_label_copy(p->s, label_begin, label_end, label_markdown);
            if (!display_name) { free(id); free(label); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        }
    }
    if (p->subgraph_depth >= MMD_MAX_NESTING_DEPTH) { free(id); if (label) free(label); if (display_name) free(display_name); return fail(p, MMD_LIMIT, span_begin, p->pos, "subgraph nesting too deep"); }
    int ec = ensure_subgraph_cap(p);
    if (ec == 1) { free(id); if (label) free(label); if (display_name) free(display_name); return fail(p, MMD_LIMIT, span_begin, p->pos, "too many subgraphs"); }
    if (ec == 2) { free(id); if (label) free(label); if (display_name) free(display_name); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    size_t idx = p->subgraph_count++;
    p->subgraphs[idx].id = id;
    p->subgraphs[idx].label = label;
    p->subgraphs[idx].display_name = display_name;
    p->subgraphs[idx].direction = MMD_TB;
    p->subgraphs[idx].parent = p->subgraph_depth ? p->subgraph_stack[p->subgraph_depth - 1] : (size_t)-1;
    p->subgraphs[idx].first_node = p->node_count;
    p->subgraphs[idx].node_count = 0;
    p->subgraphs[idx].span.begin = span_begin;
    p->subgraphs[idx].span.end = p->pos;
    p->subgraphs[idx].label_span.begin = label_begin;
    p->subgraphs[idx].label_span.end = label_end;
    p->subgraphs[idx].attributes = NULL;
    p->subgraphs[idx].attribute_count = 0;
    p->subgraphs[idx].members = NULL;
    p->subgraphs[idx].member_count = 0;
    p->subgraph_members[idx] = NULL;
    p->subgraph_member_cap[idx] = 0;
    size_t placeholder = 0;
    if (find_node(p, id, strlen(id), &placeholder)) {
        MmdNode *n = &p->nodes[placeholder];
        if (n->id && strcmp(n->id, id) == 0 && n->label && strcmp(n->label, id) == 0 &&
            n->shape == MMD_RECT && n->shape_name == NULL && n->attributes == NULL &&
            n->attribute_count == 0 && n->label_format == MMD_LABEL_PLAIN) {
            free((void *)n->id);
            free((void *)n->label);
            for (size_t si = 0; si < p->subgraph_count; si++) {
                size_t fn = p->subgraphs[si].first_node;
                size_t nc = p->subgraphs[si].node_count;
                if (fn <= placeholder && placeholder < fn + nc) nc--;
                if (fn > placeholder) fn--;
                p->subgraphs[si].first_node = fn;
                p->subgraphs[si].node_count = nc;
                size_t *mem = p->subgraphs[si].members ? (size_t *)p->subgraphs[si].members : p->subgraph_members[si];
                if (mem) {
                    size_t mc = p->subgraphs[si].member_count;
                    size_t w = 0;
                    for (size_t k = 0; k < mc; k++) {
                        if (mem[k] == placeholder) continue;
                        if (mem[k] > placeholder) mem[k]--;
                        mem[w++] = mem[k];
                    }
                    p->subgraphs[si].member_count = w;
                }
            }
            for (size_t ei = 0; ei < p->edge_count; ei++) {
                if (p->edges[ei].from_kind == MMD_ENDPOINT_NODE) {
                    if (p->edges[ei].from == placeholder) {
                        p->edges[ei].from = idx;
                        p->edges[ei].from_kind = MMD_ENDPOINT_SUBGRAPH;
                        p->edges[ei].from_subgraph = idx;
                    } else if (p->edges[ei].from > placeholder) {
                        p->edges[ei].from--;
                    }
                }
                if (p->edges[ei].to_kind == MMD_ENDPOINT_NODE) {
                    if (p->edges[ei].to == placeholder) {
                        p->edges[ei].to = idx;
                        p->edges[ei].to_kind = MMD_ENDPOINT_SUBGRAPH;
                        p->edges[ei].to_subgraph = idx;
                    } else if (p->edges[ei].to > placeholder) {
                        p->edges[ei].to--;
                    }
                }
            }
            for (size_t ni = placeholder; ni + 1 < p->node_count; ni++) {
                p->nodes[ni] = p->nodes[ni + 1];
            }
            p->node_count--;
        }
    }
    p->subgraph_stack[p->subgraph_depth++] = idx;
    skip_spaces(p);
    if (p->pos < p->len && !is_separator_at(p, p->pos)) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected separator");
    if (p->pos < p->len) consume_separator(p);
    return MMD_OK;
}

static MmdStatus parse_end(P *p) {
    size_t span_begin = p->pos;
    p->pos += 3;
    if (p->subgraph_depth == 0) return fail(p, MMD_SYNTAX, span_begin, p->pos, "unexpected end");
    size_t idx = p->subgraph_stack[--p->subgraph_depth];
    p->subgraphs[idx].node_count = p->node_count - p->subgraphs[idx].first_node;
    p->subgraphs[idx].members = p->subgraph_members[idx];
    p->subgraph_members[idx] = NULL;
    p->subgraph_member_cap[idx] = 0;
    p->subgraphs[idx].span.end = p->pos;
    skip_spaces(p);
    if (p->pos < p->len && !is_separator_at(p, p->pos)) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected separator");
    if (p->pos < p->len) consume_separator(p);
    return MMD_OK;
}

static MmdStatus parse_direction(P *p) {
    p->pos += 9;
    skip_spaces(p);
    if (p->pos + 1 >= p->len) return fail(p, MMD_SYNTAX, p->pos, p->pos, "missing direction");
    char a = p->s[p->pos], b = p->s[p->pos + 1];
    MmdDirection dir;
    if (a == 'T' && (b == 'B' || b == 'D')) dir = MMD_TB;
    else if (a == 'B' && b == 'T') dir = MMD_BT;
    else if (a == 'L' && b == 'R') dir = MMD_LR;
    else if (a == 'R' && b == 'L') dir = MMD_RL;
    else return fail(p, MMD_SYNTAX, p->pos, line_end_at(p, p->pos), "invalid direction");
    p->pos += 2;
    if (p->subgraph_depth > 0) p->subgraphs[p->subgraph_stack[p->subgraph_depth - 1]].direction = dir;
    else p->top_direction = dir;
    skip_spaces(p);
    if (p->pos < p->len && !is_separator_at(p, p->pos)) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected separator");
    if (p->pos < p->len) consume_separator(p);
    return MMD_OK;
}

static int ensure_click_cap(P *p) {
    if (p->click_count < p->click_cap) return 0;
    size_t new_cap = p->click_cap ? p->click_cap * 2 : 8;
    if (new_cap > MMD_MAX_EDGES) return 1;
    MmdClick *arr = (MmdClick *)realloc(p->clicks, new_cap * sizeof(MmdClick));
    if (!arr) return 2;
    p->clicks = arr;
    p->click_cap = new_cap;
    return 0;
}

static int looks_url(const char *s) {
    if (!s) return 0;
    return strncmp(s, "http://", 7) == 0 || strncmp(s, "https://", 7) == 0 || strncmp(s, "//", 2) == 0;
}

static MmdStatus parse_click(P *p) {
    size_t span_begin = p->pos;
    p->pos += 5;
    skip_spaces(p);
    if (p->pos >= p->len || !is_id_start((unsigned char)p->s[p->pos])) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected node id in click");
    size_t id_begin = p->pos;
    while (p->pos < p->len && is_id_char((unsigned char)p->s[p->pos])) p->pos++;
    size_t id_end = p->pos;
    if (id_end - id_begin > MMD_MAX_ID_BYTES) return fail(p, MMD_LIMIT, id_begin, id_end, "click node id too long");
    char *target = copy_span(p->s, id_begin, id_end);
    if (!target) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    char *tok[4];
    size_t tok_count = 0;
    for (size_t i = 0; i < 4; i++) tok[i] = NULL;
    while (tok_count < 4) {
        skip_spaces(p);
        if (p->pos >= p->len || is_separator_at(p, p->pos)) break;
        char *t = NULL;
        if (p->s[p->pos] == '"') {
            p->pos++;
            size_t b = p->pos;
            while (p->pos < p->len && p->s[p->pos] != '"') {
                if (p->s[p->pos] == '\n' || p->s[p->pos] == '\r') {
                    for (size_t j = 0; j < tok_count; j++) free(tok[j]);
                    free(target);
                    return fail(p, MMD_SYNTAX, b, line_end_at(p, b), "newline in quoted click token");
                }
                p->pos++;
            }
            if (p->pos >= p->len) {
                for (size_t j = 0; j < tok_count; j++) free(tok[j]);
                free(target);
                return fail(p, MMD_SYNTAX, b, line_end_at(p, b), "unterminated quoted click token");
            }
            t = copy_span(p->s, b, p->pos);
            p->pos++;
        } else {
            size_t b = p->pos;
            while (p->pos < p->len && p->s[p->pos] != ' ' && p->s[p->pos] != '\t' && !is_separator_at(p, p->pos)) p->pos++;
            t = copy_span(p->s, b, p->pos);
        }
        if (!t) {
            for (size_t j = 0; j < tok_count; j++) free(tok[j]);
            free(target);
            return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        }
        tok[tok_count] = t;
        tok_count++;
    }
    if (tok_count == 0) {
        free(target);
        return fail(p, MMD_SYNTAX, span_begin, p->pos, "expected click action");
    }
    MmdClickKind kind = MMD_CLICK_CALLBACK;
    char *url = NULL;
    char *callback = NULL;
    char *tooltip = NULL;
    char *target_attr = NULL;
    int prefix = 0;
    if (strcmp(tok[0], "call") == 0) {
        kind = MMD_CLICK_CALL;
        prefix = 1;
        if (tok_count >= 2) callback = tok[1];
        if (tok_count >= 3) tooltip = tok[2];
        if (tok_count >= 4) {
            if (strcmp(tok[3], "_blank") == 0) target_attr = tok[3];
            else {
                for (size_t j = 0; j < tok_count; j++) free(tok[j]);
                free(target);
                return fail(p, MMD_SYNTAX, p->pos, p->pos, "unexpected click argument");
            }
        }
    } else if (strcmp(tok[0], "href") == 0) {
        kind = MMD_CLICK_HREF;
        prefix = 1;
        if (tok_count >= 2) url = tok[1];
        if (tok_count >= 3) tooltip = tok[2];
        if (tok_count >= 4) {
            if (strcmp(tok[3], "_blank") == 0) target_attr = tok[3];
            else {
                for (size_t j = 0; j < tok_count; j++) free(tok[j]);
                free(target);
                return fail(p, MMD_SYNTAX, p->pos, p->pos, "unexpected click argument");
            }
        }
    } else if (looks_url(tok[0])) {
        kind = MMD_CLICK_HREF;
        url = tok[0];
        if (tok_count >= 2) {
            if (strcmp(tok[1], "_blank") == 0) target_attr = tok[1];
            else tooltip = tok[1];
        }
        if (tok_count >= 3) {
            if (target_attr) {
                for (size_t j = 0; j < tok_count; j++) free(tok[j]);
                free(target);
                return fail(p, MMD_SYNTAX, p->pos, p->pos, "unexpected click argument");
            }
            if (strcmp(tok[2], "_blank") == 0) target_attr = tok[2];
            else {
                for (size_t j = 0; j < tok_count; j++) free(tok[j]);
                free(target);
                return fail(p, MMD_SYNTAX, p->pos, p->pos, "unexpected click argument");
            }
        }
    } else {
        kind = MMD_CLICK_CALLBACK;
        callback = tok[0];
        if (tok_count >= 2) {
            if (strcmp(tok[1], "_blank") == 0) target_attr = tok[1];
            else tooltip = tok[1];
        }
        if (tok_count >= 3) {
            if (target_attr) {
                for (size_t j = 0; j < tok_count; j++) free(tok[j]);
                free(target);
                return fail(p, MMD_SYNTAX, p->pos, p->pos, "unexpected click argument");
            }
            if (strcmp(tok[2], "_blank") == 0) target_attr = tok[2];
            else {
                for (size_t j = 0; j < tok_count; j++) free(tok[j]);
                free(target);
                return fail(p, MMD_SYNTAX, p->pos, p->pos, "unexpected click argument");
            }
        }
    }
    if (tok_count > (prefix ? 4 : 3)) {
        for (size_t j = 0; j < tok_count; j++) free(tok[j]);
        free(target);
        return fail(p, MMD_SYNTAX, p->pos, p->pos, "unexpected click argument");
    }
    int ec = ensure_click_cap(p);
    if (ec == 1) {
        for (size_t j = 0; j < tok_count; j++) free(tok[j]);
        free(target);
        return fail(p, MMD_LIMIT, span_begin, p->pos, "too many clicks");
    }
    if (ec == 2) {
        for (size_t j = 0; j < tok_count; j++) free(tok[j]);
        free(target);
        return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    }
    size_t idx = p->click_count++;
    p->clicks[idx].target = target;
    p->clicks[idx].kind = kind;
    p->clicks[idx].url = url;
    p->clicks[idx].callback = callback;
    p->clicks[idx].call = NULL;
    p->clicks[idx].tooltip = tooltip;
    p->clicks[idx].target_attr = target_attr;
    p->clicks[idx].span.begin = span_begin;
    p->clicks[idx].span.end = p->pos;
    for (size_t j = 0; j < tok_count; j++) {
        if (tok[j] && tok[j] != url && tok[j] != callback && tok[j] != tooltip && tok[j] != target_attr) free(tok[j]);
    }
    skip_spaces(p);
    if (p->pos < p->len && !is_separator_at(p, p->pos)) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected separator");
    if (p->pos < p->len) consume_separator(p);
    return MMD_OK;
}

static void free_edge_attribute_array(MmdAttribute *a, size_t count) {
    if (!a) return;
    for (size_t i = 0; i < count; i++) {
        if (a[i].key) free((void *)a[i].key);
        if (a[i].value) free((void *)a[i].value);
    }
    free(a);
}

static int find_edge_by_id(const P *p, const char *id, size_t *out_idx) {
    for (size_t i = 0; i < p->edge_count; i++) {
        if (p->edges[i].edge_id && strcmp(p->edges[i].edge_id, id) == 0) {
            if (out_idx) *out_idx = i;
            return 1;
        }
    }
    return 0;
}

static MmdStatus parse_edge_attribute_block(P *p, MmdAttribute **out_attrs, size_t *out_count) {
    if (p->pos >= p->len || p->s[p->pos] != '{') return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected edge attribute block");
    p->pos++;
    MmdAttribute *arr = NULL;
    size_t count = 0;
    for (;;) {
        skip_spaces(p);
        if (p->pos >= p->len) { free_edge_attribute_array(arr, count); return fail(p, MMD_SYNTAX, p->pos, p->pos, "unterminated edge attribute block"); }
        if (p->s[p->pos] == '}') { p->pos++; break; }
        size_t key_begin = p->pos;
        while (p->pos < p->len && p->s[p->pos] != ':' && p->s[p->pos] != ',' && p->s[p->pos] != '}' && p->s[p->pos] != ' ' && p->s[p->pos] != 9 && p->s[p->pos] != 10 && p->s[p->pos] != 13) p->pos++;
        size_t key_end = p->pos;
        if (key_end == key_begin) { free_edge_attribute_array(arr, count); return fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid edge attribute key"); }
        skip_spaces(p);
        if (p->pos >= p->len || p->s[p->pos] != ':') { free_edge_attribute_array(arr, count); return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected ':' in edge attribute"); }
        p->pos++;
        skip_spaces(p);
        int quoted = 0;
        size_t value_begin = p->pos;
        size_t value_end = p->pos;
        if (p->pos < p->len && p->s[p->pos] == '"') {
            quoted = 1;
            p->pos++;
            while (p->pos < p->len && p->s[p->pos] != '"') p->pos++;
            if (p->pos >= p->len) { free_edge_attribute_array(arr, count); return fail(p, MMD_SYNTAX, value_begin, p->pos, "unterminated quoted edge attribute value"); }
            value_end = p->pos;
            p->pos++;
        } else {
            while (p->pos < p->len && p->s[p->pos] != ',' && p->s[p->pos] != '}' && p->s[p->pos] != ' ' && p->s[p->pos] != 9 && p->s[p->pos] != 10 && p->s[p->pos] != 13) p->pos++;
            value_end = p->pos;
        }
        if (value_end == value_begin) { free_edge_attribute_array(arr, count); return fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid edge attribute value"); }
        char *kc = copy_span(p->s, key_begin, key_end);
        if (!kc) { free_edge_attribute_array(arr, count); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        char *vc = copy_span(p->s, value_begin, value_end);
        if (!vc) { free(kc); free_edge_attribute_array(arr, count); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        MmdAttribute *narr = (MmdAttribute *)malloc((count + 1) * sizeof(MmdAttribute));
        if (!narr) { free(kc); free(vc); free_edge_attribute_array(arr, count); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        if (count) memcpy(narr, arr, count * sizeof(MmdAttribute));
        narr[count].key = kc;
        narr[count].value = vc;
        narr[count].kind = classify_attr_value(p->s, value_begin, value_end, quoted);
        narr[count].quoted = quoted;
        narr[count].span.begin = key_begin;
        narr[count].span.end = value_end;
        free(arr);
        arr = narr;
        count++;
        skip_spaces(p);
        if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; continue; }
        if (p->pos < p->len && p->s[p->pos] != '}') { free_edge_attribute_array(arr, count); return fail(p, MMD_INVALID_NAMED_SHAPE, p->pos, p->pos, "missing comma in edge attribute block"); }
    }
    *out_attrs = arr;
    *out_count = count;
    return MMD_OK;
}

static MmdStatus attach_edge_attributes_by_idx(P *p, size_t idx, MmdAttribute *attrs, size_t attr_count) {
    if (attr_count == 0) return MMD_OK;
    MmdAttribute *old = (MmdAttribute *)p->edges[idx].attributes;
    size_t old_count = p->edges[idx].attribute_count;
    MmdAttribute *arr = (MmdAttribute *)malloc((old_count + attr_count) * sizeof(MmdAttribute));
    if (!arr) { free_edge_attribute_array(attrs, attr_count); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    if (old_count) memcpy(arr, old, old_count * sizeof(MmdAttribute));
    for (size_t i = 0; i < attr_count; i++) arr[old_count + i] = attrs[i];
    free(old);
    p->edges[idx].attributes = arr;
    p->edges[idx].attribute_count = old_count + attr_count;
    free(attrs);
    return MMD_OK;
}

static int ensure_style_cap(P *p);
static int ensure_class_def_cap(P *p);
static int ensure_class_assignment_cap(P *p);
static int ensure_link_style_cap(P *p);
static MmdStatus parse_style_attributes(P *p, MmdAttribute **out_attrs, size_t *out_count);
static MmdStatus parse_style(P *p);
static MmdStatus parse_class_def(P *p);
static MmdStatus parse_class_assignment(P *p);
static MmdStatus parse_link_style(P *p);
static MmdStatus parse_inline_class(P *p, size_t node_idx);
static void free_attribute_array(MmdAttribute *attrs, size_t count) {
    if (!attrs) return;
    for (size_t i = 0; i < count; i++) {
        if (attrs[i].key) free((void *)attrs[i].key);
        if (attrs[i].value) free((void *)attrs[i].value);
    }
    free(attrs);
}

static int ensure_style_cap(P *p) {
    if (p->style_count < p->style_cap) return 0;
    size_t new_cap = p->style_cap ? p->style_cap * 2 : 8;
    if (new_cap > MMD_MAX_EDGES) new_cap = MMD_MAX_EDGES;
    if (p->style_count >= new_cap) return 1;
    MmdStyle *arr = (MmdStyle *)realloc(p->styles, new_cap * sizeof(MmdStyle));
    if (!arr) return 2;
    p->styles = arr;
    p->style_cap = new_cap;
    return 0;
}

static int ensure_class_def_cap(P *p) {
    if (p->class_def_count < p->class_def_cap) return 0;
    size_t new_cap = p->class_def_cap ? p->class_def_cap * 2 : 8;
    if (new_cap > MMD_MAX_NODES) new_cap = MMD_MAX_NODES;
    if (p->class_def_count >= new_cap) return 1;
    MmdClassDef *arr = (MmdClassDef *)realloc(p->class_defs, new_cap * sizeof(MmdClassDef));
    if (!arr) return 2;
    p->class_defs = arr;
    p->class_def_cap = new_cap;
    return 0;
}

static int ensure_class_assignment_cap(P *p) {
    if (p->class_assignment_count < p->class_assignment_cap) return 0;
    size_t new_cap = p->class_assignment_cap ? p->class_assignment_cap * 2 : 8;
    if (new_cap > MMD_MAX_EDGES) new_cap = MMD_MAX_EDGES;
    if (p->class_assignment_count >= new_cap) return 1;
    MmdClassAssignment *arr = (MmdClassAssignment *)realloc(p->class_assignments, new_cap * sizeof(MmdClassAssignment));
    if (!arr) return 2;
    p->class_assignments = arr;
    p->class_assignment_cap = new_cap;
    return 0;
}

static int ensure_link_style_cap(P *p) {
    if (p->link_style_count < p->link_style_cap) return 0;
    size_t new_cap = p->link_style_cap ? p->link_style_cap * 2 : 8;
    if (new_cap > MMD_MAX_EDGES) new_cap = MMD_MAX_EDGES;
    if (p->link_style_count >= new_cap) return 1;
    MmdLinkStyle *arr = (MmdLinkStyle *)realloc(p->link_styles, new_cap * sizeof(MmdLinkStyle));
    if (!arr) return 2;
    p->link_styles = arr;
    p->link_style_cap = new_cap;
    return 0;
}

static MmdStatus parse_style_attributes(P *p, MmdAttribute **out_attrs, size_t *out_count) {
    MmdAttribute *attrs = NULL;
    size_t count = 0;
    size_t cap = 0;
    for (;;) {
        skip_spaces(p);
        if (p->pos >= p->len || is_separator_at(p, p->pos)) break;
        if (p->s[p->pos] == ',') { p->pos++; continue; }
        size_t key_begin = p->pos;
        while (p->pos < p->len && p->s[p->pos] != ':' && p->s[p->pos] != ',' && p->s[p->pos] != ' ' && p->s[p->pos] != '\t' && !is_separator_at(p, p->pos)) p->pos++;
        size_t key_end = p->pos;
        while (key_end > key_begin && (p->s[key_end - 1] == ' ' || p->s[key_end - 1] == '\t')) key_end--;
        if (key_end == key_begin) { free_attribute_array(attrs, count); return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected style attribute key"); }
        if (p->pos >= p->len || p->s[p->pos] != ':') { free_attribute_array(attrs, count); return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected ':' in style attribute"); }
        p->pos++;
        skip_spaces(p);
        size_t val_begin = p->pos;
        size_t val_end = p->pos;
        int quoted = p->pos < p->len && p->s[p->pos] == '"';
        if (quoted) {
            p->pos++;
            val_begin = p->pos;
            while (p->pos < p->len && p->s[p->pos] != '"') {
                if (p->s[p->pos] == '\n' || p->s[p->pos] == '\r') { free_attribute_array(attrs, count); return fail(p, MMD_SYNTAX, val_begin, line_end_at(p, val_begin), "newline in quoted style value"); }
                p->pos++;
            }
            if (p->pos >= p->len) { free_attribute_array(attrs, count); return fail(p, MMD_SYNTAX, val_begin, line_end_at(p, val_begin), "unterminated quoted style value"); }
            val_end = p->pos;
            p->pos++;
        } else {
            while (p->pos < p->len && p->s[p->pos] != ',' && !is_separator_at(p, p->pos)) p->pos++;
            val_end = p->pos;
            while (val_end > val_begin && (p->s[val_end - 1] == ' ' || p->s[val_end - 1] == '\t')) val_end--;
        }
        char *key = copy_span(p->s, key_begin, key_end);
        char *val = copy_span(p->s, val_begin, val_end);
        if (!key || !val) { free(key); free(val); free_attribute_array(attrs, count); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        if (count >= cap) {
            size_t new_cap = cap ? cap * 2 : 8;
            if (new_cap > MMD_MAX_EDGES) { free(key); free(val); free_attribute_array(attrs, count); return fail(p, MMD_LIMIT, p->pos, p->pos, "too many style attributes"); }
            MmdAttribute *na = (MmdAttribute *)realloc(attrs, new_cap * sizeof(MmdAttribute));
            if (!na) { free(key); free(val); free_attribute_array(attrs, count); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
            attrs = na;
            cap = new_cap;
        }
        attrs[count].key = key;
        attrs[count].value = val;
        attrs[count].kind = classify_attr_value(p->s, val_begin, val_end, quoted);
        attrs[count].quoted = quoted;
        attrs[count].span.begin = key_begin;
        attrs[count].span.end = val_end;
        count++;
        skip_spaces(p);
        if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; continue; }
        if (p->pos >= p->len || is_separator_at(p, p->pos)) break;
        free_attribute_array(attrs, count);
        return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected ',' or separator after style attribute");
    }
    *out_attrs = attrs;
    *out_count = count;
    return MMD_OK;
}

static MmdStatus parse_style(P *p) {
    size_t span_begin = p->pos;
    p->pos += 5;
    skip_spaces(p);
    if (p->pos >= p->len) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected style target");
    char *target = NULL;
    MmdStyleTargetKind kind = MMD_STYLE_TARGET_NODE;
    if (p->pos + 7 <= p->len && memcmp(p->s + p->pos, "default", 7) == 0 && (p->pos + 7 >= p->len || !is_id_char((unsigned char)p->s[p->pos + 7]))) {
        target = copy_span(p->s, p->pos, p->pos + 7);
        if (!target) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        p->pos += 7;
        kind = MMD_STYLE_TARGET_DEFAULT;
    } else {
        if (!is_id_start((unsigned char)p->s[p->pos])) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected style target");
        size_t id_begin = p->pos;
        while (p->pos < p->len && is_id_char((unsigned char)p->s[p->pos])) p->pos++;
        size_t id_end = p->pos;
        if (id_end - id_begin > MMD_MAX_ID_BYTES) return fail(p, MMD_LIMIT, id_begin, id_end, "style target too long");
        target = copy_span(p->s, id_begin, id_end);
        if (!target) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    }
    skip_spaces(p);
    MmdAttribute *attrs = NULL;
    size_t attr_count = 0;
    MmdStatus st = parse_style_attributes(p, &attrs, &attr_count);
    if (st != MMD_OK) { free(target); return st; }
    if (attr_count == 0) { free(target); free_attribute_array(attrs, attr_count); return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected style attributes"); }
    int ec = ensure_style_cap(p);
    if (ec == 1) { free(target); free_attribute_array(attrs, attr_count); return fail(p, MMD_LIMIT, span_begin, p->pos, "too many styles"); }
    if (ec == 2) { free(target); free_attribute_array(attrs, attr_count); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    size_t idx = p->style_count++;
    p->styles[idx].target = target;
    p->styles[idx].target_kind = kind;
    p->styles[idx].attributes = attrs;
    p->styles[idx].attribute_count = attr_count;
    p->styles[idx].span.begin = span_begin;
    p->styles[idx].span.end = p->pos;
    skip_spaces(p);
    if (p->pos < p->len && !is_separator_at(p, p->pos)) { free(target); free_attribute_array(attrs, attr_count); p->style_count--; return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected separator"); }
    if (p->pos < p->len) consume_separator(p);
    return MMD_OK;
}

static MmdStatus parse_class_def(P *p) {
    size_t span_begin = p->pos;
    p->pos += 8;
    skip_spaces(p);
    if (p->pos >= p->len || !is_id_start((unsigned char)p->s[p->pos])) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected class name");
    size_t id_begin = p->pos;
    while (p->pos < p->len && is_id_char((unsigned char)p->s[p->pos])) p->pos++;
    size_t id_end = p->pos;
    if (id_end - id_begin > MMD_MAX_ID_BYTES) return fail(p, MMD_LIMIT, id_begin, id_end, "class name too long");
    char *name = copy_span(p->s, id_begin, id_end);
    if (!name) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    skip_spaces(p);
    MmdAttribute *attrs = NULL;
    size_t attr_count = 0;
    MmdStatus st = parse_style_attributes(p, &attrs, &attr_count);
    if (st != MMD_OK) { free(name); return st; }
    if (attr_count == 0) { free(name); free_attribute_array(attrs, attr_count); return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected class attributes"); }
    int ec = ensure_class_def_cap(p);
    if (ec == 1) { free(name); free_attribute_array(attrs, attr_count); return fail(p, MMD_LIMIT, span_begin, p->pos, "too many class definitions"); }
    if (ec == 2) { free(name); free_attribute_array(attrs, attr_count); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    size_t idx = p->class_def_count++;
    p->class_defs[idx].name = name;
    p->class_defs[idx].attributes = attrs;
    p->class_defs[idx].attribute_count = attr_count;
    p->class_defs[idx].span.begin = span_begin;
    p->class_defs[idx].span.end = p->pos;
    skip_spaces(p);
    if (p->pos < p->len && !is_separator_at(p, p->pos)) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected separator");
    if (p->pos < p->len) consume_separator(p);
    return MMD_OK;
}

static MmdStatus parse_class_assignment(P *p) {
    size_t span_begin = p->pos;
    p->pos += 5;
    skip_spaces(p);
    if (p->pos >= p->len) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected class target");
    char *targets[MMD_MAX_GROUP];
    size_t target_count = 0;
    for (;;) {
        if (!is_id_start((unsigned char)p->s[p->pos])) {
            for (size_t i = 0; i < target_count; i++) free(targets[i]);
            return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected class target");
        }
        size_t id_begin = p->pos;
        while (p->pos < p->len && is_id_char((unsigned char)p->s[p->pos])) p->pos++;
        size_t id_end = p->pos;
        if (id_end - id_begin > MMD_MAX_ID_BYTES) {
            for (size_t i = 0; i < target_count; i++) free(targets[i]);
            return fail(p, MMD_LIMIT, id_begin, id_end, "class target too long");
        }
        char *t = copy_span(p->s, id_begin, id_end);
        if (!t) {
            for (size_t i = 0; i < target_count; i++) free(targets[i]);
            return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        }
        if (target_count >= MMD_MAX_GROUP) {
            free(t);
            for (size_t i = 0; i < target_count; i++) free(targets[i]);
            return fail(p, MMD_LIMIT, p->pos, p->pos, "too many class targets");
        }
        targets[target_count++] = t;
        skip_spaces(p);
        if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; skip_spaces(p); continue; }
        break;
    }
    if (p->pos >= p->len || !is_id_start((unsigned char)p->s[p->pos])) {
        for (size_t i = 0; i < target_count; i++) free(targets[i]);
        return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected class name");
    }
    size_t id_begin = p->pos;
    while (p->pos < p->len && is_id_char((unsigned char)p->s[p->pos])) p->pos++;
    size_t id_end = p->pos;
    if (id_end - id_begin > MMD_MAX_ID_BYTES) {
        for (size_t i = 0; i < target_count; i++) free(targets[i]);
        return fail(p, MMD_LIMIT, id_begin, id_end, "class name too long");
    }
    char *class_name = copy_span(p->s, id_begin, id_end);
    if (!class_name) {
        for (size_t i = 0; i < target_count; i++) free(targets[i]);
        return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    }
    for (size_t i = 0; i < target_count; i++) {
        int ec = ensure_class_assignment_cap(p);
        if (ec == 1) {
            free(class_name);
            for (size_t j = i; j < target_count; j++) free(targets[j]);
            return fail(p, MMD_LIMIT, span_begin, p->pos, "too many class assignments");
        }
        if (ec == 2) {
            free(class_name);
            for (size_t j = i; j < target_count; j++) free(targets[j]);
            return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        }
        char *cn = copy_span(class_name, 0, strlen(class_name));
        if (!cn) {
            free(class_name);
            for (size_t j = i; j < target_count; j++) free(targets[j]);
            return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        }
        size_t idx = p->class_assignment_count++;
        p->class_assignments[idx].class_name = cn;
        p->class_assignments[idx].target = targets[i];
        p->class_assignments[idx].span.begin = span_begin;
        p->class_assignments[idx].span.end = p->pos;
    }
    free(class_name);
    skip_spaces(p);
    if (p->pos < p->len && !is_separator_at(p, p->pos)) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected separator");
    if (p->pos < p->len) consume_separator(p);
    return MMD_OK;
}

static MmdStatus parse_link_style(P *p) {
    size_t span_begin = p->pos;
    p->pos += 9;
    skip_spaces(p);
    if (p->pos >= p->len || (!is_id_start((unsigned char)p->s[p->pos]) && !((p->s[p->pos] >= '0' && p->s[p->pos] <= '9')))) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected linkStyle selector");
    size_t sel_begin = p->pos;
    size_t sel_end = p->pos;
    while (p->pos < p->len && (is_id_char((unsigned char)p->s[p->pos]) || (p->s[p->pos] >= '0' && p->s[p->pos] <= '9'))) p->pos++;
    sel_end = p->pos;
    for (;;) {
        size_t save = p->pos;
        skip_spaces(p);
        if (p->pos < p->len && p->s[p->pos] == ',') {
            p->pos++;
            skip_spaces(p);
            if (p->pos >= p->len || (!is_id_start((unsigned char)p->s[p->pos]) && !((p->s[p->pos] >= '0' && p->s[p->pos] <= '9')))) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected linkStyle selector");
            while (p->pos < p->len && (is_id_char((unsigned char)p->s[p->pos]) || (p->s[p->pos] >= '0' && p->s[p->pos] <= '9'))) p->pos++;
            sel_end = p->pos;
        } else {
            p->pos = save;
            break;
        }
    }
    char *selector = copy_span(p->s, sel_begin, sel_end);
    if (!selector) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    skip_spaces(p);
    MmdAttribute *attrs = NULL;
    size_t attr_count = 0;
    MmdStatus st = parse_style_attributes(p, &attrs, &attr_count);
    if (st != MMD_OK) { free(selector); return st; }
    if (attr_count == 0) { free(selector); free_attribute_array(attrs, attr_count); return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected linkStyle attributes"); }
    if (p->edge_count > 0) {
        const char *s = selector;
        while (*s) {
            while (*s == ' ' || *s == ',') s++;
            if (!*s) break;
            if (*s >= '0' && *s <= '9') {
                size_t num = 0;
                while (*s >= '0' && *s <= '9') {
                    if (num > (size_t)-1 / 10) num = (size_t)-1;
                    else num = num * 10 + (size_t)(*s - '0');
                    s++;
                }
                if (num >= p->edge_count) {
                    free(selector);
                    free_attribute_array(attrs, attr_count);
                    return fail(p, MMD_SYNTAX, span_begin, p->pos, "linkStyle selector references unknown edge");
                }
            } else {
                while (*s && *s != ',') s++;
            }
        }
    }
    int ec = ensure_link_style_cap(p);
    if (ec == 1) { free(selector); free_attribute_array(attrs, attr_count); return fail(p, MMD_LIMIT, span_begin, p->pos, "too many link styles"); }
    if (ec == 2) { free(selector); free_attribute_array(attrs, attr_count); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    size_t idx = p->link_style_count++;
    p->link_styles[idx].selector = selector;
    p->link_styles[idx].attributes = attrs;
    p->link_styles[idx].attribute_count = attr_count;
    p->link_styles[idx].span.begin = span_begin;
    p->link_styles[idx].span.end = p->pos;
    skip_spaces(p);
    if (p->pos < p->len && !is_separator_at(p, p->pos)) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected separator");
    if (p->pos < p->len) consume_separator(p);
    return MMD_OK;
}

static MmdStatus parse_inline_class(P *p, size_t node_idx) {
    if (p->pos + 3 > p->len || memcmp(p->s + p->pos, ":::", 3) != 0) return MMD_OK;
    size_t span_begin = p->pos;
    p->pos += 3;
    if (p->pos >= p->len || !is_id_start((unsigned char)p->s[p->pos])) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected class name after :::");
    size_t id_begin = p->pos;
    while (p->pos < p->len && is_id_char((unsigned char)p->s[p->pos])) p->pos++;
    size_t id_end = p->pos;
    if (id_end - id_begin > MMD_MAX_ID_BYTES) return fail(p, MMD_LIMIT, id_begin, id_end, "class name too long");
    const char *node_id = p->nodes[node_idx].id;
    if (!node_id) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    char *class_name = copy_span(p->s, id_begin, id_end);
    if (!class_name) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    char *target = copy_span(node_id, 0, strlen(node_id));
    if (!target) { free(class_name); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    int ec = ensure_class_assignment_cap(p);
    if (ec == 1) { free(class_name); free(target); return fail(p, MMD_LIMIT, span_begin, p->pos, "too many class assignments"); }
    if (ec == 2) { free(class_name); free(target); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    size_t idx = p->class_assignment_count++;
    p->class_assignments[idx].class_name = class_name;
    p->class_assignments[idx].target = target;
    p->class_assignments[idx].span.begin = span_begin;
    p->class_assignments[idx].span.end = p->pos;
    return MMD_OK;
}

static MmdStatus parse_statement(P *p, size_t *stmt_count) {
    MmdStatus st = skip_blank_and_comments(p);
    if (st != MMD_OK) return st;
    if (p->pending_edge_id) { free(p->pending_edge_id); p->pending_edge_id = NULL; }
    p->pending_style = MMD_EDGE_SOLID;
    p->pending_arrow = MMD_ARROW_NONE;
    p->pending_length = 0;
    p->pending_start_marker = MMD_ARROW_NONE;
    p->pending_end_marker = MMD_ARROW_NONE;
    p->pending_invisible = 0;
    p->pending_edge_attributes = NULL;
    p->pending_edge_attribute_count = 0;
    p->pending_label_span.begin = 0;
    p->pending_label_span.end = 0;
    if (p->pos >= p->len) return MMD_OK;
    if (keyword_at(p, "subgraph")) { st = parse_subgraph(p); if (st != MMD_OK) return st; (*stmt_count)++; return MMD_OK; }
    if (keyword_at(p, "end")) { st = parse_end(p); if (st != MMD_OK) return st; (*stmt_count)++; return MMD_OK; }
    if (keyword_at(p, "direction")) { st = parse_direction(p); if (st != MMD_OK) return st; (*stmt_count)++; return MMD_OK; }
    if (keyword_at(p, "click")) { st = parse_click(p); if (st != MMD_OK) return st; (*stmt_count)++; return MMD_OK; }
    if (keyword_at(p, "style")) { st = parse_style(p); if (st != MMD_OK) return st; (*stmt_count)++; return MMD_OK; }
    if (keyword_at(p, "classDef")) { st = parse_class_def(p); if (st != MMD_OK) return st; (*stmt_count)++; return MMD_OK; }
    if (keyword_at(p, "class")) { st = parse_class_assignment(p); if (st != MMD_OK) return st; (*stmt_count)++; return MMD_OK; }
    if (keyword_at(p, "linkStyle")) { st = parse_link_style(p); if (st != MMD_OK) return st; (*stmt_count)++; return MMD_OK; }
    if (keyword_at(p, "accTitle") || keyword_at(p, "accDescr")) return fail(p, MMD_UNSUPPORTED, p->pos, line_end_at(p, p->pos), "unsupported accessibility directive");
    if (keyword_at(p, "sequenceDiagram")) return fail(p, MMD_UNSUPPORTED, p->pos, line_end_at(p, p->pos), "unsupported syntax");
    if (p->pos < p->len && (p->s[p->pos] == '@' || p->s[p->pos] == '&' || p->s[p->pos] == '<')) return fail(p, MMD_UNSUPPORTED, p->pos, line_end_at(p, p->pos), "unsupported syntax");
    if (p->pos < p->len && is_id_start((unsigned char)p->s[p->pos])) {
        size_t q = p->pos;
        while (q < p->len && is_id_char((unsigned char)p->s[q])) q++;
        if (q < p->len && p->s[q] == '@') {
            size_t id_begin = p->pos;
            size_t id_end = q;
            size_t id_len = id_end - id_begin;
            if (id_len > MMD_MAX_ID_BYTES) return fail(p, MMD_LIMIT, id_begin, id_end, "edge id too long");
            char *eid = copy_span(p->s, id_begin, id_end);
            if (!eid) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
            size_t node_idx = 0;
            if (!find_node(p, eid, id_len, &node_idx)) {
                size_t edge_idx = 0;
                if (find_edge_by_id(p, eid, &edge_idx)) {
                    p->pos = q + 1;
                    skip_spaces(p);
                    if (p->pos < p->len && p->s[p->pos] == '{') {
                        MmdAttribute *attrs = NULL;
                        size_t attr_count = 0;
                        st = parse_edge_attribute_block(p, &attrs, &attr_count);
                        if (st != MMD_OK) { free(eid); return st; }
                        st = attach_edge_attributes_by_idx(p, edge_idx, attrs, attr_count);
                        free(eid);
                        if (st != MMD_OK) return st;
                        (*stmt_count)++;
                        skip_spaces(p);
                        if (p->pos + 1 < p->len && p->s[p->pos] == '%' && p->s[p->pos + 1] == '%') p->pos = line_end_at(p, p->pos);
                        skip_spaces(p);
                        if (p->pos >= p->len || is_separator_at(p, p->pos)) return MMD_OK;
                        return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected separator");
                    }
                }
            }
            free(eid);
            p->pos = id_begin;
        }
    }
    size_t from_idx = 0;
    int from_is_subgraph = 0;
    size_t from_sg_idx = 0;
    p->pending_from_kind = MMD_ENDPOINT_NODE;
    p->pending_from_subgraph = 0;
    if (p->pos < p->len && is_id_start((unsigned char)p->s[p->pos])) {
        size_t q = p->pos;
        while (q < p->len && is_id_char((unsigned char)p->s[q])) q++;
        int boundary = 0;
        if (q >= p->len) boundary = 1;
        else {
            unsigned char c = (unsigned char)p->s[q];
            if (c == ' ' || c == 9 || c == 10 || c == 13 || c == '-' || c == '=' || c == '~' || c == '&' || c == ';') boundary = 1;
            else if (c == '<' && q + 1 < p->len && p->s[q + 1] == '-') boundary = 1;
        }
        if (boundary && find_subgraph_by_id(p, p->s + p->pos, q - p->pos, &from_sg_idx)) {
            from_is_subgraph = 1;
            p->pos = q;
            p->pending_from_kind = MMD_ENDPOINT_SUBGRAPH;
            p->pending_from_subgraph = from_sg_idx;
            from_idx = from_sg_idx;
        }
    }
    if (!from_is_subgraph) {
        st = parse_node(p, &from_idx);
        if (st != MMD_OK) return st;
    }
    size_t sources[MMD_MAX_GROUP];
    size_t source_count = 0;
    if (from_is_subgraph) {
        sources[source_count++] = from_idx;
    } else {
        st = collect_node_group(p, from_idx, sources, &source_count);
        if (st != MMD_OK) return st;
    }
    (*stmt_count)++;
    skip_spaces(p);
    skip_to_continued_edge(p);
    if (p->pos >= p->len || is_separator_at(p, p->pos)) return MMD_OK;
    if (p->pos < p->len && p->s[p->pos] == '@') return fail(p, MMD_UNSUPPORTED, p->pos, line_end_at(p, p->pos), "unsupported syntax");
    if (p->pos < p->len && is_id_start((unsigned char)p->s[p->pos])) {
        size_t q = p->pos;
        while (q < p->len && is_id_char((unsigned char)p->s[q])) q++;
        if (q < p->len && p->s[q] == '@') {
            size_t id_begin = p->pos;
            size_t id_end = q;
            if (id_end - id_begin > MMD_MAX_ID_BYTES) return fail(p, MMD_LIMIT, id_begin, id_end, "edge id too long");
            char *eid = copy_span(p->s, id_begin, id_end);
            if (!eid) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
            if (p->pending_edge_id) free(p->pending_edge_id);
            p->pending_edge_id = eid;
            p->pos = q + 1;
            skip_spaces(p);
            if (p->pos < p->len && p->s[p->pos] == '{') {
                p->pos++;
                for (;;) {
                    skip_spaces(p);
                    if (p->pos >= p->len) return fail(p, MMD_SYNTAX, p->pos, p->pos, "unterminated edge attribute block");
                    if (p->s[p->pos] == '}') { p->pos++; break; }
                    size_t key_begin = p->pos;
                    while (p->pos < p->len && p->s[p->pos] != ':' && p->s[p->pos] != ',' && p->s[p->pos] != '}' && p->s[p->pos] != ' ' && p->s[p->pos] != 9 && p->s[p->pos] != 10 && p->s[p->pos] != 13) p->pos++;
                    size_t key_end = p->pos;
                    if (key_end == key_begin) return fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid edge attribute key");
                    skip_spaces(p);
                    if (p->pos >= p->len || p->s[p->pos] != ':') return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected ':' in edge attribute");
                    p->pos++;
                    skip_spaces(p);
                    int quoted = 0;
                    size_t value_begin = p->pos;
                    size_t value_end = p->pos;
                    if (p->pos < p->len && p->s[p->pos] == '"') {
                        quoted = 1;
                        p->pos++;
                        while (p->pos < p->len && p->s[p->pos] != '"') p->pos++;
                        if (p->pos >= p->len) return fail(p, MMD_SYNTAX, value_begin, p->pos, "unterminated quoted edge attribute value");
                        value_end = p->pos;
                        p->pos++;
                    } else {
                        while (p->pos < p->len && p->s[p->pos] != ',' && p->s[p->pos] != '}' && p->s[p->pos] != ' ' && p->s[p->pos] != 9 && p->s[p->pos] != 10 && p->s[p->pos] != 13) p->pos++;
                        value_end = p->pos;
                    }
                    if (value_end == value_begin) return fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid edge attribute value");
                    size_t attr_span_begin = key_begin;
                    size_t attr_span_end = value_end;
                    char *kc = copy_span(p->s, key_begin, key_end);
                    if (!kc) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
                    char *vc = copy_span(p->s, value_begin, value_end);
                    if (!vc) { free(kc); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
                    size_t old_count = p->pending_edge_attribute_count;
                    MmdAttribute *old_arr = (MmdAttribute *)p->pending_edge_attributes;
                    MmdAttribute *arr = (MmdAttribute *)malloc((old_count + 1) * sizeof(MmdAttribute));
                    if (!arr) { free(kc); free(vc); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
                    if (old_count) memcpy(arr, old_arr, old_count * sizeof(MmdAttribute));
                    arr[old_count].key = kc;
                    arr[old_count].value = vc;
                    arr[old_count].kind = classify_attr_value(p->s, value_begin, value_end, quoted);
                    arr[old_count].quoted = quoted;
                    arr[old_count].span.begin = attr_span_begin;
                    arr[old_count].span.end = attr_span_end;
                    if (old_arr) free(old_arr);
                    p->pending_edge_attributes = arr;
                    p->pending_edge_attribute_count = old_count + 1;
                    skip_spaces(p);
                    if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; continue; }
                    if (p->pos < p->len && p->s[p->pos] != '}') return fail(p, MMD_INVALID_NAMED_SHAPE, p->pos, p->pos, "missing comma in edge attribute block");
                }
            }
        }
    }
    skip_spaces(p);
    if (p->pos < p->len && (starts_with(p, "--") || starts_with(p, "~~~") || starts_with(p, "o--o") || starts_with(p, "o--x") || starts_with(p, "x--o") || starts_with(p, "x--x") || p->s[p->pos] == '=' || p->s[p->pos] == '<' || (p->s[p->pos] == '-' && !starts_with(p, "--")))) {
        st = parse_edge(p, sources, source_count);
        if (st != MMD_OK) return st;
        skip_spaces(p);
        if (p->pos < p->len && (p->s[p->pos] == '&' || p->s[p->pos] == '@' || p->s[p->pos] == '<')) return fail(p, MMD_UNSUPPORTED, p->pos, line_end_at(p, p->pos), "unsupported syntax");
        if (p->pos < p->len && !is_separator_at(p, p->pos)) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected separator");
        return MMD_OK;
    }
    return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected edge or separator");
}

static int c4_kanban_header_boundary_at(const P *p, size_t after) {
    if (after >= p->len) return 1;
    unsigned char c = (unsigned char)p->s[after];
    if (c == 10 || c == 13 || c == 32 || c == 9) return 1;
    if (c == 37 && after + 1 < p->len && p->s[after + 1] == 37) return 1;
    return 0;
}
static int known_diagram_header_at(const P *p, size_t at, const char *lit) {
    size_t n = strlen(lit);
    if (!starts_with_at(p, at, lit)) return 0;
    size_t after = at + n; if (n >= 4 && memcmp(lit, "venn", 4) == 0) { size_t q = after; while (q < p->len && (p->s[q] == 32 || p->s[q] == 9)) q++; if (q < p->len && p->s[q] == ':') return 0; if (n == 4 && after + 5 < p->len && memcmp(p->s + after, "-beta", 5) == 0) { q = after + 5; while (q < p->len && (p->s[q] == 32 || p->s[q] == 9)) q++; if (q < p->len && p->s[q] == ':') return 0; } }
    if (n == 9 && memcmp(lit, "C4Context", 9) == 0) return c4_kanban_header_boundary_at(p, after);
    if (n == 11 && memcmp(lit, "C4Container", 11) == 0) return c4_kanban_header_boundary_at(p, after);
    if (n == 11 && memcmp(lit, "C4Component", 11) == 0) return c4_kanban_header_boundary_at(p, after);
    if (n == 9 && memcmp(lit, "C4Dynamic", 9) == 0) return c4_kanban_header_boundary_at(p, after);
    if (n == 12 && memcmp(lit, "C4Deployment", 12) == 0) return c4_kanban_header_boundary_at(p, after);
    if (n == 6 && memcmp(lit, "kanban", 6) == 0) return c4_kanban_header_boundary_at(p, after);
    if ((n >= 7 && memcmp(lit, "treemap", 7) == 0) || (n >= 8 && memcmp(lit, "treeView", 8) == 0)) {
        while (after < p->len && (p->s[after] == 32 || p->s[after] == 9)) after++;
        if (after >= p->len) return 1;
        if (after + 1 < p->len && p->s[after] == 37 && p->s[after + 1] == 37) return 1; /* part27a_header_comment */
        return p->s[after] == 10 || p->s[after] == 13;
    }
    if (after >= p->len) return 1;
    unsigned char c = (unsigned char)p->s[after];
    return !((c >= 65 && c <= 90) || (c >= 97 && c <= 122) || (c >= 48 && c <= 57) || c == 95);
}

static MmdStatus parse_frontmatter(P *p) {
    size_t save = p->pos;
    if (p->pos + 2 >= p->len) return MMD_OK;
    if (!(p->s[p->pos] == '-' && p->s[p->pos + 1] == '-' && p->s[p->pos + 2] == '-')) return MMD_OK;
    size_t line_end = line_end_at(p, p->pos);
    size_t q = p->pos + 3;
    while (q < line_end && (p->s[q] == ' ' || p->s[q] == '\t')) q++;
    if (q != line_end) return MMD_OK;
    p->pos = line_end;
    if (p->pos < p->len && p->s[p->pos] == '\r') p->pos++;
    if (p->pos < p->len && p->s[p->pos] == '\n') p->pos++;
    size_t content_begin = p->pos;
    while (p->pos < p->len) {
        size_t line_start = p->pos;
        size_t le = line_end_at(p, line_start);
        if (le - line_start >= 3 && p->s[line_start] == '-' && p->s[line_start + 1] == '-' && p->s[line_start + 2] == '-') {
            size_t q2 = line_start + 3;
            while (q2 < le && (p->s[q2] == ' ' || p->s[q2] == '\t')) q2++;
            if (q2 == le) {
                // Validate frontmatter body before the closing delimiter.
                // Bracket nesting is checked with a stack.
                char stack[64];
                int depth = 0;
                int in_single = 0;
                int in_double = 0;
                int after_colon = 0;
                for (size_t vi = content_begin; vi < line_start; vi++) {
                    char c = p->s[vi];
                    int prev = (vi > content_begin) ? p->s[vi - 1] : 0;
                    if (c == '\r') continue;
                    if (c == '\n') { after_colon = 0; continue; }
                    if (in_single) { if (c == '\'') in_single = 0; continue; }
                    if (in_double) { if (c == '"') in_double = 0; continue; }
                    if (c == '#' && (prev == ' ' || prev == '\t' || prev == '\n' || prev == '\r' || prev == ':' || vi == content_begin)) {
                        while (vi < line_start && p->s[vi] != '\n' && p->s[vi] != '\r') vi++;
                        continue;
                    }
                    if (c == ':') { after_colon = 1; continue; }
                    if (c == '"' || c == '\'') {
                        int scalar_start = after_colon || prev == ' ' || prev == '\t' || prev == '[' || prev == '{' || prev == ',';
                        if (scalar_start) { if (c == '\'') in_single = 1; else in_double = 1; after_colon = 0; }
                        continue;
                    }
                    if (c == '[' || c == '{') {
                        if (depth >= 64) return fail(p, MMD_SYNTAX, line_start, le, "invalid frontmatter");
                        stack[depth++] = c;
                        after_colon = 0;
                        continue;
                    }
                    if (c == ']' || c == '}') {
                        if (depth == 0) return fail(p, MMD_SYNTAX, line_start, le, "invalid frontmatter");
                        char open = stack[--depth];
                        if ((c == ']' && open != '[') || (c == '}' && open != '{')) return fail(p, MMD_SYNTAX, line_start, le, "invalid frontmatter");
                        after_colon = 0;
                        continue;
                    }
                    if (c != ' ' && c != '\t') after_colon = 0;
                }
                if (depth != 0 || in_single || in_double) return fail(p, MMD_SYNTAX, line_start, le, "invalid frontmatter");
                p->pos = le;
                if (p->pos < p->len && p->s[p->pos] == '\r') p->pos++;
                if (p->pos < p->len && p->s[p->pos] == '\n') p->pos++;
                char *fm = copy_span(p->s, save, p->pos);
                if (!fm) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
                p->frontmatter = fm;
                p->frontmatter_span.begin = save;
                p->frontmatter_span.end = p->pos;
                return MMD_OK;
            }
        }
        p->pos = le;
        if (p->pos < p->len && p->s[p->pos] == '\r') p->pos++;
        if (p->pos < p->len && p->s[p->pos] == '\n') p->pos++;
    }
    p->pos = save;
    return fail(p, MMD_SYNTAX, save, save, "unterminated frontmatter");
}

MmdStatus mmd_parse(const char *utf8, size_t length, MmdGraph **out, MmdDiagnostic *diagnostic) {
    if (out) *out = NULL;
    if (!utf8 || !out) {
        if (diagnostic) { diagnostic->span.begin = 0; diagnostic->span.end = 0; diagnostic->message = "invalid argument"; }
        return MMD_INVALID_ARGUMENT;
    }
    if (diagnostic) { diagnostic->span.begin = 0; diagnostic->span.end = 0; diagnostic->message = NULL; }
    if (length > MMD_MAX_INPUT_BYTES) {
        if (diagnostic) { diagnostic->span.begin = 0; diagnostic->span.end = 0; diagnostic->message = "input too long"; }
        return MMD_LIMIT;
    }
    P p;
    p.s = utf8; p.len = length; p.pos = 0; p.diag = diagnostic; p.graph = NULL; p.nodes = NULL; p.edges = NULL; p.node_count = 0; p.edge_count = 0; p.node_cap = 0; p.edge_cap = 0;
    p.subgraphs = NULL; p.subgraph_count = 0; p.subgraph_cap = 0; p.subgraph_depth = 0;
    memset(p.subgraph_members, 0, sizeof(p.subgraph_members));
    memset(p.subgraph_member_cap, 0, sizeof(p.subgraph_member_cap));
    p.pending_from_kind = MMD_ENDPOINT_NODE;
    p.pending_to_kind = MMD_ENDPOINT_NODE;
    p.pending_from_subgraph = 0;
    p.pending_to_subgraph = 0;
    p.pending_style = MMD_EDGE_SOLID; p.pending_arrow = MMD_ARROW_NONE; p.pending_length = 0; p.pending_edge_id = NULL;
    p.pending_start_marker = MMD_ARROW_NONE; p.pending_end_marker = MMD_ARROW_NONE; p.pending_invisible = 0; p.pending_edge_attributes = NULL; p.pending_edge_attribute_count = 0; p.pending_label_span.begin = 0; p.pending_label_span.end = 0;
    p.top_direction = MMD_TB;
    p.styles = NULL; p.style_count = 0; p.style_cap = 0;
    p.class_defs = NULL; p.class_def_count = 0; p.class_def_cap = 0;
    p.class_assignments = NULL; p.class_assignment_count = 0; p.class_assignment_cap = 0;
    p.link_styles = NULL; p.link_style_count = 0; p.link_style_cap = 0;
    p.clicks = NULL; p.click_count = 0; p.click_cap = 0;
    p.frontmatter = NULL; p.frontmatter_span.begin = 0; p.frontmatter_span.end = 0;
    if (length == 0) return fail(&p, MMD_SYNTAX, 0, 0, "empty input");
    MmdStatus st = validate_input(&p);
    if (st != MMD_OK) { free_parser(&p); return st; }
    if (length >= 3 && (unsigned char)utf8[0] == 0xEF && (unsigned char)utf8[1] == 0xBB && (unsigned char)utf8[2] == 0xBF) p.pos = 3;
    st = skip_blank_and_comments(&p);
    if (st != MMD_OK) { free_parser(&p); return st; }
    st = parse_frontmatter(&p);
    if (st != MMD_OK) { free_parser(&p); return st; }
    st = skip_blank_and_comments(&p);
    if (st != MMD_OK) { free_parser(&p); return st; }
    if (known_diagram_header_at(&p, p.pos, "classDiagram-v2") || known_diagram_header_at(&p, p.pos, "classDiagram") || known_diagram_header_at(&p, p.pos, "erDiagram")) {
        if (diagnostic) { diagnostic->span.begin = p.pos; diagnostic->span.end = line_end_at(&p, p.pos); diagnostic->message = "unsupported diagram type"; }
        free_parser(&p);
        return MMD_UNSUPPORTED;
    }
    if (known_diagram_header_at(&p, p.pos, "C4Context") || known_diagram_header_at(&p, p.pos, "C4Container") || known_diagram_header_at(&p, p.pos, "C4Component") || known_diagram_header_at(&p, p.pos, "C4Dynamic") || known_diagram_header_at(&p, p.pos, "C4Deployment") || known_diagram_header_at(&p, p.pos, "kanban")) {
        free_parser(&p);
        return fail(&p, MMD_UNSUPPORTED, p.pos, line_end_at(&p, p.pos), "unsupported diagram type");
    }
    if (known_diagram_header_at(&p, p.pos, "sequenceDiagram") || known_diagram_header_at(&p, p.pos, "stateDiagram") || known_diagram_header_at(&p, p.pos, "quadrantChart") || known_diagram_header_at(&p, p.pos, "xychart") || known_diagram_header_at(&p, p.pos, "gantt") || known_diagram_header_at(&p, p.pos, "pie") || known_diagram_header_at(&p, p.pos, "treemap-beta") || known_diagram_header_at(&p, p.pos, "treemap") || known_diagram_header_at(&p, p.pos, "treeView-beta") || known_diagram_header_at(&p, p.pos, "treeView") || known_diagram_header_at(&p, p.pos, "radar-beta") || known_diagram_header_at(&p, p.pos, "radar") || (p.pos + 5 < length && utf8[p.pos] == 'r' && utf8[p.pos + 1] == 'a' && utf8[p.pos + 2] == 'd' && utf8[p.pos + 3] == 'a' && utf8[p.pos + 4] == 'r' && utf8[p.pos + 5] == ':' && (p.pos + 6 >= length || utf8[p.pos + 6] == 10 || utf8[p.pos + 6] == 13 || utf8[p.pos + 6] == 32 || utf8[p.pos + 6] == 9 || (p.pos + 7 < length && utf8[p.pos + 6] == 37 && utf8[p.pos + 7] == 37))) || (p.pos + 10 < length && utf8[p.pos] == 'r' && utf8[p.pos + 1] == 'a' && utf8[p.pos + 2] == 'd' && utf8[p.pos + 3] == 'a' && utf8[p.pos + 4] == 'r' && utf8[p.pos + 5] == '-' && utf8[p.pos + 6] == 'b' && utf8[p.pos + 7] == 'e' && utf8[p.pos + 8] == 't' && utf8[p.pos + 9] == 'a' && utf8[p.pos + 10] == ':' && (p.pos + 11 >= length || utf8[p.pos + 11] == 10 || utf8[p.pos + 11] == 13 || utf8[p.pos + 11] == 32 || utf8[p.pos + 11] == 9 || (p.pos + 12 < length && utf8[p.pos + 11] == 37 && utf8[p.pos + 12] == 37))) || known_diagram_header_at(&p, p.pos, "venn-beta") || known_diagram_header_at(&p, p.pos, "venn")) {
        free_parser(&p);
        return fail(&p, MMD_UNSUPPORTED, p.pos, line_end_at(&p, p.pos), "unsupported diagram type");
    }
    MmdDirection dir = MMD_TB;
    st = parse_header(&p, &dir);
    if (st != MMD_OK) { free_parser(&p); return st; }
    p.top_direction = dir;
    size_t stmt_count = 0;
    while (p.pos < p.len) {
        st = parse_statement(&p, &stmt_count);
        if (st != MMD_OK) { free_parser(&p); return st; }
    }
    if (stmt_count == 0) { free_parser(&p); return fail(&p, MMD_SYNTAX, p.len, p.len, "missing statements"); }
    if (p.subgraph_depth != 0) { free_parser(&p); return fail(&p, MMD_UNCLOSED_SUBGRAPH, p.len, p.len, "unclosed subgraph"); }
    MmdGraph *g = (MmdGraph *)malloc(sizeof(MmdGraph));
    if (!g) { free_parser(&p); return fail(&p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    g->direction = p.top_direction;
    g->nodes = p.nodes;
    g->node_count = p.node_count;
    g->edges = p.edges;
    g->edge_count = p.edge_count;
    g->subgraphs = p.subgraphs;
    g->subgraph_count = p.subgraph_count;
    g->styles = p.styles;
    g->style_count = p.style_count;
    g->class_defs = p.class_defs;
    g->class_def_count = p.class_def_count;
    g->class_assignments = p.class_assignments;
    g->class_assignment_count = p.class_assignment_count;
    g->link_styles = p.link_styles;
    g->link_style_count = p.link_style_count;
    for (size_t i = 0; i < p.click_count; i++) {
        int found = 0;
        if (p.clicks[i].target) {
            size_t target_len = strlen(p.clicks[i].target);
            for (size_t j = 0; j < p.node_count; j++) {
                if (p.nodes[j].id && strlen(p.nodes[j].id) == target_len && memcmp(p.nodes[j].id, p.clicks[i].target, target_len) == 0) { found = 1; break; }
            }
            if (!found) {
                size_t sg_idx = 0;
                if (find_subgraph_by_id(&p, p.clicks[i].target, target_len, &sg_idx)) found = 1;
            }
        }
        if (!found) {
            if (diagnostic) { diagnostic->span.begin = p.clicks[i].span.begin; diagnostic->span.end = p.clicks[i].span.end; diagnostic->message = "unknown click target"; }
            free_parser(&p);
            if (g && p.graph != g) free(g);
            return MMD_SYNTAX;
        }
    }
    g->clicks = p.clicks;
    g->click_count = p.click_count;
    g->frontmatter = p.frontmatter;
    g->frontmatter_span = p.frontmatter_span;
    p.frontmatter = NULL;
    *out = g;
    if (diagnostic) { diagnostic->span.begin = 0; diagnostic->span.end = 0; diagnostic->message = NULL; }
    return MMD_OK;
}

void mmd_graph_free(MmdGraph *graph) {
    if (!graph) return;
    if (graph->frontmatter) free((void *)graph->frontmatter);
    graph->frontmatter = NULL;
    for (size_t i = 0; i < graph->node_count; i++) {
        if (graph->nodes[i].id) free((void *)graph->nodes[i].id);
        if (graph->nodes[i].label) free((void *)graph->nodes[i].label);
        if (graph->nodes[i].shape_name) free((void *)graph->nodes[i].shape_name);
        MmdAttribute *na = (MmdAttribute *)graph->nodes[i].attributes;
        if (na) {
            for (size_t j = 0; j < graph->nodes[i].attribute_count; j++) {
                if (na[j].key) free((void *)na[j].key);
                if (na[j].value) free((void *)na[j].value);
            }
            free(na);
        }
    }
    for (size_t i = 0; i < graph->edge_count; i++) {
        if (graph->edges[i].label) free((void *)graph->edges[i].label);
        if (graph->edges[i].edge_id) free((void *)graph->edges[i].edge_id);
        MmdAttribute *ea = (MmdAttribute *)graph->edges[i].attributes;
        if (ea) {
            for (size_t j = 0; j < graph->edges[i].attribute_count; j++) {
                if (ea[j].key) free((void *)ea[j].key);
                if (ea[j].value) free((void *)ea[j].value);
            }
            free(ea);
        }
    }
    for (size_t i = 0; i < graph->subgraph_count; i++) {
        if (graph->subgraphs[i].id) free((void *)graph->subgraphs[i].id);
        if (graph->subgraphs[i].label) free((void *)graph->subgraphs[i].label);
        if (graph->subgraphs[i].display_name) free((void *)graph->subgraphs[i].display_name);
        if (graph->subgraphs[i].members) free((void *)graph->subgraphs[i].members);
        MmdAttribute *sga = (MmdAttribute *)graph->subgraphs[i].attributes;
        if (sga) {
            for (size_t j = 0; j < graph->subgraphs[i].attribute_count; j++) {
                if (sga[j].key) free((void *)sga[j].key);
                if (sga[j].value) free((void *)sga[j].value);
            }
            free(sga);
        }
    }
    for (size_t i = 0; i < graph->style_count; i++) {
        if (graph->styles[i].target) free((void *)graph->styles[i].target);
        MmdAttribute *sa = (MmdAttribute *)graph->styles[i].attributes;
        if (sa) {
            for (size_t j = 0; j < graph->styles[i].attribute_count; j++) {
                if (sa[j].key) free((void *)sa[j].key);
                if (sa[j].value) free((void *)sa[j].value);
            }
            free(sa);
        }
    }
    free((void *)graph->styles);
    for (size_t i = 0; i < graph->class_def_count; i++) {
        if (graph->class_defs[i].name) free((void *)graph->class_defs[i].name);
        MmdAttribute *ca = (MmdAttribute *)graph->class_defs[i].attributes;
        if (ca) {
            for (size_t j = 0; j < graph->class_defs[i].attribute_count; j++) {
                if (ca[j].key) free((void *)ca[j].key);
                if (ca[j].value) free((void *)ca[j].value);
            }
            free(ca);
        }
    }
    free((void *)graph->class_defs);
    for (size_t i = 0; i < graph->class_assignment_count; i++) {
        if (graph->class_assignments[i].class_name) free((void *)graph->class_assignments[i].class_name);
        if (graph->class_assignments[i].target) free((void *)graph->class_assignments[i].target);
    }
    free((void *)graph->class_assignments);
    for (size_t i = 0; i < graph->link_style_count; i++) {
        if (graph->link_styles[i].selector) free((void *)graph->link_styles[i].selector);
        MmdAttribute *la = (MmdAttribute *)graph->link_styles[i].attributes;
        if (la) {
            for (size_t j = 0; j < graph->link_styles[i].attribute_count; j++) {
                if (la[j].key) free((void *)la[j].key);
                if (la[j].value) free((void *)la[j].value);
            }
            free(la);
        }
    }
    free((void *)graph->link_styles);
    for (size_t i = 0; i < graph->click_count; i++) {
        if (graph->clicks[i].target) free((void *)graph->clicks[i].target);
        if (graph->clicks[i].url) free((void *)graph->clicks[i].url);
        if (graph->clicks[i].callback) free((void *)graph->clicks[i].callback);
        if (graph->clicks[i].call) free((void *)graph->clicks[i].call);
        if (graph->clicks[i].tooltip) free((void *)graph->clicks[i].tooltip);
        if (graph->clicks[i].target_attr) free((void *)graph->clicks[i].target_attr);
    }
    free((void *)graph->clicks);
    free((void *)graph->subgraphs);
    free((void *)graph->nodes);
    free((void *)graph->edges);
    free(graph);
}

struct MmdDiagram {
    MmdDiagramKind kind;
    MmdGraph *graph;
    MmdSequence *sequence;
    MmdStateDiagram *state;
    MmdGantt *gantt;
    MmdPie *pie;
    MmdXYChart *xy;
    MmdClassDiagram *class_diagram;
    MmdErDiagram *er_diagram;
    MmdUsecaseDiagram *usecase;
    MmdTreemap *treemap;
    MmdTreeView *treeview;
    MmdBlockDiagram *block;
    MmdPacketDiagram *packet;
    MmdRadarDiagram *radar;
    MmdVennDiagram *venn;
    MmdC4Diagram *c4;
    MmdKanbanDiagram *kanban;
};

/* Internal helpers used by mmd_parse_diagram; not part of the public API. */
MmdStatus mmd_sequence_parse(const char *utf8, size_t length, size_t header_pos,
                             MmdSequence **out, MmdDiagnostic *diag);
void mmd_sequence_free(MmdSequence *seq);
MmdStatus mmd_state_parse(const char *utf8, size_t length, size_t header_pos,
                          MmdStateDiagram **out, MmdDiagnostic *diag);
void mmd_state_free(MmdStateDiagram *state);
MmdStatus mmd_class_parse(const char *utf8, size_t length, size_t header_pos,
                          MmdClassDiagram **out, MmdDiagnostic *diag);
void mmd_class_free(MmdClassDiagram *class_diagram);
MmdStatus mmd_er_parse(const char *utf8, size_t length, size_t header_pos,
                       MmdErDiagram **out, MmdDiagnostic *diag);
void mmd_er_free(MmdErDiagram *er_diagram);
MmdStatus mmd_usecase_parse(const char *utf8, size_t length, size_t header_pos,
                            MmdUsecaseDiagram **out, MmdDiagnostic *diag);
void mmd_usecase_free(MmdUsecaseDiagram *usecase);
MmdStatus mmd_treemap_parse(const char *utf8, size_t length, size_t header_pos, MmdTreemap **out, MmdDiagnostic *diag);
void mmd_treemap_free(MmdTreemap *treemap);
MmdStatus mmd_treeview_parse(const char *utf8, size_t length, size_t header_pos, MmdTreeView **out, MmdDiagnostic *diag);
void mmd_treeview_free(MmdTreeView *treeview);
MmdStatus mmd_block_parse(const char *utf8, size_t length, size_t header_pos, MmdBlockDiagram **out, MmdDiagnostic *diag);
void mmd_block_free(MmdBlockDiagram *block);
MmdStatus mmd_packet_parse(const char *utf8, size_t length, size_t header_pos, MmdPacketDiagram **out, MmdDiagnostic *diag);
void mmd_packet_free(MmdPacketDiagram *packet);
MmdStatus mmd_radar_parse(const char *utf8, size_t length, size_t header_pos, MmdRadarDiagram **out, MmdDiagnostic *diag);
void mmd_radar_free(MmdRadarDiagram *radar);
MmdStatus mmd_venn_parse(const char *utf8, size_t length, size_t header_pos, MmdVennDiagram **out, MmdDiagnostic *diag);
void mmd_venn_free(MmdVennDiagram *venn);
MmdStatus mmd_c4_parse(const char *utf8, size_t length, size_t header_pos, MmdC4Diagram **out, MmdDiagnostic *diag);
void mmd_c4_free(MmdC4Diagram *c4);
MmdStatus mmd_kanban_parse(const char *utf8, size_t length, size_t header_pos, MmdKanbanDiagram **out, MmdDiagnostic *diag);
void mmd_kanban_free(MmdKanbanDiagram *kanban);
MmdStatus mmd_parse_diagram(const char *utf8, size_t length, MmdDiagram **out, MmdDiagnostic *diag) {

    if (out) *out = NULL;
    if (!utf8 || !out) {
        if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "invalid argument"; }
        return MMD_INVALID_ARGUMENT;
    }
    if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = NULL; }
    if (length > MMD_MAX_INPUT_BYTES) {
        if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "input too long"; }
        return MMD_LIMIT;
    }
    P p;
    p.s = utf8; p.len = length; p.pos = 0; p.diag = diag; p.graph = NULL; p.nodes = NULL; p.edges = NULL; p.node_count = 0; p.edge_count = 0; p.node_cap = 0; p.edge_cap = 0;
    p.subgraphs = NULL; p.subgraph_count = 0; p.subgraph_cap = 0; p.subgraph_depth = 0;
    memset(p.subgraph_members, 0, sizeof(p.subgraph_members));
    memset(p.subgraph_member_cap, 0, sizeof(p.subgraph_member_cap));
    p.pending_from_kind = MMD_ENDPOINT_NODE;
    p.pending_to_kind = MMD_ENDPOINT_NODE;
    p.pending_from_subgraph = 0;
    p.pending_to_subgraph = 0;
    p.pending_style = MMD_EDGE_SOLID; p.pending_arrow = MMD_ARROW_NONE; p.pending_length = 0; p.pending_edge_id = NULL;
    p.pending_start_marker = MMD_ARROW_NONE; p.pending_end_marker = MMD_ARROW_NONE; p.pending_invisible = 0; p.pending_edge_attributes = NULL; p.pending_edge_attribute_count = 0; p.pending_label_span.begin = 0; p.pending_label_span.end = 0;
    p.top_direction = MMD_TB;
    p.styles = NULL; p.style_count = 0; p.style_cap = 0;
    p.class_defs = NULL; p.class_def_count = 0; p.class_def_cap = 0;
    p.class_assignments = NULL; p.class_assignment_count = 0; p.class_assignment_cap = 0;
    p.link_styles = NULL; p.link_style_count = 0; p.link_style_cap = 0;
    p.clicks = NULL; p.click_count = 0; p.click_cap = 0;
    p.frontmatter = NULL; p.frontmatter_span.begin = 0; p.frontmatter_span.end = 0;
    if (length == 0) {
        if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "empty input"; }
        return MMD_SYNTAX;
    }
    MmdStatus st = validate_input(&p);
    if (st != MMD_OK) return st;
    skip_bom(&p);
    st = skip_blank_and_comments(&p);
    if (st != MMD_OK) return st;
    st = parse_frontmatter(&p); if (st != MMD_OK) { free_parser(&p); return st; }
    st = skip_blank_and_comments(&p); if (st != MMD_OK) { free_parser(&p); return st; }
    if (known_diagram_header_at(&p, p.pos, "xychart-beta") || known_diagram_header_at(&p, p.pos, "xychart")) { MmdXYChart *xy = NULL; st = mmd_xy_parse(utf8, length, p.pos, &xy, diag); if (st != MMD_OK) { free_parser(&p); return st; } if (xy->meta.frontmatter) free((void *)xy->meta.frontmatter); xy->meta.frontmatter = p.frontmatter; xy->meta.frontmatter_span = p.frontmatter_span; p.frontmatter = NULL; free_parser(&p); MmdDiagram *d = (MmdDiagram *)malloc(sizeof(MmdDiagram)); if (!d) { mmd_xy_free(xy); if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; } memset(d, 0, sizeof(*d)); d->kind = MMD_DIAGRAM_XY; d->xy = xy; *out = d; return MMD_OK; }
    if (known_diagram_header_at(&p, p.pos, "gantt")) { MmdGantt *gantt = NULL; st = mmd_gantt_parse(utf8, length, p.pos, &gantt, diag); if (st != MMD_OK) { free_parser(&p); return st; } if (gantt->meta.frontmatter) free((void *)gantt->meta.frontmatter); gantt->meta.frontmatter = p.frontmatter; gantt->meta.frontmatter_span = p.frontmatter_span; p.frontmatter = NULL; free_parser(&p); MmdDiagram *d = (MmdDiagram *)malloc(sizeof(MmdDiagram)); if (!d) { mmd_gantt_free(gantt); if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; } memset(d, 0, sizeof(*d)); d->kind = MMD_DIAGRAM_GANTT; d->gantt = gantt; *out = d; return MMD_OK; }
    if (known_diagram_header_at(&p, p.pos, "pie")) { MmdPie *pie = NULL; st = mmd_pie_parse(utf8, length, p.pos, &pie, diag); if (st != MMD_OK) { free_parser(&p); return st; } if (pie->meta.frontmatter) free((void *)pie->meta.frontmatter); pie->meta.frontmatter = p.frontmatter; pie->meta.frontmatter_span = p.frontmatter_span; p.frontmatter = NULL; free_parser(&p); MmdDiagram *d = (MmdDiagram *)malloc(sizeof(MmdDiagram)); if (!d) { mmd_pie_free(pie); if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; } memset(d, 0, sizeof(*d)); d->kind = MMD_DIAGRAM_PIE; d->pie = pie; *out = d; return MMD_OK; }
    if (known_diagram_header_at(&p, p.pos, "classDiagram-v2")) { if (diag) { diag->span.begin = p.pos; diag->span.end = line_end_at(&p, p.pos); diag->message = "unsupported diagram type"; } free_parser(&p); return MMD_UNSUPPORTED; }
    if (known_diagram_header_at(&p, p.pos, "classDiagram")) { MmdClassDiagram *class_diagram = NULL; st = mmd_class_parse(utf8, length, p.pos, &class_diagram, diag); if (st != MMD_OK) { free_parser(&p); return st; } if (class_diagram->meta.frontmatter) free((void *)class_diagram->meta.frontmatter); class_diagram->meta.frontmatter = p.frontmatter; class_diagram->meta.frontmatter_span = p.frontmatter_span; p.frontmatter = NULL; free_parser(&p); MmdDiagram *d = (MmdDiagram *)malloc(sizeof(MmdDiagram)); if (!d) { mmd_class_free(class_diagram); if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; } memset(d, 0, sizeof(*d)); d->kind = MMD_DIAGRAM_CLASS; d->class_diagram = class_diagram; *out = d; return MMD_OK; }
    if (known_diagram_header_at(&p, p.pos, "erDiagram")) { MmdErDiagram *er_diagram = NULL; st = mmd_er_parse(utf8, length, p.pos, &er_diagram, diag); if (st != MMD_OK) { free_parser(&p); return st; } if (er_diagram->meta.frontmatter) free((void *)er_diagram->meta.frontmatter); er_diagram->meta.frontmatter = p.frontmatter; er_diagram->meta.frontmatter_span = p.frontmatter_span; p.frontmatter = NULL; free_parser(&p); MmdDiagram *d = (MmdDiagram *)malloc(sizeof(MmdDiagram)); if (!d) { mmd_er_free(er_diagram); if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; } memset(d, 0, sizeof(*d)); d->kind = MMD_DIAGRAM_ER; d->er_diagram = er_diagram; *out = d; return MMD_OK; }
    if (known_diagram_header_at(&p, p.pos, "usecase-beta") || known_diagram_header_at(&p, p.pos, "usecase")) { MmdUsecaseDiagram *usecase = NULL; st = mmd_usecase_parse(utf8, length, p.pos, &usecase, diag); if (st != MMD_OK) { free_parser(&p); return st; } if (usecase->meta.frontmatter) free((void *)usecase->meta.frontmatter); usecase->meta.frontmatter = p.frontmatter; usecase->meta.frontmatter_span = p.frontmatter_span; p.frontmatter = NULL; free_parser(&p); MmdDiagram *d = (MmdDiagram *)malloc(sizeof(MmdDiagram)); if (!d) { mmd_usecase_free(usecase); if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; } memset(d, 0, sizeof(*d)); d->kind = MMD_DIAGRAM_USECASE; d->usecase = usecase; *out = d; return MMD_OK; }
    if (known_diagram_header_at(&p, p.pos, "treemap-beta") || known_diagram_header_at(&p, p.pos, "treemap")) { MmdTreemap *treemap = NULL; st = mmd_treemap_parse(utf8, length, p.pos, &treemap, diag); if (st != MMD_OK) { free_parser(&p); return st; } if (treemap->meta.frontmatter) free((void *)treemap->meta.frontmatter); treemap->meta.frontmatter = p.frontmatter; treemap->meta.frontmatter_span = p.frontmatter_span; p.frontmatter = NULL; free_parser(&p); MmdDiagram *d = (MmdDiagram *)malloc(sizeof(MmdDiagram)); if (!d) { mmd_treemap_free(treemap); if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; } memset(d, 0, sizeof(*d)); d->kind = MMD_DIAGRAM_TREEMAP; d->treemap = treemap; *out = d; return MMD_OK; }
    if (known_diagram_header_at(&p, p.pos, "treeView-beta") || known_diagram_header_at(&p, p.pos, "treeView")) { MmdTreeView *treeview = NULL; st = mmd_treeview_parse(utf8, length, p.pos, &treeview, diag); if (st != MMD_OK) { free_parser(&p); return st; } if (treeview->meta.frontmatter) free((void *)treeview->meta.frontmatter); treeview->meta.frontmatter = p.frontmatter; treeview->meta.frontmatter_span = p.frontmatter_span; p.frontmatter = NULL; free_parser(&p); MmdDiagram *d = (MmdDiagram *)malloc(sizeof(MmdDiagram)); if (!d) { mmd_treeview_free(treeview); if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; } memset(d, 0, sizeof(*d)); d->kind = MMD_DIAGRAM_TREEVIEW; d->treeview = treeview; *out = d; return MMD_OK; }
    if (known_diagram_header_at(&p, p.pos, "block-beta") || known_diagram_header_at(&p, p.pos, "block")) { MmdBlockDiagram *block = NULL; st = mmd_block_parse(utf8, length, p.pos, &block, diag); if (st != MMD_OK) { free_parser(&p); return st; } block->meta.header_span.begin = p.pos; block->meta.header_span.end = p.pos + (known_diagram_header_at(&p, p.pos, "block-beta") ? 10u : 5u); if (block->meta.frontmatter) free((void *)block->meta.frontmatter); block->meta.frontmatter = p.frontmatter; block->meta.frontmatter_span = p.frontmatter_span; p.frontmatter = NULL; free_parser(&p); MmdDiagram *d = (MmdDiagram *)malloc(sizeof(MmdDiagram)); if (!d) { mmd_block_free(block); if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; } memset(d, 0, sizeof(*d)); d->kind = MMD_DIAGRAM_BLOCK; d->block = block; *out = d; return MMD_OK; }
    if (known_diagram_header_at(&p, p.pos, "packet-beta") || known_diagram_header_at(&p, p.pos, "packet")) { MmdPacketDiagram *packet = NULL; st = mmd_packet_parse(utf8, length, p.pos, &packet, diag); if (st != MMD_OK) { free_parser(&p); return st; } packet->meta.header_span.begin = p.pos; packet->meta.header_span.end = p.pos + (known_diagram_header_at(&p, p.pos, "packet-beta") ? 11u : 6u); if (packet->meta.frontmatter) free((void *)packet->meta.frontmatter); packet->meta.frontmatter = p.frontmatter; packet->meta.frontmatter_span = p.frontmatter_span; p.frontmatter = NULL; free_parser(&p); MmdDiagram *d = (MmdDiagram *)malloc(sizeof(MmdDiagram)); if (!d) { mmd_packet_free(packet); if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; } memset(d, 0, sizeof(*d)); d->kind = MMD_DIAGRAM_PACKET; d->packet = packet; *out = d; return MMD_OK; }
    if (known_diagram_header_at(&p, p.pos, "radar-beta") || known_diagram_header_at(&p, p.pos, "radar") || (p.pos + 5 < length && utf8[p.pos] == 'r' && utf8[p.pos + 1] == 'a' && utf8[p.pos + 2] == 'd' && utf8[p.pos + 3] == 'a' && utf8[p.pos + 4] == 'r' && utf8[p.pos + 5] == ':' && (p.pos + 6 >= length || utf8[p.pos + 6] == 10 || utf8[p.pos + 6] == 13 || utf8[p.pos + 6] == 32 || utf8[p.pos + 6] == 9 || (p.pos + 7 < length && utf8[p.pos + 6] == 37 && utf8[p.pos + 7] == 37)))) { MmdRadarDiagram *radar = NULL; st = mmd_radar_parse(utf8, length, p.pos, &radar, diag); if (st != MMD_OK) { free_parser(&p); return st; } radar->meta.header_span.begin = p.pos; radar->meta.header_span.end = p.pos + (known_diagram_header_at(&p, p.pos, "radar-beta") ? 10u : 5u); if (radar->meta.frontmatter) free((void *)radar->meta.frontmatter); radar->meta.frontmatter = p.frontmatter; radar->meta.frontmatter_span = p.frontmatter_span; p.frontmatter = NULL; free_parser(&p); MmdDiagram *d = (MmdDiagram *)malloc(sizeof(MmdDiagram)); if (!d) { mmd_radar_free(radar); if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; } memset(d, 0, sizeof(*d)); d->kind = MMD_DIAGRAM_RADAR; d->radar = radar; *out = d; return MMD_OK; }
    if (known_diagram_header_at(&p, p.pos, "venn-beta") || known_diagram_header_at(&p, p.pos, "venn")) { MmdVennDiagram *venn = NULL; st = mmd_venn_parse(utf8, length, p.pos, &venn, diag); if (st != MMD_OK) { free_parser(&p); return st; } venn->meta.header_span.begin = p.pos; venn->meta.header_span.end = p.pos + (known_diagram_header_at(&p, p.pos, "venn-beta") ? 9u : 4u); if (venn->meta.frontmatter) free((void *)venn->meta.frontmatter); venn->meta.frontmatter = p.frontmatter; venn->meta.frontmatter_span = p.frontmatter_span; p.frontmatter = NULL; free_parser(&p); MmdDiagram *d = (MmdDiagram *)malloc(sizeof(MmdDiagram)); if (!d) { mmd_venn_free(venn); if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; } memset(d, 0, sizeof(*d)); d->kind = MMD_DIAGRAM_VENN; d->venn = venn; *out = d; return MMD_OK; }
    if (known_diagram_header_at(&p, p.pos, "C4Context") || known_diagram_header_at(&p, p.pos, "C4Container") || known_diagram_header_at(&p, p.pos, "C4Component") || known_diagram_header_at(&p, p.pos, "C4Dynamic") || known_diagram_header_at(&p, p.pos, "C4Deployment")) { MmdC4Diagram *c4 = NULL; st = mmd_c4_parse(utf8, length, p.pos, &c4, diag); if (st != MMD_OK) { free_parser(&p); return st; } c4->meta.header_span.begin = p.pos; c4->meta.header_span.end = p.pos + (known_diagram_header_at(&p, p.pos, "C4Context") ? 9u : known_diagram_header_at(&p, p.pos, "C4Container") ? 11u : known_diagram_header_at(&p, p.pos, "C4Component") ? 11u : known_diagram_header_at(&p, p.pos, "C4Dynamic") ? 9u : 12u); if (c4->meta.frontmatter) free((void *)c4->meta.frontmatter); c4->meta.frontmatter = p.frontmatter; c4->meta.frontmatter_span = p.frontmatter_span; p.frontmatter = NULL; free_parser(&p); MmdDiagram *d = (MmdDiagram *)malloc(sizeof(MmdDiagram)); if (!d) { mmd_c4_free(c4); if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; } memset(d, 0, sizeof(*d)); d->kind = MMD_DIAGRAM_C4; d->c4 = c4; *out = d; return MMD_OK; }
    if (known_diagram_header_at(&p, p.pos, "kanban")) { MmdKanbanDiagram *kanban = NULL; st = mmd_kanban_parse(utf8, length, p.pos, &kanban, diag); if (st != MMD_OK) { free_parser(&p); return st; } kanban->meta.header_span.begin = p.pos; kanban->meta.header_span.end = p.pos + 6u; if (kanban->meta.frontmatter) free((void *)kanban->meta.frontmatter); kanban->meta.frontmatter = p.frontmatter; kanban->meta.frontmatter_span = p.frontmatter_span; p.frontmatter = NULL; free_parser(&p); MmdDiagram *d = (MmdDiagram *)malloc(sizeof(MmdDiagram)); if (!d) { mmd_kanban_free(kanban); if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; } memset(d, 0, sizeof(*d)); d->kind = MMD_DIAGRAM_KANBAN; d->kanban = kanban; *out = d; return MMD_OK; }
    free_parser(&p);
    if (known_diagram_header_at(&p, p.pos, "sequenceDiagram")) { MmdSequence *seq = NULL; st = mmd_sequence_parse(utf8, length, p.pos, &seq, diag); if (st != MMD_OK) return st; MmdDiagram *d = (MmdDiagram *)malloc(sizeof(MmdDiagram)); if (!d) { mmd_sequence_free(seq); if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; } memset(d, 0, sizeof(*d)); d->kind = MMD_DIAGRAM_SEQUENCE; d->sequence = seq; *out = d; return MMD_OK; }
    if (known_diagram_header_at(&p, p.pos, "stateDiagram")) { MmdStateDiagram *state = NULL; st = mmd_state_parse(utf8, length, p.pos, &state, diag); if (st != MMD_OK) return st; MmdDiagram *d = (MmdDiagram *)malloc(sizeof(MmdDiagram)); if (!d) { mmd_state_free(state); if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; } memset(d, 0, sizeof(*d)); d->kind = MMD_DIAGRAM_STATE; d->state = state; *out = d; return MMD_OK; }
    if (known_diagram_header_at(&p, p.pos, "quadrantChart")) { if (diag) { diag->span.begin = p.pos; diag->span.end = line_end_at(&p, p.pos); diag->message = "unsupported diagram type"; } return MMD_UNSUPPORTED; }
    MmdGraph *g = NULL; st = mmd_parse(utf8, length, &g, diag); if (st != MMD_OK) return st; MmdDiagram *d = (MmdDiagram *)malloc(sizeof(MmdDiagram)); if (!d) { mmd_graph_free(g); if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; } memset(d, 0, sizeof(*d)); d->kind = MMD_DIAGRAM_FLOWCHART; d->graph = g;
    *out = d;
    return MMD_OK;
}

MmdDiagramKind mmd_diagram_kind(const MmdDiagram *diagram) {
    if (!diagram) return MMD_DIAGRAM_NONE;
    return diagram->kind;
}

const MmdGraph *mmd_diagram_flowchart(const MmdDiagram *diagram) {
    if (!diagram || diagram->kind != MMD_DIAGRAM_FLOWCHART) return NULL;
    return diagram->graph;
}

const MmdSequence *mmd_diagram_sequence(const MmdDiagram *diagram) {
    if (!diagram || diagram->kind != MMD_DIAGRAM_SEQUENCE) return NULL;
    return diagram->sequence;
}

const MmdStateDiagram *mmd_diagram_state(const MmdDiagram *diagram) {
    if (!diagram || diagram->kind != MMD_DIAGRAM_STATE) return NULL;
    return diagram->state;
}

const MmdGantt *mmd_diagram_gantt(const MmdDiagram *diagram) {
    if (!diagram || diagram->kind != MMD_DIAGRAM_GANTT) return NULL;
    return diagram->gantt;
}

const MmdPie *mmd_diagram_pie(const MmdDiagram *diagram) {
    if (!diagram || diagram->kind != MMD_DIAGRAM_PIE) return NULL;
    return diagram->pie;
}

const MmdXYChart *mmd_diagram_xy(const MmdDiagram *diagram) {
    if (!diagram || diagram->kind != MMD_DIAGRAM_XY) return NULL;
    return diagram->xy;
}

const MmdClassDiagram *mmd_diagram_class(const MmdDiagram *diagram) {
    if (!diagram || diagram->kind != MMD_DIAGRAM_CLASS) return NULL;
    return diagram->class_diagram;
}

const MmdErDiagram *mmd_diagram_er(const MmdDiagram *diagram) {
    if (!diagram || diagram->kind != MMD_DIAGRAM_ER) return NULL;
    return diagram->er_diagram;
}

const MmdUsecaseDiagram *mmd_diagram_usecase(const MmdDiagram *diagram) {
    if (!diagram || diagram->kind != MMD_DIAGRAM_USECASE) return NULL;
    return diagram->usecase;
}

const MmdTreemap *mmd_diagram_treemap(const MmdDiagram *diagram) {
    if (!diagram || diagram->kind != MMD_DIAGRAM_TREEMAP) return NULL;
    return diagram->treemap;
}

const MmdTreeView *mmd_diagram_treeview(const MmdDiagram *diagram) {
    if (!diagram || diagram->kind != MMD_DIAGRAM_TREEVIEW) return NULL;
    return diagram->treeview;
}

const MmdBlockDiagram *mmd_diagram_block(const MmdDiagram *diagram) {
    if (!diagram || diagram->kind != MMD_DIAGRAM_BLOCK) return NULL;
    return diagram->block;
}

const MmdPacketDiagram *mmd_diagram_packet(const MmdDiagram *diagram) {
    if (!diagram || diagram->kind != MMD_DIAGRAM_PACKET) return NULL;
    return diagram->packet;
}

const MmdRadarDiagram *mmd_diagram_radar(const MmdDiagram *diagram) {
    if (!diagram || diagram->kind != MMD_DIAGRAM_RADAR) return NULL;
    return diagram->radar;
}

const MmdVennDiagram *mmd_diagram_venn(const MmdDiagram *diagram) {
    if (!diagram || diagram->kind != MMD_DIAGRAM_VENN) return NULL;
    return diagram->venn;
}

const MmdC4Diagram *mmd_diagram_c4(const MmdDiagram *diagram) {
    if (!diagram || diagram->kind != MMD_DIAGRAM_C4) return NULL;
    return diagram->c4;
}

const MmdKanbanDiagram *mmd_diagram_kanban(const MmdDiagram *diagram) {
    if (!diagram || diagram->kind != MMD_DIAGRAM_KANBAN) return NULL;
    return diagram->kanban;
}

void mmd_diagram_free(MmdDiagram *diagram) {
    if (!diagram) return;
    if (diagram->kind == MMD_DIAGRAM_FLOWCHART) mmd_graph_free(diagram->graph);
    else if (diagram->kind == MMD_DIAGRAM_SEQUENCE) mmd_sequence_free(diagram->sequence);
    else if (diagram->kind == MMD_DIAGRAM_STATE) mmd_state_free(diagram->state);
    else if (diagram->kind == MMD_DIAGRAM_GANTT) mmd_gantt_free(diagram->gantt);
    else if (diagram->kind == MMD_DIAGRAM_PIE) mmd_pie_free(diagram->pie);
    else if (diagram->kind == MMD_DIAGRAM_XY) mmd_xy_free(diagram->xy);
    else if (diagram->kind == MMD_DIAGRAM_CLASS) mmd_class_free(diagram->class_diagram);
    else if (diagram->kind == MMD_DIAGRAM_ER) mmd_er_free(diagram->er_diagram);
    else if (diagram->kind == MMD_DIAGRAM_USECASE) mmd_usecase_free(diagram->usecase);
    else if (diagram->kind == MMD_DIAGRAM_TREEMAP) mmd_treemap_free(diagram->treemap);
    else if (diagram->kind == MMD_DIAGRAM_TREEVIEW) mmd_treeview_free(diagram->treeview);
    else if (diagram->kind == MMD_DIAGRAM_BLOCK) mmd_block_free(diagram->block);
    else if (diagram->kind == MMD_DIAGRAM_PACKET) mmd_packet_free(diagram->packet);
    else if (diagram->kind == MMD_DIAGRAM_RADAR) mmd_radar_free(diagram->radar);
    else if (diagram->kind == MMD_DIAGRAM_VENN) mmd_venn_free(diagram->venn);
    else if (diagram->kind == MMD_DIAGRAM_C4) mmd_c4_free(diagram->c4);
    else if (diagram->kind == MMD_DIAGRAM_KANBAN) mmd_kanban_free(diagram->kanban);
    free(diagram);
}
