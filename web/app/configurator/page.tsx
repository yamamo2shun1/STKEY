import type { Metadata } from "next";
import { Configurator } from "./configurator.tsx";

export const metadata: Metadata = {
  title: "STKEY Configurator",
  description: "Edit the keymap and LED of STKEY in the browser (WebHID).",
};

export default function ConfiguratorPage() {
  return <Configurator />;
}
