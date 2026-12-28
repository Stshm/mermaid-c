#include "mermaid_parser.h"
#include "mermaid_chart_common.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

typedef struct {
    char *id;
    MmdSpan id_span;
    size_t note_index;
} ClassPendingNoteTarget;

typedef struct {
    MmdChartParser p;
    MmdClassDiagram d;
    MmdClassNode *nodes; size_t node_count, node_cap;
    MmdClassMember *members; size_t member_count, member_cap;
    MmdClassRelation *relations; size_t relation_count, relation_cap;
    MmdClassNamespace *namespaces; size_t namespace_count, namespace_cap;
    MmdClassAnnotation *annotations; size_t annotation_count, annotation_cap;
    MmdClassNote *notes; size_t note_count, note_cap;
    MmdClassDef *class_defs; size_t class_def_count, class_def_cap;
    MmdClassStyleAssignment *style_assignments; size_t style_assignment_count, style_assignment_cap;
    ClassPendingNoteTarget *pending_note_targets; size_t pending_note_target_count, pending_note_target_cap;
    size_t current_namespace;
    size_t namespace_stack[16];
    size_t namespace_depth;
} ClassBuilder;

static void *class_grow(void *arr, size_t cap, size_t elem) {
    size_t ncap = cap ? cap * 2 : 8;
    void *n = realloc(arr, ncap * elem);
    if (!n) return NULL;
    memset((char *)n + cap * elem, 0, (ncap - cap) * elem);
    return n;
}

static char *class_dup(const MmdChartParser *p, size_t begin, size_t end) {
    if (begin >= end) return NULL;
    char *s = (char *)malloc(end - begin + 1);
    if (!s) return NULL;
    memcpy(s, p->s + begin, end - begin);
    s[end - begin] = 0;
    return s;
}

static int class_is_id_char(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c >= 0x80;
}

static size_t class_scan_id(MmdChartParser *p, size_t *end, char **out) {
    size_t begin = p->pos;
    if (begin >= p->len) return 0;
    char c = p->s[begin];
    if (c == '"' || c == '`') {
        char q = c;
        size_t i = begin + 1;
        while (i < p->len && p->s[i] != q) {
            if (p->s[i] == '\\' && i + 1 < p->len) i++;
            i++;
        }
        if (i >= p->len) return 0;
        *end = i + 1; p->pos = *end;
        if (out) {
            *out = class_dup(p, begin + 1, i);
            if (!*out) { mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); return 0; }
        }
        return 1;
    }
    size_t i = begin; while (i < p->len && class_is_id_char((unsigned char)p->s[i])) i++;
    if (i == begin) return 0;
    *end = i; p->pos = i;
    if (out) { *out = class_dup(p, begin, i); if (!*out) { mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); return 0; } }
    return 1;
}

static MmdStatus class_parse_impl(ClassBuilder *b, const char *utf8, size_t length, size_t header_pos, MmdClassDiagram **out, MmdDiagnostic *diag);
void mmd_class_free(MmdClassDiagram *class_diagram);
static MmdStatus class_add_style_assignment(ClassBuilder *b, char *class_name, char *target, size_t target_index, MmdSpan span, size_t *out);
static char *class_dup_str(const char *s);

static void class_free_pending_note_targets(ClassBuilder *b) {
    if (!b) return;
    for (size_t i = 0; i < b->pending_note_target_count; i++) {
        free(b->pending_note_targets[i].id);
    }
    free(b->pending_note_targets);
    b->pending_note_targets = NULL;
    b->pending_note_target_count = 0;
    b->pending_note_target_cap = 0;
}

static MmdStatus class_resolve_note_targets(ClassBuilder *b) {
    MmdChartParser *p = &b->p;
    for (size_t i = 0; i < b->pending_note_target_count; i++) {
        ClassPendingNoteTarget *t = &b->pending_note_targets[i];
        if (t->note_index >= b->note_count) {
            return mmd_chart_fail(p, MMD_SYNTAX, t->id_span.begin, t->id_span.end, "invalid note target index");
        }
        size_t found = SIZE_MAX;
        for (size_t j = 0; j < b->node_count; j++) {
            if (b->nodes[j].id && t->id && strcmp(b->nodes[j].id, t->id) == 0) {
                found = j;
                break;
            }
        }
        if (found == SIZE_MAX) {
            return mmd_chart_fail(p, MMD_SYNTAX, t->id_span.begin, t->id_span.end, "undefined note target");
        }
        b->notes[t->note_index].target = found;
    }
    return MMD_OK;
}

static void class_free_contents(MmdClassDiagram *class_diagram) {
    if (!class_diagram) return;
    free((void *)class_diagram->meta.title);
    free((void *)class_diagram->meta.acc_title);
    free((void *)class_diagram->meta.acc_descr);
    free((void *)class_diagram->meta.frontmatter);
    for (size_t i = 0; i < class_diagram->node_count; i++) {
        free((void *)class_diagram->nodes[i].id);
        free((void *)class_diagram->nodes[i].label);
        free((void *)class_diagram->nodes[i].generic);
    }
    free((void *)class_diagram->nodes);
    for (size_t i = 0; i < class_diagram->member_count; i++) {
        free((void *)class_diagram->members[i].declaration);
        free((void *)class_diagram->members[i].arguments);
        free((void *)class_diagram->members[i].return_type);
    }
    free((void *)class_diagram->members);
    for (size_t i = 0; i < class_diagram->relation_count; i++) {
        free((void *)class_diagram->relations[i].left_multiplicity);
        free((void *)class_diagram->relations[i].right_multiplicity);
        free((void *)class_diagram->relations[i].label);
    }
    free((void *)class_diagram->relations);
    for (size_t i = 0; i < class_diagram->namespace_count; i++) {
        free((void *)class_diagram->namespaces[i].path);
        free((void *)class_diagram->namespaces[i].display_name);
    }
    free((void *)class_diagram->namespaces);
    for (size_t i = 0; i < class_diagram->annotation_count; i++) {
        free((void *)class_diagram->annotations[i].text);
    }
    free((void *)class_diagram->annotations);
    for (size_t i = 0; i < class_diagram->note_count; i++) {
        free((void *)class_diagram->notes[i].text);
    }
    free((void *)class_diagram->notes);
    for (size_t i = 0; i < class_diagram->class_def_count; i++) {
        free((void *)class_diagram->class_defs[i].name);
        for (size_t j = 0; j < class_diagram->class_defs[i].attribute_count; j++) {
            free((void *)class_diagram->class_defs[i].attributes[j].key);
            free((void *)class_diagram->class_defs[i].attributes[j].value);
        }
        free((void *)class_diagram->class_defs[i].attributes);
    }
    free((void *)class_diagram->class_defs);
    for (size_t i = 0; i < class_diagram->style_assignment_count; i++) {
        free((void *)class_diagram->style_assignments[i].class_name);
        free((void *)class_diagram->style_assignments[i].target);
    }
    free((void *)class_diagram->style_assignments);
    class_diagram->meta.title = NULL;
    class_diagram->meta.acc_title = NULL;
    class_diagram->meta.acc_descr = NULL;
    class_diagram->meta.frontmatter = NULL;
    class_diagram->nodes = NULL;
    class_diagram->node_count = 0;
    class_diagram->members = NULL;
    class_diagram->member_count = 0;
    class_diagram->relations = NULL;
    class_diagram->relation_count = 0;
    class_diagram->namespaces = NULL;
    class_diagram->namespace_count = 0;
    class_diagram->annotations = NULL;
    class_diagram->annotation_count = 0;
    class_diagram->notes = NULL;
    class_diagram->note_count = 0;
    class_diagram->class_defs = NULL;
    class_diagram->class_def_count = 0;
    class_diagram->style_assignments = NULL;
    class_diagram->style_assignment_count = 0;
}

MmdStatus mmd_class_parse(const char *utf8, size_t length, size_t header_pos,
                          MmdClassDiagram **out, MmdDiagnostic *diag) {
    if (out) *out = NULL;
    if (!utf8 || !out) {
        if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "invalid argument"; }
        return MMD_INVALID_ARGUMENT;
    }
    ClassBuilder b;
    memset(&b, 0, sizeof(b));
    MmdStatus st = class_parse_impl(&b, utf8, length, header_pos, out, diag); class_free_pending_note_targets(&b);
    if (st != MMD_OK && diag && (diag->message == NULL || diag->message[0] == '\0')) {
        diag->span.begin = 0;
        diag->span.end = 0;
        diag->message = (st == MMD_NO_MEMORY) ? "out of memory" : "parse failed";
    }
    if (diag && diag->message && strcmp(diag->message, "out of memory") == 0) {
        st = MMD_NO_MEMORY;
        diag->span.begin = 0;
        diag->span.end = 0;
    }
    b.d.nodes = b.nodes; b.d.node_count = b.node_count;
    b.d.members = b.members; b.d.member_count = b.member_count;
    b.d.relations = b.relations; b.d.relation_count = b.relation_count;
    b.d.namespaces = b.namespaces; b.d.namespace_count = b.namespace_count;
    b.d.annotations = b.annotations; b.d.annotation_count = b.annotation_count;
    b.d.notes = b.notes; b.d.note_count = b.note_count;
    b.d.class_defs = b.class_defs; b.d.class_def_count = b.class_def_count;
    b.d.style_assignments = b.style_assignments; b.d.style_assignment_count = b.style_assignment_count;
    if (st != MMD_OK) {
        class_free_contents(&b.d);
        if (out) *out = NULL;
        return st;
    }
    MmdClassDiagram *d = (MmdClassDiagram *)malloc(sizeof(MmdClassDiagram));
    if (!d) {
        class_free_contents(&b.d);
        if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; }
        return MMD_NO_MEMORY;
    }
    memcpy(d, &b.d, sizeof(MmdClassDiagram));
    *out = d;
    return MMD_OK;
}

void mmd_class_free(MmdClassDiagram *class_diagram) {
    if (!class_diagram) return;
    class_free_contents(class_diagram);
    free(class_diagram);
}

/* CONTINUE_CLASS_P1 */

static size_t class_annotation_note_style_total(const ClassBuilder *b) {
    return b->annotation_count + b->note_count + b->class_def_count + b->style_assignment_count;
}

MmdStatus mmd_class_add_node(ClassBuilder *b, char *id, size_t begin, size_t end, MmdClassNodeKind kind, size_t ns, size_t *out) {
    if (!id) return MMD_NO_MEMORY;
    if (strlen(id) > MMD_MAX_ID_BYTES) {
        free(id);
        return mmd_chart_fail(&b->p, MMD_LIMIT, begin, end, "id too long");
    }
    if (b->node_count >= MMD_MAX_CLASS_NODES) { free(id); return MMD_LIMIT; }
    if (b->node_count >= b->node_cap) {
        void *n = class_grow(b->nodes, b->node_cap, sizeof(MmdClassNode));
        if (!n) { free(id); return MMD_NO_MEMORY; }
        b->nodes = (MmdClassNode *)n;
        b->node_cap = b->node_cap ? b->node_cap * 2 : 8;
    }
    MmdClassNode *n = &b->nodes[b->node_count];
    n->id = id; n->label = NULL; n->generic = NULL; n->kind = kind; n->namespace_index = ns;
    n->first_span.begin = begin; n->first_span.end = end;
    n->declaration_span = n->first_span; n->id_span = n->first_span;
    n->label_span.begin = 0; n->label_span.end = 0;
    n->generic_span.begin = 0; n->generic_span.end = 0;
    if (out) *out = b->node_count;
    b->node_count++;
    return MMD_OK;
}

size_t mmd_class_find_node(ClassBuilder *b, const char *id) {
    if (!id) return SIZE_MAX;
    for (size_t i = 0; i < b->node_count; i++) if (strcmp(b->nodes[i].id, id) == 0) return i;
    return SIZE_MAX;
}

MmdStatus mmd_class_ensure_node(ClassBuilder *b, char *id, size_t begin, size_t end, MmdClassNodeKind kind, size_t ns, size_t *out) {
    size_t idx = mmd_class_find_node(b, id);
    if (idx != SIZE_MAX) { free(id); if (out) *out = idx; return MMD_OK; }
    return mmd_class_add_node(b, id, begin, end, kind, ns, out);
}

MmdStatus mmd_class_add_member(ClassBuilder *b, size_t owner, MmdClassMemberKind kind, MmdClassVisibility vis, int is_abstract, int is_static, char *declaration, char *arguments, char *return_type, MmdSpan span, MmdSpan declaration_span, MmdSpan arguments_span, MmdSpan return_type_span) {
    if (b->member_count >= MMD_MAX_CLASS_MEMBERS) { free(declaration); free(arguments); free(return_type); return MMD_LIMIT; }
    if (b->member_count >= b->member_cap) {
        void *n = class_grow(b->members, b->member_cap, sizeof(MmdClassMember));
        if (!n) { free(declaration); free(arguments); free(return_type); return MMD_NO_MEMORY; }
        b->members = (MmdClassMember *)n;
        b->member_cap = b->member_cap ? b->member_cap * 2 : 8;
    }
    MmdClassMember *m = &b->members[b->member_count];
    m->owner = owner; m->kind = kind; m->visibility = vis; m->is_abstract = is_abstract; m->is_static = is_static;
    m->declaration = declaration; m->arguments = arguments; m->return_type = return_type;
    m->span = span; m->declaration_span = declaration_span; m->arguments_span = arguments_span; m->return_type_span = return_type_span;
    b->member_count++;
    return MMD_OK;
}

MmdStatus mmd_class_add_relation(ClassBuilder *b, size_t left, size_t right, MmdClassLineKind line, MmdClassMarker left_marker, MmdClassMarker right_marker, char *left_multiplicity, char *right_multiplicity, char *label, MmdSpan span, MmdSpan operator_span, MmdSpan left_marker_span, MmdSpan right_marker_span, MmdSpan left_multiplicity_span, MmdSpan right_multiplicity_span, MmdSpan label_span) {
    if (b->relation_count >= MMD_MAX_CLASS_RELATIONS) { free(left_multiplicity); free(right_multiplicity); free(label); return MMD_LIMIT; }
    if (b->relation_count >= b->relation_cap) {
        void *n = class_grow(b->relations, b->relation_cap, sizeof(MmdClassRelation));
        if (!n) { free(left_multiplicity); free(right_multiplicity); free(label); return MMD_NO_MEMORY; }
        b->relations = (MmdClassRelation *)n;
        b->relation_cap = b->relation_cap ? b->relation_cap * 2 : 8;
    }
    MmdClassRelation *r = &b->relations[b->relation_count];
    r->left = left; r->right = right; r->line = line; r->left_marker = left_marker; r->right_marker = right_marker;
    r->left_multiplicity = left_multiplicity; r->right_multiplicity = right_multiplicity; r->label = label;
    r->span = span; r->operator_span = operator_span; r->left_marker_span = left_marker_span; r->right_marker_span = right_marker_span;
    r->left_multiplicity_span = left_multiplicity_span; r->right_multiplicity_span = right_multiplicity_span; r->label_span = label_span;
    b->relation_count++;
    return MMD_OK;
}

MmdStatus mmd_class_add_annotation(ClassBuilder *b, size_t target, char *text, MmdSpan span, MmdSpan text_span) {
    if (class_annotation_note_style_total(b) >= MMD_MAX_CLASS_ANNOTATION_NOTES_STYLE) {
        free(text);
        return mmd_chart_fail(&b->p, MMD_LIMIT, span.begin, span.end, "annotation limit");
    }
    if (b->annotation_count >= b->annotation_cap) {
        void *n = class_grow(b->annotations, b->annotation_cap, sizeof(MmdClassAnnotation));
        if (!n) {
            free(text);
            return mmd_chart_fail(&b->p, MMD_NO_MEMORY, 0, 0, "out of memory");
        }
        b->annotations = (MmdClassAnnotation *)n;
        b->annotation_cap = b->annotation_cap ? b->annotation_cap * 2 : 8;
    }
    MmdClassAnnotation *a = &b->annotations[b->annotation_count];
    a->target = target; a->text = text; a->span = span; a->text_span = text_span;
    b->annotation_count++;
    return MMD_OK;
}

MmdStatus mmd_class_add_note(ClassBuilder *b, size_t target, char *text, MmdSpan span, MmdSpan text_span) {
    if (class_annotation_note_style_total(b) >= MMD_MAX_CLASS_ANNOTATION_NOTES_STYLE) { free(text); return MMD_LIMIT; }
    if (b->note_count >= b->note_cap) {
        void *n = class_grow(b->notes, b->note_cap, sizeof(MmdClassNote));
        if (!n) { free(text); return MMD_NO_MEMORY; }
        b->notes = (MmdClassNote *)n;
        b->note_cap = b->note_cap ? b->note_cap * 2 : 8;
    }
    MmdClassNote *n = &b->notes[b->note_count];
    n->target = target; n->text = text; n->span = span; n->text_span = text_span;
    b->note_count++;
    return MMD_OK;
}

/* CONTINUE_CLASS_P1 */

int class_scan_id_safe(MmdChartParser *p, size_t *end, char **out) {
    size_t begin = p->pos;
    if (begin >= p->len) return 0;
    char c = p->s[begin];
    if (c == '"' || c == '`') return class_scan_id(p, end, out);
    size_t i = begin;
    while (i < p->len) {
        unsigned char ch = (unsigned char)p->s[i];
        int id = (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_' || ch == '-' || ch >= 0x80;
        if (!id) break;
        if (ch == '-' && i + 1 < p->len) {
            unsigned char n = (unsigned char)p->s[i + 1];
            if (n == '-' || n == '.' || n == '>' || n == '<' || n == '*' || n == 'o' || n == '|') break;
        }
        i++;
    }
    if (i == begin) return 0;
    *end = i;
    p->pos = i;
    if (out) { *out = class_dup(p, begin, i); if (!*out) { mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); return 0; } }
    return 1;
}

int class_parse_quoted(MmdChartParser *p, char **out, MmdSpan *span) {
    if (p->pos >= p->len || p->s[p->pos] != '"') return 0;
    size_t begin = p->pos;
    size_t i = begin + 1;
    while (i < p->len && p->s[i] != '"') {
        if (p->s[i] == '\\' && i + 1 < p->len) i++;
        i++;
    }
    if (i >= p->len) return 0;
    span->begin = begin;
    span->end = i + 1;
    if (out) { *out = mmd_chart_copy_unquoted_range(p, begin + 1, i); if (!*out) { mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); return 0; } }
    p->pos = i + 1;
    return 1;
}

MmdStatus class_parse_quoted_display(MmdChartParser *p, char **out, MmdSpan *span) {
    if (!out) return MMD_INVALID_ARGUMENT;
    if (p->pos >= p->len || p->s[p->pos] != '"') return MMD_SYNTAX;
    size_t begin = p->pos;
    size_t i = begin + 1;
    while (i < p->len && p->s[i] != '"') {
        if (p->s[i] == '\\' && i + 1 < p->len) i++;
        i++;
    }
    if (i >= p->len) return MMD_SYNTAX;
    if (span) {
        span->begin = begin;
        span->end = i + 1;
    }
    int markdown = mmd_chart_label_is_markdown(p->s, begin + 1, i);
    MmdStatus st = mmd_chart_copy_display_checked(p, begin, i + 1, markdown, out);
    if (st != MMD_OK) return st;
    p->pos = i + 1;
    return MMD_OK;
}

MmdStatus class_parse_annotation(MmdChartParser *p, char **text, MmdSpan *span, MmdSpan *text_span) {
    if (!mmd_chart_starts_with_at(p, p->pos, "<<")) return MMD_SYNTAX;
    size_t begin = p->pos;
    p->pos += 2;
    size_t end = p->pos;
    while (end + 1 < p->len && !(p->s[end] == '>' && p->s[end + 1] == '>')) end++;
    if (end + 1 >= p->len) return MMD_SYNTAX;
    if (text) { int markdown = mmd_chart_label_is_markdown(p->s, p->pos, end); MmdStatus st = mmd_chart_copy_display_checked(p, p->pos, end, markdown, text); if (st != MMD_OK) return st; }
    span->begin = begin;
    span->end = end + 2;
    text_span->begin = p->pos;
    text_span->end = end;
    p->pos = end + 2;
    return MMD_OK;
}

int class_parse_id_generic(ClassBuilder *b, char **id, char **generic, MmdSpan *id_span, MmdSpan *generic_span) {
    MmdChartParser *p = &b->p;
    size_t begin = p->pos, end = 0;
    if (!class_scan_id_safe(p, &end, id)) return 0;
    id_span->begin = begin;
    id_span->end = end;
    *generic = NULL;
    generic_span->begin = 0;
    generic_span->end = 0;
    if (p->pos < p->len && p->s[p->pos] == '~') {
        size_t first = p->pos;
        int depth = 1;
        size_t last = 0;
        for (size_t i = first + 1; i < p->len; i++) {
            if (p->s[i] == '~') {
                int close = 0;
                if (i + 1 >= p->len) close = 1;
                else {
                    unsigned char n = (unsigned char)p->s[i + 1];
                    if (n == ' ' || n == '\t' || n == '\r' || n == '\n' || n == '{' || n == '}' || n == ':' || n == ',' || n == ')' || n == '~' || n == '(') close = 1;
                }
                if (close) {
                    depth--;
                    if (depth == 0) { last = i; break; }
                } else {
                    depth++;
                }
            }
        }
        if (!last) { free(*id); *id = NULL; return 0; }
        if (generic) {
            *generic = class_dup(p, first + 1, last);
            if (!*generic) { free(*id); *id = NULL; mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); return 0; }
        }
        generic_span->begin = first;
        generic_span->end = last + 1;
        p->pos = last + 1;
    }
    return 1;
}

/* CONTINUE_CLASS_P1 */

MmdStatus class_parse_direction(ClassBuilder *b) {
    MmdChartParser *p = &b->p;
    if (!mmd_chart_starts_with_at(p, p->pos, "direction")) return MMD_OK;
    size_t after = p->pos + 9;
    if (after < p->len && class_is_id_char((unsigned char)p->s[after])) return MMD_OK;
    p->pos = after;
    mmd_chart_skip_spaces(p);
    size_t begin = p->pos;
    if (mmd_chart_starts_with_at(p, p->pos, "TB")) b->d.direction = MMD_TB;
    else if (mmd_chart_starts_with_at(p, p->pos, "BT")) b->d.direction = MMD_BT;
    else if (mmd_chart_starts_with_at(p, p->pos, "LR")) b->d.direction = MMD_LR;
    else if (mmd_chart_starts_with_at(p, p->pos, "RL")) b->d.direction = MMD_RL;
    else return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid direction");
    p->pos += 2;
    if (p->pos < p->len && class_is_id_char((unsigned char)p->s[p->pos])) return mmd_chart_fail(p, MMD_SYNTAX, begin, p->pos, "invalid direction");
    b->d.direction_span.begin = begin;
    b->d.direction_span.end = p->pos;
    if (p->pos < p->len) {
        unsigned char c = (unsigned char)p->s[p->pos];
        if (c == ';') { p->pos++; return MMD_OK; }
        if (c == '\n') { p->pos++; return MMD_OK; }
        if (c == '\r') { p->pos++; if (p->pos < p->len && p->s[p->pos] == '\n') p->pos++; return MMD_OK; }
        while (p->pos < p->len) {
            unsigned char d = (unsigned char)p->s[p->pos];
            if (d == ' ' || d == '\t') p->pos++;
            else break;
        }
        if (p->pos >= p->len) return MMD_OK;
        c = (unsigned char)p->s[p->pos];
        if (c == ';') { p->pos++; return MMD_OK; }
        if (c == '\n') { p->pos++; return MMD_OK; }
        if (c == '\r') { p->pos++; if (p->pos < p->len && p->s[p->pos] == '\n') p->pos++; return MMD_OK; }
        if (mmd_chart_starts_with_at(p, p->pos, "%%")) { p->pos = mmd_chart_line_end_at(p, p->pos); return MMD_OK; }
        return mmd_chart_fail(p, MMD_SYNTAX, p->pos, mmd_chart_line_end_at(p, p->pos), "unexpected token after direction");
    }
    return MMD_OK;
}

static MmdStatus class_add_pending_note_target(ClassBuilder *b, char *id, MmdSpan id_span, size_t note_index) {
    if (!id) return MMD_NO_MEMORY;
    if (b->pending_note_target_count >= b->pending_note_target_cap) {
        void *n = class_grow(b->pending_note_targets, b->pending_note_target_cap, sizeof(ClassPendingNoteTarget));
        if (!n) {
            free(id);
            return MMD_NO_MEMORY;
        }
        b->pending_note_targets = (ClassPendingNoteTarget *)n;
        b->pending_note_target_cap = b->pending_note_target_cap ? b->pending_note_target_cap * 2 : 8;
    }
    ClassPendingNoteTarget *t = &b->pending_note_targets[b->pending_note_target_count];
    t->id = id;
    t->id_span = id_span;
    t->note_index = note_index;
    b->pending_note_target_count++;
    return MMD_OK;
}

MmdStatus class_parse_note(ClassBuilder *b) {
    MmdChartParser *p = &b->p;
    if (!mmd_chart_starts_with_at(p, p->pos, "note")) return MMD_OK;
    size_t after = p->pos + 4;
    if (after < p->len && class_is_id_char((unsigned char)p->s[after])) return MMD_OK;
    size_t stmt_begin = p->pos;
    p->pos = after;
    mmd_chart_skip_spaces(p);
    char *pending_id = NULL;
    MmdSpan pending_id_span;
    pending_id_span.begin = 0;
    pending_id_span.end = 0;
    if (mmd_chart_starts_with_at(p, p->pos, "for")) {
        size_t for_after = p->pos + 3;
        if (for_after < p->len && class_is_id_char((unsigned char)p->s[for_after])) return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "invalid note target");
        p->pos = for_after;
        mmd_chart_skip_spaces(p);
        size_t id_begin = p->pos;
        size_t id_end = 0;
        if (!class_scan_id_safe(p, &id_end, &pending_id)) return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "expected note target");
        pending_id_span.begin = id_begin;
        pending_id_span.end = id_end;
        mmd_chart_skip_spaces(p);
    }

    char *text = NULL;
    MmdSpan text_span;
    MmdStatus st = class_parse_quoted_display(p, &text, &text_span);
    if (st != MMD_OK) {
        free(pending_id);
        if (st == MMD_SYNTAX) return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "expected note text");
        if (st == MMD_NO_MEMORY) return mmd_chart_fail(p, MMD_NO_MEMORY, p->pos, p->pos, "out of memory");
        return st;
    }
    MmdSpan span;
    span.begin = stmt_begin;
    span.end = p->pos;
    st = mmd_class_add_note(b, SIZE_MAX, text, span, text_span);
    if (st != MMD_OK) {
        free(pending_id);
        return st;
    }
    if (pending_id) {
        st = class_add_pending_note_target(b, pending_id, pending_id_span, b->note_count - 1);
        if (st != MMD_OK) {
            free(text);
            b->note_count--;
            return st;
        }
    }
    return MMD_OK;
}

MmdStatus class_parse_annotation_statement(ClassBuilder *b) {
    MmdChartParser *p = &b->p;
    if (!mmd_chart_starts_with_at(p, p->pos, "<<")) return MMD_OK;
    size_t stmt_begin = p->pos;
    char *text = NULL;
    MmdSpan span, text_span;
    MmdStatus ast = class_parse_annotation(p, &text, &span, &text_span); if (ast != MMD_OK) return mmd_chart_fail(p, ast, stmt_begin, p->pos, ast == MMD_NO_MEMORY ? "out of memory" : (ast == MMD_LIMIT ? "annotation text too long" : "invalid annotation"));
    if (!text) return mmd_chart_fail(p, MMD_NO_MEMORY, p->pos, p->pos, "out of memory");
    mmd_chart_skip_spaces(p);
    char *id = NULL;
    size_t end = 0;
    if (!class_scan_id_safe(p, &end, &id)) {
        free(text);
        return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "expected annotation target");
    }
    size_t target = mmd_class_find_node(b, id);
    if (target == SIZE_MAX) {
        MmdStatus st = mmd_class_ensure_node(b, id, stmt_begin, p->pos, MMD_CLASS_NODE_NORMAL, SIZE_MAX, &target);
        if (st != MMD_OK) {
            free(text);
            return st;
        }
    } else {
        free(id);
    }
    return mmd_class_add_annotation(b, target, text, span, text_span);
}

MmdStatus class_parse_member(ClassBuilder *b, size_t owner) {
    MmdChartParser *p = &b->p;
    size_t begin = p->pos;
    size_t line_end = mmd_chart_line_end_at(p, begin);
    size_t content_end = line_end;
    size_t stmt_end = line_end;
    int in_quote = 0;
    char quote = 0;
    for (size_t i = begin; i < line_end; i++) {
        char c = p->s[i];
        if (in_quote) {
            if (c == '\\' && i + 1 < line_end) {
                i++;
                continue;
            }
            if (c == quote) in_quote = 0;
            continue;
        }
        if (c == '"' || c == '`') {
            in_quote = 1;
            quote = c;
            continue;
        }
        if (c == '}') {
            content_end = i;
            stmt_end = i;
            break;
        }
        if (c == ';') {
            content_end = i;
            stmt_end = i + 1;
            break;
        }
    }
    size_t end = content_end;
    while (end > begin && (p->s[end - 1] == ' ' || p->s[end - 1] == '\t')) end--;
    if (begin == end) {
        p->pos = stmt_end;
        return MMD_OK;
    }
    size_t len = end - begin;
    if (len > MMD_MAX_LABEL_BYTES) {
        return mmd_chart_fail(p, MMD_LIMIT, begin, end, "member declaration too long");
    }
    char *decl = class_dup(p, begin, end);
    if (!decl) return mmd_chart_fail(p, MMD_NO_MEMORY, begin, end, "out of memory");
    size_t s = 0;
    MmdClassVisibility vis = MMD_CLASS_VIS_NONE;
    if (decl[0] == '+') {
        vis = MMD_CLASS_VIS_PUBLIC;
        s = 1;
    } else if (decl[0] == '-') {
        vis = MMD_CLASS_VIS_PRIVATE;
        s = 1;
    } else if (decl[0] == '#') {
        vis = MMD_CLASS_VIS_PROTECTED;
        s = 1;
    } else if (decl[0] == '~') {
        vis = MMD_CLASS_VIS_PACKAGE;
        s = 1;
    }
    int is_static = 0, is_abstract = 0;
    size_t e = len;
    if (e > s && decl[e - 1] == '$') {
        is_static = 1;
        e--;
        decl[e] = 0;
    }
    if (e > s && decl[e - 1] == '*') {
        is_abstract = 1;
        e--;
        decl[e] = 0;
    }
    if (e == s) {
        free(decl);
        return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "empty member");
    }
    size_t open = SIZE_MAX, close = SIZE_MAX;
    int depth = 0;
    int in_q = 0;
    char q = 0;
    for (size_t i = s; i < e; i++) {
        char c = decl[i];
        if (in_q) {
            if (c == '\\' && i + 1 < e) {
                i++;
                continue;
            }
            if (c == q) in_q = 0;
            continue;
        }
        if (c == '"' || c == '`') {
            in_q = 1;
            q = c;
            continue;
        }
        if (c == '(') {
            if (depth == 0) open = i;
            depth++;
        } else if (c == ')') {
            depth--;
            if (depth < 0) {
                free(decl);
                return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "unbalanced parentheses");
            }
            if (depth == 0) {
                close = i;
                break;
            }
        }
    }
    if (depth != 0 || (open != SIZE_MAX && close == SIZE_MAX) || (open == SIZE_MAX && close != SIZE_MAX)) {
        free(decl);
        return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "unbalanced parentheses");
    }
    if (e > s && decl[e - 1] == ',') { free(decl); return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "trailing comma"); }
    int gd = 0;
    for (size_t gi = s; gi < e; gi++) { char gc = decl[gi]; if (gc == '~') { gd = gd ? 0 : 1; continue; } if (gc == ',' && gd) { free(decl); return mmd_chart_fail(p, MMD_UNSUPPORTED, begin, end, "generic type comma is not supported"); } }
    (void)0;
    MmdClassMemberKind kind = (open == SIZE_MAX) ? MMD_CLASS_MEMBER_FIELD : MMD_CLASS_MEMBER_METHOD;
    char *arguments = NULL, *return_type = NULL;
    MmdSpan arguments_span = {0, 0}, return_type_span = {0, 0};
    if (kind == MMD_CLASS_MEMBER_METHOD) {
        size_t alen = close - open - 1;
        arguments = (char *)malloc(alen + 1);
        if (!arguments) {
            free(decl);
            return mmd_chart_fail(p, MMD_NO_MEMORY, begin, end, "out of memory");
        }
        if (alen) memcpy(arguments, decl + open + 1, alen);
        arguments[alen] = 0;
        arguments_span.begin = begin + open + 1;
        arguments_span.end = begin + close;
        size_t r = close + 1;
        while (r < e && (decl[r] == ' ' || decl[r] == '\t')) r++;
        if (r < e) {
            return_type = class_dup(p, begin + r, begin + e);
            if (!return_type) {
                free(decl);
                free(arguments);
                return mmd_chart_fail(p, MMD_NO_MEMORY, begin, end, "out of memory");
            }
            return_type_span.begin = begin + r;
            return_type_span.end = begin + e;
        }
    }
    MmdSpan span;
    span.begin = begin;
    span.end = end;
    p->pos = stmt_end;
    return mmd_class_add_member(b, owner, kind, vis, is_abstract, is_static, decl, arguments, return_type, span, span, arguments_span, return_type_span);
}
/* CONTINUE_CLASS_P1 */

MmdStatus class_parse_class(ClassBuilder *b) {
    MmdChartParser *p = &b->p;
    if (!mmd_chart_starts_with_at(p, p->pos, "class")) return MMD_OK;
    size_t after = p->pos + 5;
    if (after < p->len && class_is_id_char((unsigned char)p->s[after])) return MMD_OK;
    size_t stmt_begin = p->pos;
    p->pos = after;
    mmd_chart_skip_spaces(p);
    char *id = NULL, *generic = NULL;
    MmdSpan id_span, generic_span;
    if (!class_parse_id_generic(b, &id, &generic, &id_span, &generic_span)) return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "expected class id");
    if (!id) return mmd_chart_fail(p, MMD_NO_MEMORY, p->pos, p->pos, "out of memory");
    if (generic && strchr(generic, ',')) {
        free(id);
        free(generic);
        return mmd_chart_fail(p, MMD_UNSUPPORTED, generic_span.begin, generic_span.end, "generic type comma is not supported");
    }
    MmdStatus st;
    size_t node = SIZE_MAX;
    for (size_t i = 0; i < b->node_count; i++) {
        if (b->nodes[i].kind != MMD_CLASS_NODE_LOLLIPOP && strcmp(b->nodes[i].id, id) == 0) { node = i; break; }
    }
    int existed = (node != SIZE_MAX);
    if (existed) {
        size_t ns = b->nodes[node].namespace_index;
        size_t explicit_base = ((size_t)-1) / 2;
        int is_explicit = 0;
        size_t ns_value = ns;
        if (ns == explicit_base) {
            is_explicit = 1;
            ns_value = ((size_t)-1);
        } else if (ns == ((size_t)-1)) {
            ns_value = ((size_t)-1);
        } else if (ns == (((size_t)-1) - 1)) {
            ns_value = ((size_t)-1);
        } else if (ns >= explicit_base) {
            is_explicit = 1;
            ns_value = ns - explicit_base - 1;
        }
        if (is_explicit && ns_value != b->current_namespace) {
            free(id); free(generic);
            return mmd_chart_fail(p, MMD_SYNTAX, stmt_begin, p->pos, "class reassignment to another namespace");
        }
        free(id);
        b->nodes[node].namespace_index = (b->current_namespace == ((size_t)-1)) ? explicit_base : (explicit_base + b->current_namespace + 1);
    } else {
        st = mmd_class_add_node(b, id, stmt_begin, p->pos, MMD_CLASS_NODE_NORMAL, b->current_namespace, &node);
        if (st != MMD_OK) { free(generic); return st; }
        size_t explicit_base = ((size_t)-1) / 2;
        b->nodes[node].namespace_index = (b->current_namespace == ((size_t)-1)) ? explicit_base : (explicit_base + b->current_namespace + 1);
    }
    b->nodes[node].id_span = id_span;
    if (generic) { free((void *)b->nodes[node].generic); b->nodes[node].generic = generic; b->nodes[node].generic_span = generic_span; } else { free(generic); }
    mmd_chart_skip_spaces(p);
    if (p->pos < p->len && p->s[p->pos] == '[') {
        size_t begin = p->pos;
        p->pos++;
        char *label = NULL;
        MmdSpan label_span = {0, 0};
        if (p->pos < p->len && p->s[p->pos] == '"') {
            MmdStatus lst = class_parse_quoted_display(p, &label, &label_span);
            if (lst != MMD_OK) {
                if (lst == MMD_NO_MEMORY) return mmd_chart_fail(p, MMD_NO_MEMORY, begin, p->pos, "out of memory");
                if (lst == MMD_SYNTAX) return mmd_chart_fail(p, MMD_SYNTAX, begin, p->pos, "unterminated class label");
                return lst;
            }
        } else {
            size_t start = p->pos;
            while (p->pos < p->len && p->s[p->pos] != ']') p->pos++;
            if (p->pos >= p->len) return mmd_chart_fail(p, MMD_SYNTAX, begin, p->pos, "unterminated class label");
            int markdown = mmd_chart_label_is_markdown(p->s, start, p->pos);
            MmdStatus lst = mmd_chart_copy_display_checked(p, start, p->pos, markdown, &label);
            if (lst != MMD_OK) {
                if (lst == MMD_NO_MEMORY) return mmd_chart_fail(p, MMD_NO_MEMORY, begin, p->pos, "out of memory");
                return lst;
            }
        }
        if (!label) return mmd_chart_fail(p, MMD_NO_MEMORY, begin, p->pos, "out of memory");
        if (p->pos >= p->len || p->s[p->pos] != ']') {
            free(label);
            return mmd_chart_fail(p, MMD_SYNTAX, begin, p->pos, "unterminated class label");
        }
        p->pos++;
        label_span.begin = begin;
        label_span.end = p->pos;
        free((void *)b->nodes[node].label);
        b->nodes[node].label = label;
        b->nodes[node].label_span = label_span;
    }
    mmd_chart_skip_spaces(p);
    if (mmd_chart_starts_with_at(p, p->pos, "<<")) {
        char *text = NULL;
        MmdSpan span, text_span;
        MmdStatus ast = class_parse_annotation(p, &text, &span, &text_span); if (ast != MMD_OK) return mmd_chart_fail(p, ast, p->pos, p->pos, ast == MMD_NO_MEMORY ? "out of memory" : (ast == MMD_LIMIT ? "annotation text too long" : "invalid annotation"));
        if (!text) return mmd_chart_fail(p, MMD_NO_MEMORY, p->pos, p->pos, "out of memory");
        st = mmd_class_add_annotation(b, node, text, span, text_span);
        if (st != MMD_OK) return st;
        mmd_chart_skip_spaces(p);
    }
    if (mmd_chart_starts_with_at(p, p->pos, ":::")) {
        size_t assign_begin = id_span.begin;
        p->pos += 3;
        char *style_name = NULL;
        size_t style_end = 0;
        if (!class_scan_id_safe(p, &style_end, &style_name) || !style_name) {
            free(style_name);
            return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "expected style name");
        }
        char *target = class_dup_str(b->nodes[node].id);
        if (!target) {
            free(style_name);
            return MMD_NO_MEMORY;
        }
        MmdSpan assign_span;
        assign_span.begin = assign_begin;
        assign_span.end = p->pos;
        st = class_add_style_assignment(b, style_name, target, SIZE_MAX, assign_span, NULL);
        if (st != MMD_OK) return st;
        mmd_chart_skip_spaces(p);
    }
    if (p->pos < p->len && p->s[p->pos] == '{') {
        p->pos++;
        while (1) {
            st = mmd_chart_skip_blank_and_comments(p);
            if (st != MMD_OK) return st;
            if (p->pos >= p->len) return mmd_chart_fail(p, MMD_UNCLOSED_BLOCK, stmt_begin, p->pos, "unclosed class block");
            if (p->s[p->pos] == '}') { p->pos++; break; }
            if (mmd_chart_starts_with_at(p, p->pos, "<<")) {
                char *text = NULL;
                MmdSpan span, text_span;
                MmdStatus ast = class_parse_annotation(p, &text, &span, &text_span); if (ast != MMD_OK) return mmd_chart_fail(p, ast, p->pos, p->pos, ast == MMD_NO_MEMORY ? "out of memory" : (ast == MMD_LIMIT ? "annotation text too long" : "invalid annotation"));
                if (!text) return mmd_chart_fail(p, MMD_NO_MEMORY, p->pos, p->pos, "out of memory");
                st = mmd_class_add_annotation(b, node, text, span, text_span);
                if (st != MMD_OK) return st;
                continue;
            }
            st = class_parse_member(b, node);
            if (st != MMD_OK) return st;
        }
        b->nodes[node].declaration_span.begin = stmt_begin;
        b->nodes[node].declaration_span.end = p->pos;
    } else {
        b->nodes[node].declaration_span.begin = stmt_begin;
        b->nodes[node].declaration_span.end = p->pos;
    }
    mmd_chart_skip_spaces(p);
    if (p->pos < p->len) {
        char c = p->s[p->pos];
        if (!(c == '\n' || c == '\r' || c == ';' || c == '}' || c == '%')) {
            return mmd_chart_fail(p, MMD_SYNTAX, stmt_begin, p->pos, "invalid class statement");
        }
    }
    return MMD_OK;

}

/* CONTINUE_CLASS_P1 */

static size_t class_find_namespace(ClassBuilder *b, const char *path, size_t len) {
    if (!path) return SIZE_MAX;
    for (size_t i = 0; i < b->namespace_count; i++) {
        const char *p = b->namespaces[i].path;
        if (p && strlen(p) == len && memcmp(p, path, len) == 0) return i;
    }
    return SIZE_MAX;
}

static MmdStatus class_add_namespace(ClassBuilder *b, char *path, char *display_name, size_t parent, int implicit, MmdSpan id_span, MmdSpan label_span, MmdSpan declaration_span, size_t *out) {
    if (!path) return MMD_NO_MEMORY;
    if (b->namespace_count >= MMD_MAX_CLASS_NAMESPACES) { free(path); free(display_name); return MMD_LIMIT; }
    if (b->namespace_count >= b->namespace_cap) {
        void *n = class_grow(b->namespaces, b->namespace_cap, sizeof(MmdClassNamespace));
        if (!n) { free(path); free(display_name); return MMD_NO_MEMORY; }
        b->namespaces = (MmdClassNamespace *)n;
        b->namespace_cap = b->namespace_cap ? b->namespace_cap * 2 : 8;
    }
    MmdClassNamespace *ns = &b->namespaces[b->namespace_count];
    ns->path = path; ns->display_name = display_name; ns->parent = parent; ns->implicit = implicit;
    ns->id_span = id_span; ns->label_span = label_span; ns->declaration_span = declaration_span;
    if (out) *out = b->namespace_count;
    b->namespace_count++;
    return MMD_OK;
}

static MmdStatus class_namespace_ensure_path(ClassBuilder *b, char *full_path, char *display_name, MmdSpan id_span, MmdSpan label_span, size_t stmt_begin, size_t stmt_end, size_t *out) {
    if (!full_path) return MMD_NO_MEMORY;
    size_t total = strlen(full_path);
    size_t parent = SIZE_MAX, idx = SIZE_MAX;
    size_t start = 0;
    char *disp = display_name;
    while (1) {
        size_t i = start;
        while (i < total && full_path[i] != '.') i++;
        char *seg = (char *)malloc(i - start + 1);
        if (!seg) { free(full_path); free(disp); return MMD_NO_MEMORY; }
        memcpy(seg, full_path + start, i - start); seg[i - start] = 0;
        idx = class_find_namespace(b, full_path, i);
        if (idx == SIZE_MAX) {
            char *path = (char *)malloc(i + 1);
            if (!path) { free(seg); free(full_path); free(disp); return MMD_NO_MEMORY; }
            memcpy(path, full_path, i); path[i] = 0;
            char *d = (i == total) ? disp : NULL;
            if (d) disp = NULL;
            MmdSpan ns_id = id_span;
            if (i != total) { ns_id.begin = stmt_begin; ns_id.end = stmt_begin; }
            MmdSpan decl = {stmt_begin, stmt_end};
            MmdStatus st = class_add_namespace(b, path, d, parent, (i == total) ? 0 : 1, ns_id, label_span, decl, &idx);
            if (st != MMD_OK) { free(seg); free(full_path); free(disp); return st; }
        } else if (i == total) {
            if (disp) { free((void *)b->namespaces[idx].display_name); b->namespaces[idx].display_name = disp; disp = NULL; }
            b->namespaces[idx].implicit = 0;
            b->namespaces[idx].declaration_span.begin = stmt_begin;
            b->namespaces[idx].declaration_span.end = stmt_end;
            if (id_span.begin != id_span.end) b->namespaces[idx].id_span = id_span;
        }
        free(seg);
        parent = idx;
        if (i >= total) break;
        start = i + 1;
    }
    free(full_path); free(disp);
    if (out) *out = idx;
    return MMD_OK;
}

static MmdStatus class_parse_namespace(ClassBuilder *b) {
    MmdChartParser *p = &b->p;
    size_t stmt_begin = p->pos;
    p->pos += 9;
    mmd_chart_skip_spaces(p);
    char *raw = NULL;
    MmdSpan id_span = {0,0};
    if (p->pos < p->len && p->s[p->pos] == '"') {
        if (!class_parse_quoted(p, &raw, &id_span) || !raw) return mmd_chart_fail(p, MMD_SYNTAX, p->pos, mmd_chart_line_end_at(p, p->pos), "invalid namespace id");
    } else {
        size_t begin = p->pos, seg_end = 0;
        char *seg = NULL;
        if (!class_scan_id_safe(p, &seg_end, &seg) || !seg) return mmd_chart_fail(p, MMD_SYNTAX, p->pos, mmd_chart_line_end_at(p, p->pos), "invalid namespace id");
        raw = seg; id_span.begin = begin; id_span.end = seg_end;
        while (p->pos < p->len && p->s[p->pos] == '.') {
            p->pos++;
            if (!class_scan_id_safe(p, &seg_end, &seg) || !seg) { free(raw); return mmd_chart_fail(p, MMD_SYNTAX, p->pos, mmd_chart_line_end_at(p, p->pos), "invalid namespace id"); }
            size_t old = strlen(raw), add = strlen(seg);
            char *joined = (char *)malloc(old + 1 + add + 1);
            if (!joined) { free(raw); free(seg); return MMD_NO_MEMORY; }
            memcpy(joined, raw, old); joined[old] = '.'; memcpy(joined + old + 1, seg, add); joined[old + 1 + add] = 0;
            free(raw); free(seg); raw = joined; id_span.end = seg_end;
        }
    }
    if (!raw || raw[0] == 0) { free(raw); return mmd_chart_fail(p, MMD_SYNTAX, stmt_begin, p->pos, "invalid namespace id"); }
    if (b->current_namespace != SIZE_MAX && b->namespaces[b->current_namespace].path) {
        const char *prefix = b->namespaces[b->current_namespace].path;
        size_t plen = strlen(prefix), rlen = strlen(raw);
        int need_prefix = 1;
        if (rlen > plen && memcmp(raw, prefix, plen) == 0 && raw[plen] == '.') need_prefix = 0;
        if (need_prefix) {
            char *joined = (char *)malloc(plen + 1 + rlen + 1);
            if (!joined) { free(raw); return MMD_NO_MEMORY; }
            memcpy(joined, prefix, plen); joined[plen] = '.'; memcpy(joined + plen + 1, raw, rlen); joined[plen + 1 + rlen] = 0;
            free(raw); raw = joined;
        }
    }
    char *display = NULL;
    MmdSpan label_span = {0,0};
    mmd_chart_skip_spaces(p);
    if (p->pos < p->len && p->s[p->pos] == '[') {
        p->pos++;
        mmd_chart_skip_spaces(p);
        if (p->pos < p->len && p->s[p->pos] == '"') {
            MmdStatus dst = class_parse_quoted_display(p, &display, &label_span);
            if (dst != MMD_OK || !display) { free(raw); return mmd_chart_fail(p, dst == MMD_OK ? MMD_SYNTAX : dst, p->pos, mmd_chart_line_end_at(p, p->pos), "invalid namespace display"); }
        } else {
            size_t begin = p->pos;
            while (p->pos < p->len && p->s[p->pos] != ']') p->pos++;
            if (p->pos >= p->len) { free(raw); return mmd_chart_fail(p, MMD_SYNTAX, begin, p->pos, "unclosed namespace display"); }
            size_t end = p->pos;
            while (end > begin && (p->s[end - 1] == ' ' || p->s[end - 1] == 9)) end--;
            if (begin < end) {
                int markdown = mmd_chart_label_is_markdown(p->s, begin, end); MmdStatus dst = mmd_chart_copy_display_checked(p, begin, end, markdown, &display); if (dst != MMD_OK) { free(raw); return mmd_chart_fail(p, dst, begin, end, dst == MMD_NO_MEMORY ? "out of memory" : "namespace display too long"); }
            }
            label_span.begin = begin; label_span.end = end;
        }
        mmd_chart_skip_spaces(p);
        if (p->pos >= p->len || p->s[p->pos] != ']') { free(raw); free(display); return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "missing namespace display close"); }
        p->pos++;
        label_span.end = p->pos;
    }
    size_t ns = SIZE_MAX;
    MmdStatus st = class_namespace_ensure_path(b, raw, display, id_span, label_span, stmt_begin, p->pos, &ns);
    if (st != MMD_OK) return st;
    mmd_chart_skip_spaces(p);
    if (p->pos < p->len && p->s[p->pos] == '{') {
        if (b->namespace_depth >= 16) return mmd_chart_fail(p, MMD_LIMIT, p->pos, p->pos + 1, "namespace nesting too deep");
        b->namespace_stack[b->namespace_depth++] = b->current_namespace;
        b->current_namespace = ns;
        p->pos++;
        return MMD_OK;
    }
    b->current_namespace = ns;
    return MMD_OK;
}

/* CONTINUE_CLASS_P1 */

static char *class_dup_str(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *r = (char *)malloc(n);
    if (r) memcpy(r, s, n);
    return r;
}

static void class_free_names(char **names, size_t count) {
    if (!names) return;
    for (size_t i = 0; i < count; i++) free(names[i]);
    free(names);
}

static void class_free_attrs(MmdAttribute *attrs, size_t count) {
    if (!attrs) return;
    for (size_t i = 0; i < count; i++) {
        free((void *)attrs[i].key);
        free((void *)attrs[i].value);
    }
    free(attrs);
}

static MmdStatus class_dup_attrs(const MmdAttribute *src, size_t count, MmdAttribute **out) {
    if (!out) return MMD_INVALID_ARGUMENT;
    if (count == 0) { *out = NULL; return MMD_OK; }
    MmdAttribute *a = (MmdAttribute *)malloc(count * sizeof(MmdAttribute));
    if (!a) return MMD_NO_MEMORY;
    for (size_t i = 0; i < count; i++) {
        a[i].key = class_dup_str(src[i].key);
        a[i].value = class_dup_str(src[i].value);
        if (!a[i].key || !a[i].value) {
            for (size_t j = 0; j <= i; j++) {
                free((void *)a[j].key);
                free((void *)a[j].value);
            }
            free(a);
            return MMD_NO_MEMORY;
        }
        a[i].kind = src[i].kind;
        a[i].quoted = src[i].quoted;
        a[i].span = src[i].span;
    }
    *out = a;
    return MMD_OK;
}

static MmdStatus class_add_class_def(ClassBuilder *b, char *name, MmdAttribute *attrs, size_t attr_count, MmdSpan span, size_t *out) {
    if (!name) { class_free_attrs(attrs, attr_count); return MMD_NO_MEMORY; }
    if (class_annotation_note_style_total(b) >= MMD_MAX_CLASS_ANNOTATION_NOTES_STYLE) {
        free(name);
        class_free_attrs(attrs, attr_count);
        return MMD_LIMIT;
    }
    if (b->class_def_count >= b->class_def_cap) {
        void *n = class_grow(b->class_defs, b->class_def_cap, sizeof(MmdClassDef));
        if (!n) { free(name); class_free_attrs(attrs, attr_count); return MMD_NO_MEMORY; }
        b->class_defs = (MmdClassDef *)n;
        b->class_def_cap = b->class_def_cap ? b->class_def_cap * 2 : 8;
    }
    MmdClassDef *d = &b->class_defs[b->class_def_count];
    d->name = name;
    d->attributes = attrs;
    d->attribute_count = attr_count;
    d->span = span;
    if (out) *out = b->class_def_count;
    b->class_def_count++;
    return MMD_OK;
}

static MmdStatus class_add_style_assignment(ClassBuilder *b, char *class_name, char *target, size_t target_index, MmdSpan span, size_t *out) {
    if (!target) { free(class_name); return MMD_NO_MEMORY; }
    if (class_annotation_note_style_total(b) >= MMD_MAX_CLASS_ANNOTATION_NOTES_STYLE) {
        free(class_name);
        free(target);
        return MMD_LIMIT;
    }
    if (b->style_assignment_count >= b->style_assignment_cap) {
        void *n = class_grow(b->style_assignments, b->style_assignment_cap, sizeof(MmdClassStyleAssignment));
        if (!n) { free(class_name); free(target); return MMD_NO_MEMORY; }
        b->style_assignments = (MmdClassStyleAssignment *)n;
        b->style_assignment_cap = b->style_assignment_cap ? b->style_assignment_cap * 2 : 8;
    }
    MmdClassStyleAssignment *s = &b->style_assignments[b->style_assignment_count];
    s->class_name = class_name;
    s->target = target;
    s->target_index = target_index;
    s->class_def_index = SIZE_MAX;
    s->span = span;
    if (out) *out = b->style_assignment_count;
    b->style_assignment_count++;
    return MMD_OK;
}

static MmdStatus class_parse_name_list(ClassBuilder *b, char ***out_names, size_t *out_count) {
    MmdChartParser *p = &b->p;
    char **names = NULL;
    size_t count = 0, cap = 0;
    while (1) {
        mmd_chart_skip_spaces(p);
        char *id = NULL;
        size_t id_end = 0;
        if (!class_scan_id_safe(p, &id_end, &id) || !id) {
            class_free_names(names, count);
            return MMD_SYNTAX;
        }
        if (count >= cap) {
            void *n = class_grow(names, cap, sizeof(char *));
            if (!n) { free(id); class_free_names(names, count); return MMD_NO_MEMORY; }
            names = (char **)n;
            cap = cap ? cap * 2 : 8;
        }
        names[count++] = id;
        mmd_chart_skip_spaces(p);
        if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; continue; }
        break;
    }
    *out_names = names;
    *out_count = count;
    return MMD_OK;
}

static MmdStatus class_parse_css_attrs(ClassBuilder *b, MmdAttribute **out_attrs, size_t *out_count) {
    MmdChartParser *p = &b->p;
    size_t line_end = mmd_chart_line_end_at(p, p->pos);
    *out_attrs = NULL;
    *out_count = 0;
    MmdAttribute *attrs = NULL;
    size_t count = 0, cap = 0;
    while (p->pos < line_end) {
        mmd_chart_skip_spaces(p);
        if (p->pos >= line_end) break;
        size_t begin = p->pos;
        int q = 0, paren = 0, bs = 0;
        size_t colon = SIZE_MAX;
        while (p->pos < line_end) {
            char c = p->s[p->pos];
            if (bs) { bs = 0; p->pos++; continue; }
            if (c == '\\') { bs = 1; p->pos++; continue; }
            if (q) { if (c == q) q = 0; p->pos++; continue; }
            if (c == '"' || c == '\'') { q = c; p->pos++; continue; }
            if (c == '(') { paren++; p->pos++; continue; }
            if (c == ')') { if (paren) paren--; p->pos++; continue; }
            if (paren == 0 && c == ':') { if (colon == SIZE_MAX) colon = p->pos; p->pos++; continue; }
            if (paren == 0 && (c == ',' || c == ';')) break;
            p->pos++;
        }
        size_t end = p->pos;
        while (end > begin && (p->s[end - 1] == ' ' || p->s[end - 1] == '\t')) end--;
        if (begin < end) {
            if (colon == SIZE_MAX || colon >= end) {
                class_free_attrs(attrs, count);
                return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "invalid style property");
            }
            size_t ks = begin, ke = colon;
            while (ks < ke && (p->s[ks] == ' ' || p->s[ks] == '\t')) ks++;
            while (ke > ks && (p->s[ke - 1] == ' ' || p->s[ke - 1] == '\t')) ke--;
            size_t vs = colon + 1, ve = end;
            while (vs < ve && (p->s[vs] == ' ' || p->s[vs] == '\t')) vs++;
            while (ve > vs && (p->s[ve - 1] == ' ' || p->s[ve - 1] == '\t')) ve--;
            char *key = class_dup(p, ks, ke);
            char *val = class_dup(p, vs, ve);
            if (!key || !val) {
                free(key);
                free(val);
                class_free_attrs(attrs, count);
                return MMD_NO_MEMORY;
            }
            int quoted = 0;
            if (ve - vs >= 2 && ((p->s[vs] == '"' && p->s[ve - 1] == '"') || (p->s[vs] == '\'' && p->s[ve - 1] == '\''))) quoted = 1;
            MmdAttributeKind kind = MMD_ATTR_STRING;
            if (!quoted) {
                int num = 1;
                for (size_t i = vs; i < ve; i++) {
                    char c = p->s[i];
                    if (!(c == '-' || c == '+' || c == '.' || (c >= '0' && c <= '9'))) { num = 0; break; }
                }
                if (num && vs < ve) kind = MMD_ATTR_NUMBER;
                else if (ve - vs == 4 && memcmp(p->s + vs, "true", 4) == 0) kind = MMD_ATTR_BOOL;
                else if (ve - vs == 5 && memcmp(p->s + vs, "false", 5) == 0) kind = MMD_ATTR_BOOL;
                else kind = MMD_ATTR_NAME;
            }
            if (count >= cap) {
                void *n = class_grow(attrs, cap, sizeof(MmdAttribute));
                if (!n) { free(key); free(val); class_free_attrs(attrs, count); return MMD_NO_MEMORY; }
                attrs = (MmdAttribute *)n;
                cap = cap ? cap * 2 : 8;
            }
            attrs[count].key = key;
            attrs[count].value = val;
            attrs[count].kind = kind;
            attrs[count].quoted = quoted;
            attrs[count].span.begin = begin;
            attrs[count].span.end = end;
            count++;
        }
        if (p->pos < line_end && p->s[p->pos] == ';') break;
        if (p->pos < line_end && p->s[p->pos] == ',') p->pos++;
    }
    *out_attrs = attrs;
    *out_count = count;
    return MMD_OK;
}

static int class_parse_operator(MmdChartParser *p, MmdClassMarker *left, MmdClassMarker *right, MmdClassLineKind *line, MmdSpan *op_span) {
    size_t begin = p->pos;
    *left = MMD_CLASS_MARKER_NONE; *right = MMD_CLASS_MARKER_NONE; *line = MMD_CLASS_LINE_SOLID;
    if (mmd_chart_starts_with_at(p, p->pos, "<|")) { *left = MMD_CLASS_MARKER_TRIANGLE; p->pos += 2; }
    else if (p->pos < p->len && p->s[p->pos] == '<') { *left = MMD_CLASS_MARKER_ARROW; p->pos++; }
    else if (p->pos < p->len && p->s[p->pos] == '*') { *left = MMD_CLASS_MARKER_COMPOSITION; p->pos++; }
    else if (p->pos < p->len && p->s[p->pos] == 'o') { *left = MMD_CLASS_MARKER_AGGREGATION; p->pos++; }
    if (mmd_chart_starts_with_at(p, p->pos, "--")) { *line = MMD_CLASS_LINE_SOLID; p->pos += 2; }
    else if (mmd_chart_starts_with_at(p, p->pos, "..")) { *line = MMD_CLASS_LINE_DOTTED; p->pos += 2; }
    else return 0;
    if (mmd_chart_starts_with_at(p, p->pos, "|>")) { *right = MMD_CLASS_MARKER_TRIANGLE; p->pos += 2; }
    else if (p->pos < p->len && p->s[p->pos] == '>') { *right = MMD_CLASS_MARKER_ARROW; p->pos++; }
    else if (p->pos < p->len && p->s[p->pos] == '*') { *right = MMD_CLASS_MARKER_COMPOSITION; p->pos++; }
    else if (p->pos < p->len && p->s[p->pos] == 'o') { *right = MMD_CLASS_MARKER_AGGREGATION; p->pos++; }
    op_span->begin = begin; op_span->end = p->pos; return 1;
}

static size_t class_find_normal(ClassBuilder *b, const char *id) {
    if (!id) return SIZE_MAX;
    for (size_t i = 0; i < b->node_count; i++) {
        if (b->nodes[i].kind != MMD_CLASS_NODE_LOLLIPOP && strcmp(b->nodes[i].id, id) == 0) return i;
    }
    return SIZE_MAX;
}

static MmdStatus class_ensure_normal(ClassBuilder *b, char *id, size_t begin, size_t end, size_t *out) {
    size_t idx = class_find_normal(b, id);
    if (idx != SIZE_MAX) { free(id); if (out) *out = idx; return MMD_OK; }
    return mmd_class_add_node(b, id, begin, end, MMD_CLASS_NODE_NORMAL, (b->current_namespace == SIZE_MAX) ? (((size_t)-1) - 1) : b->current_namespace, out);}

static MmdStatus class_add_endpoint(ClassBuilder *b, char *id, int lollipop, size_t begin, size_t end, size_t *out) {
    if (!id) return MMD_NO_MEMORY;
    if (lollipop) return mmd_class_add_node(b, id, begin, end, MMD_CLASS_NODE_LOLLIPOP, SIZE_MAX, out);
    return class_ensure_normal(b, id, begin, end, out);
}

MmdStatus class_parse_relation(ClassBuilder *b) {
    MmdChartParser *p = &b->p;
    size_t save = p->pos, stmt_begin = p->pos;
    char *left_id = NULL, *right_id = NULL, *left_mult = NULL, *right_mult = NULL, *label = NULL;
    MmdSpan left_id_span = {0,0}, right_id_span = {0,0}, left_mult_span = {0,0}, right_mult_span = {0,0}, label_span = {0,0}, op_span = {0,0};
    MmdClassMarker left_marker = MMD_CLASS_MARKER_NONE, right_marker = MMD_CLASS_MARKER_NONE;
    MmdClassLineKind line = MMD_CLASS_LINE_SOLID;
    size_t left_node = SIZE_MAX, right_node = SIZE_MAX;
    int left_lollipop = 0, right_lollipop = 0;
    if (!class_scan_id_safe(p, &left_id_span.end, &left_id)) { p->pos = save; if (p->diag && p->diag->message && strcmp(p->diag->message, "out of memory") == 0) return mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); return MMD_OK; }
    if (!left_id) { p->pos = save; return MMD_NO_MEMORY; }
    left_id_span.begin = save;
    mmd_chart_skip_spaces(p);
    if (p->pos + 1 < p->len && p->s[p->pos] == '(' && p->s[p->pos + 1] == ')') { left_lollipop = 1; p->pos += 2; mmd_chart_skip_spaces(p); }
    if (p->pos < p->len && p->s[p->pos] == 34) {
        if (!class_parse_quoted(p, &left_mult, &left_mult_span) || !left_mult) { free(left_id); p->pos = save; if (p->diag && p->diag->message && strcmp(p->diag->message, "out of memory") == 0) return mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); return MMD_OK; }
        mmd_chart_skip_spaces(p);
    }
    if (!class_parse_operator(p, &left_marker, &right_marker, &line, &op_span)) { free(left_id); free(left_mult); p->pos = save; return MMD_OK; }
    mmd_chart_skip_spaces(p);
    if (p->pos < p->len && p->s[p->pos] == 34) {
        if (!class_parse_quoted(p, &right_mult, &right_mult_span) || !right_mult) { free(left_id); free(left_mult); p->pos = save; if (p->diag && p->diag->message && strcmp(p->diag->message, "out of memory") == 0) return mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); return MMD_OK; }
        mmd_chart_skip_spaces(p);
    }
    if (p->pos + 1 < p->len && p->s[p->pos] == '(' && p->s[p->pos + 1] == ')') { right_lollipop = 1; p->pos += 2; mmd_chart_skip_spaces(p); }
    size_t right_begin = p->pos;
    if (!class_scan_id_safe(p, &right_id_span.end, &right_id)) { free(left_id); free(left_mult); free(right_mult); p->pos = save; if (p->diag && p->diag->message && strcmp(p->diag->message, "out of memory") == 0) return mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory"); return MMD_OK; }
    if (!right_id) { free(left_id); free(left_mult); free(right_mult); p->pos = save; return MMD_NO_MEMORY; }
    right_id_span.begin = right_begin;
    size_t right_end = p->pos;
    size_t stmt_end = right_end;
    mmd_chart_skip_spaces(p);
    if (p->pos < p->len && p->s[p->pos] == ':') {
        p->pos++; mmd_chart_skip_spaces(p);
        size_t lb = p->pos;
        size_t le = mmd_chart_line_end_at(p, lb);
        int in_quote = 0; char quote = 0;
        for (size_t i = lb; i < le; i++) {
            char c = p->s[i];
            if (in_quote) { if (c == quote) in_quote = 0; continue; }
            if (c == 34 || c == 39) { in_quote = 1; quote = c; continue; }
            if (c == ';') { le = i; break; }
        }
        while (le > lb && (p->s[le - 1] == ' ' || p->s[le - 1] == 9)) le--;
        if (lb < le) { label = class_dup(p, lb, le); if (!label) { free(left_id); free(left_mult); free(right_mult); free(right_id); p->pos = save; return MMD_NO_MEMORY; } label_span.begin = lb; label_span.end = le; stmt_end = le; }
        p->pos = le; if (p->pos < p->len && p->s[p->pos] == ';') p->pos++;
    }
    MmdStatus st = class_add_endpoint(b, left_id, left_lollipop, stmt_begin, left_id_span.end, &left_node);
    if (st != MMD_OK) { free(left_mult); free(right_mult); free(label); free(right_id); return st; }
    left_id = NULL;
    st = class_add_endpoint(b, right_id, right_lollipop, right_id_span.begin, right_id_span.end, &right_node);
    if (st != MMD_OK) { free(left_mult); free(right_mult); free(label); return st; }
    right_id = NULL;    MmdSpan span; span.begin = stmt_begin; span.end = stmt_end;
    st = mmd_class_add_relation(b, left_node, right_node, line, left_marker, right_marker, left_mult, right_mult, label, span, op_span, left_id_span, right_id_span, left_mult_span, right_mult_span, label_span);
    if (st != MMD_OK) return st;
    return MMD_OK;
}

static int class_keyword_at(const MmdChartParser *p, const char *kw) {
    size_t n = strlen(kw);
    if (!mmd_chart_starts_with_at(p, p->pos, kw)) return 0;
    size_t after = p->pos + n;
    if (after < p->len && class_is_id_char((unsigned char)p->s[after])) return 0;
    return 1;
}

static MmdStatus class_parse_style(ClassBuilder *b) {
    MmdChartParser *p = &b->p;
    size_t stmt_begin = p->pos;
    p->pos += 5;
    mmd_chart_skip_spaces(p);
    char **targets = NULL;
    size_t target_count = 0;
    MmdStatus st = class_parse_name_list(b, &targets, &target_count);
    if (st != MMD_OK) return st;
    mmd_chart_skip_spaces(p);
    MmdAttribute *attrs = NULL;
    size_t attr_count = 0;
    st = class_parse_css_attrs(b, &attrs, &attr_count);
    if (st != MMD_OK) { class_free_names(targets, target_count); return st; }
    size_t stmt_end = p->pos;
    while (stmt_end > stmt_begin && (p->s[stmt_end - 1] == ' ' || p->s[stmt_end - 1] == 9)) stmt_end--;
    MmdSpan span; span.begin = stmt_begin; span.end = stmt_end;
    for (size_t i = 0; i < target_count; i++) {
        char *def_name = class_dup_str(targets[i]);
        if (!def_name) { class_free_attrs(attrs, attr_count); class_free_names(targets, target_count); return MMD_NO_MEMORY; }
        MmdAttribute *copy = NULL;
        if (attr_count == 0) {
            copy = NULL;
        } else if (i + 1 < target_count) {
            st = class_dup_attrs(attrs, attr_count, &copy);
            if (st != MMD_OK) { free(def_name); class_free_attrs(attrs, attr_count); class_free_names(targets, target_count); return st; }
        } else {
            copy = attrs;
        }
        st = class_add_class_def(b, def_name, copy, attr_count, span, NULL);
        if (st != MMD_OK) {
            if (copy != attrs) class_free_attrs(attrs, attr_count);
            class_free_names(targets, target_count);
            return st;
        }
        char *cname = class_dup_str(targets[i]);
        char *target = class_dup_str(targets[i]);
        if (!cname || !target) {
            free(cname);
            free(target);
            class_free_names(targets, target_count);
            return MMD_NO_MEMORY;
        }
        st = class_add_style_assignment(b, cname, target, SIZE_MAX, span, NULL);
        if (st != MMD_OK) {
            class_free_names(targets, target_count);
            return st;
        }
    }
    class_free_names(targets, target_count);
    return MMD_OK;
}

static MmdStatus class_resolve_style_assignments(ClassBuilder *b) {
    MmdChartParser *p = &b->p;
    for (size_t i = 0; i < b->style_assignment_count; i++) {
        MmdClassStyleAssignment *s = &b->style_assignments[i];
        if (s->target_index == SIZE_MAX) {
            size_t node = class_find_normal(b, s->target);
            if (node == SIZE_MAX) {
                return mmd_chart_fail(p, MMD_SYNTAX, s->span.begin, s->span.end, "undefined style target");
            }
            s->target_index = node;
        }
        s->class_def_index = SIZE_MAX;
        for (size_t j = 0; j < b->class_def_count; j++) {
            if (b->class_defs[j].name && s->class_name && strcmp(b->class_defs[j].name, s->class_name) == 0) {
                s->class_def_index = j;
                break;
            }
        }
    }
    return MMD_OK;
}

static MmdStatus class_parse_classdef(ClassBuilder *b) {
    MmdChartParser *p = &b->p;
    size_t stmt_begin = p->pos;
    p->pos += 8;
    mmd_chart_skip_spaces(p);
    char **names = NULL;
    size_t name_count = 0;
    MmdStatus st = class_parse_name_list(b, &names, &name_count);
    if (st != MMD_OK) return st;
    mmd_chart_skip_spaces(p);
    MmdAttribute *attrs = NULL;
    size_t attr_count = 0;
    st = class_parse_css_attrs(b, &attrs, &attr_count);
    if (st != MMD_OK) { class_free_names(names, name_count); return st; }
    size_t stmt_end = p->pos;
    if (stmt_end < p->len && p->s[stmt_end] == ';') stmt_end--;
    while (stmt_end > stmt_begin && (p->s[stmt_end - 1] == ' ' || p->s[stmt_end - 1] == 9)) stmt_end--;
    MmdSpan span; span.begin = stmt_begin; span.end = stmt_end;
    if (p->pos < p->len && p->s[p->pos] == ';') p->pos++;
    for (size_t i = 0; i < name_count; i++) {
        MmdAttribute *copy = NULL;
        if (i + 1 < name_count) {
            st = class_dup_attrs(attrs, attr_count, &copy);
            if (st != MMD_OK) { class_free_attrs(attrs, attr_count); class_free_names(names, name_count); return st; }
        } else {
            copy = attrs;
        }
        st = class_add_class_def(b, names[i], copy, attr_count, span, NULL);
        names[i] = NULL;
        if (st != MMD_OK) {
            if (copy != attrs) class_free_attrs(attrs, attr_count);
            class_free_names(names, name_count);
            return st;
        }
    }
    class_free_names(names, name_count);
    return MMD_OK;
}

static MmdStatus class_parse_class_assignment(ClassBuilder *b) {
    MmdChartParser *p = &b->p;
    size_t stmt_begin = p->pos;
    p->pos += 5;
    mmd_chart_skip_spaces(p);
    char **targets = NULL;
    size_t target_count = 0;
    MmdStatus st = class_parse_name_list(b, &targets, &target_count);
    if (st != MMD_OK) return st;
    mmd_chart_skip_spaces(p);
    char **names = NULL;
    size_t name_count = 0;
    st = class_parse_name_list(b, &names, &name_count);
    if (st != MMD_OK) { class_free_names(targets, target_count); return st; }
    size_t stmt_end = p->pos;
    while (stmt_end > stmt_begin && (p->s[stmt_end - 1] == ' ' || p->s[stmt_end - 1] == 9)) stmt_end--;
    MmdSpan span; span.begin = stmt_begin; span.end = stmt_end;
    for (size_t ti = 0; ti < target_count; ti++) {
        for (size_t ni = 0; ni < name_count; ni++) {
            char *target = class_dup_str(targets[ti]);
            char *cname = class_dup_str(names[ni]);
            if (!target || !cname) {
                free(target);
                free(cname);
                class_free_names(targets, target_count);
                class_free_names(names, name_count);
                return MMD_NO_MEMORY;
            }
            st = class_add_style_assignment(b, cname, target, SIZE_MAX, span, NULL);
            if (st != MMD_OK) {
                class_free_names(targets, target_count);
                class_free_names(names, name_count);
                return st;
            }
        }
    }
    class_free_names(targets, target_count);
    class_free_names(names, name_count);
    return MMD_OK;
}

static MmdStatus class_parse_class_statement(ClassBuilder *b) {
    MmdChartParser *p = &b->p;
    if (!mmd_chart_starts_with_at(p, p->pos, "class")) return MMD_OK;
    size_t after = p->pos + 5;
    if (after < p->len && class_is_id_char((unsigned char)p->s[after])) return MMD_OK;
    size_t save = p->pos;
    p->pos = after;
    mmd_chart_skip_spaces(p);
    size_t id_end = 0;
    char *id = NULL;
    if (!class_scan_id_safe(p, &id_end, &id) || !id) {
        free(id);
        p->pos = save;
        return class_parse_class(b);
    }
    mmd_chart_skip_spaces(p);
    int assignment = 0;
    if (p->pos < p->len) {
        unsigned char c = (unsigned char)p->s[p->pos];
        if (c == ',') assignment = 1;
        else if (class_is_id_char(c)) assignment = 1;
    }
    free(id);
    p->pos = save;
    if (assignment) return class_parse_class_assignment(b);
    return class_parse_class(b);
}

static MmdStatus class_parse_impl(ClassBuilder *b, const char *utf8, size_t length, size_t header_pos, MmdClassDiagram **out, MmdDiagnostic *diag) {
    (void)out;
    MmdChartParser *p = &b->p;
    mmd_chart_parser_init(p, utf8, length, diag);
    b->current_namespace = SIZE_MAX;
    b->namespace_depth = 0;
    MmdStatus st = mmd_chart_validate_utf8(utf8, length);
    if (st != MMD_OK) return st;
    if (!mmd_chart_known_header_at(p, header_pos, "classDiagram")) {
        return mmd_chart_fail(p, MMD_SYNTAX, header_pos, header_pos + sizeof("classDiagram") - 1, "invalid classDiagram header");
    }
    p->pos = header_pos + sizeof("classDiagram") - 1;
    b->d.meta.header_span.begin = header_pos;
    b->d.meta.header_span.end = header_pos + sizeof("classDiagram") - 1;
    st = mmd_chart_parse_meta_lines(p, &b->d.meta);
    if (st != MMD_OK) return st;
    mmd_chart_take_frontmatter(p, &b->d.meta);

    while (p->pos < p->len) {
        mmd_chart_skip_spaces(p);
        if (p->pos < p->len && p->s[p->pos] == '\n') { p->pos++; continue; }
        if (p->pos < p->len && mmd_chart_starts_with_at(p, p->pos, "%%{")) {
            size_t end = mmd_chart_line_end_at(p, p->pos);
            return mmd_chart_fail(p, MMD_UNSUPPORTED, p->pos, end, "directive is not supported");
        }
        st = mmd_chart_skip_blank_and_comments(p);
        if (st != MMD_OK) return st;
        if (p->pos >= p->len) break;

        if (class_keyword_at(p, "click") || class_keyword_at(p, "link") || class_keyword_at(p, "callback")) {
            size_t end = mmd_chart_line_end_at(p, p->pos);
            return mmd_chart_fail(p, MMD_UNSUPPORTED, p->pos, end, "interaction is not supported");
        }
        if (class_keyword_at(p, "direction")) {
            st = class_parse_direction(b);
            if (st != MMD_OK) return st;
            continue;
        }
        if (class_keyword_at(p, "classDef")) {
            st = class_parse_classdef(b);
            if (st != MMD_OK) return st;
            continue;
        }
        if (class_keyword_at(p, "class")) {
            st = class_parse_class_statement(b);
            if (st != MMD_OK) return st;
            continue;
        }
        if (class_keyword_at(p, "note")) {
            st = class_parse_note(b);
            if (st != MMD_OK) return st;
            continue;
        }
        if (class_keyword_at(p, "annotation")) {
            st = class_parse_annotation_statement(b);
            if (st != MMD_OK) return st;
            continue;
        }
        if (p->pos < p->len && p->s[p->pos] == '}') {
            if (b->namespace_depth == 0) return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos + 1, "unexpected namespace close");
            size_t closed = b->current_namespace; b->current_namespace = b->namespace_stack[--b->namespace_depth]; b->namespaces[closed].declaration_span.end = p->pos + 1;
            p->pos++;
            continue;
        }
        if (class_keyword_at(p, "end")) {
            if (b->namespace_depth == 0) return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos + 3, "unexpected namespace close");
            size_t closed = b->current_namespace; b->current_namespace = b->namespace_stack[--b->namespace_depth]; b->namespaces[closed].declaration_span.end = p->pos + 3;
            p->pos += 3;
            continue;
        }
        if (class_keyword_at(p, "namespace")) {
            st = class_parse_namespace(b);
            if (st != MMD_OK) { return st; } continue;
        }
        if (class_keyword_at(p, "style")) {
            st = class_parse_style(b);
            if (st != MMD_OK) return st;
            continue;
        }

        if (p->pos < p->len && mmd_chart_starts_with_at(p, p->pos, "<<")) {
            st = class_parse_annotation_statement(b);
            if (st != MMD_OK) return st;
            continue;
        }
        size_t save = p->pos;
        size_t id_end = 0;
        char *id = NULL;
        if (!class_scan_id_safe(p, &id_end, &id)) {
            return mmd_chart_fail(p, MMD_SYNTAX, p->pos, mmd_chart_line_end_at(p, p->pos), "invalid statement");
        }
        mmd_chart_skip_spaces(p);
        if (mmd_chart_starts_with_at(p, p->pos, ":::")) {
            size_t node = 0;
            st = class_ensure_normal(b, id, save, id_end, &node);
            id = NULL;
            if (st != MMD_OK) return st;
            p->pos += 3;
            char *style_name = NULL;
            size_t style_end = 0;
            if (!class_scan_id_safe(p, &style_end, &style_name) || !style_name) {
                free(style_name);
                return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos, "expected style name");
            }
            char *target = class_dup_str(b->nodes[node].id);
            if (!target) {
                free(style_name);
                return MMD_NO_MEMORY;
            }
            MmdSpan assign_span;
            assign_span.begin = save;
            assign_span.end = p->pos;
            st = class_add_style_assignment(b, style_name, target, SIZE_MAX, assign_span, NULL);
            if (st != MMD_OK) return st;
            continue;
        }
        if (p->pos < p->len && p->s[p->pos] == ':') {
            size_t node = 0;
            st = class_ensure_normal(b, id, save, id_end, &node);
            id = NULL;
            if (st != MMD_OK) return st;
            p->pos++;
            mmd_chart_skip_spaces(p);
            st = class_parse_member(b, node);
            if (st != MMD_OK) return st;
            continue;
        }

        int looks_relation = 0;
        if (p->pos < p->len) {
            char c = p->s[p->pos];
            if (c == '"' || c == '(' || c == '<' || c == '*' || c == 'o') looks_relation = 1;
            if (mmd_chart_starts_with_at(p, p->pos, "--") || mmd_chart_starts_with_at(p, p->pos, "..")) looks_relation = 1;
        }
        if (looks_relation) {
            free(id);
            p->pos = save;
            st = class_parse_relation(b);
            if (st != MMD_OK) return st;
            if (p->pos == save) return mmd_chart_fail(p, MMD_SYNTAX, save, mmd_chart_line_end_at(p, save), "invalid relation");
            continue;
        }

        free(id);
        return mmd_chart_fail(p, MMD_SYNTAX, save, mmd_chart_line_end_at(p, save), "invalid statement");
    }
    if (b->namespace_depth != 0) {
        return mmd_chart_fail(p, MMD_UNCLOSED_BLOCK, p->pos, p->pos, "unclosed namespace");
    }
    st = class_resolve_note_targets(b);
    if (st != MMD_OK) return st;
    st = class_resolve_style_assignments(b);
    if (st != MMD_OK) return st;
    size_t explicit_base = ((size_t)-1) / 2;
    for (size_t i = 0; i < b->node_count; i++) {
        size_t ns = b->nodes[i].namespace_index;
        if (ns == ((size_t)-1) - 1 || ns == explicit_base) {
            b->nodes[i].namespace_index = SIZE_MAX;
        } else if (ns >= explicit_base && ns != SIZE_MAX) {
            b->nodes[i].namespace_index = ns - explicit_base - 1;
        }
    }
    return MMD_OK;
}