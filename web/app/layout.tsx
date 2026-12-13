import type { Metadata } from "next";
import { Inter, JetBrains_Mono, Space_Grotesk } from "next/font/google";
import "./globals.css";

const inter = Inter({ subsets: ["latin"], variable: "--font-inter" });
const spaceGrotesk = Space_Grotesk({ subsets: ["latin"], variable: "--font-display" });
const jetbrainsMono = JetBrains_Mono({ subsets: ["latin"], variable: "--font-mono" });

// Where the site is published (GitHub Pages with a custom domain). Shared links
// need absolute URLs for their images, and these are made from this address.
const SITE_URL = "https://stkey.jumbleq.io";

const TITLE = "STKEY — a keyboard with joysticks and knobs";
const DESCRIPTION =
  "STKEY is a 38-key ortholinear keyboard with two joysticks and four rotary encoders. Change its keymap in the browser.";

// The shared image itself comes from app/opengraph-image.jpg and app/twitter-image.jpg.
export const metadata: Metadata = {
  metadataBase: new URL(SITE_URL),
  title: TITLE,
  description: DESCRIPTION,
  openGraph: {
    type: "website",
    siteName: "STKEY",
    locale: "en_US",
    url: "/",
    title: TITLE,
    description: DESCRIPTION,
  },
  twitter: {
    card: "summary_large_image",
    title: TITLE,
    description: DESCRIPTION,
  },
};

export default function RootLayout({ children }: Readonly<{ children: React.ReactNode }>) {
  return (
    <html lang="en" className={`${inter.variable} ${spaceGrotesk.variable} ${jetbrainsMono.variable}`}>
      <body>{children}</body>
    </html>
  );
}
