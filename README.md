# mermaid-c

A C11 parser for Mermaid diagrams. The library currently handles flowcharts, sequence diagrams, state diagrams, Gantt charts, pie charts, and XY charts. It returns diagram data and diagnostics with UTF-8 source byte ranges. Rendering and layout are handled by the caller.

## Build and test

Run from the repository root with GCC or a compatible C compiler. On Windows with MinGW, add `.exe` to the output names and run the executables from the same directory.

```sh
mkdir -p build
cc -std=c11 -Wall -Wextra -Wpedantic -Werror mermaid_parser.c mermaid_sequence.c mermaid_state.c mermaid_chart_common.c mermaid_gantt.c mermaid_pie.c mermaid_xy.c test_mermaid_parser.c -lm -o build/test_mermaid_parser
./build/test_mermaid_parser
```

To print the parsed contents of Mermaid code blocks in Markdown fixtures:

```sh
cc -std=c11 -Wall -Wextra -Wpedantic -Werror mermaid_parser.c mermaid_sequence.c mermaid_state.c mermaid_chart_common.c mermaid_gantt.c mermaid_pie.c mermaid_xy.c viewer.c viewer_state.c viewer_charts.c -lm -o build/viewer
./build/viewer tests/flowchart*.md tests/sequence*.md tests/stateDiagram.md tests/gantt.md tests/pie_and_xy_chart.md
```

Include `mermaid_parser.h` and compile the parser source files into the caller. Use `mmd_parse_diagram` with `mmd_diagram_free` for the common API, or `mmd_parse` with `mmd_graph_free` for flowcharts. See the [flowchart parser design](docs/MERMAID-FLOWCHART-PARSER-DESIGN.md), the [library implementation plan](docs/MERMAID-LIBRARY-IMPLEMENTATION.md), the [sequence and state diagram implementation plan](docs/MERMAID-SEQUENCE-STATE-IMPLEMENTATION.md), and the [Gantt, pie, and XY chart implementation plan](docs/MERMAID-GANTT-PIE-XY-IMPLEMENTATION.md).
