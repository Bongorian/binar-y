<div align="center">

<h1><img src="docs/images/boot-logo.png" width="320" alt="binar-y"></h1>

**SHARP Brain で演奏・作曲する、8トラックのグルーブボックス。**

Brain のキーボードとタッチペンで、リズムを打ち込み、シンセの音を作り、<br>
内蔵マイクで録った音を曲に組み込めるベアメタルファームウェアです。

[![最新リリース](https://img.shields.io/github/v/release/Bongorian/binar-y?label=release&color=d64000)](https://github.com/Bongorian/binar-y/releases/latest)
[![ビルドとテスト](https://github.com/Bongorian/binar-y/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/Bongorian/binar-y/actions/workflows/ci.yml)
[![ファームウェアのライセンス GPL-2.0-only](https://img.shields.io/badge/firmware-GPL--2.0--only-56504a)](NOTICE)

**[⬇️ SD イメージを入手][latest]**

[🎧 デモを試聴][demo-wav] · [📖 操作マニュアル](docs/manual.md) · [対応機種](docs/build.md#対象機種)

</div>

![GRIDでトラック1のA面とB面を左右に並べ、A面のステップ06を編集中](docs/images/grid5.png)

## はじめる

必要なのは **SHARP Brain と書き込み用の microSDHC カード**です。PW-SH5 が主な開発対象です。PW-H7800 ではキー操作と内蔵スピーカーを開発版で実機確認し、PW-SH4 向けには専用の起動部品を同梱しています。機種別の操作差と v2.0 の検証範囲を確認してからお試しください。[対応機種と検証範囲](docs/build.md#対象機種)

1. **イメージを選ぶ。** [v2.0 の ZIP][sd-v2] に2種類のイメージが入っています。空の曲から作るなら `binar-y-SD.img`、128小節の連続デモ **SET** から始めるなら `binar-y-DEMO.img`。どちらでも個別のデモ8曲を開けます。
2. **カードに書き込む。** SHA-256 を照合し、イメージをカード全体に書き込みます。**カードの既存データは消去されます。** [SD カードの作成手順](docs/build.md#sd-カード) · [v2.0 の保存形式と旧版の曲](docs/build.md#v20-の保存形式)
3. **Brain の純正メニューから起動する。** **ホーム → アクセサリー → 追加コンテンツ → 追加アプリ・動画 → カード → binar-y → 決定**。起動時は消音されています。[起動・終了の手順](docs/build.md#起動終了)

## ⚡ デモで音を聴く

PW-SH5 では停止中に **調べる → D → PRESS → 決定を2回**。出力を **HP** または **SPK** に切り替え、低めの音量からスペースで再生します。**T1 の TREMOR** は深い胴鳴りのキック、**T5 の RIPSAW** は粗い倍音を持つベースです。LIVE でほかのトラックをミュートすると、それぞれの音を聴けます。[デモ8曲の紹介](docs/demos.md) · [試聴用 WAV][demo-wav]

## 🎛️ 作曲・音作り・演奏

| 機能 | できること |
| --- | --- |
| **シーケンサー** | 8トラックそれぞれに4組の A/B パターン。1パターンは最大16ステップ。GRID で A面と B面を並べ、再生しながら編集できます。 |
| **シンセとプリセット** | 23種類の合成モデル、31種類の工場プリセット、16枠のユーザープリセット。VOICE で音源を切り替え、エンベロープやフィルターを調整し、WAVE では波形をペンで描けます。 |
| **サンプラーとマイク** | 8つの PCM 演奏枠。内蔵マイクの録音を名前付きで24件まで SD に保存し、演奏枠へ呼び出せます。PC と WAV の入出力にも対応しています。 |
| **ソングとライブ** | 8シーンと最大64行のソング構成。LIVE でのミュートと小節頭での A/B 切替、ディレイ、マスターの歪みとコンプレッサー。 |

![VOICEでプリセット名TREMOR・RIPSAWと音源名SUBKICK・LOGICを上下に表示](docs/images/voice-engine.png)

VOICE で音色名をタップすると**エンジン**を、**PRESETS** をタップすると**名前付きプリセット**を選べます。編集した音色は LIBRARY の **TONES** に名前を付けて保存できます。[音色を編集して保存する](docs/manual.md#voiceで編集した音色を保存する) · [マイク録音と PC への取り出し](docs/manual.md#マイク録音)

## リポジトリと開発

| 場所 | 内容 |
| --- | --- |
| [`src/`](src/) | Brain 向けファームウェア。発音、シーケンサー、画面、機器制御。 |
| [`tools/`](tools/) | SD イメージの作成、デモ生成、録音・WAV の変換。 |
| [`tests/`](tests/) | 音源、保存、画面、入力の試験と ARM エミュレーション。 |
| [`docs/`](docs/) | 操作マニュアル、起動・ビルド手順、設計、上流の出典。 |

Linux でのビルドは `make`、ホスト試験は `make check`、SD イメージの生成は `make sd` です。依存パッケージとエミュレーションの手順は [ビルドと検証](docs/build.md#linux-ホスト) にあります。起動画面のロゴと上の画面画像は、[本体の描画コード](src/ui.c)を[ホスト試験](tests/ui.c)から実行して出力しています。

## ライセンスとクレジット

ファームウェアと独自ツールは **GPL-2.0-only** です。Bongorian が開発・保守し、BU26154 の音声制御は Mingyang Li（tslmy）のドライバと Ayachika Kitazaki（kitazaki）の移植を参照しています。起動部品は Brain Hackers などの成果を利用し、画面の字形は Liberation Fonts に由来します。[LICENSE](LICENSE) · [NOTICE](NOTICE) · [寄与・部品ごとのライセンス](docs/references.md) · [v2.0 の対応ソース][sources-v2]

[latest]: https://github.com/Bongorian/binar-y/releases/latest
[sd-v2]: https://github.com/Bongorian/binar-y/releases/download/v2.0/binar-y-v2.0.zip
[demo-wav]: https://github.com/Bongorian/binar-y/releases/download/v2.0/binar-y-v2.0-demos-wav.zip
[sources-v2]: https://github.com/Bongorian/binar-y/releases/download/v2.0/binar-y-v2.0-sources.zip
