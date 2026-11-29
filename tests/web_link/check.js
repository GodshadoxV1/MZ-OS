/* Links apps with web/assets/js/mzlink.js (GNU ld/objcopy as WebAssembly) and prints the image,
 * to compare with userland/tools/link_apps.py (tests/test_web_link.py).
 *
 *   node tests/web_link/check.js <slot> <out.bin> app1.nwa [app2.nwa ...]
 */
"use strict";
const fs = require("fs");
const path = require("path");
const ROOT = path.resolve(__dirname, "../..");
const LD = path.join(ROOT, "firmware/sti2d-play-source-v1/customize/ld");
const MZLink = require(path.join(ROOT, "web/assets/js/mzlink.js"));

const factories = { ld: require(path.join(LD, "ld.js")), objcopy: require(path.join(LD, "objcopy.js")) };
const wasm = { ld: fs.readFileSync(path.join(LD, "ld.wasm")), objcopy: fs.readFileSync(path.join(LD, "objcopy.wasm")) };

async function runTool(name, args, files) {
  let log = "";
  const m = await factories[name]({ wasmBinary: wasm[name], print: (s) => { log += s + "\n"; }, printErr: (s) => { log += s + "\n"; } });
  for (const [f, data] of Object.entries(files)) m.FS.writeFile(f, data);
  let code = 0;
  try { code = m.callMain(args); } catch (e) { if (e && typeof e.status === "number") code = e.status; else throw e; }
  return { code, log, read: (f) => m.FS.readFile(f) };
}

(async () => {
  const [slot, out, ...apps] = process.argv.slice(2);
  const kitDir = path.join(ROOT, "web/installer/n0120");
  const kit = JSON.parse(fs.readFileSync(path.join(kitDir, "kit.json"), "utf8"));
  const { image } = await MZLink.linkApps({
    kit, slot, runTool, eadk: fs.readFileSync(path.join(kitDir, "eadk.o")),
    apps: apps.map((a) => ({ name: path.basename(a), bytes: fs.readFileSync(a) })),
  });
  fs.writeFileSync(out, image);
})().catch((e) => { console.error(e.message); process.exit(1); });
