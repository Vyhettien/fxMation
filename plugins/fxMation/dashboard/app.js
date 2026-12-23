// fxMation control panel: the page served at / by fxMation-dashboard. Tabs: Control (the calculator
// with its live LCD and the tools), Library (captures, folders and external workspaces), AI (one
// Claude/Antigravity run at a time), Settings (config/fx-settings.json), and System (readiness checks).
// Toasts, busy buttons, the tab title while a job runs, the Ctrl+K
// palette, the activity log drawer and the collapsible sidebar come from kit.js (window.fxKit).
//
// Talks only to its own server: GET reads, every mutation sends X-FX-Request: 1 (the server also checks
// Origin). The session is an HttpOnly cookie the server set when the launch link was opened: the page
// never sees the token, never puts one in a URL, in storage or in a log.
// Data: window.FX_ASSETS (manifest.js: icon pictures and their LCD columns), window.FX_I18N (i18n.js).
(function () {
  "use strict";

  const $ = (id) => document.getElementById(id);
  const I18N = window.FX_I18N || { vi: {}, en: {} };
  // kit.js loads before this file; without it (an old dashboard/ copy) the page still works, quietly.
  const kit = window.fxKit || {
    setStrings() {}, toast() {}, withBusy: (b, fn) => fn(),
    notify: { ask() {}, start() {}, done() {}, setBase(title) { document.title = title; } },
    palette: { open() {}, close() {}, isOpen: () => false },
    log: { add() {}, clear() {}, toggle() {}, mount() {} },
    nav: { init() {}, set() {}, isCollapsed: () => false },
  };
  const LANGS = ["vi", "en"];
  const FACE_W = 644, FACE_H = 1250;  // the face the key rects (GET /api/keys) are measured on
  const LCD_W = 192, LCD_H = 63, VRAM_ROW = 32;  // dots, and VRAM bytes per row (row 0 = icons)
  // Byte offsets in VRAM row 0 holding the 20 status icons, bit 0 each: kIconOffsets in
  // src/mcp/fxMation/src/common/lcd.cpp (icon i = FX_ASSETS icon of kind i).
  const ICON_OFFSETS = [0x00, 0x01, 0x02, 0x03, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A,
    0x0B, 0x0C, 0x0D, 0x0F, 0x10, 0x11, 0x12, 0x13, 0x15, 0x16];
  const INK = [0x10, 0x15, 0x13];  // LCD ink: a little darker than the face's, for solid strokes

  // ==== Language ==================================================================================
  let lang = "vi";
  const storedLang = () => {
    try {
      const l = localStorage.getItem("fx-lang");
      return LANGS.includes(l) ? l : null;
    } catch (e) { return null; }
  };

  // The UI text for `key`, with {name} placeholders filled from `vars`.
  function t(key, vars) {
    let s = (I18N[lang] && I18N[lang][key]) ?? (I18N.en && I18N.en[key]) ?? key;
    if (vars) s = s.replace(/\{(\w+)\}/g, (m, k) => (k in vars ? String(vars[k]) : m));
    return s;
  }

  // Static texts: data-i18n (text), data-i18n-aria (aria-label), data-i18n-placeholder, data-i18n-title.
  function applyI18n(root) {
    for (const el of root.querySelectorAll("[data-i18n]")) el.textContent = t(el.dataset.i18n);
    for (const el of root.querySelectorAll("[data-i18n-aria]")) el.setAttribute("aria-label", t(el.dataset.i18nAria));
    for (const el of root.querySelectorAll("[data-i18n-placeholder]")) el.placeholder = t(el.dataset.i18nPlaceholder);
    for (const el of root.querySelectorAll("[data-i18n-title]")) el.title = t(el.dataset.i18nTitle);
  }

  // remember: the user picked it (header switch); otherwise it follows language.captions.
  function setLang(l, remember) {
    if (!LANGS.includes(l)) return;
    lang = l;
    if (remember) {
      try { localStorage.setItem("fx-lang", l); } catch (e) { /* storage blocked: not remembered */ }
    }
    document.documentElement.lang = l;
    applyI18n(document);
    kit.notify.setBase(t("app.title"));
    kit.setStrings(kitStrings());
    // One button: it shows the other language's code and says both in its name.
    const other = l === "vi" ? "en" : "vi";
    $("lang-code").textContent = other.toUpperCase();
    $("btn-lang").setAttribute("aria-label", t("lang.switch"));
    $("btn-lang").title = t("lang.switch");
    renderTheme();
    renderFatal();
    renderLcdStatus();
    renderStatus();
    renderLive();
    renderQueueInfo();
    RECORDERS.forEach(renderRecorder);
    if ($("kl-strip").dataset.ready) { klRender(); if (kl.saved) klLoadSaved(); }
    if (lib.loaded) { renderSaveFolderSelect(); renderLibrary(); }
    if (settingsState.payload) renderSettings();
    renderAgents();
    renderHistory();
    renderResume();
    renderSystem();
  }

  // The kit's own texts (palette, log drawer, sidebar button, tab title while a job runs).
  function kitStrings() {
    const out = {};
    for (const k of ["paletteTitle", "palettePlaceholder", "paletteEmpty", "logTitle", "logEmpty", "logClear",
      "logToggle", "navCollapse", "navExpand", "notifyRunning", "notifyDone", "notifyFailed", "notifyCancelled"]) out[k] = t("kit." + k);
    return out;
  }

  // ==== Theme =====================================================================================
  // theme.js set data-theme before the first paint; here the toggle, and the system setting is
  // followed for as long as the user has not picked one (localStorage "fx-theme").
  const THEMES = ["light", "dark"];
  const darkQuery = window.matchMedia ? matchMedia("(prefers-color-scheme: dark)") : null;
  const storedTheme = () => {
    try {
      const v = localStorage.getItem("fx-theme");
      return THEMES.includes(v) ? v : null;
    } catch (e) { return null; }
  };
  const currentTheme = () => (document.documentElement.dataset.theme === "dark" ? "dark" : "light");

  function setTheme(theme, remember) {
    if (!THEMES.includes(theme)) return;
    document.documentElement.dataset.theme = theme;
    if (remember) {
      try { localStorage.setItem("fx-theme", theme); } catch (e) { /* storage blocked: not remembered */ }
    }
    renderTheme();
  }

  function renderTheme() {
    const dark = currentTheme() === "dark";
    const b = $("btn-theme");
    const label = t(dark ? "theme.toLight" : "theme.toDark");
    b.setAttribute("aria-label", label);
    b.title = label;
    $("theme-icon").innerHTML = window.fxIcon ? window.fxIcon(dark ? "sun" : "moon", 16) : "";
  }

  function followSystemTheme() {
    if (!darkQuery) return;
    const onChange = () => { if (!storedTheme()) setTheme(darkQuery.matches ? "dark" : "light", false); };
    if (darkQuery.addEventListener) darkQuery.addEventListener("change", onChange);
  }

  // ==== Small helpers =============================================================================
  const el = (tag, cls, text) => {
    const e = document.createElement(tag);
    if (cls) e.className = cls;
    if (text !== undefined) e.textContent = text;
    return e;
  };
  const pct = (v, of) => (v / of * 100).toFixed(4) + "%";
  const locale = () => (lang === "vi" ? "vi-VN" : "en-GB");
  const fmtDate = (ms) => new Date(ms).toLocaleString(locale());
  function fmtBytes(n) {
    if (n < 1024) return n + " B";
    if (n < 1024 * 1024) return (n / 1024).toFixed(n < 10240 ? 1 : 0) + " KB";
    return (n / 1024 / 1024).toFixed(1) + " MB";
  }
  const fmtClock = (s) => String(Math.floor(s / 60)).padStart(2, "0") + ":" + String(Math.floor(s % 60)).padStart(2, "0");
  const foldSearch = (str) => String(str || "").toLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g, "").replace(/\u0111/g, "d");

  function showMsg(id, text, kind) {
    const m = $(id);
    m.textContent = text;
    m.classList.toggle("ok", kind === "ok");
    m.hidden = !text;
  }
  const hideMsg = (id) => showMsg(id, "");
  const announce = (text) => { $("announce").textContent = text; };

  // A finished action: a toast (read out by screen readers) and a line in the activity log (logText,
  // when it should say more or less than the toast).
  function reportOk(text, logText, kind) {
    kit.toast(text, kind || "ok");
    kit.log.add(logText || text, kind || "ok");
  }
  // A failed action: its message line next to the control (msgId, optional), a toast and the log.
  function reportError(msgId, text) {
    if (msgId) showMsg(msgId, text);
    kit.toast(text, "bad");
    kit.log.add(t("log.error", { error: text }), "bad");
  }

  // A button's disabled state from the page's state, except while kit.withBusy holds it: withBusy puts
  // its own state back at the end, and the caller renders again after that.
  function setDisabled(b, disabled) {
    if (b && !b.classList.contains("fx-busy")) b.disabled = disabled;
  }

  const baseName = (path) => String(path || "").split(/[\\/]/).pop();
  const fileList = (paths) => (paths && paths.length ? paths.map(baseName).join(", ") : t("log.noFiles"));

  // "12 s", "3 min 05 s", "1 h 02 min".
  function fmtDuration(ms) {
    const s = Math.max(0, Math.round(ms / 1000));
    if (s < 60) return t("dur.s", { s });
    if (s < 3600) return t("dur.ms", { m: Math.floor(s / 60), s: String(s % 60).padStart(2, "0") });
    return t("dur.hm", { h: Math.floor(s / 3600), m: String(Math.floor((s % 3600) / 60)).padStart(2, "0") });
  }

  // Text to the clipboard: the async API, else the older copy command (the async one can be refused).
  async function copyText(text) {
    try {
      await navigator.clipboard.writeText(text);
      return true;
    } catch (e) {
      const ta = el("textarea");
      ta.value = text;
      ta.setAttribute("readonly", "");
      ta.style.position = "fixed";
      ta.style.opacity = "0";
      document.body.appendChild(ta);
      ta.select();
      let ok = false;
      try { ok = document.execCommand("copy"); } catch (e2) { ok = false; }
      ta.remove();
      return ok;
    }
  }

  // The text items of an MCP tool result, joined.
  const toolText = (r) => ((r && r.content) || []).filter((c) => c.type === "text").map((c) => c.text).join("\n");

  // ==== Server calls ==============================================================================
  class ApiError extends Error {
    constructor(status, message) {
      super(message);
      this.status = status;
    }
  }

  // "session" (401: open the dashboard again), "stopped" (Stop server), "offline" (no answer; retried).
  let fatal = null;

  function setFatal(kind) {
    if (fatal === "session" || fatal === "stopped") return;  // final
    fatal = kind;
    if (kind !== "offline") {
      document.body.classList.add("dead");
      closeLcdStream();
      closeAiStream();
    }
    renderFatal();
    renderStatus();
  }

  function clearOffline() {
    if (fatal !== "offline") return;
    fatal = null;
    renderFatal();
    renderStatus();
  }

  function renderFatal() {
    const b = $("fatal");
    b.hidden = !fatal;
    b.textContent = fatal ? t("fatal." + fatal) : "";
  }

  // fetch with the mutation marker; throws ApiError with the server's message.
  async function api(method, path, body) {
    if (fatal === "session" || fatal === "stopped") throw new ApiError(0, t("fatal." + fatal));
    const init = { method, headers: {}, credentials: "same-origin", cache: "no-store" };
    if (method !== "GET") init.headers["X-FX-Request"] = "1";
    if (body !== undefined) {
      init.headers["Content-Type"] = "application/json";
      init.body = JSON.stringify(body);
    }
    let r;
    try {
      r = await fetch(path, init);
    } catch (e) {
      setFatal("offline");
      throw new ApiError(0, t("err.network"));
    }
    clearOffline();
    if (r.status === 401) {
      setFatal("session");
      throw new ApiError(401, t("fatal.session"));
    }
    let data = null;
    try { data = await r.json(); } catch (e) { /* not JSON */ }
    if (!r.ok) throw new ApiError(r.status, (data && data.error) || "HTTP " + r.status);
    return data;
  }

  // Calls that touch the calculator go out one at a time, in the order they were asked for: a key
  // press never overtakes an earlier one, and a recording stop comes after the presses before it.
  // A press that fails (isError or a refused request) drops the presses still waiting, before the
  // next job is sent: they were planned on a screen that did not come. Other jobs (snapshot, reset,
  // recording) still run, in order.
  const toolQueue = [];
  let toolBusy = false;

  function enqueueTool(name, args, isPress) {
    return new Promise((resolve, reject) => {
      toolQueue.push({ name, args, isPress: !!isPress, resolve, reject });
      renderQueueInfo();
      pumpTools();
    });
  }

  async function pumpTools() {
    if (toolBusy) return;
    const job = toolQueue.shift();
    if (!job) { renderQueueInfo(); return; }
    toolBusy = true;
    renderQueueInfo();
    try {
      const r = await api("POST", "/api/tool", { name: job.name, args: job.args });
      // Synchronously, before `finally` sends the next job (resolve only queues the caller's reaction).
      if (job.isPress && r && r.isError) dropQueuedPresses();
      job.resolve(r);
    } catch (e) {
      if (job.isPress) dropQueuedPresses();
      job.reject(e);
    } finally {
      toolBusy = false;
      pumpTools();
    }
  }

  // Removes every press still waiting (each resolves as {skipped: true}); other jobs stay queued.
  function dropQueuedPresses() {
    for (let i = toolQueue.length - 1; i >= 0; i--) {
      if (!toolQueue[i].isPress) continue;
      toolQueue[i].resolve({ skipped: true });
      toolQueue.splice(i, 1);
    }
    renderQueueInfo();
  }

  function renderQueueInfo() {
    const waiting = toolQueue.filter((j) => j.isPress).length;
    $("queue-info").textContent = toolBusy || waiting ? t("control.sending", { n: waiting }) : "";
  }

  // ==== Status (header + Control) =================================================================
  let status = null;

  // Sets a sidebar LCD line's flag (ok / warn / bad / plain, on data-kind) and text (in `textId`, or the
  // element itself), with a longer text as its tooltip.
  function setPill(id, kind, text, title, textId) {
    const p = $(id);
    p.dataset.kind = kind;
    $(textId || id).textContent = text;
    p.title = title || text;
  }

  function renderStatus() {
    const s = status;
    let state = "wait", short = "connecting", long = "status.connecting";
    if (fatal) { state = "off"; short = "noServer"; long = "status.noServer"; }
    else if (s && s.connected) { state = "ok"; short = "connected"; long = "status.connected"; }
    else if (s) { state = "down"; short = "disconnected"; long = "status.disconnected"; }
    setPill("hdr-status", { ok: "ok", down: "bad", off: "bad", wait: "plain" }[state], t("status.short." + short), t(long),
      "hdr-status-text");

    const busy = !!(s && s.owner_busy && !fatal);
    const owner = busy ? s.owner || "AI" : "";
    // Neutral until the first status arrives (and once the server is gone): "Free" only from real data.
    const known = !!s && !fatal;
    setPill("hdr-busy", busy ? "warn" : known ? "ok" : "plain", busy ? t("side.busy") : known ? t("side.free") : "—",
      busy ? t("status.ownerBusy", { owner }) : "", "hdr-busy-text");
    $("device").classList.toggle("busy", busy);
    $("device").dataset.busyLabel = t("side.busy");
    // While the AI holds the calculator every way of pressing keys here is locked (pressKeys refuses).
    $("seq-form").querySelector("button[type=submit]").disabled = busy;
    for (const r of RECORDERS) if ($(r.id + "-gen")) renderRecorder(r);


    // Two rows: connected (with the PID), and the app window shown or hidden, switched right there.
    const connected = !!(s && s.connected);
    const rows = [];
    const yes = (b) => t(b ? "common.yes" : "common.no");
    rows.push([t("status.fConnected"), !s ? "…" : connected ? yes(true) + " (PID " + s.pid + ")" : yes(false)]);
    if (connected) rows.push([t("status.fApp"), windowHidden() ? "hidden" : "shown"]);
    else if (s && s.detail) rows.push([t("status.fDetail"), s.detail]);
    // Status events come every 2 s: the list is rebuilt only when a value changed.
    const facts = $("status-facts");
    const key = JSON.stringify(rows) + lang + appSwitching;
    if (facts.dataset.key !== key) {
      facts.dataset.key = key;
      facts.replaceChildren(...rows.flatMap(([k, v]) => {
        if (k !== t("status.fApp")) return [el("dt", "", k), el("dd", "", v)];
        const seg = el("dd", "app-seg");
        seg.setAttribute("role", "group");
        seg.setAttribute("aria-label", t("status.fApp"));
        for (const [act, label] of [["show", "status.appShow"], ["hide", "status.appHide"]]) {
          const b = el("button", "chip", t(label));
          b.type = "button";
          b.dataset.app = act;
          b.disabled = appSwitching;
          b.setAttribute("aria-pressed", String((v === "hidden") === (act === "hide")));
          seg.appendChild(b);
        }
        return [el("dt", "", k), seg];
      }));
    }

    $("btn-launch").hidden = connected || !s;
    setDisabled($("btn-reset"), !connected || busy);
  }

  // The App row's Show / Hide buttons (fx_headless); the row is rebuilt from the status afterwards.
  let appSwitching = false;
  async function switchApp(action) {
    if (appSwitching || (action === "hide") === windowHidden()) return;
    appSwitching = true;
    renderStatus();
    try {
      const r = await enqueueTool("fx_headless", { action });
      if (r && r.isError) reportError("control-msg", toolText(r) || t("err.tool"));
      else kit.log.add(t("log.app", { state: t(action === "hide" ? "status.appHide" : "status.appShow") }), "info");
    } catch (e) {
      reportError("control-msg", e.message);
    } finally {
      appSwitching = false;
      await refreshStatus();
      renderStatus();
    }
  }

  // True while another process (the AI through fxMation-mcp) holds the calculator.
  const aiBusy = () => !!(status && status.owner_busy && !fatal);

  // An LCD readout: its value, the line under it, and its flag's tone ("" or ok = plain ink,
  // warn = SHIFT yellow for busy, bad = ALPHA pink for recording or disconnected).
  function setKpi(id, value, sub, tone) {
    const el = $(id);
    if (el.textContent !== value && el.textContent !== "\u2026") {
      // Restart the LCD redraw flicker (app.css .refresh); skipped for the first value after "…".
      el.classList.remove("refresh");
      void el.offsetWidth;
      el.classList.add("refresh");
    }
    el.textContent = value;
    el.title = value;
    const subEl = $(id + "-sub");
    if (subEl) { subEl.textContent = sub; subEl.title = sub; }
    const icon = $(id + "-icon");
    if (icon && tone !== undefined) icon.className = "readout-flag" + (tone ? " " + tone : "");
  }

  // Off screen (hidden or not); a closed Emulator has no window to show. The shared headless flag is
  // not used: it can stay set after the window came back, and then one Hide click must still hide.
  const windowHidden = () => !!(status && status.connected && status.window && !status.window.on_screen);

  async function refreshStatus() {
    try {
      status = await api("GET", "/api/status");
      if (!status.connected) clearLcd();
      renderStatus();
    } catch (e) { /* the banner or the next status event says it */ }
  }

  // ==== LCD (Control and the AI tab's mini screen) ================================================
  const ICONS = ((window.FX_ASSETS || { assets: [] }).assets || [])
    .filter((a) => a.section === "icons")
    .sort((a, b) => Number(a.kind) - Number(b.kind));

  // Icon pictures (SVG, sharp at any size) at their LCD columns, as percentages of the 192-dot row.
  function makeIconStrip(box) {
    box.textContent = "";
    return ICONS.map((a) => {
      const img = el("img");
      img.src = a.svg || (a.scales ? a.scales[1].png : a.png);
      img.alt = "";
      img.style.left = pct(Math.max(0, a.col), LCD_W);
      img.style.width = pct(a.w, LCD_W);
      box.appendChild(img);
      return img;
    });
  }

  const lcdViews = [];

  // The status column left of the calculator, so the calculator's state reads at a glance (the LCD's own
  // icons are only 10 dots tall). On top, the Setting box: all 12 SETUP items, read from the
  // calculator's memory (the "setup" bytes of each LCD event, engine.cpp kSetupAddr), plus the icons
  // that make a key do something else (a pending SHIFT/ALPHA/STO, an open menu, memory M, complex).
  // A SETUP item that differs from setup.* in fx-settings.json (else from the defaults) is marked.
  // Below: the other lit icons (Math, scroll arrows...), drawn large with their meaning. Redrawn only
  // when something shown changes. No argument: redraw the last state (language switch, settings loaded).
  const STATE_FLAGS = [0, 1, 3, 14, 2, 11, 12];   // SHIFT ALPHA STO menu(◀) M i ∠
  const IN_CORNER = new Set([5, 6, 7, 8, 9, 10].concat(STATE_FLAGS));  // D R G FIX SCI E: SETUP lines
  const SETUP_DEFAULTS = {
    input_output: "MathI/MathO", angle_unit: "Degree", number_format: "Norm 1", engineer_symbol: "Off",
    fraction_result: "d/c", complex: "a+bi", statistics_frequency: "Off", equation_complex_roots: "On",
    table: "f(x),g(x)", recurring_decimal: "On", decimal_mark: "Dot", digit_separator: "Off",
  };
  // The 17 bytes from 0xD11A (engine.cpp) as setup.* values, in SETUP menu order.
  function decodeSetup(b) {
    if (!b || b.length < 0x11) return null;
    const on = (v) => (v ? "On" : "Off");
    const fmt = b[0] === 8 ? "Fix " + b[1] : b[0] === 9 ? "Sci " + b[1] : b[0] === 4 ? "Norm 2" : "Norm 1";
    return [
      ["input_output", (b[4] ? "MathI" : "LineI") + "/" + (b[10] ? "DecimalO" : b[4] ? "MathO" : "LineO")],
      ["angle_unit", b[3] === 5 ? "Radian" : b[3] === 6 ? "Gradian" : "Degree"],
      ["number_format", fmt],
      ["engineer_symbol", on(b[13])],
      ["fraction_result", b[5] ? "ab/c" : "d/c"],
      ["complex", b[6] ? "a+bi" : "r\u2220\u03b8"],
      ["statistics_frequency", on(b[7])],
      ["equation_complex_roots", on(b[16])],
      ["table", b[12] ? "f(x),g(x)" : "f(x)"],
      ["recurring_decimal", on(b[8])],
      ["decimal_mark", b[2] ? "Dot" : "Comma"],
      ["digit_separator", on(b[14])],
    ];
  }
  // A value in words: On/Off, Degree... and Dot/Comma are translated, the rest is shown as on the calculator.
  function setupWord(v) {
    const k = "setupval." + v;
    return k in I18N[lang] ? t(k) : v;
  }
  // Calculator memory variables in RECALL order (10-byte slots from 0xD31A in engine.cpp).
  const VAR_SLOTS = [
    ["A", 20], ["B", 30], ["C", 40], ["D", 50], ["E", 60],
    ["F", 70], ["M", 0], ["x", 80], ["y", 90], ["z", 110],
  ];
  const SUP_DIGITS = "⁰¹²³⁴⁵⁶⁷⁸⁹";
  function toSuperscript(n) {
    return (n < 0 ? "⁻" : "") + String(Math.abs(n)).replace(/[0-9]/g, (d) => SUP_DIGITS[Number(d)]);
  }
  function bcd2(byte) {
    const hi = (byte >> 4) & 0x0F, lo = byte & 0x0F;
    return (hi <= 9 && lo <= 9) ? hi * 10 + lo : -1;
  }
  function roundMantissa(digits, keep) {
    const out = digits.slice(0, keep);
    let carry = digits[keep] >= 5 ? 1 : 0;
    for (let i = keep - 1; i >= 0 && carry; i--) {
      const v = out[i] + carry;
      out[i] = v % 10;
      carry = v >= 10 ? 1 : 0;
    }
    let expDelta = 0;
    if (carry) {
      out.unshift(1);
      out.pop();
      expDelta = 1;
    }
    return { digits: out, expDelta };
  }
  function formatDecimalValue(neg, digits, exp, decMark) {
    const sign = neg ? "−" : "";
    let last = digits.length - 1;
    while (last > 0 && digits[last] === 0) last--;
    const sig = digits.slice(0, last + 1).join("");
    if (exp >= -2 && exp <= 9) {
      if (exp >= 0) {
        if (exp + 1 >= sig.length) return sign + sig + "0".repeat(exp + 1 - sig.length);
        return sign + sig.slice(0, exp + 1) + decMark + sig.slice(exp + 1);
      }
      return sign + "0" + decMark + "0".repeat(-exp - 1) + sig;
    }
    const lead = sig.length > 1 ? sig[0] + decMark + sig.slice(1) : sig;
    return sign + lead + "×10" + toSuperscript(exp);
  }
  function decodeVarSlot(b, off, setupMap) {
    if (!b || off + 10 > b.length) return null;
    let allZero = true;
    for (let i = 0; i < 10; i++) if (b[off + i] !== 0) { allZero = false; break; }
    if (allZero) return null;
    const tag = b[off] & 0xF0;
    const decMark = setupMap.decimal_mark === "Comma" ? "," : ".";

    // 1. Standard 15-digit BCD floating point (tag 0x00)
    if (tag === 0x00) {
      const digits = [b[off] & 0x0F];
      for (let i = 1; i <= 7; i++) digits.push((b[off + i] >> 4) & 0x0F, b[off + i] & 0x0F);
      if (digits.some((d) => d > 9) || digits.every((d) => d === 0)) return null;
      const rawExp = bcd2(b[off + 8]);
      if (rawExp < 0) return null;
      const flags = b[off + 9];
      const neg = flags >= 5;
      const exp = (neg ? flags === 6 : flags === 1) ? rawExp : rawExp - 100;
      const rounded = roundMantissa(digits, 10);
      const text = formatDecimalValue(neg, rounded.digits, exp + rounded.expDelta, decMark);
      const full = formatDecimalValue(neg, digits, exp, decMark);
      return { text, full };
    }

    // 2. Symbolic fraction (tag 0x20): nibbles separated by 0xA (num/den or whole/num/den)
    if (tag === 0x20) {
      const len = bcd2(b[off + 8]);
      if (len <= 0 || len > 15) return null;
      const nibbles = [b[off] & 0x0F];
      for (let i = 1; i <= 7 && nibbles.length < len; i++) {
        nibbles.push((b[off + i] >> 4) & 0x0F);
        if (nibbles.length < len) nibbles.push(b[off + i] & 0x0F);
      }
      const parts = [""];
      for (const n of nibbles) {
        if (n === 0x0A) parts.push("");
        else if (n <= 9) parts[parts.length - 1] += String(n);
        else return null;
      }
      const sign = b[off + 9] >= 5 ? "−" : "";
      if (parts.length === 2 && parts[0] && parts[1]) {
        const num = BigInt(parts[0]), den = BigInt(parts[1]);
        if (num === 0n) return null;
        const text = sign + num + "/" + den;
        return { text, full: text };
      }
      if (parts.length === 3 && parts[0] && parts[1] && parts[2]) {
        const whole = BigInt(parts[0]), num = BigInt(parts[1]), den = BigInt(parts[2]);
        if (whole === 0n && num === 0n) return null;
        const text = setupMap.fraction_result === "ab/c"
          ? sign + whole + " " + num + "/" + den
          : sign + (whole * den + num) + "/" + den;
        return { text, full: text };
      }
      return null;
    }

    // 3. Symbolic surd/radical (tag 0x80): up to 2 terms (term1 in b[1..3], sign b[9]; term2 in b[4..7], sign b[8])
    if (tag === 0x80) {
      const fmtTerm = (rad, num, den) => {
        if (rad <= 0 || num <= 0 || den <= 0) return "";
        if (rad === 1) return String(num);
        return (num === 1 ? "" : String(num)) + "√" + rad;
      };
      const terms = [];
      if (b[off + 9] !== 0) {
        const rad1 = bcd2(b[off + 1]), num1 = bcd2(b[off + 2]), den1 = bcd2(b[off + 3]);
        const body = fmtTerm(rad1, num1, den1);
        if (body) terms.push({ neg: b[off + 9] >= 5, body, den: den1 });
      }
      if (b[off + 8] !== 0) {
        const rHi = bcd2(b[off + 4]), rLo = bcd2(b[off + 5]);
        const rad2 = (rHi >= 0 && rLo >= 0) ? rHi * 100 + rLo : -1;
        const num2 = bcd2(b[off + 6]), den2 = bcd2(b[off + 7]);
        const body = fmtTerm(rad2, num2, den2);
        if (body) terms.push({ neg: b[off + 8] >= 5, body, den: den2 });
      }
      if (!terms.length) return null;
      let text = "";
      if (terms.length === 1) {
        const tm = terms[0];
        text = (tm.neg ? "−" : "") + tm.body + (tm.den > 1 ? "/" + tm.den : "");
      } else if (terms[0].den === terms[1].den) {
        const d = terms[0].den;
        const inner = (terms[0].neg ? "−" : "") + terms[0].body + (terms[1].neg ? "−" : "+") + terms[1].body;
        text = d > 1 ? "(" + inner + ")/" + d : inner;
      } else {
        text = terms.map((tm, i) => (tm.neg ? "−" : (i ? "+" : "")) + tm.body + (tm.den > 1 ? "/" + tm.den : "")).join("");
      }
      return { text, full: text };
    }
    return null;
  }
  function decodeVars(b, setupItems) {
    if (!b || b.length < 0x78) return [];
    const setupMap = {};
    if (setupItems) for (const [k, v] of setupItems) setupMap[k] = v;
    const out = [];
    for (const [name, off] of VAR_SLOTS) {
      const val = decodeVarSlot(b, off, setupMap);
      if (val) out.push([name, val.text, val.full]);
    }
    return out;
  }

  let statusLit = [], statusSetup = null, statusVars = null, statusKey = "";
  function renderLcdStatus(lit, setup, vars) {
    if (lit) statusLit = lit;
    if (setup !== undefined) statusSetup = setup;
    if (vars !== undefined) statusVars = vars;
    const box = $("lcd-status");
    const cfg = (settingsState.payload && settingsState.payload.settings && settingsState.payload.settings.setup) || {};
    const items = decodeSetup(statusSetup);
    const varLines = decodeVars(statusVars, items);
    const key = lang + "|" + statusLit.join(",") + "|" + JSON.stringify(items) + "|" + JSON.stringify(varLines) + "|" + JSON.stringify(cfg);
    if (!box || key === statusKey) return;
    statusKey = key;
    box.textContent = "";
    const lines = [];  // [label, value, differs]
    if (items) {
      for (const [name, value] of items) {
        const want = typeof cfg[name] === "string" ? cfg[name] : SETUP_DEFAULTS[name];
        lines.push([t("setup." + name), setupWord(value), value !== want]);
      }
    }
    for (const i of STATE_FLAGS) if (statusLit.includes(i)) lines.push(["", t("state.flag." + i), true]);
    if (lines.length) {
      const corner = el("div", "lcd-status-corner" + (lines.some((l) => l[2]) ? " watch" : ""));
      corner.appendChild(el("div", "lcd-status-title", t("state.title")));
      for (const [label, value, warn] of lines) {
        const row = el("div", "lcd-status-line" + (warn ? " warn" : "") + (label ? "" : " flag"));
        if (label) row.appendChild(el("span", "lcd-status-key", label));
        row.appendChild(el("span", "lcd-status-val", value));
        if (warn && label) row.title = t("setup.differs");
        corner.appendChild(row);
      }
      box.appendChild(corner);
    }
    if (varLines.length) {
      const vBox = el("div", "lcd-status-corner lcd-vars");
      vBox.appendChild(el("div", "lcd-status-title", t("state.vars")));
      for (const [name, value, full] of varLines) {
        const row = el("div", "lcd-status-line");
        row.appendChild(el("span", "lcd-status-key", name));
        row.appendChild(el("span", "lcd-status-val", value));
        if (full && full !== value) row.title = name + " = " + full;
        vBox.appendChild(row);
      }
      box.appendChild(vBox);
    }
    const icons = el("div", "lcd-status-icons");
    for (const i of statusLit) {
      if (IN_CORNER.has(i)) continue;
      const chip = el("span", "lcd-status-chip");
      const a = ICONS[i];
      if (a) {
        const img = el("img");
        img.src = a.svg || a.png;
        img.alt = "";
        chip.appendChild(img);
      }
      chip.appendChild(el("span", "", t("lcdicon." + i)));
      icons.appendChild(chip);
    }
    if (icons.childElementCount) box.appendChild(icons);
    else if (!lines.length && !varLines.length) box.appendChild(el("span", "lcd-status-none", t("lcdicon.none")));
  }

  function decodeBase64(text) {
    const bin = atob(text);
    const out = new Uint8Array(bin.length);
    for (let i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
    return out;
  }

  // Row 0 bit 0 at ICON_OFFSETS = icons; rows 1-63 = dots, bit 7 leftmost (lcd.cpp decode_vram).
  // setup: the SETUP bytes of the same event (null: not sent).
  // The last frame, so a view can be drawn again when its size changes.
  let lastVram = null;

  // The calculator size: "fit" (as tall as the window, the CSS default) or a percent of the face's own
  // 644 px width, from 40% to 120%: typed in the box, or − / + in steps of 5%. Remembered in
  // localStorage "fx-device-size".
  const SIZE_MIN = 40, SIZE_MAX = 120, SIZE_STEP = 5;
  let deviceSize = "fit";

  function applyDeviceSize() {
    const root = document.documentElement.style;
    if (deviceSize === "fit") root.removeProperty("--device-w");
    else root.setProperty("--device-w", (FACE_W * deviceSize) / 100 + "px");
    try { localStorage.setItem("fx-device-size", String(deviceSize)); } catch (e) { /* not remembered */ }
    renderDeviceSize();
  }

  // The box shows the width the calculator has now (in Fit mode, what the window gives it); it is not
  // rewritten while the user is typing in it.
  function renderDeviceSize() {
    const now = Math.round(($("lcd-dots").closest(".device").clientWidth / FACE_W) * 100);
    const input = $("size-input");
    if (document.activeElement !== input) input.value = String(deviceSize === "fit" ? now : deviceSize);
    $("size-fit").setAttribute("aria-pressed", String(deviceSize === "fit"));
    $("size-down").disabled = deviceSize !== "fit" && deviceSize <= SIZE_MIN;
    $("size-up").disabled = deviceSize !== "fit" && deviceSize >= SIZE_MAX;
  }

  function stepDeviceSize(dir) {
    const now = deviceSize === "fit"
      ? Math.round(($("lcd-dots").closest(".device").clientWidth / FACE_W) * 100 / SIZE_STEP) * SIZE_STEP
      : deviceSize;
    deviceSize = Math.min(SIZE_MAX, Math.max(SIZE_MIN, now + dir * SIZE_STEP));
    applyDeviceSize();
  }

  // "Follow the page scroll" (remembered): the calculator column is sticky. Its top is set so a column
  // taller than the window sticks by its bottom edge instead of hiding the lower keys.
  const FOLLOW_GAP = 16;
  // The activity log drawer (kit.js) covers the bottom of the window: the column sticks above it.
  function updateStickTop() {
    const col = document.querySelector(".device-col");
    if (!col) return;
    const h = col.getBoundingClientRect().height;
    const drawer = document.querySelector(".fx-log");
    const logH = drawer ? drawer.getBoundingClientRect().height : 0;
    const top = Math.min(FOLLOW_GAP, window.innerHeight - logH - h - FOLLOW_GAP);
    col.style.setProperty("--stick-top", Math.round(top) + "px");
  }

  function initFollowScroll() {
    const box = $("follow-scroll");
    const col = document.querySelector(".device-col");
    let on = true;
    try { on = localStorage.getItem("fx-follow-scroll") !== "0"; } catch (e) { /* storage blocked: default on */ }
    box.checked = on;
    const apply = () => {
      col.classList.toggle("follow", box.checked);
      updateStickTop();
    };
    box.addEventListener("change", () => {
      try { localStorage.setItem("fx-follow-scroll", box.checked ? "1" : "0"); } catch (e) { /* not remembered */ }
      apply();
    });
    const sticky = new ResizeObserver(updateStickTop);
    sticky.observe(col);
    // The drawer opening, closing or changing height moves the column's lowest allowed edge.
    const drawer = document.querySelector(".fx-log");
    if (drawer) sticky.observe(drawer);
    window.addEventListener("resize", updateStickTop);
    apply();
  }

  function initDeviceSize() {
    try {
      const v = localStorage.getItem("fx-device-size");
      const n = Number(v);
      if (v && v !== "fit" && n >= SIZE_MIN && n <= SIZE_MAX) deviceSize = n;
    } catch (e) { /* storage blocked: Fit */ }
    $("size-down").addEventListener("click", () => stepDeviceSize(-1));
    $("size-up").addEventListener("click", () => stepDeviceSize(1));
    $("size-fit").addEventListener("click", () => { deviceSize = "fit"; applyDeviceSize(); });
    // A typed percent applies on Enter or when the box loses focus; outside 40-120 it is clamped,
    // and anything that is not a number puts the current size back.
    const input = $("size-input");
    const commit = () => {
      const n = Math.round(Number(input.value));
      if (input.value.trim() !== "" && Number.isFinite(n)) deviceSize = Math.min(SIZE_MAX, Math.max(SIZE_MIN, n));
      input.blur();
      applyDeviceSize();
    };
    input.addEventListener("change", commit);
    input.addEventListener("keydown", (e) => {
      if (e.key === "Enter") { e.preventDefault(); commit(); }
      else if (e.key === "Escape") { input.blur(); renderDeviceSize(); }
    });
    applyDeviceSize();
  }

  // One LCD view drawn at the screen's own resolution: the canvas has one pixel per device pixel and
  // every dot is a rectangle snapped to whole device pixels, so the digits stay sharp at any size
  // (a 192 x 63 bitmap stretched by CSS lands dots on fractional pixels and blurs or jags them).
  // When a dot is at least 3 device pixels wide, a thin gap between dots gives the LCD dot grid.
  // A canvas placed in percent of the face lands on a fraction of a screen pixel and the browser then
  // resamples it (soft, uneven dots). This moves and scales it a little (at most half a pixel) so each
  // canvas pixel is exactly one screen pixel, and returns that size in screen pixels.
  const lcdSnap = new WeakMap();
  function snapCanvas(canvas) {
    const dpr = window.devicePixelRatio || 1;
    canvas.style.transform = "";
    const r = canvas.getBoundingClientRect();
    if (!r.width || !r.height) return { w: LCD_W, h: LCD_H };
    const L = Math.round(r.left * dpr), T = Math.round(r.top * dpr);
    const w = Math.max(LCD_W, Math.round(r.right * dpr) - L), h = Math.max(LCD_H, Math.round(r.bottom * dpr) - T);
    const dx = L / dpr - r.left, dy = T / dpr - r.top, sx = w / dpr / r.width, sy = h / dpr / r.height;
    canvas.style.transformOrigin = "0 0";
    canvas.style.transform = "translate(" + dx + "px," + dy + "px) scale(" + sx + "," + sy + ")";
    const size = { w, h };
    lcdSnap.set(canvas, size);
    return size;
  }

  // The dots are drawn the way the Emulator's own window looks: solid strokes with softened steps. The
  // 192 x 63 dots are enlarged once with the Scale2x rule (rounds the staircases a little, keeps single
  // dots and straight edges), then the picture is scaled down onto the canvas with smoothing, which
  // anti-aliases the edges. Drawing it twice darkens the
  // half-covered edge pixels so thin strokes do not look faint.
  function scale2x(src, W, H) {
    const W2 = W * 2, dst = new Uint8Array(W2 * H * 2);
    for (let y = 0; y < H; y++) {
      for (let x = 0; x < W; x++) {
        const i = y * W + x, p = src[i];
        const a = y > 0 ? src[i - W] : 0, b = x < W - 1 ? src[i + 1] : 0;
        const c = x > 0 ? src[i - 1] : 0, d = y < H - 1 ? src[i + W] : 0;
        const o = 2 * y * W2 + 2 * x;
        dst[o] = c === a && c !== d && a !== b ? a : p;
        dst[o + 1] = a === b && a !== c && b !== d ? b : p;
        dst[o + W2] = d === c && d !== b && c !== a ? c : p;
        dst[o + W2 + 1] = b === d && b !== a && d !== c ? d : p;
      }
    }
    return dst;
  }

  const lcdHiRes = document.createElement("canvas");
  function paintLcdView(canvas, vram) {
    const { w, h } = snapCanvas(canvas);
    if (canvas.width !== w || canvas.height !== h) { canvas.width = w; canvas.height = h; }
    const g = canvas.getContext("2d");
    g.clearRect(0, 0, w, h);
    if (!vram) return;
    let bits = new Uint8Array(LCD_W * LCD_H);
    for (let y = 0; y < LCD_H; y++)
      for (let x = 0; x < LCD_W; x++) bits[y * LCD_W + x] = (vram[(y + 1) * VRAM_ROW + (x >> 3)] >> (7 - (x & 7))) & 1;
    // One Scale2x pass only (more rounds the letters off until they look airbrushed), then plain
    // pixel enlargement so the picture is still about twice the canvas before it is scaled down.
    bits = scale2x(bits, LCD_W, LCD_H);
    let W = LCD_W * 2, H = LCD_H * 2;
    const grow = Math.max(1, Math.ceil((2 * w) / W));
    if (grow > 1) {
      const big = new Uint8Array(W * grow * H * grow), BW = W * grow;
      for (let y = 0; y < H * grow; y++) {
        const srow = ((y / grow) | 0) * W, drow = y * BW;
        for (let x = 0; x < BW; x++) big[drow + x] = bits[srow + ((x / grow) | 0)];
      }
      bits = big; W *= grow; H *= grow;
    }
    if (lcdHiRes.width !== W || lcdHiRes.height !== H) { lcdHiRes.width = W; lcdHiRes.height = H; }
    const hg = lcdHiRes.getContext("2d");
    const img = hg.createImageData(W, H);
    const px = new Uint32Array(img.data.buffer);
    const ink = (255 << 24) | (INK[2] << 16) | (INK[1] << 8) | INK[0];  // RGBA bytes, little-endian
    for (let i = 0; i < bits.length; i++) if (bits[i]) px[i] = ink;
    hg.putImageData(img, 0, 0);
    g.imageSmoothingEnabled = true;
    g.imageSmoothingQuality = "high";
    g.drawImage(lcdHiRes, 0, 0, w, h);
    g.drawImage(lcdHiRes, 0, 0, w, h);
  }

  function drawLcd(vram, setup, vars) {
    if (vram.length < (LCD_H + 1) * VRAM_ROW) return;
    lastVram = vram;
    for (const v of lcdViews) {
      paintLcdView(v.canvas, vram);
      v.icons.forEach((img, i) => img.classList.toggle("lit", i < ICON_OFFSETS.length && (vram[ICON_OFFSETS[i]] & 1) === 1));
    }
    const lit = [];
    for (let i = 0; i < ICON_OFFSETS.length; i++) if ((vram[ICON_OFFSETS[i]] & 1) === 1) lit.push(i);
    renderLcdStatus(lit, setup, vars);
  }

  function clearLcd() {
    lastVram = null;
    for (const v of lcdViews) {
      paintLcdView(v.canvas, null);
      v.icons.forEach((img) => img.classList.remove("lit"));
    }
    renderLcdStatus([], null, null);
  }

  // GET /api/lcd/events: `lcd` {vram, mode, t} and `status` events. A closed stream (server gone or
  // session refused) is checked with a ping, then opened again.
  let lcdSource = null, lcdRetry = 0;
  // The sidebar's "Live sync" row: "connecting", "on" (the stream is open) or "off".
  let live = "connecting";

  function setLive(state) {
    live = state;
    renderLive();
  }

  function renderLive() {
    const box = $("sse-status");
    box.dataset.state = live;
    $("sse-label").textContent = t("live." + live);
  }

  function openLcdStream() {
    if (fatal === "session" || fatal === "stopped" || lcdSource) return;
    const es = new EventSource("/api/lcd/events");
    lcdSource = es;
    setLive("connecting");
    es.addEventListener("open", () => { setLive("on"); clearOffline(); });
    es.addEventListener("lcd", (ev) => {
      try {
        const m = JSON.parse(ev.data);
        drawLcd(decodeBase64(m.vram), m.setup ? decodeBase64(m.setup) : null, m.vars ? decodeBase64(m.vars) : null);
      } catch (e) { /* a bad frame: wait for the next */ }
    });
    es.addEventListener("status", (ev) => {
      try { status = JSON.parse(ev.data); } catch (e) { return; }
      if (!status.connected) clearLcd();
      renderStatus();
    });
    es.addEventListener("error", () => {
      // CONNECTING: the browser retries by itself. CLOSED: an HTTP error (401) or the server went away.
      api("GET", "/api/ping").catch(() => { /* api() set the banner */ });
      if (es.readyState !== EventSource.CLOSED) { setLive("connecting"); return; }
      es.close();
      if (lcdSource === es) lcdSource = null;
      setLive("off");
      clearTimeout(lcdRetry);
      lcdRetry = setTimeout(openLcdStream, 3000);
    });
  }

  function closeLcdStream() {
    clearTimeout(lcdRetry);
    if (lcdSource) lcdSource.close();
    lcdSource = null;
    setLive("off");
  }

  // ==== Control: keys =============================================================================
  const keyButtons = new Map();  // lower-case key name -> hit area
  const keyInfo = new Map();     // lower-case key name -> {name, rect} on the face (Keylogger keycaps)

  function buildKeys(keys) {
    const box = $("keys");
    box.textContent = "";
    keyButtons.clear();
    keyInfo.clear();
    keys.forEach((k, idx) => {
      keyInfo.set(k.name.toLowerCase(), { name: k.name, rect: k.rect, glyph: String.fromCodePoint(0xE000 + idx) });
      const [x, y, w, h] = k.rect;
      const b = el("button", "key-hit");
      b.type = "button";
      b.style.left = pct(x, FACE_W);
      b.style.top = pct(y, FACE_H);
      b.style.width = pct(w, FACE_W);
      b.style.height = pct(h, FACE_H);
      b.setAttribute("aria-label", k.name);
      b.title = k.name;
      b.addEventListener("click", () => pressKeys([k.name]));
      keyButtons.set(k.name.toLowerCase(), b);
      box.appendChild(b);
    });
  }

  function flashKey(name) {
    const b = keyButtons.get(String(name).toLowerCase());
    if (!b) return;
    b.classList.remove("pressed");
    void b.offsetWidth;  // restart the animation on a quick second press
    b.classList.add("pressed");
    setTimeout(() => b.classList.remove("pressed"), 180);
  }

  // One fx_press per call (a key, or a typed sequence), queued. When one fails, pumpTools() has
  // already dropped the presses still waiting; here the reason is shown.
  const MAX_QUEUED_PRESSES = 32;

  function pressKeys(keys) {
    if (aiBusy()) { showMsg("control-msg", t("control.aiLocked")); return; }
    if (kl.generating) { showMsg("control-msg", t("kl.busy")); return; }
    if (toolQueue.filter((j) => j.isPress).length >= MAX_QUEUED_PRESSES) {
      showMsg("control-msg", t("control.queueFull"));
      return;
    }
    if (keys.length === 1) flashKey(keys[0]);
    enqueueTool("fx_press", { keys, screen: false }, true).then((r) => {
      if (r && r.isError) keysFailed(keys, toolText(r) || t("err.tool"));
      else if (r && !r.skipped) {
        hideMsg("control-msg");
        const pressed = (r.structuredContent && r.structuredContent.keys) || keys;
        kit.log.add(t("log.keys", { keys: pressed.join(" ") }), "key");
        klRecordKeys(pressed);
      }
    }, (e) => keysFailed(keys, e.message));
  }

  function keysFailed(keys, error) {
    showMsg("control-msg", error);
    kit.toast(error, "bad");
    kit.log.add(t("log.keysFailed", { keys: keys.join(" "), error }), "bad");
  }

  // PC keyboard while the Control tab is shown (spec 5.5).
  const KEYBOARD = {
    Enter: "=", "=": "=", Backspace: "DEL", Delete: "DEL", Escape: "AC",
    ArrowUp: "Up", ArrowDown: "Down", ArrowLeft: "Left", ArrowRight: "Right",
    s: "SHIFT", S: "SHIFT", a: "ALPHA", A: "ALPHA",
    "+": "+", "-": "-", "*": "*", "/": "/", "(": "(", ")": ")", ".": ".",
  };

  function onKeyboard(e) {
    if (activeTab !== "control" || fatal === "session" || fatal === "stopped") return;
    if (e.repeat) return; // a held key must not queue dozens of presses
    if (e.ctrlKey || e.metaKey || e.altKey || e.isComposing) return;
    const target = e.target;
    if (target.closest && target.closest("input, textarea, select, dialog, details")) return;
    // The Keylogger strip uses Delete, Backspace and the arrows to edit the key list itself.
    if (target.closest && target.closest(".kl-strip")) return;
    // The activity log drawer uses Escape to close itself: it must not also send AC.
    if (target.closest && target.closest(".fx-log")) return;
    // A focused sidebar tab keeps arrows, Home and End for moving between tabs (onTabKey); every other
    // calculator key still reaches the calculator, Enter included (the tab is already the open one).
    const onTab = !!(target.closest && target.closest("[role=tab]"));
    if (onTab && /^(Arrow(Up|Down|Left|Right)|Home|End)$/.test(e.key)) return;
    // Enter and Space on a focused button press that button, not the calculator.
    if (!onTab && (e.key === "Enter" || e.key === " ") && target.closest && target.closest("button, a")) return;
    const key = /^[0-9]$/.test(e.key) ? e.key : KEYBOARD[e.key];
    if (!key) return;
    e.preventDefault();
    pressKeys([key]);
  }

  // "AC 1 + 2 =", "AC, 1, +" or "[Square Root] 4 =": brackets keep a name with spaces together.
  const parseSequence = (text) => (text.match(/\[[^\]]*\]|[^,\s]+/g) || []);

  // ==== Control: buttons ==========================================================================
  async function launchEmulator() {
    await kit.withBusy($("btn-launch"), async () => {
      try {
        status = await api("POST", "/api/emulator/launch");
        if (!status.connected) reportError("control-msg", t("control.launchFailed", { detail: status.detail || "" }));
        else hideMsg("control-msg");
      } catch (e) {
        reportError("control-msg", e.message);
      }
    });
    renderStatus();
  }

  // A tool call from a side-panel button: the button spins while it waits (a second click meanwhile
  // does nothing: null), a failure goes to the message line, a toast and the log.
  async function runButtonTool(button, name, args) {
    const r = await kit.withBusy(button, async () => {
      try {
        const res = await enqueueTool(name, args);
        if (res.isError) reportError("control-msg", toolText(res) || t("err.tool"));
        else hideMsg("control-msg");
        return res;
      } catch (e) {
        reportError("control-msg", e.message);
        return null;
      }
    });
    renderStatus();
    return r || null;
  }

  // Reset (ON): the button or the palette. ON always clears the Keylogger list.
  async function resetCalculator() {
    klClear();
    const r = await runButtonTool($("btn-reset"), "fx_reset", {});
    if (r && !r.isError) kit.log.add(t("log.reset"), "key");
  }

  const CTRL_SAVE_FOLDER_KEY = "fxmation.saveFolder";
  function storedSaveFolder() {
    try { return localStorage.getItem(CTRL_SAVE_FOLDER_KEY) || ""; } catch (e) { return ""; }
  }
  function saveTargetFolder() {
    const sel = $("ctrl-save-folder");
    return sel ? (sel.value || "") : "";
  }
  function buildSavePath(prefix) {
    const folder = saveTargetFolder();
    if (!folder) return "";
    const d = new Date();
    const p2 = (n) => String(n).padStart(2, "0");
    const stamp = d.getFullYear() + p2(d.getMonth() + 1) + p2(d.getDate()) + "-" +
      p2(d.getHours()) + p2(d.getMinutes()) + p2(d.getSeconds()) + "-" +
      String(d.getMilliseconds()).padStart(3, "0");
    return folder + "/" + prefix + "-" + stamp;
  }
  function renderSaveFolderSelect() {
    const sel = $("ctrl-save-folder");
    if (!sel) return;
    const prev = sel.dataset.ready ? sel.value : storedSaveFolder();
    sel.dataset.ready = "1";
    sel.textContent = "";
    const rootOpt = el("option", "", t("control.saveRoot"));
    rootOpt.value = "";
    sel.appendChild(rootOpt);
    for (const fld of lib.folders) {
      const o = el("option", "", fld.name);
      o.value = fld.name;
      sel.appendChild(o);
    }
    const exists = prev === "" || lib.folders.some((f) => f.name === prev);
    sel.value = exists ? prev : "";
  }

  async function takeSnapshot() {
    const snapArgs = { scale: Number($("snap-scale").value), icons: $("snap-icons").checked, image: true };
    const relPath = buildSavePath("snap");
    if (relPath) snapArgs.path = relPath;
    const r = await runButtonTool($("btn-snap"), "fx_snapshot", snapArgs);
    if (!r || r.isError) return;
    const image = (r.content || []).find((c) => c.type === "image");
    if (image) $("snap-img").src = "data:" + (image.mimeType || "image/png") + ";base64," + image.data;
    const info = $("snap-info");
    info.textContent = "";
    const sc = r.structuredContent || {};
    $("snap-img").alt = t("control.snapshotAlt");
    info.append(t("control.snapshotSaved", { w: sc.width, h: sc.height }) + " ");
    if (sc.path) info.appendChild(libraryLink(sc.path));
    $("snap-result").hidden = false;
    reportOk(t("toast.snapshot", { name: baseName(sc.path) || "PNG" }),
      t("log.snapshot", { name: baseName(sc.path) || "PNG", w: sc.width, h: sc.height }));
    lib.stale = true;
    loadLibrary();  // the new file counts in the KPIs and the Library badge
  }

  // ==== Control: recordings =======================================================================
  // One "Keylogger" card records in three modes: the LCD (GIF/MP4), the whole calculator (GIF/MP4)
  // or the process as a PNG key log (one row per key run, with the problem text on top).
  const REC_MODES = {
    lcd: { tool: "fx_record", formats: true },
    device: { tool: "fx_record_device", formats: true },
    process: { tool: "fx_record", formats: false },
  };
  const RECORDERS = [
    { id: "rec", mode: "lcd", tool: "fx_record", recording: false, started: 0, timer: 0, files: [], notes: [] },
  ];

  function buildRecorder(rec) {
    const card = $(rec.id);
    const p = rec.id;
    const box = el("div");
    box.innerHTML =
      '<div class="chips rec-modes" role="group" data-i18n-aria="control.recMode">' +
      '<button type="button" class="chip" data-mode="lcd" data-i18n="control.recModeLcd"></button>' +
      '<button type="button" class="chip" data-mode="device" data-i18n="control.recModeDevice"></button>' +
      '<button type="button" class="chip" data-mode="process" data-i18n="control.recModeProcess"></button>' +
      "</div>" +
      '<p class="hint" id="' + p + '-mode-hint"></p>' +
      '<fieldset class="formats" id="' + p + '-formats"><legend data-i18n="control.formats"></legend>' +
      '<label class="check"><input type="checkbox" value="gif" checked> GIF</label>' +
      '<label class="check"><input type="checkbox" value="mp4"> MP4</label>' +
      "</fieldset>" +
      '<div class="row" id="' + p + '-title-row"><label for="' + p + '-title" data-i18n="control.title"></label>' +
      '<textarea class="grow" id="' + p + '-title" rows="2" maxlength="2000" autocomplete="off"></textarea></div>' +
      '<div class="row"><button type="button" class="btn btn-primary" id="' + p + '-gen"><span id="' + p + '-gen-label"></span></button>' +
      '<button type="button" class="btn btn-secondary" id="' + p + '-toggle"><span id="' + p + '-toggle-label"></span></button>' +
      '<span class="timer" id="' + p + '-timer" role="timer">00:00</span>' +
      '<span class="rec-dot" id="' + p + '-dot" aria-hidden="true" hidden></span></div>' +
      '<p class="msg" id="' + p + '-msg" role="alert" hidden></p>' +
      '<div class="rec-files" id="' + p + '-files"></div>';
    card.append(...box.childNodes);
    applyI18n(card);
    for (const b of card.querySelectorAll(".rec-modes .chip")) {
      b.addEventListener("click", () => {
        if (rec.recording) return;
        rec.mode = b.dataset.mode;
        rec.tool = REC_MODES[rec.mode].tool;
        hideMsg(p + "-msg");
        renderRecorder(rec);
      });
    }
    $(p + "-toggle").addEventListener("click", () => {
      kit.notify.ask();  // a click: the only moment a browser lets the page ask
      if (rec.recording) stopRecording(rec); else startRecording(rec);
    });
    $(p + "-gen").addEventListener("click", () => { kit.notify.ask(); generateFromSequence(rec); });
    renderRecorder(rec);
  }

  function renderRecorder(rec) {
    const p = rec.id;
    const btn = $(p + "-toggle");
    if (!btn) return;
    $(p + "-toggle-label").textContent = rec.recording ? t("control.recordStop") : t("control.recordLive");
    btn.classList.toggle("btn-danger", rec.recording);
    btn.classList.toggle("btn-secondary", !rec.recording);
    btn.hidden = kl.generating;  // a run from the sequence stops by itself
    setDisabled($(p + "-gen"), rec.recording || kl.generating || aiBusy());
    $(p + "-gen-label").textContent = kl.generating ? t("kl.generating") : t("kl.generate");
    $(p + "-dot").hidden = !rec.recording;
    for (const b of $(rec.id).querySelectorAll(".rec-modes .chip")) {
      b.setAttribute("aria-pressed", String(b.dataset.mode === rec.mode));
      b.disabled = rec.recording;
    }
    $(p + "-mode-hint").textContent = t("control.recHint." + rec.mode);
    $(p + "-formats").hidden = !REC_MODES[rec.mode].formats;
    $(p + "-title-row").hidden = rec.mode !== "process";
    for (const c of $(rec.id).querySelectorAll(".formats input")) c.disabled = rec.recording;
    $(p + "-title").disabled = rec.recording;
    tickRecorder(rec);
    const files = $(p + "-files");
    files.textContent = "";
    if (rec.files.length) {
      files.appendChild(el("p", "hint", t("control.recordSaved")));
      const ul = el("ul", "file-links");
      for (const f of rec.files) {
        const li = el("li");
        li.appendChild(libraryLink(f));
        ul.appendChild(li);
      }
      files.appendChild(ul);
    }
    for (const n of rec.notes) files.appendChild(el("p", "hint", n));
  }

  function tickRecorder(rec) {
    const s = rec.recording ? (Date.now() - rec.started) / 1000 : 0;
    $(rec.id + "-timer").textContent = fmtClock(s);
  }


  function setRecording(rec, on, seconds) {
    rec.recording = on;
    clearInterval(rec.timer);
    if (on) {
      rec.started = Date.now() - (seconds || 0) * 1000;
      rec.timer = setInterval(() => tickRecorder(rec), 250);
    }
    renderRecorder(rec);
  }

  // The start arguments for the chosen mode, or null after showing why there are none.
  function recordStartArgs(rec) {
    const formats = REC_MODES[rec.mode].formats
      ? [...$(rec.id).querySelectorAll(".formats input:checked")].map((c) => c.value)
      : ["png"];
    if (!formats.length) { showMsg(rec.id + "-msg", t("control.formatsNone")); return null; }
    const args = { action: "start", formats };
    const prefix = rec.mode === "device" ? "device" : rec.mode === "process" ? "keylog" : "lcd";
    const relPath = buildSavePath(prefix);
    if (relPath) args.path = relPath;
    const title = $(rec.id + "-title").value.trim();
    if (rec.mode === "process" && title) args.title = title;
    return args;
  }

  const modeName = (mode) => t({ lcd: "control.recModeLcd", device: "control.recModeDevice", process: "control.recModeProcess" }[mode]);

  async function startRecording(rec) {
    if (rec.recording || kl.generating || isBusy(rec.id + "-toggle")) return;
    const args = recordStartArgs(rec);
    if (!args) return;
    const r = await runRecorderTool(rec, args);
    if (!r) return;
    rec.files = [];
    rec.notes = [];
    setRecording(rec, true, 0);
    const mode = modeName(rec.mode);
    reportOk(t("toast.recStarted", { mode }), t("log.recStart", { mode }), "info");
  }

  // Saving can take a while (an MP4 is encoded at the end): the tab title says when it is done.
  async function stopRecording(rec) {
    if (!rec.recording || isBusy(rec.id + "-toggle")) return;
    const label = t("notify.rec");
    kit.notify.start(label);
    const r = await runRecorderTool(rec, { action: "stop" });
    setRecording(rec, false);
    if (!r) { kit.notify.done(label, false, $(rec.id + "-msg").textContent); return; }
    const sc = r.structuredContent || {};
    rec.files = sc.files || [];
    rec.notes = (sc.errors || []).concat(sc.notes || []);
    renderRecorder(rec);
    const files = fileList(rec.files);
    kit.notify.done(label, rec.files.length > 0, files);
    if (rec.files.length) reportOk(t("toast.recSaved", { files }), t("log.recStop", { files }));
    else reportError(null, (sc.errors || [])[0] || t("toast.noFiles"));
    lib.stale = true;
    loadLibrary();
  }

  // The tool result, or null after showing why it failed. The toggle spins meanwhile.
  async function runRecorderTool(rec, args) {
    hideMsg(rec.id + "-msg");
    const r = await kit.withBusy($(rec.id + "-toggle"), async () => {
      try {
        const res = await enqueueTool(rec.tool, args);
        if (res.isError) { reportError(rec.id + "-msg", toolText(res) || t("err.tool")); return null; }
        return res;
      } catch (e) {
        reportError(rec.id + "-msg", e.message);
        return null;
      }
    });
    renderRecorder(rec);
    return r || null;
  }

  // A recording started before this page was opened keeps its timer.
  async function resumeRecorders() {
    const rec = RECORDERS[0];
    for (const mode of ["lcd", "device"]) {
      try {
        const r = await enqueueTool(REC_MODES[mode].tool, { action: "status" });
        const sc = (r && r.structuredContent) || {};
        if (!sc.recording) continue;
        // The status does not say which formats run; an LCD recording shows under "Screen".
        rec.mode = mode;
        rec.tool = REC_MODES[mode].tool;
        setRecording(rec, true, sc.seconds || 0);
        return;
      } catch (e) { /* the banner says why */ }
    }
  }

  // ==== Control: Keylogger key sequence ==========================================================
  // The keys pressed on this page (face clicks, PC keyboard, Type keys) are collected while "Record
  // keys" is on; ON (the key or the Restart button) clears the list. The list is edited as keycap
  // pictures cut from the face (select, delete, drag to move, row breaks), saved by name
  // (/api/sequences) and played into a recording: AC first, then one fx_press per row (one key log
  // row each), the recording stopping by itself at the end.
  const FACE_URL = "img/face/Calculator_face_full.svg";
  const KL_CAP_H = 26;          // keycap height in the strip, CSS px
  const KL_MAX_PRESS = 64;      // fx_press takes at most 64 keys: longer rows are sent in parts
  const kl = { items: [], selected: new Set(), anchor: -1, recording: false, generating: false, nextId: 1, saved: [], drag: null };

  const klKey = (key) => ({ id: kl.nextId++, key });
  const klBreak = () => ({ id: kl.nextId++, br: true });
  // fx_press returns key names with brackets from keys.inc ("[ON]"), while typed sequences use "ON".
  const isOnKey = (n) => String(n).replace(/^\[|\]$/g, "").trim().toUpperCase() === "ON";

  function klClear() {
    if (!kl.items.length) return;
    kl.items = [];
    kl.selected.clear();
    kl.anchor = -1;
    klRender();
  }

  function klRecordKeys(names) {
    if (!names || !names.length) return;
    if (!kl.recording) {
      if (names.some(isOnKey)) klClear();
      return;
    }
    for (const n of names) {
      if (isOnKey(n)) { kl.items = []; kl.selected.clear(); kl.anchor = -1; continue; }
      kl.items.push(klKey(String(n)));
    }
    klRender(true);
  }

  // The rows the sequence plays: keys split at the row breaks, empty rows dropped.
  function klRows() {
    const rows = [[]];
    for (const it of kl.items) {
      if (it.br) rows.push([]);
      else rows[rows.length - 1].push(it.key);
    }
    return rows.filter((r) => r.length);
  }

  function klSetRows(rows) {
    kl.items = [];
    rows.forEach((row, i) => {
      if (i) kl.items.push(klBreak());
      for (const k of row) kl.items.push(klKey(k));
    });
    kl.selected.clear();
    kl.anchor = -1;
  }

  // The 50 physical keys in keys.inc order -> fxMation Keys PUA codepoints U+E000..U+E031.
  const KL_KEY_ORDER = [
    "shift", "alpha", "menu", "on", "up", "down", "left", "right",
    "optn", "calc", "integral", "x",
    "d/c", "square root", "x^2", "^", "log(a,b)", "ln",
    "(-)", "''\"", "x^-1", "sin", "cos", "tan",
    "sto", "eng", "(", ")", "s<>d", "m+",
    "7", "8", "9", "del", "ac",
    "4", "5", "6", "*", "/",
    "1", "2", "3", "+", "-",
    "0", ".", "*10^x", "ans", "=",
  ];
  const KL_CANONICAL = new Map(KL_KEY_ORDER.map((k) => [k, "[" + k + "]"]));
  const KL_GLYPHS = new Map(KL_KEY_ORDER.map((k, i) => [k, String.fromCodePoint(0xE000 + i)]));

  // SHIFT layer (U+E032..U+E055): physical base key -> SHIFT glyph & primary font alias.
  const KL_SHIFT_LIST = [
    ["menu", "SETUP"], ["calc", "SOLVE"], ["integral", "d/dx"], ["x", "Sigma"],
    ["d/c", "mixed"], ["square root", "cbrt"], ["x^2", "x^3"], ["^", "nroot"],
    ["log(a,b)", "10^"], ["ln", "e^"], ["(-)", "log"], ["''\"", "FACT"],
    ["x^-1", "x!"], ["sin", "sin-1"], ["cos", "cos-1"], ["tan", "tan-1"],
    ["sto", "RECALL"], ["eng", "<-"], ["(", "Abs"], [")", ","],
    ["s<>d", "ab/c"], ["m+", "M-"], ["7", "CONST"], ["8", "CONV"],
    ["9", "RESET"], ["del", "INS"], ["ac", "OFF"], ["*", "nPr"],
    ["/", "nCr"], ["+", "Pol"], ["-", "Rec"], ["0", "Rnd"],
    [".", "Ran#"], ["*10^x", "pi"], ["ans", "%"], ["=", "~="],
  ];
  const KL_SHIFT_GLYPHS = new Map(KL_SHIFT_LIST.map(([base], i) => [base, String.fromCodePoint(0xE032 + i)]));

  // ALPHA layer (U+E056..U+E06C): physical base key -> ALPHA glyph & primary font alias.
  const KL_ALPHA_LIST = [
    ["calc", "=a"], ["integral", ":"], ["x", "Prod"], ["d/c", "divR"], ["square root", "recur"],
    ["(-)", "A"], ["''\"", "B"], ["x^-1", "C"], ["sin", "D"], ["cos", "E"], ["tan", "F"],
    ["(", "{xa}"], [")", "y"], ["s<>d", "z"], ["m+", "M"], ["del", "UNDO"],
    ["*", "GCD"], ["/", "LCM"], ["+", "{Int}"], ["-", "Intg"],
    [".", "RanInt"], ["*10^x", "e"], ["ans", "PreAns"],
  ];
  const KL_ALPHA_GLYPHS = new Map(KL_ALPHA_LIST.map(([base], i) => [base, String.fromCodePoint(0xE056 + i)]));

  // Font typing aliases (from KEYMAP.md) -> physical key sequence so typing e.g. "SOLVE", "pi",
  // "sin-1", "A", "sqrt", "x^2", "1+2=" produces the exact keys (and SHIFT/ALPHA prefixes).
  const KL_FONT_TOKENS = (() => {
    const m = new Map();
    const put = (alias, seq) => m.set(alias.toLowerCase(), seq);
    for (const k of KL_KEY_ORDER) put(k, [k]);
    put("<", ["left"]); put(">", ["right"]);
    put("int", ["integral"]); put("sqrt", ["square root"]);
    put("log_ab", ["log(a,b)"]); put("logab", ["log(a,b)"]);
    put("dms", ["''\""]); put("sd", ["s<>d"]); put("10^x", ["*10^x"]);
    put("×", ["*"]); put("÷", ["/"]); put("−", ["-"]);
    for (const [base, alias] of KL_SHIFT_LIST) put(alias, ["shift", base]);
    put("~", ["shift", "="]); put("π", ["shift", "*10^x"]);
    for (const [base, alias] of KL_ALPHA_LIST) {
      const bare = alias.replace(/^\{|\}$/g, "");
      put(alias, ["alpha", base]);
      if (bare.toLowerCase() !== "x" && bare.toLowerCase() !== "int") put(bare, ["alpha", base]);
    }
    return m;
  })();
  // Longest-first list for scanning compact expressions typed without spaces (e.g. "x^2-4x+3=a0SOLVE").
  const KL_TOKEN_KEYS = [...KL_FONT_TOKENS.keys()].sort((a, b) => b.length - a.length);

  function klNormKey(name) {
    return String(name || "").replace(/^\[|\]$/g, "").trim().toLowerCase();
  }

  function klCanonicalName(clean) {
    const info = keyInfo.get(clean);
    return info ? info.name : (KL_CANONICAL.get(clean) || clean);
  }

  // Parses natural fxMation Keys syntax into physical key names; returns { keys, bad }.
  function klParseFontInput(text) {
    const keys = [];
    const bad = [];
    const chunks = String(text || "").trim().split(/[\s,]+/).filter(Boolean);
    for (const raw of chunks) {
      // Exact case-sensitive check for lowercase 'e' (constant e) vs uppercase 'E' (variable E).
      if (raw === "e") { keys.push(klCanonicalName("alpha"), klCanonicalName("*10^x")); continue; }
      if (raw === "E") { keys.push(klCanonicalName("alpha"), klCanonicalName("cos")); continue; }
      const low = raw.toLowerCase();
      if (KL_FONT_TOKENS.has(low)) {
        for (const k of KL_FONT_TOKENS.get(low)) keys.push(klCanonicalName(k));
        continue;
      }
      // Scan left-to-right for compact sequences like "1+2*3=" or "2x^2-4x+3=".
      let pos = 0;
      let ok = true;
      const seq = [];
      while (pos < raw.length) {
        if (raw[pos] === "e" && (pos + 1 === raw.length || raw[pos + 1] !== "^")) {
          seq.push("alpha", "*10^x"); pos += 1; continue;
        }
        if (raw[pos] === "E") {
          seq.push("alpha", "cos"); pos += 1; continue;
        }
        const rest = low.slice(pos);
        const hit = KL_TOKEN_KEYS.find((tok) => rest.startsWith(tok));
        if (!hit) { ok = false; break; }
        seq.push(...KL_FONT_TOKENS.get(hit));
        pos += hit.length;
      }
      if (ok && seq.length) {
        for (const k of seq) keys.push(klCanonicalName(k));
      } else {
        bad.push(raw);
      }
    }
    return { keys, bad };
  }

  // Renders a key using the bundled fxMation Keys vector font; when the preceding key is SHIFT or
  // ALPHA, displays the corresponding SHIFT/ALPHA layer glyph just like the font and JPG keylog.
  function klCap(name, prevKey) {
    const clean = klNormKey(name);
    const prev = klNormKey(prevKey);
    let glyph = "";
    if (prev === "shift" && KL_SHIFT_GLYPHS.has(clean)) glyph = KL_SHIFT_GLYPHS.get(clean);
    else if (prev === "alpha" && KL_ALPHA_GLYPHS.has(clean)) glyph = KL_ALPHA_GLYPHS.get(clean);
    else {
      const info = keyInfo.get(clean);
      glyph = (info && info.glyph) || KL_GLYPHS.get(clean) || "";
    }
    if (glyph) return el("span", "kl-cap kl-cap-font", glyph);
    return el("span", "kl-cap kl-cap-text", name);
  }

  const KL_FONT_KEY = "fxmation.klFont";
  const KL_SIZE_KEY = "fxmation.klFontSize";
  function applyKlFont(style, size, save) {
    const valid = ["auto", "color", "dark", "mono"].includes(style) ? style : "auto";
    const px = Math.min(44, Math.max(20, Number(size) || 28));
    const strip = $("kl-strip");
    const preview = $("kl-replace-preview");
    strip.dataset.klFont = valid;
    strip.style.setProperty("--kl-font-size", px + "px");
    if (preview) preview.dataset.klFont = valid;
    $("kl-font-style").value = valid;
    $("kl-font-size").value = String(px);
    $("kl-font-size-val").textContent = px + "px";
    if (save) {
      try {
        localStorage.setItem(KL_FONT_KEY, valid);
        localStorage.setItem(KL_SIZE_KEY, String(px));
      } catch (e) { /* storage blocked */ }
    }
  }

  function klRender(scrollEnd) {
    const strip = $("kl-strip");
    const nodes = [];
    let prevKey = "";
    kl.items.forEach((it) => {
      const b = el("span", it.br ? "kl-item kl-br" : "kl-item");
      b.setAttribute("role", "option");
      b.dataset.id = String(it.id);
      b.draggable = true;
      b.setAttribute("aria-selected", String(kl.selected.has(it.id)));
      if (it.br) {
        b.textContent = "↵";
        b.setAttribute("aria-label", t("kl.rowBreak"));
        b.title = t("kl.rowBreak");
        prevKey = "";
      } else {
        b.appendChild(klCap(it.key, prevKey));
        b.setAttribute("aria-label", it.key);
        b.title = it.key;
        prevKey = it.key;
      }
      nodes.push(b);
      if (it.br) nodes.push(el("span", "kl-wrap"));  // the next row starts on a new line
    });
    strip.replaceChildren(...nodes);
    if (!kl.items.length) strip.appendChild(el("span", "kl-empty", t(kl.recording ? "kl.emptyRecording" : "kl.empty")));
    if (scrollEnd) strip.scrollTop = strip.scrollHeight;
    const keys = kl.items.filter((it) => !it.br).length;
    $("kl-count").textContent = t("kl.count", { n: keys, rows: klRows().length });
    const rec = $("kl-rec");
    rec.setAttribute("aria-pressed", String(kl.recording));
    $("kl-rec-label").textContent = kl.recording ? t("kl.recording") : t("kl.record");
    const sel = kl.selected.size > 0;
    $("kl-left").disabled = $("kl-right").disabled = $("kl-del").disabled = $("kl-replace").disabled = !sel || kl.generating;
    if (!sel && !$("kl-replace-bar").hidden) klCloseReplace();
    $("kl-break").disabled = kl.generating;
    $("kl-clear").disabled = !kl.items.length || kl.generating;
    setDisabled($("kl-save"), !keys || kl.generating);
    $("kl-open").disabled = !$("kl-list").value || kl.generating;
    setDisabled($("kl-remove"), !$("kl-list").value || kl.generating);
    for (const r of RECORDERS) if ($(r.id + "-gen")) renderRecorder(r);
  }

  function klOpenReplace() {
    if (!kl.selected.size || kl.generating) return;
    const bar = $("kl-replace-bar");
    const input = $("kl-replace-input");
    const first = kl.items.find((it) => kl.selected.has(it.id) && !it.br);
    bar.hidden = false;
    input.value = first ? klNormKey(first.key) : "";
    klUpdateReplacePreview();
    input.focus();
    input.select();
  }

  function klCloseReplace() {
    $("kl-replace-bar").hidden = true;
    $("kl-replace-preview").replaceChildren();
    hideMsg("kl-msg");
  }

  function klUpdateReplacePreview() {
    const preview = $("kl-replace-preview");
    const { keys } = klParseFontInput($("kl-replace-input").value);
    const nodes = [];
    let prev = "";
    for (const k of keys) {
      nodes.push(klCap(k, prev));
      prev = k;
    }
    preview.replaceChildren(...nodes);
  }

  function klApplyReplace(e) {
    e.preventDefault();
    if (!kl.selected.size) { klCloseReplace(); return; }
    const { keys, bad } = klParseFontInput($("kl-replace-input").value);
    if (bad.length) { showMsg("kl-msg", t("kl.replaceInvalid", { name: bad.join(", ") })); return; }
    if (!keys.length) { klCloseReplace(); return; }
    hideMsg("kl-msg");
    const firstIdx = kl.items.findIndex((it) => kl.selected.has(it.id));
    if (firstIdx < 0) { klCloseReplace(); return; }
    const replacements = keys.map((k) => klKey(k));
    const newIds = new Set(replacements.map((it) => it.id));
    klAnimateReorder(newIds, () => {
      const next = [];
      let inserted = false;
      for (const it of kl.items) {
        if (kl.selected.has(it.id)) {
          if (!inserted) { next.push(...replacements); inserted = true; }
        } else {
          next.push(it);
        }
      }
      kl.items = next;
      kl.selected = new Set(newIds);
      kl.anchor = firstIdx;
      klRender();
    });
    klCloseReplace();
  }

  const klIndexOf = (id) => kl.items.findIndex((it) => it.id === id);

  function klSelect(id, e) {
    const i = klIndexOf(id);
    if (e && e.shiftKey && kl.anchor >= 0) {
      const [a, b] = [Math.min(kl.anchor, i), Math.max(kl.anchor, i)];
      if (!(e.ctrlKey || e.metaKey)) kl.selected.clear();
      for (let k = a; k <= b; k++) kl.selected.add(kl.items[k].id);
    } else if (e && (e.ctrlKey || e.metaKey)) {
      if (kl.selected.has(id)) kl.selected.delete(id); else kl.selected.add(id);
      kl.anchor = i;
    } else {
      kl.selected.clear();
      kl.selected.add(id);
      kl.anchor = i;
    }
    klRender();
  }

  function klDeleteSelected() {
    if (!kl.selected.size) return;
    kl.items = kl.items.filter((it) => !kl.selected.has(it.id));
    kl.selected.clear();
    kl.anchor = -1;
    klRender();
  }

  // FLIP animation: snapshot item rects before klRender(), then smoothly slide shifted items and
  // pop the moved/dropped ones into their new positions (skipped when reduced motion is preferred).
  function klAnimateReorder(movedIds, mutateFn) {
    const strip = $("kl-strip");
    const reduced = window.matchMedia && window.matchMedia("(prefers-reduced-motion: reduce)").matches;
    const before = new Map();
    if (!reduced) {
      for (const n of strip.querySelectorAll(".kl-item")) before.set(Number(n.dataset.id), n.getBoundingClientRect());
    }
    mutateFn();
    if (reduced || !before.size) return;
    for (const n of strip.querySelectorAll(".kl-item")) {
      const id = Number(n.dataset.id);
      const prev = before.get(id);
      if (movedIds && movedIds.has(id)) {
        n.classList.add("just-dropped");
        n.addEventListener("animationend", () => n.classList.remove("just-dropped"), { once: true });
      }
      if (!prev) continue;
      const next = n.getBoundingClientRect();
      const dx = prev.left - next.left;
      const dy = prev.top - next.top;
      if (Math.abs(dx) < 0.5 && Math.abs(dy) < 0.5) continue;
      if (movedIds && movedIds.has(id)) continue;  // moved items play the landing pop instead
      n.style.transition = "none";
      n.style.transform = "translate(" + dx + "px, " + dy + "px)";
      n.getBoundingClientRect();  // commit the inverted position before transitioning to 0
      n.style.transition = "transform 220ms cubic-bezier(0.22, 1, 0.36, 1)";
      n.style.transform = "";
      n.addEventListener("transitionend", () => { n.style.transition = ""; }, { once: true });
    }
  }

  // Moves the selected items one place earlier (-1) or later (+1), as a block.
  function klNudge(dir) {
    if (!kl.selected.size) return;
    const items = kl.items;
    const idx = items.map((it, i) => (kl.selected.has(it.id) ? i : -1)).filter((i) => i >= 0);
    if (dir < 0 ? idx[0] === 0 : idx[idx.length - 1] === items.length - 1) return;
    const moved = new Set(kl.selected);
    klAnimateReorder(moved, () => {
      const order = dir < 0 ? idx : idx.slice().reverse();
      for (const i of order) [items[i], items[i + dir]] = [items[i + dir], items[i]];
      klRender();
    });
  }

  // Moves the dragged items (in their order) before the item `targetId`, or to the end (null).
  function klMoveTo(ids, targetId, after) {
    const moving = kl.items.filter((it) => ids.has(it.id));
    if (targetId !== null && ids.has(targetId)) return;
    const moved = new Set(ids);
    klAnimateReorder(moved, () => {
      const rest = kl.items.filter((it) => !ids.has(it.id));
      let at = targetId === null ? rest.length : rest.findIndex((it) => it.id === targetId) + (after ? 1 : 0);
      if (at < 0) at = rest.length;
      rest.splice(at, 0, ...moving);
      kl.items = rest;
      klRender();
    });
  }

  function klInsertBreak() {
    // After the last selected item, else at the end.
    let at = kl.items.length;
    if (kl.selected.size) at = Math.max(...[...kl.selected].map(klIndexOf)) + 1;
    const br = klBreak();
    kl.items.splice(at, 0, br);
    klRender();
  }

  async function klLoadSaved(selectName) {
    try {
      const d = await api("GET", "/api/sequences");
      kl.saved = d.sequences || [];
    } catch (e) {
      showMsg("kl-msg", e.message);
      return;
    }
    const list = $("kl-list");
    const keep = selectName !== undefined ? selectName : list.value;
    list.replaceChildren(el("option", "", t("kl.savedNone")));
    list.firstChild.value = "";
    for (const s of kl.saved) {
      const o = el("option", "", s.name);
      o.value = s.name;
      list.appendChild(o);
    }
    list.value = kl.saved.some((s) => s.name === keep) ? keep : "";
    klRender();
  }

  async function klSave() {
    const name = $("kl-name").value.trim() || $("kl-list").value;
    if (!name) { showMsg("kl-msg", t("kl.nameNeeded")); $("kl-name").focus(); return; }
    if (kl.saved.some((s) => s.name.toLowerCase() === name.toLowerCase()) && !confirm(t("kl.confirmReplace", { name }))) return;
    await kit.withBusy($("kl-save"), async () => {
      try {
        await api("PUT", "/api/sequences", { name, rows: klRows() });
        $("kl-name").value = "";
        hideMsg("kl-msg");
        await klLoadSaved(name);
        reportOk(t("kl.savedMsg", { name }));
      } catch (e) {
        reportError("kl-msg", e.message);
      }
    });
    klRender();
  }

  function klOpen() {
    const s = kl.saved.find((x) => x.name === $("kl-list").value);
    if (!s) return;
    if (kl.items.length && !confirm(t("kl.confirmOpen", { name: s.name }))) return;
    klSetRows(s.rows);
    hideMsg("kl-msg");
    klRender();
  }

  async function klRemove() {
    const name = $("kl-list").value;
    if (!name || !confirm(t("kl.confirmRemove", { name }))) return;
    await kit.withBusy($("kl-remove"), async () => {
      try {
        await api("DELETE", "/api/sequences?name=" + encodeURIComponent(name));
        hideMsg("kl-msg");
        await klLoadSaved("");
        reportOk(t("kl.removed", { name }));
      } catch (e) {
        reportError("kl-msg", e.message);
      }
    });
    klRender();
  }

  // Plays the sequence into a recording of the chosen mode: AC (not recorded), start, one fx_press
  // per row, stop. The recording is stopped whatever happens once it has started.
  async function generateFromSequence(rec) {
    const rows = klRows();
    hideMsg(rec.id + "-msg");
    if (!rows.length) { showMsg(rec.id + "-msg", t("kl.nothing")); return; }
    if (aiBusy()) { showMsg(rec.id + "-msg", t("control.aiLocked")); return; }
    if (rec.recording || kl.generating) return;
    const args = recordStartArgs(rec);
    if (!args) return;
    const label = t("notify.gen");
    const mode = modeName(rec.mode);
    let error = "";
    kit.notify.start(label);
    kit.log.add(t("log.genStart", { mode, n: rows.reduce((n, r) => n + r.length, 0), rows: rows.length }), "info");
    await kit.withBusy($(rec.id + "-gen"), async () => {
      kl.generating = true;
      kl.recording = false;  // the played keys are not recorded again
      klRender();
      const fail = (r) => { throw new Error(toolText(r) || t("err.tool")); };
      let started = false;
      try {
        const ac = await enqueueTool("fx_press", { keys: ["AC"], screen: false });
        if (ac.isError) fail(ac);
        const st = await enqueueTool(rec.tool, args);
        if (st.isError) fail(st);
        started = true;
        rec.files = [];
        rec.notes = [];
        setRecording(rec, true, 0);
        for (const row of rows) {
          for (let i = 0; i < row.length; i += KL_MAX_PRESS) {
            const part = row.slice(i, i + KL_MAX_PRESS);
            const r = await enqueueTool("fx_press", { keys: part, screen: false });
            if (r.isError) fail(r);
            kit.log.add(t("log.keys", { keys: part.join(" ") }), "key");
          }
        }
      } catch (e) {
        error = e.message;
        reportError(rec.id + "-msg", error);
      } finally {
        if (started) {
          try {
            const r = await enqueueTool(rec.tool, { action: "stop" });
            const sc = (r && r.structuredContent) || {};
            rec.files = sc.files || [];
            rec.notes = (sc.errors || []).concat(sc.notes || []);
            if (r && r.isError) {
              error = error || toolText(r) || t("err.tool");
              reportError(rec.id + "-msg", toolText(r) || t("err.tool"));
            }
          } catch (e) {
            error = error || e.message;
            reportError(rec.id + "-msg", e.message);
          }
          setRecording(rec, false);
          lib.stale = true;
          loadLibrary();
        }
        kl.generating = false;
        klRender();
      }
    });
    renderRecorder(rec);
    const files = fileList(rec.files);
    kit.notify.done(label, !error && rec.files.length > 0, error || files);
    if (!error && rec.files.length) reportOk(t("toast.genDone", { files }), t("log.genDone", { files }));
    else if (!error) reportError(null, t("toast.noFiles"));
  }

  function wireKeylogger() {
    const strip = $("kl-strip");
    $("kl-rec").addEventListener("click", () => {
      kl.recording = !kl.recording;
      hideMsg("kl-msg");
      klRender();
    });
    strip.addEventListener("click", (e) => {
      const it = e.target.closest(".kl-item");
      if (it) klSelect(Number(it.dataset.id), e);
      else if (!e.shiftKey && !e.ctrlKey) { kl.selected.clear(); klRender(); }
      strip.focus({ preventScroll: true });
    });
    strip.addEventListener("dblclick", (e) => {
      const it = e.target.closest(".kl-item");
      if (!it) return;
      klSelect(Number(it.dataset.id), null);
      klOpenReplace();
    });
    strip.addEventListener("keydown", (e) => {
      if (e.key === "Delete" || e.key === "Backspace") { e.preventDefault(); klDeleteSelected(); }
      else if (e.key === "F2" || e.key === "Enter") { if (kl.selected.size) { e.preventDefault(); klOpenReplace(); } }
      else if ((e.ctrlKey || e.metaKey) && (e.key === "a" || e.key === "A")) {
        e.preventDefault();
        kl.items.forEach((it) => kl.selected.add(it.id));
        klRender();
      } else if (e.altKey && (e.key === "ArrowLeft" || e.key === "ArrowRight")) {
        e.preventDefault();
        klNudge(e.key === "ArrowLeft" ? -1 : 1);
      } else if (e.key === "ArrowLeft" || e.key === "ArrowRight") {
        e.preventDefault();
        if (!kl.items.length) return;
        const cur = kl.anchor >= 0 ? kl.anchor : (e.key === "ArrowLeft" ? kl.items.length : -1);
        const next = Math.min(kl.items.length - 1, Math.max(0, cur + (e.key === "ArrowLeft" ? -1 : 1)));
        klSelect(kl.items[next].id, e);
      } else if (e.key === "Escape") { kl.selected.clear(); klRender(); }
    });
    // Drag and drop: the selection moves when the dragged key is part of it, else that key alone.
    let dropMark = null;  // { node, cls } currently marked — only touched when it actually changes
    let dragRects = [];   // untransformed rects cached at dragstart so translateX never oscillates hit-testing

    const setDropMark = (node, after) => {
      const cls = after ? "drop-after" : "drop-before";
      if (dropMark && dropMark.node === node && dropMark.cls === cls) return;
      if (dropMark) dropMark.node.classList.remove("drop-before", "drop-after");
      dropMark = node ? { node, cls } : null;
      if (dropMark) dropMark.node.classList.add(cls);
    };

    const klDropTarget = (e) => {
      if (!dragRects.length) return null;
      let best = null;
      let bestScore = Infinity;
      for (const entry of dragRects) {
        const r = entry.r;
        const dy = e.clientY < r.top ? r.top - e.clientY : e.clientY > r.bottom ? e.clientY - r.bottom : 0;
        const dx = e.clientX < r.left ? r.left - e.clientX : e.clientX > r.right ? e.clientX - r.right : 0;
        const score = dy * 8 + dx;
        if (score < bestScore) { bestScore = score; best = entry; }
      }
      if (!best) return null;
      return { node: best.node, after: e.clientX > best.r.left + best.r.width / 2 };
    };

    strip.addEventListener("dragstart", (e) => {
      const it = e.target.closest(".kl-item");
      if (!it) return;
      const id = Number(it.dataset.id);
      // Update selection in-place (never call klRender() here, which would replace the dragged DOM node).
      if (!kl.selected.has(id)) {
        kl.selected.clear();
        kl.selected.add(id);
        kl.anchor = klIndexOf(id);
        for (const n of strip.querySelectorAll(".kl-item")) {
          n.setAttribute("aria-selected", String(Number(n.dataset.id) === id));
        }
      }
      kl.drag = new Set(kl.selected);
      dragRects = [];
      for (const n of strip.querySelectorAll(".kl-item")) {
        if (kl.drag.has(Number(n.dataset.id))) continue;
        dragRects.push({ node: n, r: n.getBoundingClientRect() });
      }
      e.dataTransfer.effectAllowed = "move";
      e.dataTransfer.setData("text/plain", "fx-keys");
      requestAnimationFrame(() => {
        strip.classList.add("is-dragging");
        for (const n of strip.querySelectorAll(".kl-item[aria-selected=true]")) n.classList.add("dragging");
      });
    });

    strip.addEventListener("dragover", (e) => {
      if (!kl.drag) return;
      e.preventDefault();
      e.dataTransfer.dropEffect = "move";
      const target = klDropTarget(e);
      setDropMark(target ? target.node : null, target ? target.after : false);
    });
    strip.addEventListener("dragleave", (e) => { if (!strip.contains(e.relatedTarget)) setDropMark(null, false); });
    strip.addEventListener("drop", (e) => {
      if (!kl.drag) return;
      e.preventDefault();
      const target = klDropTarget(e);
      setDropMark(null, false);
      strip.classList.remove("is-dragging");
      const dragged = kl.drag;
      kl.drag = null;
      dragRects = [];
      klMoveTo(dragged, target ? Number(target.node.dataset.id) : null, target ? target.after : false);
    });
    strip.addEventListener("dragend", () => {
      strip.classList.remove("is-dragging");
      setDropMark(null, false);
      dragRects = [];
      if (kl.drag) { kl.drag = null; klRender(); }
    });
    $("kl-left").addEventListener("click", () => klNudge(-1));
    $("kl-right").addEventListener("click", () => klNudge(1));
    $("kl-replace").addEventListener("click", klOpenReplace);
    $("kl-replace-bar").addEventListener("submit", klApplyReplace);
    $("kl-replace-input").addEventListener("input", klUpdateReplacePreview);
    $("kl-replace-input").addEventListener("keydown", (e) => { if (e.key === "Escape") { e.preventDefault(); klCloseReplace(); $("kl-strip").focus(); } });
    $("kl-replace-cancel").addEventListener("click", () => { klCloseReplace(); $("kl-strip").focus(); });
    $("kl-font-style").addEventListener("change", (e) => applyKlFont(e.target.value, $("kl-font-size").value, true));
    $("kl-font-size").addEventListener("input", (e) => applyKlFont($("kl-font-style").value, e.target.value, true));
    try {
      applyKlFont(localStorage.getItem(KL_FONT_KEY) || "auto", localStorage.getItem(KL_SIZE_KEY) || 28, false);
    } catch (e) {
      applyKlFont("auto", 28, false);
    }
    $("kl-break").addEventListener("click", klInsertBreak);
    $("kl-del").addEventListener("click", klDeleteSelected);
    $("kl-clear").addEventListener("click", () => {
      if (kl.items.length > 3 && !confirm(t("kl.confirmClear"))) return;
      kl.items = [];
      kl.selected.clear();
      kl.anchor = -1;
      klRender();
    });
    $("kl-list").addEventListener("change", () => klRender());
    $("kl-open").addEventListener("click", klOpen);
    $("kl-remove").addEventListener("click", klRemove);
    $("kl-save").addEventListener("click", klSave);
    $("kl-name").addEventListener("keydown", (e) => { if (e.key === "Enter") { e.preventDefault(); klSave(); } });
    $("kl-strip").dataset.ready = "1";
    klRender();
    klLoadSaved();
  }

  // ==== Library ===================================================================================
  const KINDS = ["png", "gif", "mp4", "jpg"];
  const LIB_VIEW_KEY = "fxmation.libView";
  function storedLibView() {
    try { return localStorage.getItem(LIB_VIEW_KEY) === "table" ? "table" : "grid"; } catch (e) { return "grid"; }
  }
  const lib = {
    files: [], folders: [], root: "", defaultRoot: "", isDefault: true,
    kind: "all", browseMode: "folders", currentFolder: "", query: "", view: storedLibView(),
    loaded: false, stale: false, current: null, cards: new Map(),
    selectMode: false, selected: new Set(), dragPaths: null, workspace: null,
  };

  function setLibView(mode) {
    lib.view = mode === "table" ? "table" : "grid";
    try { localStorage.setItem(LIB_VIEW_KEY, lib.view); } catch (e) { /* storage blocked */ }
    renderLibrary();
  }

  function openLibFolder(name) {
    lib.browseMode = "folders";
    lib.currentFolder = name || "";
    lib.selected.clear();
    renderLibrary();
  }

  function setLibBrowseMode(mode) {
    lib.browseMode = mode === "flat" ? "flat" : "folders";
    lib.currentFolder = "";
    lib.selected.clear();
    renderLibrary();
  }

  async function openCapturesFolder() {
    await kit.withBusy($("lib-open-folder"), async () => {
      try {
        await api("POST", "/api/captures/open-folder", {});
        reportOk(t("library.folderOpened"));
      } catch (e) {
        reportError("lib-msg", e.message);
      }
    });
  }

  const captureUrl = (rel) => "/api/captures/file?path=" + encodeURIComponent(rel);

  async function loadLibrary() {
    let ok = false;
    try {
      const d = await api("GET", "/api/captures");
      lib.files = d.files || [];
      lib.folders = d.folders || [];
      lib.root = d.root || "";
      lib.defaultRoot = d.default_root || lib.root;
      lib.isDefault = d.is_default !== false;
      const validPaths = new Set(lib.files.map((f) => f.path));
      for (const p of [...lib.selected]) if (!validPaths.has(p)) lib.selected.delete(p);
      if (lib.currentFolder && !lib.folders.some((fld) => fld.name === lib.currentFolder)) {
        lib.currentFolder = "";
      }
      lib.loaded = true;
      lib.stale = false;
      hideMsg("lib-msg");
      ok = true;
    } catch (e) {
      showMsg("lib-msg", e.message);
    }
    renderSaveFolderSelect();
    renderLibrary();
    return ok;
  }

  function fileStem(name) {
    const dot = name.lastIndexOf(".");
    return dot > 0 ? name.slice(0, dot).toLowerCase() : name.toLowerCase();
  }

  function buildFolderStats() {
    const byFolder = new Map();
    for (const fld of lib.folders) byFolder.set(fld.name, []);
    for (const f of lib.files) {
      if (!f.folder) continue;
      if (!byFolder.has(f.folder)) byFolder.set(f.folder, []);
      byFolder.get(f.folder).push(f);
    }
    const stats = [];
    for (const [name, allFiles] of byFolder.entries()) {
      const files = lib.kind === "all" ? allFiles : allFiles.filter((f) => f.kind === lib.kind);
      let bytes = 0;
      let mtime = 0;
      const kinds = { png: 0, gif: 0, mp4: 0, jpg: 0 };
      const imgPool = [];
      for (const f of files) {
        bytes += f.bytes || 0;
        if ((f.mtime || 0) > mtime) mtime = f.mtime || 0;
        if (f.kind in kinds) kinds[f.kind] += 1;
        if (f.kind !== "mp4") imgPool.push(f);
      }
      // Prefer up to 2 landscape thumbnails with distinct stems so formulas stay sharp and legible.
      const previews = [];
      const seenStems = new Set();
      for (const f of imgPool) {
        const stem = fileStem(f.name);
        if (seenStems.has(stem)) continue;
        seenStems.add(stem);
        previews.push(f);
        if (previews.length >= 2) break;
      }
      if (previews.length < 2) {
        for (const f of imgPool) {
          if (previews.includes(f)) continue;
          previews.push(f);
          if (previews.length >= 2) break;
        }
      }
      stats.push({ name, allCount: allFiles.length, files, count: files.length, bytes, mtime, kinds, previews });
    }
    stats.sort((a, b) => a.name.localeCompare(b.name));
    return stats;
  }

  function visibleLibraryState() {
    const tokens = foldSearch(lib.query).trim().split(/\s+/).filter(Boolean);
    const hasQuery = tokens.length > 0;
    const inSubfolder = lib.browseMode === "folders" && lib.currentFolder !== "";
    const atFoldersRoot = lib.browseMode === "folders" && lib.currentFolder === "";

    const matchFile = (f) => {
      if (lib.kind !== "all" && f.kind !== lib.kind) return false;
      if (!hasQuery) return true;
      const hay = foldSearch(f.name + " " + (f.folder || "") + " " + f.kind);
      return tokens.every((tok) => hay.includes(tok));
    };

    if (inSubfolder) {
      return {
        inSubfolder: true,
        atFoldersRoot: false,
        hasQuery,
        folders: [],
        files: lib.files.filter((f) => f.folder === lib.currentFolder && matchFile(f)),
        filesHeading: "",
        showFolderInMeta: false,
      };
    }

    if (atFoldersRoot) {
      const allStats = buildFolderStats();
      const folders = allStats.filter((st) => {
        if (lib.kind !== "all" && st.count === 0) return false;
        if (hasQuery) {
          const hay = foldSearch(st.name);
          return tokens.every((tok) => hay.includes(tok));
        }
        return true;
      });
      if (hasQuery) {
        return {
          inSubfolder: false,
          atFoldersRoot: true,
          hasQuery: true,
          folders,
          files: lib.files.filter(matchFile),
          filesHeading: t("library.searchFilesHeading"),
          showFolderInMeta: true,
        };
      }
      return {
        inSubfolder: false,
        atFoldersRoot: true,
        hasQuery: false,
        folders,
        files: lib.files.filter((f) => !f.folder && matchFile(f)),
        filesHeading: lib.folders.length ? t("library.rootFilesHeading") : "",
        showFolderInMeta: false,
      };
    }

    return {
      inSubfolder: false,
      atFoldersRoot: false,
      hasQuery,
      folders: [],
      files: lib.files.filter(matchFile),
      filesHeading: "",
      showFolderInMeta: true,
    };
  }

  function renderLibraryCounts() {
    const allFiles = lib.files;
    const badge = $("badge-library");
    badge.hidden = !lib.loaded;
    badge.textContent = String(allFiles.length);
    badge.title = t("badge.library", { n: allFiles.length });
    if (!lib.loaded) return;
    const inSubfolder = lib.browseMode === "folders" && lib.currentFolder !== "";
    const files = inSubfolder ? allFiles.filter((f) => f.folder === lib.currentFolder) : allFiles;
    const count = (k) => files.filter((f) => f.kind === k).length;
    const rootName = lib.root ? lib.root.replace(/[\\/]+$/, "").split(/[\\/]/).pop() : "—";
    const filesSub = inSubfolder
      ? t("kpi.inFolderSub", { folder: lib.currentFolder, total: allFiles.length })
      : (lib.folders.length ? t("kpi.foldersSub", { n: lib.folders.length, folder: rootName }) : rootName);
    setKpi("kpi-lib-files", String(files.length), filesSub);
    const total = files.reduce((n, f) => n + (f.bytes || 0), 0);
    setKpi("kpi-lib-size", fmtBytes(total), files.length ? t("kpi.sizeAvg", { size: fmtBytes(Math.round(total / files.length)) }) : "—");
    setKpi("kpi-lib-pictures", String(count("png") + count("jpg")), "PNG " + count("png") + " · JPG " + count("jpg"));
    setKpi("kpi-lib-videos", String(count("gif") + count("mp4")), "GIF " + count("gif") + " · MP4 " + count("mp4"));
  }

  function wireFolderDrop(node, targetFolder) {
    node.addEventListener("dragover", (e) => {
      if (!lib.dragPaths || !lib.dragPaths.length) return;
      e.preventDefault();
      e.dataTransfer.dropEffect = "move";
      node.classList.add("drop-target");
    });
    node.addEventListener("dragleave", (e) => {
      if (e.relatedTarget && node.contains(e.relatedTarget)) return;
      node.classList.remove("drop-target");
    });
    node.addEventListener("drop", (e) => {
      node.classList.remove("drop-target");
      if (!lib.dragPaths || !lib.dragPaths.length) return;
      e.preventDefault();
      const paths = lib.dragPaths.slice();
      lib.dragPaths = null;
      document.body.classList.remove("lib-dragging");
      moveFilesToFolder(paths, targetFolder, false);
    });
  }

  function iconSpan(name, size, cls) {
    const s = el("span", cls || "");
    s.setAttribute("aria-hidden", "true");
    s.innerHTML = window.fxIcon ? window.fxIcon(name, size) : "";
    return s;
  }

  function makeFolderCard(st) {
    const card = el("article", "lib-folder-card");
    wireFolderDrop(card, st.name);

    const main = el("button", "lib-folder-main");
    main.type = "button";
    main.setAttribute("aria-label", t("library.openFolderCard", { name: st.name }));
    main.addEventListener("click", () => openLibFolder(st.name));

    const prev = el("div", "lib-folder-previews");
    prev.dataset.count = String(st.previews.length);
    if (st.previews.length) {
      for (const f of st.previews) {
        const slot = el("span", "lib-folder-slot");
        const img = el("img");
        img.alt = "";
        img.loading = "lazy";
        img.src = captureUrl(f.path);
        slot.appendChild(img);
        prev.appendChild(slot);
      }
    } else {
      prev.appendChild(iconSpan("folder", 30));
    }

    const head = el("div", "lib-folder-head");
    head.append(
      iconSpan("folder", 18, "lib-folder-icon"),
      el("span", "lib-folder-name", st.name),
      el("span", "lib-folder-count-badge", t("library.folderFilesCount", { n: st.count })),
    );

    const subText = st.count
      ? fmtBytes(st.bytes) + (st.mtime ? " · " + fmtDate(st.mtime) : "")
      : t("library.folderEmpty");
    main.append(prev, head, el("div", "lib-folder-sub", subText));

    const foot = el("div", "lib-folder-foot");
    const kindsWrap = el("div", "lib-folder-kinds");
    for (const k of KINDS) {
      if (st.kinds[k] > 0) kindsWrap.appendChild(el("span", "lib-kind-pill", k.toUpperCase() + " " + st.kinds[k]));
    }
    const acts = el("div", "lib-folder-actions");
    const bRen = el("button", "btn btn-ghost btn-icon");
    bRen.type = "button";
    bRen.title = t("folder.rename");
    bRen.setAttribute("aria-label", t("folder.rename") + ": " + st.name);
    bRen.appendChild(iconSpan("edit", 14));
    bRen.addEventListener("click", (e) => { e.stopPropagation(); openFolderDialog("rename", st.name); });

    const bDel = el("button", "btn btn-ghost btn-danger btn-icon");
    bDel.type = "button";
    bDel.title = t("folder.delete");
    bDel.setAttribute("aria-label", t("folder.delete") + ": " + st.name);
    bDel.appendChild(iconSpan("trash", 14));
    bDel.addEventListener("click", (e) => { e.stopPropagation(); deleteFolder(st.name, bDel); });

    acts.append(bRen, bDel);
    foot.append(kindsWrap, acts);
    card.append(main, foot);
    return card;
  }

  function makeFolderTableRow(st) {
    const tr = el("tr", "lib-t-folder-row");
    wireFolderDrop(tr, st.name);
    const nameTd = el("td", "lib-t-name");
    const cell = el("span", "lib-t-folder-cell");
    cell.append(iconSpan("folder", 16), el("span", "", st.name));
    nameTd.appendChild(cell);

    const kindTd = el("td");
    kindTd.appendChild(el("span", "lib-t-kind lib-t-kind-folder", t("library.folderBadge")));

    const sizeText = t("library.folderFilesCount", { n: st.count }) + (st.count ? " · " + fmtBytes(st.bytes) : "");
    tr.append(
      nameTd,
      el("td", "lib-t-folder", "—"),
      kindTd,
      el("td", "lib-t-size", sizeText),
      el("td", "lib-t-date", st.mtime ? fmtDate(st.mtime) : "—"),
    );
    const acts = el("td", "lib-t-actions");
    const bOpen = el("button", "btn btn-ghost", t("library.open"));
    bOpen.type = "button";
    bOpen.addEventListener("click", (e) => { e.stopPropagation(); openLibFolder(st.name); });
    const bRen = el("button", "btn btn-ghost", t("library.rename"));
    bRen.type = "button";
    bRen.addEventListener("click", (e) => { e.stopPropagation(); openFolderDialog("rename", st.name); });
    const bDel = el("button", "btn btn-ghost btn-danger", t("library.delete"));
    bDel.type = "button";
    bDel.addEventListener("click", (e) => { e.stopPropagation(); deleteFolder(st.name, bDel); });
    acts.append(bOpen, bRen, bDel);
    tr.appendChild(acts);
    tr.addEventListener("click", () => openLibFolder(st.name));
    return tr;
  }

  function renderBreadcrumb(inSubfolder, scopedCount) {
    $("lib-back").hidden = !inSubfolder;
    $("lib-mode-seg").hidden = inSubfolder;
    $("lib-folder-rename").hidden = !inSubfolder;
    $("lib-folder-delete").hidden = !inSubfolder;
    $("lib-mode-folders").setAttribute("aria-pressed", String(lib.browseMode === "folders"));
    $("lib-mode-flat").setAttribute("aria-pressed", String(lib.browseMode === "flat"));

    const bc = $("lib-breadcrumb");
    bc.textContent = "";
    if (inSubfolder) {
      const bRoot = el("button", "lib-crumb-btn");
      bRoot.type = "button";
      bRoot.title = t("library.dropToRootHint");
      bRoot.append(iconSpan("folder", 14), el("span", "", t("library.rootCrumb")));
      bRoot.addEventListener("click", () => openLibFolder(""));
      wireFolderDrop(bRoot, "");

      const cur = el("span", "lib-crumb-current");
      cur.append(iconSpan("folder-open", 15), el("span", "", lib.currentFolder));

      bc.append(
        bRoot,
        iconSpan("chevron-right", 14, "lib-crumb-sep"),
        cur,
        el("span", "lib-crumb-count", t("library.folderFilesCount", { n: scopedCount })),
      );
    } else {
      const cur = el("span", "lib-crumb-current");
      cur.append(iconSpan("folder", 15), el("span", "", t("library.rootCrumb")));
      bc.appendChild(cur);
    }
  }

  function toggleSelectPath(path) {
    if (lib.selected.has(path)) lib.selected.delete(path);
    else lib.selected.add(path);
    renderLibrary();
  }

  function renderLibrary() {
    renderLibraryCounts();
    if (!opened.has("library")) return;

    $("lib-ws-badge").hidden = lib.isDefault;
    $("lib-ws-default").hidden = lib.isDefault;
    $("lib-root").textContent = lib.root ? t("library.folder", { folder: lib.root }) : "";

    const state = visibleLibraryState();
    const scopedForKinds = state.inSubfolder
      ? lib.files.filter((f) => f.folder === lib.currentFolder)
      : lib.files;

    renderBreadcrumb(state.inSubfolder, scopedForKinds.length);

    $("lib-select-mode").setAttribute("aria-pressed", String(lib.selectMode));
    const selecting = lib.selectMode || lib.selected.size > 0;
    const batchBar = $("lib-batch-bar");
    batchBar.hidden = !selecting;
    $("lib-batch-count").textContent = t("library.selectedCount", { n: lib.selected.size });
    $("lib-batch-all").disabled = state.files.length === 0;
    $("lib-batch-move").disabled = lib.selected.size === 0;
    $("lib-batch-clear").disabled = lib.selected.size === 0 && !lib.selectMode;

    const chips = $("lib-chips");
    chips.textContent = "";
    for (const k of ["all"].concat(KINDS)) {
      const n = k === "all" ? scopedForKinds.length : scopedForKinds.filter((f) => f.kind === k).length;
      const b = el("button", "chip", (k === "all" ? t("library.all") : k.toUpperCase()) + " " + n);
      b.type = "button";
      b.setAttribute("aria-pressed", String(lib.kind === k));
      b.addEventListener("click", () => { lib.kind = k; renderLibrary(); });
      chips.appendChild(b);
    }

    const isTable = lib.view === "table";
    $("lib-view-grid").setAttribute("aria-pressed", String(!isTable));
    $("lib-view-table").setAttribute("aria-pressed", String(isTable));

    const foldersSection = $("lib-folders-section");
    const foldersGrid = $("lib-folders-grid");
    const filesSection = $("lib-files-section");
    const filesHead = $("lib-files-head");
    const grid = $("lib-grid");
    const tableWrap = $("lib-table-wrap");
    const tableBody = $("lib-table-body");

    const hasAnything = state.folders.length > 0 || state.files.length > 0;

    if (isTable) {
      foldersSection.hidden = true;
      filesSection.hidden = true;
      tableWrap.hidden = !hasAnything;
      if (hasAnything) {
        const rows = [
          ...state.folders.map(makeFolderTableRow),
          ...state.files.map(makeTableRow),
        ];
        tableBody.replaceChildren(...rows);
      } else {
        tableBody.textContent = "";
      }
    } else {
      tableWrap.hidden = true;
      foldersSection.hidden = state.folders.length === 0;
      if (state.folders.length > 0) {
        $("lib-folders-count").textContent = String(state.folders.length);
        foldersGrid.replaceChildren(...state.folders.map(makeFolderCard));
      } else {
        foldersGrid.textContent = "";
      }

      filesSection.hidden = state.files.length === 0;
      filesHead.hidden = !state.filesHeading || state.files.length === 0;
      if (state.filesHeading && state.files.length > 0) {
        $("lib-files-title").textContent = state.filesHeading;
        $("lib-files-count").textContent = String(state.files.length);
      }

      const keep = new Set();
      const ordered = state.files.map((f) => {
        const id = f.path + "|" + f.mtime;
        keep.add(id);
        if (!lib.cards.has(id)) lib.cards.set(id, makeCard(f));
        const card = lib.cards.get(id);
        card.querySelector(".lib-meta").textContent = cardMeta(f, state.showFolderInMeta);
        const sel = lib.selected.has(f.path);
        card.classList.toggle("selected", sel);
        const chk = card.querySelector(".lib-check");
        if (chk) {
          chk.hidden = !selecting;
          chk.textContent = sel ? "✓" : "";
        }
        return card;
      });
      for (const [id] of lib.cards) if (!keep.has(id) && !lib.files.some((f) => f.path + "|" + f.mtime === id)) lib.cards.delete(id);
      grid.replaceChildren(...ordered);
    }

    const emptyEl = $("lib-empty");
    emptyEl.hidden = !lib.loaded || hasAnything;
    if (!hasAnything && lib.loaded) {
      if (state.inSubfolder && !state.hasQuery && lib.kind === "all") {
        emptyEl.textContent = t("library.emptyFolder");
      } else {
        emptyEl.textContent = (lib.files.length || lib.folders.length) ? t("library.noMatch") : t("library.empty");
      }
    }
  }

  function startCaptureDrag(e, f) {
    lib.dragPaths = lib.selected.has(f.path) ? [...lib.selected] : [f.path];
    document.body.classList.add("lib-dragging");
    e.dataTransfer.effectAllowed = "move";
    e.dataTransfer.setData("text/plain", lib.dragPaths.join("\n"));
  }

  function endCaptureDrag() {
    lib.dragPaths = null;
    document.body.classList.remove("lib-dragging");
  }

  function makeTableRow(f) {
    const tr = el("tr", lib.selected.has(f.path) ? "selected" : "");
    tr.draggable = true;
    tr.addEventListener("dragstart", (e) => startCaptureDrag(e, f));
    tr.addEventListener("dragend", endCaptureDrag);
    tr.append(
      el("td", "lib-t-name", f.name),
      el("td", "lib-t-folder", f.folder || "—"),
      (() => { const td = el("td"); td.appendChild(el("span", "lib-t-kind", f.kind.toUpperCase())); return td; })(),
      el("td", "lib-t-size", fmtBytes(f.bytes)),
      el("td", "lib-t-date", fmtDate(f.mtime)),
    );
    const acts = el("td", "lib-t-actions");
    const bOpen = el("button", "btn btn-ghost", t("library.open"));
    bOpen.type = "button";
    bOpen.addEventListener("click", (e) => { e.stopPropagation(); openCapture(false, f); });
    const bMove = el("button", "btn btn-ghost", t("library.move"));
    bMove.type = "button";
    bMove.addEventListener("click", (e) => { e.stopPropagation(); openMoveDialog([f.path]); });
    const bDel = el("button", "btn btn-ghost", t("library.delete"));
    bDel.type = "button";
    bDel.addEventListener("click", (e) => { e.stopPropagation(); deleteCapture(f, bDel); });
    acts.append(bOpen, bMove, bDel);
    tr.appendChild(acts);
    tr.addEventListener("click", (e) => {
      if (lib.selectMode || e.ctrlKey || e.metaKey) { toggleSelectPath(f.path); return; }
      openPreview(lib.files.find((x) => x.path === f.path) || f);
    });
    tr.addEventListener("contextmenu", (e) => {
      e.preventDefault();
      const cur = lib.files.find((x) => x.path === f.path) || f;
      openLibMenu(cur, tr, e.clientX, e.clientY, false);
    });
    return tr;
  }

  const cardMeta = (f, includeFolder = true) =>
    (includeFolder && f.folder ? f.folder + " · " : "") + fmtBytes(f.bytes) + " · " + fmtDate(f.mtime);

  function makeCard(f) {
    const b = el("button", "lib-card");
    b.type = "button";
    b.draggable = true;
    b.setAttribute("aria-label", f.name);
    const chk = el("span", "lib-check");
    chk.setAttribute("aria-hidden", "true");
    chk.hidden = true;
    const thumb = el("span", "lib-thumb");
    thumb.appendChild(mediaFor(f, false));
    const kind = el("span", "lib-kind", f.kind.toUpperCase());
    b.append(chk, thumb, kind, el("span", "lib-name", f.name), el("span", "lib-meta"));
    b.addEventListener("dragstart", (e) => startCaptureDrag(e, f));
    b.addEventListener("dragend", endCaptureDrag);
    b.addEventListener("click", (e) => {
      if (lib.selectMode || e.ctrlKey || e.metaKey) { toggleSelectPath(f.path); return; }
      openPreview(lib.files.find((x) => x.path === f.path) || f);
    });
    b.addEventListener("contextmenu", (e) => {
      e.preventDefault();
      const cur = lib.files.find((x) => x.path === f.path) || f;
      const r = b.getBoundingClientRect();
      const byKey = e.clientX === 0 && e.clientY === 0;
      openLibMenu(cur, b, byKey ? r.left + 12 : e.clientX, byKey ? r.top + 12 : e.clientY, byKey);
    });
    return b;
  }

  // ---- Workspace switcher (open any existing captures folder on disk) ----------------------------
  async function openWorkspaceDialog() {
    hideMsg("lib-ws-msg");
    $("lib-ws-dialog").showModal();
    try {
      lib.workspace = await api("GET", "/api/workspace");
      renderWorkspaceDialog();
    } catch (e) {
      showMsg("lib-ws-msg", e.message);
    }
    $("lib-ws-path").focus();
    $("lib-ws-path").select();
  }

  function renderWorkspaceDialog() {
    const ws = lib.workspace;
    if (!ws) return;
    $("lib-ws-path").value = ws.active || "";
    $("lib-ws-reset").disabled = !!ws.is_default;
    const list = $("lib-ws-recent");
    list.textContent = "";
    const recent = ws.recent || [];
    $("lib-ws-recent-empty").hidden = recent.length > 0;
    for (const item of recent) {
      const li = el("li", "ws-recent-item");
      const info = el("div", "ws-recent-info");
      info.append(
        el("span", "ws-recent-name", item.name + (item.exists ? "" : " (" + t("ws.recentMissing") + ")")),
        el("span", "ws-recent-path", item.path),
      );
      const bOpen = el("button", "btn btn-secondary btn-sm", t("library.open"));
      bOpen.type = "button";
      bOpen.disabled = !item.exists;
      bOpen.addEventListener("click", () => selectWorkspacePath(item.path, bOpen));
      const bRm = el("button", "btn btn-ghost btn-sm", "×");
      bRm.type = "button";
      bRm.title = t("ws.removeRecent");
      bRm.setAttribute("aria-label", t("ws.removeRecent"));
      bRm.addEventListener("click", () => removeRecentWorkspace(item.path, bRm));
      li.append(info, bOpen, bRm);
      list.appendChild(li);
    }
  }

  async function afterWorkspaceChanged(msgText) {
    lib.browseMode = "folders";
    lib.currentFolder = "";
    lib.selected.clear();
    lib.selectMode = false;
    lib.cards.clear();
    libPoll.key = "";
    await Promise.allSettled([loadLibrary(), klLoadSaved(), loadSystem()]);
    reportOk(msgText);
  }

  async function selectWorkspacePath(rawPath, busyBtn) {
    const path = String(rawPath || "").trim();
    if (!path) { showMsg("lib-ws-msg", t("ws.pathEmpty")); return; }
    hideMsg("lib-ws-msg");
    await kit.withBusy(busyBtn || $("lib-ws-submit"), async () => {
      try {
        lib.workspace = await api("POST", "/api/workspace/select", { path });
        if ($("lib-ws-dialog").open) $("lib-ws-dialog").close();
        await afterWorkspaceChanged(t("ws.switched", { path: lib.workspace.active }));
      } catch (e) {
        reportError("lib-ws-msg", e.message);
      }
    });
  }

  async function resetDefaultWorkspace(busyBtn) {
    await kit.withBusy(busyBtn || $("lib-ws-reset"), async () => {
      try {
        lib.workspace = await api("POST", "/api/workspace/select", { default: true });
        if ($("lib-ws-dialog").open) $("lib-ws-dialog").close();
        await afterWorkspaceChanged(t("ws.resetDone"));
      } catch (e) {
        reportError($("lib-ws-dialog").open ? "lib-ws-msg" : "lib-msg", e.message);
      }
    });
  }

  async function pickWorkspaceFolder() {
    hideMsg("lib-ws-msg");
    await kit.withBusy($("lib-ws-pick"), async () => {
      try {
        const r = await api("POST", "/api/workspace/pick", {});
        if (r && !r.cancelled && r.path) {
          $("lib-ws-path").value = r.path;
          $("lib-ws-path").focus();
        }
      } catch (e) {
        reportError("lib-ws-msg", e.message);
      }
    });
  }

  async function removeRecentWorkspace(path, btn) {
    await kit.withBusy(btn, async () => {
      try {
        const wasActive = lib.workspace && lib.workspace.active === path;
        lib.workspace = await api("POST", "/api/workspace/remove", { path });
        renderWorkspaceDialog();
        if (wasActive) await afterWorkspaceChanged(t("ws.resetDone"));
      } catch (e) {
        reportError("lib-ws-msg", e.message);
      }
    });
  }

  // ---- Folder CRUD (create, rename, delete to Recycle Bin) ---------------------------------------
  let folderDlgMode = "create";
  let folderDlgOld = "";

  function openFolderDialog(mode, oldName) {
    folderDlgMode = mode;
    folderDlgOld = oldName || "";
    $("lib-f-title").textContent = t(mode === "rename" ? "folder.renameTitle" : "folder.createTitle");
    $("lib-f-ok").textContent = t(mode === "rename" ? "library.rename" : "folder.create");
    const input = $("lib-f-input");
    input.value = mode === "rename" ? folderDlgOld : "";
    hideMsg("lib-f-msg");
    $("lib-folder-dialog").showModal();
    input.focus();
    input.select();
  }

  async function submitFolderDialog() {
    const name = $("lib-f-input").value.trim();
    if (!name) { showMsg("lib-f-msg", t("library.nameEmpty")); return; }
    await kit.withBusy($("lib-f-ok"), async () => {
      try {
        if (folderDlgMode === "rename") {
          const r = await api("POST", "/api/captures/folders/rename", { name: folderDlgOld, new_name: name });
          $("lib-folder-dialog").close();
          if (lib.currentFolder === folderDlgOld) lib.currentFolder = r.name || name;
          await loadLibrary();
          reportOk(t("folder.renamed", { name: r.name || name }));
        } else {
          const r = await api("POST", "/api/captures/folders", { name });
          $("lib-folder-dialog").close();
          lib.browseMode = "folders";
          lib.currentFolder = r.name || name;
          await loadLibrary();
          reportOk(t("folder.created", { name: r.name || name }));
        }
      } catch (e) {
        reportError("lib-f-msg", e.message);
      }
    });
  }

  async function deleteFolder(name, busyBtn) {
    if (!name) return;
    if (!confirm(t("folder.confirmDelete", { name }))) return;
    await kit.withBusy(busyBtn || $("lib-folder-delete"), async () => {
      try {
        await api("DELETE", "/api/captures/folders?name=" + encodeURIComponent(name));
        if (lib.currentFolder === name) lib.currentFolder = "";
        lib.selected.clear();
        await loadLibrary();
        reportOk(t("folder.deleted", { name }));
      } catch (e) {
        reportError("lib-msg", e.message);
      }
    });
  }

  // ---- Move captures (modal + drag-and-drop) -----------------------------------------------------
  let movingPaths = [];

  function openMoveDialog(paths) {
    if (!paths || !paths.length) return;
    movingPaths = paths.slice();
    $("lib-m-summary").textContent = paths.length === 1
      ? t("library.moveSummaryOne", { name: baseName(paths[0]) })
      : t("library.moveSummaryMany", { n: paths.length });
    const sel = $("lib-m-select");
    sel.textContent = "";
    const oRoot = el("option", "", t("library.rootFolder"));
    oRoot.value = "";
    sel.appendChild(oRoot);
    for (const fld of lib.folders) {
      const o = el("option", "", fld.name);
      o.value = fld.name;
      sel.appendChild(o);
    }
    const oNew = el("option", "", t("library.moveNewOption"));
    oNew.value = "__new__";
    sel.appendChild(oNew);
    const otherFolder = lib.folders.find((fld) => fld.name !== lib.currentFolder);
    sel.value = otherFolder ? otherFolder.name : (lib.currentFolder ? "" : "__new__");
    $("lib-m-new").value = "";
    $("lib-m-new-wrap").hidden = sel.value !== "__new__";
    hideMsg("lib-m-msg");
    $("lib-move-dialog").showModal();
    if (sel.value === "__new__") $("lib-m-new").focus();
    else sel.focus();
  }

  async function moveFilesToFolder(paths, folder, create, busyBtn, errId) {
    const run = async () => {
      try {
        const res = await api("POST", "/api/captures/move", { paths, folder, create });
        const movedCount = (res.moved || []).length;
        const errs = res.errors || [];
        if (errs.length && !movedCount) {
          reportError(errId || "lib-msg", errs[0].error || t("err.tool"));
          return false;
        }
        if ($("lib-move-dialog").open) $("lib-move-dialog").close();
        if ($("lib-dialog").open && lib.current && paths.includes(lib.current.path)) $("lib-dialog").close();
        lib.selected.clear();
        await loadLibrary();
        if (movedCount > 0) {
          reportOk(t("library.moved", { n: movedCount, folder: folder || t("library.rootFolder") }));
        } else {
          kit.toast(t("library.movedSkipped"), "info");
        }
        return true;
      } catch (e) {
        reportError(errId || "lib-msg", e.message);
        return false;
      }
    };
    return busyBtn ? kit.withBusy(busyBtn, run) : run();
  }

  async function submitMoveDialog() {
    const sel = $("lib-m-select").value;
    let folder = sel;
    let create = false;
    if (sel === "__new__") {
      folder = $("lib-m-new").value.trim();
      if (!folder) { showMsg("lib-m-msg", t("library.nameEmpty")); return; }
      create = true;
    }
    await moveFilesToFolder(movingPaths, folder, create, $("lib-m-ok"), "lib-m-msg");
  }

  // ---- Auto-organize / split files into folders --------------------------------------------------
  async function openOrganizeDialog() {
    hideMsg("lib-o-msg");
    $("lib-organize-dialog").showModal();
    await previewOrganize();
  }

  async function previewOrganize() {
    const box = $("lib-o-preview");
    box.textContent = t("org.loading");
    $("lib-o-apply").disabled = true;
    hideMsg("lib-o-msg");
    try {
      const mode = $("lib-o-mode").value;
      const includeSub = $("lib-o-sub").checked;
      const body = { mode, include_subfolders: includeSub, dry_run: true };
      if (lib.selected.size > 0) body.paths = [...lib.selected];
      const res = await api("POST", "/api/captures/organize", body);
      box.textContent = "";
      const total = res.total || 0;
      if (!total) {
        box.appendChild(el("p", "hint", t("org.empty")));
        $("lib-o-apply").disabled = true;
        return;
      }
      const counts = res.folder_counts || {};
      const folderNames = Object.keys(counts).sort();
      box.appendChild(el("p", "", t("org.summary", { n: total, folders: folderNames.length })));
      const pills = el("div", "org-summary-chips");
      for (const fn of folderNames) {
        pills.appendChild(el("span", "org-folder-pill", fn + "/ (" + counts[fn] + ")"));
      }
      box.appendChild(pills);
      const ul = el("ul", "org-plan-list");
      const plan = res.plan || [];
      const limit = Math.min(plan.length, 12);
      for (let i = 0; i < limit; i++) {
        ul.appendChild(el("li", "", plan[i].from + " → " + plan[i].to));
      }
      if (plan.length > limit) ul.appendChild(el("li", "hint", t("org.more", { n: plan.length - limit })));
      box.appendChild(ul);
      $("lib-o-apply").disabled = false;
    } catch (e) {
      box.textContent = "";
      showMsg("lib-o-msg", e.message);
    }
  }

  async function applyOrganize() {
    await kit.withBusy($("lib-o-apply"), async () => {
      try {
        const mode = $("lib-o-mode").value;
        const includeSub = $("lib-o-sub").checked;
        const body = { mode, include_subfolders: includeSub, dry_run: false };
        if (lib.selected.size > 0) body.paths = [...lib.selected];
        const res = await api("POST", "/api/captures/organize", body);
        $("lib-organize-dialog").close();
        lib.selected.clear();
        lib.selectMode = false;
        lib.browseMode = "folders";
        lib.currentFolder = "";
        await loadLibrary();
        reportOk(t("org.done", { n: res.total || 0 }));
      } catch (e) {
        reportError("lib-o-msg", e.message);
      }
    });
  }

  // ---- The right-click menu of a Library card. One menu for the page, placed at the pointer and kept
  // inside the window; arrow keys move, Escape / a click elsewhere / scrolling close it.
  const libMenu = { file: null, card: null, openedAt: 0 };

  function openLibMenu(f, card, x, y, byKey) {
    const m = $("lib-menu");
    libMenu.file = f;
    libMenu.card = card;
    libMenu.openedAt = performance.now();
    m.hidden = false;
    const w = m.offsetWidth, h = m.offsetHeight;
    m.style.left = Math.max(4, Math.min(x, window.innerWidth - w - 4)) + "px";
    m.style.top = Math.max(4, Math.min(y, window.innerHeight - h - 4)) + "px";
    const first = m.querySelector("[role=menuitem]");
    if (byKey) first.focus(); else m.focus({ preventScroll: true });
  }

  function closeLibMenu(refocus) {
    const m = $("lib-menu");
    if (m.hidden) return;
    m.hidden = true;
    if (refocus && libMenu.card && libMenu.card.isConnected) libMenu.card.focus();
  }

  async function libMenuAction(act) {
    const f = libMenu.file;
    closeLibMenu(act !== "rename" && act !== "move" && act !== "delete" && act !== "view");
    if (!f) return;
    if (act === "view") openPreview(f);
    else if (act === "open" || act === "reveal") await openCapture(act === "reveal", f);
    else if (act === "move") openMoveDialog(lib.selected.has(f.path) ? [...lib.selected] : [f.path]);
    else if (act === "rename") openRename(f);
    else if (act === "delete") await deleteCapture(f);
    else if (act === "download") {
      const a = el("a");
      a.href = captureUrl(f.path);
      a.download = f.name;
      document.body.appendChild(a);
      a.click();
      a.remove();
    } else if (act === "copy") {
      const abs = (lib.root.replace(/[\\/]+$/, "") + "\\" + f.path.replace(/\//g, "\\"));
      if (await copyText(abs)) { hideMsg("lib-msg"); reportOk(t("library.copied", { path: abs })); }
      else reportError("lib-msg", t("library.copyFailed"));
    }
  }

  function wireLibMenu() {
    const m = $("lib-menu");
    // On <body>: inside the tab panel, its slide-in transform would make position: fixed relative to it.
    document.body.appendChild(m);
    m.tabIndex = -1;
    m.addEventListener("click", (e) => {
      const b = e.target.closest("[data-act]");
      if (b) libMenuAction(b.dataset.act);
    });
    m.addEventListener("keydown", (e) => {
      const items = [...m.querySelectorAll("[role=menuitem]")];
      const i = items.indexOf(document.activeElement);
      if (e.key === "Escape") { e.preventDefault(); closeLibMenu(true); }
      else if (e.key === "ArrowDown") { e.preventDefault(); items[(i + 1) % items.length].focus(); }
      else if (e.key === "ArrowUp") { e.preventDefault(); items[(i - 1 + items.length) % items.length].focus(); }
      else if (e.key === "Home") { e.preventDefault(); items[0].focus(); }
      else if (e.key === "End") { e.preventDefault(); items[items.length - 1].focus(); }
      else if (e.key === "Tab") closeLibMenu(false);
    });
    document.addEventListener("pointerdown", (e) => { if (!m.hidden && !m.contains(e.target)) closeLibMenu(false); }, true);
    // The window losing focus closes it, except right after it opened (some right-clicks blur the page).
    window.addEventListener("blur", () => { if (performance.now() - libMenu.openedAt > 400) closeLibMenu(false); });
    window.addEventListener("resize", () => closeLibMenu(false));
    document.addEventListener("scroll", () => closeLibMenu(false), true);
  }

  // ---- Rename: the name without its extension is edited; the extension stays (the server refuses
  // another kind). A name already taken, or one Windows forbids, is reported in the dialog.
  let renaming = null;

  function openRename(f) {
    renaming = f;
    const dot = f.name.lastIndexOf(".");
    const input = $("lib-r-input");
    input.value = dot > 0 ? f.name.slice(0, dot) : f.name;
    $("lib-r-ext").textContent = dot > 0 ? f.name.slice(dot) : "";
    hideMsg("lib-r-msg");
    $("lib-rename").showModal();
    input.focus();
    input.select();
  }

  async function submitRename() {
    const f = renaming;
    if (!f) return;
    const base = $("lib-r-input").value.trim();
    const name = base + $("lib-r-ext").textContent;
    if (!base) { showMsg("lib-r-msg", t("library.nameEmpty")); return; }
    if (name === f.name) { $("lib-rename").close(); return; }
    await kit.withBusy($("lib-r-ok"), async () => {
      try {
        const r = await api("POST", "/api/captures/rename", { path: f.path, name });
        $("lib-rename").close();
        reportOk(t("library.renamed", { name }), f.name + " → " + name);
        await loadLibrary();
        if (lib.current && lib.current.path === f.path) {
          const nf = lib.files.find((x) => x.path === r.path);
          if (nf) openPreview(nf);
        }
      } catch (e) {
        reportError("lib-r-msg", e.message);
      }
    });
  }

  // <img> for pictures, <video muted> for mp4 (with controls in the preview).
  function mediaFor(f, preview) {
    if (f.kind === "mp4") {
      const v = el("video");
      v.muted = true;
      v.preload = "metadata";
      v.playsInline = true;
      if (preview) { v.controls = true; v.autoplay = true; v.loop = true; }
      v.src = captureUrl(f.path);
      return v;
    }
    const img = el("img");
    img.alt = preview ? f.name : "";
    if (!preview) img.loading = "lazy";
    img.src = captureUrl(f.path);
    return img;
  }

  function openPreview(f) {
    lib.current = f;
    const d = $("lib-dialog");
    $("lib-d-title").textContent = f.name;
    $("lib-d-media").replaceChildren(mediaFor(f, true));
    $("lib-d-meta").textContent = f.kind.toUpperCase() + " · " + cardMeta(f);
    hideMsg("lib-d-msg");
    if (!d.open) d.showModal();
  }

  // For the preview's file, or `file` from the right-click menu; messages go where the user is looking.
  const libMsgBox = () => ($("lib-dialog").open ? "lib-d-msg" : "lib-msg");

  async function openCapture(reveal, file) {
    const f = file || lib.current;
    if (!f) return;
    try {
      await api("POST", "/api/captures/open", { path: f.path, reveal });
      hideMsg(libMsgBox());
      reportOk(reveal ? t("library.revealed") : t("library.opened"),
        (reveal ? t("library.reveal") : t("library.open")) + ": " + f.name, "info");
    } catch (e) {
      reportError(libMsgBox(), e.message);
    }
  }

  // button: the preview's Delete (spins while the file goes to the Recycle Bin); none from the menu.
  async function deleteCapture(file, button) {
    const f = file || lib.current;
    if (!f || !confirm(t("library.confirmDelete", { name: f.name }))) return;
    const run = async () => {
      try {
        await api("DELETE", "/api/captures?path=" + encodeURIComponent(f.path));
        if ($("lib-dialog").open && lib.current && lib.current.path === f.path) $("lib-dialog").close();
        reportOk(t("library.deleted", { name: f.name }));
        await loadLibrary();
      } catch (e) {
        reportError(libMsgBox(), e.message);
      }
    };
    if (button) await kit.withBusy(button, run);
    else await run();
  }

  // A saved file (absolute path from a tool) as a link that opens it in the Library.
  function libraryLink(abs) {
    const a = el("a", "file-link", abs.split(/[\\/]/).pop());
    a.href = "#library";
    a.title = abs;
    a.addEventListener("click", (e) => { e.preventDefault(); showInLibrary(abs); });
    return a;
  }

  async function showInLibrary(abs) {
    await loadLibrary();
    selectTab("library");
    const norm = (s) => s.replace(/\//g, "\\").toLowerCase();
    const root = norm(lib.root).replace(/\\+$/, "");
    const a = norm(abs);
    if (!root || !a.startsWith(root + "\\")) { showMsg("lib-msg", t("library.notInFolder", { path: abs })); return; }
    const rel = a.slice(root.length + 1).replace(/\\/g, "/");
    const f = lib.files.find((x) => x.path.toLowerCase() === rel);
    if (f) { if (f.folder) openLibFolder(f.folder); openPreview(f); }
    else showMsg("lib-msg", t("library.notInFolder", { path: abs }));
  }

  // ==== Settings ==================================================================================
  const VARIABLES = ["A", "B", "C", "D", "E", "F", "x", "y", "z", "M"];
  const settingsState = { payload: null, restartOffered: false };

  async function loadSettings() {
    try {
      settingsState.payload = await api("GET", "/api/settings");
      renderSettings();
      renderLcdStatus();
    } catch (e) {
      showBanner("set-readonly", e.message);
    }
  }

  function showBanner(id, text) {
    $(id).textContent = text;
    $(id).hidden = !text;
  }

  const getPath = (obj, path) => path.split(".").reduce((o, k) => (o && typeof o === "object" ? o[k] : undefined), obj);
  const fieldId = (path) => "set-" + path.replace(/[^A-Za-z0-9]/g, "-");

  function renderSettings() {
    const p = settingsState.payload;
    if (!p) return;
    const notes = p.notes || {};
    const problems = [];
    if (!p.writable && notes.readonly) problems.push(t("settings.readonly", { reason: notes.readonly }));
    if (p.error) problems.push(t("settings.fileError", { error: p.error }));
    showBanner("set-readonly", problems.join(" "));
    $("set-notice").textContent = t("settings.mcpNotice");
    $("set-file").textContent = t(p.found ? "settings.file" : "settings.fileMissing", { file: p.file });
    $("set-restart").hidden = !settingsState.restartOffered;

    const focused = document.activeElement && document.activeElement.id;
    const form = $("set-form");
    form.textContent = "";
    buildSettingsGroup(form, p.defaults || {}, "");
    if (focused && $(focused)) $(focused).focus();
  }

  function tMaybe(key) {
    const dict = I18N[lang] || I18N.vi;
    if (key in dict) return dict[key];
    if (key in I18N.vi) return I18N.vi[key];
    return "";
  }

  // One fieldset per group, one field per setting, in the defaults' order.
  function buildSettingsGroup(parent, defaults, prefix) {
    for (const key of Object.keys(defaults)) {
      const path = prefix + key;
      const def = defaults[key];
      if (def && typeof def === "object" && path !== "recall.preset") {
        const fs = el("fieldset", "set-group");
        const legend = el("legend", "set-legend");
        const title = tMaybe("set.group." + path);
        if (title) {
          legend.append(el("span", "set-legend-title", title), el("code", "set-key-tag", path));
        } else {
          legend.textContent = key;
        }
        fs.appendChild(legend);
        buildSettingsGroup(fs, def, path + ".");
        parent.appendChild(fs);
      } else {
        parent.appendChild(settingField(path, key, def));
      }
    }
  }

  function settingField(path, key, def) {
    const p = settingsState.payload;
    const value = getPath(p.settings, path);
    const choices = (p.choices || {})[path];
    const help = tMaybe("set.help." + path) || ((p.notes || {}).help || {})[path];
    const title = tMaybe("set.name." + path);
    const id = fieldId(path);
    const wrap = el("div", "set-field");
    wrap.dataset.path = path;
    const label = el("label", "set-label");
    label.htmlFor = id;
    if (title) {
      label.append(el("span", "set-title", title), el("code", "set-key", path));
    } else {
      label.textContent = key;
    }
    let control;
    if (path === "recall.preset") {
      control = presetEditor(id, value || {});
    } else if (choices) {
      control = el("select");
      for (const c of choices) {
        const o = el("option", "", c);
        o.value = c;
        control.appendChild(o);
      }
      control.value = value;
      control.addEventListener("change", () => patchSetting(path, control.value));
    } else if (typeof def === "boolean") {
      control = el("input");
      control.type = "checkbox";
      control.checked = !!value;
      control.addEventListener("change", () => patchSetting(path, control.checked));
    } else {
      control = el("input");
      control.type = "text";
      control.value = value == null ? "" : String(value);
      control.spellcheck = false;
      control.addEventListener("change", () => patchSetting(path, control.value));
    }
    if (path !== "recall.preset") control.id = id;
    const helpEl = help ? el("p", "hint", help) : null;
    if (helpEl) {
      helpEl.id = id + "-help";
      if (path !== "recall.preset") control.setAttribute("aria-describedby", helpEl.id);
    }
    const err = el("p", "msg field-error");
    err.setAttribute("role", "alert");
    err.hidden = true;
    const reset = el("button", "btn btn-ghost btn-sm", t("settings.reset"));
    reset.type = "button";
    reset.setAttribute("aria-label", t("settings.resetFor", { name: path }));
    reset.disabled = JSON.stringify(value) === JSON.stringify(def);
    reset.addEventListener("click", () => patchSetting(path, def));
    if (!p.writable) {
      for (const c of [control, ...control.querySelectorAll("input, select, button")]) c.disabled = true;
      reset.disabled = true;
    }
    const head = el("div", "set-head");
    head.append(label, reset);
    wrap.append(head, control);
    if (helpEl) wrap.appendChild(helpEl);
    wrap.appendChild(err);
    return wrap;
  }

  // recall.preset: rows of variable / number, saved as one object.
  function presetEditor(id, preset) {
    const box = el("div", "preset");
    box.id = id;
    box.setAttribute("role", "group");
    const rows = el("div", "preset-rows");
    const addRow = (name, num) => {
      const row = el("div", "row preset-row");
      const sel = el("select");
      sel.setAttribute("aria-label", t("settings.presetVariable"));
      for (const v of VARIABLES) {
        const o = el("option", "", v);
        o.value = v;
        sel.appendChild(o);
      }
      sel.value = name;
      const input = el("input");
      input.type = "number";
      input.step = "any";
      input.value = num;
      input.setAttribute("aria-label", t("settings.presetValue"));
      const del = el("button", "btn btn-ghost btn-sm", t("settings.presetRemove"));
      del.type = "button";
      del.addEventListener("click", () => row.remove());
      row.append(sel, input, del);
      rows.appendChild(row);
    };
    for (const [k, v] of Object.entries(preset)) addRow(k, v);
    const add = el("button", "btn btn-sm", t("settings.presetAdd"));
    add.type = "button";
    add.addEventListener("click", () => addRow(VARIABLES.find((v) => !(v in collect(true))) || "A", 0));
    const save = el("button", "btn btn-sm btn-primary", t("settings.presetSave"));
    save.type = "button";
    // The rows as an object; null (after showing why) when a number is missing or a name repeats.
    const collect = (quiet) => {
      const out = {};
      for (const row of rows.children) {
        const [sel, input] = row.querySelectorAll("select, input");
        if (!quiet && (input.value.trim() === "" || !Number.isFinite(Number(input.value)))) {
          fieldError("recall.preset", t("settings.presetNumber", { name: sel.value }));
          return null;
        }
        if (!quiet && sel.value in out) {
          fieldError("recall.preset", t("settings.presetTwice", { name: sel.value }));
          return null;
        }
        out[sel.value] = Number(input.value);
      }
      return out;
    };
    save.addEventListener("click", () => {
      const value = collect(false);
      if (value) patchSetting("recall.preset", value);
    });
    const buttons = el("div", "row");
    buttons.append(add, save);
    box.append(rows, buttons);
    return box;
  }

  function fieldError(path, text) {
    const wrap = $("set-form").querySelector('.set-field[data-path="' + CSS.escape(path) + '"]');
    if (!wrap) return;
    const err = wrap.querySelector(".field-error");
    err.textContent = text;
    err.hidden = !text;
  }

  async function patchSetting(path, value) {
    fieldError(path, "");
    try {
      settingsState.payload = await api("PATCH", "/api/settings", { path, value });
      if (path === "captures_dir") settingsState.restartOffered = true;
      if (path === "language.captions" && !storedLang()) setLang(value, false);
      renderSettings();
      renderLcdStatus();
      reportOk(t("settings.saved", { name: path }));
    } catch (e) {
      renderSettings();  // the control shows the stored value again
      // The comments refusal concerns the whole file: a banner, as when the page loads.
      if (/has comments/.test(e.message)) showBanner("set-readonly", t("settings.readonly", { reason: e.message }));
      fieldError(path, e.message);
      kit.toast(path + ": " + e.message, "bad");
      kit.log.add(t("log.error", { error: path + ": " + e.message }), "bad");
    }
  }

  // POST /api/server/restart, then wait for the successor (same port and session when it can). From
  // Settings (after a captures_dir change) or the "old build" banner; the button spins meanwhile.
  async function restartServer(button) {
    if (!confirm(t("settings.restartConfirm") + workWarning())) return;
    await kit.withBusy(button, async () => {
      try {
        await api("POST", "/api/server/restart");
      } catch (e) {
        reportError(null, e.message);
        return;
      }
      // Sticky until the page reloads; dismissed (a click dismisses a toast) when it does not.
      const waiting = kit.toast(t("settings.restarting"), "info", { timeout: 0 });
      const dropWaiting = () => { if (waiting && waiting.isConnected) waiting.click(); };
      kit.log.add(t("settings.restarting"), "info");
      closeLcdStream();
      const deadline = Date.now() + 60000;
      await new Promise((r) => setTimeout(r, 1500));
      while (Date.now() < deadline) {
        try {
          const r = await fetch("/api/ping", { cache: "no-store", credentials: "same-origin" });
          if (r.ok) { location.reload(); await new Promise(() => {}); }  // keeps spinning until the reload
          if (r.status === 401) { dropWaiting(); setFatal("session"); return; }
        } catch (e) { /* not up yet */ }
        await new Promise((r) => setTimeout(r, 1000));
      }
      dropWaiting();
      kit.toast(t("settings.restartLost"), "bad", { timeout: 0 });
      showBanner("set-readonly", t("settings.restartLost"));
    });
  }

  // ==== AI ========================================================================================
  const ai = { agents: [], history: [], historyLoaded: false, runId: null, source: null, resume: "", resumeAgent: "", running: false, endedRun: null, shown: null, shownText: "", startedAt: 0, timer: 0, status: "ready", view: "rendered", rawText: "", attachments: [] };

  function setAiView(mode) {
    ai.view = mode === "raw" ? "raw" : "rendered";
    const isRaw = ai.view === "raw";
    $("ai-view-rendered").setAttribute("aria-pressed", String(!isRaw));
    $("ai-view-raw").setAttribute("aria-pressed", String(isRaw));
    $("ai-log").hidden = isRaw;
    $("ai-log-raw").hidden = !isRaw;
    if (isRaw) $("ai-log-raw").textContent = ai.rawText || t("ai.logPlaceholder");
  }

  function appendAiRaw(text, newline) {
    if (!text) return;
    if (newline && ai.rawText && !ai.rawText.endsWith("\n")) ai.rawText += "\n";
    ai.rawText += text;
    if (ai.view === "raw") {
      const box = $("ai-log-raw");
      const atEnd = box.scrollHeight - box.scrollTop - box.clientHeight < 40;
      box.textContent = ai.rawText;
      if (atEnd) box.scrollTop = box.scrollHeight;
    }
  }

  // Safe DOM-only Markdown renderer (no innerHTML): headings, fenced code, lists, bold, italic, inline code.
  function appendInlineMd(parent, text) {
    const re = /(`[^`]+`|\*\*[^*]+\*\*|\*[^*\n]+\*)/g;
    let last = 0;
    let m;
    while ((m = re.exec(text)) !== null) {
      if (m.index > last) parent.appendChild(document.createTextNode(text.slice(last, m.index)));
      const tok = m[0];
      if (tok.startsWith("`")) parent.appendChild(el("code", "", tok.slice(1, -1)));
      else if (tok.startsWith("**")) parent.appendChild(el("strong", "", tok.slice(2, -2)));
      else parent.appendChild(el("em", "", tok.slice(1, -1)));
      last = m.index + tok.length;
    }
    if (last < text.length) parent.appendChild(document.createTextNode(text.slice(last)));
  }

  function renderMarkdown(text) {
    const root = el("div", "md-view");
    const lines = String(text || "").replace(/\r\n/g, "\n").split("\n");
    let i = 0;
    while (i < lines.length) {
      const line = lines[i];
      if (/^```/.test(line.trim())) {
        const code = [];
        i++;
        while (i < lines.length && !/^```/.test(lines[i].trim())) { code.push(lines[i]); i++; }
        if (i < lines.length) i++;
        const pre = el("pre");
        pre.appendChild(el("code", "", code.join("\n")));
        root.appendChild(pre);
        continue;
      }
      const hm = /^(#{1,4})\s+(.+)$/.exec(line.trim());
      if (hm) {
        const h = el(hm[1].length <= 2 ? "h3" : "h4");
        appendInlineMd(h, hm[2]);
        root.appendChild(h);
        i++;
        continue;
      }
      if (/^\s*[-*]\s+/.test(line)) {
        const ul = el("ul");
        while (i < lines.length && /^\s*[-*]\s+/.test(lines[i])) {
          const li = el("li");
          appendInlineMd(li, lines[i].replace(/^\s*[-*]\s+/, ""));
          ul.appendChild(li);
          i++;
        }
        root.appendChild(ul);
        continue;
      }
      if (/^\s*\d+\.\s+/.test(line)) {
        const ol = el("ol");
        while (i < lines.length && /^\s*\d+\.\s+/.test(lines[i])) {
          const li = el("li");
          appendInlineMd(li, lines[i].replace(/^\s*\d+\.\s+/, ""));
          ol.appendChild(li);
          i++;
        }
        root.appendChild(ol);
        continue;
      }
      if (!line.trim()) { i++; continue; }
      const p = el("p");
      const para = [];
      while (i < lines.length && lines[i].trim() && !/^```/.test(lines[i].trim()) &&
             !/^#{1,4}\s+/.test(lines[i].trim()) && !/^\s*([-*]|\d+\.)\s+/.test(lines[i])) {
        para.push(lines[i]);
        i++;
      }
      para.forEach((pl, idx) => {
        if (idx) p.appendChild(document.createElement("br"));
        appendInlineMd(p, pl);
      });
      root.appendChild(p);
    }
    return root;
  }

  function renderAttachments() {
    const box = $("ai-attachments");
    box.hidden = !ai.attachments.length;
    const nodes = ai.attachments.map((att, idx) => {
      const chip = el("span", "ai-att-chip");
      if (att.thumb) {
        const img = el("img", "ai-att-thumb");
        img.src = att.thumb;
        img.alt = "";
        chip.appendChild(img);
      }
      chip.append(
        el("span", "ai-att-name", att.name),
        el("span", "ai-att-size", fmtBytes(att.bytes)),
      );
      const rm = el("button", "ai-att-rm", "×");
      rm.type = "button";
      rm.setAttribute("aria-label", t("ai.attachRemove", { name: att.name }));
      rm.addEventListener("click", () => {
        if (att.thumb) URL.revokeObjectURL(att.thumb);
        ai.attachments.splice(idx, 1);
        renderAttachments();
      });
      chip.appendChild(rm);
      return chip;
    });
    box.replaceChildren(...nodes);
  }

  async function uploadAiFiles(fileList) {
    const CHUNK = 512 * 1024;  // stays safely under the server's 1 MB request body cap
    hideMsg("ai-msg");
    for (const file of Array.from(fileList || [])) {
      const name = file.name || ("paste-" + Date.now() + ".png");
      let uploadId = "";
      let resp = null;
      try {
        for (let offset = 0; offset === 0 || offset < file.size; offset += CHUNK) {
          const slice = file.slice(offset, offset + CHUNK);
          const q = "name=" + encodeURIComponent(name) + (uploadId ? "&id=" + encodeURIComponent(uploadId) + "&append=1" : "");
          const r = await fetch("/api/ai/upload?" + q, {
            method: "POST",
            headers: { "X-FX-Request": "1", "Content-Type": "application/octet-stream" },
            body: slice,
          });
          const d = await r.json().catch(() => ({}));
          if (!r.ok) throw new Error(d.error || ("HTTP " + r.status));
          uploadId = d.id;
          resp = d;
        }
        if (resp) {
          const thumb = file.type && file.type.startsWith("image/") ? URL.createObjectURL(file) : "";
          ai.attachments.push({ id: resp.id, name: resp.name, path: resp.path, bytes: resp.bytes, thumb });
          renderAttachments();
          kit.toast(t("ai.attachAdded", { name: resp.name }), "ok");
        }
      } catch (e) {
        reportError("ai-msg", name + ": " + e.message);
      }
    }
  }

  function setAiStatus(status) {
    ai.status = status || "ready";
    const pill = $("ai-status-pill");
    if (!pill) return;
    pill.dataset.status = ai.status;
    pill.dataset.i18n = "ai.status." + ai.status;
    pill.textContent = t("ai.status." + ai.status);
    $("ai-spinner").hidden = ai.status !== "running";
  }

  function startAiTimer() {
    stopAiTimer();
    ai.startedAt = Date.now();
    const tick = () => {
      const s = Math.max(0, Math.floor((Date.now() - ai.startedAt) / 1000));
      const m = Math.floor(s / 60);
      $("ai-elapsed").textContent = m + ":" + String(s % 60).padStart(2, "0");
    };
    tick();
    ai.timer = setInterval(tick, 1000);
  }

  function stopAiTimer() {
    if (ai.timer) clearInterval(ai.timer);
    ai.timer = 0;
  }

  function activeSkillInPrompt() {
    const m = /^\/(fx-[a-z-]+)(?:\s|$)/i.exec(($("ai-prompt").value || "").trimStart());
    return m ? m[1].toLowerCase() : "";
  }

  function updateSkillHint(hoverSkill) {
    const active = activeSkillInPrompt();
    const shown = hoverSkill || active;
    const hint = $("ai-skill-hint");
    if (hint) {
      const key = shown ? "ai.skillHint." + shown : "ai.skillHint.default";
      hint.dataset.i18n = key;
      hint.textContent = t(key);
    }
    for (const b of document.querySelectorAll("#ai-skill-chips [data-skill]")) {
      b.setAttribute("aria-pressed", String(b.dataset.skill === active));
      b.title = t("ai.skillHint." + b.dataset.skill);
    }
  }

  function insertSkillChip(skill) {
    const ta = $("ai-prompt");
    const prefix = "/" + skill + " ";
    const cur = ta.value;
    if (cur.startsWith(prefix)) { ta.focus(); updateSkillHint(); return; }
    ta.value = prefix + cur.replace(/^\/fx-[a-z-]+\s+/i, "");
    ta.focus();
    ta.selectionStart = ta.selectionEnd = ta.value.length;
    updateSkillHint();
  }

  async function copyAiLog() {
    const text = (ai.rawText || $("ai-log").innerText || "").trim();
    if (!text) { kit.toast(t("ai.logEmpty"), "info"); return; }
    try {
      await navigator.clipboard.writeText(text);
      kit.toast(t("ai.logCopied"), "ok");
    } catch (e) {
      kit.toast(t("library.copyFailed"), "bad");
    }
  }

  // refresh: detect the agents again (version, sign-in), not the server's cached answer.
  async function loadAgents(refresh) {
    try {
      const d = await api("GET", "/api/agents" + (refresh ? "?refresh=1" : ""));
      ai.agents = d.agents || [];
      renderAgents();
      if (d.running && !ai.runId) attachRun(d.running);
    } catch (e) {
      showMsg("ai-msg", e.message);
    }
  }

  async function loadHistory() {
    try {
      ai.history = (await api("GET", "/api/ai/history")).runs || [];
      ai.historyLoaded = true;
    } catch (e) {
      showMsg("ai-msg", e.message);
    }
    renderHistory();
  }

  // An agent's state for its pill: not installed / not available (reason) / signed out / signed in /
  // sign-in unknown; "" when the server does not report sign-in at all (an older server).
  function agentState(a) {
    if (!a.available) return a.exe ? "unavailable" : "notInstalled";
    if (a.signed_in === false) return "signedOut";
    if (a.signed_in === true) return "signedIn";
    return "signed_in" in a ? "unknown" : "";
  }
  const PILL_KIND = { notInstalled: "bad", unavailable: "bad", signedOut: "warn", signedIn: "ok", unknown: "plain", "": "ok" };
  const signedOutText = (a) => (a.login_hint ? t("ai.signedOut", { agent: a.name, cmd: a.login_hint }) : t("ai.signedOutNoCmd", { agent: a.name }));

  function renderAgents() {
    const sel = $("ai-agent");
    const before = sel.value;
    sel.textContent = "";
    const pills = [];
    for (const a of ai.agents) {
      const state = agentState(a);
      const o = el("option", "", a.name + (a.version ? " (" + a.version + ")" : ""));
      o.value = a.name;
      if (!a.available) {
        o.disabled = true;
        o.textContent = a.name + " — " + t("ai.unavailable", { reason: a.reason || "" });
      } else if (state === "signedOut") {
        o.textContent += " — " + t("ai.pill.signedOut");
      }
      sel.appendChild(o);

      const pill = el("li", "ai-pill");
      pill.dataset.kind = PILL_KIND[state];
      const flag = el("span", "flag");
      flag.setAttribute("aria-hidden", "true");
      pill.append(flag, el("span", "ai-pill-name", a.name));
      if (state) pill.appendChild(el("span", "ai-pill-state", t("ai.pill." + state)));
      if (a.version && a.available) pill.appendChild(el("span", "ai-pill-ver", a.version));
      pill.title = !a.available ? t("ai.unavailable", { reason: a.reason || "" })
        : state === "signedOut" && a.login_hint ? t("ai.loginHint", { cmd: a.login_hint })
        : state === "signedIn" && a.auth_method ? String(a.auth_method) : "";
      pills.push(pill);
    }
    $("ai-pills").replaceChildren(...pills);
    // Prefer agy (Antigravity CLI) by default when ready, else the first usable agent.
    const usable = ai.agents.filter((a) => a.available).map((a) => a.name);
    const ready = ai.agents.filter((a) => a.available && a.signed_in !== false).map((a) => a.name);
    const preferred = ready.includes("agy") ? "agy" : (ready[0] || (usable.includes("agy") ? "agy" : usable[0]) || "");
    sel.value = usable.includes(before) ? before : preferred;
    syncAgentSeg();
    renderModels();
    renderRunState();
  }

  function syncAgentSeg() {
    const cur = $("ai-agent").value;
    for (const b of document.querySelectorAll("#ai-agent-seg [data-agent]")) {
      const info = ai.agents.find((a) => a.name === b.dataset.agent);
      b.setAttribute("aria-pressed", String(b.dataset.agent === cur));
      b.disabled = !!(info && !info.available);
    }
  }

  const AGY_LEVEL_RE = /^(.+?)\s*\((low|medium|high|xhigh)\)$/i;
  const EFFORT_ORDER = ["low", "medium", "high", "xhigh"];
  let aiModelGroups = new Map();  // key -> { label, id?, levels?: Map(level -> id) }

  function renderModels() {
    const sel = $("ai-model");
    const before = sel.value;
    const cur = ai.agents.find((a) => a.name === $("ai-agent").value);
    const list = (cur && Array.isArray(cur.models)) ? cur.models : [];
    aiModelGroups = new Map();
    sel.textContent = "";
    const def = el("option", "", t("ai.modelPlaceholder"));
    def.value = "";
    sel.appendChild(def);
    for (const m of list) {
      const label = m.label || m.id;
      const match = cur && cur.name === "agy" ? AGY_LEVEL_RE.exec(label) : null;
      if (match) {
        const fam = match[1].trim();
        const lvl = match[2].toLowerCase();
        const key = "fam:" + fam;
        if (!aiModelGroups.has(key)) aiModelGroups.set(key, { label: fam, levels: new Map() });
        aiModelGroups.get(key).levels.set(lvl, m.id);
      } else {
        aiModelGroups.set(m.id, { label, id: m.id });
      }
    }
    for (const [key, g] of aiModelGroups) {
      const o = el("option", "", g.label);
      o.value = key;
      sel.appendChild(o);
    }
    sel.value = aiModelGroups.has(before) ? before : "";
    renderEfforts();
  }

  function renderEfforts() {
    const sel = $("ai-effort");
    const before = sel.value;
    const agent = $("ai-agent").value;
    const group = aiModelGroups.get($("ai-model").value);
    sel.textContent = "";
    const def = el("option", "", t("ai.effort.default"));
    def.value = "";
    sel.appendChild(def);
    const levels = (group && group.levels)
      ? EFFORT_ORDER.filter((l) => group.levels.has(l))
      : (agent === "agy" ? EFFORT_ORDER : ["low", "medium", "high"]);
    for (const lvl of levels) {
      const o = el("option", "", t("ai.effort." + lvl));
      o.value = lvl;
      sel.appendChild(o);
    }
    sel.value = levels.includes(before) ? before : "";
  }

  function resolveModelAndEffort() {
    const key = $("ai-model").value;
    const effort = $("ai-effort").value;
    const group = aiModelGroups.get(key);
    if (!group) return { model: "", effort };
    if (group.levels) {
      const picked = (effort && group.levels.get(effort))
        || group.levels.get("medium")
        || group.levels.get("high")
        || [...group.levels.values()][0] || "";
      // Level is already baked into the agy model ID, so do not also pass --effort.
      return { model: picked, effort: "" };
    }
    return { model: group.id || key, effort };
  }

  // The note under the pills: why an agent cannot run, and how to sign in the chosen one.
  function renderAgentsNote() {
    const notes = [];
    for (const a of ai.agents) if (!a.available) notes.push(a.name + ": " + t("ai.unavailable", { reason: a.reason || "" }));
    const cur = ai.agents.find((a) => a.name === $("ai-agent").value);
    if (cur && cur.signed_in === false) notes.unshift(signedOutText(cur));
    $("ai-agents-note").textContent = notes.join(" · ");
  }

  function renderRunState() {
    const usable = ai.agents.some((a) => a.available);
    const cur = ai.agents.find((a) => a.name === $("ai-agent").value);
    setDisabled($("ai-run"), ai.running || !usable || !!(cur && cur.signed_in === false));
    setDisabled($("ai-cancel"), !ai.running);
    $("ai-state").textContent = ai.running ? t("ai.status.running") : "";
    renderAgentsNote();
  }

  async function rescanAgents() {
    await kit.withBusy($("ai-rescan"), async () => {
      hideMsg("ai-msg");
      await loadAgents(true);
      if ($("ai-msg").hidden) kit.toast(t("ai.rescanned"), "info");
    });
    renderRunState();
  }

  function renderResume() {
    $("ai-resume").hidden = !ai.resume;
    $("ai-resume-text").textContent = ai.resume ? t("ai.continuing", { id: ai.resume.slice(0, 8) }) : "";
  }

  function setResume(conversationId, agent) {
    ai.resume = conversationId || "";
    if (agent && [...$("ai-agent").options].some((o) => o.value === agent && !o.disabled)) {
      $("ai-agent").value = agent;
      syncAgentSeg();
      renderModels();
    }
    renderResume();
    if (ai.resume) $("ai-prompt").focus();
  }

  // How long a run took: duration_ms from the server, else its start and end (seconds) when stored.
  function runDuration(run) {
    if (typeof run.duration_ms === "number") return run.duration_ms;
    if (typeof run.started === "number" && typeof run.ended === "number" && run.ended >= run.started) return (run.ended - run.started) * 1000;
    return null;
  }

  function renderHistory() {
    const badge = $("badge-ai");
    badge.hidden = !ai.historyLoaded;
    badge.textContent = String(ai.history.length);
    badge.title = t("badge.ai", { n: ai.history.length });
    const list = $("ai-history");
    list.textContent = "";
    for (const run of ai.history) {
      const li = el("li", "ai-run");
      const short = (run.prompt || "").slice(0, 60);
      li.appendChild(el("p", "ai-run-prompt", run.prompt || ""));
      const ms = runDuration(run);
      const meta = [run.agent, run.model || null, t("ai.status." + run.status), run.started ? fmtDate(run.started * 1000) : null,
        ms !== null ? fmtDuration(ms) : null].filter(Boolean).join(" · ");
      li.appendChild(el("p", "hint", meta));
      if (run.text) li.appendChild(el("p", "ai-run-text", run.text.length > 240 ? run.text.slice(0, 240) + "…" : run.text));
      const acts = el("div", "ai-run-actions");
      if (run.conversation_id) {
        const b = el("button", "btn btn-sm", t("ai.continue"));
        b.type = "button";
        b.setAttribute("aria-label", t("ai.continueFor", { prompt: short }));
        b.addEventListener("click", () => setResume(run.conversation_id, run.agent));
        acts.appendChild(b);
      }
      if (run.text_full || run.text) {
        const b = el("button", "btn btn-sm btn-ghost", t("ai.viewResult"));
        b.type = "button";
        b.setAttribute("aria-label", t("ai.viewResultFor", { prompt: short }));
        b.addEventListener("click", () => viewResult(run));
        acts.appendChild(b);
      }
      // Delete and Clear exist only on a server with the history routes (it also has /api/server/status).
      if (server.v2 && run.id && run.status !== "running") {
        const b = el("button", "btn btn-sm btn-ghost btn-danger", t("ai.deleteRun"));
        b.type = "button";
        b.setAttribute("aria-label", t("ai.deleteRunFor", { prompt: short }));
        b.addEventListener("click", () => deleteRun(run, b));
        acts.appendChild(b);
      }
      if (acts.childElementCount) li.appendChild(acts);
      list.appendChild(li);
    }
    $("ai-history-empty").hidden = ai.history.length > 0;
    $("ai-clear").hidden = !server.v2 || !ai.history.some((r) => r.status !== "running");
  }

  // The full result text of a history run (text_full, else the short text) in a dialog.
  // The history list carries a shortened text; GET /api/ai/history?id= answers {entry} with the full
  // one. Older servers put text_full in the list (or answer the list again): that, else the short text.
  function showResultText(text, note) {
    ai.shownText = text;
    $("ai-r-text").textContent = text || t("ai.noResult");
    $("ai-r-note").textContent = note ? t(note) : "";
    $("ai-r-note").hidden = !note;
    $("ai-r-text").setAttribute("aria-busy", note === "ai.resultLoading" ? "true" : "false");
    $("ai-r-copy").disabled = !text || note === "ai.resultLoading";
  }

  async function viewResult(run) {
    ai.shown = run;
    $("ai-r-prompt").textContent = run.prompt || "";
    const ms = runDuration(run);
    $("ai-r-meta").textContent = [run.agent, t("ai.status." + run.status), run.started ? fmtDate(run.started * 1000) : null,
      ms !== null ? fmtDuration(ms) : null].filter(Boolean).join(" · ");
    const known = typeof run.text_full === "string";
    showResultText(known ? run.text_full : run.text || "", known || !run.id ? "" : "ai.resultLoading");
    $("ai-result").showModal();
    $("ai-r-text").scrollTop = 0;
    if (known || !run.id) return;
    let full = null, failed = false;
    try {
      const d = await api("GET", "/api/ai/history?id=" + encodeURIComponent(run.id));
      if (d && d.entry && typeof d.entry.text_full === "string") full = d.entry.text_full;
    } catch (e) {
      failed = e.status !== 404;  // 404: the server does not know the run (or the query): the short text is all
    }
    if (ai.shown !== run) return;  // closed, or another run opened meanwhile
    if (full !== null) run.text_full = full;
    showResultText(full !== null ? full : run.text || "", failed ? "ai.resultPartial" : "");
  }

  async function copyResult() {
    const text = ai.shown ? ai.shownText || "" : "";
    if (!text) return;
    if (await copyText(text)) kit.toast(t("ai.resultCopied"), "ok");
    else reportError(null, t("library.copyFailed"));
  }

  async function deleteRun(run, button) {
    if (!confirm(t("ai.confirmDeleteRun", { prompt: (run.prompt || "").slice(0, 200) }))) return;
    await kit.withBusy(button, async () => {
      try {
        await api("DELETE", "/api/ai/history?id=" + encodeURIComponent(run.id));
        reportOk(t("ai.runDeleted"));
      } catch (e) {
        reportError("ai-msg", e.message);
      }
    });
    await loadHistory();
  }

  async function clearHistory() {
    const n = ai.history.filter((r) => r.status !== "running").length;
    if (!n || !confirm(t("ai.confirmClear", { n }))) return;
    await kit.withBusy($("ai-clear"), async () => {
      try {
        await api("POST", "/api/ai/history/clear");
        reportOk(t("ai.cleared"));
      } catch (e) {
        reportError("ai-msg", e.message);
      }
    });
    await loadHistory();
  }

  async function startRun(e) {
    e.preventDefault();
    kit.notify.ask();  // the submit is a click or Enter: the browser lets the page ask now
    hideMsg("ai-msg");
    const agent = $("ai-agent").value;
    const rawPrompt = $("ai-prompt").value;
    const { model, effort } = resolveModelAndEffort();
    if (!agent) { showMsg("ai-msg", t("ai.noAgent")); return; }
    if (!rawPrompt.trim() && !ai.attachments.length) { showMsg("ai-msg", t("ai.promptEmpty")); $("ai-prompt").focus(); return; }
    let prompt = rawPrompt.trim() || t("ai.attachPromptDefault");
    if (ai.attachments.length) {
      const filesBlock = "[Attached files — read these files first:\n" +
        ai.attachments.map((a) => "- " + a.path).join("\n") + "\n]\n\n";
      prompt = filesBlock + prompt;
    }
    if (model && !/^[A-Za-z0-9][A-Za-z0-9._-]{0,63}$/.test(model)) { showMsg("ai-msg", t("ai.modelInvalid")); return; }
    const cur = ai.agents.find((a) => a.name === agent);
    if (cur && cur.signed_in === false) { showMsg("ai-msg", signedOutText(cur)); return; }
    const body = { agent, prompt };
    if (model) body.model = model;
    if (effort) body.effort = effort;
    if (ai.resume) body.conversation_id = ai.resume;
    await kit.withBusy($("ai-run"), async () => {
      try {
        const d = await api("POST", "/api/ai/run", body);
        const p = (rawPrompt.trim() || ai.attachments.map((a) => a.name).join(", ")).replace(/\s+/g, " ");
        kit.log.add(t("log.aiStart", { prompt: p.length > 80 ? p.slice(0, 80) + "…" : p }), "info");
        for (const a of ai.attachments) if (a.thumb) URL.revokeObjectURL(a.thumb);
        ai.attachments = [];
        renderAttachments();
        attachRun(d.id);
      } catch (err) {
        reportError("ai-msg", err.message);
      }
    });
    renderRunState();
  }

  // Once per run: the tab title (and a notification when the page is not looked at), a toast, the log.
  function finishRun(id, status) {
    if (ai.endedRun === id) return;
    ai.endedRun = id;
    const ok = status === "done";
    const cancelled = status === "cancelled";
    const text = t("log.aiEnd", { status: t("ai.status." + status) });
    const kind = ok ? "ok" : cancelled ? "info" : "bad";
    kit.notify.done(t("notify.ai"), cancelled ? null : ok, t("ai.status." + status));
    kit.toast(text, kind);
    kit.log.add(text, kind);
  }

  // Follows a run's events (past ones are replayed first, so the log is rebuilt on every connect).
  function attachRun(id) {
    closeAiStream();
    ai.runId = id;
    ai.running = true;
    setAiStatus("running");
    startAiTimer();
    renderRunState();
    kit.notify.start(t("notify.ai"));
    const es = new EventSource("/api/ai/" + encodeURIComponent(id) + "/events");
    ai.source = es;
    const on = (name, fn) => es.addEventListener(name, (ev) => {
      let data = {};
      try { data = JSON.parse(ev.data); } catch (x) { return; }
      fn(data);
    });
    es.addEventListener("open", () => {
      $("ai-log").replaceChildren();
      ai.rawText = "";
      $("ai-log-raw").textContent = "";
      ai.toolCount = 0;
      $("ai-tools-list").replaceChildren();
      $("ai-tools-count").textContent = "0";
      $("ai-tools-last").textContent = "";
      $("ai-tools-panel").hidden = true;
      $("ai-tools-panel").open = false;
    });
    on("text", (d) => {
      const text = d.text || "";
      appendAiRaw(text, !d.delta);
      if (d.delta) {
        const log = $("ai-log");
        const last = log.lastElementChild;
        if (last && last.classList.contains("ev-text")) {
          const atEnd = log.scrollHeight - log.scrollTop - log.clientHeight < 40;
          last.dataset.raw = (last.dataset.raw || "") + text;
          last.replaceChildren(renderMarkdown(last.dataset.raw));
          if (atEnd) log.scrollTop = log.scrollHeight;
          return;
        }
      }
      const block = el("div", "ev-text");
      block.dataset.raw = text;
      block.appendChild(renderMarkdown(text));
      logAppend(block);
    });
    on("tool", (d) => logTool(d));
    on("result", (d) => logResult(d));
    on("error", (d) => logAppend(el("div", "ev-error", d.text || "")));
    on("end", (d) => {
      es.close();  // the server ends the stream; without this the browser would connect again
      if (ai.source === es) ai.source = null;
      logAppend(el("div", "ev-end", t("ai.ended", { status: t("ai.status." + d.status) })));
      ai.running = false;
      stopAiTimer();
      setAiStatus(d.status || "done");
      renderRunState();
      finishRun(id, d.status);
      loadHistory();
    });
    es.addEventListener("error", () => {
      if (es.readyState !== EventSource.CLOSED) return;  // the browser reconnects (and the log is replayed)
      es.close();
      if (ai.source === es) ai.source = null;
      ai.running = false;
      if (ai.runId === id) ai.runId = null;  // so loadAgents may attach to the run again
      renderRunState();
      // Still running: loadAgents attaches again. Over: the history says how it ended (a run the
      // history does not know and the server no longer runs ended without a result). The pause
      // keeps a stream that keeps failing from turning into a request loop.
      const recheck = () => api("GET", "/api/ping").then(async () => {
        await loadAgents();
        if (ai.running) return;
        await loadHistory();
        const h = ai.history.find((r) => r.id === id);
        if (h && h.status === "running") attachRun(id);
        else finishRun(id, h ? h.status : "error");
      }, () => {});
      setTimeout(recheck, 1000);
    });
  }

  function closeAiStream() {
    if (ai.source) ai.source.close();
    ai.source = null;
  }

  function logAppend(node) {
    const log = $("ai-log");
    const atEnd = log.scrollHeight - log.scrollTop - log.clientHeight < 40;
    log.appendChild(node);
    if (atEnd) log.scrollTop = log.scrollHeight;
  }

  // Tool calls live in their own collapsible drawer above the response so they never flood the
  // answer text; consecutive identical calls collapse with a ×N counter.
  function logTool(d) {
    const panel = $("ai-tools-panel");
    const list = $("ai-tools-list");
    const name = d.name || "?";
    const summary = d.summary && d.summary !== "tool" ? " " + d.summary : "";
    const label = name + summary;
    ai.toolCount = (ai.toolCount || 0) + 1;
    panel.hidden = false;
    $("ai-tools-count").textContent = String(ai.toolCount);
    $("ai-tools-last").textContent = label;
    const last = list.lastElementChild;
    if (last && last.dataset.label === label) {
      const n = Number(last.dataset.count || 1) + 1;
      last.dataset.count = String(n);
      last.textContent = label + " ×" + n;
    } else {
      const chip = el("span", "chip chip-tool", label);
      chip.dataset.label = label;
      chip.dataset.count = "1";
      list.appendChild(chip);
    }
    list.scrollTop = list.scrollHeight;
  }

  function logResult(d) {
    const card = el("div", "ev-result" + (d.is_error ? " is-error" : ""));
    const h = el("p", "ev-result-head");
    h.dataset.i18n = d.is_error ? "ai.resultError" : "ai.result";
    card.appendChild(h);
    if (d.text) {
      if (!ai.rawText) appendAiRaw(d.text, false);
      const wrap = el("div", "ev-text");
      wrap.appendChild(renderMarkdown(d.text));
      card.appendChild(wrap);
    }
    const meta = [];
    if (d.conversation_id) meta.push(t("ai.conversation", { id: d.conversation_id }));
    if (typeof d.cost === "number") meta.push("$" + d.cost.toFixed(4));
    if (meta.length) card.appendChild(el("p", "hint", meta.join(" · ")));
    if (d.conversation_id) {
      const b = el("button", "btn btn-sm");
      b.type = "button";
      b.dataset.i18n = "ai.continue";
      b.addEventListener("click", () => setResume(d.conversation_id, $("ai-agent").value));
      card.appendChild(b);
    }
    applyI18n(card);
    logAppend(card);
  }

  async function cancelRun() {
    if (!ai.runId) return;
    await kit.withBusy($("ai-cancel"), async () => {
      try {
        await api("POST", "/api/ai/" + encodeURIComponent(ai.runId) + "/cancel");
      } catch (e) {
        reportError("ai-msg", e.message);
      }
    });
    renderRunState();
  }

  // ==== System ====================================================================================
  // GET /api/system: the server's readiness checks (Emulator, ffmpeg, captures, MCP, dashboard, lock,
  // settings), one card each. A server without the route (404) hides the tab.
  const sys = { data: null, supported: true, at: 0 };
  const SYS_STALE_MS = 30000;  // opening the tab checks again when the last check is older

  async function loadSystem(button) {
    if (!sys.supported) return;
    const run = async () => {
      try {
        sys.data = await api("GET", "/api/system");
        sys.at = Date.now();
        hideMsg("sys-msg");
      } catch (e) {
        if (e.status === 404) { hideSystem(); return; }
        showMsg("sys-msg", e.message);
      }
      renderSystem();
    };
    if (button) await kit.withBusy(button, run);
    else await run();
  }

  function hideSystem() {
    sys.supported = false;
    $("tab-system").hidden = true;
    $("badge-system").hidden = true;
    if (activeTab === "system") selectTab("control");
  }

  function renderSystem() {
    const d = sys.data;
    const pill = $("sys-ready");
    const badge = $("badge-system");
    if (!d) {
      pill.dataset.kind = "plain";
      $("sys-ready-text").textContent = t("sys.checking");
      badge.hidden = true;
      return;
    }
    pill.dataset.kind = d.ready ? "ok" : "bad";
    $("sys-ready-text").textContent = t(d.ready ? "sys.ready" : "sys.notReady");
    $("sys-time").textContent = t("sys.checkedAt", { time: new Date(sys.at).toLocaleTimeString(locale()) });
    const checks = Array.isArray(d.checks) ? d.checks : [];
    const bad = checks.filter((c) => c.ok === false).length;
    badge.hidden = !bad || !sys.supported;
    badge.textContent = String(bad);
    badge.title = t("sys.badge", { n: bad });
    $("sys-grid").replaceChildren(...checks.map(sysCard));
  }

  function sysCard(c) {
    const state = c.ok === true ? "ok" : c.ok === false ? "bad" : "unknown";
    const card = el("article", "card sys-card");
    card.dataset.state = state;
    const head = el("div", "sys-card-head");
    const flag = el("span", "sys-flag");
    flag.setAttribute("aria-hidden", "true");
    const key = "sys.check." + c.id;
    head.append(flag, el("h2", "", key in (I18N.en || {}) ? t(key) : String(c.id)), el("span", "sys-state", t("sys." + state)));
    card.appendChild(head);
    if (c.detail) card.appendChild(el("p", "sys-detail", String(c.detail)));
    const facts = [];
    if (c.version && c.version !== c.detail) facts.push([t("sys.version"), String(c.version), ""]);
    if (c.path) facts.push([t("sys.path"), String(c.path), "mono-path"]);
    if (facts.length) {
      const dl = el("dl", "facts sys-facts");
      for (const [k, v, cls] of facts) dl.append(el("dt", "", k), el("dd", cls, v));
      card.appendChild(dl);
    }
    return card;
  }

  // ==== Server build ==============================================================================
  // GET /api/server/status: "outdated" once the exe was rebuilt after this server started; checked at
  // start, every minute and when the page is shown again. A server without the route (404) is an older
  // build: no banner, and the AI history keeps no Delete / Clear buttons (server.v2 false).
  const server = { v2: false, gone: false, stale: false, timer: 0 };

  async function checkServerStatus() {
    if (server.gone || fatal) return;
    let st;
    try {
      st = await api("GET", "/api/server/status");
    } catch (e) {
      if (e.status === 404) { server.gone = true; clearInterval(server.timer); }
      return;
    }
    if (!server.v2) { server.v2 = true; renderHistory(); }
    const stale = !!(st && st.outdated);
    if (stale && !server.stale) kit.log.add(t("stale.text"), "info");
    server.stale = stale;
    $("stale").hidden = !stale;
  }

  // ==== Library auto-refresh ======================================================================
  // GET /api/captures/summary every 3 s while the page is visible: a new, removed or rewritten file
  // (from the MCP server, the AI, Explorer) reloads the list, its KPIs and the nav count.
  const libPoll = { timer: 0, gone: false, key: "", busy: false };
  const listedKey = () => lib.files.length + "|" + lib.files.reduce((m, f) => Math.max(m, f.mtime || 0), 0);

  async function pollCaptures() {
    if (libPoll.gone || libPoll.busy || fatal || document.hidden || !lib.loaded) return;
    libPoll.busy = true;
    try {
      const sum = await api("GET", "/api/captures/summary");
      const key = sum.count + "|" + (sum.newest_mtime_ms || 0);
      // The first answer is compared with the list itself, later ones with the answer before.
      const changed = libPoll.key ? key !== libPoll.key : key !== listedKey();
      // A reload that fails leaves the old key, so the next poll tries again.
      if (!changed || await loadLibrary()) libPoll.key = key;
    } catch (e) {
      if (e.status === 404) { libPoll.gone = true; clearInterval(libPoll.timer); }
    } finally {
      libPoll.busy = false;
    }
  }

  // ==== Command palette (Ctrl+K) ==================================================================
  const isBusy = (id) => !!($(id) && $(id).classList.contains("fx-busy"));
  // Built when it opens, from the page's state: actions that cannot run now are left out.
  function paletteItems() {
    const items = [];
    const go = t("pal.group.go"), act = t("pal.group.actions");
    for (const tab of visibleTabs()) {
      items.push({ id: "tab-" + tab, label: t("tab." + tab), hint: t("pal.tab"), group: go, keywords: [tab], run: () => selectTab(tab, true) });
    }
    const dark = currentTheme() === "dark";
    items.push({ id: "theme", label: t(dark ? "theme.toLight" : "theme.toDark"), group: act, keywords: ["theme", "dark", "light"],
      run: () => setTheme(dark ? "light" : "dark", true) });
    items.push({ id: "lang", label: t("pal.langTo"), group: act, keywords: ["language", "ngon ngu", "english", "tieng viet"],
      run: () => setLang(lang === "vi" ? "en" : "vi", true) });
    if (!isBusy("btn-refresh-all")) {
      items.push({ id: "refresh", label: t("side.refresh"), group: act, keywords: ["refresh", "reload"], run: refreshAll });
    }
    const connected = !!(status && status.connected) && !fatal;
    const rec = RECORDERS[0];
    const recBusy = isBusy(rec.id + "-toggle") || isBusy(rec.id + "-gen");
    if (connected && !isBusy("btn-snap")) {
      items.push({ id: "snapshot", label: t("pal.snapshot"), group: act, keywords: ["snapshot", "png", "capture"], run: takeSnapshot });
    }
    if (connected && !rec.recording && !kl.generating && !recBusy) {
      items.push({ id: "rec-start", label: t("pal.recordStart", { mode: modeName(rec.mode) }), group: act, keywords: ["record", "gif", "mp4"],
        run: () => { kit.notify.ask(); startRecording(rec); } });
    }
    if (rec.recording && !kl.generating && !recBusy) {
      items.push({ id: "rec-stop", label: t("pal.recordStop"), group: act, keywords: ["record", "stop"],
        run: () => { kit.notify.ask(); stopRecording(rec); } });
    }
    if (connected && !appSwitching) {
      const hidden = windowHidden();
      items.push({ id: "app", label: t(hidden ? "pal.appShow" : "pal.appHide"), group: act, keywords: ["app", "window", "emulator", "headless"],
        run: () => switchApp(hidden ? "show" : "hide") });
    }
    if (connected && !$("btn-reset").disabled) {
      items.push({ id: "reset", label: t("pal.reset"), group: act, keywords: ["reset", "on"], run: resetCalculator });
    }
    if (sys.supported && !isBusy("sys-recheck")) {
      items.push({ id: "sys-check", label: t("sys.recheck"), hint: t("tab.system"), group: act, keywords: ["system", "check"],
        run: () => { selectTab("system"); loadSystem($("sys-recheck")); } });
    }
    items.push({ id: "log", label: t("kit.logToggle"), group: act, keywords: ["log", "activity"], run: () => kit.log.toggle() });
    if (!window.matchMedia("(max-width: 900px)").matches) {
      const collapsed = kit.nav.isCollapsed();
      items.push({ id: "nav", label: t(collapsed ? "kit.navExpand" : "kit.navCollapse"), group: act, keywords: ["sidebar"],
        run: () => kit.nav.set(!collapsed) });
    }
    items.push({ id: "open-workspace", label: t("pal.openWorkspace"), group: act, keywords: ["workspace", "folder", "thu muc", "external", "du an"],
      run: () => { selectTab("library"); openWorkspaceDialog(); } });
    items.push({ id: "organize-library", label: t("pal.organize"), group: act, keywords: ["organize", "split", "chia thu muc", "folder"],
      run: () => { selectTab("library"); openOrganizeDialog(); } });
    if (lib.loaded && lib.folders.length) {
      const gf = t("pal.group.folders");
      for (const fld of lib.folders) {
        items.push({ id: "folder:" + fld.name, label: fld.name, hint: t("pal.openFolderFilter", { n: fld.count }), group: gf, keywords: ["folder", "thu muc"],
          run: () => { selectTab("library"); openLibFolder(fld.name); } });
      }
    }
    if (lib.loaded) {
      const g = t("pal.group.files");
      for (const f of lib.files) {
        items.push({ id: "file:" + f.path, label: f.name, hint: f.folder || f.kind.toUpperCase(), group: g, keywords: [f.kind, f.folder || ""],
          run: () => { selectTab("library"); openPreview(f); } });
      }
    }
    if (!kl.generating) {
      const g = t("pal.group.sequences");
      for (const sq of kl.saved) {
        const n = (sq.rows || []).reduce((sum, r) => sum + r.length, 0);
        items.push({ id: "seq:" + sq.name, label: sq.name, hint: t("pal.openSequence", { n }), group: g, keywords: ["keylogger"],
          run: () => openSequence(sq.name) });
      }
    }
    return items;
  }

  // A saved sequence into the Keylogger (Open asks first when keys are already there).
  function openSequence(name) {
    selectTab("control");
    $("kl-list").value = name;
    klRender();
    klOpen();
    $("rec").scrollIntoView({ block: "nearest" });
  }

  function onPaletteKey(e) {
    if (!(e.ctrlKey || e.metaKey) || e.altKey || e.shiftKey || e.repeat) return;
    if (e.key !== "k" && e.key !== "K" && e.code !== "KeyK") return;
    if (fatal === "session" || fatal === "stopped") return;
    e.preventDefault();
    if (kit.palette.isOpen()) kit.palette.close();
    else kit.palette.open(paletteItems());
  }


  // ==== Tabs ======================================================================================
  // In the sidebar's order (arrow keys follow it).
  const TABS = ["control", "library", "ai", "settings", "system"];
  let activeTab = "control";
  const opened = new Set();
  // System is hidden on a server without GET /api/system.
  const visibleTabs = () => TABS.filter((tab) => !$("tab-" + tab).hidden);

  function selectTab(name, focus) {
    if (!visibleTabs().includes(name)) name = "control";
    activeTab = name;
    for (const tab of TABS) {
      const b = $("tab-" + tab), on = tab === name;
      b.setAttribute("aria-selected", String(on));
      b.tabIndex = on ? 0 : -1;
      $("panel-" + tab).hidden = !on;
    }
    if (focus) $("tab-" + name).focus();
    if (location.hash !== "#" + name) history.replaceState(null, "", "#" + name);
    const first = !opened.has(name);
    opened.add(name);
    if (name === "library" && first && lib.loaded) renderLibrary();  // counts known: show at once
    if (name === "library" && (first || lib.stale)) loadLibrary();
    if (name === "settings") loadSettings();
    if (name === "ai" && first) { loadAgents(); loadHistory(); }
    if (name === "system" && (!sys.data || Date.now() - sys.at > SYS_STALE_MS)) loadSystem();
  }

  function onTabKey(e) {
    const tabs = visibleTabs();
    const i = tabs.indexOf(activeTab);
    const next = { ArrowDown: i + 1, ArrowRight: i + 1, ArrowUp: i - 1, ArrowLeft: i - 1, Home: 0, End: tabs.length - 1 }[e.key];
    if (next === undefined) return;
    e.preventDefault();
    selectTab(tabs[(next + tabs.length) % tabs.length], true);
  }

  // Extra confirm line when an AI run or a recording would be ended by stopping or restarting.
  function workWarning() {
    const parts = [];
    if (ai.running) parts.push(t("menu.warnAi"));
    if (RECORDERS.some((r) => r.recording)) parts.push(t("menu.warnRec"));
    return parts.length ? "\n\n" + parts.join("\n") : "";
  }

  // ==== Sidebar ===================================================================================
  async function stopServer() {
    if (!confirm(t("menu.stopConfirm") + workWarning())) return;
    try {
      await api("POST", "/api/shutdown");
      setFatal("stopped");
    } catch (e) {
      announce(e.message);
    }
  }

  // Everything the page shows from the server, fetched again (the LCD and status stream on their own).
  // A second click while it runs does nothing (withBusy answers undefined).
  async function refreshAll() {
    const done = await kit.withBusy($("btn-refresh-all"), async () => {
      const loads = [refreshStatus(), loadLibrary(), loadHistory(), checkServerStatus()];
      if (opened.has("ai")) loads.push(loadAgents(true));
      if (activeTab === "settings") loads.push(loadSettings());
      if (sys.supported && opened.has("system")) loads.push(loadSystem());
      await Promise.allSettled(loads);  // each load shows its own error
      return true;
    });
    if (done) kit.toast(t("side.refreshed"), "info");
  }

  // ==== Start =====================================================================================
  function wire() {
    for (const b of document.querySelectorAll(".nav [role=tab]")) {
      b.addEventListener("click", () => selectTab(b.dataset.tab));
      b.addEventListener("keydown", onTabKey);
    }
    $("btn-home").addEventListener("click", () => selectTab("control"));
    $("btn-open-cmdk").addEventListener("click", () => {
      if (fatal === "session" || fatal === "stopped") return;
      kit.palette.open(paletteItems());
    });
    $("btn-lang").addEventListener("click", () => setLang(lang === "vi" ? "en" : "vi", true));
    $("btn-theme").addEventListener("click", () => setTheme(currentTheme() === "dark" ? "light" : "dark", true));
    $("btn-refresh-all").addEventListener("click", refreshAll);
    $("btn-stop-server").addEventListener("click", stopServer);
    document.addEventListener("keydown", onKeyboard);
    document.addEventListener("keydown", onPaletteKey);

    $("btn-launch").addEventListener("click", launchEmulator);
    $("btn-reset").addEventListener("click", resetCalculator);
    $("status-facts").addEventListener("click", (e) => {
      const b = e.target.closest("button[data-app]");
      if (b) switchApp(b.dataset.app);
    });
    $("btn-snap").addEventListener("click", takeSnapshot);
    $("seq-form").addEventListener("submit", (e) => {
      e.preventDefault();
      const keys = parseSequence($("seq-input").value);
      if (!keys.length) { showMsg("control-msg", t("control.sequenceEmpty")); return; }
      pressKeys(keys);
    });
    RECORDERS.forEach(buildRecorder);
    wireKeylogger();

    $("lib-search").addEventListener("input", (e) => { lib.query = e.target.value; renderLibrary(); });
    $("lib-view-grid").addEventListener("click", () => setLibView("grid"));
    $("lib-view-table").addEventListener("click", () => setLibView("table"));
    $("lib-open-folder").addEventListener("click", openCapturesFolder);
    $("lib-refresh").addEventListener("click", () => kit.withBusy($("lib-refresh"), loadLibrary));
    $("lib-d-close").addEventListener("click", () => $("lib-dialog").close());
    $("lib-dialog").addEventListener("close", () => { $("lib-d-media").replaceChildren(); lib.current = null; });
    $("lib-d-open").addEventListener("click", () => openCapture(false));
    $("lib-d-reveal").addEventListener("click", () => openCapture(true));
    $("lib-d-delete").addEventListener("click", () => deleteCapture(null, $("lib-d-delete")));
    $("ctrl-save-folder").addEventListener("change", (e) => {
      try { localStorage.setItem(CTRL_SAVE_FOLDER_KEY, e.target.value); } catch (err) { /* ignore */ }
    });
    $("lib-ws-open").addEventListener("click", openWorkspaceDialog);
    $("lib-ws-default").addEventListener("click", () => resetDefaultWorkspace($("lib-ws-default")));
    $("lib-ws-close").addEventListener("click", () => $("lib-ws-dialog").close());
    $("lib-ws-pick").addEventListener("click", pickWorkspaceFolder);
    $("lib-ws-reset").addEventListener("click", () => resetDefaultWorkspace($("lib-ws-reset")));
    $("lib-ws-form").addEventListener("submit", (e) => { e.preventDefault(); selectWorkspacePath($("lib-ws-path").value); });

    $("lib-back").addEventListener("click", () => openLibFolder(""));
    $("lib-mode-folders").addEventListener("click", () => setLibBrowseMode("folders"));
    $("lib-mode-flat").addEventListener("click", () => setLibBrowseMode("flat"));
    document.addEventListener("keydown", (e) => {
      if (activeTab !== "library" || !lib.currentFolder || lib.browseMode !== "folders") return;
      if (e.altKey && e.key === "ArrowLeft" && !document.querySelector("dialog[open]")) {
        e.preventDefault();
        openLibFolder("");
      }
    });

    $("lib-new-folder").addEventListener("click", () => openFolderDialog("create", ""));
    $("lib-folder-rename").addEventListener("click", () => { if (lib.currentFolder) openFolderDialog("rename", lib.currentFolder); });
    $("lib-folder-delete").addEventListener("click", () => deleteFolder(lib.currentFolder, $("lib-folder-delete")));
    $("lib-f-form").addEventListener("submit", (e) => { e.preventDefault(); submitFolderDialog(); });
    $("lib-f-cancel").addEventListener("click", () => $("lib-folder-dialog").close());

    $("lib-select-mode").addEventListener("click", () => {
      lib.selectMode = !lib.selectMode;
      if (!lib.selectMode) lib.selected.clear();
      renderLibrary();
    });
    $("lib-batch-all").addEventListener("click", () => {
      for (const f of visibleLibraryState().files) lib.selected.add(f.path);
      renderLibrary();
    });
    $("lib-batch-move").addEventListener("click", () => openMoveDialog([...lib.selected]));
    $("lib-batch-clear").addEventListener("click", () => { lib.selected.clear(); lib.selectMode = false; renderLibrary(); });

    $("lib-d-move").addEventListener("click", () => { if (lib.current) openMoveDialog([lib.current.path]); });
    $("lib-m-select").addEventListener("change", (e) => {
      const isNew = e.target.value === "__new__";
      $("lib-m-new-wrap").hidden = !isNew;
      if (isNew) $("lib-m-new").focus();
    });
    $("lib-m-form").addEventListener("submit", (e) => { e.preventDefault(); submitMoveDialog(); });
    $("lib-m-cancel").addEventListener("click", () => $("lib-move-dialog").close());

    $("lib-organize-btn").addEventListener("click", openOrganizeDialog);
    $("lib-o-mode").addEventListener("change", previewOrganize);
    $("lib-o-sub").addEventListener("change", previewOrganize);
    $("lib-o-form").addEventListener("submit", (e) => { e.preventDefault(); applyOrganize(); });
    $("lib-o-close").addEventListener("click", () => $("lib-organize-dialog").close());
    $("lib-o-cancel").addEventListener("click", () => $("lib-organize-dialog").close());

    $("lib-d-rename").addEventListener("click", () => { if (lib.current) openRename(lib.current); });
    $("lib-r-form").addEventListener("submit", (e) => { e.preventDefault(); submitRename(); });
    $("lib-r-cancel").addEventListener("click", () => $("lib-rename").close());
    $("lib-rename").addEventListener("close", () => { renaming = null; });
    wireLibMenu();

    $("btn-restart").addEventListener("click", () => restartServer($("btn-restart")));
    $("btn-stale-restart").addEventListener("click", () => restartServer($("btn-stale-restart")));

    $("ai-form").addEventListener("submit", startRun);
    $("ai-prompt").addEventListener("keydown", (e) => {
      if ((e.ctrlKey || e.metaKey) && e.key === "Enter" && !ai.running) {
        e.preventDefault();
        $("ai-form").requestSubmit();
      }
    });
    $("ai-prompt").addEventListener("input", () => updateSkillHint());
    $("ai-skill-chips").addEventListener("click", (e) => {
      const b = e.target.closest("button[data-skill]");
      if (b) insertSkillChip(b.dataset.skill);
    });
    $("ai-skill-chips").addEventListener("mouseover", (e) => {
      const b = e.target.closest("button[data-skill]");
      if (b) updateSkillHint(b.dataset.skill);
    });
    $("ai-skill-chips").addEventListener("focusin", (e) => {
      const b = e.target.closest("button[data-skill]");
      if (b) updateSkillHint(b.dataset.skill);
    });
    $("ai-skill-chips").addEventListener("mouseleave", () => updateSkillHint());
    $("ai-skill-chips").addEventListener("focusout", () => updateSkillHint());
    updateSkillHint();
    $("ai-copy-log").addEventListener("click", copyAiLog);
    $("ai-view-rendered").addEventListener("click", () => setAiView("rendered"));
    $("ai-view-raw").addEventListener("click", () => setAiView("raw"));
    $("ai-attach-btn").addEventListener("click", () => $("ai-file-input").click());
    $("ai-file-input").addEventListener("change", (e) => {
      if (e.target.files && e.target.files.length) uploadAiFiles(e.target.files);
      e.target.value = "";
    });
    const aiPromptEl = $("ai-prompt");
    aiPromptEl.addEventListener("dragover", (e) => {
      if (e.dataTransfer && e.dataTransfer.types && e.dataTransfer.types.includes("Files")) {
        e.preventDefault();
        aiPromptEl.classList.add("is-drop");
      }
    });
    aiPromptEl.addEventListener("dragleave", () => aiPromptEl.classList.remove("is-drop"));
    aiPromptEl.addEventListener("drop", (e) => {
      aiPromptEl.classList.remove("is-drop");
      if (e.dataTransfer && e.dataTransfer.files && e.dataTransfer.files.length) {
        e.preventDefault();
        uploadAiFiles(e.dataTransfer.files);
      }
    });
    aiPromptEl.addEventListener("paste", (e) => {
      const files = e.clipboardData && e.clipboardData.files;
      if (files && files.length) {
        e.preventDefault();
        uploadAiFiles(files);
      }
    });
    $("ai-cancel").addEventListener("click", cancelRun);
    $("ai-resume-clear").addEventListener("click", () => setResume(""));
    $("ai-agent").addEventListener("change", () => { syncAgentSeg(); renderModels(); renderRunState(); });
    $("ai-agent-seg").addEventListener("click", (e) => {
      const b = e.target.closest("button[data-agent]");
      if (!b || b.disabled) return;
      $("ai-agent").value = b.dataset.agent;
      syncAgentSeg();
      renderModels();
      renderRunState();
    });
    $("ai-model").addEventListener("change", renderEfforts);
    $("ai-rescan").addEventListener("click", rescanAgents);
    $("ai-clear").addEventListener("click", clearHistory);
    $("ai-r-close").addEventListener("click", () => $("ai-result").close());
    $("ai-r-copy").addEventListener("click", copyResult);
    $("ai-result").addEventListener("close", () => { ai.shown = null; });

    $("sys-recheck").addEventListener("click", () => loadSystem($("sys-recheck")));
    $("sys-shortcut").addEventListener("click", async () => {
      hideMsg("sys-msg");
      try {
        const r = await kit.withBusy($("sys-shortcut"), () => api("POST", "/api/system/shortcut", {}));
        if (r && r.path) reportOk(t("sys.shortcutCreated", { path: r.path }));
      } catch (e) {
        showMsg("sys-msg", e.message);
      }
    });
  }

  async function start() {
    if (window.fxHydrateIcons) window.fxHydrateIcons(document);
    lcdViews.push({ canvas: $("lcd-dots"), icons: makeIconStrip($("lcd-icons")) });
    lcdViews.push({ canvas: $("mini-dots"), icons: makeIconStrip($("mini-icons")) });
    initDeviceSize();
    kit.log.mount();
    initFollowScroll();
    // A view that changes size (window, zoom, tab shown) is drawn again at its new resolution.
    const lcdResize = new ResizeObserver(() => {
      renderDeviceSize();
      for (const v of lcdViews) paintLcdView(v.canvas, lastVram);
    });
    for (const v of lcdViews) lcdResize.observe(v.canvas);
    lcdResize.observe($("lcd-dots").closest(".device"));
    // Scrolling (the calculator follows it) can leave the screen on a fraction of a pixel again.
    let snapQueued = false;
    window.addEventListener("scroll", () => {
      if (snapQueued) return;
      snapQueued = true;
      requestAnimationFrame(() => {
        snapQueued = false;
        for (const v of lcdViews) {
          const before = lcdSnap.get(v.canvas);
          const now = snapCanvas(v.canvas);
          if (!before || before.w !== now.w || before.h !== now.h) paintLcdView(v.canvas, lastVram);
        }
      });
    }, { passive: true });
    kit.nav.init({ button: $("btn-nav") });
    wire();
    followSystemTheme();
    setLang(storedLang() || "vi", false);
    selectTab(location.hash.slice(1), false);
    try {
      const ping = await api("GET", "/api/ping");
      $("hdr-version").textContent = "v." + ping.version;
    } catch (e) {
      return;  // the banner says why (no session, no server)
    }
    openLcdStream();
    refreshStatus();
    api("GET", "/api/keys").then(buildKeys, (e) => showMsg("control-msg", e.message));
    resumeRecorders();
    // The counts for the sidebar badges and the KPIs (the Library grid itself waits for its tab).
    if (!lib.loaded) loadLibrary();
    if (!ai.historyLoaded) loadHistory();
    // The pollers: an outdated server build (every minute), new files in the captures folder (every
    // 3 s), both again at once when the page is shown again; and the System checks once, for its badge.
    checkServerStatus();
    server.timer = setInterval(checkServerStatus, 60000);
    libPoll.timer = setInterval(pollCaptures, 3000);
    document.addEventListener("visibilitychange", () => {
      if (document.hidden) return;
      checkServerStatus();
      pollCaptures();
    });
    loadSystem();
    // The settings: the Setting box compares the calculator with setup.*, and the default language
    // follows language.captions until the user picks one in the header.
    try {
      const s = await api("GET", "/api/settings");
      if (!settingsState.payload) settingsState.payload = s;
      renderLcdStatus();
      const c = s.settings && s.settings.language && s.settings.language.captions;
      if (!storedLang() && LANGS.includes(c) && c !== lang) setLang(c, false);
    } catch (e) { /* no comparison with the settings file; stays Vietnamese */ }
  }

  start();
})();
