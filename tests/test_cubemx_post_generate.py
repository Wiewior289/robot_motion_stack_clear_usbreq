import pathlib
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1] / "tools"))
import cubemx_post_generate as hook

class TestCubeMXHook(unittest.TestCase):
    def setUp(self):
        self.patched = hook.HAL.read_bytes()
        self.assertEqual(hook.blob_id(self.patched), hook.PATCHED)
        self.assertEqual(self.patched.count(hook.NEW), 2)
        self.pristine = self.patched.replace(hook.NEW, hook.OLD)
        self.assertEqual(hook.blob_id(self.pristine), hook.PRISTINE)

    def test_exact_restore_and_idempotence(self):
        self.assertEqual(hook.patch_bytes(self.pristine), self.patched)
        self.assertEqual(hook.patch_bytes(self.patched), self.patched)

    def test_check_does_not_modify_unpatched_or_unknown_file(self):
        with tempfile.TemporaryDirectory() as d:
            path = pathlib.Path(d) / "hal.c"
            for data in (self.pristine, self.pristine + b"\n"):
                path.write_bytes(data)
                with self.assertRaises(ValueError):
                    hook.apply_file(path, check=True)
                self.assertEqual(path.read_bytes(), data)

    def test_apply_and_reject_unknown(self):
        with tempfile.TemporaryDirectory() as d:
            path = pathlib.Path(d) / "hal.c"
            path.write_bytes(self.pristine)
            self.assertIn("Restored", hook.apply_file(path))
            self.assertEqual(path.read_bytes(), self.patched)
            self.assertIn("already present", hook.apply_file(path))
            modified = self.pristine + b"\n"
            path.write_bytes(modified)
            with self.assertRaises(ValueError):
                hook.apply_file(path)
            self.assertEqual(path.read_bytes(), modified)

if __name__ == "__main__":
    unittest.main(verbosity=2)
