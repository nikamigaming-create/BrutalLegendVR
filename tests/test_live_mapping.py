import mmap
import os
from pathlib import Path
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "scripts"))
from live_mapping import NotPublished, live_mapping


@unittest.skipUnless(os.name == "nt", "shared memory names are a Windows feature")
class LiveMappingTests(unittest.TestCase):
    name = rf"Local\BLVR_Test_{os.getpid()}"

    def test_asking_early_leaves_the_name_free_for_the_game(self):
        with self.assertRaises(NotPublished):
            with live_mapping(self.name, 64):
                pass
        with mmap.mmap(-1, 64, tagname=self.name) as game:
            game[:4] = struct.pack("<I", 7)
            with live_mapping(self.name, 64) as view:
                before = view[:]
                game[:4] = struct.pack("<I", 9)
                self.assertEqual(struct.unpack_from("<I", before)[0], 7)
                self.assertEqual(struct.unpack_from("<I", view)[0], 9)

    def test_no_script_creates_a_publication_by_reading_it(self):
        for script in (ROOT / "scripts").glob("*.py"):
            self.assertNotIn("tagname=", script.read_text(encoding="utf-8"), script.name)


if __name__ == "__main__":
    unittest.main()
