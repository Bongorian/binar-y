# ビルドと起動

## 対象機種

|機種|対応範囲|
|---|---|
|PW-SH5|開発対象。キー・タッチ・ヘッドホン出力を実機で確認|
|PW-H7800|SH5 系のキー操作と内蔵スピーカー出力を実機で確認。専用 DTB は収録しない|
|PW-SH4|専用 U-Boot と DTB を生成。ARM エミュレーション試験の対象。SH5 とキー配置および使用可能な編集画面が異なる|

表の実機確認は開発中の各版で行ったもの。第 39 版の出力選択と保存後の復帰はホスト試験と ARM エミュレーションで検証した。全機種・全機能の動作を保証するものではない。

## Linux ホスト

開発環境は Jetson（aarch64）、ARM GNU Toolchain 13.2.1。ホストの C コンパイラ、Python 3、Arm 用クロスコンパイラを使う。Ubuntu 系の依存パッケージ例を示す。

```sh
sudo apt install build-essential gcc-arm-none-eabi binutils-arm-none-eabi \
  git curl ca-certificates python3 python3-dev python3-setuptools \
  bison flex libssl-dev libgnutls28-dev swig device-tree-compiler \
  dosfstools mtools bc python3-pyelftools
git clone https://github.com/Bongorian/binar-y.git
cd binar-y
make
make check
make sd
sha256sum -c binar-y-SD.img.sha256
```

初回の `make sd` はインターネット接続を使用する。[起動部品の生成スクリプト](../tools/prepare_boot.sh) は固定した版のソースと BrainLILO 配布物を取得し、U-Boot と 2 機種分の DTB を生成する。使用するツールチェーンを指定するときは `make sd CROSS_COMPILE=/path/to/arm-none-eabi-` とする。

|ターゲット|生成物または検証内容|
|---|---|
|`make`|`build/brain.zImage` と初期保存ファイル|
|`make check`|ホストでの音源・リズム・保存・画面・入力試験|
|`make sd`|通常版 `binar-y-SD.img`、連続デモ版 `binar-y-DEMO.img` と各 SHA-256。FAT32 の内容と保存・再読込を検証|
|`make demos`|`build/demos/` に 4 曲と連続デモを生成|
|`make midi`|ホスト用 MIDI 書き出しツール|
|`make emulate`|ARM 命令と周辺回路モデルを使った試験。Python の unicorn が必要|
|`make dev-sd`|`binar-y-DEV.img`。USB 診断と RAM 試験用。unicorn が必要|
|`make release`|検証後に通常版・デモ版のイメージとハッシュ、マニュアルを `binar-y.zip` にまとめる|

## SD カード

**書き込み先の既存パーティションとデータは失われる。** 消去可能な予備の microSDHC を使い、ほかの外付けストレージは外す。イメージは MBR と 64 MiB の FAT32 パーティションを含む。カードの残りの領域は未割り当てになる。

1. `lsblk -o NAME,PATH,SIZE,MODEL,TRAN,LABEL,MOUNTPOINTS` を接続の前後に実行し、増えたカードを型番と容量で確認する。
2. マウントされているカードの各パーティションをアンマウントする。
3. ディスクイメージ復元ツールで `binar-y-SD.img` を**カード全体**に書き込む。イメージファイルを FAT 上にコピーする操作とは異なる。
4. 書き込みを同期し、復元ツールの照合機能で確認する。Linux では次のコマンドでも先頭から画像サイズ分を比較できる。`/dev/sdX` は確認したカード全体に置き換える。

```sh
sync
sudo cmp -n "$(stat -c %s binar-y-SD.img)" binar-y-SD.img /dev/sdX
```

## 起動・終了

純正環境で充電してからカードを挿す。**ホーム → アクセサリー → 追加コンテンツ → 追加アプリ・動画 → カード → binar-y → 決定**。起動後は [マニュアル](manual.md) を参照。

通常版は停止・消音で開始する。開発版は LOG DONE で **戻る** を押す。音が出ない場合は、パターンに発音があるか、トラックが消音されていないか、出力と音量の順に確認する。停止して必要な曲を保存し、書き込み終了後に本体背面の RESET で純正環境へ戻る。

## 開発版の USB

再生停止・MIDI OFF で **U → X**。診断 USB と USB MIDI は同時に使えない。RAM 試験は [ホスト側ツール](../tools/trial.py) と [受信処理](../src/trial.inc) を使用し、転送照合後に本体で確定する。RAM の内容は RESET や電源断で失われる。実行するバイナリは信頼できるソースから自分でビルドする。
