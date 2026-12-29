#!/usr/bin/env python3
"""Checks the title of a build with its own card folder against the standard one."""

from pathlib import Path
import re
import shutil
import subprocess
import unittest

PORT = Path(__file__).resolve().parents[1]
CHECK = PORT / "tools" / "separate-title.cmake"
LISTS = (PORT / "CMakeLists.txt").read_text(encoding="utf-8")
STANDARD = dict(re.findall(r'set\((GTASA_CIA_[A-Z_]+) "?([^")]+)"?\)', LISTS))


@unittest.skipUnless(shutil.which("cmake"), "needs cmake")
class SeparateTitleTest(unittest.TestCase):
    def check(self, root="", title="", name="", page=False):
        values = {"GTASA_3DS_ROOT": root, "GTASA_3DS_TITLE_ID": title, "GTASA_3DS_TITLE_NAME": name,
                  "GTASA_3DS_OLD_MODEL_TEST": "ON" if page else "OFF",
                  **{key: STANDARD[key] for key in ("GTASA_CIA_UNIQUE_ID", "GTASA_CIA_NAME")}}
        ran = subprocess.run(["cmake", *(f"-D{key}={value}" for key, value in values.items()), "-P", str(CHECK)],
                             capture_output=True, text=True, check=False)
        return ran.returncode == 0, re.sub(r"\s+", " ", ran.stdout + ran.stderr)

    def refused(self, text, **values):
        done, output = self.check(**values)
        self.assertFalse(done, values)
        self.assertIn(text, output)

    def test_the_standard_title_is_fixed_and_says_nothing(self):
        self.assertEqual({key: STANDARD[key] for key in ("GTASA_CIA_UNIQUE_ID", "GTASA_CIA_PRODUCT_CODE",
                                                         "GTASA_CIA_PROCESS_NAME", "GTASA_CIA_NAME")},
                         {"GTASA_CIA_UNIQUE_ID": "0xF8A5A", "GTASA_CIA_PRODUCT_CODE": "CTR-P-SA3D",
                          "GTASA_CIA_PROCESS_NAME": "GTASA3DS", "GTASA_CIA_NAME": "GTA San Andreas"})
        self.assertEqual(self.check(), (True, ""))

    def test_a_folder_of_its_own_brings_its_own_title(self):
        for root, title, name in (("/3ds/saps2", "000400000F8A5B00", "GTA SA PS2 data test"),
                                  ("/3ds/salab", "000400000F8A5C00", "GTA SA PC data test"),
                                  ("/3ds/gtasa-pc", "000400000F8A5D00", "GTA SA PC sandbox"),
                                  ("/3ds/gtasa-alt", "000400000F8A5E00", "GTA SA alt sandbox"),
                                  ("/3ds/1234567890123456789", "000400000F8A5F00", "GTA SA max root len")):
            for page in (False, True):
                done, output = self.check(root, title, name, page)
                self.assertTrue(done, output)
                self.assertIn(f"3DS title: {title} '{name}' in {root}", output)

    def test_values_that_touch_the_standard_title_are_refused(self):
        own = {"root": "/3ds/salab", "title": "000400000F8A5C00", "name": "GTA SA PC data test"}
        self.refused("needs its own GTASA_3DS_ROOT", page=True)
        self.refused("belong to a build with its own GTASA_3DS_ROOT", title=own["title"])
        self.refused("belong to a build with its own GTASA_3DS_ROOT", name=own["name"])
        for page in (False, True):
            self.refused("names the standard folder", **{**own, "root": "/3ds/gtasa", "page": page})
            self.refused("names the standard folder", **{**own, "root": "/3ds/GTASA", "page": page})
            self.refused("names the standard PS2 folder", **{**own, "root": "/3ds/gtasa-ps2", "page": page})
            self.refused("names the standard PS2 folder", **{**own, "root": "/3ds/GTASA-PS2", "page": page})
            self.refused("is the standard title's", **{**own, "title": "000400000F8A5A00", "page": page})
            self.refused("must tell the title apart", **{**own, "name": "GTA San Andreas", "page": page})
            self.refused("must tell the title apart", **{**own, "name": "", "page": page})
        for title in ("", "000400000F8A5C0", "000400000f8a5c00", "0004000E0F8A5C00", "000400000F8A5C01"):
            self.refused("must be a title id like", **{**own, "title": title})
        for root in ("/3ds/SaLab", "/3ds/", "/salab", "/3ds/salab/user"):
            self.refused("must be a folder like", **{**own, "root": root})
        self.refused("must be at most 24 characters", **{**own, "root": "/3ds/12345678901234567890"})


if __name__ == "__main__":
    unittest.main()
