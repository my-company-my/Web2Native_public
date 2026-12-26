// Web2Native — compila JSX, TypeScript y módulos npm con esbuild. Lo ejecuta w2n con Node.
// Entrada: un JSON en argv[2]. Salida: una línea JSON con el resultado.
import { createRequire } from "node:module";
import fs from "node:fs";
import path from "node:path";
import { pathToFileURL } from "node:url";

const opt = JSON.parse(process.argv[2]), { root, out, main, prod } = opt;
const say = (o) => { process.stdout.write(JSON.stringify(o) + "\n"); process.exit(o.ok ? 0 : 1); };
const abs = (p) => path.join(root, p), read = (p) => fs.readFileSync(p, "utf8"), slash = (p) => p.split(path.sep).join("/");
const req = createRequire(path.join(root, "package.json"));
// Busca en node_modules de la carpeta y sus padres. No usa NODE_PATH ni paquetes globales, porque esbuild tampoco los encuentra.
const has = (m) => { for (let d = path.resolve(root); ; d = path.dirname(d)) { if (fs.existsSync(path.join(d, "node_modules", m, "package.json"))) return true; if (d === path.dirname(d)) return false; } };
const pkg = fs.existsSync(abs("package.json")) ? JSON.parse(read(abs("package.json"))) : {};
const deps = { ...pkg.dependencies, ...pkg.devDependencies };
const isCode = /\.(jsx|tsx|ts|mts|js|mjs)$/i, skip = new Set(["node_modules", "dist", "build", "out"]);
const walk = (d, f) => { for (const e of fs.readdirSync(d, { withFileTypes: true })) { if (e.name[0] === "." || skip.has(e.name)) continue; const p = path.join(d, e.name); if (e.isDirectory()) walk(p, f); else f(p); } };
const pkgName = (s) => s.split("/").slice(0, s[0] === "@" ? 2 : 1).join("/");
const mainIsCode = isCode.test(main);

// ---- páginas y sus scripts
const pages = [], entries = {}, inline = new Map(); let n = 0;
const attr = (tag, a) => { const m = tag.match(new RegExp("\\s" + a + "\\s*=\\s*(\"([^\"]*)\"|'([^']*)'|([^\\s>]+))", "i")); return m ? m[2] ?? m[3] ?? m[4] : null; };
if (mainIsCode) { entries["w2n-build/main"] = "w2n-main"; pages.push({ file: "w2n-main.html", html: `<!doctype html>\n<html>\n<head>\n<meta charset="utf-8">\n<meta name="viewport" content="width=device-width, initial-scale=1">\n<title>${(opt.title || "").replace(/[&<]/g, (c) => (c === "&" ? "&amp;" : "&lt;"))}</title>\n<!--css:w2n-build/main-->\n</head>\n<body>\n<div id="root"></div>\n<script src="/w2n-build/main.js"></script>\n</body>\n</html>\n` }); }
else walk(root, (p) => {
  if (!/\.html?$/i.test(p)) return; const file = slash(path.relative(root, p)); let changed = false; const base = path.dirname(p); const local = (s) => { s = s.split(/[?#]/)[0]; const q = s[0] === "/" ? abs(s) : path.join(base, s); return !fs.existsSync(q) && s[0] === "/" && fs.existsSync(abs("public" + s)) ? null : q; };
  let html = read(p).replace(/<!--[\s\S]*?-->/g, (c) => c).replace(/<script\b([^>]*)>([\s\S]*?)<\/script>/gi, (all, a, body) => {
    const src = attr(a, "src"), mod = /module/i.test(attr(a, "type") || ""); let entry; if (src) { if (/^([a-z]+:)?\/\//i.test(src)) return all; const f = local(src); if (!f || !(/\.(jsx|tsx|ts|mts)$/i.test(src) || (mod && Object.keys(deps).length))) return all; entry = f; } else { const t = (attr(a, "type") || "").toLowerCase(), jsx = /jsx|typescript|tsx/.test(t); if (!jsx && !(mod && /(from|import)\s*["'][^."'/]/.test(body))) return all; entry = "w2n-inline:" + n; inline.set(entry, { body, dir: base, loader: jsx || !mod ? "tsx" : "js" }); }
    const key = "w2n-build/e" + n++; entries[key] = entry; changed = true; return `<!--css:${key}--><script defer src="/${key}.js"></script>`;
  });
  html = html.replace(/<link\b[^>]*>/gi, (tag) => { if (!/stylesheet/i.test(attr(tag, "rel") || "")) return tag; const h = attr(tag, "href"); if (!h || /^([a-z]+:)?\/\//i.test(h)) return tag; const f = local(h); if (!f || !fs.existsSync(f) || !tw.test(read(f))) return tag; const key = "w2n-build/e" + n++; entries[key] = f; changed = true; return `<!--css:${key}-->`; });
  if (changed) pages.push({ file, html });
});

// ---- Tailwind: se usa si el proyecto lo declara o si w2n.json tiene "tailwind": true
var tw = /@tailwind\s+(base|components|utilities)|@import\s+["']tailwindcss/;
const wantTw = opt.tailwind || "tailwindcss" in deps; const twVer = () => { try { return parseInt(JSON.parse(read(req.resolve("tailwindcss/package.json"))).version); } catch { return 0; } };

// ---- paquetes que faltan
const need = new Set(); if (!has("esbuild")) need.add("esbuild");
if (wantTw) { if (!has("tailwindcss")) { need.add(deps.tailwindcss ? "tailwindcss" : "tailwindcss@3"); if (!deps.tailwindcss) need.add("postcss"); } else if (twVer() >= 4 && !has("@tailwindcss/postcss")) need.add("@tailwindcss/postcss"); if (!has("postcss")) need.add("postcss"); }
const auto = !("preact" in deps && !("react" in deps)); if (mainIsCode) for (const m of auto ? ["react", "react-dom"] : ["preact"]) if (!has(m)) need.add(m);
if (need.has("esbuild")) { const seen = new Set(), scan = (f) => { if (seen.has(f) || !fs.existsSync(f)) return; seen.add(f); const t = read(f); if (/\.(jsx|tsx)$/i.test(f) && !has("react") && auto) need.add("react"); for (const m of t.matchAll(/(?:\bfrom|\bimport|\brequire\s*\(|\bimport\s*\()\s*["']([^"'\n]+)["']/g)) { const s = m[1]; if (s[0] === ".") { const q = path.join(path.dirname(f), s); for (const e of ["", ".jsx", ".tsx", ".ts", ".js", "/index.jsx", "/index.tsx", "/index.js", "/index.ts"]) if (fs.existsSync(q + e) && fs.statSync(q + e).isFile() && isCode.test(q + e)) { scan(q + e); break; } } else if (s[0] !== "/" && !s.includes(":") && !has(pkgName(s))) need.add(pkgName(s)); } }; for (const e of Object.values(entries)) if (e === "w2n-main") scan(abs(main)); else if (!inline.has(e)) scan(e); }
const missing = (l) => { const s = [...l]; const declared = s.filter((m) => pkgName(m.replace(/(?!^)@\d.*$/, "")) in deps); return { ok: false, missing: s.filter((m) => !declared.includes(m)), declared }; };
if (need.size) say(missing(need));

const esbuild = await import(pathToFileURL(req.resolve("esbuild")).href).then((m) => m.default ?? m);
let css; if (wantTw) {
  const postcss = req("postcss"); const cfg = ["js", "cjs", "mjs", "ts"].map((e) => abs("tailwind.config." + e)).find((f) => fs.existsSync(f)); const content = [slash(root) + "/**/*.{html,js,jsx,ts,tsx,mjs}", "!" + slash(root) + "/node_modules/**", "!" + slash(root) + "/.w2n/**"];
  const plugin = twVer() >= 4 ? req("@tailwindcss/postcss")({ base: root, optimize: false }) : req("tailwindcss")(cfg ? { config: cfg } : { content }); css = async (text, from) => (await postcss([plugin]).process(text, { from, to: undefined })).css;
}
const twEntry = () => (twVer() >= 4 ? '@import "tailwindcss";' : "@tailwind base;@tailwind components;@tailwind utilities;");
let usedTw = false; const styles = []; if (wantTw) walk(root, (p) => { if (/\.css$/i.test(p) && tw.test(read(p))) styles.push(p); });
const plugin = { name: "w2n", setup(b) {
  b.onResolve({ filter: /^w2n-(main|inline:\d+|tailwind)$/ }, (a) => ({ path: a.path, namespace: "w2n" }));
  b.onLoad({ filter: /.*/, namespace: "w2n" }, async (a) => {
    if (a.path === "w2n-tailwind") return { contents: await css(twEntry(), abs("w2n-tailwind.css")), loader: "css", resolveDir: root }; if (a.path.startsWith("w2n-inline")) { const i = inline.get(a.path); return { contents: i.body, loader: i.loader, resolveDir: i.dir }; }
    // main puede exportar el componente raíz por defecto o montar la página por su cuenta.
    const src = JSON.stringify("./" + slash(main)); return { resolveDir: root, loader: "js", contents: (wantTw && !styles.length ? 'import "w2n-tailwind";\n' : "") + `import * as app from ${src};\n` + (auto ? `import { createElement } from "react";\nimport { createRoot } from "react-dom/client";\nconst C = app["default"];\nif (C) createRoot(document.getElementById("root")).render(createElement(C));\n` : `import { h, render } from "preact";\nconst C = app["default"];\nif (C) render(h(C, {}), document.getElementById("root"));\n`) };
  });
  if (css) b.onLoad({ filter: /\.css$/ }, async (a) => { const t = read(a.path); if (!tw.test(t)) return; usedTw = true; return { contents: await css(t, a.path), loader: "css", resolveDir: path.dirname(a.path) }; });
} };
if (wantTw && !mainIsCode && !styles.length) { const k = "w2n-build/tailwind"; entries[k] = "w2n-tailwind"; for (const p of pages) p.html = p.html.replace(/<\/head>|<body|$/i, (m) => `<!--css:${k}-->` + m); }
const mode = prod ? "production" : "development", env = { MODE: mode, DEV: !prod, PROD: !!prod, SSR: false, BASE_URL: "/" };
fs.rmSync(out, { recursive: true, force: true }); fs.mkdirSync(out, { recursive: true });
let r; try {
  r = await esbuild.build({
    entryPoints: Object.fromEntries(Object.entries(entries)), outdir: out, bundle: true, format: "iife", platform: "browser", target: "es2022", jsx: "automatic", jsxDev: !prod, ...(auto ? {} : { jsxImportSource: "preact" }), minify: !!prod, sourcemap: false, charset: "utf8", metafile: true, logLevel: "silent", absWorkingDir: root, publicPath: "/", assetNames: "w2n-build/[name]-[hash]", legalComments: "none", plugins: [plugin],
    supported: { "nesting": true, "color-functions": false, "media-range": false, "gradient-interpolation": false }, define: { "process.env.NODE_ENV": JSON.stringify(mode), "import.meta.env": JSON.stringify(env), global: "globalThis" },
    loader: { ".js": "jsx", ".svg": "file", ".png": "file", ".jpg": "file", ".jpeg": "file", ".gif": "file", ".webp": "file", ".avif": "file", ".ico": "file", ".mp3": "file", ".wav": "file", ".ogg": "file", ".flac": "file", ".m4a": "file", ".woff": "file", ".woff2": "file", ".ttf": "file", ".otf": "file", ".wasm": "file", ".glb": "file", ".gltf": "file", ".mid": "file", ".bin": "file" },
  });
} catch (e) {
  if (!e.errors) say({ ok: false, errors: [String(e.stack || e)] }); const miss = new Set(); for (const x of e.errors) { const m = x.text.match(/^Could not resolve "([^"]+)"/); if (m && !/^[./]|:/.test(m[1])) miss.add(pkgName(m[1])); } if (miss.size) say(missing(miss));
  say({ ok: false, errors: await esbuild.formatMessages(e.errors, { kind: "error", color: opt.color }) });
}
for (const p of pages) { p.html = p.html.replace(/<!--css:([^>]*?)-->/g, (_, k) => (fs.existsSync(path.join(out, k + ".css")) ? `<link rel="stylesheet" href="/${k}.css">` : "")); const f = path.join(out, p.file); fs.mkdirSync(path.dirname(f), { recursive: true }); fs.writeFileSync(f, p.html); }
const inputs = Object.keys(r.metafile.inputs).filter((f) => !f.includes("node_modules") && !f.startsWith("w2n:")).map(slash);
say({ ok: true, main: mainIsCode ? "w2n-main.html" : main, inputs, bytes: Object.values(r.metafile.outputs).reduce((a, o) => a + o.bytes, 0), warnings: await esbuild.formatMessages(r.warnings.filter((w) => w.id !== "empty-import-meta"), { kind: "warning", color: opt.color }) });
