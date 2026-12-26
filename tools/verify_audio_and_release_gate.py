#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
VocalGzzio 恒久品質ゲート (verify_audio_and_release_gate.py)
同じミス（プロモーション動画・音声のバリバリ音割れ、古いバイナリ参照、配布READMEの版番号取り残し）を
構造的に二度と繰り返さないための自動検証ゲート（CTest および動画生成・配布前チェックから共通実行）。

1. --check-repo (引数なし時の既定・CTest自動実行):
   - CMakeLists.txt の project(VocalGzzio VERSION X.Y.Z) を単一情報源として取得
   - Source/PluginEditor.cpp の最新スロット(Slot 0)が JucePlugin_VersionString 単一情報源を参照していることを検証
   - 配布物/はじめにお読みください_製品版.txt と 体験版.txt の全バージョン表記・Setup exe名が
     すべて X.Y.Z と完全一致し、旧版番号の取り残しが 0 件であることを検証（外部パッケージ不要・Mac/Win CI対応）

2. --audit-audio <wav_or_mp4> [...]:
   - WAV（16/24/32bit）または MP4/FLAC（ffmpegデコード）を 48kHz ステレオで全サンプル検査
   - 0.1秒刻みの全時間帯で NaN/Inf・デジタルクリップ・1サンプル段差(|dx|)・2階差分スパイク(|d2x|)・
     256サンプルブロック境界ジャンプを精密監査し、1箇所でも異常があれば該当秒数を出力して非ゼロ終了する。
"""
import argparse
import math
import re
import shutil
import struct
import subprocess
import sys
import wave
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parent.parent


def read_project_version(repo_root: Path = REPO_ROOT) -> str:
    cmake_text = (repo_root / "CMakeLists.txt").read_text(encoding="utf-8-sig")
    m = re.search(r"project\(\s*VocalGzzio\s+VERSION\s+(\d+\.\d+\.\d+)", cmake_text)
    if not m:
        raise RuntimeError("CMakeLists.txt から project(VocalGzzio VERSION X.Y.Z) を検出できません。")
    return m.group(1)


def check_repo_version_sync(repo_root: Path = REPO_ROOT) -> int:
    ver = read_project_version(repo_root)
    failures = []

    editor_cpp = (repo_root / "Source" / "PluginEditor.cpp").read_text(encoding="utf-8", errors="replace")
    if '"v" JucePlugin_VersionString' not in editor_cpp:
        failures.append("Source/PluginEditor.cpp: Slot 0 が '\"v\" JucePlugin_VersionString' 単一情報源を使用していません。")

    # v8.3.0: 恒久品質ルール台帳の存在と構造的再発防止チェック（同じミスを二度と繰り返さない）
    rules_md = repo_root / "docs" / "USER_QUALITY_RULES.md"
    if not rules_md.exists():
        failures.append("docs/USER_QUALITY_RULES.md: 恒久品質ルール台帳が存在しません。")

    proc_cpp = (repo_root / "Source" / "PluginProcessor.cpp").read_text(encoding="utf-8", errors="replace")
    if "xL * (1.0f - blend) + tailVibFormL.processSample" in proc_cpp:
        failures.append("Source/PluginProcessor.cpp: 語尾ビブラートにジェットフランジャー(原音+遅延混合)が再混入しています！")

    tooltips_h = (repo_root / "Source" / "Tooltips.h").read_text(encoding="utf-8", errors="replace")
    if 'dn_relearn_label() const { return T ("AI学習"' not in tooltips_h:
        failures.append("Source/Tooltips.h: dn_relearn_label が 'AI学習' に統一されていません。")

    readme_specs = [
        (
            repo_root / "配布物" / "はじめにお読みください_製品版.txt",
            [f"VocalGzzio v{ver}", f"VocalGzzio_Setup_v{ver}.exe"],
            r"VocalGzzio_Setup_v(\d+\.\d+\.\d+)\.exe",
        ),
        (
            repo_root / "配布物" / "はじめにお読みください_体験版.txt",
            [f"VocalGzzio v{ver}", f"VocalGzzio_Trial_Setup_v{ver}.exe"],
            r"VocalGzzio_Trial_Setup_v(\d+\.\d+\.\d+)\.exe",
        ),
    ]

    for path, must_have, setup_regex in readme_specs:
        if not path.exists():
            failures.append(f"{path.name}: ファイルが存在しません。")
            continue
        txt = path.read_text(encoding="utf-8-sig")
        for token in must_have:
            if token not in txt:
                failures.append(f"{path.name}: '{token}' が見つかりません。")
        for found_ver in re.findall(setup_regex, txt):
            if found_ver != ver:
                failures.append(f"{path.name}: 古いインストーラ版番号 v{found_ver} が残っています（現在 v{ver}）。")
        for hdr_ver in re.findall(r"VocalGzzio v(\d+\.\d+\.\d+)\s*[—\-]", txt):
            if hdr_ver != ver:
                failures.append(f"{path.name}: 古い見出し版番号 v{hdr_ver} が残っています（現在 v{ver}）。")
        for en_ver in re.findall(r"English Quick Start Guide\s*[—\-]\s*VocalGzzio v(\d+\.\d+\.\d+)", txt):
            if en_ver != ver:
                failures.append(f"{path.name}: 英語ガイド見出しに古い版番号 v{en_ver} が残っています（現在 v{ver}）。")

    if failures:
        for msg in failures:
            print(f"[FAIL] {msg}", file=sys.stderr)
        return 1

    print(f"[PASS] Repo single-source version gate verified cleanly for VocalGzzio v{ver}")
    return 0


def find_ffmpeg() -> str:
    candidates = [
        shutil.which("ffmpeg"),
        r"C:\Users\silve\AppData\Local\Microsoft\WinGet\Links\ffmpeg.exe",
    ]
    for c in candidates:
        if c and Path(c).exists():
            return str(c)
    raise RuntimeError("ffmpeg が見つかりません。")


def load_stereo_float32(path: Path, target_sr: int = 48000):
    import numpy as np

    suffix = path.suffix.lower()
    if suffix == ".wav":
        try:
            with wave.open(str(path), "rb") as wf:
                nch = wf.getnchannels()
                sw = wf.getsampwidth()
                sr = wf.getframerate()
                nframes = wf.getnframes()
                raw = wf.readframes(nframes)
            if sw == 2 and sr == target_sr:
                arr = np.frombuffer(raw, dtype=np.int16).astype(np.float32) / 32768.0
                arr = arr.reshape(-1, nch)
                if nch == 1:
                    arr = np.column_stack([arr[:, 0], arr[:, 0]])
                return arr[:, :2], sr
            if sw == 3 and sr == target_sr:
                b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3)
                signed = (
                    b[:, 0].astype(np.int32)
                    | (b[:, 1].astype(np.int32) << 8)
                    | (b[:, 2].astype(np.int32) << 16)
                )
                signed = np.where(signed & 0x800000, signed - 0x1000000, signed)
                arr = (signed.astype(np.float32) / 8388608.0).reshape(-1, nch)
                if nch == 1:
                    arr = np.column_stack([arr[:, 0], arr[:, 0]])
                return arr[:, :2], sr
        except wave.Error:
            pass

    ffmpeg = find_ffmpeg()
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
            str(target_sr),
            "-ac",
            "2",
            "-",
        ]
    )
    arr = np.frombuffer(raw, dtype=np.float32).reshape(-1, 2)
    return arr, target_sr


def audit_audio_file(
    path: Path,
    max_peak: float = 0.95,
    max_dx: float = 0.44,
    max_d2x: float = 0.45,
    max_d2_crest: float = 8.5,
    block_size: int = 256,
    silence_end_sec: float = 0.0,
    max_silence_db: float = -70.0,
) -> dict:
    import numpy as np

    path = Path(path)
    if not path.exists():
        raise FileNotFoundError(f"監査対象の音声/動画ファイルが存在しません: {path}")

    stereo, sr = load_stereo_float32(path, 48000)
    if len(stereo) < 1024:
        raise RuntimeError(f"{path.name}: サンプル数が少なすぎます ({len(stereo)} samples)")

    if not np.all(np.isfinite(stereo)):
        raise RuntimeError(f"[AUDIO GATE FAIL] {path.name}: NaN または Inf が含まれています！")

    peak = float(np.max(np.abs(stereo)))
    dx = np.abs(np.diff(stereo, axis=0))
    d2x = np.abs(np.diff(stereo, n=2, axis=0))

    global_max_dx = float(np.max(dx))
    global_max_d2x = float(np.max(d2x))

    # 256サンプルブロック境界 vs 内部99.9%点比較
    blk_indices = np.arange(block_size, len(stereo), block_size) - 1
    blk_max_dx = float(np.max(dx[blk_indices])) if len(blk_indices) > 0 else 0.0
    interior_p999_dx = float(np.percentile(dx, 99.9))

    # 0.1秒ごとの全区間スキャン + 中心64サンプル(~1.33ms)局所インパルスクレスト比監査
    # （自然な 8〜12kHz のサ行歯擦音は立ち上がり端でも [idx-32..idx-3]+[idx+3..idx+32] に複数周期が含まれ crest <= 7.6 となる一方、
    #   母音中の1サンプル段差・バリバリ音割れは crest = 8.8..15.0+ となって100%摘発される）
    win = sr // 10
    crest_by_bin: dict[int, float] = {}
    global_max_crest = 0.0
    for ch in range(stereo.shape[1]):
        arr = d2x[:, ch]
        cand = np.where(arr > 0.085)[0]
        for idx in cand:
            if idx < 32 or idx + 33 >= len(arr):
                continue
            bg = np.concatenate([arr[idx - 32 : idx - 2], arr[idx + 3 : idx + 33]])
            bg_rms = float(np.sqrt(np.mean(bg ** 2)))
            c = float(arr[idx]) / max(0.008, bg_rms)
            if c > global_max_crest:
                global_max_crest = c
            b_idx = int(idx // win)
            if c > crest_by_bin.get(b_idx, 0.0):
                crest_by_bin[b_idx] = c

    bad_windows = []
    for b_idx, w0 in enumerate(range(0, len(d2x), win)):
        w1 = min(len(d2x), w0 + win)
        w_dx = float(np.max(dx[w0:w1]))
        w_d2x = float(np.max(d2x[w0:w1]))
        w_pk = float(np.max(np.abs(stereo[w0:w1])))
        w_crest = crest_by_bin.get(b_idx, 0.0)
        if w_pk > max_peak or w_dx > max_dx or w_d2x > max_d2x or w_crest > max_d2_crest:
            t0 = w0 / sr
            t1 = w1 / sr
            bad_windows.append(
                f"{t0:.1f}-{t1:.1f}s(pk={w_pk:.3f},dx={w_dx:.3f},d2x={w_d2x:.3f},crest={w_crest:.1f})"
            )

    silence_db = None
    if silence_end_sec > 0.10:
        s0 = int(0.06 * sr)
        s1 = min(len(stereo), int(silence_end_sec * sr))
        if s1 > s0 + 256:
            rms = float(np.sqrt(np.mean(stereo[s0:s1] ** 2)) + 1e-10)
            silence_db = 20.0 * math.log10(rms)
            if silence_db > max_silence_db:
                bad_windows.append(f"silence_floor={silence_db:.1f}dBFS>{max_silence_db:.1f}dBFS")

    if blk_max_dx > max(0.24, interior_p999_dx * 2.50):
        bad_windows.append(f"block_boundary_jump(blk_dx={blk_max_dx:.4f},p999={interior_p999_dx:.4f})")

    metrics = {
        "file": path.name,
        "duration_sec": round(len(stereo) / sr, 3),
        "peak": round(peak, 4),
        "peak_db": round(20.0 * math.log10(max(1e-9, peak)), 2),
        "max_dx": round(global_max_dx, 4),
        "max_d2x": round(global_max_d2x, 4),
        "max_d2_crest": round(global_max_crest, 2),
        "blk_max_dx": round(blk_max_dx, 4),
        "interior_p999_dx": round(interior_p999_dx, 4),
        "silence_db": round(silence_db, 2) if silence_db is not None else None,
    }

    if bad_windows:
        detail = ", ".join(bad_windows[:12])
        raise RuntimeError(f"[AUDIO GATE REJECTED] {path.name}: {detail} | metrics={metrics}")

    print(
        f"[AUDIO GATE PASS] {path.name} ({metrics['duration_sec']:.2f}s): "
        f"peak={metrics['peak']:.4f} ({metrics['peak_db']:.2f} dBFS), "
        f"max|dx|={metrics['max_dx']:.4f}, max|d2x|={metrics['max_d2x']:.4f}, "
        f"maxCrest={metrics['max_d2_crest']:.2f}, blkMax|dx|={metrics['blk_max_dx']:.4f}"
        + (f", silence={metrics['silence_db']:.1f} dBFS" if silence_db is not None else "")
    )
    return metrics


def main() -> int:
    parser = argparse.ArgumentParser(description="VocalGzzio Permanent Audio & Release Quality Gate")
    parser.add_argument("--check-repo", action="store_true", help="版番号・単一情報源・配布READMEの整合を検査")
    parser.add_argument("--audit-audio", nargs="*", default=[], help="波形段差・バリバリ音割れ・クリップを監査するWAV/MP4パス")
    parser.add_argument("--silence-end-sec", type=float, default=0.0, help="先頭無音フロア検査の終了秒")
    parser.add_argument("--max-dx", type=float, default=0.44)
    parser.add_argument("--max-d2x", type=float, default=0.45)
    parser.add_argument("--max-d2-crest", type=float, default=8.5)
    args = parser.parse_args()

    if not args.audit_audio or args.check_repo:
        rc = check_repo_version_sync(REPO_ROOT)
        if rc != 0:
            return rc

    for f in args.audit_audio:
        audit_audio_file(
            Path(f),
            max_dx=args.max_dx,
            max_d2x=args.max_d2x,
            max_d2_crest=args.max_d2_crest,
            silence_end_sec=args.silence_end_sec,
        )
    return 0


if __name__ == "__main__":
    sys.exit(main())
