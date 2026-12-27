# 🛠️ ビルドと起動

[← 資料一覧](README.md) · [⬇️ 最新リリース](https://github.com/Bongorian/binar-y/releases/latest)

## 対象機種

|機種|対応範囲|
|---|---|
|PW-SH5|開発対象。キー・タッチ・ヘッドホン出力を実機で確認|
|PW-H7800|SH5 系のキー操作と内蔵スピーカー出力を実機で確認。専用 DTB は収録しない|
|PW-SH4|専用 U-Boot と DTB を生成。ARM エミュレーション試験の対象。SH5 とキー配置および使用可能な編集画面が異なる|

FORMAT 17 開発版の SD はカードへの書き込みと読み戻しを確認しました。v2.0 のファームウェアは SH4・SH5 の ARM エミュレーション、Windows CE 用の起動補助アプリは別のエミュレーションで検証しています。v2.0 の配布カードを使った実機での起動から演奏までの通し確認は未実施です。

## Linux ホスト

開発環境は Jetson（aarch64）、ARM GNU Toolchain 13.2.1。ホストの C コンパイラ、Python 3、Arm 用クロスコンパイラを使う。Ubuntu 系の依存パッケージ例を示す。

```sh
sudo apt install build-essential gcc-arm-none-eabi binutils-arm-none-eabi \
  git curl ca-certificates python3 python3-dev python3-setuptools \
  bison flex libssl-dev libgnutls28-dev swig device-tree-compiler \
  dosfstools mtools bc python3-pyelftools python3-venv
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
|`make demos`|`build/demos/` に 8 曲と連続デモを生成。試聴用の WAV ZIP とワンショットも出力|
|`make midi`|ホスト用 MIDI 書き出しツール|
|`make emulate`|ARM 命令と周辺回路モデルを使った試験。Python の unicorn が必要|
|`make dev-sd`|`binar-y-DEV.img`。USB 診断と RAM 試験用。unicorn が必要|
|`make release`|ホスト・ARM・Windows CE アプリ・FAT の試験を通し、2 種類のイメージ、ハッシュ、資料を `binar-y.zip` にまとめる|

### リリース ZIP を作る

`make release` では Python の Unicorn も使います。開発時と同じ 2.1.4 は仮想環境に入れられます。

```sh
python3 -m venv --system-site-packages .cache/release-venv
. .cache/release-venv/bin/activate
python3 -m pip install 'unicorn==2.1.4'
make release
```

## SD カード

[GitHub Releases](https://github.com/Bongorian/binar-y/releases/latest) から ZIP と `SHA256SUMS` を取得し、同じディレクトリで `sha256sum --ignore-missing -c SHA256SUMS` を実行します。ZIP のファイル名と `OK` を確認し、展開後はディレクトリ内で `sha256sum -c binar-y-SD.img.sha256` または `sha256sum -c binar-y-DEMO.img.sha256` を実行します。

**書き込み先の既存パーティションとデータは失われる。** 消去可能な予備の microSDHC を使い、ほかの外付けストレージは外す。イメージは MBR と 64 MiB の FAT32 パーティションを含む。カードの残りの領域は未割り当てになる。

1. `lsblk -o NAME,PATH,SIZE,MODEL,TRAN,LABEL,MOUNTPOINTS` を接続の前後に実行し、増えたカードを型番と容量で確認する。
2. マウントされているカードの各パーティションをアンマウントする。
3. ディスクイメージ復元ツールで `binar-y-SD.img` を**カード全体**に書き込む。イメージファイルを FAT 上にコピーする操作とは異なる。
4. 書き込みを同期し、復元ツールの照合機能で確認する。Linux では次のコマンドでも先頭からイメージのサイズ分を比較できる。`/dev/sdX` は確認したカード全体に置き換える。

```sh
sync
sudo cmp -n "$(stat -c %s binar-y-SD.img)" binar-y-SD.img /dev/sdX
```

## v2.0 の保存形式

v2.0 は FORMAT 17 の `BINAR-Y.BIN` と `SONG01.BIN`〜`SONG08.BIN`、16枠用の `PATCHES.BIN` を使います。通常版・開発版の作業曲は空です。デモ版の作業曲には SET が入り、各版の LIBRARY から個別の8曲を選べます。以前のカードの曲とプリセットは、元のイメージで開けるよう保管してください。マイク録音は既存の `TAKES.BIN`、演奏枠は `MIC.BIN` を使います。

## 旧版 FORMAT 16 への移行

FORMAT 16 を使う旧版向けの移行手順です。FORMAT 15 のカードからは `BINAR-Y.BIN` と移行したい `SONG01.BIN`〜`SONG08.BIN` を PC にコピーしてから、各ファイルを別名に変換します。

```sh
mkdir -p converted
python3 tools/migrate16.py old/BINAR-Y.BIN converted/BINAR-Y.BIN
```

公開版 v1.0 の FORMAT 14 は `migrate15.py` で FORMAT 15 にした後、`migrate16.py` を実行します。変換後のファイルは FORMAT 16 のイメージを書いた予備カードに配置します。元のカードと変換前のファイルはバックアップとして保管してください。

## 起動・終了

純正環境で充電してからカードを挿す。**ホーム → アクセサリー → 追加コンテンツ → 追加アプリ・動画 → カード → binar-y → 決定**。起動後は [マニュアル](manual.md) を参照。

通常版とデモ版は停止・消音で開始する。開発版は LOG DONE で **戻る** を押す。音が出ない場合は、パターンに発音があるか、トラックが消音されていないか、出力と音量の順に確認する。停止して必要な曲を保存し、書き込み終了後に本体背面の RESET で純正環境へ戻る。

## 開発版の USB

再生停止・MIDI OFF で **U → X**。診断 USB と USB MIDI は同時に使えない。RAM 試験は [ホスト側ツール](../tools/trial.py) と [受信処理](../src/trial.inc) を使用し、転送照合後に本体で確定する。RAM の内容は RESET や電源断で失われる。実行するバイナリは信頼できるソースから自分でビルドする。
