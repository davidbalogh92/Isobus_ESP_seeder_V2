#!/usr/bin/env python3
"""ISO 11783-6 (VT3) object pool generálása a vetőgép-vezérlőhöz.

Kimenetek:
  generated/object_pool.iop        – a firmware-be ágyazott bináris pool
  include/seeder/vt_ids.hpp        – objektumazonosítók és képtáblák a C++ kódnak
  docs/vt_preview/*.png            – előnézeti képek minden maszkról (--preview)

Tervezési méret: 400×400 data mask (Müller/Dammann BASIC terminál), softkey 80 px magas.
* A képek az ESC SVG ikonokból **pontos pixelméretre** renderelve, 8 bites (256 szín) VT
  palettára, RLE tömörítéssel, a világosszürke háttérre simítva (BASIC-en 1:1, nem méretez a VT).
* Más felbontású terminálon az AgIsoStack++ feltöltés előtt átméretezi a poolt
  (set_object_pool_scaling); a softkey-gyerekek pozícióját a softkey szélesség/80 arány skálázza,
  ezért a softkey-képek a BASIC 120×80-as gombjának közepére vannak igazítva.
* Csak VT2/VT3-biztos objektumok (nincs Output List, nincs függőleges igazítás).

Futtatás:  python tools/pool/generate_pool.py [--preview] [--check]
"""
from __future__ import annotations

import sys
from dataclasses import dataclass, field
from pathlib import Path
from struct import pack

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT / "tools"))

import params_def as pd  # noqa: E402
import i18n  # noqa: E402
from PIL import Image  # noqa: E402
from svgr import render  # noqa: E402

# A pool több nyelven készül (azonos objektumazonosítókkal): magyar, angol és orosz. A nyelvet a futtatás adja
# (POOL_LANG: "hu" – alap, a __main__; "en" / "ru" – a main() runpy-jal még egyszer lefuttatja a modult).
POOL_LANG = globals().get("POOL_LANG", "hu")
LANGS = ("hu", "en", "ru")
OUT_IOP = ROOT / "generated" / "object_pool.iop"
OUT_IOP_EN = ROOT / "generated" / "object_pool_en.iop"
OUT_IOP_RU = ROOT / "generated" / "object_pool_ru.iop"
OUT_HPP = ROOT / "include" / "seeder" / "vt_ids.hpp"
OUT_SCALE = ROOT / "include" / "seeder" / "vt_scale.hpp"
ICON_DIR = ROOT / "assets" / "icons"
PREVIEW_DIR = ROOT / "docs" / "vt_preview"

MASK = 400            # tervezési data mask méret (Müller BASIC)
SOFTKEY = 80          # tervezési softkey méret (a BASIC softkey 120×80: a pozíciók ×1,5-del skálázódnak)
KEY_REAL_W = 120      # BASIC softkey szélesség – a képek erre vannak középre igazítva
NULL = 0xFFFF
VT_INPUT_BASE = 9000  # == tools/gen_params.py

# ------------------------------------------------------------------ objektumtípusok
T_WS, T_DATAMASK, T_ALARMMASK, T_CONTAINER, T_SKMASK, T_KEY, T_BUTTON = 0, 1, 2, 3, 4, 5, 6
T_INNUM, T_INLIST, T_OUTSTR, T_OUTNUM, T_LINE, T_RECT, T_BAR = 9, 10, 11, 12, 13, 14, 18
T_PIC, T_NUMVAR, T_FONT, T_LINEATTR, T_FILLATTR, T_OBJPTR = 20, 21, 23, 24, 25, 27
T_AUXFN2 = 31
AUX_MOMENTARY = 2   # AuxiliaryFunctionType2: kétállású, visszaugró (nyomógomb)

# VT font méretkódok (ISO 11783-6)
FONT_PX = {0: (6, 8), 1: (8, 8), 2: (8, 12), 3: (12, 16), 4: (16, 16), 5: (16, 24), 6: (24, 32),
           7: (32, 32), 8: (32, 48), 9: (48, 64)}

# Latin-1 font: az ő/ű nincs benne, a megszokott õ/û helyettesítést használjuk
LATIN1_MAP = str.maketrans({"ő": "õ", "Ő": "Õ", "ű": "û", "Ű": "Û", "–": "-", "→": ">", "…": "...", "°": "°"})
# ISO 8859-5 (cirill) font: a VT Font Attributes FontType = 5
CYR_MAP = str.maketrans({"–": "-", "—": "-", "…": "...", "→": ">", "«": '"', "»": '"', "°": "", "€": "?"})

# ------------------------------------------------------------------ VT 256 színű paletta (ISO 11783-6 B. melléklet)
BASIC = [(0, 0, 0), (255, 255, 255), (0, 153, 0), (0, 153, 153), (153, 0, 0), (153, 0, 153), (153, 153, 0),
         (204, 204, 204), (153, 153, 153), (0, 0, 255), (0, 255, 0), (0, 255, 255), (255, 0, 0),
         (255, 0, 255), (255, 255, 0), (0, 0, 153)]
LEVELS = (0, 51, 102, 153, 204, 255)
PALETTE = BASIC + [(LEVELS[r], LEVELS[g], LEVELS[b]) for r in range(6) for g in range(6) for b in range(6)]
BLACK, WHITE, GREEN, TEAL, MAROON, PURPLE, OLIVE, SILVER = range(8)
GREY, BLUE, LIME, CYAN, RED, MAGENTA, YELLOW, NAVY = range(8, 16)
BG = SILVER           # világosszürke háttér mindenhol


def vt_text(s: str) -> bytes:
    if POOL_LANG == "ru":
        return s.translate(CYR_MAP).encode("iso8859-5", errors="replace")
    return s.translate(LATIN1_MAP).encode("latin-1")


# ------------------------------------------------------------------ fordítás (tools/i18n)
class Lit(str):
    """Már a pool nyelvén lévő szöveg (src: az eredeti magyar, a hely-ellenőrzéshez)."""
    src = None


MISSING: set[str] = set()     # angol buildnél: szótárból hiányzó feliratok
OVERFLOW: list[str] = []      # angol buildnél: a helyére nem férő feliratok


def tr(s: str) -> Lit:
    """A felirat a pool nyelvén. A végén lévő szóközök (futásidőben felülírt mezők hossza) megmaradnak."""
    if isinstance(s, Lit):
        return s
    out = Lit(s)
    if POOL_LANG != "hu":
        core = s.rstrip(" ")
        if i18n.needs_translation(core):
            t = i18n.lookup(core, vt=True, lang=POOL_LANG)
            if t is None:
                MISSING.add(core)
                t = core
            out = Lit(t.ljust(len(s)) if len(core) < len(s) else t)
    out.src = s
    return out


def lit(s: str) -> Lit:
    """Kódban összerakott, már a pool nyelvén lévő szöveg (nem fordítjuk újra)."""
    out = Lit(s)
    out.src = s
    return out


_near = {}


def nearest(rgb):
    if rgb not in _near:
        r, g, b = rgb
        _near[rgb] = min(range(len(PALETTE)), key=lambda i: (PALETTE[i][0] - r) ** 2 + (PALETTE[i][1] - g) ** 2 +
                         (PALETTE[i][2] - b) ** 2)
    return _near[rgb]


# Lapos rajzok (geometria vázlatok) csak a saját színeikkel – jobb RLE tömörítés
FLAT_COLOURS = [(255, 255, 255), (23, 23, 23), (102, 102, 102), (204, 204, 204), (204, 0, 0), (37, 139, 40),
                (0, 51, 204)]


def flat_c(rgb):
    return min(FLAT_COLOURS, key=lambda c: sum((a - b) ** 2 for a, b in zip(c, rgb)))


def icon_pixels(name: str, size: int, crop=None, bg=BG):
    """SVG → (szélesség, magasság, palettaindexek) a háttérszínre simítva, opcionális vágással."""
    rgba = render(ICON_DIR / f"{name}.svg", size)
    base = Image.new("RGBA", rgba.size, PALETTE[bg] + (255,))
    base.alpha_composite(rgba)
    img = base.convert("RGB")
    if crop:
        k = size / 128.0
        img = img.crop(tuple(round(v * k) for v in crop))
    w, h = img.size
    px = img.load()
    flat = name.startswith("geo/")
    conv = (lambda c: nearest(flat_c(c))) if flat else nearest
    return w, h, bytes(conv(px[x, y]) for y in range(h) for x in range(w))


def rle8(data: bytes) -> bytes:
    out = bytearray()
    i = 0
    while i < len(data):
        j = i
        while j < len(data) and data[j] == data[i] and j - i < 255:
            j += 1
        out += bytes((j - i, data[i]))
        i = j
    return bytes(out)


# ------------------------------------------------------------------ pool modell
@dataclass
class Obj:
    id: int
    type: int
    body: bytes
    meta: dict = field(default_factory=dict)


class Pool:
    def __init__(self):
        self.objs: dict[int, Obj] = {}
        self.names: dict[str, int] = {}
        self.counters: dict[int, int] = {}

    def new_id(self, base: int) -> int:
        n = self.counters.get(base, base)
        while n in self.objs:
            n += 1
        self.counters[base] = n + 1
        return n

    def put(self, ident: int, kind: int, body: bytes, name: str | None = None, **meta) -> int:
        assert 0 <= ident < NULL, ident
        assert ident not in self.objs, f"duplikált ID {ident} ({name})"
        self.objs[ident] = Obj(ident, kind, body, meta)
        if name:
            assert name not in self.names, name
            self.names[name] = ident
        return ident

    def binary(self) -> bytes:
        out = bytearray()
        for ident in sorted(self.objs):
            o = self.objs[ident]
            out += pack("<HB", o.id, o.type) + o.body
        return bytes(out)

    @staticmethod
    def _children(items):
        return b"".join(pack("<Hhh", c, x, y) for c, x, y in items)

    def working_set(self, ident, active_mask, children, bg=BG):
        return self.put(ident, T_WS, pack("<BBHBBB", bg, 1, active_mask, len(children), 0, 0) +
                        self._children(children), kids=children, bg=bg)

    def data_mask(self, ident, softkey_mask, children, bg=BG, name=None):
        return self.put(ident, T_DATAMASK, pack("<BHBB", bg, softkey_mask, len(children), 0) +
                        self._children(children), name, kids=children, bg=bg, sk=softkey_mask)

    def alarm_mask(self, ident, softkey_mask, children, bg=WHITE, priority=1, acoustic=1, name=None):
        return self.put(ident, T_ALARMMASK, pack("<BHBBBB", bg, softkey_mask, priority, acoustic, len(children), 0)
                        + self._children(children), name, kids=children, bg=bg, sk=softkey_mask)

    def container(self, ident, w, h, children, hidden=False, name=None):
        return self.put(ident, T_CONTAINER, pack("<HHBBB", w, h, 1 if hidden else 0, len(children), 0) +
                        self._children(children), name, kids=children, w=w, h=h, hidden=hidden)

    def softkey_mask(self, ident, keys, bg=BG, name=None):
        return self.put(ident, T_SKMASK, pack("<BBB", bg, len(keys), 0) + b"".join(pack("<H", k) for k in keys),
                        name, keys=keys, bg=bg)

    def key(self, ident, code, children, bg=BG, name=None):
        assert 0 < code < 255
        return self.put(ident, T_KEY, pack("<BBBB", bg, code, len(children), 0) + self._children(children), name,
                        kids=children, bg=bg)

    def button(self, ident, w, h, code, children, bg=BG, border=BLACK, name=None):
        return self.put(ident, T_BUTTON, pack("<HHBBBBBB", w, h, bg, border, code, 0, len(children), 0) +
                        self._children(children), name, kids=children, w=w, h=h, bg=bg)

    def font(self, ident, colour, size, name=None):
        ftype = 5 if POOL_LANG == "ru" else 0   # ISO 8859-5 (cirill) az orosz poolban
        return self.put(ident, T_FONT, pack("<BBBBB", colour, size, ftype, 0, 0), name, colour=colour, size=size)

    def line_attr(self, ident, colour, width=1, name=None):
        return self.put(ident, T_LINEATTR, pack("<BBHB", colour, width, 0xFFFF, 0), name, colour=colour, width=width)

    def fill_attr(self, ident, colour, name=None, ftype=2):
        return self.put(ident, T_FILLATTR, pack("<BBHB", ftype, colour, NULL, 0), name, colour=colour)

    def rect(self, ident, w, h, line_attr, fill_attr, suppress=0, name=None):
        return self.put(ident, T_RECT, pack("<HHHBHB", line_attr, w, h, suppress, fill_attr, 0), name,
                        w=w, h=h, line=line_attr, fill=fill_attr, suppress=suppress)

    def out_str(self, ident, text, w, h, font, bg=BG, transparent=True, align=0, name=None):
        text = tr(text)
        if POOL_LANG != "hu" and text.src is not None and text.rstrip() != text.src.rstrip():
            fw = FONT_PX[self.objs[font].meta["size"]][0]
            if fw * len(text.rstrip()) > w >= fw * len(text.src.rstrip()):
                OVERFLOW.append(f"{text.rstrip()!r} ({len(text.rstrip())} > {w // fw} kar., eredeti: {text.src!r})")
        raw = vt_text(text)
        return self.put(ident, T_OUTSTR, pack("<HHBHBHBH", w, h, bg, font, 1 if transparent else 0, NULL, align,
                                              len(raw)) + raw + b"\x00", name, text=text, w=w, h=h, font=font,
                        bg=bg, transparent=transparent, align=align)

    def out_num(self, ident, w, h, font, value=0, scale=1.0, offset=0, decimals=0, align=2, bg=BG,
                transparent=True, name=None):
        return self.put(ident, T_OUTNUM, pack("<HHBHBHIifBBBB", w, h, bg, font, 1 if transparent else 0, NULL,
                                              value, offset, scale, decimals, 0, align, 0), name,
                        w=w, h=h, font=font, value=value, scale=scale, offset=offset, decimals=decimals,
                        align=align, bg=bg, transparent=transparent)

    def in_num(self, ident, w, h, font, value, vmin, vmax, scale, offset, decimals, bg=WHITE, name=None):
        return self.put(ident, T_INNUM, pack("<HHBHBHIIIifBBBBB", w, h, bg, font, 0, NULL, value, vmin, vmax,
                                             offset, scale, decimals, 0, 2, 1, 0), name,
                        w=w, h=h, font=font, value=value, scale=scale, offset=offset, decimals=decimals, bg=bg)

    def in_list(self, ident, w, h, items, value=0, name=None):
        return self.put(ident, T_INLIST, pack("<HHHBBBB", w, h, NULL, value, len(items), 1, 0) +
                        b"".join(pack("<H", i) for i in items), name, w=w, h=h, items=items, value=value)

    def picture(self, ident, icon, size, crop=None, bg=BG, name=None):
        w, h, pix = icon_pixels(icon, size, crop, bg)
        packed = rle8(pix)
        use_rle = len(packed) < len(pix)
        data = packed if use_rle else pix
        # szélesség = tényleges szélesség: a VT nem méretez (BASIC-en 1:1)
        return self.put(ident, T_PIC, pack("<HHHBBBIB", w, w, h, 2, 0x04 if use_rle else 0x00, 0, len(data), 0) +
                        data, name, w=w, h=h, icon=icon, pix=pix)

    def aux_function(self, ident, ftype, children, bg=BG, name=None):
        return self.put(ident, T_AUXFN2, pack("<BBB", bg, ftype, len(children)) + self._children(children), name,
                        kids=children)

    def obj_ptr(self, ident, target, name=None):
        return self.put(ident, T_OBJPTR, pack("<H", target), name, value=target)


P = Pool()

# ------------------------------------------------------------------ alapobjektumok
F_SMALL = P.font(23000, BLACK, 2, "F_SMALL")        # 8×12
F_LABEL = P.font(23001, BLACK, 3, "F_LABEL")        # 12×16
F_LABEL_W = P.font(23002, WHITE, 3, "F_LABEL_W")
F_VALUE = P.font(23003, BLACK, 5, "F_VALUE")        # 16×24
F_BIG = P.font(23004, BLACK, 6, "F_BIG")            # 24×32
F_HUGE = P.font(23005, NAVY, 8, "F_HUGE")           # 32×48
F_TITLE = P.font(23006, WHITE, 5, "F_TITLE")
F_INPUT = P.font(23007, NAVY, 5, "F_INPUT")         # beviteli mezők 16×24
F_INPUT_S = P.font(23008, NAVY, 3, "F_INPUT_S")     # beviteli listák 12×16
F_RED = P.font(23009, RED, 5, "F_RED")
F_VALUE_N = P.font(23010, NAVY, 5, "F_VALUE_N")
F_MSG = P.font(23011, BLACK, 5, "F_MSG")            # állapotsor 16×24
F_LABEL_R = P.font(23012, RED, 3, "F_LABEL_R")

L_BLACK = P.line_attr(24000, BLACK, 1, "L_BLACK")
L_NAVY2 = P.line_attr(24001, NAVY, 2, "L_NAVY2")
L_GREY = P.line_attr(24002, GREY, 1, "L_GREY")

FL_WHITE = P.fill_attr(25000, WHITE, "FL_WHITE")
FL_NAVY = P.fill_attr(25001, NAVY, "FL_NAVY")
FL_SILVER = P.fill_attr(25002, SILVER, "FL_SILVER")
FL_BLACK = P.fill_attr(25003, BLACK, "FL_BLACK")
FL_MSG = P.fill_attr(25004, WHITE, "FL_MSG")        # állapotsor háttere (futásidőben színezve)

# ------------------------------------------------------------------ képek (lustán, méretenként egyszer)
_pic_cache: dict[tuple, int] = {}


_key_pics: set[int] = set()


def PIC(icon: str, size: int, crop=None, bg=BG, key=False) -> int:
    """key=True: softkey / working set jelölő képe – a firmware ezeket a gomb méretéhez igazítja,
    a maszkok képeit a maszk szélességéhez (ezért ugyanaz az ikon a kettőben külön objektum)."""
    ck = (icon, size, crop, bg, key)
    if ck not in _pic_cache:
        stem = icon.split("/")[-1].upper().replace("SOFTKEY_", "SK_").replace("MAIN_", "M_").replace("MENU_", "MN_")
        name = f"PIC_{stem}_{size}" + ("" if bg == BG else "_W") + ("_K" if key else "")
        if crop:
            name += "_C"
        _pic_cache[ck] = P.picture(P.new_id(30000), icon, size, crop, bg, name)
        if key:
            _key_pics.add(_pic_cache[ck])
    return _pic_cache[ck]


# ------------------------------------------------------------------ segédek
def S(text, w=None, h=None, font=F_LABEL, align=0, name=None, transparent=True, bg=BG):
    text = tr(text)
    fw, fh = FONT_PX[P.objs[font].meta["size"]]
    w = w or fw * len(text) + 2
    h = h or fh + 4
    return P.out_str(P.new_id(11000), text, w, h, font, bg=bg, transparent=transparent, align=align, name=name)


def N(name, w, font=F_VALUE, decimals=0, scale=1.0, offset=0, align=2, h=None, value=0):
    fh = FONT_PX[P.objs[font].meta["size"]][1]
    return P.out_num(P.new_id(12000), w, h or fh + 4, font, value=value, scale=scale, offset=offset,
                     decimals=decimals, align=align, name=name)


def R(w, h, fill=FL_WHITE, line=L_BLACK, suppress=0, name=None):
    return P.rect(P.new_id(14000), w, h, line, fill, suppress, name)


def title_bar(text):
    return [(R(MASK, 40, FL_NAVY, L_BLACK, 0x0F), 0, 0), (S(text, 390, 28, F_TITLE), 8, 8)]


def C(w, h, kids, hidden=False, name=None):
    return P.container(P.new_id(3000), w, h, kids, hidden, name)


# ------------------------------------------------------------------ softkey-ek
_key_code = [1]
KEY_PIC = 60
KEY_X = (KEY_REAL_W - KEY_PIC) * SOFTKEY // KEY_REAL_W // 2    # 20 → BASIC-en 30: középre
KEY_Y = (SOFTKEY - KEY_PIC) * SOFTKEY // KEY_REAL_W // 2        # 6 → BASIC-en 9-10


def KEY(name, icon=None, child=None):
    code = _key_code[0]
    _key_code[0] += 1
    kids = []
    if child is not None:
        kids = [(child, KEY_X, KEY_Y)]
    elif icon:
        kids = [(PIC(f"softkeys/{icon}", KEY_PIC, key=True), KEY_X, KEY_Y)]
    return P.key(P.new_id(5000), code, kids, name=name)


def KEYPTR(name, ptr_name, icons):
    pics = [PIC(f"softkeys/{i}", KEY_PIC, key=True) for i in icons]
    ptr = P.obj_ptr(P.new_id(27000), pics[0], ptr_name)
    return KEY(name, child=ptr), pics


K_MASTER, PIC_K_MASTER = KEYPTR("K_MASTER", "OP_K_MASTER", ["softkey_master_off", "softkey_master_on"])
K_METER1, PIC_K_METER1 = KEYPTR("K_METER1", "OP_K_METER1", ["softkey_meter1_off", "softkey_meter1_on"])
K_METER2, PIC_K_METER2 = KEYPTR("K_METER2", "OP_K_METER2", ["softkey_meter2_off", "softkey_meter2_on"])
K_SEC_AUTO, PIC_K_SEC = KEYPTR("K_SEC_AUTO", "OP_K_SEC", ["softkey_tc_off", "softkey_tc_on"])
K_PREFILL, PIC_K_PREFILL = KEYPTR("K_PREFILL", "OP_K_PREFILL", ["softkey_prefill", "softkey_prefill_on"])
K_LAMP1, PIC_K_LAMP1 = KEYPTR("K_LAMP1", "OP_K_LAMP1", ["softkey_lamp1_off", "softkey_lamp1_on"])
K_LAMP2, PIC_K_LAMP2 = KEYPTR("K_LAMP2", "OP_K_LAMP2", ["softkey_lamp2_off", "softkey_lamp2_on"])
K_VALVE, PIC_K_VALVE = KEYPTR("K_VALVE", "OP_K_VALVE", ["softkey_fold", "softkey_marker"])
K_COOLER, PIC_K_COOLER = KEYPTR("K_COOLER", "OP_K_COOLER", ["softkey_cooler_auto", "softkey_cooler_on",
                                                            "softkey_cooler_off"])
K_MODE, PIC_K_MODE = KEYPTR("K_MODE", "OP_K_MODE", ["softkey_mode_auto", "softkey_mode_manual"])
K_CAL_METER, PIC_K_CAL_METER = KEYPTR("K_CAL_METER", "OP_K_CAL_METER", ["softkey_meter1_on", "softkey_meter2_on"])
K_COOLER_REV, PIC_K_COOLER_REV = KEYPTR("K_COOLER_REV", "OP_K_COOLER_REV", ["softkey_cooler_rev", "softkey_cooler_rev_on"])
K_MENU = KEY("K_MENU", "softkey_set")
K_FUNC = KEY("K_FUNC", "softkey_func")
K_CRANK = KEY("K_CRANK", "softkey_crank")
K_BACK = KEY("K_BACK", "softkey_back")
K_BLANK = [KEY(f"K_BLANK{i}") for i in range(3)]
K_RATE_PLUS = KEY("K_RATE_PLUS", "softkey_rate_plus")
K_RATE_MINUS = KEY("K_RATE_MINUS", "softkey_rate_minus")
K_RATE_RESET = KEY("K_RATE_RESET", "softkey_rate_reset")
K_ACK = KEY("K_ACK", "softkey_ack")
K_RESET_DAY = KEY("K_RESET_DAY", "softkey_cancel")
K_START = KEY("K_START", "softkey_start")
K_STOP = KEY("K_STOP", "softkey_stop")
K_SAVE = KEY("K_SAVE", "softkey_save")
K_CANCEL = KEY("K_CANCEL", "softkey_cancel")
K_TARE = KEY("K_TARE", "softkey_tare")
K_SCALE_CAL = KEY("K_SCALE_CAL", "softkey_save")
K_SCALE_TAKE = KEY("K_SCALE_TAKE", "softkey_scale_take")
K_SCALE_PAGE = KEY("K_SCALE_PAGE", "softkey_calib")
K_CRANK_START = KEY("K_CRANK_START", "softkey_start")      # nyomva tartásos (elektromos hajtás)
K_CRANK_RESET = KEY("K_CRANK_RESET", "softkey_crank_reset")  # számláló nullázása, új leforgatás
K_WEIGHT_CLEAR = KEY("K_WEIGHT_CLEAR", "softkey_cancel")     # részmérések törlése
K_CRANK_SAVE = KEY("K_CRANK_SAVE", "softkey_save")
K_CRANK_COPY = KEY("K_CRANK_COPY", "softkey_crank_copy")
K_PRESS_CAL = KEY("K_PRESS_CAL", "softkey_save")
K_TSCALE_TARE = KEY("K_TSCALE_TARE", "softkey_tare")
K_TSCALE_CAL = KEY("K_TSCALE_CAL", "softkey_save")
# motor önhangolás
K_TUNE_PAGE = KEY("K_TUNE_PAGE", "softkey_tune")
K_TUNE_METER, PIC_K_TUNE_METER = KEYPTR("K_TUNE_METER", "OP_K_TUNE_METER", ["softkey_meter1_on", "softkey_meter2_on"])
K_TUNE_START = KEY("K_TUNE_START", "softkey_start")
K_TUNE_STOP = KEY("K_TUNE_STOP", "softkey_stop")
K_TUNE_ACCEPT = KEY("K_TUNE_ACCEPT", "softkey_save")
K_TUNE_DISCARD = KEY("K_TUNE_DISCARD", "softkey_cancel")
K_TUNE_GO = KEY("K_TUNE_GO", "softkey_tune")   # tájékoztató → mérőlap
# beszorulás / visszafordítás próba
K_JAM_PAGE = KEY("K_JAM_PAGE", "softkey_unjam")
K_JAM_METER, PIC_K_JAM_METER = KEYPTR("K_JAM_METER", "OP_K_JAM_METER", ["softkey_meter1_on", "softkey_meter2_on"])
K_JAM_START = KEY("K_JAM_START", "softkey_start")
K_JAM_STOP = KEY("K_JAM_STOP", "softkey_stop")

# oldalak (menü): azonosító → (menüfelirat, ikon)
PAGE_INFO = {
    "machine": ("Gép", "menu/menu_machine"),
    "rate": ("Adagolás", "softkeys/softkey_dosing"),
    "drive": ("Hajtás", "menu/menu_drive"),
    "motor": ("Motorszabályzás", "softkeys/softkey_tune"),
    "jam": ("Beszorulás", "softkeys/softkey_unjam"),
    "keya": ("Keya CAN-motor", "menu/menu_drive"),
    "fan": ("Turbina", "softkeys/softkey_fan"),
    "speed": ("Sebesség", "main/main_speed"),
    "switches": ("Kapcsolók", "softkeys/softkey_switch"),
    "extras": ("Kiegészítõk", "menu/menu_extras"),
    "pressure": ("Nyomás", "main/main_pressure"),
    "cooling": ("Olajhûtés", "main/main_temp"),
    "scale": ("Mérleg", "softkeys/softkey_calib"),
    "tscale": ("Tartálymérleg", "softkeys/softkey_tare"),
    "tc": ("Szakaszolás", "softkeys/softkey_tc"),
    "aog": ("AgOpenGPS", "menu/menu_aog"),
    "geometry": ("Geometria", "softkeys/softkey_geom"),
    "diag": ("Szimuláció", "menu/menu_diag"),
}
K_PAGE = {pid: KEY("K_PG_" + pid.upper(), child=PIC(PAGE_INFO[pid][1], KEY_PIC, key=True)) for pid, _ in pd.VT_PAGES}
K_PG_CALIB = KEY("K_PG_CALIB", "softkey_crank")
K_PG_INFO = KEY("K_PG_INFO", child=PIC("menu/menu_counters", KEY_PIC, key=True))
# beállítás-csoportok (params_def.VT_GROUPS): menü softkey + csoport almenü
GROUP_IDS = [g[0] for g in pd.VT_GROUPS]
K_GROUP = {gid: KEY("K_GR_" + gid.upper(), child=PIC(icon, KEY_PIC, key=True)) for gid, _l, icon, _p in pd.VT_GROUPS}

# --- főképernyő softkey maszkok: (adagolók 1/2) × (elektromos hajtás 0/1).
# BASIC terminál: az első 5 gomb a jobb oszlop felülről, a következő 5 a bal oszlop.
def main_keys(meters: int, electric: bool):
    # elektromos hajtás: vetés BE/KI, +/− és 100% a főképernyőn; leforgatás, automata szakaszolás a Funkciókban.
    # talajhajtás: nincs vetés gomb (a munkakapcsoló indít) és nincs +/− (a dózist a váltó adja): a kuplungok,
    # az automata szakaszolás és a leforgatás van elöl.
    if electric:
        right = [K_MASTER] + ([K_METER2] if meters == 2 else []) + [K_RATE_PLUS, K_RATE_MINUS]
        left = [K_METER1, K_RATE_RESET, K_MODE, K_FUNC, K_PREFILL]
    else:
        right = ([K_METER2] if meters == 2 else []) + [K_SEC_AUTO, K_CRANK]
        left = [K_METER1, K_FUNC]
    right += K_BLANK[:4 - len(right)] + [K_MENU]
    return right + left


SK_MAIN = {}
for meters in (1, 2):
    for electric in (0, 1):
        SK_MAIN[(meters, electric)] = P.softkey_mask(P.new_id(4000), main_keys(meters, bool(electric)),
                                                     name=f"SK_MAIN_M{meters}_E{electric}")


# --- funkció softkey maszkok (a főképernyőn): lámpák / szelep / hűtő engedélyezése szerint
def func_keys(lights: bool, valve: bool, cooler: bool, rev: bool):
    right = [K_BACK, K_SEC_AUTO, K_CRANK, K_ACK, K_COOLER_REV if rev else K_BLANK[0]]
    left = ([K_LAMP1, K_LAMP2] if lights else []) + ([K_VALVE] if valve else []) + ([K_COOLER] if cooler else [])
    return right + left


# bitek: 1 lámpák, 2 szelep, 4 hűtő, 8 visszafúvás
SK_FUNC = []
for bits in range(16):
    SK_FUNC.append(P.softkey_mask(P.new_id(4000), func_keys(bool(bits & 1), bool(bits & 2), bool(bits & 4),
                                                            bool(bits & 8)), name=f"SK_FUNC_{bits}"))
SK_BACK = P.softkey_mask(P.new_id(4000), [K_BACK], name="SK_BACK")
SK_INFO = P.softkey_mask(P.new_id(4000), [K_BACK, K_RESET_DAY], name="SK_INFO")
assert len(pd.VT_GROUPS) <= 8
SK_MENU = P.softkey_mask(P.new_id(4000), [K_BACK, K_PG_CALIB] + [K_GROUP[g] for g in GROUP_IDS], name="SK_MENU")
SK_GROUP = {gid: P.softkey_mask(P.new_id(4000), [K_BACK] + [K_PAGE[pg] for pg in pages], name="SK_GR_" + gid.upper())
            for gid, _l, _ic, pages in pd.VT_GROUPS if len(pages) > 1}
SK_WCAL = P.softkey_mask(P.new_id(4000), [K_BACK, K_START, K_STOP, K_SAVE, K_CANCEL], name="SK_WCAL")
SK_SCALE = P.softkey_mask(P.new_id(4000), [K_BACK, K_TARE, K_SCALE_CAL], name="SK_SCALE")
SK_PRESSURE = P.softkey_mask(P.new_id(4000), [K_BACK, K_PRESS_CAL], name="SK_PRESSURE")
SK_TSCALE = P.softkey_mask(P.new_id(4000), [K_BACK, K_TSCALE_TARE, K_TSCALE_CAL], name="SK_TSCALE")
SK_COOLING = P.softkey_mask(P.new_id(4000), [K_BACK, K_COOLER, K_COOLER_REV], name="SK_COOLING")
SK_CALIB = P.softkey_mask(P.new_id(4000), [K_BACK, K_CAL_METER, K_SCALE_TAKE, K_CRANK_SAVE, K_SCALE_PAGE,
                                            K_CRANK_START, K_CRANK_RESET, K_WEIGHT_CLEAR, K_CRANK_COPY],
                          name="SK_CALIB")
SK_CALIB_GROUND = P.softkey_mask(P.new_id(4000), [K_BACK, K_CAL_METER, K_SCALE_TAKE, K_CRANK_SAVE, K_SCALE_PAGE,
                                                   K_CRANK_RESET, K_WEIGHT_CLEAR, K_CRANK_COPY],
                                 name="SK_CALIB_GROUND")
SK_ALARM = P.softkey_mask(P.new_id(4000), [K_ACK], name="SK_ALARM")
SK_MOTOR = P.softkey_mask(P.new_id(4000), [K_BACK, K_TUNE_PAGE], name="SK_MOTOR")
SK_JAMPG = P.softkey_mask(P.new_id(4000), [K_BACK, K_JAM_PAGE], name="SK_JAMPG")
SK_TUNE_INFO = P.softkey_mask(P.new_id(4000), [K_BACK, K_TUNE_GO], name="SK_TUNE_INFO")
SK_JAM = P.softkey_mask(P.new_id(4000), [K_BACK, K_JAM_METER, K_JAM_START, K_JAM_STOP], name="SK_JAM")
SK_TUNE = P.softkey_mask(P.new_id(4000), [K_BACK, K_TUNE_METER, K_TUNE_START, K_TUNE_STOP, K_TUNE_ACCEPT,
                                           K_TUNE_DISCARD], name="SK_TUNE")

# ------------------------------------------------------------------ szövegek (object pointerrel váltva)
MSG = {}
for key, text in [("manual", "KÉZI ADAGOLÁS"), ("off", "VETÉS KI"), ("raised", "GÉP KIEMELVE"), ("standing", "ÁLL - NEM VET"),
                  ("sowing", "VETÉS"), ("prefill", "CSÕFELTÖLTÉS..."), ("start", "START, INDULHATSZ!"),
                  ("crank", "LEFORGATÁS FUT"), ("alarm", "RIASZTÁS"), ("rev", "HÛTÕ VISSZAFÚVÁS"),
                  ("crank_done", "LEFORGATÁS KÉSZ")]:
    MSG[key] = S(text, 300, 28, F_MSG, name="STR_MSG_" + key.upper())
ALARM_TEXTS = ["1. adagoló nem forog", "2. adagoló nem forog", "1. adagoló: adageltérés",
               "2. adagoló: adageltérés", "Turbina fordulat kicsi", "Turbina fordulat magas",
               "1. tartály kiürült", "2. tartály kiürült", "Nincs sebességjel", "GPS sebesség kiesett",
               "Olaj túlmelegedett", "Olajhõmérõ hiba", "Nyomásszenzor hiba", "Mérleg nem válaszol",
               "Kerék nincs kalibrálva", "Szimuláció aktív", "Task Controller kiesett", "Kerék/GPS seb. eltér",
               "AgOpenGPS kiesett", "1. adagoló beszorult", "2. adagoló beszorult",
               "1. motor hiba (CAN)", "2. motor hiba (CAN)"]
REV_TEXTS = ["Normál", "Leállás", "Visszafúj", "Leállás"]
STR_REV = [S(t, 136, 22, F_LABEL, name=f"STR_REV_{i}") for i, t in enumerate(REV_TEXTS)]
SRC_TEXTS = ["Nincs", "Kerék", "ISOBUS föld", "ISOBUS kerék", "ISOBUS gép", "NMEA GPS", "Szimulált", "AgOpenGPS"]
STR_SRC = [S(t, 150, 22, F_LABEL, name=f"STR_SRC_{i}") for i, t in enumerate(SRC_TEXTS)]
STR_AOG_IP = P.out_str(P.new_id(11000), " " * 15, 186, 22, F_LABEL, name="STR_AOG_IP")
STR_ALARM = [S(lit(tr(t).upper()[:25]), 300, 28, F_LABEL_R, name=f"STR_ALARM_{i}") for i, t in enumerate(ALARM_TEXTS)]
STR_ALARM_BIG = [S(t, 380, 30, F_RED, name=f"STR_ALARMBIG_{i}") for i, t in enumerate(ALARM_TEXTS)]
CAL_STATE = [S("Indításra kész", 184, 22, F_LABEL, name="STR_CAL_IDLE"),
             S("Mérés fut...", 184, 22, F_LABEL, name="STR_CAL_RUN"),
             S("Kész, mentheted", 184, 22, F_LABEL, name="STR_CAL_STOP")]
# futásidőben szöveggel feltöltött visszajelzés (Change String Value), max. 25 látható karakter
STR_MSG_DYN = P.out_str(P.new_id(11000), " " * 32, 300, 18, F_LABEL, name="STR_MSG_DYN")
STR_YES = S("IGEN", 120, 22, F_LABEL, name="STR_YES")
STR_NO = S("NEM", 120, 22, F_LABEL, name="STR_NO")
STR_ON = S("BE", 60, 22, F_LABEL, name="STR_ON")
STR_OFF = S("KI", 60, 22, F_LABEL, name="STR_OFF")
STR_CLOSED = S("zárva", 88, 22, F_LABEL, name="STR_CLOSED")
STR_OPEN = S("nyitva", 88, 22, F_LABEL, name="STR_OPEN")
STR_DOWN = S("LENT", 88, 22, F_LABEL, name="STR_DOWN")
STR_UP = S("FENT", 88, 22, F_LABEL, name="STR_UP")
STR_EMPTY = S("ÜRES", 88, 22, F_LABEL, name="STR_EMPTY")
STR_FULL = S("TELE", 88, 22, F_LABEL, name="STR_FULL")
STR_TC_ON = S("Kapcsolódva", 180, 22, F_LABEL, name="STR_TC_ON")
STR_TC_OFF = S("Nincs kapcsolat", 180, 22, F_LABEL, name="STR_TC_OFF")
STR_TSCALE_ST = [S(t, 186, 22, F_LABEL, name=f"STR_TSCALE_ST_{i}") for i, t in
                 enumerate(["Nincs adat", "Mozgás: szûrt", "Nem nyugodt", "Stabil"])]
STR_TC_DIS = S("Kikapcsolva", 180, 22, F_LABEL, name="STR_TC_DIS")
STR_OK = S("OK", 88, 22, F_LABEL, name="STR_OK")
STR_NONE = S("nincs", 88, 22, F_LABEL, name="STR_NONE")
STR_AUTO = S("Automata", 180, 22, F_LABEL, name="STR_AUTO")
STR_MANUAL = S("Kézi", 180, 22, F_LABEL, name="STR_MANUAL")
STR_METER = [S("1. adagoló", 150, 22, F_LABEL, name="STR_METER1"),
             S("2. adagoló", 150, 22, F_LABEL, name="STR_METER2")]
STR_SETUP_DYN = S("A (nyitott)".ljust(16), 112, 14, F_SMALL, name="STR_SETUP_DYN")   # a profil beállítási szövege
NOTE_TEXTS = ["", "Kívánt menny. a táblázat felett!", "Kívánt menny. a táblázat alatt!",
              "Próbaskála a táblázaton kívül!", "Új skála max: nagyobb kerék kell",
              "Új skála min: aprómag-beállítás", "Állítsd be, forgasd le, mérd le"]
STR_NOTE = [S(t, 388, 18, F_LABEL_R if 0 < i < 6 else F_LABEL, name=f"STR_NOTE_{i}") for i, t in enumerate(NOTE_TEXTS)]
# a növénylista futás közben a gépprofilból íródik (16 hely, CROP_CHARS karakter); az alap a beépített Accord tábla
CROP_SLOTS, CROP_CHARS = 16, 14
CROPS = [t.ljust(CROP_CHARS) for t in ["Búza", "Rozs", "Árpa", "Zab", "Lóbab", "Borsó", "Csillagfürt", "Bükköny",
                                        "Kukorica", "Fû", "Repce", "Vöröshere", "Fû (aprómag)", "Tarlórépa", "", ""]]
TURNS = ["85      ", "42,5    ", "17      "]   # futás közben átírva (fordulat 1/10 ha-ra)

# ================================================================== FŐKÉPERNYŐ
TANK_SIZE = 140
TANK_CROP_L = (8, 12, 116, 112)
TANK_CROP_R = (12, 12, 120, 112)
PIC_TANK_L = [PIC("main/main_tank_left_empty", TANK_SIZE, TANK_CROP_L), PIC("main/main_tank_left_full", TANK_SIZE, TANK_CROP_L)]
PIC_TANK_R = [PIC("main/main_tank_right_empty", TANK_SIZE, TANK_CROP_R), PIC("main/main_tank_right_full", TANK_SIZE, TANK_CROP_R)]
TW = P.objs[PIC_TANK_L[0]].meta["w"]
METER_SIZE = 76
METER_VIEWS = ["main/main_meter_ok", "main/main_meter_work", "main/main_meter_shut_down", "main/main_meter_alarm",
               "main/main_meter_idle"]
PIC_METER = [PIC(v, METER_SIZE) for v in METER_VIEWS]
PIC_WORK = [PIC("main/main_work_off", METER_SIZE), PIC("main/main_work_on", METER_SIZE)]
PIC_PREFILL = PIC("main/main_prefill", METER_SIZE)
BIG = 60
PIC_FAN = [PIC("main/main_fan_ok", BIG), PIC("main/main_fan_alarm", BIG)]
PIC_SPEED = PIC("main/main_speed", BIG)
SMALL = 40
PIC_LAMP_S = [PIC("main/main_lamp_off", SMALL), PIC("main/main_lamp_on", SMALL)]
PIC_VALVE_S = [PIC("main/main_fold_on", SMALL), PIC("main/main_marker_on", SMALL)]
PIC_COOLER_S = [PIC("main/main_cooler_off", SMALL), PIC("main/main_cooler_on", SMALL)]
PIC_SEC_S = [PIC("softkeys/softkey_tc_off", SMALL), PIC("softkeys/softkey_tc_on", SMALL)]

main_kids = []
add = main_kids.append
# tartály (két rekesz), középen
tank_x = (MASK - 2 * TW) // 2
add((P.obj_ptr(27100, PIC_TANK_L[1], "OP_TANK_L"), tank_x, 2))
add((P.obj_ptr(27101, PIC_TANK_R[1], "OP_TANK_R"), tank_x + TW, 2))
# tartálytöltet (tájékoztató): rekeszenként vagy középen egy közös érték, a követés bekapcsolásakor látszik
TKW = TW - 14
for _side, _x in (("L", tank_x + 8), ("R", tank_x + TW + 6)):
    add((C(TKW, 22, [(R(TKW, 22, FL_WHITE, L_GREY), 0, 0),
                     (S(" " * 8, TKW - 4, 18, F_LABEL, align=1, name=f"STR_TANK_{_side}"), 2, 2)],
           hidden=True, name=f"CONT_TANK_{_side}"), _x, 70))
add((C(120, 22, [(R(120, 22, FL_WHITE, L_GREY), 0, 0), (S(" " * 9, 116, 18, F_LABEL, align=1, name="STR_TANK_C"), 2, 2)],
       hidden=True, name="CONT_TANK_C"), tank_x + TW - 60, 70))
# adagolók + munkahelyzet
MY = 116
add((P.obj_ptr(27102, PIC_METER[4], "OP_METER1"), 30, MY))
add((P.obj_ptr(27104, PIC_WORK[0], "OP_WORK"), (MASK - METER_SIZE) // 2, MY))
METER2_CONT = C(METER_SIZE, METER_SIZE, [(P.obj_ptr(27103, PIC_METER[4], "OP_METER2"), 0, 0)], name="CONT_METER2")
add((METER2_CONT, MASK - 30 - METER_SIZE, MY))
# adagolónkénti mennyiség
VY = MY + METER_SIZE + 2
add((N("OUT_ACT1", 100, F_VALUE, decimals=1, scale=0.1, align=1), 18, VY))
add((S("kg/ha", 60, 14, F_SMALL), 118, VY + 8))
# a "cél" sor talajhajtásnál rejtett: ott a nagy szám a beállított kg/ha (menet közben nem változtatható)
add((C(110, 20, [(S("cél", 32, 14, F_SMALL), 0, 2), (N("OUT_TGT1", 70, F_LABEL, decimals=1, scale=0.1, align=0), 34, 0)],
       name="CONT_TGT1"), 18, VY + 26))
RATE2_CONT = C(160, 48, [(N("OUT_ACT2", 100, F_VALUE, decimals=1, scale=0.1, align=1), 0, 0),
                         (S("kg/ha", 60, 14, F_SMALL), 100, 8),
                         (C(110, 20, [(S("cél", 32, 14, F_SMALL), 0, 2),
                                      (N("OUT_TGT2", 70, F_LABEL, decimals=1, scale=0.1, align=0), 34, 0)],
                            name="CONT_TGT2"), 0, 26)], name="CONT_RATE2")
add((RATE2_CONT, MASK - 164, VY))
# középen: eltérés % (csak elektromos hajtás) és feltöltés visszaszámlálás
add((C(64, 22, [(N("OUT_OFFSET", 44, F_LABEL, offset=-100, value=100, align=2), 0, 0), (S("%", 14, 16, F_LABEL), 46, 0)],
       name="CONT_OFFSET"), 160, VY + 4))
PREFILL_CONT = C(80, 22, [(N("OUT_PREFILL", 50, F_LABEL, decimals=1, scale=0.1, align=2), 0, 0),
                          (S("s", 14, 16, F_LABEL), 52, 0)], hidden=True, name="CONT_PREFILL")
add((PREFILL_CONT, 160, VY + 26))
# WiFi szerviz mód: bal felső sarok (a tartály mellett), ikon + hátralévő perc; KI állapotban rejtett
add((C(76, 44, [(PIC("main/main_wifi_on", SMALL), 0, 0), (N("OUT_WIFI_MIN", 24, F_LABEL, align=2), 40, 10),
                (S("p", 10, 14, F_SMALL), 65, 14)], hidden=True, name="CONT_WIFI"), 2, 4))
# állapotsor
SY = 244
add((R(MASK - 8, 34, FL_MSG, L_BLACK), 4, SY))
add((P.obj_ptr(27105, MSG["off"], "OP_MSG"), 12, SY + 4))
add((N("OUT_AREA_DAY", 82, F_LABEL, decimals=2, scale=0.01), MASK - 120, SY + 9))
add((S("ha", 24, 16, F_LABEL), MASK - 36, SY + 9))
# turbina, sebesség
BY = 284
add((P.obj_ptr(27106, PIC_FAN[0], "OP_FAN"), 6, BY))
add((N("OUT_FAN_RPM", 112, F_BIG, align=2), 68, BY + 4))
add((S("1/min", 50, 14, F_SMALL), 130, BY + 40))
add((PIC_SPEED, 206, BY))
add((N("OUT_SPEED", 104, F_BIG, decimals=1, scale=0.1, align=2), 268, BY + 4))
add((S("km/h", 50, 14, F_SMALL), 330, BY + 40))
# kiegészítők sora (a funkció engedélyezésétől függően rejtett konténerek)
XY = 354
x = 2
PRESS_CONT = C(120, 44, [(PIC("main/main_pressure", SMALL), 0, 2), (N("OUT_PRESSURE", 50, F_LABEL, align=2), 40, 4),
                          (S("bar", 30, 14, F_SMALL), 92, 8)], hidden=True, name="CONT_PRESSURE")
add((PRESS_CONT, x, XY))
x += 120
TEMP_CONT = C(100, 44, [(PIC("main/main_temp", SMALL), 0, 2), (N("OUT_TEMP", 40, F_LABEL, align=2), 38, 4),
                         (S("°C", 22, 14, F_SMALL), 80, 8)], hidden=True, name="CONT_TEMP")
add((TEMP_CONT, x, XY))
x += 100
COOLER_CONT = C(SMALL, 44, [(P.obj_ptr(27107, PIC_COOLER_S[0], "OP_COOLER"), 0, 2)], hidden=True, name="CONT_COOLER")
add((COOLER_CONT, x, XY))
x += SMALL + 4
LAMPS_CONT = C(2 * SMALL + 4, 44, [(P.obj_ptr(27108, PIC_LAMP_S[0], "OP_LAMP1"), 0, 2),
                                   (P.obj_ptr(27109, PIC_LAMP_S[0], "OP_LAMP2"), SMALL + 4, 2)],
               hidden=True, name="CONT_LAMPS")
add((LAMPS_CONT, x, XY))
x += 2 * SMALL + 8
VALVE_CONT = C(SMALL, 44, [(P.obj_ptr(27110, PIC_VALVE_S[0], "OP_VALVE"), 0, 2)], hidden=True, name="CONT_VALVE")
add((VALVE_CONT, x, XY))
add((P.obj_ptr(27111, PIC_SEC_S[0], "OP_SEC"), MASK - SMALL - 4, XY + 2))
DM_MAIN = P.data_mask(1000, SK_MAIN[(2, 0)], main_kids, name="DM_MAIN")

# ================================================================== SZÁMLÁLÓK
info = title_bar("SZÁMLÁLÓK")
info += [(S("NAPI", 128, 26, F_VALUE, align=2), 136, 46), (S("ÖSSZES", 128, 26, F_VALUE, align=2), 268, 46)]
rows = [("Terület", "ha", "AREA", 2), ("Megtett út", "km", "DIST", 2), ("Vetési idõ", "óra", "TIME", 1),
        ("1. adagoló", "kg", "KG1", 0), ("2. adagoló", "kg", "KG2", 0)]
for r_i, (lab, unit, key, dec) in enumerate(rows):
    y = 82 + r_i * 44
    info += [(S(lab, font=F_LABEL), 6, y - 2), (S(unit, font=F_SMALL), 6, y + 18),
             (N(f"OUT_DAY_{key}", 128, F_VALUE, decimals=dec, scale=10 ** -dec), 136, y),
             (N(f"OUT_TOT_{key}", 128, F_VALUE, decimals=dec, scale=10 ** -dec), 268, y)]
info += [(R(MASK - 8, 2, FL_BLACK, L_BLACK, 0x0F), 4, 306),
         (S("A napi számlálót a piros X gomb törli.", font=F_SMALL), 6, 316),
         (S("Az összesítõ nem törölhetõ.", font=F_SMALL), 6, 334)]
DM_INFO = P.data_mask(1020, SK_INFO, info, name="DM_INFO")

# ================================================================== MENÜ
menu = title_bar("BEÁLLÍTÁSOK")
# elöl a napi használat (leforgatás, számlálók, diagnosztika), utána a beállítás-csoportok
# (egyoldalas csoport közvetlenül az oldalt nyitja, több oldalasnál a csoport almenüje jön)
menu_items = ["calib", "info", "tank", "diagnose", "wifi"] + ["gr_" + g for g in GROUP_IDS]
MENU_LABEL = {"calib": "Leforgatás", "info": "Számlálók", "diagnose": "Diagnosztika", "tank": "Tartálytölt.",
              "wifi": "WiFi: KI    ",
              **{"gr_" + g: lab for g, lab, _ic, _p in pd.VT_GROUPS}}
# a menügombon legfeljebb 12 karakter fér el
MENU_LABEL.update({"gr_machine": "Gép, geom.", "gr_drive": "Hajtás", "gr_fan": "Turbina, hût.",
                   "gr_tc": "Szakaszolás"})
MENU_LABEL["gr_fan"] = "Turbina"
MENU_ICON = {"calib": "softkeys/softkey_crank", "info": "menu/menu_counters", "diagnose": "menu/menu_diagnose",
             "tank": "main/main_tank_left_full", "wifi": "main/main_wifi_on",
             **{"gr_" + g: ic for g, _l, ic, _p in pd.VT_GROUPS}}
BTN = {}
rows_n = (len(menu_items) + 1) // 2
bh = (MASK - 44) // rows_n
for i, pid in enumerate(menu_items):
    col, row = i % 2, i // 2
    ps = min(36, bh - 10)
    pic = PIC(MENU_ICON[pid], ps)
    b = P.button(6000 + i, 192, bh - 4, 100 + i, [(pic, 4, (bh - 4 - ps) // 2 - 2),
                                                 (S(MENU_LABEL[pid], 146, 20, F_LABEL,
                                                    name="STR_MENU_WIFI" if pid == "wifi" else None),
                                                  42, (bh - 4 - 16) // 2 - 3)],
                 name="BTN_" + pid.upper())
    BTN[pid] = b
    menu.append((b, 4 + col * 198, 42 + row * bh))
DM_MENU = P.data_mask(1030, SK_MENU, menu, name="DM_MENU")

# csoport almenük: oldalgombok ikonnal, címmel és a fő beállítások felsorolásával
PAGE_DESC = {}
for _pid, _ in pd.VT_PAGES:
    _labels = [tr(p.vt_label) for p in pd.P if p.vt_page == _pid]
    _d = ", ".join(_labels[:3])
    PAGE_DESC[_pid] = lit(_d if len(_d) <= 40 else _d[:37].rstrip(", ") + "...")
PAGE_DESC["drive"] = "Hajtás típusa, motorok, kuplung, jeladók"
PAGE_DESC["motor"] = "Fordulat, PWM, rámpák, önhangolás"
PAGE_DESC["jam"] = "Visszafordítás, próba"
PAGE_DESC["keya"] = "Node ID, egység, áttétel, szívverés"
PAGE_DESC["tscale"] = "Tára, kalibrálás ismert tömeggel"
PBTN = {}
GROUP_MASK = {}
for gi, (gid, glabel, _icon, pages) in enumerate(pd.VT_GROUPS):
    if len(pages) < 2:
        continue
    kids = title_bar(lit(tr(glabel).upper()))
    gbh = min(96, (MASK - 52) // len(pages) - 8)
    for k, pid in enumerate(pages):
        b = P.button(6200 + gi * 4 + k, MASK - 12, gbh, 140 + gi * 4 + k,
                     [(PIC(PAGE_INFO[pid][1], 36), 10, (gbh - 36) // 2),
                      (S(PAGE_INFO[pid][0], 300, 22, F_VALUE_N), 58, gbh // 2 - 24),
                      (S(PAGE_DESC[pid], 320, 16, F_SMALL), 58, gbh // 2 + 4)],
                     name="BTN_PG_" + pid.upper())
        PBTN[pid] = b
        # konténerben: a hajtás típusától függően elrejthető (pl. Keya oldal csak Keya hajtásnál)
        kids.append((C(MASK - 12, gbh, [(b, 0, 0)], name="CONT_PG_" + pid.upper()), 6, 48 + k * (gbh + 8)))
    GROUP_MASK[gid] = P.data_mask(1080 + gi, SK_GROUP[gid], kids, name="DM_GR_" + gid.upper())

# ================================================================== BEÁLLÍTÓOLDALAK
VT_OPTION_SHORT = {
    "motor_layout": ("Saját motor", "Egy motor"),
    "tank_fill": ("Kikapcsolva", "Közös", "Tartályonként"),
    "motor_driver": ("Csak PWM", "PWM + DIR", "PWM + PWM"),
    "keya_unit": ("Kimenet", "Motortengely"),
    "meter_layout": ("Bal / jobb", "Elsõ / hátsó"),
    "drive_type": ("Talaj+kuplung", "Elektr. PWM", "Elektr. Keya"),
    "clutch_mode": ("Áram: hajt", "Áram: old"),
    "speed_src": ("Kerékjeladó", "ISOBUS", "ISOBUS+kerék", "Szimulált", "AgOpenGPS", "AOG+kerék"),
    "clutch_lift": ("Old", "Nem old"),
    "sec_src": ("Nincs (kézi)", "ISOBUS TC", "AgOpenGPS"),
    "aog_ip_mode": ("Fix IP", "DHCP"),
    "aog_paint_mode": ("Auto / zöld", "Kézi / sárga"),
    "isobus_speed_pref": ("Automatikus", "Föld/radar", "Trakt. kerék", "Gép választ.", "NMEA GPS"),
    "work_sw": ("Nincs", "NO lent zár", "NC lent bont"),
    "hopper1_nc": ("NO", "NC"),
    "hopper2_nc": ("NO", "NC"),
    "pressure_signal": ("0-5 V", "0,5-4,5 V", "0,5-5 V", "0-4,5 V"),
    "cooler_src": ("Olajtartály", "Hûtõ kimenet", "Melegebb"),
    "hitch_type": ("Függesztett", "Kormányzott", "Vonórúd", "Vonóhorog", "Gömbfej K80"),
}


def raw_scale(step, vmin, vmax):
    """Mérnöki érték ↔ VT nyers érték: kijelzett = (nyers + offset) × skála."""
    offset = round(vmin / step) if vmin < 0 else 0
    return step, offset, round(vmax / step) - offset, round(vmin / step) - offset


ROW_X_LABEL, ROW_X_INPUT, ROW_W_INPUT, ROW_X_UNIT = 6, 214, 136, 354
ROW_W_LIST = 180
CUSTOM_INPUTS = {}  # név → (id, step, min, max, decimals)


def input_number(ident, step, vmin, vmax, decimals, value, h, name=None, w=ROW_W_INPUT):
    scale, offset, rmax, rmin = raw_scale(step, vmin, vmax)
    raw = round(value / step) - offset
    font = F_INPUT if h >= 28 else F_INPUT_S
    return P.in_num(ident, w, h, font, max(rmin, min(rmax, raw)), rmin, rmax, scale, offset, decimals, name=name)


def fits(ok: bool, text: Lit, msg: str) -> None:
    """Hely-ellenőrzés: a magyar poolban hiba, az angolban összegyűjtve jelentjük (OVERFLOW)."""
    if POOL_LANG == "hu":
        assert ok, msg
    elif not ok:
        OVERFLOW.append(f"{msg} (eredeti: {text.src!r})")


def label(text, h):
    text = tr(text)
    fits(12 * len(text) <= 206, text, f"túl hosszú felirat: {text!r}")
    return (S(text, 206, 18, F_LABEL), ROW_X_LABEL, (h - 16) // 2)


def param_row(p: pd.Param, index: int, h: int):
    ident = VT_INPUT_BASE + index
    kids = [label(p.vt_label, h)]
    if p.kind in ("enum", "bool"):
        opts = VT_OPTION_SHORT.get(p.key, p.options)
        items = [S(o, ROW_W_LIST - 18, 18, F_INPUT_S) for o in opts]
        P.in_list(ident, ROW_W_LIST, h - 6, items, int(p.default))
    else:
        input_number(ident, p.step, p.min, p.max, p.decimals, float(p.default), h - 6)
    kids.append((ident, ROW_X_INPUT, 3))
    if p.unit:
        kids.append((S(p.unit, 46, 14, F_SMALL), ROW_X_UNIT, (h - 12) // 2))
    return kids


def custom_row(text, name, step, vmin, vmax, decimals, unit, h, value=0.0):
    ident = P.new_id(9500)
    CUSTOM_INPUTS[name] = (ident, step, vmin, vmax, decimals)
    input_number(ident, step, vmin, vmax, decimals, value, h - 6, name=name)
    kids = [label(text, h), (ident, ROW_X_INPUT, 3)]
    if unit:
        kids.append((S(unit, 46, 14, F_SMALL), ROW_X_UNIT, (h - 12) // 2))
    return kids


def custom_list(text, name, items, h, item_names=None):
    ident = P.new_id(9500)
    CUSTOM_INPUTS[name] = (ident, 1, 0, len(items) - 1, 0)
    P.in_list(ident, ROW_W_LIST, h - 6, [S(o, ROW_W_LIST - 18, 18, F_INPUT_S,
                                          name=item_names[k] if item_names else None) for k, o in enumerate(items)],
              0, name=name)
    return [label(text, h), (ident, ROW_X_INPUT, 3)]


def output_row(text, child, unit, h, x=ROW_X_INPUT):
    text = tr(text)
    fits(ROW_X_LABEL + 12 * len(text) <= x + 2, text, f"túl hosszú felirat: {text!r} (x={x})")
    kids = [label(text, h), (child, x, (h - 24) // 2)]
    if unit:
        kids.append((S(unit, 46, 14, F_SMALL), ROW_X_UNIT, (h - 12) // 2))
    return kids


def num_out(name, decimals=0, scale=1.0, offset=0):
    return N(name, ROW_W_INPUT, F_VALUE_N, decimals=decimals, scale=scale, offset=offset)


def heading(text, h):
    return [(R(MASK - 8, h - 6, FL_SILVER, L_NAVY2, 0x07), 4, 3), (S(text, 380, 18, F_LABEL), 10, (h - 16) // 2)]


PAGE_MASK = {}
PAGE_SK = {"speed": SK_WCAL, "scale": SK_SCALE, "tscale": SK_TSCALE, "pressure": SK_PRESSURE, "cooling": SK_COOLING,
           "motor": SK_MOTOR, "jam": SK_JAMPG}
param_index = {p.key: i for i, p in enumerate(pd.P)}
GEO_PICS = ["geo/geo_mounted", "geo/geo_steer_front", "geo/geo_steer_rear", "geo/geo_trailed_front",
            "geo/geo_trailed_rear"]
GEO_W = 380
GEO_CROP = (0, 58 * 128 / 240, 128, 176 * 128 / 240)
PIC_GEO = [PIC(g, GEO_W, GEO_CROP) for g in GEO_PICS]

for page_no, (pid, title) in enumerate(pd.VT_PAGES):
    params = [p for p in pd.P if p.vt_page == pid]
    extra = []
    if pid == "speed":
        extra = [lambda h: heading("KERÉKKALIBRÁLÁS (pl. 100 m)", h),
                 lambda h: custom_row("Mért távolság", "VT_IN_WCAL_DIST", 1, 10, 1000, 0, "m", h, 100),
                 lambda h: custom_row("Számolt impulzus", "VT_IN_WCAL_PULSES", 1, 0, 1000000, 0, "imp", h),
                 lambda h: output_row("Eredmény", num_out("OUT_WCAL_RES", 1, 0.1), "/100m", h),
                 lambda h: output_row("Állapot", P.obj_ptr(27120, CAL_STATE[0], "OP_WCAL_STATE"), "", h)]
    elif pid == "fan":
        extra = [lambda h: output_row("Fordulat most", num_out("OUT_FAN_RPM2"), "1/min", h)]
    elif pid == "switches":
        extra = [lambda h: heading("BEMENETEK ÁLLAPOTA", h),
                 lambda h: output_row("Munkakapcsoló", C(186, 28, [(P.obj_ptr(27121, STR_OPEN, "OP_WORK_CONTACT"), 0, 0),
                                                                    (P.obj_ptr(27122, STR_UP, "OP_WORK_STATE"), 92, 0)]),
                                      "", h),
                 lambda h: output_row("1. tartály", C(186, 28, [(P.obj_ptr(27123, STR_OPEN, "OP_HOP1_CONTACT"), 0, 0),
                                                                 (P.obj_ptr(27124, STR_FULL, "OP_HOP1_STATE"), 92, 0)]),
                                      "", h),
                 lambda h: output_row("2. tartály", C(186, 28, [(P.obj_ptr(27125, STR_OPEN, "OP_HOP2_CONTACT"), 0, 0),
                                                                 (P.obj_ptr(27126, STR_FULL, "OP_HOP2_STATE"), 92, 0)]),
                                      "", h)]
    elif pid == "pressure":
        extra = [lambda h: output_row("Jel most", num_out("OUT_PRESS_V", 3, 0.001), "V", h),
                 lambda h: output_row("Nyomás most", num_out("OUT_PRESSURE2", 1, 0.1), "bar", h),
                 lambda h: heading("KALIBRÁLÁS ISMERT NYOMÁSON", h),
                 lambda h: custom_row("Ismert nyomás", "VT_IN_PRESS_REF", 0.5, 0, 1000, 1, "bar", h, 50)]
    elif pid == "cooling":
        extra = [lambda h: output_row("Olaj / hûtõ °C", C(186, 28, [(N("OUT_TEMP1", 88, F_VALUE_N, 1, 0.1, -1000), 0, 0),
                                                                (N("OUT_TEMP2", 88, F_VALUE_N, 1, 0.1, -1000), 96, 0)]),
                                      "", h),
                 lambda h: output_row("Ventilátor", C(186, 28, [(P.obj_ptr(27127, STR_OFF, "OP_COOLER_STATE"), 0, 0),
                                                               (P.obj_ptr(27128, STR_AUTO, "OP_COOLER_MODE"), 64, 0)]),
                                      "", h),
                 lambda h: output_row("Visszafúvás", P.obj_ptr(27160, STR_REV[0], "OP_REV_STATE"), "", h),
                 lambda h: output_row("Következõ", num_out("OUT_REV_NEXT"), "perc", h)]
    elif pid == "scale":
        extra = [lambda h: output_row("Nettó tömeg", num_out("OUT_SCALE_KG", 3, 0.001, -100000), "kg", h),
                 lambda h: output_row("Nyers érték", N("OUT_SCALE_RAW", ROW_W_INPUT, F_VALUE_N, offset=-8388608), "", h),
                 lambda h: heading("Üres vödör: TÁRA, súly: MENTÉS", h),
                 lambda h: custom_row("Ismert súly", "VT_IN_SCALE_REF", 0.01, 0, 500, 2, "kg", h, 10)]
    elif pid == "tscale":
        extra = [lambda h: output_row("Nettó tömeg", num_out("OUT_TSCALE_KG", 1, 0.1, -1000000), "kg", h),
                 lambda h: output_row("Nyers érték", N("OUT_TSCALE_RAW", ROW_W_INPUT, F_VALUE_N, offset=-8388608), "", h),
                 lambda h: output_row("Állapot", P.obj_ptr(27196, STR_TSCALE_ST[0], "OP_TSCALE_STATE"), "", h),
                 lambda h: heading("Üres: TÁRA, tömeggel: MENTÉS", h),
                 lambda h: custom_row("Ismert súly", "VT_IN_TSCALE_REF", 0.1, 0, 20000, 1, "kg", h, 500)]
    elif pid == "tc":
        extra = [lambda h: output_row("TC kapcsolat", P.obj_ptr(27129, STR_TC_OFF, "OP_TC_STATE"), "", h),
                 lambda h: output_row("Szakaszvezérlés", P.obj_ptr(27130, STR_MANUAL, "OP_TC_MODE"), "", h)]
    elif pid == "aog":
        extra = [lambda h: heading("ÁLLAPOT", h),
                 lambda h: output_row("Kapcsolat", P.obj_ptr(27161, STR_TC_DIS, "OP_AOG_STATE"), "", h),
                 lambda h: output_row("IP-cím", STR_AOG_IP, "", h),
                 lambda h: output_row("GPS sebesség", num_out("OUT_AOG_SPEED", 1, 0.1), "km/h", h),
                 lambda h: output_row("Szakasz 1 / 2", C(186, 28, [(P.obj_ptr(27162, STR_OFF, "OP_AOG_S1"), 0, 0),
                                                                  (P.obj_ptr(27163, STR_OFF, "OP_AOG_S2"), 70, 0)]),
                                      "", h)]
    elif pid == "diag":
        extra = [lambda h: heading("KIMENETEK / BEMENETEK", h),
                 lambda h: output_row("Kuplung 1 / 2", C(186, 28, [(P.obj_ptr(27131, STR_OFF, "OP_DIAG_CL1"), 0, 0),
                                                                    (P.obj_ptr(27132, STR_OFF, "OP_DIAG_CL2"), 70, 0)]),
                                      "", h),
                 lambda h: output_row("Motor 1 PWM", num_out("OUT_DIAG_PWM1", 1, 0.1), "%", h),
                 lambda h: output_row("Motor 2 PWM", num_out("OUT_DIAG_PWM2", 1, 0.1), "%", h),
                 lambda h: output_row("Adag.1/2 [1/min]", C(186, 28, [(N("OUT_DIAG_RPM1", 88, F_VALUE_N, 1, 0.1), 0, 0),
                                                                    (N("OUT_DIAG_RPM2", 88, F_VALUE_N, 1, 0.1), 96, 0)]),
                                      "", h),
                 lambda h: output_row("Kerék/turb. [Hz]", C(186, 28, [(N("OUT_DIAG_WHEELHZ", 88, F_VALUE_N, 1, 0.1), 0, 0),
                                                                      (N("OUT_DIAG_FANHZ", 88, F_VALUE_N, 1, 0.1), 96, 0)]),
                                      "", h)]
    nrows = len(params) + len(extra)
    reserve = P.objs[PIC_GEO[0]].meta["h"] + 4 if pid == "geometry" else 0
    h = max(28, min(44, (MASK - 42 - reserve) // max(1, nrows)))
    kids = title_bar(title)
    y = 42
    for p in params:
        kids += [(cid, x, y + yy) for cid, x, yy in param_row(p, param_index[p.key], h)]
        y += h
    for fn in extra:
        kids += [(cid, x, y + yy) for cid, x, yy in fn(h)]
        y += h
    if pid == "geometry":
        kids.append((P.obj_ptr(27133, PIC_GEO[3], "OP_GEO"), (MASK - GEO_W) // 2, y + 2))
        y += P.objs[PIC_GEO[0]].meta["h"] + 2
    assert y <= MASK + 2, (pid, y)
    PAGE_MASK[pid] = P.data_mask(1040 + page_no, PAGE_SK.get(pid, SK_BACK), kids, name="DM_PAGE_" + pid.upper())

# ================================================================== LEFORGATÁS
cal = title_bar("LEFORGATÁS")
h = 32
y = 42
cal_rows = [
    lambda: output_row("Adagoló", P.obj_ptr(27140, STR_METER[0], "OP_CAL_METER"), "", h),
    lambda: custom_list("Növény", "VT_IN_CAL_CROP", CROPS, h, [f"STR_CROP_{k}" for k in range(CROP_SLOTS)]),
    lambda: custom_row("Kívánt mennyiség", "VT_IN_CAL_RATE", 0.5, 0.5, 1000, 1, "kg/ha", h, 200),
    lambda: output_row("Táblázati skála", C(186, 28, [(N("OUT_CAL_SCALE", 64, F_VALUE_N, 1, 0.1), 0, 0),
                                                      (STR_SETUP_DYN, 70, 6)]),
                       "", h),
    lambda: custom_list("Fordulat", "VT_IN_CAL_TURNS", TURNS, h, [f"STR_TURN_{k}" for k in range(3)]),
    lambda: custom_row("Próbaskála", "VT_IN_CAL_TSCALE", 0.1, 0, 200, 1, "", h),
    # megszámolt fordulat / cél (nyomva tartásos leforgatás: megszakítható, folytatható)
    lambda: output_row("Megszámolt ford.", C(186, 28, [(N("OUT_CAL_REVS", 92, F_VALUE_N, 1, 0.1), 0, 0),
                                                       (S("/", 16, 24, F_VALUE), 93, 0),
                                                       (N("OUT_CAL_TARGET", 72, F_VALUE_N, 1, 0.1, align=0), 110, 0)]),
                       "", h),
    lambda: custom_row("Mért (összes)", "VT_IN_CAL_MEAS", 0.001, 0, 500, 3, "kg", h),
    lambda: output_row("Várható kg / db", C(186, 28, [(N("OUT_CAL_EXPECT", 110, F_VALUE_N, 3, 0.001), 0, 0),
                                                      (N("OUT_CAL_NW", 40, F_VALUE_N), 120, 0),
                                                      (S("db", 24, 14, F_SMALL), 162, 8)]),
                       "", h),
    lambda: output_row("Új skála, kg/ford", C(186, 28, [(N("OUT_CAL_NEW", 64, F_VALUE_N, 1, 0.1), 0, 0),
                                                        (N("OUT_CAL_KGREV", 112, F_VALUE_N, 4, 0.0001), 70, 0)]),
                       "", h),
    lambda: output_row("", P.obj_ptr(27142, STR_NOTE[6], "OP_CAL_NOTE"), "", h, x=6),
]
for fn in cal_rows:
    cal += [(cid, x, y + yy) for cid, x, yy in fn()]
    y += h
assert y <= MASK + 2, y
DM_CALIB = P.data_mask(1060, SK_CALIB_GROUND, cal, name="DM_CALIB")

# ================================================================== DIAGNOSZTIKA
dg = title_bar("DIAGNOSZTIKA")
h = 27
y = 42


def pair(n1, n2, w=88, dec=1, scale=0.1):
    return C(186, 28, [(N(n1, w, F_VALUE_N, dec, scale), 0, 0), (N(n2, w, F_VALUE_N, dec, scale), 96, 0)])


def pair_ptr(a_id, a_name, b_id, b_name, target=None):
    t = target if target is not None else STR_OFF
    return C(186, 28, [(P.obj_ptr(a_id, t, a_name), 0, 0), (P.obj_ptr(b_id, t, b_name), 96, 0)])


dg_rows = [
    lambda: heading("KAPCSOLATOK", h),
    lambda: output_row("Terminál / TC", pair_ptr(27170, "OP_DG_VT", 27171, "OP_DG_TC", STR_NONE), "", h),
    lambda: output_row("AgOpenGPS", P.obj_ptr(27172, STR_TC_DIS, "OP_DG_AOG"), "", h),
    lambda: output_row("Sebesség forrás", P.obj_ptr(27173, STR_SRC[0], "OP_DG_SRC"), "", h),
    lambda: output_row("Kerék / GPS km/h", pair("OUT_DG_WKMH", "OUT_DG_GKMH"), "", h),
    lambda: output_row("Csúszás", num_out("OUT_DG_SLIP", 1, 0.1), "%", h),
    lambda: heading("BEMENETEK / KIMENETEK", h),
    lambda: output_row("Munka / gomb", pair_ptr(27174, "OP_DG_WORK", 27175, "OP_DG_BTN", STR_UP), "", h),
    lambda: output_row("Adag.1/2 [1/min]", pair("OUT_DG_RPM1", "OUT_DG_RPM2"), "", h),
    lambda: output_row("Motor PWM 1/2 %", pair("OUT_DG_PWM1", "OUT_DG_PWM2"), "", h),
    lambda: output_row("Kerék/turb. [Hz]", pair("OUT_DG_WHZ", "OUT_DG_FHZ"), "", h),
    lambda: output_row("Kuplung 1 / 2", pair_ptr(27176, "OP_DG_CL1", 27177, "OP_DG_CL2"), "", h),
    lambda: output_row("Hûtõ / irányv.", pair_ptr(27178, "OP_DG_COOL", 27179, "OP_DG_REV"), "", h),
]
for fn in dg_rows:
    dg += [(cid, x, y + yy) for cid, x, yy in fn()]
    y += h
assert y <= MASK + 2, y
DM_DIAGNOSE = P.data_mask(1070, SK_BACK, dg, name="DM_DIAGNOSE")

# ================================================================== MOTOR ÖNHANGOLÁS
TUNE_TEXTS = ["Nincs mérés", "Indulás keres.", "Megállás keres.", "Ford. mérése", "Kész - mentés?",
              "Sikertelen"]
STR_TUNE = [S(t, 186, 22, F_LABEL, name=f"STR_TUNE_{i}") for i, t in enumerate(TUNE_TEXTS)]
STR_TUNE_MSG = S(" " * 48, 388, 20, F_SMALL, name="STR_TUNE_MSG")
tn = title_bar("MOTOR ÖNHANGOLÁS")
h = 30
y = 42
tune_rows = [
    lambda: output_row("Adagoló", P.obj_ptr(27180, STR_METER[0], "OP_TUNE_METER"), "", h),
    lambda: output_row("Állapot", P.obj_ptr(27181, STR_TUNE[0], "OP_TUNE_STATE"), "", h),
    lambda: [(STR_TUNE_MSG, 6, (h - 20) // 2)],
    lambda: output_row("Haladás", num_out("OUT_TUNE_PROG"), "%", h),
    lambda: output_row("PWM % / 1/min", pair("OUT_TUNE_PWM", "OUT_TUNE_RPM"), "", h),
    lambda: output_row("Indul / megáll %", pair("OUT_TUNE_START", "OUT_TUNE_STOP"), "", h),
    lambda: output_row("Reakció s / lin %", pair("OUT_TUNE_TAU", "OUT_TUNE_LIN"), "", h),
    lambda: heading("JAVASLAT  /  MOSTANI", h),
    lambda: output_row("Ford. 100% PWM", pair("OUT_TUNE_MAX", "OUT_TUNE_MAX_CUR"), "", h),
    lambda: output_row("PWM minimum %", pair("OUT_TUNE_PMIN", "OUT_TUNE_PMIN_CUR"), "", h),
    lambda: output_row("Szab. állandó", pair("OUT_TUNE_GAIN", "OUT_TUNE_GAIN_CUR", dec=0, scale=1.0), "", h),
]
for fn in tune_rows:
    tn += [(cid, x, y + yy) for cid, x, yy in fn()]
    y += h
assert y <= MASK + 2, y
DM_TUNE = P.data_mask(1075, SK_TUNE, tn, name="DM_TUNE")

# ================================================================== ÖNHANGOLÁS – TUDNIVALÓK
TUNE_INFO_LINES = [
    ("h", "MI FOG TÖRTÉNNI?"),
    ("t", "Kb. 30 s-ig forgatja a kiválasztott adagolót:"),
    ("t", "1. lassan felfuttat, amíg elindul (indulási PWM)"),
    ("t", "2. visszaveszi, amíg megáll (-> PWM minimum)"),
    ("t", "3. 25 / 50 / 75 / 100 % PWM-en méri a fordulatot"),
    ("t", "4. a reakcióidõbõl szabályzási állandót javasol"),
    ("h", "MIT KELL TENNI?"),
    ("t", "- álló gép, vetés KI"),
    ("t", "- vetõmag a tartályban (terhelés alatt pontos)"),
    ("e", ""),
    ("t", "- ne nyúlj a hajtáshoz forgás közben!"),
    ("t", "Megszakítás: Stop, vetés BE vagy kilépés."),
    ("h", "UTÁNA"),
    ("t", "Javaslat és mostani érték egymás mellett;"),
    ("t", "Mentés után kézzel tovább állítható."),
]
STR_TUNE_EST = S(" " * 48, 388, 16, F_SMALL, name="STR_TUNE_EST")
ti = title_bar("ÖNHANGOLÁS - TUDNIVALÓK")
y = 44
for kind, txt in TUNE_INFO_LINES:
    if kind == "h":
        ti.append((S(txt, 380, 18, F_LABEL), 6, y + 2))
        y += 24
    elif kind == "e":
        ti.append((STR_TUNE_EST, 6, y))
        y += 22
    else:
        ti.append((S(txt, 388, 16, F_SMALL), 6, y))
        y += 22
assert y <= MASK + 2, y
DM_TUNE_INFO = P.data_mask(1077, SK_TUNE_INFO, ti, name="DM_TUNE_INFO")

# ================================================================== VISSZAFORDÍTÁS PRÓBA
DRV_TEXTS = ["Csak PWM", "PWM + DIR", "PWM + PWM", "Keya CAN"]
STR_DRV = [S(t, 186, 22, F_LABEL, name=f"STR_DRV_{i}") for i, t in enumerate(DRV_TEXTS)]
STR_JAM_STATE = S(" " * 22, 186, 22, F_LABEL, name="STR_JAM_STATE")
STR_JAM_MSG = S(" " * 48, 388, 20, F_SMALL, name="STR_JAM_MSG")
jm = title_bar("VISSZAFORDÍTÁS PRÓBA")
h = 30
y = 42
jam_rows = [
    lambda: output_row("Adagoló", P.obj_ptr(27190, STR_METER[0], "OP_JAM_METER"), "", h),
    lambda: output_row("Bekötés", P.obj_ptr(27191, STR_DRV[0], "OP_JAM_DRV"), "", h),
    lambda: output_row("Állapot", STR_JAM_STATE, "", h),
    lambda: [(STR_JAM_MSG, 6, (h - 20) // 2)],
    lambda: output_row("Beállított", num_out("OUT_JAM_SET"), "°", h),
    lambda: heading("UTOLSÓ VISSZAFORDÍTÁS", h),
    lambda: output_row("Mért ° / imp.", pair("OUT_JAM_DEG", "OUT_JAM_PULSES", dec=0, scale=1.0), "", h),
    lambda: output_row("Idõ ms / PWM %", pair("OUT_JAM_MS", "OUT_JAM_PWM", dec=0, scale=1.0), "", h),
    lambda: heading("MUNKA KÖZBEN", h),
    lambda: output_row("Beszorult / OK", pair("OUT_JAM_COUNT", "OUT_JAM_REC", dec=0, scale=1.0), "", h),
    lambda: output_row("Terhelés 1/2 %", pair("OUT_LOAD1", "OUT_LOAD2", dec=0, scale=1.0), "", h),
]
for fn in jam_rows:
    jm += [(cid, x, y + yy) for cid, x, yy in fn()]
    y += h
assert y <= MASK + 2, y
DM_JAM = P.data_mask(1076, SK_JAM, jm, name="DM_JAM")

# ================================================================== TARTÁLYTÖLTET
TANK_MODES = ["Kikapcsolva", "Közös", "Tartályonként"]
STR_TANK_MODE = [S(t, 186, 22, F_LABEL, name=f"STR_TANK_MODE_{i}") for i, t in enumerate(TANK_MODES)]
tk = title_bar("TARTÁLYTÖLTET")
h = 34
y = 42
tk += [(cid, x, y + yy) for cid, x, yy in output_row("Követés", P.obj_ptr(27195, STR_TANK_MODE[0], "OP_TANK_MODE"), "", h)]
y += h
for _i in range(2):
    _rows = [heading(f"{_i + 1}. TARTÁLY" if _i else "1. TARTÁLY / KÖZÖS", h),
             custom_row("Bent lévõ", f"VT_IN_TANK{_i + 1}", 1, 0, 50000, 0, "kg", h),
             custom_row("Tankolás  +", f"VT_IN_TANK{_i + 1}_ADD", 1, 0, 50000, 0, "kg", h),
             output_row("Maradék", num_out(f"OUT_TANK{_i + 1}_PCT"), "%", h)]
    _kids = []
    _yy = 0
    for _r in _rows:
        _kids += [(cid, x, _yy + yy2) for cid, x, yy2 in _r]
        _yy += h
    tk.append((C(MASK, _yy, _kids, hidden=_i == 1, name=f"CONT_TANKPG{_i + 1}"), 0, y))
    y += _yy
tk += [(S("A + mezõ hozzáad, a Bent lévõ felülír.", font=F_SMALL), 6, y + 4),
       (S("Csak tájékoztató, nem riaszt.", font=F_SMALL), 6, y + 20)]
assert y + 36 <= MASK + 2, y
DM_TANK = P.data_mask(1078, SK_BACK, tk, name="DM_TANK")

# ================================================================== RIASZTÁS
alarm_kids = [(PIC("main/main_alarm", 120, bg=WHITE), (MASK - 120) // 2, 40),
              (P.obj_ptr(27150, STR_ALARM_BIG[0], "OP_ALARM_TEXT"), 10, 190),
              (S("Nyugtázás: pipa gomb", 380, 20, F_LABEL, bg=WHITE), 10, 300)]
DM_ALARM = P.alarm_mask(1100, SK_ALARM, alarm_kids, name="AM_ALARM")

# ================================================================== AUX-N (joystick) funkciók
# A terminál „AUX hozzárendelés” menüjében ezek a funkciók köthetők a joystick / gombdoboz gombjaihoz.
# A jelölő kép a softkey-k képe (a softkey mérethez igazítva). Minden funkció nyomógombos (visszaugró).
# A firmware a lenyomásra az azonos softkey műveletét hajtja végre (src/app/aux_n.cpp).
AUX_FUNCS = [  # (név, ikon, softkey)
    ("AUX_MASTER", "softkey_master_on", "K_MASTER"),
    ("AUX_METER1", "softkey_meter1_on", "K_METER1"),
    ("AUX_METER2", "softkey_meter2_on", "K_METER2"),
    ("AUX_SEC_AUTO", "softkey_tc_on", "K_SEC_AUTO"),
    ("AUX_RATE_PLUS", "softkey_rate_plus", "K_RATE_PLUS"),
    ("AUX_RATE_MINUS", "softkey_rate_minus", "K_RATE_MINUS"),
    ("AUX_RATE_RESET", "softkey_rate_reset", "K_RATE_RESET"),
    ("AUX_CRANK", "softkey_crank", "K_CRANK_START"),
    ("AUX_LAMP1", "softkey_lamp1_on", "K_LAMP1"),
    ("AUX_LAMP2", "softkey_lamp2_on", "K_LAMP2"),
    ("AUX_VALVE", "softkey_fold", "K_VALVE"),
    ("AUX_COOLER_REV", "softkey_cooler_rev", "K_COOLER_REV"),
    ("AUX_ACK", "softkey_ack", "K_ACK"),
]
AUX_IDS = []
for _i, (_n, _icon, _key) in enumerate(AUX_FUNCS):
    assert _key in P.names, _key
    AUX_IDS.append(P.aux_function(29000 + _i, AUX_MOMENTARY,
                                  [(PIC(f"softkeys/{_icon}", KEY_PIC, key=True), KEY_X, KEY_Y)], name=_n))

# ================================================================== WORKING SET
P.working_set(0, DM_MAIN, [(PIC("main/main_esc_logo_small", 60, key=True), 0, 0)])
P.names["WORKING_SET"] = 0


# ------------------------------------------------------------------ C++ fejléc
def pool_version(data: bytes, lang: str = "hu") -> str:
    """7 karakteres verziócímke a pool tartalmából: ha bármi változik, a VT nem a régi tárolt poolt tölti be.
    A nyelvet az előtag jelzi (SD: magyar, SE: angol, SR: orosz) – a terminál a nyelveket külön tárolhatja."""
    import zlib
    prefix = {"hu": "SD", "en": "SE", "ru": "SR"}.get(lang, "SE")
    return prefix + format(zlib.crc32(data + SCALER_REV) & 0xFFFFF, "05X")


ARRAYS = {
    "PIC_TANK_L": PIC_TANK_L, "PIC_TANK_R": PIC_TANK_R, "PIC_METER": PIC_METER, "PIC_WORK": PIC_WORK,
    "PIC_FAN": PIC_FAN, "PIC_LAMP_S": PIC_LAMP_S, "PIC_VALVE_S": PIC_VALVE_S, "PIC_COOLER_S": PIC_COOLER_S,
    "PIC_SEC_S": PIC_SEC_S, "PIC_GEO": PIC_GEO,
    "PIC_K_MASTER": PIC_K_MASTER, "PIC_K_METER1": PIC_K_METER1, "PIC_K_METER2": PIC_K_METER2, "PIC_K_SEC": PIC_K_SEC,
    "PIC_K_PREFILL": PIC_K_PREFILL, "PIC_K_MODE": PIC_K_MODE, "PIC_K_LAMP1": PIC_K_LAMP1, "PIC_K_LAMP2": PIC_K_LAMP2,
    "PIC_K_VALVE": PIC_K_VALVE, "PIC_K_COOLER": PIC_K_COOLER, "PIC_K_CAL_METER": PIC_K_CAL_METER,
    "PIC_K_COOLER_REV": PIC_K_COOLER_REV, "STR_REV": STR_REV, "STR_SRC": STR_SRC,
    "SK_FUNC": SK_FUNC, "STR_ALARM": STR_ALARM, "STR_ALARMBIG": STR_ALARM_BIG, "STR_CAL": CAL_STATE,
    "STR_METER": STR_METER, "STR_TUNE": STR_TUNE, "PIC_K_TUNE_METER": PIC_K_TUNE_METER,
          "STR_DRV": STR_DRV, "STR_TANK_MODE": STR_TANK_MODE, "STR_TSCALE_ST": STR_TSCALE_ST, "PIC_K_JAM_METER": PIC_K_JAM_METER, "STR_NOTE": STR_NOTE, "K_BLANK": K_BLANK,
}


def header_text(pools: dict) -> str:
    """pools: nyelv → pool bájtjai. Az azonosítók minden nyelven azonosak (a main() ellenőrzi)."""
    lines = ["// GENERÁLT FÁJL – ne szerkeszd kézzel! Forrás: tools/pool/generate_pool.py",
             "#pragma once", "#include <cstdint>", "", "namespace vt {",
             f"constexpr std::uint32_t DESIGN_MASK_PX = {MASK};",
             f"constexpr std::uint32_t DESIGN_SOFTKEY_PX = {SOFTKEY};",
             "/// a pool nyelvei (generated/object_pool.iop: magyar, generated/object_pool_en.iop: angol, "
             "generated/object_pool_ru.iop: orosz)",
             "enum class PoolLang : std::uint8_t { Hu = 0, En = 1, Ru = 2 };"]
    for lang in LANGS:
        lines.append(f"constexpr std::uint32_t POOL_SIZE_{lang.upper()} = {len(pools[lang])};")
        lines.append(f'constexpr const char *POOL_VERSION_{lang.upper()} = "{pool_version(pools[lang], lang)}"; '
                     "// a VT ez alapján cache-el")
    lines += [f"constexpr std::uint16_t VT_INPUT_BASE = {VT_INPUT_BASE};", ""]
    for name, ident in sorted(P.names.items(), key=lambda kv: kv[1]):
        lines.append(f"constexpr std::uint16_t {name} = {ident};")
    lines.append("")
    for aname, ids in ARRAYS.items():
        lines.append(f"constexpr std::uint16_t {aname}[{len(ids)}] = {{{', '.join(map(str, ids))}}};")
    lines.append("/// főképernyő softkey maszk: [adagolók-1][elektromos]")
    lines.append(f"constexpr std::uint16_t SK_MAIN[2][2] = {{{{{SK_MAIN[(1, 0)]}, {SK_MAIN[(1, 1)]}}}, "
                 f"{{{SK_MAIN[(2, 0)]}, {SK_MAIN[(2, 1)]}}}}};")
    lines.append("")
    group_of = {pg: gi for gi, g in enumerate(pd.VT_GROUPS) for pg in g[3]}
    lines.append("/// Beállítóoldalak: maszk, érintőgomb a csoport almenüjében (0 = egyoldalas csoport), softkey, csoport")
    lines.append("struct PageInfo { const char *id; std::uint16_t mask; std::uint16_t button; std::uint16_t key; "
                 "std::uint8_t group; };")
    lines.append(f"constexpr PageInfo PAGES[{len(pd.VT_PAGES)}] = {{")
    page_list = [pid for pid, _ in pd.VT_PAGES]
    for pid in page_list:
        lines.append(f'    {{"{pid}", {PAGE_MASK[pid]}, {PBTN.get(pid, 0)}, {K_PAGE[pid]}, {group_of[pid]}}},')
    lines.append("};")
    lines.append("/// Beállítás-csoportok: almenü maszk (0 = egyoldalas: az első oldal nyílik), menügomb, softkey, első oldal")
    lines.append("struct GroupInfo { const char *id; std::uint16_t mask; std::uint16_t button; std::uint16_t key; "
                 "std::uint8_t first_page; };")
    lines.append(f"constexpr GroupInfo GROUPS[{len(pd.VT_GROUPS)}] = {{")
    for gid, _l, _ic, pages in pd.VT_GROUPS:
        lines.append(f'    {{"{gid}", {GROUP_MASK.get(gid, 0)}, {BTN["gr_" + gid]}, {K_GROUP[gid]}, '
                     f'{page_list.index(pages[0])}}},')
    lines.append("};")
    lines.append(f"constexpr std::uint16_t BTN_PAGE_CALIB = {BTN['calib']};")
    lines.append(f"constexpr std::uint16_t BTN_PAGE_INFO = {BTN['info']};")
    lines.append(f"constexpr std::uint16_t BTN_PAGE_DIAGNOSE = {BTN['diagnose']};")
    lines.append(f"constexpr std::uint16_t BTN_PAGE_TANK = {BTN['tank']};")
    lines.append("")
    lines.append("/// AUX-N funkciók: funkció objektum → az azonos műveletű softkey")
    lines.append("struct AuxFunction { std::uint16_t id; std::uint16_t softkey; };")
    lines.append(f"constexpr AuxFunction AUX_FUNCTIONS[{len(AUX_FUNCS)}] = {{")
    for (n, _icon, k) in AUX_FUNCS:
        lines.append(f"    {{{P.names[n]}, {P.names[k]}}}, // {n}")
    lines.append("};")
    lines.append("")
    lines.append("// Egyedi (nem paraméter) beviteli mezők: id, lépés, min, max")
    lines.append("struct CustomInput { std::uint16_t id; float step, min, max; };")
    for name, (ident, step, vmin, vmax, dec) in CUSTOM_INPUTS.items():
        lines.append(f"constexpr CustomInput {name}_DEF = {{{ident}, {float(step)!r}f, {float(vmin)!r}f, "
                     f"{float(vmax)!r}f}};")
    lines += ["} // namespace vt", ""]
    return "\n".join(lines)


# ------------------------------------------------------------------ méretezési tábla (saját átméretezés)
# A firmware feltöltéskor a terminál valódi méreteihez igazítja a poolt (src/app/pool_scaler.cpp):
#  * maszk-tartalom: pozíció és méret × (VT maszk / 400), fontok a legközelebbi támogatott méretre,
#  * softkey-k és a working set jelölője: a kép a gomb valódi méretéhez (min(szél., mag.) / 80) igazítva,
#    a gomb közepére téve. (Az AgIsoStack saját méretezése a softkey-képeket a maszk arányával méretezné,
#    a pozíciójukat a gomb szélességével – nem négyzetes gomboknál / más arányú terminálon kilóg,
#    pl. Dammann / Müller HD12 és Touch1200.)
SCALER_REV = b"scaler-1"
SC_MASK_U16, SC_MASK_I16, SC_FONT, SC_KEY_PIC_W, SC_KEY_CHILD = 0, 1, 2, 3, 4


def scale_map(pool):
    key_pics = _key_pics
    entries = []   # (abszolút offset, fajta, a, b)
    off = 0
    for ident in sorted(pool.objs):
        o = pool.objs[ident]
        base = off + 3
        t, m = o.type, o.meta

        def kids_at(start, key_like=False):
            for k, (c, _x, _y) in enumerate(m["kids"]):
                pos = base + start + 6 * k + 2
                if key_like:
                    tgt = pool.objs[c]
                    if tgt.type == T_OBJPTR:
                        tgt = pool.objs[tgt.meta["value"]]
                    w, h = (tgt.meta.get("w", 0), tgt.meta.get("h", 0)) if tgt.type == T_PIC else (0, 0)
                    entries.append((pos, SC_KEY_CHILD, w, h))
                else:
                    entries.append((pos, SC_MASK_I16, 0, 0))
                    entries.append((pos + 2, SC_MASK_I16, 0, 0))

        if t == T_WS:
            kids_at(7, key_like=True)
        elif t == T_DATAMASK:
            kids_at(5)
        elif t == T_ALARMMASK:
            kids_at(7)
        elif t == T_CONTAINER:
            entries += [(base, SC_MASK_U16, 0, 0), (base + 2, SC_MASK_U16, 0, 0)]
            kids_at(7)
        elif t == T_KEY:
            kids_at(4, key_like=True)
        elif t == T_AUXFN2:
            kids_at(3, key_like=True)
        elif t == T_BUTTON:
            entries += [(base, SC_MASK_U16, 0, 0), (base + 2, SC_MASK_U16, 0, 0)]
            kids_at(10)
        elif t in (T_OUTSTR, T_OUTNUM, T_INNUM, T_INLIST, T_BAR):
            entries += [(base, SC_MASK_U16, 0, 0), (base + 2, SC_MASK_U16, 0, 0)]
        elif t == T_RECT:
            entries += [(base + 2, SC_MASK_U16, 0, 0), (base + 4, SC_MASK_U16, 0, 0)]
        elif t == T_PIC:
            if ident in key_pics:
                entries.append((base, SC_KEY_PIC_W, m["w"], m["h"]))
            else:
                entries.append((base, SC_MASK_U16, 0, 0))
        elif t == T_FONT:
            entries.append((base + 1, SC_FONT, 0, 0))
        off += 3 + len(o.body)
    # egy kép vagy softkey-ben, vagy maszkon szerepel – a kettő keveredése hibás méretet adna
    for o in pool.objs.values():
        if o.type in (T_DATAMASK, T_ALARMMASK, T_CONTAINER, T_BUTTON):
            for c, _x, _y in o.meta["kids"]:
                assert c not in key_pics, f"softkey-kép maszkon: {c}"
                tgt = pool.objs[c]
                if tgt.type == T_OBJPTR:
                    assert tgt.meta["value"] not in key_pics, f"softkey-kép maszkon (mutatóval): {c}"
        if o.type in (T_KEY, T_AUXFN2):
            for c, _x, _y in o.meta["kids"]:
                tgt = pool.objs[c]
                if tgt.type == T_OBJPTR:
                    tgt = pool.objs[tgt.meta["value"]]
                assert tgt.type != T_PIC or tgt.id in key_pics, f"maszk-kép softkey-ben: {c}"
    return entries


def aux_offsets(pool):
    """Az AUX-N funkció objektumok kezdete és hossza a binárisban (VT2 terminálnak ezeket a firmware
    azonos hosszú String Variable objektumra cseréli – a VT2 nem ismeri a 31-es típust)."""
    out, off = [], 0
    for ident in sorted(pool.objs):
        o = pool.objs[ident]
        if o.type == T_AUXFN2:
            out.append((off, 3 + len(o.body)))
        off += 3 + len(o.body)
    return out


def scale_header(pools: dict) -> str:
    """pools: nyelv → Pool objektum. A táblák nyelvenként mások (a szövegek hossza eltolja az offseteket)."""
    lines = ["// GENERÁLT FÁJL – ne szerkeszd kézzel! Forrás: tools/pool/generate_pool.py",
             "// A pool saját átméretezésének táblája (src/app/pool_scaler.cpp), nyelvenként.", "#pragma once",
             "#include <cstdint>", "", "namespace vt {",
             "enum ScaleKind : std::uint8_t { SC_MASK_U16 = 0, SC_MASK_I16 = 1, SC_FONT = 2, SC_KEY_PIC_W = 3, SC_KEY_CHILD = 4 };",
             "struct ScaleEntry { std::uint32_t offset; std::uint8_t kind; std::uint8_t w; std::uint8_t h; };",
             "/// AUX-N funkció objektumok (kezdet, hossz) – VT2 terminálnál String Variable-re cserélve",
             "struct AuxObjectSpan { std::uint32_t offset; std::uint16_t len; };",
             f"constexpr std::uint32_t SCALE_DESIGN_MASK_PX = {MASK};",
             f"constexpr std::uint32_t SCALE_DESIGN_KEY_PX = {SOFTKEY};"]
    for lang in LANGS:
        pool = pools[lang]
        e = scale_map(pool)
        aux = aux_offsets(pool)
        L = lang.upper()
        lines.append(f"constexpr std::uint32_t SCALE_ENTRY_COUNT_{L} = {len(e)};")
        lines.append(f"constexpr ScaleEntry SCALE_MAP_{L}[SCALE_ENTRY_COUNT_{L}] = {{")
        row = []
        for (o, k, w, h) in e:
            assert w < 256 and h < 256
            row.append(f"{{{o},{k},{w},{h}}}")
            if len(row) == 8:
                lines.append("    " + ", ".join(row) + ",")
                row = []
        if row:
            lines.append("    " + ", ".join(row) + ",")
        lines += ["};"]
        lines.append(f"constexpr std::uint32_t AUX_OBJECT_COUNT_{L} = {len(aux)};")
        lines.append(f"constexpr AuxObjectSpan AUX_OBJECTS_{L}[{max(1, len(aux))}] = {{" +
                     ", ".join(f"{{{o},{n}}}" for o, n in aux) + "};")
    lines += ["/// egy nyelvi pool méretezési táblái",
              "struct PoolTables { const ScaleEntry *scale; std::uint32_t scale_count; const AuxObjectSpan *aux; "
              "std::uint32_t aux_count; };",
              f"constexpr PoolTables POOL_TABLES[{len(LANGS)}] = {{"]
    for lang in LANGS:
        L = lang.upper()
        lines.append(f"    {{SCALE_MAP_{L}, SCALE_ENTRY_COUNT_{L}, AUX_OBJECTS_{L}, AUX_OBJECT_COUNT_{L}}},")
    lines += ["};", "} // namespace vt", ""]
    return "\n".join(lines)


def build_other_language(lang: str) -> dict:
    """A modul újrafuttatása a megadott nyelven (külön névtérben); a névtér a generált objektumokkal."""
    import runpy
    return runpy.run_path(str(Path(__file__)), init_globals={"POOL_LANG": lang}, run_name=f"pool_{lang}")


def check_same_structure(ns: dict) -> list[str]:
    """Az angol pool szerkezete a magyarral azonos: ugyanazok az objektumok, típusok, nevek, táblák."""
    errs = []
    other = ns["P"]
    if other.names != P.names:
        errs.append("eltérő objektumnevek / azonosítók")
    if sorted(other.objs) != sorted(P.objs):
        errs.append("eltérő objektumazonosítók")
    else:
        for ident, o in P.objs.items():
            if other.objs[ident].type != o.type:
                errs.append(f"eltérő típus: {ident}")
    for name in ("ARRAYS", "CUSTOM_INPUTS", "PAGE_MASK", "PBTN", "GROUP_MASK", "K_PAGE", "K_GROUP", "SK_MAIN"):
        if ns[name] != globals()[name]:
            errs.append(f"eltérő {name}")
    return errs


def main():
    data = {"hu": P.binary()}
    others = {}
    errs: list[str] = []
    for lang in LANGS[1:]:
        ns = build_other_language(lang)
        others[lang] = ns
        errs += check_same_structure(ns)
        if ns["MISSING"]:
            errs.append(f"hiányzó {lang} fordítás (tools/i18n/{lang}_vt.py):\n    " +
                        "\n    ".join(repr(m) for m in sorted(ns["MISSING"])))
        if ns["OVERFLOW"]:
            errs.append(f"a {lang} felirat nem fér el:\n    " + "\n    ".join(ns["OVERFLOW"]))
        data[lang] = ns["P"].binary()
    if errs:
        print("HIBA – object pool:\n  " + "\n  ".join(errs), file=sys.stderr)
        return 1
    hdr = header_text(data)
    if any(ns["header_text"](data) != hdr for ns in others.values()):
        print("HIBA – a vt_ids.hpp nyelvenként eltérne", file=sys.stderr)
        return 1
    sc = scale_header({"hu": P, **{lang: ns["P"] for lang, ns in others.items()}})
    files = {"hu": OUT_IOP, "en": OUT_IOP_EN, "ru": OUT_IOP_RU}
    outs = [(files[lang], data[lang]) for lang in LANGS]
    if "--check" in sys.argv:
        ok = all(f.exists() and f.read_bytes() == b for f, b in outs) and OUT_HPP.exists() and \
            OUT_HPP.read_text(encoding="utf-8") == hdr and OUT_SCALE.exists() and \
            OUT_SCALE.read_text(encoding="utf-8") == sc
        print("object pool naprakész" if ok else "object_pool*.iop / vt_ids.hpp ELAVULT – futtasd: "
              "python tools/pool/generate_pool.py", file=sys.stdout if ok else sys.stderr)
        return 0 if ok else 1
    OUT_IOP.parent.mkdir(parents=True, exist_ok=True)
    for f, b in outs:
        f.write_bytes(b)
    OUT_HPP.write_text(hdr, encoding="utf-8")
    OUT_SCALE.write_text(sc, encoding="utf-8")
    pics = sum(1 for o in P.objs.values() if o.type == T_PIC)
    for lang in LANGS:
        print(f"Object pool ({lang}): {len(P.objs)} objektum ({pics} kép), {len(data[lang])} bájt → "
              f"{files[lang].relative_to(ROOT)}")
    if "--preview" in sys.argv:
        import types
        import preview
        preview.render_all(sys.modules[__name__], PREVIEW_DIR)
        for lang, ns in others.items():
            preview.render_all(types.SimpleNamespace(**ns), PREVIEW_DIR / lang)
    return 0


if __name__ == "__main__":
    sys.exit(main())
