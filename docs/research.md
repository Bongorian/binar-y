# 🔬 SHARP Brain の調査記録

[← 資料一覧](README.md)

**対象機種**　PW-SH4・PW-SH5

起動と周辺回路を調査した時点の資料。以下の「試作」は初期の構成を示す。現行の操作は[マニュアル](manual.md)、DMA 構成は[設計](design.md)、ビルドに使う版は[参照一覧](references.md)に記載した。

## 参照した版

下記の略号を各行リンクに付けた。リンク先はコミット固定。Lはbuildbrainのgitlink、Kは音声配布物が指定した別の基準版。音声の差分をLに直接当てていない。

|略号|リポジトリとコミット|使った範囲|
|---|---|---|
|B|[brain-hackers/buildbrain `2e954a9b4bae`](https://github.com/brain-hackers/buildbrain/tree/2e954a9b4bae780b30e863128d74003260633a7f)|SDの作り方、サブモジュールの固定版|
|J|[brain-hackers/brainlilo `2ec8f7827e40`](https://github.com/brain-hackers/brainlilo/tree/2ec8f7827e40ec8dfe6b7f5b0200e1effaf1b855)|BrainLILO 4.1.0|
|U|[brain-hackers/u-boot-brain `e8fc0d0cf39d`](https://github.com/brain-hackers/u-boot-brain/tree/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6)|両機種のdefconfig、実際の起動処理|
|L|[brain-hackers/linux-brain `a9f534c7f53e`](https://github.com/brain-hackers/linux-brain/tree/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601)|Linux 6.1.70、画面・キー・DTS|
|K|[brain-hackers/linux-brain `aa3edcd5fcbc`](https://github.com/brain-hackers/linux-brain/tree/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82)|Linux 5.4.149、SAIF・クロック|
|A|[kitazaki/brainux-audio `46c53ffe9ba8`](https://github.com/kitazaki/brainux-audio/tree/46c53ffe9ba81277b90f904e4576414cc68a37f7)|保存版test1と testing/common-test3。基準版と追加修正は [A README.md L3–16](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/README.md#L3-L16)|

部品仕様はROHM [BU26154MUV Datasheet Rev.002, 2015-10-26](https://www.ocean-components.kr/datasheet/67-BU26154MUV-E2.pdf) の本文ページ番号で示す。[別ミラー](https://www.infinite-electronic.kr/datasheet/67-BU26154MUV-E2.pdf) もある。公開PDFの索引本文で確認した。ミラーからの直接ダウンロードは403だったためPDFは同梱していない。

## 1. 起動と実行環境

### 誰が何を準備するか

1. **CE起動済みの状態を利用する。** Jは内部機種名 ED-SH4 / ED-SH5 をそれぞれ `loader/gen3_4.bin` / `loader/gen3_5.bin` に対応付ける。既知機種ではこのファイルが必要。汎用 u-boot.bin は未知名の場合の分岐。Bも該当defconfigの u-boot.bin をこの名前にして配置する。[J models.h L49–57](https://github.com/brain-hackers/brainlilo/blob/2ec8f7827e40ec8dfe6b7f5b0200e1effaf1b855/models.h#L49-L57)、[J BrainLILODrv.cpp L191–255](https://github.com/brain-hackers/brainlilo/blob/2ec8f7827e40ec8dfe6b7f5b0200e1effaf1b855/BrainLILODrv.cpp#L191-L255)、[B build_image.sh L36–57](https://github.com/brain-hackers/buildbrain/blob/2e954a9b4bae780b30e863128d74003260633a7f/image/build_image.sh#L36-L57)、[B build_image.sh L89–106](https://github.com/brain-hackers/buildbrain/blob/2e954a9b4bae780b30e863128d74003260633a7f/image/build_image.sh#L89-L106)
2. **BrainLILOがU-Bootを物理 0x40200000 に渡す。** CE仮想 0xa0000000 に先読みし 0xa0200000 にコピー。SVC、割り込み禁止、r0〜r7=0、r8=飛び先。SWIとトランポリンでMMU、D/Iキャッシュを無効化、TLBを破棄して pc←r8。これはU-Bootへの入口。[J BrainLILODrv.cpp L33–39](https://github.com/brain-hackers/brainlilo/blob/2ec8f7827e40ec8dfe6b7f5b0200e1effaf1b855/BrainLILODrv.cpp#L33-L39)、[J BrainLILODrv.cpp L98–126](https://github.com/brain-hackers/brainlilo/blob/2ec8f7827e40ec8dfe6b7f5b0200e1effaf1b855/BrainLILODrv.cpp#L98-L126)、[J BrainLILODrv.cpp L162–170](https://github.com/brain-hackers/brainlilo/blob/2ec8f7827e40ec8dfe6b7f5b0200e1effaf1b855/BrainLILODrv.cpp#L162-L170)、[J EDNA2_physicalInvoker.S L17–28](https://github.com/brain-hackers/brainlilo/blob/2ec8f7827e40ec8dfe6b7f5b0200e1effaf1b855/EDNA2_physicalInvoker.S#L17-L28)
3. **SDRAMはCE以前の起動段階から動いている。** どの純正段階でDDRを設定したかは公開ソースの範囲外。Uの lowlevel_init は空、dram_init は128 MiBを申告するだけ。SPL用の iomux.c と mxs_mem_init は .bin 直行経路を通らない。SPLの表にあるSAIFピン設定を引き継げる保証もない。[U Makefile L7–11](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/board/sharp/pwsh5/Makefile#L7-L11)、[U iomux.c L200–210](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/board/sharp/pwsh5/iomux.c#L200-L210)、[U spl_boot.c L119–136](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/arch/arm/cpu/arm926ejs/mxs/spl_boot.c#L119-L136)、[U mxs.c L33–34](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/arch/arm/cpu/arm926ejs/mxs/mxs.c#L33-L34)
4. **U-Boot本体が一部のクロックと周辺を調整する。** 両機種とも board_early_init_f がIO0/1 480 MHz、SSP0/1 96 MHzを要求、CPU分周を1にする。CPU実周波数は親クロックにも依存。GPIO/DMA、MMC、LCDIF、パネル、PWMバックライトも扱う。全ピンの一括設定や音声クロックの成立までは保証されない。[U Kconfig L64–70](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/arch/arm/mach-imx/mxs/Kconfig#L64-L70)、[U board_f.c L835–837](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/common/board_f.c#L835-L837)、[U pwsh4.c L36–106](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/board/sharp/pwsh4/pwsh4.c#L36-L106)、[U pwsh5.c L36–106](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/board/sharp/pwsh5/pwsh5.c#L36-L106)、[U cpu_clkdiv.c L6–14](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/board/sharp/common/cpu_clkdiv.c#L6-L14)、[U mxs.c L98–130](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/arch/arm/cpu/arm926ejs/mxs/mxs.c#L98-L130)、[U lcd.c L69–86](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/board/sharp/common/lcd.c#L69-L86)、[U lcd.c L181–220](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/board/sharp/common/lcd.c#L181-L220)

|物理アドレス|意味と根拠|
|---|---|
|0x40000000〜0x47ffffff|128 MiB。[L imx28-brain.dtsi L13–16](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/arch/arm/boot/dts/imx28-brain.dtsi#L13-L16)、[U brain_mx28_common.h L16–22](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/include/configs/brain_mx28_common.h#L16-L22)|
|0x40000100|Uの旧boot params用。DTB使用時はr2を優先|
|0x40200000|U-Boot本体の初期配置。[U pwsh4_defconfig L1–19](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/configs/pwsh4_defconfig#L1-L19)、[U pwsh5_defconfig L1–19](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/configs/pwsh5_defconfig#L1-L19)|
|0x41000000|DTBの読み込み先。再配置があり得る。[U image-fdt.c L141–188](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/common/image-fdt.c#L141-L188)|
|0x42000000|既定のloadaddr、試作のリンク・実行先。コード、PCM用512 KiBを含むBSS、FB、16 KiBのスタックを0x42240000未満に収める。PCM作業領域は0x42240000から、USB試作転送領域は0x42400000から。[U brain_mx28_common.h L50–68](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/include/configs/brain_mx28_common.h#L50-L68)、[link.ld](../src/link.ld)|

### 二通りの起動方法

|項目|go|bootz（採用）|
|---|---|---|
|手動例|下の例のようにrawをロードして呼ぶ|機種別DTBを併せて渡す|
|入口|通常のC関数呼び出し。r0=argc、r1=argv、argv[0]がアドレス文字列。r2は規約外。復帰可|ARM状態、SVC、IRQ/FIQ禁止、MMUとD-cache無効を前提。r0=0、r1=機械番号、r2=最終DTB物理番地。復帰しない|
|利点と費用|短い診断に向く。U-Bootのスタック、キャッシュ、割り込みやDMAの状態を自分で扱う。復帰時に環境を壊さないこと|既存の自動ロードとcleanupを使える。ヘッダと自前スタックが必要。LCDIFの再設定が必要|

```sh
# 別途go用にリンクした診断コードの場合
fatload mmc 1:1 42000000 diag.bin && go 42000000
# SH5。SH4ではファイル名を imx28-pwsh4.dtb に変更
fatload mmc 1:1 42000000 brain.zImage && fatload mmc 1:1 41000000 imx28-pwsh5.dtb && bootz 42000000 - 41000000
```

- 両defconfigを生成し CMD_GO=y、CMD_BOOTZ=y、USE_PREBOOT=y、BOARD_EARLY_INIT_F=y を確認。goの引数処理は [U Kconfig L347–351](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/cmd/Kconfig#L347-L351)、[U boot.c L18–42](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/cmd/boot.c#L18-L42)。今回のバイナリはbootz専用。
- +0x00からARM命令9語、+0x24にLE32の0x016f2818、+0x28にstart、+0x2cにend（排他的）。Uはmagicを照合、ロード先から end−start バイトを予約し、ロード先そのものに入る。今回の先頭命令は+0x30に分岐する。BSSとスタックはこの予約外。DTBや追加データを同じ1 MiBに置かない。[U zimage.c L12–40](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/arch/arm/lib/zimage.c#L12-L40)、[U bootz.c L27–60](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/cmd/bootz.c#L27-L60)、[U bootz.c L67–88](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/cmd/bootz.c#L67-L88)、[start.S](../src/start.S)
- r1の既定値はMX28EVKの2531（0x9e3）。環境のmachidで変更可能。SH4/5の識別にはDTBルートのcompatibleを使う。[U mach-types.h L2502](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/arch/arm/include/asm/mach-types.h#L2502)、[U board_f.c L602–604](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/common/board_f.c#L602-L604)、[U bootm.c L379–417](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/arch/arm/lib/bootm.c#L379-L417)、[L booting.rst L190–234](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/Documentation/arm/booting.rst#L190-L234)
- Uのannounce_and_cleanup → board_quiesce_devices がAPBH LCDIFチャネル13を無効化・解放し、lcdif_power_downでLCDIFをリセットする。ARM926のcleanupは割り込みとI/D-cacheを停止。第8版はSVCと割り込み禁止を再設定し、起動引数をr6〜r8に退避して最初の減光を行う。BSSをゼロクリアしてから機種を判別し、LCDIFで色帯を転送した後にI-cacheだけを有効にする。第7版は最初の減光後、第8版は色帯直後の減光後で停止した。どちらも直後にI-cache操作があるため、第9版ではこの操作を省き、machine_initとui_splashの直後にも減光する。エミュレーターでは実機のキャッシュ動作や演奏負荷は判定できない。[U bootm.c L99–128](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/arch/arm/lib/bootm.c#L99-L128)、[U dma.c L6–10](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/board/sharp/common/dma.c#L6-L10)、[U mxsfb.c L522–576](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/drivers/video/mxsfb.c#L522-L576)、[U cpu.c L24–54](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/arch/arm/cpu/arm926ejs/cpu.c#L24-L54)、[U cache-cp15.c L240–263](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/arch/arm/lib/cache-cp15.c#L240-L263)
- 既定のprebootはeMMC→SDの順で uEnv.txt をimportする。bootorderの既定もemmc sd。SDはmmc 1:1。SD側で `bootorder=sd` と `image=brain.zImage` を指定する。[同梱設定](../uEnv.txt)では機種別fdt_fileは元の設定を使う。独自の環境変数が残っていれば実際のprintenvで確認。[U brain_mx28_common.h L81–156](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/include/configs/brain_mx28_common.h#L81-L156)

## 2. BU26154 再生

### 対象機の判定と接続

Aの保存版ではSH4/5の本体スピーカーに確認実績がある。test3で手動ヘッドフォン切替・音量の報告もあるが、最後の入力経路変更後のSH4/5は未再確認。SH1/2のYMU818B手順は使わない。[A VERIFICATION.md L5–13](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/docs/VERIFICATION.md#L5-L13)、[A README.md L3–12](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/README.md#L3-L12)

**DTだけからCODECを決定できない。** test3のSH4/5配布DTBをdtcで逆変換したところ、I2C0にsgtl5000@0x0a相当の記述が残り、rohm,bu26154ノードがない。ドライバは該当機種でadapter 0に7 bitアドレス **0x1a** を生成する。この場合reset GPIOはなく、rohm,speaker-class-dも偽なので **AB級**。SH6/7用リセットを流用しない。[K imx28-brain.dtsi L291–303](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/arch/arm/boot/dts/imx28-brain.dtsi#L291-L303)、[A brain-bu26154.c L447–488](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L447-L488)、[A brain-bu26154.c L586–626](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L586-L626)

|信号|SoCと配線|設定根拠|
|---|---|---|
|I2C0|0x80058000、100 kHz。bank3 pin24 SCL / 25 SDA、mux0、8 mA、high、pull有効|[K imx28.dtsi L631–640](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/arch/arm/boot/dts/imx28.dtsi#L631-L640)、[K imx28.dtsi L1164–1174](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/arch/arm/boot/dts/imx28.dtsi#L1164-L1174)|
|SAIF0 TX|0x80042000、IRQ59、APBX ch4。bank3 pin20〜23が順にMCLK、LRCLK、BITCLK、SDATA0、mux0、12 mA、high、pull有効|[K imx28-pinfunc.h L116–122](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/arch/arm/boot/dts/imx28-pinfunc.h#L116-L122)、[K imx28.dtsi L675–686](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/arch/arm/boot/dts/imx28.dtsi#L675-L686)、[K imx28.dtsi L1104–1114](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/arch/arm/boot/dts/imx28.dtsi#L1104-L1114)|
|SAIF1 RX|0x80046000、APBX ch5、SAIF0をmasterに指定。再生の送信先はSAIF0|[K imx28-brain.dtsi L259–277](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/arch/arm/boot/dts/imx28-brain.dtsi#L259-L277)、[A brain-bu26154.c L630–659](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L630-L659)|

### クロックと送信

- 44,100 Hz、S16_LE、I²S、2スロット、通常極性、SoC主、CODEC従。目標はMCLK=512fs=22.5792 MHz、BCLK=32fs=1.4112 MHz、LRCLK=44.1 kHz。CODECはPLL不使用。test3はカード登録前にSAIF0のMCLKを取得。KのSAIFに加えAの差分を読む。[A brain-bu26154.c L427–435](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L427-L435)、[A brain-bu26154.c L553–560](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L553-L560)、[A build-source-delta.patch L6599–6632](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/build-source-delta.patch#L6599-L6632)。ROHM pp.18, 45–47, 56–58。
- CLKCTRL 0x80040000。CLKSEQ(+0x1d0) bit0をクリアしてPLL0を選択。SAIF0(+0x100) のgate bit31を解除、bit16で分数分周、下位16 bitが係数、busy bit29の解除を待つ。480 MHz × DIV / 65536 なので要求値は3082.81344。Kの切り捨てに沿う試作の3082では約22.573242 MHz、44,088.36 Hz（約−264 ppm）。最寄りの3083では44,102.67 Hz。どちらも計算値。Linux実機の読戻しは未取得。[K clk-imx28.c L88–99](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/drivers/clk/mxs/clk-imx28.c#L88-L99)、[K clk-imx28.c L168–179](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/drivers/clk/mxs/clk-imx28.c#L168-L179)、[K clk-imx28.c L204–221](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/drivers/clk/mxs/clk-imx28.c#L204-L221)、[K clk-frac.c L33–101](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/drivers/clk/mxs/clk-frac.c#L33-L101)、[U regs-clkctrl-mx28.h L195–199](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/arch/arm/include/asm/arch-mxs/regs-clkctrl-mx28.h#L195-L199)
- SAIF0 CTRL(+0) のSFTRST、CLKGATEを解除。BASE_RATE=0、MULT_RATE=0、DELAY=1、JUSTIFY/EDGE/POLARITY/SLAVE/READ/48XFS=0、WORD_LENGTH=0。試作ではRUN込み0x801。STAT(+0x10) のDMA_PREQはbit16、underflow/overflowはbit6/5。DATA(+0x20) に右上位16、左下位16。Linuxは開始時にゼロを2回書く。[K mxs-saif.h L10–80](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/sound/soc/mxs/mxs-saif.h#L10-L80)、[K mxs-saif.c L159–180](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/sound/soc/mxs/mxs-saif.c#L159-L180)、[K mxs-saif.c L243–282](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/sound/soc/mxs/mxs-saif.c#L243-L282)、[K mxs-saif.c L313–368](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/sound/soc/mxs/mxs-saif.c#L313-L368)、[K mxs-saif.c L471–510](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/sound/soc/mxs/mxs-saif.c#L471-L510)、[K mxs-saif.c L550–571](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/sound/soc/mxs/mxs-saif.c#L550-L571)
- DIGCTLのSAIF_CLKMUXは入力クロックの共有選択。Kのbrain_initは空。別ボードのEXTMSTR0設定を必須とは判断しない。[K clk-imx28.c L55–75](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/drivers/clk/mxs/clk-imx28.c#L55-L75)、[K mach-mxs.c L280–282](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/arch/arm/mach-mxs/mach-mxs.c#L280-L282)、[K mach-mxs.c L420–428](https://github.com/brain-hackers/linux-brain/blob/aa3edcd5fcbc4697e3b52fde3a1b1f8bd9c94e82/arch/arm/mach-mxs/mach-mxs.c#L420-L428)

### I²Cシーケンス

下表は**test3の再生経路**。数値は16進、`レジスタ=値` は偶数の論理index。書き込みは START → 34 → (index OR 01) → 値 → STOP。読みは START → 34 → 偶数index → repeated START → 35 → 1 byte → NACK → STOP。送信各バイトのACK必須。例えば再生開始は `34 13 02`。MAPCONは1cで、各バンク操作後は0に戻す。[A brain-bu26154.c L42–82](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L42-L82)、ROHM pp.21–23, 38。

|段階|処理順|実装根拠|
|---|---|---|
|probe|reset指定機だけassert 10 ms、解除後5 ms。SH4/5は省略。1c読値=00、60読値=80またはc0を確認。チップIDではない|[A brain-bu26154.c L480–509](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L480-L509)|
|既定値|12=00 → 1c=01 → 82=11 → 84=04 → 1c=00 → 60=80 → 62=80 → 26=15 → 3a=02 → 3e=e7 → 5a=e0。最後はマイクゲイン。MAP1の82で左DACをHP両側へ、84で左音量経路をSPへ|[A brain-bu26154.c L452–467](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L452-L467)、ROHM pp.71–72|
|hw_params|12=00 → 0c=01 → 00=07 → 0e=06 → 60=80 → 62=80 → 64=00 → 66=01 → 58=20 → 0c=05。停止、外部クロック、44.1 kHz、512fs、16 bit、slave設定|[A brain-bu26154.c L333–353](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L333-L353)|
|prepare|12=00 → 20=c9 → 22=00 → 24=06 → 14=20 → 68=00 → **100 ms** → 20=ca → 12=02 → **100 ms** → 出力選択。VMID急速充電から通常へ切替、RECPLAY=2で再生開始|[A brain-bu26154.c L357–393](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L357-L393)、ROHM pp.29, 47–48|
|切替の共通処理|初回にMAP1[20]、MAP2[20]、MAP2[04]を保存。MAP0[68]を読みbit4を立ててデジタルミュート。26のbit1 SPENを落としてからモード変更。各MAP操作は1cで選択して都度0へ戻す|[A brain-bu26154.c L91–150](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L91-L150)|
|Speaker|保存したMAP1[20]、MAP2[20]、MAP2[04]のbit2を復元（最初の2つは全ビット）。MAP0で26=15 → 3e=e7 → 20=0a → 26のbit1を立て17 → 68のbit4を元に戻す。D級指定機のみ95→97|[A brain-bu26154.c L164–193](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L164-L193)、ROHM pp.49–50|
|Headphone|MAP1[20]=00、MAP2[04]のbit2を立て、MAP2[20]=04。MAP0で26=04 → 3e=6f+音量 → 20=ca → 68のbit4を復元。SPENは0のまま。挿抜検出なし|[A brain-bu26154.c L151–193](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L151-L193)、ROHM pp.34, 73|
|停止・異常|1c=00 → 26のbit1クリア → 12=00 → 22=00 → 24=00 → 20=00。途中失敗時もMAP0復旧とアンプ停止を試みる。通信断なら書き込み成功は保証できない|[A brain-bu26154.c L279–296](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L279-L296)、[A brain-bu26154.c L396–405](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L396-L405)|

- 音量は2段。SPの3aは00=mute、01=−28 dB、02=−24 dB、0a=0 dB、19=+18 dBの非線形表。3eは係数AのPDATTで00〜6eは禁止、6f=mute、70=−71.5 dB、以後0.5 dB刻み。test3のHP UI値0〜120を6f〜e7へ変換し、既定48は9f=−48 dB、上限e7=−12 dB。COEFSEL=1ではMAP2[72]側になる。[A brain-bu26154.c L84–87](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L84-L87)、[A brain-bu26154.c L234–255](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L234-L255)、[A brain-bu26154.c L300–316](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L300-L316)、ROHM pp.28, 51–52, 60。
- test3の出力変数はゼロ初期化で0=HP、1=SP。明示的に選ぶ。保存版test1ではMAP1[82]の追加書き込みがなく、Outputは26 bit1だけ、prepare後の20はcaのまま。[A brain-bu26154.c L74–81](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/source/brain-bu26154.c#L74-L81)、[A brain-bu26154.c L125–143](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/source/brain-bu26154.c#L125-L143)、[A brain-bu26154.c L198–209](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/source/brain-bu26154.c#L198-L209)、[A brain-bu26154.c L469–479](https://github.com/kitazaki/brainux-audio/blob/46c53ffe9ba81277b90f904e4576414cc68a37f7/testing/common-test3/source/brain-bu26154.c#L469-L479)
- **資料とドライバの差**。ROHM p.30ではHP用LDO起動からアンプ有効まで1 ms待ち、停止はアンプを先に落とす。test3のc9はLDOとHPアンプを同時に有効にするので、冷間起動の推奨手順と同一視しない。p.34のタッチ待機復帰例には温度検出と基準電流の再有効化もある。CE引継ぎ状態は未採取。
## 3. 画面

両機とも **854×480、RGB565、リトルエンディアン、1行1,708バイト、全画面819,840バイト**。赤f800、緑07e0、青001f。論理寸法121×68 mm。LCD有効端子はGPIO0_26、0_27、4_16、active high。[L imx28-pwsh4.dts L9–29](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/arch/arm/boot/dts/imx28-pwsh4.dts#L9-L29)、[L imx28-pwsh5.dts L9–29](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/arch/arm/boot/dts/imx28-pwsh5.dts#L9-L29)。DRMにXRGB8888分岐はあるが公開形式はRGB565のみ。[L brain.c L194–218](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/drivers/gpu/drm/tiny/brain.c#L194-L218)、[L brain.c L518–520](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/drivers/gpu/drm/tiny/brain.c#L518-L520)

1. LCDIF物理0x80030000。D0〜15、RD/WR、RS、CS、VSYNC。LCDIFのsystemモードでパネルGRAMへ書く。UのFBはmemalignで動的確保。固定VRAMアドレスはない。[L imx28.dtsi L1039–1049](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/arch/arm/boot/dts/imx28.dtsi#L1039-L1049)、[L imx28-brain.dtsi L188–225](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/arch/arm/boot/dts/imx28-brain.dtsi#L188-L225)、[U mxsfb.c L589–648](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/drivers/video/mxsfb.c#L589-L648)
2. Linuxはリセット解除、FIFOクリア、16 bitバス・word長コード0、DOTCLK/BYPASS_COUNTを解除。TIMING(+60)=01010101。表示モードの総画素は854×480で、設定要求は854×480×60×2=49,190,400 Hz。これは転送クロック要求。実効fpsを保証しない。[L brain.c L227–251](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/drivers/gpu/drm/tiny/brain.c#L227-L251)、[L brain.c L270–301](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/drivers/gpu/drm/tiny/brain.c#L270-L301)、[L brain.c L437–447](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/drivers/gpu/drm/tiny/brain.c#L437-L447)
3. パネル初期列に3a=55。コマンド時はpacking=3、1×1カウント、DATA_SELECTでコマンドと引数を区別。36はGS|MV=21、BGRなし。11→120 ms→29→120 ms、2a/2bで始点0、終点はソースどおり854/480、2cで書き込み開始。一般的な幅−1との違いは端の欠けや行ずれを実測する。[L brain.c L47–51](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/drivers/gpu/drm/tiny/brain.c#L47-L51)、[L brain.c L108–111](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/drivers/gpu/drm/tiny/brain.c#L108-L111)、[L brain.c L142–167](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/drivers/gpu/drm/tiny/brain.c#L142-L167)、[L brain.c L303–355](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/drivers/gpu/drm/tiny/brain.c#L303-L355)
- 診断第3版の実機観測（2回、色帯なし、3回ずつ）でLCDIFの初期待ちまで絞れた。U-Bootの drivers/video/mxsfb.c L522–540 はAPBHでRUNを繰り返し設定し、board/sharp/common/dma.c L6–10 は停止を要求する。drivers/dma/apbh_dma.c L183–208 はチャネル状態により停止前に戻ることもある。実機でRUNが残ったかは未確定。第4版の src/main.c の lcd_reset はi.MX28 RM Rev.2 §6.5.1に従いAPBHのch13のみをゲートし、§33.3、§39.5.10に従いLCDIFをソフトリセットする。リセット要求後のCLKGATE自動セットを確認し、SFTRST解除から2 µs待ってゲートを解除する。各待機の上限は100 ms。

4. 画素時はCTRL1のpacking=f、MASTER=1。RUNが落ちるまで待ち、CUR_BUF(+40)とNEXT_BUF(+50)に同じ物理先頭、TRANSFER_COUNT(+30)に(480<<16)|854を入れ、DATA_SELECTとRUNを立てる。試作はUのパネル・PWM・画素クロックを継承しLCDIFとGRAM窓を再設定する。Linuxの全初期列を再送しない。[L brain.c L370–389](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/drivers/gpu/drm/tiny/brain.c#L370-L389)、[U regs-lcdif.h L18–36](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/arch/arm/include/asm/mach-imx/regs-lcdif.h#L18-L36)、[U regs-lcdif.h L100–136](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/arch/arm/include/asm/mach-imx/regs-lcdif.h#L100-L136)

## 4. キーボード

両機ともGPIOマトリクス。入力はGPIO4_0〜7、出力は順にGPIO2_16〜21、GPIO4_8。全出力をLowにし、列jを1本だけHigh→100 µs→8入力同時読出し→Low。入力bit5を捨て、bit6・7を5・6へ詰める。Linuxはさらに反転する。下記の簡約形で同じ極性になる。

```c
packed[j] = ~((raw & 0x1f) | ((raw >> 1) & 0x60)) & 0x7f;
pressed = (packed[j] & (1u << i)) == 0;
```

DTSの3要素は **入力バンクi・出力列j・キーコード**。Linuxは最大10回、4回目から直近3走査一致を判定、不一致時1 ms待ち。全列ORで該当バンクが全て0の場合も除外する。通常ポーリングは100 ms。試作は反転前の生ビットから対象キーだけを取り出し、約3 msごとに3回一致で押下エッジを使う。第5版では走査した6列すべてでHighの行を除外する。未走査の列5は比較対象外。U-Bootの board/sharp/pwsh5/iomux.c L24、L71–79 で有効にされる入力プルアップを、i.MX28 RM §9.4.40 のPULL4_CLRで解除する。未使用の4_5は変更しない。実機での効果は未確認。記号レイヤーは省略。[L brain-kbd-gpio.c L42–85](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/drivers/input/keyboard/brain-kbd-gpio.c#L42-L85)、[L brain-kbd-gpio.c L107–154](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/drivers/input/keyboard/brain-kbd-gpio.c#L107-L154)、[L brain-kbd-gpio.c L177–205](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/drivers/input/keyboard/brain-kbd-gpio.c#L177-L205)、[L brain-kbd-gpio.c L309–316](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/drivers/input/keyboard/brain-kbd-gpio.c#L309-L316)

|機種|Z / X / C / V|D / G / H / N|P / Q / W|Space / Enter / 記号|
|---|---|---|---|---|
|SH4|30 / 31 / 32 / 50|22 / 23 / 24 / 44|26 / 10 / 11|52 / 56 / 43|
|SH5|61 / 62 / 63 / 36|26 / 24 / 23 / 34|10 / 51 / 52|45 / 40 / 46|

|機種|A / I|E / R|J / L|Y|
|---|---|---|---|---|
|SH4|20 / 16|12 / 41|34 / 36|14|
|SH5|54 / 12|53 / 16|22 / 20|14|

|機種|← / → / ↑ / 決定|
|---|---|
|SH4|64 / 54 / 53 / 56|
|SH5|43 / 41 / 33 / 40|

|機種|Shift / 戻る / − / 音声|
|---|---|
|SH4|40 / 63 / 46 / 51|
|SH5|60 / 44 / 31 / 66|

|機種|国語 / Brain English / マイ辞書（演奏・編集ページ）|
|---|---|
|SH4|00 / 02 / 04|
|SH5|06 / 00 / 04|

第18版ではSH5は左からBrain Englishが前、国語が次。SH4は国語が前、Brain Englishが次。SH5の50をHOME、64を音量＋とする。第18版で01・02・56はKEY TESTで登録するまで通常操作では無効。実機観測で01は「一覧から選ぶ」、02は「ツール」と判明した。

音声はDTSコメントのSoundまたはOnseiに対応。戻るはGo Backを使用し、同じLinuxキーコードの別ボタンは含めない。各2桁はij。停止時のモード切替にはDTSのsymbol-key（SH4は43、SH5は46）を単独で使う。全表は [L imx28-pwsh4.dts L31–110](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/arch/arm/boot/dts/imx28-pwsh4.dts#L31-L110) と [L imx28-pwsh5.dts L31–112](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/arch/arm/boot/dts/imx28-pwsh5.dts#L31-L112)。PINCTRL基点80018000、bankごとのDOUT/DIN/DOEは+700/+900/+b00にbank×10を加算（16進）。[L gpio-mxs.c L26–28](https://github.com/brain-hackers/linux-brain/blob/a9f534c7f53e7ee6bb2cb3581fd471cc964f1601/drivers/gpio/gpio-mxs.c#L26-L28)、[U iomux.c L35–43](https://github.com/brain-hackers/u-boot-brain/blob/e8fc0d0cf39d9cd06245ef1777d1cf54258e5cb6/arch/arm/cpu/arm926ejs/mxs/iomux.c#L35-L43)

ライブ用に追加した3点はSH4でT/S/F（13/21/42）、SH5でU/O/K（13/11/21）。[キー走査と演奏キーの対応](../src/machine.c)では、物理入力を64ビットで保持し、デバウンス後に機種・画面別に解釈する。
