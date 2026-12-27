<div align="center">

# binar-y

**SHARP Brain 用 8 トラック・グルーブボックス**

<kbd>PW-SH4</kbd>　<kbd>PW-SH5</kbd>　/　ARM926EJ-S　·　Bare metal　·　GPL-2.0-only

[起動する](docs/build.md)　·　[演奏する](docs/manual.md)　·　[設計を読む](docs/design.md)　·　[実装の出典](docs/references.md)

<img src="docs/images/grid5.png" width="854" alt="GRID。左の白い1AはRASP、右の黒い1BはSYNC。選択中のステップ06とHP 08をオレンジで表示">

**01　GRID**　／　同じトラックの A 面と B 面を並べて編集する。

</div>

binar-y は電子辞書のキーボードとタッチパネルで、音色の設定、ステップ入力、曲の構成、演奏を行うファームウェアです。純正の Windows CE から SD カード上のローダーを起動し、U-Boot が制御を渡した後は i.MX28 上で直接動作します。演奏に PC や Linux カーネルは不要です。

## A と B から一曲を組む

各トラックに 4 組の A/B パターンがあります。たとえばキックの A 面に 4 拍を入力し、B 面に休符を埋めるパターンを生成します。キックだけ B 面に切り替えても、ほかの 7 トラックは元のパターンを続けます。

<table>
<tr><td width="50%"><img src="docs/images/beat.png" alt="8行16列のBEAT"><br><b>02　BEAT</b>　8 本のリズムを縦に比較。太い線は現在の面、細い線は反対面。</td>
<td width="50%"><img src="docs/images/fine.png" alt="FINEで選択列の値を調整"><br><b>03　FINE</b>　DRAW で描いた変化を、ステップ単位で数値調整。</td></tr>
<tr><td><img src="docs/images/parts.png" alt="PARTSの小節とトラック"><br><b>04　PARTS</b>　小節とトラックの交点から、共有パターンを編集または複製。</td>
<td><img src="docs/images/chain-live.png" alt="LIVEのS3からS7への切替予約"><br><b>05　LIVE</b>　現在のシーン、次の予約、残り時間を表示。切替は小節頭。</td></tr>
</table>

画面は [本体の描画コード](src/ui.c) を [ホスト試験](tests/ui.c) から呼び出した表示例です。実機の撮影画像ではありません。

## 演奏時のキー配置

PW-SH5 系の LIVE では、各行の左から 8 キーを使います。先頭の 2 行は同じ列が同じトラックを指します。

|操作|1|2|3|4|5|6|7|8|反映|
|:--|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:-:|:--|
|トラック消音|Q|W|E|R|T|Y|U|I|押下時|
|A/B 切替|A|S|D|F|G|H|J|K|次の小節|
|シーン選択|Z|X|C|V|B|N|M|−|次の小節|

タッチでは MUTE 行をなぞって複数トラックを操作できます。左端の MUTE は全体の消音と復帰、A/B は全トラックの面切替です。出力先の HP / MUTE / SPK は停止中の GRID・SONG 右上にあります。

## 最初の再生

1. [ビルドと SD カードの作成](docs/build.md) に従い、`binar-y-SD.img` を予備カードへ書き込みます。**書き込み先のカードは消去されます。**
2. Brain で **ホーム → アクセサリー → 追加コンテンツ → 追加アプリ・動画 → カード → binar-y** を起動します。
3. PW-SH5 では **調べる → D** でデモ一覧を開き、上下で選んで **決定を 2 回** 押します。読み込みで RAM の作業曲が置き換わります。
4. ヘッドホンを耳から外して **HP** を選び、音量を下げて **スペース** で再生します。停止もスペースです。

[4 曲の構成](docs/demos.md)　／　[作曲・ライブ・保存](docs/manual.md)　／　[実機の対応範囲](docs/build.md#対象機種)

## 実装仕様

|項目|内容|
|:--|:--|
|シーケンサー|8 トラック、各 8 パターン、各最大 16 ステップ。トラック別の長さ、確率、条件、ラチェット、微小タイミング|
|構成|8 シーン、最大 64 行、各行 1〜16 小節。シーンはパターン参照、ミュート、FX 設定を保持|
|音源|合成モデル 20 種、PCM 8 枠。22.05 kHz で演算し 44.1 kHz に補間。16 bit、左右同一信号|
|出力|BU26154、SAIF、APBX DMA。ヘッドホンと内蔵スピーカーを手動選択|
|保存|起動用作業曲、名前付き曲 8 枠、共通音色 8 枠。ユーザー PCM は別ファイル|
|接続|USB MIDI ホスト、開発版の USB 診断・RAM 転送。各モードは排他|

SHARP の公式ソフトウェアではありません。純正環境の電源管理は演奏中に動作しません。USB 給電中の充電量の増加やヘッドホン端子の自動検出には依存しないでください。

## ソースと資料

- [音源](src/synth.c) · [シーケンサー](src/machine.c) · [編集と曲構成](src/workflow.inc) · [描画](src/ui.c) · [保存](src/storage.c)
- [設計思想と処理の流れ](docs/design.md) · [起動・音声・表示・キーの調査記録](docs/research.md) · [実装と検証の手順](docs/build.md)

**音声制御の参照元**　[tslmy/buildbrain の PW-SA3 用ドライバ](https://github.com/tslmy/buildbrain/blob/de31a55903c2c2c0ea87946e6ab01f49a0f981c8/os-buildroot/audio/brain-bu26154.c) を基に kitazaki が Linux 5.4 向けに移植した [brainux-audio の保存版](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/source/brain-bu26154.c) と [common-test3 版](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c) を参照しています。BU26154 の起動・出力切替は [audio.c](src/audio.c)、転送は [dma.c](src/dma.c) に実装しています。[関数と参照行の対応表](docs/references.md#音声制御の系譜) を参照してください。

起動には [buildbrain](https://github.com/brain-hackers/buildbrain)、[BrainLILO](https://github.com/brain-hackers/brainlilo)、[u-boot-brain](https://github.com/brain-hackers/u-boot-brain) を使用します。デバイスツリーと音声制御では [linux-brain](https://github.com/brain-hackers/linux-brain) と [brainux-audio](https://github.com/kitazaki/brainux-audio) を参照しました。[使用箇所・固定した版・データシート](docs/references.md) に対応関係を記載しています。

binar-y 本体と独自ツールは [GPL-2.0-only](LICENSE)。フォントと外部の起動部品には個別のライセンスが適用されます。
