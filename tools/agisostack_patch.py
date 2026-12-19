"""AgIsoStack++ javítás: a LockFreeQueue::push több író szálra biztonságos legyen.

Miért: a CANHardwareInterface a küldendő CAN-kereteket LockFreeQueue-ba teszi, ami csak EGY író
szálra biztonságos (writeIndex load → buffer írás → writeIndex store, zár nélkül). Nálunk több szál
ír bele (a CAN frissítő szála: ETP adatcsomagok; a VT kliens saját szála: Working Set Maintenance;
minden send_can_message hívó). Két egyidejű push ugyanarra a helyre írt, és egy keret elveszett –
a VT „bad sequence number” miatt bontotta a pool feltöltését.

Javítás: egy std::mutex a sorban, a push teljes törzse lock_guard alatt. A peek / pop egyetlen olvasó
szálról megy, az marad zár nélküli. A CAN_STACK_DISABLE_THREADS / ARDUINO ág (std::queue) érintetlen.

Használat:
  * PlatformIO: tools/pio_patch_agisostack.py (extra_scripts = pre:…) hívja fordítás előtt;
  * kézzel: python tools/agisostack_patch.py <thread_synchronization.hpp>

Idempotens (a jelölő alapján); ha a minta nem található (más AgIsoStack verzió), hibát ad.
Ugyanez a csere a host/CMakeLists.txt-ben is megvan (PC-s build) – a kettőt együtt kell módosítani.
AgIsoStack verzióváltáskor felül kell vizsgálni (lásd CLAUDE.md).
"""
import sys

MARKER = "SEEDER_PATCH_LFQ_MULTI_WRITER"

PUSH_OLD = (
    "\tbool push(const T &item)\n"
    "\t{\n"
    "\t\tconst auto currentWriteIndex = writeIndex.load(std::memory_order_relaxed);\n"
)
PUSH_NEW = (
    "\tbool push(const T &item)\n"
    "\t{\n"
    "\t\t// " + MARKER + ": több író szál (CAN frissítő, VT kliens, send_can_message hívók)\n"
    "\t\tconst std::lock_guard<std::mutex> pushLock(pushMutex);\n"
    "\t\tconst auto currentWriteIndex = writeIndex.load(std::memory_order_relaxed);\n"
)
MEMBER_OLD = "\tconst std::size_t capacity; ///< The capacity of the circular buffer.\n"
MEMBER_NEW = MEMBER_OLD + "\tstd::mutex pushMutex; ///< " + MARKER + ": a push zárja (több író szál)\n"


class PatchError(RuntimeError):
    pass


def patch_text(text):
    """A javított szöveg és hogy változott-e. PatchError, ha a minta nem található."""
    if MARKER in text:
        if PUSH_NEW not in text or MEMBER_NEW not in text:
            raise PatchError("a jelölő megvan, de a javítás hiányos – kézzel ellenőrizd a fájlt")
        return text, False
    if text.count(PUSH_OLD) != 1 or text.count(MEMBER_OLD) != 1:
        raise PatchError("a LockFreeQueue::push / capacity minta nem található pontosan egyszer "
                         "(más AgIsoStack++ verzió?) – a javítást felül kell vizsgálni")
    return text.replace(PUSH_OLD, PUSH_NEW).replace(MEMBER_OLD, MEMBER_NEW), True


def patch_file(path):
    """A fájl javítása helyben. Visszaadja, hogy változott-e."""
    with open(path, "r", encoding="utf-8", newline="") as f:
        text = f.read()
    new, changed = patch_text(text)
    if changed:
        with open(path, "w", encoding="utf-8", newline="") as f:
            f.write(new)
    return changed


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print("használat: agisostack_patch.py <thread_synchronization.hpp>")
        sys.exit(2)
    try:
        print("javítva" if patch_file(sys.argv[1]) else "már javítva volt")
    except PatchError as e:
        print("HIBA:", e)
        sys.exit(1)
