"""Tests for the order of the shader programs in the binaries, which the renderer picks by number."""

import re
import unittest
from pathlib import Path


PORT = Path(__file__).resolve().parents[1]
# Renderer constant of each program of the main and of the skinning binary
MAIN = {"im2d": "DVLE_IM2D", "world": "DVLE_WORLD", "grass": "DVLE_GRASS", "ped": "DVLE_PED",
        "world_apart": "DVLE_WORLD_APART", "world_short": "DVLE_WORLD_SHORT"}
SKIN = {"skin_world": "DVLE_SKIN_WORLD", "skin_ped": "DVLE_SKIN_PED"}
TEST_ONLY = ["world_apart", "world_short"]


def programs(text):
    return re.findall(r"shaders/(\w+)\.v\.pica", text)


class ShaderEntryTest(unittest.TestCase):
    def setUp(self):
        self.cmake = (PORT / "CMakeLists.txt").read_text(encoding="utf-8")
        source = (PORT / "source" / "render_rw_device_3ds.cpp").read_text(encoding="utf-8")
        self.numbers = {name: int(value) for name, value in re.findall(r"const int (DVLE_\w+) = (\d+);", source)}

    def listed(self, variable):
        return programs(re.search(r"set\(%s\n(.*?)\)\n" % variable, self.cmake, re.S).group(1))

    def test_a_release_holds_no_test_program(self):
        self.assertEqual(self.listed("SHADER_SOURCES"), ["im2d", "world", "grass", "ped"])

    def test_test_programs_come_last_and_only_with_the_harness(self):
        block = re.search(r"if\(GTASA_3DS_TEST_HARNESS\)\n  list\(APPEND SHADER_SOURCES\n(.*?)\)\nendif\(\)",
                          self.cmake, re.S).group(1)
        self.assertEqual(programs(block), TEST_ONLY)

    def test_numbers_follow_the_order_of_assembly(self):
        for order, constants in ((self.listed("SHADER_SOURCES") + TEST_ONLY, MAIN),
                                 (self.listed("SKIN_SHADER_SOURCES"), SKIN)):
            self.assertEqual({name: self.numbers[constants[name]] for name in order},
                             {name: number for number, name in enumerate(order)})
        self.assertEqual(set(self.numbers), set(MAIN.values()) | set(SKIN.values()))


if __name__ == "__main__":
    unittest.main()
