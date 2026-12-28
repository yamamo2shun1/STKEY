// One request at a time over the STKEY configuration HID interface.

import {
  COLS,
  CONFIG_USAGE_PAGE,
  decodeKeys,
  decodeRgb,
  decodeStatus,
  encodeConfigWrites,
  encodeRead,
  FACTORY_RESET_REPORT,
  LAYOUTS,
  LED_COLORS,
  ROWS,
  SAVE_REPORT,
  SEL_INTENSITY,
  SEL_LED,
  SEL_NORMAL,
  SEL_STICK,
  SEL_STICK_UPPER,
  SEL_UPPER,
  STICK_DIRS,
  STICKS,
  STKEY_PRODUCT_ID,
  STKEY_VENDOR_ID,
  UF2_MODE_REPORT,
  CMD_FACTORY_RESET,
  CMD_SAVE,
  CMD_UF2_MODE,
  decodeSticks,
  decodeDeviceInfo,
  decodeMidi,
  decodeStickSettings,
  inputReportBytes,
  encodeMidiWrite,
  encodeStickSettingsWrite,
  MIDI_READ_REPORT,
  STICK_ANGLE_READ_REPORT,
  STICKS_REPORT,
  VERSION_REPORT,
  type DeviceConfig,
  type DeviceInfo,
  type MidiConfig,
  type KeyEntry,
  type LayoutConfig,
  type Rgb,
  type Selector,
  type SticksReading,
  type StickSettings,
} from "./protocol.ts";

export const HID_FILTERS: HIDDeviceFilter[] = [
  { vendorId: STKEY_VENDOR_ID, productId: STKEY_PRODUCT_ID, usagePage: CONFIG_USAGE_PAGE },
];

const READ_TIMEOUT_MS = 1000;
const VERSION_TIMEOUT_MS = 300; // older firmware does not answer 0xFC (0.9.0 and earlier) / 0xFD (0.9.2 and earlier)
const STATUS_TIMEOUT_MS = 3000; // saving may erase the 16KB settings area (~0.2s)

export function isConfigInterface(device: HIDDevice): boolean {
  return (
    device.vendorId === STKEY_VENDOR_ID &&
    device.productId === STKEY_PRODUCT_ID &&
    device.collections.some((c) => c.usagePage === CONFIG_USAGE_PAGE)
  );
}

interface Pending {
  accept: (data: Uint8Array) => boolean;
  resolve: (data: Uint8Array) => void;
  reject: (error: Error) => void;
  timer: ReturnType<typeof setTimeout>;
}

export class StkeyTransport {
  readonly device: HIDDevice;
  private pending: Pending | null = null;
  private queue: Promise<unknown> = Promise.resolve();

  constructor(device: HIDDevice) {
    this.device = device;
    this.onInputReport = this.onInputReport.bind(this);
  }

  async open(): Promise<void> {
    if (!this.device.opened) await this.device.open();
    this.device.addEventListener("inputreport", this.onInputReport);
  }

  async close(): Promise<void> {
    this.device.removeEventListener("inputreport", this.onInputReport);
    this.fail(new Error("Disconnected"));
    if (this.device.opened) await this.device.close();
  }

  private onInputReport(event: HIDInputReportEvent): void {
    const data = inputReportBytes(new Uint8Array(event.data.buffer, event.data.byteOffset, event.data.byteLength), event.reportId);
    const pending = this.pending;
    if (!pending || !pending.accept(data)) return;
    clearTimeout(pending.timer);
    this.pending = null;
    pending.resolve(data.slice());
  }

  private fail(error: Error): void {
    if (!this.pending) return;
    clearTimeout(this.pending.timer);
    this.pending.reject(error);
    this.pending = null;
  }

  /** Run operations one after another (a whole read or write is one operation). */
  exclusive<T>(operation: () => Promise<T>): Promise<T> {
    const run = this.queue.then(operation, operation);
    this.queue = run.catch(() => undefined);
    return run;
  }

  private send(report: Uint8Array): Promise<void> {
    return this.device.sendReport(0, report as Uint8Array<ArrayBuffer>);
  }

  private request(report: Uint8Array, accept: (data: Uint8Array) => boolean, timeoutMs: number): Promise<Uint8Array> {
    return new Promise<Uint8Array>((resolve, reject) => {
      const timer = setTimeout(() => {
        this.pending = null;
        reject(new Error("STKEY did not answer"));
      }, timeoutMs);
      this.pending = { accept, resolve, reject, timer };
      this.send(report).catch((error: unknown) => this.fail(error instanceof Error ? error : new Error(String(error))));
    });
  }

  private read(sel: Selector, layout: number, row: number): Promise<Uint8Array> {
    return this.request(encodeRead(sel, layout, row), () => true, READ_TIMEOUT_MS);
  }

  private async command(report: Uint8Array, cmd: number): Promise<boolean> {
    const data = await this.request(report, (d) => decodeStatus(d, cmd) !== null, STATUS_TIMEOUT_MS);
    return decodeStatus(data, cmd) === true;
  }

  private async readKeys(sel: Selector, layout: number, rows: number, cols: number): Promise<KeyEntry[][]> {
    const result: KeyEntry[][] = [];
    for (let r = 0; r < rows; r++) result.push(decodeKeys(await this.read(sel, layout, r), cols));
    return result;
  }

  private async readLayout(layout: number, withStickUpper: boolean): Promise<LayoutConfig> {
    const normal = await this.readKeys(SEL_NORMAL, layout, ROWS, COLS);
    const upper = await this.readKeys(SEL_UPPER, layout, ROWS, COLS);
    const stick = await this.readKeys(SEL_STICK, layout, STICKS, STICK_DIRS);
    const stickUpper = withStickUpper ? await this.readKeys(SEL_STICK_UPPER, layout, STICKS, STICK_DIRS) : undefined;
    const led: Rgb[] = [];
    for (let i = 0; i < LED_COLORS; i++) led.push(decodeRgb(await this.read(SEL_LED, layout, i)));
    const intensity = (await this.read(SEL_INTENSITY, layout, 0))[0];
    return { normal, upper, stick, ...(stickUpper ? { stickUpper } : {}), led, intensity };
  }

  /** Read both layouts. withStickUpper: only for firmware that has it (hasStickUpper), others do not answer. */
  readConfig(withStickUpper: boolean): Promise<DeviceConfig> {
    return this.exclusive(async () => {
      const layouts: LayoutConfig[] = [];
      for (let l = 0; l < LAYOUTS; l++) layouts.push(await this.readLayout(l, withStickUpper));
      return [layouts[0], layouts[1]] as DeviceConfig;
    });
  }

  /**
   * Send the whole configuration (takes effect at once) and save it in Flash.
   * midi / sticks: null when the firmware has no 0xFD / 0xFE.
   */
  writeAndSave(config: DeviceConfig, midi: MidiConfig | null, sticks: StickSettings | null): Promise<boolean> {
    return this.exclusive(async () => {
      for (const report of encodeConfigWrites(config)) await this.send(report);
      if (midi) await this.send(encodeMidiWrite(midi));
      if (sticks) await this.send(encodeStickSettingsWrite(sticks));
      return this.command(SAVE_REPORT, CMD_SAVE);
    });
  }

  /** Back to the firmware defaults (saved in Flash). */
  factoryReset(): Promise<boolean> {
    return this.exclusive(() => this.command(FACTORY_RESET_REPORT, CMD_FACTORY_RESET));
  }

  /** Encoder MIDI settings (0xFD), or null when the firmware does not answer (0.9.2 and earlier). */
  readMidi(): Promise<MidiConfig | null> {
    return this.exclusive(async () => {
      try {
        return decodeMidi(await this.request(MIDI_READ_REPORT, (d) => decodeMidi(d) !== null, VERSION_TIMEOUT_MS));
      } catch {
        return null;
      }
    });
  }

  /** Stick settings (0xFE). Only for firmware that has them (hasStickSettings), others do not answer. */
  readStickSettings(): Promise<StickSettings> {
    return this.exclusive(async () => {
      const data = await this.request(STICK_ANGLE_READ_REPORT, (d) => decodeStickSettings(d) !== null, READ_TIMEOUT_MS);
      return decodeStickSettings(data) as StickSettings;
    });
  }

  /** Firmware version and why it last started (0xFC), or null when the firmware does not answer (0.9.0 and earlier). */
  readDeviceInfo(): Promise<DeviceInfo | null> {
    return this.exclusive(async () => {
      try {
        return decodeDeviceInfo(await this.request(VERSION_REPORT, (d) => decodeDeviceInfo(d) !== null, VERSION_TIMEOUT_MS));
      } catch {
        return null;
      }
    });
  }

  /** Stick positions for the input test (0xFB; older firmware does not answer). */
  readSticks(): Promise<SticksReading> {
    return this.exclusive(async () => {
      const data = await this.request(STICKS_REPORT, (d) => decodeSticks(d) !== null, READ_TIMEOUT_MS);
      return decodeSticks(data) as SticksReading;
    });
  }

  /** Restart into the UF2 bootloader; the device disconnects about 0.1s after the reply. */
  enterUf2Mode(): Promise<boolean> {
    return this.exclusive(() => this.command(UF2_MODE_REPORT, CMD_UF2_MODE));
  }
}
