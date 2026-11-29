/* MZ — the apps image of the external apps area, built in the browser.
 *
 * The same method as userland/tools/link_apps.py: each relocatable .nwa is linked at
 * its final flash address in the slot's external apps area with the EADK runtime
 * (web/installer/<model>/eadk.o), with GNU ld and objcopy built as WebAssembly
 * (firmware/sti2d-play-source-v1/customize/ld). Each app is aligned on the sector
 * unit; one erased sector after the last app ends the list.
 *
 * Works in the browser (window.MZLink) and in Node (module.exports) for the tests.
 */
(function (root) {
  "use strict";

  var hex = function (n) { return "0x" + n.toString(16); };

  /* runTool(tool, args, files) -> Promise<{code, log, read(name)}> is given by the caller */
  function linkerScript(kit, flashStart, flashLength, slot) {
    return kit.linker
      .split("{{ flashStart }}").join(hex(flashStart))
      .split("{{ flashLength }}").join(hex(flashLength))
      .split("{{ ramStart }}").join(hex(slot.ramStart))
      .split("{{ ramLength }}").join(hex(slot.ramEnd - slot.ramStart))
      .split("{{ trampolineStart }}").join(hex(slot.trampoline));
  }

  function u32(b, o) { return (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0; }

  /* apps: [{name, bytes}] in the order they go on the calculator.
   * Returns {image: Uint8Array (without the final erased sector), placed: [{name, address, size}]} */
  async function linkApps(opts) {
    var kit = opts.kit, slot = kit.slots[opts.slot], runTool = opts.runTool, log = opts.log || function () {};
    var sector = kit.sector, areaEnd = slot.appsEnd;
    var parts = [], placed = [], length = 0;
    for (var i = 0; i < opts.apps.length; i++) {
      var app = opts.apps[i];
      var address = slot.appsStart + length;
      var files = { "app.ld": new TextEncoder().encode(linkerScript(kit, address, areaEnd - address, slot)),
                    "app.nwa": app.bytes, "eadk.o": opts.eadk };
      var args = ["-T", "app.ld", "--gc-sections", "-e", "_start", "--allow-multiple-definition", "app.nwa", "eadk.o"];
      if (opts.libgcc) { files["libgcc.a"] = opts.libgcc; args.push("libgcc.a"); }
      args.push("-o", "app.elf");
      var linked = await runTool("ld", args, files);
      if (linked.code) throw new Error(app.name + " : liaison impossible.\n" + linked.log);
      var bin = await runTool("objcopy", ["-O", "binary", "app.elf", "app.bin"], { "app.elf": linked.read("app.elf") });
      if (bin.code) throw new Error(app.name + " : conversion impossible.\n" + bin.log);
      var data = bin.read("app.bin");
      if (data.length < 28 || u32(data, 0) !== 0xDEC0BEBA) throw new Error(app.name + " n'est pas une app NumWorks (EADK).");
      if (u32(data, 24) < data.length) throw new Error(app.name + " : taille d'app incohérente.");
      var padded = Math.ceil(data.length / sector) * sector;
      if (slot.appsStart + length + padded + sector > areaEnd) {
        var e = new Error(app.name + " ne rentre pas : l'espace des apps fait " + Math.round((areaEnd - slot.appsStart) / 1024) + " Ko.");
        e.code = "full";
        throw e;
      }
      parts.push({ data: data, padded: padded });
      placed.push({ name: app.name, address: address, size: data.length });
      log(app.name + " @ " + hex(address) + " · " + data.length + " octets");
      length += padded;
    }
    var image = new Uint8Array(length).fill(0xff);
    var offset = 0;
    parts.forEach(function (p) { image.set(p.data, offset); offset += p.padded; });
    return { image: image, placed: placed };
  }

  /* An estimate of the room an app takes (the linked app is about the size of its .nwa) */
  function estimate(kit, size) { return Math.ceil(size * 0.92 / kit.sector) * kit.sector; }

  /* MZ Play: the launcher and the chosen games of the pack kit (web/installer/<model>/play),
   * linked into one relocatable app (.nwa), as the STI2D-OS V2 installer did.
   * files: {name: bytes} for play.files and "<id>.o" of each game; ids: the games' ids. */
  async function linkPack(opts) {
    var play = opts.play, runTool = opts.runTool;
    var games = play.games.filter(function (g) { return opts.ids.indexOf(g.id) >= 0; })
      .sort(function (a, b) { return a.index - b.index; });
    var files = {};
    play.files.forEach(function (f) { files[f] = opts.files[f]; });
    games.forEach(function (g) { files[g.id + ".o"] = opts.files[g.id + ".o"]; });
    var script = play.head + games.map(function (g) {
      return play.block.split("@I").join(String(g.index)).split("@G").join(g.id);
    }).join("") + play.tail;
    files["numplay.ld"] = new TextEncoder().encode(script);
    var args = play.link.concat(["-T", "numplay.ld"], play.files, games.map(function (g) { return g.id + ".o"; }), ["-o", "play.nwa"]);
    var linked = await runTool("ld", args, files);
    if (linked.code) throw new Error("MZ Play : liaison impossible.\n" + linked.log);
    var stripped = await runTool("objcopy", ["--strip-unneeded", "play.nwa", "stripped.nwa"], { "play.nwa": linked.read("play.nwa") });
    if (stripped.code) throw new Error("MZ Play : préparation impossible.\n" + stripped.log);
    return stripped.read("stripped.nwa");
  }
  /* the room MZ Play takes, as linkApps() places it */
  function packRoom(kit, play, ids) {
    var size = play.overhead + play.games.filter(function (g) { return ids.indexOf(g.id) >= 0; }).reduce(function (s, g) { return s + g.size; }, 0);
    return Math.ceil(size / kit.sector) * kit.sector;
  }

  var api = { linkApps: linkApps, linkPack: linkPack, packRoom: packRoom, linkerScript: linkerScript, estimate: estimate };
  if (typeof module === "object" && module.exports) module.exports = api;
  else root.MZLink = api;
})(this);
