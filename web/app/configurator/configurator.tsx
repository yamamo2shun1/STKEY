"use client";

import { useCallback, useEffect, useRef, useState } from "react";
import { Cable, Download, RefreshCw, RotateCcw, Save, TriangleAlert, Unplug, Usb, X } from "lucide-react";
import {
  cloneConfig,
  COLS,
  configsEqual,
  ENC_SIDES,
  ENCODERS,
  formatVersion,
  midiEqual,
  MIDI_MODES,
  UPPER_CC_OFF,
  hasSwitch,
  resetReason,
  hexToRgb,
  rgbToHex,
  ROWS,
  STICK_BOUNDARY_DEFAULT,
  STICK_BOUNDARY_MAX,
  STICK_BOUNDARY_MIN,
  STICK_BOUNDARY_STEP,
  STICK_DIRS,
  type MidiConfig,
  type StickSettings,
  type SticksReading,
  type DeviceConfig,
  type KeyEntry,
} from "../hid/protocol.ts";
import { KEY_CODES, KEY_GROUPS, keyInfo, keyLabel, MODIFIERS, modifierLabels, KC_NULL } from "../hid/keycodes.ts";
import { useStkey } from "../hid/use-stkey.ts";
import { InputTest } from "./input-test.tsx";
import { SiteHeader } from "../site-header.tsx";

type Layer = "normal" | "upper" | "stick" | "stickUpper";
type Selection = { kind: "key"; row: number; col: number } | { kind: "stick"; stick: number; dir: number } | null;
type Confirm = "reset" | "uf2" | null;

const LAYER_NAMES: Record<Layer, string> = { normal: "Normal", upper: "Upper", stick: "Sticks", stickUpper: "Sticks (Upper)" };
const STICK_NAMES = ["Left stick", "Right stick"];
const DIR_NAMES = ["Up-left", "Up", "Up-right", "Left", "Center", "Right", "Down-left", "Down", "Down-right"];
const STICK_CENTER = 4;
const LED_NORMAL = 0;
const LED_SHIFT = 2; // STKEY has no shift layer: with output modes, the colour of absolute value 0

/** Table of a layer: [row][column] or [stick][direction]. undefined: the firmware has no upper layer for the sticks. */
function layerTable(config: DeviceConfig, layout: number, layer: Layer): KeyEntry[][] | undefined {
  return config[layout][layer];
}

function sameEntry(a: KeyEntry, b: KeyEntry): boolean {
  return a.code === b.code && a.mods === b.mods;
}

function cloneMidi(midi: MidiConfig): MidiConfig {
  return { ...midi, cc: midi.cc.map((row) => [...row]), ...(midi.mode ? { mode: midi.mode.map((row) => [...row]) } : {}) };
}

export function Configurator() {
  const stkey = useStkey();
  const [layout, setLayout] = useState(0);
  const [layer, setLayer] = useState<Layer>("normal");
  const [selection, setSelection] = useState<Selection>(null);
  const [confirm, setConfirm] = useState<Confirm>(null);
  const [draft, setDraft] = useState<DeviceConfig | null>(null);
  const [source, setSource] = useState<DeviceConfig | null>(null);
  const [midiDraft, setMidiDraft] = useState<MidiConfig | null>(null);
  const [midiSource, setMidiSource] = useState<MidiConfig | null>(null);
  const [stickDraft, setStickDraft] = useState<StickSettings | null>(null);
  const [stickSource, setStickSource] = useState<StickSettings | null>(null);

  // Start editing again from what the device has whenever it is read.
  if (stkey.deviceConfig !== source) {
    setSource(stkey.deviceConfig);
    setDraft(stkey.deviceConfig ? cloneConfig(stkey.deviceConfig) : null);
  }
  if (stkey.deviceMidi !== midiSource) {
    setMidiSource(stkey.deviceMidi);
    setMidiDraft(stkey.deviceMidi ? cloneMidi(stkey.deviceMidi) : null);
  }
  if (stkey.deviceSticks !== stickSource) {
    setStickSource(stkey.deviceSticks);
    setStickDraft(stkey.deviceSticks);
  }

  // Encoders turned on STKEY: the input test reads them with the sticks (0xFB) and the CC field
  // of the turned encoder and its selected side lights up for a moment.
  const [encoderSides, setEncoderSides] = useState(0);
  const [upperHeld, setUpperHeld] = useState(false);
  const [turned, setTurned] = useState<{ enc: number; side: number; at: number } | null>(null);
  const lastEncoders = useRef<{ positions: number[]; at: number } | null>(null);
  const deviceReadSticks = stkey.readSticks;
  const readSticks = useCallback(async (): Promise<SticksReading> => {
    const reading = await deviceReadSticks();
    const now = performance.now();
    const last = lastEncoders.current;
    lastEncoders.current = { positions: reading.encoderPositions, at: now };
    setEncoderSides(reading.encoderSides);
    setUpperHeld(reading.upperHeld);
    // Compare only with a recent reading, so a reconnect or a pause (saving) does not light a field.
    if (last && now - last.at < 1000) {
      const enc = reading.encoderPositions.findIndex((p, n) => p !== last.positions[n]);
      if (enc >= 0) setTurned({ enc, side: (reading.encoderSides >> enc) & 1, at: now });
    }
    return reading;
  }, [deviceReadSticks]);

  useEffect(() => {
    if (!turned) return;
    const timer = setTimeout(() => setTurned((t) => (t === turned ? null : t)), 900);
    return () => clearTimeout(timer);
  }, [turned]);

  const connected = stkey.status === "connected";
  const busy = stkey.busy !== null;
  const dirty =
    (draft !== null && source !== null && !configsEqual(draft, source)) ||
    !midiEqual(midiDraft, midiSource) ||
    stickDraft?.boundary !== stickSource?.boundary;

  const updateMidi = (change: (midi: MidiConfig) => void) => {
    if (!midiDraft) return;
    const next = cloneMidi(midiDraft);
    change(next);
    setMidiDraft(next);
  };

  const update = (change: (config: DeviceConfig) => void) => {
    if (!draft) return;
    const next = cloneConfig(draft);
    change(next);
    setDraft(next);
  };

  const [selectedRow, selectedCol] = !selection
    ? [0, 0]
    : selection.kind === "key"
      ? [selection.row, selection.col]
      : [selection.stick, selection.dir];
  const selectedEntry: KeyEntry | null =
    draft && selection ? (layerTable(draft, layout, layer)?.[selectedRow][selectedCol] ?? null) : null;

  const setSelectedEntry = (entry: KeyEntry) => {
    if (!selection) return;
    update((config) => {
      const table = layerTable(config, layout, layer);
      if (table) table[selectedRow][selectedCol] = entry;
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

  const renderSticks = (config: DeviceConfig) => {
    const table = layerTable(config, layout, layer);
    if (!table) {
      return <p className="hint">This firmware sends the same keys with Upper held. Update the firmware to change them.</p>;
    }
    const original = source ? layerTable(source, layout, layer) : undefined;
    return (
      <div className="sticks">
        {STICK_NAMES.map((name, stick) => (
          <div className="stick" key={name}>
            <h3>{name}</h3>
            <div className="stick-grid" role="group" aria-label={`${name}${layer === "stickUpper" ? ", Upper held" : ""}, layout ${layout + 1}`}>
              {Array.from({ length: STICK_DIRS }, (_, dir) =>
                dir === STICK_CENTER ? (
                  <span key={dir} className="stick-center">
                    neutral
                  </span>
                ) : (
                  <span key={dir} style={{ display: "contents" }}>
                    {keyButton(
                      table[stick][dir],
                      original?.[stick][dir],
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
  };

  const renderStickBoundary = () => (
    <div className="stick-boundary">
      <h3 id="boundary-title">Left / right and diagonal boundary</h3>
      {!stickDraft ? (
        <p className="hint">This firmware has a fixed gap without a direction between 20° and 25°. Update the firmware to change it.</p>
      ) : (
        <>
          <div className="led-row">
            <input
              type="range"
              aria-labelledby="boundary-title"
              aria-valuetext={`${stickDraft.boundary.toFixed(1)} degrees`}
              min={STICK_BOUNDARY_MIN}
              max={STICK_BOUNDARY_MAX}
              step={STICK_BOUNDARY_STEP}
              value={stickDraft.boundary}
              onChange={(e) => setStickDraft({ boundary: Number(e.target.value) })}
            />
            <span className="led-value">{stickDraft.boundary.toFixed(1)}°</span>
            <button
              type="button"
              className="ghost-button"
              disabled={stickDraft.boundary === STICK_BOUNDARY_DEFAULT}
              onClick={() => setStickDraft({ boundary: STICK_BOUNDARY_DEFAULT })}
            >
              <RotateCcw size={14} /> {STICK_BOUNDARY_DEFAULT}°
            </button>
          </div>
          <p className="hint">
            Angle from horizontal, for both sticks and both layouts. A larger angle makes left and right wider and the diagonals narrower.
            There is no gap between them, so with the same key on both, the key stays pressed when the stick moves across. After Write
            &amp; save, the input test below shows the new sectors.
          </p>
        </>
      )}
    </div>
  );

  const renderKeyPanel = () => {
    if (!selection || !selectedEntry) {
      return <p className="hint">Select a key to change what it sends.</p>;
    }
    const title =
      selection.kind === "key"
        ? `${LAYER_NAMES[layer]} · row ${selection.row + 1}, column ${selection.col + 1}`
        : `${STICK_NAMES[selection.stick]} · ${DIR_NAMES[selection.dir]}${layer === "stickUpper" ? " · Upper" : ""}`;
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
    const modes = midiDraft?.mode !== undefined; // firmware that shows the output mode on the LEDs
    return (
      <section className="card" aria-labelledby="led-title">
        <p className="card-label">Layout {layout + 1}</p>
        <h2 id="led-title">Encoder LEDs</h2>
        <p>
          {modes
            ? "The LED under each encoder shows which CC side is selected. An absolute side goes from the left colour (value 0) to the right colour (value 127); a relative side is lit in the right colour and blinks at each step."
            : "The LED under each encoder shows which CC side is selected, in this colour and brightness."}
        </p>
        <div className="led-row">
          {modes ? (
            <>
              <label className="led-swatch">
                <input
                  type="color"
                  aria-label="LED colour at absolute value 0"
                  value={rgbToHex(l.led[LED_SHIFT])}
                  onChange={(e) => update((c) => void (c[layout].led[LED_SHIFT] = hexToRgb(e.target.value)))}
                />
                <span>Value 0</span>
              </label>
              <label className="led-swatch">
                <input
                  type="color"
                  aria-label="LED colour at absolute value 127 and for relative"
                  value={rgbToHex(rgb)}
                  onChange={(e) => update((c) => void (c[layout].led[LED_NORMAL] = hexToRgb(e.target.value)))}
                />
                <span>127 / Relative</span>
              </label>
            </>
          ) : (
            <input
              type="color"
              aria-label="LED colour"
              value={rgbToHex(rgb)}
              onChange={(e) => update((c) => void (c[layout].led[LED_NORMAL] = hexToRgb(e.target.value)))}
            />
          )}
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

  const renderMidi = () => {
    const midi = midiDraft;
    const used = new Map<number, number>();
    if (midi) for (const row of midi.cc) for (const cc of row) used.set(cc, (used.get(cc) ?? 0) + 1);
    const upperOn = midi?.upper !== undefined && (midi.upper & UPPER_CC_OFF) === 0;
    const upperCc = (midi?.upper ?? 0) & 0x7f;
    if (upperOn) used.set(upperCc, (used.get(upperCc) ?? 0) + 1);
    const duplicated = [...used].filter(([, count]) => count > 1).map(([cc]) => cc);
    return (
      <section className="card midi-card" aria-labelledby="midi-title">
        <p className="card-label">Both layouts</p>
        <h2 id="midi-title">Encoder MIDI</h2>
        {!midi ? (
          <p>This firmware has fixed MIDI settings (channel 1, CC16–19 left, CC20–23 right). Update the firmware to change them.</p>
        ) : (
          <>
            <p>
              Each encoder sends Control Change on the side selected by pushing it. The channel is the same for all encoders. Turn an
              encoder on STKEY to see its field light up.{" "}
              {midi.upper !== undefined && "Upper sends its CC as 127 while held and 0 when released, on the same channel."}
              {midi.mode && (
                <>
                  {" "}
                  &ldquo;Absolute&rdquo; sends the value (0 - 127). The relative outputs send each step instead: Relative 64 = 64 ± n,
                  Relative 2&apos;s = n, or 128 − n when turned down, Relative sign = n, or 64 + n when turned down.
                </>
              )}
            </p>
            <div className="midi-grid">
              <div className="field midi-channel">
                <label htmlFor="midi-channel">Channel</label>
                <select
                  id="midi-channel"
                  value={midi.channel}
                  onChange={(e) => updateMidi((m) => void (m.channel = Number(e.target.value)))}
                >
                  {Array.from({ length: 16 }, (_, ch) => (
                    <option key={ch} value={ch}>
                      {ch + 1}
                    </option>
                  ))}
                </select>
              </div>
              <table className="midi-table">
                <thead>
                  <tr>
                    <th scope="col">Encoder</th>
                    <th scope="col">Left CC{midi.mode && " / output"}</th>
                    <th scope="col">Right CC{midi.mode && " / output"}</th>
                  </tr>
                </thead>
                <tbody>
                  {Array.from({ length: ENCODERS }, (_, n) => (
                    <tr key={n}>
                      <th scope="row">ENC{n + 1}</th>
                      {Array.from({ length: ENC_SIDES }, (_, s) => (
                        <td key={s}>
                          <div className="midi-cell">
                            <input
                              type="number"
                              min={0}
                              max={127}
                              aria-label={`ENC${n + 1} ${s === 0 ? "left" : "right"} CC number`}
                              aria-invalid={duplicated.includes(midi.cc[n][s]) || undefined}
                              data-selected={((encoderSides >> n) & 1) === s || undefined}
                              data-turned={(turned?.enc === n && turned.side === s) || undefined}
                              value={midi.cc[n][s]}
                              onChange={(e) => {
                                const value = e.target.valueAsNumber;
                                if (Number.isNaN(value)) return;
                                updateMidi((m) => void (m.cc[n][s] = Math.min(127, Math.max(0, Math.round(value)))));
                              }}
                            />
                            {midi.mode && (
                              <select
                                aria-label={`ENC${n + 1} ${s === 0 ? "left" : "right"} output`}
                                title={MIDI_MODES[midi.mode[n][s]][1]}
                                value={midi.mode[n][s]}
                                onChange={(e) => updateMidi((m) => void (m.mode![n][s] = Number(e.target.value)))}
                              >
                                {MIDI_MODES.map(([label, detail], i) => (
                                  <option key={i} value={i} title={detail}>
                                    {label}
                                  </option>
                                ))}
                              </select>
                            )}
                          </div>
                        </td>
                      ))}
                    </tr>
                  ))}
                  {midi.upper !== undefined && (
                    <tr>
                      <th scope="row">Upper</th>
                      <td>
                        <input
                          type="number"
                          min={0}
                          max={127}
                          aria-label="Upper CC number"
                          disabled={!upperOn}
                          aria-invalid={(upperOn && duplicated.includes(upperCc)) || undefined}
                          data-turned={(upperOn && upperHeld) || undefined}
                          value={upperCc}
                          onChange={(e) => {
                            const value = e.target.valueAsNumber;
                            if (Number.isNaN(value)) return;
                            updateMidi((m) => void (m.upper = Math.min(127, Math.max(0, Math.round(value)))));
                          }}
                        />
                      </td>
                      <td>
                        <label className="midi-switch">
                          <input
                            type="checkbox"
                            checked={upperOn}
                            onChange={(e) =>
                              updateMidi((m) => void (m.upper = e.target.checked ? upperCc : upperCc | UPPER_CC_OFF))
                            }
                          />
                          Send
                        </label>
                      </td>
                    </tr>
                  )}
                </tbody>
              </table>
            </div>
            {duplicated.length > 0 && (
              <p className="hint">
                CC {duplicated.join(", ")} {duplicated.length > 1 ? "are" : "is"} used more than once. Those encoders change the same
                value.
              </p>
            )}
          </>
        )}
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
      <SiteHeader
        page="configurator"
        actions={
          connected ? (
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
          )
        }
      />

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
                onClick={() => {
                  if (source) setDraft(cloneConfig(source));
                  setMidiDraft(midiSource ? cloneMidi(midiSource) : null);
                  setStickDraft(stickSource);
                }}
              >
                <X size={14} /> Discard
              </button>
              <button type="button" className="ghost-button" disabled={busy} onClick={stkey.reload}>
                <RefreshCw size={14} /> Reload
              </button>
              <button
                type="button"
                className="primary-button"
                disabled={busy || !dirty}
                onClick={() => stkey.writeAndSave(draft, midiDraft, stickDraft)}
              >
                <Save size={15} /> {stkey.busy === "writing" ? "Saving…" : "Write & save"}
              </button>
            </div>

            <div className="editor">
              <section className="card">
                {layer === "stick" || layer === "stickUpper" ? (
                  <>
                    {renderSticks(draft)}
                    {renderStickBoundary()}
                  </>
                ) : (
                  renderBoard(draft)
                )}
              </section>
              <aside className="card panel" aria-label="Selected key">
                {renderKeyPanel()}
              </aside>
            </div>

            <div className="lower">
              {renderLed(draft)}
              {renderFirmware()}
              {renderMidi()}
            </div>

            {stkey.deviceConfig && (
              <InputTest config={stkey.deviceConfig} stickSettings={stkey.deviceSticks} active={!busy} readSticks={readSticks} />
            )}
          </>
        )}

        <p className="footer">Chrome / Edge (WebHID) · settings are written over the STKEY configuration HID interface</p>
      </main>
      {renderConfirm()}
    </div>
  );
}
