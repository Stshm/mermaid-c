#ifndef MERMAID_PARSER_H
#define MERMAID_PARSER_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MMD_MAX_INPUT_BYTES (256u * 1024u)
#define MMD_MAX_NODES 512u
#define MMD_MAX_EDGES 2048u
#define MMD_MAX_ID_BYTES 63u
#define MMD_MAX_LABEL_BYTES 4096u
#define MMD_MAX_SEQUENCE_PARTICIPANTS 512u
#define MMD_MAX_SEQUENCE_EVENTS 2048u
#define MMD_MAX_NESTING_DEPTH 16u

typedef enum {
    MMD_OK = 0,
    MMD_INVALID_ARGUMENT,
    MMD_INVALID_UTF8,
    MMD_SYNTAX,
    MMD_UNSUPPORTED,
    MMD_LIMIT,
    MMD_NO_MEMORY,
    MMD_UNKNOWN_SHAPE,
    MMD_INVALID_NAMED_SHAPE,
    MMD_UNCLOSED_SUBGRAPH,
    MMD_UNCLOSED_BLOCK = MMD_UNCLOSED_SUBGRAPH
} MmdStatus;

typedef enum { MMD_TB, MMD_BT, MMD_LR, MMD_RL } MmdDirection;
typedef enum {
    MMD_RECT, MMD_ROUNDED_RECT, MMD_DIAMOND, MMD_CIRCLE,
    MMD_STADIUM, MMD_SUBROUTINE, MMD_CYLINDER, MMD_ASYMMETRIC,
    MMD_HEXAGON, MMD_PARALLELOGRAM, MMD_PARALLELOGRAM_ALT,
    MMD_TRAPEZOID, MMD_TRAPEZOID_ALT, MMD_DOUBLE_CIRCLE, MMD_ELLIPSE,
    MMD_NAMED
} MmdShape;
typedef enum { MMD_LINE, MMD_ARROW } MmdEdgeKind;
typedef enum { MMD_EDGE_SOLID, MMD_EDGE_DOTTED, MMD_EDGE_THICK } MmdEdgeStyle;
typedef enum { MMD_ARROW_NONE, MMD_ARROW_NORMAL, MMD_ARROW_BOTH, MMD_ARROW_CIRCLE, MMD_ARROW_CROSS } MmdArrowHead;
typedef enum { MMD_LABEL_PLAIN, MMD_LABEL_QUOTED, MMD_LABEL_MARKDOWN } MmdLabelFormat;

typedef struct { size_t begin, end; } MmdSpan;

typedef enum {
    MMD_ATTR_STRING,
    MMD_ATTR_NUMBER,
    MMD_ATTR_NAME,
    MMD_ATTR_BOOL
} MmdAttributeKind;

typedef struct {
    const char *key;
    const char *value;
    MmdAttributeKind kind;
    int quoted;
    MmdSpan span;
} MmdAttribute;

typedef struct {
    const char *id;
    const char *label;
    MmdShape shape;
    const char *shape_name;
    MmdLabelFormat label_format;
    MmdSpan first_span;
    MmdSpan definition_span;
    const MmdAttribute *attributes;
    size_t attribute_count;
    MmdSpan label_span;
    MmdSpan shape_span;
} MmdNode;

typedef enum { MMD_ENDPOINT_NODE, MMD_ENDPOINT_SUBGRAPH } MmdEndpointKind;

typedef struct {
    size_t from, to;
    MmdEdgeKind kind;
    MmdEdgeStyle line_style;
    MmdArrowHead arrow_head;
    size_t length_hint;
    const char *edge_id;
    const char *label;
    MmdSpan span;
    MmdArrowHead start_marker;
    MmdArrowHead end_marker;
    int invisible;
    const MmdAttribute *attributes;
    size_t attribute_count;
    MmdSpan label_span;
    MmdEndpointKind from_kind;
    MmdEndpointKind to_kind;
    size_t from_subgraph;
    size_t to_subgraph;
} MmdEdge;

typedef struct {
    const char *id;
    const char *label;
    MmdDirection direction;
    size_t parent;
    size_t first_node;
    size_t node_count;
    MmdSpan span;
    const char *display_name;
    const size_t *members;
    size_t member_count;
    MmdSpan label_span;
    const MmdAttribute *attributes;
    size_t attribute_count;
} MmdSubgraph;

typedef enum {
    MMD_STYLE_TARGET_NODE,
    MMD_STYLE_TARGET_EDGE,
    MMD_STYLE_TARGET_DEFAULT
} MmdStyleTargetKind;

typedef struct {
    const char *target;
    MmdStyleTargetKind target_kind;
    const MmdAttribute *attributes;
    size_t attribute_count;
    MmdSpan span;
} MmdStyle;

typedef struct {
    const char *name;
    const MmdAttribute *attributes;
    size_t attribute_count;
    MmdSpan span;
} MmdClassDef;

typedef struct {
    const char *class_name;
    const char *target;
    MmdSpan span;
} MmdClassAssignment;

typedef struct {
    const char *selector;
    const MmdAttribute *attributes;
    size_t attribute_count;
    MmdSpan span;
} MmdLinkStyle;

typedef enum {
    MMD_CLICK_CALLBACK,
    MMD_CLICK_HREF,
    MMD_CLICK_CALL
} MmdClickKind;

typedef struct {
    const char *target;
    MmdClickKind kind;
    const char *url;
    const char *callback;
    const char *call;
    const char *tooltip;
    const char *target_attr;
    MmdSpan span;
} MmdClick;

typedef struct {
    MmdDirection direction;
    const MmdNode *nodes;
    size_t node_count;
    const MmdEdge *edges;
    size_t edge_count;
    const MmdSubgraph *subgraphs;
    size_t subgraph_count;
    const MmdStyle *styles;
    size_t style_count;
    const MmdClassDef *class_defs;
    size_t class_def_count;
    const MmdClassAssignment *class_assignments;
    size_t class_assignment_count;
    const MmdLinkStyle *link_styles;
    size_t link_style_count;
    const MmdClick *clicks;
    size_t click_count;
    const char *frontmatter;
    MmdSpan frontmatter_span;
} MmdGraph;

typedef struct {
    MmdSpan span;
    const char *message;
} MmdDiagnostic;

typedef struct MmdDiagram MmdDiagram;

typedef enum {
    MMD_DIAGRAM_NONE = 0,
    MMD_DIAGRAM_FLOWCHART,
    MMD_DIAGRAM_SEQUENCE,
    MMD_DIAGRAM_STATE,
    MMD_DIAGRAM_QUADRANT,
    MMD_DIAGRAM_XY,
    MMD_DIAGRAM_GANTT,
    MMD_DIAGRAM_PIE,
    MMD_DIAGRAM_TREEMAP
} MmdDiagramKind;

typedef enum {
    MMD_PARTICIPANT_PARTICIPANT,
    MMD_PARTICIPANT_ACTOR
} MmdParticipantKind;

typedef struct {
    const char *id;
    const char *display_name;
    MmdParticipantKind kind;
    MmdSpan span;
} MmdParticipant;

typedef enum {
    MMD_SEQUENCE_MESSAGE,
    MMD_SEQUENCE_BLOCK_START,
    MMD_SEQUENCE_ELSE,
    MMD_SEQUENCE_BLOCK_END
} MmdSequenceEventKind;

typedef enum {
    MMD_SEQUENCE_BLOCK_NONE,
    MMD_SEQUENCE_BLOCK_ALT,
    MMD_SEQUENCE_BLOCK_OPT,
    MMD_SEQUENCE_BLOCK_LOOP
} MmdSequenceBlockKind;

typedef enum {
    MMD_SEQUENCE_ARROW_NONE,
    MMD_SEQUENCE_ARROW_SOLID,
    MMD_SEQUENCE_ARROW_DASHED
} MmdSequenceArrowKind;

typedef struct {
    MmdSequenceEventKind kind;
    MmdSequenceBlockKind block_kind;
    MmdSequenceArrowKind arrow;
    size_t from;
    size_t to;
    const char *label;
    MmdSpan span;
    size_t matching_start;
    size_t matching_end;
} MmdSequenceEvent;

typedef struct {
    const MmdParticipant *participants;
    size_t participant_count;
    const MmdSequenceEvent *events;
    size_t event_count;
} MmdSequence;

MmdStatus mmd_parse(const char *utf8, size_t length, MmdGraph **out, MmdDiagnostic *diagnostic);
void mmd_graph_free(MmdGraph *graph);

MmdStatus mmd_parse_diagram(const char *utf8, size_t length, MmdDiagram **out, MmdDiagnostic *diag);
MmdDiagramKind mmd_diagram_kind(const MmdDiagram *diagram);
const MmdGraph *mmd_diagram_flowchart(const MmdDiagram *diagram);
const MmdSequence *mmd_diagram_sequence(const MmdDiagram *diagram);
void mmd_diagram_free(MmdDiagram *diagram);

#ifdef __cplusplus
}
#endif

#endif
