#include "TestPaths.h"
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "PresetDefs.h"
#include <cmath>
#include <cstdio>
#include <chrono>
#include <vector>
#include <algorithm>
#include <numeric>

// =============================================================================
//  dsp_v690_startup_consistency_and_silky_denoise_audit.cpp
//  実機フル歌唱チェーン（applyProSingingInitialSetup() ON）における2大実機課題の定量監査：
//   [1] 起動条件無依存の一貫性監査（静寂起動 vs 空調騒音部屋起動 vs 発声しながら起動 で音質差 < 0.35 dB）
//   [2] 起動直後コールドスタート劣化ゼロ監査（起動後0.15〜0.95秒の第1声 vs 6秒後の定常声で差 < 0.35 dB）
//   [3] フルチェーン下の定常ノイズ無変調監査（denoise=55% で高域チャタリング「シャフシャフ」誤開放ゼロ ＆ 残留ヒス再増幅遮断）
//   [4] フルチェーン下の「さ行子音＋母音＋息継ぎ隙間」無変調シルク純化 ＆ さ行子音無傷保護監査
//   [5] 未学習デノイザの 0.15秒ファスト・フロア・ロック ＆ ウォームヒント状態復元（t=0.00秒即応）監査
//   [6] 全33世代タイムマシン（v1.0.0..v6.9.0・3×11完全対称）・特別版BNモード・かんたん/老眼/色弱CUD継承監査
// =============================================================================

namespace
{
int gFailures = 0;

void check (bool cond, const char* msg)
{
    if (! cond)
    {
        std::fprintf (stderr, "FAIL: %s\n", msg);
        ++gFailures;
    }
    else
    {
        std::printf ("PASS: %s\n", msg);
    }
}

void setParam (VocalGzzioProcessor& p, const char* id, float val)
{
    if (auto* prm = p.apvts.getParameter (id))
        prm->setValueNotifyingHost (p.apvts.getParameterRange (id).convertTo0to1 (val));
}

// 1次HP×3段で 3.5 kHz 以上の高域シャフシャフ帯域を取り出す測定フィルタ
struct HighBandProbe
{
    float z1 = 0.0f, z2 = 0.0f, z3 = 0.0f;
    float a  = 0.62f;

    void prepare (double sr) noexcept
    {
        a = std::exp (-2.0f * 3.14159265358979f * 3500.0f / static_cast<float> (sr));
        z1 = z2 = z3 = 0.0f;
    }

    float tick (float x) noexcept
    {
        z1 = a * (z1 + x);  const float y1 = x  - z1;
        z2 = a * (z2 + y1); const float y2 = y1 - z2;
        z3 = a * (z3 + y2); return y2 - z3;
    }
};

// 1次LP×3段で 220 Hz 以下の低域太さ・近接効果帯域を取り出す測定フィルタ
struct LowBandProbe
{
    float z1 = 0.0f, z2 = 0.0f, z3 = 0.0f;
    float c  = 0.03f;

    void prepare (double sr) noexcept
    {
        c = 1.0f - std::exp (-2.0f * 3.14159265358979f * 220.0f / static_cast<float> (sr));
        z1 = z2 = z3 = 0.0f;
    }

    float tick (float x) noexcept
    {
        z1 += c * (x  - z1);
        z2 += c * (z1 - z2);
        z3 += c * (z2 - z3);
        return z3;
    }
};

// 空調低域＋プリアンプヒスを含むリアルな宅録部屋ノイズ生成器
struct RealisticRoomNoise
{
    std::uint32_t rng = 0x69012345u;
    float brown = 0.0f;
    float hissZ = 0.0f;

    float next (float levelDb, float lowBias = 1.0f) noexcept
    {
        rng = rng * 1664525u + 1013904223u;
        const float w = (static_cast<float> (rng >> 8) / 8388608.0f) - 1.0f;
        brown += 0.025f * (w - brown);
        const float hiss = w - 0.55f * hissZ;
        hissZ = w;
        const float raw = (brown * 3.2f * lowBias + hiss * 0.42f);
        return raw * juce::Decibels::decibelsToGain (levelDb);
    }
};

// ビブラート・自然シマー付きの倍音歌声合成器
struct RealisticSingingVoice
{
    double phase = 0.0;
    double vibPh = 0.0;

    float nextVowel (double f0Base, double sr, float amp = 0.14f) noexcept
    {
        vibPh += 2.0 * 3.14159265358979323846 * 5.4 / sr;
        const double f0 = f0Base * (1.0 + 0.008 * std::sin (vibPh));
        double sum = 0.0;
        for (int h = 1; h <= 16; ++h)
        {
            const double fh = f0 * static_cast<double> (h);
            if (fh >= sr * 0.44) break;
            // 母音フォルマント包絡 (F1 ~ 550Hz, F2 ~ 1800Hz, SF ~ 2950Hz)
            const double d1 = (fh - 550.0) / 320.0;
            const double d2 = (fh - 1800.0) / 520.0;
            const double d3 = (fh - 2950.0) / 600.0;
            const double form = 1.0 + 0.9 * std::exp (-0.5 * d1 * d1)
                                    + 0.55 * std::exp (-0.5 * d2 * d2)
                                    + 0.40 * std::exp (-0.5 * d3 * d3);
            sum += (form / std::pow (static_cast<double> (h), 1.12)) * std::sin (phase * static_cast<double> (h));
        }
        phase += 2.0 * 3.14159265358979323846 * f0 / sr;
        if (phase > 6.28318530717958647692 * 512.0)
            phase -= 6.28318530717958647692 * 512.0;
        const float shimmer = 1.0f + 0.03f * static_cast<float> (std::cos (vibPh * 1.3));
        return amp * shimmer * static_cast<float> (sum * 0.42);
    }
};

struct SpectralMetrics
{
    double fullRmsDb = -120.0;
    double lowRmsDb  = -120.0;
    double highRmsDb = -120.0;
};

SpectralMetrics measurePhrase (const std::vector<float>& samples, double sr)
{
    LowBandProbe lp;  lp.prepare (sr);
    HighBandProbe hp; hp.prepare (sr);
    double sumFull = 0.0, sumLow = 0.0, sumHigh = 0.0;
    const int skip = std::min (static_cast<int> (samples.size()) / 5, static_cast<int> (0.04 * sr));
    int count = 0;
    for (int i = 0; i < static_cast<int> (samples.size()); ++i)
    {
        const float x  = samples[static_cast<size_t> (i)];
        const float lo = lp.tick (x);
        const float hi = hp.tick (x);
        if (i >= skip)
        {
            sumFull += static_cast<double> (x)  * static_cast<double> (x);
            sumLow  += static_cast<double> (lo) * static_cast<double> (lo);
            sumHigh += static_cast<double> (hi) * static_cast<double> (hi);
            ++count;
        }
    }
    const double denom = static_cast<double> (std::max (1, count));
    SpectralMetrics m;
    m.fullRmsDb = 10.0 * std::log10 (sumFull / denom + 1.0e-18);
    m.lowRmsDb  = 10.0 * std::log10 (sumLow  / denom + 1.0e-18);
    m.highRmsDb = 10.0 * std::log10 (sumHigh / denom + 1.0e-18);
    return m;
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI guiInit;
    auto autosave = gz::dataDirectory().getChildFile ("autosave.xml");
    autosave.deleteFile();

    std::printf ("=== VocalGzzio v6.9.0 Startup Zero-Drift Consistency & Silky Anti-Shafu Denoise Audit ===\n");

    constexpr double kSr  = 48000.0;
    constexpr int    kBlk = 128;

    // =========================================================================
    // [1] 起動条件無依存の一貫性監査（静寂起動 vs 空調騒音部屋起動 vs 発声中起動）
    //     実機初期フルチェーン（applyProSingingInitialSetup() + denoise=45%、リバーブテール影響分離のためrevmix=0）
    // =========================================================================
    {
        auto runLaunchScenario = [&] (int scenario) -> SpectralMetrics
        {
            VocalGzzioProcessor proc;
            proc.applyProSingingInitialSetup();
            setParam (proc, "denoise", 45.0f);
            setParam (proc, "dn_on",   1.0f);
            setParam (proc, "revmix",  0.0f);
            setParam (proc, "revon",   0.0f);
            proc.prepareToPlay (kSr, kBlk);

            juce::AudioBuffer<float> buf (2, kBlk);
            juce::MidiBuffer midi;
            RealisticRoomNoise room;
            RealisticSingingVoice preSinger, testSinger;

            // 前半 3.6 秒の起動直後挙動（同一の宅録部屋 -50dBFS 環境下で起動時の行動が異なる3ケース）：
            //  (0) 静かに待機して起動 / (1) 空調強風(-46dBFS低域偏重)が吹く状態で待機起動 / (2) t=0.0sから発声・歌いながら起動
            const int preBlocks = static_cast<int> ((3.6 * kSr) / kBlk);
            for (int b = 0; b < preBlocks; ++b)
            {
                const double tSec = static_cast<double> (b * kBlk) / kSr;
                for (int n = 0; n < kBlk; ++n)
                {
                    float s = 0.0f;
                    if (scenario == 0)
                        s = room.next (-50.0f, 1.0f);
                    else if (scenario == 1)
                        s = room.next (-50.0f, 2.8f); // 空調の低域が2.8倍強い部屋ノイズ（旧版proxEvener/beltSlowDbが誤学習していた条件！）
                    else
                        s = room.next (-50.0f, 1.0f) + ((tSec < 3.05) ? preSinger.nextVowel (220.0, kSr, 0.14f) : 0.0f);
                    buf.setSample (0, n, s);
                    buf.setSample (1, n, s);
                }
                proc.processBlock (buf, midi);
            }

            // 後半 1.2 秒：3条件とも完全に同一の歌声フレーズを入力して音質の一致度を測定
            const int evalBlocks = static_cast<int> ((1.2 * kSr) / kBlk);
            std::vector<float> recorded;
            recorded.reserve (static_cast<size_t> (evalBlocks * kBlk));
            RealisticRoomNoise evalRoom;
            for (int b = 0; b < evalBlocks; ++b)
            {
                for (int n = 0; n < kBlk; ++n)
                {
                    const float s = evalRoom.next (-54.0f, 1.0f) + testSinger.nextVowel (220.0, kSr, 0.14f);
                    buf.setSample (0, n, s);
                    buf.setSample (1, n, s);
                }
                proc.processBlock (buf, midi);
                const float* outL = buf.getReadPointer (0);
                for (int n = 0; n < kBlk; ++n)
                    recorded.push_back (outL[n]);
            }
            proc.releaseResources();
            return measurePhrase (recorded, kSr);
        };

        const auto mSilent = runLaunchScenario (0);
        const auto mNoisy  = runLaunchScenario (1);
        const auto mSinging= runLaunchScenario (2);

        const double maxFullDiff = std::max ({ std::abs (mSilent.fullRmsDb - mNoisy.fullRmsDb),
                                               std::abs (mSilent.fullRmsDb - mSinging.fullRmsDb),
                                               std::abs (mNoisy.fullRmsDb  - mSinging.fullRmsDb) });
        const double maxLowDiff  = std::max ({ std::abs (mSilent.lowRmsDb  - mNoisy.lowRmsDb),
                                               std::abs (mSilent.lowRmsDb  - mSinging.lowRmsDb),
                                               std::abs (mNoisy.lowRmsDb   - mSinging.lowRmsDb) });
        const double maxHighDiff = std::max ({ std::abs (mSilent.highRmsDb - mNoisy.highRmsDb),
                                               std::abs (mSilent.highRmsDb - mSinging.highRmsDb),
                                               std::abs (mNoisy.highRmsDb  - mSinging.highRmsDb) });

        std::printf ("  [Launch Consistency] FullDiff=%.3f dB | LowDiff=%.3f dB | HighDiff=%.3f dB\n",
                     maxFullDiff, maxLowDiff, maxHighDiff);
        check (maxFullDiff < 0.35 && maxLowDiff < 0.45 && maxHighDiff < 0.45,
               "v6.9.0 Launch-to-launch vocal quality is rock-solid consistent across silent, HVAC-noisy, and mid-singing startups");
    }

    // =========================================================================
    // [2] 起動直後コールドスタート劣化ゼロ監査（t=0.15..0.95s 第1声 vs t=6.15..6.95s 定常声）
    // =========================================================================
    {
        VocalGzzioProcessor proc;
        proc.applyProSingingInitialSetup();
        setParam (proc, "denoise", 45.0f);
        setParam (proc, "dn_on",   1.0f);
        setParam (proc, "revmix",  0.0f);
        setParam (proc, "revon",   0.0f);
        proc.prepareToPlay (kSr, kBlk);

        juce::AudioBuffer<float> buf (2, kBlk);
        juce::MidiBuffer midi;
        RealisticRoomNoise room;
        RealisticSingingVoice voiceFirst, voiceSteady, voiceMid;

        std::vector<float> firstSecOut, steadySecOut;
        const int totalBlocks = static_cast<int> ((7.1 * kSr) / kBlk);
        for (int b = 0; b < totalBlocks; ++b)
        {
            const double t0 = static_cast<double> (b * kBlk) / kSr;
            const bool inFirstPhrase  = (t0 >= 0.15 && t0 < 0.95);
            const bool inMidPhrases   = (t0 >= 1.40 && t0 < 5.70 && std::fmod (t0, 1.1) < 0.75);
            const bool inSteadyPhrase = (t0 >= 6.15 && t0 < 6.95);

            for (int n = 0; n < kBlk; ++n)
            {
                float s = room.next (-50.0f, 1.3f);
                if (inFirstPhrase)       s += voiceFirst.nextVowel  (220.0, kSr, 0.14f);
                else if (inMidPhrases)   s += voiceMid.nextVowel    (220.0, kSr, 0.14f);
                else if (inSteadyPhrase) s += voiceSteady.nextVowel (220.0, kSr, 0.14f);
                buf.setSample (0, n, s);
                buf.setSample (1, n, s);
            }
            proc.processBlock (buf, midi);

            const float* outL = buf.getReadPointer (0);
            if (inFirstPhrase)
                for (int n = 0; n < kBlk; ++n) firstSecOut.push_back (outL[n]);
            else if (inSteadyPhrase)
                for (int n = 0; n < kBlk; ++n) steadySecOut.push_back (outL[n]);
        }

        const auto mFirst  = measurePhrase (firstSecOut,  kSr);
        const auto mSteady = measurePhrase (steadySecOut, kSr);
        const double coldFullDiff = std::abs (mFirst.fullRmsDb - mSteady.fullRmsDb);
        const double coldLowDiff  = std::abs (mFirst.lowRmsDb  - mSteady.lowRmsDb);
        const double coldHighDiff = std::abs (mFirst.highRmsDb - mSteady.highRmsDb);

        std::printf ("  [Cold-Start t=0.15s vs t=6.15s] FullDiff=%.3f dB | LowDiff=%.3f dB | HighDiff=%.3f dB\n",
                     coldFullDiff, coldLowDiff, coldHighDiff);
        check (coldFullDiff < 0.40 && coldLowDiff < 0.50 && coldHighDiff < 0.50,
               "v6.9.0 First vocal phrase immediately after startup matches steady-state t=6s quality with zero cold-start muffling or gain surge");
        proc.releaseResources();
    }

    // =========================================================================
    // [3] フル歌唱チェーン下の定常ノイズ無変調監査（「シャフシャフ」ランダム誤開放ゼロ ＆ しっかり減衰）
    // =========================================================================
    {
        VocalGzzioProcessor procOn, procOff;
        procOn.applyProSingingInitialSetup();
        procOff.applyProSingingInitialSetup();
        setParam (procOn,  "gate_on", 0.0f);
        setParam (procOff, "gate_on", 0.0f);
        setParam (procOn,  "dn_on",   1.0f);
        setParam (procOn,  "denoise", 60.0f);
        setParam (procOff, "dn_on",   0.0f);
        setParam (procOff, "denoise", 0.0f);
        procOn.prepareToPlay  (kSr, kBlk);
        procOff.prepareToPlay (kSr, kBlk);

        juce::AudioBuffer<float> bufOn (2, kBlk), bufOff (2, kBlk);
        juce::MidiBuffer midi;
        RealisticRoomNoise room;
        HighBandProbe hpOn, hpOff;
        hpOn.prepare (kSr);
        hpOff.prepare (kSr);

        const int totalBlocks = static_cast<int> ((3.5 * kSr) / kBlk);
        const int frameSamples = static_cast<int> (0.020 * kSr); // 20ms 短時間フレーム
        double frameAccOn = 0.0;
        int    frameCnt   = 0;
        std::vector<double> hfFramesDb;
        double sumHiOn = 0.0, sumHiOff = 0.0;

        for (int b = 0; b < totalBlocks; ++b)
        {
            const double tSec = static_cast<double> (b * kBlk) / kSr;
            for (int n = 0; n < kBlk; ++n)
            {
                const float s = room.next (-45.0f, 0.8f); // 高域サー音を含む -45 dBFS ノイズ
                bufOn.setSample  (0, n, s); bufOn.setSample  (1, n, s);
                bufOff.setSample (0, n, s); bufOff.setSample (1, n, s);
            }
            procOn.processBlock  (bufOn,  midi);
            procOff.processBlock (bufOff, midi);

            for (int n = 0; n < kBlk; ++n)
            {
                const float hOn  = hpOn.tick  (bufOn.getSample  (0, n));
                const float hOff = hpOff.tick (bufOff.getSample (0, n));
                if (tSec >= 0.45) // 0.13秒ファストシード完了後の定常区間
                {
                    const double eOn  = static_cast<double> (hOn)  * static_cast<double> (hOn);
                    const double eOff = static_cast<double> (hOff) * static_cast<double> (hOff);
                    sumHiOn  += eOn;
                    sumHiOff += eOff;
                    frameAccOn += eOn;
                    if (++frameCnt >= frameSamples)
                    {
                        hfFramesDb.push_back (10.0 * std::log10 (frameAccOn / static_cast<double> (frameCnt) + 1.0e-18));
                        frameAccOn = 0.0;
                        frameCnt   = 0;
                    }
                }
            }
        }

        const double netHiSuppressDb = 10.0 * std::log10 ((sumHiOn + 1.0e-18) / (sumHiOff + 1.0e-18));
        double meanDb = 0.0;
        for (double v : hfFramesDb) meanDb += v;
        meanDb /= static_cast<double> (std::max<size_t> (1, hfFramesDb.size()));
        double varDb = 0.0;
        double maxSpikeOverMeanDb = 0.0;
        for (double v : hfFramesDb)
        {
            varDb += (v - meanDb) * (v - meanDb);
            maxSpikeOverMeanDb = std::max (maxSpikeOverMeanDb, v - meanDb);
        }
        const double sdDb = std::sqrt (varDb / static_cast<double> (std::max<size_t> (1, hfFramesDb.size())));

        std::printf ("  [Full-Chain Steady Noise Anti-Shafu] HF suppress=%.2f dB | 20ms frame SD=%.2f dB | maxSpike=+%.2f dB\n",
                     netHiSuppressDb, sdDb, maxSpikeOverMeanDb);
        check (netHiSuppressDb < -12.0 && sdDb < 1.35 && maxSpikeOverMeanDb < 3.2,
               "v6.9.0 Full vocal chain suppresses steady hiss deeply (<-12 dB) with zero random hfOnset chattering spikes ('shafu-shafu' eliminated)");
        procOn.releaseResources();
        procOff.releaseResources();
    }

    // =========================================================================
    // [4] フル歌唱チェーン下の「さ行子音＋持続母音＋息継ぎ」無変調シルク純化 ＆ さ行子音無傷監査
    // =========================================================================
    {
        auto runSungSyllables = [&] (bool denoiseActive, double& outConsHiSq, double& outGapSq, double& outVowelHfModSdDb)
        {
            VocalGzzioProcessor proc;
            proc.applyProSingingInitialSetup();
            setParam (proc, "gate_on", 0.0f);
            setParam (proc, "revmix",  0.0f);
            setParam (proc, "revon",   0.0f);
            setParam (proc, "dn_on",   denoiseActive ? 1.0f : 0.0f);
            setParam (proc, "denoise", denoiseActive ? 55.0f : 0.0f);
            proc.prepareToPlay (kSr, kBlk);

            juce::AudioBuffer<float> buf (2, kBlk);
            juce::MidiBuffer midi;
            RealisticRoomNoise room, sibilantRng;
            RealisticSingingVoice singer;
            HighBandProbe hp;
            hp.prepare (kSr);

            // 最初の0.4秒で部屋ノイズを自然シードさせた後、「75ms さ行子音 -> 525ms 母音 -> 500ms 息継ぎ隙間」を4周期実行
            const int preSamples  = static_cast<int> (0.40 * kSr);
            const int consSamples = static_cast<int> (0.075 * kSr);
            const int vowSamples  = static_cast<int> (0.525 * kSr);
            const int gapSamples  = static_cast<int> (0.500 * kSr);
            const int cycSamples  = consSamples + vowSamples + gapSamples;
            const int totalSamples = preSamples + cycSamples * 4;

            outConsHiSq = 0.0;
            outGapSq    = 0.0;
            std::vector<double> vowelHf20msDb;
            double vFrameAcc = 0.0;
            int    vFrameCnt = 0;
            const int frame20ms = static_cast<int> (0.020 * kSr);
            float sibZ1 = 0.0f, sibZ2 = 0.0f;

            for (int pos = 0; pos < totalSamples; pos += kBlk)
            {
                for (int n = 0; n < kBlk; ++n)
                {
                    const int t = pos + n;
                    float s = room.next (-48.0f, 1.0f);
                    if (t >= preSamples)
                    {
                        const int u = (t - preSamples) % cycSamples;
                        if (u < consSamples)
                        {
                            // 「さ・し・す」高域摩擦子音
                            const float w = sibilantRng.next (0.0f, 0.0f);
                            sibZ1 = 0.52f * (sibZ1 + w); const float y1 = w - sibZ1;
                            sibZ2 = 0.52f * (sibZ2 + y1);
                            s += (y1 - sibZ2) * 0.045f;
                        }
                        else if (u < consSamples + vowSamples)
                        {
                            s += singer.nextVowel (210.0, kSr, 0.13f);
                        }
                    }
                    buf.setSample (0, n, s);
                    buf.setSample (1, n, s);
                }
                proc.processBlock (buf, midi);

                for (int n = 0; n < kBlk; ++n)
                {
                    const int t = pos + n;
                    const float y  = buf.getSample (0, n);
                    const float hy = hp.tick (y);
                    if (t >= preSamples)
                    {
                        const int u = (t - preSamples) % cycSamples;
                        if (u >= static_cast<int> (0.006 * kSr) && u < consSamples)
                        {
                            outConsHiSq += static_cast<double> (hy) * static_cast<double> (hy);
                        }
                        else if (u >= consSamples + static_cast<int> (0.080 * kSr)
                                 && u < consSamples + vowSamples - static_cast<int> (0.040 * kSr))
                        {
                            vFrameAcc += static_cast<double> (hy) * static_cast<double> (hy);
                            if (++vFrameCnt >= frame20ms)
                            {
                                vowelHf20msDb.push_back (10.0 * std::log10 (vFrameAcc / static_cast<double> (vFrameCnt) + 1.0e-18));
                                vFrameAcc = 0.0;
                                vFrameCnt = 0;
                            }
                        }
                        else if (u >= consSamples + vowSamples + static_cast<int> (0.240 * kSr))
                        {
                            outGapSq += static_cast<double> (y) * static_cast<double> (y);
                        }
                    }
                }
            }

            double meanV = 0.0;
            for (double v : vowelHf20msDb) meanV += v;
            meanV /= static_cast<double> (std::max<size_t> (1, vowelHf20msDb.size()));
            double varV = 0.0;
            for (double v : vowelHf20msDb) varV += (v - meanV) * (v - meanV);
            outVowelHfModSdDb = std::sqrt (varV / static_cast<double> (std::max<size_t> (1, vowelHf20msDb.size())));
            proc.releaseResources();
        };

        double consOn = 0.0, gapOn = 0.0, vowSdOn = 0.0;
        double consOff = 0.0, gapOff = 0.0, vowSdOff = 0.0;
        runSungSyllables (true,  consOn,  gapOn,  vowSdOn);
        runSungSyllables (false, consOff, gapOff, vowSdOff);

        const double consKeepDb = 10.0 * std::log10 ((consOn + 1.0e-18) / (consOff + 1.0e-18));
        const double gapCutDb   = 10.0 * std::log10 ((gapOn  + 1.0e-18) / (gapOff  + 1.0e-18));
        std::printf ("  [Sung Syllables Anti-Shafu] Consonant keep=%+.2f dB | Inter-phrase noise cut=%.2f dB | Vowel HF 20ms SD=%.2f dB\n",
                     consKeepDb, gapCutDb, vowSdOn);
        check (consKeepDb > -1.8 && gapCutDb < -8.0 && vowSdOn < 1.8,
               "v6.9.0 Preserves Japanese 'sa/shi/su' onset consonants (>-1.8 dB), keeps vowel HF silky-smooth (SD<1.8 dB), and cuts inter-phrase noise (<-8 dB)");
    }

    // =========================================================================
    // [5] 未学習 0.15秒ファスト・フロア・ロック ＆ ウォームヒント t=0.00秒即応復元監査
    // =========================================================================
    {
        VocalGzzioProcessor pFast;
        for (int m = 0; m < gz::ModuleChain::Count; ++m)
            setParam (pFast, gz::ModuleChain::paramId (m), m == gz::ModuleChain::Souji ? 1.0f : 0.0f);
        setParam (pFast, "gate_on", 0.0f);
        setParam (pFast, "hum_amt", 0.0f);
        setParam (pFast, "dn_on",   1.0f);
        setParam (pFast, "denoise", 65.0f);
        pFast.prepareToPlay (kSr, kBlk);

        juce::AudioBuffer<float> buf (2, kBlk);
        juce::MidiBuffer midi;
        RealisticRoomNoise room;
        double inFastSq = 0.0, outFastSq = 0.0;

        // 0.00〜0.35秒のわずか350msだけ流す（旧版は0.8秒までdnFloor=1e-5凍結で全く効かなかった区間！）
        const int nBlocks350ms = static_cast<int> ((0.35 * kSr) / kBlk);
        for (int b = 0; b < nBlocks350ms; ++b)
        {
            const double tSec = static_cast<double> (b * kBlk) / kSr;
            for (int n = 0; n < kBlk; ++n)
            {
                const float s = room.next (-42.0f, 1.0f);
                buf.setSample (0, n, s);
                buf.setSample (1, n, s);
                if (tSec >= 0.20) inFastSq += static_cast<double> (s) * static_cast<double> (s);
            }
            pFast.processBlock (buf, midi);
            if (tSec >= 0.20)
                for (int n = 0; n < kBlk; ++n)
                    outFastSq += static_cast<double> (buf.getSample (0, n)) * static_cast<double> (buf.getSample (0, n));
        }
        const double fastCutDb = 10.0 * std::log10 ((outFastSq + 1.0e-18) / (inFastSq + 1.0e-18));
        std::printf ("  [0.20s Fast Cold-Start Lock] Unlearned noise cut at t=0.20..0.35s = %.2f dB\n", fastCutDb);
        check (fastCutDb < -6.0 && ! pFast.isDenoiseLearned(),
               "v6.9.0 Unlearned denoiser locks onto room noise floor within 0.20s (<-6 dB cut) without falsely marking manual learned=true");

        // さらに 0.1秒回して dnWarmHintShared 更新後、状態XMLを保存→新インスタンスで t=0.00..0.10秒（最初の100ms！）から即効くことを証明
        for (int b = 0; b < 12; ++b)
        {
            for (int n = 0; n < kBlk; ++n)
            {
                const float s = room.next (-42.0f, 1.0f);
                buf.setSample (0, n, s); buf.setSample (1, n, s);
            }
            pFast.processBlock (buf, midi);
        }
        juce::MemoryBlock stateBlob;
        pFast.getStateInformation (stateBlob);

        VocalGzzioProcessor pWarm;
        pWarm.setStateInformation (stateBlob.getData(), static_cast<int> (stateBlob.getSize()));
        pWarm.prepareToPlay (kSr, kBlk);
        double in0Sq = 0.0, out0Sq = 0.0;
        const int nBlocks100ms = static_cast<int> ((0.10 * kSr) / kBlk);
        for (int b = 0; b < nBlocks100ms; ++b)
        {
            for (int n = 0; n < kBlk; ++n)
            {
                const float s = room.next (-42.0f, 1.0f);
                buf.setSample (0, n, s); buf.setSample (1, n, s);
                if (b >= 3) in0Sq += static_cast<double> (s) * static_cast<double> (s);
            }
            pWarm.processBlock (buf, midi);
            if (b >= 3)
                for (int n = 0; n < kBlk; ++n)
                    out0Sq += static_cast<double> (buf.getSample (0, n)) * static_cast<double> (buf.getSample (0, n));
        }
        const double instant0sCutDb = 10.0 * std::log10 ((out0Sq + 1.0e-18) / (in0Sq + 1.0e-18));
        std::printf ("  [t=0.00s Warm-Hint Restore] Instant first-100ms noise cut = %.2f dB (isDenoiseLearned=%d)\n",
                     instant0sCutDb, pWarm.isDenoiseLearned() ? 1 : 0);
        check (instant0sCutDb < -6.0 && ! pWarm.isDenoiseLearned(),
               "v6.9.0 Restored warm-hint floor engages noise suppression immediately from t=0.00s (first 100ms <-6 dB) while preserving auto-follow mode");
        pFast.releaseResources();
        pWarm.releaseResources();
    }

    // =========================================================================
    // [6] 全33世代タイムマシン（3×11完全対称）・特別版BNモード・かんたん/老眼/色弱CUD完全継承検証
    // =========================================================================
    {
        check (juce::String (JucePlugin_VersionString) == "6.9.0"
               && VocalGzzioContent::kLegacyVersionCount == 33
               && juce::String (VocalGzzioContent::getLegacyVersionSpec (0).verTag) == "v6.9.0"
               && VocalGzzioContent::getLegacyVersionSpec (0).era == 690
               && juce::String (VocalGzzioContent::getLegacyVersionSpec (1).verTag) == "v6.8.0"
               && VocalGzzioContent::getLegacyVersionSpec (1).era == 680
               && juce::String (VocalGzzioContent::getLegacyVersionSpec (32).verTag) == "v1.0.0"
               && VocalGzzioContent::getLegacyVersionSpec (32).era == 100,
               "v6.9.0 Exposes all 33 generations (v1.0.0 .. v6.9.0, symmetric 3x11 grid) with era=690 flagship");

        VocalGzzioProcessor procUi;
        procUi.prepareToPlay (48000.0, 256);
        GzzioLnF look;
        VocalGzzioContent content (procUi);
        content.setLookAndFeel (&look);
        content.setSize (VocalGzzioEditor::baseW, VocalGzzioEditor::baseH);
        content.restoreUiState (true, 0, false, 0);
        content.setOverview (true);
        content.setOverviewLayoutMode (4, false);
        content.resized();

        content.applyReferenceMixPresetByIndex (6, false); // MIX 07 ★特別版BNモード
        check (procUi.getBnSpecialMode(),
               "v6.9.0 MIX 07 (★ Special BN Mode) activates cleanly");
        content.applyReferenceMixPresetByIndex (8, false); // MIX 09 防音室浄化＆高音鎮静
        check (procUi.getSyncroomLiveMode() && procUi.getSyncroomGuardMode() == 6,
               "v6.9.0 MIX 09 (SYNCROOM Booth De-Box & Belt Silk) activates cleanly");

        content.setAccessMode (1); // ◉老眼・大字
        const float hiConScale = look.getFontScale();
        auto snapHi = content.createComponentSnapshot (content.getLocalBounds(), true, 0.5f);
        content.setAccessMode (3); // ●色弱配慮
        auto snapCud = content.createComponentSnapshot (content.getLocalBounds(), true, 0.5f);
        content.setAccessMode (0);
        check (hiConScale >= 1.85f && snapHi.isValid() && snapCud.isValid(),
               "v6.9.0 Presbyopia WCAG AAA & Color-Blind CUD accessibility modes render cleanly");

        content.setLookAndFeel (nullptr);
        procUi.releaseResources();
    }

    if (gFailures == 0)
    {
        std::printf ("\n=== ALL v6.9.0 STARTUP ZERO-DRIFT & SILKY ANTI-SHAFU DENOISE CHECKS PASSED (0 failures) ===\n");
        return 0;
    }
    std::fprintf (stderr, "\n=== v6.9.0 AUDIT FAILED (%d failures) ===\n", gFailures);
    return 1;
}
