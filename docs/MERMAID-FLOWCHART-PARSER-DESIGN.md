# Mermaid フローチャートパーサ拡張設計・実装指示書

Updated: 2026-12-22
Status: active

## Agent handoff

Status: active
Objective: フローチャートの記法を解析し、記法の誤りと未対応機能を利用者が区別できるようにする。
Completed: F0〜F5の実装と前回レビュー対応済み。フローチャートの辺連鎖で改行を許可し、`tests/flowchart_bad_cases.md` の第9ブロックを修正。MinGWで単体テストと既存144ブロックの出力比較を確認。
Next: 辺の継続行の変更を次回のLinux回帰にも含める。
Decisions: frontmatterの原文と範囲はフローチャートのグラフに保持する。シーケンス図ではfrontmatterを読み飛ばし、元の入力に対するバイト範囲とイベント添字を返す。
Blockers: なし。
References: `mermaid_parser.c`、`mermaid_sequence.c`、`test_mermaid_parser.c`、`tests/`、本書の「Linuxでの追加検証」。
Updated: 2026-12-22

## 対象と完了の定義

2026-12-18に参照した [Mermaid公式フローチャート文書（v13.0.0表示）](https://mermaid.js.org/syntax/flowchart.html) と、そこから参照されるラベル・構成・共通記法のうち、フローチャートに適用される文法を対象とする。既存の `tests/flowchart*.md` も互換性の基準に含める。F0で公式サンプルの版と使用した照合用Mermaidの版を記録し、構文ごとに「構造化済み」「構文認識し原文保持」「対象版の構文外」と、期待する診断をテスト表に登録する。括弧や引用符の組み合わせは公式例または固定版のパーサで確認する。

フローチャート内の構文を解析して、その意味を返せれば `MMD_OK` とする。画像・アイコン、Web操作、曲線やテーマのようにPDFNitasが描画できない機能も、解析結果に保持できるものは `MMD_OK` とし、取込側が警告と原文保持を判断する。明らかに有効な既知の記法で、ライブラリに保存方法がまだなければ `MMD_UNSUPPORTED` とする。このときは機能名と該当範囲を返す。閉じ忘れ、属性値の型違い、許されない組み合わせなどは `MMD_SYNTAX` または既存の個別診断を返す。未知の形状名は `MMD_UNKNOWN_SHAPE`、壊れた属性ブロックは `MMD_INVALID_NAMED_SHAPE`、閉じ忘れたサブグラフは `MMD_UNCLOSED_SUBGRAPH`。未知の属性名は、仕様上許される拡張ならキー・値を保持し、許されない箇所では属性名を含む診断にする。どちらの場合も黙って捨てない。

## コード確認結果

| 項目 | 現在の動作・差分 |
| --- | --- |
| ノード・形状 | `graph` / `flowchart`、方向、旧式の形状、`@{ shape, label }` は実装済み。`A@{ shape: rect, label: "This is a process" }` は矩形として成功する。形状テーブルは多数の別名を持つが、表との全件照合が必要。未知キー付き `@{ shape: rect, typo: true }` は成功してキーが消える。旧式形状へ再定義する際の `shape_name` の解放と、属性形式でのラベル長上限も見直す。 |
| ラベル | 既存の引用付き文字列は読める。`MMD_LABEL_MARKDOWN` は宣言済みだが、旧式ノードのMarkdown文字列はバッククォート込みの `PLAIN` として返る。複数行、エンティティ、HTML、Font Awesomeなどを同じ方針で扱う必要がある。 |
| 辺 | 線種、長さヒント、特殊終端、不可視辺、連鎖、`&` 展開、辺IDの接頭辞は実装経路がある。現行の `arrow_head` は始点と終点を別々に表現できず、`e1@{ curve: stepBefore }` はアイコン扱いの未対応になる。グループ展開時の辺IDは先頭の辺にだけ保持される。 |
| サブグラフ | 基本的な入れ子、内部 `direction`、`end` は実装済み。引用タイトルや引用IDの一部は構文エラーになる。`sg --> B` はサブグラフ `sg` を参照せず、同名の矩形を作る。所属を「開始後に初出したノードの範囲」で表すため、外で初出したノードを内側に記述すると所属から漏れる。 |
| スタイル・操作 | `style` 等は未対応、`:::class` は構文エラー。`click A garbage` は成功するが、操作が検証・保存されない。前方参照の `click` も解決できない。 |
| 設定・共通記法 | フロントマターと設定ディレクティブは未対応。設定、アクセシビリティ、共通ラベル処理の適用範囲をF5で固定する。 |

MinGWで `-std=c11 -Wall -Wextra -Wpedantic -Werror` の単体テストは `OK`。`viewer.c` をビルドし、`flowchart.md`〜`flowchart5.md` の86ブロックで `OK` 77件、`UNSUPPORTED` 5件、`SYNTAX` 4件を確認した。後者4件は `flowchart4.md` の引用付きサブグラフと `flowchart5.md` の3件の `:::class`。`OK` のブロックも、属性・操作・所属・ラベル形式の保持を個別にテストする。必要な実装箇所は `parse_node`、`parse_edge_operator` / `parse_edge`、`parse_subgraph` / `parse_end`、`parse_click` / `parse_statement`。

## 実装順と受け入れ条件

| 工程 | 残作業 | 受け入れ条件 |
| --- | --- | --- |
| F0 診断と検証の基準 | 対象版の公式例・旧記法の互換例を一覧化し、ビルドと結果比較を再現可能にする。診断を構文、値・参照、未対応、上限、メモリ不足で統一し、`MMD_UNSUPPORTED` は判読できた記法に付ける。字句解析では文脈と最長一致で識別子、予約語、`@{`、`:::`, 辺演算子・区切りを判定する。 | 86ブロックの期待値と縮小再現が残る。`A---oB` / `A--- oB`、キーワードの前方一致、CRLF、UTF-8範囲、空入力を比較できる。 |
| F1 ノード・属性・ラベル | 形状表のショート名・別名を全件照合し、既存型は同一型へ正規化し、名前付き図形は正規名と入力名を保持する。識別子の数字・Unicode等は対象版で受理する範囲を確認する。`@{…}` はキー、型付き値、重複、必須項目と範囲を解析し、`shape` / `label`、`icon` / `img` と `form`, `pos`, `w`, `h`, `constraint` を保持する。Markdown文字列、引用符、タイトル、数値・名前付きエンティティ、HTML / `<br>`、Font Awesome記号はラベル種別や元の範囲を保持する。 | 既存の矩形と `@{shape: rect}` が同じ形状になる。重複・未知キーは定義した挙動を返す。カンマ・括弧・引用・改行・日本語・エンティティで終端がずれない。画像・アイコンのテスト3件を構造化する。 |
| F2 辺・メタデータ | 始点・終点マーカーを別々に記録し、線種・不可視フラグ・最小長・ラベルと独立させる。通常、点線、太線、不可視、単方向・双方向、丸・×、長さ、ラベルの組み合わせを公式例で照合する。`e1@-->` と後続 `e1@{ animate, animation, curve, step }` を解決する。連鎖と `&` 展開は入力順を保ち、辺IDの帰属と重複・前方参照は互換性テストで固定する。 | 左右で異なる終端、不可視辺、長さ付きラベル、一括展開、同じ辺の複数メタデータ文を確認する。`flowchart4.md` の属性付き辺が期待どおりの辺を参照する。 |
| F3 サブグラフ | 引用タイトル、明示IDと表示名、引用IDの互換例、入れ子と方向の明示・継承を解析する。所属は明示的な添字リストで保持する。辺の各端点は「ノードまたはサブグラフ」の種類と添字を持たせ、定義後に前方参照を解決する。方向の描画上の適用可否はレイアウト側へ渡す。 | 先に宣言したノードの所属、ネスト、相互接続、`subgraph` の前方参照、閉じ忘れ、同名衝突を検証する。`sg --> B` で余分な矩形を作らない。 |
| F4 スタイル・操作 | `style`, `classDef`, `class`, `:::`, `linkStyle` を検証し、定義・割り当て・参照順、複数対象、`default`、エスケープ済み区切りを保持する。`linkStyle` の番号は展開後の入力順の辺に解決する。`click` はURL・`href`・コールバック名・`call`、ツールチップ、ターゲットを区別して保存する。 | `flowchart5.md` の4件がスタイル情報付きで成功する。不正なクリック引数で構文エラーを返す。有効な `click` はURLとコールバックを区別し、前方参照、余分なトークン、引用内セミコロンを検証する。 |
| F5 共通記法と互換性 | 先頭のYAMLフロントマター、既存の設定ディレクティブ、タイトル、アクセシビリティ項目、`flowchart-elk` の扱いを固定する。設定の境界とデータ構造を検証し、既知項目と未知設定の原文を保持する。グリッド指定、埋め込み図など対象版がフローチャートで明示する拡張は、構文を検証して原文と範囲を保持する。 | 設定付きフローチャートへ到達でき、壊れた設定と描画未対応の設定が別診断になる。すべての仕様行に正例・壊した例・保存内容のテストがある。 |

## API・保存と検証の共通条件

- `mmd_parse`、`mmd_parse_diagram`、アクセサー、既存の列挙値とフィールドを維持する。追加データは末尾フィールドまたは読み取り専用アクセサーで公開し、既存の呼び出し方のまま再ビルドできるようにする。旧バイナリ互換は別途、構造体サイズと配列の要素幅を含めて判定する。旧 `first_node/node_count` と辺の `from/to` は既存のノードだけのケースで維持し、新規ケースでは型付き端点と明示的メンバーを正とする。サブグラフ端点に旧添字を設定する場合は `SIZE_MAX` と明記し、取込側は型付き端点を使う。
- `@{…}` は共通の属性解析器で構造化し、対象をノードまたは辺として参照解決する。スタイル・設定・操作も文字列と値をパーサ結果が所有する。描画側で使われない指定でも入力位置を保持する。ファイル・URL・CSSを読み込んだり、スクリプトやコールバックを実行したりする処理は、パーサの外に置く。
- `MMD_SYNTAX` 等の失敗では部分結果を返さず、確保済み領域を解放する。診断は元のUTF-8の半開バイト区間とし、入力長・字句・展開件数の上限を維持する。前方参照、重複、設定エラー、全確保箇所の失敗注入、再定義、成功時の解放をテストする。
- 各工程の引き渡しで、MinGWの `-Werror` 単体テスト、ローカル86ブロックの回帰、公式例の分類と抽出データの比較を行う。最終工程ではLinuxのGCCまたはClangとASan / UBSanでも同じテストを実行する。受理した構文の対象がPDFNitasで未描画の場合は、Markdown取込側が元ブロックを残し、どの機能で描画できなかったかを示す。

## Linuxでの追加検証

- `sequenceDiagram` は共通入口が見つけたヘッダー位置から、元の入力を解析する。BOM・CRLF・日本語を含むfrontmatterを使い、参加者とイベントのバイト範囲、ブロックの対応添字、構文エラーの診断範囲を確認した。frontmatter直後の未対応設定ディレクティブで終了する経路もテストした。
- `style`、`classDef`、`linkStyle` の共通処理で属性の `kind` と `quoted` を設定する。viewerの出力比較で、これらのフィールドに未初期化の値が出ていた。シーケンス図の上限テストは、可変部分だけを戻り値確認付きの `snprintf` で生成し、固定行は長さが既知のコピーにした。
- GCC 15.2.0とClang 21.1.8の両方で、C11の `-Wall -Wextra -Wpedantic -Werror` を付けて単体テストとviewerをビルドした。通常実行とASan・UBSan・LeakSanitizerを有効にした実行で、両コンパイラの単体テストは `OK`。LeakSanitizerの実行には `/proc` と `ptrace` を利用できる環境を用いた。
- viewerはフローチャート89件がすべて `OK`。シーケンス図36件の結果は `OK` 6件、`SYNTAX` 19件、`UNSUPPORTED` 11件で、作業前のHEADと一致した。125件すべてでGCCとClangの出力が一致し、作業前との差分はスタイル属性の型と引用符フラグに限られた。

通常ビルドはREADMEの手順を使用する。sanitizer付きの再現手順では `cc` を `gcc` または `clang` に置き換える。

```sh
mkdir -p build
for target in test_mermaid_parser viewer; do
  cc -std=c11 -Wall -Wextra -Wpedantic -Werror -g -O1 \
    -fno-omit-frame-pointer -fsanitize=address,undefined \
    -fno-sanitize-recover=all -no-pie \
    mermaid_parser.c mermaid_sequence.c "$target.c" -o "build/$target-san"
done
ASAN_OPTIONS=detect_leaks=1 ./build/test_mermaid_parser-san
ASAN_OPTIONS=detect_leaks=1 ./build/viewer-san tests/flowchart*.md tests/sequence*.md
```

## 辺連鎖の継続行（2026-12-22）

ノードの後ろで LF または CRLF を挟んで辺演算子が続く場合は、同じ連鎖を継続する。辺演算子の後の接続先も次行に置ける。セミコロンで文を区切る。原文を編集せず、辺とラベルのソース範囲には元入力のバイト位置を使う。[Mermaid 本家のフローチャート字句規則](https://github.com/mermaid-js/mermaid/blob/develop/packages/mermaid/src/diagrams/flowchart/parser/flow.jison)

`tests/flowchart_bad_cases.md` の第9ブロックは `MMD_OK` で19ノード・18辺となる。MinGWの厳格ビルドで単体テストが通り、既存のフローチャート・シーケンス図・状態図144ブロックの viewer 出力は修正前と一致した。

## 公式資料

- フローチャートの記法、形状、辺、サブグラフ、操作、スタイル。[Mermaid Flowcharts](https://mermaid.js.org/syntax/flowchart.html)
- 設定の構造と項目。[Mermaid Configuration Reference](https://mermaid.js.org/config/schema-docs/config.html)

## 付録　既存の形状参照表

#### Shape reference
| Semantic Name |	Shape Name |	Short Name |	Description	| Alias Supported |
| --- | --- | --- | --- | --- | 
|Bang |	Bang |	bang |	Bang |	bang |
|Browser | Browser | browser | Browser | window | 
|Bucket | Bucket | bucket | Object storage bucket | 
|Card | Notched Rectangle | notch-rect | Represents a card | card, notched-rectangle
|Cloud | Cloud | cloud | Cloud | cloud
|Collate | Hourglass | hourglass | Represents a collate operation | collate, hourglass
|Com Link | Lightning Bolt | bolt | Communication link | com-link, lightning-bolt
|Comment | Curly Brace | brace | Adds a comment | brace-l, comment
|Comment Right | Curly Brace | brace-r | Adds a comment | 
|Comment with braces on both sides | Curly Braces | braces | Adds a comment | 
|Console | Console (terminal window) | console | Terminal or console window | 
|Data Input/Output | Lean Right | lean-r | Represents input or output | in-out, lean-right
|Data Input/Output | Lean Left | lean-l | Represents output or input | lean-left, out-in
|Data Store | Data Store | datastore | Data flow diagram data store | data-store
|Database | Cylinder | cyl | Database storage | cylinder, database, db
|Decision | Diamond | diam | Decision-making step | decision, diamond, question
|Delay | Half-Rounded Rectangle | delay | Represents a delay | half-rounded-rectangle
|Direct Access Storage | Horizontal Cylinder | h-cyl | Direct access storage | das, horizontal-cylinder
|Disk Storage | Lined Cylinder | lin-cyl | Disk storage | disk, lined-cylinder
|Display | Curv Trapezoid | curv-trap | Represents a display | curved-trapezoid, display
|Divided Process | Divided Rectangle | div-rect | Divided process shape | div-proc, divided-process, divided-rectangle
|Document | Document | doc | Represents a document | doc, document
|Event | Rounded Rectangle | rounded | Represents an event | event
|Extract | Triangle | tri | Extraction process | extract, triangle
|Folder | Folder | folder | Folder or directory | directory
|Fork/Join | Filled Rectangle | fork | Fork or join in process flow | join
|Internal Storage | Window Pane | win-pane | Internal storage | internal-storage, window-pane
|Junction | Filled Circle | f-circ | Junction point | filled-circle, junction
|Lined Document | Lined Document | lin-doc | Lined document | lined-document
|Lined/Shaded Process | Lined Rectangle | lin-rect | Lined process shape | lin-proc, lined-process, lined-rectangle, shaded-process
|Loop Limit | Trapezoidal Pentagon | notch-pent | Loop limit step | loop-limit, notched-pentagon
|Manual File | Flipped Triangle | flip-tri | Manual file operation | flipped-triangle, manual-file
|Manual Input | Sloped Rectangle | sl-rect | Manual input step | manual-input, sloped-rectangle
|Manual Operation | Trapezoid Base Top | trap-t | Represents a manual task | inv-trapezoid, manual, trapezoid-top
|Multi-Document | Stacked Document | docs | Multiple documents | documents, st-doc, stacked-document
|Multi-Process | Stacked Rectangle | st-rect | Multiple processes | processes, procs, stacked-rectangle
|Odd | Odd | odd | Odd shape | 
|Paper Tape | Flag | flag | Paper tape | paper-tape
|Person | Person | person | Person (circular head above a rounded body) | 
|Prepare Conditional | Hexagon | hex | Preparation or condition step | hexagon, prepare
|Priority Action | Trapezoid Base Bottom | trap-b | Priority action | priority, trapezoid, trapezoid-bottom
|Process | Rectangle | rect | Standard process shape | proc, process, rectangle
|Start | Circle | circle | Starting point | circ
|Start | Small Circle | sm-circ | Small starting point | small-circle, start
|Stop | Double Circle | dbl-circ | Represents a stop point | double-circle
|Stop | Framed Circle | fr-circ | Stop point | framed-circle, stop
|Stored Data | Bow Tie Rectangle | bow-rect | Stored data | bow-tie-rectangle, stored-data
|Subprocess | Framed Rectangle | fr-rect | Subprocess | framed-rectangle, subproc, subprocess, subroutine
|Summary | Crossed Circle | cross-circ | Summary | crossed-circle, summary
|Tagged Document | Tagged Document | tag-doc | Tagged document | tag-doc, tagged-document
|Tagged Process | Tagged Rectangle | tag-rect | Tagged process | tag-proc, tagged-process, tagged-rectangle
|Terminal Point | Stadium | stadium | Terminal point | pill, terminal
|Text Block | Text Block | text | Text block |
