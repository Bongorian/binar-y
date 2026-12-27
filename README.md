<div align="center">

# binar-y

<img src="docs/images/boot-logo.png" width="398" height="128" alt="起動画面の binar-y ロゴ">

**SHARP Brain 用の 8 トラック・ベアメタル・グルーブボックス**

[![Release](https://img.shields.io/github/v/release/Bongorian/binar-y?label=release&color=d64000)](https://github.com/Bongorian/binar-y/releases/latest)
[![Downloads](https://img.shields.io/github/downloads/Bongorian/binar-y/total?color=56504a)](https://github.com/Bongorian/binar-y/releases)
[![Platform](https://img.shields.io/badge/Brain-PW--SH4%20%2F%20PW--SH5-d64000)](docs/build.md#対象機種)
[![License](https://img.shields.io/badge/Firmware-GPL--2.0--only-56504a)](NOTICE)

[🚀 はじめる](#-はじめる) · [🎛️ 機能](#️-機能) · [🖼️ 画面](#️-画面) · [📚 資料](docs/README.md) · [🤝 謝辞とライセンス](#-謝辞とライセンス)

<img src="docs/images/grid5.png" width="854" alt="GRID。左にパターン1A、右に1B。選択ステップとヘッドホン音量をオレンジで表示">

<sub><b>GRID</b> · 同じトラックの A 面と B 面を、並べて編集する。</sub>

</div>

電子辞書のキーボードとタッチパネルで、音色を作り、ステップを打ち込み、曲を組み立てて演奏できます。純正の Windows CE から SD カード上のローダーを起動し、U-Boot が制御を渡した後は i.MX28 上で直接動作します。演奏に PC や Linux カーネルは不要です。binar-y は SHARP Brain 向けの非公式プロジェクトです。

## 🚀 はじめる

**[公開版 v1.0 をダウンロード](https://github.com/Bongorian/binar-y/releases/latest)** · [機種ごとの対応範囲](docs/build.md#対象機種) · [操作マニュアル](docs/manual.md)

microSDHC カードと、イメージを書き込むための PC が必要です。配布 ZIP には 2 種類のイメージと、それぞれの SHA-256 が入っています。

| イメージ | 起動時の作業曲 |
| --- | --- |
| `binar-y-SD.img` | 空の作業曲。4 曲のデモをメニューから選べる |
| `binar-y-DEMO.img` | PRESS・RIVET・BREACH をつないだ 96 小節の SET。個別のデモも選べる |

1. ZIP を展開し、[チェックサムの確認と SD カードの作成](docs/build.md#sd-カード)に従って、イメージをカード全体に書き込みます。**書き込み先のカードは消去されます。**
2. Brain で **ホーム → アクセサリー → 追加コンテンツ → 追加アプリ・動画 → カード → binar-y** を起動します。
3. PW-SH5 では **調べる → D** で [デモ](docs/demos.md) を開き、上下で選んで **決定を 2 回** 押します。デモ版の SET は起動直後から再生できます。曲を選び直すと RAM の作業曲が置き換わります。
4. 起動時は消音です。ヘッドホンを耳から外し、停止中の画面右上で **HP** を選んで音量を下げ、**スペース** で再生します。もう一度押すと停止します。

開発版の PW-SH5 では上段の7キーから LIBRARY、GRID、VOICE、MOTION、SONG、PARTS、LIVE / FX を開けます。[開発版のキー表](docs/manual.md#上段7キー) · [公開版 v1.0 の操作手順](https://github.com/Bongorian/binar-y/blob/v1.0/docs/manual.md)

## 🎛️ 機能

- **🥁 A/B パターン**　8 トラックに各 4 組、各パターンは最大 16 ステップ。長さ、発音確率、条件、ラチェット、微小タイミングをトラックやステップごとに設定できます。
- **🎹 音作り**　合成モデル 20 種と PCM 8 枠。共有ディレイ、歪み、コンプレッサーを搭載。音源は 22.05 kHz で演算し、44.1 kHz・16 bit（左右同一信号）で出力します。
- **🎚️ 曲構成とライブ**　8 シーン、最大 64 行のソング。1 行は 1〜16 小節。演奏中はトラックを個別に消音し、面とシーンの切替を次の小節頭に予約できます。TAKE で演奏中のシーンの流れを記録し、ソングに反映できます。
- **💾 保存と接続**　起動用作業曲、名前付きの曲 8 枠、共通音色 8 枠。ユーザー PCM は別ファイル。USB MIDI ホストに対応し、開発版の USB 診断とは停止中に切り替えます。

### 演奏時のキー配置

PW-SH5 系では、上から 2 行は同じ列が同じトラックを指します。たとえばキックだけを B 面に切り替えても、ほかの 7 トラックは今のパターンを続けます。

| 操作 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 反映 |
| --- | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | --- |
| トラック消音 | Q | W | E | R | T | Y | U | I | 押下時 |
| A/B 切替 | A | S | D | F | G | H | J | K | 次の小節 |
| シーン選択 | Z | X | C | V | B | N | M | − | 次の小節 |

タッチでは MUTE 行をなぞって複数トラックを操作できます。左端の MUTE は全体の消音と復帰、A/B は全トラックの面切替です。

## 🖼️ 画面

ロゴと画面例は [本体の描画コード](src/ui.c) を [ホスト試験](tests/ui.c) から呼び出して出力したものです。

<table>
<tr>
<td width="50%"><img src="docs/images/beat.png" alt="8行16列のBEAT"><br><b>BEAT</b> · 8 トラックのリズムを比較。太い線が現在の面、細い線が反対面。</td>
<td width="50%"><img src="docs/images/fine.png" alt="FINEで選択列の値を調整"><br><b>FINE</b> · DRAW で描いた変化を 1 ステップずつ数値で調整。</td>
</tr>
<tr>
<td><img src="docs/images/parts.png" alt="PARTSの小節とトラック"><br><b>PARTS</b> · 小節とトラックの交点から、共有パターンを編集・複製。</td>
<td><img src="docs/images/chain-live.png" alt="LIVEのS3からS7への切替予約"><br><b>LIVE</b> · 現在のシーン、次の予約、小節の残り時間を表示。</td>
</tr>
</table>

## 📚 資料を読む

| | 資料 |
| --- | --- |
| 🎹 演奏する | [操作マニュアル](docs/manual.md) · [デモ 4 曲](docs/demos.md) |
| 🛠️ 作る | [ビルド・起動・検証](docs/build.md) · [起動部品と対応ソース](docs/boot-sources.md) |
| 🔍 実装を追う | [設計](docs/design.md) · [調査記録](docs/research.md) · [出典と実装の対応表](docs/references.md) |

## 🤝 謝辞とライセンス

- **Bongorian** — binar-y の開発と保守。音源、シーケンサー、画面、保存、ビルドと検証の履歴は [コミット一覧](https://github.com/Bongorian/binar-y/commits/main/) にあります。
- **Mingyang Li（tslmy）と Ayachika Kitazaki（kitazaki）** — BU26154 の PW-SA3 用ドライバの実装と、Linux 5.4 への移植および機種別の音声検証。binar-y ではレジスタ値、起動・停止順序、出力経路の実装に参照しました。[音声制御の系譜](docs/references.md#音声制御の系譜)
- **Brain Hackers と各上流の作者** — buildbrain、BrainLILO、u-boot-brain、linux-brain の起動・機種対応。**Liberation Fonts の作者** — 画面に組み込んだ Sans と Mono の字形。[各部品の寄与と条件](docs/references.md#配布物のライセンス)

binar-y 本体と独自ツールは [GPL-2.0-only](LICENSE) です。起動部品と字形にはそれぞれのライセンスが適用されます。SD 内の `licenses/` と `SOURCES.ZIP` に配布時の通知と対応ソースを収録しています。[ライセンスの適用範囲](NOTICE)
