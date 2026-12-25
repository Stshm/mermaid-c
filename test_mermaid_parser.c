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
        const char *known[] = {"stateDiagram-v2", "quadrantChart", "xychart", "xychart-beta", "gantt", "pie", "treemap", "treemap-beta"};
        const MmdStatus expected[] = {MMD_OK, MMD_UNSUPPORTED, MMD_SYNTAX, MMD_SYNTAX, MMD_SYNTAX, MMD_SYNTAX, MMD_UNSUPPORTED, MMD_UNSUPPORTED};
        for (size_t i = 0; i < sizeof(known) / sizeof(known[0]); i++) {
            st = mmd_parse(known[i], strlen(known[i]), &old, &d); CHECK(st == MMD_UNSUPPORTED); if (old) mmd_graph_free(old);
            st = mmd_parse_diagram(known[i], strlen(known[i]), &dg, &d); CHECK(st == expected[i]); if (dg) mmd_diagram_free(dg);
        }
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

    printf(failures ? "FAIL\n" : "OK\n");
    return failures ? 1 : 0;
}
