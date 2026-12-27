"""Fordítások (angol, orosz): a szótár teljessége, a generált fájlok naprakészsége, a poolok szerkezete, és hogy
a forrásban ne maradjon tr() nélküli, kezelőnek szóló magyar szöveg."""
import re
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "tools" / "pool"))

import gen_i18n  # noqa: E402
import i18n  # noqa: E402

HU_LETTERS = re.compile(r"[áéíóöőúüűÁÉÍÓÖŐÚÜŰ]")
LANGS = i18n.LANGS


class DictionaryTest(unittest.TestCase):
    def test_no_conflicts_and_printf_specs_match(self):
        for lang in LANGS:
            t = i18n.table(lang)   # ellentmondó fordításnál kivételt dob
            self.assertGreater(len(t), 1000, lang)
            for hu, tr in t.items():
                if "%" in hu and not re.search(r"\{\d", hu):
                    self.assertEqual(i18n.printf_specs(hu), i18n.printf_specs(tr), f"{lang}: {hu}")
                self.assertEqual(sorted(re.findall(r"\{\d+[^}]*\}", hu)),
                                 sorted(re.findall(r"\{\d+[^}]*\}", tr)), f"{lang}: {hu}")

    def test_translations_have_no_hungarian_letters(self):
        # a nyelvválasztó saját neve és a magyar márkanév / adatkulcs kivétel
        allowed = re.compile(r"Magyar|Nyelv|Müller|gép")
        for lang in LANGS:
            for hu, tr in i18n.table(lang).items():
                rest = allowed.sub("", tr)
                self.assertIsNone(HU_LETTERS.search(rest), f"{lang}: {hu!r} → {tr!r}")

    def test_generated_files_are_up_to_date(self):
        r = subprocess.run([sys.executable, str(ROOT / "tools" / "gen_i18n.py"), "--check"], capture_output=True,
                           text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)


class OtherLanguagePoolTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import generate_pool as G
        cls.G = G
        cls.pools = {lang: G.build_other_language(lang) for lang in ("en", "ru")}

    def test_all_texts_translated_and_fit(self):
        for lang, ns in self.pools.items():
            self.assertEqual(ns["MISSING"], set(), lang)
            self.assertEqual(ns["OVERFLOW"], [], lang)

    def test_same_objects_as_hungarian(self):
        for lang, ns in self.pools.items():
            self.assertEqual(self.G.check_same_structure(ns), [], lang)

    def test_translated_strings_have_no_hungarian_letters(self):
        G = self.G
        for lang, ns in self.pools.items():
            hu_left = []
            for o in ns["P"].objs.values():
                if o.type == G.T_OUTSTR and HU_LETTERS.search(o.meta["text"]):
                    hu_left.append(o.meta["text"])
            self.assertEqual(hu_left, [], lang)

    def test_pool_file_matches(self):
        for lang, ns in self.pools.items():
            self.assertEqual((ROOT / "generated" / f"object_pool_{lang}.iop").read_bytes(), ns["P"].binary(), lang)

    def test_cyrillic_pool_is_iso8859_5_with_fonttype5(self):
        ns = self.pools["ru"]
        G, P = self.G, ns["P"]
        for o in P.objs.values():
            if o.type == G.T_OUTSTR:
                o.meta["text"].translate(G.CYR_MAP).encode("iso8859-5")
            elif o.type == G.T_FONT:
                self.assertEqual(o.body[2], 5, "orosz pool: FontType 5 (ISO 8859-5)")
        for o in self.pools["en"]["P"].objs.values():
            if o.type == G.T_FONT:
                self.assertEqual(o.body[2], 0, "angol pool: FontType 0 (ISO 8859-1)")


class SourceTest(unittest.TestCase):
    """A C++ forrásban minden kezelőnek szóló magyar szöveg tr() / TRN()-be csomagolt (különben angol / orosz
    felületen magyarul jelenne meg). Kivétel: napló (web::log), megjegyzés, adatformátum-kulcs."""

    ALLOW = [
        ("src/core/rate_chart.cpp", re.compile(r'"gép"|"# gép;"|"növény;változat')),   # CSV formátum
        ("src/esp/main.cpp", re.compile(r"why = |ESP_RST_|had_persistent|had_settings")),   # boot-napló okai
    ]

    def test_hungarian_literals_are_wrapped(self):
        bad = []
        for d in ("src/core", "src/app", "src/esp", "include/seeder"):
            for f in sorted((ROOT / d).glob("*.[ch]pp")):
                if f.name == "params_gen.hpp" or re.fullmatch(r"i18n_\w+_gen\.cpp", f.name):
                    continue
                rel = f.relative_to(ROOT).as_posix()
                src = gen_i18n.strip_cpp_comments(f.read_text(encoding="utf-8"))
                for n, line in enumerate(src.split("\n"), 1):
                    if re.search(r"\blog\(|ESP_LOG", line):
                        continue
                    if any(rel == p and rx.search(line) for p, rx in self.ALLOW):
                        continue
                    for m in re.finditer(r'"((?:[^"\\\n]|\\.)*)"', line):
                        if HU_LETTERS.search(m.group(1)) and not re.search(r"\b(tr|TRN)\(\s*$", line[:m.start()]):
                            bad.append(f"{rel}:{n}: {line.strip()[:120]}")
        self.assertEqual(bad, [], "\n" + "\n".join(bad))

    def test_web_and_windows_literals_are_marked(self):
        # web: a JS-ben a magyar szöveg T() / TN() nélkül nem fordul le
        html = (ROOT / "web" / "index.html").read_text(encoding="utf-8")
        script = html[html.index("<script>"):html.index("</script>")]
        for lang in LANGS:
            bm, em = gen_i18n.web_markers(lang)
            script = re.sub(re.escape(bm) + r".*?" + re.escape(em), "", script, flags=re.S)
        script = re.sub(r"(^|\s)//\s.*$", "", script, flags=re.M)   # megjegyzések
        bad = []
        for m in re.finditer(r"""(['"`])((?:(?!\1)[^\\\n]|\\.)*)\1""", script):
            body = m.group(2)
            if HU_LETTERS.search(body) and "${" not in body and not re.search(r"\bTN?\(\s*$", script[:m.start()]):
                bad.append(body[:80])
        self.assertEqual(bad, [])
        cs_bad = []
        generated = {gen_i18n.out_cs(lang).name for lang in LANGS}
        for f in sorted((ROOT / "windows" / "SeederVT").rglob("*.cs")):
            if f.name in generated or "obj" in f.parts or "bin" in f.parts:
                continue
            for n, line in enumerate(f.read_text(encoding="utf-8").split("\n"), 1):
                if line.strip().startswith("//"):
                    continue
                code = line.split(" // ")[0]
                for m in re.finditer(r'"((?:[^"\\\n]|\\.)*)"', code):
                    if HU_LETTERS.search(m.group(1)) and not re.search(r"\bL\.[TN]\(\s*\$?$", code[:m.start()]):
                        cs_bad.append(f"{f.name}:{n}: {line.strip()[:100]}")
        self.assertEqual(cs_bad, [])


if __name__ == "__main__":
    unittest.main()
