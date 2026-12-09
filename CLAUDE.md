# CLAUDE.md

OBS Studio 用プラグイン「笑いチャプター」（macOS / Apple Silicon 専用）。
配信中にマイクと Discord の音声から笑い声を検出し、配信終了後に YouTube 概要欄用のチャプター文を書き出す。
経緯・設計判断・未完の作業は `docs/HANDOFF.md` にまとめてある（Git 管理外のローカル専用ファイル。あれば作業前に読むこと）。

## ビルド

```sh
brew install cmake onnxruntime           # 初回のみ。Xcode 16 以降も必要
export DEVELOPER_DIR=/Applications/Xcode.app/Contents/Developer   # xcode-select を切り替えていない場合
cmake --preset macos                     # 初回は OBS のソースと依存物を .deps に取ってくる
cmake --build --preset macos 2>&1 | grep -E "error:|BUILD"
cp -R build_macos/RelWithDebInfo/obs-laugh-chapters.plugin ~/Library/Application\ Support/obs-studio/plugins/
```

- OBS への組み込み確認は OBS の再起動が必要。ログ（ヘルプ → ログファイル）に「笑いチャプターを読み込みました」が出れば読み込み成功
- ビルドのエラーは大量の note に埋もれるので、上のように grep して見る

## テスト

OBS・ONNX Runtime なしで、ロジック部分だけを試せる（Linux でも動く）。

```sh
c++ -std=c++17 -o /tmp/test_chapters tests/test_chapters.cpp src/chapters.cpp && /tmp/test_chapters
c++ -std=c++17 -pthread -o /tmp/test_detector tests/test_detector.cpp src/detector.cpp src/dsp.cpp && /tmp/test_detector
```

- 前処理（`src/dsp.cpp`）を変えたら、`tools/compare_patches.py` で TF 版 YAMNet の前処理（`tools/frontend_ref.py`）と一致するか確かめる

## コーディング規約

- C++17。整形は `.clang-format`（OBS テンプレート由来）に従う
- コメント・ログ・UI の文言は日本語。UI の文言は `data/locale/ja-JP.ini` と `en-US.ini` の両方に足す
- OBS に依存しない処理（`chapters` / `dsp` / `detector` / `session`）は OBS のヘッダーを include しない。OBS とのつなぎは `src/plugin-main.cpp` だけに置く
- ONNX Runtime を使うのは `src/model.cpp` だけ（テストでは差し替えている）
- 音声スレッド（`filter_audio`）では重い処理をしない。解析は `Detector` の別スレッドで行う

## 注意点

- 変更時は必ず Pull Request を作ること
- Pull Request では必ず Label を設定すること
- ファイルを削除する場合は、削除予定のファイル一覧を提示してユーザーの確認を得てから実行すること
- マージの前には必ずレビューすること
- マージした際はローカルのブランチの削除も行うこと
