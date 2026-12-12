# STKEY_Bringup

STKEY メイン基板の立ち上げ確認用ファームウェア（STM32G474CE）。
実装 MCU は STM32G474CET6（f63b8a5 で在庫切れの STM32G4A1 から変更。DEV_ID 0x469 を実機で確認）。
通常はブートローダーを使わず、Flash 先頭（0x08000000）から直接起動する。
UF2 ブートローダー（[`../STKEY_Boot`](../STKEY_Boot/README.md)）から起動する版もビルドできる（下の「UF2 ブートローダー用のビルド」）。

## 確認項目

### ステップ 1: SWD / HSE / ステータス LED

| 項目 | 内容 |
|---|---|
| SWD | J-Link で J4 から書き込み・デバッグ |
| HSE | X1 SG-310SCF 24MHz をバイパスモードで起動し、TIM17（入力 MCO = HSE/16。MCO はピンに出さない）で HSI16 を基準に周波数を実測。24MHz ±3% なら PLL で SYSCLK 170MHz に切り替える。動作中は CSS で HSE の停止を監視 |
| ステータス LED | D43（PB12、High で点灯） |

### ステップ 2: USB の認識（HID キーボードのみ）

| 項目 | 内容 |
|---|---|
| USB クロック | HSI48 を CRS で USB SOF に同期（24MHz の HSE では SYSCLK 170MHz と 48MHz を両立できないため PLLQ は使わない） |
| スタック | TinyUSB 0.21.0（git submodule `tinyusb`、stm32_fsdev ドライバ） |
| ディスクリプタ | VID 0x31BF / PID 0x0005、ブートキーボード 1 インターフェース（EP 0x81、1ms ポーリング）、シリアルは MCU の UID |
| SW42 | USER_SW（PB10、内部プルアップ、Low で押下）。ステップ 2 では押している間 `a` を送っていた。ステップ 3 からは押した回数を数えるだけ |
| ホストからの LED | キーボード LED の出力レポート（Caps Lock など）を `g_bringup.host_leds` に保存し、RTT に出力 |

HID と MIDI の複合デバイス化は、ステップ 6（エンコーダー）で行った。

### ステップ 3: キースキャン

| 項目 | 内容 |
|---|---|
| 行 | U4（74HC164）の Q0〜Q3 = QA〜QD。Low で選択（164_A = PC14、164_CLK = PC13） |
| 列 | Q0〜Q7 = U1（74HC165）D0〜D7、Q0_2 / Q1_2 = U2 D0 / D1。10k プルアップ、Low で押下 |
| エンコーダーの押し込み | ENC1〜4_SW = U3 D0〜D3（行に関係なく毎回読む） |
| チェーン | U3 → U2 → U1 → 165_QH（PB9）。165_SL = PB7、165_CLK = PC15。最初に出るのは U1 D7 |
| タイミング | 1ms ごとに 1 行を読み、すぐ次の行を選ぶ。各行はラッチまで約 1ms 待つ（各スイッチに並列の 100nF と 10k のプルアップで時定数 1ms）。全 4 行で 4ms。シフトクロックは約 500kHz（PC13〜PC15 はバックアップ領域のピンで 2MHz 以下） |
| チャタリング除去 | 同じ値を 2 スキャン続けて読んだら確定（キー）。押し込みは 4 回 |
| 送信 | US 配列の位置で送る: 1 行目 `1`〜`0`、2 行目 `q`〜`p`、3 行目 `a`〜`;`、4 行目 `z x c v`・（なし）・（なし）・`m , . /` |

SW35 / SW36（4 行目の 5・6 列）はスイッチがないため、キーは 38 個。U2 の D2〜D7 と U3 の D4〜D7 は回路図で未接続（入力が浮いている）なので無視する。

短い待ち時間は SysTick のカウンタで測る。DWT の CYCCNT は、J-Link が切断時に DEMCR.TRCENA を消すと止まって待ちから抜けられなくなるので使わない。

### ステップ 4: ADC（アナログスティック）

| 項目 | 内容 |
|---|---|
| 接続 | J1 / J2（JST SH 4 ピン）からジョイスティック基板（STKEY-Stick、ADA-2765）へ。1 = VCC、2 = X、3 = Y、4 = GND |
| チャンネル | J1: X = PB2（ADC2_IN12）、Y = PA0（ADC2_IN1）。J2: X = PA4（ADC2_IN17）、Y = PA5（ADC2_IN13）。並びは STK と同じ（STK の PA1 のボリュームはない） |
| 基準電圧 | VREF+ = VCC（FB4 経由）。スティックの電源と同じ 3.3V なので比率で読める |
| ADC | ADC2、クロック SYSCLK / 4 = 42.5MHz、12 ビット、サンプリング 640.5 サイクル、オーバーサンプリング 16 回 >> 4。4 チャンネルを連続で変換し、一巡は約 1ms |
| DMA | DMA1 チャンネル 2、循環モードで `adc_buffer` へ書き込む。DMA は CCM SRAM に届かないので、起動時にバッファの位置を確かめる |
| 中心値 | 起動 0.1 秒後から 64ms の平均。電源投入直後はスティックに触らない |

### ステップ 5: RGB LED

| 項目 | 内容 |
|---|---|
| 接続 | RGB_LED（PA15、TIM8_CH1、AF2）→ ICLED1 の DIN → … → ICLED8（DOUT は開放）。LED は Würth 1312020030000（STK と同じ）、VCC 3.3V 給電 |
| 配置 | ICLED1〜4 は ENC1・ENC2 の下に左から、ICLED5〜8 は ENC3・ENC4 の下に左から並ぶ |
| 信号 | 1 個あたり 24 ビット、G・R・B の順、上位ビットから。TIM8 を 170MHz / 12 で動かし、1 ビット 15 カウント（1.06µs）。`1` は 12 カウント（0.85µs）、`0` は 4 カウント（0.28µs）High。タイミングは STK と同じ |
| 送信 | TIM8 は CCR1 = 0 で常に PWM を出し、フレームの間は PA15 を Low に保つ。フレームは TIM8 の更新イベントで DMA1 チャンネル 3 が次の値を CCR1 のプリロードに書く（値が有効になる 1 ビット前に書くので余裕がある）。最後の値は 0 |
| テスト表示 | 明るさ 1/8 で、全部赤 → 緑 → 青 → 白（各 1 秒）→ ICLED1〜8 を 1 個ずつ白（各 0.5 秒）を繰り返す。20ms ごとに送り直す |

### ステップ 6: ロータリーエンコーダーと HID + MIDI 複合デバイス

| 項目 | 内容 |
|---|---|
| 部品 | Bourns PEC11R-4220F-S0024（24 クリック / 24 パルス。1 クリックで A/B が 1 周期） |
| 接続 | ENC1: A = PB3、B = PB4。ENC2: A = PB5、B = PB6。ENC3: A = PA8、B = PA9。ENC4: A = PB0、B = PB1。10k プルアップ、コモンは GND。押し込みはキースキャンの U3 で読む。PB3 / PB4 はリセット後 JTAG のピンだが、SWD だけ使うので入力に切り替える |
| 読み取り | TIM7 の割り込みで 250µs（4kHz）ごとに 8 本を読む。同じ値が 2 回続いたら受け付け、状態遷移表で +1 / -1 を足す。A と B が同時に変わったら `invalid` に数える |
| クリックの判定 | 4 遷移で 1 クリック。クリック位置で止まる状態は決まっていない（この基板では ENC1 は A・B とも High、ENC2〜4 は A High・B Low か A・B とも High、ENC3 は A Low・B High でも止まった。A か B の切り替わりがクリック位置に近い）ので、止まる状態ではなく遷移の合計で数える。50ms 動かなければ端数を整える（3 遷移は 1 クリック、1 遷移は捨てる、半クリックの 2 遷移はそのまま残す） |
| 向き | 時計回り = A が B より先に変わる（3 → 1 → 0 → 2 → 3）。実機で確認済み |
| USB | VID / PID は同じ、bcdDevice を 0x0002 に上げた。インターフェース 0 = HID キーボード、1・2 = MIDI（Audio Control + MIDI Streaming、EP 0x02 / 0x82、64 バイト）。Windows では USB Composite Device の下に HID キーボードと MIDI デバイス「STKEY (bring-up)」が出る |
| MIDI のテスト出力 | チャンネル 1。ENCn の回転 = CC(15+n)（CC16〜CC19）、64 から 1 クリックごとに ±1（0〜127）。ENCn の押し込み = ノート (59+n)（60〜63）のノートオン（ベロシティ 100）/ ノートオフ。ホストからの MIDI は読み捨てる |

サブモジュールを含めて取得する:

```powershell
git submodule update --init STM32CubeIDE/STKEY_Bringup/tinyusb
```

### LED の表示

| 点滅 | 意味 |
|---|---|
| 1Hz（500ms ごとに反転） | 正常。HSE から PLL 170MHz で動作中 |
| 5Hz（100ms ごとに反転） | HSE またはクロック設定の異常。HSI16 のまま動作中。原因は `g_bringup.error` か RTT 出力で確認 |
| 点灯したまま | `Error_Handler` |
| 消灯したまま | ファームウェアが起動していない（電源、書き込み、BOOT0 を確認） |

### `g_bringup`（デバッガで読む状態）

| メンバー | 内容 |
|---|---|
| `magic` | 初期化後に `0x53544B59` |
| `error` | 0=OK、1=HSE が起動しない、2=HSE の実測がタイムアウト、3=HSE の周波数が範囲外、4=PLL の設定に失敗、5=CSS が HSE の停止を検出 |
| `hse_ready` | 1: HSERDY が立った |
| `hse_measured_hz` | HSE の実測値（Hz）。HSI16 の精度（±1%）に依存する |
| `sysclk_source` | RCC_CFGR.SWS（1=HSI16、3=PLL） |
| `sysclk_hz` | クロック設定後の SystemCoreClock |
| `css_detected` | 1: CSS が HSE の停止を検出した |
| `blink_count` | LED を反転した回数 |
| `usb_init_ok` | 1: USB クロック設定と `tusb_init()` が成功 |
| `usb_mounted` | 1: ホストに構成された |
| `usb_suspended` | 1: サスペンド中 |
| `usb_mount_count` | `tud_mount_cb()` が呼ばれた回数 |
| `host_leds` | 最後に受けたキーボード LED レポート（bit1 = Caps Lock） |
| `user_sw_presses` | SW42 を押した回数（チャタリング除去後） |
| `keys_sent` | キーが 1 つ以上押されたレポートを送った回数 |

### `g_keyscan`（キースキャンの状態）

| メンバー | 内容 |
|---|---|
| `magic` | 初期化後に `0x4B534341` |
| `scan_count` | 全 4 行のスキャン回数（約 250 回/秒） |
| `raw[4]` | 行ごとの 24 ビットの読み値（bit23 = U1 D7 … bit0 = U3 D0、Low で押下） |
| `keys[4]` | 行ごとの確定したキー状態（bit n = 列 n+1 が押されている） |
| `seen[4]` | リセット後に 1 回以上押されたキー |
| `enc_sw` / `enc_sw_seen` | エンコーダーの押し込み（bit n = ENC(n+1)_SW）と、押されたことがあるもの |
| `seen_count` | 押されたことがあるキーの数（全部押すと 38） |
| `unexpected` | スイッチのない位置で押下を検出した回数 |

### `g_sticks`（アナログスティックの状態）

配列の並びは J1 X、J1 Y、J2 X、J2 Y。値は 0〜4095。

| メンバー | 内容 |
|---|---|
| `magic` | 初期化後に `0x53544B53` |
| `init_ok` | ADC の較正と DMA の開始に成功したら 1 |
| `dma_cycles` | 4 チャンネルの変換が一巡した回数（約 1000 回/秒） |
| `adc_errors` | ADC のエラー（オーバーラン、DMA エラー）の回数 |
| `raw[4]` | 最新の値 |
| `center[4]` | 起動時の中心値（測るまでは 0） |
| `min[4]` / `max[4]` | 中心値を測った後の最小値と最大値 |

### `g_leds`（RGB LED の状態）

| メンバー | 内容 |
|---|---|
| `magic` | 初期化後に `0x53544B4C` |
| `init_ok` | TIM8 と DMA の開始に成功したら 1（TIM8 が 170MHz のときだけ動かす） |
| `frames_sent` | 送り終えたフレームの数（約 50 回/秒） |
| `dma_errors` | DMA のエラーの回数 |
| `busy_skips` | 前のフレームの送信中で送れなかった回数 |
| `phase` | テスト表示の段階（0〜3 = 赤・緑・青・白、4〜11 = ICLED1〜8） |

### `g_enc`（エンコーダーの状態）

配列の並びは ENC1〜ENC4。

| メンバー | 内容 |
|---|---|
| `magic` | 初期化後に `0x53544B45` |
| `init_ok` | TIM7 の読み取りを始めたら 1 |
| `sample_count` | TIM7 で読んだ回数（4000 回/秒） |
| `states` | 現在の A/B（1 個あたり 2 ビット、bit1 = A、bit0 = B。ENC1 が最下位） |
| `position[4]` | クリック数（符号付き、+ = 時計回り） |
| `cw[4]` / `ccw[4]` | 時計回り / 反時計回りのクリック数 |
| `invalid[4]` | A と B が同時に変わった回数（読み取りの取りこぼし） |
| `rest_seen[4]` | 100ms 以上止まっていた状態（bit n = 状態 n） |
| `midi_sent` / `midi_dropped` | 送った MIDI メッセージ / 送れなかったメッセージ（未接続や FIFO がいっぱい） |

## ビルド

STM32CubeIDE 2.1.1 に同梱のツール（GNU Tools for STM32、Ninja）を `C:\ST\STM32CubeIDE_*` から自動で探す。
別の場所にある場合は、環境変数 `STM32_TOOLCHAIN_PATH`（arm-none-eabi-gcc があるフォルダー）と `STM32_NINJA_PATH` で指定する。
CMake は 3.22 以上が必要。

```powershell
cmake --preset Debug
cmake --build --preset Debug
```

成果物は `build/Debug/STKEY_Bringup.elf` / `.hex` / `.bin`。

### UF2 ブートローダー用のビルド

プリセット `Debug-App` / `Release-App`（CMake オプション `STKEY_BOOT_APP=ON`）は、アプリ領域（0x08008000、460KB）に配置し、`VECT_TAB_OFFSET` を 0x8000 にする。
ビルド後に `../tools/bin2uf2.py` で `.uf2` も作る（Python 3 が必要）。

```powershell
cmake --preset Release-App
cmake --build --preset Release-App
```

`build/Release-App/STKEY_Bringup.uf2` を、UF2 モードの STKEY（ドライブ `STKEYBOOT`）にコピーすると書き込まれる。

## 書き込み（J-Link）

J4 のピン配置: 1=GND、2=NRST、3=GND、4=SWCLK、5=VCC（3.3V、J-Link の VTref に接続）、6=SWDIO。
基板は USB-C から給電する。

```powershell
.\jlink\flash.ps1
```

`Debug` / `Release` は Flash 先頭から書くので、UF2 ブートローダーを上書きする。
`Debug-App` / `Release-App` は、ブートローダーを書き込み済みの基板に使う。メタデータのページ（0x0807F000）を消してから書くので、ブートローダーは CRC を確かめずにこのアプリを起動する。

```powershell
.\jlink\flash.ps1 Release-App
```

実行中のターゲットを止めずに、`g_bringup`、`g_keyscan`、`g_sticks`、`g_leds`、`g_enc` と RCC レジスタを読み出す:

```powershell
.\jlink\status.ps1
```

## デバッグ

J-Link GDB Server を起動して、GDB からつなぐ。

```powershell
& "C:\Program Files\SEGGER\JLink\JLinkGDBServerCL.exe" -device STM32G474CE -if SWD -speed 4000 -port 2331
```

別のターミナルで:

```powershell
& (Get-ChildItem 'C:\ST\STM32CubeIDE_*\STM32CubeIDE\plugins\*gnu-tools-for-stm32*win32*\tools\bin\arm-none-eabi-gdb.exe' | Select-Object -First 1).FullName build\Debug\STKEY_Bringup.elf -ex "target remote :2331" -ex "monitor reset" -ex "load" -ex "break main" -ex "continue"
```

RTT（チャネル 0）のログは、GDB Server か J-Link Commander の接続中に `JLinkRTTClient.exe` で読める。

## 構成

| パス | 内容 |
|---|---|
| `Core/Src/main.c` | 立ち上げ確認の本体（HSE の起動と実測、クロック設定、LED） |
| `Core/Src/stm32g4xx_it.c` | 例外ハンドラ。NMI は CSS 用、USB_HP / USB_LP は TinyUSB へ |
| `Core/Src/keyscan.c` | キーマトリクスとエンコーダー押し込みのスキャン |
| `Core/Src/sticks.c` | アナログスティックの ADC と DMA、割り込みハンドラー |
| `Core/Src/rgb_led.c` | RGB LED の TIM8 と DMA、割り込みハンドラー、テスト表示 |
| `Core/Src/encoder.c` | エンコーダーの読み取り（TIM7 割り込み）と MIDI のテスト出力 |
| `Core/Src/usb_hid.c` | USB クロック設定、TinyUSB の初期化とコールバック、キーと MIDI の送信 |
| `Core/Src/usb_descriptors.c` | USB ディスクリプタ（HID キーボード + MIDI） |
| `Core/Inc/tusb_config.h` | TinyUSB の設定 |
| `Core/Src/stm32g4xx_hal_msp.c` | PB4 / PB6（ENC1_B / ENC2_B）の UCPD dead battery プルダウンを解除 |
| `Drivers/` | STM32G4 HAL / CMSIS（[C4NDY_STK](https://github.com/yamamo2shun1/C4NDY/tree/main/STM32CubeIDE/C4NDY_STK) からコピー。HAL 1.2.4。`stm32g474xx.h` は cmsis-device-g4 v1.2.4 から取得） |
| `Core/Startup/startup_stm32g474xx.s` | cmsis-device-g4 v1.2.4 のテンプレート |
| `Core/Src/SEGGER_RTT*.c` | SEGGER RTT（C4NDY_STK からコピー） |
| `STM32G474CETX_FLASH.ld` | Flash 512KB 全体と RAM 128KB（SRAM1＋SRAM2＋CCM SRAM の連続エイリアス）を使う |
| `STM32G474CETX_APP.ld` | UF2 ブートローダー用（`STKEY_BOOT_APP=ON`）。Flash はアプリ領域 0x08008000〜（460KB） |
| `jlink/` | J-Link 用の書き込み・状態読み出しスクリプト |
