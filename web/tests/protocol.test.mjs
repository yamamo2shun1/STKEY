import assert from "node:assert/strict";
import test from "node:test";

import {
  CMD_STICKS,
  decodeDeviceInfo,
  decodeKeys,
  decodeMidi,
  decodeStatus,
  decodeSticks,
  decodeStickSettings,
  decodeVersion,
  formatVersion,
  encodeConfigWrites,
  encodeIntensityWrite,
  encodeKeysWrite,
  encodeLedWrite,
  encodeMidiWrite,
  encodeRead,
  encodeStickSettingsWrite,
  FACTORY_RESET_REPORT,
  hasStickSettings,
  hasStickUpper,
  hasSwitch,
  hexToRgb,
  inputReportBytes,
  UPPER_CC_OFF,
  MIDI_MODES,
  MIDI_READ_REPORT,
  midiEqual,
  REPORT_SIZE,
  resetReason,
  rgbToHex,
  SAVE_REPORT,
  SEL_INTENSITY,
  SEL_LED,
  SEL_NORMAL,
  SEL_STICK,
  SEL_STICK_UPPER,
  SEL_UPPER,
  STICK_ANGLE_READ_REPORT,
  STICKS_REPORT,
  stickSectors,
  UF2_MODE_REPORT,
  VERSION_REPORT,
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

test("upper layer of the sticks: selector 0x06, only from firmware 0.9.6", () => {
  assert.deepEqual(bytes(encodeRead(SEL_STICK_UPPER, 0, 0), 2), [0xf0, 0x16]);
  assert.deepEqual(bytes(encodeRead(SEL_STICK_UPPER, 1, 1), 2), [0xf1, 0x1e]);
  const info = (version) => ({ version, resetFlags: 0, bootCount: 1 });
  assert.equal(hasStickUpper(null), false);
  assert.equal(hasStickUpper(info(0x0095)), false);
  assert.equal(hasStickUpper(info(0x0096)), true);
  assert.equal(hasStickUpper(info(0x0100)), true);

  const keys = (rows, cols, code) => Array.from({ length: rows }, () => Array.from({ length: cols }, () => ({ code, mods: 0 })));
  const layout = {
    normal: keys(4, 10, 4),
    upper: keys(4, 10, 5),
    stick: keys(2, 9, 6),
    led: [[0, 0, 0], [0, 0, 0], [0, 0, 0]],
    intensity: 0,
  };
  const selectors = (config) => encodeConfigWrites(config).map((r) => r[1]);
  const without = selectors([layout, layout]);
  assert.equal(without.includes(0x06) || without.includes(0x0e), false);
  const withUpper = { ...layout, stickUpper: keys(2, 9, 7) };
  const reports = encodeConfigWrites([withUpper, withUpper]).filter((r) => r[1] === 0x06 || r[1] === 0x0e);
  assert.deepEqual(reports.map((r) => bytes(r, 4)), [
    [0xf0, 0x06, 7, 0],
    [0xf1, 0x06, 7, 0],
    [0xf0, 0x0e, 7, 0],
    [0xf1, 0x0e, 7, 0],
  ]);
});

test("0xFE reads and writes the stick boundary in 0.5 degree units, only from firmware 0.9.7", () => {
  assert.deepEqual(bytes(STICK_ANGLE_READ_REPORT, 3), [0xfe, 0x00, 0x00]);
  assert.deepEqual(bytes(encodeStickSettingsWrite({ boundary: 22.5 }), 3), [0xfe, 0x01, 45]);
  assert.deepEqual(bytes(encodeStickSettingsWrite({ boundary: 5 }), 3), [0xfe, 0x01, 20]);
  assert.deepEqual(bytes(encodeStickSettingsWrite({ boundary: 60 }), 3), [0xfe, 0x01, 90]);
  const data = new Uint8Array(REPORT_SIZE);
  data.set([0x00, 0xfe, 61]);
  assert.deepEqual(decodeStickSettings(data), { boundary: 30.5 });
  data[1] = 0xfd;
  assert.equal(decodeStickSettings(data), null);

  const info = (version) => ({ version, resetFlags: 0, bootCount: 1 });
  assert.equal(hasStickSettings(null), false);
  assert.equal(hasStickSettings(info(0x0096)), false);
  assert.equal(hasStickSettings(info(0x0097)), true);
});

test("stick sectors: left / right meet the diagonals at the boundary", () => {
  const sector = (settings, dir) => {
    const { from, to } = stickSectors(settings).find((s) => s.dir === dir);
    return [from, to];
  };
  const set = { boundary: 30 };
  assert.deepEqual(sector(set, 5), [-30, 30]);
  assert.deepEqual(sector(set, 2), [30, 65]);
  assert.deepEqual(sector(set, 0), [115, 150]);
  assert.deepEqual(sector(set, 3), [150, 210]);
  assert.deepEqual(sector(set, 6), [210, 245]);
  assert.deepEqual(sector(set, 8), [295, 330]);
  // Firmware 0.9.6 and earlier: fixed, with a gap
  assert.deepEqual(sector(null, 5), [-20, 20]);
  assert.deepEqual(sector(null, 8), [295, 335]);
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

test("0xFB reads the sticks: int16 x / y, direction, raw values, encoders", () => {
  assert.deepEqual(bytes(STICKS_REPORT, 2), [0xfb, 0x00]);
  const data = new Uint8Array(REPORT_SIZE);
  const view = new DataView(data.buffer);
  data[1] = CMD_STICKS;
  data[2] = 0x01;
  data[3] = 1;
  view.setInt16(4, 1900, true);
  view.setInt16(6, -12, true);
  data[8] = 5;
  view.setInt16(9, -3, true);
  view.setInt16(11, -2000, true);
  data[13] = 7;
  [2048, 2050, 4095, 0].forEach((v, i) => view.setUint16(14 + 2 * i, v, true));
  data.set([0x05, 3, 0xff, 0, 128, 0x01], 22);
  assert.deepEqual(decodeSticks(data), {
    centered: true,
    layout: 1,
    sticks: [
      { x: 1900, y: -12, dir: 5 },
      { x: -3, y: -2000, dir: 7 },
    ],
    raw: [2048, 2050, 4095, 0],
    encoderSides: 0x05,
    encoderPositions: [3, 0xff, 0, 128],
    upperHeld: true,
  });
  data[1] = 0xf5;
  assert.equal(decodeSticks(data), null);
});

test("0xFC reads the firmware version (BCD, as bcdDevice)", () => {
  assert.deepEqual(bytes(VERSION_REPORT, 2), [0xfc, 0x00]);
  const data = new Uint8Array(REPORT_SIZE);
  data[1] = 0xfc;
  data[2] = 0x91;
  data[3] = 0x00;
  assert.equal(decodeVersion(data), 0x0091);
  assert.equal(formatVersion(0x0091), "0.9.1");
  assert.equal(formatVersion(0x0100), "1.0.0");
  assert.equal(formatVersion(0x1023), "10.2.3");
  data[1] = 0xfb;
  assert.equal(decodeVersion(data), null);
});

test("0xFC also reports why STKEY last started", () => {
  const data = new Uint8Array(REPORT_SIZE);
  data.set([0x00, 0xfc, 0x92, 0x00, 0x0c, 0x01, 0x00, 0x00, 0x00]);
  const info = decodeDeviceInfo(data);
  assert.deepEqual(info, { version: 0x0092, resetFlags: 0x0c, bootCount: 1 });
  assert.equal(resetReason(info), "Power-on");
  assert.equal(resetReason({ ...info, bootCount: 3 }), "Supply voltage drop (brown-out)");
  assert.match(resetReason({ ...info, resetFlags: 0x14, bootCount: 2 }), /^Software restart/);
  assert.equal(resetReason({ ...info, resetFlags: 0x04, bootCount: 2 }), "Reset button (NRST)");
  assert.equal(resetReason({ ...info, resetFlags: 0x24, bootCount: 2 }), "Watchdog reset");
  assert.equal(resetReason({ version: 0x0091, resetFlags: 0, bootCount: 0 }), null);
});

test("0xFD reads and writes the encoder MIDI settings", () => {
  assert.deepEqual(bytes(MIDI_READ_REPORT, 3), [0xfd, 0x00, 0x00]);
  const midi = { channel: 9, cc: [[16, 20], [17, 21], [18, 22], [1, 127]] };
  const write = encodeMidiWrite(midi);
  assert.equal(write.length, REPORT_SIZE);
  assert.deepEqual(bytes(write, 11), [0xfd, 0x01, 9, 16, 17, 18, 1, 20, 21, 22, 127]);

  const data = new Uint8Array(REPORT_SIZE);
  data.set([0x00, 0xfd, ...write.slice(2, 11)]);
  assert.deepEqual(decodeMidi(data), midi);
  assert.ok(midiEqual(decodeMidi(data), midi));
  assert.ok(!midiEqual(midi, { ...midi, channel: 0 }));
  assert.equal(bytes(write, 13)[11], 0x00); // no Upper CC: firmware 0.9.3 keeps its own
  data[1] = 0xfc;
  assert.equal(decodeMidi(data), null);
});

test("0xFD carries the Upper CC at [11] when [12] = 0x01", () => {
  const midi = { channel: 0, cc: [[16, 20], [17, 21], [18, 22], [19, 23]], upper: 80 };
  const write = encodeMidiWrite(midi);
  assert.deepEqual(bytes(write, 13).slice(11), [80, 0x01]);
  assert.deepEqual(bytes(encodeMidiWrite({ ...midi, upper: 80 | UPPER_CC_OFF }), 13).slice(11), [0xd0, 0x01]);

  const data = new Uint8Array(REPORT_SIZE);
  data.set([0x00, 0xfd, ...write.slice(2, 13)]);
  assert.deepEqual(decodeMidi(data), midi);
  data[12] = 0x00; // firmware 0.9.3
  assert.equal(decodeMidi(data).upper, undefined);
  assert.equal(decodeMidi(data).mode, undefined);
});

test("0xFD carries the output modes at [13..20] when [21] = 0x01", () => {
  const mode = [[0, 1], [2, 3], [1, 0], [3, 2]];
  const midi = { channel: 3, cc: [[16, 20], [17, 21], [18, 22], [19, 23]], upper: 80, mode };
  const write = encodeMidiWrite(midi);
  assert.deepEqual(bytes(write, 22).slice(11), [80, 0x01, 0, 2, 1, 3, 1, 3, 0, 2, 0x01]);
  // Without the Upper CC (never from the firmware, but kept safe): [12] = 0 keeps it
  const noUpper = { channel: 3, cc: midi.cc, mode };
  assert.deepEqual(bytes(encodeMidiWrite(noUpper), 22).slice(11, 13), [0, 0]);

  const data = new Uint8Array(REPORT_SIZE);
  data.set([0x00, 0xfd, ...write.slice(2, 22)]);
  assert.deepEqual(decodeMidi(data), midi);
  data[21] = 0x00; // firmware 0.9.4
  assert.equal(decodeMidi(data).mode, undefined);
  assert.equal(MIDI_MODES.length, 4);
});

test("31-byte input reports (Chrome on Android) get the report ID byte back in front", () => {
  const sent = new Uint8Array(REPORT_SIZE);
  sent.set([0x14, 0x00, 0x1a, 0x00, 0x08, 0x00]);
  // Chrome on Android: first byte as reportId, the rest in data
  const rebuilt = inputReportBytes(sent.slice(1), sent[0]);
  assert.deepEqual(Array.from(rebuilt), Array.from(sent));
  assert.deepEqual(decodeKeys(rebuilt, 3), [
    { code: 0x14, mods: 0 },
    { code: 0x1a, mods: 0 },
    { code: 0x08, mods: 0 },
  ]);
  const status = new Uint8Array(REPORT_SIZE);
  status.set([0x00, 0xf5, 0x01]);
  assert.equal(decodeStatus(inputReportBytes(status.slice(1), 0), 0xf5), true);
  // Desktop: 32 bytes with report ID 0, unchanged
  assert.equal(inputReportBytes(sent, 0), sent);
});
