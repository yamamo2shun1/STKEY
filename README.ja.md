<h1>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/logo/stkey-logo-on-dark.svg">
    <img src="docs/logo/stkey-logo-on-light.svg" alt="STKEY" height="64">
  </picture>
</h1>

[English](README.md) | 日本語

[C4NDY STK](https://github.com/yamamo2shun1/C4NDY) をベースにした、ジョイスティック付きキーボードの新プロジェクト。

![STKEY](docs/images/stkey.jpg)

## コンセプト

- キー配列は STK と同じ横10列 × 縦4行のオーソリニア
- ジョイスティックをメイン基板から分離し、親指の自然な向きに合わせて、手前＋中央方向へ傾けて設置する
- 中央にロータリーエンコーダーを 2×2 ブロックで4個搭載
- USB HID + MIDI の複合デバイス
- MCU は STM32G474（STM32G474CET6）、ファームウェアは TinyUSB ベース。キーマップの書き換えは [STKEY Configurator](https://stkey.jumbleq.io/configurator/)（ブラウザ）か [Confiseur](https://github.com/yamamo2shun1/Confiseur)（v0.15.0 以降）で行う
- ファームウェアの更新は UF2（ドライブ `STKEYBOOT` に `.uf2` をコピー）

## ドキュメント

- [仕様整理 v0.1](docs/spec-v0.1.md) — 決定事項と未決定事項の集約
- [回路設計書 v1](docs/circuit-design-v1.md) — メイン基板の構成、ピン割り当て、配線の記録
- [回路設計スタートメモ](docs/circuit-design-start.md) — 現行STKのピン割り当てと新仕様での設計開始点（2026-11-25 時点の記録）
- [KiCad 作業メモ](KiCad/STKEY/WORK_NOTES.md) — 回路図の作成記録
- [本番ファームウェア](STM32CubeIDE/STKEY/README.md) — キーマップ、スティック、エンコーダーの MIDI、設定用 HID のコマンド
- [UF2 ブートローダー](STM32CubeIDE/STKEY_Boot/README.md) — UF2 モードへの入り方と Flash の割り当て
- [立ち上げ確認ファームウェア](STM32CubeIDE/STKEY_Bringup/README.md) — 基板の動作確認用
- [STKEY のウェブサイト](web/README.md) — 紹介ページと、ブラウザ（WebHID）でキーマップと LED を変える設定ツール STKEY Configurator

## ベースプロジェクト

- [C4NDY](https://github.com/yamamo2shun1/C4NDY) — STK / KeyVLM（STM32G491 + TinyUSB、USB Audio + HID）

## ライセンス

下に挙げるもの以外は [MIT License](LICENSE.md)。

- [`KiCad`](KiCad/) の回路図と基板のデータは [CERN Open Hardware Licence Version 2 – Permissive](KiCad/LICENSE)（`CERN-OHL-P-2.0`）。
- [`Plasticity`](Plasticity/) の筐体の設計データは [CERN Open Hardware Licence Version 2 – Permissive](Plasticity/LICENSE)（`CERN-OHL-P-2.0`）。
- ファームウェアに含む外部のコード（TinyUSB、STM32G4 の HAL / CMSIS、SEGGER RTT）は、それぞれのライセンスに従う。
