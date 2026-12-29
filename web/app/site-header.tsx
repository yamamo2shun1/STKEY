import Link from "next/link";
import type { ReactNode } from "react";
import { StkeyLogo } from "./stkey-logo.tsx";

export const GITHUB_URL = "https://github.com/yamamo2shun1/STKEY";

function GitHubIcon() {
  return (
    <svg width="20" height="20" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="1.8" strokeLinecap="round" strokeLinejoin="round" aria-hidden="true">
      <path d="M9 19c-4.3 1.4-4.3-2.5-6-3m12 5v-3.5c0-1 .1-1.4-.5-2 2.8-.3 5.5-1.4 5.5-6a4.6 4.6 0 0 0-1.3-3.2 4.2 4.2 0 0 0-.1-3.2s-1.1-.3-3.5 1.3a12.3 12.3 0 0 0-6.2 0C6.5 2.8 5.4 3.1 5.4 3.1a4.2 4.2 0 0 0-.1 3.2A4.6 4.6 0 0 0 4 9.5c0 4.6 2.7 5.7 5.5 6-.6.6-.6 1.2-.5 2V21" />
    </svg>
  );
}

// The header shared by the introduction page and the Configurator. `page` marks
// where we are; `actions` replaces the Configurator button on the right.
export function SiteHeader({ page, actions }: { page: "home" | "configurator"; actions?: ReactNode }) {
  const onHome = page === "home";
  return (
    <header className="site-header">
      <div className="site-header-inner">
        <Link href="/" className="site-logo">
          <StkeyLogo />
        </Link>
        <nav aria-label="Main" className="site-nav">
          <Link href="/#features">Features</Link>
          <Link href="/#specs">Specs</Link>
          <Link href="/#firmware">Firmware</Link>
          {!onHome && (
            <Link href="/configurator/" aria-current="page">
              Configurator
            </Link>
          )}
        </nav>
        <div className="site-actions">
          <a href={GITHUB_URL} className="icon-link" aria-label="STKEY on GitHub">
            <GitHubIcon />
          </a>
          {actions ??
            (onHome && (
              <Link href="/configurator/" className="button button-teal">
                Configurator
              </Link>
            ))}
        </div>
      </div>
    </header>
  );
}
