#pragma once
#include <cmath>
#include <cstdint>
#include <atomic>
#include <algorithm>

namespace gz { namespace diag
{

//==============================================================================
// VocalGzzio v8.2.0 外部入力機器トラブル検知モニター（UpstreamInputSignalMonitor）
//
// 【目的】
//   プラグインの処理を通す「前」（processBlock 冒頭の生入力バッファ）を
//   追加遅延 0.00 ms・ヒープ確保 0 バイト・音声信号改変 0 ビット（完全読み取り専用）で常時監視し、
//   オーディオインターフェース（Yamaha AG03/AG06・USBマイク・ASIOドライバ等）側で既に発生している：
//     Code 1: バッファサイズ不足・USBパケット欠落による不連続音飛び（「プツプツ」音）
//     Code 2: 外部機器・AG Controller・USBクロック異常等による電子ビープ音（「ピピピピ」音）
//     Code 3: インターフェース本体GAIN過大によるプラグイン到達前のハードデジタル飽和（0dBFS張り付き音割れ）
//   を自動判別し、プラグインの不具合ではなく前段の設定・機器要因であることをUIへ分かりやすく通知する。
//==============================================================================
class UpstreamInputSignalMonitor
{
public:
    enum IssueCode : int
    {
        None             = 0,
        BufferUnderrun   = 1, // バッファ不足・USB音飛び（「プツプツ」不連続ステップ／ゼロ欠落）
        InterfaceBeep    = 2, // インターフェース警告音・クロック発振ビープ（「ピピピピ」純音バースト）
        PreAdcHardClip   = 3  // プラグイン手前のADC 0dBFS連続張り付き飽和
    };

    void reset (double sampleRate = 48000.0) noexcept
    {
        sr = (sampleRate > 8000.0) ? (float) sampleRate : 48000.0f;
        prevSample = 0.0f;
        prevDiff = 0.0f;
        smoothAbs = 0.0f;
        smoothDiff = 0.001f;
        zeroRun = 0;
        preZeroLevel = 0.0f;
        lastPreZeroAbs = 0.0f;
        clipRun = 0;
        glitchAccum = 0.0f;
        zcSampleCounter = 0;
        lastZcPeriod = 0.0f;
        periodVarEMA = 1.0f;
        toneEnv = 0.0f;
        lowBandLP1 = 0.0f;
        lowBandLP2 = 0.0f;
        lowEnv = 0.0f;
        beepHoldSamples = 0;
        beepBurstCount = 0;
        beepWindowSamples = 0;
        holdCountdownSamples = 0;
        activeCode.store (0, std::memory_order_relaxed);
    }

    int currentIssue() const noexcept
    {
        return activeCode.load (std::memory_order_relaxed);
    }

    void clearIssue() noexcept
    {
        holdCountdownSamples = 0;
        glitchAccum = 0.0f;
        beepBurstCount = 0;
        beepHoldSamples = 0;
        activeCode.store (0, std::memory_order_relaxed);
    }

    // 生入力バッファを完全読み取り専用で監視（音声サンプルは1ビットも変更しない）
    void observeRawInput (const float* inL, const float* inR, int numSamples, double sampleRate) noexcept
    {
        if (inL == nullptr || numSamples <= 0)
            return;
        if (sampleRate > 8000.0 && std::abs ((float) sampleRate - sr) > 1.0f)
            sr = (float) sampleRate;

        const float envAlpha  = 1.0f - std::exp (-1.0f / (0.008f * sr));
        const float diffAlpha = 1.0f - std::exp (-1.0f / (0.004f * sr));
        const float lp320Alpha = 1.0f - std::exp (-6.2831853f * 320.0f / sr);
        const int   holdSpanSamples = (int) (8.0f * sr); // 検知後8秒間UIバナーを保持

        int detectedThisBlock = 0;

        for (int n = 0; n < numSamples; ++n)
        {
            const float sL = inL[n];
            const float sR = (inR != nullptr) ? inR[n] : sL;
            if (! std::isfinite (sL) || ! std::isfinite (sR))
                continue;

            const float x = (std::abs (sR) > std::abs (sL)) ? sR : sL;
            const float ax = std::abs (x);
            const float df = std::abs (x - prevSample);

            // --- (3) プラグイン手前のハードデジタル張り付きクリップ (0dBFS = 1.0 連続飽和) ---
            if (ax >= 0.9994f)
            {
                if (++clipRun >= 8)
                    detectedThisBlock = PreAdcHardClip;
            }
            else
            {
                clipRun = 0;
            }

            // --- (1) バッファサイズ不足・USBパケット欠落（「プツプツ」不連続音飛び） ---
            //   1a: 有音発声中に波形途中(|prev| > 0.028 または直後急復帰)から突然10サンプル以上完全ゼロ欠落するUSB/ASIOドロップアウト
            if (ax < 1.0e-7f)
            {
                if (zeroRun == 0)
                {
                    preZeroLevel   = smoothAbs;
                    lastPreZeroAbs = std::abs (prevSample);
                }
                ++zeroRun;
            }
            else
            {
                if (zeroRun >= 10 && zeroRun <= (int) (0.025f * sr)
                    && preZeroLevel > 0.028f
                    && (lastPreZeroAbs > 0.025f || ax > 0.025f))
                {
                    glitchAccum += 1.45f;
                }
                zeroRun = 0;
            }

            //   1b: ADCアンチエイリアスフィルタを通った自然音では有り得ない単一サンプル垂直断裂ステップ
            if (df > 0.36f && df > smoothDiff * 11.0f && prevDiff < df * 0.22f)
            {
                glitchAccum += 1.35f;
            }
            smoothAbs  += envAlpha  * (ax - smoothAbs);
            smoothDiff += diffAlpha * (df - smoothDiff);

            // --- (2) AG03 / USB機器起因の電子ビープ音（「ピピピピ」800Hz〜4.2kHz 狭帯域純音バースト） ---
            //   2段カスケード320Hzローパスで声帯基音エネルギーを分離し、周期分散極小(<3.2%)の電子純音断続バーストを検知する。
            lowBandLP1 += lp320Alpha * (x - lowBandLP1);
            lowBandLP2 += lp320Alpha * (lowBandLP1 - lowBandLP2);
            lowEnv     += envAlpha * (std::abs (lowBandLP2) - lowEnv);
            toneEnv    += envAlpha * (ax - toneEnv);

            ++zcSampleCounter;
            if ((prevSample <= 0.0f && x > 0.0f) && ax > 0.012f)
            {
                const float period = (float) zcSampleCounter;
                zcSampleCounter = 0;
                const float minP = sr / 4300.0f;
                const float maxP = sr / 760.0f;
                if (period >= minP && period <= maxP)
                {
                    if (lastZcPeriod > 0.0f)
                    {
                        const float relErr = std::abs (period - lastZcPeriod) / std::max (1.0f, lastZcPeriod);
                        periodVarEMA += 0.18f * (relErr - periodVarEMA);
                    }
                    lastZcPeriod = period;
                }
                else
                {
                    periodVarEMA += 0.25f * (1.0f - periodVarEMA);
                    lastZcPeriod = period;
                }
            }
            else if (zcSampleCounter > (int) (sr / 200.0f))
            {
                periodVarEMA = std::min (1.0f, periodVarEMA + 0.02f);
            }

            const bool pureElectronicBeepNow = (toneEnv > 0.018f)
                                            && (lowEnv < toneEnv * 0.16f)
                                            && (periodVarEMA < 0.032f);
            if (pureElectronicBeepNow)
            {
                ++beepHoldSamples;
                // 28ms〜180ms 持続する電子純音バーストをカウント
                if (beepHoldSamples == (int) (0.028f * sr))
                {
                    ++beepBurstCount;
                    beepWindowSamples = (int) (1.25f * sr);
                }
            }
            else
            {
                beepHoldSamples = 0;
            }

            if (beepWindowSamples > 0)
            {
                --beepWindowSamples;
                if (beepBurstCount >= 2)
                {
                    detectedThisBlock = InterfaceBeep;
                    beepBurstCount = 0;
                }
                if (beepWindowSamples == 0)
                    beepBurstCount = 0;
            }

            prevDiff = df;
            prevSample = x;
        }

        // 自然減衰（約1.5秒窓内の複数回ドロップアウトを確実に捕捉）
        glitchAccum = std::max (0.0f, glitchAccum - 0.004f * ((float) numSamples / 64.0f));
        if (glitchAccum >= 2.2f)
        {
            detectedThisBlock = BufferUnderrun;
            glitchAccum = 1.0f;
        }

        if (detectedThisBlock != 0)
        {
            activeCode.store (detectedThisBlock, std::memory_order_relaxed);
            holdCountdownSamples = holdSpanSamples;
        }
        else if (holdCountdownSamples > 0)
        {
            holdCountdownSamples -= numSamples;
            if (holdCountdownSamples <= 0)
            {
                holdCountdownSamples = 0;
                activeCode.store (0, std::memory_order_relaxed);
            }
        }
    }

private:
    float sr { 48000.0f };
    float prevSample { 0.0f };
    float prevDiff { 0.0f };
    float smoothAbs { 0.0f };
    float smoothDiff { 0.001f };
    int   zeroRun { 0 };
    float preZeroLevel { 0.0f };
    float lastPreZeroAbs { 0.0f };
    int   clipRun { 0 };
    float glitchAccum { 0.0f };
    int   zcSampleCounter { 0 };
    float lastZcPeriod { 0.0f };
    float periodVarEMA { 1.0f };
    float toneEnv { 0.0f };
    float lowBandLP1 { 0.0f };
    float lowBandLP2 { 0.0f };
    float lowEnv { 0.0f };
    int   beepHoldSamples { 0 };
    int   beepBurstCount { 0 };
    int   beepWindowSamples { 0 };
    int   holdCountdownSamples { 0 };
    std::atomic<int> activeCode { 0 };
};

}} // namespace gz::diag
