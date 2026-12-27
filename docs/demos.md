# 🎵 デモ 8 曲

[← 資料一覧](README.md)

![8曲を選べるライブラリのDEMOSタブ](images/demos.png)

PW-SH5 では停止中に **調べる → D**。または **Brain English → DEMOS** を開きます。上下またはタップで選び、**決定 → 決定** で読み込みます。出力を HP または SPK にしてスペースで再生します。

| 曲 | BPM | 小節 | 1周 | 音と展開 |
|---|---:|---:|---:|---|
| 01 PRESS | 150 | 96 | 2:34 | 四つ打ち。T1 の TREMOR と T5 の RIPSAW、裏拍の SUB |
| 02 RIVET | 160 | 96 | 2:24 | 5ステップのハット、13パルスの PLUK、低い LOGIC ベース |
| 03 BREACH | 168 | 100 | 2:23 | 折り返した RIPSAW、FOLD、ずらしたキックと連打 |
| 04 SPLIT | 135 | 88 | 2:36 | 長いキックと SUB、BELL・VOW の掛け合い、ダブディレイ |
| 05 CINDER | 175 | 96 | 2:12 | PCM のキック・クラップ・ハットに ACID と LOGIC を重ねる |
| 06 BASALT | 144 | 96 | 2:40 | REES と WAVE の低音、ハーフタイムのスネア、金属ノイズ |
| 07 SHIVER | 180 | 104 | 2:19 | PCM スネアのブレイクビーツ、BEND とカスタム WAVE |
| 08 VOLTAGE | 147 | 96 | 2:37 | カスタム WAVE、ハードシンク、リゾナンスを上げた ACID |

各曲に12行のソング構成があり、ミュート、A/B、移調、場面ごとのFXで展開します。PRESS の二つの音を単独で聴くには、LIVE の MUTE 行で T1 または T5 以外を消音します。VOICE には基本音色として TREMOR または RIPSAW が表示されます。別のエンジンやプリセットを試すときは、VOICE の音色名または PRESETS をタップします。[音色を編集して保存する手順](manual.md#voiceで編集した音色を保存する)

DEMO01.BIN〜DEMO08.BIN は読み取り専用です。編集結果は **調べる → X** でユーザーの曲枠へ保存できます。別の曲を読み込むと RAM 上の作業曲が置き換わります。

通常版は空の作業曲で起動します。連続デモ版の作業曲は PRESS・RIVET・BREACH・SPLIT のモチーフをつないだ128小節の SET です。[生成コード](../tools/demo.c) は8曲とSETを生成します。[GitHub Releases](https://github.com/Bongorian/binar-y/releases/latest) には試聴用の WAV もあります。
