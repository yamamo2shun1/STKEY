# STKEY_Boot

STKEY メイン基板（STM32G474CET6）の UF2 ブートローダー。
UF2 モードでは USB メモリ（ドライブ名 `STKEYBOOT`）として見え、`.uf2` ファイルをドラッグ＆ドロップするとアプリを書き換える。
JUMBLEQ の UF2 ブートローダー（MX25UW25645GXDI00_STM32H7S3Z8T/Boot）と同じ考え方で、内蔵 Flash に合わせて作り直した。

## 使い方

### UF2 モードに入る

1. USB ケーブルを抜く。
2. SW42（USER_SW、PB10）を押したまま USB ケーブルを挿す。SW41（リセット）を押して離す、でもよい。
3. ドライブ `STKEYBOOT` が現れたら SW42 を離す。

アプリが動いているときは、設定用 HID のコマンド 0xFA（[STKEY Configurator](https://stkey.jumbleq.io/configurator/) のボタン）でも UF2 モードに入れる。アプリが TAMP のバックアップレジスター 0 に `0x32465542`（"BUF2"）を書いてリセットし、ブートローダーはこの値を見つけると 0 に戻してから UF2 モードに入る。

アプリが書き込まれていない、書き込みが途中で終わっている、CRC が合わない、のどれかのときは、SW42 を押さなくても UF2 モードになる。

### アプリを書き換える

アプリの `.uf2` を `STKEYBOOT` にコピーする。全ブロックを受け取ると CRC を記録し、0.5 秒後にリセットしてアプリを起動する。
本番ファームウェアの `.uf2` は `STKEY` のビルドで、立ち上げ確認ファームウェアの `.uf2` は `STKEY_Bringup` のプリセット `Release-App` で作る。

受け付けるのは、STM32G4 のファミリー ID（0x4C71240A）が付き、0x08008000 から連続した 1 つのイメージになっているファイルだけ（ブロック n のアドレス = 0x08008000 + n × 256）。
`../tools/bin2uf2.py` で作ったファイルはこの形になる。それ以外のブロックは書き込まずに捨てるので、ブートローダー自身と設定領域は書き換わらない。

### LED（D43、PB12）

| 表示 | 状態 |
|---|---|
| 1 秒に 1 回、短く光る | UF2 モードで待機中 |
| 速い点滅（10Hz） | 受信・書き込み中 |
| 点灯 | 書き込み完了、リセット待ち |
| 細かい点滅（5Hz） | エラー。Flash の書き込みに失敗した、または別のアドレス・別のボード向けの UF2 ファイルだった |

## Flash の割り当て

| 範囲 | サイズ | 用途 |
|---|---|---|
| 0x0800_0000 - 0x0800_7FFF | 32KB | ブートローダー |
| 0x0800_8000 - 0x0807_AFFF | 460KB | アプリ（UF2 で書き換える） |
| 0x0807_B000 - 0x0807_EFFF | 16KB | 設定（アプリ用に確保。ブートローダーは触らない） |
| 0x0807_F000 - 0x0807_FFFF | 4KB | メタデータ |

どの領域も 4KB 境界から始まるので、2 バンク構成（DBANK = 1、2KB ページ）でも 1 バンク構成（DBANK = 0、4KB ページ）でもページ単位で消去できる。ページの大きさは FLASH_OPTR から実行時に判断する。
値は `Core/Inc/boot_config.h` にある。アプリ側のリンカースクリプト（`STKEY/STM32G474CETX_APP.ld`、`STKEY_Bringup/STM32G474CETX_APP.ld`）と合わせること。

### メタデータ

0x0807F000 の先頭 32 バイト。

| オフセット | 内容 |
|---|---|
| +00 | magic `0x31424B53`（"SKB1"） |
| +04 | version（1） |
| +08 | state: `0x54445055`（"UPDT"、書き込み中）/ `0x444C4156`（"VALD"、有効） |
| +0C | アプリの先頭アドレス（0x08008000） |
| +10 | CRC の対象バイト数 |
| +14 | CRC（CRC 周辺回路のリセット時の設定。32 ビット単位、多項式 0x04C11DB7、初期値 0xFFFFFFFF、反転なし） |

- 最初のブロックを書く前に「書き込み中」にし、全ブロックを書いてから「有効」と CRC を書く。途中で止まると、次の起動でもブートローダーに留まる。
- ページが消去されたまま（全部 0xFF）のときは、J-Link でアプリを書いた場合とみなし、ベクターテーブルだけを確かめて起動する。`STKEY/jlink/flash.ps1` と `STKEY_Bringup/jlink/flash.ps1 Release-App` は、このためにメタデータのページを消してから書く。

## 起動の流れ

1. リセット直後（HSI16、何も初期化しない）に TAMP のバックアップレジスター 0 を読む。アプリからの要求（`0x32465542`）なら 0 に戻して UF2 モードに入る。バックアップレジスターはシステムリセットでは消えず、電源を入れ直すと 0 になる。PWR と RTCAPB のクロック、DBP は元に戻す。
2. 次に PB10 を読む。SW42 には 100nF が並列に付いていて、内部プルアップ（約 40kΩ）で立ち上がるので、50ms 待っても Low のままなら押されているとみなす。
3. 押されていなければアプリを確かめ（上のメタデータ）、正しければ VTOR と MSP を設定してアプリの Reset_Handler に移る。SysTick と GPIOB はリセット時の状態に戻してから移る。
4. それ以外は UF2 モード。CPU は HSI16 のまま、USB は HSI48 を CRS で USB SOF に同期して使う（HSE は使わない）。Flash のデータキャッシュは、書いた内容をそのまま読み返すために止める。

## 仮想ディスク

8MB の FAT16（1 クラスター = 1 セクター = 512 バイト）。ファイルは読み出し専用の `INFO_UF2.TXT` と `INDEX.HTM` の 2 つ。
ホストが書いたセクターは保存せず、すべて UF2 ブロックとして調べる。UF2 でないもの（ディレクトリ、FAT、他のファイル）は捨てる。
同じブロック番号が再び来たときは書き直さない。

## USB

| 項目 | 内容 |
|---|---|
| VID / PID | 0x31BF / 0x0006 |
| bcdDevice | 0x0100（ブートローダー 1.00） |
| クラス | Mass Storage（Bulk-Only、EP 0x01 / 0x81、64 バイト） |
| 文字列 | "Yamamoto Works Ltd." / "STKEY UF2 Bootloader"、シリアルは MCU の UID |

## `g_boot`（UF2 モードの状態）

`.\jlink\status.ps1` で、実行中のターゲットを止めずに `g_boot`、メタデータ、アプリのベクターテーブル、FLASH_OPTR を読み出す。

| 項目 | 内容 |
|---|---|
| `magic` | `0x544F4F42`（"BOOT"）。UF2 モードに入ると設定する |
| `entry_reason` | 1 = SW42、2 = 正しいアプリがない、3 = アプリからの要求（設定用 HID の 0xFA） |
| `app_check` | 起動時のアプリの判定。0 = 正常、1 = 正常（メタデータなし）、2 = ベクターテーブルなし、3 = メタデータ異常、4 = 書き込みが途中、5 = CRC 不一致 |
| `page_size` | Flash のページの大きさ（2048 = 2 バンク、4096 = 1 バンク） |
| `usb_init_ok` / `usb_mounted` | USB の初期化結果 / ホストに認識されているか |
| `blocks_written` / `blocks_expected` | 書き込んだ UF2 ブロック数 / ファイルの全ブロック数 |
| `blocks_duplicate` | 2 回目以降に届いた同じブロック |
| `blocks_rejected` | 受け付けなかったブロック（ファミリー、アドレス、形式の違い） |
| `flash_errors` | 消去・書き込み・読み返し・メタデータの失敗 |
| `image_size` / `image_crc` | 完了時に記録した値 |
| `complete` | 1 = 完了（メタデータを書いた）、2 = メタデータの書き込みに失敗 |

RTT（チャネル 0）にも状態を出す。リセットしてアプリに移る前に RTT の制御ブロックを消すので、アプリ起動後の RTT 接続はアプリ側の制御ブロックを見つける。

## ビルド

`STKEY_Bringup` と同じツール（STM32CubeIDE 2.1.1 同梱の GNU Tools for STM32 と Ninja、CMake 3.22 以上）を使う。
Release は `-Os`、Debug は `-Og`。どちらも 32KB に収まる（Release 約 19KB、Debug 約 23KB）。

```powershell
cmake --preset Release
cmake --build --preset Release
```

## 書き込み（J-Link）

ブートローダーの領域（0x08000000〜0x08007FFF）だけを書く。アプリ、設定、メタデータはそのまま残る。

```powershell
.\jlink\flash.ps1
```

ブートローダーが壊れても、J-Link か、JP2 で BOOT0 を上げて ST の内蔵ブートローダーから書き直せる。

## 構成

| パス | 内容 |
|---|---|
| `Core/Src/main.c` | 起動の判定、アプリへのジャンプ、UF2 モード（USB、LED、完了後のリセット） |
| `Core/Src/uf2.c` | UF2 ブロックの検査と書き込み |
| `Core/Src/uf2_disk.c` | 仮想 FAT16 ディスク（TinyUSB MSC のコールバック） |
| `Core/Src/boot_flash.c` | Flash の消去・書き込み、CRC、メタデータ、アプリの判定 |
| `Core/Inc/boot_config.h` | Flash の割り当て、UF2 と USB の設定 |
| `Core/Src/usb_descriptors.c` | USB ディスクリプタ（Mass Storage） |
| `Core/Inc/tusb_config.h` | TinyUSB の設定 |
| `Drivers/`、`Core/Startup/`、`Core/Src/system_stm32g4xx.c`、`Core/Src/SEGGER_RTT*.c` | `STKEY_Bringup` からコピー |
| `tinyusb/` | TinyUSB 0.21.0（git submodule） |
| `STM32G474CETX_BOOT.ld` | Flash 先頭 32KB と RAM 128KB |
| `jlink/` | J-Link 用の書き込み・状態読み出しスクリプト |
