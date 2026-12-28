import { defineConfig } from "vite";
import react from "@vitejs/plugin-react";
import { viteSingleFile } from "vite-plugin-singlefile";
import path from "node:path";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));

const juceFrontend = path.resolve(
  here,
  "../../../external/JUCE/modules/juce_gui_extra/native/typescript/webview-interop/dist/index.js"
);

const shared = path.resolve(here, "../../../external/sfizioso-player/src/ui-shared/src");

const reactRoot = path.resolve(here, "node_modules/react");
const reactDomRoot = path.resolve(here, "node_modules/react-dom");

export default defineConfig({
  plugins: [react(), viteSingleFile()],
  resolve: {
    alias: {
      "juce-framework-frontend": juceFrontend,
      "@shared": shared,
      "react/jsx-runtime": path.join(reactRoot, "jsx-runtime.js"),
      "react/jsx-dev-runtime": path.join(reactRoot, "jsx-dev-runtime.js"),
      "react-dom/client": path.join(reactDomRoot, "client.js"),
      react: reactRoot,
      "react-dom": reactDomRoot,
    },
  },
  // Escape non-ASCII text. JUCE's Linux web view doesn't decode the page as UTF-8.
  esbuild: { charset: "ascii" },
  build: {
    target: "esnext",
    cssCodeSplit: false,
    assetsInlineLimit: 100_000_000,
    rollupOptions: {
      output: { inlineDynamicImports: true },
    },
  },
});
