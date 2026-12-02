/* A NumWorks N0120 on the official software, seen through WebUSB, for the browser installer test.
 * Injected before the page (Playwright addInitScript). DfuSe as the calculator does it:
 * DNLOAD 0x21 sets the address pointer, 0x41 erases a page, block 2 writes at the
 * pointer (a real N0120 refused block 3 with status 1, errTARGET),
 * an empty block 2 leaves DFU; UPLOAD block 2 reads at the pointer. Only the free slot
 * (shown in the interface string) may be erased; the active slot may be read.
 * window.__calc holds the flash (64 KiB pages), the erased pages and the leave address. */
(function () {
  "use strict";
  const FREE = window.__FREE_SLOT || "A";
  const FREE_BASE = FREE === "A" ? 0x90000000 : 0x90400000, ACTIVE_BASE = FREE === "A" ? 0x90400000 : 0x90000000;
  const PAGE = 0x10000;
  const pages = new Map();
  const calc = window.__calc = { pages, erased: [], leave: null, writes: 0 };
  function page(addr) {
    const base = addr - (addr % PAGE);
    if (!pages.has(base)) pages.set(base, new Uint8Array(PAGE).fill(0xff));
    return pages.get(base);
  }
  function put(addr, data) { for (let i = 0; i < data.length; i++) page(addr + i)[(addr + i) % PAGE] = data[i]; }
  calc.read = (addr, n) => { const out = new Uint8Array(n); for (let i = 0; i < n; i++) out[i] = page(addr + i)[(addr + i) % PAGE]; return out; };
  /* the official kernel header of the active slot: magic, "26.3.0", ..., magic */
  const header = new Uint8Array(24);
  header.set([0xf0, 0x0d, 0xc0, 0xde], 0);
  header.set(Array.from(window.__OFFICIAL_VERSION || "26.3.0", (c) => c.charCodeAt(0)), 4);
  header.set([0xf0, 0x0d, 0xc0, 0xde], 20);
  put(ACTIVE_BASE + 8, header);

  let pointer = 0, state = 2, status = 0;
  const name = "@Flash/" + "0x" + FREE_BASE.toString(16) + "/64*064Kg";
  const configDescriptor = new Uint8Array([
    9, 2, 27, 0, 1, 1, 0, 0x80, 50,            // configuration
    9, 4, 0, 0, 0, 0xfe, 1, 2, 0,              // interface (DFU), no string index: name from WebUSB
    9, 0x21, 0x0b, 0xff, 0, 0x00, 0x08, 0x1a, 0x01, // DFU functional, wTransferSize 2048
  ]);
  const dv = (bytes) => new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const device = {
    vendorId: 0x0483, productId: 0xa291, deviceVersionMajor: 1, deviceVersionMinor: 2, deviceVersionSubminor: 0,
    productName: "NumWorks Calculator", opened: false, configuration: null,
    async open() { this.opened = true; },
    async close() { this.opened = false; },
    async selectConfiguration() { this.configuration = { interfaces: [{ alternates: [{ interfaceName: name }] }] }; },
    async claimInterface() {}, async selectAlternateInterface() {},
    async controlTransferIn(setup, length) {
      if (setup.requestType === "standard") return { data: dv(configDescriptor.slice(0, length)), status: "ok" };
      if (setup.request === 3) { const s = new Uint8Array([status, 0, 0, 0, state, 0]); return { data: dv(s), status: "ok" }; }
      if (setup.request === 2) {
        if (state !== 2 && state !== 9) { state = 10; throw new DOMException("stall", "NetworkError"); }
        state = 9;
        return { data: dv(calc.read(pointer + (setup.value - 2) * 2048, length)), status: "ok" };
      }
      throw new Error("unexpected IN request " + setup.request);
    },
    async controlTransferOut(setup, data) {
      const bytes = data ? new Uint8Array(data.buffer || data, data.byteOffset || 0, data.byteLength) : new Uint8Array(0);
      if (setup.request === 6 || setup.request === 4) { state = 2; status = 0; return { status: "ok" }; }  // ABORT / CLRSTATUS
      if (setup.request !== 1) throw new Error("unexpected OUT request " + setup.request);
      if (setup.value === 0) {
        const addr = dv(bytes).getUint32(1, true);
        if (bytes[0] === 0x21) pointer = addr;
        else if (bytes[0] === 0x41) {
          if (addr < FREE_BASE || addr >= FREE_BASE + 0x400000 || addr % PAGE) { state = 10; status = 8; return { status: "ok" }; }
          pages.set(addr, new Uint8Array(PAGE).fill(0xff));
          calc.erased.push(addr);
        }
        state = 5;
        return { status: "ok" };
      }
      if (bytes.length === 0) { calc.leave = pointer; state = 7; return { status: "ok" }; }
      if (setup.value !== 2) { state = 10; status = 1; return { status: "ok" }; }
      const at = pointer;
      if (at < FREE_BASE || at + bytes.length > FREE_BASE + 0x400000) { state = 10; status = 3; return { status: "ok" }; }
      for (let i = 0; i < bytes.length; i++) {
        const p = page(at + i), o = (at + i) % PAGE;
        p[o] &= bytes[i];  // flash: bits only go from 1 to 0 without an erase
      }
      calc.writes++;
      state = 5;
      return { status: "ok" };
    },
  };
  Object.defineProperty(navigator, "usb", { value: {
    async requestDevice() { return device; },
    async getDevices() { return []; },
    addEventListener() {},
  } });
})();
