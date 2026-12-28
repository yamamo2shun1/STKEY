"use client";

import { useEffect, useState } from "react";
import { Eraser } from "lucide-react";
import {
  STICK_DIR_NONE,
  STICK_FULL_SCALE,
  STICK_RADIUS_OFF,
  STICK_RADIUS_ON,
  type DeviceConfig,
  type StickPosition,
  type SticksReading,
} from "../hid/protocol.ts";
import { KC_NULL, KC_UPPER, keyLabel, modifierLabels } from "../hid/keycodes.ts";

const POLL_MS = 30;
const HIDDEN_POLL_MS = 250;
const STICK_NAMES = ["Left stick", "Right stick"];
const DIR_NAMES = ["Up-left", "Up", "Up-right", "Left", "None", "Right", "Down-left", "Down", "Down-right"];

/** Direction sectors of stick_input.c: degrees counter-clockwise from the right. */
const SECTORS: { dir: number; from: number; to: number }[] = [
  { dir: 5, from: -20, to: 20 },
  { dir: 2, from: 25, to: 65 },
  { dir: 1, from: 70, to: 110 },
  { dir: 0, from: 115, to: 155 },
  { dir: 3, from: 160, to: 200 },
  { dir: 6, from: 205, to: 245 },
  { dir: 7, from: 260, to: 280 },
  { dir: 8, from: 295, to: 335 },
];

const SIZE = 180;
const C = SIZE / 2;
const R = 80; // full scale (2048 counts)

function point(r: number, deg: number): string {
  const a = (deg * Math.PI) / 180;
  return `${(C + r * Math.cos(a)).toFixed(2)} ${(C - r * Math.sin(a)).toFixed(2)}`;
}

function sectorPath(r1: number, r2: number, from: number, to: number): string {
  return `M ${point(r2, from)} A ${r2} ${r2} 0 0 0 ${point(r2, to)} L ${point(r1, to)} A ${r1} ${r1} 0 0 1 ${point(r1, from)} Z`;
}

/** Ask STKEY for the stick positions every POLL_MS while active. */
function useSticks(active: boolean, readSticks: () => Promise<SticksReading>) {
  const [reading, setReading] = useState<SticksReading | null>(null);
  const [failed, setFailed] = useState(false);
  // Upper when each stick went to its direction: like the keys, a direction keeps its entry until it is released.
  const [upper, setUpper] = useState<boolean[]>([false, false]);

  useEffect(() => {
    if (!active || failed) return;
    let stopped = false;
    let timer: ReturnType<typeof setTimeout> | undefined;
    let last: SticksReading | null = null;
    const tick = async () => {
      if (stopped) return;
      if (document.hidden) {
        timer = setTimeout(tick, HIDDEN_POLL_MS);
        return;
      }
      try {
        const next = await readSticks();
        if (stopped) return;
        const previous = last;
        last = next;
        setReading(next);
        setUpper((held) => next.sticks.map((s, i) => (previous?.sticks[i].dir === s.dir ? held[i] : next.upperHeld)));
        timer = setTimeout(tick, POLL_MS);
      } catch {
        if (!stopped) setFailed(true);
      }
    };
    void tick();
    return () => {
      stopped = true;
      clearTimeout(timer);
    };
  }, [active, failed, readSticks]);

  return { reading, upper, failed, retry: () => setFailed(false) };
}

function StickView({ name, stick, entryLabel, centered }: { name: string; stick: StickPosition | null; entryLabel: string; centered: boolean }) {
  const dir = stick?.dir ?? STICK_DIR_NONE;
  const scale = R / STICK_FULL_SCALE;
  const limit = R * 1.08;
  let px = (stick?.x ?? 0) * scale;
  let py = (stick?.y ?? 0) * scale;
  const len = Math.hypot(px, py);
  if (len > limit) {
    px = (px / len) * limit;
    py = (py / len) * limit;
  }
  const radius = Math.round((Math.hypot(stick?.x ?? 0, stick?.y ?? 0) / STICK_FULL_SCALE) * 100);

  return (
    <div className="stick-test">
      <h3>{name}</h3>
      <svg viewBox={`0 0 ${SIZE} ${SIZE}`} width={SIZE} height={SIZE} role="img" aria-label={`${name}: ${DIR_NAMES[dir]}`}>
        <circle cx={C} cy={C} r={R} className="stick-ring" />
        {SECTORS.map((s) => (
          <path
            key={s.dir}
            d={sectorPath(R * STICK_RADIUS_ON, R, s.from, s.to)}
            className={`stick-sector${s.dir === dir ? " on" : ""}`}
          />
        ))}
        <circle cx={C} cy={C} r={R * STICK_RADIUS_OFF} className="stick-release" />
        <line x1={C - 6} y1={C} x2={C + 6} y2={C} className="stick-cross" />
        <line x1={C} y1={C - 6} x2={C} y2={C + 6} className="stick-cross" />
        {centered && <circle cx={C + px} cy={C - py} r={7} className={`stick-dot${dir !== STICK_DIR_NONE ? " on" : ""}`} />}
      </svg>
      <div className="stick-readout">
        <span className={dir !== STICK_DIR_NONE ? "on" : ""}>{dir !== STICK_DIR_NONE ? `${DIR_NAMES[dir]} → ${entryLabel}` : "No direction"}</span>
        <span className="mono">
          x {stick?.x ?? 0} · y {stick?.y ?? 0} · {radius}%
        </span>
      </div>
    </div>
  );
}

export function InputTest({
  config,
  active,
  readSticks,
}: {
  config: DeviceConfig;
  active: boolean;
  readSticks: () => Promise<SticksReading>;
}) {
  const [text, setText] = useState("");
  const [lastKey, setLastKey] = useState<string | null>(null);
  const { reading, upper, failed, retry } = useSticks(active, readSticks);

  const entryLabel = (stick: number, dir: number): string => {
    if (!reading || dir === STICK_DIR_NONE) return "";
    const { stick: normal, stickUpper } = config[reading.layout === 1 ? 1 : 0];
    const entry = upper[stick] && stickUpper && normal[stick][dir].code !== KC_UPPER ? stickUpper[stick][dir] : normal[stick][dir];
    const mods = modifierLabels(entry.mods);
    const key = entry.code === KC_NULL ? "" : keyLabel(entry.code);
    return [...mods, key].filter(Boolean).join(" + ") || "nothing";
  };

  return (
    <section className="card" aria-labelledby="test-title">
      <p className="card-label">Test</p>
      <h2 id="test-title">Input test</h2>
      <div className="input-test">
        <div className="field">
          <label htmlFor="key-test">Type with STKEY to check the keys</label>
          <textarea
            id="key-test"
            rows={6}
            value={text}
            placeholder="Click here and press the keys…"
            spellCheck={false}
            onChange={(e) => setText(e.target.value)}
            onKeyDown={(e) => {
              const mods = [e.ctrlKey && "Ctrl", e.shiftKey && "Shift", e.altKey && "Alt", e.metaKey && "GUI"].filter(Boolean);
              setLastKey(`${[...mods, e.code].join(" + ")}  (${e.key === " " ? "Space" : e.key})`);
            }}
          />
          <div className="key-test-footer">
            <span className="mono">{lastKey ? `Last key: ${lastKey}` : "Last key: —"}</span>
            <button
              type="button"
              className="ghost-button"
              onClick={() => {
                setText("");
                setLastKey(null);
              }}
            >
              <Eraser size={14} /> Clear
            </button>
          </div>
        </div>
        <div className="field">
          <span className="field-label">Sticks</span>
          {failed ? (
            <div className="hint">
              <p>STKEY did not send the stick positions. Update the firmware to show them here.</p>
              <button type="button" className="ghost-button" onClick={retry}>
                Try again
              </button>
            </div>
          ) : (
            <>
              <div className="stick-tests">
                {STICK_NAMES.map((name, i) => (
                  <StickView
                    key={name}
                    name={name}
                    stick={reading?.sticks[i] ?? null}
                    entryLabel={entryLabel(i, reading?.sticks[i].dir ?? STICK_DIR_NONE)}
                    centered={reading?.centered ?? false}
                  />
                ))}
              </div>
              {reading && !reading.centered && <p className="hint">The rest position is not measured yet.</p>}
              <p className="hint">
                A direction turns on when the dot reaches a sector ({Math.round(STICK_RADIUS_ON * 100)}% of full scale) and turns off
                inside the dashed ring ({Math.round(STICK_RADIUS_OFF * 100)}%).
              </p>
            </>
          )}
        </div>
      </div>
    </section>
  );
}
