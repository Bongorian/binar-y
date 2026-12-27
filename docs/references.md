# 🤝 実装の出典とライセンス

[← 資料一覧](README.md)

## 音声制御の系譜

1. **Mingyang Li（tslmy）/ buildbrain**　[os-buildroot/audio/brain-bu26154.c](https://github.com/tslmy/buildbrain/blob/de31a55903c2c2c0ea87946e6ab01f49a0f981c8/os-buildroot/audio/brain-bu26154.c#L1-L5) は PW-SA3 の ASoC ドライバ。ブランチ名は `lmy/buildroot-audio`。ここに示すコミットは参照先を固定したもので、次項の移植開始時のコミットは特定していない。
2. **Ayachika Kitazaki（kitazaki）/ brainux-audio**　[保存版の冒頭](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/source/brain-bu26154.c#L1-L10) と [common-test3 の冒頭](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L1-L10) は、上記ブランチから Linux 5.4 向けに移植したことを明記している。元のドライバと両移植版のファイル先頭に `GPL-2.0-only` の表記がある。
3. **binar-y**　上記 2 版のレジスタ設定と処理順を参照した。Linux の ASoC、regmap、DMAengine はリンクしない。GPIO で I²C を駆動し、SAIF と APBX をメモリマップド I/O で操作する。

|処理|参照した箇所|binar-y での実装|
|---|---|---|
|スピーカー初期化、停止順序|[保存版 brain_prepare / brain_power_off](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/source/brain-bu26154.c#L119-L153)|[start_codec](../src/audio.c#L199-L289)、[shutdown_codec](../src/audio.c#L121-L145)|
|マップ選択、HP / SPK、音量|[common-test3 brain_apply_output](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L92-L221)|[退避と復元](../src/audio.c#L92-L120)、[音量カーブ](../src/audio.c#L147-L198)。段数、上限、SPK の補正は本体側で定義|
|PCM 形式、出力開始|[common-test3 brain_hw_params / brain_prepare](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L333-L407)、[machine_params](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L553-L576)|[無音転送、レジスタ照合、出力開始](../src/audio.c#L199-L289)|
|SAIF0 の分周とフレーム形式|linux-brain 5.4.149 の [mxs-saif.c](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/sound/soc/mxs/mxs-saif.c#L243-L368)、[clk-imx28.c](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/drivers/clk/mxs/clk-imx28.c#L168-L221)|[ピンとクロック](../src/audio.c#L231-L245)|
|APBX の連結転送|[mxs-dma.c のチャネル操作](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/drivers/dma/mxs-dma.c#L208-L278)|[送信キューの初期化](../src/dma.c#L67-L121)、[補充と停止](../src/dma.c#L124-L185)|

上記のドライバが扱うのは音声入出力。発音モデル、変調、PCM 再生は [synth.c](../src/synth.c)、発音予約、ミックス、共有ディレイ、歪みとコンプレッサーは [machine.c](../src/machine.c)、デモ曲のイベント生成は [demo.c](../tools/demo.c) にある。対象コーデックは BU26154。brainux-audio に収録された YMU818B ドライバは使用していない。

## 起動・入力・表示

|参照元|使用範囲|
|---|---|
|[brain-hackers/buildbrain](https://github.com/brain-hackers/buildbrain/tree/2e954a9b4bae780b30e863128d74003260633a7f/image)|CE のアプリ配置と exeopener|
|[brain-hackers/brainlilo 4.1.0](https://github.com/brain-hackers/brainlilo/tree/2ec8f7827e40ec8dfe6b7f5b0200e1effaf1b855)|CE から U-Boot への引き渡し|
|[brain-hackers/u-boot-brain](https://github.com/brain-hackers/u-boot-brain/tree/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6)|機種別初期化、SD 読み込み、bootz。[起動表示の変更](../tools/quiet_boot.sh) を適用|
|[linux-brain 5.4.149](https://github.com/brain-hackers/linux-brain/tree/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/arch/arm/boot/dts) と [common-test3 の差分](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/build-source-delta.patch#L4442-L4454)|DTS の sound ラベルを適用。ビルドした DTB を配布版とバイト比較|
|[linux-brain 6.1.70](https://github.com/brain-hackers/linux-brain/tree/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/arch/arm/boot/dts)|LCDIF、キーマトリクス、機種差の調査。SD に載せる DTB の版とは異なる|

## 資料と表示資産

- NXP [i.MX28 Applications Processor Reference Manual](https://www.nxp.com/docs/en/reference-manual/MCIMX28RM.pdf)　メモリ配置、CLKCTRL、SAIF、APBX、LCDIF、LRADC。
- ROHM [BU26154MUV Datasheet Rev.002](https://www.ocean-components.kr/datasheet/67-BU26154MUV-E2.pdf)（外部ミラー）　アナログ音量は本文 p.51、スピーカーアンプは p.72。資料本体は収録しない。
- [Liberation Fonts](https://github.com/liberationfonts/liberation-fonts)　Sans と Mono の字形を [tools/type.py](../tools/type.py) で変換。[字形テーブル](../src/type.inc) には [SIL OFL 1.1](font-license.txt) を適用する。
- [Little Sound Dj](https://www.littlesounddj.com/) と [nanoloop](https://www.nanoloop.com/) は、ステップ編集、パターンの再利用、限られたキーでの画面遷移の比較対象。コードや音声データの収録はない。

## 配布物のライセンス

本体の `GPL-2.0-only` は [NOTICE](../NOTICE) の適用範囲と、音声制御の上流ソースの SPDX 表記に基づく。[LICENSE](../LICENSE) は GPL 第 2 版の本文。以下の同梱物には各上流の条件を適用する。

| 対象 | 作者と寄与 | ライセンスと通知 |
| --- | --- | --- |
| binar-y 本体・独自ツール | Bongorian。音源、作曲・演奏機能、UI、保存、ベアメタルの各ドライバと補助ツール。BU26154 の制御は上記の tslmy・kitazaki の実装を参照 | [GPL-2.0-only](../LICENSE)。SD の `licenses/binar-y.txt` と `licenses/notice.txt`、対応ソースの `binar-y/` |
| exeopener | Chiharu Shirasaka。Windows CE の起動アプリ。Brain Hackers の buildbrain が SD 上の配置を提供 | [MIT](https://github.com/brain-hackers/buildbrain/blob/2e954a9b4bae780b30e863128d74003260633a7f/image/LICENSE)。SD の `licenses/opener.txt` |
| BrainLILO | C. Shirasaka、T. Kawada と Brain Hackers の寄与者。Windows CE から U-Boot に制御を渡す | [MIT。一部ファイルは上流がパブリックドメインと明記](https://github.com/brain-hackers/brainlilo/blob/2ec8f7827e40ec8dfe6b7f5b0200e1effaf1b855/LICENSE)。SD の `licenses/lilo.txt` と `brainlilo.tar.gz` 内の `LICENSE` |
| U-Boot | Wolfgang Denk ほか U-Boot の作者、Takumi Sueda ほか u-boot-brain の寄与者。機種別の初期化と SD 起動 | [GPL v2。ファイルごとの条件は上流の表示に従う](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/Licenses/README)。SD の `licenses/gpl-2.txt`、変更済みソース内の `Licenses/` |
| DTB と対応する DTS・ヘッダー | Freescale Semiconductor、Lothar Waßmann ほか Linux の作者、Brain Hackers、kitazaki。i.MX28 と各機種のデバイス定義、音声ノードの差分 | GPL-2.0-or-later の DTS、GPL-2.0-only のヘッダー、GPL-2.0 または MIT の IRQ ヘッダー、Linux-syscall-note 付きの入力定義。対応ソースのファイルヘッダーと `dts/LICENSES/` |
| 画面用ビットマップ字形 | Google と Red Hat の Liberation Sans / Mono。binar-y 用に字形を抽出・量子化 | [SIL OFL 1.1](font-license.txt)。[`src/type.inc`](../src/type.inc) の字形データと SD の `licenses/font.txt` |
| libgcc（実行時ライブラリ） | Free Software Foundation と GCC の寄与者。ARM GNU Toolchain 13.2.1 の libgcc から、除算・剰余（`__aeabi_idiv`、`__aeabi_ldivmod`、`__udivmoddi4` など）とビット数カウント（`__clzsi2` など）のルーチンをリンク | GPLv3 以降 + [GCC Runtime Library Exception 3.1](https://gcc.gnu.org/onlinedocs/libgcc/Runtime-Library-Exception.html)。例外により、独立モジュールである binar-y 本体のライセンス条件は変わらない。収録ルーチンはリンクマップ `build/brain.map` で確認できる |

SD のソース構成と再生成は [起動部品と対応ソース](boot-sources.md)、レジスタと根拠行は [調査記録](research.md) を参照。
