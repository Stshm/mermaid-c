#include "mermaid_parser.h"
#include <stdlib.h>
#include <string.h>

MmdStatus mmd_sequence_parse(const char *utf8, size_t length, size_t header_pos,
                             MmdSequence **out, MmdDiagnostic *diag);
void mmd_sequence_free(MmdSequence *seq);

typedef struct {
    size_t event_index;
    MmdSequenceBlockKind kind;
} SBlock;

typedef struct {
    char *target_id;
    size_t event_index;
    size_t begin;
    size_t end;
} SLinkPending;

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
    MmdSequenceBox *boxes;
    MmdSequenceNote *notes;
    MmdSequenceLink *links;
    MmdSequenceAutonumber *autonumbers;
    size_t box_count;
    size_t note_count;
    size_t link_count;
    size_t autonumber_count;
    size_t box_cap;
    size_t note_cap;
    size_t link_cap;
    size_t autonumber_cap;
    size_t current_box;
    SBlock stack[16];
    size_t depth;
    SLinkPending *pending_links;
    size_t pending_link_count;
    size_t pending_link_cap;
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

static inline int ensure_box_cap(SP *p) {
    if (p->box_count < p->box_cap) return 0;
    if (p->box_count + p->note_count + p->link_count + p->autonumber_count >= MMD_MAX_SEQUENCE_EVENTS) return 1;
    size_t cap = p->box_cap ? p->box_cap * 2 : 8;
    if (cap > MMD_MAX_SEQUENCE_EVENTS) cap = MMD_MAX_SEQUENCE_EVENTS;
    MmdSequenceBox *nb = (MmdSequenceBox *)realloc(p->boxes, cap * sizeof(MmdSequenceBox));
    if (!nb) return 2;
    p->boxes = nb;
    p->box_cap = cap;
    return 0;
}

static inline int ensure_note_cap(SP *p) {
    if (p->note_count < p->note_cap) return 0;
    if (p->box_count + p->note_count + p->link_count + p->autonumber_count >= MMD_MAX_SEQUENCE_EVENTS) return 1;
    size_t cap = p->note_cap ? p->note_cap * 2 : 8;
    if (cap > MMD_MAX_SEQUENCE_EVENTS) cap = MMD_MAX_SEQUENCE_EVENTS;
    MmdSequenceNote *nn = (MmdSequenceNote *)realloc(p->notes, cap * sizeof(MmdSequenceNote));
    if (!nn) return 2;
    p->notes = nn;
    p->note_cap = cap;
    return 0;
}

static inline int ensure_link_cap(SP *p) {
    if (p->link_count < p->link_cap) return 0;
    if (p->box_count + p->note_count + p->link_count + p->autonumber_count >= MMD_MAX_SEQUENCE_EVENTS) return 1;
    size_t cap = p->link_cap ? p->link_cap * 2 : 8;
    if (cap > MMD_MAX_SEQUENCE_EVENTS) cap = MMD_MAX_SEQUENCE_EVENTS;
    MmdSequenceLink *nl = (MmdSequenceLink *)realloc(p->links, cap * sizeof(MmdSequenceLink));
    if (!nl) return 2;
    p->links = nl;
    p->link_cap = cap;
    return 0;
}

static inline int ensure_autonumber_cap(SP *p) {
    if (p->autonumber_count < p->autonumber_cap) return 0;
    if (p->box_count + p->note_count + p->link_count + p->autonumber_count >= MMD_MAX_SEQUENCE_EVENTS) return 1;
    size_t cap = p->autonumber_cap ? p->autonumber_cap * 2 : 8;
    if (cap > MMD_MAX_SEQUENCE_EVENTS) cap = MMD_MAX_SEQUENCE_EVENTS;
    MmdSequenceAutonumber *na = (MmdSequenceAutonumber *)realloc(p->autonumbers, cap * sizeof(MmdSequenceAutonumber));
    if (!na) return 2;
    p->autonumbers = na;
    p->autonumber_cap = cap;
    return 0;
}

static inline MmdStatus add_box(SP *p, char *color, char *title, size_t begin, size_t end, size_t *out_idx) {
    int ec = ensure_box_cap(p);
    if (ec == 1) {
        if (color) free(color);
        if (title) free(title);
        return fail(p, MMD_LIMIT, begin, end, "too many auxiliary records");
    }
    if (ec == 2) {
        if (color) free(color);
        if (title) free(title);
        return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    }
    size_t idx = p->box_count++;
    p->boxes[idx].color = color;
    p->boxes[idx].title = title;
    p->boxes[idx].span.begin = begin;
    p->boxes[idx].span.end = end;
    if (out_idx) *out_idx = idx;
    return MMD_OK;
}

static inline MmdStatus add_note(SP *p, MmdSequenceNotePosition position, size_t target1, size_t target2, char *label, size_t label_begin, size_t label_end, size_t begin, size_t end, size_t *out_idx) {
    int ec = ensure_note_cap(p);
    if (ec == 1) {
        if (label) free(label);
        return fail(p, MMD_LIMIT, begin, end, "too many auxiliary records");
    }
    if (ec == 2) {
        if (label) free(label);
        return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    }
    size_t idx = p->note_count++;
    p->notes[idx].position = position;
    p->notes[idx].target1 = target1;
    p->notes[idx].target2 = target2;
    p->notes[idx].label = label;
    p->notes[idx].label_span.begin = label_begin;
    p->notes[idx].label_span.end = label_end;
    p->notes[idx].span.begin = begin;
    p->notes[idx].span.end = end;
    if (out_idx) *out_idx = idx;
    return MMD_OK;
}

static inline MmdStatus add_link(SP *p, char *display_name, char *url, size_t begin, size_t end, size_t *out_idx) {
    int ec = ensure_link_cap(p);
    if (ec == 1) {
        if (display_name) free(display_name);
        if (url) free(url);
        return fail(p, MMD_LIMIT, begin, end, "too many auxiliary records");
    }
    if (ec == 2) {
        if (display_name) free(display_name);
        if (url) free(url);
        return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    }
    size_t idx = p->link_count++;
    p->links[idx].display_name = display_name;
    p->links[idx].url = url;
    p->links[idx].span.begin = begin;
    p->links[idx].span.end = end;
    if (out_idx) *out_idx = idx;
    return MMD_OK;
}

static inline MmdStatus add_autonumber(SP *p, int enabled, size_t start, size_t begin, size_t end, size_t *out_idx) {
    int ec = ensure_autonumber_cap(p);
    if (ec == 1) return fail(p, MMD_LIMIT, begin, end, "too many auxiliary records");
    if (ec == 2) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    size_t idx = p->autonumber_count++;
    p->autonumbers[idx].enabled = enabled;
    p->autonumbers[idx].start = start;
    p->autonumbers[idx].span.begin = begin;
    p->autonumbers[idx].span.end = end;
    if (out_idx) *out_idx = idx;
    return MMD_OK;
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
    p->events[idx].label_span.begin = 0;
    p->events[idx].label_span.end = 0;
    p->events[idx].line_style = (arrow == MMD_SEQUENCE_ARROW_DASHED) ? MMD_SEQUENCE_LINE_DASHED : MMD_SEQUENCE_LINE_SOLID;
    p->events[idx].start_marker = MMD_SEQUENCE_MARKER_NONE;
    p->events[idx].end_marker = MMD_SEQUENCE_MARKER_NONE;
    p->events[idx].left_contact = MMD_SEQUENCE_CONTACT_NONE;
    p->events[idx].right_contact = MMD_SEQUENCE_CONTACT_NONE;
    p->events[idx].operator_span.begin = 0;
    p->events[idx].operator_span.end = 0;
    p->events[idx].aux_index = SIZE_MAX;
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
    p->participants[idx].shape = MMD_PARTICIPANT_SHAPE_DEFAULT;
    p->participants[idx].declaration_span.begin = 0;
    p->participants[idx].declaration_span.end = 0;
    p->participants[idx].display_name_span.begin = 0;
    p->participants[idx].display_name_span.end = 0;
    p->participants[idx].box = SIZE_MAX;
    p->participants[idx].create_message = SIZE_MAX;
    p->participants[idx].destroy_message = SIZE_MAX;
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


static MmdStatus parse_label(SP *p, size_t line_end, char **out);

static MmdStatus parse_display_name(SP *p, size_t line_end, char **out) {
    return parse_label(p, line_end, out);
}


static size_t br_tag_end(const SP *p, size_t k, size_t end) {
    if (k + 1 >= end || p->s[k] != '<') return 0;
    size_t q = k + 1;
    if (q < end && p->s[q] == '/') q++;
    if (q + 1 >= end) return 0;
    unsigned char c1 = (unsigned char)p->s[q];
    unsigned char c2 = (unsigned char)p->s[q + 1];
    if ((c1 != 'b' && c1 != 'B') || (c2 != 'r' && c2 != 'R')) return 0;
    q += 2;
    while (q < end && (p->s[q] == ' ' || p->s[q] == '\t')) q++;
    if (q < end && p->s[q] == '/') q++;
    while (q < end && (p->s[q] == ' ' || p->s[q] == '\t')) q++;
    if (q < end && p->s[q] == '>') return q + 1;
    return 0;
}

static int decode_entity(const SP *p, size_t pos, size_t end, unsigned int *cp, size_t *consumed) {
    if (pos >= end || p->s[pos] != '#') return 0;
    size_t q = pos + 1;
    if (q < end && p->s[q] >= '0' && p->s[q] <= '9') {
        unsigned long v = 0;
        while (q < end && p->s[q] >= '0' && p->s[q] <= '9') {
            unsigned long d = (unsigned long)(p->s[q] - '0');
            if (v > (0x10FFFFUL - d) / 10UL) return -1;
            v = v * 10UL + d;
            q++;
        }
        if (q >= end || p->s[q] != ';') return -1;
        if (v == 0 || v > 0x10FFFFUL || (v >= 0xD800UL && v <= 0xDFFFUL)) return -1;
        *cp = (unsigned int)v;
        *consumed = q + 1 - pos;
        return 1;
    }
    static const struct { const char *name; unsigned int cp; } ents[] = {
        {"infin", 0x221Eu}, {"lt", 0x3Cu}, {"gt", 0x3Eu}, {"amp", 0x26u}, {"quot", 0x22u}, {"apos", 0x27u}
    };
    for (size_t i = 0; i < sizeof(ents) / sizeof(ents[0]); i++) {
        size_t n = strlen(ents[i].name);
        if (q + n < end && p->s[q + n] == ';' && memcmp(p->s + q, ents[i].name, n) == 0) {
            *cp = ents[i].cp;
            *consumed = 1 + n + 1;
            return 1;
        }
    }
    if (q < end && ((p->s[q] >= 'A' && p->s[q] <= 'Z') || (p->s[q] >= 'a' && p->s[q] <= 'z'))) {
        while (q < end && ((p->s[q] >= 'A' && p->s[q] <= 'Z') || (p->s[q] >= 'a' && p->s[q] <= 'z') || (p->s[q] >= '0' && p->s[q] <= '9'))) q++;
        if (q < end && p->s[q] == ';') return 2;
    }
    return 0;
}

static size_t label_end_at(const SP *p, size_t at, size_t line_end) {
    size_t q = at;
    char quote = 0;
    while (q < line_end) {
        char c = p->s[q];
        if (quote) {
            if (c == quote) quote = 0;
            q++;
            continue;
        }
        if (c == '"') {
            quote = c;
            q++;
            continue;
        }
        if (c == '%' && q + 1 < line_end && p->s[q + 1] == '%') break;
        if (c == '#') {
            unsigned int cp = 0;
            size_t consumed = 0;
            int r = decode_entity(p, q, line_end, &cp, &consumed);
            if (r == 1) { q += consumed; continue; }
            if (r == 2) {
                size_t e = q + 1;
                while (e < line_end && p->s[e] != ';') e++;
                if (e < line_end) { q = e + 1; continue; }
            }
            if (r < 0) { q++; continue; }
        }
        if (c == ';') break;
        q++;
    }
    return q;
}

static MmdStatus normalize_label_text(const SP *p, size_t begin, size_t end, char **out) {
    size_t n = end - begin;
    char *buf = (char *)malloc(n + 1);
    if (!buf) return MMD_NO_MEMORY;
    size_t len = 0;
    for (size_t k = begin; k < end; ) {
        if (p->s[k] == '<') {
            size_t q = br_tag_end(p, k, end);
            if (q) {
                buf[len++] = '\n';
                k = q;
            } else {
                buf[len++] = '<';
                k++;
            }
        } else if (p->s[k] == '#') {
            unsigned int cp = 0;
            size_t consumed = 0;
            int r = decode_entity(p, k, end, &cp, &consumed);
            if (r == 2) { free(buf); return MMD_UNSUPPORTED; }
            if (r < 0) { free(buf); return MMD_SYNTAX; }
            if (r == 0) {
                buf[len++] = p->s[k];
                k++;
            } else {
                if (cp < 0x80u) {
                    buf[len++] = (char)cp;
                } else if (cp < 0x800u) {
                    buf[len++] = (char)(0xC0u | (cp >> 6));
                    buf[len++] = (char)(0x80u | (cp & 0x3Fu));
                } else if (cp < 0x10000u) {
                    buf[len++] = (char)(0xE0u | (cp >> 12));
                    buf[len++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
                    buf[len++] = (char)(0x80u | (cp & 0x3Fu));
                } else if (cp <= 0x10FFFFu) {
                    buf[len++] = (char)(0xF0u | (cp >> 18));
                    buf[len++] = (char)(0x80u | ((cp >> 12) & 0x3Fu));
                    buf[len++] = (char)(0x80u | ((cp >> 6) & 0x3Fu));
                    buf[len++] = (char)(0x80u | (cp & 0x3Fu));
                } else {
                    free(buf);
                    return MMD_SYNTAX;
                }
                k += consumed;
            }
        } else {
            buf[len++] = p->s[k];
            k++;
        }
    }
    buf[len] = '\0';
    *out = buf;
    return MMD_OK;
}

static MmdStatus parse_label(SP *p, size_t line_end, char **out) {
    size_t start = p->pos;
    while (start < line_end && (p->s[start] == ' ' || p->s[start] == '\t')) start++;
    size_t end = label_end_at(p, start, line_end);
    size_t content_begin = start;
    size_t content_end = end;
    int quoted = 0;
    if (content_begin < content_end && p->s[content_begin] == '"') {
        char quote = p->s[content_begin];
        size_t close = content_begin + 1;
        while (close < content_end && p->s[close] != quote) close++;
        if (close < content_end) {
            quoted = 1;
            content_begin++;
            content_end = close;
            p->pos = close + 1;
        } else {
            p->pos = end;
        }
    } else {
        p->pos = end;
    }
    if (!quoted) {
        while (content_begin < content_end && (p->s[content_begin] == ' ' || p->s[content_begin] == '\t')) content_begin++;
        while (content_end > content_begin && (p->s[content_end - 1] == ' ' || p->s[content_end - 1] == '\t')) content_end--;
    }
    if (content_end - content_begin > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, content_begin, content_end, "label too long");
    char *t = NULL;
    MmdStatus st = normalize_label_text(p, content_begin, content_end, &t);
    if (st != MMD_OK) {
        if (t) free(t);
        return fail(p, st, content_begin, content_end, st == MMD_UNSUPPORTED ? "HTML or entity not supported" : "invalid entity");
    }
    *out = t;
    return MMD_OK;
}

static MmdStatus parse_participant_attributes(SP *p, size_t line_end, char **out_alias,
                                              MmdParticipantShape *out_shape,
                                              size_t *out_alias_begin, size_t *out_alias_end) {
    *out_alias = NULL;
    *out_alias_begin = 0;
    *out_alias_end = 0;
    if (p->pos >= line_end || p->s[p->pos] != '@') return MMD_OK;
    p->pos++;
    skip_spaces(p);
    if (p->pos >= line_end || p->s[p->pos] != '{') return fail(p, MMD_SYNTAX, p->pos, line_end, "expected { after @");
    p->pos++;
    for (;;) {
        skip_spaces(p);
        if (p->pos >= line_end) return fail(p, MMD_SYNTAX, p->pos, line_end, "unterminated participant attributes");
        if (p->s[p->pos] == '}') { p->pos++; break; }
        if (p->s[p->pos] != '"') return fail(p, MMD_SYNTAX, p->pos, line_end, "expected quoted attribute key");
        size_t key_begin = p->pos;
        p->pos++;
        while (p->pos < line_end && p->s[p->pos] != '"') p->pos++;
        if (p->pos >= line_end) return fail(p, MMD_SYNTAX, key_begin, line_end, "unterminated attribute key");
        size_t key_end = p->pos + 1;
        p->pos = key_end;
        skip_spaces(p);
        if (p->pos >= line_end || p->s[p->pos] != ':') return fail(p, MMD_SYNTAX, key_begin, line_end, "expected : in participant attributes");
        p->pos++;
        skip_spaces(p);
        if (p->pos >= line_end || p->s[p->pos] != '"') return fail(p, MMD_SYNTAX, p->pos, line_end, "expected quoted attribute value");
        size_t val_begin = p->pos;
        p->pos++;
        while (p->pos < line_end && p->s[p->pos] != '"') p->pos++;
        if (p->pos >= line_end) return fail(p, MMD_SYNTAX, val_begin, line_end, "unterminated attribute value");
        size_t val_end = p->pos + 1;
        p->pos = val_end;
        size_t vlen = val_end - val_begin - 2;
        if (vlen > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, val_begin, val_end, "attribute value too long");
        if (key_end - key_begin == 6 && memcmp(p->s + key_begin + 1, "type", 4) == 0) {
            const char *v = p->s + val_begin + 1;
            if (vlen == 5 && memcmp(v, "actor", 5) == 0) *out_shape = MMD_PARTICIPANT_SHAPE_ACTOR;
            else if (vlen == 8 && memcmp(v, "boundary", 8) == 0) *out_shape = MMD_PARTICIPANT_SHAPE_BOUNDARY;
            else if (vlen == 7 && memcmp(v, "control", 7) == 0) *out_shape = MMD_PARTICIPANT_SHAPE_CONTROL;
            else if (vlen == 6 && memcmp(v, "entity", 6) == 0) *out_shape = MMD_PARTICIPANT_SHAPE_ENTITY;
            else if (vlen == 8 && memcmp(v, "database", 8) == 0) *out_shape = MMD_PARTICIPANT_SHAPE_DATABASE;
            else if (vlen == 11 && memcmp(v, "collections", 11) == 0) *out_shape = MMD_PARTICIPANT_SHAPE_COLLECTIONS;
            else if (vlen == 5 && memcmp(v, "queue", 5) == 0) *out_shape = MMD_PARTICIPANT_SHAPE_QUEUE;
            else if (vlen == 7 && memcmp(v, "default", 7) == 0) *out_shape = MMD_PARTICIPANT_SHAPE_DEFAULT;
            else return fail(p, MMD_SYNTAX, val_begin, val_end, "unknown participant type");
        } else if (key_end - key_begin == 7 && memcmp(p->s + key_begin + 1, "alias", 5) == 0) {
            if (*out_alias) free(*out_alias);
            *out_alias = copy_span(p->s, val_begin + 1, val_end - 1);
            if (!*out_alias) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
            *out_alias_begin = val_begin;
            *out_alias_end = val_end;
        }
        skip_spaces(p);
        if (p->pos < line_end && p->s[p->pos] == ',') { p->pos++; continue; }
        if (p->pos < line_end && p->s[p->pos] == '}') { p->pos++; break; }
        return fail(p, MMD_SYNTAX, p->pos, line_end, "bad participant attributes");
    }
    return MMD_OK;
}

static MmdStatus parse_participant_declaration(SP *p) {
    size_t line_start = p->pos;
    size_t line_end = line_end_at(p, p->pos);
    MmdParticipantKind kind = MMD_PARTICIPANT_PARTICIPANT;
    MmdParticipantShape shape = MMD_PARTICIPANT_SHAPE_DEFAULT;
    if (keyword_at(p, "participant")) {
        p->pos += 11;
    } else if (keyword_at(p, "actor")) {
        p->pos += 5;
        kind = MMD_PARTICIPANT_ACTOR;
        shape = MMD_PARTICIPANT_SHAPE_ACTOR;
    } else {
        return fail(p, MMD_SYNTAX, line_start, line_end, "expected participant or actor");
    }
    skip_spaces(p);
    size_t id_begin = 0, id_end = 0;
    MmdStatus st = parse_id(p, &id_begin, &id_end);
    if (st != MMD_OK) return st;
    char *alias = NULL;
    size_t alias_begin = 0, alias_end = 0;
    st = parse_participant_attributes(p, line_end, &alias, &shape, &alias_begin, &alias_end);
    if (st != MMD_OK) {
        if (alias) free(alias);
        return st;
    }
    skip_spaces(p);
    char *display = NULL;
    size_t display_begin = 0, display_end = 0;
    int has_semicolon = 0;
    if (p->pos < line_end) {
        if (p->s[p->pos] == ';') {
            has_semicolon = 1;
        } else if (keyword_at(p, "as")) {
            p->pos += 2;
            skip_spaces(p);
            display_begin = p->pos;
            size_t stmt_end = label_end_at(p, p->pos, line_end);
            st = parse_display_name(p, stmt_end, &display);
            if (st != MMD_OK) {
                if (alias) free(alias);
                return st;
            }
            display_end = p->pos;
            skip_spaces(p);
            if (p->pos < stmt_end) {
                if (display) free(display);
                if (alias) free(alias);
                return fail(p, MMD_SYNTAX, p->pos, stmt_end, "trailing participant declaration");
            }
        } else {
            if (alias) free(alias);
            return fail(p, MMD_SYNTAX, p->pos, line_end, "trailing participant declaration");
        }
    }
    size_t idx = 0;
    st = add_participant(p, id_begin, id_end, kind, id_begin, id_end, &idx);
    if (st != MMD_OK) {
        if (display) free(display);
        if (alias) free(alias);
        return st;
    }
    if (p->current_box != SIZE_MAX) {
        if (p->participants[idx].box != SIZE_MAX && p->participants[idx].box != p->current_box) {
            if (display) free(display);
            if (alias) free(alias);
            return fail(p, MMD_SYNTAX, line_start, line_end, "participant in multiple boxes");
        }
        p->participants[idx].box = p->current_box;
    }
    p->participants[idx].kind = kind;
    if (shape != MMD_PARTICIPANT_SHAPE_DEFAULT || p->participants[idx].shape == MMD_PARTICIPANT_SHAPE_DEFAULT) {
        p->participants[idx].shape = shape;
    }
    p->participants[idx].declaration_span.begin = line_start;
    p->participants[idx].declaration_span.end = line_end;
    if (display) {
        free((void *)p->participants[idx].display_name);
        p->participants[idx].display_name = display;
        p->participants[idx].display_name_span.begin = display_begin;
        p->participants[idx].display_name_span.end = display_end;
        if (alias) free(alias);
    } else if (alias) {
        free((void *)p->participants[idx].display_name);
        p->participants[idx].display_name = alias;
        p->participants[idx].display_name_span.begin = alias_begin;
        p->participants[idx].display_name_span.end = alias_end;
    }
    if (has_semicolon) {
        p->pos++;
        skip_spaces(p);
        if (p->pos < line_end) {
            return parse_participant_declaration(p);
        }
    }
    p->pos = line_end;
    return MMD_OK;
}

static MmdStatus parse_block_start(SP *p, MmdSequenceBlockKind kind) {
    size_t line_start = p->pos; size_t line_end = line_end_at(p, p->pos);
    if (p->depth >= MMD_MAX_NESTING_DEPTH) return fail(p, MMD_LIMIT, line_start, line_end, "nesting too deep");
    if (kind == MMD_SEQUENCE_BLOCK_ALT || kind == MMD_SEQUENCE_BLOCK_OPT || kind == MMD_SEQUENCE_BLOCK_PAR) p->pos += 3;
    else if (kind == MMD_SEQUENCE_BLOCK_LOOP || kind == MMD_SEQUENCE_BLOCK_RECT) p->pos += 4;
    else if (kind == MMD_SEQUENCE_BLOCK_BREAK) p->pos += 5;
    else if (kind == MMD_SEQUENCE_BLOCK_CRITICAL) p->pos += 8;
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
    size_t line_start = p->pos; size_t line_end = line_end_at(p, p->pos);
    MmdSequenceBlockKind block = MMD_SEQUENCE_BLOCK_NONE;
    if (keyword_at(p, "else")) {
        if (p->depth == 0 || p->stack[p->depth - 1].kind != MMD_SEQUENCE_BLOCK_ALT) return fail(p, MMD_SYNTAX, line_start, line_end, "else without alt");
        p->pos += 4; block = MMD_SEQUENCE_BLOCK_ALT;
    } else if (keyword_at(p, "and")) {
        if (p->depth == 0 || p->stack[p->depth - 1].kind != MMD_SEQUENCE_BLOCK_PAR) return fail(p, MMD_SYNTAX, line_start, line_end, "and without par");
        p->pos += 3; block = MMD_SEQUENCE_BLOCK_PAR;
    } else if (keyword_at(p, "option")) {
        if (p->depth == 0 || p->stack[p->depth - 1].kind != MMD_SEQUENCE_BLOCK_CRITICAL) return fail(p, MMD_SYNTAX, line_start, line_end, "option without critical");
        p->pos += 6; block = MMD_SEQUENCE_BLOCK_CRITICAL;
    } else return fail(p, MMD_SYNTAX, line_start, line_end, "expected branch");
    skip_spaces(p);
    size_t stmt_end = line_end;
    if (stmt_end > p->pos && p->s[stmt_end - 1] == ';') stmt_end--;
    char *label = NULL;
    if (p->pos < stmt_end) {
        MmdStatus st = parse_label(p, stmt_end, &label);
        if (st != MMD_OK) return st;
        if (label && label[0] == '\0') { free(label); label = NULL; }
    }
    size_t start_idx = p->stack[p->depth - 1].event_index; size_t idx = 0;
    MmdStatus st = add_event(p, MMD_SEQUENCE_ELSE, block, MMD_SEQUENCE_ARROW_NONE, SIZE_MAX, SIZE_MAX, label, line_start, line_end, start_idx, SIZE_MAX, &idx);
    if (st != MMD_OK) { if (label) free(label); return st; }
    p->pos = line_end;
    return MMD_OK;
}

static MmdStatus parse_end(SP *p) {
    size_t line_start = p->pos; size_t line_end = line_end_at(p, p->pos);
    if (p->current_box != SIZE_MAX && p->depth == 0) {
        p->pos += 3; skip_spaces(p);
        if (p->pos < line_end) {
            if (p->s[p->pos] == ';') p->pos++;
            skip_spaces(p);
            if (p->pos < line_end) return fail(p, MMD_SYNTAX, p->pos, line_end, "trailing end");
        }
        p->current_box = SIZE_MAX;
        p->pos = line_end;
        return MMD_OK;
    }
    if (p->depth == 0) return fail(p, MMD_SYNTAX, line_start, line_end, "end without block");
    p->pos += 3; skip_spaces(p);
    if (p->pos < line_end) {
        if (p->s[p->pos] == ';') p->pos++;
        skip_spaces(p);
        if (p->pos < line_end) return fail(p, MMD_SYNTAX, p->pos, line_end, "trailing end");
    }
    p->depth--; size_t start_idx = p->stack[p->depth].event_index; MmdSequenceBlockKind kind = p->stack[p->depth].kind; size_t idx = 0;
    MmdStatus st = add_event(p, MMD_SEQUENCE_BLOCK_END, kind, MMD_SEQUENCE_ARROW_NONE, SIZE_MAX, SIZE_MAX, NULL, line_start, line_end, start_idx, SIZE_MAX, &idx);
    if (st != MMD_OK) return st;
    p->events[start_idx].matching_end = idx;
    for (size_t i = start_idx + 1; i < idx; i++) {
        if (p->events[i].kind == MMD_SEQUENCE_ELSE && p->events[i].matching_start == start_idx) p->events[i].matching_end = idx;
    }
    p->pos = line_end; return MMD_OK; }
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
    for (size_t i = 0; i < p->box_count; i++) {
        if (p->boxes[i].color) free((void *)p->boxes[i].color);
        if (p->boxes[i].title) free((void *)p->boxes[i].title);
    }
    free((void *)p->boxes);
    for (size_t i = 0; i < p->note_count; i++) {
        if (p->notes[i].label) free((void *)p->notes[i].label);
    }
    free((void *)p->notes);
    for (size_t i = 0; i < p->link_count; i++) {
        if (p->links[i].display_name) free((void *)p->links[i].display_name);
        if (p->links[i].url) free((void *)p->links[i].url);
    }
    free((void *)p->links);
    for (size_t i = 0; i < p->pending_link_count; i++) {
        if (p->pending_links[i].target_id) free((void *)p->pending_links[i].target_id);
    }
    free((void *)p->pending_links);
    p->pending_links = NULL;
    p->pending_link_count = 0;
    p->pending_link_cap = 0;
    free((void *)p->autonumbers);
}

static int parse_sequence_arrow_token(const char *s, size_t pos, size_t len,
                                      MmdSequenceArrowKind *arrow,
                                      MmdSequenceLineStyle *line,
                                      MmdSequenceMarker *start,
                                      MmdSequenceMarker *end,
                                      size_t *consumed) {
    static const struct {
        const char *lit;
        MmdSequenceArrowKind arrow;
        MmdSequenceLineStyle line;
        MmdSequenceMarker start;
        MmdSequenceMarker end;
    } toks[] = {
        {"<<-->>", MMD_SEQUENCE_ARROW_NONE, MMD_SEQUENCE_LINE_DASHED, MMD_SEQUENCE_MARKER_ARROW, MMD_SEQUENCE_MARKER_ARROW},
        {"<<->>", MMD_SEQUENCE_ARROW_NONE, MMD_SEQUENCE_LINE_SOLID, MMD_SEQUENCE_MARKER_ARROW, MMD_SEQUENCE_MARKER_ARROW},
        {"-->>", MMD_SEQUENCE_ARROW_DASHED, MMD_SEQUENCE_LINE_DASHED, MMD_SEQUENCE_MARKER_NONE, MMD_SEQUENCE_MARKER_ARROW},
        {"->>", MMD_SEQUENCE_ARROW_SOLID, MMD_SEQUENCE_LINE_SOLID, MMD_SEQUENCE_MARKER_NONE, MMD_SEQUENCE_MARKER_ARROW},
        {"-->", MMD_SEQUENCE_ARROW_NONE, MMD_SEQUENCE_LINE_DASHED, MMD_SEQUENCE_MARKER_NONE, MMD_SEQUENCE_MARKER_NONE},
        {"--x", MMD_SEQUENCE_ARROW_NONE, MMD_SEQUENCE_LINE_DASHED, MMD_SEQUENCE_MARKER_NONE, MMD_SEQUENCE_MARKER_CROSS},
        {"--)", MMD_SEQUENCE_ARROW_NONE, MMD_SEQUENCE_LINE_DASHED, MMD_SEQUENCE_MARKER_NONE, MMD_SEQUENCE_MARKER_OPEN},
        {"->", MMD_SEQUENCE_ARROW_NONE, MMD_SEQUENCE_LINE_SOLID, MMD_SEQUENCE_MARKER_NONE, MMD_SEQUENCE_MARKER_NONE},
        {"-x", MMD_SEQUENCE_ARROW_NONE, MMD_SEQUENCE_LINE_SOLID, MMD_SEQUENCE_MARKER_NONE, MMD_SEQUENCE_MARKER_CROSS},
        {"-)", MMD_SEQUENCE_ARROW_NONE, MMD_SEQUENCE_LINE_SOLID, MMD_SEQUENCE_MARKER_NONE, MMD_SEQUENCE_MARKER_OPEN}
    };
    for (size_t i = 0; i < sizeof(toks) / sizeof(toks[0]); i++) {
        size_t n = strlen(toks[i].lit);
        if (pos + n <= len && memcmp(s + pos, toks[i].lit, n) == 0) {
            *arrow = toks[i].arrow;
            *line = toks[i].line;
            *start = toks[i].start;
            *end = toks[i].end;
            *consumed = n;
            return 1;
        }
    }
    return 0;
}

static int parse_sequence_contact(const SP *p, size_t *pos, size_t line_end,
                                  MmdSequenceContact value, MmdSequenceContact *out) {
    if (*pos >= line_end || p->s[*pos] != '(') return 0;
    size_t q = *pos + 1;
    int depth = 1;
    while (q < line_end && depth > 0) {
        if (p->s[q] == '(') depth++;
        else if (p->s[q] == ')') depth--;
        q++;
    }
    if (depth != 0) return -1;
    *out = value;
    *pos = q;
    return 1;
}

static MmdStatus parse_message(SP *p) {
    size_t line_start = p->pos;
    size_t line_end = line_end_at(p, p->pos);
    size_t from_begin = 0, from_end = 0, to_begin = 0, to_end = 0;
    MmdStatus st = parse_id(p, &from_begin, &from_end);
    if (st != MMD_OK) return st;
    skip_spaces(p);
    MmdSequenceContact left_contact = MMD_SEQUENCE_CONTACT_NONE;
    MmdSequenceContact right_contact = MMD_SEQUENCE_CONTACT_NONE;
    if (parse_sequence_contact(p, &p->pos, line_end, MMD_SEQUENCE_CONTACT_LEFT, &left_contact) < 0) {
        return fail(p, MMD_SYNTAX, p->pos, line_end, "unbalanced contact");
    }
    skip_spaces(p);
    MmdSequenceArrowKind arrow = MMD_SEQUENCE_ARROW_NONE;
    MmdSequenceLineStyle line_style = MMD_SEQUENCE_LINE_SOLID;
    MmdSequenceMarker start_marker = MMD_SEQUENCE_MARKER_NONE;
    MmdSequenceMarker end_marker = MMD_SEQUENCE_MARKER_NONE;
    size_t operator_begin = p->pos;
    size_t operator_len = 0;
    if (!parse_sequence_arrow_token(p->s, p->pos, line_end, &arrow, &line_style, &start_marker, &end_marker, &operator_len)) {
        return fail(p, MMD_SYNTAX, p->pos, line_end, "expected arrow");
    }
    size_t operator_end = p->pos + operator_len;
    p->pos = operator_end;
    skip_spaces(p);
    int activation = 0;
    if (p->pos < line_end && (p->s[p->pos] == '+' || p->s[p->pos] == '-')) {
        activation = (p->s[p->pos] == '+') ? 1 : -1;
        p->pos++;
        skip_spaces(p);
    }
    if (parse_sequence_contact(p, &p->pos, line_end, MMD_SEQUENCE_CONTACT_RIGHT, &right_contact) < 0) {
        return fail(p, MMD_SYNTAX, p->pos, line_end, "unbalanced contact");
    }
    skip_spaces(p);
    if (activation == 0 && p->pos < line_end && (p->s[p->pos] == '+' || p->s[p->pos] == '-')) {
        activation = (p->s[p->pos] == '+') ? 1 : -1;
        p->pos++;
        skip_spaces(p);
    }
    st = parse_id(p, &to_begin, &to_end);
    if (st != MMD_OK) return st;
    skip_spaces(p);
    char *label = NULL;
    if (p->pos >= line_end) return fail(p, MMD_SYNTAX, p->pos, line_end, "expected colon");
    if (p->s[p->pos] != ':') return fail(p, MMD_SYNTAX, p->pos, line_end, "expected colon");
    p->pos++;
    size_t label_begin = p->pos;
    while (label_begin < line_end && (p->s[label_begin] == ' ' || p->s[label_begin] == '\t')) label_begin++;
    st = parse_label(p, line_end, &label);
    if (st != MMD_OK) return st;
    size_t label_end = p->pos;
    size_t from_idx = 0, to_idx = 0;
    st = add_participant(p, from_begin, from_end, MMD_PARTICIPANT_PARTICIPANT, from_begin, from_end, &from_idx);
    if (st != MMD_OK) { if (label) free(label); return st; }
    st = add_participant(p, to_begin, to_end, MMD_PARTICIPANT_PARTICIPANT, to_begin, to_end, &to_idx);
    if (st != MMD_OK) { if (label) free(label); return st; }
    size_t event_idx = 0;
    st = add_event(p, MMD_SEQUENCE_MESSAGE, MMD_SEQUENCE_BLOCK_NONE, arrow, from_idx, to_idx, label, line_start, label_end, SIZE_MAX, SIZE_MAX, &event_idx);
    if (st != MMD_OK) { if (label) free(label); return st; }
    p->events[event_idx].line_style = line_style;
    p->events[event_idx].start_marker = start_marker;
    p->events[event_idx].end_marker = end_marker;
    p->events[event_idx].left_contact = left_contact;
    p->events[event_idx].right_contact = right_contact;
    p->events[event_idx].operator_span.begin = operator_begin;
    p->events[event_idx].operator_span.end = operator_end;
    p->events[event_idx].label_span.begin = label_begin;
    p->events[event_idx].label_span.end = label_end;
    if (activation) {
        size_t act_idx = 0;
        size_t act_participant = (activation > 0) ? to_idx : from_idx;
        if (activation < 0) {
            int active = 0;
            for (size_t i = 0; i < p->event_count; i++) {
                if (p->events[i].kind == MMD_SEQUENCE_ACTIVATION_START && p->events[i].from == act_participant) active++;
                else if (p->events[i].kind == MMD_SEQUENCE_ACTIVATION_END && p->events[i].from == act_participant) active--;
            }
            if (active <= 0) {
                free((void *)p->events[event_idx].label);
                p->event_count--;
                return fail(p, MMD_SYNTAX, line_start, label_end, "deactivate without activate");
            }
        }
        st = add_event(p, (activation > 0) ? MMD_SEQUENCE_ACTIVATION_START : MMD_SEQUENCE_ACTIVATION_END,
                       MMD_SEQUENCE_BLOCK_NONE, MMD_SEQUENCE_ARROW_NONE, act_participant, SIZE_MAX,
                       NULL, line_start, label_end, SIZE_MAX, SIZE_MAX, &act_idx);
        if (st != MMD_OK) {
            free((void *)p->events[event_idx].label);
            p->event_count--;
            return st;
        }
    }
    p->pos = label_end;
    return MMD_OK;
}
static MmdStatus parse_box(SP *p) {
    size_t ls = p->pos, le = line_end_at(p, p->pos);
    if (p->current_box != SIZE_MAX) return fail(p, MMD_SYNTAX, ls, le, "nested box");
    p->pos += 3; skip_spaces(p);
    char *c = NULL, *t = NULL;
    if (p->pos < le && starts_with_at(p, p->pos, "rgba(")) {
        size_t b = p->pos;
        while (p->pos < le && p->s[p->pos] != ')') p->pos++;
        if (p->pos >= le) return fail(p, MMD_SYNTAX, p->pos, le, "unterminated rgba");
        p->pos++;
        c = copy_span(p->s, b, p->pos);
        if (!c) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        skip_spaces(p);
    }
    if (p->pos < le) {
        MmdStatus st = parse_label(p, le, &t);
        if (st != MMD_OK) { free(c); return st; }
    }
    size_t ix = 0;
    MmdStatus st = add_box(p, c, t, ls, le, &ix);
    if (st != MMD_OK) return st;
    p->current_box = ix;
    p->pos = le;
    return MMD_OK;
}

static MmdStatus parse_note(SP *p) {
    size_t ls = p->pos, le = line_end_at(p, p->pos);
    p->pos += 4; skip_spaces(p);
    if (p->pos >= le) return fail(p, MMD_SYNTAX, p->pos, le, "expected note position");
    MmdSequenceNotePosition np;
    int need_of = 0;
    if (keyword_at(p, "left")) { np = MMD_SEQUENCE_NOTE_LEFT; p->pos += 4; need_of = 1; }
    else if (keyword_at(p, "right")) { np = MMD_SEQUENCE_NOTE_RIGHT; p->pos += 5; need_of = 1; }
    else if (keyword_at(p, "over")) { np = MMD_SEQUENCE_NOTE_OVER; p->pos += 4; }
    else return fail(p, MMD_SYNTAX, p->pos, le, "expected note position");
    skip_spaces(p);
    if (need_of) {
        if (!keyword_at(p, "of")) return fail(p, MMD_SYNTAX, p->pos, le, "expected of");
        p->pos += 2; skip_spaces(p);
    }
    size_t b1 = 0, e1 = 0, b2 = 0, e2 = 0;
    MmdStatus st = parse_id(p, &b1, &e1);
    if (st != MMD_OK) return st;
    if (np == MMD_SEQUENCE_NOTE_OVER) {
        skip_spaces(p);
        if (p->pos < le && p->s[p->pos] == ',') {
            p->pos++; skip_spaces(p);
            st = parse_id(p, &b2, &e2);
            if (st != MMD_OK) return st;
        }
    }
    skip_spaces(p);
    if (p->pos >= le || p->s[p->pos] != ':') return fail(p, MMD_SYNTAX, p->pos, le, "expected colon");
    p->pos++;
    size_t lb = p->pos;
    while (lb < le && (p->s[lb] == ' ' || p->s[lb] == 9)) lb++;
    p->pos = lb;
    char *label = NULL;
    st = parse_label(p, le, &label);
    if (st != MMD_OK) return st;
    size_t lend = p->pos;
    size_t i1 = 0;
    if (!find_participant(p, p->s + b1, e1 - b1, &i1)) {
        st = add_participant(p, b1, e1, MMD_PARTICIPANT_PARTICIPANT, b1, e1, &i1);
        if (st != MMD_OK) { free(label); return st; }
    }
    size_t i2 = SIZE_MAX;
    if (np == MMD_SEQUENCE_NOTE_OVER && e2) {
        if (!find_participant(p, p->s + b2, e2 - b2, &i2)) {
            st = add_participant(p, b2, e2, MMD_PARTICIPANT_PARTICIPANT, b2, e2, &i2);
            if (st != MMD_OK) { free(label); return st; }
        }
    }
    size_t nix = 0;
    st = add_note(p, np, i1, i2, label, lb, lend, ls, le, &nix);
    if (st != MMD_OK) return st;
    size_t eix = 0;
    st = add_event(p, MMD_SEQUENCE_NOTE, MMD_SEQUENCE_BLOCK_NONE, MMD_SEQUENCE_ARROW_NONE, SIZE_MAX, SIZE_MAX, NULL, ls, le, SIZE_MAX, SIZE_MAX, &eix);
    if (st != MMD_OK) return st;
    p->events[eix].aux_index = nix;
    p->pos = le;
    return MMD_OK;
}

static int ci_char(unsigned char c) {
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

static int keyword_at_ci(const SP *p, const char *lit) {
    size_t n = strlen(lit);
    if (p->pos + n > p->len) return 0;
    for (size_t i = 0; i < n; i++) {
        if (ci_char((unsigned char)p->s[p->pos + i]) != ci_char((unsigned char)lit[i])) return 0;
    }
    size_t after = p->pos + n;
    if (after >= p->len) return 1;
    return !is_id_char((unsigned char)p->s[after]);
}

static MmdStatus parse_activation(SP *p, int start) {
    size_t ls = p->pos, le = line_end_at(p, p->pos);
    p->pos += start ? 8 : 10; skip_spaces(p);
    size_t b = 0, e = 0, idx = 0;
    MmdStatus st = parse_id(p, &b, &e); if (st != MMD_OK) return st;
    if (!find_participant(p, p->s + b, e - b, &idx)) return fail(p, MMD_SYNTAX, b, e, "unknown participant");
    if (p->participants[idx].destroy_message != SIZE_MAX) return fail(p, MMD_SYNTAX, ls, le, "deactivated after destroy");
    if (!start) {
        int active = 0;
        for (size_t i = 0; i < p->event_count; i++) {
            if (p->events[i].kind == MMD_SEQUENCE_ACTIVATION_START && p->events[i].from == idx) active++;
            else if (p->events[i].kind == MMD_SEQUENCE_ACTIVATION_END && p->events[i].from == idx) active--;
        }
        if (active <= 0) return fail(p, MMD_SYNTAX, ls, le, "deactivate without activate");
    }
    size_t ev = 0; st = add_event(p, start ? MMD_SEQUENCE_ACTIVATION_START : MMD_SEQUENCE_ACTIVATION_END, MMD_SEQUENCE_BLOCK_NONE, MMD_SEQUENCE_ARROW_NONE, idx, SIZE_MAX, NULL, ls, le, SIZE_MAX, SIZE_MAX, &ev); if (st != MMD_OK) return st;
    p->pos = le; return MMD_OK;
}

static MmdStatus parse_create(SP *p) {
    size_t ls = p->pos, le = line_end_at(p, p->pos);
    p->pos += 6; skip_spaces(p);
    MmdParticipantKind kind = MMD_PARTICIPANT_PARTICIPANT;
    if (keyword_at_ci(p, "participant")) { p->pos += 11; }
    else if (keyword_at_ci(p, "actor")) { p->pos += 5; kind = MMD_PARTICIPANT_ACTOR; }
    else return fail(p, MMD_SYNTAX, p->pos, le, "expected participant or actor");
    skip_spaces(p);
    size_t b = 0, e = 0, idx = 0;
    MmdStatus st = parse_id(p, &b, &e); if (st != MMD_OK) return st;
    if (find_participant(p, p->s + b, e - b, &idx)) {
        if (p->participants[idx].create_message != SIZE_MAX || p->participants[idx].destroy_message != SIZE_MAX) return fail(p, MMD_SYNTAX, ls, le, "participant already created or destroyed");
    } else {
        st = add_participant(p, b, e, kind, b, e, &idx); if (st != MMD_OK) return st;
    }
    p->participants[idx].kind = kind;
    if (kind == MMD_PARTICIPANT_ACTOR) p->participants[idx].shape = MMD_PARTICIPANT_SHAPE_ACTOR;
    skip_spaces(p);
    if (keyword_at_ci(p, "as")) { p->pos += 2; skip_spaces(p); char *dn = NULL; size_t db = p->pos; st = parse_label(p, le, &dn); if (st != MMD_OK) return st; size_t de = p->pos; if (p->participants[idx].display_name) free((void *)p->participants[idx].display_name); p->participants[idx].display_name = dn; p->participants[idx].display_name_span.begin = db; p->participants[idx].display_name_span.end = de; }
    size_t ev = 0; st = add_event(p, MMD_SEQUENCE_CREATE, MMD_SEQUENCE_BLOCK_NONE, MMD_SEQUENCE_ARROW_NONE, SIZE_MAX, idx, NULL, ls, le, SIZE_MAX, SIZE_MAX, &ev); if (st != MMD_OK) return st;
    p->participants[idx].create_message = ev; p->pos = le; return MMD_OK;
}

static MmdStatus parse_destroy(SP *p) {
    size_t ls = p->pos, le = line_end_at(p, p->pos);
    p->pos += 7; skip_spaces(p);
    size_t b = 0, e = 0, idx = 0;
    MmdStatus st = parse_id(p, &b, &e); if (st != MMD_OK) return st;
    if (!find_participant(p, p->s + b, e - b, &idx)) return fail(p, MMD_SYNTAX, b, e, "unknown participant");
    if (p->participants[idx].destroy_message != SIZE_MAX) return fail(p, MMD_SYNTAX, ls, le, "already destroyed");
    size_t ev = 0; st = add_event(p, MMD_SEQUENCE_DESTROY, MMD_SEQUENCE_BLOCK_NONE, MMD_SEQUENCE_ARROW_NONE, idx, SIZE_MAX, NULL, ls, le, SIZE_MAX, SIZE_MAX, &ev); if (st != MMD_OK) return st;
    p->participants[idx].destroy_message = ev; p->pos = le; return MMD_OK;
}

static MmdStatus parse_autonumber(SP *p) {
    size_t ls = p->pos, le = line_end_at(p, p->pos);
    p->pos += 10; skip_spaces(p);
    int enabled = 1;
    if (keyword_at_ci(p, "off")) { p->pos += 3; enabled = 0; skip_spaces(p); }
    if (p->pos < le) return fail(p, MMD_UNSUPPORTED, p->pos, le, "unsupported autonumber arguments");
    size_t aux = 0; MmdStatus st = add_autonumber(p, enabled, 0, ls, le, &aux); if (st != MMD_OK) return st;
    size_t ev = 0; st = add_event(p, MMD_SEQUENCE_AUTONUMBER, MMD_SEQUENCE_BLOCK_NONE, MMD_SEQUENCE_ARROW_NONE, SIZE_MAX, SIZE_MAX, NULL, ls, le, SIZE_MAX, SIZE_MAX, &ev); if (st != MMD_OK) return st;
    p->events[ev].aux_index = aux; p->pos = le; return MMD_OK;
}

static int ensure_pending_link_cap(SP *p) {
    if (p->pending_link_count < p->pending_link_cap) return 0;
    if (p->pending_link_count >= MMD_MAX_SEQUENCE_EVENTS) return 1;
    size_t cap = p->pending_link_cap ? p->pending_link_cap * 2 : 8;
    if (cap > MMD_MAX_SEQUENCE_EVENTS) cap = MMD_MAX_SEQUENCE_EVENTS;
    SLinkPending *np = (SLinkPending *)realloc(p->pending_links, cap * sizeof(SLinkPending));
    if (!np) return 2;
    p->pending_links = np;
    p->pending_link_cap = cap;
    return 0;
}

static MmdStatus add_pending_link(SP *p, char *target_id, size_t event_index, size_t begin, size_t end) {
    int ec = ensure_pending_link_cap(p);
    if (ec == 1) {
        if (target_id) free(target_id);
        return fail(p, MMD_LIMIT, begin, end, "too many pending links");
    }
    if (ec == 2) {
        if (target_id) free(target_id);
        return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    }
    size_t idx = p->pending_link_count++;
    p->pending_links[idx].target_id = target_id;
    p->pending_links[idx].event_index = event_index;
    p->pending_links[idx].begin = begin;
    p->pending_links[idx].end = end;
    return MMD_OK;
}

static MmdStatus parse_link(SP *p) {
    size_t ls = p->pos, le = line_end_at(p, p->pos);
    int is_links = 0;
    if (keyword_at_ci(p, "links")) { p->pos += 5; is_links = 1; }
    else { p->pos += 4; }
    skip_spaces(p);
    size_t b = 0, e = 0;
    MmdStatus st = parse_id(p, &b, &e); if (st != MMD_OK) return st;
    skip_spaces(p);
    if (p->pos >= le || p->s[p->pos] != ':') return fail(p, MMD_SYNTAX, p->pos, le, "expected colon");
    p->pos++;
    skip_spaces(p);
    if (is_links) {
        if (p->pos >= le || p->s[p->pos] != '{') return fail(p, MMD_SYNTAX, p->pos, le, "expected { in links");
        p->pos++;
        for (;;) {
            skip_spaces(p);
            if (p->pos >= le) return fail(p, MMD_SYNTAX, p->pos, le, "unterminated links");
            if (p->s[p->pos] == '}') { p->pos++; break; }
            if (p->s[p->pos] != '"') return fail(p, MMD_SYNTAX, p->pos, le, "expected quoted link key");
            size_t kb = p->pos + 1;
            p->pos++;
            while (p->pos < le && p->s[p->pos] != '"') {
                if (p->s[p->pos] == '\\' && p->pos + 1 < le) p->pos += 2; else p->pos++;
            }
            if (p->pos >= le) return fail(p, MMD_SYNTAX, p->pos, le, "unterminated link key");
            size_t ke = p->pos; p->pos++;
            skip_spaces(p);
            if (p->pos >= le || p->s[p->pos] != ':') return fail(p, MMD_SYNTAX, p->pos, le, "expected : in links");
            p->pos++; skip_spaces(p);
            if (p->pos >= le || p->s[p->pos] != '"') return fail(p, MMD_SYNTAX, p->pos, le, "expected quoted link value");
            size_t vb = p->pos + 1;
            p->pos++;
            while (p->pos < le && p->s[p->pos] != '"') {
                if (p->s[p->pos] == '\\' && p->pos + 1 < le) p->pos += 2; else p->pos++;
            }
            if (p->pos >= le) return fail(p, MMD_SYNTAX, p->pos, le, "unterminated link value");
            size_t ve = p->pos; p->pos++;
            char *dn = copy_span(p->s, kb, ke); char *url = copy_span(p->s, vb, ve);
            if (!dn || !url) { if (dn) free(dn); if (url) free(url); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
            size_t aux = 0; st = add_link(p, dn, url, ls, le, &aux); if (st != MMD_OK) return st;
            size_t ev = 0; st = add_event(p, MMD_SEQUENCE_LINK, MMD_SEQUENCE_BLOCK_NONE, MMD_SEQUENCE_ARROW_NONE, SIZE_MAX, SIZE_MAX, NULL, ls, le, SIZE_MAX, SIZE_MAX, &ev); if (st != MMD_OK) return st;
            p->events[ev].aux_index = aux;
            char *tid = copy_span(p->s, b, e);
            if (!tid) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
            st = add_pending_link(p, tid, ev, b, e); if (st != MMD_OK) return st;
            skip_spaces(p);
            if (p->pos < le && p->s[p->pos] == ',') { p->pos++; continue; }
        }
        p->pos = le; return MMD_OK;
    }
    size_t at = p->pos; while (at < le && p->s[at] != '@') at++;
    if (at >= le) return fail(p, MMD_SYNTAX, p->pos, le, "expected @ in link");
    size_t db = p->pos, de = at, ub = at + 1, ue = le;
    while (db < de && (p->s[db] == ' ' || p->s[db] == '\t')) db++;
    while (de > db && (p->s[de - 1] == ' ' || p->s[de - 1] == '\t')) de--;
    while (ub < ue && (p->s[ub] == ' ' || p->s[ub] == '\t')) ub++;
    while (ue > ub && (p->s[ue - 1] == ' ' || p->s[ue - 1] == '\t')) ue--;
    char *dn = copy_span(p->s, db, de); char *url = copy_span(p->s, ub, ue);
    if (!dn || !url) { if (dn) free(dn); if (url) free(url); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    size_t aux = 0; st = add_link(p, dn, url, ls, le, &aux); if (st != MMD_OK) return st;
    size_t ev = 0; st = add_event(p, MMD_SEQUENCE_LINK, MMD_SEQUENCE_BLOCK_NONE, MMD_SEQUENCE_ARROW_NONE, SIZE_MAX, SIZE_MAX, NULL, ls, le, SIZE_MAX, SIZE_MAX, &ev); if (st != MMD_OK) return st;
    p->events[ev].aux_index = aux;
    char *tid = copy_span(p->s, b, e);
    if (!tid) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    st = add_pending_link(p, tid, ev, b, e); if (st != MMD_OK) return st;
    p->pos = le; return MMD_OK;
}

static MmdStatus parse_statement(SP *p) {
    if (keyword_at_ci(p, "participant") || keyword_at_ci(p, "actor")) return parse_participant_declaration(p);
    if (keyword_at_ci(p, "alt")) return parse_block_start(p, MMD_SEQUENCE_BLOCK_ALT);
    if (keyword_at_ci(p, "opt")) return parse_block_start(p, MMD_SEQUENCE_BLOCK_OPT);
    if (keyword_at_ci(p, "loop")) return parse_block_start(p, MMD_SEQUENCE_BLOCK_LOOP);
    if (keyword_at_ci(p, "par")) return parse_block_start(p, MMD_SEQUENCE_BLOCK_PAR);
    if (keyword_at_ci(p, "critical")) return parse_block_start(p, MMD_SEQUENCE_BLOCK_CRITICAL);
    if (keyword_at_ci(p, "break")) return parse_block_start(p, MMD_SEQUENCE_BLOCK_BREAK);
    if (keyword_at_ci(p, "rect")) return parse_block_start(p, MMD_SEQUENCE_BLOCK_RECT);
    if (keyword_at_ci(p, "else") || keyword_at_ci(p, "and") || keyword_at_ci(p, "option")) return parse_else(p);
    if (keyword_at_ci(p, "end")) return parse_end(p);
    if (keyword_at_ci(p, "box")) return parse_box(p);
    if (keyword_at_ci(p, "note")) return parse_note(p);
    if (keyword_at_ci(p, "deactivate")) return parse_activation(p, 0);
    if (keyword_at_ci(p, "activate")) return parse_activation(p, 1);
    if (keyword_at_ci(p, "create")) return parse_create(p);
    if (keyword_at_ci(p, "destroy")) return parse_destroy(p);
    if (keyword_at_ci(p, "autonumber")) return parse_autonumber(p);
    if (keyword_at_ci(p, "links") || keyword_at_ci(p, "link")) return parse_link(p);
    return parse_message(p);
}

static MmdSpan seq_event_span(SP *p, size_t idx) {
    if (idx < p->event_count) return p->events[idx].span;
    MmdSpan empty = {0, 0};
    return empty;
}

static MmdStatus validate_sequence_lifetimes(SP *p) {
    for (size_t i = 0; i < p->participant_count; i++) {
        size_t create_event = p->participants[i].create_message;
        size_t destroy_event = p->participants[i].destroy_message;
        if (create_event != SIZE_MAX) {
            MmdSpan create_span = seq_event_span(p, create_event);
            if (create_event >= p->event_count || p->events[create_event].kind != MMD_SEQUENCE_CREATE || p->events[create_event].to != i)
                return fail(p, MMD_SYNTAX, create_span.begin, create_span.end, "invalid create event");
            for (size_t e = 0; e < create_event; e++) {
                if (p->events[e].kind == MMD_SEQUENCE_MESSAGE && (p->events[e].from == i || p->events[e].to == i)) {
                    MmdSpan msg_span = p->events[e].span;
                    return fail(p, MMD_SYNTAX, msg_span.begin, msg_span.end, "message before create");
                }
            }
            if (create_event + 1 >= p->event_count || p->events[create_event + 1].kind != MMD_SEQUENCE_MESSAGE)
                return fail(p, MMD_SYNTAX, create_span.begin, create_span.end, "create without immediate message");
            MmdSpan msg_span = p->events[create_event + 1].span;
            if (p->events[create_event + 1].to != i)
                return fail(p, MMD_SYNTAX, msg_span.begin, msg_span.end, "create message receiver mismatch");
            if (destroy_event != SIZE_MAX && create_event + 1 > destroy_event)
                return fail(p, MMD_SYNTAX, create_span.begin, create_span.end, "create message after destroy");
            p->participants[i].create_message = create_event + 1;
        }
        if (destroy_event != SIZE_MAX) {
            MmdSpan destroy_span = seq_event_span(p, destroy_event);
            if (destroy_event >= p->event_count || p->events[destroy_event].kind != MMD_SEQUENCE_DESTROY || p->events[destroy_event].from != i)
                return fail(p, MMD_SYNTAX, destroy_span.begin, destroy_span.end, "invalid destroy event");
            if (create_event != SIZE_MAX && create_event > destroy_event)
                return fail(p, MMD_SYNTAX, destroy_span.begin, destroy_span.end, "destroy before create");
            if (destroy_event + 1 >= p->event_count || p->events[destroy_event + 1].kind != MMD_SEQUENCE_MESSAGE)
                return fail(p, MMD_SYNTAX, destroy_span.begin, destroy_span.end, "destroy without immediate message");
            MmdSpan msg_span = p->events[destroy_event + 1].span;
            if (p->events[destroy_event + 1].from != i && p->events[destroy_event + 1].to != i)
                return fail(p, MMD_SYNTAX, msg_span.begin, msg_span.end, "destroy message participant mismatch");
            for (size_t e = destroy_event + 2; e < p->event_count; e++) {
                if (p->events[e].kind == MMD_SEQUENCE_MESSAGE && (p->events[e].from == i || p->events[e].to == i)) {
                    MmdSpan msg_span = p->events[e].span;
                    return fail(p, MMD_SYNTAX, msg_span.begin, msg_span.end, "message after destroy");
                }
            }
            p->participants[i].destroy_message = destroy_event + 1;
        }
    }
    return MMD_OK;
}

static MmdStatus resolve_pending_links(SP *p) {
    for (size_t i = 0; i < p->pending_link_count; i++) {
        SLinkPending *pl = &p->pending_links[i];
        if (pl->event_index >= p->event_count) {
            return fail(p, MMD_SYNTAX, pl->begin, pl->end, "invalid pending link event");
        }
        size_t found = SIZE_MAX;
        if (pl->target_id) {
            for (size_t j = 0; j < p->participant_count; j++) {
                if (p->participants[j].id && strcmp(p->participants[j].id, pl->target_id) == 0) {
                    found = j;
                    break;
                }
            }
        }
        if (found == SIZE_MAX) {
            return fail(p, MMD_SYNTAX, pl->begin, pl->end, "unknown link target");
        }
        p->events[pl->event_index].from = found;
    }
    return MMD_OK;
}

static void free_pending_links(SP *p) {
    if (!p) return;
    for (size_t i = 0; i < p->pending_link_count; i++) {
        if (p->pending_links[i].target_id) free((void *)p->pending_links[i].target_id);
    }
    free((void *)p->pending_links);
    p->pending_links = NULL;
    p->pending_link_count = 0;
    p->pending_link_cap = 0;
}

MmdStatus mmd_sequence_parse(const char *utf8, size_t length, size_t header_pos, MmdSequence **out, MmdDiagnostic *diag) {
    SP p; memset(&p, 0, sizeof(p)); p.s = utf8; p.len = length; p.pos = header_pos + sizeof("sequenceDiagram") - 1; p.diag = diag; p.current_box = SIZE_MAX;
    MmdStatus st = skip_blank_and_comments(&p); if (st != MMD_OK) { free_sp(&p); return st; }
    while (p.pos < p.len) { st = parse_statement(&p); if (st != MMD_OK) { free_sp(&p); return st; } st = skip_blank_and_comments(&p); if (st != MMD_OK) { free_sp(&p); return st; } }
    if (p.depth != 0) { free_sp(&p); return fail(&p, MMD_UNCLOSED_BLOCK, p.len, p.len, "unclosed block"); }
    if (p.current_box != SIZE_MAX) { free_sp(&p); return fail(&p, MMD_UNCLOSED_BLOCK, p.len, p.len, "unclosed box"); }
    st = validate_sequence_lifetimes(&p); if (st != MMD_OK) { free_sp(&p); return st; }
    st = resolve_pending_links(&p); if (st != MMD_OK) { free_sp(&p); return st; }
    free_pending_links(&p);
    MmdSequence *seq = (MmdSequence *)malloc(sizeof(MmdSequence)); if (!seq) { free_sp(&p); return fail(&p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    seq->participants = p.participants; seq->participant_count = p.participant_count; seq->events = p.events; seq->event_count = p.event_count; seq->boxes = p.boxes; seq->box_count = p.box_count; seq->notes = p.notes; seq->note_count = p.note_count; seq->links = p.links; seq->link_count = p.link_count; seq->autonumbers = p.autonumbers; seq->autonumber_count = p.autonumber_count;
    *out = seq; if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = NULL; } return MMD_OK;
}

void mmd_sequence_free(MmdSequence *seq) {
    if (!seq) return;
    SP p; memset(&p, 0, sizeof(p)); p.participants = (MmdParticipant *)seq->participants; p.participant_count = seq->participant_count; p.events = (MmdSequenceEvent *)seq->events; p.event_count = seq->event_count; p.boxes = (MmdSequenceBox *)seq->boxes; p.box_count = seq->box_count; p.notes = (MmdSequenceNote *)seq->notes; p.note_count = seq->note_count; p.links = (MmdSequenceLink *)seq->links; p.link_count = seq->link_count; p.autonumbers = (MmdSequenceAutonumber *)seq->autonumbers; p.autonumber_count = seq->autonumber_count;
    free_sp(&p); free(seq);
}