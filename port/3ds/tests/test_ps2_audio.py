#!/usr/bin/env python3
"""Synthetic unit tests for the PlayStation 2 audio converter and binary formats."""

import io
from pathlib import Path
import struct
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "port" / "3ds" / "tools" / "ps2-world"))
sys.path.insert(0, str(ROOT / "port" / "3ds" / "tests"))

import audio
from test_ps2_world import disc_image


def make_adpcm_block(shift, filt, flags, nibbles):
    """Pack 28 signed 4-bit nibbles into one 16-byte Sony SPU-ADPCM block."""
    if len(nibbles) != 28:
        raise ValueError("SPU-ADPCM block requires 28 nibbles")
    header = ((filt & 0x07) << 4) | (shift & 0x0F)
    body = bytearray(14)
    for idx in range(14):
        lo = nibbles[idx * 2] & 0x0F
        hi = nibbles[idx * 2 + 1] & 0x0F
        body[idx] = lo | (hi << 4)
    return bytes([header, flags & 0xFF]) + bytes(body)


def make_track_header(beats, stream_specs, num_streams):
    """Build an 8,068-byte PS2 tTrackHeader with given beats and stream entries."""
    buf = bytearray(audio.TRACK_HEADER_BYTES)
    for idx, (time_ms, beat_type) in enumerate(beats):
        struct.pack_into("<ii", buf, idx * 8, time_ms, beat_type)
    for idx, (num_bytes, freq, headroom) in enumerate(stream_specs):
        audio.TRACK_STREAM_ENTRY.pack_into(buf, 8000 + idx * 8, num_bytes, freq, headroom)
    struct.pack_into("<h", buf, 8064, num_streams)
    return bytes(buf)


def make_sfx_bank(sounds):
    """Build a 4,804-byte tBankHeader and concatenated payload from sound tuples."""
    header = bytearray(audio.BANK_HEADER_BYTES)
    struct.pack_into("<HH", header, 0, len(sounds), 0)
    payload = bytearray()
    for idx, (data, loop_off, freq, headroom) in enumerate(sounds):
        audio.BANK_SOUND_ENTRY.pack_into(
            header,
            4 + idx * audio.BANK_SOUND_ENTRY.size,
            len(payload),
            loop_off,
            freq,
            headroom,
        )
        payload.extend(data)
    return bytes(header), bytes(payload)


def encode_mips_i(op, rs, rt, imm):
    """Assemble one 32-bit little-endian MIPS I-type instruction word."""
    return ((op & 0x3F) << 26) | ((rs & 31) << 21) | ((rt & 31) << 16) | (imm & 0xFFFF)


def build_synthetic_elf_and_overlay(
    script_banks,
    script_null_bank=159,
    scanner_base=357,
    ply_rows=107,
    gfd_rows=116,
    ctx_rows=354,
    cutscene_entries=None,
):
    """Build a minimal ELF32 binary and CUTSCENE overlay for signature-scanner testing."""
    p_offset = 0x100
    p_vaddr = 0x100000
    data = bytearray()

    # Reserve space for MIPS instructions at the start of the loaded segment.
    code_size = 0x400
    data.extend(bytes(code_size))

    def align16():
        rem = len(data) & 15
        if rem:
            data.extend(bytes(16 - rem))

    # Place gScriptBanksLookup[30] in .data and record its virtual address.
    align16()
    sbl_va = p_vaddr + len(data)
    data.extend(struct.pack(f"<{audio.SCRIPT_BANKS_COUNT}i", *script_banks))

    # Place gGenSpeechVoiceToBankLookup followed by 16-byte aligned gGenSpeechLookup.
    align16()
    data.extend(
        struct.pack(
            f"<{audio.GEN_SPEECH_VOICES}h",
            *range(audio.GEN_VOICE_BANK_START, audio.GEN_VOICE_BANK_START + audio.GEN_SPEECH_VOICES),
        )
    )
    align16()
    gen_table = bytearray(audio.GEN_SPEECH_ROWS * audio.GEN_SPEECH_VOICES * 2)
    for idx in range(len(gen_table)):
        gen_table[idx] = 255
    # Populate deterministic valid sound ranges for several voices and contexts.
    gen_table[0] = 0
    gen_table[1] = 2
    gen_table[(10 * audio.GEN_SPEECH_VOICES + 5) * 2] = 3
    gen_table[(10 * audio.GEN_SPEECH_VOICES + 5) * 2 + 1] = 7
    data.extend(gen_table)

    # Place gPlySpeechVoiceToBankLookup followed by 16-byte aligned gPlySpeechLookup.
    align16()
    data.extend(
        struct.pack(
            f"<{audio.PLY_SPEECH_VOICES}h",
            *range(audio.PLY_VOICE_BANK_START, audio.PLY_VOICE_BANK_START + audio.PLY_SPEECH_VOICES),
        )
    )
    align16()
    ply_vals = [-1] * (ply_rows * audio.PLY_SPEECH_VOICES * 2)
    ply_vals[0], ply_vals[1] = 0, 1
    ply_vals[((ply_rows - 1) * audio.PLY_SPEECH_VOICES + 3) * 2] = 2
    ply_vals[((ply_rows - 1) * audio.PLY_SPEECH_VOICES + 3) * 2 + 1] = 4
    data.extend(struct.pack(f"<{len(ply_vals)}h", *ply_vals))

    # Place gGfdSpeechVoiceToBankLookup followed by 16-byte aligned gGfdSpeechLookup.
    align16()
    data.extend(
        struct.pack(
            f"<{audio.GFD_SPEECH_VOICES}h",
            *range(audio.GFD_VOICE_BANK_START, audio.GFD_VOICE_BANK_START + audio.GFD_SPEECH_VOICES),
        )
    )
    align16()
    gfd_vals = [-1] * (gfd_rows * audio.GFD_SPEECH_VOICES * 2)
    gfd_vals[0], gfd_vals[1] = 0, 5
    gfd_vals[((gfd_rows - 1) * audio.GFD_SPEECH_VOICES + 2) * 2] = 1
    gfd_vals[((gfd_rows - 1) * audio.GFD_SPEECH_VOICES + 2) * 2 + 1] = 3
    data.extend(struct.pack(f"<{len(gfd_vals)}h", *gfd_vals))

    # Place gSpeechContextLookup rows terminated by the -1 sentinel row.
    align16()
    ctx_rows_data = []
    for row_idx in range(ctx_rows):
        if row_idx == 0:
            row = (0, -1, -1, -1, -1, -1, 7000, 0)
        elif row_idx == 1:
            row = (1, 10, -1, ply_rows - 1, -1, gfd_rows - 1, 7000, 0)
        else:
            row = (row_idx, 0, -1, 0, -1, 0, 7000, 0)
        ctx_rows_data.append(row)
        data.extend(struct.pack("<8h", *row))
    data.extend(struct.pack("<8h", -1, -1, -1, -1, -1, -1, -1, 0))

    # Place cutscene name strings and build the matching overlay table.
    if cutscene_entries is None:
        cutscene_entries = [
            ("BCESAR2", 626),
            ("GARAG1B", 691),
            ("GARAG1C", 692),
            ("GARAG3A", 690),
            ("TRUTH_1", 757),
            ("TRUTH_2", 758),
        ]
    align16()
    overlay = bytearray(0x80)
    for name, track_id in cutscene_entries:
        str_va = p_vaddr + len(data)
        data.extend(name.encode("latin1") + b"\x00")
        overlay.extend(struct.pack("<II", str_va, track_id))
    overlay.extend(struct.pack("<II", 0, 0))

    # Patch MIPS code for GetBankAndSoundFromScriptSlotAudioEvent and scanner banks.
    folded_va = (sbl_va - 1800 * 4) & 0xFFFFFFFF
    lo = folded_va & 0xFFFF
    hi = ((folded_va + 0x8000) >> 16) & 0xFFFF
    code_words = [
        encode_mips_i(0x0A, 3, 1, 1800),
        0,
        0,
        encode_mips_i(0x0A, 3, 1, 2000),
        encode_mips_i(0x0F, 0, 2, hi),
        encode_mips_i(0x09, 2, 2, lo),
        0,
        0,
        encode_mips_i(0x0D, 0, 2, 0xFFFF),
        0,
        encode_mips_i(0x09, 0, 2, script_null_bank),
        0,
        0,
        # Scanner bank immediates appearing in a compact code block.
        *(encode_mips_i(0x09, 0, 4, scanner_base + k) for k in range(6)),
    ]
    for idx, word in enumerate(code_words):
        struct.pack_into("<I", data, idx * 4, word)

    # Assemble ELF32 header and single PT_LOAD program header.
    elf = bytearray(p_offset)
    elf[0:4] = b"\x7fELF"
    elf[4] = 1
    elf[5] = 1
    elf[6] = 1
    struct.pack_into("<HHIIIIIHHHHHH", elf, 16, 2, 8, 1, p_vaddr, 52, 0, 0, 52, 32, 1, 40, 0, 0)
    struct.pack_into("<8I", elf, 52, 1, p_offset, p_vaddr, p_vaddr, len(data), len(data), 7, 16)
    elf.extend(data)
    return bytes(elf), bytes(overlay), {
        "gen": bytes(gen_table),
        "ply": tuple(ply_vals),
        "gfd": tuple(gfd_vals),
        "ctx": tuple(ctx_rows_data),
    }


class SpuAdpcmTests(unittest.TestCase):
    def test_silent_block_decodes_to_28_zero_samples(self):
        pcm = audio.decode_spu_adpcm(audio.SILENT_ADPCM_BLOCK)
        self.assertEqual(len(pcm), 28)
        self.assertEqual(list(pcm), [0] * 28)

    def test_all_filters_clamping_and_shift_overflow(self):
        # Filter 0 shift 12 decodes signed nibbles verbatim without prediction.
        nibbles = [k % 15 - 7 for k in range(28)]
        blk0 = make_adpcm_block(12, 0, 0, nibbles)
        self.assertEqual(list(audio.decode_spu_adpcm(blk0)), nibbles)

        # Shift values above 12 clamp to shift 9 per Sony SPU2 hardware behavior.
        blk_shift9 = make_adpcm_block(9, 0, 0, [3] * 28)
        blk_shift15 = make_adpcm_block(15, 0, 0, [3] * 28)
        self.assertEqual(audio.decode_spu_adpcm(blk_shift9), audio.decode_spu_adpcm(blk_shift15))

        # High gain filter 4 with max nibbles clamps cleanly to int16 bounds.
        blk_clip = make_adpcm_block(0, 4, 0, [7] * 14 + [-8] * 14)
        pcm_clip = audio.decode_spu_adpcm(blk_clip)
        self.assertEqual(max(pcm_clip), 32767)
        self.assertEqual(min(pcm_clip), -32768)

    def test_terminator_flag_07_mutes_output_and_resets_predictor(self):
        # True SPU2 terminator blocks (header 0x00, flags 0x07, repeated 0x77 or 0x00) mute output.
        blk_loud = make_adpcm_block(0, 2, 0, [7] * 28)
        for fill in (0x77, 0x00):
            blk_term = bytes((0x00, 0x07)) + bytes((fill,)) * 14
            blk_zero = make_adpcm_block(0, 2, 0, [0] * 28)
            pcm = audio.decode_spu_adpcm(blk_loud + blk_term + blk_zero)
            self.assertEqual(len(pcm), 84)
            self.assertNotEqual(list(pcm[:28]), [0] * 28)
            self.assertEqual(list(pcm[28:56]), [0] * 28)
            self.assertEqual(list(pcm[56:84]), [0] * 28)

        # Non-terminator blocks carrying flag 0x07 still decode normally.
        blk_non_term = make_adpcm_block(0, 2, 0x07, [7] * 28)
        pcm_non_term = audio.decode_spu_adpcm(blk_non_term)
        self.assertNotEqual(list(pcm_non_term), [0] * 28)

    def test_correlation_detects_exact_signal_and_lag(self):
        blocks = b"".join(
            make_adpcm_block(
                6,
                idx % 5,
                2,
                [((idx * 3 + n) % 13) - 6 for n in range(28)],
            )
            for idx in range(24)
        )
        pcm = audio.decode_spu_adpcm(blocks)
        corr_zero, lag_zero = audio.pcm_correlation(pcm, pcm, max_lag=16)
        self.assertGreater(corr_zero, 0.9999)
        self.assertEqual(lag_zero, 0)

        shifted = [0] * 7 + list(pcm[:-7])
        corr_shift, lag_shift = audio.pcm_correlation(pcm, shifted, max_lag=16)
        self.assertGreater(corr_shift, 0.99)
        self.assertEqual(lag_shift, 7)

        inverted = [-s for s in pcm]
        corr_inv, _ = audio.pcm_correlation(pcm, inverted, max_lag=0)
        self.assertLess(corr_inv, -0.99)


class StreamConversionTests(unittest.TestCase):
    def _make_channel_blocks(self, num_blocks, seed):
        return b"".join(
            make_adpcm_block(
                8,
                (blk + seed) % 5,
                2,
                [((blk * 5 + n + seed) % 15) - 7 for n in range(28)],
            )
            for blk in range(num_blocks)
        )

    def test_numstreams_4_drops_eq_and_preserves_beats_and_interleave(self):
        # Span two 64 KiB disc frames (4096 + 20 = 4116 blocks per channel).
        num_blocks = (audio.DISC_CHANNEL_CHUNK // 16) + 20
        ch_bytes = num_blocks * 16
        left_raw = self._make_channel_blocks(num_blocks, 1)
        right_raw = self._make_channel_blocks(num_blocks, 3)

        beats = [(1200, 1), (2400, 2), (3600, 33)]
        header = make_track_header(
            beats,
            [
                (2048, 750, 0),
                (2048, 750, 0),
                (ch_bytes, 24000, 0),
                (ch_bytes, 24000, 0),
            ],
            num_streams=4,
        )

        # Build two 0x21000 frames with non-zero 750 Hz EQ data in [0..0x1000).
        frame0 = (
            b"\xAA" * audio.DISC_EQ_SKIP
            + left_raw[: audio.DISC_CHANNEL_CHUNK]
            + right_raw[: audio.DISC_CHANNEL_CHUNK]
        )
        rem_l = left_raw[audio.DISC_CHANNEL_CHUNK :]
        rem_r = right_raw[audio.DISC_CHANNEL_CHUNK :]
        frame1 = (
            b"\xBB" * audio.DISC_EQ_SKIP
            + rem_l.ljust(audio.DISC_CHANNEL_CHUNK, b"\x00")
            + rem_r.ljust(audio.DISC_CHANNEL_CHUNK, b"\x00")
        )
        disc_payload = frame0 + frame1

        converted, payload_bytes = audio.convert_stream_track(header, disc_payload)
        self.assertEqual(payload_bytes, 16 + ch_bytes * 2)
        self.assertEqual(len(converted), audio.TRACK_HEADER_BYTES + payload_bytes)
        self.assertEqual(converted[: audio.TRACK_HEADER_BYTES], header)

        # Verify streaming conversion produces byte-identical output.
        stream_in = io.BytesIO(header + disc_payload)
        stream_out = io.BytesIO()
        stream_payload_bytes = audio.convert_stream_track_streaming(
            stream_in, 0, len(disc_payload), stream_out
        )
        self.assertEqual(stream_payload_bytes, payload_bytes)
        self.assertEqual(stream_out.getvalue(), converted)

        # Verify P2AD header and independent L/R decoding across the frame boundary.
        p2ad = converted[audio.TRACK_HEADER_BYTES :]
        magic, rate, ch, frames, chunk_b = audio.P2AD_HEADER.unpack_from(p2ad, 0)
        self.assertEqual(magic, b"P2AD")
        self.assertEqual(rate, 24000)
        self.assertEqual(ch, 2)
        self.assertEqual(frames, num_blocks * 28)
        self.assertEqual(chunk_b, 16)

        # Decode a slice spanning the 4096-block frame seam and compare with raw channels.
        decoded = audio.decode_p2ad_stream(p2ad, start_block=0, max_blocks=num_blocks)
        self.assertEqual(decoded["pcm"][0], audio.decode_spu_adpcm(left_raw))
        self.assertEqual(decoded["pcm"][1], audio.decode_spu_adpcm(right_raw))

    def test_numstreams_2_uses_0x21000_stride_and_drops_padding(self):
        # Two full 64 KiB frames with 0x1000 inter-frame zero pad plus trailing 0x1000 pad.
        num_blocks = (audio.DISC_CHANNEL_CHUNK // 16) * 2
        ch_bytes = num_blocks * 16
        left_raw = self._make_channel_blocks(num_blocks, 2)
        right_raw = self._make_channel_blocks(num_blocks, 4)

        beats = [(500, 1), (1000, 2)]
        header = make_track_header(
            beats,
            [(ch_bytes, 24000, 0), (ch_bytes, 24000, 0)],
            num_streams=2,
        )

        frame0 = (
            left_raw[: audio.DISC_CHANNEL_CHUNK]
            + right_raw[: audio.DISC_CHANNEL_CHUNK]
            + bytes(0x1000)
        )
        frame1 = (
            left_raw[audio.DISC_CHANNEL_CHUNK :]
            + right_raw[audio.DISC_CHANNEL_CHUNK :]
            + bytes(0x1000)
        )
        disc_payload = frame0 + frame1 + bytes(0x1000)

        converted, payload_bytes = audio.convert_stream_track(header, disc_payload)
        self.assertEqual(payload_bytes, 16 + ch_bytes * 2)
        self.assertEqual(len(converted), audio.TRACK_HEADER_BYTES + payload_bytes)
        self.assertEqual(converted[: audio.TRACK_HEADER_BYTES], header)

        # Verify every 16B L/R block matches original frames without padding contamination.
        p2ad = converted[audio.TRACK_HEADER_BYTES :]
        self.assertEqual(p2ad[16:32], left_raw[0:16])
        self.assertEqual(p2ad[32:48], right_raw[0:16])
        seam_blk = audio.DISC_CHANNEL_CHUNK // 16
        seam_off = 16 + seam_blk * 32
        self.assertEqual(p2ad[seam_off : seam_off + 16], left_raw[audio.DISC_CHANNEL_CHUNK : audio.DISC_CHANNEL_CHUNK + 16])
        self.assertEqual(p2ad[seam_off + 16 : seam_off + 32], right_raw[audio.DISC_CHANNEL_CHUNK : audio.DISC_CHANNEL_CHUNK + 16])

    def test_unequal_and_unaligned_channel_lengths_truncate_to_min_block_multiple(self):
        left_raw = self._make_channel_blocks(6, 1)
        right_raw = self._make_channel_blocks(5, 2)
        header = make_track_header(
            [],
            [(len(left_raw), 24000, 0), (len(right_raw) - 5, 24000, 0)],
            num_streams=2,
        )
        frame = left_raw.ljust(audio.DISC_CHANNEL_CHUNK, b"\x00") + right_raw.ljust(
            audio.DISC_CHANNEL_CHUNK, b"\x00"
        )
        converted, payload_bytes = audio.convert_stream_track(header, frame)
        # min(96, 75) // 16 == 4 blocks -> 4 * 28 = 112 frames, 4 * 32 = 128 ADPCM bytes.
        self.assertEqual(payload_bytes, 16 + 128)
        magic, rate, ch, frames, chunk_b = audio.P2AD_HEADER.unpack_from(
            converted, audio.TRACK_HEADER_BYTES
        )
        self.assertEqual((magic, rate, ch, frames, chunk_b), (b"P2AD", 24000, 2, 112, 16))

    def test_numstreams_1_mono_conversion_and_streaming_match(self):
        num_blocks = 12
        ch_bytes = num_blocks * 16
        mono_raw = self._make_channel_blocks(num_blocks, 5)
        beats = [(400, 1), (800, 2)]
        header = make_track_header(
            beats,
            [(ch_bytes, 22050, 0)],
            num_streams=1,
        )
        disc_payload = mono_raw + b"\xEE" * 64

        converted, payload_bytes = audio.convert_stream_track(header, disc_payload)
        self.assertEqual(payload_bytes, 16 + ch_bytes)
        self.assertEqual(len(converted), audio.TRACK_HEADER_BYTES + payload_bytes)
        self.assertEqual(converted[: audio.TRACK_HEADER_BYTES], header)

        stream_in = io.BytesIO(header + disc_payload)
        stream_out = io.BytesIO()
        stream_payload_bytes = audio.convert_stream_track_streaming(
            stream_in, 0, len(disc_payload), stream_out
        )
        self.assertEqual(stream_payload_bytes, payload_bytes)
        self.assertEqual(stream_out.getvalue(), converted)

        p2ad = converted[audio.TRACK_HEADER_BYTES :]
        magic, rate, ch, frames, chunk_b = audio.P2AD_HEADER.unpack_from(p2ad, 0)
        self.assertEqual((magic, rate, ch, frames, chunk_b), (b"P2AD", 22050, 1, num_blocks * 28, 16))
        decoded = audio.decode_p2ad_stream(p2ad)
        self.assertEqual(len(decoded["pcm"]), 1)
        self.assertEqual(decoded["pcm"][0], audio.decode_spu_adpcm(mono_raw))

        with self.assertRaises(audio.AudioError):
            audio.convert_stream_track(header, mono_raw[:-16])
        with self.assertRaises(audio.AudioError):
            audio.convert_stream_track_streaming(
                io.BytesIO(header + mono_raw[:-16]), 0, len(mono_raw) - 16, io.BytesIO()
            )

    def test_stream_conversion_rejects_invalid_sample_rate_and_zero_frames(self):
        block = self._make_channel_blocks(2, 1)
        for bad_rate in (0, 7999, 48001, 60000):
            hdr = make_track_header([], [(len(block), bad_rate, 0)], num_streams=1)
            with self.assertRaises(audio.AudioError):
                audio.convert_stream_track(hdr, block)
            dst = io.BytesIO()
            with self.assertRaises(audio.AudioError):
                audio.convert_stream_track_streaming(io.BytesIO(hdr + block), 0, len(block), dst)
            self.assertEqual(dst.getvalue(), b"")

        for zero_len in (0, 15):
            hdr_mono = make_track_header([], [(zero_len, 24000, 0)], num_streams=1)
            with self.assertRaises(audio.AudioError):
                audio.convert_stream_track(hdr_mono, block)
            dst = io.BytesIO()
            with self.assertRaises(audio.AudioError):
                audio.convert_stream_track_streaming(io.BytesIO(hdr_mono + block), 0, len(block), dst)
            self.assertEqual(dst.getvalue(), b"")

            hdr_stereo = make_track_header(
                [], [(len(block), 24000, 0), (zero_len, 24000, 0)], num_streams=2
            )
            frame = block.ljust(audio.DISC_CHANNEL_CHUNK, b"\x00") * 2
            with self.assertRaises(audio.AudioError):
                audio.convert_stream_track(hdr_stereo, frame)
            dst = io.BytesIO()
            with self.assertRaises(audio.AudioError):
                audio.convert_stream_track_streaming(io.BytesIO(hdr_stereo + frame), 0, len(frame), dst)
            self.assertEqual(dst.getvalue(), b"")

    def test_streaming_conversion_writes_zero_bytes_on_truncated_input_and_rejects_p2ad_overflow(self):
        block = self._make_channel_blocks(4, 2)
        hdr_mono = make_track_header([], [(len(block), 24000, 0)], num_streams=1)
        # Truncated disc_payload_len writes 0 bytes.
        dst = io.BytesIO()
        with self.assertRaises(audio.AudioError):
            audio.convert_stream_track_streaming(io.BytesIO(hdr_mono + block), 0, len(block) - 16, dst)
        self.assertEqual(dst.getvalue(), b"")
        # Truncated underlying src_file writes 0 bytes even if disc_payload_len claims enough.
        dst_eof = io.BytesIO()
        with self.assertRaises(audio.AudioError):
            audio.convert_stream_track_streaming(io.BytesIO(hdr_mono + block[:-16]), 0, len(block), dst_eof)
        self.assertEqual(dst_eof.getvalue(), b"")

        # Stereo truncated payload writes 0 bytes.
        hdr_stereo = make_track_header([], [(len(block), 24000, 0), (len(block), 24000, 0)], num_streams=2)
        short_stereo = block.ljust(audio.DISC_CHANNEL_CHUNK, b"\x00") + block[:-16]
        dst_st = io.BytesIO()
        with self.assertRaises(audio.AudioError):
            audio.convert_stream_track_streaming(
                io.BytesIO(hdr_stereo + short_stereo), 0, len(short_stereo), dst_st
            )
        self.assertEqual(dst_st.getvalue(), b"")

        # P2AD decoder upper bound exceeded (stereo max_blocks = (0x7FFFFFFF - 16) // 32).
        too_big = 0x80000000
        hdr_huge = make_track_header([], [(too_big, 24000, 0), (too_big, 24000, 0)], num_streams=2)
        with self.assertRaisesRegex(audio.AudioError, "P2AD decoder bounds"):
            audio.convert_stream_track(hdr_huge, b"")
        dst_huge = io.BytesIO()
        with self.assertRaisesRegex(audio.AudioError, "P2AD decoder bounds"):
            audio.convert_stream_track_streaming(io.BytesIO(hdr_huge), 0, too_big, dst_huge)
        self.assertEqual(dst_huge.getvalue(), b"")


class BankSlotAndGenrlTests(unittest.TestCase):
    def test_bankslot_strips_slot_0_bumps_sizes_and_recomputes_sram(self):
        num_ps2_slots = 46
        raw = bytearray(struct.pack("<H", num_ps2_slots))
        sram = 20496
        orig_sizes = [33792] + [10000 + idx * 64 for idx in range(45)]
        for idx, nb in enumerate(orig_sizes):
            slot = bytearray(audio.BANK_SLOT_BYTES)
            audio.BANK_SLOT_HEADER.pack_into(slot, 0, sram, nb, 0, 0, -1, 0)
            raw.extend(slot)
            sram += nb
        self.assertEqual(len(raw), 221722)

        converted = audio.convert_bankslot_data(
            bytes(raw), min_slot_sizes={0: 125856, 5: 280592, 17: 40064}
        )
        self.assertEqual(len(converted), 216902)
        (out_slots,) = struct.unpack_from("<H", converted, 0)
        self.assertEqual(out_slots, 45)

        expected_sram = 0
        for pc_idx in range(45):
            off = 2 + pc_idx * audio.BANK_SLOT_BYTES
            got_sram, got_nb, _, _, got_bank, _ = audio.BANK_SLOT_HEADER.unpack_from(converted, off)
            self.assertEqual(got_sram, expected_sram)
            self.assertEqual(got_bank, -1)
            expected_nb = orig_sizes[pc_idx + 1]
            if pc_idx == 0:
                expected_nb = max(expected_nb, 125856)
            elif pc_idx == 5:
                expected_nb = max(expected_nb, 280592)
            elif pc_idx == 17:
                expected_nb = max(expected_nb, 40064)
            self.assertEqual(got_nb, expected_nb)
            expected_sram += got_nb

    def test_genrl_59_74_143_reindex_and_banklkup_integrity(self):
        def tagged_sound(bank_id, snd_idx):
            body = bytes([(bank_id + snd_idx) & 0x7F, 0x02]) + bytes([snd_idx & 0xFF] * 14)
            loop = 16 if snd_idx % 3 == 0 else -1
            freq = 10000 + snd_idx * 50
            headroom = (snd_idx * 17) % 1000
            blocks = 2 if loop >= 0 else (1 + (snd_idx % 2))
            return (body * blocks, loop, freq, headroom)

        src_banks = {
            58: [tagged_sound(58, k) for k in range(4)],
            59: [tagged_sound(59, k) for k in range(26)],
            74: [tagged_sound(74, k) for k in range(12)],
            143: [tagged_sound(143, k) for k in range(85)],
            144: [tagged_sound(144, k) for k in range(3)],
        }
        pack_buf = bytearray()
        bank_entries = [(0, 0, 0)] * 150
        for bid in sorted(src_banks):
            hdr, pay = make_sfx_bank(src_banks[bid])
            bank_entries[bid] = (1, len(pack_buf), len(pay))
            pack_buf.extend(hdr)
            pack_buf.extend(pay)

        dst_buf = io.BytesIO()
        updated, new_sizes = audio.rebuild_genrl_pack(
            io.BytesIO(pack_buf), 0, bank_entries, 1, dst_buf
        )
        out_bytes = dst_buf.getvalue()

        # Verify contiguous bank offsets across the rebuilt GENRL pack.
        cursor = 0
        for bid in sorted(src_banks):
            pack, off, size = updated[bid]
            self.assertEqual(pack, 1)
            self.assertEqual(off, cursor)
            cursor += audio.BANK_HEADER_BYTES + size
        self.assertEqual(cursor, len(out_bytes))

        def read_out_bank(bid):
            _, off, size = updated[bid]
            hdr = out_bytes[off : off + audio.BANK_HEADER_BYTES]
            pay = out_bytes[off + audio.BANK_HEADER_BYTES : off + audio.BANK_HEADER_BYTES + size]
            (ns,) = struct.unpack_from("<H", hdr, 0)
            metas = [audio.BANK_SOUND_ENTRY.unpack_from(hdr, 4 + 12 * k) for k in range(ns)]
            slices = []
            for k, (so, lp, fr, hr) in enumerate(metas):
                eo = metas[k + 1][0] if k + 1 < ns else size
                slices.append((pay[so:eo], lp, fr, hr))
            return slices

        # Untouched banks remain byte-identical.
        self.assertEqual(read_out_bank(58), src_banks[58])
        self.assertEqual(read_out_bank(144), src_banks[144])

        # Check GENRL 59 (26 -> 31 sounds).
        out59 = read_out_bank(59)
        self.assertEqual(len(out59), 31)
        self.assertEqual(out59[0:3], src_banks[59][0:3])
        self.assertEqual(out59[3], src_banks[59][4])
        self.assertEqual(out59[4:8], src_banks[59][5:9])
        self.assertEqual(out59[9:20], src_banks[59][9:20])
        self.assertEqual(out59[23:29], src_banks[59][20:26])
        self.assertEqual(out59[29], src_banks[59][3])
        self.assertEqual(out59[30], src_banks[59][3])
        for dummy_idx in (8, 20, 21, 22):
            self.assertEqual(out59[dummy_idx], (audio.SILENT_ADPCM_BLOCK, -1, audio.SILENT_SOUND_FREQ, 0))
        self.assertEqual(new_sizes[59], updated[59][2])

        # Check GENRL 74 (12 -> 14 sounds).
        out74 = read_out_bank(74)
        self.assertEqual(len(out74), 14)
        self.assertEqual(out74[0:12], src_banks[74][0:12])
        for dummy_idx in (12, 13):
            self.assertEqual(out74[dummy_idx], (audio.SILENT_ADPCM_BLOCK, -1, audio.SILENT_SOUND_FREQ, 0))

        # Check GENRL 143 (85 -> 89 sounds).
        out143 = read_out_bank(143)
        self.assertEqual(len(out143), 89)
        self.assertEqual(out143[0:54], src_banks[143][0:54])
        self.assertEqual(out143[55:78], src_banks[143][54:77])
        self.assertEqual(out143[81:89], src_banks[143][77:85])
        for dummy_idx in (54, 78, 79, 80):
            self.assertEqual(out143[dummy_idx], (audio.SILENT_ADPCM_BLOCK, -1, audio.SILENT_SOUND_FREQ, 0))

        # Verify rebuild_genrl_pack rejects banks extending past src_span_size.
        with self.assertRaises(audio.AudioError):
            audio.rebuild_genrl_pack(
                io.BytesIO(pack_buf), 0, bank_entries, 1, io.BytesIO(), src_span_size=len(pack_buf) - 1
            )

        # Missing required GENRL reindex bank (e.g. bank 143 absent) raises AudioError.
        missing_143 = list(bank_entries)
        missing_143[143] = (0, 0, 0)
        with self.assertRaisesRegex(audio.AudioError, "missing required banks"):
            audio.rebuild_genrl_pack(io.BytesIO(pack_buf), 0, missing_143, 1, io.BytesIO())

        # Overlapping GENRL source bank spans raise AudioError.
        overlap_entries = list(bank_entries)
        overlap_entries[59] = (1, bank_entries[58][1] + 16, bank_entries[59][2])
        with self.assertRaisesRegex(audio.AudioError, "overlaps"):
            audio.rebuild_genrl_pack(io.BytesIO(pack_buf), 0, overlap_entries, 1, io.BytesIO())

        # reindex_sfx_bank rejects bad loop_off, unaligned loop_off, freq == 0, and non-16-byte-aligned sound.
        bad_loop_hdr, bad_loop_pay = make_sfx_bank([(audio.SILENT_ADPCM_BLOCK, 16, 12000, 0)])
        with self.assertRaisesRegex(audio.AudioError, "loop offset"):
            audio.reindex_sfx_bank(bad_loop_hdr, bad_loop_pay, (0,), expected_ps2_sounds=1)
        unaligned_loop_hdr, unaligned_loop_pay = make_sfx_bank([(audio.SILENT_ADPCM_BLOCK * 2, 8, 12000, 0)])
        with self.assertRaisesRegex(audio.AudioError, "16-byte aligned"):
            audio.reindex_sfx_bank(unaligned_loop_hdr, unaligned_loop_pay, (0,), expected_ps2_sounds=1)
        bad_freq_hdr, bad_freq_pay = make_sfx_bank([(audio.SILENT_ADPCM_BLOCK, -1, 0, 0)])
        with self.assertRaisesRegex(audio.AudioError, "sample rate"):
            audio.reindex_sfx_bank(bad_freq_hdr, bad_freq_pay, (0,), expected_ps2_sounds=1)
        bad_align_hdr, bad_align_pay = make_sfx_bank([(b"\x00" * 10, -1, 12000, 0)])
        with self.assertRaisesRegex(audio.AudioError, "16-byte ADPCM aligned"):
            audio.reindex_sfx_bank(bad_align_hdr, bad_align_pay, (0,), expected_ps2_sounds=1)

    def test_bankslot_rejects_excess_slots_and_uint32_sram_overflow(self):
        self.assertFalse(hasattr(audio, "GENRL_DUMMY_SLOTS"))

        # 62 PS2 slots -> 61 output slots, exceeding BANK_MAX_SLOTS (60).
        too_many = bytearray(struct.pack("<H", audio.BANK_MAX_SLOTS + 2))
        for _ in range(audio.BANK_MAX_SLOTS + 2):
            slot = bytearray(audio.BANK_SLOT_BYTES)
            audio.BANK_SLOT_HEADER.pack_into(slot, 0, 0, 1024, 0, 0, -1, 0)
            too_many.extend(slot)
        with self.assertRaises(audio.AudioError):
            audio.convert_bankslot_data(bytes(too_many))

        # 3 PS2 slots where the two retained slots overflow uint32 SRAM addressing.
        overflow = bytearray(struct.pack("<H", 3))
        for nb in (1024, 0x90000000, 0x80000000):
            slot = bytearray(audio.BANK_SLOT_BYTES)
            audio.BANK_SLOT_HEADER.pack_into(slot, 0, 0, nb, 0, 0, -1, 0)
            overflow.extend(slot)
        with self.assertRaises(audio.AudioError):
            audio.convert_bankslot_data(bytes(overflow))


class ElfScannerAndConfigTests(unittest.TestCase):
    def test_synthetic_elf_scan_ps2audio_roundtrip_and_cutscene_permutation(self):
        script_banks = [
            323, 320, 281, 159, 310, 159, 302, 249, 159, 296,
            346, 295, 314, 258, 251, 159, 159, 317, 324, 298,
            306, 334, 321, 322, 285, 279, 325, 292, 344, 345,
        ]
        elf_bytes, overlay_bytes, expected_speech = build_synthetic_elf_and_overlay(
            script_banks=script_banks,
            script_null_bank=159,
            scanner_base=357,
            ply_rows=107,
            gfd_rows=116,
            ctx_rows=354,
        )
        segments = audio.parse_elf_segments(elf_bytes)

        found_banks, found_null = audio.scan_script_banks_and_null(
            elf_bytes, segments, script_bank_range=(147, 364)
        )
        self.assertEqual(found_banks, tuple(script_banks))
        self.assertEqual(found_null, 159)

        # Build synthetic bank sound counts with unique scanner sequence at bank 357.
        bank_counts = [20] * 710
        bank_packs = [1] * 710
        for bid in range(147, 365):
            bank_packs[bid] = 3
        for k, sc in enumerate(audio.SCANNER_BANK_SOUND_COUNTS):
            bank_counts[357 + k] = sc

        found_scanner = audio.find_scanner_bank_base(
            bank_counts, bank_packs, elf_bytes=elf_bytes, segments=segments, script_pack_id=3
        )
        self.assertEqual(found_scanner, 357)

        speech = audio.scan_speech_tables(elf_bytes)
        self.assertEqual(speech["ply_rows"], 107)
        self.assertEqual(speech["gfd_rows"], 116)
        self.assertEqual(speech["ctx_rows"], 354)
        self.assertEqual(speech["gen_speech_lookup"], expected_speech["gen"])
        self.assertEqual(speech["ply_speech_lookup"], expected_speech["ply"])
        self.assertEqual(speech["gfd_speech_lookup"], expected_speech["gfd"])
        self.assertEqual(speech["speech_context_lookup"], expected_speech["ctx"])

        # Bounds check passes for valid tables and rejects an OOB sound index.
        audio.validate_speech_bounds(speech, bank_counts)
        bad_counts = list(bank_counts)
        bad_counts[audio.GEN_VOICE_BANK_START + 5] = 5
        with self.assertRaises(audio.AudioError):
            audio.validate_speech_bounds(speech, bad_counts)

        # Verify PS2AUDIO.DAT exact size (65,814 B) and full round-trip fidelity.
        cfg = audio.Ps2AudioConfig(
            flags=audio.PS2A_FLAG_SFX_ADPCM | audio.PS2A_FLAG_STREAMS_ADPCM,
            script_null_bank=found_null,
            scanner_bank_base=found_scanner,
            removed_ctx_ids=(117, 239, 284, 287, 290),
            script_banks_lookup=found_banks,
            gen_speech_lookup=speech["gen_speech_lookup"],
            ply_rows=speech["ply_rows"],
            ply_speech_lookup=speech["ply_speech_lookup"],
            gfd_rows=speech["gfd_rows"],
            gfd_speech_lookup=speech["gfd_speech_lookup"],
            ctx_rows=speech["ctx_rows"],
            speech_context_lookup=speech["speech_context_lookup"],
        )
        blob = audio.serialize_ps2audio_dat(cfg)
        self.assertEqual(len(blob), 65814)
        self.assertEqual(blob[:4], b"PS2A")
        parsed = audio.parse_ps2audio_dat(blob)
        self.assertEqual(parsed, cfg)

        # Verify cutscene table extraction and permutation map.
        ps2_cuts = audio.scan_cutscene_table(elf_bytes, segments, overlay_bytes, num_tracks=1922)
        pc_map = {
            "bcesar2": 626,
            "garag1b": 690,
            "garag1c": 691,
            "garag3a": 692,
            "truth_1": 758,
            "truth_2": 757,
        }
        perm = audio.build_cutscene_permutation(ps2_cuts, pc_map)
        self.assertEqual(perm, {690: 691, 691: 692, 692: 690, 758: 757, 757: 758})

        # Missing (0, 0) terminator sentinel in cutscene overlay must fail.
        with self.assertRaisesRegex(audio.AudioError, "terminator sentinel"):
            audio.scan_cutscene_table(elf_bytes, segments, overlay_bytes[:-8], num_tracks=1922)

    def test_system_cnf_eventvol_and_pack_tables(self):
        cnf = b"BOOT2 = cdrom0:\\SLES_525.41;1\r\nVER = 2.01\r\nVMODE = PAL\r\n"
        self.assertEqual(audio.parse_system_cnf_boot_file(cnf), "SLES_525.41")
        with self.assertRaises(audio.AudioError):
            audio.parse_system_cnf_boot_file(b"VER = 2.01\r\nVMODE = PAL\r\n")

        ev = audio.convert_eventvol_data(bytes(range(256)) * 180)
        self.assertEqual(len(ev), 45401)

        pak_names = ["FEET", "GENRL", "PAIN_A", "SCRIPT", "SPC_EA", "SPC_FA", "SPC_GA", "SPC_NA", "SPC_PA"]
        pak_blob = audio.serialize_pakfiles_dat(pak_names)
        self.assertEqual(len(pak_blob), 468)
        self.assertEqual(audio.parse_pack_names(pak_blob, audio.PAK_FILE_ENTRY.size), pak_names)

        strm_names = ["AA", "ADVERTS", "AMBIENCE", "BEATS", "CH", "CO", "CR", "CUTSCENE"]
        strm_blob = audio.serialize_strmpaks_dat(strm_names)
        self.assertEqual(len(strm_blob), 128)
        self.assertEqual(audio.parse_pack_names(strm_blob, audio.STRM_PAK_ENTRY.size), strm_names)

        # Lowercase pack names are normalized to upper-case.
        lower_blob = audio.serialize_pakfiles_dat(["genrl"])
        self.assertEqual(audio.parse_pack_names(lower_blob, audio.PAK_FILE_ENTRY.size), ["GENRL"])

        # Duplicate normalized pack names are rejected.
        dup_blob = audio.serialize_pakfiles_dat(["genrl", "GENRL"])
        with self.assertRaisesRegex(audio.AudioError, "duplicate pack name"):
            audio.parse_pack_names(dup_blob, audio.PAK_FILE_ENTRY.size)

        # Negative track disc offset raises AudioError.
        with self.assertRaises(audio.AudioError):
            audio.convert_stream_track_streaming(io.BytesIO(), -1, 0, io.BytesIO())

        # decode_p2ad_stream rejects invalid sample rate, unaligned payload, and negative max_blocks.
        bad_rate = audio.P2AD_HEADER.pack(audio.P2AD_MAGIC, 100, 1, 28, 16) + audio.SILENT_ADPCM_BLOCK
        with self.assertRaises(audio.AudioError):
            audio.decode_p2ad_stream(bad_rate)
        bad_stride = audio.P2AD_HEADER.pack(audio.P2AD_MAGIC, 24000, 2, 28, 16) + audio.SILENT_ADPCM_BLOCK * 2 + b"\x00"
        with self.assertRaises(audio.AudioError):
            audio.decode_p2ad_stream(bad_stride)
        good_p2ad = audio.P2AD_HEADER.pack(audio.P2AD_MAGIC, 24000, 1, 28, 16) + audio.SILENT_ADPCM_BLOCK
        with self.assertRaises(audio.AudioError):
            audio.decode_p2ad_stream(good_p2ad, max_blocks=-1)

    def test_derive_removed_context_ids_with_and_without_candidates(self):
        pc_ctx = [
            (0, -1, -1, -1, -1, -1, 7000, 0),
            (1, 5, -1, 0, -1, -1, 7000, 0),
            (2, -1, -1, 1, -1, -1, 2500, 0),
            (3, 6, 1, -1, 2, -1, 7000, 0),
            (4, -1, -1, -1, -1, 3, 7000, 0),
            (5, 7, 2, -1, 3, -1, 7000, 0),
        ]
        # Drop PC global IDs 2 and 4 and shift subsequent global IDs down.
        ps2_ctx = [
            (0, -1, -1, -1, -1, -1, 7000, 0),
            (1, 5, -1, 0, -1, -1, 7000, 0),
            (2, 6, 1, -1, 2, -1, 7000, 0),
            (3, 7, 2, -1, 3, -1, 7000, 0),
        ]
        self.assertEqual(
            audio.derive_removed_context_ids(pc_ctx, ps2_ctx, candidate_removed_ids=(2, 4)),
            (2, 4),
        )
        self.assertEqual(audio.derive_removed_context_ids(pc_ctx, ps2_ctx), (2, 4))

        # Cooldown differences on non-removed rows must not break fallback alignment.
        ps2_ctx_diff_cooldown = [
            (0, -1, -1, -1, -1, -1, 3500, 0),
            (1, 5, -1, 0, -1, -1, 4000, 0),
            (2, 6, 1, -1, 2, -1, 1500, 0),
            (3, 7, 2, -1, 3, -1, 9000, 0),
        ]
        self.assertEqual(audio.derive_removed_context_ids(pc_ctx, ps2_ctx_diff_cooldown), (2, 4))

        # Fallback alignment must still reject structurally mismatched remaining rows.
        ps2_ctx_corrupt = [
            (0, -1, -1, -1, -1, -1, 7000, 0),
            (1, 99, -1, 0, -1, -1, 7000, 0),
            (2, 6, 1, -1, 2, -1, 7000, 0),
            (3, 7, 2, -1, 3, -1, 7000, 0),
        ]
        with self.assertRaises(audio.AudioError):
            audio.derive_removed_context_ids(pc_ctx, ps2_ctx_corrupt)

    def test_ps2audio_dat_invariants_enforced_on_serialize_and_parse(self):
        base_gen = bytes([255]) * (audio.GEN_SPEECH_ROWS * audio.GEN_SPEECH_VOICES * 2)

        def make_cfg(**overrides):
            ply_rows = overrides.get("ply_rows", 2)
            gfd_rows = overrides.get("gfd_rows", 2)
            ctx_rows = overrides.get("ctx_rows", 4)
            params = {
                "flags": audio.PS2A_FLAG_SFX_ADPCM | audio.PS2A_FLAG_STREAMS_ADPCM,
                "script_null_bank": 159,
                "scanner_bank_base": 357,
                "removed_ctx_ids": (1, 3),
                "script_banks_lookup": tuple([159] * audio.SCRIPT_BANKS_COUNT),
                "gen_speech_lookup": base_gen,
                "ply_rows": ply_rows,
                "ply_speech_lookup": tuple([-1] * (ply_rows * audio.PLY_SPEECH_VOICES * 2)),
                "gfd_rows": gfd_rows,
                "gfd_speech_lookup": tuple([-1] * (gfd_rows * audio.GFD_SPEECH_VOICES * 2)),
                "ctx_rows": ctx_rows,
                "speech_context_lookup": tuple((i, -1, -1, -1, -1, -1, 7000, 0) for i in range(ctx_rows)),
            }
            params.update(overrides)
            return audio.Ps2AudioConfig(**params)

        valid_cfg = make_cfg()
        valid_blob = bytearray(audio.serialize_ps2audio_dat(valid_cfg))
        self.assertEqual(audio.parse_ps2audio_dat(bytes(valid_blob)), valid_cfg)

        bad_serialize_cases = [
            {"flags": 0x04},
            {"script_null_bank": -1},
            {"script_null_bank": audio.PS2A_MAX_BANK_ID + 1},
            {"scanner_bank_base": -1},
            {"scanner_bank_base": audio.PS2A_MAX_BANK_ID - audio.PS2A_SCANNER_BANK_SPAN + 1},
            {"scanner_bank_base": audio.PS2A_MAX_BANK_ID + 1},
            {"ply_rows": audio.PS2A_PLY_MAX_ROWS + 1},
            {"gfd_rows": audio.PS2A_GFD_MAX_ROWS + 1},
            {"ctx_rows": audio.PS2A_CTX_MAX_ROWS + 1, "removed_ctx_ids": ()},
            {"ctx_rows": audio.PS2A_CTX_MAX_ROWS - 1, "removed_ctx_ids": (1, 2)},
            {"removed_ctx_ids": (3, 1)},
            {"removed_ctx_ids": (2, 2)},
            {"removed_ctx_ids": (-1, 2)},
            {"removed_ctx_ids": (0, 6)},
            {"script_banks_lookup": (-2,) + tuple([159] * (audio.SCRIPT_BANKS_COUNT - 1))},
            {"script_banks_lookup": (audio.PS2A_MAX_BANK_ID + 1,) + tuple([159] * (audio.SCRIPT_BANKS_COUNT - 1))},
            # Mirror AEPS2Adpcm.cpp speech pair & context column checks.
            {"ply_speech_lookup": (-1, 0) + tuple([-1] * (2 * audio.PLY_SPEECH_VOICES * 2 - 2))},
            {"ply_speech_lookup": (5, 3) + tuple([-1] * (2 * audio.PLY_SPEECH_VOICES * 2 - 2))},
            {"gfd_speech_lookup": (-1, 2) + tuple([-1] * (2 * audio.GFD_SPEECH_VOICES * 2 - 2))},
            {"speech_context_lookup": ((361, -1, -1, -1, -1, -1, 7000, 0),) + tuple((i, -1, -1, -1, -1, -1, 7000, 0) for i in range(1, 4))},
            {"speech_context_lookup": ((0, -1, 34, -1, -1, -1, 7000, 0),) + tuple((i, -1, -1, -1, -1, -1, 7000, 0) for i in range(1, 4))},
            {"speech_context_lookup": ((0, -1, -1, -1, 112, -1, 7000, 0),) + tuple((i, -1, -1, -1, -1, -1, 7000, 0) for i in range(1, 4))},
            # Pain row (339 < translatedId < 359) requires columns 1..5 < 22 or -1.
            {"removed_ctx_ids": (), "speech_context_lookup": ((340, 22, -1, -1, -1, -1, 7000, 0),) + tuple((i, -1, -1, -1, -1, -1, 7000, 0) for i in range(1, 4))},
            # Int16 overflow raises AudioError rather than struct.error.
            {"ply_speech_lookup": (0, 40000) + tuple([-1] * (2 * audio.PLY_SPEECH_VOICES * 2 - 2))},
            # Speech lookup upper bounds enforced even without bank_sound_counts.
            {"gen_speech_lookup": bytes((0, 255)) + base_gen[2:]},
            {"ply_speech_lookup": (0, audio.BANK_HEADER_SOUNDS) + tuple([-1] * (2 * audio.PLY_SPEECH_VOICES * 2 - 2))},
            {"gfd_speech_lookup": (0, audio.BANK_HEADER_SOUNDS) + tuple([-1] * (2 * audio.GFD_SPEECH_VOICES * 2 - 2))},
            # Context cooldown and flag checks enforced in _validate_speech_tables_content.
            {"speech_context_lookup": ((0, -1, -1, -1, -1, -1, -1, 0),) + tuple((i, -1, -1, -1, -1, -1, 7000, 0) for i in range(1, 4))},
            {"speech_context_lookup": ((0, -1, -1, -1, -1, -1, 7000, 2),) + tuple((i, -1, -1, -1, -1, -1, 7000, 0) for i in range(1, 4))},
        ]
        for case in bad_serialize_cases:
            with self.subTest(serialize_case=case), self.assertRaises(audio.AudioError):
                audio.serialize_ps2audio_dat(make_cfg(**case))

        def patch_blob(offset, fmt, *values):
            buf = bytearray(valid_blob)
            struct.pack_into(fmt, buf, offset, *values)
            return bytes(buf)

        # Mutate header fields, removed_ctx_ids, and script_banks_lookup in raw PS2AUDIO.DAT.
        bad_parse_blobs = [
            patch_blob(8, "<I", 0x04),
            patch_blob(12, "<i", -1),
            patch_blob(12, "<i", audio.PS2A_MAX_BANK_ID + 1),
            patch_blob(16, "<i", -1),
            patch_blob(16, "<i", audio.PS2A_MAX_BANK_ID - audio.PS2A_SCANNER_BANK_SPAN + 1),
            patch_blob(24, "<H", audio.PS2A_PLY_MAX_ROWS + 1),
            patch_blob(26, "<H", audio.PS2A_GFD_MAX_ROWS + 1),
            patch_blob(28, "<H", audio.PS2A_CTX_MAX_ROWS + 1),
            audio.PS2A_HEADER.pack(
                audio.PS2A_MAGIC,
                audio.PS2A_VERSION,
                valid_cfg.flags,
                159,
                357,
                2,
                0,
                0,
                audio.PS2A_CTX_MAX_ROWS - 1,
                0,
            )
            + bytes(audio.PS2A_MAX_REMOVED_CTX * 2),
            patch_blob(32, "<hh", 3, 1),
            patch_blob(32, "<hh", 2, 2),
            patch_blob(32, "<hh", -1, 2),
            patch_blob(32, "<hh", 0, 6),
            patch_blob(32 + audio.PS2A_MAX_REMOVED_CTX * 2, "<i", -2),
            # Corrupt ply pair (-1, 0) in raw PS2AUDIO.DAT body.
            patch_blob(
                audio.PS2A_HEADER.size
                + audio.PS2A_MAX_REMOVED_CTX * 2
                + audio.SCRIPT_BANKS_COUNT * 4
                + audio.GEN_SPEECH_ROWS * audio.GEN_SPEECH_VOICES * 2,
                "<hh",
                -1,
                0,
            ),
            # Corrupt context row rawId = 361 in raw PS2AUDIO.DAT body.
            patch_blob(len(valid_blob) - 4 * 16, "<h", 361),
        ]
        for idx, bad_blob in enumerate(bad_parse_blobs):
            with self.subTest(parse_case=idx), self.assertRaises(audio.AudioError):
                audio.parse_ps2audio_dat(bad_blob)

    def test_validate_speech_bounds_checks_bank_count_and_negative_indices(self):
        speech = {
            "gen_speech_lookup": bytes([255]) * (audio.GEN_SPEECH_ROWS * audio.GEN_SPEECH_VOICES * 2),
            "ply_rows": 2,
            "ply_speech_lookup": tuple([-1] * (2 * audio.PLY_SPEECH_VOICES * 2)),
            "gfd_rows": 2,
            "gfd_speech_lookup": tuple([-1] * (2 * audio.GFD_SPEECH_VOICES * 2)),
            "ctx_rows": 1,
            "speech_context_lookup": ((0, -1, -1, -1, -1, -1, 7000, 0),),
        }
        full_counts = [10] * (audio.PLY_VOICE_BANK_START + audio.PLY_SPEECH_VOICES)
        audio.validate_speech_bounds(speech, full_counts)

        with self.assertRaises(audio.AudioError):
            audio.validate_speech_bounds(speech, full_counts[:-1])

        for bad_row in (
            (0, -2, -1, -1, -1, -1, 7000, 0),
            (0, -1, 34, -1, -1, -1, 7000, 0),
            (0, -1, -1, -2, -1, -1, 7000, 0),
            (0, -1, -1, -1, 112, -1, 7000, 0),
            (0, -1, -1, -1, -1, -2, 7000, 0),
            (340, 22, -1, -1, -1, -1, 7000, 0),
            (361, -1, -1, -1, -1, -1, 7000, 0),
        ):
            bad_speech = dict(speech, speech_context_lookup=(bad_row,))
            with self.assertRaises(audio.AudioError):
                audio.validate_speech_bounds(bad_speech, full_counts)

        # Retail gen_speech_lookup entry (255, 6) stays accepted when first == 255.
        gen_retail = bytearray(speech["gen_speech_lookup"])
        gen_retail[0] = 255
        gen_retail[1] = 6
        audio.validate_speech_bounds(dict(speech, gen_speech_lookup=bytes(gen_retail)), full_counts)

        # gen_speech_lookup entry (0, 255) must be rejected.
        gen_bad = bytearray(speech["gen_speech_lookup"])
        gen_bad[0] = 0
        gen_bad[1] = 255
        with self.assertRaises(audio.AudioError):
            audio.validate_speech_bounds(dict(speech, gen_speech_lookup=bytes(gen_bad)), full_counts)

        # ply/gfd pair (-1, 0) must be rejected.
        bad_ply = list(speech["ply_speech_lookup"])
        bad_ply[0], bad_ply[1] = -1, 0
        with self.assertRaises(audio.AudioError):
            audio.validate_speech_bounds(dict(speech, ply_speech_lookup=tuple(bad_ply)), full_counts)

    def test_corrupt_pak_tables_and_pack_bounds_raise_audio_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            # Test _read_all_bank_sound_counts rejects invalid pack_idx and OOB bank spans.
            hdr, pay = make_sfx_bank([(audio.SILENT_ADPCM_BLOCK, -1, 12000, 0)])
            iso_path = tmp_path / "pak.iso"
            iso_path.write_bytes(disc_image({"AUDIO/SFX/FEET01.PAK": hdr + pay}))
            with audio.disc.DiscImage(iso_path) as source:
                with self.assertRaises(audio.AudioError):
                    audio._read_all_bank_sound_counts(source, ["FEET"], [(1, 0, len(pay))])
                with self.assertRaises(audio.AudioError):
                    audio._read_all_bank_sound_counts(source, ["FEET"], [(0, 0, len(pay) + 1)])

            # Bank header sound count > 400 raises AudioError.
            bad_count_hdr = bytearray(hdr)
            struct.pack_into("<H", bad_count_hdr, 0, audio.BANK_HEADER_SOUNDS + 1)
            bad_cnt_iso = tmp_path / "bad_cnt.iso"
            bad_cnt_iso.write_bytes(disc_image({"AUDIO/SFX/FEET01.PAK": bytes(bad_count_hdr) + pay}))
            with audio.disc.DiscImage(bad_cnt_iso) as source:
                with self.assertRaisesRegex(audio.AudioError, "exceeds 400"):
                    audio._read_all_bank_sound_counts(source, ["FEET"], [(0, 0, len(pay))])

            # Missing SCRIPT or GENRL in PAKFILES.DAT raises AudioError instead of ValueError.
            with self.assertRaises(audio.AudioError):
                audio._require_pack_index(["FEET", "GENRL"], "SCRIPT", "PAKFILES.DAT")
            with self.assertRaises(audio.AudioError):
                audio._require_pack_index(["FEET", "SCRIPT"], "GENRL", "PAKFILES.DAT")

    def test_end_to_end_synthetic_iso_convert_audio(self):
        # Build a tiny synthetic ISO 9660 image exercising full convert_audio pipeline.
        script_banks = [
            323, 320, 281, 159, 310, 159, 302, 249, 159, 296,
            346, 295, 314, 258, 251, 159, 159, 317, 324, 298,
            306, 334, 321, 322, 285, 279, 325, 292, 344, 345,
        ]
        # Build a small synthetic PC source tree matching our synthetic context and cutscene tables.
        cut_entries = [
            ("BCESAR2", 0),
            ("GARAG1B", 2),
            ("GARAG1C", 3),
            ("GARAG3A", 1),
        ]
        elf_bytes, overlay_bytes, _ = build_synthetic_elf_and_overlay(
            script_banks=script_banks,
            script_null_bank=159,
            scanner_base=357,
            ply_rows=107,
            gfd_rows=116,
            ctx_rows=354,
            cutscene_entries=cut_entries,
        )

        # Build minimal synthetic SFX packs (FEET, GENRL, SCRIPT + speech packs) and BANKLKUP.
        sfx_names = ["FEET", "GENRL", "PAIN_A", "SCRIPT", "SPC_EA", "SPC_FA", "SPC_GA", "SPC_NA", "SPC_PA"]
        pak_bytes = {name: bytearray() for name in sfx_names}
        bank_entries = []
        silent_snd = (audio.SILENT_ADPCM_BLOCK, -1, 12000, 0)
        for bid in range(710):
            if bid < 7:
                pidx, ns = 0, 1
            elif bid < 144:
                pidx = 1
                ns = 26 if bid == 59 else 12 if bid == 74 else 85 if bid == 143 else 1
            elif bid < 147:
                pidx, ns = 2, 1
            elif bid < 365:
                pidx = 3
                if 357 <= bid < 363:
                    ns = audio.SCANNER_BANK_SOUND_COUNTS[bid - 357]
                else:
                    ns = 1
            elif bid < 411:
                pidx, ns = 4, 1
            elif bid < 429:
                pidx, ns = 5, 10
            elif bid < 638:
                pidx, ns = 6, 10
            elif bid < 690:
                pidx, ns = 7, 1
            else:
                pidx, ns = 8, 10
            buf = pak_bytes[sfx_names[pidx]]
            off = len(buf)
            hdr, pay = make_sfx_bank([silent_snd] * ns)
            buf.extend(hdr)
            buf.extend(pay)
            bank_entries.append((pidx, off, len(pay)))

        # Build 46-slot BANKSLOT.DAT and 45,403-byte EVENTVOL.DAT.
        bankslot = bytearray(struct.pack("<H", 46))
        sram = 20496
        for _ in range(46):
            slot = bytearray(audio.BANK_SLOT_BYTES)
            audio.BANK_SLOT_HEADER.pack_into(slot, 0, sram, 2048, 0, 0, -1, 0)
            bankslot.extend(slot)
            sram += 2048
        eventvol = bytes(i & 0x7F for i in range(45403))

        # Build 4 synthetic stream tracks across one stream pack CUTSCENE (NumStreams=2 and 4).
        strm_names = ["CUTSCENE"]
        cut_pak = bytearray()
        trak_entries = []
        for tid in range(4):
            ns = 4 if tid == 0 else 2
            l_blk = make_adpcm_block(8, 1, 2, [tid + 1] * 28) * 2
            r_blk = make_adpcm_block(8, 2, 2, [-(tid + 1)] * 28) * 2
            if ns == 4:
                hdr = make_track_header(
                    [(100 * (tid + 1), 1)],
                    [(2048, 750, 0), (2048, 750, 0), (len(l_blk), 24000, 0), (len(r_blk), 24000, 0)],
                    4,
                )
                frame = (
                    b"\x55" * audio.DISC_EQ_SKIP
                    + l_blk.ljust(audio.DISC_CHANNEL_CHUNK, b"\x00")
                    + r_blk.ljust(audio.DISC_CHANNEL_CHUNK, b"\x00")
                )
            else:
                hdr = make_track_header(
                    [(100 * (tid + 1), 2)],
                    [(len(l_blk), 24000, 0), (len(r_blk), 24000, 0)],
                    2,
                )
                frame = (
                    l_blk.ljust(audio.DISC_CHANNEL_CHUNK, b"\x00")
                    + r_blk.ljust(audio.DISC_CHANNEL_CHUNK, b"\x00")
                    + bytes(0x1000)
                )
            trak_entries.append((0, len(cut_pak), len(frame)))
            cut_pak.extend(hdr)
            cut_pak.extend(frame)

        disc_files = {
            "SYSTEM.CNF": b"BOOT2 = cdrom0:\\SLUS_999.99;1\r\nVER = 3.00\r\n",
            "SLUS_999.99": elf_bytes,
            "CUTSCENE.NM": overlay_bytes,
            "AUDIO/CONFIG/PAKFILES.DAT": audio.serialize_pakfiles_dat(sfx_names),
            "AUDIO/CONFIG/STRMPAKS.DAT": audio.serialize_strmpaks_dat(strm_names),
            "AUDIO/CONFIG/BANKLKUP.DAT": audio.serialize_lookup_table(bank_entries),
            "AUDIO/CONFIG/BANKSLOT.DAT": bytes(bankslot),
            "AUDIO/CONFIG/TRAKLKUP.DAT": audio.serialize_lookup_table(trak_entries),
            "AUDIO/CONFIG/EVENTVOL.DAT": eventvol,
            "AUDIO/STREAMS/CUTSCENE.PAK": bytes(cut_pak),
        }
        for name, buf in pak_bytes.items():
            disc_files[f"AUDIO/SFX/{name}01.PAK"] = bytes(buf)

        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            iso_path = tmp_path / "synth.iso"
            iso_path.write_bytes(disc_image(disc_files))

            # Build matching synthetic engine headers for PC reference parsing.
            src_dir = tmp_path / "src"
            (src_dir / "Audio" / "PC").mkdir(parents=True)
            (src_dir / "Animation").mkdir(parents=True)
            (src_dir / "Audio" / "AudioTracks.h").write_text(
                "enum {\n"
                "  AUDIO_TRACK_CUTSCENE_BCESAR_2,\n"
                "  AUDIO_TRACK_CUTSCENE_GARAGE1B,\n"
                "  AUDIO_TRACK_CUTSCENE_GARAGE1C,\n"
                "  AUDIO_TRACK_CUTSCENE_GARAGE_3A,\n"
                "};\n",
                encoding="utf-8",
            )
            (src_dir / "Animation" / "CutsceneMgr_overlay.cpp").write_text(
                'static AudioTrackNameIdAssoc musicNameIdAssoc[] = {\n'
                '  {"BCESAR2", AUDIO_TRACK_CUTSCENE_BCESAR_2},\n'
                '  {"GARAG1B", AUDIO_TRACK_CUTSCENE_GARAGE1B},\n'
                '  {"GARAG1C", AUDIO_TRACK_CUTSCENE_GARAGE1C},\n'
                '  {"GARAG3A", AUDIO_TRACK_CUTSCENE_GARAGE_3A},\n'
                '  {nullptr, 0},\n'
                '};\n',
                encoding="utf-8",
            )
            # 354 active rows matching synthetic ELF (0 removed contexts).
            ctx_lines = ["0, -1, -1, -1, -1, -1, 7000, 0,"]
            ctx_lines.append("1, 10, -1, 106, -1, 115, 7000, 0,")
            for idx in range(2, 354):
                ctx_lines.append(f"{idx}, 0, -1, 0, -1, 0, 7000, 0,")
            ctx_lines.append("-1, -1, -1, -1, -1, -1, -1, 0,")
            (src_dir / "Audio" / "AEPedSpeechAudioEntityData.inl").write_text(
                "short gSpeechContextLookup[355][8] = {\n" + "\n".join(ctx_lines) + "\n};\n",
                encoding="utf-8",
            )
            (src_dir / "Audio" / "PC" / "GlobalSpeechContexts.h").write_text(
                "enum {\n  CONTEXT_GLOBAL_NONE,\n};\n", encoding="utf-8"
            )

            out_dir = tmp_path / "out"
            summary = audio.convert_audio(iso_path, out_dir, game_source_dir=src_dir)
            self.assertEqual(summary["ps2audio_bytes"], 65814)
            self.assertEqual(summary["tracks_converted"], 4)
            self.assertEqual(summary["cutscene_permutation"], {1: 2, 2: 3, 3: 1})
            self.assertEqual((out_dir / "audio/CONFIG/EventVol.dat").stat().st_size, 45401)
            self.assertEqual((out_dir / "audio/CONFIG/BankSlot.dat").stat().st_size, 216902)
            self.assertEqual((out_dir / "audio/CONFIG/PS2AUDIO.DAT").stat().st_size, 65814)

            # Verify permuted TrakLkup.dat points PC track 1 (GARAG1B) to PS2 track 2's data.
            out_traks = audio.parse_lookup_table(
                (out_dir / "audio/CONFIG/TrakLkup.dat").read_bytes(), "TrakLkup.dat"
            )
            out_pak = (out_dir / "audio/streams/CUTSCENE").read_bytes()
            _, off1, nb1 = out_traks[1]
            self.assertEqual(nb1, 16 + 2 * 32)
            beat_time, beat_type = struct.unpack_from("<ii", out_pak, off1)
            self.assertEqual((beat_time, beat_type), (300, 2))

            # Strict subset conversions do not write or overwrite global config tables.
            skip_dir = tmp_path / "out_skip"
            skip_summary = audio.convert_audio(
                iso_path, skip_dir, game_source_dir=src_dir, sfx_packs="none", stream_packs="none"
            )
            self.assertEqual(skip_summary["sfx_sizes"], {})
            self.assertEqual(skip_summary["stream_sizes"], {})
            self.assertEqual(skip_summary["config_sizes"], {})
            self.assertFalse((skip_dir / "audio/CONFIG/BankLkup.dat").exists())
            self.assertFalse((skip_dir / "audio/CONFIG/TrakLkup.dat").exists())
            self.assertFalse((skip_dir / "audio/CONFIG/PS2AUDIO.DAT").exists())

            # Re-converting one SFX pack into an existing full output leaves global configs intact.
            orig_trak = (out_dir / "audio/CONFIG/TrakLkup.dat").read_bytes()
            orig_bank = (out_dir / "audio/CONFIG/BankLkup.dat").read_bytes()
            orig_ps2a = (out_dir / "audio/CONFIG/PS2AUDIO.DAT").read_bytes()
            partial_summary = audio.convert_audio(
                iso_path, out_dir, game_source_dir=src_dir, sfx_packs="FEET", stream_packs="none"
            )
            self.assertEqual(list(partial_summary["sfx_sizes"].keys()), ["FEET"])
            self.assertEqual(partial_summary["config_sizes"], {})
            self.assertEqual((out_dir / "audio/CONFIG/TrakLkup.dat").read_bytes(), orig_trak)
            self.assertEqual((out_dir / "audio/CONFIG/BankLkup.dat").read_bytes(), orig_bank)
            self.assertEqual((out_dir / "audio/CONFIG/PS2AUDIO.DAT").read_bytes(), orig_ps2a)

            # Corrupt TRAKLKUP pack_idx and track size exceeding stream pack span raise AudioError.
            bad_pack_files = dict(disc_files)
            bad_pack_files["AUDIO/CONFIG/TRAKLKUP.DAT"] = audio.serialize_lookup_table(
                [(9, 0, 16)] + trak_entries[1:]
            )
            bad_pack_iso = tmp_path / "bad_trak_pack.iso"
            bad_pack_iso.write_bytes(disc_image(bad_pack_files))
            with self.assertRaises(audio.AudioError):
                audio.convert_audio(bad_pack_iso, tmp_path / "bad_out1", game_source_dir=src_dir)

            bad_span_files = dict(disc_files)
            p0, o0, s0 = trak_entries[0]
            bad_span_files["AUDIO/CONFIG/TRAKLKUP.DAT"] = audio.serialize_lookup_table(
                [(p0, o0, len(cut_pak))] + trak_entries[1:]
            )
            bad_span_iso = tmp_path / "bad_trak_span.iso"
            bad_span_iso.write_bytes(disc_image(bad_span_files))
            with self.assertRaises(audio.AudioError):
                audio.convert_audio(bad_span_iso, tmp_path / "bad_out2", game_source_dir=src_dir)

            # Missing GENRL pack name in PAKFILES.DAT raises AudioError.
            no_genrl_names = [name if name != "GENRL" else "OTHER" for name in sfx_names]
            no_genrl_files = dict(disc_files)
            no_genrl_files["AUDIO/CONFIG/PAKFILES.DAT"] = audio.serialize_pakfiles_dat(no_genrl_names)
            no_genrl_files["AUDIO/SFX/OTHER01.PAK"] = no_genrl_files.pop("AUDIO/SFX/GENRL01.PAK")
            no_genrl_iso = tmp_path / "no_genrl.iso"
            no_genrl_iso.write_bytes(disc_image(no_genrl_files))
            with self.assertRaises(audio.AudioError):
                audio.convert_audio(no_genrl_iso, tmp_path / "bad_out3", game_source_dir=src_dir)


if __name__ == "__main__":
    unittest.main()
