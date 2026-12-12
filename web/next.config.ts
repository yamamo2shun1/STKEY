import type { NextConfig } from "next";

// Static export (out/). Set NEXT_BASE_PATH (e.g. "/STKEY") when the site is
// served from a sub path such as GitHub Pages.
const basePath = process.env.NEXT_BASE_PATH ?? "";

const nextConfig: NextConfig = {
  output: "export",
  basePath,
  images: { unoptimized: true },
};

export default nextConfig;
