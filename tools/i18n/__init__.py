"""Angol nyelv: a magyar → angol szótár egy helyen (VT pool, paraméterek, firmware-szövegek, web, Windows).

A szótár több fájlban van (en_vt.py, en_params.py, en_runtime.py, en_web.py, en_windows.py), de egyetlen
közös táblaként működik: ugyanaz a magyar szöveg mindenhol ugyanazt az angolt kapja (ellentmondás = hiba).
Kulcsegyezés: az õ/û és ő/ű, a – és - egyenértékű (a VT Latin-1 betűkészlete miatt), a szóköz számít.
"""
from __future__ import annotations

import importlib
import re

PARTS = ("en_vt", "en_params", "en_runtime", "en_web", "en_windows")
_NORM = str.maketrans({"õ": "ő", "Õ": "Ő", "û": "ű", "Û": "Ű", "–": "-", "…": "..."})
_LETTER = re.compile(r"[A-Za-zÀ-ÖØ-öø-ÿőűŐŰ]")
_table: dict[str, str] | None = None


def norm(s: str) -> str:
    return s.translate(_NORM)


def needs_translation(s: str) -> bool:
    """Csak a betűt tartalmazó szöveg fordítandó (a számok, jelek maradnak)."""
    return bool(_LETTER.search(s))


def table() -> dict[str, str]:
    """A teljes szótár (normalizált magyar kulcs → angol). Ellentmondó fordításnál kivételt dob."""
    global _table
    if _table is None:
        t: dict[str, str] = {}
        origin: dict[str, str] = {}
        errors = []
        for part in PARTS:
            try:
                mod = importlib.import_module(f"i18n.{part}")
            except ModuleNotFoundError:
                continue
            for hu, en in mod.EN.items():
                k = norm(hu)
                if k in t and norm(t[k]) != norm(en):
                    errors.append(f"{hu!r}: {origin[k]} = {t[k]!r}, {part} = {en!r}")
                t[k] = en
                origin.setdefault(k, part)
        if errors:
            raise ValueError("ellentmondó fordítás:\n  " + "\n  ".join(errors))
        _table = t
    return _table


_vt_only: dict[str, str] | None = None


def lookup(hu: str, vt: bool = False) -> str | None:
    """vt=True: a VT-n rövidebb alak elsőbbséget kap (en_vt.EN_VT_ONLY), ha ugyanaz a magyar szöveg a weben
    hosszabb angolt kap (pl. a paraméter teljes és rövid felirata azonos magyarul)."""
    global _vt_only
    if vt:
        if _vt_only is None:
            from i18n import en_vt
            _vt_only = {norm(k): v for k, v in getattr(en_vt, "EN_VT_ONLY", {}).items()}
        if norm(hu) in _vt_only:
            return _vt_only[norm(hu)]
    return table().get(norm(hu))


def printf_specs(s: str) -> list[str]:
    """printf formátum-specifikátorok sorrendben (a fordításban ugyanezeknek kell lenniük)."""
    return re.findall(r"%[-+ #0]*\d*(?:\.\d+)?(?:hh|h|ll|l|z|j|t|L)?[diouxXeEfgGcspn%]", s)
