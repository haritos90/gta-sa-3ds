"""Tests for the order of the shader programs in the binaries, which the renderer picks by number."""

import re
import unittest
from pathlib import Path


PORT = Path(__file__).resolve().parents[1]
# Renderer constant of each program of the unified release binary and harness-only test binary
MAIN = {
    "im2d": "DVLE_IM2D",
    "world": "DVLE_WORLD",
    "ped": "DVLE_PED",
    "skin_world": "DVLE_SKIN_WORLD",
    "skin_ped": "DVLE_SKIN_PED",
}
TEST = {"grass": "DVLE_GRASS", "world_apart": "DVLE_WORLD_APART", "world_short": "DVLE_WORLD_SHORT"}
SKIN_ALIAS_CONSTS = {
    "skinMaterialColor": "SKIN_UNIF_MATERIAL_COLOR",
    "skinShading": "SKIN_UNIF_SHADING",
    "skinAmbient": "SKIN_UNIF_AMBIENT",
    "skinSurface": "SKIN_UNIF_SURFACE",
    "skinLightDirection": "SKIN_UNIF_LIGHT_DIRECTION",
    "skinLightColor": "SKIN_UNIF_LIGHT_COLOR",
    "skinLocalPosition": "SKIN_UNIF_LOCAL_POSITION",
    "skinLocalDirection": "SKIN_UNIF_LOCAL_DIRECTION",
    "skinLocalColor": "SKIN_UNIF_LOCAL_COLOR",
    "boneMatrices": "SKIN_UNIF_BONE_MATRICES",
}


def programs(text):
    return re.findall(r"shaders/(\w+)\.v\.pica", text)


class ShaderEntryTest(unittest.TestCase):
    def setUp(self):
        self.cmake = (PORT / "CMakeLists.txt").read_text(encoding="utf-8")
        self.source = (PORT / "source" / "render_rw_device_3ds.cpp").read_text(encoding="utf-8")
        self.numbers = {name: int(value) for name, value in re.findall(r"const int (DVLE_\w+) = (\d+);", self.source)}

    def listed(self, variable):
        return programs(re.search(r"set\(%s\n(.*?)\)\n" % variable, self.cmake, re.S).group(1))

    def test_release_binary_holds_all_five_release_programs_and_no_test_program(self):
        self.assertEqual(
            self.listed("SHADER_SOURCES"),
            ["im2d", "world", "ped", "skin_world", "skin_ped"],
        )

    def test_test_programs_live_in_harness_only_binary(self):
        match = re.search(r"if\(GTASA_3DS_TEST_HARNESS\)\n(\s*set\(TEST_SHADER_SOURCES.*?)\nendif\(\)", self.cmake, re.S)
        self.assertIsNotNone(match)
        self.assertEqual(programs(match.group(1)), ["grass", "world_apart", "world_short"])

    def test_numbers_follow_the_order_of_assembly(self):
        for order, constants in ((self.listed("SHADER_SOURCES"), MAIN), (self.listed("TEST_SHADER_SOURCES"), TEST)):
            self.assertEqual(
                {name: self.numbers[constants[name]] for name in order},
                {name: number for number, name in enumerate(order)},
            )
        self.assertEqual(set(self.numbers), set(MAIN.values()) | set(TEST.values()))

    def test_skin_shader_aliases_match_renderer_constants_and_stay_below_constf(self):
        consts = {name: int(value) for name, value in re.findall(r"const int (SKIN_UNIF_\w+) = (\d+);", self.source)}
        self.assertEqual(set(consts), set(SKIN_ALIAS_CONSTS.values()))
        for shader_name in ("skin_world.v.pica", "skin_ped.v.pica"):
            text = (PORT / "shaders" / shader_name).read_text(encoding="utf-8")
            aliases = {name: int(reg) for name, reg in re.findall(r"^\.alias\s+(\w+)\s+c(\d+)\s*$", text, re.M)}
            self.assertTrue(aliases)
            for alias, reg in aliases.items():
                self.assertIn(alias, SKIN_ALIAS_CONSTS)
                self.assertEqual(reg, consts[SKIN_ALIAS_CONSTS[alias]])
                self.assertGreaterEqual(reg, 5)
                self.assertLess(reg, 94)
            self.assertEqual(aliases["boneMatrices"] + 66, 94)


if __name__ == "__main__":
    unittest.main()
