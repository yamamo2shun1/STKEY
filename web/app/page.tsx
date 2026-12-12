"use client";

import { useState } from "react";
import { Cable, Download, RefreshCw, RotateCcw, Save, TriangleAlert, Unplug, Usb, X } from "lucide-react";
import {
  cloneConfig,
  COLS,
  configsEqual,
  formatVersion,
  hasSwitch,
  resetReason,
  hexToRgb,
  rgbToHex,
  ROWS,
  STICK_DIRS,
  type DeviceConfig,
  type KeyEntry,
} from "./hid/protocol.ts";
import { KEY_CODES, KEY_GROUPS, keyInfo, keyLabel, MODIFIERS, modifierLabels, KC_NULL } from "./hid/keycodes.ts";
import { useStkey } from "./hid/use-stkey.ts";
import { InputTest } from "./input-test.tsx";

type Layer = "normal" | "upper" | "stick";
type Selection = { kind: "key"; row: number; col: number } | { kind: "stick"; stick: number; dir: number } | null;
type Confirm = "reset" | "uf2" | null;

const LAYER_NAMES: Record<Layer, string> = { normal: "Normal", upper: "Upper", stick: "Sticks" };
const STICK_NAMES = ["Left stick", "Right stick"];
const DIR_NAMES = ["Up-left", "Up", "Up-right", "Left", "Center", "Right", "Down-left", "Down", "Down-right"];
const STICK_CENTER = 4;
const LED_NORMAL = 0;

function entryAt(config: DeviceConfig, layout: number, layer: Layer, a: number, b: number): KeyEntry {
  const l = config[layout];
  return layer === "stick" ? l.stick[a][b] : l[layer][a][b];
}

function sameEntry(a: KeyEntry, b: KeyEntry): boolean {
  return a.code === b.code && a.mods === b.mods;
}

export default function Page() {
  const stkey = useStkey();
  const [layout, setLayout] = useState(0);
  const [layer, setLayer] = useState<Layer>("normal");
  const [selection, setSelection] = useState<Selection>(null);
  const [confirm, setConfirm] = useState<Confirm>(null);
  const [draft, setDraft] = useState<DeviceConfig | null>(null);
  const [source, setSource] = useState<DeviceConfig | null>(null);

  // Start editing again from what the device has whenever it is read.
  if (stkey.deviceConfig !== source) {
    setSource(stkey.deviceConfig);
    setDraft(stkey.deviceConfig ? cloneConfig(stkey.deviceConfig) : null);
  }

  const connected = stkey.status === "connected";
  const busy = stkey.busy !== null;
  const dirty = draft !== null && source !== null && !configsEqual(draft, source);

  const update = (change: (config: DeviceConfig) => void) => {
    if (!draft) return;
    const next = cloneConfig(draft);
    change(next);
    setDraft(next);
  };

  const selectedEntry: KeyEntry | null =
    draft && selection
      ? selection.kind === "key"
        ? entryAt(draft, layout, layer, selection.row, selection.col)
        : draft[layout].stick[selection.stick][selection.dir]
      : null;

  const setSelectedEntry = (entry: KeyEntry) => {
    if (!selection) return;
    update((config) => {
      if (selection.kind === "key") {
        const l = config[layout];
        (layer === "upper" ? l.upper : l.normal)[selection.row][selection.col] = entry;
      } else {
        config[layout].stick[selection.stick][selection.dir] = entry;
      }
    });
  };

  const changeLayer = (next: Layer) => {
    setLayer(next);
    setSelection(null);
  };

  const keyButton = (entry: KeyEntry, original: KeyEntry | undefined, pressed: boolean, label: string, onClick: () => void) => {
    const mods = modifierLabels(entry.mods);
    const info = keyInfo(entry.code);
    return (
      <button
        type="button"
        className={`key${original && !sameEntry(entry, original) ? " changed" : ""}`}
        aria-pressed={pressed}
        aria-label={`${label}: ${info?.description ?? keyLabel(entry.code)}${mods.length ? ` + ${mods.join(" + ")}` : ""}`}
        onClick={onClick}
      >
        {entry.code === KC_NULL ? <span className="null">{mods.length ? "" : "—"}</span> : <span>{keyLabel(entry.code)}</span>}
        {mods.length > 0 && <span className="mods">{mods.join(" ")}</span>}
      </button>
    );
  };

  const renderBoard = (config: DeviceConfig) => {
    const keyLayer = layer === "upper" ? "upper" : "normal";
    return (
      <div className="board" role="group" aria-label={`${LAYER_NAMES[keyLayer]} layer, layout ${layout + 1}`}>
        {Array.from({ length: ROWS }, (_, row) => (
          <div className="board-row" key={row}>
            {Array.from({ length: COLS }, (_, col) => {
              const cells = [];
              if (col === 5) cells.push(<span key="gap" aria-hidden="true" />);
              if (!hasSwitch(row, col)) {
                cells.push(<span key={col} className="key empty" aria-hidden="true" />);
              } else {
                const entry = config[layout][keyLayer][row][col];
                const original = source?.[layout][keyLayer][row][col];
                const pressed = selection?.kind === "key" && selection.row === row && selection.col === col;
                cells.push(
                  <span key={col} style={{ display: "contents" }}>
                    {keyButton(entry, original, pressed, `Row ${row + 1} column ${col + 1}`, () =>
                      setSelection({ kind: "key", row, col }),
                    )}
                  </span>,
                );
              }
              return cells;
            })}
          </div>
        ))}
      </div>
    );
  };

  const renderSticks = (config: DeviceConfig) => (
    <div className="sticks">
      {STICK_NAMES.map((name, stick) => (
        <div className="stick" key={name}>
          <h3>{name}</h3>
          <div className="stick-grid" role="group" aria-label={`${name}, layout ${layout + 1}`}>
            {Array.from({ length: STICK_DIRS }, (_, dir) =>
              dir === STICK_CENTER ? (
                <span key={dir} className="stick-center">
                  neutral
                </span>
              ) : (
                <span key={dir} style={{ display: "contents" }}>
                  {keyButton(
                    config[layout].stick[stick][dir],
                    source?.[layout].stick[stick][dir],
                    selection?.kind === "stick" && selection.stick === stick && selection.dir === dir,
                    `${name} ${DIR_NAMES[dir]}`,
                    () => setSelection({ kind: "stick", stick, dir }),
                  )}
                </span>
              ),
            )}
          </div>
        </div>
      ))}
    </div>
  );

  const renderKeyPanel = () => {
    if (!selection || !selectedEntry) {
      return <p className="hint">Select a key to change what it sends.</p>;
    }
    const title =
      selection.kind === "key"
        ? `${LAYER_NAMES[layer]} · row ${selection.row + 1}, column ${selection.col + 1}`
        : `${STICK_NAMES[selection.stick]} · ${DIR_NAMES[selection.dir]}`;
    const known = keyInfo(selectedEntry.code) !== undefined;
    return (
      <>
        <div>
          <p className="card-label">Layout {layout + 1}</p>
          <div className="selected-title">{title}</div>
        </div>
        <div className="field">
          <label htmlFor="key-code">Key</label>
          <select
            id="key-code"
            value={selectedEntry.code}
            onChange={(e) => setSelectedEntry({ ...selectedEntry, code: Number(e.target.value) })}
          >
            {!known && <option value={selectedEntry.code}>{keyLabel(selectedEntry.code)} (unknown)</option>}
            {KEY_GROUPS.map((group) => (
              <optgroup key={group} label={group}>
                {KEY_CODES.filter((k) => k.group === group).map((k) => (
                  <option key={k.code} value={k.code}>
                    {k.code === KC_NULL ? "None" : `${k.name} — ${k.description}`}
                  </option>
                ))}
              </optgroup>
            ))}
          </select>
        </div>
        <div className="field">
          <span className="field-label" id="modifier-label">
            Modifiers sent with the key
          </span>
          <div className="modifier-grid" role="group" aria-labelledby="modifier-label">
            {MODIFIERS.map((m) => {
              const on = (selectedEntry.mods & m.bit) !== 0;
              return (
                <button
                  type="button"
                  key={m.bit}
                  aria-pressed={on}
                  title={m.description}
                  onClick={() => setSelectedEntry({ ...selectedEntry, mods: selectedEntry.mods ^ m.bit })}
                >
                  {m.label}
                </button>
              );
            })}
          </div>
        </div>
        <button type="button" className="ghost-button" onClick={() => setSelectedEntry({ code: KC_NULL, mods: 0 })}>
          <X size={14} /> Clear this key
        </button>
      </>
    );
  };

  const renderLed = (config: DeviceConfig) => {
    const l = config[layout];
    const rgb = l.led[LED_NORMAL];
    return (
      <section className="card" aria-labelledby="led-title">
        <p className="card-label">Layout {layout + 1}</p>
        <h2 id="led-title">Encoder LEDs</h2>
        <p>The LED under each encoder shows which CC side is selected, in this colour and brightness.</p>
        <div className="led-row">
          <input
            type="color"
            aria-label="LED colour"
            value={rgbToHex(rgb)}
            onChange={(e) => update((c) => void (c[layout].led[LED_NORMAL] = hexToRgb(e.target.value)))}
          />
          <input
            type="range"
            aria-label="LED brightness"
            min={0}
            max={255}
            value={l.intensity}
            onChange={(e) => update((c) => void (c[layout].intensity = Number(e.target.value)))}
          />
          <span className="led-value">{Math.round((l.intensity / 255) * 100)}%</span>
        </div>
      </section>
    );
  };

  const renderFirmware = () => {
    const info = stkey.deviceInfo;
    const reason = info ? resetReason(info) : null;
    return (
      <section className="card" aria-labelledby="fw-title">
        <p className="card-label">Device</p>
        <h2 id="fw-title">Firmware and defaults</h2>
        <p className="fw-version">
          Firmware{" "}
          <strong>{info ? `v${formatVersion(info.version)}` : "v0.9.0 or earlier"}</strong>
        </p>
        {info && reason && (
          <p className="fw-version">
            Last start <strong>{reason}</strong> · start {info.bootCount} since power-on
          </p>
        )}
        <p>UF2 mode turns STKEY into the STKEYBOOT drive so that a new firmware file can be copied to it.</p>
        <div className="actions">
          <button type="button" className="ghost-button" disabled={busy} onClick={() => setConfirm("uf2")}>
            <Download size={14} /> Enter UF2 mode
          </button>
          <button type="button" className="ghost-button danger-button" disabled={busy} onClick={() => setConfirm("reset")}>
            <RotateCcw size={14} /> Factory reset
          </button>
        </div>
      </section>
      );
  };

  const renderConfirm = () => {
    if (!confirm) return null;
    const uf2 = confirm === "uf2";
    const run = async () => {
      setConfirm(null);
      if (uf2) await stkey.enterUf2Mode();
      else await stkey.factoryReset();
    };
    return (
      <div className="modal-backdrop">
        <div className="modal" role="dialog" aria-modal="true" aria-labelledby="confirm-title">
          <h2 id="confirm-title">{uf2 ? "Enter UF2 mode?" : "Restore the default settings?"}</h2>
          {uf2 ? (
            <>
              <p>STKEY restarts as the STKEYBOOT drive and stops working as a keyboard until a firmware file is copied.</p>
              {dirty && <p>Unsaved changes in this page are lost.</p>}
            </>
          ) : (
            <p>Both layouts, the sticks and the LED settings go back to the firmware defaults and are saved.</p>
          )}
          <div className="modal-actions">
            <button type="button" className="ghost-button" onClick={() => setConfirm(null)}>
              Cancel
            </button>
            <button type="button" className="primary-button" onClick={run}>
              {uf2 ? "Enter UF2 mode" : "Restore defaults"}
            </button>
          </div>
        </div>
      </div>
    );
  };

  const renderDisconnected = () => {
    if (stkey.status === "uf2") {
      return (
        <section className="card hero">
          <Download size={28} />
          <h1>STKEY is in UF2 mode</h1>
          <p>Copy STKEY.uf2 to the STKEYBOOT drive. STKEY restarts when the copy finishes, and this page connects again.</p>
          <ol className="hint" style={{ textAlign: "left" }}>
            <li>Wait for the STKEYBOOT drive to appear.</li>
            <li>Copy the .uf2 file to it.</li>
            <li>To leave UF2 mode without updating, unplug STKEY and plug it in again.</li>
          </ol>
        </section>
      );
    }
    if (stkey.status === "unsupported") {
      return (
        <section className="card hero">
          <TriangleAlert size={28} />
          <h1>WebHID is not available</h1>
          <p>Open this page in Chrome or Edge on a desktop computer (https or localhost).</p>
        </section>
      );
    }
    return (
      <section className="card hero">
        <Usb size={28} />
        <h1>Connect STKEY</h1>
        <p>Plug STKEY in with USB, press Connect and choose STKEY. The settings are read from the keyboard.</p>
        <button
          type="button"
          className="primary-button"
          disabled={stkey.status === "connecting" || stkey.status === "checking"}
          onClick={stkey.connect}
        >
          <Cable size={15} /> {stkey.status === "connecting" ? "Connecting…" : "Connect"}
        </button>
      </section>
    );
  };

  return (
    <div className="app-shell">
      <header className="topbar">
        <div className="brand">
          <span className="brand-name">STKEY</span>
          <span className="brand-product">CONFIGURATOR</span>
        </div>
        {connected ? (
          <button type="button" className="connect-button is-connected" onClick={stkey.disconnect} disabled={busy}>
            <span className="dot" /> STKEY <Unplug size={14} aria-label="Disconnect" />
          </button>
        ) : (
          <button
            type="button"
            className="connect-button"
            onClick={stkey.connect}
            disabled={stkey.status === "unsupported" || stkey.status === "connecting"}
          >
            <span className="dot" /> {stkey.status === "connecting" ? "Connecting…" : "Connect"}
          </button>
        )}
      </header>

      <main className="workspace">
        {stkey.error && (
          <div className="banner error" role="alert">
            <TriangleAlert size={15} /> {stkey.error}
            <button type="button" aria-label="Dismiss" onClick={stkey.clearMessages}>
              <X size={14} />
            </button>
          </div>
        )}
        {stkey.notice && !stkey.error && (
          <div className="banner notice" role="status">
            {stkey.notice}
            <button type="button" aria-label="Dismiss" onClick={stkey.clearMessages}>
              <X size={14} />
            </button>
          </div>
        )}

        {!connected || !draft ? (
          renderDisconnected()
        ) : (
          <>
            <div className="toolbar">
              <div className="segmented" role="group" aria-label="Layout">
                {[0, 1].map((l) => (
                  <button type="button" key={l} aria-pressed={layout === l} onClick={() => setLayout(l)}>
                    Layout {l + 1}
                  </button>
                ))}
              </div>
              <div className="segmented" role="group" aria-label="Layer">
                {(Object.keys(LAYER_NAMES) as Layer[]).map((name) => (
                  <button type="button" key={name} aria-pressed={layer === name} onClick={() => changeLayer(name)}>
                    {LAYER_NAMES[name]}
                  </button>
                ))}
              </div>
              <span className="spacer" />
              {dirty && <span className="dirty">UNSAVED CHANGES</span>}
              <button
                type="button"
                className="ghost-button"
                disabled={busy || !dirty}
                onClick={() => source && setDraft(cloneConfig(source))}
              >
                <X size={14} /> Discard
              </button>
              <button type="button" className="ghost-button" disabled={busy} onClick={stkey.reload}>
                <RefreshCw size={14} /> Reload
              </button>
              <button type="button" className="primary-button" disabled={busy || !dirty} onClick={() => stkey.writeAndSave(draft)}>
                <Save size={15} /> {stkey.busy === "writing" ? "Saving…" : "Write & save"}
              </button>
            </div>

            <div className="editor">
              <section className="card">{layer === "stick" ? renderSticks(draft) : renderBoard(draft)}</section>
              <aside className="card panel" aria-label="Selected key">
                {renderKeyPanel()}
              </aside>
            </div>

            <div className="lower">
              {renderLed(draft)}
              {renderFirmware()}
            </div>

            {stkey.deviceConfig && <InputTest config={stkey.deviceConfig} active={!busy} readSticks={stkey.readSticks} />}
          </>
        )}

        <p className="footer">Chrome / Edge (WebHID) · settings are written over the STKEY configuration HID interface</p>
      </main>
      {renderConfirm()}
    </div>
  );
}
