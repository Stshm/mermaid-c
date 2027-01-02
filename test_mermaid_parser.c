/* uc_review_fix_part11 */
/* uc_review_fix_part10c */
#include "mermaid_parser.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { printf("FAIL %d %s\n", __LINE__, #cond); failures++; } } while (0)

static MmdStatus run(const char *src, size_t len, MmdGraph **g, MmdDiagnostic *d) {
    *g = NULL;
    d->span.begin = 0;
    d->span.end = 0;
    d->message = NULL;
    return mmd_parse(src, len, g, d);
}

int main(void) {
setvbuf(stdout, NULL, _IONBF, 0);
    MmdGraph *g;
    MmdDiagnostic d;
    MmdStatus st;
    const char *s;

    s = "flowchart TD\n    %% comment\n    start[\"受付 (一次)\"] --> check{\"確認済み？\"}\n    check -->|はい| done((完了)); check -->|いいえ| start\n    note(控え) --- done\n";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g->direction == MMD_TB);
        CHECK(g->node_count == 4);
        CHECK(g->edge_count == 4);
        if (g->node_count == 4) {
            CHECK(strcmp(g->nodes[0].id, "start") == 0);
            CHECK(strcmp(g->nodes[1].id, "check") == 0);
            CHECK(strcmp(g->nodes[2].id, "done") == 0);
            CHECK(strcmp(g->nodes[3].id, "note") == 0);
            CHECK(g->nodes[0].label && strcmp(g->nodes[0].label, "受付 (一次)") == 0);
            CHECK(g->nodes[1].label && strcmp(g->nodes[1].label, "確認済み？") == 0);
            CHECK(g->nodes[2].label && strcmp(g->nodes[2].label, "完了") == 0);
            CHECK(g->nodes[3].label && strcmp(g->nodes[3].label, "控え") == 0);
            CHECK(g->nodes[0].shape == MMD_RECT);
            CHECK(g->nodes[1].shape == MMD_DIAMOND);
            CHECK(g->nodes[2].shape == MMD_CIRCLE);
            CHECK(g->nodes[3].shape == MMD_ROUNDED_RECT);
        }
        if (g->edge_count == 4) {
            CHECK(g->edges[0].from == 0 && g->edges[0].to == 1 && g->edges[0].kind == MMD_ARROW && g->edges[0].label == NULL);
            CHECK(g->edges[1].from == 1 && g->edges[1].to == 2 && g->edges[1].kind == MMD_ARROW && g->edges[1].label && strcmp(g->edges[1].label, "はい") == 0);
            CHECK(g->edges[2].from == 1 && g->edges[2].to == 0 && g->edges[2].kind == MMD_ARROW && g->edges[2].label && strcmp(g->edges[2].label, "いいえ") == 0);
            CHECK(g->edges[3].from == 3 && g->edges[3].to == 2 && g->edges[3].kind == MMD_LINE && g->edges[3].label == NULL);
        }
        mmd_graph_free(g);
    }

    s = "graph LR; A --> B --> C; B(更新); A --> B";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g->direction == MMD_LR);
        CHECK(g->node_count == 3);
        CHECK(g->edge_count == 3);
        if (g->node_count == 3) {
            CHECK(strcmp(g->nodes[0].id, "A") == 0);
            CHECK(strcmp(g->nodes[1].id, "B") == 0);
            CHECK(strcmp(g->nodes[2].id, "C") == 0);
            CHECK(g->nodes[1].label && strcmp(g->nodes[1].label, "更新") == 0);
            CHECK(g->nodes[1].shape == MMD_ROUNDED_RECT);
        }
        if (g->edge_count == 3) {
            CHECK(g->edges[0].from == 0 && g->edges[0].to == 1);
            CHECK(g->edges[1].from == 1 && g->edges[1].to == 2);
            CHECK(g->edges[2].from == 0 && g->edges[2].to == 1);
        }
        mmd_graph_free(g);
    }

    s = "flowchart LR\r\nA((start))\r\n  -->|first| B[[step]] --> C\n"
        "\t---->\r\n  D\n%% separate statement\nE --> F\n";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g->node_count == 6 && g->edge_count == 4);
        if (g->edge_count == 4) {
            CHECK(g->edges[0].from == 0 && g->edges[0].to == 1);
            CHECK(g->edges[1].from == 1 && g->edges[1].to == 2);
            CHECK(g->edges[2].from == 2 && g->edges[2].to == 3);
            CHECK(g->edges[2].length_hint == 1);
            CHECK(g->edges[3].from == 4 && g->edges[3].to == 5);
            CHECK(g->edges[0].label && strcmp(g->edges[0].label, "first") == 0);
            CHECK(g->edges[0].label_span.begin == (size_t)(strstr(s, "first") - s));
            CHECK(g->edges[0].label_span.end == g->edges[0].label_span.begin + 5);
        }
        mmd_graph_free(g);
    }

    s = "flowchart LR\nA;\n  --> B\n";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_SYNTAX && g == NULL);
    mmd_graph_free(g);

    s = "flowchart RL; A[\"\"] -->|\" x; y \"| B; A -->|| A";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g->direction == MMD_RL);
        CHECK(g->node_count == 2);
        CHECK(g->edge_count == 2);
        if (g->node_count == 2) {
            CHECK(g->nodes[0].label && strcmp(g->nodes[0].label, "") == 0);
            CHECK(g->nodes[1].label && strcmp(g->nodes[1].label, "B") == 0);
        }
        if (g->edge_count == 2) {
            CHECK(g->edges[0].label && strcmp(g->edges[0].label, " x; y ") == 0);
            CHECK(g->edges[1].label && strcmp(g->edges[1].label, "") == 0);
        }
        mmd_graph_free(g);
    }

    s = "flowchart LR; A -- label --> B";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g->edge_count == 1);
        if (g->edge_count == 1) CHECK(g->edges[0].label && strcmp(g->edges[0].label, "label") == 0);
        mmd_graph_free(g);
    }

    s = "flowchart LR; A -- label --- B";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g->edge_count == 1);
        if (g->edge_count == 1) {
            CHECK(g->edges[0].kind == MMD_LINE);
            CHECK(g->edges[0].label && strcmp(g->edges[0].label, "label") == 0);
        }
        mmd_graph_free(g);
    }

    s = "flowchart LR; A---oB";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g->edge_count == 1);
        if (g->edge_count == 1) {
            CHECK(g->edges[0].line_style == MMD_EDGE_SOLID);
            CHECK(g->edges[0].arrow_head == MMD_ARROW_CIRCLE);
        }
        mmd_graph_free(g);
    }

    s = "flowchart LR; A ----> B";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g->node_count == 2);
        CHECK(g->edge_count == 1);
        if (g->edge_count == 1) {
            CHECK(g->edges[0].kind == MMD_ARROW);
            CHECK(g->edges[0].arrow_head == MMD_ARROW_NORMAL);
            CHECK(g->edges[0].length_hint == 1);
        }
        mmd_graph_free(g);
    }

    s = "flowchart LR; A--- oB";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g->node_count == 2);
        CHECK(g->edge_count == 1);
        if (g->node_count == 2) CHECK(strcmp(g->nodes[1].id, "oB") == 0);
        mmd_graph_free(g);
    }

    s = "sequenceDiagram";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_UNSUPPORTED);
    CHECK(g == NULL);

    s = "flowchart LR; %%{x}%%";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_UNSUPPORTED);
    CHECK(g == NULL);

    s = "flowchart LR; end --> A";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_SYNTAX);
    CHECK(g == NULL);

    s = "flowchart LR";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_SYNTAX);
    CHECK(g == NULL);
    CHECK(d.span.begin == strlen(s) && d.span.end == strlen(s));

    s = "flowchart LR; A -->";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_SYNTAX);
    CHECK(g == NULL);

    s = "flowchart LR; A[\"x";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_SYNTAX);
    CHECK(g == NULL);

    s = "flowchart LR; 1A";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_SYNTAX);
    CHECK(g == NULL);
    CHECK(d.span.begin == 14 && d.span.end == 14);

    s = "flowchart LR\r\nA --> B\r\n";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) mmd_graph_free(g);

    s = "flowchart LR\n%% c\nA --> B";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) mmd_graph_free(g);

    s = "flowchart LR; A; B";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g->node_count == 2);
        CHECK(g->edge_count == 0);
        mmd_graph_free(g);
    }

    s = "flowchart LR; A --> A";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g->edge_count == 1);
        if (g->edge_count == 1) CHECK(g->edges[0].from == 0 && g->edges[0].to == 0);
        mmd_graph_free(g);
    }

    char bom_src[] = "\xEF\xBB\xBF" "flowchart LR; A --> B";
    st = run(bom_src, sizeof(bom_src) - 1, &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g->direction == MMD_LR);
        mmd_graph_free(g);
    }

    char nonnul[] = {'f','l','o','w','c','h','a','r','t',' ','L','R',';',' ','A',' ','-','-','>',' ','B'};
    st = run(nonnul, sizeof(nonnul), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) mmd_graph_free(g);

    /* invalid UTF-8 */
    s = "flowchart LR; A --> B \xC0\x80";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_INVALID_UTF8);
    if (g) mmd_graph_free(g);

    s = "flowchart LR; A --> B \xE3\x82";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_INVALID_UTF8);
    if (g) mmd_graph_free(g);

    { const char nul_src[] = "flowchart LR; A --> B\0C"; st = run(nul_src, sizeof(nul_src) - 1, &g, &d); CHECK(st == MMD_SYNTAX); if (g) mmd_graph_free(g); }

    s = "flowchart LR\rA --> B";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_SYNTAX);
    if (g) mmd_graph_free(g);

    s = "flowchart LR; A\x01 --> B";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_SYNTAX);
    if (g) mmd_graph_free(g);

    st = run("", 0, &g, &d);
    CHECK(st == MMD_SYNTAX);
    if (g) mmd_graph_free(g);

    st = mmd_parse(NULL, 0, &g, &d);
    CHECK(st == MMD_INVALID_ARGUMENT);
    if (g) mmd_graph_free(g);
    st = mmd_parse("flowchart LR; A --> B", 21, NULL, &d);
    CHECK(st == MMD_INVALID_ARGUMENT);

    { char id[64]; memset(id, 'a', 63); id[63] = 0; char src[128]; sprintf(src, "flowchart LR; %s --> B", id); st = run(src, strlen(src), &g, &d); CHECK(st == MMD_OK); if (g) mmd_graph_free(g); }
    { char id[65]; memset(id, 'a', 64); id[64] = 0; char src[128]; sprintf(src, "flowchart LR; %s --> B", id); st = run(src, strlen(src), &g, &d); CHECK(st == MMD_LIMIT); if (g) mmd_graph_free(g); }

    { char *lab = malloc(4098); char *src = malloc(4128); memset(lab, 'x', 4096); lab[4096] = 0; sprintf(src, "flowchart LR; A[\"%s\"] --> B", lab); st = run(src, strlen(src), &g, &d); CHECK(st == MMD_OK); if (g) mmd_graph_free(g); free(src); free(lab); }
    { char *lab = malloc(4099); char *src = malloc(4128); memset(lab, 'x', 4097); lab[4097] = 0; sprintf(src, "flowchart LR; A[\"%s\"] --> B", lab); st = run(src, strlen(src), &g, &d); CHECK(st == MMD_LIMIT); if (g) mmd_graph_free(g); free(src); free(lab); }

    { char *src = malloc(8192); char *p = src; size_t n = (size_t)sprintf(p, "flowchart LR;"); p += n; for (int i = 0; i < 512; i++) { n = (size_t)sprintf(p, " A%d;", i); p += n; } st = run(src, strlen(src), &g, &d); CHECK(st == MMD_OK); if (g) mmd_graph_free(g); free(src); }
    { char *src = malloc(8192); char *p = src; size_t n = (size_t)sprintf(p, "flowchart LR;"); p += n; for (int i = 0; i < 513; i++) { n = (size_t)sprintf(p, " A%d;", i); p += n; } st = run(src, strlen(src), &g, &d); CHECK(st == MMD_LIMIT); if (g) mmd_graph_free(g); free(src); }

    { char *src = malloc(40000); char *p = src; size_t n = (size_t)sprintf(p, "flowchart LR;"); p += n; for (int i = 0; i < 2048; i++) { n = (size_t)sprintf(p, " A --> B;"); p += n; } st = run(src, strlen(src), &g, &d); CHECK(st == MMD_OK); if (g) { CHECK(g->edge_count == 2048); mmd_graph_free(g); } free(src); }
    { char *src = malloc(40000); char *p = src; size_t n = (size_t)sprintf(p, "flowchart LR;"); p += n; for (int i = 0; i < 2049; i++) { n = (size_t)sprintf(p, " A --> B;"); p += n; } st = run(src, strlen(src), &g, &d); CHECK(st == MMD_LIMIT); if (g) mmd_graph_free(g); free(src); }

    { char *src = malloc(MMD_MAX_INPUT_BYTES); const char *base = "flowchart LR; A --> B"; size_t blen = strlen(base); memcpy(src, base, blen); memset(src + blen, ' ', MMD_MAX_INPUT_BYTES - blen); st = run(src, MMD_MAX_INPUT_BYTES, &g, &d); CHECK(st == MMD_OK); if (g) mmd_graph_free(g); free(src); }
    { char *src = malloc(MMD_MAX_INPUT_BYTES + 1); memset(src, 'x', MMD_MAX_INPUT_BYTES + 1); st = run(src, MMD_MAX_INPUT_BYTES + 1, &g, &d); CHECK(st == MMD_LIMIT); if (g) mmd_graph_free(g); free(src); }

    s = "sequenceDiagram"; st = run(s, strlen(s), &g, &d); CHECK(st == MMD_UNSUPPORTED); if (g) mmd_graph_free(g);
    s = "flowchart LR; subgraph"; st = run(s, strlen(s), &g, &d); CHECK(st == MMD_SYNTAX); if (g) mmd_graph_free(g);
    s = "flowchart LR; A --> B; style A fill:#fff"; st = run(s, strlen(s), &g, &d); CHECK(st == MMD_OK); if (g) mmd_graph_free(g);
    s = "flowchart LR; A --> B; click A"; st = run(s, strlen(s), &g, &d); CHECK(st == MMD_SYNTAX); if (g) mmd_graph_free(g);
    s = "flowchart LR; A --> B; @x"; st = run(s, strlen(s), &g, &d); CHECK(st == MMD_UNSUPPORTED); if (g) mmd_graph_free(g);
    s = "flowchart LR; A --> B; &"; st = run(s, strlen(s), &g, &d); CHECK(st == MMD_UNSUPPORTED); if (g) mmd_graph_free(g);
    s = "flowchart LR; A --> B; <"; st = run(s, strlen(s), &g, &d); CHECK(st == MMD_UNSUPPORTED); if (g) mmd_graph_free(g);

    mmd_graph_free(NULL);
    /* review regression tests */
    s = "flowchart LR; A --> open";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g->node_count == 2);
        if (g->node_count == 2) {
            CHECK(g->nodes[0].label && strcmp(g->nodes[0].label, "A") == 0);
            CHECK(g->nodes[1].label && strcmp(g->nodes[1].label, "open") == 0);
        }
        if (g->edge_count == 1) CHECK(g->edges[0].label == NULL);
        mmd_graph_free(g);
    }

    s = "flowchart LR; A -- ok --> xray";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g->edge_count == 1);
        if (g->edge_count == 1) CHECK(g->edges[0].label && strcmp(g->edges[0].label, "ok") == 0);
        if (g->node_count == 2) {
            CHECK(g->nodes[0].label && strcmp(g->nodes[0].label, "A") == 0);
            CHECK(g->nodes[1].label && strcmp(g->nodes[1].label, "xray") == 0);
        }
        mmd_graph_free(g);
    }

    s = "flowchart LR; A -- \"a --> b\" --> B";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g->edge_count == 1);
        if (g->edge_count == 1) CHECK(g->edges[0].label && strcmp(g->edges[0].label, "a --> b") == 0);
        mmd_graph_free(g);
    }

    s = "flowchart LR; A -- x; C --> D";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_SYNTAX);
    if (g) mmd_graph_free(g);

    s = "flowchart LR; A[\"ok\"";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_SYNTAX);
    if (g) mmd_graph_free(g);

    s = "flowchart LR; A -.-> B";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g->edge_count == 1);
        if (g->edge_count == 1) {
            CHECK(g->edges[0].line_style == MMD_EDGE_DOTTED);
            CHECK(g->edges[0].arrow_head == MMD_ARROW_NORMAL);
        }
        mmd_graph_free(g);
    }

    s = "flowchart LR; A e1@--> B";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g->edge_count == 1);
        if (g->edge_count == 1) {
            CHECK(g->edges[0].edge_id && strcmp(g->edges[0].edge_id, "e1") == 0);
            CHECK(g->edges[0].line_style == MMD_EDGE_SOLID);
            CHECK(g->edges[0].arrow_head == MMD_ARROW_NORMAL);
        }
        mmd_graph_free(g);
    }

    s = "flowchart LR; A[\"a<br>b<br/>c<br />d\"]";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g != NULL);
        if (g) {
            CHECK(g->node_count == 1);
            if (g->node_count == 1) CHECK(g->nodes[0].label && strcmp(g->nodes[0].label, "a\nb\nc\nd") == 0);
            mmd_graph_free(g);
        }
    } else if (g) mmd_graph_free(g);

    s = "flowchart LR; A -->|\"a\nb\"| B";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g != NULL);
        if (g) {
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) CHECK(g->edges[0].label && strcmp(g->edges[0].label, "a\nb") == 0);
            mmd_graph_free(g);
        }
    } else if (g) mmd_graph_free(g);

    s = "flowchart 界";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_SYNTAX);
    CHECK(d.span.end == strlen(s));
    if (g) mmd_graph_free(g);

    /* additional review regression tests */
    s = "flowchart LR; A -- \"ok\" junk --> B";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_SYNTAX);
    CHECK(g == NULL);
    if (g) mmd_graph_free(g);

    s = "flowchart LR; A -->|\"first<br/>second\"| B";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g != NULL);
        if (g) {
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) CHECK(g->edges[0].label && strcmp(g->edges[0].label, "first\nsecond") == 0);
            mmd_graph_free(g);
        }
    } else if (g) mmd_graph_free(g);

    s = "flowchart LR; A -- \"first<br/>second\" --> B";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g != NULL);
        if (g) {
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) CHECK(g->edges[0].label && strcmp(g->edges[0].label, "first\nsecond") == 0);
            mmd_graph_free(g);
        }
    } else if (g) mmd_graph_free(g);

    s = "flowchart LR; A[\"a\rb\"]";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g != NULL);
        if (g) {
            CHECK(g->node_count == 1);
            if (g->node_count == 1) CHECK(g->nodes[0].label && strcmp(g->nodes[0].label, "a\nb") == 0);
            mmd_graph_free(g);
        }
    } else if (g) mmd_graph_free(g);

    s = "flowchart LR; A[\"a\r\nb\"]";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g != NULL);
        if (g) {
            CHECK(g->node_count == 1);
            if (g->node_count == 1) CHECK(g->nodes[0].label && strcmp(g->nodes[0].label, "a\nb") == 0);
            mmd_graph_free(g);
        }
    } else if (g) mmd_graph_free(g);

    s = "flowchart LR; A[`<br>`]";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g != NULL);
        if (g) {
            CHECK(g->node_count == 1);
            if (g->node_count == 1) {
                CHECK(g->nodes[0].label_format == MMD_LABEL_MARKDOWN);
                CHECK(g->nodes[0].label && strcmp(g->nodes[0].label, "`<br>`") == 0);
            }
            mmd_graph_free(g);
        }
    } else if (g) mmd_graph_free(g);

    s = "flowchart LR; A --> B & C";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_OK);
    if (st == MMD_OK) {
        CHECK(g->node_count == 3);
        CHECK(g->edge_count == 2);
        mmd_graph_free(g);
    }

    /* latest review regression tests */
    s = "flowchart LR; A -->|\"ok\" junk| B";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_SYNTAX);
    CHECK(g == NULL);
    if (g) mmd_graph_free(g);

    s = "stateDiagram-v2";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_UNSUPPORTED);
    CHECK(g == NULL);
    if (g) mmd_graph_free(g);

    /* new shape tests */
    {
        static const struct {
            const char *src;
            MmdShape shape;
            const char *label;
        } cases[] = {
            { "flowchart LR; A([stadium])", MMD_STADIUM, "stadium" },
            { "flowchart LR; A[[subroutine]]", MMD_SUBROUTINE, "subroutine" },
            { "flowchart LR; A[(cylinder)]", MMD_CYLINDER, "cylinder" },
            { "flowchart LR; A>asymmetric]", MMD_ASYMMETRIC, "asymmetric" },
            { "flowchart LR; A{{hexagon}}", MMD_HEXAGON, "hexagon" },
            { "flowchart LR; A[/parallelogram/]", MMD_PARALLELOGRAM, "parallelogram" },
            { "flowchart LR; A[\\parallelogram_alt\\]", MMD_PARALLELOGRAM_ALT, "parallelogram_alt" },
            { "flowchart LR; A[/trapezoid\\]", MMD_TRAPEZOID, "trapezoid" },
            { "flowchart LR; A[\\trapezoid_alt/]", MMD_TRAPEZOID_ALT, "trapezoid_alt" },
            { "flowchart LR; A(((double_circle)))", MMD_DOUBLE_CIRCLE, "double_circle" },
            { "flowchart LR; A(-ellipse-)", MMD_ELLIPSE, "ellipse" }
        };
        for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
            st = run(cases[i].src, strlen(cases[i].src), &g, &d);
            CHECK(st == MMD_OK);
            if (st == MMD_OK) {
                CHECK(g->node_count == 1);
                if (g->node_count == 1) {
                    CHECK(g->nodes[0].shape == cases[i].shape);
                    CHECK(g->nodes[0].label && strcmp(g->nodes[0].label, cases[i].label) == 0);
                }
                mmd_graph_free(g);
            }
        }
    }

    /* named shape tests */
    {
        static const struct {
            const char *src;
            MmdShape shape;
            const char *name;
        } named[] = {
            { "flowchart LR; A@{ shape: rect }", MMD_RECT, "rect" },
            { "flowchart LR; A@{shape:cyl}", MMD_CYLINDER, "cyl" },
            { "flowchart LR; A@{ shape: diamond }", MMD_DIAMOND, "diamond" },
            { "flowchart LR; A@{ shape: hexagon }", MMD_HEXAGON, "hexagon" },
            { "flowchart LR; A@{ shape: rounded }", MMD_ROUNDED_RECT, "rounded" },
            { "flowchart LR; A@{ shape: trap-b }", MMD_TRAPEZOID_ALT, "trap-b" },
            { "flowchart LR; A@{ shape: lean-r }", MMD_PARALLELOGRAM, "lean-r" },
            { "flowchart LR; A@{ shape: dbl-circ }", MMD_DOUBLE_CIRCLE, "dbl-circ" },
            { "flowchart LR; A@{ shape: ellipse }", MMD_ELLIPSE, "ellipse" }
        };
        for (size_t i = 0; i < sizeof(named) / sizeof(named[0]); i++) {
            st = run(named[i].src, strlen(named[i].src), &g, &d);
            CHECK(st == MMD_OK);
            if (st == MMD_OK) {
                CHECK(g->node_count == 1);
                if (g->node_count == 1) {
                    CHECK(g->nodes[0].shape == named[i].shape);
                    CHECK(g->nodes[0].shape_name && strcmp(g->nodes[0].shape_name, named[i].name) == 0);
                    CHECK(g->nodes[0].label && strcmp(g->nodes[0].label, "A") == 0);
                }
                mmd_graph_free(g);
            }
        }
    }

    s = "flowchart LR; A@{ shape: nope }";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_UNKNOWN_SHAPE);
    CHECK(g == NULL);
    if (g) mmd_graph_free(g);

    s = "flowchart LR; A@{ shape rect }";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_INVALID_NAMED_SHAPE);
    CHECK(g == NULL);
    if (g) mmd_graph_free(g);

    s = "flowchart LR; A@{ shape: rect";
    st = run(s, strlen(s), &g, &d);
    CHECK(st == MMD_INVALID_NAMED_SHAPE);
    CHECK(g == NULL);
    if (g) mmd_graph_free(g);

    /* edge style tests */
    {
        static const struct {
            const char *src;
            MmdEdgeStyle style;
            MmdArrowHead arrow;
        } ecases[] = {
            { "flowchart LR; A --> B", MMD_EDGE_SOLID, MMD_ARROW_NORMAL },
            { "flowchart LR; A --- B", MMD_EDGE_SOLID, MMD_ARROW_NONE },
            { "flowchart LR; A -.-> B", MMD_EDGE_DOTTED, MMD_ARROW_NORMAL },
            { "flowchart LR; A -.- B", MMD_EDGE_DOTTED, MMD_ARROW_NONE },
            { "flowchart LR; A ==> B", MMD_EDGE_THICK, MMD_ARROW_NORMAL },
            { "flowchart LR; A === B", MMD_EDGE_THICK, MMD_ARROW_NONE },
            { "flowchart LR; A <--> B", MMD_EDGE_SOLID, MMD_ARROW_BOTH },
            { "flowchart LR; A <-.-> B", MMD_EDGE_DOTTED, MMD_ARROW_BOTH },
            { "flowchart LR; A <==> B", MMD_EDGE_THICK, MMD_ARROW_BOTH }
        };
        for (size_t i = 0; i < sizeof(ecases) / sizeof(ecases[0]); i++) {
            s = ecases[i].src;
            st = run(s, strlen(s), &g, &d);
            CHECK(st == MMD_OK);
            if (st == MMD_OK) {
                CHECK(g->edge_count == 1);
                if (g->edge_count == 1) {
                    CHECK(g->edges[0].line_style == ecases[i].style);
                    CHECK(g->edges[0].arrow_head == ecases[i].arrow);
                }
                mmd_graph_free(g);
            }
        }
    }

    /* edge length and special endpoint tests */
    {
        static const struct {
            const char *src;
            MmdEdgeStyle style;
            MmdArrowHead arrow;
            size_t length;
        } lcases[] = {
            { "flowchart LR; A ---- B", MMD_EDGE_SOLID, MMD_ARROW_NONE, 1 },
            { "flowchart LR; A ---o B", MMD_EDGE_SOLID, MMD_ARROW_CIRCLE, 0 },
            { "flowchart LR; A ----x B", MMD_EDGE_SOLID, MMD_ARROW_CROSS, 1 },
            { "flowchart LR; A ==== B", MMD_EDGE_THICK, MMD_ARROW_NONE, 1 },
            { "flowchart LR; A ===== B", MMD_EDGE_THICK, MMD_ARROW_NONE, 2 },
            { "flowchart LR; A ===o B", MMD_EDGE_THICK, MMD_ARROW_CIRCLE, 0 },
            { "flowchart LR; A ====o B", MMD_EDGE_THICK, MMD_ARROW_CIRCLE, 1 },
            { "flowchart LR; A ===x B", MMD_EDGE_THICK, MMD_ARROW_CROSS, 0 },
            { "flowchart LR; A ====> B", MMD_EDGE_THICK, MMD_ARROW_NORMAL, 1 }
        };
        for (size_t i = 0; i < sizeof(lcases) / sizeof(lcases[0]); i++) {
            s = lcases[i].src;
            st = run(s, strlen(s), &g, &d);
            CHECK(st == MMD_OK);
            if (st == MMD_OK) {
                CHECK(g->edge_count == 1);
                if (g->edge_count == 1) {
                    CHECK(g->edges[0].line_style == lcases[i].style);
                    CHECK(g->edges[0].arrow_head == lcases[i].arrow);
                    CHECK(g->edges[0].length_hint == lcases[i].length);
                }
                mmd_graph_free(g);
            }
        }
    }

    /* F2 edge metadata tests */
    {
        static const struct {
            const char *src;
            MmdArrowHead start;
            MmdArrowHead end;
            int invisible;
        } mcases[] = {
            { "flowchart LR; A o--x B", MMD_ARROW_CIRCLE, MMD_ARROW_CROSS, 0 },
            { "flowchart LR; A x--o B", MMD_ARROW_CROSS, MMD_ARROW_CIRCLE, 0 },
            { "flowchart LR; A <--> B", MMD_ARROW_NORMAL, MMD_ARROW_NORMAL, 0 },
            { "flowchart LR; A -.-> B", MMD_ARROW_NONE, MMD_ARROW_NORMAL, 0 },
            { "flowchart LR; A ~~~ B", MMD_ARROW_NONE, MMD_ARROW_NONE, 1 }
        };
        for (size_t i = 0; i < sizeof(mcases) / sizeof(mcases[0]); i++) {
            s = mcases[i].src;
            st = run(s, strlen(s), &g, &d);
            CHECK(st == MMD_OK);
            if (st == MMD_OK) {
                CHECK(g->edge_count == 1);
                if (g->edge_count == 1) {
                    CHECK(g->edges[0].start_marker == mcases[i].start);
                    CHECK(g->edges[0].end_marker == mcases[i].end);
                    CHECK(g->edges[0].invisible == mcases[i].invisible);
                }
                mmd_graph_free(g);
            }
        }
    }

    {
        s = "flowchart LR; A -- text --> B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) {
                CHECK(g->edges[0].label != NULL);
                if (g->edges[0].label) CHECK(strcmp(g->edges[0].label, "text") == 0);
                CHECK(g->edges[0].label_span.begin < g->edges[0].label_span.end);
                CHECK(g->edges[0].label_span.end <= strlen(s));
            }
            mmd_graph_free(g);
        }
    }

    {
        s = "flowchart LR; A e1@{ curve: stepBefore } --> B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) {
                CHECK(g->edges[0].edge_id != NULL);
                if (g->edges[0].edge_id) CHECK(strcmp(g->edges[0].edge_id, "e1") == 0);
                CHECK(g->edges[0].attribute_count == 1);
                if (g->edges[0].attribute_count == 1) {
                    CHECK(strcmp(g->edges[0].attributes[0].key, "curve") == 0);
                    CHECK(strcmp(g->edges[0].attributes[0].value, "stepBefore") == 0);
                }
            }
            mmd_graph_free(g);
        }
    }

    {
        s = "flowchart LR; A e1@--> B; e1@{ animate: true }";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) {
                CHECK(g->edges[0].edge_id != NULL);
                if (g->edges[0].edge_id) CHECK(strcmp(g->edges[0].edge_id, "e1") == 0);
                CHECK(g->edges[0].attribute_count == 1);
                if (g->edges[0].attribute_count == 1) {
                    CHECK(strcmp(g->edges[0].attributes[0].key, "animate") == 0);
                    CHECK(strcmp(g->edges[0].attributes[0].value, "true") == 0);
                }
            }
            mmd_graph_free(g);
        }
    }

    /* edge id tests */
    {
        s = "flowchart LR; A e1@--> B e2@--> C";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->edge_count == 2);
            if (g->edge_count == 2) {
                CHECK(g->edges[0].edge_id && strcmp(g->edges[0].edge_id, "e1") == 0);
                CHECK(g->edges[1].edge_id && strcmp(g->edges[1].edge_id, "e2") == 0);
            }
            mmd_graph_free(g);
        }

        s = "flowchart LR; A --> B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) CHECK(g->edges[0].edge_id == NULL);
            mmd_graph_free(g);
        }

        s = "flowchart LR; A e1@-->|label| B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) {
                CHECK(g->edges[0].edge_id && strcmp(g->edges[0].edge_id, "e1") == 0);
                CHECK(g->edges[0].label && strcmp(g->edges[0].label, "label") == 0);
            }
            mmd_graph_free(g);
        }

        s = "flowchart LR; A abcdefghijklmnopqrstuvwxyz012345@--> B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) CHECK(g->edges[0].edge_id && strcmp(g->edges[0].edge_id, "abcdefghijklmnopqrstuvwxyz012345") == 0);
            mmd_graph_free(g);
        }
    }

    /* dotted labeled edge tests */
    {
        s = "flowchart LR; A -. text .-> B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) {
                CHECK(g->edges[0].line_style == MMD_EDGE_DOTTED);
                CHECK(g->edges[0].arrow_head == MMD_ARROW_NORMAL);
                CHECK(g->edges[0].label && strcmp(g->edges[0].label, "text") == 0);
            }
            mmd_graph_free(g);
        }

        s = "flowchart LR; A -. text .- B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) {
                CHECK(g->edges[0].line_style == MMD_EDGE_DOTTED);
                CHECK(g->edges[0].arrow_head == MMD_ARROW_NONE);
                CHECK(g->edges[0].label && strcmp(g->edges[0].label, "text") == 0);
            }
            mmd_graph_free(g);
        }

        s = "flowchart LR; A -.\"quoted label\".-> B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) {
                CHECK(g->edges[0].line_style == MMD_EDGE_DOTTED);
                CHECK(g->edges[0].label && strcmp(g->edges[0].label, "quoted label") == 0);
            }
            mmd_graph_free(g);
        }

        s = "flowchart LR; A -. text .-> B -. more .-> C";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->edge_count == 2);
            if (g->edge_count == 2) {
                CHECK(g->edges[0].label && strcmp(g->edges[0].label, "text") == 0);
                CHECK(g->edges[1].label && strcmp(g->edges[1].label, "more") == 0);
            }
            mmd_graph_free(g);
        }

        s = "flowchart LR; A -. text";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_SYNTAX);
        if (g) mmd_graph_free(g);
    }

    /* subgraph tests */
    {
        s = "flowchart LR; subgraph s1 [Group]; A --> B; end";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->subgraph_count == 1);
            CHECK(g->node_count == 2);
            if (g->subgraph_count == 1) {
                CHECK(g->subgraphs[0].id && strcmp(g->subgraphs[0].id, "s1") == 0);
                CHECK(g->subgraphs[0].label && strcmp(g->subgraphs[0].label, "Group") == 0);
                CHECK(g->subgraphs[0].direction == MMD_TB);
                CHECK(g->subgraphs[0].parent == (size_t)-1);
                CHECK(g->subgraphs[0].first_node == 0);
                CHECK(g->subgraphs[0].node_count == 2);
            }
            mmd_graph_free(g);
        }

        s = "flowchart LR; subgraph outer [Outer]; direction RL; subgraph inner [Inner]; A; end; B; end";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->subgraph_count == 2);
            CHECK(g->node_count == 2);
            if (g->subgraph_count == 2) {
                CHECK(g->subgraphs[0].id && strcmp(g->subgraphs[0].id, "outer") == 0);
                CHECK(g->subgraphs[0].direction == MMD_RL);
                CHECK(g->subgraphs[0].parent == (size_t)-1);
                CHECK(g->subgraphs[0].node_count == 2);
                CHECK(g->subgraphs[1].id && strcmp(g->subgraphs[1].id, "inner") == 0);
                CHECK(g->subgraphs[1].direction == MMD_TB);
                CHECK(g->subgraphs[1].parent == 0);
                CHECK(g->subgraphs[1].first_node == 0);
                CHECK(g->subgraphs[1].node_count == 1);
            }
            mmd_graph_free(g);
        }

        s = "flowchart LR; subgraph s1; A;";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_UNCLOSED_SUBGRAPH);
        CHECK(g == NULL);
        if (g) mmd_graph_free(g);

        s = "flowchart LR; subgraph s1; A; end; B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->subgraph_count == 1);
            CHECK(g->node_count == 2);
            if (g->subgraph_count == 1) CHECK(g->subgraphs[0].node_count == 1);
            mmd_graph_free(g);
        }

        s = "flowchart LR; subgraph s1; A; end; end";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(g == NULL);
        if (g) mmd_graph_free(g);
    }

    /* F3 subgraph members and endpoint tests */
    {
        s = "flowchart LR; subgraph s1 [Group]; A --> B; end";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->subgraph_count == 1);
            CHECK(g->node_count == 2);
            CHECK(g->edge_count == 1);
            if (g->subgraph_count == 1) {
                CHECK(g->subgraphs[0].member_count == 2);
                if (g->subgraphs[0].member_count == 2) {
                    CHECK(g->subgraphs[0].members[0] == 0);
                    CHECK(g->subgraphs[0].members[1] == 1);
                }
            }
            if (g->edge_count == 1) {
                CHECK(g->edges[0].from_kind == MMD_ENDPOINT_NODE);
                CHECK(g->edges[0].to_kind == MMD_ENDPOINT_NODE);
            }
            mmd_graph_free(g);
        }

        s = "flowchart LR; subgraph sg; A; end; sg --> B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->subgraph_count == 1);
            CHECK(g->node_count == 2);
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) {
                CHECK(g->edges[0].from_kind == MMD_ENDPOINT_SUBGRAPH);
                CHECK(g->edges[0].from_subgraph == 0);
                CHECK(g->edges[0].to_kind == MMD_ENDPOINT_NODE);
            }
            mmd_graph_free(g);
        }

        s = "flowchart LR; subgraph sg; A; end; B --> sg";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->subgraph_count == 1);
            CHECK(g->node_count == 2);
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) {
                CHECK(g->edges[0].from_kind == MMD_ENDPOINT_NODE);
                CHECK(g->edges[0].to_kind == MMD_ENDPOINT_SUBGRAPH);
                CHECK(g->edges[0].to_subgraph == 0);
            }
            mmd_graph_free(g);
        }

        s = "flowchart LR; subgraph sg; end; sg --> sg";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->subgraph_count == 1);
            CHECK(g->node_count == 0);
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) {
                CHECK(g->edges[0].from_kind == MMD_ENDPOINT_SUBGRAPH);
                CHECK(g->edges[0].to_kind == MMD_ENDPOINT_SUBGRAPH);
                CHECK(g->edges[0].from_subgraph == 0);
                CHECK(g->edges[0].to_subgraph == 0);
            }
            mmd_graph_free(g);
        }
    }

    /* APPEND_TESTS */
    {
        const char *bad_utf8[] = {
            "flowchart LR; A[\"\xC0\x80\"]",
            "flowchart LR; A[\"\xED\xA0\x80\"]",
            "flowchart LR; A[\"\xF4\x90\x80\x80\"]"
        };
        for (size_t i = 0; i < sizeof(bad_utf8) / sizeof(bad_utf8[0]); i++) {
            st = run(bad_utf8[i], strlen(bad_utf8[i]), &g, &d);
            CHECK(st == MMD_INVALID_UTF8);
            CHECK(g == NULL);
            if (g) mmd_graph_free(g);
        }
    }
    {
        s = "flowchart LR; A e1@ --> B; C --> D";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->edge_count == 2);
            if (g->edge_count == 2) {
                CHECK(g->edges[0].edge_id && strcmp(g->edges[0].edge_id, "e1") == 0);
                CHECK(g->edges[1].edge_id == NULL);
            }
            mmd_graph_free(g);
        }
    }
    {
        s = "flowchart LR; A -- \"x\" --> B; C == \"y\" ==> D";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->edge_count == 2);
            if (g->edge_count == 2) {
                CHECK(g->edges[0].label && strcmp(g->edges[0].label, "x") == 0);
                CHECK(g->edges[1].label && strcmp(g->edges[1].label, "y") == 0);
            }
            mmd_graph_free(g);
        }
    }
    {
        s = "flowchart LR; direction TB; A --> B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->direction == MMD_TB);
            mmd_graph_free(g);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "sequenceDiagram\nalt cond\nA->>A: x\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_UNCLOSED_BLOCK);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        const MmdGraph *fg = NULL;
        s = "flowchart LR; A --> B";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        CHECK(dg != NULL);
        if (dg) {
            CHECK(mmd_diagram_kind(dg) == MMD_DIAGRAM_FLOWCHART);
            fg = mmd_diagram_flowchart(dg);
            CHECK(fg != NULL);
            if (fg) {
                CHECK(fg->node_count == 2);
                CHECK(fg->edge_count == 1);
                CHECK(fg->nodes[0].id && strcmp(fg->nodes[0].id, "A") == 0);
                CHECK(fg->edges[0].from == 0 && fg->edges[0].to == 1);
            }
            CHECK(mmd_diagram_sequence(dg) == NULL);
            mmd_diagram_free(dg);
        }
        CHECK(mmd_diagram_kind(NULL) == MMD_DIAGRAM_NONE);
        mmd_diagram_free(NULL);
    }
    {
        MmdDiagram *dg = NULL;
        const MmdSequence *seq = NULL;
        s = "sequenceDiagram\nparticipant A as Alice\nactor B as Bob\nA->>B: hello\nB-->>A: reply\nA->>A: self\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        CHECK(dg != NULL);
        if (dg) {
            CHECK(mmd_diagram_kind(dg) == MMD_DIAGRAM_SEQUENCE);
            CHECK(mmd_diagram_flowchart(dg) == NULL);
            seq = mmd_diagram_sequence(dg);
            CHECK(seq != NULL);
            if (seq) {
                CHECK(seq->participant_count == 2);
                if (seq->participant_count == 2) {
                    CHECK(strcmp(seq->participants[0].id, "A") == 0);
                    CHECK(strcmp(seq->participants[0].display_name, "Alice") == 0);
                    CHECK(seq->participants[0].kind == MMD_PARTICIPANT_PARTICIPANT);
                    CHECK(strcmp(seq->participants[1].id, "B") == 0);
                    CHECK(strcmp(seq->participants[1].display_name, "Bob") == 0);
                    CHECK(seq->participants[1].kind == MMD_PARTICIPANT_ACTOR);
                }
                CHECK(seq->event_count == 3);
                if (seq->event_count == 3) {
                    CHECK(seq->events[0].kind == MMD_SEQUENCE_MESSAGE);
                    CHECK(seq->events[0].arrow == MMD_SEQUENCE_ARROW_SOLID);
                    CHECK(seq->events[0].from == 0 && seq->events[0].to == 1);
                    CHECK(seq->events[0].label && strcmp(seq->events[0].label, "hello") == 0);
                    CHECK(seq->events[1].arrow == MMD_SEQUENCE_ARROW_DASHED);
                    CHECK(seq->events[1].from == 1 && seq->events[1].to == 0);
                    CHECK(seq->events[1].label && strcmp(seq->events[1].label, "reply") == 0);
                    CHECK(seq->events[2].from == 0 && seq->events[2].to == 0);
                    CHECK(seq->events[2].label && strcmp(seq->events[2].label, "self") == 0);
                }
            }
            mmd_diagram_free(dg);
        }
    }
    /* APPEND_TESTS */
    {
        MmdDiagram *dg = NULL;
        const MmdSequence *seq = NULL;
        s = "sequenceDiagram\nparticipant A\nparticipant B\nalt cond\nA->>B: yes\nelse no\nB-->>A: no\nend\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            seq = mmd_diagram_sequence(dg);
            CHECK(seq && seq->event_count == 5);
            if (seq && seq->event_count == 5) {
                CHECK(seq->events[0].kind == MMD_SEQUENCE_BLOCK_START && seq->events[0].block_kind == MMD_SEQUENCE_BLOCK_ALT);
                CHECK(seq->events[0].matching_end == 4);
                CHECK(seq->events[1].kind == MMD_SEQUENCE_MESSAGE && seq->events[1].from == 0 && seq->events[1].to == 1);
                CHECK(seq->events[2].kind == MMD_SEQUENCE_ELSE && seq->events[2].matching_start == 0 && seq->events[2].matching_end == 4);
                CHECK(seq->events[3].kind == MMD_SEQUENCE_MESSAGE && seq->events[3].from == 1 && seq->events[3].to == 0);
                CHECK(seq->events[4].kind == MMD_SEQUENCE_BLOCK_END && seq->events[4].matching_start == 0);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        const MmdSequence *seq = NULL;
        s = "sequenceDiagram\nloop repeat\nopt optional\nA->>A: self\nend\nend\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            seq = mmd_diagram_sequence(dg);
            CHECK(seq && seq->event_count == 5);
            if (seq && seq->event_count == 5) {
                CHECK(seq->events[0].block_kind == MMD_SEQUENCE_BLOCK_LOOP);
                CHECK(seq->events[1].block_kind == MMD_SEQUENCE_BLOCK_OPT);
                CHECK(seq->events[0].matching_end == 4);
                CHECK(seq->events[1].matching_end == 3);
                CHECK(seq->events[3].matching_start == 1);
                CHECK(seq->events[4].matching_start == 0);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        const MmdSequence *seq = NULL;
        s = "sequenceDiagram\npar\nA->>B: x\nend\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            seq = mmd_diagram_sequence(dg);
            CHECK(seq && seq->event_count == 3);
            if (seq && seq->event_count == 3) {
                CHECK(seq->events[0].kind == MMD_SEQUENCE_BLOCK_START && seq->events[0].block_kind == MMD_SEQUENCE_BLOCK_PAR);
                CHECK(seq->events[0].matching_end == 2);
                CHECK(seq->events[2].kind == MMD_SEQUENCE_BLOCK_END && seq->events[2].matching_start == 0);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        const MmdSequence *seq = NULL;
        s = "sequenceDiagram\nbox\nend\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            seq = mmd_diagram_sequence(dg);
            CHECK(seq && seq->box_count == 1);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        const MmdSequence *seq = NULL;
        s = "sequenceDiagram\nparticipant A\nnote over A: x\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            seq = mmd_diagram_sequence(dg);
            CHECK(seq && seq->note_count == 1);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        const char *good[] = {"sequenceDiagram\nparticipant A\nactivate A\n", "sequenceDiagram\nparticipant A\nactivate A\ndeactivate A\n", "sequenceDiagram\ncreate participant A\nA->>A: hello\n", "sequenceDiagram\ncreate actor A\nA->>A: hello\n", "sequenceDiagram\nparticipant A\ndestroy A\nA->>A: bye\n", "sequenceDiagram\nautonumber\n"};
        for (size_t i = 0; i < sizeof(good) / sizeof(good[0]); i++) {
            st = mmd_parse_diagram(good[i], strlen(good[i]), &dg, &d);
            CHECK(st == MMD_OK);
            if (dg) mmd_diagram_free(dg);
        }
        st = mmd_parse_diagram("sequenceDiagram\ncreate A\n", strlen("sequenceDiagram\ncreate A\n"), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        if (dg) mmd_diagram_free(dg);
        st = mmd_parse_diagram("sequenceDiagram\ncreate participant A\n", strlen("sequenceDiagram\ncreate participant A\n"), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        if (dg) mmd_diagram_free(dg);
        st = mmd_parse_diagram("sequenceDiagram\nparticipant A\ndestroy A\n", strlen("sequenceDiagram\nparticipant A\ndestroy A\n"), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "sequenceDiagram\nalt\nend\nend\n"; st = mmd_parse_diagram(s, strlen(s), &dg, &d); CHECK(st == MMD_SYNTAX); if (dg) mmd_diagram_free(dg);
        s = "sequenceDiagram\nelse\n"; st = mmd_parse_diagram(s, strlen(s), &dg, &d); CHECK(st == MMD_SYNTAX); if (dg) mmd_diagram_free(dg);
        s = "sequenceDiagram\nalt\n"; st = mmd_parse_diagram(s, strlen(s), &dg, &d); CHECK(st == MMD_UNCLOSED_BLOCK); if (dg) mmd_diagram_free(dg);
    }
    {
        char src[16384] = "sequenceDiagram\n";
        size_t length = strlen(src);
        for (size_t i = 0; i <= MMD_MAX_SEQUENCE_PARTICIPANTS; i++) {
            size_t remaining = sizeof(src) - length;
            int written = snprintf(src + length, remaining, "participant A%zu\n", i);
            CHECK(written > 0 && (size_t)written < remaining);
            if (written <= 0 || (size_t)written >= remaining) break;
            length += (size_t)written;

            if (i + 1 < MMD_MAX_SEQUENCE_PARTICIPANTS) continue;
            MmdDiagram *dg = NULL;
            st = mmd_parse_diagram(src, length, &dg, &d);
            if (i + 1 == MMD_MAX_SEQUENCE_PARTICIPANTS) {
                const MmdSequence *seq = mmd_diagram_sequence(dg);
                CHECK(st == MMD_OK);
                CHECK(seq && seq->participant_count == MMD_MAX_SEQUENCE_PARTICIPANTS);
            } else {
                CHECK(st == MMD_LIMIT);
                CHECK(dg == NULL);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        const char header[] = "sequenceDiagram\n";
        const char message[] = "A->>B: x\n";
        const size_t message_length = sizeof(message) - 1;
        char src[sizeof(header) + (MMD_MAX_SEQUENCE_EVENTS + 1) * (sizeof(message) - 1)];
        memcpy(src, header, sizeof(header) - 1);
        size_t length = sizeof(header) - 1;
        for (size_t i = 0; i < MMD_MAX_SEQUENCE_EVENTS; i++) {
            memcpy(src + length, message, message_length);
            length += message_length;
        }

        MmdDiagram *dg = NULL;
        st = mmd_parse_diagram(src, length, &dg, &d);
        const MmdSequence *seq = mmd_diagram_sequence(dg);
        CHECK(st == MMD_OK);
        CHECK(seq && seq->event_count == MMD_MAX_SEQUENCE_EVENTS);
        mmd_diagram_free(dg);

        memcpy(src + length, message, message_length);
        st = mmd_parse_diagram(src, length + message_length, &dg, &d);
        CHECK(st == MMD_LIMIT);
        CHECK(dg == NULL);
        mmd_diagram_free(dg);
    }
    {
        const char header[] = "sequenceDiagram\n";
        const char open[] = "alt\n";
        const char close[] = "end\n";
        char src[sizeof(header) + (MMD_MAX_NESTING_DEPTH + 1) * (sizeof(open) + sizeof(close) - 2)];

        for (size_t depth = MMD_MAX_NESTING_DEPTH; depth <= MMD_MAX_NESTING_DEPTH + 1; depth++) {
            memcpy(src, header, sizeof(header) - 1);
            size_t length = sizeof(header) - 1;
            for (size_t i = 0; i < depth; i++) {
                memcpy(src + length, open, sizeof(open) - 1);
                length += sizeof(open) - 1;
            }
            for (size_t i = 0; i < depth; i++) {
                memcpy(src + length, close, sizeof(close) - 1);
                length += sizeof(close) - 1;
            }

            MmdDiagram *dg = NULL;
            st = mmd_parse_diagram(src, length, &dg, &d);
            CHECK(st == (depth == MMD_MAX_NESTING_DEPTH ? MMD_OK : MMD_LIMIT));
            mmd_diagram_free(dg);
        }
    }
    {
        MmdGraph *old = NULL;
        MmdDiagram *dg = NULL;
        const char *known[] = {"stateDiagram-v2", "quadrantChart", "xychart", "xychart-beta", "gantt", "pie", "treemap", "treemap-beta", "treeView", "treeView-beta"};
        const MmdStatus expected[] = {MMD_OK, MMD_UNSUPPORTED, MMD_SYNTAX, MMD_SYNTAX, MMD_SYNTAX, MMD_SYNTAX, MMD_SYNTAX, MMD_SYNTAX, MMD_SYNTAX, MMD_SYNTAX};
        for (size_t i = 0; i < sizeof(known) / sizeof(known[0]); i++) {
            st = mmd_parse(known[i], strlen(known[i]), &old, &d); CHECK(st == MMD_UNSUPPORTED); if (old) mmd_graph_free(old);
            st = mmd_parse_diagram(known[i], strlen(known[i]), &dg, &d); CHECK(st == expected[i]); if (dg) mmd_diagram_free(dg);
        }
    }
    /* treemap/treeview tests */
    {
        MmdDiagram *dg = NULL;
        const char *tm = "treemap\n\"A\"\n    \"B\": 1\n";
        st = mmd_parse_diagram(tm, strlen(tm), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(mmd_diagram_kind(dg) == MMD_DIAGRAM_TREEMAP);
            CHECK(mmd_diagram_treemap(dg) != NULL);
            CHECK(mmd_diagram_treeview(dg) == NULL);
            const MmdTreemap *t = mmd_diagram_treemap(dg);
            CHECK(t->node_count == 2);
            CHECK(t->nodes[0].parent == MMD_TREE_NO_PARENT);
            CHECK(t->nodes[0].depth == 0);
            CHECK(t->nodes[0].kind == MMD_TREEMAP_SECTION);
            CHECK(t->nodes[1].parent == 0);
            CHECK(t->nodes[1].depth == 1);
            CHECK(t->nodes[1].kind == MMD_TREEMAP_LEAF);
            CHECK(t->nodes[1].value == 1.0);
        }
        mmd_diagram_free(dg);
        const char *tv = "treeView\nsrc/\n    index.js\n";
        st = mmd_parse_diagram(tv, strlen(tv), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(mmd_diagram_kind(dg) == MMD_DIAGRAM_TREEVIEW);
            CHECK(mmd_diagram_treeview(dg) != NULL);
            CHECK(mmd_diagram_treemap(dg) == NULL);
            const MmdTreeView *v = mmd_diagram_treeview(dg);
            CHECK(v->node_count == 2);
            CHECK(v->nodes[0].is_directory == 1);
            CHECK(v->nodes[1].parent == 0);
            CHECK(v->nodes[1].depth == 1);
        }
        mmd_diagram_free(dg);
        const char *bad = "treemap\n\"A\"\n    \"B\": x\n";
        st = mmd_parse_diagram(bad, strlen(bad), &dg, &d); CHECK(st == MMD_SYNTAX); mmd_diagram_free(dg);
        const char *bad2 = "treeView\n\"\"\n";
        st = mmd_parse_diagram(bad2, strlen(bad2), &dg, &d); CHECK(st == MMD_SYNTAX); mmd_diagram_free(dg);
    }
    /* new edge operator tests (o--o/--o/--x/-- No ---->/== text ==>) */
    {
        static const struct {
            const char *src;
            MmdEdgeStyle style;
            MmdArrowHead arrow;
        } ncases[] = {
            { "flowchart LR; A --o B", MMD_EDGE_SOLID, MMD_ARROW_CIRCLE },
            { "flowchart LR; A --x B", MMD_EDGE_SOLID, MMD_ARROW_CROSS },
            { "flowchart LR; A o--o B", MMD_EDGE_SOLID, MMD_ARROW_CIRCLE },
            { "flowchart LR; A x--x B", MMD_EDGE_SOLID, MMD_ARROW_CROSS },
            { "flowchart LR; A == text ==> B", MMD_EDGE_THICK, MMD_ARROW_NORMAL }
        };
        for (size_t i = 0; i < sizeof(ncases) / sizeof(ncases[0]); i++) {
            s = ncases[i].src;
            st = run(s, strlen(s), &g, &d);
            CHECK(st == MMD_OK);
            if (st == MMD_OK) {
                CHECK(g->edge_count == 1);
                if (g->edge_count == 1) {
                    CHECK(g->edges[0].line_style == ncases[i].style);
                    CHECK(g->edges[0].arrow_head == ncases[i].arrow);
                }
                mmd_graph_free(g);
            }
        }
        s = "flowchart LR; A == text ==> B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) CHECK(g->edges[0].label != NULL && strcmp(g->edges[0].label, "text") == 0);
            mmd_graph_free(g);
        }
        s = "flowchart TD; B -- No ----> E";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) {
                CHECK(g->edges[0].arrow_head == MMD_ARROW_NORMAL);
                CHECK(g->edges[0].label != NULL && strcmp(g->edges[0].label, "No") == 0);
            }
            mmd_graph_free(g);
        }
    }
    /* invisible link and click tests */
    {
        s = "flowchart LR; A ~~~ B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) {
                CHECK(g->edges[0].line_style == MMD_EDGE_SOLID);
                CHECK(g->edges[0].arrow_head == MMD_ARROW_NONE);
            }
            mmd_graph_free(g);
        }
        static const char *clicks[] = {
            "flowchart LR; A --> B; click A callback \"t\"",
            "flowchart LR; A --> B; click A href \"u\" _blank",
            "flowchart LR; A --> B; click A \"u\""
        };
        for (size_t i = 0; i < sizeof(clicks) / sizeof(clicks[0]); i++) {
            s = clicks[i];
            st = run(s, strlen(s), &g, &d);
            CHECK(st == MMD_OK);
            if (g) mmd_graph_free(g);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\n dateFormat YYYY-MM-DD\n axisFormat %m/%d\n section Work\n task1 :a1, 2024-01-01, 1d\n task2 :crit, done, after a1, 2d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            CHECK(mmd_diagram_kind(dg) == MMD_DIAGRAM_GANTT);
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt != NULL);
            if (gt) {
                CHECK(gt->section_count == 1);
                CHECK(gt->task_count == 2);
                if (gt->section_count == 1) CHECK(gt->sections[0].name && strcmp(gt->sections[0].name, "Work") == 0);
                if (gt->task_count == 2) {
                    CHECK(gt->tasks[0].id && strcmp(gt->tasks[0].id, "a1") == 0);
                    CHECK(gt->tasks[0].start.kind == MMD_GANTT_EXPR_DATE);
                    CHECK(gt->tasks[0].end.kind == MMD_GANTT_EXPR_DURATION);
                    CHECK(gt->tasks[1].flags & MMD_GANTT_FLAG_CRIT);
                    CHECK(gt->tasks[1].flags & MMD_GANTT_FLAG_DONE);
                    CHECK(gt->tasks[1].start.kind == MMD_GANTT_EXPR_AFTER);
                    CHECK(gt->tasks[1].start.ref_count == 1);
                    if (gt->tasks[1].start.ref_count == 1) CHECK(gt->tasks[1].start.refs[0].task_index == 0);
                }
                CHECK(gt->date_format && strcmp(gt->date_format, "YYYY-MM-DD") == 0);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie showData\n title Sales\n \"A\" : 1\n \"B\" : 2\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            CHECK(mmd_diagram_kind(dg) == MMD_DIAGRAM_PIE);
            const MmdPie *pi = mmd_diagram_pie(dg);
            CHECK(pi != NULL);
            if (pi) {
                CHECK(pi->show_data == 1);
                CHECK(pi->slice_count == 2);
                if (pi->slice_count == 2) {
                    CHECK(pi->slices[0].label && strcmp(pi->slices[0].label, "A") == 0);
                    CHECK(pi->slices[0].value == 1.0);
                    CHECK(pi->slices[1].label && strcmp(pi->slices[1].label, "B") == 0);
                    CHECK(pi->slices[1].value == 2.0);
                }
                CHECK(pi->meta.title && strcmp(pi->meta.title, "Sales") == 0);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n accTitle: A\n accDescr { D }\n \"A\" : 1\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdPie *pi = mmd_diagram_pie(dg);
            CHECK(pi != NULL);
            if (pi) {
                CHECK(pi->meta.acc_title && strcmp(pi->meta.acc_title, "A") == 0);
                CHECK(pi->meta.acc_descr && strcmp(pi->meta.acc_descr, "D") == 0);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n \"A\" : 1; \"B\" : 2;\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdPie *pi = mmd_diagram_pie(dg);
            CHECK(pi != NULL);
            if (pi) CHECK(pi->slice_count == 2);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n \"A\" : 1 %% comment\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n \"A\\\"B\" : 1\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdPie *pi = mmd_diagram_pie(dg);
            CHECK(pi != NULL);
            if (pi && pi->slice_count == 1) CHECK(pi->slices[0].label && strcmp(pi->slices[0].label, "A\"B") == 0);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n \"A\\\nB\" : 1\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        CHECK(d.span.begin < d.span.end);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n \"A";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        CHECK(d.span.begin < d.span.end);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n accDescr { D\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        CHECK(d.span.begin == d.span.end && d.span.begin == strlen(s));
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        size_t cap = 100000;
        char *src = (char *)malloc(cap);
        CHECK(src != NULL);
        if (src) {
            size_t pos = 0;
            int n;
            n = snprintf(src + pos, cap - pos, "xychart-beta\n x-axis 0 --> 1\n y-axis 0 --> 1\n bar [");
            if (n > 0) pos += (size_t)n;
            for (int i = 1; i <= 8192; i++) {
                n = snprintf(src + pos, cap - pos, "%s%d", i == 1 ? "" : ",", i);
                if (n > 0) pos += (size_t)n;
            }
            n = snprintf(src + pos, cap - pos, "]\n");
            if (n > 0) pos += (size_t)n;
            st = mmd_parse_diagram(src, pos, &dg, &d);
            CHECK(st == MMD_OK);
            if (dg) {
                const MmdXYChart *xy = mmd_diagram_xy(dg);
                CHECK(xy != NULL);
                if (xy) {
                    CHECK(xy->series_count == 1);
                    if (xy->series_count == 1) CHECK(xy->series[0].point_count == 8192);
                }
                mmd_diagram_free(dg);
            }
            free(src);
        }
    }
    {
        MmdDiagram *dg = NULL;
        size_t cap = 100000;
        char *src = (char *)malloc(cap);
        CHECK(src != NULL);
        if (src) {
            size_t pos = 0;
            int n;
            n = snprintf(src + pos, cap - pos, "xychart-beta\n x-axis 0 --> 1\n y-axis 0 --> 1\n bar [");
            if (n > 0) pos += (size_t)n;
            for (int i = 1; i <= 8193; i++) {
                n = snprintf(src + pos, cap - pos, "%s%d", i == 1 ? "" : ",", i);
                if (n > 0) pos += (size_t)n;
            }
            n = snprintf(src + pos, cap - pos, "]\n");
            if (n > 0) pos += (size_t)n;
            st = mmd_parse_diagram(src, pos, &dg, &d);
            CHECK(st == MMD_LIMIT);
            CHECK(dg == NULL);
            CHECK(d.span.begin < d.span.end);
            if (dg) mmd_diagram_free(dg);
            free(src);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\n title \"Sales\"\n x-axis [Jan, Feb]\n y-axis \"Units\" 0 --> 10\n bar [1,2]\n line [3,4]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            CHECK(mmd_diagram_kind(dg) == MMD_DIAGRAM_XY);
            const MmdXYChart *xy = mmd_diagram_xy(dg);
            CHECK(xy != NULL);
            if (xy) {
                CHECK(xy->series_count == 2);
                CHECK(xy->x_axis.kind == MMD_XY_AXIS_CATEGORIES);
                CHECK(xy->x_axis.category_count == 2);
                CHECK(xy->y_axis.kind == MMD_XY_AXIS_RANGE);
                CHECK(xy->y_axis.min == 0.0);
                CHECK(xy->y_axis.max == 10.0);
                if (xy->series_count == 2) {
                    CHECK(xy->series[0].kind == MMD_XY_SERIES_BAR);
                    CHECK(xy->series[1].kind == MMD_XY_SERIES_LINE);
                    CHECK(xy->series[0].point_count == 2);
                    if (xy->series[0].point_count == 2) CHECK(xy->series[0].points[0].value == 1.0);
                }
                CHECK(xy->meta.title && strcmp(xy->meta.title, "Sales") == 0);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection S\nA : a, after b, 2026-12-25\nB : b, after a, 2026-12-26\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection S\nA : a, 2024-01-01, 1d\nclick a \"u\"\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_UNSUPPORTED);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection S\nA : a, after b, 1d\nB : b, after a, 1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection S\nA : a, 1d, 2024-01-01\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        CHECK(d.span.begin == 0 && d.span.end == 0 && d.message == NULL);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt != NULL);
            if (gt) {
                CHECK(gt->task_count == 1);
                if (gt->task_count == 1) {
                    CHECK(gt->tasks[0].start.kind == MMD_GANTT_EXPR_DATE);
                    CHECK(gt->tasks[0].end.kind == MMD_GANTT_EXPR_DATE);
                }
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\n dateFormat YYYY-MM-DD\n axisFormat %m/%d\n section S\n A : a, 2024-01-01, 1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        CHECK(d.span.begin == 0 && d.span.end == 0 && d.message == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection S\nA : a, 2024-01-01, +1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt != NULL);
            if (gt && gt->task_count == 1) {
                CHECK(gt->tasks[0].end.kind == MMD_GANTT_EXPR_DURATION);
                CHECK(gt->tasks[0].end.duration_unit == MMD_GANTT_DURATION_DAY);
                CHECK(gt->tasks[0].end.duration_value == 1.0);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection S\nA : a, 2024-01-01, -1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection S\nA : a, 1d, 2d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt != NULL);
            if (gt && gt->task_count == 1) {
                CHECK(gt->tasks[0].start.kind == MMD_GANTT_EXPR_DATE);
                CHECK(gt->tasks[0].end.kind == MMD_GANTT_EXPR_DURATION);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection S\nA : a, 2024-01-01, 1d\nB : b, after a, until a\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt != NULL);
            if (gt && gt->task_count == 2) {
                CHECK(gt->tasks[0].start.text != NULL);
                CHECK(gt->tasks[1].start.text != NULL);
                CHECK(gt->tasks[1].end.text != NULL);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection S\naxisFormat : 1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt != NULL);
            if (gt) CHECK(gt->task_count == 1);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie showData; \"A\":1\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n accTitle: Accessible; \"A\":1\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n title \"Shares\" junk\n \"A\":1\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n accDescr {Text} junk\n \"A\":1\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\n title \"Sales\"\n x-axis [Jan]\n y-axis 1 --> 1.0000000000000001111\n bar [1]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        char zeros[311]; memset(zeros, '0', 310); zeros[310] = 0;
        char src[400]; snprintf(src, sizeof(src), "xychart-beta\n title \"Sales\"\n x-axis [Jan]\n y-axis 0 --> 1\n bar [1.25%s]\n", zeros);
        st = mmd_parse_diagram(src, strlen(src), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        char zeros[310]; memset(zeros, '0', 309); zeros[309] = 0;
        char src[400]; snprintf(src, sizeof(src), "xychart-beta\n title \"Sales\"\n x-axis [Jan]\n y-axis 0 --> 1\n bar [0.%s1]\n", zeros);
        st = mmd_parse_diagram(src, strlen(src), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\n title \"Sales\"\n x-axis [Jan]\n y-axis 0 --> 1\n bar [1.]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\n title \"Sales\"\n x-axis [Jan]\n y-axis 0 --> 1\n bar [1e-310]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection S\nA : a, 2024-01-01, 1d\nB : a, 2024-01-02, 1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection S\nA : a, after b, 1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection S\nA : a, after , 1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection S\nA : a, 2024-01-01, 1d, extra\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        s = "gantt\nA : a, 2024-01-01, 1d\n";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_UNSUPPORTED);
        if (g) mmd_graph_free(g);
    }
    {
        s = "pie\n\"A\" : 1\n";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_UNSUPPORTED);
        if (g) mmd_graph_free(g);
    }
    {
        s = "xychart-beta\nx-axis [a]\nbar [1]\n";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_UNSUPPORTED);
        if (g) mmd_graph_free(g);
    }
    {
        s = "xychart\nx-axis [a]\nbar [1]\n";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_UNSUPPORTED);
        if (g) mmd_graph_free(g);
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n\"A\" : 0\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n\"A\" : -1\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n\"A\" : 1.234\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n\"A\" 1\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n\"A\" : 1 x\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n\"A\" : 1\n\"A\" : 2\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n\"\" : 1\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n title Sales\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\n x-axis [a]\n x-axis [b]\n bar [1]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\n x-axis [a]\n y-axis [1,2]\n bar [1]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\n x-axis 1 --> 0\n bar [1]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\n x-axis NaN --> 1\n bar [1]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\n x-axis [a,b]\n bar [1,2,]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\n x-axis [a,b]\n bar []\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\n x-axis [a,b]\n bar [1,2\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\n x-axis [a]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "\xEF\xBB\xBFgantt\r\nsection S\r\nA : a, 2024-01-01, 1d\r\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt && gt->task_count == 1);
            if (gt && gt->task_count == 1) CHECK(gt->tasks[0].label && strcmp(gt->tasks[0].label, "A") == 0);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection 日本語\nA : a, 2024-01-01, 1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt && gt->section_count == 1);
            if (gt && gt->section_count == 1) CHECK(gt->sections[0].name && strcmp(gt->sections[0].name, "日本語") == 0);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "---\ntitle: Today\n---\ngantt\nsection S\nA : a, 2024-01-01, 1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt && gt->meta.frontmatter && strstr(gt->meta.frontmatter, "title") != NULL);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\r\n\"A\" : 1\r\n\"B\" : 2\r\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdPie *pi = mmd_diagram_pie(dg);
            CHECK(pi && pi->slice_count == 2);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\nx-axis [Jan, Feb]\nbar [1, 2]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdXYChart *xy = mmd_diagram_xy(dg);
            CHECK(xy && xy->series_count == 1);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        char src[4096 + 32];
        size_t len = 0;
        memcpy(src, "pie\n\"", 5); len += 5;
        memset(src + len, 'A', 4096); len += 4096;
        memcpy(src + len, "\" : 1\n", 6); len += 6;
        st = mmd_parse_diagram(src, len, &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        char src[4096 + 32];
        size_t len = 0;
        memcpy(src, "pie\n\"", 5); len += 5;
        memset(src + len, 'A', 4097); len += 4097;
        memcpy(src + len, "\" : 1\n", 6); len += 6;
        st = mmd_parse_diagram(src, len, &dg, &d);
        CHECK(st == MMD_LIMIT);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        char src[128];
        size_t len = 0;
        memcpy(src, "gantt\nsection S\nA : ", 19); len += 19;
        memset(src + len, 'a', 63); len += 63;
        memcpy(src + len, ", 2024-01-01, 1d\n", 17); len += 17;
        st = mmd_parse_diagram(src, len, &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        char src[128];
        size_t len = 0;
        memcpy(src, "gantt\nsection S\nA : ", 19); len += 19;
        memset(src + len, 'a', 64); len += 64;
        memcpy(src + len, ", 2024-01-01, 1d\n", 17); len += 17;
        st = mmd_parse_diagram(src, len, &dg, &d);
        CHECK(st == MMD_LIMIT);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        char src[65536];
        size_t len = 0;
        memcpy(src, "pie\n", 4); len += 4;
        for (size_t i = 0; i < MMD_MAX_PIE_SLICES; i++) {
            char buf[32];
            int n = snprintf(buf, sizeof(buf), "\"L%zu\" : 1\n", i);
            if (n <= 0 || len + (size_t)n >= sizeof(src)) break;
            memcpy(src + len, buf, (size_t)n); len += (size_t)n;
        }
        st = mmd_parse_diagram(src, len, &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdPie *pi = mmd_diagram_pie(dg);
            CHECK(pi && pi->slice_count == MMD_MAX_PIE_SLICES);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        char *src = malloc(65536);
        size_t len = 0;
        if (src) {
            memcpy(src, "xychart-beta\nx-axis [", 21); len += 21;
            for (size_t i = 0; i < MMD_MAX_XY_CATEGORIES; i++) { if (i) src[len++] = ','; src[len++] = 'a'; }
            memcpy(src + len, "]\nbar [1]\n", 10); len += 10;
            st = mmd_parse_diagram(src, len, &dg, &d);
            CHECK(st == MMD_OK);
            if (dg) mmd_diagram_free(dg);
            free(src);
        }
    }
    {
        MmdDiagram *dg = NULL;
        char *src = malloc(65536);
        size_t len = 0;
        if (src) {
            memcpy(src, "xychart-beta\nx-axis [", 21); len += 21;
            for (size_t i = 0; i < MMD_MAX_XY_CATEGORIES + 1; i++) { if (i) src[len++] = ','; src[len++] = 'a'; }
            memcpy(src + len, "]\nbar [1]\n", 10); len += 10;
            st = mmd_parse_diagram(src, len, &dg, &d);
            CHECK(st == MMD_LIMIT);
            CHECK(dg == NULL);
            if (dg) mmd_diagram_free(dg);
            free(src);
        }
    }
    {
        MmdDiagram *dg = NULL;
        char *src = malloc(65536);
        size_t len = 0;
        if (src) {
            memcpy(src, "xychart-beta\n", 13); len += 13;
            for (size_t i = 0; i < MMD_MAX_XY_SERIES; i++) { memcpy(src + len, "bar [1]\n", 8); len += 8; }
            st = mmd_parse_diagram(src, len, &dg, &d);
            CHECK(st == MMD_OK);
            if (dg) mmd_diagram_free(dg);
            free(src);
        }
    }
    {
        MmdDiagram *dg = NULL;
        char *src = malloc(65536);
        size_t len = 0;
        if (src) {
            memcpy(src, "xychart-beta\n", 13); len += 13;
            for (size_t i = 0; i < MMD_MAX_XY_SERIES + 1; i++) { memcpy(src + len, "bar [1]\n", 8); len += 8; }
            st = mmd_parse_diagram(src, len, &dg, &d);
            CHECK(st == MMD_LIMIT);
            CHECK(dg == NULL);
            if (dg) mmd_diagram_free(dg);
            free(src);
        }
    }
    {
        MmdDiagram *dg = NULL;
        char *src = malloc(65536);
        size_t len = 0;
        if (src) {
            memcpy(src, "xychart-beta\nbar [", 18); len += 18;
            for (size_t i = 0; i < MMD_MAX_XY_POINTS; i++) { if (i) src[len++] = ','; src[len++] = '1'; }
            memcpy(src + len, "]\n", 2); len += 2;
            st = mmd_parse_diagram(src, len, &dg, &d);
            CHECK(st == MMD_OK);
            if (dg) mmd_diagram_free(dg);
            free(src);
        }
    }
    {
        MmdDiagram *dg = NULL;
        char *src = malloc(65536);
        size_t len = 0;
        if (src) {
            memcpy(src, "xychart-beta\nbar [", 18); len += 18;
            for (size_t i = 0; i < MMD_MAX_XY_POINTS + 1; i++) { if (i) src[len++] = ','; src[len++] = '1'; }
            memcpy(src + len, "]\n", 2); len += 2;
            st = mmd_parse_diagram(src, len, &dg, &d);
            CHECK(st == MMD_LIMIT);
            CHECK(d.span.begin < d.span.end);
            CHECK(dg == NULL);
            if (dg) mmd_diagram_free(dg);
            free(src);
        }
    }
    {
        MmdDiagram *dg = NULL;
        char *src = malloc(100000);
        size_t len = 0;
        if (src) {
            memcpy(src, "gantt\n", 6); len += 6;
            for (size_t i = 0; i < MMD_MAX_GANTT_SECTIONS; i++) { memcpy(src + len, "section S\n", 10); len += 10; }
            memcpy(src + len, "A : a, 2024-01-01, 1d\n", 22); len += 22;
            st = mmd_parse_diagram(src, len, &dg, &d);
            CHECK(st == MMD_OK);
            if (dg) mmd_diagram_free(dg);
            free(src);
        }
    }
    {
        MmdDiagram *dg = NULL;
        char *src = malloc(100000);
        size_t len = 0;
        if (src) {
            memcpy(src, "gantt\n", 6); len += 6;
            for (size_t i = 0; i < MMD_MAX_GANTT_SECTIONS + 1; i++) { memcpy(src + len, "section S\n", 10); len += 10; }
            memcpy(src + len, "A : a, 2024-01-01, 1d\n", 22); len += 22;
            st = mmd_parse_diagram(src, len, &dg, &d);
            CHECK(st == MMD_LIMIT);
            CHECK(dg == NULL);
            if (dg) mmd_diagram_free(dg);
            free(src);
        }
    }
    {
        MmdDiagram *dg = NULL;
        char *src = malloc(100000);
        size_t len = 0;
        if (src) {
            memcpy(src, "gantt\n", 6); len += 6;
            for (size_t i = 0; i < MMD_MAX_GANTT_TASKS; i++) {
                int n = snprintf(src + len, 100000 - len, "t%zu : t%zu, 2024-01-01, 1d\n", i, i);
                if (n > 0) len += (size_t)n;
            }
            st = mmd_parse_diagram(src, len, &dg, &d);
            CHECK(st == MMD_OK);
            if (dg) mmd_diagram_free(dg);
            free(src);
        }
    }
    {
        MmdDiagram *dg = NULL;
        char *src = malloc(100000);
        size_t len = 0;
        if (src) {
            memcpy(src, "gantt\n", 6); len += 6;
            for (size_t i = 0; i < MMD_MAX_GANTT_TASKS + 1; i++) {
                int n = snprintf(src + len, 100000 - len, "t%zu : t%zu, 2024-01-01, 1d\n", i, i);
                if (n > 0) len += (size_t)n;
            }
            st = mmd_parse_diagram(src, len, &dg, &d);
            CHECK(st == MMD_LIMIT);
            CHECK(dg == NULL);
            if (dg) mmd_diagram_free(dg);
            free(src);
        }
    }
    {
        MmdDiagram *dg = NULL;
        char *src = malloc(100000);
        size_t len = 0;
        if (src) {
            const char head[] = "gantt\nsection S\nA : a1, 2024-01-01, 1d\n";
            memcpy(src, head, sizeof(head) - 1); len += sizeof(head) - 1;
            size_t tasks = 8;
            size_t refs_per_task = MMD_MAX_GANTT_REFS / tasks;
            size_t remainder = MMD_MAX_GANTT_REFS % tasks;
            for (size_t t = 0; t < tasks; t++) {
                char task_head[32];
                int n = snprintf(task_head, sizeof(task_head), "B%zu : b%zu, after", t + 1, t + 1);
                if (n > 0) { memcpy(src + len, task_head, (size_t)n); len += (size_t)n; }
                size_t refs = refs_per_task + (t < remainder ? 1 : 0);
                for (size_t i = 0; i < refs; i++) { memcpy(src + len, " a1", 3); len += 3; }
                memcpy(src + len, ", 1d\n", 5); len += 5;
            }
            st = mmd_parse_diagram(src, len, &dg, &d);
            CHECK(st == MMD_OK);
            if (dg) mmd_diagram_free(dg);
            free(src);
        }
    }
    {
        MmdDiagram *dg = NULL;
        char *src = malloc(100000);
        size_t len = 0;
        if (src) {
            const char head[] = "gantt\nsection S\nA : a1, 2024-01-01, 1d\n";
            memcpy(src, head, sizeof(head) - 1); len += sizeof(head) - 1;
            size_t tasks = 8;
            size_t refs_per_task = MMD_MAX_GANTT_REFS / tasks;
            size_t remainder = MMD_MAX_GANTT_REFS % tasks;
            for (size_t t = 0; t < tasks; t++) {
                char task_head[32];
                int n = snprintf(task_head, sizeof(task_head), "B%zu : b%zu, after", t + 1, t + 1);
                if (n > 0) { memcpy(src + len, task_head, (size_t)n); len += (size_t)n; }
                size_t refs = refs_per_task + (t < remainder ? 1 : 0);
                if (t == tasks - 1) refs += 1;
                for (size_t i = 0; i < refs; i++) { memcpy(src + len, " a1", 3); len += 3; }
                memcpy(src + len, ", 1d\n", 5); len += 5;
            }
            st = mmd_parse_diagram(src, len, &dg, &d);
            CHECK(st == MMD_LIMIT);
            CHECK(dg == NULL);
            if (dg) mmd_diagram_free(dg);
            free(src);
        }
    }
    {
        MmdDiagram *dg = NULL;
        char *src = malloc(100000);
        size_t len = 0;
        if (src) {
            const char head[] = "gantt\nsection S\nA : a, 2024-01-01, 1d\nexcludes";
            memcpy(src, head, sizeof(head) - 1); len += sizeof(head) - 1;
            for (size_t i = 0; i < MMD_MAX_GANTT_EXCLUDES; i++) { memcpy(src + len, " weekends", 9); len += 9; }
            src[len++] = '\n';
            st = mmd_parse_diagram(src, len, &dg, &d);
            CHECK(st == MMD_OK);
            if (dg) mmd_diagram_free(dg);
            free(src);
        }
    }
    {
        MmdDiagram *dg = NULL;
        char *src = malloc(100000);
        size_t len = 0;
        if (src) {
            const char head[] = "gantt\nsection S\nA : a, 2024-01-01, 1d\nexcludes";
            memcpy(src, head, sizeof(head) - 1); len += sizeof(head) - 1;
            for (size_t i = 0; i < MMD_MAX_GANTT_EXCLUDES + 1; i++) { memcpy(src + len, " weekends", 9); len += 9; }
            src[len++] = '\n';
            st = mmd_parse_diagram(src, len, &dg, &d);
            CHECK(st == MMD_LIMIT);
            CHECK(dg == NULL);
            if (dg) mmd_diagram_free(dg);
            free(src);
        }
    }
    {
        MmdDiagram *dg = NULL;
        CHECK(mmd_diagram_gantt(NULL) == NULL);
        CHECK(mmd_diagram_pie(NULL) == NULL);
        CHECK(mmd_diagram_xy(NULL) == NULL);
        s = "flowchart LR; A --> B";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            CHECK(mmd_diagram_gantt(dg) == NULL);
            CHECK(mmd_diagram_pie(dg) == NULL);
            CHECK(mmd_diagram_xy(dg) == NULL);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        char src[12];
        memcpy(src, "pie\n\"A\" : 1\n", 12);
        st = mmd_parse_diagram(src, sizeof(src), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        char *src = malloc(12);
        if (src) {
            memcpy(src, "pie\n\"A\" : 1\n", 12);
            st = mmd_parse_diagram(src, 12, &dg, &d);
            free(src);
            CHECK(st == MMD_OK);
            if (dg) {
                const MmdPie *pi = mmd_diagram_pie(dg);
                CHECK(pi && pi->slice_count == 1);
                if (pi && pi->slice_count == 1) CHECK(pi->slices[0].label && strcmp(pi->slices[0].label, "A") == 0);
                mmd_diagram_free(dg);
            }
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "---\nconfig: {theme: dark}\n---\ngantt\nsection S\nA : a, 2024-01-01, 1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt && gt->meta.frontmatter && strstr(gt->meta.frontmatter, "config") != NULL);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\n%%{init: {}}%%\nsection S\nA : a, 2024-01-01, 1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_UNSUPPORTED);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        char src[40];
        size_t len = 0;
        memcpy(src, "gantt\nsection ", 14);
        len += 14;
        src[len++] = '\xFF';
        memcpy(src + len, "\nA : a, 2024-01-01, 1d\n", 23);
        len += 23;
        st = mmd_parse_diagram(src, len, &dg, &d);
        CHECK(st == MMD_INVALID_UTF8);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        char src[40];
        size_t len = 0;
        memcpy(src, "pie\n\"A", 6);
        len += 6;
        src[len++] = '\0';
        memcpy(src + len, "\" : 1\n", 6);
        len += 6;
        st = mmd_parse_diagram(src, len, &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\n dateFormat YYYY-MM-DD\n axisFormat %m/%d\n tickInterval 1decade\n weekday monday\n weekend saturday\n todayMarker off\n section S\n A : a, 2024-01-01, 1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt != NULL);
            if (gt) {
                CHECK(gt->date_format && strcmp(gt->date_format, "YYYY-MM-DD") == 0);
                CHECK(gt->axis_format && strcmp(gt->axis_format, "%m/%d") == 0);
                CHECK(gt->tick_interval && strcmp(gt->tick_interval, "1decade") == 0);
                CHECK(gt->weekday && strcmp(gt->weekday, "monday") == 0);
                CHECK(gt->weekend && strcmp(gt->weekend, "saturday") == 0);
                CHECK(gt->today_marker && strcmp(gt->today_marker, "off") == 0);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection S\nA : active, done, crit, milestone, vert, 2024-01-01, 1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt && gt->task_count == 1);
            if (gt && gt->task_count == 1) {
                CHECK(gt->tasks[0].flags == (MMD_GANTT_FLAG_ACTIVE | MMD_GANTT_FLAG_DONE | MMD_GANTT_FLAG_CRIT | MMD_GANTT_FLAG_MILESTONE | MMD_GANTT_FLAG_VERT));
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nexcludes weekends\nexcludes 2024-01-01, 2024-01-02\nsection S\nA : a, 2024-01-01, 1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt && gt->exclude_count == 3);
            if (gt && gt->exclude_count == 3) {
                CHECK(gt->excludes[0].text && strcmp(gt->excludes[0].text, "weekends") == 0);
                CHECK(gt->excludes[1].text && strcmp(gt->excludes[1].text, "2024-01-01") == 0);
                CHECK(gt->excludes[2].text && strcmp(gt->excludes[2].text, "2024-01-02") == 0);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection Empty\nsection Work\nA : 2024-01-01, 1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt && gt->section_count == 2 && gt->task_count == 1);
            if (gt && gt->section_count == 2 && gt->task_count == 1) {
                CHECK(gt->sections[0].first_task == (size_t)-1);
                CHECK(gt->sections[0].task_count == 0);
                CHECK(gt->sections[1].first_task == 0);
                CHECK(gt->sections[1].task_count == 1);
                CHECK(gt->tasks[0].id == NULL);
                CHECK(gt->tasks[0].section_index == 1);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection A\nA : a, 2024-01-01, 1d\nsection B\nB : 1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt && gt->task_count == 2);
            if (gt && gt->task_count == 2) {
                CHECK(gt->tasks[1].start.kind == MMD_GANTT_EXPR_IMPLICIT);
                CHECK(gt->tasks[1].start.previous_task == 0);
                CHECK(gt->tasks[1].end.kind == MMD_GANTT_EXPR_DURATION);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection S\nA : a, 2024-01-01 10:00, 1.5d\nB : b, 2024-01-02, 1ms\nC : c, 2024-01-03, 1M\nD : d, 2024-01-04, 0d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt && gt->task_count == 4);
            if (gt && gt->task_count == 4) {
                CHECK(gt->tasks[0].start.kind == MMD_GANTT_EXPR_DATE);
                CHECK(gt->tasks[0].start.text && strcmp(gt->tasks[0].start.text, "2024-01-01 10:00") == 0);
                CHECK(gt->tasks[0].end.kind == MMD_GANTT_EXPR_DURATION);
                CHECK(gt->tasks[0].end.duration_value == 1.5);
                CHECK(gt->tasks[0].end.duration_unit == MMD_GANTT_DURATION_DAY);
                CHECK(gt->tasks[1].end.duration_unit == MMD_GANTT_DURATION_MILLISECOND);
                CHECK(gt->tasks[2].end.duration_unit == MMD_GANTT_DURATION_MONTH);
                CHECK(gt->tasks[3].end.duration_value == 0.0);
                CHECK(gt->tasks[3].end.duration_unit == MMD_GANTT_DURATION_DAY);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\ndateFormat X\nsection S\nA : a, 0, 71\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt && gt->date_format && strcmp(gt->date_format, "X") == 0);
            if (gt && gt->task_count == 1) {
                CHECK(gt->tasks[0].start.kind == MMD_GANTT_EXPR_DATE);
                CHECK(gt->tasks[0].start.text && strcmp(gt->tasks[0].start.text, "0") == 0);
                CHECK(gt->tasks[0].end.kind == MMD_GANTT_EXPR_DATE);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\nsection S\nA : a, after b c, 1d\nB : b, 2024-01-01, 1d\nC : c, 2024-01-02, 1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt && gt->task_count == 3);
            if (gt && gt->task_count == 3) {
                CHECK(gt->tasks[0].start.kind == MMD_GANTT_EXPR_AFTER);
                CHECK(gt->tasks[0].start.ref_count == 2);
                if (gt->tasks[0].start.ref_count == 2) {
                    CHECK(gt->tasks[0].start.refs[0].id && strcmp(gt->tasks[0].start.refs[0].id, "b") == 0);
                    CHECK(gt->tasks[0].start.refs[0].task_index == 1);
                    CHECK(gt->tasks[0].start.refs[1].id && strcmp(gt->tasks[0].start.refs[1].id, "c") == 0);
                    CHECK(gt->tasks[0].start.refs[1].task_index == 2);
                }
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie showData title Sales\n\"日本語\" : 1.25\n\"A:B;%%\" : 2\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdPie *pi = mmd_diagram_pie(dg);
            CHECK(pi && pi->show_data == 1);
            if (pi) {
                CHECK(pi->meta.title && strcmp(pi->meta.title, "Sales") == 0);
                CHECK(pi->slice_count == 2);
                if (pi->slice_count == 2) {
                    CHECK(pi->slices[0].label && strcmp(pi->slices[0].label, "日本語") == 0);
                    CHECK(pi->slices[0].value == 1.25);
                    CHECK(pi->slices[1].label && strcmp(pi->slices[1].label, "A:B;%%") == 0);
                    CHECK(pi->slices[1].value == 2.0);
                }
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n title Sales\n\"B\" : 2\n\"A\" : 1\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdPie *pi = mmd_diagram_pie(dg);
            CHECK(pi && pi->slice_count == 2);
            if (pi && pi->slice_count == 2) {
                CHECK(pi->meta.title && strcmp(pi->meta.title, "Sales") == 0);
                CHECK(pi->slices[0].label && strcmp(pi->slices[0].label, "B") == 0);
                CHECK(pi->slices[1].label && strcmp(pi->slices[1].label, "A") == 0);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta horizontal\nx-axis [Jan,Feb]\ny-axis 0 --> 10\nbar [1,2]\nline [3,4]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdXYChart *xy = mmd_diagram_xy(dg);
            CHECK(xy && xy->orientation == MMD_XY_ORIENTATION_HORIZONTAL);
            if (xy) {
                CHECK(xy->x_axis.kind == MMD_XY_AXIS_CATEGORIES);
                CHECK(xy->x_axis.category_count == 2);
                CHECK(xy->y_axis.kind == MMD_XY_AXIS_RANGE);
                CHECK(xy->y_axis.min == 0.0 && xy->y_axis.max == 10.0);
                CHECK(xy->series_count == 2);
                if (xy->series_count == 2) {
                    CHECK(xy->series[0].kind == MMD_XY_SERIES_BAR);
                    CHECK(xy->series[1].kind == MMD_XY_SERIES_LINE);
                }
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\nbar [+.6,-.34 \"x\"]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdXYChart *xy = mmd_diagram_xy(dg);
            CHECK(xy && xy->series_count == 1);
            if (xy && xy->series_count == 1) {
                CHECK(xy->x_axis.kind == MMD_XY_AXIS_ABSENT);
                CHECK(xy->y_axis.kind == MMD_XY_AXIS_ABSENT);
                CHECK(xy->series[0].point_count == 2);
                if (xy->series[0].point_count == 2) {
                    CHECK(xy->series[0].points[0].value == 0.6);
                    CHECK(xy->series[0].points[1].value == -0.34);
                    CHECK(xy->series[0].points[1].label && strcmp(xy->series[0].points[1].label, "x") == 0);
                }
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\nx-axis Sales\ny-axis Amount\nbar [1]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdXYChart *xy = mmd_diagram_xy(dg);
            CHECK(xy && xy->x_axis.kind == MMD_XY_AXIS_AUTO && xy->y_axis.kind == MMD_XY_AXIS_AUTO);
            if (xy) {
                CHECK(xy->x_axis.title && strcmp(xy->x_axis.title, "Sales") == 0);
                CHECK(xy->y_axis.title && strcmp(xy->y_axis.title, "Amount") == 0);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\nx-axis [a,b,c]\nbar [1,2]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdXYChart *xy = mmd_diagram_xy(dg);
            CHECK(xy && xy->x_axis.category_count == 3 && xy->series_count == 1);
            if (xy && xy->series_count == 1) CHECK(xy->series[0].point_count == 2);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\n\"A\" : 1\n\"A\" : 2\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        CHECK(d.span.begin != d.span.end);
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\ny-axis 10 --> 0\nbar [1]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        CHECK(d.span.begin != d.span.end);
    }
    /* APPEND_TESTS */
    /* F1 node attribute and label span tests */
    {
        s = "flowchart LR; A@{ icon: fa-user, label: User }";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->node_count == 1);
            if (g->node_count == 1) {
                CHECK(g->nodes[0].shape == MMD_NAMED);
                CHECK(g->nodes[0].shape_name && strcmp(g->nodes[0].shape_name, "fa-user") == 0);
                CHECK(g->nodes[0].label && strcmp(g->nodes[0].label, "User") == 0);
                CHECK(g->nodes[0].attribute_count == 2);
                int found = 0;
                for (size_t ai = 0; ai < g->nodes[0].attribute_count; ai++) {
                    if (g->nodes[0].attributes[ai].key && strcmp(g->nodes[0].attributes[ai].key, "icon") == 0 &&
                        g->nodes[0].attributes[ai].value && strcmp(g->nodes[0].attributes[ai].value, "fa-user") == 0) found = 1;
                }
                CHECK(found);
            }
            mmd_graph_free(g);
        }
    }
    {
        s = "flowchart LR; A@{ img: \x22image.png\x22, label: I }";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->node_count == 1);
            if (g->node_count == 1) {
                CHECK(g->nodes[0].shape == MMD_NAMED);
                CHECK(g->nodes[0].shape_name && strcmp(g->nodes[0].shape_name, "image.png") == 0);
                CHECK(g->nodes[0].label && strcmp(g->nodes[0].label, "I") == 0);
                CHECK(g->nodes[0].attribute_count == 2);
                int found = 0;
                for (size_t ai = 0; ai < g->nodes[0].attribute_count; ai++) {
                    if (g->nodes[0].attributes[ai].key && strcmp(g->nodes[0].attributes[ai].key, "img") == 0 &&
                        g->nodes[0].attributes[ai].value && strcmp(g->nodes[0].attributes[ai].value, "image.png") == 0) found = 1;
                }
                CHECK(found);
            }
            mmd_graph_free(g);
        }
    }
    {
        s = "flowchart LR; A@{ shape: rect, typo: true, label: X }";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->node_count == 1);
            if (g->node_count == 1) {
                CHECK(g->nodes[0].shape == MMD_RECT);
                CHECK(g->nodes[0].shape_name && strcmp(g->nodes[0].shape_name, "rect") == 0);
                CHECK(g->nodes[0].label && strcmp(g->nodes[0].label, "X") == 0);
                CHECK(g->nodes[0].attribute_count == 3);
                int found = 0;
                for (size_t ai = 0; ai < g->nodes[0].attribute_count; ai++) {
                    if (g->nodes[0].attributes[ai].key && strcmp(g->nodes[0].attributes[ai].key, "typo") == 0 &&
                        g->nodes[0].attributes[ai].value && strcmp(g->nodes[0].attributes[ai].value, "true") == 0 &&
                        g->nodes[0].attributes[ai].kind == MMD_ATTR_BOOL) found = 1;
                }
                CHECK(found);
            }
            mmd_graph_free(g);
        }
    }
    {
        s = "flowchart LR; A@{ shape: rect, shape: rounded, label: first, label: second }";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->node_count == 1);
            if (g->node_count == 1) {
                CHECK(g->nodes[0].shape == MMD_ROUNDED_RECT);
                CHECK(g->nodes[0].shape_name && strcmp(g->nodes[0].shape_name, "rounded") == 0);
                CHECK(g->nodes[0].label && strcmp(g->nodes[0].label, "second") == 0);
                CHECK(g->nodes[0].attribute_count == 4);
            }
            mmd_graph_free(g);
        }
    }
    {
        s = "flowchart LR; A@{ shape: rect, form: circle, pos: top, w: 10, h: 20, constraint: true }";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->node_count == 1);
            if (g->node_count == 1) {
                CHECK(g->nodes[0].attribute_count == 6);
                int found_w = 0, found_constraint = 0, found_form = 0;
                for (size_t ai = 0; ai < g->nodes[0].attribute_count; ai++) {
                    const MmdAttribute *a = &g->nodes[0].attributes[ai];
                    if (a->key && a->value) {
                        if (strcmp(a->key, "w") == 0 && strcmp(a->value, "10") == 0 && a->kind == MMD_ATTR_NUMBER) found_w = 1;
                        if (strcmp(a->key, "constraint") == 0 && strcmp(a->value, "true") == 0 && a->kind == MMD_ATTR_BOOL) found_constraint = 1;
                        if (strcmp(a->key, "form") == 0 && strcmp(a->value, "circle") == 0 && a->kind == MMD_ATTR_NAME) found_form = 1;
                    }
                }
                CHECK(found_w && found_constraint && found_form);
            }
            mmd_graph_free(g);
        }
    }
    {
        s = "flowchart LR; A@{ shape: rect, label: \x22x\x22 }";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->node_count == 1);
            if (g->node_count == 1) {
                CHECK(g->nodes[0].shape_span.end - g->nodes[0].shape_span.begin == 4);
                CHECK(g->nodes[0].label_span.end - g->nodes[0].label_span.begin == 3);
                CHECK(g->nodes[0].label_format == MMD_LABEL_QUOTED);
            }
            mmd_graph_free(g);
        }
    }
    {
        s = "flowchart LR; A@{ label: X }";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_UNSUPPORTED);
        CHECK(g == NULL);
    }
    {
        s = "flowchart LR; A@{ shape: rect typo: true }";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_INVALID_NAMED_SHAPE);
        CHECK(g == NULL);
    }
    /* F1 shape alias and named shape tests */
    {
        s = "flowchart LR; A@{ shape: pill, label: P } --> B@{ shape: terminal, label: T }; C@{ shape: tag-proc, label: C }";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->node_count == 3);
            if (g->node_count == 3) {
                CHECK(g->nodes[0].shape == MMD_STADIUM);
                CHECK(g->nodes[1].shape == MMD_STADIUM);
                CHECK(g->nodes[2].shape == MMD_NAMED);
                CHECK(g->nodes[0].shape_name && strcmp(g->nodes[0].shape_name, "pill") == 0);
                CHECK(g->nodes[1].shape_name && strcmp(g->nodes[1].shape_name, "terminal") == 0);
                CHECK(g->nodes[2].shape_name && strcmp(g->nodes[2].shape_name, "tag-proc") == 0);
                CHECK(g->nodes[0].label && strcmp(g->nodes[0].label, "P") == 0);
                CHECK(g->nodes[1].label && strcmp(g->nodes[1].label, "T") == 0);
                CHECK(g->nodes[2].label && strcmp(g->nodes[2].label, "C") == 0);
            }
            mmd_graph_free(g);
        }
    }
    {
        s = "flowchart LR; A[Rect] --> B@{ shape: rect, label: Rect }";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->node_count == 2);
            if (g->node_count == 2) {
                CHECK(g->nodes[0].shape == MMD_RECT);
                CHECK(g->nodes[1].shape == MMD_RECT);
                CHECK(g->nodes[1].shape_name && strcmp(g->nodes[1].shape_name, "rect") == 0);
            }
            mmd_graph_free(g);
        }
    }
    {
        s = "flowchart LR; A@{ shape: bogus }";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_UNKNOWN_SHAPE);
        CHECK(g == NULL);
    }
    /* F0 baseline diagnostics and boundary tests */
    {
        s = "";
        st = run(s, 0, &g, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(g == NULL);
    }
    {
        s = "flowchart TD\r\nA --> B\r\n";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->node_count == 2);
            CHECK(g->edge_count == 1);
            mmd_graph_free(g);
        }
    }
    {
        s = "flowchart TD\nA --> B\n\xff";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_INVALID_UTF8);
        CHECK(g == NULL);
    }
    {
        s = "flowchartX TD\nA --> B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(g == NULL);
    }
    {
        s = "flowchart LR; A---oB";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->node_count == 2);
            CHECK(g->edge_count == 1);
            if (g->edge_count == 1) {
                CHECK(g->edges[0].kind == MMD_LINE);
                CHECK(g->edges[0].arrow_head == MMD_ARROW_CIRCLE);
            }
            mmd_graph_free(g);
        }
    }
    {
        s = "flowchart LR; A--- oB";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(g->node_count == 2);
            CHECK(g->edge_count == 1);
            if (g->node_count == 2) {
                CHECK(strcmp(g->nodes[0].id, "A") == 0);
                CHECK(strcmp(g->nodes[1].id, "oB") == 0);
            }
            mmd_graph_free(g);
        }
    }
    {
        s = "flowchart LR; A --> B; style A fill:#f9f";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        CHECK(g != NULL); if (g) mmd_graph_free(g);
    }
    {
        s = "flowchart LR; A:::cls";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        CHECK(g != NULL); if (g) mmd_graph_free(g);
    }
    {
        s = "flowchart LR; A --> B; style A fill:#f9f,stroke:\"#333\"; classDef cls fill:#f96; class A cls; linkStyle 0 stroke:#f00; click A \"http://example.com\" \"tip\" _blank";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (g) {
            CHECK(g->style_count == 1);
            if (g->style_count == 1) {
                CHECK(g->styles[0].target && strcmp(g->styles[0].target, "A") == 0);
                CHECK(g->styles[0].target_kind == MMD_STYLE_TARGET_NODE);
                CHECK(g->styles[0].attribute_count == 2);
                if (g->styles[0].attribute_count == 2) {
                    CHECK(g->styles[0].attributes[0].key && strcmp(g->styles[0].attributes[0].key, "fill") == 0);
                    CHECK(g->styles[0].attributes[0].value && strcmp(g->styles[0].attributes[0].value, "#f9f") == 0);
                    CHECK(g->styles[0].attributes[0].kind == MMD_ATTR_NAME && !g->styles[0].attributes[0].quoted);
                    CHECK(g->styles[0].attributes[1].key && strcmp(g->styles[0].attributes[1].key, "stroke") == 0);
                    CHECK(g->styles[0].attributes[1].value && strcmp(g->styles[0].attributes[1].value, "#333") == 0);
                    CHECK(g->styles[0].attributes[1].kind == MMD_ATTR_STRING && g->styles[0].attributes[1].quoted);
                }
            }
            CHECK(g->class_def_count == 1);
            if (g->class_def_count == 1) {
                CHECK(g->class_defs[0].name && strcmp(g->class_defs[0].name, "cls") == 0);
                CHECK(g->class_defs[0].attribute_count == 1);
                if (g->class_defs[0].attribute_count == 1) {
                    CHECK(g->class_defs[0].attributes[0].key && strcmp(g->class_defs[0].attributes[0].key, "fill") == 0);
                    CHECK(g->class_defs[0].attributes[0].value && strcmp(g->class_defs[0].attributes[0].value, "#f96") == 0);
                    CHECK(g->class_defs[0].attributes[0].kind == MMD_ATTR_NAME && !g->class_defs[0].attributes[0].quoted);
                }
            }
            CHECK(g->class_assignment_count == 1);
            if (g->class_assignment_count == 1) {
                CHECK(g->class_assignments[0].class_name && strcmp(g->class_assignments[0].class_name, "cls") == 0);
                CHECK(g->class_assignments[0].target && strcmp(g->class_assignments[0].target, "A") == 0);
            }
            CHECK(g->link_style_count == 1);
            if (g->link_style_count == 1) {
                CHECK(g->link_styles[0].selector && strcmp(g->link_styles[0].selector, "0") == 0);
                CHECK(g->link_styles[0].attribute_count == 1);
                if (g->link_styles[0].attribute_count == 1) {
                    CHECK(g->link_styles[0].attributes[0].key && strcmp(g->link_styles[0].attributes[0].key, "stroke") == 0);
                    CHECK(g->link_styles[0].attributes[0].value && strcmp(g->link_styles[0].attributes[0].value, "#f00") == 0);
                    CHECK(g->link_styles[0].attributes[0].kind == MMD_ATTR_NAME && !g->link_styles[0].attributes[0].quoted);
                }
            }
            CHECK(g->click_count == 1);
            if (g->click_count == 1) {
                CHECK(g->clicks[0].target && strcmp(g->clicks[0].target, "A") == 0);
                CHECK(g->clicks[0].kind == MMD_CLICK_HREF);
                CHECK(g->clicks[0].url && strcmp(g->clicks[0].url, "http://example.com") == 0);
                CHECK(g->clicks[0].tooltip && strcmp(g->clicks[0].tooltip, "tip") == 0);
                CHECK(g->clicks[0].target_attr && strcmp(g->clicks[0].target_attr, "_blank") == 0);
            }
            mmd_graph_free(g);
        }
    }
    {
        s = "flowchart LR; click A \"http://example.com\"; A --> B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (g) {
            CHECK(g->click_count == 1);
            if (g->click_count == 1) {
                CHECK(g->clicks[0].target && strcmp(g->clicks[0].target, "A") == 0);
                CHECK(g->clicks[0].kind == MMD_CLICK_HREF);
                CHECK(g->clicks[0].url && strcmp(g->clicks[0].url, "http://example.com") == 0);
            }
            mmd_graph_free(g);
        }
    }
    {
        s = "flowchart LR; click Z \"http://example.com\"; A --> B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(g == NULL);
    }
    {
        s = "flowchart LR; A --> B; click A \"http://example.com\" \"tip\" \"_blank\" extra";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(g == NULL);
    }
    {
        s = "flowchart LR; A --> B; click A \"http://example.com\" \"tip;more\"";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (g) {
            CHECK(g->click_count == 1);
            if (g->click_count == 1) {
                CHECK(g->clicks[0].url && strcmp(g->clicks[0].url, "http://example.com") == 0);
                CHECK(g->clicks[0].tooltip && strcmp(g->clicks[0].tooltip, "tip;more") == 0);
            }
            mmd_graph_free(g);
        }
    }
    {
        s = "flowchart LR; A:::cls --> B; classDef cls fill:#f96";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (g) {
            CHECK(g->class_assignment_count == 1);
            if (g->class_assignment_count == 1) {
                CHECK(g->class_assignments[0].class_name && strcmp(g->class_assignments[0].class_name, "cls") == 0);
                CHECK(g->class_assignments[0].target && strcmp(g->class_assignments[0].target, "A") == 0);
            }
            CHECK(g->class_def_count == 1);
            if (g->class_def_count == 1) {
                CHECK(g->class_defs[0].name && strcmp(g->class_defs[0].name, "cls") == 0);
            }
            mmd_graph_free(g);
        }
    }
    {
        s = "flowchart TD; subgraph one [My Group]; A --> B; B --> C; end; one --> End; one@{ view: collapsed }";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (g) {
            CHECK(g->subgraph_count == 1);
            if (g->subgraph_count == 1) {
                CHECK(g->subgraphs[0].id && strcmp(g->subgraphs[0].id, "one") == 0);
                CHECK(g->subgraphs[0].label && strcmp(g->subgraphs[0].label, "My Group") == 0);
                CHECK(g->subgraphs[0].attribute_count == 1);
                if (g->subgraphs[0].attribute_count == 1) {
                    CHECK(g->subgraphs[0].attributes[0].key && strcmp(g->subgraphs[0].attributes[0].key, "view") == 0);
                    CHECK(g->subgraphs[0].attributes[0].value && strcmp(g->subgraphs[0].attributes[0].value, "collapsed") == 0);
                }
            }
            mmd_graph_free(g);
        }
    }
    {
        s = "---\ntitle: x\n---\nflowchart LR; A --> B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (g) {
            CHECK(g->frontmatter != NULL);
            if (g->frontmatter) {
                CHECK(strcmp(g->frontmatter, "---\ntitle: x\n---\n") == 0);
                CHECK(g->frontmatter_span.begin == 0);
                CHECK(g->frontmatter_span.end == strlen(g->frontmatter));
            }
            mmd_graph_free(g);
        }
    }
    {
        s = "---\ntitle: Today's plan\n---\nflowchart LR; A --> B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (g) mmd_graph_free(g);
    }
    {
        s = "---\nconfig: [{]}\n---\nflowchart LR; A --> B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_SYNTAX);
        if (g) mmd_graph_free(g);
    }
    {
        s = "---\n# comment\ntitle: x\n---\nflowchart LR; A --> B";
        st = run(s, strlen(s), &g, &d);
        CHECK(st == MMD_OK);
        if (g) mmd_graph_free(g);
    }
    {
        MmdDiagram *dg = NULL;
        const MmdSequence *seq = NULL;
        s = "sequenceDiagram\nparticipant A\nparticipant B\nalt cond\nA->>B: yes\nelse no\nB-->>A: no\nend\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        CHECK(dg != NULL);
        if (dg) {
            seq = mmd_diagram_sequence(dg);
            CHECK(seq != NULL);
            if (seq) {
                const char *else_label = NULL;
                for (size_t i = 0; i < seq->event_count; i++) {
                    if (seq->events[i].kind == MMD_SEQUENCE_ELSE) {
                        else_label = seq->events[i].label;
                        break;
                    }
                }
                CHECK(else_label != NULL);
                if (else_label) CHECK(strcmp(else_label, "no") == 0);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "\xEF\xBB\xBF" "---\r\ntitle: 会話\r\n---\r\n%% comment\r\n"
            "sequenceDiagram\r\nparticipant A\r\n  alt ok\r\nA->>B: hi\r\nelse no\r\nend\r\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        CHECK(dg != NULL);
        if (dg) {
            CHECK(mmd_diagram_kind(dg) == MMD_DIAGRAM_SEQUENCE);
            const MmdSequence *seq = mmd_diagram_sequence(dg);
            CHECK(seq != NULL);
            if (seq) {
                CHECK(seq->participant_count == 2);
                CHECK(seq->event_count == 4);
                if (seq->participant_count == 2 && seq->event_count == 4) {
                    const char *participant_id = strstr(s, "participant A") + strlen("participant ");
                    const char *block = strstr(s, "alt ok");
                    const char *message = strstr(s, "A->>B: hi");
                    CHECK(seq->participants[0].span.begin == (size_t)(participant_id - s));
                    CHECK(seq->participants[0].span.end == (size_t)(participant_id - s) + 1);
                    CHECK(seq->participants[1].span.begin == (size_t)(message - s) + strlen("A->>"));
                    CHECK(seq->participants[1].span.end == (size_t)(message - s) + strlen("A->>B"));
                    CHECK(seq->events[0].span.begin == (size_t)(block - s));
                    CHECK(seq->events[0].span.end == (size_t)(block - s) + strlen("alt ok"));
                    CHECK(seq->events[0].matching_start == SIZE_MAX);
                    CHECK(seq->events[0].matching_end == 3);
                    CHECK(seq->events[1].matching_start == SIZE_MAX);
                    CHECK(seq->events[1].matching_end == SIZE_MAX);
                    CHECK(seq->events[2].matching_start == 0);
                    CHECK(seq->events[2].matching_end == 3);
                    CHECK(seq->events[3].matching_start == 0);
                }
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "---\ntitle: 会話\n---\nsequenceDiagram\n  else no\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        CHECK(d.span.begin == (size_t)(strstr(s, "else no") - s));
        CHECK(d.span.end == strlen(s) - 1);
        mmd_diagram_free(dg);

        s = "---\ntitle: 会話\n---\n%%{init: {}}%%\nsequenceDiagram\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_UNSUPPORTED);
        CHECK(dg == NULL);
        CHECK(d.span.begin == (size_t)(strstr(s, "%%{") - s));
        CHECK(d.span.end == (size_t)(strstr(s, "}%%\n") - s) + strlen("}%%"));
        mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "sequenceDiagram\nparticipant A\nparticipant B\nalt cond\nA->>B: yes\nend;\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        CHECK(dg != NULL);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "sequenceDiagram\nparticipant A\nparticipant B\nalt cond\nA->>B: yes\nend junk\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        s = "sequenceDiagram\nactor A as \"Client\" junk\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdGraph *fg = NULL;
        s = "pieces\nA --> B";
        st = run(s, strlen(s), &fg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(fg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        s = "pieces\nA --> B";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        s = "piechart\nA --> B";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        s = "pie\nA --> B";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }

    {
        MmdDiagram *dg = NULL;
        s = "sequenceDiagram\nA->>B: first; B->>A: second\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdSequence *seq = mmd_diagram_sequence(dg);
            CHECK(seq != NULL);
            if (seq) {
                CHECK(seq->event_count == 2);
                if (seq->event_count >= 2) {
                    CHECK(seq->events[0].kind == MMD_SEQUENCE_MESSAGE);
                    CHECK(seq->events[1].kind == MMD_SEQUENCE_MESSAGE);
                    CHECK(seq->events[0].label && strcmp(seq->events[0].label, "first") == 0);
                    CHECK(seq->events[1].label && strcmp(seq->events[1].label, "second") == 0);
                    CHECK(seq->events[0].label_span.begin < seq->events[0].label_span.end);
                    CHECK(seq->events[1].label_span.begin < seq->events[1].label_span.end);
                }
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "stateDiagram-v2\nA --> B; B --> C\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdStateDiagram *sd = mmd_diagram_state(dg);
            CHECK(sd != NULL);
            if (sd) {
                CHECK(sd->transition_count == 2);
                CHECK(sd->state_count >= 3);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "stateDiagram-v2\nA --> B: go %% comment\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdStateDiagram *sd = mmd_diagram_state(dg);
            CHECK(sd != NULL);
            if (sd && sd->transition_count == 1) {
                const MmdStateTransition *tr = &sd->transitions[0];
                CHECK(tr->label && strcmp(tr->label, "go") == 0);
                CHECK(tr->label_span.begin < tr->label_span.end);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "sequenceDiagram\nA->>B: hi %% comment\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdSequence *seq = mmd_diagram_sequence(dg);
            CHECK(seq != NULL);
            if (seq && seq->event_count == 1) {
                CHECK(seq->events[0].label && strcmp(seq->events[0].label, "hi") == 0);
                CHECK(seq->events[0].label_span.begin < seq->events[0].label_span.end);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "sequenceDiagram\nA->>B: \"first; second\"\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdSequence *seq = mmd_diagram_sequence(dg);
            CHECK(seq != NULL);
            if (seq && seq->event_count == 1) {
                CHECK(seq->events[0].label && strcmp(seq->events[0].label, "first; second") == 0);
                CHECK(seq->events[0].label_span.begin < seq->events[0].label_span.end);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "sequenceDiagram\nA->>B: a < b\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdSequence *seq = mmd_diagram_sequence(dg);
            CHECK(seq != NULL);
            if (seq && seq->event_count == 1) {
                CHECK(seq->events[0].label && strcmp(seq->events[0].label, "a < b") == 0);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "sequenceDiagram\nA->>B: a<br/>b\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdSequence *seq = mmd_diagram_sequence(dg);
            CHECK(seq != NULL);
            if (seq && seq->event_count == 1) {
                CHECK(seq->events[0].label && strcmp(seq->events[0].label, "a\nb") == 0);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "sequenceDiagram\nA->>-B: inactive\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        s = "sequenceDiagram\nA->>+B: go\nB->>-A: back\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdSequence *seq = mmd_diagram_sequence(dg);
            CHECK(seq != NULL);
            if (seq) {
                CHECK(seq->event_count == 4);
                if (seq->event_count == 4) {
                    CHECK(seq->events[0].kind == MMD_SEQUENCE_MESSAGE);
                    CHECK(seq->events[1].kind == MMD_SEQUENCE_ACTIVATION_START);
                    CHECK(seq->events[2].kind == MMD_SEQUENCE_MESSAGE);
                    CHECK(seq->events[3].kind == MMD_SEQUENCE_ACTIVATION_END);
                }
            }
            mmd_diagram_free(dg);
        }
    }

    {
        MmdDiagram *dg = NULL;
        s = "sequenceDiagram\ncreate participant A\nA->>B: hi\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        s = "sequenceDiagram\nparticipant A\nA->>B: hi\ndestroy A\nA->>B: bye\nA->>B: later\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        s = "sequenceDiagram\nparticipant A; participant B\nA->>B: hi\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        s = "sequenceDiagram\nparticipant A as Alice<br/>Johnson\nA->>B: hi\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdSequence *seq = mmd_diagram_sequence(dg);
            CHECK(seq != NULL);
            if (seq && seq->participant_count > 0) {
                CHECK(seq->participants[0].display_name && strcmp(seq->participants[0].display_name, "Alice\nJohnson") == 0);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "stateDiagram-v2\nA --> B\nclass A missing\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        s = "stateDiagram-v2\nA --> B garbage\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        s = "stateDiagram-v2\n[*] --> S\nstate S <<history>>\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_UNSUPPORTED);
        CHECK(dg == NULL);
    }

    /* 設計適合の再レビュー（2026-12-24）受け入れ条件テスト */
    {
        MmdDiagram *dg = NULL;
        s = "gantt\n dateFormat YYYY-MM-DD\n axisFormat %Y %%\n title A; B\n section S\n task : 1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt != NULL);
            if (gt) {
                CHECK(gt->axis_format && strcmp(gt->axis_format, "%Y %%") == 0);
                CHECK(gt->meta.title && strcmp(gt->meta.title, "A; B") == 0);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\n dateFormat YYYY-MM-DD\n section S\n task : -1d, 2d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdGantt *gt = mmd_diagram_gantt(dg);
            CHECK(gt != NULL && gt->task_count == 1);
            if (gt && gt->task_count == 1) {
                CHECK(gt->tasks[0].start.kind == MMD_GANTT_EXPR_DATE);
                CHECK(gt->tasks[0].end.kind == MMD_GANTT_EXPR_DURATION);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\n dateFormat YYYY-MM-DD\n section S\n task : 1.d, 2d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) { const MmdGantt *gt = mmd_diagram_gantt(dg); CHECK(gt && gt->task_count == 1); if (gt && gt->task_count == 1) { CHECK(gt->tasks[0].start.kind == MMD_GANTT_EXPR_DATE); CHECK(gt->tasks[0].end.kind == MMD_GANTT_EXPR_DURATION); } mmd_diagram_free(dg); }
    }
    {
        MmdDiagram *dg = NULL;
        char buf[4200]; size_t n = (size_t)sprintf(buf, "gantt\n dateFormat YYYY-MM-DD\n section S\n task : ");
        memset(buf + n, '0', 4095); buf[n + 4095] = 'd'; buf[n + 4096] = '\n'; buf[n + 4097] = 0;
        st = mmd_parse_diagram(buf, strlen(buf), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        char buf[4200]; size_t n = (size_t)sprintf(buf, "gantt\n dateFormat YYYY-MM-DD\n section S\n task : ");
        memset(buf + n, '0', 4096); buf[n + 4096] = 'd'; buf[n + 4097] = '\n'; buf[n + 4098] = 0;
        st = mmd_parse_diagram(buf, strlen(buf), &dg, &d);
        CHECK(st == MMD_LIMIT);
        CHECK(dg == NULL); CHECK(d.span.begin == n && d.span.end == n + 4097);
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\nbar [1]\"a\\\nb\"]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\n title Valid\nbar [1]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) { const MmdXYChart *xy = mmd_diagram_xy(dg); CHECK(xy && xy->meta.title && strcmp(xy->meta.title, "Valid") == 0); mmd_diagram_free(dg); }
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\n title \"a,b\"\nbar [1]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) { const MmdXYChart *xy = mmd_diagram_xy(dg); CHECK(xy && xy->meta.title && strcmp(xy->meta.title, "a,b") == 0); mmd_diagram_free(dg); }
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\n title Too many words\nbar [1]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\n title a-->b\nbar [1]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        s = "xychart-beta\n title First\n title Second\nbar [1]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) { const MmdXYChart *xy = mmd_diagram_xy(dg); CHECK(xy && xy->meta.title && strcmp(xy->meta.title, "Second") == 0); mmd_diagram_free(dg); }
    }
    {
        MmdDiagram *dg = NULL;
        char buf[40000]; size_t n = (size_t)sprintf(buf, "xychart-beta\nx-axis [");
        for (int i = 0; i < 2048; i++) { n += (size_t)sprintf(buf + n, "%sC%d", i ? "," : "", i); }
        n += (size_t)sprintf(buf + n, "]\nbar [1]\n");
        st = mmd_parse_diagram(buf, strlen(buf), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) { const MmdXYChart *xy = mmd_diagram_xy(dg); CHECK(xy && xy->x_axis.category_count == 2048); mmd_diagram_free(dg); }
    }
    {
        MmdDiagram *dg = NULL;
        char buf[40000]; size_t n = (size_t)sprintf(buf, "xychart-beta\nx-axis [");
        for (int i = 0; i < 2049; i++) { n += (size_t)sprintf(buf + n, "%sC%d", i ? "," : "", i); }
        n += (size_t)sprintf(buf + n, "]\nbar [1]\n");
        st = mmd_parse_diagram(buf, strlen(buf), &dg, &d);
        CHECK(st == MMD_LIMIT);
        CHECK(dg == NULL);
    }

    /* Gantt signed duration acceptance tests */
    {
        MmdDiagram *dg = NULL;
        s = "gantt\n dateFormat YYYY-MM-DD\n section S\n task : 2024-01-01, 0d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) { const MmdGantt *gt = mmd_diagram_gantt(dg); CHECK(gt && gt->task_count == 1); if (gt && gt->task_count == 1) { CHECK(gt->tasks[0].end.kind == MMD_GANTT_EXPR_DURATION); CHECK(gt->tasks[0].end.duration_value == 0.0); CHECK(gt->tasks[0].end.duration_unit == MMD_GANTT_DURATION_DAY); } mmd_diagram_free(dg); }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\n dateFormat YYYY-MM-DD\n section S\n task : 2024-01-01, +0d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) { const MmdGantt *gt = mmd_diagram_gantt(dg); CHECK(gt && gt->task_count == 1); if (gt && gt->task_count == 1) { CHECK(gt->tasks[0].end.kind == MMD_GANTT_EXPR_DURATION); CHECK(gt->tasks[0].end.duration_value == 0.0); CHECK(gt->tasks[0].end.duration_unit == MMD_GANTT_DURATION_DAY); } mmd_diagram_free(dg); }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\n dateFormat YYYY-MM-DD\n section S\n task : 2024-01-01, -0d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) { const MmdGantt *gt = mmd_diagram_gantt(dg); CHECK(gt && gt->task_count == 1); if (gt && gt->task_count == 1) { CHECK(gt->tasks[0].end.kind == MMD_GANTT_EXPR_DURATION); CHECK(gt->tasks[0].end.duration_value == 0.0); CHECK(gt->tasks[0].end.duration_unit == MMD_GANTT_DURATION_DAY); } mmd_diagram_free(dg); }
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\n dateFormat YYYY-MM-DD\n section S\n task : 2024-01-01, -1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        char buf[1000];
        size_t n = (size_t)sprintf(buf, "gantt\n dateFormat YYYY-MM-DD\n section S\n A : ");
        size_t expr_begin = n;
        buf[n++] = '+';
        memset(buf + n, '9', 310);
        n += 310;
        buf[n++] = 'd';
        buf[n++] = '\n';
        buf[n] = 0;
        st = mmd_parse_diagram(buf, strlen(buf), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        CHECK(d.span.begin == expr_begin && d.span.end >= expr_begin + 311);
    }
    {
        MmdDiagram *dg = NULL;
        s = "gantt\n dateFormat YYYY-MM-DD\n section S\n task : 2024-01-01, +1d\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) { const MmdGantt *gt = mmd_diagram_gantt(dg); CHECK(gt && gt->task_count == 1); if (gt && gt->task_count == 1) { size_t expr_begin = strlen("gantt\n dateFormat YYYY-MM-DD\n section S\n task : 2024-01-01, "); CHECK(gt->tasks[0].end.kind == MMD_GANTT_EXPR_DURATION); CHECK(gt->tasks[0].end.duration_value == 1.0); CHECK(gt->tasks[0].end.duration_unit == MMD_GANTT_DURATION_DAY); CHECK(gt->tasks[0].end.span.begin == expr_begin && gt->tasks[0].end.span.end == expr_begin + 3); } mmd_diagram_free(dg); }
    }

    {
        const char *s =
            "erDiagram\n"
            "    subgraph title1\n"
            "        A1 ||--|| A2 : links\n"
            "    end\n"
            "\n"
            "    subgraph title2\n"
            "        B1 ||--|| B2 : links\n"
            "    end\n"
            "\n"
            "    subgraph title3\n"
            "        C1 ||--|| C2 : links\n"
            "    end\n"
            "\n"
            "    title1 ||--|| title2 : links\n"
            "    title2 ||--|| title3 : links\n"
            "    title2 ||--|| C2 : links\n";
        MmdDiagram *dg = NULL;
        MmdDiagnostic d = {0};
        MmdStatus st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdErDiagram *er = mmd_diagram_er(dg);
            CHECK(er != NULL);
            if (er) {
                CHECK(er->entity_count == 6);
                CHECK(er->subgraph_count == 3);
                CHECK(er->relation_count == 6);
                size_t t1 = (size_t)-1, t2 = (size_t)-1, t3 = (size_t)-1;
                for (size_t i = 0; i < er->subgraph_count; i++) {
                    if (er->subgraphs[i].id && strcmp(er->subgraphs[i].id, "title1") == 0) t1 = i;
                    if (er->subgraphs[i].id && strcmp(er->subgraphs[i].id, "title2") == 0) t2 = i;
                    if (er->subgraphs[i].id && strcmp(er->subgraphs[i].id, "title3") == 0) t3 = i;
                }
                CHECK(t1 != (size_t)-1 && t2 != (size_t)-1 && t3 != (size_t)-1);
                const char *want_ids[6] = {"A1", "A2", "B1", "B2", "C1", "C2"};
                for (size_t i = 0; i < 6 && i < er->entity_count; i++) {
                    CHECK(er->entities[i].id != NULL);
                    if (er->entities[i].id) CHECK(strcmp(er->entities[i].id, want_ids[i]) == 0);
                }
                for (size_t i = 0; i < er->entity_count; i++) {
                    if (!er->entities[i].id) continue;
                    if (strcmp(er->entities[i].id, "A1") == 0 || strcmp(er->entities[i].id, "A2") == 0) CHECK(er->entities[i].subgraph == t1);
                    else if (strcmp(er->entities[i].id, "B1") == 0 || strcmp(er->entities[i].id, "B2") == 0) CHECK(er->entities[i].subgraph == t2);
                    else if (strcmp(er->entities[i].id, "C1") == 0 || strcmp(er->entities[i].id, "C2") == 0) CHECK(er->entities[i].subgraph == t3);
                }
                for (size_t i = 0; i + 1 < er->entity_count; i++) {
                    CHECK(er->entities[i].first_span.begin < er->entities[i + 1].first_span.begin);
                }
                int ent_ent = 0, sub_sub = 0, sub_ent = 0;
                for (size_t i = 0; i < er->relation_count; i++) {
                    const MmdErRelation *r = &er->relations[i];
                    if (r->left_kind == MMD_ER_ENDPOINT_ENTITY && r->right_kind == MMD_ER_ENDPOINT_ENTITY) ent_ent++;
                    else if (r->left_kind == MMD_ER_ENDPOINT_SUBGRAPH && r->right_kind == MMD_ER_ENDPOINT_SUBGRAPH) sub_sub++;
                    else if ((r->left_kind == MMD_ER_ENDPOINT_SUBGRAPH && r->right_kind == MMD_ER_ENDPOINT_ENTITY) ||
                             (r->left_kind == MMD_ER_ENDPOINT_ENTITY && r->right_kind == MMD_ER_ENDPOINT_SUBGRAPH)) sub_ent++;
                }
                CHECK(ent_ent == 3);
                CHECK(sub_sub == 2);
                CHECK(sub_ent == 1);
            }
            mmd_diagram_free(dg);
        }
    }

    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d = {0};
        MmdStatus st;
        const char *s = "erDiagram\nendpoint\n";
        size_t len = strlen(s);
        st = mmd_parse_diagram(s, len, &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdErDiagram *er = mmd_diagram_er(dg);
            CHECK(er && er->entity_count == 1);
            if (er && er->entity_count == 1) {
                CHECK(er->entities[0].id && strcmp(er->entities[0].id, "endpoint") == 0);
            }
            mmd_diagram_free(dg);
        }
    }

    {
        const char *lf = "erDiagram\nA {\n int id\n}\n";
        const char *crlf = "erDiagram\r\nA {\r\n int id\r\n}\r\n";
        const char *cr = "erDiagram\rA {\r int id\r}\r";
        const char *mixed = "erDiagram\r\nA {\n int id\r}\r\n";
        const char *inputs[4] = {lf, crlf, cr, mixed};
        for (size_t vi = 0; vi < 4; vi++) {
            MmdDiagram *dg = NULL;
            MmdDiagnostic d = {0};
            MmdStatus st = mmd_parse_diagram(inputs[vi], strlen(inputs[vi]), &dg, &d);
            CHECK(st == MMD_OK);
            if (dg) {
                const MmdErDiagram *er = mmd_diagram_er(dg);
                CHECK(er != NULL);
                if (er) {
                    CHECK(er->entity_count == 1);
                    CHECK(er->attribute_count == 1);
                    if (er->attribute_count == 1) {
                        const MmdErAttribute *a = &er->attributes[0];
                        CHECK(a->type && strcmp(a->type, "int") == 0);
                        CHECK(a->name && strcmp(a->name, "id") == 0);
                        const char *tb = strstr(inputs[vi], "int");
                        const char *nb = strstr(inputs[vi], "id");
                        CHECK(tb != NULL && nb != NULL);
                        if (tb && nb) {
                            CHECK(a->type_span.begin == (size_t)(tb - inputs[vi]));
                            CHECK(a->type_span.end == (size_t)(tb - inputs[vi]) + 3);
                            CHECK(a->name_span.begin == (size_t)(nb - inputs[vi]));
                            CHECK(a->name_span.end == (size_t)(nb - inputs[vi]) + 2);
                        }
                    }
                }
                mmd_diagram_free(dg);
            }
        }
    }

    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nnote for A \"forward\"\nclass A\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdClassDiagram *cd = mmd_diagram_class(dg);
            CHECK(cd && cd->note_count == 1 && cd->node_count == 1);
            if (cd && cd->note_count == 1 && cd->node_count == 1) {
                CHECK(cd->notes[0].target == 0);
                CHECK(cd->nodes[0].id && strcmp(cd->nodes[0].id, "A") == 0);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nclass A\nnote for A \"back\"\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdClassDiagram *cd = mmd_diagram_class(dg);
            CHECK(cd && cd->note_count == 1 && cd->node_count == 1);
            if (cd && cd->note_count == 1 && cd->node_count == 1) CHECK(cd->notes[0].target == 0);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nnote for Missing \"x\"\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        CHECK(d.span.begin == 22 && d.span.end == 29);
    }

    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\ndirection LRclass A\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        CHECK(d.span.begin == 23 && d.span.end == 25);
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\ndirection LR class A\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        CHECK(d.span.begin == 26 && d.span.end > d.span.begin);
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\ndirection LR; class A\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdClassDiagram *cd = mmd_diagram_class(dg);
            CHECK(cd && cd->direction == MMD_LR);
            CHECK(cd && cd->node_count == 1);
            if (cd && cd->node_count == 1) CHECK(cd->nodes[0].id && strcmp(cd->nodes[0].id, "A") == 0);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\ndirection LR\n class A\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdClassDiagram *cd = mmd_diagram_class(dg);
            CHECK(cd && cd->direction == MMD_LR);
            CHECK(cd && cd->node_count == 1);
            if (cd && cd->node_count == 1) CHECK(cd->nodes[0].id && strcmp(cd->nodes[0].id, "A") == 0);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nnote \"plain\"\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdClassDiagram *cd = mmd_diagram_class(dg);
            CHECK(cd && cd->note_count == 1);
            if (cd && cd->note_count == 1) CHECK(cd->notes[0].target == (size_t)-1);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        size_t cap = (size_t)MMD_MAX_CLASS_ANNOTATION_NOTES_STYLE * 10u + 64u;
        char *buf = (char *)malloc(cap);
        CHECK(buf != NULL);
        if (buf) {
            size_t n = 0;
            memcpy(buf + n, "classDiagram\n", 13);
            n += 13;
            for (size_t i = 0; i < (size_t)MMD_MAX_CLASS_ANNOTATION_NOTES_STYLE; i++) {
                memcpy(buf + n, "note \"x\"\n", 9);
                n += 9;
            }
            buf[n] = 0;
            st = mmd_parse_diagram(buf, n, &dg, &d);
            CHECK(st == MMD_OK);
            CHECK(dg != NULL);
            if (dg) mmd_diagram_free(dg);
            dg = NULL;
            size_t ann = n;
            memcpy(buf + n, "class A <<x>>\n", 14);
            n += 14;
            buf[n] = 0;
            st = mmd_parse_diagram(buf, n, &dg, &d);
            CHECK(st == MMD_LIMIT);
            CHECK(dg == NULL);
            CHECK(d.span.begin >= ann && d.span.end <= ann + 14 && d.span.end > d.span.begin);
            free(buf);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nnamespace A {\n  namespace A {\n    class B\n  }\n}\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdClassDiagram *cd = mmd_diagram_class(dg);
            CHECK(cd && cd->namespace_count >= 2 && cd->node_count >= 1);
            if (cd && cd->namespace_count >= 2 && cd->node_count >= 1) {
                size_t ns = SIZE_MAX;
                for (size_t i = 0; i < cd->namespace_count; i++) {
                    if (cd->namespaces[i].path && strcmp(cd->namespaces[i].path, "A.A") == 0) { ns = i; break; }
                }
                CHECK(ns != SIZE_MAX);
                CHECK(cd->nodes[0].namespace_index == ns);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nnamespace A {\n  class B\n}\nnamespace C {\n  class B\n}\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nnamespace G {\n  A --> B\n}\nnamespace H {\n  class A\n}\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdClassDiagram *cd = mmd_diagram_class(dg);
            CHECK(cd && cd->namespace_count >= 2 && cd->node_count >= 2);
            if (cd && cd->namespace_count >= 2 && cd->node_count >= 2) {
                size_t g = SIZE_MAX, h = SIZE_MAX;
                for (size_t i = 0; i < cd->namespace_count; i++) {
                    if (cd->namespaces[i].path && strcmp(cd->namespaces[i].path, "G") == 0) g = i;
                    if (cd->namespaces[i].path && strcmp(cd->namespaces[i].path, "H") == 0) h = i;
                }
                CHECK(g != SIZE_MAX && h != SIZE_MAX);
                if (g != SIZE_MAX && h != SIZE_MAX) {
                    CHECK(cd->nodes[0].id && strcmp(cd->nodes[0].id, "A") == 0);
                    CHECK(cd->nodes[1].id && strcmp(cd->nodes[1].id, "B") == 0);
                    CHECK(cd->nodes[0].namespace_index == h);
                    CHECK(cd->nodes[1].namespace_index == g);
                    CHECK(cd->nodes[0].id_span.begin == 61 && cd->nodes[0].id_span.end == 62);
                }
            }
            mmd_diagram_free(dg);
        }
    }

    {
        MmdDiagram *dg = NULL; MmdDiagnostic d = {0}; MmdStatus st;
        const char *s = "classDiagram\nA --> B\nclass B\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdClassDiagram *cd = mmd_diagram_class(dg);
            CHECK(cd && cd->node_count == 2);
            if (cd && cd->node_count == 2) {
                CHECK(cd->nodes[1].id && strcmp(cd->nodes[1].id, "B") == 0);
                CHECK(cd->nodes[1].first_span.begin == 19 && cd->nodes[1].first_span.end == 20);
                CHECK(cd->nodes[1].id_span.begin == 27 && cd->nodes[1].id_span.end == 28);
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nA --> B\nnamespace H {\n  class A\n}\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdClassDiagram *cd = mmd_diagram_class(dg);
            CHECK(cd && cd->namespace_count >= 1 && cd->node_count >= 2);
            if (cd && cd->namespace_count >= 1 && cd->node_count >= 2) {
                size_t h = SIZE_MAX;
                for (size_t i = 0; i < cd->namespace_count; i++) {
                    if (cd->namespaces[i].path && strcmp(cd->namespaces[i].path, "H") == 0) { h = i; break; }
                }
                CHECK(h != SIZE_MAX);
                if (h != SIZE_MAX) {
                    CHECK(cd->nodes[0].id && strcmp(cd->nodes[0].id, "A") == 0);
                    CHECK(cd->nodes[0].namespace_index == h);
                }
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nclass A\nnamespace H {\n  class A\n}\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "erDiagram\nsubgraph parent\n  subgraph child\n  end\n  direction RL\nend\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdErDiagram *er = mmd_diagram_er(dg);
            CHECK(er && er->subgraph_count >= 2);
            if (er && er->subgraph_count >= 2) {
                size_t child = SIZE_MAX;
                for (size_t i = 0; i < er->subgraph_count; i++) {
                    if (er->subgraphs[i].id && strcmp(er->subgraphs[i].id, "child") == 0) { child = i; break; }
                }
                CHECK(child != SIZE_MAX);
                if (child != SIZE_MAX) {
                    CHECK(er->subgraphs[child].direction == MMD_RL);
                    CHECK(er->subgraphs[child].has_direction == 0);
                }
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "erDiagram\nS ||--|| C : ref\nsubgraph S\nA ||--|| B : owns\nend\nsubgraph T\nA {\n int id\n}\nB {\n string name\n}\nend\nC {\n int id\n}\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdErDiagram *er = mmd_diagram_er(dg);
            CHECK(er && er->entity_count == 3 && er->subgraph_count >= 2 && er->relation_count == 2 && er->attribute_count == 3);
            if (er && er->entity_count == 3 && er->subgraph_count >= 2 && er->relation_count == 2 && er->attribute_count == 3) {
                size_t sg = SIZE_MAX, tg = SIZE_MAX;
                for (size_t i = 0; i < er->subgraph_count; i++) {
                    if (er->subgraphs[i].id && strcmp(er->subgraphs[i].id, "S") == 0) sg = i;
                    if (er->subgraphs[i].id && strcmp(er->subgraphs[i].id, "T") == 0) tg = i;
                }
                CHECK(sg != SIZE_MAX && tg != SIZE_MAX);
                if (sg != SIZE_MAX && tg != SIZE_MAX) {
                    CHECK(er->entities[0].id && strcmp(er->entities[0].id, "C") == 0);
                    CHECK(er->entities[1].id && strcmp(er->entities[1].id, "A") == 0);
                    CHECK(er->entities[2].id && strcmp(er->entities[2].id, "B") == 0);
                    CHECK(er->entities[0].subgraph == SIZE_MAX);
                    CHECK(er->entities[1].subgraph == tg);
                    CHECK(er->entities[2].subgraph == tg);
                    CHECK(er->entities[1].first_span.begin < er->entities[1].declaration_span.begin);
                    CHECK(er->entities[1].id_span.begin < er->entities[1].declaration_span.begin);
                    CHECK(er->relations[0].left_kind == MMD_ER_ENDPOINT_SUBGRAPH && er->relations[0].left == sg);
                    CHECK(er->relations[0].right_kind == MMD_ER_ENDPOINT_ENTITY && er->relations[0].right == 0);
                    CHECK(er->relations[1].left_kind == MMD_ER_ENDPOINT_ENTITY && er->relations[1].left == 1);
                    CHECK(er->relations[1].right_kind == MMD_ER_ENDPOINT_ENTITY && er->relations[1].right == 2);
                    CHECK(er->attributes[0].owner == 1);
                    CHECK(er->attributes[1].owner == 2);
                    CHECK(er->attributes[2].owner == 0);
                }
            }
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nA : x; A : y\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdClassDiagram *cd = mmd_diagram_class(dg);
            CHECK(cd && cd->member_count == 2);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nclass A { int x }\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdClassDiagram *cd = mmd_diagram_class(dg);
            CHECK(cd && cd->member_count == 1);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nclass A { \"x;y\" }\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdClassDiagram *cd = mmd_diagram_class(dg);
            CHECK(cd && cd->member_count == 1);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nA : name)\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nclass A[\"missing bracket\"\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nclass A~B,C~\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_UNSUPPORTED);
        CHECK(dg == NULL);
        CHECK(d.span.begin == 20 && d.span.end == 25);
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nclass A~B,C\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
        CHECK(d.span.begin == 20 && d.span.end == 20);
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "erDiagram\nA B\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "erDiagram\nA {\n  int id PK,\n}\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_SYNTAX);
        CHECK(dg == NULL);
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\n`A` :::hot\nclassDef hot fill:red\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        const MmdClassDiagram *cd = dg ? mmd_diagram_class(dg) : NULL;
        CHECK(cd != NULL);
        if (cd) {
            CHECK(cd->style_assignment_count == 1);
            if (cd->style_assignment_count == 1) {
                CHECK(cd->style_assignments[0].target_index != (size_t)-1);
                CHECK(cd->style_assignments[0].class_def_index == 0);
                CHECK(cd->style_assignments[0].target != NULL);
                if (cd->style_assignments[0].target) {
                    CHECK(cd->style_assignments[0].target[0] == 'A');
                    CHECK(cd->style_assignments[0].target[1] == '\0');
                }
            }
        }
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nclassDef hot fill:\"a;b\"; A:::hot\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdClassDiagram *cd = mmd_diagram_class(dg);
            CHECK(cd && cd->class_def_count == 1 && cd->style_assignment_count == 1);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nclassDef hot fill:red; A:::hot\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdClassDiagram *cd = mmd_diagram_class(dg);
            CHECK(cd && cd->class_def_count == 1 && cd->style_assignment_count == 1);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "erDiagram\nclassDef hot fill:\"a;b\"; A ||--o{ B : has\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdErDiagram *ed = mmd_diagram_er(dg);
            CHECK(ed && ed->class_def_count == 1 && ed->relation_count == 1);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "erDiagram\nclassDef hot fill:red; A ||--o{ B : has\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        if (dg) {
            const MmdErDiagram *ed = mmd_diagram_er(dg);
            CHECK(ed && ed->class_def_count == 1 && ed->relation_count == 1);
            mmd_diagram_free(dg);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "erDiagram\nclassDef first fill:red\nclassDef last fill:blue\nA :::first ||--o{ B :::last : has\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        const MmdErDiagram *ed = dg ? mmd_diagram_er(dg) : NULL;
        CHECK(ed != NULL);
        if (ed) {
            CHECK(ed->style_assignment_count == 2);
            if (ed->style_assignment_count == 2) {
                CHECK(ed->style_assignments[0].class_name != NULL);
                CHECK(ed->style_assignments[0].target != NULL);
                CHECK(ed->style_assignments[0].target_index != (size_t)-1);
                CHECK(ed->style_assignments[0].class_def_index == 0);
                if (ed->style_assignments[0].class_name) CHECK(ed->style_assignments[0].class_name[0] == 'f');
                if (ed->style_assignments[0].target) {
                    CHECK(ed->style_assignments[0].target[0] == 'A');
                    CHECK(ed->style_assignments[0].target[1] == '\0');
                }
                CHECK(ed->style_assignments[1].class_name != NULL);
                CHECK(ed->style_assignments[1].target != NULL);
                CHECK(ed->style_assignments[1].target_index != (size_t)-1);
                CHECK(ed->style_assignments[1].class_def_index == 1);
                if (ed->style_assignments[1].class_name) CHECK(ed->style_assignments[1].class_name[0] == 'l');
                if (ed->style_assignments[1].target) {
                    CHECK(ed->style_assignments[1].target[0] == 'B');
                    CHECK(ed->style_assignments[1].target[1] == '\0');
                }
            }
        }
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "classDiagram\nA :::undefined\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        const MmdClassDiagram *cd = dg ? mmd_diagram_class(dg) : NULL;
        CHECK(cd != NULL);
        if (cd) {
            CHECK(cd->style_assignment_count == 1);
            if (cd->style_assignment_count == 1) {
                CHECK(cd->style_assignments[0].target_index != (size_t)-1);
                CHECK(cd->style_assignments[0].class_def_index == (size_t)-1);
            }
        }
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const char *s = "erDiagram\nA :::undefined\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        const MmdErDiagram *ed = dg ? mmd_diagram_er(dg) : NULL;
        CHECK(ed != NULL);
        if (ed) {
            CHECK(ed->style_assignment_count == 1);
            if (ed->style_assignment_count == 1) {
                CHECK(ed->style_assignments[0].target_index != (size_t)-1);
                CHECK(ed->style_assignments[0].class_def_index == (size_t)-1);
            }
        }
        if (dg) mmd_diagram_free(dg);
    }
    int check_diagram_file(const char *path, int expected_total, int expected_class, int expected_er);
    check_diagram_file("tests/class.md", 31, 31, 0);
    check_diagram_file("tests/entityRelationship.md", 23, 0, 23);
    int check_usecase_file(const char *path, int expected_total, int expected_usecase);
    check_usecase_file("tests/usecase.md", 22, 22);
    int check_tree_file(const char *path, int expected_total, int expected_treemap, int expected_treeview);
    check_tree_file("tests/treemap_treeview.md", 21, 8, 13);
    /* treemap_review_part23 */
      /* part30_review_tests */
    /* part36_review_tests */
    {
        MmdDiagram *dg = NULL;
        MmdStatus st;
        MmdDiagnostic d;
        const char *src;
        src = "treeView\n  root/\n  └── main.c\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) { const MmdTreeView *v = mmd_diagram_treeview(dg); CHECK(v && v->node_count == 2); if (v && v->node_count == 2) { CHECK(v->nodes[0].parent == MMD_TREE_NO_PARENT && v->nodes[0].depth == 0); CHECK(v->nodes[1].parent == 0 && v->nodes[1].depth == 1); } }
        mmd_diagram_free(dg);
        src = "treeView\n    └── src/\n        └── main.c\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) { const MmdTreeView *v = mmd_diagram_treeview(dg); CHECK(v && v->node_count == 2); if (v && v->node_count == 2) { CHECK(v->nodes[0].parent == MMD_TREE_NO_PARENT && v->nodes[0].depth == 0); CHECK(v->nodes[1].parent == 0 && v->nodes[1].depth == 1); } }
        mmd_diagram_free(dg);
        src = "treeView\n  root/\n└── main.c\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
        mmd_diagram_free(dg);
        src = "treeView\nroot/\n  accTitle.txt\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) { const MmdTreeView *v = mmd_diagram_treeview(dg); CHECK(v && v->node_count == 2); if (v && v->node_count == 2) { CHECK(v->nodes[0].parent == MMD_TREE_NO_PARENT && v->nodes[0].depth == 0); CHECK(v->nodes[1].parent == 0 && v->nodes[1].depth == 1); } }
        mmd_diagram_free(dg);
        {
            char big[400];
            size_t n = 0;
            const char *head = "treemap\n\"x\": 0.";
            strcpy(big, head); n = strlen(big);
            for (int i = 0; i < 350; i++) big[n++] = '0';
            big[n++] = '1';
            big[n++] = '\n';
            big[n] = '\0';
            st = mmd_parse_diagram(big, n, &dg, &d); CHECK(st == MMD_SYNTAX);
            mmd_diagram_free(dg);
        }
        src = "treemap\n\"x\": 0.0\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) { const MmdTreemap *t = mmd_diagram_treemap(dg); CHECK(t && t->node_count == 1 && t->nodes[0].value == 0.0); }
        mmd_diagram_free(dg);
    }

    /* part43_review_tests */
    /* part44_unit_tests */
    {
        MmdDiagram *dg = NULL;
        MmdStatus st;
        MmdDiagnostic d;
        const char *src;
        src = "treeView\nroot/\n  title Late\n  file\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) { const MmdTreeView *v = mmd_diagram_treeview(dg); CHECK(v && v->node_count == 2); }
        mmd_diagram_free(dg);
        src = "treemap\n'root'\n  title Late\n  'leaf': 1\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        mmd_diagram_free(dg);
        src = "treeView\nroot/\n  accDescr { unclosed\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
        mmd_diagram_free(dg);
    }

    /* part45_unit_tests */
    {
        MmdDiagram *dg = NULL;
        MmdStatus st;
        MmdDiagnostic d;
        const char *src;
        src = "treeView\n    root/\n\t└── main.c\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) { const MmdTreeView *v = mmd_diagram_treeview(dg); CHECK(v && v->node_count == 2); if (v && v->node_count == 2) { CHECK(v->nodes[0].parent == MMD_TREE_NO_PARENT && v->nodes[0].depth == 0); CHECK(v->nodes[1].parent == 0 && v->nodes[1].depth == 1); } }
        mmd_diagram_free(dg);
        src = "treeView\n\troot/\n    └── main.c\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) { const MmdTreeView *v = mmd_diagram_treeview(dg); CHECK(v && v->node_count == 2); if (v && v->node_count == 2) { CHECK(v->nodes[0].parent == MMD_TREE_NO_PARENT && v->nodes[0].depth == 0); CHECK(v->nodes[1].parent == 0 && v->nodes[1].depth == 1); } }
        mmd_diagram_free(dg);
        {
            char num[512];
            char src_buf[600];
            memset(num, '0', sizeof(num));
            num[0] = '0'; num[1] = '.';
            for (int i = 2; i < 325; i++) num[i] = '0';
            num[325] = '9';
            num[326] = '\0';
            snprintf(src_buf, sizeof(src_buf), "treemap\n'A': %s\n", num);
            st = mmd_parse_diagram(src_buf, strlen(src_buf), &dg, &d); CHECK(st == MMD_OK);
            if (st == MMD_OK) { const MmdTreemap *t = mmd_diagram_treemap(dg); CHECK(t && t->node_count == 1 && t->nodes[0].value > 0.0); }
            mmd_diagram_free(dg);
        }
        {
            char num[512];
            char src_buf[600];
            memset(num, '0', sizeof(num));
            num[0] = '0'; num[1] = '.';
            for (int i = 2; i < 352; i++) num[i] = '0';
            num[352] = '1';
            num[353] = '\0';
            snprintf(src_buf, sizeof(src_buf), "treemap\n'A': %s\n", num);
            st = mmd_parse_diagram(src_buf, strlen(src_buf), &dg, &d); CHECK(st == MMD_SYNTAX);
            mmd_diagram_free(dg);
        }
    }
    /* part52_ancestor_tab_tests */
    {
        MmdDiagram *dg = NULL;
        MmdStatus st;
        MmdDiagnostic d;
        const char *src;
        src = "treeView\n└── src/\n    └── main.c\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) { const MmdTreeView *v = mmd_diagram_treeview(dg); CHECK(v && v->node_count == 2); if (v && v->node_count == 2) { CHECK(v->nodes[0].parent == MMD_TREE_NO_PARENT && v->nodes[0].depth == 0); CHECK(v->nodes[1].parent == 0 && v->nodes[1].depth == 1); } }
        mmd_diagram_free(dg);
        src = "treeView\n└── src/\n\t└── main.c\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) { const MmdTreeView *v = mmd_diagram_treeview(dg); CHECK(v && v->node_count == 2); if (v && v->node_count == 2) { CHECK(v->nodes[0].parent == MMD_TREE_NO_PARENT && v->nodes[0].depth == 0); CHECK(v->nodes[1].parent == 0 && v->nodes[1].depth == 1); } }
        mmd_diagram_free(dg);
        src = "treeView\n└── src/\n  \t└── main.c\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) { const MmdTreeView *v = mmd_diagram_treeview(dg); CHECK(v && v->node_count == 2); if (v && v->node_count == 2) { CHECK(v->nodes[0].parent == MMD_TREE_NO_PARENT && v->nodes[0].depth == 0); CHECK(v->nodes[1].parent == 0 && v->nodes[1].depth == 1); } }
        mmd_diagram_free(dg);
    }

    /* part55_8_7_indent_tests */
    {
        MmdDiagram *dg = NULL;
        MmdStatus st;
        MmdDiagnostic d;
        const char *src;
        dg = NULL;
        src = "treeView\n  └── src/\n  \t  └── main.c\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) { const MmdTreeView *v = mmd_diagram_treeview(dg); CHECK(v && v->node_count == 2); if (v && v->node_count == 2) { CHECK(v->nodes[0].parent == MMD_TREE_NO_PARENT && v->nodes[0].depth == 0); CHECK(v->nodes[1].parent == 0 && v->nodes[1].depth == 1); } }
        mmd_diagram_free(dg);
        dg = NULL;
        src = "treeView\n  └── src/\n    \t└── main.c\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
        mmd_diagram_free(dg);
    }

    
      {
          MmdDiagram *dg = NULL;
          MmdStatus st;
          MmdDiagnostic d;
          const char *src;
          src = "treemap-beta %% comment\n\"leaf\": 1\n";
          st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
          if (st == MMD_OK) { const MmdTreemap *t = mmd_diagram_treemap(dg); CHECK(t && t->node_count == 1); if (t && t->node_count == 1) { CHECK(t->meta.header_span.begin == 0 && t->meta.header_span.end == 12); } }
          mmd_diagram_free(dg);
          src = "treeView%% comment\nfile\n";
          st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
          if (st == MMD_OK) { const MmdTreeView *v = mmd_diagram_treeview(dg); CHECK(v && v->node_count == 1); if (v && v->node_count == 1) { CHECK(v->meta.header_span.begin == 0 && v->meta.header_span.end == 8); } }
          mmd_diagram_free(dg);
          src = "treemap\n\"root\"\n    title Late\n    \"item\": 2\n";
          st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
          if (st == MMD_OK) { const MmdTreemap *t = mmd_diagram_treemap(dg); CHECK(t && t->node_count == 2); if (t && t->node_count == 2) { CHECK(t->meta.title && strcmp(t->meta.title, "Late") == 0); CHECK(t->nodes[0].parent == MMD_TREE_NO_PARENT && t->nodes[0].depth == 0); CHECK(t->nodes[1].parent == 0 && t->nodes[1].depth == 1); } }
          mmd_diagram_free(dg);
          src = "treeView\nroot/\n    title Late\n    main.c\n";
          st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
          if (st == MMD_OK) { const MmdTreeView *v = mmd_diagram_treeview(dg); CHECK(v && v->node_count == 2); if (v && v->node_count == 2) { CHECK(v->meta.title && strcmp(v->meta.title, "Late") == 0); CHECK(v->nodes[0].parent == MMD_TREE_NO_PARENT && v->nodes[0].depth == 0); CHECK(v->nodes[1].parent == 0 && v->nodes[1].depth == 1); } }
          mmd_diagram_free(dg);
          src = "treeView\n├── src/\n    title Late\n    └── main.c\n";
          st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
          if (st == MMD_OK) { const MmdTreeView *v = mmd_diagram_treeview(dg); CHECK(v && v->node_count == 2); if (v && v->node_count == 2) { CHECK(v->meta.title && strcmp(v->meta.title, "Late") == 0); CHECK(v->nodes[0].parent == MMD_TREE_NO_PARENT && v->nodes[0].depth == 0); CHECK(v->nodes[1].parent == 0 && v->nodes[1].depth == 1); } }
          mmd_diagram_free(dg);
          src = "treemap\n\"root\"\n    accTitle: A\n    accDescr: D\n    \"item\": 2\n";
          st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
          if (st == MMD_OK) { const MmdTreemap *t = mmd_diagram_treemap(dg); CHECK(t && t->node_count == 2); if (t && t->node_count == 2) { CHECK(t->meta.acc_title && strcmp(t->meta.acc_title, "A") == 0); CHECK(t->meta.acc_descr && strcmp(t->meta.acc_descr, "D") == 0); CHECK(t->nodes[1].parent == 0 && t->nodes[1].depth == 1); } }
          mmd_diagram_free(dg);
      }

    {
        MmdDiagram *dg = NULL;
        MmdStatus st;
        MmdDiagnostic d;
        const char *src;
        src = "treemap\n\"A\": 1,234.5\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            const MmdTreemap *t = mmd_diagram_treemap(dg);
            CHECK(t && t->node_count == 1);
            if (t && t->node_count == 1) {
                CHECK(t->nodes[0].kind == MMD_TREEMAP_LEAF);
                CHECK(t->nodes[0].value == 1234.5);
                CHECK(t->nodes[0].value_span.end - t->nodes[0].value_span.begin == 7);
                CHECK(memcmp(src + t->nodes[0].value_span.begin, "1,234.5", 7) == 0);
                CHECK(t->meta.header_span.begin == 0 && t->meta.header_span.end == 7);
            }
        }
        mmd_diagram_free(dg);
        src = "treemap\n\"A\": 1_234\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) { const MmdTreemap *t = mmd_diagram_treemap(dg); CHECK(t && t->node_count == 1 && t->nodes[0].value == 1234.0); }
        mmd_diagram_free(dg);
        src = "treemap\n\"A\": 1,2345\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX); CHECK(dg == NULL);
        mmd_diagram_free(dg);
        src = "treemap garbage\n\"node\"\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX); CHECK(dg == NULL);
        mmd_diagram_free(dg);
        src = "treeView-other\nnode\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st != MMD_OK); CHECK(dg == NULL);
        mmd_diagram_free(dg);
        src = "treemap\n\"node\"\n%%{init: {}}%%\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_UNSUPPORTED); CHECK(dg == NULL);
        mmd_diagram_free(dg);
        src = "treeView\nnode\n%%{init: {}}%%\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_UNSUPPORTED); CHECK(dg == NULL);
        mmd_diagram_free(dg);
        src = "treemap\n\"leaf\": 1\n  \"child\"\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX); CHECK(dg == NULL);
        CHECK(d.span.begin == (size_t)(strstr(src, "child") - src));
        mmd_diagram_free(dg);
        src = "treemap\n\"leaf\": 1:::cls\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            const MmdTreemap *t = mmd_diagram_treemap(dg);
            CHECK(t && t->node_count == 1);
            if (t && t->node_count == 1) {
                CHECK(t->nodes[0].class_name && strcmp(t->nodes[0].class_name, "cls") == 0);
                CHECK(t->nodes[0].class_span.begin == (size_t)(strstr(src, "cls") - src));
                CHECK(t->nodes[0].class_span.end == t->nodes[0].class_span.begin + 3);
                CHECK(t->nodes[0].span.end == t->nodes[0].class_span.end);
            }
        }
        mmd_diagram_free(dg);
        src = "treeView\nsrc/\n├── index.ts\n└── utils.ts\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            const MmdTreeView *v = mmd_diagram_treeview(dg);
            CHECK(v && v->node_count == 3);
            if (v && v->node_count == 3) {
                CHECK(v->nodes[0].parent == MMD_TREE_NO_PARENT && v->nodes[0].depth == 0);
                CHECK(v->nodes[1].parent == 0 && v->nodes[1].depth == 1);
                CHECK(v->nodes[2].parent == 0 && v->nodes[2].depth == 1);
                CHECK(v->nodes[1].label && strcmp(v->nodes[1].label, "index.ts") == 0);
                CHECK(v->nodes[1].label_span.end - v->nodes[1].label_span.begin == 8);
                CHECK(v->meta.header_span.begin == 0 && v->meta.header_span.end == 8);
                CHECK(d.span.begin == 0 && d.span.end == 0 && d.message == NULL);
            }
        }
        mmd_diagram_free(dg);
    }


    void check_usecase_model(void);
    check_usecase_model();

    void check_usecase_operator(void);
    check_usecase_operator();

    void check_usecase_review(void);
    check_usecase_review();

    /* part59_block_packet_unit_tests */
    {
        MmdDiagram *dg = NULL;
        MmdStatus st;
        MmdDiagnostic d;
        const char *src;
        src = "block-beta\ncolumns 1\n  a b\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(mmd_diagram_kind(dg) == MMD_DIAGRAM_BLOCK);
            const MmdBlockDiagram *b = mmd_diagram_block(dg);
            CHECK(b && b->item_count == 2);
            CHECK(mmd_diagram_packet(dg) == NULL);
        }
        mmd_diagram_free(dg);
        src = "block\ncolumns 1\n  a b\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            const MmdBlockDiagram *b = mmd_diagram_block(dg);
            CHECK(b && b->item_count == 2);
        }
        mmd_diagram_free(dg);
        src = "block-beta\ncolumns 1\n  db((\"DB\"))\n  block:ID\n    A\n    B[\"wide\"]\n    C\n  end\n  D\n  ID --> D\n  C --> D\n  style B fill:#969\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            const MmdBlockDiagram *b = mmd_diagram_block(dg);
            if (b) {
                CHECK(b->item_count == 6);
                CHECK(b->edge_count == 2);
                CHECK(b->style_count == 1);
                CHECK(b->root_columns.has_spec == 1 && b->root_columns.count == 1);
                CHECK(b->items[0].shape == MMD_CIRCLE);
                CHECK(strcmp(b->items[1].id, "ID") == 0);
                CHECK(b->items[2].parent == 1);
                CHECK(b->edges[0].from == 1 && b->edges[0].to == 5);
                CHECK(b->edges[1].from == 4 && b->edges[1].to == 5);
                CHECK(b->styles[0].kind == MMD_BLOCK_STYLE_STYLE);
                CHECK(strcmp(b->styles[0].target, "B") == 0);
            }
        }
        mmd_diagram_free(dg);
        src = "packet-beta\n0-15: \"Source Port\"\n16-31: \"Destination Port\"\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(mmd_diagram_kind(dg) == MMD_DIAGRAM_PACKET);
            const MmdPacketDiagram *p = mmd_diagram_packet(dg);
            if (p) {
                CHECK(p->field_count == 2);
                CHECK(p->total_bits == 32);
                CHECK(p->fields[0].spec == MMD_PACKET_SPEC_ABSOLUTE);
                CHECK(p->fields[0].start_bit == 0);
                CHECK(p->fields[0].end_bit == 15);
                CHECK(p->fields[0].bit_count == 16);
                CHECK(strcmp(p->fields[0].label, "Source Port") == 0);
            }
            CHECK(mmd_diagram_block(dg) == NULL);
        }
        mmd_diagram_free(dg);
        src = "packet\n0-15: \"a\"\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            const MmdPacketDiagram *p = mmd_diagram_packet(dg);
            CHECK(p && p->field_count == 1);
        }
        mmd_diagram_free(dg);
        src = "blockx\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st != MMD_OK);
        mmd_diagram_free(dg);
    }

    /* radar_venn_unit_tests */
    {
        MmdDiagram *dg = NULL;
        MmdStatus st;
        MmdDiagnostic d;
        const char *src;
        src = "radar\n  axis m[\"Math\"], s[\"Science\"]\n  curve a[\"Alice\"]{85,90}\n  max 100\n  min 0\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(mmd_diagram_kind(dg) == MMD_DIAGRAM_RADAR);
            const MmdRadarDiagram *r = mmd_diagram_radar(dg);
            CHECK(r && r->axis_count == 2 && r->curve_count == 1);
            if (r) {
                CHECK(strcmp(r->axes[0].id, "m") == 0);
                CHECK(r->axes[0].label && strcmp(r->axes[0].label, "Math") == 0);
                CHECK(r->curves[0].value_count == 2);
                CHECK(r->curves[0].values[0].axis_index == 0);
                CHECK(r->curves[0].values[1].axis_index == 1);
                CHECK(r->options.max_set && r->options.max == 100.0);
                CHECK(r->options.min_set && r->options.min == 0.0);
            }
            CHECK(mmd_diagram_venn(dg) == NULL);
        }
        mmd_diagram_free(dg);
        src = "radar\n  axis A, B\n  curve c{B:2, A:1}\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            const MmdRadarDiagram *r = mmd_diagram_radar(dg);
            CHECK(r && r->curves[0].value_kind == MMD_RADAR_VALUE_NAMED);
            if (r && r->curve_count == 1 && r->curves[0].value_count == 2) {
                CHECK(r->curves[0].values[0].axis_index == 0 && r->curves[0].values[0].value == 1.0);
                CHECK(r->curves[0].values[1].axis_index == 1 && r->curves[0].values[1].value == 2.0);
            }
        }
        mmd_diagram_free(dg);
        src = "radar\n  axis A, B\n  curve c{1}\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st != MMD_OK);
        mmd_diagram_free(dg);
        src = "venn\n  set Frontend\n  set Backend\n  union Frontend,Backend[\"APIs\"]\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            CHECK(mmd_diagram_kind(dg) == MMD_DIAGRAM_VENN);
            const MmdVennDiagram *v = mmd_diagram_venn(dg);
            CHECK(v && v->set_count == 2 && v->region_count == 1);
            if (v) {
                CHECK(strcmp(v->sets[0].id, "Frontend") == 0);
                CHECK(v->regions[0].label && strcmp(v->regions[0].label, "APIs") == 0);
                CHECK(v->regions[0].member_count == 2);
                CHECK(v->regions[0].members[0] == 0);
                CHECK(v->regions[0].members[1] == 1);
            }
            CHECK(mmd_diagram_radar(dg) == NULL);
        }
        mmd_diagram_free(dg);
        src = "venn\n  set A[\"Alpha\"]:20\n    text A1[\"React\"]\n  set B[\"Beta\"]:12\n  union A,B[\"AB\"]:3\n  style A fill:#ff6b6b\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
        if (st == MMD_OK) {
            const MmdVennDiagram *v = mmd_diagram_venn(dg);
            CHECK(v && v->set_count == 2 && v->region_count == 1 && v->text_count == 1 && v->style_count == 1);
            if (v) {
                CHECK(v->sets[0].size_set && v->sets[0].size == 20.0);
                CHECK(v->sets[1].size_set && v->sets[1].size == 12.0);
                CHECK(v->regions[0].member_count == 2 && v->regions[0].members[0] == 0 && v->regions[0].members[1] == 1);
                CHECK(v->texts[0].parent_kind == MMD_VENN_TARGET_SET && v->texts[0].parent_index == 0);
                CHECK(v->styles[0].target_kind == MMD_VENN_TARGET_SET && v->styles[0].target_index == 0);
                CHECK(v->styles[0].body && strcmp(v->styles[0].body, "fill:#ff6b6b") == 0);
            }
        }
        mmd_diagram_free(dg);
        src = "venn\n  union A,B\n";
        st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st != MMD_OK);
        mmd_diagram_free(dg);
        {
            MmdGraph *g = NULL;
            src = "venn-beta\n  set A\n";
            st = mmd_parse(src, strlen(src), &g, &d); CHECK(st == MMD_UNSUPPORTED); mmd_graph_free(g);
            src = "venn\n  set A\n";
            st = mmd_parse(src, strlen(src), &g, &d); CHECK(st == MMD_UNSUPPORTED); mmd_graph_free(g);
            src = "venn:\n  set A\n";
            st = mmd_parse(src, strlen(src), &g, &d); CHECK(st == MMD_SYNTAX); mmd_graph_free(g);
            src = "venn-beta:\n  set A\n";
            st = mmd_parse(src, strlen(src), &g, &d); CHECK(st == MMD_SYNTAX); mmd_graph_free(g);
            src = "venn :\n  set A\n";
            st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX); mmd_diagram_free(dg);
            st = mmd_parse(src, strlen(src), &g, &d); CHECK(st == MMD_SYNTAX); mmd_graph_free(g);
            src = "venn-beta\t:\n  set A\n";
            st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX); mmd_diagram_free(dg);
            st = mmd_parse(src, strlen(src), &g, &d); CHECK(st == MMD_SYNTAX); mmd_graph_free(g);
            src = "radar-beta\n  axis A\n  curve c{1}\n";
            st = mmd_parse(src, strlen(src), &g, &d); CHECK(st == MMD_UNSUPPORTED); mmd_graph_free(g);
            src = "radar\n  axis A\n  curve c{1}\n";
            st = mmd_parse(src, strlen(src), &g, &d); CHECK(st == MMD_UNSUPPORTED); mmd_graph_free(g);
            src = "radar:\n  axis A\n  curve c{1}\n";
            st = mmd_parse(src, strlen(src), &g, &d); CHECK(st == MMD_UNSUPPORTED); mmd_graph_free(g);
            src = "radar-beta:\n  axis A\n  curve c{1}\n";
            st = mmd_parse(src, strlen(src), &g, &d); CHECK(st == MMD_UNSUPPORTED); mmd_graph_free(g);
        }
        {
            const MmdRadarDiagram *r = NULL;
            const MmdVennDiagram *v2 = NULL;
            src = "radar\n  axis A\n  curve c{1}\n  showLegend false\n";
            st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
            r = mmd_diagram_radar(dg);
            CHECK(r && r->axis_count == 1 && r->axes[0].label && strcmp(r->axes[0].label, "A") == 0);
            CHECK(r && r->axes[0].label_span.begin == 0 && r->axes[0].label_span.end == 0);
            CHECK(r && r->curve_count == 1 && r->curves[0].label && strcmp(r->curves[0].label, "c") == 0);
            CHECK(r && r->curves[0].label_span.begin == 0 && r->curves[0].label_span.end == 0);
            CHECK(r && r->options.show_legend_set && !r->options.show_legend);
            CHECK(r && r->options.show_legend_span.begin < r->options.show_legend_span.end && r->options.show_legend_span.end - r->options.show_legend_span.begin == 5);
            CHECK(r && src[r->options.show_legend_span.begin] == 'f' && src[r->options.show_legend_span.end - 1] == 'e');
            mmd_diagram_free(dg);

            src = "venn\n  set A\n  text t\n";
            st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
            v2 = mmd_diagram_venn(dg);
            CHECK(v2 && v2->set_count == 1 && v2->sets[0].label && strcmp(v2->sets[0].label, "A") == 0);
            CHECK(v2 && v2->sets[0].label_span.begin == 0 && v2->sets[0].label_span.end == 0);
            CHECK(v2 && v2->text_count == 1 && v2->texts[0].label && strcmp(v2->texts[0].label, "t") == 0);
            CHECK(v2 && v2->texts[0].label_span.begin == 0 && v2->texts[0].label_span.end == 0);
            mmd_diagram_free(dg);

            src = "venn\n  set A\n  style A fill:red\n  style A color:blue\n";
            st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_OK);
            v2 = mmd_diagram_venn(dg);
            CHECK(v2 && v2->style_count == 2);
            CHECK(v2 && v2->styles[0].target_kind == MMD_VENN_TARGET_SET && v2->styles[0].target_index == 0);
            CHECK(v2 && v2->styles[1].target_kind == MMD_VENN_TARGET_SET && v2->styles[1].target_index == 0);
            mmd_diagram_free(dg);

            src = "venn\n  set A\n  style A,A fill:red\n";
            st = mmd_parse_diagram(src, strlen(src), &dg, &d); CHECK(st == MMD_SYNTAX);
            mmd_diagram_free(dg);
        }
    }

    #include "tests/c4_kanban_unit_tests.inc"

    printf(failures ? "FAIL\n" : "OK\n");
    #include "tests/block_review_unit_tests.inc"
return failures ? 1 : 0;
}

static char *read_file_all(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = (char *)malloc(sz > 0 ? (size_t)sz : 1);
    if (!b) { fclose(f); return NULL; }
    *len = fread(b, 1, sz > 0 ? (size_t)sz : 0, f);
    fclose(f);
    return b;
}

static int is_fence_line(const char *s, size_t n) {
    size_t i = 0;
    while (i < n && (s[i] == ' ' || s[i] == '\t')) i++;
    if (n - i < 3 || memcmp(s + i, "```", 3) != 0) return 0;
    i += 3;
    if (i == n) return 1;
    return s[i] == ' ' || s[i] == '\t' || s[i] == '\r';
}

static int is_mermaid_fence(const char *s, size_t n) {
    size_t i = 0;
    while (i < n && (s[i] == ' ' || s[i] == '\t')) i++;
    if (n - i < 3 || memcmp(s + i, "```", 3) != 0) return 0;
    i += 3;
    while (i < n && (s[i] == ' ' || s[i] == '\t')) i++;
    if (n - i < 7 || memcmp(s + i, "mermaid", 7) != 0) return 0;
    i += 7;
    if (i == n) return 1;
    return s[i] == ' ' || s[i] == '\t' || s[i] == '\r';
}

int check_tree_file(const char *path, int expected_total, int expected_treemap, int expected_treeview) {
    size_t len = 0;
    char *buf = read_file_all(path, &len);
    if (!buf) { CHECK(0); return 1; }
    size_t pos = 0, total = 0, ok = 0, tm = 0, tv = 0;
    char *block = NULL;
    size_t blen = 0, bcap = 0;
    int in = 0;
    while (pos < len) {
        size_t e = pos;
        while (e < len && buf[e] != '\n') e++;
        size_t ll = e - pos;
        if (!in) {
            if (is_mermaid_fence(buf + pos, ll)) { in = 1; blen = 0; }
        } else {
            if (is_fence_line(buf + pos, ll)) {
                total++;
                MmdDiagram *dg = NULL;
                MmdDiagnostic d = {0};
                MmdStatus st = mmd_parse_diagram(block ? block : "", blen, &dg, &d);
                printf("file %s block %zu st=%d kind=%d msg=%s\n", path, total, (int)st, dg ? (int)mmd_diagram_kind(dg) : -1, d.message ? d.message : "");
                if (st == MMD_OK && dg) {
                    ok++;
                    MmdDiagramKind k = mmd_diagram_kind(dg);
                    if (k == MMD_DIAGRAM_TREEMAP) tm++;
                    else if (k == MMD_DIAGRAM_TREEVIEW) tv++;
                }
                if (dg) mmd_diagram_free(dg);
                in = 0;
            } else {
                size_t add = ll;
                if (add && buf[pos + add - 1] == '\r') add--;
                if (blen + add + 1 > bcap) {
                    size_t nc = bcap ? bcap * 2 : 1024;
                    while (nc < blen + add + 1) nc *= 2;
                    char *nb = (char *)realloc(block, nc);
                    if (!nb) { free(buf); CHECK(0); return 1; }
                    block = nb;
                    bcap = nc;
                }
                memcpy(block + blen, buf + pos, add);
                block[blen + add] = '\n';
                blen += add + 1;
            }
        }
        pos = e + (e < len ? 1 : 0);
    }
    if (in) {
        total++;
        MmdDiagram *dg = NULL;
        MmdDiagnostic d = {0};
        MmdStatus st = mmd_parse_diagram(block ? block : "", blen, &dg, &d);
        if (st == MMD_OK && dg) {
            ok++;
            MmdDiagramKind k = mmd_diagram_kind(dg);
            if (k == MMD_DIAGRAM_TREEMAP) tm++;
            else if (k == MMD_DIAGRAM_TREEVIEW) tv++;
        }
        if (dg) mmd_diagram_free(dg);
    }
    free(block);
    free(buf);
    CHECK(total == (size_t)expected_total);
    CHECK(ok == (size_t)expected_total);
    CHECK(tm == (size_t)expected_treemap);
    CHECK(tv == (size_t)expected_treeview);
    return 0;
}

int check_diagram_file(const char *path, int expected_total, int expected_class, int expected_er) {
    size_t len = 0;
    char *buf = read_file_all(path, &len);
    if (!buf) { CHECK(0); return 1; }
    size_t pos = 0, total = 0, ok = 0, cls = 0, er = 0;
    char *block = NULL;
    size_t blen = 0, bcap = 0;
    int in = 0;
    while (pos < len) {
        size_t e = pos;
        while (e < len && buf[e] != '\n') e++;
        size_t ll = e - pos;
        if (!in) {
            if (is_mermaid_fence(buf + pos, ll)) { in = 1; blen = 0; }
        } else {
            if (is_fence_line(buf + pos, ll)) {
                total++;
                MmdDiagram *dg = NULL;
                MmdDiagnostic d = {0};
                MmdStatus st = mmd_parse_diagram(block ? block : "", blen, &dg, &d);
                printf("file %s block %zu st=%d kind=%d msg=%s\n", path, total, (int)st, dg ? (int)mmd_diagram_kind(dg) : -1, d.message ? d.message : "");
                if (st == MMD_OK && dg) {
                    ok++;
                    MmdDiagramKind k = mmd_diagram_kind(dg);
                    if (k == MMD_DIAGRAM_CLASS) cls++;
                    else if (k == MMD_DIAGRAM_ER) er++;
                }
                if (dg) mmd_diagram_free(dg);
                in = 0;
            } else {
                size_t add = ll;
                if (add && buf[pos + add - 1] == '\r') add--;
                if (blen + add + 1 > bcap) {
                    size_t nc = bcap ? bcap * 2 : 1024;
                    while (nc < blen + add + 1) nc *= 2;
                    char *nb = (char *)realloc(block, nc);
                    if (!nb) { free(buf); CHECK(0); return 1; }
                    block = nb;
                    bcap = nc;
                }
                memcpy(block + blen, buf + pos, add);
                block[blen + add] = '\n';
                blen += add + 1;
            }
        }
        pos = e + (e < len ? 1 : 0);
    }
    if (in) {
        total++;
        MmdDiagram *dg = NULL;
        MmdDiagnostic d = {0};
        MmdStatus st = mmd_parse_diagram(block ? block : "", blen, &dg, &d);
        if (st == MMD_OK && dg) {
            ok++;
            MmdDiagramKind k = mmd_diagram_kind(dg);
            if (k == MMD_DIAGRAM_CLASS) cls++;
            else if (k == MMD_DIAGRAM_ER) er++;
        }
        if (dg) mmd_diagram_free(dg);
    }
    free(block);
    free(buf);
    CHECK(total == (size_t)expected_total);
    CHECK(ok == (size_t)expected_total);
    CHECK(cls == (size_t)expected_class);
    CHECK(er == (size_t)expected_er);
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        char id[65];
        char *src = (char *)malloc(128);
        CHECK(src != NULL);
        if (src) {
            memset(id, 'a', 63); id[63] = 0;
            snprintf(src, 128, "classDiagram\nclass %s\n", id);
            st = mmd_parse_diagram(src, strlen(src), &dg, &d);
            CHECK(st == MMD_OK);
            if (dg) mmd_diagram_free(dg);
            dg = NULL;
            memset(id, 'a', 64); id[64] = 0;
            snprintf(src, 128, "classDiagram\nclass %s\n", id);
            st = mmd_parse_diagram(src, strlen(src), &dg, &d);
            CHECK(st == MMD_LIMIT);
            CHECK(d.span.end > d.span.begin);
            if (dg) mmd_diagram_free(dg);
            dg = NULL;
            memset(id, 'a', 63); id[63] = 0;
            snprintf(src, 128, "erDiagram\n%s {\n}\n", id);
            st = mmd_parse_diagram(src, strlen(src), &dg, &d);
            CHECK(st == MMD_OK);
            if (dg) mmd_diagram_free(dg);
            dg = NULL;
            memset(id, 'a', 64); id[64] = 0;
            snprintf(src, 128, "erDiagram\n%s {\n}\n", id);
            st = mmd_parse_diagram(src, strlen(src), &dg, &d);
            CHECK(st == MMD_LIMIT);
            CHECK(d.span.end > d.span.begin);
            if (dg) mmd_diagram_free(dg);
            free(src);
        }
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        char *src = (char *)malloc(4200);
        char *body = (char *)malloc(4098);
        CHECK(src != NULL && body != NULL);
        if (src && body) {
            memset(body, 'a', 4096); body[4096] = 0;
            snprintf(src, 4200, "classDiagram\nclass A\nnote for A \"%s\"\n", body);
            st = mmd_parse_diagram(src, strlen(src), &dg, &d);
            CHECK(st == MMD_OK);
            if (dg) mmd_diagram_free(dg);
            dg = NULL;
            body[4096] = 'a'; body[4097] = 0;
            snprintf(src, 4200, "classDiagram\nclass A\nnote for A \"%s\"\n", body);
            st = mmd_parse_diagram(src, strlen(src), &dg, &d);
            CHECK(st == MMD_LIMIT);
            CHECK(d.span.end > d.span.begin);
            if (dg) mmd_diagram_free(dg);
        }
        free(src);
        free(body);
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d;
        MmdStatus st;
        const MmdClassDiagram *cd = NULL;
        const MmdErDiagram *ed = NULL;
        const char *s = "classDiagram\nclass A[\"x<br>y\"]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        cd = dg ? mmd_diagram_class(dg) : NULL;
        CHECK(cd && cd->node_count == 1 && cd->nodes[0].label && strcmp(cd->nodes[0].label, "x\ny") == 0);
        if (dg) mmd_diagram_free(dg);
        dg = NULL;
        s = "classDiagram\nclass A[\"`x<br>y`\"]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        cd = dg ? mmd_diagram_class(dg) : NULL;
        CHECK(cd && cd->node_count == 1 && cd->nodes[0].label && strstr(cd->nodes[0].label, "<br>") != NULL);
        if (dg) mmd_diagram_free(dg);
        dg = NULL;
        s = "erDiagram\nA ||--|| B : \"x<br>y\"\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        ed = dg ? mmd_diagram_er(dg) : NULL;
        CHECK(ed && ed->relation_count == 1 && ed->relations[0].label && strcmp(ed->relations[0].label, "x\ny") == 0);
        if (dg) mmd_diagram_free(dg);
        dg = NULL;
        s = "erDiagram\nA {\n int id \"x<br>y\"\n}\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        ed = dg ? mmd_diagram_er(dg) : NULL;
        CHECK(ed && ed->attribute_count == 1 && ed->attributes[0].comment && strcmp(ed->attributes[0].comment, "x\ny") == 0);
        if (dg) mmd_diagram_free(dg);
        dg = NULL;
        s = "erDiagram\n\"A<br>B\" {\n}\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        ed = dg ? mmd_diagram_er(dg) : NULL;
        CHECK(ed && ed->entity_count == 1 && ed->entities[0].id && strcmp(ed->entities[0].id, "A<br>B") == 0);
        if (dg) mmd_diagram_free(dg);
    }

    {
        MmdDiagram *dg = NULL; MmdDiagnostic d = {0}; MmdStatus st;
        const char *s = "classDiagram\nclass A[\"`x<br>``code<br>``y`\"]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        const MmdClassDiagram *cd = dg ? mmd_diagram_class(dg) : NULL;
        CHECK(cd && cd->node_count == 1);
        if (cd && cd->node_count == 1) {
            CHECK(cd->nodes[0].label && strstr(cd->nodes[0].label, "x\n") != NULL);
            CHECK(cd->nodes[0].label && strstr(cd->nodes[0].label, "x<br>") == NULL);
            CHECK(cd->nodes[0].label && strstr(cd->nodes[0].label, "code<br>") != NULL);
            CHECK(cd->nodes[0].label_span.begin < cd->nodes[0].label_span.end);
            CHECK(cd->nodes[0].label_span.end <= strlen(s));
            const char *found_out = strstr(s + cd->nodes[0].label_span.begin, "x<br>");
            CHECK(found_out != NULL && found_out < s + cd->nodes[0].label_span.end);
            const char *found_in = strstr(s + cd->nodes[0].label_span.begin, "code<br>");
            CHECK(found_in != NULL && found_in < s + cd->nodes[0].label_span.end);
        }
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL; MmdDiagnostic d = {0}; MmdStatus st;
        const char *s = "classDiagram\nnamespace NS {\nclass A\n}\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        const MmdClassDiagram *cd = dg ? mmd_diagram_class(dg) : NULL;
        CHECK(cd && cd->namespace_count == 1);
        if (cd && cd->namespace_count == 1) {
            const char *close = strstr(s, "}");
            CHECK(close != NULL);
            if (close) CHECK(cd->namespaces[0].declaration_span.end == (size_t)(close - s + 1));
        }
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL; MmdDiagnostic d = {0}; MmdStatus st;
        const char *s = "erDiagram\nsubgraph S\nA\nend\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        const MmdErDiagram *ed = dg ? mmd_diagram_er(dg) : NULL;
        CHECK(ed && ed->subgraph_count == 1);
        if (ed && ed->subgraph_count == 1) {
            const char *close = strstr(s, "end");
            CHECK(close != NULL);
            if (close) CHECK(ed->subgraphs[0].span.end == (size_t)(close - s + 3));
        }
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL; MmdDiagnostic d = {0}; MmdStatus st;
        char id[65]; memset(id, 'a', 64); id[64] = 0;
        char src[128];
        id[63] = 0;
        snprintf(src, sizeof(src), "classDiagram\nclass %s\n", id);
        st = mmd_parse_diagram(src, strlen(src), &dg, &d);
        CHECK(st == MMD_OK);
        const MmdClassDiagram *cd = dg ? mmd_diagram_class(dg) : NULL;
        CHECK(cd && cd->node_count == 1 && cd->nodes[0].id && strlen(cd->nodes[0].id) == 63);
        if (dg) mmd_diagram_free(dg);
        dg = NULL;
        id[63] = 'a'; id[64] = 0;
        snprintf(src, sizeof(src), "classDiagram\nclass %s\n", id);
        st = mmd_parse_diagram(src, strlen(src), &dg, &d);
        CHECK(st == MMD_LIMIT);
        CHECK(d.span.end > d.span.begin);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL; MmdDiagnostic d = {0}; MmdStatus st;
        char id[65]; memset(id, 'a', 64); id[64] = 0;
        char src[128];
        id[63] = 0;
        snprintf(src, sizeof(src), "erDiagram\n%s {\n}\n", id);
        st = mmd_parse_diagram(src, strlen(src), &dg, &d);
        CHECK(st == MMD_OK);
        const MmdErDiagram *ed = dg ? mmd_diagram_er(dg) : NULL;
        CHECK(ed && ed->entity_count == 1 && ed->entities[0].id && strlen(ed->entities[0].id) == 63);
        if (dg) mmd_diagram_free(dg);
        dg = NULL;
        id[63] = 'a'; id[64] = 0;
        snprintf(src, sizeof(src), "erDiagram\n%s {\n}\n", id);
        st = mmd_parse_diagram(src, strlen(src), &dg, &d);
        CHECK(st == MMD_LIMIT);
        CHECK(d.span.end > d.span.begin);
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL; MmdDiagnostic d = {0}; MmdStatus st;
        const char *s = "classDiagram\nclass A[\"x<br>y\"]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        const MmdClassDiagram *cd = dg ? mmd_diagram_class(dg) : NULL;
        CHECK(cd && cd->node_count == 1);
        if (cd && cd->node_count == 1) {
            CHECK(cd->nodes[0].label && strcmp(cd->nodes[0].label, "x\ny") == 0);
            CHECK(cd->nodes[0].label_span.begin < cd->nodes[0].label_span.end);
            CHECK(cd->nodes[0].label_span.end <= strlen(s));
            const char *found = strstr(s + cd->nodes[0].label_span.begin, "<br>");
            CHECK(found != NULL && found < s + cd->nodes[0].label_span.end);
        }
        if (dg) mmd_diagram_free(dg);
        dg = NULL;
        s = "classDiagram\nclass A[\"`x<br>y`\"]\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        cd = dg ? mmd_diagram_class(dg) : NULL;
        CHECK(cd && cd->node_count == 1);
        if (cd && cd->node_count == 1) {
            CHECK(cd->nodes[0].label && strstr(cd->nodes[0].label, "<br>") != NULL);
            CHECK(cd->nodes[0].label_span.begin < cd->nodes[0].label_span.end);
            CHECK(cd->nodes[0].label_span.end <= strlen(s));
            const char *found = strstr(s + cd->nodes[0].label_span.begin, "<br>");
            CHECK(found != NULL && found < s + cd->nodes[0].label_span.end);
        }
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL; MmdDiagnostic d = {0}; MmdStatus st;
        const char *s = "erDiagram\nA ||--|| B : \"x<br>y\"\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        const MmdErDiagram *ed = dg ? mmd_diagram_er(dg) : NULL;
        CHECK(ed && ed->relation_count == 1);
        if (ed && ed->relation_count == 1) {
            CHECK(ed->relations[0].label && strcmp(ed->relations[0].label, "x\ny") == 0);
            CHECK(ed->relations[0].label_span.begin < ed->relations[0].label_span.end);
            CHECK(ed->relations[0].label_span.end <= strlen(s));
            const char *found = strstr(s + ed->relations[0].label_span.begin, "<br>");
            CHECK(found != NULL && found < s + ed->relations[0].label_span.end);
        }
        if (dg) mmd_diagram_free(dg);
        dg = NULL;
        s = "erDiagram\nA {\n int id \"`x<br>y`\"\n}\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        ed = dg ? mmd_diagram_er(dg) : NULL;
        CHECK(ed && ed->attribute_count == 1);
        if (ed && ed->attribute_count == 1) {
            CHECK(ed->attributes[0].comment && strstr(ed->attributes[0].comment, "<br>") != NULL);
            CHECK(ed->attributes[0].comment_span.begin < ed->attributes[0].comment_span.end);
            CHECK(ed->attributes[0].comment_span.end <= strlen(s));
            const char *found = strstr(s + ed->attributes[0].comment_span.begin, "<br>");
            CHECK(found != NULL && found < s + ed->attributes[0].comment_span.end);
        }
        if (dg) mmd_diagram_free(dg);
    }
    {
        MmdDiagram *dg = NULL;
        MmdDiagnostic d = {0};
        MmdStatus st;
        const char *s = "erDiagram\n    subgraph title1\n        A1 ||--|| A2 : links\n    end\n\n    subgraph title2\n        B1 ||--|| B2 : links\n    end\n\n    subgraph title3\n        C1 ||--|| C2 : links\n    end\n\n    title1 ||--|| title2 : links\n    title2 ||--|| title3 : links\n    title2 ||--|| C2 : links\n";
        st = mmd_parse_diagram(s, strlen(s), &dg, &d);
        CHECK(st == MMD_OK);
        const MmdErDiagram *ed = dg ? mmd_diagram_er(dg) : NULL;
        CHECK(ed != NULL);
        if (ed) {
            CHECK(ed->entity_count == 6);
            CHECK(ed->subgraph_count == 3);
            CHECK(ed->relation_count == 6);
            size_t t1 = (size_t)-1, t2 = (size_t)-1, t3 = (size_t)-1;
            for (size_t i = 0; i < ed->subgraph_count; i++) {
                if (ed->subgraphs[i].id && strcmp(ed->subgraphs[i].id, "title1") == 0) t1 = i;
                if (ed->subgraphs[i].id && strcmp(ed->subgraphs[i].id, "title2") == 0) t2 = i;
                if (ed->subgraphs[i].id && strcmp(ed->subgraphs[i].id, "title3") == 0) t3 = i;
            }
            CHECK(t1 != (size_t)-1 && t2 != (size_t)-1 && t3 != (size_t)-1);
            const char *want_ids[6] = {"A1", "A2", "B1", "B2", "C1", "C2"};
            for (size_t i = 0; i < 6 && i < ed->entity_count; i++) {
                CHECK(ed->entities[i].id != NULL);
                if (ed->entities[i].id) CHECK(strcmp(ed->entities[i].id, want_ids[i]) == 0);
            }
            for (size_t i = 0; i < ed->entity_count; i++) {
                if (!ed->entities[i].id) continue;
                if (strcmp(ed->entities[i].id, "A1") == 0 || strcmp(ed->entities[i].id, "A2") == 0) CHECK(ed->entities[i].subgraph == t1);
                else if (strcmp(ed->entities[i].id, "B1") == 0 || strcmp(ed->entities[i].id, "B2") == 0) CHECK(ed->entities[i].subgraph == t2);
                else if (strcmp(ed->entities[i].id, "C1") == 0 || strcmp(ed->entities[i].id, "C2") == 0) CHECK(ed->entities[i].subgraph == t3);
            }
            if (ed->relation_count >= 6) {
                CHECK(ed->relations[0].left_kind == MMD_ER_ENDPOINT_ENTITY && ed->relations[0].right_kind == MMD_ER_ENDPOINT_ENTITY);
                CHECK(ed->relations[1].left_kind == MMD_ER_ENDPOINT_ENTITY && ed->relations[1].right_kind == MMD_ER_ENDPOINT_ENTITY);
                CHECK(ed->relations[2].left_kind == MMD_ER_ENDPOINT_ENTITY && ed->relations[2].right_kind == MMD_ER_ENDPOINT_ENTITY);
                CHECK(ed->relations[3].left_kind == MMD_ER_ENDPOINT_SUBGRAPH && ed->relations[3].right_kind == MMD_ER_ENDPOINT_SUBGRAPH);
                CHECK(ed->relations[3].left == t1 && ed->relations[3].right == t2);
                CHECK(ed->relations[4].left_kind == MMD_ER_ENDPOINT_SUBGRAPH && ed->relations[4].right_kind == MMD_ER_ENDPOINT_SUBGRAPH);
                CHECK(ed->relations[4].left == t2 && ed->relations[4].right == t3);
                CHECK(ed->relations[5].left_kind == MMD_ER_ENDPOINT_SUBGRAPH && ed->relations[5].right_kind == MMD_ER_ENDPOINT_ENTITY);
                CHECK(ed->relations[5].left == t2);
                size_t c2 = (size_t)-1;
                for (size_t i = 0; i < ed->entity_count; i++) if (ed->entities[i].id && strcmp(ed->entities[i].id, "C2") == 0) c2 = i;
                CHECK(c2 != (size_t)-1 && ed->relations[5].right == c2);
            }
        }
        if (dg) mmd_diagram_free(dg);
    }
    { MmdDiagram *dg2 = NULL; MmdDiagnostic d2; d2.span.begin = 0; d2.span.end = 0; d2.message = NULL; const char *src2 = "erDiagram\nA ||--|| B : owns\nsubgraph S\nB\nend\n"; MmdStatus st2 = mmd_parse_diagram(src2, strlen(src2), &dg2, &d2); CHECK(st2 == MMD_OK); if (st2 == MMD_OK) { const MmdErDiagram *ed = mmd_diagram_er(dg2); if (ed) { size_t i = 0; for (; i < ed->entity_count; i++) { if (ed->entities[i].id && strcmp(ed->entities[i].id, "B") == 0) break; } CHECK(i < ed->entity_count); if (i < ed->entity_count) { CHECK(ed->entities[i].first_span.begin < ed->entities[i].declaration_span.begin); CHECK(ed->entities[i].id_span.begin < ed->entities[i].declaration_span.begin); CHECK(ed->subgraph_count > 0 && ed->entities[i].subgraph < ed->subgraph_count); CHECK(ed->entities[i].declaration_span.begin > 0); } } } if (dg2) mmd_diagram_free(dg2); }
    { MmdDiagram *dg3 = NULL; MmdDiagnostic d3; d3.span.begin = 0; d3.span.end = 0; d3.message = NULL; const char *src3 = "classDiagram\nnamespace NS {\nA --> B\n}\n"; MmdStatus st3 = mmd_parse_diagram(src3, strlen(src3), &dg3, &d3); CHECK(st3 == MMD_OK); if (st3 == MMD_OK) { const MmdClassDiagram *cd = mmd_diagram_class(dg3); if (cd) { size_t a = (size_t)-1; size_t b = (size_t)-1; for (size_t i = 0; i < cd->node_count; i++) { if (cd->nodes[i].id && strcmp(cd->nodes[i].id, "A") == 0) a = i; if (cd->nodes[i].id && strcmp(cd->nodes[i].id, "B") == 0) b = i; } CHECK(a != (size_t)-1 && b != (size_t)-1); if (a != (size_t)-1 && b != (size_t)-1) { CHECK(cd->namespace_count > 0); CHECK(cd->nodes[a].namespace_index < cd->namespace_count); CHECK(cd->nodes[b].namespace_index < cd->namespace_count); CHECK(cd->nodes[a].namespace_index == cd->nodes[b].namespace_index); if (cd->nodes[a].namespace_index < cd->namespace_count) { CHECK(cd->namespaces[cd->nodes[a].namespace_index].path != NULL); if (cd->namespaces[cd->nodes[a].namespace_index].path) CHECK(strcmp(cd->namespaces[cd->nodes[a].namespace_index].path, "NS") == 0); } } } } if (dg3) mmd_diagram_free(dg3); }
    { MmdDiagram *dg4 = NULL; MmdDiagnostic d4; d4.span.begin = 0; d4.span.end = 0; d4.message = NULL; const char *src4 = "classDiagram\nA --> B : uses; class C\n"; MmdStatus st4 = mmd_parse_diagram(src4, strlen(src4), &dg4, &d4); CHECK(st4 == MMD_OK); if (st4 == MMD_OK) { const MmdClassDiagram *cd = mmd_diagram_class(dg4); if (cd) { size_t c = (size_t)-1; for (size_t i = 0; i < cd->node_count; i++) if (cd->nodes[i].id && strcmp(cd->nodes[i].id, "C") == 0) c = i; CHECK(c != (size_t)-1); CHECK(cd->relation_count >= 1); if (cd->relation_count >= 1 && cd->relations[0].label) CHECK(strcmp(cd->relations[0].label, "uses") == 0); } } if (dg4) mmd_diagram_free(dg4); }
    { MmdDiagram *dg5 = NULL; MmdDiagnostic d5; d5.span.begin = 0; d5.span.end = 0; d5.message = NULL; const char *src5 = "erDiagram\nA ||--|| B : \"owns\"; C\n"; MmdStatus st5 = mmd_parse_diagram(src5, strlen(src5), &dg5, &d5); CHECK(st5 == MMD_OK); if (st5 == MMD_OK) { const MmdErDiagram *ed = mmd_diagram_er(dg5); if (ed) { size_t c = (size_t)-1; for (size_t i = 0; i < ed->entity_count; i++) if (ed->entities[i].id && strcmp(ed->entities[i].id, "C") == 0) c = i; CHECK(c != (size_t)-1); CHECK(ed->relation_count >= 1); if (ed->relation_count >= 1 && ed->relations[0].label) CHECK(strcmp(ed->relations[0].label, "owns") == 0); } } if (dg5) mmd_diagram_free(dg5); }
    { MmdDiagram *dg6 = NULL; MmdDiagnostic d6; d6.span.begin = 0; d6.span.end = 0; d6.message = NULL; const char *src6 = "classDiagram\nA : List~T,U~ values\n"; MmdStatus st6 = mmd_parse_diagram(src6, strlen(src6), &dg6, &d6); CHECK(st6 == MMD_UNSUPPORTED); if (dg6) mmd_diagram_free(dg6); }
    { MmdDiagram *dg7 = NULL; MmdDiagnostic d7; d7.span.begin = 0; d7.span.end = 0; d7.message = NULL; const char *src7 = "classDiagram\nclass A[\"x\"] class B\n"; MmdStatus st7 = mmd_parse_diagram(src7, strlen(src7), &dg7, &d7); CHECK(st7 == MMD_SYNTAX); if (dg7) mmd_diagram_free(dg7); }
    { MmdDiagram *dg8 = NULL; MmdDiagnostic d8; d8.span.begin = 0; d8.span.end = 0; d8.message = NULL; const char *src8 = "erDiagram\nG:::hot ||--|| E : owns\nsubgraph G\nend\n"; MmdStatus st8 = mmd_parse_diagram(src8, strlen(src8), &dg8, &d8); CHECK(st8 == MMD_OK); if (st8 == MMD_OK) { const MmdErDiagram *ed = mmd_diagram_er(dg8); if (ed) { CHECK(ed->style_assignment_count >= 1); if (ed->style_assignment_count >= 1) { CHECK(ed->style_assignments[0].target_kind == MMD_ER_ENDPOINT_SUBGRAPH); CHECK(ed->style_assignments[0].target_index < ed->subgraph_count); if (ed->style_assignments[0].target) CHECK(strcmp(ed->style_assignments[0].target, "G") == 0); } } } if (dg8) mmd_diagram_free(dg8); }
    { MmdDiagram *dg9 = NULL; MmdDiagnostic d9; d9.span.begin = 0; d9.span.end = 0; d9.message = NULL; const char *src9 = "erDiagram\nsubgraph G\nend\nG:::hot ||--|| E:::hot : owns\nclass E hot\nclassDef hot fill:red\n"; MmdStatus st9 = mmd_parse_diagram(src9, strlen(src9), &dg9, &d9); CHECK(st9 == MMD_OK); if (st9 == MMD_OK) { const MmdErDiagram *ed = mmd_diagram_er(dg9); if (ed) { CHECK(ed->style_assignment_count >= 3); if (ed->style_assignment_count >= 3) { CHECK(ed->style_assignments[0].target_kind == MMD_ER_ENDPOINT_SUBGRAPH); CHECK(ed->style_assignments[1].target_kind == MMD_ER_ENDPOINT_ENTITY); CHECK(ed->style_assignments[2].target_kind == MMD_ER_ENDPOINT_ENTITY); CHECK(ed->style_assignments[0].target_index == ed->style_assignments[1].target_index); CHECK(ed->style_assignments[0].target_index < ed->subgraph_count); CHECK(ed->style_assignments[1].target_index < ed->entity_count); CHECK(ed->style_assignments[2].target_index < ed->entity_count); CHECK(ed->style_assignments[0].class_def_index == 0); CHECK(ed->style_assignments[1].class_def_index == 0); CHECK(ed->style_assignments[2].class_def_index == 0); if (ed->style_assignments[0].target) CHECK(strcmp(ed->style_assignments[0].target, "G") == 0); if (ed->style_assignments[1].target) CHECK(strcmp(ed->style_assignments[1].target, "E") == 0); if (ed->style_assignments[2].target) CHECK(strcmp(ed->style_assignments[2].target, "E") == 0); } } } if (dg9) mmd_diagram_free(dg9); }
    { MmdDiagram *dg9 = NULL; MmdDiagnostic d9; d9.span.begin = 0; d9.span.end = 0; d9.message = NULL; const char *src9 = "classDiagram\nnamespace NS {\nclass A\n}\n"; MmdStatus st9 = mmd_parse_diagram(src9, strlen(src9), &dg9, &d9); CHECK(st9 == MMD_OK); if (st9 == MMD_OK) { const MmdClassDiagram *cd = mmd_diagram_class(dg9); if (cd) { CHECK(cd->namespace_count > 0); if (cd->namespace_count > 0) CHECK(cd->namespaces[0].declaration_span.end == strlen(src9) - 1); } } if (dg9) mmd_diagram_free(dg9); }
    { MmdDiagram *dg10 = NULL; MmdDiagnostic d10; d10.span.begin = 0; d10.span.end = 0; d10.message = NULL; const char *src10 = "classDiagram\nnamespace NS {\nclass A\nend\n"; MmdStatus st10 = mmd_parse_diagram(src10, strlen(src10), &dg10, &d10); CHECK(st10 == MMD_OK); if (st10 == MMD_OK) { const MmdClassDiagram *cd = mmd_diagram_class(dg10); if (cd) { CHECK(cd->namespace_count > 0); if (cd->namespace_count > 0) CHECK(cd->namespaces[0].declaration_span.end == strlen(src10) - 1); } } if (dg10) mmd_diagram_free(dg10); }
    { MmdDiagram *dg11 = NULL; MmdDiagnostic d11; d11.span.begin = 0; d11.span.end = 0; d11.message = NULL; const char *src11 = "erDiagram\nsubgraph S\nA\nend\n"; MmdStatus st11 = mmd_parse_diagram(src11, strlen(src11), &dg11, &d11); CHECK(st11 == MMD_OK); if (st11 == MMD_OK) { const MmdErDiagram *ed = mmd_diagram_er(dg11); if (ed) { CHECK(ed->subgraph_count > 0); if (ed->subgraph_count > 0) CHECK(ed->subgraphs[0].span.end == strlen(src11) - 1); } } if (dg11) mmd_diagram_free(dg11); }
    { MmdDiagram *dg12 = NULL; MmdDiagnostic d12; d12.span.begin = 0; d12.span.end = 0; d12.message = NULL; const char *src12 = "erDiagram\nsubgraph S\nA\n}\n"; MmdStatus st12 = mmd_parse_diagram(src12, strlen(src12), &dg12, &d12); CHECK(st12 == MMD_OK); if (st12 == MMD_OK) { const MmdErDiagram *ed = mmd_diagram_er(dg12); if (ed) { CHECK(ed->subgraph_count > 0); if (ed->subgraph_count > 0) CHECK(ed->subgraphs[0].span.end == strlen(src12) - 1); } } if (dg12) mmd_diagram_free(dg12); }
    { static char big1[4098]; static char src1[4120]; memset(big1, 'x', 4097); big1[4097] = 0; strcpy(src1, "classDiagram\nA : "); strcat(src1, big1); strcat(src1, "\n"); MmdDiagram *dg13 = NULL; MmdDiagnostic d13; d13.span.begin = 0; d13.span.end = 0; d13.message = NULL; MmdStatus st13 = mmd_parse_diagram(src1, strlen(src1), &dg13, &d13); CHECK(st13 == MMD_LIMIT); if (dg13) mmd_diagram_free(dg13); }
    { static char big2[4098]; static char src2[4120]; memset(big2, 'y', 4097); big2[4097] = 0; strcpy(src2, "erDiagram\nA {\n"); strcat(src2, big2); strcat(src2, " name\n}\n"); MmdDiagram *dg14 = NULL; MmdDiagnostic d14; d14.span.begin = 0; d14.span.end = 0; d14.message = NULL; MmdStatus st14 = mmd_parse_diagram(src2, strlen(src2), &dg14, &d14); CHECK(st14 == MMD_LIMIT); if (dg14) mmd_diagram_free(dg14); }
    { MmdDiagram *dg15 = NULL; MmdDiagnostic d15; d15.span.begin = 0; d15.span.end = 0; d15.message = NULL; const char *src15 = "classDiagram\nclass A[`x<br>y`<br>z]\n"; MmdStatus st15 = mmd_parse_diagram(src15, strlen(src15), &dg15, &d15); CHECK(st15 == MMD_OK); if (st15 == MMD_OK) { const MmdClassDiagram *cd = mmd_diagram_class(dg15); if (cd) { size_t i = 0; for (; i < cd->node_count; i++) if (cd->nodes[i].id && strcmp(cd->nodes[i].id, "A") == 0) break; CHECK(i < cd->node_count); if (i < cd->node_count && cd->nodes[i].label) CHECK(strcmp(cd->nodes[i].label, "`x<br>y`\nz") == 0); } } if (dg15) mmd_diagram_free(dg15); }
    { MmdDiagram *dg16 = NULL; MmdDiagnostic d16; d16.span.begin = 0; d16.span.end = 0; d16.message = NULL; const char *src16 = "classDiagram\nclass A[`a<br>b`]\n"; MmdStatus st16 = mmd_parse_diagram(src16, strlen(src16), &dg16, &d16); CHECK(st16 == MMD_OK); if (st16 == MMD_OK) { const MmdClassDiagram *cd = mmd_diagram_class(dg16); if (cd) { size_t i = 0; for (; i < cd->node_count; i++) if (cd->nodes[i].id && strcmp(cd->nodes[i].id, "A") == 0) break; CHECK(i < cd->node_count); if (i < cd->node_count && cd->nodes[i].label) CHECK(strcmp(cd->nodes[i].label, "`a<br>b`") == 0); } } if (dg16) mmd_diagram_free(dg16); }
    { MmdDiagram *dg17 = NULL; MmdDiagnostic d17; d17.span.begin = 0; d17.span.end = 0; d17.message = NULL; const char *src17 = "classDiagram\nclass A[a<br>`b<br>c`]\n"; MmdStatus st17 = mmd_parse_diagram(src17, strlen(src17), &dg17, &d17); CHECK(st17 == MMD_OK); if (st17 == MMD_OK) { const MmdClassDiagram *cd = mmd_diagram_class(dg17); if (cd) { size_t i = 0; for (; i < cd->node_count; i++) if (cd->nodes[i].id && strcmp(cd->nodes[i].id, "A") == 0) break; CHECK(i < cd->node_count); if (i < cd->node_count && cd->nodes[i].label) CHECK(strcmp(cd->nodes[i].label, "a\n`b<br>c`") == 0); } } if (dg17) mmd_diagram_free(dg17); }
    return 0;
}
int compare_viewer_output(const char *actual, const char *expected)
{
    FILE *fa = fopen(actual, "rb");
    FILE *fe = fopen(expected, "rb");
    int ca, ce;
    if (!fa || !fe) {
        if (fa) fclose(fa);
        if (fe) fclose(fe);
        return 1;
    }
    while ((ca = fgetc(fa)) != EOF) {
        if (ca == '\r') {
            int peek = fgetc(fa);
            if (peek != EOF && peek != '\n') ungetc(peek, fa);
            ca = '\n';
        }
        ce = fgetc(fe);
        if (ce == '\r') {
            int peek = fgetc(fe);
            if (peek != EOF && peek != '\n') ungetc(peek, fe);
            ce = '\n';
        }
        if (ca != ce) {
            fclose(fa);
            fclose(fe);
            return 1;
        }
    }
    ce = fgetc(fe);
    fclose(fa);
    fclose(fe);
    return ce == EOF ? 0 : 1;
}

int check_usecase_file(const char *path, int expected_total, int expected_usecase) {
    size_t len = 0;
    char *buf = read_file_all(path, &len);
    if (!buf) { CHECK(0); return 1; }
    size_t pos = 0, total = 0, ok = 0, uc = 0;
    char *block = NULL;
    size_t blen = 0, bcap = 0;
    int in = 0;
    while (pos < len) {
        size_t e = pos;
        while (e < len && buf[e] != '\n') e++;
        size_t ll = e - pos;
        if (!in) {
            if (is_mermaid_fence(buf + pos, ll)) { in = 1; blen = 0; }
        } else {
            if (is_fence_line(buf + pos, ll)) {
                total++;
                MmdDiagram *dg = NULL;
                MmdDiagnostic d = {0};
                MmdStatus st = mmd_parse_diagram(block ? block : "", blen, &dg, &d);
                printf("usecase file %s block %zu st=%d kind=%d msg=%s\n", path, total, (int)st, dg ? (int)mmd_diagram_kind(dg) : -1, d.message ? d.message : "");
                if (st == MMD_OK && dg) {
                    ok++;
                    if (mmd_diagram_kind(dg) == MMD_DIAGRAM_USECASE) uc++;
                }
                if (dg) mmd_diagram_free(dg);
                in = 0;
            } else {
                size_t add = ll;
                if (add && buf[pos + add - 1] == '\r') add--;
                if (blen + add + 1 > bcap) {
                    size_t nc = bcap ? bcap * 2 : 1024;
                    while (nc < blen + add + 1) nc *= 2;
                    char *nb = (char *)realloc(block, nc);
                    if (!nb) { free(buf); CHECK(0); return 1; }
                    block = nb;
                    bcap = nc;
                }
                memcpy(block + blen, buf + pos, add);
                block[blen + add] = '\n';
                blen += add + 1;
            }
        }
        pos = e + (e < len ? 1 : 0);
    }
    if (in) {
        total++;
        MmdDiagram *dg = NULL;
        MmdDiagnostic d = {0};
        MmdStatus st = mmd_parse_diagram(block ? block : "", blen, &dg, &d);
                printf("usecase file %s block %zu st=%d kind=%d msg=%s\n", path, total, (int)st, dg ? (int)mmd_diagram_kind(dg) : -1, d.message ? d.message : "");
        if (st == MMD_OK && dg) {
            ok++;
            if (mmd_diagram_kind(dg) == MMD_DIAGRAM_USECASE) uc++;
        }
        if (dg) mmd_diagram_free(dg);
    }
    free(block);
    free(buf);
    CHECK(total == (size_t)expected_total);
    CHECK(ok == (size_t)expected_total);
    CHECK(uc == (size_t)expected_usecase);
    return 0;
}


/* uc_review_fix_part7 */
static MmdStatus uc_parse_review(const char *src, MmdDiagram **dg, const MmdUsecaseDiagram **uc, MmdDiagnostic *d) { *dg=NULL; *uc=NULL; d->span.begin=0; d->span.end=0; d->message=NULL; MmdStatus st=mmd_parse_diagram(src, strlen(src), dg, d); if (st==MMD_OK && *dg && mmd_diagram_kind(*dg)==MMD_DIAGRAM_USECASE) *uc=mmd_diagram_usecase(*dg); return st; }
void check_usecase_model(void) {
    MmdDiagram *dg; const MmdUsecaseDiagram *uc; MmdDiagnostic d; MmdStatus st; const char *src; int found_direct=0, found_class=0;
    src="usecase\nactor A\nA -- files R&D report --> B\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->relation_count==1); if(uc->relation_count==1){const MmdUsecaseRelation*r=&uc->relations[0]; CHECK(r->label&&strcmp(r->label,"files R&D report")==0); CHECK(r->label_format==MMD_LABEL_PLAIN); CHECK(r->label_span.begin<r->label_span.end); CHECK(r->left_span.begin<r->left_span.end); CHECK(r->right_span.begin<r->right_span.end);}} if(dg)mmd_diagram_free(dg);
    src="usecase\nactor A\nnote for A `line1\nline2`\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->note_count==1); if(uc->note_count==1){CHECK(uc->notes[0].label_format==MMD_LABEL_MARKDOWN); CHECK(uc->notes[0].label&&strstr(uc->notes[0].label,"line1")!=NULL&&strstr(uc->notes[0].label,"line2")!=NULL); CHECK(uc->notes[0].target_span.begin<uc->notes[0].target_span.end);}} if(dg)mmd_diagram_free(dg);
    src="usecase\nA -- `line1\nline2` --> B\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->relation_count==1); if(uc->relation_count==1){CHECK(uc->relations[0].label_format==MMD_LABEL_MARKDOWN); CHECK(uc->relations[0].label&&strstr(uc->relations[0].label,"line1")!=NULL&&strstr(uc->relations[0].label,"line2")!=NULL);}} if(dg)mmd_diagram_free(dg);
    src="usecase\nA\nclass A hot\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->style_count==1); if(uc->style_count==1){CHECK(uc->styles[0].kind==MMD_USECASE_STYLE_CLASS_ASSIGNMENT); CHECK(uc->styles[0].target_kind==MMD_USECASE_TARGET_NODE); CHECK(uc->styles[0].target_index==0); CHECK(uc->styles[0].target_span.begin<uc->styles[0].target_span.end); CHECK(uc->styles[0].class_name_span.begin<uc->styles[0].class_name_span.end);}} if(dg)mmd_diagram_free(dg);
    src="usecase\nclass Missing hot\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); CHECK(d.span.begin<d.span.end); if(dg)mmd_diagram_free(dg);
    src="usecase\nA[bad --> label]\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
    src="usecase\nA[`first` `second`]\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
    src="usecase\nA\nstyle A stroke:red %% ignored\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
    src="usecase\nA\nstyle A\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
    src="usecase\nactor A@{ icon: awesome }\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->node_count==1); if(uc->node_count==1){CHECK(uc->nodes[0].actor_kind==MMD_USECASE_ACTOR_ICON); CHECK(uc->nodes[0].icon&&strcmp(uc->nodes[0].icon,"awesome")==0); CHECK(uc->nodes[0].icon_span.begin<uc->nodes[0].icon_span.end);}} if(dg)mmd_diagram_free(dg);
    src="usecase\nA edge@--> B\nstyle edge stroke:red\nclass edge hot\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->relation_count==1); if(uc->relation_count==1)CHECK(uc->relations[0].id&&strcmp(uc->relations[0].id,"edge")==0); found_direct=0; found_class=0; for(size_t i=0;i<uc->style_count;++i){if(uc->styles[i].kind==MMD_USECASE_STYLE_DIRECT&&uc->styles[i].target_kind==MMD_USECASE_TARGET_RELATION&&uc->styles[i].target_index==0)found_direct=1; if(uc->styles[i].kind==MMD_USECASE_STYLE_CLASS_ASSIGNMENT&&uc->styles[i].target_kind==MMD_USECASE_TARGET_RELATION&&uc->styles[i].target_index==0)found_class=1;} CHECK(found_direct&&found_class);} if(dg)mmd_diagram_free(dg);
    src="usecase\nsystemBoundary B\nA --> B\nend\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
    src="usecase\nsystemBoundary B\ndirection RL\nend\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
    src="usecase\nA --> B\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->meta.header_span.begin==0&&uc->meta.header_span.end==7); CHECK(uc->node_count==2); CHECK(uc->relation_count==1); if(uc->relation_count==1)CHECK(uc->relations[0].span.begin==8&&uc->relations[0].span.end<=strlen(src));} if(dg)mmd_diagram_free(dg);
    src="usecase\nsystemBoundary B\nA\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_UNCLOSED_BLOCK); CHECK(d.span.begin==8&&d.span.end==22); if(dg)mmd_diagram_free(dg);
    src="usecase\nsystemBoundary B\nA\nend\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->boundary_count==1); CHECK(uc->node_count==1); if(uc->node_count==1)CHECK(uc->nodes[0].boundary==0);} if(dg)mmd_diagram_free(dg);
    src="usecase\naccTitle: T\naccDescr { D\nE }\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->meta.acc_title_span.begin<uc->meta.acc_title_span.end); CHECK(uc->meta.acc_descr_span.begin<uc->meta.acc_descr_span.end);} if(dg)mmd_diagram_free(dg);
    src="usecase\njson J@{}\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->node_count==1); if(uc->node_count==1){CHECK(uc->nodes[0].kind==MMD_USECASE_NODE_JSON); CHECK(uc->nodes[0].json!=NULL); CHECK(uc->nodes[0].json_span.begin<uc->nodes[0].json_span.end);}} if(dg)mmd_diagram_free(dg);
}

/* uc_review_fix_part13b */
void check_usecase_operator(void) {
    MmdDiagram *dg; const MmdUsecaseDiagram *uc; MmdDiagnostic d; MmdStatus st; const char *src;
    src="usecase\nA ---> B\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->relation_count==1); if(uc->relation_count==1){const MmdUsecaseRelation*r=&uc->relations[0]; CHECK(r->kind==MMD_USECASE_RELATION_ASSOCIATION); CHECK(r->left_marker==MMD_USECASE_MARKER_NONE); CHECK(r->right_marker==MMD_USECASE_MARKER_ARROW); CHECK(r->minlen==2);}} if(dg)mmd_diagram_free(dg);
    src="usecase\nA <--- B\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->relation_count==1); if(uc->relation_count==1){const MmdUsecaseRelation*r=&uc->relations[0]; CHECK(r->kind==MMD_USECASE_RELATION_ASSOCIATION); CHECK(r->left_marker==MMD_USECASE_MARKER_ARROW); CHECK(r->right_marker==MMD_USECASE_MARKER_NONE); CHECK(r->minlen==2);}} if(dg)mmd_diagram_free(dg);
    src="usecase\nA -- \"label\" --> B\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->relation_count==1); if(uc->relation_count==1){const MmdUsecaseRelation*r=&uc->relations[0]; CHECK(r->label_format==MMD_LABEL_QUOTED); CHECK(r->minlen==1); CHECK(r->label&&strcmp(r->label,"label")==0);}} if(dg)mmd_diagram_free(dg);
    src="usecase\nA -- \"label\" -> B\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
    src="usecase\nA -- \"label\" -- B\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
    src="usecase\nA -- \"label\"\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
    src="usecase\nA -- `line1\nline2` --> B\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->relation_count==1); if(uc->relation_count==1){const MmdUsecaseRelation*r=&uc->relations[0]; CHECK(r->label_format==MMD_LABEL_MARKDOWN); CHECK(r->minlen==1); CHECK(r->label&&strstr(r->label,"line1")!=NULL&&strstr(r->label,"line2")!=NULL);}} if(dg)mmd_diagram_free(dg);
    src="usecase\nA -- `line1\nline2`\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
    src="usecase\nactor Customer\nCheckout\nCustomer opens@-- \"starts checkout\" ---> Checkout\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->relation_count==1); if(uc->relation_count==1){const MmdUsecaseRelation*r=&uc->relations[0]; CHECK(r->id&&strcmp(r->id,"opens")==0); CHECK(r->minlen==2); CHECK(r->label&&strcmp(r->label,"starts checkout")==0); CHECK(r->label_format==MMD_LABEL_QUOTED);}} if(dg)mmd_diagram_free(dg);
    src="usecase\nReviewer -- \"`opens **form**`\" --> Formatted\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->relation_count==1); if(uc->relation_count==1){const MmdUsecaseRelation*r=&uc->relations[0]; CHECK(r->label_format==MMD_LABEL_MARKDOWN); CHECK(r->minlen==1); CHECK(r->label&&strcmp(r->label,"opens **form**")==0);}} if(dg)mmd_diagram_free(dg);
    src="usecase\nA -- \"include account details\" --> B\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->relation_count==1); if(uc->relation_count==1){const MmdUsecaseRelation*r=&uc->relations[0]; CHECK(r->label_format==MMD_LABEL_QUOTED); CHECK(r->minlen==1); CHECK(r->label&&strcmp(r->label,"include account details")==0);}} if(dg)mmd_diagram_free(dg);
    src="usecase\nA starts@-- \"places order\" ---> B\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->relation_count==1); if(uc->relation_count==1){const MmdUsecaseRelation*r=&uc->relations[0]; CHECK(r->id&&strcmp(r->id,"starts")==0); CHECK(r->minlen==2); CHECK(r->label&&strcmp(r->label,"places order")==0);}} if(dg)mmd_diagram_free(dg);
}

void check_usecase_review(void) { MmdDiagram *dg; const MmdUsecaseDiagram *uc; MmdDiagnostic d; MmdStatus st; const char *src; int found_direct=0, found_class=0;
src="usecase\nactor A\nA edge@--> B\nstyle edge stroke:red\nclass edge hot\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){for(size_t i=0;i<uc->style_count;++i){if(uc->styles[i].kind==MMD_USECASE_STYLE_DIRECT&&uc->styles[i].target_kind==MMD_USECASE_TARGET_RELATION&&uc->styles[i].target_index==0)found_direct=1; if(uc->styles[i].kind==MMD_USECASE_STYLE_CLASS_ASSIGNMENT&&uc->styles[i].target_kind==MMD_USECASE_TARGET_RELATION&&uc->styles[i].target_index==0)found_class=1;} CHECK(found_direct); CHECK(found_class);} if(dg)mmd_diagram_free(dg);
src="usecase\nactor A\nstyle Missing stroke:red\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
src="usecase-mistyped\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
src="usecase\nactor A %% ignored\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
src="usecase\nA --> B; C\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
src="usecase\nA --> B --> C\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
src="usecase\nsystemBoundary B\nA --> B\nend\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
src="usecase\nsystemBoundary B\ndirection RL\nend\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
src="usecase\nactor A\nA ..> : include B\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
src="usecase\nactor A\nA --|> B\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
src="usecase\njson J@{}\nA --o J\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
src="usecase\njson J@{}\nnote for J \"x\"\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
src="usecase\nactor E\nA E@--> B\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
src="usecase\nA --> B\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->meta.header_span.begin==0&&uc->meta.header_span.end==7); CHECK(uc->relation_count>=1); if(uc->relation_count>=1)CHECK(uc->relations[0].span.begin==8&&uc->relations[0].span.end<=strlen(src));} if(dg)mmd_diagram_free(dg);
src="usecase\nsystemBoundary B\nA\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_UNCLOSED_BLOCK); CHECK(d.span.begin==8&&d.span.end==22); if(dg)mmd_diagram_free(dg);
src="usecase\nA[\nB]\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
{static char big[4098]; static char srcbuf[4110]; int rc; memset(big,'a',4097); big[4097]=0; rc=snprintf(srcbuf,sizeof srcbuf,"usecase\nA[%s]\n",big); CHECK(rc>0&&rc<(int)sizeof srcbuf); st=uc_parse_review(srcbuf,&dg,&uc,&d); CHECK(st==MMD_LIMIT); if(dg)mmd_diagram_free(dg);}
src="usecase\nactor A@{ type: awesome,\n business: false }\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->node_count>=1); if(uc->node_count>=1)CHECK(uc->nodes[0].actor_kind==MMD_USECASE_ACTOR_AWESOME&&uc->nodes[0].business==0);} if(dg)mmd_diagram_free(dg);
src="usecase\nactor A@{ type: awesome,\n business: true }\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_SYNTAX); if(dg)mmd_diagram_free(dg);
src="usecase\nactor A@{ type: awesome, business: true }\nA@{ business: false }\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->node_count>=1); if(uc->node_count>=1)CHECK(uc->nodes[0].actor_kind==MMD_USECASE_ACTOR_AWESOME&&uc->nodes[0].business==0);} if(dg)mmd_diagram_free(dg);
src="usecase\nactor A@{ icon: awesome }\n"; st=uc_parse_review(src,&dg,&uc,&d); CHECK(st==MMD_OK); if(st==MMD_OK&&uc){CHECK(uc->node_count>=1); if(uc->node_count>=1)CHECK(uc->nodes[0].actor_kind==MMD_USECASE_ACTOR_ICON&&uc->nodes[0].icon&&strcmp(uc->nodes[0].icon,"awesome")==0);} if(dg)mmd_diagram_free(dg);
}
