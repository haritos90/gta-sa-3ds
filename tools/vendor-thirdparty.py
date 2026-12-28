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
    # the vector map and icons (#5977): lunasvg's SVG renderer and the plutovg it bundles, their sources and headers
    # and licences (MIT both; plutovg's ft-* files are FreeType's rasteriser and stroker, FTL.TXT), GitHub's tag archive
    "1abf1472ee6c4d19797916e8cc3c2e4b628e0d81178ffac60bdb0d457e32c690": (
        "lunasvg-3.5.0", "https://github.com/sammycage/lunasvg/archive/refs/tags/v3.5.0.tar.gz",
        "LICENSE include/lunasvg.h source/graphics.cpp source/graphics.h source/lunasvg.cpp source/svgelement.cpp "
        "source/svgelement.h source/svggeometryelement.cpp source/svggeometryelement.h source/svglayoutstate.cpp "
        "source/svglayoutstate.h source/svgpaintelement.cpp source/svgpaintelement.h source/svgparser.cpp "
        "source/svgparserutils.h source/svgproperty.cpp source/svgproperty.h source/svgrenderstate.cpp "
        "source/svgrenderstate.h source/svgtextelement.cpp source/svgtextelement.h plutovg/LICENSE "
        "plutovg/include/plutovg.h plutovg/source/FTL.TXT plutovg/source/plutovg-blend.c "
        "plutovg/source/plutovg-canvas.c plutovg/source/plutovg-font.c plutovg/source/plutovg-ft-math.c "
        "plutovg/source/plutovg-ft-math.h plutovg/source/plutovg-ft-raster.c plutovg/source/plutovg-ft-raster.h "
        "plutovg/source/plutovg-ft-stroker.c plutovg/source/plutovg-ft-stroker.h plutovg/source/plutovg-ft-types.h "
        "plutovg/source/plutovg-matrix.c plutovg/source/plutovg-paint.c plutovg/source/plutovg-path.c "
        "plutovg/source/plutovg-private.h plutovg/source/plutovg-rasterize.c "
        "plutovg/source/plutovg-stb-image-write.h plutovg/source/plutovg-stb-image.h "
        "plutovg/source/plutovg-stb-truetype.h plutovg/source/plutovg-surface.c plutovg/source/plutovg-utils.h"),
    # the vector fonts (#5865): FreeType's TrueType driver (variable fonts too), its sfnt module and the anti-aliased
    # renderer, the files they compile and include with thirdparty/freetype-config/'s options and module list, and the
    # licence (the FreeType Licence, or GPLv2: docs/FTL.TXT, docs/GPLv2.TXT)
    "36bc4f1cc413335368ee656c42afca65c5a3987e8768cc28cf11ba775e785a5f": (
        "freetype-2.14.3", "https://download.savannah.gnu.org/releases/freetype/freetype-2.14.3.tar.xz",
        "LICENSE.TXT docs/FTL.TXT docs/GPLv2.TXT include/freetype/config/ftconfig.h "
        "include/freetype/config/ftheader.h include/freetype/config/ftoption.h "
        "include/freetype/config/ftstdlib.h include/freetype/config/integer-types.h "
        "include/freetype/config/mac-support.h include/freetype/config/public-macros.h "
        "include/freetype/freetype.h include/freetype/ftadvanc.h include/freetype/ftbdf.h "
        "include/freetype/ftbitmap.h include/freetype/ftcolor.h include/freetype/ftdriver.h "
        "include/freetype/fterrdef.h include/freetype/fterrors.h include/freetype/ftfntfmt.h "
        "include/freetype/ftglyph.h include/freetype/ftgzip.h include/freetype/ftimage.h "
        "include/freetype/ftlcdfil.h include/freetype/ftlist.h include/freetype/ftlogging.h "
        "include/freetype/ftmm.h include/freetype/ftmodapi.h include/freetype/ftmoderr.h "
        "include/freetype/ftoutln.h include/freetype/ftparams.h include/freetype/ftrender.h "
        "include/freetype/ftsizes.h include/freetype/ftsnames.h include/freetype/ftsystem.h "
        "include/freetype/fttrigon.h include/freetype/fttypes.h include/freetype/internal/autohint.h "
        "include/freetype/internal/cffotypes.h include/freetype/internal/cfftypes.h "
        "include/freetype/internal/compiler-macros.h include/freetype/internal/ftcalc.h "
        "include/freetype/internal/ftdebug.h include/freetype/internal/ftdrv.h "
        "include/freetype/internal/ftgloadr.h include/freetype/internal/fthash.h "
        "include/freetype/internal/ftmemory.h include/freetype/internal/ftmmtypes.h "
        "include/freetype/internal/ftobjs.h include/freetype/internal/ftpsprop.h "
        "include/freetype/internal/ftrfork.h include/freetype/internal/ftserv.h "
        "include/freetype/internal/ftstream.h include/freetype/internal/ftvalid.h "
        "include/freetype/internal/psaux.h include/freetype/internal/pshints.h "
        "include/freetype/internal/services/svfntfmt.h include/freetype/internal/services/svgldict.h "
        "include/freetype/internal/services/svkern.h include/freetype/internal/services/svmetric.h "
        "include/freetype/internal/services/svmm.h include/freetype/internal/services/svpostnm.h "
        "include/freetype/internal/services/svprop.h include/freetype/internal/services/svpscmap.h "
        "include/freetype/internal/services/svsfnt.h include/freetype/internal/services/svttcmap.h "
        "include/freetype/internal/services/svtteng.h include/freetype/internal/services/svttglyf.h "
        "include/freetype/internal/sfnt.h include/freetype/internal/svginterface.h "
        "include/freetype/internal/t1types.h include/freetype/internal/tttypes.h "
        "include/freetype/internal/wofftypes.h include/freetype/otsvg.h include/freetype/t1tables.h "
        "include/freetype/ttnameid.h include/freetype/tttables.h include/freetype/tttags.h include/ft2build.h "
        "src/base/ftadvanc.c src/base/ftbase.c src/base/ftbitmap.c src/base/ftbase.h src/base/ftcalc.c src/base/ftcolor.c "
        "src/base/ftdbgmem.c src/base/ftdebug.c src/base/fterrors.c src/base/ftfntfmt.c src/base/ftgloadr.c "
        "src/base/fthash.c src/base/ftinit.c src/base/ftlcdfil.c src/base/ftmac.c src/base/ftmm.c "
        "src/base/ftobjs.c src/base/ftoutln.c src/base/ftpsprop.c src/base/ftrfork.c src/base/ftsnames.c "
        "src/base/ftstream.c src/base/ftsystem.c src/base/fttrigon.c src/base/ftutil.c src/sfnt/pngshim.c "
        "src/sfnt/pngshim.h src/sfnt/sfdriver.c src/sfnt/sfdriver.h src/sfnt/sferrors.h src/sfnt/sfnt.c "
        "src/sfnt/sfobjs.c src/sfnt/sfobjs.h src/sfnt/sfwoff.c src/sfnt/sfwoff.h src/sfnt/sfwoff2.c "
        "src/sfnt/sfwoff2.h src/sfnt/ttbdf.c src/sfnt/ttbdf.h src/sfnt/ttcmap.c src/sfnt/ttcmap.h "
        "src/sfnt/ttcmapc.h src/sfnt/ttcolr.c src/sfnt/ttcpal.c src/sfnt/ttgpos.c src/sfnt/ttgpos.h "
        "src/sfnt/ttkern.c src/sfnt/ttkern.h src/sfnt/ttload.c src/sfnt/ttload.h src/sfnt/ttmtx.c "
        "src/sfnt/ttmtx.h src/sfnt/ttpost.c src/sfnt/ttpost.h src/sfnt/ttsbit.c src/sfnt/ttsbit.h "
        "src/sfnt/ttsvg.c src/sfnt/woff2tags.c src/sfnt/woff2tags.h src/smooth/ftgrays.c src/smooth/ftgrays.h "
        "src/smooth/ftsmerrs.h src/smooth/ftsmooth.c src/smooth/ftsmooth.h src/smooth/smooth.c "
        "src/truetype/truetype.c src/truetype/ttdriver.c src/truetype/ttdriver.h src/truetype/tterrors.h "
        "src/truetype/ttgload.c src/truetype/ttgload.h src/truetype/ttgxvar.c src/truetype/ttgxvar.h "
        "src/truetype/ttinterp.c src/truetype/ttinterp.h src/truetype/ttobjs.c src/truetype/ttobjs.h "
        "src/truetype/ttpload.c src/truetype/ttpload.h"),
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
