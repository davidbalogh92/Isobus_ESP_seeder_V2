"""Az AgIsoStack++ LockFreeQueue javítás (tools/agisostack_patch.py): csere, idempotencia, hibás minta."""
import os
import sys
import unittest

sys.path.insert(0, os.path.join(os.path.dirname(__file__), "..", "..", "tools"))
import agisostack_patch as ap  # noqa: E402

SAMPLE = (
    "template<typename T>\nclass LockFreeQueue\n{\npublic:\n"
    + ap.PUSH_OLD
    + "\t\treturn true;\n\t}\nprivate:\n"
    + ap.MEMBER_OLD
    + "};\n"
)


class AgIsoStackPatch(unittest.TestCase):
    def test_patch_adds_lock_and_member(self):
        out, changed = ap.patch_text(SAMPLE)
        self.assertTrue(changed)
        self.assertIn("const std::lock_guard<std::mutex> pushLock(pushMutex);", out)
        self.assertIn("std::mutex pushMutex;", out)
        self.assertEqual(out.count(ap.MARKER), 2)

    def test_idempotent(self):
        once, _ = ap.patch_text(SAMPLE)
        twice, changed = ap.patch_text(once)
        self.assertFalse(changed)
        self.assertEqual(once, twice)

    def test_unknown_version_fails(self):
        with self.assertRaises(ap.PatchError):
            ap.patch_text(SAMPLE.replace("memory_order_relaxed", "memory_order_acquire"))
        with self.assertRaises(ap.PatchError):
            ap.patch_text("class Other {};\n")

    def test_half_patched_fails(self):
        once, _ = ap.patch_text(SAMPLE)
        with self.assertRaises(ap.PatchError):
            ap.patch_text(once.replace("\tstd::mutex pushMutex;", "\tint x;"))


if __name__ == "__main__":
    unittest.main()
