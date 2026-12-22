#include "mermaid_parser.h"
#include <stdio.h>
#include <stddef.h>

static const char *dir_name(MmdDirection d) {
    switch (d) {
        case MMD_TB: return "TB";
        case MMD_BT: return "BT";
        case MMD_LR: return "LR";
        case MMD_RL: return "RL";
        default: return "?";
    }
}

static const char *skind(MmdStateKind k) {
    switch (k) {
        case MMD_STATE_NORMAL: return "NORMAL";
        case MMD_STATE_START: return "START";
        case MMD_STATE_END: return "END";
        case MMD_STATE_CHOICE: return "CHOICE";
        case MMD_STATE_FORK: return "FORK";
        case MMD_STATE_JOIN: return "JOIN";
        default: return "?";
    }
}

static const char *npos(MmdSequenceNotePosition p) {
    switch (p) {
        case MMD_SEQUENCE_NOTE_LEFT: return "LEFT";
        case MMD_SEQUENCE_NOTE_RIGHT: return "RIGHT";
        case MMD_SEQUENCE_NOTE_OVER: return "OVER";
        default: return "?";
    }
}

void show_state(const MmdDiagram *d) {
    const MmdStateDiagram *sd = mmd_diagram_state(d);
    if (!sd) {
        printf(" not rendered\n");
        return;
    }

    printf(" dir=%s states=%zu regions=%zu transitions=%zu notes=%zu class_defs=%zu class_assignments=%zu acc_title=%s acc_descr=%s\n",
           dir_name(sd->direction), sd->state_count, sd->region_count, sd->transition_count,
           sd->note_count, sd->class_def_count, sd->class_assignment_count,
           sd->acc_title ? sd->acc_title : "(none)", sd->acc_descr ? sd->acc_descr : "(none)");

    if (sd->acc_title) {
        printf(" acc_title_span=%zu-%zu\n", sd->acc_title_span.begin, sd->acc_title_span.end);
    }
    if (sd->acc_descr) {
        printf(" acc_descr_span=%zu-%zu\n", sd->acc_descr_span.begin, sd->acc_descr_span.end);
    }

    for (size_t i = 0; i < sd->state_count; ++i) {
        const MmdState *x = &sd->states[i];
        printf(" state %zu id=%s name=%s desc=%s kind=%s region=%zu span=%zu-%zu id_span=%zu-%zu name_span=%zu-%zu desc_span=%zu-%zu composite=%zu\n",
               i, x->id ? x->id : "", x->display_name ? x->display_name : "", x->description ? x->description : "",
               skind(x->kind), x->region, x->span.begin, x->span.end, x->id_span.begin, x->id_span.end,
               x->display_name_span.begin, x->display_name_span.end, x->description_span.begin, x->description_span.end,
               x->composite_region);
    }

    for (size_t i = 0; i < sd->region_count; ++i) {
        const MmdStateRegion *r = &sd->regions[i];
        printf(" region %zu parent_state=%zu dir=%s states=%zu transitions=%zu span=%zu-%zu\n",
               i, r->parent_state, dir_name(r->direction), r->state_count, r->transition_count,
               r->span.begin, r->span.end);
        for (size_t j = 0; j < r->state_count; ++j) {
            printf(" region_state %zu %zu\n", i, r->states[j]);
        }
        for (size_t j = 0; j < r->transition_count; ++j) {
            printf(" region_transition %zu %zu\n", i, r->transitions[j]);
        }
    }

    for (size_t i = 0; i < sd->transition_count; ++i) {
        const MmdStateTransition *t = &sd->transitions[i];
        printf(" transition %zu %zu->%zu region=%zu span=%zu-%zu label_span=%zu-%zu label=%s\n",
               i, t->from, t->to, t->region, t->span.begin, t->span.end, t->label_span.begin, t->label_span.end,
               t->label ? t->label : "");
    }

    for (size_t i = 0; i < sd->note_count; ++i) {
        const MmdStateNote *n = &sd->notes[i];
        printf(" note %zu pos=%s target=%zu span=%zu-%zu label_span=%zu-%zu label=%s\n",
               i, npos(n->position), n->target, n->span.begin, n->span.end, n->label_span.begin, n->label_span.end,
               n->label ? n->label : "");
    }

    for (size_t i = 0; i < sd->class_def_count; ++i) {
        const MmdStateClassDef *c = &sd->class_defs[i];
        printf(" class_def %zu name=%s properties=%s span=%zu-%zu\n",
               i, c->name ? c->name : "", c->properties ? c->properties : "", c->span.begin, c->span.end);
    }

    for (size_t i = 0; i < sd->class_assignment_count; ++i) {
        const MmdStateClassAssignment *a = &sd->class_assignments[i];
        printf(" class_assign %zu class=%s target=%s span=%zu-%zu\n",
               i, a->class_name ? a->class_name : "", a->target ? a->target : "", a->span.begin, a->span.end);
    }
}
