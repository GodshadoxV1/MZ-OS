"use strict";
const byId = id => document.getElementById(id);
const layout = byId("layout");
layout.addEventListener("change", () => {
  const classic = layout.value === "1";
  byId("screen").src = classic ? "classique.png" : "grille.png";
  byId("screen").alt = byId("caption").textContent = classic ? "Capture du carrousel MZ Classic" : "Capture de la grille MZ";
});
byId("settings").addEventListener("submit", event => {
  event.preventDefault();
  const data = ["# Profil MZ", "E=" + layout.value, "A=" + byId("accent").selectedIndex,
    "N=" + Number(byId("anim").checked), "W=" + byId("wall").value, ""].join("\n");
  const url = URL.createObjectURL(new Blob([data], {type:"text/plain;charset=utf-8"}));
  const link = document.createElement("a");
  link.href = url;
  link.download = "sti2dos.py";
  document.body.append(link);
  link.click();
  link.remove();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
});
if (location.hostname === "127.0.0.1" && location.pathname.startsWith("/web/")) {
  byId("install").href = "/install";
}
