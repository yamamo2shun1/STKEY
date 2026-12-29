<h1>
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="docs/logo/stkey-logo-on-dark.svg">
    <img src="docs/logo/stkey-logo-on-light.svg" alt="STKEY" height="64">
  </picture>
</h1>

English | [日本語](README.ja.md)

A new keyboard project with joysticks, based on [C4NDY STK](https://github.com/yamamo2shun1/C4NDY).

![STKEY](docs/images/stkey.jpg)

## Concept

- Ortholinear layout with 10 columns × 4 rows, the same as STK
- The joysticks sit on boards separate from the main board, tilted toward the front and the center to match the natural direction of the thumbs
- Four rotary encoders in a 2×2 block in the center
- USB HID + MIDI composite device
- The MCU is an STM32G474 (STM32G474CET6) and the firmware is based on TinyUSB. Keymaps are changed with [STKEY Configurator](https://stkey.jumbleq.io/configurator/) (in the browser) or [Confiseur](https://github.com/yamamo2shun1/Confiseur) (v0.15.0 or later)
- Firmware is updated over UF2 (copy a `.uf2` file to the `STKEYBOOT` drive)

## Documents

The documents below are written in Japanese.

- [Specification v0.1](docs/spec-v0.1.md) — decided and open items in one place
- [Circuit design v1](docs/circuit-design-v1.md) — main board structure, pin assignment and wiring
- [Circuit design start notes](docs/circuit-design-start.md) — the current STK pin assignment and the starting point for the new design (as of 2026-11-25)
- [KiCad work notes](KiCad/STKEY/WORK_NOTES.md) — how the schematic was drawn
- [Main firmware](STM32CubeIDE/STKEY/README.md) — keymap, sticks, encoder MIDI and the configuration HID commands
- [UF2 bootloader](STM32CubeIDE/STKEY_Boot/README.md) — how to enter UF2 mode and the flash layout
- [Bring-up firmware](STM32CubeIDE/STKEY_Bringup/README.md) — for checking that the boards work
- [STKEY website](web/README.md) — the introduction page and STKEY Configurator, the browser (WebHID) tool for changing the keymap and LEDs

## Base project

- [C4NDY](https://github.com/yamamo2shun1/C4NDY) — STK / KeyVLM (STM32G491 + TinyUSB, USB Audio + HID)

## License

Everything except the items below is under the [MIT License](LICENSE.md).

- The schematic and board data in [`KiCad`](KiCad/) are under the [CERN Open Hardware Licence Version 2 – Permissive](KiCad/LICENSE) (`CERN-OHL-P-2.0`).
- The enclosure design data in [`Plasticity`](Plasticity/) are under the [CERN Open Hardware Licence Version 2 – Permissive](Plasticity/LICENSE) (`CERN-OHL-P-2.0`).
- Third-party code in the firmware (TinyUSB, STM32G4 HAL / CMSIS, SEGGER RTT) is under its own license.
