import type { Metadata } from "next";
import "./globals.css";

export const metadata: Metadata = {
  title: "STKEY Configurator",
  description: "Edit the keymap and LED of STKEY in the browser (WebHID).",
};

export default function RootLayout({ children }: Readonly<{ children: React.ReactNode }>) {
  return (
    <html lang="en">
      <body>{children}</body>
    </html>
  );
}
