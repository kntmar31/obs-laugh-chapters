# 笑いチャプター（OBS プラグイン / macOS）

配信中に、マイクや Discord などの音声ソースから笑い声を検出し、配信が終わったら
YouTube の概要欄にそのまま貼れるチャプター文を書き出す OBS プラグインです。

```
00:00 配信開始
12:24 笑い 1（全員）
24:53 笑い 2
```

## しくみ

- 音声フィルタ「笑いチャプター」を付けたソースの音を、0.48 秒ごとに YAMNet（Google の音声分類モデル）で判定します。
  Laughter / Giggle / Snicker / Belly laugh / Chuckle などのクラスの最大確率を「笑いの確率」とします。
- 笑いの確率がしきい値を超え続けた時間を、ひとかたまりの笑いとみなします（0.48 秒だけ下回るのは途切れとみなさず、つなげます）。
  その長さが「笑いの最低の長さ」（初期値 1 秒）以上のものだけを記録します。かたまりの中で一番高い確率が、その笑いの「強さ」です。
  これは ad-smash-digest-maker の笑いの拾い方（`find_events`）と同じ考え方です。
- 笑いは、笑い終わった時点で記録されます。
- チャプターの時刻は、**笑い始めの 10 秒前**です。
- YouTube のルールに合わせて、以下のように調整します。
  - 先頭に `00:00 配信開始` を必ず入れる
  - 配信開始から 20 秒以内の笑いは使わない
  - 前のチャプターから 10 秒未満の笑いは、前のチャプターにまとめる（複数のソースが混ざったら「（全員）」と付ける）
  - 配信終了まで 10 秒未満のチャプターは落とす
  - 1 時間を超える配信では、全行を `H:MM:SS` 形式にする
- 配信中も笑いを検出するたびにファイルを書き直すので、OBS が落ちても、それまでの分は残ります。

## 必要なもの

- Apple Silicon の Mac
- OBS Studio 31 以降
- Xcode 16 以降（App Store から）
- Homebrew で次の 2 つ

```sh
brew install cmake onnxruntime
```

## ビルドとインストール

```sh
cd obs-laugh-chapters
cmake --preset macos
cmake --build --preset macos
```

初回は OBS のソースと依存ライブラリをダウンロードするので、数分かかります。
できあがった `build_macos/RelWithDebInfo/obs-laugh-chapters.plugin` を、次の場所にコピーします。

```sh
mkdir -p ~/Library/Application\ Support/obs-studio/plugins
cp -R build_macos/RelWithDebInfo/obs-laugh-chapters.plugin ~/Library/Application\ Support/obs-studio/plugins/
```

コピーしたら、OBS を再起動します。

> `brew upgrade` で ONNX Runtime のバージョンが変わり、OBS がプラグインを読み込めなくなった場合は、ビルドとコピーをやり直してください。

## OBS での設定

1. マイクの音声ソースを右クリックし、「フィルタ」を開きます。「音声フィルタ」の「＋」から「笑いチャプター」を追加します。
2. 「ラベル」に `自分` などの名前を入れます（空欄ならソース名が使われます）。
3. Discord の音声ソースにも同じように追加し、ラベルを `友達` などにします。
4. 「笑いの判定しきい値」は 0.25、「笑いの最低の長さ」は 1.0 秒のままで、まず使ってみてください。

## しきい値の調整（配信せずに試す）

1. メニューの「ツール」→「笑いチャプター：テスト記録の開始／停止」を選びます。
2. 普通に話したり笑ったりします（Discord で友達と話しながらでも OK）。
3. もう一度同じメニューを選ぶと記録が止まり、保存先フォルダが開きます。
4. `test_…_laughs.tsv` に、検出した笑いが「経過秒・時刻・ソース・長さ(秒)・強さ」の形で並びます。
   OBS の「ヘルプ」→「ログファイル」→「現在のログを表示」にも、`笑いを検出` の行が出ます。

- 小さい笑いを拾いすぎるなら、まず「笑いの最低の長さ」を延ばします（1.5〜2 秒など）。
- 笑っていないのに拾うなら、しきい値を上げます。
- 大きな笑いまで見逃すなら、長さを短くするか、しきい値を下げます。

## 配信での使い方

設定は不要です。配信を開始すると自動で記録が始まり、終了するとチャプター文が書き出されます。

- 保存先: `~/Documents/OBS笑いチャプター/`（「ツール」→「笑いチャプター：保存先フォルダを開く」で開けます）
- `2026-11-20_210003_chapters.txt` … 概要欄に貼る文
- `2026-11-20_210003_laughs.tsv` … 検出した笑いの一覧（長さと強さつき、確認用）

YouTube は、チャプターが 3 行未満だとチャプターとして表示しません。

## 時刻のずれについて

時刻は、OBS で配信が始まった瞬間を 0 秒として数えます。YouTube のアーカイブとは数秒ずれることがありますが、
チャプターは笑いの 10 秒前から始まるので、普通は気になりません。

## ファイル構成

| パス | 内容 |
|---|---|
| `src/plugin-main.cpp` | OBS とのつなぎ（音声フィルタ、配信開始/終了、メニュー） |
| `src/detector.*` | 音声を受け取り、別スレッドで笑いを判定する |
| `src/model.cpp` | ONNX Runtime で YAMNet を動かす |
| `src/dsp.*` | 16kHz への変換と log-mel 特徴量（TF 版 YAMNet と同じ計算） |
| `src/chapters.*` | チャプター文を作るルール |
| `src/session.*` | 配信 1 回分の記録とファイル書き出し |
| `data/yamnet.onnx` | 笑い検出モデル |
| `tests/` | チャプター規則と検出処理のテスト（OBS なしでビルドできます） |
| `tools/` | モデルを ONNX に変換するスクリプトと、検証用スクリプト |

テストの実行（ONNX Runtime も OBS も不要）:

```sh
c++ -std=c++17 -o /tmp/test_chapters tests/test_chapters.cpp src/chapters.cpp && /tmp/test_chapters
c++ -std=c++17 -pthread -o /tmp/test_detector tests/test_detector.cpp src/detector.cpp src/dsp.cpp && /tmp/test_detector
```

## ライセンス

プラグインのコードは GPL-2.0（OBS プラグインテンプレートに準拠）です。
YAMNet のモデルは Apache-2.0（TensorFlow Models）で、重みは torch_audioset による PyTorch 移植版から変換しています。
