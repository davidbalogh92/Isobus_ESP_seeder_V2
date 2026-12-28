#!/usr/bin/env python3
"""Egyetlen igazságforrás a vetőgép-vezérlő beállítható paramétereihez.

Ebből generálódik:
  * include/seeder/params_gen.hpp  (C++ Settings struktúra + paramétertábla)
  * a VT object pool beállítóoldalai (tools/pool/generate_pool.py)
  * a webes felület űrlapjai (a firmware a /api/schema végponton adja ki)
  * docs/PARAMETEREK_HU.md

Szabályok:
  * A kulcs (key) soha ne változzon, ha már kint van firmware: ez az NVS/JSON azonosító.
  * Új paraméter bárhová kerülhet, de a kulcs legyen új. A tárolás kulcs alapú.
  * A `vt_page` adja meg, melyik VT beállítóoldalon jelenjen meg (None = csak web).
  * `feature`: a paraméter csak akkor látszik a weben, ha ez a (bool) funkció engedélyezve van.
"""
from __future__ import annotations

from dataclasses import dataclass
from typing import Optional, Sequence

MAX_METERS = 2
MAX_SECTIONS = 2


@dataclass(frozen=True)
class Param:
    key: str
    group: str
    label: str            # teljes magyar felirat (web)
    vt_label: str         # rövid felirat a VT-re (max 20 karakter)
    kind: str             # "float" | "int" | "enum" | "bool" | "str"
    default: float | int | str
    min: float = 0
    max: float = 0
    step: float = 1
    decimals: int = 0
    unit: str = ""
    options: Sequence[str] = ()
    vt_page: Optional[str] = None
    help: str = ""
    feature: str = ""             # web: csak akkor látszik, ha ez a kapcsoló Igen
    c_name: str = ""
    scope: str = ""               # hatókör jelölése: "isobus" | "aog" | "" (mindenhol érvényes)

    @property
    def cname(self) -> str:
        return self.c_name or self.key


GROUPS = [
    # (azonosító, web felirat, ikon kulcs)
    ("machine", "Gép", "machine"),
    ("rate", "Adagolás és feltöltés", "rate"),
    ("drive", "Adagolóhajtás", "drive"),
    ("fan", "Turbina", "fan"),
    ("speed", "Sebesség", "speed"),
    ("switches", "Kapcsolók", "switches"),
    ("extras", "Kiegészítők", "extras"),
    ("pressure", "Nyomásmérés (lenyomatás)", "pressure"),
    ("cooling", "Olajhőmérséklet és hűtés", "cooling"),
    ("scale", "Mérleg", "scale"),
    ("tscale", "Tartálymérleg", "scale"),
    ("tc", "Szakaszolás, Task Controller és geometria", "tc"),
    ("aog", "AgOpenGPS (Ethernet / UDP)", "aog"),
    ("sim", "Szimuláció / teszt", "sim"),
    ("system", "Rendszer", "system"),
]

YES_NO = ("Nem", "Igen")
NO_NC = ("NO (záró)", "NC (bontó)")

P: list[Param] = []


def add(*args, **kw):
    P.append(Param(*args, **kw))


# --------------------------------------------------------------------------- gép
add("width_m", "machine", "Munkaszélesség", "Munkaszélesség", "float", 6.0, 1.0, 20.0, 0.01, 2, "m",
    vt_page="machine")
add("section_count", "machine", "Szakaszok száma", "Szakaszok száma", "int", 2, 1, MAX_SECTIONS, 1, 0, "db",
    vt_page="machine",
    help="2 szakasz: az 1. adagoló a bal, a 2. a jobb félszélességet veti. 1 szakasz: a Task Controller a "
         "teljes szélességet egyben kapcsolja (pl. első/hátsó soros gépnél mindkét adagolót együtt), a két "
         "adagoló gombja a kezelőnek továbbra is külön működik.")
add("meter_count", "machine", "Adagolók száma", "Adagolók száma", "int", 2, 1, MAX_METERS, 1, 0, "db",
    vt_page="machine")
add("tank_count", "machine", "Tartályok (rekeszek) száma", "Tartályok száma", "int", 2, 1, 2, 1, 0, "db",
    vt_page="machine")
add("tank_fill", "machine", "Tartálytöltet követése", "Töltet követés", "enum", 0,
    options=("Kikapcsolva", "Közös mennyiség", "Tartályonként"), vt_page="machine",
    help="Tájékoztató: a megadott tankolt mennyiségből levonja a kijuttatott vetőmagot, és a főképernyő "
         "tartályán mutatja a maradékot (nem riaszt). Közös: két tartálynál is egy mennyiség; Tartályonként: "
         "rekeszenként külön. A tankolás a Beállítások → Tartálytöltet oldalon (VT) vagy a weben adható meg.")
add("meter_layout", "machine", "Két adagoló elrendezése", "Adagolók", "enum", 0,
    options=("Bal / jobb félszélesség", "Első / hátsó sor (teljes szélesség)"), vt_page="machine",
    help="Első/hátsó soros gépnél mindkét adagoló a teljes szélességet veti: a terület mindig a teljes "
         "szélességgel számolódik, és csak 1 szakasz lehet.")
add("sec_w1", "machine", "1. (bal) szakasz szélessége", "1. szakasz", "float", 3.0, 0.1, 20.0, 0.01, 2, "m",
    vt_page="machine", help="2 szakasznál. A 2. szakasz = munkaszélesség − 1. szakasz.")

# --------------------------------------------------------------------------- adagolás
add("rate1", "rate", "1. adagoló előírt mennyiség", "Előírt 1", "float", 200.0, 0.5, 1000.0, 0.5, 1, "kg/ha",
    vt_page="rate")
add("rate2", "rate", "2. adagoló előírt mennyiség", "Előírt 2", "float", 200.0, 0.5, 1000.0, 0.5, 1, "kg/ha",
    vt_page="rate")
add("cal1_kg_rev", "rate", "1. adagoló kg / adagolófordulat (leforgatásból)", "Kg/ford. 1", "float", 0.2353,
    0.0001, 20.0, 0.0001, 4, "kg", vt_page="rate",
    help="A leforgatás eredménye. Elektromos hajtásnál ebből számolja a szükséges fordulatot, talajhajtásnál "
         "a kijuttatott mennyiséget.")
add("cal2_kg_rev", "rate", "2. adagoló kg / adagolófordulat (leforgatásból)", "Kg/ford. 2", "float", 0.2353,
    0.0001, 20.0, 0.0001, 4, "kg", vt_page="rate")
add("rate_step_pct", "rate", "Léptetés (+/− gomb)", "Léptetés +/-", "float", 5.0, 1, 50, 1, 0, "%",
    vt_page="rate")
add("rate_tol_pct", "rate", "Eltérés riasztás (elektromos hajtás)", "Eltérés riasztás", "float", 10.0, 2, 50, 1, 0,
    "%", vt_page="rate")
add("crank_turns_10", "rate", "Leforgatás: adagoló-fordulat 1/10 ha-ra", "Ford. 1/10 ha", "float", 85.0, 5.0,
    2000.0, 0.5, 1, "ford", vt_page="rate",
    help="Gépállandó: ennyi adagolófordulat felel meg 1/10 hektárnak (Accord: 85). Ebből számolódik a leforgatás "
         "1/10, 1/20 és 1/50 ha-os célja, és egymotoros elektromos hajtásnál a motor fordulata.")
add("crank_autostop", "rate", "Leforgatás megáll a célfordulatnál", "Leforg. megáll", "bool", 1, options=YES_NO,
    vt_page="rate", help="Elektromos hajtásnál a motor a célfordulatnál (85 / 42,5 / 17) magától megáll, akkor is, "
                         "ha a gombot még nyomod. 'Nem': amíg nyomod, forog.")
add("prefill_auto", "rate", "Automatikus feltöltés induláskor (sarkokban)", "Auto feltöltés", "bool", 1,
    options=YES_NO, vt_page="rate",
    help="Csak elektromos hajtásnál. Ha álló gépnél leengeded a gépet (munkakapcsoló) vagy elindítod a vetést, "
         "az adagolók a 'feltöltési sebességhez' tartozó fordulattal előre feltöltik a csöveket, majd "
         "az indulás után még az utánfutási ideig így forognak.")
add("prefill_speed_kmh", "rate", "Feltöltési (elméleti) sebesség", "Feltöltési seb.", "float", 8.0, 1.0, 20.0,
    0.1, 1, "km/h", vt_page="rate")
add("prefill_time_s", "rate", "Feltöltési idő (álló gép)", "Feltöltési idő", "float", 3.0, 0.0, 30.0, 0.1, 1, "s",
    vt_page="rate")
add("prefill_after_s", "rate", "Utánfutás indulás után", "Utánfutás", "float", 4.0, 0.0, 20.0, 0.1, 1, "s",
    vt_page="rate")

# --------------------------------------------------------------------------- hajtás
add("drive_type", "drive", "Adagolók hajtása", "Hajtás", "enum", 0,
    options=("Talajhajtás + elektromágneses kuplung", "Elektromos – PWM motorvezérlő", "Elektromos – Keya CAN-motor"),
    vt_page="drive",
    help="Talajhajtás: a talajkerék hajtja az adagolókat, a vezérlő a kuplungokat kapcsolja. Elektromos – PWM: "
         "motorvezérlő (Cytron, Pololu, IBT-2 …) a panel PWM kimenetein, enkóderrel. Elektromos – Keya: saját "
         "fordulatszabályzású CAN-motor az ISOBUS-szal közös buszon (beállítás: Keya CAN-motor oldal).")
add("motor_layout", "drive", "Motorok (elektromos hajtás)", "Motorok", "enum", 0,
    options=("Adagolónként saját motor", "Egy motor hajtja mindkét adagolót (kuplungokkal)"), vt_page="drive",
    help="Egy motornál a motor a talajkereket helyettesíti: a haladással arányosan forog (fordulat 1/10 ha-ra "
         "alapján), a kg/ha-t adagolónként a skála adja, a kuplungok adagolónként kapcsolnak (mint talajhajtásnál). "
         "Az 1. motor kimenetét használja, a fordulatot az 1. adagoló enkódere (IN3) méri.")
add("motor_driver", "drive", "PWM motorvezérlő bekötése", "Motorvezérlő", "enum", 0,
    options=("Csak PWM (egy irány)", "PWM + DIR (Cytron, Pololu)", "PWM + PWM (IBT-2)"),
    vt_page="drive",
    help="Csak PWM: GPIO47 / GPIO48 a PWM, a motor csak előre forog. PWM + DIR: GPIO47 / 48 a PWM, GPIO21 / 45 "
         "az irány (DIR). PWM + PWM (IBT-2): előre GPIO47 / 48 (RPWM), hátra GPIO21 / 45 (LPWM), R_EN és L_EN 5 V-on. "
         "Az 1. motor 47 + 21, a 2. motor 48 + 45. A visszafordításhoz (beszorulás) irányváltós bekötés kell. "
         "Csak 'Elektromos – PWM motorvezérlő' hajtásnál számít.")
add("clutch_mode", "drive", "Kuplung típusa", "Kuplung", "enum", 0,
    options=("Áram alatt hajt", "Áram alatt old"), vt_page="drive")
add("clutch_lift", "drive", "Kuplung kiemeléskor / megálláskor (talajhajtás)", "Kuplung kiemel.", "enum", 1,
    options=("Old (kiemeléskor lekapcsol)", "Nem old (csak szakasz / gomb)"), vt_page="drive",
    help="Talajhajtásnál kiemelt vagy álló gépnél az adagoló úgysem forog, ezért a kuplungot alapból csak a "
         "szakaszolás és az adagológombok kapcsolják. 'Old': a régi működés, kiemeléskor is lekapcsol.")
add("meter_ppr", "drive", "Adagolótengely-jeladó impulzus / fordulat (talajhajtás)", "Jeladó imp/ford", "int", 1,
    1, 100, 1, 0, "imp", vt_page="drive")
add("meter_timeout_s", "drive", "Adagoló nem forog riasztás késleltetése", "Nem forog késl.", "float", 5.0, 1.0,
    60.0, 0.5, 1, "s", vt_page="drive",
    help="Ha a vetés feltételei teljesülnek (vetés BE, gép lent, halad, adagoló bekapcsolva), és ennyi ideig "
         "nem jön impulzus az adagolótól, riasztás.")
add("encoder_ppr", "drive", "Enkóder impulzus / adagolófordulat (motor)", "Enkóder imp/ford", "int", 50, 1, 5000, 1,
    0, "imp", vt_page="drive")
add("motor_max_rpm", "drive", "Adagoló fordulat 100% PWM-nél", "Ford. 100% PWM", "float", 60.0, 1.0, 600.0, 0.5, 1,
    "1/min", vt_page="motor", help="Az előrecsatoláshoz; a szabályzó ebből indul, utána az enkóder alapján korrigál.")
add("pwm_min_pct", "drive", "PWM minimum (forgás közben)", "PWM minimum", "float", 8.0, 0, 100, 1, 0, "%",
    vt_page="motor")
add("pwm_max_pct", "drive", "PWM maximum", "PWM maximum", "float", 100.0, 1, 100, 1, 0, "%", vt_page="motor")
add("ramp_up_s", "drive", "Felfutás (0 → 100%)", "Felfutás", "float", 1.0, 0.0, 10.0, 0.1, 1, "s",
    vt_page="motor")
add("ramp_down_s", "drive", "Lefutás (100% → 0)", "Lefutás", "float", 0.5, 0.0, 10.0, 0.1, 1, "s",
    vt_page="motor")
add("reg_gain", "drive", "Szabályzási állandó (1 lassú – 10 gyors)", "Szab. állandó", "int", 5, 1, 10, 1, 0, "",
    vt_page="motor")
add("pwm_freq_hz", "drive", "PWM frekvencia", "PWM frekvencia", "int", 1000, 100, 20000, 100, 0, "Hz",
    vt_page="motor", help="Cytron / Pololu / IBT-2: 16000–20000 Hz csendes (nem sípol). Alacsonyabb frekvencián a "
                          "motor jobban indul kis PWM-nél, de hallhatóan sípol.")
add("motor_invert", "drive", "Forgásirány megfordítása", "Irány fordítva", "bool", 0, options=YES_NO,
    vt_page="motor", help="Ha a motor 'előre' parancsra visszafelé forog (irányváltós bekötésnél).")
add("unjam_enable", "drive", "Beszorulásnál visszafordítás", "Visszafordítás", "bool", 1, options=YES_NO,
    vt_page="jam", help="Ha az adagoló beszorul (hajtott motor, de nem jön enkóderjel), a motor megáll, a "
                          "beállított szöggel visszafordul, majd újra előre indul. Csak irányváltós bekötésnél "
                          "(PWM + DIR vagy IBT-2). 'Nem' (vagy egyirányú bekötés): beszorulásnál megáll és riaszt.")
add("unjam_deg", "drive", "Visszafordítás mértéke", "Vissza mérték", "float", 30.0, 5.0, 180.0, 5.0, 0, "°",
    vt_page="jam", help="Adagolótengely-fok, az enkóder impulzusaiból számolva.")
add("unjam_tries", "drive", "Visszafordítási próbák száma", "Vissza próbák", "int", 3, 1, 5, 1, 0, "db",
    vt_page="jam", help="Ennyi sikertelen próba után a motor áll és riaszt. 5 s rendben forgás után nullázódik.")
add("jam_detect_s", "drive", "Beszorulás felismerési ideje", "Felismerés", "float", 0.6, 0.2, 5.0, 0.1, 1, "s",
    vt_page="jam", help="Ennyi ideig nem jön enkóderjel elég nagy PWM mellett (vagy a PWM a maximumon, és a "
                          "fordulat a cél negyede alatt) → beszorulás.")
add("keya_node1", "drive", "Keya: 1. motor CAN azonosító (node ID)", "1. motor ID", "int", 1, 1, 31, 1, 0, "",
    vt_page="keya", help="A motorban beállított node ID (gyárilag 1). Két motornál a 2. motort át kell állítani (pl. 2).")
add("keya_node2", "drive", "Keya: 2. motor CAN azonosító (node ID)", "2. motor ID", "int", 2, 1, 31, 1, 0, "",
    vt_page="keya")
add("keya_unit", "drive", "Keya: a fordulat/s mire vonatkozik", "Ford. egység", "enum", 1,
    options=("Hajtómű kimenete (adagoló)", "Motortengely (× áttétel)"), vt_page="keya",
    help="A gyári leírás nem mondja meg. Próbával dönthető el: 1 ford/s parancsra a kimenő tengely másodpercenként "
         "1-et fordul (→ kimenet), vagy 1/áttételnyit (→ motortengely). KY40…-PX40-49: áttétel 49.")
add("keya_gear", "drive", "Keya: hajtómű áttétel", "Áttétel", "float", 49.0, 1.0, 500.0, 0.5, 1, "",
    vt_page="keya")
add("keya_hb_ms", "drive", "Keya: szívverés-időkorlát a motorban", "Szívverés", "int", 500, 0, 5000, 50, 0, "ms",
    vt_page="keya", help="Induláskor a vezérlő beírja a motorba (33-as paraméter): ha ennyi ideig nem jön szívverés, "
                         "a motor magától megáll. 0 = nem írja be.")
add("motor_deadband_pct", "drive", "Indulási PWM (holtsáv)", "Indulási PWM", "float", 0.0, 0, 60, 0.5, 1, "%",
    vt_page="motor", help="Ennél kisebb PWM-nél a motor nem forog. Az önhangolás méri és menti; a terhelési mutató "
                          "és az előrecsatolás pontosításához.")

# --------------------------------------------------------------------------- turbina
add("crank_rpm", "drive", "Motoros leforgatás fordulata", "Leforg. ford.", "float", 0.0, 0.0, 200.0, 1.0, 0,
    "1/min", vt_page="motor",
    help="Elektromos hajtásnál ennyivel forgat a motoros leforgatás (adagolófordulat / perc). 0 = automatikus "
         "(a 100% PWM-hez tartozó fordulat fele, legfeljebb 40). A célfordulat előtti utolsó fordulaton lassít, de "
         "nem a motor biztos forgási határa (1,5 × PWM minimum) alá, és ha a motor megakad, visszagyorsít.")
add("fan_ppr", "fan", "Turbina impulzus / fordulat", "Imp/fordulat", "int", 1, 1, 100, 1, 0, "imp", vt_page="fan")
add("fan_min_rpm", "fan", "Riasztás e fordulat alatt", "Min. fordulat", "int", 2500, 0, 20000, 10, 0, "1/min",
    vt_page="fan",
    help="Csak akkor riaszt, ha a gép dolgozik: munkakapcsolóval lent van és halad; munkakapcsoló nélkül "
         "ha halad és a vetés BE.")
add("fan_max_rpm", "fan", "Riasztás e fordulat felett (0 = nincs)", "Max. fordulat", "int", 0, 0, 20000, 10, 0,
    "1/min", vt_page="fan")
add("fan_delay_s", "fan", "Riasztás késleltetése", "Késleltetés", "float", 5.0, 0.0, 60.0, 0.5, 1, "s",
    vt_page="fan")

# --------------------------------------------------------------------------- sebesség
add("speed_src", "speed", "Sebesség forrása", "Sebesség forrása", "enum", 0,
    options=("Kerékjeladó", "ISOBUS (GPS/radar/traktor)", "ISOBUS, kiesésnél kerék", "Szimulált",
             "AgOpenGPS (GPS)", "AgOpenGPS, kiesésnél kerék"),
    vt_page="speed", help="AgOpenGPS: a sebességet az AgIO-tól kapja Ethernet/UDP-n (PGN 254), ehhez az "
                          "AgOpenGPS kapcsolatot be kell kapcsolni.")
add("isobus_speed_pref", "speed", "ISOBUS sebességüzenet", "ISOBUS üzenet", "enum", 0,
    options=("Automatikus", "Földsebesség (radar/GPS)", "Traktor kerék", "Gép által választott", "NMEA GPS (SOG)"),
    vt_page="speed", help="Automatikus sorrend: gép által választott > föld (radar/GPS) > NMEA GPS > traktor kerék. "
                          "Ha a terminál megosztja a GPS sebességét, az 'NMEA GPS' vagy 'Földsebesség' jön.",
    scope="isobus")
add("wheel_ppm", "speed", "Kerékjeladó impulzus / 100 m", "Imp/100 m", "float", 100.0, 1, 100000, 0.1, 1, "imp",
    vt_page="speed")
add("sim_speed", "speed", "Szimulált sebesség", "Szimulált seb.", "float", 8.0, 0, 30, 0.1, 1, "km/h",
    vt_page="speed")
add("min_work_speed", "speed", "Haladás küszöb (ez alatt áll a gép)", "Haladás küszöb", "float", 1.0, 0.1, 10.0, 0.1,
    1, "km/h", vt_page="speed")
add("slip_alarm_pct", "speed", "Kerék – GPS sebességeltérés riasztás (0 = nincs)", "Eltérés riasztás", "float",
    0.0, 0.0, 50.0, 1.0, 0, "%", vt_page="speed",
    help="A kerékjeladó és a GPS (AgOpenGPS vagy ISOBUS) sebességének eltérése (csúszás). Csak haladás "
         "közben, mindkét jel megléte esetén figyel.")
add("slip_delay_s", "speed", "Eltérés riasztás késleltetése", "Eltérés késl.", "float", 3.0, 0.5, 30.0, 0.5, 1, "s",
    vt_page="speed")
add("speed_timeout_ms", "speed", "Sebességjel időtúllépés (ISOBUS)", "Jel időtúllépés", "int", 1500, 200, 10000, 100,
    0, "ms")

# --------------------------------------------------------------------------- kapcsolók
add("work_sw", "switches", "Munkakapcsoló (gép lent)", "Munkakapcsoló", "enum", 1,
    options=("Nincs", "Van – NO (lent zár)", "Van – NC (lent bont)"), vt_page="switches",
    help="Ha van, a 'gép lent' állapot a vetés (adagolók, terület) feltétele.")
add("work_sw_tc", "switches", "Munkakapcsoló az automata szakaszolásnál is feltétel", "Munkakapcs. → TC",
    "bool", 1, options=YES_NO, vt_page="switches",
    help="Igen: TC-SEC automata szakaszolásnál is csak lent vet (a TC-nek kiemelt gépnél 'nem dolgozik' "
         "jelentést küldünk). Nem: automatában csak a TC dönt.",
    scope="isobus")
add("hopper1_nc", "switches", "1. tartály leürülésgátló kapcsoló", "1. tartály kapcs.", "enum", 0, options=NO_NC,
    vt_page="switches", help="NO: üres tartálynál zár. NC: üres tartálynál bont.")
add("hopper2_nc", "switches", "2. tartály leürülésgátló kapcsoló", "2. tartály kapcs.", "enum", 0, options=NO_NC,
    vt_page="switches")
add("hopper_delay_s", "switches", "Leürülés jelzés szűrése", "Tartály szűrés", "float", 2.0, 0.0, 30.0, 0.5, 1, "s",
    vt_page="switches")
add("crank_btn", "switches", "Leforgató nyomógomb a gépen (IN8)", "Leforgató gomb", "bool", 0, options=YES_NO,
    vt_page="switches",
    help="Elektromos hajtásnál amíg nyomod, a kiválasztott adagoló forog (leforgatás). Talajhajtásnál 2 s "
         "nyomás nullázza a leforgatási számlálót. NO gomb, GND felé zár.")
add("out_invert", "switches", "Kimenetek fordított szintje (relémodul)", "Kimenet fordítva", "bool", 0,
    options=YES_NO, vt_page="switches", help="Igen: alacsony szint kapcsolja be a relét (kuplung, lámpa, szelep, hűtő).")

# --------------------------------------------------------------------------- kiegészítők
add("lights_enable", "extras", "Munkalámpák (2 db)", "Munkalámpák", "bool", 0, options=YES_NO, vt_page="extras")
add("lamp1_relay", "extras", "1. munkalámpa kimenete", "Lámpa 1 kimenet", "enum", 3,
    options=("Relé 1 (kuplung 1)", "Relé 2 (kuplung 2)", "Relé 3 (szelep)", "Relé 4", "Relé 5", "Relé 6 (hűtő)", "Relé 7 (visszafúvás)", "Relé 8 (szabad)"),
    help="Melyik relé kapcsolja az 1. munkalámpát (alap: relé 4). Ha más funkció reléjét választod, mindkettő "
         "kapcsolja (VAGY kapcsolat) – csak szabad relét válassz.")
add("lamp2_relay", "extras", "2. munkalámpa kimenete", "Lámpa 2 kimenet", "enum", 4,
    options=("Relé 1 (kuplung 1)", "Relé 2 (kuplung 2)", "Relé 3 (szelep)", "Relé 4", "Relé 5", "Relé 6 (hűtő)", "Relé 7 (visszafúvás)", "Relé 8 (szabad)"), help="Melyik relé kapcsolja a 2. munkalámpát (alap: relé 5).")
add("crank_lamp", "extras", "Munkalámpa villan leforgatásnál", "Lámpa leforgatás", "bool", 1, options=YES_NO,
    vt_page="extras", help="Minden megszámolt fordulatnál röviden (0,15 s) felvillan; a célfordulatnál 5 s-ig gyorsan "
                           "villog, utána a mentésig folyamatosan világít (a gép mögött is látszik). Csak ha a munkalámpák engedélyezve vannak.")
add("valve_enable", "extras", "Nyitás / nyomjelző váltószelep", "Nyitás/nyomjelző", "bool", 0, options=YES_NO,
    vt_page="extras", help="Alapban a hidraulikakör a gépet nyitja/csukja; a szelep bekapcsolva a nyomjelzőre tereli.")
add("pressure_enable", "extras", "Nyomásmérés (lenyomatás, ADS1115)", "Nyomásmérés", "bool", 0, options=YES_NO,
    vt_page="extras")
add("temp_enable", "extras", "Olajhőmérséklet + hűtőventilátor (2× DS18B20)", "Olajhőmérséklet", "bool", 0,
    options=YES_NO, vt_page="extras")
add("scale_enable", "extras", "Leforgatási mérleg (HX711)", "Mérleg", "bool", 0, options=YES_NO, vt_page="extras")
add("tscale_enable", "extras", "Tartálymérleg (NAU7802, I2C)", "Tartálymérleg", "bool", 0, options=YES_NO,
    vt_page="extras",
    help="Az egész géptartály tömege mérlegcellákkal, NAU7802 erősítővel az I2C buszon (0x2A). Csak tájékoztató: "
         "a főképernyőn, a weben és a külső kijelzőn látszik, nem riaszt (a leürülést a tartályszenzorok jelzik).")

# --------------------------------------------------------------------------- nyomás
add("pressure_range_bar", "pressure", "Szenzor méréshatár", "Méréshatár", "float", 250.0, 1.0, 1000.0, 1.0, 0, "bar",
    vt_page="pressure", feature="pressure_enable")
add("pressure_signal", "pressure", "Szenzor kimenőjele", "Kimenőjel", "enum", 1,
    options=("0–5 V", "0,5–4,5 V", "0,5–5 V", "0–4,5 V"), vt_page="pressure", feature="pressure_enable")
add("pressure_cal", "pressure", "Kalibrációs szorzó", "Kalibr. szorzó", "float", 1.0, 0.5, 2.0, 0.001, 3, "",
    vt_page="pressure", feature="pressure_enable",
    help="Az 'Ismert nyomás' kalibrálás állítja be (1,000 = gyári jelleggörbe).")
add("pressure_zero_bar", "pressure", "Nullpont-eltolás", "Nullpont", "float", 0.0, -50.0, 50.0, 0.1, 1, "bar",
    vt_page="pressure", feature="pressure_enable")
add("pressure_ch", "pressure", "ADS1115 csatorna", "ADS csatorna", "int", 0, 0, 3, 1, 0, "",
    feature="pressure_enable")
add("pressure_divider", "pressure", "Bemeneti feszültségosztó (V szenzor / V ADS)", "", "float", 1.0, 1.0, 10.0,
    0.001, 3, "", feature="pressure_enable",
    help="Ha az ADS1115 bemenete előtt osztó van (pl. 3,3 V-os táp esetén), add meg az arányát.")

# --------------------------------------------------------------------------- olajhűtés
add("cooler_on_c", "cooling", "Hűtőventilátor bekapcsol", "Bekapcsol", "float", 60.0, 20.0, 120.0, 0.5, 1, "°C",
    vt_page="cooling", feature="temp_enable")
add("cooler_off_c", "cooling", "Hűtőventilátor kikapcsol", "Kikapcsol", "float", 50.0, 10.0, 115.0, 0.5, 1, "°C",
    vt_page="cooling", feature="temp_enable")
add("cooler_src", "cooling", "Szabályozó hőmérő", "Szabályozó hőmérő", "enum", 0,
    options=("Olajtartály", "Hűtő kimenet", "A melegebb"), vt_page="cooling", feature="temp_enable")
add("temp_alarm_c", "cooling", "Túlmelegedés riasztás (0 = nincs)", "Riasztás felett", "float", 85.0, 0.0, 130.0, 0.5,
    1, "°C", vt_page="cooling", feature="temp_enable")
add("rev_enable", "cooling", "Hűtőventilátor visszafúvás (forgásirány-váltás, relé 7)", "Visszafúvás", "bool", 0,
    options=YES_NO, vt_page="cooling", feature="temp_enable",
    help="A hűtő kifúvása: a ventilátor leáll, a várakozás után az irányváltó relé (motor polaritás / "
         "hidraulika irányváltó) bekapcsol és a ventilátor visszafelé fúj, majd újra várakozás után vissza.")
add("rev_interval_min", "cooling", "Visszafúvás gyakorisága (0 = csak kézi)", "Gyakoriság", "int", 20, 0, 240, 1, 0,
    "perc", vt_page="cooling", feature="temp_enable")
add("rev_time_s", "cooling", "Visszafúvás időtartama", "Időtartam", "float", 15.0, 2.0, 120.0, 1.0, 0, "s",
    vt_page="cooling", feature="temp_enable")
add("rev_pause_s", "cooling", "Leállási idő irányváltás előtt / után", "Leállási idő", "float", 5.0, 1.0, 60.0, 0.5, 1,
    "s", vt_page="cooling", feature="temp_enable",
    help="Ennyi ideig áll a ventilátor, mielőtt irányt vált (motor / hidraulika kímélése).")
add("temp_swap", "cooling", "A két DS18B20 hőmérő felcserélése", "", "bool", 0, options=YES_NO,
    feature="temp_enable",
    help="A hőmérőket a firmware a ROM-azonosítójuk sorrendjében számozza. Ha az olajtartály és a hűtő "
         "kimenet értéke fordítva jelenik meg, kapcsold be.")

# --------------------------------------------------------------------------- mérleg
add("scale_capacity_kg", "scale", "Mérlegcella méréshatára", "Méréshatár", "float", 50.0, 1.0, 500.0, 0.5, 1, "kg",
    vt_page="scale", feature="scale_enable")
add("scale_factor", "scale", "Mérleg kalibrációs tényező (beütés / kg)", "Tényező", "float", 85000.0, 1.0, 10000000.0,
    0.1, 1, "1/kg", vt_page="scale", feature="scale_enable",
    help="A 'Kalibrálás ismert súllyal' állítja be.")
add("scale_offset", "scale", "Mérleg nullpont (tára, nyers)", "", "float", 0.0, -20000000.0, 20000000.0, 1.0, 0, "",
    feature="scale_enable")

# --------------------------------------------------------------------------- tartálymérleg
add("tscale_factor", "tscale", "Tartálymérleg tényező (beütés / kg)", "Tényező", "float", 2000.0, 1.0, 10000000.0,
    0.1, 1, "1/kg", vt_page="tscale", feature="tscale_enable",
    help="A 'Kalibrálás ismert súllyal' állítja be (VT: Tartálymérleg oldal, MENTÉS gomb; web: Kalibrálás).")
add("tscale_offset", "tscale", "Tartálymérleg nullpont (tára, nyers)", "", "float", 0.0, -20000000.0, 20000000.0,
    1.0, 0, "", feature="tscale_enable")

# --------------------------------------------------------------------------- TC + geometria
add("sec_src", "tc", "Automata szakaszolás forrása", "Szakaszolás forr.", "enum", 1,
    options=("Nincs (csak kézi)", "ISOBUS Task Controller", "AgOpenGPS"), vt_page="tc",
    help="Az 'AUTO' gomb ezt a forrást kapcsolja be. A kézi adagológombok mindig érvényesek: kikapcsolt "
         "adagolót az automata sem kapcsol be.")
add("tc_enable", "tc", "Task Controller kliens", "TC kliens", "bool", 1, options=YES_NO, vt_page="tc",
    scope="isobus")
add("tc_sec", "tc", "Automatikus szakaszvezérlés (TC-SEC)", "TC-SEC", "bool", 1, options=YES_NO, vt_page="tc",
    scope="isobus")
add("tc_geo", "tc", "Kijuttatási térkép (TC-GEO, kg/ha az adagolóknak)", "TC-GEO", "bool", 0, options=YES_NO,
    vt_page="tc",
    scope="isobus")
add("hitch_type", "tc", "Csatlakozás", "Csatlakozás", "enum", 2,
    options=("Függesztett", "Kormányzott vonórúd", "Vonórúd (vonószem)", "Vonóhorog", "Gömbfej (K80)"),
    vt_page="geometry",
    scope="isobus")
add("geo_a_m", "tc", "A: vonópont → csuklópont (kormányzott vonórúd)", "A vonópont-csukló", "float", 0.0, 0.0, 20.0,
    0.01, 2, "m", vt_page="geometry",
    scope="isobus")
add("geo_b_m", "tc", "B: csuklópont → csoroszlyák (függesztett: vonópont → csoroszlyák)", "B csukló-csorosz.",
    "float", 4.0, 0.0, 20.0, 0.01, 2, "m", vt_page="geometry",
    scope="isobus")
add("geo_c_m", "tc", "C: csuklópont → kerékagy (fordulópont)", "C csukló-tengely", "float", 3.0, 0.0, 20.0, 0.01, 2,
    "m", vt_page="geometry",
    scope="isobus")
add("geo_y_m", "tc", "D: oldalirányú eltolás (+ jobbra)", "D oldaleltolás", "float", 0.0, -5.0, 5.0, 0.01, 2, "m",
    vt_page="geometry",
    scope="isobus")
add("delay_on_ms", "tc", "Tehetetlenség BE (csak ISOBUS TC)", "Tehetetl. BE (TC)", "int", 800, 0, 5000, 10, 0, "ms",
    vt_page="tc", scope="isobus",
    help="Csak az ISOBUS Task Controllernek szól (előre kapcsolás). AgOpenGPS-nél az előretekintést az "
         "AgOpenGPS szakaszbeállításainál kell megadni.")
add("delay_off_ms", "tc", "Tehetetlenség KI (csak ISOBUS TC)", "Tehetetl. KI (TC)", "int", 400, 0, 5000, 10, 0, "ms",
    vt_page="tc", scope="isobus")

# --------------------------------------------------------------------------- AgOpenGPS
add("aog_enable", "aog", "AgOpenGPS kapcsolat (Ethernet, UDP 8888 / 9999)", "AgOpenGPS", "bool", 0, options=YES_NO,
    vt_page="aog", scope="aog",
    help="Csak Ethernetes panelen (Waveshare ESP32-S3-ETH). A vezérlő gépmodulként jelenik meg az AgIO-ban: "
         "sebességet (PGN 254) és szakaszállapotot (PGN 239) fogad, festést / munkakapcsolót (PGN 234) küld. "
         "Az autokormány-modul kommunikációjához nem nyúl.")
add("aog_ip_mode", "aog", "IP-cím", "IP-cím", "enum", 0, options=("Fix IP", "DHCP"), vt_page="aog", scope="aog",
    help="AgOpenGPS-hez fix IP kell, az AgIO alhálózatában (alap: 192.168.5.x).")
add("aog_ip", "aog", "Fix IP-cím (a 4. bájt maradjon szabad az AgIO hálózatán)", "", "str", "192.168.5.130", 7, 15,
    scope="aog", feature="aog_enable",
    help="Az AgIO 'alhálózat beállítása' (PGN 201) az első három bájtot átírja.")
add("aog_paint", "aog", "Festés / munkakapcsoló küldése az AgOpenGPS-nek", "Festés küldése", "bool", 1,
    options=YES_NO, vt_page="aog", scope="aog",
    help="Gép lent: 3 'BE' csomag (utána a kezelő az AgOpenGPS-ben kézzel leállíthatja), gép fent: 'KI' "
         "500 ms-onként. Az AgOpenGPS a festést a szakaszaival együtt kezeli.")
add("aog_paint_mode", "aog", "Festés módja", "Festés módja", "enum", 0,
    options=("Automata / zöld", "Kézi / sárga"), vt_page="aog", scope="aog",
    help="Automata: az AgOpenGPS automata szakaszként kezeli (zöld). Kézi: fix kézi BE/KI a vetőgép "
         "szakaszai szerint (sárga). Ha a szakaszolás forrása AgOpenGPS, mindig automata.")

# --------------------------------------------------------------------------- szimuláció
add("sim_inputs", "sim", "Bemenetek szimulációja (turbina, adagolók, munkakapcsoló)", "Bemenetek szim.",
    "bool", 0, options=YES_NO, vt_page="diag",
    help="Próbapadi teszthez: a turbina, az adagolók és az enkóderek impulzusait a firmware állítja elő, a "
         "munkakapcsoló 'lent' állapotú.")
add("sim_fan_rpm", "sim", "Szimulált turbinafordulat", "Szim. turbina", "int", 3500, 0, 10000, 10, 0, "1/min",
    vt_page="diag")
add("sim_wheel", "sim", "Kerékimpulzus szimuláció a szimulált sebességből", "Kerék szimuláció", "bool", 0,
    options=YES_NO, vt_page="diag")

# --------------------------------------------------------------------------- rendszer
add("wifi_pass", "system", "Wi-Fi jelszó (8–32 karakter)", "", "str", "12345678", 8, 32)
add("wifi_timeout_min", "system", "WiFi szerviz mód: kikapcsol tétlenség után", "", "int", 20, 5, 60, 1, 0, "perc",
    help="A WiFi alapból KI van kapcsolva; bekapcsolás a VT menüjéből (WiFi), a külső kijelzőről vagy a leforgató gomb "
         "(IN8) bekapcsoláskori 3 s-os nyomva tartásával. Ennyi perc tétlenség után magától lekapcsol (kliens "
         "csatlakozása vagy OTA alatt nem). Aktív munkakapcsolónál nem kapcsolható be. Az Etherneten át a web mindig elérhető.")
add("ecu_instance", "system", "ECU példány (több gép egy buszon)", "", "int", 0, 0, 7, 1, 0, "")
add("isobus_delay_s", "system", "ISOBUS indulás késleltetése (terminál lassabban indul)", "", "int", 0, 0, 60, 1,
    0, "s", scope="isobus",
    help="Ennyi másodperccel később jelentkezik be a CAN buszra. Ha a terminál (pl. Müller) a később "
         "induló gépet nem találja, állíts be 10–20 s-ot.")
add("isobus_retry_s", "system", "Újracsatlakozás, ha nincs terminál (0 = ki)", "", "int", 30, 0, 600, 5, 0, "s",
    scope="isobus",
    help="Ha ennyi ideig nincs VT kapcsolat, a vezérlő újra bejelentkezik (címigénylés), és a VT/TC "
         "kapcsolatot újrakezdi.")
add("realarm_s", "system", "Nyugtázott, fennálló riasztás újra (0 = soha)", "", "int", 0, 0, 3600, 10, 0, "s")
add("ui_lang", "system", "Nyelv / Language", "", "enum", 0,
    options=("Automatikus (a terminál nyelve)", "Magyar", "English", "Русский"),
    help="Automatikus: ha a terminál (VT) nyelve magyar, orosz vagy angol, azon a nyelven jelenik meg a felület "
         "a terminálon, a weben és a Windows-programban; minden más nyelvnél – vagy ha a terminál nem küld "
         "nyelvet – angol. Terminál nélkül marad az eddigi nyelv. Magyar / English / Русский: mindig az, a "
         "terminál nyelvétől függetlenül.")


# --------------------------------------------------------------------------- VT oldalak
VT_PAGES = [
    # (azonosító, cím a VT-n)
    ("machine", "GÉP"),
    ("rate", "ADAGOLÁS, FELTÖLTÉS"),
    ("drive", "HAJTÁS"),
    ("motor", "MOTORSZABÁLYZÁS"),
    ("jam", "BESZORULÁS"),
    ("keya", "KEYA CAN-MOTOR"),
    ("fan", "TURBINA"),
    ("speed", "SEBESSÉG"),
    ("switches", "KAPCSOLÓK"),
    ("extras", "KIEGÉSZÍTÕK"),
    ("pressure", "NYOMÁSMÉRÉS"),
    ("cooling", "OLAJHÕMÉRSÉKLET"),
    ("scale", "MÉRLEG"),
    ("tscale", "TARTÁLYMÉRLEG"),
    ("tc", "SZAKASZOLÁS, TC"),
    ("aog", "AGOPENGPS"),
    ("geometry", "GEOMETRIA"),
    ("diag", "SZIMULÁCIÓ / TESZT"),
]


# A beállítások menüje (VT, web, Windows): csoportok → oldalak, a permetező mintájára.
# (azonosító, felirat, ikon, oldalak) – minden VT oldal pontosan egy csoportban van.
VT_GROUPS = [
    ("rate", "Adagolás", "softkeys/softkey_dosing", ["rate"]),
    ("machine", "Gép, geometria", "menu/menu_machine", ["machine", "geometry"]),
    ("drive", "Hajtás, motor", "menu/menu_drive", ["drive", "motor", "jam", "keya"]),
    ("fan", "Turbina, hûtés", "softkeys/softkey_fan", ["fan", "cooling"]),
    ("measure", "Mérés", "main/main_speed", ["speed", "scale", "tscale", "pressure"]),
    ("switches", "Kapcsolók", "softkeys/softkey_switch", ["switches", "extras"]),
    ("tc", "Szakaszolás, TC", "softkeys/softkey_tc", ["tc", "aog"]),
    ("service", "Szerviz", "menu/menu_diag", ["diag"]),
]


def by_key():
    return {p.key: p for p in P}


def validate():
    keys = set()
    bools = {p.key for p in P if p.kind == "bool"}
    for p in P:
        assert p.key not in keys, p.key
        keys.add(p.key)
        assert p.group in {g[0] for g in GROUPS}, p
        if p.kind in ("float", "int"):
            assert p.min <= float(p.default) <= p.max, p
        if p.kind in ("enum", "bool"):
            assert 0 <= int(p.default) < len(p.options), p
        if p.vt_page:
            assert p.vt_page in {x[0] for x in VT_PAGES}, p
            assert len(p.vt_label) <= 17, p.vt_label
        if p.feature:
            assert p.feature in bools, p
        assert p.scope in ("", "isobus", "aog"), p
    _grouped = [pg for g in VT_GROUPS for pg in g[3]]
    assert sorted(_grouped) == sorted(x[0] for x in VT_PAGES), "minden VT oldal pontosan egy csoportban"
    return True


validate()
