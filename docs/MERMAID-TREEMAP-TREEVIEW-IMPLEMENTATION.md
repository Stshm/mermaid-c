# mermaid-c の Treemap・TreeView 設計と実装指示

## Agent handoff

Status: active
Objective: `mmd_parse_diagram` で Treemap と TreeView を解析し、型付き階層モデルと元入力上の診断を返す。
Completed: 第8.7節の修正を公開 API の6ケースで確認。MinGW の厳格ビルド、単体・確保失敗テスト、viewer 全355件の比較が通過した。
Next: Linux 環境で README のビルド・サニタイザー手順を実行し、§6 に照らして検証記録を追加する。
Decisions: Treemap は既存の図種値を再利用する。TreeView は図種を末尾追加する。両図種で入力順のノード配列と元入力のバイト範囲を返す。
Blockers: Windows の再確認では追加指摘なし。Linux 実行環境がなく、§6 の Linux 検証が未実施。
References: `mermaid_parser.h`、`mermaid_parser.c`、`tests/treemap_treeview.md`、`verify_viewer_snapshots.cjs`、`README.md`
Updated: 2026-12-30

## 1. 対象と互換性

`mmd_parse_diagram` に `treemap`／`treemap-beta` と `treeView`／`treeView-beta` を追加する。正規名と別名は同じ図種を返す。キーワードは大文字小文字を区別し、後ろは水平空白、行末、入力末尾、または `%%` コメントに限る。ヘッダー行の残りに本文を置いた場合は `MMD_SYNTAX` とする。接頭辞の一致だけで図種を選ばない。

受け入れ対象は §3・§4 の記法と `tests/treemap_treeview.md` の Treemap 8件、TreeView 13件とする。公開ドキュメントに加え、Treemap のカンマ区切りと単引用符は旧文法を参照した。字句・構造の境界で本書が明示した扱いは C パーサーの初回実装の契約とする。[Mermaid Treemap](https://mermaid.js.org/syntax/treemap) · [Mermaid TreeView](https://mermaid.js.org/syntax/treeView) · [Treemap の Langium 文法](https://raw.githubusercontent.com/mermaid-js/mermaid/develop/packages/parser/src/language/treemap/treemap.langium)

パーサーは構造と原文を返す。面積と重みの集計、座標、描画、CSS 評価、YAML 解釈、アイコンの解決・取得は利用側の責務とする。viewer は解析結果のテキスト検査に使う。

## 2. 公開 API と共通処理

| 対象 | 実装契約 |
| --- | --- |
| 図種 | `MMD_DIAGRAM_TREEMAP` を再利用する。`MMD_DIAGRAM_TREEVIEW` を `MMD_DIAGRAM_USECASE` の直後に追加し、既存値を維持する。 |
| アクセサー | `const MmdTreemap *mmd_diagram_treemap(const MmdDiagram *)` と `const MmdTreeView *mmd_diagram_treeview(const MmdDiagram *)` を公開する。NULL、別図種では NULL を返す。 |
| 図モデル | 両モデルに `MmdChartMeta meta` と、型付きの読み取り専用ノード配列 `nodes`、`size_t node_count` を持たせる。Treemap にはさらに §3 のクラス定義配列を持たせる。 |
| ノード共通 | `label`、`parent`、`depth`、`span`、`label_span`、`class_name`、`class_span`。配列は出現順。根は深さ0、親は `MMD_TREE_NO_PARENT`（`(size_t)-1`）。子の親は必ず自分より小さい添字で、深さは親に1を足す。複数根と重複ラベルを保持する。 |
| Treemap ノード | `MmdTreemapNode` に section／leaf の種別、`double value`、`value_span` を持たせる。section の値は0、値の有無は種別で判別する。 |
| TreeView ノード | `MmdTreeViewNode` に `is_directory`、`icon_kind`（省略／非表示／参照）、`icon_name`、`icon_span`、`description`、`description_span` を持たせる。アイコン参照時だけ `icon_name` を設定する。 |
| 所有権 | 成功時のモデル、配列、文字列は `MmdDiagram` が所有し、`mmd_diagram_free` で解放する。呼び出し側は入力メモリを直後に解放できる。失敗時は `*out == NULL`。 |

- `MmdSpan` は元入力の UTF-8 バイトオフセットによる半開区間。BOM、CRLF、罫線を含む元入力を基準にする。ノードの `span` はラベル開始から末尾の構文要素までとし、先頭のインデント／罫線、行末コメントと行終端を除く。`label_span` は引用符とディレクトリ標識を含む元トークン範囲。クラス・説明の範囲は内容、アイコンは `icon(...)` 全体、値は元の数値語彙とする。省略可能な文字列は NULL、省略時の範囲は `{0, 0}`。
- `mmd_parse_diagram` の入力検証、BOM 処理、frontmatter 取得を使い、元バッファ全体とヘッダー位置を図種パーサーへ渡す。frontmatter は既存図種と同じ原文・範囲を一度だけ所有権移譲する。ヘッダー範囲は別名を含め実際のキーワード部分とする。
- 改行は LF と CRLF を扱い、末尾改行なしを許す。空行と `%%` コメントは階層を変えない。行コメントは引用符や `icon(...)` の外で認識する。既存の設定ディレクティブ `%%{...}%%` の扱いは `MMD_UNSUPPORTED` とする。
- 両図種で `title <本文>`、`accTitle: <本文>`、`accDescr: <本文>`、`accDescr { ... }` を `MmdChartMeta` に格納する。既存チャートの正規化・重複処理を確認し、共有コードの既存呼び出しに影響しない形で再利用する。TreeView でキーワードをラベルに使う場合は引用できる。メタデータ行は階層を変えない。
- インデント形式は最初のノードの列を根の基準にする。水平スペースは1列、タブは次の4列境界まで進める。列が増えれば直前のノードの子、同列なら兄弟、減ればスタック上の既存列まで戻る。未知の列への戻りは `MMD_SYNTAX`。深さは列差で直接割らず、ノード構造から決める。クラス定義・メタデータ・コメントはスタックの更新対象から外す。根を含め最大 `MMD_MAX_NESTING_DEPTH` 段とし、上限を超えるノードで `MMD_LIMIT`。各図種のノード上限は4096、Treemap のクラス定義上限は1024とし、公開定数で示す。入力長上限は `MMD_MAX_INPUT_BYTES`。
- パースは行走査と有界スタックで行う。配列は上限内で段階的に拡張し、サイズ計算と確保結果を確認する。範囲取得に入力の NUL 終端を要求しない。各行で所有物を確保する場合、コミット前に失敗しても途中の値を解放できるようにする。公開ラッパーの最終確保失敗も `MMD_NO_MEMORY` とし、モデルと移譲済み frontmatter を解放する。

## 3. Treemap

1. section 行は引用ラベルと任意の `:::class` を受理する。leaf 行は引用ラベル、区切り `:` または `,`、重み、任意の `:::class` を受理する。単・二重引用符を許し、両端は同じ引用符を要求する。対応する引用符とバックスラッシュのエスケープだけをデコードし、他のバックスラッシュは保持する。引用ラベルは空を許す。閉じ忘れや後続の余剰トークンは構文エラーとする。
2. 重みは非負の有限十進数とする。整数、小数、先頭の `.` を許し、桁区切りは整数部でカンマまたはアンダースコアのどちらか一方を使った3桁単位を許す。`0` は有効。符号、指数、末尾の小数点、混在した桁区切り、NaN、Inf、範囲外変換を構文エラーとする。ロケール非依存で全トークンを検証し、数値変換には既存の `mmd_chart_parse_decimal` を使える範囲で再利用する。元の重み表記は `value_span` で参照できる。
3. section の子として section と leaf を許す。空 section と根の leaf は有効。leaf の子は構文エラーとする。集計値をモデルに書き込まない。
4. `classDef <name> <style>` は末尾セミコロンを任意とし、`MmdTreemapClassDef` に `name`、`style_text` と文全体・名前・スタイルの各範囲を記録する。スタイル文字列は前後の水平空白と文末セミコロンを除いて保持する。名前は `[A-Za-z_][A-Za-z0-9_-]*`、スタイルは非空。宣言順と重複宣言を保持する。node のクラス参照には同じ名前規則を用い、定義の前方参照および未定義名を受理する。

## 4. TreeView

### ラベルと階層

- 裸ラベルと単・二重引用ラベルを受理する。裸ラベルの前後の水平空白を除き、内部の連続空白・UTF-8・絵文字を保存する。空ラベルは構文エラーとする。引用符のエスケープは §3 と共通とする。末尾 `/` はディレクトリ標識とし、引用ラベルでは引用符の内側または直後に置ける。標識を除いた表示文字列を `label` に保存し、標識だけのラベルは構文エラーとする。
- 親子関係と `is_directory` は独立させる。末尾 `/` のないノードにも子を許す。これにより既存サンプルの引用ラベルだけの階層を表現できる。
- 罫線形式は有効な枝マーカーで検出する。行頭の共通水平空白を除いた後、枝より前は `│   `、`┃   `、または4列の空白からなる祖先欄とする。枝は `├──`、`└──`、`┣━━`、`┗━━`。枝の直後には水平空白とラベルを要求する。タブは共通の列規則で扱い、各罫線グリフは1列と数える。祖先欄の数を深さとし、先行する深さ一段上のノードを親にする。罫線の縦棒と終端枝の見た目は親決定に使わない。
- 罫線形式では先頭に同じ基準列の枝なしルートを1行置ける。その場合、枝付き行の深さを一段加える。最初の枝付きノードは祖先欄0を要求し、深さの飛び、親の欠落、壊れた罫線欄、ほかの枝なしノードとの混在は `MMD_SYNTAX`。検出時は引用ラベル内の罫線を無視する。元の行バッファの位置を追跡し、変換後テキストへ範囲を付け直す方式は避ける。

### 注釈

- `:::class`、`icon(name)`、`## 説明` は各1回まで、順序自由とする。クラス名は §3 と同じ規則を使う。裸ラベルの注釈開始は行中の水平空白で区切ったマーカーで認識し、引用ラベル直後では隣接したマーカーも認識する。引用ラベルの内部はそのまま保持する。
- `icon(name)` では `name` と `pack:name` を保持できる。各部分は ASCII の英数字、ハイフン、アンダースコアで構成し、コロンの前後は非空とする。引数の前後の水平空白は除く。`icon()` と `icon(none)` は明示的な非表示、未指定は省略として区別する。括弧欠落、余剰引数、重複注釈は構文エラーとする。
- `##` の本文は次の空白区切りの注釈または行コメントまで。前後の水平空白を除き、内部の文字列を保持する。注釈のように見える文字列を本文に含めたい場合は、そのトークンの認識境界を避ける。空説明は構文エラーとする。
- TreeView の `:::highlight` も任意のクラス名と同様に保持する。

## 5. 実装順序と変更箇所

1. 開始時のコミットと作業ツリーの差分を記録する。本書作成時の HEAD は `04506c3629d07802f655f8318d00d0893297bd46`。既存の変更と未追跡ファイルがあり、`tests/treemap_treeview.md` は未追跡だった。サンプルを上書きせず受け入れ用として取り込む。既存 fixture を持つ作業ツリーとコミットに差がある場合、同一入力のベースライン viewer と実装後 viewer で比較し、その差を記録する。
2. `mermaid_parser.h` と `mermaid_parser.c` に型、アクセサー、private payload、dispatch、解放分岐を揃える。Treemap の旧未対応分岐を外し、`quadrantChart` の既存挙動を維持する。フローチャート専用の `mmd_parse` では4ヘッダーを `MMD_UNSUPPORTED` に揃える。既存のヘッダー判定に別名の接尾辞を受け入れる挙動がある場合は、新ヘッダー専用の境界確認を使い、他図種への影響を避ける。
3. `mermaid_treemap.c` と `mermaid_treeview.c` に図種別パース／解放を実装する。共通処理は内部ヘッダー `mermaid_tree_common.h` と実装 `mermaid_tree_common.c` に置き、行走査、階層スタック、引用ラベルなどを必要な範囲で共有する。メタデータと数値変換は `mermaid_chart_common.*` の既存処理を優先する。
4. `viewer.c` に2図種の dispatch を追加し、`viewer_trees.c` からノードの順序・親・深さ・種別・注釈・バイト範囲、Treemap の重み・クラス定義、両図種のメタデータを出力する。文字列の改行・エスケープを既存の比較方式と整合させる。viewer の数値表示はロケールに依存させない。
5. `test_mermaid_parser.c` と `test_mmd_alloc.c` を更新する。従来 Treemap のヘッダー単体に期待していた `MMD_UNSUPPORTED` は、汎用 API ではノードなしの `MMD_SYNTAX` へ更新する。フローチャート専用 API の既存期待値は維持する。viewer の fixtures、`verify_viewer_snapshots.cjs`、README の厳格ビルド・確保失敗・Linux sanitizer 用ソース一覧を更新する。既存の比較用スナップショットは回帰を検出する基準として扱う。

## 6. 完了条件

- [ ] 4ヘッダーすべてを `mmd_parse_diagram` で解析できる。正規名・別名で同じ図種と構造を返し、ヘッダー範囲のスライスはそれぞれの実入力に一致する。両アクセサーの NULL／別図種、類似キーワード、末尾余剰、`mmd_parse` の4ヘッダー未対応も単体テストで検証した。
- [ ] `tests/treemap_treeview.md` の8件／13件が全件 `OK`。新規21件の viewer スナップショットをレビューし、別名、重複ラベル、変則インデント、軽罫線・重罫線、枝なしルート、空白だけの祖先欄、注釈順、ディレクトリと子の独立性、frontmatter の内容を単体テストまたはスナップショットで確認した。値0、整数・小数、桁区切り、leaf と section、クラス前方参照、`icon()` と `icon(none)` と未指定の区別も確認した。
- [ ] 空本文、壊れた引用・数値・罫線、未知の列への戻り、深さ飛び、leaf の子、重複・空注釈、閉じないメタデータで `MMD_SYNTAX`、既存規約の設定ディレクティブで `MMD_UNSUPPORTED` を返す。BOM・CRLF・終端改行なし・日本語・絵文字を組み合わせ、診断と公開範囲のバイト値を元入力から厳密に照合した。不正 UTF-8 の結果は既存入力検証と一致する。
- [ ] 両図種の深さ・ノード数および Treemap のクラス定義数の上限ちょうどと上限超過、共通入力長の上限超過を検証した。確保失敗ハーネスで、frontmatter、配列拡張、ラベル、定義、注釈、ラッパーを通る成功入力と途中で失敗する入力を両図種で走査した。確保失敗時に `MMD_NO_MEMORY`、失敗時に `*out == NULL`、解放後に残存確保0を確認した。入力を破棄しても成功モデルを読めることを確認した。
- [ ] 比較スクリプトの自己テスト、既存334件（258＋54＋22）と新規21件の比較が終了コード0。通常の比較実行で各グループの件数と出力を照合した。既存334件は現行スクリプトの改行・見出しパス正規化後に既存基準に一致する。作業開始時点で差があった場合は手順1の同一入力比較も残し、今回の変更による差がないことを示した。
- [ ] Windows MinGW と Linux GCC の C11 厳格ビルド、単体・確保失敗テスト、通常版 viewer 比較が成功した。Linux で ASan／UBSan とリーク検査を有効にした単体テストと viewer も実行し、診断0と通常版との出力一致を確認した。README に再現コマンドを載せ、実行環境・基準コミット・コマンド・結果を本書の検証記録と Agent handoff に記入した。

## 7. 停止条件

- 既存334件の比較差分が今回の変更で生じ、原因を切り分けられない場合は完了扱いを保留する。再現入力、基準と実際の出力、差が始まる箇所を記録する。基準更新で差を吸収しない。
- 代表サンプルが本書の記法契約と両立しない場合、上流の受理結果と C モデルへの影響を具体例で記録し、判断が要る箇所を引き渡す。独立した工程は継続する。
- 必須の環境・ツールが利用できない場合は、代替環境で実行できる確認まで進め、未実行の完了条件と具体的な不足を残す。

## 8. 実装レビュー（2026-12-30）

**判定は修正後に再レビュー。** 実装とテストを修正し、§6 の完了条件を再検証する。

### 8.1 確認できた検証

- MinGW GCC 16.2.0 で C11 厳格ビルド、リポジトリ既存の単体・確保失敗テスト、比較スクリプトの自己テストが成功した。viewer の厳格ビルドには新規ソースを含めた。
- 既存334件の viewer 出力は保存済み基準と一致した。内訳は既存258件、Class／ER 54件、Use Case 22件。新規21件の比較は終了コード1だった。詳細は指摘5を参照。
- Linux の通常ビルド・テスト、および ASan／UBSan・リーク検査付きの単体テストと viewer は、このレビュー環境では未実施。

### 8.2 指摘事項

#### 1. P1 — Treemap の数値変換が解放済みメモリを参照し、桁区切り付きの値を欠落させる

`strtod` の変換終端を `ep` に受けた後、一時バッファを解放してから `*ep` を参照している。解放後の参照は未定義動作で、同じサンプルに対して単体テストと viewer で結果が分かれた。新規 viewer 比較では Treemap の第1〜6ブロックが `SYNTAX` になった。[mermaid_tree_common.c の数値変換](../mermaid_tree_common.c#L432)

また、`"amount": 1,234.5` では、桁区切りを読む前に決めた整数部の終端を使って変換用バッファを作るため、`234` が落ちる。変換結果と終端は解放前に検査し、桁区切り文字だけを取り除いて全桁を変換する。整数、小数、カンマとアンダースコアそれぞれの桁区切りについて、受理状態と数値の両方をテストする。元の表記は `value_span` から参照できるようにする。[mermaid_tree_common.c の桁区切り処理](../mermaid_tree_common.c#L407)

#### 2. P1 — TreeView の罫線入力で親子関係が失われる

罫線形式の事前判定が `cb < ce` を要求している。`mmd_tree_skip_line_comment` は通常のノード行で `ce` に `cb` と同じ値を返すため、枝付きノードが罫線判定に進まない。サンプル第9〜11ブロックでは `OK` が返る一方、枝記号がラベルに残り、全ノードが根（深さ0）になった。例えば第9ブロックの `index.ts` と `utils.ts` は `src` の子として返す必要がある。[mermaid_treeview.c の形式判定](../mermaid_treeview.c#L78) · [コメント判定](../mermaid_tree_common.c#L138)

単体テストでは `OK` に加え、ラベルから罫線が除かれること、親添字、深さ、元入力上のラベル範囲を照合する。軽罫線・重罫線、空白だけの祖先欄、罫線幅、枝なしルート、壊れた罫線欄を検証する。事前判定で診断を残さず、成功時に診断が空であることも確認する。[mermaid_tree_common.c の罫線解析](../mermaid_tree_common.c#L624)

#### 3. P1 — Treemap のエラー経路でメタデータがリークする

メタデータ取得後にエラーになる経路で、`MmdChartMeta` の所有文字列を解放せずに `tm` を解放している。追加の確保追跡テストでは、次の3入力で `MMD_SYNTAX` の後に残存確保が各1件あった。各例の `\n` は改行を表す。[mermaid_treemap.c のメタデータ取得と失敗時処理](../mermaid_treemap.c#L130)

- `treemap\ntitle Sample\nInvalid\n`。タイトル取得後に不正なノード行が続く。
- `treemap\ntitle Sample\n`。タイトル取得後にノードがない。
- `treemap\ntitle Sample\naccDescr { unclosed\n`。取得済みのタイトルの後でメタデータ解析が失敗する。

すべての失敗経路で確保済みメタデータを解放し、各入力で `*out == NULL` と残存確保0を確認する。同じ入力を確保失敗ハーネスにも追加する。

#### 4. P2 — ヘッダー・本文・入力範囲の扱いが契約を満たしていない

- `treemap garbage\n"node"\n` と `treeView-other\nnode\n` が `OK` になる。後続文字を緩く許す既存の図種判定と、ヘッダー行全体を読み飛ばす処理が原因。新ヘッダーの境界を §§1–2 に合わせ、`treemap garbage` は `MMD_SYNTAX`、`treeView-other` は TreeView として選択されないことを確認する。[図種判定](../mermaid_parser.c#L3184) · [Treemap のヘッダー処理](../mermaid_treemap.c#L122) · [TreeView のヘッダー処理](../mermaid_treeview.c#L48)
- 本文中の `%%{init: {}}%%` がコメントとして読み飛ばされる。`treemap\n"node"\n%%{init: {}}%%\n` と `treeView\nnode\n%%{init: {}}%%\n` で `OK` を確認した。両図種で `MMD_UNSUPPORTED` を返す。本文中のメタデータ行も正しく取り込み、階層を変えないことを確認する。[空行・コメント処理](../mermaid_tree_common.c#L655) · [Treemap の本文ループ](../mermaid_treemap.c#L137) · [TreeView の本文ループ](../mermaid_treeview.c#L95)
- Treemap で親添字を解決した後、値付きの葉を親として拒否する検査がない。数値変換を修正したうえで、`treemap\n"leaf": 1\n  "child"\n` に対して子の行を指す `MMD_SYNTAX` を確認する。[Treemap の親解決](../mermaid_treemap.c#L100)
- `treemap %% comment` で `header_span` がコメントまで含む。クラス名の範囲に `:::` も含まれ、クラス付きの葉の `span.end` は数値末尾で止まる。ヘッダーはキーワード、`class_span` は名前、ノード全体は最後の構文要素までになるよう修正し、元入力のスライスで照合する。[ヘッダー範囲](../mermaid_treemap.c#L129) · [クラス名の範囲](../mermaid_tree_common.c#L225) · [ノード範囲](../mermaid_treemap.c#L108)

#### 5. P2 — 新規 viewer スナップショットと README の再現手順が受け入れ条件を満たしていない

- 新規21件の比較は終了コード1。第1〜6ブロックは実際・期待ともに `SYNTAX` で、期待値自体が全件 `OK` の条件に反する。最初の比較差分は第7ブロックの `Supplies` で、実際は `parent=1 depth=2`、期待は `parent=2 depth=3`。第9〜11ブロックの罫線解析も指摘2の結果を反映している。実装を修正した後、入力と出力を照合して全21件の期待値を見直し、通常の比較実行で終了コード0を確認する。[新規期待出力](../tests/expected_viewer_treemap_treeview.txt) · [比較スクリプト](../verify_viewer_snapshots.cjs#L146)
- README 記載の viewer ビルドコマンドを MinGW で実行すると、`mmd_treemap_parse`、`mmd_treeview_parse`、各解放関数、`show_treemap`、`show_treeview` の未解決参照でリンクに失敗する。`-I.` と `mermaid_tree_common.c`、`mermaid_treemap.c`、`mermaid_treeview.c`、`viewer_trees.c` を含む再現コマンドに更新する。§6 が求める Linux sanitizer 付き viewer の再現コマンドと検証記録も揃える。[README の viewer ビルド手順](../README.md#L18)


### 8.3 修正後の再レビュー（2026-12-30）

**判定は修正継続。** MinGW で README の C11 厳格ビルドを再現し、単体テスト、確保失敗テスト、比較スクリプトの自己テスト、既存334件と新規21件の通常比較が通過した。第1〜6ブロックはすべて `OK`、第7ブロックの `Supplies` は `parent=1 depth=2`、第9ブロックの `index.ts` は `src` の子になった。指摘3のメタデータエラー3例は確保失敗テストに追加され、同テストが通過した。§8.2 の指摘5の Windows 側は解消。Linux GCC・ASan／UBSan・リーク検査は未実施。

#### 残件1 — P1 — 空白だけの祖先欄で TreeView の階層が崩れる（指摘2）

`treeView\n└── src/\n    └── main.c` で `main.c` が `parent=none depth=0` になる。期待値は `parent=0 depth=1`。タブ1個の祖先欄でも再現した。罫線パーサーが行頭の水平空白をすべて飛ばすため、共通の基準列と空白だけの祖先欄を区別できない。`│` の後ろに4空白がある壊れた欄も受理し、枝の直後に空白のない `├──src/` だけの入力は裸ラベルとして受理する。枝なしルートと最初の枝の基準列不一致も受理される。基準列を決めてから祖先欄の幅を検証し、壊れた罫線は該当位置を指す `MMD_SYNTAX` にする。深さ飛びの `MMD_SYNTAX` にも診断を付ける。[罫線の欄処理](../mermaid_tree_common.c#L621) · [形式判定と親解決](../mermaid_treeview.c#L78)

#### 残件2 — P2 — Treemap の小数が呼び出し側のロケールに依存する（指摘1）

カンマ区切りの `1,234.5` とアンダースコア区切りの `1_234` は既定ロケールの単体テストで通過し、解放済みメモリへのアクセスも解消した。追加の C テストで `setlocale(LC_NUMERIC, "German_Germany.1252")` を設定すると、小数点がカンマになり、`treemap\n"amount": 1,234.5\n` は `MMD_SYNTAX` になる。§3 の契約では両ロケールで同じ `1234.5` を返す。変換は呼び出し側のロケールを変更せず、既存の `mmd_chart_parse_decimal` などのロケール対応処理を利用する。[数値変換](../mermaid_tree_common.c#L439)

#### 残件3 — P2 — コメント付きヘッダーを受理しない（指摘4）

`treemap-beta %% comment\n"leaf": 1` と `treeView%% comment\nfile` で `MMD_SYNTAX`（`missing flowchart header`）を確認した。コメントのない4ヘッダーは図種を選択でき、既存の修正テストで `treemap garbage` と `treeView-other` は拒否される。正規名・別名それぞれで `%%` をヘッダー行末コメントとして受理し、`header_span` が図種キーワードだけを指すことをテストする。[ヘッダー判定](../mermaid_parser.c#L2810)

#### 残件4 — P2 — 本文途中のメタデータが処理されない（指摘4）

`treemap\n"root"\n  title Late\n  "item": 2` は `MMD_SYNTAX`。`treeView\nroot/\n    title Late\n    main.c` は `OK` になるが `meta.title` が空で、`title Late` が子ノードになる。罫線形式に挟んだ `title Late` は `mixed border root` になる。メタデータ解析が最初のノードより前だけで呼ばれるため、本文ループでも `title`、`accTitle`、`accDescr` を扱い、罫線・インデントの親子状態はメタデータ行で更新しない。独立した行の設定ディレクティブ、値付きの葉の子、クラス付きの葉の範囲に関する前回の修正テストは通過した。[Treemap の本文ループ](../mermaid_treemap.c#L138) · [TreeView の本文ループ](../mermaid_treeview.c#L93)

### 8.4 再レビュー4件対応の確認（2026-12-30）

MinGW GCC 16.2.0 で README の C11 厳格ビルド、単体テスト、確保失敗テスト、比較スクリプトの自己テスト、viewer 全355件（既存334件＋新規21件）の比較が終了コード0。新規21件は全件 `OK`。Linux GCC・ASan／UBSan・リーク検査は未実施。

- §8.3 残件1は部分解消。基準列0の罫線では、空白4列または先頭タブによる祖先欄で `main.c` が `parent=0 depth=1` になった。壊れた欄、枝直後の空白不足、深さ飛びは診断付きの `MMD_SYNTAX`。共通の基準列は下記の指摘1が残る。
- §8.3 残件2のロケール依存は解消。MinGW で `LC_NUMERIC=German_Germany.1252`（小数点はカンマ）に設定し、`1,234.5` が `1234.5` として解析されることを確認した。数値範囲の別の問題は下記の指摘3を参照。
- §8.3 残件3は解消。正規名と別名の4ヘッダーでコメント付き入力を受理し、`header_span` の終端は順に `treemap` が7、`treemap-beta` が12、`treeView` が8、`treeView-beta` が13。コメントは範囲外。
- §8.3 残件4のメタデータ取り込みは解消。Treemap、インデント形式と罫線形式の TreeView のすべてで、本文途中の `title Late` を `meta.title` に格納し、サンプルの親子関係を維持した。メタデータに似たファイル名で回帰があるため、下記の指摘2を参照。

#### 1. P1 — TreeView の罫線で共通の基準列を扱えない

罫線パーサーは行の先頭から空白をすべて祖先欄として数え、枝なしルートと最初の枝の列も照合しない。次の3例を公開 API で確認した。例中の `\n` は改行を表す。[罫線解析](../mermaid_tree_common.c#L639) · [ルート判定](../mermaid_treeview.c#L99)

| 入力 | 実際 | §4 の期待値 |
| --- | --- | --- |
| `treeView\n  root/\n  └── main.c` | `MMD_SYNTAX` | `OK`、`main.c` は `parent=0 depth=1` |
| `treeView\n    └── src/\n        └── main.c` | `MMD_SYNTAX` | `OK`、`main.c` は `parent=0 depth=1` |
| `treeView\n  root/\n└── main.c` | `OK` | 基準列不一致の `MMD_SYNTAX` |

最初のノードを基準にし、以降は基準列より後ろだけを祖先欄として扱う。区切り幅のテストと併せて上記3例を検証する。

#### 2. P1 — メタデータに似た TreeView のファイル名が根になる

`treeView\nroot/\n  accTitle.txt` は `OK` だが、`accTitle.txt` が根（`parent=MMD_TREE_NO_PARENT`、`depth=0`）になる。本来は `root` の子（`parent=0`、`depth=1`）。事前判定は `accTitle` の後の `.` を許し、共通メタデータ処理は行頭空白を進めたあとこのファイル名をメタデータとして消費しない。ヘルパーが元の行頭を復元しないため、次のノード解析が列0から始まる。メタデータ構文を消費したかどうかで位置を管理し、非該当の行では行頭を復元する。[メタデータ判定](../mermaid_tree_common.c#L681) · [インデント解析](../mermaid_treeview.c#L117)

#### 3. P2 — Treemap の表現範囲外の正の重みが0として通る

`treemap` の重みを `0.` に続く350個の `0` と最後の `1` にすると、`MMD_OK` で値 `0` が返る。手動変換の係数が途中で0になり、非ゼロの入力が0になった場合を確認していない。§3 の範囲外変換として `MMD_SYNTAX` にする。値が本当に0の入力は引き続き受理し、両方を検証する。[小数の変換](../mermaid_tree_common.c#L444)

### 8.5 第8.4節の修正確認（2026-12-30）

MinGW GCC 16.2.0 で README の C11 厳格ビルド、単体テスト、既存の確保失敗テスト、比較スクリプト自己テスト、viewer 全355件（既存334件＋新規21件）の比較が通過した。Linux GCC・ASan／UBSan・リーク検査は未実施。

第8.4節の再現入力では、空白で基準列を揃えた罫線が `parent=0 depth=1` になり、枝が基準列より左にある例は `MMD_SYNTAX` になった。`root/` の下の `accTitle.txt` は `parent=0 depth=1`。小数点以下350個のゼロに `1` が続く重みは `MMD_SYNTAX`、`0.0000` は値0で `OK` になった。関連する追加ケースに次の残件がある。

#### 1. P1 — 本文途中のメタデータ処理が確保失敗と構文エラーを隠す

`mmd_tree_parse_meta_line_if_present` が共通メタデータ処理から返るエラーを一律に `MMD_OK` に置き換え、元の行を再解釈させている。既存の確保失敗ハーネスに次の2ケースを追加すると、確保失敗位置 `f=5` で、どちらも期待の `MMD_NO_MEMORY` を返さなかった。例中の `\n` は改行を表す。[メタデータ処理](../mermaid_tree_common.c#L716)

- `treeView\nroot/\n  title Late\n  file\n` は `MMD_OK`。
- `treemap\n'root'\n  title Late\n  'leaf': 1\n` は `MMD_SYNTAX`。
- `treeView\nroot/\n  accDescr { unclosed\n` は、確保を失敗させなくても `MMD_OK` で `accDescr { unclosed` という子ノードを返す。§6 の期待は `MMD_SYNTAX`。

メタデータに似た裸ラベルと、メタデータ構文の開始を判別してから解析し、開始後の `MMD_NO_MEMORY` や `MMD_SYNTAX` はそのまま返す。確保失敗時の `*out == NULL` と残存確保0、構文エラー時の診断範囲も検証する。

#### 2. P2 — TreeView の罫線の基準列をバイト数で比較している

次の2例はいずれもルートと枝が列4に揃っており、§4 のタブ展開では `main.c` は `parent=0 depth=1` になる。実際はどちらも `MMD_SYNTAX` だった。基準列を画面上の列として比較し、その列に達する元入力のバイト位置を行ごとに求める。`\t` はタブを表す。[基準列の計算](../mermaid_treeview.c#L79) · [枝の開始位置](../mermaid_treeview.c#L105)

- `treeView\n    root/\n\t└── main.c` は `indent less than ref`。
- `treeView\n\troot/\n    └── main.c` は `mixed border root`。

#### 3. P2 — Treemap が表現範囲内の非正規化数を拒否する

重みを `0.` の後に323個の `0` と末尾の `9` が続く十進数にすると、MinGW では約 `9.8813129168249309e-324` に丸められる有限の正の値だが、パーサーは `MMD_SYNTAX` を返した。桁の係数が0になってから有効数字を乗じるため、表現範囲内の値もアンダーフローと判定される。有限・非ゼロに丸められる値と、変換結果が0になる範囲外の値を区別する。[小数変換](../mermaid_tree_common.c#L444)

### 8.6 第8.5節の修正確認（2026-12-30）

MinGW GCC 16.2.0 で README の C11 厳格ビルド、単体テスト、確保失敗テスト、比較スクリプト自己テスト、viewer 全355件（既存334件＋新規21件）の比較が通過した。Linux GCC・ASan／UBSan・リーク検査は未実施。

- 本文途中の `title` を含む両図種の入力に前回と同じ確保失敗を注入し、`MMD_NO_MEMORY` の伝播と確保残存なしを確認した。閉じていない `accDescr` は `MMD_SYNTAX` と `unclosed accDescr block` の診断を返した。
- ルートを空白4個、枝をタブ1個で揃えた入力と、その逆の入力は両方 `OK`。`main.c` は `parent=0 depth=1` で、成功時の診断は空だった。
- `0.` に323個の `0` と末尾の `9` が続く重みは `OK` で、値は `9.8813129168249309e-324`。350個の `0` と末尾の `1` が続く重みは引き続き `MMD_SYNTAX`。

#### 残件 — P2 — 罫線の祖先欄内でタブを一律4列として数える

`treeView\n└── src/\n  \t└── main.c`（`\n` は改行、`\t` はタブ）で `MMD_SYNTAX`（`mixed border root`）を再現した。第3行では空白2個の後のタブが列2から次の4列境界まで進むため、§2・§4 の期待は空白だけの祖先欄1個、`main.c` は `parent=0 depth=1`。共通基準列の測定にはタブ展開を使う一方、祖先欄ではタブごとに4を加えて幅6と判定している。元入力上のバイト位置を保ち、祖先欄でも現在の列から次のタブ境界まで進めて幅を検証する。この例を追加し、空白だけ・タブだけの例と併せて親添字と深さを確認する。[祖先欄の幅計算](../mermaid_tree_common.c#L670) · [罫線エラーの伝播](../mermaid_treeview.c#L131)

### 8.7 第8.6節の修正確認（2026-12-30）

MinGW GCC 16.2.0 で README の C11 厳格ビルド、単体テスト、確保失敗テスト、比較スクリプト自己テスト、viewer 全355件（既存334件＋新規21件）の比較が通過した。Linux GCC・ASan／UBSan・リーク検査は未実施。

§8.6 の再現入力 `treeView\n└── src/\n  \t└── main.c` は `OK` になった。空白4個だけ、タブ1個だけの対照入力も `OK`。3例とも `main.c` は `parent=0 depth=1` で診断は空だった。

#### 残件 — P2 — 図全体を字下げした罫線で、タブ境界が元入力の列とずれる

基準列が2の図で、祖先欄のタブが元入力の次の4列境界へ進まない。前段で共通の基準列を除き、祖先欄の解析が列0から数え直すため。次の表では `\n` は改行、`\t` はタブを表し、列は行頭を0とする。[基準列からの解析開始](../mermaid_treeview.c#L124) · [祖先欄のタブ計算](../mermaid_tree_common.c#L670)

| 入力 | 実際 | §2・§4 の期待値 |
| --- | --- | --- |
| `treeView\n  └── src/\n      └── main.c` | `OK`、`parent=0 depth=1` | 同じ結果。空白だけの対照入力で枝は列6。 |
| `treeView\n  └── src/\n  \t  └── main.c` | `MMD_SYNTAX`（`mixed border root`） | タブが列2から4へ進み、後続の空白2個で枝は列6。祖先欄の幅は4で、`OK`、`parent=0 depth=1`。 |
| `treeView\n  └── src/\n    \t└── main.c` | `OK`、`parent=0 depth=1` | タブが列4から8へ進む。基準列2との差6は祖先欄の幅4の倍数でないため `MMD_SYNTAX`。 |

元入力の絶対列でタブを展開し、祖先欄の幅は開始列との差で判定する。上の受理・拒否両方を回帰テストに入れ、§8.6 の基準列0の3ケースも維持する。

### 8.8 第8.7節の修正確認（2026-12-30）

第8.7節の罫線の受理・拒否条件を公開 API で確認した。基準列2で枝が列6に来る空白のみと空白・タブ混在の入力は `MMD_OK`。枝が列8に来て祖先欄が6列幅になる入力は診断付きの `MMD_SYNTAX` で、`*out == NULL`。基準列0の空白のみ、タブのみ、空白2個＋タブ1個もすべて `MMD_OK`。受理した5例は `main.c` の `parent=0 depth=1`、元入力上の `label_span`、成功時に診断が空であることを照合した。

Windows の MinGW GCC 16.2.0 で README の C11 厳格ビルド、単体テスト、確保失敗テスト、比較スクリプトの自己テストが終了コード0。通常の viewer 比較も既存334件と新規21件の全355件で終了コード0だった。今回の確認範囲で追加の修正指摘はない。

§6 の Linux GCC 厳格ビルド、単体・確保失敗テスト、通常・サニタイザー付き viewer の比較、ASan／UBSan・リーク検査は未実施。レビュー環境には実行可能な WSL の Linux ディストリビューションがなかったため、引き継ぎ状態は `active` とする。

## 2026-12-29 レビュー対応 part25 検証記録

- part20〜part25 を適用し、2026-12-30 レビュー5件（Treemap数値変換、TreeView罫線、Treemapエラー経路メタ解放、ヘッダー/本文/範囲、viewer/README）に対応した。
- part25: `mermaid_treemap.c` の `leaf cannot have children` 診断 span を引用符を除いたラベル本文開始へ修正。
- 構文チェック: `gcc -std=c11 -Wall -Wextra -Wpedantic -Werror -I. -fsyntax-only ...` で `SYNTAX_RC=0`、`NO_SYNTAX_ERROR`。
- 単体テスト: `build/treemap_tests.exe` で `UNIT_RC=0`、`NO_UNIT_FAIL_MATCH`。
- 確保失敗テスト: `--wrap=malloc,calloc,realloc,free,strdup` ハーネスで `ALLOC_RC=0`、`NO_ALLOC_MATCH`。
- viewer: 修正済みソースで再ビルドし `VIEWER_RC=0`。Treemap/TreeView実出力の block 9〜11 が `status=OK`、`index.ts`/`utils.ts` が `src` の子、parent/depth/span が妥当。
- viewer期待値: `tests/expected_viewer_treemap_treeview.txt` をLF正規化で再生成。`verify_viewer_snapshots.cjs` で `SNAP_RC=0`、`NO_SYNTAX_EXPECTED`、`COUNT treemap_treeview 21 21`。
- Linux/sanitizer環境は未実施。README記載の再現手順は更新済み。

<!-- part26_docs_updated -->

## 2026-12-30 再レビュー4件対応 part31 検証記録
- part27a: `known_diagram_header_at` で `treemap`/`treeView` のヘッダー行末 `%%` コメントを受理。
- part27c/part31: Treemap/TreeView の本文ループで `mmd_tree_skip_blank_and_comments` -> `mmd_tree_parse_meta_line_if_present` -> `mmd_tree_skip_blank_and_comments` -> 行解析の順序にし、本文途中の `title`/`accTitle`/`accDescr` をメタデータとして処理。罫線・インデントの親子状態はメタデータ行で更新しない。
- part28/part29: TreeView 罫線は基準列と祖先欄幅を検証し、空白だけの祖先欄や壊れた欄を `MMD_SYNTAX` にする。裸ルート後の罫線混在は許可し、壊れた罫線は拒否する。Treemap 数値は `strtod` を使わずロケール非依存の手動変換へ変更し、`,` と `_` を桁区切りとして扱う。
- part30: 8.3 の残件3・4を検証する単体テストを追加。
- 検証: `gcc -std=c11 -Wall -Wextra -Wpedantic -Werror -I. -fsyntax-only ...` で `SYNTAX_RC=0`。単体 `build/treemap_tests_part31.exe` で `UNIT_RC=0`、`NO_UNIT_FAIL_MATCH`。確保失敗 `build/alloc_tests_part31.exe` で `ALLOC_RC=0`、`NO_ALLOC_MATCH`。viewer は README の全 viewer ソースで再ビルドし、`build/viewer.exe tests/treemap_treeview.md` で `VIEWER_RC=0`。`tests/expected_viewer_treemap_treeview.txt` を LF 正規化で再生成し、`verify_viewer_snapshots.cjs` で `SNAP_RC=0`、`NO_SNAP_FAIL_MATCH`、`NO_SYNTAX_EXPECTED`。block 9〜11 は `status=OK`。
- Linux/sanitizer環境は未実施。README記載の再現手順は更新済み。

<!-- part33_docs_updated -->

## 2026-12-30 part37/part38 検証記録

- part37でメタデータキーワード判定を修正し、`accTitle: A` / `accDescr: D` を受理、`accTitle.txt` をメタデータとして誤消費しないようにした。
- part38でTreeView罫線の共通基準列を修正し、裸ルートと罫線混在で最初の非空白ノード行を基準列として扱い、基準列より左の罫線は `MMD_SYNTAX` にした。
- part35でTreemapの表現範囲外正の重み（例: `0.` に0が350個続き `1`）を `MMD_SYNTAX` にし、真の `0.0` は受理する回帰テストを追加した。
- MinGW GCC で C11 厳格ビルド、単体テスト、確保失敗テストが成功。viewer出力は `build/viewer.exe` で生成し、`build/compare_viewer_snapshots_part39.py` で class/ER 54件、usecase 22件、Treemap/TreeView 21件、既存258件のスナップショット比較が成功。
- Linux GCC・ASan/UBSan・リーク検査は未実施。

<!-- part40_docs_updated -->

## 2026-12-30 part41〜part48 検証記録

- part41: メタデータ処理の確保失敗/構文エラーをそのまま返す、TreeView罫線基準列をタブ展開後の列で比較、Treemap小数をlong doubleで蓄積しdouble変換後の0と範囲外を区別。
- part42: part41適用後のTreeView検出ブロックの構文崩れを修復。
- part43〜part45: 8.5回帰テスト（単体・確保失敗）を追加し、壊れたC文字列リテラルを正しいエスケープで再挿入。
- part46: TreeView確保失敗時に診断範囲を0,0へクリア。
- part47: viewer*.cを収集してviewer.exeを再ビルドし、viewerスナップショットactualを再生成。
- part48: Treemap/TreeView期待値を正規化actualで更新（0.35のdouble表現変化）。
- MinGW GCC C11厳格ビルド、単体テスト、確保失敗テスト、viewerスナップショット class/ER 54件、usecase 22件、Treemap/TreeView 21件、既存258件が成功。
- Linux GCC・ASan/UBSan・リーク検査は未実施。

<!-- part49_docs_updated -->

## 2026-12-30 part50〜part52 検証記録

- part50: TreeView罫線の祖先欄でタブを現在の列から次の4列境界へ展開し、空白2個+タブ1個を祖先欄1個として受理。
- part51: 8.6回帰テスト挿入スクリプト。C文字列リテラルの実改行混入で構文エラー。
- part52: 壊れたpart51ブロックを除去し、改行とタブを正しくエスケープしたTreeView罫線回帰テスト（空白だけ、タブだけ、空白2個+タブ1個）を再挿入。
- MinGW GCC C11厳格ビルド、単体テスト build/treemap_tests_part52.exe、確保失敗テスト build/alloc_tests_part52.exe、viewerスナップショット class/ER 54件、usecase 22件、Treemap/TreeView 21件、既存258件が成功。
- Linux GCC・ASan/UBSan・リーク検査は未実施。

<!-- part53_docs_updated -->

## 2026-12-30 part54〜part55 検証記録

- part54: mmd_tree_parse_treeview_border に start_col を追加し、祖先欄のタブを元入力の絶対列で展開。祖先欄幅は開始列からの差で判定。TreeView 呼び出しで border_ref_col を渡す。
- part55: 8.7回帰テスト（空白2+タブ+空白2受理、空白4+タブ拒否）を part52 後に挿入。C文字列リテラルは改行とタブを正しくエスケープ。
- MinGW GCC C11厳格ビルド、単体テスト build/treemap_tests_part55.exe、確保失敗テスト build/alloc_tests_part55.exe、viewerスナップショット class/ER 54件、usecase 22件、Treemap/TreeView 21件、既存258件が成功。
- Linux GCC・ASan/UBSan・リーク検査は未実施。

<!-- part56_docs_updated -->
