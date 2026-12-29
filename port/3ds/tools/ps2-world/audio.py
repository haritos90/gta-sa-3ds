#!/usr/bin/env python3
"""Convert PlayStation 2 audio banks, speech tables, and streams to 3DS native ADPCM form.

usage: audio.py --disc IMAGE --output DIR [--source DIR] [--sfx-packs LIST] [--stream-packs LIST]

Binary Formats
--------------
1. Native Compacted Stream Format ("P2AD", stored inside audio/streams/<PACKNAME>):
   Each track in a stream pack consists of:
   - 8,068 bytes: verbatim unencrypted PS2 tTrackHeader
     (BeatInfoList[1000] of <ii, Streams[8] of <IHh, NumStreams <h, 2B tail pad).
   - 16 bytes: little-endian P2AD header (<4sHHII):
       magic             (4B): b"P2AD"
       sample_rate       (u16): primary stream sample rate in Hz (24000)
       channels          (u16): 2 for stereo, 1 for mono
       total_frames      (u32): total decoded PCM frames = num_blocks * 28
       chunk_adpcm_bytes (u32): 16 (single SPU-ADPCM block alternating L/R)
   - Interleaved unencrypted SPU-ADPCM payload (num_blocks * 16 * channels bytes):
       [16B L block 0][16B R block 0][16B L block 1][16B R block 1]...
   In audio/CONFIG/TrakLkup.dat (<B3xII per entry):
       PackFile   (u8):  stream pack index into StrmPaks.dat
       FileOffset (u32): byte offset of the 8,068-byte tTrackHeader in the pack
       NumBytes   (u32): payload size (16 + interleaved ADPCM bytes), excluding tTrackHeader

2. PS2 Audio Configuration Binary ("PS2A", audio/CONFIG/PS2AUDIO.DAT):
   Little-endian header (32 bytes, <4sIIiiIHHHH):
       magic             (4B):  b"PS2A"
       version           (u32): 1
       flags             (u32): bit 0 = SFX ADPCM (0x01), bit 1 = streams ADPCM (0x02)
       script_null_bank  (i32): PS2 null script bank index (159)
       scanner_bank_base (i32): PS2 first police scanner bank index (357)
       removed_ctx_count (u32): number of valid entries in removed_ctx_ids (<= 16)
       ply_rows          (u16): row count of ply_speech_lookup (107)
       gfd_rows          (u16): row count of gfd_speech_lookup (116)
       ctx_rows          (u16): active row count of speech_context_lookup (354)
       reserved          (u16): 0
   Body sections immediately following byte 32:
       1. removed_ctx_ids       (int16[16], 32B): ascending global IDs, padded with -1
       2. script_banks_lookup   (int32[30], 120B): PS2 gScriptBanksLookup[30]
       3. gen_speech_lookup     (uint8[103 * 209 * 2], 43,054B): PS2 gGenSpeechLookup
       4. ply_speech_lookup     (int16[ply_rows * 20 * 2]): PS2 gPlySpeechLookup
       5. gfd_speech_lookup     (int16[gfd_rows * 18 * 2]): PS2 gGfdSpeechLookup
       6. speech_context_lookup (int16[ctx_rows * 8]): PS2 gSpeechContextLookup
"""

import argparse
import array
from dataclasses import dataclass
import difflib
import json
import math
from pathlib import Path
import re
import struct
import sys

import disc

DEFAULT_GAME_SOURCE_DIR = Path(__file__).resolve().parents[4] / "src" / "Game"

# Stream and P2AD format constants.
P2AD_MAGIC = b"P2AD"
P2AD_HEADER = struct.Struct("<4sHHII")
P2AD_CHUNK_BYTES = 16
P2AD_MIN_SAMPLE_RATE = 8000
P2AD_MAX_SAMPLE_RATE = 48000
ADPCM_BLOCK_BYTES = 16
ADPCM_BLOCK_SAMPLES = 28

TRACK_HEADER_BYTES = 8068
TRACK_BEATS_COUNT = 1000
TRACK_STREAMS_COUNT = 8
TRACK_STREAM_ENTRY = struct.Struct("<IHh")

# Every PS2 stream track uses a fixed 132 KiB disc interleave stride.
DISC_FRAME_STRIDE = 0x21000
DISC_EQ_SKIP = 0x1000
DISC_CHANNEL_CHUNK = 0x10000

TRAK_LOOKUP_ENTRY = struct.Struct("<B3xII")
STRM_PAK_ENTRY = struct.Struct("<9s3xI")
PAK_FILE_ENTRY = struct.Struct("<9s3x10I")
BANK_LOOKUP_ENTRY = struct.Struct("<B3xII")

BANK_HEADER_SOUNDS = 400
BANK_SOUND_ENTRY = struct.Struct("<iiHh")
BANK_HEADER_BYTES = 4 + BANK_HEADER_SOUNDS * BANK_SOUND_ENTRY.size
BANK_SLOT_HEADER = struct.Struct("<IIiihh")
BANK_SLOT_BYTES = BANK_SLOT_HEADER.size + BANK_HEADER_SOUNDS * BANK_SOUND_ENTRY.size
BANK_MAX_SLOTS = 60

EVENT_VOL_SIZE = 45401
COPY_CHUNK_BYTES = 1 << 20

# PS2AUDIO.DAT binary format constants.
PS2A_MAGIC = b"PS2A"
PS2A_VERSION = 1
PS2A_FLAG_SFX_ADPCM = 0x01
PS2A_FLAG_STREAMS_ADPCM = 0x02
PS2A_VALID_FLAGS = PS2A_FLAG_SFX_ADPCM | PS2A_FLAG_STREAMS_ADPCM
PS2A_MAX_BANK_ID = 0x7FFF
PS2A_SCANNER_BANK_SPAN = 5
PS2A_HEADER = struct.Struct("<4sIIiiIHHHH")
PS2A_MAX_REMOVED_CTX = 16
PS2A_PLY_MAX_ROWS = 111
PS2A_GFD_MAX_ROWS = 120
PS2A_CTX_MAX_ROWS = 360

CONTEXT_GLOBAL_PAIN_START = 339
CONTEXT_GLOBAL_PAIN_END = 359
CONTEXT_GLOBAL_END = 360
CONTEXT_EMG_END = 34
CONTEXT_GNG_END = 112
PAIN_SPEECH_ROWS = 22

SCRIPT_BANKS_COUNT = 30
SCRIPT_NULL_SLOTS = (3, 5, 8, 15, 16)
SCANNER_BANK_SOUND_COUNTS = (164, 15, 5, 9, 14, 58)

GEN_SPEECH_ROWS = 103
GEN_SPEECH_VOICES = 209
GEN_VOICE_BANK_START = 429
PLY_SPEECH_VOICES = 20
PLY_VOICE_BANK_START = 690
GFD_SPEECH_VOICES = 18
GFD_VOICE_BANK_START = 411
CTX_COLUMNS = 8

# Single SPU-ADPCM block with zero nibbles and end flag producing 28 silent samples.
SILENT_ADPCM_BLOCK = b"\x00\x01" + b"\x00" * 14
SILENT_SOUND_FREQ = 12000

# Standard Sony SPU2/PSX 5-tap ADPCM prediction filter coefficients scaled by 64.
SPU_ADPCM_FILTERS = (
    (0, 0),
    (60, 0),
    (115, -52),
    (98, -55),
    (122, -60),
)

# Per-bank PS2-to-PC sound index maps for the three differing GENRL banks.
GENRL_REINDEX_SPECS = {
    59: (
        26,
        0,
        (
            *range(0, 3),
            4,
            *range(5, 9),
            None,
            *range(9, 20),
            None,
            None,
            None,
            *range(20, 26),
            3,
            3,
        ),
    ),
    74: (
        12,
        17,
        (*range(0, 12), None, None),
    ),
    143: (
        85,
        5,
        (*range(0, 54), None, *range(54, 77), None, None, None, *range(77, 85)),
    ),
}


class AudioError(Exception):
    """PS2 audio parsing, ELF signature scanning, or conversion failed."""


@dataclass(frozen=True)
class ElfSegment:
    """Loaded ELF32 program segment mapping file offsets to virtual addresses."""

    file_offset: int
    vaddr: int
    file_size: int


@dataclass(frozen=True)
class Ps2AudioConfig:
    """Extracted PS2 audio runtime tables serialized into audio/CONFIG/PS2AUDIO.DAT."""

    flags: int
    script_null_bank: int
    scanner_bank_base: int
    removed_ctx_ids: tuple
    script_banks_lookup: tuple
    gen_speech_lookup: bytes
    ply_rows: int
    ply_speech_lookup: tuple
    gfd_rows: int
    gfd_speech_lookup: tuple
    ctx_rows: int
    speech_context_lookup: tuple


_C_TOKEN_RE = re.compile(
    r'"(?:\\.|[^"\\])*"'
    r"|'(?:\\.|[^'\\])*'"
    r"|//[^\n]*"
    r"|/\*[\s\S]*?\*/"
)


def _strip_c_comments(text):
    """Remove C and C++ comments while preserving string and character literals."""

    def replace(match):
        token = match.group(0)
        if token.startswith("//"):
            return ""
        if token.startswith("/*"):
            return "\n" * token.count("\n") if "\n" in token else " "
        return token

    return _C_TOKEN_RE.sub(replace, text)


def decode_spu_adpcm(data, max_blocks=None, initial_state=(0, 0)):
    """Decode mono Sony SPU2/PSX 16-byte ADPCM blocks into signed 16-bit PCM samples."""
    num_blocks = len(data) // ADPCM_BLOCK_BYTES
    if max_blocks is not None and max_blocks < num_blocks:
        num_blocks = max_blocks
    out = array.array("h")
    old, older = initial_state
    for block_idx in range(num_blocks):
        base = block_idx * ADPCM_BLOCK_BYTES
        # SPU2 terminator blocks mute output and reset predictor history to silence.
        if (
            data[base] == 0x00
            and data[base + 1] == 0x07
            and data[base + 2] in (0x00, 0x77)
            and all(b == data[base + 2] for b in data[base + 3 : base + ADPCM_BLOCK_BYTES])
        ):
            out.extend((0,) * ADPCM_BLOCK_SAMPLES)
            old = 0
            older = 0
            continue
        header = data[base]
        shift = header & 0x0F
        if shift > 12:
            shift = 9
        filt = header >> 4
        f0, f1 = SPU_ADPCM_FILTERS[filt if filt < 5 else 4]
        for byte_val in data[base + 2 : base + ADPCM_BLOCK_BYTES]:
            for nibble in (byte_val & 0x0F, byte_val >> 4):
                if nibble > 7:
                    nibble -= 16
                sample = ((nibble << 12) >> shift) + ((old * f0 + older * f1 + 32) >> 6)
                if sample < -32768:
                    sample = -32768
                elif sample > 32767:
                    sample = 32767
                out.append(sample)
                older = old
                old = sample
    return out


def decode_p2ad_stream(data, start_block=0, max_blocks=None):
    """Parse a P2AD stream payload and decode per-channel 16-bit PCM sample arrays."""
    if len(data) < P2AD_HEADER.size:
        raise AudioError("P2AD payload is shorter than its 16-byte header")
    magic, sample_rate, channels, total_frames, chunk_bytes = P2AD_HEADER.unpack_from(data, 0)
    if magic != P2AD_MAGIC:
        raise AudioError(f"unexpected P2AD magic {magic!r}")
    if not (P2AD_MIN_SAMPLE_RATE <= sample_rate <= P2AD_MAX_SAMPLE_RATE):
        raise AudioError(f"invalid P2AD sample rate {sample_rate}")
    if channels not in (1, 2):
        raise AudioError(f"unsupported P2AD channel count {channels}")
    if chunk_bytes != P2AD_CHUNK_BYTES:
        raise AudioError(f"unsupported P2AD chunk_adpcm_bytes {chunk_bytes}")
    payload = memoryview(data)[P2AD_HEADER.size :]
    stride = ADPCM_BLOCK_BYTES * channels
    if len(payload) % stride != 0:
        raise AudioError(f"P2AD payload size {len(payload)} is not a multiple of block stride {stride}")
    total_blocks = len(payload) // stride
    if total_frames != total_blocks * ADPCM_BLOCK_SAMPLES:
        raise AudioError(
            f"P2AD total_frames {total_frames} does not match {total_blocks * ADPCM_BLOCK_SAMPLES}"
        )
    if start_block < 0 or start_block > total_blocks:
        raise AudioError(f"P2AD start_block {start_block} out of range 0..{total_blocks}")
    if max_blocks is not None and max_blocks < 0:
        raise AudioError(f"negative P2AD max_blocks {max_blocks}")
    end_block = total_blocks if max_blocks is None else min(total_blocks, start_block + max_blocks)

    channel_blocks = [bytearray() for _ in range(channels)]
    for blk in range(start_block, end_block):
        base = blk * stride
        for ch in range(channels):
            off = base + ch * ADPCM_BLOCK_BYTES
            channel_blocks[ch].extend(payload[off : off + ADPCM_BLOCK_BYTES])

    decoded = [decode_spu_adpcm(buf) for buf in channel_blocks]
    return {
        "sample_rate": sample_rate,
        "channels": channels,
        "total_frames": total_frames,
        "chunk_adpcm_bytes": chunk_bytes,
        "pcm": decoded,
    }


def pcm_correlation(samples_a, samples_b, max_lag=40, max_points=4000):
    """Return best normalized cross-correlation and sample lag between two PCM signals."""
    length = min(len(samples_a), len(samples_b))
    if length <= max_lag * 2 + 16:
        max_lag = max(0, min(max_lag, length // 4))
    span = length - max_lag
    if span < 16:
        return 0.0, 0
    step = max(1, span // max_points)
    best_corr = -1.0
    best_lag = 0
    for lag in range(-max_lag, max_lag + 1):
        start = max(0, -lag)
        end = length - max(0, lag)
        sum_a = 0.0
        sum_b = 0.0
        sum_ab = 0.0
        for idx in range(start, end, step):
            va = samples_a[idx]
            vb = samples_b[idx + lag]
            sum_a += va * va
            sum_b += vb * vb
            sum_ab += va * vb
        if sum_a > 0.0 and sum_b > 0.0:
            corr = sum_ab / math.sqrt(sum_a * sum_b)
        else:
            corr = 0.0
        if corr > best_corr:
            best_corr = corr
            best_lag = lag
    return best_corr, best_lag


def parse_system_cnf_boot_file(cnf_bytes):
    """Extract the boot ELF filename relative to the disc root from SYSTEM.CNF."""
    try:
        boot_file, _, _, _ = disc.parse_system_cnf(cnf_bytes)
    except disc.DiscError as error:
        raise AudioError(str(error)) from None
    return boot_file


def parse_elf_segments(elf_bytes):
    """Parse loaded PT_LOAD segments from a little-endian 32-bit PS2 ELF image."""
    if len(elf_bytes) < 52 or elf_bytes[:4] != b"\x7fELF":
        raise AudioError("boot executable is not an ELF binary")
    if elf_bytes[4] != 1 or elf_bytes[5] != 1:
        raise AudioError("boot executable is not a 32-bit little-endian ELF")
    (e_phoff,) = struct.unpack_from("<I", elf_bytes, 28)
    e_phentsize, e_phnum = struct.unpack_from("<HH", elf_bytes, 42)
    if e_phentsize < 32 or e_phoff + e_phentsize * e_phnum > len(elf_bytes):
        raise AudioError("ELF program header table is truncated")
    segments = []
    for idx in range(e_phnum):
        p_type, p_offset, p_vaddr, _, p_filesz, _, _, _ = struct.unpack_from(
            "<8I", elf_bytes, e_phoff + idx * e_phentsize
        )
        if p_type == 1 and p_filesz > 0:
            if p_offset + p_filesz > len(elf_bytes):
                raise AudioError(f"ELF segment {idx} extends past end of file")
            segments.append(ElfSegment(p_offset, p_vaddr, p_filesz))
    if not segments:
        raise AudioError("ELF contains no loaded PT_LOAD segments")
    return segments


def file_offset_to_va(segments, file_offset):
    """Convert an ELF file offset to its loaded virtual address."""
    for seg in segments:
        if seg.file_offset <= file_offset < seg.file_offset + seg.file_size:
            return seg.vaddr + (file_offset - seg.file_offset)
    raise AudioError(f"file offset 0x{file_offset:x} does not fall in any ELF segment")


def va_to_file_offset(segments, vaddr):
    """Convert a loaded ELF virtual address to its file offset, or return None."""
    for seg in segments:
        if seg.vaddr <= vaddr < seg.vaddr + seg.file_size:
            return seg.file_offset + (vaddr - seg.vaddr)
    return None


def _sign_extend_16(value):
    return value - 0x10000 if value >= 0x8000 else value


def _find_unique(data, pattern, label):
    first = data.find(pattern)
    if first < 0:
        raise AudioError(f"signature for {label} was not found")
    second = data.find(pattern, first + 1)
    if second >= 0:
        raise AudioError(f"signature for {label} matched multiple locations (0x{first:x}, 0x{second:x})")
    return first


def scan_script_banks_and_null(elf_bytes, segments, script_bank_range=None):
    """Scan MIPS code for GetBankAndSoundFromScriptSlotAudioEvent to locate script bank tables."""
    matches = []
    for seg in segments:
        word_count = seg.file_size // 4
        if word_count < 32:
            continue
        words = struct.unpack_from(f"<{word_count}I", elf_bytes, seg.file_offset)
        for idx in range(word_count - 24):
            w0 = words[idx]
            # Match slti $at, reg_ev, 1800 followed shortly by slti $at, reg_ev, 2000.
            if (w0 >> 26) != 0x0A or (w0 & 0xFFFF) != 1800:
                continue
            reg_ev = (w0 >> 21) & 31
            idx_2000 = None
            for k in range(2, 14):
                wk = words[idx + k]
                if (wk >> 26) == 0x0A and ((wk >> 21) & 31) == reg_ev and (wk & 0xFFFF) == 2000:
                    idx_2000 = idx + k
                    break
            if idx_2000 is None:
                continue

            # Resolve folded address (&gScriptBanksLookup[-1800]) from lui + addiu.
            table_va = None
            addiu_idx = None
            for k in range(idx_2000 + 1, min(word_count - 4, idx_2000 + 10)):
                wl = words[k]
                if (wl >> 26) != 0x0F:
                    continue
                reg_ptr = (wl >> 16) & 31
                hi = wl & 0xFFFF
                for m in range(k + 1, min(word_count - 2, k + 6)):
                    wa = words[m]
                    if (wa >> 26) == 0x09 and ((wa >> 21) & 31) == reg_ptr:
                        lo = _sign_extend_16(wa & 0xFFFF)
                        folded_va = ((hi << 16) + lo) & 0xFFFFFFFF
                        table_va = (folded_va + 1800 * 4) & 0xFFFFFFFF
                        addiu_idx = m
                        break
                if table_va is not None:
                    break
            if table_va is None:
                continue

            # Find ori reg, $zero, 0xffff followed by addiu reg, $zero, script_null_bank.
            null_bank = None
            for k in range(addiu_idx + 1, min(word_count - 2, addiu_idx + 24)):
                wf = words[k]
                if (wf >> 26) == 0x0D and ((wf >> 21) & 31) == 0 and (wf & 0xFFFF) == 0xFFFF:
                    for m in range(k + 1, min(word_count, k + 8)):
                        wn = words[m]
                        if (wn >> 26) == 0x09 and ((wn >> 21) & 31) == 0:
                            cand = _sign_extend_16(wn & 0xFFFF)
                            if 0 <= cand < 1000:
                                null_bank = cand
                                break
                    if null_bank is not None:
                        break
            if null_bank is None:
                continue

            table_off = va_to_file_offset(segments, table_va)
            if table_off is None or table_off + SCRIPT_BANKS_COUNT * 4 > len(elf_bytes):
                continue
            table = struct.unpack_from(f"<{SCRIPT_BANKS_COUNT}i", elf_bytes, table_off)
            if any(table[slot] != null_bank for slot in SCRIPT_NULL_SLOTS):
                continue
            if script_bank_range is not None:
                lo_bank, hi_bank = script_bank_range
                if not all(lo_bank <= bank <= hi_bank for bank in table):
                    continue
            matches.append((table, null_bank))

    if len(matches) != 1:
        raise AudioError(
            f"expected 1 script bank lookup match in boot ELF, found {len(matches)}"
        )
    return matches[0]


def find_scanner_bank_base(
    bank_sound_counts,
    bank_pack_ids,
    elf_bytes=None,
    segments=None,
    script_pack_id=3,
):
    """Locate the first PS2 police scanner bank by sound-count signature and optional ELF check."""
    sig_len = len(SCANNER_BANK_SOUND_COUNTS)
    candidates = []
    for bank_id in range(len(bank_sound_counts) - sig_len + 1):
        if all(bank_pack_ids[bank_id + k] == script_pack_id for k in range(sig_len)):
            if tuple(bank_sound_counts[bank_id : bank_id + sig_len]) == SCANNER_BANK_SOUND_COUNTS:
                candidates.append(bank_id)
    if len(candidates) != 1:
        raise AudioError(
            f"expected 1 scanner bank sequence in SCRIPT pack, found {candidates}"
        )
    base = candidates[0]

    if elf_bytes is not None and segments is not None:
        needed = set(range(base, base + sig_len))
        confirmed = False
        for seg in segments:
            word_count = seg.file_size // 4
            words = struct.unpack_from(f"<{word_count}I", elf_bytes, seg.file_offset)
            for idx, word in enumerate(words):
                if (word >> 26) in (0x09, 0x0D) and (word & 0xFFFF) == base:
                    end = min(word_count, idx + 80)
                    start = max(0, idx - 40)
                    seen = {
                        words[j] & 0xFFFF
                        for j in range(start, end)
                        if (words[j] >> 26) in (0x09, 0x0D)
                    }
                    if needed.issubset(seen):
                        confirmed = True
                        break
            if confirmed:
                break
        if not confirmed:
            raise AudioError(f"boot ELF did not confirm scanner bank base {base}")

    return base


def _aligned16_table_offset(elf_bytes, v2b_pattern, label):
    pos = _find_unique(elf_bytes, v2b_pattern, label)
    end = pos + len(v2b_pattern)
    aligned = (end + 15) & ~15
    if aligned > len(elf_bytes):
        raise AudioError(f"{label} alignment extends past end of ELF")
    if any(elf_bytes[end:aligned]):
        raise AudioError(f"non-zero alignment padding after {label}")
    return aligned


def scan_speech_tables(elf_bytes):
    """Extract PS2 gGenSpeechLookup, gPlySpeechLookup, gGfdSpeechLookup, and gSpeechContextLookup."""
    ctx_sig = struct.pack("<8h", 0, -1, -1, -1, -1, -1, 7000, 0)
    ctx_off = _find_unique(elf_bytes, ctx_sig, "gSpeechContextLookup")

    ctx_rows = []
    pos = ctx_off
    sentinel_found = False
    while pos + CTX_COLUMNS * 2 <= len(elf_bytes):
        row = struct.unpack_from("<8h", elf_bytes, pos)
        pos += CTX_COLUMNS * 2
        if row[0] == -1:
            sentinel_found = True
            break
        if row[0] < 0 or row[0] > 500 or row[6] < 0 or row[7] not in (0, 1):
            raise AudioError(f"corrupt gSpeechContextLookup row at 0x{pos - 16:x}: {row}")
        ctx_rows.append(row)
        if len(ctx_rows) > 500:
            raise AudioError("gSpeechContextLookup exceeded maximum expected row count")
    if not sentinel_found or not ctx_rows:
        raise AudioError("gSpeechContextLookup terminator sentinel was not found")

    ply_indices = [r[3] for r in ctx_rows if r[3] >= 0]
    gfd_indices = [r[5] for r in ctx_rows if r[5] >= 0]
    if not ply_indices or not gfd_indices:
        raise AudioError("gSpeechContextLookup contains no player or girlfriend context indices")
    ply_rows = max(ply_indices) + 1
    gfd_rows = max(gfd_indices) + 1

    gen_v2b = struct.pack(
        f"<{GEN_SPEECH_VOICES}h",
        *range(GEN_VOICE_BANK_START, GEN_VOICE_BANK_START + GEN_SPEECH_VOICES),
    )
    gen_off = _aligned16_table_offset(elf_bytes, gen_v2b, "gGenSpeechVoiceToBankLookup")
    gen_size = GEN_SPEECH_ROWS * GEN_SPEECH_VOICES * 2
    if gen_off + gen_size > len(elf_bytes):
        raise AudioError("gGenSpeechLookup extends past end of ELF")
    gen_bytes = bytes(elf_bytes[gen_off : gen_off + gen_size])

    ply_v2b = struct.pack(
        f"<{PLY_SPEECH_VOICES}h",
        *range(PLY_VOICE_BANK_START, PLY_VOICE_BANK_START + PLY_SPEECH_VOICES),
    )
    ply_off = _aligned16_table_offset(elf_bytes, ply_v2b, "gPlySpeechVoiceToBankLookup")
    ply_count = ply_rows * PLY_SPEECH_VOICES * 2
    if ply_off + ply_count * 2 > len(elf_bytes):
        raise AudioError("gPlySpeechLookup extends past end of ELF")
    ply_values = struct.unpack_from(f"<{ply_count}h", elf_bytes, ply_off)

    gfd_v2b = struct.pack(
        f"<{GFD_SPEECH_VOICES}h",
        *range(GFD_VOICE_BANK_START, GFD_VOICE_BANK_START + GFD_SPEECH_VOICES),
    )
    gfd_off = _aligned16_table_offset(elf_bytes, gfd_v2b, "gGfdSpeechVoiceToBankLookup")
    gfd_count = gfd_rows * GFD_SPEECH_VOICES * 2
    if gfd_off + gfd_count * 2 > len(elf_bytes):
        raise AudioError("gGfdSpeechLookup extends past end of ELF")
    gfd_values = struct.unpack_from(f"<{gfd_count}h", elf_bytes, gfd_off)

    return {
        "gen_speech_lookup": gen_bytes,
        "ply_rows": ply_rows,
        "ply_speech_lookup": ply_values,
        "gfd_rows": gfd_rows,
        "gfd_speech_lookup": gfd_values,
        "ctx_rows": len(ctx_rows),
        "speech_context_lookup": tuple(ctx_rows),
    }


def _translate_raw_context(ctx, removed_ctx_ids):
    if ctx < 0:
        return ctx
    for removed_id in removed_ctx_ids:
        if ctx >= removed_id:
            ctx += 1
    return ctx


def _validate_speech_tables_content(
    gen_bytes,
    ply_rows,
    ply_vals,
    gfd_rows,
    gfd_vals,
    ctx_rows,
    removed_ctx_ids=(),
    bank_sound_counts=None,
):
    """Enforce AEPS2Adpcm speech lookup pair and context row bounds."""
    if bank_sound_counts is not None:
        required_banks = PLY_VOICE_BANK_START + PLY_SPEECH_VOICES
        if len(bank_sound_counts) < required_banks:
            raise AudioError(
                f"BANKLKUP.DAT has {len(bank_sound_counts)} banks, need at least {required_banks} for speech"
            )

    expected_gen = GEN_SPEECH_ROWS * GEN_SPEECH_VOICES * 2
    if len(gen_bytes) != expected_gen:
        raise AudioError(f"gen_speech_lookup must be {expected_gen} bytes")
    if len(ply_vals) != ply_rows * PLY_SPEECH_VOICES * 2:
        raise AudioError("ply_speech_lookup length does not match ply_rows")
    if len(gfd_vals) != gfd_rows * GFD_SPEECH_VOICES * 2:
        raise AudioError("gfd_speech_lookup length does not match gfd_rows")

    for ctx in range(GEN_SPEECH_ROWS):
        for voice in range(GEN_SPEECH_VOICES):
            base = (ctx * GEN_SPEECH_VOICES + voice) * 2
            first, last = gen_bytes[base], gen_bytes[base + 1]
            # Retail PS2 discs store (255, 6) for unused generic entries, so skip first == 255.
            if first == 255:
                continue
            if first > last or last >= 255:
                raise AudioError(
                    f"gGenSpeechLookup[{ctx}][{voice}] range ({first}, {last}) is invalid"
                )
            if bank_sound_counts is not None:
                limit = bank_sound_counts[GEN_VOICE_BANK_START + voice]
                if last >= limit:
                    raise AudioError(
                        f"gGenSpeechLookup[{ctx}][{voice}] range ({first}, {last}) exceeds bank size {limit}"
                    )

    for ctx in range(ply_rows):
        for voice in range(PLY_SPEECH_VOICES):
            base = (ctx * PLY_SPEECH_VOICES + voice) * 2
            first, last = ply_vals[base], ply_vals[base + 1]
            if not (-32768 <= first <= 32767 and -32768 <= last <= 32767):
                raise AudioError(f"gPlySpeechLookup[{ctx}][{voice}] out of int16 range ({first}, {last})")
            if not ((first == -1 and last == -1) or (0 <= first <= last)):
                raise AudioError(f"gPlySpeechLookup[{ctx}][{voice}] has invalid range ({first}, {last})")
            if first != -1:
                limit = (
                    bank_sound_counts[PLY_VOICE_BANK_START + voice]
                    if bank_sound_counts is not None
                    else BANK_HEADER_SOUNDS
                )
                if last >= limit:
                    raise AudioError(
                        f"gPlySpeechLookup[{ctx}][{voice}] range ({first}, {last}) exceeds bank size {limit}"
                    )

    for ctx in range(gfd_rows):
        for voice in range(GFD_SPEECH_VOICES):
            base = (ctx * GFD_SPEECH_VOICES + voice) * 2
            first, last = gfd_vals[base], gfd_vals[base + 1]
            if not (-32768 <= first <= 32767 and -32768 <= last <= 32767):
                raise AudioError(f"gGfdSpeechLookup[{ctx}][{voice}] out of int16 range ({first}, {last})")
            if not ((first == -1 and last == -1) or (0 <= first <= last)):
                raise AudioError(f"gGfdSpeechLookup[{ctx}][{voice}] has invalid range ({first}, {last})")
            if first != -1:
                limit = (
                    bank_sound_counts[GFD_VOICE_BANK_START + voice]
                    if bank_sound_counts is not None
                    else BANK_HEADER_SOUNDS
                )
                if last >= limit:
                    raise AudioError(
                        f"gGfdSpeechLookup[{ctx}][{voice}] range ({first}, {last}) exceeds bank size {limit}"
                    )

    for idx, row in enumerate(ctx_rows):
        if len(row) != CTX_COLUMNS:
            raise AudioError(f"speech_context_lookup row {idx} must contain {CTX_COLUMNS} int16 values")
        for col, val in enumerate(row):
            if not (-32768 <= val <= 32767):
                raise AudioError(f"speech_context_lookup[{idx}][{col}]={val} out of int16 range")
        if row[6] < 0 or row[7] not in (0, 1):
            raise AudioError(
                f"speech_context_lookup row {idx} has invalid cooldown/flag ({row[6]}, {row[7]})"
            )
        raw_id = row[0]
        if raw_id < 0 or raw_id > CONTEXT_GLOBAL_END:
            raise AudioError(f"context row {idx} rawId {raw_id} out of range 0..{CONTEXT_GLOBAL_END}")
        translated_id = _translate_raw_context(raw_id, removed_ctx_ids)
        if translated_id < 0 or translated_id > CONTEXT_GLOBAL_END:
            raise AudioError(
                f"context row {idx} translatedId {translated_id} out of range 0..{CONTEXT_GLOBAL_END}"
            )
        is_pain = CONTEXT_GLOBAL_PAIN_START < translated_id < CONTEXT_GLOBAL_PAIN_END
        col_limits = (
            (PAIN_SPEECH_ROWS,) * 5
            if is_pain
            else (GEN_SPEECH_ROWS, CONTEXT_EMG_END, ply_rows, CONTEXT_GNG_END, gfd_rows)
        )
        for col in range(1, 6):
            val = row[col]
            limit = col_limits[col - 1]
            if val != -1 and not (0 <= val < limit):
                raise AudioError(
                    f"context row {idx} column {col} value {val} out of range [-1, {limit})"
                )


def validate_speech_bounds(speech_tables, bank_sound_counts, removed_ctx_ids=()):
    """Validate that every speech context and voice sound range falls within its bank."""
    _validate_speech_tables_content(
        speech_tables["gen_speech_lookup"],
        speech_tables["ply_rows"],
        speech_tables["ply_speech_lookup"],
        speech_tables["gfd_rows"],
        speech_tables["gfd_speech_lookup"],
        speech_tables["speech_context_lookup"],
        removed_ctx_ids=removed_ctx_ids,
        bank_sound_counts=bank_sound_counts,
    )


def load_pc_speech_context_spec(game_source_dir=None):
    """Load PC gSpeechContextLookup rows and MUFFLED candidate context IDs from engine sources."""
    src_dir = Path(game_source_dir) if game_source_dir is not None else DEFAULT_GAME_SOURCE_DIR
    inl_path = src_dir / "Audio" / "AEPedSpeechAudioEntityData.inl"
    ctx_hdr_path = src_dir / "Audio" / "PC" / "GlobalSpeechContexts.h"
    if not inl_path.is_file() or not ctx_hdr_path.is_file():
        raise AudioError(f"missing PC speech headers in {src_dir}")

    inl_clean = _strip_c_comments(inl_path.read_text(encoding="latin1"))
    match = re.search(r"gSpeechContextLookup\[\d+\]\[8\]\s*=\s*\{(.*?)\};", inl_clean, re.S)
    if not match:
        raise AudioError("failed to parse gSpeechContextLookup from AEPedSpeechAudioEntityData.inl")
    nums = [int(tok) for tok in re.findall(r"-?\d+", match.group(1))]
    if len(nums) % 8 != 0:
        raise AudioError("gSpeechContextLookup element count is not a multiple of 8")
    rows = [tuple(nums[i : i + 8]) for i in range(0, len(nums), 8)]
    if rows and rows[-1][0] == -1:
        rows = rows[:-1]

    hdr_text = _strip_c_comments(ctx_hdr_path.read_text(encoding="latin1"))
    names = re.findall(r"^\s+(CONTEXT_GLOBAL_\w+)", hdr_text, re.M)
    muffled_ids = tuple(idx for idx, name in enumerate(names) if name.endswith("_MUFFLED"))
    return tuple(rows), muffled_ids


def _validate_removed_context_ids(pc_ctx_rows, ps2_ctx_rows, removed):
    """Return True when removing the given PC context IDs aligns all remaining rows with PS2."""
    removed_set = set(removed)
    if len(removed_set) != len(removed):
        return False
    if len(pc_ctx_rows) - len(removed_set) != len(ps2_ctx_rows):
        return False
    pc_gids = {row[0] for row in pc_ctx_rows}
    if not removed_set.issubset(pc_gids):
        return False
    ps2_by_gid = {row[0]: row for row in ps2_ctx_rows}
    for pc_row in pc_ctx_rows:
        pc_gid = pc_row[0]
        if pc_gid in removed_set:
            continue
        ps2_gid = pc_gid - sum(1 for rem in removed if rem < pc_gid)
        ps2_row = ps2_by_gid.get(ps2_gid)
        if ps2_row is None:
            return False
        # GEN, EMG, and GNG context IDs remain identical across aligned PC and PS2 rows.
        if pc_row[1] != ps2_row[1] or pc_row[2] != ps2_row[2] or pc_row[4] != ps2_row[4]:
            return False
        # PS2 may blank an individual PLY/GFD slot to -1, but never adds one PC lacked.
        if (pc_row[3] < 0 and ps2_row[3] >= 0) or (pc_row[5] < 0 and ps2_row[5] >= 0):
            return False
    return True


def derive_removed_context_ids(pc_ctx_rows, ps2_ctx_rows, candidate_removed_ids=None):
    """Compute sorted PC global speech context IDs absent from the PS2 context table."""
    delta = len(pc_ctx_rows) - len(ps2_ctx_rows)
    if delta < 0:
        raise AudioError(
            f"PS2 speech context table ({len(ps2_ctx_rows)} rows) is larger than PC ({len(pc_ctx_rows)})"
        )
    if delta == 0:
        return ()
    if delta > PS2A_MAX_REMOVED_CTX:
        raise AudioError(f"too many removed speech contexts ({delta} > {PS2A_MAX_REMOVED_CTX})")

    if candidate_removed_ids is not None and len(candidate_removed_ids) == delta:
        removed = tuple(sorted(candidate_removed_ids))
        if _validate_removed_context_ids(pc_ctx_rows, ps2_ctx_rows, removed):
            return removed

    # Fallback structural alignment when explicit candidate IDs are not supplied.
    pc_sig = [(r[1], r[2], r[4], r[3] >= 0, r[5] >= 0) for r in pc_ctx_rows]
    ps2_sig = [(r[1], r[2], r[4], r[3] >= 0, r[5] >= 0) for r in ps2_ctx_rows]
    matcher = difflib.SequenceMatcher(None, pc_sig, ps2_sig, autojunk=False)
    removed = []
    for tag, i1, i2, j1, j2 in matcher.get_opcodes():
        if tag == "delete":
            removed.extend(pc_ctx_rows[k][0] for k in range(i1, i2))
        elif tag == "replace" and (i2 - i1) > (j2 - j1):
            extra = (i2 - i1) - (j2 - j1)
            removed.extend(pc_ctx_rows[k][0] for k in range(i2 - extra, i2))
    removed = tuple(sorted(removed))
    if len(removed) != delta:
        raise AudioError(
            f"failed to align removed speech context IDs: expected {delta}, got {len(removed)}"
        )
    if not _validate_removed_context_ids(pc_ctx_rows, ps2_ctx_rows, removed):
        raise AudioError(f"aligned removed speech context IDs {removed} failed structural validation")
    return removed


def _validate_ps2audio_invariants(
    flags,
    script_null_bank,
    scanner_bank_base,
    removed_ctx_ids,
    script_banks_lookup,
    ply_rows,
    gfd_rows,
    ctx_rows,
):
    """Enforce engine loader invariants for PS2AUDIO.DAT header and lookup arrays."""
    if flags < 0 or (flags & ~PS2A_VALID_FLAGS):
        raise AudioError(f"unsupported PS2AUDIO.DAT flags 0x{flags:x}")
    if not (0 <= script_null_bank <= PS2A_MAX_BANK_ID):
        raise AudioError(f"invalid script_null_bank {script_null_bank}")
    if not (0 <= scanner_bank_base <= PS2A_MAX_BANK_ID - PS2A_SCANNER_BANK_SPAN):
        raise AudioError(f"invalid scanner_bank_base {scanner_bank_base}")
    if len(removed_ctx_ids) > PS2A_MAX_REMOVED_CTX:
        raise AudioError(f"removed_ctx_ids exceeds max {PS2A_MAX_REMOVED_CTX}")
    if ply_rows < 0 or ply_rows > PS2A_PLY_MAX_ROWS:
        raise AudioError(f"ply_rows {ply_rows} out of range 0..{PS2A_PLY_MAX_ROWS}")
    if gfd_rows < 0 or gfd_rows > PS2A_GFD_MAX_ROWS:
        raise AudioError(f"gfd_rows {gfd_rows} out of range 0..{PS2A_GFD_MAX_ROWS}")
    if ctx_rows < 0 or ctx_rows > PS2A_CTX_MAX_ROWS:
        raise AudioError(f"ctx_rows {ctx_rows} out of range 0..{PS2A_CTX_MAX_ROWS}")
    expanded_rows = ctx_rows + len(removed_ctx_ids)
    if expanded_rows > PS2A_CTX_MAX_ROWS:
        raise AudioError(
            f"expanded speech context rows {expanded_rows} exceeds max {PS2A_CTX_MAX_ROWS}"
        )
    for idx, removed_id in enumerate(removed_ctx_ids):
        if removed_id < 0 or removed_id >= expanded_rows:
            raise AudioError(
                f"removed_ctx_ids[{idx}]={removed_id} out of range 0..{expanded_rows - 1}"
            )
        if idx > 0 and removed_id <= removed_ctx_ids[idx - 1]:
            raise AudioError(
                f"removed_ctx_ids must be strictly ascending: {removed_ctx_ids}"
            )
    if len(script_banks_lookup) != SCRIPT_BANKS_COUNT:
        raise AudioError(f"script_banks_lookup must have {SCRIPT_BANKS_COUNT} entries")
    for idx, bank in enumerate(script_banks_lookup):
        if not (-1 <= bank <= PS2A_MAX_BANK_ID):
            raise AudioError(f"script_banks_lookup[{idx}]={bank} out of range -1..{PS2A_MAX_BANK_ID}")


def serialize_ps2audio_dat(config):
    """Serialize Ps2AudioConfig to the exact little-endian PS2AUDIO.DAT binary layout."""
    _validate_ps2audio_invariants(
        config.flags,
        config.script_null_bank,
        config.scanner_bank_base,
        config.removed_ctx_ids,
        config.script_banks_lookup,
        config.ply_rows,
        config.gfd_rows,
        config.ctx_rows,
    )
    if len(config.speech_context_lookup) != config.ctx_rows:
        raise AudioError("speech_context_lookup length does not match ctx_rows")
    _validate_speech_tables_content(
        config.gen_speech_lookup,
        config.ply_rows,
        config.ply_speech_lookup,
        config.gfd_rows,
        config.gfd_speech_lookup,
        config.speech_context_lookup,
        removed_ctx_ids=config.removed_ctx_ids,
    )

    removed_list = list(config.removed_ctx_ids)
    removed_padded = removed_list + [-1] * (PS2A_MAX_REMOVED_CTX - len(removed_list))

    try:
        header = PS2A_HEADER.pack(
            PS2A_MAGIC,
            PS2A_VERSION,
            config.flags,
            config.script_null_bank,
            config.scanner_bank_base,
            len(removed_list),
            config.ply_rows,
            config.gfd_rows,
            config.ctx_rows,
            0,
        )
        parts = [
            header,
            struct.pack(f"<{PS2A_MAX_REMOVED_CTX}h", *removed_padded),
            struct.pack(f"<{SCRIPT_BANKS_COUNT}i", *config.script_banks_lookup),
            bytes(config.gen_speech_lookup),
            struct.pack(f"<{len(config.ply_speech_lookup)}h", *config.ply_speech_lookup),
            struct.pack(f"<{len(config.gfd_speech_lookup)}h", *config.gfd_speech_lookup),
        ]
        for row in config.speech_context_lookup:
            parts.append(struct.pack("<8h", *row))
    except struct.error as err:
        raise AudioError(f"failed to pack PS2AUDIO.DAT: {err}") from None
    return b"".join(parts)


def parse_ps2audio_dat(data):
    """Deserialize a PS2AUDIO.DAT binary back into a validated Ps2AudioConfig."""
    if len(data) < PS2A_HEADER.size:
        raise AudioError("PS2AUDIO.DAT is shorter than its 32-byte header")
    try:
        (
            magic,
            version,
            flags,
            script_null_bank,
            scanner_bank_base,
            removed_ctx_count,
            ply_rows,
            gfd_rows,
            ctx_rows,
            reserved,
        ) = PS2A_HEADER.unpack_from(data, 0)
    except struct.error as err:
        raise AudioError(f"failed to unpack PS2AUDIO.DAT header: {err}") from None
    if magic != PS2A_MAGIC:
        raise AudioError(f"unexpected PS2AUDIO.DAT magic {magic!r}")
    if version != PS2A_VERSION:
        raise AudioError(f"unsupported PS2AUDIO.DAT version {version}")
    if reserved != 0:
        raise AudioError(f"non-zero reserved field {reserved} in PS2AUDIO.DAT")
    if flags & ~PS2A_VALID_FLAGS:
        raise AudioError(f"unsupported PS2AUDIO.DAT flags 0x{flags:x}")
    if not (0 <= script_null_bank <= PS2A_MAX_BANK_ID):
        raise AudioError(f"invalid script_null_bank {script_null_bank}")
    if not (0 <= scanner_bank_base <= PS2A_MAX_BANK_ID - PS2A_SCANNER_BANK_SPAN):
        raise AudioError(f"invalid scanner_bank_base {scanner_bank_base}")
    if removed_ctx_count > PS2A_MAX_REMOVED_CTX:
        raise AudioError(f"invalid removed_ctx_count {removed_ctx_count}")
    if ply_rows > PS2A_PLY_MAX_ROWS:
        raise AudioError(f"ply_rows {ply_rows} exceeds max {PS2A_PLY_MAX_ROWS}")
    if gfd_rows > PS2A_GFD_MAX_ROWS:
        raise AudioError(f"gfd_rows {gfd_rows} exceeds max {PS2A_GFD_MAX_ROWS}")
    if ctx_rows > PS2A_CTX_MAX_ROWS:
        raise AudioError(f"ctx_rows {ctx_rows} exceeds max {PS2A_CTX_MAX_ROWS}")
    if ctx_rows + removed_ctx_count > PS2A_CTX_MAX_ROWS:
        raise AudioError(
            f"expanded speech context rows {ctx_rows + removed_ctx_count} exceeds max {PS2A_CTX_MAX_ROWS}"
        )

    gen_len = GEN_SPEECH_ROWS * GEN_SPEECH_VOICES * 2
    ply_len = ply_rows * PLY_SPEECH_VOICES * 2 * 2
    gfd_len = gfd_rows * GFD_SPEECH_VOICES * 2 * 2
    ctx_len = ctx_rows * CTX_COLUMNS * 2
    expected_total = (
        PS2A_HEADER.size
        + PS2A_MAX_REMOVED_CTX * 2
        + SCRIPT_BANKS_COUNT * 4
        + gen_len
        + ply_len
        + gfd_len
        + ctx_len
    )
    if len(data) != expected_total:
        raise AudioError(f"PS2AUDIO.DAT length {len(data)} != expected {expected_total}")

    pos = PS2A_HEADER.size
    try:
        removed_raw = struct.unpack_from(f"<{PS2A_MAX_REMOVED_CTX}h", data, pos)
        pos += PS2A_MAX_REMOVED_CTX * 2
        if any(v != -1 for v in removed_raw[removed_ctx_count:]):
            raise AudioError("PS2AUDIO.DAT removed_ctx_ids tail padding is not -1")
        removed_ctx_ids = tuple(removed_raw[:removed_ctx_count])

        script_banks = struct.unpack_from(f"<{SCRIPT_BANKS_COUNT}i", data, pos)
        pos += SCRIPT_BANKS_COUNT * 4
        _validate_ps2audio_invariants(
            flags,
            script_null_bank,
            scanner_bank_base,
            removed_ctx_ids,
            script_banks,
            ply_rows,
            gfd_rows,
            ctx_rows,
        )

        gen_bytes = bytes(data[pos : pos + gen_len])
        pos += gen_len

        ply_vals = struct.unpack_from(f"<{ply_rows * PLY_SPEECH_VOICES * 2}h", data, pos)
        pos += ply_len

        gfd_vals = struct.unpack_from(f"<{gfd_rows * GFD_SPEECH_VOICES * 2}h", data, pos)
        pos += gfd_len

        ctx_rows_list = tuple(
            struct.unpack_from("<8h", data, pos + idx * 16) for idx in range(ctx_rows)
        )
    except struct.error as err:
        raise AudioError(f"failed to unpack PS2AUDIO.DAT body: {err}") from None

    _validate_speech_tables_content(
        gen_bytes,
        ply_rows,
        ply_vals,
        gfd_rows,
        gfd_vals,
        ctx_rows_list,
        removed_ctx_ids=removed_ctx_ids,
    )
    return Ps2AudioConfig(
        flags=flags,
        script_null_bank=script_null_bank,
        scanner_bank_base=scanner_bank_base,
        removed_ctx_ids=removed_ctx_ids,
        script_banks_lookup=script_banks,
        gen_speech_lookup=gen_bytes,
        ply_rows=ply_rows,
        ply_speech_lookup=ply_vals,
        gfd_rows=gfd_rows,
        gfd_speech_lookup=gfd_vals,
        ctx_rows=ctx_rows,
        speech_context_lookup=ctx_rows_list,
    )


def load_pc_cutscene_map(game_source_dir=None):
    """Parse PC cutscene name to track ID mapping from engine headers and overlay source."""
    src_dir = Path(game_source_dir) if game_source_dir is not None else DEFAULT_GAME_SOURCE_DIR
    tracks_h = src_dir / "Audio" / "AudioTracks.h"
    cutscene_cpp = src_dir / "Animation" / "CutsceneMgr_overlay.cpp"
    if not tracks_h.is_file() or not cutscene_cpp.is_file():
        raise AudioError(f"missing PC cutscene track headers in {src_dir}")

    track_names = re.findall(r"^\s+(AUDIO_TRACK_\w+)", tracks_h.read_text(encoding="latin1"), re.M)
    track_ids = {name: idx for idx, name in enumerate(track_names)}
    if not track_ids:
        raise AudioError("failed to parse AUDIO_TRACK_* enum from AudioTracks.h")

    cpp_text = _strip_c_comments(cutscene_cpp.read_text(encoding="latin1"))
    mapping = {}
    for cut_name, sym in re.findall(r'\{"(\w+)",\s*(AUDIO_TRACK_\w+)\}', cpp_text):
        if sym not in track_ids:
            raise AudioError(f"unknown cutscene audio track enum {sym}")
        mapping[cut_name.lower()] = track_ids[sym]
    if not mapping:
        raise AudioError("failed to parse musicNameIdAssoc from CutsceneMgr_overlay.cpp")
    return mapping


def scan_cutscene_table(elf_bytes, segments, overlay_bytes, num_tracks=None):
    """Extract PS2 musicNameIdAssoc (name, track_id) pairs from CUTSCENE.{NM,PM} and boot ELF."""
    str_off = _find_unique(elf_bytes, b"BCESAR2\x00", "BCESAR2 cutscene anchor string")
    str_va = file_offset_to_va(segments, str_off)
    table_off = _find_unique(
        overlay_bytes, struct.pack("<I", str_va), "CUTSCENE overlay musicNameIdAssoc"
    )

    entries = []
    pos = table_off
    sentinel_found = False
    while pos + 8 <= len(overlay_bytes):
        ptr_va, track_id = struct.unpack_from("<II", overlay_bytes, pos)
        pos += 8
        if ptr_va == 0 and track_id == 0:
            sentinel_found = True
            break
        name_off = va_to_file_offset(segments, ptr_va)
        if name_off is None:
            raise AudioError(f"cutscene entry string pointer 0x{ptr_va:x} outside ELF segments")
        nul = elf_bytes.find(b"\x00", name_off, min(len(elf_bytes), name_off + 64))
        if nul < 0:
            raise AudioError(f"unterminated cutscene name at ELF offset 0x{name_off:x}")
        if num_tracks is not None and track_id >= num_tracks:
            raise AudioError(f"cutscene track id {track_id} >= total tracks {num_tracks}")
        entries.append((elf_bytes[name_off:nul].decode("latin1"), track_id))
    if not sentinel_found:
        raise AudioError("CUTSCENE overlay musicNameIdAssoc terminator sentinel was not found")
    if not entries:
        raise AudioError("no cutscene track entries extracted from CUTSCENE overlay")
    return entries


def build_cutscene_permutation(ps2_entries, pc_cutscene_map):
    """Compute pc_track_id -> ps2_track_id permutation for tracks whose indices differ on PC."""
    full_map = {}
    for name, ps2_id in ps2_entries:
        key = name.lower()
        if key not in pc_cutscene_map:
            raise AudioError(f"PS2 cutscene name {name!r} absent from PC cutscene map")
        pc_id = pc_cutscene_map[key]
        prev = full_map.get(pc_id)
        if prev is not None and prev != ps2_id:
            raise AudioError(
                f"conflicting PS2 cutscene track IDs for PC track {pc_id}: {prev} vs {ps2_id}"
            )
        full_map[pc_id] = ps2_id

    perm = {pc_id: ps2_id for pc_id, ps2_id in full_map.items() if pc_id != ps2_id}
    if set(perm.keys()) != set(perm.values()):
        raise AudioError(f"cutscene track remapping is not a closed permutation: {perm}")
    return perm


def convert_bankslot_data(ps2_bankslot_bytes, min_slot_sizes=None):
    """Strip PS2 BANKSLOT.DAT slot 0, apply capacity bumps, and recompute SRAM addresses."""
    if len(ps2_bankslot_bytes) < 2:
        raise AudioError("BANKSLOT.DAT is truncated")
    (num_slots,) = struct.unpack_from("<H", ps2_bankslot_bytes, 0)
    expected_len = 2 + num_slots * BANK_SLOT_BYTES
    if len(ps2_bankslot_bytes) != expected_len:
        raise AudioError(
            f"BANKSLOT.DAT size {len(ps2_bankslot_bytes)} != expected {expected_len} for {num_slots} slots"
        )
    if num_slots < 2:
        raise AudioError(f"BANKSLOT.DAT must have at least 2 slots, found {num_slots}")
    out_slots = num_slots - 1
    if out_slots > BANK_MAX_SLOTS:
        raise AudioError(f"BANKSLOT.DAT output slot count {out_slots} exceeds max {BANK_MAX_SLOTS}")

    min_sizes = min_slot_sizes or {}
    out = bytearray()
    out.extend(struct.pack("<H", out_slots))
    sram_addr = 0
    for pc_slot_idx in range(out_slots):
        src_off = 2 + (pc_slot_idx + 1) * BANK_SLOT_BYTES
        slot_chunk = bytearray(ps2_bankslot_bytes[src_off : src_off + BANK_SLOT_BYTES])
        _, num_bytes, load_sema, play_sema, bank_id, num_sounds = BANK_SLOT_HEADER.unpack_from(
            slot_chunk, 0
        )
        required = min_sizes.get(pc_slot_idx, 0)
        if required > num_bytes:
            num_bytes = required
        if num_bytes > 0xFFFFFFFF or sram_addr > 0xFFFFFFFF or sram_addr + num_bytes > 0xFFFFFFFF:
            raise AudioError(
                f"BANKSLOT.DAT SRAM address overflow at slot {pc_slot_idx} "
                f"(addr=0x{sram_addr:x}, size=0x{num_bytes:x})"
            )
        BANK_SLOT_HEADER.pack_into(
            slot_chunk, 0, sram_addr, num_bytes, load_sema, play_sema, bank_id, num_sounds
        )
        out.extend(slot_chunk)
        sram_addr += num_bytes
    return bytes(out)


def convert_eventvol_data(ps2_eventvol_bytes):
    """Return the first 45,401 bytes of PS2 EVENTVOL.DAT matching the engine buffer size."""
    if len(ps2_eventvol_bytes) < EVENT_VOL_SIZE:
        raise AudioError(
            f"EVENTVOL.DAT size {len(ps2_eventvol_bytes)} < required {EVENT_VOL_SIZE}"
        )
    return bytes(ps2_eventvol_bytes[:EVENT_VOL_SIZE])


def parse_pack_names(raw_bytes, entry_size):
    """Read null-terminated ASCII pack base names from PAKFILES.DAT or STRMPAKS.DAT."""
    if len(raw_bytes) == 0 or len(raw_bytes) % entry_size != 0:
        raise AudioError(f"pack table size {len(raw_bytes)} is not a multiple of {entry_size}")
    names = []
    seen = set()
    for off in range(0, len(raw_bytes), entry_size):
        raw_name = raw_bytes[off : off + 9].split(b"\x00", 1)[0].decode("latin1").strip().upper()
        if raw_name.endswith("01.PAK"):
            raw_name = raw_name[:-6]
        elif raw_name.endswith(".PAK"):
            raw_name = raw_name[:-4]
        if not raw_name or len(raw_name) > 8:
            raise AudioError(f"invalid pack name {raw_name!r} at offset {off}")
        if raw_name in seen:
            raise AudioError(f"duplicate pack name {raw_name!r} at offset {off}")
        seen.add(raw_name)
        names.append(raw_name)
    return names


def serialize_pakfiles_dat(pack_names):
    """Serialize clean 52-byte tSfxPackFile records for audio/CONFIG/PakFiles.dat."""
    parts = []
    for name in pack_names:
        try:
            encoded = name.encode("latin1")
        except UnicodeEncodeError:
            raise AudioError(f"SFX pack name {name!r} cannot be encoded in Latin-1") from None
        if len(encoded) > 8:
            raise AudioError(f"SFX pack name {name!r} exceeds 8 characters")
        parts.append(PAK_FILE_ENTRY.pack(encoded, *([0] * 10)))
    return b"".join(parts)


def serialize_strmpaks_dat(pack_names):
    """Serialize clean 16-byte tStreamPackFile records for audio/CONFIG/StrmPaks.dat."""
    parts = []
    for name in pack_names:
        try:
            encoded = name.encode("latin1")
        except UnicodeEncodeError:
            raise AudioError(f"stream pack name {name!r} cannot be encoded in Latin-1") from None
        if len(encoded) > 8:
            raise AudioError(f"stream pack name {name!r} exceeds 8 characters")
        parts.append(STRM_PAK_ENTRY.pack(encoded, 0))
    return b"".join(parts)


def parse_lookup_table(raw_bytes, label):
    """Parse 12-byte (PackFile, FileOffset, NumBytes) entries from BANKLKUP or TRAKLKUP."""
    if len(raw_bytes) == 0 or len(raw_bytes) % BANK_LOOKUP_ENTRY.size != 0:
        raise AudioError(f"{label} size {len(raw_bytes)} is not a multiple of 12")
    return [
        BANK_LOOKUP_ENTRY.unpack_from(raw_bytes, off)
        for off in range(0, len(raw_bytes), BANK_LOOKUP_ENTRY.size)
    ]


def serialize_lookup_table(entries):
    """Serialize 12-byte (PackFile, FileOffset, NumBytes) entries."""
    try:
        return b"".join(BANK_LOOKUP_ENTRY.pack(pack, offset, size) for pack, offset, size in entries)
    except struct.error as err:
        raise AudioError(f"failed to serialize lookup table: {err}") from None


def reindex_sfx_bank(bank_header_bytes, bank_payload_bytes, index_map, expected_ps2_sounds=None):
    """Rebuild one PS2 SFX bank according to index_map, inserting 16B silent ADPCM for None."""
    if len(bank_header_bytes) != BANK_HEADER_BYTES:
        raise AudioError(f"bank header size {len(bank_header_bytes)} != {BANK_HEADER_BYTES}")
    (num_sounds,) = struct.unpack_from("<H", bank_header_bytes, 0)
    if expected_ps2_sounds is not None and num_sounds != expected_ps2_sounds:
        raise AudioError(f"expected {expected_ps2_sounds} PS2 sounds in bank, found {num_sounds}")
    if num_sounds > BANK_HEADER_SOUNDS:
        raise AudioError(f"bank sound count {num_sounds} exceeds {BANK_HEADER_SOUNDS}")
    if len(index_map) > BANK_HEADER_SOUNDS:
        raise AudioError(f"target bank sound count {len(index_map)} exceeds {BANK_HEADER_SOUNDS}")

    raw_sounds = [
        BANK_SOUND_ENTRY.unpack_from(bank_header_bytes, 4 + idx * BANK_SOUND_ENTRY.size)
        for idx in range(num_sounds)
    ]
    payload_len = len(bank_payload_bytes)
    ps2_sounds = []
    for idx, (start_off, loop_off, freq, headroom) in enumerate(raw_sounds):
        end_off = raw_sounds[idx + 1][0] if idx + 1 < num_sounds else payload_len
        if start_off < 0 or end_off < start_off or end_off > payload_len:
            raise AudioError(
                f"invalid PS2 sound {idx} byte range [{start_off}, {end_off}) in payload {payload_len}"
            )
        snd_bytes = bank_payload_bytes[start_off:end_off]
        if len(snd_bytes) % ADPCM_BLOCK_BYTES != 0:
            raise AudioError(
                f"PS2 sound {idx} length {len(snd_bytes)} is not 16-byte ADPCM aligned"
            )
        if freq <= 0:
            raise AudioError(f"PS2 sound {idx} has invalid sample rate {freq}")
        if loop_off != -1 and (not (0 <= loop_off < len(snd_bytes)) or loop_off % ADPCM_BLOCK_BYTES != 0):
            raise AudioError(
                f"PS2 sound {idx} loop offset {loop_off} invalid or not 16-byte aligned in [0, {len(snd_bytes)})"
            )
        ps2_sounds.append((snd_bytes, loop_off, freq, headroom))

    new_header = bytearray(BANK_HEADER_BYTES)
    struct.pack_into("<HH", new_header, 0, len(index_map), 0)
    new_payload = bytearray()
    for out_idx, ps2_idx in enumerate(index_map):
        out_off = len(new_payload)
        if out_off > 0x7FFFFFFF:
            raise AudioError(f"re-indexed SFX bank payload offset overflow at sound {out_idx}")
        if ps2_idx is None:
            new_payload.extend(SILENT_ADPCM_BLOCK)
            BANK_SOUND_ENTRY.pack_into(
                new_header,
                4 + out_idx * BANK_SOUND_ENTRY.size,
                out_off,
                -1,
                SILENT_SOUND_FREQ,
                0,
            )
        else:
            if ps2_idx < 0 or ps2_idx >= num_sounds:
                raise AudioError(f"re-index map references out-of-range PS2 sound {ps2_idx}")
            snd_bytes, loop_off, freq, headroom = ps2_sounds[ps2_idx]
            new_payload.extend(snd_bytes)
            try:
                BANK_SOUND_ENTRY.pack_into(
                    new_header,
                    4 + out_idx * BANK_SOUND_ENTRY.size,
                    out_off,
                    loop_off,
                    freq,
                    headroom,
                )
            except struct.error as err:
                raise AudioError(f"failed to pack SFX bank sound {out_idx}: {err}") from None
    return bytes(new_header), bytes(new_payload)


def rebuild_genrl_pack(
    src_file,
    src_base_offset,
    bank_entries,
    genrl_pack_idx,
    dst_file,
    src_span_size=None,
):
    """Rebuild GENRL SFX pack with banks 59, 74, and 143 re-indexed; return updated lookup and sizes."""
    updated_entries = list(bank_entries)
    genrl_banks = [
        (bank_id, offset, size)
        for bank_id, (pack, offset, size) in enumerate(bank_entries)
        if pack == genrl_pack_idx
    ]
    present_bank_ids = {bank_id for bank_id, _, _ in genrl_banks}
    missing_reindex = sorted(set(GENRL_REINDEX_SPECS) - present_bank_ids)
    if missing_reindex:
        raise AudioError(
            f"GENRL pack is missing required banks for re-indexing: {missing_reindex}"
        )
    genrl_banks.sort(key=lambda item: item[1])

    new_sizes = {}
    out_offset = 0
    prev_end = 0
    for bank_id, src_offset, src_size in genrl_banks:
        if src_offset < 0 or src_size < 0:
            raise AudioError(f"invalid GENRL bank {bank_id} span ({src_offset}, {src_size})")
        if src_offset < prev_end:
            raise AudioError(
                f"GENRL bank {bank_id} at offset {src_offset} overlaps previous bank ending at {prev_end}"
            )
        if src_span_size is not None and src_offset + BANK_HEADER_BYTES + src_size > src_span_size:
            raise AudioError(
                f"GENRL bank {bank_id} exceeds pack size "
                f"({src_offset + BANK_HEADER_BYTES + src_size} > {src_span_size})"
            )
        prev_end = src_offset + BANK_HEADER_BYTES + src_size
        src_file.seek(src_base_offset + src_offset)
        header = src_file.read(BANK_HEADER_BYTES)
        payload = src_file.read(src_size)
        if len(header) != BANK_HEADER_BYTES or len(payload) != src_size:
            raise AudioError(f"truncated GENRL bank {bank_id} at offset {src_offset}")
        if bank_id in GENRL_REINDEX_SPECS:
            expected_ns, _, index_map = GENRL_REINDEX_SPECS[bank_id]
            header, payload = reindex_sfx_bank(header, payload, index_map, expected_ns)
            new_sizes[bank_id] = len(payload)
        if out_offset > 0xFFFFFFFF or len(payload) > 0xFFFFFFFF:
            raise AudioError(
                f"GENRL bank {bank_id} output span overflows uint32 "
                f"(offset={out_offset}, size={len(payload)})"
            )
        dst_file.write(header)
        dst_file.write(payload)
        updated_entries[bank_id] = (genrl_pack_idx, out_offset, len(payload))
        out_offset += BANK_HEADER_BYTES + len(payload)
    return updated_entries, new_sizes


def interleave_stereo_adpcm_chunks(left_bytes, right_bytes):
    """Interleave equal-length 16-byte-aligned L and R SPU-ADPCM buffers in 16-byte blocks."""
    nbytes = len(left_bytes)
    if nbytes != len(right_bytes) or (nbytes % ADPCM_BLOCK_BYTES) != 0:
        raise AudioError(
            f"stereo ADPCM chunks must match and be 16-byte aligned ({len(left_bytes)}, {len(right_bytes)})"
        )
    if nbytes == 0:
        return b""
    left_q = array.array("Q")
    right_q = array.array("Q")
    left_q.frombytes(left_bytes)
    right_q.frombytes(right_bytes)
    out_q = array.array("Q")
    out_q.frombytes(bytes(nbytes * 2))
    out_q[0::4] = left_q[0::2]
    out_q[1::4] = left_q[1::2]
    out_q[2::4] = right_q[0::2]
    out_q[3::4] = right_q[1::2]
    return out_q.tobytes()


def parse_track_header_streams(header_bytes):
    """Parse stream lengths, frequencies, and NumStreams from an 8,068-byte PS2 tTrackHeader."""
    if len(header_bytes) != TRACK_HEADER_BYTES:
        raise AudioError(f"track header size {len(header_bytes)} != {TRACK_HEADER_BYTES}")
    streams = [
        TRACK_STREAM_ENTRY.unpack_from(header_bytes, TRACK_BEATS_COUNT * 8 + idx * 8)
        for idx in range(TRACK_STREAMS_COUNT)
    ]
    (num_streams,) = struct.unpack_from("<h", header_bytes, TRACK_BEATS_COUNT * 8 + TRACK_STREAMS_COUNT * 8)
    return num_streams, streams


def _validate_p2ad_track_bounds(num_blocks, channels, total_frames):
    """Enforce CAEPS2AdpcmDecoder upper bounds on P2AD block and frame counts."""
    max_blocks = (0x7FFFFFFF - P2AD_HEADER.size) // (ADPCM_BLOCK_BYTES * channels)
    if num_blocks > max_blocks or total_frames > 0xFFFFFFFF:
        raise AudioError(
            f"stream track exceeds P2AD decoder bounds "
            f"(blocks={num_blocks}, max={max_blocks}, total_frames={total_frames})"
        )


def _required_disc_payload_bytes(ch_bytes, channels, off_r):
    """Return exact minimum disc payload length required to read ch_bytes per channel."""
    if channels == 1:
        return ch_bytes
    full_frames, last_take = divmod(ch_bytes, DISC_CHANNEL_CHUNK)
    if last_take == 0:
        return (full_frames - 1) * DISC_FRAME_STRIDE + off_r + DISC_CHANNEL_CHUNK
    return full_frames * DISC_FRAME_STRIDE + off_r + last_take


def convert_stream_track(header_bytes, disc_payload_bytes):
    """Convert one PS2 stream track payload into verbatim tTrackHeader + P2AD header + ADPCM."""
    num_streams, streams = parse_track_header_streams(header_bytes)
    if num_streams == 4:
        len_l, freq_l, _ = streams[2]
        len_r, freq_r, _ = streams[3]
        off_l, off_r = DISC_EQ_SKIP, DISC_EQ_SKIP + DISC_CHANNEL_CHUNK
        channels = 2
    elif num_streams == 2:
        len_l, freq_l, _ = streams[0]
        len_r, freq_r, _ = streams[1]
        off_l, off_r = 0, DISC_CHANNEL_CHUNK
        channels = 2
    elif num_streams == 1:
        len_l, freq_l, _ = streams[0]
        len_r, freq_r = len_l, freq_l
        off_l, off_r = 0, 0
        channels = 1
    else:
        raise AudioError(f"unsupported track NumStreams {num_streams}")

    if not (P2AD_MIN_SAMPLE_RATE <= freq_l <= P2AD_MAX_SAMPLE_RATE) or (
        channels == 2 and freq_l != freq_r
    ):
        raise AudioError(f"invalid stream sample rates ({freq_l}, {freq_r}) for NumStreams={num_streams}")

    ch_bytes = (min(len_l, len_r) // ADPCM_BLOCK_BYTES) * ADPCM_BLOCK_BYTES
    num_blocks = ch_bytes // ADPCM_BLOCK_BYTES
    total_frames = num_blocks * ADPCM_BLOCK_SAMPLES
    if total_frames <= 0:
        raise AudioError(f"stream track has zero decoded frames (len_l={len_l}, len_r={len_r})")
    _validate_p2ad_track_bounds(num_blocks, channels, total_frames)

    if channels == 1:
        if ch_bytes > len(disc_payload_bytes):
            raise AudioError(f"mono track payload truncated ({len(disc_payload_bytes)} < {ch_bytes})")
        interleaved = bytes(disc_payload_bytes[:ch_bytes])
    else:
        out_parts = []
        remaining = ch_bytes
        frame_pos = 0
        while remaining > 0:
            take = min(DISC_CHANNEL_CHUNK, remaining)
            end_r = frame_pos + off_r + take
            if end_r > len(disc_payload_bytes):
                raise AudioError(
                    f"stereo track payload truncated at frame offset 0x{frame_pos:x} "
                    f"(need {end_r}, have {len(disc_payload_bytes)})"
                )
            left_chunk = disc_payload_bytes[frame_pos + off_l : frame_pos + off_l + take]
            right_chunk = disc_payload_bytes[frame_pos + off_r : frame_pos + off_r + take]
            out_parts.append(interleave_stereo_adpcm_chunks(left_chunk, right_chunk))
            remaining -= take
            frame_pos += DISC_FRAME_STRIDE
        interleaved = b"".join(out_parts)

    try:
        p2ad_header = P2AD_HEADER.pack(
            P2AD_MAGIC,
            freq_l,
            channels,
            total_frames,
            P2AD_CHUNK_BYTES,
        )
    except struct.error as err:
        raise AudioError(f"failed to pack P2AD header: {err}") from None
    payload_bytes = len(p2ad_header) + len(interleaved)
    return header_bytes + p2ad_header + interleaved, payload_bytes


def convert_stream_track_streaming(src_file, track_disc_offset, disc_payload_len, dst_file):
    """Stream-convert one PS2 track directly from disc file handle to output pack file handle."""
    if track_disc_offset < 0 or disc_payload_len < 0:
        raise AudioError(
            f"invalid stream track span (offset={track_disc_offset}, length={disc_payload_len})"
        )
    src_file.seek(track_disc_offset)
    header_bytes = src_file.read(TRACK_HEADER_BYTES)
    if len(header_bytes) != TRACK_HEADER_BYTES:
        raise AudioError(f"truncated track header at disc offset 0x{track_disc_offset:x}")
    num_streams, streams = parse_track_header_streams(header_bytes)

    if num_streams == 4:
        len_l, freq_l, _ = streams[2]
        len_r, freq_r, _ = streams[3]
        off_l, off_r = DISC_EQ_SKIP, DISC_EQ_SKIP + DISC_CHANNEL_CHUNK
        channels = 2
    elif num_streams == 2:
        len_l, freq_l, _ = streams[0]
        len_r, freq_r, _ = streams[1]
        off_l, off_r = 0, DISC_CHANNEL_CHUNK
        channels = 2
    elif num_streams == 1:
        len_l, freq_l, _ = streams[0]
        len_r, freq_r = len_l, freq_l
        off_l, off_r = 0, 0
        channels = 1
    else:
        raise AudioError(f"unsupported track NumStreams {num_streams}")

    if not (P2AD_MIN_SAMPLE_RATE <= freq_l <= P2AD_MAX_SAMPLE_RATE) or (
        channels == 2 and freq_l != freq_r
    ):
        raise AudioError(f"invalid stream sample rates ({freq_l}, {freq_r}) for NumStreams={num_streams}")

    ch_bytes = (min(len_l, len_r) // ADPCM_BLOCK_BYTES) * ADPCM_BLOCK_BYTES
    num_blocks = ch_bytes // ADPCM_BLOCK_BYTES
    total_frames = num_blocks * ADPCM_BLOCK_SAMPLES
    if total_frames <= 0:
        raise AudioError(f"stream track has zero decoded frames (len_l={len_l}, len_r={len_r})")
    _validate_p2ad_track_bounds(num_blocks, channels, total_frames)

    # Validate full source payload availability before writing any bytes to dst_file.
    required_payload = _required_disc_payload_bytes(ch_bytes, channels, off_r)
    if disc_payload_len < required_payload:
        raise AudioError(
            f"stream track payload truncated ({disc_payload_len} < {required_payload})"
        )
    payload_start = src_file.tell()
    src_file.seek(0, 2)
    available_bytes = src_file.tell() - payload_start
    src_file.seek(payload_start)
    if available_bytes < required_payload:
        raise AudioError(
            f"unexpected EOF before stream track payload completes "
            f"({available_bytes} < {required_payload})"
        )

    try:
        p2ad_header = P2AD_HEADER.pack(
            P2AD_MAGIC,
            freq_l,
            channels,
            total_frames,
            P2AD_CHUNK_BYTES,
        )
    except struct.error as err:
        raise AudioError(f"failed to pack P2AD header: {err}") from None
    dst_file.write(header_bytes)
    dst_file.write(p2ad_header)

    if channels == 1:
        remaining = ch_bytes
        while remaining > 0:
            chunk = src_file.read(min(COPY_CHUNK_BYTES, remaining))
            if not chunk:
                raise AudioError("unexpected EOF reading mono stream track")
            dst_file.write(chunk)
            remaining -= len(chunk)
        return P2AD_HEADER.size + ch_bytes

    remaining = ch_bytes
    frame_pos = 0
    while remaining > 0:
        take = min(DISC_CHANNEL_CHUNK, remaining)
        frame_read = min(DISC_FRAME_STRIDE, disc_payload_len - frame_pos)
        if frame_read < off_r + take:
            raise AudioError(
                f"stereo track truncated at frame offset 0x{frame_pos:x} "
                f"(need {off_r + take}, available {frame_read})"
            )
        frame_data = src_file.read(frame_read)
        if len(frame_data) != frame_read:
            raise AudioError("unexpected EOF reading stereo stream frame")
        dst_file.write(
            interleave_stereo_adpcm_chunks(
                frame_data[off_l : off_l + take],
                frame_data[off_r : off_r + take],
            )
        )
        remaining -= take
        frame_pos += frame_read

    return P2AD_HEADER.size + ch_bytes * 2


def _copy_disc_span(src_file, offset, size, dst_path):
    dst_path.parent.mkdir(parents=True, exist_ok=True)
    src_file.seek(offset)
    remaining = size
    try:
        with dst_path.open("wb") as dst_file:
            while remaining > 0:
                chunk = src_file.read(min(COPY_CHUNK_BYTES, remaining))
                if not chunk:
                    raise AudioError(f"unexpected EOF while copying {dst_path.name}")
                dst_file.write(chunk)
                remaining -= len(chunk)
    except BaseException:
        dst_path.unlink(missing_ok=True)
        raise


def _read_all_bank_sound_counts(source, sfx_pack_names, bank_entries):
    sfx_spans = {
        idx: source.span(f"AUDIO/SFX/{name}01.PAK")
        for idx, name in enumerate(sfx_pack_names)
    }
    counts = []
    for bank_id, (pack_idx, offset, size) in enumerate(bank_entries):
        if pack_idx not in sfx_spans:
            raise AudioError(
                f"BANKLKUP.DAT bank {bank_id} references invalid SFX pack index {pack_idx}"
            )
        base, span_size = sfx_spans[pack_idx]
        if offset + BANK_HEADER_BYTES + size > span_size:
            raise AudioError(
                f"BANKLKUP.DAT bank {bank_id} ({sfx_pack_names[pack_idx]}) exceeds pack size "
                f"({offset + BANK_HEADER_BYTES + size} > {span_size})"
            )
        source.file.seek(base + offset)
        raw = source.file.read(2)
        if len(raw) != 2:
            raise AudioError(f"truncated bank header in SFX pack {sfx_pack_names[pack_idx]}")
        (count,) = struct.unpack("<H", raw)
        if count > BANK_HEADER_SOUNDS:
            raise AudioError(
                f"BANKLKUP.DAT bank {bank_id} sound count {count} exceeds {BANK_HEADER_SOUNDS}"
            )
        counts.append(count)
    return counts, sfx_spans


def _require_pack_index(pack_names, name, table_label):
    try:
        return pack_names.index(name)
    except ValueError:
        raise AudioError(f"{table_label} does not contain required pack {name!r}") from None


def extract_ps2_audio_metadata(source, game_source_dir=None, flags=PS2A_FLAG_SFX_ADPCM | PS2A_FLAG_STREAMS_ADPCM):
    """Extract Ps2AudioConfig and cutscene track permutation dynamically from a PS2 disc."""
    boot_name = parse_system_cnf_boot_file(source.read("SYSTEM.CNF"))
    elf_bytes = source.read(boot_name)
    segments = parse_elf_segments(elf_bytes)

    cutscene_overlay_name = None
    for candidate in ("CUTSCENE.NM", "CUTSCENE.PM"):
        if candidate in source.files:
            cutscene_overlay_name = candidate
            break
    if cutscene_overlay_name is None:
        raise AudioError("disc lacks both CUTSCENE.NM and CUTSCENE.PM")
    overlay_bytes = source.read(cutscene_overlay_name)

    sfx_pack_names = parse_pack_names(source.read("AUDIO/CONFIG/PAKFILES.DAT"), PAK_FILE_ENTRY.size)
    bank_entries = parse_lookup_table(source.read("AUDIO/CONFIG/BANKLKUP.DAT"), "BANKLKUP.DAT")
    trak_entries = parse_lookup_table(source.read("AUDIO/CONFIG/TRAKLKUP.DAT"), "TRAKLKUP.DAT")
    bank_sound_counts, _ = _read_all_bank_sound_counts(source, sfx_pack_names, bank_entries)

    script_pack_idx = _require_pack_index(sfx_pack_names, "SCRIPT", "PAKFILES.DAT")
    script_bank_ids = [idx for idx, (pack, _, _) in enumerate(bank_entries) if pack == script_pack_idx]
    if not script_bank_ids:
        raise AudioError("BANKLKUP.DAT contains no SCRIPT banks")
    script_range = (min(script_bank_ids), max(script_bank_ids))

    script_banks_lookup, script_null_bank = scan_script_banks_and_null(
        elf_bytes, segments, script_bank_range=script_range
    )
    num_banks = len(bank_sound_counts)
    if script_null_bank >= num_banks:
        raise AudioError(f"script_null_bank {script_null_bank} >= total banks {num_banks}")
    if any(bank >= num_banks for bank in script_banks_lookup):
        raise AudioError(f"script_banks_lookup references bank >= total banks {num_banks}")
    scanner_bank_base = find_scanner_bank_base(
        bank_sound_counts,
        [pack for pack, _, _ in bank_entries],
        elf_bytes=elf_bytes,
        segments=segments,
        script_pack_id=script_pack_idx,
    )
    if scanner_bank_base + len(SCANNER_BANK_SOUND_COUNTS) > num_banks:
        raise AudioError(f"scanner_bank_base {scanner_bank_base} exceeds total banks {num_banks}")
    speech_tables = scan_speech_tables(elf_bytes)

    pc_ctx_rows, muffled_ids = load_pc_speech_context_spec(game_source_dir)
    removed_ctx_ids = derive_removed_context_ids(
        pc_ctx_rows,
        speech_tables["speech_context_lookup"],
        candidate_removed_ids=muffled_ids,
    )
    validate_speech_bounds(speech_tables, bank_sound_counts, removed_ctx_ids=removed_ctx_ids)

    ps2_cutscene_entries = scan_cutscene_table(
        elf_bytes, segments, overlay_bytes, num_tracks=len(trak_entries)
    )
    pc_cutscene_map = load_pc_cutscene_map(game_source_dir)
    cutscene_perm = build_cutscene_permutation(ps2_cutscene_entries, pc_cutscene_map)

    config = Ps2AudioConfig(
        flags=flags,
        script_null_bank=script_null_bank,
        scanner_bank_base=scanner_bank_base,
        removed_ctx_ids=removed_ctx_ids,
        script_banks_lookup=script_banks_lookup,
        gen_speech_lookup=speech_tables["gen_speech_lookup"],
        ply_rows=speech_tables["ply_rows"],
        ply_speech_lookup=speech_tables["ply_speech_lookup"],
        gfd_rows=speech_tables["gfd_rows"],
        gfd_speech_lookup=speech_tables["gfd_speech_lookup"],
        ctx_rows=speech_tables["ctx_rows"],
        speech_context_lookup=speech_tables["speech_context_lookup"],
    )
    return {
        "boot_elf": boot_name,
        "cutscene_overlay": cutscene_overlay_name,
        "config": config,
        "cutscene_permutation": cutscene_perm,
        "cutscene_count": len(ps2_cutscene_entries),
        "bank_sound_counts": bank_sound_counts,
    }


def _parse_pack_filter(filter_spec, all_names, label):
    if filter_spec is None:
        return set(all_names)
    if isinstance(filter_spec, str):
        stripped = filter_spec.strip()
        if stripped.lower() == "none" or not stripped:
            return set()
        items = [part.strip().upper() for part in stripped.split(",") if part.strip()]
    else:
        items = [part.upper() for part in filter_spec]
    valid = {name.upper(): name for name in all_names}
    unknown = [item for item in items if item not in valid]
    if unknown:
        raise AudioError(f"unknown {label} pack names: {', '.join(unknown)}")
    return {valid[item] for item in items}


def convert_audio(
    image_path,
    output_dir,
    game_source_dir=None,
    sfx_packs=None,
    stream_packs=None,
):
    """Convert PS2 audio configs, SFX packs, and P2AD stream packs into output_dir."""
    image_path = Path(image_path)
    output_dir = Path(output_dir)
    source = disc.DiscImage(image_path)
    try:
        meta = extract_ps2_audio_metadata(source, game_source_dir=game_source_dir)
        config = meta["config"]
        cutscene_perm = meta["cutscene_permutation"]

        sfx_pack_names = parse_pack_names(
            source.read("AUDIO/CONFIG/PAKFILES.DAT"), PAK_FILE_ENTRY.size
        )
        strm_pack_names = parse_pack_names(
            source.read("AUDIO/CONFIG/STRMPAKS.DAT"), STRM_PAK_ENTRY.size
        )
        bank_entries = parse_lookup_table(
            source.read("AUDIO/CONFIG/BANKLKUP.DAT"), "BANKLKUP.DAT"
        )
        trak_entries = parse_lookup_table(
            source.read("AUDIO/CONFIG/TRAKLKUP.DAT"), "TRAKLKUP.DAT"
        )

        selected_sfx = _parse_pack_filter(sfx_packs, sfx_pack_names, "SFX")
        selected_streams = _parse_pack_filter(stream_packs, strm_pack_names, "stream")
        full_sfx = selected_sfx == set(sfx_pack_names)
        full_streams = selected_streams == set(strm_pack_names)
        write_configs = full_sfx and full_streams

        cfg_dir = output_dir / "audio" / "CONFIG"
        sfx_dir = output_dir / "audio" / "sfx"
        strm_dir = output_dir / "audio" / "streams"
        if write_configs:
            cfg_dir.mkdir(parents=True, exist_ok=True)
        if selected_sfx:
            sfx_dir.mkdir(parents=True, exist_ok=True)
        if selected_streams:
            strm_dir.mkdir(parents=True, exist_ok=True)

        # Convert SFX packs and compute updated GENRL offsets and slot sizes.
        genrl_pack_idx = _require_pack_index(sfx_pack_names, "GENRL", "PAKFILES.DAT")
        updated_bank_entries = list(bank_entries)
        genrl_new_sizes = {}
        sfx_written = {}

        for pack_idx, name in enumerate(sfx_pack_names):
            disc_path = f"AUDIO/SFX/{name}01.PAK"
            span_offset, span_size = source.span(disc_path)
            if name == "GENRL":
                if name in selected_sfx:
                    dst_path = sfx_dir / name
                    try:
                        with dst_path.open("wb") as dst_file:
                            updated_bank_entries, genrl_new_sizes = rebuild_genrl_pack(
                                source.file,
                                span_offset,
                                bank_entries,
                                genrl_pack_idx,
                                dst_file,
                                src_span_size=span_size,
                            )
                    except BaseException:
                        dst_path.unlink(missing_ok=True)
                        raise
                    sfx_written[name] = dst_path.stat().st_size
            elif name in selected_sfx:
                dst_path = sfx_dir / name
                _copy_disc_span(source.file, span_offset, span_size, dst_path)
                sfx_written[name] = dst_path.stat().st_size

        min_slot_sizes = {
            slot_idx: genrl_new_sizes[bank_id]
            for bank_id, (_, slot_idx, _) in GENRL_REINDEX_SPECS.items()
            if bank_id in genrl_new_sizes
        }

        # Convert selected stream packs and compute updated TRAKLKUP entries.
        converted_trak_entries = list(trak_entries)
        streams_written = {}
        tracks_converted = 0

        tracks_by_pack = {idx: [] for idx in range(len(strm_pack_names))}
        for tid, (pack_idx, offset, size) in enumerate(trak_entries):
            if pack_idx not in tracks_by_pack:
                raise AudioError(
                    f"TRAKLKUP.DAT track {tid} references invalid stream pack index {pack_idx}"
                )
            tracks_by_pack[pack_idx].append((tid, offset, size))

        for pack_idx, name in enumerate(strm_pack_names):
            if name not in selected_streams:
                continue
            disc_path = f"AUDIO/STREAMS/{name}.PAK"
            span_offset, span_size = source.span(disc_path)
            pack_tracks = sorted(tracks_by_pack[pack_idx], key=lambda item: item[1])
            dst_path = strm_dir / name
            out_offset = 0
            prev_end = 0
            try:
                with dst_path.open("wb") as dst_file:
                    for tid, src_offset, src_size in pack_tracks:
                        if src_offset < prev_end:
                            raise AudioError(
                                f"TRAKLKUP.DAT track {tid} ({name}) at offset {src_offset} "
                                f"overlaps previous track ending at {prev_end}"
                            )
                        if src_offset + TRACK_HEADER_BYTES + src_size > span_size:
                            raise AudioError(
                                f"TRAKLKUP.DAT track {tid} ({name}) exceeds pack size "
                                f"({src_offset + TRACK_HEADER_BYTES + src_size} > {span_size})"
                            )
                        prev_end = src_offset + TRACK_HEADER_BYTES + src_size
                        payload_bytes = convert_stream_track_streaming(
                            source.file,
                            span_offset + src_offset,
                            src_size,
                            dst_file,
                        )
                        if (
                            out_offset > 0x7FFFFFFF
                            or payload_bytes > 0x7FFFFFFF
                            or out_offset + TRACK_HEADER_BYTES + payload_bytes > 0x7FFFFFFF
                        ):
                            raise AudioError(
                                f"stream pack {name} track {tid} exceeds signed 32-bit pack offset limit"
                            )
                        converted_trak_entries[tid] = (pack_idx, out_offset, payload_bytes)
                        out_offset += TRACK_HEADER_BYTES + payload_bytes
                        tracks_converted += 1
            except BaseException:
                dst_path.unlink(missing_ok=True)
                raise
            streams_written[name] = dst_path.stat().st_size

        ps2audio_bytes = serialize_ps2audio_dat(config)
        config_files = {}
        if write_configs:
            # Apply the cutscene permutation to TrakLkup.dat only for complete conversions.
            final_trak_entries = list(converted_trak_entries)
            for pc_id, ps2_id in cutscene_perm.items():
                final_trak_entries[pc_id] = converted_trak_entries[ps2_id]

            bankslot_bytes = convert_bankslot_data(
                source.read("AUDIO/CONFIG/BANKSLOT.DAT"), min_slot_sizes=min_slot_sizes
            )
            eventvol_bytes = convert_eventvol_data(source.read("AUDIO/CONFIG/EVENTVOL.DAT"))
            pakfiles_bytes = serialize_pakfiles_dat(sfx_pack_names)
            strmpaks_bytes = serialize_strmpaks_dat(strm_pack_names)
            banklkup_bytes = serialize_lookup_table(updated_bank_entries)
            traklkup_bytes = serialize_lookup_table(final_trak_entries)

            config_files = {
                "BankLkup.dat": banklkup_bytes,
                "BankSlot.dat": bankslot_bytes,
                "EventVol.dat": eventvol_bytes,
                "PakFiles.dat": pakfiles_bytes,
                "StrmPaks.dat": strmpaks_bytes,
                "TrakLkup.dat": traklkup_bytes,
                "PS2AUDIO.DAT": ps2audio_bytes,
            }
            for filename, blob in config_files.items():
                (cfg_dir / filename).write_bytes(blob)

        return {
            "boot_elf": meta["boot_elf"],
            "cutscene_overlay": meta["cutscene_overlay"],
            "ps2audio_bytes": len(ps2audio_bytes),
            "script_null_bank": config.script_null_bank,
            "scanner_bank_base": config.scanner_bank_base,
            "removed_ctx_ids": list(config.removed_ctx_ids),
            "ply_rows": config.ply_rows,
            "gfd_rows": config.gfd_rows,
            "ctx_rows": config.ctx_rows,
            "cutscene_permutation": cutscene_perm,
            "genrl_expanded_sizes": genrl_new_sizes,
            "config_sizes": {name: len(blob) for name, blob in config_files.items()},
            "sfx_sizes": sfx_written,
            "stream_sizes": streams_written,
            "tracks_converted": tracks_converted,
        }
    finally:
        source.close()


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Convert PS2 GTA San Andreas audio banks, tables, and streams to native ADPCM."
    )
    parser.add_argument("--disc", type=Path, required=True, help="PS2 ISO 9660 disc image")
    parser.add_argument("--output", type=Path, required=True, help="output game root directory")
    parser.add_argument(
        "--source",
        type=Path,
        default=None,
        help="path to engine src/Game directory for PC reference headers",
    )
    parser.add_argument(
        "--sfx-packs",
        default=None,
        help="optional comma-separated SFX pack names or 'none' (default: all)",
    )
    parser.add_argument(
        "--stream-packs",
        default=None,
        help="optional comma-separated stream pack names or 'none' (default: all)",
    )
    parser.add_argument(
        "--report",
        type=Path,
        default=None,
        help="optional JSON path to write the conversion summary",
    )
    options = parser.parse_args(argv)
    try:
        summary = convert_audio(
            options.disc.resolve(),
            options.output,
            game_source_dir=options.source,
            sfx_packs=options.sfx_packs,
            stream_packs=options.stream_packs,
        )
    except (OSError, disc.DiscError, AudioError) as error:
        print(f"audio: {error}", file=sys.stderr)
        return 2

    if options.report is not None:
        try:
            options.report.parent.mkdir(parents=True, exist_ok=True)
            options.report.write_text(
                json.dumps(summary, indent=2, sort_keys=True) + "\n", encoding="utf-8"
            )
        except OSError as error:
            print(f"audio: {error}", file=sys.stderr)
            return 2

    print(
        f"converted {summary['boot_elf']} ({summary['cutscene_overlay']}): "
        f"PS2AUDIO.DAT={summary['ps2audio_bytes']}B, "
        f"{len(summary['sfx_sizes'])} SFX packs, "
        f"{len(summary['stream_sizes'])} stream packs ({summary['tracks_converted']} tracks), "
        f"{len(summary['cutscene_permutation'])} cutscene remaps"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
