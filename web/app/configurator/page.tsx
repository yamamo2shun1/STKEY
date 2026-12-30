import type { Metadata } from "next";
import { Configurator } from "./configurator.tsx";

const TITLE = "STKEY Configurator";
const DESCRIPTION = "Edit the keymap and LED of STKEY in the browser (WebHID).";

// openGraph and twitter replace the root layout's whole objects, and a page that
// sets them does not take the root's image files either, so everything is set here.
const IMAGE = {
  width: 1200,
  height: 630,
  alt: "STKEY logo over a photo: the keyboard with two joysticks and four knobs on a wooden table, with a foldable phone standing behind it",
};

export const metadata: Metadata = {
  title: TITLE,
  description: DESCRIPTION,
  openGraph: {
    type: "website",
    siteName: "STKEY",
    locale: "en_US",
    url: "/configurator/",
    title: TITLE,
    description: DESCRIPTION,
    images: [{ url: "/opengraph-image.jpg", ...IMAGE }],
  },
  twitter: {
    card: "summary_large_image",
    title: TITLE,
    description: DESCRIPTION,
    images: [{ url: "/twitter-image.jpg", ...IMAGE }],
  },
};

export default function ConfiguratorPage() {
  return <Configurator />;
}
