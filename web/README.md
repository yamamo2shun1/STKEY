# STKEY のウェブサイト（紹介ページと STKEY Configurator）

STKEY の紹介ページと、STKEY Configurator（キーマップ、スティック、エンコーダーの LED をブラウザから変える設定ツール）をまとめたサイト。Next.js の静的書き出し（`out/`）で作る。

| ページ | URL | 内容 |
|---|---|---|
| 紹介ページ | https://stkey.jumbleq.io/ | 一般のユーザー向けの紹介。写真、特長、仕様、ファームウェアの更新手順（ダウンロードのボタンに、GitHub Releases の最新版の番号と公開日を出す） |
| STKEY Configurator | https://stkey.jumbleq.io/configurator/ | 設定ツール。WebHID で STKEY の設定用 HID（[Confiseur](https://github.com/yamamo2shun1/Confiseur) と同じ通信仕様）につなぐ |

2 つのページは同じヘッダー（`app/site-header.tsx`）を使う。

## Configurator でできること

- 2 つのレイアウトそれぞれの normal 層・upper 層（4 行 × 10 列）と、左右のスティック（8 方向）のキーと修飾キーを変える
- 「Sticks (Upper)」で、Upper を押している間にスティックを倒したときのキーを、方向ごとに変える（0.9.6 以降のファームウェアだけ。古いファームウェアでは更新を促す表示を出す）
- 「Sticks」と「Sticks (Upper)」の下の欄で、スティックの左右と斜めの境界の角度を 10〜45° の間で変える（初期値 22.5°、左右のスティックとレイアウト 1 / 2 で共通。設定用 HID のコマンド 0xFE、0.9.7 以降のファームウェアだけ）。保存すると、入力テストの扇形の表示も変わる
- エンコーダーの LED の色（normal の色）と明るさを変える
- 「Encoder MIDI」で、エンコーダーの MIDI チャンネル（すべてのエンコーダーで共通）と、各エンコーダーの左右の Control Change の番号を変える。レイアウト 1 / 2 で共通（設定用 HID のコマンド 0xFD。答えない古いファームウェアでは、固定の値と更新を促す表示を出す）。Upper の行では、Upper のキーを押している間に送る CC（押したら 127、離したら 0）の番号と、送るかどうかを変える（0.9.4 以降のファームウェアだけ。Upper を押している間はこの欄が光る）。各欄の横の選択で、そのエンコーダーの側の出し方を、絶対値（Absolute）か 3 種類の相対値（Relative 64 = Binary offset、Relative 2's = Two's complement、Relative sign = Sign magnitude）から選ぶ（0.9.5 以降のファームウェアだけ）。同じ番号を 2 か所以上に付けると、注意を出す。各エンコーダーでいま選んでいる側の欄は色を付け、STKEY でエンコーダーを回すと、その欄を少しの間光らせる（入力テストと一緒に、0xFB で約 30ms ごとに読む）
- 「Write & save」で、すべての設定を STKEY に送って Flash に保存する（送った設定はすぐ効く）
- 「Factory reset」で、ファームウェアの初期値に戻して保存する
- 「Enter UF2 mode」で、STKEY を UF2 モード（ドライブ `STKEYBOOT`）で再起動する（設定用 HID のコマンド 0xFA）
- 「Firmware and defaults」に、つないでいる STKEY のファームウェアのバージョンと、直前に起動した理由（電源投入、電圧低下、ソフトウェアのリセット、リセットボタン、ウォッチドッグ）、電源投入からの起動回数を出す（設定用 HID のコマンド 0xFC。答えないファームウェアは「v0.9.0 or earlier」、起動の理由は 0.9.1 では出ない）
- 「Input test」で、キー入力を入力欄で確かめ、左右のスティックの位置と方向（割り当てたキー）を見る。スティックの位置は設定用 HID のコマンド 0xFB で約 30ms ごとに読む。0xFB に答えない古いファームウェアでは、スティックの欄に更新を促す表示を出す

upper の LED の色はファームウェアで使っていないので、読んだ値をそのまま書き戻す。shift の色も同じだが、出し方を選べるファームウェアでは「Encoder LEDs」に色を 2 つ並べ、左の「Value 0」で絶対値の側の値 0 の色（shift の色）を、右の「127 / Relative」で値 127 と相対値の側の色（normal の色）を変えられる。

## 使い方

1. デスクトップの Chrome か Edge、または Android の Chrome でページを開く。WebHID は https か localhost でだけ使える。
2. 「Connect」を押して STKEY を選ぶ。一度許可すると、次からはつないだときに自動でつながる。
3. キーを選んで右の欄で変え、「Write & save」を押す。

## 開発

Node.js 22.13 以上。

```
npm install
npm run dev        # http://localhost:3000
npm test           # 単体テスト、lint、ビルド
npm run build      # out/ に静的ファイルを書き出す
```

サブパス（GitHub Pages の `/STKEY` など）で公開するときは、ビルド時に `NEXT_BASE_PATH=/STKEY` を指定する。

## 公開（GitHub Pages）

`main` に `web/` か `.github/workflows/pages.yml` の変更が push されると、GitHub Actions（`../.github/workflows/pages.yml`）が単体テスト・lint・ビルドをして GitHub Pages に置く。Actions のページから手動でも動かせる（workflow_dispatch）。

GitHub Releases でリリースを公開したときにも動く。紹介ページは最新のリリースの番号と公開日をビルド時に GitHub API から読むので、リリースのたびに作り直す必要がある。リリースのイベントはタグの上で動き、`github-pages` 環境は `main` からしか公開できないので、このときは `main` の上でワークフローを動かし直すだけにする（`rebuild-on-release` ジョブ）。GitHub に届かないときは、番号と日付を出さずに最新のリリースへのリンクだけにする（ビルドは止めない）。

- リポジトリの Settings → Pages で、Source を「GitHub Actions」、独自ドメインを `stkey.jumbleq.io` にしている（DNS は `yamamo2shun1.github.io` への CNAME）。
- `NEXT_BASE_PATH` には `actions/configure-pages` が返すパスを渡す。独自ドメインではルートに置くので空になる（独自ドメインをやめると `/STKEY` になる）。
- カードの写真やページの URL は、`app/layout.tsx` の `SITE_URL`（`https://stkey.jumbleq.io`）から作る。公開先を変えたときは、ここも変える。

## ファイル

| ファイル | 内容 |
|---|---|
| `app/hid/protocol.ts` | 設定用 HID のレポートの組み立てと読み取り（`../STM32CubeIDE/STKEY/Core/Src/config_hid.c` と同じ仕様） |
| `app/hid/keycodes.ts` | キーコードの一覧（名前は Confiseur の TOML と同じ、値はファームウェアの `keymap.h` と同じ） |
| `app/hid/transport.ts` | WebHID で 1 つずつ要求を送り、返事を待つ。Android の Chrome は、レポート ID のない STKEY の返事でも先頭の 1 バイトを `reportId` に回し、残りの 31 バイトだけを渡すので、その 1 バイトを先頭に戻して 32 バイトにする（`protocol.ts` の `inputReportBytes`） |
| `app/hid/use-stkey.ts` | 接続・読み込み・書き込みの状態を持つ React フック |
| `app/layout.tsx` | 全ページ共通のフォント（Inter、Space Grotesk、JetBrains Mono。`next/font` でビルド時に取り込む）とメタデータ（Discord や X にリンクを貼ったときのカードの OGP / Twitter のタグを含む） |
| `app/opengraph-image.jpg`、`app/twitter-image.jpg` | リンクを貼ったときのカードの写真（1200 × 630）。`images/stkey-desk.jpg` と同じ写真を横長に切り抜き、ロゴを重ねたもの。同じ名前の `.alt.txt` はその説明文。Configurator のページは `app/configurator/page.tsx` でこの写真を指している |
| `app/stkey-logo.tsx` | ヘッダーとフッターに出すロゴ（`../docs/logo/stkey-logo-on-dark.svg` と同じ形） |
| `app/favicon.ico`、`app/apple-icon.png` | タブとホーム画面のアイコン。元の図形と作り分けは [`../docs/logo/README.md`](../docs/logo/README.md) |
| `app/site-header.tsx` | 紹介ページと Configurator で共通のヘッダー |
| `app/latest-release.ts` | 最新のファームウェアのリリース（番号、ページ、公開日）をビルド時に GitHub API から読む |
| `app/page.tsx` | 紹介ページ（`/`） |
| `app/configurator/page.tsx` | Configurator のページ（`/configurator/`） |
| `app/configurator/configurator.tsx` | Configurator の画面 |
| `app/configurator/input-test.tsx` | 入力テスト（キー入力の欄とスティックの表示） |
| `app/globals.css` | スタイル（共通のヘッダー、Configurator、紹介ページ） |
| `images/` | 紹介ページの写真（長辺 1600px に縮小したもの）。`stkey-desk.jpg` は左上にロゴを重ねてある |
| `tests/` | `protocol.ts`、`keycodes.ts`、`latest-release.ts` の単体テスト（`node --test`） |
