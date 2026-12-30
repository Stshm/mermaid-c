#include <mermaid_tree_common.h>
#include <stdlib.h>
#include <string.h>

static int treeview_byte_at_col(const MmdChartParser *p, size_t line_begin, size_t target_col, size_t *out) {
    size_t line_end = mmd_chart_line_end_at(p, line_begin);
    size_t c = 0;
    size_t i = line_begin;
    if (target_col == 0) { *out = line_begin; return 1; }
    while (i < line_end && (p->s[i] == ' ' || p->s[i] == '	')) {
        size_t next = (p->s[i] == ' ') ? c + 1u : (c / 4u + 1u) * 4u;
        if (next == target_col) { *out = i + 1u; return 1; }
        if (next > target_col) return 0;
        c = next;
        i++;
    }
    if (c == target_col) { *out = i; return 1; }
    return 0;
}

static MmdStatus treeview_fail(const MmdChartParser *p, MmdStatus status, size_t begin, size_t end, const char *message) {
    if (status == MMD_NO_MEMORY) { begin = 0; end = 0; }
    if (p && p->diag) { p->diag->span.begin = begin; p->diag->span.end = end; p->diag->message = message; }
    return status;
}

static void treeview_free_node_fields(MmdTreeViewNode *n) {
    if (!n) return;
    free((void *)n->label);
    free((void *)n->class_name);
    free((void *)n->icon_name);
    free((void *)n->description);
}

static void treeview_free_nodes(MmdTreeViewNode *nodes, size_t count) {
    if (!nodes) return;
    for (size_t i = 0; i < count; i++) treeview_free_node_fields(&nodes[i]);
    free(nodes);
}

static MmdStatus treeview_ensure_nodes(MmdTreeViewNode **nodes, size_t *cap, size_t count) {
    if (*cap >= count) return MMD_OK;
    size_t new_cap = *cap ? *cap * 2u : 16u;
    if (new_cap > MMD_MAX_TREE_NODES) new_cap = MMD_MAX_TREE_NODES;
    MmdTreeViewNode *tmp = (MmdTreeViewNode *)realloc(*nodes, new_cap * sizeof(MmdTreeViewNode));
    if (!tmp) return MMD_NO_MEMORY;
    *nodes = tmp;
    *cap = new_cap;
    return MMD_OK;
}

void mmd_treeview_free(MmdTreeView *treeview) {
    if (!treeview) return;
    treeview_free_nodes((MmdTreeViewNode *)treeview->nodes, treeview->node_count);
    mmd_chart_free_meta(&treeview->meta);
    free(treeview);
}

MmdStatus mmd_treeview_parse(const char *utf8, size_t length, size_t header_pos, MmdTreeView **out, MmdDiagnostic *diag) {
    if (!utf8 || !out) return MMD_INVALID_ARGUMENT;
    *out = NULL;
    MmdChartParser base;
    mmd_chart_parser_init(&base, utf8, length, diag);
    base.pos = header_pos; mmd_chart_skip_line(&base);
    MmdTreeView *tv = (MmdTreeView *)malloc(sizeof(*tv));
    if (!tv) return MMD_NO_MEMORY;
    memset(tv, 0, sizeof(*tv));
    MmdTreeParser tp;
    memset(&tp, 0, sizeof(tp));
    MmdStatus st = mmd_tree_parser_init(&tp, &base);
    if (st != MMD_OK) { free(tv); return st; }
    MmdTreeViewNode *nodes = NULL;
    size_t count = 0;
    size_t cap = 0;
    int border_mode = 0;
    int border_root_seen = 0;
    size_t border_depth_offset = 0;
    size_t border_ref_col = 0; /* part35_border_ref */
    st = mmd_tree_skip_blank_and_comments(&base);
    if (st != MMD_OK) goto fail;
    st = mmd_chart_parse_meta_lines(&base, &tv->meta);
    if (st != MMD_OK) goto fail;
    if (base.pos > 0 && base.pos < base.len && (base.s[base.pos - 1] == 32 || base.s[base.pos - 1] == 9)) {
        while (base.pos > 0 && base.s[base.pos - 1] != 10 && base.s[base.pos - 1] != 13) base.pos--;
    }
    st = mmd_tree_skip_blank_and_comments(&base);
    if (st != MMD_OK) goto fail;
    {
        MmdChartParser tmp = base;
        int ref_set = 0;
        while (tmp.pos < tmp.len) {
            size_t line_begin = tmp.pos;
            if (mmd_tree_line_has_border_field(&tmp, line_begin)) border_mode = 1;
            if (!ref_set) {
                size_t ref_col = 0, ref_byte = 0;
                if (mmd_tree_measure_indent(&tmp, line_begin, &ref_col, &ref_byte) == MMD_OK) {
                    border_ref_col = ref_col;
                    ref_set = 1;
                }
            } /* part42_border_detect */
            if (border_mode && ref_set) break;
            mmd_chart_skip_line(&tmp);
        }
    }
    {
        if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = NULL; }
        if (base.diag) { base.diag->span.begin = 0; base.diag->span.end = 0; base.diag->message = NULL; } tv->meta.header_span.begin = header_pos;
        tv->meta.header_span.end = header_pos + (mmd_chart_starts_with_at(&base, header_pos, "treeView-beta") ? 13u : 8u);
        while (base.pos < base.len) {
            st = mmd_tree_skip_blank_and_comments(&base); /* part31_loop_order */
            if (st != MMD_OK) goto fail;
            if (base.pos >= base.len) break;
            st = mmd_tree_parse_meta_line_if_present(&base, &tv->meta);
            if (st != MMD_OK) goto fail;
            st = mmd_tree_skip_blank_and_comments(&base);
            if (st != MMD_OK) goto fail;
            if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = NULL; }
            if (base.pos >= base.len) break;
            size_t line_begin = base.pos;
            size_t line_end = mmd_chart_line_end_at(&base, line_begin);
            size_t content_begin = 0, col = 0, parent = MMD_TREE_NO_PARENT, depth = 0;
            size_t indent_col = 0, first_non_space = 0, ref_byte = 0;
            if (border_mode) {
                if (mmd_tree_measure_indent(&base, line_begin, &indent_col, &first_non_space) != MMD_OK) { st = treeview_fail(&base, MMD_SYNTAX, line_begin, line_end, "missing label"); goto fail; } /* part41_border_loop */
                if (indent_col < border_ref_col) { st = treeview_fail(&base, MMD_SYNTAX, line_begin, line_end, "indent less than ref"); goto fail; }
                if (indent_col == border_ref_col) {
                    ref_byte = first_non_space;
                } else if (!treeview_byte_at_col(&base, line_begin, border_ref_col, &ref_byte)) {
                    st = treeview_fail(&base, MMD_SYNTAX, line_begin, line_end, "invalid border field"); goto fail;
                }
                if (mmd_tree_parse_treeview_border(&base, ref_byte, border_ref_col, &depth, &content_begin) == MMD_OK) { /* part54_border_start_col */ /* part41_border_loop2 */ /* part35_border_ref */
                    if (content_begin >= line_end) { st = treeview_fail(&base, MMD_SYNTAX, line_begin, line_end, "missing label"); goto fail; }
                    if (depth == 0) border_root_seen = 1;
                    if (!border_root_seen && depth != 0) { st = treeview_fail(&base, MMD_SYNTAX, line_begin, line_end, "missing root"); goto fail; }
                    depth += border_depth_offset;
                    if (depth >= MMD_MAX_NESTING_DEPTH) { st = MMD_LIMIT; goto fail; } col = depth;
                    st = mmd_tree_resolve_parent_by_depth(&tp, depth, &parent);
                      if (st != MMD_OK) { st = treeview_fail(&base, st, line_begin, line_end, st == MMD_LIMIT ? "too deep" : "invalid depth"); goto fail; }
                  } else {
                      if (border_root_seen) { st = treeview_fail(&base, MMD_SYNTAX, line_begin, line_end, "mixed border root"); goto fail; }
                      if (mmd_tree_line_has_border_field(&base, line_begin)) { st = treeview_fail(&base, MMD_SYNTAX, line_begin, line_end, "invalid border line"); goto fail; } /* part29_bare_root */
                      if (count != 0) { st = treeview_fail(&base, MMD_SYNTAX, line_begin, line_end, "invalid border line"); goto fail; }
                      if (indent_col < border_ref_col) { st = treeview_fail(&base, MMD_SYNTAX, line_begin, line_end, "indent less than ref"); goto fail; } /* part41_border_else */
                      if (indent_col != border_ref_col) { st = treeview_fail(&base, MMD_SYNTAX, line_begin, line_end, "invalid border line"); goto fail; }
                      if (mmd_tree_measure_indent(&base, line_begin, &col, &content_begin) != MMD_OK || content_begin >= line_end) { st = treeview_fail(&base, MMD_SYNTAX, line_begin, line_end, "missing label"); goto fail; }
                      if (mmd_chart_starts_with_at(&base, content_begin, "%%{")) { st = treeview_fail(&base, MMD_UNSUPPORTED, content_begin, line_end, "unsupported directive"); goto fail; }
                      size_t ce = 0;
                      if (mmd_tree_skip_line_comment(&base, content_begin, &ce) == MMD_OK && ce > content_begin) { mmd_chart_skip_line(&base); continue; }
                      depth = 0; parent = MMD_TREE_NO_PARENT; border_root_seen = 1; border_depth_offset = 1;                  }
            } else {
                if (mmd_tree_measure_indent(&base, line_begin, &col, &content_begin) != MMD_OK || content_begin >= line_end) { mmd_chart_skip_line(&base); continue; }
                if (mmd_chart_starts_with_at(&base, content_begin, "%%{")) { st = treeview_fail(&base, MMD_UNSUPPORTED, content_begin, line_end, "unsupported directive"); goto fail; }
                size_t ce = 0;
                if (mmd_tree_skip_line_comment(&base, content_begin, &ce) == MMD_OK && ce > content_begin) { mmd_chart_skip_line(&base); continue; }
                st = mmd_tree_resolve_parent_by_col(&tp, col, &parent, &depth);
                if (st != MMD_OK) goto fail;
                if (depth >= MMD_MAX_NESTING_DEPTH) { st = MMD_LIMIT; goto fail; }
            }
            if (count >= MMD_MAX_TREE_NODES) { st = MMD_LIMIT; goto fail; }
            if (count >= cap) { st = treeview_ensure_nodes(&nodes, &cap, count + 1); if (st != MMD_OK) goto fail; }
            char *label = NULL; MmdSpan label_span = {0,0}; size_t label_end = 0; int is_directory = 0;
            st = mmd_tree_parse_treeview_label(&base, content_begin, &label, &label_span, &label_end, &is_directory);
            if (st != MMD_OK) goto fail;
            MmdTreeViewNode *node = &nodes[count];
            memset(node, 0, sizeof(*node));
            node->label = label; node->parent = parent; node->depth = depth;
            node->span.begin = label_span.begin; node->span.end = label_span.end;
            node->label_span = label_span; node->is_directory = is_directory;
            node->icon_kind = MMD_TREE_ICON_OMITTED;
            count++;
            size_t content_end = label_end;
            while (content_end < line_end) {
                if (base.s[content_end] == ' ' || base.s[content_end] == '\t') { content_end++; continue; }
                if (mmd_chart_starts_with_at(&base, content_end, "%%{")) { st = treeview_fail(&base, MMD_UNSUPPORTED, content_end, line_end, "unsupported directive"); goto fail; }
                size_t ce = 0;
                if (mmd_tree_skip_line_comment(&base, content_end, &ce) == MMD_OK && ce > content_end) break;
                if (mmd_chart_starts_with_at(&base, content_end, MMD_TREE_CLASS_PREFIX)) {
                    if (node->class_name) { st = treeview_fail(&base, MMD_SYNTAX, content_end, line_end, "duplicate class"); goto fail; }
                    char *tmp = NULL;
                    st = mmd_tree_parse_class_annotation(&base, content_end, &tmp, &node->class_span, &content_end);
                    if (st != MMD_OK) goto fail;
                    node->class_name = tmp;
                } else if (mmd_chart_starts_with_at(&base, content_end, MMD_TREE_ICON_PREFIX)) {
                    if (node->icon_kind != MMD_TREE_ICON_OMITTED) { st = treeview_fail(&base, MMD_SYNTAX, content_end, line_end, "duplicate icon"); goto fail; }
                    char *tmp = NULL; MmdTreeIconKind kind = MMD_TREE_ICON_OMITTED;
                    st = mmd_tree_parse_icon_annotation(&base, content_end, &tmp, &node->icon_span, &kind, &content_end);
                    if (st != MMD_OK) goto fail;
                    node->icon_name = tmp; node->icon_kind = kind;
                } else if (mmd_chart_starts_with_at(&base, content_end, MMD_TREE_DESC_PREFIX)) {
                    if (node->description) { st = treeview_fail(&base, MMD_SYNTAX, content_end, line_end, "duplicate description"); goto fail; }
                    char *tmp = NULL;
                    st = mmd_tree_parse_description_annotation(&base, content_end, &tmp, &node->description_span, &content_end);
                    if (st != MMD_OK) goto fail;
                    node->description = tmp;
                } else {
                    st = treeview_fail(&base, MMD_SYNTAX, content_end, line_end, "unexpected token"); goto fail;
                }
            }
            while (content_end > node->span.begin && (base.s[content_end - 1] == ' ' || base.s[content_end - 1] == '\t')) content_end--;
            node->span.end = content_end;
            if (node->span.end <= node->span.begin) { st = treeview_fail(&base, MMD_SYNTAX, line_begin, line_end, "empty label"); goto fail; }
            st = mmd_tree_stack_push(&tp, border_mode ? depth : col, count - 1);
            if (st != MMD_OK) goto fail;
            mmd_chart_skip_line(&base);
        }
        if (count == 0) { st = treeview_fail(&base, MMD_SYNTAX, base.pos, base.pos, "empty body"); goto fail; }
        tv->nodes = nodes; tv->node_count = count; mmd_tree_parser_free(&tp);
        *out = tv;
    }    return MMD_OK;
fail:
    if (st == MMD_NO_MEMORY) {
        if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; }
        if (base.diag) { base.diag->span.begin = 0; base.diag->span.end = 0; base.diag->message = "out of memory"; }
    } /* part46_diag_oom */
    treeview_free_nodes(nodes, count);
    mmd_tree_parser_free(&tp);
    mmd_chart_free_meta(&tv->meta);
    free(tv);
    return st;
}
