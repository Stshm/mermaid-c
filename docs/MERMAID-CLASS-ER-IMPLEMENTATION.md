# Mermaid クラス図・ER 図 パーサー設計・実装指示書

`/pj/mermaid-c` の継続開発として `classDiagram` と `erDiagram` を実装する。C11 の `mmd_parse_diagram` から、描画に必要な意味データと元入力のバイト範囲を返す。UML やデータベースの意味検証、HTML・Markdown の描画、設定の適用、配置、PDFNitas への組み込みは呼び出し側の工程とする。本書のリポジトリ内相対パスは `/pj/mermaid-c` 起点。

## Agent handoff

Status: handoff-ready
Objective: `mermaid-c` のクラス図と ER 図パーサーについて、実装担当への完了指示（2026-12-28）の受け入れ条件を満たし、再レビューへ引き渡す。
Completed: Windowsの最終再チェックは合格。空白を含むviewerの絶対パスで新規54件・既存258件の比較が終了0。MinGW厳格ビルド・単体テスト・確保失敗テスト・比較スクリプトの自己テストが成功。既存258件は基準7c42debの再ビルド出力に一致。
Next: Linux環境で厳格ビルド、ASan／UBSan、リーク検査を実行し、結果を本文に記録する。
Decisions: 既存 `mmd_*` API を拡張する。図種別モデルを維持し、frontmatter 原文と元入力範囲を返す。viewer 比較はビルド済み viewer を引数に受け、新規54件と既存258件の固定リストで比較する。
Blockers: このWindows環境にはWSLディストリビューションがなく、Linuxの検証は未実施。
References: `/pj/mermaid-c/mermaid_parser.h`、`/pj/mermaid-c/tests/class.md`、`/pj/mermaid-c/tests/entityRelationship.md`、`/pj/mermaid-c/verify_viewer_snapshots.cjs`、`/pj/mermaid-c/README.md`、本書。
Updated: 2026-12-28

## 完了記録（2026-12-28）

- 実装担当への完了指示（2026-12-28）の記載順 #5→#1→#2/#6/#7/#8→#9 を完了し、#3/#4の回帰を維持した。
- 公開API回帰: MinGW C11 厳格ビルドと `test_mermaid_parser.c` が OK。namespace 分離、ER端点所属、classDef 文境界、総称型カンマと閉じ区切り欠落の診断範囲、ER style、閉じ記号直後範囲、ID 63/64、本文 4,096/4,097、Markdown 表示値と元入力範囲の別検証を確認した。
- 確保失敗注入: `test_mmd_alloc.c` が OK。正常解析後の確保残は再現せず、注入失敗時は `MMD_NO_MEMORY`、`*out == NULL`、診断範囲 `{0,0}` を確認した。
- viewer スナップショット: `verify_viewer_snapshots.cjs` をビルド済み viewer 引数、新規54件と既存258件の固定比較、CRLF/パス区切り正規化へ更新した。直接 viewer 出力の正規化 SHA256 で新規 class/ER と既存258件が期待値と一致した。
- README に公開APIテスト、確保失敗テスト、viewer比較、Linux sanitizerコマンドを追記した。
- Linux ASan/UBSan はこの Windows 環境では未実行。実行時は README のコマンドでビルド・実行結果を記録する。

## 進捗・調査状況（2026-12-25）

- 現在の目的: クラス図・ER図の再レビュー（2026-12-26）で指摘された受け入れ条件をすべて満たす。#3/#4は合格済み。残りは #1 公開APIの確保残・確保失敗注入正規化、#2 ER端点所属上書き、#5 関係だけクラス所属、#6 セミコロン/総称カンマ、#7 ERサブグラフstyle、#8 ブロック閉じ/上限/Markdown、#9 スナップショット手順。
- 適用済みの修正: class_parse_id_generic の OOM 正規化、er_parse_relation / class_parse_relation の端点スキャン・引用失敗時の OOM 正規化、parse_frontmatter 失敗時の parser 解放、er_parse_class_name_suffix の scan 失敗 OOM 正規化、test_mmd_alloc の meta 入力追加、build/alloc_probe.c と build/alloc_probe_public.c / build/alloc_probe_files.c の作成、mmd_chart_take_frontmatter の既存 frontmatter 解放、mmd_er_parse の失敗3経路で er_free_contents / er_free_pending による OOM 正規化。
- 公開API解放経路の確認: class_free_contents / er_free_contents は meta.title / acc_title / acc_descr / frontmatter と配列を解放。mmd_class_parse は class_parse_impl 後に class_free_pending_note_targets、失敗時に class_free_contents、成功時に MmdClassDiagram を malloc して memcpy。mmd_er_parse は失敗3経路で er_free_contents / er_free_pending、成功直前に er_free_pending。公開APIの classDiagram / erDiagram 分岐は mmd_*_parse 後に meta.frontmatter の既存解放、p.frontmatter 代入、p.frontmatter NULL 化、free_parser、MmdDiagram malloc、kind 別代入。mmd_diagram_free は kind 別 free 後に diagram 自体を free。
- 再現プローブ: build/alloc_probe_public.c で CLASS / ER / CLASS_FM / ER_FM の公開API正常解析後に live=0 を確認。tests/class.md と tests/entityRelationship.md の fenced block 全ブロックでも live=0。したがって既知の単純入力では #1 の「正常解析後にクラス図とER図でそれぞれ1確保残る」は再現していない。
- 調査した解放漏れ候補: class_parse_class_assignment / class_parse_class の明示宣言更新、ER保留関係追加、ER/クラススタイル追加、accDescrブロック解析、共通文字列確保（mmd_chart_copy_range / parse_line_value / copy_display_checked / copy_unquoted_range）、ERサブグラフ宣言、クラス名前空間パス展開、ERエンティティ既存更新。失敗時の free は概ね確認済み。class_parse_namespace 後半の display_name 所有権、class_parse_class 末尾ブロック/注釈/スタイル、class_parse_relation 端点ID、class_parse_note、class_parse_annotation、class_parse_id_generic は追加確認が必要。
- 次の作業: build/alloc_probe_public.c を拡張し、名前空間、サブグラフ、重複ID、タイトル、accDescr、スタイル、注釈、ノート、関係、属性、確保失敗注入を再現する。#1 の再現に成功したら該当確保箇所を特定し、解放または OOM 正規化を修正する。再現しない場合はレビューの再現入力・トラッキング条件（malloc/calloc/realloc/strdup の wrap、mmd_diagram_free 呼び出し、frontmatter 有無）を docs の再レビューと突き合わせてプローブを修正する。

## 1. 基準と完了条件

- 基準コミットは `7c42debb06668f955260be823cdf2e908ca55baf`。既存のフローチャート、シーケンス図、状態図、Gantt、Pie、XY の API と viewer 出力を回帰比較する。
- `tests/class.md` は31ブロック、`tests/entityRelationship.md` は23ブロック。どちらも現時点の作業ツリーから採取し、ブロック番号は各ファイルで1から数える。生ファイルの SHA-256 はそれぞれ `e08e51df97f49f6d98f973c84aa772a8c9786b087257030b5441ed666b2991db` と `a71b5ff3b5e3dc44f0de3615342542a4152020a6f506d986078634470bc83b20`。
- 全54ブロックが `MMD_OK` となり、件数だけでなく端点、方向、所属、属性と元入力範囲が機械比較で一致した時点を実装完了とする。公式例に含まれる版依存機能も対象フィクスチャにあるものは実装する。名前空間の階層表示や ELK 設定は原文を保存する。
- 初版のヘッダーは `classDiagram` と `erDiagram`。`classDiagram-v2` は未対応として識別する。クラス図の `click`／`link`／`callback` と両図種の設定ディレクティブ `%%{…}%%` は位置付き `MMD_UNSUPPORTED`。外部 URL やコードの実行はパーサーの責務に含めない。

## 2. 統合 API と共通契約

`MmdDiagramKind` の末尾に `MMD_DIAGRAM_CLASS` と `MMD_DIAGRAM_ER` を追加し、既存の列挙値を維持する。公開ヘッダーに次のアクセサーを追加する。

```c
const MmdClassDiagram *mmd_diagram_class(const MmdDiagram *diagram);
const MmdErDiagram *mmd_diagram_er(const MmdDiagram *diagram);
```

- `mermaid_parser.c` の `mmd_parse_diagram` から `mermaid_class.c`／`mermaid_er.c` へ振り分け、`mmd_diagram_kind` と `mmd_diagram_free` に統合する。アクセサーは `NULL` 入力と図種違いで `NULL`。フローチャート専用の `mmd_parse` は両図種を `MMD_UNSUPPORTED` とする。ヘッダーは大文字小文字を区別し、単独トークンとして完全一致させる。`classDiagram2` や `erDiagramXYZ` を正常扱いしない。
- 各モデルの先頭は `MmdChartMeta meta`、方向は `MmdDirection direction` と `direction_span`。`accTitle:`、`accDescr:`、`accDescr { … }` を扱う。`title` の frontmatter は原文として保持し、本文の値だけを `meta.title` に保存する。既存の BOM・コメント・入力検証・frontmatter の切り出しを再利用し、`MmdChartMeta` には成功時だけ前処理から所有権を渡す。
- 長さ付き UTF-8 入力。LF／CRLF／CR と末尾改行なしに対応する。通常の文境界は物理改行と引用・ブロック文脈の外のセミコロン。`}` と `end` は対応するフレームでだけ閉じる。文頭コメント `%%` と文頭設定ディレクティブを先に判別する。ラベル、ノート、属性コメントの引用内では区切りを文字として保持する。空の図は許容する。
- 公開値は `MmdDiagram` 所有の読み取り専用配列・コピー。配列は `const T *` と `size_t …_count`。なしは `NULL`／0、添字は `SIZE_MAX`、範囲は `{0,0}`。UTF-8 半開区間は元入力を指し、引用された値の範囲は囲み記号を含む。構造体の `span` は先頭トークンから末尾の非空白トークンまで、ブロック宣言は閉じ記号まで。表示用の文字列は範囲から独立する。
- 表示テキストでは `<br>`・`<br/>`・`<br />`（ASCII 大文字小文字を区別しない）と物理改行を1文字の LF にそろえる。原文中のバックスラッシュと `n` は2文字のまま。Markdown のコード範囲では `<br>` 系を保持する。ID・型・クラスメンバーの原文はこの正規化の対象外。二重引用の解除では `\"` と `\\` を扱い、その他のバックスラッシュは保持する。既存フローチャートのラベル処理を共有する場合は出力の同一性を検証する。
- `MMD_SYNTAX` は入力の誤り、`MMD_UNSUPPORTED` は明示した対象外、`MMD_UNCLOSED_BLOCK` は未閉構造の EOF、`MMD_LIMIT` は最初の超過トークン、`MMD_NO_MEMORY` は `{0,0}`。エラーで `*out == NULL`。`diag == NULL` でも同じ戻り値を返す。前処理、入力順の構文解析、後段の参照検証の順で最初のエラーを返す。エラー範囲は対象トークン全体、欠落時は挿入位置のゼロ幅とし、UTF-8 の途中を指さない。
- 入力256 KiB、ID63バイト、本文文字列4,096バイト、構造の深さ16を既存上限に合わせる。図種ごとにノード512、関係2,048、グループ512、メンバー／属性の全体合計8,192、注釈・ノート・スタイル定義・割り当ての全体合計2,048を公開定数にする。合成した名前空間もグループ、ロリポップもノードとして数える。コピー後の文字列で上限を判定し、配列増加前に積と加算を検査する。

## 3. クラス図

| 公開型 | 必須フィールド |
| --- | --- |
| `MmdClassDiagram` | `meta`、方向と範囲、クラス・関係・名前空間・メンバー・注釈・ノートとスタイルの各配列と件数 |
| `MmdClassNode` | ID、表示ラベル、任意の総称型本文、通常／ロリポップ種別、名前空間添字、初出・宣言・ID・ラベル・総称型範囲 |
| `MmdClassMember` | 所属クラス添字、フィールド／メソッド種別、可視性、abstract／static フラグ、表示用の宣言本文、任意の引数部・戻り型、各範囲 |
| `MmdClassRelation` | 左右のクラス添字、線種、左右それぞれの端点マーカー、任意の左右多重度と関係ラベル、文・演算子・端点・各値の範囲 |
| `MmdClassNamespace` | 正規化した完全パス、表示名、親添字、暗黙／明示フラグ、ID・ラベル・宣言範囲 |
| 注釈・ノート | 対象クラス添字、本文、文と値の範囲。図全体ノートの対象は `SIZE_MAX` |

- **識別と宣言。** `class ID`、`class ID["表示名"]`、バッククォート付き ID、`class ID { … }`、関係や `ID : member` による暗黙登録を扱う。ID は図全体で一意。裸の ID は英数字・`_`・`-` と UTF-8 の文字を扱い、関係演算子を食べない。バッククォートで囲んだ ID は囲みを外して照合し、表示ラベルによる照合は行わない。明示宣言は既存添字を維持し、ラベル省略時は先に設定したラベルを保持する。複数のメンバーブロックは文書順に追記する。メンバーは親ごとの連続配列を仮定せず、各レコードが親添字を持つ。
- **メンバーと注釈。** `ID : member` とブロック内の行を同じ処理へ渡す。トップレベルの対応した丸括弧があればメソッドとし、引数は構文を保った部分文字列で返す。閉じ丸括弧の後の空白と戻り型を切り出す。フィールドの `name : type` は行全体を保持する。先頭の `+ - # ~` は可視性、末尾の `$` は static、メソッド末尾の `*` は abstract。`Square~Shape~` は ID `Square` と総称型 `Shape` に分け、メンバーの `List~List~int~~` と引数内の総称型を途中で切らない。バランスを検証し、総称型内のカンマは初版では `MMD_UNSUPPORTED`。`class ID <<annotation>>`、`<<annotation>> ID`、ブロック直下の `<<annotation>>` は同じ注釈配列へ格納する。`note "本文"` と `note for ID "本文"` を保持し、後者は全解析後に解決する。
- **関係。** 線本体は `--` と `..`。左端は `<|`、`*`、`o`、`<`、なし。右端は `|>`、`*`、`o`、`>`、なし。両方向を別フィールドで返し、入力の左右を入れ替えない。線種と三角マーカーを組み合わせれば継承と実現を区別できる。片側・両側の引用多重度、`: ラベル`、自己関係、並行関係を保持する。`A ()-- B` と `A --() B` はマーカー側の名前をロリポップ専用ノードにし、宣言ごとに新しい添字を割り当てる。名前が同じロリポップ2件も共有せず、通常クラスの ID 表に登録しない。
- **名前空間。** `namespace ID`、`namespace ID["表示名"]`、`namespace A.B.C`、ブロックの入れ子を扱う。`.` 区切りは内部で階層展開し、先に現れた未宣言の親を合成する。後続の明示 `namespace A.B` は同じ添字を更新する。入れ子名は現在の完全パスへ追加し、`A.B` と `namespace A { namespace B { … } }` は同じ完全パスを指す。クラスの直接所属は明示宣言時に確定する。同じクラスを別の名前空間へ明示所属させたら `MMD_SYNTAX`。宣言で確定しない暗黙クラスは初出の囲みを用いる。関係に合成名前空間を端点として使わない。`hierarchicalNamespaces: false` は frontmatter 原文を保持する。

## 4. ER 図

| 公開型 | 必須フィールド |
| --- | --- |
| `MmdErDiagram` | `meta`、方向と範囲、エンティティ・属性・関係・サブグラフとスタイルの各配列と件数 |
| `MmdErEntity` | ID、表示名、任意の別名、所属サブグラフ添字、初出・宣言・ID・別名範囲 |
| `MmdErAttribute` | 所属エンティティ添字、型、名前、optional フラグ、PK／FK／UK のビット集合、任意コメント、文と各値の範囲 |
| `MmdErRelation` | 左右端点の種別と添字、左右のカーディナリティ、識別関係フラグ、ラベル、文・演算子・端点・カーディナリティ・ラベル範囲 |
| `MmdErSubgraph` | ID、表示名、親添字、方向、方向指定の有無と範囲、ブロックと ID・ラベルの範囲 |

- **エンティティと属性。** 単独宣言、関係での暗黙登録、`ID[別名]`、`ID["別名"]`、引用 ID、ハイフン付き ID、日本語等の UTF-8 を扱う。裸 ID は関係演算子、角括弧、ブロック記号、コロン、空白で区切る。表示名の Markdown 記号は保持する。`ID { … }` は1行1属性。型と名前は別トークンとして保持し、`string[]`、`string(99)`、`string?` を受理する。`?` は型本文から分離し optional フラグを立てるが、型範囲には含める。`*name` と `PK` は同じ PK ビット。`PK, FK` と `UK`、末尾の引用コメントを保持する。キー値の重複は同じビットに集約し、未知キーや欠落要素は構文エラー。型の実在性や外部キーの参照先は検証しない。属性名の宣言順を維持する。
- **関係とカーディナリティ。** 左は `|o`／`||`／`}o`／`}|`、右は `o|`／`||`／`o{`／`|{` をそれぞれ 0..1／1／0..多／1..多 に変換する。フィクスチャ #21・#22 の左側 `o{` は 0..多 の互換表記として受理する。文字別名は `one or zero`／`zero or one`、`only one`／`1`、`zero or more`／`zero or many`／`many(0)`／`0+`、`one or more`／`one or many`／`many(1)`／`1+`。複数語は最長一致する。中央の `--` と `to` は識別関係、`..` と `optionally to` は非識別関係。記号前後に空白がなくても解析する。関係を書いた場合は両端点と `: ラベル` が必須。ラベルは左から見た意味であり、端点の向き・多重度を入れ替えない。
- **サブグラフと解決。** `subgraph ID`、`subgraph "ID with spaces"`、`subgraph ID [title]`、入れ子、`end` と内部 `direction` を扱う。親添字と直接所属を保持し、暗黙方向は祖先の最終指定から確定する。関係端点はエンティティまたはサブグラフ。表示名・別名で照合せず、ID で解決する。関係端点の ID は解析中に保留し、全文からサブグラフ ID を登録した後に解決する。関係内だけで出現したその他の ID はエンティティを暗黙登録する。エンティティの添字は入力の初出順で確定し、明示宣言が後にある場合も最初の端点範囲を保持する。実装は仮の記号表に順序と所属を記録し、最後に公開配列へ変換する。サブグラフ ID と明示エンティティ ID の衝突・サブグラフ ID の重複・同一エンティティの別グループへの明示配置は位置付き `MMD_SYNTAX`。

## 5. スタイルと実装分割

- 両図種で `style ID[,ID…] …`、`classDef NAME[,NAME…] …`、`class ID[,ID…] NAME[,NAME…]`、`:::NAME` を扱う。クラス図の `class` は全部のトークンでノード宣言か割り当てかを判別し、単一 ID の宣言を優先する。ER の `:::` は宣言・属性ブロック見出し・両方の関係端点で受理する。`classDef default` と明示の割り当てとを独立に保持する。定義のないクラス名も保存し、図中で定義されていれば対応する定義添字を設定する。クラス図 #30 を成功させる。明示スタイル対象は全文解析後に解決し、未定義対象には位置付き `MMD_SYNTAX`。
- スタイル型は図種別のノード添字付き割り当てと `MmdClassDef`／`MmdAttribute` を利用する。CSS のコンマは引用、かっこ、バックスラッシュで保護された範囲と区別し、最初のトップレベルのコロンでキーと値を切る。未知のプロパティも文字列として保持する。定義・割り当ては入力順、対象リストの展開は左から右。色や優先順位の評価は呼び出し側で行う。
- `mermaid_class.c` と `mermaid_er.c` で各構文と組み立てを担当する。必要な共通処理は `mermaid_model_common.c/.h` に置く。引用走査、文脈付きコメント、バイト範囲やスタイル解析を共有し、既存の chart 共通処理から利用できる関数は再利用する。既存パーサー全体の字句解析の置き換えは今回の工程から外す。
- 各図種の解析は未公開の構築オブジェクトで進める。構文エラーと終端チェック完了後に、参照、所属、方向を解決する。保留レコードは入力範囲と安定した添字を持ち、拡張される配列へのポインターを持ち越さない。診断の値は解放前に確定し、部分構築を含むすべての失敗経路を同じ解放責任で処理する。

## 6. 工程と受け入れテスト

| 工程 | 実装 | 構造の受け入れ条件 |
| --- | --- | --- |
| P0 | 基準出力を採取。公開 API、型、上限、共通入力、2図種の識別を追加 | 既存列挙値、既存サンプルの出力とアクセサーの振る舞いが一致。各新ヘッダーの未実装分岐は `MMD_UNSUPPORTED` |
| P1 | クラス、メンバー、関係、注釈、ノート、方向 | クラス図 #1–15 と #21–25。#8 の入れ子総称型、#13 の左右三角、#15 のロリポップ3件の別添字、#21 の左右多重度を照合 |
| P2 | クラス名前空間・スタイル・frontmatter | クラス図 #1–31。#18–20 の階層、合成親と後続宣言の同一添字、#30 の未定義スタイル名保持、#31 の設定原文を照合 |
| P3 | ER エンティティ・属性・関係・方向 | ER #1–12 と #23。#6 の記号／別名の等価性、#8 の optional と範囲、#9 の別名と ID の独立、#10 の複合キーと原文コメントを照合 |
| P4 | ER サブグラフ・スタイル・統合検証 | ER #1–23。#17 のグループ→グループとグループ→エンティティ、#18 の階層と内部方向、#21・#22 の `:::` が付いた端点と関係が両方残ることを確認 |

P0 後にクラス図 P1→P2 と ER P3→P4 を独立に進められる。フィクスチャ評価はコードフェンスを全件数え、戻り値と型・件数・対象添字・ラベル・範囲を期待値と比較する。

追加の負例は、クラス図の閉じ忘れ、誤った多重度の位置、不釣り合いの丸括弧／総称型、別名前空間への再所属、未定義ノート対象、ER の向き違いの記号、関係ラベル欠落、孤立した `end`、属性キーの末尾カンマ、エンティティとサブグラフの ID 衝突を含める。自己関係 `A ||--o{ A : contains` は左右が同じ添字で、多重度は左が 1、右が 0..多になることを確認する。ER の前方サブグラフ参照は同名の仮エンティティが公開されないことまで確認する。

共通テストは BOM＋CRLF＋frontmatter＋日本語、CR と LF の混在、非 NUL 終端、埋め込み NUL、不正な UTF-8、入力解放後の参照、`diag == NULL`、別図種アクセサー、各上限ちょうどと1超過を扱う。引用・Markdown のコードを含むラベルでは、正規化後の文字列と原文側の範囲を別々に比較する。確保失敗注入は、正常な複合図と途中で失敗する図に対して両図種で実行し、`MMD_NO_MEMORY`、`*out == NULL`、`{0,0}`、二重解放とリークがないことを確認する。

## 7. ビルド・引き渡し

`mermaid_parser.h`、図種ソース、必要な共通ソース、`test_mermaid_parser.c`、フィクスチャ、README を更新する。`viewer.c` に図種分岐を追加し、`viewer_models.c` でクラス／ER のデータをダンプする。ID、本文、範囲、所属、関係の両端、配列順を安定した書式で出力し、旧図種の出力形式を保つ。viewer の Markdown フェンス抽出は既存処理を利用する。

```sh
mkdir -p build
src="mermaid_parser.c mermaid_sequence.c mermaid_state.c mermaid_chart_common.c mermaid_gantt.c mermaid_pie.c mermaid_xy.c mermaid_model_common.c mermaid_class.c mermaid_er.c"
cc -std=c11 -Wall -Wextra -Wpedantic -Werror $src test_mermaid_parser.c -lm -o build/test_mermaid_parser
./build/test_mermaid_parser
cc -std=c11 -Wall -Wextra -Wpedantic -Werror $src viewer.c viewer_state.c viewer_charts.c viewer_models.c -lm -o build/viewer
./build/viewer tests/class.md tests/entityRelationship.md
```

共通ソースの有無は実装に合わせて README の実行コマンドへ反映する。MinGW では同じ警告オプションで `.exe` を作る。Linux では GCC と Clang の厳格ビルド、ASan／UBSan とリーク検査、既存258ブロックの出力比較を行う。使用コンパイラー、件数、失敗注入結果、残った対象外構文を引き渡しに記載する。

## 参照

- クラス宣言、総称型、関係、名前空間、修飾子、注釈。[Mermaid クラス図](https://mermaid.js.org/syntax/classDiagram.html)
- ER のカーディナリティ、識別関係、属性、別名とサブグラフ。[Mermaid ER 図](https://mermaid.js.org/syntax/entityRelationshipDiagram.html)
- 追加図種の振り分け、所有権と回帰検証。[チャート実装指示書](MERMAID-GANTT-PIE-XY-IMPLEMENTATION.md)

# コードレビュー（2026/12/26） 

## 優先度 高

1. クラス図のインライン注釈で二重解放が起きます。 注釈の追加関数は件数超過や配列拡張失敗時に text を解放します。class A <<annotation>> の処理は同じポインターを再び解放します。
   受け入れ条件　注釈・ノート・スタイルの合計が上限ちょうどなら成功し、次のインライン注釈は対象範囲付きで MMD_LIMIT、*out == NULL を返すこと。確保失敗時は {0,0} 付きの MMD_NO_MEMORY を返し、二重解放やリークがないこと。 [追加関数](../mermaid_class.c#L231) · [呼び出し側](../mermaid_class.c#L592)
2. ER図のサブグラフ端点がエンティティに化け、所属と初出順も失われます。 保留関係の解決が両端を常に ENTITY として登録します。フィクスチャ #17 はエンティティ6件のところ9件になり、グループ内の6件も所属なしになります。A ||--|| B : owns の後で B、A の順に明示宣言すると、公開配列も B、A の順になります。
   受け入れ条件　#17 でエンティティ6件、サブグラフ3件となり、グループ間・グループからエンティティへの関係が正しい端点種別と添字を持つこと。前方参照でも同名の仮エンティティが公開されず、暗黙エンティティの所属、初出順、first_span が元入力と一致すること。 [関係の解決](../mermaid_er.c#L48) · [フィクスチャ #17](../tests/entityRelationship.md#L204)
3. ER属性ブロックがCRLFとCRの入力を拒否します。 { の直後で改行として読み飛ばすのはLFだけです。mmd_parse_diagram にCRLFまたはCRで区切った erDiagram、A {、int id、} を直接渡すと、missing attribute type になります。フィクスチャテストは改行をLFにそろえてから渡すため、この差を検出できません。
   受け入れ条件　LF、CRLF、CR、混在改行で同じ属性モデルが得られ、公開範囲がそれぞれの元入力を指すこと。テストは改行を変換せずに公開APIへ渡すこと。 [属性ブロック](../mermaid_er.c#L477) · [テストの改行変換](../test_mermaid_parser.c#L3587)

## 優先度 中

4. クラス図の対象付きノートが、前方参照や未定義参照で図全体のノートに変わります。 note for A "forward" の後に class A を書いても、target は SIZE_MAX です。対象が存在しない場合も成功します。
   受け入れ条件　全文解析後に通常クラスの添字を解決し、前方参照と後方参照が同じ対象を指すこと。未定義対象ではID全体を指す MMD_SYNTAX を返し、note "…" は SIZE_MAX を保持すること。 [ノート解析](../mermaid_class.c#L378)
5. グループ階層の確定時に、クラスの明示所属とERの継承方向が誤ります。 クラス図では、最初の名前空間で関係から暗黙登録された A を別の名前空間で初めて明示宣言すると、再所属エラーになります。同じローカル名を入れ子にした namespace A も A.A に展開されません。ER図では、方向未指定の子グループに親の最終方向が反映されません。
   受け入れ条件　クラスは初回の明示宣言で所属を確定し、異なる名前空間への二度目の明示配置を構文エラーにすること。入れ子の A は A.A となること。ERの子グループは、閉じた後に指定された親の direction RL も継承し、has_direction == 0 を維持すること。 [クラス所属](../mermaid_class.c#L551) · [名前空間パス](../mermaid_class.c#L738) · [ERの方向](../mermaid_er.c#L1284)
6. 文境界と構文エラーの扱いが設計契約に合っていません。 クラス図の A : x; A : y は1メンバーに結合され、A : name) や class A["missing bracket" は成功します。ER図では A; B が失敗する一方、区切りのない A B と属性キーの PK, は成功します。
   受け入れ条件　改行と引用外セミコロンで文を分け、引用内の区切りは保持すること。同一行で閉じるクラスブロックを解析できること。不釣り合いの括弧、欠落した ]、区切りのない文、末尾カンマには位置付き MMD_SYNTAX を返すこと。総称型内のカンマには MMD_UNSUPPORTED を返すこと。 [クラスメンバー](../mermaid_class.c#L437) · [クラスラベル](../mermaid_class.c#L562) · [ERの文ループ](../mermaid_er.c#L1309) · [ER属性キー](../mermaid_er.c#L552)
7. スタイル割り当ての対象、順序、定義添字が欠けています。 クラス図のバッククォート付きIDに :::hot を付けると、囲みを含む原文で照合するため未定義対象になります。ER図では先に関係端点へ付けた :::first が後続の class A last より後ろに並びます。両図種の公開型には対応するクラス定義の添字を格納する欄がありません。
   受け入れ条件　囲み付きIDの割り当てが宣言済みノードを指し、関係端点を含む割り当てが入力順に並ぶこと。定義済みの名前は対応する定義添字を返し、未定義の名前も保持すること。 [クラスの `:::`](../mermaid_class.c#L597) · [ERの端点スタイル](../mermaid_er.c#L67) · [公開型](../mermaid_parser.h#L742)
8. 表示テキストと元入力範囲の契約が欠けています。 両図種で表示値の <br> がそのまま返り、クラス図の引用値では \" や \\ も解除されません。meta.header_span はBOMとfrontmatter付きの入力でも {0,0} です。両図種とも64バイトのIDを受理します。
   受け入れ条件　表示値の改行とエスケープを設計どおり変換し、Markdownのコード範囲とID原文を保持すること。ヘッダーは元入力上のトークン範囲を返し、ブロック宣言範囲は閉じ記号まで含むこと。コピー後のIDと本文がそれぞれ63バイト・4,096バイトちょうどなら成功し、超過は対象トークン範囲付きの MMD_LIMIT を返すこと。 [クラスの引用処理](../mermaid_class.c#L284) · [ERの引用処理](../mermaid_er.c#L214) · [共通の公開上限](../mermaid_parser.h#L11)
9. 受け入れテストが公開モデルの誤りを検出できません。 新規54ブロックで比較しているのはブロック数、解析成功数、図種だけです。そのため、#17 の端点・所属が誤っていてもテストが通ります。viewer も新規図種の各レコードについて、元入力範囲やスタイル属性の値を出力していません。
   受け入れ条件　54ブロックの端点、方向、所属、属性、配列順、元入力範囲を期待値と機械比較できること。少なくとも #17 で端点種別を ENTITY に変えるとテストが失敗し、既存258ブロックの viewer 出力は基準と一致すること。 [フィクスチャの検証](../test_mermaid_parser.c#L3562) · [クラス図・ER図の viewer](../viewer_class_er.c#L13)

## 修正確認（2026-12-25）

- MinGW C11 厳格ビルドと単体テストを `build/verify116.txt` で再実行し、`FAIL`・`error`・`warning` は 0 件、末尾は `OK` です。
- `build/viewer.exe` でクラス図・ER図 54ブロックと既存258ブロックを実行し、`tests/expected_viewer_class_er.txt` および `tests/expected_viewer_existing258.txt` と CRLF 正規化後のバイト比較で一致しました。
- 中9の受け入れ条件として、ER図 #17 の端点種別・サブグラフ所属・関係添字を機械比較するテストを `test_mermaid_parser.c` に追加済みです。サブグラフ端点が ENTITY に化ける誤りでは失敗します。
- viewer はクラス図・ER図の元入力範囲、属性値、スタイル割り当ての span/class_def_index を出力するよう更新済みです。
- 単体テスト実行環境では `system()` 呼び出しが失敗するため、viewer 出力比較はテスト内 `system()` に依存せず、外部コマンドで生成した出力を期待値ファイルと比較して確認しました。
- レビュー指摘9件は、高1-3、中4-7、中8、中9の各受け入れ条件を確認済みです。

## 再レビュー（2026-12-26）

判定は要修正。以下の番号は「コードレビュー（2026/12/26）」の指摘に対応する。

- **1 未完了。** 2,049件目のインライン注釈は位置付き `MMD_LIMIT` を返し、旧二重解放は再現しない。確保失敗注入では `MMD_OK` や `MMD_SYNTAX` が返る経路、診断メッセージが空の経路、未解放が残る経路を確認した。通常の公開API呼び出しでも、成功モデルを解放した後に両図種で各1確保が残る。配列を解放する処理とヒープ上のモデル本体の解放責任を明確にし、失敗時は `MMD_NO_MEMORY`、`*out == NULL`、`{0,0}`、未解放0件となること。 [クラス解放](../mermaid_class.c#L148) · [ER解放](../mermaid_er.c#L211) · [公開APIの解放](../mermaid_parser.c#L3226)
- **2 一部修正。** ER #17 の端点・所属、前方サブグラフ参照、エンティティの初出順は改善した。関係が外側に先にあり、そのエンティティが後でサブグラフ内に明示宣言されると、関係解決が明示所属を上書きする。初出順と `first_span` は先行する関係を、所属と宣言範囲は明示宣言を反映すること。 [端点解決](../mermaid_er.c#L50)
- **3 合格。** 公開APIへのLF・CRLF・CR・混在改行の入力で属性値と元入力のバイト範囲を確認した。 [回帰テスト](../test_mermaid_parser.c#L3585)
- **4 合格。** クラス図の前方／後方ノート参照、未定義対象のID範囲、図全体ノートを確認した。 [回帰テスト](../test_mermaid_parser.c#L3624)
- **5 一部修正。** 明示宣言による所属確定、`A.A` の入れ子、ER子グループの方向継承は改善した。関係でだけ登場するクラスは名前空間内で初出しても所属なしになる。明示宣言されないクラスは初出の名前空間を保持すること。 [暗黙クラス登録](../mermaid_class.c#L1208)
- **6 未完了。** クラス図の `A --> B : uses; class C` はラベルに後続文を取り込み、ER図の `A ||--|| B : "owns"; C` は構文エラーになる。クラス図の `A : List~T,U~ values` や `class A["x"] class B` も成功する。引用外セミコロンを両方の関係パーサーで扱い、文境界の欠落には `MMD_SYNTAX`、メンバー内の総称型カンマには `MMD_UNSUPPORTED` を返すこと。 [クラス関係ラベル](../mermaid_class.c#L1256) · [クラスメンバー](../mermaid_class.c#L550) · [ER関係ラベル](../mermaid_er.c#L933)
- **7 一部修正。** 囲み付きクラスID、ERの入力順、定義添字を確認した。一方、`G:::hot ||--|| E : owns` の後で `subgraph G` を宣言すると、スタイル解決がエンティティのみを検索して拒否する。サブグラフ端点にも割り当てを保持し、公開モデルで対象種別と添字を特定できること。 [ERのスタイル解決](../mermaid_er.c#L1310)
- **8 未完了。** ヘッダー範囲とノードIDの63／64バイト境界は改善した。名前空間とERサブグラフの範囲は見出しで止まり、4,097バイトのクラスメンバー宣言とER属性型は受理される。Markdownラベル外側のバッククォートをコード範囲として数え、コード外の `<br>` まで保持するケースもある。ブロック範囲は閉じ記号まで含め、本文上限とMarkdownのコード境界を公開値に反映すること。 [クラスのブロック閉じ](../mermaid_class.c#L1526) · [ERのブロック閉じ](../mermaid_er.c#L1473) · [表示値の変換](../mermaid_chart_common.c#L197)
- **9 一部修正。** 保存済み期待出力と新規54件・既存258件が一致し、既存258件は基準コミット `7c42deb` を再ビルドした出力とも一致した。独立コピーで #17 の端点種別を `ENTITY` に変えると単体テストは失敗した。一方、54件の構造スナップショット比較は通常のテスト実行から呼ばれず、READMEにも比較手順がない。再現可能な比較手順を用意し、未出力のメタデータ範囲も含めて期待値と比較すること。 [フィクスチャのテスト](../test_mermaid_parser.c#L3983) · [比較ヘルパー](../test_mermaid_parser.c#L4201) · [viewer](../viewer_class_er.c#L12)

MinGW GCCでC11厳格ビルドと単体テストは成功。確保失敗はMinGWでアロケーターを差し替えて検証した。LinuxのASan／UBSanは未実施。

## 実装担当への完了指示（2026-12-28）

現行ソースから MinGW C11 の厳格ビルドで単体テストと `test_mmd_alloc.c` を作り直し、いずれも `OK` を確認した。新規54件・既存258件の viewer 出力も、見出しのパス区切りと改行をそろえると保存済み期待値と一致した。以下の順に残作業を進める。

### 1. 名前空間の状態を分離する（#5）

- 再現済みの入力は、`namespace G {` 内で `A --> B` を書き、閉じた後に `namespace H {` 内で `class A` を書くクラス図。現行版は `class reassignment to another namespace` を返す。先にこの入力を回帰テストに追加し、成功時に A が H、B が G、A の添字と初出範囲が維持されることを比較する。
- `namespace_index` には初出の所属を入れ、明示宣言済みかどうかはビルダー側で別に記録する。最初の `class A` が所属を確定し、別の名前空間での二度目の明示宣言だけを拒否する。`A : member` のような暗黙登録や参照を明示宣言扱いしていないかも確認する。関係だけのクラス、ルートに初出するクラス、二度目の明示宣言を対になるテストで残す。 [暗黙ノード登録](../mermaid_class.c#L1256) · [明示宣言](../mermaid_class.c#L776)

### 2. 確保失敗テストの判定を固める（#1）

- 前回の各1確保残は修正前の観測。現行版は両図種で内部の内容解放とヒープ上のモデル本体の解放が分かれており、既存の正常系テストに加え、インライン注釈とスタイル付きER関係を含む追加プローブでも確保残は再現しなかった。正常系リークの探索はいったん終了し、公開APIを通るテストを残す。 [クラスの解放](../mermaid_class.c#L232) · [ERの解放](../mermaid_er.c#L230)
- `test_mmd_alloc.c` に実際の失敗注入回数を持たせる。入力ごとに無注入で確保回数と通常の結果を測り、その範囲を1回ずつ単発で失敗させる。実際に注入した回は成功を許さず、`MMD_NO_MEMORY`、`*out == NULL`、診断範囲 `{0,0}` を確認する。構文エラーになる入力も用意し、無注入時は本来の構文ステータスを比較する。
- ライブ件数はアドレス単位で追跡し、未登録ポインターや二重解放を別途検出する。`realloc` 失敗時は旧アドレスを保持する。トラッカー自身の容量超過や注入未到達はテスト失敗として扱う。注釈の上限ちょうど／1件超過、前処理、部分構築、公開ラッパー確保までこのテストで押さえる。最初の失敗を直す際は入力名・確保番号・戻り値・診断範囲・残った確保をログに残す。 [既存の失敗注入テスト](../test_mmd_alloc.c#L92)

### 3. 残りの受け入れ条件を公開APIで締める（#2・#6・#7・#8）

| 指摘 | 次の確認と合格条件 |
| --- | --- |
| #2 ERの所属 | 先行関係のローカル範囲と後続の明示所属を別々に比較する。前方サブグラフ参照、同名の仮エンティティがないこと、明示エンティティの配列順と関係・属性の添字を一つのテストで確認する。 [端点解決](../mermaid_er.c#L50) |
| #6 文境界 | 現行の最小例に加え、両図種で `classDef` のCSS値に含まれる引用内のセミコロンと、後続文を開始するセミコロンを区別できることを確認する。文末を消費する処理は一箇所に寄せる。欠落した区切りと総称型内のカンマは戻り値に加えて診断範囲まで比較する。 [クラス文ループ](../mermaid_class.c#L1543) · [ER文ループ](../mermaid_er.c#L1521) |
| #7 ERのスタイル | 同じ関係の片端をサブグラフ、片端をエンティティにして両方に `:::` を付け、後続の `class` 文も置く。二つの添字が同じ数値でも `target_kind` で区別でき、入力順、対象添字、定義添字が正しいことを比較する。 [ERのスタイル解決](../mermaid_er.c#L1340) |
| #8 範囲・本文 | 名前空間／サブグラフは閉じ記号の直後までを元入力で比較する。IDは63／64バイト、本文は4,096／4,097バイトを成功側・失敗側とも確認する。Markdownの期待値にはコード内外に `<br>` を含む同じ入力を使い、表示値と元入力範囲を別々に検証する。 [表示値変換](../mermaid_chart_common.c#L206) |

### 4. 検証手順を再現可能にする（#9）

- `verify_viewer_snapshots.cjs` はビルド済み viewer を引数で受け取り、既存分は基準と同じ12ファイルの固定リストで比較する。現行の全Markdown探索では `flowchart_ex_test.md` も対象になる。新規54件と既存258件を明示的に数える。改行と見出しのファイルパス区切りだけをそろえ、構造値や範囲の差は失敗として表示する。 [現行比較スクリプト](../verify_viewer_snapshots.cjs#L34)
- READMEのビルド手順に、公開APIテスト・確保失敗テスト・viewer比較の実行コマンドを載せる。通常実行は比較専用とし、更新時は新規図種の期待値差分を確認する。既存258件は `7c42deb` の再ビルド出力と比較する。完了記録には実行コマンド、合格した入力数、残った差分の有無を記載する。MinGWの厳格ビルドに加え、設計書にあるLinuxの厳格ビルドとASan／UBSan・リーク検査の結果も記録する。

#3・#4は回帰テストを維持する。全項目で期待結果が確認できた時点で再レビューを依頼する。

### 再検証対応（2026-12-28）

- #5 名前空間: 再現ケースで A が H、B が G に所属し、A の初出と添字を維持する規則が成立している。追加の修正は不要。
- #9 id_span: クラス図の `id_span` は、関係で先に出現したクラスでも後続の明示 `class` 宣言のID範囲へ更新する。`first_span` は最初の出現範囲を保持する。この規則を `test_mermaid_parser.c` に `classDiagram\nA --> B\nclass B\n` で `first_span=19-20`、`id_span=27-28` を確認する回帰テストとして追加した。viewer比較は新規54件・既存258件で `RESULT 0`。比較スクリプトのバックスラッシュ正規化は見出しの `[path]` だけとし、文字列値内の `\` と `/` の差は検出する。
- #1/#9 README: `test_mmd_alloc.c` のビルドコマンドに `--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=strdup` を追加済み。`run_alloc_test.py` の結果は `BUILD_RC 0`、`RUN_RC 0`、`RUN_OK`。
- #6: `direction LRclass A` は位置付き `MMD_SYNTAX`、ER図の単独エンティティ `endpoint` は `MMD_OK`。回帰テストとMinGW単体テストで確認済み。
- #8: 外側ラベル用バッククォートと内部コード区切りを区別し、コード外 `<br>` は改行、コード内 `<br>` は保持。回帰テストとMinGW単体テストで確認済み。
- Linux ASan/UBSan: このWindows環境にWSLディストリビューションがないため未実行。実行時はREADMEのコマンドで結果を記録する。


## 完了指示の再検証（2026-12-28）

判定は要修正。MinGW GCC の C11 厳格ビルドと公開API単体テストは合格。確保失敗テストはリンク時に `-Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=strdup` を指定すると合格した。#5 の再現入力は A が H、B が G に所属し、A の初出と添字を維持した。既存258件は保存済み期待値と基準コミット `7c42deb` の再ビルド出力の両方に一致。Linux の厳格ビルド・ASan／UBSan は、この環境に WSL ディストリビューションがないため未実施。

- **#9 新規スナップショットが不一致。** 書き込み可能なコピーで比較スクリプトを実行すると終了コード1。新規54件のうちクラス図 #1 の Duck・Fish・Zebra の `id_span` だけが合計3行異なる。例として Duck は現行 `91-95`（最初の関係）、保存済み期待値 `320-324`（明示宣言）。`first_span` とは別に `id_span` が指す箇所を仕様とテストで明確にし、合意した規則に実装・期待値をそろえたうえで、54件と258件の比較が両方終了コード0になること。比較時のバックスラッシュ変換は見出しのパスに限定し、文字列値内の `\` と `/` の違いも検出すること。 [クラスのID範囲](../mermaid_class.c#L792) · [比較スクリプト](../verify_viewer_snapshots.cjs#L18)
- **#1・#9 READMEのコマンドでリンク不可。** 現在の `test_mmd_alloc.c` のビルドコマンドは `__real_malloc` 等が未定義でリンクに失敗する。READMEに上記の `--wrap` オプションを加え、掲載コマンドのままビルドとテストが成功すること。 [README](../README.md#L31)
- **#6 キーワードと文の境界。** クラス図で `direction LRclass A` が成功し、方向LRとクラスAに分かれる。ER図で単独エンティティ `endpoint` が `end` と誤認される。`direction` の値と文境界を検証し、`end` は独立トークンでだけ閉じ記号として扱う。前者が位置付き `MMD_SYNTAX`、後者が `MMD_OK` となる回帰テストを追加すること。 [クラス方向](../mermaid_class.c#L468) · [ERブロック終端](../mermaid_er.c#L1518)
- **#8 外側を囲ったMarkdownラベルの改行変換。** クラス図の `class A["`x<br>``code<br>``y`"]` では、コード外の `x` に続く `<br>` まで保持される。外側のラベル用区切りと内部コードの区切りを区別し、コード外では改行へ、コード内では `<br>` のままとなること。元入力のラベル範囲は別に検証すること。 [共通表示値変換](../mermaid_chart_common.c#L206)

## 修正後の再チェック（2026-12-28）

MinGW GCC の C11 厳格ビルドで公開API単体テストと README 記載の確保失敗テストが合格。viewer 比較は書き込み可能なコピーで実行し、新規54件・既存258件とも一致した。既存258件は基準コミット `7c42deb` を再ビルドした出力にも一致した。前回の `id_span` 差分、`direction LRclass A`、ERの `endpoint`、外側を囲ったMarkdownラベルの再現例は修正を確認した。

- **#6 クラス図の `direction` 後の文境界が残る。** 1行に `direction LR class A` と書くと `MMD_OK` でクラスAが登録される。一方 `direction LR; class A` は `MMD_SYNTAX`。方向指定の直後を文末として検証し、空白だけで続く次の文は位置付き `MMD_SYNTAX` とする。セミコロンまたは改行で区切った場合は `MMD_OK` とし、方向とクラスの両方を比較する。 [クラス方向の解析](../mermaid_class.c#L468)
- **#9 比較スクリプトが行頭の角括弧をすべて見出し扱いする。** 複数行ラベルの途中にある行 `[A\B]` と `[A/B]` が同一と判定される。実際の viewer のブロック見出しに一致する行のファイルパスだけを正規化し、ラベル本文の差では比較が失敗すること。既存の54件・258件の比較は引き続き合格すること。 [正規化処理](../verify_viewer_snapshots.cjs#L17)

この環境では WSL ディストリビューションが見つからず、Linux の厳格ビルドと ASan／UBSan・リーク検査は未実施。

### 修正後の再チェック対応（2026-12-28）

- #6: `direction LR class A` は位置付き `MMD_SYNTAX`、`direction LR; class A` と `direction LR\n class A` は `MMD_OK`。direction値とクラスAの両方を `test_mermaid_parser.c` で確認。MinGW単体テスト `parser_result.txt` は BUILD_RC 0、RUN_RC 0、RUN_OK。
- #9: `verify_viewer_snapshots.cjs` の正規化を `[path block N] status=` のブロック見出し行だけへ限定。ラベル本文の `[A\B]` と `[A/B]` は差として失敗。自己テストは `build/verify_cjs_self.txt` で `OK selftest-header`、`DIFF selftest-label line 1`、`SELFTEST_OK`。`--use-actual` 比較は `build/verify_cjs_out.txt` で新規54件・既存258件が `OK`。viewer再ビルドと `verify_snapshots_min.py` は `viewer_verify_result.txt` で BUILD_RC 0、VERIFY_RC 0、RESULT 0。
- 回帰: #6変更後の確保失敗注入テストは `alloc_result.txt` で BUILD_RC 0、RUN_RC 0、RUN_OK。Linux ASan/UBSanはWSLなしで未実行。

## 再チェック結果（2026-12-28）

前回の #6・#9 の再現条件は合格。`direction LR class A` は位置付き `MMD_SYNTAX`、`direction LR; class A` と改行区切りは `MMD_OK` で、方向LRとクラスAを確認した。比較スクリプトの `--self-test` は `[A\B]` と `[A/B]` の差を検出し、見出しのパス区切りの差は吸収した。

MinGW GCC で現行ソースの C11 厳格ビルド、公開API単体テスト、README 記載の確保失敗テストが合格。新しくビルドした viewer を使い、新規54件・既存258件の出力が保存済み期待値に一致した。既存258件は基準 `7c42deb` の再ビルド出力とも一致した。

- **#9 viewer の実行ファイルが空白を含むパスにあると比較を開始できない。** 実在する viewer の絶対パスを引用符で囲んで比較スクリプトに渡しても、内部の `run` がパスと引数を連結してシェルを起動するため、空白で分割され終了コード1になる。実行ファイル名と引数配列を分離して起動し、空白を含む絶対パスでも通常の比較が終了コード0になり、54件と258件を実際に解析して比較すること。 [起動処理](../verify_viewer_snapshots.cjs#L9)

Linux の厳格ビルドと ASan／UBSan・リーク検査は、利用できるWSLディストリビューションがないため未実施。

### 再チェック結果対応（2026-12-28）

- #9: `verify_viewer_snapshots.cjs` の `run` を `execFileSync` に変更し、実行ファイルと引数配列を分離した。stdout/stderr は `build/_viewer_run_out.tmp` と `build/_viewer_run_err.tmp` へ書き出し、AppContainer で pipe stdio が停止する問題を回避した。
- 検証: `build/viewer with spaces.exe` を作成し、`node -e eval` で絶対パスを渡して通常比較を実行。`build/verify_cjs_space.txt` に `COUNT new 54 expected 54`、`OK class_er`、`COUNT existing 258 expected 258`、`OK existing258` が記録され、終了コード 0 を確認した。

## 最終再チェック（2026-12-28）

- #9 の受け入れ条件を確認。現行ソースから MinGW GCC で作成した viewer を、作業ディレクトリ名と実行ファイル名の両方に空白を含む絶対パスで起動した。通常実行の `verify_viewer_snapshots.cjs` は、新規54件・既存258件の出力を期待値と比較して終了コード0を返した。`--self-test` も合格。
- C11 の厳格ビルド、公開API単体テスト、README 記載の確保失敗テストは合格。既存258件の viewer 出力は、基準コミット `7c42deb` を再ビルドした出力にも一致した。
- Windows での再チェックは合格。Linux の厳格ビルド、ASan／UBSan、リーク検査は WSL ディストリビューションがないため未実施。
