# Angol fordítás – webes felület (web/index.html): a HTML statikus szövegei (szövegcsomópontonként, a köztük
# lévő <b>, <code> … elemek a mondatot darabolják) és a JS-ben T('…') / TN('…') jelölt szövegek.
# {0}, {1} … helyőrzők: a fordításban is mind szerepeljen.

EN = {
    # --- fejléc, navigáció
    "Vetőgép vezérlő": "Seed drill controller",
    "Vetőgép": "Seed drill",
    "ISOBUS vezérlő": "ISOBUS controller",
    "VT": "VT",
    "TC": "TC",
    "AOG": "AOG",
    "Munka": "Work",
    "Beállítások": "Settings",
    "Keya": "Keya",
    "Motor": "Motor",
    "Panel": "Board",
    "WiFi": "WiFi",

    # --- munka fül
    "Nyugtázás": "Acknowledge",
    "Talajhajtás: a vetést a munkakapcsoló (gép lent) és a haladás indítja, a dózist a váltó adja – menet közben "
    "nem állítható.":
        "Ground drive: seeding is started by the work switch (machine down) and moving; the rate is set by the "
        "gearbox – it cannot be changed while driving.",
    "Automata szakaszolás": "Automatic section control",
    "AUTOMATA adagolás": "AUTOMATIC rate",
    "KÉZI (fordulat)": "MANUAL (speed)",
    "Munkahelyzet": "Working position",
    "TC térkép": "TC map",
    "SZIMULÁCIÓ": "SIMULATION",
    "(tájékoztató)": "(for information)",
    "(tájékoztató, a kijuttatott mennyiségből)": "(for information, from the applied amount)",
    "Tartály": "Tank",
    "+ Tankolás": "+ Refill",
    "Beállít": "Set",
    "Lámpa 1": "Lamp 1",
    "Lámpa 2": "Lamp 2",
    "Hidraulika: szétnyitás": "Hydraulics: unfold",
    "Lenyomatási nyomás": "Downforce pressure",
    "Nincs bekapcsolt kiegészítő (Beállítások → Kiegészítők).": "No accessory enabled (Settings → Accessories).",
    "kész": "ready",
    "hajt": "driving",
    "lekapcsolva": "switched off",
    "hiba": "fault",
    "áll": "stopped",
    "{0}. adagoló": "Meter {0}",
    "cél {0}": "target {0}",
    "beállított": "set",
    "kuplung hajt": "clutch driving",
    "kuplung old": "clutch released",
    "Engedélyezve": "Enabled",
    "{0}. tartály": "Tank {0}",
    "van mag": "seed present",
    "VT kapcsolódva": "VT connected",
    "VT nincs": "No VT",
    "TC kapcsolódva": "TC connected",
    "TC ki": "TC off",
    "TC nincs": "No TC",
    "AOG kapcsolódva": "AOG connected",
    "AOG nincs": "No AOG",
    "Csőfeltöltés… {0} s": "Pre-filling… {0} s",
    "START – indulhatsz! ({0} s)": "START – go ahead! ({0} s)",
    " – KÉZI adagolás": " – MANUAL rate",
    "VETÉS: BE": "SEEDING: ON",
    "VETÉS: KI": "SEEDING: OFF",
    "Automata szakaszolás ({0}): ": "Automatic sections ({0}): ",
    "várakozik…": "waiting…",
    "KÉZI": "MANUAL",
    "Feltöltés leállítása": "Stop pre-fill",
    "+ fordulat ": "+ speed ",
    "− fordulat ": "− speed ",
    "Kézi: {0}% fordulat": "Manual: {0}% speed",
    "Gép LENT": "Machine DOWN",
    "Gép FENT": "Machine UP",
    "Nincs munkakapcsoló": "No work switch",
    "Nincs TC": "No TC",
    "Nincs AgOpenGPS": "No AgOpenGPS",
    " (tartalék)": " (fallback)",
    "nincs jel": "no signal",
    "menet közben, szűrt": "moving, filtered",
    "még nem nyugodt": "not settled yet",
    "stabil": "stable",
    "Közös tartály": "Shared tank",
    "Lámpa {0}: {1}": "Lamp {0}: {1}",
    "Hidraulika: NYOMJELZŐ": "Hydraulics: MARKER",
    "nincs érzékelő": "no sensor",
    "Kézi mód": "Manual mode",
    "{0} – {1} s (leállítás)": "{0} – {1} s (stop)",
    " (következő {0} perc múlva)": " (next in {0} min)",
    "Ventilátor: {0}": "Fan: {0}",
    "Adj meg egy mennyiséget (kg)": "Enter an amount (kg)",

    # --- beállítások fül
    "A módosítás azonnal érvényes és 2 másodperc múlva tartósan mentődik. A kikapcsolt kiegészítők beállításai "
    "rejtve vannak. A Wi-Fi jelszó újraindítás után él.":
        "Changes apply immediately and are saved permanently after 2 seconds. Settings of disabled accessories "
        "are hidden. The Wi-Fi password takes effect after a restart.",
    "Betöltés…": "Loading…",
    "További (csak weben)": "More (web only)",
    "Csak az ISOBUS terminálos / Task Controlleres működésre vonatkozik":
        "Only applies to operation with an ISOBUS terminal / Task Controller",
    "Csak az AgOpenGPS kapcsolatra vonatkozik": "Only applies to the AgOpenGPS connection",
    "A beállítások nem tölthetők be.": "The settings cannot be loaded.",

    # --- kalibrálás: almenü
    "Táblázat": "Chart",
    # --- leforgatás
    "/ 85 fordulat": "/ 85 turns",
    "NYOMD – FORGAT": "HOLD – TURNS",
    "Új leforgatás (nullázás)": "New calibration (reset)",
    "Hang: KI": "Sound: OFF",
    "Hang: BE": "Sound: ON",
    "Leforgatási segéd (Accord térfogatos adagoló)": "Calibration assistant (Accord volumetric meter)",
    "Táblázati beállítás": "Chart setting",
    "85 (1/10 ha)": "85 (1/10 ha)",
    "42,5 (1/20 ha)": "42.5 (1/20 ha)",
    "17 (1/50 ha)": "17 (1/50 ha)",
    "Leforgatási skála (0 = táblázati)": "Calibration setting (0 = from chart)",
    "Várható tömeg": "Expected mass",
    "Mérlegelés és eredmény": "Weighing and result",
    "Ha nem fér egy vödörbe: engedd el a gombot (vagy állj meg a tekeréssel), mérd le, ürítsd, és folytasd. A "
    "részméréseket összeadja, a kg/fordulatot a ténylegesen megszámolt fordulatból számolja.":
        "If it does not fit into one bucket: release the button (or stop turning), weigh, empty and continue. The "
        "partial weighings are added up; kg/revolution is calculated from the turns actually counted.",
    "Részmérés": "Partial weighing",
    "+ Hozzáadás": "+ Add",
    "+ Mérlegről (": "+ From scale (",
    "kg)": "kg)",
    "Összesen": "Total",
    "Mért kijuttatás a próbaskálán": "Measured rate at the test setting",
    "Új skálaérték": "New setting",
    "Kg / adagolófordulat": "Kg / meter revolution",
    "Vetendő terület": "Area to seed",
    "Szükséges vetőmag": "Seed required",
    "Kg/fordulat mentése az adagolóhoz": "Save kg/revolution to the meter",
    "Átmásolás a másik adagolóra": "Copy to the other meter",
    "Átmásolva a másik adagolóra": "Copied to the other meter",
    "Mentett érték:": "Saved value:",
    "kg/ford. Az elektromos hajtás ebből számolja a motorfordulatot, talajhajtásnál a kijelzett kg/ha ebből jön.":
        "kg/rev. Electric drive calculates the motor speed from it; with ground drive the displayed kg/ha comes "
        "from it.",
    "/ {0} fordulat": "/ {0} turns",
    " · tekerd a nullpontig (első jel)": " · turn to the zero point (first pulse)",
    "Amíg nyomod, forog; elengedve megáll, a számláló megmarad. A célfordulatnál magától megáll.":
        "Turns while held; stops when released, the counter is kept. Stops by itself at the target.",
    "Amíg nyomod, forog (a célnál sem áll meg – Beállítások → Adagolás).":
        "Turns while held (does not stop at the target either – Settings → Rate).",
    " A gépre szerelt gomb ugyanígy működik.": " The button on the machine works the same way.",
    "Talajhajtás: tekerd kézzel; 1 imp/ford jeladónál előbb az első jelig (nullpont), utána számol. 42,5-nél a "
    "42. után a felet kézzel tedd rá.":
        "Ground drive: turn by hand; with a 1 imp/rev sensor first up to the first pulse (zero point), then it "
        "counts. For 42.5 add the half by hand after 42.",
    " A gépre szerelt gomb 2 s nyomásra nulláz.": " The button on the machine resets after a 2 s press.",
    "{0}. mérés": "Weighing {0}",
    "Minden részmérés törlése?": "Delete all partial weighings?",
    "Mind törlése": "Delete all",
    "{0} kg ({1} db)": "{0} kg ({1} pcs)",
    "{0}. adagoló adatai → {1}. adagoló (kg/ford. + előírt)": "Meter {0} data → meter {1} (kg/rev + target)",
    "Add meg a tömeget": "Enter the mass",

    # --- beállítási táblázat, gépprofil
    "Beállítási táblázat": "Setting chart",
    "· skála → kg/ha. Kiindulási érték: a leforgatás korrigál az adott vetőmagtételre. A kiemelt sor a kívánt "
    "mennyiséghez legközelebbi.":
        "· setting → kg/ha. Starting value: the calibration corrects it for the actual seed lot. The highlighted "
        "row is the closest to the target rate.",
    "Gépprofil (saját beállítási táblázat)": "Machine profile (own setting chart)",
    "Ha a géped más táblázat szerint megy, töltsd le a jelenlegit, írd át Excelben, és töltsd vissza. Formátum "
    "(CSV, pontosvessző):":
        "If your machine uses a different chart, download the current one, edit it in Excel and upload it again. "
        "Format (CSV, semicolon):",
    "növény;változat;beállítás;skála;kg/ha": "crop;variant;setup;scale;kg/ha",
    "– soronként egy táblázatpont, a skála és a kg/ha változatonként növekedjen. Egy növénynek legfeljebb 3 "
    "változata lehet (pl. normál / mikro hajtás, cserebetét, adagolókerék); a segéd a legfinomabbat választja, "
    "amelyikbe a kívánt mennyiség belefér. Legfeljebb 16 növény, változatonként 2–24 pont. A":
        "– one chart point per line; scale and kg/ha must increase within a variant. A crop can have at most 3 "
        "variants (e.g. normal / micro drive, insert, metering wheel); the assistant picks the finest one the "
        "target rate fits into. At most 16 crops, 2–24 points per variant. The",
    "# gép;név": "# machine;name",
    "és": "and",
    "# fordulat_10;85": "# turns_10;85",
    "sorok a profil nevét és a leforgatási fordulatot (1/10 ha) adják meg – feltöltéskor ez a fordulat "
    "beállításra kerül.":
        "lines give the profile name and the calibration turns (1/10 ha) – the turns are applied on upload.",
    "Letöltés (CSV)": "Download (CSV)",
    "Feltöltés…": "Upload…",
    "Beépített Accord táblázat": "Built-in Accord chart",
    "Skála": "Setting",
    "Gépprofil betöltve: {0} ({1} növény)": "Machine profile loaded: {0} ({1} crops)",
    "Lecseréled a beállítási táblázatot erre: {0}?": "Replace the setting chart with: {0}?",
    "Visszaállítod a beépített Accord táblázatot?": "Restore the built-in Accord chart?",
    "Hiba: HTTP {0}": "Error: HTTP {0}",
    "Kapcsolati hiba": "Connection error",

    # --- mérlegek
    "Mérleg (HX711 + vödör)": "Scale (HX711 + bucket)",
    "Tárázás (üres vödör)": "Tare (empty bucket)",
    "Tárázva": "Tared",
    "A mérleg ki van kapcsolva (Beállítások → Kiegészítők → Mérleg).": "The scale is disabled (Settings → Accessories → Scale).",
    "Mérleg kalibrálása": "Scale calibration",
    "1. Üres vödörrel tárázz. 2. Tegyél rá ismert súlyt (pl. 10 kg). 3. Írd be és kalibrálj.":
        "1. Tare with the empty bucket. 2. Put on a known weight (e.g. 10 kg). 3. Enter it and calibrate.",
    "Kalibrálás": "Calibration",
    "Méréshatár:": "Range:",
    "kg · tényező:": "kg · factor:",
    "/kg": "/kg",
    "Tárázás (üres tartály)": "Tare (empty tank)",
    "A tartálymérleg ki van kapcsolva (Beállítások → Kiegészítők → Tartálymérleg).":
        "The tank scale is disabled (Settings → Accessories → Tank scale).",
    "Csak tájékoztató: a főképernyőn és a külső kijelzőn látszik, nem riaszt. Menet közben erősen szűrt („~”), "
    "pontos érték álló gépnél.":
        "For information only: shown on the main screen and the external display, no alarm. Heavily filtered "
        "while moving (“~”), accurate when stopped.",
    "Tartálymérleg kalibrálása": "Tank scale calibration",
    "1. Üres tartálynál, álló géppel tárázz. 2. Tölts be ismert tömeget (pl. 20 zsák = 500 kg). 3. Várd meg a "
    "„stabil” állapotot, írd be a tömeget és kalibrálj.":
        "1. Tare with the tank empty and the machine stopped. 2. Load a known mass (e.g. 20 bags = 500 kg). "
        "3. Wait for the “stable” state, enter the mass and calibrate.",
    "Ismert tömeg": "Known mass",
    "Tényező:": "Factor:",
    "/kg · nullpont:": "/kg · zero:",
    "(kézzel: Beállítások → Tartálymérleg)": "(by hand: Settings → Tank scale)",
    "kikapcsolva": "disabled",
    "nincs jel (HX711)": "no signal (HX711)",
    "TÚLTERHELÉS": "OVERLOAD",
    "rendben": "OK",
    "nincs jel (NAU7802)": "no signal (NAU7802)",
    "nincs adat": "no data",

    # --- kerékjeladó
    "Kerékjeladó – 100 méteres mérés": "Wheel sensor – 100 metre measurement",
    "1. Jelölj ki egy pontosan lemért szakaszt (alapból 100 m), állj az elejére. 2. Indítsd a mérést és haladj "
    "végig. 3. A végén állítsd le; az impulzusszám kézzel javítható, majd mentsd. Kézi megadás: Beállítások → "
    "Sebesség → Imp/100 m.":
        "1. Mark out an accurately measured distance (100 m by default) and stop at its start. 2. Start the "
        "measurement and drive through. 3. Stop at the end; the pulse count can be corrected by hand, then save. "
        "Manual entry: Settings → Speed → Imp/100 m.",
    "Mérés indítása": "Start measurement",
    "Leállítás": "Stop",
    "Mentés": "Save",
    "Mégse": "Cancel",
    "Aktuális érték:": "Current value:",
    "imp/100 m · Sebességforrás:": "imp/100 m · Speed source:",
    "Mérés folyamatban…": "Measuring…",
    "Leállítva – ellenőrizd és mentsd": "Stopped – check and save",

    # --- nyomás
    "Lenyomatási nyomás – egypontos kalibrálás": "Downforce pressure – single-point calibration",
    "Jel": "Signal",
    "Állítsd be a hidraulikát egy ismert nyomásra (pl. a traktor nyomásmérője szerint 50 bar), írd be és "
    "kalibrálj. A szorzó a méréshatárt és a jeltartományt korrigálja.":
        "Set the hydraulics to a known pressure (e.g. 50 bar on the tractor gauge), enter it and calibrate. The "
        "factor corrects the range and the signal span.",
    "A nyomásmérés ki van kapcsolva (Beállítások → Kiegészítők).": "Pressure measurement is disabled (Settings → Accessories).",
    "Nyomás kalibrálva": "Pressure calibrated",

    # --- motor önhangolás
    "Adagolómotor – automatikus beállítás": "Meter motor – automatic tuning",
    "Álló gépnél, vetés KI állapotban. A vezérlő lassan felfuttatja a motort (indulási PWM), visszaveszi "
    "(megállási PWM), majd 25 / 50 / 75 / 100% PWM-en méri a fordulatot (kb. 30 s). A henger forog:":
        "With the machine stopped and seeding OFF. The controller slowly ramps the motor up (start PWM), back "
        "down (stop PWM), then measures the speed at 25 / 50 / 75 / 100% PWM (about 30 s). The roller turns:",
    "tégy alá edényt": "put a container under it",
    ", és a tartályban legyen vetőmag (terhelés alatt pontos). Az eredményt elfogadás után a beállításokba írja, "
    "utána a Beállítások → Adagolóhajtás oldalon kézzel tovább állítható.":
        ", and have seed in the tank (accurate under load). After you accept it, the result is written to the "
        "settings and can then be adjusted by hand on Settings → Meter drive.",
    "PWM most / fordulat": "PWM now / speed",
    "Indulási / megállási PWM": "Start / stop PWM",
    "Mért pontok (PWM → 1/min)": "Measured points (PWM → 1/min)",
    "Reakcióidő · linearitás": "Response time · linearity",
    "Javaslat": "Proposed",
    "Mostani": "Current",
    "Elfogadás (mentés)": "Accept (save)",
    "Elvetés": "Discard",
    "Beállítások mentve": "Settings saved",
    "Csak elektromos (motoros) hajtásnál használható.": "Only available with electric (motor) drive.",
    "Fordulat 100% PWM-nél": "Speed at 100% PWM",
    "Szabályzási állandó": "Control gain",

    # --- visszafordítás
    "Beszorulás – visszafordítás próba": "Jam – reverse test",
    "Álló gépnél, vetés KI. A vezérlő egy teljes ciklust futtat: előre forgat (1 s) → megáll →":
        "Machine stopped, seeding OFF. The controller runs a full cycle: turns forward (1 s) → stops →",
    "visszafordít a beállított szöggel": "reverses by the set angle",
    "→ megáll → újra előre. Kiírja a ténylegesen mért visszafordulást. A mérték, a próbák száma és a felismerés "
    "a Beállítások → Motorvezérlő oldalon állítható. Munka közben beszorulásnál ugyanez történik magától (ha a "
    "visszafordítás be van kapcsolva); különben a motor megáll és riaszt.":
        "→ stops → forward again. It shows the reverse actually measured. The angle, the number of attempts and "
        "the detection are set on Settings → Motor driver. While working the same happens by itself when jammed "
        "(if reversing is enabled); otherwise the motor stops and raises an alarm.",
    "Próba indítása": "Start test",
    "Beállított mérték": "Set angle",
    "Utolsó: mért visszafordulás": "Last: measured reverse",
    "Utolsó: időtartam · PWM": "Last: duration · PWM",
    "Munka közben: beszorult / sikeres": "While working: jammed / recovered",
    "Terhelési mutató (100 = szokásos)": "Load indicator (100 = usual)",
    "Visszafordításhoz irányváltós bekötés kell (PWM + DIR vagy IBT-2), elektromos hajtással.":
        "Reversing needs reversible wiring (PWM + DIR or IBT-2) with electric drive.",
    "bekapcsolva": "enabled",

    # --- Keya
    "Keya CAN-motorok": "Keya CAN motors",
    "A motorok az ISOBUS-szal közös CAN-vezetéken, 250 kbit/s-on, saját címen (node ID) dolgoznak. A hajtás a "
    "Beállítások → Hajtás, motor → Hajtás → Adagolók hajtása =":
        "The motors work on the CAN line shared with ISOBUS, at 250 kbit/s, on their own address (node ID). The "
        "drive is enabled with Settings → Drive, motor → Drive → Meter drive =",
    "értékkel kapcsol be, a címek a Keya CAN-motor oldalon állíthatók.":
        "; the addresses are set on the Keya CAN motor page.",
    "A Keya hajtás nincs kiválasztva – az adatok csak tájékoztató jellegűek.":
        "The Keya drive is not selected – the data are for information only.",
    "Motor előkészítése (beállító mód)": "Motor preparation (setup mode)",
    "Csak asztalon, úgy, hogy a CAN-vezetéken kizárólag a vezérlő és EGY motor van!":
        "Only on the bench, with nothing but the controller and ONE motor on the CAN line!",
    "A gyári motor 500 kbit/s-on beszél; a beállítás idejére a vezérlő átvált erre a sebességre, ami a traktor "
    "ISOBUS-át megzavarná, és közben a terminál is elveszíti a kapcsolatot. A vezérlő megkeresi a motort, beírja "
    "az új címet és a 250 kbit/s sebességet, elmenti, majd visszavált 250 kbit/s-ra. Ezután":
        "The factory motor talks at 500 kbit/s; during setup the controller switches to this speed, which would "
        "disturb the tractor ISOBUS, and the terminal loses the connection meanwhile. The controller finds the "
        "motor, writes the new address and the 250 kbit/s speed, saves them and switches back to 250 kbit/s. "
        "Then",
    "kapcsold ki-be a motor tápját": "power-cycle the motor",
    "– a vezérlő 30 másodpercig várja az új címen.": "– the controller waits for it on the new address for 30 seconds.",
    "Jelenlegi cím": "Current address",
    "ismeretlen – keresés": "unknown – search",
    "Jelenlegi sebesség": "Current speed",
    "500 kbit/s (gyári)": "500 kbit/s (factory)",
    "250 kbit/s": "250 kbit/s",
    "Új cím": "New address",
    "1 – 1. adagoló": "1 – meter 1",
    "2 – 2. adagoló": "2 – meter 2",
    "Beállítás indítása": "Start setup",
    "Csak a vezérlő és egy motor van a CAN-vezetéken? A beállítás idejére a terminál elveszíti a kapcsolatot.":
        "Are only the controller and one motor on the CAN line? The terminal loses the connection during setup.",
    "önteszt": "self-test",
    "jeladó": "encoder",
    "túlfeszültség": "overvoltage",
    "alacsony fesz.": "undervoltage",
    "túláram": "overcurrent",
    "{0}. motor": "Motor {0}",
    "cím {0}": "address {0}",
    "válaszol": "responding",
    "nincs válasz": "no response",
    "Engedélyezve · cél elérve": "Enabled · target reached",
    "igen": "yes",
    "nem": "no",
    " · ÁRAMKORLÁT": " · CURRENT LIMIT",
    "Cél (adagoló)": "Target (meter)",
    "Fordulat (nyers)": "Speed (raw)",
    " ford/s": " rev/s",
    "Áram · tápfeszültség": "Current · supply voltage",
    "Hibák": "Faults",
    "Keretek ki / be": "Frames out / in",

    # --- számlálók
    "Napi": "Daily",
    "Összes": "Total",
    "Napi számláló törlése": "Reset daily counter",
    "Napi számláló törlése?": "Reset the daily counter?",
    "Az összesítő számláló nem törölhető (a Task Controller dokumentáció is ezt használja).":
        "The total counter cannot be reset (the Task Controller documentation uses it too).",

    # --- diagnosztika
    "ISOBUS újracsatlakozás": "ISOBUS reconnect",
    "ISOBUS újracsatlakozás: bejelentkezés a buszra, a VT és a TC kapcsolat újrakezdése. Folytatod?":
        "ISOBUS reconnect: join the bus again and restart the VT and TC connections. Continue?",
    "Újracsatlakozás kérve": "Reconnect requested",
    "Ha a terminál (pl. Müller) nem találja a gépet, mert később indult: ez a gomb újra bejelentkezteti. Tartós "
    "megoldás: Beállítások → Rendszer → ISOBUS indulás késleltetése.":
        "If the terminal (e.g. Müller) does not find the machine because it started later, this button makes it "
        "join again. Permanent fix: Settings → System → ISOBUS start delay.",
    "AgOpenGPS / Ethernet": "AgOpenGPS / Ethernet",
    "WiFi szerviz mód": "WiFi service mode",
    "WiFi szerviz mód BE": "WiFi service mode ON",
    "WiFi szerviz mód KI": "WiFi service mode OFF",
    "A WiFi alapból KI van kapcsolva; bekapcsolható a VT menüjéből (WiFi gomb), a külső kijelzőről, innen "
    "(Etherneten át), vagy vészmegoldásként a leforgató gomb (IN8) bekapcsoláskori 3 s-os nyomva tartásával. A "
    "beállított tétlenségi idő után magától kikapcsol (Beállítások → Rendszer); kliens csatlakozása vagy frissítés "
    "alatt nem. Aktív munkakapcsolónál nem kapcsolható be, és ha a gépet leengeded, lekapcsol.":
        "WiFi is OFF by default; it can be switched on from the VT menu (WiFi key), from the external display, "
        "from here (over Ethernet), or as an emergency measure by holding the calibration button (IN8) for 3 s at "
        "power-up. It switches off by itself after the set idle time (Settings → System); not while a client is "
        "connected or during an update. It cannot be switched on while the work switch is active, and it switches "
        "off when you lower the machine.",
    "Kikapcsolod a WiFi-t? Ha WiFi-n keresztül vagy csatlakozva, a kapcsolat megszakad.":
        "Switch WiFi off? If you are connected over WiFi, the connection will be lost.",
    "Külső kijelző": "External display",
    "Bemenetek / kimenetek": "Inputs / outputs",
    "nincs a panelen": "not on this board",
    "kábel OK": "cable OK",
    "nincs kábel": "no cable",
    "kapcsolódva": "connected",
    "nincs forgalom": "no traffic",
    "GPS sebesség (PGN 254)": "GPS speed (PGN 254)",
    "Szakaszok (PGN 239)": "Sections (PGN 239)",
    "Festés (PGN 234)": "Painting (PGN 234)",
    "Csomagok": "Packets",
    "{0} be ({1} eldobva) · {2} festés ki": "{0} in ({1} rejected) · {2} painting out",
    "Hello / keresés": "Hello / scan",
    "Utolsó PGN": "Last PGN",
    "Leghosszabb szünet / kiesés": "Longest gap / outages",
    "kliens csatlakozva": "client connected",
    "frissítés (OTA) fut": "update (OTA) running",
    "Hátralévő idő": "Time left",
    "{0} perc (időkorlát {1} perc)": "{0} min (timeout {1} min)",
    "Csatlakozott kliensek": "Connected clients",
    "Munkakapcsoló aktív": "Work switch active",
    "Utolsó kapcsolás": "Last switching",
    " · ok: ": " · reason: ",
    "WiFi kikapcsolása": "Switch WiFi off",
    "WiFi bekapcsolása": "Switch WiFi on",
    "tiltva": "inhibited",
    "hibás adat": "bad data",
    "foglalt": "busy",
    "él (szívverés)": "alive (heartbeat)",
    "a buszon, nincs szívverés": "on the bus, no heartbeat",
    "nincs a buszon": "not on the bus",
    "Gombok (STOP / START)": "Buttons (STOP / START)",
    "Fogadott": "Received",
    "{0} keret ({1} szívverés, {2} parancs, {3} hibás)": "{0} frames ({1} heartbeat, {2} command, {3} bad)",
    "Küldött": "Sent",
    "{0} keret ({1} sikertelen), {2} képesség, {3} nyugta": "{0} frames ({1} failed), {2} capabilities, {3} acks",
    "Utolsó nyugta": "Last ack",
    " (ok {0})": " (reason {0})",
    "Használt forrás": "Source used",
    "GPS / ISOBUS referencia": "GPS / ISOBUS reference",
    "Csúszás (kerék – GPS)": "Slip (wheel – GPS)",
    "Címfoglalás": "Address claim",
    "VT felismerve": "VT found",
    "VT kapcsolat / pool": "VT connection / pool",
    "VT nyelve / pool nyelve": "VT language / pool language",
    "nem küldött": "not sent",
    "várakozik": "waiting",
    "VT méret": "VT size",
    "VT verzió / gombok": "VT version / keys",
    "VT{0} · {1} fizikai, {2} virtuális": "VT{0} · {1} physical, {2} virtual",
    "VT oldal": "VT page",
    "VT parancsok": "VT commands",
    "{0} küldve, {1} sikertelen": "{0} sent, {1} failed",
    "TC felismerve": "TC found",
    "DDOP feltöltések": "DDOP uploads",
    "zárt": "closed",
    "nyitott": "open",
    "Adagoló jeladók": "Meter sensors",
    " · eldobott tüske: {0} / {1}": " · rejected glitches: {0} / {1}",
    "Tartály kapcsolók": "Tank switches",
    "Kuplung kimenet 1 / 2": "Clutch output 1 / 2",
    "Motor PWM 1 / 2": "Motor PWM 1 / 2",
    "Lámpa 1 / 2": "Lamp 1 / 2",
    "Terelőszelep": "Change-over valve",
    "Hűtőventilátor": "Cooling fan",
    "I/O bővítő": "I/O expander",
    "{0} db": "{0} pcs",
    "Leforgató gomb (IN8)": "Calibration button (IN8)",
    "Hűtő irányváltó relé": "Cooler reversing relay",
    "Hangjelző": "Buzzer",
    "Motoros hajtás": "Motor drive",
    "Indulás": "Start-up",
    "elindult": "started",
    "késleltetve, még {0} s": "delayed, {0} s left",
    "nem fut": "not running",
    "Ismételt bejelentkezés / újracsatlakozás": "Repeated join / reconnects",

    # --- rendszer
    "Hardver": "Hardware",
    "Beállítások mentése / visszatöltése": "Save / restore settings",
    "Exportálás (JSON)": "Export (JSON)",
    "Importálás: válaszd ki a korábban exportált fájlt.": "Import: choose a previously exported file.",
    "Importálás": "Import",
    "Firmware frissítés (OTA)": "Firmware update (OTA)",
    "Csak az": "Only the",
    "…_OTA.bin": "…_OTA.bin",
    "fájl! A FULL_0x0.bin csak USB-s első telepítéshez való. Frissítés előtt kapcsold KI a vetést.":
        "file! The FULL_0x0.bin is only for the first installation over USB. Switch seeding OFF before updating.",
    "Karbantartás": "Maintenance",
    "Újraindítás": "Restart",
    "Újraindítod a vezérlőt?": "Restart the controller?",
    "Gyári beállítások": "Factory settings",
    "Minden beállítás visszaáll alapra (a számlálók megmaradnak). Folytatod?":
        "All settings return to default (the counters are kept). Continue?",
    "Lábkiosztás –": "Pin-out –",
    "Láb / csatlakozó": "Pin / connector",
    "Funkció": "Function",
    "Bekötés, megjegyzés": "Wiring, note",
    "Minden bemenet aktív alacsony (a jel / érintkező GND felé zár). A relék alapállapota KI, a vezérlő csak az "
    "első vezérlési ciklus után kapcsol.":
        "All inputs are active low (the signal / contact closes to GND). The relays are OFF by default; the "
        "controller only switches after the first control cycle.",
    "Eseménynapló": "Event log",
    "Letöltés": "Download",
    "A panel lábkiosztása itt nem érhető el (demó).": "The board pin-out is not available here (demo).",
    "Buszhibák": "Bus errors",
    "{0} bájt": "{0} bytes",
    "Szabad memória": "Free memory",
    "Mentések": "Saves",
    "{0} beállítás, {1} számláló": "{0} settings, {1} counters",
    "Üzemidő": "Uptime",
    "{0} perc": "{0} min",
    "Üres": "Empty",
    "A napló nem érhető el": "The log is not available",
    "Válassz fájlt": "Choose a file",
    "Importálva: {0} beállítás": "Imported: {0} settings",
    "Hiba": "Error",
    "Válassz OTA .bin fájlt": "Choose an OTA .bin file",
    "Csak az OTA.bin tölthető fel": "Only the OTA.bin can be uploaded",
    "Feltöltöd: {0} ({1} kB)? Utána újraindul.": "Upload: {0} ({1} kB)? It restarts afterwards.",
    "Feltöltés… ne kapcsold ki a tápot.": "Uploading… do not switch off the power.",
    "Hiba: {0}": "Error: {0}",
    "A felület nyelve a terminálon, a weben és a Windows-programban.":
        "The interface language on the terminal, the web and the Windows program.",
}
