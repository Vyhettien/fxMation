// fxMation dashboard page kit: small self-contained helpers the control panel shares.
// Plain script, no modules, no dependency on app.js. It defines window.fxKit:
//   setStrings, toast, withBusy, notify, palette, log, nav.
// Its look lives in kit.css. Every text it shows comes from setStrings() (English until then).
(function () {
  "use strict";

  // ---- Strings -------------------------------------------------------------------------------------
  const DEFAULT_STRINGS = {
    paletteTitle: "Command palette",
    palettePlaceholder: "Type a command…",
    paletteEmpty: "No matching command.",
    logTitle: "Activity log",
    logEmpty: "Nothing yet.",
    logClear: "Clear",
    logToggle: "Show or hide the activity log",
    navCollapse: "Collapse the sidebar",
    navExpand: "Expand the sidebar",
    notifyRunning: "Running: {label}",
    notifyDone: "Done: {label}",
    notifyFailed: "Failed: {label}",
    notifyCancelled: "Cancelled: {label}",
  };
  let strings = Object.assign({}, DEFAULT_STRINGS);

  function str(key, params) {
    let s = strings[key];
    if (typeof s !== "string") s = DEFAULT_STRINGS[key] || key;
    if (params) s = s.replace(/\{(\w+)\}/g, (m, k) => (k in params ? String(params[k]) : m));
    return s;
  }

  function setStrings(obj) {
    if (obj && typeof obj === "object") {
      for (const k of Object.keys(obj)) if (typeof obj[k] === "string") strings[k] = obj[k];
    }
    refreshTexts();
  }

  function el(tag, className, text) {
    const e = document.createElement(tag);
    if (className) e.className = className;
    if (text !== undefined) e.textContent = text;
    return e;
  }

  function store(key, value) {
    try { localStorage.setItem(key, value); } catch (e) { /* storage blocked: the choice lasts until reload */ }
  }
  function load(key) {
    try { return localStorage.getItem(key); } catch (e) { return null; }
  }

  // ---- Toasts --------------------------------------------------------------------------------------
  const MAX_TOASTS = 4;
  const TOAST_GLYPH = { ok: "✓", bad: "✗", info: "i" };
  let toastBox = null;
  // A live region announces only changes made after it is in the page, and a role=status node added
  // together with its text is often missed: two hidden regions made at load carry the toast text
  // (polite for ok/info, assertive for bad); the visible stack is left to sighted users.
  const toastLive = { polite: null, assertive: null };

  function toastContainer() {
    if (toastBox && toastBox.isConnected) return toastBox;
    toastBox = el("div", "fx-toasts");
    document.body.appendChild(toastBox);
    return toastBox;
  }

  function liveRegions() {
    for (const level of ["polite", "assertive"]) {
      if (toastLive[level] && toastLive[level].isConnected) continue;
      const r = el("div", "fx-visually-hidden fx-toast-live");
      r.setAttribute("aria-live", level);
      r.setAttribute("aria-atomic", "true");
      if (level === "assertive") r.setAttribute("role", "alert");
      document.body.appendChild(r);
      toastLive[level] = r;
    }
    return toastLive;
  }

  // Emptied first so the same text twice in a row is announced twice; toasts that arrive together
  // are read as one message instead of the last one replacing the others.
  const toastPending = { polite: [], assertive: [] };
  function announceToast(text, kind) {
    const level = kind === "bad" ? "assertive" : "polite";
    const r = liveRegions()[level];
    const queue = toastPending[level];
    queue.push(text);
    if (queue.length > 1) return;
    r.textContent = "";
    setTimeout(() => { r.textContent = queue.splice(0).join(" · "); }, 60);
  }

  function setupToasts() {
    toastContainer();
    liveRegions();
  }
  if (document.body) setupToasts();
  else document.addEventListener("DOMContentLoaded", setupToasts, { once: true });

  function dismissToast(node) {
    if (!node || node.dataset.leaving) return;
    node.dataset.leaving = "1";
    clearTimeout(Number(node.dataset.timer));
    node.classList.add("fx-leave");
    setTimeout(() => node.remove(), 160);
  }

  function toast(text, kind, opts) {
    if (kind !== "ok" && kind !== "bad") kind = "info";
    const timeout = opts && typeof opts.timeout === "number" ? opts.timeout : 4200;
    const box = toastContainer();
    const node = el("div", "fx-toast fx-toast-" + kind);
    node.setAttribute("aria-hidden", "true");  // announced by the live regions (announceToast)
    const glyph = el("span", "fx-toast-glyph", TOAST_GLYPH[kind]);
    glyph.setAttribute("aria-hidden", "true");
    node.appendChild(glyph);
    node.appendChild(el("span", "fx-toast-text", String(text)));
    node.addEventListener("click", () => dismissToast(node));
    box.appendChild(node);
    announceToast(String(text), kind);
    const live = box.querySelectorAll(".fx-toast:not([data-leaving])");
    for (let i = 0; i < live.length - MAX_TOASTS; i++) dismissToast(live[i]);
    if (timeout > 0) node.dataset.timer = String(setTimeout(() => dismissToast(node), timeout));
    return node;
  }

  // ---- Busy buttons --------------------------------------------------------------------------------
  const busyButtons = new WeakSet();

  async function withBusy(button, asyncFn) {
    if (!button || busyButtons.has(button)) return undefined;
    busyButtons.add(button);
    const wasDisabled = button.disabled;
    const spinner = el("span", "fx-spinner");
    spinner.setAttribute("aria-hidden", "true");
    button.classList.add("fx-busy");
    button.setAttribute("aria-busy", "true");
    button.prepend(spinner);
    button.disabled = true;
    try {
      return await asyncFn();
    } finally {
      spinner.remove();
      button.classList.remove("fx-busy");
      button.removeAttribute("aria-busy");
      button.disabled = wasDisabled;
      busyButtons.delete(button);
    }
  }

  // ---- Notifications and the tab title -------------------------------------------------------------
  let baseTitle = document.title;
  let titlePrefix = "";   // "⟳ Running: x" / "✓ Done: x" / "✗ Failed: x", or "" for the plain title
  let holdUntilSeen = false;

  function inView() {
    return document.visibilityState === "visible" && document.hasFocus();
  }
  function renderTitle() {
    document.title = titlePrefix ? titlePrefix + " – " + baseTitle : baseTitle;
  }
  function restoreTitleIfSeen() {
    if (!holdUntilSeen || !inView()) return;
    holdUntilSeen = false;
    titlePrefix = "";
    renderTitle();
    document.removeEventListener("visibilitychange", restoreTitleIfSeen);
    window.removeEventListener("focus", restoreTitleIfSeen);
  }
  function dropHold() {
    holdUntilSeen = false;
    document.removeEventListener("visibilitychange", restoreTitleIfSeen);
    window.removeEventListener("focus", restoreTitleIfSeen);
  }

  const notify = {
    // Call inside a click: browsers only allow the permission question after a user gesture.
    ask() {
      if ("Notification" in window && Notification.permission === "default") {
        try {
          const p = Notification.requestPermission();
          if (p && p.catch) p.catch(() => {});
        } catch (e) { /* old callback-only browsers: skip */ }
      }
    },
    start(label) {
      dropHold();
      titlePrefix = "⟳ " + str("notifyRunning", { label });
      renderTitle();
    },
    // ok: true done, false failed, null cancelled (neutral: no failure mark).
    done(label, ok, body) {
      if (ok === null) titlePrefix = "– " + str("notifyCancelled", { label });
      else titlePrefix = (ok ? "✓ " : "✗ ") + str(ok ? "notifyDone" : "notifyFailed", { label });
      renderTitle();
      dropHold();
      holdUntilSeen = true;
      document.addEventListener("visibilitychange", restoreTitleIfSeen);
      window.addEventListener("focus", restoreTitleIfSeen);
      restoreTitleIfSeen();
      if (inView() || !("Notification" in window) || Notification.permission !== "granted") return;
      try {
        const note = new Notification(titlePrefix, { body: body ? String(body) : "", icon: "favicon.svg", tag: "fx-job" });
        note.onclick = () => { window.focus(); note.close(); };
      } catch (e) { /* some browsers allow notifications only from a service worker: the title still says it */ }
    },
    setBase(title) {
      baseTitle = String(title);
      renderTitle();
    },
  };

  // ---- Command palette -----------------------------------------------------------------------------
  // Lower case, no accents: "dieu khien" finds "Điều khiển".
  function fold(s) {
    return String(s || "").toLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g, "").replace(/đ/g, "d");
  }

  const pal = { dlg: null, input: null, list: null, title: null, items: [], shown: [], index: 0, opener: null };

  function buildPalette() {
    if (pal.dlg) return;
    const dlg = el("dialog", "fx-palette");
    const title = el("h2", "fx-visually-hidden", str("paletteTitle"));
    title.id = "fx-pal-title";
    dlg.setAttribute("aria-labelledby", "fx-pal-title");
    const input = el("input", "fx-pal-input");
    input.type = "text";
    input.id = "fx-pal-input";
    input.autocomplete = "off";
    input.spellcheck = false;
    input.placeholder = str("palettePlaceholder");
    input.setAttribute("role", "combobox");
    input.setAttribute("aria-expanded", "true");
    input.setAttribute("aria-controls", "fx-pal-list");
    input.setAttribute("aria-autocomplete", "list");
    input.setAttribute("aria-label", str("paletteTitle"));
    const list = el("ul", "fx-pal-list");
    list.id = "fx-pal-list";
    list.setAttribute("role", "listbox");
    list.setAttribute("aria-label", str("paletteTitle"));
    dlg.append(title, input, list);
    document.body.appendChild(dlg);

    input.addEventListener("input", () => { pal.index = 0; paletteRender(); });
    input.addEventListener("keydown", (e) => {
      const n = pal.shown.length;
      if (e.key === "ArrowDown") { e.preventDefault(); if (n) paletteMove((pal.index + 1) % n); }
      else if (e.key === "ArrowUp") { e.preventDefault(); if (n) paletteMove((pal.index - 1 + n) % n); }
      else if (e.key === "Home" && n) { e.preventDefault(); paletteMove(0); }
      else if (e.key === "End" && n) { e.preventDefault(); paletteMove(n - 1); }
      else if (e.key === "Enter") { e.preventDefault(); paletteRun(pal.index); }
    });
    list.addEventListener("click", (e) => {
      const li = e.target.closest("[data-idx]");
      if (li) paletteRun(Number(li.dataset.idx));
    });
    list.addEventListener("mousemove", (e) => {
      const li = e.target.closest("[data-idx]");
      if (li && Number(li.dataset.idx) !== pal.index) paletteMove(Number(li.dataset.idx), false);
    });
    // A click on the backdrop lands on the dialog element itself.
    dlg.addEventListener("click", (e) => { if (e.target === dlg) paletteClose(); });
    dlg.addEventListener("close", () => {
      if (dlg.open) return;  // reopened before this event arrived: it belongs to the old session
      const opener = pal.opener;
      pal.opener = null;
      if (opener && opener.isConnected && typeof opener.focus === "function") opener.focus();
    });
    Object.assign(pal, { dlg, input, list, title });
  }

  function paletteRender() {
    const tokens = fold(pal.input.value).split(/\s+/).filter(Boolean);
    const scored = [];
    pal.items.forEach((item, order) => {
      const label = fold(item.label);
      const extra = fold([item.hint, item.group].concat(item.keywords || []).join(" "));
      const hay = label + " " + extra;
      if (!tokens.every((tk) => hay.includes(tk))) return;
      // Matches in the label itself come before matches only in hint, group or keywords.
      const inLabel = tokens.every((tk) => label.includes(tk));
      scored.push({ item, rank: inLabel ? 0 : 1, order });
    });
    scored.sort((a, b) => a.rank - b.rank || a.order - b.order);
    pal.shown = scored.map((s) => s.item);
    pal.index = Math.min(pal.index, Math.max(0, pal.shown.length - 1));

    pal.list.textContent = "";
    if (!pal.shown.length) {
      pal.list.appendChild(el("li", "fx-pal-empty", str("paletteEmpty")));
      pal.list.firstChild.setAttribute("role", "presentation");
      pal.input.removeAttribute("aria-activedescendant");
      return;
    }
    let lastGroup = null;
    pal.shown.forEach((item, idx) => {
      if (item.group && item.group !== lastGroup && !tokens.length) {
        const h = el("li", "fx-pal-group", item.group);
        h.setAttribute("role", "presentation");
        pal.list.appendChild(h);
      }
      lastGroup = item.group || null;
      const li = el("li", "fx-pal-item");
      li.id = "fx-pal-opt-" + idx;
      li.dataset.idx = String(idx);
      li.setAttribute("role", "option");
      li.setAttribute("aria-selected", String(idx === pal.index));
      li.appendChild(el("span", "fx-pal-label", item.label));
      if (item.hint) li.appendChild(el("span", "fx-pal-hint", item.hint));
      pal.list.appendChild(li);
    });
    paletteMove(pal.index, true);
  }

  function paletteMove(idx, scroll = true) {
    pal.index = idx;
    pal.list.querySelectorAll("[data-idx]").forEach((li) => {
      const on = Number(li.dataset.idx) === idx;
      li.setAttribute("aria-selected", String(on));
      li.classList.toggle("fx-active", on);
      if (on) {
        pal.input.setAttribute("aria-activedescendant", li.id);
        if (scroll) li.scrollIntoView({ block: "nearest" });
      }
    });
  }

  function paletteRun(idx) {
    const item = pal.shown[idx];
    if (!item) return;
    // The dialog's close event comes after this function: restore focus here, before run(), or it
    // would take focus back from a dialog or field the item just opened.
    const opener = pal.opener;
    pal.opener = null;
    paletteClose();
    if (opener && opener.isConnected && typeof opener.focus === "function") opener.focus();
    if (typeof item.run === "function") item.run();
  }

  function paletteClose() {
    if (pal.dlg && pal.dlg.open) pal.dlg.close();
  }

  const palette = {
    open(items) {
      buildPalette();
      pal.items = Array.isArray(items) ? items.filter((i) => i && typeof i.label === "string") : [];
      if (!pal.dlg.open) {
        pal.opener = document.activeElement;
        pal.input.value = "";
        pal.index = 0;
        pal.dlg.showModal();
      }
      paletteRender();
      pal.input.focus();
    },
    close: paletteClose,
    isOpen() { return !!(pal.dlg && pal.dlg.open); },
  };

  // ---- Activity log drawer -------------------------------------------------------------------------
  const MAX_LOG = 500;
  const LOG_KEY = "fx-log-open";
  const entries = [];  // {text, kind, time}
  const drawer = { root: null, head: null, last: null, badge: null, body: null, list: null, empty: null, clearBtn: null, title: null, open: false, unseen: 0 };

  function hhmmss(d) {
    const p = (n) => String(n).padStart(2, "0");
    return p(d.getHours()) + ":" + p(d.getMinutes()) + ":" + p(d.getSeconds());
  }

  function logRow(entry) {
    const li = el("li", "fx-log-row fx-log-" + entry.kind);
    li.appendChild(el("time", "fx-log-time", entry.time));
    li.appendChild(el("span", "fx-log-text", entry.text));
    return li;
  }

  function logUpdateHead() {
    const lastEntry = entries[entries.length - 1];
    drawer.last.textContent = lastEntry ? lastEntry.time + "  " + lastEntry.text : "";
    drawer.badge.textContent = drawer.unseen > 99 ? "99+" : String(drawer.unseen);
    drawer.badge.hidden = !drawer.unseen;
    drawer.empty.hidden = entries.length > 0;
    drawer.clearBtn.disabled = entries.length === 0;
  }

  function logApplyOpen() {
    drawer.root.classList.toggle("fx-open", drawer.open);
    drawer.head.setAttribute("aria-expanded", String(drawer.open));
    drawer.body.hidden = !drawer.open;
    document.documentElement.classList.toggle("fx-log-open", drawer.open);
    if (drawer.open) {
      drawer.unseen = 0;
      drawer.list.scrollTop = drawer.list.scrollHeight;
    }
    logUpdateHead();
  }

  const log = {
    mount() {
      if (drawer.root && drawer.root.isConnected) return;
      const host = document.querySelector(".main-area") || document.body;
      const root = el("section", "fx-log");
      root.setAttribute("aria-label", str("logTitle"));
      const head = el("button", "fx-log-head");
      head.type = "button";
      head.id = "fx-log-head";
      head.setAttribute("aria-controls", "fx-log-body");
      const title = el("span", "fx-log-title", str("logTitle"));
      const last = el("span", "fx-log-last");
      const badge = el("span", "fx-log-badge");
      badge.hidden = true;
      const chev = el("span", "fx-log-chevron");
      chev.setAttribute("aria-hidden", "true");
      head.append(title, badge, last, chev);
      head.title = str("logToggle");
      const body = el("div", "fx-log-body");
      body.id = "fx-log-body";
      const tools = el("div", "fx-log-tools");
      const clearBtn = el("button", "fx-log-clear", str("logClear"));
      clearBtn.type = "button";
      tools.appendChild(clearBtn);
      const list = el("ol", "fx-log-list");
      list.setAttribute("role", "log");
      list.setAttribute("aria-label", str("logTitle"));
      const empty = el("p", "fx-log-empty", str("logEmpty"));
      body.append(tools, empty, list);
      root.append(head, body);
      host.appendChild(root);
      host.classList.add("fx-has-log");
      document.documentElement.classList.add("fx-log-mounted");
      Object.assign(drawer, { root, head, last, badge, body, list, empty, clearBtn, title });

      head.addEventListener("click", () => log.toggle());
      clearBtn.addEventListener("click", () => log.clear());
      root.addEventListener("keydown", (e) => {
        if (e.key === "Escape" && drawer.open) { log.toggle(false); head.focus(); }
      });
      for (const entry of entries) list.appendChild(logRow(entry));
      drawer.open = load(LOG_KEY) === "1";
      drawer.unseen = 0;
      logApplyOpen();
    },
    add(text, kind) {
      if (kind !== "ok" && kind !== "bad" && kind !== "key") kind = "info";
      const entry = { text: String(text), kind, time: hhmmss(new Date()) };
      entries.push(entry);
      if (entries.length > MAX_LOG) entries.shift();
      if (!drawer.root && document.body) log.mount();
      if (!drawer.root) return;
      const nearEnd = drawer.list.scrollHeight - drawer.list.scrollTop - drawer.list.clientHeight < 40;
      drawer.list.appendChild(logRow(entry));
      while (drawer.list.children.length > MAX_LOG) drawer.list.firstChild.remove();
      if (!drawer.open) drawer.unseen = Math.min(drawer.unseen + 1, 999);
      else if (nearEnd) drawer.list.scrollTop = drawer.list.scrollHeight;
      logUpdateHead();
    },
    clear() {
      entries.length = 0;
      if (!drawer.root) return;
      drawer.list.textContent = "";
      drawer.unseen = 0;
      logUpdateHead();
    },
    toggle(open) {
      if (!drawer.root) log.mount();
      drawer.open = typeof open === "boolean" ? open : !drawer.open;
      store(LOG_KEY, drawer.open ? "1" : "0");
      logApplyOpen();
      return drawer.open;
    },
  };

  // ---- Sidebar rail --------------------------------------------------------------------------------
  const NAV_KEY = "fx-nav-collapsed";
  const narrow = window.matchMedia("(max-width: 900px)");
  const navState = { button: null, collapsed: false };

  function navApply() {
    const effective = navState.collapsed && !narrow.matches;
    document.body.classList.toggle("nav-collapsed", effective);
    document.querySelectorAll(".sidebar .nav-item").forEach((item) => {
      if (effective) {
        const text = item.querySelector(".nav-text");
        if (text) item.title = text.textContent.trim();
      } else {
        item.removeAttribute("title");
      }
    });
    const b = navState.button;
    if (b) {
      b.hidden = narrow.matches;
      b.setAttribute("aria-expanded", String(!effective));
      const label = str(effective ? "navExpand" : "navCollapse");
      b.setAttribute("aria-label", label);
      b.title = label;
    }
  }

  const nav = {
    init(opts) {
      navState.button = (opts && opts.button) || null;
      navState.collapsed = load(NAV_KEY) === "1";
      if (navState.button && !navState.button.dataset.fxNav) {
        navState.button.dataset.fxNav = "1";
        navState.button.addEventListener("click", () => nav.set(!navState.collapsed));
      }
      if (!navState.listening) {
        navState.listening = true;
        const onChange = () => navApply();
        if (narrow.addEventListener) narrow.addEventListener("change", onChange);
        else narrow.addListener(onChange);
      }
      navApply();
    },
    set(collapsed) {
      navState.collapsed = !!collapsed;
      store(NAV_KEY, navState.collapsed ? "1" : "0");
      navApply();
    },
    isCollapsed() { return document.body.classList.contains("nav-collapsed"); },
  };

  // ---- Re-apply strings to what is already on the page ---------------------------------------------
  function refreshTexts() {
    if (pal.dlg) {
      pal.title.textContent = str("paletteTitle");
      pal.input.placeholder = str("palettePlaceholder");
      pal.input.setAttribute("aria-label", str("paletteTitle"));
      pal.list.setAttribute("aria-label", str("paletteTitle"));
      if (pal.dlg.open) paletteRender();
    }
    if (drawer.root) {
      drawer.root.setAttribute("aria-label", str("logTitle"));
      drawer.title.textContent = str("logTitle");
      drawer.head.title = str("logToggle");
      drawer.list.setAttribute("aria-label", str("logTitle"));
      drawer.empty.textContent = str("logEmpty");
      drawer.clearBtn.textContent = str("logClear");
    }
    if (navState.button) navApply();
  }

  window.fxKit = { setStrings, toast, withBusy, notify, palette, log, nav };
})();
