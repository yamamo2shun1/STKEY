import assert from "node:assert/strict";
import test from "node:test";

import {
  decodeKeys,
  decodeStatus,
  encodeConfigWrites,
  encodeIntensityWrite,
  encodeKeysWrite,
  encodeLedWrite,
  encodeRead,
  FACTORY_RESET_REPORT,
  hasSwitch,
  hexToRgb,
  REPORT_SIZE,
  rgbToHex,
  SAVE_REPORT,
  SEL_INTENSITY,
  SEL_LED,
  SEL_NORMAL,
  SEL_STICK,
  SEL_UPPER,
  UF2_MODE_REPORT,
} from "../app/hid/protocol.ts";

const bytes = (report, n) => Array.from(report.slice(0, n));

test("reads use the Confiseur selectors (layout 2 adds 0x08, read adds 0x10)", () => {
  assert.deepEqual(bytes(encodeRead(SEL_NORMAL, 0, 0), 2), [0xf0, 0x11]);
  assert.deepEqual(bytes(encodeRead(SEL_UPPER, 1, 3), 2), [0xf3, 0x1a]);
  assert.deepEqual(bytes(encodeRead(SEL_STICK, 0, 1), 2), [0xf1, 0x13]);
  assert.deepEqual(bytes(encodeRead(SEL_LED, 1, 2), 2), [0xf2, 0x1c]);
  assert.deepEqual(bytes(encodeRead(SEL_INTENSITY, 1, 0), 2), [0xf0, 0x1d]);
  assert.equal(encodeRead(SEL_NORMAL, 0, 0).length, REPORT_SIZE);
});

test("key writes put code and modifiers from byte 2", () => {
  const report = encodeKeysWrite(SEL_NORMAL, 1, 2, [
    { code: 0x04, mods: 0x00 },
    { code: 0x2c, mods: 0x20 },
  ]);
  assert.deepEqual(bytes(report, 6), [0xf2, 0x09, 0x04, 0x00, 0x2c, 0x20]);
  assert.equal(report.length, REPORT_SIZE);
});

test("LED and intensity writes", () => {
  assert.deepEqual(bytes(encodeLedWrite(0, 1, [0, 255, 300]), 5), [0xf1, 0x04, 0, 255, 255]);
  assert.deepEqual(bytes(encodeIntensityWrite(1, 51), 3), [0xf0, 0x0d, 51]);
});

test("commands", () => {
  assert.deepEqual(bytes(SAVE_REPORT, 1), [0xf5]);
  assert.deepEqual(bytes(FACTORY_RESET_REPORT, 1), [0xf9]);
  assert.deepEqual(bytes(UF2_MODE_REPORT, 4), [0xfa, 0x55, 0x46, 0x32]);
});

test("replies", () => {
  const row = new Uint8Array(REPORT_SIZE);
  row.set([0x29, 0x00, 0x14, 0x02]);
  assert.deepEqual(decodeKeys(row, 2), [
    { code: 0x29, mods: 0x00 },
    { code: 0x14, mods: 0x02 },
  ]);
  const ok = new Uint8Array(REPORT_SIZE);
  ok.set([0x00, 0xf5, 0x01]);
  assert.equal(decodeStatus(ok, 0xf5), true);
  assert.equal(decodeStatus(ok, 0xf9), null);
  ok[2] = 0x00;
  assert.equal(decodeStatus(ok, 0xf5), false);
});

test("a whole configuration is 14 writes per layout", () => {
  const keys = (rows, cols) => Array.from({ length: rows }, () => Array.from({ length: cols }, () => ({ code: 0xff, mods: 0 })));
  const layout = () => ({
    normal: keys(4, 10),
    upper: keys(4, 10),
    stick: keys(2, 9),
    led: [[255, 255, 255], [0, 255, 255], [255, 0, 140]],
    intensity: 128,
  });
  const reports = encodeConfigWrites([layout(), layout()]);
  assert.equal(reports.length, 28);
  assert.deepEqual(bytes(reports[13], 3), [0xf0, 0x05, 128]);
  assert.deepEqual(bytes(reports[27], 3), [0xf0, 0x0d, 128]);
});

test("STKEY has no switch at row 4 columns 5 and 6", () => {
  assert.equal(hasSwitch(3, 4), false);
  assert.equal(hasSwitch(3, 5), false);
  assert.equal(hasSwitch(3, 3), true);
  assert.equal(hasSwitch(2, 4), true);
});

test("colour conversion", () => {
  assert.equal(rgbToHex([255, 0, 140]), "#ff008c");
  assert.deepEqual(hexToRgb("#FF008C"), [255, 0, 140]);
  assert.throws(() => hexToRgb("red"));
});
