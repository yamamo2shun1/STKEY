import assert from "node:assert/strict";
import test from "node:test";

import { KEY_CODES, keyInfo, keyLabel, modifierLabels } from "../app/hid/keycodes.ts";

test("codes and names are unique", () => {
  assert.equal(new Set(KEY_CODES.map((k) => k.code)).size, KEY_CODES.length);
  assert.equal(new Set(KEY_CODES.map((k) => k.name)).size, KEY_CODES.length);
});

test("values match the firmware / Confiseur", () => {
  const byName = Object.fromEntries(KEY_CODES.map((k) => [k.name, k.code]));
  assert.equal(byName.A, 0x04);
  assert.equal(byName["0"], 0x27);
  assert.equal(byName.Colon, 0x33);
  assert.equal(byName.F12, 0x45);
  assert.equal(byName.Muhenkan, 0x8b);
  assert.equal(byName.R_Gui, 0xe7);
  assert.equal(byName.Reset, 0xf7);
  assert.equal(byName.Upper, 0xfc);
  assert.equal(byName.LAYOUT, 0xfe);
  assert.equal(byName.Null, 0xff);
});

test("STK-only codes are not offered", () => {
  for (const code of [0xf0, 0xf1, 0xf2, 0xf8, 0xf9, 0xfa, 0xfb, 0xfd]) assert.equal(keyInfo(code), undefined);
  assert.equal(keyLabel(0xf0), "0xF0");
});

test("modifier labels", () => {
  assert.deepEqual(modifierLabels(0x21), ["LCtrl", "RShift"]);
  assert.deepEqual(modifierLabels(0), []);
});
