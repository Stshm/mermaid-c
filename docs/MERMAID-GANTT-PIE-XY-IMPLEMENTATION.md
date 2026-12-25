# Mermaid Gantt・Pie・XY Chart パーサー設計・実装指示書

## Agent handoff

Status: active
Objective: `mmd_parse_diagram` に `gantt`、`pie`、`xychart`／`xychart-beta` の解析を追加し、設計適合レビュー指摘を修正する。
Completed: Gantt の符号付きゼロとオーバーフロー診断の修正を確認。MinGW の単体テスト、追加28件の検証、新規20ブロック、既存238ブロックの出力比較、確保失敗71箇所が通過。
Next: LinuxのGCC／ClangとASan／UBSanで再検証する。
Decisions: Gantt は日時式と構造上の参照を返す。3図種は frontmatter の原文を保持する。描画と日時評価は呼び出し側で行う。
Blockers: 今回の再検証範囲で修正を要する残件なし。Linuxの検証は未実施。
References: `/pj/mermaid-c/mermaid_parser.h`、`mermaid_parser.c`、`test_mermaid_parser.c`、`tests/gantt.md`、`tests/pie_and_xy_chart.md`。
Updated: 2026-12-25

## 1. 対応範囲

C11 の共通 API から、図の意味データと元の UTF-8 入力に対するバイト範囲を返す。既存の2ファイル各10ブロックを今回の正例とし、公式文書を補助資料にする。対応範囲と実装上の検証規則は本書を優先する。サンプル中の compact、donut、ハイライト、配色およびデータラベルの設定は frontmatter として保持する。設定の解釈、カレンダー計算、軸の自動計算、描画、Markdown 取込 API、PDFNitas 連携は別工程とする。

- Gantt はセクション、タスク、日時と期間の式、複数参照、マーカー、本文オプションを解析する。対話構文 `click … href/call` は `MMD_UNSUPPORTED`。
- Pie は `showData`、タイトル、ラベル付きの値を解析する。
- XY は方向、タイトル、軸の定義、名前付き・名前なしの棒／折れ線系列、点ラベルを解析する。
- 3図種で `accTitle:` と `accDescr:`／`accDescr { … }` を扱う。設定ディレクティブ `%%{…}%%` は既存の扱いに合わせて `MMD_UNSUPPORTED`。

参照資料は [Gantt](https://mermaid.js.org/syntax/gantt.html)、[Pie](https://mermaid.js.org/syntax/pie.html)、[XY Chart](https://mermaid.js.org/syntax/xyChart.html)。

## 2. 公開 API と統合

`mermaid_parser.h` の既存 `MmdDiagramKind` の値と順序を維持し、予約済みの `MMD_DIAGRAM_GANTT`、`MMD_DIAGRAM_PIE`、`MMD_DIAGRAM_XY` を使用する。ヘッダーに図種別の読み取り用構造体と以下のアクセサーを追加する。

```c
const MmdGantt *mmd_diagram_gantt(const MmdDiagram *diagram);
const MmdPie *mmd_diagram_pie(const MmdDiagram *diagram);
const MmdXYChart *mmd_diagram_xy(const MmdDiagram *diagram);
```

- `mmd_parse` は引き続きフローチャート専用。新3図種と `xychart-beta` に `MMD_UNSUPPORTED` を返す。`mmd_parse_diagram` では新3図種を個別パーサーへ dispatch し、`quadrantChart` と `treemap` は従来の未対応分岐へ送る。
- `known_diagram_header_at` はハイフンを単語境界にする。既存の図種判別への影響を避けるため、新図種の dispatch で `xychart-beta` を先に照合し、次に `xychart` を照合した上で、各パーサーがヘッダー末尾の許可構文を検査する。`xychart-beta2` や `gantt-other` は受理しない。`pieces`、`piechart` は従来どおり `MMD_SYNTAX`。
- 新規ファイルは `mermaid_gantt.c`、`mermaid_pie.c`、`mermaid_xy.c`、チャート用の内部共通処理 `mermaid_chart_common.c/.h`。内部関数は他図種と同様に `utf8, length, header_pos, out, diag` を受ける。構造体の最終確保と dispatch の失敗も含め、各型の解放責任を明確にする。
- 共通前処理は既存の入力検証、BOM、空行、コメント、`parse_frontmatter` を使用する。dispatch の `free_parser(&p)` より前に新図種の分岐を確定し、成功時だけ `p.frontmatter` と `p.frontmatter_span` を新図種に移譲して `p.frontmatter = NULL` にする。複製は不要。新図種のパース失敗時、移譲前の frontmatter は `free_parser` で回収し、移譲後は図種別の destructor が回収する。旧図種の frontmatter の扱いは現行テストで回帰確認する。
- アクセサーは `NULL` または図種不一致で `NULL`。成功時の全データは `MmdDiagram` の所有とし、入力バッファを破棄した後も参照できる。文字列は NUL 終端のコピー、配列は `const T *` と `size_t …_count`。空配列は `NULL` と 0。欠落文字列は `NULL`、欠落範囲は `{0,0}`、欠落添字は `SIZE_MAX`。`mmd_diagram_free(NULL)` は許容する。

### 共通の公開フィールド

各図種の先頭に `MmdChartMeta meta` を置く。内訳は `const char *title, *acc_title, *acc_descr, *frontmatter` と、対応する `MmdSpan title_span, acc_title_span, acc_descr_span, frontmatter_span`、さらに `MmdSpan header_span`。frontmatter は開始・終了の区切り行とその直後の改行を含む既存のコピー範囲とする。本文タイトルと frontmatter 内のタイトルはそれぞれ保持し、本文の値だけを `meta.title` に入れる。

全範囲は元の入力先頭からの半開区間 `[begin,end)`。文範囲はキーワードまたはラベルの先頭から、末尾空白・コメント・区切りを除いた文末まで。値範囲は元のトークンを指し、引用値では両方の引用符を含む。アクセシビリティ説明のブロック値は波括弧内の外側空白を除いた範囲。引用解除した値の文字数と範囲長は独立する。

### 字句、数値、診断

- 長さ付き入力を `size_t` の添字で読み、改行は LF／CRLF／CR、末尾改行なしも受理する。空白は ASCII のスペース・タブ、キーワード照合は大文字小文字を区別する。各パーサーはヘッダー以降の全入力を処理する。
- Gantt の文は物理行単位。コメントは行頭のインデント直後の `%%` で、`axisFormat %Y %%` のような値中の百分率記号を保持する。Pie／XY は引用や `accDescr` ブロックの外で `;` も文区切りにでき、値の外の `%%` から物理行末までをコメントとする。XY のリスト内の改行とコメントは空白扱い。閉じ忘れをこの処理で飲み込まない。
- 引用を解釈する位置では `"` を使用し、区切り文字や `%%` を値として保つ。図種共通のローカル規則として `\"` と `\\` を引用符とバックスラッシュに戻し、それ以外のバックスラッシュは保持する。引用値の改行は構文エラー。文字列の HTML 解釈や entity 展開は呼び出し側で行う。
- 共通十進数は符号任意の `[0-9]+(\.[0-9]+)?` または `\.[0-9]+`。指数・16進・NaN・Inf・桁区切りは構文エラー。Pie には下記の追加制約を適用する。ASCII 字句を全体照合してからロケール非依存で有限の `double` に変換する。プロセス全体の `setlocale` を変更しない。MinGW と Linux の C11 ビルドで同じ結果を返し、オーバーフローと非ゼロ値のゼロへのアンダーフローをエラーにする。符号を除いた数値範囲を返すような位置ずれに注意する。
- 本文内の `title`、`accTitle`、`accDescr` が複数あれば最後の値と範囲を残す。空のタイトルおよび空のアクセシビリティ本文は `MMD_SYNTAX`。説明ブロックは改行を含められ、最初の `}` で閉じる。閉じ忘れは EOF を指す。
- 対応構文の誤り、未知の文、意味データの不整合は `MMD_SYNTAX`。明示した非対応機能は `MMD_UNSUPPORTED`。図種別件数／バイト上限は `MMD_LIMIT`、確保失敗は `MMD_NO_MEMORY` と `{0,0}`。異常トークン全体を指し、必要トークンが欠ける場合は挿入位置のゼロ幅範囲を返す。UTF-8 コードポイントの途中を範囲端にしない。
- エラーは一件。まず前処理、次に文を順に解析し、Gantt の参照検証は全行が構文上正しい場合に行う。失敗時は `*out == NULL`、診断文字列は静的寿命。`diag == NULL` も許容し、成功時は診断を空にする。
- 入力上限 256 KiB、コピー後の個々の本文文字列は `MMD_MAX_LABEL_BYTES`、Gantt ID は `MMD_MAX_ID_BYTES`。frontmatter は入力上限を適用する。新規公開上限として Gantt セクション 512・タスク 2048・参照合計 8192・除外トークン 2048、Pie スライス 2048、XY カテゴリー 2048・系列 512・全系列の点合計 8192 を定義する。上限ちょうどは受理し、最初の超過要素を指す。配列拡張時はサイズ積と加算を確認し、失敗途中のネストした配列まで解放する。

## 3. Gantt

### モデル

| 型 | 公開フィールドと意味 |
| --- | --- |
| `MmdGantt` | `meta`、`sections/section_count`、`tasks/task_count`、`excludes/exclude_count`。値と対応する `*_span` を持つ `date_format`、`axis_format`、`tick_interval`、`weekday`、`weekend`、`today_marker` |
| `MmdGanttSection` | `name`、`name_span`、`span`、`first_task`、`task_count`。空セクションは `first_task = SIZE_MAX` |
| `MmdGanttTask` | `label`、`id`、`label_span`、`id_span`、`span`、`section_index`、`flags`、`start`、`end` |
| `MmdGanttExpr` | `kind`、`text`、`span`、`duration_value`、`duration_unit`、`refs/ref_count`、`previous_task` |
| `MmdGanttRef` | `id`、`span`、解決済みの `task_index` |
| `MmdGanttExclude` | `text`、`span`。各行のトークンを単一配列に集約 |

`flags` は ACTIVE、DONE、CRIT、MILESTONE、VERT のビット集合。`kind` は IMPLICIT、DATE、DURATION、AFTER、UNTIL。期間単位は NONE、MILLISECOND、SECOND、MINUTE、HOUR、DAY、WEEK、MONTH、YEAR。式の `text` と `span` は空白を除いた式全体。期間以外の期間値は 0 と NONE、参照を持たない式の参照配列は空、IMPLICIT 以外の `previous_task` は `SIZE_MAX`。IMPLICIT の `text` は `NULL`、範囲は欠落扱いとする。

### 構文と組み立て

1. `gantt` ヘッダーは単独。続く行は共通メタデータ、本文オプション、`section <名前>`、タスクの順に判定する。Gantt のオプションは表のフィールド名に対応する `dateFormat`、`axisFormat`、`tickInterval`、`weekday`、`weekend`、`todayMarker`。行の残りを空白除去して保持し、空値はエラー。重複時は最後の値を採用する。時間／曜日／スタイルの解釈は後段に任せ、サンプルの `tickInterval 1decade` も原文を返す。オプション名や `click` の直後がコロンならタスクのラベルとして扱える。アクセシビリティ構文 `accTitle:`・`accDescr:` は予約する。
2. `excludes` は空白またはカンマで区切り、`weekends`、曜日、日付トークンをそのまま格納する。空行値と、先頭・末尾・連続カンマによる欠落要素はエラー。複数行の入力順を維持する。日付と曜日の評価は後段に任せる。
3. タスクは最初の `:` で区切る。左側のラベルは空白を除去した原文。右側はカンマ分割して前後空白を除去し、空のフィールドはエラー。右側の `17:49` 等に含まれるコロンは保持する。先頭から認識できるタグを消費してビットを立てる。同じタグの反復は同じビットに集約する。タグのみ、または残り4項目以上はエラー。
4. タグ後の残りが1項目なら「終了」、2項目なら「開始、終了」、3項目なら「明示 ID、開始、終了」。ID は非空で ASCII 空白・カンマ・コロンを含まない UTF-8 トークンとし、タグ名・`after`・`until` は予約。匿名タスクの ID は `NULL`。セクション前のタスクは `section_index = SIZE_MAX`。同名セクションは出現ごとに別レコードとし、空セクションも保持する。
5. 開始の省略は IMPLICIT。直前タスクの添字を設定し、先頭タスクでは `SIZE_MAX`（呼び出し側が起点を決める）。直前の判定は全タスクの文書順で、セクションをまたぐ。明示開始は DATE または `after ID [ID …]`。終了は DATE、DURATION、`until ID [ID …]`。裸の `after`／`until`、または逆の位置での使用は構文エラー。
6. 終了トークンが「十進数＋`ms/s/m/h/d/w/M/y`」に完全一致すると DURATION とし、ゼロ以上の値を格納する。`ms` を `m` と区別する。ほかの非空トークンは DATE として保持する。開始の非参照トークンは DATE。`dateFormat X` の `0, 71` のように接尾辞のない数値は DATE。DATE の妥当性、開始と終了の大小、休業日補正、マーカー位置は計算しない。

タスクを1件以上必要とし、0件なら EOF 位置の `MMD_SYNTAX`。

### 参照解決

全タスクを読み終えた後、明示 ID から添字を引き、前方参照とセクションをまたぐ参照を解決する。診断順は重複 ID、未定義 ID、循環。各検査はタスク・式・参照の入力順で走査する。重複 ID は後から現れた ID、未定義 ID は参照トークンを指す。各参照リストは入力順のまま返す。AFTER は参照先の終了、UNTIL は参照先の開始を参照するため、タスク単位で循環判定すると有効な入力を拒む。

循環は開始・終了を別頂点とし、「式の値を得るために必要な頂点」へ辺を張って検査する。IMPLICIT 開始から直前の終了、AFTER 開始から参照先の各終了、DURATION 終了から自タスク開始、UNTIL 終了から参照先の各開始。DATE と起点未設定の IMPLICIT には依存辺なし。タスク順の開始、終了の順に反復型 DFS を実施し、探索中の頂点に戻る辺を最初に検出したら `MMD_SYNTAX`。範囲はその参照 ID、期間トークン、または暗黙開始を持つタスクのラベルのいずれか。深い依存で C の呼び出しスタックを消費しない。

## 4. Pie

`MmdPie` は `meta`、`int show_data`、`show_data_span`、`slices/slice_count`。各 `MmdPieSlice` は `label`、`double value`、`span`、`label_span`、`value_span`。

- ヘッダーは `pie [showData] [title <文末までのテキスト>]`。本文の `title` も使える。ヘッダー内のオプションが重複したり未知の末尾が付いたりすれば構文エラー。タイトルは非引用の行末テキスト、または一つの引用値として扱う。
- スライスは `"ラベル" : 値`。値は ASCII 数字1桁以上と、任意の小数部1〜2桁。符号なしで数値として 0 より大きいこと。空ラベルはエラー。引用解除後の完全一致で重複ラベルを検出し、後のラベルを `MMD_SYNTAX` とする。値の配列をソート、集約、百分率化せず、入力順のまま返す。
- 1スライス以上を必要とする。ヘッダーだけ、またはタイトルだけの入力は EOF 位置の `MMD_SYNTAX`。

## 5. XY Chart

| 型 | 公開フィールドと意味 |
| --- | --- |
| `MmdXYChart` | `meta`、`orientation`、`orientation_span`、`x_axis`、`y_axis`、`series/series_count` |
| `MmdXYAxis` | `kind`（ABSENT、AUTO、RANGE、CATEGORIES）、`title`、`span`、`title_span`、`double min, max` と `min_span, max_span`、`categories/category_count` |
| `MmdXYCategory` | `text`、`span` |
| `MmdXYSeries` | `kind`（BAR、LINE）、`name`、`name_span`、`span`、`points/point_count` |
| `MmdXYPoint` | `double value`、`label`、`span`、`value_span`、`label_span` |

- `xychart` と `xychart-beta` は同じ図種。任意の `horizontal`／`vertical` をヘッダーに1個置ける。省略時は VERTICAL で範囲は欠落扱い。水平指定でも x/y の意味と配列を入れ替えない。
- タイトル・軸名・系列名・カテゴリーは一語または二重引用文字列。非引用のカテゴリー／テキストは空白、引用符、リスト記号、文区切り、コメント開始、範囲矢印で区切る。空文字列はエラー。数値に見えるカテゴリーも文字列として保持する。
- `x-axis [名前] [カテゴリー列]`、`x-axis [名前] 最小 --> 最大`、`y-axis [名前] 最小 --> 最大`、`x-axis 名前`／`y-axis 名前` を受理する。角括弧を使うカテゴリー列は X 軸のみ。名前省略の数値範囲は「先頭に数値と矢印」があるかで判別し、名前付きの場合は名前1個の後に残りを解析する。明示範囲は `min < max` とし、逆転・同値は最大値を指す `MMD_SYNTAX`。軸省略は ABSENT、名前のみは AUTO。重複軸は後の軸キーワードを指すエラー。
- `bar [名前] [点の列]`／`line [名前] [点の列]`。全系列を文書順、各点をリスト順のまま返す。点は十進数と任意の直後の二重引用ラベル。公式構文では棒系列にもラベルを書けるため、構文解析結果には保持する。描画側は棒の個別ラベルを使うか判断できる。名称が一致しても系列は独立のまま扱う。
- 各リストは1項目以上。空要素、末尾カンマ、閉じ括弧忘れ、余分な末尾トークンは構文エラー。カテゴリー数と点数の不一致、系列間の長さの違い、表示範囲外の点は入力どおり返す。並べ替え、補完、打ち切り、軸範囲の推定は行わない。系列が一つもなければ EOF 位置の `MMD_SYNTAX`。

## 6. 実装順序

1. `73827ca` を基準に作業ツリーを確認し、README の現行コマンドで単体テストと viewer をビルドする。`git ls-files -- 'tests/*.md'` の全ファイルを同じパス文字列・順序・ロケールで viewer に渡し、ベースライン出力を採取する。既存の未追跡ファイルは保持する。
2. 公開型とアクセサー、内部共通モジュール、dispatch、frontmatter の所有権と解放を実装する。Pie、XY、Gantt の順に個別実装し、図種ごとに正常系と診断系を追加する。
3. `viewer.c` で新3図種を明示的に分岐し、新しい `viewer_charts.c` で公開データを確認できる出力を追加する。図種、メタデータ、値、順序、参照添字、範囲を出す。既存の派生分岐と旧図種の出力を維持する。現行 `isstart` は3連バッククォートの直後に `mermaid` がある開きフェンスだけを認識する。`tests/gantt.md` も読めるよう、開きフェンスと `mermaid` の間の空白・タブを許容する。`mermaid-extra` 等を誤認しないこと。
4. README の説明とコンパイル対象を更新して本書へリンクする。既存のテストファイル名で検証し、今回の2ファイルを実装差分に含める。個別の異常値や上限テストは `test_mermaid_parser.c` に置く。
5. MinGW と Linux の GCC／Clang で警告をエラーにした C11 ビルドと単体テストを実行する。Linux では ASan／UBSan とリーク検査、3図種の確保失敗テストを行う。検証結果と継続事項をこのハンドオフに反映する。

実装後の Linux ビルドコマンド（MinGW では `cc` を `gcc`、出力を `.exe` に読み替える）。

```sh
mkdir -p build
cc -std=c11 -Wall -Wextra -Wpedantic -Werror \
  mermaid_parser.c mermaid_sequence.c mermaid_state.c mermaid_chart_common.c \
  mermaid_gantt.c mermaid_pie.c mermaid_xy.c test_mermaid_parser.c \
  -lm -o build/test_mermaid_parser
./build/test_mermaid_parser
cc -std=c11 -Wall -Wextra -Wpedantic -Werror \
  mermaid_parser.c mermaid_sequence.c mermaid_state.c mermaid_chart_common.c \
  mermaid_gantt.c mermaid_pie.c mermaid_xy.c viewer.c viewer_state.c viewer_charts.c \
  -lm -o build/viewer
./build/viewer tests/gantt.md tests/pie_and_xy_chart.md
```

## 7. 受入条件

| 項目 | 確認する結果 |
| --- | --- |
| 既存機能 | 全単体テストが OK。基準の追跡済み Markdown の全ブロックで viewer のステータス・診断・意味データが一致。既存テストの `known[]` では共通 API の新図種ヘッダーのみを `MMD_SYNTAX` に変更し、`pie\nA --> B` も `MMD_SYNTAX`。旧 API の期待値は維持 |
| サンプル | `tests/gantt.md` の10件と `tests/pie_and_xy_chart.md` の10件すべてが `MMD_OK`。件数も検査し、ファイルの読み飛ばしを検出する。後者は Pie 2件、XY 8件 |
| 共通 API | null・別図種アクセサー、入力バッファ解放後の参照、全フィールドの所有権、長さ付き非 NUL 終端入力、BOM・CRLF・日本語同居、欠落 frontmatter、frontmatter に設定がある正例、閉じ忘れ、`%%{`、不正 UTF-8、埋め込み NUL。診断と公開範囲の両端で原文を比較 |
| Gantt 正常系 | メタデータ1／2／3項目、各タグ、連続 `excludes`、匿名 ID、空セクション、セクションをまたぐ暗黙開始、`HH:mm`、`X`、`1.5d`、`1ms`、`1M`、`0d`、複数 ID の参照順と前方参照が正しい。終了が固定日時のタスクと前方の `after` を組み合わせ、タスク単位なら循環に見える有効例を受理 |
| Gantt 異常系 | 空フィールド、項目過多、空参照、位置を逆にした参照、重複 ID、未定義 ID、自己参照を含む実際の端点循環、`click` の `MMD_UNSUPPORTED`。循環例は `A : a, after b, 1d` と `B : b, after a, 1d` |
| Pie | 同行／別行タイトル、`showData`、日本語と引用中の `:`・`;`・`%%`、小数、入力順。空・重複ラベル、値ゼロ、負数、小数3桁、欠落コロン、末尾ごみはエラー |
| XY | 両ヘッダー、両方向、省略軸、名前のみの軸、範囲とカテゴリー、混在系列、`+.6` と `-.34`、点ラベル、カテゴリー数と異なる系列長の保持。重複軸、Y カテゴリー、逆転範囲、NaN、欠落カンマ、末尾カンマ、空リスト、閉じ忘れはエラー |
| 上限と異常終了 | 新上限ごとにちょうどと1超過、文字列4096／4097バイト、ID63／64バイト、有限値のオーバーフローとアンダーフロー、C／小数点がコンマのロケールでの一致。代表入力で各確保箇所を一つずつ失敗させ、診断、`*out == NULL`、リーク／二重解放なしを確認 |

有効な端点依存の回帰例には次を使う。`A` の開始は `B` の終了を、`B` の開始は `A` の終了を参照する。両方の終了が固定日時なので、各端点の依存に循環はない。

```mermaid
gantt
    A : a, after b, 2026-12-25
    B : b, after a, 2026-12-26
```

この例が返すのは参照構造であり、別工程の日程評価で開始と終了の大小を検証する。

## 実装レビュー（2026-12-23）

基準は `73827ca`。レビュー対象は新規ソースを含む作業ツリー。MinGW GCC の C11・`-Wall -Wextra -Wpedantic -Werror` 付きビルドで単体テストは `OK`。新規の Gantt 10件・Pie 2件・XY 8件を viewer で確認し、追跡済みの既存238ブロックの出力は基準と一致した。以下の `\n` は改行を表す。

1. **P1 共通 API のエラー契約が退行。** `mermaid_parser.c:3114` の新しい UTF-8 検査は引数・長さ検査と出力初期化より先に実行される。NULL 入力と `flowchart LR\n\xFF` はともに `MMD_SYNTAX` になり、呼び出し前の出力ポインターと診断が残る。既存の `validate_input` を使い、引数・上限・入力の順序と診断を復元する。
2. **P1 解放漏れと確保失敗時の返却値。** `mermaid_gantt.c:563` の destructor は本文オプション6種を解放しない。全オプション入りの正常入力をパース・解放すると6確保が残った。`mermaid_pie.c:81` 以降のエラー経路では配列だけを解放し、蓄積済みラベルが残る。`pie\n"A":1\n"B":2\n"C":x\n` で2確保が残った。代表入力の確保失敗注入で、Gantt 22箇所中2箇所、Pie 9箇所中1箇所で返却値が仕様と不一致。XY 14箇所ではステータスは一致したが11箇所で診断条件を満たさなかった。Gantt の期間変換と Pie のタイトル解析では下位エラーを握りつぶす。各図種で実際に確保した要素を一元的に解放し、失敗を `MMD_NO_MEMORY`、範囲を `{0,0}` に統一する。
3. **P2 XY の複数行リストとメタデータの位置。** `mermaid_xy.c:45` で、リストが次行まで進んでもカーソルを先頭行の終端へ戻す。`xychart\nline [1,\n 2]\n` と複数行の X カテゴリーが拒絶される。終端判定は閉じ括弧のある行で行い、span も閉じ括弧まで保持する。メタデータ解析がヘッダー直後にしかなく、系列の後の `title Later` も拒絶される。
4. **P2 Pie の文処理・引用・範囲。** `mermaid_pie.c:84` 以降が行単位で独立処理し、`accTitle:`／`accDescr`、セミコロン区切り、スライス末尾コメントを扱えない。スライス後の `%%{…}%%` は `MMD_OK` で読み飛ばす。引用解除後もエスケープされた引用符の前にバックスラッシュが残り、`header_span` は未設定。`pie\n"A"` の診断が入力外 `[7,8)` を返し、`pie\n日` では UTF-8 コードポイント途中を指す。文境界と引用解除を共通化し、診断範囲も同じ字句境界に揃える。
5. **P2 Gantt の開始・終了式の分類。** `mermaid_gantt.c:220` 以降で両端点に同じ期間判定を適用するため、`A : 1d, 2d` の開始が DURATION になる。1項目の `B : after a` は終了に AFTER を受理し、循環検査もその端点の依存辺を扱わない。`A : +1d` と `A : -1d` は DATE になる。AFTER／UNTIL の `text` も未設定。式の位置に応じて判定し、期間候補の変換失敗を伝搬する。日付へのフォールバックで診断を残さない。空白を挟む `axisFormat : 1d` はタスクとして扱う。
6. **P2 十進変換がロケールに依存。** `mermaid_chart_common.c:129` が現在のロケールの `strtod` に依存する。MinGW の `German_Germany.1252` では `pie\n"A":1.25\n` が診断なしの `MMD_SYNTAX` になった。XY では `line [1.]` も受理した。ASCII 文法の全体一致とロケール非依存の変換を共通化し、数値エラーはトークン範囲を返す。
7. **P2 件数の合計上限が未適用。** `mermaid_gantt.c:245`・`270` は式ごとの参照数、`mermaid_xy.c:199` は系列内の点数だけを確認する。8192要素と1要素を別の式／系列に置くと合計8193で成功した。図全体のカウンターで最初の超過要素に `MMD_LIMIT` を返す。既存の上限テストにこの分割ケースを追加する。

## 修正後の中間確認（2026-12-24）

前回の指摘番号で記録する。MinGW GCC の C11・`-Wall -Wextra -Wpedantic -Werror` 付きビルドと単体テスト、新規20ブロックが通過。既存238ブロックの viewer 出力は `73827ca` と一致した。

1. **確認済み。** NULL 入力は `MMD_INVALID_ARGUMENT`、不正 UTF-8 は `MMD_INVALID_UTF8`。入力上限を超えた不正 UTF-8 は `MMD_LIMIT`、埋め込み NUL は位置付き `MMD_SYNTAX`。全ケースで `*out == NULL`。
2. **一部残存。** Gantt の全6オプション付き正常例、Pie の3スライス目で失敗する例で解放漏れは解消。Gantt 20、Pie 7、XY 12の計39箇所に確保失敗を注入し、全件が `MMD_NO_MEMORY` と `*out == NULL` を返し、未解放の割り当てはなかった。診断位置が `{0,0}` 以外の箇所は Gantt 12、Pie 4、XY 9の計25。 `mermaid_chart_common.c:20` で `MMD_NO_MEMORY` の範囲を統一できる。
3. **確認済み。** 複数行の X カテゴリーと系列、リスト内コメント、系列の後のタイトルを受理。カテゴリ列と系列の範囲は閉じ括弧まで、後続の設定ディレクティブは `MMD_UNSUPPORTED`。
4. **未適用。** Pie のヘッダー範囲は設定済み。アクセシビリティ文、セミコロン、末尾コメント、エスケープ、EOF の診断範囲は前回の問題を再現した。
5. **未適用。** Gantt の開始・終了式の誤分類と、DATE にフォールバックしたとき成功時にも残る診断を再現した。7の Gantt 正常境界入力にも同じ診断が残った。
6. **一部残存。** 小数点がコンマのロケールで Pie の `1.25`、XY の `-1.25`、Gantt の `1.25d` を受理し、XY の `1.` は拒絶する。 `mermaid_chart_common.c:153` の小数部スケールが桁数だけでオーバーフローするため、`1.25` に末尾ゼロ310桁を足した値と、`0.` にゼロ309桁と `1` を続けた表現可能な `1e-310` を拒絶する。
7. **件数は確認済み。** Gantt は異なるタスクの AFTER・UNTIL、XY は line・bar に4096件ずつ分割しても合計8192件を受理し、後者に1件追加すると `MMD_LIMIT`。Gantt は超過参照 ID 全体を指す。XY は超過点の先頭を指すゼロ幅範囲なので、トークン全体を返す診断規則への対応が残る。

## 修正後の再レビュー

MinGW の C11・警告エラー付きビルドと単体テスト、新規20ブロックが通過。既存238ブロックの viewer 出力は `73827ca` と一致した。共通 API、XY 複数行入力、合計8192／8193件の超過範囲を再確認した。確保失敗を Gantt 20、Pie 7、XY 12の計39箇所へ注入し、全件で `MMD_NO_MEMORY`、空の出力、診断範囲 `{0,0}` と未解放の割り当てがないことを確認した。

- **P2・指摘4。** 通常の Pie スライス間のセミコロン、末尾コメント、引用解除、アクセシビリティ文、UTF-8／EOF の診断範囲は修正済み。ヘッダーとメタデータの後にもセミコロンが使える仕様だが、`pie showData; "A":1` はヘッダーで拒絶され、`accTitle: Accessible; "A":1` は後続スライスが値に取り込まれる。逆に `title "Shares" junk` と `accDescr {Text} junk` は余分な文字があっても成功する。 `mermaid_pie.c:129`、`mermaid_chart_common.c` のメタデータ処理を確認する。
- **P2・指摘5。** 誤った位置の AFTER は拒絶され、DATE 成功時に診断は残らなくなった。 `A : +1d` は DURATION になるべきところ DATE、`A : -1d` もエラーになるべきところ DATE で成功する。開始式の `A : 1d, 2d` は、開始の非参照トークンを DATE として保持する本書の契約に反して拒絶される。AFTER／UNTIL の `text` は依然 NULL、`axisFormat : 1d` はタスクとして登録されない。 `mermaid_gantt.c:230`、`mermaid_gantt.c:302` と本文オプション分岐を確認する。
- **P2・指摘6。** ロケール差と前回の長い小数部の拒絶は解消した。18桁で有効数字を切り捨てるため、`1.0000000000000001111` は `double` への丸めでは `1.0000000000000002` になるが、パーサーでは `1` になる。その結果、`y-axis 1 --> 1.0000000000000001111` が同値範囲として拒絶される。 `mermaid_chart_common.c:221` 付近の数値変換を確認する。
- **P2・Linux ビルド手順。** `mermaid_chart_common.c` のオブジェクトが外部シンボル `powl` を参照することを `nm` で確認した。README と本書の Linux コマンドに libm の指定がない。Linux のリンクと ASan／UBSan は今回未実施。

## 設計適合レビュー（2026-12-24）

MinGW GCC 16.2.0 の C11 厳格ビルドと単体テストが通過。新規フィクスチャは Gantt 10、Pie 2、XY 8 の全20件で `MMD_OK`。基準 `73827ca` の追跡済み238ブロックの viewer 出力と一致した。正常・異常の5入力で確保失敗を71箇所に注入し、全件 `MMD_NO_MEMORY`、出力 NULL、診断範囲 `{0,0}`、二重解放・未解放なしを確認した。Linux とサニタイザーは未実施。

| 優先度 | 指摘と再現条件 |
| --- | --- |
| P1 | `mermaid_chart_common.c` の `mmd_chart_parse_decimal` は `strtod` の `endptr` が指す `buf` を解放してから `*endptr` を読む。このビルドでは `A : 30d` が `MMD_OK` のまま DATE になり、正例 `tests/gantt.md` にも同じ誤分類が出た。変換結果と終端を解放前に検証する。サンプルのテストは式の種別・値・単位も比較する |
| P2 | `mermaid_gantt.c` の `gantt_parse_expr` は期間変換の構文エラーを DATE にフォールバックし、数字310桁に `d` を付けたオーバーフローも `MMD_OK` で受理する。`dateFormat X` の `A : -1, 2` は符号付き DATE の開始値にもかかわらず `MMD_SYNTAX`。開始と終了、期間の字句不一致と変換失敗を区別する |
| P2 | Gantt の文境界が物理行単位になっていない箇所がある。`click : 1d` はタスクになるべきところ `MMD_UNSUPPORTED`。共通メタデータ処理で `title A; B` は失敗し、`title 100% %% done` は `100%` だけを返す一方、`axisFormat %Y %%` は原文を返す |
| P2 | `mermaid_xy.c` の `xy_skip_list_ws` は `line [1,` と `2]` の間に置いた `%%{init: {}}%%` を読み飛ばし `MMD_OK`。リスト内でも設定ディレクティブは `MMD_UNSUPPORTED`。共通メタデータ経由で `title Too many words` を受理し、XY のタイトルを一語または二重引用文字列に制限していない |
| P2 | 文字列上限が項目ごとに不統一。Gantt は4,097バイトの DATE を受理し、64バイトの参照IDは `MMD_LIMIT` でなく未定義IDの `MMD_SYNTAX`。XY の4,096バイトの引用点ラベルは引用符込みで数えるため `MMD_LIMIT`。Pie の4,096バイトの引用タイトルも共通処理で同じ制限を受ける |
| P3 | `mermaid_chart_common.c` の閉じ忘れた `accDescr {` の診断は開き括弧から EOF の範囲を返す。設計は EOF のゼロ幅範囲。共通引用解除はシングルクォートも剥がすため、Pie の非引用タイトル `title 'A'` が `A` になる |

## 設計適合の再レビュー（2026-12-24）

MinGW GCC 16.2.0 の厳格ビルドと単体テストが通過。Gantt 10件、Pie 2件、XY 8件を受理し、既存238ブロックの viewer 出力は `73827ca` と一致。確保失敗71箇所で `MMD_NO_MEMORY`、出力 NULL、範囲 `{0,0}`、割り当ての残りと二重解放がないことを確認した。十進変換は解放前に終端を検査し、`30d` は DURATION の30日になる。前回の `click : 1d`、符号付き裸の日時、オーバーフローする終了期間、XY のリスト中ディレクティブ、Pie の引用タイトルと XY の引用点ラベルの4,096バイト、`accDescr` 閉じ忘れの EOF 範囲を再確認した。Linux とサニタイザーは未実施。

| 優先度・箇所 | 理由と再現結果 | 修正後の受入条件 |
| --- | --- | --- |
| P2 `mermaid_gantt.c:141` と `mermaid_chart_common.c:274` | Gantt の値に Pie／XY 用の区切りを適用する。`axisFormat %Y %%` は `%Y` に切り詰められ、`title A; B` は `B` を別のタスクとして読んで失敗する | `gantt` 本文で `axisFormat %Y %%`、`title A; B`、`A : 1d` を併用して `MMD_OK`。値と範囲はそれぞれ `%Y %%` と `A; B` の全体。行頭の `%%` コメントは従来どおり読み飛ばす |
| P2 `mermaid_gantt.c:232`・`:324` | 開始の非参照式にも期間変換を試すため、`A : -1d, 2d` が失敗する。期間候補の検出は末尾ドットも許し、`A : 1.d` も変換エラーになる | `A : -1d, 2d` は開始 DATE `-1d` と終了 DURATION 2日。終了の `1.d` は十進数の完全一致に該当しないため DATE。終了の `-1d` と、十進数として有効な字句で値がオーバーフローする期間は `MMD_SYNTAX` |
| P2 `mermaid_gantt.c:265`・`:293`・`:320`・`:331` | 文字列上限は DATE にだけ適用される。4,096個のゼロに `d` を足した DURATION と、4,096バイトを超える AFTER 式を `MMD_OK` で返す | DATE、DURATION、AFTER、UNTIL の `text` は4,096バイトを受理し、4,097バイトは `MMD_LIMIT`。診断は超過した式全体を指し、`out` は NULL |
| P2 `mermaid_xy.c:60` | バックスラッシュの分岐が次の1バイトを無条件に飛ばし、LF の直前に `\` を置くと引用点ラベルが複数行でも成功する | 点ラベル・カテゴリー・軸名・系列名の引用内は LF／CRLF／CR のいずれも `MMD_SYNTAX`。直前の `\` でも同じ。単一行の `\"` と `\\` は引き続き解除し、それ以外のバックスラッシュを保持する |
| P2 `mermaid_xy.c:361`・`:380` | タイトルの検査がメタデータをまとめて処理した後で最後の値にしか適用されず、文内区切りの検査も空白だけ。`title Too many words` を直後の `title Valid` が隠し、`title a,b` と `title a-->b` も成功する | タイトル各文を登録前に検証し、最初の不正なタイトルで `MMD_SYNTAX`。非引用はXYのテキスト字句を1個。`title "a,b"` は受理し、有効なタイトルを2回記述した場合は最後の本文と範囲を返す |
| P2 `mermaid_xy.c:186` | カテゴリー上限を解析前に判定しており、2,049件目が `last` でも範囲がゼロ幅 | 2,048件は `MMD_OK`。2,049件目で `MMD_LIMIT`。範囲は `last` 全体、引用トークンでは引用符を含み、出力は NULL |

## 6件の修正確認（2026-12-25）

Gantt の `axisFormat %Y %%` と `title A; B` は値全体を保持する。`A : -1d, 2d` の開始は DATE、終了は DURATION になり、終了の `1.d` は DATE、`-1d` と表現範囲外の期間は `MMD_SYNTAX`。DATE・DURATION・AFTER・UNTIL は4,096バイトを受理し、4,097バイトで式全体を指す `MMD_LIMIT`。XY の点ラベル・カテゴリー・軸名・系列名では、バックスラッシュの直後に LF／CRLF／CR を置いた12ケースを拒否した。不正なタイトルの後に有効なタイトルを置いても失敗し、`title a,b` と `title a-->b` も拒否する。2,048カテゴリーは成功し、2,049件目では引用符を含むトークン全体を指す `MMD_LIMIT`。

MinGW GCC 16.2.0 の厳格ビルドと単体テストが通過。新規20ブロックは全件 `MMD_OK`、既存238ブロックの viewer 出力は `73827ca` と一致。確保失敗71箇所で `MMD_NO_MEMORY`、出力 NULL、診断範囲 `{0,0}` を確認し、未解放の割り当てと二重解放は検出されなかった。Linux とサニタイザーの検証は未実施。

| 優先度・箇所 | 理由と再現結果 | 修正後の受入条件 |
| --- | --- | --- |
| P2 `mermaid_gantt.c:11`・`:42` | 期間候補は符号付き十進数を認識するが、数値変換前の走査では `-` を扱わないため `A : -0d` を拒否する。設計では符号を許可し、値をゼロ以上とする | `0d`、`+0d`、`-0d` はいずれも `MMD_OK`、DURATION、値0、単位DAY。`-1d` は `MMD_SYNTAX` と NULL 出力 |
| P2 `mermaid_gantt.c:11`・`:42` | 変換に渡す数値範囲の先頭から `+` を外すため、`A : +` に9を310個続けて `d` を付けた入力の診断が `+` の次から始まる | 正符号付きオーバーフローは `MMD_SYNTAX` と NULL 出力。数値の診断範囲は `+` を含む。通常の `+1d` の値・単位とソース範囲は保持する |

## 符号付き期間の修正確認（2026-12-25）

API から `0d`、`+0d`、`-0d` が DURATION・値0・単位DAY を返し、`+1d` が値1と原文の範囲を保持することを確認した。`-1d` と正符号付きでオーバーフローする期間は `MMD_SYNTAX`、出力 NULL。後者の診断範囲 `[10,321)` は `+` と数字310桁を含む。

MinGW の厳格ビルド、単体テスト、上記6ケースと前回の境界22ケース、新規20ブロックが通過。既存238ブロックの viewer 出力は `73827ca` と一致。確保失敗71箇所で `MMD_NO_MEMORY`、出力 NULL、診断範囲 `{0,0}` を確認し、リーク・二重解放は検出されなかった。Linux とサニタイザーは未実施。
