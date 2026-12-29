# Mermaid Cパーサーのユースケース図 設計・実装指示書

## Agent handoff

Status: handoff-ready
Objective: `mmd_parse_diagram` で Mermaid のユースケース図を解析し、型付きモデルと診断を返す。
Completed: 前回の解放漏れと関連演算子の修正をWindowsで確認。MinGW厳格ビルド、単体、確保失敗テスト、追加5入力56箇所の失敗注入、viewer新規22件と既存312件の比較が成功。
Next: GitHubの `Stshm/mermaid-c` をLinux側でクローンし、§7のLinux GCC、確保失敗、ASan／UBSan・リーク検査、viewer比較を実行して結果を記録する。
Decisions: `usecase` と `usecase-beta` を受理する。JSONは構文検証と原文保持、スタイルは宣言と参照保持まで。
Blockers: Windows側の作業は完了。Linuxの検証結果は引き継ぎ先で記録する。
References: `/pj/mermaid-c/mermaid_parser.h`、`/pj/mermaid-c/mermaid_usecase.c`、`/pj/mermaid-c/viewer_usecase.c`、`/pj/mermaid-c/tests/usecase.md`、`/pj/mermaid-c/verify_viewer_snapshots.cjs`、`/pj/mermaid-c/README.md`、本書。
Updated: 2026-12-29

## 1. 対象と互換性

対象リポジトリは `E:\work\pj\mermaid-c`。設計の基準コミットは `d924876`（class・ER対応）。調査時の `tests/usecase.md` は未追跡で、先頭から22個の Mermaid ブロックを含む。調査時のファイルの SHA-256 は `11c2adbbf2758bd6c2b4ce6c44d5d42031ce8b44bb815fb2934203ab03b8d46b`。実装開始時に原本を確認し、22ブロックの順序と入力内容を固定する。ハッシュが改行コードだけで変わる場合はブロック本文で照合する。

Mermaid公式仕様の v13 系の `usecase` と互換ヘッダー `usecase-beta` を同じ構文として扱う。必須の互換範囲は §2 と §7 の22ブロック。独自の厳格化や保持形式は本書に明記する。描画、レイアウト、アイコン解決、CSSの適用、YAML設定の解釈、Markdownレンダリング、JSON表の行展開、PDFNitas連携は別工程とする。 [Mermaid公式ユースケース図仕様](https://mermaid.js.org/syntax/usecase.html)

## 2. 入力構文

| 構文 | 解析規則 |
| --- | --- |
| `usecase`、`usecase-beta` | 大文字小文字を区別し、ヘッダー行の後続は水平空白のみ。BOM・先行コメント・frontmatter は既存 dispatcher で処理する。`usecaseX` 等への前方一致を禁止。ヘッダーだけの図は空のモデルとして受理。 |
| 文・空行・コメント | LF、CRLF、末尾の改行なしを扱う。水平空白は空白とタブ。`%%` は最初の非空白位置にある場合だけ通常コメント。`;` 区切り・末尾コメント・連鎖辺は構文エラー。Markdown文字列、メタデータ、JSON、`accDescr`、境界ブロックは複数行を許す。 |
| `direction TD/TB/BT/LR/RL`、`accTitle:`、`accDescr:`、`accDescr { ... }` | 図のトップレベル。`TD` は `MMD_TB` に正規化。方向未指定時は `MMD_TB` かつ `direction_span={0,0}`。同じ項目が複数あれば最後の値を採用する。 |
| `actor ID`、`actor ID(label)` | アクターの明示宣言。ラベル省略時はID。`@{ type: normal/hollow/awesome, icon: NAME, business: true/false }` の許可キーを型付きで保持。`icon` が指定された場合はアイコン種別と名前を保持し、登録状況による変換は描画側で行う。 |
| `ID`、`ID(label)`、`ID[label]`、`"label"` | ユースケースの宣言。省略、丸括弧、単独文字列は楕円。角括弧は矩形。楕円のみ `business: true` を許可する。明示IDは ASCII `[A-Za-z0-9_]+`。 |
| `systemBoundary ID`、`systemBoundary ID[label]`、`systemBoundary ID(label)`、`systemBoundary "label"` | `end` で閉じる一段のブロック。既定タイプは `rect`。`@{ type: package }` を指定できる。本文はアクター・ユースケース・空行・コメントのみ。境界をまたぐ関係はトップレベルに書き、各ノードは一つまでの境界に属する。 |
| 接尾辞 | 宣言に付ける順序はメタデータ `@{…}`、ステレオタイプ `<<…>>`、クラス `:::`。ステレオタイプはアクターとユースケースに一つだけ。スタイル用クラスは対象ごとに割り当て順を保持する。 |
| `A OP B`、`A -- LABEL --> B`、`A edgeId@OP B` | 関係の種類と制約は下表。`edgeId@` は最初の演算子の直前に書く。今回のラベル付き関連は終端側が `-->` 系のものを扱う。 |
| `A ..> : include B`、`A ..> : extend B`、`A --\|> B` | UMLの関係を専用種別で返す。`include` は呼び出し元から共通処理、`extend` は拡張側から基本ケース、汎化は特殊側から一般側。 |
| `note for ID LABEL` | トップレベルで、アクターまたはユースケース一件を指す。後方宣言を解決できる。注記だけの参照から暗黙ノードは作らない。 |
| `json ID@{ ... }` | トップレベルで厳格なJSONオブジェクトを受理。`@` の直後の `{` から対応する `}` までをコピーし、キー順と重複キーを含め原文を保持。ネストした配列・オブジェクト、空コンテナ、文字列、数値、真偽値、`null` を検証する。外側に `:::class` を付けられる。 |
| `classDef names CSS`、`class targets names`、`style target CSS` | トップレベル。`names`、`targets` のカンマ区切りと複数割り当てを保持。CSSは `property:value` のカンマ区切りで `\,` は値内のカンマ。セミコロンと空のキー／値を拒否する。スタイル対象はノード・境界・JSON・明示ID付きの辺。 |
| `ID@{ … }` | トップレベル。前方参照を許し、インラインの値に対して後置宣言をソース順でキー単位に適用する。型と組み合わせは最終値で検証する。辺は `animate: true/false`、`animation: fast/slow` を保持し、速度指定は有効化、`animate: false` は無効化する。 |

ラベルは `MmdLabelFormat` で裸、二重引用、Markdown（二重引用の内側にバッククォート）を区別する。裸ラベルの端の水平空白は除去し、区切り記号をラベルにする場合は引用する。二重引用の内容は端の空白も含め保持し、バックスラッシュにエスケープの意味を与えない。Markdownだけが物理改行を含められる。既存の文字参照処理を確認し、`#quot;`、`#39;`、`#40;`、`#41;`、`#91;`、`#93;`、`#96;` を一度だけ変換する。未知の参照はそのまま残す。単独引用宣言の生成IDは、変換後のラベルの各Unicodeスカラーを走査し、ASCII英数字と `_` は維持し、その他の各文字を `_` 一つに置換する。空の生成IDは構文エラー。生成IDにもID長と重複の規則を適用する。

| 関係 | 左右のマーカーと検証 |
| --- | --- |
| `--`、`-->`、`<--` | なし、右矢印、左矢印。連続するダッシュは2本以上で、`minlen = ダッシュ本数 - 1`。ラベル付きでは終端側のダッシュを数える。 |
| `--o`、`o--`、`--x`、`x--` | 丸または交差を指定側に付ける。固定長1。 |
| `..> : include`、`..> : extend` | 右側を指す専用の関係。両端がユースケース。 |
| `--\|>` | 右側が一般側。同じ種別のアクター同士またはユースケース同士。 |

端点の格納順は入力の左右の順とし、逆向きの矢印も添字を交換せず左マーカーで表す。境界と辺は関係の端点にできない。JSONが端点の場合は `--`、`-->`、`<--` の系列のみ許容する。関連ラベルに `include` や `extend` があっても関係種別は関連のままとする。自己参照や循環は構文が正しければ保持する。

## 3. 公開APIとデータモデル

`mermaid_parser.h` の `MmdDiagramKind` 末尾に `MMD_DIAGRAM_USECASE` を加える。既存の数値を動かさない。`mmd_parse_diagram` を公開入口とし、`const MmdUsecaseDiagram *mmd_diagram_usecase(const MmdDiagram *diagram)` を公開する。NULLまたは他図種にはNULLを返す。`mmd_parse` はフローチャート用APIとして従来どおり扱う。

| 型 | 必須の情報 |
| --- | --- |
| `MmdUsecaseDiagram` | `MmdChartMeta`、方向と範囲、ノード・境界・関係・注記・スタイル・文の各配列と件数。 |
| `MmdUsecaseNode` | ID、種別（アクター／ユースケース／JSON）、表示ラベル・形式、形状またはアクター種別、アイコン名、business、ステレオタイプ、所属境界の添字、明示／暗黙フラグ、JSON原文と範囲。 |
| `MmdUsecaseBoundary` | ID、タイトルと形式、rect／package、所属ノードの添字配列。 |
| `MmdUsecaseRelation` | 左・右ノード添字、任意の明示ID、関係種別、左右マーカー、`minlen`、ラベルと形式、アニメーションの有効状態と速度。汎化の三角マーカーが既存enumで表せない場合は図種専用enumを使う。 |
| `MmdUsecaseNote` | 解決済みの対象ノード添字、ラベルと形式。 |
| スタイル宣言 | クラス定義、対象別のクラス割り当て、直接スタイルを区別し、宣言順で格納。対象は種別と添字、クラス割り当てはクラス名、CSSは順序付きのプロパティと値を持つ。`default` も通常の定義として保持する。 |
| 文の索引 | ソース順の種別と範囲。宣言や関係等では対応する配列の添字を持つ。複数対象へ展開するスタイル文は対応範囲の先頭添字と件数を持つ。本文の空行・コメントと境界の `end` も記録対象とする。複数行文字列やJSONの内部行は独立した文に数えない。 |

全レコードは文全体の `MmdSpan` を持ち、診断や原文参照に必要なID、各端点、演算子、ラベル、メタデータ値、CSSのキーと値にも範囲を持たせる。範囲は BOM や frontmatter を含む入力全体に対するUTF-8バイトの半開区間。文の範囲は最初のトークンから最後のトークンまで。空行・コメントは改行を除く物理行とする。ラベル範囲はラベルの原文内容（引用符、バッククォート、括弧の外枠を除く）。明示宣言がないノードの値はIDをラベルとし、最初の関係端点の範囲を参照位置に使う。省略範囲は `{0,0}`、添字の省略値は `SIZE_MAX`、省略文字列はNULLとする。

公開モデルと文字列の所有者は `MmdDiagram`。呼び出し元は返されたモデルを読み取り専用で使い、入力バッファは成功直後に破棄できる。`mmd_diagram_free` が配列、コピー文字列、frontmatter、作業領域から移した領域を一度ずつ解放する。

## 4. 名前解決・妥当性検証

1. 字句・構文解析で宣言と参照を分離する。明示ノード、境界、JSONノード、明示辺IDを一つの名前空間に登録する。同名の明示宣言は、同種でも後の宣言位置で `MMD_SYNTAX` とする。境界内外での同名再宣言も同じ規則を使う。これはC実装で採用する重複方針。
2. 明示ノードを宣言順でモデル化し、関係をソース順、端点を左から右に解決する。明示宣言が見つからない関係端点だけを暗黙の楕円ユースケースにし、暗黙ノードは明示ノードの後ろに最初の参照順で追加する。名前が境界や辺に解決された場合は暗黙ノードを作らず、不正な端点として診断する。
3. 注記、クラス割り当て、直接スタイル、後置メタデータを最終の名前空間で解決する。クラス名は要素IDと別の名前空間とし、定義への前方参照を許す。未定義のクラス名は外部クラスとして文字列を保持する。未知の対象IDは `MMD_SYNTAX`。境界メンバーや端点の添字は返却後に有効であること。
4. 対象種別に許可されたメタデータキーと値を検証する。アイコンと非normalまたは `business: true` の併用、awesomeとbusiness、矩形とbusinessを拒否する。未知キー、誤型、同じブロック内の重複キーは構文エラー。異なるブロックでの上書きには後置宣言の規則を適用する。
5. JSONは文字列・エスケープ・数値・括弧対応・区切りまで検証する。JSONの数値をCの `double` に変換せず、原文を公開する。キー順、重複キー、エスケープを保持し、表の表示順や重複の表示規則は描画側に委ねる。閉じ括弧に見える文字を文字列内で誤認しない。

## 5. 診断と資源制限

| 状態 | 使う条件 |
| --- | --- |
| `MMD_SYNTAX` | 文法違反、末尾の余剰、閉じていない文字列やJSON、未定義対象、ID競合、型や所属の不一致、境界内で禁止する文。PlantUMLの `as` や `skinparam` もこの扱い。 |
| `MMD_UNCLOSED_BLOCK` | EOFまで対応する `end` がない境界。診断範囲は開いた `systemBoundary` トークンを指す。 |
| `MMD_UNSUPPORTED` | `%%{...}%%` 設定ディレクティブなど、認識できるがこの実装で扱わない機能。これ以外の文法違反は `MMD_SYNTAX`。 |
| `MMD_INVALID_ARGUMENT`、`MMD_INVALID_UTF8` | 既存 dispatcher の入口契約を維持する。不正UTF-8と埋め込みNULの扱いは `validate_input` に従う。 |
| `MMD_LIMIT`、`MMD_NO_MEMORY` | 仕様上の上限超過、実際のメモリ確保失敗を区別する。 |

失敗時は `*out == NULL` とし、`diag` を受け取ったら静的なメッセージと最初に検出した原因の範囲を設定する。競合は後のID、参照の型違反は違反した端点、EOFの欠損で原因トークンがない場合は `{length,length}`。確保失敗の範囲は既存の診断に合わせて `{0,0}` を許す。診断なしの呼び出しでも状態と解放の結果は同じ。

既存上限 `MMD_MAX_INPUT_BYTES`（256 KiB）、`MMD_MAX_ID_BYTES`（63バイト）、`MMD_MAX_LABEL_BYTES`（4096バイト）、`MMD_MAX_NESTING_DEPTH`（16、JSONのルートを深さ1）を使用する。ノードは全種合計512（暗黙を含む）、境界512、辺2048、注記2048、展開後のスタイルレコード2048。図種専用上限はヘッダーに定義する。文の索引は入力バイト数以下に制限し、CSS項目・所属参照などの展開にも件数または入力長に基づく上限を設ける。ラベル長は原文内容と変換後の両方を検査する。サイズ計算は `size_t` の加算・乗算前に検査し、上限超過時の切り詰めを禁止する。

## 6. 実装手順

1. 現在の変更を確認する。`d924876` の既存258ブロックと class・ERの54ブロックの比較を `verify_viewer_snapshots.cjs` で実行し、変更前の結果を記録する。`tests/usecase.md` は既存の未追跡ファイルを利用してfixtureに加える。既存の作業ツリー変更は保持する。
2. `mermaid_parser.h` に公開型とアクセサーを追加する。`mermaid_parser.c` のprivate `MmdDiagram` にポインターを追加し、frontmatterを破棄する前に新図種を判定する。内部 `mmd_usecase_parse` には入力全体・長さ・ヘッダー位置を渡す。成功時にfrontmatterの所有権を既存図種と同様に一度だけ移し、外側の `MmdDiagram` の確保に失敗したら新モデルを解放する。アクセサーと解放分岐を追加する。
3. `mermaid_usecase.c` に構文走査、モデル化、参照解決、解放を実装する。`mermaid_chart_common.h` のコピー・アクセシビリティ等の共通処理は、改行・構文・ラベルの規則が一致する場合に再利用する。共通処理のセミコロンやインラインコメントの受理、異なる文字列エスケープ規則をそのまま持ち込まない。字句解析では長い演算子を優先し、文字列とJSON内部を外側の文区切りから隔離する。途中で失敗した場合も同じ解放経路で作業中の配列と値を片付ける。
4. `viewer.c` の図種名と振り分けに `usecase` を追加し、`viewer_usecase.c` にテキスト出力を実装する。ID、解決済み添字、関係種別、マーカー、形式、範囲、スタイル、JSON原文、frontmatterを確認できる決定的な出力とする。改行を含むフィールドはエスケープしてレコード境界を維持する。READMEの単体、viewer、確保失敗、sanitizerの全コンパイル例を更新する。viewerのビルドだけに `viewer_usecase.c` を加える。
5. `test_mermaid_parser.c` にモデルと診断の検査、`test_mmd_alloc.c` に確保失敗検査を追加する。viewer比較には既存スクリプトを拡張し、ユースケース専用fixtureと期待出力の比較を独立したグループにする。既存の比較入力・正規化・期待ファイルを保つ。新規スナップショットはモデル値のアサーションと照合してレビューする。

## 7. 完了条件（必須）

- [ ] `mmd_parse_diagram` は両ヘッダーを `MMD_DIAGRAM_USECASE` として返す。アクセサー、解放、既存enum値、他図種への誤マッチ防止を公開APIのテストで確認する。`tests/usecase.md` の既存22ブロックは本文を修正せず全件 `MMD_OK`。後述の確認点を値と添字のアサーションで検証する。
- [ ] 異常系で状態、`*out == NULL`、診断範囲を確認する。対象は不正なヘッダー接尾辞、余剰トークン、セミコロン区切り・行末コメント、未閉鎖の境界／引用／JSON、入れ子の境界、境界内の辺、重複ID、生成ID衝突、未知の注記／スタイル対象、不正な端点の組み合わせ、メタデータの未知キー・誤型・排他条件、JSONの不正なルート・数値・エスケープ。境界／ID／ラベル／JSON深さ／要素数等の上限は上限ちょうどと超過で確認する。
- [ ] BOM＋CRLF＋frontmatter＋日本語ラベルの入力で、ヘッダー、ラベル、演算子、エラーのバイト範囲を元入力の部分列と比較する。LFと末尾改行なしも確認する。入力バッファ破棄後にモデルを参照でき、`diag == NULL` と `mmd_diagram_free(NULL)` が安全であることを確認する。
- [ ] MinGW GCCとLinux GCCの両方で、READMEに記載した `-std=c11 -Wall -Wextra -Wpedantic -Werror` の単体・viewer・確保失敗ビルドとテストが成功する。`test_mmd_alloc` は、frontmatterとJSONとスタイルを含む正常入力、前方参照解決の途中で失敗する入力、構文途中で失敗する入力、上限で失敗する入力について、成功した確保経路上の各確保位置へ順番に失敗を注入する。注入時は `MMD_NO_MEMORY`、NULL出力、未解放・二重解放なしを確認し、注入なしでは各ケース本来の状態を確認する。外側の `MmdDiagram` の確保も含める。
- [ ] Linuxで単体テストとviewerの ASan・UBSan ビルドを実行する。`ASAN_OPTIONS=detect_leaks=1` と `UBSAN_OPTIONS=halt_on_error=1` を指定し、診断やリークなしで終了0。検査版viewerもスナップショット比較を通過する。
- [ ] 通常版viewerの比較で新規22ブロックはレビュー済みの期待出力と一致し、既存312ブロック（258＋54）は `d924876` の期待出力と一致する。既存スナップショットを再生成せず、比較時の改行・ヘッダーパスの既存正規化を保つ。ビルド済みviewerの指定パスに空白がある場合も比較が終了0になる。
- [ ] 変更ファイル、実行コマンド、環境とコンパイラの版、各比較の件数・結果、確保失敗の注入数を本書の `Agent handoff` と検証記録に残す。READMEの対応図種、API、ビルド、比較の記述が実装に一致する。

### 既存22ブロックの確認点

| ブロック | 期待するモデル値 |
| --- | --- |
| 1–4 | LR、境界と所属、前方参照された明示アクター、角括弧の矩形、生成ID `Reset_password`、暗黙の `Manage`、4種のアクター表現、アイコン名の保持、businessとステレオタイプ。 |
| 5–7 | 裸ラベルの文字・マーカー、関連ラベル `files R&D report`、Markdownフラグと物理改行、文字参照の一度だけの変換、コメント／空行索引、`Login` と `Dashboard` の暗黙ユースケース。 |
| 8–9 | `sb1` のインライン型、`Payment_service` への後置型、両方のpackage型とメンバー添字、境界に対するスタイル参照。 |
| 10–12 | 7関連の左右マーカー、`include` を含む通常ラベル、include と extend の別種別と端点順、アクター同士とユースケース同士の汎化。 |
| 13–14 | 明示辺ID `opens` と `payment`、`opens` の `minlen=2`、アニメーション速度と無効化、辺へのスタイル、前方参照付き注記。 |
| 15–16 | JSON原文の `"2"`→`"1"` のキー順、ネストと空コンテナ、JSONノードへの関連とスタイル、複数クラスと複数対象への割り当て。 |
| 17–20 | frontmatter 3件の原文と範囲、境界が2件ある図の所属、`accTitle` と複数行 `accDescr`。 |
| 21–22 | アクター・境界・JSON・注記・辺・スタイルの相互参照、Markdown内の物理改行、`Refund (partial)` の文字参照変換。 |

## 8. 停止条件

- 現時点の22ブロックの原本を特定できない、または既存312ブロックが変更前から基準と一致せず、クリーンな `d924876` でも差分を説明できない場合は、受け入れ判定を保留する。差分の入力・最初に異なる出力・再現コマンドを記録する。独立して進められる設計・実装・テストは継続する。
- 必須のコンパイラまたはsanitizerを利用できず、許可済みの検証環境でも再現できない場合は、該当条件を未確認として報告する。完了扱いにはしない。
- Mermaidの挙動との差異が、22ブロックの受理や公開モデルの意味を変える場合は、その機能の仕様確定を保留する。最小入力と期待／実測の差を記録し、対象外の修正は別途扱う。

## 2026-12-29 実装レビュー

判定は要修正。基準コミット `d924876` 上の作業ツリーを対象とした。指示書の仕様と完了条件は上記のとおり。

| 優先度 | 指摘と再現条件 | 修正後の確認 |
| --- | --- | --- |
| P1 | `tests/expected_viewer_usecase.txt` は22件すべて `SYNTAX`。再ビルドしたviewerは22件すべて `OK` で、比較コマンドは終了1。 | モデル値をアサーションで確認してから期待出力を更新し、通常比較を終了0にする。 |
| P1 | `mermaid_usecase.c:1804`、同2007行。 `A edge@--> B` に対する `style edge stroke:red` と `class edge hot` は両方とも `NODE/SIZE_MAX`。 `style Missing stroke:red` も成功。 | クラス割り当てと直接スタイルを最終の名前空間で解決し、要素種別と添字を設定する。未定義対象は `MMD_SYNTAX`。 |
| P1 | 同1532、1977、2114行。 `usecase-mistyped`、`actor A %% ignored`、`A --> B; C`、`A --> B --> C` が成功。境界内の `A --> B` と `direction RL` も成功。 | 両ヘッダーを行末まで検証する。文解析後は水平空白と改行またはEOFを要求し、境界内の文種を制限する。 |
| P1 | 同1540、2007行。 `actor A` と `A ..> : include B` の組合せ、アクターと暗黙ユースケース間の汎化、`json J@{}` に対する `A --o J` と `note for J "x"` が成功。 `actor E` と `A E@--> B` も同名で登録される。 | 名前解決後に端点と注記対象の種別を検証し、辺IDも同じ名前空間で衝突を検査する。 |
| P1 | 同1532、2106、2126行。 `usecase\nA --> B` で `header_span=0-0`、関係の `span=8-0`、ヘッダーが空行2件として登録される。未閉鎖境界の診断も `0-0`。 | すべての公開範囲で `begin <= end <= length` を確認し、区間に含まれる元入力を検査する。未閉鎖境界は開始トークンを指す。 |
| P2 | 同313、553、787、1092行。裸ラベルは改行を含んでも成功し、4097バイトも成功。一方、改行を含む `actor A@{…}` は `SYNTAX`。 `actor A@{ type: awesome, business: true }` に続けて `A@{ business: false }` としても、上書き前に拒否される。アイコン付きアクターの種別は `NORMAL`。 | ラベル形式と長さを検証し、複数行メタデータを受理する。組み合わせ検証は上書き後の最終値に対して行い、アイコン種別をモデルで返す。 |
| P2 | `test_mermaid_parser.c:4648` の22件チェックは成功状態と図種を確認する。位置、型、添字などはこの検査で検出できない。 | 上記の再現例と§7のモデル値・診断範囲を単体テストに追加する。 |

Windowsでは MinGW GCC 16.2.0 を使用し、READMEのC11厳格オプションで単体、確保失敗、viewerをビルドした。単体と確保失敗は終了0。fixtureのSHA-256は§1の値と一致した。実行ファイルの絶対パスに空白を含む状態で `node verify_viewer_snapshots.cjs <viewerの絶対パス>` を実行し、既存258件とclass・ER54件は一致、新規22件の比較は不一致で終了1だった。比較スクリプトの自己テストは成功。Linux GCC、ASan／UBSan、リーク検査は、利用できるLinux実行環境を確認できず未実行。

### 2026-12-29 修正後の再レビュー

判定は要修正。MinGW GCC 16.2.0 でC11厳格ビルドをやり直し、単体テスト、確保失敗テスト、比較スクリプトの自己テストは終了0。空白を含む絶対パスでビルド済みviewerを指定し、新規22件と既存312件（class・ER 54件、その他258件）の比較が終了0。新規fixtureのSHA-256は§1と一致、既存期待出力は `d924876` と一致した。前回の不正ヘッダー、余剰トークン、境界内の辺、端点の型、ID衝突の再現テストを確認した。C APIへの直接入力でBOM、CRLF、frontmatter、日本語ラベル、末尾改行なし、入力破棄後の参照、`diag == NULL`、`mmd_diagram_free(NULL)` を確認した。Linux GCC、ASan／UBSan、リーク検査は実行環境が確認できず未実施。

残件は次のとおり。下記の各例のヘッダーは `usecase`。

- `mermaid_usecase.c:1608`、同1380行。注記 `note for A LABEL` と関連 `A -- LABEL --> B` の `LABEL` に物理改行を含むMarkdown文字列を指定すると `MMD_SYNTAX`。§2どおり引用形式を識別し、閉じ引用までラベルを読み取る。
- 同1764、2136行。 `A` の次に `class A hot` を指定すると、対象添字は正しいが `target_span` と `class_name_span` はともに `0–0`。 `class Missing hot` は `MMD_SYNTAX` になるが診断も `0–0`。取得済みの対象・クラス名の範囲を展開後の各レコードに登録する。型違反の診断も、現在の演算子範囲から§5で指定した端点範囲に合わせる。
- 同314、501行。 `A[bad --> label]` と `A("first" "second")` が受理される。 `style A stroke:red %% ignored` もコメント部分をCSS値に含めて成功する。 `style A` は属性0件で成功する。裸ラベルの予約記号、複数の引用文字列、行末コメント、空のCSS宣言を検査する。
- `mermaid_parser.h:905`。 `actor A@{ icon: "fa:user" }` はアイコン名を保持するが、公開種別は `NORMAL`。§2のアイコン種別を返し、関連テストで確認する。
- `test_mermaid_parser.c:4651`。22件のfixtureループは引き続き状態と図種を検査する。今回の再現テストとスナップショットに加え、§7の確認点を公開モデルへのアサーションで検証する。

## 2026-12-29 修正後の検証記録

- 変更ファイル: `mermaid_parser.h`, `mermaid_usecase.c`, `viewer_usecase.c`, `test_mermaid_parser.c`, `tests/expected_viewer_usecase.txt`
- 環境: Windows, MinGW GCC 16.2.0, Node.js: v24.21.0
- 実行コマンド:
  - `gcc -std=c11 -Wall -Wextra -Werror -pedantic -I. -o build/test_mermaid_parser.exe test_mermaid_parser.c mermaid_parser.c mermaid_usecase.c mermaid_chart_common.c mermaid_class.c mermaid_er.c mermaid_sequence.c mermaid_state.c mermaid_gantt.c mermaid_pie.c mermaid_xy.c`
  - `build/test_mermaid_parser.exe`
  - `gcc -std=c11 -Wall -Wextra -Werror -pedantic -I. -o build/viewer.exe viewer.c viewer_state.c viewer_charts.c viewer_class_er.c viewer_usecase.c mermaid_parser.c mermaid_usecase.c mermaid_chart_common.c mermaid_class.c mermaid_er.c mermaid_sequence.c mermaid_state.c mermaid_gantt.c mermaid_pie.c mermaid_xy.c`
  - `node --preserve-symlinks-main --preserve-symlinks -e "require('./verify_viewer_snapshots.cjs')" build/viewer.exe`
- 結果: 単体テスト OK。`tests/usecase.md` 22/22 `MMD_OK`。class 31/31、ER 23/23。viewer比較は class_er 54/54、usecase 22/22、existing258/258 で OK。
- 修正確認: 注記・関連のMarkdown物理改行ラベル、class/style span登録と未定義対象診断、CSS/styleの空宣言・セミコロン・行末コメント、裸ラベル予約記号、複数引用文字列、文末尾検証、境界内制限、edge id解決、actor icon公開種別 `MMD_USECASE_ACTOR_ICON`。
- 確保失敗注入: 0件。`test_mmd_alloc.c` は MinGW で `__real_malloc` / `__real_free` / `__real_realloc` / `__real_calloc` が解決できずリンク失敗したため未実施。
- 未確認: Linux GCC、ASan、UBSan、リーク検査。

### 2026-12-29 再修正後のレビュー

判定は要修正。MinGW GCC 16.2.0 のC11厳格ビルドで、単体テスト・既存の確保失敗テスト・viewer比較は終了0。空白を含む絶対パスのviewerで新規22件、class・ER54件、その他258件が一致した。確保失敗テストはREADME記載の `-Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=strdup` を一つの引数にしてリンクした。引き継ぎにあったMinGWのリンク失敗はこの手順では再現しなかった。前回の再現例で、二重引用符とバッククォートで囲んだ複数行Markdownラベル、クラス対象・クラス名の範囲と未定義診断、空CSS・行末コメント・不正なラベルの拒否、アイコン種別を確認した。

- **P1 メモリ解放漏れ**。 `mermaid_usecase.c:1535` でラベルを確保してから終端の演算子がないと失敗し、1633行はラベルを解放しない。既存の確保追跡テストの一時コピーに `usecase\nA -- "label"\n` を追加すると、注入なしでも `MMD_SYNTAX` と未解放1件を確認した。複数行Markdownラベルでも同じ。複数行ラベル付き関連と注記を含む正常入力では、注入位置5、6、12でそれぞれ `MMD_NO_MEMORY` と未解放1件を確認した。731行と751行では、参照名配列の確保に失敗したとき、関連・注記レコードに渡すラベルなどが解放されない。構文エラーと各確保失敗位置の両方を回帰テストに追加する。
- **P1 関連演算子と長さ**。 `mermaid_usecase.c:1425`、同1541行。 `A ---> B` と `A <--- B` は `MMD_SYNTAX`。 `A -- "label" -> B` と `A -- "label" -- B` は両方とも右矢印として成功する。さらに引用ラベル付きの `-->` は `minlen=2` になり、§2の `1` と異なる。fixtureの明示辺 `opens` も、§7の `2` に対して期待出力に `3` が記録されている。引用の有無にかかわらず演算子の形とダッシュ本数を検査し、モデル値のアサーションを追加した上で新規期待出力を更新する。

Linux GCC、ASan／UBSan、リーク検査は、利用できるLinux実行環境が確認できず未実施。


## 2026-12-29 再修正後の検証記録

- 変更ファイル: `mermaid_usecase.c`, `test_mermaid_parser.c`, `test_mmd_alloc.c`, `tests/expected_viewer_usecase.txt`
- 環境: Windows, MinGW GCC 16.2.0, Node.js: v24.21.0
- 実行コマンド:
  - `gcc -std=c11 -Wall -Wextra -Werror -pedantic -I. -o build/test_mermaid_parser.exe test_mermaid_parser.c mermaid_parser.c mermaid_usecase.c mermaid_chart_common.c mermaid_class.c mermaid_er.c mermaid_sequence.c mermaid_state.c mermaid_gantt.c mermaid_pie.c mermaid_xy.c`
  - `build/test_mermaid_parser.exe`
  - `gcc -std=c11 -Wall -Wextra -Werror -pedantic -I. -o build/test_mmd_alloc.exe test_mmd_alloc.c mermaid_parser.c mermaid_usecase.c mermaid_chart_common.c mermaid_class.c mermaid_er.c mermaid_sequence.c mermaid_state.c mermaid_gantt.c mermaid_pie.c mermaid_xy.c -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=strdup`
  - `build/test_mmd_alloc.exe`
  - `gcc -std=c11 -Wall -Wextra -Werror -pedantic -I. -o build/viewer.exe viewer.c viewer_state.c viewer_charts.c viewer_class_er.c viewer_usecase.c mermaid_parser.c mermaid_usecase.c mermaid_chart_common.c mermaid_class.c mermaid_er.c mermaid_sequence.c mermaid_state.c mermaid_gantt.c mermaid_pie.c mermaid_xy.c`
  - `node --preserve-symlinks-main --preserve-symlinks -e "require('./verify_viewer_snapshots.cjs')" build/viewer.exe`
- 結果: 単体テスト OK。確保失敗注入テスト OK。`tests/usecase.md` 22/22 `MMD_OK`。viewer比較は class_er 54/54、usecase 22/22、existing258/258 で OK。
- 修正確認: 関連ラベル確保後の終端演算子失敗時の解放、参照名配列確保失敗時の relation/note 初期化済み id/label 解放、汎用矢印演算子とダッシュ本数による `minlen`、引用ラベル後の終端演算子検査、Markdownラベル、fixture の `opens`/`Reviewer`/`include`/`places` の id・minlen・label_format・label アサーション、確保失敗位置回帰テスト。
- 未確認: Linux GCC、ASan、UBSan、リーク検査。

### 2026-12-29 前回指摘の修正確認

Windowsで前回指摘の2件の修正を確認した。MinGW GCC 16.2.0 で単体テスト、確保失敗テスト、viewerをC11厳格オプションで再ビルドした。単体と確保失敗テスト、比較スクリプトの自己テストは成功。空白を含むviewerの絶対パスを指定した比較は終了0で、ユースケース22件、class・ER54件、その他258件が一致した。既存期待出力2ファイルは `d924876` と同じ。ユースケースfixtureのSHA-256は§1と一致した。

- 関連の構文とモデル値。新規単体テストで `A ---> B` と `A <--- B` のマーカーと `minlen=2`、引用ラベル付きの `-->` の `minlen=1`、不正な終端演算子の拒否を確認した。fixture中の明示辺 `opens` と `starts` は両方 `minlen=2`。
- メモリ解放。既存テストに加え、確保追跡テストの一時コピーで5入力を検査した。終端演算子がない引用ラベルと複数行Markdownラベルは各4箇所、前方参照先の種別誤りは12箇所、複数行ラベル付き関連と注記は20箇所、明示IDと引用ラベル付き関連は16箇所で失敗を注入した。追加の計56箇所すべてで確保失敗の状態、NULL出力、解放漏れ・二重解放がないことを確認した。注入なしではそれぞれ期待した成功または構文エラーになった。

Linux GCC、ASan／UBSan、リーク検査は未確認。ローカルに利用可能なWSL環境がなく、Linux共有索引にも今回の検証記録は見つからなかった。§7に基づく受け入れ判定は保留。
