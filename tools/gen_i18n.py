#!/usr/bin/env python3
"""Fordítási szótárak generálása (angol és orosz) a firmware-nek, a webes felületnek és a Windows-programnak.

Forrás: tools/i18n/{en,ru}_*.py (magyar → fordítás). A generátor összegyűjti, mely szövegekre van szükség:
  * firmware (src/core/i18n_{en,ru}_gen.cpp): a C++ forrásban tr("…") / TRN("…") jelölt szövegek és a
    paraméterek (tools/params_def.py) feliratai, súgói, választható értékei, csoportjai;
  * web (web/index.html, a /*I18N-EN*/ … /*/I18N-EN*/ és /*I18N-RU*/ … /*/I18N-RU*/ jelölők között): a HTML
    szövegei és a T('…') / T("…") jelölt szövegek;
  * Windows-program (windows/SeederVT/Core/I18n{En,Ru}.cs): az L.T("…") jelölt szövegek.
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

LANGS = i18n.LANGS


def out_cpp(lang: str) -> Path:
    return ROOT / "src" / "core" / f"i18n_{lang}_gen.cpp"


def out_cs(lang: str) -> Path:
    return ROOT / "windows" / "SeederVT" / "Core" / f"I18n{lang.capitalize()}.cs"


def web_markers(lang: str) -> tuple[str, str]:
    return f"/*I18N-{lang.upper()}*/", f"/*/I18N-{lang.upper()}*/"


WEB = ROOT / "web" / "index.html"
CPP_DIRS = [ROOT / "src" / "core", ROOT / "src" / "app", ROOT / "src" / "esp", ROOT / "include" / "seeder"]
CS_DIR = ROOT / "windows" / "SeederVT"
# visszafelé kompatibilitás: az angol blokk jelölői
WEB_BEGIN, WEB_END = web_markers("en")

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
            if f.name == "params_gen.hpp" or f.name == "i18n.hpp" or re.fullmatch(r"i18n_\w+_gen\.cpp", f.name):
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


def strip_web_blocks(html: str) -> str:
    """A generált szótárblokkok nem források."""
    for lang in LANGS:
        b_mark, e_mark = web_markers(lang)
        while True:
            b, e = html.find(b_mark), html.find(e_mark)
            if b < 0 or e < b:
                break
            html = html[:b] + html[e + len(e_mark):]
    return html


def web_strings(html: str) -> dict[str, str]:
    found: dict[str, str] = {}
    html = strip_web_blocks(html)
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
    generated = {out_cs(lang).name for lang in LANGS}
    for f in sorted(CS_DIR.rglob("*.cs")):
        if f.name in generated or "obj" in f.parts or "bin" in f.parts:
            continue
        src = f.read_text(encoding="utf-8")
        for m in _CS_CALL.finditer(src):
            s = "".join(c_unescape(x.group(0)) for x in re.finditer(_C_LIT, m.group(1)))
            if s:
                found.setdefault(s, f"{f.relative_to(ROOT)}:{src[:m.start()].count(chr(10)) + 1}")
    return found


_TECH = re.compile(r"^[A-Z0-9 _/–\-:.,+()#=·]*$")   # csak nagybetű, szám, jel (pl. "GPIO47", "IN1 – GPIO4")


def translate(needed: dict[str, str], lang: str = "en", vt_fallback=False, printf=True,
              tech_skip=False) -> tuple[dict[str, str], list[str]]:
    """tech_skip: a csak nagybetűs, ékezet nélküli műszaki jelölések (lábnevek) változatlanok maradnak."""
    out, errs = {}, []
    for hu, where in needed.items():
        if not i18n.needs_translation(hu) or (tech_skip and _TECH.match(hu)):
            continue
        tr = i18n.lookup(hu, lang=lang)
        if tr is None and vt_fallback:
            tr = i18n.lookup(hu, vt=True, lang=lang)
        if tr is None:
            errs.append(f"hiányzó fordítás ({lang}): {hu!r}  ({where})")
            continue
        if printf and i18n.printf_specs(hu) != i18n.printf_specs(tr):
            errs.append(f"eltérő printf-specifikátorok ({lang}): {hu!r} → {tr!r}  ({where})")
            continue
        if sorted(re.findall(r"\{\d+[^}]*\}", hu)) != sorted(re.findall(r"\{\d+[^}]*\}", tr)):
            errs.append(f"eltérő {{}} helyőrzők ({lang}): {hu!r} → {tr!r}  ({where})")
            continue
        if tr != hu:
            out[hu] = tr
    return out, errs


def c_str(s: str) -> str:
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'


def render_cpp(pairs: dict[str, str], lang: str) -> str:
    L = lang.upper()
    items = sorted(pairs.items(), key=lambda kv: kv[0].encode("utf-8"))
    lines = ["// GENERÁLT FÁJL – ne szerkeszd kézzel! Forrás: tools/i18n/*.py, generátor: tools/gen_i18n.py",
             f"// A firmware magyar szövegeinek {lang} megfelelője, a magyar szerint (strcmp) rendezve.",
             '#include "seeder/i18n.hpp"', "", "namespace seeder {", f"const I18nPair I18N_{L}[] = {{"]
    for hu, tr in items:
        lines.append(f"    {{{c_str(hu)}, {c_str(tr)}}},")
    lines += ["};", f"const std::size_t I18N_{L}_COUNT = {len(items)};", "} // namespace seeder", ""]
    return "\n".join(lines)


def js_str(s: str) -> str:
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'


def render_web_block(pairs: dict[str, str], lang: str) -> str:
    b_mark, e_mark = web_markers(lang)
    items = sorted(pairs.items())
    body = ",\n".join(f"  {js_str(hu)}: {js_str(tr)}" for hu, tr in items)
    return f"{b_mark}\nconst I18N_{lang.upper()} = {{\n{body}\n}};\n{e_mark}"


def render_cs(pairs: dict[str, str], lang: str) -> str:
    L = lang.capitalize()
    items = sorted(pairs.items(), key=lambda kv: kv[0])
    lines = ["// GENERÁLT FÁJL – ne szerkeszd kézzel! Forrás: tools/i18n/*.py, generátor: tools/gen_i18n.py",
             "using System.Collections.Generic;", "", "namespace SeederVT.Core;", "",
             f"/// <summary>A Windows-program magyar szövegeinek {lang} megfelelője.</summary>",
             f"public static class I18n{L}", "{",
             "    public static readonly Dictionary<string, string> Table = new()", "    {"]
    for hu, tr in items:
        lines.append(f"        [{c_str(hu)}] = {c_str(tr)},")
    lines += ["    };", "}", ""]
    return "\n".join(lines)


def replace_web_block(html: str, lang: str, block: str) -> str | None:
    b_mark, e_mark = web_markers(lang)
    b, e = html.find(b_mark), html.find(e_mark)
    if b < 0 or e < b:
        return None
    return html[:b] + block + html[e + len(e_mark):]


def main() -> int:
    check = "--check" in sys.argv
    html = WEB.read_text(encoding="utf-8")
    fw_needed = {**param_strings(), **cpp_strings()}
    web_needed = web_strings(html)
    cs_needed = cs_strings() if CS_DIR.exists() else {}
    outs: list[tuple[Path, str]] = []
    counts: dict[str, tuple[int, int, int]] = {}
    errors: list[str] = []
    new_html = html
    for lang in LANGS:
        fw, e = translate(fw_needed, lang, vt_fallback=True, tech_skip=True)
        errors += e
        web, e = translate(web_needed, lang, printf=False)
        errors += e
        cs, e = translate(cs_needed, lang, printf=False)
        errors += e
        if errors:
            continue
        outs.append((out_cpp(lang), render_cpp(fw, lang)))
        new_html = replace_web_block(new_html, lang, render_web_block(web, lang))
        if new_html is None:
            errors.append(f"a {WEB.name}-ben nincs {web_markers(lang)[0]} … {web_markers(lang)[1]} blokk")
            break
        outs.append((out_cs(lang), render_cs(cs, lang)))
        counts[lang] = (len(fw), len(web), len(cs))
    if errors:
        print("HIBA – szótár:\n  " + "\n  ".join(errors), file=sys.stderr)
        return 1
    outs.append((WEB, new_html))
    if check:
        stale = [f.relative_to(ROOT).as_posix() for f, t in outs
                 if not f.exists() or f.read_text(encoding="utf-8") != t]
        if stale:
            print("ELAVULT szótár: " + ", ".join(stale) + " – futtasd: python tools/gen_i18n.py",
                  file=sys.stderr)
            return 1
        print("szótár naprakész")
        return 0
    for f, t in outs:
        if not f.exists() or f.read_text(encoding="utf-8") != t:
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_text(t, encoding="utf-8", newline="\n")
    for lang, (a, b, c) in counts.items():
        print(f"{lang} szótár: firmware {a}, web {b}, Windows {c} bejegyzés")
    return 0


if __name__ == "__main__":
    sys.exit(main())
