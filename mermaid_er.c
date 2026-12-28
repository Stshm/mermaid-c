#include "mermaid_parser.h"
#include "mermaid_chart_common.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>

typedef struct {
    char *id;
    char *class_name;
    MmdSpan first_span;
    MmdSpan id_span;
    MmdSpan class_span;
    size_t subgraph;
} ErPendingEndpoint;

typedef struct {
    ErPendingEndpoint left;
    ErPendingEndpoint right;
    MmdErRelation r;
} ErPendingRelation;

typedef struct {
    MmdErDiagram d;
    MmdChartParser p;
    MmdErEntity *entities; size_t entity_count, entity_cap;
    MmdErAttribute *attributes; size_t attribute_count, attribute_cap;
    MmdErRelation *relations; size_t relation_count, relation_cap;
    MmdErSubgraph *subgraphs; size_t subgraph_count, subgraph_cap;
    MmdClassDef *class_defs; size_t class_def_count, class_def_cap;
    MmdErStyleAssignment *style_assignments; size_t style_assignment_count, style_assignment_cap;
    ErPendingRelation *pending_relations; size_t pending_relation_count, pending_relation_cap;
    size_t current_subgraph;
    size_t subgraph_stack[16];
    size_t subgraph_depth;
} ErBuilder;

void mmd_er_free(MmdErDiagram *er_diagram);
static MmdStatus er_parse_impl(ErBuilder *b, const char *utf8, size_t length, size_t header_pos, MmdErDiagram **out, MmdDiagnostic *diag);
static void er_free_pending(ErBuilder *b);
static char *er_dup_str(const char *s);
static MmdStatus er_ensure_entity(ErBuilder *b, char *id, MmdSpan first_span, MmdSpan id_span, size_t subgraph, size_t *out);
static MmdStatus er_add_relation(ErBuilder *b, MmdErRelation *r, size_t *out);
static MmdStatus er_add_style_assignment(ErBuilder *b, char *class_name, char *target, size_t target_index, MmdSpan span, size_t *out);
static MmdStatus er_resolve_style_assignments(ErBuilder *b);
static MmdStatus er_resolve_pending_relations(ErBuilder *b);
static size_t er_find_entity(ErBuilder *b, const char *id);
static size_t er_find_subgraph(ErBuilder *b, const char *id);

static MmdStatus er_resolve_endpoint(ErBuilder *b, ErPendingEndpoint *ep, size_t *idx, MmdErEndpointKind *kind) {
    if (!ep || !ep->id || !idx || !kind) return MMD_SYNTAX;
    size_t sg = er_find_subgraph(b, ep->id);
    if (sg != SIZE_MAX) {
        *idx = sg;
        *kind = MMD_ER_ENDPOINT_SUBGRAPH;
        return MMD_OK;
    }
    size_t e = er_find_entity(b, ep->id);
    if (e != SIZE_MAX) {
        if (ep->first_span.begin < b->entities[e].first_span.begin) {
            b->entities[e].first_span = ep->first_span;
            b->entities[e].id_span = ep->id_span;
            /* Do not overwrite explicit subgraph membership. */
        }
        *idx = e;
        *kind = MMD_ER_ENDPOINT_ENTITY;
        return MMD_OK;
    }
    char *id = er_dup_str(ep->id);
    if (!id) return MMD_NO_MEMORY;
    MmdStatus st = er_ensure_entity(b, id, ep->first_span, ep->id_span, ep->subgraph, idx);
    if (st != MMD_OK) return st;
    *kind = MMD_ER_ENDPOINT_ENTITY;
    return MMD_OK;
}
static MmdStatus er_sort_entities_by_first_span(ErBuilder *b) {
    size_t n = b->entity_count;
    if (n <= 1) return MMD_OK;
    size_t *order = (size_t *)malloc(n * sizeof(size_t));
    if (!order) return MMD_NO_MEMORY;
    for (size_t i = 0; i < n; i++) order[i] = i;
    for (size_t i = 0; i < n; i++) {
        size_t best = i;
        for (size_t j = i + 1; j < n; j++) {
            if (b->entities[order[j]].first_span.begin < b->entities[order[best]].first_span.begin) best = j;
        }
        if (best != i) {
            size_t tmp = order[i];
            order[i] = order[best];
            order[best] = tmp;
        }
    }
    MmdErEntity *sorted = (MmdErEntity *)malloc(n * sizeof(MmdErEntity));
    if (!sorted) { free(order); return MMD_NO_MEMORY; }
    size_t *map = (size_t *)malloc(n * sizeof(size_t));
    if (!map) { free(order); free(sorted); return MMD_NO_MEMORY; }
    for (size_t new_idx = 0; new_idx < n; new_idx++) {
        size_t old_idx = order[new_idx];
        sorted[new_idx] = b->entities[old_idx];
        map[old_idx] = new_idx;
    }
    free(order);
    free(b->entities);
    b->entities = sorted;
    for (size_t i = 0; i < b->attribute_count; i++) {
        if (b->attributes[i].owner != SIZE_MAX) b->attributes[i].owner = map[b->attributes[i].owner];
    }
    for (size_t i = 0; i < b->style_assignment_count; i++) {
        if (b->style_assignments[i].target_index != SIZE_MAX) b->style_assignments[i].target_index = map[b->style_assignments[i].target_index];
    }
    for (size_t i = 0; i < b->pending_relation_count; i++) {
        ErPendingRelation *pr = &b->pending_relations[i];
        if (pr->r.left_kind == MMD_ER_ENDPOINT_ENTITY && pr->r.left != SIZE_MAX) pr->r.left = map[pr->r.left];
        if (pr->r.right_kind == MMD_ER_ENDPOINT_ENTITY && pr->r.right != SIZE_MAX) pr->r.right = map[pr->r.right];
    }
    free(map);
    return MMD_OK;
}

static MmdStatus er_resolve_pending_relations(ErBuilder *b) {
    for (size_t i = 0; i < b->pending_relation_count; i++) {
        ErPendingRelation *pr = &b->pending_relations[i];
        MmdStatus st = er_resolve_endpoint(b, &pr->left, &pr->r.left, &pr->r.left_kind);
        if (st != MMD_OK) return st;
        st = er_resolve_endpoint(b, &pr->right, &pr->r.right, &pr->r.right_kind);
        if (st != MMD_OK) return st;
    }
    MmdStatus st = er_sort_entities_by_first_span(b);
    if (st != MMD_OK) return st;
    for (size_t i = 0; i < b->pending_relation_count; i++) {
        ErPendingRelation *pr = &b->pending_relations[i];
        if (pr->left.class_name) {
            char *class_name = er_dup_str(pr->left.class_name);
            if (!class_name) return MMD_NO_MEMORY;
            char *target = er_dup_str(pr->left.id);
            if (!target) { free(class_name); return MMD_NO_MEMORY; }
            st = er_add_style_assignment(b, class_name, target, pr->r.left, pr->left.class_span, NULL);
            if (st != MMD_OK) return st;
        }
        if (pr->right.class_name) {
            char *class_name = er_dup_str(pr->right.class_name);
            if (!class_name) return MMD_NO_MEMORY;
            char *target = er_dup_str(pr->right.id);
            if (!target) { free(class_name); return MMD_NO_MEMORY; }
            st = er_add_style_assignment(b, class_name, target, pr->r.right, pr->right.class_span, NULL);
            if (st != MMD_OK) return st;
        }
        MmdErRelation rel = pr->r;
        rel.label = pr->r.label ? er_dup_str(pr->r.label) : NULL;
        if (pr->r.label && !rel.label) return MMD_NO_MEMORY;
        st = er_add_relation(b, &rel, NULL);
        if (st != MMD_OK) return st;
    }
    return MMD_OK;
}

static void er_free_contents(MmdErDiagram *d) {
    if (!d) return;
    free((void *)d->meta.title);
    free((void *)d->meta.acc_title);
    free((void *)d->meta.acc_descr);
    free((void *)d->meta.frontmatter);
    for (size_t i=0;i<d->entity_count;i++){ free((void*)d->entities[i].id); free((void*)d->entities[i].display_name); free((void*)d->entities[i].alias); }
    free((void*)d->entities);
    for (size_t i=0;i<d->attribute_count;i++){ free((void*)d->attributes[i].type); free((void*)d->attributes[i].name); free((void*)d->attributes[i].comment); }
    free((void*)d->attributes);
    for (size_t i=0;i<d->relation_count;i++) free((void*)d->relations[i].label);
    free((void*)d->relations);
    for (size_t i=0;i<d->subgraph_count;i++){ free((void*)d->subgraphs[i].id); free((void*)d->subgraphs[i].display_name); }
    free((void*)d->subgraphs);
    for (size_t i=0;i<d->class_def_count;i++){ free((void*)d->class_defs[i].name); for(size_t j=0;j<d->class_defs[i].attribute_count;j++){ free((void*)d->class_defs[i].attributes[j].key); free((void*)d->class_defs[i].attributes[j].value);} free((void*)d->class_defs[i].attributes); }
    free((void*)d->class_defs);
    for (size_t i=0;i<d->style_assignment_count;i++){ free((void*)d->style_assignments[i].class_name); free((void*)d->style_assignments[i].target); }
    free((void*)d->style_assignments);
}

MmdStatus mmd_er_parse(const char *utf8, size_t length, size_t header_pos, MmdErDiagram **out, MmdDiagnostic *diag) {
    if (out) *out = NULL;
    if (!utf8 || !out) {
        if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "invalid input"; }
        return MMD_SYNTAX;
    }
    ErBuilder b;
    memset(&b, 0, sizeof b);
    b.current_subgraph = SIZE_MAX;
    MmdStatus st = er_parse_impl(&b, utf8, length, header_pos, out, diag);
    if (st != MMD_OK) {
        b.d.entities = b.entities; b.d.entity_count = b.entity_count;
        b.d.attributes = b.attributes; b.d.attribute_count = b.attribute_count;
        b.d.relations = b.relations; b.d.relation_count = b.relation_count;
        b.d.subgraphs = b.subgraphs; b.d.subgraph_count = b.subgraph_count;
        b.d.class_defs = b.class_defs; b.d.class_def_count = b.class_def_count;
        b.d.style_assignments = b.style_assignments; b.d.style_assignment_count = b.style_assignment_count;
        er_free_contents(&b.d); er_free_pending(&b); if (diag) { if (st == MMD_NO_MEMORY) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } else if (!diag->message || diag->message[0] == '\0') { diag->span.begin = 0; diag->span.end = 0; diag->message = "parse failed"; } } if (diag && diag->message && strcmp(diag->message, "out of memory") == 0) { st = MMD_NO_MEMORY; diag->span.begin = 0; diag->span.end = 0; } return st;
    }
    st = er_resolve_pending_relations(&b);
    if (st != MMD_OK) {
        b.d.entities = b.entities; b.d.entity_count = b.entity_count;
        b.d.attributes = b.attributes; b.d.attribute_count = b.attribute_count;
        b.d.relations = b.relations; b.d.relation_count = b.relation_count;
        b.d.subgraphs = b.subgraphs; b.d.subgraph_count = b.subgraph_count;
        b.d.class_defs = b.class_defs; b.d.class_def_count = b.class_def_count;
        b.d.style_assignments = b.style_assignments; b.d.style_assignment_count = b.style_assignment_count;
        er_free_contents(&b.d); er_free_pending(&b); if (diag) { if (st == MMD_NO_MEMORY) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } else if (!diag->message || diag->message[0] == '\0') { diag->span.begin = 0; diag->span.end = 0; diag->message = "parse failed"; } } if (diag && diag->message && strcmp(diag->message, "out of memory") == 0) { st = MMD_NO_MEMORY; diag->span.begin = 0; diag->span.end = 0; } return st;
    }
    st = er_resolve_style_assignments(&b);
    if (st != MMD_OK) {
        b.d.entities = b.entities; b.d.entity_count = b.entity_count;
        b.d.attributes = b.attributes; b.d.attribute_count = b.attribute_count;
        b.d.relations = b.relations; b.d.relation_count = b.relation_count;
        b.d.subgraphs = b.subgraphs; b.d.subgraph_count = b.subgraph_count;
        b.d.class_defs = b.class_defs; b.d.class_def_count = b.class_def_count;
        b.d.style_assignments = b.style_assignments; b.d.style_assignment_count = b.style_assignment_count;
        er_free_contents(&b.d); er_free_pending(&b); if (diag) { if (st == MMD_NO_MEMORY) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } else if (!diag->message || diag->message[0] == '\0') { diag->span.begin = 0; diag->span.end = 0; diag->message = "parse failed"; } } if (diag && diag->message && strcmp(diag->message, "out of memory") == 0) { st = MMD_NO_MEMORY; diag->span.begin = 0; diag->span.end = 0; } return st;
    }
    b.d.entities = b.entities; b.d.entity_count = b.entity_count;
    b.d.attributes = b.attributes; b.d.attribute_count = b.attribute_count;
    b.d.relations = b.relations; b.d.relation_count = b.relation_count;
    b.d.subgraphs = b.subgraphs; b.d.subgraph_count = b.subgraph_count;
    b.d.class_defs = b.class_defs; b.d.class_def_count = b.class_def_count;
    b.d.style_assignments = b.style_assignments; b.d.style_assignment_count = b.style_assignment_count;
    MmdErDiagram *d = (MmdErDiagram *)malloc(sizeof *d);
    if (!d) { er_free_contents(&b.d); er_free_pending(&b); if (diag) { diag->span.begin = 0; diag->span.end = 0; diag->message = "out of memory"; } return MMD_NO_MEMORY; }
    memcpy(d, &b.d, sizeof *d);
    er_free_pending(&b);
    *out = d;
    return MMD_OK;
}

void mmd_er_free(MmdErDiagram *d) {
    if (!d) return;
    er_free_contents(d);
    free(d);
}
static void *er_grow(void *p, size_t cap, size_t size) {
    return realloc(p, (cap ? cap * 2 : 8) * size);
}

static char *er_dup(MmdChartParser *p, size_t begin, size_t end) {
    if (begin >= end) return NULL;
    size_t n = end - begin + 1;
    char *r = (char *)malloc(n);
    if (r) {
        memcpy(r, p->s + begin, end - begin);
        r[n - 1] = 0;
    }
    return r;
}

static char *er_dup_str(const char *s) {
    if (!s) return NULL;
    size_t n = strlen(s) + 1;
    char *r = (char *)malloc(n);
    if (r) memcpy(r, s, n);
    return r;
}

static int er_is_id_char(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c >= 0x80;
}

static int er_scan_id_safe(MmdChartParser *p, size_t *out_end, char **out) {
    size_t begin = p->pos;
    if (begin >= p->len) return 0;
    if (p->s[begin] == '"') {
        size_t end = begin + 1;
        while (end < p->len && p->s[end] != '"') end++;
        if (end >= p->len) return 0;
        *out_end = end + 1;
        *out = er_dup(p, begin + 1, end);
        if (!*out) {
            mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
            return 0;
        }
        p->pos = end + 1;
        return 1;
    }
    if (!er_is_id_char((unsigned char)p->s[begin])) return 0;
    size_t end = begin;
    while (end < p->len && er_is_id_char((unsigned char)p->s[end])) end++;
    *out_end = end;
    *out = er_dup(p, begin, end);
    if (!*out) {
        mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        return 0;
    }
    p->pos = end;
    return 1;
}

static int er_parse_quoted(MmdChartParser *p, char **out, MmdSpan *span) {
    if (p->pos >= p->len || p->s[p->pos] != '"') return 0;
    size_t begin = p->pos;
    size_t i = begin + 1;
    while (i < p->len && p->s[i] != '"') {
        if (p->s[i] == 92 && i + 1 < p->len) i++;
        i++;
    }
    if (i >= p->len) return 0;
    span->begin = begin;
    span->end = i + 1;
    if (out) {
        *out = mmd_chart_copy_unquoted_range(p, begin + 1, i);
        if (!*out) {
            mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
            return 0;
        }
    }
    p->pos = i + 1;
    return 1;
}

static MmdStatus er_parse_quoted_display(MmdChartParser *p, char **out, MmdSpan *span) {
    if (!out) return MMD_INVALID_ARGUMENT;
    *out = NULL;
    if (p->pos >= p->len || p->s[p->pos] != '"') return MMD_SYNTAX;
    size_t begin = p->pos;
    size_t i = begin + 1;
    while (i < p->len && p->s[i] != '"') {
        if (p->s[i] == 92 && i + 1 < p->len) i++;
        i++;
    }
    if (i >= p->len) return MMD_SYNTAX;
    if (span) {
        span->begin = begin;
        span->end = i + 1;
    }
    int markdown = mmd_chart_label_is_markdown(p->s, begin + 1, i);
    MmdStatus st = mmd_chart_copy_display_checked(p, begin, i + 1, markdown, out);
    if (st != MMD_OK) {
        if (st == MMD_NO_MEMORY) mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        return st;
    }
    p->pos = i + 1;
    return MMD_OK;
}

static size_t er_find_entity(ErBuilder *b, const char *id) {
    if (!id) return SIZE_MAX;
    for (size_t i = 0; i < b->entity_count; i++) {
        if (strcmp(b->entities[i].id, id) == 0) return i;
    }
    return SIZE_MAX;
}

static MmdStatus er_add_entity(ErBuilder *b, char *id, char *display_name, char *alias, size_t subgraph, MmdSpan first_span, MmdSpan decl_span, MmdSpan id_span, MmdSpan alias_span, size_t *out) {
    if (!id) return MMD_NO_MEMORY;
    size_t id_len = 0;
    while (id[id_len] != '\0') id_len++;
    if (id_len > MMD_MAX_ID_BYTES) {
        free(id);
        free(display_name);
        free(alias);
        return mmd_chart_fail(&b->p, MMD_LIMIT, id_span.begin, id_span.end, "id too long");
    }
    if (b->entity_count >= MMD_MAX_ER_ENTITIES) {
        free(id);
        free(display_name);
        free(alias);
        return MMD_LIMIT;
    }
    if (b->entity_count >= b->entity_cap) {
        void *n = er_grow(b->entities, b->entity_cap, sizeof(MmdErEntity));
        if (!n) {
            free(id);
            free(display_name);
            free(alias);
            return MMD_NO_MEMORY;
        }
        b->entities = (MmdErEntity *)n;
        b->entity_cap = b->entity_cap ? b->entity_cap * 2 : 8;
    }
    MmdErEntity *e = &b->entities[b->entity_count];
    e->id = id;
    e->display_name = display_name;
    e->alias = alias;
    e->subgraph = subgraph;
    e->first_span = first_span;
    e->declaration_span = decl_span;
    e->id_span = id_span;
    e->alias_span = alias_span;
    if (out) *out = b->entity_count;
    b->entity_count++;
    return MMD_OK;
}

static MmdStatus er_ensure_entity(ErBuilder *b, char *id, MmdSpan first_span, MmdSpan id_span, size_t subgraph, size_t *out) {
    size_t idx = er_find_entity(b, id);
    if (idx != SIZE_MAX) {
        free(id);
        if (out) *out = idx;
        return MMD_OK;
    }
    MmdSpan empty;
    empty.begin = 0;
    empty.end = 0;
    return er_add_entity(b, id, NULL, NULL, subgraph, first_span, empty, id_span, empty, out);
}

static void er_free_attrs(MmdAttribute *attrs, size_t count) {
    if (!attrs) return;
    for (size_t i = 0; i < count; i++) {
        free((void *)attrs[i].key);
        free((void *)attrs[i].value);
    }
    free(attrs);
}

static MmdStatus er_dup_attrs(const MmdAttribute *src, size_t count, MmdAttribute **out) {
    if (out) *out = NULL;
    if (!out) return MMD_NO_MEMORY;
    if (count == 0) return MMD_OK;
    MmdAttribute *dst = (MmdAttribute *)malloc(count * sizeof *dst);
    if (!dst) return MMD_NO_MEMORY;
    for (size_t i = 0; i < count; i++) {
        dst[i] = src[i];
        dst[i].key = er_dup_str(src[i].key);
        dst[i].value = er_dup_str(src[i].value);
        if (!dst[i].key || !dst[i].value) {
            for (size_t j = 0; j <= i; j++) {
                free((void *)dst[j].key);
                free((void *)dst[j].value);
            }
            free(dst);
            return MMD_NO_MEMORY;
        }
    }
    *out = dst;
    return MMD_OK;
}

static size_t er_find_subgraph(ErBuilder *b, const char *id) {
    if (!id) return SIZE_MAX;
    for (size_t i = 0; i < b->subgraph_count; i++) {
        if (strcmp(b->subgraphs[i].id, id) == 0) return i;
    }
    return SIZE_MAX;
}

static MmdStatus er_add_subgraph(ErBuilder *b, char *id, char *display_name, size_t parent, MmdDirection direction, int has_direction, MmdSpan direction_span, MmdSpan span, MmdSpan id_span, MmdSpan label_span, size_t *out) {
    if (!id) { free(display_name); return MMD_NO_MEMORY; }
    if (b->subgraph_count >= MMD_MAX_ER_SUBGRAPHS) { free(id); free(display_name); return MMD_LIMIT; }
    if (b->subgraph_count >= b->subgraph_cap) {
        void *n = er_grow(b->subgraphs, b->subgraph_cap, sizeof(MmdErSubgraph));
        if (!n) { free(id); free(display_name); return MMD_NO_MEMORY; }
        b->subgraphs = (MmdErSubgraph *)n;
        b->subgraph_cap = b->subgraph_cap ? b->subgraph_cap * 2 : 8;
    }
    MmdErSubgraph *s = &b->subgraphs[b->subgraph_count];
    s->id = id;
    s->display_name = display_name;
    s->parent = parent;
    s->direction = direction;
    s->has_direction = has_direction;
    s->direction_span = direction_span;
    s->span = span;
    s->id_span = id_span;
    s->label_span = label_span;
    if (out) *out = b->subgraph_count;
    b->subgraph_count++;
    return MMD_OK;
}


static void er_free_pending(ErBuilder *b) {
    for (size_t i = 0; i < b->pending_relation_count; i++) {
        free(b->pending_relations[i].left.id);
        free(b->pending_relations[i].left.class_name);
        free(b->pending_relations[i].right.id);
        free(b->pending_relations[i].right.class_name);
        free((void *)b->pending_relations[i].r.label);
    }
    free(b->pending_relations);
    b->pending_relations = NULL;
    b->pending_relation_count = 0;
    b->pending_relation_cap = 0;
}

static MmdStatus er_add_attribute(ErBuilder *b, size_t owner, char *type, char *name, int optional, int key_bits, char *comment, MmdSpan span, MmdSpan type_span, MmdSpan name_span, MmdSpan comment_span, size_t *out) {
    if (!type || !name) { free(type); free(name); free(comment); return MMD_NO_MEMORY; }
    if (b->attribute_count >= MMD_MAX_ER_ATTRIBUTES) { free(type); free(name); free(comment); return MMD_LIMIT; }
    if (b->attribute_count >= b->attribute_cap) {
        void *n = er_grow(b->attributes, b->attribute_cap, sizeof(MmdErAttribute));
        if (!n) { free(type); free(name); free(comment); return MMD_NO_MEMORY; }
        b->attributes = (MmdErAttribute *)n;
        b->attribute_cap = b->attribute_cap ? b->attribute_cap * 2 : 8;
    }
    MmdErAttribute *a = &b->attributes[b->attribute_count];
    a->owner = owner;
    a->type = type;
    a->name = name;
    a->optional = optional;
    a->key_bits = key_bits;
    a->comment = comment;
    a->span = span;
    a->type_span = type_span;
    a->name_span = name_span;
    a->comment_span = comment_span;
    if (out) *out = b->attribute_count;
    b->attribute_count++;
    return MMD_OK;
}

static MmdStatus er_add_relation(ErBuilder *b, MmdErRelation *r, size_t *out) {
    if (b->relation_count >= MMD_MAX_ER_RELATIONS) { free((void *)r->label); return MMD_LIMIT; }
    if (b->relation_count >= b->relation_cap) {
        void *n = er_grow(b->relations, b->relation_cap, sizeof(MmdErRelation));
        if (!n) { free((void *)r->label); return MMD_NO_MEMORY; }
        b->relations = (MmdErRelation *)n;
        b->relation_cap = b->relation_cap ? b->relation_cap * 2 : 8;
    }
    MmdErRelation *dst = &b->relations[b->relation_count];
    *dst = *r;
    if (out) *out = b->relation_count;
    b->relation_count++;
    return MMD_OK;
}

static MmdStatus er_add_pending_relation(ErBuilder *b, ErPendingRelation *pr, size_t *out) {
    if (b->pending_relation_count >= MMD_MAX_ER_RELATIONS) {
        free(pr->left.id);
        free(pr->left.class_name);
        pr->left.class_name = NULL;
        free(pr->right.id);
        free(pr->right.class_name);
        pr->right.class_name = NULL;
        free((void *)pr->r.label);
        return MMD_LIMIT;
    }
    if (b->pending_relation_count >= b->pending_relation_cap) {
        void *n = er_grow(b->pending_relations, b->pending_relation_cap, sizeof(ErPendingRelation));
        if (!n) {
            free(pr->left.id);
            free(pr->left.class_name);
            pr->left.class_name = NULL;
            free(pr->right.id);
            free(pr->right.class_name);
            pr->right.class_name = NULL;
            free((void *)pr->r.label);
            return MMD_NO_MEMORY;
        }
        b->pending_relations = (ErPendingRelation *)n;
        b->pending_relation_cap = b->pending_relation_cap ? b->pending_relation_cap * 2 : 8;
    }
    ErPendingRelation *dst = &b->pending_relations[b->pending_relation_count];
    *dst = *pr;
    if (out) *out = b->pending_relation_count;
    b->pending_relation_count++;
    return MMD_OK;
}

static MmdStatus er_add_class_def(ErBuilder *b, char *name, MmdAttribute *attrs, size_t attr_count, MmdSpan span, size_t *out) {
    if (!name) { er_free_attrs(attrs, attr_count); return MMD_NO_MEMORY; }
    if (b->class_def_count + b->style_assignment_count >= MMD_MAX_ER_STYLE) { free(name); er_free_attrs(attrs, attr_count); return MMD_LIMIT; }
    if (b->class_def_count >= b->class_def_cap) {
        void *n = er_grow(b->class_defs, b->class_def_cap, sizeof(MmdClassDef));
        if (!n) { free(name); er_free_attrs(attrs, attr_count); return MMD_NO_MEMORY; }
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

static MmdStatus er_add_style_assignment(ErBuilder *b, char *class_name, char *target, size_t target_index, MmdSpan span, size_t *out) {
    if (!class_name || !target) { free(class_name); free(target); return MMD_NO_MEMORY; }
    if (b->class_def_count + b->style_assignment_count >= MMD_MAX_ER_STYLE) { free(class_name); free(target); return MMD_LIMIT; }
    if (b->style_assignment_count >= b->style_assignment_cap) {
        void *n = er_grow(b->style_assignments, b->style_assignment_cap, sizeof(MmdErStyleAssignment));
        if (!n) { free(class_name); free(target); return MMD_NO_MEMORY; }
        b->style_assignments = (MmdErStyleAssignment *)n;
        b->style_assignment_cap = b->style_assignment_cap ? b->style_assignment_cap * 2 : 8;
    }
    MmdErStyleAssignment *s = &b->style_assignments[b->style_assignment_count];
    s->class_name = class_name;
    s->target = target;
    s->target_index = target_index;
    s->target_kind = MMD_ER_ENDPOINT_ENTITY;
    s->class_def_index = SIZE_MAX;
    s->span = span;
    if (out) *out = b->style_assignment_count;
    b->style_assignment_count++;
    return MMD_OK;
}

static int er_keyword_at(MmdChartParser *p, const char *word) {
    size_t n = strlen(word);
    if (!mmd_chart_starts_with_at(p, p->pos, word)) return 0;
    size_t after = p->pos + n;
    if (after < p->len && er_is_id_char((unsigned char)p->s[after])) return 0;
    return 1;
}

static MmdStatus er_parse_attribute_block(ErBuilder *b, size_t owner) {
    MmdChartParser *p = &b->p;
    if (p->pos >= p->len || p->s[p->pos] != '{') return MMD_OK;
    size_t block_begin = p->pos;
    p->pos++;
    while (p->pos < p->len) {
        mmd_chart_skip_spaces(p);
        if (p->pos < p->len && (p->s[p->pos] == '\n' || p->s[p->pos] == '\r')) { if (p->s[p->pos] == '\r' && p->pos + 1 < p->len && p->s[p->pos + 1] == '\n') p->pos += 2; else p->pos++; continue; }
        if (p->pos < p->len && p->s[p->pos] == '}') { p->pos++; return MMD_OK; }
        if (p->pos >= p->len) break;
        if (mmd_chart_starts_with_at(p, p->pos, "%%")) {
            p->pos = mmd_chart_line_end_at(p, p->pos);
            continue;
        }
        size_t line_start = p->pos;
        size_t type_begin = p->pos;
        while (p->pos < p->len && p->s[p->pos] != ' ' && p->s[p->pos] != '\t' && p->s[p->pos] != '\n' && p->s[p->pos] != '\r' && p->s[p->pos] != '}' && p->s[p->pos] != ';') p->pos++;
        size_t type_end = p->pos;
        if (type_begin == type_end) return mmd_chart_fail(p, MMD_SYNTAX, line_start, mmd_chart_line_end_at(p, line_start), "missing attribute type");
        if (type_end - type_begin > MMD_MAX_LABEL_BYTES) { return mmd_chart_fail(p, MMD_LIMIT, type_begin, type_end, "attribute type too long"); }
        char *type = er_dup(p, type_begin, type_end); if (!type) return MMD_NO_MEMORY;
        int optional = 0;
        size_t type_len = strlen(type);
        if (type_len > 0 && type[type_len - 1] == '?') {
            optional = 1;
            type[type_len - 1] = '\0';
        }
        mmd_chart_skip_spaces(p);
        if (p->pos >= p->len || p->s[p->pos] == '\n' || p->s[p->pos] == '\r' || p->s[p->pos] == '}' || p->s[p->pos] == ';') {
            free(type);
            return mmd_chart_fail(p, MMD_SYNTAX, line_start, mmd_chart_line_end_at(p, line_start), "missing attribute name");
        }
        size_t name_begin = p->pos;
        while (p->pos < p->len && p->s[p->pos] != ' ' && p->s[p->pos] != '\t' && p->s[p->pos] != '\n' && p->s[p->pos] != '\r' && p->s[p->pos] != '}' && p->s[p->pos] != ';') p->pos++;
        size_t name_end = p->pos;
        if (name_begin == name_end) {
            free(type);
            return mmd_chart_fail(p, MMD_SYNTAX, line_start, mmd_chart_line_end_at(p, line_start), "missing attribute name");
        }
        int key_bits = 0;
        if (p->s[name_begin] == '*') {
            key_bits |= MMD_ER_KEY_PK;
            name_begin++;
        }
        if (name_begin >= name_end) {
            free(type);
            return mmd_chart_fail(p, MMD_SYNTAX, line_start, mmd_chart_line_end_at(p, line_start), "missing attribute name");
        }
        if (name_end - name_begin > MMD_MAX_LABEL_BYTES) { free(type); return mmd_chart_fail(p, MMD_LIMIT, name_begin, name_end, "attribute name too long"); } char *name = er_dup(p, name_begin, name_end);
        if (!name) {
            free(type);
            return MMD_NO_MEMORY;
        }
        size_t name_len = strlen(name);        if (name_len > 0 && name[name_len - 1] == '?') {
            optional = 1;
            name[name_len - 1] = '\0';
        }
        char *comment = NULL;
        MmdSpan comment_span;
        comment_span.begin = 0;
        comment_span.end = 0;
        while (p->pos < p->len && p->s[p->pos] != '\n' && p->s[p->pos] != '\r' && p->s[p->pos] != '}' && p->s[p->pos] != ';') {
            mmd_chart_skip_spaces(p);
            if (p->pos >= p->len) break;
            if (p->s[p->pos] == '\n' || p->s[p->pos] == '\r' || p->s[p->pos] == '}' || p->s[p->pos] == ';') break;
            if (p->s[p->pos] == '"') {
                MmdStatus cst = er_parse_quoted_display(p, &comment, &comment_span);
                if (cst != MMD_OK) {
                    free(type); free(name);
                    return mmd_chart_fail(p, cst, line_start, mmd_chart_line_end_at(p, line_start), cst == MMD_NO_MEMORY ? "out of memory" : (cst == MMD_LIMIT ? "attribute comment too long" : "invalid attribute comment"));
                }
                continue;
            }
            size_t tok_begin = p->pos;
            while (p->pos < p->len && p->s[p->pos] != ' ' && p->s[p->pos] != '\t' && p->s[p->pos] != '\n' && p->s[p->pos] != '\r' && p->s[p->pos] != '}' && p->s[p->pos] != ';' && p->s[p->pos] != ',') p->pos++;
            size_t tok_end = p->pos;
            if (tok_begin == tok_end) { if (p->pos < p->len && p->s[p->pos] == ',') { p->pos++; continue; } break; }
            if (tok_end - tok_begin == 2 && p->s[tok_begin] == 'P' && p->s[tok_begin + 1] == 'K') key_bits |= MMD_ER_KEY_PK;
            else if (tok_end - tok_begin == 2 && p->s[tok_begin] == 'F' && p->s[tok_begin + 1] == 'K') key_bits |= MMD_ER_KEY_FK;
            else if (tok_end - tok_begin == 2 && p->s[tok_begin] == 'U' && p->s[tok_begin + 1] == 'K') key_bits |= MMD_ER_KEY_UK;
            else if (tok_end - tok_begin == 1 && p->s[tok_begin] == '*') key_bits |= MMD_ER_KEY_PK;
            else {
                free(type);
                free(name);
                free(comment);
                return mmd_chart_fail(p, MMD_SYNTAX, tok_begin, tok_end, "unknown attribute key");
            } mmd_chart_skip_spaces(p); if (p->pos < p->len && p->s[p->pos] == ',') { size_t comma = p->pos; p->pos++; mmd_chart_skip_spaces(p); if (p->pos >= p->len || p->s[p->pos] == '\n' || p->s[p->pos] == '\r' || p->s[p->pos] == '}' || p->s[p->pos] == ';') { free(type); free(name); free(comment); return mmd_chart_fail(p, MMD_SYNTAX, comma, comma + 1, "trailing comma in attribute key"); } }
        }
        MmdSpan span;
        span.begin = line_start;
        span.end = p->pos;
        MmdSpan type_span;
        type_span.begin = type_begin;
        type_span.end = type_end;
        MmdSpan name_span;
        name_span.begin = name_begin;
        name_span.end = name_end;
        size_t attr_idx;
        MmdStatus st = er_add_attribute(b, owner, type, name, optional, key_bits, comment, span, type_span, name_span, comment_span, &attr_idx);
        if (st != MMD_OK) return st;
        if (p->pos < p->len && (p->s[p->pos] == '\n' || p->s[p->pos] == '\r')) p->pos++;
        else if (p->pos < p->len && p->s[p->pos] == ';') p->pos++;
    }
    return mmd_chart_fail(p, MMD_UNCLOSED_BLOCK, block_begin, block_begin, "unclosed attribute block");
}

static MmdStatus er_parse_class_name_suffix(ErBuilder *b, char **out_name) {
    MmdChartParser *p = &b->p;
    if (out_name) *out_name = NULL;
    if (p->pos + 2 >= p->len || p->s[p->pos] != ':' || p->s[p->pos + 1] != ':' || p->s[p->pos + 2] != ':') return MMD_OK;
    p->pos += 3;
    char *name = NULL;
    if (p->pos < p->len && p->s[p->pos] == '"') {
        MmdSpan qs;
        qs.begin = p->pos;
        qs.end = p->pos;
        MmdStatus cst = er_parse_quoted_display(p, &name, &qs); if (cst != MMD_OK) return mmd_chart_fail(p, cst, qs.begin, qs.end, cst == MMD_NO_MEMORY ? "out of memory" : (cst == MMD_LIMIT ? "class name too long" : "invalid class name"));
    } else {
        size_t name_end = p->pos;
        if (!er_scan_id_safe(p, &name_end, &name)) return mmd_chart_fail(p, (p->diag && p->diag->message && strcmp(p->diag->message, "out of memory") == 0) ? MMD_NO_MEMORY : MMD_SYNTAX, p->pos, p->pos, (p->diag && p->diag->message && strcmp(p->diag->message, "out of memory") == 0) ? "out of memory" : "invalid class name");
    }
    if (!name) return MMD_NO_MEMORY;
    if (out_name) *out_name = name;
    else free(name);
    return MMD_OK;
}

static MmdStatus er_parse_entity(ErBuilder *b) {
    MmdChartParser *p = &b->p;
    size_t begin = p->pos;
    char *id = NULL;
    MmdSpan id_span;
    id_span.begin = p->pos;
    id_span.end = p->pos;
    if (p->pos < p->len && p->s[p->pos] == '"') {
        if (!er_parse_quoted(p, &id, &id_span)) return mmd_chart_fail(p, MMD_SYNTAX, begin, mmd_chart_line_end_at(p, begin), "invalid entity id");
    } else {
        if (!er_scan_id_safe(p, &id_span.end, &id)) return mmd_chart_fail(p, MMD_SYNTAX, begin, mmd_chart_line_end_at(p, begin), "invalid entity id");
    }
    if (!id) return MMD_NO_MEMORY;
    if (er_find_subgraph(b, id) != SIZE_MAX) {
        free(id);
        return mmd_chart_fail(p, MMD_SYNTAX, begin, p->pos, "entity id conflicts with subgraph");
    }
    char *alias = NULL;
    MmdSpan alias_span;
    alias_span.begin = 0;
    alias_span.end = 0;
    mmd_chart_skip_spaces(p);
    if (p->pos < p->len && p->s[p->pos] == '[') {
        p->pos++;
        mmd_chart_skip_spaces(p);
        alias_span.begin = p->pos;
        if (p->pos < p->len && p->s[p->pos] == '"') {
            MmdStatus cst = er_parse_quoted_display(p, &alias, &alias_span);
            if (cst != MMD_OK) {
                free(id); return mmd_chart_fail(p, cst, begin, mmd_chart_line_end_at(p, begin), cst == MMD_NO_MEMORY ? "out of memory" : (cst == MMD_LIMIT ? "entity alias too long" : "invalid entity alias"));
            }
        } else {
            size_t start = p->pos;
            while (p->pos < p->len && p->s[p->pos] != ']' && p->s[p->pos] != '\n' && p->s[p->pos] != '\r') p->pos++;
            alias_span.end = p->pos;
            int markdown = mmd_chart_label_is_markdown(p->s, start, p->pos); MmdStatus cst = mmd_chart_copy_display_checked(p, start, p->pos, markdown, &alias); if (cst != MMD_OK) { free(id); return mmd_chart_fail(p, cst, begin, mmd_chart_line_end_at(p, begin), cst == MMD_NO_MEMORY ? "out of memory" : (cst == MMD_LIMIT ? "entity alias too long" : "invalid entity alias")); }
        }
        if (!alias) {
            free(id);
            return MMD_NO_MEMORY;
        }
        if (p->pos >= p->len || p->s[p->pos] != ']') {
            free(id);
            free(alias);
            return mmd_chart_fail(p, MMD_SYNTAX, begin, mmd_chart_line_end_at(p, begin), "unclosed entity alias");
        }
        p->pos++;
    }
    mmd_chart_skip_spaces(p);
    size_t suffix_begin = p->pos;
    char *class_name = NULL;
    MmdStatus st = er_parse_class_name_suffix(b, &class_name);
    if (st != MMD_OK) {
        free(id);
        free(alias);
        return st;
    }
    size_t idx = er_find_entity(b, id);
    if (idx == SIZE_MAX) {
        MmdSpan first_span;
        first_span.begin = begin;
        first_span.end = p->pos;
        MmdSpan decl_span;
        decl_span.begin = begin;
        decl_span.end = p->pos;
        st = er_add_entity(b, id, NULL, alias, b->current_subgraph, first_span, decl_span, id_span, alias_span, &idx);
        if (st != MMD_OK) {
            free(class_name);
            return st;
        }
    } else {
        free(id);
        MmdErEntity *e = &b->entities[idx];
        /* Explicit declarations update membership and declaration span. */
        int implicit_decl = (e->declaration_span.begin == 0 && e->declaration_span.end == 0);
        e->declaration_span.begin = begin;
        e->declaration_span.end = p->pos;
        e->id_span = id_span;
        if (alias) { free((void *)e->alias); e->alias = alias; e->alias_span = alias_span; } else { free(alias); }
        if (b->current_subgraph != SIZE_MAX) {
            if (e->subgraph == SIZE_MAX || implicit_decl) {
                e->subgraph = b->current_subgraph;
            } else if (e->subgraph != b->current_subgraph) {
                free(class_name);
                return mmd_chart_fail(p, MMD_SYNTAX, begin, p->pos, "entity belongs to another subgraph");
            }
        } else if (implicit_decl) {
            /* Outside explicit declaration clears implicit membership. */
            e->subgraph = SIZE_MAX;
        }
    }
    if (class_name) {
        char *target = er_dup_str(b->entities[idx].id);        if (!target) {
            free(class_name);
            return MMD_NO_MEMORY;
        }
        MmdSpan span;
        span.begin = suffix_begin;
        span.end = p->pos;
        st = er_add_style_assignment(b, class_name, target, idx, span, NULL);
        if (st != MMD_OK) return st;
    }
    mmd_chart_skip_spaces(p);
    if (p->pos < p->len && p->s[p->pos] == '{') {
        st = er_parse_attribute_block(b, idx);
        if (st != MMD_OK) return st;
        b->entities[idx].declaration_span.end = p->pos;
    }
    return MMD_OK;
}

static int er_parse_endpoint(ErBuilder *b, ErPendingEndpoint *ep) {
    MmdChartParser *p = &b->p;
    mmd_chart_skip_spaces(p);
    ep->id = NULL;
    ep->class_name = NULL;
    ep->first_span.begin = 0;
    ep->first_span.end = 0;
    ep->id_span.begin = 0;
    ep->id_span.end = 0;
    ep->class_span.begin = 0;
    ep->class_span.end = 0;
    ep->subgraph = b->current_subgraph;
    if (p->pos < p->len && p->s[p->pos] == '\"') {
        if (!er_parse_quoted(p, &ep->id, &ep->id_span)) return 0;
        ep->first_span = ep->id_span;
    } else {
        size_t begin = p->pos;
        if (!er_scan_id_safe(p, &ep->id_span.end, &ep->id)) return 0;
        ep->id_span.begin = begin;
        ep->first_span.begin = begin;
        ep->first_span.end = ep->id_span.end;
    }
    if (!ep->id) return 0;
    mmd_chart_skip_spaces(p);
    size_t suffix_begin = p->pos;
    MmdStatus st = er_parse_class_name_suffix(b, &ep->class_name);
    if (st != MMD_OK) {
        free(ep->id);
        ep->id = NULL;
        return 0;
    }
    if (ep->class_name) {
        ep->class_span.begin = suffix_begin;
        ep->class_span.end = p->pos;
        ep->first_span.end = p->pos;
    }
    return 1;
}
static int er_parse_cardinality(MmdChartParser *p, int right, MmdErCardinality *out, MmdSpan *span) {
    mmd_chart_skip_spaces(p);
    size_t begin = p->pos;
    if (p->pos + 1 < p->len) {
        char a = p->s[p->pos];
        char b = p->s[p->pos + 1];
        if (!right) {
            if ((a == '|' && b == 'o') || (a == '|' && b == '|') || (a == '}' && b == 'o') || (a == '}' && b == '|') || (a == 'o' && b == '{')) {
                if (a == '|' && b == 'o') *out = MMD_ER_CARD_ZERO_ONE;
                else if (a == '|' && b == '|') *out = MMD_ER_CARD_ONE;
                else if (a == '}' && b == 'o') *out = MMD_ER_CARD_ZERO_MANY;
                else if (a == '}' && b == '|') *out = MMD_ER_CARD_ONE_MANY;
                else *out = MMD_ER_CARD_ZERO_MANY;
                p->pos += 2;
                span->begin = begin;
                span->end = p->pos;
                return 1;
            }
        } else {
            if ((a == 'o' && b == '|') || (a == '|' && b == '|') || (a == 'o' && b == '{') || (a == '|' && b == '{')) {
                if (a == 'o' && b == '|') *out = MMD_ER_CARD_ZERO_ONE;
                else if (a == '|' && b == '|') *out = MMD_ER_CARD_ONE;
                else if (a == 'o' && b == '{') *out = MMD_ER_CARD_ZERO_MANY;
                else *out = MMD_ER_CARD_ONE_MANY;
                p->pos += 2;
                span->begin = begin;
                span->end = p->pos;
                return 1;
            }
        }
    }
    static const struct { const char *text; MmdErCardinality value; } cards[] = {
        {"zero or more", MMD_ER_CARD_ZERO_MANY},
        {"zero or many", MMD_ER_CARD_ZERO_MANY},
        {"one or more", MMD_ER_CARD_ONE_MANY},
        {"one or many", MMD_ER_CARD_ONE_MANY},
        {"one or zero", MMD_ER_CARD_ZERO_ONE},
        {"zero or one", MMD_ER_CARD_ZERO_ONE},
        {"only one", MMD_ER_CARD_ONE},
        {"many(0)", MMD_ER_CARD_ZERO_MANY},
        {"many(1)", MMD_ER_CARD_ONE_MANY},
        {"0+", MMD_ER_CARD_ZERO_MANY},
        {"1+", MMD_ER_CARD_ONE_MANY},
        {"1", MMD_ER_CARD_ONE}
    };
    for (size_t i = 0; i < sizeof(cards) / sizeof(cards[0]); i++) {
        size_t n = strlen(cards[i].text);
        if (!mmd_chart_starts_with_at(p, p->pos, cards[i].text)) continue;
        size_t after = p->pos + n;
        if (after < p->len && er_is_id_char((unsigned char)p->s[after])) continue;
        *out = cards[i].value;
        p->pos = after;
        span->begin = begin;
        span->end = p->pos;
        return 1;
    }
    return 0;
}

static int er_parse_relation_operator(MmdChartParser *p, MmdErRelationKind *kind, MmdSpan *span) {
    mmd_chart_skip_spaces(p);
    size_t begin = p->pos;
    if (mmd_chart_starts_with_at(p, p->pos, "optionally to")) {
        size_t after = p->pos + 13;
        if (after < p->len && er_is_id_char((unsigned char)p->s[after])) return 0;
        *kind = MMD_ER_RELATION_NON_IDENTIFIED;
        p->pos = after;
    } else if (mmd_chart_starts_with_at(p, p->pos, "--")) {
        *kind = MMD_ER_RELATION_IDENTIFIED;
        p->pos += 2;
    } else if (mmd_chart_starts_with_at(p, p->pos, "..")) {
        *kind = MMD_ER_RELATION_NON_IDENTIFIED;
        p->pos += 2;
    } else if (mmd_chart_starts_with_at(p, p->pos, "to")) {
        size_t after = p->pos + 2;
        if (after < p->len && er_is_id_char((unsigned char)p->s[after])) return 0;
        *kind = MMD_ER_RELATION_IDENTIFIED;
        p->pos = after;
    } else {
        return 0;
    }
    span->begin = begin;
    span->end = p->pos;
    return 1;
}

static MmdStatus er_parse_relation_label(MmdChartParser *p, char **label, MmdSpan *span) {
    mmd_chart_skip_spaces(p);
    if (p->pos >= p->len || p->s[p->pos] != ':') return MMD_SYNTAX;
    p->pos++;
    mmd_chart_skip_spaces(p);
    span->begin = p->pos;
    span->end = p->pos;
    if (p->pos < p->len && p->s[p->pos] == '"') {
        MmdStatus cst = er_parse_quoted_display(p, label, span);
        if (cst != MMD_OK) return cst;
        mmd_chart_skip_spaces(p);
        /* Leave a trailing semicolon to the statement separator handling. */
        return MMD_OK;
    }
    size_t end = p->pos;
    while (end < p->len && p->s[end] != '\n' && p->s[end] != '\r' && p->s[end] != ';') end++;
    while (end > p->pos && (p->s[end - 1] == ' ' || p->s[end - 1] == '\t' || p->s[end - 1] == '\r')) end--;
    if (end == p->pos) return MMD_SYNTAX;
    int markdown = mmd_chart_label_is_markdown(p->s, p->pos, end);
    MmdStatus cst = mmd_chart_copy_display_checked(p, p->pos, end, markdown, label);
    if (cst != MMD_OK) return cst;
    p->pos = end;
    span->end = end;
    return MMD_OK;
}

static MmdStatus er_parse_relation(ErBuilder *b) {    MmdChartParser *p = &b->p;
    size_t save = p->pos;
    size_t stmt_begin = p->pos;
    ErPendingRelation pr;
    memset(&pr, 0, sizeof pr);
    pr.left.subgraph = b->current_subgraph;
    pr.right.subgraph = b->current_subgraph;
    if (!er_parse_endpoint(b, &pr.left)) {
        p->pos = save; if (p->diag && p->diag->message && strcmp(p->diag->message, "out of memory") == 0) return mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        return MMD_OK;
    }
    if (!er_parse_cardinality(p, 0, &pr.r.left_cardinality, &pr.r.left_cardinality_span)) {
        free(pr.left.id); free(pr.left.class_name); pr.left.class_name = NULL;
        p->pos = save;
        return MMD_OK;
    }
    if (!er_parse_relation_operator(p, &pr.r.relation_kind, &pr.r.operator_span)) {
        free(pr.left.id); free(pr.left.class_name); pr.left.class_name = NULL;
        p->pos = save;
        return MMD_OK;
    }
    if (!er_parse_cardinality(p, 1, &pr.r.right_cardinality, &pr.r.right_cardinality_span)) {
        free(pr.left.id); free(pr.left.class_name); pr.left.class_name = NULL;
        p->pos = save;
        return MMD_OK;
    }
    if (!er_parse_endpoint(b, &pr.right)) {
        free(pr.left.id); free(pr.left.class_name); pr.left.class_name = NULL; free(pr.right.id); free(pr.right.class_name); pr.right.id = NULL; pr.right.class_name = NULL;
        p->pos = save; if (p->diag && p->diag->message && strcmp(p->diag->message, "out of memory") == 0) return mmd_chart_fail(p, MMD_NO_MEMORY, 0, 0, "out of memory");
        return MMD_OK;
    }
    char *label = NULL;
    MmdStatus lst = er_parse_relation_label(p, &label, &pr.r.label_span); if (lst != MMD_OK) {
        free(pr.left.id); free(pr.left.class_name); pr.left.class_name = NULL;
        free(pr.right.id); free(pr.right.class_name); pr.right.class_name = NULL;
        free(label);
        return mmd_chart_fail(p, lst, stmt_begin, mmd_chart_line_end_at(p, stmt_begin), lst == MMD_NO_MEMORY ? "out of memory" : (lst == MMD_LIMIT ? "relation label too long" : "missing relation label"));
    }
    pr.r.label = label;
    pr.r.span.begin = stmt_begin;
    pr.r.span.end = p->pos;
    pr.r.left_endpoint_span = pr.left.id_span;
    pr.r.right_endpoint_span = pr.right.id_span;
    pr.r.left_kind = MMD_ER_ENDPOINT_ENTITY;
    pr.r.right_kind = MMD_ER_ENDPOINT_ENTITY;
    if (pr.left.class_name) {
        char *target = er_dup_str(pr.left.id);
        if (!target) {
            free(pr.left.class_name);
            pr.left.class_name = NULL;
            if (pr.right.class_name) {                free(pr.right.class_name);
                pr.right.class_name = NULL;
            }
            free(pr.left.id);
            free(pr.right.id);
            free(label);
            return MMD_NO_MEMORY;
        }
        char *class_name = pr.left.class_name;
        pr.left.class_name = NULL;
        MmdStatus st = er_add_style_assignment(b, class_name, target, SIZE_MAX, pr.left.class_span, NULL);
        if (st != MMD_OK) {
            if (pr.right.class_name) {
                free(pr.right.class_name);
                pr.right.class_name = NULL;
            }
            free(pr.left.id);
            free(pr.right.id);
            free(label);
            return st;
        }
    }
    if (pr.right.class_name) {
        char *target = er_dup_str(pr.right.id);
        if (!target) {
            free(pr.right.class_name);
            pr.right.class_name = NULL;
            free(pr.left.id);
            free(pr.right.id);
            free(label);
            return MMD_NO_MEMORY;
        }
        char *class_name = pr.right.class_name;
        pr.right.class_name = NULL;
        MmdStatus st = er_add_style_assignment(b, class_name, target, SIZE_MAX, pr.right.class_span, NULL);
        if (st != MMD_OK) {
            free(pr.left.id);
            free(pr.right.id);
            free(label);
            return st;
        }
    }
    return er_add_pending_relation(b, &pr, NULL);
}

static void er_free_names(char **names, size_t count) {
    if (!names) return;
    for (size_t i = 0; i < count; i++) free(names[i]);
    free(names);
}

static MmdStatus er_parse_name_list(ErBuilder *b, char ***out_names, size_t *out_count) {
    MmdChartParser *p = &b->p;
    char **names = NULL;
    size_t count = 0, cap = 0;
    while (1) {
        mmd_chart_skip_spaces(p);
        char *id = NULL;
        MmdSpan span;
        span.begin = p->pos;
        span.end = p->pos;
        if (p->pos < p->len && p->s[p->pos] == '"') {
            if (!er_parse_quoted(p, &id, &span)) {
                er_free_names(names, count);
                return MMD_SYNTAX;
            }
        } else {
            size_t end = 0;
            if (!er_scan_id_safe(p, &end, &id)) {
                er_free_names(names, count);
                return MMD_SYNTAX;
            }
            span.end = end;
        }
        if (!id) {
            er_free_names(names, count);
            return MMD_NO_MEMORY;
        }
        if (count >= cap) {
            void *n = er_grow(names, cap, sizeof(char *));
            if (!n) {
                free(id);
                er_free_names(names, count);
                return MMD_NO_MEMORY;
            }
            names = (char **)n;
            cap = cap ? cap * 2 : 8;
        }
        names[count++] = id;
        mmd_chart_skip_spaces(p);
        if (p->pos < p->len && p->s[p->pos] == ',') {
            p->pos++;
            continue;
        }
        break;
    }
    *out_names = names;
    *out_count = count;
    return MMD_OK;
}

static MmdStatus er_parse_css_attrs(ErBuilder *b, MmdAttribute **out_attrs, size_t *out_count) {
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
            if (c == 92) { bs = 1; p->pos++; continue; }
            if (q) { if (c == q) q = 0; p->pos++; continue; }
            if (c == '"' || c == 39) { q = c; p->pos++; continue; }
            if (c == '(') { paren++; p->pos++; continue; }
            if (c == ')') { if (paren) paren--; p->pos++; continue; }
            if (paren == 0 && c == ':') { if (colon == SIZE_MAX) colon = p->pos; p->pos++; continue; }
            if (paren == 0 && (c == ',' || c == ';')) break;
            p->pos++;
        }
        size_t end = p->pos;
        while (end > begin && (p->s[end - 1] == ' ' || p->s[end - 1] == 9)) end--;
        if (begin < end) {
            if (colon == SIZE_MAX || colon >= end) {
                er_free_attrs(attrs, count);
                return mmd_chart_fail(p, MMD_SYNTAX, begin, end, "invalid style property");
            }
            size_t ks = begin, ke = colon;
            while (ks < ke && (p->s[ks] == ' ' || p->s[ks] == 9)) ks++;
            while (ke > ks && (p->s[ke - 1] == ' ' || p->s[ke - 1] == 9)) ke--;
            size_t vs = colon + 1, ve = end;
            while (vs < ve && (p->s[vs] == ' ' || p->s[vs] == 9)) vs++;
            while (ve > vs && (p->s[ve - 1] == ' ' || p->s[ve - 1] == 9)) ve--;
            char *key = er_dup(p, ks, ke);
            char *val = er_dup(p, vs, ve);
            if (!key || !val) {
                free(key);
                free(val);
                er_free_attrs(attrs, count);
                return MMD_NO_MEMORY;
            }
            int quoted = 0;
            if (ve - vs >= 2 && ((p->s[vs] == '"' && p->s[ve - 1] == '"') || (p->s[vs] == 39 && p->s[ve - 1] == 39))) quoted = 1;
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
                void *n = er_grow(attrs, cap, sizeof(MmdAttribute));
                if (!n) {
                    free(key);
                    free(val);
                    er_free_attrs(attrs, count);
                    return MMD_NO_MEMORY;
                }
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

static MmdStatus er_parse_style(ErBuilder *b) {
    MmdChartParser *p = &b->p;
    size_t stmt_begin = p->pos;
    p->pos += 5;
    mmd_chart_skip_spaces(p);
    char **targets = NULL;
    size_t target_count = 0;
    MmdStatus st = er_parse_name_list(b, &targets, &target_count);
    if (st != MMD_OK) return st;
    mmd_chart_skip_spaces(p);
    MmdAttribute *attrs = NULL;
    size_t attr_count = 0;
    st = er_parse_css_attrs(b, &attrs, &attr_count);
    if (st != MMD_OK) { er_free_names(targets, target_count); return st; }
    size_t stmt_end = p->pos;
    while (stmt_end > stmt_begin && (p->s[stmt_end - 1] == ' ' || p->s[stmt_end - 1] == '\t')) stmt_end--;
    MmdSpan span; span.begin = stmt_begin; span.end = stmt_end;
    for (size_t i = 0; i < target_count; i++) {
        char *def_name = er_dup_str(targets[i]);
        if (!def_name) { er_free_attrs(attrs, attr_count); er_free_names(targets, target_count); return MMD_NO_MEMORY; }
        MmdAttribute *copy = NULL;
        if (attr_count == 0) {
            copy = NULL;
        } else if (i + 1 < target_count) {
            st = er_dup_attrs(attrs, attr_count, &copy);
            if (st != MMD_OK) { free(def_name); er_free_attrs(attrs, attr_count); er_free_names(targets, target_count); return st; }
        } else {
            copy = attrs;
        }
        st = er_add_class_def(b, def_name, copy, attr_count, span, NULL);
        if (st != MMD_OK) {
            if (copy != attrs) er_free_attrs(attrs, attr_count);
            er_free_names(targets, target_count);
            return st;
        }
        char *cname = er_dup_str(targets[i]);
        char *target = er_dup_str(targets[i]);
        if (!cname || !target) { free(cname); free(target); er_free_names(targets, target_count); return MMD_NO_MEMORY; }
        st = er_add_style_assignment(b, cname, target, SIZE_MAX, span, NULL);
        if (st != MMD_OK) { er_free_names(targets, target_count); return st; }
    }
    er_free_names(targets, target_count);
    return MMD_OK;
}

static MmdStatus er_parse_classdef(ErBuilder *b) {
    MmdChartParser *p = &b->p;
    size_t stmt_begin = p->pos;
    p->pos += 8;
    mmd_chart_skip_spaces(p);
    char **names = NULL;
    size_t name_count = 0;
    MmdStatus st = er_parse_name_list(b, &names, &name_count);
    if (st != MMD_OK) return st;
    mmd_chart_skip_spaces(p);
    MmdAttribute *attrs = NULL;
    size_t attr_count = 0;
    st = er_parse_css_attrs(b, &attrs, &attr_count);
    if (st != MMD_OK) { er_free_names(names, name_count); return st; }
    size_t stmt_end = p->pos;
    if (stmt_end > stmt_begin && stmt_end < p->len && p->s[stmt_end] == ';') stmt_end--;
    while (stmt_end > stmt_begin && (p->s[stmt_end - 1] == ' ' || p->s[stmt_end - 1] == '\t')) stmt_end--;
    MmdSpan span; span.begin = stmt_begin; span.end = stmt_end;
    if (p->pos < p->len && p->s[p->pos] == ';') p->pos++;
    for (size_t i = 0; i < name_count; i++) {
        MmdAttribute *copy = NULL;
        if (i + 1 < name_count) {
            st = er_dup_attrs(attrs, attr_count, &copy);
            if (st != MMD_OK) { er_free_attrs(attrs, attr_count); er_free_names(names, name_count); return st; }
        } else {
            copy = attrs;
        }
        st = er_add_class_def(b, names[i], copy, attr_count, span, NULL);
        names[i] = NULL;
        if (st != MMD_OK) {
            if (copy != attrs) er_free_attrs(attrs, attr_count);
            er_free_names(names, name_count);
            return st;
        }
    }
    er_free_names(names, name_count);
    return MMD_OK;
}

static MmdStatus er_parse_class_assignment(ErBuilder *b) {
    MmdChartParser *p = &b->p;
    size_t stmt_begin = p->pos;
    p->pos += 5;
    mmd_chart_skip_spaces(p);
    char **targets = NULL;
    size_t target_count = 0;
    MmdStatus st = er_parse_name_list(b, &targets, &target_count);
    if (st != MMD_OK) return st;
    mmd_chart_skip_spaces(p);
    char **names = NULL;
    size_t name_count = 0;
    st = er_parse_name_list(b, &names, &name_count);
    if (st != MMD_OK) { er_free_names(targets, target_count); return st; }
    size_t stmt_end = p->pos;
    while (stmt_end > stmt_begin && (p->s[stmt_end - 1] == ' ' || p->s[stmt_end - 1] == '\t')) stmt_end--;
    MmdSpan span; span.begin = stmt_begin; span.end = stmt_end;
    for (size_t i = 0; i < target_count; i++) {
        for (size_t j = 0; j < name_count; j++) {
            char *cname = er_dup_str(names[j]);
            char *target = er_dup_str(targets[i]);
            if (!cname || !target) { free(cname); free(target); er_free_names(targets, target_count); er_free_names(names, name_count); return MMD_NO_MEMORY; }
            st = er_add_style_assignment(b, cname, target, SIZE_MAX, span, NULL);
            if (st != MMD_OK) { er_free_names(targets, target_count); er_free_names(names, name_count); return st; }
        }
    }
    er_free_names(targets, target_count);
    er_free_names(names, name_count);
    return MMD_OK;
}

static MmdStatus er_resolve_style_assignments(ErBuilder *b) {
    MmdChartParser *p = &b->p;
    for (size_t i = 0; i < b->style_assignment_count; i++) {
        MmdErStyleAssignment *s = &b->style_assignments[i];
        size_t sg = er_find_subgraph(b, s->target);
        size_t en = er_find_entity(b, s->target);
        if (sg != SIZE_MAX) {
            s->target_index = sg;
            s->target_kind = MMD_ER_ENDPOINT_SUBGRAPH;
        } else if (en != SIZE_MAX) {
            s->target_index = en;
            s->target_kind = MMD_ER_ENDPOINT_ENTITY;
        } else if (s->target_index != SIZE_MAX) {
            s->target_kind = MMD_ER_ENDPOINT_ENTITY;
        } else {
            return mmd_chart_fail(p, MMD_SYNTAX, s->span.begin, s->span.end, "undefined style target");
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

static MmdStatus er_parse_subgraph(ErBuilder *b) {
    MmdChartParser *p = &b->p;
    if (!er_keyword_at(p, "subgraph")) return MMD_OK;
    size_t begin = p->pos;
    p->pos += 8;
    mmd_chart_skip_spaces(p);
    char *id = NULL;
    MmdSpan id_span;
    id_span.begin = p->pos;
    id_span.end = p->pos;
    if (p->pos < p->len && p->s[p->pos] == '"') {
        if (!er_parse_quoted(p, &id, &id_span)) {
            return mmd_chart_fail(p, MMD_SYNTAX, begin, mmd_chart_line_end_at(p, begin), "invalid subgraph id");
        }
    } else {
        if (!er_scan_id_safe(p, &id_span.end, &id)) {
            return mmd_chart_fail(p, MMD_SYNTAX, begin, mmd_chart_line_end_at(p, begin), "invalid subgraph id");
        }
    }
    if (!id) return MMD_NO_MEMORY;
    if (er_find_subgraph(b, id) != SIZE_MAX) {
        free(id);
        return mmd_chart_fail(p, MMD_SYNTAX, begin, p->pos, "duplicate subgraph id");
    }
    if (er_find_entity(b, id) != SIZE_MAX) {
        free(id);
        return mmd_chart_fail(p, MMD_SYNTAX, begin, p->pos, "subgraph id conflicts with entity");
    }
    char *display_name = NULL;
    MmdSpan label_span;
    label_span.begin = 0;
    label_span.end = 0;
    mmd_chart_skip_spaces(p);
    if (p->pos < p->len && p->s[p->pos] == '[') {
        p->pos++;
        mmd_chart_skip_spaces(p);
        label_span.begin = p->pos;
        if (p->pos < p->len && p->s[p->pos] == '"') {
            MmdStatus cst = er_parse_quoted_display(p, &display_name, &label_span);
            if (cst != MMD_OK) {
                free(id); return mmd_chart_fail(p, cst, begin, mmd_chart_line_end_at(p, begin), cst == MMD_NO_MEMORY ? "out of memory" : (cst == MMD_LIMIT ? "subgraph title too long" : "invalid subgraph title"));
            }
        } else {
            size_t close = p->pos;
            while (close < p->len && p->s[close] != ']' && p->s[close] != '\n' && p->s[close] != '\r') close++;
            if (close >= p->len || p->s[close] != ']') {
                free(id);
                return mmd_chart_fail(p, MMD_SYNTAX, begin, mmd_chart_line_end_at(p, begin), "unclosed subgraph title");
            }
            size_t title_end = close;
            while (title_end > p->pos && (p->s[title_end - 1] == ' ' || p->s[title_end - 1] == '\t')) title_end--;
            label_span.end = title_end;
            if (title_end > p->pos) { int markdown = mmd_chart_label_is_markdown(p->s, p->pos, title_end); MmdStatus cst = mmd_chart_copy_display_checked(p, p->pos, title_end, markdown, &display_name); if (cst != MMD_OK) { free(id); return mmd_chart_fail(p, cst, begin, mmd_chart_line_end_at(p, begin), cst == MMD_NO_MEMORY ? "out of memory" : (cst == MMD_LIMIT ? "subgraph title too long" : "invalid subgraph title")); } }
            p->pos = close;
        }
        if (p->pos < p->len && p->s[p->pos] == ']') {
            p->pos++;
        } else {
            free(id);
            free(display_name);
            return mmd_chart_fail(p, MMD_SYNTAX, begin, p->pos, "unclosed subgraph title");
        }
    }
    if (b->subgraph_depth >= 16) {
        free(id);
        free(display_name);
        return mmd_chart_fail(p, MMD_LIMIT, begin, p->pos, "subgraph depth limit");
    }
    MmdSpan span;
    span.begin = begin;
    span.end = p->pos;
    MmdSpan empty;
    empty.begin = 0;
    empty.end = 0;
    size_t idx = SIZE_MAX;
    MmdStatus st = er_add_subgraph(b, id, display_name, b->current_subgraph, (MmdDirection)0, 0, empty, span, id_span, label_span, &idx);
    if (st != MMD_OK) return st;
    b->subgraph_stack[b->subgraph_depth++] = b->current_subgraph;
    b->current_subgraph = idx;
    return MMD_OK;
}
static MmdStatus er_parse_direction(ErBuilder *b) {
    MmdChartParser *p = &b->p;
    if (!er_keyword_at(p, "direction")) return MMD_OK;
    p->pos += 9;
    mmd_chart_skip_spaces(p);
    size_t begin = p->pos;
    MmdDirection dir = MMD_TB;
    if (mmd_chart_starts_with_at(p, p->pos, "TB")) dir = MMD_TB;
    else if (mmd_chart_starts_with_at(p, p->pos, "BT")) dir = MMD_BT;
    else if (mmd_chart_starts_with_at(p, p->pos, "LR")) dir = MMD_LR;
    else if (mmd_chart_starts_with_at(p, p->pos, "RL")) dir = MMD_RL;
    else return mmd_chart_fail(p, MMD_SYNTAX, begin, mmd_chart_line_end_at(p, begin), "invalid direction");
    size_t after_value = p->pos + 2;
    if (after_value < p->len && er_is_id_char((unsigned char)p->s[after_value])) return mmd_chart_fail(p, MMD_SYNTAX, begin, after_value, "invalid direction");
    p->pos = after_value;
    MmdSpan span;
    span.begin = begin;
    span.end = p->pos;
    if (b->current_subgraph != SIZE_MAX) {
        MmdErSubgraph *sg = &b->subgraphs[b->current_subgraph];
        sg->direction = dir;
        sg->has_direction = 1;
        sg->direction_span = span;
    } else {
        b->d.direction = dir;
        b->d.direction_span = span;
    }
    return MMD_OK;
}

static MmdStatus er_parse_impl(ErBuilder *b, const char *utf8, size_t length, size_t header_pos, MmdErDiagram **out, MmdDiagnostic *diag) {
    (void)out;
    MmdChartParser *p = &b->p;
    mmd_chart_parser_init(p, utf8, length, diag);
    b->current_subgraph = SIZE_MAX;
    b->subgraph_depth = 0;
    MmdStatus st = mmd_chart_validate_utf8(utf8, length);
    if (st != MMD_OK) return st;
    if (!mmd_chart_known_header_at(p, header_pos, "erDiagram")) {
        return mmd_chart_fail(p, MMD_SYNTAX, header_pos, header_pos + sizeof("erDiagram") - 1, "invalid erDiagram header");
    }
    p->pos = header_pos + sizeof("erDiagram") - 1;
    b->d.meta.header_span.begin = header_pos;
    b->d.meta.header_span.end = header_pos + sizeof("erDiagram") - 1;
    st = mmd_chart_parse_meta_lines(p, &b->d.meta);
    if (st != MMD_OK) return st;
    mmd_chart_take_frontmatter(p, &b->d.meta);
    while (p->pos < p->len) {
        mmd_chart_skip_spaces(p);
        if (p->pos < p->len && (p->s[p->pos] == '\n' || p->s[p->pos] == '\r')) { if (p->s[p->pos] == '\r' && p->pos + 1 < p->len && p->s[p->pos + 1] == '\n') p->pos += 2; else p->pos++; continue; }
        if (p->pos < p->len && p->s[p->pos] == ';') { p->pos++; continue; }
        if (p->pos < p->len && mmd_chart_starts_with_at(p, p->pos, "%%{")) {
            size_t end = mmd_chart_line_end_at(p, p->pos);
            return mmd_chart_fail(p, MMD_UNSUPPORTED, p->pos, end, "directive is not supported");
        }
        st = mmd_chart_skip_blank_and_comments(p);
        if (st != MMD_OK) return st;
        if (p->pos >= p->len) break;
        if (mmd_chart_starts_with_at(p, p->pos, "click") || mmd_chart_starts_with_at(p, p->pos, "link") || mmd_chart_starts_with_at(p, p->pos, "callback")) {
            size_t end = mmd_chart_line_end_at(p, p->pos);
            return mmd_chart_fail(p, MMD_UNSUPPORTED, p->pos, end, "interaction is not supported");
        }
        if (p->pos < p->len && p->s[p->pos] == '}') {
            if (b->subgraph_depth == 0) return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos + 1, "unexpected subgraph close");
            size_t closed = b->current_subgraph; b->current_subgraph = b->subgraph_stack[--b->subgraph_depth]; b->subgraphs[closed].span.end = p->pos + 1;
            p->pos++;
            continue;
        }
        if (er_keyword_at(p, "end")) {            if (b->subgraph_depth == 0) return mmd_chart_fail(p, MMD_SYNTAX, p->pos, p->pos + 3, "unexpected subgraph close");
            size_t closed = b->current_subgraph; b->current_subgraph = b->subgraph_stack[--b->subgraph_depth]; b->subgraphs[closed].span.end = p->pos + 3;
            p->pos += 3;
            continue;
        }
        if (er_keyword_at(p, "direction")) {
            st = er_parse_direction(b);
            if (st != MMD_OK) return st;
            continue;
        }
        if (er_keyword_at(p, "subgraph")) {
            st = er_parse_subgraph(b);
            if (st != MMD_OK) return st;
            continue;
        }
        if (er_keyword_at(p, "classDef")) {
            st = er_parse_classdef(b);
            if (st != MMD_OK) return st;
            continue;
        }
        if (er_keyword_at(p, "class")) {
            st = er_parse_class_assignment(b);
            if (st != MMD_OK) return st;
            continue;
        }
        if (er_keyword_at(p, "style")) {
            st = er_parse_style(b);
            if (st != MMD_OK) return st;
            continue;
        }
        size_t stmt_save = p->pos;
        st = er_parse_relation(b);
        if (st != MMD_OK) return st;
        if (p->pos != stmt_save) {
            mmd_chart_skip_spaces(p);
            if (p->pos < p->len && p->s[p->pos] == ';') { p->pos++; continue; }
            if (p->pos >= p->len) continue;
            char c = p->s[p->pos];
            if (c == '\n' || c == '\r' || c == '}' || c == '%') continue;
            return mmd_chart_fail(p, MMD_SYNTAX, p->pos, mmd_chart_line_end_at(p, p->pos), "invalid ER statement separator");
        }
        st = er_parse_entity(b);
        if (st != MMD_OK) return st;
        if (p->pos == stmt_save) return mmd_chart_fail(p, MMD_SYNTAX, p->pos, mmd_chart_line_end_at(p, p->pos), "invalid ER statement");
        mmd_chart_skip_spaces(p);
        if (p->pos < p->len && p->s[p->pos] == ';') { p->pos++; continue; }
        if (p->pos >= p->len) continue;
        char c = p->s[p->pos];
        if (c == '\n' || c == '\r' || c == '}' || c == '%') continue;
        return mmd_chart_fail(p, MMD_SYNTAX, p->pos, mmd_chart_line_end_at(p, p->pos), "invalid ER statement separator");
        /* CONTINUE_ER_P3 */
        return mmd_chart_fail(p, MMD_UNSUPPORTED, p->pos, mmd_chart_line_end_at(p, p->pos), "ER statement not implemented");
    }
    if (b->subgraph_depth != 0) return mmd_chart_fail(p, MMD_UNCLOSED_BLOCK, p->pos, p->pos, "unclosed subgraph");
    for (size_t i = 0; i < b->subgraph_count; i++) {
        if (b->subgraphs[i].has_direction) continue;
        if (b->subgraphs[i].parent != SIZE_MAX) {
            b->subgraphs[i].direction = b->subgraphs[b->subgraphs[i].parent].direction;
        } else {
            b->subgraphs[i].direction = b->d.direction;
        }
    }
    return MMD_OK;
}