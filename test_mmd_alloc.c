#include "mermaid_parser.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int track;
static long fail_at;
static long alloc_count;
static int injection_reached;
static int failures;
static int tracker_overflow;
static int untracked_free;
static size_t tracked_count;

#define HASH_CAP 65536u
static void *hkey[HASH_CAP];
static unsigned char hstate[HASH_CAP];

static size_t hash_ptr(void *p) {
    size_t x = (size_t)p;
    x ^= x >> 16;
    x *= 0x9e3779b9u;
    x ^= x >> 13;
    return x;
}

static void track_add(void *p) {
    if (!p) return;
    size_t i = hash_ptr(p) & (HASH_CAP - 1);
    for (size_t n = 0; n < HASH_CAP; n++) {
        if (hstate[i] != 1) {
            hkey[i] = p;
            hstate[i] = 1;
            tracked_count++;
            return;
        }
        if (hkey[i] == p) return;
        i = (i + 1) & (HASH_CAP - 1);
    }
    tracker_overflow = 1;
}

static int track_remove(void *p) {
    if (!p) return 1;
    size_t i = hash_ptr(p) & (HASH_CAP - 1);
    for (size_t n = 0; n < HASH_CAP; n++) {
        if (hstate[i] == 0) return 0;
        if (hstate[i] == 1 && hkey[i] == p) {
            hstate[i] = 2;
            tracked_count--;
            return 1;
        }
        i = (i + 1) & (HASH_CAP - 1);
    }
    return 0;
}

void *__real_malloc(size_t size);
void __real_free(void *ptr);
void *__real_realloc(void *ptr, size_t size);
void *__real_calloc(size_t count, size_t size);
char *__real_strdup(const char *s);

void *__wrap_malloc(size_t size) {
    if (track) {
        if (fail_at >= 0 && alloc_count == fail_at) {
            alloc_count++;
            injection_reached = 1;
            return NULL;
        }
        alloc_count++;
        void *p = __real_malloc(size);
        if (p) track_add(p);
        return p;
    }
    return __real_malloc(size);
}

void __wrap_free(void *ptr) {
    if (track && ptr) {
        if (!track_remove(ptr)) untracked_free = 1;
    }
    __real_free(ptr);
}

void *__wrap_realloc(void *ptr, size_t size) {
    if (track) {
        if (fail_at >= 0 && alloc_count == fail_at) {
            alloc_count++;
            injection_reached = 1;
            return NULL;
        }
        alloc_count++;
        void *r = __real_realloc(ptr, size);
        if (r) {
            if (ptr && !track_remove(ptr)) untracked_free = 1;
            track_add(r);
        }
        return r;
    }
    return __real_realloc(ptr, size);
}

void *__wrap_calloc(size_t count, size_t size) {
    if (track) {
        if (fail_at >= 0 && alloc_count == fail_at) {
            alloc_count++;
            injection_reached = 1;
            return NULL;
        }
        alloc_count++;
        void *p = __real_calloc(count, size);
        if (p) track_add(p);
        return p;
    }
    return __real_calloc(count, size);
}

char *__wrap_strdup(const char *s) {
    if (track) {
        if (fail_at >= 0 && alloc_count == fail_at) {
            alloc_count++;
            injection_reached = 1;
            return NULL;
        }
        alloc_count++;
        char *r = __real_strdup(s);
        if (r) track_add((void *)r);
        return r;
    }
    return __real_strdup(s);
}

static void alloc_begin(long fail) {
    track = 1;
    fail_at = fail;
    alloc_count = 0;
    injection_reached = 0;
    tracked_count = 0;
    tracker_overflow = 0;
    untracked_free = 0;
    memset(hstate, 0, sizeof hstate);
}

static void alloc_end(void) {
    track = 0;
    fail_at = -1;
}

static void run_input(const char *name, const char *src, MmdStatus expected) {
    MmdDiagram *dg = NULL;
    MmdDiagnostic d;
    MmdStatus st;
    long count;
    int out_nonnull, live, overflow, untracked, reached, bad;

    memset(&d, 0, sizeof d);
    alloc_begin(-1);
    st = mmd_parse_diagram(src, strlen(src), &dg, &d);
    count = alloc_count;
    out_nonnull = (dg != NULL);
    if (out_nonnull) mmd_diagram_free(dg);
    live = (tracked_count != 0);
    overflow = tracker_overflow;
    untracked = untracked_free;
    alloc_end();

    bad = 0;
    if (st != expected) bad = 1;
    if (out_nonnull != (expected == MMD_OK)) bad = 1;
    if (count <= 0) bad = 1;
    if (live) bad = 1;
    if (overflow) bad = 1;
    if (untracked) bad = 1;
    if (bad) {
        printf("NO_INJ_FAIL name=%s st=%d expected=%d span=%zu,%zu live=%d\n",
               name, st, expected, d.span.begin, d.span.end, live);
        failures++;
    }

    for (long f = 0; f < count; f++) {
        dg = NULL;
        memset(&d, 0, sizeof d);
        alloc_begin(f);
        st = mmd_parse_diagram(src, strlen(src), &dg, &d);
        out_nonnull = (dg != NULL);
        if (out_nonnull) mmd_diagram_free(dg);
        live = (tracked_count != 0);
        overflow = tracker_overflow;
        untracked = untracked_free;
        reached = injection_reached;
        alloc_end();

        bad = 0;
        if (!reached) bad = 1;
        if (st == MMD_OK) bad = 1;
        if (st != MMD_NO_MEMORY) bad = 1;
        if (out_nonnull) bad = 1;
        if (d.span.begin != 0 || d.span.end != 0) bad = 1;
        if (live) bad = 1;
        if (overflow) bad = 1;
        if (untracked) bad = 1;
        if (bad) {
            printf("ALLOC_FAIL name=%s f=%ld st=%d span=%zu,%zu live=%d\n",
                   name, f, st, d.span.begin, d.span.end, live);
            failures++;
        }
    }
}

static char *make_usecase_nodes(size_t n) {
    const char *head = "usecase\n";
    size_t hl = strlen(head);
    size_t cap = hl + 1;
    for (size_t i = 0; i < n; ++i) {
        char tmp[32];
        int len = snprintf(tmp, sizeof tmp, "A%zu\n", i);
        if (len < 0 || len >= (int)sizeof tmp) return NULL;
        cap += (size_t)len;
    }
    char *buf = (char *)malloc(cap);
    if (!buf) return NULL;
    char *p = buf;
    memcpy(p, head, hl);
    p += hl;
    for (size_t i = 0; i < n; ++i) {
        char tmp[32];
        int len = snprintf(tmp, sizeof tmp, "A%zu\n", i);
        if (len < 0 || len >= (int)sizeof tmp) { free(buf); return NULL; }
        memcpy(p, tmp, (size_t)len);
        p += len;
    }
    *p = 0;
    return buf;
}

static char *make_class_annotations(size_t n) {
    const char *head = "classDiagram\n";
    const char *line = "class A <<x>>\n";
    size_t hl = strlen(head);
    size_t ll = strlen(line);
    char *buf = malloc(hl + n * ll + 1);
    if (!buf) return NULL;
    char *p = buf;
    memcpy(p, head, hl);
    p += hl;
    for (size_t i = 0; i < n; i++) {
        memcpy(p, line, ll);
        p += ll;
    }
    *p = 0;
    return buf;
}

static char *make_tree_nodes(size_t n, int treemap) {
    const char *header = treemap ? "treemap\n" : "treeView\n";
    const char *line = treemap ? "'A': 1\n" : "A\n";
    size_t hlen = strlen(header);
    size_t llen = strlen(line);
    char *buf = (char *)malloc(hlen + n * llen + 1u);
    if (!buf) return NULL;
    memcpy(buf, header, hlen);
    for (size_t i = 0; i < n; i++) memcpy(buf + hlen + i * llen, line, llen);
    buf[hlen + n * llen] = '\0';
    return buf;
}

int main(void) {
    const char *cls = "classDiagram\nclass A\nclass B\nA --> B : uses\n";
    const char *er = "erDiagram\nA {\n int id\n}\nB {\n string name\n}\nA ||--|| B : owns\n";
    const char *cls_fm = "---\ntitle: x\n---\nclassDiagram\nclass A\n";
    const char *er_fm = "---\ntitle: x\n---\nerDiagram\nA ||--|| B : owns\n";
    const char *cls_complex = "classDiagram\nnamespace NS {\nclass A\nclass B\nA --> B : uses\nA : +method()\n}\nclass C\nclass D\nC --> D : \"label\"\n";
    const char *er_complex = "erDiagram\nA {\n int id\n}\nB {\n string name\n}\nA ||--|| B : owns\nsubgraph S\nB\nend\nclassDef style fill:#fff\nA:::style ||--|| B : owns\n";
    const char *cls_meta = "classDiagram\ntitle T\naccTitle: AT\naccDescr: AD\nclass A\n";
    const char *er_meta = "erDiagram\ntitle T\naccTitle: AT\naccDescr: AD\nA ||--|| B : owns\n";
    const char *syntax = "classDiagram\nclass A\nA -->\n";

    run_input("cls", cls, MMD_OK);
    run_input("er", er, MMD_OK);
    run_input("cls_fm", cls_fm, MMD_OK);
    run_input("er_fm", er_fm, MMD_OK);
    run_input("cls_complex", cls_complex, MMD_OK);
    run_input("er_complex", er_complex, MMD_OK);
    run_input("cls_meta", cls_meta, MMD_OK);
    run_input("er_meta", er_meta, MMD_OK);
    const char *uc = "usecase\nactor User\nLogin\nUser --> Login\n";
    const char *uc_fm = "---\ntitle: x\n---\nusecase\nactor User\njson Payload@{ \"a\": 1 }:::data\nUser --> Payload\nclassDef data stroke:#000\nstyle Payload stroke-width:2px\n";
    const char *uc_syntax = "usecase\nactor User\nUser -->\n";
    /* uc_alloc_fix_part13b */
    const char *uc_label_no_op = "usecase\nA -- \"label\"\n";
    const char *uc_markdown_label_no_op = "usecase\nA -- `line1\nline2`\n";
    const char *uc_label_arrow_bad = "usecase\nA -- \"label\" -> B\n";
    const char *uc_label_dash_bad = "usecase\nA -- \"label\" -- B\n";
    const char *uc_label_arrow_ok = "usecase\nA -- \"label\" --> B\n";
    const char *uc_markdown_label_arrow_ok = "usecase\nA -- `line1\nline2` --> B\n";
    const char *uc_note_markdown_ok = "usecase\nactor A\nnote for A `note1\nnote2`\n";
    const char *uc_relation_note_markdown_ok = "usecase\nactor A\nA -- `line1\nline2` --> B\nnote for A `note1\nnote2`\n";

    run_input("uc", uc, MMD_OK);
    run_input("uc_fm", uc_fm, MMD_OK);
    run_input("uc_syntax", uc_syntax, MMD_SYNTAX);
    run_input("uc_label_no_op", uc_label_no_op, MMD_SYNTAX);
    run_input("uc_markdown_label_no_op", uc_markdown_label_no_op, MMD_SYNTAX);
    run_input("uc_label_arrow_bad", uc_label_arrow_bad, MMD_SYNTAX);
    run_input("uc_label_dash_bad", uc_label_dash_bad, MMD_SYNTAX);
    run_input("uc_label_arrow_ok", uc_label_arrow_ok, MMD_OK);
    run_input("uc_markdown_label_arrow_ok", uc_markdown_label_arrow_ok, MMD_OK);
    run_input("uc_note_markdown_ok", uc_note_markdown_ok, MMD_OK);
    run_input("uc_relation_note_markdown_ok", uc_relation_note_markdown_ok, MMD_OK);

    const char *tm = "treemap\n'A'\n    'B': 1\n";
    const char *tv = "treeView\nsrc/\n    index.js\n";
    const char *tm_fm = "---\ntitle: x\n---\ntreemap\n'A'\n    'B': 1\n";
    const char *tv_fm = "---\ntitle: x\n---\ntreeView\nsrc/\n    index.js\n";
    const char *tm_class = "treemap\n'A':::c\n    'B': 1:::c\nclassDef c fill:#fff;\n";
    const char *tv_ann = "treeView\nsrc/ :::highlight icon(logos:react) ## desc\n    index.js\n";
    const char *tm_syntax = "treemap\n'A'\n    'B': x\n";
    const char *tv_syntax = "treeView\n''\n";
    run_input("tm", tm, MMD_OK);
    run_input("tv", tv, MMD_OK);
    run_input("tm_fm", tm_fm, MMD_OK);
    run_input("tv_fm", tv_fm, MMD_OK);
    run_input("tm_class", tm_class, MMD_OK);
    run_input("tv_ann", tv_ann, MMD_OK);
    run_input("tm_syntax", tm_syntax, MMD_SYNTAX);
    run_input("tv_syntax", tv_syntax, MMD_SYNTAX);
    const char *tm_meta_invalid = "treemap\ntitle Sample\nInvalid\n";
    const char *tm_meta_empty = "treemap\ntitle Sample\n";
    const char *tm_meta_unclosed = "treemap\ntitle Sample\naccDescr { unclosed\n";
    run_input("tm_meta_invalid", tm_meta_invalid, MMD_SYNTAX);
    run_input("tm_meta_empty", tm_meta_empty, MMD_SYNTAX);
    run_input("tm_meta_unclosed", tm_meta_unclosed, MMD_SYNTAX);
      /* part44_alloc_tests */
      const char *tv_meta_late_ok = "treeView\nroot/\n  title Late\n  file\n";
      const char *tm_meta_late_ok = "treemap\n'root'\n  title Late\n  'leaf': 1\n";
      const char *tv_acc_unclosed = "treeView\nroot/\n  accDescr { unclosed\n";
      run_input("tv_meta_late_ok", tv_meta_late_ok, MMD_OK);
      run_input("tm_meta_late_ok", tm_meta_late_ok, MMD_OK);
      run_input("tv_acc_unclosed", tv_acc_unclosed, MMD_SYNTAX);
      const char *tv_tab_border_a = "treeView\n    root/\n\t└── main.c\n";
      const char *tv_tab_border_b = "treeView\n\troot/\n    └── main.c\n";
      run_input("tv_tab_border_a", tv_tab_border_a, MMD_OK);
      run_input("tv_tab_border_b", tv_tab_border_b, MMD_OK);
    /* part62_block_packet_alloc_tests */
    const char *bp = "block-beta\ncolumns 1\n  a b";
    const char *bp_fm = "---\ntitle: x\n---\nblock-beta\ncolumns 1\n  a b";
    const char *bp_meta = "block-beta\ntitle T\naccTitle: AT\naccDescr: AD\ncolumns 1\n  a b";
    const char *bp_complex = "block-beta\ncolumns 1\n  db((\"DB\"))\n  block:ID\n    A\n    B[\"wide\"]\n    C\n  end\n  D\n  ID --> D\n  C --> D\n  style B fill:#969";
    const char *bp_nested = "block-beta\ncolumns 1\n  block:ID\n    columns 2\n    a b\n  end";
    const char *bp_arrow = "block-beta\ncolumns 1\n  blockArrowId6<[\"&nbsp;&nbsp;&nbsp;\"]>(down)";
    const char *bp_edge_label = "block-beta\ncolumns 1\n  A-- \"X\" -->B";
    const char *bp_class = "block-beta\ncolumns 1\n  A:::cls";
    const char *bp_many = "block-beta\ncolumns 1\n  a b c d e f g h i j";
    const char *bp_syntax = "block-beta\ncolumns 1\n  a -->";
    const char *pk = "packet-beta\n0-15: \"Source Port\"\n16-31: \"Destination Port\"";
    const char *pk_fm = "---\ntitle: x\n---\npacket-beta\n0-15: \"a\"";
    const char *pk_meta = "packet-beta\ntitle T\n0-15: \"a\"";
    const char *pk_single = "packet-beta\n0: \"a\"";
    const char *pk_rel = "packet-beta\n+16: \"a\"";
    const char *pk_mix = "packet-beta\n+16: \"a\"\n16-31: \"b\"";
    const char *pk_many = "packet-beta\n0-0: \"a\"\n1-1: \"b\"\n2-2: \"c\"\n3-3: \"d\"\n4-4: \"e\"\n5-5: \"f\"\n6-6: \"g\"\n7-7: \"h\"\n8-8: \"i\"\n9-9: \"j\"";
    const char *pk_syntax = "packet-beta\n0-15:";
    const char *pk_reversed = "packet-beta\n15-0: \"a\"";
    const char *pk_zero = "packet-beta\n+0: \"a\"";
    const char *pk_gap = "packet-beta\n0-15: \"a\"\n17-31: \"b\"";
    run_input("bp", bp, MMD_OK);
    run_input("bp_fm", bp_fm, MMD_OK);
    run_input("bp_meta", bp_meta, MMD_OK);
    run_input("bp_complex", bp_complex, MMD_OK);
    run_input("bp_nested", bp_nested, MMD_OK);
    run_input("bp_arrow", bp_arrow, MMD_OK);
    run_input("bp_edge_label", bp_edge_label, MMD_SYNTAX);
    run_input("bp_class", bp_class, MMD_OK);
    run_input("bp_many", bp_many, MMD_OK);
    run_input("bp_syntax", bp_syntax, MMD_SYNTAX);
    run_input("pk", pk, MMD_OK);
    run_input("pk_fm", pk_fm, MMD_OK);
    run_input("pk_meta", pk_meta, MMD_OK);
    run_input("pk_single", pk_single, MMD_OK);
    run_input("pk_rel", pk_rel, MMD_OK);
    run_input("pk_mix", pk_mix, MMD_OK);
    run_input("pk_many", pk_many, MMD_OK);
    run_input("pk_syntax", pk_syntax, MMD_SYNTAX);
    run_input("pk_reversed", pk_reversed, MMD_SYNTAX);
    run_input("pk_zero", pk_zero, MMD_SYNTAX);
    run_input("pk_gap", pk_gap, MMD_SYNTAX);
    /* part65_radar_venn_alloc_tests */
    const char *rd = "radar\n  axis m[\"Math\"], s[\"Science\"]\n  curve a[\"Alice\"]{85,90}\n  max 100\n  min 0\n";
    const char *rd_named = "radar\n  axis A, B\n  curve c{B:2, A:1}\n";
    const char *rd_axis_name = "radar\n  axis A, B\n  curve c{A:1, B:2}\n";
    const char *rd_meta = "radar\ntitle T\n  axis A, B\n  curve c{1,2}\n";
    const char *rd_multi = "radar\n  axis A, B\n  curve c{\n    1,\n    2\n  }\n";
    const char *rd_minmax = "radar\n  axis A, B\n  curve c{1,2}\n  min 10\n  max 0\n";
    const char *rd_trailing = "radar\n  axis A, B\n  curve c{1,2,}\n";
    const char *rd_unclosed_label = "radar\n  axis A, B\n  curve c[\"x{1,2}\n";
    const char *rd_unclosed_curve = "radar\n  axis A, B\n  curve c{1,2\n";
    const char *rd_syntax = "radar\n  axis A, B\n  curve c{1}\n";
    const char *vn = "venn\n  set Frontend\n  set Backend\n  union Frontend,Backend[\"APIs\"]\n";
    const char *vn_full = "venn\n  set A[\"Alpha\"]:20\n    text A1[\"React\"]\n  set B[\"Beta\"]:12\n  union A,B[\"AB\"]:3\n  style A fill:#ff6b6b;\n";
    const char *vn_meta = "venn\ntitle T\n  set A\n  set B\n  union A,B\n";
    const char *vn_empty_id = "venn\n  set \"\"\n  set B\n  union \"\",B\n";
    const char *vn_dup_style = "venn\n  set A\n  set B\n  union A,B\n  style A fill:#fff;\n  style A fill:#000;\n";
    const char *vn_unclosed_label = "venn\n  set A[\"label\"\n";
    const char *vn_syntax = "venn\n  union A,B\n";
    run_input("rd", rd, MMD_OK);
    run_input("rd_named", rd_named, MMD_OK);
    run_input("rd_axis_name", rd_axis_name, MMD_OK);
    run_input("rd_meta", rd_meta, MMD_OK);
    run_input("rd_multi", rd_multi, MMD_OK);
    run_input("rd_minmax", rd_minmax, MMD_SYNTAX);
    run_input("rd_trailing", rd_trailing, MMD_SYNTAX);
    run_input("rd_unclosed_label", rd_unclosed_label, MMD_SYNTAX);
    run_input("rd_unclosed_curve", rd_unclosed_curve, MMD_SYNTAX);
    run_input("rd_syntax", rd_syntax, MMD_SYNTAX);
    run_input("vn", vn, MMD_OK);
    run_input("vn_full", vn_full, MMD_OK);
    run_input("vn_meta", vn_meta, MMD_OK);
    run_input("vn_empty_id", vn_empty_id, MMD_SYNTAX);
    run_input("vn_dup_style", vn_dup_style, MMD_OK);
    run_input("vn_unclosed_label", vn_unclosed_label, MMD_SYNTAX);
    run_input("vn_syntax", vn_syntax, MMD_SYNTAX);
    /* part66_c4_kanban_alloc_tests */
    const char *c4_ctx = "C4Context\nPerson(a,\"A\")\nSystem(b,\"B\")\nRel(a,b,\"x\")\n";
    const char *c4_bnd = "C4Container\nSystem_Boundary(b,\"B\") {\nPerson(a,\"A\")\n}\n";
    const char *c4_dyn = "C4Dynamic\nPerson(a,\"A\")\nSystem(b,\"B\")\nRelIndex(2,a,b,\"x\")\nRelIndex(1,b,a,\"y\")\n";
    const char *c4_upd = "C4Context\nPerson(a,\"A\")\nSystem(b,\"B\")\nRel(a,b,\"x\")\nUpdateElementStyle(a,$bgColor=#fff)\nUpdateRelStyle(a,b,$textColor=#000)\nUpdateLayoutConfig($c4ShapeInRow=2)\n";
    const char *c4_dup = "C4Context\nPerson(a,\"A\")\nSystem(a,\"B\")\n";
    const char *c4_unres = "C4Context\nRel(a,b,\"x\")\n";
    const char *c4_syntax = "C4Context\nPerson(a)\n";
    const char *c4_meta_syntax = "C4Context\ntitle Board\nPerson(a)\n";
    const char *c4_meta_acctitle = "C4Context\ntitle Board\naccTitle\n";
    run_input("c4_ctx", c4_ctx, MMD_OK);
    run_input("c4_bnd", c4_bnd, MMD_OK);
    run_input("c4_dyn", c4_dyn, MMD_OK);
    run_input("c4_upd", c4_upd, MMD_OK);
    run_input("c4_dup", c4_dup, MMD_SYNTAX);
    run_input("c4_unres", c4_unres, MMD_SYNTAX);
    run_input("c4_syntax", c4_syntax, MMD_SYNTAX);
    run_input("c4_meta_syntax", c4_meta_syntax, MMD_SYNTAX);
    run_input("c4_meta_acctitle", c4_meta_acctitle, MMD_SYNTAX);
    const char *c4_upd_offset_named = "C4Context\nPerson(a,\"A\")\nSystem(b,\"B\")\nRel(a,b,\"x\")\nUpdateRelStyle(a,b,$offsetX=1.25)\n";
    const char *c4_upd_offset_pos = "C4Context\nPerson(a,\"A\")\nSystem(b,\"B\")\nRel(a,b,\"x\")\nUpdateRelStyle(a,b,\"red\",\"blue\",1.25)\n";
    run_input("c4_upd_offset_named", c4_upd_offset_named, MMD_OK);
    run_input("c4_upd_offset_pos", c4_upd_offset_pos, MMD_OK);
    const char *kb_basic = "kanban\ntodo[未着手]\n  task[仕様を書く]@{ assigned: \"佐藤\", ticket: DOC-12, priority: High }\ndone[完了]\n";
    const char *kb_meta = "kanban\n---\nticketBaseUrl: https://x/\n---\ntodo[]@{ icon: book }\n  c[]@{ assigned: \"A\", ticket: T1, priority: Very High }\n";
    const char *kb_indent = "kanban\n  todo[未着手]\n    task[A]@{ priority: Low }\n  done[完了]\n";
    const char *kb_dup_col = "kanban\ntodo[A]\ntodo[B]\n";
    const char *kb_dup_card = "kanban\ntodo[A]\n  x[1]\n  x[2]\n";
    const char *kb_syntax = "kanban\n  task[A]\ntodo[B]\n";
    run_input("kb_basic", kb_basic, MMD_OK);
    run_input("kb_meta", kb_meta, MMD_OK);
    run_input("kb_indent", kb_indent, MMD_OK);
    run_input("kb_dup_col", kb_dup_col, MMD_SYNTAX);
    run_input("kb_dup_card", kb_dup_card, MMD_SYNTAX);
    run_input("kb_syntax", kb_syntax, MMD_SYNTAX);
    const char *kb_meta_trailing_comma = "kanban\nTodo[To Do]\n  Todo[Todo]@{ priority: High, }\n";
    const char *kb_meta_multi_invalid = "kanban\nTodo[To Do]\n  Todo[Todo]@{ assigned: \"Sato\", ticket: DOC-12, priority: High, }\n";
    run_input("kb_meta_trailing_comma", kb_meta_trailing_comma, MMD_SYNTAX);
    run_input("kb_meta_multi_invalid", kb_meta_multi_invalid, MMD_SYNTAX);
    char *tm_nodes_ok = make_tree_nodes(MMD_MAX_TREE_NODES, 1);
    if (tm_nodes_ok) { run_input("tm_nodes_ok", tm_nodes_ok, MMD_OK); free(tm_nodes_ok); } else { printf("MAKE_FAIL tm_nodes_ok\n"); failures++; }
    char *tm_nodes_over = make_tree_nodes(MMD_MAX_TREE_NODES + 1, 1);
    if (tm_nodes_over) { run_input("tm_nodes_over", tm_nodes_over, MMD_LIMIT); free(tm_nodes_over); } else { printf("MAKE_FAIL tm_nodes_over\n"); failures++; }
    char *tv_nodes_ok = make_tree_nodes(MMD_MAX_TREE_NODES, 0);
    if (tv_nodes_ok) { run_input("tv_nodes_ok", tv_nodes_ok, MMD_OK); free(tv_nodes_ok); } else { printf("MAKE_FAIL tv_nodes_ok\n"); failures++; }
    char *tv_nodes_over = make_tree_nodes(MMD_MAX_TREE_NODES + 1, 0);
    if (tv_nodes_over) { run_input("tv_nodes_over", tv_nodes_over, MMD_LIMIT); free(tv_nodes_over); } else { printf("MAKE_FAIL tv_nodes_over\n"); failures++; }


    char *uc_nodes_ok = make_usecase_nodes(MMD_MAX_USECASE_NODES);
    if (uc_nodes_ok) {
        run_input("uc_nodes_ok", uc_nodes_ok, MMD_OK);
        free(uc_nodes_ok);
    } else {
        printf("MAKE_FAIL uc_nodes_ok\n");
        failures++;
    }

    char *uc_nodes_over = make_usecase_nodes(MMD_MAX_USECASE_NODES + 1);
    if (uc_nodes_over) {
        run_input("uc_nodes_over", uc_nodes_over, MMD_LIMIT);
        free(uc_nodes_over);
    } else {
        printf("MAKE_FAIL uc_nodes_over\n");
        failures++;
    }

    run_input("syntax", syntax, MMD_SYNTAX);

    char *ann_ok = make_class_annotations(MMD_MAX_CLASS_ANNOTATION_NOTES_STYLE);
    if (ann_ok) {
        run_input("ann_ok", ann_ok, MMD_OK);
        free(ann_ok);
    } else {
        printf("MAKE_FAIL ann_ok\n");
        failures++;
    }

    char *ann_over = make_class_annotations(MMD_MAX_CLASS_ANNOTATION_NOTES_STYLE + 1);
    if (ann_over) {
        run_input("ann_over", ann_over, MMD_LIMIT);
        free(ann_over);
    } else {
        printf("MAKE_FAIL ann_over\n");
        failures++;
    }

#include "tests/block_review_alloc_tests.inc"
    if (failures) {
        printf("FAILURES %d\n", failures);
        return 1;
    }
    printf("OK\n");
    return 0;
}

