# 📦 起動部品と対応ソース

[← 資料一覧](README.md)

通常版とデモ版の SD イメージには、ルートに `SOURCES.ZIP` と `licenses/` があります。GitHub リリースにも同じ `SOURCES.ZIP` を別ファイルとして掲載しています。

| ファイル・ディレクトリ | 内容 |
| --- | --- |
| `binar-y/` | 本体と補助ツールのソース、Makefile、試験、ライセンス通知、資料 |
| `u-boot-brain.tar.gz`、`pwsh4.config`、`pwsh5.config` | 変更済み U-Boot の全ソースとビルド設定 |
| `dts/` | DTB の生成に使った DTS・ヘッダー一式とライセンス |
| `brainlilo.tar.gz` | BrainLILO 4.1.0 の対応ソースと MIT ライセンス |

## 上流の版と変更点

- **U-Boot** — [u-boot-brain の固定コミット](https://github.com/brain-hackers/u-boot-brain/tree/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6) に、起動ロゴを外してコンソールをシリアルに限定する変更を加えています。PW-SH4・PW-SH5 向けのソースと設定を収録しています。GPL v2 で配布される U-Boot の各ファイルの条件は、同梱の `Licenses/` とソース内の表示に従います。
- **DTB** — [linux-brain 5.4.149](https://github.com/brain-hackers/linux-brain/tree/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82) の DTS に [kitazaki の common-test3 の差分](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/build-source-delta.patch#L4442-L4454) にある `sound` ラベルを適用し、upstream のシンボリックリンクをヘッダーのコピーに置き換えています。収録する DTB は common-test3 配布版とバイト単位で照合します。
- **BrainLILO** — [4.1.0 プレリリース](https://github.com/brain-hackers/brainlilo/releases/tag/4.1.0) の ZIP にある実行ファイルと DLL を使用しています。対応ソースは [タグのコミット](https://github.com/brain-hackers/brainlilo/tree/2ec8f7827e40ec8dfe6b7f5b0200e1effaf1b855) です。
- **exeopener** — [buildbrain の SD 構成](https://github.com/brain-hackers/buildbrain/tree/2e954a9b4bae780b30e863128d74003260633a7f/image) に沿って、MIT の exeopener を `AppMain.exe`、BrainLILO を `AppMain_.exe` として配置しています。exeopener は上流配布のバイナリと著作権表示を収録しています。

binar-y 本体は U-Boot から制御を受け取る独立したプログラムです。[部品ごとの著作権表示と条件](references.md#配布物のライセンス)

## 対応ソースを使う

展開した `binar-y/` で `make` を実行するとファームウェア、`make midi` でホスト用 MIDI 書き出しツールを生成できます。SD イメージ全体を作る場合は [ビルド手順](build.md#linux-ホスト) に沿って `make sd` を実行してください。

### U-Boot と DTB の再生成

`SOURCES.ZIP` の展開先で実行します。リリースの U-Boot は GNU Arm Toolchain 13.2.1 を使用しています。U-Boot の日時と版表示はビルド環境に依存します。

```sh
tar xzf u-boot-brain.tar.gz
for n in 4 5; do
    obj="$PWD/obj$n"
    mkdir -p "$obj"
    cp "pwsh$n.config" "$obj/.config"
    make -C u-boot-brain O="$obj" CROSS_COMPILE=arm-none-eabi- -j4 u-boot.bin
    cp "$obj/u-boot.bin" "gen3_$n.bin"
    cpp -nostdinc -Idts/include -undef -D__DTS__ -x assembler-with-cpp \
        "dts/arch/arm/boot/dts/imx28-pwsh$n.dts" |
        dtc -I dts -O dtb -o "imx28-pwsh$n.dtb"
done
```

BrainLILO のビルド手順は `brainlilo.tar.gz` 内の `README.md` を参照してください。
