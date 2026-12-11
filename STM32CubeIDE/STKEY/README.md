# STKEY

STKEY メイン基板（STM32G474CET6）の本番ファームウェア。
UF2 ブートローダー（`../STKEY_Boot`）から起動する。単体では動かない。

今はキーボードとして使える段階。キーマップ、レイヤー、スティックは C4NDY STK と同じ形で動くが、エンコーダー、RGB LED、設定用 HID はまだ何もしない。キーマップは初期値だけで、変更や保存はまだできない。

## 書き換え

### UF2（ふだんの方法）

1. SW42（USER_SW）を押したまま USB ケーブルを挿す。ドライブ `STKEYBOOT` が現れる。
2. `build/Release/STKEY.uf2` を `STKEYBOOT` にコピーする。書き込みが終わると自動でリセットし、このファームウェアが起動する。

詳しくは `../STKEY_Boot/README.md`。

### J-Link（開発中）

```powershell
.\jlink\flash.ps1            # build/Debug/STKEY.hex
.\jlink\flash.ps1 Release
```

ブートローダーが書き込まれている必要がある。ブートローダーのメタデータのページ（0x0807F000）を消してから書くので、ブートローダーは CRC を確かめずに起動する。設定の領域（0x0807B000〜0x0807EFFF）は消さない。

## USB

| 項目 | 内容 |
|---|---|
| VID / PID | 0x31BF / 0x0005 |
| bcdDevice | 0x0100（`STKEY_FW_BCD`、ファームウェア 1.00） |
| 文字列 | "Yamamoto Works Ltd." / "STKEY"、シリアルは MCU の UID |

| インターフェース | 内容 | エンドポイント |
|---|---|---|
| 0 | HID キーボード（ブートプロトコル、レポート ID なし、8 バイト） | IN 0x81、1ms |
| 1 | 設定用 HID（ベンダー定義 0xFF00、レポート ID なし、IN / OUT とも 32 バイト） | OUT 0x02 / IN 0x82、10ms |
| 2、3 | MIDI（Audio Control + MIDI Streaming、ケーブル 1 本） | OUT 0x03 / IN 0x83、64 バイト |

- 設定用 HID は C4NDY STK と同じ形で、Confiseur の通信仕様（`report[0]` = 0xF0〜0xF3、`report[1]` = 0x00 読み出し / 0x01〜 書き込み）を載せる予定。ブラウザの WebHID からも開ける。今は受け取ったレポートを数えるだけで、返事はしない。
- MIDI はエンコーダー用。今は何も送らない。ホストからのメッセージは読み捨てる。
- キーボードの LED（Caps Lock など）の出力レポートは `g_stkey.host_leds` に記録する。

## 動作

| 部分 | 今の動作 |
|---|---|
| キー（38 個） | キーマップに従って送る（下の「キーマップ」） |
| スティック | 9 方向に分け、キーマップのスティックの表のキーとして送る（下の「スティック」） |
| エンコーダー | 回転の検出だけ（`g_enc.position`）。押し込みはキースキャンで読む（`g_keyscan.enc_sw`） |
| RGB LED | すべて消灯 |
| USER_LED（D43、PB12） | 1Hz の点滅 = 正常、5Hz の点滅 = HSE / クロックの異常、点灯 = Error_Handler |

## 起動

1. ブートローダーがアプリを確かめ、VTOR と MSP を設定して 0x08008000 の Reset_Handler に移る（`SystemInit()` も VTOR を 0x08008000 にする）。
2. 24MHz の HSE（SG-310SCF、バイパス）を起動し、HSI16 を基準に周波数を測ってから PLL で 170MHz にする。HSE がおかしいときは HSI16 のまま動き、RGB LED は使わない（TIM8 が 170MHz である必要があるため）。動作中に HSE が止まると CSS で HSI16 に切り替わる。
3. USB（HSI48 を CRS で USB SOF に同期）、スティック（ADC2 + DMA）、RGB LED（TIM8 + DMA）、エンコーダー（TIM7 4kHz）の順に初期化する。

ドライバーは `STKEY_Bringup` で実機確認したものを移し、立ち上げ確認用のテスト動作とログを除いて、ほかのモジュールから使う関数を足した。

## キーマップ

C4NDY STK と同じ形にしてあり、Confiseur の TOML（`layouts_STK.toml`）と同じ並びで持つ。

- 各キーは「キーコード + 修飾キーのビット」の 2 バイト。修飾キーのビットは `Null` と組み合わせて修飾キーだけを送るのにも使う。
- レイアウトは 2 つ（1 = QWERTY、2 = STK の別配列）。それぞれに normal 層、upper 層（4 行 × 10 列）と、スティック 2 本 × 9 方向の表がある。
- Upper（0xFC）を押している間は upper 層になる。normal 層で Upper のキーは、upper 層でも Upper のまま。
- キーの割り当ては押したときに決まり、離すまで変わらない。Upper を先に離しても、レイアウトを切り替えても、押したままのキーが残ったり途中で切れたりしない。
- Layout（0xFE）を押すとレイアウト 1 / 2 を切り替える。電源を切ると 1 に戻る（保存は段階 5）。
- Reset（0xF7）を離すと 0.1 秒後に再起動する。
- 同時に送れるキーは 6 つまで（ブートプロトコル）。7 つ以上のときは 6 枠すべてを ErrorRollOver（0x01）にする。修飾キーは数に入らない。
- STK のマウス（0xF0〜0xF2）とオーディオ（0xF8〜0xFB、0xFD）のキーは何もしない。

初期値は STK と同じで、4 行目だけ STKEY のスイッチの位置に合わせた（5・6 列目にはスイッチがない）。

| レイアウト 1 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 行目 | Q | W | E | R | T | Y | U | I | O | P |
| 2 行目 | A | S | D | F | G | H | J | K | L | ; |
| 3 行目 | Z | X | C | V | B | N | M | , | . | / |
| 4 行目 | Upper | GUI | Alt | Ctrl | | | ← | ↓ | ↑ | → |
| upper 1 行目 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 0 |
| upper 2 行目 | ' | ` | | GUI | | | [ | ] | - | = |
| upper 3 行目 | | CapsLock | | | | | | , | . | \ |
| upper 4 行目 | | | Layout | Ctrl | | | | | | Reset |

| レイアウト 2 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
|---|---|---|---|---|---|---|---|---|---|---|
| 1 行目 | ' | , | O | U | Y | F | G | C | R | L |
| 2 行目 | P | I | E | A | . | D | S | T | H | Z |
| 3 行目 | J | Q | ; | K | X | B | M | W | N | V |
| 4 行目 | Upper | GUI | Alt | Ctrl | | | ← | ↓ | ↑ | → |
| upper 1 行目 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 0 |
| upper 2 行目 | ' | , | | GUI | . | | [ | ] | / | - |
| upper 3 行目 | | CapsLock | | | | | = | | | \ |
| upper 4 行目 | | | Layout | Ctrl | | | | | | Reset |

スティック（両レイアウト共通、斜めは空き）: 左は 上 = Tab、左 = BS、右 = Upper、下 = Enter（STK の上と右を入れ替えた）。右は 上 = Esc、左 = 右 Shift、右 = Space、下 = 右 Ctrl（STK は 上 = 右 Shift、左 = Delete、下 = Esc）。

## スティック

- 軸の向きは実機で測った（最終の取り付け向き、左右とも同じ）。上に倒すと Y が増え、右に倒すと X が減る。
- 起動 0.1 秒後から 64 回の平均を中心にする。電源を入れるときはスティックに触らないこと。
- 判定は C4NDY STK と同じ。中心から 2048 カウントの 0.90 より遠くに倒したときだけ方向を出し、角度で 9 方向に分ける（右から反時計回りに、右 ±10°、右上 25〜65°、上 70〜110°、左上 115〜155°、左 170〜190°、左下 -155〜-115°、下 -100〜-80°、右下 -65〜-25°）。区間の間は方向なし。
- STKEY で足したこと: 一度入った方向は 0.85 まで戻すまで切れない。新しい方向（と方向なし）は 10ms 続いてから採る。素早く倒すときに途中の方向のキーが出ないようにするため。
- 各方向はキー 1 つと同じに扱う。スティックの表に upper 層はない。左スティックの右（Upper）を倒している間は、キーが upper 層になる。
- STK にあった、スティックを戻したあとキー入力をしばらく無視する処理（countReturnNeutral）は入れていない。
- 値は `Core/Src/stick_input.c` の先頭にある。

## `g_stkey`（状態）

`.\jlink\status.ps1 [Debug|Release]` で、実行中のターゲットを止めずに `g_stkey`、`g_keyscan`、`g_sticks`、`g_enc`、`g_leds` と VTOR を読み出す。引数はターゲットに書いたビルド（シンボルのアドレスを ELF から取る）。

| 項目 | 内容 |
|---|---|
| `magic` | `0x4D4B5453`（"STKM"） |
| `fw_version` | `STKEY_FW_BCD` |
| `error` | 0 = 正常、1 = HSE が起動しない、2 = HSE の測定がタイムアウト、3 = HSE の周波数が範囲外、4 = PLL の設定に失敗、5 = 動作中に HSE が止まった |
| `hse_ready` / `hse_measured_hz` | HSE の起動 / 測った周波数 |
| `sysclk_source` / `sysclk_hz` | 3 = PLL / SYSCLK |
| `css_detected` | CSS が働いた |
| `init_ok` | 初期化できたもの。bit0 USB、bit1 スティック、bit2 RGB LED、bit3 エンコーダー |
| `usb_mounted` / `usb_suspended` / `usb_mount_count` | USB の状態 |
| `host_leds` | キーボードの LED の出力レポート（bit1 = Caps Lock） |
| `keys_sent` | キーを 1 つ以上含むレポートを送った回数 |
| `config_reports` / `config_last_cmd` | 設定用 HID で受け取ったレポートの数 / 最後のレポートの先頭 2 バイト（`report[0] << 8 \| report[1]`） |
| `keymap_layout` | 今のレイアウト（0 = レイアウト 1、1 = レイアウト 2） |
| `upper_holders` | 押されている Upper キーの数（1 以上で upper 層） |
| `stick_dir` | 左 / 右スティックの方向（0 左上、1 上、2 右上、3 左、4 なし、5 右、6 左下、7 下、8 右下） |

RTT（チャネル 0）には起動時の状態を出す。

## ビルド

`STKEY_Bringup`、`STKEY_Boot` と同じツール（STM32CubeIDE 2.1.1 同梱の GNU Tools for STM32 と Ninja、CMake 3.22 以上、Python 3）を使う。
いつもブートローダー用（0x08008000 から 460KB）にリンクし、`.elf`、`.hex`、`.bin` と一緒に `.uf2` を作る（`../tools/bin2uf2.py`）。

```powershell
cmake --preset Release
cmake --build --preset Release
```

## 構成

| パス | 内容 |
|---|---|
| `Core/Src/main.c` | クロック（HSE の確認、170MHz、CSS）、初期化、メインループ、`g_stkey` |
| `Core/Src/keyboard.c` | キーマップとレイヤーを当てて HID キーボードのレポートを作る |
| `Core/Src/keymap.c`、`Core/Inc/keymap.h` | キーコード、キーマップの初期値と今のキーマップ |
| `Core/Src/config_hid.c` | 設定用 HID のレポートを受け取る（Confiseur の通信仕様を載せる場所） |
| `Core/Src/usb_device.c` | USB の初期化、キーボード・設定用 HID・MIDI の送信、TinyUSB のコールバック |
| `Core/Src/usb_descriptors.c` | USB ディスクリプタ |
| `Core/Src/keyscan.c` | キーマトリクス（74HC164 + 74HC165 ×3）、エンコーダーの押し込み |
| `Core/Src/sticks.c` | スティック（ADC2 + DMA） |
| `Core/Src/stick_input.c` | スティックの値から 9 方向を判定する |
| `Core/Src/rgb_led.c` | RGB LED（ICLED ×8、TIM8_CH1 + DMA） |
| `Core/Src/encoder.c` | エンコーダー（TIM7 4kHz で読む） |
| `Core/Inc/tusb_config.h` | TinyUSB の設定 |
| `Drivers/`、`Core/Startup/`、`Core/Src/system_stm32g4xx.c`、`Core/Src/SEGGER_RTT*.c` | `STKEY_Bringup` からコピー |
| `tinyusb/` | TinyUSB 0.21.0（git submodule） |
| `STM32G474CETX_APP.ld` | Flash 0x08008000 から 460KB と RAM 128KB（`../STKEY_Boot/Core/Inc/boot_config.h` と合わせる） |
| `jlink/` | J-Link 用の書き込み・状態読み出しスクリプト |
