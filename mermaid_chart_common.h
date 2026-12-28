#ifndef MERMAID_CHART_COMMON_H
#define MERMAID_CHART_COMMON_H

#include "mermaid_parser.h"
#include <stddef.h>

typedef struct {
    const char *s;
    size_t len;
    size_t pos;
    MmdDiagnostic *diag;
    char *frontmatter;
    MmdSpan frontmatter_span; int meta_line_end_is_line_end; int xy_title_one_word;
} MmdChartParser;

MmdStatus mmd_gantt_parse(const char *utf8, size_t length, size_t header_pos,
                          MmdGantt **out, MmdDiagnostic *diag);
void mmd_gantt_free(MmdGantt *gantt);

MmdStatus mmd_pie_parse(const char *utf8, size_t length, size_t header_pos,
                        MmdPie **out, MmdDiagnostic *diag);
void mmd_pie_free(MmdPie *pie);

MmdStatus mmd_xy_parse(const char *utf8, size_t length, size_t header_pos,
                       MmdXYChart **out, MmdDiagnostic *diag);
void mmd_xy_free(MmdXYChart *xy);

void mmd_chart_parser_init(MmdChartParser *p, const char *utf8, size_t length,
                           MmdDiagnostic *diag);
MmdStatus mmd_chart_fail(MmdChartParser *p, MmdStatus status, size_t begin,
                         size_t end, const char *message);
size_t mmd_chart_line_end_at(const MmdChartParser *p, size_t at);
void mmd_chart_skip_spaces(MmdChartParser *p);
void mmd_chart_skip_line(MmdChartParser *p);
MmdStatus mmd_chart_skip_blank_and_comments(MmdChartParser *p);
int mmd_chart_is_space(char c);
int mmd_chart_is_separator_at(const MmdChartParser *p, size_t at);
int mmd_chart_starts_with_at(const MmdChartParser *p, size_t at, const char *lit);
int mmd_chart_known_header_at(const MmdChartParser *p, size_t at, const char *lit);
char *mmd_chart_copy_range(const MmdChartParser *p, size_t begin, size_t end);
char *mmd_chart_copy_unquoted_range(const MmdChartParser *p, size_t begin,
                                    size_t end);
char *mmd_chart_copy_display_range(const MmdChartParser *p, size_t begin,
                                   size_t end, int markdown);
int mmd_chart_label_is_markdown(const char *s, size_t begin, size_t end);
MmdStatus mmd_chart_copy_display_checked(const MmdChartParser *p, size_t begin,
                                         size_t end, int markdown, char **out);
MmdStatus mmd_chart_parse_decimal(const MmdChartParser *p, size_t begin,
                                  size_t end, double *out);
MmdStatus mmd_chart_parse_meta_lines(MmdChartParser *p, MmdChartMeta *meta);MmdStatus mmd_chart_validate_utf8(const char *utf8, size_t length);
MmdStatus mmd_chart_parse_meta_value(MmdChartParser *p, char **out, MmdSpan *span);
MmdStatus mmd_chart_parse_acc_descr_block(MmdChartParser *p, char **out,
                                          MmdSpan *span);
void mmd_chart_take_frontmatter(MmdChartParser *p, MmdChartMeta *meta);
void mmd_chart_free_meta(MmdChartMeta *meta);

#endif
