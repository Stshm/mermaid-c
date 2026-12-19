# Mermaid Cライブラリ 拡張実装指示書

対象は `E:/work/pj/mermaid-c`。既存のフローチャート・パーサを出発点に、シーケンス図、状態遷移図、一般用途のチャートを追加する。図種ごとに単体で引き渡せる形にし、PDFNitasのMarkdown取込とは別に進める。フローチャートの既存仕様とAPIの基準は [Mermaid Cパーサ仕様](MERMAID-PARSER-SPEC.md) とする。

## 実装順と引き渡し単位

| 順 | 工程 | 引き渡し条件 |
| --- | --- | --- |
| 0 | 現行の動作を固定し、図種共通APIを追加 | 既存のフローチャートを新旧両APIから取得できる。従来の戻り値・診断・解放が維持される |
| 1 | シーケンス図 | 参加者、呼び出し・応答、自分自身へのメッセージ、分岐・繰り返しを順序付きで取得できる |
| 2 | 状態遷移図 | 開始と終了、遷移ラベル、自己ループ、選択、複合状態を取得できる |
| 3 | Quadrant Chart、XY Chart | 軸・点・数値系列を取得できる。各図種を個別に引き渡せる |
| 4 | Gantt | 日付と前タスクへの依存から、タイムゾーンに依存せず日単位の工程を取得できる |
| 5 | Pie Chart、Treemap | 円グラフの項目と値、ツリーマップの親子関係と重みを取得できる。各図種を個別に引き渡せる |

## APIと所有権

1. `mmd_parse`、`mmd_graph_free`、`MmdGraph` と既存列挙値を維持する。従来の入口はフローチャート専用で、新たに実装した図種の入力にも `MMD_UNSUPPORTED` を返す。既存テストとの互換性を先に確認する。
2. 共通入口 `mmd_parse_diagram(const char *utf8, size_t length, MmdDiagram **out, MmdDiagnostic *diag)` と `mmd_diagram_free(MmdDiagram *diagram)` を加える。戻り値は `MmdStatus`。`MmdDiagram` は不透明型にし、`mmd_diagram_kind` と型付きアクセサーで取得する。たとえば `mmd_diagram_flowchart` は `const MmdGraph *`、`mmd_diagram_sequence` は `const MmdSequence *` を返し、図種が異なる場合は `NULL` を返す。共通入口から得たデータは `mmd_diagram_free` でまとめて解放する。
3. 図種は `MmdDiagramKind` にフローチャート、シーケンス図、状態遷移図、Quadrant、XY、Gantt、Pie、Treemapを定義する。ヘッダーの別名は同じ列挙値に正規化する。結果の配列と文字列は読み取り専用で、入力バッファの寿命から独立させる。参照は0始まりの添字を使い、任意参照の欠落は `SIZE_MAX` で表す。
4. 成功時は完成した図を1件返し、失敗時は `*out == NULL` とする。既存どおり診断は任意で、元の入力に対するUTF-8バイト範囲 `[begin, end)` と静的メッセージを返す。EOFは `[length, length)`、引数エラーとメモリ不足は `[0, 0)`。日本語のトークンを指す範囲は文字の境界に合わせる。既知の未実装図種・未対応機能は `MMD_UNSUPPORTED`、対応記法の不備や不正な値・参照は `MMD_SYNTAX`、上限超過は `MMD_LIMIT` とする。
5. 共通部分はヘッダーの振り分け、UTF-8・入力長の検証、位置計算、文字列と配列の確保、共通診断。文法と意味検証は図種ごとに持たせる。同じ入力から同じ配列順を返す。共通の上限は入力256 KiB、ID 63バイト、ラベル4096バイト。新規図種は参加者・状態・節・要素などの配列を各512件まで、メッセージ・遷移・系列全体の数値を各2048件まで、構文の入れ子を16階層までとし、上限ちょうどを受理する。フローチャートの上限は既存仕様を適用する。

工程0の共通入口とアクセサーの宣言を以下に示す。新規図種のアクセサーはその図種の工程で追加する。`mmd_diagram_kind(NULL)` は `MMD_DIAGRAM_NONE`、`mmd_diagram_free(NULL)` は何もしない。図種を追加する場合は列挙値を末尾に追加する。

```c
#include "mermaid_parser.h"

typedef struct MmdDiagram MmdDiagram;
typedef enum {
    MMD_DIAGRAM_NONE = 0, MMD_DIAGRAM_FLOWCHART,
    MMD_DIAGRAM_SEQUENCE, MMD_DIAGRAM_STATE,
    MMD_DIAGRAM_QUADRANT, MMD_DIAGRAM_XY, MMD_DIAGRAM_GANTT,
    MMD_DIAGRAM_PIE, MMD_DIAGRAM_TREEMAP
} MmdDiagramKind;

MmdStatus mmd_parse_diagram(const char *utf8, size_t length,
                            MmdDiagram **out, MmdDiagnostic *diag);
MmdDiagramKind mmd_diagram_kind(const MmdDiagram *diagram);
const MmdGraph *mmd_diagram_flowchart(const MmdDiagram *diagram);
void mmd_diagram_free(MmdDiagram *diagram);
```

## 図種別の初回実装範囲

### シーケンス図

- `sequenceDiagram`、`participant` と `actor` の宣言、`as` による表示名、メッセージで初出の参加者の登録に対応する。参加者の並びは初出順。同じ参加者の後続宣言で表示名と種別を設定できる。メッセージは `->>` と `-->>`、自己メッセージ、単一行の `: テキスト` を扱う。
- `alt`・`else`・`end`、`opt`、`loop` を扱う。出力は参加者配列と、メッセージ・ブロック開始・`else`・ブロック終了を含むイベント配列。各イベントにソース範囲を付け、ブロック境界には対応する開始・終了の添字を付ける。`else` は最内側の `alt` に属する。対応先のない `else` や `end`、閉じ忘れは構文エラー。参加者が左右どちらにいる場合も、送信元と送信先を入力どおり保存する。
- `par`、ノート、アクティベーション、参加者の生成・破棄、その他の矢印形式は後続工程の候補とする。 [Mermaid Sequence Diagram](https://mermaid.js.org/syntax/sequenceDiagram.html)

### 状態遷移図

- `stateDiagram-v2` と `stateDiagram`、通常状態、`state "表示名" as ID`、`ID : 説明`、`-->` と遷移ラベル、`[*]`、`<<choice>>`、空白行を挟める `state ID { ... }`、図全体の `direction` を扱う。遷移で初出の通常状態を登録する。各括弧ブロックのIDの名前空間を持ち、最初の実装では同一階層内の遷移を扱う。
- 状態には種別、ID、ラベル、親状態の添字、ソース範囲を保持する。`[*]` は遷移元で開始、遷移先で終了として階層ごとに別の添字を割り当てる。遷移は元・先・ラベル・範囲を入力順に保持する。自己遷移を保持する。開始から終了への `[*] --> [*]` は構文エラーとする。階層をまたぐ明示的な参照、履歴、並行領域、fork・join・ノートは後続工程の候補とする。 [Mermaid State Diagram](https://mermaid.js.org/syntax/stateDiagram.html)

### チャート

共通の数値はASCIIの符号付き10進表記（小数点は `.`、指数表記も許可）から有限の `double` に変換する。数値トークン全体を検査し、`NaN`、`Inf`、オーバーフロー、末尾の混入文字を受理しない。OSのロケールで結果が変わらない実装とする。テキストと数値にソース範囲を保持し、描画用の比例値や座標への変換は呼び出し側で行う。

| 図種 | 初回対応記法と出力 |
| --- | --- |
| Quadrant Chart | `quadrantChart`、`title`、`x-axis`・`y-axis` の端のラベル、`quadrant-1`〜`quadrant-4`、`ラベル: [x, y]`。軸ラベルと象限ラベル、入力順の点を返す。座標は両端を含む `0..1`。[公式構文](https://mermaid.js.org/syntax/quadrantChart.html) |
| XY Chart | `xychart`・`xychart-beta`、`title`、向き（省略時は縦）、カテゴリ型の `x-axis`、数値範囲の `y-axis`、`bar`・`line`。向き、軸ラベル、カテゴリ列、Y範囲の有無、系列の種別・任意の名前・値を保持する。カテゴリを指定した各系列は同じ件数とし、明示範囲では下限が上限未満であることを確認する。Xの連続数値軸と点ごとのラベルは後続工程の候補とする。[公式構文](https://mermaid.js.org/syntax/xyChart.html) |
| Gantt | `gantt`、`title`、`dateFormat YYYY-MM-DD`（省略時も同形式）、`section`、明示開始日と終了日、整数日数の `Nd`、単一タスクIDの `after`、`done`・`active`・`crit`・`milestone`。タスクIDは省略可、明示IDの重複は構文エラー。開始省略時は直前のタスクの終了日を参照し、先頭タスクは開始を明示する。`after` は明示IDに解決し、参照先の終了日を開始日とする。未定義ID、循環、存在しない日付、逆順の日付、日数の加算オーバーフローは構文エラー。日付はグレゴリオ暦の `0001-01-01`〜`9999-12-31` を1970-01-01基準の整数日で返す。区間は `[start_day, end_day)` とし、`milestone` は日付区間を持たない点として開始日に置く。セクション・入力順・参照先・状態フラグを保持する。休日除外、時刻、複数IDの `after`、`until` は後続工程の候補とする。[公式構文](https://mermaid.js.org/syntax/gantt.html) |
| Pie Chart | `pie`、`showData`、`title`、`"ラベル": 値`。値は非負で少なくとも1項目は正とし、ラベルの重複は構文エラー。タイトル・`showData` と入力順のラベル・値を保持する。割合や扇形は呼び出し側で求める。[公式構文](https://mermaid.js.org/syntax/pie.html) |
| Treemap | `treemap`・`treemap-beta`、インデント付きの `"親"` と `"葉": 値`。先頭行のインデントを基準とし、行頭の空白が増えた場合は直前の親の子、減った場合は以前の階層の列に戻る。同一入力内でインデントの空白とタブを混在させない。親に子がない、葉に子がある、元の階層に戻れないインデント、重みが正でない場合は構文エラー。各要素の親添字、葉の重み、入力順を保持する。親の面積は呼び出し側が子孫の重みから計算する。[公式構文](https://mermaid.js.org/syntax/treemap.html) |

すべての図種で、設定ディレクティブ、フロントマター、HTMLラベル、テーマ・個別スタイル、外部リンクやクリック動作は初回の範囲外。図の意味や見た目が変わる指定は位置付き診断で返し、部分結果の公開を避ける。

## 作業手順と受け入れテスト

1. **基準を固定する。** MinGWで現行テストを `-std=c11 -Wall -Wextra -Wpedantic -Werror` 付きでビルド・実行する。新APIからフローチャートを取り出し、既存APIの結果と方向、順序、ラベル、添字、ソース範囲を比較する。異なる図種のアクセサーが `NULL` を返すこと、旧APIが新しい図種を引き続き拒否することも検証する。
2. **図種を一つずつ実装する。** 対応するヘッダーと正例・負例を最初に追加する。構文解析の後で重複、参照先、値の範囲、開始・終了の対応を検証し、結果を公開する。参照解決が必要な箇所は2段階で処理し、前方参照と循環を試す。未実装のヘッダーは先に認識し、`MMD_UNSUPPORTED` を返す。
3. **意味をテストする。** シーケンス図では日本語の呼び出しと応答、自己メッセージ、入れ子の `alt` と `loop` でイベント順と対応添字を照合する。状態遷移図では開始と終了、同名の子状態、選択からの分岐、自己ループを照合する。Quadrantは `0` と `1` と範囲外、XYは複数系列とカテゴリ件数不一致、Ganttはうるう日と `after` の正例・循環・未定義ID、Pieはゼロを含む正例と全ゼロ、Treemapは複数階層と不正インデントを確認する。
4. **毎回の完了条件を確認する。** 既存と追加のテストがMinGWおよびLinuxのGCCかClangで通る。UTF-8の日本語、BOM、CRLF、非NUL終端バッファ、対応外の記法、上限ちょうどと1超過、全確保箇所への失敗注入を確認する。失敗時は部分結果と未解放領域が残らないことを調べる。LinuxではAddressSanitizer・UndefinedBehaviorSanitizerも実行する。各引き渡しに対象図種、ソースと公開ヘッダー、再現コマンド、テスト結果、対応外の構文を含める。

## PDFNitasとの接続

Markdown取込側はコードフェンス本文を `mmd_parse_diagram` に渡し、図種でレイアウトを振り分ける。エラー範囲をMarkdownの行・列に戻し、未対応・構文エラー・上限超過のブロックは警告と原文を残す。確保失敗は文書変換エラーとして扱う。Treemapの階層用インデントはMarkdownフェンス処理後の本文に保持する。

図形の配置、フォント計測、ページ割り、PDE生成、PDF書き出しはPDFNitas側で実装する。レイアウトは同じ入力と設定で同じ結果を生成し、ラベルを検索・選択できる文字として保存する。レイアウトのない図種はMarkdown取込で原文に戻せるようにする。ライブラリ先行実装は各図種のデータと診断の受け渡しまでで完了とする。

## 工程0・1の実装結果

- 実装範囲: 工程0の図種共通入口とアクセサー、工程1のシーケンス図パーサ。
- 変更ファイル: `mermaid_parser.h`, `mermaid_parser.c`, `mermaid_sequence.c`, `test_mermaid_parser.c`。
- 再現コマンド: `..\..\tools\mingw64\bin\gcc.exe -std=c11 -Wall -Wextra -Wpedantic -Werror test_mermaid_parser.c mermaid_parser.c mermaid_sequence.c -o test_mermaid_parser.exe && test_mermaid_parser.exe`
- 結果: exit_code 0、出力 `OK`。`-Werror` 付きで警告なし。
- テスト内容: 旧 `mmd_parse` と新 `mmd_parse_diagram` のフローチャート互換、NULLアクセサーと解放、シーケンス図の基本解析、`alt`/`else`/`end`、`opt`/`loop`、入れ子、未対応構文、構文エラー、参加者・イベント・入れ子の上限、旧APIと共通入口での既知図種拒否。
- レビュー対応: `else` の条件ラベルを解析して `MMD_SEQUENCE_ELSE` に設定。`end` 後の余分な文字を構文エラー化。不正な参加者宣言で確保済みの表示名を解放。図種ヘッダー判定を境界確認付き `known_diagram_header_at` に統一し、`pieces` が `pie` と誤判定される問題を解消。
- 追加テスト: `else` ラベル、`end;` の受理、`end junk` の構文エラー、`actor A as "Client" junk` の構文エラー、`pieces` / `piechart` / `pie` のヘッダー境界。
- メモリ確保失敗注入: 有効なシーケンス図とフローチャートで計22箇所に注入。全件で部分結果を返さず、診断範囲は `[0, 0)`、確保済み領域は解放済み。再現コード: `/pdfedit/tmp/mermaid-review-stage01.c`。
- 未実施: Linux GCC/Clang、AddressSanitizer、UndefinedBehaviorSanitizer。

## Agent handoff

Status: active
Objective: 拡張実装指示書の工程0・1までを実装し、レビュー指摘を反映してテスト結果と引き渡し情報をこのドキュメントへ残す。
Completed: 工程0の共通入口・アクセサー、工程1のシーケンス図パーサ、単体テスト追加、レビュー4件の修正、追加テスト、MinGWでの統合ビルドとテスト成功。
Next: 工程2の状態遷移図を実装する。必要ならLinux GCC/ClangとSanitizerでの追加検証を行う。
Decisions: 旧APIはフローチャート専用を維持し、既知の未実装図種は `MMD_UNSUPPORTED` で拒否する。新規図種は共通入口と型付きアクセサーで公開する。図種ヘッダーは境界確認で判定する。
Blockers: なし。
References: `/pj/mermaid-c/docs/MERMAID-LIBRARY-IMPLEMENTATION.md`, `/pj/mermaid-c/docs/MERMAID-PARSER-SPEC.md`, `/pj/mermaid-c/mermaid_parser.h`, `/pj/mermaid-c/mermaid_parser.c`, `/pj/mermaid-c/mermaid_sequence.c`, `/pj/mermaid-c/test_mermaid_parser.c`
Updated: 2026-12-16