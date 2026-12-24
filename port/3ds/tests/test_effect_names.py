"""Tests for the list of effects whose flames keep their share of the particle fill.

The comparison with the game's own effects needs its data, which the repository does not hold:
GTASA_DATA names a game folder, and without one only the list itself is checked.
"""

import os
import re
import unittest
from pathlib import Path


SOURCE = Path(__file__).resolve().parents[3] / "src" / "Game" / "Effects" / "fxLoad.cpp"
GAME = Path(os.environ.get("GTASA_DATA") or os.devnull)
EFFECTS = GAME / "models" / "effects.fxp"
OBJECTS = GAME / "data" / "object.dat"
# Columns of an object.dat row up to its effect's name, and the effect type of a row that has none
OBJECT_EFFECT_COLUMN = 16
OBJECT_EFFECT_TYPE_COLUMN = 12


def priority_names(source):
    """Return the size and the names of the priority list in the source of the effect loader."""
    size = int(re.search(r"NUM_PRIORITY_BLUEPRINTS = (\d+);", source).group(1))
    rows = re.search(r"priorityNames\[NUM_PRIORITY_BLUEPRINTS\] = \{(.*?)\};", source, re.S).group(1)
    return size, re.findall(r'"([^"]+)"', rows)


def system_names(effects):
    """Return the name of each effect in the text of effects.fxp, without those of its emitters."""
    return re.findall(r"^FX_SYSTEM_DATA:.*?^NAME:\s*(\S+)", effects, re.S | re.M)


def object_effects(objects):
    """Return the names of the effects that the rows of object.dat play."""
    names = set()
    for line in objects.splitlines():
        fields = line.split(";")[0].replace(",", " ").split()
        if len(fields) > OBJECT_EFFECT_COLUMN and fields[OBJECT_EFFECT_TYPE_COLUMN] != "0":
            names.add(fields[OBJECT_EFFECT_COLUMN])
    return names


def burns(name):
    """Return whether an effect's name says explosion or fire."""
    return re.search("explosion|fire|flame", name, re.I) is not None


class PriorityListTest(unittest.TestCase):
    def setUp(self):
        self.size, self.names = priority_names(SOURCE.read_text(encoding="utf-8"))
        self.known = {name.upper() for name in self.names}

    def test_the_list_is_full_and_has_no_name_twice(self):
        self.assertEqual(len(self.names), self.size)
        self.assertEqual(len(self.known), self.size)

    def test_effects_of_breaking_objects_are_listed(self):
        for name in ("explosion_barrel", "explosion_crate", "explosion_door"):
            self.assertIn(name.upper(), self.known)

    @unittest.skipUnless(EFFECTS.is_file() and OBJECTS.is_file(), "no game folder; set GTASA_DATA")
    def test_the_list_holds_every_explosion_and_fire_of_the_game(self):
        systems = system_names(EFFECTS.read_text(encoding="latin-1"))
        objects = object_effects(OBJECTS.read_text(encoding="latin-1"))
        burning = {name.upper() for name in systems + sorted(objects) if burns(name)}
        # Both files are read right only if they name an effect that the game has always had
        self.assertIn("EXPLOSION_LARGE", {name.upper() for name in systems})
        self.assertIn("explosion_medium", objects)
        self.assertEqual(burning - self.known, set())
        self.assertEqual(self.known - {name.upper() for name in systems}, set())


class ReaderTest(unittest.TestCase):
    def test_system_names_leave_out_the_emitters(self):
        text = ("FX_PROJECT_DATA:\n\nFX_SYSTEM_DATA:\n109\n\nFILENAME: X:/a.fxs\nNAME: explosion_one\n"
                "FX_PRIM_EMITTER_DATA:\nFX_PRIM_BASE_DATA:\nNAME: smoke\n"
                "FX_SYSTEM_DATA:\n109\nFILENAME: X:/b.fxs\nNAME: two\nNAME: fire_emitter\n")
        self.assertEqual(system_names(text), ["explosion_one", "two"])
        self.assertEqual(system_names(text.replace("\n", "\r\n")), ["explosion_one", "two"])

    def test_object_effects_need_a_type_and_a_name(self):
        row = "{}, 20.0, 20.0, 0.99, 0.03, 50.0, 0.0, 2.5, 20, 2, 1, 0, {}, 0.0, 0.0, 0.0, {}"
        text = "\n".join(("; a comment, 1, 2", row.format("box", 2, "explosion_one"),
                          row.format("lamp", 0, "none"), "short, 1.0, 2.0", "*"))
        self.assertEqual(object_effects(text), {"explosion_one"})

    def test_names_of_explosions_and_fires(self):
        for name in ("explosion_crate", "Flame", "tank_fire", "molotov_flame"):
            self.assertTrue(burns(name))
        for name in ("smoke30m", "gunflash", "water_splash"):
            self.assertFalse(burns(name))


if __name__ == "__main__":
    unittest.main()
