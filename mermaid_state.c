#include "mermaid_parser.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

typedef struct {
    size_t *items;
    size_t count;
    size_t cap;
} STList;

typedef struct {
    size_t parent_state;
    size_t parent_region;
    MmdDirection direction;
    int explicit_direction;
    MmdSpan span;
    STList states;
    STList transitions;
} STRegion;

typedef struct {
    char *target_id;
    size_t region;
    size_t note_index;
} STNotePending;

typedef struct {
    const char *s;
    size_t len;
    size_t pos;
    MmdDiagnostic *diag;
    MmdState *states;
    size_t state_count;
    size_t state_cap;
    STRegion *regions;
    size_t region_count;
    size_t region_cap;
    MmdStateTransition *transitions;
    size_t transition_count;
    size_t transition_cap;
    MmdStateNote *notes;
    size_t note_count;
    size_t note_cap;
    MmdStateClassDef *class_defs;
    size_t class_def_count;
    size_t class_def_cap;
    MmdStateClassAssignment *class_assignments;
    size_t class_assignment_count;
    size_t class_assignment_cap;
    STNotePending *pending_notes;
    size_t pending_note_count;
    size_t pending_note_cap;
    char *acc_title;
    char *acc_descr;
    MmdSpan acc_title_span;
    MmdSpan acc_descr_span;
    size_t current_region;
    size_t depth;
} ST;

static MmdStatus fail(ST *p, MmdStatus st, size_t begin, size_t end, const char *msg) {
    if (p->diag) {
        p->diag->span.begin = begin;
        p->diag->span.end = end;
        p->diag->message = msg;
    }
    return st;
}

static char *copy_span(const char *s, size_t begin, size_t end) {
    size_t n = end > begin ? end - begin : 0;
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

static void skip_spaces(ST *p) {
    while (p->pos < p->len && (p->s[p->pos] == ' ' || p->s[p->pos] == '\t')) p->pos++;
}

static size_t line_end_at(const ST *p, size_t at) {
    while (at < p->len) {
        unsigned char c = (unsigned char)p->s[at];
        if (c == '\n' || c == '\r') break;
        at++;
    }
    return at;
}

static int consume_separator(ST *p) {
    if (p->pos < p->len && p->s[p->pos] == ';') {
        p->pos++;
        return 1;
    }
    if (p->pos < p->len && p->s[p->pos] == '\r') {
        p->pos++;
        if (p->pos < p->len && p->s[p->pos] == '\n') p->pos++;
        return 1;
    }
    if (p->pos < p->len && p->s[p->pos] == '\n') {
        p->pos++;
        return 1;
    }
    return 0;
}

static MmdStatus skip_blank_and_comments(ST *p) {
    for (;;) {
        skip_spaces(p);
        if (p->pos >= p->len) return MMD_OK;
        if (consume_separator(p)) continue;
        if (p->pos + 1 < p->len && p->s[p->pos] == '%' && p->s[p->pos + 1] == '%') {
            if (p->pos + 2 < p->len && p->s[p->pos + 2] == '{') {
                return fail(p, MMD_UNSUPPORTED, p->pos, line_end_at(p, p->pos), "unsupported config directive");
            }
            p->pos = line_end_at(p, p->pos);
            continue;
        }
        return MMD_OK;
    }
}

static int keyword_at(ST *p, const char *kw) {
    size_t n = strlen(kw);
    if (p->pos + n > p->len) return 0;
    if (memcmp(p->s + p->pos, kw, n) != 0) return 0;
    if (p->pos + n < p->len && is_id_char((unsigned char)p->s[p->pos + n])) return 0;
    return 1;
}

static MmdStatus parse_id(ST *p, size_t *b, size_t *e) {
    skip_spaces(p);
    if (p->pos >= p->len || !is_id_start((unsigned char)p->s[p->pos])) {
        return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected id");
    }
    *b = p->pos;
    while (p->pos < p->len && is_id_char((unsigned char)p->s[p->pos])) p->pos++;
    *e = p->pos;
    if (*e - *b > MMD_MAX_ID_BYTES) return fail(p, MMD_LIMIT, *b, *e, "id too long");
    return MMD_OK;
}

static int ensure_array(void **ptr, size_t *count, size_t *cap, size_t max, size_t item_size) {
    if (*count < *cap) return 0;
    if (*count >= max) return 1;
    size_t new_cap = *cap ? *cap * 2 : 16;
    if (new_cap > max) new_cap = max;
    void *na = realloc(*ptr, new_cap * item_size);
    if (!na) return 2;
    *ptr = na;
    *cap = new_cap;
    return 0;
}

static int add_list(STList *l, size_t val, size_t max) {
    if (l->count >= max) return 1;
    if (l->count >= l->cap) {
        size_t new_cap = l->cap ? l->cap * 2 : 16;
        if (new_cap > max) new_cap = max;
        size_t *ni = (size_t *)realloc(l->items, new_cap * sizeof(size_t));
        if (!ni) return 2;
        l->items = ni;
        l->cap = new_cap;
    }
    l->items[l->count++] = val;
    return 0;
}

static void free_sp(ST *p) {
    if (p->states) {
        for (size_t i = 0; i < p->state_count; i++) {
            free((void *)p->states[i].id);
            free((void *)p->states[i].display_name);
            free((void *)p->states[i].description);
        }
        free(p->states);
    }
    if (p->regions) {
        for (size_t i = 0; i < p->region_count; i++) {
            free(p->regions[i].states.items);
            free(p->regions[i].transitions.items);
        }
        free(p->regions);
    }
    if (p->transitions) {
        for (size_t i = 0; i < p->transition_count; i++) free((void *)p->transitions[i].label);
        free(p->transitions);
    }
    if (p->notes) {
        for (size_t i = 0; i < p->note_count; i++) free((void *)p->notes[i].label);
        free(p->notes);
    }
    if (p->class_defs) {
        for (size_t i = 0; i < p->class_def_count; i++) {
            free((void *)p->class_defs[i].name);
            free((void *)p->class_defs[i].properties);
        }
        free(p->class_defs);
    }
    if (p->class_assignments) {
        for (size_t i = 0; i < p->class_assignment_count; i++) {
            free((void *)p->class_assignments[i].class_name);
            free((void *)p->class_assignments[i].target);
        }
        free(p->class_assignments);
    }
    if (p->pending_notes) { for (size_t i = 0; i < p->pending_note_count; i++) free(p->pending_notes[i].target_id); free(p->pending_notes); }
    free(p->acc_title);
    free(p->acc_descr);
}

static size_t find_state(ST *p, size_t region, const char *id, size_t id_len) {
    for (size_t i = 0; i < p->state_count; i++) {
        if (p->states[i].region != region) continue;
        if (!p->states[i].id) continue;
        if (strlen(p->states[i].id) == id_len && memcmp(p->states[i].id, id, id_len) == 0) return i;
    }
    return SIZE_MAX;
}

static size_t find_pseudo(ST *p, size_t region, MmdStateKind kind) {
    for (size_t i = 0; i < p->state_count; i++) {
        if (p->states[i].region == region && p->states[i].kind == kind) return i;
    }
    return SIZE_MAX;
}

static MmdStatus add_state(ST *p, size_t region, MmdStateKind kind, MmdSpan span, MmdSpan id_span, MmdSpan display_span, MmdSpan desc_span, size_t *out) {
    int ea = ensure_array((void **)&p->states, &p->state_count, &p->state_cap, MMD_MAX_NODES, sizeof(MmdState));
    if (ea == 1) return fail(p, MMD_LIMIT, 0, 0, "too many states");
    if (ea == 2) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    MmdState *st = &p->states[p->state_count];
    memset(st, 0, sizeof(*st));
    st->id = copy_span(p->s, id_span.begin, id_span.end);
    if (!st->id) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    if (display_span.end > display_span.begin) st->display_name = copy_span(p->s, display_span.begin, display_span.end);
    else st->display_name = copy_span(p->s, id_span.begin, id_span.end);
    if (!st->display_name) { free((void *)st->id); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    if (desc_span.end > desc_span.begin) {
        st->description = copy_span(p->s, desc_span.begin, desc_span.end);
        if (!st->description) { free((void *)st->id); free((void *)st->display_name); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    }
    st->kind = kind;
    st->region = region;
    st->span = span;
    st->id_span = id_span;
    st->display_name_span = display_span;
    st->description_span = desc_span;
    st->composite_region = SIZE_MAX;
    int al = add_list(&p->regions[region].states, p->state_count, MMD_MAX_NODES);
    if (al == 1) {
        free((void *)st->id);
        free((void *)st->display_name);
        free((void *)st->description);
        return fail(p, MMD_LIMIT, 0, 0, "too many states in region");
    }
    if (al == 2) {
        free((void *)st->id);
        free((void *)st->display_name);
        free((void *)st->description);
        return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    }
    *out = p->state_count++;
    return MMD_OK;
}

static MmdStatus set_display(ST *p, size_t idx, size_t b, size_t e) {
    char *dn = copy_span(p->s, b, e);
    if (!dn) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    free((void *)p->states[idx].display_name);
    p->states[idx].display_name = dn;
    p->states[idx].display_name_span.begin = b;
    p->states[idx].display_name_span.end = e;
    return MMD_OK;
}

static MmdStatus set_description(ST *p, size_t idx, size_t b, size_t e) {
    char *ds = copy_span(p->s, b, e);
    if (!ds) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    free((void *)p->states[idx].description);
    p->states[idx].description = ds;
    p->states[idx].description_span.begin = b;
    p->states[idx].description_span.end = e;
    return MMD_OK;
}

static int ensure_region(ST *p) {
    return ensure_array((void **)&p->regions, &p->region_count, &p->region_cap, MMD_MAX_NODES, sizeof(STRegion));
}

static MmdStatus add_region(ST *p, size_t parent_state, size_t parent_region, MmdDirection dir, int explicit_dir, size_t begin, size_t end, size_t *out) {
    int er = ensure_region(p);
    if (er == 1) return fail(p, MMD_LIMIT, 0, 0, "too many regions");
    if (er == 2) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    size_t idx = p->region_count++;
    STRegion *r = &p->regions[idx];
    memset(r, 0, sizeof(*r));
    r->parent_state = parent_state;
    r->parent_region = parent_region;
    r->direction = dir;
    r->explicit_direction = explicit_dir;
    r->span.begin = begin;
    r->span.end = end;
    if (out) *out = idx;
    return MMD_OK;
}

static MmdStatus add_transition(ST *p, size_t from, size_t to, const char *label, size_t label_begin, size_t label_end, size_t begin, size_t end, size_t region, size_t *out) {
    int ea = ensure_array((void **)&p->transitions, &p->transition_count, &p->transition_cap, MMD_MAX_EDGES, sizeof(MmdStateTransition));
    if (ea == 1) return fail(p, MMD_LIMIT, 0, 0, "too many transitions");
    if (ea == 2) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    size_t idx = p->transition_count;
    if (region < p->region_count) {
        int al = add_list(&p->regions[region].transitions, idx, MMD_MAX_EDGES);
        if (al == 1) return fail(p, MMD_LIMIT, 0, 0, "too many transitions in region");
        if (al == 2) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    }
    p->transition_count++;
    MmdStateTransition *t = &p->transitions[idx];
    memset(t, 0, sizeof(*t));
    t->from = from;
    t->to = to;
    t->label = label;
    t->label_span.begin = label_begin;
    t->label_span.end = label_end;
    t->span.begin = begin;
    t->span.end = end;
    t->region = region; if (out) *out = idx;
    return MMD_OK;
}

static MmdStatus add_note(ST *p, MmdSequenceNotePosition pos, size_t target, const char *label, size_t label_begin, size_t label_end, size_t begin, size_t end, size_t *out) {
    int ea = ensure_array((void **)&p->notes, &p->note_count, &p->note_cap, MMD_MAX_EDGES, sizeof(MmdStateNote)); if (ea) return fail(p, ea == 2 ? MMD_NO_MEMORY : MMD_LIMIT, 0, 0, ea == 2 ? "out of memory" : "too many notes");
    size_t idx = p->note_count++;
    MmdStateNote *n = &p->notes[idx];
    memset(n, 0, sizeof(*n));
    n->position = pos;
    n->target = target;
    n->label = label;
    n->label_span.begin = label_begin;
    n->label_span.end = label_end;
    n->span.begin = begin;
    n->span.end = end;
    if (out) *out = idx;
    return MMD_OK;
}

static MmdStatus add_class_def(ST *p, const char *name, const char *properties, size_t begin, size_t end, size_t *out) {
    int ea = ensure_array((void **)&p->class_defs, &p->class_def_count, &p->class_def_cap, MMD_MAX_EDGES, sizeof(MmdStateClassDef)); if (ea) return fail(p, ea == 2 ? MMD_NO_MEMORY : MMD_LIMIT, 0, 0, ea == 2 ? "out of memory" : "too many class definitions");
    size_t idx = p->class_def_count++;
    MmdStateClassDef *c = &p->class_defs[idx];
    memset(c, 0, sizeof(*c));
    c->name = name;
    c->properties = properties;
    c->span.begin = begin;
    c->span.end = end;
    if (out) *out = idx;
    return MMD_OK;
}

static MmdStatus add_class_assignment(ST *p, const char *class_name, const char *target, size_t begin, size_t end, size_t *out) {
    int ea = ensure_array((void **)&p->class_assignments, &p->class_assignment_count, &p->class_assignment_cap, MMD_MAX_EDGES, sizeof(MmdStateClassAssignment)); if (ea) return fail(p, ea == 2 ? MMD_NO_MEMORY : MMD_LIMIT, 0, 0, ea == 2 ? "out of memory" : "too many class assignments");
    size_t idx = p->class_assignment_count++;
    MmdStateClassAssignment *a = &p->class_assignments[idx];
    memset(a, 0, sizeof(*a));
    a->class_name = class_name;
    a->target = target;
    a->region = p->current_region; a->state = SIZE_MAX;
    a->span.begin = begin; a->span.end = end;
    if (out) *out = idx;
    return MMD_OK;
}

static MmdStatus set_acc_title(ST *p, const char *title, size_t begin, size_t end) {    free(p->acc_title);
    p->acc_title = (char *)title;
    p->acc_title_span.begin = begin;
    p->acc_title_span.end = end;
    return MMD_OK;
}

static MmdStatus set_acc_descr(ST *p, const char *descr, size_t begin, size_t end) {
    free(p->acc_descr);
    p->acc_descr = (char *)descr;
    p->acc_descr_span.begin = begin;
    p->acc_descr_span.end = end;
    return MMD_OK;
}

static int starts_with_at(const ST *p, size_t at, const char *lit) {
    size_t n = strlen(lit);
    if (at + n > p->len) return 0;
    return memcmp(p->s + at, lit, n) == 0;
}

static MmdStatus parse_endpoint(ST *p, int is_from, size_t *out) {
    skip_spaces(p);
    if (starts_with_at(p, p->pos, "[*]")) {
        size_t begin = p->pos;
        p->pos += 3;
        MmdStateKind kind = is_from ? MMD_STATE_START : MMD_STATE_END;
        size_t idx = find_pseudo(p, p->current_region, kind);
        if (idx == SIZE_MAX) {
            MmdSpan span = { begin, p->pos };
            MmdSpan empty = { 0, 0 };
            MmdStatus st = add_state(p, p->current_region, kind, span, span, empty, empty, &idx);
            if (st != MMD_OK) return st;
        }
        *out = idx;
        return MMD_OK;
    }
    size_t b = 0, e = 0;
    MmdStatus st = parse_id(p, &b, &e);
    if (st != MMD_OK) return st;
    size_t idx = find_state(p, p->current_region, p->s + b, e - b);
    if (idx == SIZE_MAX) {
        MmdSpan span = { b, e };
        MmdSpan empty = { 0, 0 };
        st = add_state(p, p->current_region, MMD_STATE_NORMAL, span, span, empty, empty, &idx);
        if (st != MMD_OK) return st;
    }
    skip_spaces(p);
    if (starts_with_at(p, p->pos, ":::")) {
        p->pos += 3;
        size_t cb = 0, ce = 0;
        st = parse_id(p, &cb, &ce);
        if (st != MMD_OK) return st;
        char *target = copy_span(p->s, b, e);
        char *cls = copy_span(p->s, cb, ce);
        if (!target || !cls) {
            if (target) free(target);
            if (cls) free(cls);
            return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        }
        st = add_class_assignment(p, cls, target, b, ce, NULL);
        if (st != MMD_OK) {
            free(target);
            free(cls);
            return st;
        }
    }
    *out = idx;
    return MMD_OK;
}

static size_t label_end_at_state(const ST *p, size_t at, size_t line_end) {
    size_t q = at;
    char quote = 0;
    while (q < line_end) {
        char c = p->s[q];
        if (quote) {
            if (c == quote) quote = 0;
            q++;
            continue;
        }
        if (c == '"' || c == '\'') {
            quote = c;
            q++;
            continue;
        }
        if (c == ';') break;
        if (c == '%' && q + 1 < line_end && p->s[q + 1] == '%') break;
        q++;
    }
    return q;
}

static MmdStatus parse_transition(ST *p) {
    size_t ls = p->pos;
    size_t from = 0, to = 0;
    MmdStatus st = parse_endpoint(p, 1, &from);
    if (st != MMD_OK) return st;
    skip_spaces(p);
    if (!starts_with_at(p, p->pos, "-->")) return fail(p, MMD_SYNTAX, p->pos, line_end_at(p, p->pos), "expected -->");
    p->pos += 3;
    skip_spaces(p);
    st = parse_endpoint(p, 0, &to);
    if (st != MMD_OK) return st;
    if (p->states[from].kind == MMD_STATE_START && p->states[to].kind == MMD_STATE_END) {
        return fail(p, MMD_SYNTAX, ls, line_end_at(p, p->pos), "start to end");
    }
    skip_spaces(p);
    size_t le = line_end_at(p, p->pos);
    size_t stmt_end = label_end_at_state(p, p->pos, le);
    while (stmt_end > p->pos && (p->s[stmt_end - 1] == ' ' || p->s[stmt_end - 1] == 9)) stmt_end--;
    if (p->pos < stmt_end && p->s[p->pos] != ':') return fail(p, MMD_SYNTAX, p->pos, stmt_end, "unexpected token after transition");
    const char *label = NULL;
    size_t lb = 0, lend = 0;
    if (p->pos < stmt_end && p->s[p->pos] == ':') {
        p->pos++;
        skip_spaces(p);
        lb = p->pos;
        lend = label_end_at_state(p, lb, le);
        while (lend > lb && (p->s[lend - 1] == ' ' || p->s[lend - 1] == 9)) lend--;
        if (lend - lb > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, lb, lend, "label too long");
        label = copy_span(p->s, lb, lend);
        if (!label) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        p->pos = lend;
    } else {
        p->pos = stmt_end;
    }
    st = add_transition(p, from, to, label, lb, lend, ls, p->pos, p->current_region, NULL);
    if (st != MMD_OK) {
        if (label) free((void *)label);
        return st;
    }
    return MMD_OK;
}

static MmdStatus parse_state_stereotype(ST *p, size_t le, MmdStateKind *out) {
    if (p->pos + 1 >= le || p->s[p->pos] != '<' || p->s[p->pos + 1] != '<') { *out = MMD_STATE_NORMAL; return MMD_OK; }
    size_t b = p->pos + 2, e = b;
    while (e + 1 < le && !(p->s[e] == '>' && p->s[e + 1] == '>')) e++;
    if (e + 1 >= le) return fail(p, MMD_SYNTAX, p->pos, le, "unterminated stereotype");
    MmdStateKind k = MMD_STATE_NORMAL;
    if (e - b == 6 && memcmp(p->s + b, "choice", 6) == 0) k = MMD_STATE_CHOICE;
    else if (e - b == 4 && memcmp(p->s + b, "fork", 4) == 0) k = MMD_STATE_FORK;
    else if (e - b == 4 && memcmp(p->s + b, "join", 4) == 0) k = MMD_STATE_JOIN;
    else if (e - b == 7 && memcmp(p->s + b, "history", 7) == 0) return fail(p, MMD_UNSUPPORTED, p->pos, e + 2, "unsupported state stereotype");
    else return fail(p, MMD_SYNTAX, p->pos, e + 2, "unknown state stereotype");
    p->pos = e + 2; *out = k; return MMD_OK;
}

static MmdStatus apply_state_kind(ST *p, size_t idx, MmdStateKind kind, size_t ls, size_t le) {
    if (kind == MMD_STATE_NORMAL) return MMD_OK;
    if (p->states[idx].composite_region != SIZE_MAX) return fail(p, MMD_SYNTAX, ls, le, "cannot redefine composite state");
    if (p->states[idx].kind != MMD_STATE_NORMAL && p->states[idx].kind != kind) return fail(p, MMD_SYNTAX, ls, le, "state kind conflict");
    p->states[idx].kind = kind; return MMD_OK;
}

static MmdStatus parse_state_decl(ST *p) {
    size_t ls = p->pos, le = line_end_at(p, p->pos);
    p->pos += 5; skip_spaces(p);
    if (p->pos < le && p->s[p->pos] == '"') {
        p->pos++;
        size_t db = p->pos;
        while (p->pos < le && p->s[p->pos] != '"') p->pos++;
        if (p->pos >= le) return fail(p, MMD_SYNTAX, ls, le, "unterminated display name");
        size_t de = p->pos; p->pos++;
        skip_spaces(p);
        if (!keyword_at(p, "as")) return fail(p, MMD_SYNTAX, p->pos, le, "expected as");
        p->pos += 2; skip_spaces(p);
        size_t b = 0, e = 0;
        MmdStatus st = parse_id(p, &b, &e);
        if (st != MMD_OK) return st;
        skip_spaces(p);
        MmdStateKind kind = MMD_STATE_NORMAL;
        st = parse_state_stereotype(p, le, &kind);
        if (st != MMD_OK) return st;
        size_t idx = find_state(p, p->current_region, p->s + b, e - b);
        if (idx == SIZE_MAX) {
            MmdSpan span = { ls, le };
            MmdSpan id_span = { b, e };
            MmdSpan disp_span = { db, de };
            MmdSpan empty = { 0, 0 };
            st = add_state(p, p->current_region, kind, span, id_span, disp_span, empty, &idx);
            if (st != MMD_OK) return st;
        } else {
            st = set_display(p, idx, db, de);
            if (st != MMD_OK) return st;
            st = apply_state_kind(p, idx, kind, ls, le);
            if (st != MMD_OK) return st;
        }
        skip_spaces(p);
        if (p->pos < le && p->s[p->pos] == '{') {
            if (kind != MMD_STATE_NORMAL || p->states[idx].composite_region != SIZE_MAX || p->states[idx].kind != MMD_STATE_NORMAL) return fail(p, MMD_SYNTAX, ls, le, "cannot redefine composite state");
            size_t child_region = 0;
            MmdDirection dir = p->regions[p->current_region].direction;
            int explicit_dir = 0;
            st = add_region(p, idx, p->current_region, dir, explicit_dir, ls, le, &child_region);
            if (st != MMD_OK) return st;
            p->states[idx].composite_region = child_region;
            p->current_region = child_region;
            p->depth++;
            if (p->depth > MMD_MAX_NESTING_DEPTH) return fail(p, MMD_LIMIT, ls, le, "nesting too deep");
        }
        p->pos = le;
        return MMD_OK;
    }
    size_t b = 0, e = 0;
    MmdStatus st = parse_id(p, &b, &e);
    if (st != MMD_OK) return st;
    skip_spaces(p);
    MmdStateKind kind = MMD_STATE_NORMAL;
    st = parse_state_stereotype(p, le, &kind);
    if (st != MMD_OK) return st;
    skip_spaces(p);
    if (p->pos < le && p->s[p->pos] == ':') {
        p->pos++;
        size_t db = 0, de = 0;
        if (p->pos < le && p->s[p->pos] == '"') {
            p->pos++;
            db = p->pos;
            while (p->pos < le && p->s[p->pos] != '"') p->pos++;
            if (p->pos >= le) return fail(p, MMD_SYNTAX, ls, le, "unterminated description");
            de = p->pos; p->pos++;
        } else {
            db = p->pos;
            de = le;
            while (de > db && (p->s[de - 1] == ' ' || p->s[de - 1] == 9)) de--;
        }
        if (de - db > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, db, de, "description too long");
        size_t idx = find_state(p, p->current_region, p->s + b, e - b);
        if (idx == SIZE_MAX) {
            MmdSpan span = { ls, le };
            MmdSpan id_span = { b, e };
            MmdSpan empty = { 0, 0 };
            st = add_state(p, p->current_region, kind, span, id_span, empty, (MmdSpan){ db, de }, &idx);
            if (st != MMD_OK) return st;
        } else {
            st = set_description(p, idx, db, de);
            if (st != MMD_OK) return st;
            st = apply_state_kind(p, idx, kind, ls, le);
            if (st != MMD_OK) return st;
        }
        p->pos = le;
        return MMD_OK;
    }
    if (p->pos < le && p->s[p->pos] == '{') {
        if (kind != MMD_STATE_NORMAL) return fail(p, MMD_SYNTAX, ls, le, "cannot redefine composite state");
        size_t idx = find_state(p, p->current_region, p->s + b, e - b);
        if (idx == SIZE_MAX) {
            MmdSpan span = { ls, le };
            MmdSpan id_span = { b, e };
            MmdSpan empty = { 0, 0 };
            st = add_state(p, p->current_region, MMD_STATE_NORMAL, span, id_span, empty, empty, &idx);
            if (st != MMD_OK) return st;
        } else if (p->states[idx].composite_region != SIZE_MAX || p->states[idx].kind != MMD_STATE_NORMAL) {
            return fail(p, MMD_SYNTAX, ls, le, "cannot redefine composite state");
        }
        size_t child_region = 0;
        MmdDirection dir = p->regions[p->current_region].direction;
        int explicit_dir = 0;
        st = add_region(p, idx, p->current_region, dir, explicit_dir, ls, le, &child_region);
        if (st != MMD_OK) return st;
        p->states[idx].composite_region = child_region;
        p->current_region = child_region;
        p->depth++;
        if (p->depth > MMD_MAX_NESTING_DEPTH) return fail(p, MMD_LIMIT, ls, le, "nesting too deep");
        p->pos = le;
        return MMD_OK;
    }
    size_t idx = find_state(p, p->current_region, p->s + b, e - b);
    if (idx == SIZE_MAX) {
        MmdSpan span = { ls, le };
        MmdSpan id_span = { b, e };
        MmdSpan empty = { 0, 0 };
        st = add_state(p, p->current_region, kind, span, id_span, empty, empty, &idx);
        if (st != MMD_OK) return st;
    } else {
        st = apply_state_kind(p, idx, kind, ls, le);
        if (st != MMD_OK) return st;
    }
    p->pos = le;
    return MMD_OK;
}
static char *copy_note_body(ST *p, size_t begin, size_t end) {
    size_t n = 0;
    for (size_t i = begin; i < end; i++) {
        if (p->s[i] == '\r' && i + 1 < end && p->s[i + 1] == '\n') { i++; n++; }
        else n++;
    }
    char *t = (char *)malloc(n + 1);
    if (!t) return NULL;
    size_t j = 0;
    for (size_t i = begin; i < end; i++) {
        if (p->s[i] == '\r' && i + 1 < end && p->s[i + 1] == '\n') { t[j++] = '\n'; i++; }
        else t[j++] = p->s[i];
    }
    t[j] = '\0';
    return t;
}

static MmdStatus parse_direction(ST *p) {
    size_t le = line_end_at(p, p->pos);
    p->pos += 9; skip_spaces(p);
    if (p->pos + 1 >= le) return fail(p, MMD_SYNTAX, p->pos, le, "missing direction");
    char a = p->s[p->pos], b = p->s[p->pos + 1];
    if (p->pos + 2 < le && is_id_char((unsigned char)p->s[p->pos + 2])) return fail(p, MMD_SYNTAX, p->pos, le, "invalid direction");
    MmdDirection dir;
    if (a == 'T' && (b == 'B' || b == 'D')) dir = MMD_TB;
    else if (a == 'B' && b == 'T') dir = MMD_BT;
    else if (a == 'L' && b == 'R') dir = MMD_LR;
    else if (a == 'R' && b == 'L') dir = MMD_RL;
    else return fail(p, MMD_SYNTAX, p->pos, le, "invalid direction");
    p->pos += 2;
    p->regions[p->current_region].direction = dir;
    p->regions[p->current_region].explicit_direction = 1;
    p->pos = le;
    return MMD_OK;
}

static MmdStatus add_pending_note(ST *p, MmdSequenceNotePosition pos, const char *target_id, size_t region, const char *label, size_t label_begin, size_t label_end, size_t begin, size_t end) {
    int ea = ensure_array((void **)&p->pending_notes, &p->pending_note_count, &p->pending_note_cap, MMD_MAX_EDGES, sizeof(STNotePending)); if (ea) return fail(p, ea == 2 ? MMD_NO_MEMORY : MMD_LIMIT, 0, 0, ea == 2 ? "out of memory" : "too many pending notes");
    size_t note_idx = 0;
    MmdStatus st = add_note(p, pos, SIZE_MAX, label, label_begin, label_end, begin, end, &note_idx);
    if (st != MMD_OK) return st;
    size_t idx = p->pending_note_count++;
    p->pending_notes[idx].target_id = (char *)target_id;
    p->pending_notes[idx].region = region;
    p->pending_notes[idx].note_index = note_idx;
    return MMD_OK;
}

static MmdStatus parse_note(ST *p) {
    size_t ls = p->pos, le = line_end_at(p, p->pos);
    p->pos += 4; skip_spaces(p);
    MmdSequenceNotePosition pos = MMD_SEQUENCE_NOTE_RIGHT;
    if (keyword_at(p, "left")) { pos = MMD_SEQUENCE_NOTE_LEFT; p->pos += 4; }
    else if (keyword_at(p, "right")) { pos = MMD_SEQUENCE_NOTE_RIGHT; p->pos += 5; }
    else return fail(p, MMD_SYNTAX, p->pos, le, "expected note side");
    skip_spaces(p);
    if (!keyword_at(p, "of")) return fail(p, MMD_SYNTAX, p->pos, le, "expected of");
    p->pos += 2; skip_spaces(p);
    size_t b = 0, e = 0;
    MmdStatus st = parse_id(p, &b, &e);
    if (st != MMD_OK) return st;
    size_t target = find_state(p, p->current_region, p->s + b, e - b);
    char *target_id = NULL;
    if (target == SIZE_MAX) {
        target_id = copy_span(p->s, b, e);
        if (!target_id) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    }
    skip_spaces(p);
    if (p->pos < le && p->s[p->pos] == ':') {
        p->pos++; skip_spaces(p);
        size_t lb = p->pos, lend = le;
        while (lend > lb && (p->s[lend - 1] == ' ' || p->s[lend - 1] == '\t')) lend--;
        if (lend - lb > MMD_MAX_LABEL_BYTES) { free(target_id); return fail(p, MMD_LIMIT, lb, lend, "label too long"); }
        char *label = copy_span(p->s, lb, lend);
        if (!label) { free(target_id); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        p->pos = le;
        if (target != SIZE_MAX) {
            st = add_note(p, pos, target, label, lb, lend, ls, le, NULL);
            if (st != MMD_OK) free(label);
        } else {
            st = add_pending_note(p, pos, target_id, p->current_region, label, lb, lend, ls, le);
            if (st != MMD_OK) { free(label); free(target_id); }
        }
        return st;
    }
    p->pos = le;
    if (!consume_separator(p)) { free(target_id); return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected newline"); }
    size_t body_begin = p->pos;
    for (;;) {
        if (p->pos >= p->len) { free(target_id); return fail(p, MMD_UNCLOSED_BLOCK, p->len, p->len, "unclosed note"); }
        size_t line_start = p->pos;
        size_t line_end = line_end_at(p, p->pos);
        size_t q = line_start;
        while (q < line_end && (p->s[q] == ' ' || p->s[q] == '\t')) q++;
        if (starts_with_at(p, q, "end note") && (q + 8 >= line_end || !is_id_char((unsigned char)p->s[q + 8]))) {
            size_t body_end = line_start;
            if (body_end > body_begin + MMD_MAX_LABEL_BYTES) { free(target_id); return fail(p, MMD_LIMIT, body_begin, body_end, "label too long"); }
            char *label = copy_note_body(p, body_begin, body_end);
            if (!label) { free(target_id); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
            if (strlen(label) > MMD_MAX_LABEL_BYTES) { free(label); free(target_id); return fail(p, MMD_LIMIT, body_begin, body_end, "label too long"); }
            p->pos = line_end;
            if (target != SIZE_MAX) {
                st = add_note(p, pos, target, label, body_begin, body_end, ls, line_end, NULL);
                if (st != MMD_OK) free(label);
            } else {
                st = add_pending_note(p, pos, target_id, p->current_region, label, body_begin, body_end, ls, line_end);
                if (st != MMD_OK) { free(label); free(target_id); }
            }
            return st;
        }
        p->pos = line_end;
        if (!consume_separator(p)) { free(target_id); return fail(p, MMD_SYNTAX, p->pos, p->pos, "expected newline"); }
    }
}

static MmdStatus parse_class_def(ST *p) {
    size_t ls = p->pos, le = line_end_at(p, p->pos);
    p->pos += 8; skip_spaces(p);
    size_t nb = 0, ne = 0;
    MmdStatus st = parse_id(p, &nb, &ne);
    if (st != MMD_OK) return st;
    skip_spaces(p);
    size_t pb = p->pos;
    size_t pe = le;
    while (pe > pb && (p->s[pe - 1] == ' ' || p->s[pe - 1] == '\t' || p->s[pe - 1] == ';')) pe--;
    while (pe > pb && (p->s[pe - 1] == ' ' || p->s[pe - 1] == '\t')) pe--;
    if (pe - pb > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, pb, pe, "class properties too long");
    char *name = copy_span(p->s, nb, ne);
    char *props = copy_span(p->s, pb, pe);
    if (!name || !props) { if (name) free(name); if (props) free(props); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    st = add_class_def(p, name, props, ls, le, NULL);
    if (st != MMD_OK) { free(name); free(props); return st; }
    p->pos = le;
    return MMD_OK;
}

static MmdStatus parse_class_assign(ST *p) {
    size_t ls = p->pos, le = line_end_at(p, p->pos);
    p->pos += 5; skip_spaces(p);
    size_t *spans = NULL;
    size_t span_count = 0, span_cap = 0;
    MmdStatus st = MMD_OK;
    for (;;) {
        size_t b = 0, e = 0;
        st = parse_id(p, &b, &e);
        if (st != MMD_OK) { free(spans); return st; }
        if (span_count >= span_cap) {
            size_t nc = span_cap ? span_cap * 2 : 16;
            size_t *ns = (size_t *)realloc(spans, nc * 2 * sizeof(size_t));
            if (!ns) { free(spans); return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
            spans = ns; span_cap = nc;
        }
        spans[span_count * 2] = b;
        spans[span_count * 2 + 1] = e;
        span_count++;
        skip_spaces(p);
        if (p->pos < le && p->s[p->pos] == ',') { p->pos++; skip_spaces(p); continue; }
        break;
    }
    size_t cb = 0, ce = 0;
    st = parse_id(p, &cb, &ce);
    if (st != MMD_OK) { free(spans); return fail(p, MMD_SYNTAX, ls, le, "expected class name"); }
    for (size_t i = 0; i < span_count; i++) {
        char *target = copy_span(p->s, spans[i * 2], spans[i * 2 + 1]);
        char *cls = copy_span(p->s, cb, ce);
        if (!target || !cls) {
            if (target) free(target);
            if (cls) free(cls);
            free(spans);
            return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        }
        st = add_class_assignment(p, cls, target, ls, le, NULL);
        if (st != MMD_OK) {
            free(target);
            free(cls);
            free(spans);
            return st;
        }
    }
    free(spans);
    p->pos = le;
    return MMD_OK;
}

static MmdStatus parse_acc(ST *p) {
    size_t le = line_end_at(p, p->pos);
    int is_title = keyword_at(p, "accTitle");
    p->pos += 8; skip_spaces(p);
    if (p->pos >= le || p->s[p->pos] != ':') return fail(p, MMD_SYNTAX, p->pos, le, "expected colon");
    p->pos++; skip_spaces(p);
    size_t b = p->pos, e = le;
    while (e > b && (p->s[e - 1] == ' ' || p->s[e - 1] == '\t' || p->s[e - 1] == ';')) e--;
    while (e > b && (p->s[e - 1] == ' ' || p->s[e - 1] == '\t')) e--;
    if (e - b > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, b, e, "text too long");
    char *txt = copy_span(p->s, b, e);
    if (!txt) return fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
    MmdStatus st = is_title ? set_acc_title(p, txt, b, e) : set_acc_descr(p, txt, b, e);
    if (st != MMD_OK) { free(txt); return st; }
    p->pos = le;
    return MMD_OK;
}

static MmdStatus parse_concurrency(ST *p) {
    size_t ls = p->pos, le = line_end_at(p, p->pos);
    if (p->current_region == 0) return fail(p, MMD_SYNTAX, ls, le, "parallel separator outside composite state");
    STRegion *cur = &p->regions[p->current_region];
    if (cur->parent_state == SIZE_MAX) return fail(p, MMD_SYNTAX, ls, le, "parallel separator outside composite state");
    if (cur->states.count == 0 && cur->transitions.count == 0) return fail(p, MMD_SYNTAX, ls, le, "empty parallel region");
    size_t nr = 0;
    MmdStatus st = add_region(p, cur->parent_state, cur->parent_region, cur->direction, 0, ls, le, &nr);
    if (st != MMD_OK) return st;
    p->current_region = nr;
    p->pos = le;
    return MMD_OK;
}

static MmdStatus parse_close(ST *p) {
    size_t ls = p->pos, le = line_end_at(p, p->pos);
    if (p->current_region == 0) return fail(p, MMD_SYNTAX, ls, le, "unexpected close brace");
    size_t old = p->current_region;
    size_t parent = p->regions[old].parent_region;
    if (parent == SIZE_MAX) return fail(p, MMD_SYNTAX, ls, le, "unexpected close brace");
    if (p->regions[old].parent_state != SIZE_MAX && p->regions[old].states.count == 0 && p->regions[old].transitions.count == 0) return fail(p, MMD_SYNTAX, ls, le, "empty region");
    p->regions[old].span.end = le;
    p->current_region = parent;
    if (p->depth > 0) p->depth--;
    p->pos = le;
    return MMD_OK;
}

static MmdStatus parse_state_description(ST *p) {
    size_t ls = p->pos, le = line_end_at(p, p->pos);
    size_t b = 0, e = 0;
    MmdStatus st = parse_id(p, &b, &e);
    if (st != MMD_OK) return st;
    skip_spaces(p);
    if (p->pos >= le || p->s[p->pos] != ':') return fail(p, MMD_SYNTAX, p->pos, le, "expected colon");
    p->pos++; skip_spaces(p);
    size_t db = p->pos;
    size_t de = label_end_at_state(p, db, le);
    while (de > db && (p->s[de - 1] == ' ' || p->s[de - 1] == '\t')) de--;
    if (de - db > MMD_MAX_LABEL_BYTES) return fail(p, MMD_LIMIT, db, de, "description too long");
    size_t idx = find_state(p, p->current_region, p->s + b, e - b);
    if (idx == SIZE_MAX) {
        MmdSpan span = { ls, de };
        MmdSpan id_span = { b, e };
        MmdSpan disp_span = { 0, 0 };
        MmdSpan desc_span = { db, de };
        st = add_state(p, p->current_region, MMD_STATE_NORMAL, span, id_span, disp_span, desc_span, &idx);
        if (st != MMD_OK) return st;
    } else {
        st = set_description(p, idx, db, de);
        if (st != MMD_OK) return st;
    }
    p->pos = de;
    return MMD_OK;
}
static MmdStatus parse_statement(ST *p) {
    if (keyword_at(p, "state")) return parse_state_decl(p);
    if (keyword_at(p, "note")) return parse_note(p);
    if (keyword_at(p, "direction")) return parse_direction(p);
    if (keyword_at(p, "classDef")) return parse_class_def(p);
    if (keyword_at(p, "class")) return parse_class_assign(p);
    if (keyword_at(p, "accTitle") || keyword_at(p, "accDescr")) return parse_acc(p);
    if (starts_with_at(p, p->pos, "}")) return parse_close(p);
    if (starts_with_at(p, p->pos, "--")) return parse_concurrency(p);
    if (starts_with_at(p, p->pos, "[*]")) return parse_transition(p);
    size_t save = p->pos;
    size_t b = 0, e = 0;
    MmdStatus st = parse_id(p, &b, &e);
    if (st == MMD_OK) {
        size_t le = line_end_at(p, p->pos);
        skip_spaces(p);
        size_t stmt_end = label_end_at_state(p, p->pos, le);
        while (stmt_end > p->pos && (p->s[stmt_end - 1] == ' ' || p->s[stmt_end - 1] == '\t')) stmt_end--;
        if (stmt_end == p->pos) {
            size_t idx = find_state(p, p->current_region, p->s + b, e - b);
            if (idx == SIZE_MAX) {
                MmdSpan span = { b, e };
                MmdSpan empty = { 0, 0 };
                st = add_state(p, p->current_region, MMD_STATE_NORMAL, span, span, empty, empty, &idx);
                if (st != MMD_OK) return st;
            }
            p->pos = stmt_end;
            return MMD_OK;
        }
        if (starts_with_at(p, p->pos, ":::") || starts_with_at(p, p->pos, "-->")) {
            p->pos = save;
            return parse_transition(p);
        }
        if (p->pos < stmt_end && p->s[p->pos] == ':') {
            p->pos = save;
            st = parse_state_description(p);
            if (st != MMD_OK) return st;
            return MMD_OK;
        }
    }
    p->pos = save;
    return parse_transition(p);
}

MmdStatus mmd_state_parse(const char *utf8, size_t length, size_t header_pos, MmdStateDiagram **out, MmdDiagnostic *diag) {
    if (out) *out = NULL;
    ST p; memset(&p, 0, sizeof(p));
    p.s = utf8; p.len = length; p.diag = diag;
    p.pos = header_pos + (starts_with_at(&p, header_pos, "stateDiagram-v2") ? strlen("stateDiagram-v2") : strlen("stateDiagram"));
    MmdStatus st = add_region(&p, SIZE_MAX, SIZE_MAX, MMD_TB, 0, 0, length, &p.current_region);
    if (st != MMD_OK) { free_sp(&p); return st; }
    st = skip_blank_and_comments(&p);
    if (st != MMD_OK) { free_sp(&p); return st; }
    while (p.pos < p.len) {
        st = parse_statement(&p);
        if (st != MMD_OK) { free_sp(&p); return st; }
        st = skip_blank_and_comments(&p);
        if (st != MMD_OK) { free_sp(&p); return st; }
    }
    if (p.depth != 0) { free_sp(&p); return fail(&p, MMD_UNCLOSED_BLOCK, p.len, p.len, "unclosed block"); }
    for (size_t i = 1; i < p.region_count; i++) {
        if (!p.regions[i].explicit_direction && p.regions[i].parent_region != SIZE_MAX) {
            p.regions[i].direction = p.regions[p.regions[i].parent_region].direction;
        }
    }
    for (size_t i = 0; i < p.pending_note_count; i++) {
        STNotePending *pn = &p.pending_notes[i];
        size_t target = find_state(&p, pn->region, pn->target_id, strlen(pn->target_id));
        size_t note_span_begin = p.notes[pn->note_index].span.begin;
        size_t note_span_end = p.notes[pn->note_index].span.end;
        if (target == SIZE_MAX) { free_sp(&p); return fail(&p, MMD_SYNTAX, note_span_begin, note_span_end, "unknown note target"); }
        p.notes[pn->note_index].target = target;
    }
    for (size_t i = 0; i < p.pending_note_count; i++) free(p.pending_notes[i].target_id);
    free(p.pending_notes); p.pending_notes = NULL; p.pending_note_count = 0; p.pending_note_cap = 0;
    for (size_t i = 0; i < p.class_assignment_count; i++) {
        MmdStateClassAssignment *ca = &p.class_assignments[i];
        size_t ca_span_begin = ca->span.begin;
        size_t ca_span_end = ca->span.end;
        int defined = 0;
        for (size_t j = 0; j < p.class_def_count; j++) {
            if (p.class_defs[j].name && ca->class_name && strcmp(p.class_defs[j].name, ca->class_name) == 0) { defined = 1; break; }
        }
        if (!defined) { free_sp(&p); return fail(&p, MMD_SYNTAX, ca_span_begin, ca_span_end, "undefined class"); }
        if (ca->state == SIZE_MAX) {
            size_t target = find_state(&p, ca->region, ca->target, strlen(ca->target));
            if (target == SIZE_MAX) { free_sp(&p); return fail(&p, MMD_SYNTAX, ca_span_begin, ca_span_end, "unknown class target"); }
            ca->state = target;
        }
    }
    MmdStateDiagram *d = (MmdStateDiagram *)malloc(sizeof(MmdStateDiagram));    if (!d) { free_sp(&p); return fail(&p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
    memset(d, 0, sizeof(*d));
    d->direction = p.regions[0].direction;
    d->states = p.states; d->state_count = p.state_count;
    d->transitions = p.transitions; d->transition_count = p.transition_count;
    d->notes = p.notes; d->note_count = p.note_count;
    d->class_defs = p.class_defs; d->class_def_count = p.class_def_count;
    d->class_assignments = p.class_assignments; d->class_assignment_count = p.class_assignment_count;
    d->acc_title = p.acc_title; d->acc_descr = p.acc_descr;
    d->acc_title_span = p.acc_title_span; d->acc_descr_span = p.acc_descr_span;

    MmdStateRegion *pub = NULL;
    size_t region_count = p.region_count;
    if (region_count > 0) {
        pub = (MmdStateRegion *)malloc(region_count * sizeof(MmdStateRegion));
        if (!pub) { free(d); free_sp(&p); return fail(&p, MMD_NO_MEMORY, 0, 0, "out of memory"); }
        memset(pub, 0, region_count * sizeof(MmdStateRegion));
        for (size_t i = 0; i < region_count; i++) {
            pub[i].parent_state = p.regions[i].parent_state;
            pub[i].direction = p.regions[i].direction;
            pub[i].span = p.regions[i].span;
        }
        for (size_t i = 0; i < p.state_count; i++) {
            size_t r = p.states[i].region;
            if (r < region_count) pub[r].state_count++;
        }
        for (size_t i = 0; i < p.transition_count; i++) {
            size_t r = p.transitions[i].region;
            if (r < region_count) pub[r].transition_count++;
        }
        for (size_t i = 0; i < region_count; i++) {
            if (pub[i].state_count > 0) {
                pub[i].states = (const size_t *)malloc(pub[i].state_count * sizeof(size_t));
                if (!pub[i].states) {
                    for (size_t j = 0; j < i; j++) {
                        free((void *)pub[j].states);
                        free((void *)pub[j].transitions);
                    }
                    free(pub); free(d);
                    free_sp(&p);
                    return fail(&p, MMD_NO_MEMORY, 0, 0, "out of memory");
                }
            }
            if (pub[i].transition_count > 0) {
                pub[i].transitions = (const size_t *)malloc(pub[i].transition_count * sizeof(size_t));
                if (!pub[i].transitions) {
                    free((void *)pub[i].states);
                    for (size_t j = 0; j < i; j++) {
                        free((void *)pub[j].states);
                        free((void *)pub[j].transitions);
                    }
                    free(pub); free(d);
                    free_sp(&p);
                    return fail(&p, MMD_NO_MEMORY, 0, 0, "out of memory");
                }
            }
        }
        size_t *state_fill = (size_t *)calloc(region_count, sizeof(size_t));
        size_t *transition_fill = (size_t *)calloc(region_count, sizeof(size_t));
        if (!state_fill || !transition_fill) {
            for (size_t i = 0; i < region_count; i++) {
                free((void *)pub[i].states);
                free((void *)pub[i].transitions);
            }
            free(pub); free(d);
            free(state_fill);
            free(transition_fill);
            free_sp(&p);
            return fail(&p, MMD_NO_MEMORY, 0, 0, "out of memory");
        }
        for (size_t i = 0; i < p.state_count; i++) {
            size_t r = p.states[i].region;
            if (r < region_count && state_fill[r] < pub[r].state_count) {
                ((size_t *)pub[r].states)[state_fill[r]++] = i;
            }
        }
        for (size_t i = 0; i < p.transition_count; i++) {
            size_t r = p.transitions[i].region;
            if (r < region_count && transition_fill[r] < pub[r].transition_count) {
                ((size_t *)pub[r].transitions)[transition_fill[r]++] = i;
            }
        }
        free(state_fill);
        free(transition_fill);
        for (size_t i = 0; i < region_count; i++) {
            free(p.regions[i].states.items);
            free(p.regions[i].transitions.items);
        }
        free(p.regions);
        p.regions = NULL;
        p.region_count = 0;
    }
    d->regions = pub;
    d->region_count = region_count;
    *out = d;
    if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = NULL; }
    return MMD_OK;
}

void mmd_state_free(MmdStateDiagram *d) {
    if (!d) return;
    ST p; memset(&p, 0, sizeof(p));
    p.states = (MmdState *)d->states; p.state_count = d->state_count;
    p.regions = NULL; p.region_count = 0;
    p.transitions = (MmdStateTransition *)d->transitions; p.transition_count = d->transition_count;
    p.notes = (MmdStateNote *)d->notes; p.note_count = d->note_count;
    p.class_defs = (MmdStateClassDef *)d->class_defs; p.class_def_count = d->class_def_count;
    p.class_assignments = (MmdStateClassAssignment *)d->class_assignments; p.class_assignment_count = d->class_assignment_count;
    p.acc_title = (char *)d->acc_title; p.acc_descr = (char *)d->acc_descr;
    free_sp(&p);
    if (d->regions) {
        for (size_t i = 0; i < d->region_count; i++) {
            free((void *)d->regions[i].states);
            free((void *)d->regions[i].transitions);
        }
        free((void *)d->regions);
    }
    free(d);
}
