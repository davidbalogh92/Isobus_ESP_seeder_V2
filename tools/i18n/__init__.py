"""Fordítási szótárak: magyar → angol és magyar → orosz, egy helyen (VT pool, paraméterek, firmware, web, Windows).

A szótár több fájlban van (en_vt.py, en_params.py, … és ru_vt.py, ru_params.py, …), nyelvenként egy közös
táblaként működik: ugyanaz a magyar szöveg adott nyelven mindenhol ugyanazt a fordítást kapja (ellentmondás =
hiba). Kulcsegyezés: az õ/û és ő/ű, a – és - egyenértékű (a VT betűkészlete miatt), a szóköz számít.
"""
from __future__ import annotations

import importlib
import re

LANGS = ("en", "ru")
PARTS = ("vt", "params", "runtime", "web", "windows")
_NORM = str.maketrans({"õ": "ő", "Õ": "Ő", "û": "ű", "Û": "Ű", "–": "-", "…": "..."})
_LETTER = re.compile(r"[A-Za-zÀ-ÖØ-öø-ÿőűŐŰ]")
_tables: dict[str, dict[str, str]] = {}


def norm(s: str) -> str:
    return s.translate(_NORM)


def needs_translation(s: str) -> bool:
    """Csak a betűt tartalmazó szöveg fordítandó (a számok, jelek maradnak)."""
    return bool(_LETTER.search(s))


def table(lang: str = "en") -> dict[str, str]:
    """A teljes szótár adott nyelven (normalizált magyar kulcs → fordítás). Ellentmondó fordításnál kivételt dob."""
    if lang not in _tables:
        t: dict[str, str] = {}
        origin: dict[str, str] = {}
        errors = []
        for part in PARTS:
            try:
                mod = importlib.import_module(f"i18n.{lang}_{part}")
            except ModuleNotFoundError:
                continue
            for hu, tr in getattr(mod, lang.upper()).items():
                k = norm(hu)
                if k in t and norm(t[k]) != norm(tr):
                    errors.append(f"{hu!r}: {origin[k]} = {t[k]!r}, {lang}_{part} = {tr!r}")
                t[k] = tr
                origin.setdefault(k, f"{lang}_{part}")
        if errors:
            raise ValueError("ellentmondó fordítás:\n  " + "\n  ".join(errors))
        _tables[lang] = t
    return _tables[lang]


_vt_only: dict[str, dict[str, str]] = {}


def lookup(hu: str, vt: bool = False, lang: str = "en") -> str | None:
    """vt=True: a VT-n rövidebb alak elsőbbséget kap (en_vt.EN_VT_ONLY / ru_vt.RU_VT_ONLY), ha ugyanaz a magyar
    szöveg a weben hosszabb fordítást kap (pl. a paraméter teljes és rövid felirata azonos magyarul)."""
    if vt:
        if lang not in _vt_only:
            try:
                mod = importlib.import_module(f"i18n.{lang}_vt")
                _vt_only[lang] = {norm(k): v for k, v in getattr(mod, f"{lang.upper()}_VT_ONLY", {}).items()}
            except ModuleNotFoundError:
                _vt_only[lang] = {}
        if norm(hu) in _vt_only[lang]:
            return _vt_only[lang][norm(hu)]
    return table(lang).get(norm(hu))


def printf_specs(s: str) -> list[str]:
    """printf formátum-specifikátorok sorrendben (a fordításban ugyanezeknek kell lenniük)."""
    return re.findall(r"%[-+ #0]*\d*(?:\.\d+)?(?:hh|h|ll|l|z|j|t|L)?[diouxXeEfgGcspn%]", s)
