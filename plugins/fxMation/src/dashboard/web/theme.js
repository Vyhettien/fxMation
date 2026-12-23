// Light or Dark before the first paint (loaded in <head>, so the page never flashes the wrong theme).
// The user's pick is remembered as localStorage "fx-theme"; without one the system setting decides.
// app.js owns the toggle and keeps following the system while nothing is stored.
(function () {
  "use strict";
  let theme = null;
  try {
    const stored = localStorage.getItem("fx-theme");
    if (stored === "light" || stored === "dark") theme = stored;
  } catch (e) { /* storage blocked: follow the system */ }
  if (!theme) theme = window.matchMedia && matchMedia("(prefers-color-scheme: dark)").matches ? "dark" : "light";
  document.documentElement.dataset.theme = theme;
})();
