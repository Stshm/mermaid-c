#ifndef MERMAID_TREE_COMMON_H
#define MERMAID_TREE_COMMON_H

#include "mermaid_parser.h"
#include "mermaid_chart_common.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MMD_TREE_STACK_INITIAL_CAP 16u
#define MMD_TREE_TAB_WIDTH 4u
#define MMD_TREE_ANCESTOR_WIDTH 4u
#define MMD_TREE_CLASS_PREFIX ":::"
#define MMD_TREE_ICON_PREFIX "icon("
#define MMD_TREE_DESC_PREFIX "##"
#define MMD_TREE_CLASSDEF_PREFIX "classDef"
#define MMD_TREE_COMMENT_PREFIX "%%"
#define MMD_TREE_DIR_MARKER '/'
#define MMD_TREE_ICON_NONE "none"
#define MMD_TREE_ICON_PACK_SEPARATOR ':'
#define MMD_TREE_ICON_ARG_OPEN '('
#define MMD_TREE_ICON_ARG_CLOSE ')'
#define MMD_TREE_CLASSDEF_SEMICOLON ';'
#define MMD_TREE_VALUE_SEPARATOR_COLON ':'
#define MMD_TREE_VALUE_SEPARATOR_COMMA ','
#define MMD_TREE_VALUE_GROUPING_UNDERSCORE '_'
#define MMD_TREE_VALUE_DECIMAL_POINT '.'
#define MMD_TREE_VALUE_DIGIT_MIN '0'
#define MMD_TREE_VALUE_DIGIT_MAX '9'
#define MMD_TREE_TREEMAP_HEADER "treemap"
#define MMD_TREE_TREEMAP_BETA "treemap-beta"
#define MMD_TREE_TREEVIEW_HEADER "treeView"
#define MMD_TREE_TREEVIEW_BETA "treeView-beta"

typedef struct {
    MmdChartParser *base;
    size_t *stack_col;
    size_t *stack_node;
    size_t stack_count;
    size_t stack_cap;
    size_t root_col;
    int has_root_col;
    int border_mode;
    int border_root_seen;
    size_t border_depth_offset;
} MmdTreeParser;

MmdStatus mmd_tree_parser_init(MmdTreeParser *tp, MmdChartParser *base);
void mmd_tree_parser_free(MmdTreeParser *tp);
MmdStatus mmd_tree_stack_push(MmdTreeParser *tp, size_t col, size_t node);
MmdStatus mmd_tree_resolve_parent_by_col(MmdTreeParser *tp, size_t col, size_t *parent, size_t *depth);
MmdStatus mmd_tree_resolve_parent_by_depth(MmdTreeParser *tp, size_t depth, size_t *parent);
MmdStatus mmd_tree_measure_indent(const MmdChartParser *p, size_t line_begin, size_t *col, size_t *content_begin);
MmdStatus mmd_tree_skip_line_comment(const MmdChartParser *p, size_t at, size_t *end);
MmdStatus mmd_tree_copy_quoted(const MmdChartParser *p, size_t begin, size_t end, char **out);
MmdStatus mmd_tree_copy_bare(const MmdChartParser *p, size_t begin, size_t end, char **out);
MmdStatus mmd_tree_parse_class_name(const MmdChartParser *p, size_t at, size_t *end, char **out);
MmdStatus mmd_tree_parse_class_annotation(const MmdChartParser *p, size_t at, char **out, MmdSpan *span, size_t *end);
MmdStatus mmd_tree_parse_icon_annotation(const MmdChartParser *p, size_t at, char **out, MmdSpan *span, MmdTreeIconKind *kind, size_t *end);
MmdStatus mmd_tree_parse_description_annotation(const MmdChartParser *p, size_t at, char **out, MmdSpan *span, size_t *end);
MmdStatus mmd_tree_parse_class_def(const MmdChartParser *p, size_t at, MmdTreemapClassDef *out);
MmdStatus mmd_tree_parse_number(const MmdChartParser *p, size_t begin, size_t end, double *out);
MmdStatus mmd_tree_parse_treemap_label(const MmdChartParser *p, size_t at, char **label, MmdSpan *label_span, size_t *end);
MmdStatus mmd_tree_parse_treemap_value(const MmdChartParser *p, size_t at, double *value, MmdSpan *value_span, size_t *end);
MmdStatus mmd_tree_parse_treeview_label(const MmdChartParser *p, size_t at, char **label, MmdSpan *label_span, size_t *end, int *is_directory);
MmdStatus mmd_tree_parse_treeview_border(const MmdChartParser *p, size_t line_begin, size_t start_col, size_t *depth, size_t *content_begin);
int mmd_tree_line_has_border_field(const MmdChartParser *p, size_t line_begin);
MmdStatus mmd_tree_parse_meta_line_if_present(MmdChartParser *p, MmdChartMeta *meta);

MmdStatus mmd_treemap_parse(const char *utf8, size_t length, size_t header_pos, MmdTreemap **out, MmdDiagnostic *diag);
void mmd_treemap_free(MmdTreemap *treemap);
MmdStatus mmd_treeview_parse(const char *utf8, size_t length, size_t header_pos, MmdTreeView **out, MmdDiagnostic *diag);
void mmd_treeview_free(MmdTreeView *treeview);

#ifdef __cplusplus
}
#endif

MmdStatus mmd_tree_skip_blank_and_comments(MmdChartParser *p);
#endif
