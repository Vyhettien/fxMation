// fxMation render gallery. The calculator on the left is assembled from the rendered parts at their
// places on the face (coordinates from src/render/src/face.cpp and src/common/keys.inc); its keys
// drive the viewer, and its LCD reads out the selected picture in 5x7 dot-matrix text.
// Data: window.FX_ASSETS from manifest.js (written by fxMation-dashboard). Plain script, file:// safe.
(function () {
  "use strict";

  const assets = (window.FX_ASSETS || { assets: [] }).assets;
  const $ = (id) => document.getElementById(id);
  const byId = new Map(assets.map((a) => [a.id, a]));
  const imgFor = (id) => (byId.get(id) || {}).png;

  // ---- Groups: the MENU list --------------------------------------------------------------------
  const GROUPS = [
    { id: "faces", title: "Faces", short: "Faces", lcd: "FACES" },
    { id: "keys", title: "Keys", short: "Keys", lcd: "KEYS" },
    { id: "display", title: "Screen", short: "Screen", lcd: "SCREEN" },
    { id: "icons", title: "Status icons", short: "Icons", lcd: "ICONS" },
    { id: "preview", title: "Status row", short: "Row", lcd: "STATUS ROW" },
  ].filter((g) => assets.some((a) => a.section === g.id));
  const order = GROUPS.flatMap((g) => assets.filter((a) => a.section === g.id));
  const groupOf = (a) => GROUPS.findIndex((g) => g.id === a.section);

  const BACKGROUNDS = ["checker", "light", "dark", "lcd", "case"];
  const defaults = { bg: "checker", fmt: "png", scale: 3, zoom: 0 };  // zoom 0 = fit
  const state = Object.assign({}, defaults, loadSettings(), {
    selected: order.length ? order[0].id : null,
    previous: null,
    mode: "",  // "", "shift", "alpha", "menu"
  });

  function loadSettings() {
    try {
      const s = JSON.parse(localStorage.getItem("fxmation-dashboard") || "{}");
      return {
        bg: BACKGROUNDS.includes(s.bg) ? s.bg : defaults.bg,
        fmt: s.fmt === "svg" ? "svg" : "png",
        scale: [1, 2, 3].includes(s.scale) ? s.scale : defaults.scale,
        zoom: Number.isInteger(s.zoom) && s.zoom >= 0 && s.zoom <= 16 ? s.zoom : 0,
      };
    } catch (e) { return {}; }
  }

  function saveSettings() {
    try {
      const { bg, fmt, scale, zoom } = state;
      localStorage.setItem("fxmation-dashboard", JSON.stringify({ bg, fmt, scale, zoom }));
    } catch (e) { /* storage blocked: settings just do not persist */ }
  }

  const current = () => byId.get(state.selected) || null;

  // The file shown for an asset: { src, w, h, bytes, label }.
  function shown(a) {
    if (state.fmt === "svg") return { src: a.svg, w: a.w, h: a.h, bytes: a.svgBytes, label: "SVG" };
    if (a.scales) {
      const s = a.scales[state.scale - 1];
      return { src: s.png, w: s.w, h: s.h, bytes: s.bytes, label: "PNG " + state.scale + "X" };
    }
    return { src: a.png, w: a.w, h: a.h, bytes: a.pngBytes, label: "PNG" };
  }

  const kb = (n) => (n < 1024 ? n + " B" : (n / 1024).toFixed(n < 10240 ? 1 : 0) + " KB");

  // ---- 5x7 dot-matrix font (rows top to bottom, bit 4 = left dot) ------------------------------
  const FONT = {
    "0": [14, 17, 19, 21, 25, 17, 14], "1": [4, 12, 4, 4, 4, 4, 14], "2": [14, 17, 1, 2, 4, 8, 31],
    "3": [31, 2, 4, 2, 1, 17, 14], "4": [2, 6, 10, 18, 31, 2, 2], "5": [31, 16, 30, 1, 1, 17, 14],
    "6": [6, 8, 16, 30, 17, 17, 14], "7": [31, 1, 2, 4, 8, 8, 8], "8": [14, 17, 17, 14, 17, 17, 14],
    "9": [14, 17, 17, 15, 1, 2, 12],
    A: [14, 17, 17, 17, 31, 17, 17], B: [30, 17, 17, 30, 17, 17, 30], C: [14, 17, 16, 16, 16, 17, 14],
    D: [28, 18, 17, 17, 17, 18, 28], E: [31, 16, 16, 30, 16, 16, 31], F: [31, 16, 16, 30, 16, 16, 16],
    G: [14, 17, 16, 23, 17, 17, 15], H: [17, 17, 17, 31, 17, 17, 17], I: [14, 4, 4, 4, 4, 4, 14],
    J: [7, 2, 2, 2, 2, 18, 12], K: [17, 18, 20, 24, 20, 18, 17], L: [16, 16, 16, 16, 16, 16, 31],
    M: [17, 27, 21, 21, 17, 17, 17], N: [17, 17, 25, 21, 19, 17, 17], O: [14, 17, 17, 17, 17, 17, 14],
    P: [30, 17, 17, 30, 16, 16, 16], Q: [14, 17, 17, 17, 21, 18, 13], R: [30, 17, 17, 30, 20, 18, 17],
    S: [15, 16, 16, 14, 1, 1, 30], T: [31, 4, 4, 4, 4, 4, 4], U: [17, 17, 17, 17, 17, 17, 14],
    V: [17, 17, 17, 17, 17, 10, 4], W: [17, 17, 17, 21, 21, 21, 10], X: [17, 17, 10, 4, 10, 17, 17],
    Y: [17, 17, 17, 10, 4, 4, 4], Z: [31, 1, 2, 4, 8, 16, 31],
    " ": [0, 0, 0, 0, 0, 0, 0], "_": [0, 0, 0, 0, 0, 0, 31], ".": [0, 0, 0, 0, 0, 12, 12],
    ":": [0, 12, 12, 0, 12, 12, 0], "-": [0, 0, 0, 31, 0, 0, 0], "/": [0, 1, 2, 4, 8, 16, 0],
    "×": [0, 17, 10, 4, 10, 17, 0], "(": [2, 4, 8, 8, 8, 4, 2], ")": [8, 4, 2, 2, 2, 4, 8],
    "+": [0, 4, 4, 31, 4, 4, 0], "=": [0, 0, 31, 0, 31, 0, 0], "@": [14, 17, 1, 13, 21, 21, 14],
  };
  const LCD_COLS = 32;  // 192 dots / 6 per character

  // Seven text lines; a line starting with ">" is right-aligned, like a calculator result.
  function drawLcd(lines) {
    const c = $("lcd-dots");
    const g = c.getContext("2d");
    g.clearRect(0, 0, c.width, c.height);
    g.fillStyle = "#1D2321";
    lines.slice(0, 7).forEach((raw, row) => {
      const right = raw.startsWith(">");
      let text = (right ? raw.slice(1) : raw).toUpperCase();
      if (text.length > LCD_COLS) text = text.slice(0, LCD_COLS);
      const x0 = right ? (LCD_COLS - text.length) * 6 : 0;
      for (let i = 0; i < text.length; i++) {
        const glyph = FONT[text[i]] || FONT[" "];
        for (let y = 0; y < 7; y++)
          for (let x = 0; x < 5; x++)
            if (glyph[y] & (16 >> x)) g.fillRect((x0 + i * 6 + x) * 2, (row * 9 + y) * 2, 2, 2);
      }
    });
    c.setAttribute("aria-label", "Screen: " + lines.filter(Boolean).map((l) => l.replace(/^>/, "")).join(", "));
  }

  function lcdLines() {
    if (state.mode === "menu") {
      const lines = ["MENU"];
      GROUPS.forEach((g, i) => {
        const n = assets.filter((a) => a.section === g.id).length;
        const left = i + 1 + ":" + g.lcd;
        lines.push(left + " ".repeat(Math.max(1, LCD_COLS - left.length - String(n).length)) + n);
      });
      while (lines.length < 6) lines.push("");
      lines.push(">PRESS 1-" + GROUPS.length + "  AC:BACK");
      return lines;
    }
    const a = current();
    if (!a) return ["NO PICTURES", "", "RUN BUILD.PS1 -RENDER"];
    const f = shown(a);
    const gi = groupOf(a);
    const inGroup = order.filter((x) => x.section === a.section);
    const pos = inGroup.indexOf(a) + 1;
    const hint = state.mode === "shift" ? "SHIFT 1-" + GROUPS.length + ":GROUP"
      : state.mode === "alpha" ? "ALPHA 1-3:ICON FILE"
      : "";
    return [
      a.id,
      GROUPS[gi].lcd + " " + String(pos).padStart(2, "0") + "/" + String(inGroup.length).padStart(2, "0"),
      f.w + "×" + f.h + " " + f.label,
      kb(f.bytes) + " " + (a.alpha ? "TRANSPARENT" : "OPAQUE"),
      "BG " + state.bg,
      hint,
      ">ZOOM " + (state.zoom ? state.zoom + ":1" : "FIT"),
    ];
  }

  // ---- Device: keys at their face coordinates ---------------------------------------------------
  const FN_X = [94, 172, 250, 329, 406, 484], FN_Y = [575, 640, 706, 772];
  const NUM_X = [96, 189, 282, 375, 468], NUM_Y = [841, 921, 1001, 1081];
  const ROUND = [[99, 479], [169, 479], [427, 479], [496, 479]];
  const keyEls = new Map();  // action name -> button

  function place(el, x, y, w, h) {
    el.style.left = x + "px";
    el.style.top = y + "px";
    if (w) el.style.width = w + "px";
    if (h) el.style.height = h + "px";
  }

  function label(parent, text, colour, x, y, align) {
    const el = document.createElement("span");
    el.className = "label " + colour;
    el.textContent = text;
    el.style.top = y + "px";
    if (align === "right") el.style.right = (644 - x) + "px";
    else if (align === "center") { el.style.left = x + "px"; el.style.transform = "translateX(-50%)"; }
    else el.style.left = x + "px";
    parent.appendChild(el);
  }

  // A key: picture + legend; `action` null makes it decorative (blank, not focusable).
  function key(parent, kind, part, x, y, w, h, legend, action, aria) {
    const b = document.createElement("button");
    b.type = "button";
    b.className = "key " + kind;
    place(b, x, y, w, h);
    const img = document.createElement("img");
    img.src = imgFor(part) || "";
    img.alt = "";
    b.appendChild(img);
    if (legend) {
      const s = document.createElement("span");
      s.className = "legend";
      s.textContent = legend;
      b.appendChild(s);
    }
    if (action) {
      b.setAttribute("aria-label", aria || legend);
      b.addEventListener("click", () => press(action));
      keyEls.set(action, b);
    } else {
      b.classList.add("blank");
      b.tabIndex = -1;
      b.setAttribute("aria-hidden", "true");
    }
    parent.appendChild(b);
    return b;
  }

  function buildDevice() {
    const keys = $("keys");
    keys.textContent = "";

    // Round keys and their labels (SHIFT yellow, ALPHA red, MENU and ON white, as on the face).
    const round = [
      ["SHIFT", "yellow", "shift", "SHIFT: then 1 to 5 jumps to a group"],
      ["ALPHA", "red", "alpha", "ALPHA: then 1 to 3 picks the icon file size"],
      ["MENU", "white", "menu", "MENU: list the groups on the screen"],
      ["ON", "white", "on", "ON: reset the view and go to the first picture"],
    ];
    round.forEach(([name, colour, action, aria], i) => {
      const [x, y] = ROUND[i];
      key(keys, "key-round", "Round_face_key", x - 5, y - 5, 59, 59, "", action, aria);
      label(keys, name, colour, x + 24.5, y - 22, "center");
    });

    // Cursor pad: one picture, four hit areas.
    const pad = document.createElement("img");
    pad.className = "pad-img";
    pad.src = imgFor("DPad_face_key") || "";
    pad.alt = "";
    keys.appendChild(pad);
    const hits = [
      ["up", 290, 470, 65, 44, "Previous group"],
      ["down", 290, 559, 65, 44, "Next group"],
      ["left", 226, 513, 62, 47, "Previous picture"],
      ["right", 357, 513, 62, 47, "Next picture"],
    ];
    for (const [action, x, y, w, h, aria] of hits) {
      const b = document.createElement("button");
      b.type = "button";
      b.className = "pad-hit";
      place(b, x, y, w, h);
      b.setAttribute("aria-label", aria);
      b.addEventListener("click", () => press(action));
      keyEls.set(action, b);
      keys.appendChild(b);
    }

    // Black keys: backgrounds and formats on the top two rows, the rest blank.
    const fn = [
      [["bg:checker", "Checker"], ["bg:light", "Light"], null, null, ["bg:dark", "Dark"], ["bg:lcd", "LCD"]],
      [["bg:case", "Case"], ["fmt:png", "PNG"], ["fmt:svg", "SVG"], ["scale:1", "Icon 1x"], ["scale:2", "Icon 2x"], ["scale:3", "Icon 3x"]],
    ];
    for (let r = 0; r < 4; r++)
      for (let c = 0; c < 6; c++) {
        if (r === 0 && (c === 2 || c === 3)) continue;  // the cursor pad sits there
        const def = fn[r] && fn[r][c];
        const b = key(keys, "key-fn", "Black_face_key", FN_X[c] + 1.5, FN_Y[r] + 1, 65, 38,
          def ? def[1] : "", def ? def[0] : null, def ? (r === 1 && c > 2 ? def[1] + " file" : def[1] + (r === 0 || c === 0 ? " background" : " format")) : "");
        if (def) b.setAttribute("aria-pressed", "false");
      }
    label(keys, "Background", "white", FN_X[0] + 2, FN_Y[0] - 17);
    label(keys, "Picture file", "white", FN_X[1] + 2, FN_Y[1] - 17);

    // Light keys, as on the face: digits zoom, operators move and zoom, = opens the file.
    const num = [
      [["7", "d:7"], ["8", "d:8"], ["9", "d:9"], ["DEL", "del", "blue"], ["AC", "ac", "blue"]],
      [["4", "d:4"], ["5", "d:5"], ["6", "d:6"], ["×", "zoomin"], ["÷", "zoomout"]],
      [["1", "d:1"], ["2", "d:2"], ["3", "d:3"], ["+", "next"], ["−", "prev"]],
      [["0", "d:0"], [".", null], ["×10ˣ", null, "", "small"], ["Ans", "ans", "", "small"], ["=", "open", "eq"]],
    ];
    const aria = {
      del: "DEL: back to the picture", ac: "AC: cancel and fit the picture", zoomin: "Zoom in", zoomout: "Zoom out",
      next: "Next picture", prev: "Previous picture", ans: "Ans: the picture shown before", open: "Open the shown file",
    };
    for (let r = 0; r < 4; r++)
      for (let c = 0; c < 5; c++) {
        const [legend, action, colour, size] = num[r][c];
        const part = colour === "blue" ? "Blue_face_key" : colour === "eq" ? "Equals_face_key" : "White_face_key";
        const kind = "key-num" + (colour === "blue" ? " key-blue" : colour === "eq" ? " key-eq" : "") + (size ? " " + size : "");
        const digit = action && action.startsWith("d:");
        key(keys, kind, part, NUM_X[c] - 0.5, NUM_Y[r] + 1, 81, 57, legend, action,
          digit ? "Digit " + legend + ": zoom " + (legend === "0" ? "to fit" : legend + " to 1") : aria[action]);
      }

    // Labels above the light keys: SHIFT functions in yellow (left), ALPHA in red (right), plain
    // functions in white, as the face prints them.
    const above = (r, c) => [NUM_X[c] - 0.5, NUM_Y[r] + 1 - 18];
    const digitPos = { 1: [2, 0], 2: [2, 1], 3: [2, 2], 4: [1, 0], 5: [1, 1] };
    GROUPS.forEach((g, i) => {
      const [r, c] = digitPos[i + 1];
      const [x, y] = above(r, c);
      label(keys, g.short, "yellow", x + 2, y);
    });
    for (const d of [1, 2, 3]) {
      const [r, c] = digitPos[d];
      const [x, y] = above(r, c);
      label(keys, d + "x", "red", x + 79, y, "right");
    }
    const white = [[3, 0, "Fit"], [1, 3, "Zoom in"], [1, 4, "Zoom out"], [2, 3, "Next"], [2, 4, "Prev"], [3, 3, "Back"], [3, 4, "Open"]];
    for (const [r, c, text] of white) {
      const [x, y] = above(r, c);
      label(keys, text, "white", x + 40.5, y, "center");
    }
  }

  // Status icons at their LCD columns (2x files).
  function buildIcons() {
    const row = $("lcd-icons");
    row.textContent = "";
    for (const a of assets.filter((x) => x.section === "icons")) {
      const b = document.createElement("button");
      b.type = "button";
      b.dataset.id = a.id;
      b.style.left = (a.col >= 0 ? a.col * 2 : 0) + "px";
      b.setAttribute("aria-label", a.name + " icon");
      const img = document.createElement("img");
      img.src = a.scales ? a.scales[1].png : a.png;
      img.alt = "";
      img.style.width = a.w * 2 + "px";
      b.appendChild(img);
      b.addEventListener("click", () => select(a.id));
      row.appendChild(b);
    }
  }

  // Lit: S in SHIFT mode, A in ALPHA mode, the selected icon, and the arrows where the d-pad can go.
  function lightIcons() {
    const a = current();
    const gi = a ? groupOf(a) : -1;
    const inGroup = a ? order.filter((x) => x.section === a.section) : [];
    const pos = a ? inGroup.indexOf(a) : -1;
    const lit = new Set();
    if (state.mode === "shift") lit.add(0);
    if (state.mode === "alpha") lit.add(1);
    if (gi > 0) lit.add(16);                         // up
    if (gi >= 0 && gi < GROUPS.length - 1) lit.add(15);  // down
    if (pos > 0) lit.add(14);                         // left
    if (pos >= 0 && pos < inGroup.length - 1) lit.add(17);  // right
    for (const b of $("lcd-icons").children) {
      const icon = byId.get(b.dataset.id);
      const n = Number(icon.kind);
      b.classList.toggle("lit", lit.has(n) || b.dataset.id === state.selected);
    }
  }

  // ---- Catalog -----------------------------------------------------------------------------------
  function buildCatalog() {
    const nav = $("catalog-groups");  // the logo above it stays
    nav.textContent = "";
    GROUPS.forEach((g, i) => {
      const items = order.filter((a) => a.section === g.id);
      const sec = document.createElement("section");
      sec.className = "menu-group group-" + g.id;
      const h = document.createElement("h2");
      h.className = "menu-title";
      h.innerHTML = '<span class="n"></span><span class="t"></span><span class="count"></span>';
      h.querySelector(".n").textContent = String(i + 1);
      h.querySelector(".t").textContent = g.title;
      h.querySelector(".count").textContent = String(items.length);
      const tiles = document.createElement("div");
      tiles.className = "tiles";
      for (const a of items) {
        const b = document.createElement("button");
        b.type = "button";
        b.className = "tile";
        b.dataset.id = a.id;
        b.title = a.id;
        b.setAttribute("aria-label", a.id);
        const img = document.createElement("img");
        img.src = a.scales ? a.scales[2].png : a.png;
        img.alt = "";
        img.loading = "lazy";
        b.appendChild(img);
        b.addEventListener("click", () => select(a.id));
        tiles.appendChild(b);
      }
      sec.append(h, tiles);
      nav.appendChild(sec);
    });
  }

  // ---- Viewer ------------------------------------------------------------------------------------
  function renderViewer() {
    const a = current();
    const stage = $("stage");
    stage.textContent = "";
    $("view-files").textContent = "";
    if (!a) { $("view-title").textContent = "No pictures"; return; }
    $("view-title").textContent = a.id;
    const f = shown(a);
    const pixelArt = a.section === "icons" || a.section === "preview";
    const img = document.createElement("img");
    img.src = f.src;
    img.alt = a.id;
    let z = state.zoom;
    if (!z) {
      // Fit: the whole picture, as large as the stage allows; pixel art by whole steps only.
      const fw = (stage.clientWidth - 40) / f.w, fh = (stage.clientHeight - 40) / f.h;
      z = Math.min(fw, fh);
      if (pixelArt && z > 1) z = Math.floor(z);
    }
    img.style.width = f.w * z + "px";
    img.style.height = f.h * z + "px";
    stage.classList.toggle("pixelated", pixelArt || z >= 2);
    stage.appendChild(img);

    const links = [["Open SVG", a.svg]];
    if (a.scales) a.scales.forEach((s, i) => links.push(["PNG " + (i + 1) + "x", s.png]));
    else links.push(["Open PNG", a.png]);
    for (const [text, href] of links) {
      const l = document.createElement("a");
      l.href = href;
      l.target = "_blank";
      l.rel = "noopener";
      l.textContent = text;
      $("view-files").appendChild(l);
    }
  }

  // ---- State changes -----------------------------------------------------------------------------
  function render() {
    document.body.dataset.bg = state.bg;
    drawLcd(lcdLines());
    lightIcons();
    renderViewer();
    for (const el of document.querySelectorAll(".tile, .lcd-icons button"))
      el.setAttribute("aria-current", String(el.dataset.id === state.selected));
    const on = { ["bg:" + state.bg]: 1, ["fmt:" + state.fmt]: 1, ["scale:" + state.scale]: 1 };
    for (const [action, el] of keyEls) {
      if (action.includes(":") && !action.startsWith("d:")) {
        el.classList.toggle("on", !!on[action]);
        el.setAttribute("aria-pressed", String(!!on[action]));
      }
    }
    for (const m of ["shift", "alpha", "menu"]) {
      const el = keyEls.get(m);
      if (el) el.classList.toggle("on", state.mode === m);
    }
    saveSettings();
  }

  function select(id, keepFocus) {
    if (!byId.has(id)) return;
    if (id !== state.selected) state.previous = state.selected;
    state.selected = id;
    state.mode = "";
    if (location.hash !== "#" + id) history.replaceState(null, "", "#" + id);
    render();
    const tile = document.querySelector('.tile[data-id="' + CSS.escape(id) + '"]');
    if (tile && !keepFocus) tile.scrollIntoView({ block: "nearest" });
    $("announce").textContent = id;
  }

  function step(delta) {
    const i = order.findIndex((a) => a.id === state.selected);
    select(order[(i + delta + order.length) % order.length].id);
  }

  function stepGroup(delta) {
    const a = current();
    if (!a) return;
    const gi = Math.min(GROUPS.length - 1, Math.max(0, groupOf(a) + delta));
    jumpGroup(gi);
  }

  function jumpGroup(gi) {
    const first = order.find((a) => a.section === GROUPS[gi].id);
    if (first) select(first.id);
  }

  // Every key press goes through here, from the mouse or the keyboard.
  function press(action) {
    flash(action);
    const mode = state.mode;
    if (action.startsWith("d:")) {
      const d = Number(action.slice(2));
      if ((mode === "shift" || mode === "menu") && d >= 1 && d <= GROUPS.length) { jumpGroup(d - 1); return; }
      if (mode === "alpha" && d >= 1 && d <= 3) { state.scale = d; state.mode = ""; render(); return; }
      state.mode = "";
      state.zoom = d;
      render();
      return;
    }
    const [name, value] = action.split(":");
    switch (name) {
      case "shift": case "alpha": case "menu":
        state.mode = mode === name ? "" : name; break;
      case "on":
        Object.assign(state, defaults, { mode: "" });
        if (order.length) { select(order[0].id); return; }
        break;
      case "ac": state.mode = ""; state.zoom = 0; break;
      case "del": state.mode = ""; break;
      case "bg": state.bg = value; state.mode = ""; break;
      case "fmt": state.fmt = value; state.mode = ""; break;
      case "scale": state.scale = Number(value); state.mode = ""; break;
      case "zoomin": state.zoom = state.zoom ? Math.min(16, state.zoom * 2) : 2; state.mode = ""; break;
      case "zoomout": state.zoom = state.zoom > 1 ? Math.floor(state.zoom / 2) : 0; state.mode = ""; break;
      case "next": case "right": step(1); return;
      case "prev": case "left": step(-1); return;
      case "up": stepGroup(-1); return;
      case "down": stepGroup(1); return;
      case "ans": if (state.previous) { select(state.previous); return; } break;
      case "open": {
        const a = current();
        if (a) window.open(shown(a).src, "_blank", "noopener");
        state.mode = "";
        break;
      }
    }
    render();
  }

  // Shows which device key a keyboard shortcut pressed.
  function flash(action) {
    const el = keyEls.get(action);
    if (!el) return;
    el.classList.add("pressed");
    setTimeout(() => el.classList.remove("pressed"), 120);
  }

  const KEYBOARD = {
    ArrowLeft: "left", ArrowRight: "right", ArrowUp: "up", ArrowDown: "down",
    "+": "next", "-": "prev", "*": "zoomin", "/": "zoomout", Enter: "open", "=": "open",
    Escape: "ac", Backspace: "del", s: "shift", S: "shift", a: "alpha", A: "alpha", m: "menu", M: "menu",
  };

  document.addEventListener("keydown", (e) => {
    if (e.ctrlKey || e.metaKey || e.altKey) return;
    // Enter and Space on a focused button press that button, not the = key.
    if ((e.key === "Enter" || e.key === " ") && e.target.closest && e.target.closest("button")) return;
    const action = /^[0-9]$/.test(e.key) ? "d:" + e.key : KEYBOARD[e.key];
    if (!action) return;
    e.preventDefault();
    press(action);
  });

  // ---- Device scale: whole calculator in view on desktops, full width on phones -----------------
  function fit() {
    const narrow = window.matchMedia("(max-width: 859px)").matches;
    const s = narrow
      ? Math.min(1, (document.documentElement.clientWidth - 20) / 644)
      : Math.min(1, (window.innerHeight - 32) / 1250);
    document.documentElement.style.setProperty("--s", s.toFixed(4));
  }

  // ---- Start ---------------------------------------------------------------------------------------
  $("empty").hidden = assets.length > 0;
  $("view-hint").textContent =
    "Use the calculator: the d-pad or arrow keys step through pictures (up and down change group), " +
    "digits zoom (0 fits), × and ÷ zoom in and out, = opens the file, Ans goes back. " +
    "SHIFT then 1–5 jumps to a group; ALPHA then 1–3 picks the icon file size.";
  fit();
  buildDevice();
  buildIcons();
  buildCatalog();
  const fromHash = decodeURIComponent(location.hash.slice(1));
  if (byId.has(fromHash)) state.selected = fromHash;
  render();
  let resizeTimer = 0;
  window.addEventListener("resize", () => {
    clearTimeout(resizeTimer);
    resizeTimer = setTimeout(() => { fit(); renderViewer(); }, 80);
  });
})();
