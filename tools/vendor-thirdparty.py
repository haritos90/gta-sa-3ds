#!/usr/bin/env python3
"""Re-creates a library of thirdparty/ from its upstream release and diffs it, or writes it there with --update.

usage: vendor-thirdparty.py [--update] <tarball>...

Maintenance only: the build compiles zlib, libpng and libjpeg (and the other libraries below) from the files committed under thirdparty/ and downloads
nothing of them (docs/third-party.md). Each tarball is a release named below, downloaded by hand from its URL: it's
told apart by its sha256, so any other file is refused. The files the build uses, the headers they include and the
licence are read out of it as data, by name, and compared with thirdparty/<folder>/ (VENDOR.md aside): a file that
differs, is missing or is there but isn't taken is named, and the exit status is 1. --update writes them over the
folder instead, keeping its VENDOR.md. Nothing of a tarball is run or unpacked elsewhere, and the folders hold
upstream's files only: our changes are thirdparty/patches/<folder>/, which tools/libsource.py applies into the
checked-in copies the builds compile, thirdparty/prepared/<folder>/.
"""
import hashlib
import os
import sys
import tarfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
THIRDPARTY = os.path.join(ROOT, "thirdparty")
KEPT = "VENDOR.md"

# by the release's sha256: its folder of thirdparty/, where it comes from, and the files taken (paths in the release,
# below its top folder): the sources tools/libraries/<library>.csv has members of, the headers they include, the
# licence
RELEASES = {
    "cae5847bc0e1cf113d3f70d037400da3e47c2e2b7b1c96b0b08447a5fbb906f4": (
        "zlib-1.1.3", "https://zlib.net/fossils/zlib-1.1.3.tar.gz",
        "README adler32.c crc32.c deflate.c infblock.c infcodes.c inffast.c inflate.c inftrees.c infutil.c trees.c "
        "zutil.c deflate.h infblock.h infcodes.h inffast.h inffixed.h inftrees.h infutil.h trees.h zconf.h zlib.h zutil.h"),
    "e2ba46d58e7a1a7034d01a27da8ac1d189ae3fb233dbf06f0cf00e4d5d33645f": (
        "libpng-1.0.12",
        "https://downloads.sourceforge.net/project/libpng/libpng10/older-releases/1.0.12/libpng-1.0.12.tar.gz",
        "LICENSE png.c pngerror.c pngget.c pngmem.c pngread.c pngrio.c pngrtran.c pngrutil.c pngset.c pngtrans.c "
        "pngwio.c pngwrite.c pngwtran.c pngwutil.c png.h pngconf.h"),
    "75c3ec241e9996504fe02a9ed4d12f16b74ade713972f3db9e65ce95cd27e35d": (
        "jpeg-6b", "https://www.ijg.org/files/jpegsrc.v6b.tar.gz",
        "README jcapimin.c jcapistd.c jccoefct.c jccolor.c jcdctmgr.c jchuff.c jcinit.c jcmainct.c jcmarker.c "
        "jcmaster.c jcomapi.c jcparam.c jcprepct.c jcsample.c jctrans.c jdapimin.c jdapistd.c jdatadst.c jdatasrc.c "
        "jdcoefct.c jdcolor.c jddctmgr.c jdhuff.c jdinput.c jdmainct.c jdmarker.c jdmaster.c jdpostct.c jdsample.c "
        "jdtrans.c jerror.c jfdctflt.c jidctflt.c jmemmgr.c jmemnobs.c jutils.c jchuff.h jdct.h jdhuff.h jerror.h "
        "jinclude.h jmemsys.h jmorecfg.h jpegint.h jpeglib.h jversion.h"),
    # the SecuROM pass's disassembler (tools/securom/securom.c, #4822): capstone's C library, the x86 disassembler only
    # (CAPSTONE_HAS_X86, Intel syntax), the files its x86 build compiles and includes; cl 13 builds it from
    # thirdparty/prepared/ with thirdparty/patches/capstone-5.0.9/'s C89 changes
    "1b70351879f6998998ebcbe09bd5f3c5e27127e985af14722cbe52c11c35178e": (
        "capstone-5.0.9", "https://github.com/capstone-engine/capstone/releases/download/5.0.9/capstone-5.0.9.tar.xz",
        "LICENSE.TXT LICENSE_LLVM.TXT MCInst.c MCInst.h MCInstrDesc.c MCInstrDesc.h MCRegisterInfo.c "
        "MCRegisterInfo.h Mapping.c Mapping.h SStream.c SStream.h arch/AArch64/AArch64Module.h "
        "arch/ARM/ARMModule.h arch/BPF/BPFModule.h arch/EVM/EVMModule.h arch/M680X/M680XModule.h "
        "arch/M68K/M68KModule.h arch/MOS65XX/MOS65XXModule.h arch/Mips/MipsModule.h arch/PowerPC/PPCModule.h "
        "arch/RISCV/RISCVModule.h arch/SH/SHModule.h arch/Sparc/SparcModule.h arch/SystemZ/SystemZModule.h "
        "arch/TMS320C64x/TMS320C64xModule.h arch/TriCore/TriCoreModule.h arch/WASM/WASMModule.h "
        "arch/X86/X86BaseInfo.h arch/X86/X86Disassembler.c arch/X86/X86Disassembler.h "
        "arch/X86/X86DisassemblerDecoder.c arch/X86/X86DisassemblerDecoder.h "
        "arch/X86/X86DisassemblerDecoderCommon.h arch/X86/X86GenAsmWriter1.inc "
        "arch/X86/X86GenDisassemblerTables.inc arch/X86/X86GenDisassemblerTables2.inc "
        "arch/X86/X86GenInstrInfo.inc arch/X86/X86GenRegisterInfo.inc arch/X86/X86GenRegisterName1.inc "
        "arch/X86/X86ImmSize.inc arch/X86/X86InstPrinter.h arch/X86/X86InstPrinterCommon.c "
        "arch/X86/X86InstPrinterCommon.h arch/X86/X86IntelInstPrinter.c arch/X86/X86Lookup16.inc "
        "arch/X86/X86Mapping.c arch/X86/X86Mapping.h arch/X86/X86MappingInsn.inc arch/X86/X86MappingInsnName.inc "
        "arch/X86/X86MappingInsnOp.inc arch/X86/X86MappingReg.inc arch/X86/X86Module.c arch/X86/X86Module.h "
        "arch/XCore/XCoreModule.h cs.c cs_priv.h include/capstone/arm.h include/capstone/arm64.h "
        "include/capstone/bpf.h include/capstone/capstone.h include/capstone/evm.h include/capstone/m680x.h "
        "include/capstone/m68k.h include/capstone/mips.h include/capstone/mos65xx.h include/capstone/platform.h "
        "include/capstone/ppc.h include/capstone/riscv.h include/capstone/sh.h include/capstone/sparc.h "
        "include/capstone/systemz.h include/capstone/tms320c64x.h include/capstone/tricore.h "
        "include/capstone/wasm.h include/capstone/x86.h include/capstone/xcore.h utils.c utils.h"),
    # the IDE projects' Normal configuration (#4835): Ogg Vorbis as static libraries, for Win32 and x64 (the game's
    # own 1.0.1 SDK is 32-bit DLLs). Decoding only: libvorbis's encoder (vorbisenc.c, its modes/ and books/) is left
    # out, as is everything that isn't the library
    "83e6704730683d004d20e21b8f7f55dcb3383cdf84c0daedf30bde175f774638": (
        "libogg-1.3.6", "https://downloads.xiph.org/releases/ogg/libogg-1.3.6.tar.gz",
        "COPYING src/bitwise.c src/framing.c src/crctable.h include/ogg/ogg.h include/ogg/os_types.h"),
    "0e982409a9c3fc82ee06e08205b1355e5c6aa4c36bca58146ef399621b0ce5ab": (
        "libvorbis-1.3.7", "https://downloads.xiph.org/releases/vorbis/libvorbis-1.3.7.tar.gz",
        "COPYING lib/analysis.c lib/bitrate.c lib/block.c lib/codebook.c lib/envelope.c lib/floor0.c lib/floor1.c "
        "lib/info.c lib/lookup.c lib/lpc.c lib/lsp.c lib/mapping0.c lib/mdct.c lib/psy.c lib/registry.c lib/res0.c "
        "lib/sharedbook.c lib/smallft.c lib/synthesis.c lib/vorbisfile.c lib/window.c lib/backends.h lib/bitrate.h "
        "lib/codebook.h lib/codec_internal.h lib/envelope.h lib/highlevel.h lib/lookup.h lib/lookup_data.h lib/lpc.h "
        "lib/lsp.h lib/masking.h lib/mdct.h lib/misc.h lib/os.h lib/psy.h lib/registry.h lib/scales.h lib/smallft.h "
        "lib/window.h include/vorbis/codec.h include/vorbis/vorbisfile.h"),
    # the ports' logging thread (port/linux/platform/portlog.cpp, #5733): fmtlog, header-only, and the {fmt} it's built
    # on (the version fmtlog 2.3.0's submodule pins), the headers fmtlog's header-only build includes. GitHub's
    # archives of the release tags (fmtlog 308b2317, fmt 9cf9f38e)
    "67cd23ea86ccc359693e2ce1ba8d1bab533c02d743c09b15f3131102d0c2fc1c": (
        "fmt-11.1.3", "https://github.com/fmtlib/fmt/archive/refs/tags/11.1.3.tar.gz",
        "LICENSE include/fmt/base.h include/fmt/format.h include/fmt/format-inl.h"),
    "769dee37a6375e2c4784c936c7191aaa755e669ef9ed311c412153305878ba56": (
        "fmtlog-2.3.0", "https://github.com/MengRao/fmtlog/archive/refs/tags/v2.3.0.tar.gz",
        "LICENSE fmtlog.h fmtlog-inl.h"),
}


def taken(path):
    """The release's files the folder has, by path, and the folder: read as data, nothing is extracted."""
    with open(path, "rb") as f:
        digest = hashlib.sha256(f.read()).hexdigest()
    if digest not in RELEASES:
        sys.exit(f"{path} isn't one of the releases thirdparty/ has (its sha256 is {digest}): "
                 + ", ".join(url for _, url, _ in RELEASES.values()))
    folder, _, names = RELEASES[digest]
    wanted = names.split()
    files = {}
    with tarfile.open(path, "r:*") as archive:
        for member in archive.getmembers():
            name = member.name.split("/", 1)[-1] if "/" in member.name else ""
            if member.isfile() and name in wanted:
                if name in files:
                    sys.exit(f"{path} has {name} twice")
                files[name] = archive.extractfile(member).read()
    missing = [name for name in wanted if name not in files]
    if missing:
        sys.exit(f"{path} has no {missing[0]}")
    return folder, files


def present(folder):
    """The folder's files by path, VENDOR.md aside."""
    found = {}
    for directory, _, names in os.walk(folder):
        for name in names:
            path = os.path.join(directory, name)
            relative = os.path.relpath(path, folder).replace(os.sep, "/")
            if relative != KEPT:
                with open(path, "rb") as f:
                    found[relative] = f.read()
    return found


def main(arguments):
    update = "--update" in arguments
    tarballs = [a for a in arguments if a != "--update"]
    if not tarballs or any(a.startswith("-") for a in tarballs):
        sys.exit(__doc__.split("\n\n")[1])
    status = 0
    for tarball in tarballs:
        folder, files = taken(tarball)
        target = os.path.join(THIRDPARTY, folder)
        if update:
            for name in present(target):
                os.remove(os.path.join(target, name))
            for name, data in sorted(files.items()):
                path = os.path.join(target, *name.split("/"))
                os.makedirs(os.path.dirname(path), exist_ok=True)
                with open(path, "wb") as f:
                    f.write(data)
            print(f"updated thirdparty/{folder}: {len(files)} files")
            continue
        have = present(target)
        differences = [f"{name} differs" for name in sorted(files) if name in have and have[name] != files[name]]
        differences += [f"{name} is missing" for name in sorted(set(files) - set(have))]
        differences += [f"{name} isn't upstream's" for name in sorted(set(have) - set(files))]
        for line in differences:
            print(f"thirdparty/{folder}/{line}")
        if differences:
            status = 1
        else:
            print(f"thirdparty/{folder}: the same {len(files)} files as upstream's")
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
