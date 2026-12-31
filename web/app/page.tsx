import Image from "next/image";
import Link from "next/link";
import { ArrowRight } from "lucide-react";
import { GITHUB_URL, SiteHeader } from "./site-header.tsx";
import { getLatestRelease } from "./latest-release.ts";
import { StkeyLogo } from "./stkey-logo.tsx";
import desk from "../images/stkey-desk.jpg";
import top from "../images/stkey-top.jpg";
import front from "../images/stkey-front.jpg";
import sticks from "../images/stkey-sticks.jpg";

const LATEST_RELEASE_URL = `${GITHUB_URL}/releases/latest`;

const DEMO_ID = "32ebZ1yksmM";

const FEATURES = [
  {
    title: "10 × 4 ortholinear",
    body: "Low-profile hot-swap switches in two five-column blocks. Two layouts, each with a normal and an upper layer.",
  },
  {
    title: "Two joysticks",
    body: "One under each thumb. Each stick has eight directions, and each direction can be any key — arrows, shortcuts, anything you like.",
  },
  {
    title: "Rotary encoders",
    body: "A 2 × 2 block in the middle. Each knob sends MIDI Control Change; press it to switch between two CCs, shown by its RGB LEDs.",
  },
];

const SPECS: [string, string][] = [
  ["Keys", "38, 10 × 4 ortholinear"],
  ["Switches", "Gateron Low Profile 2.0, KS-27 hot-swap sockets"],
  ["Joysticks", "2 × mini 2-axis analog thumbstick"],
  ["Encoders", "4 × Bourns PEC11R with push switch, 2 RGB LEDs each"],
  ["USB", "HID keyboard + configuration HID + MIDI"],
  ["Firmware update", "UF2 — copy a file to the STKEYBOOT drive"],
];

const STEPS = [
  { title: "Enter UF2 mode", body: <>Press “Enter UF2 mode” in the Configurator. STKEY restarts into its bootloader.</> },
  { title: "Find STKEYBOOT", body: <>A USB drive named <code>STKEYBOOT</code> appears on your computer.</> },
  { title: "Copy the .uf2", body: <>Drop the firmware file on the drive. STKEY writes it and starts the new version.</> },
];

const CONFIGURATOR_POINTS = [
  "Both layouts' normal and upper layers, and 8 directions per stick",
  "Encoder LED color and brightness",
  "Write & save to flash — changes apply at once",
  "Input test for keys and sticks",
  "One click into UF2 mode for firmware updates",
];

export default async function Home() {
  const release = await getLatestRelease();
  return (
    <div className="site">
      <SiteHeader page="home" />
      <main>
        <section className="section hero-section">
          <div className="hero-text">
            <p className="eyebrow">OPEN-SOURCE KEYBOARD · USB HID + MIDI</p>
            <h1>Keys, sticks and knobs on one compact board.</h1>
            <p className="lead">
              STKEY is a 38-key ortholinear keyboard with two joysticks and four rotary encoders. Change its keymap right in the
              browser — nothing to install.
            </p>
            <div className="button-row">
              <Link href="/configurator/" className="button button-yellow button-large">
                Open Configurator <ArrowRight size={16} aria-hidden="true" />
              </Link>
              <a href={GITHUB_URL} className="button button-ghost button-large">
                View on GitHub
              </a>
            </div>
            <ul className="chips" aria-label="At a glance">
              <li>10 × 4 ortholinear</li>
              <li>2 joysticks</li>
              <li>4 encoders</li>
              <li>UF2 updates</li>
            </ul>
          </div>
          <Image
            src={desk}
            alt="STKEY on a wooden table, connected to a foldable phone that stands behind it, next to a mug"
            className="photo hero-photo"
            sizes="(max-width: 1100px) 100vw, 600px"
            priority
          />
        </section>

        <section id="features" className="section">
          <p className="eyebrow">FEATURES</p>
          <h2>More than keys.</h2>
          <div className="feature-grid">
            {FEATURES.map((f) => (
              <div className="feature" key={f.title}>
                <h3>{f.title}</h3>
                <p>{f.body}</p>
              </div>
            ))}
          </div>
        </section>

        <section id="demo" className="section demo-section" aria-labelledby="demo-heading">
          <div className="demo-copy">
            <p className="eyebrow">STKEY IN USE · 1:40</p>
            <h2 id="demo-heading">Live coding in the snow.</h2>
            <p className="band-lead">
              Watch a live set in Strudel on an Android phone. The performer edits the code on STKEY and turns a knob
              to sweep the filter on the chords via MIDI. The beat and piano stay unfiltered.
            </p>
            <a href={`https://youtu.be/${DEMO_ID}`} className="button button-ghost">
              Watch on YouTube <ArrowRight size={16} aria-hidden="true" />
            </a>
          </div>
          <iframe
            className="demo-player"
            title="STKEY live coding demo with Strudel on Android"
            src={`https://www.youtube-nocookie.com/embed/${DEMO_ID}`}
            loading="lazy"
            referrerPolicy="strict-origin-when-cross-origin"
            allow="encrypted-media; picture-in-picture"
            allowFullScreen
          />
        </section>

        <section className="section photo-row" aria-label="Photos">
          <Image
            src={top}
            alt="STKEY from above: two blocks of black keys on a clear base, four lit knobs in the center and a joystick under each block"
            className="photo photo-wide"
            sizes="(max-width: 1200px) 100vw, 1152px"
          />
          <Image
            src={front}
            alt="STKEY from the front: the four knobs stand in the center, with a joystick in a black housing on each side"
            className="photo"
            sizes="(max-width: 800px) 100vw, 600px"
          />
          <Image src={sticks} alt="Close-up of the four knobs, lit from below, and the two joysticks next to them" className="photo" sizes="(max-width: 800px) 100vw, 600px" />
        </section>

        <section id="configurator" className="section">
          <div className="configurator-band">
            <p className="eyebrow eyebrow-teal">STKEY CONFIGURATOR</p>
            <h2>Remap it in your browser.</h2>
            <p className="band-lead">The Configurator talks to STKEY over WebHID. Plug it in, press Connect, and edit.</p>
            <ul className="band-list">
              {CONFIGURATOR_POINTS.map((p) => (
                <li key={p}>{p}</li>
              ))}
            </ul>
            <div className="button-row button-row-center">
              <Link href="/configurator/" className="button button-teal button-large">
                Open Configurator
              </Link>
              <span className="muted-small">Chrome or Edge on desktop</span>
            </div>
            <p className="muted-small">
              Prefer a desktop app? <a href="https://github.com/yamamo2shun1/Confiseur">Confiseur</a> v0.15.0 or later works too.
            </p>
          </div>
        </section>

        <section id="specs" className="section specs-section">
          <div className="specs-heading">
            <p className="eyebrow">SPECS</p>
            <h2>What&apos;s inside</h2>
          </div>
          <div className="specs-table-box">
            <table className="spec-table">
              <tbody>
                {SPECS.map(([name, value]) => (
                  <tr key={name}>
                    <th scope="row">{name}</th>
                    <td>{value}</td>
                  </tr>
                ))}
              </tbody>
            </table>
          </div>
        </section>

        <section id="firmware" className="section section-last">
          <p className="eyebrow">FIRMWARE</p>
          <div className="firmware-heading">
            <h2>Update in three steps</h2>
            <a href={release?.url ?? LATEST_RELEASE_URL} className="button button-ghost">
              Download firmware{" "}
              <span className="muted-mono">{release ? `${release.tag} · ${release.date}` : "latest release"}</span>
            </a>
          </div>
          <ol className="step-grid">
            {STEPS.map((s, i) => (
              <li className="step" key={s.title}>
                <span className="step-number" aria-hidden="true">
                  {i + 1}
                </span>
                <h3>{s.title}</h3>
                <p>{s.body}</p>
              </li>
            ))}
          </ol>
        </section>
      </main>

      <footer className="site-footer">
        <div className="site-footer-inner">
          <span>
            <StkeyLogo className="site-footer-logo" /> by yamamo2shun1
          </span>
          <nav aria-label="Footer">
            <Link href="/configurator/">Configurator</Link>
            <a href={GITHUB_URL}>GitHub</a>
          </nav>
        </div>
      </footer>
    </div>
  );
}
