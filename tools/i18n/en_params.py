# Angol fordítás – paraméterek (tools/params_def.py): felirat, rövid VT-felirat (≤ 17 karakter),
# mértékegység, választható értékek, súgó, csoportok. Kulcs a magyar szöveg.

EN = {
    # --- csoportok (web)
    "Adagolás és feltöltés": "Rate and pre-fill",
    "Adagolóhajtás": "Meter drive",
    "Nyomásmérés (lenyomatás)": "Pressure (downforce)",
    "Olajhőmérséklet és hűtés": "Oil temperature and cooling",
    "Szakaszolás, Task Controller és geometria": "Sections, Task Controller and geometry",
    "AgOpenGPS (Ethernet / UDP)": "AgOpenGPS (Ethernet / UDP)",
    "Szimuláció / teszt": "Simulation / test",
    "Rendszer": "System",

    # --- gép
    "Munkaszélesség": "Working width",
    "Szakaszok száma": "Number of sections",
    "2 szakasz: az 1. adagoló a bal, a 2. a jobb félszélességet veti. 1 szakasz: a Task Controller a teljes "
    "szélességet egyben kapcsolja (pl. első/hátsó soros gépnél mindkét adagolót együtt), a két adagoló gombja a "
    "kezelőnek továbbra is külön működik.":
        "2 sections: meter 1 seeds the left half, meter 2 the right half. 1 section: the Task Controller switches "
        "the full width at once (e.g. both meters together on a front/rear row machine); the operator's two meter "
        "keys still work separately.",
    "Adagolók száma": "Number of meters",
    "Tartályok (rekeszek) száma": "Number of tanks (compartments)",
    "Tartályok száma": "Number of tanks",
    "Tartálytöltet követése": "Tank content tracking",
    "Töltet követés": "Content tracking",
    "Közös mennyiség": "Shared amount",
    "Tájékoztató: a megadott tankolt mennyiségből levonja a kijuttatott vetőmagot, és a főképernyő tartályán "
    "mutatja a maradékot (nem riaszt). Közös: két tartálynál is egy mennyiség; Tartályonként: rekeszenként külön. "
    "A tankolás a Beállítások → Tartálytöltet oldalon (VT) vagy a weben adható meg.":
        "For information: subtracts the applied seed from the refilled amount and shows the remainder on the tank "
        "of the main screen (no alarm). Shared: one amount even with two tanks; Per tank: separately per "
        "compartment. Refills are entered on Settings → Tank fill (VT) or on the web.",
    "Két adagoló elrendezése": "Layout of two meters",
    "Bal / jobb félszélesség": "Left / right half width",
    "Első / hátsó sor (teljes szélesség)": "Front / rear row (full width)",
    "Első/hátsó soros gépnél mindkét adagoló a teljes szélességet veti: a terület mindig a teljes szélességgel "
    "számolódik, és csak 1 szakasz lehet.":
        "On a front/rear row machine both meters seed the full width: the area is always counted with the full "
        "width, and there can be only 1 section.",
    "1. (bal) szakasz szélessége": "Width of section 1 (left)",
    "1. szakasz": "Section 1",
    "2 szakasznál. A 2. szakasz = munkaszélesség − 1. szakasz.":
        "With 2 sections. Section 2 = working width − section 1.",

    # --- adagolás
    "1. adagoló előírt mennyiség": "Meter 1 target rate",
    "2. adagoló előírt mennyiség": "Meter 2 target rate",
    "Előírt 1": "Target 1",
    "Előírt 2": "Target 2",
    "1. adagoló kg / adagolófordulat (leforgatásból)": "Meter 1 kg / meter revolution (from calibration)",
    "2. adagoló kg / adagolófordulat (leforgatásból)": "Meter 2 kg / meter revolution (from calibration)",
    "Kg/ford. 1": "Kg/rev 1",
    "Kg/ford. 2": "Kg/rev 2",
    "A leforgatás eredménye. Elektromos hajtásnál ebből számolja a szükséges fordulatot, talajhajtásnál a "
    "kijuttatott mennyiséget.":
        "The result of the calibration. With electric drive the required speed is calculated from it, with ground "
        "drive the applied amount.",
    "Léptetés (+/− gomb)": "Step (+/− key)",
    "Léptetés +/-": "Step +/-",
    "Eltérés riasztás (elektromos hajtás)": "Deviation alarm (electric drive)",
    "Eltérés riasztás": "Deviation alarm",
    "Leforgatás: adagoló-fordulat 1/10 ha-ra": "Calibration: meter revolutions per 1/10 ha",
    "Ford. 1/10 ha": "Revs 1/10 ha",
    "Gépállandó: ennyi adagolófordulat felel meg 1/10 hektárnak (Accord: 85). Ebből számolódik a leforgatás "
    "1/10, 1/20 és 1/50 ha-os célja, és egymotoros elektromos hajtásnál a motor fordulata.":
        "Machine constant: this many meter revolutions correspond to 1/10 hectare (Accord: 85). The 1/10, 1/20 "
        "and 1/50 ha calibration targets and, with a single electric motor, the motor speed are calculated from it.",
    "Leforgatás megáll a célfordulatnál": "Calibration stops at the target turns",
    "Leforg. megáll": "Calib. autostop",
    "Elektromos hajtásnál a motor a célfordulatnál (85 / 42,5 / 17) magától megáll, akkor is, ha a gombot még "
    "nyomod. 'Nem': amíg nyomod, forog.":
        "With electric drive the motor stops by itself at the target turns (85 / 42.5 / 17), even if you still "
        "hold the button. 'No': it turns as long as you hold it.",
    "Automatikus feltöltés induláskor (sarkokban)": "Automatic pre-fill when starting (headlands)",
    "Auto feltöltés": "Auto pre-fill",
    "Csak elektromos hajtásnál. Ha álló gépnél leengeded a gépet (munkakapcsoló) vagy elindítod a vetést, az "
    "adagolók a 'feltöltési sebességhez' tartozó fordulattal előre feltöltik a csöveket, majd az indulás után még "
    "az utánfutási ideig így forognak.":
        "Electric drive only. If you lower the machine (work switch) or start seeding while standing, the meters "
        "pre-fill the tubes at the speed belonging to the 'pre-fill speed', and keep turning like this for the "
        "run-on time after moving off.",
    "Feltöltési (elméleti) sebesség": "Pre-fill (theoretical) speed",
    "Feltöltési seb.": "Pre-fill speed",
    "Feltöltési idő (álló gép)": "Pre-fill time (standing)",
    "Feltöltési idő": "Pre-fill time",
    "Utánfutás indulás után": "Run-on after moving off",
    "Utánfutás": "Run-on",

    # --- hajtás
    "Adagolók hajtása": "Meter drive",
    "Talajhajtás + elektromágneses kuplung": "Ground drive + electromagnetic clutch",
    "Elektromos – PWM motorvezérlő": "Electric – PWM motor driver",
    "Elektromos – Keya CAN-motor": "Electric – Keya CAN motor",
    "Talajhajtás: a talajkerék hajtja az adagolókat, a vezérlő a kuplungokat kapcsolja. Elektromos – PWM: "
    "motorvezérlő (Cytron, Pololu, IBT-2 …) a panel PWM kimenetein, enkóderrel. Elektromos – Keya: saját "
    "fordulatszabályzású CAN-motor az ISOBUS-szal közös buszon (beállítás: Keya CAN-motor oldal).":
        "Ground drive: the land wheel drives the meters, the controller switches the clutches. Electric – PWM: "
        "motor driver (Cytron, Pololu, IBT-2 …) on the PWM outputs of the board, with encoder. Electric – Keya: "
        "CAN motor with its own speed control on the bus shared with ISOBUS (setup: Keya CAN motor page).",
    "Motorok (elektromos hajtás)": "Motors (electric drive)",
    "Motorok": "Motors",
    "Adagolónként saját motor": "One motor per meter",
    "Egy motor hajtja mindkét adagolót (kuplungokkal)": "One motor drives both meters (with clutches)",
    "Egy motornál a motor a talajkereket helyettesíti: a haladással arányosan forog (fordulat 1/10 ha-ra "
    "alapján), a kg/ha-t adagolónként a skála adja, a kuplungok adagolónként kapcsolnak (mint talajhajtásnál). Az "
    "1. motor kimenetét használja, a fordulatot az 1. adagoló enkódere (IN3) méri.":
        "With one motor the motor replaces the land wheel: it turns in proportion to travel (based on revolutions "
        "per 1/10 ha), the kg/ha of each meter is set by its scale, and the clutches switch per meter (as with "
        "ground drive). It uses the output of motor 1; the speed is measured by the encoder of meter 1 (IN3).",
    "PWM motorvezérlő bekötése": "PWM motor driver wiring",
    "Motorvezérlő": "Motor driver",
    "Csak PWM (egy irány)": "PWM only (one direction)",
    "PWM + DIR (Cytron, Pololu)": "PWM + DIR (Cytron, Pololu)",
    "PWM + PWM (IBT-2)": "PWM + PWM (IBT-2)",
    "Csak PWM: GPIO47 / GPIO48 a PWM, a motor csak előre forog. PWM + DIR: GPIO47 / 48 a PWM, GPIO21 / 45 az "
    "irány (DIR). PWM + PWM (IBT-2): előre GPIO47 / 48 (RPWM), hátra GPIO21 / 45 (LPWM), R_EN és L_EN 5 V-on. Az "
    "1. motor 47 + 21, a 2. motor 48 + 45. A visszafordításhoz (beszorulás) irányváltós bekötés kell. Csak "
    "'Elektromos – PWM motorvezérlő' hajtásnál számít.":
        "PWM only: GPIO47 / GPIO48 is the PWM, the motor turns forward only. PWM + DIR: GPIO47 / 48 is the PWM, "
        "GPIO21 / 45 the direction (DIR). PWM + PWM (IBT-2): forward GPIO47 / 48 (RPWM), reverse GPIO21 / 45 "
        "(LPWM), R_EN and L_EN at 5 V. Motor 1 is 47 + 21, motor 2 is 48 + 45. Reversing (jam) needs a "
        "reversible wiring. Only relevant with the 'Electric – PWM motor driver' drive.",
    "Kuplung típusa": "Clutch type",
    "Kuplung": "Clutch",
    "Áram alatt hajt": "Drives when powered",
    "Áram alatt old": "Releases when powered",
    "Kuplung kiemeléskor / megálláskor (talajhajtás)": "Clutch when raised / stopped (ground drive)",
    "Kuplung kiemel.": "Clutch raised",
    "Old (kiemeléskor lekapcsol)": "Release (switches off when raised)",
    "Nem old (csak szakasz / gomb)": "Keep (section / key only)",
    "Talajhajtásnál kiemelt vagy álló gépnél az adagoló úgysem forog, ezért a kuplungot alapból csak a "
    "szakaszolás és az adagológombok kapcsolják. 'Old': a régi működés, kiemeléskor is lekapcsol.":
        "With ground drive the meter does not turn anyway when the machine is raised or standing, so by default "
        "the clutch is switched only by the sections and the meter keys. 'Release': the old behaviour, it also "
        "switches off when raised.",
    "Adagolótengely-jeladó impulzus / fordulat (talajhajtás)": "Meter shaft sensor pulses / revolution (ground drive)",
    "Jeladó imp/ford": "Sensor imp/rev",
    "Adagoló nem forog riasztás késleltetése": "Meter not turning alarm delay",
    "Nem forog késl.": "Stopped delay",
    "Ha a vetés feltételei teljesülnek (vetés BE, gép lent, halad, adagoló bekapcsolva), és ennyi ideig nem jön "
    "impulzus az adagolótól, riasztás.":
        "Alarm if the seeding conditions are met (seeding ON, machine down, moving, meter on) and no pulse comes "
        "from the meter for this long.",
    "Enkóder impulzus / adagolófordulat (motor)": "Encoder pulses / meter revolution (motor)",
    "Enkóder imp/ford": "Encoder imp/rev",
    "Adagoló fordulat 100% PWM-nél": "Meter speed at 100% PWM",
    "Ford. 100% PWM": "Rpm at 100% PWM",
    "Az előrecsatoláshoz; a szabályzó ebből indul, utána az enkóder alapján korrigál.":
        "For the feed-forward; the controller starts from this and then corrects using the encoder.",
    "PWM minimum (forgás közben)": "PWM minimum (while turning)",
    "PWM minimum": "PWM minimum",
    "PWM maximum": "PWM maximum",
    "Felfutás (0 → 100%)": "Ramp up (0 → 100%)",
    "Felfutás": "Ramp up",
    "Lefutás (100% → 0)": "Ramp down (100% → 0)",
    "Lefutás": "Ramp down",
    "Szabályzási állandó (1 lassú – 10 gyors)": "Control gain (1 slow – 10 fast)",
    "Szab. állandó": "Control gain",
    "PWM frekvencia": "PWM frequency",
    "Cytron / Pololu / IBT-2: 16000–20000 Hz csendes (nem sípol). Alacsonyabb frekvencián a motor jobban indul "
    "kis PWM-nél, de hallhatóan sípol.":
        "Cytron / Pololu / IBT-2: 16000–20000 Hz is quiet (no whine). At lower frequencies the motor starts better "
        "at low PWM, but whines audibly.",
    "Forgásirány megfordítása": "Reverse rotation direction",
    "Irány fordítva": "Dir. reversed",
    "Ha a motor 'előre' parancsra visszafelé forog (irányváltós bekötésnél).":
        "If the motor turns backwards on a 'forward' command (with reversible wiring).",

    # --- beszorulás
    "Beszorulásnál visszafordítás": "Reverse when jammed",
    "Visszafordítás": "Reverse",
    "Ha az adagoló beszorul (hajtott motor, de nem jön enkóderjel), a motor megáll, a beállított szöggel "
    "visszafordul, majd újra előre indul. Csak irányváltós bekötésnél (PWM + DIR vagy IBT-2). 'Nem' (vagy "
    "egyirányú bekötés): beszorulásnál megáll és riaszt.":
        "If the meter jams (motor driven but no encoder signal), the motor stops, reverses by the set angle and "
        "then starts forward again. Only with reversible wiring (PWM + DIR or IBT-2). 'No' (or one-way wiring): "
        "it stops and raises an alarm when jammed.",
    "Visszafordítás mértéke": "Reverse angle",
    "Vissza mérték": "Reverse angle",
    "Adagolótengely-fok, az enkóder impulzusaiból számolva.": "Meter shaft degrees, counted from the encoder pulses.",
    "Visszafordítási próbák száma": "Number of reverse attempts",
    "Vissza próbák": "Reverse tries",
    "Ennyi sikertelen próba után a motor áll és riaszt. 5 s rendben forgás után nullázódik.":
        "After this many failed attempts the motor stops and raises an alarm. Resets after turning properly for 5 s.",
    "Beszorulás felismerési ideje": "Jam detection time",
    "Felismerés": "Detection",
    "Ennyi ideig nem jön enkóderjel elég nagy PWM mellett (vagy a PWM a maximumon, és a fordulat a cél negyede "
    "alatt) → beszorulás.":
        "No encoder signal for this long at a high enough PWM (or PWM at maximum and the speed below a quarter of "
        "the target) → jam.",

    # --- Keya
    "Keya: 1. motor CAN azonosító (node ID)": "Keya: motor 1 CAN identifier (node ID)",
    "Keya: 2. motor CAN azonosító (node ID)": "Keya: motor 2 CAN identifier (node ID)",
    "1. motor ID": "Motor 1 ID",
    "2. motor ID": "Motor 2 ID",
    "A motorban beállított node ID (gyárilag 1). Két motornál a 2. motort át kell állítani (pl. 2).":
        "The node ID set in the motor (factory: 1). With two motors, motor 2 must be changed (e.g. to 2).",
    "Keya: a fordulat/s mire vonatkozik": "Keya: what the rev/s refers to",
    "Ford. egység": "Speed unit",
    "Hajtómű kimenete (adagoló)": "Gearbox output (meter)",
    "Motortengely (× áttétel)": "Motor shaft (× gear ratio)",
    "A gyári leírás nem mondja meg. Próbával dönthető el: 1 ford/s parancsra a kimenő tengely másodpercenként "
    "1-et fordul (→ kimenet), vagy 1/áttételnyit (→ motortengely). KY40…-PX40-49: áttétel 49.":
        "The manufacturer's manual does not say. Decide by testing: on a 1 rev/s command the output shaft turns "
        "1 per second (→ output) or 1/gear ratio (→ motor shaft). KY40…-PX40-49: gear ratio 49.",
    "Keya: hajtómű áttétel": "Keya: gear ratio",
    "Áttétel": "Gear ratio",
    "Keya: szívverés-időkorlát a motorban": "Keya: heartbeat timeout in the motor",
    "Szívverés": "Heartbeat",
    "Induláskor a vezérlő beírja a motorba (33-as paraméter): ha ennyi ideig nem jön szívverés, a motor "
    "magától megáll. 0 = nem írja be.":
        "Written into the motor at start-up (parameter 33): if no heartbeat comes for this long, the motor stops "
        "by itself. 0 = not written.",
    "Indulási PWM (holtsáv)": "Start PWM (dead band)",
    "Indulási PWM": "Start PWM",
    "Ennél kisebb PWM-nél a motor nem forog. Az önhangolás méri és menti; a terhelési mutató és az "
    "előrecsatolás pontosításához.":
        "Below this PWM the motor does not turn. Measured and saved by auto-tune; it refines the load indicator "
        "and the feed-forward.",
    "Motoros leforgatás fordulata": "Motor calibration speed",
    "Leforg. ford.": "Calib. speed",
    "Elektromos hajtásnál ennyivel forgat a motoros leforgatás (adagolófordulat / perc). 0 = automatikus (a 100% "
    "PWM-hez tartozó fordulat fele, legfeljebb 40). A célfordulat előtti utolsó fordulaton lassít, de nem a motor "
    "biztos forgási határa (1,5 × PWM minimum) alá, és ha a motor megakad, visszagyorsít.":
        "With electric drive the motor calibration turns at this speed (meter revolutions / minute). 0 = automatic "
        "(half of the speed at 100% PWM, at most 40). It slows down on the last revolution before the target, "
        "but not below the safe running limit of the motor (1.5 × PWM minimum), and speeds up again if the motor "
        "stalls.",

    # --- turbina
    "Turbina impulzus / fordulat": "Fan pulses / revolution",
    "Imp/fordulat": "Imp/revolution",
    "Riasztás e fordulat alatt": "Alarm below this speed",
    "Min. fordulat": "Min. speed",
    "Csak akkor riaszt, ha a gép dolgozik: munkakapcsolóval lent van és halad; munkakapcsoló nélkül ha halad és "
    "a vetés BE.":
        "Alarms only while the machine works: down (work switch) and moving; without a work switch when moving "
        "and seeding is ON.",
    "Riasztás e fordulat felett (0 = nincs)": "Alarm above this speed (0 = none)",
    "Max. fordulat": "Max. speed",
    "Riasztás késleltetése": "Alarm delay",
    "Késleltetés": "Delay",

    # --- sebesség
    "Sebesség forrása": "Speed source",
    "ISOBUS (GPS/radar/traktor)": "ISOBUS (GPS/radar/tractor)",
    "ISOBUS, kiesésnél kerék": "ISOBUS, wheel as fallback",
    "AgOpenGPS (GPS)": "AgOpenGPS (GPS)",
    "AgOpenGPS, kiesésnél kerék": "AgOpenGPS, wheel as fallback",
    "AgOpenGPS: a sebességet az AgIO-tól kapja Ethernet/UDP-n (PGN 254), ehhez az AgOpenGPS kapcsolatot be kell "
    "kapcsolni.":
        "AgOpenGPS: the speed comes from AgIO over Ethernet/UDP (PGN 254); the AgOpenGPS connection must be "
        "enabled for this.",
    "ISOBUS sebességüzenet": "ISOBUS speed message",
    "ISOBUS üzenet": "ISOBUS message",
    "Földsebesség (radar/GPS)": "Ground speed (radar/GPS)",
    "Traktor kerék": "Tractor wheel",
    "Gép által választott": "Machine selected",
    "NMEA GPS (SOG)": "NMEA GPS (SOG)",
    "Automatikus sorrend: gép által választott > föld (radar/GPS) > NMEA GPS > traktor kerék. Ha a terminál "
    "megosztja a GPS sebességét, az 'NMEA GPS' vagy 'Földsebesség' jön.":
        "Automatic order: machine selected > ground (radar/GPS) > NMEA GPS > tractor wheel. If the terminal "
        "shares its GPS speed, it arrives as 'NMEA GPS' or 'Ground speed'.",
    "Kerékjeladó impulzus / 100 m": "Wheel sensor pulses / 100 m",
    "Imp/100 m": "Imp/100 m",
    "Szimulált sebesség": "Simulated speed",
    "Szimulált seb.": "Simulated speed",
    "Haladás küszöb (ez alatt áll a gép)": "Moving threshold (standing below it)",
    "Haladás küszöb": "Moving threshold",
    "Kerék – GPS sebességeltérés riasztás (0 = nincs)": "Wheel – GPS speed difference alarm (0 = none)",
    "A kerékjeladó és a GPS (AgOpenGPS vagy ISOBUS) sebességének eltérése (csúszás). Csak haladás közben, mindkét "
    "jel megléte esetén figyel.":
        "Difference between the wheel sensor and the GPS (AgOpenGPS or ISOBUS) speed (slip). Monitored only while "
        "moving and when both signals are present.",
    "Eltérés riasztás késleltetése": "Deviation alarm delay",
    "Eltérés késl.": "Deviation delay",
    "Sebességjel időtúllépés (ISOBUS)": "Speed signal timeout (ISOBUS)",
    "Jel időtúllépés": "Signal timeout",

    # --- kapcsolók
    "Munkakapcsoló (gép lent)": "Work switch (machine down)",
    "Munkakapcsoló": "Work switch",
    "Van – NO (lent zár)": "Yes – NO (closes when down)",
    "Van – NC (lent bont)": "Yes – NC (opens when down)",
    "Ha van, a 'gép lent' állapot a vetés (adagolók, terület) feltétele.":
        "If present, 'machine down' is a condition for seeding (meters, area).",
    "Munkakapcsoló az automata szakaszolásnál is feltétel": "Work switch also required in automatic section control",
    "Munkakapcs. → TC": "Work sw. → TC",
    "Igen: TC-SEC automata szakaszolásnál is csak lent vet (a TC-nek kiemelt gépnél 'nem dolgozik' jelentést "
    "küldünk). Nem: automatában csak a TC dönt.":
        "Yes: with TC-SEC automatic section control it also seeds only when down (a raised machine is reported to "
        "the TC as 'not working'). No: in automatic mode only the TC decides.",
    "1. tartály leürülésgátló kapcsoló": "Tank 1 empty sensor switch",
    "2. tartály leürülésgátló kapcsoló": "Tank 2 empty sensor switch",
    "1. tartály kapcs.": "Tank 1 switch",
    "2. tartály kapcs.": "Tank 2 switch",
    "NO (záró)": "NO (closing)",
    "NC (bontó)": "NC (opening)",
    "NO: üres tartálynál zár. NC: üres tartálynál bont.": "NO: closes when the tank is empty. NC: opens when the tank is empty.",
    "Leürülés jelzés szűrése": "Empty signal filter",
    "Tartály szűrés": "Tank filter",
    "Leforgató nyomógomb a gépen (IN8)": "Calibration push button on the machine (IN8)",
    "Leforgató gomb": "Calib. button",
    "Elektromos hajtásnál amíg nyomod, a kiválasztott adagoló forog (leforgatás). Talajhajtásnál 2 s nyomás "
    "nullázza a leforgatási számlálót. NO gomb, GND felé zár.":
        "With electric drive the selected meter turns while you hold it (calibration). With ground drive a 2 s "
        "press resets the calibration counter. NO button, closes to GND.",
    "Kimenetek fordított szintje (relémodul)": "Inverted output level (relay module)",
    "Kimenet fordítva": "Output inverted",
    "Igen: alacsony szint kapcsolja be a relét (kuplung, lámpa, szelep, hűtő).":
        "Yes: a low level switches the relay on (clutch, lamp, valve, cooler).",

    # --- kiegészítők
    "Munkalámpák (2 db)": "Work lights (2 pcs)",
    "Munkalámpák": "Work lights",
    "1. munkalámpa kimenete": "Work light 1 output",
    "2. munkalámpa kimenete": "Work light 2 output",
    "Lámpa 1 kimenet": "Lamp 1 output",
    "Lámpa 2 kimenet": "Lamp 2 output",
    "Relé 1 (kuplung 1)": "Relay 1 (clutch 1)",
    "Relé 2 (kuplung 2)": "Relay 2 (clutch 2)",
    "Relé 3 (szelep)": "Relay 3 (valve)",
    "Relé 4": "Relay 4",
    "Relé 5": "Relay 5",
    "Relé 6 (hűtő)": "Relay 6 (cooler)",
    "Relé 7 (visszafúvás)": "Relay 7 (purge)",
    "Relé 8 (szabad)": "Relay 8 (free)",
    "Melyik relé kapcsolja az 1. munkalámpát (alap: relé 4). Ha más funkció reléjét választod, mindkettő "
    "kapcsolja (VAGY kapcsolat) – csak szabad relét válassz.":
        "Which relay switches work light 1 (default: relay 4). If you choose the relay of another function, both "
        "switch it (OR connection) – choose a free relay only.",
    "Melyik relé kapcsolja a 2. munkalámpát (alap: relé 5).": "Which relay switches work light 2 (default: relay 5).",
    "Munkalámpa villan leforgatásnál": "Work light flashes during calibration",
    "Lámpa leforgatás": "Lamp calibration",
    "Minden megszámolt fordulatnál röviden (0,15 s) felvillan; a célfordulatnál 5 s-ig gyorsan villog, utána a "
    "mentésig folyamatosan világít (a gép mögött is látszik). Csak ha a munkalámpák engedélyezve vannak.":
        "Flashes briefly (0.15 s) on every counted revolution; at the target it flashes fast for 5 s, then stays "
        "on until saving (visible from behind the machine too). Only if the work lights are enabled.",
    "Nyitás / nyomjelző váltószelep": "Opening / marker change-over valve",
    "Nyitás/nyomjelző": "Open/marker",
    "Alapban a hidraulikakör a gépet nyitja/csukja; a szelep bekapcsolva a nyomjelzőre tereli.":
        "Normally the hydraulic circuit opens/closes the machine; with the valve on it is diverted to the marker.",
    "Nyomásmérés (lenyomatás, ADS1115)": "Pressure measurement (downforce, ADS1115)",
    "Nyomásmérés": "Pressure",
    "Olajhőmérséklet + hűtőventilátor (2× DS18B20)": "Oil temperature + cooling fan (2× DS18B20)",
    "Olajhőmérséklet": "Oil temperature",
    "Leforgatási mérleg (HX711)": "Calibration scale (HX711)",
    "Tartálymérleg (NAU7802, I2C)": "Tank scale (NAU7802, I2C)",
    "Az egész géptartály tömege mérlegcellákkal, NAU7802 erősítővel az I2C buszon (0x2A). Csak tájékoztató: a "
    "főképernyőn, a weben és a külső kijelzőn látszik, nem riaszt (a leürülést a tartályszenzorok jelzik).":
        "The mass of the whole machine tank with load cells and a NAU7802 amplifier on the I2C bus (0x2A). For "
        "information only: shown on the main screen, the web and the external display, no alarm (empty tanks are "
        "signalled by the tank sensors).",

    # --- nyomás
    "Szenzor méréshatár": "Sensor range",
    "Méréshatár": "Range",
    "Szenzor kimenőjele": "Sensor output signal",
    "Kimenőjel": "Output signal",
    "0–5 V": "0–5 V",
    "0,5–4,5 V": "0.5–4.5 V",
    "0,5–5 V": "0.5–5 V",
    "0–4,5 V": "0–4.5 V",
    "Kalibrációs szorzó": "Calibration factor",
    "Kalibr. szorzó": "Cal. factor",
    "Az 'Ismert nyomás' kalibrálás állítja be (1,000 = gyári jelleggörbe).":
        "Set by the 'Known pressure' calibration (1.000 = factory characteristic).",
    "Nullpont-eltolás": "Zero offset",
    "Nullpont": "Zero",
    "ADS1115 csatorna": "ADS1115 channel",
    "ADS csatorna": "ADS channel",
    "Bemeneti feszültségosztó (V szenzor / V ADS)": "Input voltage divider (V sensor / V ADS)",
    "Ha az ADS1115 bemenete előtt osztó van (pl. 3,3 V-os táp esetén), add meg az arányát.":
        "If there is a divider before the ADS1115 input (e.g. with a 3.3 V supply), enter its ratio.",

    # --- hűtés
    "Hűtőventilátor bekapcsol": "Cooling fan switches on",
    "Hűtőventilátor kikapcsol": "Cooling fan switches off",
    "Bekapcsol": "Switch on",
    "Kikapcsol": "Switch off",
    "Szabályozó hőmérő": "Control sensor",
    "A melegebb": "The warmer one",
    "Túlmelegedés riasztás (0 = nincs)": "Overheat alarm (0 = none)",
    "Riasztás felett": "Alarm above",
    "Hűtőventilátor visszafúvás (forgásirány-váltás, relé 7)": "Cooling fan purge (reversing, relay 7)",
    "Visszafúvás": "Purge",
    "A hűtő kifúvása: a ventilátor leáll, a várakozás után az irányváltó relé (motor polaritás / hidraulika "
    "irányváltó) bekapcsol és a ventilátor visszafelé fúj, majd újra várakozás után vissza.":
        "Blowing out the cooler: the fan stops, after the pause the reversing relay (motor polarity / hydraulic "
        "reverser) switches on and the fan blows backwards, then after another pause back again.",
    "Visszafúvás gyakorisága (0 = csak kézi)": "Purge interval (0 = manual only)",
    "Gyakoriság": "Interval",
    "Visszafúvás időtartama": "Purge duration",
    "Időtartam": "Duration",
    "Leállási idő irányváltás előtt / után": "Stop time before / after reversing",
    "Leállási idő": "Stop time",
    "Ennyi ideig áll a ventilátor, mielőtt irányt vált (motor / hidraulika kímélése).":
        "The fan stands for this long before reversing (to protect the motor / hydraulics).",
    "A két DS18B20 hőmérő felcserélése": "Swap the two DS18B20 sensors",
    "A hőmérőket a firmware a ROM-azonosítójuk sorrendjében számozza. Ha az olajtartály és a hűtő kimenet értéke "
    "fordítva jelenik meg, kapcsold be.":
        "The firmware numbers the sensors in the order of their ROM IDs. If the oil tank and cooler outlet values "
        "appear swapped, turn this on.",

    # --- mérlegek
    "Mérlegcella méréshatára": "Load cell range",
    "Mérleg kalibrációs tényező (beütés / kg)": "Scale calibration factor (counts / kg)",
    "Tényező": "Factor",
    "A 'Kalibrálás ismert súllyal' állítja be.": "Set by 'Calibration with known mass'.",
    "Mérleg nullpont (tára, nyers)": "Scale zero (tare, raw)",
    "Tartálymérleg tényező (beütés / kg)": "Tank scale factor (counts / kg)",
    "A 'Kalibrálás ismert súllyal' állítja be (VT: Tartálymérleg oldal, MENTÉS gomb; web: Kalibrálás).":
        "Set by 'Calibration with known mass' (VT: Tank scale page, SAVE key; web: Calibration).",
    "Tartálymérleg nullpont (tára, nyers)": "Tank scale zero (tare, raw)",

    # --- szakaszolás, TC, geometria
    "Automata szakaszolás forrása": "Automatic section control source",
    "Szakaszolás forr.": "Section source",
    "Nincs (csak kézi)": "None (manual only)",
    "ISOBUS Task Controller": "ISOBUS Task Controller",
    "Az 'AUTO' gomb ezt a forrást kapcsolja be. A kézi adagológombok mindig érvényesek: kikapcsolt adagolót az "
    "automata sem kapcsol be.":
        "The 'AUTO' key switches this source on. The manual meter keys always apply: a meter switched off is not "
        "switched on by the automatic mode either.",
    "Task Controller kliens": "Task Controller client",
    "TC kliens": "TC client",
    "Automatikus szakaszvezérlés (TC-SEC)": "Automatic section control (TC-SEC)",
    "TC-SEC": "TC-SEC",
    "Kijuttatási térkép (TC-GEO, kg/ha az adagolóknak)": "Prescription map (TC-GEO, kg/ha for the meters)",
    "TC-GEO": "TC-GEO",
    "Csatlakozás": "Hitch",
    "Kormányzott vonórúd": "Steered drawbar",
    "Vonórúd (vonószem)": "Drawbar (eye)",
    "Gömbfej (K80)": "Ball (K80)",
    "A: vonópont → csuklópont (kormányzott vonórúd)": "A: hitch point → pivot (steered drawbar)",
    "A vonópont-csukló": "A hitch-pivot",
    "B: csuklópont → csoroszlyák (függesztett: vonópont → csoroszlyák)":
        "B: pivot → coulters (mounted: hitch point → coulters)",
    "B csukló-csorosz.": "B pivot-coulter",
    "C: csuklópont → kerékagy (fordulópont)": "C: pivot → wheel hub (turning point)",
    "C csukló-tengely": "C pivot-axle",
    "D: oldalirányú eltolás (+ jobbra)": "D: lateral offset (+ right)",
    "D oldaleltolás": "D lateral offset",
    "Tehetetlenség BE (csak ISOBUS TC)": "Delay ON (ISOBUS TC only)",
    "Tehetetl. BE (TC)": "Delay ON (TC)",
    "Csak az ISOBUS Task Controllernek szól (előre kapcsolás). AgOpenGPS-nél az előretekintést az AgOpenGPS "
    "szakaszbeállításainál kell megadni.":
        "Only for the ISOBUS Task Controller (look-ahead switching). With AgOpenGPS set the look-ahead in the "
        "AgOpenGPS section settings.",
    "Tehetetlenség KI (csak ISOBUS TC)": "Delay OFF (ISOBUS TC only)",
    "Tehetetl. KI (TC)": "Delay OFF (TC)",

    # --- AgOpenGPS
    "AgOpenGPS kapcsolat (Ethernet, UDP 8888 / 9999)": "AgOpenGPS connection (Ethernet, UDP 8888 / 9999)",
    "Csak Ethernetes panelen (Waveshare ESP32-S3-ETH). A vezérlő gépmodulként jelenik meg az AgIO-ban: "
    "sebességet (PGN 254) és szakaszállapotot (PGN 239) fogad, festést / munkakapcsolót (PGN 234) küld. Az "
    "autokormány-modul kommunikációjához nem nyúl.":
        "Only on a board with Ethernet (Waveshare ESP32-S3-ETH). The controller appears in AgIO as a machine "
        "module: it receives speed (PGN 254) and section states (PGN 239) and sends painting / work switch "
        "(PGN 234). It does not touch the autosteer module communication.",
    "IP-cím": "IP address",
    "AgOpenGPS-hez fix IP kell, az AgIO alhálózatában (alap: 192.168.5.x).":
        "AgOpenGPS needs a static IP in the AgIO subnet (default: 192.168.5.x).",
    "Fix IP-cím (a 4. bájt maradjon szabad az AgIO hálózatán)": "Static IP address (the 4th byte must be free on the AgIO network)",
    "Az AgIO 'alhálózat beállítása' (PGN 201) az első három bájtot átírja.":
        "AgIO 'set subnet' (PGN 201) overwrites the first three bytes.",
    "Festés / munkakapcsoló küldése az AgOpenGPS-nek": "Send painting / work switch to AgOpenGPS",
    "Festés küldése": "Send painting",
    "Gép lent: 3 'BE' csomag (utána a kezelő az AgOpenGPS-ben kézzel leállíthatja), gép fent: 'KI' 500 "
    "ms-onként. Az AgOpenGPS a festést a szakaszaival együtt kezeli.":
        "Machine down: 3 'ON' packets (the operator can then stop it by hand in AgOpenGPS), machine up: 'OFF' "
        "every 500 ms. AgOpenGPS handles painting together with its sections.",
    "Festés módja": "Painting mode",
    "Automata / zöld": "Automatic / green",
    "Automata: az AgOpenGPS automata szakaszként kezeli (zöld). Kézi: fix kézi BE/KI a vetőgép szakaszai "
    "szerint (sárga). Ha a szakaszolás forrása AgOpenGPS, mindig automata.":
        "Automatic: AgOpenGPS treats it as an automatic section (green). Manual: fixed manual ON/OFF following the "
        "drill sections (yellow). If the section source is AgOpenGPS, always automatic.",

    # --- szimuláció
    "Bemenetek szimulációja (turbina, adagolók, munkakapcsoló)": "Input simulation (fan, meters, work switch)",
    "Bemenetek szim.": "Simulate inputs",
    "Próbapadi teszthez: a turbina, az adagolók és az enkóderek impulzusait a firmware állítja elő, a "
    "munkakapcsoló 'lent' állapotú.":
        "For bench tests: the firmware generates the fan, meter and encoder pulses, and the work switch is 'down'.",
    "Szimulált turbinafordulat": "Simulated fan speed",
    "Szim. turbina": "Simulated fan",
    "Kerékimpulzus szimuláció a szimulált sebességből": "Wheel pulse simulation from the simulated speed",
    "Kerék szimuláció": "Simulate wheel",

    # --- rendszer
    "Wi-Fi jelszó (8–32 karakter)": "Wi-Fi password (8–32 characters)",
    "WiFi szerviz mód: kikapcsol tétlenség után": "WiFi service mode: switches off when idle",
    "A WiFi alapból KI van kapcsolva; bekapcsolás a VT menüjéből (WiFi), a külső kijelzőről vagy a leforgató "
    "gomb (IN8) bekapcsoláskori 3 s-os nyomva tartásával. Ennyi perc tétlenség után magától lekapcsol (kliens "
    "csatlakozása vagy OTA alatt nem). Aktív munkakapcsolónál nem kapcsolható be. Az Etherneten át a web mindig "
    "elérhető.":
        "WiFi is OFF by default; switch it on from the VT menu (WiFi), from the external display, or by holding "
        "the calibration button (IN8) for 3 s at power-up. It switches off by itself after this many idle minutes "
        "(not while a client is connected or during OTA). It cannot be switched on while the work switch is "
        "active. Over Ethernet the web is always available.",
    "ECU példány (több gép egy buszon)": "ECU instance (several machines on one bus)",
    "ISOBUS indulás késleltetése (terminál lassabban indul)": "ISOBUS start delay (terminal boots slower)",
    "Ennyi másodperccel később jelentkezik be a CAN buszra. Ha a terminál (pl. Müller) a később induló gépet nem "
    "találja, állíts be 10–20 s-ot.":
        "Joins the CAN bus this many seconds later. If the terminal (e.g. Müller) does not find a machine that "
        "starts later, set 10–20 s.",
    "Újracsatlakozás, ha nincs terminál (0 = ki)": "Reconnect if there is no terminal (0 = off)",
    "Ha ennyi ideig nincs VT kapcsolat, a vezérlő újra bejelentkezik (címigénylés), és a VT/TC kapcsolatot "
    "újrakezdi.":
        "If there is no VT connection for this long, the controller joins again (address claim) and restarts the "
        "VT/TC connection.",
    "Nyugtázott, fennálló riasztás újra (0 = soha)": "Repeat acknowledged, active alarm (0 = never)",
    "Nyelv / Language": "Language / Nyelv",
    "Automatikus (a terminál nyelve)": "Automatic (terminal language)",
    "Magyar": "Magyar",
    "English": "English",
    "Русский": "Русский",
    "Automatikus: ha a terminál (VT) nyelve magyar, orosz vagy angol, azon a nyelven jelenik meg a felület "
    "a terminálon, a weben és a Windows-programban; minden más nyelvnél – vagy ha a terminál nem küld "
    "nyelvet – angol. Terminál nélkül marad az eddigi nyelv. Magyar / English / Русский: mindig az, a "
    "terminál nyelvétől függetlenül.":
        "Automatic: Hungarian, Russian or English if the terminal (VT) is set to that language; with any other "
        "language – or if the terminal sends no language – English on the terminal, the web and the Windows "
        "program. Without a terminal the current language stays. Magyar / English / Русский: always that, "
        "whatever the terminal language.",
}
