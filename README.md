# mermaid-c

A C11 parser for Mermaid diagrams. The library currently handles flowcharts, sequence diagrams, state diagrams, Gantt charts, pie charts, XY charts, class diagrams, entity relationship diagrams, C4 diagrams, and Kanban boards. It returns diagram data and diagnostics with UTF-8 source byte ranges. Rendering and layout are handled by the caller.

## Build and test

Run from the repository root with GCC or a compatible C compiler. On Windows with MinGW, add `.exe` to the output names and run the executables from the same directory.

```sh
mkdir -p build
cc -std=c11 -Wall -Wextra -Wpedantic -Werror -I. mermaid_parser.c mermaid_sequence.c mermaid_state.c mermaid_chart_common.c mermaid_gantt.c mermaid_pie.c mermaid_xy.c mermaid_class.c mermaid_er.c mermaid_usecase.c mermaid_tree_common.c mermaid_treemap.c mermaid_treeview.c mermaid_block.c mermaid_packet.c mermaid_radar.c mermaid_venn.c mermaid_c4.c mermaid_kanban.c test_mermaid_parser.c -lm -o build/test_mermaid_parser
./build/test_mermaid_parser
```

To print the parsed contents of Mermaid code blocks in Markdown fixtures:

```sh
cc -std=c11 -Wall -Wextra -Wpedantic -Werror -I. mermaid_parser.c mermaid_sequence.c mermaid_state.c mermaid_chart_common.c mermaid_gantt.c mermaid_pie.c mermaid_xy.c mermaid_class.c mermaid_er.c mermaid_usecase.c mermaid_tree_common.c mermaid_treemap.c mermaid_treeview.c mermaid_block.c mermaid_packet.c mermaid_radar.c mermaid_venn.c mermaid_c4.c mermaid_kanban.c viewer.c viewer_state.c viewer_charts.c viewer_class_er.c viewer_usecase.c viewer_trees.c viewer_block_packet.c viewer_radar_venn.c viewer_c4_kanban.c -lm -o build/viewer
./build/viewer tests/flowchart*.md tests/sequence*.md tests/stateDiagram.md tests/gantt.md tests/pie_and_xy_chart.md tests/class.md tests/entityRelationship.md tests/usecase.md tests/treemap_treeview.md tests/block.md tests/packet.md tests/radar_venn.md tests/c4_kanban.md
```

## Verification commands

Run the public API regression tests:

```sh
cc -std=c11 -Wall -Wextra -Wpedantic -Werror -I. mermaid_parser.c mermaid_sequence.c mermaid_state.c mermaid_chart_common.c mermaid_gantt.c mermaid_pie.c mermaid_xy.c mermaid_class.c mermaid_er.c mermaid_usecase.c mermaid_tree_common.c mermaid_treemap.c mermaid_treeview.c mermaid_block.c mermaid_packet.c mermaid_radar.c mermaid_venn.c mermaid_c4.c mermaid_kanban.c test_mermaid_parser.c -lm -o build/test_mermaid_parser
./build/test_mermaid_parser
```

Run allocation-failure injection tests:

```sh
cc -std=c11 -Wall -Wextra -Wpedantic -Werror -I. mermaid_parser.c mermaid_sequence.c mermaid_state.c mermaid_chart_common.c mermaid_gantt.c mermaid_pie.c mermaid_xy.c mermaid_class.c mermaid_er.c mermaid_usecase.c mermaid_tree_common.c mermaid_treemap.c mermaid_treeview.c mermaid_block.c mermaid_packet.c mermaid_radar.c mermaid_venn.c mermaid_c4.c mermaid_kanban.c test_mmd_alloc.c -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=strdup -lm -o build/test_mmd_alloc
./build/test_mmd_alloc
```

Build the viewer, then compare viewer snapshots against the saved expected files. The comparison script expects a built viewer executable as its first argument:

```sh
node verify_viewer_snapshots.cjs build/viewer
```

On Windows, use `build\viewer.exe` and `node.exe` from the configured tools directory. Use `--update`, `--update-radar-venn`, or `--update-c4-kanban` only when intentionally refreshing expected snapshot files.

For sanitizer runs on Linux:

```sh
cc -std=c11 -Wall -Wextra -Wpedantic -Werror -I. -fsanitize=address,undefined -fno-omit-frame-pointer mermaid_parser.c mermaid_sequence.c mermaid_state.c mermaid_chart_common.c mermaid_gantt.c mermaid_pie.c mermaid_xy.c mermaid_class.c mermaid_er.c mermaid_usecase.c mermaid_tree_common.c mermaid_treemap.c mermaid_treeview.c mermaid_block.c mermaid_packet.c mermaid_radar.c mermaid_venn.c mermaid_c4.c mermaid_kanban.c test_mermaid_parser.c -lm -o build/test_mermaid_parser_sanitized
./build/test_mermaid_parser_sanitized
```

For sanitizer runs on Linux (viewer):

```sh
cc -std=c11 -Wall -Wextra -Wpedantic -Werror -I. -fsanitize=address,undefined -fno-omit-frame-pointer mermaid_parser.c mermaid_sequence.c mermaid_state.c mermaid_chart_common.c mermaid_gantt.c mermaid_pie.c mermaid_xy.c mermaid_class.c mermaid_er.c mermaid_usecase.c mermaid_tree_common.c mermaid_treemap.c mermaid_treeview.c mermaid_block.c mermaid_packet.c mermaid_radar.c mermaid_venn.c mermaid_c4.c mermaid_kanban.c viewer.c viewer_state.c viewer_charts.c viewer_class_er.c viewer_usecase.c viewer_trees.c viewer_block_packet.c viewer_radar_venn.c viewer_c4_kanban.c -lm -o build/viewer_sanitized
./build/viewer_sanitized tests/flowchart*.md tests/sequence*.md tests/stateDiagram.md tests/gantt.md tests/pie_and_xy_chart.md tests/class.md tests/entityRelationship.md tests/usecase.md tests/treemap_treeview.md tests/block.md tests/packet.md tests/radar_venn.md tests/c4_kanban.md
```

Include `mermaid_parser.h` and compile the parser source files into the caller. Use `mmd_parse_diagram` with `mmd_diagram_free` for the common API, or `mmd_parse` with `mmd_graph_free` for flowcharts. See the [flowchart parser design](docs/MERMAID-FLOWCHART-PARSER-DESIGN.md), the [library implementation plan](docs/MERMAID-LIBRARY-IMPLEMENTATION.md), the [sequence and state diagram implementation plan](docs/MERMAID-SEQUENCE-STATE-IMPLEMENTATION.md), the [Gantt, pie, and XY chart implementation plan](docs/MERMAID-GANTT-PIE-XY-IMPLEMENTATION.md), and the [class and ER diagram implementation plan](docs/MERMAID-CLASS-ER-IMPLEMENTATION.md), and the [block and packet diagram implementation plan](docs/MERMAID-BLOCK-PACKET-IMPLEMENTATION.md), and the [radar and venn diagram implementation plan](docs/MERMAID-RADAR-VENN-IMPLEMENTATION.md), and the [C4 and Kanban diagram implementation plan](docs/MERMAID-C4-KANBAN-IMPLEMENTATION.md).
