# STKEY_Bringup

STKEY メイン基板の立ち上げ確認用ファームウェア（STM32G474CE）。
実装 MCU は STM32G474CET6（f63b8a5 で在庫切れの STM32G4A1 から変更。DEV_ID 0x469 を実機で確認）。
ブートローダーを使わず、Flash 先頭（0x08000000）から直接起動する。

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
| キー送信テスト | SW42（USER_SW、PB10、内部プルアップ、Low で押下）を押している間 `a` を送る |
| ホストからの LED | キーボード LED の出力レポート（Caps Lock など）を `g_bringup.host_leds` に保存し、RTT に出力 |

HID と MIDI の複合デバイス化は、エンコーダーの実装時に行う。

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
| `keys_sent` | キー押下レポートを送った回数 |

## ビルド

STM32CubeIDE 2.1.1 に同梱のツール（GNU Tools for STM32、Ninja）を `C:\ST\STM32CubeIDE_*` から自動で探す。
別の場所にある場合は、環境変数 `STM32_TOOLCHAIN_PATH`（arm-none-eabi-gcc があるフォルダー）と `STM32_NINJA_PATH` で指定する。
CMake は 3.22 以上が必要。

```powershell
cmake --preset Debug
cmake --build --preset Debug
```

成果物は `build/Debug/STKEY_Bringup.elf` / `.hex` / `.bin`。

## 書き込み（J-Link）

J4 のピン配置: 1=GND、2=NRST、3=GND、4=SWCLK、5=VCC（3.3V、J-Link の VTref に接続）、6=SWDIO。
基板は USB-C から給電する。

```powershell
.\jlink\flash.ps1
```

実行中のターゲットを止めずに、`g_bringup` と RCC レジスタを読み出す:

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
| `Core/Src/usb_hid.c` | USB クロック設定、TinyUSB の初期化とコールバック、SW42 のキー送信テスト |
| `Core/Src/usb_descriptors.c` | USB ディスクリプタ |
| `Core/Inc/tusb_config.h` | TinyUSB の設定 |
| `Core/Src/stm32g4xx_hal_msp.c` | PB4 / PB6（ENC1_B / ENC2_B）の UCPD dead battery プルダウンを解除 |
| `Drivers/` | STM32G4 HAL / CMSIS（C4NDY_STK からコピー。HAL 1.2.4。`stm32g474xx.h` は cmsis-device-g4 v1.2.4 から取得） |
| `Core/Startup/startup_stm32g474xx.s` | cmsis-device-g4 v1.2.4 のテンプレート |
| `Core/Src/SEGGER_RTT*.c` | SEGGER RTT（C4NDY_STK からコピー） |
| `STM32G474CETX_FLASH.ld` | Flash 512KB 全体と RAM 128KB（SRAM1＋SRAM2＋CCM SRAM の連続エイリアス）を使う。ブートローダー用の分割はしていない |
| `jlink/` | J-Link 用の書き込み・状態読み出しスクリプト |
