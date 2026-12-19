# mermaid-c

A C11 parser for Mermaid diagrams. The library currently handles flowcharts and a subset of sequence diagrams. It returns diagram data and diagnostics with UTF-8 source byte ranges. Rendering and layout are handled by the caller.

## Build and test

Run from the repository root with GCC or a compatible C compiler. On Windows with MinGW, add `.exe` to the output names and run the executables from the same directory.

```sh
mkdir -p build
cc -std=c11 -Wall -Wextra -Wpedantic -Werror \
  mermaid_parser.c mermaid_sequence.c test_mermaid_parser.c \
  -o build/test_mermaid_parser
./build/test_mermaid_parser
```

To print the parsed contents of Mermaid code blocks in Markdown fixtures:

```sh
cc -std=c11 -Wall -Wextra -Wpedantic -Werror \
  mermaid_parser.c mermaid_sequence.c viewer.c -o build/viewer
./build/viewer tests/flowchart*.md tests/sequence*.md
```

Include `mermaid_parser.h` and compile both parser source files into the caller. Use `mmd_parse_diagram` with `mmd_diagram_free` for the common API, or `mmd_parse` with `mmd_graph_free` for flowcharts. See the [flowchart parser design](docs/MERMAID-FLOWCHART-PARSER-DESIGN.md) and the [library implementation plan](docs/MERMAID-LIBRARY-IMPLEMENTATION.md).
