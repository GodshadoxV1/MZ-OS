/* MZ — browser installer (web/installer.html).
 *
 * Writes MZ to the calculator's INACTIVE slot over WebUSB (DfuSe), the same way
 * userland/installer/mzos_install.py does with dfu.py and dfu-util, but with
 * nothing to install on the computer: Chrome or Edge talk to the calculator, and
 * the chosen .nwa apps are linked here with GNU ld as WebAssembly (mzlink.js).
 *
 * Order, as the Python installer: the apps first, then the userland, then the
 * calculator leaves DFU on the userland, which starts MZ. The official software
 * in the active slot is never written: Reset (on the back) always brings it back.
 */
(function () {
  "use strict";

  var MODEL = "n0120";
  var KIT_DIR = "installer/" + MODEL + "/";
  var LD_DIR = "../firmware/mz-play-source-v1/customize/ld/";
  var SLOT_BASE = { A: 0x90000000, B: 0x90400000 };
  var USB_IDS = [{ vendorId: 0x0483, productId: 0xa291 }];
  var MARK = "MZ:STIMG:DATA:01", END = "MZ:STIMG:END!:02", RESOURCE_SIZE = 32 + 160 * 120 / 2;

  var $ = function (id) { return document.getElementById(id); };
  var hex = function (n) { return "0x" + (n >>> 0).toString(16).padStart(8, "0"); };
  var kb = function (n) { return n >= 1048576 ? (n / 1048576).toFixed(2).replace(".", ",") + " Mo" : Math.ceil(n / 1024) + " Ko"; };
  var sleep = function (ms) { return new Promise(function (r) { setTimeout(r, ms); }); };

  var kit = null, eadk = null, libgcc = null;
  var device = null, dfu = null, calc = null;  // calc: {slot, official, layout}
  var busy = false, filter = "all";
  var wallpaperResource = null, wallpaperReady = true;
  var mine = new Map();  // file name -> {bytes, name, icon}
  var chosen = new Set();
  try { JSON.parse(localStorage.getItem("mz-web-installer-apps") || "[]").forEach(function (id) { chosen.add(id); }); } catch (e) { /* optional */ }
  function save() {
    try {
      localStorage.setItem("mz-web-installer-apps", JSON.stringify(Array.from(chosen)));
      localStorage.setItem("mz-web-installer-pack", JSON.stringify(Array.from(packChosen)));
      localStorage.setItem("mz-web-installer-mode", mode);
    } catch (e) { /* optional */ }
  }
  /* Two lists, installed together: "apps", the chosen .nwa apps, each on its own (they show in
   * MZ's Jeux and Favoris tabs and in its MZ Play carousel); "pack", the MZ Play app with the
   * games chosen for it (one app: its games stay inside it). mode is the list on screen. */
  var mode = "apps", play = null, packChosen = null;
  try { mode = localStorage.getItem("mz-web-installer-mode") === "pack" ? "pack" : "apps"; } catch (e) { /* optional */ }
  function packIds() { return Array.from(packChosen || []); }
  /* the pack's suggested games, in its order, as long as they fit */
  function suggestPack() {
    packChosen = new Set();
    /* the room the apps of the menu leave */
    var cap = kit.slots[calc ? calc.slot : "A"].appsEnd - kit.slots[calc ? calc.slot : "A"].appsStart - kit.sector - used();
    play.games.filter(function (g) { return g.default; }).forEach(function (g) {
      if (MZLink.packRoom(kit, play, packIds().concat([g.id])) <= cap) packChosen.add(g.id);
    });
  }

  var library = []
    .concat((window.MZ_AI || []).map(function (a) { return { id: "ai/" + a.filename, kind: "ai", file: a.filename, name: a.title, size: a.size, cover: a.cover, url: "../library/ai/" + encodeURIComponent(a.filename) }; }))
    .concat((window.MZ_GAMES || []).map(function (a) { return { id: "game/" + a.filename, kind: "game", file: a.filename, name: a.title, size: a.size, cover: a.cover, url: "../library/games/" + encodeURIComponent(a.filename) }; }));
  function apps() {
    return library.concat(Array.from(mine.values()).map(function (m) { return { id: "mine/" + m.file, kind: "mine", file: m.file, name: m.name, size: m.bytes.length, icon: m.icon }; }));
  }

  /* ------------------------------------------------------------ logging */
  function log(text) { $("log").textContent += text + "\n"; $("log").scrollTop = 1e9; }
  function step(label) {
    var running = $("steps").querySelector("li.running");
    if (running) running.className = "done";
    var li = document.createElement("li");
    li.className = "running";
    li.textContent = label;
    $("steps").appendChild(li);
  }
  function stepsEnd(ok) {
    var running = $("steps").querySelector("li.running");
    if (running) running.className = ok ? "done" : "error";
  }
  function progress(fraction) { $("progress").style.width = (100 * Math.min(1, fraction)).toFixed(1) + "%"; }

  /* ------------------------------------------------------------ DfuSe over WebUSB */
  var DNLOAD = 1, UPLOAD = 2, GETSTATUS = 3, CLRSTATUS = 4, ABORT = 6;
  var STATE_IDLE = 2, STATE_DN_IDLE = 5, STATE_MANIFEST = 7, STATE_UP_IDLE = 9, STATE_ERROR = 10;

  function Dfu(dev) { this.device = dev; this.transferSize = 2048; }
  Dfu.prototype.setup = function (request, value) { return { requestType: "class", recipient: "interface", request: request, value: value, index: 0 }; };
  Dfu.prototype.out = function (request, value, data) { return this.device.controlTransferOut(this.setup(request, value), data); };
  Dfu.prototype.status = async function () {
    var r = await this.device.controlTransferIn(this.setup(GETSTATUS, 0), 6);
    var d = r.data, poll = d.getUint8(1) | (d.getUint8(2) << 8) | (d.getUint8(3) << 16);
    /* the calculator asks for 1 ms: it answers the next request once its flash write is
     * done anyway, and a browser timer costs 4 ms or more, so only longer waits are kept */
    if (poll > 5) await sleep(Math.min(poll, 5000));
    return { status: d.getUint8(0), state: d.getUint8(4) };
  };
  Dfu.prototype.waitIdle = async function (what) {
    for (var i = 0; i < 1000; i++) {
      var s = await this.status();
      if (s.state === STATE_DN_IDLE || s.state === STATE_IDLE || s.state === STATE_MANIFEST) return;
      if (s.state === STATE_ERROR) { await this.out(CLRSTATUS, 0); throw new Error(what + " : la calculatrice a refusé (statut DFU " + s.status + ")."); }
    }
    throw new Error(what + " : la calculatrice ne répond plus.");
  };
  Dfu.prototype.command = async function (byte, address, what) {
    var buf = new Uint8Array(5);
    buf[0] = byte;
    new DataView(buf.buffer).setUint32(1, address, true);
    await this.out(DNLOAD, 0, buf);
    await this.waitIdle(what);
  };
  Dfu.prototype.setAddress = function (a) { return this.command(0x21, a, "adresse " + hex(a)); };
  Dfu.prototype.erasePage = function (a) { return this.command(0x41, a, "effacement " + hex(a)); };
  Dfu.prototype.toIdle = async function () {
    for (var i = 0; i < 4; i++) {
      var s = await this.status();
      if (s.state === STATE_IDLE) return;
      if (s.state === STATE_DN_IDLE || s.state === STATE_UP_IDLE) await this.out(ABORT, 0);
      else await this.out(CLRSTATUS, 0);
    }
  };
  function erasedChunk(chunk) {
    for (var i = 0; i < chunk.length; i++) if (chunk[i] !== 0xff) return false;
    return true;
  }
  /* The calculator writes block n at pointer + (n - 2) * 2048 (ion dfu_interface.cpp): the
   * address is given once for 64 MiB, and blocks of 0xFF (the erased flash already holds
   * them) are skipped. Faster than an address and a block 2 for each 2 KiB. */
  Dfu.prototype.write = async function (address, data, onProgress) {
    var size = this.transferSize, step = size === 2048 ? 0xFFF0 : 1, block = 2;
    for (var offset = 0; offset < data.length; offset += size, block++) {
      var chunk = data.subarray(offset, Math.min(offset + size, data.length));
      if (block === 2 || block - 2 >= step) {
        await this.setAddress(address + offset);
        block = 2;
      }
      if (!erasedChunk(chunk)) {
        await this.out(DNLOAD, block, chunk);
        await this.waitIdle("écriture " + hex(address + offset));
      }
      if (onProgress) onProgress(chunk.length);
    }
  };
  /* DfuSe upload: address pointer, back to idle, then block 2 reads from the pointer */
  Dfu.prototype.read = async function (address, length) {
    await this.setAddress(address);
    await this.out(ABORT, 0);
    var r = await this.device.controlTransferIn(this.setup(UPLOAD, 2), length);
    await this.out(ABORT, 0);
    return new Uint8Array(r.data.buffer, r.data.byteOffset, r.data.byteLength);
  };
  Dfu.prototype.leave = async function (address) {
    await this.setAddress(address);
    await this.out(DNLOAD, 2, new Uint8Array(0));
    try { await this.status(); } catch (e) { /* the calculator restarts */ }
  };
  Dfu.prototype.open = async function () {
    var d = this.device;
    await d.open();
    if (d.configuration === null) await d.selectConfiguration(1);
    await d.claimInterface(0);
    await d.selectAlternateInterface(0, 0);
    this.transferSize = await this.readTransferSize();
    await this.toIdle();
  };
  Dfu.prototype.configDescriptor = async function () {
    var r = await this.device.controlTransferIn({ requestType: "standard", recipient: "device", request: 6, value: 0x0200, index: 0 }, 1024);
    return new Uint8Array(r.data.buffer, r.data.byteOffset, r.data.byteLength);
  };
  Dfu.prototype.readTransferSize = async function () {
    try {
      var b = await this.configDescriptor();
      for (var i = 0; i + 1 < b.length && b[i] > 0; i += b[i]) if (b[i + 1] === 0x21 && b[i] >= 7) return b[i + 5] | (b[i + 6] << 8);
    } catch (e) { /* keep the default */ }
    return 2048;
  };
  /* The interface strings ("@Flash/0x90000000/...") give the writable memory. Chrome on
   * macOS may leave interfaceName empty: read the string descriptors too. */
  Dfu.prototype.layout = async function () {
    var names = [];
    this.device.configuration.interfaces.forEach(function (i) { i.alternates.forEach(function (a) { if (a.interfaceName) names.push(a.interfaceName); }); });
    try {
      var b = await this.configDescriptor();
      for (var i = 0; i + 1 < b.length && b[i] > 0; i += b[i]) {
        if (b[i + 1] !== 4 || b[i] < 9 || b[i + 8] === 0) continue;
        var sr = await this.device.controlTransferIn({ requestType: "standard", recipient: "device", request: 6, value: 0x0300 | b[i + 8], index: 0x0409 }, 255);
        var sb = new Uint8Array(sr.data.buffer, sr.data.byteOffset, sr.data.byteLength), text = "";
        for (var j = 2; j + 1 < Math.min(sb[0], sb.length); j += 2) text += String.fromCharCode(sb[j] | (sb[j + 1] << 8));
        if (text) names.push(text);
      }
    } catch (e) { /* keep what WebUSB gave */ }
    var segments = [], seen = {};
    names.forEach(function (name) {
      if (!/^@\s*Flash/i.test(name) || seen[name]) return;
      seen[name] = true;
      var parts = name.split("/");
      for (var p = 1; p + 1 < parts.length; p += 2) {
        var address = parseInt(parts[p], 16);
        parts[p + 1].split(",").forEach(function (seg) {
          var m = /(\d+)\*(\d+)(.)/.exec(seg);
          if (!m) return;
          var pageSize = parseInt(m[2], 10) * (m[3] === "K" ? 1024 : m[3] === "M" ? 1048576 : 1);
          var size = parseInt(m[1], 10) * pageSize;
          segments.push({ start: address, end: address + size, pageSize: pageSize });
          address += size;
        });
      }
    });
    return segments;
  };

  /* Erase the pages covering [address, address + length) (page size from the layout), then write */
  async function eraseAndWrite(address, data, layout, onProgress, eraseOnly) {
    var end = address + Math.max(data.length, 1);
    var page = address;
    while (page < end) {
      var seg = layout.filter(function (s) { return page >= s.start && page < s.end; })[0];
      var size = seg ? seg.pageSize : 0x10000;
      var start = page - ((page - (seg ? seg.start : 0)) % size);
      await dfu.erasePage(start);
      page = start + size;
    }
    if (!eraseOnly) await dfu.write(address, data, onProgress);
  }

  /* ------------------------------------------------------------ DFU file and wallpaper */
  function parseDfu(bytes) {
    var v = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    var sig = String.fromCharCode.apply(null, bytes.subarray(0, 5));
    if (sig !== "DfuSe") throw new Error("Fichier MZ invalide (pas un DfuSe).");
    var targets = bytes[10], pos = 11, elements = [];
    for (var t = 0; t < targets; t++) {
      var count = v.getUint32(pos + 270, true);
      pos += 274;
      for (var e = 0; e < count; e++) {
        var address = v.getUint32(pos, true), size = v.getUint32(pos + 4, true);
        elements.push({ address: address, data: bytes.slice(pos + 8, pos + 8 + size) });
        pos += 8 + size;
      }
    }
    return elements;
  }
  function indexOf(bytes, text, from) {
    var codes = Array.prototype.map.call(text, function (c) { return c.charCodeAt(0); });
    outer: for (var i = from || 0; i + codes.length <= bytes.length; i++) {
      for (var j = 0; j < codes.length; j++) if (bytes[i + j] !== codes[j]) continue outer;
      return i;
    }
    return -1;
  }
  /* as userland/installer/wallpaper.py customize(), on the userland element */
  var WALL_MODES = { image: 0, logo: 1, chess: 2, mzhands: 3 };  /* the byte after END (wallpaper.py MODES) */
  function customize(userland, resource, mode) {
    var start = indexOf(userland, MARK);
    if (start < 0 || indexOf(userland, MARK, start + 1) >= 0) throw new Error("Cette version de MZ ne contient pas la ressource de fond attendue.");
    var pos = start + MARK.length, end = pos + RESOURCE_SIZE;
    if (indexOf(userland, END, end) !== end || userland[end + END.length] > 3) throw new Error("Cette version de MZ ne contient pas la ressource de fond attendue.");
    if (resource) userland.set(resource, pos);
    userland[end + END.length] = mode;
  }
  /* as wallpaper.py decode(): a STIMG1 file -> palette (32 bytes) + 160x120 pixels, 4 bits each */
  function decodeStimg(text) {
    if (text.length > 65536) throw new Error("Le fichier STIMG doit faire au maximum 64 Ko.");
    var lines = text.replace(/^﻿/, "").split(/\r?\n/).filter(function (l, i, a) { return l || i < a.length - 1; });
    var header = lines.length ? /^#STIMG1 (\d{1,3}) (\d{1,3}) (\d{1,2})$/.exec(lines[0]) : null;
    if (!header) throw new Error("En-tête #STIMG1 manquant.");
    var w = +header[1], h = +header[2], count = +header[3];
    if (!(w >= 1 && w <= 160 && h >= 1 && h <= 120 && count >= 1 && count <= 16)) throw new Error("Dimensions ou palette STIMG invalides.");
    if (lines.length < 3 || !new RegExp("^#P [0-9A-Fa-f]{" + count * 4 + "}$").test(lines[1])) throw new Error("Palette STIMG invalide.");
    if (!lines.slice(2).every(function (l) { return l.indexOf("#D ") === 0; })) throw new Error("Seules les données d’image STIMG sont acceptées.");
    var raw;
    try { raw = atob(lines.slice(2).map(function (l) { return l.slice(3); }).join("")); } catch (e) { throw new Error("Pixels STIMG invalides."); }
    var pixels = new Uint8Array(w * h), n = 0;
    for (var i = 0; i < raw.length; i++) {
      var b = raw.charCodeAt(i), run = (b >> 4) + 1, index = b & 15;
      if (index >= count || n + run > w * h) throw new Error("Pixels STIMG invalides.");
      pixels.fill(index, n, n + run);
      n += run;
    }
    if (n !== w * h) throw new Error("Image STIMG incomplète.");
    var out = new Uint8Array(RESOURCE_SIZE);
    for (var c = 0; c < count * 2; c++) out[c] = parseInt(lines[1].substr(3 + 2 * c, 2), 16);
    for (var p = 0; p < 160 * 120; p += 2) {
      var y = Math.floor(p / 160), x = p % 160;
      var a = pixels[Math.floor(y * h / 120) * w + Math.floor(x * w / 160)];
      var a2 = pixels[Math.floor(y * h / 120) * w + Math.floor((x + 1) * w / 160)];
      out[32 + p / 2] = (a << 4) | a2;
    }
    return out;
  }
  function drawResource(bytes) {
    var ctx = $("wall-preview").getContext("2d"), image = ctx.createImageData(160, 120);
    for (var i = 0; i < 160 * 120; i++) {
      var pair = bytes[32 + (i >> 1)], idx = (i & 1) ? pair & 15 : pair >> 4;
      var color = (bytes[2 * idx] << 8) | bytes[2 * idx + 1];
      image.data.set([(color >> 11) * 255 / 31, ((color >> 5) & 63) * 255 / 63, (color & 31) * 255 / 31, 255], i * 4);
    }
    ctx.putImageData(image, 0, 0);
  }

  /* ------------------------------------------------------------ resources */
  async function fetchBytes(url) {
    var r = await fetch(url, { cache: "no-store" });
    if (!r.ok) throw new Error("Fichier introuvable : " + url + " (" + r.status + ").");
    return new Uint8Array(await r.arrayBuffer());
  }
  async function fetchGz(url) {
    var bytes = await fetchBytes(url);
    var stream = new Blob([bytes]).stream().pipeThrough(new DecompressionStream("gzip"));
    return new Uint8Array(await new Response(stream).arrayBuffer());
  }
  var toolFactories = null;
  function loadScript(src) {
    return new Promise(function (resolve, reject) {
      var s = document.createElement("script");
      s.src = src; s.onload = resolve; s.onerror = function () { reject(new Error("Chargement impossible : " + src)); };
      document.head.appendChild(s);
    });
  }
  /* ld.js and objcopy.js both define a global "Module": keep each factory as it loads */
  async function tools() {
    if (toolFactories) return toolFactories;
    var wasm = await Promise.all([fetchBytes(LD_DIR + "ld.wasm"), fetchBytes(LD_DIR + "objcopy.wasm")]);
    await loadScript(LD_DIR + "ld.js");
    var ld = window.Module;
    await loadScript(LD_DIR + "objcopy.js");
    toolFactories = { ld: { factory: ld, wasm: wasm[0] }, objcopy: { factory: window.Module, wasm: wasm[1] } };
    return toolFactories;
  }
  async function runTool(name, args, files) {
    var t = (await tools())[name], out = "";
    var m = await t.factory({ wasmBinary: t.wasm, print: function (s) { out += s + "\n"; }, printErr: function (s) { out += s + "\n"; } });
    Object.keys(files).forEach(function (f) { m.FS.writeFile(f, files[f]); });
    var code = 0;
    try { code = m.callMain(args); } catch (e) { if (e && typeof e.status === "number") code = e.status; else throw e; }
    return { code: code, log: out, read: function (f) { return m.FS.readFile(f); } };
  }

  /* ------------------------------------------------------------ apps list and room */
  function capacity() { return kit ? kit.slots[calc ? calc.slot : "A"].appsEnd - kit.slots[calc ? calc.slot : "A"].appsStart - kit.sector : null; }
  function packUsed() { return play && packChosen.size ? MZLink.packRoom(kit, play, packIds()) : 0; }
  function used() {
    if (!kit) return 0;
    return packUsed() + apps().filter(function (a) { return chosen.has(a.id); }).reduce(function (s, a) { return s + MZLink.estimate(kit, a.size); }, 0);
  }
  function renderPack() {
    var q = $("q").value.trim().toLowerCase(), ul = $("apps"), cap = capacity();
    ul.textContent = "";
    play.games.forEach(function (g) {
      if (q && (g.title + " " + g.tagline).toLowerCase().indexOf(q) < 0) return;
      var li = document.createElement("li"), label = document.createElement("label"), cb = document.createElement("input");
      cb.type = "checkbox";
      cb.checked = packChosen.has(g.id);
      cb.addEventListener("change", function () { cb.checked ? packChosen.add(g.id) : packChosen.delete(g.id); save(); renderCap(); });
      var art = document.createElement("img");
      art.className = "app-art"; art.src = g.thumb; art.alt = ""; art.loading = "lazy"; art.style.objectFit = "cover";
      var box = document.createElement("span"), name = document.createElement("span"), meta = document.createElement("span");
      box.className = "app-copy"; name.className = "name"; meta.className = "meta";
      name.textContent = g.title;
      meta.textContent = g.tagline;
      box.append(name, meta);
      var size = document.createElement("span");
      size.className = "size";
      size.textContent = kb(g.size);
      label.append(cb, art, box, size);
      li.append(label);
      if (cap && MZLink.packRoom(kit, play, [g.id]) > cap) { li.className = "too-big"; meta.textContent = "Trop gros pour MZ"; }
      ul.append(li);
    });
    if (!ul.children.length) ul.innerHTML = '<li class="meta">Aucun jeu.</li>';
  }
  function renderMode() {
    var pack = mode === "pack";
    document.querySelectorAll("#mode button").forEach(function (b) { b.setAttribute("aria-pressed", String(b.dataset.mode === mode)); });
    $("filters").classList.toggle("hidden", pack);
    $("add").classList.toggle("hidden", pack);
    $("pack-tools").classList.toggle("hidden", !pack);
    $("t-apps").textContent = pack ? "Jeux de l’app pack MZ Play" : "Jeux et applications dans le menu";
    $("apps-note").textContent = pack
      ? "En option : l’app pack MZ Play, une seule app avec son lanceur (" + kb(play.overhead) + ") et les jeux cochés ici. Elle s’ouvre sur un terminal blanc façon hacker (chaque jeu est un fichier .exe) ; ses jeux apparaissent aussi dans les onglets Jeux et Favoris de MZ, qui les lancent directement."
      : "Chaque jeu coché s’installe à part : il apparaît dans les onglets Jeux et Favoris de l’accueil MZ et dans le carrousel MZ Play (double π). Laisse tout décoché pour installer MZ seul.";
  }
  function renderApps() {
    if (mode === "pack" && play) return renderPack();
    var q = $("q").value.trim().toLowerCase(), ul = $("apps"), cap = capacity();
    ul.textContent = "";
    apps().forEach(function (a) {
      if (filter !== "all" && a.kind !== filter) return;
      if (q && (a.name + " " + a.file).toLowerCase().indexOf(q) < 0) return;
      var li = document.createElement("li"), label = document.createElement("label"), cb = document.createElement("input");
      cb.type = "checkbox";
      cb.checked = chosen.has(a.id);
      cb.addEventListener("change", function () { cb.checked ? chosen.add(a.id) : chosen.delete(a.id); save(); renderCap(); });
      var tooBig = cap && MZLink.estimate(kit, a.size) > cap;
      if (tooBig) { li.className = "too-big"; li.title = "Trop gros pour l’espace des apps de MZ (" + kb(cap) + ")."; }
      var src = a.icon || (a.cover ? a.cover : null);
      var art = document.createElement(src ? "img" : "span");
      art.className = "app-art";
      if (src) { art.src = src; art.alt = ""; art.loading = "lazy"; }
      else { art.textContent = a.name.slice(0, 2).toUpperCase(); art.setAttribute("aria-hidden", "true"); }
      var box = document.createElement("span"), name = document.createElement("span"), meta = document.createElement("span");
      box.className = "app-copy"; name.className = "name"; meta.className = "meta";
      name.textContent = a.name;
      meta.textContent = tooBig ? "Trop gros pour MZ" : a.file;
      box.append(name, meta);
      var size = document.createElement("span");
      size.className = "size";
      size.textContent = kb(a.size);
      label.append(cb, art, box, size);
      li.append(label);
      if (a.kind === "mine") {
        var del = document.createElement("button");
        del.className = "icon"; del.type = "button"; del.textContent = "×"; del.setAttribute("aria-label", "Retirer " + a.name);
        del.addEventListener("click", function () { mine.delete(a.file); chosen.delete(a.id); save(); renderApps(); renderCap(); });
        li.append(del);
      }
      ul.append(li);
    });
    if (!ul.children.length) ul.innerHTML = '<li class="meta">Aucune app.</li>';
  }
  function renderCap() {
    var n = apps().filter(function (a) { return chosen.has(a.id); }).length, np = play ? packChosen.size : 0, u = used(), cap = capacity();
    $("install").textContent = !n && !np ? "Installer MZ seul" : "Installer MZ avec ma sélection";
    var parts = [];
    if (n || !np) parts.push(n + " app" + (n > 1 ? "s" : ""));
    if (np) parts.push("pack " + np + " jeu" + (np > 1 ? "x" : ""));
    $("cap-used").textContent = parts.join(" + ") + " · " + kb(u);
    $("cap-total").textContent = cap ? kb(cap) : "—";
    $("bar").querySelector("i").style.width = (cap ? Math.min(100, 100 * u / cap) : 0) + "%";
    $("bar").classList.toggle("over", !!cap && u > cap);
    updateButton();
  }
  /* The Epsilon versions MZ can be installed on (kit.json). MZ's code is the same for every
     26.x; only the version MZ declares to the kernel changes (stampVersion). */
  function supportedVersions() { return (kit && kit.versions) || (kit ? [kit.slots.A.version] : []); }
  /* the official version MZ must match: the one read from the calculator, or the one typed */
  function targetVersion() {
    if (!calc) return "";
    return calc.official || $("epsilon-version").value.trim();
  }
  function versionOK() {
    if (!calc || !kit) return false;
    return supportedVersions().indexOf(targetVersion()) >= 0;
  }
  /* MZ's userland declares the official version it expects (userland_header.cpp,
     m_expectedSoftwareVersion): the kernel only boots a userland whose version equals its
     own. The compiled code is the same for every 26.x; only these 8 bytes change (offset 4,
     right after the header magic 0xDEC0EDFE). Stamp them with the calculator's version. */
  function stampVersion(userland, version) {
    if (userland[0] !== 0xFE || userland[1] !== 0xED || userland[2] !== 0xC0 || userland[3] !== 0xDE)
      throw new Error("En-tête du userland MZ introuvable : impossible d’ajuster la version.");
    if (!/^\d+\.\d+\.\d+$/.test(version) || version.length > 7) throw new Error("Version invalide : " + version);
    for (var i = 0; i < 8; i++) userland[4 + i] = i < version.length ? version.charCodeAt(i) : 0;
  }
  function updateButton() {
    var cap = capacity();
    $("install").disabled = busy || !calc || !versionOK() || !wallpaperReady || (cap != null && used() > cap);
    $("connect").disabled = busy;
  }

  /* ------------------------------------------------------------ calculator */
  function setNote(text, cls) { $("calc-note").className = "note" + (cls ? " " + cls : ""); $("calc-note").textContent = text; }
  function showCalc() {
    $("dot").className = "dot on";
    $("calc-title").textContent = "Calculatrice connectée";
    $("calc-info").classList.remove("hidden");
    $("i-model").textContent = MODEL.toUpperCase();
    $("i-official").textContent = calc.official ? "Epsilon " + calc.official : "À relever sur la NumWorks";
    $("i-ours").textContent = "Epsilon " + supportedVersions().join(", ");
    $("i-slot").textContent = calc.slot;
    $("connect").textContent = "Reconnecter";
    $("confirm-version").classList.toggle("hidden", !!calc.official);
    var supported = supportedVersions();
    if (calc.official && supported.indexOf(calc.official) < 0) {
      $("dot").className = "dot err";
      setNote("La calculatrice a Epsilon " + calc.official + " ; ce MZ gère " + supported.join(", ") + " : le logiciel officiel refuserait les autres. Mets la calculatrice sur une version gérée ou recompile MZ (APP_VERSION=" + calc.official + ").", "bad");
    } else if (!calc.official) {
      setNote("La version n’a pas pu être lue par USB : recopie celle de Paramètres → À propos (gérées : " + supported.join(", ") + ").");
    } else {
      setNote("Prête (Epsilon " + calc.official + "). Le slot " + calc.slot + " sera remplacé par MZ ; l’autre slot (logiciel officiel) ne change pas.");
    }
    renderApps();
    renderCap();
  }
  function forget() {
    device = dfu = calc = null;
    $("dot").className = "dot";
    $("calc-title").textContent = "Pas encore connectée";
    $("calc-info").classList.add("hidden");
    $("confirm-version").classList.add("hidden");
    $("connect").textContent = "Connecter la calculatrice";
    updateButton();
  }
  function modelOf(d) {
    return "n0" + d.deviceVersionMajor.toString(16) + d.deviceVersionMinor.toString(16) + d.deviceVersionSubminor.toString(16);
  }
  async function readOfficialVersion(activeSlot) {
    try {
      var h = await dfu.read(SLOT_BASE[activeSlot] + 8, 24);
      var magic = [0xf0, 0x0d, 0xc0, 0xde];
      for (var i = 0; i < 4; i++) if (h[i] !== magic[i] || h[20 + i] !== magic[i]) return null;
      var v = String.fromCharCode.apply(null, h.subarray(4, 12)).split("\0")[0];
      return /^\d+\.\d+\.\d+$/.test(v) ? v : null;
    } catch (e) {
      try { await dfu.toIdle(); } catch (e2) { /* ignore */ }
      return null;
    }
  }
  async function connect(d) {
    device = d;
    if (modelOf(d) !== MODEL) throw new Error("MZ est fait pour la N0120 ; la calculatrice branchée est une " + modelOf(d).toUpperCase() + ".");
    dfu = new Dfu(d);
    await dfu.open();
    var layout = await dfu.layout();
    var starts = layout.map(function (s) { return s.start; });
    var slot = null;
    /* as dfu.py: the slot that is shown is the free one */
    if (starts.indexOf(0x90000000) >= 0 && starts.indexOf(0x90400000) < 0) slot = "A";
    else if (starts.indexOf(0x90400000) >= 0 && starts.indexOf(0x90000000) < 0) slot = "B";
    else if (layout.length === 1 && (layout[0].start === 0x90030000 || layout[0].start === 0x90430000))
      throw new Error("MZ (ou un autre système non officiel) tourne sur la calculatrice. Appuie sur Reset au dos pour revenir au logiciel officiel, puis reconnecte-la.");
    if (!slot) throw new Error("Mémoire de la calculatrice non reconnue (" + (layout.map(function (s) { return hex(s.start); }).join(", ") || "aucune") + "). Débranche-la, appuie sur Reset, rebranche-la et réessaie.");
    var official = await readOfficialVersion(slot === "A" ? "B" : "A");
    calc = { slot: slot, official: official, layout: layout };
    showCalc();
  }
  async function onConnect() {
    if (!navigator.usb) return;
    try {
      var d = await navigator.usb.requestDevice({ filters: USB_IDS });
      await connect(d);
    } catch (e) {
      forget();
      var raw = "Message du navigateur : " + (e && e.name ? e.name + " — " : "") + (e && e.message ? e.message : String(e));
      if (e && e.name === "NotFoundError") setNote("Aucune calculatrice choisie. Vérifie qu’elle affiche « La calculatrice est connectée » ; si elle n’apparaît pas dans la liste, essaie un autre câble (certains ne font que charger) ou un autre port USB.", "warn");
      else if (e && (e.name === "SecurityError" || e.name === "NetworkError" || /claim|Unable to/i.test(e.message || "")))
        setNote("La calculatrice est déjà utilisée par une autre page ou un autre logiciel (my.numworks.com, l’installateur Python…). Ferme-les, débranche et rebranche la calculatrice, puis réessaie.", "bad");
      else setNote(e && e.message ? e.message : String(e), "bad");
      var small = document.createElement("small");
      small.style.cssText = "display:block;margin-top:6px;opacity:.8;word-break:break-word";
      small.textContent = raw;
      $("calc-note").appendChild(small);
    }
  }

  /* ------------------------------------------------------------ install */
  async function install() {
    busy = true;
    updateButton();
    $("job").classList.remove("hidden");
    $("steps").textContent = "";
    $("log").textContent = "";
    progress(0);
    var ok = false;
    try {
      var slot = calc.slot, target = kit.slots[slot], layout = calc.layout;
      step("Préparation de MZ");
      var elements = parseDfu(await fetchBytes(target.dfu));
      var userland = elements.filter(function (e) { return e.address === target.userland; })[0];
      if (!userland) throw new Error("Fichier MZ du slot " + slot + " invalide.");
      stampVersion(userland.data, targetVersion()); /* MZ declares the calculator's own version */
      var wallMode = $("wall-mode").value;
      customize(userland.data, wallMode === "import" ? wallpaperResource : null, WALL_MODES[wallMode === "import" ? "image" : wallMode]);

      var list = [];
      var selection = apps().filter(function (a) { return chosen.has(a.id); });
      if (selection.length) step("Préparation de " + selection.length + " app(s)");
      for (var i = 0; i < selection.length; i++) {
        var a = selection[i];
        list.push({ name: a.name, bytes: a.kind === "mine" ? mine.get(a.file).bytes : await fetchBytes(a.url) });
      }
      if (play && packChosen.size) {
        step("Préparation du pack MZ Play (" + packChosen.size + " jeux)");
        var ids = packIds(), files = {};
        var names = play.files.concat(ids.map(function (id) { return id + ".o"; }));
        for (var f = 0; f < names.length; f++) files[names[f]] = await fetchGz(KIT_DIR + "play/" + names[f] + ".gz");
        list.push({ name: "MZ Play", bytes: await MZLink.linkPack({ play: play, ids: ids, files: files, runTool: runTool }) });
      }
      var image = null;
      if (list.length) {
        var linked = await MZLink.linkApps({ kit: kit, slot: slot, apps: list, eadk: eadk, libgcc: libgcc, runTool: runTool, log: log });
        image = linked.image;
        log("Apps : " + kb(image.length) + " à partir de " + hex(target.appsStart));
      }
      if (dfu === null || !device.opened) throw new Error("La calculatrice a été débranchée.");
      var total = (image ? image.length : 0) + elements.reduce(function (n, e) { return n + e.data.length; }, 0), done = 0;
      var onProgress = function (n) { done += n; progress(done / total); };
      await dfu.toIdle();
      if (image) {
        step("Copie des apps sur la calculatrice");
        await eraseAndWrite(target.appsStart, image, layout, onProgress, false);
      }
      /* one erased sector after the last app ends the list (the older apps are forgotten) */
      await eraseAndWrite(target.appsStart + (image ? image.length : 0), new Uint8Array(0), layout, null, true);
      step("Installation de MZ (slot " + slot + ")");
      for (var k = 0; k < elements.length; k++) {
        log("Écriture de " + kb(elements[k].data.length) + " à " + hex(elements[k].address));
        await eraseAndWrite(elements[k].address, elements[k].data, layout, onProgress, false);
      }
      progress(1);
      step("Démarrage de MZ");
      await dfu.leave(target.userland);
      ok = true;
      stepsEnd(true);
      log("Terminé. La calculatrice redémarre sur MZ.");
      $("calc-title").textContent = "Transfert terminé";
      setNote("Terminé : la calculatrice redémarre sur MZ. Pour réinstaller, appuie sur Reset au dos puis reconnecte-la.", "");
    } catch (e) {
      stepsEnd(false);
      log("ERREUR : " + (e && e.message ? e.message : String(e)));
      if (e && e.code === "full") setNote(e.message + " Décoche des apps.", "bad");
      else if (e && e.name === "NetworkError") setNote("La connexion USB a été perdue. Rebranche la calculatrice, appuie sur Reset si elle est sur MZ, puis reconnecte-la.", "bad");
      else setNote((e && e.message) || String(e), "bad");
    } finally {
      busy = false;
      if (ok) { try { await device.close(); } catch (e) { /* restarted */ } forget(); $("calc-title").textContent = "Transfert terminé"; }
      updateButton();
    }
  }

  /* ------------------------------------------------------------ wallpaper */
  function selectWallpaper() {
    var wallMode = $("wall-mode").value;
    wallpaperResource = null;
    wallpaperReady = wallMode !== "import";
    $("wall-file").value = "";
    $("wall-preview").getContext("2d").clearRect(0, 0, 160, 120);
    $("wall-preview").classList.toggle("hidden", wallMode !== "image" && wallMode !== "import");
    $("chess-preview").classList.toggle("hidden", wallMode !== "chess");
    $("mzhands-preview").classList.toggle("hidden", wallMode !== "mzhands");
    $("mz-motion-preview").classList.toggle("hidden", wallMode !== "logo");
    $("wall-picker").classList.toggle("hidden", wallMode !== "import");
    $("wall-state").textContent = wallMode === "mzhands" ? "Fond animé · Mains MZ" : wallMode === "chess" ? "Fond animé · Chess" : wallMode === "logo" ? "Fond animé intégré à MZ." : wallMode === "import" ? "Sélectionne le fichier .py exporté par le portail." : "Fond inclus · Touché du bout des doigts";
    updateButton();
  }
  $("wall-mode").addEventListener("change", selectWallpaper);
  selectWallpaper();
  $("wall-file").addEventListener("change", async function (ev) {
    var file = ev.target.files[0];
    wallpaperResource = null;
    wallpaperReady = false;
    updateButton();
    if (!file) return;
    try {
      if (file.size > 65536) throw new Error("Limite de 64 Ko par image.");
      wallpaperResource = decodeStimg(await file.text());
      drawResource(wallpaperResource);
      wallpaperReady = true;
      $("wall-state").textContent = file.name + " · prêt pour l’installation";
    } catch (e) {
      $("wall-state").textContent = e.message;
    }
    updateButton();
  });

  /* ------------------------------------------------------------ added apps */
  $("add").addEventListener("click", function () { $("file").click(); });
  $("file").addEventListener("change", async function (ev) {
    for (var i = 0; i < ev.target.files.length; i++) {
      var f = ev.target.files[i];
      var bytes = new Uint8Array(await f.arrayBuffer());
      if (!/\.nwa$/i.test(f.name) || bytes[0] !== 0x7f || bytes[1] !== 0x45 || bytes[4] !== 1 || (bytes[18] | (bytes[19] << 8)) !== 40) {
        alert(f.name + " : ce n’est pas une app NumWorks (.nwa).");
        continue;
      }
      var info = {};
      try { info = await window.STINwa.inspect(f); } catch (e) { /* name from the file */ }
      mine.set(f.name, { file: f.name, bytes: bytes, name: info.name || f.name.replace(/\.nwa$/i, ""), icon: info.icon ? URL.createObjectURL(info.icon) : null });
      chosen.add("mine/" + f.name);
    }
    ev.target.value = "";
    save();
    renderApps();
    renderCap();
  });
  $("q").addEventListener("input", renderApps);
  document.querySelectorAll("#mode button").forEach(function (b) {
    b.addEventListener("click", function () {
      if (busy) return;
      mode = b.dataset.mode;
      save();
      renderMode();
      renderApps();
      renderCap();
    });
  });
  $("pack-defaults").addEventListener("click", function () { suggestPack(); save(); renderApps(); renderCap(); });
  $("pack-none").addEventListener("click", function () { packChosen.clear(); save(); renderApps(); renderCap(); });
  document.querySelectorAll("#filters button").forEach(function (b) {
    b.addEventListener("click", function () {
      filter = b.dataset.f;
      document.querySelectorAll("#filters button").forEach(function (x) { x.setAttribute("aria-pressed", String(x === b)); });
      renderApps();
    });
  });
  $("epsilon-version").addEventListener("input", function () {
    var typed = $("epsilon-version").value.trim(), supported = supportedVersions();
    $("version-hint").textContent = !typed ? "" : !/^\d+\.\d+\.\d+$/.test(typed) ? "Saisis les trois nombres séparés par des points."
      : supported.indexOf(typed) < 0 ? "MZ gère Epsilon " + supported.join(", ") + " : le logiciel officiel refuserait une autre version." : "Version gérée : MZ s’installera.";
    updateButton();
  });
  $("connect").addEventListener("click", onConnect);
  window.MZInstaller = { runTool: runTool, decodeStimg: decodeStimg, customize: customize, parseDfu: parseDfu, stampVersion: stampVersion };
  $("install").addEventListener("click", install);

  /* ------------------------------------------------------------ start */
  (async function () {
    if (!navigator.usb) {
      $("connect").disabled = true;
      setNote(!window.isSecureContext ? "Ouvre cette page par http://127.0.0.1 (Ouvrir le site MZ.bat) ou en https : le navigateur bloque l’USB sur un fichier ouvert directement."
        : "Ce navigateur ne permet pas l’USB (WebUSB). Utilise Chrome ou Edge sur ordinateur.", "bad");
    } else {
      navigator.usb.addEventListener("disconnect", function (ev) { if (ev.device === device && !busy) { forget(); setNote("Calculatrice débranchée."); } });
    }
    try {
      kit = await (await fetch(KIT_DIR + "kit.json", { cache: "no-store" })).json();
      eadk = await fetchBytes(KIT_DIR + "eadk.o");
      if (kit.libgcc) libgcc = await fetchBytes(KIT_DIR + "libgcc.a");
      try {
        play = await (await fetch(KIT_DIR + "play/play.json", { cache: "no-store" })).json();
        var saved = null;
        try { saved = JSON.parse(localStorage.getItem("mz-web-installer-pack") || "null"); } catch (e) { /* optional */ }
        var known = play.games.map(function (g) { return g.id; });
        packChosen = new Set(Array.isArray(saved) ? saved.filter(function (id) { return known.indexOf(id) >= 0; }) : []);
        /* the pack is an option: empty until games are chosen for it */
      } catch (e) {
        play = null;
        mode = "apps";
        $("mode").classList.add("hidden");
      }
    } catch (e) {
      setNote("Fichiers de l’installateur introuvables : ouvre cette page depuis le dossier MZ complet (Ouvrir le site MZ.bat).", "bad");
      $("connect").disabled = true;
      return;
    }
    renderMode();
    renderApps();
    renderCap();
    /* a calculator already allowed on this page: connect without the chooser */
    if (navigator.usb && navigator.usb.getDevices) {
      try {
        var known = (await navigator.usb.getDevices()).filter(function (d) { return d.vendorId === 0x0483 && d.productId === 0xa291; })[0];
        if (known) await connect(known);
      } catch (e) { forget(); }
    }
  })();
})();
