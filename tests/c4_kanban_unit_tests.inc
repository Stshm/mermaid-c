/* c4_kanban_unit_tests */
{
    MmdDiagram *dg = NULL;
    MmdStatus st;
    MmdDiagnostic d;
    const char *src;
    const MmdC4Diagram *c4;
    const MmdKanbanDiagram *kb;

    src = "C4Context\nPerson(a,\"A\")\nSystem(b,\"B\")\nRel(a,b,\"x\")\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(mmd_diagram_kind(dg) == MMD_DIAGRAM_C4);
        c4 = mmd_diagram_c4(dg);
        CHECK(c4 && c4->kind == MMD_C4_CONTEXT && c4->element_count == 2 && c4->relation_count == 1);
        if (c4) {
            CHECK(c4->elements[0].alias && strcmp(c4->elements[0].alias, "a") == 0);
            CHECK(c4->elements[0].label.set && strcmp(c4->elements[0].label.value, "A") == 0);
            CHECK(c4->relations[0].from_index == 0 && c4->relations[0].to_index == 1);
        }
        CHECK(mmd_diagram_kanban(dg) == NULL);
    }
    mmd_diagram_free(dg);

    src = "C4Container\nSystem_Boundary(b,\"B\") {\nPerson(a,\"A\")\n}\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        c4 = mmd_diagram_c4(dg);
        CHECK(c4 && c4->kind == MMD_C4_CONTAINER && c4->boundary_count == 1 && c4->element_count == 1);
        if (c4) {
            CHECK(c4->elements[0].parent_boundary == 0);
            CHECK(c4->boundaries[0].block_span.begin < c4->boundaries[0].block_span.end);
        }
    }
    mmd_diagram_free(dg);

    src = "C4Dynamic\nPerson(a,\"A\")\nSystem(b,\"B\")\nRelIndex(2,a,b,\"x\")\nRelIndex(1,b,a,\"y\")\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        c4 = mmd_diagram_c4(dg);
        CHECK(c4 && c4->kind == MMD_C4_DYNAMIC && c4->relation_count == 2);
        if (c4) {
            CHECK(c4->relations[0].kind == MMD_C4_RELATION_REL_INDEX && c4->relations[1].kind == MMD_C4_RELATION_REL_INDEX);
            CHECK(c4->relations[0].from_index == 0 && c4->relations[0].to_index == 1 && c4->relations[1].from_index == 1 && c4->relations[1].to_index == 0);
            CHECK(c4->relations[0].index.set && c4->relations[0].index.value == 2);
            CHECK(c4->relations[1].index.set && c4->relations[1].index.value == 1);
        }
    }
    mmd_diagram_free(dg);

    src = "C4Deployment\nDeployment_Node(n,\"N\")\nNode_L(l,\"L\")\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        c4 = mmd_diagram_c4(dg);
        CHECK(c4 && c4->kind == MMD_C4_DEPLOYMENT && c4->element_count == 2);
        if (c4) {
            CHECK(c4->elements[1].placement_hint == MMD_C4_PLACEMENT_LEFT);
        }
    }
    mmd_diagram_free(dg);

    src = "C4Context\nPerson(a,\"A\")\nPerson(a,\"B\")\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    mmd_diagram_free(dg);

    src = "C4Context\nPerson(a,\"A\")\nRel(a,c,\"x\")\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    mmd_diagram_free(dg);

    {
        MmdGraph *g = NULL;
        src = "C4Context\nPerson(a,\"A\")\n";
        st = mmd_parse(src, strlen(src), &g, &d); CHECK(st == MMD_UNSUPPORTED); mmd_graph_free(g);
        src = "C4Container\nPerson(a,\"A\")\n";
        st = mmd_parse(src, strlen(src), &g, &d); CHECK(st == MMD_UNSUPPORTED); mmd_graph_free(g);
        src = "C4Component\nPerson(a,\"A\")\n";
        st = mmd_parse(src, strlen(src), &g, &d); CHECK(st == MMD_UNSUPPORTED); mmd_graph_free(g);
        src = "C4Dynamic\nPerson(a,\"A\")\n";
        st = mmd_parse(src, strlen(src), &g, &d); CHECK(st == MMD_UNSUPPORTED); mmd_graph_free(g);
        src = "C4Deployment\nPerson(a,\"A\")\n";
        st = mmd_parse(src, strlen(src), &g, &d); CHECK(st == MMD_UNSUPPORTED); mmd_graph_free(g);
    }

    src = "kanban\nTodo[To Do]\nDoing[Doing]\nDone[Done]\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(mmd_diagram_kind(dg) == MMD_DIAGRAM_KANBAN);
        kb = mmd_diagram_kanban(dg);
        CHECK(kb && kb->column_count == 3 && kb->card_count == 0);
        if (kb) {
            CHECK(kb->columns[0].id && strcmp(kb->columns[0].id, "Todo") == 0);
            CHECK(kb->columns[0].label && strcmp(kb->columns[0].label, "To Do") == 0);
        }
        CHECK(mmd_diagram_c4(dg) == NULL);
    }
    mmd_diagram_free(dg);

    src = "kanban\n[To Do]\nTodo[To Do]\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        kb = mmd_diagram_kanban(dg);
        CHECK(kb && kb->column_count == 2);
        if (kb) {
            CHECK(kb->columns[0].id == NULL);
            CHECK(kb->columns[0].id_span.begin == 0 && kb->columns[0].id_span.end == 0);
            CHECK(kb->columns[1].id && strcmp(kb->columns[1].id, "Todo") == 0);
        }
    }
    mmd_diagram_free(dg);

    src = "kanban\nTodo[To Do]\n  task[Write]@{ assigned: \"Sato\", ticket: DOC-12, priority: High }\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        kb = mmd_diagram_kanban(dg);
        CHECK(kb && kb->column_count == 1 && kb->card_count == 1 && kb->metadata_count == 3);
        if (kb) {
            CHECK(kb->cards[0].id && strcmp(kb->cards[0].id, "task") == 0);
            CHECK(kb->cards[0].column == 0);
            CHECK(kb->cards[0].priority == MMD_KANBAN_PRIORITY_HIGH);
            CHECK(kb->cards[0].assigned_index != SIZE_MAX);
            CHECK(kb->cards[0].ticket_index != SIZE_MAX);
            CHECK(kb->cards[0].priority_index != SIZE_MAX);
        }
    }
    mmd_diagram_free(dg);

    src = "kanban\nA\n  x[1]\nB\n  x[2]\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        kb = mmd_diagram_kanban(dg);
        CHECK(kb && kb->column_count == 2 && kb->card_count == 2);
        if (kb) {
            CHECK(kb->cards[0].column == 0 && kb->cards[1].column == 1);
        }
    }
    mmd_diagram_free(dg);

    src = "kanban\nA[A]\nA[B]\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    mmd_diagram_free(dg);

    src = "kanban\nA\n  x[1]\n  x[2]\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    mmd_diagram_free(dg);

    dg = NULL;
    src = "kanban\nTodo[To Do]\n  Todo[Todo]@{ priority: High, }\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    CHECK(dg == NULL);
    mmd_diagram_free(dg);

    dg = NULL;
    src = "kanban\nTodo[To Do]\n  Todo[Todo]@{ assigned: \"Sato\", ticket: DOC-12, priority: High, }\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    CHECK(dg == NULL);
    mmd_diagram_free(dg);

    dg = NULL;
    src = "C4Context\nPerson(a,\"A\")\nSystem(b,\"B\")\nRel(a,b,\"x\")\nUpdateRelStyle(a,b,\"red\",\"blue\",1.25)\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        c4 = mmd_diagram_c4(dg);
        CHECK(c4 && c4->update_count == 1);
        if (c4) {
            CHECK(c4->updates[0].text_color.set && strcmp(c4->updates[0].text_color.value, "red") == 0);
            CHECK(c4->updates[0].line_color.set && strcmp(c4->updates[0].line_color.value, "blue") == 0);
            CHECK(c4->updates[0].offset_x.set && c4->updates[0].offset_x.value == 1.25);
            CHECK(c4->updates[0].offset_x.span.begin < c4->updates[0].offset_x.span.end);
        }
    }
    mmd_diagram_free(dg);

    dg = NULL;
    src = "C4Context\nPerson(a,\"A\")\nSystem(b,\"B\")\nRel(a,b,\"x\")\nUpdateRelStyle(a,b,$offsetX=1.25)\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        c4 = mmd_diagram_c4(dg);
        CHECK(c4 && c4->update_count == 1);
        if (c4) {
            CHECK(c4->updates[0].offset_x.set && c4->updates[0].offset_x.value == 1.25);
            CHECK(c4->updates[0].offset_x.span.begin < c4->updates[0].offset_x.span.end);
        }
    }
    mmd_diagram_free(dg);

    dg = NULL;
    src = "C4Context\nPerson(a,\"A\")\nSystem(b,\"B\")\nRel(a,b,\"x\")\nUpdateRelStyle(a,b,$offsetX=1.25,$unknown=1)\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    CHECK(dg == NULL);
    mmd_diagram_free(dg);

    dg = NULL;
    src = "C4Container\nSystem_Boundary(b,\"B\") {\nPerson(a,\"A\")\n}\nRel(a,a,\"x\")\nUpdateRelStyle(b,b,\"red\")\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    CHECK(dg == NULL);
    mmd_diagram_free(dg);

    dg = NULL;
    src = "C4Container\nSystem_Boundary(b,\"B\") {\nPerson(a,\"A\")\n}\nRel(a,a,\"x\")\nUpdateRelStyle(a,a,\"red\")\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        c4 = mmd_diagram_c4(dg);
        CHECK(c4 && c4->update_count == 1);
        if (c4) {
            CHECK(c4->updates[0].kind == MMD_C4_UPDATE_REL_STYLE);
            CHECK(c4->updates[0].from_index == 0 && c4->updates[0].to_index == 0);
        }
    }
    mmd_diagram_free(dg);

    dg = NULL;
    src = "C4Context\nPerson(a,\"A\")\nSystem(b,\"B\")\nRel(a,b,\"x\")\nRel(a,b,\"y\")\nUpdateRelStyle(a,b,\"red\")\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        c4 = mmd_diagram_c4(dg);
        CHECK(c4 && c4->relation_count == 2 && c4->update_count == 1);
    }
    mmd_diagram_free(dg);

    dg = NULL;
    src = "C4Container-old\nPerson(a,\"A\")\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st != MMD_OK || (mmd_diagram_kind(dg) != MMD_DIAGRAM_C4 && mmd_diagram_kind(dg) != MMD_DIAGRAM_KANBAN));
    mmd_diagram_free(dg);

    dg = NULL;
    src = "kanban-beta\nTodo[To Do]\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st != MMD_OK || (mmd_diagram_kind(dg) != MMD_DIAGRAM_C4 && mmd_diagram_kind(dg) != MMD_DIAGRAM_KANBAN));
    mmd_diagram_free(dg);

    dg = NULL;
    src = "kanban:\nTodo[To Do]\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st != MMD_OK || (mmd_diagram_kind(dg) != MMD_DIAGRAM_C4 && mmd_diagram_kind(dg) != MMD_DIAGRAM_KANBAN));
    mmd_diagram_free(dg);

    {
        MmdGraph *g = NULL;
        src = "C4Container-old\nPerson(a,\"A\")\n";
        st = mmd_parse(src, strlen(src), &g, &d); CHECK(st != MMD_UNSUPPORTED); mmd_graph_free(g);
        g = NULL;
        src = "kanban-beta\nTodo[To Do]\n";
        st = mmd_parse(src, strlen(src), &g, &d); CHECK(st != MMD_UNSUPPORTED); mmd_graph_free(g);
        g = NULL;
        src = "kanban:\nTodo[To Do]\n";
        st = mmd_parse(src, strlen(src), &g, &d); CHECK(st != MMD_UNSUPPORTED); mmd_graph_free(g);
    }

    dg = NULL;
    src = "C4Context\n  Person(a,\"日本語\")\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        c4 = mmd_diagram_c4(dg);
        CHECK(c4 && c4->element_count == 1);
        if (c4) {
            CHECK(src[c4->elements[0].span.begin] == 'P');
            CHECK(src[c4->elements[0].label.span.begin] == '"');
            CHECK(src[c4->elements[0].label.span.end - 1] == '"');
            CHECK(c4->elements[0].label.value && strcmp(c4->elements[0].label.value, "日本語") == 0);
        }
    }
    mmd_diagram_free(dg);

    dg = NULL;
    src = "C4Container\r\nSystem_Boundary(b,\"B\") {\r\nPerson(a,\"A\")\r\n}\r\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        c4 = mmd_diagram_c4(dg);
        CHECK(c4 && c4->boundary_count == 1);
        if (c4) {
            CHECK(src[c4->boundaries[0].span.begin] == 'S');
            CHECK(src[c4->boundaries[0].span.end - 1] == '}');
        }
    }
    mmd_diagram_free(dg);

    dg = NULL;
    src = "\xEF\xBB\xBFkanban\r\nTodo[日本語]\r\n  task[🚀]@{ assigned: \"Sato\", ticket: DOC-12, priority: High }\r\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        kb = mmd_diagram_kanban(dg);
        CHECK(kb && kb->column_count == 1 && kb->card_count == 1 && kb->metadata_count == 3);
        if (kb) {
            CHECK(src[kb->columns[0].span.begin] == 'T');
            CHECK(kb->columns[0].label && strcmp(kb->columns[0].label, "日本語") == 0);
            CHECK(src[kb->cards[0].span.begin] == 't');
            CHECK(src[kb->cards[0].span.end - 1] == '}');
            CHECK(kb->cards[0].label && strcmp(kb->cards[0].label, "🚀") == 0);
            CHECK(src[kb->metadata[0].key_span.begin] == 'a');
            CHECK(src[kb->metadata[0].value_span.begin] == '"');
            CHECK(src[kb->metadata[0].value_span.end - 1] == '"');
            CHECK(src[kb->metadata[1].key_span.begin] == 't');
            CHECK(src[kb->metadata[1].value_span.begin] == 'D');
            CHECK(src[kb->metadata[2].key_span.begin] == 'p');
            CHECK(src[kb->metadata[2].value_span.begin] == 'H');
        }
    }
    mmd_diagram_free(dg);
    /* §9 regression tests */
    dg = NULL;
    src = "C4Dynamic-old\nPerson(a,\"A\")\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st != MMD_OK || (mmd_diagram_kind(dg) != MMD_DIAGRAM_C4 && mmd_diagram_kind(dg) != MMD_DIAGRAM_KANBAN));
    mmd_diagram_free(dg);

    dg = NULL;
    src = "C4Context\ntitle Board\nPerson(a)\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX); CHECK(dg == NULL);
    mmd_diagram_free(dg);

    dg = NULL;
    src = "C4Context\ntitle Board\naccTitle\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX); CHECK(dg == NULL);
    mmd_diagram_free(dg);

    dg = NULL;
    src = "kanban\nWhat's next\nTo日本\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        kb = mmd_diagram_kanban(dg);
        CHECK(kb && kb->column_count == 2);
        if (kb) {
            CHECK(kb->columns[0].label && strcmp(kb->columns[0].label, "What's next") == 0);
            CHECK(kb->columns[1].label && strcmp(kb->columns[1].label, "To日本") == 0);
        }
    }
    mmd_diagram_free(dg);

    dg = NULL;
    src = "kanban\nTodo\naccDescr {\nline1\nline2\n}\n  card[x]\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        kb = mmd_diagram_kanban(dg);
        CHECK(kb && kb->column_count == 1 && kb->card_count == 1);
    }
    mmd_diagram_free(dg);

    dg = NULL;
    src = "kanban\nTodo   %% comment\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        kb = mmd_diagram_kanban(dg);
        CHECK(kb && kb->column_count == 1);
        if (kb) {
            CHECK(kb->columns[0].label && strcmp(kb->columns[0].label, "Todo") == 0);
            CHECK(src[kb->columns[0].span.end - 1] == 'o');
        }
    }
    mmd_diagram_free(dg);

    dg = NULL;
    src = "C4Context\nPerson(a,\"A\")\nPerson(b,\"B\")\nRel(a,b,\"x\") %% comment\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        c4 = mmd_diagram_c4(dg);
        CHECK(c4 && c4->relation_count == 1);
        if (c4) CHECK(src[c4->relations[0].span.end - 1] == ')');
    }
    mmd_diagram_free(dg);

    dg = NULL;
    src = "C4Context\nUpdateLayoutConfig(1) %% note\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        c4 = mmd_diagram_c4(dg);
        CHECK(c4 && c4->update_count == 1);
        if (c4) CHECK(src[c4->updates[0].span.end - 1] == ')');
    }
    mmd_diagram_free(dg);

    dg = NULL;
    src = "C4Context %%{init: {}}%%\nPerson(a,\"A\")\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_UNSUPPORTED); CHECK(dg == NULL);
    mmd_diagram_free(dg);

    dg = NULL;
    src = "C4Context\nPerson(a,\"A\")\n%%{init: {}}%%\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_UNSUPPORTED); CHECK(dg == NULL);
    mmd_diagram_free(dg);

    dg = NULL;
    src = "kanban %%{init: {}}%%\nTodo\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_UNSUPPORTED); CHECK(dg == NULL);
    mmd_diagram_free(dg);

    dg = NULL;
    src = "kanban\nTodo\n%%{init: {}}%%\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_UNSUPPORTED); CHECK(dg == NULL);
    mmd_diagram_free(dg);

    {
        char alias[65];
        char srcbuf[128];
        size_t i;
        for (i = 0; i < 64; i++) alias[i] = 'a';
        alias[64] = '\0';
        strcpy(srcbuf, "C4Context\nPerson(");
        strcat(srcbuf, alias);
        strcat(srcbuf, ",");
        strcat(srcbuf, "\"A\")\n");
        dg = NULL;
        st = mmd_parse_diagram(srcbuf, strlen(srcbuf), &dg, &d); CHECK(st == MMD_LIMIT); CHECK(dg == NULL);
        mmd_diagram_free(dg);
    }

    dg = NULL;
    src = "C4Deployment\nPerson(a,\"A\")\nDeployment_Node(n,\"N\") %%{init: {}}%%\n{\n}\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_UNSUPPORTED); CHECK(dg == NULL);
    mmd_diagram_free(dg);

    dg = NULL;
    src = "C4Context\nPerson(a,\"A\") %% comment\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        c4 = mmd_diagram_c4(dg);
        CHECK(c4 && c4->element_count == 1);
        if (c4) CHECK(src[c4->elements[0].span.end - 1] == ')');
    }
    mmd_diagram_free(dg);

    dg = NULL;
    src = "C4Context\nSystem_Boundary(b,\"B\") %% comment\n{\n}\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        c4 = mmd_diagram_c4(dg);
        CHECK(c4 && c4->boundary_count == 1);
        if (c4) {
            CHECK(src[c4->boundaries[0].span.end - 1] == '}');
            CHECK(src[c4->boundaries[0].block_span.end - 1] == '}');
        }
    }
    mmd_diagram_free(dg);

    dg = NULL;
    src = "C4Context\nSystem_Boundary(b,\"B\") {\n} %% comment\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        c4 = mmd_diagram_c4(dg);
        CHECK(c4 && c4->boundary_count == 1);
        if (c4) CHECK(src[c4->boundaries[0].span.end - 1] == '}');
    }
    mmd_diagram_free(dg);
}
