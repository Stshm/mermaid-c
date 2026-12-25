#include "mermaid_chart_common.h"

#include <stdlib.h>
#include <string.h>

static int gantt_is_space(char c) { return c == ' ' || c == '\t'; }
static int gantt_is_digit(char c) { return c >= '0' && c <= '9'; }

static MmdStatus gantt_parse_duration(MmdChartParser *p, size_t begin, size_t end, double *val, MmdGanttDurationUnit *unit) {
    if (begin >= end) return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "missing duration");
    size_t num_begin = begin;
    if (num_begin < end && (p->s[num_begin] == '+' || p->s[num_begin] == '-')) num_begin++;
    size_t i = num_begin;
    int seen_digit = 0;
    int seen_dot = 0;
    while (i < end && (gantt_is_digit(p->s[i]) || p->s[i] == '.')) {
        if (gantt_is_digit(p->s[i])) seen_digit = 1;
        else if (seen_dot) break;
        else seen_dot = 1;
        i++;
    }
    if (!seen_digit) return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "invalid duration number");
    size_t num_end = i;
    const char *u = p->s + i;
    size_t ulen = end - i;
    if (ulen == 2 && u[0] == 'm' && u[1] == 's') { *unit = MMD_GANTT_DURATION_MILLISECOND; }
    else if (ulen == 1) {
        switch (u[0]) {
            case 's': *unit = MMD_GANTT_DURATION_SECOND; break;
            case 'm': *unit = MMD_GANTT_DURATION_MINUTE; break;
            case 'h': *unit = MMD_GANTT_DURATION_HOUR; break;
            case 'd': *unit = MMD_GANTT_DURATION_DAY; break;
            case 'w': *unit = MMD_GANTT_DURATION_WEEK; break;
            case 'M': *unit = MMD_GANTT_DURATION_MONTH; break;
            case 'y': *unit = MMD_GANTT_DURATION_YEAR; break;
            default: return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "invalid duration unit");
        }
    } else {
        return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "invalid duration unit");
    }
    double v = 0.0;
    MmdStatus st = mmd_chart_parse_decimal(p, begin, num_end, &v);
    if (st != MMD_OK) return st;
    if (!(v >= 0.0)) return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "duration must be non-negative");
    *val = v;
    return MMD_OK;
}

static int gantt_is_reserved_id(const char *id) {
    if (!id) return 0;
    return strcmp(id, "after") == 0 || strcmp(id, "until") == 0;
}

static int gantt_valid_id_token(const MmdChartParser *p, size_t begin, size_t end) {
    if (begin >= end) return 0;
    for (size_t i = begin; i < end; i++) {
        char c = p->s[i];
        if (c == ',' || c == ':' || gantt_is_space(c)) return 0;
    }
    return 1;
}

static void gantt_trim_range(const MmdChartParser *p, size_t *begin, size_t *end) {
    if (!p || !begin || !end) return;
    while (*begin < *end && gantt_is_space(p->s[*begin])) (*begin)++;
    while (*end > *begin && gantt_is_space(p->s[*end - 1])) (*end)--;
}

static int gantt_word_boundary_at(const MmdChartParser *p, size_t at) {
    if (at >= p->len) return 1;
    char c = p->s[at];
    return c == ' ' || c == 9 || c == 10 || c == 13;
}

static int gantt_keyword_at(const MmdChartParser *p, size_t at, const char *kw) {
    size_t i = 0;
    while (kw[i]) {
        if (at + i >= p->len || p->s[at + i] != kw[i]) return 0;
        i++;
    }
    return gantt_word_boundary_at(p, at + i);
}

static int gantt_option_keyword_at(const MmdChartParser *p, size_t at, const char **name, size_t *len) {
    static const char *names[] = {"dateFormat", "axisFormat", "tickInterval", "weekday", "weekend", "todayMarker"};
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        if (gantt_keyword_at(p, at, names[i])) {
            *name = names[i];
            *len = strlen(names[i]);
            return 1;
        }
    }
    return 0;
}

static MmdStatus gantt_append_section(MmdChartParser *p, MmdGanttSection **arr, size_t *count, size_t *cap, const MmdGanttSection *e) {
    if (*count >= MMD_MAX_GANTT_SECTIONS) return mmd_chart_fail(p, MMD_LIMIT, e->span.begin, e->span.end, "too many sections");
    if (*count == *cap) {
        size_t nc = *cap ? *cap * 2 : 8;
        if (nc > MMD_MAX_GANTT_SECTIONS) nc = MMD_MAX_GANTT_SECTIONS;
        if (nc < *cap) return mmd_chart_fail(p, MMD_LIMIT, e->span.begin, e->span.end, "capacity overflow");
        MmdGanttSection *na = (MmdGanttSection *)realloc(*arr, nc * sizeof(MmdGanttSection));
        if (!na) return mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        *arr = na;
        *cap = nc;
    }
    (*arr)[(*count)++] = *e;
    return MMD_OK;
}

static MmdStatus gantt_append_task(MmdChartParser *p, MmdGanttTask **arr, size_t *count, size_t *cap, const MmdGanttTask *e) {
    if (*count >= MMD_MAX_GANTT_TASKS) return mmd_chart_fail(p, MMD_LIMIT, e->span.begin, e->span.end, "too many tasks");
    if (*count == *cap) {
        size_t nc = *cap ? *cap * 2 : 8;
        if (nc > MMD_MAX_GANTT_TASKS) nc = MMD_MAX_GANTT_TASKS;
        if (nc < *cap) return mmd_chart_fail(p, MMD_LIMIT, e->span.begin, e->span.end, "capacity overflow");
        MmdGanttTask *na = (MmdGanttTask *)realloc(*arr, nc * sizeof(MmdGanttTask));
        if (!na) return mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        *arr = na;
        *cap = nc;
    }
    (*arr)[(*count)++] = *e;
    return MMD_OK;
}

static MmdStatus gantt_append_exclude(MmdChartParser *p, MmdGanttExclude **arr, size_t *count, size_t *cap, const MmdGanttExclude *e) {
    if (*count >= MMD_MAX_GANTT_EXCLUDES) return mmd_chart_fail(p, MMD_LIMIT, e->span.begin, e->span.end, "too many excludes");
    if (*count == *cap) {
        size_t nc = *cap ? *cap * 2 : 8;
        if (nc > MMD_MAX_GANTT_EXCLUDES) nc = MMD_MAX_GANTT_EXCLUDES;
        if (nc < *cap) return mmd_chart_fail(p, MMD_LIMIT, e->span.begin, e->span.end, "capacity overflow");
        MmdGanttExclude *na = (MmdGanttExclude *)realloc(*arr, nc * sizeof(MmdGanttExclude));
        if (!na) return mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        *arr = na;
        *cap = nc;
    }
    (*arr)[(*count)++] = *e;
    return MMD_OK;
}

static MmdStatus gantt_parse_option_value(MmdChartParser *p, const char **field, MmdSpan *span) {
    size_t begin = p->pos, end = mmd_chart_line_end_at(p, begin), value_end = end;
    /* Gantt option values extend to the line end; leading %% comments are skipped elsewhere. */
    while (value_end > begin && gantt_is_space(p->s[value_end - 1])) value_end--;
    if (begin == value_end) return mmd_chart_fail(p, MMD_SYNTAX, begin, value_end, "empty option value");
    if (value_end - begin > MMD_MAX_LABEL_BYTES) return mmd_chart_fail(p, MMD_LIMIT, begin, value_end, "option value too long");
    char *v = mmd_chart_copy_range(p, begin, value_end);
    if (!v) return mmd_chart_fail(p, MMD_NO_MEMORY, begin, value_end, "out of memory");
    free((void *)*field);
    *field = v;
    span->begin = begin;
    span->end = value_end;
    p->pos = value_end;
    return MMD_OK;
}

static MmdStatus gantt_parse_excludes_line(MmdChartParser *p, MmdGanttExclude **arr, size_t *count, size_t *cap, size_t line_end) {
    size_t begin = p->pos;
    size_t end = line_end;
    while (end > begin && gantt_is_space(p->s[end - 1])) end--;
    if (begin == end) return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "empty excludes value");
    size_t i = begin;
    int expect_token = 1;
    while (i < end) {
        char c = p->s[i];
        if (gantt_is_space(c)) { i++; continue; }
        if (c == ',') {
            if (expect_token) return mmd_chart_fail(p, MMD_SYNTAX, i, i + 1, "missing excludes token");
            i++;
            expect_token = 1;
            continue;
        }
        size_t tb = i;
        while (i < end && !gantt_is_space(p->s[i]) && p->s[i] != ',') i++;
        size_t te = i;
        if (te == tb) return mmd_chart_fail(p, MMD_SYNTAX, tb, te, "missing excludes token");
        if (te - tb > MMD_MAX_LABEL_BYTES) return mmd_chart_fail(p, MMD_LIMIT, tb, te, "excludes token too long");
        MmdGanttExclude e;
        e.text = mmd_chart_copy_range(p, tb, te);
        if (!e.text) return mmd_chart_fail(p, MMD_NO_MEMORY, tb, te, "out of memory");
        e.span.begin = tb;
        e.span.end = te;
        MmdStatus st = gantt_append_exclude(p, arr, count, cap, &e);
        if (st != MMD_OK) { free((void *)e.text); return st; }
        expect_token = 0;
    }
    if (expect_token) return mmd_chart_fail(p, MMD_SYNTAX, end, end, "missing excludes token");
    p->pos = end;
    return MMD_OK;
}

static MmdStatus gantt_parse_section_line(MmdChartParser *p, MmdGanttSection **arr, size_t *count, size_t *cap, size_t line_start, size_t line_end, size_t *current_section) {
    size_t span_begin = line_start;
    size_t span_end = line_end;
    gantt_trim_range(p, &span_begin, &span_end);
    size_t name_begin = p->pos;
    size_t name_end = line_end;
    gantt_trim_range(p, &name_begin, &name_end);
    if (name_end - name_begin > MMD_MAX_LABEL_BYTES) return mmd_chart_fail(p, MMD_LIMIT, name_begin, name_end, "section name too long");
    char *name;
    if (name_begin == name_end) {
        name = (char *)calloc(1, 1);
    } else {
        name = mmd_chart_copy_range(p, name_begin, name_end);
    }
    if (!name) return mmd_chart_fail(p, MMD_NO_MEMORY, name_begin, name_end, "out of memory");
    MmdGanttSection s;
    s.name = name;
    s.name_span.begin = name_begin;
    s.name_span.end = name_end;
    s.span.begin = span_begin;
    s.span.end = span_end;
    s.first_task = SIZE_MAX;
    s.task_count = 0;
    MmdStatus st = gantt_append_section(p, arr, count, cap, &s);
    if (st != MMD_OK) { free(name); return st; }
    *current_section = *count - 1;
    p->pos = line_end;
    return MMD_OK;
}

static int gantt_keyword_at_range(const MmdChartParser *p, size_t at, size_t end, const char *kw) {
    size_t i = 0;
    while (kw[i]) {
        if (at + i >= end || p->s[at + i] != kw[i]) return 0;
        i++;
    }
    if (at + i >= end) return 1;
    return gantt_is_space(p->s[at + i]);
}

static int gantt_looks_like_duration(const MmdChartParser *p, size_t begin, size_t end) {
    if (!p || begin >= end) return 0;
    size_t i = begin;
    if (p->s[i] == '+' || p->s[i] == '-') i++;
    int seen_digit = 0;
    int seen_dot = 0;
    while (i < end && (gantt_is_digit(p->s[i]) || p->s[i] == '.')) {
        if (gantt_is_digit(p->s[i])) seen_digit = 1;
        else if (seen_dot) break;
        else seen_dot = 1;
        i++;
    }
    if (!seen_digit || (seen_dot && (i >= end || !gantt_is_digit(p->s[i - 1]) || p->s[i] == '.'))) return 0;
    size_t ulen = end - i;
    if (ulen == 2 && p->s[i] == 'm' && p->s[i + 1] == 's') return 1;
    if (ulen == 1) {
        switch (p->s[i]) {
            case 's': case 'm': case 'h': case 'd': case 'w': case 'M': case 'y': return 1;
            default: return 0;
        }
    }
    return 0;
}

static MmdStatus gantt_parse_expr(MmdChartParser *p, size_t begin, size_t end, MmdGanttExpr *out, size_t *total_refs, int allow_duration) {
    if (!p || !out) return MMD_INVALID_ARGUMENT;
    memset(out, 0, sizeof(*out));
    out->kind = MMD_GANTT_EXPR_IMPLICIT;
    out->previous_task = SIZE_MAX;
    out->duration_unit = MMD_GANTT_DURATION_NONE;
    if (begin >= end) return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "empty expression");
    size_t b = begin, e = end;
    gantt_trim_range(p, &b, &e);
    if (b >= e) return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "empty expression");
    if (e - b > MMD_MAX_LABEL_BYTES) return mmd_chart_fail(p, MMD_LIMIT, b, e, "expression too long");
    out->span.begin = b;
    out->span.end = e;
    if (gantt_keyword_at_range(p, b, e, "after")) {
        size_t i = b + 5;
        while (i < e && gantt_is_space(p->s[i])) i++;
        if (i >= e) return mmd_chart_fail(p, MMD_SYNTAX, b, e, "missing after reference");
        out->kind = MMD_GANTT_EXPR_AFTER;
        while (i < e) {
            size_t rb = i;
            while (i < e && !gantt_is_space(p->s[i])) i++;
            if (rb == i) return mmd_chart_fail(p, MMD_SYNTAX, b, e, "invalid after reference");
            if (i - rb > MMD_MAX_GANTT_ID) return mmd_chart_fail(p, MMD_LIMIT, rb, i, "reference id too long");
            char *id = mmd_chart_copy_range(p, rb, i);
            if (!id) return mmd_chart_fail(p, MMD_NO_MEMORY, rb, i, "out of memory");
            if (gantt_is_reserved_id(id)) { free(id); return mmd_chart_fail(p, MMD_SYNTAX, rb, i, "reserved id in reference"); }
            if ((total_refs ? *total_refs : out->ref_count) >= MMD_MAX_GANTT_REFS) { free(id); return mmd_chart_fail(p, MMD_LIMIT, rb, i, "too many references"); }
            MmdGanttRef *refs = (MmdGanttRef *)out->refs; MmdGanttRef *new_refs = realloc(refs, (out->ref_count + 1) * sizeof(MmdGanttRef));
            if (!new_refs) { free(id); return mmd_chart_fail(p, MMD_NO_MEMORY, rb, i, "out of memory"); } out->refs = refs = new_refs;
            refs[out->ref_count].id = id;
            refs[out->ref_count].span.begin = rb;
            refs[out->ref_count].span.end = i;
            refs[out->ref_count].task_index = SIZE_MAX;
            out->ref_count++; if (total_refs) (*total_refs)++;
            while (i < e && gantt_is_space(p->s[i])) i++;
        }
        if (out->ref_count == 0) return mmd_chart_fail(p, MMD_SYNTAX, b, e, "missing after reference");
        out->text = mmd_chart_copy_range(p, b, e);
        if (!out->text) return mmd_chart_fail(p, MMD_NO_MEMORY, b, e, "out of memory");
        return MMD_OK;
    }
    if (gantt_keyword_at_range(p, b, e, "until")) {
        size_t i = b + 5;
        while (i < e && gantt_is_space(p->s[i])) i++;
        if (i >= e) return mmd_chart_fail(p, MMD_SYNTAX, b, e, "missing until reference");
        out->kind = MMD_GANTT_EXPR_UNTIL;
        while (i < e) {
            size_t rb = i;
            while (i < e && !gantt_is_space(p->s[i])) i++;
            if (rb == i) return mmd_chart_fail(p, MMD_SYNTAX, b, e, "invalid until reference");
            if (i - rb > MMD_MAX_GANTT_ID) return mmd_chart_fail(p, MMD_LIMIT, rb, i, "reference id too long");
            char *id = mmd_chart_copy_range(p, rb, i);
            if (!id) return mmd_chart_fail(p, MMD_NO_MEMORY, rb, i, "out of memory");
            if (gantt_is_reserved_id(id)) { free(id); return mmd_chart_fail(p, MMD_SYNTAX, rb, i, "reserved id in reference"); }
            if ((total_refs ? *total_refs : out->ref_count) >= MMD_MAX_GANTT_REFS) { free(id); return mmd_chart_fail(p, MMD_LIMIT, rb, i, "too many references"); }
            MmdGanttRef *refs = (MmdGanttRef *)out->refs; MmdGanttRef *new_refs = realloc(refs, (out->ref_count + 1) * sizeof(MmdGanttRef));
            if (!new_refs) { free(id); return mmd_chart_fail(p, MMD_NO_MEMORY, rb, i, "out of memory"); } out->refs = refs = new_refs;
            refs[out->ref_count].id = id;
            refs[out->ref_count].span.begin = rb;
            refs[out->ref_count].span.end = i;
            refs[out->ref_count].task_index = SIZE_MAX;
            out->ref_count++; if (total_refs) (*total_refs)++;
            while (i < e && gantt_is_space(p->s[i])) i++;
        }
        if (out->ref_count == 0) return mmd_chart_fail(p, MMD_SYNTAX, b, e, "missing until reference");
        out->text = mmd_chart_copy_range(p, b, e);
        if (!out->text) return mmd_chart_fail(p, MMD_NO_MEMORY, b, e, "out of memory");
        return MMD_OK;
    }
    if (allow_duration && gantt_looks_like_duration(p, b, e)) {
        double dv = 0.0;
        MmdGanttDurationUnit du = MMD_GANTT_DURATION_NONE;
        MmdStatus duration_st = gantt_parse_duration(p, b, e, &dv, &du);
        if (duration_st != MMD_OK) return duration_st;
        out->kind = MMD_GANTT_EXPR_DURATION; out->duration_value = dv; out->duration_unit = du;
        if (e - b > MMD_MAX_LABEL_BYTES) return mmd_chart_fail(p, MMD_LIMIT, b, e, "expression too long");
        out->text = mmd_chart_copy_range(p, b, e);
        if (!out->text) return mmd_chart_fail(p, MMD_NO_MEMORY, b, e, "out of memory");
        return MMD_OK;
    }
    if (e - b > MMD_MAX_LABEL_BYTES) return mmd_chart_fail(p, MMD_LIMIT, b, e, "date too long");
    out->kind = MMD_GANTT_EXPR_DATE;
    out->text = mmd_chart_copy_range(p, b, e);
    if (!out->text) return mmd_chart_fail(p, MMD_NO_MEMORY, b, e, "out of memory");
    return MMD_OK;
}

static int gantt_tag_flag(const char *s, int *flag) {
    if (!s) return 0;
    if (strcmp(s, "active") == 0) { *flag = MMD_GANTT_FLAG_ACTIVE; return 1; }
    if (strcmp(s, "done") == 0) { *flag = MMD_GANTT_FLAG_DONE; return 1; }
    if (strcmp(s, "crit") == 0) { *flag = MMD_GANTT_FLAG_CRIT; return 1; }
    if (strcmp(s, "milestone") == 0) { *flag = MMD_GANTT_FLAG_MILESTONE; return 1; }
    if (strcmp(s, "vert") == 0) { *flag = MMD_GANTT_FLAG_VERT; return 1; }
    return 0;
}

static void gantt_free_expr_refs(MmdGanttExpr *e) {
    if (!e) return;
    for (size_t i = 0; i < e->ref_count; i++) free((void *)e->refs[i].id);
    free((void *)e->refs);
    free((void *)e->text);
    e->refs = NULL;
    e->ref_count = 0;
    e->text = NULL;
}

static MmdStatus gantt_parse_task_line(MmdChartParser *p, MmdGanttTask **tasks, size_t *task_count, size_t *task_cap, size_t current_section, size_t line_end, size_t *total_refs) {
    size_t begin = p->pos, end = line_end;
    gantt_trim_range(p, &begin, &end);
    if (begin >= end) return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "empty task");
    size_t colon = begin;
    while (colon < end && p->s[colon] != ':') colon++;
    if (colon >= end) return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "missing colon in task");
    size_t lb = begin, le = colon;
    gantt_trim_range(p, &lb, &le);
    if (le - lb > MMD_MAX_LABEL_BYTES) return mmd_chart_fail(p, MMD_LIMIT, lb, le, "label too long");
    MmdGanttTask t;
    memset(&t, 0, sizeof(t));
    t.section_index = current_section;
    t.span.begin = begin;
    t.span.end = end;
    t.start.previous_task = SIZE_MAX;
    t.end.previous_task = SIZE_MAX;
    t.end.duration_unit = MMD_GANTT_DURATION_NONE;
    t.label = mmd_chart_copy_range(p, lb, le);
    if (!t.label) return mmd_chart_fail(p, MMD_NO_MEMORY, lb, le, "out of memory");
    t.label_span.begin = lb;
    t.label_span.end = le;
    size_t i = colon + 1;
    size_t fbegin[4], fend[4];
    size_t date_count = 0;
    int flags = 0;
    while (i < end) {
        size_t fs = i;
        while (i < end && p->s[i] != ',') i++;
        size_t fe = i;
        gantt_trim_range(p, &fs, &fe);
        if (fs == fe) { free((void *)t.label); return mmd_chart_fail(p, MMD_SYNTAX, fs, fe, "empty task field"); }
        if (date_count == 0) {
            char *tmp = mmd_chart_copy_range(p, fs, fe);
            if (!tmp) { free((void *)t.label); return mmd_chart_fail(p, MMD_NO_MEMORY, fs, fe, "out of memory"); }
            int fl = 0;
            if (gantt_tag_flag(tmp, &fl)) {
                flags |= fl;
                free(tmp);
                if (i < end) {
                    i++;
                    if (i >= end) { free((void *)t.label); return mmd_chart_fail(p, MMD_SYNTAX, end, end, "empty task field"); }
                }
                continue;
            }
            free(tmp);
        }
        if (date_count >= 3) { free((void *)t.label); return mmd_chart_fail(p, MMD_SYNTAX, fs, fe, "too many task fields"); }
        fbegin[date_count] = fs;
        fend[date_count] = fe;
        date_count++;
        if (i < end) {
            i++;
            if (i >= end) { free((void *)t.label); return mmd_chart_fail(p, MMD_SYNTAX, end, end, "empty task field"); }
        }
    }
    if (date_count == 0) { free((void *)t.label); return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "task has only tags"); }
    t.flags = flags;
    MmdStatus st;
    if (date_count == 3) {
        size_t ib = fbegin[0], ie = fend[0];
        if (!gantt_valid_id_token(p, ib, ie)) { free((void *)t.label); return mmd_chart_fail(p, MMD_SYNTAX, ib, ie, "invalid task id"); }
        if (ie - ib > MMD_MAX_GANTT_ID) { free((void *)t.label); return mmd_chart_fail(p, MMD_LIMIT, ib, ie, "task id too long"); }
        char *id = mmd_chart_copy_range(p, ib, ie);
        if (!id) { free((void *)t.label); return mmd_chart_fail(p, MMD_NO_MEMORY, ib, ie, "out of memory"); }
        int fl = 0;
        if (gantt_is_reserved_id(id) || gantt_tag_flag(id, &fl)) { free(id); free((void *)t.label); return mmd_chart_fail(p, MMD_SYNTAX, ib, ie, "reserved task id"); }
        t.id = id;
        t.id_span.begin = ib;
        t.id_span.end = ie;
        st = gantt_parse_expr(p, fbegin[1], fend[1], &t.start, total_refs, 0);
        if (st != MMD_OK) { gantt_free_expr_refs(&t.start); free((void *)t.id); free((void *)t.label); return st; }
        st = gantt_parse_expr(p, fbegin[2], fend[2], &t.end, total_refs, 1);
        if (st != MMD_OK) { gantt_free_expr_refs(&t.start); gantt_free_expr_refs(&t.end); free((void *)t.id); free((void *)t.label); return st; }
        if (t.start.kind == MMD_GANTT_EXPR_UNTIL) {
            gantt_free_expr_refs(&t.start); gantt_free_expr_refs(&t.end); free((void *)t.id); free((void *)t.label);
            return mmd_chart_fail(p, MMD_SYNTAX, t.start.span.begin, t.start.span.end, "invalid until position");
        }
        if (t.end.kind == MMD_GANTT_EXPR_AFTER) {
            gantt_free_expr_refs(&t.start); gantt_free_expr_refs(&t.end); free((void *)t.id); free((void *)t.label);
            return mmd_chart_fail(p, MMD_SYNTAX, t.end.span.begin, t.end.span.end, "invalid after position");
        }
    } else if (date_count == 2) {
        st = gantt_parse_expr(p, fbegin[0], fend[0], &t.start, total_refs, 0);
        if (st != MMD_OK) { gantt_free_expr_refs(&t.start); free((void *)t.label); return st; }
        st = gantt_parse_expr(p, fbegin[1], fend[1], &t.end, total_refs, 1);
        if (st != MMD_OK) { gantt_free_expr_refs(&t.start); gantt_free_expr_refs(&t.end); free((void *)t.label); return st; }
        if (t.start.kind == MMD_GANTT_EXPR_UNTIL) {
            gantt_free_expr_refs(&t.start); gantt_free_expr_refs(&t.end); free((void *)t.label);
            return mmd_chart_fail(p, MMD_SYNTAX, t.start.span.begin, t.start.span.end, "invalid until position");
        }
        if (t.end.kind == MMD_GANTT_EXPR_AFTER) {
            gantt_free_expr_refs(&t.start); gantt_free_expr_refs(&t.end); free((void *)t.label);
            return mmd_chart_fail(p, MMD_SYNTAX, t.end.span.begin, t.end.span.end, "invalid after position");
        }
    } else {
        t.start.kind = MMD_GANTT_EXPR_IMPLICIT;
        st = gantt_parse_expr(p, fbegin[0], fend[0], &t.end, total_refs, 1);
        if (st != MMD_OK) { gantt_free_expr_refs(&t.end); free((void *)t.label); return st; }
        if (t.end.kind == MMD_GANTT_EXPR_AFTER) {
            gantt_free_expr_refs(&t.end); free((void *)t.label);
            return mmd_chart_fail(p, MMD_SYNTAX, t.end.span.begin, t.end.span.end, "invalid after position");
        }
    }
    st = gantt_append_task(p, tasks, task_count, task_cap, &t);
    if (st != MMD_OK) { gantt_free_expr_refs(&t.start); gantt_free_expr_refs(&t.end); free((void *)t.id); free((void *)t.label); return st; }
    if (t.start.kind == MMD_GANTT_EXPR_IMPLICIT) {
        tasks[0][*task_count - 1].start.previous_task = (*task_count == 1 ? SIZE_MAX : *task_count - 2);
    }
    p->pos = end;
    return MMD_OK;
}

static int gantt_find_task_by_id(const MmdGantt *g, const char *id) {
    if (!id) return -1;
    for (size_t i = 0; i < g->task_count; i++) {
        if (g->tasks[i].id && strcmp(g->tasks[i].id, id) == 0) return (int)i;
    }
    return -1;
}

static MmdStatus gantt_check_duplicate_ids(MmdChartParser *p, MmdGantt *g) {
    for (size_t i = 0; i < g->task_count; i++) {
        if (!g->tasks[i].id) continue;
        for (size_t j = 0; j < i; j++) {
            if (g->tasks[j].id && strcmp(g->tasks[j].id, g->tasks[i].id) == 0) {
                return mmd_chart_fail(p, MMD_SYNTAX, g->tasks[i].id_span.begin, g->tasks[i].id_span.end, "duplicate task id");
            }
        }
    }
    return MMD_OK;
}

static int gantt_get_edge(const MmdGantt *g, size_t v, size_t *state, size_t *target, MmdSpan *span) {
    size_t i = v / 2;
    const MmdGanttTask *t = &g->tasks[i];
    const MmdGanttExpr *e = (v % 2 == 0) ? &t->start : &t->end;
    if (v % 2 == 0) {
        if (e->kind == MMD_GANTT_EXPR_IMPLICIT) {
            if (*state == 0 && e->previous_task != SIZE_MAX) {
                *state = 1;
                *target = e->previous_task * 2 + 1;
                *span = t->label_span;
                return 1;
            }
            return 0;
        }
        if (e->kind == MMD_GANTT_EXPR_AFTER) {
            if (*state < e->ref_count) {
                const MmdGanttRef *r = &e->refs[*state];
                (*state)++;
                *target = r->task_index * 2 + 1;
                *span = r->span;
                return 1;
            }
            return 0;
        }
        return 0;
    }
    if (e->kind == MMD_GANTT_EXPR_DURATION) {
        if (*state == 0) {
            *state = 1;
            *target = i * 2;
            *span = e->span;
            return 1;
        }
        return 0;
    }
    if (e->kind == MMD_GANTT_EXPR_UNTIL) {
        if (*state < e->ref_count) {
            const MmdGanttRef *r = &e->refs[*state];
            (*state)++;
            *target = r->task_index * 2;
            *span = r->span;
            return 1;
        }
    }
    return 0;
}

static MmdStatus gantt_detect_cycle(MmdChartParser *p, MmdGantt *g) {
    size_t n = g->task_count;
    if (n == 0) return MMD_OK;
    size_t vn = n * 2;
    uint8_t *color = (uint8_t *)malloc(vn * sizeof(uint8_t));
    size_t *iter = (size_t *)malloc(vn * sizeof(size_t));
    size_t *stack = (size_t *)malloc(vn * sizeof(size_t));
    if (!color || !iter || !stack) {
        free(color);
        free(iter);
        free(stack);
        return mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    }
    memset(color, 0, vn * sizeof(uint8_t));
    for (size_t v = 0; v < vn; v++) {
        if (color[v] != 0) continue;
        color[v] = 1;
        iter[v] = 0;
        stack[0] = v;
        size_t sp = 1;
        while (sp > 0) {
            size_t cur = stack[sp - 1];
            size_t target = 0;
            MmdSpan span;
            span.begin = 0;
            span.end = 0;
            if (gantt_get_edge(g, cur, &iter[cur], &target, &span)) {
                if (target >= vn) {
                    free(color);
                    free(iter);
                    free(stack);
                    return mmd_chart_fail(p, MMD_SYNTAX, span.begin, span.end, "invalid reference");
                }
                if (color[target] == 1) {
                    free(color);
                    free(iter);
                    free(stack);
                    return mmd_chart_fail(p, MMD_SYNTAX, span.begin, span.end, "cyclic task dependency");
                }
                if (color[target] == 0) {
                    color[target] = 1;
                    iter[target] = 0;
                    stack[sp++] = target;
                }
            } else {
                color[cur] = 2;
                sp--;
            }
        }
    }
    free(color);
    free(iter);
    free(stack);
    return MMD_OK;
}

static MmdStatus gantt_resolve_refs(MmdChartParser *p, MmdGantt *g) {
    MmdStatus st = gantt_check_duplicate_ids(p, g);
    if (st != MMD_OK) return st;
    for (size_t i = 0; i < g->task_count; i++) {
        MmdGanttExpr *exprs[2];
        exprs[0] = (MmdGanttExpr *)&g->tasks[i].start;
        exprs[1] = (MmdGanttExpr *)&g->tasks[i].end;
        for (size_t e = 0; e < 2; e++) {
            for (size_t r = 0; r < exprs[e]->ref_count; r++) {
                int idx = gantt_find_task_by_id(g, exprs[e]->refs[r].id);
                if (idx < 0) {
                    return mmd_chart_fail(p, MMD_SYNTAX, exprs[e]->refs[r].span.begin, exprs[e]->refs[r].span.end, "undefined task id");
                }
                ((MmdGanttRef *)exprs[e]->refs)[r].task_index = (size_t)idx;
            }
        }
    }
    return gantt_detect_cycle(p, g);
}

void mmd_gantt_free(MmdGantt *gantt) {
    if (!gantt) return;
    mmd_chart_free_meta(&gantt->meta);
    for (size_t i = 0; i < gantt->section_count; i++) free((void *)gantt->sections[i].name);
    free((void *)gantt->sections);
    for (size_t i = 0; i < gantt->task_count; i++) {
        free((void *)gantt->tasks[i].label);
        free((void *)gantt->tasks[i].id);
        gantt_free_expr_refs((MmdGanttExpr *)&gantt->tasks[i].start);
        gantt_free_expr_refs((MmdGanttExpr *)&gantt->tasks[i].end);
    }
    free((void *)gantt->tasks);
    for (size_t i = 0; i < gantt->exclude_count; i++) free((void *)gantt->excludes[i].text);
    free((void *)gantt->excludes);
    free((void *)gantt->date_format);
    free((void *)gantt->axis_format);
    free((void *)gantt->tick_interval);
    free((void *)gantt->weekday);
    free((void *)gantt->weekend);
    free((void *)gantt->today_marker);
    free(gantt);
}

MmdStatus mmd_gantt_parse(const char *utf8, size_t length, size_t header_pos,                                MmdGantt **out, MmdDiagnostic *diag) {
    if (!utf8 || !out) return MMD_INVALID_ARGUMENT;
    *out = NULL;
    MmdChartParser p;
    mmd_chart_parser_init(&p, utf8, length, diag); p.meta_line_end_is_line_end = 1;
    p.pos = header_pos + 5;
    size_t header_end = mmd_chart_line_end_at(&p, p.pos);
    mmd_chart_skip_spaces(&p);
    if (p.pos < header_end) return mmd_chart_fail(&p, MMD_SYNTAX, p.pos, header_end, "trailing text after gantt header");
    p.pos = header_end;

    MmdGantt *g = (MmdGantt *)calloc(1, sizeof(MmdGantt));
    if (!g) return mmd_chart_fail(&p, MMD_NO_MEMORY, 0, 0, "out of memory");
    g->meta.header_span.begin = header_pos;
    g->meta.header_span.end = header_pos + 5;

    MmdStatus st;
    size_t current_section = SIZE_MAX;
    size_t section_cap = 0;
    size_t task_cap = 0;
    size_t exclude_cap = 0; size_t total_refs = 0;

    st = mmd_chart_skip_blank_and_comments(&p);
    if (st != MMD_OK) goto fail;
    st = mmd_chart_parse_meta_lines(&p, &g->meta);
    if (st != MMD_OK) goto fail;

    while (p.pos < p.len) {
        st = mmd_chart_skip_blank_and_comments(&p);
        if (st != MMD_OK) goto fail;
        if (p.pos >= p.len) break;
        size_t line_start = p.pos;
        st = mmd_chart_parse_meta_lines(&p, &g->meta);
        if (st != MMD_OK) goto fail;
        if (p.pos > line_start) continue;
        size_t line_end = mmd_chart_line_end_at(&p, line_start);
        const char *opt_name = NULL;
        size_t opt_len = 0;
        if (gantt_option_keyword_at(&p, line_start, &opt_name, &opt_len)) {
            p.pos = line_start + opt_len;
            mmd_chart_skip_spaces(&p);
            if (p.pos < line_end && p.s[p.pos] == ':') {
                p.pos = line_start;
                st = gantt_parse_task_line(&p, (MmdGanttTask **)&g->tasks, &g->task_count, &task_cap, current_section, line_end, &total_refs);
                if (st != MMD_OK) goto fail;
                if (current_section != SIZE_MAX && current_section < g->section_count) {
                    if (((MmdGanttSection *)g->sections)[current_section].first_task == SIZE_MAX) {
                        ((MmdGanttSection *)g->sections)[current_section].first_task = g->task_count - 1;
                    }
                    ((MmdGanttSection *)g->sections)[current_section].task_count++;
                }
                p.pos = line_end;
            } else {
                if (strcmp(opt_name, "dateFormat") == 0) {
                    st = gantt_parse_option_value(&p, &g->date_format, &g->date_format_span);
                } else if (strcmp(opt_name, "axisFormat") == 0) {
                    st = gantt_parse_option_value(&p, &g->axis_format, &g->axis_format_span);
                } else if (strcmp(opt_name, "tickInterval") == 0) {
                    st = gantt_parse_option_value(&p, &g->tick_interval, &g->tick_interval_span);
                } else if (strcmp(opt_name, "weekday") == 0) {
                    st = gantt_parse_option_value(&p, &g->weekday, &g->weekday_span);
                } else if (strcmp(opt_name, "weekend") == 0) {
                    st = gantt_parse_option_value(&p, &g->weekend, &g->weekend_span);
                } else if (strcmp(opt_name, "todayMarker") == 0) {
                    st = gantt_parse_option_value(&p, &g->today_marker, &g->today_marker_span);
                } else {
                    st = mmd_chart_fail(&p, MMD_SYNTAX, line_start, line_end, "unknown option");
                }
                if (st != MMD_OK) goto fail;
                p.pos = line_end;
            }
        } else if (gantt_keyword_at(&p, line_start, "click")) {
            size_t after_click = line_start + 5;
            while (after_click < line_end && gantt_is_space(p.s[after_click])) after_click++;
            if (after_click < line_end && p.s[after_click] == ':') {
                p.pos = line_start;
                st = gantt_parse_task_line(&p, (MmdGanttTask **)&g->tasks, &g->task_count, &task_cap, current_section, line_end, &total_refs);
                if (st != MMD_OK) goto fail;
                if (current_section != SIZE_MAX && current_section < g->section_count) {
                    if (((MmdGanttSection *)g->sections)[current_section].first_task == SIZE_MAX) {
                        ((MmdGanttSection *)g->sections)[current_section].first_task = g->task_count - 1;
                    }
                    ((MmdGanttSection *)g->sections)[current_section].task_count++;
                }
                p.pos = line_end;
            } else {
                st = mmd_chart_fail(&p, MMD_UNSUPPORTED, line_start, line_end, "click is unsupported");
                goto fail;
            }
        } else if (gantt_keyword_at(&p, line_start, "excludes")) {
            p.pos = line_start + 8;
            mmd_chart_skip_spaces(&p);
            st = gantt_parse_excludes_line(&p, (MmdGanttExclude **)&g->excludes, &g->exclude_count, &exclude_cap, line_end);
            if (st != MMD_OK) goto fail;
            p.pos = line_end;
        } else if (gantt_keyword_at(&p, line_start, "section")) {
            p.pos = line_start + 7;
            mmd_chart_skip_spaces(&p);
            st = gantt_parse_section_line(&p, (MmdGanttSection **)&g->sections, &g->section_count, &section_cap, line_start, line_end, &current_section);
            if (st != MMD_OK) goto fail;
            p.pos = line_end;
        } else {
            st = gantt_parse_task_line(&p, (MmdGanttTask **)&g->tasks, &g->task_count, &task_cap, current_section, line_end, &total_refs);
            if (st != MMD_OK) goto fail;
            if (current_section != SIZE_MAX && current_section < g->section_count) {
                if (((MmdGanttSection *)g->sections)[current_section].first_task == SIZE_MAX) {
                    ((MmdGanttSection *)g->sections)[current_section].first_task = g->task_count - 1;
                }
                ((MmdGanttSection *)g->sections)[current_section].task_count++;
            }
            p.pos = line_end;
        }
    }

    if (g->task_count == 0) {
        st = mmd_chart_fail(&p, MMD_SYNTAX, p.len, p.len, "no tasks");
        goto fail;
    }

    st = gantt_resolve_refs(&p, g);
    if (st != MMD_OK) goto fail;

    *out = g;
    return MMD_OK;

fail:
    mmd_gantt_free(g);
    return st;
}




