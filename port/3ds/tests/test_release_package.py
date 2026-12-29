#!/usr/bin/env python3

import contextlib
import hashlib
import importlib.util
import io
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
SPEC = importlib.util.spec_from_file_location("release_package", ROOT / "port" / "3ds" / "tools" / "release-package.py")
release_package = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(release_package)

COMMIT = "0123456789abcdef0123456789abcdef01234567"
OTHER_COMMIT = "f" * 40


def make_cia(version, ticket_version=None):
    # A package head with an empty certificate section.
    data = bytearray(0x2800)
    data[0:4] = (0x2020).to_bytes(4, "little")
    data[12:16] = (0x350).to_bytes(4, "little")
    ticket, metadata = 0x2040, 0x2040 + 0x380
    for section in (ticket, metadata):
        data[section:section + 4] = (0x10004).to_bytes(4, "big")
    ticket_version = version if ticket_version is None else ticket_version
    data[ticket + 0x140 + 0xA6:ticket + 0x140 + 0xA8] = ticket_version.to_bytes(2, "big")
    body = metadata + 0x140
    data[body + 0x4C:body + 0x54] = (0x000400000F8A5A00).to_bytes(8, "big")
    data[body + 0x9C:body + 0x9E] = version.to_bytes(2, "big")
    return bytes(data)


def make_elf32(payload, symbol_names=()):
    strtab = b"\0" + b"".join(name.encode("utf-8") + b"\0" for name in symbol_names)
    symtab = bytearray(16)
    offset = 1
    for name in symbol_names:
        symtab.extend(struct.pack("<IIIBBH", offset, 0, 0, 0x12, 0, 1))
        offset += len(name.encode("utf-8")) + 1
    header = bytearray(52)
    header[0:6] = b"\x7fELF\x01\x01"
    payload_off = 52
    str_off = payload_off + len(payload)
    sym_off = str_off + len(strtab)
    sh_off = sym_off + len(symtab)
    struct.pack_into("<I", header, 32, sh_off)
    struct.pack_into("<HH", header, 46, 40, 3)
    sh_null = struct.pack("<10I", *([0] * 10))
    sh_str = struct.pack("<10I", 0, 3, 0, 0, str_off, len(strtab), 0, 0, 1, 0)
    sh_sym = struct.pack("<10I", 0, 2, 0, 0, sym_off, len(symtab), 1, 1, 4, 16)
    return bytes(header) + payload + strtab + bytes(symtab) + sh_null + sh_str + sh_sym


def make_stripped_elf32(payload, with_sections=True):
    header = bytearray(52)
    header[0:6] = b"\x7fELF\x01\x01"
    if not with_sections:
        return bytes(header) + payload
    sh_off = 52 + len(payload)
    struct.pack_into("<I", header, 32, sh_off)
    struct.pack_into("<HH", header, 46, 40, 2)
    sh_null = struct.pack("<10I", *([0] * 10))
    sh_prog = struct.pack("<10I", 0, 1, 0, 0, 52, len(payload), 0, 0, 1, 0)
    return bytes(header) + payload + sh_null + sh_prog


def make_release(version="v1.2.3", commit=COMMIT, draft=True, names=None, number=7):
    names = release_package.release_asset_names(version) + ["SHA256SUMS"] if names is None else names
    return {"id": number, "tag_name": version, "draft": draft, "target_commitish": commit,
            "assets": [{"id": 100 + index, "name": name} for index, name in enumerate(names)]}


def sample_notices():
    with tempfile.TemporaryDirectory(prefix="gtasa-test-mbedtls-") as tmpdir:
        mbedtls = Path(tmpdir) / "LICENSE"
        mbedtls.write_text("Mbed TLS test license text\n", encoding="utf-8")
        return release_package.build_notices(ROOT, mbedtls).encode("utf-8")


class ReleasePackageTests(unittest.TestCase):
    """Run the tool on a temporary checkout with its own VERSION and tags."""

    def setUp(self):
        temporary = tempfile.TemporaryDirectory(prefix="release-package-")
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name) / "repo"
        self.package = Path(temporary.name) / "dist"
        self.releases = Path(temporary.name) / "releases.jsonl"
        self.assets = Path(temporary.name) / "assets.txt"
        (self.root / "port" / "3ds").mkdir(parents=True)
        self.git("init", "-q")
        self.commit("1.2.3")

    def git(self, *arguments):
        environment = {**os.environ, "GIT_AUTHOR_NAME": "Test", "GIT_AUTHOR_EMAIL": "test@example.com",
                       "GIT_COMMITTER_NAME": "Test", "GIT_COMMITTER_EMAIL": "test@example.com"}
        return subprocess.run(["git", *arguments], cwd=self.root, check=True, capture_output=True, text=True,
                              env=environment).stdout.strip()

    def commit(self, version, notes=None):
        if notes is not None:
            (self.root / ".github").mkdir(exist_ok=True)
            (self.root / ".github" / "release-notes.md").write_bytes(notes)
        (self.root / "port" / "3ds" / "VERSION").write_text(version + "\n", encoding="utf-8")
        self.git("add", "-A")
        self.git("commit", "-q", "--allow-empty", "-m", "chore: set version")
        return self.git("rev-parse", "HEAD")

    def run_tool(self, *arguments):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = release_package.main(["--root", str(self.root), *map(str, arguments)])
        return code, out.getvalue(), err.getvalue()

    def refused(self, *arguments):
        code, out, err = self.run_tool(*arguments)
        self.assertEqual((code, out), (1, ""))
        self.assertTrue(err.startswith("::error::"), err)
        return err

    def candidate(self, releases, *extra, version="v1.2.3"):
        self.releases.write_text("".join(json.dumps(release) + "\n" for release in releases), encoding="utf-8")
        return ("candidate", "--releases", self.releases, "--version", version, "--commit", COMMIT, *extra)

    def build(
        self,
        version="1.2.3",
        title=1 << 10 | 2 << 4 | 3,
        commit=COMMIT[:9],
        name="v1.2.3",
        config=release_package.PRODUCTION_CONFIG,
        extra_elf=b"",
        extra_map=b"",
        notices=None,
    ):
        self.package.mkdir(exist_ok=True)
        cia, qr, elf, link_map = release_package.package_names(name)
        notices_bytes = sample_notices() if notices is None else notices
        elf_bytes = b"\x7fELF\0" + version.encode() + b"\0" + commit.encode() + b"\0"
        if config is not None:
            elf_bytes += config.encode() + b"\0"
        elf_bytes += extra_elf
        contents = {
            cia: make_cia(title),
            qr: b"png",
            link_map: b"map\n" + extra_map,
            elf: elf_bytes,
            release_package.NOTICES_NAME: notices_bytes,
        }
        for file_name, data in contents.items():
            (self.package / file_name).write_bytes(data)
        self.write_sums(contents)
        return ("verify", "--dir", self.package, "--version", name, "--commit", COMMIT)

    def write_sums(self, contents):
        lines = [f"{hashlib.sha256(data).hexdigest()}  {name}\n" for name, data in contents.items()]
        (self.package / "SHA256SUMS").write_text("".join(lines), encoding="utf-8")

    def test_a_tag_that_equals_the_version_file_is_released(self):
        head = self.git("rev-parse", "HEAD")
        self.git("tag", "v1.2.3")
        self.assertEqual(self.run_tool("version", "--tag", "v1.2.3"),
                         (0, f"version=v1.2.3\ncommit={head}\ndraft=false\nprevious=\n", ""))

    def test_a_tag_that_differs_from_the_version_file_is_refused(self):
        for tag in ("v1.2.4", "1.2.3", "v1.2.3-rc.1", "v1.2.3 ", "vtest"):
            self.assertIn("does not match", self.refused("version", "--tag", tag))

    def test_a_candidate_takes_its_version_from_the_file(self):
        head = self.git("rev-parse", "HEAD")
        self.assertEqual(self.run_tool("version", "--tag", ""),
                         (0, f"version=v1.2.3\ncommit={head}\ndraft=true\nprevious=\n", ""))

    def test_a_candidate_of_a_tagged_version_is_refused(self):
        self.git("tag", "v1.2.3")
        self.assertIn("already tagged", self.refused("version"))

    def test_an_invalid_version_file_is_refused(self):
        for text in ("1.2", "01.2.3", "1.2.3+build", "1.2.3-", "v1.2.3", ""):
            self.commit(text)
            self.assertIn("expected MAJOR.MINOR.PATCH", self.refused("version"))

    def test_the_draft_of_the_version_and_commit_is_found(self):
        release = make_release()
        code, out, err = self.run_tool(*self.candidate([make_release("v1.2.2", number=6), release],
                                                       "--assets", self.assets))
        self.assertEqual((code, out, err), (0, "found=true\nrelease_id=7\n", ""))
        self.assertEqual(self.assets.read_text(encoding="utf-8").splitlines(),
                         [f"{asset['id']} {asset['name']}" for asset in release["assets"]])

    def test_no_release_of_the_version_reports_none(self):
        for extra in ((), ("--new",)):
            for releases in ([], [make_release("v1.2.2", draft=False)]):
                self.assertEqual(self.run_tool(*self.candidate(releases, *extra)), (0, "found=false\nrelease_id=\n", ""))

    def test_an_unfit_draft_is_refused_instead_of_rebuilt(self):
        names = release_package.release_asset_names("v1.2.3") + ["SHA256SUMS"]
        for releases, reason in (
            ([make_release(commit=OTHER_COMMIT)], "was built from"),
            ([make_release(commit="main")], "was built from"),
            ([make_release(draft=False)], "already published"),
            ([make_release(), make_release(number=8)], "2 releases"),
            ([make_release(names=names[:-1])], "expected"),
            ([make_release(names=names + ["extra.bin"])], "expected"),
        ):
            self.assertIn(reason, self.refused(*self.candidate(releases)))

    def test_a_new_candidate_does_not_replace_a_release_of_its_version(self):
        for release in (make_release(), make_release(commit=OTHER_COMMIT), make_release(draft=False)):
            self.assertIn("exists already", self.refused(*self.candidate([release], "--new")))

    def test_a_draft_named_after_another_version_is_refused(self):
        self.assertIn("does not match", self.refused(*self.candidate([make_release("v1.3.0")], version="v1.3.0")))
        self.assertIn("does not match", self.refused(*self.build(version="1.3.0", title=1 << 10 | 3 << 4, name="v1.3.0")))

    def test_a_complete_package_passes(self):
        self.assertEqual(self.run_tool(*self.build()), (0, f"OK: v1.2.3 from {COMMIT}\n", ""))

    def test_a_suffix_is_part_of_the_embedded_version(self):
        self.commit("1.2.3-rc.1")
        self.assertEqual(self.run_tool(*self.build(version="1.2.3-rc.1", name="v1.2.3-rc.1"))[0], 0)
        self.assertIn("does not embed version", self.refused(*self.build(name="v1.2.3-rc.1")))

    def test_a_package_of_another_version_or_commit_is_refused(self):
        for changes, reason in (
            ({"title": 1 << 10 | 3}, "title version"),
            ({"version": "1.2.2"}, "does not embed version"),
            ({"version": "1.2.3-rc.1"}, "does not embed version"),
            ({"commit": OTHER_COMMIT[:9]}, "was not built from commit"),
            ({"commit": COMMIT[:9] + "+"}, "was not built from commit"),
        ):
            self.assertIn(reason, self.refused(*self.build(**changes)))

    def test_a_damaged_package_is_refused(self):
        arguments = self.build()
        cia = self.package / "gtasa-3ds-v1.2.3.cia"
        cia.write_bytes(cia.read_bytes() + b"x")
        self.assertIn("does not match SHA256SUMS", self.refused(*arguments))
        self.build()
        (self.package / "gtasa-3ds-v1.2.3.map").unlink()
        self.assertIn("the package holds", self.refused(*arguments))
        self.build()
        self.write_sums({"gtasa-3ds-v1.2.3.cia": cia.read_bytes()})
        self.assertIn("SHA256SUMS lists", self.refused(*arguments))
        self.build()
        cia.write_bytes(b"")
        self.write_sums({name: (self.package / name).read_bytes() for name in release_package.release_asset_names("v1.2.3")})
        self.assertIn("is empty", self.refused(*arguments))

    def test_a_non_production_or_test_tainted_package_is_refused(self):
        self.assertIn("production build configuration", self.refused(*self.build(config=None)))
        self.assertIn(
            "production build configuration",
            self.refused(*self.build(config="gtasa-cfg:lto=0,harness=1,counters=1,diag=1,reports=1,grant=0,rdebug=0")),
        )
        self.assertIn("forbidden test symbol", self.refused(*self.build(extra_elf=b"PortTestHarnessInit")))
        self.assertIn("forbidden test symbol", self.refused(*self.build(extra_map=b"test_harness_3ds.cpp.o")))
        self.assertIn("is empty", self.refused(*self.build(notices=b"")))
        self.assertIn("missing section", self.refused(*self.build(notices=b"incomplete notices\n")))

        # Real ELF32 symbol tables catch linked test symbols while ignoring debug strings.
        payload = (
            b"1.2.3\0" + COMMIT[:9].encode() + b"\0" + release_package.PRODUCTION_CONFIG.encode() + b"\0"
            + b"PortTestHarnessInit\0"
        )
        arguments = self.build()
        elf_path = self.package / "gtasa-3ds-v1.2.3.elf"
        elf_path.write_bytes(make_elf32(payload, symbol_names=()))
        self.write_sums({name: (self.package / name).read_bytes() for name in release_package.release_asset_names("v1.2.3")})
        self.assertEqual(self.run_tool(*arguments)[0], 0)
        elf_path.write_bytes(make_elf32(payload, symbol_names=("_Z19PortTestHarnessInitv",)))
        self.write_sums({name: (self.package / name).read_bytes() for name in release_package.release_asset_names("v1.2.3")})
        self.assertIn("forbidden test symbol", self.refused(*arguments))

        # Stripped ELFs without symbol tables fall back to raw-byte marker scanning.
        for with_sections in (True, False):
            stripped_tainted = make_stripped_elf32(payload, with_sections=with_sections)
            self.assertIsNone(release_package.elf32_symbol_names(stripped_tainted))
            elf_path.write_bytes(stripped_tainted)
            self.write_sums({name: (self.package / name).read_bytes() for name in release_package.release_asset_names("v1.2.3")})
            self.assertIn("forbidden test symbol", self.refused(*arguments))
            clean_payload = b"1.2.3\0" + COMMIT[:9].encode() + b"\0" + release_package.PRODUCTION_CONFIG.encode() + b"\0"
            elf_path.write_bytes(make_stripped_elf32(clean_payload, with_sections=with_sections))
            self.write_sums({name: (self.package / name).read_bytes() for name in release_package.release_asset_names("v1.2.3")})
            self.assertEqual(self.run_tool(*arguments)[0], 0)

    def test_notices_command_builds_deterministic_complete_file(self):
        mbedtls = Path(self.releases).with_name("mbedtls-LICENSE")
        mbedtls.write_text("Apache License 2.0 sample\n", encoding="utf-8")
        out_a = Path(self.releases).with_name("notices-a.txt")
        out_b = Path(self.releases).with_name("notices-b.txt")
        for target in (out_a, out_b):
            out, err = io.StringIO(), io.StringIO()
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                code = release_package.main(
                    ["--root", str(ROOT), "notices", "--out", str(target), "--mbedtls-license", str(mbedtls)]
                )
            self.assertEqual((code, err.getvalue()), (0, ""))
            self.assertIn("OK:", out.getvalue())
        text_a = out_a.read_bytes()
        self.assertEqual(text_a, out_b.read_bytes())
        decoded = text_a.decode("utf-8")
        for needle in (
            "Cellenseres",
            "Xiph.org Foundation",
            "Jean-loup Gailly",
            "Glenn Randers-Pehrson",
            "Independent JPEG Group",
            "David Reid",
            "Rich Geldreich",
            "Adrian Zdanowicz (Silent)",
            "Apache License 2.0 sample",
            "libctru",
            "citro3d",
            "newlib",
        ):
            self.assertIn(needle, decoded)
        missing = Path(self.releases).with_name("missing-LICENSE")
        with contextlib.redirect_stderr(io.StringIO()) as err:
            code = release_package.main(
                ["--root", str(ROOT), "notices", "--out", str(out_a), "--mbedtls-license", str(missing)]
            )
        self.assertEqual(code, 1)
        self.assertIn("licence file is missing", err.getvalue())

    def test_workflow_pins_toolchain_upgrades_mbedtls_and_guards_untested_tags(self):
        workflow = (ROOT / ".github" / "workflows" / "release.yml").read_text(encoding="utf-8")
        self.assertNotIn("devkitpro/devkitarm:latest", workflow)
        self.assertRegex(workflow, r"DEVKITARM_IMAGE:\s+devkitpro/devkitarm:\d{8}@sha256:[0-9a-f]{64}")
        self.assertNotIn("mbedtls-2.28.8", workflow)
        self.assertIn("mbedtls-3.6.8.tar.bz2", workflow)
        self.assertIn("mbedtls_config.h", workflow)
        self.assertIn("unset MBEDTLS_NET_C", workflow)
        self.assertIn("unset MBEDTLS_SSL_PROTO_TLS1_3", workflow)
        self.assertIn("publish_untested_tag", workflow)
        self.assertIn('if [ "$ALLOW_UNTESTED" != "true" ]; then', workflow)
        self.assertIn("THIRD-PARTY-NOTICES.txt", workflow)
        self.assertIn("release-package.py notices", workflow)

    def test_the_previous_release_is_the_highest_lower_version(self):
        for tag in ("v1.2.0", "v1.2.10", "v1.3.0", "v0.9.9", "v1.2.3-rc.2", "v1.2.3-rc.10", "v1.2.3-beta", "vtest"):
            self.git("tag", tag)
        self.assertIn("\nprevious=v1.2.3-rc.10\n", self.run_tool("version")[1])
        self.assertEqual(release_package.earlier_tags(self.root, "v1.2.3"),
                         ["v1.2.3-rc.10", "v1.2.3-rc.2", "v1.2.3-beta", "v1.2.0", "v0.9.9"])

    def test_the_previous_release_may_be_on_a_side_branch(self):
        self.git("tag", "v1.2.1")
        self.git("checkout", "-q", "-b", "side")
        self.commit("1.2.2", b"- side\n")
        self.git("tag", "v1.2.2")
        self.git("checkout", "-q", "-")
        self.assertIn("\nprevious=v1.2.2\n", self.run_tool("version")[1])
        self.commit("1.2.3", b"- side\n")
        self.assertIn("still holds the notes of v1.2.2", self.refused("notes", "--version", "v1.2.3"))

    def test_unchanged_notes_are_refused(self):
        self.commit("1.2.1", b"- first\n")
        self.git("tag", "v1.2.1")
        self.commit("1.2.2", b"- second\n")
        self.git("tag", "v1.2.2")
        for notes, tag in ((b"- second\n", "v1.2.2"), (b"- first\n", "v1.2.1")):
            self.commit("1.2.3", notes)
            self.assertIn(f"still holds the notes of {tag}", self.refused("notes", "--version", "v1.2.3"))
        self.commit("1.2.3", b"- third\n")
        self.git("tag", "v1.2.3")
        self.assertEqual(self.run_tool("notes", "--version", "v1.2.3"), (0, "OK: .github/release-notes.md\n", ""))

    def test_missing_notes_are_refused(self):
        self.assertIn("release-notes.md", self.refused("notes", "--version", "v1.2.3"))

    def test_notes_outside_the_panel_limits_are_refused(self):
        longest = b"- " + b"x" * 44
        self.assertEqual(release_package.notes_problems(b"\n".join([longest] * 6)), [])
        self.assertEqual(release_package.notes_problems(b"- a\n" * 7), [])
        for notes, reason in (
            (b"- a\n" * 8, "8 lines"),
            (longest + b"x\n", "line 1 has 47 characters"),
            (longest + b"\n" + b"\n".join([longest] * 6), "328 bytes"),
            ("- caf\u00e9\n".encode(), "line 1 is not plain ASCII"),
            (b"- a\tb\n", "line 1 is not plain ASCII"),
            (b"- a\r\n", "line 1 is not"),
            (b"# Title\n- a\n", "line 1 is not a '- ' bullet"),
            (b"- a\n\n- b\n", "line 2 is not a '- ' bullet"),
            (b"- a\n\n", "line 2 is not a '- ' bullet"),
            (b"- a\n  b\n", "line 2 is not a '- ' bullet"),
            (b"- \n", "line 1 is not a '- ' bullet"),
            (b"", "line 1 is not a '- ' bullet"),
        ):
            self.assertIn(reason, "; ".join(release_package.notes_problems(notes)), notes)

    def test_the_committed_notes_fit_the_updater_panel(self):
        notes = (ROOT / ".github" / "release-notes.md").read_bytes()
        self.assertEqual(release_package.notes_problems(notes), [])

    def test_the_title_version_is_the_release_version(self):
        text = (ROOT / "port" / "3ds" / "CMakeLists.txt").read_text(encoding="utf-8")
        self.assertIn("set(GTASA_CIA_MAJOR ${GTASA_SEMVER_MAJOR})", text)
        self.assertIn("set(GTASA_CIA_MINOR ${GTASA_SEMVER_MINOR})", text)
        self.assertIn("gtasa-3ds-link.cia ${GTASA_CIA_MAJOR}.${GTASA_CIA_MINOR}.${GTASA_CIA_MICRO}", text)
        numbers = [release_package.title_version(name) for name in ("v1.0.0", "v1.0.1", "v1.1.0", "v1.2.3-rc.1", "v2.0.0")]
        self.assertEqual(numbers, [0x400, 0x401, 0x410, 0x423, 0x800])
        for name in ("v64.0.0", "v1.64.0", "v1.0.16"):
            with self.assertRaises(release_package.ReleaseError):
                release_package.title_version(name)

    def test_a_ticket_with_another_version_is_refused(self):
        arguments = self.build()
        path = self.package / "gtasa-3ds-v1.2.3.cia"
        path.write_bytes(make_cia(0x423, ticket_version=0x403))
        self.write_sums({name: (self.package / name).read_bytes() for name in release_package.release_asset_names("v1.2.3")})
        self.assertIn("in its ticket", self.refused(*arguments))

    def test_the_version_tool_changes_both_numbers_and_nothing_else(self):
        tool = release_package.CIA_VERSION
        path = Path(self.releases).with_name("package.cia")
        path.write_bytes(make_cia(0x403))
        self.assertEqual(tool.main([str(path), "1.2.3"]), 0)
        self.assertEqual(path.read_bytes(), make_cia(0x423))
        before = path.read_bytes()
        for text in ("1.2", "1.2.16", "64.0.0", "01.0.0", "v1.0.0"):
            with contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(tool.main([str(path), text]), 1)
        path.write_bytes(b"not a package")
        with contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(tool.main([str(path), "1.2.3"]), 1)
        self.assertEqual(path.read_bytes(), b"not a package")
        self.assertEqual(before, make_cia(0x423))


if __name__ == "__main__":
    unittest.main()
