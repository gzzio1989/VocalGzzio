#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
VocalGzzio 公式プロモーション動画・実機C++音声聴き比べ生成パイプライン (tools/build_promo_videos.py)

【恒久再発防止ガード内蔵】:
1. CMakeLists.txt の VERSION と ui_snapshot.exe --version の完全一致を実行前に強制検証（古い build_tests 参照事故を根絶）。
2. 実機 C++ VocalGzzioProcessor DSP (ui_snapshot --process-wav) を通過した WAV に対し、
   C++ 内蔵波形ゲート＋ Python 0.1秒刻み全区間監査 (verify_audio_and_release_gate.audit_audio_file) を二重適用。
3. BGMミックス時のハードクリップ (np.clip) を廃止し、滑らかなソフトシーリング (tanh soft-knee <= -1.2 dBFS) で音割れゼロを保証。
4. エンコード後の最終 MP4 (16:9 横動画 & 9:16 Shorts) の AAC デコード波形まで 0.1秒刻みで全秒再監査し、
   1箇所でもバリバリ音・段差・クリップがあれば例外で即停止して不良動画の出力を100%遮断する。
"""
import argparse
import math
import os
import shutil
import subprocess
import sys
import wave
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.signal import butter, iirpeak, lfilter

from verify_audio_and_release_gate import (
    REPO_ROOT,
    audit_audio_file,
    check_repo_version_sync,
    find_ffmpeg,
    read_project_version,
)

# v8.3.0 恒久品質ルール準拠: 過去動画で使い回した女性ボーカル素材(Madam Snowflake)を完全廃止し、
# 完全新規のスタジオ収録・男性リードボーカル (robgrace / Freesound #259195, CC BY 4.0) を採用。
DEFAULT_NEW_VOX = Path(
    r"C:\Users\silve\.gemini\antigravity\brain\8f2542b1-d681-42f3-92c9-1e836ae605e5\scratch\new_vocal_candidates_v830\robgrace_259195_hq.mp3"
)
VOCAL_CREDIT_SHORT = "Vocal: robgrace (Freesound #259195, CC BY 4.0) — Key: C#m"


def resolve_verified_ui_snapshot(expected_ver: str, explicit_path: str = "") -> Path:
    candidates = []
    if explicit_path:
        candidates.append(Path(explicit_path))
    candidates.extend(
        [
            REPO_ROOT / "build" / "tests" / "Release" / "ui_snapshot.exe",
            REPO_ROOT / "build" / "validation" / "tests" / "Release" / "ui_snapshot.exe",
            REPO_ROOT / "build_tests" / "tests" / "Release" / "ui_snapshot.exe",
        ]
    )
    checked = []
    for cand in candidates:
        if cand.exists():
            out = subprocess.check_output([str(cand), "--version"], text=True, timeout=15).strip()
            checked.append(f"{cand} -> '{out}'")
            if out == expected_ver:
                print(f"[BINARY GATE PASS] Verified ui_snapshot.exe version == {expected_ver} ({cand})")
                return cand
    raise RuntimeError(
        f"[BINARY GATE REJECTED] バージョン {expected_ver} と一致する ui_snapshot.exe が見つかりません！ checked={checked}"
    )


def get_font(size: int, bold: bool = True) -> ImageFont.FreeTypeFont:
    candidates = [
        r"C:\Windows\Fonts\YuGothB.ttc" if bold else r"C:\Windows\Fonts\YuGothM.ttc",
        r"C:\Windows\Fonts\meiryob.ttc" if bold else r"C:\Windows\Fonts\meiryo.ttc",
        r"C:\Windows\Fonts\msgothic.ttc",
    ]
    for c in candidates:
        if os.path.exists(c):
            return ImageFont.truetype(c, size)
    return ImageFont.load_default()


def draw_pill(draw: ImageDraw.ImageDraw, box, fill, outline, radius=10, width=2):
    draw.rounded_rectangle(box, radius=radius, fill=fill, outline=outline, width=width)


def read_audio_48k(ffmpeg: str, path: Path) -> np.ndarray:
    raw = subprocess.check_output(
        [
            ffmpeg,
            "-v",
            "error",
            "-i",
            str(path),
            "-f",
            "f32le",
            "-acodec",
            "pcm_f32le",
            "-ar",
            "48000",
            "-ac",
            "2",
            "-",
        ]
    )
    return np.frombuffer(raw, dtype=np.float32).reshape(-1, 2)


def soft_ceiling_stereo(stereo: np.ndarray, knee: float = 0.72, ceiling: float = 0.87) -> np.ndarray:
    """ハードクリップ (np.clip) による波形平坦化・音割れを完全に防ぐ C^infinity ソフトシーリング"""
    x = stereo.astype(np.float32, copy=True)
    ax = np.abs(x)
    over = ax > knee
    if np.any(over):
        span = max(1e-4, ceiling - knee)
        compressed = knee + span * np.tanh((ax[over] - knee) / span)
        x[over] = np.sign(x[over]) * compressed
    return x


def write_wav_16bit(path: Path, stereo: np.ndarray, sr: int = 48000) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    safe = soft_ceiling_stereo(stereo, knee=0.76, ceiling=0.89)
    pcm16 = (safe * 32767.0).astype(np.int16)
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(2)
        wf.setsampwidth(2)
        wf.setframerate(sr)
        wf.writeframes(pcm16.tobytes())


def simulate_bedroom_raw_mic(clean_vox: np.ndarray, sr: int = 48000, hiss_amp: float = 0.00080) -> np.ndarray:
    n = len(clean_vox)
    mono = 0.5 * (clean_vox[:, 0] + clean_vox[:, 1])
    b_box, a_box = iirpeak(580.0 / (sr * 0.5), Q=2.4)
    boxy = mono + 0.58 * lfilter(b_box, a_box, mono)
    b_mud, a_mud = iirpeak(315.0 / (sr * 0.5), Q=1.6)
    boxy = boxy + 0.32 * lfilter(b_mud, a_mud, mono)
    b_lp, a_lp = butter(2, 5600.0 / (sr * 0.5), btype="low")
    dull = 0.50 * lfilter(b_lp, a_lp, boxy) + 0.50 * boxy

    rng = np.random.default_rng(20261223)
    white = rng.normal(0.0, 1.0, n).astype(np.float32)
    b_fan, a_fan = butter(2, [110.0 / (sr * 0.5), 2200.0 / (sr * 0.5)], btype="band")
    room_noise = lfilter(b_fan, a_fan, white) * hiss_amp + white * (hiss_amp * 0.14)

    raw_mono = (dull + room_noise).astype(np.float32)
    return np.column_stack([raw_mono, raw_mono])


def synth_warm_backing(n_samples: int, sr: int = 48000, amp: float = 0.082) -> np.ndarray:
    """robgrace (C# minor / E major) の実音程に完全調和する温かなスタジオエレピ＋パッド伴奏"""
    chords = [
        (138.59, 207.65, 246.94, 329.63),  # C#m7  (C#3, G#3, B3, E4)
        (110.00, 164.81, 220.00, 277.18),  # Aadd9 (A2,  E3,  A3, C#4)
        (164.81, 207.65, 246.94, 329.63),  # E     (E3,  G#3, B3, E4)
        (123.47, 185.00, 246.94, 311.13),  # B     (B2,  F#3, B3, D#4)
    ]
    out_l = np.zeros(n_samples, dtype=np.float32)
    out_r = np.zeros(n_samples, dtype=np.float32)
    beat_s = 1.65
    n_beats = int(math.ceil((n_samples / sr) / beat_s))
    for b in range(n_beats):
        s0 = int(b * beat_s * sr)
        s1 = min(n_samples, int((b + 1) * beat_s * sr))
        if s0 >= n_samples:
            break
        ln = s1 - s0
        tb = np.arange(ln, dtype=np.float32) / sr
        # 30ms 二乗サイン立ち上がり＋滑らか減衰でコード境界のクリック・途切れを完全ゼロ化
        atk = np.sin(0.5 * np.pi * np.minimum(1.0, tb / 0.030)) ** 2
        rel = np.sin(0.5 * np.pi * np.minimum(1.0, (ln - 1 - np.arange(ln, dtype=np.float32)) / max(1.0, 0.035 * sr))) ** 2
        env = atk * rel * (0.42 + 0.58 * np.exp(-1.15 * tb))
        notes = chords[b % len(chords)]
        for k, f in enumerate(notes):
            tone = (
                np.sin(2.0 * np.pi * f * tb)
                + 0.28 * np.sin(2.0 * np.pi * (f * 2.0) * tb) * np.exp(-2.0 * tb)
                + 0.09 * np.sin(2.0 * np.pi * (f * 3.0) * tb) * np.exp(-3.2 * tb)
            )
            pan = 0.24 + 0.52 * (k / 3.0)
            out_l[s0:s1] += tone * env * (1.0 - pan) * amp
            out_r[s0:s1] += tone * env * pan * amp
    return np.column_stack([out_l, out_r])


def match_voiced_rms(seg: np.ndarray, voiced_start: int, target_rms: float, ceiling: float = 0.85) -> np.ndarray:
    ref = seg[voiced_start:] if len(seg) > voiced_start + 1000 else seg
    rms = float(np.sqrt(np.mean(ref ** 2)) + 1e-7)
    out = seg * (target_rms / rms)
    pk = float(np.max(np.abs(out)) + 1e-9)
    if pk > ceiling:
        out *= ceiling / pk
    return soft_ceiling_stereo(out, knee=ceiling * 0.88, ceiling=ceiling)


def crossfade_overlap_join(segments: list[np.ndarray], fade_ms: float = 22.0, sr: int = 48000) -> np.ndarray:
    """各セグメント端を二乗コサイン窓で滑らかにフェードし、境界段差をゼロにする接合"""
    xf = int(sr * fade_ms * 0.001)
    total = sum(len(s) for s in segments)
    out = np.zeros((total, 2), dtype=np.float32)
    pos = 0
    t = np.linspace(0.0, 0.5 * np.pi, xf, dtype=np.float32)[:, None]
    fade_in = np.sin(t) ** 2
    fade_out = np.cos(t) ** 2
    for idx, seg in enumerate(segments):
        s = seg.copy()
        if idx > 0 and xf > 0:
            s[:xf] *= fade_in
        if idx < len(segments) - 1 and xf > 0:
            s[-xf:] *= fade_out
        out[pos : pos + len(s)] = s
        pos += len(s)
    return out


def measure_hf_5k_db(stereo: np.ndarray, start_idx: int, sr: int = 48000) -> float:
    b_hp, a_hp = butter(4, 5200.0 / (sr * 0.5), btype="high")
    mono = 0.5 * (stereo[start_idx:, 0] + stereo[start_idx:, 1])
    hf = lfilter(b_hp, a_hp, mono)
    return 20.0 * math.log10(float(np.sqrt(np.mean(hf ** 2)) + 1e-9))


def ensure_snapshots(snap_exe: Path, out_dir: Path) -> dict[str, Path]:
    out_dir.mkdir(parents=True, exist_ok=True)
    env_clean = os.environ.copy()
    for k in ("GZ_SEASON", "GZ_TAB", "GZ_LANG", "GZ_HOVER_MOD", "GZ_UPSTREAM_GLITCH", "GZ_MANUAL_EQ"):
        env_clean.pop(k, None)

    jobs = {
        "standby": (["main_standby.png", "0", "1", "1.5", "0", "1", "4", "0"], {}),
        "okeglue": (["main_okeglue.png", "0", "1", "1.5", "0", "1", "4", "1", "0", "1.0", "0", "0", "0", "1", "10", "1", "10"], {}),
        "yurufuwa": (["yurufuwa_juice.png", "1", "1", "1.5", "0", "1", "4", "1"], {}),
        "detail_io": (["detail_io_eq.png", "0", "1", "1.5", "0", "0", "4", "0"], {"GZ_HOVER_MOD": "0", "GZ_MANUAL_EQ": "1"}),
        "legacy_pop": (["legacy_v830.png", "0", "1", "1.5", "0", "1", "4", "0", "0", "1.0", "0", "0", "1"], {}),
        "gamepad_pop": (["gamepad_v830.png", "0", "1", "1.5", "0", "1", "4", "0", "0", "1.0", "0", "0", "6"], {}),
        "lang_en": (["lang_en.png", "0", "1", "1.5", "0", "1", "4", "1", "0", "1.0", "0", "0", "0", "1", "10", "1", "10"], {"GZ_LANG": "1"}),
    }
    paths = {}
    for key, (args, extra_env) in jobs.items():
        out_path = out_dir / args[0]
        run_env = env_clean.copy()
        run_env.update(extra_env)
        subprocess.run([str(snap_exe), str(out_path)] + args[1:], env=run_env, check=True)
        paths[key] = out_path
    return paths


def build_verified_before_after_audio(ffmpeg: str, snap_exe: Path, out_dir: Path, ver: str):
    sr = 48000
    src_file = DEFAULT_NEW_VOX
    if not src_file.exists():
        raise FileNotFoundError(
            f"[QUALITY RULE VIOLATION] 新規ボーカル素材が存在しません（旧女性素材の使い回し厳禁）: {src_file}"
        )
    vox_all = read_audio_48k(ffmpeg, src_file)

    def find_active_samples(start_hint_s: float, n_req: int) -> np.ndarray:
        s0 = 0 if len(vox_all) < int(start_hint_s * sr) + n_req else int(start_hint_s * sr)
        seg = vox_all[s0 : s0 + n_req].copy()
        if len(seg) < n_req:
            pad = np.zeros((n_req, 2), dtype=np.float32)
            pad[: len(seg)] = seg
            seg = pad
        return seg

    # 先頭0.50秒はC++ノイズ学習専用プリロール（動画本編には無音途切れとして絶対に残さない！）
    learn_pad = int(0.50 * sr)

    # Phrase A (robgrace 1.65s..7.05s): 途切れなしのクリアな歌い出し（BEFORE 4.4s & AFTER 5.2s）
    phrase_a = np.zeros((learn_pad + int(5.4 * sr), 2), dtype=np.float32)
    phrase_a[learn_pad:] = find_active_samples(1.65, int(5.4 * sr))

    # Phrase B (robgrace 15.10s..23.30s): 伴奏MIX比較（BEFORE 3.0s 埋もれ -> AFTER 5.0s 明瞭最前列）
    phrase_b = np.zeros((learn_pad + int(8.2 * sr), 2), dtype=np.float32)
    phrase_b[learn_pad:] = find_active_samples(15.10, int(8.2 * sr))

    # Phrase C (robgrace 105.00s..109.60s): 感情的な高音クライマックス張り上げ（音割れゼロ証明！）
    phrase_c = np.zeros((learn_pad + int(4.6 * sr), 2), dtype=np.float32)
    phrase_c[learn_pad:] = find_active_samples(105.00, int(4.6 * sr))

    work_dir = out_dir / "audio_work"
    work_dir.mkdir(parents=True, exist_ok=True)

    raw_a = match_voiced_rms(simulate_bedroom_raw_mic(phrase_a, sr, hiss_amp=0.00085), learn_pad, 0.135)
    raw_b = match_voiced_rms(simulate_bedroom_raw_mic(phrase_b, sr, hiss_amp=0.00080), learn_pad, 0.135)
    raw_c = match_voiced_rms(simulate_bedroom_raw_mic(phrase_c, sr, hiss_amp=0.00080), learn_pad, 0.145)

    in_a_wav, out_a_wav = work_dir / "in_a.wav", work_dir / "out_a.wav"
    in_b_wav, out_b_wav = work_dir / "in_b.wav", work_dir / "out_b.wav"
    in_c_wav, out_c_wav = work_dir / "in_c.wav", work_dir / "out_c.wav"

    write_wav_16bit(in_a_wav, raw_a)
    write_wav_16bit(in_b_wav, raw_b)
    write_wav_16bit(in_c_wav, raw_c)

    # C++ 内蔵波形ゲート付き実機 v8.3.0 DSP 処理（mode 0 = 完全ドライ＆バレないプロ仕様, mode 1 = 伴奏馴染み＋極薄プレート）
    subprocess.run([str(snap_exe), "--process-wav", str(in_a_wav), str(out_a_wav), "0"], check=True)
    subprocess.run([str(snap_exe), "--process-wav", str(in_b_wav), str(out_b_wav), "1"], check=True)
    subprocess.run([str(snap_exe), "--process-wav", str(in_c_wav), str(out_c_wav), "1"], check=True)

    # Python 0.1秒刻み独立波形監査
    audit_audio_file(out_a_wav, silence_end_sec=0.40)
    audit_audio_file(out_b_wav, silence_end_sec=0.40)
    audit_audio_file(out_c_wav, silence_end_sec=0.40)

    wet_a = match_voiced_rms(read_audio_48k(ffmpeg, out_a_wav), learn_pad, 0.155, ceiling=0.665)
    wet_b = match_voiced_rms(read_audio_48k(ffmpeg, out_b_wav), learn_pad, 0.158, ceiling=0.665)
    wet_c = match_voiced_rms(read_audio_48k(ffmpeg, out_c_wav), learn_pad, 0.160, ceiling=0.665)

    raw_gap_db = 20.0 * math.log10(float(np.sqrt(np.mean(raw_a[int(0.06 * sr) : int(0.42 * sr)] ** 2)) + 1e-8))
    wet_gap_db = 20.0 * math.log10(float(np.sqrt(np.mean(wet_a[int(0.06 * sr) : int(0.42 * sr)] ** 2)) + 1e-8))
    clean_ref = match_voiced_rms(phrase_a, learn_pad, 0.155, ceiling=0.665)
    clean_hf_db = measure_hf_5k_db(clean_ref, learn_pad, sr)
    wet_hf_db = measure_hf_5k_db(wet_a, learn_pad, sr)
    print(
        f"[Real C++ DSP v{ver} Audio Proof] Breath-gap: RAW={raw_gap_db:.1f} dBFS -> WET={wet_gap_db:.1f} dBFS | "
        f">5.2kHz CleanRef={clean_hf_db:.1f} dBFS vs WET={wet_hf_db:.1f} dBFS"
    )
    if wet_gap_db > raw_gap_db - 12.0 or wet_gap_db > -72.0:
        raise RuntimeError(f"Noise floor not quiet enough! RAW={raw_gap_db:.1f}, WET={wet_gap_db:.1f}")
    if wet_hf_db > clean_hf_db + 1.5:
        raise RuntimeError(f"Excessive >5.2kHz hiss boost! CleanRef={clean_hf_db:.1f}, WET={wet_hf_db:.1f}")

    # ノイズ学習プリロールを除去し、0.0s〜22.0s 全区間で音途切れゼロの滑らかな聴き比べ構成を構築！
    # Seg1 (4.4s): BEFORE 生声 (部屋ノイズのわかる0.16sだけ残してすぐ歌唱開始)
    seg1_start = learn_pad - int(0.16 * sr)
    seg1_before = raw_a[seg1_start : seg1_start + int(4.4 * sr)]
    # Seg2 (5.2s): AFTER VocalGzzio v8.3.0 完全ドライON (直後から途切れゼロで澄んだスタジオボーカルへ!)
    seg2_after = wet_a[learn_pad : learn_pad + int(5.2 * sr)]

    # Seg3 (3.0s) + Seg4 (5.0s): C#m 伴奏MIX 聴き比べ（連続フレーズを途中で切らずシームレスに ON へ切替!）
    bgm_b = synth_warm_backing(int(8.0 * sr), sr, amp=0.095)
    raw_b_sing = raw_b[learn_pad : learn_pad + int(8.0 * sr)]
    wet_b_sing = wet_b[learn_pad : learn_pad + int(8.0 * sr)]
    seg3_buried = soft_ceiling_stereo(raw_b_sing[: int(3.0 * sr)] * 0.72 + bgm_b[: int(3.0 * sr)] * 1.08, knee=0.72, ceiling=0.86)
    seg4_on = soft_ceiling_stereo(
        wet_b_sing[int(3.0 * sr) : int(8.0 * sr)] + bgm_b[int(3.0 * sr) : int(8.0 * sr)] * 0.78,
        knee=0.72,
        ceiling=0.85,
    )

    # Seg5 (4.4s): クライマックス高音張り上げ（音割れゼロ・OBS -3.5dBTP安全天井＋v8.3.0 UI進化ハイライト）
    bgm_c = synth_warm_backing(int(4.4 * sr), sr, amp=0.082)
    wet_c_sing = wet_c[learn_pad : learn_pad + int(4.4 * sr)]
    seg5_finale = soft_ceiling_stereo(wet_c_sing + bgm_c, knee=0.72, ceiling=0.85)
    fade_n = int(0.45 * sr)
    seg5_finale[-fade_n:] *= np.linspace(1.0, 0.0, fade_n, dtype=np.float32)[:, None]

    master = crossfade_overlap_join([seg1_before, seg2_after, seg3_buried, seg4_on, seg5_finale], fade_ms=22.0, sr=sr)

    # [v8.3.0 新規ゲート] 音途切れ（0.6秒以上の意図しない無音ドロップアウト）ゼロ検証！
    mono_m = 0.5 * (master[:, 0] + master[:, 1])
    win_02 = int(0.20 * sr)
    silent_run = 0
    max_silent_run = 0
    for pos in range(0, len(mono_m) - int(0.55 * sr), win_02):
        rms_db = 20.0 * math.log10(float(np.sqrt(np.mean(mono_m[pos : pos + win_02] ** 2)) + 1e-9))
        if rms_db < -42.0:
            silent_run += 1
            max_silent_run = max(max_silent_run, silent_run)
        else:
            silent_run = 0
    if max_silent_run >= 4:
        raise RuntimeError(f"[DROPOUT GATE REJECTED] 連続無音ドロップアウト検出 ({max_silent_run * 0.2:.1f}s >= 0.8s)!")
    print(f"[DROPOUT GATE PASS] Zero unintended silent dropouts across entire {len(master)/sr:.2f}s master (maxQuiet={max_silent_run*0.2:.1f}s)")

    master_wav = out_dir / f"v{ver}_real_vocal_before_after_48k.wav"
    write_wav_16bit(master_wav, master, sr)

    # マスター結合WAVも 0.1秒刻み全22.0秒区間を厳格監査！
    audit_audio_file(master_wav)
    return master_wav, master, raw_gap_db, wet_gap_db


def compute_frame_spectrum_and_rms(master_audio: np.ndarray, fps: int = 30, sr: int = 48000, n_bands: int = 36):
    dur = 22.0
    n_frames = int(dur * fps)
    spf = sr // fps
    win = np.hanning(2048).astype(np.float32)
    freqs = np.fft.rfftfreq(2048, d=1.0 / sr)
    edges = np.geomspace(70.0, 14500.0, n_bands + 1)

    env = np.zeros(n_frames, dtype=np.float32)
    spec = np.zeros((n_frames, n_bands), dtype=np.float32)
    mono = 0.5 * (master_audio[:, 0] + master_audio[:, 1])

    for fi in range(n_frames):
        s0 = fi * spf
        s1 = min(len(mono), s0 + spf)
        if s1 > s0:
            env[fi] = float(np.sqrt(np.mean(mono[s0:s1] ** 2)))
        c0 = max(0, min(len(mono) - 2048, s0 - 256))
        chunk = mono[c0 : c0 + 2048]
        if len(chunk) < 2048:
            pad = np.zeros(2048, dtype=np.float32)
            pad[: len(chunk)] = chunk
            chunk = pad
        mag = np.abs(np.fft.rfft(chunk * win)) / 512.0
        for bi in range(n_bands):
            mask = (freqs >= edges[bi]) & (freqs < edges[bi + 1])
            val = float(np.mean(mag[mask])) if np.any(mask) else 0.0
            db = 20.0 * math.log10(val + 1e-6)
            norm = max(0.0, min(1.0, (db + 58.0) / 48.0))
            if fi > 0:
                norm = max(norm, spec[fi - 1, bi] * 0.72)
            spec[fi, bi] = norm
    return env, spec


def draw_live_plugin_overlay(
    draw: ImageDraw.ImageDraw,
    ux: int,
    uy: int,
    uw: int,
    uh: int,
    spec_row: np.ndarray,
    rms_val: float,
    is_on: bool,
):
    sx_ratio = uw / 1582.0
    sy_ratio = uh / 892.0
    px0 = ux + int(84 * sx_ratio)
    px1 = ux + int(1182 * sx_ratio)
    py_bot = uy + int(353 * sy_ratio)
    max_bh = int(134 * sy_ratio)
    nb = len(spec_row)
    bw = (px1 - px0) / nb
    for bi in range(nb):
        amp = float(spec_row[bi])
        bh = int(amp * max_bh)
        if bh <= 2:
            continue
        bx = int(px0 + bi * bw)
        if not is_on:
            col = (244, 72, 94) if bi < 14 else (190, 95, 110)
        else:
            t = bi / max(1, nb - 1)
            col = (16, 185, 129) if t < 0.35 else ((34, 211, 238) if t < 0.72 else (129, 140, 248))
        draw.rounded_rectangle((bx + 1, py_bot - bh, int(bx + bw - 2), py_bot), radius=2, fill=col)

    meter_norm = max(0.0, min(1.0, (20.0 * math.log10(rms_val + 1e-5) + 52.0) / 48.0))
    mx0 = ux + int(1345 * sx_ratio)
    my_top = uy + int(382 * sy_ratio)
    my_bot = uy + int(642 * sy_ratio)
    mh = int((my_bot - my_top) * meter_norm)
    if mh > 3:
        mcol = (52, 211, 153) if is_on else (248, 113, 113)
        draw.rounded_rectangle((mx0, my_bot - mh, mx0 + int(12 * sx_ratio), my_bot), radius=2, fill=mcol)
        draw.rounded_rectangle(
            (mx0 + int(16 * sx_ratio), my_bot - int(mh * 0.96), mx0 + int(28 * sx_ratio), my_bot),
            radius=2,
            fill=mcol,
        )


def encode_and_verify_video(
    ffmpeg: str,
    out_mp4: Path,
    master_wav: Path,
    master_audio: np.ndarray,
    snaps: dict[str, Path],
    ver: str,
    vertical: bool = False,
) -> Path:
    W, H = (1080, 1920) if vertical else (1920, 1080)
    fps = 30
    dur = 22.0
    n_frames = int(dur * fps)
    env, spec = compute_frame_spectrum_and_rms(master_audio, fps=fps)

    uw = 1020 if vertical else 1500
    uh = int(uw * 892 / 1582)
    ux = (W - uw) // 2
    uy = 590 if vertical else 158

    loaded = {k: Image.open(p).convert("RGB").resize((uw, uh), Image.Resampling.LANCZOS) for k, p in snaps.items()}
    f_badge = get_font(22 if vertical else 23, True)
    f_title = get_font(40 if vertical else 38, True)
    f_sub = get_font(24 if vertical else 24, False)
    f_foot = get_font(22 if vertical else 22, True)

    cmd = [
        ffmpeg,
        "-y",
        "-f",
        "rawvideo",
        "-vcodec",
        "rawvideo",
        "-pix_fmt",
        "rgb24",
        "-s",
        f"{W}x{H}",
        "-r",
        str(fps),
        "-i",
        "-",
        "-i",
        str(master_wav),
        "-c:v",
        "libx264",
        "-preset",
        "medium",
        "-crf",
        "18",
        "-pix_fmt",
        "yuv420p",
        "-c:a",
        "aac",
        "-b:a",
        "320k",
        "-ar",
        "48000",
        "-shortest",
        "-movflags",
        "+faststart",
        str(out_mp4),
    ]
    proc = subprocess.Popen(cmd, stdin=subprocess.PIPE)
    assert proc.stdin is not None

    for fi in range(n_frames):
        t = fi / fps
        if t < 4.4:
            is_on = False
            snap_key = "standby"
            badge_txt = "BEFORE｜プラグイン OFF（宅録生マイク音声）"
            badge_col = (225, 29, 72)
            headline = "部屋のこもり（315/580Hz）と暗騒音で抜けない生声…"
            subline = f"VocalGzzio v{ver} 実機 C++ DSP 聴き比べ（{VOCAL_CREDIT_SHORT}）"
        elif t < 9.6:
            is_on = True
            snap_key = "okeglue"
            badge_txt = f"AFTER｜VocalGzzio v{ver} ON（完全ドライ＆バレないプロ仕様）"
            badge_col = (16, 185, 129)
            headline = "不自然な加工感・音割れゼロ！リバーブ無しで芯まで澄み渡る素声へ"
            subline = "完全フラット足し算起動 × 部屋ノイズ共有保持 × 連続ライブAI学習"
        elif t < 12.6:
            is_on = False
            snap_key = "standby"
            badge_txt = "BEFORE｜伴奏MIX ＋ プラグイン OFF"
            badge_col = (225, 29, 72)
            headline = "伴奏と重なると中低域がぶつかって歌詞が埋もれる…"
            subline = "SYNCROOM合奏・OBS歌枠・DAW宅録で起きがちな声埋もれを再現"
        elif t < 17.6:
            is_on = True
            snap_key = "detail_io" if t >= 15.2 else "yurufuwa"
            badge_txt = "AFTER｜ゼロ歪み伴奏馴染み × 縦型ジュースUI ＆ 詳細モノ/ステレオI/O"
            badge_col = (14, 165, 233)
            headline = "伴奏の前へ自然に浮かび上がる歌声！高音強唱でも音割れゼロ"
            subline = "ゆるふわ縦型ジュース復活 × 詳細画面I/O常設 × 20Hz-20kHz全域手動EQ"
        else:
            is_on = True
            snap_key = "gamepad_pop" if t < 19.8 else "legacy_pop"
            badge_txt = f"PRO OVERHAUL｜コントローラー割当編集・大文字歴代UI・世界15言語 (v{ver})"
            badge_col = (99, 102, 241)
            headline = "実戦の使いやすさを徹底追求！無料体験版（Win/Mac）今すぐお試し"
            subline = f"BOOTH 無料体験版(0円) ＆ 買い切り製品版(2,500円)｜{VOCAL_CREDIT_SHORT}"

        canvas = Image.new("RGB", (W, H), (10, 14, 23))
        draw = ImageDraw.Draw(canvas)

        # 上部ヘッダー（日本語バッジ文字がピルからはみ出ない余裕幅を確保）
        top_y = 66 if vertical else 24
        bw_pill = 1220 if not vertical else 1020
        bx0 = (W - bw_pill) // 2
        draw_pill(draw, (bx0, top_y, bx0 + bw_pill, top_y + 46), fill=badge_col, outline=(255, 255, 255), radius=23, width=2)
        draw.text((W // 2, top_y + 23), badge_txt, font=f_badge, fill=(255, 255, 255), anchor="mm")

        draw.text((W // 2, top_y + 78), headline, font=f_title, fill=(248, 250, 252), anchor="mm")
        if vertical:
            draw.text((W // 2, top_y + 128), subline, font=f_sub, fill=(148, 163, 184), anchor="mm")

        # プラグイン実機UI＋リアルタイム音声同期スペクトラム＆メーター
        border_col = (52, 211, 153) if is_on else (244, 63, 94)
        draw.rounded_rectangle((ux - 4, uy - 4, ux + uw + 4, uy + uh + 4), radius=14, outline=border_col, width=4)
        canvas.paste(loaded[snap_key], (ux, uy))
        if snap_key in ("standby", "okeglue", "lang_en"):
            draw_live_plugin_overlay(draw, ux, uy, uw, uh, spec[fi], float(env[fi]), is_on)

        # 下部進行バー＆情報フッター
        fy = H - (210 if vertical else 58)
        draw.text((W // 2, fy), subline if not vertical else f"VocalGzzio v{ver}  |  Windows & macOS VST3 / AU / Standalone", font=f_foot, fill=(186, 230, 253), anchor="mm")
        prog_w = int((W - 160) * (fi / max(1, n_frames - 1)))
        py = H - (150 if vertical else 22)
        draw.rounded_rectangle((80, py, W - 80, py + 8), radius=4, fill=(30, 41, 59))
        draw.rounded_rectangle((80, py, 80 + max(8, prog_w), py + 8), radius=4, fill=border_col)

        proc.stdin.write(canvas.tobytes())

    proc.stdin.close()
    rc = proc.wait()
    if rc != 0:
        raise RuntimeError(f"ffmpeg video encode failed with code {rc}")

    # 【最重要】エンコード後の最終MP4音声トラックをデコードして0.1秒刻み全22.0秒を監査！
    audit_audio_file(out_mp4)
    return out_mp4


def main() -> int:
    parser = argparse.ArgumentParser(description="Build & Forensically Verify VocalGzzio Promo Videos")
    parser.add_argument("--out-dir", default="", help="出力ディレクトリ")
    parser.add_argument("--ui-snapshot", default="", help="ui_snapshot.exe の明示パス")
    args = parser.parse_args()

    if check_repo_version_sync(REPO_ROOT) != 0:
        return 1

    ver = read_project_version(REPO_ROOT)
    ffmpeg = find_ffmpeg()
    snap_exe = resolve_verified_ui_snapshot(ver, args.ui_snapshot)

    out_dir = Path(args.out_dir) if args.out_dir else (REPO_ROOT / "配布物" / f"promo_v{ver}")
    out_dir.mkdir(parents=True, exist_ok=True)

    snaps = ensure_snapshots(snap_exe, out_dir / "snapshots")
    master_wav, master_audio, _, _ = build_verified_before_after_audio(ffmpeg, snap_exe, out_dir, ver)

    mp4_16x9 = out_dir / f"VocalGzzio_v{ver}_Demo_16x9.mp4"
    mp4_9x16 = out_dir / f"VocalGzzio_v{ver}_Shorts_9x16.mp4"

    encode_and_verify_video(ffmpeg, mp4_16x9, master_wav, master_audio, snaps, ver, vertical=False)
    encode_and_verify_video(ffmpeg, mp4_9x16, master_wav, master_audio, snaps, ver, vertical=True)

    print(f"[ALL MEDIA GATES PASSED] Clean v{ver} videos ready:\n  16:9 -> {mp4_16x9}\n  9:16 -> {mp4_9x16}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
