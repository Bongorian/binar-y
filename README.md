<div align="center">

<h1><img src="docs/images/boot-logo.png" width="320" alt="binar-y"></h1>

**SHARP Brain のキーボードとタッチパネルで演奏する、8トラックのグルーブボックス。**

[![Release](https://img.shields.io/github/v/release/Bongorian/binar-y?label=release&color=d64000)](https://github.com/Bongorian/binar-y/releases/latest) [![Platform](https://img.shields.io/badge/Brain-PW--SH4%20%2F%20PW--SH5-56504a)](docs/build.md#対象機種) [![License](https://img.shields.io/badge/Firmware-GPL--2.0--only-56504a)](NOTICE)

**[⬇️ v2.0 のSDイメージをダウンロード](https://github.com/Bongorian/binar-y/releases/download/v2.0/binar-y-v2.0.zip)**

[操作マニュアル](docs/manual.md) · [デモ8曲](docs/demos.md) · [対応機種](docs/build.md#対象機種)

</div>

## はじめる

1. **イメージを選ぶ。** `binar-y-SD.img` は空の曲から開始。`binar-y-DEMO.img` は128小節の連続デモ **SET** を読み込んで開始します。どちらにも個別のデモ8曲が入っています。
2. **microSDHC カードに書き込む。** ZIPを展開し、イメージのSHA-256を確認して、カード全体に書き込みます。**カードの既存データは消去されます。** [照合と書き込みの手順](docs/build.md#sd-カード)
3. **Brain から起動する。** 純正メニューの **ホーム → アクセサリー → 追加コンテンツ → 追加アプリ・動画 → カード → binar-y** を開きます。
4. **PRESS を聴く。** PW-SH5 は停止中に **調べる → D → PRESS → 決定を2回**。右上の出力を **HP** または **SPK** に切り替え、低めの音量からスペースで再生します。**T1 が TREMOR、T5 が RIPSAW** です。

[デモ8曲の試聴用WAV](https://github.com/Bongorian/binar-y/releases/download/v2.0/binar-y-v2.0-demos-wav.zip)には、各曲とSETを収録しています。v2.0の曲ファイルは **FORMAT 17** です。[保存形式と旧版の扱い](docs/build.md#v20-の保存形式)

## 音色を選び、ステップを打つ

![VOICE。左の1Aはプリセット名TREMORと音源名SUBKICK、右の1BはRIPSAWとLOGICを上下に表示](docs/images/voice-engine.png)

**VOICE** ではプリセット名と音源名を上下に表示します。音色名をタップするとエンジンを、**PRESETS** をタップすると工場音色を選べます。**Q** で ENGINE とフィルターの欄を切り替えます。

自分の音色を保存するには、停止・消音して **Brain English → TONES → 保存枠を選ぶ → X → 名前を入力 → 決定を2回**。名前は8文字までです。[音色を編集して保存する手順](docs/manual.md#voiceで編集した音色を保存する)

![GRID。同じトラックの1Aと1Bを左右に表示し、1Aのステップ06をオレンジで選択](docs/images/grid5.png)

**GRID** では、同じトラックのA面とB面を並べて編集できます。作ったパターンを **SONG** の行やシーンに組み、**LIVE** でミュートや面切替を操作します。[画面と上段キーの対応](docs/manual.md#上段7キー)

### 演奏時のキー配置

PW-SH5のLIVEでは、上の2行のキーで同じ列のトラックを操作します。タッチでも MUTE 行をなぞって複数トラックを消音できます。

| 操作 | キー | 反映 |
| --- | --- | --- |
| T1〜T8 のミュート | `Q W E R T Y U I` | 押したとき |
| T1〜T8 の A/B 切替 | `A S D F G H J K` | 次の小節頭 |
| シーン1〜8 | `Z X C V B N M −` | 次の小節頭 |

## 収録内容

| | 仕様 |
| --- | --- |
| 作曲 | 8トラック、各4組のA/Bパターン、1パターン最大16ステップ。8シーンと最大64行のSONG |
| 音作り | 合成モデル23種、PCM 8枠、工場プリセット31種。WAVEの波形編集、ディレイ、マスターの歪みとコンプレッサー |
| 保存 | 起動用の作業曲、名前付きの曲8枠、ユーザープリセット16枠、名前付きマイク録音24件 |
| 接続 | ヘッドホンと内蔵スピーカー、USB MIDIホスト。内部22.05 kHz、44.1 kHz・16 bitの左右同一出力 |

PW-SH5 のキー・タッチ・ヘッドホンと、PW-H7800 の内蔵スピーカーは開発中の版で実機確認しています。PW-SH4 は専用の起動部品を同梱し、ARMエミュレーションで検証しています。機種ごとの操作差とv2.0の確認範囲は [ビルドと起動](docs/build.md#対象機種) にまとめています。

## 開発とライセンス

[ビルド・検証](docs/build.md#linux-ホスト) · [実装の設計](docs/design.md) · [資料一覧](docs/README.md)

本体と独自ツールは **GPL-2.0-only** です。Bongorian が開発・保守し、音声制御は Mingyang Li（tslmy）のドライバと Ayachika Kitazaki（kitazaki）の移植を参照しました。起動部品は Brain Hackers などの上流の成果を利用し、字形は Liberation Fonts に由来します。各部品の条件と対応ソースは [LICENSE](LICENSE)、[NOTICE](NOTICE)、[実装の出典とライセンス](docs/references.md) を参照してください。

起動画面のロゴと掲載画面は、[本体の描画コード](src/ui.c)を[ホスト試験](tests/ui.c)で実行して出力したものです。
