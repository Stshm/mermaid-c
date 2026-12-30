#include "mermaid_tree_common.h"
#include <stdlib.h>
#include <string.h>

static MmdStatus treemap_fail(const MmdChartParser *p, MmdStatus status, size_t begin, size_t end, const char *message) {
    if (status == MMD_NO_MEMORY) { begin = 0; end = 0; }
    if (p && p->diag) { p->diag->span.begin = begin; p->diag->span.end = end; p->diag->message = message; }
    return status;
}

static void treemap_free_nodes(MmdTreemapNode *nodes, size_t count) {
    if (!nodes) return;
    for (size_t i = 0; i < count; i++) {
        free((void *)nodes[i].label);
        free((void *)nodes[i].class_name);
    }
    free(nodes);
}

static void treemap_free_defs(MmdTreemapClassDef *defs, size_t count) {
    if (!defs) return;
    for (size_t i = 0; i < count; i++) {
        free((void *)defs[i].name);
        free((void *)defs[i].style_text);
    }
    free(defs);
}

static MmdStatus treemap_ensure_nodes(MmdTreemapNode **nodes, size_t *cap, size_t count) {
    if (*cap >= count) return MMD_OK;
    size_t new_cap = *cap ? *cap * 2u : 16u;
    if (new_cap > MMD_MAX_TREE_NODES) new_cap = MMD_MAX_TREE_NODES;
    MmdTreemapNode *tmp = (MmdTreemapNode *)realloc(*nodes, new_cap * sizeof(MmdTreemapNode));
    if (!tmp) return MMD_NO_MEMORY;
    *nodes = tmp;
    *cap = new_cap;
    return MMD_OK;
}

static MmdStatus treemap_ensure_defs(MmdTreemapClassDef **defs, size_t *cap, size_t count) {
    if (*cap >= count) return MMD_OK;
    size_t new_cap = *cap ? *cap * 2u : 16u;
    if (new_cap > MMD_MAX_TREEMAP_CLASS_DEFS) new_cap = MMD_MAX_TREEMAP_CLASS_DEFS;
    MmdTreemapClassDef *tmp = (MmdTreemapClassDef *)realloc(*defs, new_cap * sizeof(MmdTreemapClassDef));
    if (!tmp) return MMD_NO_MEMORY;
    *defs = tmp;
    *cap = new_cap;
    return MMD_OK;
}

void mmd_treemap_free(MmdTreemap *treemap) {
    if (!treemap) return;
    treemap_free_nodes((MmdTreemapNode *)treemap->nodes, treemap->node_count);
    treemap_free_defs((MmdTreemapClassDef *)treemap->class_defs, treemap->class_def_count);
    mmd_chart_free_meta(&treemap->meta);
    free(treemap);
}

static MmdStatus parse_treemap_line(MmdChartParser *base, MmdTreeParser *tp, MmdTreemapNode **nodes, size_t *node_count, size_t *node_cap, MmdTreemapClassDef **defs, size_t *def_count, size_t *def_cap) {
    size_t line_begin = base->pos;
    size_t line_end = mmd_chart_line_end_at(base, line_begin);
    if (line_end == line_begin) { base->pos = line_end; return MMD_OK; }
    size_t col = 0, content = 0;
    MmdStatus st = mmd_tree_measure_indent(base, line_begin, &col, &content);
    if (st != MMD_OK) return treemap_fail(base, st, line_begin, line_end, "invalid indent");
    if (content >= line_end) { base->pos = line_end; return MMD_OK; }
    if (mmd_chart_starts_with_at(base, content, "%%{")) return treemap_fail(base, MMD_UNSUPPORTED, content, line_end, "unsupported directive");
    if (mmd_chart_starts_with_at(base, content, "%%")) { base->pos = line_end; return MMD_OK; }
    if (mmd_chart_starts_with_at(base, content, MMD_TREE_CLASSDEF_PREFIX)) {
        MmdTreemapClassDef def;
        memset(&def, 0, sizeof(def));
        st = mmd_tree_parse_class_def(base, content, &def);
        if (st != MMD_OK) return treemap_fail(base, st, content, line_end, "invalid classDef");
        if (*def_count >= MMD_MAX_TREEMAP_CLASS_DEFS) { free((void *)def.name); free((void *)def.style_text); return treemap_fail(base, MMD_LIMIT, content, line_end, "too many classDefs"); }
        st = treemap_ensure_defs(defs, def_cap, *def_count + 1);
        if (st != MMD_OK) { free((void *)def.name); free((void *)def.style_text); return treemap_fail(base, MMD_NO_MEMORY, content, line_end, "out of memory"); }
        (*defs)[(*def_count)++] = def;
        base->pos = line_end;
        return MMD_OK;
    }
    char *label = NULL; MmdSpan label_span = {0,0}; size_t at = 0;
    st = mmd_tree_parse_treemap_label(base, content, &label, &label_span, &at);
    if (st != MMD_OK) return treemap_fail(base, st, content, line_end, "invalid label");
    int is_leaf = 0; double value = 0.0; MmdSpan value_span = {0,0};
    size_t sep = at;
    while (sep < line_end && mmd_chart_is_space(base->s[sep])) sep++;
    if (sep < line_end && (base->s[sep] == ',' || (base->s[sep] == ':' && !mmd_chart_starts_with_at(base, sep, MMD_TREE_CLASS_PREFIX)))) {
        is_leaf = 1;
        st = mmd_tree_parse_treemap_value(base, sep, &value, &value_span, &at);
        if (st != MMD_OK) { free(label); return treemap_fail(base, st, content, line_end, "invalid value"); }
    } else {
        at = sep;
    }
    char *cls = NULL; MmdSpan cls_span = {0,0};
    while (at < line_end && mmd_chart_is_space(base->s[at])) at++;
    if (at < line_end && mmd_chart_starts_with_at(base, at, MMD_TREE_CLASS_PREFIX)) {
        st = mmd_tree_parse_class_annotation(base, at, &cls, &cls_span, &at);
        if (st != MMD_OK) { free(label); return treemap_fail(base, st, content, line_end, "invalid class"); }
    }
    while (at < line_end && mmd_chart_is_space(base->s[at])) at++;
    if (at < line_end && base->s[at] != '%') { free(label); free(cls); return treemap_fail(base, MMD_SYNTAX, content, line_end, "trailing tokens"); }
    size_t parent = MMD_TREE_NO_PARENT; size_t depth = 0;
    st = mmd_tree_resolve_parent_by_col(tp, col, &parent, &depth);
    if (st != MMD_OK) { free(label); free(cls); return treemap_fail(base, st, content, line_end, "invalid hierarchy"); }
    if (parent != MMD_TREE_NO_PARENT && (*nodes)[parent].kind == MMD_TREEMAP_LEAF) {
        size_t diag_begin = content;
        if (diag_begin < line_end && (base->s[diag_begin] == 34 || base->s[diag_begin] == 39)) diag_begin++;
        free(label); free(cls); return treemap_fail(base, MMD_SYNTAX, diag_begin, line_end, "leaf cannot have children");
    }
    if (*node_count >= MMD_MAX_TREE_NODES) { free(label); free(cls); return treemap_fail(base, MMD_LIMIT, content, line_end, "too many nodes"); }
    st = treemap_ensure_nodes(nodes, node_cap, *node_count + 1);
    if (st != MMD_OK) { free(label); free(cls); return treemap_fail(base, MMD_NO_MEMORY, content, line_end, "out of memory"); }
    MmdTreemapNode n;
    memset(&n, 0, sizeof(n));
    n.label = label; n.parent = parent; n.depth = depth; n.span.begin = label_span.begin; n.span.end = cls ? cls_span.end : (is_leaf ? value_span.end : label_span.end);
    n.label_span = label_span; n.class_name = cls; n.class_span = cls_span;
    n.kind = is_leaf ? MMD_TREEMAP_LEAF : MMD_TREEMAP_SECTION; n.value = value; n.value_span = value_span;
    (*nodes)[(*node_count)++] = n;
    st = mmd_tree_stack_push(tp, col, *node_count - 1);
    if (st != MMD_OK) return treemap_fail(base, st, content, line_end, "too deep");
    base->pos = line_end;
    return MMD_OK;
}

MmdStatus mmd_treemap_parse(const char *utf8, size_t length, size_t header_pos, MmdTreemap **out, MmdDiagnostic *diag) {
    if (!utf8 || !out) return MMD_INVALID_ARGUMENT;
    *out = NULL;
    MmdChartParser base; mmd_chart_parser_init(&base, utf8, length, diag);
    base.pos = header_pos; mmd_chart_skip_line(&base);
    MmdTreeParser tp; memset(&tp, 0, sizeof(tp));
    MmdStatus st = mmd_tree_parser_init(&tp, &base);
    if (st != MMD_OK) return treemap_fail(&base, MMD_NO_MEMORY, 0, 0, "out of memory");
    MmdTreemap *tm = (MmdTreemap *)malloc(sizeof(MmdTreemap));
    if (!tm) { mmd_tree_parser_free(&tp); return treemap_fail(&base, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    memset(tm, 0, sizeof(*tm));
    tm->meta.header_span.begin = header_pos;
    tm->meta.header_span.end = header_pos + (mmd_chart_starts_with_at(&base, header_pos, "treemap-beta") ? 12u : 7u);
    st = mmd_chart_parse_meta_lines(&base, &tm->meta);
    if (st != MMD_OK) { mmd_chart_free_meta(&tm->meta); free(tm); mmd_tree_parser_free(&tp); return st; }
    if (base.pos > 0 && base.pos < base.len && (base.s[base.pos - 1] == 32 || base.s[base.pos - 1] == 9)) {
        while (base.pos > 0 && base.s[base.pos - 1] != 10 && base.s[base.pos - 1] != 13) base.pos--;
    }
    MmdTreemapNode *nodes = NULL; size_t node_count = 0, node_cap = 0;
    MmdTreemapClassDef *defs = NULL; size_t def_count = 0, def_cap = 0;
    while (base.pos < length) {
        st = mmd_tree_skip_blank_and_comments(&base); /* part31_loop_order */
        if (st != MMD_OK) break;
        if (base.pos >= length) break;
        st = mmd_tree_parse_meta_line_if_present(&base, &tm->meta);
        if (st != MMD_OK) break;
        st = mmd_tree_skip_blank_and_comments(&base);
        if (st != MMD_OK) break;
        if (base.pos >= length) break;
        st = parse_treemap_line(&base, &tp, &nodes, &node_count, &node_cap, &defs, &def_count, &def_cap);
        if (st != MMD_OK) break;
    }
    mmd_tree_parser_free(&tp);
    if (st != MMD_OK) { treemap_free_nodes(nodes, node_count); treemap_free_defs(defs, def_count); mmd_chart_free_meta(&tm->meta); free(tm); return st; }
    if (node_count == 0) { treemap_free_nodes(nodes, node_count); treemap_free_defs(defs, def_count); mmd_chart_free_meta(&tm->meta); free(tm); return treemap_fail(&base, MMD_SYNTAX, base.pos, base.pos, "empty body"); }
    tm->nodes = nodes; tm->node_count = node_count;
    tm->class_defs = defs; tm->class_def_count = def_count;
    mmd_chart_take_frontmatter(&base, &tm->meta);
    *out = tm;
    return MMD_OK;
}
