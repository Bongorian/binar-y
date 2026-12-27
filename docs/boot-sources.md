# binar-y 起動部品の対応ソース

SDの `SOURCES.ZIP` に機種別U-Bootの全ソース、使用した設定、DTBのビルドに必要なDTS・ヘッダー一式、BrainLILOのソースを収録。ライセンス本文はSDの `licenses` とソース内にある。binar-y本体は独立したベアメタルプログラムで、これらのブートローダーをリンクしない。

- [u-boot-brain](https://github.com/brain-hackers/u-boot-brain/tree/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6) をベースに tools/quiet_boot.sh で include/configs/brain_mx28_common.h のロゴ設定を外し、コンソールをシリアルに限定した版。変更済みのソースを同梱。GPL v2。ARM GNU Toolchain GCC 13.2.1、pwsh4_defconfig / pwsh5_defconfig。日付と版表示はビルド環境に依存する。
- [linux-brain](https://github.com/brain-hackers/linux-brain/tree/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82) に [brainux-audio common-test3](https://github.com/kitazaki/brainux-audio/tree/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source) のDTS差分を適用した状態。GPL v2以降など各ファイルの表示に従う。DTBのみを使用。
- [BrainLILO 4.1.0](https://github.com/brain-hackers/brainlilo/releases/tag/4.1.0) の配布ZIPから実行ファイルとDLLを使用。プレリリース。MITほか。対応ソースはタグ4.1.0のコミット 2ec8f7827e40ec8dfe6b7f5b0200e1effaf1b855。
- [buildbrainのSD構成とexeopener](https://github.com/brain-hackers/buildbrain/tree/2e954a9b4bae780b30e863128d74003260633a7f/image) に従い、MITのexeopenerをAppMain.exe、BrainLILOをAppMain_.exeとして入れた。アプリ表示名はbinar-y。

SDイメージ作成時に `SOURCES.ZIP` の `binar-y/` に本体と変換ツールのソース、Makefile、試験、説明書を追加する。展開して `binar-y/` で `make midi` を実行するとJetson用のMIDI書き出しツールを作れる。GitHubのソースツリーで make sd を実行すると、tools/prepare_boot.sh が固定した版から起動部品を生成する。

## SDのSOURCES.ZIPを展開した場所で再生成する手順

```sh
tar xzf u-boot-brain.tar.gz
for n in 4 5; do
    make -C u-boot-brain O="$PWD/obj$n" CROSS_COMPILE=arm-none-eabi- pwsh${n}_defconfig
    make -C u-boot-brain O="$PWD/obj$n" CROSS_COMPILE=arm-none-eabi- -j4 u-boot.bin
    cp "obj$n/u-boot.bin" "gen3_$n.bin"
    cpp -nostdinc -Idts/include -undef -D__DTS__ -x assembler-with-cpp "dts/arch/arm/boot/dts/imx28-pwsh$n.dts" | dtc -I dts -O dtb -o "imx28-pwsh$n.dtb"
done
```

BrainLILOの再ビルドはbrainlilo.tar.gz内のREADME.md参照。通常のbinar-y更新には起動部品の再ビルドは不要。
