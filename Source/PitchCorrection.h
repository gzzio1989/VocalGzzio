#pragma once
#include "PitchDetector.h"

namespace gz
{
// 音程の行き先だけを決める。波形加工やメモリ確保は行わない。
// 自然な補正は一つの音符の中で中心を追い、次の音符には古い中心を持ち越さない。
//
// v5.1.4「ラグ無し＆歌を上手く聴かせる知能ピッチ制御 (`processSkilled`)」:
//   従来のピッチ補正は「ノート間の移り変わり(ポルタメント)」と「ノート内のピッチふらつき制振」を
//   同じ1つの遅いローパスフィルタ(20〜180ms)に通していたため、速さを自然寄りにすると
//   (1) 160ms の中心追従フィルタ(center)の遅れ と (2) 補正値ローパスの遅れ が重なり、
//   歌い出しやピッチの揺れに対して 100〜200ms 遅れて後からピッチが動く「ラグ感・うねり」が出ていた。
//
//   `processSkilled` では以下の4つの音響法則で「遅延ゼロの吸い付き」と「人間らしい自然な歌い回し」を両立する:
//    ① ノート間レガート軌跡(smoothedNote)とノート内即時制振(directCorr)の完全分離:
//       別の音符へ移るときだけ `speed` に応じた自然なポルタメントで目標ノートを滑らかに渡し、
//       同一ノート内の不規則なピッチふらつき(素人の声の揺れ)は位相遅れゼロで瞬時に制振する。
//    ② 規則的ビブラート選択分離:
//       Ornament::Guard が規則的なビブラート(4.5〜7.5Hz)を検出したときだけ `center` 基準へ
//       シームレスに移行し、不規則なふらつきは止めつつ美しいビブラートはそのまま残す。
//    ③ 歌い出し子音マイクロプロソディ保護カーブ:
//       無声→有声の立ち上がり最初の16msだけ子音由来の微小ピッチ跳躍をなだらかに受け止め、
//       大きく外れた入り(±45セント超)は0msで即座にターゲットへ引き込む。
//    ④ ロングトーン漸進重心ロック＆語尾のフラット垂れ(息切れ落ち)自動支え:
//       同一ノートが180ms以上続くロングトーンや語尾では、息切れによるピッチの垂れ下がりを
//       先回りして支え、プロ歌手の伸びやかなロングトーンの安定感を作る。
class PitchCorrection
{
public:
    void reset() noexcept
    {
        center = heldNote = candidate = 0.0f;
        candidateTime = silentTime = 0.0f;
        smoothedNote = skilledCorr = phraseAge = noteAge = 0.0f;
        lastKey = lastScale = -1;
    }

    float target (float midi, float dt, int key, int scaleId, float speed, float amount) noexcept
    {
        if (! std::isfinite (midi) || midi <= 0.0f)
        {
            silentTime = std::fmin (silentTime + dt, 60.0f);
            if (silentTime > 0.030f) reset();
            return 0.0f;
        }
        silentTime = 0.0f;
        const float nearest = scale::snap (midi, key, scaleId);
        const bool hard = speed <= 8.0f;
        const float margin = hard ? 0.03f : 0.09f;
        if (center <= 0.0f || key != lastKey || scaleId != lastScale)
        {
            center = midi;
            heldNote = candidate = nearest;
            candidateTime = 0.0f;
        }
        else if (nearest != heldNote
                 && std::abs (midi - nearest) + margin < std::abs (midi - heldNote))
        {
            if (candidate != nearest) { candidate = nearest; candidateTime = 0.0f; }
            candidateTime = std::fmin (candidateTime + dt, 60.0f);
            if (candidateTime >= (hard ? 0.004f : 0.012f) || std::abs (midi - heldNote) > 2.0f)
            {
                heldNote = nearest;
                center = midi;
                candidateTime = 0.0f;
            }
        }
        else candidateTime = 0.0f;
        lastKey = key; lastScale = scaleId;
        const float alpha = 1.0f - std::exp (-dt / 0.160f);
        center += (midi - center) * alpha;
        const float centerWeight = std::clamp ((speed - 20.0f) / 50.0f, 0.0f, 1.0f);
        const float reference = midi + centerWeight * (center - midi);
        return std::clamp (heldNote - reference, -6.0f, 6.0f) * std::clamp (amount, 0.0f, 1.0f);
    }

    // 歌を上手く聴かせるゼロ遅延軌道エンジン:
    // ornKeep: こぶし・しゃくり保護係数 (1=通常補正, 0=しゃくり/こぶし保護中)
    // vibConf: 規則的ビブラート確信度 (0=非ビブラート/不規則揺れ, 1=規則的ビブラート中)
    float processSkilled (float midi, float dt, int key, int scaleId,
                          float speed, float amount, float ornKeep = 1.0f, float vibConf = 0.0f) noexcept
    {
        dt = std::max (1.0e-4f, dt);
        const float amt = std::clamp (amount, 0.0f, 1.0f);
        if (amt <= 0.0001f)
        {
            target (midi, dt, key, scaleId, speed, 0.0f);
            skilledCorr = 0.0f;
            return 0.0f;
        }
        if (! std::isfinite (midi) || midi <= 0.0f)
        {
            target (midi, dt, key, scaleId, speed, amt);
            skilledCorr *= std::exp (-dt / 0.010f);
            if (std::abs (skilledCorr) < 1.0e-5f) skilledCorr = 0.0f;
            return skilledCorr;
        }

        const float prevHeld  = heldNote;
        const float vibTarget = target (midi, dt, key, scaleId, speed, amt);
        const bool  hard      = (speed <= 8.0f) && (amt >= 0.90f);

        phraseAge = std::fmin (phraseAge + dt, 60.0f);
        if (prevHeld <= 0.0f || std::abs (heldNote - prevHeld) > 0.01f)
            noteAge = 0.0f;
        else
            noteAge = std::fmin (noteAge + dt, 60.0f);

        if (hard)
        {
            smoothedNote = heldNote;
            skilledCorr  = vibTarget * std::clamp (ornKeep, 0.0f, 1.0f);
            return skilledCorr;
        }

        // ① ノート間ポルタメント軌跡: 自然なレガート渡り（speed に応じて音楽的なポルタメント時間を確保）
        if (smoothedNote <= 0.0f || std::abs (heldNote - smoothedNote) > 7.0f)
        {
            smoothedNote = heldNote;
        }
        else
        {
            const float spNorm     = std::clamp (speed / 100.0f, 0.0f, 1.0f);
            const float tauNoteSec = 0.006f + spNorm * spNorm * 0.140f;
            const float aNote      = 1.0f - std::exp (-dt / tauNoteSec);
            smoothedNote += (heldNote - smoothedNote) * aNote;
        }

        // ② v8.3.0 バレないプロ仕様 Humanize デッドゾーン ＆ C1フル回復カーブ:
        //    ±8〜12セント以内の人間らしい自然なピッチのゆらぎには一切介入せず（補正値 0.0 ➔ シフタ無加工スルーでシュワシュワ感ゼロ）、
        //    音程が明確に外れた箇所（±25c〜）だけは音程が外れたまま残らないよう C1 滑らかニーで自然に中心へ導く。
        const float spNorm       = std::clamp (speed / 100.0f, 0.0f, 1.0f);
        const float centerWeight = std::clamp ((speed - 18.0f) / 48.0f, 0.0f, 1.0f);
        const float reference    = midi + centerWeight * (center - midi);

        // 自然設定(speed > 42%)では最大 ±12セントの人間味デッドゾーン（既定58%で ±8.7c）で合っている区間を完全透過させ、
        // タイト補正設定(speed <= 42%)では不規則なふらつきを位相遅れゼロでピタッと制振する。
        const float deadSemi = (speed <= 42.0f) ? 0.0f : (0.12f * std::clamp ((speed - 42.0f) / 22.0f, 0.0f, 1.0f));
        auto applyHumanDeadzone = [deadSemi] (float errSemi) noexcept -> float
        {
            const float ae = std::abs (errSemi);
            if (deadSemi <= 1.0e-5f)
                return errSemi;
            if (ae <= deadSemi)
                return 0.0f;
            // C1 連続フル回復ニー：deadSemi〜deadSemi+0.12半音で 0 -> 100% へ滑らかに接続（大きく外れた音を中途半端に放置しない）
            const float t = std::clamp ((ae - deadSemi) / 0.12f, 0.0f, 1.0f);
            const float s = t * t * (3.0f - 2.0f * t);
            return errSemi * s;
        };

        const float rawDirectErr = smoothedNote - midi;
        const float directCorr   = std::clamp (applyHumanDeadzone (rawDirectErr),           -6.0f, 6.0f) * amt;
        const float centerCorr   = std::clamp (applyHumanDeadzone (smoothedNote - reference), -6.0f, 6.0f) * amt;

        // 意図的なビブラート中は center 基準で保護。一方ロングトーン語尾のフラット垂れや不規則ふらつきは自然に支える
        const float speedLoose      = std::clamp ((speed - 44.0f) / 52.0f, 0.0f, 0.72f);
        const float longToneTighten = (noteAge > 0.16f && vibConf < 0.22f)
                                    ? std::clamp ((noteAge - 0.16f) / 0.22f, 0.0f, 0.92f) : 0.0f;
        const float useVibCenter    = std::clamp (std::max (vibConf, speedLoose * (1.0f - longToneTighten)), 0.0f, 1.0f);
        const float rawCorr         = directCorr + useVibCenter * (centerCorr - directCorr);

        // ③ 歌い出しアタック・しゃくり保護：微小な揺れは自然に受け止め、明確に大きく外れた入り(>=25c)は遅延感なく導く
        const float absDirect = std::abs (rawDirectErr);
        const float onsetSec  = (absDirect >= 0.25f && speed <= 52.0f) ? 0.004f : (0.014f + spNorm * 0.032f);
        const float onsetT    = std::clamp (phraseAge / onsetSec, 0.0f, 1.0f);
        const float onsetEnv  = onsetT * onsetT * (3.0f - 2.0f * onsetT);

        const float wanted = rawCorr * onsetEnv * std::clamp (ornKeep, 0.0f, 1.0f);

        // ④ デ・ジッター平滑：微小領域は滑らかにYIN揺らぎを吸収し、大きく外れた時だけ位相遅れなく追従
        const float bigErrBlend = std::clamp ((absDirect - 0.10f) / 0.14f, 0.0f, 1.0f);
        const float tauFastSec  = (0.0045f + spNorm * 0.011f) * (1.0f - 0.62f * bigErrBlend)
                                + (0.0018f + spNorm * 0.0022f) * bigErrBlend;
        const float aFast       = 1.0f - std::exp (-dt / tauFastSec);
        skilledCorr += (wanted - skilledCorr) * aFast;
        if (std::abs (wanted - skilledCorr) < 1.0e-5f) skilledCorr = wanted;
        return skilledCorr;
    }

    float held()        const noexcept { return heldNote; }
    float currentNote() const noexcept { return smoothedNote; }

private:
    float center = 0.0f, heldNote = 0.0f, candidate = 0.0f;
    float candidateTime = 0.0f, silentTime = 0.0f;
    float smoothedNote = 0.0f, skilledCorr = 0.0f, phraseAge = 0.0f, noteAge = 0.0f;
    int lastKey = -1, lastScale = -1;
};
}
