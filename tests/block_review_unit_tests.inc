/* part69_block_packet_review_tests */
do {
    MmdDiagram *dg = NULL;
    MmdDiagnostic d;
    MmdStatus st;
    const char *src;
    const MmdBlockDiagram *b;
    const MmdPacketDiagram *p;
    src = "block-beta\ncolumns 1\nA B\nA<-->B\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { b = mmd_diagram_block(dg); CHECK(b && b->edge_count == 1); }
    mmd_diagram_free(dg); dg = NULL;
    src = "block-beta\ncolumns 1\nA B C\nA-->B-->C\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { b = mmd_diagram_block(dg); CHECK(b && b->edge_count == 2); }
    mmd_diagram_free(dg); dg = NULL;
    src = "block-beta\ncolumns 1\nA B\nA-- \"data\" -->B\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { b = mmd_diagram_block(dg); CHECK(b && b->edge_count == 1); }
    mmd_diagram_free(dg); dg = NULL;
    src = "block-beta\ncolumns 1\nA(\"x\")-->B(\"y\")\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { b = mmd_diagram_block(dg); CHECK(b && b->item_count == 2 && b->edge_count == 1); }
    mmd_diagram_free(dg); dg = NULL;
    src = "block-beta\ncolumns 1\nA\nA-->Missing\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    mmd_diagram_free(dg); dg = NULL;
    src = "block-beta\ncolumns 1\nA-->C\nB A C\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { b = mmd_diagram_block(dg); CHECK(b && b->item_count == 3); if (b && b->item_count == 3) { CHECK(b->items[0].id && strcmp(b->items[0].id, "B") == 0); CHECK(b->items[1].id && strcmp(b->items[1].id, "A") == 0); CHECK(b->items[2].id && strcmp(b->items[2].id, "C") == 0); } }
    mmd_diagram_free(dg); dg = NULL;
    src = "block-beta\ncolumns 1\nA\nblock:G\nA\nend\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    mmd_diagram_free(dg); dg = NULL;
    src = "block-beta\ncolumns 1\nA[\"old\"]\nA[\"new\"]\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    mmd_diagram_free(dg); dg = NULL;
    src = "block-beta\ncolumns 1\nA\nclass A blue\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { b = mmd_diagram_block(dg); CHECK(b && b->item_count == 1 && b->style_count >= 1); }
    mmd_diagram_free(dg); dg = NULL;
    src = "block-beta\ncolumns 1\nA\nclassDef blue fill:#fff\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { b = mmd_diagram_block(dg); CHECK(b && b->style_count >= 1); }
    mmd_diagram_free(dg); dg = NULL;
    src = "block-beta\ncolumns 1\nA\nstyle Missing fill:red\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    mmd_diagram_free(dg); dg = NULL;
    src = "block-beta\ncolumns 1\nA; style A fill:red; B\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { b = mmd_diagram_block(dg); CHECK(b && b->item_count == 2 && b->style_count >= 1); }
    mmd_diagram_free(dg); dg = NULL;
    src = "block-beta\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    mmd_diagram_free(dg); dg = NULL;
    src = "block-beta\nA((x)\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    mmd_diagram_free(dg); dg = NULL;
    src = "block-beta\nA<[\"label\"](right)\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    mmd_diagram_free(dg); dg = NULL;
    src = "block-beta\nA<[\"label\"]>(right,)\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    mmd_diagram_free(dg); dg = NULL;
    src = "block-beta\nA\naccTitle: Test\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    mmd_diagram_free(dg); dg = NULL;
    {
        static char big[100000];
        size_t pos;
        int rc;
        pos = 0;
        rc = snprintf(big + pos, sizeof(big) - pos, "block-beta\n");
        if (rc > 0) pos += (size_t)rc;
        for (int i = 0; i < 4097; ++i) {
            rc = snprintf(big + pos, sizeof(big) - pos, "n%d ", i);
            if (rc < 0 || (size_t)rc >= sizeof(big) - pos) break;
            pos += (size_t)rc;
        }
        st = mmd_parse_diagram(big, pos, &dg, &d); CHECK(st == MMD_LIMIT);
        mmd_diagram_free(dg); dg = NULL;
        pos = 0;
        rc = snprintf(big + pos, sizeof(big) - pos, "block-beta\nA B\n");
        if (rc > 0) pos += (size_t)rc;
        for (int i = 0; i < 4097; ++i) {
            rc = snprintf(big + pos, sizeof(big) - pos, "A-->B\n");
            if (rc < 0 || (size_t)rc >= sizeof(big) - pos) break;
            pos += (size_t)rc;
        }
        st = mmd_parse_diagram(big, pos, &dg, &d); CHECK(st == MMD_LIMIT);
        mmd_diagram_free(dg); dg = NULL;
        pos = 0;
        rc = snprintf(big + pos, sizeof(big) - pos, "block-beta\nA\n");
        if (rc > 0) pos += (size_t)rc;
        for (int i = 0; i < 4097; ++i) {
            rc = snprintf(big + pos, sizeof(big) - pos, "style A x\n");
            if (rc < 0 || (size_t)rc >= sizeof(big) - pos) break;
            pos += (size_t)rc;
        }
        st = mmd_parse_diagram(big, pos, &dg, &d); CHECK(st == MMD_LIMIT);
        mmd_diagram_free(dg); dg = NULL;
    }
    src = "packet-beta\n0 - 3: \"a\"\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { p = mmd_diagram_packet(dg); CHECK(p && p->field_count == 1); }
    mmd_diagram_free(dg); dg = NULL;
    src = "packet-beta\n0-0: \"a\"\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { p = mmd_diagram_packet(dg); CHECK(p && p->field_count == 1 && p->fields[0].bit_count == 1 && p->fields[0].spec == MMD_PACKET_SPEC_ABSOLUTE); }
    mmd_diagram_free(dg); dg = NULL;
    src = "packet-beta\n0: \"a\"\ntitle Late\n+2: \"b\"\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { p = mmd_diagram_packet(dg); CHECK(p && p->field_count == 2); }
    mmd_diagram_free(dg); dg = NULL;
} while (0);
/* part70c_block_packet_review_tests */
do {
    MmdDiagram *dg = NULL; MmdDiagnostic d; MmdStatus st; const char *src;
    const MmdBlockDiagram *b; const MmdPacketDiagram *p;
    src = "block\nA<[\"label\"]>(right)\nA<[\"label\"]>(left)\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    mmd_diagram_free(dg); dg = NULL;
    src = "block\nA\nB\nA[\"x\"]\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { b = mmd_diagram_block(dg); CHECK(b && b->item_count == 2); if (b && b->item_count == 2) { CHECK(b->items[0].span.end == 7); CHECK(b->items[0].label && strcmp(b->items[0].label, "x") == 0); CHECK(b->items[0].label_span.begin == 12); CHECK(b->items[0].label_span.end == 15); } }
    mmd_diagram_free(dg); dg = NULL;
    src = "block\nA\nA\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { b = mmd_diagram_block(dg); CHECK(b && b->item_count == 1 && b->items[0].span.end == 7); }
    mmd_diagram_free(dg); dg = NULL;
    src = "block\nA[\"x\"]\nA[\"x\"]\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { b = mmd_diagram_block(dg); CHECK(b && b->item_count == 1 && b->items[0].span.end == 12); }
    mmd_diagram_free(dg); dg = NULL;
    src = "block\nA\nstyle A fill:red \t%% comment\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { b = mmd_diagram_block(dg); CHECK(b && b->style_count == 1); if (b && b->style_count == 1) { CHECK(strcmp(b->styles[0].text, "fill:red") == 0); CHECK(b->styles[0].text_span.end - b->styles[0].text_span.begin == 8); } }
    mmd_diagram_free(dg); dg = NULL;
    src = "block\nA\nclassDef blue fill:red  ; A\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { b = mmd_diagram_block(dg); CHECK(b && b->style_count >= 1); if (b && b->style_count >= 1) { CHECK(strcmp(b->styles[0].text, "fill:red") == 0); CHECK(b->styles[0].text_span.end - b->styles[0].text_span.begin == 8); } }
    mmd_diagram_free(dg); dg = NULL;
    src = "block\nA; accTitle: Test\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { b = mmd_diagram_block(dg); CHECK(b && b->meta.acc_title && strcmp(b->meta.acc_title, "Test") == 0); }
    mmd_diagram_free(dg); dg = NULL;
    src = "packet\n+ 3: \"a\"\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { p = mmd_diagram_packet(dg); CHECK(p && p->field_count == 1); if (p && p->field_count == 1) { CHECK(p->fields[0].spec == MMD_PACKET_SPEC_RELATIVE); CHECK(p->fields[0].bit_count == 3); CHECK(p->fields[0].start_bit == 0); CHECK(p->fields[0].end_bit == 2); CHECK(p->fields[0].spec_span.end - p->fields[0].spec_span.begin == 3); } }
    mmd_diagram_free(dg); dg = NULL;
    { char big[65536]; size_t pos=0; int rc=snprintf(big+pos,sizeof(big)-pos,"block-beta\ncolumns 1\n"); if(rc>0) pos+=(size_t)rc; for(int i=0;i<4096;++i){rc=snprintf(big+pos,sizeof(big)-pos,"n%d\n",i); if(rc<0||(size_t)rc>=sizeof(big)-pos) break; pos+=(size_t)rc;} rc=snprintf(big+pos,sizeof(big)-pos,"n0[\"first\"] --> n1\n"); if(rc>0) pos+=(size_t)rc; st=mmd_parse_diagram(big,pos,&dg,&d); CHECK(st==MMD_OK); if(st==MMD_OK){b=mmd_diagram_block(dg); CHECK(b&&b->item_count==4096);} mmd_diagram_free(dg); dg=NULL; }

    /* part71_block_p2_84 */
    src = "block\nA; accDescr {\ntext\n}\nB\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { b = mmd_diagram_block(dg); CHECK(b && b->item_count == 2); if (b && b->item_count == 2) { CHECK(b->items[0].span.begin == 6); CHECK(b->items[0].span.end == 7); CHECK(b->meta.acc_descr && strcmp(b->meta.acc_descr, "text") == 0); } }
    mmd_diagram_free(dg); dg = NULL;
    src = "block\nA\nB\nA:::blue\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    if (st == MMD_OK) { b = mmd_diagram_block(dg); CHECK(b && b->item_count == 2 && b->style_count == 1); if (b && b->item_count == 2 && b->style_count == 1) { CHECK(b->items[0].span.begin == 6); CHECK(b->items[0].span.end == 7); CHECK(b->styles[0].target && strcmp(b->styles[0].target, "A") == 0); CHECK(b->styles[0].target_span.begin == 10); CHECK(b->styles[0].target_span.end == 11); } }
    mmd_diagram_free(dg); dg = NULL;
    src = "block\nA(\"x\")\nA<[\"x\"]>(right)\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    mmd_diagram_free(dg); dg = NULL;
    src = "block\nA<[\"x\"]>(right)\nB\nA(\"x\")-->B\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
    mmd_diagram_free(dg); dg = NULL;
    src = "block\nA\nA(\"x\")\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    mmd_diagram_free(dg); dg = NULL;
    src = "block\nA\nA<[\"x\"]>(right)\n";
    st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
    mmd_diagram_free(dg); dg = NULL;
} while (0);
