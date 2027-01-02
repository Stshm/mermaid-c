/* uc_review_fix_part10b */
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
    MMD_DIAGRAM_TREEMAP,
    MMD_DIAGRAM_CLASS,
    MMD_DIAGRAM_ER,
    MMD_DIAGRAM_USECASE, MMD_DIAGRAM_TREEVIEW,
    MMD_DIAGRAM_BLOCK, MMD_DIAGRAM_PACKET,
    MMD_DIAGRAM_RADAR, MMD_DIAGRAM_VENN,
    MMD_DIAGRAM_C4, MMD_DIAGRAM_KANBAN
} MmdDiagramKind;

typedef enum {
    MMD_PARTICIPANT_PARTICIPANT,
    MMD_PARTICIPANT_ACTOR
} MmdParticipantKind;

typedef enum {
    MMD_PARTICIPANT_SHAPE_DEFAULT,
    MMD_PARTICIPANT_SHAPE_ACTOR,
    MMD_PARTICIPANT_SHAPE_BOUNDARY,
    MMD_PARTICIPANT_SHAPE_CONTROL,
    MMD_PARTICIPANT_SHAPE_ENTITY,
    MMD_PARTICIPANT_SHAPE_DATABASE,
    MMD_PARTICIPANT_SHAPE_COLLECTIONS,
    MMD_PARTICIPANT_SHAPE_QUEUE
} MmdParticipantShape;

typedef struct {
    const char *id;
    const char *display_name;
    MmdParticipantKind kind;
    MmdSpan span;
    MmdParticipantShape shape;
    MmdSpan declaration_span;
    MmdSpan display_name_span;
    size_t box;
    size_t create_message;
    size_t destroy_message;
} MmdParticipant;

typedef enum {
    MMD_SEQUENCE_MESSAGE,
    MMD_SEQUENCE_BLOCK_START,
    MMD_SEQUENCE_ELSE,
    MMD_SEQUENCE_BLOCK_END,
    MMD_SEQUENCE_NOTE,
    MMD_SEQUENCE_ACTIVATION_START,
    MMD_SEQUENCE_ACTIVATION_END,
    MMD_SEQUENCE_CREATE,
    MMD_SEQUENCE_DESTROY,
    MMD_SEQUENCE_AUTONUMBER,
    MMD_SEQUENCE_LINK
} MmdSequenceEventKind;

typedef enum {
    MMD_SEQUENCE_BLOCK_NONE,
    MMD_SEQUENCE_BLOCK_ALT,
    MMD_SEQUENCE_BLOCK_OPT,
    MMD_SEQUENCE_BLOCK_LOOP,
    MMD_SEQUENCE_BLOCK_PAR,
    MMD_SEQUENCE_BLOCK_CRITICAL,
    MMD_SEQUENCE_BLOCK_BREAK,
    MMD_SEQUENCE_BLOCK_RECT
} MmdSequenceBlockKind;

typedef enum {
    MMD_SEQUENCE_ARROW_NONE,
    MMD_SEQUENCE_ARROW_SOLID,
    MMD_SEQUENCE_ARROW_DASHED
} MmdSequenceArrowKind;

typedef enum {
    MMD_SEQUENCE_LINE_SOLID,
    MMD_SEQUENCE_LINE_DASHED
} MmdSequenceLineStyle;

typedef enum {
    MMD_SEQUENCE_MARKER_NONE,
    MMD_SEQUENCE_MARKER_ARROW,
    MMD_SEQUENCE_MARKER_CROSS,
    MMD_SEQUENCE_MARKER_CIRCLE,
    MMD_SEQUENCE_MARKER_OPEN
} MmdSequenceMarker;

typedef enum {
    MMD_SEQUENCE_CONTACT_NONE,
    MMD_SEQUENCE_CONTACT_LEFT,
    MMD_SEQUENCE_CONTACT_RIGHT,
    MMD_SEQUENCE_CONTACT_BOTH
} MmdSequenceContact;

typedef enum {
    MMD_SEQUENCE_NOTE_LEFT,
    MMD_SEQUENCE_NOTE_RIGHT,
    MMD_SEQUENCE_NOTE_OVER
} MmdSequenceNotePosition;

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
    MmdSpan label_span;
    MmdSequenceLineStyle line_style;
    MmdSequenceMarker start_marker;
    MmdSequenceMarker end_marker;
    MmdSequenceContact left_contact;
    MmdSequenceContact right_contact;
    MmdSpan operator_span;
    size_t aux_index;
} MmdSequenceEvent;

typedef struct {
    const char *color;
    const char *title;
    MmdSpan span;
} MmdSequenceBox;

typedef struct {
    MmdSequenceNotePosition position;
    size_t target1;
    size_t target2;
    const char *label;
    MmdSpan label_span;
    MmdSpan span;
} MmdSequenceNote;

typedef struct {
    const char *display_name;
    const char *url;
    MmdSpan span;
} MmdSequenceLink;

typedef struct {
    int enabled;
    size_t start;
    MmdSpan span;
} MmdSequenceAutonumber;

typedef struct {
    const MmdParticipant *participants;
    size_t participant_count;
    const MmdSequenceEvent *events;
    size_t event_count;
    const MmdSequenceBox *boxes;
    size_t box_count;
    const MmdSequenceNote *notes;
    size_t note_count;
    const MmdSequenceLink *links;
    size_t link_count;
    const MmdSequenceAutonumber *autonumbers;
    size_t autonumber_count;
} MmdSequence;

typedef enum {
    MMD_STATE_NORMAL,
    MMD_STATE_START,
    MMD_STATE_END,
    MMD_STATE_CHOICE,
    MMD_STATE_FORK,
    MMD_STATE_JOIN
} MmdStateKind;

typedef struct {
    const char *id;
    const char *display_name;
    const char *description;
    MmdStateKind kind;
    size_t region;
    MmdSpan span;
    MmdSpan id_span;
    MmdSpan display_name_span;
    MmdSpan description_span;
    size_t composite_region;
} MmdState;

typedef struct {
    size_t parent_state;
    MmdDirection direction;
    const size_t *states;
    size_t state_count;
    const size_t *transitions;
    size_t transition_count;
    MmdSpan span;
} MmdStateRegion;

typedef struct {
    size_t from;
    size_t to;
    const char *label;
    MmdSpan label_span;
    MmdSpan span;
    size_t region;
} MmdStateTransition;

typedef struct {
    MmdSequenceNotePosition position;
    size_t target;
    const char *label;
    MmdSpan label_span;
    MmdSpan span;
} MmdStateNote;

typedef struct {
    const char *name;
    const char *properties;
    MmdSpan span;
} MmdStateClassDef;

typedef struct {
    const char *class_name;
    const char *target;
    size_t region;
    size_t state;
    MmdSpan span;
} MmdStateClassAssignment;

typedef struct {
    MmdDirection direction;
    const MmdState *states;
    size_t state_count;
    const MmdStateRegion *regions;
    size_t region_count;
    const MmdStateTransition *transitions;
    size_t transition_count;
    const MmdStateNote *notes;
    size_t note_count;
    const MmdStateClassDef *class_defs;
    size_t class_def_count;
    const MmdStateClassAssignment *class_assignments;
    size_t class_assignment_count;
    const char *acc_title;
    const char *acc_descr;
    MmdSpan acc_title_span;
    MmdSpan acc_descr_span;
} MmdStateDiagram;

#define MMD_MAX_GANTT_SECTIONS 512u
#define MMD_MAX_GANTT_TASKS 2048u
#define MMD_MAX_GANTT_REFS 8192u
#define MMD_MAX_GANTT_EXCLUDES 2048u
#define MMD_MAX_PIE_SLICES 2048u
#define MMD_MAX_GANTT_ID 63u
#define MMD_MAX_XY_CATEGORIES 2048u
#define MMD_MAX_XY_SERIES 512u
#define MMD_MAX_XY_POINTS 8192u

typedef enum {
    MMD_GANTT_EXPR_IMPLICIT,
    MMD_GANTT_EXPR_DATE,
    MMD_GANTT_EXPR_DURATION,
    MMD_GANTT_EXPR_AFTER,
    MMD_GANTT_EXPR_UNTIL
} MmdGanttExprKind;

typedef enum {
    MMD_GANTT_DURATION_NONE,
    MMD_GANTT_DURATION_MILLISECOND,
    MMD_GANTT_DURATION_SECOND,
    MMD_GANTT_DURATION_MINUTE,
    MMD_GANTT_DURATION_HOUR,
    MMD_GANTT_DURATION_DAY,
    MMD_GANTT_DURATION_WEEK,
    MMD_GANTT_DURATION_MONTH,
    MMD_GANTT_DURATION_YEAR
} MmdGanttDurationUnit;

typedef enum {
    MMD_GANTT_FLAG_ACTIVE = 1,
    MMD_GANTT_FLAG_DONE = 2,
    MMD_GANTT_FLAG_CRIT = 4,
    MMD_GANTT_FLAG_MILESTONE = 8,
    MMD_GANTT_FLAG_VERT = 16
} MmdGanttFlag;

typedef enum {
    MMD_XY_ORIENTATION_VERTICAL,
    MMD_XY_ORIENTATION_HORIZONTAL
} MmdXYOrientation;

typedef enum {
    MMD_XY_AXIS_ABSENT,
    MMD_XY_AXIS_AUTO,
    MMD_XY_AXIS_RANGE,
    MMD_XY_AXIS_CATEGORIES
} MmdXYAxisKind;

typedef enum {
    MMD_XY_SERIES_BAR,
    MMD_XY_SERIES_LINE
} MmdXYSeriesKind;

typedef struct {
    const char *title;
    const char *acc_title;
    const char *acc_descr;
    const char *frontmatter;
    MmdSpan title_span;
    MmdSpan acc_title_span;
    MmdSpan acc_descr_span;
    MmdSpan frontmatter_span;
    MmdSpan header_span;
} MmdChartMeta;

typedef struct {
    const char *id;
    MmdSpan span;
    size_t task_index;
} MmdGanttRef;

typedef struct {
    const char *text;
    MmdSpan span;
} MmdGanttExclude;

typedef struct {
    MmdGanttExprKind kind;
    const char *text;
    MmdSpan span;
    double duration_value;
    MmdGanttDurationUnit duration_unit;
    const MmdGanttRef *refs;
    size_t ref_count;
    size_t previous_task;
} MmdGanttExpr;

typedef struct {
    const char *label;
    const char *id;
    MmdSpan label_span;
    MmdSpan id_span;
    MmdSpan span;
    size_t section_index;
    int flags;
    MmdGanttExpr start;
    MmdGanttExpr end;
} MmdGanttTask;

typedef struct {
    const char *name;
    MmdSpan name_span;
    MmdSpan span;
    size_t first_task;
    size_t task_count;
} MmdGanttSection;

typedef struct {
    MmdChartMeta meta;
    const MmdGanttSection *sections;
    size_t section_count;
    const MmdGanttTask *tasks;
    size_t task_count;
    const MmdGanttExclude *excludes;
    size_t exclude_count;
    const char *date_format;
    const char *axis_format;
    const char *tick_interval;
    const char *weekday;
    const char *weekend;
    const char *today_marker;
    MmdSpan date_format_span;
    MmdSpan axis_format_span;
    MmdSpan tick_interval_span;
    MmdSpan weekday_span;
    MmdSpan weekend_span;
    MmdSpan today_marker_span;
} MmdGantt;

typedef struct {
    const char *label;
    double value;
    MmdSpan span;
    MmdSpan label_span;
    MmdSpan value_span;
} MmdPieSlice;

typedef struct {
    MmdChartMeta meta;
    int show_data;
    MmdSpan show_data_span;
    const MmdPieSlice *slices;
    size_t slice_count;
} MmdPie;

typedef struct {
    const char *text;
    MmdSpan span;
} MmdXYCategory;

typedef struct {
    double value;
    const char *label;
    MmdSpan span;
    MmdSpan value_span;
    MmdSpan label_span;
} MmdXYPoint;

typedef struct {
    MmdXYAxisKind kind;
    const char *title;
    MmdSpan span;
    MmdSpan title_span;
    double min;
    double max;
    MmdSpan min_span;
    MmdSpan max_span;
    const MmdXYCategory *categories;
    size_t category_count;
} MmdXYAxis;

typedef struct {
    MmdXYSeriesKind kind;
    const char *name;
    MmdSpan name_span;
    MmdSpan span;
    const MmdXYPoint *points;
    size_t point_count;
} MmdXYSeries;

typedef struct {
    MmdChartMeta meta;
    MmdXYOrientation orientation;
    MmdSpan orientation_span;
    MmdXYAxis x_axis;
    MmdXYAxis y_axis;
    const MmdXYSeries *series;
    size_t series_count;
} MmdXYChart;

#define MMD_MAX_CLASS_NODES 512u
#define MMD_MAX_CLASS_RELATIONS 2048u
#define MMD_MAX_CLASS_NAMESPACES 512u
#define MMD_MAX_CLASS_MEMBERS 8192u
#define MMD_MAX_CLASS_ANNOTATION_NOTES_STYLE 2048u

typedef enum {
    MMD_CLASS_NODE_NORMAL,
    MMD_CLASS_NODE_LOLLIPOP
} MmdClassNodeKind;

typedef enum {
    MMD_CLASS_MEMBER_FIELD,
    MMD_CLASS_MEMBER_METHOD
} MmdClassMemberKind;

typedef enum {
    MMD_CLASS_VIS_NONE,
    MMD_CLASS_VIS_PUBLIC,
    MMD_CLASS_VIS_PRIVATE,
    MMD_CLASS_VIS_PROTECTED,
    MMD_CLASS_VIS_PACKAGE
} MmdClassVisibility;

typedef enum {
    MMD_CLASS_LINE_SOLID,
    MMD_CLASS_LINE_DOTTED
} MmdClassLineKind;

typedef enum {
    MMD_CLASS_MARKER_NONE,
    MMD_CLASS_MARKER_TRIANGLE,
    MMD_CLASS_MARKER_COMPOSITION,
    MMD_CLASS_MARKER_AGGREGATION,
    MMD_CLASS_MARKER_ARROW,
    MMD_CLASS_MARKER_OPEN
} MmdClassMarker;

typedef struct {
    const char *id;
    const char *label;
    const char *generic;
    MmdClassNodeKind kind;
    size_t namespace_index;
    MmdSpan first_span;
    MmdSpan declaration_span;
    MmdSpan id_span;
    MmdSpan label_span;
    MmdSpan generic_span;
} MmdClassNode;

typedef struct {
    size_t owner;
    MmdClassMemberKind kind;
    MmdClassVisibility visibility;
    int is_abstract;
    int is_static;
    const char *declaration;
    const char *arguments;
    const char *return_type;
    MmdSpan span;
    MmdSpan declaration_span;
    MmdSpan arguments_span;
    MmdSpan return_type_span;
} MmdClassMember;

typedef struct {
    size_t left;
    size_t right;
    MmdClassLineKind line;
    MmdClassMarker left_marker;
    MmdClassMarker right_marker;
    const char *left_multiplicity;
    const char *right_multiplicity;
    const char *label;
    MmdSpan span;
    MmdSpan operator_span;
    MmdSpan left_marker_span;
    MmdSpan right_marker_span;
    MmdSpan left_multiplicity_span;
    MmdSpan right_multiplicity_span;
    MmdSpan label_span;
} MmdClassRelation;

typedef struct {
    const char *path;
    const char *display_name;
    size_t parent;
    int implicit;
    MmdSpan id_span;
    MmdSpan label_span;
    MmdSpan declaration_span;
} MmdClassNamespace;

typedef struct {
    size_t target;
    const char *text;
    MmdSpan span;
    MmdSpan text_span;
} MmdClassAnnotation;

typedef struct {
    size_t target;
    const char *text;
    MmdSpan span;
    MmdSpan text_span;
} MmdClassNote;

typedef struct {
    const char *class_name;
    const char *target;
    size_t target_index;
    size_t class_def_index;
    MmdSpan span;
} MmdClassStyleAssignment;

typedef struct {
    MmdChartMeta meta;
    MmdDirection direction;
    MmdSpan direction_span;
    const MmdClassNode *nodes;
    size_t node_count;
    const MmdClassMember *members;
    size_t member_count;
    const MmdClassRelation *relations;
    size_t relation_count;
    const MmdClassNamespace *namespaces;
    size_t namespace_count;
    const MmdClassAnnotation *annotations;
    size_t annotation_count;
    const MmdClassNote *notes;
    size_t note_count;
    const MmdClassDef *class_defs;
    size_t class_def_count;
    const MmdClassStyleAssignment *style_assignments;
    size_t style_assignment_count;
} MmdClassDiagram;

const MmdClassDiagram *mmd_diagram_class(const MmdDiagram *diagram);

#define MMD_MAX_ER_ENTITIES 512u
#define MMD_MAX_ER_RELATIONS 2048u
#define MMD_MAX_ER_SUBGRAPHS 512u
#define MMD_MAX_ER_ATTRIBUTES 8192u
#define MMD_MAX_ER_STYLE 2048u

#define MMD_ER_KEY_PK 1
#define MMD_ER_KEY_FK 2
#define MMD_ER_KEY_UK 4

typedef enum {
    MMD_ER_CARD_NONE,
    MMD_ER_CARD_ZERO_ONE,
    MMD_ER_CARD_ONE,
    MMD_ER_CARD_ZERO_MANY,
    MMD_ER_CARD_ONE_MANY
} MmdErCardinality;

typedef enum {
    MMD_ER_ENDPOINT_ENTITY,
    MMD_ER_ENDPOINT_SUBGRAPH
} MmdErEndpointKind;

typedef enum {
    MMD_ER_RELATION_IDENTIFIED,
    MMD_ER_RELATION_NON_IDENTIFIED
} MmdErRelationKind;

typedef struct {
    const char *id;
    const char *display_name;
    const char *alias;
    size_t subgraph;
    MmdSpan first_span;
    MmdSpan declaration_span;
    MmdSpan id_span;
    MmdSpan alias_span;
} MmdErEntity;

typedef struct {
    size_t owner;
    const char *type;
    const char *name;
    int optional;
    int key_bits;
    const char *comment;
    MmdSpan span;
    MmdSpan type_span;
    MmdSpan name_span;
    MmdSpan comment_span;
} MmdErAttribute;

typedef struct {
    MmdErEndpointKind left_kind;
    size_t left;
    MmdErEndpointKind right_kind;
    size_t right;
    MmdErCardinality left_cardinality;
    MmdErCardinality right_cardinality;
    MmdErRelationKind relation_kind;
    const char *label;
    MmdSpan span;
    MmdSpan operator_span;
    MmdSpan left_endpoint_span;
    MmdSpan right_endpoint_span;
    MmdSpan left_cardinality_span;
    MmdSpan right_cardinality_span;
    MmdSpan label_span;
} MmdErRelation;

typedef struct {
    const char *id;
    const char *display_name;
    size_t parent;
    MmdDirection direction;
    int has_direction;
    MmdSpan direction_span;
    MmdSpan span;
    MmdSpan id_span;
    MmdSpan label_span;
} MmdErSubgraph;

typedef struct {
    const char *class_name;
    const char *target;
    size_t target_index;
    MmdErEndpointKind target_kind;
    size_t class_def_index;
    MmdSpan span;
} MmdErStyleAssignment;
typedef struct {
    MmdChartMeta meta;
    MmdDirection direction;
    MmdSpan direction_span;
    const MmdErEntity *entities;
    size_t entity_count;
    const MmdErAttribute *attributes;
    size_t attribute_count;
    const MmdErRelation *relations;
    size_t relation_count;
    const MmdErSubgraph *subgraphs;
    size_t subgraph_count;
    const MmdClassDef *class_defs;
    size_t class_def_count;
    const MmdErStyleAssignment *style_assignments;
    size_t style_assignment_count;
} MmdErDiagram;

const MmdErDiagram *mmd_diagram_er(const MmdDiagram *diagram);

#define MMD_MAX_USECASE_NODES 512u
#define MMD_MAX_USECASE_BOUNDARIES 512u
#define MMD_MAX_USECASE_RELATIONS 2048u
#define MMD_MAX_USECASE_NOTES 2048u
#define MMD_MAX_USECASE_STYLE_RECORDS 2048u
#define MMD_MAX_USECASE_METADATA 2048u
#define MMD_MAX_USECASE_STATEMENTS MMD_MAX_INPUT_BYTES

typedef enum {
    MMD_USECASE_NODE_ACTOR,
    MMD_USECASE_NODE_USECASE,
    MMD_USECASE_NODE_JSON
} MmdUsecaseNodeKind;

typedef enum {
    MMD_USECASE_SHAPE_ELLIPSE,
    MMD_USECASE_SHAPE_RECT
} MmdUsecaseShape;

typedef enum {
    MMD_USECASE_ACTOR_NORMAL,
    MMD_USECASE_ACTOR_HOLLOW,
    MMD_USECASE_ACTOR_AWESOME,
    MMD_USECASE_ACTOR_ICON
} MmdUsecaseActorKind;

typedef enum {
    MMD_USECASE_BOUNDARY_RECT,
    MMD_USECASE_BOUNDARY_PACKAGE
} MmdUsecaseBoundaryKind;

typedef enum {
    MMD_USECASE_RELATION_ASSOCIATION,
    MMD_USECASE_RELATION_INCLUDE,
    MMD_USECASE_RELATION_EXTEND,
    MMD_USECASE_RELATION_GENERALIZATION
} MmdUsecaseRelationKind;

typedef enum {
    MMD_USECASE_MARKER_NONE,
    MMD_USECASE_MARKER_ARROW,
    MMD_USECASE_MARKER_CIRCLE,
    MMD_USECASE_MARKER_CROSS,
    MMD_USECASE_MARKER_GENERALIZATION
} MmdUsecaseMarker;

typedef enum {
    MMD_USECASE_ANIMATION_NONE,
    MMD_USECASE_ANIMATION_FAST,
    MMD_USECASE_ANIMATION_SLOW
} MmdUsecaseAnimationSpeed;

typedef enum {
    MMD_USECASE_TARGET_NODE,
    MMD_USECASE_TARGET_BOUNDARY,
    MMD_USECASE_TARGET_RELATION
} MmdUsecaseTargetKind;

typedef enum {
    MMD_USECASE_STYLE_CLASS_DEF,
    MMD_USECASE_STYLE_CLASS_ASSIGNMENT,
    MMD_USECASE_STYLE_DIRECT
} MmdUsecaseStyleKind;

typedef enum {
    MMD_USECASE_STATEMENT_BLANK,
    MMD_USECASE_STATEMENT_COMMENT,
    MMD_USECASE_STATEMENT_DIRECTION,
    MMD_USECASE_STATEMENT_ACC_TITLE,
    MMD_USECASE_STATEMENT_ACC_DESCR,
    MMD_USECASE_STATEMENT_ACTOR,
    MMD_USECASE_STATEMENT_USECASE,
    MMD_USECASE_STATEMENT_BOUNDARY_START,
    MMD_USECASE_STATEMENT_BOUNDARY_END,
    MMD_USECASE_STATEMENT_RELATION,
    MMD_USECASE_STATEMENT_NOTE,
    MMD_USECASE_STATEMENT_JSON,
    MMD_USECASE_STATEMENT_CLASS_DEF,
    MMD_USECASE_STATEMENT_CLASS_ASSIGNMENT,
    MMD_USECASE_STATEMENT_STYLE,
    MMD_USECASE_STATEMENT_METADATA
} MmdUsecaseStatementKind;

typedef struct {
    const char *id;
    MmdSpan id_span;
    const char *label;
    MmdLabelFormat label_format;
    MmdSpan label_span;
    MmdUsecaseNodeKind kind;
    MmdUsecaseShape shape;
    MmdUsecaseActorKind actor_kind;
    MmdSpan type_span;
    const char *icon;
    MmdSpan icon_span;
    int business;
    MmdSpan business_span;
    const char *stereotype;
    MmdSpan stereotype_span;
    size_t boundary;
    int is_explicit;
    const char *json;
    MmdSpan json_span;
    MmdSpan first_span;
    MmdSpan span;
} MmdUsecaseNode;

typedef struct {
    const char *id;
    MmdSpan id_span;
    const char *title;
    MmdLabelFormat title_format;
    MmdSpan title_span;
    MmdUsecaseBoundaryKind kind;
    MmdSpan type_span;
    const size_t *members;
    size_t member_count;
    MmdSpan span;
} MmdUsecaseBoundary;

typedef struct {
    size_t left;
    size_t right;
    MmdSpan left_span;
    MmdSpan right_span;
    const char *id;
    MmdSpan id_span;
    MmdUsecaseRelationKind kind;
    MmdUsecaseMarker left_marker;
    MmdUsecaseMarker right_marker;
    MmdSpan left_marker_span;
    MmdSpan right_marker_span;
    size_t minlen;
    MmdSpan operator_span;
    const char *label;
    MmdLabelFormat label_format;
    MmdSpan label_span;
    int animation_enabled;
    MmdUsecaseAnimationSpeed animation_speed;
    MmdSpan animation_span;
    MmdSpan span;
} MmdUsecaseRelation;

typedef struct {
    size_t target;
    MmdSpan target_span;
    const char *label;
    MmdLabelFormat label_format;
    MmdSpan label_span;
    MmdSpan span;
} MmdUsecaseNote;

typedef struct {
    MmdUsecaseStyleKind kind;
    MmdUsecaseTargetKind target_kind;
    size_t target_index;
    const char *target_name;
    MmdSpan target_span;
    const char *class_name;
    MmdSpan class_name_span;
    const MmdAttribute *properties;
    size_t property_count;
    MmdSpan span;
} MmdUsecaseStyleRecord;

typedef struct {
    const char *target_name;
    MmdSpan target_span;
    MmdUsecaseTargetKind target_kind;
    size_t target_index;
    const MmdAttribute *attributes;
    size_t attribute_count;
    MmdSpan span;
} MmdUsecaseMetadataRecord;

typedef struct {
    MmdUsecaseStatementKind kind;
    MmdSpan span;
    size_t record_index;
    size_t record_count;
} MmdUsecaseStatement;

typedef struct {
    MmdChartMeta meta;
    MmdDirection direction;
    MmdSpan direction_span;
    const MmdUsecaseNode *nodes;
    size_t node_count;
    const MmdUsecaseBoundary *boundaries;
    size_t boundary_count;
    const MmdUsecaseRelation *relations;
    size_t relation_count;
    const MmdUsecaseNote *notes;
    size_t note_count;
    const MmdUsecaseStyleRecord *styles;
    size_t style_count;
    const MmdUsecaseMetadataRecord *metadata;
    size_t metadata_count;
    const MmdUsecaseStatement *statements;
    size_t statement_count;
} MmdUsecaseDiagram;

#define MMD_MAX_TREE_NODES 4096u
#define MMD_MAX_TREEMAP_CLASS_DEFS 1024u
#define MMD_TREE_NO_PARENT ((size_t)-1)

typedef enum {
    MMD_TREEMAP_SECTION,
    MMD_TREEMAP_LEAF
} MmdTreemapNodeKind;

typedef struct {
    const char *label;
    size_t parent;
    size_t depth;
    MmdSpan span;
    MmdSpan label_span;
    const char *class_name;
    MmdSpan class_span;
    MmdTreemapNodeKind kind;
    double value;
    MmdSpan value_span;
} MmdTreemapNode;

typedef struct {
    const char *name;
    const char *style_text;
    MmdSpan span;
    MmdSpan name_span;
    MmdSpan style_span;
} MmdTreemapClassDef;

typedef struct {
    MmdChartMeta meta;
    const MmdTreemapNode *nodes;
    size_t node_count;
    const MmdTreemapClassDef *class_defs;
    size_t class_def_count;
} MmdTreemap;

typedef enum {
    MMD_TREE_ICON_OMITTED,
    MMD_TREE_ICON_HIDDEN,
    MMD_TREE_ICON_REFERENCE
} MmdTreeIconKind;

typedef struct {
    const char *label;
    size_t parent;
    size_t depth;
    MmdSpan span;
    MmdSpan label_span;
    const char *class_name;
    MmdSpan class_span;
    int is_directory;
    MmdTreeIconKind icon_kind;
    const char *icon_name;
    MmdSpan icon_span;
    const char *description;
    MmdSpan description_span;
} MmdTreeViewNode;

typedef struct {
    MmdChartMeta meta;
    const MmdTreeViewNode *nodes;
    size_t node_count;
} MmdTreeView;

#define MMD_BLOCK_NO_PARENT ((size_t)-1)
#define MMD_MAX_BLOCK_COLUMNS 4096u
#define MMD_MAX_BLOCK_WIDTH 4096u
#define MMD_MAX_BLOCK_ITEMS 4096u
#define MMD_MAX_BLOCK_EDGES 4096u
#define MMD_MAX_BLOCK_STYLES 4096u
#define MMD_MAX_BLOCK_DIRECTIONS 6u
#define MMD_MAX_PACKET_FIELDS 4096u

typedef enum {
    MMD_BLOCK_ITEM_NORMAL,
    MMD_BLOCK_ITEM_COMPOSITE,
    MMD_BLOCK_ITEM_ARROW,
    MMD_BLOCK_ITEM_SPACE
} MmdBlockItemKind;

typedef enum {
    MMD_BLOCK_EDGE_DIRECTED,
    MMD_BLOCK_EDGE_UNDIRECTED,
    MMD_BLOCK_EDGE_BIDIRECTIONAL
} MmdBlockEdgeKind;

typedef enum {
    MMD_BLOCK_ARROW_LEFT,
    MMD_BLOCK_ARROW_RIGHT,
    MMD_BLOCK_ARROW_UP,
    MMD_BLOCK_ARROW_DOWN,
    MMD_BLOCK_ARROW_X,
    MMD_BLOCK_ARROW_Y
} MmdBlockArrowDirection;

typedef enum {
    MMD_BLOCK_STYLE_STYLE,
    MMD_BLOCK_STYLE_CLASS_DEF,
    MMD_BLOCK_STYLE_CLASS_ASSIGN,
    MMD_BLOCK_STYLE_INLINE_CLASS
} MmdBlockStyleKind;

typedef struct {
    int has_spec;
    int is_auto;
    size_t count;
    MmdSpan span;
} MmdBlockColumns;

typedef struct {
    MmdBlockItemKind kind;
    MmdShape shape;
    const char *id;
    const char *label;
    size_t parent;
    size_t width;
    int width_specified;
    const MmdBlockColumns *columns;
    const MmdBlockArrowDirection *directions;
    size_t direction_count;
    MmdSpan span;
    MmdSpan id_span;
    MmdSpan label_span;
    MmdSpan shape_span;
    MmdSpan width_span;
    MmdSpan columns_span;
    MmdSpan end_span;
} MmdBlockItem;

typedef struct {
    size_t from;
    size_t to;
    MmdBlockEdgeKind kind;
    const char *label;
    MmdSpan span;
    MmdSpan from_span;
    MmdSpan to_span;
    MmdSpan operator_span;
    MmdSpan label_span;
} MmdBlockEdge;

typedef struct {
    MmdBlockStyleKind kind;
    const char *target;
    const char *class_name;
    const char *text;
    MmdSpan span;
    MmdSpan target_span;
    MmdSpan class_span;
    MmdSpan text_span;
} MmdBlockStyle;

typedef struct {
    MmdChartMeta meta;
    MmdBlockColumns root_columns;
    const MmdBlockItem *items;
    size_t item_count;
    const MmdBlockEdge *edges;
    size_t edge_count;
    const MmdBlockStyle *styles;
    size_t style_count;
} MmdBlockDiagram;

typedef enum {
    MMD_PACKET_SPEC_SINGLE,
    MMD_PACKET_SPEC_ABSOLUTE,
    MMD_PACKET_SPEC_RELATIVE
} MmdPacketSpecKind;

typedef struct {
    MmdPacketSpecKind spec;
    uint32_t start_bit;
    uint32_t end_bit;
    uint32_t bit_count;
    const char *label;
    MmdSpan span;
    MmdSpan spec_span;
    MmdSpan label_span;
} MmdPacketField;

typedef struct {
    MmdChartMeta meta;
    const MmdPacketField *fields;
    size_t field_count;
    uint32_t total_bits;
    const char *config_yaml;
    MmdSpan config_span;
} MmdPacketDiagram;

const MmdBlockDiagram *mmd_diagram_block(const MmdDiagram *diagram);
const MmdPacketDiagram *mmd_diagram_packet(const MmdDiagram *diagram);

#define MMD_MAX_RADAR_AXES 256u
#define MMD_MAX_RADAR_CURVES 256u
#define MMD_MAX_RADAR_VALUES 16384u
#define MMD_MAX_VENN_SETS 256u
#define MMD_MAX_VENN_REGIONS 1024u
#define MMD_MAX_VENN_TEXTS 4096u
#define MMD_MAX_VENN_STYLES 4096u
#define MMD_MAX_VENN_REGION_MEMBERS 64u
#define MMD_MAX_VENN_MEMBER_REFS 16384u

typedef struct {
    const char *id;
    const char *label;
    MmdSpan span;
    MmdSpan id_span;
    MmdSpan label_span;
} MmdRadarAxis;

typedef enum {
    MMD_RADAR_VALUE_POSITIONAL,
    MMD_RADAR_VALUE_NAMED
} MmdRadarValueKind;

typedef struct {
    size_t axis_index;
    double value;
    MmdSpan value_span;
    MmdSpan axis_name_span;
} MmdRadarValue;

typedef struct {
    const char *id;
    const char *label;
    MmdSpan span;
    MmdSpan id_span;
    MmdSpan label_span;
    MmdRadarValueKind value_kind;
    const MmdRadarValue *values;
    size_t value_count;
} MmdRadarCurve;

typedef enum {
    MMD_RADAR_GRATICULE_CIRCLE,
    MMD_RADAR_GRATICULE_POLYGON
} MmdRadarGraticule;

typedef struct {
    int show_legend_set;
    int show_legend;
    MmdSpan show_legend_span;
    int min_set;
    double min;
    MmdSpan min_span;
    int max_set;
    double max;
    MmdSpan max_span;
    int graticule_set;
    MmdRadarGraticule graticule;
    MmdSpan graticule_span;
    int ticks_set;
    uint32_t ticks;
    MmdSpan ticks_span;
} MmdRadarOptions;

typedef struct {
    MmdChartMeta meta;
    const MmdRadarAxis *axes;
    size_t axis_count;
    const MmdRadarCurve *curves;
    size_t curve_count;
    MmdRadarOptions options;
} MmdRadarDiagram;

typedef enum {
    MMD_VENN_TARGET_SET,
    MMD_VENN_TARGET_REGION,
    MMD_VENN_TARGET_TEXT
} MmdVennTargetKind;

typedef struct {
    const char *id;
    const char *label;
    MmdSpan span;
    MmdSpan id_span;
    MmdSpan label_span;
    int size_set;
    double size;
    MmdSpan size_span;
} MmdVennSet;

typedef struct {
    const char *label;
    MmdSpan span;
    MmdSpan label_span;
    const size_t *members;
    const MmdSpan *member_spans;
    size_t member_count;
    int size_set;
    double size;
    MmdSpan size_span;
} MmdVennRegion;

typedef struct {
    const char *id;
    const char *label;
    MmdSpan span;
    MmdSpan id_span;
    MmdSpan label_span;
    MmdVennTargetKind parent_kind;
    size_t parent_index;
} MmdVennText;

typedef struct {
    MmdVennTargetKind target_kind;
    size_t target_index;
    const char *target;
    MmdSpan target_span;
    const char *body;
    MmdSpan body_span;
    MmdSpan span;
} MmdVennStyle;

typedef struct {
    MmdChartMeta meta;
    const MmdVennSet *sets;
    size_t set_count;
    const MmdVennRegion *regions;
    size_t region_count;
    const MmdVennText *texts;
    size_t text_count;
    const MmdVennStyle *styles;
    size_t style_count;
} MmdVennDiagram;

#define MMD_MAX_C4_ELEMENTS 2048u
#define MMD_MAX_C4_BOUNDARIES 256u
#define MMD_MAX_C4_NESTING_DEPTH 32u
#define MMD_MAX_C4_RELATIONS 4096u
#define MMD_MAX_C4_UPDATES 1024u
#define MMD_MAX_C4_ARGS 16u

typedef enum {
    MMD_C4_CONTEXT,
    MMD_C4_CONTAINER,
    MMD_C4_COMPONENT,
    MMD_C4_DYNAMIC,
    MMD_C4_DEPLOYMENT
} MmdC4Kind;

typedef enum {
    MMD_C4_ELEMENT_PERSON,
    MMD_C4_ELEMENT_SYSTEM,
    MMD_C4_ELEMENT_SYSTEM_DB,
    MMD_C4_ELEMENT_SYSTEM_QUEUE,
    MMD_C4_ELEMENT_CONTAINER,
    MMD_C4_ELEMENT_CONTAINER_DB,
    MMD_C4_ELEMENT_CONTAINER_QUEUE,
    MMD_C4_ELEMENT_COMPONENT,
    MMD_C4_ELEMENT_COMPONENT_DB,
    MMD_C4_ELEMENT_COMPONENT_QUEUE,
    MMD_C4_ELEMENT_NODE
} MmdC4ElementKind;

typedef enum {
    MMD_C4_BOUNDARY_GENERIC,
    MMD_C4_BOUNDARY_ENTERPRISE,
    MMD_C4_BOUNDARY_SYSTEM,
    MMD_C4_BOUNDARY_CONTAINER
} MmdC4BoundaryKind;

typedef enum {
    MMD_C4_RELATION_REL,
    MMD_C4_RELATION_BI_REL,
    MMD_C4_RELATION_REL_BACK,
    MMD_C4_RELATION_REL_INDEX
} MmdC4RelationKind;

typedef enum {
    MMD_C4_DIRECTION_NONE,
    MMD_C4_DIRECTION_UP,
    MMD_C4_DIRECTION_DOWN,
    MMD_C4_DIRECTION_LEFT,
    MMD_C4_DIRECTION_RIGHT
} MmdC4DirectionHint;

typedef enum {
    MMD_C4_UPDATE_ELEMENT_STYLE,
    MMD_C4_UPDATE_REL_STYLE,
    MMD_C4_UPDATE_LAYOUT_CONFIG
} MmdC4UpdateKind;

typedef enum {
    MMD_C4_PLACEMENT_NONE,
    MMD_C4_PLACEMENT_LEFT,
    MMD_C4_PLACEMENT_RIGHT
} MmdC4PlacementHint;

typedef enum {
    MMD_C4_ENDPOINT_NONE,
    MMD_C4_ENDPOINT_ELEMENT,
    MMD_C4_ENDPOINT_BOUNDARY
} MmdC4EndpointKind;

typedef struct {
    const char *value;
    MmdSpan span;
    int set;
} MmdC4StringField;

typedef struct {
    double value;
    MmdSpan span;
    int set;
} MmdC4NumberField;

typedef struct {
    uint32_t value;
    MmdSpan span;
    int set;
} MmdC4UintField;

typedef struct {
    MmdC4ElementKind kind;
    int external;
    MmdC4PlacementHint placement_hint;
    const char *alias;
    MmdSpan alias_span;
    MmdC4StringField label;
    MmdC4StringField descr;
    MmdC4StringField techn;
    MmdC4StringField sprite;
    MmdC4StringField tags;
    MmdC4StringField link;
    size_t parent_boundary; size_t parent_node;
    MmdSpan span;
} MmdC4Element;

typedef struct {
    MmdC4BoundaryKind kind;
    const char *alias;
    MmdSpan alias_span;
    MmdC4StringField label;
    MmdC4StringField type;
    MmdC4StringField tags;
    MmdC4StringField link;
    size_t parent_boundary;
    MmdSpan span;
    MmdSpan block_span;
} MmdC4Boundary;

typedef struct {
    MmdC4RelationKind kind;
    MmdC4DirectionHint direction_hint;
    const char *from_alias;
    MmdSpan from_span;
    size_t from_index;
    MmdC4EndpointKind from_kind;
    const char *to_alias;
    MmdSpan to_span;
    size_t to_index;
    MmdC4EndpointKind to_kind;
    MmdC4StringField label;
    MmdC4StringField techn;
    MmdC4StringField descr;
    MmdC4StringField sprite;
    MmdC4StringField tags;
    MmdC4StringField link;
    MmdC4UintField index;
    MmdSpan span;
} MmdC4Relation;

typedef struct {
    MmdC4UpdateKind kind;
    const char *target_alias;
    MmdSpan target_span;
    size_t target_index;
    const char *from_alias;
    MmdSpan from_span;
    size_t from_index;
    const char *to_alias;
    MmdSpan to_span;
    size_t to_index;
    MmdC4StringField bg_color;
    MmdC4StringField font_color;
    MmdC4StringField border_color;
    MmdC4StringField shadowing;
    MmdC4StringField shape;
    MmdC4StringField sprite;
    MmdC4StringField techn;
    MmdC4StringField legend_text;
    MmdC4StringField legend_sprite;
    MmdC4StringField text_color;
    MmdC4StringField line_color;
    MmdC4NumberField offset_x;
    MmdC4NumberField offset_y;
    MmdC4UintField c4_shape_in_row;
    MmdC4UintField c4_boundary_in_row;
    MmdSpan span;
} MmdC4Update;

typedef struct {
    MmdChartMeta meta;
    MmdC4Kind kind;
    const MmdC4Element *elements;
    size_t element_count;
    const MmdC4Boundary *boundaries;
    size_t boundary_count;
    const MmdC4Relation *relations;
    size_t relation_count;
    const MmdC4Update *updates;
    size_t update_count;
} MmdC4Diagram;

#define MMD_MAX_KANBAN_COLUMNS 256u
#define MMD_MAX_KANBAN_CARDS 4096u
#define MMD_MAX_KANBAN_METADATA_PER_ITEM 32u
#define MMD_MAX_KANBAN_METADATA_TOTAL 8192u
#define MMD_MAX_KANBAN_INDENT_COLUMNS 256u

typedef enum {
    MMD_KANBAN_PRIORITY_UNSET,
    MMD_KANBAN_PRIORITY_UNKNOWN,
    MMD_KANBAN_PRIORITY_VERY_HIGH,
    MMD_KANBAN_PRIORITY_HIGH,
    MMD_KANBAN_PRIORITY_MEDIUM,
    MMD_KANBAN_PRIORITY_LOW,
    MMD_KANBAN_PRIORITY_VERY_LOW
} MmdKanbanPriority;

typedef struct {
    const char *key;
    const char *value;
    MmdSpan span;
    MmdSpan key_span;
    MmdSpan value_span;
} MmdKanbanMetadata;

typedef struct {
    const char *id;
    const char *label;
    MmdSpan span;
    MmdSpan id_span;
    MmdSpan label_span;
    MmdSpan metadata_span;
    size_t first_card;
    size_t card_count;
    size_t first_metadata;
    size_t metadata_count;
    size_t assigned_index;
    size_t ticket_index;
    size_t priority_index;
    MmdKanbanPriority priority;
} MmdKanbanColumn;

typedef struct {
    const char *id;
    const char *label;
    MmdSpan span;
    MmdSpan id_span;
    MmdSpan label_span;
    MmdSpan metadata_span;
    size_t column;
    size_t first_metadata;
    size_t metadata_count;
    size_t assigned_index;
    size_t ticket_index;
    size_t priority_index;
    MmdKanbanPriority priority;
} MmdKanbanCard;

typedef struct {
    MmdChartMeta meta;
    const MmdKanbanColumn *columns;
    size_t column_count;
    const MmdKanbanCard *cards;
    size_t card_count;
    const MmdKanbanMetadata *metadata;
    size_t metadata_count;
} MmdKanbanDiagram;

const MmdRadarDiagram *mmd_diagram_radar(const MmdDiagram *diagram);
const MmdVennDiagram *mmd_diagram_venn(const MmdDiagram *diagram);
const MmdC4Diagram *mmd_diagram_c4(const MmdDiagram *diagram);
const MmdKanbanDiagram *mmd_diagram_kanban(const MmdDiagram *diagram);

const MmdTreemap *mmd_diagram_treemap(const MmdDiagram *diagram);
const MmdTreeView *mmd_diagram_treeview(const MmdDiagram *diagram);
const MmdUsecaseDiagram *mmd_diagram_usecase(const MmdDiagram *diagram);
MmdStatus mmd_parse(const char *utf8, size_t length, MmdGraph **out, MmdDiagnostic *diagnostic);
void mmd_graph_free(MmdGraph *graph);

MmdStatus mmd_parse_diagram(const char *utf8, size_t length, MmdDiagram **out, MmdDiagnostic *diag);
MmdDiagramKind mmd_diagram_kind(const MmdDiagram *diagram);
const MmdGraph *mmd_diagram_flowchart(const MmdDiagram *diagram);
const MmdSequence *mmd_diagram_sequence(const MmdDiagram *diagram);
const MmdStateDiagram *mmd_diagram_state(const MmdDiagram *diagram);
const MmdGantt *mmd_diagram_gantt(const MmdDiagram *diagram);
const MmdPie *mmd_diagram_pie(const MmdDiagram *diagram);
const MmdXYChart *mmd_diagram_xy(const MmdDiagram *diagram);
void mmd_diagram_free(MmdDiagram *diagram);

#ifdef __cplusplus
}
#endif

#endif
