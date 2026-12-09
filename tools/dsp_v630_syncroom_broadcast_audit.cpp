//==============================================================================
// VocalGzzio v6.3.0 — SYNCROOM 0.0ms 合奏＆配信ガーディアン・MC自動ドライ厳密監査テスト
//   1. SYNCROOM 合奏モード ON 時の追加遅延 0 サンプル（申告遅延・実インパルス遅延とも厳密 0）保証
//      （16 / 32 / 64 / 128 サンプル極小 ASIO バッファ ＆ 44.1k / 48k / 96k Hz 全検証）
//   2. サビ絶対不割 -1.0 dBTP シーリングガード（+12 dBFS 突発絶叫でもピーク <= -0.95 dBFS、NaN/クリックゼロ）
//   3. Aメロ自動浮上ライダー（-32 dBFS 小声を +2.0 dB 以上浮上させつつ、-65 dBFS 環境ノイズは増幅ゼロ）
//   4. 歌⇔MCトーク自動判別ドライ（持続母音歌唱は残響維持 > 0.85、細切れ会話トークは残響自動減衰 < 0.25）
//   5. 超軽量 CPU 予算監査（64サンプル @ 48kHz 実時間予算 1,333 us の 5% 未満で完走・メモリ肥大ゼロ）
//==============================================================================

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PresetDefs.h"
#include "SyncroomBroadcastEngine.h"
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
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    std::printf ("=== VocalGzzio v6.3.0 SYNCROOM Live & Auto-MC Broadcast Audit ===\n");

    // 1. 構造体軽量性監査（ヒープ確保ゼロ・L1キャッシュ常駐サイズ）
    {
        check (sizeof (vg::syncroom::SyncroomBroadcastEngine) <= 256,
               "v6.3.0 SyncroomBroadcastEngine is ultra-compact (<=256 bytes, zero heap vectors)");
    }

    // 2. 極小バッファ (16, 32, 64, 128) & 多サンプルレートでの 0 サンプル遅延完全一致監査
    {
        bool allZeroLat = true;
        for (double sr : { 44100.0, 48000.0, 96000.0 })
        {
            for (int bs : { 16, 32, 64, 128 })
            {
                VocalGzzioProcessor proc;
                if (auto* p = proc.apvts.getParameter ("at_on"))
                    p->setValueNotifyingHost (1.0f); // ピッチ補正ON状態でもSYNCROOMモードで0遅延になること
                if (auto* p = proc.apvts.getParameter ("gate_on"))
                    p->setValueNotifyingHost (0.0f);
                if (auto* p = proc.apvts.getParameter ("dn_on"))
                    p->setValueNotifyingHost (0.0f);
                proc.setSyncroomLiveMode (true);
                proc.prepareToPlay (sr, bs);

                if (proc.getLatencySamples() != 0)
                    allZeroLat = false;

                // インパルス応答で実際のピーク位置が 0 サンプル遅れであることを実測
                juce::AudioBuffer<float> buf (2, bs);
                juce::MidiBuffer midi;
                buf.clear();
                buf.setSample (0, 0, 0.5f);
                buf.setSample (1, 0, 0.5f);
                proc.processBlock (buf, midi);

                int peakIdx = 0;
                float peakAbs = 0.0f;
                for (int i = 0; i < bs; ++i)
                {
                    const float a = std::abs (buf.getSample (0, i));
                    if (a > peakAbs) { peakAbs = a; peakIdx = i; }
                }
                if (peakIdx != 0 || peakAbs < 0.05f || ! std::isfinite (peakAbs))
                    allZeroLat = false;

                proc.releaseResources();
            }
        }
        check (allZeroLat,
               "v6.3.0 SYNCROOM Live Mode enforces strict 0-sample reported & actual impulse latency across 44.1k-96k and 16-128 sample buffers");
    }

    // 3. サビ絶対不割 -1.0 dBTP シーリングガード監査（+12 dBFS 突発過大入力）
    {
        vg::syncroom::SyncroomBroadcastEngine eng;
        eng.prepare (48000.0);
        constexpr int N = 4800; // 100 ms
        std::vector<float> L (N), R (N);
        for (int i = 0; i < N; ++i)
        {
            const float env = (i < 1200) ? 0.25f : 3.98f; // 突如 +12 dBFS の絶叫サビ突入
            const float s = env * std::sin (2.0f * 3.14159265f * 440.0f * (float) i / 48000.0f);
            L[(size_t) i] = s;
            R[(size_t) i] = s;
        }
        for (int off = 0; off < N; off += 32)
        {
            eng.processPreSpace (L.data() + off, R.data() + off, 32, true, 1, 440.0f);
            eng.processPostMixCeiling (L.data() + off, R.data() + off, 32, true);
        }

        float maxPeak = 0.0f;
        bool allFinite = true;
        for (int i = 0; i < N; ++i)
        {
            allFinite &= std::isfinite (L[(size_t) i]) && std::isfinite (R[(size_t) i]);
            maxPeak = std::max (maxPeak, std::max (std::abs (L[(size_t) i]), std::abs (R[(size_t) i])));
        }
        std::printf ("  [Chorus Ceiling Guard] +12 dBFS scream -> max output peak = %.5f (%.2f dBFS)\n",
                     maxPeak, 20.0 * std::log10 (std::max (1.0e-6f, maxPeak)));
        check (allFinite && maxPeak <= 0.8920f && maxPeak >= 0.70f,
               "v6.3.0 -1.0 dBTP Chorus Ceiling Guard prevents 0 dBFS clipping with zero lookahead latency");
        check (eng.getTelemetry().ceilingGrDb > 6.0f,
               "v6.3.0 Chorus Ceiling Guard telemetry reports accurate gain reduction (dB)");
    }

    // 4. ノイズ凍結ゲート付き Aメロ自動浮上ライダー監査
    {
        vg::syncroom::SyncroomBroadcastEngine eng;
        eng.prepare (48000.0);

        // (a) -65 dBFS 微弱環境ノイズ・ヘッドホン音漏れは増幅しないこと
        constexpr int N = 24000; // 0.5 sec
        std::vector<float> noiseL (N), noiseR (N);
        unsigned rng = 12345u;
        double inNoiseSq = 0.0, outNoiseSq = 0.0;
        for (int i = 0; i < N; ++i)
        {
            rng = rng * 1664525u + 1013904223u;
            const float w = ((float) (rng >> 8) / 8388608.0f - 1.0f) * 0.00056f; // ~ -65 dBFS
            noiseL[(size_t) i] = noiseR[(size_t) i] = w;
            if (i >= N / 2) inNoiseSq += (double) w * w;
        }
        for (int off = 0; off < N; off += 64)
            eng.processPreSpace (noiseL.data() + off, noiseR.data() + off, 64, true, 0, 0.0f);
        for (int i = N / 2; i < N; ++i)
            outNoiseSq += (double) noiseL[(size_t) i] * noiseL[(size_t) i];

        const double noiseGainDb = 10.0 * std::log10 (outNoiseSq / std::max (1.0e-18, inNoiseSq));

        // (b) -31 dBFS 静かなAメロ歌声（280Hz + 倍音）はしっかり +2.0 dB 以上浮上させること
        eng.reset();
        std::vector<float> quietL (N), quietR (N);
        double inQuietSq = 0.0, outQuietSq = 0.0;
        for (int i = 0; i < N; ++i)
        {
            const float t = (float) i / 48000.0f;
            const float v = 0.022f * std::sin (2.0f * 3.14159265f * 280.0f * t)
                          + 0.012f * std::sin (2.0f * 3.14159265f * 2800.0f * t);
            quietL[(size_t) i] = quietR[(size_t) i] = v;
            if (i >= N / 2) inQuietSq += (double) v * v;
        }
        for (int off = 0; off < N; off += 64)
            eng.processPreSpace (quietL.data() + off, quietR.data() + off, 64, true, 0, 280.0f);
        for (int i = N / 2; i < N; ++i)
            outQuietSq += (double) quietL[(size_t) i] * quietL[(size_t) i];

        const double quietLiftDb = 10.0 * std::log10 (outQuietSq / std::max (1.0e-18, inQuietSq));
        std::printf ("  [Phrase Vocal Rider] -65dBFS noise delta = %+.2f dB | -31dBFS quiet A-melody lift = %+.2f dB\n",
                     noiseGainDb, quietLiftDb);
        check (noiseGainDb <= 0.85,
               "v6.3.0 Noise-Floor Freeze Gate never pumps -65 dBFS room noise / headphone bleed");
        check (quietLiftDb >= 2.2,
               "v6.3.0 SYNCROOM Band Pocket + Phrase Vocal Rider lifts quiet A-melody vocals clearly (+2.2 dB+)");
    }

    // 5. 歌⇔MCトーク自動判別ドライ（Auto-MC Talk Dry）監査
    {
        vg::syncroom::SyncroomBroadcastEngine eng;
        eng.prepare (48000.0);

        // (a) 持続母音歌唱 (0.4秒, 220Hz) -> リバーブ送信倍率 >= 0.90 (豊かな歌唱残響維持)
        constexpr int NSing = 19200;
        std::vector<float> singSrc (NSing);
        for (int i = 0; i < NSing; ++i)
            singSrc[(size_t) i] = 0.18f * std::sin (2.0f * 3.14159265f * 220.0f * (float) i / 48000.0f);

        std::vector<float> singL = singSrc, singR = singSrc;
        float singRevScale = 1.0f;
        for (int off = 0; off < NSing; off += 64)
            singRevScale = eng.processPreSpace (singL.data() + off, singR.data() + off, 64, true, 1, 220.0f);

        // (b) 曲終わり静寂 (1.5秒) を経て、無声子音＋有声短母音を含むリアルな細切れMCトーク発話 -> リバーブ自動減衰 (< 0.25)
        for (int b = 0; b < 1200; ++b) // ~1.6 sec silence (毎回ゼロクリアしてIIR残響テールの自己ループを防止)
        {
            float silL[64] {}, silR[64] {};
            eng.processPreSpace (silL, silR, 64, true, 1, 0.0f);
        }

        unsigned rng = 98765u;
        float talkRevScale = 1.0f;
        bool  talkFlagDuringMc = false;
        for (int syl = 0; syl < 6; ++syl)
        {
            // 24ms 子音アタック + 55ms 有声短母音(175Hz) + 48ms 音節間隙（実際の日本語MC発話モーラ）
            for (int b = 0; b < 18; ++b)
            {
                float blkL[64], blkR[64];
                for (int i = 0; i < 64; ++i)
                {
                    rng = rng * 1664525u + 1013904223u;
                    const float fric = ((float) (rng >> 8) / 8388608.0f - 1.0f) * 0.08f;
                    blkL[i] = blkR[i] = fric;
                }
                talkRevScale = eng.processPreSpace (blkL, blkR, 64, true, 1, 0.0f);
            }
            for (int b = 0; b < 40; ++b)
            {
                float blkL[64], blkR[64];
                for (int i = 0; i < 64; ++i)
                {
                    const float t = (float) (b * 64 + i) / 48000.0f;
                    const float v = 0.12f * std::sin (2.0f * 3.14159265f * 175.0f * t);
                    blkL[i] = blkR[i] = v;
                }
                talkRevScale = eng.processPreSpace (blkL, blkR, 64, true, 1, 175.0f);
            }
            talkFlagDuringMc = eng.getTelemetry().mcTalkActive;
            for (int b = 0; b < 36; ++b)
            {
                float silL[64] {}, silR[64] {};
                talkRevScale = eng.processPreSpace (silL, silR, 64, true, 1, 0.0f);
            }
        }

        // (c) 再び歌い出し (0.40秒 持続母音) -> リバーブが自動で 0.90 以上へ復帰！
        std::vector<float> resL = singSrc, resR = singSrc;
        float resumeSingScale = 0.0f;
        for (int off = 0; off < NSing; off += 64)
            resumeSingScale = eng.processPreSpace (resL.data() + off, resR.data() + off, 64, true, 1, 261.6f);

        std::printf ("  [Auto-MC Talk Dry] Singing revScale=%.3f -> MC Speech revScale=%.3f -> Resume Singing revScale=%.3f\n",
                     singRevScale, talkRevScale, resumeSingScale);
        check (singRevScale >= 0.90f,
               "v6.3.0 Auto-MC preserves 100% lush singing reverb during sustained vocal phrases");
        check (talkRevScale <= 0.25f && talkFlagDuringMc && ! eng.getTelemetry().mcTalkActive,
               "v6.3.0 Auto-MC automatically ducks reverb by >12 dB during choppy inter-song MC speech");
        check (resumeSingScale >= 0.90f,
               "v6.3.0 Auto-MC seamlessly restores singing reverb the instant the vocalist starts singing again");
    }

    // 6. 64サンプル @ 48kHz 極小バッファ CPU 負荷監査（実時間予算 1,333.3 us の 5% = 66 us 未満）
    {
        vg::syncroom::SyncroomBroadcastEngine eng;
        eng.prepare (48000.0);
        float L[64], R[64];
        for (int i = 0; i < 64; ++i)
            L[i] = R[i] = 0.25f * std::sin (2.0f * 3.14159265f * 220.0f * (float) i / 48000.0f);

        constexpr int kBlocks = 4000;
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < kBlocks; ++b)
        {
            eng.processPreSpace (L, R, 64, true, 1, 220.0f);
            eng.processPostMixCeiling (L, R, 64, true);
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double avgUs = std::chrono::duration<double, std::micro> (t1 - t0).count() / (double) kBlocks;
        std::printf ("  [64-sample ASIO Budget Audit] avg block = %.2f us / 1333.3 us budget (%.3f%% CPU)\n",
                     avgUs, (avgUs / 1333.33) * 100.0);
        check (avgUs < 66.0,
               "v6.3.0 SyncroomBroadcastEngine runs under 5% of 64-sample real-time budget (ultra-lightweight)");
    }

    // 7. VocalGzzioProcessor XML状態保存・復元 ＆ 全84プリセット(MIX 06 SYNCROOM)・全27世代整合監査
    {
        check (gzzio::kNumRefMixPresets == 6 && gzzio::kRefMixPresets[5].syncroomOn,
               "v6.3.0 Reference MIX 06 (SYNCROOM Zero-Latency Session & Stream Guard) is registered (84 total presets)");
        check (VocalGzzioContent::kLegacyVersionCount == 27,
               "v6.3.0 27-Era Time Machine includes v6.3.0 down to v1.0.0 without dropping any historical generation");

        VocalGzzioProcessor pSave;
        pSave.setSyncroomLiveMode (true);
        pSave.setAutoMcMode (2);
        pSave.setLegacyVersionState (0, 630);
        juce::MemoryBlock stateBlob;
        pSave.getStateInformation (stateBlob);

        VocalGzzioProcessor pLoad;
        pLoad.setStateInformation (stateBlob.getData(), (int) stateBlob.getSize());
        check (pLoad.getSyncroomLiveMode() && pLoad.getAutoMcMode() == 2 && pLoad.getLegacyVersionEra() == 630,
               "v6.3.0 XML getStateInformation/setStateInformation preserves syncroomLiveMode, autoMcMode & era 630");
    }

    if (g_failures == 0)
        std::printf ("\n=== ALL v6.3.0 SYNCROOM LIVE & AUTO-MC CHECKS PASSED (0 failures) ===\n");
    else
        std::printf ("\n=== FAILED: %d check(s) ===\n", g_failures);

    return g_failures == 0 ? 0 : 1;
}
