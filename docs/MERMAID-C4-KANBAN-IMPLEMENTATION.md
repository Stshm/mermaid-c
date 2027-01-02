# mermaid-c の C4・Kanban 設計と実装指示

## Agent handoff

Status: handoff-ready
Objective: C パーサーで Mermaid の C4 5形式と Kanban を解析し、型付き公開モデルと入力範囲を返す。
Completed: §13 で §12 の実装・fixture 残件3件の解消を確認。Windows MinGW のクリーンコピーで厳格ビルド、単体、確保失敗、viewer 自己テスト、通常比較397件がすべて通過。
Next: Linux 側で `https://github.com/Stshm/mermaid-c.git` の `main` を clone し、§8.9 に沿って Linux GCC と ASan／UBSan を実行する。結果を本書に記録して §6 の環境別検証を判定する。
Decisions: C4 は従来の5ヘッダーを対象とする。Kanban は字下げで所属列を決め、列をまたぐ同じカード ID を保持する。設定・スタイル・リンクは解析データとして扱う。
Blockers: Linux GCC と ASan／UBSan は Windows 側では未実施。Linux 側で検証する。
References: 本文 §6・§8.9・§12・§13、`tests/c4_kanban.md`、`tests/expected_viewer_c4_kanban.txt`
Updated: 2027-01-03

## 1. 対象と基準

- 基準は `main` の `2ccc13bafe2cc09fdd48c1bf1985ec7d0dff06cf`。既存の viewer 389件は従来380件と Radar／Venn 9件で構成される。基準の確認と実装にはクリーンなコピーを用い、現在の作業ツリーにある別件の文書・fixture・作業ファイルを取り込まない。 [Radar／Venn 実装指示書](MERMAID-RADAR-VENN-IMPLEMENTATION.md#6-完了条件)
- C4 の対象は従来の関数呼び出し形式と `C4Context`、`C4Container`、`C4Component`、`C4Dynamic`、`C4Deployment`。Kanban の対象は `kanban` と列・カード・`@{ … }` メタデータ。互換性の比較先は Mermaid v13 公式の構文ページと v13 の設計判断とし、実装時に比較したタグまたはコミットと確認日を記録する。未定義の受理挙動は以下の契約で決める。 [C4 公式構文](https://mermaid.js.org/syntax/c4.html) · [Kanban 公式構文](https://mermaid.js.org/syntax/kanban.html) · [Mermaid v13 の設計判断](https://github.com/mermaid-js/mermaid/blob/develop/v13/docs/DECISIONS.md)
- 今回は解析ライブラリとテキスト viewer を対象とする。Structurizr 形式の `c4-beta`、C4-PlantUML のプリプロセッサー、描画、レイアウト計算、CSS 適用、YAML 設定の評価、チケット URL の生成や外部アクセスは範囲外。 [C4 の構文系列](https://github.com/mermaid-js/mermaid/issues/7849)

## 2. 共通の入口と公開契約

| 項目 | 実装契約 |
| --- | --- |
| 図種 | `MmdDiagramKind` の末尾に `MMD_DIAGRAM_C4` と `MMD_DIAGRAM_KANBAN` を追記する。既存の列挙値と API を維持する。C4 の5形式は `MmdC4Kind` に保持する。 |
| 入口 | `mmd_parse_diagram` から専用パーサーを呼ぶ。`mmd_parse` は6ヘッダーに `MMD_UNSUPPORTED` を返す。両 API で同じヘッダー判定を使用する。 |
| ヘッダー | BOM・frontmatter・先頭の空行とコメントを既存処理で消費した位置だけで、大文字小文字を区別して照合する。直後は LF、CRLF、EOF、水平空白または `%%`。水平空白の後に余剰本文があれば `MMD_SYNTAX`。`C4Contextual`、`C4Container-old`、`kanban-beta`、`kanban:` は新図種と判定しない。 |
| アクセサー | `const MmdC4Diagram *mmd_diagram_c4(const MmdDiagram *)` と `const MmdKanbanDiagram *mmd_diagram_kanban(const MmdDiagram *)`。NULL または別図種では NULL。 |
| メタデータ | 両図種に `MmdChartMeta` を持たせ、共通入口が取得した frontmatter の原文と範囲を一度だけ移譲する。図の直下の独立行 `title …`、`accTitle: …`、`accDescr: …`、`accDescr { … }` を保持し、同種は最後の有効な宣言を採用する。C4 の境界内では構文エラー。Kanban のメタデータ行は列・カードの字下げ判定から除外する。 |
| 所有権 | モデル、配列、文字列は `MmdDiagram` が所有し、元入力を解放した後も読める。失敗時は `*out == NULL`。`diag == NULL` と部分構築後の解放を扱う。 |
| 入力範囲 | `MmdSpan` は元入力上の UTF-8 バイト半開区間。ヘッダーはキーワードのみ、宣言は先頭トークンから最後の構文トークンまで。宣言の外側の空白、改行、コメントを除く。境界の宣言範囲は閉じ波括弧まで。明示した引用値は引用符を含む範囲、省略値のみ `{0,0}`。 |
| 診断 | `MMD_SYNTAX` は構文・参照誤り、`MMD_UNSUPPORTED` は対応済みヘッダー内の、対象外として明記した記法、`MMD_LIMIT` は上限超過、`MMD_NO_MEMORY` は確保失敗。通常の診断は原因トークンまたは EOF を指し、確保失敗は `{0,0}`。 |

- 入力長、UTF-8、埋め込み NUL、LF／CRLF、末尾改行なしの扱いを共通入口に合わせる。引用内と Kanban の括弧付きラベル内の `%%` はデータ。外では `%%` から行末までをコメントにし、`%%{…}%%` は `MMD_UNSUPPORTED` とする。
- `MMD_MAX_INPUT_BYTES`（256 KiB）、`MMD_MAX_ID_BYTES`（63）、`MMD_MAX_LABEL_BYTES`（4096）を使う。ID と文字列値のバイト上限は復号後に検査する。件数と確保サイズを増設前に検査し、`realloc` の失敗時も元の領域を解放できるようにする。
- `mermaid_chart_common.*` の範囲・メタデータ・数値・解放処理を再利用できる箇所は再利用する。新しいヘッダー判定を加える際は、既存図種の境界規則への影響を避ける。構文走査を渡された入力長内に限定し、描画向けの HTML エスケープや設定適用を公開文字列に混ぜない。

## 3. C4

### 3.1 構文と引数

5形式で同じ宣言文法を使う。図の形式はモデルに保持し、図種名を理由に宣言の種類を追加で制限しない。裸の alias は `[A-Za-z_][A-Za-z0-9_.-]*` とし、同じ文字集合の二重引用 alias も受理する。名前・説明・技術等は二重引用文字列を主とし、裸の値は区切りや空白を含まない単一トークンを許す。引用内では `\"` と `\\` を復号し、それ以外のバックスラッシュはそのまま保持する。文字列の物理改行は今回受理しない。

| 構文 | 必須位置引数と、その後の省略可能な位置引数 |
| --- | --- |
| `Person`、`Person_Ext`、`System`、`SystemDb`、`SystemQueue` と System 系の `_Ext` | `alias,label` の後に `descr,sprite,tags,link`。 |
| `Container`、`ContainerDb`、`ContainerQueue`、`Component`、`ComponentDb`、`ComponentQueue` と各 `_Ext` | `alias,label` の後に `techn,descr,sprite,tags,link`。 |
| `Boundary` | `alias,label` の後に `type,tags,link`。 |
| `Enterprise_Boundary`、`System_Boundary`、`Container_Boundary` | `alias,label` の後に `tags,link`。 |
| `Deployment_Node`、`Node`、`Node_L`、`Node_R` | `alias,label` の後に `type,descr,sprite,tags,link`。`Deployment_Node` と `Node` は同じ種別。`Node_L/R` は配置ヒントを区別する。 |
| `Rel`、`BiRel`、`Rel_Back`、`Rel_U/D/L/R` と長い別名 `Rel_Up/Down/Left/Right` | `from,to,label` の後に `techn,descr,sprite,tags,link`。 |
| `RelIndex` | `index,from,to,label` の後に `tags,link`。入力された index は明示値として保持し、関係の宣言順は入力で決める。index は引用の有無を問わず 0〜`UINT32_MAX` の十進整数。 |
| `UpdateElementStyle` | `target` の後に `bgColor,fontColor,borderColor,shadowing,shape,sprite,techn,legendText,legendSprite`。 |
| `UpdateRelStyle` | `from,to` の後に `textColor,lineColor,offsetX,offsetY`。オフセットは引用の有無を問わずロケール非依存の有限十進数。符号と小数点は許し、指数、NaN、Inf は拒否する。 |
| `UpdateLayoutConfig` | `c4ShapeInRow,c4BoundaryInRow` は各 1〜256 の十進整数。少なくとも一方を指定し、既定値の挿入は呼び出し側に任せる。 |

- 省略可能引数は上表の順の位置指定または `$key=value` を使用できる。必須引数は位置指定。位置指定は名前付き指定より前に置く。中間の任意スロットは `,,` で飛ばせる。`""` は明示的な空値として省略と区別する。重複したフィールド、未知の名前、引数過不足、末尾カンマを `MMD_SYNTAX` とする。更新命令は有効な更新値が1件以上必要。値域を超える整数には `MMD_LIMIT` を返し、負値・小数・0 が範囲外の正整数項目では `MMD_SYNTAX` を返す。
- 呼び出しは原則1文1行。`(` の直後、カンマの直後、`)` の直前で改行可。境界の `{` は同じ行または次の有効行に置ける。境界の子は後続行に置く。空境界は `{}` または空ブロックとして許す。余分な `}`、境界に必要な `{` の欠落、閉じ忘れを診断する。タブやスペースの字下げは C4 の階層を決めない。
- `Lay_*`、`AddElementTag`、`AddRelTag`、`SHOW_LEGEND`、`direction`、`!include`、入れ子の関数値などの認識可能な対象外記法は `MMD_UNSUPPORTED`。未知の宣言名は `MMD_SYNTAX`。文末を確定する前に余剰トークンを拒否する。値として受理した `link`、`sprite`、`tags` はデータとして保存する。 [C4 公式構文](https://mermaid.js.org/syntax/c4.html) · [従来構文の字句・文法](https://raw.githubusercontent.com/mermaid-js/mermaid/develop/packages/mermaid/src/diagrams/c4/parser/c4Diagram.jison)

### 3.2 モデルと参照

- `MmdC4Diagram` には `meta`、形式、要素・境界・関係・更新命令の読み取り専用配列と件数を持たせる。各配列は宣言順。項目の `span.begin` で異なる配列間の順序も復元できる。要素は種別、外部要素フラグ、alias、表示名、任意値、親境界添字を持つ。境界は種別、alias、表示名、任意値、親境界添字、括弧ブロック範囲を持つ。親なしは `SIZE_MAX`。深さ制限付きスタックから親を設定する。
- alias の名前空間は要素・境界の2つ。同じ名前空間の再宣言は後の alias で拒否する。異なる名前空間の同名は許し、関係端点と要素スタイルの参照解決では要素を優先する。関係とスタイルの参照は収集後に解決し、前方参照を許す。未解決の参照は該当 alias に診断を置く。暗黙の要素は追加しない。
- 関係は両端の種別と添字、元の参照範囲、関係種別、ラベル、技術・説明等を持つ。`BiRel` は1件、`Rel_Back` は前後の引数を保持した1件とし、逆向きの種別で表す。方向指定はヒントとして保持する。自己関係と多重関係を宣言順に保持する。
- 3種類の更新命令は対象の参照、明示したキーと値、必要な型付き数値、各範囲を宣言順に保存する。同じ対象への更新をまとめない。`UpdateRelStyle` の対象は入力引数順の端点ペアとし、同じ端点ペアに複数関係があっても1件の更新宣言として保存する。対応する関係のないペアは `MMD_SYNTAX`。スタイルや設定を要素・関係へ適用する処理は呼び出し側で行う。
- 上限は要素2048件、境界256件、深さ32、関係4096件、更新命令1024件、1呼び出し16引数。alias は種別別の検索索引から解決し、全関係ごとの全要素走査を避ける。 [C4 の参照と互換性判断](https://github.com/mermaid-js/mermaid/blob/develop/v13/docs/DECISIONS.md#c4-450)

## 4. Kanban

### 4.1 列とカード

| 入力 | 意味 |
| --- | --- |
| `todo[未着手]`、`ticket[項目名]` | 明示 ID とラベル。明示 ID は `[A-Za-z0-9_][A-Za-z0-9_.-]*`。 |
| `[進行中]`、`[仕様を確認する]` | ラベルのみ。公開 ID は NULL、ID 範囲は `{0,0}`。 |
| `Todo`、`Needs review` | 裸ラベル。単語数にかかわらず表示テキストとして扱い、公開 ID は NULL。 |
| `task[仕様を書く]@{ assigned: "佐藤", ticket: DOC-12, priority: High }` | ラベルの後に任意のメタデータ。括弧とメタデータの間に水平空白を許す。 |

- 最初の有効な項目の字下げを列の基準とする。基準と等しい行は新しい列、基準より深い行は直前の列のカード。1列目が0桁でも、全体が字下げ済みでも同じ構造となる。タブは次の4桁境界へ進める。最初のカードがその列のカード字下げを決め、以降は同じ桁数とする。列基準より浅い行、列内の3段目や不一致は `MMD_SYNTAX`。空行・コメント・図のメタデータは字下げを変えない。カードのない列は許し、列は少なくとも1件必要。
- 列 ID は盤面内、カード ID は所属列内で一意。同じカード ID が別の列にあれば別カードとして保持する。これは公式ページの総合例に同じカード ID が別列で出るための互換規則。カードの所有列は ID 比較ではなく宣言位置から求める。裸ラベルと匿名項目の繰り返しは許す。整数添字で一意に参照できるので、公開 ID に自動採番文字列を挿入する必要はない。 [Kanban の公式例](https://mermaid.js.org/syntax/kanban.html#full-example) · [所属列に関する上流の設計判断](https://github.com/mermaid-js/mermaid/blob/develop/v13/docs/DECISIONS.md#kanban-424)
- 括弧付きラベルでは `\]` と `\\` を復号し、他のバックスラッシュは保持する。括弧内の `%%`、カンマ、HTML 実体参照はデータとして残す。裸ラベルは両端の水平空白を除く。匿名の空ラベルはエラーとし、`id[]` の明示空ラベルは空文字で保持する。入力は1項目1物理行。孤立したメタデータ、閉じ忘れ、項目の後の未消費トークンを診断する。`style`、`classDef`、`click`、`direction` から始まる独立命令や Mindmap の追加形状・装飾を認識した場合は `MMD_UNSUPPORTED`。`style[作業名]` など明示 ID は命令と区別する。

### 4.2 メタデータとモデル

- 列とカードの両方に、任意の1行の `@{ key: value, … }` を許す。キーは `[A-Za-z_][A-Za-z0-9_-]*`、値は単引用・二重引用文字列または裸スカラー。裸値は引用外の `,`、`}`、行末までで、閉じ波括弧は必須。引用中のカンマ、コロン、波括弧、コメント記号を保持する。二重引用では `\"` と `\\` を、単引用では `''` を復号する。裸値は外側の空白だけを除き、真偽値・数値・日付への変換を行わない。空マップは許す。重複キー、値欠落、末尾カンマ、余剰本文は `MMD_SYNTAX`。構造化 YAML の配列・ネスト、アンカー、タグは `MMD_UNSUPPORTED`。
- `assigned`、`ticket`、`priority` は照会しやすいよう対応メタデータの添字を持たせる。`priority` は `Very High`、`High`、`Medium`、`Low`、`Very Low` を大文字小文字まで一致させて分類し、未知値は原文を保持して `UNKNOWN`、省略は `UNSET` とする。`icon` や未知のスカラーキーも宣言順に保持する。`ticketBaseUrl` を含む設定は frontmatter 原文に保持する。
- `MmdKanbanDiagram` は `meta`、列配列、盤面順のカード配列、全メタデータ項目配列と件数を持つ。列はカードの先頭添字と件数、カードは親列添字を持つ。列・カードは ID、ラベル、項目・ID・ラベル・メタデータブロックの範囲、自分のメタデータの先頭添字と件数を持つ。各メタデータ項目はキー・値・項目の範囲を持つ。既知キーの添字は省略時に `SIZE_MAX`。上限は列256、カード4096、メタデータ1項目あたり32組かつ盤面合計8192組、字下げの桁数256。 [Kanban のメタデータと設定](https://mermaid.js.org/syntax/kanban.html#adding-metadata-to-tasks) · [Kanban の優先度に関する上流の設計判断](https://github.com/mermaid-js/mermaid/blob/develop/v13/docs/DECISIONS.md#kanban-424)

## 5. 実装順と成果物

1. 基準コミットを別のクリーンなディレクトリに展開し、README の通常版 viewer と `node verify_viewer_snapshots.cjs build/viewer` で既存389件を照合する。基準のコミット・コマンド・結果を本書に記録する。
2. `mermaid_parser.h` に図種とモデル、`mermaid_parser.c` に入口・アクセサー・型別解放を追加する。`mermaid_c4.c` と `mermaid_kanban.c` を作成し、C4 は構文収集と参照解決を分け、Kanban は1回の行走査で所属を決める。定数・型は既存の名前付けに合わせる。失敗経路に対して段階的に確保失敗を注入する。
3. `test_mermaid_parser.c` と `test_mmd_alloc.c` に §6 のテストを追加する。既存テスト量に合わせて必要なら `tests/` 配下の専用インクルードにまとめる。
4. `viewer.c` に図種ディスパッチを追加し、`viewer_c4_kanban.c` でモデルをテキスト表示する。階層の添字、種別、値と明示フラグ、入力範囲を表示する。改行・バックスラッシュ等を既存と同様にエスケープし、宣言順とロケールに対して決定的な出力にする。明示空文字と省略を区別できる出力にする。
5. `tests/c4_kanban.md` と `tests/expected_viewer_c4_kanban.txt` を追加する。次の8ブロックを並べる。負例は単体テストに置く。`verify_viewer_snapshots.cjs` に専用比較と `--update-c4-kanban` を追加し、更新オプションの対象を新規期待値に限定する。通常比較では8件すべて `OK` であることと内容の一致を検査する。生成前に下表と照合し、ファイルを保存して通常比較を再実行する。
6. README の通常版・検証用・サニタイザー用のすべてのコンパイル例に新しいソースを含め、viewer の入力例と検証コマンドも更新する。Windows での `.exe` と空白を含むパス、Linux でのサニタイザー付き viewer の通常比較まで再現可能にする。

| 順 | fixture | モデルを確認する項目 |
| --- | --- | --- |
| 1 | C4Context | 人・システム・外部 DB、入れ子の組織境界、境界を端点とする関係、図名とアクセシビリティ名が独立。 |
| 2 | C4Container | コンテナーの技術と説明、引用ラベルの区切り文字、前方参照、位置指定と名前付きのスタイル引数。 |
| 3 | C4Component | コンポーネント境界、外部・キュー・DB の種別、`BiRel` と2件の同一端点関係、更新対象の端点順。 |
| 4 | C4Dynamic | `RelIndex` を入力順と異なる番号で2件宣言し、宣言順と明示 index の両方を保持。方向の長短別名も確認する。 |
| 5 | C4Deployment | `Deployment_Node`・`Node_L/R` のネスト、`Rel_Back` の引数順、配置設定の片側のみの更新。 |
| 6 | Kanban の基本 | 裸ラベル・匿名ラベル・明示 ID、空の列。列3件、カード3件で所属を確認する。 |
| 7 | Kanban のカード情報 | frontmatter の `ticketBaseUrl`、担当・チケット・優先度・未知キー、引用値に含む区切り、明示空文字。 |
| 8 | Kanban の字下げ | 全体の字下げ、タブ、空行とコメント、日本語と絵文字、異なる列で同じカード ID。 |

## 6. 完了条件

- [ ] **入口と所有権**。6ヘッダーの共通入口、専用入口の `MMD_UNSUPPORTED`、類似名と余剰本文、BOM・CRLF・末尾改行なし、UTF-8 バイト範囲、NULL／別図種アクセサー、入力解放後の利用をテストした。既存の列挙値と図種判定を保持し、frontmatter と本文メタデータの値・範囲を照合した。
- [ ] **C4**。5形式の fixture でモデルを照合した。引数の位置・名前・省略・明示空、境界の階層と範囲、前方参照、同名異種での優先、関係種別と複数宣言の順序、スタイルと配置設定を単体テストで確認した。重複 alias、未解決参照、スタイルの未解決ペア、括弧不整合、引数の重複・過不足・無効数値と既知の未対応記法をそれぞれ診断した。
- [ ] **Kanban**。3 fixture で列とカードの順序・親添字・範囲、匿名項目、別列での ID 再利用、frontmatter 原文、メタデータのキーと値を照合した。同一列の重複 ID、重複列 ID、字下げ不一致、孤立したメタデータ、重複キー、閉じ忘れ、対象外構文をテストした。空白とタブの入力は規定の桁数で扱い、空行やコメントによって所属が変わらないことを確認した。
- [ ] **診断・上限・確保失敗**。各件数・深さ・文字列・入力長の上限ちょうどと超過を、それぞれ他の上限に先に当たらない入力で確認した。日本語と絵文字を含む入力で、診断が始端・終端とも入力内にあり原因箇所を指す。frontmatter、C4 の深い境界・前方参照・更新、Kanban の列追加・カード・メタデータ、公開ラッパーを含む正常入力と後半エラー入力に確保失敗を注入し、`MMD_NO_MEMORY`、`*out == NULL`、残存確保0を確認した。
- [ ] **viewer**。自己テストと更新フラグなしの通常比較が終了コード0。基準の期待値を保持し、既存389件と新規8件の合計397件が一致する。新規8件はすべて `OK` で、§5 の項目と保存済み期待値を照合した。空白を含む絶対パスでも実行し、作業ツリーの一時出力に依存しないことを確認した。
- [ ] **環境別検証・引き継ぎ**。Windows MinGW と Linux GCC のクリーンなコピーで README の C11 厳格ビルド（`-Wall -Wextra -Wpedantic -Werror`）、単体、確保失敗、viewer 通常比較を実行し、すべて終了コード0。Linux はさらに `-fsanitize=address,undefined -fno-omit-frame-pointer`、`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`、`UBSAN_OPTIONS=halt_on_error=1` 付きで単体と viewer 397件の比較が通過し、診断0。実際のコミット、環境、実行コマンド、終了コード、件数を本書に記録し、Agent handoff を更新した。

## 7. 停止条件

- 既存389件に差が出た場合は、期待値を更新する前に基準コミットと同じ入力で差を再現し、最初の相違と原因を記録する。原因が確定するまで既存期待値の変更と完了判定を保留する。
- 公式例が本書の規則と衝突する場合は、比較した Mermaid の版、最小例、観測差、公開モデルへの影響を記録する。契約を広げる判断が必要な箇所だけを保留し、他の実装と検証は進める。
- 必須の環境が使えない場合は、実行可能な検証を進める。未実施項目と再現コマンドを Agent handoff に記録し、環境別検証のチェックは残す。

## 8. 実装レビューと修正要件（2027-01-02）

レビュー対象は、基準コミット `2ccc13bafe2cc09fdd48c1bf1985ec7d0dff06cf` に C4／Kanban の実装・テスト・fixture・README の変更を重ねたクリーンコピー。修正後は §6 の完了条件と本節の再現ケースを照合する。

### 8.1 P0 — README の手順で viewer がビルドできない

- 指摘箇所は [`viewer_c4_kanban.c:23–30`](../viewer_c4_kanban.c#L23-L30) と [`README.md` の通常版 viewer コマンド](../README.md#L18)。
- 理由は、`S(label)` などの表示マクロが構造体メンバーを参照せず未宣言識別子を生成することと、通常版コマンドに `mermaid_c4.c` と `mermaid_kanban.c` が入っていないこと。
- 修正要件として、要素・境界・関係・更新の実際のメンバーを出力ルーチンへ渡す。通常版とサニタイザー版のコンパイル例に必要な全ソースを含める。既存の実行ファイルがないクリーンコピーで、README のコマンドから viewer をビルドできることを確認する。

### 8.2 P1 — Kanban のメタデータ構文エラーで二重解放する

- 指摘箇所は [`kb_parse_metadata`](../mermaid_kanban.c#L18) と [呼び出し元のエラー時解放](../mermaid_kanban.c#L66-L68)。
- 理由は、区切りの検査前にキーと値を配列へ登録する一方で、末尾カンマや不正な区切りを検出するとローカルでも解放し、呼び出し元が同じ配列を解放すること。
- 修正要件として、登録の前後でキーと値の所有者を一意にし、どの失敗経路でも各領域を一度だけ解放する。`Todo[Todo]@{ priority: High, }` と、複数組の登録後に不正な区切りが現れる入力を回帰テストに追加する。通常実行は `MMD_SYNTAX`、確保失敗を注入した実行は該当点で `MMD_NO_MEMORY` とし、どちらも `*out == NULL`、二重解放なし、残存確保0を確認する。

### 8.3 P1 — C4 の数値オフセットで確保領域が残る

- 指摘箇所は [`c4_parse_update_rel`](../mermaid_c4.c#L383)。
- 理由は、オフセットを数値へ変換した後、所有されていた引数文字列を解放せずにポインタを `NULL` にすること。既存の確保失敗テストに `UpdateRelStyle(a,a,$offsetX=1.25)` を追加すると、正常時と公開ラッパーの確保失敗時に残存確保が1件あった。
- 修正要件として、位置指定と名前付き指定の両方で `offsetX`・`offsetY` の文字列を後始末する。数値と元の値の範囲をモデルで照合し、正常入力・後半エラー・確保失敗の各経路で残存確保0を確認する。

### 8.4 P1 — C4 の関係スタイルが種別の異なる端点を取り違える

- 指摘箇所は [`c4_resolve_refs` の端点ペア照合](../mermaid_c4.c#L465-L480)。
- 理由は、要素配列と境界配列の添字が独立しているのに、関係の照合が端点種別を比較しないこと。要素 `a` と境界 `b` が各配列の先頭にあるとき、`Rel(a,a,A)` だけで `UpdateRelStyle(b,b,red)` が通る。
- 修正要件として、入力順を保った両端それぞれの種別と添字を照合する。上記の組み合わせは `MMD_SYNTAX`、実際に宣言済みの組み合わせは `MMD_OK` を確認する。同じ端点ペアに複数の関係がある場合も更新宣言は1件として保持する。

### 8.5 P1 — 新規スナップショットの成功条件を検査していない

- 指摘箇所は [専用比較](../verify_viewer_snapshots.cjs#L221-L243)、[保存済み期待値](../tests/expected_viewer_c4_kanban.txt)、[fixture の第8ブロック](../tests/c4_kanban.md#L83-L93)。
- 理由は、専用比較が件数と文字列一致のみを確認すること。保存済み期待値は8件とも `SYNTAX`。レビュー用コピーで viewer のビルド箇所だけを修正した比較では第1〜7ブロックが `OK`、第8ブロックが同一列内の `task` ID 重複で `SYNTAX` だった。
- 修正要件として、実出力と期待値の両方で8件すべてが `OK` であることを明示的に検査する。第8ブロックは同一列内の ID を一意にし、別列での ID 再利用、タブ、空行、コメント、日本語と絵文字を残す。全8ブロックを §5 の表と照合し、確認した出力だけを `--update-c4-kanban` で保存する。自己テストと更新フラグなしの通常比較で、既存389件と新規8件の一致を確認する。

### 8.6 P1 — C4 のヘッダーと宣言文法が契約から外れる

- 指摘箇所は [引用値・裸値と引数の走査](../mermaid_c4.c#L99-L109)、[関係と更新命令](../mermaid_c4.c#L324-L387)、[ヘッダーと本文ディスパッチ](../mermaid_c4.c#L508-L566)。
- 理由は、ヘッダーの残りを一律に余剰本文とみなすこと、本文メタデータを冒頭でしか解析しないこと、配置ノードを要素呼び出しとしてのみ扱うこと、関係・更新の末尾を検査しないこと。`C4Context %% comment`、要素宣言後の `title After`、`Deployment_Node(n,N) {` から始まる子ブロックが拒否される一方、`Person(a,Two words)` や `Rel(a,a,A) Person(b,B)` が通る。
- 修正要件として、ヘッダー直後の通常コメントを許し、余剰本文は拒否する。図の直下では宣言の途中でも独立したメタデータ行を受理し、同種の最後の有効な値を保持する。C4 の境界内のメタデータは `MMD_SYNTAX` とする。§5 の Deployment fixture で `Deployment_Node` と `Node_L/R` のネストと親子関係を検証する。裸値は単一トークンとし、関係と各更新命令ではコメントを除く行末まで検査して同じ行の余剰宣言を拒否する。

### 8.7 P1 — Kanban の ID・コメント・図メタデータ・対象外構文の扱いが契約から外れる

- 指摘箇所は [値の解析](../mermaid_kanban.c#L17-L18)、[項目の識別](../mermaid_kanban.c#L21-L34)、[本文メタデータと字下げ](../mermaid_kanban.c#L45-L67)。
- 理由は、ID の先頭に数字を許さず、裸ラベルの走査が `%%` を区切りとして見ず、図メタデータを冒頭でしか解析しないこと。裸スカラーと追加形状の判定も対象外記法を拾わない。`1[Todo]` は匿名扱いになり、`Todo %% hello` はコメント込みのラベルになり、列の後の `title After` は新しい列になる。`@{ assigned: [A] }` と `id((circle))` も受理される。
- 修正要件として、数字から始まる明示 ID を保存する。引用内と括弧付きラベル内の `%%` は保持し、外側ではコメントを除く。項目の途中にある図メタデータは列・カードの字下げ判定から外し、値と範囲を保持する。構造化 YAML と Mindmap の追加形状・装飾は `MMD_UNSUPPORTED` とし、該当箇所を診断する。列とカードの両方を回帰テストで確認する。

### 8.8 P2 — 公開 API のヘッダー判定と入力範囲が契約から外れる

- 指摘箇所は [共通ヘッダー判定](../mermaid_parser.c#L2810-L2823)、[C4 要素と境界の範囲](../mermaid_c4.c#L259-L278)、[境界の閉じ処理](../mermaid_c4.c#L441-L447)、[Kanban の公開メタデータ型](../mermaid_parser.h#L1614-L1618) と [項目範囲の初期化](../mermaid_kanban.c#L21-L34)。
- 理由は、ヘッダーの境界判定が一般の非識別子文字を許すこと、宣言の構文上の終端と行末が混同されていること、閉じ波括弧が境界の宣言範囲へ反映されないこと、Kanban のメタデータにキーと値の個別範囲がないこと。
- 修正要件として、両公開 API で §2 の6ヘッダーと境界規則を共有し、`C4Container-old`、`kanban-beta`、`kanban:` を新図種として扱わない。C4 の要素と Kanban の項目は外側の字下げ・空白・コメントを除いた UTF-8 バイト半開区間を返し、C4 の境界宣言は閉じ波括弧を含める。Kanban のメタデータは項目・キー・値の各範囲を公開し、引用された値の範囲は引用符を含める。BOM、CRLF、日本語、絵文字を含む入力で元入力のスライスと照合する。

### 8.9 レビュー後の検証結果と残件

- Windows MinGW GCC 16.2.0 と Node.js v24.15.0 で、README の C11 厳格単体、確保失敗注入、viewer 再ビルド、`node --preserve-symlinks-main --preserve-symlinks verify_viewer_snapshots.cjs build\viewer.exe --update-c4-kanban` 後の更新なし比較、`build\viewer.exe tests\c4_kanban.md` を実行し、すべて終了コード0。更新なし比較では既存389件と新規8件の一致、新規8件はすべて `OK` を確認した。
- Linux GCC と ASan/UBSan は現在の Windows AppContainer 環境で実行できないため未実施。Linux クリーンコピーで README の Linux 手順を実行し、`-fsanitize=address,undefined -fno-omit-frame-pointer`、`ASAN_OPTIONS=detect_leaks=1:halt_on_error=1`、`UBSAN_OPTIONS=halt_on_error=1` 付き単体と viewer 397件比較のコミット・環境・コマンド・終了コード・件数・診断件数を記録する必要がある。
- Mermaid v13 の比較対象は公式リポジトリ `mermaid-js/mermaid` の release `mermaid@13.0.0`、コミット `4a84602` とし、確認日は 2027-01-01 とする。§6 の環境別検証チェックは Linux 実行まで未完了として残す。

## 9. 再レビュー結果（2027-01-02）

基準 `2ccc13bafe2cc09fdd48c1bf1985ec7d0dff06cf` に対象変更のみを重ねたクリーンコピーで、README の Windows MinGW C11 厳格ビルド、単体テスト、確保失敗テスト、viewer の比較スクリプトの自己テスト、空白を含む絶対パスからの通常比較がすべて終了コード0。期待値の更新フラグは使用せず、既存389件と新規8件の計397件が一致した。新規8件はすべて `OK`。末尾カンマの二重解放、C4 オフセットの解放漏れ、関係スタイルの端点種別照合の回帰テストも通過した。Linux GCC・ASan／UBSan は未実施。

### 残る修正要件

- **P1 — Kanban の複数行メタデータが盤面に混入する。** [本文メタデータ処理](../mermaid_kanban.c#L102-L108) が共通パーサーの消費位置を宣言の先頭行末まで戻す。`Todo` の後に複数行の `accDescr { ... }` とカード1件を置くと、説明は保存されるが列2件・カード2件になる。メタデータが消費した最終行の次から字下げ判定を再開し、列1件・カード1件と説明の内容・範囲を検証する。
- **P1 — C4 は図メタデータ取得後のエラーで確保領域を残す。** [冒頭でのメタデータ解析と後始末](../mermaid_c4.c#L589-L599)、[本文エラー時の後始末](../mermaid_c4.c#L637-L638) が図の構造体だけを解放する。`title Board` の後に `Person(a)` またはコロンのない `accTitle` を置くと、通常の構文エラー時に残存確保1件。前者では確保失敗の注入時にも残存確保1件を確認した。両経路で既に取得したメタデータを解放し、戻り値、`*out == NULL`、残存確保0を回帰テストで確認する。
- **P1 — Kanban が正常な裸ラベルを追加形状扱いする。** [項目の識別](../mermaid_kanban.c#L49-L56) が ID として読める接頭辞の後の一般文字まで対象外扱いする。`What's next` と `To日本` は `MMD_UNSUPPORTED` になる。対象外と判断する条件を既知の形状・装飾に限定し、裸ラベルを保持する。通常のアポストロフィが後続コメントを無効化しないことも検証する。
- **P2 — `C4Dynamic` のヘッダー境界が他の形式と異なる。** [共通ヘッダー判定](../mermaid_parser.c#L2810-L2826) が長さ9の `C4Dynamic` を長さ10で照合する。`C4Dynamic-old` は `mmd_parse` で `MMD_UNSUPPORTED` になる。両 API が使用する境界判定に5形式と `kanban` をすべて含め、類似ヘッダーを新図種として扱わないことを検証する。
- **P2 — 宣言範囲とラベルに末尾の空白・コメントが残る。** [C4 の行末処理](../mermaid_c4.c#L108)、[関係の範囲保存](../mermaid_c4.c#L424-L427)、[更新命令](../mermaid_c4.c#L434-L440)、[Kanban の裸ラベル走査](../mermaid_kanban.c#L20-L42) が該当する。`Rel(a,a,A) %% comment` と `UpdateLayoutConfig(1)  %% note` はコメントまで範囲に含み、`Todo   %% comment` は空白3つをラベルと範囲に含む。C4 は終端トークンの直後を行末検査の前に保存し、Kanban はコメントの手前の空白を除く。
- **P2 — コメントとして捨てる箇所でディレクティブの拒否が漏れる。** [C4 の行末とヘッダー](../mermaid_c4.c#L585-L588)、[Kanban のヘッダー](../mermaid_kanban.c#L86-L89) と [本文](../mermaid_kanban.c#L100-L106) が該当する。ヘッダーに続く `%%{init: {}}%%` は両図種で受理され、Kanban の本文でも受理される。通常コメントとディレクティブを分け、引用外では後者を `MMD_UNSUPPORTED` とする。

### 完了条件の残り

- §5 の Kanban 基本 fixture は3列・3カードだが、現状はすべて明示 ID 付きで空列がない。裸ラベル、匿名ラベル、空列を実際に含める。C4 の前方参照と位置・名前付きスタイルの混在など、§5 の表にある確認項目も保存済み出力と照合する。
- §6 の個別上限テストを追加・確認する。例として、64バイトの有効な文字集合から成る C4 alias が現在は `MMD_SYNTAX` になり、`MMD_LIMIT` の契約と異なる。[alias 検査](../mermaid_c4.c#L134)
- Linux GCC と ASan／UBSan は §8.9 に沿って実行する。Windows の397件一致と別に、上記の回帰テストと環境別検証を完了条件に含める。

### 9.1 修正後の Windows 検証（2027-01-02）

- `build/unit9h.log` で README 準拠の Windows MinGW C11 厳格ビルドにより単体テストが終了コード0、`build/alloc9h.log` で確保失敗注入テストが終了コード0を確認した。確保失敗テストは README の `-Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=strdup` を使用した。
- `build/viewer9h.log` で `build/viewer.exe` を再ビルドし、更新なしの `verify_viewer_snapshots.cjs` 比較で new54、class_er、usecase22、treemap_treeview21、block_packet25、radar_venn9、c4_kanban8、existing258 の合計397件が一致し、新規8件はすべて `OK`。`build/viewer.exe tests/c4_kanban.md` の直接確認も `VIEWER_OK`。
- §9 の再レビュー残件として、C4Dynamic のヘッダー境界を長さ9で照合し、`C4Dynamic-old` を C4Dynamic として扱わない。C4 の境界ブロック開始とノード宣言のコメント位置で `%%{...}%%` を `MMD_UNSUPPORTED` にする。宣言範囲は終端トークン直後を保存し、末尾空白・`%%` コメントを含まない。C4 境界の宣言範囲は閉じ波括弧までとし、閉じ波括弧後のコメントを含まない。Kanban の項目末尾コメントでも `%%{...}%%` を拒否し、複数行メタデータ後は最終メタデータ行の次から字下げ判定を再開する。単体テストでは C4 境界 span の期待値を指示書の閉じ波括弧定義に合わせ、閉じ波括弧後のコメント非包含を確認した。
- Linux GCC と ASan／UBSan は Windows AppContainer 環境では実行できないため未実施。Linux クリーンコピーで README の Linux 手順を実行し、結果を記録する必要がある。

## 10. 独立検証結果（2027-01-02）

基準コミット `2ccc13bafe2cc09fdd48c1bf1985ec7d0dff06cf` の展開先に C4／Kanban の対象ファイルだけを重ね、Windows MinGW GCC 16.2.0 と Node.js v24.15.0 で再検証した。README の C11 厳格ビルド、単体テスト、確保失敗テスト、`node verify_viewer_snapshots.cjs --self-test`、空白を含む viewer の絶対パスを渡した更新フラグなしの通常比較はすべて終了コード0。既存389件と新規8件が一致し、新規8件はすべて `OK`。前回の C4 メタデータ取得後のエラー、Kanban の複数行メタデータと裸ラベル、C4Dynamic 類似ヘッダー、末尾コメントを除く範囲についても、既存回帰テストまたは追加検証で修正を確認した。

追加の43ケースでは35件が通過し、8件が設計契約と異なった。上限ちょうどと超過は、C4 の要素・境界・深さ・関係・更新・alias・ラベル・入力長と、Kanban の列・カード・字下げ・ID・ラベル・項目内メタデータ・盤面全体メタデータの15項目で期待どおり。別の追加テストで、BOM、CRLF、末尾改行なし、UTF-8 の引用範囲、入力解放後の C4 公開モデル、NULL／別図種アクセサー、Kanban の列添字とメタデータ範囲を確認した。

### 残る不一致と修正要件

| 優先度 | 指摘箇所と再現条件 | 修正要件 |
| --- | --- | --- |
| P1 | [C4 の数値変換](../mermaid_c4.c#L129) で、`UpdateRelStyle` の `offsetX` に310桁の十進整数を指定すると `MMD_OK` となり、公開モデルに無限大が入る。 | 十進数の変換結果が有限であることを確認し、範囲外の値を拒否する。入力位置を診断し、位置指定と名前付き指定をテストする。 |
| P1 | [C4 の引数解析](../mermaid_c4.c#L113) で `Person(a,A,$descr=)` が通る。 | 値の省略は構文エラーとし、`$descr=""` の明示空文字は値と引用範囲を保持する。 |
| P1 | [Kanban のメタデータキー解析](../mermaid_kanban.c#L18) で `Todo[A]@{ 1: a }` が通る。数字始まりを許す項目 ID と同じ先頭文字判定を使用している。 | キーの先頭文字を `[A-Za-z_]` とする。数字始まりの項目 ID は引き続き受理する。 |
| P1 | [Kanban のヘッダー処理](../mermaid_kanban.c#L85-L89) で `kanban %%{init: {}}%%` に有効な列が続くと `MMD_OK` となる。項目末尾では同じディレクティブを拒否できている。 | ヘッダー直後のディレクティブを `MMD_UNSUPPORTED` とし、通常のヘッダーコメントは受理する。 |
| P2 | [C4 の境界開始](../mermaid_c4.c#L470-L495) で `Boundary(b,B) { Person(a,A)` のように親の開始行に子を置ける。 | 子宣言は後続行に限定し、同じ行の空ブロック `{}` と通常コメントを許す。 |
| P2 | [C4 の裸値解析](../mermaid_c4.c#L104) と [宣言の識別](../mermaid_c4.c#L453-L468) で、`Person(a,nested(A))` と `!include architecture.c4` が `MMD_SYNTAX` になる。 | §3.1 の既知の対象外構文として検出し、`MMD_UNSUPPORTED` と原因箇所を返す。 |
| P2 | [C4 の alias 登録](../mermaid_c4.c#L105-L106) で `Person(a,A)` に続く `Person(a,B)` の重複診断が `{0,0}` になる。 | 再宣言側の alias の範囲を診断に返す。 |

### §6 のチェック判定

- **入口と所有権** は追加テストで上記の範囲を確認した。6ヘッダーの既存テストも通ったが、上表のヘッダー直後のディレクティブが残る。
- **C4、Kanban、診断・上限・確保失敗** は、上記の契約不一致と必要な回帰テストが残るため保留する。今回の上限テスト15項目に C4 の引数数は含まない。
- **viewer** は比較397件が通過した。§5 の fixture のうち、C4Container の位置指定と名前付きスタイル引数の混在、C4Dynamic の方向指定の短い別名、Kanban の引用値内の区切り文字は、保存済み fixture で確認できない。該当 fixture とモデル出力を照合した後に完了とする。[fixture](../tests/c4_kanban.md)
- **環境別検証・引き継ぎ** は Windows を確認した。利用できる WSL ディストリビューションがなく、Linux GCC と ASan／UBSan は未実施。§8.9 の条件で実行し、結果を記録する。

## 11. §10 の修正後の再検証（2027-01-02）

- 基準 `2ccc13bafe2cc09fdd48c1bf1985ec7d0dff06cf` に対象ファイルだけを重ねたクリーンコピーで、Windows MinGW GCC 16.2.0 と Node.js v24.15.0 を使用した。README の C11 厳格ビルド、単体テスト、確保失敗テスト、viewer 比較スクリプトの自己テスト、空白を含む viewer の絶対パスでの通常比較はすべて終了コード0。既存389件と新規8件の計397件が一致し、新規はすべて `OK`。期待値は更新していない。
- §10 の追加43ケースを再実行し、すべて通過した。310桁の C4 オフセットは `MMD_LIMIT` と値の範囲を返す。C4 の値がない名前付き引数、境界開始行の子宣言、入れ子関数、`!include`、重複 alias の位置と、Kanban の数字始まりのメタデータキー、ヘッダー直後のディレクティブも契約どおり。前回の15項目の上限テストに加え、C4 の16引数では重複フィールドを構文エラー、17引数では引数数の超過を `MMD_LIMIT` とする結果を確認した。
- 保存済み [fixture](../tests/c4_kanban.md) には、C4Container の位置指定と名前付きスタイル引数の混在、C4Dynamic の方向の短い別名、Kanban の引用値内の区切り文字が引き続き含まれていない。レビュー用の追加3ブロックではすべて `OK` となり、色フィールド、方向ヒント、`A, B: } %% C` の値と明示空文字を viewer 出力で確認した。§5 の fixture としてこれらのケースを保存済みの8ブロックに含め、モデル出力と照合する作業が残る。
- 利用可能な WSL ディストリビューションがなく、Linux GCC と ASan／UBSan は未実施。§6 の完了判定には、保存済み fixture の確認と §8.9 の Linux 検証が残る。

## 12. 保存済み fixture の再検証（2027-01-03）

- 基準 `2ccc13bafe2cc09fdd48c1bf1985ec7d0dff06cf` に今回の変更だけを重ねた Windows のクリーンコピーで、README の C11 厳格ビルド、単体テスト、確保失敗テスト、viewer 自己テスト、空白を含む絶対パスからの通常比較が終了コード0。更新フラグなしで既存389件と新規8件の計397件が一致し、新規8件はすべて `OK`。
- §11 の fixture 3項目は保存済み入力と出力の両方で確認した。C4Container の位置指定・名前付きスタイルはそれぞれ `bg_color=#fff` と `font_color=#000`。C4Dynamic は短い方向別名と長い別名の出力を確認した。Kanban では `A, B: } %% C` と明示空文字をそのまま保持する。
- **P1 — `RelIndex` の公開種別が通常の関係になる。** [`c4_rel_kind`](../mermaid_c4.c#L121) が `RelIndex` を分類せず、[保存済み出力の第4ブロック](../tests/expected_viewer_c4_kanban.txt#L211) は明示 index 2、1 を保持しているが、種別はいずれも `REL`。公開列挙値 `MMD_C4_RELATION_REL_INDEX` を設定し、種別・入力順・index の組を単体テストと期待値で確認する。
- **P2 — C4Component fixture の外部要素の確認が残る。** [第3ブロック](../tests/c4_kanban.md#L30-L41) は DB・キューを含むがすべて `external=0`。§5 の項目に合わせて外部要素を入れ、第3ブロックのモデル出力で `external=1` を確認する。
- **P2 — Kanban viewer がメタデータキーと値の個別範囲を出力しない。** [`show_kanban`](../viewer_c4_kanban.c#L34) は組全体の `span` だけを表示する。§4.2 と §5 に沿って `key_span` と `value_span` を表示し、引用値と明示空文字で引用符を含む範囲を確認する。
- Linux GCC と ASan／UBSan の実行記録は確認できず、利用可能な WSL ディストリビューションもない。§6 の C4・viewer・環境別検証の完了判定は保留。

## 13. §12 の残件確認（2027-01-03）

- 基準 `2ccc13bafe2cc09fdd48c1bf1985ec7d0dff06cf` に対象変更だけを重ねた Windows MinGW のクリーンコピーで、README の C11 厳格ビルド、単体テスト、確保失敗テスト、viewer 自己テスト、空白を含む絶対パスからの通常比較がすべて終了コード0。更新フラグなしで既存389件と新規8件の計397件が一致し、新規8件はすべて `OK`。
- §12 の実装・fixture の残件3件は解消した。第4ブロックの `RelIndex` は両方とも `REL_INDEX`、明示番号は宣言順に2、1。第3ブロックの `Component_Ext(e,"E")` は `external=1`。Kanban のメタデータ全15組は `key_span` と `value_span` を表示し、キーのバイト範囲を元入力と照合した。区切りを含む引用値と明示空文字の `value_span` は引用符を含む。
- Linux GCC と ASan／UBSan の実行記録は確認できず、利用可能な WSL ディストリビューションもなかった。§6 の環境別検証については §8.9 の Linux 手順の確認が残る。
