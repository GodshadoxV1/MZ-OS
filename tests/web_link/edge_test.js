/* Browser installer edge cases on the simulated calculator, and its STIMG wallpaper code
 * against userland/installer/wallpaper.py.
 *
 *   node tests/web_link/edge_test.js
 */
"use strict";
const { chromium } = require("playwright");
const { spawn, execFileSync } = require("child_process");
const fs = require("fs");
const path = require("path");

const ROOT = path.resolve(__dirname, "../..");
const PORT = 8000 + Math.floor(Math.random() * 900) + 50;
let failed = 0;
function check(ok, msg) { console.log((ok ? "PASS  " : "FAIL  ") + msg); if (!ok) failed++; }

/* a 40x30 STIMG with 3 colours: stripes, run-length coded as the portal does */
function stimg() {
  const w = 40, h = 30, px = [];
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) px.push(((x >> 3) + y) % 3);
  const runs = [];
  for (let i = 0; i < px.length;) { let n = 1; while (n < 16 && px[i + n] === px[i]) n++; runs.push(((n - 1) << 4) | px[i]); i += n; }
  const b64 = Buffer.from(runs).toString("base64");
  const lines = ["#STIMG1 40 30 3", "#P F800" + "07E0" + "001F"];
  for (let i = 0; i < b64.length; i += 76) lines.push("#D " + b64.slice(i, i + 76));
  return lines.join("\n") + "\n";
}

async function scenario(browser, init, run) {
  const page = await browser.newPage();
  const errors = [];
  page.on("pageerror", (e) => errors.push(e.message));
  await page.addInitScript(init);
  await page.addInitScript({ path: path.join(__dirname, "fake_calculator.js") });
  await page.goto(`http://127.0.0.1:${PORT}/web/installer.html`);
  await page.waitForFunction(() => document.getElementById("cap-total").textContent !== "—", null, { timeout: 15000 });
  await run(page);
  check(errors.length === 0, "aucune erreur JavaScript" + (errors.length ? " : " + errors.join(" | ") : ""));
  await page.close();
}

(async () => {
  const server = spawn("python3", [path.join(ROOT, "scripts/serve.py"), String(PORT)], { stdio: "ignore", env: { ...process.env, BROWSER: "none" } });
  await new Promise((r) => setTimeout(r, 1500));
  const browser = await chromium.launch();
  try {
    // an unsupported Epsilon version on the calculator: refused before anything is written
    await scenario(browser, () => { window.__OFFICIAL_VERSION = "26.5.0"; localStorage.clear(); }, async (page) => {
      await page.click("#connect");
      await page.waitForFunction(() => document.getElementById("calc-title").textContent === "Calculatrice connectée");
      const s = await page.evaluate(() => ({ disabled: document.getElementById("install").disabled, note: document.getElementById("calc-note").textContent }));
      check(s.disabled && /26\.5\.0/.test(s.note), "version non gérée : installation bloquée et expliquée");
    });
    // a supported non-base Epsilon version (26.4.0): accepted, install enabled
    await scenario(browser, () => { window.__OFFICIAL_VERSION = "26.4.0"; localStorage.clear(); }, async (page) => {
      await page.click("#connect");
      await page.waitForFunction(() => document.getElementById("calc-title").textContent === "Calculatrice connectée");
      const s = await page.evaluate(() => ({ disabled: document.getElementById("install").disabled, note: document.getElementById("calc-note").textContent }));
      check(!s.disabled && /26\.4\.0/.test(s.note) && /Prête/.test(s.note), "version 26.4.0 gérée : installation permise");
    });
    // MZ already running: only its own slot is shown
    await scenario(browser, () => {
      localStorage.clear();
      const desc = Object.getOwnPropertyDescriptor;
      window.addEventListener("DOMContentLoaded", () => {
        const usb = navigator.usb, orig = usb.requestDevice;
        usb.requestDevice = async () => { const d = await orig(); const sel = d.selectConfiguration.bind(d);
          d.selectConfiguration = async () => { await sel(); d.configuration.interfaces[0].alternates[0].interfaceName = "@Flash/0x90030000/61*064Kg"; }; return d; };
      });
    }, async (page) => {
      await page.click("#connect");
      await page.waitForFunction(() => /Reset/.test(document.getElementById("calc-note").textContent));
      check(true, "MZ en marche : demande d'appuyer sur Reset");
    });
    // no calculator chosen in the browser's list
    await scenario(browser, () => {
      localStorage.clear();
      window.addEventListener("DOMContentLoaded", () => { navigator.usb.requestDevice = async () => { throw new DOMException("No device selected.", "NotFoundError"); }; });
    }, async (page) => {
      await page.click("#connect");
      await page.waitForFunction(() => /câble/.test(document.getElementById("calc-note").textContent));
      check(true, "aucune calculatrice choisie : conseils câble et écran");
    });
    // STIMG: same resource and same DFU patch as wallpaper.py
    await scenario(browser, () => { localStorage.clear(); }, async (page) => {
      const text = stimg();
      const web = await page.evaluate(async (t) => {
        const r = window.MZInstaller.decodeStimg(t);
        const bytes = new Uint8Array(await (await fetch("../userland/firmware/n0120/mz.A.dfu")).arrayBuffer());
        const el = window.MZInstaller.parseDfu(bytes)[0];
        const copy = el.data.slice();
        window.MZInstaller.customize(copy, r, 0);
        const logo = el.data.slice();
        window.MZInstaller.customize(logo, null, 1);
        const chess = el.data.slice();
        window.MZInstaller.customize(chess, null, 2);
        const hands = el.data.slice();
        window.MZInstaller.customize(hands, null, 3);
        return { resource: Array.from(r), patched: Array.from(copy), logo: Array.from(logo), chess: Array.from(chess), hands: Array.from(hands) };
      }, text);
      const py = JSON.parse(execFileSync("python3", ["-c", `
import sys, json; sys.path.insert(0, ${JSON.stringify(path.join(ROOT, "userland/installer"))})
import wallpaper
text = sys.stdin.read()
r = wallpaper.decode(text)
d = open(${JSON.stringify(path.join(ROOT, "userland/firmware/n0120/mz.A.dfu"))}, "rb").read()
size = int.from_bytes(d[289:293], "little")
def element(img): return list(img[293:293 + size])
print(json.dumps({"resource": list(r), "patched": element(wallpaper.customize(d, r, 0)), "logo": element(wallpaper.customize(d, None, 1)), "chess": element(wallpaper.customize(d, None, 2)), "hands": element(wallpaper.customize(d, None, 3))}))`], { input: text, maxBuffer: 1 << 26 }).toString());
      check(JSON.stringify(web.resource) === JSON.stringify(py.resource), "STIMG décodé comme wallpaper.py");
      check(JSON.stringify(web.patched) === JSON.stringify(py.patched), "fond importé placé dans MZ comme wallpaper.py");
      check(JSON.stringify(web.logo) === JSON.stringify(py.logo), "logo tournant activé comme wallpaper.py");
      check(JSON.stringify(web.chess) === JSON.stringify(py.chess), "fond Chess activé comme wallpaper.py");
      check(JSON.stringify(web.hands) === JSON.stringify(py.hands), "fond Mains MZ activé comme wallpaper.py");
    });
    // stampVersion: MZ declares the calculator's version, like wallpaper.stamp_version
    await scenario(browser, () => { localStorage.clear(); }, async (page) => {
      const web = await page.evaluate(async () => {
        const bytes = new Uint8Array(await (await fetch("../userland/firmware/n0120/mz.A.dfu")).arrayBuffer());
        const el = window.MZInstaller.parseDfu(bytes)[0];
        const out = {};
        for (const v of ["26.3.0", "26.4.0", "26.4.1"]) {
          const copy = el.data.slice();
          window.MZInstaller.stampVersion(copy, v);
          out[v] = Array.from(copy.subarray(0, 16));
        }
        return out;
      });
      const py = JSON.parse(execFileSync("python3", ["-c", `
import sys, json; sys.path.insert(0, ${JSON.stringify(path.join(ROOT, "userland/installer"))})
import wallpaper
d = open(${JSON.stringify(path.join(ROOT, "userland/firmware/n0120/mz.A.dfu"))}, "rb").read()
# the browser stamps the parsed element (from offset 293); stamp_version works on the whole DFU
print(json.dumps({v: list(wallpaper.stamp_version(d, v)[293:293 + 16]) for v in ["26.3.0", "26.4.0", "26.4.1"]}))`]).toString());
      for (const v of ["26.3.0", "26.4.0", "26.4.1"])
        check(JSON.stringify(web[v]) === JSON.stringify(py[v]), "version " + v + " inscrite comme wallpaper.py");
      const bad = await page.evaluate(async () => {
        const el = window.MZInstaller.parseDfu(new Uint8Array(await (await fetch("../userland/firmware/n0120/mz.A.dfu")).arrayBuffer()))[0];
        try { window.MZInstaller.stampVersion(el.data.slice(), "26.4"); return "no throw"; } catch (e) { return "throws"; }
      });
      check(bad === "throws", "stampVersion refuse une version mal formée");
    });
  } finally {
    await browser.close();
    server.kill();
  }
  console.log(failed ? failed + " échec(s)" : "OK");
  process.exitCode = failed ? 1 : 0;
})().catch((e) => { console.error(e); process.exit(1); });
