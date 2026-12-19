# Flowchart v13 checks

```mermaid
flowchart TD
  A[Start] --> B[End]
  B --> C
  C -.-> D
  D ==> E
  E --o F
  F --x G
  G o--o H
  H x--x I
  I ~~~ J
  A <--> K
  A --- L
```

```mermaid
flowchart LR
  subgraph SG1 [Subgraph]
    direction LR
    M --> N
  end
  classDef red fill:#f9f,stroke:#333
  class M,N red
  style M fill:#fff,stroke:#333
  linkStyle 0 stroke:#f00,stroke-width:2px
  click M "https://example.com" "Tooltip"
  click N callback
```

```mermaid
---
title: v13 frontmatter
---
flowchart LR
  Q@{ shape: manual-file, label: "File" } -->|label| R
```
