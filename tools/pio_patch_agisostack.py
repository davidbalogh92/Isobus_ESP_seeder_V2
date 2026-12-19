# PlatformIO extra_scripts (pre:) – az AgIsoStack++ LockFreeQueue javítása fordítás előtt.
# A részletek és az ok: tools/agisostack_patch.py. Ha a fejléc nem található, vagy a minta nem
# illik (más AgIsoStack verzió), a fordítás hibával leáll.
import glob
import os
import sys

Import("env")  # noqa: F821 – a PlatformIO adja

_tools = os.path.join(env.subst("$PROJECT_DIR"), "tools")  # noqa: F821
if _tools not in sys.path:
    sys.path.insert(0, _tools)
import agisostack_patch  # noqa: E402

libdeps = env.subst("$PROJECT_LIBDEPS_DIR")  # noqa: F821
pioenv = env.subst("$PIOENV")  # noqa: F821
pattern = os.path.join(libdeps, pioenv, "*", "utility", "include", "isobus", "utility", "thread_synchronization.hpp")
headers = sorted(glob.glob(pattern))
if not headers:
    sys.stderr.write("HIBA: az AgIsoStack++ thread_synchronization.hpp nem található (%s)\n" % pattern)
    env.Exit(1)  # noqa: F821
for h in headers:
    try:
        changed = agisostack_patch.patch_file(h)
    except agisostack_patch.PatchError as e:
        sys.stderr.write("HIBA: AgIsoStack++ LockFreeQueue javítás (%s): %s\n" % (h, e))
        env.Exit(1)  # noqa: F821
    print("AgIsoStack++ LockFreeQueue javítás: %s (%s)" % ("alkalmazva" if changed else "már megvolt", h))
