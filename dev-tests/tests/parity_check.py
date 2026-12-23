"""Automated parity & no-drift guard for fxMation (manifests, hooks, skills, i18n, docs)."""
from __future__ import annotations

import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
PLUGIN = REPO / "plugins" / "fxMation"
WEB = PLUGIN / "src" / "dashboard" / "web"

errors: list[str] = []


def check(cond: bool, msg: str) -> None:
    if not cond:
        errors.append(msg)


def check_manifests() -> None:
    c_path = PLUGIN / ".claude-plugin" / "plugin.json"
    a_path = PLUGIN / ".antigravity-plugin" / "plugin.json"
    c = json.loads(c_path.read_text(encoding="utf-8"))
    a = json.loads(a_path.read_text(encoding="utf-8"))
    for field in ("name", "displayName", "version", "description", "author", "homepage", "repository", "license", "keywords"):
        check(c.get(field) == a.get(field), f"manifest parity mismatch on '{field}'")
    icon_rel = c.get("icon", "").lstrip("./")
    logo_rel = a.get("logo", "").lstrip("./")
    check((PLUGIN / icon_rel).is_file(), f"Claude manifest icon missing: {icon_rel}")
    check((PLUGIN / logo_rel).is_file(), f"Antigravity manifest logo missing: {logo_rel}")
    check(isinstance(a.get("suggestedPrompts"), list) and len(a["suggestedPrompts"]) >= 3, "suggestedPrompts missing")


def check_hooks() -> None:
    ch = json.loads((PLUGIN / "hooks" / "hooks.json").read_text(encoding="utf-8"))
    ah = json.loads((PLUGIN / "hooks.json").read_text(encoding="utf-8"))
    check("SessionStart" in ch.get("hooks", {}), "Claude hooks/hooks.json missing SessionStart")
    check("SessionStart" in ah.get("fxmation-session-start", {}), "Antigravity hooks.json missing SessionStart")
    ps1 = (PLUGIN / "hooks" / "session-start.ps1").read_bytes()
    check(all(b < 128 for b in ps1), "hooks/session-start.ps1 must be strict ASCII")
    # Dry-run hook in Antigravity format (must output valid JSON)
    res = subprocess.run(
        ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
         str(PLUGIN / "hooks" / "session-start.ps1"), "-Format", "antigravity"],
        capture_output=True, text=True, timeout=15,
    )
    check(res.returncode == 0, f"session-start.ps1 exited {res.returncode}: {res.stderr}")
    if res.returncode == 0:
        try:
            parsed = json.loads(res.stdout.strip() or "null")
            check(isinstance(parsed, dict), f"session-start.ps1 antigravity output not a JSON object: {res.stdout!r}")
        except json.JSONDecodeError as exc:
            check(False, f"session-start.ps1 antigravity invalid JSON: {exc}")


def check_skills() -> None:
    expected = {"fx-calc", "fx-capture", "fx-dashboard", "fx-headless", "fx-keylog", "fx-setting", "fx-setup"}
    dirs = {d.name for d in (PLUGIN / "skills").iterdir() if d.is_dir()}
    check(dirs == expected, f"skill folders mismatch: got {sorted(dirs)}, expected {sorted(expected)}")
    for name in sorted(dirs):
        p = PLUGIN / "skills" / name / "SKILL.md"
        raw = p.read_bytes()
        check(len(raw) < 24000, f"{name}/SKILL.md exceeds 24 KB ({len(raw)} bytes)")
        text = raw.decode("utf-8")
        m = re.match(r"^---\r?\n(.*?)\r?\n---\r?\n", text, re.DOTALL)
        check(m is not None, f"{name}/SKILL.md missing YAML frontmatter")
        if m:
            fm = m.group(1)
            check(f"name: {name}" in fm, f"{name}/SKILL.md frontmatter name mismatch")
            check("description:" in fm, f"{name}/SKILL.md missing description")
            check("argument-hint:" in fm, f"{name}/SKILL.md missing argument-hint")
            for line in fm.splitlines():
                if line.startswith("argument-hint:"):
                    val = line.split(":", 1)[1].strip()
                    check(val.startswith("'") and val.endswith("'"),
                          f"{name}/SKILL.md argument-hint should be single-quoted: {line}")


def check_i18n() -> None:
    node = shutil.which("node")
    check(node is not None, "node not found on PATH for i18n verification")
    if not node:
        return
    js = r"""
    const fs = require('fs');
    const vm = require('vm');
    const ctx = { window: {} };
    vm.runInNewContext(fs.readFileSync(process.argv[1], 'utf8'), ctx);
    console.log(JSON.stringify({ vi: Object.keys(ctx.window.FX_I18N.vi), en: Object.keys(ctx.window.FX_I18N.en) }));
    """
    res = subprocess.run([node, "-e", js, str(WEB / "i18n.js")], capture_output=True, text=True, timeout=15)
    check(res.returncode == 0, f"failed to parse i18n.js: {res.stderr}")
    if res.returncode != 0:
        return
    data = json.loads(res.stdout)
    vi_keys = set(data["vi"])
    en_keys = set(data["en"])
    check(vi_keys == en_keys, f"i18n vi/en mismatch: only-vi={sorted(vi_keys - en_keys)}, only-en={sorted(en_keys - vi_keys)}")

    html = (WEB / "app.html").read_text(encoding="utf-8")
    app_js = (WEB / "app.js").read_text(encoding="utf-8")
    html_keys = set(re.findall(r'data-i18n(?:-[a-z]+)?="([^"]+)"', html))
    missing_html = sorted(html_keys - vi_keys)
    check(not missing_html, f"app.html references missing i18n keys: {missing_html}")

    # Direct literal t("...") calls (excluding dynamic prefixes like t("tab." + name))
    js_keys = set(re.findall(r'\bt\(\s*"([A-Za-z0-9_.-]+)"\s*(?:,|\))', app_js))
    missing_js = sorted(js_keys - vi_keys)
    check(not missing_js, f"app.js references missing i18n keys: {missing_js}")
    dyn_prefixes = set(re.findall(r'\bt\(\s*"([A-Za-z0-9_.-]+\.)"\s*\+', app_js))
    for pref in sorted(dyn_prefixes):
        check(any(k.startswith(pref) for k in vi_keys), f"app.js dynamic i18n prefix has no keys: {pref}")

    # Dead gallery & removed bridge keys should stay removed
    for dead in ("tab.gallery", "page.gallery", "gallery.title", "tab.bridge", "page.bridge", "bridge.peerTitle"):
        check(dead not in vi_keys, f"dead i18n key reappeared: {dead}")


def check_docs_no_drift() -> None:
    targets = [
        REPO / "README.md",
        REPO / "README_en.md",
        PLUGIN / "README.md",
        PLUGIN / "AGENTS.md",
        PLUGIN / "skills" / "fx-dashboard" / "SKILL.md",
        PLUGIN / "skills" / "fx-capture" / "SKILL.md",
        PLUGIN / "skills" / "fx-setup" / "SKILL.md",
        PLUGIN / "skills" / "fx-keylog" / "SKILL.md",
    ]
    forbidden = [
        ("6 tab", "stale 6-tab count"),
        ("6 tabs", "stale 6-tab count"),
        ("six tabs", "stale 6-tab count"),
        ("six main tabs", "stale 6-tab count"),
        ("fx-testmation", "removed TestMation bridge skill"),
        ("mation-bridge", "removed TestMation bridge protocol"),
        ("api/bridge", "removed TestMation bridge endpoint"),
        ("cannot restrict agy", "stale agy disabled claim"),
        ("dark .jpg", "stale JPG keylog prose"),
    ]
    for path in targets:
        text = path.read_text(encoding="utf-8")
        low = text.lower()
        for needle, reason in forbidden:
            check(needle not in low, f"{path.relative_to(REPO)} contains {reason!r} ({needle!r})")


def check_agy_validate() -> None:
    agy = shutil.which("agy")
    if not agy:
        return
    res = subprocess.run([agy, "plugin", "validate", str(PLUGIN)], capture_output=True, text=True, timeout=30)
    check(res.returncode == 0, f"agy plugin validate failed ({res.returncode}): {res.stdout} {res.stderr}")



def check_setup_scripts_ps51() -> None:
    import os, tempfile, time

    ps_files = sorted((PLUGIN / "setup").glob("*.ps1")) + sorted((PLUGIN / "hooks").glob("*.ps1"))
    check(len(ps_files) >= 5, f"expected >= 5 PowerShell scripts, found {len(ps_files)}")
    for f in ps_files:
        raw = f.read_bytes()
        check(all(b < 128 for b in raw), f"{f.relative_to(REPO)} must be strict ASCII for Windows PowerShell 5.1")

    # Parse every script with Windows PowerShell 5.1 AST parser
    parse_cmd = (
        "$errs = @(); "
        "$files = @(" + ",".join(f"'{str(f)}'" for f in ps_files) + "); "
        "foreach ($p in $files) { "
        "  $tokens = $null; $e = $null; "
        "  [void][System.Management.Automation.Language.Parser]::ParseFile($p, [ref]$tokens, [ref]$e); "
        "  if ($e -and $e.Count -gt 0) { $errs += ($p + ': ' + ($e | ForEach-Object Message) -join '; ') } "
        "} "
        "if ($errs.Count -gt 0) { $errs -join \"`n\"; exit 1 }"
    )
    res = subprocess.run(
        ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", parse_cmd],
        capture_output=True, text=True, timeout=20,
    )
    check(res.returncode == 0, f"PS 5.1 parse error: {res.stdout} {res.stderr}")

    # Test build.ps1 -IfNeeded under Windows PowerShell 5.1 when binaries are already built & fresh
    if (PLUGIN / "bin" / "fxMation-mcp.exe").is_file():
        res_if = subprocess.run(
            ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
             str(PLUGIN / "setup" / "build.ps1"), "-IfNeeded"],
            capture_output=True, text=True, timeout=20,
        )
        check(res_if.returncode == 0 and "up to date" in res_if.stdout.lower(),
              f"build.ps1 -IfNeeded failed under PS 5.1: rc={res_if.returncode} out={res_if.stdout!r} err={res_if.stderr!r}")

    # Test install-compiler.ps1 -DryRun under Windows PowerShell 5.1 (non-destructive)
    res_ic = subprocess.run(
        ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
         str(PLUGIN / "setup" / "install-compiler.ps1"), "-DryRun"],
        capture_output=True, text=True, timeout=25,
    )
    check(res_ic.returncode == 0, f"install-compiler.ps1 -DryRun failed: {res_ic.stdout} {res_ic.stderr}")

    # Test hooks/session-start.ps1 for missing, stale, and fresh states on isolated temp plugin
    with tempfile.TemporaryDirectory(prefix="fx_hook_test_") as td:
        fake = Path(td)
        (fake / "bin").mkdir()
        (fake / "src" / "dashboard").mkdir(parents=True)
        src_f = fake / "src" / "dashboard" / "main.cpp"
        src_f.write_text("int main() { return 0; }\n", encoding="utf-8")

        def run_hook() -> dict:
            r = subprocess.run(
                ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
                 str(PLUGIN / "hooks" / "session-start.ps1"), "-Format", "antigravity", "-PluginRoot", str(fake)],
                capture_output=True, text=True, timeout=15,
            )
            check(r.returncode == 0, f"hook test rc={r.returncode}: {r.stderr}")
            return json.loads(r.stdout.strip() or "{}")

        # 1) Missing binaries -> injectSteps mentions fx-setup
        out_missing = run_hook()
        check("injectSteps" in out_missing and "not built yet" in json.dumps(out_missing),
              f"hook missing-binary state failed: {out_missing}")

        # 2) Present & fresh -> empty {}
        now = time.time()
        os.utime(src_f, (now - 120, now - 120))
        for exe_name in ("fxMation-mcp.exe", "fxMation-capture.exe", "fxMation-dashboard.exe"):
            ef = fake / "bin" / exe_name
            ef.write_bytes(b"MZ")
            os.utime(ef, (now, now))
        out_fresh = run_hook()
        check(out_fresh == {}, f"hook fresh state should be {{}}, got: {out_fresh}")

        # 3) Source newer than binaries -> injectSteps mentions newer than compiled binaries
        os.utime(src_f, (now + 30, now + 30))
        out_stale = run_hook()
        check("injectSteps" in out_stale and "newer than" in json.dumps(out_stale),
              f"hook stale-binary state failed: {out_stale}")


def main() -> int:
    check_manifests()
    check_setup_scripts_ps51()
    check_hooks()
    check_skills()
    check_i18n()
    check_docs_no_drift()
    check_agy_validate()
    if errors:
        print(f"parity_check FAILED ({len(errors)} issue(s)):")
        for e in errors:
            print("  -", e)
        return 1
    print("parity_check: ALL OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
