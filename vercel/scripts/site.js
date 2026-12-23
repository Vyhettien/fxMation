// Interactive behaviors for fxMation multi-page web portal: theme/lang toggles, instrument
// viewport showcase, virtual keypad font studio, guide path switcher, copyable code, and lightbox.
(function () {
  "use strict";

  const $ = (sel, root) => (root || document).querySelector(sel);
  const $$ = (sel, root) => Array.from((root || document).querySelectorAll(sel));

  let activeShowcase = "device";
  let activeDashView = "control";

  function t(key) {
    return window.fxI18n ? window.fxI18n.t(key) : key;
  }

  function fold(s) {
    return String(s || "").toLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g, "").replace(/đ/g, "d");
  }

  // ---- Lightweight toast -------------------------------------------------------------------------
  function showToast(message) {
    let stack = $("#toast-stack");
    if (!stack) {
      stack = document.createElement("div");
      stack.id = "toast-stack";
      stack.className = "toast-stack";
      stack.setAttribute("aria-live", "polite");
      document.body.appendChild(stack);
    }
    const item = document.createElement("div");
    item.className = "toast";
    item.textContent = message;
    stack.appendChild(item);
    setTimeout(() => item.remove(), 2200);
  }

  // ---- Theme & Language --------------------------------------------------------------------------
  function syncThemeBtn() {
    const dark = document.documentElement.dataset.theme === "dark";
    const btn = $("#btn-theme");
    const icon = $("#theme-icon");
    if (icon) icon.innerHTML = window.fxIcon(dark ? "sun" : "moon", 16);
    if (btn) {
      const lbl = t(dark ? "nav.themeLight" : "nav.themeDark");
      btn.setAttribute("aria-label", lbl);
      btn.title = lbl;
    }
  }

  function toggleTheme() {
    const next = document.documentElement.dataset.theme === "dark" ? "light" : "dark";
    document.documentElement.dataset.theme = next;
    try { localStorage.setItem("fx-theme", next); } catch (e) {}
    syncThemeBtn();
  }

  function syncLangUI() {
    const lang = window.fxI18n.getLang();
    const code = $("#lang-code");
    if (code) code.textContent = lang === "vi" ? "EN" : "VI";
    const btn = $("#btn-lang");
    if (btn) {
      const lbl = t("nav.langToggle");
      btn.setAttribute("aria-label", lbl);
      btn.title = lbl;
    }
    syncThemeBtn();
    renderShowcase(activeShowcase);
    renderDashView(activeDashView);
    renderPlayground();
  }

  function toggleLang() {
    const next = window.fxI18n.getLang() === "vi" ? "en" : "vi";
    window.fxI18n.setLang(next);
    syncLangUI();
  }

  // ---- Hero Instrument Showcase (index.html) -----------------------------------------------------
  function getShowcaseSpec(key) {
    const lang = window.fxI18n.getLang();
    const map = {
      device: { src: "assets/demo-quadratic.gif", alt: t("hero.scDevice"), cap: t("hero.scDeviceCap"), spec: t("hero.scDeviceSpec"), dark: false },
      lcd: { src: "assets/demo-quadratic-lcd.gif", alt: t("hero.scLcd"), cap: t("hero.scLcdCap"), spec: t("hero.scLcdSpec"), dark: false },
      keylog: { src: "assets/demo-quadratic-keylog.jpg", alt: t("hero.scKeylog"), cap: t("hero.scKeylogCap"), spec: t("hero.scKeylogSpec"), dark: false },
      dashboard: {
        src: lang === "en" ? "assets/dashboard-control-en.png" : "assets/dashboard-control-vi.png",
        alt: t("hero.scDash"),
        cap: t("hero.scDashCap"),
        spec: t("hero.scDashSpec"),
        dark: true,
      },
    };
    return map[key] || map.device;
  }

  function renderShowcase(key) {
    activeShowcase = key;
    const spec = getShowcaseSpec(key);
    const img = $("#showcase-img");
    const cap = $("#showcase-caption");
    const specEl = $("#showcase-spec");
    const frame = $("#showcase-stage");
    if (img) { img.src = spec.src; img.alt = spec.alt; }
    if (cap) cap.textContent = spec.cap;
    if (specEl) specEl.textContent = spec.spec;
    if (frame) frame.classList.toggle("is-dark", spec.dark);
    for (const b of $$("#showcase-seg .inst-tab")) {
      b.setAttribute("aria-pressed", String(b.dataset.sc === key));
    }
  }

  // ---- Dashboard view switcher (features.html) ---------------------------------------------------
  function renderDashView(view) {
    activeDashView = view;
    const lang = window.fxI18n.getLang();
    const img = $("#dash-shot-img");
    if (img) {
      if (view === "gallery") {
        img.src = lang === "en" ? "assets/dashboard-gallery-en.png" : "assets/dashboard-gallery-vi.png";
        img.alt = t("feat.dashGal");
      } else {
        img.src = lang === "en" ? "assets/dashboard-control-en.png" : "assets/dashboard-control-vi.png";
        img.alt = t("feat.dashCtrl");
      }
    }
    for (const b of $$("#dash-view-seg .seg-btn")) {
      b.setAttribute("aria-pressed", String(b.dataset.view === view));
    }
  }

  // ---- Features filter (features.html) -----------------------------------------------------------
  function setFeatureFilter(cat) {
    for (const c of $$("#feat-filter .chip")) {
      c.setAttribute("aria-pressed", String(c.dataset.cat === cat));
    }
    for (const b of $$(".feat-block[data-cat]")) {
      b.hidden = cat !== "all" && b.dataset.cat !== cat;
    }
  }

  // ---- Live fxMation Keys Studio (features.html) -------------------------------------------------
  function renderPlayground() {
    const input = $("#pg-input");
    const stage = $("#pg-stage");
    const styleSel = $("#pg-style");
    const sizeRange = $("#pg-size");
    const sizeVal = $("#pg-size-val");
    if (!input || !stage) return;

    const val = input.value;
    const style = styleSel ? styleSel.value : "auto";
    const size = sizeRange ? Number(sizeRange.value) : 40;

    stage.dataset.style = style;
    stage.style.setProperty("--pg-size", size + "px");
    if (sizeVal) sizeVal.textContent = size + "px";

    if (!val.trim()) {
      stage.textContent = t("feat.pgEmpty");
      stage.style.fontFamily = "var(--font-text)";
      stage.style.fontSize = "14px";
      stage.style.color = "var(--muted)";
    } else {
      stage.style.fontFamily = "";
      stage.style.fontSize = "";
      stage.style.color = "";
      stage.textContent = val;
    }
  }

  // ---- Guide path selector & install platform switcher (guide.html) ------------------------------
  function setGuidePath(path) {
    for (const btn of $$("#guide-path .path-card")) {
      btn.setAttribute("aria-pressed", String(btn.dataset.path === path));
    }
    for (const card of $$("[data-track]")) {
      const tr = card.dataset.track;
      card.hidden = path !== "all" && tr !== "both" && tr !== path;
    }
  }

  function setInstallPlatform(plat) {
    for (const b of $$("#install-seg .seg-btn")) {
      b.setAttribute("aria-pressed", String(b.dataset.plat === plat));
    }
    for (const pane of $$("[data-install-pane]")) {
      pane.hidden = pane.dataset.installPane !== plat;
    }
  }

  // ---- Troubleshooting search (guide.html) -------------------------------------------------------
  function filterTrouble() {
    const input = $("#trouble-search");
    const empty = $("#trouble-empty");
    if (!input) return;
    const tokens = fold(input.value).split(/\s+/).filter(Boolean);
    let shown = 0;
    for (const card of $$("#trouble-list .trouble-card")) {
      const ok = tokens.every((tk) => fold(card.textContent).includes(tk));
      card.hidden = !ok;
      if (ok) shown++;
    }
    if (empty) empty.hidden = shown > 0;
  }

  // ---- Copy helper -------------------------------------------------------------------------------
  async function copyText(text, btn) {
    let ok = false;
    try {
      await navigator.clipboard.writeText(text);
      ok = true;
    } catch (e) {
      const ta = document.createElement("textarea");
      ta.value = text;
      ta.style.position = "fixed";
      ta.style.opacity = "0";
      document.body.appendChild(ta);
      ta.select();
      try { ok = document.execCommand("copy"); } catch (err) {}
      ta.remove();
    }
    showToast(ok ? t("common.copied") : text);
    if (btn && ok) {
      const lbl = btn.querySelector("[data-copy-label]");
      if (lbl) {
        lbl.textContent = t("common.copied");
        setTimeout(() => { lbl.textContent = t("common.copy"); }, 1400);
      }
    }
  }

  // ---- Lightbox ----------------------------------------------------------------------------------
  function openLightbox(src, title, caption) {
    const dlg = $("#lightbox");
    const img = $("#lb-img");
    const h = $("#lb-title");
    const cap = $("#lb-caption");
    if (!dlg || !img) return;
    img.src = src;
    img.alt = title || "";
    if (h) h.textContent = title || "fxMation";
    if (cap) {
      cap.textContent = caption || "";
      cap.hidden = !caption;
    }
    if (!dlg.open) dlg.showModal();
  }

  // ---- Init --------------------------------------------------------------------------------------
  function init() {
    window.fxHydrateIcons(document);
    window.fxI18n.apply(document);
    syncLangUI();

    $("#btn-theme")?.addEventListener("click", toggleTheme);
    $("#btn-lang")?.addEventListener("click", toggleLang);

    // Mobile menu
    const menuBtn = $("#btn-menu");
    const mobileNav = $("#mobile-nav");
    menuBtn?.addEventListener("click", () => {
      if (!mobileNav) return;
      const open = mobileNav.hidden;
      mobileNav.hidden = !open;
      menuBtn.setAttribute("aria-expanded", String(open));
    });

    // Showcase
    for (const b of $$("#showcase-seg .inst-tab")) {
      b.addEventListener("click", () => renderShowcase(b.dataset.sc));
    }
    $("#showcase-stage")?.addEventListener("click", () => {
      const spec = getShowcaseSpec(activeShowcase);
      openLightbox(spec.src, spec.alt, spec.cap);
    });

    // Dashboard switcher
    for (const b of $$("#dash-view-seg .seg-btn")) {
      b.addEventListener("click", () => renderDashView(b.dataset.view));
    }
    $("#dash-shot-stage")?.addEventListener("click", () => {
      const img = $("#dash-shot-img");
      if (img) openLightbox(img.src, img.alt, t("feat.dashSub"));
    });

    // Feature category chips
    for (const c of $$("#feat-filter .chip")) {
      c.addEventListener("click", () => setFeatureFilter(c.dataset.cat));
    }

    // Copy prompts, code blocks & inline syntax chips
    for (const btn of $$(".prompt-btn")) {
      btn.addEventListener("click", () => {
        const s = btn.querySelector("[data-prompt-text]");
        if (s) copyText(s.textContent.trim(), btn);
      });
    }
    for (const btn of $$("[data-copy-target]")) {
      btn.addEventListener("click", () => {
        const pre = document.getElementById(btn.dataset.copyTarget);
        if (pre) copyText(pre.textContent.trim(), btn);
      });
    }
    for (const btn of $$("[data-copy-inline]")) {
      btn.addEventListener("click", () => copyText(btn.dataset.copyInline, btn));
    }

    // Zoomable media
    for (const el of $$("[data-zoom-src]")) {
      el.addEventListener("click", () => {
        const tEl = el.dataset.zoomTitle ? $(el.dataset.zoomTitle) : null;
        openLightbox(el.dataset.zoomSrc, tEl ? tEl.textContent : "fxMation", "");
      });
    }

    // Font Studio & Virtual Keypad
    $("#pg-input")?.addEventListener("input", renderPlayground);
    $("#pg-style")?.addEventListener("change", renderPlayground);
    $("#pg-size")?.addEventListener("input", renderPlayground);
    for (const c of $$("[data-pg-preset]")) {
      c.addEventListener("click", () => {
        const inp = $("#pg-input");
        if (inp) { inp.value = c.dataset.pgPreset; renderPlayground(); inp.focus(); }
      });
    }
    for (const vk of $$("#pg-keypad .vkey")) {
      vk.addEventListener("click", () => {
        const inp = $("#pg-input");
        if (!inp) return;
        const tok = vk.dataset.vkey || "";
        const needsSpace = inp.value.length > 0 && !/\s$/.test(inp.value) && /[a-zA-Z]$/.test(inp.value) && /^[a-zA-Z]/.test(tok);
        inp.value += (needsSpace ? " " : "") + tok;
        renderPlayground();
        inp.focus();
      });
    }
    $("#pg-clear")?.addEventListener("click", () => {
      const inp = $("#pg-input");
      if (inp) { inp.value = ""; renderPlayground(); inp.focus(); }
    });
    $("#pg-reset")?.addEventListener("click", () => {
      const inp = $("#pg-input");
      if (inp) { inp.value = "x^2-4x+3=a0SOLVE="; renderPlayground(); }
    });

    // Guide path & install switcher & troubleshooting
    for (const btn of $$("#guide-path .path-card")) {
      btn.addEventListener("click", () => setGuidePath(btn.dataset.path));
    }
    for (const b of $$("#install-seg .seg-btn")) {
      b.addEventListener("click", () => setInstallPlatform(b.dataset.plat));
    }
    setInstallPlatform("claude");
    $("#trouble-search")?.addEventListener("input", filterTrouble);

    // Lightbox close
    const lb = $("#lightbox");
    $("#lb-close")?.addEventListener("click", () => lb && lb.close());
    lb?.addEventListener("click", (e) => { if (e.target === lb) lb.close(); });
  }

  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", init, { once: true });
  } else {
    init();
  }
})();
