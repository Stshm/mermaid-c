# Bad cases

- APIで返すラベル本文は、\<br>・\<br/>・\<br /> と、実際の改行（LF・CRLF・CR）を、すべて1文字の LF（Cの \n）に揃える
- ノード・辺・サブグラフのラベルで共通にし、label_span は原文の位置を参照するままにする。（診断用）
- Markdownラベル内のコード部分にある <br> は、文字どおり残す。

## セクション中の改行
```mermaid
flowchart LR
    A --- B[テスト
あああ
]
```
## セクション中の\<BR>
```mermaid
flowchart LR
    A --- B[テスト<BR>あああ]
```

## セクション中の\n
```mermaid
flowchart LR
    A --- B[テスト\nあああ]
```

## テキストの前のスペース
```mermaid
flowchart LR
    A--> |test|B
```

## ノード名のハイフン
```mermaid
flowchart LR
    A-->|This is the text!|B-1[ハイフン]
```
```mermaid
flowchart LR
    A-a---->|ハイ-フン|task-b[ハイ-フン]
```

## テキストの前のスペースとハイフン
```mermaid
flowchart LR
    A-a---- |ハイ-フン|task-b[ハイ-フン]
```

## ALLパターン
```mermaid
---
title : クラス利用例
---
flowchart TD
s((start))
e((end))

s --> a[処理A]:::FUNC --> if1{処理結果}
c1(( )) --> e

if1 --> |1| a1-1[処理1-1] --> a1-2[処理1-2] --> a1-3[処理1-3]  --> c1
if1 ---> |2| a2-1[処理1-2] --> a2-2[処理1-3] --> a2-3[処理2-1] --> a2-4[処理2-2] --> c1
if1 --> |3| a3-1[処理3] --> a3-2[★3<br>処理4]:::PT --> a3-3[★2<br>処理5]:::TODO --> c1
if1 --> |その他| o1[異常処理]:::PT --> a3-2

n1:::TODO
com1[★1　検討
共通？関数化？]
subgraph n1[ ]
 a2-1
 a2-2
 a1-2
 a1-3
 com1@{shape: text }
end

com2[★2,★3　確認
異常時も処理4が必要
処理5は呼んでいい？
処理4,5の順序も確認
]
com2:::LEFT
subgraph n2[ ]
 a3-2
 a3-3
 com2@{shape: text }
end

classDef FUNC stroke-width:4

classDef LEFT text-align:left

classDef TODO fill:plum
classDef PT fill:skyblue
```

## 分割
```mermaid
flowchart LR
s((start))
e((end))

s --> a1[処理1] --> if1{分岐1}

if1 --> a2-10[処理2-10] --> a2-11[処理2-11]  --> c1a
if1 --> a2-20[処理2-20] ---> c1a

c1a((1))
%% 分割

c1b((1))
--> a3[処理3]
---> f1[[関数1]]
--> if2{分岐2}

if2 --> c3a((2))
if2 --> c2a

c3b((2))
--> f2[[関数2]] --> a4[処理4]
    --> f3[[関数3]] --> f4[[関数4]]
--> c2a(( ))
--> e
```