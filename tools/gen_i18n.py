#!/usr/bin/env python3
"""Angol szótár generálása a firmware-nek, a webes felületnek és a Windows-programnak.

Forrás: tools/i18n/*.py (magyar → angol). A generátor összegyűjti, mely szövegekre van szükség:
  * firmware (src/core/i18n_en_gen.cpp): a C++ forrásban tr("…") / TRN("…") jelölt szövegek és a
    paraméterek (tools/params_def.py) feliratai, súgói, választható értékei, csoportjai;
  * web (web/index.html, a /*I18N-EN*/ … /*/I18N-EN*/ jelölők között): a HTML szövegei és a
    T('…') / T("…") jelölt szövegek;
  * Windows-program (windows/SeederVT/Core/I18nEn.cs): az L.T("…") jelölt szövegek.
Hiányzó fordítás vagy eltérő printf-specifikátor esetén hibával leáll.

Használat:  python tools/gen_i18n.py [--check]
"""
from __future__ import annotations

import re
import sys
from html.parser import HTMLParser
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import i18n  # noqa: E402
import params_def as pd  # noqa: E402

OUT_CPP = ROOT / "src" / "core" / "i18n_en_gen.cpp"
WEB = ROOT / "web" / "index.html"
OUT_CS = ROOT / "windows" / "SeederVT" / "Core" / "I18nEn.cs"
CPP_DIRS = [ROOT / "src" / "core", ROOT / "src" / "app", ROOT / "src" / "esp", ROOT / "include" / "seeder"]
CS_DIR = ROOT / "windows" / "SeederVT"
WEB_BEGIN, WEB_END = "/*I18N-EN*/", "/*/I18N-EN*/"

_C_LIT = r'"(?:[^"\\\n]|\\.)*"'
_CPP_CALL = re.compile(r'\b(?:tr|TRN)\(\s*((?:' + _C_LIT + r'\s*)+)\)')
_CS_CALL = re.compile(r'\bL\.[TN]\(\s*((?:' + _C_LIT + r'\s*\+?\s*)+)[,)]')
_JS_CALL = re.compile(r"""\bTN?\(\s*('(?:[^'\\\n]|\\.)*'|"(?:[^"\\\n]|\\.)*")""")


def c_unescape(lit: str) -> str:
    body = lit[1:-1]
    return re.sub(r'\\(["\\nt\'])', lambda m: {"n": "\n", "t": "\t"}.get(m.group(1), m.group(1)), body)


def join_literals(chunk: str) -> str:
    return "".join(c_unescape(m.group(0)) for m in re.finditer(_C_LIT, chunk))


def strip_cpp_comments(src: str) -> str:
    out, i, n = [], 0, len(src)
    while i < n:
        if src.startswith("//", i):
            j = src.find("\n", i)
            i = n if j < 0 else j
        elif src.startswith("/*", i):
            j = src.find("*/", i + 2)
            i = n if j < 0 else j + 2
        elif src[i] == '"':
            m = re.compile(_C_LIT).match(src, i)
            if not m:
                out.append(src[i]); i += 1; continue
            out.append(m.group(0)); i = m.end()
        elif src[i] == "'":
            m = re.compile(r"'(?:[^'\\]|\\.)*'").match(src, i)
            j = m.end() if m else i + 1
            out.append(src[i:j]); i = j
        else:
            out.append(src[i]); i += 1
    return "".join(out)


def cpp_strings() -> dict[str, str]:
    """tr("…") / TRN("…") szövegek → első előfordulás helye."""
    found: dict[str, str] = {}
    for d in CPP_DIRS:
        for f in sorted(list(d.glob("*.cpp")) + list(d.glob("*.hpp"))):
            if f.name in ("i18n_en_gen.cpp", "params_gen.hpp", "i18n.hpp"):
                continue
            src = strip_cpp_comments(f.read_text(encoding="utf-8"))
            for m in _CPP_CALL.finditer(src):
                s = join_literals(m.group(1))
                if s:
                    found.setdefault(s, f"{f.relative_to(ROOT)}:{src[:m.start()].count(chr(10)) + 1}")
    return found


def param_strings() -> dict[str, str]:
    found: dict[str, str] = {}
    for p in pd.P:
        for s in (p.label, p.vt_label, p.unit, p.help, *p.options):
            if s:
                found.setdefault(s, f"params_def:{p.key}")
    for g in pd.GROUPS:
        found.setdefault(g[1], "params_def:GROUPS")
    for g in pd.VT_GROUPS:
        found.setdefault(g[1], "params_def:VT_GROUPS")
    for _pid, title in pd.VT_PAGES:
        found.setdefault(title, "params_def:VT_PAGES")
    return found


class _HtmlText(HTMLParser):
    """A HTML látható szövegei és a title / placeholder / aria-label attribútumok (script / style nélkül)."""

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.skip = 0
        self.found: list[str] = []

    def handle_starttag(self, tag, attrs):
        if tag in ("script", "style"):
            self.skip += 1
        for k, v in attrs:
            if k in ("title", "placeholder", "aria-label", "alt") and v and v.strip():
                self.found.append(v.strip())

    def handle_endtag(self, tag):
        if tag in ("script", "style") and self.skip:
            self.skip -= 1

    def handle_data(self, data):
        if not self.skip and data.strip():
            self.found.append(" ".join(data.split()))


def js_unescape(lit: str) -> str:
    body = lit[1:-1]
    return re.sub(r"\\(.)", lambda m: {"n": "\n", "t": "\t"}.get(m.group(1), m.group(1)), body)


def web_strings(html: str) -> dict[str, str]:
    found: dict[str, str] = {}
    # a szótár blokkja nem forrás
    b, e = html.find(WEB_BEGIN), html.find(WEB_END)
    if b >= 0 and e > b:
        html = html[:b] + html[e + len(WEB_END):]
    p = _HtmlText()
    p.feed(html)
    for s in p.found:
        if i18n.needs_translation(s):
            found.setdefault(s, "web/index.html (HTML)")
    for m in _JS_CALL.finditer(html):
        s = js_unescape(m.group(1))
        if s:
            found.setdefault(s, f"web/index.html:{html[:m.start()].count(chr(10)) + 1}")
    return found


def cs_strings() -> dict[str, str]:
    found: dict[str, str] = {}
    for f in sorted(CS_DIR.rglob("*.cs")):
        if f.name == OUT_CS.name or "obj" in f.parts or "bin" in f.parts:
            continue
        src = f.read_text(encoding="utf-8")
        for m in _CS_CALL.finditer(src):
            s = "".join(c_unescape(x.group(0)) for x in re.finditer(_C_LIT, m.group(1)))
            if s:
                found.setdefault(s, f"{f.relative_to(ROOT)}:{src[:m.start()].count(chr(10)) + 1}")
    return found


_TECH = re.compile(r"^[A-Z0-9 _/–\-:.,+()#=·]*$")   # csak nagybetű, szám, jel (pl. "GPIO47", "IN1 – GPIO4")


def translate(needed: dict[str, str], vt_fallback=False, printf=True, tech_skip=False) -> tuple[dict[str, str], list[str]]:
    """tech_skip: a csak nagybetűs, ékezet nélküli műszaki jelölések (lábnevek) változatlanok maradnak."""
    out, errs = {}, []
    for hu, where in needed.items():
        if not i18n.needs_translation(hu) or (tech_skip and _TECH.match(hu)):
            continue
        en = i18n.lookup(hu)
        if en is None and vt_fallback:
            en = i18n.lookup(hu, vt=True)
        if en is None:
            errs.append(f"hiányzó fordítás: {hu!r}  ({where})")
            continue
        if printf and i18n.printf_specs(hu) != i18n.printf_specs(en):
            errs.append(f"eltérő printf-specifikátorok: {hu!r} → {en!r}  ({where})")
            continue
        if sorted(re.findall(r"\{\d+[^}]*\}", hu)) != sorted(re.findall(r"\{\d+[^}]*\}", en)):
            errs.append(f"eltérő {{}} helyőrzők: {hu!r} → {en!r}  ({where})")
            continue
        if en != hu:
            out[hu] = en
    return out, errs


def c_str(s: str) -> str:
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'


def render_cpp(pairs: dict[str, str]) -> str:
    items = sorted(pairs.items(), key=lambda kv: kv[0].encode("utf-8"))
    lines = ["// GENERÁLT FÁJL – ne szerkeszd kézzel! Forrás: tools/i18n/*.py, generátor: tools/gen_i18n.py",
             "// A firmware magyar szövegeinek angol megfelelője, a magyar szerint (strcmp) rendezve.",
             '#include "seeder/i18n.hpp"', "", "namespace seeder {", "const I18nPair I18N_EN[] = {"]
    for hu, en in items:
        lines.append(f"    {{{c_str(hu)}, {c_str(en)}}},")
    lines += ["};", f"const std::size_t I18N_EN_COUNT = {len(items)};", "} // namespace seeder", ""]
    return "\n".join(lines)


def js_str(s: str) -> str:
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'


def render_web_block(pairs: dict[str, str]) -> str:
    items = sorted(pairs.items())
    body = ",\n".join(f"  {js_str(hu)}: {js_str(en)}" for hu, en in items)
    return f"{WEB_BEGIN}\nconst I18N_EN = {{\n{body}\n}};\n{WEB_END}"


def render_cs(pairs: dict[str, str]) -> str:
    items = sorted(pairs.items(), key=lambda kv: kv[0])
    lines = ["// GENERÁLT FÁJL – ne szerkeszd kézzel! Forrás: tools/i18n/*.py, generátor: tools/gen_i18n.py",
             "using System.Collections.Generic;", "", "namespace SeederVT.Core;", "",
             "/// <summary>A Windows-program magyar szövegeinek angol megfelelője.</summary>",
             "public static class I18nEn", "{",
             "    public static readonly Dictionary<string, string> Table = new()", "    {"]
    for hu, en in items:
        lines.append(f"        [{c_str(hu)}] = {c_str(en)},")
    lines += ["    };", "}", ""]
    return "\n".join(lines)


def main() -> int:
    check = "--check" in sys.argv
    errors: list[str] = []
    fw_needed = {**param_strings(), **cpp_strings()}
    fw, e = translate(fw_needed, vt_fallback=True, tech_skip=True)
    errors += e
    html = WEB.read_text(encoding="utf-8")
    web, e = translate(web_strings(html), printf=False)
    errors += e
    cs, e = translate(cs_strings(), printf=False) if CS_DIR.exists() else ({}, [])
    errors += e
    if errors:
        print("HIBA – angol szótár:\n  " + "\n  ".join(errors), file=sys.stderr)
        return 1
    cpp = render_cpp(fw)
    b, en_ = html.find(WEB_BEGIN), html.find(WEB_END)
    if b < 0 or en_ < b:
        print(f"HIBA: a {WEB.name}-ben nincs {WEB_BEGIN} … {WEB_END} blokk", file=sys.stderr)
        return 1
    new_html = html[:b] + render_web_block(web) + html[en_ + len(WEB_END):]
    cs_text = render_cs(cs)
    outs = [(OUT_CPP, cpp), (WEB, new_html), (OUT_CS, cs_text)]
    if check:
        stale = [f.relative_to(ROOT).as_posix() for f, t in outs
                 if not f.exists() or f.read_text(encoding="utf-8") != t]
        if stale:
            print("ELAVULT angol szótár: " + ", ".join(stale) + " – futtasd: python tools/gen_i18n.py",
                  file=sys.stderr)
            return 1
        print("angol szótár naprakész")
        return 0
    for f, t in outs:
        if not f.exists() or f.read_text(encoding="utf-8") != t:
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_text(t, encoding="utf-8", newline="\n")
    print(f"angol szótár: firmware {len(fw)}, web {len(web)}, Windows {len(cs)} bejegyzés")
    return 0


if __name__ == "__main__":
    sys.exit(main())
