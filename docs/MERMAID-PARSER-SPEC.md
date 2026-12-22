# PDFNitas向け Mermaid Cパーサ仕様案

Markdownの `mermaid` コードブロックから、PDFNitasで図形の位置とラベルを調整できるフローチャートを生成する。初版の互換範囲をこの文書で固定し、パーサはMarkdown取込に先行して単体実装・検証できるようにする。

## 責務の境界

| 段階 | 入力 | 出力 |
| --- | --- | --- |
| Markdown取込 | Markdown文書 | コードフェンスを除いた本文と、元文書への位置対応表 |
| Mermaid Cパーサ | UTF-8のフローチャート本文1件 | 方向、ノード、辺、ラベルとソース範囲、または診断1件 |
| 図のレイアウト | グラフ、使用書体と文字計測、ページの有効幅・高さ | 図形・折れ線・ラベルの配置をポイント単位で表した結果 |
| Markdown取込とPDF合成 | 配置結果 | 台紙PDFと `.pde.json` の組、既存の合成処理によるPDF |

パーサの実行時依存はC11と標準Cライブラリを基本とする。公開インターフェースはWin32、PDE、フォント、座標、ブラウザに依存しない。入力をデータとして処理し、ファイルアクセスやURL取得、スクリプト実行を行わない。独立したリポジトリから移植できるよう、公開ヘッダーとCソース、UTF-8のテスト用入力を配布単位とする。既存文法を採用する場合は、実行時依存・ライセンス・エラー回復の扱いを確認し、以下の契約をアダプターで満たす。[Mermaid公式のフローチャート構文](https://mermaid.js.org/syntax/flowchart.html)・[C生成物を含むTree-sitter文法の候補](https://github.com/pappasam/tree-sitter-mermaid)

## 対応構文 v1

| 要素 | 対応範囲 |
| --- | --- |
| ヘッダー | `flowchart` または `graph` に続けて `TB`、`TD`、`BT`、`LR`、`RL`。`TD` は `TB` に正規化。方向は必須で、大文字・小文字を区別する |
| ノードID | `[A-Za-z_][A-Za-z0-9_]*`。バイト列の完全一致で照合し、小文字の `end` と非対応文の先頭キーワードは予約する |
| ノード | `A`、`A[ラベル]`、`A(ラベル)`、`A{ラベル}`、`A((ラベル))`。形状は順に既定の矩形・矩形・角丸矩形・ひし形・円 |
| 辺 | `-->` は矢印、`---` は矢印なし。どちらも直後に `\|ラベル\|` を指定できる。`A -- ラベル --> B` と `A -- ラベル --- B` も受理する |
| 連鎖 | `A --> B --> C` を入力順の2辺に展開。孤立ノード、複数の連結成分、平行辺、自己ループ、サイクルを保持する |
| 文の区切り | LF、CRLF、またはラベル外の `;`。ノードに続く辺演算子とその接続先は次の行にも書ける。セミコロンは連鎖を終了する。空行と、先頭の空白に続く `%%` で始まるコメント行を許可する。`%%{` は設定ディレクティブとして扱う |

ラベルはUTF-8の単一行。引用なしでは外側のASCIIスペースとタブを除き、ノードの構文区切り `[](){}|"` はラベル内で使えない。`A["承認 (一次)"]` や `A -->|"はい; 次へ"| B` のように二重引用符で囲むと、区切り文字と前後の空白を保持する。引用内は次の `"` で終了し、バックスラッシュは通常の文字として扱う。空ラベルは受理し、ラベルを省略した辺と区別する。空でない本文でもヘッダーだけなら図として扱わず、EOF位置に構文エラーを返す。

ノードは最初の出現で登録する。初出が `A` ならIDを表示ラベルに使う。同じIDにラベル付きの形状指定が再度現れた場合は最後のラベルと形状を使い、後続の裸のIDは従来の指定を保持する。`A---oB` と `A---xB` は特殊な辺として非対応にし、`A--- oB` と `A--- xB` は通常のノードへの接続として扱う。

`subgraph`、内部 `direction`、`&` による一括接続、点線・太線・双方向・長さ指定付きの辺、エッジID、`@{…}`、`style`、`classDef`、`class`、`linkStyle`、`click`、HTMLラベル、MermaidのMarkdown文字列・エンティティ、フロントマター、設定ディレクティブ、シーケンス図など他の図種は初版の対象外とする。非対応構文を検出したブロックは全体を失敗とし、部分図の生成やスタイルの黙示的な破棄を避ける。辺の演算子は最長一致で判定し、`A ----> B` の先頭を `---` として消費しない。[Mermaid公式構文と記法上の注意](https://mermaid.js.org/syntax/flowchart.html)

## 公開Cインターフェース案

```c
#include <stddef.h>

typedef enum {
    MMD_OK = 0, MMD_INVALID_ARGUMENT, MMD_INVALID_UTF8,
    MMD_SYNTAX, MMD_UNSUPPORTED, MMD_LIMIT, MMD_NO_MEMORY
} MmdStatus;

typedef enum { MMD_TB, MMD_BT, MMD_LR, MMD_RL } MmdDirection;
typedef enum {
    MMD_RECT, MMD_ROUNDED_RECT, MMD_DIAMOND, MMD_CIRCLE
} MmdShape;
typedef enum { MMD_LINE, MMD_ARROW } MmdEdgeKind;

typedef struct { size_t begin, end; } MmdSpan;

typedef struct {
    const char *id;
    const char *label;
    MmdShape shape;
    MmdSpan first_span;
    MmdSpan definition_span;
} MmdNode;

typedef struct {
    size_t from, to;
    MmdEdgeKind kind;
    const char *label;
    MmdSpan span;
} MmdEdge;

typedef struct {
    MmdDirection direction;
    const MmdNode *nodes;
    size_t node_count;
    const MmdEdge *edges;
    size_t edge_count;
} MmdGraph;

typedef struct {
    MmdSpan span;
    const char *message;
} MmdDiagnostic;

MmdStatus mmd_parse(const char *utf8, size_t length,
                    MmdGraph **out, MmdDiagnostic *diagnostic);
void mmd_graph_free(MmdGraph *graph);
```

- `utf8` は長さ指定で受け取り、終端NULは不要。先頭のUTF-8 BOMを許可する。埋め込みNUL、不正UTF-8、単独CR、LF・CRLF・タブ以外のASCII制御文字は受理しない。空入力は構文エラー。`utf8 == NULL` または `out == NULL` は引数エラー。
- 各範囲は元の入力に対する0始まりのUTF-8バイト区間 `[begin, end)`。BOMとCRLFも元のバイト数で数える。`first_span` は最初のIDの範囲。`definition_span` は最後のラベル付きノード指定全体の範囲で、省略時は `first_span`。辺の `span` は演算子先頭から任意の辺ラベル末尾まで。EOFの診断は `[length, length)` とする。
- `out` は受取り専用で、既存グラフの所有権を渡さない。関数は書き込み可能な `out` を最初に `NULL` にし、成功時にだけグラフを返す。入力バッファを呼び出し後に破棄でき、返された文字列はNUL終端。辺ラベルの省略は `NULL`、明示的な空ラベルは空文字列。ノードと辺は入力順、辺の `from` と `to` は `nodes` の0始まりの添字。グラフと文字列の寿命は `mmd_graph_free` までで、`mmd_graph_free(NULL)` は何もしない。
- `diagnostic` は省略可。指定時、成功では範囲 `[0, 0)` と `message == NULL` を返す。失敗では問題箇所と静的な英語の短文を返し、範囲のない引数・メモリ確保エラーは `[0, 0)` とする。呼び出し側は戻り値で分岐し、表示時だけ元Markdownの行と列に変換する。診断文の一致には依存しない。
- 入力上限はBOM込みで256 KiB、ノード512個、辺は連鎖展開後2048本、IDは63バイト、ラベルは引用解除と外側空白の処理後4096バイト。上限ぴったりは受理する。引数と入力長を先に検査し、次にUTF-8と制御文字、その後に構文と件数を検査する。無効なUTF-8は `MMD_INVALID_UTF8`、有効なUTF-8中の禁止制御文字は `MMD_SYNTAX`。判別できた非対応記法は `MMD_UNSUPPORTED`、対応記法の不備は `MMD_SYNTAX`。最初の問題を一件返し、失敗時に部分結果を残さない。
- 入力ごとに独立した状態を持つ。書き込み可能な共有状態を持たず、同じ入力から同じ順序のグラフまたは診断を返す。入力長・展開件数を加算や確保の前に検査する。配布前にWindowsのMinGWとLinuxのC11コンパイラで単体テストを通す。

## PDFNitasへの接続

1. Markdown側がフェンスの情報文字列 `mermaid` を判別し、インデント除去などの前後で位置対応を持つ。パーサに渡すのはフェンスの本文のみ。警告のファイル名・行番号・列はMarkdown側で付ける。
2. レイアウト側は本文変換と同じ書体・文字幅でラベルを計測し、ページに配置する前に図全体の外接矩形を求める。指定方向を反映し、同順位では入力順を使う。同じ入力、フォント、用紙設定で同じ位置を得られることを要件とする。サイクルを配置上で処理する場合も、矢印の向きは元の辺に従う。
3. `OVERLAY_TEXT` をノード・辺ラベル、`OVERLAY_RECT` を矩形、`OVERLAY_ELLIPSE` を円、`OVERLAY_LINE` を辺と矢印の線分に使う。ひし形と角丸矩形は初回の取込で既存の線分による輪郭にできる。形状や折れ線を一体として移動・編集する機能が必要になった場合は、エディタ側でグループ化や新しい図形型を設計する。PDEには配置結果を保存し、保存済みのPDEを開く際に元の `.md` やパーサを要求しない。描画上の文字選択と検索は既存のPDF合成経路で検証する。[現在のオーバーレイ型](../editor/overlay_model.h)・[Markdown取込の実装計画](../ROADMAP-1.1.md#8-markdown取込とpdf変換)
4. 図はページをまたいで分割しない。現在ページの残りに入らなければ次ページへ送り、1ページの有効領域に収まらなければ縦横比を保って図全体を縮小する。縮小後にラベルが8 ptを下回る場合、またはレイアウトが失敗した場合は位置付き警告を出し、そのブロックを通常のコードブロックとして残す。`MMD_UNSUPPORTED`、`MMD_SYNTAX`、`MMD_LIMIT` も同様に扱う。メモリ不足は文書変換のエラーとして処理する。

## 受け入れ例と完了条件

```mermaid
flowchart TD
    %% 受付から確認まで
    start["受付 (一次)"] --> check{"確認済み？"}
    check -->|はい| done((完了)); check -->|いいえ| start
    note(控え) --- done
```

この入力は `MMD_TB`、`start`・`check`・`done`・`note` の順の4ノードと、`0→1`・`1→2`（はい）・`1→0`（いいえ）・`3—2`（矢印なし）の4辺になる。

| 検証 | 期待結果 |
| --- | --- |
| `graph LR; A --> B --> C; B(更新); A --> B` | 3ノード、3辺。`B` は初出順を保ち、ラベルは「更新」、形状は角丸矩形 |
| `flowchart RL; A[""] -->\|" x; y "\| B; A -->\|\| A` | 空のノードラベルと辺ラベルを保持。最初の辺ラベルの前後空白も保持 |
| `flowchart LR; A---oB`、`sequenceDiagram`、`%%{…}%%` | 非対応を返し、診断位置からMarkdownの該当箇所を示せる |
| `flowchart LR`、`flowchart LR; A -->`、閉じ忘れた引用符 | 構文エラーを返し、グラフを生成しない |
| BOM、CRLF、日本語の直後のエラー、長さ指定の非NUL終端バッファ | 同じ意味を解析し、診断位置は入力バイト列に一致する |
| 各上限ちょうど・1超過、破損UTF-8、メモリ確保失敗 | 規定の戻り値と範囲を返し、確保済みの領域を解放する |
| 通常版とFree版、A4縦と横向き、ページ末尾、非対応ブロックとの混在 | 同じ変換経路で図を出力し、警告対象の原文も読める。通常版では保存したPDEを開き直して図形やラベルを編集できる。合成PDFから日本語のラベルを選択・検索できる |

先行実装の完了範囲は、公開ヘッダー、パーサ本体、対応構文・エラー位置・境界値の単体テストまで。レイアウトとPDE変換はMarkdown取込工程で実装する。

## テスト結果

- 実行コマンド: `..\..\tools\mingw64\bin\gcc.exe -std=c11 -Wall -Wextra -pedantic -Werror test_mermaid_parser.c mermaid_parser.c -o test_mermaid_parser.exe && test_mermaid_parser.exe`
- 結果: exit_code 0、標準出力に `OK`。最新レビュー再現ケース（`A -->|"ok" junk| B` と `stateDiagram-v2`）を含む単体テストで失敗なし。`-Werror` 付きビルドも成功。
- 残警告: なし。`-Werror` でビルド停止しない。

## Agent handoff

Status: active
Objective: Mermaid Cパーサを仕様書 `/pj/mermaid-c/docs/MERMAID-PARSER-SPEC.md` に従い、公開ヘッダー、パーサ本体、単体テストまで実装・検証する。
Completed: `/pj/mermaid-c/mermaid_parser.h`、`/pj/mermaid-c/mermaid_parser.c`、`/pj/mermaid-c/test_mermaid_parser.c` を作成。レビュー指摘を反映し、既定ラベルをIDコピー、辺演算子のo/x特殊判定を限定、辺ラベルの文境界と引用処理、ノードラベル確保失敗時の解放、HTMLラベル・点線・エッジIDのMMD_UNSUPPORTED化、方向不正のUTF-8診断境界を修正。追加3件として、閉じ引用符後の余分な文字をMMD_SYNTAX化、辺ラベルのHTML拒否、連鎖 `&` のMMD_UNSUPPORTED化、`MMD_NO_MEMORY` 診断範囲の `[0, 0)` 統一も適用。最新2件として、パイプ形式辺ラベル `A -->|"ok" junk| B` の閉じ引用符後余分文字をMMD_SYNTAX化し、`stateDiagram-v2` をMMD_UNSUPPORTED化した。仕上げとして既知警告を解消し、sprintfの余分な引数除去、`free` のconst qualifierキャスト、未使用static関数の`static inline`化を適用。MinGW gccで単体テストをビルド・実行し、exit_code 0と`OK`を確認。`-Werror` 付きビルドも成功。
Next: 次工程はレイアウトとPDE変換。必要なら追加レビュー対応。
Decisions: 先行実装範囲は公開ヘッダー、パーサ本体、対応構文・エラー位置・境界値の単体テストまで。非対応記法はMMD_UNSUPPORTEDで原文警告へ逃がす。裸ノードの既定ラベルはIDコピー。
Blockers: なし
References: `/pj/mermaid-c/docs/MERMAID-PARSER-SPEC.md`, `/pj/mermaid-c/mermaid_parser.h`, `/pj/mermaid-c/mermaid_parser.c`, `/pj/mermaid-c/test_mermaid_parser.c`
Updated: 2026-12-15
