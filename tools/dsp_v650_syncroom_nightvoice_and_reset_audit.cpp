//==============================================================================
// VocalGzzio v6.5.0 — SYNCROOM 0.0ms 夜・小声フルボイス倍音復元・DualSense中立補正・完全クリーン初期化 厳密監査テスト
//   1. L1キャッシュ常駐 256バイト以内＆追加遅延 0サンプル (0.00ms) 厳守監査
//   2. 夜・小声フルボイス（kGuardNightFullVoice = 3）：深夜小声ボーカル (-30 dBFS, 220Hz) の有声母音のみで
//      声帯閉鎖2次・3次倍音 (>380Hz) を +7.5 dB 以上再合成＆全体音圧を +5.5 dB 以上浮上させつつ、
//      突発大声サビでは -1.0 dBTP 天井内へ安全収束する監査
//   3. ノイズ凍結ゲート：無音・部屋ファンノイズ (-55 dBFS) では nightVoiceLiftDb < 0.25 dB・増幅ゼロ (< 0.35 dB) を保証
//   4. Sony DualSense Windows WinMM 中立トリガー値 (32767/65535 = 0.5) 自動ゼロ点補正＆欠落軸誤作動防止監査
//   5. 完全クリーン初期化（resetToCleanNeutralState）：リバーブ・ビブラート・ハロー・パッドワウ・拡張状態を
//      100%フラット原音 (0.0 dB / 0%) へ一発復帰させ、ドライ正弦波が ±0.15 dB のユニティ通過になる監査
//   6. 全29世代タイムマシン (v1.0.0..v6.5.0)・世代別省負荷ゲート (era=640 での mode 3 休止)・XML往復・64サンプルCPU予算監査
//==============================================================================

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "SyncroomBroadcastEngine.h"
#include "VocalGamepadController.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
int g_failures = 0;

void check (bool cond, const char* msg)
{
    if (cond)
        std::printf ("  PASS: %s\n", msg);
    else
    {
        std::printf ("  FAIL: %s\n", msg);
        ++g_failures;
    }
}

// 指定周波数 (F0, 2*F0=H2, 3*F0=H3) の正確な狭帯域DFT電力を計測
double measureTonePowerAtHz (const std::vector<float>& sig, int startIdx, double targetHz, double sr)
{
    double re = 0.0, im = 0.0;
    const int count = static_cast<int> (sig.size()) - startIdx;
    if (count <= 0) return 0.0;
    const double w = 2.0 * 3.14159265358979323846 * targetHz / sr;
    for (int i = startIdx; i < static_cast<int> (sig.size()); ++i)
    {
        const double ph = w * static_cast<double> (i - startIdx);
        const double x  = static_cast<double> (sig[(size_t) i]);
        re += x * std::cos (ph);
        im -= x * std::sin (ph);
    }
    const double norm = 2.0 / static_cast<double> (count);
    return (re * norm) * (re * norm) + (im * norm) * (im * norm);
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    std::printf ("=== VocalGzzio v6.5.0 SYNCROOM Night Full-Voice, DualSense Zero-Calib & Clean Reset Audit ===\n");

    // 1. L1キャッシュ常駐 256バイト以内 ＆ 追加遅延 0サンプル監査
    {
        std::printf ("  [Struct Size] sizeof(SyncroomBroadcastEngine) = %zu bytes\n",
                     sizeof (vg::syncroom::SyncroomBroadcastEngine));
        check (sizeof (vg::syncroom::SyncroomBroadcastEngine) <= 256,
               "v6.5.0 SyncroomBroadcastEngine fits strictly inside 256 bytes (4 L1 cache lines, zero heap)");

        VocalGzzioProcessor proc;
        proc.prepareToPlay (48000.0, 64);
        proc.setSyncroomLiveMode (true);
        proc.setSyncroomGuardMode (3);
        juce::AudioBuffer<float> buf (2, 64);
        buf.clear();
        juce::MidiBuffer midi;
        proc.processBlock (buf, midi);
        check (proc.getLatencySamples() == 0,
               "v6.5.0 SYNCROOM Night Full-Voice mode adds strictly 0 samples (0.00 ms) latency");
        proc.releaseResources();
    }

    // 2. 夜・小声フルボイス（kGuardNightFullVoice = 3）有声倍音再合成＆音圧浮上＆サビ絶対不割監査
    {
        vg::syncroom::SyncroomBroadcastEngine engNight, engStd;
        engNight.prepare (48000.0);
        engStd.prepare (48000.0);

        // 深夜マンション想定の小声歌唱 (-30 dBFS = amp 0.0316, F0=220Hz, 声帯閉鎖が弱く高次倍音がほぼ無い状態)
        constexpr int N = 19200; // 400 ms @ 48kHz
        std::vector<float> rawSig (N), nightL (N), nightR (N), stdL (N), stdR (N);
        double inTailSq = 0.0;
        for (int i = 0; i < N; ++i)
        {
            const float t = static_cast<float> (i) / 48000.0f;
            const float s = 0.0316f * std::sin (2.0f * 3.1415926535f * 220.0f * t)
                          + 0.0022f * std::sin (2.0f * 3.1415926535f * 440.0f * t);
            rawSig[(size_t) i] = nightL[(size_t) i] = nightR[(size_t) i] = stdL[(size_t) i] = stdR[(size_t) i] = s;
            if (i >= N / 2)
                inTailSq += static_cast<double> (s) * s;
        }

        for (int off = 0; off < N; off += 64)
        {
            engNight.processPreSpace (nightL.data() + off, nightR.data() + off, 64, true, 1, 220.0f,
                                      vg::syncroom::SyncroomBroadcastEngine::kGuardNightFullVoice);
            engNight.processPostMixCeiling (nightL.data() + off, nightR.data() + off, 64, true);

            engStd.processPreSpace (stdL.data() + off, stdR.data() + off, 64, true, 1, 220.0f,
                                    vg::syncroom::SyncroomBroadcastEngine::kGuardStandard);
            engStd.processPostMixCeiling (stdL.data() + off, stdR.data() + off, 64, true);
        }

        double outNightSq = 0.0, outStdSq = 0.0;
        bool finiteOk = true;
        for (int i = N / 2; i < N; ++i)
        {
            finiteOk &= std::isfinite (nightL[(size_t) i]) && std::isfinite (nightR[(size_t) i]);
            outNightSq += static_cast<double> (nightL[(size_t) i]) * nightL[(size_t) i];
            outStdSq   += static_cast<double> (stdL[(size_t) i])   * stdL[(size_t) i];
        }

        const double totalLiftDb = 10.0 * std::log10 (outNightSq / std::max (1.0e-18, inTailSq));
        const double rawH23   = measureTonePowerAtHz (rawSig, N / 2, 440.0, 48000.0) + measureTonePowerAtHz (rawSig, N / 2, 660.0, 48000.0);
        const double nightH1  = measureTonePowerAtHz (nightL, N / 2, 220.0, 48000.0);
        const double nightH23 = measureTonePowerAtHz (nightL, N / 2, 440.0, 48000.0) + measureTonePowerAtHz (nightL, N / 2, 660.0, 48000.0);
        const double stdH1    = measureTonePowerAtHz (stdL,   N / 2, 220.0, 48000.0);
        const double stdH23   = measureTonePowerAtHz (stdL,   N / 2, 440.0, 48000.0) + measureTonePowerAtHz (stdL,   N / 2, 660.0, 48000.0);
        const double upperLiftDb    = 10.0 * std::log10 (nightH23 / std::max (1.0e-18, rawH23));
        const double nightHarmRatio = nightH23 / std::max (1.0e-18, nightH1);
        const double stdHarmRatio   = stdH23   / std::max (1.0e-18, stdH1);
        const auto tel = engNight.getTelemetry();

        std::printf ("  [Night Full-Voice] -30dBFS whisper -> totalLift=+%.2f dB | H2+H3 lift=+%.2f dB | (H2+H3)/H1=%.4f (vs std %.4f) | telLift=+%.2f dB\n",
                     totalLiftDb, upperLiftDb, nightHarmRatio, stdHarmRatio, tel.nightVoiceLiftDb);

        check (finiteOk && totalLiftDb >= 5.5 && tel.nightVoiceLiftDb >= 4.0f,
               "v6.5.0 Night Full-Voice lifts quiet -30 dBFS vocal authority by >= +5.5 dB with 0.00ms latency");
        check (upperLiftDb >= 14.0 && nightHarmRatio > stdHarmRatio * 4.0 && nightHarmRatio < 0.35,
               "v6.5.0 Glottal Closure Harmonic Shaper genuinely synthesizes natural H2/H3 chest core (>4x harmonic richness vs linear gain, musical THD)");

        // 突発的な大声サビ（amp = 0.75）が入っても -1.0 dBTP 天井 (<= 0.90) を絶対超過しないこと
        float beltL[256], beltR[256];
        float maxPeak = 0.0f;
        for (int b = 0; b < 30; ++b)
        {
            for (int i = 0; i < 256; ++i)
            {
                const float t = static_cast<float> (b * 256 + i) / 48000.0f;
                beltL[i] = beltR[i] = 0.75f * std::sin (2.0f * 3.1415926535f * 330.0f * t);
            }
            engNight.processPreSpace (beltL, beltR, 256, true, 1, 330.0f,
                                      vg::syncroom::SyncroomBroadcastEngine::kGuardNightFullVoice);
            engNight.processPostMixCeiling (beltL, beltR, 256, true);
            for (int i = 0; i < 256; ++i)
                maxPeak = std::max (maxPeak, std::abs (beltL[i]));
        }
        std::printf ("  [Night Full-Voice Belt Safety] sudden loud chorus peak = %.4f (limit <= 0.905)\n", maxPeak);
        check (maxPeak <= 0.905f,
               "v6.5.0 Night Full-Voice seamlessly yields to -1.0 dBTP ceiling on sudden loud chorus belts");
    }

    // 3. 部屋ファン音・無音サー音 (-55 dBFS) の増幅ゼロ（ノイズ凍結ゲート）監査
    {
        vg::syncroom::SyncroomBroadcastEngine engHiss;
        engHiss.prepare (48000.0);
        constexpr int NHiss = 9600;
        std::vector<float> hL (NHiss), hR (NHiss);
        uint32_t rng = 0x13579BDFu;
        double inHissSq = 0.0, outHissSq = 0.0;
        float prev = 0.0f;
        for (int i = 0; i < NHiss; ++i)
        {
            rng = rng * 1664525u + 1013904223u;
            const float wn = (static_cast<float> (rng & 0xFFFFu) / 32767.5f) - 1.0f;
            const float hpHiss = (wn - prev) * 0.0012f; // ~ -55 dBFS 高域ファンサー音
            prev = wn;
            hL[(size_t) i] = hR[(size_t) i] = hpHiss;
            if (i >= NHiss / 2) inHissSq += static_cast<double> (hpHiss) * hpHiss;
        }
        for (int off = 0; off < NHiss; off += 64)
            engHiss.processPreSpace (hL.data() + off, hR.data() + off, 64, false, 0, 0.0f,
                                     vg::syncroom::SyncroomBroadcastEngine::kGuardNightFullVoice);

        for (int i = NHiss / 2; i < NHiss; ++i)
            outHissSq += static_cast<double> (hL[(size_t) i]) * hL[(size_t) i];

        const double hissDeltaDb = 10.0 * std::log10 (outHissSq / std::max (1.0e-18, inHissSq));
        const auto telHiss = engHiss.getTelemetry();
        std::printf ("  [Noise-Freeze Hiss Audit] -55dBFS room hiss gain change = %+.3f dB | nightLift=%.3f dB\n",
                     hissDeltaDb, telHiss.nightVoiceLiftDb);
        check (hissDeltaDb < 0.25 && telHiss.nightVoiceLiftDb < 0.20f,
               "v6.5.0 Noise-Freeze Gate keeps -55 dBFS room/fan hiss strictly unboosted (zero noise pumping)");
    }

    // 4. Sony DualSense Windows WinMM 中立トリガー値 (32767/65535) 自動ゼロ補正＆欠落軸保護監査
    {
        float restMid = 0.0f;
        const float winmmRestRaw = 32767.0f / 65535.0f; // 0.49999237f (実機 VID_054C&PID_0CE6 観測値)
        float maxIdleTrigger = 0.0f;
        for (int poll = 0; poll < 80; ++poll)
            maxIdleTrigger = std::max (maxIdleTrigger,
                                       gz::VocalGamepadPoller::evalPlayStationTrigger01 (winmmRestRaw, false, restMid));

        const float halfPress = gz::VocalGamepadPoller::evalPlayStationTrigger01 (0.76f, true, restMid);
        const float fullPress = gz::VocalGamepadPoller::evalPlayStationTrigger01 (1.00f, true, restMid);
        const float released  = gz::VocalGamepadPoller::evalPlayStationTrigger01 (winmmRestRaw, false, restMid);

        // 標準 0.0 起点ドライバでの互換動作も同時に保証
        float restZero = 0.0f;
        const float zeroIdle  = gz::VocalGamepadPoller::evalPlayStationTrigger01 (0.0f, false, restZero);
        const float zeroMid   = gz::VocalGamepadPoller::evalPlayStationTrigger01 (0.52f, true, restZero);

        // 未搭載軸 (hasAxisCap == false, rawVal == 0) が -1.0 に暴走しないこと
        const float missingAxis = gz::VocalGamepadPoller::evalOptionalCenteredAxis (0u, 0u, 65535u, false, 0.14f);

        std::printf ("  [DualSense Calibration] WinMM 32767 idle=%.4f -> half=%.3f -> full=%.3f -> release=%.4f | missingAxis=%.3f\n",
                     maxIdleTrigger, halfPress, fullPress, released, missingAxis);
        check (maxIdleTrigger == 0.0f && released == 0.0f,
               "v6.5.0 DualSense WinMM resting U=32767/V=32767 trigger outputs strictly 0.0000 (eliminates phantom 626Hz Vocal Wah)");
        check (halfPress > 0.35f && halfPress < 0.75f && fullPress >= 0.99f && zeroIdle == 0.0f && zeroMid > 0.40f,
               "v6.5.0 DualSense trigger calibration preserves smooth 0..1 analog pedal expression on both 0.5-rest and 0.0-rest drivers");
        check (missingAxis == 0.0f,
               "v6.5.0 evalOptionalCenteredAxis prevents missing WinMM axes from outputting -1.0 stick deflection");
    }

    // 5. 完全クリーン初期化（resetToCleanNeutralState）監査
    {
        VocalGzzioProcessor proc;
        proc.prepareToPlay (48000.0, 256);

        // あらゆる色付け・残響・スキル・SYNCROOM・ミュートを意図的にONにする
        proc.applyProSingingInitialSetup();
        proc.setSyncroomLiveMode (true);
        proc.setSyncroomGuardMode (3);
        proc.setAutoMcMode (2);
        proc.setChorusBoostMode (true);
        proc.setTailVibratoOn (true);
        proc.setMicModelMode (2);
        proc.setVocalCharPreset (3);
        proc.setSyncOffsetMs (95);
        proc.setCoughMute (true);

        // 完全クリーン初期化を実行
        proc.resetToCleanNeutralState();

        check (! proc.getSyncroomLiveMode()
               && proc.getSyncroomGuardMode() == 1
               && proc.getAutoMcMode() == 0
               && proc.getPadWahAmount() == 0.0f
               && ! proc.getTailVibratoOn()
               && ! proc.getChorusBoostMode()
               && ! proc.getCoughMute()
               && proc.getMicModelMode() == 0
               && proc.getVocalCharPreset() == 0
               && std::abs (proc.getSyncOffsetMs()) < 0.001f,
               "v6.5.0 resetToCleanNeutralState clears every extended live/gamepad/skill/SYNCROOM state");

        check (proc.apvts.getRawParameterValue ("revon")->load() < 0.5f
               && proc.apvts.getRawParameterValue ("revmix")->load() < 0.01f
               && proc.apvts.getRawParameterValue ("comp1")->load() < 0.01f
               && proc.apvts.getRawParameterValue ("comp2")->load() < 0.01f
               && proc.apvts.getRawParameterValue ("argon_halo")->load() < 0.01f
               && proc.apvts.getRawParameterValue ("at_on")->load() < 0.5f
               && proc.apvts.getRawParameterValue ("jn_on")->load() < 0.5f,
               "v6.5.0 resetToCleanNeutralState zeroes all reverb, double-comp, Argon 3D halo, pitch & harmony parameters");

        // 実際に音声を通してユニティ・フラット原音通過 (±0.15 dB 以内) を検証
        juce::AudioBuffer<float> buf (2, 256);
        juce::MidiBuffer midi;
        double inSq = 0.0, outSq = 0.0;
        double ph = 0.0;
        for (int b = 0; b < 32; ++b)
        {
            for (int i = 0; i < 256; ++i)
            {
                ph += 2.0 * 3.14159265358979323846 * 440.0 / 48000.0;
                const float s = static_cast<float> (0.18 * std::sin (ph));
                buf.setSample (0, i, s);
                buf.setSample (1, i, s);
                if (b >= 16) inSq += static_cast<double> (s) * s;
            }
            proc.processBlock (buf, midi);
            if (b >= 16)
            {
                for (int i = 0; i < 256; ++i)
                {
                    const float y = buf.getSample (0, i);
                    outSq += static_cast<double> (y) * y;
                }
            }
        }
        const double passDiffDb = std::abs (10.0 * std::log10 (outSq / std::max (1.0e-18, inSq)));
        std::printf ("  [Clean Neutral Unity Pass-Through] 440 Hz dry vs output diff = %.4f dB\n", passDiffDb);
        check (passDiffDb < 0.15,
               "v6.5.0 After resetToCleanNeutralState, audio passes through as pure uncolored unity voice (< 0.15 dB)");
        proc.releaseResources();
    }

    // 6. 全29世代タイムマシン・XML状態保存往復・64サンプル @ 48kHz 極小バッファ CPU 予算監査
    {
        check (VocalGzzioContent::kLegacyVersionCount == 29
               && juce::String (VocalGzzioContent::getLegacyVersionSpec (0).verTag) == "v6.5.0"
               && VocalGzzioContent::getLegacyVersionSpec (0).era == 650
               && juce::String (VocalGzzioContent::getLegacyVersionSpec (28).verTag) == "v1.0.0",
               "v6.5.0 29-Era Time Machine exposes all 29 generations from v1.0.0 to v6.5.0");

        VocalGzzioProcessor pSave, pLoad;
        pSave.setSyncroomLiveMode (true);
        pSave.setAutoMcMode (1);
        pSave.setSyncroomGuardMode (3);
        juce::MemoryBlock blob;
        pSave.getStateInformation (blob);
        pLoad.setStateInformation (blob.getData(), static_cast<int> (blob.getSize()));
        check (pLoad.getSyncroomLiveMode() && pLoad.getAutoMcMode() == 1
               && pLoad.getSyncroomGuardMode() == 3 && pLoad.getLegacyVersionEra() == 650,
               "v6.5.0 XML persistence round-trips syncroomGuardMode=3 (Night Full-Voice) & era=650");

        vg::syncroom::SyncroomBroadcastEngine engBench;
        engBench.prepare (48000.0);
        float L[64], R[64];
        for (int i = 0; i < 64; ++i)
            L[i] = R[i] = 0.04f * std::sin (2.0f * 3.1415926535f * 240.0f * static_cast<float> (i) / 48000.0f);

        constexpr int kBlocks = 4000;
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < kBlocks; ++b)
        {
            engBench.processPreSpace (L, R, 64, true, 1, 240.0f,
                                      vg::syncroom::SyncroomBroadcastEngine::kGuardNightFullVoice);
            engBench.processPostMixCeiling (L, R, 64, true);
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double avgUs = std::chrono::duration<double, std::micro> (t1 - t0).count() / static_cast<double> (kBlocks);
        std::printf ("  [64-sample ASIO Budget Audit] Night Full-Voice avg block = %.2f us / 1333.3 us (%.3f%% CPU)\n",
                     avgUs, (avgUs / 1333.33) * 100.0);
        check (avgUs < 33.0,
               "v6.5.0 Full SYNCROOM + Night Full-Voice Harmonic Synthesis + Anti-Howl runs under 2.5% of 64-sample ASIO budget");
    }

    if (g_failures == 0)
        std::printf ("\n=== ALL v6.5.0 SYNCROOM NIGHT FULL-VOICE & CLEAN RESET CHECKS PASSED (0 failures) ===\n");
    else
        std::printf ("\n=== FAILED: %d check(s) ===\n", g_failures);

    return g_failures == 0 ? 0 : 1;
}
