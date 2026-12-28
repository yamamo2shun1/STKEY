"use client";

import { useCallback, useEffect, useRef, useState } from "react";
import {
  hasStickSettings,
  hasStickUpper,
  type DeviceConfig,
  type DeviceInfo,
  type MidiConfig,
  type SticksReading,
  type StickSettings,
} from "./protocol.ts";
import { HID_FILTERS, isConfigInterface, StkeyTransport } from "./transport.ts";

export type ConnectionStatus =
  | "checking" // looking for WebHID / a permitted device
  | "unsupported" // no WebHID (not Chrome / Edge, or not https)
  | "disconnected"
  | "connecting"
  | "connected"
  | "uf2"; // sent to UF2 mode, waiting for the STKEYBOOT drive

export type BusyAction = "reading" | "writing" | "resetting" | "uf2" | null;

interface Settings {
  info: DeviceInfo | null; // null: firmware 0.9.0 or earlier
  config: DeviceConfig;
  midi: MidiConfig | null; // null: firmware 0.9.2 or earlier
  sticks: StickSettings | null; // null: firmware 0.9.6 or earlier
}

/** Firmware version, keymaps / LEDs of both layouts, the encoder MIDI and the stick settings. The version tells what can be read. */
async function readSettings(t: StkeyTransport): Promise<Settings> {
  const info = await t.readDeviceInfo();
  const config = await t.readConfig(hasStickUpper(info));
  const midi = await t.readMidi();
  const sticks = hasStickSettings(info) ? await t.readStickSettings() : null;
  return { info, config, midi, sticks };
}

function message(error: unknown): string {
  return error instanceof Error ? error.message : String(error);
}

export function useStkey() {
  const [status, setStatus] = useState<ConnectionStatus>("checking");
  const [busy, setBusy] = useState<BusyAction>(null);
  const [deviceConfig, setDeviceConfig] = useState<DeviceConfig | null>(null);
  const [deviceMidi, setDeviceMidi] = useState<MidiConfig | null>(null);
  const [deviceSticks, setDeviceSticks] = useState<StickSettings | null>(null);
  const [deviceInfo, setDeviceInfo] = useState<DeviceInfo | null>(null); // null = firmware 0.9.0 or earlier
  const [error, setError] = useState<string | null>(null);
  const [notice, setNotice] = useState<string | null>(null);
  const transportRef = useRef<StkeyTransport | null>(null);
  const statusRef = useRef<ConnectionStatus>("checking");

  const updateStatus = useCallback((next: ConnectionStatus) => {
    statusRef.current = next;
    setStatus(next);
  }, []);

  const attach = useCallback(
    async (device: HIDDevice) => {
      if (transportRef.current) return;
      const transport = new StkeyTransport(device);
      transportRef.current = transport;
      updateStatus("connecting");
      setError(null);
      setBusy("reading");
      try {
        await transport.open();
        const settings = await readSettings(transport);
        setDeviceInfo(settings.info);
        setDeviceMidi(settings.midi);
        setDeviceSticks(settings.sticks);
        setDeviceConfig(settings.config);
        updateStatus("connected");
        setNotice(null);
      } catch (e) {
        transportRef.current = null;
        await transport.close().catch(() => undefined);
        setError(`Could not read STKEY: ${message(e)}`);
        updateStatus("disconnected");
      } finally {
        setBusy(null);
      }
    },
    [updateStatus],
  );

  const detach = useCallback(
    async (next: ConnectionStatus) => {
      const transport = transportRef.current;
      transportRef.current = null;
      if (transport) await transport.close().catch(() => undefined);
      setDeviceConfig(null);
      setDeviceMidi(null);
      setDeviceSticks(null);
      setDeviceInfo(null);
      updateStatus(next);
    },
    [updateStatus],
  );

  useEffect(() => {
    if (typeof navigator === "undefined" || !("hid" in navigator)) {
      queueMicrotask(() => updateStatus("unsupported"));
      return;
    }
    const hid = navigator.hid;

    const onConnect = (event: HIDConnectionEvent) => {
      if (isConfigInterface(event.device)) void attach(event.device);
    };
    const onDisconnect = (event: HIDConnectionEvent) => {
      if (transportRef.current?.device !== event.device) return;
      const toUf2 = statusRef.current === "uf2";
      void detach(toUf2 ? "uf2" : "disconnected");
      if (!toUf2) setNotice("STKEY was disconnected.");
    };

    hid.addEventListener("connect", onConnect);
    hid.addEventListener("disconnect", onDisconnect);
    hid
      .getDevices()
      .then((devices) => {
        const device = devices.find(isConfigInterface);
        if (device) void attach(device);
        else updateStatus("disconnected");
      })
      .catch(() => updateStatus("disconnected"));

    return () => {
      hid.removeEventListener("connect", onConnect);
      hid.removeEventListener("disconnect", onDisconnect);
      const transport = transportRef.current;
      transportRef.current = null;
      void transport?.close().catch(() => undefined);
    };
  }, [attach, detach, updateStatus]);

  const connect = useCallback(async () => {
    setError(null);
    try {
      const devices = await navigator.hid.requestDevice({ filters: HID_FILTERS });
      const device = devices.find(isConfigInterface);
      if (device) await attach(device);
    } catch (e) {
      setError(`Could not connect: ${message(e)}`);
    }
  }, [attach]);

  const disconnect = useCallback(async () => {
    setNotice(null);
    await detach("disconnected");
  }, [detach]);

  const run = useCallback(async <T,>(action: Exclude<BusyAction, null>, operation: (t: StkeyTransport) => Promise<T>) => {
    const transport = transportRef.current;
    if (!transport) throw new Error("STKEY is not connected");
    setBusy(action);
    setError(null);
    try {
      return await operation(transport);
    } finally {
      setBusy(null);
    }
  }, []);

  const reload = useCallback(async () => {
    try {
      const settings = await run("reading", readSettings);
      setDeviceMidi(settings.midi);
      setDeviceSticks(settings.sticks);
      setDeviceConfig(settings.config);
      setNotice("Loaded the settings from STKEY.");
    } catch (e) {
      setError(`Could not read STKEY: ${message(e)}`);
    }
  }, [run]);

  /** Returns true when written and saved. */
  const writeAndSave = useCallback(
    async (config: DeviceConfig, midi: MidiConfig | null, sticks: StickSettings | null) => {
      try {
        const saved = await run("writing", (t) => t.writeAndSave(config, midi, sticks));
        if (!saved) {
          setError("STKEY could not save the settings in Flash. The new settings work until it restarts.");
          return false;
        }
        const settings = await run("reading", readSettings);
        setDeviceMidi(settings.midi);
        setDeviceSticks(settings.sticks);
        setDeviceConfig(settings.config);
        setNotice("Saved to STKEY.");
        return true;
      } catch (e) {
        setError(`Could not write to STKEY: ${message(e)}`);
        return false;
      }
    },
    [run],
  );

  const factoryReset = useCallback(async () => {
    try {
      const ok = await run("resetting", (t) => t.factoryReset());
      if (!ok) setError("STKEY could not save the default settings.");
      const settings = await run("reading", readSettings);
      setDeviceMidi(settings.midi);
      setDeviceSticks(settings.sticks);
      setDeviceConfig(settings.config);
      if (ok) setNotice("Restored the default settings.");
    } catch (e) {
      setError(`Could not reset STKEY: ${message(e)}`);
    }
  }, [run]);

  /** For the input test: not marked busy, and errors are left to the caller. */
  const readSticks = useCallback(async (): Promise<SticksReading> => {
    const transport = transportRef.current;
    if (!transport) throw new Error("STKEY is not connected");
    return transport.readSticks();
  }, []);

  const enterUf2Mode = useCallback(async () => {
    try {
      updateStatus("uf2");
      const ok = await run("uf2", (t) => t.enterUf2Mode());
      if (!ok) throw new Error("STKEY refused the request");
    } catch (e) {
      updateStatus(transportRef.current ? "connected" : "disconnected");
      setError(`Could not enter UF2 mode: ${message(e)}`);
    }
  }, [run, updateStatus]);

  return {
    status,
    busy,
    deviceConfig,
    deviceMidi,
    deviceSticks,
    deviceInfo,
    error,
    notice,
    connect,
    disconnect,
    reload,
    writeAndSave,
    factoryReset,
    enterUf2Mode,
    readSticks,
    clearMessages: () => {
      setError(null);
      setNotice(null);
    },
  };
}
