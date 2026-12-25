#include "mermaid_chart_common.h"

#include <stdlib.h>
#include <string.h>

#define XY_SKIP_LIST_WS(p) do { MmdStatus _xy_skip_st = xy_skip_list_ws(p); if (_xy_skip_st != MMD_OK) return _xy_skip_st; } while (0)

static int xy_is_space(char c) { return c == ' ' || c == '\t'; }
static int xy_is_blank(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
static int xy_is_digit(char c) { return c >= '0' && c <= '9'; }

static int xy_boundary_at(const MmdChartParser *p, size_t at) {
    if (at >= p->len) return 1;
    char c = p->s[at];
    return !((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == '-');
}

static size_t xy_statement_end(const MmdChartParser *p, size_t begin, size_t line_end) {
    int inq = 0;
    size_t end = line_end;
    for (size_t i = begin; i < line_end; i++) {
        char c = p->s[i];
        if (inq) {
            if (c == '\\' && i + 1 < line_end) i++;
            else if (c == '"') inq = 0;
        } else {
            if (c == '"') inq = 1;
            else if (c == ';' || (c == '%' && i + 1 < line_end && p->s[i + 1] == '%')) { end = i; break; }
        }
    }
    while (end > begin && xy_is_space(p->s[end - 1])) end--;
    return end;
}

static MmdStatus xy_skip_list_ws(MmdChartParser *p) {
    while (p->pos < p->len) {
        char c = p->s[p->pos];
        if (xy_is_blank(c)) { p->pos++; continue; }
        if (c == '%' && p->pos + 1 < p->len && p->s[p->pos + 1] == '%') {
            if (p->pos + 2 < p->len && p->s[p->pos + 2] == '{') return mmd_chart_fail(p, MMD_UNSUPPORTED, p->pos, p->pos + 3, "config directive is unsupported");
            while (p->pos < p->len && p->s[p->pos] != '\n' && p->s[p->pos] != '\r') p->pos++;
            continue;
        }
        break;
    }
    return MMD_OK;
}

/* fixed: use C escapes for newline and carriage return */
static MmdStatus xy_finish_statement(MmdChartParser *p, size_t stmt_end) {
    mmd_chart_skip_spaces(p);
    if (p->pos > stmt_end) stmt_end = xy_statement_end(p, p->pos, mmd_chart_line_end_at(p, p->pos));
    if (p->pos < stmt_end) {
        if (p->pos < p->len && (p->s[p->pos] == ';' || p->s[p->pos] == '%')) p->pos = stmt_end;
        else return mmd_chart_fail(p, MMD_SYNTAX, p->pos, stmt_end, "trailing text");
    }
    p->pos = stmt_end; return MMD_OK;
}

static MmdStatus xy_parse_text(MmdChartParser *p, char **out, MmdSpan *span, int allow_empty) {
    if (p->pos >= p->len) return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "missing text");
    size_t begin = p->pos;
    if (p->s[p->pos] == '"') {
        p->pos++;
        while (p->pos < p->len) {
            char c = p->s[p->pos];
            if (c == '\n' || c == '\r') return mmd_chart_fail(p, MMD_SYNTAX, begin, p->pos, "newline in quoted text");
            if (c == 92) {
                if (p->pos + 1 >= p->len) { p->pos++; break; }
                char n = p->s[p->pos + 1]; if (n == 10 || n == 13) return mmd_chart_fail(p, MMD_SYNTAX, begin, p->pos + 2, "newline in quoted text");
                p->pos += 2;
                continue;
            }
            if (c == '"') { p->pos++; break; }
            p->pos++;
        }
        if (p->pos >= p->len || p->s[p->pos - 1] != '"') return mmd_chart_fail(p, MMD_SYNTAX, begin, p->pos, "unterminated quoted text");
        size_t end = p->pos;
        if (!allow_empty && end - begin == 2) return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "empty text");
        char *v = mmd_chart_copy_unquoted_range(p, begin, end); if (!v) return mmd_chart_fail(p, MMD_NO_MEMORY, begin, end, "out of memory");
        if (strlen(v) > MMD_MAX_LABEL_BYTES) {
            free(v);
            return mmd_chart_fail(p, MMD_LIMIT, begin, end, "text too long");
        }
        *out = v; span->begin = begin; span->end = end; return MMD_OK;
    }
    while (p->pos < p->len) {
        char c = p->s[p->pos];
        if (xy_is_blank(c) || c == '"' || c == ',' || c == ';' || c == '[' || c == ']') break;
        if (c == '%' && p->pos + 1 < p->len && p->s[p->pos + 1] == '%') break;
        if (c == '-' && mmd_chart_starts_with_at(p, p->pos, "-->") ) break;
        p->pos++;
    }
    size_t end = p->pos;
    if (end == begin) return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "empty text");
    if (end - begin > MMD_MAX_LABEL_BYTES) return mmd_chart_fail(p, MMD_LIMIT, begin, end, "text too long");
    char *v = mmd_chart_copy_range(p, begin, end);
    if (!v) return mmd_chart_fail(p, MMD_NO_MEMORY, begin, end, "out of memory");
    if (strlen(v) > MMD_MAX_LABEL_BYTES) {
        free(v);
        return mmd_chart_fail(p, MMD_LIMIT, begin, end, "text too long");
    }
    *out = v; span->begin = begin; span->end = end; return MMD_OK;
}

static int xy_is_numeric_token(const MmdChartParser *p, size_t begin, size_t end) {
    size_t i = begin;
    if (i < end && (p->s[i] == '+' || p->s[i] == '-')) i++;
    int digits = 0;
    while (i < end && xy_is_digit(p->s[i])) { i++; digits++; }
    if (i < end && p->s[i] == '.') { i++; while (i < end && xy_is_digit(p->s[i])) { i++; digits++; } }
    return i == end && digits > 0;
}

static int xy_arrow_at(const MmdChartParser *p, size_t at, size_t stmt_end) {
    while (at < stmt_end && xy_is_space(p->s[at])) at++;
    return at + 3 <= stmt_end && p->s[at] == '-' && p->s[at + 1] == '-' && p->s[at + 2] == '>';
}

static MmdStatus xy_parse_number(MmdChartParser *p, double *out, MmdSpan *span) {
    XY_SKIP_LIST_WS(p);
    size_t begin = p->pos;
    if (begin >= p->len) return mmd_chart_fail(p, MMD_SYNTAX, begin, begin, "missing number");
    if (p->s[p->pos] == '+' || p->s[p->pos] == '-') p->pos++;
    int digits = 0;
    while (p->pos < p->len && xy_is_digit(p->s[p->pos])) { p->pos++; digits++; }
    if (p->pos < p->len && p->s[p->pos] == '.') { p->pos++; while (p->pos < p->len && xy_is_digit(p->s[p->pos])) { p->pos++; digits++; } }
    if (!digits) return mmd_chart_fail(p, MMD_SYNTAX, begin, p->pos, "invalid number");
    size_t end = p->pos;
    MmdStatus st = mmd_chart_parse_decimal(p, begin, end, out);
    if (st != MMD_OK) return st;
    span->begin = begin; span->end = end; return MMD_OK;
}

static int xy_add_category(MmdXYAxis *axis, char *text, MmdSpan span) {
    size_t count = axis->category_count;
    if (count >= MMD_MAX_XY_CATEGORIES) return 0;
    size_t cap = count ? count * 2 : 8;
    if (cap > MMD_MAX_XY_CATEGORIES) cap = MMD_MAX_XY_CATEGORIES;
    MmdXYCategory *arr = (MmdXYCategory *)realloc((void *)axis->categories, cap * sizeof(MmdXYCategory));
    if (!arr) return 0;
    arr[count].text = text; arr[count].span = span;
    axis->categories = arr; axis->category_count = count + 1; return 1;
}

static int xy_add_point(MmdXYSeries *s, MmdXYPoint pt) {
    size_t count = s->point_count;
    if (count >= MMD_MAX_XY_POINTS) return 0;
    size_t cap = count ? count * 2 : 8;
    if (cap > MMD_MAX_XY_POINTS) cap = MMD_MAX_XY_POINTS;
    MmdXYPoint *arr = (MmdXYPoint *)realloc((void *)s->points, cap * sizeof(MmdXYPoint));
    if (!arr) return 0;
    arr[count] = pt; s->points = arr; s->point_count = count + 1; return 1;
}

static int xy_add_series(MmdXYChart *xy, MmdXYSeries s) {
    size_t count = xy->series_count;
    if (count >= MMD_MAX_XY_SERIES) return 0;
    size_t cap = count ? count * 2 : 8;
    if (cap > MMD_MAX_XY_SERIES) cap = MMD_MAX_XY_SERIES;
    MmdXYSeries *arr = (MmdXYSeries *)realloc((void *)xy->series, cap * sizeof(MmdXYSeries));
    if (!arr) return 0;
    arr[count] = s; xy->series = arr; xy->series_count = count + 1; return 1;
}

static void xy_free_series(MmdXYSeries *s) {
    if (!s) return;
    free((void *)s->name);
    if (s->points) {
        for (size_t i = 0; i < s->point_count; i++) free((void *)s->points[i].label);
        free((void *)s->points);
    }
    s->name = NULL; s->points = NULL; s->point_count = 0;
}

static MmdStatus xy_parse_categories(MmdChartParser *p, MmdXYAxis *axis) {
    if (p->pos >= p->len || p->s[p->pos] != '[') return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "missing [");
    p->pos++;
    int after_comma = 0;
    while (1) {
        XY_SKIP_LIST_WS(p);
        if (p->pos < p->len && p->s[p->pos] == ']') {
            if (axis->category_count == 0 || after_comma) return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "empty category list");
            p->pos++; break;
        }
        char *text; MmdSpan span;
        MmdStatus st = xy_parse_text(p, &text, &span, 0);
        if (st != MMD_OK) return st;
        if (axis->category_count >= MMD_MAX_XY_CATEGORIES) { free(text); return mmd_chart_fail(p, MMD_LIMIT, span.begin, span.end, "too many categories"); }
        if (!xy_add_category(axis, text, span)) { free(text); return mmd_chart_fail(p, MMD_NO_MEMORY, span.begin, span.end, "out of memory"); }
        after_comma = 0;
        XY_SKIP_LIST_WS(p);
        if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; after_comma = 1; continue; }
        if (p->pos < p->len && p->s[p->pos] == ']') { p->pos++; break; }
        return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "missing comma or ]");
    }
    axis->kind = MMD_XY_AXIS_CATEGORIES;
    return MMD_OK;
}

static MmdStatus xy_parse_points(MmdChartParser *p, MmdXYSeries *s, size_t *total_points) {
    if (p->pos >= p->len || p->s[p->pos] != '[') return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "missing [");
    p->pos++;
    int after_comma = 0;
    while (1) {
        XY_SKIP_LIST_WS(p);
        if (p->pos < p->len && p->s[p->pos] == ']') {
            if (s->point_count == 0 || after_comma) return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "empty point list");
            p->pos++; break;
        }
        size_t point_begin = p->pos;
        double value; MmdSpan vspan;
        MmdStatus st = xy_parse_number(p, &value, &vspan);
        if (st != MMD_OK) return st;
        MmdXYPoint pt; pt.value = value; pt.label = NULL; pt.span = vspan; pt.value_span = vspan; pt.label_span.begin = 0; pt.label_span.end = 0;
        XY_SKIP_LIST_WS(p);
        if (p->pos < p->len && p->s[p->pos] == '"') {
            char *label; MmdSpan lspan;
            st = xy_parse_text(p, &label, &lspan, 1);
            if (st != MMD_OK) return st;
            pt.label = label; pt.label_span = lspan; pt.span.end = lspan.end;
        }
        size_t point_end = pt.span.end;
        if ((total_points ? *total_points : s->point_count) >= MMD_MAX_XY_POINTS) {
            free((void *)pt.label);
            return mmd_chart_fail(p, MMD_LIMIT, point_begin, point_end, "too many points");
        }
        if (!xy_add_point(s, pt)) {
            free((void *)pt.label);
            return mmd_chart_fail(p, MMD_NO_MEMORY, point_begin, point_end, "out of memory");
        }
        if (total_points) (*total_points)++;
        after_comma = 0;
        XY_SKIP_LIST_WS(p);
        if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; after_comma = 1; continue; }
        if (p->pos < p->len && p->s[p->pos] == ']') { p->pos++; break; }
        return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "missing comma or ]");
    }
    return MMD_OK;
}

static MmdStatus xy_parse_axis(MmdChartParser *p, MmdXYChart *xy) {
    size_t axis_begin = p->pos;
    int is_x = mmd_chart_starts_with_at(p, p->pos, "x-axis");
    if (is_x) p->pos += 6;
    else if (mmd_chart_starts_with_at(p, p->pos, "y-axis")) p->pos += 6;
    else return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "unknown axis");
    if (!xy_boundary_at(p, p->pos)) return mmd_chart_fail(p, MMD_SYNTAX, axis_begin, p->pos, "bad axis keyword");
    MmdXYAxis *axis = is_x ? &xy->x_axis : &xy->y_axis;
    if (axis->kind != MMD_XY_AXIS_ABSENT) return mmd_chart_fail(p, MMD_SYNTAX, axis_begin, p->pos, "duplicate axis");
    size_t line_end = mmd_chart_line_end_at(p, axis_begin);
    size_t stmt_end = xy_statement_end(p, axis_begin, line_end);
    mmd_chart_skip_spaces(p);
    char *name = NULL; MmdSpan nspan = {0,0}; int first_is_min = 0; MmdSpan minspan = {0,0}; double minv = 0.0;
    if (p->pos < stmt_end && p->s[p->pos] != '[') {
        char *tok; MmdSpan tsp;
        MmdStatus st = xy_parse_text(p, &tok, &tsp, 0);
        if (st != MMD_OK) return st;
        if (p->s[tsp.begin] != '"' && xy_is_numeric_token(p, tsp.begin, tsp.end) && xy_arrow_at(p, tsp.end, stmt_end)) {
            first_is_min = 1; minspan = tsp;
            st = mmd_chart_parse_decimal(p, tsp.begin, tsp.end, &minv);
            free(tok);
            if (st != MMD_OK) return st;
        } else {
            name = tok; nspan = tsp; axis->title = name; axis->title_span = nspan;
        }
    }
    mmd_chart_skip_spaces(p);
    if (p->pos < stmt_end && p->s[p->pos] == '[') {
        if (!is_x) return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "categories only on x-axis");
        MmdStatus st = xy_parse_categories(p, axis);
        if (st != MMD_OK) return st;
        axis->span.begin = axis_begin; axis->span.end = p->pos;
        return xy_finish_statement(p, stmt_end);
    }
    if (p->pos >= stmt_end) {
        if (!name) return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "missing axis name");
        axis->kind = MMD_XY_AXIS_AUTO;
        axis->span.begin = axis_begin; axis->span.end = stmt_end;
        return xy_finish_statement(p, stmt_end);
    }
    if (!first_is_min) {
        MmdStatus st = xy_parse_number(p, &minv, &minspan);
        if (st != MMD_OK) return st;
    }
    axis->min = minv; axis->min_span = minspan;
    mmd_chart_skip_spaces(p);
    if (!xy_arrow_at(p, p->pos, stmt_end)) return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "missing -->");
    p->pos += 3;
    double maxv; MmdSpan maxspan;
    MmdStatus st = xy_parse_number(p, &maxv, &maxspan);
    if (st != MMD_OK) return st;
    axis->max = maxv; axis->max_span = maxspan;
    if (!(axis->min < axis->max)) return mmd_chart_fail(p, MMD_SYNTAX, maxspan.begin, maxspan.end, "axis range must increase");
    axis->kind = MMD_XY_AXIS_RANGE;
    axis->span.begin = axis_begin; axis->span.end = stmt_end;
    return xy_finish_statement(p, stmt_end);
}

static MmdStatus xy_parse_series(MmdChartParser *p, MmdXYChart *xy, size_t *total_points) {
    size_t begin = p->pos;
    MmdXYSeriesKind kind;
    if (mmd_chart_starts_with_at(p, p->pos, "bar")) { kind = MMD_XY_SERIES_BAR; p->pos += 3; }
    else if (mmd_chart_starts_with_at(p, p->pos, "line")) { kind = MMD_XY_SERIES_LINE; p->pos += 4; }
    else return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "unknown series");
    if (!xy_boundary_at(p, p->pos)) return mmd_chart_fail(p, MMD_SYNTAX, begin, p->pos, "bad series keyword");
    if (xy->series_count >= MMD_MAX_XY_SERIES) return mmd_chart_fail(p, MMD_LIMIT, begin, p->pos, "too many series");
    MmdXYSeries s; memset(&s, 0, sizeof(s)); s.kind = kind; s.span.begin = begin;
    mmd_chart_skip_spaces(p);
    if (p->pos < p->len && p->s[p->pos] != '[') {
        MmdStatus st = xy_parse_text(p, (char **)&s.name, &s.name_span, 0);
        if (st != MMD_OK) { xy_free_series(&s); return st; }
        mmd_chart_skip_spaces(p);
    }
    if (p->pos >= p->len || p->s[p->pos] != '[') { xy_free_series(&s); return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "missing point list"); }
    MmdStatus st = xy_parse_points(p, &s, total_points);
    if (st != MMD_OK) { xy_free_series(&s); return st; }
    s.span.end = p->pos;
    size_t line_end = mmd_chart_line_end_at(p, begin);
    size_t stmt_end = xy_statement_end(p, begin, line_end);
    st = xy_finish_statement(p, stmt_end);
    if (st != MMD_OK) { xy_free_series(&s); return st; }
    if (!xy_add_series(xy, s)) { xy_free_series(&s); return mmd_chart_fail(p, MMD_NO_MEMORY, begin, s.span.end, "out of memory"); }
    return MMD_OK;
}

static MmdStatus xy_parse_header(MmdChartParser *p, size_t header_pos, MmdXYChart *xy) {
    size_t line_end = mmd_chart_line_end_at(p, header_pos);
    size_t stmt_end = xy_statement_end(p, header_pos, line_end);
    if (mmd_chart_starts_with_at(p, header_pos, "xychart-beta")) p->pos = header_pos + 12;
    else if (mmd_chart_starts_with_at(p, header_pos, "xychart")) p->pos = header_pos + 7;
    else return mmd_chart_fail(p, MMD_SYNTAX, header_pos, header_pos, "bad xychart header");
    if (p->pos < p->len) {
        char c = p->s[p->pos];
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == '-')
            return mmd_chart_fail(p, MMD_SYNTAX, header_pos, p->pos, "bad xychart header");
    }
    xy->orientation = MMD_XY_ORIENTATION_VERTICAL;
    mmd_chart_skip_spaces(p);
    if (p->pos < stmt_end) {
        if (mmd_chart_starts_with_at(p, p->pos, "horizontal") && xy_boundary_at(p, p->pos + 10)) {
            xy->orientation = MMD_XY_ORIENTATION_HORIZONTAL; xy->orientation_span.begin = p->pos; xy->orientation_span.end = p->pos + 10; p->pos += 10;
        } else if (mmd_chart_starts_with_at(p, p->pos, "vertical") && xy_boundary_at(p, p->pos + 8)) {
            xy->orientation_span.begin = p->pos; xy->orientation_span.end = p->pos + 8; p->pos += 8;
        } else return mmd_chart_fail(p, MMD_SYNTAX, p->pos, stmt_end, "bad xychart header option");
    }
    xy->meta.header_span.begin = header_pos; xy->meta.header_span.end = stmt_end;
    return xy_finish_statement(p, stmt_end);
}

void mmd_xy_free(MmdXYChart *xy) {
    if (!xy) return;
    mmd_chart_free_meta(&xy->meta);
    free((void *)xy->x_axis.title); free((void *)xy->y_axis.title);
    if (xy->x_axis.categories) { for (size_t i = 0; i < xy->x_axis.category_count; i++) free((void *)xy->x_axis.categories[i].text); free((void *)xy->x_axis.categories); }
    if (xy->y_axis.categories) { for (size_t i = 0; i < xy->y_axis.category_count; i++) free((void *)xy->y_axis.categories[i].text); free((void *)xy->y_axis.categories); }
    if (xy->series) { for (size_t i = 0; i < xy->series_count; i++) xy_free_series((MmdXYSeries *)&xy->series[i]); free((void *)xy->series); }
    free(xy);
}

static MmdStatus xy_check_title(const MmdChartParser *p, const MmdXYChart *xy) {
    if (!xy->meta.title) return MMD_OK;
    size_t b = xy->meta.title_span.begin;
    size_t e = xy->meta.title_span.end;
    if (b < e && p->s[b] == '"') return MMD_OK;
    for (size_t i = b; i < e; i++) {
        if (p->s[i] == ' ' || p->s[i] == '	') return mmd_chart_fail((MmdChartParser *)p, MMD_SYNTAX, b, e, "xy title must be one word or quoted");
    }
    return MMD_OK;
}

MmdStatus mmd_xy_parse(const char *utf8, size_t length, size_t header_pos, MmdXYChart **out, MmdDiagnostic *diag) {
    if (!utf8 || !out) return MMD_INVALID_ARGUMENT;
    *out = NULL;
    MmdChartParser p; mmd_chart_parser_init(&p, utf8, length, diag); p.xy_title_one_word = 1;
    MmdXYChart *xy = (MmdXYChart *)calloc(1, sizeof(MmdXYChart)); size_t total_points = 0;
    if (!xy) return mmd_chart_fail(&p, MMD_NO_MEMORY, 0, 0, "out of memory");
    MmdStatus st = xy_parse_header(&p, header_pos, xy);
    if (st != MMD_OK) { mmd_xy_free(xy); return st; }
    st = mmd_chart_parse_meta_lines(&p, &xy->meta);
    if (st != MMD_OK) { mmd_xy_free(xy); return st; }
    st = xy_check_title(&p, xy);
    if (st != MMD_OK) { mmd_xy_free(xy); return st; }
    while (1) {
        mmd_chart_skip_blank_and_comments(&p);
        if (p.pos < p.len && p.s[p.pos] == ';') { p.pos++; continue; }
        if (p.pos >= p.len) break;
        size_t line_start = p.pos;
        st = mmd_chart_parse_meta_lines(&p, &xy->meta);
        if (st != MMD_OK) { mmd_xy_free(xy); return st; }
        st = xy_check_title(&p, xy);
        if (st != MMD_OK) { mmd_xy_free(xy); return st; }
        if (p.pos > line_start) continue;
        if (mmd_chart_starts_with_at(&p, p.pos, "x-axis") || mmd_chart_starts_with_at(&p, p.pos, "y-axis")) st = xy_parse_axis(&p, xy);
        else if (mmd_chart_starts_with_at(&p, p.pos, "bar") || mmd_chart_starts_with_at(&p, p.pos, "line")) st = xy_parse_series(&p, xy, &total_points);
        else st = mmd_chart_fail(&p, MMD_SYNTAX, p.pos, p.pos, "unknown xychart statement");
        if (st != MMD_OK) { mmd_xy_free(xy); return st; }
        if (p.pos < p.len && p.s[p.pos] == ';') p.pos++;
    }
    if (xy->series_count == 0) { mmd_xy_free(xy); return mmd_chart_fail(&p, MMD_SYNTAX, p.len, p.len, "missing series"); }
    *out = xy;
    return MMD_OK;
}
