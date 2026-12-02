# シャドウ・オブ・ザ・ワーム 日本語化 ソース

Shadow of the Wyrm（Windows 版 1.9.1.2）用の `winmm.dll`（ゲームのフォルダに置くと日本語の文を描く）と、訳の文を組み立てる道具です。

- `dll/` … winmm.dll の本体。`build.bat`（Visual Studio の x86 の cl）で `build/release/winmm.dll` を作ります。`build.bat test` は試験用の仕組み（`SOTWJP_TEST`）を入れた `build/test/winmm.dll` を作ります（配布しません）
  - ゲームの文字の絵（1 字 1 マス）を描く所に割り込み、EUC-JP の 2 バイトを 2 マスの日本語の字として Windows のフォントで描きます
  - `SOTWJP` フォルダにある文字列表や本のファイルを、ゲームの元のファイルの代わりに読ませます
  - Xbox 系のゲームパッド（XInput）の入力をキー入力にして送ります（`SOTWJP\pad.ini` で割り当てを変更）
- `tools/extract.py` … ゲームの文字列表と本から英文を抜き出す
- `tools/check_ja.py` … 訳を検査する
- `tools/build_text.py` … 訳から `SOTWJP\` の文字列表と本（EUC-JP）を作る
- `tools/make_dist.py` … 配布用の zip を作る
- `tools/sotwctl.py` … 試験版を窓で起動し、画面を撮ったりキーを送ったりする
- `dist_src/` … 配布物に入れる説明書・パッドの設定・原作のライセンス

必要なもの: Python 3（`budoux`）、Visual Studio。
ゲーム本体と訳のファイルは各自で用意してください。
