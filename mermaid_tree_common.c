#include "mermaid_tree_common.h"
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <float.h>

static int tree_is_horizontal(char c) { return c == ' ' || c == '\t'; }
static int tree_is_digit(char c) { return c >= '0' && c <= '9'; }
static int tree_is_name_start(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_'; }
static int tree_is_name_char(char c) { return tree_is_name_start(c) || tree_is_digit(c) || c == '-' || c == '_'; }
static int tree_is_icon_name_char(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_'; }

MmdStatus mmd_tree_parser_init(MmdTreeParser *tp, MmdChartParser *base) {
    if (!tp || !base) return MMD_INVALID_ARGUMENT;
    memset(tp, 0, sizeof(*tp));
    tp->base = base;
    tp->stack_cap = MMD_TREE_STACK_INITIAL_CAP;
    tp->stack_col = (size_t *)malloc(tp->stack_cap * sizeof(size_t));
    tp->stack_node = (size_t *)malloc(tp->stack_cap * sizeof(size_t));
    if (!tp->stack_col || !tp->stack_node) {
        free(tp->stack_col);
        free(tp->stack_node);
        tp->stack_col = NULL;
        tp->stack_node = NULL;
        tp->stack_cap = 0;
        return MMD_NO_MEMORY;
    }
    return MMD_OK;
}

void mmd_tree_parser_free(MmdTreeParser *tp) {
    if (!tp) return;
    free(tp->stack_col);
    free(tp->stack_node);
    tp->stack_col = NULL;
    tp->stack_node = NULL;
    tp->stack_count = 0;
    tp->stack_cap = 0;
}

MmdStatus mmd_tree_stack_push(MmdTreeParser *tp, size_t col, size_t node) {
    if (!tp) return MMD_INVALID_ARGUMENT;
    if (tp->stack_count > 0 && tp->stack_col[tp->stack_count - 1] == col) {
        tp->stack_node[tp->stack_count - 1] = node;
        return MMD_OK;
    }
    if (tp->stack_count >= MMD_MAX_NESTING_DEPTH) return MMD_LIMIT;
    if (tp->stack_count == tp->stack_cap) {
        size_t new_cap = tp->stack_cap ? tp->stack_cap * 2u : MMD_TREE_STACK_INITIAL_CAP;
        if (new_cap > MMD_MAX_NESTING_DEPTH) new_cap = MMD_MAX_NESTING_DEPTH;
        size_t *nc = (size_t *)realloc(tp->stack_col, new_cap * sizeof(size_t));
        if (!nc) return MMD_NO_MEMORY;
        tp->stack_col = nc;
        size_t *nn = (size_t *)realloc(tp->stack_node, new_cap * sizeof(size_t));
        if (!nn) return MMD_NO_MEMORY;
        tp->stack_node = nn;
        tp->stack_cap = new_cap;
    }
    tp->stack_col[tp->stack_count] = col;
    tp->stack_node[tp->stack_count] = node;
    tp->stack_count++;
    return MMD_OK;
}

MmdStatus mmd_tree_resolve_parent_by_col(MmdTreeParser *tp, size_t col, size_t *parent, size_t *depth) {
    if (!tp || !parent || !depth) return MMD_INVALID_ARGUMENT;
    if (tp->stack_count == 0) {
        *parent = MMD_TREE_NO_PARENT;
        *depth = 0;
        return MMD_OK;
    }
    size_t top = tp->stack_count - 1;
    size_t top_col = tp->stack_col[top];
    if (col > top_col) {
        if (tp->stack_count >= MMD_MAX_NESTING_DEPTH) return MMD_LIMIT;
        *parent = tp->stack_node[top];
        *depth = tp->stack_count;
        return MMD_OK;
    }
    if (col == top_col) {
        *depth = top;
        *parent = (top == 0) ? MMD_TREE_NO_PARENT : tp->stack_node[top - 1];
        return MMD_OK;
    }
    for (size_t i = top; i > 0; --i) {
        if (tp->stack_col[i - 1] == col) {
            size_t idx = i - 1;
            tp->stack_count = idx + 1;
            *depth = idx;
            *parent = (idx == 0) ? MMD_TREE_NO_PARENT : tp->stack_node[idx - 1];
            return MMD_OK;
        }
    }
    return MMD_SYNTAX;
}

MmdStatus mmd_tree_resolve_parent_by_depth(MmdTreeParser *tp, size_t depth, size_t *parent) {
    if (!tp || !parent) return MMD_INVALID_ARGUMENT;
    if (depth >= MMD_MAX_NESTING_DEPTH) return MMD_LIMIT;
    if (tp->stack_count == 0) {
        if (depth != 0) return MMD_SYNTAX;
        *parent = MMD_TREE_NO_PARENT;
        return MMD_OK;
    }
    if (depth == 0) {
        tp->stack_count = 1;
        *parent = MMD_TREE_NO_PARENT;
        return MMD_OK;
    }
    if (depth < tp->stack_count) {
        tp->stack_count = depth + 1;
        *parent = tp->stack_node[depth - 1];
        return MMD_OK;
    }
    if (depth == tp->stack_count) {
        *parent = tp->stack_node[depth - 1];
        return MMD_OK;
    }
    return MMD_SYNTAX;
}

MmdStatus mmd_tree_measure_indent(const MmdChartParser *p, size_t line_begin, size_t *col, size_t *content_begin) {
    if (!p || !col || !content_begin) return MMD_INVALID_ARGUMENT;
    size_t line_end = mmd_chart_line_end_at(p, line_begin);
    if (line_begin >= line_end) return MMD_SYNTAX;
    size_t c = 0;
    size_t i = line_begin;
    while (i < line_end && tree_is_horizontal(p->s[i])) {
        if (p->s[i] == ' ') c++;
        else c = (c / 4u + 1u) * 4u;
        i++;
    }
    if (i >= line_end) return MMD_SYNTAX;
    *col = c;
    *content_begin = i;
    return MMD_OK;
}

MmdStatus mmd_tree_skip_line_comment(const MmdChartParser *p, size_t at, size_t *end) {
    if (!p || !end) return MMD_INVALID_ARGUMENT;
    size_t line_end = mmd_chart_line_end_at(p, at);
    if (at + 1u < p->len && p->s[at] == '%' && p->s[at + 1u] == '%') {
        *end = line_end;
        return MMD_OK;
    }
    *end = at;
    return MMD_OK;
}

MmdStatus mmd_tree_copy_quoted(const MmdChartParser *p, size_t begin, size_t end, char **out) {
    if (!p || !out) return MMD_INVALID_ARGUMENT;
    if (begin + 2u > end || end > p->len) return MMD_SYNTAX;
    char quote = p->s[begin];
    if (quote != '\'' && quote != '"') return MMD_SYNTAX;
    if (p->s[end - 1u] != quote) return MMD_SYNTAX;
    size_t max = end - begin - 2u;
    char *buf = (char *)malloc(max + 1u);
    if (!buf) return MMD_NO_MEMORY;
    size_t i = begin + 1u;
    size_t o = 0;
    while (i + 1u < end) {
        char c = p->s[i];
        if (c == '\r' || c == '\n') { free(buf); return MMD_SYNTAX; }
        if (c == '\\') {
            char n = p->s[i + 1u];
            if (n == quote || n == '\\') {
                buf[o++] = n;
                i += 2u;
            } else {
                buf[o++] = c;
                i++;
            }
        } else if (c == quote) {
            free(buf);
            return MMD_SYNTAX;
        } else {
            buf[o++] = c;
            i++;
        }
    }
    buf[o] = '\0';
    *out = buf;
    return MMD_OK;
}

MmdStatus mmd_tree_copy_bare(const MmdChartParser *p, size_t begin, size_t end, char **out) {
    if (!p || !out || begin > end || end > p->len) return MMD_INVALID_ARGUMENT;
    size_t len = end - begin;
    char *buf = (char *)malloc(len + 1u);
    if (!buf) return MMD_NO_MEMORY;
    if (len > 0) memcpy(buf, p->s + begin, len);
    buf[len] = '\0';
    *out = buf;
    return MMD_OK;
}

static MmdStatus tree_fail_status(const MmdChartParser *p, MmdStatus status, size_t begin, size_t end, const char *message) {
    if (status == MMD_NO_MEMORY) { begin = 0; end = 0; }
    if (p && p->diag) {
        p->diag->span.begin = begin;
        p->diag->span.end = end;
        p->diag->message = message;
    }
    return status;
}

static int tree_copy_checked(const MmdChartParser *p, size_t begin, size_t end, char **out) {
    if (!out) return 0;
    char *copy = mmd_chart_copy_range(p, begin, end);
    if (!copy) return 0;
    *out = copy;
    return 1;
}

MmdStatus mmd_tree_parse_class_name(const MmdChartParser *p, size_t at, size_t *end, char **out) {
    if (!p || !end || !out) return MMD_INVALID_ARGUMENT;
    if (at >= p->len || !tree_is_name_start(p->s[at])) return tree_fail_status(p, MMD_SYNTAX, at, at, "invalid class name");
    size_t start = at;
    while (at < p->len && tree_is_name_char(p->s[at])) at++;
    if (at == start) return tree_fail_status(p, MMD_SYNTAX, start, at, "invalid class name");
    if (!tree_copy_checked(p, start, at, out)) return MMD_NO_MEMORY;
    *end = at;
    return MMD_OK;
}

MmdStatus mmd_tree_parse_class_annotation(const MmdChartParser *p, size_t at, char **out, MmdSpan *span, size_t *end) {
    if (!p || !out || !span || !end) return MMD_INVALID_ARGUMENT;
    if (!mmd_chart_starts_with_at(p, at, MMD_TREE_CLASS_PREFIX)) return tree_fail_status(p, MMD_SYNTAX, at, at, "missing class annotation");
    size_t begin = at;
    at += 3;
    char *name = NULL;
    size_t name_end = 0;
    MmdStatus st = mmd_tree_parse_class_name(p, at, &name_end, &name);
    if (st != MMD_OK) return st;
    *out = name;
    span->begin = begin + 3u;
    span->end = name_end;
    *end = name_end;
    return MMD_OK;
}

static MmdStatus tree_validate_icon_arg(const MmdChartParser *p, size_t begin, size_t end) {
    if (begin >= end) return MMD_OK;
    int part = 0;
    int chars = 0;
    for (size_t i = begin; i < end; i++) {
        char c = p->s[i];
        if (c == ':') {
            if (chars == 0 || part == 1) return MMD_SYNTAX;
            part = 1;
            chars = 0;
            continue;
        }
        if (!tree_is_icon_name_char(c)) return MMD_SYNTAX;
        chars++;
    }
    if (chars == 0) return MMD_SYNTAX;
    return MMD_OK;
}

MmdStatus mmd_tree_parse_icon_annotation(const MmdChartParser *p, size_t at, char **out, MmdSpan *span, MmdTreeIconKind *kind, size_t *end) {
    if (!p || !out || !span || !kind || !end) return MMD_INVALID_ARGUMENT;
    if (!mmd_chart_starts_with_at(p, at, MMD_TREE_ICON_PREFIX)) return tree_fail_status(p, MMD_SYNTAX, at, at, "missing icon annotation");
    size_t begin = at;
    at += 5;
    size_t arg_start = at;
    while (at < p->len && p->s[at] != ')') at++;
    if (at >= p->len) return tree_fail_status(p, MMD_SYNTAX, begin, at, "unclosed icon annotation");
    size_t arg_end = at;
    at++;
    size_t a = arg_start;
    size_t b = arg_end;
    while (a < b && tree_is_horizontal(p->s[a])) a++;
    while (b > a && tree_is_horizontal(p->s[b - 1])) b--;
    span->begin = begin;
    span->end = at;
    *end = at;
    if (a == b) {
        *out = NULL;
        *kind = MMD_TREE_ICON_HIDDEN;
        return MMD_OK;
    }
    if (b - a == 4 && p->s[a] == 'n' && p->s[a + 1] == 'o' && p->s[a + 2] == 'n' && p->s[a + 3] == 'e') {
        *out = NULL;
        *kind = MMD_TREE_ICON_HIDDEN;
        return MMD_OK;
    }
    MmdStatus st = tree_validate_icon_arg(p, a, b);
    if (st != MMD_OK) return tree_fail_status(p, st, begin, at, "invalid icon name");
    if (!tree_copy_checked(p, a, b, out)) return MMD_NO_MEMORY;
    *kind = MMD_TREE_ICON_REFERENCE;
    return MMD_OK;
}

MmdStatus mmd_tree_parse_description_annotation(const MmdChartParser *p, size_t at, char **out, MmdSpan *span, size_t *end) {
    if (!p || !out || !span || !end) return MMD_INVALID_ARGUMENT;
    if (!mmd_chart_starts_with_at(p, at, MMD_TREE_DESC_PREFIX)) return tree_fail_status(p, MMD_SYNTAX, at, at, "missing description annotation");
    size_t begin = at;
    at += 2;
    while (at < p->len && tree_is_horizontal(p->s[at])) at++;
    size_t body_start = at;
    if (body_start >= p->len || p->s[body_start] == 10 || p->s[body_start] == 13 ||
        (p->s[body_start] == '%' && body_start + 1 < p->len && p->s[body_start + 1] == '%') ||
        mmd_chart_starts_with_at(p, body_start, MMD_TREE_CLASS_PREFIX) ||
        mmd_chart_starts_with_at(p, body_start, MMD_TREE_ICON_PREFIX) ||
        mmd_chart_starts_with_at(p, body_start, MMD_TREE_DESC_PREFIX)) {
        return tree_fail_status(p, MMD_SYNTAX, begin, body_start, "empty description");
    }
    size_t i = at;
    while (i < p->len) {
        char c = p->s[i];
        if (c == 10 || c == 13) break;
        if (c == '%' && i + 1 < p->len && p->s[i + 1] == '%') break;
        if (tree_is_horizontal(c) && i > body_start) {
            size_t j = i;
            while (j < p->len && tree_is_horizontal(p->s[j])) j++;
            if (mmd_chart_starts_with_at(p, j, MMD_TREE_CLASS_PREFIX) ||
                mmd_chart_starts_with_at(p, j, MMD_TREE_ICON_PREFIX) ||
                mmd_chart_starts_with_at(p, j, MMD_TREE_DESC_PREFIX)) break;
        }
        i++;
    }
    size_t body_end = i;
    while (body_end > body_start && tree_is_horizontal(p->s[body_end - 1])) body_end--;
    if (body_end == body_start) return tree_fail_status(p, MMD_SYNTAX, begin, body_end, "empty description");
    if (!tree_copy_checked(p, body_start, body_end, out)) return MMD_NO_MEMORY;
    span->begin = body_start;
    span->end = body_end;
    *end = body_end;
    return MMD_OK;
}

MmdStatus mmd_tree_parse_class_def(const MmdChartParser *p, size_t at, MmdTreemapClassDef *out) {
    if (!p || !out) return MMD_INVALID_ARGUMENT;
    if (!mmd_chart_starts_with_at(p, at, MMD_TREE_CLASSDEF_PREFIX)) return tree_fail_status(p, MMD_SYNTAX, at, at, "missing classDef");
    size_t begin = at;
    at += 8;
    if (at < p->len && !tree_is_horizontal(p->s[at])) return tree_fail_status(p, MMD_SYNTAX, begin, at, "missing space after classDef");
    while (at < p->len && tree_is_horizontal(p->s[at])) at++;
    size_t name_begin = at;
    char *name = NULL;
    size_t name_end = 0;
    MmdStatus st = mmd_tree_parse_class_name(p, at, &name_end, &name);
    if (st != MMD_OK) return st;
    at = name_end;
    while (at < p->len && tree_is_horizontal(p->s[at])) at++;
    size_t style_start = at;
    size_t line_end = mmd_chart_line_end_at(p, at);
    size_t comment = line_end;
    for (size_t i = style_start; i + 1 < line_end; i++) {
        if (p->s[i] == '%' && p->s[i + 1] == '%') {
            comment = i;
            break;
        }
    }
    size_t style_end = comment;
    while (style_end > style_start && tree_is_horizontal(p->s[style_end - 1])) style_end--;
    size_t semicolon_end = style_end;
    if (style_end > style_start && p->s[style_end - 1] == MMD_TREE_CLASSDEF_SEMICOLON) {
        semicolon_end = style_end;
        style_end--;
        while (style_end > style_start && tree_is_horizontal(p->s[style_end - 1])) style_end--;
    }
    if (style_start == style_end) {
        free(name);
        return tree_fail_status(p, MMD_SYNTAX, begin, style_end, "empty class style");
    }
    char *style = NULL;
    if (!tree_copy_checked(p, style_start, style_end, &style)) {
        free(name);
        return MMD_NO_MEMORY;
    }
    out->name = name;
    out->style_text = style;
    out->span.begin = begin;
    out->span.end = semicolon_end;
    out->name_span.begin = name_begin;
    out->name_span.end = name_end;
    out->style_span.begin = style_start;
    out->style_span.end = style_end;
    return MMD_OK;
}

/* part2b */
static size_t tree_find_quoted_end_b(const MmdChartParser *p, size_t begin) {
    char quote = p->s[begin];
    size_t i = begin + 1;
    while (i < p->len) {
        if (p->s[i] == 92) { i += 2; continue; }
        if (p->s[i] == quote) return i + 1;
        if (p->s[i] == 10) break;
        i++;
    }
    return 0;
}

MmdStatus mmd_tree_parse_number(const MmdChartParser *p, size_t begin, size_t end, double *out) {
    if (!p || !out) return MMD_INVALID_ARGUMENT;
    if (begin >= end) return tree_fail_status(p, MMD_SYNTAX, begin, end, "invalid number");
    size_t i = begin;
    size_t int_start = i;
    if (p->s[i] == 46) {
    } else if (tree_is_digit(p->s[i])) {
        while (i < end && tree_is_digit(p->s[i])) i++;
    } else {
        return tree_fail_status(p, MMD_SYNTAX, begin, end, "invalid number");
    }
    size_t int_end = i;
    char group = 0;
    if (i < end && (p->s[i] == 44 || p->s[i] == 95)) {
        group = p->s[i];
        i++;
        size_t gs = i;
        while (i < end && tree_is_digit(p->s[i])) i++;
        if (i - gs != 3) return tree_fail_status(p, MMD_SYNTAX, begin, end, "invalid number");
        while (i < end && p->s[i] == group) {
            i++;
            gs = i;
            while (i < end && tree_is_digit(p->s[i])) i++;
            if (i - gs != 3) return tree_fail_status(p, MMD_SYNTAX, begin, end, "invalid number");
        }
    }
    if (i < end && (p->s[i] == 44 || p->s[i] == 95)) return tree_fail_status(p, MMD_SYNTAX, begin, end, "invalid number");
    int_end = i; /* part29_number */
    size_t frac_start = 0;
    size_t frac_end = 0;
    if (i < end && p->s[i] == 46) {
        i++;
        frac_start = i;
        while (i < end && tree_is_digit(p->s[i])) i++;
        if (i == frac_start) return tree_fail_status(p, MMD_SYNTAX, begin, end, "invalid number");
        frac_end = i;
    }
    if (i != end) return tree_fail_status(p, MMD_SYNTAX, begin, end, "invalid number");
    long double v = 0.0L;
      int overflow = 0;
      int has_nonzero_digit = 0;
      for (size_t j = int_start; j < int_end; j++) {
          char c = p->s[j];
          if (c == 44 || c == 95) continue;
          int dig = c - '0';
          if (dig != 0) has_nonzero_digit = 1;
          if (v > ((long double)DBL_MAX - (long double)dig) / 10.0L) { overflow = 1; break; }
          v = v * 10.0L + (long double)dig;
      }
      if (!overflow && frac_end > frac_start) {
          long double factor = 0.1L;
          for (size_t j = frac_start; j < frac_end; j++) {
              int dig = p->s[j] - '0';
              if (dig != 0) has_nonzero_digit = 1;
              if (factor != 0.0L) {
                  v += (long double)dig * factor;
                  factor *= 0.1L;
              }
          }
      }
      if (overflow || v > (long double)DBL_MAX) { errno = ERANGE; return tree_fail_status(p, MMD_SYNTAX, begin, end, "invalid number"); }
      double dv = (double)v;
      if (dv == 0.0 && has_nonzero_digit) { errno = ERANGE; return tree_fail_status(p, MMD_SYNTAX, begin, end, "invalid number"); } /* part41_num_ld */
      *out = dv;
      return MMD_OK;
}
MmdStatus mmd_tree_parse_treemap_label(const MmdChartParser *p, size_t at, char **label, MmdSpan *label_span, size_t *end) {
    if (!p || !label || !label_span || !end) return MMD_INVALID_ARGUMENT;
    if (at >= p->len || (p->s[at] != 34 && p->s[at] != 39)) return tree_fail_status(p, MMD_SYNTAX, at, at, "missing quoted label");
    size_t close = tree_find_quoted_end_b(p, at);
    if (!close) return tree_fail_status(p, MMD_SYNTAX, at, at, "unclosed quoted label");
    char *copy = NULL;
    MmdStatus st = mmd_tree_copy_quoted(p, at, close, &copy);
    if (st != MMD_OK) return st;
    *label = copy;
    label_span->begin = at;
    label_span->end = close;
    *end = close;
    return MMD_OK;
}

MmdStatus mmd_tree_parse_treemap_value(const MmdChartParser *p, size_t at, double *value, MmdSpan *value_span, size_t *end) {
    if (!p || !value || !value_span || !end) return MMD_INVALID_ARGUMENT;
    size_t i = at;
    while (i < p->len && tree_is_horizontal(p->s[i])) i++;
    if (i >= p->len || (p->s[i] != ':' && p->s[i] != ',')) return tree_fail_status(p, MMD_SYNTAX, i, i, "missing value separator");
    i++;
    while (i < p->len && tree_is_horizontal(p->s[i])) i++;
    size_t nb = i;
    while (i < p->len && (tree_is_digit(p->s[i]) || p->s[i] == '.' || p->s[i] == ',' || p->s[i] == '_')) i++;
    if (nb == i) return tree_fail_status(p, MMD_SYNTAX, i, i, "missing value");
    MmdStatus st = mmd_tree_parse_number(p, nb, i, value);
    if (st != MMD_OK) return st;
    value_span->begin = nb;
    value_span->end = i;
    *end = i;
    return MMD_OK;
}

/* part2c */
static const unsigned char tree_branch_light[] = {0xE2,0x94,0x9C,0xE2,0x94,0x80,0xE2,0x94,0x80};
static const unsigned char tree_branch_light_end[] = {0xE2,0x94,0x94,0xE2,0x94,0x80,0xE2,0x94,0x80};
static const unsigned char tree_branch_heavy[] = {0xE2,0x94,0xA3,0xE2,0x94,0x81,0xE2,0x94,0x81};
static const unsigned char tree_branch_heavy_end[] = {0xE2,0x94,0x97,0xE2,0x94,0x81,0xE2,0x94,0x81};
static const unsigned char tree_ancestor_light[] = {0xE2,0x94,0x82,0x20,0x20,0x20};
static const unsigned char tree_ancestor_heavy[] = {0xE2,0x94,0x83,0x20,0x20,0x20};

static int tree_has_bytes(const MmdChartParser *p, size_t at, const unsigned char *bytes, size_t len) {
    if (!p || at + len > p->len) return 0;
    for (size_t k = 0; k < len; k++) {
        if ((unsigned char)p->s[at + k] != bytes[k]) return 0;
    }
    return 1;
}

static size_t tree_branch_len_at(const MmdChartParser *p, size_t at) {
    if (tree_has_bytes(p, at, tree_branch_light, sizeof(tree_branch_light)) ||
        tree_has_bytes(p, at, tree_branch_light_end, sizeof(tree_branch_light_end)) ||
        tree_has_bytes(p, at, tree_branch_heavy, sizeof(tree_branch_heavy)) ||
        tree_has_bytes(p, at, tree_branch_heavy_end, sizeof(tree_branch_heavy_end))) {
        return 9;
    }
    return 0;
}

static size_t tree_ancestor_len_at(const MmdChartParser *p, size_t at) {
    if (tree_has_bytes(p, at, tree_ancestor_light, sizeof(tree_ancestor_light)) ||
        tree_has_bytes(p, at, tree_ancestor_heavy, sizeof(tree_ancestor_heavy))) {
        return 6;
    }
    if (at + 4 <= p->len && p->s[at] == ' ' && p->s[at + 1] == ' ' && p->s[at + 2] == ' ' && p->s[at + 3] == ' ') {
        return 4;
    }
    return 0;
}

static int tree_is_annotation_start_at(const MmdChartParser *p, size_t at) {
    return mmd_chart_starts_with_at(p, at, ":::") ||
           mmd_chart_starts_with_at(p, at, "icon(") ||
           mmd_chart_starts_with_at(p, at, "##") ||
           mmd_chart_starts_with_at(p, at, "%%");
}

static size_t tree_find_quoted_end_c(const MmdChartParser *p, size_t begin) {
    if (!p || begin >= p->len) return 0;
    char quote = p->s[begin];
    size_t i = begin + 1;
    while (i < p->len) {
        if (p->s[i] == 10 || p->s[i] == 13) break;
        if (p->s[i] == 92) {
            if (i + 1 >= p->len || p->s[i + 1] == 10 || p->s[i + 1] == 13) break;
            i += 2;
            continue;
        }
        if (p->s[i] == quote) return i + 1;
        i++;
    }
    return 0;
}

static size_t tree_find_bare_label_end(const MmdChartParser *p, size_t at, size_t line_end) {
    size_t i = at;
    size_t last = at;
    while (i < line_end) {
        if (p->s[i] == '%' && i + 1 < line_end && p->s[i + 1] == '%') break;
        if (tree_is_horizontal(p->s[i])) {
            size_t j = i;
            while (j < line_end && tree_is_horizontal(p->s[j])) j++;
            if (j >= line_end) break;
            if (tree_is_annotation_start_at(p, j)) break;
        }
        if (!tree_is_horizontal(p->s[i])) last = i + 1;
        i++;
    }
    return last;
}

MmdStatus mmd_tree_parse_treeview_label(const MmdChartParser *p, size_t at, char **label, MmdSpan *label_span, size_t *end, int *is_directory) {
    if (!p || !label || !label_span || !end || !is_directory) return MMD_INVALID_ARGUMENT;
    size_t line_end = mmd_chart_line_end_at(p, at);
    while (at < line_end && tree_is_horizontal(p->s[at])) at++;
    if (at >= line_end) return tree_fail_status(p, MMD_SYNTAX, at, at, "empty label");

    if (p->s[at] == 34 || p->s[at] == 39) {
        size_t qend = tree_find_quoted_end_c(p, at);
        if (!qend) return tree_fail_status(p, MMD_SYNTAX, at, line_end, "unclosed quoted label");
        char *decoded = NULL;
        MmdStatus st = mmd_tree_copy_quoted(p, at, qend, &decoded);
        if (st != MMD_OK) return st;
        if (!decoded) return MMD_NO_MEMORY;
        int dir = 0;
        size_t token_end = qend;
        if (token_end < p->len && p->s[token_end] == '/') {
            dir = 1;
            token_end++;
        }
        size_t dlen = strlen(decoded);
        if (dlen > 0 && decoded[dlen - 1] == '/') {
            dir = 1;
            decoded[dlen - 1] = '\0';
        }
        if (decoded[0] == '\0') {
            free(decoded);
            return tree_fail_status(p, MMD_SYNTAX, at, token_end, "empty label");
        }
        *label = decoded;
        label_span->begin = at;
        label_span->end = token_end;
        *end = token_end;
        *is_directory = dir;
        return MMD_OK;
    }

    size_t token_end = tree_find_bare_label_end(p, at, line_end);
    if (token_end <= at) return tree_fail_status(p, MMD_SYNTAX, at, line_end, "empty label");
    int dir = 0;
    size_t copy_end = token_end;
    if (p->s[copy_end - 1] == '/') {
        dir = 1;
        copy_end--;
        if (copy_end <= at) return tree_fail_status(p, MMD_SYNTAX, at, token_end, "empty label");
    }
    char *out = NULL;
    MmdStatus st = mmd_tree_copy_bare(p, at, copy_end, &out);
    if (st != MMD_OK) return st;
    if (!out) return MMD_NO_MEMORY;
    if (out[0] == '\0') {
        free(out);
        return tree_fail_status(p, MMD_SYNTAX, at, token_end, "empty label");
    }
    *label = out;
    label_span->begin = at;
    label_span->end = token_end;
    *end = token_end;
    *is_directory = dir;
    return MMD_OK;
}

int mmd_tree_line_has_border_field(const MmdChartParser *p, size_t line_begin) {
    if (!p) return 0;
    size_t line_end = mmd_chart_line_end_at(p, line_begin);
    size_t i = line_begin;
    while (i < line_end && tree_is_horizontal(p->s[i])) i++;
    if (i >= line_end) return 0;
    if (tree_branch_len_at(p, i)) return 1;
    if (tree_has_bytes(p, i, tree_ancestor_light, sizeof(tree_ancestor_light))) return 1;
    if (tree_has_bytes(p, i, tree_ancestor_heavy, sizeof(tree_ancestor_heavy))) return 1;
    return 0;
}
MmdStatus mmd_tree_parse_treeview_border(const MmdChartParser *p, size_t line_begin, size_t start_col, size_t *depth, size_t *content_begin) {
    if (!p || !depth || !content_begin) return MMD_INVALID_ARGUMENT;
    size_t line_end = mmd_chart_line_end_at(p, line_begin);
    size_t i = line_begin;
    size_t d = 0;
    size_t col = start_col; /* part54_abs_col */
    while (i < line_end) {
        size_t blen = 0;
        if (i + 9 <= line_end) blen = tree_branch_len_at(p, i);
        if (blen) {
            size_t after = i + blen;
            if (after >= line_end || !tree_is_horizontal(p->s[after])) {
                return tree_fail_status(p, MMD_SYNTAX, i, after < line_end ? after : line_end, "missing space after branch");
            }
            while (after < line_end && tree_is_horizontal(p->s[after])) after++;
            *depth = d;
            *content_begin = after;
            return MMD_OK;
        }
        size_t alen = tree_ancestor_len_at(p, i);
        if (alen) {
            i += alen;
            col += 4;
            d++;
            continue;
        }
        if (tree_is_horizontal(p->s[i])) {
            size_t run_begin = i;
            size_t run_start_col = col;
            while (i < line_end && tree_is_horizontal(p->s[i])) {
                if (p->s[i] == ' ') {
                    col += 1;
                } else {
                    col = (col / 4u + 1u) * 4u;
                }
                i++;
            }
            size_t width = col - run_start_col;
            if (width == 0 || (width % 4) != 0) {
                return tree_fail_status(p, MMD_SYNTAX, run_begin, i, "invalid ancestor field");
            }
            d += width / 4;
            continue;
        }
        return tree_fail_status(p, MMD_SYNTAX, i, i + 1, "invalid border field");
    }
    return tree_fail_status(p, MMD_SYNTAX, line_begin, line_end, "missing branch");
}
static int tree_meta_keyword_at(const MmdChartParser *p, size_t at, const char *kw) {
    size_t n = strlen(kw);
    if (at + n > p->len) return 0;
    for (size_t i = 0; i < n; i++) {
        if (p->s[at + i] != kw[i]) return 0;
    }
    if (at + n < p->len) {
        unsigned char c = (unsigned char)p->s[at + n];
        /* part37_meta_kw: allow space, tab, EOL, or colon; reject dot etc. */
        if (c != ' ' && c != 9 && c != 13 && c != 10 && c != ':') return 0;
    }
    return 1;
}
MmdStatus mmd_tree_parse_meta_line_if_present(MmdChartParser *p, MmdChartMeta *meta) {
    if (!p || !meta) return MMD_INVALID_ARGUMENT;
    if (p->pos >= p->len) return MMD_OK;
    size_t line_begin = p->pos;
    size_t line_end = mmd_chart_line_end_at(p, line_begin);
    size_t content = line_begin;
    while (content < line_end && mmd_chart_is_space(p->s[content])) content++;
    if (content >= line_end) return MMD_OK;
    
    // Check if it looks like a metadata keyword
    int is_meta = tree_meta_keyword_at(p, content, "title") ||
                  tree_meta_keyword_at(p, content, "accTitle") ||
                  tree_meta_keyword_at(p, content, "accDescr");
    
    if (!is_meta) return MMD_OK;

    // Try to parse as metadata. If it fails or consumes nothing useful (e.g. filename), restore position.
    p->pos = line_begin; /* part41_meta_saved */
    MmdStatus st = mmd_chart_parse_meta_lines(p, meta);
    
    if (st != MMD_OK) { return st; /* part41_meta_st */ }
    
    // If parsing succeeded, ensure we don't overshoot if it was just a keyword match but not full metadata?
    // mmd_chart_parse_meta_lines should handle valid syntax. 
    // If p->pos moved past line_end, clamp back to line_end to avoid consuming next line incorrectly if partial.
    if (p->pos > line_end) {
        size_t ls = p->pos;
        while (ls > 0 && p->s[ls - 1] != 10 && p->s[ls - 1] != 13) ls--;
        p->pos = ls;
    }
    return MMD_OK;
}

MmdStatus mmd_tree_skip_blank_and_comments(MmdChartParser *p) {
    if (!p) return MMD_INVALID_ARGUMENT;
    while (p->pos < p->len) {
        if (p->s[p->pos] == 10 || p->s[p->pos] == 13) {
            mmd_chart_skip_line(p);
            continue;
        }
        size_t line_begin = p->pos;
        size_t line_end = mmd_chart_line_end_at(p, line_begin);
        size_t content = line_begin;
        while (content < line_end && mmd_chart_is_space(p->s[content])) content++;
        if (content >= line_end || p->s[content] == 10 || p->s[content] == 13) {
            mmd_chart_skip_line(p);
            continue;
        }
        if (mmd_chart_starts_with_at(p, content, "%%") && !mmd_chart_starts_with_at(p, content, "%%{")) {
            mmd_chart_skip_line(p);
            continue;
        }
        break;
    }
    return MMD_OK;
}
