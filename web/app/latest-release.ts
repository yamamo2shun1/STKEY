// The latest firmware release, read from GitHub once at build time. The Pages
// workflow also builds when a release is published, so the page stays current.

export type Release = { tag: string; url: string; date: string };

const API_URL = "https://api.github.com/repos/yamamo2shun1/STKEY/releases/latest";

// "Dec 12, 2026"; the day is taken in UTC so it does not depend on where the site is built.
export function formatReleaseDate(publishedAt: string): string {
  return new Date(publishedAt).toLocaleDateString("en-US", {
    year: "numeric",
    month: "short",
    day: "numeric",
    timeZone: "UTC",
  });
}

// Returns null when GitHub cannot be reached, so that the build still succeeds
// and the page falls back to a plain link to the latest release.
export async function getLatestRelease(): Promise<Release | null> {
  const headers: Record<string, string> = { Accept: "application/vnd.github+json" };
  // In GitHub Actions the workflow passes its token, which avoids the low rate limit for anonymous requests.
  if (process.env.GITHUB_TOKEN) headers.Authorization = `Bearer ${process.env.GITHUB_TOKEN}`;
  try {
    const res = await fetch(API_URL, { headers });
    if (!res.ok) {
      console.warn(`latest release: GitHub answered ${res.status}`);
      return null;
    }
    const data = (await res.json()) as { tag_name?: string; html_url?: string; published_at?: string };
    if (!data.tag_name || !data.html_url || !data.published_at) return null;
    return { tag: data.tag_name, url: data.html_url, date: formatReleaseDate(data.published_at) };
  } catch (e) {
    console.warn(`latest release: ${e instanceof Error ? e.message : e}`);
    return null;
  }
}
