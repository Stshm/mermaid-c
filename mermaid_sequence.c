#include "mermaid_parser.h"
#include <stdlib.h>
#include <string.h>

MmdStatus mmd_sequence_parse(const char *utf8, size_t length, MmdSequence **out, MmdDiagnostic *diag);
void mmd_sequence_free(MmdSequence *seq);

typedef struct {
    size_t event_index;
    MmdSequenceBlockKind kind;
} SBlock;

typedef struct {
    const char *s;
    size_t len;
    size_t pos;
    MmdDiagnostic *diag;
    MmdSequence *seq;
    MmdParticipant *participants;
    MmdSequenceEvent *events;
    size_t participant_count;
    size_t event_count;
    size_t participant_cap;
    size_t event_cap;
    SBlock stack[16];
    size_t depth;
} SP;

static void set_diag(SP *p, size_t begin, size_t end, const char *msg) {
    if (p->diag) {
        p->diag->span.begin = begin;
        p->diag->span.end = end;
        p->diag->message = msg;
    }
}

static MmdStatus fail(SP *p, MmdStatus st, size_t begin, size_t end, const char *msg) {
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

static int starts_with_at(const SP *p, size_t at, const char *lit) {
    size_t n = strlen(lit);
    if (at + n > p->len) return 0;
    return memcmp(p->s + at, lit, n) == 0;
}



static void skip_spaces(SP *p) {
    while (p->pos < p->len) {
        unsigned char c = (unsigned char)p->s[p->pos];
        if (c == ' ' || c == '\t') p->pos++;
        else break;
    }
}

static int consume_separator(SP *p) {
    if (p->pos >= p->len) return 0;
    unsigned char c = (unsigned char)p->s[p->pos];
    if (c == '\n') { p->pos++; return 1; }
    if (c == ';') { p->pos++; return 1; }
    if (c == '\r' && p->pos + 1 < p->len && p->s[p->pos + 1] == '\n') { p->pos += 2; return 1; }
    return 0;
}

static size_t line_end_at(const SP *p, size_t at) {
    while (at < p->len) {
        unsigned char c = (unsigned char)p->s[at];
        if (c == '\n' || c == '\r') break;
        at++;
    }
    return at;
}

static MmdStatus skip_blank_and_comments(SP *p) {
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

static int keyword_at(const SP *p, const char *lit) {
    size_t n = strlen(lit);
    if (!starts_with_at(p, p->pos, lit)) return 0;
    size_t after = p->pos + n;
    if (after >= p->len) return 1;
    unsigned char c = (unsigned char)p->s[after];
    return !is_id_char(c);
}

static int ensure_participant_cap(SP *p) {
    if (p->participant_count < p->participant_cap) return 0;
    if (p->participant_count >= MMD_MAX_SEQUENCE_PARTICIPANTS) return 1;
    size_t cap = p->participant_cap ? p->participant_cap * 2 : 8;
    if (cap > MMD_MAX_SEQUENCE_PARTICIPANTS) cap = MMD_MAX_SEQUENCE_PARTICIPANTS;
    MmdParticipant *np = (MmdParticipant *)realloc(p->participants, cap * sizeof(MmdParticipant));
    if (!np) return 2;
    p->participants = np;
    p->participant_cap = cap;
    return 0;
}

static int ensure_event_cap(SP *p) {
    if (p->event_count < p->event_cap) return 0;
    if (p->event_count >= MMD_MAX_SEQUENCE_EVENTS) return 1;
    size_t cap = p->event_cap ? p->event_cap * 2 : 8;
    if (cap > MMD_MAX_SEQUENCE_EVENTS) cap = MMD_MAX_SEQUENCE_EVENTS;
    MmdSequenceEvent *ne = (MmdSequenceEvent *)realloc(p->events, cap * sizeof(MmdSequenceEvent));
    if (!ne) return 2;
    p->events = ne;
    p->event_cap = cap;
    return 0;
}

static int find_participant(SP *p, const char *id, size_t len, size_t *out) {
    for (size_t i = 0; i < p->participant_count; i++) {
        if (strlen(p->participants[i].id) == len && memcmp(p->participants[i].id, id, len) == 0) {
            *out = i;
            return 1;
        }
    }
    return 0;
}

static MmdStatus add_event(SP *p, MmdSequenceEventKind kind, MmdSequenceBlockKind block_kind,
                           MmdSequenceArrowKind arrow, size_t from, size_t to,
                           const char *label, size_t begin, size_t end,
                           size_t matching_start, size_t matching_end, size_t *out_idx) {
    int ec = ensure_event_cap(p);
    if (ec == 1) return fail(p, MMD_LIMIT, begin, end, "too many events");
    if (ec == 2) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    size_t idx = p->event_count++;
    p->events[idx].kind = kind;
    p->events[idx].block_kind = block_kind;
    p->events[idx].arrow = arrow;
    p->events[idx].from = from;
    p->events[idx].to = to;
    p->events[idx].label = label;
    p->events[idx].span.begin = begin;
    p->events[idx].span.end = end;
    p->events[idx].matching_start = matching_start;
    p->events[idx].matching_end = matching_end;
    if (out_idx) *out_idx = idx;
    return MMD_OK;
}

static MmdStatus add_participant(SP *p, size_t id_begin, size_t id_end,
                                 MmdParticipantKind kind, size_t span_begin, size_t span_end,
                                 size_t *out_idx) {
    size_t len = id_end - id_begin;
    size_t idx;
    if (find_participant(p, p->s + id_begin, len, &idx)) {
        if (out_idx) *out_idx = idx;
        return MMD_OK;
    }
    int ec = ensure_participant_cap(p);
    if (ec == 1) return fail(p, MMD_LIMIT, span_begin, span_end, "too many participants");
    if (ec == 2) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    char *id = copy_span(p->s, id_begin, id_end);
    if (!id) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    char *display = copy_span(p->s, id_begin, id_end);
    if (!display) { free(id); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    idx = p->participant_count++;
    p->participants[idx].id = id;
    p->participants[idx].display_name = display;
    p->participants[idx].kind = kind;
    p->participants[idx].span.begin = span_begin;
    p->participants[idx].span.end = span_end;
    if (out_idx) *out_idx = idx;
    return MMD_OK;
}

static MmdStatus parse_id(SP *p, size_t *out_begin, size_t *out_end) {
    skip_spaces(p);
    if (p->pos >= p->len) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected id");
    size_t begin = p->pos;
    if (!is_id_start((unsigned char)p->s[p->pos])) return fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid id");
    while (p->pos < p->len && is_id_char((unsigned char)p->s[p->pos])) p->pos++;
    size_t end = p->pos;
    if (end - begin > MMD_MAX_ID_BYTES) return fail(p, MMD_LIMIT, begin, end, "id too long");
    *out_begin = begin;
    *out_end = end;
    return MMD_OK;
}

static int has_html_label(const SP *p, size_t begin, size_t end) {
    for (size_t k = begin; k < end; k++) {
        if (p->s[k] == '<' && k + 1 < end) {
            unsigned char n = (unsigned char)p->s[k + 1];
            if (n == '/' || (n >= 'A' && n <= 'Z') || (n >= 'a' && n <= 'z')) return 1;
        }
    }
    return 0;
}

static MmdStatus parse_display_name(SP *p, size_t line_end, char **out) {
    skip_spaces(p);
    if (p->pos >= line_end) return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected display name");
    if (p->s[p->pos] == '"') {
        size_t start = p->pos + 1;
        size_t q = start;
        while (q < line_end && p->s[q] != '"') q++;
        if (q >= line_end) return fail(p, MMD_SYNTAX, p->pos, line_end, "unterminated quoted display name");
        if (q - start > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, start, q, "display name too long");
        if (has_html_label(p, start, q)) return fail(p, MMD_UNSUPPORTED, start, q, "HTML label not supported");
        char *t = copy_span(p->s, start, q);
        if (!t) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        p->pos = q + 1;
        *out = t;
        return MMD_OK;
    }
    size_t start = p->pos;
    size_t end = line_end;
    while (end > start && (p->s[end - 1] == ' ' || p->s[end - 1] == '\t')) end--;
    if (end == start) return fail(p, MMD_SYNTAX, start, end, "empty display name");
    if (end - start > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, start, end, "display name too long");
    if (has_html_label(p, start, end)) return fail(p, MMD_UNSUPPORTED, start, end, "HTML label not supported");
    char *t = copy_span(p->s, start, end);
    if (!t) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    p->pos = end;
    *out = t;
    return MMD_OK;
}

static MmdStatus parse_label(SP *p, size_t line_end, char **out) {
    size_t start = p->pos;
    size_t end = line_end;
    while (start < end && (p->s[start] == ' ' || p->s[start] == '\t')) start++;
    while (end > start && (p->s[end - 1] == ' ' || p->s[end - 1] == '\t')) end--;
    if (end - start > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, start, end, "label too long");
    if (has_html_label(p, start, end)) return fail(p, MMD_UNSUPPORTED, start, end, "HTML label not supported");
    char *t = copy_span(p->s, start, end);
    if (!t) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    p->pos = end;
    *out = t;
    return MMD_OK;
}

static MmdStatus parse_participant_declaration(SP *p) {
    size_t line_start = p->pos;
    size_t line_end = line_end_at(p, p->pos);
    MmdParticipantKind kind = MMD_PARTICIPANT_PARTICIPANT;
    if (keyword_at(p, "participant")) {
        p->pos += 11;
    } else if (keyword_at(p, "actor")) {
        p->pos += 5;
        kind = MMD_PARTICIPANT_ACTOR;
    } else {
        return fail(p, MMD_SYNTAX, line_start, line_end, "expected participant or actor");
    }
    skip_spaces(p);
    size_t id_begin = 0, id_end = 0;
    MmdStatus st = parse_id(p, &id_begin, &id_end);
    if (st != MMD_OK) return st;
    skip_spaces(p);
    char *display = NULL;
    if (p->pos < line_end) {
        if (keyword_at(p, "as")) {
            p->pos += 2;
            skip_spaces(p);
            st = parse_display_name(p, line_end, &display);
            if (st != MMD_OK) return st;
            skip_spaces(p);
            if (p->pos < line_end) {
                if (display) free(display);
                return fail(p, MMD_SYNTAX, p->pos, line_end, "trailing participant declaration");
            }
        } else {
            return fail(p, MMD_SYNTAX, p->pos, line_end, "trailing participant declaration");
        }
    }
    size_t idx = 0;
    st = add_participant(p, id_begin, id_end, kind, id_begin, id_end, &idx);
    if (st != MMD_OK) {
        if (display) free(display);
        return st;
    }
    if (display) {
        free((void *)p->participants[idx].display_name);
        p->participants[idx].display_name = display;
    }
    p->participants[idx].kind = kind;
    p->pos = line_end;
    return MMD_OK;
}

static MmdStatus parse_block_start(SP *p, MmdSequenceBlockKind kind) {
    size_t line_start = p->pos;
    size_t line_end = line_end_at(p, p->pos);
    if (p->depth >= MMD_MAX_NESTING_DEPTH) return fail(p, MMD_LIMIT, line_start, line_end, "nesting too deep");
    if (kind == MMD_SEQUENCE_BLOCK_ALT) p->pos += 3;
    else if (kind == MMD_SEQUENCE_BLOCK_OPT) p->pos += 3;
    else if (kind == MMD_SEQUENCE_BLOCK_LOOP) p->pos += 4;
    skip_spaces(p);
    char *label = NULL;
    if (p->pos < line_end) {
        MmdStatus st = parse_label(p, line_end, &label);
        if (st != MMD_OK) return st;
    }
    size_t idx = 0;
    MmdStatus st = add_event(p, MMD_SEQUENCE_BLOCK_START, kind, MMD_SEQUENCE_ARROW_NONE,
                             SIZE_MAX, SIZE_MAX, label, line_start, line_end,
                             SIZE_MAX, SIZE_MAX, &idx);
    if (st != MMD_OK) {
        if (label) free(label);
        return st;
    }
    p->stack[p->depth].event_index = idx;
    p->stack[p->depth].kind = kind;
    p->depth++;
    p->pos = line_end;
    return MMD_OK;
}

static MmdStatus parse_else(SP *p) {
    size_t line_start = p->pos;
    size_t line_end = line_end_at(p, p->pos);
    if (p->depth == 0 || p->stack[p->depth - 1].kind != MMD_SEQUENCE_BLOCK_ALT) {
        return fail(p, MMD_SYNTAX, line_start, line_end, "else without alt");
    }
    p->pos += 4;
    skip_spaces(p);
    size_t stmt_end = line_end;
    if (stmt_end > p->pos && p->s[stmt_end - 1] == ';') stmt_end--;
    char *label = NULL;
    if (p->pos < stmt_end) {
        MmdStatus st = parse_label(p, stmt_end, &label);
        if (st != MMD_OK) return st;
        if (label && label[0] == '\0') { free(label); label = NULL; }
    }
    size_t start_idx = p->stack[p->depth - 1].event_index;
    size_t idx = 0;
    MmdStatus st = add_event(p, MMD_SEQUENCE_ELSE, MMD_SEQUENCE_BLOCK_ALT, MMD_SEQUENCE_ARROW_NONE,
                             SIZE_MAX, SIZE_MAX, label, line_start, line_end,
                             start_idx, SIZE_MAX, &idx);
    if (st != MMD_OK) {
        if (label) free(label);
        return st;
    }
    p->pos = line_end;
    return MMD_OK;
}

static MmdStatus parse_end(SP *p) {
    size_t line_start = p->pos;
    size_t line_end = line_end_at(p, p->pos);
    if (p->depth == 0) return fail(p, MMD_SYNTAX, line_start, line_end, "end without block");
    p->pos += 3;
    skip_spaces(p);
    if (p->pos < line_end) {
        if (p->s[p->pos] == ';') p->pos++;
        skip_spaces(p);
        if (p->pos < line_end) return fail(p, MMD_SYNTAX, p->pos, line_end, "trailing end");
    }
    p->depth--;
    size_t start_idx = p->stack[p->depth].event_index;
    MmdSequenceBlockKind kind = p->stack[p->depth].kind;
    size_t idx = 0;
    MmdStatus st = add_event(p, MMD_SEQUENCE_BLOCK_END, kind, MMD_SEQUENCE_ARROW_NONE,
                             SIZE_MAX, SIZE_MAX, NULL, line_start, line_end,
                             start_idx, SIZE_MAX, &idx);
    if (st != MMD_OK) return st;
    p->events[start_idx].matching_end = idx;
    for (size_t i = start_idx + 1; i < idx; i++) {
        if (p->events[i].kind == MMD_SEQUENCE_ELSE && p->events[i].matching_start == start_idx) {
            p->events[i].matching_end = idx;
        }
    }
    p->pos = line_end;
    return MMD_OK;
}

static void free_sp(SP *p) {
    if (!p) return;
    for (size_t i = 0; i < p->participant_count; i++) {
        if (p->participants[i].id) free((void *)p->participants[i].id);
        if (p->participants[i].display_name) free((void *)p->participants[i].display_name);
    }
    free((void *)p->participants);
    for (size_t i = 0; i < p->event_count; i++) {
        if (p->events[i].label) free((void *)p->events[i].label);
    }
    free((void *)p->events);
}

static MmdStatus parse_message(SP *p) {
    size_t line_start = p->pos;
    size_t line_end = line_end_at(p, p->pos);
    size_t from_begin = 0, from_end = 0, to_begin = 0, to_end = 0;
    MmdStatus st = parse_id(p, &from_begin, &from_end);
    if (st != MMD_OK) return st;
    skip_spaces(p);
    MmdSequenceArrowKind arrow = MMD_SEQUENCE_ARROW_NONE;
    if (starts_with_at(p, p->pos, "-->>")) {
        arrow = MMD_SEQUENCE_ARROW_DASHED;
        p->pos += 4;
    } else if (starts_with_at(p, p->pos, "->>")) {
        arrow = MMD_SEQUENCE_ARROW_SOLID;
        p->pos += 3;
    } else {
        if (starts_with_at(p, p->pos, "->") || starts_with_at(p, p->pos, "--")) {
            return fail(p, MMD_UNSUPPORTED, p->pos, line_end, "unsupported arrow");
        }
        return fail(p, MMD_SYNTAX, p->pos, line_end, "expected arrow");
    }
    skip_spaces(p);
    st = parse_id(p, &to_begin, &to_end);
    if (st != MMD_OK) return st;
    skip_spaces(p);
    char *label = NULL;
    if (p->pos >= line_end) return fail(p, MMD_SYNTAX, p->pos, line_end, "expected colon");
    if (p->s[p->pos] != ':') return fail(p, MMD_SYNTAX, p->pos, line_end, "expected colon");
    p->pos++;
    st = parse_label(p, line_end, &label);
    if (st != MMD_OK) return st;
    size_t from_idx = 0, to_idx = 0;
    st = add_participant(p, from_begin, from_end, MMD_PARTICIPANT_PARTICIPANT, from_begin, from_end, &from_idx);
    if (st != MMD_OK) { if (label) free(label); return st; }
    st = add_participant(p, to_begin, to_end, MMD_PARTICIPANT_PARTICIPANT, to_begin, to_end, &to_idx);
    if (st != MMD_OK) { if (label) free(label); return st; }
    size_t event_idx = 0;
    st = add_event(p, MMD_SEQUENCE_MESSAGE, MMD_SEQUENCE_BLOCK_NONE, arrow, from_idx, to_idx, label, line_start, line_end, SIZE_MAX, SIZE_MAX, &event_idx);
    if (st != MMD_OK) { if (label) free(label); return st; }
    p->pos = line_end;
    return MMD_OK;
}

static MmdStatus parse_statement(SP *p) {
    size_t line_start = p->pos;
    size_t line_end = line_end_at(p, p->pos);
    if (keyword_at(p, "participant") || keyword_at(p, "actor")) return parse_participant_declaration(p);
    if (keyword_at(p, "alt")) return parse_block_start(p, MMD_SEQUENCE_BLOCK_ALT);
    if (keyword_at(p, "opt")) return parse_block_start(p, MMD_SEQUENCE_BLOCK_OPT);
    if (keyword_at(p, "loop")) return parse_block_start(p, MMD_SEQUENCE_BLOCK_LOOP);
    if (keyword_at(p, "else")) return parse_else(p);
    if (keyword_at(p, "end")) return parse_end(p);
    if (keyword_at(p, "par") || keyword_at(p, "note") || keyword_at(p, "activate") || keyword_at(p, "deactivate") || keyword_at(p, "create") || keyword_at(p, "destroy") || keyword_at(p, "autonumber") || keyword_at(p, "box")) {
        return fail(p, MMD_UNSUPPORTED, line_start, line_end, "unsupported sequence syntax");
    }
    return parse_message(p);
}

MmdStatus mmd_sequence_parse(const char *utf8, size_t length, MmdSequence **out, MmdDiagnostic *diag) {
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
    SP p;
    p.s = utf8; p.len = length; p.pos = 0; p.diag = diag; p.seq = NULL;
    p.participants = NULL; p.events = NULL;
    p.participant_count = 0; p.event_count = 0;
    p.participant_cap = 0; p.event_cap = 0;
    p.depth = 0;
    if (length == 0) {
        if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "empty input"; }
        return MMD_SYNTAX;
    }
    if (length >= 3 && (unsigned char)utf8[0] == 0xEF && (unsigned char)utf8[1] == 0xBB && (unsigned char)utf8[2] == 0xBF) p.pos = 3;
    MmdStatus st = skip_blank_and_comments(&p);
    if (st != MMD_OK) { free_sp(&p); return st; }
    if (!keyword_at(&p, "sequenceDiagram")) {
        free_sp(&p);
        return fail(&p, MMD_SYNTAX, p.pos, line_end_at(&p, p.pos), "expected sequenceDiagram");
    }
    p.pos += strlen("sequenceDiagram");
    st = skip_blank_and_comments(&p);
    if (st != MMD_OK) { free_sp(&p); return st; }
    while (p.pos < p.len) {
        st = parse_statement(&p);
        if (st != MMD_OK) { free_sp(&p); return st; }
        st = skip_blank_and_comments(&p);
        if (st != MMD_OK) { free_sp(&p); return st; }
    }
    if (p.depth != 0) {
        free_sp(&p);
        return fail(&p, MMD_UNCLOSED_BLOCK, p.len, p.len, "unclosed block");
    }
    MmdSequence *seq = (MmdSequence *)malloc(sizeof(MmdSequence));
    if (!seq) {
        free_sp(&p);
        return fail(&p, MMD_NO_MEMORY, 0, 0, "out of memory");
    }
    seq->participants = p.participants;
    seq->participant_count = p.participant_count;
    seq->events = p.events;
    seq->event_count = p.event_count;
    *out = seq;
    if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = NULL; }
    return MMD_OK;
}

void mmd_sequence_free(MmdSequence *seq) {
    if (!seq) return;
    for (size_t i = 0; i < seq->participant_count; i++) {
        if (seq->participants[i].id) free((void *)seq->participants[i].id);
        if (seq->participants[i].display_name) free((void *)seq->participants[i].display_name);
    }
    free((void *)seq->participants);
    for (size_t i = 0; i < seq->event_count; i++) {
        if (seq->events[i].label) free((void *)seq->events[i].label);
    }
    free((void *)seq->events);
    free(seq);
}
