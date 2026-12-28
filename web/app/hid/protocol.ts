// STKEY configuration HID protocol (Confiseur / C4NDY STK commands + 0xFA - 0xFE).
// Reports are 32 bytes without a report ID. See
// STM32CubeIDE/STKEY/Core/Src/config_hid.c for the firmware side.

export const STKEY_VENDOR_ID = 0x31bf;
export const STKEY_PRODUCT_ID = 0x0005;
export const CONFIG_USAGE_PAGE = 0xff00;
export const REPORT_SIZE = 32;

/**
 * Input report as STKEY sent it. STKEY has no report IDs, but Chrome on Android hands over the
 * first byte as the report ID and leaves 31 bytes in data: put that byte back in front.
 * Other platforms give the whole 32 bytes and report ID 0, which are kept as they are.
 */
export function inputReportBytes(data: Uint8Array, reportId: number): Uint8Array {
  if (data.length !== REPORT_SIZE - 1) return data;
  const full = new Uint8Array(REPORT_SIZE);
  full[0] = reportId;
  full.set(data, 1);
  return full;
}

export const ROWS = 4;
export const COLS = 10;
export const STICKS = 2;
export const STICK_DIRS = 9;
export const LAYOUTS = 2;
export const LED_COLORS = 3; // normal, upper, shift

/** Row 4 (index 3), columns 5 and 6 (index 4 and 5) have no switch. */
export function hasSwitch(row: number, col: number): boolean {
  return !(row === 3 && (col === 4 || col === 5));
}

export const CMD_ROW_FIRST = 0xf0;
export const CMD_SAVE = 0xf5;
export const CMD_RESTART = 0xf6;
export const CMD_FACTORY_RESET = 0xf9;
export const CMD_UF2_MODE = 0xfa;
export const CMD_STICKS = 0xfb;
export const CMD_VERSION = 0xfc;
export const CMD_MIDI = 0xfd;
export const CMD_STICK_ANGLE = 0xfe; // firmware 0.9.7 and later

export const SEL_NORMAL = 0x01;
export const SEL_UPPER = 0x02;
export const SEL_STICK = 0x03;
export const SEL_LED = 0x04;
export const SEL_INTENSITY = 0x05;
export const SEL_STICK_UPPER = 0x06; // firmware 0.9.6 and later
const SEL_LAYOUT2 = 0x08;
const SEL_READ = 0x10;

export type Selector =
  | typeof SEL_NORMAL
  | typeof SEL_UPPER
  | typeof SEL_STICK
  | typeof SEL_LED
  | typeof SEL_INTENSITY
  | typeof SEL_STICK_UPPER;

export interface KeyEntry {
  code: number;
  mods: number;
}

export type Rgb = [number, number, number];

export interface LayoutConfig {
  normal: KeyEntry[][]; // [ROWS][COLS]
  upper: KeyEntry[][]; // [ROWS][COLS]
  stick: KeyEntry[][]; // [STICKS][STICK_DIRS]
  stickUpper?: KeyEntry[][]; // the same with Upper held; missing on firmware 0.9.5 and earlier
  led: Rgb[]; // [LED_COLORS]
  intensity: number; // 0 - 255
}

export type DeviceConfig = [LayoutConfig, LayoutConfig];

function selector(sel: Selector, layout: number, read: boolean): number {
  return sel + (layout === 1 ? SEL_LAYOUT2 : 0) + (read ? SEL_READ : 0);
}

function report(bytes: number[]): Uint8Array {
  const data = new Uint8Array(REPORT_SIZE);
  data.set(bytes.slice(0, REPORT_SIZE));
  return data;
}

/** How many rows a selector has (normal / upper 4, stick 2, LED 3, intensity 1). */
export function rowCount(sel: Selector): number {
  switch (sel) {
    case SEL_NORMAL:
    case SEL_UPPER:
      return ROWS;
    case SEL_STICK:
    case SEL_STICK_UPPER:
      return STICKS;
    case SEL_LED:
      return LED_COLORS;
    case SEL_INTENSITY:
      return 1;
  }
}

export function encodeRead(sel: Selector, layout: number, row: number): Uint8Array {
  return report([CMD_ROW_FIRST + row, selector(sel, layout, true)]);
}

function encodeWrite(sel: Selector, layout: number, row: number, payload: number[]): Uint8Array {
  return report([CMD_ROW_FIRST + row, selector(sel, layout, false), ...payload]);
}

export function encodeKeysWrite(sel: Selector, layout: number, row: number, keys: KeyEntry[]): Uint8Array {
  return encodeWrite(sel, layout, row, keys.flatMap((k) => [k.code & 0xff, k.mods & 0xff]));
}

export function encodeLedWrite(layout: number, index: number, rgb: Rgb): Uint8Array {
  return encodeWrite(SEL_LED, layout, index, rgb.map((v) => clampByte(v)));
}

export function encodeIntensityWrite(layout: number, intensity: number): Uint8Array {
  return encodeWrite(SEL_INTENSITY, layout, 0, [clampByte(intensity)]);
}

export const SAVE_REPORT = report([CMD_SAVE]);
export const RESTART_REPORT = report([CMD_RESTART]);
export const FACTORY_RESET_REPORT = report([CMD_FACTORY_RESET]);
export const UF2_MODE_REPORT = report([CMD_UF2_MODE, 0x55, 0x46, 0x32]); // 'U' 'F' '2'
export const STICKS_REPORT = report([CMD_STICKS]);
export const VERSION_REPORT = report([CMD_VERSION]);
export const MIDI_READ_REPORT = report([CMD_MIDI, 0x00]);

/** Encoder MIDI settings (0xFD), the same for both layouts. */
export const ENCODERS = 4;
export const ENC_SIDES = 2; // 0 = left, 1 = right

export interface MidiConfig {
  channel: number; // 0 - 15 (= MIDI channel 1 - 16)
  cc: number[][]; // [ENCODERS][ENC_SIDES], 0 - 127
  upper?: number; // Upper CC: bits 0 - 6 = number, UPPER_CC_OFF = not sent; missing on firmware 0.9.3
  mode?: number[][]; // [ENCODERS][ENC_SIDES], MIDI_MODES index; missing on firmware 0.9.4 and earlier
}

export const UPPER_CC_OFF = 0x80;
const MIDI_UPPER_VALID = 0x01; // [12] of 0xFD: [11] holds the Upper CC
const MIDI_MODE_VALID = 0x01; // [21] of 0xFD: [13..20] hold the output modes

/** Output mode of an encoder side: [label, what the encoder sends]. Index = value in 0xFD. */
export const MIDI_MODES: readonly (readonly [string, string])[] = [
  ["Absolute", "value 0 - 127"],
  ["Relative 64", "binary offset: +1 = 65, -1 = 63"],
  ["Relative 2's", "two's complement: +1 = 1, -1 = 127"],
  ["Relative sign", "sign and magnitude: +1 = 1, -1 = 65"],
];

/** Reply to 0xFD 0x00. null if the reply is for another command. */
export function decodeMidi(data: Uint8Array): MidiConfig | null {
  if (data.length < 11 || data[1] !== CMD_MIDI) return null;
  return {
    channel: data[2] & 0x0f,
    cc: Array.from({ length: ENCODERS }, (_, n) => Array.from({ length: ENC_SIDES }, (_, s) => data[3 + s * ENCODERS + n] & 0x7f)),
    ...(data[12] === MIDI_UPPER_VALID ? { upper: data[11] & (UPPER_CC_OFF | 0x7f) } : {}),
    ...(data[21] === MIDI_MODE_VALID
      ? {
          mode: Array.from({ length: ENCODERS }, (_, n) =>
            Array.from({ length: ENC_SIDES }, (_, s) => Math.min(data[13 + s * ENCODERS + n], MIDI_MODES.length - 1)),
          ),
        }
      : {}),
  };
}

export function encodeMidiWrite(midi: MidiConfig): Uint8Array {
  const bytes = [CMD_MIDI, 0x01, midi.channel & 0x0f];
  for (let s = 0; s < ENC_SIDES; s++) for (let n = 0; n < ENCODERS; n++) bytes.push(midi.cc[n][s] & 0x7f);
  if (midi.upper !== undefined) bytes.push(midi.upper & (UPPER_CC_OFF | 0x7f), MIDI_UPPER_VALID);
  else if (midi.mode !== undefined) bytes.push(0, 0); // keep the Upper CC
  if (midi.mode !== undefined) {
    for (let s = 0; s < ENC_SIDES; s++) for (let n = 0; n < ENCODERS; n++) bytes.push(midi.mode[n][s]);
    bytes.push(MIDI_MODE_VALID);
  }
  return report(bytes);
}

export function midiEqual(a: MidiConfig | null, b: MidiConfig | null): boolean {
  return JSON.stringify(a) === JSON.stringify(b);
}

/** Stick settings (0xFE), the same for both sticks and layouts. */
export interface StickSettings {
  boundary: number; // degrees from horizontal: left / right below it, the diagonals from it
}

/** Range and step the firmware accepts (SETTINGS_STICK_BOUNDARY_* in settings.h), in degrees. */
export const STICK_BOUNDARY_MIN = 10;
export const STICK_BOUNDARY_MAX = 45;
export const STICK_BOUNDARY_STEP = 0.5;
export const STICK_BOUNDARY_DEFAULT = 22.5;

export const STICK_ANGLE_READ_REPORT = report([CMD_STICK_ANGLE, 0x00]);

/** Reply to 0xFE 0x00. null if the reply is for another command. */
export function decodeStickSettings(data: Uint8Array): StickSettings | null {
  if (data.length < 3 || data[1] !== CMD_STICK_ANGLE) return null;
  return { boundary: data[2] * STICK_BOUNDARY_STEP };
}

export function encodeStickSettingsWrite(settings: StickSettings): Uint8Array {
  const degrees = Math.min(STICK_BOUNDARY_MAX, Math.max(STICK_BOUNDARY_MIN, settings.boundary));
  return report([CMD_STICK_ANGLE, 0x01, Math.round(degrees / STICK_BOUNDARY_STEP)]);
}

export interface StickSector {
  dir: number; // stick table index
  from: number; // degrees counter-clockwise from the right
  to: number;
}

/** Direction sectors of stick_input.c. settings null: firmware 0.9.6 and earlier (fixed, with a gap at 20 - 25 degrees). */
export function stickSectors(settings: StickSettings | null): StickSector[] {
  const side = settings?.boundary ?? 20;
  const diagonal = settings?.boundary ?? 25;
  return [
    { dir: 5, from: -side, to: side },
    { dir: 2, from: diagonal, to: 65 },
    { dir: 1, from: 70, to: 110 },
    { dir: 0, from: 115, to: 180 - diagonal },
    { dir: 3, from: 180 - side, to: 180 + side },
    { dir: 6, from: 180 + diagonal, to: 245 },
    { dir: 7, from: 260, to: 280 },
    { dir: 8, from: 295, to: 360 - diagonal },
  ];
}

export function decodeKeys(data: Uint8Array, count: number): KeyEntry[] {
  return Array.from({ length: count }, (_, i) => ({ code: data[2 * i], mods: data[2 * i + 1] }));
}

export function decodeRgb(data: Uint8Array): Rgb {
  return [data[0], data[1], data[2]];
}

/** Status replies ([1] = command, [2] = 0x01 ok / 0x00 failed). null if the reply is for another command. */
export function decodeStatus(data: Uint8Array, cmd: number): boolean | null {
  if (data[1] !== cmd) return null;
  return data[2] === 0x01;
}

/** Reply to 0xFC: the firmware version as BCD (USB bcdDevice, 0x0091 = 0.9.1). null if the reply is for another command. */
export function decodeVersion(data: Uint8Array): number | null {
  if (data.length < 4 || data[1] !== CMD_VERSION) return null;
  return data[2] | (data[3] << 8);
}

/** Firmware that has an upper layer for the sticks. Earlier firmware does not answer SEL_STICK_UPPER. */
const STICK_UPPER_VERSION = 0x0096;

export function hasStickUpper(info: DeviceInfo | null): boolean {
  return info !== null && info.version >= STICK_UPPER_VERSION;
}

/** Firmware that answers 0xFE (stick settings). */
const STICK_SETTINGS_VERSION = 0x0097;

export function hasStickSettings(info: DeviceInfo | null): boolean {
  return info !== null && info.version >= STICK_SETTINGS_VERSION;
}

export interface DeviceInfo {
  version: number; // BCD (bcdDevice)
  resetFlags: number; // RCC_CSR >> 24 at start-up (firmware 0.9.1: 0)
  bootCount: number; // starts since power-on (firmware 0.9.1: 0 = not reported)
}

/** Whole reply to 0xFC. null if the reply is for another command. */
export function decodeDeviceInfo(data: Uint8Array): DeviceInfo | null {
  const version = decodeVersion(data);
  if (version === null || data.length < 9) return null;
  return {
    version,
    resetFlags: data[4],
    bootCount: (data[5] | (data[6] << 8) | (data[7] << 16) | (data[8] << 24)) >>> 0,
  };
}

/** g_stkey.reset_flags bits (STKEY_RESET_* in main.h). A power-on sets BOR and PIN too. */
export const RESET_OBL = 0x02;
export const RESET_PIN = 0x04;
export const RESET_BOR = 0x08;
export const RESET_SFT = 0x10;
export const RESET_IWDG = 0x20;
export const RESET_WWDG = 0x40;
export const RESET_LPWR = 0x80;

/** Why STKEY last started, from the 0xFC reply. null when the firmware does not report it. */
export function resetReason(info: DeviceInfo): string | null {
  if (info.bootCount === 0) return null;
  const f = info.resetFlags;
  if (f & RESET_IWDG) return "Watchdog reset";
  if (f & RESET_WWDG) return "Window watchdog reset";
  if (f & RESET_LPWR) return "Low-power reset";
  if (f & RESET_SFT) return "Software restart (firmware update, Reset key or restart command)";
  if (f & RESET_BOR) return info.bootCount === 1 ? "Power-on" : "Supply voltage drop (brown-out)";
  if (f & RESET_OBL) return "Option byte load";
  if (f & RESET_PIN) return "Reset button (NRST)";
  return "Unknown";
}

/** BCD 0xJJMN -> "JJ.M.N" (0x0091 -> "0.9.1", 0x0100 -> "1.0.0"). */
export function formatVersion(bcd: number): string {
  const digits = (v: number) => (v >> 4) * 10 + (v & 0x0f);
  return `${digits((bcd >> 8) & 0xff)}.${(bcd >> 4) & 0x0f}.${bcd & 0x0f}`;
}

/** Stick input as the firmware sees it (stick_input.c): full scale, and the radius to turn a direction on / off. */
export const STICK_FULL_SCALE = 2048;
export const STICK_RADIUS_ON = 0.9;
export const STICK_RADIUS_OFF = 0.85;
export const STICK_DIR_NONE = 4;

export interface StickPosition {
  x: number; // ADC counts from the rest position, right > 0
  y: number; // up > 0
  dir: number; // 0 - 8 (stick table index), STICK_DIR_NONE = no direction
}

export interface SticksReading {
  centered: boolean; // rest position measured (x / y are 0 until then)
  layout: number; // current layout on the device (0 / 1)
  sticks: [StickPosition, StickPosition]; // left, right
  raw: number[]; // J1 X, J1 Y, J2 X, J2 Y (0 - 4095)
  encoderSides: number; // bit n = ENC(n+1) on its right side (0 from firmware 0.9.2 and earlier)
  encoderPositions: number[]; // low byte of the detents since start-up per encoder (changes when turned; 0 from 0.9.2 and earlier)
  upperHeld: boolean; // an Upper key is held (false from 0.9.3 and earlier)
}

/** Reply to 0xFB. null if the reply is for another command. */
export function decodeSticks(data: Uint8Array): SticksReading | null {
  if (data.length < 22 || data[1] !== CMD_STICKS) return null;
  const view = new DataView(data.buffer, data.byteOffset, data.byteLength);
  const stick = (at: number): StickPosition => ({
    x: view.getInt16(at, true),
    y: view.getInt16(at + 2, true),
    dir: data[at + 4],
  });
  return {
    centered: (data[2] & 0x01) !== 0,
    layout: data[3],
    sticks: [stick(4), stick(9)],
    raw: [0, 1, 2, 3].map((i) => view.getUint16(14 + 2 * i, true)),
    encoderSides: data[22] ?? 0,
    encoderPositions: Array.from({ length: ENCODERS }, (_, n) => data[23 + n] ?? 0),
    upperHeld: ((data[27] ?? 0) & 0x01) !== 0,
  };
}

/** Every write report needed to send a whole configuration (both layouts). */
export function encodeConfigWrites(config: DeviceConfig): Uint8Array[] {
  const reports: Uint8Array[] = [];
  config.forEach((layout, l) => {
    layout.normal.forEach((row, r) => reports.push(encodeKeysWrite(SEL_NORMAL, l, r, row)));
    layout.upper.forEach((row, r) => reports.push(encodeKeysWrite(SEL_UPPER, l, r, row)));
    layout.stick.forEach((row, r) => reports.push(encodeKeysWrite(SEL_STICK, l, r, row)));
    layout.stickUpper?.forEach((row, r) => reports.push(encodeKeysWrite(SEL_STICK_UPPER, l, r, row)));
    layout.led.forEach((rgb, i) => reports.push(encodeLedWrite(l, i, rgb)));
    reports.push(encodeIntensityWrite(l, layout.intensity));
  });
  return reports;
}

export function clampByte(value: number): number {
  return Math.min(255, Math.max(0, Math.round(value)));
}

export function rgbToHex(rgb: Rgb): string {
  return "#" + rgb.map((v) => clampByte(v).toString(16).padStart(2, "0")).join("");
}

export function hexToRgb(hex: string): Rgb {
  const m = /^#?([0-9a-f]{2})([0-9a-f]{2})([0-9a-f]{2})$/i.exec(hex.trim());
  if (!m) throw new Error(`invalid colour ${hex}`);
  return [parseInt(m[1], 16), parseInt(m[2], 16), parseInt(m[3], 16)];
}

export function cloneConfig(config: DeviceConfig): DeviceConfig {
  return structuredClone(config);
}

export function configsEqual(a: DeviceConfig, b: DeviceConfig): boolean {
  return JSON.stringify(a) === JSON.stringify(b);
}
