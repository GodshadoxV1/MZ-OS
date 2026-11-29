/* End-to-end test of the browser installer (web/installer.html) on a simulated N0120
 * (fake_calculator.js): connect, read the official version, link apps, write, leave.
 * The flash written is compared with what the Python installer writes
 * (userland/tools/link_apps.py for the apps, mz.<slot>.dfu for the userland).
 *
 *   node tests/web_link/install_test.js [A|B] [pack|both]   (needs Playwright, arm-none-eabi-gcc)
 * "pack": only the MZ Play app with PACK's games; "both": the apps of the menu and the MZ Play app
 * in the same installation. The pack is compared with the same pack linked natively.
 */
"use strict";
const { chromium } = require("playwright");
const { spawn, execFileSync } = require("child_process");
const fs = require("fs");
const os = require("os");
const path = require("path");

const ROOT = path.resolve(__dirname, "../..");
const FREE = process.argv[2] || "A";
const PORT = 8000 + Math.floor(Math.random() * 900) + 50;
const CHOSEN = ["ai/Matrices-v4.nwa", "game/Snake.nwa", "game/ClashRoyale.nwa"];
const PACK = process.argv[3] === "pack" ? ["asphalt", "matrices", "balatro", "tetris", "pacman", "snake", "g2048"]
  : process.argv[3] === "both" ? ["tetris", "pacman", "g2048"] : null;
const APPS = process.argv[3] === "pack" ? [] : CHOSEN;

function fail(msg) { console.error("ÉCHEC : " + msg); process.exitCode = 1; }

(async () => {
  const server = spawn("python3", [path.join(ROOT, "scripts/serve.py"), String(PORT)], { stdio: "ignore", env: { ...process.env, BROWSER: "none" } });
  await new Promise((r) => setTimeout(r, 1500));
  const browser = await chromium.launch();
  try {
    const page = await browser.newPage();
    const errors = [];
    page.on("pageerror", (e) => errors.push(e.message));
    await page.addInitScript((args) => {
      window.__FREE_SLOT = args.free;
      localStorage.setItem("mz-web-installer-apps", JSON.stringify(args.chosen));
      if (args.pack) { localStorage.setItem("mz-web-installer-mode", "pack"); localStorage.setItem("mz-web-installer-pack", JSON.stringify(args.pack)); }
    }, { free: FREE, chosen: APPS, pack: PACK });
    await page.addInitScript({ path: path.join(__dirname, "fake_calculator.js") });
    await page.goto(`http://127.0.0.1:${PORT}/web/installer.html`);
    await page.waitForFunction(() => document.getElementById("cap-total").textContent !== "—", null, { timeout: 15000 });
    await page.click("#connect");
    await page.waitForFunction(() => document.getElementById("calc-title").textContent === "Calculatrice connectée", null, { timeout: 15000 });
    const info = await page.evaluate(() => ({ slot: document.getElementById("i-slot").textContent, official: document.getElementById("i-official").textContent, disabled: document.getElementById("install").disabled }));
    console.log("connectée :", JSON.stringify(info), await page.evaluate(() => document.getElementById("cap-used").textContent));
    if (info.slot !== FREE) fail("slot " + info.slot + " au lieu de " + FREE);
    if (info.official !== "Epsilon 26.3.0") fail("version officielle non lue : " + info.official);
    if (info.disabled) fail("bouton d'installation désactivé");
    await page.click("#install");
    await page.waitForFunction(() => /Terminé\.|ERREUR/.test(document.getElementById("log").textContent), null, { timeout: 180000 });
    const result = await page.evaluate(() => ({ log: document.getElementById("log").textContent, leave: window.__calc.leave }));
    console.log(result.log.trim());
    if (!/Terminé\./.test(result.log)) fail("installation non terminée");
    const kit = JSON.parse(fs.readFileSync(path.join(ROOT, "web/installer/n0120/kit.json"), "utf8"));
    const slot = kit.slots[FREE];
    if (result.leave !== slot.userland) fail("sortie DFU à " + result.leave + " au lieu de " + slot.userland);

    // native reference: same apps, same order (ai.js then games.js, as the page lists them)
    const order = [];
    const tmp = fs.mkdtempSync(path.join(os.tmpdir(), "mzweb-"));
    for (const [file, kind, dir] of [["ai.js", "ai", "library/ai"], ["games.js", "game", "library/games"]]) {
      const list = JSON.parse(fs.readFileSync(path.join(ROOT, "web/data", file), "utf8").split("=").slice(1).join("=").trim().replace(/;$/, ""));
      for (const e of list) if (APPS.includes(kind + "/" + e.filename)) order.push(path.join(ROOT, dir, e.filename));
    }
    if (PACK) {
      // MZ Play linked natively from the pack kit, as mzlink.js linkPack() does
      execFileSync("python3", ["-c", `
import gzip, json, subprocess, sys
from pathlib import Path
K = Path(sys.argv[1]); out = Path(sys.argv[2]); ids = sys.argv[3:]
meta = json.loads((K / "play.json").read_text())
games = sorted((g for g in meta["games"] if g["id"] in ids), key=lambda g: g["index"])
names = meta["files"] + [g["id"] + ".o" for g in games]
for n in names: (out / n).write_bytes(gzip.decompress((K / (n + ".gz")).read_bytes()))
(out / "numplay.ld").write_text(meta["head"] + "".join(meta["block"].replace("@I", str(g["index"])).replace("@G", g["id"]) for g in games) + meta["tail"])
subprocess.run(["arm-none-eabi-ld", *meta["link"], "-T", "numplay.ld", *names, "-o", "play.nwa"], cwd=out, check=True)
subprocess.run(["arm-none-eabi-objcopy", "--strip-unneeded", "play.nwa", "MZPlay.nwa"], cwd=out, check=True)`,
        path.join(ROOT, "web/installer/n0120/play"), tmp, ...PACK], { stdio: ["ignore", "ignore", "inherit"] });
      order.push(path.join(tmp, "MZPlay.nwa"));
    }
    const nativeBin = path.join(tmp, "native.bin");
    execFileSync("python3", ["-c", `
import sys; sys.path.insert(0, ${JSON.stringify(path.join(ROOT, "userland/tools"))})
import link_apps
link_apps.link("n0120", sys.argv[1], sys.argv[3:], sys.argv[2], log=lambda s: None)`,
      path.join(ROOT, `userland/firmware/n0120/mz.${FREE}.elf`), nativeBin, ...order], { stdio: ["ignore", "ignore", "ignore"] });
    const native = fs.readFileSync(nativeBin);
    const written = Buffer.from(await page.evaluate(([a, n]) => Array.from(window.__calc.read(a, n)), [slot.appsStart, native.length]));
    if (!written.equals(native)) fail("apps écrites différentes de link_apps.py");
    else console.log((PACK ? "MZ Play" : "apps") + " : " + native.length + " octets identiques à link_apps.py (secteur de fin effacé compris)");
    if (PACK) {
      if (written.indexOf("MZ Play") < 0) fail("nom MZ Play absent des apps écrites");
    }

    // userland: the DFU element, untouched with the included wallpaper
    const dfu = fs.readFileSync(path.join(ROOT, `userland/firmware/n0120/mz.${FREE}.dfu`));
    const size = dfu.readUInt32LE(289), address = dfu.readUInt32LE(285);
    const element = dfu.subarray(293, 293 + size);
    const userland = Buffer.from(await page.evaluate(([a, n]) => Array.from(window.__calc.read(a, n)), [address, size]));
    if (address !== slot.userland || !userland.equals(element)) fail("userland écrit différent de mz." + FREE + ".dfu");
    else console.log("userland : " + size + " octets identiques à mz." + FREE + ".dfu à 0x" + address.toString(16));
    if (errors.length) fail("erreurs JavaScript : " + errors.join(" | "));
  } finally {
    await browser.close();
    server.kill();
  }
  if (!process.exitCode) console.log("OK");
})().catch((e) => { console.error(e); process.exit(1); });
