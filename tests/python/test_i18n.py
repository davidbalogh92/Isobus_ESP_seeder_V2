"""Angol nyelv: a szótár teljessége, a generált fájlok naprakészsége, az angol pool szerkezete, és hogy a
forrásban ne maradjon tr() nélküli, kezelőnek szóló magyar szöveg."""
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


class DictionaryTest(unittest.TestCase):
    def test_no_conflicts_and_printf_specs_match(self):
        t = i18n.table()   # ellentmondó fordításnál kivételt dob
        self.assertGreater(len(t), 1000)
        for hu, en in t.items():
            if "%" in hu and not re.search(r"\{\d", hu):
                self.assertEqual(i18n.printf_specs(hu), i18n.printf_specs(en), hu)
            self.assertEqual(sorted(re.findall(r"\{\d+[^}]*\}", hu)), sorted(re.findall(r"\{\d+[^}]*\}", en)), hu)

    def test_english_has_no_hungarian_letters(self):
        # a nyelvválasztó saját neve és a magyar márkanév / adatkulcs kivétel
        allowed = re.compile(r"Magyar|Nyelv|Müller|gép")
        for hu, en in i18n.table().items():
            rest = allowed.sub("", en)
            self.assertIsNone(HU_LETTERS.search(rest), f"{hu!r} → {en!r}")

    def test_generated_files_are_up_to_date(self):
        r = subprocess.run([sys.executable, str(ROOT / "tools" / "gen_i18n.py"), "--check"], capture_output=True,
                           text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)


class EnglishPoolTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        import generate_pool as G
        cls.G = G
        cls.en = G.build_other_language("en")

    def test_all_texts_translated_and_fit(self):
        self.assertEqual(self.en["MISSING"], set())
        self.assertEqual(self.en["OVERFLOW"], [])

    def test_same_objects_as_hungarian(self):
        self.assertEqual(self.G.check_same_structure(self.en), [])

    def test_english_strings_are_english(self):
        G, P = self.G, self.en["P"]
        hu_left = []
        for o in P.objs.values():
            if o.type == G.T_OUTSTR and HU_LETTERS.search(o.meta["text"]):
                hu_left.append(o.meta["text"])
        self.assertEqual(hu_left, [])

    def test_english_pool_file_matches(self):
        self.assertEqual((ROOT / "generated" / "object_pool_en.iop").read_bytes(), self.en["P"].binary())


class SourceTest(unittest.TestCase):
    """A C++ forrásban minden kezelőnek szóló magyar szöveg tr() / TRN()-be csomagolt (különben angol
    felületen magyarul jelenne meg). Kivétel: napló (web::log), megjegyzés, adatformátum-kulcs."""

    ALLOW = [
        ("src/core/rate_chart.cpp", re.compile(r'"gép"|"# gép;"|"növény;változat')),   # CSV formátum
        ("src/esp/main.cpp", re.compile(r"why = |ESP_RST_|had_persistent|had_settings")),   # boot-napló okai
    ]

    def test_hungarian_literals_are_wrapped(self):
        bad = []
        for d in ("src/core", "src/app", "src/esp", "include/seeder"):
            for f in sorted((ROOT / d).glob("*.[ch]pp")):
                if f.name in ("i18n_en_gen.cpp", "params_gen.hpp"):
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
        b, e = html.index(gen_i18n.WEB_BEGIN), html.index(gen_i18n.WEB_END)
        script = html[html.index("<script>"):b] + html[e:html.index("</script>")]
        script = re.sub(r"(^|\s)//\s.*$", "", script, flags=re.M)   # megjegyzések
        bad = []
        for m in re.finditer(r"""(['"`])((?:(?!\1)[^\\\n]|\\.)*)\1""", script):
            body = m.group(2)
            if HU_LETTERS.search(body) and "${" not in body and not re.search(r"\bTN?\(\s*$", script[:m.start()]):
                bad.append(body[:80])
        self.assertEqual(bad, [])
        cs_bad = []
        for f in sorted((ROOT / "windows" / "SeederVT").rglob("*.cs")):
            if f.name == "I18nEn.cs" or "obj" in f.parts or "bin" in f.parts:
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
