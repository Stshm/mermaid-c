/* part69_block_packet_review_alloc_tests */
do {
    const char *s;
    s = "block-beta\ncolumns 1\nA B\nA<-->B\n"; run_input("bp_review_bidir", s, MMD_OK);
    s = "block-beta\ncolumns 1\nA B C\nA-->B-->C\n"; run_input("bp_review_chain", s, MMD_OK);
    s = "block-beta\ncolumns 1\nA B\nA-- \"data\" -->B\n"; run_input("bp_review_label_edge", s, MMD_OK);
    s = "block-beta\ncolumns 1\nA(\"x\")-->B(\"y\")\n"; run_input("bp_review_label_nodes", s, MMD_OK);
    s = "block-beta\ncolumns 1\nA\nA-->Missing\n"; run_input("bp_review_missing_ref", s, MMD_SYNTAX);
    s = "block-beta\ncolumns 1\nA-->C\nB A C\n"; run_input("bp_review_forward_ref", s, MMD_OK);
    s = "block-beta\ncolumns 1\nA\nblock:G\nA\nend\n"; run_input("bp_review_scope_conflict", s, MMD_SYNTAX);
    s = "block-beta\ncolumns 1\nA[\"old\"]\nA[\"new\"]\n"; run_input("bp_review_label_conflict", s, MMD_SYNTAX);
    s = "block-beta\ncolumns 1\nA\nclass A blue\n"; run_input("bp_review_class", s, MMD_OK);
    s = "block-beta\ncolumns 1\nA\nclassDef blue fill:#fff\n"; run_input("bp_review_classdef", s, MMD_OK);
    s = "block-beta\ncolumns 1\nA\nstyle Missing fill:red\n"; run_input("bp_review_style_missing", s, MMD_SYNTAX);
    s = "block-beta\ncolumns 1\nA; style A fill:red; B\n"; run_input("bp_review_style_semicolon", s, MMD_OK);
    s = "block-beta\ncolumns 1\nA\nstyle A fill:red %% comment\n"; run_input("bp_review_style_comment", s, MMD_OK);
    s = "block-beta\n"; run_input("bp_review_empty", s, MMD_SYNTAX);
    s = "block-beta\nA((x)\n"; run_input("bp_review_unclosed_circle", s, MMD_SYNTAX);
    s = "block-beta\nA<[\"label\"](right)\n"; run_input("bp_review_arrow_missing_gt", s, MMD_SYNTAX);
    s = "block-beta\nA<[\"label\"]>(right,)\n"; run_input("bp_review_arrow_empty_dir", s, MMD_SYNTAX);
    s = "block-beta\nA\naccTitle: Test\n"; run_input("bp_review_acc_title", s, MMD_OK);
    s = "packet-beta\n0 - 3: \"a\"\n"; run_input("pk_review_space", s, MMD_OK);
    s = "packet-beta\n0-0: \"a\"\n"; run_input("pk_review_single_range", s, MMD_OK);
    s = "packet-beta\n0: \"a\"\ntitle Late\n+2: \"b\"\n"; run_input("pk_review_late_meta", s, MMD_OK);
} while (0);
/* part70c_block_packet_review_alloc_tests */
do {
    const char *s;
    s = "block\nA<[\"label\"]>(right)\nA<[\"label\"]>(left)\n"; run_input("bp70c_arrow_conflict", s, MMD_SYNTAX);
    s = "block\nA\nB\nA[\"x\"]\n"; run_input("bp70c_same_id_label", s, MMD_OK);
    s = "block\nA\nA\n"; run_input("bp70c_same_id_plain", s, MMD_OK);
    s = "block\nA[\"x\"]\nA[\"x\"]\n"; run_input("bp70c_same_id_shape", s, MMD_OK);
    s = "block\nA\nstyle A fill:red \t%% comment\n"; run_input("bp70c_style_trailing", s, MMD_OK);
    s = "block\nA\nclassDef blue fill:red  ; A\n"; run_input("bp70c_classdef_trailing", s, MMD_OK);
    s = "block\nA; accTitle: Test\n"; run_input("bp70c_meta_semicolon", s, MMD_OK);
    s = "packet\n+ 3: \"a\"\n"; run_input("pk70c_relative_space", s, MMD_OK);

    /* part71_block_p2_84 */
    s = "block\nA; accDescr {\ntext\n}\nB\n"; run_input("bp71_acc_descr_multiline", s, MMD_OK);
    s = "block\nA\nB\nA:::blue\n"; run_input("bp71_inline_class_span", s, MMD_OK);
    s = "block\nA(\"x\")\nA<[\"x\"]>(right)\n"; run_input("bp71_arrow_shape_conflict1", s, MMD_SYNTAX);
    s = "block\nA<[\"x\"]>(right)\nB\nA(\"x\")-->B\n"; run_input("bp71_arrow_shape_conflict2", s, MMD_SYNTAX);
    s = "block\nA\nA(\"x\")\n"; run_input("bp71_bare_then_shape", s, MMD_OK);
    s = "block\nA\nA<[\"x\"]>(right)\n"; run_input("bp71_bare_then_arrow", s, MMD_OK);
} while (0);
