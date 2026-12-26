// VocalGzzio v8.3.0 包括品質監査テスト (dsp_v830_pro_stealth_additive_and_ui_audit.cpp)
// 実機REAPER検証フィードバックに基づく全9領域を物理数値＆実機オブジェクトで厳格検証する。
#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PresetDefs.h"
#include "Tooltips.h"
#include "VocalSkillEnhancer.h"
#include "PitchCorrection.h"
#include "BrokenMicSafuCanceller.h"
#include "SyncroomBroadcastEngine.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
constexpr double kPi = 3.14159265358979323846;

void setParamReal (VocalGzzioProcessor& p, const char* id, float val)
{
    if (auto* prm = p.apvts.getParameter (id))
        prm->setValueNotifyingHost (p.apvts.getParameterRange (id).convertTo0to1 (val));
}

float getParamReal (VocalGzzioProcessor& p, const char* id)
{
    return p.apvts.getRawParameterValue (id)->load();
}

// リアルな歌唱波形（基音＋倍音＋ビブラート＋ダイナミック強弱フレーズ）生成
std::vector<float> makeRealisticVocal (double sr, double sec, float baseHz, float amp, bool withVibrato)
{
    const int N = (int) std::round (sr * sec);
    std::vector<float> out ((size_t) N, 0.0f);
    double phase = 0.0;
    for (int i = 0; i < N; ++i)
    {
        const double t = (double) i / sr;
        const double env = (t < 0.03) ? (t / 0.03) : ((t > sec - 0.04) ? std::max (0.0, (sec - t) / 0.04) : 1.0);
        const double phrase = 0.65 + 0.35 * std::sin (2.0 * kPi * 1.1 * t);
        const double vibSemi = withVibrato ? (0.18 * std::sin (2.0 * kPi * 5.6 * t)) : 0.0;
        const double instHz = baseHz * std::pow (2.0, vibSemi / 12.0);
        phase += 2.0 * kPi * instHz / sr;
        const double sig = 0.62 * std::sin (phase)
                         + 0.24 * std::sin (2.0 * phase + 0.3)
                         + 0.11 * std::sin (3.0 * phase + 0.7)
                         + 0.05 * std::sin (5.0 * phase + 1.1);
        out[(size_t) i] = (float) (amp * env * phrase * sig);
    }
    return out;
}

// 単純サイン波のTHD測定（SYNCROOM・劣化修復が波形を歪ませていないかを直接定量監査）
double measureSineThdPct (const std::vector<float>& y, double sr, double f0Hz, int skipSamples)
{
    const int N = (int) y.size() - skipSamples;
    if (N < 1024) return 100.0;
    double c1 = 0.0, s1 = 0.0, totSq = 0.0;
    double mean = 0.0;
    for (int i = 0; i < N; ++i)
        mean += (double) y[(size_t) (skipSamples + i)];
    mean /= (double) N;
    for (int i = 0; i < N; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (double) i / (double) N);
        const double v = ((double) y[(size_t) (skipSamples + i)] - mean) * w;
        const double ph = 2.0 * kPi * f0Hz * (double) i / sr;
        c1 += v * std::cos (ph);
        s1 += v * std::sin (ph);
        totSq += v * v;
    }
    // Hann窓の正規化係数補正 (sum(w^2) = 0.375*N, sum(w*cos^2) = 0.25*N)
    const double fundAmp = 2.0 * std::hypot (c1, s1) / (0.5 * (double) N);
    const double fundPwr = 0.5 * fundAmp * fundAmp;
    const double totPwr  = totSq / (0.375 * (double) N);
    const double distPwr = std::max (0.0, totPwr - fundPwr);
    return 100.0 * std::sqrt (distPwr / std::max (1e-12, fundPwr));
}

bool fail (const char* msg)
{
    std::fprintf (stderr, "[FAIL] %s\n", msg);
    return false;
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI guiInit;
    constexpr double sr = 48000.0;
    constexpr int blk = 256;

    // ------------------------------------------------------------------------
    // 1. SYNCROOM 全7ガードモード（特に Mode 3 夜・小声, Mode 4 吹かれ音程, Mode 7 オケ馴染みOBS不割）の
    //    音割れ・高THD・急峻段差ゼロ監査
    // ------------------------------------------------------------------------
    {
        static_assert (sizeof (vg::syncroom::SyncroomBroadcastEngine) == 256, "SyncroomBroadcastEngine must stay 256 bytes");
        for (int gm = 1; gm <= 7; ++gm)
        {
            vg::syncroom::SyncroomBroadcastEngine eng;
            eng.prepare (sr);

            // 大声歌唱 (0.55 peak, 330Hz) で THD ＆ ピーク ＆ 連続性監査
            const int N = (int) (sr * 1.2);
            std::vector<float> bufL ((size_t) N, 0.0f), bufR ((size_t) N, 0.0f);
            for (int i = 0; i < N; ++i)
            {
                const float env = (i < 480) ? ((float) i / 480.0f) : 1.0f;
                const float s = 0.52f * env * std::sin ((float) (2.0 * kPi * 330.0 * i / sr));
                bufL[(size_t) i] = bufR[(size_t) i] = s;
            }
            for (int pos = 0; pos < N; pos += blk)
            {
                const int n = std::min (blk, N - pos);
                eng.processPreSpace (bufL.data() + pos, bufR.data() + pos, n, true, 0, gm, true);
                eng.processPostMixCeiling (bufL.data() + pos, bufR.data() + pos, n, true);
            }

            float maxPk = 0.0f, maxDx = 0.0f;
            for (int i = 1; i < N; ++i)
            {
                maxPk = std::max (maxPk, std::abs (bufL[(size_t) i]));
                maxDx = std::max (maxDx, std::abs (bufL[(size_t) i] - bufL[(size_t) (i - 1)]));
            }
            const double thdPct = measureSineThdPct (bufL, sr, 330.0, (int) (sr * 0.45));
            std::printf ("[SYNCROOM Mode %d] loud-330Hz peak=%.4f maxDx=%.4f THD=%.2f%%\n", gm, maxPk, maxDx, thdPct);

            if (gm == 7 && maxPk > 0.675f)
                return fail ("SYNCROOM Mode 7 (OBS safe) exceeded -3.5 dBTP ceiling!");
            if (maxPk > 0.90f)
                return fail ("SYNCROOM guard mode exceeded -1.0 dBTP ceiling!");
            if (maxDx > 0.25f)
                return fail ("SYNCROOM guard mode produced harsh discontinuity / click!");
            if (thdPct > 3.5)
                return fail ("SYNCROOM guard mode distorted loud singing (THD > 3.5%)!");
        }
        std::printf ("[PASS] 1. SYNCROOM Modes 1..7 zero-distortion & headroom audit\n");
    }

    // ------------------------------------------------------------------------
    // 2. 劣化修復 (BrokenMicSafuCanceller Standard / Deep) の音割れ完全根治監査
    // ------------------------------------------------------------------------
    {
        for (int mode = 1; mode <= 2; ++mode)
        {
            gz::v590::BrokenMicSafuCanceller safu;
            safu.prepare (sr);
            auto vocal = makeRealisticVocal (sr, 1.5, 220.0f, 0.55f, true);
            auto dry   = vocal;
            auto vocalR = vocal;

            for (size_t pos = 0; pos < vocal.size(); pos += (size_t) blk)
            {
                const int n = (int) std::min<size_t> ((size_t) blk, vocal.size() - pos);
                safu.processBuffer (vocal.data() + pos, vocalR.data() + pos, n, 2, mode, 220.0f, 0.95f, false);
            }

            // クリーンな大声ビブラート歌唱に対して波形を壊していない（歪ませていない）ことを検証
            double diffSq = 0.0, drySq = 0.0;
            float maxJump = 0.0f;
            const size_t start = (size_t) (sr * 0.35);
            for (size_t i = start; i < vocal.size(); ++i)
            {
                const double d = (double) vocal[i] - (double) dry[i];
                diffSq += d * d;
                drySq  += (double) dry[i] * (double) dry[i];
                if (i > start)
                    maxJump = std::max (maxJump, std::abs (vocal[i] - vocal[i - 1]));
            }
            const double relErrPct = 100.0 * std::sqrt (diffSq / std::max (1e-12, drySq));
            std::printf ("[BrokenMicSafu Mode %d] clean-vocal relErr=%.2f%% maxJump=%.4f\n", mode, relErrPct, maxJump);
            if (relErrPct > 4.5)
                return fail ("BrokenMicSafuCanceller distorted clean singing vocal!");
            if (maxJump > 0.20f)
                return fail ("BrokenMicSafuCanceller introduced sharp waveform chop on clean vocal!");
        }
        std::printf ("[PASS] 2. BrokenMicSafuCanceller Standard & Deep zero-distortion audit\n");
    }

    // ------------------------------------------------------------------------
    // 3. プロ仕様・バレない歌うま補正＆自然音程補正（人間味デッドゾーン ＆ 語尾フランジャー根絶）
    // ------------------------------------------------------------------------
    {
        gz::v590::VocalIntonationStabilizer stab;
        stab.prepare (sr);
        std::vector<float> bufL (blk, 0.0f), bufR (blk, 0.0f);
        // 基準440Hzから +8セント以内（±11cデッドゾーン内）では補正量 0.00 cents
        for (int b = 0; b < 40; ++b)
        {
            const float hz = (b < 20) ? 440.0f : (440.0f * std::pow (2.0f, 0.08f / 12.0f));
            for (int i = 0; i < blk; ++i) bufL[(size_t) i] = bufR[(size_t) i] = 0.2f * std::sin (0.05f * (float) (b * blk + i));
            stab.processBlock (bufL.data(), bufR.data(), blk, hz, 0.92f, 0.0f);
        }
        if (stab.getLastCorrectionCents() > 0.5f)
            return fail ("VocalIntonationStabilizer applied correction inside +/-11c human deadzone!");

        gz::PitchCorrection pc;
        pc.reset();
        // A4(MIDI 69.0) + 7 cents (69.07)、自然速度58%・強さ48% → 人間味デッドゾーン内で 0.0 semitones
        const float midi7c = 69.07f;
        float lastShift = 0.0f;
        for (int b = 0; b < 30; ++b)
            lastShift = pc.processSkilled (midi7c, (float) blk / (float) sr, 0, 0, 58.0f, 0.48f, 1.0f, 0.0f);
        if (std::abs (lastShift) > 0.005f)
            return fail ("PitchCorrection::processSkilled pulled pitch inside human deadzone!");

        std::printf ("[PASS] 3. Pro-stealth human deadzone & pitch transparency audit\n");
    }

    // ------------------------------------------------------------------------
    // 4. ノイズゲート -6dB ヒステリシス＆90msホールド（境界チャタリング根絶）監査
    // ------------------------------------------------------------------------
    {
        VocalGzzioProcessor proc;
        proc.prepareToPlay (sr, blk);
        proc.resetToCleanNeutralState (false);
        setParamReal (proc, "gate_on", 1.0f);
        setParamReal (proc, "gate", -30.0f); // open=-30dB (0.0316), close=-36dB (0.0158)

        juce::AudioBuffer<float> buf (2, blk);
        juce::MidiBuffer midi;
        // まず -20 dB で確実にゲートを開く
        for (int b = 0; b < 15; ++b)
        {
            for (int i = 0; i < blk; ++i)
            {
                const float s = 0.10f * std::sin ((float) (2.0 * kPi * 300.0 * (b * blk + i) / sr));
                buf.setSample (0, i, s); buf.setSample (1, i, s);
            }
            proc.processBlock (buf, midi);
        }
        // 次に -32.5 dB（open -30dBより低いが close -36dBより高い境界帯域）を 0.4秒流す → 絶対に閉じない！
        double outSq = 0.0, inSq = 0.0;
        const int holdBlocks = (int) (sr * 0.4 / blk);
        for (int b = 0; b < holdBlocks; ++b)
        {
            for (int i = 0; i < blk; ++i)
            {
                const float s = 0.0237f * std::sin ((float) (2.0 * kPi * 300.0 * (b * blk + i) / sr));
                inSq += (double) s * s;
                buf.setSample (0, i, s); buf.setSample (1, i, s);
            }
            proc.processBlock (buf, midi);
            for (int i = 0; i < blk; ++i)
            {
                const float y = buf.getSample (0, i);
                outSq += (double) y * y;
            }
        }
        const double ratio = std::sqrt (outSq / std::max (1e-12, inSq));
        std::printf ("[NoiseGate Hysteresis] in-band(-32.5dB) passRatio=%.3f\n", ratio);
        if (ratio < 0.85)
            return fail ("Noise Gate closed / chattered inside hysteresis band!");
        std::printf ("[PASS] 4. Noise gate -6dB hysteresis & 90ms hold audit\n");
    }

    // ------------------------------------------------------------------------
    // 5. フラット足し算起動・全プリセット無リバーブ＆つぶさない無断変更ゼロ・ノイズ学習共有保持監査
    // ------------------------------------------------------------------------
    {
        VocalGzzioProcessor proc;
        proc.prepareToPlay (sr, blk);
        proc.resetToCleanNeutralState (false);
        if (getParamReal (proc, "revon") > 0.5f || getParamReal (proc, "revmix") > 0.1f)
            return fail ("Flat neutral state still had reverb enabled!");
        if (getParamReal (proc, "gate_on") > 0.5f || getParamReal (proc, "dn_relearn") > 0.5f)
            return fail ("Flat neutral state still had gate or AI learn enabled!");
        if (proc.isSingingSkillSuiteActive())
            return fail ("Flat neutral state still had Singing Skill enabled!");

        // 全 Finish / RefMix プリセットでリバーブ=0・立体ハロー=0・ユーザーの crush_on が保持されることを検証
        setParamReal (proc, "crush_on", 1.0f);
        for (int i = 0; i < gzzio::kNumFinishPresets; ++i)
        {
            gzzio::applyFinishPreset (i, [&] (const char* id, float v) { setParamReal (proc, id, v); });
            if (getParamReal (proc, "revon") > 0.5f || getParamReal (proc, "revmix") > 0.1f || getParamReal (proc, "argon_halo") > 0.1f)
                return fail ("Finish preset forced reverb or stereo halo ON!");
            if (getParamReal (proc, "crush_on") < 0.5f)
                return fail ("Finish preset overwrote user's crush_on setting!");
        }
        for (int i = 0; i < gzzio::kNumRefMixPresets; ++i)
        {
            gzzio::applyRefMixPreset (i, [&] (const char* id, float v) { setParamReal (proc, id, v); });
            if (getParamReal (proc, "revon") > 0.5f || getParamReal (proc, "revmix") > 0.1f || getParamReal (proc, "argon_halo") > 0.1f)
                return fail ("RefMix preset forced reverb or stereo halo ON!");
            if (getParamReal (proc, "crush_on") < 0.5f)
                return fail ("RefMix preset overwrote user's crush_on setting!");
        }

        // ノイズ測定データ共有保持の検証：学習後 → プリセット切替 → 通常リセット(preserve=true) → A/B切替 でも保持！
        proc.requestDenoiseLearn();
        juce::AudioBuffer<float> buf (2, blk);
        juce::MidiBuffer midi;
        uint32_t rng = 1234567u;
        for (int b = 0; b < (int) (sr * 2.2 / blk); ++b)
        {
            for (int i = 0; i < blk; ++i)
            {
                rng = rng * 1664525u + 1013904223u;
                const float n = 0.006f * ((float) ((int32_t) rng) / 2147483648.0f);
                buf.setSample (0, i, n); buf.setSample (1, i, n);
            }
            proc.processBlock (buf, midi);
        }
        if (! proc.isDenoiseLearned())
            return fail ("Denoise learning failed on room noise test signal!");

        gzzio::applyRefMixPreset (0, [&] (const char* id, float v) { setParamReal (proc, id, v); });
        proc.resetToCleanNeutralState (true);
        if (! proc.isDenoiseLearned())
            return fail ("Standard reset wiped measured room noise profile!");

        // 未学習XMLを読んでも既存ノイズ学習を破壊しない
        {
            juce::MemoryBlock mb;
            proc.getStateInformation (mb);
            if (auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize()))
            {
                if (auto* d = xml->getChildByName ("DENOISE"))
                    d->setAttribute ("learned", false);
                juce::MemoryBlock mbUnlearned;
                juce::AudioProcessor::copyXmlToBinary (*xml, mbUnlearned);
                proc.setStateInformation (mbUnlearned.getData(), (int) mbUnlearned.getSize());
            }
        }
        if (! proc.isDenoiseLearned())
            return fail ("Loading unlearned XML wiped existing room noise profile!");

        // 明示的な「ノイズ学習リセット」でのみ消去される
        proc.clearDenoiseLearn();
        if (proc.isDenoiseLearned())
            return fail ("Explicit clearDenoiseLearn did not clear profile!");

        std::printf ("[PASS] 5. Flat startup, dry presets, crush_on respect & shared noise profile audit\n");
    }

    // ------------------------------------------------------------------------
    // 6. 時間制限なし連続ライブAI学習 (requestLiveAutoSetup -> 10秒動作 -> ライブ追従 -> 確定)
    // ------------------------------------------------------------------------
    {
        VocalGzzioProcessor proc;
        proc.prepareToPlay (sr, blk);
        proc.resetToCleanNeutralState (false);
        proc.requestLiveAutoSetup (1);
        auto vocal = makeRealisticVocal (sr, 10.0, 240.0f, 0.35f, true);
        juce::AudioBuffer<float> buf (2, blk);
        juce::MidiBuffer midi;
        int previewCount = 0;
        for (size_t pos = 0; pos < vocal.size(); pos += (size_t) blk)
        {
            const int n = (int) std::min<size_t> ((size_t) blk, vocal.size() - pos);
            buf.setSize (2, n, false, false, true);
            for (int i = 0; i < n; ++i)
            {
                buf.setSample (0, i, vocal[pos + (size_t) i]);
                buf.setSample (1, i, vocal[pos + (size_t) i]);
            }
            proc.processBlock (buf, midi);
            if (proc.consumeLiveAutoPreviewReady())
            {
                ++previewCount;
                proc.applyAutoSetup (true);
            }
        }
        if (! proc.isLiveAutoSetup())
            return fail ("Live AI setup stopped rigidly at 8 seconds instead of continuing!");
        if (previewCount < 3)
            return fail ("Live AI setup did not emit periodic real-time preview updates!");
        proc.stopLiveAutoSetup();
        if (proc.getAutoSetupResult() != 100)
            return fail ("stopLiveAutoSetup did not signal final apply!");
        proc.applyAutoSetup (false);
        if (getParamReal (proc, "revon") > 0.5f || getParamReal (proc, "revmix") > 0.1f || getParamReal (proc, "argon_halo") > 0.1f)
            return fail ("Live AI AutoSetup forced reverb or stereo halo ON!");
        if (proc.getTailVibratoOn())
            return fail ("Live AI AutoSetup forced tailVibrato ON!");
        std::printf ("[PASS] 6. Continuous live AI singing calibration (10s, %d live previews, dry output)\n", previewCount);
    }

    // ------------------------------------------------------------------------
    // 7. コントローラーボタン割当カスタマイズ＋3種推奨プリセット＋XML永続保存監査
    // ------------------------------------------------------------------------
    {
        VocalGzzioProcessor proc;
        proc.applyGamepadPreset (1); // SYNCROOM合奏プリセット
        if (proc.getGamepadSlotAction (VocalGzzioProcessor::gpEast) != VocalGzzioProcessor::gpaSyncroomToggle)
            return fail ("Gamepad Preset 1 (SYNCROOM) did not map East to SYNCROOM toggle!");
        proc.setGamepadSlotAction (VocalGzzioProcessor::gpNorth, VocalGzzioProcessor::gpaPitchToggle);
        juce::MemoryBlock mbPad;
        proc.getStateInformation (mbPad);
        if (mbPad.getSize() == 0)
            return fail ("getStateInformation returned empty block!");

        VocalGzzioProcessor proc2;
        proc2.setStateInformation (mbPad.getData(), (int) mbPad.getSize());
        if (proc2.getGamepadSlotAction (VocalGzzioProcessor::gpNorth) != VocalGzzioProcessor::gpaPitchToggle
            || proc2.getGamepadSlotAction (VocalGzzioProcessor::gpEast) != VocalGzzioProcessor::gpaSyncroomToggle)
            return fail ("Gamepad custom mapping failed XML round-trip persistence!");

        // 推奨プリセット2（宅録・MIX）
        proc2.applyGamepadPreset (2);
        if (proc2.getGamepadSlotAction (VocalGzzioProcessor::gpWest) != VocalGzzioProcessor::gpaCompareDry)
            return fail ("Gamepad Preset 2 (Studio Mix) did not map West to Compare Dry!");
        std::printf ("[PASS] 7. Gamepad customizable button map, 3 presets & XML persistence audit\n");
    }

    // ------------------------------------------------------------------------
    // 8. UI名称・詳細画面I/O常設・軽量モードチューナー検証
    // ------------------------------------------------------------------------
    {
        tip::Language lang;
        lang.english = false;
        if (lang.dn_relearn_label() != juce::String::fromUTF8 ("AI学習"))
            return fail ("dn_relearn_label is not renamed to 'AI学習'!");

        VocalGzzioProcessor proc;
        proc.prepareToPlay (sr, blk);
        VocalGzzioContent content (proc);
        content.setSize (1580, 900);
        content.setOverview (false); // 詳細画面（既定EQタブ）へ切替
        content.resized();
        // 詳細画面EQタブで入出力ボタンが常設可視であること
        bool foundVisibleRoute = false;
        for (int i = 0; i < content.getNumChildComponents(); ++i)
        {
            if (auto* btn = dynamic_cast<juce::TextButton*> (content.getChildComponent (i)))
            {
                if (btn->getButtonText().contains (juce::String::fromUTF8 ("入出力")) && btn->isVisible())
                    foundVisibleRoute = true;
            }
        }
        if (! foundVisibleRoute)
            return fail ("Mono/Stereo I/O button ('入出力') is not visible on Detailed EQ view!");

        // 軽量モード切替してもクラッシュせず正常動作
        content.setLiteMode (true);
        content.setLiteMode (false);
        std::printf ("[PASS] 8. UI 'AI学習' label, Detailed I/O visibility & Lite-mode audit\n");
    }

    std::printf ("ALL v8.3.0 PRO-STEALTH / ZERO-DISTORTION / ADDITIVE / UI AUDITS PASSED!\n");
    return 0;
}
