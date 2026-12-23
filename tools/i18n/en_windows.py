# Angol fordítás – Windows kezelőprogram (windows/SeederVT): L.T("…") / L.N("…") szövegek.
# A helyőrzők a .NET string.Format szerintiek ({0}, {1:F1} …): a fordításban is mind szerepeljen.

EN = {
    # --- főablak, fülek
    "Vetőgép-vezérlő – {0}": "Seed drill controller – {0}",
    "Vetőgép – hiba": "Seed drill – error",
    "Terminál": "Terminal",
    "Napló": "Log",
    "Felvétel": "Recording",
    "Kapcsolódva: {0}": "Connected: {0}",
    "AOG ki": "AOG off",

    # --- kapcsolat, napló események
    "Kapcsolódás: {0}": "Connecting: {0}",
    "Kapcsolódva ({0}, {1})": "Connected ({0}, {1})",
    "Riasztás: {0}": "Alarm: {0}",
    "Riasztás megszűnt (maszk 0x{0:X})": "Alarm cleared (mask 0x{0:X})",
    "Feltöltés: {0} kB…": "Uploading: {0} kB…",

    # --- diagnosztika
    "Szűrés (pl. meter, aog, temp)": "Filter (e.g. meter, aog, temp)",
    "Mező": "Field",
    "Érték": "Value",
    "Változott": "Changed",
    "Megállítás": "Pause",
    "Folytatás": "Resume",
    "Riasztások nyugtázása": "Acknowledge alarms",
    "Újra bejelentkezés a buszra, a VT és a TC kapcsolat újrakezdése. A vetés nem áll le. Folytatod?":
        "Join the bus again and restart the VT and TC connections. Seeding does not stop. Continue?",
    "Újracsatlakozás kérve.": "Reconnect requested.",
    "Másolás a vágólapra": "Copy to clipboard",
    "AUX-N próba:": "AUX-N test:",
    "Vetés BE/KI": "Seeding ON/OFF",
    "Adagoló 1": "Meter 1",
    "Adagoló 2": "Meter 2",
    "Aut. szakasz": "Auto sections",
    "Előírt +": "Rate +",
    "Előírt −": "Rate −",
    "Előírt 100%": "Rate 100%",
    "Leforgatás (tartva)": "Calibration (held)",
    "Szelep": "Valve",
    "még {0:F0} s": "{0:F0} s left",
    "Vezérlő: {0} · {1} · üzemidő {2:F0} perc · válaszidő {3:F0} ms · lekérdezés {4} (hiba {5})":
        "Controller: {0} · {1} · uptime {2:F0} min · response {3:F0} ms · polls {4} (errors {5})",
    "ISOBUS: cím {0} · VT {1} · TC {2} · indulás: {3} · bejelentkezés/újracsatl. {4}/{5} · CAN {6}":
        "ISOBUS: address {0} · VT {1} · TC {2} · start-up: {3} · joins/reconnects {4}/{5} · CAN {6}",
    " · VT nyelve: {0}, pool: {1}": " · VT language: {0}, pool: {1}",
    "AgOpenGPS: {0} · IP {1} · sebesség {2} {3:F1} km/h · kerék {4:F1} · GPS {5} · csúszás {6}":
        "AgOpenGPS: {0} · IP {1} · speed {2} {3:F1} km/h · wheel {4:F1} · GPS {5} · slip {6}",
    "AUX-N (joystick): {0} funkció · {1} eszköz, {2} hozzárendelés · gombjelzés {3}, művelet {4} · mentés {5} · hiba {6}":
        "AUX-N (joystick): {0} functions · {1} devices, {2} assignments · key events {3}, actions {4} · saves {5} · failures {6}",

    # --- számbevitel
    "Érvénytelen szám": "Invalid number",
    "Tartomány: {0} … {1}": "Range: {0} … {1}",
    "Érték megadása": "Enter value",
    "Választás": "Choose",

    # --- napló
    "Idő (ms)": "Time (ms)",
    "Szint": "Level",
    "Üzenet": "Message",
    "Idő": "Time",
    "Esemény": "Event",
    "A vezérlő eseménynaplója": "Controller event log",
    "Frissítés": "Refresh",
    "Mentés fájlba…": "Save to file…",
    "A program eseményei (riasztások, visszajelzések, kapcsolat) – automatikusan fájlba is: {0}":
        "Program events (alarms, feedback, connection) – also saved to a file automatically: {0}",
    "Törlés": "Clear",
    "Szöveg|*.txt": "Text|*.txt",

    # --- felvétel
    "● CSV felvétel indítása": "● Start CSV recording",
    "Mappa megnyitása": "Open folder",
    "Pillanatkép most": "Snapshot now",
    "Felvétel: {0} sor": "Recording: {0} rows",
    "Felvétel leállítva ({0} sor)": "Recording stopped ({0} rows)",
    "■ Felvétel leállítása": "■ Stop recording",
    "Felvétel: {0}": "Recording: {0}",
    "Pillanatkép: {0}": "Snapshot: {0}",
    "Pillanatkép hiba: {0}": "Snapshot error: {0}",

    # --- rendszer
    "Vezérlő címe:": "Controller address:",
    "Kapcsolódás": "Connect",
    "Ethernet: 192.168.5.130 (AgIO hálózat) · Wi-Fi: VETOGEP-xxxx → 192.168.4.1":
        "Ethernet: 192.168.5.130 (AgIO network) · Wi-Fi: VETOGEP-xxxx → 192.168.4.1",
    "Riasztás hang": "Alarm sound",
    "Riasztáskor pillanatkép (Felvétel mappa)": "Snapshot on alarm (Recording folder)",
    "Lekérdezés (ms):": "Polling (ms):",
    "Nyelv / Language:": "Language / Nyelv:",
    "Firmware frissítés (OTA)…": "Firmware update (OTA)…",
    "Beállítások exportja…": "Export settings…",
    "Beállítások importja…": "Import settings…",
    "Vezérlő újraindítása": "Restart controller",
    "Minden beállítás alapra áll (a számlálók megmaradnak). Folytatod?":
        "All settings return to default (the counters are kept). Continue?",
    "Kész.": "Done.",
    "Firmware: {0} · Wi-Fi: {1} · Panel: {2} · Szabad memória: {3:F0} kB (min {4:F0} kB) · Object pool: {5:F0} bájt":
        "Firmware: {0} · Wi-Fi: {1} · Board: {2} · Free memory: {3:F0} kB (min {4:F0} kB) · Object pool: {5:F0} bytes",
    "OTA firmware (*_OTA.bin)|*_OTA.bin|Minden .bin|*.bin": "OTA firmware (*_OTA.bin)|*_OTA.bin|All .bin|*.bin",
    "A FULL_0x0.bin csak USB-s első telepítéshez való. Az _OTA.bin fájlt válaszd.":
        "The FULL_0x0.bin is only for the first installation over USB. Choose the _OTA.bin file.",
    "Feltöltöd: {0}? Utána a vezérlő újraindul. A vetés legyen KI.":
        "Upload: {0}? The controller restarts afterwards. Seeding must be OFF.",
    "Kész – újraindul": "Done – restarting",
    "Importálva: {0:F0} beállítás": "Imported: {0:F0} settings",

    # --- terminál
    "Nincs kapcsolat – Rendszer fül: vezérlő címe": "No connection – System tab: controller address",
    "Kezelőfelület betöltése…": "Loading the user interface…",
    "Nincs kapcsolat: {0}": "No connection: {0}",
    "Kezelőfelület letöltése…": "Downloading the user interface…",
    "A kezelőfelület nem tölthető be: {0}": "The user interface cannot be loaded: {0}",
    "Kép {0}: csak 8 bites kép támogatott": "Picture {0}: only 8-bit pictures are supported",
    "Ismeretlen objektumtípus {0} (ID {1}) – frissítsd a programot": "Unknown object type {0} (ID {1}) – update the program",
    "Rajzolási hiba: {0}": "Drawing error: {0}",
}
