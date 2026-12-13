import { test } from "node:test";
import assert from "node:assert/strict";
import { formatReleaseDate, getLatestRelease } from "../app/latest-release.ts";

test("formats the release date as a short English date", () => {
  assert.equal(formatReleaseDate("2026-12-12T08:45:27Z"), "Dec 12, 2026");
});

test("takes the day in UTC", () => {
  assert.equal(formatReleaseDate("2026-12-12T23:30:00Z"), "Dec 12, 2026");
  assert.equal(formatReleaseDate("2027-01-01T00:10:00Z"), "Jan 1, 2027");
});

async function withFetch(fake, run) {
  const real = globalThis.fetch;
  const warn = console.warn;
  globalThis.fetch = fake;
  console.warn = () => {};
  try {
    return await run();
  } finally {
    globalThis.fetch = real;
    console.warn = warn;
  }
}

test("reads the tag, page and date of the latest release", async () => {
  const body = {
    tag_name: "v0.9.2",
    html_url: "https://github.com/yamamo2shun1/STKEY/releases/tag/v0.9.2",
    published_at: "2026-12-12T08:45:27Z",
  };
  const release = await withFetch(async () => new Response(JSON.stringify(body)), getLatestRelease);
  assert.deepEqual(release, { tag: "v0.9.2", url: body.html_url, date: "Dec 12, 2026" });
});

test("returns null when GitHub answers with an error", async () => {
  const release = await withFetch(async () => new Response("rate limited", { status: 403 }), getLatestRelease);
  assert.equal(release, null);
});

test("returns null when GitHub cannot be reached", async () => {
  const release = await withFetch(async () => {
    throw new TypeError("fetch failed");
  }, getLatestRelease);
  assert.equal(release, null);
});
