#include "mermaid_parser.h"
#include <stdio.h>

void show_treemap(const MmdTreemap *t);
void show_treeview(const MmdTreeView *t);

static void show_tree_meta(const MmdChartMeta *m) {
    if (!m) return;
    printf(" meta title=%s title_span=%zu-%zu acc_title=%s acc_title_span=%zu-%zu acc_descr=%s acc_descr_span=%zu-%zu frontmatter=%s frontmatter_span=%zu-%zu header_span=%zu-%zu\n",
        m->title ? m->title : "", m->title_span.begin, m->title_span.end,
        m->acc_title ? m->acc_title : "", m->acc_title_span.begin, m->acc_title_span.end,
        m->acc_descr ? m->acc_descr : "", m->acc_descr_span.begin, m->acc_descr_span.end,
        m->frontmatter ? m->frontmatter : "", m->frontmatter_span.begin, m->frontmatter_span.end,
        m->header_span.begin, m->header_span.end);
}

void show_treemap(const MmdTreemap *t) {
    if (!t) return;
    show_tree_meta(&t->meta);
    printf(" treemap nodes=%zu class_defs=%zu\n", t->node_count, t->class_def_count);
    for (size_t i = 0; i < t->node_count; ++i) {
        const MmdTreemapNode *n = &t->nodes[i];
        printf(" treemap_node %zu label=%s", i, n->label ? n->label : "");
        if (n->parent == MMD_TREE_NO_PARENT) printf(" parent=none"); else printf(" parent=%zu", n->parent);
        printf(" depth=%zu kind=%s value=%.17g span=%zu-%zu label_span=%zu-%zu class=%s class_span=%zu-%zu value_span=%zu-%zu\n",
            n->depth, n->kind == MMD_TREEMAP_SECTION ? "section" : "leaf", n->value,
            n->span.begin, n->span.end, n->label_span.begin, n->label_span.end,
            n->class_name ? n->class_name : "", n->class_span.begin, n->class_span.end,
            n->value_span.begin, n->value_span.end);
    }
    for (size_t i = 0; i < t->class_def_count; ++i) {
        const MmdTreemapClassDef *d = &t->class_defs[i];
        printf(" treemap_classdef %zu name=%s style=%s span=%zu-%zu name_span=%zu-%zu style_span=%zu-%zu\n",
            i, d->name ? d->name : "", d->style_text ? d->style_text : "",
            d->span.begin, d->span.end, d->name_span.begin, d->name_span.end,
            d->style_span.begin, d->style_span.end);
    }
}

void show_treeview(const MmdTreeView *t) {
    if (!t) return;
    show_tree_meta(&t->meta);
    printf(" treeview nodes=%zu\n", t->node_count);
    for (size_t i = 0; i < t->node_count; ++i) {
        const MmdTreeViewNode *n = &t->nodes[i];
        printf(" treeview_node %zu label=%s", i, n->label ? n->label : "");
        if (n->parent == MMD_TREE_NO_PARENT) printf(" parent=none"); else printf(" parent=%zu", n->parent);
        printf(" depth=%zu dir=%d class=%s class_span=%zu-%zu icon=%s icon_name=%s icon_span=%zu-%zu desc=%s desc_span=%zu-%zu span=%zu-%zu label_span=%zu-%zu\n",
            n->depth, n->is_directory, n->class_name ? n->class_name : "", n->class_span.begin, n->class_span.end,
            n->icon_kind == MMD_TREE_ICON_OMITTED ? "omitted" : n->icon_kind == MMD_TREE_ICON_HIDDEN ? "hidden" : "reference",
            n->icon_name ? n->icon_name : "", n->icon_span.begin, n->icon_span.end,
            n->description ? n->description : "", n->description_span.begin, n->description_span.end,
            n->span.begin, n->span.end, n->label_span.begin, n->label_span.end);
    }
}
