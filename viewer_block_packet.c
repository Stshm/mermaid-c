#include "mermaid_parser.h"
#include <stdio.h>

#define STR(name,type,...) static const char *name(type v){static const char*a[]={__VA_ARGS__};return (unsigned)v<sizeof(a)/sizeof(a[0])?a[v]:"?";}
STR(shp,MmdShape,"RECT","ROUNDED_RECT","DIAMOND","CIRCLE","STADIUM","SUBROUTINE","CYLINDER","ASYMMETRIC","HEXAGON","PARALLELOGRAM","PARALLELOGRAM_ALT","TRAPEZOID","TRAPEZOID_ALT","DOUBLE_CIRCLE","ELLIPSE","NAMED")
STR(bik,MmdBlockItemKind,"NORMAL","COMPOSITE","ARROW","SPACE")
STR(bek,MmdBlockEdgeKind,"DIRECTED","UNDIRECTED","BIDIRECTIONAL")
STR(bad,MmdBlockArrowDirection,"LEFT","RIGHT","UP","DOWN","X","Y")
STR(bsk,MmdBlockStyleKind,"STYLE","CLASS_DEF","CLASS_ASSIGN","INLINE_CLASS")
STR(psk,MmdPacketSpecKind,"SINGLE","ABSOLUTE","RELATIVE")

static void print_escaped(const char *s) {
    if (!s) { printf("(null)"); return; }
    putchar(34);
    for (const unsigned char *p = (const unsigned char *)s; *p; ++p) {
        unsigned char c = *p;
        if (c == 34 || c == 92) { putchar(92); putchar(c); }
        else if (c == 10) { putchar(92); putchar(110); }
        else if (c == 13) { putchar(92); putchar(114); }
        else if (c == 9) { putchar(92); putchar(116); }
        else if (c < 32 || c == 127) { printf("\\x%02x", (unsigned)c); }
        else { putchar(c); }
    }
    putchar(34);
}

static void print_columns(const MmdBlockColumns *c) {
    if (!c) { printf("(none)"); return; }
    printf("has_spec=%d is_auto=%d count=%zu span=%zu-%zu", c->has_spec, c->is_auto, c->count, c->span.begin, c->span.end);
}

static void print_directions(const MmdBlockArrowDirection *dirs, size_t count) {
    if (!dirs || count == 0) { printf("(none)"); return; }
    for (size_t i = 0; i < count; ++i) {
        if (i) putchar(44);
        printf("%s", bad(dirs[i]));
    }
}

void show_block(const MmdDiagram *d) {
    const MmdBlockDiagram *b = mmd_diagram_block(d);
    if (!b) { printf(" block=(null)\n"); return; }
    printf(" block columns "); print_columns(&b->root_columns); printf("\n");
    printf(" block items=%zu edges=%zu styles=%zu\n", b->item_count, b->edge_count, b->style_count);
    for (size_t i = 0; i < b->item_count; ++i) {
        const MmdBlockItem *it = &b->items[i];
        printf(" item %zu kind=%s shape=%s id=", i, bik(it->kind), shp(it->shape));
        print_escaped(it->id);
        printf(" label="); print_escaped(it->label);
        if (it->parent == MMD_BLOCK_NO_PARENT) printf(" parent=(none)"); else printf(" parent=%zu", it->parent);
        printf(" width=%zu width_specified=%d columns=", it->width, it->width_specified);
        print_columns(it->columns);
        printf(" directions="); print_directions(it->directions, it->direction_count);
        printf(" span=%zu-%zu id_span=%zu-%zu label_span=%zu-%zu shape_span=%zu-%zu width_span=%zu-%zu columns_span=%zu-%zu end_span=%zu-%zu\n", it->span.begin, it->span.end, it->id_span.begin, it->id_span.end, it->label_span.begin, it->label_span.end, it->shape_span.begin, it->shape_span.end, it->width_span.begin, it->width_span.end, it->columns_span.begin, it->columns_span.end, it->end_span.begin, it->end_span.end);
    }
    for (size_t i = 0; i < b->edge_count; ++i) {
        const MmdBlockEdge *e = &b->edges[i];
        printf(" edge %zu from=%zu to=%zu kind=%s label=", i, e->from, e->to, bek(e->kind));
        print_escaped(e->label);
        printf(" span=%zu-%zu from_span=%zu-%zu to_span=%zu-%zu operator_span=%zu-%zu label_span=%zu-%zu\n", e->span.begin, e->span.end, e->from_span.begin, e->from_span.end, e->to_span.begin, e->to_span.end, e->operator_span.begin, e->operator_span.end, e->label_span.begin, e->label_span.end);
    }
    for (size_t i = 0; i < b->style_count; ++i) {
        const MmdBlockStyle *s = &b->styles[i];
        printf(" style %zu kind=%s target=", i, bsk(s->kind));
        print_escaped(s->target);
        printf(" class_name="); print_escaped(s->class_name);
        printf(" text="); print_escaped(s->text);
        printf(" span=%zu-%zu target_span=%zu-%zu class_span=%zu-%zu text_span=%zu-%zu\n", s->span.begin, s->span.end, s->target_span.begin, s->target_span.end, s->class_span.begin, s->class_span.end, s->text_span.begin, s->text_span.end);
    }
}

void show_packet(const MmdDiagram *d) {
    const MmdPacketDiagram *p = mmd_diagram_packet(d);
    if (!p) { printf(" packet=(null)\n"); return; }
    printf(" packet fields=%zu total_bits=%u config_span=%zu-%zu\n", p->field_count, (unsigned)p->total_bits, p->config_span.begin, p->config_span.end);
    printf(" config_yaml="); print_escaped(p->config_yaml);
    printf("\n");
    for (size_t i = 0; i < p->field_count; ++i) {
        const MmdPacketField *f = &p->fields[i];
        printf(" field %zu spec=%s start=%u end=%u count=%u label=", i, psk(f->spec), (unsigned)f->start_bit, (unsigned)f->end_bit, (unsigned)f->bit_count);
        print_escaped(f->label);
        printf(" span=%zu-%zu spec_span=%zu-%zu label_span=%zu-%zu\n", f->span.begin, f->span.end, f->spec_span.begin, f->spec_span.end, f->label_span.begin, f->label_span.end);
    }
}
