// Key codes STKEY understands. Names are the Confiseur TOML names
// (Confiseur cmd/confiseur/var.go), values as in the firmware keymap.h.
// C4NDY STK codes that do nothing on STKEY (mouse 0xF0 - 0xF2, audio
// 0xF8 - 0xFB, 0xFD) are left out.

export type KeyGroup =
  | "Letters"
  | "Numbers"
  | "Symbols"
  | "Editing"
  | "Function"
  | "Navigation"
  | "Modifiers"
  | "Japanese"
  | "STKEY";

export interface KeyCodeInfo {
  code: number;
  name: string; // Confiseur TOML name
  label: string; // short label for a key cap
  group: KeyGroup;
  description: string;
}

export const KC_UPPER = 0xfc;
export const KC_LAYOUT = 0xfe;
export const KC_NULL = 0xff;

const letters: KeyCodeInfo[] = Array.from({ length: 26 }, (_, i) => {
  const c = String.fromCharCode(0x41 + i);
  return { code: 0x04 + i, name: c, label: c, group: "Letters", description: c };
});

const digits = ["1", "2", "3", "4", "5", "6", "7", "8", "9", "0"];
const shifted = ["!", "@", "#", "$", "%", "^", "&", "*", "(", ")"];
const numbers: KeyCodeInfo[] = digits.map((d, i) => ({
  code: 0x1e + i,
  name: d,
  label: d,
  group: "Numbers",
  description: `${d} ${shifted[i]}`,
}));

const functionKeys: KeyCodeInfo[] = Array.from({ length: 12 }, (_, i) => ({
  code: 0x3a + i,
  name: `F${i + 1}`,
  label: `F${i + 1}`,
  group: "Function",
  description: `F${i + 1}`,
}));

const k = (code: number, name: string, label: string, group: KeyGroup, description: string): KeyCodeInfo => ({
  code,
  name,
  label,
  group,
  description,
});

export const KEY_CODES: KeyCodeInfo[] = [
  ...letters,
  ...numbers,
  k(0x28, "Enter", "Enter", "Editing", "Enter"),
  k(0x29, "Esc", "Esc", "Editing", "Escape"),
  k(0x2a, "BS", "BS", "Editing", "Backspace"),
  k(0x2b, "Tab", "Tab", "Editing", "Tab"),
  k(0x2c, "Space", "Space", "Editing", "Space"),
  k(0x2d, "Minus", "-", "Symbols", "- _"),
  k(0x2e, "Equal", "=", "Symbols", "= +"),
  k(0x2f, "O_SBracket", "[", "Symbols", "[ {"),
  k(0x30, "C_SBracket", "]", "Symbols", "] }"),
  k(0x31, "Backslash", "\\", "Symbols", "\\ |"),
  k(0x33, "Colon", ";", "Symbols", "; :"),
  k(0x34, "Apostrophe", "'", "Symbols", "' \""),
  k(0x35, "Backquote", "`", "Symbols", "` ~"),
  k(0x36, "Comma", ",", "Symbols", ", <"),
  k(0x37, "Period", ".", "Symbols", ". >"),
  k(0x38, "Slash", "/", "Symbols", "/ ?"),
  k(0x39, "CapsLock", "Caps", "Editing", "Caps Lock"),
  ...functionKeys,
  k(0x46, "PrintScreen", "PrtSc", "Function", "Print Screen"),
  k(0x47, "ScrollLock", "ScrLk", "Function", "Scroll Lock"),
  k(0x48, "Pause", "Pause", "Function", "Pause"),
  k(0x49, "Ins", "Ins", "Navigation", "Insert"),
  k(0x4a, "Home", "Home", "Navigation", "Home"),
  k(0x4b, "PageUp", "PgUp", "Navigation", "Page Up"),
  k(0x4c, "Del", "Del", "Editing", "Delete"),
  k(0x4d, "End", "End", "Navigation", "End"),
  k(0x4e, "PageDown", "PgDn", "Navigation", "Page Down"),
  k(0x4f, "Right", "→", "Navigation", "Right"),
  k(0x50, "Left", "←", "Navigation", "Left"),
  k(0x51, "Down", "↓", "Navigation", "Down"),
  k(0x52, "Up", "↑", "Navigation", "Up"),
  k(0x53, "NumLock", "NumLk", "Function", "Num Lock"),
  k(0x88, "Katakana", "かな", "Japanese", "Katakana / Hiragana"),
  k(0x89, "Yen", "¥", "Japanese", "¥ |"),
  k(0x8a, "Henkan", "変換", "Japanese", "Henkan"),
  k(0x8b, "Muhenkan", "無変換", "Japanese", "Muhenkan"),
  k(0xe0, "L_Control", "LCtrl", "Modifiers", "Left Control"),
  k(0xe1, "L_Shift", "LShift", "Modifiers", "Left Shift"),
  k(0xe2, "L_Alt", "LAlt", "Modifiers", "Left Alt"),
  k(0xe3, "L_Gui", "LGui", "Modifiers", "Left GUI (Win / Command)"),
  k(0xe4, "R_Control", "RCtrl", "Modifiers", "Right Control"),
  k(0xe5, "R_Shift", "RShift", "Modifiers", "Right Shift"),
  k(0xe6, "R_Alt", "RAlt", "Modifiers", "Right Alt"),
  k(0xe7, "R_Gui", "RGui", "Modifiers", "Right GUI (Win / Command)"),
  k(0xf7, "Reset", "Reset", "STKEY", "Restart the keyboard (on release)"),
  k(KC_UPPER, "Upper", "Upper", "STKEY", "Upper layer while held"),
  k(KC_LAYOUT, "LAYOUT", "Layout", "STKEY", "Switch between layout 1 and 2"),
  k(KC_NULL, "Null", "", "STKEY", "Nothing (modifiers still apply)"),
];

export const KEY_GROUPS: KeyGroup[] = [
  "Letters",
  "Numbers",
  "Symbols",
  "Editing",
  "Navigation",
  "Function",
  "Modifiers",
  "Japanese",
  "STKEY",
];

const byCode = new Map(KEY_CODES.map((info) => [info.code, info]));

export function keyInfo(code: number): KeyCodeInfo | undefined {
  return byCode.get(code);
}

/** Label for a key cap; unknown codes as hex. */
export function keyLabel(code: number): string {
  const info = byCode.get(code);
  if (info) return info.label;
  return `0x${code.toString(16).toUpperCase().padStart(2, "0")}`;
}

// Modifier bits (second byte of an entry), as M_* in keymap.h
export interface ModifierInfo {
  bit: number;
  label: string;
  description: string;
}

export const MODIFIERS: ModifierInfo[] = [
  { bit: 0x01, label: "LCtrl", description: "Left Control" },
  { bit: 0x02, label: "LShift", description: "Left Shift" },
  { bit: 0x04, label: "LAlt", description: "Left Alt" },
  { bit: 0x08, label: "LGui", description: "Left GUI" },
  { bit: 0x10, label: "RCtrl", description: "Right Control" },
  { bit: 0x20, label: "RShift", description: "Right Shift" },
  { bit: 0x40, label: "RAlt", description: "Right Alt" },
  { bit: 0x80, label: "RGui", description: "Right GUI" },
];

export function modifierLabels(mods: number): string[] {
  return MODIFIERS.filter((m) => (mods & m.bit) !== 0).map((m) => m.label);
}
