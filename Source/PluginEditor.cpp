#include "PluginEditor.h"
#include "HorologyTactileUi.h"
#include "HorologyInteractiveDeck.h"
#include <cstring>
#include "PresetDefs.h"
#include "BinaryData.h"
#include "Tooltips.h"
#include <cmath>
#include <cstdlib>   // v1.7.0: std::getenv for the GZ_THEME test hook
#if JucePlugin_Build_Standalone
 #include <juce_audio_utils/juce_audio_utils.h>
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#endif
#if JUCE_WINDOWS
extern "C" __declspec(dllimport) short __stdcall GetAsyncKeyState (int vKey);
namespace gz_win_upd
{
    // windows.h のマクロ汚染（Rectangle / min / max）を避けつつ、Cubase 等の DAW 終了ハングを
    // 100% 防ぐためのプロセス完全分離型（DETACHED_PROCESS | CREATE_NO_WINDOW）起動定義
    struct StartupInfoW
    {
        unsigned long  cb;
        wchar_t*       lpReserved;
        wchar_t*       lpDesktop;
        wchar_t*       lpTitle;
        unsigned long  dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
        unsigned short wShowWindow, cbReserved2;
        unsigned char* lpReserved2;
        void*          hStdInput;
        void*          hStdOutput;
        void*          hStdError;
    };
    struct ProcessInformation
    {
        void*         hProcess;
        void*         hThread;
        unsigned long dwProcessId;
        unsigned long dwThreadId;
    };
    static_assert (sizeof (StartupInfoW) == (sizeof (void*) == 8 ? 104 : 68), "Win32 STARTUPINFOW ABI");
    static_assert (sizeof (ProcessInformation) == (sizeof (void*) == 8 ? 24 : 16), "Win32 PROCESS_INFORMATION ABI");

    extern "C" __declspec(dllimport) unsigned int __stdcall GetSystemDirectoryW (wchar_t* lpBuffer, unsigned int uSize);
    extern "C" __declspec(dllimport) int __stdcall CreateProcessW (
        const wchar_t* lpApplicationName,
        wchar_t* lpCommandLine,
        void* lpProcessAttributes,
        void* lpThreadAttributes,
        int bInheritHandles,
        unsigned long dwCreationFlags,
        void* lpEnvironment,
        const wchar_t* lpCurrentDirectory,
        StartupInfoW* lpStartupInfo,
        ProcessInformation* lpProcessInformation);
    extern "C" __declspec(dllimport) int __stdcall CloseHandle (void* hObject);
}
#endif

namespace
{
    const char* kNoteNames[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
}

// v1.7.0 yuru-kawa: embedded rounded-font statics (shared by the static uiFont)
juce::Typeface::Ptr GzzioLnF::s_kawaiiFace;
bool                GzzioLnF::s_useKawaii = false;
int                 GzzioLnF::s_knobStyle = 0;
float               GzzioLnF::s_juicePhase = 0.0f;
std::atomic<int>    GzzioLnF::s_instances { 0 };

namespace
{
    juce::Image s_seasonMasters[4];
}

GzzioLnF::~GzzioLnF()
{
    if (--s_instances <= 0)
    {
        s_kawaiiFace = nullptr;
        s_useKawaii  = false;
        s_knobStyle  = 0;
        // v8.2.1: 最後のエディタ/LookAndFeel閉鎖時に季節マスター画像も確実に手放し、
        // Cubase終了時のWindowsローダーロック下(DllMain)でのGDI+/WIC解放ハングを根絶する。
        ThemePainter::releaseSharedImages();
    }
}

void ThemePainter::releaseSharedImages() noexcept
{
    for (auto& img : s_seasonMasters)
        img = juce::Image();
}

const juce::Image& ThemePainter::getSeasonMasterImage (int seasonIndex)
{
    const int idx = juce::jlimit (0, 3, seasonIndex);
    if (! s_seasonMasters[idx].isValid())
    {
        const void* data = nullptr;
        int size = 0;
        switch (idx)
        {
            case 0: data = BinaryData::season_spring_jpg; size = BinaryData::season_spring_jpgSize; break;
            case 1: data = BinaryData::season_summer_jpg; size = BinaryData::season_summer_jpgSize; break;
            case 2: data = BinaryData::season_autumn_jpg; size = BinaryData::season_autumn_jpgSize; break;
            default: data = BinaryData::season_winter_jpg; size = BinaryData::season_winter_jpgSize; break;
        }
        if (data != nullptr && size > 0)
            s_seasonMasters[idx] = juce::ImageFileFormat::loadFrom (data, (size_t) size);
    }
    return s_seasonMasters[idx];
}

//==============================================================================
// Tuner
//==============================================================================
void VocalTuner::refreshLanguage()
{
    railToggle .setButtonText (language->T ("音程の履歴", "Pitch history"));
    railToggle .setTooltip    (language->rail_tip());
    railToggle .setColour     (juce::TextButton::buttonColourId,   Palette::panel2);
    railToggle .setColour     (juce::TextButton::buttonOnColourId, Palette::ice);
    railToggle .setColour     (juce::TextButton::textColourOffId,  Palette::ink);
    railToggle .setColour     (juce::TextButton::textColourOnId,   Palette::readableOn (Palette::ice));
    rangeButton.setButtonText (language->range_label());
    rangeButton.setTooltip    (language->range_tip());
    rangeButton.setColour     (juce::TextButton::buttonColourId,   rangeChecking ? Palette::salmon : Palette::panel2);
    rangeButton.setColour     (juce::TextButton::textColourOffId,  Palette::ink);
    const int reference = refPitchBox.getSelectedId();
    refPitchBox.clear (juce::dontSendNotification);
    for (int hz = 415; hz <= 445; ++hz)
        refPitchBox.addItem (language->T ("基準 ", "A = ") + juce::String (hz) + " Hz", hz);
    refPitchBox.setSelectedId (reference > 0 ? reference : 440, juce::dontSendNotification);
    tunerModeBox.clear (juce::dontSendNotification);
    tunerModeBox.addItem (language->T ("歌声・音程", "Vocal pitch"), 1);
    tunerModeBox.addItem (language->T ("ギター調弦", "Guitar tuning"), 2);
    tunerModeBox.addItem (language->T ("ベース・4弦", "4-string bass"), 3);
    tunerModeBox.addItem (language->T ("ベース・5弦", "5-string bass"), 4);
    tunerModeBox.setSelectedId (tuningMode + 1, juce::dontSendNotification);
    guitarStringBox.clear (juce::dontSendNotification);
    guitarStringBox.addItem (language->T ("弦を自動判定", "Auto string"), 1);
    for (int i = 0; i < stringCount(); ++i)
    {
        const int midi = stringNote (i);
        guitarStringBox.addItem (juce::String (stringCount() - i) + language->T ("弦  ", " / ")
                                  + kNoteNames[midi % 12] + juce::String (midi / 12 - 1), i + 2);
    }
    guitarStringBox.setSelectedId (guitarString + 1, juce::dontSendNotification);
    refPitchBox.setTooltip (language->T ("ラの基準周波数。通常は440 Hz。伴奏やほかの楽器に合わせて変更できます。", "Reference frequency for A4. Usually 440 Hz. Match this to your accompaniment or other instruments."));
    refPitchBox.setTitle (language->T ("チューナーの基準周波数", "Tuner reference pitch"));
    tunerModeBox.setTitle (language->T ("チューナーの用途", "Tuner mode"));
    guitarStringBox.setTitle (language->T ("調弦する弦", "Tuning string"));
    guitarStringBox.setTooltip (language->T ("標準チューニング。開放弦を1本ずつ鳴らしてください。大きくずれているときは弦を指定します。", "Standard tuning. Play one open string at a time. Select the string manually if it is far out of tune."));
    tunerModeBox.setTooltip (language->T ("歌声、ギター、4弦ベース、5弦ベースを選びます。ベースの低い音は少し長めに鳴らし、ほかの弦を止めてください。針が落ち着くと『安定』を表示します。", "Choose voice, guitar, 4-string bass or 5-string bass. Let low bass notes ring a little longer and mute the other strings. Stable readings are marked on screen."));
    repaint();
}

VocalTuner::VocalTuner (VocalGzzioProcessor& p, std::shared_ptr<tip::Language> value) : language (std::move (value)), proc (p)
{
    buffer.resize ((size_t) VocalGzzioProcessor::tunerSize);
    analysisBuffer.reserve (2048);
    for (int hz = 415; hz <= 445; ++hz)
        refPitchBox.addItem (juce::String::fromUTF8 ("基準 ") + juce::String (hz) + " Hz", hz);
    refPitchBox.setSelectedId (440, juce::dontSendNotification);
    refPitchBox.setJustificationType (juce::Justification::centred);
    refPitchBox.onChange = [this]
    {
        if (auto* prm = proc.apvts.getParameter ("refpitch"))
        {
            prm->beginChangeGesture();
            prm->setValueNotifyingHost (
                proc.apvts.getParameterRange ("refpitch")
                    .convertTo0to1 ((float) refPitchBox.getSelectedId()));
            prm->endChangeGesture();
            clearPitchDisplay();
        }
    };
    refPitchBox.setTooltip (juce::String::fromUTF8 ("ラの基準周波数。通常は440 Hz。伴奏やほかの楽器に合わせて変更できます。"));
    refPitchBox.setTitle (juce::String::fromUTF8 ("チューナーの基準周波数"));
    addAndMakeVisible (refPitchBox);

    tunerModeBox.addItem (juce::String::fromUTF8 ("歌声・音程"), 1);
    tunerModeBox.addItem (juce::String::fromUTF8 ("ギター調弦"), 2);
    tunerModeBox.setSelectedId (1, juce::dontSendNotification);
    tunerModeBox.onChange = [this] { setTuningMode (tunerModeBox.getSelectedId() - 1); };
    tunerModeBox.setTitle (juce::String::fromUTF8 ("チューナーの用途"));
    addAndMakeVisible (tunerModeBox);
    guitarStringBox.addItem (juce::String::fromUTF8 ("弦を自動判定"), 1);
    const char* strings[] = { "6弦 ミ E2", "5弦 ラ A2", "4弦 レ D3", "3弦 ソ G3", "2弦 シ B3", "1弦 ミ E4" };
    for (int i = 0; i < 6; ++i) guitarStringBox.addItem (juce::String::fromUTF8 (strings[i]), i + 2);
    guitarStringBox.setSelectedId (1, juce::dontSendNotification);
    guitarStringBox.onChange = [this] { setGuitarString (guitarStringBox.getSelectedId() - 1); };
    guitarStringBox.setTitle (juce::String::fromUTF8 ("調弦する弦"));
    guitarStringBox.setTooltip (juce::String::fromUTF8 ("標準チューニング。1本ずつ開放弦を鳴らしてください。大きくずれているときは弦を指定します。"));
    addChildComponent (guitarStringBox);

    // v1.4.0: note-rail toggle + vocal-range check (in the tuner header)
    railToggle.setButtonText (language->T ("音程の履歴", "Pitch history"));
    railToggle.setTooltip (language->rail_tip());
    railToggle.setClickingTogglesState (true);
    railToggle.setColour (juce::TextButton::buttonOnColourId, Palette::ice);
    railToggle.onClick = [this] { railMode = railToggle.getToggleState(); if (onRailChange) onRailChange (railMode); repaint(); };
    addAndMakeVisible (railToggle);

    rangeButton.setButtonText (language->range_label());
    rangeButton.setTooltip (language->range_tip());
    rangeButton.onClick = [this]
    {
        if (rangeChecking) stopRange();
        else               startRange();
    };
    addAndMakeVisible (rangeButton);

    for (auto& b : histValid) b = false;
    for (auto& m : histMidi)  m = -1;

    // v1.6.0: build the two gear silhouettes once (trapezoid teeth, hub hole and
    // three lightening holes via even-odd fill -> the "nikunuki" watch look)
    auto makeGear = [] (float rTip, int teeth, float hubR, float holeR)
    {
        juce::Path g2;
        const float rRoot = rTip * 0.80f;
        const float step  = juce::MathConstants<float>::twoPi / (float) teeth;
        for (int t = 0; t < teeth; ++t)
        {
            const float a0 = (float) t * step;
            const float a1 = a0 + step * 0.22f;
            const float a2 = a0 + step * 0.50f;
            const float a3 = a0 + step * 0.72f;
            auto pt = [] (float r, float a) { return juce::Point<float> (r * std::sin (a), -r * std::cos (a)); };
            if (t == 0) g2.startNewSubPath (pt (rRoot, a0));
            else        g2.lineTo          (pt (rRoot, a0));
            g2.lineTo (pt (rTip,  a1));
            g2.lineTo (pt (rTip,  a2));
            g2.lineTo (pt (rRoot, a3));
        }
        g2.closeSubPath();
        g2.setUsingNonZeroWinding (false);                       // even-odd: holes below
        g2.addEllipse (-hubR, -hubR, hubR * 2.0f, hubR * 2.0f);  // axle hole
        if (holeR > 0.0f)
            for (int h = 0; h < 3; ++h)
            {
                const float ha = (float) h * juce::MathConstants<float>::twoPi / 3.0f;
                const float hr = (rRoot + hubR) * 0.52f;
                g2.addEllipse (hr * std::sin (ha) - holeR, -hr * std::cos (ha) - holeR,
                               holeR * 2.0f, holeR * 2.0f);
            }
        return g2;
    };
    gearBig   = makeGear (16.0f, 12, 3.4f, 3.6f);
    gearSmall = makeGear (10.0f,  8, 2.6f, 0.0f);

    const int source = (int) proc.apvts.getRawParameterValue ("src_mode")->load();
    const int savedMode = (int) proc.getUiStateProperty ("ui_tuner_mode", source == 1 || source == 3 ? 1 : 0);
    const int savedString = (int) proc.getUiStateProperty ("ui_tuner_string", 0);
    setTuningMode (savedMode);
    setGuitarString (savedString);
    // v8.3.0: 45Hz 滑らかチューナー針描画
    startTimerHz (45);
}

void VocalTuner::clearPitchDisplay()
{
    hasPitch = false;
    hold = 0;
    displayMidi = lastMidi = -1;
    dispCents = dispFreq = 0.0f;
    recentCount = recentPosition = pendingCount = 0;
    pendingMidi = -1;
    pitchStable = false;
    for (auto& valid : histValid) valid = false;
}

void VocalTuner::setGuitarMode (bool enabled)
{
    setTuningMode (enabled ? 1 : 0);
}

int VocalTuner::stringNote (int index) const
{
    return tuningMode >= 2 ? bassNotes[index + (tuningMode == 2 ? 1 : 0)] : guitarNotes[index];
}

void VocalTuner::setTuningMode (int mode)
{
    if (detachedFromProc)
        return;
    mode = juce::jlimit (0, 3, mode);
    if (tuningMode != mode)
    {
        clearPitchDisplay();
        guitarString = detectedString = 0;
    }
    tuningMode = mode;
    guitarMode = mode == 1;
    if (! isInstrumentMode())
        proc.requestVocalTunerF0();
    proc.setUiStateProperty ("ui_tuner_mode", tuningMode);
    proc.setUiStateProperty ("ui_tuner_string", guitarString);
    refreshLanguage();
    guitarStringBox.setVisible (isInstrumentMode());
    railToggle.setVisible (rangeToolsVisible && ! isInstrumentMode());
    rangeButton.setVisible (rangeToolsVisible && ! isInstrumentMode());
    if (isInstrumentMode() && rangeChecking) stopRange();
    resized();
    repaint();
}

void VocalTuner::setGuitarString (int stringChoice)
{
    if (detachedFromProc)
        return;
    guitarString = juce::jlimit (0, stringCount(), stringChoice);
    proc.setUiStateProperty ("ui_tuner_string", guitarString);
    guitarStringBox.setSelectedId (guitarString + 1, juce::dontSendNotification);
    clearPitchDisplay();
    repaint();
}

int VocalTuner::controlHeight() const
{
    return getWidth() < 740 ? 84 : 44;
}

//==============================================================================
// v1.4.0: MIDI note -> Japanese singer-community notation.
// Confirmed rule from research: C4 = mid2C, A4 = hiA (440 Hz). The zone name
// changes at A, not C: ... mid2G, mid2G#, hiA, hiA#, hiB, hiC(=C5) ...
// Zones by octave-of-A: A2/A#2/B2 -> low ; then mid1 (from A3? no) -- we map by
// the A-anchored band index so boundaries land correctly.
juce::String VocalTuner::midiToJp (int midi)
{
    if (midi < 0) return "--";
    static const char* names[12] =
        { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int pc = ((midi % 12) + 12) % 12;
    // Zones split at A (not C): mid1 = A2..G#3, mid2 = A3..G#4, hi = A4..G#5.
    // Anchor each note to the A at/below it, then label that A's octave band.
    const int semiFromA = ((pc - 9) + 12) % 12;              // 0 at A, 11 at G#
    const int band      = (midi - 9 - semiFromA) / 12 - 1;   // octave of the anchoring A
    const char* z;
    switch (band)
    {
        case 0:  z = "lowlow"; break;
        case 1:  z = "low";    break;
        case 2:  z = "mid1";   break;
        case 3:  z = "mid2";   break;
        case 4:  z = "hi";     break;
        case 5:  z = "hihi";   break;
        case 6:  z = "hihihi"; break;
        default: z = (band < 0 ? "lowlow" : "hihihi"); break;
    }
    return juce::String (z) + names[pc];
}

juce::String VocalTuner::rangeResultText() const
{
    if (rangeHi < 0) return juce::String();
    const int span = rangeHi - rangeLo;
    const int oct  = span / 12;
    const int semi = span % 12;
    juce::String s = midiToJp (rangeLo) + juce::String::fromUTF8 ("\x20\xe3\x80\x9c\x20")   // " 〜 "
                   + midiToJp (rangeHi) + language->T ("\x20\x28\xe7\xb4\x84", " (approx. ")   // " (約"
                   + juce::String (oct) + language->T ("\xe3\x82\xaa\xe3\x82\xaf\xe3\x82\xbf\xe3\x83\xbc\xe3\x83\x96", " oct")   // オクターブ
                   + (semi > 0 ? juce::String (semi) + language->T ("\xe9\x9f\xb3", " semitones") : juce::String())   // N音
                   + ")";
    return s;
}

// v1.4.0 P5: YIN pitch detection (de Cheveigne & Kawahara 2002).
// Replaces the old raw-autocorrelation detector, which biased toward the shortest
// lag and produced frequent octave errors -- the reason the range check mis-read.
// YIN's cumulative-mean-normalised difference + absolute threshold is the standard
// robust monophonic voice pitch method and removes almost all octave jumps.
void VocalTuner::analyse()
{
    // v5.5.0 Smart Sleep: うた・しゃべり用ボーカルモード時は音声スレッド(tunerPitchDet)のF0検出結果を
    // ロックフリー共有(O(1))で受け取り、UIスレッドの30Hz×最大32,768サンプルYIN重複計算を完全廃止。
    // ギター・ベース弦チューナー時(isInstrumentMode())のみ長窓YIN解析を実行する。
    if (! isInstrumentMode())
    {
        proc.requestVocalTunerF0();
        hasPitch = false;
        pitchConf = 0.0f;
        const float sharedHz   = proc.getSharedVocalF0Hz();
        const float sharedConf = proc.getSharedVocalF0Confidence();
        if (! std::isfinite (sharedHz) || sharedHz < 60.0f || sharedHz > 1100.0f || sharedConf < 0.50f)
        {
            if (rangeChecking) { rangeCand = -1; rangeCandCount = 0; }
            return;
        }

        freq      = sharedHz;
        pitchConf = juce::jlimit (0.0f, 1.0f, sharedConf);
        const float refHz = proc.apvts.getRawParameterValue ("refpitch")->load();
        const double midi = 69.0 + 12.0 * std::log2 ((double) freq / (double) refHz);
        const int nearest = (int) std::lround (midi);
        cents    = (float) ((midi - (double) nearest) * 100.0);
        lastMidi = nearest;
        hasPitch = true;

        if (rangeChecking)
        {
            const bool trustworthy = pitchConf > 0.55f
                                  && nearest >= kRangeLoMidi && nearest <= kRangeHiMidi;
            if (trustworthy)
            {
                if (nearest == rangeCand) ++rangeCandCount;
                else { rangeCand = nearest; rangeCandCount = 1; }

                if (rangeCandCount >= 3)
                {
                    rangeLo = juce::jmin (rangeLo, nearest);
                    rangeHi = juce::jmax (rangeHi, nearest);
                }
            }
            else { rangeCand = -1; rangeCandCount = 0; }
        }
        return;
    }

    proc.readTunerBuffer (buffer);
    hasPitch = false; pitchConf = 0.0f;
    const double sourceRate = proc.getTunerSampleRate();
    if (buffer.size() < 512 || sourceRate < 8000.0) return;

    // Bass needs several B0 periods, while its narrower band allows fewer
    // samples per second. Analysis remains bounded even at 192 kHz.
    const bool bass = tuningMode >= 2;
    const int step = juce::jmax (1, (int) std::round (sourceRate / (bass ? 8000.0 : 16000.0)));
    const int count = juce::jmin ((int) buffer.size(), (int) std::ceil (sourceRate * (bass ? 0.160 : 0.095)));
    const double sr = sourceRate / step;
    analysisBuffer.clear();
    const float alpha = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * (bass ? 1200.0f : 2600.0f) / (float) sourceRate);
    float low1 = 0.0f, low2 = 0.0f;
    int decimation = 0;
    for (int i = (int) buffer.size() - count; i < (int) buffer.size(); ++i)
    {
        const float sample = buffer[(size_t) i];
        if (! std::isfinite (sample)) return;
        low1 += alpha * (sample - low1);
        low2 += alpha * (low1 - low2);
        if (++decimation == step) { analysisBuffer.push_back (low2); decimation = 0; }
    }
    const int N = (int) analysisBuffer.size();
    if (N < 256) return;

    // remove DC and reject silence
    double mean = 0.0;
    for (int i = 0; i < N; ++i) mean += analysisBuffer[(size_t) i];
    mean /= N;
    double energy = 0.0;
    for (int i = 0; i < N; ++i) { const double v = analysisBuffer[(size_t) i] - mean; energy += v * v; }
    const double rms = std::sqrt (energy / N);
    if (rms < 0.0016) return;

    // Constant-length differences avoid a bias toward longer lags. The bass
    // range includes a flat B0, rather than reporting its octave above.
    const int maxLag = juce::jmin ((int) difference.size() - 1, N / 2, (int) (sr / (bass ? 25.0 : 65.0)));
    const int minLag = juce::jmax (2, (int) (sr / (bass ? 400.0 : 1100.0)));
    if (maxLag <= minLag + 2) return;
    const int W = N - maxLag;   // difference-window length

    auto& d = difference;
    auto& cm = normalisedDifference;
    cm[0] = 1.0;

    for (int tau = 1; tau <= maxLag; ++tau)
    {
        double s = 0.0;
        const float* x = analysisBuffer.data();
        for (int j = 0; j < W; ++j)
        {
            const double diff = (double) x[j] - (double) x[j + tau];
            s += diff * diff;
        }
        d[(size_t) tau] = s;
    }

    double running = 0.0;
    for (int tau = 1; tau <= maxLag; ++tau)
    {
        running += d[(size_t) tau];
        cm[(size_t) tau] = running > 0.0 ? d[(size_t) tau] * (double) tau / running : 1.0;
    }

    // absolute threshold: first dip below THRESH, then descend to its local minimum
    const double THRESH = 0.14;
    int tau = -1;
    for (int t = minLag; t < maxLag; ++t)
    {
        if (cm[(size_t) t] < THRESH)
        {
            while (t + 1 <= maxLag && cm[(size_t) (t + 1)] < cm[(size_t) t]) ++t;
            tau = t; break;
        }
    }
    if (tau < 0)   // nothing crossed the threshold: fall back to the global minimum
    {
        double bestv = 1e18; int bestt = -1;
        for (int t = minLag; t <= maxLag; ++t)
            if (cm[(size_t) t] < bestv) { bestv = cm[(size_t) t]; bestt = t; }
        if (bestt < 0 || bestv > 0.25) return;   // noise must not look like a tuned string
        tau = bestt;
    }

    // parabolic interpolation around the chosen lag for sub-sample precision
    double period = tau;
    if (tau > minLag && tau < maxLag)
    {
        const double a = cm[(size_t) (tau - 1)];
        const double b = cm[(size_t) tau];
        const double c = cm[(size_t) (tau + 1)];
        const double denom = (a - 2.0 * b + c);
        if (std::abs (denom) > 1e-12)
            period = (double) tau + 0.5 * (a - c) / denom;
    }
    if (period < 1.0) return;

    freq = (float) (sr / period);
    pitchConf = (float) juce::jlimit (0.0, 1.0, 1.0 - cm[(size_t) tau]);

    const float refHz = proc.apvts.getRawParameterValue ("refpitch")->load();
    const double midi = 69.0 + 12.0 * std::log2 (freq / refHz);
    const int nearest = (int) std::lround (midi);
    int target = nearest;
    if (isInstrumentMode())
    {
        detectedString = guitarString;
        if (detectedString == 0)
        {
            double nearestDistance = 1.0e9;
            for (int i = 0; i < stringCount(); ++i)
            {
                const double distance = std::abs (midi - stringNote (i));
                if (distance < nearestDistance) { nearestDistance = distance; detectedString = i + 1; }
            }
        }
        target = stringNote (detectedString - 1);
    }
    cents = (float) ((midi - target) * 100.0);
    lastMidi = nearest;
    hasPitch = true;

    // ---- vocal-range capture: only extend on a stably HELD, confident note ----
    // A note must be the same for several consecutive frames and sit inside the
    // plausible sung band; this blocks single-frame octave/harmonic glitches from
    // stretching the measured range.
    if (rangeChecking && ! isInstrumentMode())
    {
        const bool trustworthy = pitchConf > 0.55f
                              && nearest >= kRangeLoMidi && nearest <= kRangeHiMidi;
        if (trustworthy)
        {
            if (nearest == rangeCand) ++rangeCandCount;
            else { rangeCand = nearest; rangeCandCount = 1; }

            if (rangeCandCount >= 3)   // ~100 ms held at 30 Hz -> accept
            {
                rangeLo = juce::jmin (rangeLo, nearest);
                rangeHi = juce::jmax (rangeHi, nearest);
            }
        }
        else { rangeCand = -1; rangeCandCount = 0; }
    }
}

void VocalTuner::updatePitchDisplay()
{
    if (! hasPitch)
    {
        pitchStable = false;
        recentCount = recentPosition = pendingCount = 0;
        if (hold > 0) --hold;
        return;
    }

    const int target = isInstrumentMode() ? stringNote (detectedString - 1) : lastMidi;
    if (target != pendingMidi) { pendingMidi = target; pendingCount = 1; }
    else ++pendingCount;
    if (hold > 0 && displayMidi != target && pendingCount < 2)
    {
        // A single octave/adjacent-note mistake must not send the needle and
        // the large note label jumping to a different string.
        pitchStable = false;
        recentCount = recentPosition = 0;
        return;
    }
    if (hold == 0 || displayMidi != target)
    {
        recentCount = recentPosition = 0;
        dispCents = cents;
        dispFreq = freq;
        displayMidi = target;
        noteName = juce::String (kNoteNames[((target % 12) + 12) % 12]) + juce::String (target / 12 - 1);
    }
    recentCents[(size_t) recentPosition] = cents;
    recentPosition = (recentPosition + 1) % (int) recentCents.size();
    recentCount = juce::jmin (recentCount + 1, (int) recentCents.size());
    auto sorted = recentCents;
    std::sort (sorted.begin(), sorted.begin() + recentCount);
    const float median = sorted[(size_t) (recentCount / 2)];
    const float spread = sorted[(size_t) (recentCount - 1)] - sorted[0];
    pitchStable = recentCount >= 3 && spread <= 8.0f && pitchConf >= 0.78f;
    // v8.3.0: 30-45Hz で指と声に即座に吸いつく滑らかな応答係数へ刷新（軽量化モード時のモタつき・固まり解消）
    dispCents += (median - dispCents) * 0.36f;
    dispFreq += (freq - dispFreq) * 0.36f;
    hold = 16;
}

void VocalTuner::timerCallback()
{
    // Hidden overview/advanced panels must not keep running YIN and repainting.
    if (detachedFromProc || ! isShowing()) return;
    // The overview and its enlarged tuner share the same choice. Preserve it
    // when the popup or the entire editor is reopened, including saved sessions.
    const int savedMode = juce::jlimit (0, 3, (int) proc.getUiStateProperty ("ui_tuner_mode", tuningMode));
    const int savedString = (int) proc.getUiStateProperty ("ui_tuner_string", guitarString);
    if (savedMode != tuningMode) setTuningMode (savedMode);
    if (savedString != guitarString) setGuitarString (savedString);
    if (proc.getInputLevel() >= 0.0003f)
        analyse();
    else
        hasPitch = false;

    // v1.6.0 gear meter: rotation speed follows the output level (near-still
    // when silent, lively while singing), like a living wound-up movement.
    {
        const juce::uint32 now = juce::Time::getMillisecondCounter();
        const float dt = gearLastMs == 0 ? 0.033f
                                         : juce::jlimit (0.0f, 0.06f, (float) (now - gearLastMs) * 0.001f);
        gearLastMs = now;
        const float lvl = juce::jlimit (0.0f, 1.0f, dispOut * 1.6f);
        if (lvl > 0.005f)
            gearAngle = std::fmod (gearAngle + dt * (18.0f + 560.0f * lvl), 360.0f);
    }


    updatePitchDisplay();

    // advance scrolling pitch history (newest sample stored at histPos)
    histCents[histPos] = juce::jlimit (-50.0f, 50.0f, dispCents);
    histValid[histPos] = hasPitch;
    histMidi [histPos] = hasPitch ? lastMidi : -1;
    histPos = (histPos + 1) % histLen;
    if (hasPitch)
        activeHistFrames = 15;

    dispIn  += (proc.getInputLevel()      - dispIn)  * 0.25f;
    dispOut += (proc.getOutputLevel()     - dispOut) * 0.25f;
    dispGR  += (proc.getGainReductionDb() - dispGR)  * 0.25f;
    dispDS  += (proc.getDeEssActivity()   - dispDS)  * 0.30f;
    dispDN  += (proc.getDenoiseActivity() - dispDN)  * 0.30f;

    const int apvtsHz = (int) std::round (proc.apvts.getRawParameterValue ("refpitch")->load());
    if (refPitchBox.getSelectedId() != apvtsHz)
        refPitchBox.setSelectedId (apvtsHz, juce::dontSendNotification);

    const auto rWant = rangeChecking ? language->range_stop() : language->range_label();
    if (rangeButton.getButtonText() != rWant)
        rangeButton.setButtonText (rWant);
    const auto rColWant = rangeChecking ? Palette::salmon : Palette::track.withAlpha (0.5f);
    if (rangeButton.findColour (juce::TextButton::buttonColourId) != rColWant)
        rangeButton.setColour (juce::TextButton::buttonColourId, rColWant);

    const bool activeNow = hasPitch || hold > 0 || activeHistFrames > 0 || rangeChecking
                        || dispIn > 0.001f || dispOut > 0.001f || dispGR > 0.02f
                        || dispDS > 0.01f  || dispDN > 0.01f
                        || proc.getInputLevel() > 0.0004f || proc.getOutputLevel() > 0.0004f;
    if (activeNow)
    {
        if (activeHistFrames > 0) --activeHistFrames;
        idlePainted = false;
        repaint();
    }
    else if (! idlePainted)
    {
        dispIn = dispOut = dispGR = dispDS = dispDN = 0.0f;
        idlePainted = true;
        repaint();
    }
}

void VocalTuner::paint (juce::Graphics& g)
{
    const auto full = getLocalBounds().toFloat();
    const bool lightTheme = Palette::panel.getPerceivedBrightness() > 0.55f;
    if (lightTheme)
    {
        g.setGradientFill (juce::ColourGradient (Palette::panel, 0.0f, full.getY(),
                                                 Palette::panel2.interpolatedWith (Palette::panel, 0.45f), 0.0f, full.getBottom(), false));
        g.fillRoundedRectangle (full, 14.0f);
        g.setColour (Palette::panelLn.darker (0.08f));
        g.drawRoundedRectangle (full.reduced (0.8f), 14.0f, 1.5f);
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.drawRoundedRectangle (full.reduced (2.4f), 12.5f, 1.0f);
    }
    else if (GzzioLnF::isKnobInnerArtEnabled() && (GzzioLnF::getKnobStyle() == 6 || (GzzioLnF::getKnobStyle() == 0 && Palette::currentTheme == 0)) && GzzioLnF::getAccessMode() == 0)
    {
        const bool isMidnight = (GzzioLnF::getKnobStyle() == 0 && Palette::currentTheme == 0);
        const auto topCol = isMidnight ? juce::Colour (0xff071028).withAlpha (0.88f) : Palette::panel.withAlpha (0.50f);
        const auto botCol = isMidnight ? juce::Colour (0xff030714).withAlpha (0.93f) : Palette::mirrorBot.withAlpha (0.58f);
        g.setGradientFill (juce::ColourGradient (topCol, 0.0f, full.getY(),
                                                 botCol, 0.0f, full.getBottom(), false));
        g.fillRoundedRectangle (full, 14.0f);
        if (isMidnight)
        {
            juce::Path tClip;
            tClip.addRoundedRectangle (full.reduced (1.2f), 13.0f);
            juce::Graphics::ScopedSaveState cs (g);
            g.reduceClipRegion (tClip);
            g.setGradientFill (juce::ColourGradient (Palette::green.withAlpha (0.18f), full.getX() + full.getWidth() * 0.25f, full.getBottom(),
                                                     Palette::green.withAlpha (0.0f),  full.getX() + full.getWidth() * 0.25f, full.getBottom() - 48.0f, false));
            g.fillRect (full.withTop (full.getBottom() - 50.0f));
            const float fx = full.getRight() - 68.0f, fy = full.getY() + 48.0f;
            g.setGradientFill (juce::ColourGradient (Palette::yellow.withAlpha (0.20f), fx, fy,
                                                     Palette::yellow.withAlpha (0.0f),  fx + 38.0f, fy, true));
            g.fillEllipse (fx - 38.0f, fy - 38.0f, 76.0f, 76.0f);
        }
        else
        {
            g.setGradientFill (juce::ColourGradient (Palette::yellow.withAlpha (0.14f), full.getCentreX(), full.getBottom(),
                                                     Palette::yellow.withAlpha (0.0f),  full.getCentreX(), full.getY() + full.getHeight() * 0.45f, false));
            g.fillRoundedRectangle (full, 14.0f);
        }
        g.setColour (Palette::metalHi.withAlpha (0.30f));
        g.drawRoundedRectangle (full.reduced (2.0f), 12.5f, 1.0f);
        g.setColour (Palette::metalMid.interpolatedWith (isMidnight ? Palette::green : Palette::blue, 0.38f).withAlpha (0.78f));
        g.drawRoundedRectangle (full.reduced (0.5f), 14.0f, 1.35f);
    }
    else
    {
        const float tRad = GzzioLnF::isKnobInnerArtEnabled() ? 14.0f : 11.0f;
        if (! lightTheme && GzzioLnF::getAccessMode() != 3)
        {
            g.setGradientFill (juce::ColourGradient (Palette::panel.brighter (0.02f), 0.0f, full.getY(),
                                                     Palette::panel.darker   (0.03f), 0.0f, full.getBottom(), false));
        }
        else
        {
            g.setColour (Palette::panel);
        }
        g.fillRoundedRectangle (full, tRad);
        if (! lightTheme && GzzioLnF::getAccessMode() == 0)
        {
            g.setColour (juce::Colours::white.withAlpha (0.04f));
            g.fillRect (full.reduced (12.0f, 0.0f).withHeight (1.0f).translated (0.0f, 1.0f));
        }
        g.setColour (Palette::panelLn);
        g.drawRoundedRectangle (full.reduced (0.5f), tRad, 1.0f);
    }

    float fs = 1.0f;
    if (auto* look = dynamic_cast<GzzioLnF*> (&getLookAndFeel()))
        fs = juce::jlimit (1.0f, 1.5f, look->getFontScale());
    auto font = [fs] (float size, bool bold = false)
    {
        return GzzioLnF::uiFont (size * (0.85f + fs * 0.15f), bold);
    };
    if (hold <= 0 && proc.getInputLevel() > 0.005f)
    {
        for (int i = 0; i < 4; ++i)
        {
            analyse();
            updatePitchDisplay();
        }
        dispIn  = proc.getInputLevel();
        dispOut = proc.getOutputLevel();
    }
    const auto secondary = Palette::accentOn (Palette::inkSoft, Palette::panel);
    const bool show = hold > 0;
    const bool inTune = displayInTune();
    const auto stateColour = Palette::accentOn (inTune ? Palette::green : Palette::yellowDk, Palette::panel);
    if (GzzioLnF::getKnobStyle() == 8)
    {
        // 🕰️ v1.0.0 TUNER & METER 1段横長バー再現 (v1.0.0_initial.png 完全一致)
        g.setColour (Palette::yellow);
        g.fillRoundedRectangle (12.0f, 10.0f, 3.5f, 15.0f, 1.5f);
        g.setColour (Palette::ink);
        g.setFont (font (13.0f, true));
        g.drawText ("TUNER & METER", 22, 8, 130, 20, juce::Justification::centredLeft);

        juce::Rectangle<float> noteBox (160.0f, 14.0f, 128.0f, full.getHeight() - 28.0f);
        g.setColour (Palette::panel2);
        g.fillRoundedRectangle (noteBox, 8.0f);
        g.setColour (Palette::panelLn);
        g.drawRoundedRectangle (noteBox, 8.0f, 1.0f);
        g.setColour (show ? stateColour : secondary);
        g.setFont (font (24.0f, true));
        g.drawText (show ? noteName : juce::String ("--"), noteBox.withTrimmedBottom (18.0f).toNearestInt(), juce::Justification::centred);
        g.setColour (secondary);
        g.setFont (font (11.5f, false));
        g.drawText (show ? (juce::String (dispFreq, 1) + " Hz") : "440 Hz",
                    noteBox.withTrimmedTop (noteBox.getHeight() - 22.0f).toNearestInt(), juce::Justification::centred);

        juce::Rectangle<float> cBar (312.0f, full.getHeight() * 0.52f - 4.0f, full.getWidth() - 640.0f, 8.0f);
        g.setColour (Palette::track);
        g.fillRoundedRectangle (cBar, 4.0f);
        g.setColour (secondary);
        g.setFont (font (11.0f, false));
        g.drawText ("-50", (int) cBar.getX(), (int) cBar.getY() - 18, 36, 16, juce::Justification::centredLeft);
        g.drawText ("0",   (int) cBar.getCentreX() - 18, (int) cBar.getY() - 18, 36, 16, juce::Justification::centred);
        g.drawText ("+50", (int) cBar.getRight() - 36, (int) cBar.getY() - 18, 36, 16, juce::Justification::centredRight);
        const float cx = cBar.getCentreX() + (show ? juce::jlimit (-1.0f, 1.0f, dispCents / 50.0f) * (cBar.getWidth() * 0.48f) : 0.0f);
        g.setColour (show ? stateColour : Palette::green);
        g.fillEllipse (cx - 6.0f, cBar.getCentreY() - 6.0f, 12.0f, 12.0f);

        const float mx = full.getWidth() - 296.0f;
        const float mw = 272.0f;
        auto drawV10Meter = [&] (const char* lbl, float yM, float val)
        {
            g.setColour (secondary);
            g.setFont (font (11.5f, true));
            g.drawText (lbl, (int) mx, (int) yM - 2, 34, 16, juce::Justification::centredLeft);
            juce::Rectangle<float> tr (mx + 38.0f, yM + 2.0f, mw - 38.0f, 8.0f);
            g.setColour (Palette::track);
            g.fillRoundedRectangle (tr, 4.0f);
            const float db = juce::Decibels::gainToDecibels (val, -60.0f);
            const float norm = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
            g.setColour (Palette::green);
            g.fillRoundedRectangle (tr.withWidth (tr.getWidth() * norm), 4.0f);
        };
        drawV10Meter ("IN",  24.0f, dispIn);
        drawV10Meter ("OUT", 50.0f, dispOut);
        return;
    }
    auto body = full.reduced (12.0f).withTrimmedTop ((float) controlHeight() - 4.0f);
    if (body.getHeight() < 45.0f) return;

    // Meter labels occupy their own bottom row. They never reduce the main
    // note to a tiny caption, and never sit behind a pitch trace.
    auto meters = body.getHeight() >= 135.0f ? body.removeFromBottom (30.0f)
                                           : juce::Rectangle<float>();
    auto gauge = body.getHeight() >= 103.0f ? body.removeFromBottom (38.0f)
                                          : juce::Rectangle<float>();
    auto history = juce::Rectangle<float>();
    auto reading = body;
    if (reading.getWidth() >= 680.0f)
    {
        history = reading.removeFromRight (reading.getWidth() - 390.0f).reduced (8.0f, 4.0f);
        reading.removeFromRight (12.0f);
    }
    else if (reading.getHeight() >= 132.0f)
        history = reading.removeFromBottom (reading.getHeight() - 84.0f).reduced (0.0f, 5.0f);

    const float noteWidth = juce::jlimit (95.0f, 128.0f, reading.getWidth() * 0.30f);
    auto note = reading.removeFromLeft (noteWidth).reduced (0.0f, 3.0f);
    {
        // ★ ダーククリスタル・ストロボピッチダイヤル窓（既定プロスタジオ時は静謐なリセストOLED窓）
        const bool isScenic = (GzzioLnF::isKnobInnerArtEnabled() && GzzioLnF::getKnobStyle() == 6);
        const bool isMidnight = (GzzioLnF::isKnobInnerArtEnabled() && GzzioLnF::getKnobStyle() == 0 && GzzioLnF::getAccessMode() == 0 && ! lightTheme);
        if (isMidnight)
        {
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff081430).withAlpha (0.94f), note.getX(), note.getY(),
                                                     juce::Colour (0xff030714).withAlpha (0.97f), note.getX(), note.getBottom(), false));
            g.fillRoundedRectangle (note, 11.0f);
            const juce::Colour tuneGlow = inTune ? Palette::green.interpolatedWith (Palette::yellow, 0.46f) : Palette::yellow;
            const float ncx = note.getCentreX(), ncy = note.getCentreY() - 2.0f;
            g.setGradientFill (juce::ColourGradient (tuneGlow.withAlpha (0.28f), ncx, ncy,
                                                     tuneGlow.withAlpha (0.0f),  ncx + note.getWidth() * 0.48f, ncy, true));
            g.fillRoundedRectangle (note, 11.0f);
            for (int rIdx = 0; rIdx < 16; ++rIdx)
            {
                const float ra = (float) rIdx * juce::MathConstants<float>::twoPi / 16.0f + 0.15f;
                const float rl = note.getHeight() * ((rIdx % 2 == 0) ? 0.38f : 0.24f);
                g.setGradientFill (juce::ColourGradient (Palette::metalHi.withAlpha (0.36f), ncx + std::cos (ra) * 6.0f, ncy + std::sin (ra) * 6.0f,
                                                         tuneGlow.withAlpha (0.0f),          ncx + std::cos (ra) * rl,   ncy + std::sin (ra) * rl, false));
                g.drawLine (ncx + std::cos (ra) * 6.0f, ncy + std::sin (ra) * 6.0f,
                            ncx + std::cos (ra) * rl,   ncy + std::sin (ra) * rl, (rIdx % 2 == 0) ? 0.95f : 0.65f);
            }
        }
        else
        {
            g.setGradientFill (juce::ColourGradient (
                inTune ? Palette::green.withAlpha (0.24f)
                       : (lightTheme ? Palette::panel2 : Palette::bgBot.withAlpha (0.86f)),
                note.getX(), note.getY(),
                inTune ? Palette::green.darker (0.35f).withAlpha (0.20f)
                       : (lightTheme ? Palette::panel.darker (0.04f) : Palette::bgTop.withAlpha (0.90f)),
                note.getX(), note.getBottom(), false));
            g.fillRoundedRectangle (note, 10.0f);
        }

        // 上部の半円ストロボ・ピッチアーク目盛り
        const float arcCx = note.getCentreX();
        const float arcCy = note.getY() + note.getHeight() * 0.56f;
        const float arcR  = juce::jmin (note.getWidth() * 0.42f, note.getHeight() * 0.44f);
        if (arcR >= 18.0f)
        {
            juce::Path bgArc;
            bgArc.addCentredArc (arcCx, arcCy, arcR, arcR, 0.0f, -1.25f, 1.25f, true);
            g.setColour (Palette::track.withAlpha (0.65f));
            g.strokePath (bgArc, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            for (int t = -6; t <= 6; ++t)
            {
                const float ta = (float) t / 6.0f * 1.22f;
                const bool isZero = (t == 0);
                const float r0 = arcR + (isZero ? 2.0f : 2.5f);
                const float r1 = arcR + (isZero ? 6.2f : 4.6f);
                g.setColour (isZero ? (isMidnight ? Palette::yellow : Palette::green) : Palette::inkSoft.withAlpha (0.45f));
                g.drawLine (arcCx + r0 * std::sin (ta), arcCy - r0 * std::cos (ta),
                            arcCx + r1 * std::sin (ta), arcCy - r1 * std::cos (ta),
                            isZero ? 1.8f : 1.0f);
            }
            if (show)
            {
                const float cAng = juce::jlimit (-1.22f, 1.22f, (dispCents / 50.0f) * 1.22f);
                juce::Path actArc;
                actArc.addCentredArc (arcCx, arcCy, arcR, arcR, 0.0f, juce::jmin (0.0f, cAng), juce::jmax (0.0f, cAng), true);
                g.setColour (stateColour);
                g.strokePath (actArc, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }

        // 上縁ガラスのスペキュラ反射帯
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (lightTheme ? 0.55f : 0.18f), note.getX(), note.getY() + 1.0f,
                                                 juce::Colours::transparentWhite, note.getX(), note.getY() + 16.0f, false));
        g.fillRoundedRectangle (note.reduced (2.0f, 1.0f).withHeight (14.0f), 9.0f);

        g.setColour (isMidnight ? Palette::metalMid.interpolatedWith (inTune ? Palette::green : Palette::yellow, 0.42f).withAlpha (0.88f)
                                : (inTune ? Palette::green : (isScenic ? Palette::metalMid.withAlpha (0.78f) : Palette::panelLn.brighter (0.15f))));
        g.drawRoundedRectangle (note.reduced (0.5f), 11.0f, inTune ? 1.6f : 1.2f);
    }
    auto noteText = note.withTrimmedBottom (21.0f);
    g.setColour (Palette::ink);
    g.setFont (font (juce::jlimit (28.0f, 48.0f, noteText.getHeight() * 0.72f), true));
    g.drawText (show ? noteName : juce::String ("--"), noteText, juce::Justification::centred);
    g.setColour (Palette::accentOn (secondary, Palette::panel2));
    g.setFont (font (16.0f));
    g.drawText (show ? juce::String (dispFreq, 1) + " Hz" : language->T ("入力待ち", "Listening"),
                note.removeFromBottom (22.0f), juce::Justification::centred);

    reading.removeFromLeft (14.0f);

    // ★ 下段に「7白鍵 (C D E F G A B) ＋ 5黒鍵ジュエル」のシンセサイザー・クロマチックネオン鍵盤を描画
    const int activePc = show && displayMidi >= 0 ? (((displayMidi % 12) + 12) % 12) : 9;
    if (reading.getWidth() >= 190.0f && reading.getHeight() >= 54.0f)
    {
        auto keyStrip = reading.removeFromBottom (20.0f).reduced (0.0f, 1.0f);
        const float kw = keyStrip.getWidth() / 7.0f;
        static const int kWhitePc[7] = { 0, 2, 4, 5, 7, 9, 11 };
        static const char* const kWhiteName[7] = { "C", "D", "E", "F", "G", "A", "B" };
        g.setFont (GzzioLnF::uiFont (14.0f, true));
        for (int w = 0; w < 7; ++w)
        {
            const int pc = kWhitePc[w];
            const juce::Rectangle<float> kr (keyStrip.getX() + (float) w * kw + 1.2f,
                                             keyStrip.getY(),
                                             juce::jmax (14.0f, kw - 2.4f),
                                             keyStrip.getHeight());
            const bool isCurrent = show && (pc == activePc);
            const bool isRefA    = (! show) && (pc == 9);
            const bool isMidKey  = (GzzioLnF::isKnobInnerArtEnabled() && GzzioLnF::getKnobStyle() == 0 && Palette::currentTheme == 0 && GzzioLnF::getAccessMode() == 0 && ! lightTheme);
            const juce::Colour kCol = isCurrent ? (isMidKey ? Palette::yellow : (inTune ? Palette::green : Palette::yellow))
                                    : isRefA    ? (lightTheme ? Palette::green.interpolatedWith (Palette::panel, 0.68f)
                                                              : (GzzioLnF::isKnobInnerArtEnabled() ? Palette::ice.withAlpha (0.38f) : Palette::blue.withAlpha (0.20f)))
                                    : lightTheme ? Palette::panel.brighter (0.04f)
                                                 : Palette::bgBot.withAlpha (0.76f);
            g.setColour (kCol);
            g.fillRoundedRectangle (kr, 3.5f);
            g.setColour (isCurrent ? (lightTheme ? Palette::ink : juce::Colours::white)
                                   : (lightTheme ? Palette::panelLn.darker (0.18f) : Palette::panelLn.withAlpha (0.72f)));
            g.drawRoundedRectangle (kr, 3.5f, isCurrent ? 1.4f : 0.9f);
            g.setColour (isCurrent ? (lightTheme ? Palette::readableOn (kCol) : juce::Colour (0xff061018))
                                   : Palette::ink.withAlpha (0.92f));
            g.drawText (kWhiteName[w], kr.toNearestInt(), juce::Justification::centred, false);
        }
        // 白鍵の境界上部に5つの黒鍵（シャープ音: C#, D#, F#, G#, A#）のジュエルLEDを配置
        static const int kBlackAfterWhite[5] = { 0, 1, 3, 4, 5 };
        static const int kBlackPc[5]         = { 1, 3, 6, 8, 10 };
        for (int b = 0; b < 5; ++b)
        {
            const int pc = kBlackPc[b];
            const bool isCurrent = show && (pc == activePc);
            const float bx = keyStrip.getX() + (float) (kBlackAfterWhite[b] + 1) * kw;
            const juce::Rectangle<float> br (bx - 3.5f, keyStrip.getY() - 1.0f, 7.0f, 6.5f);
            g.setColour (isCurrent ? (inTune ? Palette::green : Palette::yellow)
                                   : (lightTheme ? Palette::ink.withAlpha (0.72f) : Palette::panel2.brighter (0.25f)));
            g.fillRoundedRectangle (br, 2.0f);
            g.setColour (isCurrent ? juce::Colours::white : (lightTheme ? Palette::panel : Palette::metalMid.withAlpha (0.85f)));
            g.drawRoundedRectangle (br, 2.0f, 0.9f);
        }
    }

    auto status = reading.removeFromTop (juce::jmin (26.0f, reading.getHeight() * 0.48f));
    juce::String state = ! show ? (isInstrumentMode() ? language->T ("1本ずつ鳴らす", "Play one string") : language->T ("声を出してください", "Sing a note"))
                       : ! hasPitch ? language->T ("もう一度鳴らす", "Play again")
                       : ! pitchStable ? language->T ("音の安定を待っています", "Waiting for a steady note")
                       : inTune ? language->T ("ぴったり・安定", "In tune / stable")
                       : dispCents < 0.0f ? language->T ("低い  ↑ 上げる", "Flat  /  tune up") : language->T ("高い  ↓ 下げる", "Sharp  /  tune down");
    g.setColour (hasPitch ? stateColour : secondary);
    g.setFont (font (pitchStable ? 20.0f : 18.0f, true));
    g.drawText (state, status, juce::Justification::centredLeft);
    auto amount = reading.removeFromTop (juce::jmin (26.0f, reading.getHeight()));
    g.setColour (Palette::ink);
    g.setFont (font (20.0f, true));
    g.drawText (show ? ((dispCents >= 0 ? "+" : "") + juce::String (juce::roundToInt (dispCents))
                        + language->T (" セント", " cents"))
                    : (isInstrumentMode() ? language->T ("標準チューニング", "Standard tuning") : language->T ("補正前の音程", "Input pitch")),
                amount, juce::Justification::centredLeft);
    if (reading.getHeight() >= 16.0f)
    {
        juce::String detail = language->T ("中央が正しい音程", "Aim for the centre");
        if (isInstrumentMode())
        {
            const int s = guitarString != 0 ? guitarString : (show ? detectedString : 0);
            if (s > 0)
            {
                const int midi = stringNote (s - 1);
                detail = juce::String (stringCount() + 1 - s) + language->T ("弦  目標 ", " string  /  target ")
                       + kNoteNames[midi % 12] + juce::String (midi / 12 - 1);
            }
            else detail = language->T ("開放弦を1本ずつ鳴らす", "Play one open string at a time");
        }
        else if (rangeChecking || rangeHi >= 0)
            detail = rangeChecking ? language->range_capturing() : rangeResultText();
        g.setColour (secondary);
        g.setFont (font (15.0f));
        g.drawText (detail, reading, juce::Justification::centredLeft);
    }

    if (! gauge.isEmpty())
    {
        // ★ 31セグメント・バイディレクショナル・ストロボLEDセントゲージ (-50c .. 0 .. +50c)
        auto labels = gauge.removeFromTop (20.0f);
        g.setColour (secondary);
        g.setFont (font (16.0f, true));
        g.drawText (language->T ("低い  −50", "Flat  -50"), labels.removeFromLeft (116.0f), juce::Justification::centredLeft);
        g.drawText (language->T ("+50  高い", "+50  Sharp"), labels.removeFromRight (116.0f), juce::Justification::centredRight);
        g.drawText ("0", labels, juce::Justification::centred);
        auto track = gauge.reduced (8.0f, 3.5f);
        g.setColour (lightTheme ? Palette::track.darker (0.06f) : Palette::bgTop.darker (0.48f).withAlpha (0.88f));
        g.fillRoundedRectangle (track, 5.0f);
        g.setColour (Palette::panelLn.withAlpha (0.70f));
        g.drawRoundedRectangle (track.reduced (0.5f), 5.0f, 1.0f);

        const int numSegs = 31;
        const float padX  = 4.0f;
        const float segStep = (track.getWidth() - padX * 2.0f) / (float) numSegs;
        const float segW    = juce::jmax (2.0f, segStep - 1.8f);
        const float normCents = show ? juce::jlimit (-1.0f, 1.0f, dispCents / 50.0f) : 0.0f;
        for (int s = 0; s < numSegs; ++s)
        {
            const float sPos = ((float) s / (float) (numSegs - 1)) * 2.0f - 1.0f; // -1 .. +1
            const bool isCenter = (std::abs (s - numSegs / 2) <= 1);
            const bool isLit = isCenter ? true
                             : (show && ((normCents < 0.0f && sPos >= normCents && sPos <= 0.0f)
                                      || (normCents > 0.0f && sPos <= normCents && sPos >= 0.0f)));
            const juce::Colour segCol = isCenter ? Palette::green
                                      : (std::abs (sPos) > 0.65f ? Palette::salmon : Palette::ice);
            g.setColour (isLit ? segCol.withAlpha (isCenter && ! show ? 0.68f : 0.95f)
                               : segCol.withAlpha (0.16f));
            g.fillRoundedRectangle (track.getX() + padX + (float) s * segStep, track.getY() + 2.0f,
                                    segW, track.getHeight() - 4.0f, 1.5f);
        }

        g.setColour (Palette::ink);
        g.drawVerticalLine ((int) track.getCentreX(), track.getY() - 3.0f, track.getBottom() + 3.0f);
        if (show)
        {
            const float x = track.getCentreX() + juce::jlimit (-50.0f, 50.0f, dispCents) / 100.0f * track.getWidth();
            g.setColour (hasPitch ? stateColour : secondary);
            g.fillEllipse (x - 6.5f, track.getCentreY() - 6.5f, 13.0f, 13.0f);
            g.setColour (juce::Colours::white.withAlpha (0.90f));
            g.fillEllipse (x - 2.5f, track.getCentreY() - 2.5f, 5.0f, 5.0f);
            g.setColour (Palette::ink);
            g.drawEllipse (x - 6.5f, track.getCentreY() - 6.5f, 13.0f, 13.0f, 1.4f);
        }
    }

    if (history.getWidth() > 150.0f && history.getHeight() >= 40.0f)
    {
        g.setColour (Palette::bgBot);
        g.fillRoundedRectangle (history, 8.0f);
        const bool notes = railMode && ! isInstrumentMode();
        auto plot = history.reduced (8.0f);
        auto axis = plot.removeFromLeft (76.0f);
        if (plot.getHeight() > 24.0f)
        {
            int low = 60, high = 72;
            if (notes && show) { low = lastMidi - 6; high = lastMidi + 6; }
            const auto yFor = [&] (float v)
            {
                return notes ? plot.getBottom() - (v - low) / (high - low) * plot.getHeight()
                             : plot.getCentreY() - v / 50.0f * plot.getHeight() * 0.5f;
            };
            g.setFont (font (15.0f, true));
            g.setColour (Palette::accentOn (secondary, Palette::bgBot));
            if (notes)
            {
                for (int i = 0; i < 3; ++i)
                {
                    const int midi = high - i * 6;
                    const auto label = juce::String (kNoteNames[midi % 12]) + juce::String (midi / 12 - 1);
                    const float y = axis.getY() + (axis.getHeight() - 19.0f) * i * 0.5f;
                    g.drawText (label, juce::Rectangle<float> (axis.getX(), y, axis.getWidth() - 8.0f, 19.0f), juce::Justification::centredRight);
                }
            }
            else
            {
                g.drawText (language->T ("高い", "Sharp"), axis.withHeight (19.0f), juce::Justification::centredRight);
                g.drawText (language->T ("低い", "Flat"), axis.withHeight (19.0f).withY (axis.getBottom() - 19.0f), juce::Justification::centredRight);
            }
            g.setColour (Palette::panelLn);
            g.drawHorizontalLine ((int) plot.getCentreY(), plot.getX(), plot.getRight());
            juce::Graphics::ScopedSaveState clip (g);
            g.reduceClipRegion (plot.toNearestInt());
            float px = 0.0f, py = 0.0f;
            bool previous = false;
            for (int i = 0; i < histLen; ++i)
            {
                const int index = (histPos + i) % histLen;
                if (! histValid[index]) { previous = false; continue; }
                const float x = plot.getX() + plot.getWidth() * i / (histLen - 1);
                const float value = notes ? (float) histMidi[index] + histCents[index] * 0.01f
                                          : juce::jlimit (-50.0f, 50.0f, histCents[index]);
                const float y = yFor (value);
                if (previous)
                {
                    const auto colour = Palette::accentOn (std::abs (histCents[index]) <= 5.0f ? Palette::green : Palette::yellowDk, Palette::bgBot);
                    g.setColour (colour.withAlpha (0.35f + 0.65f * i / (histLen - 1)));
                    g.drawLine (px, py, x, y, 2.2f);
                }
                px = x; py = y; previous = true;
            }
        }
    }

    if (! meters.isEmpty())
    {
        struct Meter { const char* name; float value; };
        const auto level = [] (float v) { return juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (v, -60.0f) + 60.0f) / 60.0f); };
        const Meter values[] = { { "入力", level (dispIn) }, { "出力", level (dispOut) },
                                 { "圧縮", -dispGR / 18.0f }, { "歯擦音", dispDS }, { "ノイズ", dispDN } };
        const int numMeters = meters.getWidth() >= 640.0f ? 5 : 2;
        const float width = meters.getWidth() / numMeters;
        for (int i = 0; i < numMeters; ++i)
        {
            auto cell = meters.removeFromLeft (width).reduced (4.0f, 1.0f);
            g.setColour (secondary);
            g.setFont (font (15.0f, true));
            const char* enNames[] = { "In", "Out", "Comp", "De-ess", "Noise" };
            g.drawText (language->T (values[i].name, enNames[i]), cell.removeFromLeft (58.0f), juce::Justification::centredLeft);
            auto track = cell.withHeight (7.0f).withCentre (cell.getCentre());
            g.setColour (Palette::track);
            g.fillRoundedRectangle (track, 3.0f);
            g.setColour (Palette::accentOn (Palette::green, Palette::track));
            g.fillRoundedRectangle (track.withWidth (track.getWidth() * juce::jlimit (0.0f, 1.0f, values[i].value)), 3.0f);
        }
    }
}

void VocalTuner::resized()
{
    if (GzzioLnF::getKnobStyle() == 8)
    {
        tunerModeBox.setBounds (0, 0, 0, 0);
        refPitchBox.setBounds (0, 0, 0, 0);
        guitarStringBox.setBounds (0, 0, 0, 0);
        railToggle.setBounds (0, 0, 0, 0);
        rangeButton.setBounds (0, 0, 0, 0);
        return;
    }
    auto bounds = getLocalBounds().reduced (12, 8);
    const int gap = 8, rowHeight = 36;
    auto row = bounds.removeFromTop (rowHeight);
    if (getWidth() >= 740)
    {
        tunerModeBox.setBounds (row.removeFromLeft (160));
        row.removeFromLeft (gap);
        refPitchBox.setBounds (row.removeFromRight (176));
        row.removeFromRight (gap);
        guitarStringBox.setBounds (row);
        if (! isInstrumentMode())
        {
            const int width = juce::jmin (170, (row.getWidth() - gap) / 2);
            railToggle.setBounds (row.removeFromLeft (width));
            row.removeFromLeft (gap);
            rangeButton.setBounds (row.removeFromLeft (width));
        }
    }
    else
    {
        refPitchBox.setBounds (row.removeFromRight (juce::jmin (190, row.getWidth() / 2)));
        row.removeFromRight (gap);
        tunerModeBox.setBounds (row);
        bounds.removeFromTop (gap);
        row = bounds.removeFromTop (rowHeight);
        guitarStringBox.setBounds (row);
        if (! isInstrumentMode())
        {
            railToggle.setBounds (row.removeFromLeft ((row.getWidth() - gap) / 2));
            row.removeFromLeft (gap);
            rangeButton.setBounds (row);
        }
    }
}

//==============================================================================
// EQ graph
//==============================================================================
void EQGraph::updateSpectrum()
{
    const int N = VocalGzzioProcessor::analyzerSize;
    proc.readAnalyzerBuffer (timeData);

    std::fill (fftData.begin(), fftData.end(), 0.0f);
    std::copy (timeData.begin(), timeData.end(), fftData.begin());
    window.multiplyWithWindowingTable (fftData.data(), (size_t) N);
    fft.performFrequencyOnlyForwardTransform (fftData.data());

    const float norm = 4.0f / (float) N;   // hann coherent gain + bin normalisation (approx)
    float maxDb = -120.0f;
    for (int k = 0; k <= N / 2; ++k)
    {
        const float db = 20.0f * std::log10 (juce::jmax (fftData[(size_t) k] * norm, 1.0e-6f));
        float& s = specDb[(size_t) k];
        s += (db > s ? 0.55f : 0.16f) * (db - s);   // fast rise, slow fall
        if (k > 0 && s > maxDb)
            maxDb = s;
    }
    specQuiet = (maxDb < -79.0f && proc.getInputLevel() < 0.0002f && proc.getOutputLevel() < 0.0002f);
}

void EQGraph::paint (juce::Graphics& g)
{
    auto full = getLocalBounds().toFloat();
    const bool lightTheme = Palette::panel.getPerceivedBrightness() > 0.55f;
    const bool isMidnightEq = (! lightTheme && Palette::currentTheme == 0 && GzzioLnF::getKnobStyle() == 0 && GzzioLnF::getAccessMode() == 0);
    if (isMidnightEq)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff050c20).withAlpha (0.92f), full.getX(), full.getY(),
                                                 juce::Colour (0xff020510).withAlpha (0.96f), full.getX(), full.getBottom(), false));
        g.fillRoundedRectangle (full, 10.0f);
        g.setGradientFill (juce::ColourGradient (Palette::yellow.withAlpha (0.15f), full.getCentreX(), full.getBottom(),
                                                 Palette::yellow.withAlpha (0.0f),  full.getCentreX(), full.getBottom() - 42.0f, false));
        g.fillRoundedRectangle (full, 10.0f);
        g.setColour (Palette::metalMid.interpolatedWith (Palette::yellow, 0.35f).withAlpha (0.64f));
        g.drawRoundedRectangle (full.reduced (0.5f), 10.0f, 1.15f);
    }
    else if (lightTheme)
    {
        g.setGradientFill (juce::ColourGradient (Palette::bgTop, full.getX(), full.getY(),
                                                 Palette::panel2.interpolatedWith (Palette::panel, 0.55f), full.getX(), full.getBottom(), false));
        g.fillRoundedRectangle (full, 10.0f);
        g.setColour (Palette::panelLn.darker (0.14f));
        g.drawRoundedRectangle (full.reduced (0.5f), 10.0f, 1.2f);
    }
    else
    {
        g.setColour (Palette::bgTop);
        g.fillRoundedRectangle (full, 8.0f);
    }

    // inner plot area (leave a margin for axis labels so +18/+12 never truncate)
    plot = full.reduced (10.0f).withTrimmedBottom (18.0f).withTrimmedLeft (26.0f);

    auto lf = GzzioLnF::uiFont;

    // ---- v1.5.0: the grid + axis labels never change at a given size, so they
    //      are rendered once into an image (rebuilt on resize or theme switch). ----
    if (! gridImage.isValid() || cachedGridTheme != Palette::currentTheme || cachedGridAccess != GzzioLnF::getAccessMode())
    {
        cachedGridTheme  = Palette::currentTheme;
        cachedGridAccess = GzzioLnF::getAccessMode();
        gridImage = juce::Image (juce::Image::ARGB,
                                 juce::jmax (1, getWidth()), juce::jmax (1, getHeight()), true);
        juce::Graphics gg (gridImage);

        const auto gridLineCol = lightTheme ? Palette::panelLn.darker (0.18f) : Palette::panelLn;
        const auto axisTextCol = Palette::accentOn (Palette::inkSoft, lightTheme ? Palette::bgTop : juce::Colour (0xff050c20), 4.0f);

        // vertical grid: decade + 1-2-5 log lines
        const float decadeMarks[] = { 20, 30, 50, 100, 200, 300, 500,
                                      1000, 2000, 3000, 5000, 10000, 20000 };
        gg.setFont (lf (14.0f, false));
        for (float hz : decadeMarks)
        {
            const float gx = freqToX (hz);
            const bool major = (hz == 100 || hz == 1000 || hz == 10000);
            gg.setColour (gridLineCol.withAlpha (major ? 0.75f : 0.40f));
            gg.fillRect (gx, plot.getY(), 1.0f, plot.getHeight());
            if (major)
            {
                gg.setColour (axisTextCol.withAlpha (0.95f));
                const juce::String lab = hz >= 1000.0f ? juce::String ((int) (hz / 1000)) + "k"
                                                       : juce::String ((int) hz);
                gg.drawText (lab, juce::Rectangle<float> (gx - 16, plot.getBottom() + 1, 32, 16),
                             juce::Justification::centred);
            }
        }

        // horizontal grid: dB lines at 0 / +-6 / +-12 / +-18
        const bool compactH = (plot.getHeight() < 92.0f);
        for (int db = -18; db <= 18; db += 6)
        {
            const float gy = dbToY ((float) db);
            const bool zero = (db == 0);
            gg.setColour (zero ? gridLineCol.withAlpha (0.92f)
                               : gridLineCol.withAlpha (0.38f));
            gg.fillRect (plot.getX(), gy, plot.getWidth(), zero ? 1.4f : 1.0f);
            if (! compactH || db == -18 || db == 0 || db == 18)
            {
                gg.setColour (axisTextCol.withAlpha (0.92f));
                gg.setFont (lf (14.0f, false));
                gg.drawText ((db > 0 ? "+" : "") + juce::String (db),
                             juce::Rectangle<float> (full.getX() + 1, gy - 8, 25, 16),
                             juce::Justification::centredLeft);
            }
        }
    }
    g.drawImageAt (gridImage, 0, 0);

    double sr = proc.getSampleRate();
    if (sr < 8000.0) sr = 48000.0;

    const int px = juce::jmax (2, (int) plot.getWidth());

    // ---- output spectrum (behind curves): skipped in Lite Mode or when silent for zero FFT/GPU load ----
    if (! liteMode && ! specQuiet)
    {
        if (specDb[10] < -110.0f && proc.getInputLevel() > 0.005f)
            updateSpectrum();

        const float floorDb = -78.0f;
        juce::Path line;
        for (int i = 0; i <= px; ++i)
        {
            const float x   = plot.getX() + (float) i;
            const float hz  = xToFreq (x);
            const float bin = (float) (hz / (sr * 0.5) * (double) (VocalGzzioProcessor::analyzerSize / 2));
            const int   b0  = juce::jlimit (0, (int) specDb.size() - 2, (int) bin);
            const float fr  = juce::jlimit (0.0f, 1.0f, bin - (float) b0);
            const float db  = specDb[(size_t) b0] * (1.0f - fr) + specDb[(size_t) b0 + 1] * fr;
            const float t   = juce::jlimit (0.0f, 1.0f, (db - floorDb) / (0.0f - floorDb));
            const float yy  = plot.getBottom() - t * plot.getHeight();
            if (i == 0) line.startNewSubPath (x, yy); else line.lineTo (x, yy);
        }
        juce::Path fillP (line);
        fillP.lineTo (plot.getRight(), plot.getBottom());
        fillP.lineTo (plot.getX(),     plot.getBottom());
        fillP.closeSubPath();

        if (GzzioLnF::getAccessMode() == 3)
        {
            // ● マット・具体表記スタイル: 5色レインボーの明滅を避け、穏やかな単色マット波形に統一
            g.setColour (Palette::blue.withAlpha (0.22f));
            g.fillPath (fillP);
            g.setColour (Palette::blue.withAlpha (0.85f));
            g.strokePath (line, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
        }
        else
        {
            // v1.4.0 stream-friendly look: rainbow spectrum, warm lows -> cool highs,
            // drawn as soft glow + bright core so it reads well on a capture.
            juce::ColourGradient rain (juce::Colour (0xffff6b5e), plot.getX(),     0.0f,
                                       juce::Colour (0xff8b6bff), plot.getRight(), 0.0f, false);
            rain.addColour (0.30, juce::Colour (0xffffc94d));
            rain.addColour (0.52, juce::Colour (0xff4ade9e));
            rain.addColour (0.75, juce::Colour (0xff58b6ff));

            auto fillGrad = rain; fillGrad.multiplyOpacity (0.28f);
            g.setGradientFill (fillGrad);
            g.fillPath (fillP);

            auto glowGrad = rain; glowGrad.multiplyOpacity (0.32f);
            g.setGradientFill (glowGrad);
            g.strokePath (line, juce::PathStrokeType (4.6f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
            auto coreGrad = rain; coreGrad.multiplyOpacity (0.95f);
            g.setGradientFill (coreGrad);
            g.strokePath (line, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved,
                                                      juce::PathStrokeType::rounded));
        }
    }

    // ---- EQ curves: static corrective chain + current smart-EQ cuts ----
    using Co = juce::dsp::IIR::Coefficients<float>;
    auto pv = [this] (const char* id)
    {
        auto* r = proc.apvts.getRawParameterValue (id);
        return r ? r->load() : 0.0f;
    };
    auto rawGain = [] (float db) { return std::pow (10.0f, db / 20.0f); };

    const float vLowcut = pv ("lowcut");
    const float vMud    = pv ("mud");
    const float vHarsh  = pv ("harsh");
    const float vPres   = pv ("presence");
    const float vAir    = pv ("air");

    if (cachedPx != px || std::abs (cachedSr - sr) > 0.5
        || std::abs (cachedLowcut - vLowcut) > 1.0e-4f
        || std::abs (cachedMud    - vMud)    > 1.0e-4f
        || std::abs (cachedHarsh  - vHarsh)  > 1.0e-4f
        || std::abs (cachedPres   - vPres)   > 1.0e-4f
        || std::abs (cachedAir    - vAir)    > 1.0e-4f
        || (int) cachedStatDb.size() != px + 1)
    {
        cachedPx     = px;
        cachedSr     = sr;
        cachedLowcut = vLowcut;
        cachedMud    = vMud;
        cachedHarsh  = vHarsh;
        cachedPres   = vPres;
        cachedAir    = vAir;

        const bool lcBypassed = (vLowcut <= 20.5f);
        Co::Ptr chain[5] =
        {
            lcBypassed ? nullptr : Co::makeHighPass (sr, juce::jmax (20.0f, vLowcut), 0.707f),
            Co::makePeakFilter (sr, 300.0,   1.0f,   rawGain (vMud)),
            Co::makePeakFilter (sr, 3200.0,  1.2f,   rawGain (vHarsh)),
            Co::makePeakFilter (sr, 4200.0,  0.9f,   rawGain (vPres)),
            Co::makeHighShelf  (sr, 11000.0, 0.707f, rawGain (vAir))
        };

        cachedStatDb.resize ((size_t) px + 1);
        for (int i = 0; i <= px; ++i)
        {
            const double hz = (double) xToFreq (plot.getX() + (float) i);
            double m = 1.0;
            for (auto& c : chain)
                if (c != nullptr)
                    m *= c->getMagnitudeForFrequency (hz, sr);
            cachedStatDb[(size_t) i] = 20.0f * (float) std::log10 (juce::jmax (1.0e-4, m));
        }
    }

    const bool  eqOn = pv ("seq_on") > 0.5f;
    const int   nb   = juce::jmin (proc.getSeqBandCount(), 6);
    Co::Ptr bandCo[6];
    float   bandCut[6] = {};
    float   bandHz[6]  = {};
    int     nAct = 0;
    if (eqOn)
        for (int b = 0; b < nb; ++b)
        {
            bandCut[b] = proc.getSeqBandCutDb (b);
            bandHz[b]  = juce::jlimit (20.0f, 20000.0f, proc.getSeqBandFreq (b));
            if (std::abs (bandCut[b]) > 0.05f)
            {
                const float qb = juce::jmax (0.3f, proc.getSeqBandQ (b));
                bandCo[b] = Co::makePeakFilter (sr, juce::jmin (bandHz[b], (float) (sr * 0.46)), qb,
                                                juce::Decibels::decibelsToGain (-bandCut[b]));
                ++nAct;
            }
        }

    const auto& statDb = cachedStatDb;
    if (nAct > 0)
    {
        liveDb.resize ((size_t) px + 1);
        for (int i = 0; i <= px; ++i)
        {
            const double hz = (double) xToFreq (plot.getX() + (float) i);
            double ma = 1.0;
            for (int b = 0; b < nb; ++b)
                if (bandCo[b] != nullptr)
                    ma *= bandCo[b]->getMagnitudeForFrequency (hz, sr);
            liveDb[(size_t) i] = statDb[(size_t) i] + 20.0f * (float) std::log10 (juce::jmax (1.0e-4, ma));
        }
    }
    else
    {
        liveDb = statDb;
    }

    auto curveOf = [&] (const std::vector<float>& v)
    {
        juce::Path p;
        for (int i = 0; i <= px; ++i)
        {
            const float x = plot.getX() + (float) i;
            const float y = dbToY (v[(size_t) i]);
            if (i == 0) p.startNewSubPath (x, y); else p.lineTo (x, y);
        }
        return p;
    };

    // ★ 音の変化を直感的に伝える「カット領域（氷晶シアン＝スッキリ除去）」と「ブースト領域（琥珀ロゼ＝輪郭・艶UP）」の塗り分け
    if (! liteMode)
    {
        const float yZero = dbToY (0.0f);
        juce::Path cutArea, boostArea;
        cutArea.startNewSubPath (plot.getX(), yZero);
        boostArea.startNewSubPath (plot.getX(), yZero);
        for (int i = 0; i <= px; ++i)
        {
            const float x = plot.getX() + (float) i;
            const float d = statDb[(size_t) i];
            cutArea.lineTo   (x, d < 0.0f ? dbToY (d) : yZero);
            boostArea.lineTo (x, d > 0.0f ? dbToY (d) : yZero);
        }
        cutArea.lineTo (plot.getRight(), yZero);
        cutArea.closeSubPath();
        boostArea.lineTo (plot.getRight(), yZero);
        boostArea.closeSubPath();

        g.setGradientFill (juce::ColourGradient (Palette::ice.withAlpha (0.06f), plot.getX(), yZero,
                                                 Palette::ice.withAlpha (0.34f), plot.getX(), plot.getBottom(), false));
        g.fillPath (cutArea);

        g.setGradientFill (juce::ColourGradient (Palette::yellow.withAlpha (0.36f), plot.getX(), plot.getY(),
                                                 Palette::salmon.withAlpha (0.08f), plot.getX(), yZero, false));
        g.fillPath (boostArea);
    }

    // cut region between the base curve and the live curve
    if (nAct > 0)
    {
        juce::Path region;
        region.startNewSubPath (plot.getX(), dbToY (statDb[0]));
        for (int i = 1; i <= px; ++i)
            region.lineTo (plot.getX() + (float) i, dbToY (statDb[(size_t) i]));
        for (int i = px; i >= 0; --i)
            region.lineTo (plot.getX() + (float) i, dbToY (liveDb[(size_t) i]));
        region.closeSubPath();
        g.setColour (Palette::salmon.withAlpha (0.32f));
        g.fillPath (region);
    }

    auto base = curveOf (statDb);
    if (! liteMode)
    {
        g.setColour (Palette::ice.withAlpha (0.28f));
        g.strokePath (base, juce::PathStrokeType (4.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    g.setColour (Palette::blue.brighter (0.18f).withAlpha (nAct > 0 ? 0.85f : 1.0f));
    g.strokePath (base, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));

    if (nAct > 0)
    {
        auto live = curveOf (liveDb);
        g.setColour (Palette::yellow);
        g.strokePath (live, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));

        // band markers + cut amount labels
        g.setFont (lf (14.0f, true));
        for (int b = 0; b < nb; ++b)
            if (bandCo[b] != nullptr)
            {
                const float bx = freqToX (bandHz[b]);
                const int   ii = juce::jlimit (0, px, (int) (bx - plot.getX()));
                const float by = dbToY (liveDb[(size_t) ii]);
                g.setColour (Palette::salmon);
                g.fillEllipse (bx - 3.5f, by - 3.5f, 7.0f, 7.0f);
                if (std::abs (bandCut[b]) > 0.8f)
                {
                    const float gainVal = -bandCut[b];
                    g.drawText ((gainVal > 0.0f ? "+" : "") + juce::String (gainVal, 1),
                                juce::Rectangle<float> (bx - 24, by + 5, 48, 13),
                                juce::Justification::centred);
                }
            }
    }

    // legend (top-left inside the plot)
    {
        const bool compactW = (plot.getWidth() < 260.0f);
        struct Item { juce::Colour c; const char* utf8; const char* shortUtf8; };
        const Item items[3] =
        {
            { Palette::green,  "\xe3\x82\xb9\xe3\x83\x9a\xe3\x82\xaf\xe3\x83\x88\xe3\x83\xa9\xe3\x83\xa0", "RTA" },
            { Palette::blue,   "\x45\x51\xe3\x82\xab\xe3\x83\xbc\xe3\x83\x96",                             "EQ" },
            { Palette::yellow, "\xe8\x87\xaa\xe5\x8b\x95\x45\x51\xe5\xbe\x8c",                             "\xe8\x87\xaa\xe5\x8b\x95\x45\x51" }
        };
        float lx = plot.getX() + (compactW ? 6.0f : 8.0f);
        const float ly = plot.getY() + 6.0f;
        g.setFont (lf (compactW ? 14.0f : 14.5f, true));
        int legendIndex = 0;
        const char* englishLegend[]      = { "Spectrum", "EQ curve", "After auto EQ" };
        const char* englishShortLegend[] = { "RTA",      "EQ",       "Auto EQ" };
        for (auto& it : items)
        {
            g.setColour (it.c);
            g.fillRoundedRectangle (lx, ly + 3.0f, 11.0f, 11.0f, 3.0f);
            const auto txt = language->T (compactW ? it.shortUtf8 : it.utf8,
                                          compactW ? englishShortLegend[legendIndex] : englishLegend[legendIndex]);
            ++legendIndex;
            const float tw = (float) GzzioLnF::stringWidth (g.getCurrentFont(), txt) + 4.0f;
            g.setColour (Palette::ink.withAlpha (0.92f));
            g.drawText (txt, juce::Rectangle<float> (lx + 14.0f, ly, tw, 18.0f),
                        juce::Justification::centredLeft);
            lx += 14.0f + tw + (compactW ? 8.0f : 14.0f);
        }
    }

    // ---- v1.4.0 F6-style drag handles for the 3 manual bands ----
    if (manualEditActive())
    {
        g.setFont (lf (14.0f, true));
        for (int b = 0; b < 3; ++b)
        {
            const auto p   = bandNodePos (b);
            const bool hot = (b == dragBand || b == hoverBand);
            const float r  = hot ? 12.0f : 9.5f;
            // ★ 指が太い人・タッチ操作対応：外側タッチキャッチハローリング＆大型ノード
            g.setColour (Palette::yellow.withAlpha (hot ? 0.24f : 0.12f));
            g.fillEllipse (p.x - (r + 5.5f), p.y - (r + 5.5f), (r + 5.5f) * 2.0f, (r + 5.5f) * 2.0f);
            g.setColour (Palette::bgTop.withAlpha (0.92f));
            g.fillEllipse (p.x - r, p.y - r, r * 2.0f, r * 2.0f);
            g.setColour (hot ? Palette::yellow : Palette::yellow.withAlpha (0.88f));
            g.drawEllipse (p.x - r, p.y - r, r * 2.0f, r * 2.0f, hot ? 2.6f : 2.0f);
            g.drawText (juce::String (b + 1),
                        juce::Rectangle<float> (p.x - 10.0f, p.y - 7.5f, 20.0f, 15.0f),
                        juce::Justification::centred);

            if (b == dragBand)   // live readout while dragging
            {
                const float pf = pv (b == 0 ? "seq_f1" : b == 1 ? "seq_f2" : "seq_f3");
                const float pd = pv (b == 0 ? "seq_d1" : b == 1 ? "seq_d2" : "seq_d3");
                const float pq = pv (b == 0 ? "seq_q1" : b == 1 ? "seq_q2" : "seq_q3");
                const float gainDb = -pd;
                const juce::String txt = juce::String ((int) pf) + " Hz  "
                                       + (gainDb >= 0.0f ? "+" : "") + juce::String (gainDb, 1)
                                       + " dB  Q " + juce::String (pq, 1);
                const float pillW = 166.0f, pillH = 20.0f;
                const float pillX = juce::jlimit (plot.getX() + 4.0f, plot.getRight() - pillW - 4.0f, p.x - pillW * 0.5f);
                const float pillY = (p.y - r - pillH - 6.0f >= plot.getY() + 2.0f) ? (p.y - r - pillH - 6.0f) : (p.y + r + 6.0f);
                const juce::Rectangle<float> pillR (pillX, pillY, pillW, pillH);
                g.setColour (Palette::bgTop.darker (0.65f).withAlpha (0.94f));
                g.fillRoundedRectangle (pillR, 5.0f);
                g.setColour (Palette::yellow);
                g.drawRoundedRectangle (pillR, 5.0f, 1.4f);
                g.setColour (Palette::ink);
                g.drawText (txt, pillR, juce::Justification::centred);
            }
        }
        // v8.2.0: 手動EQ時にローカット(20Hz=OFF〜220Hz)もグラフ上で直接左右ドラッグして20Hzまで完全解除できるLCハンドルを表示
        {
            const auto lcPt = bandNodePos (3);
            const bool lcHot = (dragBand == 3 || hoverBand == 3);
            const float rLc  = lcHot ? 11.0f : 8.5f;
            g.setColour (Palette::ice.withAlpha (lcHot ? 0.28f : 0.14f));
            g.fillEllipse (lcPt.x - (rLc + 4.5f), lcPt.y - (rLc + 4.5f), (rLc + 4.5f) * 2.0f, (rLc + 4.5f) * 2.0f);
            g.setColour (Palette::bgTop.withAlpha (0.94f));
            g.fillEllipse (lcPt.x - rLc, lcPt.y - rLc, rLc * 2.0f, rLc * 2.0f);
            g.setColour (Palette::ice);
            g.drawEllipse (lcPt.x - rLc, lcPt.y - rLc, rLc * 2.0f, rLc * 2.0f, lcHot ? 2.4f : 1.8f);
            g.setFont (lf (11.5f, true));
            g.drawText ("LC", juce::Rectangle<float> (lcPt.x - 11.0f, lcPt.y - 6.5f, 22.0f, 13.0f), juce::Justification::centred);
            if (dragBand == 3)
            {
                const juce::String lcTxt = (vLowcut <= 20.5f)
                    ? language->T ("ローカット: OFF (20Hz全域開放)", "Low Cut: OFF (Full 20Hz)")
                    : ("Low Cut: " + juce::String ((int) std::round (vLowcut)) + " Hz");
                const float pillW = 196.0f, pillH = 20.0f;
                const float pillX = juce::jlimit (plot.getX() + 4.0f, plot.getRight() - pillW - 4.0f, lcPt.x - pillW * 0.5f);
                const float pillY = (lcPt.y - rLc - pillH - 6.0f >= plot.getY() + 2.0f) ? (lcPt.y - rLc - pillH - 6.0f) : (lcPt.y + rLc + 6.0f);
                const juce::Rectangle<float> pillR (pillX, pillY, pillW, pillH);
                g.setColour (Palette::bgTop.darker (0.65f).withAlpha (0.95f));
                g.fillRoundedRectangle (pillR, 5.0f);
                g.setColour (Palette::ice);
                g.drawRoundedRectangle (pillR, 5.0f, 1.4f);
                g.setColour (Palette::ink);
                g.setFont (lf (12.5f, true));
                g.drawText (lcTxt, pillR, juce::Justification::centred);
            }
        }
        g.setColour (Palette::inkSoft.withAlpha (0.75f));
        g.setFont (lf (14.0f, false));
        g.drawText (language->seq_drag_hint(),
                    juce::Rectangle<float> (plot.getRight() - 320.0f, plot.getY() + 4.0f, 312.0f, 14.0f),
                    juce::Justification::centredRight);
    }

    // frame
    g.setColour (Palette::panelLn);
    g.drawRoundedRectangle (full, 8.0f, 1.0f);
}

//==============================================================================
// v1.4.0 F6-style manual band editing on the EQ graph
//==============================================================================
namespace
{
    const char* seqFreqIds[3]  = { "seq_f1", "seq_f2", "seq_f3" };
    const char* seqDepthIds[3] = { "seq_d1", "seq_d2", "seq_d3" };
    const char* seqQIds[3]     = { "seq_q1", "seq_q2", "seq_q3" };
}

bool EQGraph::manualEditActive() const
{
    auto* on = proc.apvts.getRawParameterValue ("seq_on");
    auto* md = proc.apvts.getRawParameterValue ("seq_mode");
    return on != nullptr && md != nullptr
        && on->load() > 0.5f && (int) md->load() == 1;
}

juce::Point<float> EQGraph::bandNodePos (int b) const
{
    if (b == 3)
    {
        const auto* lc = proc.apvts.getRawParameterValue ("lowcut");
        const float f  = lc != nullptr ? juce::jmax (20.0f, lc->load()) : 100.0f;
        return { freqToX (f), dbToY (-12.5f) };
    }
    const float f = proc.apvts.getRawParameterValue (seqFreqIds [b])->load();
    const float d = proc.apvts.getRawParameterValue (seqDepthIds[b])->load();
    return { freqToX (f), dbToY (-d) };
}

int EQGraph::hitTestBand (juce::Point<float> p) const
{
    if (! manualEditActive())
        return -1;
    // ★ 指が太い人・タブレットPCタッチ操作対応：3バンド(20Hz-20kHz ±15dB) ＋ ローカットハンドル(b=3)
    int bestBand = -1;
    float bestDist = 28.0f;
    for (int b = 0; b < 4; ++b)
    {
        const float d = bandNodePos (b).getDistanceFrom (p);
        if (d <= bestDist)
        {
            bestDist = d;
            bestBand = b;
        }
    }
    return bestBand;
}

void EQGraph::cycleBandQ (int b)
{
    if (b < 0 || b >= 3) return;
    const float cur = proc.apvts.getRawParameterValue (seqQIds[b])->load();
    // マウスホイールが無いタブレット・タッチ操作でも2タップでQ幅（広め1.4 ➔ 標準3.0 ➔ 狭め6.0）を切り替えられる！
    const float nextQ = (cur < 2.1f) ? 3.0f : (cur < 4.5f) ? 6.0f : 1.4f;
    if (auto* pq = proc.apvts.getParameter (seqQIds[b]))
    {
        pq->beginChangeGesture();
        pq->setValueNotifyingHost (proc.apvts.getParameterRange (seqQIds[b]).convertTo0to1 (nextQ));
        pq->endChangeGesture();
    }
    repaint();
}

void EQGraph::mouseDown (const juce::MouseEvent& e)
{
    dragBand = hitTestBand (e.position);
    if (dragBand >= 0)
    {
        const juce::uint32 nowMs = juce::Time::getMillisecondCounter();
        if (lastEqTapMs > 0 && (nowMs - lastEqTapMs) <= 380 && e.position.getDistanceFrom (lastEqTapPos) <= 28.0f)
        {
            lastEqTapMs = 0;
            cycleBandQ (dragBand);
            return;
        }
        lastEqTapMs  = nowMs;
        lastEqTapPos = e.position;

        if (dragBand == 3)
        {
            if (auto* plc = proc.apvts.getParameter ("lowcut")) plc->beginChangeGesture();
        }
        else
        {
            if (auto* pf = proc.apvts.getParameter (seqFreqIds [dragBand])) pf->beginChangeGesture();
            if (auto* pd = proc.apvts.getParameter (seqDepthIds[dragBand])) pd->beginChangeGesture();
        }
        repaint();
        if (auto* p = getParentComponent()) p->repaint (getBounds().expanded (24, 92));
    }
}

void EQGraph::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int b = hitTestBand (e.position);
    if (b == 3)
    {
        // LCノードのダブルクリックで 20Hz(完全フラットOFF) ⇄ 100Hz をワンタッチ切替
        if (auto* plc = proc.apvts.getParameter ("lowcut"))
        {
            const float cur = proc.apvts.getRawParameterValue ("lowcut")->load();
            const float nextLc = (cur > 20.5f) ? 20.0f : 100.0f;
            plc->beginChangeGesture();
            plc->setValueNotifyingHost (proc.apvts.getParameterRange ("lowcut").convertTo0to1 (nextLc));
            plc->endChangeGesture();
            repaint();
        }
        return;
    }
    if (b >= 0)
    {
        lastEqTapMs = 0;
        cycleBandQ (b);
    }
}

void EQGraph::mouseDrag (const juce::MouseEvent& e)
{
    if (dragBand < 0)
        return;
    if (e.getDistanceFromDragStart() >= 5)
        lastEqTapMs = 0;
    if (dragBand == 3)
    {
        const float lcHz = juce::jlimit (20.0f, 220.0f, xToFreq (e.position.x));
        if (auto* plc = proc.apvts.getParameter ("lowcut"))
            plc->setValueNotifyingHost (proc.apvts.getParameterRange ("lowcut").convertTo0to1 (lcHz));
        repaint();
        if (auto* p = getParentComponent()) p->repaint (getBounds().expanded (24, 92));
        return;
    }
    // v8.2.0: 20Hz〜20,000Hz 全帯域・±15dB（ブースト/カット両対応）自由自在の手動EQドラッグ
    const float f = juce::jlimit (20.0f, 20000.0f, xToFreq (e.position.x));
    const float d = juce::jlimit (-15.0f, 15.0f, -yToDb (e.position.y));
    if (auto* pf = proc.apvts.getParameter (seqFreqIds [dragBand]))
        pf->setValueNotifyingHost (proc.apvts.getParameterRange (seqFreqIds [dragBand]).convertTo0to1 (f));
    if (auto* pd = proc.apvts.getParameter (seqDepthIds[dragBand]))
        pd->setValueNotifyingHost (proc.apvts.getParameterRange (seqDepthIds[dragBand]).convertTo0to1 (d));
    repaint();
    if (auto* p = getParentComponent()) p->repaint (getBounds().expanded (24, 92));
}

void EQGraph::mouseUp (const juce::MouseEvent&)
{
    if (dragBand == 3)
    {
        if (auto* plc = proc.apvts.getParameter ("lowcut")) plc->endChangeGesture();
    }
    else if (dragBand >= 0)
    {
        if (auto* pf = proc.apvts.getParameter (seqFreqIds [dragBand])) pf->endChangeGesture();
        if (auto* pd = proc.apvts.getParameter (seqDepthIds[dragBand])) pd->endChangeGesture();
    }
    dragBand = -1;
    repaint();
    if (auto* p = getParentComponent()) p->repaint (getBounds().expanded (24, 92));
}

void EQGraph::mouseMove (const juce::MouseEvent& e)
{
    const int h = hitTestBand (e.position);
    if (h != hoverBand)
    {
        hoverBand = h;
        setMouseCursor (h >= 0 ? juce::MouseCursor::UpDownLeftRightResizeCursor
                               : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void EQGraph::mouseExit (const juce::MouseEvent&)
{
    hoverBand = -1;
    setMouseCursor (juce::MouseCursor::NormalCursor);
    repaint();
}

void EQGraph::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int b = dragBand >= 0 ? dragBand : hitTestBand (e.position);
    if (b < 0 || b >= 3)
        return;
    const float cur = proc.apvts.getRawParameterValue (seqQIds[b])->load();
    const float q   = juce::jlimit (0.5f, 8.0f, cur * std::pow (2.0f, w.deltaY));
    if (auto* pq = proc.apvts.getParameter (seqQIds[b]))
        pq->setValueNotifyingHost (proc.apvts.getParameterRange (seqQIds[b]).convertTo0to1 (q));
    repaint();
}

//==============================================================================
// Content
//==============================================================================
// v1.9.0: mic presets carry a generic English name plus a Japanese one; pick by language.
static juce::String voiceItemName (const std::shared_ptr<tip::Language>& language, int i)
{
    const auto& v = gzzio::kVoicePresets[i];
    return juce::String::fromUTF8 (language->english ? v.nameEn : v.name);
}
static juce::String eqItemName (const std::shared_ptr<tip::Language>& language, int i)
{
    const auto& e = gzzio::kEqPresets[i];
    return juce::String::fromUTF8 (language->english ? e.nameEn : e.name);
}
static juce::String charItemName (const std::shared_ptr<tip::Language>& language, int i)
{
    const auto& c = gzzio::kCharPresets[i];
    return juce::String::fromUTF8 (language->english ? c.nameEn : c.name);
}

static juce::String micItemName (const std::shared_ptr<tip::Language>& language, int i)
{
    const auto& m = gzzio::kMicPresets[i];
    return juce::String::fromUTF8 (language->english ? m.name : m.nameJa);
}

static juce::String voiceItemDescription (const std::shared_ptr<tip::Language>& language, int i)
{
    const auto& p = gzzio::kVoicePresets[i];
    if (! language->english) return juce::String::fromUTF8 (p.desc);
    return voiceItemName (language, i) + ": " + juce::String::fromUTF8 (p.descEn)
        + " (Peak " + juce::String (p.c1, 0) + "%, Level " + juce::String (p.c2, 0)
        + "%, Rider " + juce::String (p.ride, 0) + "%, ResSmooth " + juce::String (p.res, 0) + "%)";
}

static juce::String micItemDescription (const std::shared_ptr<tip::Language>& language, int i)
{
    const auto& p = gzzio::kMicPresets[i];
    if (! language->english) return juce::String::fromUTF8 (p.desc);
    return micItemName (language, i) + ": " + juce::String::fromUTF8 (p.descEn)
        + " (HPF " + juce::String (p.lc, 0) + " Hz, Mud " + juce::String (p.mud, 1)
        + " dB, Harsh " + juce::String (p.harsh, 1) + " dB, Air " + juce::String (p.air, 1) + " dB)";
}

static juce::String eqItemDescription (const std::shared_ptr<tip::Language>& language, int i)
{
    const auto& p = gzzio::kEqPresets[i];
    if (! language->english) return juce::String::fromUTF8 (p.desc);
    return eqItemName (language, i) + ": " + juce::String::fromUTF8 (p.descEn)
        + " (HPF " + juce::String (p.lc, 0) + " Hz, Mud " + juce::String (p.mud, 1)
        + " dB, Pres " + juce::String (p.pres, 1) + " dB, Air " + juce::String (p.air, 1) + " dB)";
}

static juce::String charItemDescription (const std::shared_ptr<tip::Language>& language, int i)
{
    const auto& p = gzzio::kCharPresets[i];
    if (! language->english) return juce::String::fromUTF8 (p.desc);
    return charItemName (language, i) + ": robot effect " + juce::String (p.roboMix, 0)
        + "% at " + juce::String (p.roboFreq, 0) + " Hz, with megaphone effect "
        + juce::String (p.megaAmt, 0) + "%. Reduce either amount for a more natural voice.";
}

// v5.0: 第1軸「声質・発声・悩み補正」（男女共通 4カテゴリ 20種）の構築
static void fillVoiceBox (const std::shared_ptr<tip::Language>& language, juce::ComboBox& box)
{
    const int keep = box.getSelectedId();
    box.clear (juce::dontSendNotification);
    box.addSectionHeading (language->female_head());
    for (int i = 0;  i < 4;  ++i) box.addItem (voiceItemName (language, i), i + 1);
    box.addSectionHeading (language->male_head());
    for (int i = 4;  i < 10; ++i) box.addItem (voiceItemName (language, i), i + 1);
    box.addSectionHeading (language->voice_style_head());
    for (int i = 10; i < 14; ++i) box.addItem (voiceItemName (language, i), i + 1);
    box.addSectionHeading (language->voice_fix_head());
    for (int i = 14; i < 20; ++i) box.addItem (voiceItemName (language, i), i + 1);
    if (keep > 0) box.setSelectedId (keep, juce::dontSendNotification);
}

// v5.0: 第2軸「マイク方式・設置・部屋環境補正」（3カテゴリ 20種）の構築
static void fillMicBox (const std::shared_ptr<tip::Language>& language, juce::ComboBox& box)
{
    const int keep = box.getSelectedId();
    box.clear (juce::dontSendNotification);
    box.addSectionHeading (language->dyn_head());
    for (int i = 0;  i < 5;  ++i) box.addItem (micItemName (language, i), i + 1);
    box.addSectionHeading (language->cond_head());
    for (int i = 5;  i < 10; ++i) box.addItem (micItemName (language, i), i + 1);
    box.addSectionHeading (language->env_head());
    for (int i = 10; i < 20; ++i) box.addItem (micItemName (language, i), i + 1);
    if (keep > 0) box.setSelectedId (keep, juce::dontSendNotification);
}

// v5.0: 第3軸「音楽ジャンル・サブジャンル・曲調レシピ」（4カテゴリ 20種）の構築
static void fillEqPresetBox (const std::shared_ptr<tip::Language>& language, juce::ComboBox& box)
{
    const int keep = box.getSelectedId();
    box.clear (juce::dontSendNotification);
    box.addSectionHeading (language->genre_anison_head());
    for (int i = 0;  i < 7;  ++i) box.addItem (eqItemName (language, i), i + 1);
    box.addSectionHeading (language->genre_rock_head());
    for (int i = 7;  i < 10; ++i) box.addItem (eqItemName (language, i), i + 1);
    box.addSectionHeading (language->genre_ballad_head());
    for (int i = 10; i < 16; ++i) box.addItem (eqItemName (language, i), i + 1);
    box.addSectionHeading (language->genre_talk_head());
    for (int i = 16; i < 20; ++i) box.addItem (eqItemName (language, i), i + 1);
    if (keep > 0) box.setSelectedId (keep, juce::dontSendNotification);
}

// v1.9.0: bilingual label for an auto-tune scale index (matches gz::scale::* order).
static juce::String scaleItemName (const std::shared_ptr<tip::Language>& language, int i)
{
    switch (i)
    {
        case 0:  return language->at_sc0();
        case 1:  return language->at_sc1();
        case 2:  return language->at_sc2();
        case 3:  return language->at_sc3();
        case 4:  return language->at_sc4();
        case 5:  return language->at_sc5();
        case 6:  return language->at_sc6();
        case 7:  return language->at_sc7();
        default: return language->at_sc8();
    }
}

//==============================================================================
// v2.1.0 MIDIスイッチ設定パネル(「MIDI設定」ボタンのCallOutBoxの中身)。
// 8スロット × [アクション / 割当表示 / 学習 / 解除]。学習はプロセッサ側の
// midiLearnArmed を立てるだけで、実際の取り込みはオーディオスレッドが行う。
class MidiMapPanel : public juce::Component,
                     public EditorPopupLifecycleHook,
                     private juce::Timer
{
    std::shared_ptr<tip::Language> language;
public:
    explicit MidiMapPanel (VocalGzzioProcessor& p, std::shared_ptr<tip::Language> value) : language (std::move (value)), processor (p)
    {
        // CallOutBox は独立したウィンドウなので、プラグイン本体の見た目を
        // 引き継がない。自前のLookAndFeelを持たせてテーマ配色をそのまま使う
        // (エディタ側のLnFを借りると、閉じる順によっては参照が切れて危険)。
        ownLnf.refreshPaletteColours();
        setLookAndFeel (&ownLnf);

        for (int s = 0; s < VocalGzzioProcessor::kMidiSlots; ++s)
        {
            auto& r = rows[(size_t) s];
            for (int a = 0; a < VocalGzzioProcessor::maCount; ++a)
                r.action.addItem (language->midi_action_name (a), a + 1);
            r.action.setSelectedId (processor.midiMap[s].act.load() + 1, juce::dontSendNotification);
            r.action.onChange = [this, s]
            {
                processor.midiMap[s].act.store (rows[(size_t) s].action.getSelectedId() - 1);
                processor.markStateDirtyPublic();
            };
            addAndMakeVisible (r.action);

            r.assign.setJustificationType (juce::Justification::centred);
            r.assign.setColour (juce::Label::textColourId, Palette::ink);
            addAndMakeVisible (r.assign);

            r.learn.setClickingTogglesState (false);
            r.learn.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
            r.learn.onClick = [this, s]
            {
                const bool arming = processor.midiLearnArmed.load() != s;
                processor.midiLearnArmed.store (arming ? s : -1);
                refresh();
            };
            addAndMakeVisible (r.learn);

            r.clear.onClick = [this, s]
            {
                processor.midiLearnArmed.store (-1);
                processor.clearMidiSlot (s);
                refresh();
            };
            addAndMakeVisible (r.clear);
        }
        hint.setJustificationType (juce::Justification::centredLeft);
        hint.setColour (juce::Label::textColourId, Palette::inkSoft);
        addAndMakeVisible (hint);
        relabel();
        setSize (520, VocalGzzioProcessor::kMidiSlots * 32 + 40);
        refresh();
        startTimerHz (8);
    }

    ~MidiMapPanel() override
    {
        if (! detached)
            processor.midiLearnArmed.store (-1);   // 学習待ちを残さない
        setLookAndFeel (nullptr);
    }

    void detachBeforeEditorDestroyed() noexcept override
    {
        if (detached)
            return;
        detached = true;
        stopTimer();
        processor.midiLearnArmed.store (-1);
        for (auto& r : rows)
        {
            r.action.onChange = nullptr;
            r.learn.onClick   = nullptr;
            r.clear.onClick   = nullptr;
        }
    }

    // CallOutBox の枠は JUCE 既定の見た目で描かれる(別ウィンドウなのでプラグイン
    // 本体の LookAndFeel を継承しない)。中身をこちらで塗りつぶし、テーマの地色に
    // 合わせる。これで淡いテーマでも文字が沈まない。
    void paint (juce::Graphics& g) override
    {
        g.setColour (Palette::panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
        g.setColour (Palette::panelLn);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 6.0f, 1.0f);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (6);
        hint.setBounds (b.removeFromBottom (24));
        for (auto& r : rows)
        {
            auto row = b.removeFromTop (32).reduced (0, 3);
            r.action.setBounds (row.removeFromLeft (196));
            row.removeFromLeft (6);
            r.clear.setBounds (row.removeFromRight (58));
            row.removeFromRight (6);
            r.learn.setBounds (row.removeFromRight (84));
            row.removeFromRight (6);
            r.assign.setBounds (row);
        }
    }

private:
    void timerCallback() override
    {
        if (detached)
            return;
        if (lastDirty != processor.midiUiDirty.load()
            || lastArmed != processor.midiLearnArmed.load())
            refresh();
    }

    void relabel()
    {
        for (auto& r : rows) { r.learn.setButtonText (language->midi_learn()); r.clear.setButtonText (language->midi_clear()); }
        hint.setText (language->midi_hint(), juce::dontSendNotification);
    }

    void refresh()
    {
        lastDirty = processor.midiUiDirty.load();
        lastArmed = processor.midiLearnArmed.load();
        for (int s = 0; s < VocalGzzioProcessor::kMidiSlots; ++s)
        {
            auto& r = rows[(size_t) s];
            const auto& m = processor.midiMap[s];
            juce::String txt;
            if      (m.type.load() == 1) txt = "Note " + juce::MidiMessage::getMidiNoteName (m.num.load(), true, true, 4);
            else if (m.type.load() == 2) txt = "CC "   + juce::String (m.num.load());
            else                         txt = language->midi_unassigned();
            r.assign.setText (txt, juce::dontSendNotification);
            r.learn.setButtonText (lastArmed == s ? language->midi_wait() : language->midi_learn());
            r.learn.setToggleState (lastArmed == s, juce::dontSendNotification);
            if (r.action.getSelectedId() != m.act.load() + 1)
                r.action.setSelectedId (m.act.load() + 1, juce::dontSendNotification);
        }
        repaint();
    }

    struct Row { juce::ComboBox action; juce::Label assign; juce::TextButton learn, clear; };
    GzzioLnF ownLnf;                       // ← 先頭に置く(子より後に破棄されるように)
    VocalGzzioProcessor& processor;
    Row rows[VocalGzzioProcessor::kMidiSlots];
    juce::Label hint;
    int lastDirty = -1, lastArmed = -2;
    bool detached { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiMapPanel)
};

//==============================================================================
// v8.3.0 コントローラー（ゲームパッド）ボタン割当カスタマイズ画面 ＆ 推奨3プリセット
//   PS / Switch / Xbox コントローラーの各ボタンへライブ歌唱・配信・SYNCROOM・MIXチェック機能を自由に割り当て可能。
class GamepadMapPanel : public juce::Component,
                        public EditorPopupLifecycleHook
{
    std::shared_ptr<tip::Language> language;
public:
    explicit GamepadMapPanel (VocalGzzioProcessor& p, std::shared_ptr<tip::Language> value,
                              const juce::String& connectedName)
        : language (std::move (value)), processor (p), padName (connectedName)
    {
        setComponentID ("gamepadMapPanel");
        ownLnf.refreshPaletteColours();
        setLookAndFeel (&ownLnf);

        titleLbl.setText (language->T ("コントローラー ボタン割当設定", "Controller Button Mapping"), juce::dontSendNotification);
        titleLbl.setFont (GzzioLnF::uiFont (19.0f, true));
        titleLbl.setColour (juce::Label::textColourId, Palette::ink);
        addAndMakeVisible (titleLbl);

        subLbl.setText (padName.isNotEmpty()
                            ? (language->T ("接続中: ", "Connected: ") + padName
                               + language->T ("  ／  推奨プリセットを選ぶか各ボタンを自由に編集できます（自動保存）",
                                              "  /  Choose a recommended preset or customize any button (auto-saved)"))
                            : language->T ("推奨プリセットを選ぶか各ボタンを自由に編集できます（ゲームコントローラー各種対応・自動保存）",
                                           "Choose a recommended preset or customize any button (game controllers supported, auto-saved)"),
                        juce::dontSendNotification);
        subLbl.setFont (GzzioLnF::uiFont (13.6f, false));
        subLbl.setColour (juce::Label::textColourId, Palette::inkSoft);
        addAndMakeVisible (subLbl);

        static const char* const kPreJa[3] = { "推奨① 歌枠・配信ライブ", "推奨② SYNCROOM合奏", "推奨③ 宅録・MIX作業" };
        static const char* const kPreEn[3] = { "Preset 1: Live Stream", "Preset 2: SYNCROOM", "Preset 3: Studio Mix" };
        for (int i = 0; i < 3; ++i)
        {
            presetBtns[i].setButtonText (language->T (kPreJa[i], kPreEn[i]));
            presetBtns[i].setColour (juce::TextButton::buttonColourId,
                                     i == 0 ? Palette::blue.withAlpha (0.28f)
                                            : (i == 1 ? Palette::green.withAlpha (0.26f) : Palette::yellow.withAlpha (0.26f)));
            presetBtns[i].onClick = [this, i]
            {
                processor.applyGamepadPreset (i);
                refreshBoxes();
            };
            addAndMakeVisible (presetBtns[i]);
        }

        for (int s = 0; s < VocalGzzioProcessor::gpSlotCount; ++s)
        {
            auto& row = rows[(size_t) s];
            row.name.setText (VocalGzzioProcessor::getGamepadSlotLabel (s, language->english), juce::dontSendNotification);
            row.name.setFont (GzzioLnF::uiFont (14.5f, true));
            row.name.setColour (juce::Label::textColourId, Palette::ink);
            row.name.setJustificationType (juce::Justification::centredLeft);
            addAndMakeVisible (row.name);

            for (int a = 0; a < VocalGzzioProcessor::gpaActionCount; ++a)
                row.box.addItem (VocalGzzioProcessor::getGamepadActionLabel (a, language->english), a + 1);
            row.box.setSelectedId (processor.getGamepadSlotAction (s) + 1, juce::dontSendNotification);
            row.box.onChange = [this, s]
            {
                if (detached) return;
                processor.setGamepadSlotAction (s, rows[(size_t) s].box.getSelectedId() - 1);
            };
            addAndMakeVisible (row.box);
        }

        footLbl.setText (language->T ("※ L2 / R2 トリガー＝選択中スロットの連続操作（ワウ／音量／リバーブ／ハモリ） ／ 左スティック＝質感パッド ／ 右スティック＝4方向プリセット",
                                      "* L2/R2 triggers control active target continuously (Wah / Vol / Reverb / Harmony) / L-Stick = Texture Pad / R-Stick = 4-way Presets"),
                         juce::dontSendNotification);
        footLbl.setFont (GzzioLnF::uiFont (13.0f, false));
        footLbl.setColour (juce::Label::textColourId, Palette::inkSoft);
        addAndMakeVisible (footLbl);

        setSize (780, 444);
    }

    ~GamepadMapPanel() override
    {
        setLookAndFeel (nullptr);
    }

    void detachBeforeEditorDestroyed() noexcept override
    {
        detached = true;
        for (auto& b : presetBtns) b.onClick = nullptr;
        for (auto& r : rows) r.box.onChange = nullptr;
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (Palette::panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
        g.setColour (Palette::panelLn);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.6f), 10.0f, 1.4f);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (14, 12);
        titleLbl.setBounds (b.removeFromTop (28));
        subLbl  .setBounds (b.removeFromTop (22));
        b.removeFromTop (6);
        auto prRow = b.removeFromTop (32);
        const int pw = (prRow.getWidth() - 16) / 3;
        for (int i = 0; i < 3; ++i)
        {
            presetBtns[i].setBounds (prRow.removeFromLeft (pw));
            if (i < 2) prRow.removeFromLeft (8);
        }
        b.removeFromTop (10);
        footLbl.setBounds (b.removeFromBottom (24));
        b.removeFromBottom (6);

        const int halfW = (b.getWidth() - 16) / 2;
        auto leftCol  = b.removeFromLeft (halfW);
        b.removeFromLeft (16);
        auto rightCol = b;

        const int rowH = 38;
        for (int s = 0; s < VocalGzzioProcessor::gpSlotCount; ++s)
        {
            auto& col = (s < 7) ? leftCol : rightCol;
            auto r = col.removeFromTop (rowH).reduced (0, 3);
            rows[(size_t) s].name.setBounds (r.removeFromLeft (158));
            r.removeFromLeft (6);
            rows[(size_t) s].box.setBounds (r);
        }
    }

private:
    void refreshBoxes()
    {
        for (int s = 0; s < VocalGzzioProcessor::gpSlotCount; ++s)
            rows[(size_t) s].box.setSelectedId (processor.getGamepadSlotAction (s) + 1, juce::dontSendNotification);
    }

    struct SlotRow { juce::Label name; juce::ComboBox box; };
    GzzioLnF ownLnf;
    VocalGzzioProcessor& processor;
    juce::String padName;
    juce::Label titleLbl, subLbl, footLbl;
    juce::TextButton presetBtns[3];
    SlotRow rows[VocalGzzioProcessor::gpSlotCount];
    bool detached { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GamepadMapPanel)
};


//==============================================================================
// v2.10.0「点検」パネル — 音を作らない4つをここに集めた。
//   #73 ゼロ遅延の自己証明 / #76 名前ごとの設定 / #74 手がかりの書き出し / #75 使われ方
// どれもファイル入出力を伴うので、必ず画面(メッセージ)スレッドから呼ぶ。
//==============================================================================
class CheckupPanel : public juce::Component,
                     public EditorPopupLifecycleHook,
                     private juce::Timer
{
    std::shared_ptr<tip::Language> language;
public:
    explicit CheckupPanel (VocalGzzioProcessor& p, std::shared_ptr<tip::Language> value) : language (std::move (value)), processor (p)
    {
        setLookAndFeel (&lnf);

        auto head = [this] (juce::Label& l, const juce::String& s)
        {
            l.setText (s, juce::dontSendNotification);
            l.setColour (juce::Label::textColourId, Palette::ink);
            l.setFont (GzzioLnF::uiFont (14.0f, true));
            addAndMakeVisible (l);
        };
        auto note = [this] (juce::Label& l, const juce::String& s)
        {
            l.setText (s, juce::dontSendNotification);
            l.setColour (juce::Label::textColourId, Palette::inkSoft);
            l.setFont (GzzioLnF::uiFont (14.0f, false));
            l.setJustificationType (juce::Justification::topLeft);
            addAndMakeVisible (l);
        };

        // ---- v5.8.0: REAPER / DAW リアルタイム負荷＆音途切れ切り分け診断 ----
        head (dawTitle, language->T ("◆ REAPER / DAW リアルタイム負荷＆音途切れ切り分け診断",
                                     "◆ REAPER / DAW Real-Time CPU & Dropout Diagnosis"));
        dawStats.setColour (juce::Label::textColourId, Palette::inkSoft);
        dawStats.setFont (GzzioLnF::uiFont (13.0f, false));
        dawStats.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (dawStats);
        dawEcoBtn.setClickingTogglesState (true);
        dawEcoBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2);
        dawEcoBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
        dawEcoBtn.setColour (juce::TextButton::textColourOffId, Palette::ink);
        dawEcoBtn.setColour (juce::TextButton::textColourOnId, Palette::readableOn (Palette::green));
        dawEcoBtn.onClick = [this]
        {
            processor.setDawLiveEcoMode (dawEcoBtn.getToggleState());
            refresh();
        };
        addAndMakeVisible (dawEcoBtn);
        dawResetBtn.setButtonText (language->T ("カウンタ初期化", "Reset Counters"));
        dawResetBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2);
        dawResetBtn.setColour (juce::TextButton::textColourOffId, Palette::ink);
        dawResetBtn.onClick = [this]
        {
            processor.resetDawHealthCounters();
            refresh();
        };
        addAndMakeVisible (dawResetBtn);

        // ---- #73 ゼロ遅延の自己証明 ----
        head (stTitle, language->st_title());
        note (stNote,  language->st_note());
        stRun.setButtonText (language->st_run());
        stRun.setColour (juce::TextButton::buttonColourId, Palette::panel2);
        stRun.setColour (juce::TextButton::textColourOffId, Palette::ink);
        stRun.onClick = [this] { processor.requestLatencySelfTest(); refresh(); };
        addAndMakeVisible (stRun);
        stResult.setColour (juce::Label::textColourId, Palette::ink);
        stResult.setFont (GzzioLnF::uiFont (14.0f, true));
        addAndMakeVisible (stResult);

        // ---- #76 名前ごとの設定 ----
        head (rcTitle, language->rc_title());
        note (rcNote,  language->rc_note());
        rcName.setMultiLine (false);
        rcName.setTextToShowWhenEmpty (juce::String ("..."), Palette::inkSoft);
        addAndMakeVisible (rcName);
        rcSave.setButtonText (language->rc_save());
        rcSave.setColour (juce::TextButton::buttonColourId, Palette::panel2);
        rcSave.setColour (juce::TextButton::textColourOffId, Palette::ink);
        rcSave.onClick = [this]
        {
            const auto n = currentName();
            if (n.isEmpty()) { rcState.setText (juce::String ("?"), juce::dontSendNotification); return; }
            if (auto xml = processor.copyApvtsStateThreadSafe().createXml())
                gz::checkup::Recall::store (n, *xml);
            refresh();
        };
        addAndMakeVisible (rcSave);
        rcLoad.setButtonText (language->rc_load());
        rcLoad.setColour (juce::TextButton::buttonColourId, Palette::panel2);
        rcLoad.setColour (juce::TextButton::textColourOffId, Palette::ink);
        rcLoad.onClick = [this]
        {
            if (auto xml = gz::checkup::Recall::fetch (currentName()))
                processor.replaceApvtsStateThreadSafe (juce::ValueTree::fromXml (*xml));
            refresh();
        };
        addAndMakeVisible (rcLoad);
        rcState.setColour (juce::Label::textColourId, Palette::inkSoft);
        rcState.setFont (GzzioLnF::uiFont (14.0f, false));
        addAndMakeVisible (rcState);

        // ---- #74 手がかりの書き出し ----
        head (rpTitle, language->rp_title());
        note (rpNote,  language->rp_note());
        rpSave.setButtonText (language->rp_save());
        rpSave.setColour (juce::TextButton::buttonColourId, Palette::panel2);
        rpSave.setColour (juce::TextButton::textColourOffId, Palette::ink);
        rpSave.onClick = [this] { exportReport(); };
        addAndMakeVisible (rpSave);

        // ---- #75 使われ方 ----
        head (usTitle, language->us_title());
        usBody.setColour (juce::Label::textColourId, Palette::inkSoft);
        usBody.setFont (GzzioLnF::uiFont (13.2f, false));
        usBody.setJustificationType (juce::Justification::topLeft);
        addAndMakeVisible (usBody);

        setSize (580, 464);
        refresh();
        startTimerHz (4);
    }

    ~CheckupPanel() override { setLookAndFeel (nullptr); }

    void detachBeforeEditorDestroyed() noexcept override
    {
        detached = true;
        stopTimer();
        chooser.reset();
        dawEcoBtn.onClick   = nullptr;
        dawResetBtn.onClick = nullptr;
        stRun.onClick       = nullptr;
        rcSave.onClick      = nullptr;
        rcLoad.onClick      = nullptr;
        rpSave.onClick      = nullptr;
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (Palette::panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
        g.setColour (Palette::panelLn);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 6.0f, 1.0f);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (12);
        auto section = [&b] (juce::Label& title, int bodyH)
        {
            title.setBounds (b.removeFromTop (20));
            return b.removeFromTop (bodyH);
        };

        {   auto r = section (dawTitle, 90);
            auto row = r.removeFromTop (28);
            dawEcoBtn.setBounds (row.removeFromLeft (310));
            row.removeFromLeft (8);
            dawResetBtn.setBounds (row.removeFromLeft (132));
            r.removeFromTop (4);
            dawStats.setBounds (r); }
        b.removeFromTop (8);

        {   auto r = section (stTitle, 48);
            auto row = r.removeFromTop (25);
            stRun.setBounds (row.removeFromLeft (96));
            row.removeFromLeft (8);
            stResult.setBounds (row);
            stNote.setBounds (r); }
        b.removeFromTop (8);

        {   auto r = section (rcTitle, 56);
            auto row = r.removeFromTop (25);
            rcName.setBounds (row.removeFromLeft (200));
            row.removeFromLeft (8);
            rcSave.setBounds (row.removeFromLeft (86));
            row.removeFromLeft (6);
            rcLoad.setBounds (row.removeFromLeft (92));
            row.removeFromLeft (8);
            rcState.setBounds (row);
            rcNote.setBounds (r); }
        b.removeFromTop (8);

        {   auto r = section (rpTitle, 48);
            auto row = r.removeFromTop (25);
            rpSave.setBounds (row.removeFromLeft (160));
            rpNote.setBounds (r); }
        b.removeFromTop (8);

        usTitle.setBounds (b.removeFromTop (20));
        usBody.setBounds (b);
    }

private:
    juce::String currentName() const
    {
        const auto typed = rcName.getText().trim();
        return typed.isNotEmpty() ? typed : processor.getHostTrackName().trim();
    }

    void exportReport()
    {
        const auto text = processor.buildReportText();
        chooser = std::make_unique<juce::FileChooser> (
            "VocalGzzio report",
            juce::File::getSpecialLocation (juce::File::userDesktopDirectory)
                .getChildFile ("VocalGzzio_report.txt"), "*.txt");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode
                              | juce::FileBrowserComponent::warnAboutOverwriting,
            [text] (const juce::FileChooser& fc)
            {
                auto f = fc.getResult();
                if (f != juce::File()) f.replaceWithText (text);
            });
    }

    void refresh()
    {
        // --- REAPER / DAW リアルタイム負荷・音途切れ切り分け診断 ---
        {
            const bool ecoNow = processor.getDawLiveEcoMode();
            dawEcoBtn.setToggleState (ecoNow, juce::dontSendNotification);
            dawEcoBtn.setButtonText (ecoNow
                ? language->T ("DAWライブ超低負荷モード: ON (稼働中)", "DAW Live Ultra-Low-CPU: ON")
                : language->T ("DAWライブ超低負荷モード: OFF (クリックで軽量化)", "DAW Live Ultra-Low-CPU: OFF"));
            const float avgPct = processor.getDawAvgCpuPct();
            const float pkPct  = processor.getDawPeakCpuPct();
            const uint32_t overruns = processor.getDawPluginOverruns();
            const uint32_t hostDrops = processor.getDawHostDropouts();
            const int cbN = processor.getDawLastBlockSamples();
            const int cbSr = processor.getDawLastSampleRateHz();
            juce::String diag;
            diag << language->T ("プラグイン単体DSP負荷: 平均 ", "Plugin DSP Load: Mean ")
                 << juce::String (avgPct, 1) << "% / "
                 << language->T ("ピーク ", "Peak ") << juce::String (pkPct, 1) << "%  ("
                 << juce::String (cbN) << " smp @ " << juce::String (cbSr) << " Hz)\n";
            diag << language->T ("超過回数: VocalGzzio側 ", "Overruns: Plugin ")
                 << juce::String ((int) overruns)
                 << language->T ("回 ／ DAW・他トラック・ASIO側途切れ ", " / DAW-ASIO Host Dropouts ")
                 << juce::String ((int) hostDrops) << language->T ("回\n", "\n");
            diag << processor.getDawHealthSummary (language->english);
            dawStats.setText (diag, juce::dontSendNotification);
            dawStats.setColour (juce::Label::textColourId,
                                (overruns > 0 || hostDrops > 0) ? Palette::salmon : Palette::inkSoft);
        }

        // --- 自己証明の結果 ---
        const int declared = processor.addedLatencySamples();
        const double sr = processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 48000.0;
        if (processor.isSelfTestRunning())
            stResult.setText (juce::String ("...."), juce::dontSendNotification);
        else
        {
            const int m = processor.getSelfTestMeasured();
            if (m < 0)
                stResult.setText (juce::String ("-"), juce::dontSendNotification);
            else
                stResult.setText (juce::String (declared) + " / " + juce::String (m)
                                    + " smp   (" + juce::String (m * 1000.0 / sr, 2) + " ms)",
                                  juce::dontSendNotification);
        }

        // --- 名前の状態 ---
        const auto host = processor.getHostTrackName().trim();
        if (rcName.getText().isEmpty() && host.isNotEmpty())
            rcName.setText (host, juce::dontSendNotification);
        const auto n = currentName();
        rcState.setText (n.isEmpty() ? juce::String()
                         : (gz::checkup::Recall::fetch (n) != nullptr ? juce::String ("OK")
                                                                     : juce::String ("--")),
                         juce::dontSendNotification);

        // --- 使われ方 ---
        auto& u = processor.usage();
        auto keyLabel = [this] (const juce::String& k) -> juce::String
        {
            if (k == "session")  return language->T ("低遅延",     "Low-Lat");
            if (k == "prox")     return language->T ("きょり補正", "Proximity");
            if (k == "hum")      return language->T ("ジー音除去", "Hum Cut");
            if (k == "cons")     return language->T ("ことば明瞭", "Consonant");
            if (k == "orn")      return language->T ("こぶし保護", "Ornament");
            if (k == "autotune") return language->T ("音程補正",   "Pitch Fix");
            if (k == "voicefx")  return language->T ("声質変換",   "Voice FX");
            if (k == "harmony")  return language->T ("ハモリ",     "Harmony");
            if (k == "smarteq")  return language->T ("スマートEQ", "Smart EQ");
            if (k == "reverb")   return language->T ("リバーブ",   "Reverb");
            return k;
        };
        juce::String s;
        s << language->T ("起動回数: ", "Launches: ") << u.getLaunches() << language->T ("回", "");
        const auto keys = u.all().getAllKeys();
        juce::StringArray items;
        for (const auto& k : keys)
        {
            const double sec = u.all()[k].getDoubleValue();
            if (sec < 30.0) continue;
            items.add (keyLabel (k) + " " + juce::String (sec / 60.0, 1) + language->T ("分", "m"));
            if (items.size() >= 6) break;
        }
        for (int i = 0; i < items.size(); ++i)
        {
            s << ((i % 3 == 0) ? "\n" : language->T (" ／ ", "  |  ")) << items[i];
        }
        usBody.setText (s, juce::dontSendNotification);
    }

    void timerCallback() override
    {
        if (detached || ! isShowing())
            return;
        refresh();
    }

    VocalGzzioProcessor& processor;
    bool detached { false };
    GzzioLnF lnf;
    juce::Label dawTitle, dawStats, stTitle, stNote, stResult, rcTitle, rcNote, rcState, rpTitle, rpNote, usTitle, usBody;
    juce::TextButton dawEcoBtn, dawResetBtn, stRun, rcSave, rcLoad, rpSave;
    juce::TextEditor rcName;
    std::unique_ptr<juce::FileChooser> chooser;
};

static void launchStandaloneAudioMonoDialog (VocalGzzioProcessor& processor, std::shared_ptr<tip::Language> language);

// v5.4.1: アプリ内（単体起動版・DAWプラグイン版の両方）からオフライン取扱説明書を1クリックで開く
static void openVocalGzzioUserManual()
{
    const auto binFile = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    const auto appFile = juce::File::getSpecialLocation (juce::File::currentApplicationFile);
    const auto binDir  = binFile.getParentDirectory();
    const auto appDir  = appFile.getParentDirectory();

    const juce::File candidates[] = {
        binDir.getChildFile (juce::String::fromUTF8 ("取扱説明書.html")),
        binDir.getChildFile (juce::String::fromUTF8 ("説明書.html")),
        binDir.getChildFile (juce::String::fromUTF8 ("説明書")).getChildFile (juce::String::fromUTF8 ("説明書.html")),
        binDir.getParentDirectory().getChildFile (juce::String::fromUTF8 ("取扱説明書.html")),
        binDir.getParentDirectory().getChildFile (juce::String::fromUTF8 ("説明書")).getChildFile (juce::String::fromUTF8 ("取扱説明書.html")),
        binDir.getParentDirectory().getChildFile (juce::String::fromUTF8 ("説明書")).getChildFile (juce::String::fromUTF8 ("説明書.html")),
        binDir.getParentDirectory().getParentDirectory().getChildFile (juce::String::fromUTF8 ("取扱説明書.html")),
        appFile.getChildFile (juce::String::fromUTF8 ("取扱説明書.html")),
        appDir.getChildFile (juce::String::fromUTF8 ("取扱説明書.html")),
        appDir.getChildFile (juce::String::fromUTF8 ("説明書")).getChildFile (juce::String::fromUTF8 ("説明書.html")),
       #if JUCE_MAC
        juce::File ("/Library/Application Support/Gzzio/VocalGzzio").getChildFile (juce::String::fromUTF8 ("説明書")).getChildFile (juce::String::fromUTF8 ("説明書.html")),
        juce::File ("/Library/Application Support/Gzzio/VocalGzzio Trial").getChildFile (juce::String::fromUTF8 ("説明書")).getChildFile (juce::String::fromUTF8 ("説明書.html")),
       #endif
        binDir.getChildFile ("docs").getChildFile ("manual.html")
    };

    for (const auto& f : candidates)
    {
        if (f.existsAsFile())
        {
            juce::URL (f).launchInDefaultBrowser();
            return;
        }
    }
    juce::URL ("https://gzzio1989.github.io/apps/vocalgzzio/manual.html").launchInDefaultBrowser();
}

// 初回起動時に自動で掴まれると YouTube / Discord / OBS 等のPC音声を排他ロックで消してしまう汎用ASIOラッパー判定
static bool isGenericExclusiveAsioWrapper (const juce::String& devName)
{
    return devName.containsIgnoreCase ("ASIO4ALL")
        || devName.containsIgnoreCase ("Generic Low Latency ASIO")
        || devName.containsIgnoreCase ("Realtek ASIO")
        || devName.containsIgnoreCase ("FL Studio ASIO")
        || devName.containsIgnoreCase ("Magix Low Latency");
}

// v4.8.1 / v5.4.1 全インターフェース対応・スタンドアロン自動診断＆修復エンジン：
//  1. Windowsの既定スピーカーが仮想ドライバに奪われていたら実スピーカー(Roland Rubix / AG03 / Scarlett / MOTU / Volt等)へ即時復元し、通信時80%減衰も無効化
//  2. 初回起動時の強制マイクミュート(shouldMuteInput=true)および英語警告バーを自動解除し、排他汎用ASIOラッパー(ASIO4ALL等)の自動選択によるPC音消えを未然に回避
//  3. 使用中ハードウェアのWindows再生(OUT)と録音(IN)のサンプルレート不一致を検出し、48000Hz等へ統一してASIO起動時のクロック反転によるcluster/VRChat/Discordの音消えを根治
//  4. Rubix 44 / UR44C / Scarlett 4i4 / MOTU M4 等の多チャンネル機では IN 1〜4 ＆ OUT 1〜4(2系統目のヘッドホン端子含む) を自動で有効化
//  5. 本体のメイン入出力に VocalGzzio Driver が誤選択されていたら実デバイスへ自動退避し、万一選択中なら発振防止ガードを作動
static juce::String syncStandaloneAudioForCluster (VocalGzzioProcessor& processor, bool forceEnableStreamOut, bool switchToSharedWasapi = false)
{
    if (! processor.isStandalone())
        return {};

    juce::String activeHwName;
   #if JucePlugin_Build_Standalone
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
    {
        if (auto* cur = holder->deviceManager.getCurrentAudioDevice())
            activeHwName = cur->getName();
        else
        {
            juce::AudioDeviceManager::AudioDeviceSetup s;
            holder->deviceManager.getAudioDeviceSetup (s);
            activeHwName = s.outputDeviceName.isNotEmpty() ? s.outputDeviceName : s.inputDeviceName;
        }
    }
   #endif

    juce::String realSpk, realMic, diagReport;
    const double sysSr = gz::StreamOut::inspectAndHealWindowsAudioForInterface (activeHwName, &realSpk, &realMic, &diagReport);
    double activeSr = processor.getSampleRate();

   #if JucePlugin_Build_Standalone
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
    {
        juce::AudioDeviceManager::AudioDeviceSetup setup;
        holder->deviceManager.getAudioDeviceSetup (setup);
        bool changed = false;

        // v5.4.1: JUCE標準の初回強制マイクミュート(shouldMuteInput=true)＋英語バナーを初回起動時に自動解除する。
        // （体験版は設定ファイルを跨いで保持しないため、プロセス起動ごとに最初の1回だけ自動解除する）
        static bool s_sessionMuteUnblocked = false;
        const bool hasSavedAudioSetup = (holder->settings != nullptr && holder->settings->containsKey ("audioSetup"));
        [[maybe_unused]] const bool hasMuteInitKey = (holder->settings != nullptr && holder->settings->containsKey ("gz_audio_init_v541"));
       #if VOCALGZZIO_TRIAL
        const bool shouldAutoUnmute = ! s_sessionMuteUnblocked;
       #else
        const bool shouldAutoUnmute = (! hasMuteInitKey && ! s_sessionMuteUnblocked);
       #endif
        if (shouldAutoUnmute)
        {
            s_sessionMuteUnblocked = true;
            if ((bool) holder->getMuteInputValue().getValue())
            {
                holder->getMuteInputValue().setValue (false);
                changed = true;
            }
            if (holder->settings != nullptr)
                holder->settings->setValue ("gz_audio_init_v541", true);
        }

        const bool autoPickedExclusiveWrapper = (! hasSavedAudioSetup
            && holder->deviceManager.getCurrentAudioDeviceType() == "ASIO"
            && isGenericExclusiveAsioWrapper (activeHwName));

        // 「🌐 全アプリ共存・安全共有モード」が押された場合、初回にASIO4ALL等の排他ラッパーが勝手に掴まれた場合、またはデバイスが開けない場合
        if (switchToSharedWasapi
            || autoPickedExclusiveWrapper
            || (holder->deviceManager.getCurrentAudioDevice() == nullptr && realSpk.isNotEmpty()))
        {
            holder->deviceManager.setCurrentAudioDeviceType ("Windows Audio", true);
            holder->deviceManager.getAudioDeviceSetup (setup);
            if (realSpk.isNotEmpty()) setup.outputDeviceName = realSpk;
            if (realMic.isNotEmpty()) setup.inputDeviceName  = realMic;
            if (sysSr >= 44100.0)     setup.sampleRate       = sysSr;
            setup.useDefaultInputChannels  = true;
            setup.useDefaultOutputChannels = true;
            holder->deviceManager.setAudioDeviceSetup (setup, true);
            changed = true;
        }
        else
        {
            // ★最重要：Roland Rubix等のASIOが44100Hzで開かれると、本体クロックが48000Hz→44100Hzへ切り替わり、
            // 48000Hzで再生中のclusterやブラウザのWindows標準音声(WDM)が突然消える！
            // そのためハードウェアWDM出力／既定スピーカーのサンプルレート(48000Hz等)へ自動同期する。
            bool needApply = false;

            // v5.4.1: Windows Audio 使用時に本体のメイン入力またはメイン出力に VocalGzzio Driver 自身が誤選択されていたら、
            // 自己ループ発振やヘッドホン無音を防ぐため実デバイスへ自動退避する。
            if (holder->deviceManager.getCurrentAudioDeviceType() == "Windows Audio")
            {
                if (setup.outputDeviceName.containsIgnoreCase ("VocalGzzio") && realSpk.isNotEmpty())
                {
                    setup.outputDeviceName = realSpk;
                    needApply = true;
                }
                if (setup.inputDeviceName.containsIgnoreCase ("VocalGzzio") && realMic.isNotEmpty())
                {
                    setup.inputDeviceName = realMic;
                    needApply = true;
                }
            }

            if (sysSr >= 44100.0 && std::abs (setup.sampleRate - sysSr) > 1.0)
            {
                setup.sampleRate = sysSr;
                needApply = true;
            }

            // 多チャンネル機（Roland Rubix 44 / Steinberg UR44C / Scarlett 4i4 / MOTU M4 等）で
            // IN 3-4 のマイク端子や OUT 3-4 のヘッドホン端子が使えるよう、最大4chまで自動的に有効化する
            if (auto* cur = holder->deviceManager.getCurrentAudioDevice())
            {
                const int numInNames  = cur->getInputChannelNames().size();
                const int numOutNames = cur->getOutputChannelNames().size();
                if (numInNames >= 3 && (setup.useDefaultInputChannels || setup.inputChannels.countNumberOfSetBits() <= 2))
                {
                    setup.inputChannels.clear();
                    setup.inputChannels.setRange (0, juce::jmin (4, numInNames), true);
                    setup.useDefaultInputChannels = false;
                    needApply = true;
                }
                if (numOutNames >= 4 && (setup.useDefaultOutputChannels || setup.outputChannels.countNumberOfSetBits() <= 2))
                {
                    setup.outputChannels.clear();
                    setup.outputChannels.setRange (0, juce::jmin (4, numOutNames), true);
                    setup.useDefaultOutputChannels = false;
                    needApply = true;
                }
            }

            // バッファサイズが極端に大きすぎる(>512)場合は低遅延な標準値へ整える
            if (setup.bufferSize > 512)
            {
                setup.bufferSize = 256;
                needApply = true;
            }

            if (needApply)
            {
                auto err = holder->deviceManager.setAudioDeviceSetup (setup, true);
                if (err.isEmpty())
                    changed = true;
            }
        }

        if (auto* cur = holder->deviceManager.getCurrentAudioDevice())
        {
            activeSr = cur->getCurrentSampleRate();
            activeHwName = cur->getName();
        }

        holder->deviceManager.getAudioDeviceSetup (setup);
        const bool virtLoop = setup.inputDeviceName.containsIgnoreCase ("VocalGzzio")
                           || setup.outputDeviceName.containsIgnoreCase ("VocalGzzio")
                           || activeHwName.containsIgnoreCase ("VocalGzzio");
        processor.setStandaloneVirtualLoopBlocked (virtLoop);

        if (changed)
            holder->saveAudioDeviceState();
    }
   #endif

    if (forceEnableStreamOut)
    {
        auto dev = processor.getStreamOut().findPreferredVirtualDevice();
       #if JUCE_WINDOWS
        if (dev.isEmpty())
        {
            gz::StreamOut::installVocalGzzioWdmDriver();
            dev = processor.getStreamOut().findPreferredVirtualDevice();
        }
       #endif
        if (dev.isNotEmpty())
            processor.setStreamOutput (true, dev);
    }
    else
    {
        processor.ensureStandaloneVirtualDriverActive();
    }

    juce::String msg = switchToSharedWasapi
        ? juce::String::fromUTF8 ("✅ 全アプリ共存・共有モード適用: ")
        : juce::String::fromUTF8 ("✅ 修復・同期完了: ");
    if (diagReport.isNotEmpty())
        msg += diagReport + " / ";
    else if (realSpk.isNotEmpty())
        msg += juce::String::fromUTF8 ("既定スピーカー=") + realSpk + " / ";
    msg += juce::String ((int) std::round (activeSr > 0.0 ? activeSr : (sysSr > 0.0 ? sysSr : 48000.0))) + "Hz同期";
    if (processor.getStreamOut().isRunning())
        msg += juce::String::fromUTF8 (" / 配信出力ON");
    return msg;
}

//==============================================================================
// v2.2.0 / v4.6.0 / v4.7.0 / v4.8.1 外部出力ブリッジパネル(VocalGzzio Driver (WDM) / SYNCROOM / VB-CABLE 同時出力)
// ＋ cluster・通話 音消え一発修復 ＆ 全アプリ共存共有モード ＆ 自分の耳への返しミュート ＆ IN1〜IN4マルチ入力切替
class StreamOutPanel : public juce::Component,
                       public EditorPopupLifecycleHook,
                       private juce::Timer
{
    std::shared_ptr<tip::Language> language;
public:
    explicit StreamOutPanel (VocalGzzioProcessor& p, std::shared_ptr<tip::Language> value) : language (std::move (value)), processor (p)
    {
        ownLnf.refreshPaletteColours();
        setLookAndFeel (&ownLnf);

        onButton.setClickingTogglesState (true);
        onButton.setButtonText (language->so_on());
        onButton.setColour (juce::TextButton::buttonOnColourId, Palette::green);
        onButton.setToggleState (processor.getStreamOut().isRunning(), juce::dontSendNotification);
        onButton.onClick = [this] { apply(); };
        addAndMakeVisible (onButton);

        monoButton.setClickingTogglesState (true);
        monoButton.setButtonText (language->T ("配信送出: モノラル", "Stream: Mono"));
        monoButton.setColour (juce::TextButton::buttonOnColourId, Palette::blue);
        monoButton.setToggleState (processor.getStreamOut().isForceMono(), juce::dontSendNotification);
        monoButton.onClick = [this]
        {
            processor.getStreamOut().setForceMono (monoButton.getToggleState());
        };
        addAndMakeVisible (monoButton);

        monMuteBtn.setClickingTogglesState (true);
        monMuteBtn.setColour (juce::TextButton::buttonOnColourId, Palette::salmon);
        monMuteBtn.setToggleState (processor.getMonitorMute(), juce::dontSendNotification);
        monMuteBtn.onClick = [this]
        {
            processor.setMonitorMute (monMuteBtn.getToggleState());
            refresh();
        };
        addAndMakeVisible (monMuteBtn);

       #if JUCE_WINDOWS
        installDrvButton.setButtonText (language->T ("📖 OBS・配信連携ガイド", "📖 OBS & Stream Guide"));
        installDrvButton.setColour (juce::TextButton::buttonColourId, Palette::ice.withAlpha (0.22f));
        installDrvButton.onClick = [this]
        {
            const juce::String title = language->T (
                "📖 OBS・配信・通話アプリ ゼロ遅延連携ガイド (VocalGzzio v5.5.0)",
                "📖 OBS & Streaming Zero-Latency Connection Guide (VocalGzzio v5.5.0)");
            const juce::String body = language->T (
                "【① 一番おすすめ・追加ソフト不要】OBS 標準 VST3 プラグイン直接読込\n"
                "OBS のマイク音声ソース ➔「フィルタ」➔「＋」➔「VST 2.x / VST3 プラグイン」から VocalGzzio を直接追加すると、仮想ケーブル不要・音ズレゼロで最高音質の歌枠配信が可能です。\n\n"
                "【② 機材内蔵】オーディオIF 内蔵ループバック機能\n"
                "AG03/AG06・UR22C・Rubix・Scarlett・MOTU M2/M4・Volt 等のループバック機能を使うと、単体起動版 VocalGzzio の歌声と内蔵BGMをそのまま配信アプリへ送れます。\n\n"
                "【③ Discord / VRChat / cluster / 通話アプリ連携】外部仮想ケーブル\n"
                "VB-CABLE または Yamaha SYNCROOM Driver 等を導入済みの環境では、この画面の送出先に選択するだけで ASIO 低遅延モニターのまま通話・メタバースへ同時送出できます。\n\n"
                "※ Windows 11 の最新カーネル保護・署名審査への適合に万全を期すため、独自仮想ドライバの同梱は次期以降のロードマップへ一旦見送り、現在は安定実績の高い OBS 標準 VST3 プラグイン直接読込・オーディオIF内蔵ループバック・外部仮想ケーブル（VB-CABLE / Yamaha SYNCROOM Driver 等）によるゼロ遅延連携をご案内しております。",
                "[1. Recommended - No Extra Software] Direct VST3 Plugin in OBS\n"
                "In OBS, right-click your Mic Audio source -> Filters -> '+' -> VST Plugin, and load VocalGzzio directly for zero-latency, zero-drift vocal streaming.\n\n"
                "[2. Hardware Built-in] Audio Interface Loopback\n"
                "Use your audio interface's built-in Loopback (AG03/AG06, UR22C, Rubix, Scarlett, MOTU M2/M4, Volt, etc.) to route Standalone VocalGzzio + BGM straight to your broadcast.\n\n"
                "[3. Discord / VRChat / cluster / Voice Chat] External Virtual Cables\n"
                "If VB-CABLE or Yamaha SYNCROOM Driver is installed, select it as the destination here to bridge processed vocals while monitoring on ASIO.\n\n"
                "Note: To ensure full compliance with the latest Windows 11 kernel protections and driver signing reviews, bundling a custom virtual driver has been deferred to a future roadmap release. We currently recommend direct OBS VST3 loading, audio interface loopback, or proven external virtual cables (VB-CABLE / Yamaha SYNCROOM Driver).");
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon,
                                                    title, body, language->T ("閉じる", "Close"));
        };
        addAndMakeVisible (installDrvButton);
       #endif

        clusterFixBtn.setButtonText (language->T ("🛠 cluster・通話 音消え一発修復 (クロック同期＋スピーカー復元)",
                                                  "🛠 Fix cluster/Call Audio Loss (Sync Clock + Restore Speaker)"));
        clusterFixBtn.setColour (juce::TextButton::buttonColourId, Palette::green.withAlpha (0.28f));
        clusterFixBtn.onClick = [this]
        {
            lastFixMsg = syncStandaloneAudioForCluster (processor, true, false);
            reloadDevices (false);
            onButton.setToggleState (processor.getStreamOut().isRunning(), juce::dontSendNotification);
            refresh();
        };
        addAndMakeVisible (clusterFixBtn);

        sharedModeBtn.setButtonText (language->T ("🌐 全アプリ共存・共有モード (USBマイク/VR/排他ASIO用)",
                                                  "🌐 Shared Audio Mode (For USB Mic / VR / Exclusive ASIO)"));
        sharedModeBtn.setColour (juce::TextButton::buttonColourId, Palette::blue.withAlpha (0.25f));
        sharedModeBtn.onClick = [this]
        {
            lastFixMsg = syncStandaloneAudioForCluster (processor, true, true);
            reloadDevices (false);
            onButton.setToggleState (processor.getStreamOut().isRunning(), juce::dontSendNotification);
            refresh();
        };
        addAndMakeVisible (sharedModeBtn);

        inRouteBtn.setColour (juce::TextButton::buttonColourId, Palette::green.withAlpha (0.22f));
        inRouteBtn.onClick = [this]
        {
            // 0(Auto) -> 1(IN1) -> 2(IN2) -> 5(IN3) -> 6(IN4) -> 3(Sum) -> 4(Stereo)
            static const int kOrder[7] = { 0, 1, 2, 5, 6, 3, 4 };
            const int cur = processor.getInputRouteMode();
            int nextIdx = 0;
            for (int i = 0; i < 7; ++i)
                if (kOrder[i] == cur) { nextIdx = (i + 1) % 7; break; }
            processor.setInputRouteMode (kOrder[nextIdx]);
            refresh();
        };
        addAndMakeVisible (inRouteBtn);

        mainOutMonoBtn.setClickingTogglesState (true);
        mainOutMonoBtn.setColour (juce::TextButton::buttonOnColourId, Palette::blue);
        mainOutMonoBtn.setToggleState (processor.getOutputMonoMode(), juce::dontSendNotification);
        mainOutMonoBtn.onClick = [this]
        {
            processor.setOutputMonoMode (mainOutMonoBtn.getToggleState());
            refresh();
        };
        addAndMakeVisible (mainOutMonoBtn);

        audioDevBtn.setButtonText (language->T ("⚙ 音声デバイス・チャンネル設定", "⚙ Audio Device & Channels"));
        audioDevBtn.setColour (juce::TextButton::buttonColourId, Palette::yellow.withAlpha (0.22f));
        audioDevBtn.onClick = [this]
        {
            launchStandaloneAudioMonoDialog (processor, language);
        };
        addAndMakeVisible (audioDevBtn);

        devLabel.setText (language->so_dev(), juce::dontSendNotification);
        devLabel.setColour (juce::Label::textColourId, Palette::ink);
        addAndMakeVisible (devLabel);

        reloadDevices (false);
        devBox.onChange = [this] { if (onButton.getToggleState()) apply(); };
        addAndMakeVisible (devBox);

        status.setJustificationType (juce::Justification::centredLeft);
        status.setColour (juce::Label::textColourId, Palette::inkSoft);
        addAndMakeVisible (status);

        hint.setText (language->T (
            "OBS配信は「フィルタ -> VSTプラグイン直接読込」または機器ループバックが追加ソフト不要・遅延ゼロで推奨されます。\n"
            "※ Discord・VRChat・cluster等へ単体起動版から送る場合は外部仮想ケーブル（VB-CABLE / Yamaha SYNCROOM Driver 等）を選択してください（詳細は右上の「配信ガイド」）。",
            "For OBS streaming, loading VocalGzzio directly as an OBS Mic VST3 Filter (or using hardware loopback) gives zero drift with no extra software.\n"
            "For Discord, VRChat, or cluster from Standalone, select VB-CABLE or Yamaha SYNCROOM Driver above (click 'Stream Guide' for details)."),
            juce::dontSendNotification);
        hint.setColour (juce::Label::textColourId, Palette::inkSoft);
        addAndMakeVisible (hint);

        setSize (660, 276);
        refresh();
        startTimerHz (4);
    }

    ~StreamOutPanel() override { setLookAndFeel (nullptr); }

    void detachBeforeEditorDestroyed() noexcept override
    {
        detached = true;
        stopTimer();
        onButton.onClick       = nullptr;
        monoButton.onClick     = nullptr;
        monMuteBtn.onClick     = nullptr;
        installDrvButton.onClick = nullptr;
        clusterFixBtn.onClick  = nullptr;
        sharedModeBtn.onClick  = nullptr;
        inRouteBtn.onClick     = nullptr;
        mainOutMonoBtn.onClick = nullptr;
        audioDevBtn.onClick    = nullptr;
        devBox.onChange        = nullptr;
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (Palette::panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
        g.setColour (Palette::panelLn);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 6.0f, 1.0f);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (10);
        auto row1 = b.removeFromTop (30);
        onButton.setBounds (row1.removeFromLeft (114));
        row1.removeFromLeft (6);
        monoButton.setBounds (row1.removeFromLeft (138));
        row1.removeFromLeft (6);
        monMuteBtn.setBounds (row1.removeFromLeft (204));
        row1.removeFromLeft (6);
        status.setBounds (row1);
        b.removeFromTop (6);
        auto row2 = b.removeFromTop (28);
        devLabel.setBounds (row2.removeFromLeft (64));
       #if JUCE_WINDOWS
        installDrvButton.setBounds (row2.removeFromRight (166));
        row2.removeFromRight (6);
       #endif
        devBox.setBounds (row2);
        b.removeFromTop (6);
        auto rowFix = b.removeFromTop (30);
        const int fixW = (rowFix.getWidth() - 6) * 54 / 100;
        clusterFixBtn.setBounds (rowFix.removeFromLeft (fixW));
        rowFix.removeFromLeft (6);
        sharedModeBtn.setBounds (rowFix);
        b.removeFromTop (6);
        auto row3 = b.removeFromTop (30);
        inRouteBtn.setBounds (row3.removeFromLeft (216));
        row3.removeFromLeft (6);
        mainOutMonoBtn.setBounds (row3.removeFromLeft (184));
        row3.removeFromLeft (6);
        audioDevBtn.setBounds (row3);
        b.removeFromTop (6);
        hint.setBounds (b);
    }

private:
    void reloadDevices (bool preferVocalGzzio)
    {
        devBox.clear (juce::dontSendNotification);
        auto names = processor.getStreamOut().getOutputDeviceNames();
        for (int i = 0; i < names.size(); ++i) devBox.addItem (names[i], i + 1);
        if (names.isEmpty())
        {
            devBox.addItem (language->so_none(), 1);
            devBox.setEnabled (false);
            onButton.setEnabled (false);
            return;
        }
        devBox.setEnabled (true);
        onButton.setEnabled (true);
        auto wanted = preferVocalGzzio ? processor.getStreamOut().findVocalGzzioDriverDevice()
                                       : processor.getStreamDeviceWanted();
        if (wanted.isEmpty() || ! gz::StreamOut::isVirtualLoopbackName (wanted))
            wanted = processor.getStreamOut().findPreferredVirtualDevice();
        const int idx = names.indexOf (wanted);
        devBox.setSelectedId (idx >= 0 ? idx + 1 : 1, juce::dontSendNotification);
    }

    void apply()
    {
        processor.setStreamOutput (onButton.getToggleState(), devBox.getText());
        refresh();
    }

    void timerCallback() override
    {
        if (detached)
            return;
        if (processor.isStandalone() && processor.isStreamOutputWanted() && ! processor.getStreamOut().isRunning())
        {
            if (++watchdogTicks >= 8) // 2秒ごとにUSB抜き差し・スリープ復帰からの自動再接続を監視
            {
                watchdogTicks = 0;
                processor.ensureStandaloneVirtualDriverActive();
            }
        }
        else
        {
            watchdogTicks = 0;
        }
        if (! isShowing())
            return;
        refresh();
    }

    void refresh()
    {
        auto& so = processor.getStreamOut();
        juce::String t;
        if (processor.isStandaloneVirtualLoopBlocked())
            t = language->T ("本体入出力にVocalGzzio Driverが選択中のため発振防止で配信送出を一時停止中",
                             "Stream Out paused to prevent loop (VocalGzzio Driver selected as main I/O)");
        else if (processor.getFeedbackGuardTripped())
            t = language->T ("ループバック発振を自動遮断 (返しミュートON・配信継続中)", "Feedback Loop Guard Active (Self-Monitor Muted)");
        else if (lastFixMsg.isNotEmpty())
            t = lastFixMsg;
        else if (so.isRunning())
            t = language->so_run_txt() + " (" + juce::String ((int) so.getDeviceSampleRate()) + "Hz)";
        else if (onButton.getToggleState())
            t = language->so_fail_txt() + " " + so.getLastError();
        else
            t = language->so_off_txt();
        if (status.getText() != t) status.setText (t, juce::dontSendNotification);
        if (onButton.getToggleState() != so.isRunning() && ! onButton.getToggleState())
            onButton.setToggleState (so.isRunning(), juce::dontSendNotification);

        const bool mm = processor.getMonitorMute();
        monMuteBtn.setToggleState (mm, juce::dontSendNotification);
        monMuteBtn.setButtonText (mm
            ? language->T ("モニター返し: ミュート中", "Self Monitor: MUTED")
            : language->T ("モニター返し: ON (クリックで消音)", "Self Monitor: ON"));

        const int rMode = juce::jlimit (0, 6, processor.getInputRouteMode());
        const int autoCh = processor.getAutoCenterChannel();
        juce::String inLabelJa, inLabelEn;
        switch (rMode)
        {
            case 0:
                inLabelJa = juce::String::fromUTF8 ("入力: 自動モノラル [現在 IN") + juce::String (autoCh + 1) + "]";
                inLabelEn = "Mic In: Auto Mono [IN" + juce::String (autoCh + 1) + "]";
                break;
            case 1:
                inLabelJa = juce::String::fromUTF8 ("入力: IN1(左) 固定モノラル");
                inLabelEn = "Mic In: Input 1 Mono";
                break;
            case 2:
                inLabelJa = juce::String::fromUTF8 ("入力: IN2(右/Solo) 固定モノラル");
                inLabelEn = "Mic In: Input 2 Mono";
                break;
            case 5:
                inLabelJa = juce::String::fromUTF8 ("入力: IN3(Rubix44等) 固定モノラル");
                inLabelEn = "Mic In: Input 3 Mono";
                break;
            case 6:
                inLabelJa = juce::String::fromUTF8 ("入力: IN4(Rubix44等) 固定モノラル");
                inLabelEn = "Mic In: Input 4 Mono";
                break;
            case 3:
                inLabelJa = juce::String::fromUTF8 ("入力: 全マイク合成モノラル (IN1-4)");
                inLabelEn = "Mic In: All Mic Sum Mono";
                break;
            default:
                inLabelJa = juce::String::fromUTF8 ("入力: ステレオ 1+2 分離");
                inLabelEn = "Mic In: Stereo 1+2";
                break;
        }
        inRouteBtn.setButtonText (language->T (inLabelJa.toRawUTF8(), inLabelEn.toRawUTF8()));

        const bool outM = processor.getOutputMonoMode();
        mainOutMonoBtn.setToggleState (outM, juce::dontSendNotification);
        mainOutMonoBtn.setButtonText (outM
            ? language->T ("本体出力: モノラル (ON)", "Main Out: Mono (ON)")
            : language->T ("本体出力: ステレオ (クリックでモノ化)", "Main Out: Stereo (Click for Mono)"));
    }

    GzzioLnF ownLnf;                        // 子より後に破棄されるよう先頭に置く
    VocalGzzioProcessor& processor;
    bool detached { false };
    int watchdogTicks { 0 };
    juce::String lastFixMsg;
    juce::TextButton onButton, monoButton, monMuteBtn, installDrvButton, clusterFixBtn, sharedModeBtn, inRouteBtn, mainOutMonoBtn, audioDevBtn;
    juce::Label devLabel, status, hint;
    juce::ComboBox devBox;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StreamOutPanel)
};

//==============================================================================
// v4.6.0 / v4.7.0 / v4.8.1 全インターフェース対応 入力(IN1〜IN4)・出力 モノラル／ステレオ切替 ＆ cluster・通話修復パネル
class RouteOutPanel : public juce::Component,
                      public EditorPopupLifecycleHook,
                      private juce::Timer
{
    std::shared_ptr<tip::Language> language;
public:
    explicit RouteOutPanel (VocalGzzioProcessor& p, std::shared_ptr<tip::Language> value, bool embeddedInDialog = false)
        : language (std::move (value)), processor (p), isEmbedded (embeddedInDialog)
    {
        ownLnf.refreshPaletteColours();
        setLookAndFeel (&ownLnf);

        titleLabel.setText (language->T ("オーディオI/O 入出力ルーティング ＆ 通話・配信設定",
                                         "Audio Interface I/O Routing & Call/Stream Setup"),
                            juce::dontSendNotification);
        titleLabel.setColour (juce::Label::textColourId, Palette::ink);
        addAndMakeVisible (titleLabel);

        outSectionLabel.setText (language->T ("■ 出力（スピーカー／ヘッドホン OUT 1-4／配信出力）のモノラル・ステレオ切替",
                                              "Output (Speakers / Headphones OUT 1-4 / Stream) Mono & Stereo"),
                                 juce::dontSendNotification);
        outSectionLabel.setColour (juce::Label::textColourId, Palette::ink);
        addAndMakeVisible (outSectionLabel);

        outStereoBtn.setClickingTogglesState (true);
        outStereoBtn.setRadioGroupId (4602);
        outStereoBtn.setButtonText (language->T ("出力: ステレオ（通常の立体音響・広がりあり）",
                                                 "Output: Stereo (Normal spatial stereo)"));
        outStereoBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
        outStereoBtn.onClick = [this]
        {
            if (outStereoBtn.getToggleState())
            {
                processor.setOutputMonoMode (false);
                refresh();
            }
        };
        addAndMakeVisible (outStereoBtn);

        outMonoBtn.setClickingTogglesState (true);
        outMonoBtn.setRadioGroupId (4602);
        outMonoBtn.setButtonText (language->T ("出力: モノラル（左右同一 L=R ／ 通話・cluster・VRChat最適）",
                                               "Output: Mono (Identical L=R / Best for mono apps)"));
        outMonoBtn.setColour (juce::TextButton::buttonOnColourId, Palette::blue);
        outMonoBtn.onClick = [this]
        {
            if (outMonoBtn.getToggleState())
            {
                processor.setOutputMonoMode (true);
                refresh();
            }
        };
        addAndMakeVisible (outMonoBtn);

        if (processor.isStandalone())
        {
            clusterFixBtn.setButtonText (language->T ("cluster・通話 音消え修復 (48kHz同期＋スピーカー復元＋配信ON)",
                                                      "Fix cluster/Call Audio Loss (Sync Clock + Restore Speaker)"));
            clusterFixBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
            clusterFixBtn.onClick = [this]
            {
                fixStatusText = syncStandaloneAudioForCluster (processor, true, false);
                refresh();
            };
            addAndMakeVisible (clusterFixBtn);

            sharedModeBtn.setButtonText (language->T ("安全共有モードへ切替 (WASAPI共有・USBマイク/VR機器用)",
                                                      "Switch to Safe Shared Mode (WASAPI Shared for USB Mics / VR)"));
            sharedModeBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
            sharedModeBtn.onClick = [this]
            {
                fixStatusText = syncStandaloneAudioForCluster (processor, true, true);
                refresh();
            };
            addAndMakeVisible (sharedModeBtn);

            monMuteBtn.setClickingTogglesState (true);
            monMuteBtn.setColour (juce::TextButton::buttonOnColourId, Palette::salmon);
            monMuteBtn.setToggleState (processor.getMonitorMute(), juce::dontSendNotification);
            monMuteBtn.onClick = [this]
            {
                processor.setMonitorMute (monMuteBtn.getToggleState());
                refresh();
            };
            addAndMakeVisible (monMuteBtn);
        }

        inSectionLabel.setText (language->T ("■ マイク入力端子切替（IN 1〜IN 4 自動追従／個別固定／複数マイク合成）",
                                             "Microphone Input Port Routing (Auto IN 1-4 / Fixed / Multi-Mic Sum)"),
                                juce::dontSendNotification);
        inSectionLabel.setColour (juce::Label::textColourId, Palette::ink);
        addAndMakeVisible (inSectionLabel);

        static const int kRouteValues[7] = { 0, 1, 2, 5, 6, 3, 4 };
        const char* ja[7] = {
            "自動モノラル（IN 1〜IN 4 のうち入力があるマイク端子を自動追従して中央 L+R へ）",
            "IN 1 固定 (左 / Mic 1: 標準XLR端子)",
            "IN 2 固定 (右 / Mic 2: Solo第4世代・2ch目)",
            "IN 3 固定 (3ch目: Rubix44・UR44C・4i4・M4)",
            "IN 4 固定 (4ch目: Rubix44・UR44C・4i4・M4)",
            "全マイク合成 (IN 1〜4 自動ミックス中央)",
            "ステレオ 1+2 分離 (左右そのまま処理)"
        };
        const char* en[7] = {
            "Mic Input: Auto Mono (Auto-detects active mic on IN 1..4 and centers to L+R)",
            "Mic Input: IN 1 Mono (Left / Standard XLR)",
            "Mic Input: IN 2 Mono (Right / Scarlett Solo XLR)",
            "Mic Input: IN 3 Mono (Ch 3: Rubix44/UR44C/4i4/M4)",
            "Mic Input: IN 4 Mono (Ch 4: Rubix44/UR44C/4i4/M4)",
            "Mic Input: All Mic Sum (Mix IN 1..4 to L+R)",
            "Mic Input: Stereo 1+2 (Keep L/R separate)"
        };
        for (int i = 0; i < 7; ++i)
        {
            const int routeVal = kRouteValues[i];
            auto& b = routeBtns[(size_t) i];
            b.setClickingTogglesState (true);
            b.setRadioGroupId (4601);
            b.setButtonText (language->T (ja[i], en[i]));
            b.setColour (juce::TextButton::buttonOnColourId, Palette::green);
            b.setToggleState (processor.getInputRouteMode() == routeVal, juce::dontSendNotification);
            b.onClick = [this, i, routeVal]
            {
                if (routeBtns[(size_t) i].getToggleState())
                {
                    processor.setInputRouteMode (routeVal);
                    refresh();
                }
            };
            addAndMakeVisible (b);
        }

        if (processor.isStandalone() && ! isEmbedded)
        {
            openDevBtn.setButtonText (language->T ("スタンドアロン 音声デバイス・入出力チャンネル設定を開く",
                                                   "Open Standalone Audio Device & Channel Settings"));
            openDevBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
            openDevBtn.onClick = [this]
            {
                launchStandaloneAudioMonoDialog (processor, language);
            };
            addAndMakeVisible (openDevBtn);
        }

        statusLabel.setColour (juce::Label::textColourId, Palette::inkSoft);
        addAndMakeVisible (statusLabel);

        setSize (640, processor.isStandalone() ? (isEmbedded ? 416 : 456) : 346);
        refresh();
        startTimerHz (5);
    }

    ~RouteOutPanel() override { setLookAndFeel (nullptr); }

    void detachBeforeEditorDestroyed() noexcept override
    {
        detached = true;
        stopTimer();
        outStereoBtn.onClick  = nullptr;
        outMonoBtn.onClick    = nullptr;
        clusterFixBtn.onClick = nullptr;
        sharedModeBtn.onClick = nullptr;
        monMuteBtn.onClick    = nullptr;
        openDevBtn.onClick    = nullptr;
        for (auto& b : routeBtns)
            b.onClick = nullptr;
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour (Palette::panel);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
        g.setColour (Palette::panelLn);
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 6.0f, 1.0f);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (10);
        titleLabel.setBounds (b.removeFromTop (22));
        b.removeFromTop (4);
        outSectionLabel.setBounds (b.removeFromTop (20));
        b.removeFromTop (2);
        auto outRow = b.removeFromTop (30);
        const int halfW = (outRow.getWidth() - 8) / 2;
        outMonoBtn.setBounds (outRow.removeFromLeft (halfW));
        outRow.removeFromLeft (8);
        outStereoBtn.setBounds (outRow);
        if (processor.isStandalone())
        {
            b.removeFromTop (4);
            auto fixRow = b.removeFromTop (28);
            const int fixLeftW = (fixRow.getWidth() - 6) * 53 / 100;
            clusterFixBtn.setBounds (fixRow.removeFromLeft (fixLeftW));
            fixRow.removeFromLeft (6);
            sharedModeBtn.setBounds (fixRow);
            b.removeFromTop (4);
            monMuteBtn.setBounds (b.removeFromTop (28));
        }
        b.removeFromTop (6);
        inSectionLabel.setBounds (b.removeFromTop (20));
        b.removeFromTop (2);
        // 0: Auto Mono (1行)
        routeBtns[0].setBounds (b.removeFromTop (28));
        b.removeFromTop (3);
        // 1 & 2: IN 1 / IN 2 (2列)
        {
            auto r12 = b.removeFromTop (28);
            const int w = (r12.getWidth() - 6) / 2;
            routeBtns[1].setBounds (r12.removeFromLeft (w));
            r12.removeFromLeft (6);
            routeBtns[2].setBounds (r12);
        }
        b.removeFromTop (3);
        // 3 & 4: IN 3 / IN 4 (2列)
        {
            auto r34 = b.removeFromTop (28);
            const int w = (r34.getWidth() - 6) / 2;
            routeBtns[3].setBounds (r34.removeFromLeft (w));
            r34.removeFromLeft (6);
            routeBtns[4].setBounds (r34);
        }
        b.removeFromTop (3);
        // 5 & 6: 全マイク合成 / ステレオ分離 (2列)
        {
            auto r56 = b.removeFromTop (28);
            const int w = (r56.getWidth() - 6) / 2;
            routeBtns[5].setBounds (r56.removeFromLeft (w));
            r56.removeFromLeft (6);
            routeBtns[6].setBounds (r56);
        }
        b.removeFromTop (3);
        if (processor.isStandalone() && ! isEmbedded)
        {
            b.removeFromTop (3);
            openDevBtn.setBounds (b.removeFromTop (30));
        }
        b.removeFromTop (2);
        statusLabel.setBounds (b);
    }

private:
    void timerCallback() override
    {
        if (detached || ! isShowing())
            return;
        refresh();
    }

    void refresh()
    {
        static const int kRouteValues[7] = { 0, 1, 2, 5, 6, 3, 4 };
        const int mode = processor.getInputRouteMode();
        const int autoCh = processor.getAutoCenterChannel();
        const bool outMono = processor.getOutputMonoMode();
        outMonoBtn.setToggleState (outMono, juce::dontSendNotification);
        outStereoBtn.setToggleState (! outMono, juce::dontSendNotification);
        for (int i = 0; i < 7; ++i)
            routeBtns[(size_t) i].setToggleState (mode == kRouteValues[i], juce::dontSendNotification);

        if (processor.isStandalone())
        {
            const bool mm = processor.getMonitorMute();
            monMuteBtn.setToggleState (mm, juce::dontSendNotification);
            monMuteBtn.setButtonText (mm
                ? language->T ("モニター返しミュート: ON（配信・通話先へは送出 ／ 自分のヘッドホンは消音）",
                               "Self-Monitor Mute: ON (Voice sent to stream/call, muted in your headphones)")
                : language->T ("モニター返しミュート: OFF（自分の声をヘッドホンでモニター ／ 二重に聴こえる時はON）",
                               "Self-Monitor Mute: OFF (Click to mute your own voice in headphones during calls)"));
        }

        if (processor.getFeedbackGuardTripped())
        {
            statusLabel.setText (language->T (
                "ループバック／ハウリング発振を自動検知したため「モニター返しミュート」を自動ONにしました（配信出力は継続中）",
                "Hardware Loopback / Feedback oscillation detected. Self-Monitor Mute auto-enabled to protect your ears."),
                juce::dontSendNotification);
            return;
        }

        if (fixStatusText.isNotEmpty())
        {
            statusLabel.setText (fixStatusText, juce::dontSendNotification);
            return;
        }

        juce::String st;
        if (mode == 0)
        {
            st = language->T ("状態: 自動検出により 入力", "Status: Auto-centering Input ")
               + juce::String (autoCh + 1)
               + language->T (" のマイクをモノラル中央(L+R)へ出力中", " to Mono Center (L+R)");
        }
        else if (mode == 1)
            st = language->T ("状態: 入力1 (IN 1) をモノラル中央(L+R)へ固定中", "Status: Input 1 fixed to Mono Center (L+R)");
        else if (mode == 2)
            st = language->T ("状態: 入力2 (IN 2) をモノラル中央(L+R)へ固定中", "Status: Input 2 fixed to Mono Center (L+R)");
        else if (mode == 5)
            st = language->T ("状態: 入力3 (IN 3) をモノラル中央(L+R)へ固定中", "Status: Input 3 fixed to Mono Center (L+R)");
        else if (mode == 6)
            st = language->T ("状態: 入力4 (IN 4) をモノラル中央(L+R)へ固定中", "Status: Input 4 fixed to Mono Center (L+R)");
        else if (mode == 3)
            st = language->T ("状態: 全マイク(IN 1〜4)を合成してモノラル中央(L+R)へ出力中", "Status: Summing active mics to Mono Center (L+R)");
        else
            st = language->T ("状態: 入力=ステレオ 1+2 分離（左右そのまま）", "Status: Input = Stereo 1+2 (Unchanged)");

        st += outMono
            ? language->T (" ／ 出力: モノラル (L=R)", " / Output: Mono (L=R)")
            : language->T (" ／ 出力: ステレオ", " / Output: Stereo");
        statusLabel.setText (st, juce::dontSendNotification);
    }

    GzzioLnF ownLnf;
    VocalGzzioProcessor& processor;
    bool detached { false };
    bool isEmbedded { false };
    juce::String fixStatusText;
    juce::Label titleLabel, outSectionLabel, inSectionLabel, statusLabel;
    std::array<juce::TextButton, 7> routeBtns;
    juce::TextButton outMonoBtn, outStereoBtn, clusterFixBtn, sharedModeBtn, monMuteBtn, openDevBtn;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RouteOutPanel)
};

//==============================================================================
// v4.8.0 ステージ＆スタジオ統合パネル
//  柱①：🎵 カラオケ・BGMプレイヤー内蔵（キー変更±6半音・ピッチ補正連動・声優先BGMダッキング・WDM混音選択）
//  柱②：🔴 1クリックWAV録音 ＆ ⏪ 直前30秒さかのぼり保存（完成音Wet＋素の声Dryを24bit WAV同時保存）
//  柱③：🎯 5秒声質ターゲット診断（AIオートオーブ調律：あなたの声×5種の理想ターゲット差分を自動調律）
//  柱④：🛡 絶叫セーフティガード（-0.5dBFS突発爆音防止） ＆ 😷 咳払い瞬間ミュート（8ms無音遮断）
class StageStudioPanel : public juce::Component,
                         public EditorPopupLifecycleHook,
                         private juce::Timer
{
    std::shared_ptr<tip::Language> language;
public:
    StageStudioPanel (VocalGzzioContent& ownerContent, VocalGzzioProcessor& p,
                      std::shared_ptr<tip::Language> value, juce::Rectangle<int> anchorBounds = {})
        : language (std::move (value)), owner (ownerContent), safeOwner (&ownerContent), processor (p), popupAnchorBounds (anchorBounds)
    {
        ownLnf.refreshPaletteColours();
        setLookAndFeel (&ownLnf);

        detailExpanded = ((int) processor.getUiStateProperty ("ui_stage_detail", 0) != 0);

        detailFoldBtn.setClickingTogglesState (true);
        detailFoldBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
        detailFoldBtn.setColour (juce::TextButton::buttonOnColourId, Palette::ice.withAlpha (0.32f));
        detailFoldBtn.setToggleState (detailExpanded, juce::dontSendNotification);
        detailFoldBtn.setTooltip (language->T (
            "詳細パラメータ群（帯域優先・伴奏追従・発声補正・サビ自動検知・カスタムSE・部屋鳴り/リップ/ブレス制御）を折りたたみ／展開します（折りたたみ中もONにした効果はそのまま有効です）。",
            "Fold or expand advanced vocal & mix controls (Unmask, Rider, Vocal Expression Engines, Auto-Chorus, Custom SEs, Room/Lip/Breath guards). Active effects remain active while folded."));
        detailFoldBtn.onClick = [this]
        {
            if (detached)
                return;
            detailExpanded = detailFoldBtn.getToggleState();
            processor.setUiStateProperty ("ui_stage_detail", detailExpanded ? 1 : 0);
            applyDetailVisibility();
            updatePanelHeight();
            refresh();
        };
        addAndMakeVisible (detailFoldBtn);

        miniBarLaunchBtn.setButtonText (language->T ("ミニバー表示", "Mini-Bar View"));
        miniBarLaunchBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
        miniBarLaunchBtn.setTooltip (language->T (
            "OBSや歌詞・コメント欄の隅に配置できるコンパクトな配信ミニバー画面（520×115px・最前面固定対応）に切り替えます。",
            "Switch to the compact Streaming Mini-Bar (520x115 px, optional Always-on-Top pin) for OBS, lyrics, and chat."));
        miniBarLaunchBtn.onClick = [this]
        {
            auto safeContent = safeOwner;
            if (auto* cb = findParentComponentOfClass<juce::CallOutBox>())
                cb->dismiss();
            juce::MessageManager::callAsync ([safeContent]
            {
                if (safeContent != nullptr)
                    safeContent->requestMiniBarMode (true);
            });
        };
        addAndMakeVisible (miniBarLaunchBtn);

        // ---- セクション01：伴奏プレイヤー ＆ アプリ別音声取込 ＆ セットリスト ----
        loadBgmBtn.setButtonText (language->T ("音源読込...", "Open BGM..."));
        loadBgmBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
        loadBgmBtn.onClick = [this] { browseBgmFile(); };
        addAndMakeVisible (loadBgmBtn);

        appAudioBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
        appAudioBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
        appAudioBtn.setTooltip (language->T (
            "Windows上の特定アプリ（ブラウザ / YouTube / カラオケアプリ等）の音声のみを直接取り込み、ボーカル除去・キー変更(±6半音)・コード追従ハモリ・ダッキング・録音へ統合します（Discord通話や自分の声の回り込みなし）。",
            "Captures audio directly from a single running app (Chrome/YouTube/Edge/Karaoke) without Discord or VocalGzzio feedback, routing it through Vocal Cancel, Key Shift, Chord-Follow Harmony, Ducking, and Recording."));
        appAudioBtn.onClick = [this] { openAppAudioPopup(); };
        addAndMakeVisible (appAudioBtn);

        demoBgmBtn.setButtonText (language->T ("デモ伴奏", "Demo BGM"));
        demoBgmBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
        demoBgmBtn.onClick = [this]
        {
            if (processor.isAppAudioCapturing())
                processor.stopAppAudioCapture();
            processor.loadBuiltinDemoBgm();
            processor.setBgmPlaying (true);
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (demoBgmBtn);

        playBgmBtn.setClickingTogglesState (true);
        playBgmBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
        playBgmBtn.onClick = [this]
        {
            if (processor.isAppAudioCapturing())
            {
                processor.stopAppAudioCapture();
                playBgmBtn.setToggleState (false, juce::dontSendNotification);
                refresh();
                owner.repaint();
                return;
            }
            if (! processor.hasBgmLoaded())
                processor.loadBuiltinDemoBgm();
            processor.setBgmPlaying (playBgmBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (playBgmBtn);

        rewBgmBtn.setButtonText (language->T ("先頭", "Top"));
        rewBgmBtn.onClick = [this] { processor.rewindBgm(); refresh(); };
        addAndMakeVisible (rewBgmBtn);

        loopBgmBtn.setClickingTogglesState (true);
        loopBgmBtn.setButtonText (language->T ("ループ", "Loop"));
        loopBgmBtn.setColour (juce::TextButton::buttonOnColourId, Palette::blue);
        loopBgmBtn.setToggleState (processor.isBgmLooping(), juce::dontSendNotification);
        loopBgmBtn.onClick = [this] { processor.setBgmLooping (loopBgmBtn.getToggleState()); };
        addAndMakeVisible (loopBgmBtn);

        addSetlistBtn.setButtonText (language->T ("+登録", "+Add"));
        addSetlistBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
        addSetlistBtn.onClick = [this]
        {
            if (! processor.hasBgmLoaded())
                processor.loadBuiltinDemoBgm();
            processor.addCurrentSongToSetlist();
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (addSetlistBtn);

        setlistMenuBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
        setlistMenuBtn.onClick = [this] { openSetlistPopup(); };
        addAndMakeVisible (setlistMenuBtn);

        keyDownBtn.setButtonText (language->T ("♭ -1半音", "♭ -1 Semi"));
        keyDownBtn.onClick = [this] { processor.setBgmPitchSemi (processor.getBgmPitchSemi() - 1); refresh(); };
        addAndMakeVisible (keyDownBtn);

        keyZeroBtn.setButtonText (language->T ("±0原曲", "Orig (0)"));
        keyZeroBtn.onClick = [this] { processor.setBgmPitchSemi (0); refresh(); };
        addAndMakeVisible (keyZeroBtn);

        keyUpBtn.setButtonText (language->T ("♯ +1半音", "♯ +1 Semi"));
        keyUpBtn.onClick = [this] { processor.setBgmPitchSemi (processor.getBgmPitchSemi() + 1); refresh(); };
        addAndMakeVisible (keyUpBtn);

        vocalCancelBtn.setClickingTogglesState (true);
        vocalCancelBtn.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
        vocalCancelBtn.setToggleState (processor.getBgmVocalCancel(), juce::dontSendNotification);
        vocalCancelBtn.onClick = [this]
        {
            processor.setBgmVocalCancel (vocalCancelBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (vocalCancelBtn);

        bgmGuideBtn.setClickingTogglesState (true);
        bgmGuideBtn.setColour (juce::TextButton::buttonOnColourId, Palette::ice);
        bgmGuideBtn.setToggleState (processor.getBgmGuideMonitorOn(), juce::dontSendNotification);
        bgmGuideBtn.setTooltip (language->T (
            "裏ガイドボーカル分離：配信出力(OBS)やWAV録音にはボーカルを除去した伴奏のみを送り、ヘッドホン返しモニターにのみ抽出・キー変更済みの原曲ガイドボーカルを再生します（Shift+クリックでガイド音量変更）。",
            "Guide Vocal Monitor: Cancels the original vocal from Stream/WAV recordings while routing the extracted, key-shifted guide vocal exclusively to your headphones (Shift+Click to adjust level)."));
        bgmGuideBtn.onClick = [this]
        {
            if (juce::ModifierKeys::currentModifiers.isShiftDown() || juce::ModifierKeys::currentModifiers.isPopupMenu())
            {
                bgmGuideBtn.setToggleState (processor.getBgmGuideMonitorOn(), juce::dontSendNotification);
                juce::PopupMenu m;
                m.addSectionHeader (language->T ("裏ガイドボーカル（ヘッドホン専用ガイド再生）", "Guide Vocal Monitor Level"));
                const int curPct = juce::roundToInt (processor.getBgmGuideMonitorLevel() * 100.0f);
                m.addItem (1, language->T ("裏ガイドボーカル ON / OFF 切替", "Toggle Guide Vocal Monitor"), true, processor.getBgmGuideMonitorOn());
                m.addSeparator();
                m.addItem (40,  language->T ("ガイド音量: 40% (控えめ)", "Guide Level: 40% (Subtle)"), true, std::abs (curPct - 40) <= 8);
                m.addItem (65,  language->T ("ガイド音量: 65% (標準)", "Guide Level: 65% (Standard)"), true, std::abs (curPct - 65) <= 8);
                m.addItem (95,  language->T ("ガイド音量: 95% (明瞭)", "Guide Level: 95% (Clear)"), true, std::abs (curPct - 95) <= 8);
                m.addItem (125, language->T ("ガイド音量: 125% (大きめ)", "Guide Level: 125% (Loud)"), true, curPct >= 110);
                juce::Component::SafePointer<StageStudioPanel> safe (this);
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&bgmGuideBtn),
                                 [safe] (int res)
                                 {
                                     if (safe == nullptr || res <= 0) return;
                                     if (res == 1) safe->processor.toggleBgmGuideMonitorOn();
                                     else { safe->processor.setBgmGuideMonitorLevel ((float) res * 0.01f); safe->processor.setBgmGuideMonitorOn (true); }
                                     safe->refresh();
                                     safe->owner.repaint();
                                 });
                return;
            }
            processor.setBgmGuideMonitorOn (bgmGuideBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (bgmGuideBtn);

        syncKeyBtn.setClickingTogglesState (true);
        syncKeyBtn.setButtonText (language->T ("キー連動", "Sync Key"));
        syncKeyBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
        syncKeyBtn.setToggleState (processor.getBgmSyncKey(), juce::dontSendNotification);
        syncKeyBtn.onClick = [this] { processor.setBgmSyncKey (syncKeyBtn.getToggleState()); };
        addAndMakeVisible (syncKeyBtn);

        autoKeyBpmBtn.setButtonText (language->T ("キー＆BPM反映", "Apply Key/BPM"));
        autoKeyBpmBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
        autoKeyBpmBtn.onClick = [this]
        {
            if (! processor.hasBgmLoaded())
                processor.loadBuiltinDemoBgm();
            else
                processor.analyzeBgmKeyAndBpm();
            processor.applyBgmAutoKeyBpm();
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (autoKeyBpmBtn);

        bgmVolSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        bgmVolSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 22);
        bgmVolSlider.setRange (-36.0, 6.0, 0.5);
        bgmVolSlider.setTextValueSuffix (" dB");
        bgmVolSlider.setValue (processor.getBgmGainDb(), juce::dontSendNotification);
        bgmVolSlider.onValueChange = [this] { processor.setBgmGainDb ((float) bgmVolSlider.getValue()); };
        addAndMakeVisible (bgmVolSlider);

        bgmDuckSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        bgmDuckSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 54, 22);
        bgmDuckSlider.setRange (0.0, 100.0, 1.0);
        bgmDuckSlider.setTextValueSuffix (" %");
        bgmDuckSlider.setValue (processor.getBgmDuckAmt() * 100.0f, juce::dontSendNotification);
        bgmDuckSlider.onValueChange = [this] { processor.setBgmDuckAmt ((float) bgmDuckSlider.getValue() * 0.01f); };
        addAndMakeVisible (bgmDuckSlider);

        bgmRouteBtn.setClickingTogglesState (true);
        bgmRouteBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
        bgmRouteBtn.setToggleState (processor.getBgmToStream(), juce::dontSendNotification);
        bgmRouteBtn.onClick = [this]
        {
            processor.setBgmToStream (bgmRouteBtn.getToggleState());
            refresh();
        };
        addAndMakeVisible (bgmRouteBtn);

        bgmUnmaskBtn.setClickingTogglesState (true);
        bgmUnmaskBtn.setColour (juce::TextButton::buttonOnColourId, Palette::ice);
        bgmUnmaskBtn.setToggleState (processor.getBgmUnmaskOn(), juce::dontSendNotification);
        bgmUnmaskBtn.setTooltip (language->T ("歌っている瞬間だけ、声と重なる伴奏センター(Mid)帯域をピンポイントで最大-5.0dB減衰させ、伴奏の迫力を維持したままボーカルを前面に配置します。",
                                              "Dynamically carves out only the active vocal frequencies in the BGM's Mid channel by up to -5.0 dB so your voice sits clearly in front."));
        bgmUnmaskBtn.onClick = [this]
        {
            processor.setBgmUnmaskOn (bgmUnmaskBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (bgmUnmaskBtn);

        bgmRiderBtn.setClickingTogglesState (true);
        bgmRiderBtn.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
        bgmRiderBtn.setToggleState (processor.getBgmVocalRiderOn(), juce::dontSendNotification);
        bgmRiderBtn.setTooltip (language->T ("伴奏の音量推移に合わせてボーカルフェーダーを自動追従（静かなパートは馴染ませ、音圧の高いサビは最大+3.5dB自動リフト）します。",
                                             "Automatically rides your vocal gain (-2.5 dB to +3.5 dB) following the backing track's energy from quiet verses to loud choruses."));
        bgmRiderBtn.onClick = [this]
        {
            processor.setBgmVocalRiderOn (bgmRiderBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (bgmRiderBtn);

        syncOffsetSlider.setSliderStyle (juce::Slider::LinearHorizontal);
        syncOffsetSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
        syncOffsetSlider.setRange (-300.0, 300.0, 1.0);
        syncOffsetSlider.setDoubleClickReturnValue (true, 0.0);
        syncOffsetSlider.setTextValueSuffix (" ms");
        syncOffsetSlider.setValue ((double) processor.getSyncOffsetMs(), juce::dontSendNotification);
        syncOffsetSlider.setTooltip (language->T (
            "OBS配信や外部カラオケ併用時の声と伴奏のタイミング（音ズレ）を1ms単位で補正します。＋側でマイク音声を遅らせ、−側で内蔵伴奏を遅らせます（ダブルクリックで0ms）。",
            "Aligns vocal and backing track timing in 1 ms steps (-300 to +300 ms). Positive (+) delays mic vocal output; negative (-) delays built-in BGM output (double-click for 0 ms)."));
        syncOffsetSlider.onValueChange = [this]
        {
            processor.setSyncOffsetMs (juce::roundToInt (syncOffsetSlider.getValue()));
            repaint();
        };
        addAndMakeVisible (syncOffsetSlider);

        syncZeroBtn.setButtonText (language->T ("0ms", "0ms"));
        syncZeroBtn.setTooltip (language->T ("音ズレ補正を 0 ms（遅延なし）にリセットします。", "Reset sync offset to 0 ms."));
        syncZeroBtn.onClick = [this]
        {
            syncOffsetSlider.setValue (0.0, juce::sendNotificationSync);
            refresh();
        };
        addAndMakeVisible (syncZeroBtn);

        syncCalibBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
        syncCalibBtn.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
        syncCalibBtn.setTooltip (language->T (
            "ヘッドホンまたはスピーカーにマイクを近づけて実行すると、短いパルス音を1回再生してオーディオIF往復＋DSP処理遅延を実測し、最適な補正値(ms)を自動設定します。",
            "Hold your mic near your headphones/speakers and click to emit a short pulse, measure round-trip + DSP latency, and automatically set the optimal Sync Offset (ms)."));
        syncCalibBtn.onClick = [this]
        {
            processor.startSyncAutoCalibration();
            refresh();
        };
        addAndMakeVisible (syncCalibBtn);

        // ---- セクション02：マルチトラックWAV録音 ・ 直前30秒保存 ・ SNS動画出力 ・ 声質カルテ ----
        wavRecBtn.setClickingTogglesState (true);
        wavRecBtn.setColour (juce::TextButton::buttonColourId, Palette::salmon.withAlpha (0.20f));
        wavRecBtn.setColour (juce::TextButton::buttonOnColourId, Palette::salmon);
        wavRecBtn.onClick = [this]
        {
            processor.toggleWavRecording();
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (wavRecBtn);

        retroSaveBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
        retroSaveBtn.onClick = [this]
        {
            processor.saveRetroWavRecording();
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (retroSaveBtn);

        snsVideoBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
        snsVideoBtn.setColour (juce::TextButton::buttonOnColourId, Palette::salmon);
        snsVideoBtn.setTooltip (language->T (
            "直近の録音テイクまたは直前30秒バッファから、X / YouTube用の横型動画(16:9)、Shorts / TikTok用の縦型動画(9:16)、またはDry/Wet比較動画(.mp4 / -14 LUFS自動ラウドネス調整済)を書き出します。",
            "Exports the latest recorded take or 30s retroactive buffer directly to an H.264/AAC .mp4 visualizer video (16:9 X/YouTube, 9:16 Shorts/TikTok, or Dry->Wet Before/After comparison) with -14 LUFS auto-mastering."));
        snsVideoBtn.onClick = [this] { openSnsVideoPopup(); };
        addAndMakeVisible (snsVideoBtn);

        vocalKarteBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
        vocalKarteBtn.setColour (juce::TextButton::buttonOnColourId, Palette::ice);
        vocalKarteBtn.setTooltip (language->T (
            "歌唱中のピッチ正確度・ロングトーン安定度・抑揚表現力・倍音明瞭度をリアルタイム解析し、診断サマリーおよびHTMLレポート（Vocal Karte）を出力します。",
            "Real-time Vocal Score & Voice Karte Report: Tracks Pitch Accuracy, Long-Tone Stability, Expressiveness & Harmonic Presence (0-100 pts, Rank B to SSS) and exports an HTML report."));
        vocalKarteBtn.onClick = [this] { openVocalKartePopup(); };
        addAndMakeVisible (vocalKarteBtn);

        openRecDirBtn.setButtonText (language->T ("保存先", "Folder"));
        openRecDirBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
        openRecDirBtn.onClick = [this]
        {
            processor.getRecordingsDirectory().startAsProcess();
        };
        addAndMakeVisible (openRecDirBtn);

        autoMasterBtn.setClickingTogglesState (true);
        autoMasterBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
        autoMasterBtn.setToggleState (processor.getRecAutoMaster(), juce::dontSendNotification);
        autoMasterBtn.onClick = [this]
        {
            processor.setRecAutoMaster (autoMasterBtn.getToggleState());
            refresh();
        };
        addAndMakeVisible (autoMasterBtn);

        globalHotkeyBtn.setClickingTogglesState (true);
        globalHotkeyBtn.setColour (juce::TextButton::buttonOnColourId, Palette::ice);
        globalHotkeyBtn.setToggleState (processor.getGlobalHotkeysOn(), juce::dontSendNotification);
        globalHotkeyBtn.setTooltip (language->T (
            "単体起動(Standalone)時、OBSやブラウザ等が最前面にあるバックグラウンド状態や日本語IME入力中でも動作するグローバルホットキーを有効にします。\n"
            "・Ctrl+Shift+M : 咳ミュート切替  /  F9長押し : 押している間だけミュート\n"
            "・Ctrl+Shift+T : 歌枠/雑談MC切替 / Ctrl+Shift+S : サビ演出切替 / Ctrl+Shift+V : 声質プリセット切替 / Ctrl+Shift+R : 直前30秒保存",
            "Enables background IME-immune global hotkeys in Standalone mode even while OBS, browser, or Japanese IME is focused:\n"
            "- Ctrl+Shift+M: Toggle Cough Mute / Hold F9: Push-to-Cough-Mute\n"
            "- Ctrl+Shift+T: Sing <-> Talk MC / Ctrl+Shift+S: Chorus Boost / Ctrl+Shift+V: Voice Character / Ctrl+Shift+R: Save Last 30s WAV"));
        globalHotkeyBtn.onClick = [this]
        {
            processor.setGlobalHotkeysOn (globalHotkeyBtn.getToggleState());
            refresh();
        };
        addAndMakeVisible (globalHotkeyBtn);

        hotkeyInfoBtn.setButtonText ("?");
        hotkeyInfoBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
        hotkeyInfoBtn.setTooltip (language->T ("グローバルホットキーの割り当て一覧を表示します。", "Show background global hotkey shortcut list."));
        hotkeyInfoBtn.onClick = [this] { showHotkeyGuideDialog(); };
        addAndMakeVisible (hotkeyInfoBtn);

        // ---- セクション03：5秒声質ターゲット診断 ＆ マイクモデリング ----
        static const char* const kTargetJa[5] = {
            "透明感ウィスパー",
            "ボーカルリード",
            "ブライトポップ",
            "ウォームロー",
            "アコースティック"
        };
        static const char* const kTargetEn[5] = {
            "Whisper Air",
            "Lead Vocal",
            "Bright Pop",
            "Warm Low",
            "Acoustic"
        };
        for (int i = 0; i < 5; ++i)
        {
            auto& b = diagBtns[(size_t) i];
            b.setButtonText (language->T (kTargetJa[i], kTargetEn[i]));
            b.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
            b.onClick = [this, i]
            {
                processor.runVoiceTargetDiagnosis (i);
                owner.syncArgonOrbFromParams();
                owner.repaint();
                refresh();
            };
            addAndMakeVisible (b);
        }

        // ---- マイク・モデリング（0=OFF, 1=800G, 2=U87, 3=SM7B, 4=Binaural） ----
        for (int i = 0; i < 5; ++i)
        {
            auto& mb = micModBtns[(size_t) i];
            mb.setButtonText (juce::String::fromUTF8 (VocalGzzioProcessor::getMicModelName (i, language->english)));
            mb.setColour (juce::TextButton::buttonOnColourId, i == 0 ? Palette::blue : Palette::ice);
            mb.onClick = [this, i]
            {
                processor.setMicModelMode (i);
                refresh();
                owner.repaint();
            };
            addAndMakeVisible (mb);
        }

        // ---- 歌唱表現・発声補正エンジン群 ----
        upwardAirBtn.setClickingTogglesState (true);
        upwardAirBtn.setColour (juce::TextButton::buttonOnColourId, Palette::ice);
        upwardAirBtn.setToggleState (processor.getUpwardAirOn(), juce::dontSendNotification);
        upwardAirBtn.setTooltip (language->T ("大声のピークは潰さず、小声・ウィスパー・語尾の余韻(-54〜-14dBFS)を下から最大+5.2dB持ち上げ、高域の倍音エアー(5.2kHz+)を付加します。",
                                              "Lifts quiet vocal details and breathy tails (-54 to -14 dBFS) from below by up to +5.2 dB without squashing loud peaks, plus gated Dolby-A harmonic air."));
        upwardAirBtn.onClick = [this]
        {
            processor.setUpwardAirOn (upwardAirBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (upwardAirBtn);

        pitchSweetSpotBtn.setClickingTogglesState (true);
        pitchSweetSpotBtn.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
        pitchSweetSpotBtn.setToggleState (processor.getPitchSweetSpotOn(), juce::dontSendNotification);
        pitchSweetSpotBtn.setTooltip (language->T ("基本周波数(Hz)をリアルタイム追跡し、高音域では中低域の厚み(+3.6dB)を補強して3.3kHzの硬さを抑え、低音域では低域の膨らみを引き締めます。",
                                                   "Tracks fundamental pitch in real time: adds lower-body warmth and tames 3.3 kHz throat pinch on high notes, while tightening chest boominess on low notes."));
        pitchSweetSpotBtn.onClick = [this]
        {
            processor.setPitchSweetSpotOn (pitchSweetSpotBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (pitchSweetSpotBtn);

        singerCueBtn.setClickingTogglesState (true);
        singerCueBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
        singerCueBtn.setToggleState (processor.getSingerCueMonitorOn(), juce::dontSendNotification);
        singerCueBtn.setTooltip (language->T ("配信・録音WAVの音質は変えず、ヘッドホン返しモニターのみ骨伝導こもり帯域(210Hz)を減衰させ、ピッチが取りやすい2.45kHz帯域を明瞭にします。",
                                              "Monitor-only cue enhancer (broadcast & recorded WAV untouched): cuts 210 Hz bone-conduction mud and enhances 2.45 kHz pitch-lock clarity in your headphones."));
        singerCueBtn.onClick = [this]
        {
            processor.setSingerCueMonitorOn (singerCueBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (singerCueBtn);

        vocalCharBtn.setColour (juce::TextButton::buttonOnColourId, Palette::salmon);
        vocalCharBtn.setTooltip (language->T (
            "ゼロ遅延・フォルマント＆倍音キャラクター切替：追加遅延0.0msで5段階のキャラクター（OFF / クール低音 / スイート高音 / ウィスパーAir / パワフルロック）を切り替えます（Shift+クリックで一覧選択）。",
            "Zero-Latency Formant & Harmonic Character (0.0 ms latency): Switches between OFF, Cool Low, Sweet High, Whisper Air, and Rock Drive (Shift+Click for menu)."));
        vocalCharBtn.onClick = [this]
        {
            if (juce::ModifierKeys::currentModifiers.isShiftDown() || juce::ModifierKeys::currentModifiers.isPopupMenu())
            {
                juce::PopupMenu m;
                m.addSectionHeader (language->T ("フォルマント＆倍音キャラクター (0.0ms)", "Formant & Harmonic Character (0.0ms)"));
                const int cur = processor.getVocalCharPreset();
                for (int i = 0; i < 5; ++i)
                    m.addItem (10 + i, juce::String::fromUTF8 (VocalGzzioProcessor::getVocalCharPresetName (i, language->english)), true, cur == i);
                juce::Component::SafePointer<StageStudioPanel> safe (this);
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&vocalCharBtn),
                                 [safe] (int res)
                                 {
                                     if (safe == nullptr || res < 10 || res >= 15) return;
                                     safe->processor.setVocalCharPreset (res - 10);
                                     safe->processor.updateObsNowPlayingOverlayFile();
                                     safe->refresh();
                                     safe->owner.repaint();
                                 });
                return;
            }
            processor.cycleVocalCharPreset();
            processor.updateObsNowPlayingOverlayFile();
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (vocalCharBtn);

        symDoublerBtn.setClickingTogglesState (true);
        symDoublerBtn.setColour (juce::TextButton::buttonOnColourId, Palette::ice);
        symDoublerBtn.setToggleState (processor.getSymphonicDoublerOn(), juce::dontSendNotification);
        symDoublerBtn.setTooltip (language->T (
            "シンフォニック・ダブラー：センターの芯（Mid）は無傷のまま、左右（Side）に非対称ハース遅延（8.8ms / 14.2ms）と逆相マイクロピッチ変調によるダブルトラックを生成します。",
            "Zero-Latency Symphonic Doubler: Keeps Center (Mid) 100% phase-pure while generating asymmetric Haas stereo taps (8.8 ms L / 14.2 ms R) with quadrature micro-pitch modulation."));
        symDoublerBtn.onClick = [this]
        {
            processor.setSymphonicDoublerOn (symDoublerBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (symDoublerBtn);

        tailVibratoBtn.setClickingTogglesState (true);
        tailVibratoBtn.setColour (juce::TextButton::buttonOnColourId, Palette::ice);
        tailVibratoBtn.setToggleState (processor.getTailVibratoOn(), juce::dontSendNotification);
        tailVibratoBtn.setTooltip (language->T ("180ms以上持続するロングトーン語尾を自動検知し、自然なビブラート（5.5Hzピッチ＋音量＋フォルマント変調）をフェードイン付加します。",
                                                "Detects sustained notes (>180 ms) and fades in natural 5.5 Hz pitch + amplitude + formant vibrato on flat tails, or regularizes uneven natural vibrato."));
        tailVibratoBtn.onClick = [this]
        {
            processor.setTailVibratoOn (tailVibratoBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (tailVibratoBtn);

        vowelAlignBtn.setClickingTogglesState (true);
        vowelAlignBtn.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
        vowelAlignBtn.setToggleState (processor.getVowelAlignOn(), juce::dontSendNotification);
        vowelAlignBtn.setTooltip (language->T ("発声中の母音（あ・い・う・え・お）のF1/F2フォルマント比率をリアルタイム解析し、「い・え」の細さや「う・お」のこもりを自動補正して声色の厚みを揃えます。",
                                               "Tracks F1/F2 vowel formant ratios in real time to add warm body and tame nasal glare on thin vowels (/i/, /e/) while opening up muffled vowels (/u/, /o/)."));
        vowelAlignBtn.onClick = [this]
        {
            processor.setVowelAlignOn (vowelAlignBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (vowelAlignBtn);

        onsetGrooveBtn.setClickingTogglesState (true);
        onsetGrooveBtn.setColour (juce::TextButton::buttonOnColourId, Palette::salmon);
        onsetGrooveBtn.setToggleState (processor.getOnsetGrooveOn(), juce::dontSendNotification);
        onsetGrooveBtn.setTooltip (language->T ("フレーズ先頭35msの発声アタックを検出し、弱い入りは1.2〜3.8kHzの輪郭を補強し、強すぎる破裂音は滑らかに整えます。",
                                                "Shapes the first 35 ms of vocal phrase and syllable onsets: firms up hesitant attacks with 1.2-3.8 kHz articulation snap while rounding off harsh bursts."));
        onsetGrooveBtn.onClick = [this]
        {
            processor.setOnsetGrooveOn (onsetGrooveBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (onsetGrooveBtn);

        mixBridgeBtn.setClickingTogglesState (true);
        mixBridgeBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
        mixBridgeBtn.setToggleState (processor.getMixVoiceBridgeOn(), juce::dontSendNotification);
        mixBridgeBtn.setTooltip (language->T ("換声点・ファルセットで倍音が薄くなった瞬間に第2・第3倍音を補填して地声と裏声の繋がりを滑らかにし、高音時にオクターブ下のサブ倍音をわずかに添えます。",
                                               "Detects falsetto/passaggio harmonic drop-off to synthesize 2nd/3rd harmonics for seamless mix-voice bridging, plus a subtle -1 octave sub-chest anchor on high notes."));
        mixBridgeBtn.onClick = [this]
        {
            processor.setMixVoiceBridgeOn (mixBridgeBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (mixBridgeBtn);

        micDistStabBtn.setClickingTogglesState (true);
        micDistStabBtn.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
        micDistStabBtn.setToggleState (processor.getMicDistStabilizerOn(), juce::dontSendNotification);
        micDistStabBtn.setTooltip (language->T (
            "マイク距離・近接効果スタビライザー：マイク接近時の近接効果（185Hzの低域膨張）を自動減衰し、離れた際は中低域の厚み・3.15kHz明瞭度・音量を自動補正して一定の距離感を維持します。",
            "Mic Distance & Proximity Stabilizer: Automatically tames 185 Hz proximity boom when too close to the mic and restores body warmth + 3.15 kHz presence + level when moving away."));
        micDistStabBtn.onClick = [this]
        {
            processor.setMicDistStabilizerOn (micDistStabBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (micDistStabBtn);

        // ---- セクション04：ライブ演出 ・ 効果音サンプラー ・ 配信セーフティガード ----
        coughBtn.setClickingTogglesState (true);
        coughBtn.setColour (juce::TextButton::buttonOnColourId, Palette::salmon);
        coughBtn.onClick = [this]
        {
            processor.setCoughMute (coughBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (coughBtn);

        screamGuardBtn.setClickingTogglesState (true);
        screamGuardBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
        screamGuardBtn.onClick = [this]
        {
            processor.setScreamGuardOn (screamGuardBtn.getToggleState());
            refresh();
        };
        addAndMakeVisible (screamGuardBtn);

        lipDeclickBtn.setClickingTogglesState (true);
        lipDeclickBtn.setColour (juce::TextButton::buttonOnColourId, Palette::ice);
        lipDeclickBtn.setToggleState (processor.getLipDeclickOn(), juce::dontSendNotification);
        lipDeclickBtn.onClick = [this]
        {
            processor.setLipDeclickOn (lipDeclickBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (lipDeclickBtn);

        roomDereverbBtn.setClickingTogglesState (true);
        roomDereverbBtn.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
        roomDereverbBtn.setToggleState (processor.getRoomDereverbOn(), juce::dontSendNotification);
        roomDereverbBtn.setTooltip (language->T ("ゼロ遅延で部屋の反響成分や460Hz付近の箱鳴り感を減衰させ、デッドな録音環境に近づけます。",
                                                 "Zero-latency room de-reverb: strips away muddy room reflections and 460 Hz boxiness without dulling vocal attacks."));
        roomDereverbBtn.onClick = [this]
        {
            processor.setRoomDereverbOn (roomDereverbBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (roomDereverbBtn);

        breathCtrlBtn.setClickingTogglesState (true);
        breathCtrlBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
        breathCtrlBtn.setToggleState (processor.getBreathControlOn(), juce::dontSendNotification);
        breathCtrlBtn.setTooltip (language->T ("コンプ前のブレス（息継ぎ）音量を適度に抑え、母音と子音（サ行・ツ行）を分離制御して高域の刺さりを防ぎます。",
                                               "Automatically tames loud breaths before compression and separates tonal vowels from sibilants to prevent harshness (Velvet Split)."));
        breathCtrlBtn.onClick = [this]
        {
            processor.setBreathControlOn (breathCtrlBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (breathCtrlBtn);

        micSafuBtn.setClickingTogglesState (false);
        micSafuBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
        micSafuBtn.setTooltip (language->T ("追加遅延0.0msで「あー」発声中のパリパリ・チリチリ放電音、劣化した風防スポンジのサフー共鳴尾、スピーカー擦れ歪みを除去します（クリックで OFF ➔ 標準 ➔ 強力）。",
                                            "Zero-latency (0.0ms) suppression of mid-vowel capsule crackle bursts, degraded foam chuffing tails, and rub-and-buzz (click to cycle OFF -> Auto -> Deep)."));
        micSafuBtn.onClick = [this]
        {
            processor.cycleMicSafuMode();
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (micSafuBtn);

        chorusBoostBtn.setClickingTogglesState (true);
        chorusBoostBtn.setColour (juce::TextButton::buttonOnColourId, Palette::salmon);
        chorusBoostBtn.setToggleState (processor.getChorusBoostMode(), juce::dontSendNotification);
        chorusBoostBtn.onClick = [this]
        {
            processor.setChorusBoostMode (chorusBoostBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (chorusBoostBtn);

        autoChorusBtn.setClickingTogglesState (true);
        autoChorusBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
        autoChorusBtn.setToggleState (processor.getAutoChorusMode(), juce::dontSendNotification);
        autoChorusBtn.onClick = [this]
        {
            processor.setAutoChorusMode (autoChorusBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (autoChorusBtn);

        autoApplauseBtn.setClickingTogglesState (true);
        autoApplauseBtn.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
        autoApplauseBtn.setToggleState (processor.getAutoApplauseOn(), juce::dontSendNotification);
        autoApplauseBtn.setTooltip (language->T (
            "オート拍手演出：伴奏の再生完了時、または5秒以上の歌唱後に1.6秒のアウトロ静寂を検知した際、自動で拍手歓声SEを再生します。",
            "Auto-Applause Director: Automatically triggers Applause SE when a backing track finishes or 1.6 s after completing a vocal performance (>=5 s singing)."));
        autoApplauseBtn.onClick = [this]
        {
            processor.setAutoApplauseOn (autoApplauseBtn.getToggleState());
            refresh();
            owner.repaint();
        };
        addAndMakeVisible (autoApplauseBtn);

        static const char* const kSeJa[4] = { "拍手歓声", "キラキラ", "ドラム", "チャイム" };
        static const char* const kSeEn[4] = { "Applause", "Sparkle",  "Drumroll", "Chime" };
        for (int i = 0; i < 4; ++i)
        {
            auto& sb = seBtns[(size_t) i];
            sb.setButtonText (language->T (kSeJa[i], kSeEn[i]));
            sb.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
            sb.onClick = [this, i]
            {
                if (processor.getActiveLiveSe() == i)
                    processor.stopLiveSe();
                else
                    processor.triggerLiveSe (i);
                refresh();
                owner.repaint();
            };
            addAndMakeVisible (sb);
        }

        customSeMenuBtn.setButtonText (language->T ("カスタムSE ▼", "Custom SE ▼"));
        customSeMenuBtn.setTooltip (language->T ("任意の音声ファイル（.wav / .mp3 / .flac / .ogg / .aiff）を4つのカスタムSEスロットへ割り当て・管理するメニューを開きます。",
                                                 "Open menu to load, replace, or clear your own audio files (.wav / .mp3 / .flac / .ogg / .aiff) in the 4 Custom SE slots."));
        customSeMenuBtn.onClick = [this] { openCustomSeMenu(); };
        addAndMakeVisible (customSeMenuBtn);

        for (int i = 0; i < 4; ++i)
        {
            auto& cb = customSeBtns[(size_t) i];
            cb.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
            cb.setTooltip (language->T ("カスタムSEスロット（.wav / .mp3 / .flac / .ogg / .aiff）。未割当時はクリックでファイル選択、割当後はクリックで再生／停止します。",
                                        "Custom SE slot (.wav / .mp3 / .flac / .ogg / .aiff). Click when empty to load a file, or click when loaded to trigger/stop playback."));
            cb.onClick = [this, i]
            {
                if (! processor.hasCustomSeLoaded (i) || juce::ModifierKeys::currentModifiers.isShiftDown() || juce::ModifierKeys::currentModifiers.isPopupMenu())
                {
                    browseCustomSeFile (i);
                }
                else
                {
                    if (processor.getActiveLiveSe() == 4 + i)
                        processor.stopLiveSe();
                    else
                        processor.triggerLiveSe (4 + i);
                    refresh();
                    owner.repaint();
                }
            };
            addAndMakeVisible (cb);
        }

        applyDetailVisibility();
        setSize (780, detailExpanded ? 786 : 622);
        refresh();
        startTimerHz (10);
    }

    ~StageStudioPanel() override { setLookAndFeel (nullptr); }

    void paint (juce::Graphics& g) override
    {
        const auto boundsF = getLocalBounds().toFloat();
        g.setColour (Palette::panel);
        g.fillRoundedRectangle (boundsF, 8.0f);
        g.setColour (Palette::panelLn.withAlpha (0.75f));
        g.drawRoundedRectangle (boundsF.reduced (0.5f), 8.0f, 1.0f);

        if (! topBarTitleRect.isEmpty())
        {
            auto hdr = topBarTitleRect;
            auto pill = hdr.removeFromLeft (58).reduced (0, 4).toFloat();
            g.setColour (Palette::ice.withAlpha (0.14f));
            g.fillRoundedRectangle (pill, 4.0f);
            g.setColour (Palette::ice.withAlpha (0.45f));
            g.drawRoundedRectangle (pill, 4.0f, 1.0f);
            g.setColour (Palette::ice);
            g.setFont (GzzioLnF::uiFont (11.0f, true));
            g.drawText ("STUDIO", pill, juce::Justification::centred, false);

            hdr.removeFromLeft (8);
            g.setColour (Palette::ink);
            g.setFont (GzzioLnF::uiFont (15.0f, true));
            g.drawFittedText (language->T ("ステージ＆スタジオ コンソール",
                                           "Stage & Studio Console"),
                              hdr, juce::Justification::centredLeft, 1, 0.90f);
        }

        auto drawSectionCard = [&] (juce::Rectangle<int> r, const char* numTag, juce::Colour accent,
                                    const juce::String& title, const juce::String& specRight)
        {
            const auto rf = r.toFloat();
            g.setColour (Palette::panel2.withAlpha (0.94f));
            g.fillRoundedRectangle (rf, 6.0f);

            // 落ち着いた1pxヘアライン枠＋上部リムハイライト
            g.setColour (Palette::panelLn.withAlpha (0.48f));
            g.drawRoundedRectangle (rf.reduced (0.5f), 6.0f, 1.0f);
            g.setColour (Palette::ink.withAlpha (0.04f));
            g.drawHorizontalLine (r.getY() + 1, rf.getX() + 6.0f, rf.getRight() - 6.0f);

            // セクション番号ピルバッジ
            const juce::Rectangle<float> badge (rf.getX() + 10.0f, rf.getY() + 7.0f, 26.0f, 18.0f);
            g.setColour (accent.withAlpha (0.15f));
            g.fillRoundedRectangle (badge, 3.5f);
            g.setColour (accent.withAlpha (0.55f));
            g.drawRoundedRectangle (badge, 3.5f, 1.0f);
            g.setColour (accent);
            g.setFont (GzzioLnF::uiFont (11.5f, true));
            g.drawText (numTag, badge, juce::Justification::centred, false);

            // セクション見出し
            g.setColour (Palette::ink);
            g.setFont (GzzioLnF::uiFont (14.0f, true));
            g.drawText (title, r.withX (r.getX() + 44).withY (r.getY() + 4).withWidth (r.getWidth() - 210).withHeight (24),
                        juce::Justification::centredLeft, false);

            // 右側スペック表記
            if (specRight.isNotEmpty())
            {
                g.setColour (Palette::inkSoft.withAlpha (0.78f));
                g.setFont (GzzioLnF::uiFont (11.5f, false));
                g.drawText (specRight, r.withX (r.getRight() - 170).withY (r.getY() + 4).withWidth (158).withHeight (24),
                            juce::Justification::centredRight, false);
            }
        };

        drawSectionCard (secBgmRect, "01", Palette::green,
                         language->T ("伴奏プレイヤー ＆ アプリ音取込",
                                      "Backing Track Player & App Audio Capture"),
                         language->T ("Key ±6 / Sync ±300ms", "Key ±6 / Sync ±300ms"));
        drawSectionCard (secRecRect, "02", Palette::salmon,
                         language->T ("マルチトラック録音 ・ 動画出力 ・ 声質カルテ",
                                      "Multi-Track WAV, Video Export & Vocal Karte"),
                         language->T ("24-bit WAV / MP4 / HTML", "24-bit WAV / MP4 / HTML"));
        drawSectionCard (secDiagRect, "03", Palette::yellow,
                         detailExpanded
                             ? language->T ("声質ターゲット診断 ・ マイクモデリング ・ 発声補正",
                                            "Voice Target Diagnosis, Mic Modeling & Vocal Shaping")
                             : language->T ("声質ターゲット診断 ＆ マイクモデリング",
                                            "Voice Target Diagnosis & Studio Mic Modeling"),
                         language->T ("Zero-Latency DSP", "Zero-Latency DSP"));
        drawSectionCard (secGuardRect, "04", Palette::ice,
                         detailExpanded
                             ? language->T ("ライブ演出 ・ 効果音サンプラー（8枠）＆ 配信ガード",
                                            "Chorus Director, 8-Slot SE Sampler & Stream Safety")
                             : language->T ("ライブ演出 ・ 効果音サンプラー ＆ 配信ガード",
                                            "Chorus Director, SE Sampler & Stream Safety"),
                         language->T ("-0.5 dBFS True-Peak", "-0.5 dBFS True-Peak"));

        // BGM状態＆プログレスバー描画
        {
            g.setColour (Palette::ink);
            g.setFont (GzzioLnF::uiFont (13.5f, true));
            const float dur = processor.getBgmDurationSec();
            const float cur = dur * processor.getBgmProgress();
            auto fmtTime = [] (float s)
            {
                const int tot = juce::jmax (0, (int) std::round (s));
                return juce::String (tot / 60) + ":" + juce::String (tot % 60).paddedLeft ('0', 2);
            };
            const juce::String liveChord = processor.getDetectedBgmChordName();
            const juce::String chordBadge = liveChord.isNotEmpty() ? ("  [" + liveChord + "]") : juce::String();
            const juce::String bgmInfo = processor.isAppAudioCapturing()
                ? (language->T ("アプリ音取込中: ", "App Audio: ") + processor.getAppAudioLabel() + chordBadge)
                : (processor.getBgmTitle()
                   + (dur > 0.1f ? ("  [" + fmtTime (cur) + " / " + fmtTime (dur) + "]") : "")
                   + chordBadge);
            g.drawFittedText (bgmInfo, bgmStatusRect.withTrimmedRight (224), juce::Justification::centredLeft, 1, 0.88f);

            const int semi = processor.getBgmPitchSemi();
            const juce::String semiTxt = processor.getBgmKeyBpmSummary (language->english)
                                       + " (" + (semi > 0 ? "+" : "") + juce::String (semi) + ")";
            g.setColour (semi != 0 ? Palette::yellow : Palette::ice);
            g.drawText (semiTxt, bgmStatusRect.withLeft (bgmStatusRect.getRight() - 226), juce::Justification::centredRight);

            // プログレスバー（クリックでシーク可能）
            const auto pb = bgmProgRect.toFloat();
            g.setColour (Palette::track);
            g.fillRoundedRectangle (pb, 3.5f);
            g.setColour (processor.isBgmPlaying() ? Palette::green : Palette::blue);
            g.fillRoundedRectangle (pb.withWidth (pb.getWidth() * processor.getBgmProgress()), 3.5f);

            // スライダー見出し＋音ズレ補正ラベル＋減衰メーター
            g.setColour (Palette::inkSoft);
            g.setFont (GzzioLnF::uiFont (13.0f, true));
            g.drawText (language->T ("BGM:", "BGM:"), bgmVolLabelRect, juce::Justification::centredLeft);
            g.drawText (language->T ("ダック:", "Duck:"), bgmDuckLabelRect, juce::Justification::centredLeft);
            if (! syncOffsetLabelRect.isEmpty())
            {
                const int syncMs = processor.getSyncOffsetMs();
                g.setColour (syncMs != 0 ? Palette::yellow : Palette::inkSoft);
                g.drawFittedText (detailExpanded
                                      ? language->T ("声/伴奏 タイミング補正:", "Voice/BGM Sync Offset:")
                                      : language->T ("音ズレ:", "Sync:"),
                                  syncOffsetLabelRect, juce::Justification::centredLeft, 1, 0.85f);
            }
            if (! syncStatusRect.isEmpty())
            {
                const juce::String calibTxt = processor.getSyncCalibStatusText (language->english);
                if (calibTxt.isNotEmpty() && (processor.isSyncCalibrating() || processor.getSyncCalibResultCode() != 0))
                {
                    g.setColour (processor.isSyncCalibrating() ? Palette::yellow
                                 : (processor.getSyncCalibResultCode() > 0 ? Palette::green : Palette::salmon));
                    g.drawFittedText (calibTxt, syncStatusRect, juce::Justification::centredRight, 1, 0.80f);
                }
                else
                {
                    const int syncMs = processor.getSyncOffsetMs();
                    g.setColour (syncMs > 0 ? Palette::ice : (syncMs < 0 ? Palette::yellow : Palette::inkSoft));
                    const juce::String syncDesc = syncMs > 0
                        ? (language->T ("歌声を +", "Mic +") + juce::String (syncMs) + language->T ("ms 遅延", " ms"))
                        : (syncMs < 0
                            ? (language->T ("伴奏を ", "BGM ") + juce::String (-syncMs) + language->T ("ms 遅延", " ms"))
                            : language->T ("+側:声遅延 / -側:伴奏遅延", "+:Delay Mic / -:Delay BGM"));
                    g.drawFittedText (syncDesc, syncStatusRect, juce::Justification::centredRight, 1, 0.85f);
                }
            }

            if (! bgmDuckMeterRect.isEmpty())
            {
                const float unmaskDb = processor.getBgmUnmaskMeterDb();
                const float riderDb  = processor.getBgmVocalRiderDb();
                const float duckDb   = processor.getBgmDuckMeterDb();
                if (processor.getBgmVocalRiderOn() && std::abs (riderDb) > 0.15f && std::abs (riderDb) >= unmaskDb)
                {
                    g.setColour (Palette::yellow);
                    const juce::String sign = riderDb >= 0.0f ? "+" : "";
                    g.drawFittedText (language->T ("追従:", "Ride:") + sign + juce::String (riderDb, 1) + "dB",
                                      bgmDuckMeterRect, juce::Justification::centredRight, 1, 0.85f);
                }
                else if (processor.getBgmUnmaskOn() && unmaskDb > 0.15f)
                {
                    g.setColour (Palette::ice);
                    g.drawFittedText (language->T ("帯域:-", "Unmask:-") + juce::String (unmaskDb, 1) + "dB",
                                      bgmDuckMeterRect, juce::Justification::centredRight, 1, 0.85f);
                }
                else
                {
                    g.setColour (duckDb > 0.4f ? Palette::yellow : Palette::inkSoft);
                    g.drawFittedText (language->T ("減衰:-", "Duck:-") + juce::String (duckDb, 1) + "dB",
                                      bgmDuckMeterRect, juce::Justification::centredRight, 1, 0.85f);
                }
            }
        }

        // WAV録音ステータス描画
        {
            g.setColour (Palette::inkSoft);
            g.setFont (GzzioLnF::uiFont (13.5f, false));
            g.drawFittedText (processor.getLastSavedWavStatus(), wavStatusRect, juce::Justification::centredLeft, 2);
        }

        // 声質ターゲット診断ステータス＆4帯域バー＋稼働メーター描画
        {
            g.setColour (Palette::ink);
            g.setFont (GzzioLnF::uiFont (13.5f, false));
            const auto rawSummary = processor.getVoiceTargetSummary();
            const juce::String diagTxt = (processor.getVocalKarteArchetype() > 0
                                          && (rawSummary.isEmpty() || rawSummary.contains (juce::String::fromUTF8 ("未実行")) || rawSummary.contains ("5s")))
                ? (processor.getVocalKarteHeadline (language->english) + " — " + processor.getVocalKarteRecipe (language->english))
                : rawSummary;
            g.drawFittedText (diagTxt, diagStatusRect, juce::Justification::centredLeft, 2);

            static const char* const kBandJa[4] = { "低域の厚み", "中域の声芯", "中高域の抜け", "高域の空気感" };
            static const char* const kBandEn[4] = { "Low Body",   "Mid Core",   "Presence",     "High Air"     };
            const int bw = diagBarsRect.getWidth() / 4;
            for (int b = 0; b < 4; ++b)
            {
                auto cell = juce::Rectangle<int> (diagBarsRect.getX() + b * bw, diagBarsRect.getY(), bw - 6, diagBarsRect.getHeight());
                g.setColour (Palette::inkSoft);
                g.setFont (GzzioLnF::uiFont (13.5f, true));
                g.drawText (language->T (kBandJa[b], kBandEn[b]), cell.removeFromLeft (86), juce::Justification::centredLeft);
                auto track = cell.reduced (2, 5).toFloat();
                g.setColour (Palette::track);
                g.fillRoundedRectangle (track, 3.0f);
                const float uVal = juce::jlimit (0.0f, 1.0f, processor.getVoiceDiagUserBand (b));
                const float tVal = juce::jlimit (0.0f, 1.0f, processor.getVoiceDiagTargetBand (b));
                g.setColour (Palette::blue.withAlpha (0.75f));
                g.fillRoundedRectangle (track.withWidth (track.getWidth() * uVal), 3.0f);
                const float tx = track.getX() + track.getWidth() * tVal;
                g.setColour (Palette::yellow);
                g.fillRect (tx - 1.5f, track.getY() - 2.0f, 3.0f, track.getHeight() + 4.0f);
            }

            if (! v53MeterRect.isEmpty())
            {
                const float upAirDb = processor.getUpwardAirMeterDb();
                const float sweetDb = processor.getPitchSweetSpotDb();
                const float cueDb   = processor.getSingerCueMonitorOn() ? processor.getSingerCueMeterDb() : 0.0f;
                const float symDb   = processor.getSymphonicDoublerMeterDb();
                g.setFont (GzzioLnF::uiFont (13.0f, true));
                if (processor.getSymphonicDoublerOn() && symDb >= cueDb && symDb >= upAirDb && symDb >= std::abs (sweetDb) && symDb > 0.1f)
                {
                    g.setColour (Palette::ice);
                    g.drawFittedText (language->T ("立体:+", "Double:+") + juce::String (symDb, 1) + "dB",
                                      v53MeterRect, juce::Justification::centredRight, 1, 0.85f);
                }
                else if (processor.getSingerCueMonitorOn() && cueDb >= upAirDb && cueDb >= std::abs (sweetDb) && cueDb > 0.1f)
                {
                    g.setColour (Palette::green);
                    g.drawFittedText (language->T ("骨伝導:+", "Cue:+") + juce::String (cueDb, 1) + "dB",
                                      v53MeterRect, juce::Justification::centredRight, 1, 0.85f);
                }
                else if (processor.getPitchSweetSpotOn() && std::abs (sweetDb) >= upAirDb && std::abs (sweetDb) > 0.1f)
                {
                    g.setColour (Palette::yellow);
                    const juce::String sign = sweetDb >= 0.0f ? "+" : "";
                    g.drawFittedText (language->T ("音程:", "Sweet:") + sign + juce::String (sweetDb, 1) + "dB",
                                      v53MeterRect, juce::Justification::centredRight, 1, 0.85f);
                }
                else
                {
                    g.setColour (processor.getUpwardAirOn() && upAirDb > 0.1f ? Palette::ice : Palette::inkSoft);
                    g.drawFittedText (language->T ("浮上:+", "Lift:+") + juce::String (upAirDb, 1) + "dB",
                                      v53MeterRect, juce::Justification::centredRight, 1, 0.85f);
                }
            }

            if (! v54MeterRect.isEmpty())
            {
                const float vibDb   = processor.getTailVibratoMeterDb();
                const float vowelDb = processor.getVowelAlignMeterDb();
                const float onsetDb = processor.getOnsetGrooveMeterDb();
                const float mixBrDb = processor.getMixVoiceBridgeMeterDb();
                const float distDb  = processor.getMicDistStabilizerMeterDb();
                if (processor.getMicDistStabilizerOn() && distDb >= mixBrDb && distDb >= vibDb && distDb >= vowelDb && distDb >= onsetDb && distDb > 0.1f)
                {
                    g.setColour (Palette::yellow);
                    g.drawFittedText (language->T ("距離:±", "Dist:±") + juce::String (distDb, 1) + "dB",
                                      v54MeterRect, juce::Justification::centredRight, 1, 0.85f);
                }
                else if (processor.getMixVoiceBridgeOn() && mixBrDb >= vibDb && mixBrDb >= vowelDb && mixBrDb >= onsetDb && mixBrDb > 0.1f)
                {
                    g.setColour (Palette::green);
                    g.drawFittedText (language->T ("倍音:+", "Mix:+") + juce::String (mixBrDb, 1) + "dB",
                                      v54MeterRect, juce::Justification::centredRight, 1, 0.85f);
                }
                else if (processor.getOnsetGrooveOn() && onsetDb >= vibDb && onsetDb >= vowelDb && onsetDb > 0.1f)
                {
                    g.setColour (Palette::salmon);
                    g.drawFittedText (language->T ("発声:+", "Onset:+") + juce::String (onsetDb, 1) + "dB",
                                      v54MeterRect, juce::Justification::centredRight, 1, 0.85f);
                }
                else if (processor.getVowelAlignOn() && vowelDb >= vibDb && vowelDb > 0.1f)
                {
                    g.setColour (Palette::yellow);
                    g.drawFittedText (language->T ("母音:+", "Vowel:+") + juce::String (vowelDb, 1) + "dB",
                                      v54MeterRect, juce::Justification::centredRight, 1, 0.85f);
                }
                else
                {
                    g.setColour (processor.getTailVibratoOn() && vibDb > 0.1f ? Palette::ice : Palette::inkSoft);
                    g.drawFittedText (language->T ("ビブ:", "Vib:") + juce::String (vibDb, 1) + "ct",
                                      v54MeterRect, juce::Justification::centredRight, 1, 0.85f);
                }
            }
        }

        // セーフティガード稼働メーター描画
        {
            const float grDb     = processor.getScreamGuardDb();
            const float lipDb    = processor.getLipDeclickMeterDb();
            const float derevDb  = processor.getRoomDereverbMeterDb();
            const float breathDb = processor.getBreathControlMeterDb();
            const float safuDb   = processor.getMicSafuCleanDb();
            g.setFont (GzzioLnF::uiFont (13.0f, true));
            if (processor.getMicSafuMode() > 0 && safuDb >= derevDb && safuDb >= breathDb && safuDb > 0.15f)
            {
                g.setColour (processor.getMicSafuMode() == 2 ? Palette::salmon : Palette::green);
                g.drawFittedText (language->T ("修復:-", "Fix:-") + juce::String (safuDb, 1) + "dB",
                                  guardMeterRect, juce::Justification::centredRight, 1, 0.85f);
            }
            else if (processor.getRoomDereverbOn() && derevDb >= breathDb && derevDb >= lipDb && derevDb > 0.1f)
            {
                g.setColour (Palette::yellow);
                g.drawFittedText (language->T ("反響消:-", "DeRev:-") + juce::String (derevDb, 1) + "dB",
                                  guardMeterRect, juce::Justification::centredRight, 1, 0.85f);
            }
            else if (processor.getBreathControlOn() && breathDb >= lipDb && breathDb > 0.1f)
            {
                g.setColour (Palette::green);
                g.drawFittedText (language->T ("息/子音:-", "Breath:-") + juce::String (breathDb, 1) + "dB",
                                  guardMeterRect, juce::Justification::centredRight, 1, 0.85f);
            }
            else if (processor.getLipDeclickOn() && lipDb > grDb && lipDb > 0.1f)
            {
                g.setColour (Palette::ice);
                g.drawFittedText (language->T ("リップ:-", "Lip:-") + juce::String (lipDb, 1) + "dB",
                                  guardMeterRect, juce::Justification::centredRight, 1, 0.85f);
            }
            else
            {
                g.setColour (grDb > 0.2f ? Palette::salmon : Palette::inkSoft);
                g.drawFittedText (language->T ("抑制:-", "Guard:-") + juce::String (grDb, 1) + "dB",
                                  guardMeterRect, juce::Justification::centredRight, 1, 0.85f);
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (bgmProgRect.expanded (0, 4).contains (e.getPosition()))
        {
            const float norm = (float) (e.x - bgmProgRect.getX()) / (float) juce::jmax (1, bgmProgRect.getWidth());
            processor.setBgmProgress (norm);
            repaint();
        }
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (bgmProgRect.expanded (0, 12).contains (e.getPosition()))
        {
            const float norm = (float) (e.x - bgmProgRect.getX()) / (float) juce::jmax (1, bgmProgRect.getWidth());
            processor.setBgmProgress (norm);
            repaint();
        }
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (10);
        bgmDuckMeterRect = {};
        syncOffsetLabelRect = {};
        syncStatusRect = {};
        v53MeterRect = {};
        v54MeterRect = {};

        // 上部バー：見出し ＋ 「✨ こだわり詳細（折りたたみ/展開）」 ＋ 「📌 配信ミニバーへ切替」
        auto topBar = b.removeFromTop (28);
        miniBarLaunchBtn.setBounds (topBar.removeFromRight (166));
        topBar.removeFromRight (6);
        detailFoldBtn.setBounds (topBar.removeFromRight (242));
        topBar.removeFromRight (8);
        topBarTitleRect = topBar;
        b.removeFromTop (6);

        // ① カラオケ・BGMプレイヤー ＆ 歌枠セットリスト ＆ 音ズレ補正 (折りたたみ188px / 展開222px)
        secBgmRect = b.removeFromTop (detailExpanded ? 222 : 188);
        {
            auto inner = secBgmRect.reduced (10, 6);
            inner.removeFromTop (26);
            auto r1 = inner.removeFromTop (30);
            loadBgmBtn    .setBounds (r1.removeFromLeft (118)); r1.removeFromLeft (4);
            appAudioBtn   .setBounds (r1.removeFromLeft (134)); r1.removeFromLeft (4);
            demoBgmBtn    .setBounds (r1.removeFromLeft (102)); r1.removeFromLeft (4);
            playBgmBtn    .setBounds (r1.removeFromLeft (92));  r1.removeFromLeft (4);
            rewBgmBtn     .setBounds (r1.removeFromLeft (52));  r1.removeFromLeft (4);
            loopBgmBtn    .setBounds (r1.removeFromLeft (66));  r1.removeFromLeft (4);
            addSetlistBtn .setBounds (r1.removeFromLeft (64));  r1.removeFromLeft (4);
            setlistMenuBtn.setBounds (r1);

            inner.removeFromTop (5);
            auto rProg = inner.removeFromTop (22);
            bgmStatusRect = rProg.removeFromLeft (460);
            rProg.removeFromLeft (8);
            bgmProgRect   = rProg.reduced (0, 5);

            inner.removeFromTop (5);
            auto rKey = inner.removeFromTop (28);
            keyDownBtn    .setBounds (rKey.removeFromLeft (60));  rKey.removeFromLeft (3);
            keyZeroBtn    .setBounds (rKey.removeFromLeft (62));  rKey.removeFromLeft (3);
            keyUpBtn      .setBounds (rKey.removeFromLeft (60));  rKey.removeFromLeft (4);
            vocalCancelBtn.setBounds (rKey.removeFromLeft (124)); rKey.removeFromLeft (4);
            bgmGuideBtn   .setBounds (rKey.removeFromLeft (120)); rKey.removeFromLeft (4);
            autoKeyBpmBtn .setBounds (rKey.removeFromLeft (122)); rKey.removeFromLeft (4);
            syncKeyBtn    .setBounds (rKey.removeFromLeft (98));  rKey.removeFromLeft (4);
            bgmRouteBtn   .setBounds (rKey);

            inner.removeFromTop (5);
            auto rMix = inner.removeFromTop (28);
            if (detailExpanded)
            {
                bgmVolLabelRect  = rMix.removeFromLeft (42);
                bgmVolSlider.setBounds (rMix.removeFromLeft (148));
                rMix.removeFromLeft (6);
                bgmDuckLabelRect = rMix.removeFromLeft (52);
                bgmDuckSlider.setBounds (rMix.removeFromLeft (134));
                rMix.removeFromLeft (6);
                bgmUnmaskBtn.setBounds (rMix.removeFromLeft (126));
                rMix.removeFromLeft (5);
                bgmRiderBtn .setBounds (rMix.removeFromLeft (124));
                bgmDuckMeterRect = rMix;

                inner.removeFromTop (5);
                auto rSync = inner.removeFromTop (28);
                syncOffsetLabelRect = rSync.removeFromLeft (168);
                syncOffsetSlider.setBounds (rSync.removeFromLeft (236));
                rSync.removeFromLeft (5);
                syncZeroBtn .setBounds (rSync.removeFromLeft (48));
                rSync.removeFromLeft (4);
                syncCalibBtn.setBounds (rSync.removeFromLeft (92));
                rSync.removeFromLeft (6);
                syncStatusRect = rSync;
            }
            else
            {
                bgmVolLabelRect  = rMix.removeFromLeft (38);
                bgmVolSlider.setBounds (rMix.removeFromLeft (134));
                rMix.removeFromLeft (5);
                bgmDuckLabelRect = rMix.removeFromLeft (46);
                bgmDuckSlider.setBounds (rMix.removeFromLeft (124));
                rMix.removeFromLeft (6);
                syncOffsetLabelRect = rMix.removeFromLeft (52);
                syncOffsetSlider.setBounds (rMix.removeFromLeft (196));
                rMix.removeFromLeft (4);
                syncZeroBtn .setBounds (rMix.removeFromLeft (46));
                rMix.removeFromLeft (4);
                syncCalibBtn.setBounds (rMix);
            }
        }
        b.removeFromTop (6);

        // ② 1クリックWAV録音 ・ 直前30秒さかのぼり保存 ・ SNS動画保存 ＆ 裏画面グローバルホットキー (106px)
        secRecRect = b.removeFromTop (106);
        {
            auto inner = secRecRect.reduced (10, 6);
            inner.removeFromTop (26);
            auto r1 = inner.removeFromTop (32);
            wavRecBtn      .setBounds (r1.removeFromLeft (128)); r1.removeFromLeft (3);
            retroSaveBtn   .setBounds (r1.removeFromLeft (116)); r1.removeFromLeft (3);
            snsVideoBtn    .setBounds (r1.removeFromLeft (108)); r1.removeFromLeft (3);
            vocalKarteBtn  .setBounds (r1.removeFromLeft (106)); r1.removeFromLeft (3);
            autoMasterBtn  .setBounds (r1.removeFromLeft (96));  r1.removeFromLeft (3);
            globalHotkeyBtn.setBounds (r1.removeFromLeft (94));  r1.removeFromLeft (3);
            hotkeyInfoBtn  .setBounds (r1.removeFromLeft (26));  r1.removeFromLeft (3);
            openRecDirBtn  .setBounds (r1);
            inner.removeFromTop (4);
            wavStatusRect = inner;
        }
        b.removeFromTop (6);

        // ③ 5秒声質ターゲット診断 ＆ 名機マイクモデリング (折りたたみ152px / 展開248px)
        secDiagRect = b.removeFromTop (detailExpanded ? 248 : 152);
        {
            auto inner = secDiagRect.reduced (10, 6);
            inner.removeFromTop (26);
            auto r1 = inner.removeFromTop (30);
            const int bw = (r1.getWidth() - 24) / 5;
            for (int i = 0; i < 5; ++i)
            {
                diagBtns[(size_t) i].setBounds (r1.removeFromLeft (i == 4 ? r1.getWidth() : bw));
                if (i < 4) r1.removeFromLeft (6);
            }
            inner.removeFromTop (4);
            auto rMic = inner.removeFromTop (30);
            const int mw = (rMic.getWidth() - 24) / 5;
            for (int i = 0; i < 5; ++i)
            {
                micModBtns[(size_t) i].setBounds (rMic.removeFromLeft (i == 4 ? rMic.getWidth() : mw));
                if (i < 4) rMic.removeFromLeft (6);
            }
            if (detailExpanded)
            {
                inner.removeFromTop (4);
                auto rV53 = inner.removeFromTop (30);
                upwardAirBtn     .setBounds (rV53.removeFromLeft (126)); rV53.removeFromLeft (4);
                pitchSweetSpotBtn.setBounds (rV53.removeFromLeft (126)); rV53.removeFromLeft (4);
                singerCueBtn     .setBounds (rV53.removeFromLeft (126)); rV53.removeFromLeft (4);
                vocalCharBtn     .setBounds (rV53.removeFromLeft (132)); rV53.removeFromLeft (4);
                symDoublerBtn    .setBounds (rV53.removeFromLeft (126)); rV53.removeFromLeft (4);
                v53MeterRect = rV53;
                inner.removeFromTop (4);
                auto rV54 = inner.removeFromTop (30);
                tailVibratoBtn.setBounds (rV54.removeFromLeft (126)); rV54.removeFromLeft (4);
                vowelAlignBtn .setBounds (rV54.removeFromLeft (126)); rV54.removeFromLeft (4);
                onsetGrooveBtn.setBounds (rV54.removeFromLeft (126)); rV54.removeFromLeft (4);
                mixBridgeBtn  .setBounds (rV54.removeFromLeft (126)); rV54.removeFromLeft (4);
                micDistStabBtn.setBounds (rV54.removeFromLeft (128)); rV54.removeFromLeft (4);
                v54MeterRect = rV54;
            }
            inner.removeFromTop (4);
            diagBarsRect = inner.removeFromTop (22);
            inner.removeFromTop (2);
            diagStatusRect = inner;
        }
        b.removeFromTop (6);

        // ④ サビ盛り・ライブSEポン出し ＆ 咳ミュート・絶叫ガード（展開時はサビ自動検知・自作SE4枠・部屋鳴り/ペチャ/息保護も表示）
        secGuardRect = b;
        {
            auto inner = secGuardRect.reduced (10, 6);
            inner.removeFromTop (26);
            auto rLive = inner.removeFromTop (30);
            if (detailExpanded)
            {
                chorusBoostBtn .setBounds (rLive.removeFromLeft (134)); rLive.removeFromLeft (4);
                autoChorusBtn  .setBounds (rLive.removeFromLeft (126)); rLive.removeFromLeft (4);
                autoApplauseBtn.setBounds (rLive.removeFromLeft (112)); rLive.removeFromLeft (5);
            }
            else
            {
                chorusBoostBtn.setBounds (rLive.removeFromLeft (192)); rLive.removeFromLeft (8);
            }
            const int seW = (rLive.getWidth() - 18) / 4;
            for (int i = 0; i < 4; ++i)
            {
                seBtns[(size_t) i].setBounds (rLive.removeFromLeft (i == 3 ? rLive.getWidth() : seW));
                if (i < 3) rLive.removeFromLeft (6);
            }
            if (detailExpanded)
            {
                inner.removeFromTop (5);
                auto rCustomSe = inner.removeFromTop (30);
                customSeMenuBtn.setBounds (rCustomSe.removeFromLeft (136));
                rCustomSe.removeFromLeft (6);
                const int cseW = (rCustomSe.getWidth() - 18) / 4;
                for (int i = 0; i < 4; ++i)
                {
                    customSeBtns[(size_t) i].setBounds (rCustomSe.removeFromLeft (i == 3 ? rCustomSe.getWidth() : cseW));
                    if (i < 3) rCustomSe.removeFromLeft (6);
                }
            }
            inner.removeFromTop (5);
            auto r1 = inner.removeFromTop (30);
            if (detailExpanded)
            {
                coughBtn       .setBounds (r1.removeFromLeft (108)); r1.removeFromLeft (4);
                screamGuardBtn .setBounds (r1.removeFromLeft (106)); r1.removeFromLeft (4);
                lipDeclickBtn  .setBounds (r1.removeFromLeft (106)); r1.removeFromLeft (4);
                roomDereverbBtn.setBounds (r1.removeFromLeft (108)); r1.removeFromLeft (4);
                breathCtrlBtn  .setBounds (r1.removeFromLeft (112)); r1.removeFromLeft (4);
                micSafuBtn     .setBounds (r1.removeFromLeft (116)); r1.removeFromLeft (4);
                guardMeterRect = r1;
            }
            else
            {
                coughBtn      .setBounds (r1.removeFromLeft (206)); r1.removeFromLeft (8);
                screamGuardBtn.setBounds (r1.removeFromLeft (206)); r1.removeFromLeft (8);
                guardMeterRect = r1;
            }
        }
    }

private:
    void browseCustomSeFile (int slotIndex)
    {
        if (slotIndex < 0 || slotIndex >= 4) return;
        chooser = std::make_unique<juce::FileChooser> (
            language->T ("自作SE枠 [", "Select Audio File for Custom SE Slot [")
                + juce::String (slotIndex + 1)
                + language->T ("] にセットする音源ファイルを選択 (.wav / .mp3 / .flac / .ogg / .aiff)",
                               "] (.wav / .mp3 / .flac / .ogg / .aiff)"),
            juce::File(), "*.wav;*.mp3;*.flac;*.ogg;*.aif;*.aiff");
        const int chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
        juce::Component::SafePointer<StageStudioPanel> safe (this);
        chooser->launchAsync (chooserFlags, [safe, slotIndex] (const juce::FileChooser& fc)
        {
            if (safe == nullptr) return;
            const auto f = fc.getResult();
            if (f.existsAsFile())
            {
                safe->processor.loadCustomSeFile (slotIndex, f);
                safe->refresh();
                safe->owner.repaint();
            }
        });
    }

    void openCustomSeMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader (language->T ("カスタムSE 4スロット（音声ファイル .wav / .mp3 / .flac / .ogg / .aiff）",
                                         "Custom User SE 4 Slots (.wav / .mp3 / .flac / .ogg / .aiff)"));
        for (int i = 0; i < 4; ++i)
        {
            const bool loaded = processor.hasCustomSeLoaded (i);
            const juce::String title = loaded ? processor.getCustomSeTitle (i) : language->T ("未割当", "Empty");
            m.addItem (100 + i,
                       language->T ("スロット ", "Slot ") + juce::String (i + 1)
                           + language->T (" に音声ファイルを選択... (現在: ", " — Select Audio File... (Current: ")
                           + title + ")");
            if (loaded)
            {
                m.addItem (200 + i,
                           language->T ("▶ スロット ", "▶ Slot ") + juce::String (i + 1)
                               + language->T (" をテスト再生: ", " — Play: ") + title);
                m.addItem (300 + i,
                           language->T ("スロット ", "Slot ") + juce::String (i + 1)
                               + language->T (" の音源をクリア", " — Clear Slot"));
            }
            if (i < 3) m.addSeparator();
        }

        juce::Component::SafePointer<StageStudioPanel> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&customSeMenuBtn),
                         [safe] (int res)
                         {
                             if (safe == nullptr || res <= 0) return;
                             if (res >= 100 && res < 104)
                             {
                                 safe->browseCustomSeFile (res - 100);
                             }
                             else if (res >= 200 && res < 204)
                             {
                                 safe->processor.triggerLiveSe (4 + (res - 200));
                                 safe->refresh();
                                 safe->owner.repaint();
                             }
                             else if (res >= 300 && res < 304)
                             {
                                 safe->processor.clearCustomSeSlot (res - 300);
                                 safe->refresh();
                                 safe->owner.repaint();
                             }
                         });
    }
    void openSetlistPopup()
    {
        juce::PopupMenu m;
        const int cnt = processor.getSetlistCount();
        const int curIdx = processor.getCurrentSetlistIndex();

        m.addSectionHeader (language->T ("セットリスト管理 (曲ごとの伴奏・キー・ボーカル除去・声質設定を保存)",
                                         "Setlist Manager (Backing Track + Key + Vocal Cancel + Voice Preset)"));
        m.addItem (1001, language->T ("+ 現在の曲・キー・声質設定をセットリストに登録",
                                      "+ Add Current Song & Settings to Setlist"));
        m.addItem (1002, language->T ("前の曲へ切り替え", "Previous Song in Setlist"), cnt > 0);
        m.addItem (1003, language->T ("次の曲へ切り替え", "Next Song in Setlist"), cnt > 0);
        m.addSeparator();

        static const char* const kNotes[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        if (cnt == 0)
        {
            m.addItem (9999, language->T ("(登録された曲がありません — 「+登録」ボタンから追加できます)",
                                          "(Setlist is empty — click '+Add' to register current song)"), false);
        }
        else
        {
            for (int i = 0; i < cnt; ++i)
            {
                const auto item = processor.getSetlistItem (i);
                const int root = juce::jlimit (0, 11, item.detKey);
                const juce::String keyStr = juce::String (kNotes[root]) + (item.detMinor ? "m" : " Maj");
                const juce::String semiStr = (item.pitchSemi > 0 ? "+" : "") + juce::String (item.pitchSemi);
                const juce::String vcStr = item.vocalCancel ? "VC:ON" : "VC:OFF";
                const juce::String vcpStr = item.vocalCharPreset > 0
                    ? (", " + juce::String::fromUTF8 (VocalGzzioProcessor::getVocalCharPresetName (item.vocalCharPreset, language->english)))
                    : juce::String();
                const juce::String label = "[" + juce::String (i + 1) + "] " + item.title
                    + "   |   " + keyStr + " / " + juce::String (item.detBpm) + " BPM"
                    + "  (Key " + semiStr + ", " + vcStr + vcpStr + ")";
                m.addItem (2000 + i, label, true, i == curIdx);
            }
        }

        m.addSeparator();
        m.addItem (1006, language->T ("OBSブラウザソース用 Now Playing オーバーレイ (.html) を出力＆表示",
                                      "Export & Reveal OBS Browser Source Now Playing Overlay (.html)"));
        m.addSeparator();
        m.addItem (1004, language->T ("現在選択中の曲をセットリストから削除", "Remove Current Song from Setlist"), curIdx >= 0 && curIdx < cnt);
        m.addItem (1005, language->T ("セットリストをすべて消去", "Clear Entire Setlist"), cnt > 0);

        juce::Component::SafePointer<StageStudioPanel> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&setlistMenuBtn),
                         [safe] (int res)
                         {
                             if (safe == nullptr || safe->detached || res <= 0)
                                 return;
                             auto& p = safe->processor;
                             if (res == 1001)
                             {
                                 if (! p.hasBgmLoaded())
                                     p.loadBuiltinDemoBgm();
                                 p.addCurrentSongToSetlist();
                             }
                             else if (res == 1002)
                             {
                                 p.prevSetlistSong();
                                 if (safe->safeOwner != nullptr)
                                     safe->safeOwner->syncArgonOrbFromParams();
                             }
                             else if (res == 1003)
                             {
                                 p.nextSetlistSong();
                                 if (safe->safeOwner != nullptr)
                                     safe->safeOwner->syncArgonOrbFromParams();
                             }
                             else if (res == 1004)
                             {
                                 p.removeSetlistSong (p.getCurrentSetlistIndex());
                             }
                             else if (res == 1005)
                             {
                                 p.clearSetlist();
                             }
                             else if (res == 1006)
                             {
                                 if (p.updateObsNowPlayingOverlayFile())
                                     p.getObsOverlayHtmlFile().revealToUser();
                             }
                             else if (res >= 2000 && res < 2000 + p.getSetlistCount())
                             {
                                 p.loadSetlistSong (res - 2000, true);
                                 if (safe->safeOwner != nullptr)
                                     safe->safeOwner->syncArgonOrbFromParams();
                             }
                             safe->bgmVolSlider.setValue (p.getBgmGainDb(), juce::dontSendNotification);
                             safe->bgmDuckSlider.setValue (p.getBgmDuckAmt() * 100.0f, juce::dontSendNotification);
                             safe->refresh();
                             if (safe->safeOwner != nullptr)
                                 safe->safeOwner->repaint();
                         });
    }

    void browseBgmFile()
    {
        chooser = std::make_unique<juce::FileChooser> (
            language->T ("伴奏・BGM音声ファイルを選択 (.wav / .mp3 / .flac / .ogg / .aiff)",
                         "Select Backing Track Audio File (.wav / .mp3 / .flac / .ogg / .aiff)"),
            juce::File(), "*.wav;*.mp3;*.flac;*.ogg;*.aif;*.aiff");
        const int chooserFlags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
        juce::Component::SafePointer<StageStudioPanel> safe (this);
        chooser->launchAsync (chooserFlags, [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr || safe->detached) return;
            const auto f = fc.getResult();
            if (f.existsAsFile())
            {
                if (safe->processor.isAppAudioCapturing())
                    safe->processor.stopAppAudioCapture();
                if (safe->processor.loadBgmFile (f))
                    safe->processor.setBgmPlaying (true);
                safe->refresh();
                if (safe->safeOwner != nullptr)
                    safe->safeOwner->repaint();
            }
        });
    }

    void openAppAudioPopup()
    {
        juce::PopupMenu m;
        m.addSectionHeader (language->T (
            "アプリ別音声取込 (Windows 10/11 Process Loopback — 仮想ドライバ不要)",
            "App-Specific Audio Capture (Windows 10/11 Process Loopback)"));

        const bool capturing = processor.isAppAudioCapturing();
        const juce::uint32 curPid = processor.getAppAudioTargetPid();

        if (capturing)
        {
            m.addItem (1, language->T ("■ 現在のアプリ音声取込を停止 (", "■ Stop App Audio Capture (")
                          + processor.getAppAudioLabel() + ")");
            m.addSeparator();
        }

        const auto apps = gz::AppAudioCapture::enumerateRunningAudioApps (language->english);
        if (apps.empty())
        {
            m.addItem (9990, language->T ("(起動中のブラウザ・音声アプリが見つかりません — Chrome / YouTube 等を開いてください)",
                                          "(No running browser or media apps detected — open Chrome / YouTube first)"), false);
        }
        else
        {
            for (size_t i = 0; i < apps.size() && i < 32; ++i)
            {
                const auto& a = apps[i];
                const bool isCur = capturing && (a.pid == curPid);
                m.addItem (100 + (int) i, (a.pid == 0 ? "[SYS] " : "[APP] ") + a.displayLabel, true, isCur);
            }
        }

        m.addSeparator();
        m.addItem (3, language->T ("処理後（キー変更・ボーカル除去後）のアプリ音をローカルヘッドホンにも返す",
                                   "Monitor Processed App Audio in Local Headphones (Enable for Key-Shift/Vocal-Cancel)"),
                   true, processor.getAppAudioMonitorLocal());

        juce::Component::SafePointer<StageStudioPanel> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&appAudioBtn),
                         [safe, apps] (int res)
                         {
                             if (safe == nullptr || safe->detached || res <= 0)
                                 return;
                             auto& p = safe->processor;
                             if (res == 1)
                             {
                                 p.stopAppAudioCapture();
                             }
                             else if (res == 3)
                             {
                                 p.toggleAppAudioMonitorLocal();
                             }
                             else if (res >= 100 && (size_t) (res - 100) < apps.size())
                             {
                                 const auto& chosen = apps[(size_t) (res - 100)];
                                 const auto shortLbl = chosen.pid == 0
                                     ? safe->language->T ("PC全体音", "Desktop Audio")
                                     : (chosen.processName.isNotEmpty() ? chosen.processName : chosen.displayLabel);
                                 if (! p.startAppAudioCapture (chosen.pid, shortLbl, safe->language->english))
                                 {
                                     juce::AlertWindow::showMessageBoxAsync (
                                         juce::MessageBoxIconType::WarningIcon,
                                         safe->language->T ("アプリ音声取込", "App Audio Capture"),
                                         p.getAppAudioLastError());
                                 }
                             }
                             safe->refresh();
                             if (safe->safeOwner != nullptr)
                                 safe->safeOwner->repaint();
                         });
    }

    gz::SnsVideoExporter::Options makeCurrentSnsStyleOptions() const
    {
        gz::SnsVideoExporter::Options opt;
        opt.english       = language->english;
        opt.showWatermark = processor.getSnsWatermarkOn();
        opt.bgTop         = Palette::bgTop;
        opt.bgBot         = Palette::bgBot;
        opt.panel         = Palette::panel;
        opt.ink           = Palette::ink;
        opt.inkSoft       = Palette::inkSoft;
        opt.accent        = Palette::blue;
        opt.salmon        = Palette::salmon;
        opt.green         = Palette::green;
        opt.ice           = Palette::ice;

        if (auto* pv = processor.apvts.getRawParameterValue ("argon_velvet"))
            opt.orbX = juce::jlimit (0.0f, 1.0f, pv->load() * 0.01f);
        if (auto* ps = processor.apvts.getRawParameterValue ("argon_silk"))
            opt.orbY = juce::jlimit (0.0f, 1.0f, ps->load() * 0.01f);

        if (processor.isAppAudioCapturing())
            opt.titleText = "VocalGzzio × " + processor.getAppAudioLabel();
        else if (processor.hasBgmLoaded())
            opt.titleText = processor.getBgmTitle();
        else
            opt.titleText = language->T ("VocalGzzio ボーカルテイク", "VocalGzzio Vocal Take");

        opt.subTitleText  = language->T ("-14 LUFS 自動ラウドネス調整済", "-14 LUFS Auto-Mastered");
        opt.metaBadgeText = processor.getBgmKeyBpmSummary (language->english);
        return opt;
    }

    void openSnsVideoPopup()
    {
        if (processor.isSnsVideoExporting())
            return;

        juce::PopupMenu m;
        m.addSectionHeader (language->T (
            "SNSビジュアライザ動画出力 (.mp4 / H.264+AAC / -14 LUFS自動調整)",
            "SNS Visualizer Video Export (.mp4 / H.264+AAC / -14 LUFS Mastered)"));
        m.addItem (1, language->T ("16:9 横型動画を書き出し (1280×720 — X / YouTube 用)",
                                   "Export 16:9 Landscape MP4 (1280x720 — X / YouTube)"));
        m.addItem (2, language->T ("9:16 縦型ショート動画を書き出し (720×1280 — Shorts / TikTok / Reels 用)",
                                   "Export 9:16 Vertical MP4 (720x1280 — Shorts / TikTok / Reels)"));
        m.addSeparator();
        m.addItem (3, language->T ("16:9 『Dry (処理前) -> Wet (処理後)』比較横型動画を書き出し",
                                   "Export 16:9 Before (Dry) -> After (Wet) Comparison MP4"));
        m.addItem (4, language->T ("9:16 『Dry (処理前) -> Wet (処理後)』比較縦型動画を書き出し",
                                   "Export 9:16 Before (Dry) -> After (Wet) Vertical Comparison MP4"));
        m.addSeparator();
        m.addItem (5, language->T ("右下に「VocalGzzio」透かしロゴを表示する",
                                   "Show 'VocalGzzio' Corner Watermark"),
                   true, processor.getSnsWatermarkOn());
        m.addItem (7, language->T ("音声連動 PNGTuber アバター（口パク＆モーション）を表示する",
                                   "Show Voice-Reactive PNGTuber Lip-Sync Avatar"),
                   true, processor.getSnsAvatarOn());
        m.addItem (8, language->T ("カスタム立ち絵PNG画像を設定する (口閉じ画像)...",
                                   "Load Custom PNGTuber Image (Closed Mouth)..."));
        m.addItem (9, language->T ("カスタム口パク差分PNG画像を設定する (口開け画像)...",
                                   "Load Custom PNGTuber Image (Open Mouth)..."));
        if (processor.hasCustomSnsAvatar())
            m.addItem (10, language->T ("立ち絵を標準アバターに戻す",
                                        "Reset to Built-in Avatar"));
        m.addSeparator();
        const auto lastMp4 = processor.getLastExportedSnsVideoFile();
        m.addItem (6, language->T ("直近に書き出したMP4動画を表示", "Reveal Latest Exported MP4 File"),
                   lastMp4.existsAsFile());

        juce::Component::SafePointer<StageStudioPanel> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&snsVideoBtn),
                         [safe] (int res)
                         {
                             if (safe == nullptr || safe->detached || res <= 0)
                                 return;
                             auto& p = safe->processor;
                             if (res >= 1 && res <= 4)
                             {
                                 const bool vertical = (res == 2 || res == 4);
                                 const bool compare  = (res == 3 || res == 4);
                                 p.exportLastTakeSnsVideoAsync (vertical, compare, safe->makeCurrentSnsStyleOptions());
                             }
                             else if (res == 5)
                             {
                                 p.toggleSnsWatermarkOn();
                             }
                             else if (res == 6)
                             {
                                 const auto f = p.getLastExportedSnsVideoFile();
                                 if (f.existsAsFile())
                                     f.revealToUser();
                             }
                             else if (res == 7)
                             {
                                 p.toggleSnsAvatarOn();
                             }
                             else if (res == 8 || res == 9)
                             {
                                 const bool isOpenMouth = (res == 9);
                                 safe->chooser = std::make_unique<juce::FileChooser> (
                                     isOpenMouth ? safe->language->T ("口開け（発声中）の立ち絵画像を選択 (.png / .jpg)", "Select Open-Mouth Avatar Image (.png / .jpg)")
                                                 : safe->language->T ("口閉じ（基本）の立ち絵画像を選択 (.png / .jpg)", "Select Closed-Mouth Avatar Image (.png / .jpg)"),
                                     juce::File(), "*.png;*.jpg;*.jpeg");
                                 const int flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles;
                                 safe->chooser->launchAsync (flags, [safe, isOpenMouth] (const juce::FileChooser& fc)
                                 {
                                     if (safe == nullptr || safe->detached) return;
                                     const auto f = fc.getResult();
                                     if (f.existsAsFile())
                                         safe->processor.loadSnsAvatarImage (f, isOpenMouth);
                                 });
                             }
                             else if (res == 10)
                             {
                                 p.clearSnsAvatarImages();
                             }
                             safe->refresh();
                         });
    }

    void openVocalKartePopup()
    {
        juce::PopupMenu m;
        m.addSectionHeader (language->T (
            "ボーカル解析・声質カルテ (Vocal Karte)",
            "Vocal Analysis & Voice Karte Report"));
        m.addItem (1, language->T (
            "現在の『声質カルテ解析サマリー』を表示する",
            "Show Live Vocal Analysis & Voice Karte Summary"));
        m.addItem (2, language->T (
            "ブラウザ表示用『声質カルテレポート (.html)』を出力＆開く",
            "Export & Open HTML Vocal Karte Report (.html)"));
        m.addSeparator();
        m.addItem (3, language->T (
            "解析スコアをリセットして新規計測を開始する",
            "Reset Current Vocal Score & Start Fresh Measurement"));

        juce::Component::SafePointer<StageStudioPanel> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&vocalKarteBtn),
                         [safe] (int res)
                         {
                             if (safe == nullptr || safe->detached || res <= 0)
                                 return;
                             auto& p = safe->processor;
                             if (res == 1)
                             {
                                 juce::AlertWindow::showMessageBoxAsync (
                                     juce::MessageBoxIconType::InfoIcon,
                                     safe->language->T ("VocalGzzio 声質カルテ解析サマリー",
                                                        "VocalGzzio Vocal Analysis & Voice Karte"),
                                     p.getVocalKarteSummaryText (safe->language->english),
                                     safe->language->T ("閉じる", "Close"));
                             }
                             else if (res == 2)
                             {
                                 if (p.exportVocalKarteHtmlFile (safe->language->english))
                                     p.getVocalKarteHtmlFile().startAsProcess();
                             }
                             else if (res == 3)
                             {
                                 p.resetVocalKarte();
                             }
                             safe->refresh();
                         });
    }

    void applyDetailVisibility()
    {
        for (auto* c : { (juce::Component*) &bgmUnmaskBtn, (juce::Component*) &bgmRiderBtn,
                         (juce::Component*) &upwardAirBtn, (juce::Component*) &pitchSweetSpotBtn,
                         (juce::Component*) &singerCueBtn, (juce::Component*) &vocalCharBtn, (juce::Component*) &symDoublerBtn,
                         (juce::Component*) &tailVibratoBtn, (juce::Component*) &vowelAlignBtn,
                         (juce::Component*) &onsetGrooveBtn, (juce::Component*) &mixBridgeBtn, (juce::Component*) &micDistStabBtn,
                         (juce::Component*) &autoChorusBtn, (juce::Component*) &autoApplauseBtn, (juce::Component*) &customSeMenuBtn,
                         (juce::Component*) &customSeBtns[0], (juce::Component*) &customSeBtns[1],
                         (juce::Component*) &customSeBtns[2], (juce::Component*) &customSeBtns[3],
                         (juce::Component*) &lipDeclickBtn, (juce::Component*) &roomDereverbBtn,
                         (juce::Component*) &breathCtrlBtn, (juce::Component*) &micSafuBtn })
            c->setVisible (detailExpanded);
    }

    void updatePanelHeight()
    {
        setSize (780, detailExpanded ? 786 : 622);
        if (auto* cb = findParentComponentOfClass<juce::CallOutBox>())
        {
            if (auto* par = cb->getParentComponent())
            {
                const auto anchor = popupAnchorBounds.isEmpty()
                    ? juce::Rectangle<int> (par->getWidth() / 2 - 4, 48, 8, 4)
                    : popupAnchorBounds;
                cb->updatePosition (anchor, par->getLocalBounds().reduced (8));
            }
            else
            {
                const auto anchor = popupAnchorBounds.isEmpty() ? cb->getScreenBounds().withHeight (4) : popupAnchorBounds;
                if (const auto* disp = juce::Desktop::getInstance().getDisplays().getDisplayForRect (anchor))
                    cb->updatePosition (anchor, disp->userArea);
            }
        }
    }

    void showHotkeyGuideDialog()
    {
        const juce::String title = language->T (
            "グローバルホットキー一覧 (Standalone版)",
            "Background IME-Immune Global Hotkeys (Standalone)");
        const juce::String body = language->T (
            "OBS・ブラウザ・ゲーム・チャット欄が最前面にある状態や、日本語IME入力中でも動作します：\n\n"
            "・Ctrl + Shift + M  ： 咳ミュート ON / OFF トグル切替\n"
            "・F9（押している間）： プッシュ・トゥ・ミュート（離すと即復帰）\n"
            "・Ctrl + Shift + T  ： 歌枠モード / 雑談MCモード 切替\n"
            "・Ctrl + Shift + S  ： サビ演出（Chorus Boost）ON / OFF 切替\n"
            "・Ctrl + Shift + V  ： 声質キャラクター切替（OFF / クール低音 / スイート高音 / ウィスパーAir / パワフルロック）\n"
            "・Ctrl + Shift + R  ： 直前30秒さかのぼりWAV保存\n\n"
            "※ 誤操作防止のため「ホットキー: OFF」にいつでも切り替え可能です（VST3プラグイン版ではホストDAWのショートカットを妨げないよう自動的に無効化されます）。",
            "Works reliably in Windows Standalone mode even while OBS, browser lyrics, games, or Japanese IME composition have focus:\n\n"
            "- Ctrl + Shift + M : Toggle Cough Mute ON / OFF\n"
            "- Hold F9          : Push-to-Cough-Mute (mutes while held, unmutes on release)\n"
            "- Ctrl + Shift + T : Toggle Singing Mode <-> Talk MC Mode\n"
            "- Ctrl + Shift + S : Toggle Chorus Boost ON / OFF\n"
            "- Ctrl + Shift + V : Cycle Zero-Latency Voice Character\n"
            "- Ctrl + Shift + R : Save Last 30s Retroactive WAV\n\n"
            "Note: Can be toggled OFF anytime. Automatically disabled in VST3 plugin mode so host DAW shortcuts are never intercepted.");
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon,
                                                title, body, language->T ("閉じる", "Close"));
    }

    void timerCallback() override
    {
        if (detached || ! isShowing())
            return;
        refresh();
    }

    void refresh()
    {
        const bool appCapOn = processor.isAppAudioCapturing();
        appAudioBtn.setToggleState (appCapOn, juce::dontSendNotification);
        if (appCapOn)
        {
            auto lbl = processor.getAppAudioLabel();
            if (lbl.length() > 8)
                lbl = lbl.substring (0, 8) + "..";
            appAudioBtn.setButtonText (lbl + " ▼");
        }
        else
        {
            appAudioBtn.setButtonText (language->T ("アプリ音取込 ▼", "App Audio ▼"));
        }

        const bool playing = processor.isBgmPlaying();
        playBgmBtn.setToggleState (playing || appCapOn, juce::dontSendNotification);
        playBgmBtn.setButtonText (appCapOn ? language->T ("■ 取込停止", "■ Stop App")
                                : (playing ? language->T ("❚❚ 一時停止", "❚❚ Pause")
                                           : language->T ("▶ 伴奏再生", "▶ Play")));
        loopBgmBtn.setToggleState (processor.isBgmLooping(), juce::dontSendNotification);
        syncKeyBtn.setToggleState (processor.getBgmSyncKey(), juce::dontSendNotification);

        const int slCount = processor.getSetlistCount();
        const int slIdx   = processor.getCurrentSetlistIndex();
        if (slCount > 0 && slIdx >= 0)
            setlistMenuBtn.setButtonText ("[" + juce::String (slIdx + 1) + "/" + juce::String (slCount) + "] ▼");
        else
            setlistMenuBtn.setButtonText (language->T ("セトリ(", "Setlist(")
                                          + juce::String (slCount) + ") ▼");

        const bool vocCancel = processor.getBgmVocalCancel();
        vocalCancelBtn.setToggleState (vocCancel, juce::dontSendNotification);
        vocalCancelBtn.setButtonText (vocCancel
            ? language->T ("Vo除去: ON", "VocalCut: ON")
            : language->T ("原曲Vo除去", "Vocal Cancel"));

        const bool guideMon = processor.getBgmGuideMonitorOn();
        bgmGuideBtn.setToggleState (guideMon, juce::dontSendNotification);
        bgmGuideBtn.setButtonText (guideMon
            ? language->T ("裏ガイド: ON", "GuideVoc: ON")
            : language->T ("裏ガイド分離", "Guide Vocal"));

        const bool toStream = processor.getBgmToStream();
        bgmRouteBtn.setToggleState (toStream, juce::dontSendNotification);
        bgmRouteBtn.setButtonText (toStream
            ? language->T ("配信送出", "Stream")
            : language->T ("モニターのみ", "Monitor"));

        const bool unmaskOn = processor.getBgmUnmaskOn();
        bgmUnmaskBtn.setToggleState (unmaskOn, juce::dontSendNotification);
        bgmUnmaskBtn.setButtonText (unmaskOn
            ? language->T ("帯域優先: ON", "Unmask: ON")
            : language->T ("声帯域優先", "Unmask BGM"));

        const bool riderOn = processor.getBgmVocalRiderOn();
        bgmRiderBtn.setToggleState (riderOn, juce::dontSendNotification);
        bgmRiderBtn.setButtonText (riderOn
            ? language->T ("伴奏追従: ON", "BGM Rider: ON")
            : language->T ("伴奏追従ライド", "BGM Rider"));

        const bool rec = processor.isWavRecording();
        wavRecBtn.setToggleState (rec, juce::dontSendNotification);
        if (rec)
        {
            wavRecBtn.setButtonText (language->T ("■ 停止・保存(", "■ Save (")
                                     + juce::String (processor.getWavRecordingSec(), 0) + "s)");
        }
        else
        {
            wavRecBtn.setButtonText (language->T ("● WAV録音", "● WAV Record"));
        }

        const int retroSec = juce::jmax (1, (int) std::round (processor.getRetroBufferedSec()));
        retroSaveBtn.setButtonText (language->T ("直前", "Last ")
                                    + juce::String (retroSec)
                                    + language->T ("秒保存", "s WAV"));

        const bool snsBusy = processor.isSnsVideoExporting();
        snsVideoBtn.setToggleState (snsBusy, juce::dontSendNotification);
        if (snsBusy)
        {
            const int pct = juce::jlimit (1, 99, juce::roundToInt (processor.getSnsVideoExportProgress() * 100.0f));
            snsVideoBtn.setButtonText (language->T ("動画出力 ", "MP4 ") + juce::String (pct) + "%");
        }
        else
        {
            snsVideoBtn.setButtonText (language->T ("SNS動画 ▼", "SNS Video ▼"));
        }

        const bool hasKarte = processor.getVocalKarteVoicedSeconds() >= 1.2f;
        vocalKarteBtn.setToggleState (hasKarte, juce::dontSendNotification);
        if (hasKarte)
        {
            vocalKarteBtn.setButtonText (juce::String (processor.getVocalKarteTotalScore(), 0)
                                         + language->T ("点 [", "pt [") + processor.getVocalKarteRank() + "] ▼");
        }
        else
        {
            vocalKarteBtn.setButtonText (language->T ("声質カルテ ▼", "Vocal Karte ▼"));
        }

        const bool autoMst = processor.getRecAutoMaster();
        autoMasterBtn.setToggleState (autoMst, juce::dontSendNotification);
        autoMasterBtn.setButtonText (autoMst
            ? language->T ("-14 LUFS: ON", "-14 LUFS: ON")
            : language->T ("-14 LUFS: OFF", "-14 LUFS: OFF"));

        const int activeDiag = processor.getLastVoiceTargetStyle();
        for (int i = 0; i < 5; ++i)
            diagBtns[(size_t) i].setToggleState (activeDiag == i, juce::dontSendNotification);

        const int activeMicMod = processor.getMicModelMode();
        for (int i = 0; i < 5; ++i)
            micModBtns[(size_t) i].setToggleState (activeMicMod == i, juce::dontSendNotification);

        const bool upAirOn = processor.getUpwardAirOn();
        upwardAirBtn.setToggleState (upAirOn, juce::dontSendNotification);
        upwardAirBtn.setButtonText (upAirOn
            ? language->T ("ささやき浮上: ON", "Upward Air: ON")
            : language->T ("ささやき浮上", "Upward Air"));

        const bool sweetOn = processor.getPitchSweetSpotOn();
        pitchSweetSpotBtn.setToggleState (sweetOn, juce::dontSendNotification);
        pitchSweetSpotBtn.setButtonText (sweetOn
            ? language->T ("音程スイート: ON", "Pitch Sweet: ON")
            : language->T ("音程スイート", "Pitch Sweet"));

        const bool cueOn = processor.getSingerCueMonitorOn();
        singerCueBtn.setToggleState (cueOn, juce::dontSendNotification);
        singerCueBtn.setButtonText (cueOn
            ? language->T ("骨伝導補正: ON", "Singer Cue: ON")
            : language->T ("骨伝導モニター", "Singer Cue"));

        const int vcp = processor.getVocalCharPreset();
        static const char* const kVcpShortJa[5] = {
            "声質変化: OFF",
            "クール低音: ON",
            "スイート高音: ON",
            "ウィスパー: ON",
            "ロック倍音: ON"
        };
        static const char* const kVcpShortEn[5] = {
            "Character: OFF",
            "Cool Low: ON",
            "Sweet High: ON",
            "Whisper Air: ON",
            "Rock Drive: ON"
        };
        vocalCharBtn.setToggleState (vcp > 0, juce::dontSendNotification);
        vocalCharBtn.setButtonText (language->T (kVcpShortJa[juce::jlimit (0, 4, vcp)],
                                                 kVcpShortEn[juce::jlimit (0, 4, vcp)]));

        const bool symOn = processor.getSymphonicDoublerOn();
        symDoublerBtn.setToggleState (symOn, juce::dontSendNotification);
        symDoublerBtn.setButtonText (symOn
            ? language->T ("立体ダブラー: ON", "Doubler: ON")
            : language->T ("立体ダブラー", "Wall Doubler"));

        const bool vibOn = processor.getTailVibratoOn();
        tailVibratoBtn.setToggleState (vibOn, juce::dontSendNotification);
        tailVibratoBtn.setButtonText (vibOn
            ? language->T ("語尾ビブラート: ON", "Tail Vibrato: ON")
            : language->T ("語尾ビブラート", "Tail Vibrato"));

        const bool vowOn = processor.getVowelAlignOn();
        vowelAlignBtn.setToggleState (vowOn, juce::dontSendNotification);
        vowelAlignBtn.setButtonText (vowOn
            ? language->T ("母音均一EQ: ON", "Vowel EQ: ON")
            : language->T ("母音均一EQ", "Vowel Align EQ"));

        const bool onsOn = processor.getOnsetGrooveOn();
        onsetGrooveBtn.setToggleState (onsOn, juce::dontSendNotification);
        onsetGrooveBtn.setButtonText (onsOn
            ? language->T ("発声アタック: ON", "Onset Shape: ON")
            : language->T ("発声アタック", "Onset Shape"));

        const bool mixBrOn = processor.getMixVoiceBridgeOn();
        mixBridgeBtn.setToggleState (mixBrOn, juce::dontSendNotification);
        mixBridgeBtn.setButtonText (mixBrOn
            ? language->T ("倍音ブリッジ: ON", "Mix Bridge: ON")
            : language->T ("倍音ブリッジ", "Mix Bridge"));

        const bool distStabOn = processor.getMicDistStabilizerOn();
        micDistStabBtn.setToggleState (distStabOn, juce::dontSendNotification);
        micDistStabBtn.setButtonText (distStabOn
            ? language->T ("マイク距離補正: ON", "Dist Lock: ON")
            : language->T ("マイク距離補正", "Mic Dist Lock"));

        const bool cBoost = processor.getChorusBoostMode();
        chorusBoostBtn.setToggleState (cBoost, juce::dontSendNotification);
        chorusBoostBtn.setButtonText (cBoost
            ? language->T ("サビ盛り演出: ON", "Chorus Boost: ON")
            : language->T ("サビ盛り演出", "Chorus Boost"));

        const bool autoCh = processor.getAutoChorusMode();
        const bool autoTrig = processor.isAutoChorusTriggered();
        autoChorusBtn.setToggleState (autoCh, juce::dontSendNotification);
        autoChorusBtn.setButtonText (autoCh
            ? (autoTrig ? language->T ("サビ自動: 稼働中", "Auto-Chorus: ON")
                        : language->T ("サビ自動: 待機", "Auto-Chorus"))
            : language->T ("サビ自動: OFF", "Auto-Chorus: OFF"));

        const bool autoAppOn = processor.getAutoApplauseOn();
        autoApplauseBtn.setToggleState (autoAppOn, juce::dontSendNotification);
        autoApplauseBtn.setButtonText (autoAppOn
            ? language->T ("自動拍手: ON", "Auto-Clap: ON")
            : language->T ("歌終り拍手", "Auto-Applause"));

        const int activeSe = processor.getActiveLiveSe();
        for (int i = 0; i < 4; ++i)
            seBtns[(size_t) i].setToggleState (activeSe == i, juce::dontSendNotification);

        customSeMenuBtn.setButtonText (language->T ("カスタムSE ▼", "Custom SE ▼"));
        for (int i = 0; i < 4; ++i)
        {
            auto& cb = customSeBtns[(size_t) i];
            const bool loaded = processor.hasCustomSeLoaded (i);
            cb.setToggleState (activeSe == 4 + i, juce::dontSendNotification);
            if (loaded)
            {
                auto title = processor.getCustomSeTitle (i);
                if (title.length() > 9)
                    title = title.substring (0, 9) + "..";
                cb.setButtonText ("[" + juce::String (i + 1) + "] " + title);
            }
            else
            {
                cb.setButtonText (language->T ("+ SE枠 ", "+ Slot ")
                                  + juce::String (i + 1)
                                  + language->T (" (読込)", " (Load)"));
            }
        }

        const bool cMute = processor.getCoughMute();
        coughBtn.setToggleState (cMute, juce::dontSendNotification);
        coughBtn.setButtonText (cMute
            ? language->T ("咳ミュート中", "COUGH MUTED")
            : language->T ("咳ミュート", "Cough Mute"));

        const bool sgOn = processor.getScreamGuardOn();
        screamGuardBtn.setToggleState (sgOn, juce::dontSendNotification);
        screamGuardBtn.setButtonText (sgOn
            ? language->T ("絶叫ガード: ON", "Scream Guard: ON")
            : language->T ("絶叫ガード: OFF", "Scream Guard: OFF"));

        const bool lipOn = processor.getLipDeclickOn();
        lipDeclickBtn.setToggleState (lipOn, juce::dontSendNotification);
        lipDeclickBtn.setButtonText (lipOn
            ? language->T ("リップ音除去: ON", "Lip De-Click: ON")
            : language->T ("リップ音除去", "Lip De-Click"));

        const bool derevOn = processor.getRoomDereverbOn();
        roomDereverbBtn.setToggleState (derevOn, juce::dontSendNotification);
        roomDereverbBtn.setButtonText (derevOn
            ? language->T ("部屋鳴り除去: ON", "De-Reverb: ON")
            : language->T ("部屋鳴り除去", "Room De-Rev"));

        const bool breathOn = processor.getBreathControlOn();
        breathCtrlBtn.setToggleState (breathOn, juce::dontSendNotification);
        breathCtrlBtn.setButtonText (breathOn
            ? language->T ("息＆サ行保護: ON", "Breath/Velvet: ON")
            : language->T ("息＆サ行保護", "Breath & Velvet"));

        const int safuMode = processor.getMicSafuMode();
        micSafuBtn.setToggleState (safuMode > 0, juce::dontSendNotification);
        micSafuBtn.setColour (juce::TextButton::buttonOnColourId, safuMode == 2 ? Palette::salmon : Palette::green);
        micSafuBtn.setButtonText (processor.getMicSafuModeName (language->english));

        if (! syncOffsetSlider.isMouseButtonDown())
            syncOffsetSlider.setValue ((double) processor.getSyncOffsetMs(), juce::dontSendNotification);

        const bool calibBusy = processor.isSyncCalibrating();
        syncCalibBtn.setToggleState (calibBusy, juce::dontSendNotification);
        syncCalibBtn.setButtonText (calibBusy
            ? language->T ("計測中..", "Wait..")
            : (detailExpanded ? language->T ("自動計測", "AutoSync")
                              : language->T ("自動", "Auto")));

        const bool hkOn = processor.getGlobalHotkeysOn();
        globalHotkeyBtn.setToggleState (hkOn, juce::dontSendNotification);
        globalHotkeyBtn.setButtonText (hkOn
            ? language->T ("ホットキー:ON", "Hotkeys:ON")
            : language->T ("ホットキー:OFF", "Hotkeys:OFF"));
        globalHotkeyBtn.setEnabled (processor.isStandalone());

        int foldedActiveCount = 0;
        for (bool on : { unmaskOn, riderOn, upAirOn, sweetOn, cueOn, vcp > 0, symOn, vibOn, vowOn, onsOn, mixBrOn, distStabOn, autoCh, autoAppOn, lipOn, derevOn, breathOn, safuMode > 0 })
            if (on) ++foldedActiveCount;
        detailFoldBtn.setToggleState (detailExpanded, juce::dontSendNotification);
        if (detailExpanded)
        {
            detailFoldBtn.setButtonText (language->T ("詳細パラメータを折りたたむ ▲", "Fold Advanced Controls ▲"));
        }
        else if (foldedActiveCount > 0)
        {
            detailFoldBtn.setButtonText (language->T ("詳細パラメータを展開 (", "Advanced Controls (")
                                         + juce::String (foldedActiveCount)
                                         + language->T ("項目ON) ▼", " ON) ▼"));
        }
        else
        {
            detailFoldBtn.setButtonText (language->T ("詳細パラメータを展開 ▼", "Expand Advanced Controls ▼"));
        }
        miniBarLaunchBtn.setButtonText (language->T ("ミニバー表示", "Mini-Bar View"));

        repaint();
    }

    void detachBeforeEditorDestroyed() noexcept override
    {
        detached = true;
        stopTimer();
        chooser.reset();
    }

private:
    GzzioLnF ownLnf;
    VocalGzzioContent& owner;
    juce::Component::SafePointer<VocalGzzioContent> safeOwner;
    VocalGzzioProcessor& processor;
    bool detached { false };
    juce::Rectangle<int> popupAnchorBounds;
    bool detailExpanded { false };
    juce::Rectangle<int> topBarTitleRect, syncOffsetLabelRect, syncStatusRect;
    juce::Rectangle<int> secBgmRect, secRecRect, secDiagRect, secGuardRect;
    juce::Rectangle<int> bgmStatusRect, bgmProgRect, bgmVolLabelRect, bgmDuckLabelRect, bgmDuckMeterRect;
    juce::Rectangle<int> wavStatusRect, diagBarsRect, diagStatusRect, v53MeterRect, v54MeterRect, guardMeterRect;
    juce::TextButton detailFoldBtn, miniBarLaunchBtn;
    juce::TextButton loadBgmBtn, appAudioBtn, demoBgmBtn, playBgmBtn, rewBgmBtn, loopBgmBtn, addSetlistBtn, setlistMenuBtn;
    juce::TextButton keyDownBtn, keyZeroBtn, keyUpBtn, vocalCancelBtn, bgmGuideBtn, autoKeyBpmBtn, syncKeyBtn, bgmRouteBtn;
    juce::TextButton bgmUnmaskBtn, bgmRiderBtn, syncZeroBtn, syncCalibBtn;
    juce::Slider bgmVolSlider, bgmDuckSlider, syncOffsetSlider;
    juce::TextButton wavRecBtn, retroSaveBtn, snsVideoBtn, vocalKarteBtn, autoMasterBtn, globalHotkeyBtn, hotkeyInfoBtn, openRecDirBtn;
    std::array<juce::TextButton, 5> diagBtns;
    std::array<juce::TextButton, 5> micModBtns;
    juce::TextButton upwardAirBtn, pitchSweetSpotBtn, singerCueBtn, vocalCharBtn, symDoublerBtn;
    juce::TextButton tailVibratoBtn, vowelAlignBtn, onsetGrooveBtn, mixBridgeBtn, micDistStabBtn;
    juce::TextButton chorusBoostBtn, autoChorusBtn, autoApplauseBtn;
    std::array<juce::TextButton, 4> seBtns;
    juce::TextButton customSeMenuBtn;
    std::array<juce::TextButton, 4> customSeBtns;
    juce::TextButton coughBtn, screamGuardBtn, lipDeclickBtn, roomDereverbBtn, breathCtrlBtn, micSafuBtn;
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StageStudioPanel)
};

//==============================================================================
// v4.7.0 スタンドアロン専用「音声デバイス ＆ 入出力モノラル／ステレオ・チャンネル個別設定」ウインドウ
// JUCE標準の SettingsComponent は showChannelsAsStereoPairs = true のため 1+2 ステレオペアしか選べず、
// また入力／出力のモノラル切替も見つかりにくかった問題を解消する。
static void launchStandaloneAudioMonoDialog (VocalGzzioProcessor& processor, std::shared_ptr<tip::Language> language)
{
   #if JucePlugin_Build_Standalone
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
    {
        class StandaloneAudioMonoDialogContent : public juce::Component
        {
        public:
            StandaloneAudioMonoDialogContent (juce::StandalonePluginHolder& h,
                                              VocalGzzioProcessor& p,
                                              std::shared_ptr<tip::Language> lang)
                : holder (h),
                  routePanel (p, lang, true),
                  muteBtn (lang->T ("スピーカー使用時のハウリング防止のためマイク入力を一時ミュートする（ヘッドホン使用時はチェックを外してください）",
                                    "Mute audio input to prevent speaker feedback loop (uncheck when using headphones)")),
                  deviceSelector (h.deviceManager,
                                  0, 16,
                                  0, 16,
                                  true,
                                  (h.processor.get() != nullptr && h.processor->producesMidi()),
                                  false, // ★ showChannelsAsStereoPairs = false (1chモノラル個別選択を可能にする！)
                                  false)
            {
                ownLnf.refreshPaletteColours();
                setLookAndFeel (&ownLnf);
                setOpaque (true);

                addAndMakeVisible (routePanel);

                muteBtn.setClickingTogglesState (true);
                muteBtn.getToggleStateValue().referTo (holder.getMuteInputValue());
                addAndMakeVisible (muteBtn);

                addAndMakeVisible (deviceSelector);
                setSize (640, 790);
            }

            ~StandaloneAudioMonoDialogContent() override
            {
                holder.saveAudioDeviceState();
                setLookAndFeel (nullptr);
            }

            void paint (juce::Graphics& g) override
            {
                g.fillAll (Palette::bgTop);
            }

            void resized() override
            {
                auto r = getLocalBounds().reduced (10);
                routePanel.setBounds (r.removeFromTop (380));
                r.removeFromTop (6);
                muteBtn.setBounds (r.removeFromTop (28));
                r.removeFromTop (6);
                deviceSelector.setBounds (r);
            }

        private:
            GzzioLnF ownLnf;
            juce::StandalonePluginHolder& holder;
            RouteOutPanel routePanel;
            juce::ToggleButton muteBtn;
            juce::AudioDeviceSelectorComponent deviceSelector;
        };

        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned (new StandaloneAudioMonoDialogContent (*holder, processor, language));
        o.dialogTitle                  = language->T ("VocalGzzio 音声デバイス ＆ 入力・出力モノラル／ステレオ設定",
                                                      "VocalGzzio Audio Device & Input/Output Mono/Stereo Settings");
        o.dialogBackgroundColour       = Palette::bgTop;
        o.escapeKeyTriggersCloseButton = true;
        o.useNativeTitleBar            = true;
        o.resizable                    = true;
        o.launchAsync();
    }
   #else
    juce::ignoreUnused (processor, language);
   #endif
}

//==============================================================================
// v3.0-c 「音のとおり道」— 常設のカード列
//
//  寸法はすべて 100%表示のときの実寸(px)で書き、ユーザーの文字% (scale) を掛ける。
//  固定幅は書かない。文字の実測から箱の大きさを決める（v2.12.0 でヘッダを
//  作り直したときと同じ規律）。
//==============================================================================
namespace railGeom
{
    // 100% のときの実寸。設計書 §4-0 の「26/20/17/14」段階に合わせる。
    constexpr float kNameH  = 17.0f;   // 名前
    constexpr float kNoteH  = 14.0f;   // ひとこと（これ未満にしない）
    constexpr float kNumH   = 15.0f;   // 番号
    constexpr int   kPad    = 10;
    constexpr int   kNumW   = 26;
    constexpr int   kSwW    = 62;      // 押す物は 36px 以上（設計書）
    constexpr int   kSwH    = 30;
    constexpr int   kNameLn = 24;      // 名前の行送り
    constexpr int   kNoteLn = 19;      // ひとことの行送り
    constexpr int   kMeterH = 6;
    constexpr int   kGapY   = 3;       // カード間
    constexpr int   kArrowW = 30;      // 順番を動かす矢印（押す物なので小さくしない）
    constexpr int   kArrowH = 28;
    constexpr int   kPadT   = 6;       // カードの上下の余白
    constexpr int   kMeterG = 4;       // ひとこととメーターの間

    inline int sc (int v, float s) { return juce::roundToInt ((float) v * s); }

    // ★日本語は自分で折り返す。
    //  JUCE の drawFittedText は**空白でしか改行できない**ので、日本語の文には
    //  改行位置が1つも無い。結果、行数を2にしても折り返されず、横に潰してから
    //  「…」で切る——つまり「省略は論外」に真正面からぶつかる。
    //  （150%表示で「ノイズと雑音…」と出て気づいた。カード側の計算は2行だと
    //   言っていたのに、描画が1行にしていた。）
    //  なので文字幅を測りながら1文字ずつ詰め、行頭に来てはいけない字（、。っ ー 等）
    //  だけ1文字戻す＝簡易のぶら下げ組みにする。英文は最後の空白で折る。
    inline juce::StringArray wrapJa (const juce::Font& f, const juce::String& t,
                                     int width, int maxLines)
    {
        juce::StringArray out;
        if (t.isEmpty() || width <= 8 || maxLines <= 0) { out.add (t); return out; }
        static const juce::String noStart = juce::String::fromUTF8 (
            "\xe3\x80\x81\xe3\x80\x82\xe3\x83\xbb\xef\xbc\x89\xe3\x80\x8d\xe3\x80\x8f"
            "\xe3\x83\xbc\xe3\x80\x9c\xef\xbc\x81\xef\xbc\x9f"
            "\xe3\x81\x81\xe3\x81\x83\xe3\x81\x85\xe3\x81\x87\xe3\x81\x89"
            "\xe3\x81\xa3\xe3\x82\x83\xe3\x82\x85\xe3\x82\x87"
            "\xe3\x82\xa1\xe3\x82\xa3\xe3\x82\xa5\xe3\x82\xa7\xe3\x82\xa9"
            "\xe3\x83\x83\xe3\x83\xa3\xe3\x83\xa5\xe3\x83\xa7");
        juce::String rest = t;
        while (rest.isNotEmpty())
        {
            if (out.size() == maxLines - 1
                || GzzioLnF::stringWidth (f, rest) <= width)
            { out.add (rest); break; }

            int n = 1;
            while (n < rest.length()
                   && GzzioLnF::stringWidth (f, rest.substring (0, n + 1)) <= width)
                ++n;
            if (rest.substring (0, n).containsChar (' '))          // 英文は単語で折る
            {
                const int sp = rest.substring (0, n + 1).lastIndexOfChar (' ');
                if (sp > 0) n = sp;
            }
            else
            {
                // 中黒や読点があれば、そこで折ったほうが意味の切れ目に合う。
                // （「声を変える・ハモる」が「…・ハ / モる」と割れて読みにくかった）
                const juce::String head = rest.substring (0, n);
                int best = -1;
                for (int i = head.length() - 1; i >= n / 2; --i)
                    if (head[i] == juce::juce_wchar (0x30FB)        // ・
                        || head[i] == juce::juce_wchar (0x3001)     // 、
                        || head[i] == juce::juce_wchar (0x3002))    // 。
                    { best = i + 1; break; }
                if (best > 0) n = best;
                else if (n > 1 && n < rest.length() && noStart.containsChar (rest[n]))
                    --n;                                            // 行頭禁則
            }
            out.add (rest.substring (0, n).trimEnd());
            rest = rest.substring (n).trimStart();
        }
        return out;
    }
}

ModuleCard::ModuleCard (VocalGzzioProcessor& pr, int index, int endpointKind, std::shared_ptr<tip::Language> value)
    : language (std::move (value)), proc (pr), id (index)
{
    endpoint = endpointKind;
    // v3.1 §4「入」「出」は箱ではない。ON/OFF も入れ替えも無いので、
    //  スイッチも矢印もパラメータの結びつけも作らない（作ると押せてしまう）。
    if (endpoint != 0)
    {
        shown = index;
        addAndMakeVisible (bar);
        refreshColours();
        refreshText();
        return;
    }
    sw.setClickingTogglesState (true);
    refreshColours();
    att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>
              (proc.apvts, gz::ModuleChain::paramId (id), sw);
    // ★カードの地・番号・文字は**この**コンポーネントが描き、スイッチは自分の四角
    //  だけを描き直す。これが無いと、押したときカードの片側だけ古い絵が残る
    //  （v3.0-c の第1歩で実際にそうなった。番号が半分だけ緑のまま残る）。
    sw.onClick = [this] { updateBarColours(); repaint(); if (onToggled) onToggled(); };
    sw.addMouseListener (&childHoverRelay, false);
    addAndMakeVisible (sw);

    // v3.0-c 順番の分岐。動かせるカードにだけ出る矢印。
    //  ★「▲▼」は**サブセットフォントに入っていない**（fontTools で確認）。
    //   文字で書くと豆腐になるので、図形で描く juce::ArrowButton を使う。
    //   フォントを作り直すより、字に依存しないほうが安全。
    shown = index;
    bar.addMouseListener (&childHoverRelay, false);
    addAndMakeVisible (bar);
    refreshText();
}

void ModuleCard::notifyHover (bool enter)
{
    const bool now = enter || isMouseOver (true);
    if (hovered == now) return;
    hovered = now;
    repaint();
    if (onHover) onHover (id, hovered);
}

void ModuleCard::mouseEnter (const juce::MouseEvent&)
{
    notifyHover (true);
}

void ModuleCard::mouseExit (const juce::MouseEvent&)
{
    notifyHover (false);
}

void ModuleCard::setDisplayIndex (int n)
{
    if (shown == n) return;
    shown = n; repaint();
}

// v3.1 §4「1つずつ」— カードの地を押したら、そのカードを選ぶ。
//  ★スイッチ(sw)・矢印(moveBtn)・メーター(bar) は子コンポーネントなので、
//   そこを押したときは JUCE がそちらへイベントを渡す＝ここへは来ない。
//   だから「ON/OFF したいだけなのに画面が切り替わる」ことは起きない。
void ModuleCard::mouseDown (const juce::MouseEvent&)
{
    if (onSelect) onSelect (id);
}

void ModuleCard::setSelected (bool v)
{
    if (selected == v) return;
    selected = v; repaint();
}

void ModuleCard::setMove (int dir, const juce::String& tipText)
{
    if (dir != moveDir || moveBtn == nullptr)
    {
        moveDir = dir;
        moveBtn.reset();
        if (dir != 0)
        {
            moveBtn = std::make_unique<juce::ArrowButton> (
                "mv", dir < 0 ? 0.75f : 0.25f,           // 0.75=上 / 0.25=下
                Palette::accentOn (Palette::green, Palette::panel2));
            moveBtn->onClick = [this] { if (onMove) onMove(); };
            addAndMakeVisible (*moveBtn);
        }
    }
    if (moveBtn != nullptr) moveBtn->setTooltip (tipText);
    resized(); repaint();
}

juce::String ModuleCard::name() const
{
    if (endpoint == 1) return language->end_in_name();
    if (endpoint == 2) return language->end_out_name();
    return language->T (gz::ModuleChain::jpName (id), gz::ModuleChain::enName (id));
}
juce::String ModuleCard::note() const
{
    if (endpoint == 1) return language->end_in_note();
    if (endpoint == 2) return language->end_out_note();
    return language->T (gz::ModuleChain::jpNote (id), gz::ModuleChain::enNote (id));
}

void ModuleCard::refreshText()
{
    sw.setTooltip (note());
    cachedRowsW = cachedStackW = -1;      // 言語が変わったら測り直す
    repaint();
}

void ModuleCard::setUiScale (float s)
{
    const float clamped = juce::jlimit (0.7f, 2.2f, s);
    if (std::abs (scale - clamped) < 1.0e-4f) return;
    scale = clamped;
    cachedRowsW = cachedStackW = -1;
    resized();
    repaint();
}

void ModuleCard::setMeter (float v)
{
    // ★ここでは**カードを描き直さない**。不透明な子（MeterBar）に渡すだけ。
    //  JUCE は不透明な子の下を描き直さないので、テーマの背景も
    //  カードの文字も触られない。実測 0.70ms → 0.003ms。
    meter = juce::jlimit (0.0f, 1.0f, v);
    bar.setLevel (meter);
}

// ひとことが何行に折り返るか。**縮めず・省略せず、折り返す**（設計書 §4）。
int ModuleCard::noteLines (int width) const
{
    return noteRows (width).size();
}

juce::StringArray ModuleCard::noteRows (int width) const
{
    using namespace railGeom;
    // ★キャッシュ必須。ここは1文字ずつ幅を測るので、毎フレーム呼ぶと重い。
    //  幅・文字%・文言のどれかが変わったときだけ計算し直す。
    const auto t = note();
    const bool arrow = (moveBtn != nullptr);
    if (width == cachedRowsW && scale == cachedRowsSc && t == cachedNote
        && arrow == cachedRowsArrow)
        return cachedRows;
    //  ★矢印の席を先に空ける（第23歩）。ここを引かないと、ひとことの最後の1字が
    //   ▲▼ に触る。帯（メーター）は前から引いてあったのに、文字だけ引き忘れていた。
    const int avail = width - sc (kPad, scale) * 2 - sc (kNumW, scale) - 6
                    - (arrow ? sc (kArrowW, scale) + 6 : 0);
    const auto f = GzzioLnF::uiFont (kNoteH * scale, false);
    cachedRows  = wrapJa (f, t, juce::jmax (24, avail), 3);
    cachedRowsW = width; cachedRowsSc = scale; cachedNote = t; cachedRowsArrow = arrow;
    return cachedRows;
}

int ModuleCard::wantedWidth() const
{
    using namespace railGeom;
    const auto fn = GzzioLnF::uiFont (kNameH * scale, true);
    const auto fo = GzzioLnF::uiFont (kNoteH * scale, false);
    const int  nameNeed = GzzioLnF::stringWidth (fn, name());
    const int  noteNeed = GzzioLnF::stringWidth (fo, note());
    const int chrome = sc (kPad, scale) * 2 + sc (kNumW, scale) + 6;
    const int arrowW = (moveBtn != nullptr) ? sc (kArrowW, scale) + 6 : 0;
    return juce::jmax (chrome + nameNeed + 8 + sc (kSwW, scale),   // 1行目: 名前＋スイッチ
                       chrome + noteNeed + arrowW);                 // 2行目: ひとこと＋矢印
}

// 幅が足りないなら、名前を縮めるのではなく**積む**（省略は論外）。
bool ModuleCard::stacked (int width) const
{
    using namespace railGeom;
    if (endpoint != 0) return false;      // スイッチが無いので縦積みは要らない
    if (width == cachedStackW && scale == cachedStackSc) return cachedStacked;
    const auto fn = GzzioLnF::uiFont (kNameH * scale, true);
    const int  nameNeed = GzzioLnF::stringWidth (fn, name());
    const int  chrome = sc (kPad, scale) * 2 + sc (kNumW, scale) + 6;
    cachedStacked = nameNeed + 8 + sc (kSwW, scale) > width - chrome;
    cachedStackW  = width; cachedStackSc = scale;
    return cachedStacked;
}

int ModuleCard::preferredHeight (int width) const
{
    using namespace railGeom;
    const int rows = noteLines (width);
    const int body = sc (kPadT, scale) + rows * sc (kNoteLn, scale) + sc (kMeterG, scale)
                   + sc (kPadT, scale);
    if (! stacked (width))
        return body + juce::jmax (sc (kNameLn, scale), sc (kSwH, scale)) + sc (kMeterH, scale);
    // 積むとき: 名前 / ひとこと / （スイッチ＋メーター）の3段
    return body + sc (kNameLn, scale) + juce::jmax (sc (kSwH, scale), sc (kMeterH, scale));
}

void ModuleCard::resized()
{
    using namespace railGeom;
    const int pad = sc (kPad, scale);
    const int swW = sc (kSwW, scale), swH = sc (kSwH, scale);
    if (stacked (getWidth()))
        sw.setBounds (pad, getHeight() - sc (kPadT, scale) - swH, swW, swH);
    else
        sw.setBounds (getWidth() - pad - swW, sc (kPadT, scale), swW, swH);

    // 矢印はカードの右下（メーターの終わりに席を作る）。押す物なので28px以上。
    if (moveBtn != nullptr)
    {
        const int aw = sc (kArrowW, scale), ah = sc (kArrowH, scale);
        moveBtn->setBounds (getWidth() - pad - aw,
                            getHeight() - sc (kPadT, scale) - ah, aw, ah);
    }

    // メーターの帯の席をここで決めておく（paint と同じ式）。
    //  20Hz で描き直すのはこの矩形だけにする。
    {
        const bool tall = stacked (getWidth());
        const int mh = sc (kMeterH, scale);
        const int mx = tall ? (pad + sc (kSwW, scale) + 8) : pad;
        const int my = tall ? (sw.getY() + (sw.getHeight() - mh) / 2)
                            : (getHeight() - sc (kPadT, scale) - mh);
        const int mRight = pad + (moveBtn != nullptr ? sc (kArrowW, scale) + 6 : 0);
        meterRect = { mx, my, juce::jmax (12, getWidth() - mx - mRight), mh };
        bar.setBounds (meterRect);
        updateBarColours();
    }
}

// 色は**毎回テーマから取り直す**。ここを constructor で1回だけ入れていたら、
// 起動時のテーマ適用より前の色（暗いほう）を掴んだまま、明るいテーマでも
// 濃紺のボタンが2つだけ残った。カードの地は paint で毎回読むので正しく、
// ボタンだけ取り残される——という気づきにくい壊れ方をする。
void ModuleCard::refreshColours()
{
    updateBarColours();
    sw.setColour (juce::TextButton::buttonOnColourId, Palette::green);
    sw.setColour (juce::TextButton::textColourOnId,   Palette::readableOn (Palette::green));
    sw.setColour (juce::TextButton::textColourOffId,  Palette::ink);
    sw.setColour (juce::TextButton::buttonColourId,   Palette::panel2);
    repaint();
}

void VocalGzzioContent::FocusEmptyNote::paint (juce::Graphics& g)
{
    auto sc2 = [this] (float v) { return (int) (v * scale); };
    auto r = getLocalBounds().reduced (sc2 (20.0f));
    const int lh1 = sc2 (30.0f), lh2 = sc2 (24.0f);
    const auto f2 = GzzioLnF::uiFont (17.0f * scale, false);
    //  日本語は drawFittedText では折れないので、ここでも自前で折る。
    const auto rows = railGeom::wrapJa (f2, language->use_off_how(), r.getWidth(), 2);
    //  ★2行ぶんをひとかたまりにして、席の**まん中**に置く。上に貼り付けると
    //   下に大きな空白が残って、やはり壊れて見える。
    const int blockH = lh1 + sc2 (6.0f) + rows.size() * lh2;
    int y = r.getY() + juce::jmax (0, (r.getHeight() - blockH) / 2);
    g.setColour (Palette::inkSoft);
    g.setFont (GzzioLnF::uiFont (20.0f * scale, true));
    g.drawText (language->use_off_note(), r.withTop (y).withHeight (lh1),
                juce::Justification::centredTop);
    y += lh1 + sc2 (6.0f);
    g.setColour (Palette::inkSoft.withAlpha (0.75f));
    g.setFont (f2);
    for (int i = 0; i < rows.size(); ++i)
        g.drawText (rows[i], r.withTop (y + i * lh2).withHeight (lh2),
                    juce::Justification::centredTop);
}

void ModuleCard::paint (juce::Graphics& g)
{
    using namespace railGeom;
    //  「入」「出」はいつも通る所なので、常に ON の見た目にする。
    const bool on  = (endpoint != 0) || sw.getToggleState();

    const int  pad = sc (kPad, scale);
    const int  numW = sc (kNumW, scale);
    auto r = getLocalBounds().toFloat().reduced (1.0f);

    // ---- カードの地。OFF は地ごと薄くする（スイッチだけ見て判断させない）----
    const auto baseBg = hovered ? Palette::panel2.interpolatedWith (Palette::yellow, 0.14f) : Palette::panel2;
    g.setColour (on ? baseBg : baseBg.withAlpha (hovered ? 0.72f : 0.42f));
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (hovered ? Palette::yellow : Palette::panelLn.withAlpha (on ? 0.9f : 0.35f));
    g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, hovered ? 2.2f : 1.0f);
    // v3.1 いま見ている1枚。太い枠で言い切る（色だけだと色覚テーマで消える）。
    if (selected)
    {
        g.setColour (Palette::green);
        g.drawRoundedRectangle (r.reduced (1.5f), 10.0f, 3.0f);
    }

    const bool tall   = stacked (getWidth());
    const int textX   = pad + numW + 6;
    const int textW   = getWidth() - textX - pad;
    const int nameTop = sc (kPadT, scale);
    const int nameH   = sc (kNameLn, scale);

    // ---- 番号。上から下へ＝音の流れであることを、数字で言い切る ----
    g.setColour (on ? Palette::accentOn (Palette::green, Palette::panel2)
                    : Palette::inkSoft.withAlpha (0.45f));
    g.setFont (GzzioLnF::uiFont (kNumH * scale, true));
    //  番号のかわりに「入」「出」。数字にすると 1〜8 の並びに割り込んで見える。
    const juce::String numText = endpoint == 1 ? language->end_in_mark()
                               : endpoint == 2 ? language->end_out_mark()
                                               : juce::String (shown + 1);
    g.drawText (numText, juce::Rectangle<int> (pad, nameTop, numW, nameH),
                juce::Justification::centred);

    // ---- 名前。横に並べるときだけスイッチのぶんを譲る ----
    //  「入」「出」にはスイッチが無いので、譲らずに全幅を使う。
    const int nameW = (endpoint != 0) ? textW
                    : (tall ? textW : (textW - sc (kSwW, scale) - 8));
    g.setColour (Palette::ink.withAlpha (on ? 1.0f : 0.45f));
    {
        const auto f = GzzioLnF::uiFont (kNameH * scale, true);
        g.setFont (GzzioLnF::fitFont (f, name(), juce::jmax (10, nameW)));
        g.drawText (name(), juce::Rectangle<int> (textX, nameTop, juce::jmax (10, nameW), nameH),
                    juce::Justification::centredLeft);
    }

    // ---- ひとこと。入り切らなければ**折り返す**（省略は論外）----
    //  日本語は drawFittedText では折れないので、自前で行に割ってから描く。
    const int noteTop = nameTop + (tall ? nameH
                                        : juce::jmax (nameH, sc (kSwH, scale) - sc (2, scale)));
    const auto rows = noteRows (getWidth());
    const int  lnH  = sc (kNoteLn, scale);
    g.setColour (Palette::inkSoft.withAlpha (on ? 0.95f : 0.4f));
    for (int i = 0; i < rows.size(); ++i)
    {
        const auto f = GzzioLnF::uiFont (kNoteH * scale, false);
        g.setFont (GzzioLnF::fitFont (f, rows[i], textW));
        g.drawText (rows[i], juce::Rectangle<int> (textX, noteTop + i * lnH, textW, lnH),
                    juce::Justification::centredLeft);
    }

    // ---- はたらき量は子（MeterBar）が描く。ここでは何もしない ----
}

// カードの地の色を、そのまま帯の下地として渡す。
//  ON のときの地は不透明なので、帯を opaque にできる＝親を描き直させない。
//  OFF のときは半透明なので opaque にできないが、メーターは0で止まっているので
//  速さは要らない（動かない物は描き直されない）。
void ModuleCard::updateBarColours()
{
    const bool on = sw.getToggleState();
    bar.setColours (on ? Palette::panel2 : juce::Colours::transparentBlack,
                    Palette::track.withAlpha (on ? 0.9f : 0.35f),
                    Palette::green.withAlpha (0.92f));
}

//------------------------------------------------------------------------------
PathRail::PathRail (VocalGzzioProcessor& pr, std::shared_ptr<tip::Language> value) : language (std::move (value)), proc (pr)
{
    for (int m = 0; m < gz::ModuleChain::Count; ++m)
    {
        auto* c = cards.add (new ModuleCard (proc, m, 0, language));
        // 矢印を押したら、対応する分岐パラメータを反転する。
        //  パラメータなので**保存にもオートメーションにも載る**（くらべる とは逆に、
        //  こちらは「決めた設定」なので残ってほしい）。
        c->onMove = [this, m]
        {
            const char* id = (m == gz::ModuleChain::Sagyo)    ? "ord_deess"
                           : (m == gz::ModuleChain::Totonoe)  ? "ord_eq"
                           : (m == gz::ModuleChain::Hirogari) ? "ord_space" : nullptr;
            if (id == nullptr) return;
            if (auto* prm = proc.apvts.getParameter (id))
            {
                const bool now = prm->getValue() > 0.5f;
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (now ? 0.0f : 1.0f);
                prm->endChangeGesture();
            }
            applyOrder();
        };
        // v3.1 §4「1つずつ」: カードを押したら、その1枚を選ぶ。
        c->onSelect = [this] (int mod) { setSelected (mod); if (onSelect) onSelect (mod); };
        c->onHover  = [this] (int mod, bool enter) { if (onHoverChanged) onHoverChanged (enter ? mod : -1); };
        addAndMakeVisible (c);
    }
    // v3.1 §4 案A の「入 マイクから」「出 しあげ」。
    //  ★選ぶときの番号は 8(入) / 9(出)。箱は 0〜7 なので、番号がぶつからない。
    //  ★cards には入れない。入れると「順番の分岐」や「ぜんぶ入れる/切る」の
    //   対象になってしまう（この2つは、いつも通る所なので切れない）。
    inCard  = std::make_unique<ModuleCard> (proc, 8, 1, language);
    outCard = std::make_unique<ModuleCard> (proc, 9, 2, language);
    inCard ->onSelect = [this] (int m) { setSelected (m); if (onSelect) onSelect (m); };
    outCard->onSelect = [this] (int m) { setSelected (m); if (onSelect) onSelect (m); };
    inCard ->onHover  = [this] (int m, bool enter) { if (onHoverChanged) onHoverChanged (enter ? m : -1); };
    outCard->onHover  = [this] (int m, bool enter) { if (onHoverChanged) onHoverChanged (enter ? m : -1); };
    addAndMakeVisible (*inCard);
    addAndMakeVisible (*outCard);

    auto setAll = [this] (bool on)
    {
        for (int m = 0; m < gz::ModuleChain::Count; ++m)
            if (auto* prm = proc.apvts.getParameter (gz::ModuleChain::paramId (m)))
            {
                prm->beginChangeGesture();
                prm->setValueNotifyingHost (on ? 1.0f : 0.0f);
                prm->endChangeGesture();
            }
        for (auto* c : cards) c->repaint();
    };
    allOn .onClick = [setAll] { setAll (true);  };
    allOff.onClick = [setAll] { setAll (false); };
    for (auto* b : { &allOn, &allOff }) addAndMakeVisible (b);

    // v3.1 §4「1つずつ」。押すと中央が「選んだカードの中身だけ」になる。
    focusBtn.setClickingTogglesState (true);
    focusBtn.setComponentID ("focusBtn");   // 検査が**本物のボタンを押す**ための名札
    focusBtn.onClick = [this]
    {
        if (onFocusToggled) onFocusToggled (focusBtn.getToggleState());
    };
    addAndMakeVisible (focusBtn);

    // v3.0-c「くらべる」（設計書 §4 の最後の1項目）。
    //  説明を読むより、**耳で1回きくほうが早い**。押している間だけ素通しにする。
    //  onClick ではなく押し下げ/離しを見る必要があるので、Button::Listener 相当を
    //  ラムダで置き換えられない。専用の小さなクラスにする。
    addAndMakeVisible (compareBtn);
    compareBtn.onDown = [this] { proc.compareBypass.store (true,  std::memory_order_relaxed); repaint(); };
    compareBtn.onUp   = [this] { proc.compareBypass.store (false, std::memory_order_relaxed); repaint(); };

    // v3.0-c サビリフトの互換スイッチ。関係のある人にだけ見えるようにする。
    legacyBtn.setClickingTogglesState (true);
    legacyAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>
                    (proc.apvts, "lift_legacy", legacyBtn);
    addChildComponent (legacyBtn);

    refreshColours();
    refreshText();
    applyOrder();
}

PathRail::~PathRail()
{
    // 押したまま画面を閉じられても、素通しのまま取り残さない
    proc.compareBypass.store (false, std::memory_order_relaxed);
}

void PathRail::refreshColours()
{
    // ぜんぶ入れる/切る は**色を指定しない**。指定すると LnF のテーマ追随から
    // 外れて、明るいテーマでもここだけ濃紺のまま残る（実際そうなった）。
    for (auto* b : { &allOn, &allOff })
    {
        b->removeColour (juce::TextButton::buttonColourId);
        b->removeColour (juce::TextButton::textColourOffId);
    }
    compareBtn.removeColour (juce::TextButton::buttonColourId);
    compareBtn.removeColour (juce::TextButton::textColourOffId);
    // これはトグルなので、カードのスイッチと同じ色づけにする。
    //  色を外すと、LnF のトグル既定（濃い地）になって明るいテーマで読めなかった。
    legacyBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
    legacyBtn.setColour (juce::TextButton::textColourOnId,   Palette::readableOn (Palette::green));
    legacyBtn.setColour (juce::TextButton::textColourOffId,  Palette::ink);
    legacyBtn.setColour (juce::TextButton::buttonColourId,   Palette::panel2);
    // v3.1「1つずつ」もトグル。legacyBtn と同じ色づけにそろえる。
    focusBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
    focusBtn.setColour (juce::TextButton::textColourOnId,   Palette::readableOn (Palette::green));
    focusBtn.setColour (juce::TextButton::textColourOffId,  Palette::ink);
    focusBtn.setColour (juce::TextButton::buttonColourId,   Palette::panel2);
    for (auto* c : cards) c->refreshColours();
    if (inCard  != nullptr) inCard ->refreshColours();
    if (outCard != nullptr) outCard->refreshColours();
    repaint();
}

void PathRail::refreshText()
{
    allOn .setButtonText (language->mods_all_on());
    allOff.setButtonText (language->mods_all_off());
    compareBtn.setButtonText (language->compare_label());
    compareBtn.setTooltip (language->compare_tip());
    focusBtn.setButtonText (language->focus_label());
    focusBtn.setTooltip (language->focus_tip());
    legacyBtn.setButtonText (language->lift_legacy_label());
    legacyBtn.setTooltip (language->lift_legacy_tip());
    for (auto* c : cards) c->refreshText();
    // The order is unchanged when switching language, but the move help must refresh.
    shownOrder.fill (-1);
    applyOrder();
    repaint();
}

void PathRail::setUiScale (float s)
{
    const float clamped = juce::jlimit (0.7f, 2.2f, s);
    if (std::abs (scale - clamped) < 1.0e-4f) return;
    scale = clamped;
    for (auto* c : cards) c->setUiScale (scale);
    resized();
    repaint();
}

// v3.0-c いまの実際の順。分岐パラメータ2つから作る。
//  自由な並べ替えではないので、起こりうるのは4通りしかない。
//  ここを processBlock の並びと**同じ規則**で書いておかないと、
//  画面の順と実際の音の順がずれる（それがいちばん困る嘘になる）。
// v3.1 その箱が「いま何番目を通るか」。カードに描いている数字と必ず同じにする。
int PathRail::displayPosOf (int module) const
{
    const auto ord = (shownOrder[0] < 0) ? currentOrder() : shownOrder;
    for (int i = 0; i < (int) ord.size(); ++i)
        if (ord[(size_t) i] == module) return i;
    return module;
}

// v3.1 §4「1つずつ」。選ばれている1枚を覚え、カード側の枠を切り替える。
void PathRail::setSelected (int module)
{
    if (selectedModule == module) return;
    selectedModule = module;
    for (int m = 0; m < cards.size(); ++m)
        cards[m]->setSelected (m == module);
    if (inCard  != nullptr) inCard ->setSelected (module == 8);
    if (outCard != nullptr) outCard->setSelected (module == 9);
}

std::array<int, gz::ModuleChain::Count> PathRail::currentOrder() const
{
    using M = gz::ModuleChain;
    const bool deessEarly = proc.apvts.getRawParameterValue ("ord_deess")->load() > 0.5f;
    const bool eqLate     = proc.apvts.getRawParameterValue ("ord_eq")->load()    > 0.5f;
    const bool spaceEarly = proc.apvts.getRawParameterValue ("ord_space")->load() > 0.5f;

    std::array<int, M::Count> o { M::Souji, M::Henshin, 0, 0, 0, M::Neiro, M::Chara, M::Hirogari };
    // 真ん中の3つ（ととのえ・音量そろえ・サ行おさえ）だけが動く
    if (! deessEarly && ! eqLate) { o[2] = M::Totonoe; o[3] = M::Soroe;   o[4] = M::Sagyo;   }
    else if (deessEarly && ! eqLate) { o[2] = M::Totonoe; o[3] = M::Sagyo; o[4] = M::Soroe;  }
    else if (! deessEarly && eqLate) { o[2] = M::Soroe;   o[3] = M::Sagyo; o[4] = M::Totonoe; }
    else                             { o[2] = M::Sagyo;   o[3] = M::Soroe; o[4] = M::Totonoe; }
    // v3.0-c 分岐3: 最後の2つ（キャラ声・ひろがり）を入れ替える
    if (spaceEarly) { o[6] = M::Hirogari; o[7] = M::Chara; }
    return o;
}

void PathRail::applyOrder()
{
    using M = gz::ModuleChain;
    const auto o = currentOrder();
    if (o == shownOrder) return;               // 変わっていなければ何もしない
    shownOrder = o;

    const bool deessEarly = proc.apvts.getRawParameterValue ("ord_deess")->load() > 0.5f;
    const bool eqLate     = proc.apvts.getRawParameterValue ("ord_eq")->load()    > 0.5f;
    const bool spaceEarly = proc.apvts.getRawParameterValue ("ord_space")->load() > 0.5f;

    for (int pos = 0; pos < (int) o.size(); ++pos)
    {
        auto* c = cards[o[(size_t) pos]];
        c->setDisplayIndex (pos);
        if (o[(size_t) pos] == M::Sagyo)
            c->setMove (deessEarly ? +1 : -1,
                        deessEarly ? language->ord_deess_back() : language->ord_deess_up());
        else if (o[(size_t) pos] == M::Totonoe)
            c->setMove (eqLate ? -1 : +1,
                        eqLate ? language->ord_eq_back() : language->ord_eq_down());
        else if (o[(size_t) pos] == M::Hirogari)
            c->setMove (spaceEarly ? +1 : -1,
                        spaceEarly ? language->ord_space_back() : language->ord_space_up());
        else
            c->setMove (0, {});
    }
    resized();
    repaint();
}


// v3.0-c 互換スイッチを「意味があるときだけ」出す。
//  出す条件はどちらか:
//   ・すでに入っている（古いプロジェクトを開いた／自分で入れた）
//   ・サビリフトかエモを使っていて、しかもキャラ声を切っている
//     ＝ **まさに「効かないぞ」と思う状況**
//  それ以外の人には最初から見えない。関係のない札を常に置いておかないため。
void PathRail::updateLegacyVisibility()
{
    const bool on   = proc.apvts.getRawParameterValue ("lift_legacy")->load() > 0.5f;
    const bool uses = proc.apvts.getRawParameterValue ("lift_amt")->load() > 0.5f
                   || proc.apvts.getRawParameterValue ("emo_amt")->load()  > 0.5f;
    const bool charaOff = proc.apvts.getRawParameterValue (
                              gz::ModuleChain::paramId (gz::ModuleChain::Chara))->load() <= 0.5f;
    const bool want = on || (uses && charaOff);
    if (want == legacyShown) return;
    legacyShown = want;
    legacyBtn.setVisible (want);
    setSize (getWidth(), preferredHeight (getWidth()));
    resized();
    repaint();
}

void PathRail::tick()
{
    applyOrder();                              // ホストのオートメーションにも追随する
    updateLegacyVisibility();
    const auto& mc = proc.moduleChain();
    for (int m = 0; m < cards.size(); ++m)
        cards[m]->setMeter (mc.workAmount (m));
    //  「入」「出」のメーターは、そのまま入出力の大きさ。
    if (inCard  != nullptr) inCard ->setMeter (juce::jlimit (0.0f, 1.0f, proc.getInputLevel()  * 2.0f));
    if (outCard != nullptr) outCard->setMeter (juce::jlimit (0.0f, 1.0f, proc.getOutputLevel() * 2.0f));
}

int PathRail::wantedWidth() const
{
    int w = 196;
    for (auto* c : cards) w = juce::jmax (w, c->wantedWidth());
    if (inCard  != nullptr) w = juce::jmax (w, inCard ->wantedWidth());
    if (outCard != nullptr) w = juce::jmax (w, outCard->wantedWidth());
    return w;
}

juce::StringArray PathRail::headerRows (int width) const
{
    using namespace railGeom;
    return wrapJa (GzzioLnF::uiFont (16.0f * scale, true), language->mods_path(),
                   juce::jmax (40, width - 4), 2);
}

int PathRail::headerHeight (int width) const
{
    using namespace railGeom;
    return headerRows (width).size() * sc (24, scale) + sc (8, scale);
}

int PathRail::preferredHeight (int width) const
{
    using namespace railGeom;
    int h = headerHeight (width);
    if (inCard  != nullptr) h += inCard ->preferredHeight (width) + sc (kGapY, scale);
    for (auto* c : cards) h += c->preferredHeight (width) + sc (kGapY, scale);
    if (outCard != nullptr) h += outCard->preferredHeight (width) + sc (kGapY, scale);
    // ぜんぶ入れる/切る の行 ＋ くらべる の行（＋出ているときだけ互換スイッチ）
    //  ぜんぶ入れる/切る（34）＋ 1つずつ（34）＋ くらべる（38）
    return h + sc (6, scale) + sc (34, scale) + sc (6, scale) + sc (34, scale)
             + sc (6, scale) + sc (38, scale) + sc (4, scale)
             + (legacyShown ? sc (30, scale) + sc (6, scale) : 0);
}

void PathRail::resized()
{
    using namespace railGeom;
    const int W = getWidth();
    int y = headerHeight (W);
    //  「入」は箱より前、「出」は箱より後ろ。ここは並べ替えの対象にしない。
    if (inCard != nullptr)
    {
        const int ch = inCard->preferredHeight (W);
        inCard->setBounds (0, y, W, ch);
        y += ch + sc (kGapY, scale);
    }
    // ★並べるのは「実際の順」。カードの持ち主(id)ではなく、いまの順で置く。
    //  ここが processBlock の並びとずれると、画面が嘘をつくことになる。
    const auto ord = (shownOrder[0] < 0) ? currentOrder() : shownOrder;
    for (int pos = 0; pos < (int) ord.size(); ++pos)
    {
        auto* c = cards[ord[(size_t) pos]];
        const int ch = c->preferredHeight (W);
        c->setBounds (0, y, W, ch);
        y += ch + sc (kGapY, scale);
    }
    if (outCard != nullptr)
    {
        const int ch = outCard->preferredHeight (W);
        outCard->setBounds (0, y, W, ch);
        y += ch + sc (kGapY, scale);
    }
    y += sc (6, scale);
    const int bh = sc (34, scale);
    const int bw = (W - 8) / 2;
    allOn .setBounds (0, y, bw, bh);
    allOff.setBounds (W - bw, y, bw, bh);
    // v3.1「1つずつ」を1行。押す物なので 34px を確保する（設計書§4-0）。
    y += bh + sc (6, scale);
    focusBtn.setBounds (0, y, W, bh);
    // 「くらべる」は押しっぱなしにする物なので、指が乗る大きさを確保して1行取る
    y += bh + sc (6, scale);
    compareBtn.setBounds (0, y, W, sc (38, scale));
    if (legacyShown)
    {
        y += sc (38, scale) + sc (6, scale);
        legacyBtn.setBounds (0, y, W, sc (30, scale));
    }
}

void PathRail::paint (juce::Graphics& g)
{
    using namespace railGeom;
    const auto rows = headerRows (getWidth());
    const int  lnH  = sc (24, scale);
    g.setColour (Palette::ink);
    for (int i = 0; i < rows.size(); ++i)
    {
        const auto f = GzzioLnF::uiFont (16.0f * scale, true);
        g.setFont (GzzioLnF::fitFont (f, rows[i], getWidth() - 4));
        g.drawText (rows[i], juce::Rectangle<int> (2, sc (4, scale) + i * lnH, getWidth() - 4, lnH),
                    juce::Justification::centredLeft);
    }
}

// 「くらべる」を押している間は、列ぜんたいに薄い幕をかけて「いま生の声です」と出す。
//  スイッチ自体は入ったままなので、カードだけ見ると入っているように見える——
//  そこで取り違えないように、押している間だけはっきり言い切る。
void PathRail::paintOverChildren (juce::Graphics& g)
{
    using namespace railGeom;
    if (! compareBtn.isHeld()) return;
    auto r = getLocalBounds().withTrimmedBottom (compareBtn.getHeight() + sc (6, scale));
    g.setColour (Palette::panel.withAlpha (0.70f));
    g.fillRect (r);

    // 札にして、下地が何色でも読めるようにする（薄い字を veil の上に置くと沈む）
    const auto t = language->compare_now();
    const auto f = GzzioLnF::uiFont (19.0f * scale, true);
    const int  tw = juce::GlyphArrangement::getStringWidthInt (f, t);
    const int  bw = juce::jmin (r.getWidth() - 8, tw + sc (28, scale));
    const int  bh = sc (40, scale);
    juce::Rectangle<int> plate (r.getCentreX() - bw / 2, r.getCentreY() - bh / 2, bw, bh);
    // 淡いテーマだと salmon が地に溶ける（実際「いま 生の声」が読めなかった）。
    // 下地とのコントラストが出るところまで寄せた色を使う。
    const auto plateCol = Palette::accentOn (Palette::salmon, Palette::panel);
    g.setColour (plateCol);
    g.fillRoundedRectangle (plate.toFloat(), (float) bh * 0.5f);
    g.setColour (Palette::readableOn (plateCol));
    g.setFont (GzzioLnF::fitFont (f, t, plate.getWidth() - 10));
    g.drawText (t, plate, juce::Justification::centred);
}

//==============================================================================
VocalGzzioContent::VocalGzzioContent (VocalGzzioProcessor& p)
    : processor (p), tuner (p, language), eqGraph (p, language), pathRail (p, language)
{
    mascot = juce::ImageCache::getFromMemory (BinaryData::character_png, BinaryData::character_pngSize);
    kawaiiMascot = juce::ImageCache::getFromMemory (BinaryData::puniguji_kawaii_png, BinaryData::puniguji_kawaii_pngSize);
    themePainter.setMascot (kawaiiMascot);

    // knobs (order = signal flow, grouped)
    addKnob (gate,     "gate",     juce::String::fromUTF8 ("\xe3\x82\xb2\xe3\x83\xbc\xe3\x83\x88"), language->gate_tip(),  "dB");
    addKnob (lowCut,   "lowcut",   juce::String::fromUTF8 ("\xe3\x83\xad\xe3\x83\xbc\xe3\x82\xab\xe3\x83\x83\xe3\x83\x88"), language->lowcut(),    "Hz");
    addKnob (mudK,     "mud",      juce::String::fromUTF8 ("\xe3\x81\x93\xe3\x82\x82\xe3\x82\x8a"), language->mud(), "dB");
    addKnob (harshK,   "harsh",    juce::String::fromUTF8 ("\xe3\x82\xad\xe3\x83\xb3\xe3\x82\xad\xe3\x83\xb3"), language->harsh(), "dB");
    addKnob (denoiseK, "denoise",  juce::String::fromUTF8 ("\xe3\x83\x8e\xe3\x82\xa4\xe3\x82\xba\xe9\x99\xa4\xe5\x8e\xbb"), language->denoise_tip(), "%");
    addKnob (popK,     "pop_amt",  language->pop_label(), language->pop_tip(), "%");   // v2.3.0
    addKnob (lipK,     "lip_amt",  language->lip_label(), language->lip_tip(), "%");
    addKnob (resK,     "res_amt",  language->res_label(), language->res_tip(), "%");   // v2.4.0 なめらか
    addKnob (pickK,    "pick_amt", language->pick_label(), language->pick_tip(), "%");  // v3.1 ピックおさえ
    addKnob (inGainK,  "in_gain",  language->mic_label(), language->mic_tip(), "dB");  // v2.4.0 マイク音量
    addKnob (rideK,    "ride_amt", language->ride_label(), language->ride_tip(), "%"); // v2.4.0 音量キープ
    addKnob (humK,     "hum_amt",  language->hum_label(),  language->hum_tip(),  "%"); // v2.6.0 ジー音
    addKnob (consK,    "cons_amt", language->cons_label(), language->cons_tip(), "%"); // v2.6.0 ことば

    addKnob (comp1K,   "comp1",    juce::String::fromUTF8 ("\xe3\x83\x94\xe3\x83\xbc\xe3\x82\xaf\xe5\x9c\xa7\xe7\xb8\xae"), language->comp1_tip(), "%");
    addKnob (comp2K,   "comp2",    juce::String::fromUTF8 ("\xe3\x81\xaa\xe3\x82\x89\xe3\x81\x97\xe5\x9c\xa7\xe7\xb8\xae"),language->comp2_tip(), "%");
    addKnob (attackK,  "attack",   juce::String::fromUTF8 ("\xe3\x82\xa2\xe3\x82\xbf\xe3\x83\x83\xe3\x82\xaf"), language->attack(),    "ms");
    addKnob (releaseK, "release",  juce::String::fromUTF8 ("\xe3\x83\xaa\xe3\x83\xaa\xe3\x83\xbc\xe3\x82\xb9"), language->release(),   "ms");
    addKnob (deessK,   "deess",    juce::String::fromUTF8 ("\xe3\x82\xb5\xe8\xa1\x8c\xe3\x81\x8a\xe3\x81\x95\xe3\x81\x88"), language->deess(),     "%");

    addKnob (presenceK,"presence", juce::String::fromUTF8 ("\xe3\x83\x8c\xe3\x82\xb1\xe6\x84\x9f"), language->presence(),  "dB");
    addKnob (airK,     "air",      juce::String::fromUTF8 ("\xe3\x82\xad\xe3\x83\xa9\xe3\x82\xad\xe3\x83\xa9"), language->air(),       "dB");
    addKnob (warmthK,  "drive",    juce::String::fromUTF8 ("\xe3\x81\x82\xe3\x81\x9f\xe3\x81\x9f\xe3\x81\x8b\xe3\x81\xbf"), language->warmth(),    "%");
    addKnob (sustainK, "sustain",  juce::String::fromUTF8 ("\xe3\x81\xae\xe3\x81\xb3"), language->sustain_tip(), "%");
    addKnob (ringK,    "ring",     language->ring_label(), language->ring_tip(), "%");   // v1.9.5 艶

    addKnob (liftK,    "lift_amt", language->lift_label(), language->lift_tip(), "%");   // v2.0.0 サビリフト

    addKnob (makeupK,  "makeup",   juce::String::fromUTF8 ("\xe4\xbb\x95\xe4\xb8\x8a\xe3\x81\x92\xe9\x9f\xb3\xe9\x87\x8f"), language->makeup(),    "dB");
    addKnob (outVolK,  "out_vol",  language->T ("最終音量", "OUT VOL"),
             language->T ("全体の最終音量を0%〜250%（100%=標準等倍）で音質劣化なく直感的に調整します。",
                          "Adjusts final output volume cleanly from 0% to 250% (100% = unity) with zero saturation loss."), "%");
    outVolK.slider.setVisible (false);
    outVolK.label.setVisible (false);
    addKnob (mixK,     "mix",      juce::String::fromUTF8 ("\xe3\x82\xa8\xe3\x83\x95\xe3\x82\xa7\xe3\x82\xaf\xe3\x83\x88\xe9\x87\x8f"), language->mix(),       "%");
    addKnob (widthK,   "width",    juce::String::fromUTF8 ("\xe3\x81\xb2\xe3\x82\x8d\xe3\x81\x8c\xe3\x82\x8a"), language->width(),     "%");
    addKnob (doublerK, "doubler",  juce::String::fromUTF8 ("\xe3\x81\x8b\xe3\x81\x95\xe3\x81\xad"), language->doubler(),   "%");
    addKnob (delayK,   "delay",    juce::String::fromUTF8 ("\xe3\x82\x84\xe3\x81\xbe\xe3\x81\xb3\xe3\x81\x93"), language->delay_tip(), "%");
    addKnob (revSizeK, "revsize",  juce::String::fromUTF8 ("\xe9\x83\xa8\xe5\xb1\x8b\xe3\x81\xae\xe5\xba\x83\xe3\x81\x95"), language->revsize(),   "%");
    addKnob (revMixK,  "revmix",   juce::String::fromUTF8 ("\xe3\x81\xb2\xe3\x81\xb3\xe3\x81\x8d"), language->revmix(),    "%");

    // ---- Smart Dynamic EQ knobs ----
    addKnob (seqAmountK, "seq_amount", language->seq_amount_label(), language->seq_amount_tip(), "%");
    addKnob (seqFocusK,  "seq_focus",  language->seq_focus_label(),  language->seq_focus_tip(),  "%");
    addKnob (seqF1K, "seq_f1", language->seq_freq_label(),  language->seq_freq_tip(),  "Hz");
    addKnob (seqD1K, "seq_d1", language->seq_depth_label(), language->seq_depth_tip(), "dB");
    addKnob (seqF2K, "seq_f2", language->seq_freq_label(),  language->seq_freq_tip(),  "Hz");
    addKnob (seqD2K, "seq_d2", language->seq_depth_label(), language->seq_depth_tip(), "dB");
    addKnob (seqF3K, "seq_f3", language->seq_freq_label(),  language->seq_freq_tip(),  "Hz");
    addKnob (seqD3K, "seq_d3", language->seq_depth_label(), language->seq_depth_tip(), "dB");

    // Smart EQ on/off (panel header)
    seqOnButton.setClickingTogglesState (true);
    seqOnButton.setTooltip (language->seq_on_tip());
    seqOnButton.setColour (juce::TextButton::buttonOnColourId, Palette::green);
    seqOnButton.onClick = [this]
    {
        seqOnButton.setButtonText (seqOnButton.getToggleState()
            ? juce::String::fromUTF8 ("\x45\x51\x20\x4f\x4e") : juce::String::fromUTF8 ("\x45\x51\x20\x4f\x46\x46"));
    };
    styleButton (seqOnButton);
    seqOnAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>
                      (processor.apvts, "seq_on", seqOnButton);
    seqOnButton.setButtonText (seqOnButton.getToggleState()
        ? juce::String::fromUTF8 ("\x45\x51\x20\x4f\x4e") : juce::String::fromUTF8 ("\x45\x51\x20\x4f\x46\x46"));

    // Smart EQ mode selector (自動 / 手動)
    seqModeBox.addItem (language->seq_mode_auto(),   1);
    seqModeBox.addItem (language->seq_mode_manual(), 2);
    seqModeBox.setTooltip (language->seq_mode_tip());
    seqModeBox.setJustificationType (juce::Justification::centred);
    seqModeAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
                        (processor.apvts, "seq_mode", seqModeBox);
    seqModeBox.onChange = [this] { updateSeqModeVisibility(); };
    addAndMakeVisible (seqModeBox);

    // v2.10.0 #77/#78 音源モード → v3.1「使いかた4種」
    //  ★並びは APVTS の選択肢と**同じ順**でなければならない。ComboBox の
    //   itemId は 1 から、パラメータの番号は 0 から。ここを入れ替えると
    //   古いプロジェクトが別の使いかたで開く。足すときは必ず末尾へ。
    srcModeBox.addItem (language->src_uta(),         1);   // 0 うた
    srcModeBox.addItem (language->src_gita(),        2);   // 1 アコギだけ
    srcModeBox.addItem (language->src_shaberi(),     3);   // 2 しゃべり
    srcModeBox.addItem (language->src_hikigatari(),  4);   // 3 弾き語り（v3.1 新設）
    srcModeBox.setTooltip (language->src_tip());
    srcModeBox.setJustificationType (juce::Justification::centred);
    srcModeAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
                        (processor.apvts, "src_mode", srcModeBox);
    // v8.3.0: 用途切替時にユーザーの「つぶさない(crush_on)」設定を勝手に変更しない！
    srcModeBox.onChange = [this]
    {
        processor.applyUseModeMemoryIfChanged();
        applyKnobVisibility();
        resized();
        repaint();
    };
    addAndMakeVisible (srcModeBox);

    // ---- preset combos: 3軸直交プリセット (①声質・発声 20種 × ②マイク・環境 20種 × ③曲調・ジャンル 20種) ----
    voiceBox.setTextWhenNothingSelected (language->voice_placeholder());
    fillVoiceBox (language, voiceBox);
    voiceBox.setTooltip (language->voicebox_tip() + "\n" + language->note_override());
    voiceBox.onShowPalette = [this] { openPresetPalette (1, voiceBox.getBounds(), false); };
    voiceBox.onChange = [this]
    {
        const int id = voiceBox.getSelectedId();
        if (id > 0 && id <= gzzio::kNumVoicePresets)
        {
            applyVoicePreset (id);
            autoSetupMsg.clear();   // presets replace the auto result
            processor.setUiStateProperty ("ui_voice_preset", id);
            infoText = voiceItemDescription (language, id - 1);
            overviewHint = infoText;
            voiceBox.setTooltip (infoText);
            repaint();
        }
    };
    addAndMakeVisible (voiceBox);

    micBox.setTextWhenNothingSelected (language->mic_placeholder());
    fillMicBox (language, micBox);
    micBox.setTooltip (language->micbox_tip() + "\n" + language->note_override());
    micBox.onShowPalette = [this] { openPresetPalette (2, micBox.getBounds(), false); };
    micBox.onChange = [this]
    {
        const int id = micBox.getSelectedId();
        if (id > 0 && id <= gzzio::kNumMicPresets)
        {
            applyMicPreset (id);
            autoSetupMsg.clear();
            processor.setUiStateProperty ("ui_mic_preset", id);
            infoText = micItemDescription (language, id - 1);
            overviewHint = infoText;
            micBox.setTooltip (infoText);
            repaint();
        }
    };
    addAndMakeVisible (micBox);

    // 曲調・ジャンルレシピ combo: アニソン4種・ボカロ2種・ロック3種・バラード/アコギ/R&B/シティポップ/ジャズ/Lo-Fi/ラップ/演歌/雑談/ASMR
    eqPresetBox.setTextWhenNothingSelected (language->eqpreset_placeholder());
    fillEqPresetBox (language, eqPresetBox);
    eqPresetBox.setTooltip (language->eqpreset_tip() + "\n" + language->note_override());
    eqPresetBox.onShowPalette = [this] { openPresetPalette (3, eqPresetBox.getBounds(), false); };
    eqPresetBox.onChange = [this]
    {
        const int id = eqPresetBox.getSelectedId();
        if (id > 0 && id <= gzzio::kNumEqPresets)
        {
            applyEqPreset (id);
            autoSetupMsg.clear();
            processor.setUiStateProperty ("ui_eq_preset", id);
            infoText = eqItemDescription (language, id - 1);
            overviewHint = infoText;
            eqPresetBox.setTooltip (infoText);
            repaint();
        }
    };
    addAndMakeVisible (eqPresetBox);


    // scene row
    sceneSolo.setButtonText (language->scene_solo());
    sceneTalk.setButtonText (language->scene_talk());
    auto setupRadio = [this] (juce::TextButton& b, int group, bool on)
    {
        b.setClickingTogglesState (true);
        b.setRadioGroupId (group);
        b.setToggleState (on, juce::dontSendNotification);
        b.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
        styleButton (b);
    };
    setupRadio (sceneSolo, 2002, false);
    setupRadio (sceneTalk, 2002, false);
    setupRadio (sceneBand, 2002, false);
    // v3.0-c ★シーンは「意思を持って先に選ぶ物」なので、
    //  (a) 選んだことを**プロジェクトに覚えさせる**（画面を開き直しても戻らない）
    //  (b) うた自動のあとに、シーンが決める7つだけ**戻す**
    //  ここに至った経緯: currentScene はどこにも保存されておらず、
    //  画面を開き直すと必ず「トーク配信」に戻っていた。さらに うた自動 は
    //  シーンが書いた width/doubler/delay/revsize/revmix/makeup を上書きするので、
    //  ボタンだけ光ったまま中身が消えていた（＝ボタンが嘘をついていた）。
    auto pickScene = [this] (int n)
    {
        currentScene = n;
        sceneChosen  = true;
        processor.setUiStateProperty ("ui_scene", n);
        applyScene();
    };
    sceneSolo.onClick = [this, pickScene] { pickScene (0); };
    sceneTalk.onClick = [this, pickScene] { pickScene (1); };
    sceneBand.onClick = [this, pickScene] { pickScene (2); };

    // learn button (denoise profile capture)
    learnButton.setTooltip (language->learn_tip() + "\n" + language->note_learn());
    learnButton.setColour (juce::TextButton::buttonColourId, Palette::green.withAlpha (0.16f));
    learnButton.onClick = [this] { processor.requestDenoiseLearn(); };
    // v3.0 じどう学びなおし。LEARN の隣。パラメータなので保存にも載る。
    relearnBtn.setButtonText (language->dn_relearn_label());
    relearnBtn.setTooltip (language->dn_relearn_tip());
    relearnBtn.setClickingTogglesState (true);
    relearnBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
    styleButton (relearnBtn);
    relearnAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>
                     (processor.apvts, "dn_relearn", relearnBtn);
    addAndMakeVisible (relearnBtn);

    // v2.10.0 覚えたノイズ床を捨てて自動追従へ戻す。
    // v2.8.0 の fxWarnButton と同じ作法: **効いている間だけ**サーモン色で出て、
    // 押せばその場で消える。出ていること自体が「覚えている」の表示になる。
    dnClearButton.setButtonText (language->dnlearn_done());
    dnClearButton.setTooltip (language->dnclear_tip());
    dnClearButton.setColour (juce::TextButton::buttonColourId, Palette::salmon.withAlpha (0.30f));
    dnClearButton.onClick = [this]
    {
        processor.clearDenoiseLearn();
        infoText = language->dnclear_tip();
        dnMsgTicks = 100;                      // 5秒だけ出す
        repaint();
    };
    styleButton (dnClearButton);
    addChildComponent (dnClearButton);         // 出すのは timerCallback だけ
    styleButton (learnButton);

    // ---- v3.0「つぶさない」（音量が上がっても潰れないモード）----
    //  「音量が上がったときに音が潰れないようにするモードも実装してください」への答え。
    //  置き場所は「2 音量をそろえる」の見出し。潰しているのは主にここ（圧縮）なので、
    //  効いている場所のとなりにスイッチがあるのが素直だと考えた。
    crushBtn.setButtonText (language->crush_label());
    crushBtn.setTooltip (language->crush_tip());
    crushBtn.setClickingTogglesState (true);          // ランプが付く＝ON/OFFが形で分かる
    crushBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
    styleButton (crushBtn);
    crushAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>
                      (processor.apvts, "crush_on", crushBtn);
    addAndMakeVisible (crushBtn);

    startTimerHz (35);   // v8.3.0: 35Hz 高滑らかメーター・チューナー・リアルタイムAI学習更新

    // ---- v1.5.0 / v8.3.0 hero row: 歌いながらじっくり調整できるリアルタイムAI学習（押して開始→歌いながら自動追従→再クリックで確定） ----
    autoSetupButton.setButtonText (language->autoset_label());
    autoSetupButton.setTooltip (language->T ("押すと話し声を聴きながらリアルタイムAI学習を開始します（時間制限なし・約2秒ごとに穏やかに追従）。満足したらもう一度押して確定します。",
                                             "Click to start continuous real-time AI voice learning (adapts smoothly while speaking). Click again whenever ready to lock settings."));
    autoSetupButton.setColour (juce::TextButton::buttonColourId, Palette::ice.withAlpha (0.18f));
    autoSetupButton.onClick = [this]
    {
        if (processor.isLiveAutoSetup() && processor.getAutoSetupMode() == 0)
        {
            processor.stopLiveAutoSetup();
        }
        else
        {
            processor.requestLiveAutoSetup (0);
            autoSetupMsg = language->T ("🎙 AI学習中… いつもの声で話しながら音の変化を確認し、良くなったらもう一度押して確定してください。",
                                        "🎙 AI Learning… Speak naturally while settings adapt; click again to lock.");
            infoText = autoSetupMsg;
            overviewHint = autoSetupMsg;
        }
        repaint();
    };
    styleButton (autoSetupButton);
    addAndMakeVisible (autoSetupButton);

    songSetupButton.setButtonText (language->autoset_sing_label());
    songSetupButton.setTooltip (language->T ("押すと歌声を聴きながらリアルタイムAI学習を開始します（8秒で打ち切らず、1フレーズでもサビまででも好きなだけ歌いながらリアルタイムに追従調整）。良くなったらもう一度押して確定します。",
                                             "Click to start continuous real-time AI singing calibration (no 8s cutoff — adapts smoothly as you sing). Click again to lock."));
    songSetupButton.setColour (juce::TextButton::buttonColourId, Palette::yellow);
    songSetupButton.setColour (juce::TextButton::textColourOffId, Palette::readableOn (Palette::yellow));
    songSetupButton.onClick = [this]
    {
        if (processor.isLiveAutoSetup() && processor.getAutoSetupMode() == 1)
        {
            processor.stopLiveAutoSetup();
            repaint();
            return;
        }
        if (! advancedMode)
        {
            if (easyComboPhase != 0 || processor.isAutoSetupRunning()) return;
            easyComboPhase = 1; easyComboTick = 0;
            autoSetupMsg.clear();
            repaint();
            return;
        }
        processor.requestLiveAutoSetup (1);
        autoSetupMsg = language->T ("🎤 AI学習中… 好きなだけ歌いながらリアルタイムに声質を自動調整します。しっくり来たらもう一度押して確定してください。",
                                    "🎤 AI Learning… Sing freely as AI adapts tone in real time; click again to lock.");
        infoText = autoSetupMsg;
        overviewHint = autoSetupMsg;
        repaint();
    };
    styleButton (songSetupButton);
    addAndMakeVisible (songSetupButton);

    // TEMPO FIT: set delay/reverb lengths from the current BPM
    tempoFitButton.setButtonText (language->tempofit_label());
    tempoFitButton.setTooltip (language->tempofit_tip());
    tempoFitButton.setColour (juce::TextButton::buttonColourId, Palette::blue.withAlpha (0.16f));
    tempoFitButton.onClick = [this] { applyTempoFit(); };
    styleButton (tempoFitButton);
    addAndMakeVisible (tempoFitButton);

    // v2.8.0 かんたんモードで「見えないのに効いている」エフェクトの案内ボタン
    fxWarnButton.setButtonText (language->fxwarn_label());
    fxWarnButton.setTooltip (language->fxwarn_tip());
    fxWarnButton.setColour (juce::TextButton::buttonColourId, Palette::salmon.withAlpha (0.30f));
    fxWarnButton.onClick = [this] { clearHiddenFx(); };
    styleButton (fxWarnButton);
    addChildComponent (fxWarnButton);        // 出すのは updateHiddenFxWarning() だけ

    // KEY/SCALE detection (advanced, Effects tab): 8 s chroma capture -> K-S key
    keyScaleButton.setButtonText (language->keyscale_label());
    keyScaleButton.setTooltip (language->keyscale_tip());
    keyScaleButton.setColour (juce::TextButton::buttonColourId, Palette::ice.withAlpha (0.18f));
    keyScaleButton.onClick = [this] { processor.requestKeyScan (8.0); keyScaleMsg.clear(); chordMsg.clear(); repaint(); };
    styleButton (keyScaleButton);

    // CHORD-progression suggestion from the detected key (honest: not real chord detection)
    analyzeButton.setButtonText (language->chord_label());
    analyzeButton.setTooltip (language->chord_tip());
    analyzeButton.setColour (juce::TextButton::buttonColourId, Palette::blue.withAlpha (0.16f));
    analyzeButton.onClick = [this]
    {
        int tonic; bool minor; float conf;
        if (processor.getKeyResult (tonic, minor, conf))
        {
            chordMsg = language->chord_prefix() + suggestChords (tonic, minor);
            analyzeMsgTtl = 20 * 8;
            infoText = chordMsg;
        }
        repaint();
    };
    styleButton (analyzeButton);

    styleButton (resetButton);
    resetButton.setColour (juce::TextButton::buttonColourId, Palette::salmon);
    resetButton.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
    resetButton.setTooltip (language->T ("\xe5\x85\xa8\xe3\x81\xa6\xe3\x81\xae\xe3\x83\x84\xe3\x83\x9e\xe3\x83\x9f\xe3\x82\x92\xe5\x88\x9d\xe6\x9c\x9f\xe5\x80\xa4\xe3\x81\xab\xe6\x88\xbb\xe3\x81\x97\xe3\x81\xbe\xe3\x81\x99", "Returns every knob to its default value") + "\n" + language->note_reset());
    resetButton.onClick = [this]
    {
        for (auto* param : processor.getParameters())
            param->setValueNotifyingHost (param->getDefaultValue());
        processor.setUiStateProperty ("ui_voice_preset", 0);
        processor.setUiStateProperty ("ui_mic_preset",   0);
        processor.setUiStateProperty ("ui_eq_preset",    0);
        processor.setUiStateProperty ("ui_char_preset",  0);
        processor.setUiStateProperty ("finish_preset",   -1);
        processor.setUiStateProperty ("ui_scene",        -1);
        finishPresetIndex = -1;
        currentScene      = -1;
        sceneChosen       = false;
        vividActiveRefMix = -1;
        argonOrbX = 0.50f;
        argonOrbY = 0.50f;
        argonActiveTarget = -1;
        processor.resetExtendedLiveStates();
        processor.setChorusBoostMode (false);
        processor.setAutoChorusMode (false);
        processor.setVocalExprMode (0);
        processor.setJpopPolishMode (0);
        processor.setMasteringPrismMode (0);
        processor.setOutputVolumePct (100.0f);
        outVolK.slider.setValue (100.0, juce::dontSendNotification);
        processor.setBgmUnmaskOn (false);
        processor.setBgmVocalRiderOn (false);
        processor.setRoomDereverbOn (false);
        processor.setBreathControlOn (false);
        processor.setUpwardAirOn (false);
        processor.setPitchSweetSpotOn (false);
        processor.setSingerCueMonitorOn (false);
        processor.setTailVibratoOn (false);
        processor.setVowelAlignOn (false);
        processor.setOnsetGrooveOn (false);
        processor.setMixVoiceBridgeOn (false);
        processor.setIntonationStabOn (false);
        processor.setBgmGuideMonitorOn (false);
        processor.setVocalCharPreset (0);
        processor.setMicDistStabilizerOn (false);
        processor.setSymphonicDoublerOn (false);
        processor.setAutoApplauseOn (false);
        processor.clearCustomIrFile();
        // v8.3.0: 通常のリセットでも部屋の「ノイズを測る」測定データは共有保持する（明示リセット時のみ消去）
        if (! gz::isTestDataIsolated())
            processor.resetToCleanNeutralState (true);
        syncArgonOrbFromParams();
        syncQuickAssistButtons();
        infoText.clear();
        fxInfoText.clear();
        autoSetupMsg.clear();
        overviewHint = language->T ("すべての設定を初期状態に戻しました。", "All settings have been reset to defaults.");
        refreshPresetDisplays();
        repaint();
    };

    styleButton (abA); styleButton (abB); styleButton (abCopy);
    styleButton (saveButton); styleButton (loadButton);
    abA.setClickingTogglesState (false);
    abB.setClickingTogglesState (false);
    abA.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
    abB.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
    updateABButtons();
    // v2.1.0: A/Bはプロセッサ所有(MIDIスイッチからも切り替わるため、表示は
    // タイマーで abUiDirty を拾って追随する)
   #if ! VOCALGZZIO_TRIAL
    abA.onClick    = [this] { processor.abSwitch (0); };
    abB.onClick    = [this] { processor.abSwitch (1); };
    abCopy.onClick = [this]
    {
        processor.abCopyToOther();
        abCopy.setButtonText (juce::String::fromUTF8 ("\xe2\x9c\x93"));   // tick
        juce::Component::SafePointer<VocalGzzioContent> safe (this);
        juce::Timer::callAfterDelay (450, [safe]() mutable { if (safe != nullptr) safe->updateABButtons(); });
    };
   #endif
    saveButton.onClick = [this] { savePreset(); };
    loadButton.onClick = [this] { loadPreset(); };
   #if VOCALGZZIO_TRIAL
    // 体験版: 保存系は使えない。消すのではなく「押せない+理由」を出す
    // （消すと「機能が無い製品」に見える。フル版に有ることが伝わる形にする）。
    saveButton.setEnabled (false); loadButton.setEnabled (false);
    saveButton.setTooltip (language->trial_nosave());
    loadButton.setTooltip (language->trial_nosave());
    infoText = language->trial_notice();          // 起動直後の案内欄で1回説明する
   #endif

    // ================= v1.4.0 =================
    // effects-tab knobs
    addKnob (duckK,     "duck",      language->duck_label(),      language->duck_tip(),      "%");
    addKnob (choAmtK,   "cho_amt",   language->cho_label(),       language->cho_tip(),       "%");
    addKnob (bpmK,      "bpm",       "BPM",                  language->bpm_tip(),       "");
    addKnob (dlyMsK,    "dly_ms",    "TIME",                 language->dly_ms_tip(),    "ms");
    addKnob (dlyFbK,    "dly_fb",    language->dly_fb_label(),    language->dly_fb_tip(),    "%");
    addKnob (dlyHcK,    "dly_hc",    language->dly_hc_label(),    language->dly_hc_tip(),    "Hz");
    addKnob (megaAmtK,  "mega_amt",  language->mega_amt_label(),  language->mega_amt_tip(),  "%");
    addKnob (roboFreqK, "robo_freq", language->robo_freq_label(), language->robo_freq_tip(), "Hz");
    addKnob (roboMixK,  "robo_mix",  language->robo_mix_label(),  language->robo_mix_tip(),  "%");

    // v1.8.0 voice changer (formant-preserving pitch shift) + 5-voice unison
    addKnob (vcPitchK, "vc_pitch", language->vc_pitch_label(), language->vc_pitch_tip(), "st");
    vcPitchK.slider.onValueChange = [this]
    {
        if (processor.getVcFormantAutoLink() && vcPitchK.slider.isMouseButtonDown())
        {
            const float pVal = (float) vcPitchK.slider.getValue();
            const float fVal = juce::jlimit (-12.0f, 12.0f, std::round (pVal * 0.62f * 10.0f) * 0.1f);
            if (auto* pf = processor.apvts.getParameter ("vc_form"))
                pf->setValueNotifyingHost (processor.apvts.getParameterRange ("vc_form").convertTo0to1 (fVal));
        }
    };
    // v2.10.0 きょり（距離ならし）。マイクまわりの調整なので音量パネルへ。
    addKnob (proxK,    "prox_amt", language->prox_label(),     language->prox_tip(),     "%");
    addKnob (vcFormK,  "vc_form",  language->vc_form_label(),  language->vc_form_tip(),  "st");
    addKnob (jnMixK,   "jn_mix",   language->jn_mix_label(),   language->jn_mix_tip(),   "%");

    // v2.0.0 エモート: 息(小声で息づかい) + エモ(ロングトーンで響きが開く)
    addKnob (brK,  "br_amt",  language->br_label(),  language->br_tip(),  "%");
    addKnob (emoK, "emo_amt", language->emo_label(), language->emo_tip(), "%");
    vcOnButton.setClickingTogglesState (true);
    jnOnButton.setClickingTogglesState (true);
    vcOnButton.setButtonText (language->vc_on_label());
    jnOnButton.setButtonText (language->jn_on_label());
    vcOnButton.setTooltip (language->vc_pitch_tip());
    jnOnButton.setTooltip (language->jn_mix_tip());
    styleButton (vcOnButton);
    styleButton (jnOnButton);
    vcOnAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>
                     (processor.apvts, "vc_on", vcOnButton);
    jnOnAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>
                     (processor.apvts, "jn_on", jnOnButton);
    vcOnButton.onClick = [this]
    {
        auto setP = [this] (const juce::String& pid, float v)
        {
            if (auto* prm = processor.apvts.getParameter (pid))
                prm->setValueNotifyingHost (processor.apvts.getParameterRange (pid).convertTo0to1 (v));
        };
        if (vcOnButton.getToggleState())
        {
            // ボイス変換ON時は mod_henshin ON、低遅延ロック(session)解除、ギター専用モード解除を自動保証
            setP ("mod_henshin", 1.0f);
            if (processor.apvts.getRawParameterValue ("session")->load() > 0.5f)
            {
                setP ("session", 0.0f);
                applySessionLock();
            }
            const int sm = (int) processor.apvts.getRawParameterValue ("src_mode")->load();
            if (sm == 1 || sm == 3)
                setP ("src_mode", 0.0f);

            // 初期値 (vc_pitch=0.0, vc_form=0.0) のままだとONにしても声が一切変わらないため、
            // 両方0のときは即座に変化を体感できる「🎀 ナチュラル美少女・カワボ (+4.0st / +2.8st)」を自動セット！
            const float curP = processor.apvts.getRawParameterValue ("vc_pitch")->load();
            const float curF = processor.apvts.getRawParameterValue ("vc_form")->load();
            if (std::abs (curP) < 0.05f && std::abs (curF) < 0.05f)
            {
                setP ("vc_pitch", 4.0f);
                setP ("vc_form",  2.8f);
                setP ("vc_mix",   100.0f);
            }
            if (isOverview() && isShowing())
                openVoiceChangerPopup (vcOnButton.getScreenBounds());
        }
        updateOverviewState();
        repaint();
    };
    jnOnButton.onClick = [this]
    {
        if (jnOnButton.getToggleState())
        {
            auto setP = [this] (const juce::String& pid, float v)
            {
                if (auto* prm = processor.apvts.getParameter (pid))
                    prm->setValueNotifyingHost (processor.apvts.getParameterRange (pid).convertTo0to1 (v));
            };
            setP ("mod_henshin", 1.0f);
            if (processor.apvts.getRawParameterValue ("session")->load() > 0.5f)
            {
                setP ("session", 0.0f);
                applySessionLock();
            }
            const int sm = (int) processor.apvts.getRawParameterValue ("src_mode")->load();
            if (sm == 1 || sm == 3)
                setP ("src_mode", 0.0f);
        }
        updateOverviewState();
        repaint();
    };
    addAndMakeVisible (vcOnButton);
    addAndMakeVisible (jnOnButton);
    // v2.0.0/v5.1.1: 全18種のハモリパターンを正しい順で並べる。
    for (int hi = 0; hi < 18; ++hi)
        jnHarmBox.addItem (language->jn_harm_item (hi), hi + 1);
    jnHarmBox.setTooltip (language->jn_harm_tip());
    jnHarmAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
                       (processor.apvts, "jn_harm", jnHarmBox);
    addAndMakeVisible (jnHarmBox);

    // ---- v1.9.0 auto-tune controls ----
    jnSoloButton.setClickingTogglesState (true);
    jnSoloButton.setButtonText (language->jnsolo_label());
    jnSoloButton.setTooltip (language->jnsolo_tip());
    jnSoloAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>
                       (processor.apvts, "jn_solo", jnSoloButton);
    addAndMakeVisible (jnSoloButton);

    // v2.9.0 セッションモード。旧「低遅延」ボタン(768→384サンプル)の置き換え。
    // 半分に減らしても、オンラインセッションでは自分の持ち分がほぼ残らないので
    // 足りない。「足さない(0サンプル)」を保証する構えにした。
    sessionButton.setClickingTogglesState (true);
    sessionButton.setButtonText (language->session_label());
    sessionButton.setTooltip (language->session_tip());
    // ★ONの色を指定しないと、既定の暗い地に暗い文字が乗って「セッション」が読めない
    //   (実起動のスクショで発覚)。追加遅延バッジと同じ緑にそろえる。
    sessionButton.setColour (juce::TextButton::buttonOnColourId, Palette::green);
    sessionButton.setColour (juce::TextButton::textColourOnId, Palette::readableOn (Palette::green));
    sessionAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>
                       (processor.apvts, "session", sessionButton);
    sessionButton.onClick = [this] { applySessionLock(); repaint(); };
    addAndMakeVisible (sessionButton);

    atOnButton.setClickingTogglesState (true);
    atOnButton.setButtonText (language->at_on_label());
    atOnButton.setTooltip (language->at_on_tip());
    atOnAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>
                     (processor.apvts, "at_on", atOnButton);
    atOnButton.onClick = [this]
    {
        if (atOnButton.getToggleState())
        {
            auto setP = [this] (const juce::String& pid, float v)
            {
                if (auto* prm = processor.apvts.getParameter (pid))
                    prm->setValueNotifyingHost (processor.apvts.getParameterRange (pid).convertTo0to1 (v));
            };
            setP ("mod_henshin", 1.0f);
            if (processor.apvts.getRawParameterValue ("session")->load() > 0.5f)
            {
                setP ("session", 0.0f);
                applySessionLock();
            }
            const int sm = (int) processor.apvts.getRawParameterValue ("src_mode")->load();
            if (sm == 1 || sm == 3)
                setP ("src_mode", 0.0f);
        }
        updateOverviewState();
        repaint();
    };
    addAndMakeVisible (atOnButton);

    // Key: language-neutral note names, filled straight from the choice param.
    fillComboFromChoiceParam (atKeyBox, "at_key");
    atKeyBox.setTooltip (language->at_on_tip());
    atKeyAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
                      (processor.apvts, "at_key", atKeyBox);
    addAndMakeVisible (atKeyBox);

    // Scale: bilingual labels rebuilt on language change (see refreshLanguage).
    for (int i = 0; i < 9; ++i) atScaleBox.addItem (scaleItemName (language, i), i + 1);
    atScaleBox.setTooltip (language->at_on_tip());
    atScaleAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
                        (processor.apvts, "at_scale", atScaleBox);
    addAndMakeVisible (atScaleBox);

    auto setupAtSlider = [this] (juce::Slider& s, const juce::String& id, const juce::String& tt,
                                 std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>& at)
    {
        s.setSliderStyle (juce::Slider::LinearHorizontal);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 44, 18);
        s.setColour (juce::Slider::textBoxTextColourId, Palette::ink);
        s.setColour (juce::Slider::textBoxOutlineColourId, Palette::panelLn);
        s.setColour (juce::Slider::textBoxBackgroundColourId, Palette::track.withAlpha (0.35f));
        s.setTextValueSuffix (" %");
        s.setTooltip (tt);
        addAndMakeVisible (s);
        at = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (processor.apvts, id, s);
    };
    setupAtSlider (atAmountSlider, "at_amount", language->at_amount_tip(), atAmountAttach);
    setupAtSlider (atSpeedSlider,  "at_speed",  language->at_speed_tip(),  atSpeedAttach);
    setupAtSlider (ornSlider,      "orn_amt",   language->orn_tip(),       ornAttach);   // v2.7.0 こぶし

    // effects-tab combos (items mirror the choice parameters)
    fillComboFromChoiceParam (revTypeBox, "rev_type");
    revTypeBox.setTooltip (language->rev_type_tip());
    if (auto* revParam = processor.apvts.getParameter ("rev_type"))
    {
        // v5.9.0: revTypeBox は7項目(0..6)表示、rev_type パラメータは13項目(0..12)保持のため、
        // JUCE 標準 ComboBoxAttachment の正規化スケーリングによる番号ズレ(2→1表示や選択時の4誤設定)を防ぎ、1対1で同期する。
        revTypeParamAttach = std::make_unique<juce::ParameterAttachment> (
            *revParam,
            [this] (float newValue)
            {
                const int rawIdx = juce::jlimit (0, kRevTypeCount - 1, (int) std::lround (newValue));
                const int boxIdx = (rawIdx >= kHeyaFirst)
                                     ? ((rawIdx == 12) ? 2 : (rawIdx >= 10 ? 3 : 1))
                                     : rawIdx;
                if (revTypeBox.getSelectedItemIndex() != boxIdx)
                {
                    const juce::ScopedValueSetter<bool> svs (revTypeSyncing, true);
                    revTypeBox.setSelectedItemIndex (boxIdx, juce::sendNotificationSync);
                }
            },
            nullptr);
    }
    revTypeBox.onChange = [this]
    {
        const juce::String d[7] = { language->rev_desc_normal(), language->rev_desc_room(),
                                    language->rev_desc_plate(),  language->rev_desc_hall(),
                                    language->rev_desc_church(), language->rev_desc_spring(),
                                    language->rev_desc_shimmer() };
        const int sel = juce::jlimit (0, kHeyaFirst - 1, revTypeBox.getSelectedId() - 1);
        if (! revTypeSyncing && revTypeParamAttach != nullptr && revTypeBox.getSelectedId() > 0)
            revTypeParamAttach->setValueAsCompleteGesture ((float) sel);
        const juce::String desc = d[sel];
        fxInfoText = desc;
        infoText   = desc;   // v1.6.0: the combo lives in section 4, so explain there too
        revTypeBox.setTooltip (language->rev_type_tip() + "\n" + desc);
        repaint();
    };
    if (revTypeParamAttach != nullptr)
        revTypeParamAttach->sendInitialUpdate();

    fillComboFromChoiceParam (dlySyncBox, "dly_sync");
    dlySyncBox.setTooltip (language->dly_sync_tip());
    dlySyncAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
                        (processor.apvts, "dly_sync", dlySyncBox);
    dlySyncBox.onChange = [this]
    {
        const bool msMode = (dlySyncBox.getSelectedId() == 1);
        dlyMsK.slider.setEnabled (msMode);
        dlyMsK.slider.setAlpha (msMode ? 1.0f : 0.4f);
        repaint();
    };

    fillComboFromChoiceParam (megaTypeBox, "mega_type");
    megaTypeBox.setTooltip (language->mega_type_tip());
    megaTypeAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>
                         (processor.apvts, "mega_type", megaTypeBox);
    megaTypeBox.onChange = [this]
    {
        const juce::String d[3] = { language->mega_desc_kakusei(), language->mega_desc_radio(),
                                    language->mega_desc_lofi() };
        fxInfoText = d[juce::jlimit (0, 2, megaTypeBox.getSelectedId() - 1)];
        repaint();
    };

    // character-voice presets (robot + megaphone combos, display persisted)
    charBox.setTextWhenNothingSelected (language->char_placeholder());
    charBox.setTooltip (language->char_tip());
    charBox.setJustificationType (juce::Justification::centredLeft);
    for (int i = 0; i < gzzio::kNumCharPresets; ++i)
        charBox.addItem (charItemName (language, i), i + 1);
    charBox.onShowPalette = [this] { openPresetPalette (4, charBox.getBounds(), false); };
    charBox.onChange = [this]
    {
        const int id = charBox.getSelectedId();
        if (id <= 0) return;
        const auto& c = gzzio::kCharPresets[juce::jlimit (0, gzzio::kNumCharPresets - 1, id - 1)];
        auto setP = [this] (const juce::String& pid, float v)
        {
            if (auto* prm = processor.apvts.getParameter (pid))
                prm->setValueNotifyingHost (processor.apvts.getParameterRange (pid).convertTo0to1 (v));
        };
        setP ("vc_on",     c.vcOn ? 1.0f : 0.0f);
        setP ("vc_pitch",  c.vcPitch);
        setP ("vc_form",   c.vcForm);
        setP ("vc_mix",    c.vcMix);
        setP ("robo_freq", c.roboFreq);
        setP ("robo_mix",  c.roboMix);
        setP ("mega_type", (float) c.megaType);
        setP ("mega_amt",  c.megaAmt);
        if (c.vcOn)
        {
            setP ("mod_henshin", 1.0f);
            if (processor.apvts.getRawParameterValue ("session")->load() > 0.5f)
            {
                setP ("session", 0.0f);
                applySessionLock();
            }
            const int sm = (int) processor.apvts.getRawParameterValue ("src_mode")->load();
            if (sm == 1 || sm == 3)
                setP ("src_mode", 0.0f);
        }
        if (c.roboMix > 0.5f || c.megaAmt > 0.5f)
        {
            setP ("mod_chara", 1.0f);
            setP ("robo_on",   c.roboMix > 0.5f ? 1.0f : 0.0f);
            setP ("mega_on",   c.megaAmt > 0.5f ? 1.0f : 0.0f);
        }
        processor.setUiStateProperty ("ui_char_preset", id);
        fxInfoText   = charItemDescription (language, id - 1);
        overviewHint = fxInfoText;
        charBox.setTooltip (fxInfoText);
        updateOverviewState();
        repaint();
    };
    addAndMakeVisible (charBox);

    // v2.1.0 MIDIスイッチ設定(フットスイッチ/パッド割当)
    midiButton.setButtonText (language->midi_btn_label());
    midiButton.setTooltip (language->midi_btn_tip());
    midiButton.setColour (juce::TextButton::buttonColourId, Palette::green.withAlpha (0.16f));
    styleButton (midiButton);
    midiButton.onClick = [this]
    {
        auto panel = std::make_unique<MidiMapPanel> (processor, language);
        launchManagedCallOut (std::move (panel), midiButton.getBounds());
    };
    addAndMakeVisible (midiButton);

    // v8.3.0 コントローラー（ゲームパッド）ボタン割当カスタマイズ設定
    padMapButton.setButtonText (language->T ("パッド割当", "Pad Map"));
    padMapButton.setTooltip (language->T ("ゲームコントローラーの各ボタン割当と推奨ライブプリセットを編集します。",
                                          "Customize game controller button assignments and recommended live presets."));
    padMapButton.setColour (juce::TextButton::buttonColourId, Palette::ice.withAlpha (0.20f));
    styleButton (padMapButton);
    padMapButton.setComponentID ("gamepadMapBtn");
    padMapButton.onClick = [this] { openGamepadMapPopup (padMapButton.getScreenBounds()); };
    addChildComponent (padMapButton);

    // v2.10.0 点検（ゼロ遅延の自己証明／名前ごとの設定／不具合の手がかり）
    checkupButton.setButtonText (language->checkup_label());
    checkupButton.setTooltip (language->checkup_tip());
    checkupButton.setColour (juce::TextButton::buttonColourId, Palette::ice.withAlpha (0.20f));
    styleButton (checkupButton);
    checkupButton.onClick = [this]
    {
        auto panel = std::make_unique<CheckupPanel> (processor, language);
        launchManagedCallOut (std::move (panel), checkupButton.getBounds());
    };
    addAndMakeVisible (checkupButton);

    // v5.5.0 配信ミニバー（OBS・歌詞・コメント欄の隅に常駐できる 520×115px コンパクトバー）
    miniBarButton.setButtonText (language->T ("ミニバー", "Mini-Bar"));
    miniBarButton.setTooltip (language->T ("OBSや歌詞・コメント欄の隅に置けるコンパクトな配信ミニバー画面（520×115px・最前面ピン留め可）に切り替えます。",
                                           "Switch to the compact Streaming Mini-Bar (520x115 px, optional Always-on-Top pin) for OBS, lyrics, and chat."));
    miniBarButton.setColour (juce::TextButton::buttonColourId, Palette::panel2);
    styleButton (miniBarButton);
    miniBarButton.onClick = [this] { requestMiniBarMode (true); };
    addChildComponent (miniBarButton);

    // v4.7.0 入出力モノラル・マイク中央寄せ設定（詳細画面からも常に開けるようにする）
    routeButton.setButtonText (language->T ("入出力", "I/O"));
    routeButton.setTooltip (language->T ("マイク入力（自動モノラル／入力1モノラル／入力2モノラル／ステレオ）と、出力（モノラル／ステレオ）を切り替えます。",
                                         "Switch mic input (Auto Mono, Input 1 Mono, Input 2 Mono, Stereo) and output (Mono / Stereo)."));
    routeButton.setColour (juce::TextButton::buttonColourId, Palette::blue.withAlpha (0.20f));
    styleButton (routeButton);
    routeButton.onClick = [this]
    {
        openRoutePopup (routeButton.getScreenBounds());
    };
    addChildComponent (routeButton);

    // v4.8.0 BGMプレイヤー・1クリックWAV録音・30秒さかのぼり保存・声質ターゲット診断（詳細画面からも開けるようにする）
    stageButton.setButtonText (language->T ("BGM録音", "BGM/REC"));
    stageButton.setTooltip (language->T ("カラオケ・BGMプレイヤー（キー変更・自動BGMダッキング・WDM混音選択）、1クリックWAV録音＆直前30秒さかのぼり保存、5秒声質ターゲット診断、絶叫セーフティガードを開きます。",
                                         "Opens Karaoke/BGM player, 1-click WAV recorder & 30s retroactive save, 5s Voice Target AI tuner, and Scream Safety Guard."));
    stageButton.setColour (juce::TextButton::buttonColourId, Palette::yellow.withAlpha (0.22f));
    styleButton (stageButton);
    stageButton.onClick = [this]
    {
        openStageStudioPopup (stageButton.getScreenBounds());
    };
    addChildComponent (stageButton);

    // v2.2.0 配信出力(単体起動版のみ。プラグイン版はホストが配線するので出さない)
    streamButton.setButtonText (language->so_btn_label());
    streamButton.setTooltip (language->so_btn_tip());
    streamButton.setColour (juce::TextButton::buttonColourId, Palette::salmon.withAlpha (0.18f));
    styleButton (streamButton);
    streamButton.onClick = [this]
    {
        auto panel = std::make_unique<StreamOutPanel> (processor, language);
        launchManagedCallOut (std::move (panel), streamButton.getBounds());
    };
    addChildComponent (streamButton);   // 表示は applyTabVisibility 側で決める

    // TAP tempo: average the last few intervals into the BPM parameter
    tapButton.setTooltip (language->tap_tip());
    tapButton.setColour (juce::TextButton::buttonColourId, Palette::blue.withAlpha (0.16f));
    styleButton (tapButton);
    tapButton.onClick = [this]
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (lastTapMs > 0.0 && now - lastTapMs < 2000.0 && now > lastTapMs + 150.0)
        {
            const float bpmNow = (float) (60000.0 / (now - lastTapMs));
            tapBpm = tapCount > 0
                       ? tapBpm + (bpmNow - tapBpm) / (float) juce::jmin (tapCount + 1, 4)
                       : bpmNow;
            ++tapCount;
            if (auto* prm = processor.apvts.getParameter ("bpm"))
                prm->setValueNotifyingHost (processor.apvts.getParameterRange ("bpm")
                    .convertTo0to1 (juce::jlimit (50.0f, 300.0f, tapBpm)));
        }
        else
        {
            tapCount = 0;
            tapBpm = 0.0f;
        }
        lastTapMs = now;
    };

    // right-column tabs (EQ | effects)
    tabFxButton.setButtonText (language->fx_tab_fx());
    auto setupTab = [this] (juce::TextButton& b, bool on)
    {
        b.setClickingTogglesState (true);
        b.setRadioGroupId (2003);
        b.setToggleState (on, juce::dontSendNotification);
        b.setColour (juce::TextButton::buttonOnColourId, Palette::blue);
        styleButton (b);
    };
    setupTab (tabEqButton, true);
    setupTab (tabFxButton, false);
    tabEqButton.onClick = [this] { currentTab = 0; if (onUiStateChange) onUiStateChange ("ui_tab", 0); updateTabVisibility(); };
    tabFxButton.onClick = [this] { currentTab = 1; if (onUiStateChange) onUiStateChange ("ui_tab", 1); updateTabVisibility(); };
    //  検査が**本物のタブを押す**ための名札（へんしんの中身は「エフェクト」側にある）
    tabEqButton.setComponentID ("tabEq");
    tabFxButton.setComponentID ("tabFx");

    // v5.9.0: 詳細画面の右パネル上部に「歌うま補正（ゼロ遅延一括アシスト）」と「自然音程（1クリック音程補正）」を常設
    singSkillBtn.setButtonText (language->sing_skill_label());
    singSkillBtn.setTooltip (language->sing_skill_tip());
    singSkillBtn.setClickingTogglesState (true);
    singSkillBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
    styleButton (singSkillBtn);
    singSkillBtn.setComponentID ("singSkillQuick");
    singSkillBtn.onClick = [this]
    {
        const bool nextOn = ! processor.isSingingSkillSuiteActive();
        // v8.3.0: プロ仕様・バレない歌うま補正（わざとらしい語尾ビブラートはOFF固定）
        processor.applySingingSkillSuite (nextOn, 1, false);
        syncQuickAssistButtons();
        infoText = nextOn
            ? language->T ("歌うま補正 ON：±11セントの人間味を残した自然なピッチ安定・高音支え・母音統一が有効です（遅延0.0ms）。",
                           "Stealth Skill Assist ON: +/-11c human-deadzone pitch stability, high-note support & vowel balance (0.0 ms).")
            : language->T ("歌うま補正 OFF：歌唱アシスト群をオフにしました。",
                           "Skill Assist OFF.");
        repaint();
    };

    quickPitchBtn.setButtonText (language->quick_pitch_label());
    quickPitchBtn.setTooltip (language->quick_pitch_tip());
    quickPitchBtn.setClickingTogglesState (true);
    quickPitchBtn.setColour (juce::TextButton::buttonOnColourId, Palette::blue);
    styleButton (quickPitchBtn);
    quickPitchBtn.setComponentID ("quickPitch");
    quickPitchBtn.onClick = [this]
    {
        const bool nextAt = ! (processor.apvts.getRawParameterValue ("at_on")->load() > 0.5f);
        auto setP = [this] (const char* pid, float v)
        {
            if (auto* prm = processor.apvts.getParameter (pid))
                prm->setValueNotifyingHost (processor.apvts.getParameterRange (pid).convertTo0to1 (v));
        };
        if (nextAt)
        {
            int tonic = 0; bool minor = false; float conf = 0.0f;
            const bool hasScannedKey = processor.getKeyResult (tonic, minor, conf);
            // キー未解析のままCメジャー固定だと別キーの曲で外れるため、未解析時は安全な半音階へ自動調整
            if (! hasScannedKey && (int) std::lround (processor.apvts.getRawParameterValue ("at_scale")->load()) == 1)
                setP ("at_scale", 0.0f);
            // 元の音程が中途半端に残って生声と混ざる違和感を防ぐため、十分な補正深さ(86%)を確保
            if (processor.apvts.getRawParameterValue ("at_amount")->load() < 55.0f)
                setP ("at_amount", 86.0f);
        }
        setP ("at_on", nextAt ? 1.0f : 0.0f);
        syncQuickAssistButtons();
        infoText = nextAt
            ? language->T ("自然音程 ON：100%補正音出力（原音混入なし）で滑らかに音程を整えます。※オーディオIFのダイレクトモニター（元の声）と重なる場合はIF側モニターか「返し音」をOFFにしてください。",
                           "Auto Pitch ON: 100% wet pitch correction active (zero dry bleed). If your audio interface direct monitor mixes raw voice, mute Direct Monitor or Self-Monitor.")
            : language->T ("自然音程 OFF：追加遅延 0.0ms のライブ低遅延状態に戻しました。",
                           "Auto Pitch OFF: returned to 0.0 ms zero-latency mode.");
        repaint();
    };

    detailMicSafuBtn.setClickingTogglesState (false);
    detailMicSafuBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
    detailMicSafuBtn.setTooltip (language->T ("追加遅延0.0msで「あー」発声中のパリパリ・チリチリ放電音、劣化した風防スポンジのサフー共鳴尾、スピーカー擦れ歪みを除去します（クリックで OFF ➔ 標準 ➔ 強力）。",
                                              "Zero-latency (0.0 ms) repair for mid-vowel capsule crackle, degraded foam chuffing tails, and diaphragm rub & buzz (click: OFF -> Auto -> Deep)."));
    styleButton (detailMicSafuBtn);
    detailMicSafuBtn.setComponentID ("detailMicSafu");
    detailMicSafuBtn.onClick = [this]
    {
        processor.cycleMicSafuMode();
        syncQuickAssistButtons();
        const int sm = processor.getMicSafuMode();
        infoText = (sm == 2)
            ? language->T ("劣化修復 [強力]：湿気カプセルのパリパリ放電・風防スポンジのサフー共鳴尾・擦れ歪みを深層除去します（遅延0.0ms・子音保護）。",
                           "Mic Fix [Deep]: deep zero-latency suppression of capsule crackle, sponge chuffing tails & rub-and-buzz.")
            : (sm == 1)
                ? language->T ("劣化修復 [標準]：歌声の透明感を保ったまま、発声中のパリパリ放電やサフサフ共鳴を除去します（遅延0.0ms）。",
                               "Mic Fix [Auto]: transparent zero-latency suppression of mid-vowel crackle & sponge safu.")
                : language->T ("劣化修復 [OFF]：マイク劣化修復をオフにしました。",
                               "Mic Fix [OFF]: broken-mic repair turned off.");
        resized();
        repaint();
    };

    detailMonMuteBtn.setClickingTogglesState (true);
    detailMonMuteBtn.setColour (juce::TextButton::buttonOnColourId, Palette::salmon);
    detailMonMuteBtn.setTooltip (language->T ("スタンドアロン起動時に、自分のヘッドホン／スピーカーへの返し音だけをミュートします（配信出力や録音はそのまま継続）。自分の生声やオーディオIFのダイレクトモニターと重なって二重に聴こえる時にONにしてください。",
                                              "Mutes local headphone/speaker self-monitoring in Standalone while keeping Stream Output and recording active. Turn ON if your raw voice or audio-interface Direct Monitor doubles with the processed voice."));
    styleButton (detailMonMuteBtn);
    detailMonMuteBtn.setComponentID ("detailMonMute");
    detailMonMuteBtn.onClick = [this]
    {
        const bool nextMute = ! processor.getMonitorMute();
        processor.setMonitorMute (nextMute);
        syncQuickAssistButtons();
        infoText = nextMute
            ? language->T ("返しミュート ON：自分のヘッドホンへの返し音を消しました（配信出力・録音はそのまま継続します）。",
                           "Self-Monitor Muted: local headphone return muted (Stream Out & recording stay active).")
            : language->T ("返し音 ON：ヘッドホンへのモニタリング返し音を再開しました。",
                           "Self-Monitor ON: local headphone monitoring restored.");
        resized();
        repaint();
    };

    // v7.0.0: REAPER(VST3)でも単体起動版でも絶対に隠れない常設マイク消音（8msポップレス咳払いミュート）ボタン
    detailMuteBtn.setClickingTogglesState (true);
    detailMuteBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe11d48));
    detailMuteBtn.setColour (juce::TextButton::textColourOnId,   juce::Colours::white);
    styleButton (detailMuteBtn);
    detailMuteBtn.setComponentID ("detailMute");
    detailMuteBtn.onClick = [this]
    {
        processor.toggleCoughMute();
        syncQuickAssistButtons();
        const bool muted = processor.getCoughMute();
        autoSetupMsg = muted
            ? language->T ("🔇 ミュート ON：マイク出力を滑らかに消音しました（もう一度押すと復帰）。",
                           "🔇 Muted: Microphone output smoothly muted (click again to unmute).")
            : language->T ("🔊 ミュート解除：マイク音声出力を再開しました。",
                           "🔊 Unmuted: Microphone audio output restored.");
        infoText = autoSetupMsg;
        resized();
        repaint();
    };

    // v7.0.0: 音声DSP超低負荷モード(dawLiveEcoMode)直結の1クリック『⚡ 軽量』ボタン
    detailLiteBtn.setClickingTogglesState (true);
    styleButton (detailLiteBtn);
    detailLiteBtn.setComponentID ("detailLite");
    detailLiteBtn.onClick = [this]
    {
        setLiteMode (! isLiteMode());
        syncQuickAssistButtons();
        autoSetupMsg = overviewHint;
        resized();
        repaint();
    };

    // v7.0.0: 音楽制作主要10言語ワンタッチ切替ボタン
    styleButton (globalLangBtn);
    globalLangBtn.setComponentID ("globalLang");
    globalLangBtn.onClick = [this]
    {
        openGlobalLanguagePopup (localAreaToGlobal (globalLangBtn.getBounds()));
    };

    syncQuickAssistButtons();

    // v2.4.0: 「かんたん/こだわり」ボタンは廃止。ヘッダの大きなスイッチ
    //         (drawThemeCross / mouseDown 内 idx=6) が同じ役目を担う。

    // red module lamps (knob-centre on/off)
    addLamp (lampGate, "gate_on");
    addLamp (lampDn,   "dn_on");
    addLamp (lampDs,   "ds_on");
    addLamp (lampDbl,  "dbl_on");
    addLamp (lampDly,  "dly_on");
    addLamp (lampRev,  "revon");
    addLamp (lampMega, "mega_on");
    addLamp (lampCho,  "cho_on");
    addLamp (lampRobo, "robo_on");
    // ==========================================

    // font-size slider (text only)
    fontSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    fontSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 46, 18);
    fontSlider.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + "%"; };
    fontSlider.valueFromTextFunction = [] (const juce::String& t)
    // v2.8.0: スライダーは150%まであるのに、数値を打ち込むと120%で止まっていた。
    { return juce::jlimit (0.80, 1.50, t.retainCharacters ("0123456789.").getDoubleValue() / 100.0); };
    fontSlider.setColour (juce::Slider::textBoxTextColourId, Palette::ink);
    fontSlider.setColour (juce::Slider::textBoxOutlineColourId, Palette::panelLn);
    fontSlider.setColour (juce::Slider::textBoxBackgroundColourId, Palette::track.withAlpha (0.35f));
    fontSlider.setRange (0.80, 1.50, 0.01);   // v1.5.0: up to 150 percent
    fontSlider.setValue (1.0, juce::dontSendNotification);
    fontSlider.setDoubleClickReturnValue (true, 1.0);
    fontSlider.setTooltip (language->fontsize_tip());
    fontSlider.onValueChange = [this]
    {
        if (onFontChange) onFontChange ((float) fontSlider.getValue());
    };
    addAndMakeVisible (fontSlider);

    fontSliderLabel.setText (language->fontsize_label(), juce::dontSendNotification);
    fontSliderLabel.setJustificationType (juce::Justification::centredRight);
    fontSliderLabel.getProperties().set ("fontH", 11.5);
    fontSliderLabel.getProperties().set ("bold", true);
    fontSliderLabel.setTooltip (language->fontsize_tip());
    addAndMakeVisible (fontSliderLabel);

    // window-zoom slider (geometry ratio)
    zoomSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    zoomSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 46, 18);
    zoomSlider.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100.0)) + "%"; };
    zoomSlider.valueFromTextFunction = [] (const juce::String& t)
    { return juce::jlimit (0.70, 1.40, t.retainCharacters ("0123456789.").getDoubleValue() / 100.0); };
    zoomSlider.setColour (juce::Slider::textBoxTextColourId, Palette::ink);
    zoomSlider.setColour (juce::Slider::textBoxOutlineColourId, Palette::panelLn);
    zoomSlider.setColour (juce::Slider::textBoxBackgroundColourId, Palette::track.withAlpha (0.35f));
    zoomSlider.setRange (0.70, 1.40, 0.01);
    zoomSlider.setValue (1.00, juce::dontSendNotification);
    zoomSlider.setDoubleClickReturnValue (true, 1.00);
    zoomSlider.setTooltip (language->zoom_tip());
    zoomSlider.onValueChange = [this]
    {
        if (onScaleChange) onScaleChange ((float) zoomSlider.getValue());
    };
    addAndMakeVisible (zoomSlider);

    zoomSliderLabel.setText (language->zoom_label(), juce::dontSendNotification);
    zoomSliderLabel.setJustificationType (juce::Justification::centredRight);
    zoomSliderLabel.getProperties().set ("fontH", 11.5);
    zoomSliderLabel.getProperties().set ("bold", true);
    zoomSliderLabel.setTooltip (language->zoom_tip());
    addAndMakeVisible (zoomSliderLabel);

    // v2.12.0 ヘッダの極小スライダー(高さ13px)は廃止して、ボタン→大きな
    // スライダーの吹き出しに。元の2本は値の器として残す(非表示)。
    fontSlider.setVisible (false); fontSliderLabel.setVisible (false);
    zoomSlider.setVisible (false); zoomSliderLabel.setVisible (false);
    // v3.1 §4 「ぜんたい」の列に常設したとき、検査から名指しで見つけられるように。
    fontSlider.setComponentID ("uiFontSize");
    zoomSlider.setComponentID ("uiZoom");
    // v2.12.0: テーマもここへ引っ越したので、名前は「文字・見た目」。
    //  ★英語(ブランド)テーマで「Text・見た目」と混ざっていたので T() を通す。
    sizePopBtn.setButtonText (language->look_label());
    sizePopBtn.setTooltip (language->fontsize_tip());
    styleButton (sizePopBtn);
    sizePopBtn.onClick = [this]
    {
        // 大きいスライダー2本の吹き出し。動かすと隠れている元スライダーへ
        // 値を送る→既存の onValueChange がそのまま働く(保存・復元も従来どおり)。
        class SizePanel : public juce::Component,
                          public EditorPopupLifecycleHook
        {
            std::shared_ptr<tip::Language> language;
        public:
            SizePanel (VocalGzzioContent& owner, juce::Slider& fontS, juce::Slider& zoomS)
                : language (owner.language), ow (owner), safeOw (&owner)
            {
                auto setup = [this] (juce::Slider& big, juce::Slider& src,
                                     juce::Label& lab, const juce::String& text)
                {
                    lab.setText (text, juce::dontSendNotification);
                    lab.getProperties().set ("fontH", 17.0);
                    lab.getProperties().set ("bold", true);
                    addAndMakeVisible (lab);
                    big.setSliderStyle (juce::Slider::LinearHorizontal);
                    big.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 30);
                    big.setColour (juce::Slider::textBoxTextColourId, Palette::ink);
                    big.setColour (juce::Slider::textBoxOutlineColourId, Palette::panelLn);
                    big.setColour (juce::Slider::textBoxBackgroundColourId,
                                   Palette::track.withAlpha (0.35f));
                    // ★表示関数は setValue より前に。JUCE は setValue の時点で
                    //   文字を作るので、後から入れると「1.00」のままになる(実測)。
                    big.textFromValueFunction = [] (double v)
                        { return juce::String (juce::roundToInt (v * 100.0)) + "%"; };
                    juce::Component::SafePointer<juce::Slider> safeSrc (&src);
                    big.valueFromTextFunction = [safeSrc] (const juce::String& t)
                    {
                        if (safeSrc == nullptr) return 1.0;
                        return juce::jlimit (safeSrc->getMinimum(), safeSrc->getMaximum(),
                                 t.retainCharacters ("0123456789.").getDoubleValue() / 100.0);
                    };
                    big.setRange (src.getMinimum(), src.getMaximum(), src.getInterval());
                    big.setValue (src.getValue(), juce::dontSendNotification);
                    big.setDoubleClickReturnValue (true, 1.0);
                    big.updateText();
                    big.onValueChange = [this, &big, safeSrc]
                    {
                        if (! detached && safeSrc != nullptr)
                            safeSrc->setValue (big.getValue(), juce::sendNotificationSync);
                    };
                    addAndMakeVisible (big);
                };
                setup (bigFont, fontS, labFont, language->fontsize_label());
                setup (bigZoom, zoomS, labZoom, language->zoom_label());

                // ---- v3.1「ぜんぶ表示」（使いかた4種の逃げ道）----
                //  使いかたで通らないツマミも画面に出す。上級者向けなので
                //  ヘッダには置かず、ここ（文字・見た目の吹き出し）に置く。
                showAllBtn.setButtonText (language->showall_label());
                showAllBtn.setTooltip (language->showall_tip());
                showAllBtn.setClickingTogglesState (true);
                showAllBtn.setToggleState (ow.showAllKnobs, juce::dontSendNotification);
                showAllBtn.onClick = [this]
                {
                    if (detached || safeOw == nullptr) return;
                    ow.showAllKnobs = showAllBtn.getToggleState();
                    ow.processor.setUiStateProperty ("ui_show_all", ow.showAllKnobs);
                    ow.applyKnobVisibility();
                    ow.resized();
                    ow.repaint();
                    refresh();
                };
                addAndMakeVisible (showAllBtn);

                liteBtn.setButtonText (language->T ("軽量モード (省負荷)", "Lite mode (low GPU)"));
                liteBtn.setTooltip (language->T ("4096点FFTスペクトラム描画・背景アニメ・半透明ガラス合成を休止し、3D配信ソフトや重いゲーム併用時のGPU/CPU負荷を極小化します（音声DSPの音質は100%そのまま維持されます）。", "Pauses 4096-pt FFT spectrum, background animations, and glass overdraw to minimize GPU/CPU usage while keeping 100% full audio DSP quality."));
                liteBtn.setClickingTogglesState (true);
                liteBtn.setToggleState (ow.isLiteMode(), juce::dontSendNotification);
                liteBtn.onClick = [this]
                {
                    ow.setLiteMode (liteBtn.getToggleState());
                    refresh();
                };
                addAndMakeVisible (liteBtn);

                knobArtBtn.setButtonText (language->T ("装飾アート表示 (背景ボケ・宝石・歯車・ゆるふわ)", "Decorative Art (Bokeh, Gems, Gears & Kawaii)"));
                knobArtBtn.setTooltip (language->T ("背景の花火ボケ・宝石・時計ムーブメント歯車・ゆるふわ装飾アートワーク表示をON/OFFします。既定のOFFでは視認性と統一感を最優先したモダン・プロスタジオ画面になります。",
                                                    "Toggles decorative artwork (bokeh, jewels, watch gears, kawaii ornaments). Keep OFF for a clean, cohesive modern pro-studio interface."));
                knobArtBtn.setClickingTogglesState (true);
                knobArtBtn.setToggleState (ow.isKnobInnerArtOn(), juce::dontSendNotification);
                knobArtBtn.onClick = [this]
                {
                    ow.setKnobInnerArtOn (knobArtBtn.getToggleState());
                    refresh();
                };
                addAndMakeVisible (knobArtBtn);

                updCheckBtn.setButtonText (language->T ("起動時に更新を確認", "Check Updates at Startup"));
                updCheckBtn.setTooltip (language->T ("起動時に1回だけ別プロセス分離方式でGitHubの最新リリースを確認します。DAW（Cubase等）内部に通信スレッドを一切残さないため、DAW終了時に固まる心配はありません。",
                                                     "Checks GitHub Releases once at startup via an isolated detached OS process (zero DLL threads or handles, never blocks Cubase/DAW shutdown)."));
                updCheckBtn.setClickingTogglesState (true);
                updCheckBtn.setToggleState (ow.isAutoUpdateCheckOn(), juce::dontSendNotification);
                updCheckBtn.onClick = [this]
                {
                    ow.setAutoUpdateCheckOn (updCheckBtn.getToggleState());
                    refresh();
                };
                addAndMakeVisible (updCheckBtn);

                updNowBtn.setButtonText (language->T ("今すぐ確認", "Check Now"));
                updNowBtn.setTooltip (language->T ("今すぐ最新アップデートがあるか確認します（新バージョン公開中の場合はダウンロードページを開きます）。",
                                                   "Check for the latest release right now (or open the download page if an update was already found)."));
                updNowBtn.onClick = [this]
                {
                    if (ow.getLatestUpdateTag().isNotEmpty())
                    {
                        juce::URL ("https://github.com/gzzio1989/VocalGzzio/releases/latest").launchInDefaultBrowser();
                        return;
                    }
                    ow.triggerUpdateCheck (true);
                    refresh();
                };
                addAndMakeVisible (updNowBtn);

                // ---- v2.12.0 テーマ9枚（ヘッダのチップから引っ越し）----
                labTheme.setText (language->hue_label(), juce::dontSendNotification);
                labTheme.getProperties().set ("fontH", 17.0);
                labTheme.getProperties().set ("bold", true);
                addAndMakeVisible (labTheme);
                for (int i = 0; i < kThemeCount; ++i)
                {
                    auto* b = themeBtns.add (new juce::TextButton());
                    b->setClickingTogglesState (true);   // ランプが付く＝ON/OFFが形で分かる
                    b->setRadioGroupId (7801);
                    b->onClick = [this, i] { ow.chooseTheme (i); refresh(); };
                    addAndMakeVisible (b);
                }

                // ---- ◆ クチュール・コスメ 5色ワンタッチ切替パレット ----
                labCouture.setText (language->T ("◆ ライバー・コスメ配色 (ワンタッチ切替)", "◆ Couture Cosmetics Colorways (1-Click)"),
                                    juce::dontSendNotification);
                labCouture.getProperties().set ("fontH", 15.5);
                labCouture.getProperties().set ("bold", true);
                addAndMakeVisible (labCouture);
                static const char* const kCoutureJa[5] = { "01 ロゼ", "02 氷紫", "03 黒薔薇", "04 ミント", "05 白桃" };
                static const char* const kCoutureEn[5] = { "01 Rose", "02 Lilac", "03 Noir", "04 Mint", "05 Peach" };
                for (int c = 0; c < 5; ++c)
                {
                    const int modeId = Palette::themeOfCouture (c);
                    auto* cb = coutureBtns.add (new juce::TextButton (language->T (kCoutureJa[c], kCoutureEn[c])));
                    cb->setClickingTogglesState (true);
                    cb->setRadioGroupId (7802);
                    cb->onClick = [this, modeId] { ow.setThemeMode (modeId); refresh(); };
                    addAndMakeVisible (cb);
                }

                // ---- ◆ 星空・海・朝焼け・晩秋コレクション 5色ワンタッチ切替パレット ----
                labOcean.setText (language->T ("◆ 星空・海・朝焼け・晩秋コレクション (ワンタッチ切替)", "◆ Galaxy, Sea, Dawn & Autumn Collection (1-Click)"),
                                  juce::dontSendNotification);
                labOcean.getProperties().set ("fontH", 15.5);
                labOcean.getProperties().set ("bold", true);
                addAndMakeVisible (labOcean);
                static const char* const kOceanJa[5] = { "01 銀河", "02 碧海", "03 朝焼", "04 晩秋", "05 蒼劇" };
                static const char* const kOceanEn[5] = { "01 Galaxy", "02 Aqua", "03 Dawn", "04 Autumn", "05 Opera" };
                for (int c = 0; c < 5; ++c)
                {
                    const int modeId = Palette::themeOfOceanStar (c);
                    auto* ob = oceanBtns.add (new juce::TextButton (language->T (kOceanJa[c], kOceanEn[c])));
                    ob->setClickingTogglesState (true);
                    ob->setRadioGroupId (7803);
                    ob->onClick = [this, modeId] { ow.setThemeMode (modeId); refresh(); };
                    addAndMakeVisible (ob);
                }

                // ---- ✦ 画面の見やすさ・老眼・色弱配慮スタイル (ワンタッチ切替) ----
                labStyle.setText (language->T ("✦ 見やすさ配慮 (老眼特大文字・かんたん・色弱CUD)", "✦ Accessibility (Large Text, Easy & Color-Blind CUD)"),
                                  juce::dontSendNotification);
                labStyle.getProperties().set ("fontH", 15.5);
                labStyle.getProperties().set ("bold", true);
                addAndMakeVisible (labStyle);
                static const char* const kStyleJa[4] = { "標準デザイン", "◉老眼・大字",    "★かんたん3段",    "●色弱配慮" };
                static const char* const kStyleEn[4] = { "Standard",     "◉ Large Text",   "★ 3-Step Guide", "● CUD Color" };
                for (int a = 0; a < 4; ++a)
                {
                    auto* sb = styleBtns.add (new juce::TextButton (language->T (kStyleJa[a], kStyleEn[a])));
                    sb->setClickingTogglesState (true);
                    sb->setRadioGroupId (7804);
                    sb->onClick = [this, a] { ow.setAccessMode (a); refresh(); };
                    addAndMakeVisible (sb);
                }

                legacyVerBtn.setTooltip (language->T ("初代v1.0.0から最新v5.9.0までの全23世代（v5.0.0〜v5.8.0を含む）をいつでも呼び出せます（必要な時だけ遅延読み込み＆旧世代選択時は後発DSPを自動スリープする省負荷設計）。",
                                                      "Select and recall any of the 23 generations from v1.0.0 to v5.9.0 including v5.0.0-v5.8.0 (on-demand lazy loading & zero-CPU sleep gating for post-era DSP)."));
                legacyVerBtn.onClick = [this]
                {
                    const auto anchor = ow.localAreaToGlobal (ow.sizePopBtn.getBounds());
                    if (auto* cb = findParentComponentOfClass<juce::CallOutBox>())
                        cb->dismiss();
                    juce::Component::SafePointer<VocalGzzioContent> safeOw (&ow);
                    juce::MessageManager::callAsync ([safeOw, anchor]
                    {
                        if (safeOw != nullptr)
                            safeOw->openLegacyVersionPopup (anchor);
                    });
                };
                addAndMakeVisible (legacyVerBtn);

                manualBtn.setButtonText (language->T ("📖 取扱説明書・OBS/DAW配線ガイドを開く", "📖 Open User Manual & Routing Guide"));
                manualBtn.setTooltip (language->T ("オフラインで読める同梱の取扱説明書（OBS・Discord・VRChat配線や対応インターフェース一覧）をブラウザで開きます。",
                                                   "Opens the bundled offline User Manual & Audio Interface / OBS Routing Guide in your browser."));
                manualBtn.onClick = [this]
                {
                    if (auto* cb = findParentComponentOfClass<juce::CallOutBox>())
                        cb->dismiss();
                    openVocalGzzioUserManual();
                };
                addAndMakeVisible (manualBtn);

                refresh();
                setSize (420, 712);   // テーマ9種＋コスメ5色＋星空・海5色＋見やすさスタイル4種＋ノブ装飾ON/OFF＋更新確認＋歴代バージョン＋取扱説明書ボタンが収まる高さ
            }

            void detachBeforeEditorDestroyed() noexcept override
            {
                detached = true;
                bigFont.onValueChange = nullptr;
                bigZoom.onValueChange = nullptr;
                bigFont.valueFromTextFunction = nullptr;
                bigZoom.valueFromTextFunction = nullptr;
                showAllBtn.onClick   = nullptr;
                liteBtn.onClick      = nullptr;
                knobArtBtn.onClick   = nullptr;
                updCheckBtn.onClick  = nullptr;
                updNowBtn.onClick    = nullptr;
                legacyVerBtn.onClick = nullptr;
                manualBtn.onClick    = nullptr;
                for (auto* b : themeBtns)   b->onClick = nullptr;
                for (auto* b : coutureBtns) b->onClick = nullptr;
                for (auto* b : oceanBtns)   b->onClick = nullptr;
                for (auto* b : styleBtns)   b->onClick = nullptr;
            }

            // テーマを変えると Palette が丸ごと入れ替わるので、色も名前も貼り直す。
            // (ゆるふわの席は押すたび ひる<->よる で名前が変わる)
            void refresh()
            {
                if (detached || safeOw == nullptr)
                    return;
                const auto themeOnCol = ow.isKnobInnerArtOn() ? Palette::yellow : Palette::blue;
                for (int i = 0; i < themeBtns.size(); ++i)
                {
                    auto* b = themeBtns[i];
                    b->setButtonText (ow.themeArmName (i));
                    b->setToggleState (ow.themeArmSelected (i), juce::dontSendNotification);
                    b->setColour (juce::TextButton::buttonColourId,   Palette::panel2);
                    b->setColour (juce::TextButton::buttonOnColourId, themeOnCol);
                    b->setColour (juce::TextButton::textColourOffId,  Palette::ink);
                    b->setColour (juce::TextButton::textColourOnId,   Palette::readableOn (themeOnCol));
                }
                static const char* const kCoutureJa[5] = { "01 ロゼ", "02 氷紫", "03 黒薔薇", "04 ミント", "05 白桃" };
                static const char* const kCoutureEn[5] = { "01 Rose", "02 Lilac", "03 Noir", "04 Mint", "05 Peach" };
                static const juce::uint32 kCoutureAccent[5] = {
                    0xffc83264, 0xff6644c8, 0xffc83268, 0xff157d6a, 0xffc24d18
                };
                for (int c = 0; c < coutureBtns.size(); ++c)
                {
                    auto* cb = coutureBtns[c];
                    const int modeId = Palette::themeOfCouture (c);
                    const juce::Colour swCol (kCoutureAccent[c]);
                    cb->setButtonText (language->T (kCoutureJa[c], kCoutureEn[c]));
                    cb->setToggleState (ow.getThemeMode() == modeId, juce::dontSendNotification);
                    cb->setColour (juce::TextButton::buttonColourId,   Palette::panel2);
                    cb->setColour (juce::TextButton::buttonOnColourId, swCol);
                    cb->setColour (juce::TextButton::textColourOffId,  Palette::ink);
                    cb->setColour (juce::TextButton::textColourOnId,   Palette::readableOn (swCol));
                }
                labCouture.setText (language->T ("◆ ライバー・コスメ配色 (ワンタッチ切替)", "◆ Couture Cosmetics Colorways (1-Click)"),
                                    juce::dontSendNotification);
                labCouture.setColour (juce::Label::textColourId, Palette::ink);

                static const char* const kOceanJa[5] = { "01 銀河", "02 碧海", "03 朝焼", "04 晩秋", "05 蒼劇" };
                static const char* const kOceanEn[5] = { "01 Galaxy", "02 Aqua", "03 Dawn", "04 Autumn", "05 Opera" };
                static const juce::uint32 kOceanAccent[5] = {
                    0xff7246c0, 0xff0d7a6c, 0xffb85210, 0xffbe3430, 0xff1f5ec4
                };
                for (int c = 0; c < oceanBtns.size(); ++c)
                {
                    auto* ob = oceanBtns[c];
                    const int modeId = Palette::themeOfOceanStar (c);
                    const juce::Colour swCol (kOceanAccent[c]);
                    ob->setButtonText (language->T (kOceanJa[c], kOceanEn[c]));
                    ob->setToggleState (ow.getThemeMode() == modeId, juce::dontSendNotification);
                    ob->setColour (juce::TextButton::buttonColourId,   Palette::panel2);
                    ob->setColour (juce::TextButton::buttonOnColourId, swCol);
                    ob->setColour (juce::TextButton::textColourOffId,  Palette::ink);
                    ob->setColour (juce::TextButton::textColourOnId,   Palette::readableOn (swCol));
                }
                labOcean.setText (language->T ("◆ 星空・海・朝焼け・晩秋コレクション (ワンタッチ切替)", "◆ Galaxy, Sea, Dawn & Autumn Collection (1-Click)"),
                                  juce::dontSendNotification);
                labOcean.setColour (juce::Label::textColourId, Palette::ink);

                const bool lightTheme = Palette::panel.getPerceivedBrightness() > 0.55f;
                static const char* const kStyleJa[4] = { "標準デザイン", "◉老眼・大字",    "★かんたん3段",    "●色弱配慮" };
                static const char* const kStyleEn[4] = { "Standard",     "◉ Large Text",   "★ 3-Step Guide", "● CUD Color" };
                const juce::Colour styleCols[4] = { lightTheme ? Palette::green : Palette::blue, Palette::yellow, Palette::blue, Palette::green };
                for (int a = 0; a < styleBtns.size(); ++a)
                {
                    auto* sb = styleBtns[a];
                    sb->setButtonText (language->T (kStyleJa[a], kStyleEn[a]));
                    sb->setToggleState (ow.getAccessMode() == a, juce::dontSendNotification);
                    sb->setColour (juce::TextButton::buttonColourId,   Palette::panel2);
                    sb->setColour (juce::TextButton::buttonOnColourId, styleCols[a]);
                    sb->setColour (juce::TextButton::textColourOffId,  Palette::ink);
                    sb->setColour (juce::TextButton::textColourOnId,   Palette::readableOn (styleCols[a]));
                }
                labStyle.setText (language->T ("✦ 見やすさ配慮 (老眼特大文字・かんたん・色弱CUD)", "✦ Accessibility (Large Text, Easy & Color-Blind CUD)"),
                                  juce::dontSendNotification);
                labStyle.setColour (juce::Label::textColourId, Palette::ink);

                for (auto* tb : { &showAllBtn, &liteBtn, &knobArtBtn, &updCheckBtn })
                {
                    tb->setColour (juce::TextButton::buttonColourId,   Palette::panel2);
                    tb->setColour (juce::TextButton::buttonOnColourId, Palette::green);
                    tb->setColour (juce::TextButton::textColourOffId,  Palette::ink);
                    tb->setColour (juce::TextButton::textColourOnId,   Palette::readableOn (Palette::green));
                }
                liteBtn.setToggleState (ow.isLiteMode(), juce::dontSendNotification);
                knobArtBtn.setButtonText (language->T ("装飾アート表示 (背景ボケ・宝石・歯車・ゆるふわ)", "Decorative Art (Bokeh, Gems, Gears & Kawaii)"));
                knobArtBtn.setToggleState (ow.isKnobInnerArtOn(), juce::dontSendNotification);
                updCheckBtn.setButtonText (language->T ("起動時に更新を確認", "Check Updates at Startup"));
                updCheckBtn.setToggleState (ow.isAutoUpdateCheckOn(), juce::dontSendNotification);
                {
                    const auto& foundTag = ow.getLatestUpdateTag();
                    updNowBtn.setButtonText (foundTag.isNotEmpty()
                        ? (juce::String::fromUTF8 ("NEW ") + foundTag + language->T (" を入手", " Get"))
                        : language->T ("今すぐ確認", "Check Now"));
                    updNowBtn.setColour (juce::TextButton::buttonColourId,
                                         foundTag.isNotEmpty()
                                             ? (lightTheme ? Palette::panel2.interpolatedWith (Palette::yellow, 0.32f) : Palette::yellow.withAlpha (0.28f))
                                             : Palette::panel2);
                    updNowBtn.setColour (juce::TextButton::textColourOffId, Palette::ink);
                }
                {
                    const int legId = ow.processor.getLegacyVersionId();
                    const auto& vSpec = VocalGzzioContent::getLegacyVersionSpec (legId);
                    legacyVerBtn.setButtonText (legId > 0
                        ? language->T ("▶ 歴代バージョン切替 (現在: ", "▶ Legacy Version (Active: ") + vSpec.verTag + ")"
                        : language->T ("▶ 歴代バージョン呼び出し (全30世代: v1.0〜v6.6)", "▶ Recall Legacy Versions (All 30: v1.0-v6.6)"));
                    legacyVerBtn.setColour (juce::TextButton::buttonColourId,
                                            legId > 0
                                                ? (lightTheme ? Palette::panel2.interpolatedWith (Palette::yellow, 0.30f) : Palette::yellow.withAlpha (0.25f))
                                                : Palette::panel2);
                    legacyVerBtn.setColour (juce::TextButton::textColourOffId, Palette::ink);
                }
                manualBtn.setButtonText (language->T ("▶ 取扱説明書・OBS/DAW配線ガイドを開く", "▶ Open User Manual & Routing Guide"));
                manualBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2);
                manualBtn.setColour (juce::TextButton::textColourOffId, Palette::ink);
                for (auto* s : { &bigFont, &bigZoom })
                {
                    s->setColour (juce::Slider::textBoxTextColourId, Palette::ink);
                    s->setColour (juce::Slider::textBoxOutlineColourId, Palette::panelLn);
                    s->setColour (juce::Slider::textBoxBackgroundColourId,
                                  Palette::track.withAlpha (0.35f));
                }
                if (auto* p = getParentComponent()) p->repaint();   // 吹き出しの枠ごと
                repaint();
            }

            void paint (juce::Graphics& g) override
            {   // テーマの紙色で塗る(既定のCallOutBoxは黒っぽく、明るいテーマで浮く)
                g.fillAll (Palette::panel);
                g.setColour (Palette::panelLn.withAlpha (0.6f));
                g.drawLine (10.0f, 118.0f, 410.0f, 118.0f, 1.0f);
                g.drawLine (10.0f, 290.0f, 410.0f, 290.0f, 1.0f);
                g.drawLine (10.0f, 360.0f, 410.0f, 360.0f, 1.0f);
                g.drawLine (10.0f, 430.0f, 410.0f, 430.0f, 1.0f);
            }
            void resized() override
            {
                labFont.setBounds (10,  12, 88, 34);
                bigFont.setBounds (104, 12, 284, 34);
                labZoom.setBounds (10,  64, 88, 34);
                bigZoom.setBounds (104, 64, 284, 34);
                labTheme.setBounds (10, 126, 400, 24);
                // 9テーマを3列×3段で整然と並べる（各130×38px、隙間5px）
                for (int i = 0; i < themeBtns.size(); ++i)
                {
                    const int col = i % 3;
                    const int row = i / 3;
                    themeBtns[i]->setBounds (10 + col * 135, 154 + row * 44, 130, 38);
                }
                labCouture.setBounds (10, 296, 400, 22);
                for (int c = 0; c < coutureBtns.size(); ++c)
                    coutureBtns[c]->setBounds (10 + c * 81, 320, 76, 34);
                labOcean.setBounds (10, 366, 400, 22);
                for (int c = 0; c < oceanBtns.size(); ++c)
                    oceanBtns[c]->setBounds (10 + c * 81, 390, 76, 34);
                labStyle.setBounds (10, 436, 400, 22);
                for (int a = 0; a < styleBtns.size(); ++a)
                    styleBtns[a]->setBounds (10 + a * 101, 460, 97, 34);
                showAllBtn  .setBounds (10,  502, 196, 34);
                liteBtn     .setBounds (214, 502, 196, 34);
                knobArtBtn  .setBounds (10,  541, 400, 34);
                updCheckBtn .setBounds (10,  580, 268, 34);
                updNowBtn   .setBounds (284, 580, 126, 34);
                legacyVerBtn.setBounds (10,  620, 400, 38);
                manualBtn   .setBounds (10,  664, 400, 38);
            }
        private:
            VocalGzzioContent& ow;
            juce::Component::SafePointer<VocalGzzioContent> safeOw;
            bool detached { false };
            juce::Slider bigFont, bigZoom;
            juce::Label  labFont, labZoom, labTheme, labCouture, labOcean, labStyle;
            juce::OwnedArray<juce::TextButton> themeBtns, coutureBtns, oceanBtns, styleBtns;
            juce::TextButton showAllBtn, liteBtn, knobArtBtn, updCheckBtn, updNowBtn, legacyVerBtn, manualBtn;
        };
        auto panel = std::make_unique<SizePanel> (*this, fontSlider, zoomSlider);
        // 親に this を渡す → GzzioLnF とテーマ色を継承し、エディタ閉鎖時に同期デタッチされる
        launchManagedCallOut (std::move (panel), sizePopBtn.getBounds());
    };
    addAndMakeVisible (sizePopBtn);

    // ---- v3.0「効果のオンオフ」----
    //  いちばん最初の指摘「各エフェクトのオンオフを選べるようにしてほしい。
    //  De-noiseだけ使いたいのに他がかかる」への、画面側の答え。
    //  ★本番の画面（左＝音のとおり道のカード）は v3.0-c で作る。ここは
    //   「作った機能に、いま手が届く」ための仮の入口。吹き出しにしたのは、
    //   ヘッダに8個ぶんの場所が無く、無理に押し込むと**また文字が切れる**から。
    modPopBtn.setButtonText (language->mods_label());
    modPopBtn.setTooltip (language->mods_tip());
    styleButton (modPopBtn);
    modPopBtn.onClick = [this]
    {
        // v3.0-c「音のとおり道」のカード。設計書の左1/4に置く物の**中身**を先に作る。
        //  カード = 番号 / 名前 / ひとこと / ON-OFF。上から下へ＝音の流れ。
        //  置き場所（左の1列）は次の回。中身と置き場所を同時に動かすと、
        //  どちらが原因で崩れたのか分からなくなるので、順番に出す。
        class ModPanel : public juce::Component,
                         public EditorPopupLifecycleHook
        {
            std::shared_ptr<tip::Language> language;
        public:
            ModPanel (VocalGzzioProcessor& pr, std::shared_ptr<tip::Language> value)
                : language (std::move (value)), proc (pr)
            {
                lab.setText (language->mods_path(), juce::dontSendNotification);
                lab.getProperties().set ("fontH", 18.0);
                lab.getProperties().set ("bold", true);
                addAndMakeVisible (lab);

                for (int m = 0; m < gz::ModuleChain::Count; ++m)
                {
                    auto* b = btns.add (new juce::TextButton());
                    b->setClickingTogglesState (true);
                    b->setColour (juce::TextButton::buttonOnColourId, Palette::green);
                    b->setColour (juce::TextButton::textColourOnId,  Palette::bgTop);
                    b->setColour (juce::TextButton::textColourOffId, Palette::ink);
                    b->setColour (juce::TextButton::buttonColourId,  Palette::panel2);
                    atts.add (new juce::AudioProcessorValueTreeState::ButtonAttachment
                                  (proc.apvts, gz::ModuleChain::paramId (m), *b));
                    // ★カードの地・番号・文字は**親**が描いている。スイッチは自分の
                    //  四角だけを描き直すので、これが無いとカードの片側だけ古いまま
                    //  残る（実際、番号が半分だけ緑に残った）。押されたら全部描き直す。
                    b->onClick = [this] { repaint(); };
                    addAndMakeVisible (b);
                }
                auto setAll = [this] (bool on)
                {
                    if (detached) return;
                    for (int m = 0; m < gz::ModuleChain::Count; ++m)
                        if (auto* prm = proc.apvts.getParameter (gz::ModuleChain::paramId (m)))
                        {
                            prm->beginChangeGesture();
                            prm->setValueNotifyingHost (on ? 1.0f : 0.0f);
                            prm->endChangeGesture();
                        }
                };
                allOn.setButtonText (language->mods_all_on());
                allOff.setButtonText (language->mods_all_off());
                allOn.onClick  = [this, setAll] { setAll (true);  repaint(); };
                allOff.onClick = [this, setAll] { setAll (false); repaint(); };
                for (auto* b : { &allOn, &allOff })
                {
                    b->setColour (juce::TextButton::buttonColourId, Palette::panel2);
                    b->setColour (juce::TextButton::textColourOffId, Palette::ink);
                    addAndMakeVisible (b);
                }
                setSize (kW, 44 + gz::ModuleChain::Count * kCardH + 54);
            }

            void detachBeforeEditorDestroyed() noexcept override
            {
                detached = true;
                atts.clear();
                allOn.onClick  = nullptr;
                allOff.onClick = nullptr;
                for (auto* b : btns)
                    b->onClick = nullptr;
            }

            void paint (juce::Graphics& g) override
            {
                g.fillAll (Palette::panel);
                for (int m = 0; m < gz::ModuleChain::Count; ++m)
                {
                    const juce::Rectangle<int> card (10, 40 + m * kCardH, kW - 20, kCardH - 6);
                    const bool on = btns[m]->getToggleState();

                    g.setColour (on ? Palette::panel2 : Palette::panel2.withAlpha (0.45f));
                    g.fillRoundedRectangle (card.toFloat(), 10.0f);
                    g.setColour (Palette::panelLn.withAlpha (on ? 0.9f : 0.4f));
                    g.drawRoundedRectangle (card.toFloat().reduced (0.5f), 10.0f, 1.0f);

                    // 番号。上から下へ＝音の流れであることを、数字で明示する。
                    g.setColour (on ? Palette::accentOn (Palette::green, Palette::panel2)
                                    : Palette::inkSoft.withAlpha (0.5f));
                    g.setFont (GzzioLnF::uiFont (17.0f, true));
                    g.drawText (juce::String (m + 1), card.withWidth (30).translated (8, 0),
                                juce::Justification::centred);

                    // 名前（大）とひとこと（小）。OFF は薄くして、切れているのを見せる。
                    g.setColour (Palette::ink.withAlpha (on ? 1.0f : 0.45f));
                    g.setFont (GzzioLnF::uiFont (17.0f, true));
                    g.drawText (juce::String::fromUTF8 (language->english ? gz::ModuleChain::enName (m)
                                                                     : gz::ModuleChain::jpName (m)),
                                card.withTrimmedLeft (38).withTrimmedRight (86).withHeight (24)
                                    .translated (0, 5), juce::Justification::centredLeft);
                    g.setColour (Palette::inkSoft.withAlpha (on ? 0.95f : 0.4f));
                    g.setFont (GzzioLnF::uiFont (14.0f, false));
                    g.drawText (juce::String::fromUTF8 (language->english ? gz::ModuleChain::enNote (m)
                                                                     : gz::ModuleChain::jpNote (m)),
                                card.withTrimmedLeft (38).withTrimmedRight (86)
                                    .withHeight (20).translated (0, 28),
                                juce::Justification::centredLeft);
                }
            }

            void resized() override
            {
                lab.setBounds (12, 8, kW - 24, 28);
                for (int m = 0; m < btns.size(); ++m)
                    btns[m]->setBounds (kW - 10 - 78, 40 + m * kCardH + 12, 70, kCardH - 30);
                const int y = 40 + gz::ModuleChain::Count * kCardH + 6;
                allOn .setBounds (10, y, (kW - 28) / 2, 36);
                allOff.setBounds (kW - 10 - (kW - 28) / 2, y, (kW - 28) / 2, 36);
            }
        private:
            enum { kW = 340, kCardH = 58 };   // ローカルクラスは static メンバを持てない
            VocalGzzioProcessor& proc;
            bool detached { false };
            juce::Label lab;
            juce::OwnedArray<juce::TextButton> btns;
            juce::OwnedArray<juce::AudioProcessorValueTreeState::ButtonAttachment> atts;
            juce::TextButton allOn, allOff;
        };
        launchManagedCallOut (std::make_unique<ModPanel> (processor, language),
                              modPopBtn.getBounds());
    };
    addChildComponent (modPopBtn);        // v3.0-c: かんたんモードのときだけ出す

    tuningPopBtn.setComponentID ("openTuner");
    tuningPopBtn.setTooltip (language->T ("大きな音程表示を開きます。ギターの弦を一本ずつ合わせるときにも使えます。", "Opens the large pitch display. Use guitar tuning to tune one string at a time."));
    tuningPopBtn.onClick = [this]
    {
        auto largeTuner = std::make_unique<VocalTuner> (processor, language);
        largeTuner->setRangeToolsVisible (true);
        largeTuner->setSize (900, 340);
        launchManagedCallOut (std::move (largeTuner), tuningPopBtn.getBounds());
    };
    styleButton (tuningPopBtn);

    // v3.1 §4 使いかたで中身が消える箱の言い訳（ふだんは隠れている）
    focusEmpty.setComponentID ("focusEmptyNote");
    focusEmpty.setInterceptsMouseClicks (false, false);
    addChildComponent (focusEmpty);

    // v3.0-c 左の常設列。縦に入り切らないときだけ縦スクロールが出る
    //  （文字を150%にすると8枚では収まらなくなる。縮めるより送る）。
    // v3.1 §4「1つずつ」の配線。
    pathRail.onFocusToggled = [this] (bool on)
    {
        focusMode = on;
        if (onUiStateChange) onUiStateChange ("ui_focus", on ? 1 : 0);
        pathRail.setSelected (on ? focusModule : -1);
        applyKnobVisibility();
        resized();
        repaint();
    };
    pathRail.onHoverChanged = [this] (int mod)
    {
        if (hoveredRailModule != mod)
        {
            hoveredRailModule = mod;
            repaint();
        }
    };
    pathRail.onSelect = [this] (int mod)
    {
        if (focusMode)
        {
            applyFocusSelection (mod);
            return;
        }
        hoveredRailModule = mod;
        pathRail.setSelected (mod);
        // 3列通常画面でも、別タブ(EQ / エフェクト)にあるモジュールを押したら自動で該当タブを開いて迷子をゼロにする
        if (mod == gz::ModuleChain::Totonoe && currentTab != 0)
        {
            currentTab = 0;
            updateTabVisibility();
        }
        else if ((mod == gz::ModuleChain::Henshin || mod == gz::ModuleChain::Chara) && currentTab != 1)
        {
            currentTab = 1;
            updateTabVisibility();
        }
        autoSetupMsg = getRailHoverBannerForTest();
        resized();
        repaint();
    };
    // その1枚だけ くらべる。離し忘れ・画面を閉じたときは必ず -1 に戻す。
    addAndMakeVisible (focusCompare);
    focusCompare.onDown = [this]
    { processor.compareOne.store (focusModule, std::memory_order_relaxed); repaint(); };
    focusCompare.onUp   = [this]
    { processor.compareOne.store (-1, std::memory_order_relaxed); repaint(); };
    focusCompare.setButtonText (language->compare_label());
    focusCompare.setTooltip (language->compare_tip());

    railView.setViewedComponent (&pathRail, false);
    railView.setScrollBarsShown (true, false);
    railView.setScrollBarThickness (10);
    addAndMakeVisible (railView);

    addAndMakeVisible (tuner);
    addAndMakeVisible (eqGraph);
    initialiseOverview();

    // update notice: hidden until the out-of-process startup check finds a newer release
    updateNotice.setFont (GzzioLnF::uiFont (14.0f, true), false, juce::Justification::centredRight);
    updateNotice.setColour (juce::HyperlinkButton::textColourId, Palette::yellow);
    updateNotice.setTooltip (language->T ("最新バージョンのダウンロードページ（GitHub Releases）を開きます。",
                                          "Opens the latest release download page (GitHub Releases)."));
    addChildComponent (updateNotice);

    knobInnerArtOn = (bool) processor.getUiStateProperty ("ui_decor_art_v580", false);
    GzzioLnF::setKnobInnerArt (knobInnerArtOn);

    refreshPresetDisplays();

    // (v2.1.0: A/Bスロットの初期化はプロセッサ側。空スロットへの切替は音を変えない)
    updateABButtons();

    updateSeqModeVisibility();
    // v3.1 開いた時点でも「使いかた」のふるいを掛ける（保存状態から復元した直後）。
    //  updateTabVisibility() だけだと、ことば・艶・ひびきなど主ツマミ側が出たままになる。
    applyKnobVisibility();
    dlySyncBox.onChange();   // sync the TIME knob enabled state
    applySessionLock();      // v2.9.0: 保存状態がセッションONなら開いた時点で灰色に
    // 既定サイズの正本は VocalGzzioEditor::baseW / baseH（そこだけを直す）。
    //  ここで別の数字を書くと、エディタ側の content.setSize(baseW,baseH) に
    //  上書きされて**効かない**。実際 1360×858 のまま組まれていた。
    setSize (VocalGzzioEditor::baseW, VocalGzzioEditor::baseH);
}

VocalGzzioContent::~VocalGzzioContent()
{
    stopTimer();
    processor.compareOne.store (-1, std::memory_order_relaxed);
    processor.compareBypass.store (false, std::memory_order_relaxed);
    chooser.reset();
    tuner.detachBeforeEditorDestroyed();
    closeAllManagedCallOuts();
}

juce::Rectangle<int> VocalGzzioContent::toLocalCallOutAnchor (juce::Rectangle<int> screenOrLocalBounds,
                                                              juce::Rectangle<int> fallbackLocal) const noexcept
{
    const juce::Rectangle<int> local = (getPeer() != nullptr)
        ? getLocalArea (nullptr, screenOrLocalBounds)
        : screenOrLocalBounds;
    if (! local.isEmpty() && getLocalBounds().intersects (local))
        return local;
    if (! fallbackLocal.isEmpty() && getLocalBounds().intersects (fallbackLocal))
        return fallbackLocal;
    return { juce::jmax (8, getWidth() / 2 - 4), 48, 8, 4 };
}

juce::CallOutBox& VocalGzzioContent::launchManagedCallOut (std::unique_ptr<juce::Component> panel,
                                                           juce::Rectangle<int> localAnchor)
{
    activeCallOutBoxes.erase (
        std::remove_if (activeCallOutBoxes.begin(), activeCallOutBoxes.end(),
                        [] (const auto& sp) { return sp == nullptr; }),
        activeCallOutBoxes.end());
    const juce::Rectangle<int> safeAnchor = (! localAnchor.isEmpty() && getLocalBounds().intersects (localAnchor))
        ? localAnchor
        : juce::Rectangle<int> (juce::jmax (8, getWidth() / 2 - 4), 48, 8, 4);
    auto& box = juce::CallOutBox::launchAsynchronously (std::move (panel), safeAnchor, this);
    activeCallOutBoxes.emplace_back (&box);
    return box;
}

void VocalGzzioContent::closeAllManagedCallOuts() noexcept
{
    std::vector<juce::CallOutBox*> boxes;
    auto addUnique = [&boxes] (juce::CallOutBox* b)
    {
        if (b != nullptr && std::find (boxes.begin(), boxes.end(), b) == boxes.end())
            boxes.push_back (b);
    };
    for (auto& sp : activeCallOutBoxes)
        addUnique (sp.getComponent());
    for (int i = getNumChildComponents(); --i >= 0;)
        addUnique (dynamic_cast<juce::CallOutBox*> (getChildComponent (i)));
    activeCallOutBoxes.clear();

    for (auto* box : boxes)
    {
        for (int ci = 0; ci < box->getNumChildComponents(); ++ci)
            if (auto* hook = dynamic_cast<EditorPopupLifecycleHook*> (box->getChildComponent (ci)))
                hook->detachBeforeEditorDestroyed();
        box->setVisible (false);
        box->dismiss();
        if (box->getParentComponent() == this)
            removeChildComponent (box);
    }
}


//==============================================================================
// Update check: one background HTTPS GET to the GitHub Releases API when the
// editor opens. Silent on any failure (offline, timeout, parse error).
//==============================================================================
static bool gzzioIsNewerVersion (const juce::String& latestTag, const juce::String& currentVer)
{
    auto clean = [] (juce::String s) { return s.trim().trimCharactersAtStart ("vV"); };
    const auto a = juce::StringArray::fromTokens (clean (latestTag), ".", "");
    const auto b = juce::StringArray::fromTokens (clean (currentVer), ".", "");
    for (int i = 0; i < 3; ++i)
    {
        const int ai = a[i].getIntValue();
        const int bi = b[i].getIntValue();
        if (ai != bi) return ai > bi;
    }
    return false;
}

juce::String VocalGzzioContent::extractNewerReleaseTag (const juce::String& jsonBody, const juce::String& currentVer)
{
    if (jsonBody.isEmpty())
        return {};
    const juce::var parsed = juce::JSON::parse (jsonBody);
    if (! parsed.isObject())
        return {};
    if ((bool) parsed.getProperty ("draft", false) || (bool) parsed.getProperty ("prerelease", false))
        return {};
    const juce::String tag = parsed.getProperty ("tag_name", juce::String()).toString().trim();
    if (tag.isEmpty() || ! gzzioIsNewerVersion (tag, currentVer))
        return {};
    return tag.startsWithIgnoreCase ("v") ? ("v" + tag.substring (1)) : ("v" + tag);
}

void VocalGzzioContent::setKnobInnerArtOn (bool on)
{
    knobInnerArtOn = on;
    GzzioLnF::setKnobInnerArt (on);
    processor.setUiStateProperty ("ui_decor_art_v580", on);
    if (onUiStateChange)
        onUiStateChange ("ui_decor_art_v580", on ? 1 : 0);
    applyThemeToKnobs();
    refreshOverviewText();
    overviewBackdropKey.w = 0;
    repaint();
}

void VocalGzzioContent::setAutoUpdateCheckOn (bool on)
{
    autoUpdateCheckOn = on;
    processor.setUiStateProperty ("ui_update_check", on);
    if (onUiStateChange)
        onUiStateChange ("ui_update_check", on ? 1 : 0);
}

void VocalGzzioContent::startUpdateCheck()
{
    triggerUpdateCheck (false);
}

void VocalGzzioContent::triggerUpdateCheck (bool manualForce)
{
    // v5.5.0 DAW終了ハング完全回避・起動時1回アップデート確認:
    //   旧版(v2.2以前)ではプラグインDLL内部で juce::Thread / WinInet 通信を行っていたため、
    //   通信中(最大数秒)に Cubase 等を閉じると FreeLibrary がスレッド終了待ちで固まる問題があった。
    //   そこで DLL 内スレッド・DLL 内ソケットを一切使わず、OS標準の curl.exe を完全分離プロセス
    //   (DETACHED_PROCESS | CREATE_NO_WINDOW, bInheritHandles = FALSE) として起動し、
    //   起動直後にプロセス/スレッドハンドルを即 CloseHandle する設計へ刷新。
    //   DAW を 0.1 秒後に閉じても VocalGzzio DLL 側の待機スレッド・保持ハンドルは 0 個のため
    //   VST3 / Standalone ともに Cubase 等の終了を 1 ミリ秒も妨げない。
    static std::atomic<bool> s_startupCheckedThisProcess { false };
    static juce::CriticalSection s_cachedTagLock;
    static juce::String s_cachedProcessTag;

    if (! manualForce)
    {
        if (gz::isTestDataIsolated() || ! autoUpdateCheckOn)
            return;

        {
            const juce::ScopedLock sl (s_cachedTagLock);
            if (s_cachedProcessTag.isNotEmpty())
            {
                showUpdateNotice (s_cachedProcessTag);
                return;
            }
        }
        if (s_startupCheckedThisProcess.exchange (true))
            return;
    }
    else
    {
        overviewHint = language->T ("🔄 GitHubで最新アップデートを確認しています…（DAW終了を妨げないプロセス分離方式）",
                                    "🔄 Checking GitHub Releases via isolated detached process (never blocks DAW exit)...");
        infoText = overviewHint;
        repaint();
    }

   #if JUCE_WINDOWS
    const juce::File dir = gz::dataDirectory();
    dir.createDirectory();
    const juce::File outJson = dir.getChildFile ("update_latest.json");
    outJson.deleteFile();

    wchar_t sysDir[520] = {};
    const unsigned int sysLen = gz_win_upd::GetSystemDirectoryW (sysDir, 512);
    const juce::File curlExe = (sysLen > 0 && sysLen < 512)
        ? juce::File (juce::String (sysDir, (size_t) sysLen)).getChildFile ("curl.exe")
        : juce::File ("C:\\Windows\\System32\\curl.exe");
    if (! curlExe.existsAsFile())
        return;

    const juce::String cmdStr = "\"" + curlExe.getFullPathName() + "\""
        + " --silent --fail --location --connect-timeout 2 --max-time 4"
        + " -A \"VocalGzzio-UpdateCheck\""
        + " -H \"Accept: application/vnd.github+json\""
        + " -o \"" + outJson.getFullPathName() + "\""
        + " \"https://api.github.com/repos/gzzio1989/VocalGzzio/releases/latest\"";
    std::vector<wchar_t> cmdBuf (cmdStr.toWideCharPointer(),
                                 cmdStr.toWideCharPointer() + cmdStr.length() + 1);

    gz_win_upd::StartupInfoW si {};
    si.cb = (unsigned long) sizeof (si);
    si.dwFlags = 0x00000001UL; // STARTF_USESHOWWINDOW
    si.wShowWindow = 0;        // SW_HIDE
    gz_win_upd::ProcessInformation pi {};
    const unsigned long kDetachedNoWin = 0x08000000UL | 0x00000008UL; // CREATE_NO_WINDOW | DETACHED_PROCESS
    const int ok = gz_win_upd::CreateProcessW (
        curlExe.getFullPathName().toWideCharPointer(),
        cmdBuf.data(),
        nullptr, nullptr,
        0, // bInheritHandles = FALSE: DAWのASIO・ファイルハンドルを一切引き継がない
        kDetachedNoWin,
        nullptr, nullptr,
        &si, &pi);
    if (ok == 0)
        return;
    if (pi.hProcess != nullptr) gz_win_upd::CloseHandle (pi.hProcess);
    if (pi.hThread  != nullptr) gz_win_upd::CloseHandle (pi.hThread);

    juce::Component::SafePointer<VocalGzzioContent> safe (this);
    auto pollResult = [safe, outJson, manualForce] (bool isFinalAttempt)
    {
        if (safe == nullptr)
            return;
        if (outJson.existsAsFile())
        {
            const auto sz = outJson.getSize();
            if (sz > 16 && sz < 262144)
            {
                const juce::String newer = VocalGzzioContent::extractNewerReleaseTag (
                    outJson.loadFileAsString(), JucePlugin_VersionString);
                if (newer.isNotEmpty())
                {
                    {
                        const juce::ScopedLock sl (s_cachedTagLock);
                        s_cachedProcessTag = newer;
                    }
                    safe->showUpdateNotice (newer);
                    if (manualForce)
                    {
                        safe->overviewHint = safe->language->T ("🆙 新バージョン ", "🆙 New release ")
                            + newer
                            + safe->language->T (" が公開されています！上の 🆙 バッジをクリックすると入手ページを開けます。",
                                                 " is available! Click the 🆙 badge at the top bar to open the download page.");
                        safe->infoText = safe->overviewHint;
                        safe->repaint();
                    }
                    return;
                }
                if (manualForce && isFinalAttempt)
                {
                    safe->overviewHint = safe->language->T ("✓ 現在お使いの v" JucePlugin_VersionString " が最新バージョンです。",
                                                            "✓ You are already running the latest version (v" JucePlugin_VersionString ").");
                    safe->infoText = safe->overviewHint;
                    safe->repaint();
                    return;
                }
            }
        }
        if (manualForce && isFinalAttempt && safe->getLatestUpdateTag().isEmpty())
        {
            safe->overviewHint = safe->language->T ("ℹ️ 更新情報を取得できませんでした（オフライン、または最新バージョン v" JucePlugin_VersionString " を使用中です）。",
                                                    "ℹ️ Could not reach GitHub Releases (offline, or already on latest v" JucePlugin_VersionString ").");
            safe->infoText = safe->overviewHint;
            safe->repaint();
        }
    };

    juce::Timer::callAfterDelay (1800, [pollResult] { pollResult (false); });
    juce::Timer::callAfterDelay (4600, [pollResult] { pollResult (true);  });
   #else
    juce::ignoreUnused (manualForce);
   #endif
}

void VocalGzzioContent::showUpdateNotice (const juce::String& versionTag)
{
    latestUpdateTag = versionTag.trim();
    overviewBackdropKey.w = 0;
    if (latestUpdateTag.isEmpty())
    {
        updateNotice.setVisible (false);
        if (isOverview())
            resizedOverview();
        else
            resized();
        repaint();
        return;
    }

    updateNotice.setButtonText (language->T ("🆙 新しいバージョン ", "🆙 Version ")
                                + latestUpdateTag
                                + language->T (" を公開中 → クリックで入手", " is out -> click to get it"));
    if (isOverview())
    {
        updateNotice.setVisible (false);
        resizedOverview();
    }
    else
    {
        resized();
        updateNotice.setVisible (! updateNotice.getBounds().isEmpty());
    }
    repaint();
}

// Restore the three preset combo displays from properties stored in the plugin
// state. Display only: parameters are NOT re-applied, so manual knob tweaks
// made after picking a preset are preserved.
void VocalGzzioContent::refreshPresetDisplays()
{
    const int v = juce::jlimit (0, gzzio::kNumVoicePresets, (int) processor.getUiStateProperty ("ui_voice_preset", 0));
    const int m = juce::jlimit (0, gzzio::kNumMicPresets,   (int) processor.getUiStateProperty ("ui_mic_preset",   0));
    const int e = juce::jlimit (0, gzzio::kNumEqPresets,    (int) processor.getUiStateProperty ("ui_eq_preset",    0));

    voiceBox   .setSelectedId (v, juce::dontSendNotification);
    micBox     .setSelectedId (m, juce::dontSendNotification);
    eqPresetBox.setSelectedId (e, juce::dontSendNotification);

    // v3.0-c シーン（弾き語り/トーク配信/Band）も、選ばれていれば復元する。
    //  -1 = まだ一度も選んでいない（＝うた自動のあとに戻す対象にしない）
    {
        // v3.1「ぜんぶ表示」も保存状態から戻す（プロジェクトごとに残る）
        showAllKnobs = (bool) processor.getUiStateProperty ("ui_show_all", false);
        // v3.1 §4 見ていた1枚は戻す。「1つずつ」そのものは戻さない（覚えない）。
        //  ★ここは音質プリセットを選び直したときにも呼ばれる。以前は focusMode まで
        //   戻していたので、1つずつで作業中にプリセットを選ぶと画面が飛んだ。
        focusModule = juce::jlimit (0, 9, (int) processor.getUiStateProperty ("ui_focus_mod", 0));
        pathRail.focusBtn.setToggleState (focusMode, juce::dontSendNotification);
        pathRail.setSelected (focusMode ? focusModule : -1);

        const int sc = (int) processor.getUiStateProperty ("ui_scene", -1);
        sceneChosen = (sc >= 0 && sc <= 2);
        if (sceneChosen) currentScene = sc;
        sceneSolo.setToggleState (sceneChosen && currentScene == 0, juce::dontSendNotification);
        sceneTalk.setToggleState (sceneChosen && currentScene == 1, juce::dontSendNotification);
        sceneBand.setToggleState (sceneChosen && currentScene == 2, juce::dontSendNotification);
        syncQuickAssistButtons();
    }

    const int c = juce::jlimit (0, gzzio::kNumCharPresets, (int) processor.getUiStateProperty ("ui_char_preset", 0));
    charBox.setSelectedId (c, juce::dontSendNotification);
    if (c > 0)
        charBox.setTooltip (charItemDescription (language, c - 1));

    voiceBox.setTooltip (v > 0 ? voiceItemDescription (language, v - 1)
                               : language->voicebox_tip() + "\n" + language->note_override());
    micBox  .setTooltip (m > 0 ? micItemDescription (language, m - 1)
                               : language->micbox_tip() + "\n" + language->note_override());
    if (e > 0)
        eqPresetBox.setTooltip (eqItemDescription (language, e - 1));

    const int fp = (int) processor.getUiStateProperty ("finish_preset", -1);
    finishPresetIndex = (fp >= 0 && fp < gzzio::kNumFinishPresets) ? fp : -1;
    finishPresetBox.setSelectedId (finishPresetIndex >= 0 ? finishPresetIndex + 1 : 0,
                                   juce::dontSendNotification);
}

// ====== v2.8.0 かんたんモードで見えないのに効いているエフェクトの検出 ======
// 対象は「こだわりモードのエフェクト欄にしか操作場所が無い」ものだけ。
// リバーブやディエッサーはかんたんモードにもツマミがあるので入れない。
//
// ★ここは「スイッチが入っているか」ではなく「実際に音が変わっているか」で見る。
//   やまびこ・コーラス・ロボ声の on スイッチは **既定値が true** で、代わりに
//   量つまみが 0% だから鳴らない、という作りになっている。スイッチだけを見ると
//   工場出荷状態の人にも警告が出てしまい、ただのオオカミ少年になる。
//   なので「スイッチON かつ 量が 0 より大きい」を条件にする。
//   (スイッチが無いメガホンは量だけ、逆に量の無いボイス変換はスイッチだけ)
namespace
{
    struct HiddenFx { const char* onId; const char* amtId; };
    const HiddenFx kHiddenFx[] = {
        { "vc_on",   nullptr     },   // 既定OFF。ONなら声そのものが変わる
        { "at_on",   "at_amount" },   // 既定OFF
        { "jn_on",   "jn_mix"    },   // 既定OFF
        { "robo_on", "robo_mix"  },   // 既定ON + 量0
        { "dly_on",  "delay"     },   // 既定ON + 量0
        { "cho_on",  "cho_amt"   },   // 既定ON + 量0
        { nullptr,   "mega_amt"  },   // スイッチ無し
        { nullptr,   "prox_amt"  },   // v2.10.0 きょり(こだわり専用・既定0%)
    };
    // ボイス変換は量つまみ(ピッチ/フォルマント)が0でも音がわずかに変わるので、
    // スイッチだけで「効いている」とみなす。ここは別扱い。
}

bool VocalGzzioContent::anyHiddenFxActive() const
{
    auto val = [this] (const char* id) -> float
    {
        if (id == nullptr) return 0.0f;
        if (auto* v = processor.apvts.getRawParameterValue (id)) return v->load();
        return 0.0f;
    };
    for (const auto& fx : kHiddenFx)
    {
        const bool on  = (fx.onId  == nullptr) || (val (fx.onId) > 0.5f);
        const bool amt = (fx.amtId == nullptr) || (std::abs (val (fx.amtId)) > 0.5f);
        if (on && amt) return true;
    }
    return false;
}

void VocalGzzioContent::clearHiddenFx()
{
    // 量つまみを 0 にし、既定OFFのスイッチだけ OFF に戻す。
    // 既定ONのスイッチ(やまびこ/コーラス/ロボ声)は触らない ── 量が0なら鳴らないので、
    // 勝手に既定から変えてしまうほうが不親切。
    auto setTo = [this] (const char* id, float value)
    {
        if (id == nullptr) return;
        if (auto* prm = processor.apvts.getParameter (id))
            prm->setValueNotifyingHost (processor.apvts.getParameterRange (id).convertTo0to1 (value));
    };
    for (const auto& fx : kHiddenFx)
    {
        setTo (fx.amtId, 0.0f);
        if (fx.onId != nullptr)
        {
            const bool defaultsOff = (std::strcmp (fx.onId, "vc_on") == 0
                                   || std::strcmp (fx.onId, "at_on") == 0
                                   || std::strcmp (fx.onId, "jn_on") == 0);
            if (defaultsOff) setTo (fx.onId, 0.0f);
        }
    }
    setTo ("vc_pitch", 0.0f);      // ピッチ/フォルマントも中央へ戻す
    setTo ("vc_form",  0.0f);
    updateHiddenFxWarning();
    repaint();
}

// v2.9.0 セッションモード中は、遅延をふやす3機能のツマミを灰色にする。
// スイッチの値そのものは変えない(セッションを抜ければ元どおり鳴る)。
// 「効いているように見えるのに音が出ない」を避けるための見た目の同期。
void VocalGzzioContent::applySessionLock()
{
    const bool locked = sessionButton.getToggleState();
    // ★ vcOnButton / atOnButton / jnOnButton 自体は常に押せるように残す（押せば自動で低遅延モードを解除してONになるため）
    juce::Component* const gated[] = {
        &atKeyBox, &atScaleBox, &atAmountSlider, &atSpeedSlider, &ornSlider,
        &jnHarmBox, &jnSoloButton,
        &vcPitchK.slider, &vcFormK.slider, &jnMixK.slider
    };
    for (auto* c : gated) c->setEnabled (! locked);
    atOnButton.setEnabled (true);
    vcOnButton.setEnabled (true);
    jnOnButton.setEnabled (true);
    lastSessionState = locked;
}

void VocalGzzioContent::updateHiddenFxWarning()
{
    const bool want = (! advancedMode) && anyHiddenFxActive();
    if (want == fxHiddenActive && fxWarnButton.isVisible() == want) return;
    fxHiddenActive = want;
    fxWarnButton.setVisible (want);
    resized();
    repaint();
}

void VocalGzzioContent::updateSeqModeVisibility()
{
    if (isOverview()) return;
    if (currentTab == 1)   // effects tab active: smart-EQ knobs stay hidden
        return;
    // v2.8.0: かんたんモードでは右列そのものを出さないので、ここで触ってはいけない。
    // 抜けていたため「こだわりでスマートEQを手動 → かんたんへ切替」で、
    // 20Hzのタイマーが 50ms 後に周波数/深さの6ツマミを画面へ復活させていた
    // (しかも位置はこだわりモードのままなので、パネルの外に浮いて見えた)。
    if (! advancedMode)
        return;
    const bool manual = (seqModeBox.getSelectedId() == 2);
    seqAmountK.slider.setVisible (! manual); seqAmountK.label.setVisible (! manual);
    seqFocusK .slider.setVisible (! manual); seqFocusK .label.setVisible (! manual);
    for (auto* k : { &seqF1K, &seqD1K, &seqF2K, &seqD2K, &seqF3K, &seqD3K })
    {
        k->slider.setVisible (manual);
        k->label .setVisible (manual);
    }
}

//==============================================================================
// v1.4.0 helpers: choice-combo fill, red lamps, right-column tab switch
//==============================================================================
// v1.9.0: Choice パラメータのラベルは日本語で定義されている。ブランドモード
// (英語UI)では、ここの対訳表を使って英語で並べ直す。順序はパラメータと一致。
static juce::StringArray choiceLabelsEnglish (const juce::String& paramID)
{
    if (paramID == "rev_type")  return { "Normal", "Room", "Plate", "Hall", "Church", "Spring", "Shimmer",
                                     // v4.0.0 へや(畳み込み)。並び順は rev_type と一致させること。
                                     "Room: Bath", "Room: Karaoke", "Room: Studio",
                                     "Room: Live House", "Room: Concert Hall", "Room: Plate" };
    // v2.8.0: 実際の選択肢は7つ(ms指定/1/4/1/8/付点1/8/1/8三連/1/16/付点1/4)なのに
    // 4つしか書いていなかったので、英語UIでは **1つずつ後ろにずれた名前** が並び、
    // 4番目以降は日本語のまま残っていた。「1/8 dotted」を選ぶと4分音符が鳴る状態。
    if (paramID == "dly_sync")  return { "ms", "1/4", "1/8", "1/8 dotted",
                                         "1/8 triplet", "1/16", "1/4 dotted" };
    if (paramID == "mega_type") return { "Megaphone", "Radio", "Lo-fi" };
    if (paramID == "seq_mode")  return { "Auto", "Manual" };
    return {};
}

void VocalGzzioContent::fillComboFromChoiceParam (juce::ComboBox& box, const juce::String& paramID)
{
    box.setJustificationType (juce::Justification::centredLeft);
    const bool wasVis = box.isVisible();
    const bool hadParent = (box.getParentComponent() != nullptr);
    const int keep = box.getSelectedId();
    box.clear (juce::dontSendNotification);
    if (auto* ch = dynamic_cast<juce::AudioParameterChoice*> (processor.apvts.getParameter (paramID)))
    {
        const bool isRevType = (paramID == "rev_type");
        if (isRevType && ch->getIndex() >= kHeyaFirst && ! processor.hasCustomIr())
        {
            const int curIdx = ch->getIndex();
            const int mapped = (curIdx == 12) ? 2 : (curIdx >= 10 ? 3 : 1);
            ch->beginChangeGesture();
            ch->setValueNotifyingHost (processor.apvts.getParameterRange ("rev_type").convertTo0to1 ((float) mapped));
            ch->endChangeGesture();
        }
        const juce::StringArray en = language->english ? choiceLabelsEnglish (paramID) : juce::StringArray();
        int id = 1;
        for (auto& s : ch->choices)
        {
            const int i = id - 1;
            if (isRevType && i >= kHeyaFirst)
                break;
            box.addItem (i < en.size() ? en[i] : s, id);
            ++id;
        }
    }
    if (keep > 0 && keep <= box.getNumItems()) box.setSelectedId (keep, juce::dontSendNotification);
    if (! hadParent)
        addAndMakeVisible (box);
    else
        box.setVisible (wasVis);
}

void VocalGzzioContent::addLamp (Lamp& l, const juce::String& paramID)
{
    l.btn.setTooltip (language->lamp_tip());
    addAndMakeVisible (l.btn);
    l.attach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>
                   (processor.apvts, paramID, l.btn);
}

void VocalGzzioContent::placeLamp (Lamp& l, const Knob& k)
{
    // ★ 指が太い人・タッチ操作対応：
    //   従来はツマミのど真ん中（r.getCentreX, r.getCentreY）に電源ボタンを置いていたため、
    //   太い指でツマミの中央を掴んで回そうとした瞬間に電源が誤爆OFFになっていた。
    //   ツマミセル右上の肩へ退避させることで、ツマミ中央を太い指で安全に掴めるようにする！
    auto r = k.slider.getBounds().withTrimmedBottom (k.slider.getTextBoxHeight());
    const int d = advancedMode ? 22 : 26;
    l.btn.setBounds (r.getRight() - d - 1, r.getY() + 1, d, d);
    l.btn.toFront (false);
    // ★「文字・見た目」等の吹き出し(CallOutBox)を開いたままテーマ切替・リサイズした際、
    //   ツマミ右上の電源ボタン(lampDbl / lampRev 等)が吹き出しの手前に突き抜けるのを防ぐ
    for (auto* ch : getChildren())
        if (dynamic_cast<juce::CallOutBox*> (ch) != nullptr)
            ch->toFront (false);
}

void VocalGzzioContent::updateTabVisibility()
{
    // In Standard mode the Effects tab is not available, so force the EQ view.
    if (! advancedMode) currentTab = 0;
    const bool fx   = (currentTab == 1);
    // v2.4.0: かんたんモードでは右列(EQ/エフェクト)をまるごと出さない
    const bool easy = ! advancedMode;

    eqGraph.setVisible (! easy && ! fx);   // v2.12.0: 軽量テーマの抑止は廃止
    seqOnButton.setVisible (! easy && ! fx);
    seqModeBox.setVisible (! easy && ! fx);
    if (easy || fx)
    {
        for (auto* k : { &seqAmountK, &seqFocusK, &seqF1K, &seqD1K, &seqF2K, &seqD2K, &seqF3K, &seqD3K })
        {
            k->slider.setVisible (false);
            k->label .setVisible (false);
        }
    }
    else
        updateSeqModeVisibility();

    for (auto* k : { &duckK, &choAmtK, &bpmK, &dlyMsK, &dlyFbK, &dlyHcK, &megaAmtK, &roboFreqK, &roboMixK,
                     &vcPitchK, &vcFormK, &jnMixK, &brK, &emoK })   // v2.0.0: 息・エモ
    {
        k->slider.setVisible (fx);
        k->label .setVisible (fx);
    }
    vcOnButton.setVisible (fx);
    jnOnButton.setVisible (fx);
    jnHarmBox.setVisible (fx);
    revTypeBox.setVisible (! easy); // v1.6.0: reverb type is always reachable (section 4)
    dlySyncBox.setVisible (fx);
    megaTypeBox.setVisible (fx);
    charBox.setVisible (fx);
    tapButton.setVisible (fx);
    midiButton.setVisible (fx);     // v2.1.0 MIDIスイッチ設定
    padMapButton.setVisible (fx);   // v8.3.0 コントローラーボタン割当設定
    routeButton.setVisible (! isOverview() && (processor.getActiveUiEra() >= 210 || showAllKnobs)); // v8.3.0 詳細画面のEQ/FX/1つずつ全タブに常設！
    stageButton.setVisible (fx);    // v4.8.0 BGM・録音・声質診断設定
    streamButton.setVisible (fx && processor.isStandalone());   // v2.2.0 配信出力
    lampMega.btn.setVisible (fx);
    lampCho .btn.setVisible (fx);
    lampRobo.btn.setVisible (fx);

    // analysis section (key/scale + chord) lives in the Effects tab, advanced only
    analyzeButton.setVisible (fx);
    keyScaleButton.setVisible (fx);

    // v1.9.0 auto-tune controls (same Effects-tab band)
    atOnButton.setVisible (fx);
    jnSoloButton.setVisible (fx);
    atKeyBox.setVisible (fx);
    atScaleBox.setVisible (fx);
    atAmountSlider.setVisible (fx);
    atSpeedSlider.setVisible (fx);
    ornSlider.setVisible (fx);                    // v2.7.0

    // v3.1 §4「1つずつ」のふるい。選んだ箱のツマミ（＋しあげ）以外は全部しまう。
    //  ★これも「隠すだけ」。出すのは上の行たちの仕事。
    //  かんたん画面には列そのものが出ないので、そちらでは効かせない。
    if (focusMode && advancedMode)
    {
        reverbPower.setVisible (focusModule == gz::ModuleChain::Hirogari);
        //  ★「しあげ」の常設帯はやめた。案A どおり「出」のカードを列に足したので、
        //   同じ2本が画面に二度出ることになる。出口へは1クリックで行けるし、
        //   出ていく音の大きさは右の「ぜんたい」にいつも出ている。
        //   常設帯をやめたぶん、説明の箱が どの箱でも入るようになった。
        auto keep = focusKnobs (focusModule);
        auto kept = [&keep] (Knob* k)
        { return std::find (keep.begin(), keep.end(), k) != keep.end(); };

        //  ★まず「出す」。1つずつ の画面にタブ(EQ/エフェクト)は無いので、
        //   タブの都合で隠れているツマミも、その箱のものなら出さなければならない。
        //   （これが無いと「へんしん」「キャラ声」を選んでも中身が空になる。
        //     実際そうなった: ひろがり からコーラスと やまびこの細部 が消えていた。）
        //   このあとに走る「使いかたのふるい」が、通っていない物だけを消す。
        for (auto* k : keep) { k->slider.setVisible (true); k->label.setVisible (true); }

        for (auto* k : { &gate, &lowCut, &mudK, &harshK, &denoiseK, &comp1K, &comp2K,
                         &attackK, &releaseK, &deessK, &presenceK, &airK, &warmthK,
                         &sustainK, &ringK, &makeupK, &mixK, &widthK, &doublerK, &delayK,
                         &revSizeK, &revMixK, &seqAmountK, &seqFocusK, &seqF1K, &seqD1K,
                         &seqF2K, &seqD2K, &seqF3K, &seqD3K, &duckK, &choAmtK, &bpmK,
                         &dlyMsK, &dlyFbK, &dlyHcK, &megaAmtK, &roboFreqK, &roboMixK,
                         &brK, &emoK, &liftK, &popK, &lipK, &resK, &pickK, &inGainK,
                         &rideK, &humK, &consK, &proxK, &vcPitchK, &vcFormK, &jnMixK })
            if (! kept (k)) { k->slider.setVisible (false); k->label.setVisible (false); }

        //  箱の外の物（グラフ・タブ・EQ の細かい設定など）もしまう。
        //  ★1つずつ の画面は「いま直したい所だけ」。ここに残すと結局にぎやかになる。
        for (auto* c : { (juce::Component*) &eqGraph, (juce::Component*) &seqOnButton,
                         (juce::Component*) &seqModeBox, (juce::Component*) &revTypeBox,
                         (juce::Component*) &dlySyncBox, (juce::Component*) &megaTypeBox,
                         (juce::Component*) &charBox,   (juce::Component*) &tapButton,
                         (juce::Component*) &analyzeButton, (juce::Component*) &keyScaleButton,
                         (juce::Component*) &tabFxButton,  (juce::Component*) &tabEqButton,
                         (juce::Component*) &singSkillBtn, (juce::Component*) &quickPitchBtn,
                         (juce::Component*) &detailMicSafuBtn, (juce::Component*) &detailMonMuteBtn,
                         (juce::Component*) &fxWarnButton, (juce::Component*) &midiButton,
                         (juce::Component*) &padMapButton, (juce::Component*) &stageButton,
                         (juce::Component*) &streamButton })
            c->setVisible (false);
        //  その箱のスイッチ・コンボ類は出し、ほかの箱のものはしまう。
        {
            auto ex = focusExtras (focusModule);
            auto inEx = [&ex] (juce::Component* c)
            { return std::find (ex.begin(), ex.end(), c) != ex.end(); };
            for (auto* c : { (juce::Component*) &vcOnButton, (juce::Component*) &jnOnButton,
                             (juce::Component*) &atOnButton, (juce::Component*) &jnSoloButton,
                             (juce::Component*) &jnHarmBox,  (juce::Component*) &atKeyBox,
                             (juce::Component*) &atScaleBox, (juce::Component*) &atAmountSlider,
                             (juce::Component*) &atSpeedSlider, (juce::Component*) &ornSlider,
                             (juce::Component*) &seqOnButton, (juce::Component*) &seqModeBox,
                             (juce::Component*) &crushBtn,   (juce::Component*) &megaTypeBox,
                             (juce::Component*) &charBox,    (juce::Component*) &revTypeBox,
                             (juce::Component*) &dlySyncBox, (juce::Component*) &tapButton,
                             (juce::Component*) &tempoFitButton,
                             (juce::Component*) &learnButton, (juce::Component*) &relearnBtn,
                             (juce::Component*) &dnClearButton, (juce::Component*) &detailMicSafuBtn })
                c->setVisible (inEx (c));
        }
        for (auto* l : { &lampGate, &lampDn, &lampDs, &lampRev, &lampDbl, &lampDly,
                         &lampMega, &lampCho, &lampRobo })
            l->btn.setVisible (false);
        //  「入」「出」は箱ではないので、くらべる（その1枚だけ素通し）は出さない。
        focusCompare.setVisible (focusModule < gz::ModuleChain::Count);
    }
    else
        focusCompare.setVisible (false);

    // v3.1 ★最後に「使いかた」のふるいを掛ける。ここが最後でなければならない:
    //  上の行たちは「くわしい/かんたん」と「EQ/エフェクト」だけを見て出し入れするので、
    //  先に掛けると、そのあとの setVisible(true) に上書きされて出てきてしまう。
    applyUseModeMask();

    // 🕰️ 歴代バージョン再現時（era < 500 かつ ぜんぶ表示OFF）：その世代に存在しなかった後発ツマミ・ボタンを隠す
    const int eraNow = processor.getActiveUiEra();
    const bool modernTopTools = (! isOverview() && processor.getLegacyVersionId() == 0);
    detailMuteBtn .setVisible (modernTopTools);
    detailLiteBtn .setVisible (modernTopTools);
    globalLangBtn .setVisible (modernTopTools);
    routeButton   .setVisible (! isOverview() && (eraNow >= 210 || showAllKnobs));
    detailMonMuteBtn.setVisible (processor.isStandalone() && ! isOverview() && ! focusMode && (eraNow >= 590 || showAllKnobs));
    if (eraNow < 590 && ! showAllKnobs && ! isOverview())
    {
        singSkillBtn.setVisible (false);
        quickPitchBtn.setVisible (false);
        detailMicSafuBtn.setVisible (false);
        detailMonMuteBtn.setVisible (false);
    }
    if (eraNow < 500 && ! showAllKnobs && ! isOverview())
    {
        auto hideK = [] (Knob& k) { k.slider.setVisible (false); k.label.setVisible (false); };
        if (eraNow <= 310) overviewReturn.setVisible (false);
        if (eraNow < 310) hideK (pickK);
        if (eraNow < 300) { relearnBtn.setVisible (false); crushBtn.setVisible (false); railView.setVisible (false); }
        if (eraNow < 290) { hideK (proxK); srcModeBox.setVisible (false); checkupButton.setVisible (false); sessionButton.setVisible (false); dnClearButton.setVisible (false); }
        if (eraNow < 270) { ornSlider.setVisible (false); }
        if (eraNow < 260) { hideK (humK); hideK (consK); }
        if (eraNow <= 240) { tuningPopBtn.setVisible (false); modPopBtn.setVisible (false); }
        if (eraNow < 240) { hideK (inGainK); hideK (resK); hideK (rideK); }
        if (eraNow < 230) { hideK (popK); hideK (lipK); }
        if (eraNow < 210) { midiButton.setVisible (false); routeButton.setVisible (false); stageButton.setVisible (false); streamButton.setVisible (false); }
        if (eraNow < 200) { hideK (ringK); hideK (brK); hideK (emoK); hideK (liftK); }
        if (eraNow < 190) { atOnButton.setVisible (false); atKeyBox.setVisible (false); atScaleBox.setVisible (false); atAmountSlider.setVisible (false); atSpeedSlider.setVisible (false); }
        if (eraNow < 180)
        {
            vcOnButton.setVisible (false); jnOnButton.setVisible (false); jnHarmBox.setVisible (false); jnSoloButton.setVisible (false);
            hideK (vcPitchK); hideK (vcFormK); hideK (jnMixK);
            tabEqButton.setVisible (false); tabFxButton.setVisible (false); tempoFitButton.setVisible (false);
            singSkillBtn.setVisible (false); quickPitchBtn.setVisible (false);
        }
        if (eraNow < 160) { revTypeBox.setVisible (false); }
        if (eraNow <= 130)
        {
            autoSetupButton.setVisible (false);
            songSetupButton.setVisible (false);
        }
        if (eraNow <= 100)
        {
            eqPresetBox.setVisible (false);
            reverbPower.setVisible (false);
            seqOnButton.setVisible (false);
            seqModeBox.setVisible (false);
            eqGraph.setVisible (false);
            for (auto* k : { &seqAmountK, &seqFocusK, &seqF1K, &seqD1K, &seqF2K, &seqD2K, &seqF3K, &seqD3K })
                hideK (*k);
        }
    }
    else if (! isOverview() && advancedMode && ! focusMode)
    {
        srcModeBox.setVisible (true);
        checkupButton.setVisible (true);
        sessionButton.setVisible (true);
    }

    //  ★ふるいの**あと**で、その箱に中身が1つも残らなかったかを見る。
    //   残らないなら「くらべる」も出さない（素通しにしても音は同じなので、
    //   押せるのに効かないボタンになる）。
    if (focusMode && focusModule < gz::ModuleChain::Count)
    {
        int vis = 0;
        for (auto* k : focusKnobs (focusModule)) if (k->slider.isVisible()) ++vis;
        for (auto* c : focusExtras (focusModule)) if (c->isVisible()) ++vis;
        if (vis == 0) focusCompare.setVisible (false);
    }

    // v3.1 席詰め(placeRow)が可視状態を見るようになったので、
    //  出し入れしたら必ず並べ直す。ここを忘れると穴が開いたままになる。
    if (isOverview()) updateOverviewVisibility();
    resized();
    repaint();
}

// v1.4.0 Standard vs Advanced. Standard keeps the high-frequency "make my voice
// better" controls (clean-up / dynamics / tone / EQ / reverb / meter / AUTO SETUP).
// Advanced additionally reveals the Effects tab (chorus, delay, character, key/
// scale + chord analysis) and the note-rail / range / tempo tools.
void VocalGzzioContent::applyModeVisibility()
{
    restoreOverviewVisibility();
    // 10秒おまかせのカウントダウン中にモードを切り替えたら中断(音の分析中は続行)
    easyComboPhase = 0;
    songSetupButton.setButtonText (advancedMode ? language->autoset_sing_label()
                                                : language->easy_sing_label());

    // v2.8.0: モードを切り替えた瞬間に案内帯の要否を決める
    // (タイマー待ちだと 50ms のあいだレイアウトがずれて見える)
    fxHiddenActive = (! advancedMode) && anyHiddenFxActive();
    fxWarnButton.setVisible (fxHiddenActive);

    // the Effects tab button only exists in Advanced
    tabFxButton.setVisible (advancedMode);
    tabEqButton.setVisible (advancedMode);      // tabs only meaningful when 2 exist
    singSkillBtn.setVisible (advancedMode && ! isOverview() && ! focusMode);
    quickPitchBtn.setVisible (advancedMode && ! isOverview() && ! focusMode);
    detailMicSafuBtn.setVisible (advancedMode && ! isOverview() && ! focusMode);
    detailMonMuteBtn.setVisible (processor.isStandalone() && ! isOverview() && ! focusMode && processor.getActiveUiEra() >= 590);
    const bool modernTopTools = (! isOverview() && processor.getLegacyVersionId() == 0);
    detailMuteBtn.setVisible (modernTopTools);
    detailLiteBtn.setVisible (modernTopTools);
    globalLangBtn.setVisible (modernTopTools);

    // advanced-only side tools in the tuner + output panel
    tuner.setRangeToolsVisible (advancedMode);
    tempoFitButton.setVisible (advancedMode);

    applyKnobVisibility();
}

// v3.1 ★見せる/隠すだけを切り出したもの。副作用（おまかせの中断など）は無い。
//  使いかた(音の種類)を変えたときは、こちらだけを回す。
//  applyModeVisibility() を丸ごと呼ぶと easyComboPhase が 0 に戻り、
//  10秒おまかせの途中経過が黙って消える（「意思を持って選んだのに戻る」の類）。
void VocalGzzioContent::applyKnobVisibility()
{
    restoreOverviewVisibility();
    const int eraNow = processor.getActiveUiEra();
    // v2.4.0 かんたんモードは「よく使う7ツマミ」だけ。残りは丸ごと隠す。
    auto showKnob = [] (Knob& k, bool v) { k.slider.setVisible (v); k.label.setVisible (v); };
    showKnob (outVolK, false); // outVolK はモダン総合画面専用（詳細・かんたん画面は makeupK を使用）
    for (auto* k : { &gate, &lowCut, &popK, &lipK, &resK, &rideK, &humK, &consK,
                     &pickK,                       // v3.1 ピックおさえ
                     &proxK,                       // v2.10.0 きょり
                     &comp1K, &attackK, &releaseK,
                     &mudK, &harshK, &deessK, &mixK,
                     &airK, &warmthK, &sustainK, &ringK,
                     &widthK, &doublerK, &delayK, &revSizeK, &liftK })
        showKnob (*k, advancedMode);
    for (auto* k : { &inGainK, &denoiseK, &comp2K, &presenceK, &revMixK, &makeupK })
        showKnob (*k, true);

    // まず現行世代の標準ラベルへ戻す（v1.0/v1.3 からの復帰用）
    gate.label.setText (language->T ("ゲート", "GATE"), juce::dontSendNotification);
    lowCut.label.setText (language->T ("ローカット", "LOW CUT"), juce::dontSendNotification);
    mudK.label.setText (language->T ("こもり", "MUD"), juce::dontSendNotification);
    harshK.label.setText (language->T ("キンキン", "HARSH"), juce::dontSendNotification);
    denoiseK.label.setText (language->T ("ノイズ除去", "DENOISE"), juce::dontSendNotification);
    comp1K.label.setText (language->T ("ピーク圧縮", "PEAK"), juce::dontSendNotification);
    comp2K.label.setText (language->T (advancedMode ? "ならし圧縮" : "音量をそろえる", "Leveling"), juce::dontSendNotification);
    attackK.label.setText (language->T ("アタック", "ATTACK"), juce::dontSendNotification);
    releaseK.label.setText (language->T ("リリース", "RELEASE"), juce::dontSendNotification);
    deessK.label.setText (language->T ("サ行おさえ", "DE-ESS"), juce::dontSendNotification);
    presenceK.label.setText (language->T (advancedMode ? "ヌケ感" : "声の明るさ", "Presence"), juce::dontSendNotification);
    airK.label.setText (language->T ("キラキラ", "AIR"), juce::dontSendNotification);
    warmthK.label.setText (language->T ("あたたかみ", "WARMTH"), juce::dontSendNotification);
    sustainK.label.setText (language->T ("のび", "SUSTAIN"), juce::dontSendNotification);
    inGainK.label.setText (language->T ("入力音量", "Input"), juce::dontSendNotification);
    makeupK.label.setText (language->T (advancedMode ? "仕上げ音量" : "出力音量", "Output"), juce::dontSendNotification);
    mixK.label.setText (language->T ("エフェクト量", "FX MIX"), juce::dontSendNotification);
    widthK.label.setText (language->T ("ひろがり", "WIDTH"), juce::dontSendNotification);
    doublerK.label.setText (language->T ("かさね", "DOUBLER"), juce::dontSendNotification);
    delayK.label.setText (language->T ("やまびこ", "ECHO"), juce::dontSendNotification);
    revSizeK.label.setText (language->T ("部屋の広さ", "ROOM SIZE"), juce::dontSendNotification);
    revMixK.label.setText (language->T ("ひびき", "REVERB"), juce::dontSendNotification);
    seqAmountK.label.setText (language->seq_amount_label(), juce::dontSendNotification);
    seqFocusK.label.setText (language->seq_focus_label(), juce::dontSendNotification);
    saveButton.setButtonText (language->T ("保存", "Save"));
    loadButton.setButtonText (language->T ("読込", "Load"));
    resetButton.setButtonText (language->T ("初期化", "Reset"));
    learnButton.setButtonText (language->T ("ノイズを測る", "Learn noise"));

    // 隠したツマミのランプも一緒に消す(残ると宙に浮いて見える)
    lampGate.btn.setVisible (advancedMode);
    lampDbl .btn.setVisible (advancedMode);
    lampDly .btn.setVisible (advancedMode);
    lampDs  .btn.setVisible (advancedMode);
    revTypeBox.setVisible (advancedMode);
    reverbPower.setVisible (true);
    for (auto* c : { (juce::Component*) &voiceBox, (juce::Component*) &micBox, (juce::Component*) &eqPresetBox,
                     (juce::Component*) &sceneSolo, (juce::Component*) &sceneTalk, (juce::Component*) &sceneBand,
                     (juce::Component*) &abA, (juce::Component*) &abB, (juce::Component*) &abCopy,
                     (juce::Component*) &saveButton, (juce::Component*) &loadButton, (juce::Component*) &resetButton,
                     (juce::Component*) &sizePopBtn, (juce::Component*) &tuningPopBtn,
                     (juce::Component*) &autoSetupButton, (juce::Component*) &songSetupButton,
                     (juce::Component*) &learnButton })
        c->setVisible (true);

    overviewReturn.setVisible (! isOverview() && (eraNow > 310 || showAllKnobs));
    refreshOverviewText();

    // 🕰️ v2.4.0 かんたんモード再現 (v2.4.0_simple.png 完全一致の7ツマミ構成 — refreshOverviewText の後に適用して上書きを防ぐ)
    if (! advancedMode && eraNow <= 240 && ! showAllKnobs)
    {
        showKnob (inGainK, false);
        showKnob (presenceK, false);
        showKnob (makeupK, false);
        for (auto* k : { &denoiseK, &mudK, &harshK, &comp2K, &deessK, &revMixK, &mixK })
            showKnob (*k, true);
        comp2K.label.setText (language->T ("ならし圧縮", "LEVELER"), juce::dontSendNotification);
        lampDn.btn.setVisible (true);
        lampDs.btn.setVisible (true);
        lampRev.btn.setVisible (true);
        reverbPower.setVisible (false);
        dnClearButton.setVisible (false);
        learnButton.setButtonText ("LEARN");
        resetButton.setButtonText ("RESET");
    }
    // 🕰️ v1.0.0 / v1.3.0 初期スタジオ世代の英語ツマミ表記 (v1.0.0_ui.png / v1.3.0_ui.png 完全一致)
    else if (eraNow <= 130 && ! showAllKnobs)
    {
        gate.label.setText ("GATE", juce::dontSendNotification);
        lowCut.label.setText ("LOW CUT", juce::dontSendNotification);
        mudK.label.setText (language->T ("こもり", "MUD"), juce::dontSendNotification);
        harshK.label.setText (language->T ("キンキン", "HARSH"), juce::dontSendNotification);
        denoiseK.label.setText ("DE-NOISE", juce::dontSendNotification);
        comp1K.label.setText ("PEAK COMP", juce::dontSendNotification);
        comp2K.label.setText ("LEVEL COMP", juce::dontSendNotification);
        attackK.label.setText ("ATTACK", juce::dontSendNotification);
        releaseK.label.setText ("RELEASE", juce::dontSendNotification);
        deessK.label.setText ("DE-ESSER", juce::dontSendNotification);
        presenceK.label.setText ("PRESENCE", juce::dontSendNotification);
        airK.label.setText ("AIR", juce::dontSendNotification);
        warmthK.label.setText ("WARMTH", juce::dontSendNotification);
        sustainK.label.setText (language->T ("のび", "SUSTAIN"), juce::dontSendNotification);
        makeupK.label.setText ("MAKEUP", juce::dontSendNotification);
        mixK.label.setText ("MIX", juce::dontSendNotification);
        widthK.label.setText ("WIDTH", juce::dontSendNotification);
        doublerK.label.setText ("DOUBLER", juce::dontSendNotification);
        delayK.label.setText ("DELAY", juce::dontSendNotification);
        revSizeK.label.setText ("REV SIZE", juce::dontSendNotification);
        revMixK.label.setText ("REVERB", juce::dontSendNotification);
        seqAmountK.label.setText (language->T ("量", "Amount"), juce::dontSendNotification);
        seqFocusK.label.setText (language->T ("選択", "Focus"), juce::dontSendNotification);
        saveButton.setButtonText ("SAVE");
        loadButton.setButtonText ("LOAD");
        resetButton.setButtonText ("RESET");
        learnButton.setButtonText ("LEARN");
    }
    else if (eraNow <= 240 && ! showAllKnobs)
    {
        resetButton.setButtonText ("RESET");
        learnButton.setButtonText ("LEARN");
    }

    if (! advancedMode) currentTab = 0;
    updateTabVisibility();          // ← この中の最後で applyUseModeMask() が走る
}

// v3.1 §4「1つずつ」— そのモジュールに属するツマミ。
//
//  ★どのツマミがどの箱に入るかは、**音の通り道と同じ並び**にする。
//   画面の見た目のためのグループではなく、processBlock で実際に通る順。
//   ここがずれると、カードのメーターが動いているのに中身が別、という
//   いちばん質の悪い嘘になる。
//
//  設計書§4 は「一度に最大7個まで」。7を超える箱は2行に分けて置く。
//  **出さない**のではなく**分ける**（隠すと届かなくなる）。
std::vector<VocalGzzioContent::Knob*> VocalGzzioContent::focusKnobs (int module)
{
    switch (module)
    {
        case gz::ModuleChain::Souji:
            //  ★マイク音量・ジー音・きょり は**ここではない**。
            //   processBlock で モジュールの門(mods.save)より前にあるので、
            //   おそうじ の中に描くと画面が嘘をつく。入(8)へ移した。
            return { &gate, &denoiseK, &popK, &lipK };
        case gz::ModuleChain::Henshin:
            return { &vcPitchK, &vcFormK, &jnMixK };
        case gz::ModuleChain::Totonoe:
            return { &lowCut, &mudK, &harshK, &resK };
        case gz::ModuleChain::Soroe:
            return { &comp1K, &comp2K, &attackK, &releaseK, &rideK, &seqAmountK, &seqFocusK };
        case gz::ModuleChain::Sagyo:
            return { &deessK };
        case gz::ModuleChain::Neiro:
            //  なめらか(resK) は ととのえ の物なので、ここには入れない
            //  （ModuleChain の並びがそう決めている。画面だけ別にすると嘘になる）。
            return { &pickK, &consK, &presenceK, &airK, &warmthK, &sustainK, &ringK, &brK };
        case gz::ModuleChain::Chara:
            return { &megaAmtK, &roboFreqK, &roboMixK, &emoK, &liftK, &duckK };
        case gz::ModuleChain::Hirogari:
            return { &widthK, &doublerK, &choAmtK, &delayK, &dlyMsK, &dlyFbK, &dlyHcK,
                     &revSizeK, &revMixK };
        //  v3.1 §4 案A の固定カード（箱ではない・いつも通る所）
        case 8: return { &inGainK, &humK, &proxK };     // 入 マイクから
        case 9: return { &makeupK, &mixK };             // 出 しあげ
        default: return {};
    }
}

// v3.1 §4 ツマミ以外の物。スイッチ・コンボ・横スライダーも、その箱のものは置く。
//  ★ここを空にすると「カードは選べるのに、中の機能を入り切りできない」箱ができる。
//   実際「へんしん」を選んでも、ボイス変換ON/ハモリ/キー/補正量が画面に出なかった。
std::vector<juce::Component*> VocalGzzioContent::focusExtras (int module)
{
    switch (module)
    {
        case gz::ModuleChain::Souji:
            return { &learnButton, &relearnBtn, &dnClearButton, &detailMicSafuBtn };
        case gz::ModuleChain::Henshin:
            return { &vcOnButton, &jnOnButton, &atOnButton, &jnSoloButton,
                     &jnHarmBox, &atKeyBox, &atScaleBox,
                     &atAmountSlider, &atSpeedSlider, &ornSlider };
        case gz::ModuleChain::Soroe:
            return { &seqOnButton, &seqModeBox, &crushBtn };
        case gz::ModuleChain::Chara:
            return { &megaTypeBox, &charBox };
        case gz::ModuleChain::Hirogari:
            return { &reverbPower, &revTypeBox, &dlySyncBox, &tapButton, &tempoFitButton };
        default: return {};
    }
}

// v3.1 §4 選んだ1枚を切り替える。列の枠と、中央の中身を合わせる。
void VocalGzzioContent::applyFocusSelection (int module)
{
    focusModule = juce::jlimit (0, 9, module);      // 0〜7=箱 / 8=入 / 9=出
    pathRail.setSelected (focusModule);
    processor.setUiStateProperty ("ui_focus_mod", focusModule);
    focusTipText = {};                     // 別の箱に移ったら説明も空に戻す
    applyKnobVisibility();
}

// v3.1「使いかた4種」（設計書§3）— 使いかたで**そもそも通っていない**ツマミを出さない。
//
//  ★出し入れの根拠を「設計書の表」ではなく「本当に音が通るかどうか」にした。
//   設計書は しゃべり でも へんしん・ハモリ を出さないと書いてあるが、
//   しゃべりは DSP 側では ピッチ系を**通している**。通っているのに画面から
//   消すと、へんしんONのまま切り替えた人が「声が変わっているのに止める場所が無い」
//   状態になる。これは隠す以前に不具合なので、そこは出したままにした。
//   （しゃべりでもピッチ系を止めるべきなら、DSP側から止める。要相談）
//
//  だから、ここで消えるものは全部「押しても何も起きないツマミ」だけ。
//  「ぜんぶ表示」を入れれば、それも出る。音は1サンプルも変わらない。
void VocalGzzioContent::applyUseModeMask()
{
    if (showAllKnobs) return;

    const int mode = (int) processor.apvts.getRawParameterValue ("src_mode")->load();
    const auto prof = sourceProfile (mode);

    auto hideK = [] (Knob& k) { k.slider.setVisible (false); k.label.setVisible (false); };
    auto hideC = [] (juce::Component& c) { c.setVisible (false); };

    if (! prof.voiceOnly)          // ことば・艶（アコギだけ）
    {
        hideK (consK);
        hideK (ringK);
    }
    if (! prof.breathOk)           // 息（アコギだけ・しゃべり）
        hideK (brK);
    if (! prof.pickOk)             // ピックおさえ（アコギだけ以外は音を通していない）
        hideK (pickK);
    if (! prof.pitchOk)            // ピッチ補正・ボイス変換・ハモリ（アコギだけ・声とギター）
    {
        for (auto* k : { &vcPitchK, &vcFormK, &jnMixK }) hideK (*k);
        for (auto* c : { (juce::Component*) &vcOnButton, (juce::Component*) &jnOnButton,
                         (juce::Component*) &atOnButton, (juce::Component*) &jnSoloButton,
                         (juce::Component*) &jnHarmBox,  (juce::Component*) &atKeyBox,
                         (juce::Component*) &atScaleBox, (juce::Component*) &atAmountSlider,
                         (juce::Component*) &atSpeedSlider, (juce::Component*) &ornSlider })
            hideC (*c);
    }
    if (! prof.spaceOk)            // ひびき・やまびこ（しゃべり）
    {
        for (auto* k : { &revMixK, &revSizeK, &delayK, &dlyMsK, &dlyFbK, &dlyHcK }) hideK (*k);
        for (auto* c : { (juce::Component*) &revTypeBox, (juce::Component*) &dlySyncBox,
                         (juce::Component*) &tapButton,  (juce::Component*) &bpmK.slider,
                         (juce::Component*) &bpmK.label })
            hideC (*c);
        lampDly.btn.setVisible (false);
    }
}

void VocalGzzioContent::styleButton (juce::TextButton& b)
{
    addAndMakeVisible (b);
}

// v1.4.0 analysis helpers: key label + a diatonic chord-progression suggestion.
// The voice is monophonic so we cannot detect real accompaniment chords; instead
// we offer well-worn progressions in the detected key (clearly labelled as such).
juce::String VocalGzzioContent::keyName (int tonic, bool isMinor)
{
    static const char* n[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    return juce::String (n[((tonic % 12) + 12) % 12])
         + (isMinor ? language->T ("\xe3\x83\x9e\xe3\x82\xa4\xe3\x83\x8a\xe3\x83\xbc", " minor")    // マイナー
                    : language->T ("\xe3\x83\xa1\xe3\x82\xb8\xe3\x83\xa3\xe3\x83\xbc", " major"));  // メジャー
}

juce::String VocalGzzioContent::suggestChords (int tonic, bool isMinor)
{
    static const char* n[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    auto deg = [&] (int semi, bool minorChord)
    {
        return juce::String (n[((tonic + semi) % 12 + 12) % 12]) + (minorChord ? "m" : "");
    };
    if (! isMinor)
        // I-V-vi-IV (the "royal road" is more JP-pop: IV-V-iii-vi). Offer the JP one.
        return deg (5,false) + "-" + deg (7,false) + "-" + deg (4,true) + "-" + deg (9,true)
             + language->T ("\x20\x28\xe7\x8e\x8b\xe9\x81\x93\xe9\x80\xb2\xe8\xa1\x8c\x29", " (classic progression)");   // (王道進行)
    else
        // vi-IV-I-V equivalent in minor: i-VI-III-VII (common JP minor loop)
        return deg (0,true) + "-" + deg (8,false) + "-" + deg (3,false) + "-" + deg (10,false);
}

// v1.4.0 TEMPO FIT: set delay time (dotted 1/8, the modern vocal default) and a
// short reverb size from the current BPM so echoes/tails don't smear fast songs.
void VocalGzzioContent::applyTempoFit()
{
    float bpm = processor.getHostBpm();
    if (bpm < 20.0f) bpm = processor.apvts.getRawParameterValue ("bpm")->load();
    bpm = juce::jlimit (50.0f, 300.0f, bpm);

    auto setP = [this] (const juce::String& id, float v)
    {
        if (auto* prm = processor.apvts.getParameter (id))
            prm->setValueNotifyingHost (processor.apvts.getParameterRange (id).convertTo0to1 (v));
    };

    const float quarterMs = 60000.0f / bpm;
    setP ("dly_sync", 3.0f);                                   // dotted 1/8 note value
    setP ("dly_ms",   juce::jlimit (60.0f, 900.0f, quarterMs * 0.75f));
    // faster tempo -> smaller room so the tail clears before the next phrase
    setP ("revsize",  juce::jlimit (18.0f, 60.0f, 90.0f - (bpm - 60.0f) * 0.22f));

    tempoFitMsg    = language->tempofit_done();
    tempoFitMsgTtl = 20 * 4;  // ~4 s at 20 Hz
    infoText       = tempoFitMsg;
    repaint();
}

juce::Font VocalGzzioContent::cfont (float h, bool bold) const
{
    return GzzioLnF::uiFont (h * fontScale, bold);
}

void VocalGzzioContent::setFontScale (float s)
{
    fontScale = juce::jmax (0.5f, s);
    sendLookAndFeelChange();
    resized();
    repaint();
}

void VocalGzzioContent::addKnob (Knob& k, const juce::String& paramID, const juce::String& text,
                                 const juce::String& tooltip, const juce::String& suffix)
{
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 18);
    // Value box is editable (double-click, or single-click via the mouse handler
    // installed below) so any parameter can be typed in directly.
    k.slider.setSliderSnapsToMousePosition (false);
    k.slider.setColour (juce::Slider::textBoxTextColourId, Palette::ink);
    k.slider.setColour (juce::Slider::textBoxOutlineColourId, Palette::panelLn);
    k.slider.setColour (juce::Slider::textBoxBackgroundColourId, Palette::track.withAlpha (0.35f));
    if (suffix.isNotEmpty())
        k.slider.setTextValueSuffix (" " + suffix);
    k.slider.setTooltip (tooltip);
    k.slider.getProperties().set ("juice", GzzioLnF::juiceFruitFor (paramID));  // v1.7.0 juice knob
    const int signalGroup = (paramID == "in_gain" || paramID == "denoise" || paramID == "gate" || paramID == "lowcut") ? 0
                          : (paramID == "mud" || paramID == "harsh" || paramID == "comp1" || paramID == "comp2" || paramID == "deess") ? 1 : 2;
    k.slider.getProperties().set ("signalGroup", signalGroup);

    // v2.8.0 ★ダブルクリックで初期値に戻す。
    // DAWのプラグインではほぼ共通の操作なのに、これまで効かなかった。
    // 「触ってみたけど元に戻せない」で手が止まるのがいちばん多いつまずき方
    // なので、全ツマミに入れる(数値を打ちたいときは下の数値ボックス)。
    if (auto* prm = processor.apvts.getParameter (paramID))
        k.slider.setDoubleClickReturnValue (true,
            (double) processor.apvts.getParameterRange (paramID)
                         .convertFrom0to1 (prm->getDefaultValue()));
    else if (paramID == "out_vol")
    {
        k.slider.setRange (0.0, 250.0, 1.0);
        k.slider.setDoubleClickReturnValue (true, 100.0);
        k.slider.setValue ((double) processor.getOutputVolumePct(), juce::dontSendNotification);
    }
    // v2.8.0: キーボードでも動かせるようにする(クリックしてから矢印キー)。
    // マウスが使いにくい人がまったく操作できない状態だった。
    k.slider.setWantsKeyboardFocus (true);
    k.slider.getProperties().set ("paramID", paramID);
    k.slider.onSelect = [this, &k]
    {
        if (lastTouchedKnob != &k)
        {
            Knob* prev = lastTouchedKnob;
            lastTouchedKnob = &k;
            if (prev != nullptr)
                repaintKnobInteraction (prev, false);
            repaintKnobInteraction (&k, true);
        }
        else if (isOverview() && ! overviewHelp.isEmpty())
        {
            repaint (overviewHelp);
        }
    };
    k.slider.onDragStart = [this, &k]
    {
        Knob* prev = lastTouchedKnob;
        activeDragKnob  = &k;
        lastTouchedKnob = &k;
        if (prev != nullptr && prev != &k)
            repaintKnobInteraction (prev, false);
        const auto tip = k.slider.getTooltip();
        if (tip.isNotEmpty())
        {
            overviewHint = tip;
            infoText     = tip;
            focusTipText = tip;
        }
        repaintKnobInteraction (&k, true);
    };
    k.slider.onDragEnd = [this, &k]
    {
        activeDragKnob = nullptr;
        repaintKnobInteraction (&k, false);
    };
    k.slider.onValueChange = [this, &k, paramID]
    {
        if (paramID == "out_vol")
        {
            const float v = (float) k.slider.getValue();
            if (std::abs (v - processor.getOutputVolumePct()) > 0.01f)
                processor.setOutputVolumePct (v);
        }
        if (activeDragKnob != nullptr)
            repaintKnobInteraction (&k, false);
        else if (isOverview() && lastTouchedKnob == &k)
            repaintKnobInteraction (&k, false);
    };

    addAndMakeVisible (k.slider);

    k.label.setText (text, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.getProperties().set ("fontH", 12.0);
    k.label.getProperties().set ("bold", true);
    k.label.setColour (juce::Label::textColourId, Palette::ink);
    k.label.setTooltip (tooltip);
    k.label.onTap = [this, &k]
    {
        Knob* prev = lastTouchedKnob;
        lastTouchedKnob = &k;
        if (prev != nullptr && prev != &k)
            repaintKnobInteraction (prev, false);
        const auto tip = k.slider.getTooltip();
        if (tip.isNotEmpty())
        {
            overviewHint = tip;
            infoText     = tip;
            focusTipText = tip;
        }
        repaintKnobInteraction (&k, true);
    };
    k.label.onDoubleTap = [&k]
    {
        if (k.slider.isDoubleClickReturnEnabled())
            k.slider.setValue (k.slider.getDoubleClickReturnValue(), juce::sendNotificationSync);
    };
    addAndMakeVisible (k.label);

    if (processor.apvts.getParameter (paramID) != nullptr)
        k.attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>
                       (processor.apvts, paramID, k.slider);
}

void VocalGzzioContent::openGamepadMapPopup (juce::Rectangle<int> anchorScreenBounds)
{
    auto panel = std::make_unique<GamepadMapPanel> (processor, language, curGamepadState.deviceName);
    launchManagedCallOut (std::move (panel), toLocalCallOutAnchor (anchorScreenBounds));
}

void VocalGzzioContent::executeGamepadAction (int actionId, bool pressed, bool wasPressed)
{
    auto setParamNorm = [this] (const char* id, float unnormVal)
    {
        if (auto* p = processor.apvts.getParameter (id))
            p->setValueNotifyingHost (processor.apvts.getParameterRange (id).convertTo0to1 (unnormVal));
    };

    const bool rising = (pressed && ! wasPressed);
    switch (actionId)
    {
        case VocalGzzioProcessor::gpaNone:
            break;
        case VocalGzzioProcessor::gpaCoughMute:
            if (rising) { processor.toggleCoughMute(); syncQuickAssistButtons(); repaint(); }
            break;
        case VocalGzzioProcessor::gpaHarmonyToggle:
            if (rising)
            {
                const bool curJn = processor.apvts.getRawParameterValue ("jn_on")->load() > 0.5f;
                setParamNorm ("jn_on", curJn ? 0.0f : 1.0f);
                if (! curJn && (int) processor.apvts.getRawParameterValue ("jn_harm")->load() == 0)
                    setParamNorm ("jn_harm", 1.0f);
                repaint();
            }
            break;
        case VocalGzzioProcessor::gpaChorusBoost:
            if (rising) { processor.setChorusBoostMode (! processor.getChorusBoostMode()); repaint (overviewHelp); }
            break;
        case VocalGzzioProcessor::gpaCompareDry:
            if (pressed != wasPressed) { processor.compareBypass.store (pressed); repaint(); }
            break;
        case VocalGzzioProcessor::gpaMonitorMute:
            if (rising) { processor.setMonitorMute (! processor.getMonitorMute()); syncQuickAssistButtons(); repaint(); }
            break;
        case VocalGzzioProcessor::gpaReverbToggle:
            if (rising)
            {
                const bool curRev = processor.apvts.getRawParameterValue ("revon")->load() > 0.5f;
                setParamNorm ("revon", curRev ? 0.0f : 1.0f);
                if (! curRev && processor.apvts.getRawParameterValue ("revmix")->load() < 1.0f)
                    setParamNorm ("revmix", 16.0f);
                repaint();
            }
            break;
        case VocalGzzioProcessor::gpaPitchToggle:
            if (rising)
            {
                const bool curAt = processor.apvts.getRawParameterValue ("at_on")->load() > 0.5f;
                setParamNorm ("at_on", curAt ? 0.0f : 1.0f);
                syncQuickAssistButtons();
                repaint();
            }
            break;
        case VocalGzzioProcessor::gpaSingSkillToggle:
            if (rising)
            {
                processor.applySingingSkillSuite (! processor.isSingingSkillSuiteActive(), 1, false);
                syncQuickAssistButtons();
                repaint();
            }
            break;
        case VocalGzzioProcessor::gpaSyncroomToggle:
            if (rising) { processor.setSyncroomLiveMode (! processor.getSyncroomLiveMode()); repaint(); }
            break;
        case VocalGzzioProcessor::gpaAutoMcCycle:
            if (rising) { processor.cycleAutoMcMode(); repaint(); }
            break;
        case VocalGzzioProcessor::gpaAmbientToggle:
            if (processor.getPadAmbientMomentary())
            {
                if (pressed != processor.getPadAmbientActive())
                {
                    processor.setPadAmbientActive (pressed);
                    overviewHint.clear();
                    repaint (overviewHelp);
                }
            }
            else if (rising)
            {
                processor.setPadAmbientActive (! processor.getPadAmbientActive());
                overviewHint.clear();
                repaint (overviewHelp);
            }
            break;
        case VocalGzzioProcessor::gpaRewriteDelay:
            if (rising) { processor.setPadRewriteDelayActive (! processor.getPadRewriteDelayActive()); overviewHint.clear(); repaint (overviewHelp); }
            break;
        case VocalGzzioProcessor::gpaPingPongDelay:
            if (rising) { processor.setPadPingPongActive (! processor.getPadPingPongActive()); overviewHint.clear(); repaint (overviewHelp); }
            break;
        case VocalGzzioProcessor::gpaNextPreset:
            if (rising)
            {
                if (overviewLayoutMode == 4)
                    applyReferenceMixPresetByIndex ((vividActiveRefMix + 1) % gzzio::kNumRefMixPresets, true);
                else
                {
                    const int nextId = (finishPresetBox.getSelectedId() % gzzio::kNumFinishPresets) + 1;
                    finishPresetBox.setSelectedId (nextId, juce::sendNotificationSync);
                    overviewHint.clear(); repaint (overviewHelp);
                }
            }
            break;
        case VocalGzzioProcessor::gpaPrevPreset:
            if (rising)
            {
                if (overviewLayoutMode == 4)
                    applyReferenceMixPresetByIndex ((vividActiveRefMix + gzzio::kNumRefMixPresets - 1) % gzzio::kNumRefMixPresets, true);
                else
                {
                    const int curId = juce::jmax (1, finishPresetBox.getSelectedId());
                    const int prevId = ((curId - 2 + gzzio::kNumFinishPresets) % gzzio::kNumFinishPresets) + 1;
                    finishPresetBox.setSelectedId (prevId, juce::sendNotificationSync);
                    overviewHint.clear(); repaint (overviewHelp);
                }
            }
            break;
        case VocalGzzioProcessor::gpaTargetPrev:
            if (rising) { processor.setPadTargetSlot ((processor.getPadTargetSlot() + 3) % 4); overviewHint.clear(); repaint (overviewHelp); }
            break;
        case VocalGzzioProcessor::gpaTargetNext:
            if (rising) { processor.setPadTargetSlot ((processor.getPadTargetSlot() + 1) % 4); overviewHint.clear(); repaint (overviewHelp); }
            break;
        case VocalGzzioProcessor::gpaL3OrbLock:
            if (rising)
            {
                processor.setPadL3Locked (! processor.getPadL3Locked());
                overviewHint.clear();
                repaint (overviewHelp);
                if (! argonPadRect.isEmpty()) repaint (argonPadRect);
            }
            break;
        case VocalGzzioProcessor::gpaLiveAiSing:
            if (rising)
            {
                if (auto* b = dynamic_cast<juce::Button*> (findChildWithID ("songSetup")))
                    if (b->onClick) b->onClick();
            }
            break;
        case VocalGzzioProcessor::gpaNoiseLearn:
            if (rising) { processor.requestDenoiseLearn(); repaint(); }
            break;
        case VocalGzzioProcessor::gpaVolUp:
            if (rising) { processor.setOutputVolumePct (juce::jlimit (0.0f, 200.0f, processor.getOutputVolumePct() + 5.0f)); repaint(); }
            break;
        case VocalGzzioProcessor::gpaVolDown:
            if (rising) { processor.setOutputVolumePct (juce::jlimit (0.0f, 200.0f, processor.getOutputVolumePct() - 5.0f)); repaint(); }
            break;
        default:
            break;
    }
}

void VocalGzzioContent::pollGamepadAndApply()
{
    gz::GamepadState gs;
    const bool ok = gamepadPoller.poll (gs);
    const bool wasConnected = curGamepadState.connected;
    curGamepadState = gs;
    if (! ok)
    {
        if (wasConnected)
        {
            if (processor.getPadAmbientMomentary() && processor.getPadAmbientActive())
                processor.setPadAmbientActive (false);
            prevGamepadState = gz::GamepadState{};
            repaint();
        }
        return;
    }
    if (! wasConnected)
    {
        showVividToast (language->T ("コントローラー接続完了 — 割当編集で好きな機能を自由に割り当てできます",
                                     "Controller Connected — Customize buttons anytime via Pad Map"),
                        juce::Colour (0xff10b981));
    }

    auto setParamNorm = [this] (const char* id, float unnormVal)
    {
        if (auto* p = processor.apvts.getParameter (id))
            p->setValueNotifyingHost (processor.apvts.getParameterRange (id).convertTo0to1 (unnormVal));
    };

    // 1. カスタマイズ可能な全11ボタンをユーザー割当マップ経由で実行！
    executeGamepadAction (processor.getGamepadSlotAction (VocalGzzioProcessor::gpL1),     gs.l1,       prevGamepadState.l1);
    executeGamepadAction (processor.getGamepadSlotAction (VocalGzzioProcessor::gpR1),     gs.r1,       prevGamepadState.r1);
    executeGamepadAction (processor.getGamepadSlotAction (VocalGzzioProcessor::gpL3),     gs.l3,       prevGamepadState.l3);
    executeGamepadAction (processor.getGamepadSlotAction (VocalGzzioProcessor::gpDUp),    gs.dUp,      prevGamepadState.dUp);
    executeGamepadAction (processor.getGamepadSlotAction (VocalGzzioProcessor::gpDRight), gs.dRight,   prevGamepadState.dRight);
    executeGamepadAction (processor.getGamepadSlotAction (VocalGzzioProcessor::gpDLeft),  gs.dLeft,    prevGamepadState.dLeft);
    executeGamepadAction (processor.getGamepadSlotAction (VocalGzzioProcessor::gpDDown),  gs.dDown,    prevGamepadState.dDown);
    executeGamepadAction (processor.getGamepadSlotAction (VocalGzzioProcessor::gpWest),   gs.btnWest,  prevGamepadState.btnWest);
    executeGamepadAction (processor.getGamepadSlotAction (VocalGzzioProcessor::gpNorth),  gs.btnNorth, prevGamepadState.btnNorth);
    executeGamepadAction (processor.getGamepadSlotAction (VocalGzzioProcessor::gpEast),   gs.btnEast,  prevGamepadState.btnEast);
    executeGamepadAction (processor.getGamepadSlotAction (VocalGzzioProcessor::gpSouth),  gs.btnSouth, prevGamepadState.btnSouth);

    // 2. L2 / R2 アナログトリガー（選択中ターゲットを連続コントロール）
    const int slot = processor.getPadTargetSlot();
    if (slot == 1)
    {
        const float wahTarget = juce::jlimit (0.0f, 1.0f, gs.r2 - gs.l2 * 0.65f);
        if (std::abs (wahTarget - processor.getPadWahAmount()) > 0.008f)
        {
            processor.setPadWahAmount (wahTarget);
            repaint (overviewHelp);
        }
    }
    else if (gs.l2 > 0.02f || gs.r2 > 0.02f)
    {
        const float delta = (gs.r2 - gs.l2);
        if (slot == 0)
            processor.setOutputVolumePct (juce::jlimit (0.0f, 200.0f, processor.getOutputVolumePct() + delta * 3.2f));
        else if (slot == 2)
        {
            const float curR = processor.apvts.getRawParameterValue ("revmix")->load();
            if (delta > 0.05f && processor.apvts.getRawParameterValue ("revon")->load() < 0.5f)
                setParamNorm ("revon", 1.0f);
            setParamNorm ("revmix", juce::jlimit (0.0f, 100.0f, curR + delta * 2.4f));
        }
        else if (slot == 3)
        {
            const float curH = processor.apvts.getRawParameterValue ("jn_mix")->load();
            if (delta > 0.05f && processor.apvts.getRawParameterValue ("jn_on")->load() < 0.5f)
                setParamNorm ("jn_on", 1.0f);
            setParamNorm ("jn_mix", juce::jlimit (0.0f, 100.0f, curH + delta * 2.4f));
        }
        repaint (overviewHelp);
    }

    // 3. 左スティック (3D質感パッド移動)
    if (! processor.getPadL3Locked() && (std::abs (gs.lx) > 0.02f || std::abs (gs.ly) > 0.02f))
    {
        argonOrbX = juce::jlimit (0.08f, 0.92f, argonOrbX + gs.lx * 0.032f);
        argonOrbY = juce::jlimit (0.08f, 0.92f, argonOrbY + gs.ly * 0.032f);
        setParamNorm ("argon_velvet", juce::jlimit (0.0f, 100.0f, (1.0f - argonOrbX) * 85.0f));
        setParamNorm ("argon_silk",   juce::jlimit (0.0f, 100.0f, argonOrbX * 88.0f));
        setParamNorm ("argon_focus",  juce::jlimit (0.0f, 100.0f, (1.0f - argonOrbY) * 86.0f));
        repaintArgonControls (false, false);
    }

    // 4. 右スティック（音色・仕上がりプリセット4方向ダイレクト選択）
    const float rMag = std::hypot (gs.rx, gs.ry);
    if (rMag > 0.62f)
    {
        const int zone = (std::abs (gs.rx) > std::abs (gs.ry))
                       ? (gs.rx > 0.0f ? 3 : 2)
                       : (gs.ry < 0.0f ? 1 : 5);
        if (zone != padRadialZone)
        {
            padRadialZone = zone;
            if (overviewLayoutMode == 4)
            {
                const int mixMap = (zone == 1) ? 0 : (zone == 2 ? 1 : (zone == 5 ? 2 : 4));
                applyReferenceMixPresetByIndex (mixMap, true);
            }
            else
            {
                finishPresetBox.setSelectedId (zone + 1, juce::sendNotificationSync);
                overviewHint.clear();
                repaint (overviewHelp);
            }
        }
    }
    else if (rMag < 0.30f)
    {
        padRadialZone = -1;
    }

    // 5. START長押し / SELECT長押し（誤爆防止の0.5s長押しで割当アクション発動）
    if (gs.start)
    {
        if (++padStartHoldTicks >= 12 && ! padStartTriggered)
        {
            padStartTriggered = true;
            executeGamepadAction (processor.getGamepadSlotAction (VocalGzzioProcessor::gpStart), true, false);
        }
    }
    else { padStartHoldTicks = 0; padStartTriggered = false; }

    if (gs.select)
    {
        if (++padSelectHoldTicks >= 12 && ! padSelectTriggered)
        {
            padSelectTriggered = true;
            executeGamepadAction (processor.getGamepadSlotAction (VocalGzzioProcessor::gpSelect), true, false);
        }
    }
    else { padSelectHoldTicks = 0; padSelectTriggered = false; }

    prevGamepadState = gs;
}

void VocalGzzioContent::debugPumpTimerTick()
{
    const juce::ScopedValueSetter<bool> sv (forceTimerTickInAudit, true);
    timerCallback();
}

void VocalGzzioContent::timerCallback()
{
    if (! gz::isTestDataIsolated() && (processor.isStandalone() || isShowing() || curGamepadState.connected))
        pollGamepadAndApply();
    #if JucePlugin_Build_Standalone
    if (processor.isStandalone())
    {
        static int s_standalonePollTick = 0;
        if (++s_standalonePollTick >= 10)
        {
            s_standalonePollTick = 0;
            if (auto* holder = juce::StandalonePluginHolder::getInstance())
            {
                juce::AudioDeviceManager::AudioDeviceSetup s;
                holder->deviceManager.getAudioDeviceSetup (s);
                juce::String curName;
                if (auto* cur = holder->deviceManager.getCurrentAudioDevice())
                    curName = cur->getName();
                const bool virtLoop = s.inputDeviceName.containsIgnoreCase ("VocalGzzio")
                                   || s.outputDeviceName.containsIgnoreCase ("VocalGzzio")
                                   || curName.containsIgnoreCase ("VocalGzzio");
                if (processor.isStandaloneVirtualLoopBlocked() != virtLoop)
                {
                    processor.setStandaloneVirtualLoopBlocked (virtLoop);
                    if (! virtLoop && processor.isStreamOutputWanted() && ! processor.getStreamOut().isRunning())
                        processor.ensureStandaloneVirtualDriverActive();
                }
            }
            if (auto* sfw = findParentComponentOfClass<juce::StandaloneFilterWindow>())
            {
                const juce::String optTxt = language->T ("⚙ 音声・入出力・モノラル設定", "Audio / Mono I/O");
                for (int c = 0; c < sfw->getNumChildComponents(); ++c)
                {
                    if (auto* tb = dynamic_cast<juce::TextButton*> (sfw->getChildComponent (c)))
                    {
                        if (tb->getButtonText() != optTxt)
                        {
                            tb->setButtonText (optTxt);
                            tb->setSize (198, juce::jmax (20, sfw->getTitleBarHeight() - 8));
                        }
                        break;
                    }
                }
            }
            auto& desk = juce::Desktop::getInstance();
            for (int i = desk.getNumComponents(); --i >= 0;)
            {
                if (auto* dw = dynamic_cast<juce::DialogWindow*> (desk.getComponent (i)))
                {
                    if (dw->getName() == "Audio/MIDI Settings" || dw->getName() == TRANS ("Audio/MIDI Settings"))
                    {
                        dw->exitModalState (0);
                        delete dw;
                        openStandaloneAudioSettings();
                        break;
                    }
                }
            }
        }
    }
   #endif

    if (processor.getLegacyVersionId() != lastAppliedLegacyVer
        || processor.getLegacyEcoGate() != lastAppliedLegacyEco)
    {
        applyLegacyVersion (processor.getLegacyVersionId(), true);
    }
    if (processor.getDawLiveEcoMode() != lastObservedEco)
    {
        lastObservedEco = processor.getDawLiveEcoMode();
        if (liteMode != lastObservedEco)
            setLiteMode (lastObservedEco);
    }
    if (! isOverview())
        syncQuickAssistButtons();

    // v5.7.0 Smart Sleep: ウィンドウ最小化・背面非表示・ミニバー切替中はUI描画＆マウス走査を完全休止（0% UI/GPU負荷）
    // ※ただし「うた自動」や「10秒おまかせ」実行中・完了直後は最小化中でも音作り適用が止まらないよう状態遷移のみ通す
    const bool autoBusyNow = forceTimerTickInAudit || (easyComboPhase != 0) || processor.isAutoSetupRunning() || (processor.getAutoSetupResult() == 100);
    if (! autoBusyNow)
    {
        if (! isShowing())
            return;
        if (auto* peer = getPeer())
            if (peer->isMinimised())
                return;
    }

    const auto curMousePos = juce::Desktop::getInstance().getMainMouseSource().getScreenPosition().roundToInt();
    const bool mouseMoved = (curMousePos != lastHoverMousePos);
    if (mouseMoved)
        lastHoverMousePos = curMousePos;

    auto safeRaw = [this] (const char* pid, float fallback = 0.0f) noexcept -> float
    {
        if (const auto* v = processor.apvts.getRawParameterValue (pid))
            return v->load (std::memory_order_relaxed);
        return fallback;
    };

    if (isOverview() && overviewLayoutMode == 4)
    {
        const juce::uint32 nowMs = juce::Time::getMillisecondCounter();
        const float inGainLin = processor.getInputLevel();
        const float inDbNow   = juce::Decibels::gainToDecibels (inGainLin, -60.0f);
        if (inGainLin > 0.002f)
        {
            vividWaveHist[(size_t) (vividWaveWritePos % 24)] = juce::jlimit (0.08f, 1.0f, (inDbNow + 48.0f) / 48.0f);
            ++vividWaveWritePos;
        }
        if (inGainLin > 0.96f && (nowMs - vividShakeStartMs) > 900)
            vividShakeStartMs = nowMs;

        const bool curAuto  = processor.isAutoSetupRunning() || (easyComboPhase != 0);
        const bool curLearn = processor.isDenoiseLearning();
        if (curAuto && ! vividPrevAutoRunning)   vividAutoStartMs  = nowMs;
        if (! curAuto && vividPrevAutoRunning)
        {
            vividAutoDoneMs = nowMs;
            showVividToast (language->T ("うた自動セットアップ完了 — あなたの声に合わせて最適化しました",
                                         "Auto Vocal Setup Complete"),
                            juce::Colour (0xff10b981));
        }
        if (curLearn && ! vividPrevNoiseLearning) vividLearnStartMs = nowMs;
        if (! curLearn && vividPrevNoiseLearning)
        {
            vividLearnDoneMs = nowMs;
            showVividToast (language->T ("環境ノイズ学習が完了しました", "Room Noise Profile Learned"),
                            juce::Colour (0xff10b981));
        }
        vividPrevAutoRunning   = curAuto;
        vividPrevNoiseLearning = curLearn;

        // スライドトグル＆選択枠イージング更新（静止時は再描画を起こさない省電力設計）
        bool animMoving = false;
        const bool targToggles[4] = {
            vividActiveScene == 0,
            vividActiveScene == 1,
            (safeRaw ("jn_on") > 0.5f) && (safeRaw ("mod_henshin", 1.0f) > 0.5f),
            processor.isStandalone() ? processor.getMonitorMute() : processor.compareBypass.load()
        };
        for (size_t ti = 0; ti < 4; ++ti)
        {
            const float want = targToggles[ti] ? 1.0f : 0.0f;
            if (std::abs (vividToggleAnim[ti] - want) > 0.01f)
            {
                vividToggleAnim[ti] += (want - vividToggleAnim[ti]) * 0.42f;
                if (std::abs (vividToggleAnim[ti] - want) <= 0.015f) vividToggleAnim[ti] = want;
                animMoving = true;
            }
        }
        const int animMixSlot = (vividActiveRefMix == 6) ? 5 : vividActiveRefMix;
        if (animMixSlot >= 0 && animMixSlot < 6 && ! vividRefMixPillRects[(size_t) animMixSlot].isEmpty())
        {
            const float wantX = (float) vividRefMixPillRects[(size_t) animMixSlot].getX();
            if (vividRefMixSlideX < 0.0f) vividRefMixSlideX = wantX;
            else if (std::abs (vividRefMixSlideX - wantX) > 0.6f)
            {
                vividRefMixSlideX += (wantX - vividRefMixSlideX) * 0.45f;
                if (std::abs (vividRefMixSlideX - wantX) <= 0.8f) vividRefMixSlideX = wantX;
                animMoving = true;
            }
        }
        if ((vividToastStartMs != 0 && (nowMs - vividToastStartMs) < 2500)
            || (vividRippleStartMs != 0 && (nowMs - vividRippleStartMs) < 320)
            || (vividShakeStartMs != 0 && (nowMs - vividShakeStartMs) < 480)
            || (vividAutoDoneMs != 0 && (nowMs - vividAutoDoneMs) < 1800)
            || (vividLearnDoneMs != 0 && (nowMs - vividLearnDoneMs) < 1800)
            || curAuto || curLearn || padStartHoldTicks > 0 || padSelectHoldTicks > 0)
        {
            animMoving = true;
        }

        const int inQ   = (int) std::round (inDbNow * 2.0f);
        const int outQ  = (int) std::round (juce::Decibels::gainToDecibels (processor.getOutputLevel(), -60.0f) * 2.0f);
        const int f0Q   = (int) std::round (processor.getSharedVocalF0Hz());
        const int lufsQ = (int) std::round (juce::jlimit (-70.0f, 12.0f, processor.getCarbonShortTermLufs()) * 2.0f);
        const int grQ   = (int) std::round ((std::abs (processor.getGainReductionDb()) + std::abs (processor.getCarbonDeEssGrDb())) * 2.0f);

        const int wahQ  = (int) std::round (processor.getPadWahAmount() * 100.0f);
        const int slotQ = processor.getPadTargetSlot();
        const int pDnQ  = (int) std::round (safeRaw ("denoise", 28.0f));
        const int pPrQ  = (int) std::round (safeRaw ("presence", 1.5f) * 10.0f);
        const int pWmQ  = (int) std::round (safeRaw ("drive", 15.0f) + safeRaw ("argon_velvet", 28.0f) - safeRaw ("argon_silk", 54.0f));
        const int pRvQ  = (int) std::round (safeRaw ("revmix", 24.0f));
        const int pVoQ  = (int) std::round (processor.getOutputVolumePct());
        const int vividFlags = (processor.getCoughMute() ? 1 : 0)
                             | (processor.getChorusBoostMode() ? 2 : 0)
                             | (processor.getPadAmbientActive() ? 4 : 0)
                             | (processor.getPadRewriteDelayActive() ? 8 : 0)
                             | (processor.getPadPingPongActive() ? 16 : 0)
                             | (processor.getMonitorMute() ? 32 : 0)
                             | ((safeRaw ("jn_on") > 0.5f) ? 64 : 0)
                             | (curLearn ? 128 : 0)
                             | (curAuto ? 256 : 0)
                             | (processor.getSyncroomLiveMode() ? 512 : 0)
                             | ((processor.getAutoMcMode() & 3) << 10)
                             | ((processor.getSyncroomGuardMode() & 7) << 12)
                             | (processor.getBnSpecialMode() ? 32768 : 0)
                             | ((processor.getUpstreamInputIssue() & 7) << 16);

        const int staticHash = (wahQ & 0x7f) ^ ((slotQ & 3) << 8) ^ (vividFlags << 10)
                             ^ (pDnQ * 37) ^ (pPrQ * 73) ^ (pWmQ * 109) ^ (pRvQ * 149) ^ (pVoQ * 193);
        const int meterHash  = ((inQ & 0xff) | ((outQ & 0xff) << 8) | ((lufsQ & 0xff) << 16) | ((grQ & 0x7f) << 24))
                             ^ (f0Q * 131)
                             ^ (processor.isAutoMcTalkActive() ? 0x40000 : 0)
                             ^ (processor.isSyncroomHowlGuardActive() ? 0x80000 : 0);

        if (animMoving || staticHash != lastVividLiveHash || themeMode == 2)
        {
            if (animMoving || staticHash != lastVividLiveHash || meterHash != lastVividMeterHash)
            {
                lastVividLiveHash  = staticHash;
                lastVividMeterHash = meterHash;
                repaint();
            }
        }
        else if (meterHash != lastVividMeterHash)
        {
            // v8.0.0 Dirty-Rect Scoped Singing Repaint:
            // 歌唱中は141万画素の画面全体を再描画せず、実際に動く計器3領域（入力波形・音響ステージ・出力LEDバー）のみを部分更新！
            lastVividMeterHash = meterHash;
            if (! vividWaveCapsuleRect.isEmpty())
                repaint (vividWaveCapsuleRect.expanded (4));
            if (! vividAcousticStageRect.isEmpty())
                repaint (vividAcousticStageRect.expanded (2));
            if (! vividWedgeRect.isEmpty())
                repaint (vividWedgeRect.expanded (4));
        }
    }
    else if (isOverview())
    {
        updateOverviewState();
        juce::String hint;
        if (mouseMoved)
        {
            auto& desk = juce::Desktop::getInstance();
            for (int s = 0; s < desk.getNumMouseSources() && hint.isEmpty(); ++s)
            {
                if (auto* src = desk.getMouseSource (s))
                {
                    if (auto* under = src->getComponentUnderMouse())
                    {
                        if (under == this) hint = overviewHelpAt (getLocalPoint (nullptr, src->getScreenPosition()).roundToInt());
                        if (isParentOf (under))
                            for (auto* c = under; c != nullptr && c != this && hint.isEmpty(); c = c->getParentComponent())
                                if (auto* client = dynamic_cast<juce::TooltipClient*> (c)) hint = client->getTooltip();
                    }
                }
            }
        }
        if (hint.isNotEmpty() && hint != overviewHint) { overviewHint = hint; repaint (overviewHelp); }
        {
            const int inQ   = (int) std::round (juce::Decibels::gainToDecibels (processor.getInputLevel(), -60.0f) * 2.0f);
            const int outQ  = (int) std::round (juce::Decibels::gainToDecibels (processor.getOutputLevel(), -60.0f) * 2.0f);
            const int grQ   = (int) std::round (processor.getGainReductionDb() * 2.0f);
            const int vQ    = (int) std::round (safeRaw ("argon_velvet", 28.0f));
            const int fQ    = (int) std::round (safeRaw ("argon_focus", 50.0f));
            const int hQ    = (int) std::round (safeRaw ("argon_halo", 40.0f));
            const int rMode = processor.getInputRouteMode();
            const int oMono = processor.getOutputMonoMode() ? 1 : 0;
            const int aCh   = processor.getAutoCenterChannel();
            const int exprM = processor.getVocalExprMode();
            const int mMute = processor.getMonitorMute() ? 1 : 0;
            const int pillBits = (rMode & 7) | (oMono << 3) | (aCh << 4) | (exprM << 6) | (mMute << 8);
            static int s_lastIoPillBits = -1;
            const int mHash = (inQ & 0xff) | ((outQ & 0xff) << 8) | ((grQ & 0xff) << 16)
                            | ((vQ ^ (fQ << 2) ^ (hQ << 4) ^ (pillBits << 6)) << 20);
            if (mHash != lastOutMeterHash)
            {
                lastOutMeterHash = mHash;
                if (pillBits != s_lastIoPillBits || overviewLayoutMode >= 2)
                {
                    s_lastIoPillBits = pillBits;
                    repaint (overviewOutput);
                }
                else
                {
                    // メーター変動のみの場合は左側のバー領域だけ再描画し、右側の2基の回転つまみ(inGainK/outVolK)の毎フレーム再描画負荷をゼロにする
                    repaint (overviewOutput.withWidth (juce::jmax (64, overviewOutput.getWidth() - 228)));
                }
            }
        }
        if (processor.isBgmPlaying() || processor.isWavRecording())
            repaint (stagePillRect);
        if (! jpopPolishPillRect.isEmpty() && processor.getJpopPolishMode() > 0 && processor.getInputLevel() > 0.002f)
            repaint (jpopPolishPillRect);
        if (! micSafuPillRect.isEmpty() && processor.getMicSafuMode() > 0 && processor.getInputLevel() > 0.002f)
            repaint (micSafuPillRect);
    }
    // v3.0「つぶさない」の数字は毎回変わるので、20Hz で描き直す。
    // ★これが無いと、OFF にした瞬間の数字が**消えずに残る**（実際に残った）。
    //   ボタン自体は自分で描き直すが、その隣の直描きの数字は誰も消してくれない。
    if (! isOverview() && ! crushReadArea.isEmpty()) repaint (crushReadArea);

    // v3.0-c 「音のとおり道」のミニメーター。値が動いたカードだけ描き直す。
    if (railView.isVisible()) pathRail.tick();

    // v3.1 §4「1つずつ」: カーソルが乗っているツマミの使いかたを、説明の箱に出す。
    //  ★ツールチップの吹き出しを待たずに読めるようにするための物。
    //   20Hz で「いま下にある部品」を見るだけなので、描き直しは変わった時だけ。
    if (focusMode)
    {
        juce::String want;
        if (mouseMoved)
        {
            auto& desk = juce::Desktop::getInstance();
            for (int s = 0; s < desk.getNumMouseSources() && want.isEmpty(); ++s)
            {
                if (auto* src = desk.getMouseSource (s))
                    if (auto* c = src->getComponentUnderMouse())
                        for (auto* p = c; p != nullptr && want.isEmpty(); p = p->getParentComponent())
                        {
                            if (p == this) break;
                            if (auto* sl = dynamic_cast<juce::Slider*> (p))
                                want = sl->getTooltip();
                        }
            }
        }
        if (want.isNotEmpty() && want != focusTipText) { focusTipText = want; repaint (focusTipArea); }
        //  「ぜんたい」の入出力メーターは動く物なので、その帯だけ描き直す。
        if (! focusMeterArea.isEmpty()) repaint (focusMeterArea);
    }

    // v2.1.0: A/BがMIDIスイッチ(プロセッサ側)で切り替わったらボタン表示と
    // プリセット表示を追随させる(自分で押したときもこの経路で更新される)
    if (lastAbDirty != processor.abUiDirty.load())
    {
        lastAbDirty = processor.abUiDirty.load();
        updateABButtons();
        refreshPresetDisplays();
    }

    // v2.6.0: ジー音が見つかったら、ツマミの名前をそのまま表示にする。
    // 「50Hz を消し中」と出れば、効いていることが目で分かる(数字は嘘をつかない)。
    {
        const int hz = processor.getHumHz();
        if (hz != humShownHz)
        {
            humShownHz = hz;
            humK.label.setText (hz == 50 ? language->hum_found50()
                              : hz == 60 ? language->hum_found60()
                                         : language->hum_label(),
                                juce::dontSendNotification);
        }
    }

    // v1.7.0 yuru-kawa: animate the juice knobs while dragging or singing (avoid 20Hz idle full-window repaints)
    if (juiceTheme() && ! effectiveLiteMode()
        && (juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown() || processor.getInputLevel() > 0.002f))
    {
        GzzioLnF::bumpJuicePhase (0.22f);
        for (auto* ch : getChildren())
            if (auto* sl = dynamic_cast<juce::Slider*> (ch))
                if (sl->isMouseButtonDown()) sl->repaint();
    }

    // v1.8.0: background theme state update (no periodic full-window repaint; static backdrop is cached)
    if (! effectiveLiteMode())
    {
        const bool jnOnNow = safeRaw ("jn_on") > 0.5f;
        themePainter.jnActive = jnOnNow;
    }
    syncQuickAssistButtons();

    const bool learning = processor.isDenoiseLearning();
    const auto learnTxtWant = learning ? language->T ("学習中…", "Learning…") : language->T ("ノイズを測る", "Learn noise");
    if (learnButton.getButtonText() != learnTxtWant)
    {
        learnButton.setButtonText (learnTxtWant);
        learnButton.setColour (juce::TextButton::buttonColourId,
                               learning ? Palette::yellow : Palette::green.withAlpha (0.18f));
        learnButton.setColour (juce::TextButton::textColourOffId,
                               learning ? Palette::bgTop : Palette::ink);
    }

    // ---- v2.10.0 学習の結果を出す／覚えている間は「もどす」を出す ----
    {
        const int res = processor.getDenoiseLearnResult();
        if (res != 0)
        {
            processor.clearDenoiseLearnResult();
            juce::String msg = res == 1 ? language->dnlearn_ok()
                             : res == 2 ? language->dnlearn_loud()
                                        : language->dnlearn_noisy();
            if (res == 1)
            {
                msg += language->T ("【AI識別: ", " [AI Pattern: ")
                     + processor.getDenoisePatternBadge (language->english)
                     + language->T ("】", "]");
                if (safeRaw ("mod_souji", 1.0f) < 0.5f
                    || safeRaw ("dn_on", 1.0f) < 0.5f)
                    msg += language->T (" ノイズ除去は切れています。使うときは処理を入れてください。", " Noise reduction is bypassed. Enable it when you want to use the learned profile.");
                else if (safeRaw ("denoise", 28.0f) < 0.5f)
                    msg += language->T (" 除去量は0%です。まず20〜40%に上げて聴き比べてください。", " The amount is 0%. Start at 20-40% and compare the sound.");
            }
            if (res != 1)
            {
                // どのくらい大きかったのかも添える(押し直す判断がつくように)
                msg += " (" + juce::String (processor.getDenoiseLearnLevelDb(), 0) + " dB)";
            }
            // 10秒おまかせの最中なら、いま出しても8秒後に上書きされる。取っておく。
            if (easyComboPhase != 0) dnLearnMsgPending = msg;
            else                   { infoText = msg; overviewHint = msg; dnMsgTicks = 100; }   // 5秒
            repaint();
        }
        if (dnMsgTicks > 0 && --dnMsgTicks == 0) repaint();

        const bool learned = processor.isDenoiseLearned()
            && (isOverview() || ! focusMode || focusModule == gz::ModuleChain::Souji);
        if (learned != dnClearButton.isVisible())
        {
            dnClearButton.setVisible (learned);
            resized();
            repaint();
        }
    }

    // v2.4.0 かんたんモードの10秒おまかせ: フェーズ1(しずかに)をここで進める
    if (easyComboPhase == 1)
    {
        ++easyComboTick;                                   // 20Hz
        if (easyComboTick == 10)                           // 0.5s 経過: ノイズ学習開始
            processor.requestDenoiseLearn();
        const int remainSec = juce::jmax (1, (40 - easyComboTick + 19) / 20);
        songSetupButton.setButtonText (language->combo_quiet() + juce::String (remainSec)
                                       + language->T ("\xe7\xa7\x92", " s"));
        songSetupButton.setColour (juce::TextButton::buttonColourId, Palette::ice);
        songSetupButton.setColour (juce::TextButton::textColourOffId, Palette::ink);
        if (easyComboTick >= 40)                           // 2.0s 経過: うた自動へ
        {
            easyComboPhase = 2;
            processor.requestAutoSetup (1);
        }
    }

    // AUTO SETUP: リアルタイム連続AI学習(ライブ追従) ＆ 従来カウントダウン方式の両対応
    if (processor.isAutoSetupRunning())
    {
        auto& runBtn = processor.getAutoSetupMode() == 1 ? songSetupButton : autoSetupButton;
        if (processor.isLiveAutoSetup())
        {
            if (processor.consumeLiveAutoPreviewReady())
            {
                processor.applyAutoSetup (true /*livePreview*/);
                syncArgonOrbFromParams();
                argonActiveTarget = -1;
            }
            const int elapsedSec = juce::jmax (1, (int) std::floor (processor.getAutoSetupElapsedSec()));
            runBtn.setButtonText (language->T ("● AI学習中 ", "● AI ") + juce::String (elapsedSec)
                                  + language->T ("秒 (押して確定)", "s (Lock)"));
            runBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xffe11d48));
            runBtn.setColour (juce::TextButton::textColourOffId, juce::Colours::white);
        }
        else
        {
            const int pct = (int) (processor.getAutoSetupProgress() * 100.0f);
            runBtn.setButtonText (language->autoset_run() + juce::String (100 - pct) + "%");
            runBtn.setColour (juce::TextButton::buttonColourId, Palette::yellow);
            runBtn.setColour (juce::TextButton::textColourOffId, Palette::readableOn (Palette::yellow));
        }
    }
    else
    {
        if (easyComboPhase == 2) easyComboPhase = 0;   // 10秒おまかせ完了
        const int res = processor.getAutoSetupResult();
        if (res == 100)                       // capture finished -> compute & apply now
        {
            processor.applyAutoSetup();
            syncArgonOrbFromParams();
            argonActiveTarget = -1;
            const int applied  = processor.getAutoSetupResult();
            const bool suggest = applied >= 100;           // sing: noisy room -> LEARN hint
            const int  base    = applied % 100;
            if (base >= 10)                                // sing result (10..12)
                autoSetupMsg = base == 10 ? language->autoset_sing_bright()
                             : base == 11 ? language->autoset_sing_warm()
                                          : language->autoset_sing_neutral();
            else                                           // talk result (0..2)
                autoSetupMsg = base == 0 ? language->autoset_done_bright()
                             : base == 1 ? language->autoset_done_warm()
                                         : language->autoset_done_neutral();
            // v2.12.0 判断の根拠(実測値) + v5.0 多次元声質プロファイル診断を添える
            autoSetupMsg += language->autoset_meas (processor.getAutoBrightDb(),
                                               juce::roundToInt (processor.getAutoSibPct()))
                          + processor.getAutoVoiceProfileSummary (language->english);
            if (suggest)
                autoSetupMsg += " " + language->autoset_learn_suggest();
            // v2.10.0 10秒おまかせは 0.5-2.0秒でノイズ床を自動学習している。
            // その結果(採用した/しなかった)をここで必ず伝える。黙って汚れた床が
            // 固定されるのが「急に痩せた・シャリついた」の正体だった。
            if (dnLearnMsgPending.isNotEmpty())
            {
                autoSetupMsg += " " + dnLearnMsgPending;
                dnLearnMsgPending.clear();
            }
            infoText = autoSetupMsg;          // surface it in the graph info strip too
            overviewHint = autoSetupMsg;
            // the auto result replaced whatever the presets had set, so show the
            // combos as unselected again (values live in the knobs now)
            processor.setUiStateProperty ("ui_voice_preset", 0);
            processor.setUiStateProperty ("ui_mic_preset",   0);
            processor.setUiStateProperty ("ui_eq_preset",    0);
            processor.setUiStateProperty ("finish_preset",   -1);
            finishPresetIndex = -1;

            // ★v3.0-c: 自分で選んだシーンがあるなら、その7つだけ**戻す**。
            //  うた自動は「声を測って作る」もので、
            //  弾き語りなのか・トーク配信なのか・バンドの中なのかは**測りようがない**。
            //  状況を知っているのは選んだ本人だけなので、そこはシーンが勝つ。
            //  （プルダウン3つは自動に上書きされたので選択を外す。これは今までどおり）
            if (sceneChosen)
            {
                applyScene();
                autoSetupMsg += " " + language->scene_kept (currentScene);
                overviewHint = autoSetupMsg;
            }
            refreshPresetDisplays();
        }
        if (autoSetupButton.getButtonText() != language->autoset_label())
        {
            autoSetupButton.setButtonText (language->autoset_label());
            autoSetupButton.setColour (juce::TextButton::buttonColourId, Palette::ice.withAlpha (0.18f));
            autoSetupButton.setColour (juce::TextButton::textColourOffId, Palette::ink);
        }
        if (easyComboPhase == 0)   // 10秒おまかせのカウントダウン表示を上書きしない
        {
            const auto songLblWant = advancedMode ? language->autoset_sing_label() : language->easy_sing_label();
            if (songSetupButton.getButtonText() != songLblWant)
            {
                songSetupButton.setButtonText (songLblWant);
                songSetupButton.setColour (juce::TextButton::buttonColourId, Palette::yellow);
                songSetupButton.setColour (juce::TextButton::textColourOffId, Palette::readableOn (Palette::yellow));
            }
        }
    }

    if (tempoFitMsgTtl > 0 && --tempoFitMsgTtl == 0)
        repaint();

    // KEY/SCALE scan progress + completion
    if (processor.isKeyScanRunning())
    {
        const int pct = (int) (processor.getKeyScanProgress() * 100.0f);
        keyScaleButton.setButtonText (language->keyscale_run() + juce::String (100 - pct) + "%");
        keyScaleButton.setColour (juce::TextButton::buttonColourId, Palette::yellow);
        keyScaleButton.setColour (juce::TextButton::textColourOffId, Palette::readableOn (Palette::yellow));
    }
    else
    {
        if (keyScaleButton.getButtonText() != language->keyscale_label())
        {
            // just finished (or idle): if a fresh capture exists, show the result
            int tonic; bool minor; float conf;
            if (processor.getKeyResult (tonic, minor, conf) && keyScaleMsg.isEmpty())
            {
                keyScaleMsg = language->keyscale_prefix() + keyName (tonic, minor)
                            + (conf < 0.55f ? language->keyscale_lowconf() : juce::String());
                infoText = keyScaleMsg;

                // v1.9.0: the user pressed "detect key" — auto-fill auto-tune's
                // key + scale (major/minor) from the result so it's ready to use.
                if (auto* pk = processor.apvts.getParameter ("at_key"))
                    pk->setValueNotifyingHost (pk->convertTo0to1 ((float) juce::jlimit (0, 11, tonic)));
                if (auto* ps = processor.apvts.getParameter ("at_scale"))
                    ps->setValueNotifyingHost (ps->convertTo0to1 ((float) (minor ? 2 : 1)));  // 2=Minor,1=Major
            }
            keyScaleButton.setButtonText (language->keyscale_label());
            keyScaleButton.setColour (juce::TextButton::buttonColourId, Palette::ice.withAlpha (0.18f));
            keyScaleButton.setColour (juce::TextButton::textColourOffId, Palette::ink);
        }
    }
    if (analyzeMsgTtl > 0) --analyzeMsgTtl;

    if (! isOverview() && ! updateNotice.isVisible())          // refresh the stream-loudness meter
        repaint (lvMeterArea.expanded (2));

    // keep Smart EQ on/off label + mode visibility in sync (EQ tab only)
    const auto seqWant = seqOnButton.getToggleState()
        ? juce::String::fromUTF8 ("\x45\x51\x20\x4f\x4e") : juce::String::fromUTF8 ("\x45\x51\x20\x4f\x46\x46");
    if (seqOnButton.getButtonText() != seqWant)
        seqOnButton.setButtonText (seqWant);

    if (currentTab == 0)
    {
        const bool manualNow = (seqModeBox.getSelectedId() == 2);
        if (seqF1K.slider.isVisible() != manualNow)   // mode changed elsewhere -> refresh
            updateSeqModeVisibility();
    }

    // v2.8.0: かんたんモードで見えないエフェクトが効いていないか監視する。
    // プリセット読み込み・A/B切替・MIDIスイッチ経由の変化もここで拾える。
    updateHiddenFxWarning();

    // v2.10.0 #75 使われ方: 0.5秒ごとに「いま効いている機能」を数えて秒を足す。
    // ★送信はしない。手元のファイルに貯めるだけ。
    // ★音声スレッドでは一切触らない（ここは画面の20Hzタイマー）。
    {
        const double nowMs = juce::Time::getMillisecondCounterHiRes();
        if (nowMs - lastUsageMs > 500.0)
        {
            const double dt = (lastUsageMs > 0.0) ? (nowMs - lastUsageMs) / 1000.0 : 0.5;
            lastUsageMs = nowMs;
            auto amt = [this] (const char* id) -> float
            {
                if (auto* v = processor.apvts.getRawParameterValue (id)) return v->load();
                return 0.0f;
            };
            auto on = [&amt] (const char* id) { return amt (id) > 0.5f; };
            struct U { const char* key; bool active; };
            const U list[] = {
                { "session",  on ("session") },
                { "prox",     amt ("prox_amt")  > 0.5f },
                { "hum",      amt ("hum_amt")   > 0.5f },
                { "cons",     amt ("cons_amt")  > 0.5f },
                { "orn",      amt ("orn_amt")   > 0.5f },
                { "autotune", on ("at_on") },
                { "voicefx",  on ("vc_on") },
                { "harmony",  on ("jn_on") },
                { "smarteq",  on ("seq_on") },
                { "reverb",   on ("revon") },
            };
            for (const auto& u : list)
                if (u.active) processor.usage().add (u.key, dt);
        }
    }

    // v2.9.0: セッションモードも同じ経路(プリセット/A/B/オートメーション)で
    // 変わりうるので、ここで見た目を追随させる。
    if (sessionButton.getToggleState() != lastSessionState)
    {
        applySessionLock();
        repaint();
    }
    // 追加遅延バッジは、値が変わったときだけ塗り直す(毎フレーム repaint しない)。
    {
        const int latNow = processor.addedLatencySamples();
        if (latNow != lastShownLatency)
        {
            lastShownLatency = latNow;
            repaint (latBadgeArea.expanded (2));
        }
    }
}

// v5.0: 第1軸「声質・発声・悩み補正」
// コンプ2段・アタック/リリース・自動音量揃え(ride)・動的共振おさえ(res)・子音(cons)・息(br)・艶(ring)・伸び(sus)・Argon 3軸を制御。
// すでに第3軸（曲調・ジャンル）や第2軸（マイク・環境）が選ばれている場合は、それらを消さずに直交合成する。
void VocalGzzioContent::applyVoicePreset (int id)
{
    auto setP = [this] (const juce::String& pid, float v)
    {
        if (auto* prm = processor.apvts.getParameter (pid))
            prm->setValueNotifyingHost (processor.apvts.getParameterRange (pid).convertTo0to1 (v));
    };

    const auto& v = gzzio::kVoicePresets[juce::jlimit (0, gzzio::kNumVoicePresets - 1, id - 1)];
    setP ("comp1",   v.c1);
    setP ("comp2",   v.c2);
    setP ("attack",  v.atk);
    setP ("release", v.rel);
    setP ("ride_amt", v.ride);
    setP ("res_amt",  v.res);
    // v8.3.0: 声質プリセット選択時にユーザーの「つぶさない(crush_on)」を勝手に上書きしない！

    const int eqId  = eqPresetBox.getSelectedId();
    const int micId = micBox.getSelectedId();
    if (eqId > 0 && eqId <= gzzio::kNumEqPresets)
    {
        const auto& e = gzzio::kEqPresets[eqId - 1];
        setP ("presence",     0.45f * v.pres   + 0.55f * e.pres);
        setP ("drive",        0.50f * v.drv    + 0.50f * e.drv);
        setP ("sustain",      0.55f * v.sus    + 0.45f * e.sus);
        setP ("cons_amt",     0.55f * v.cons   + 0.45f * e.cons);
        setP ("br_amt",       0.55f * v.br     + 0.45f * e.br);
        setP ("ring",         0.55f * v.ring   + 0.45f * e.ring);
        setP ("argon_velvet", 0.50f * v.velvet + 0.50f * e.velvet);
        setP ("argon_focus",  0.50f * v.focus  + 0.50f * e.focus);
        setP ("argon_silk",   0.50f * v.silk   + 0.50f * e.silk);
    }
    else
    {
        setP ("presence",     v.pres);
        setP ("drive",        v.drv);
        setP ("sustain",      v.sus);
        setP ("cons_amt",     v.cons);
        setP ("br_amt",       v.br);
        setP ("ring",         v.ring);
        setP ("argon_velvet", v.velvet);
        setP ("argon_focus",  v.focus);
        setP ("argon_silk",   v.silk);
    }

    if (micId > 0 && micId <= gzzio::kNumMicPresets)
    {
        const auto& m = gzzio::kMicPresets[micId - 1];
        setP ("deess", 0.50f * v.ds + 0.50f * m.ds);
    }
    else
    {
        setP ("deess", v.ds);
    }

    // v8.3.0: 声質プリセット選択で勝手にスマートEQや歌うま補正・語尾ビブラートをONにしない！
    syncArgonOrbFromParams();
    syncQuickAssistButtons();
}

// v5.0: 第2軸「マイク方式・設置・部屋環境補正」
// マイク固有の補正EQ (lowcut, mud, harsh, air)・ディエッサー基準値・近接効果補正(prox_amt)・ポップガード(pop_amt)を制御。
// すでに第3軸（曲調・ジャンル）や第1軸（声質・発声）が選ばれている場合は、それらと直交合成する。
void VocalGzzioContent::applyMicPreset (int id)
{
    auto setP = [this] (const juce::String& pid, float v)
    {
        if (auto* prm = processor.apvts.getParameter (pid))
            prm->setValueNotifyingHost (processor.apvts.getParameterRange (pid).convertTo0to1 (v));
    };

    const auto& m = gzzio::kMicPresets[juce::jlimit (0, gzzio::kNumMicPresets - 1, id - 1)];
    setP ("prox_amt", m.prox);
    setP ("pop_amt",  m.pop);

    const int eqId    = eqPresetBox.getSelectedId();
    const int voiceId = voiceBox.getSelectedId();
    if (eqId > 0 && eqId <= gzzio::kNumEqPresets)
    {
        const auto& e = gzzio::kEqPresets[eqId - 1];
        setP ("lowcut", juce::jlimit (60.0f, 180.0f, juce::jmax (m.lc, e.lc)));
        setP ("mud",    juce::jlimit (-12.0f, 0.0f, 0.55f * m.mud   + 0.55f * e.mud));
        setP ("harsh",  juce::jlimit (-12.0f, 0.0f, 0.55f * m.harsh + 0.55f * e.harsh));
        setP ("air",    juce::jlimit (0.0f,  10.0f, 0.45f * m.air   + 0.65f * e.air));
    }
    else
    {
        setP ("lowcut", m.lc);
        setP ("mud",    m.mud);
        setP ("harsh",  m.harsh);
        setP ("air",    m.air);
    }

    if (voiceId > 0 && voiceId <= gzzio::kNumVoicePresets)
    {
        const auto& v = gzzio::kVoicePresets[voiceId - 1];
        setP ("deess", 0.55f * m.ds + 0.45f * v.ds);
    }
    else
    {
        setP ("deess", m.ds);
    }
}

// v5.0: 第3軸「音楽ジャンル・サブジャンル・曲調レシピ」
// 曲調・オケ編成に合わせたEQトーン・Argon 4軸・子音・息・艶・伸びを制御。
// すでに第1軸（声質・発声）や第2軸（マイク・環境）が選ばれている場合は、それらの補正特性を活かしたまま直交合成する。
void VocalGzzioContent::applyEqPreset (int id)
{
    auto setP = [this] (const juce::String& pid, float v)
    {
        if (auto* prm = processor.apvts.getParameter (pid))
            prm->setValueNotifyingHost (processor.apvts.getParameterRange (pid).convertTo0to1 (v));
    };

    const int eqIdx = juce::jlimit (0, gzzio::kNumEqPresets - 1, id - 1);
    const auto& e   = gzzio::kEqPresets[eqIdx];
    const auto& sp  = gzzio::kEqSpacePresets[eqIdx];
    setP ("argon_halo", 0.0f);

    const int micId   = micBox.getSelectedId();
    const int voiceId = voiceBox.getSelectedId();

    if (micId > 0 && micId <= gzzio::kNumMicPresets)
    {
        const auto& m = gzzio::kMicPresets[micId - 1];
        setP ("lowcut", juce::jlimit (60.0f, 180.0f, juce::jmax (m.lc, e.lc)));
        setP ("mud",    juce::jlimit (-12.0f, 0.0f, 0.55f * m.mud   + 0.55f * e.mud));
        setP ("harsh",  juce::jlimit (-12.0f, 0.0f, 0.55f * m.harsh + 0.55f * e.harsh));
        setP ("air",    juce::jlimit (0.0f,  10.0f, 0.45f * m.air   + 0.65f * e.air));
    }
    else
    {
        setP ("lowcut", e.lc);
        setP ("mud",    e.mud);
        setP ("harsh",  e.harsh);
        setP ("air",    e.air);
    }

    if (voiceId > 0 && voiceId <= gzzio::kNumVoicePresets)
    {
        const auto& v = gzzio::kVoicePresets[voiceId - 1];
        setP ("presence",     0.45f * v.pres   + 0.55f * e.pres);
        setP ("drive",        0.50f * v.drv    + 0.50f * e.drv);
        setP ("sustain",      0.55f * v.sus    + 0.45f * e.sus);
        setP ("cons_amt",     0.55f * v.cons   + 0.45f * e.cons);
        setP ("br_amt",       0.55f * v.br     + 0.45f * e.br);
        setP ("ring",         0.55f * v.ring   + 0.45f * e.ring);
        setP ("argon_velvet", 0.50f * v.velvet + 0.50f * e.velvet);
        setP ("argon_focus",  0.50f * v.focus  + 0.50f * e.focus);
        setP ("argon_silk",   0.50f * v.silk   + 0.50f * e.silk);
    }
    else
    {
        setP ("presence",     e.pres);
        setP ("drive",        e.drv);
        setP ("sustain",      e.sus);
        setP ("cons_amt",     e.cons);
        setP ("br_amt",       e.br);
        setP ("ring",         e.ring);
        setP ("argon_velvet", e.velvet);
        setP ("argon_focus",  e.focus);
        setP ("argon_silk",   e.silk);
    }

    // v8.3.0: 曲調プリセットでもリバーブ(OFF/0%)・歌うま補正自動ONなし・足し算方式を徹底！
    if (! sceneChosen)
    {
        setP ("rev_type", (float) sp.revType);
        setP ("revsize",  sp.revSize);
        setP ("revmix",   0.0f);
        setP ("revon",    0.0f);
        setP ("duck",     0.0f);
        setP ("width",    0.0f);
        setP ("doubler",  0.0f);
        setP ("dbl_on",   0.0f);
        setP ("delay",    0.0f);
        setP ("dly_on",   0.0f);
        setP ("dly_ms",   sp.delayMs);
    }
    if (voiceId <= 0)
        setP ("ride_amt", sp.ride);
    setP ("emo_amt",  0.0f);
    setP ("lift_amt", 0.0f);

    syncArgonOrbFromParams();
    syncQuickAssistButtons();
}

// Scene owns: gate + space + output trim
void VocalGzzioContent::applyScene()
{
    auto setP = [this] (const juce::String& pid, float v)
    {
        if (auto* prm = processor.apvts.getParameter (pid))
            prm->setValueNotifyingHost (processor.apvts.getParameterRange (pid).convertTo0to1 (v));
    };

    // v8.3.0: シーン選択時もリバーブ強制ON・歌うま補正強制ON・「つぶさない」勝手切替を行わない（クリア明瞭＋足し算方式）
    switch (currentScene)
    {
        case 0: // 弾き語り：クリアな生声基調（リバーブはお好みで追加）
            setP ("gate", -72); setP ("makeup", 1.5f);
            setP ("rev_type", 2.0f); setP ("revsize", 36.0f); setP ("revmix", 0.0f); setP ("revon", 0.0f);
            setP ("duck", 0.0f); setP ("width", 0.0f); setP ("doubler", 0.0f); setP ("dbl_on", 0.0f);
            setP ("delay", 0.0f); setP ("dly_on", 0.0f); setP ("ride_amt", 24.0f);
            break;
        case 2: // バンド：分厚いオケに埋もれないクリア芯（リバーブはお好みで追加）
            setP ("gate", -64); setP ("makeup", 2.5f);
            setP ("rev_type", 2.0f); setP ("revsize", 32.0f); setP ("revmix", 0.0f); setP ("revon", 0.0f);
            setP ("duck", 0.0f); setP ("width", 0.0f); setP ("doubler", 0.0f); setP ("dbl_on", 0.0f);
            setP ("delay", 0.0f); setP ("dly_on", 0.0f); setP ("ride_amt", 32.0f);
            break;
        default: // トーク配信：残響完全OFFで言葉が最前列で聞き取りやすい配信仕様
            setP ("gate", -64); setP ("makeup", 2.5f);
            setP ("rev_type", 1.0f); setP ("revsize", 18.0f); setP ("revmix", 0.0f); setP ("revon", 0.0f);
            setP ("duck", 0.0f); setP ("width", 0.0f); setP ("doubler", 0.0f); setP ("dbl_on", 0.0f);
            setP ("delay", 0.0f); setP ("dly_on", 0.0f); setP ("ride_amt", 34.0f);
            break;
    }
    syncQuickAssistButtons();
}

void VocalGzzioContent::syncQuickAssistButtons() noexcept
{
    const bool skillOn = processor.isSingingSkillSuiteActive();
    if (singSkillBtn.getToggleState() != skillOn)
        singSkillBtn.setToggleState (skillOn, juce::dontSendNotification);

    const auto* atP = processor.apvts.getRawParameterValue ("at_on");
    const bool atOn = (atP != nullptr && atP->load() > 0.5f);
    if (quickPitchBtn.getToggleState() != atOn)
        quickPitchBtn.setToggleState (atOn, juce::dontSendNotification);

    const int safuMode = processor.getMicSafuMode();
    if (detailMicSafuBtn.getToggleState() != (safuMode > 0))
        detailMicSafuBtn.setToggleState (safuMode > 0, juce::dontSendNotification);
    detailMicSafuBtn.setColour (juce::TextButton::buttonOnColourId, safuMode == 2 ? Palette::salmon : Palette::green);
    const auto safuLbl = processor.getMicSafuModeName (language->english);
    if (detailMicSafuBtn.getButtonText() != safuLbl)
        detailMicSafuBtn.setButtonText (safuLbl);

    const bool mm = processor.getMonitorMute();
    if (detailMonMuteBtn.getToggleState() != mm)
        detailMonMuteBtn.setToggleState (mm, juce::dontSendNotification);
    const auto monLbl = mm ? language->T ("返しミュート", "Self-Mute")
                           : language->T ("返し音: ON", "Monitor: ON");
    if (detailMonMuteBtn.getButtonText() != monLbl)
        detailMonMuteBtn.setButtonText (monLbl);

    const bool cm = processor.getCoughMute();
    if (detailMuteBtn.getToggleState() != cm)
        detailMuteBtn.setToggleState (cm, juce::dontSendNotification);
    detailMuteBtn.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xffe11d48));
    detailMuteBtn.setColour (juce::TextButton::textColourOnId,   juce::Colours::white);
    const auto muteLbl = cm ? language->T ("🔇 消音中", "🔇 Muted")
                            : language->T ("🔇 ミュート", "🔇 Mute");
    if (detailMuteBtn.getButtonText() != muteLbl)
        detailMuteBtn.setButtonText (muteLbl);

    // v8.3.0: 詳細画面トップバーの「入出力 (モノ/ステレオ)」ラベルをリアルタイム同期表示
    const auto routeLbl = processor.getOutputMonoMode()
        ? language->T ("入出力:モノ", "I/O:Mono")
        : language->T ("入出力:ステレオ", "I/O:Stereo");
    if (routeButton.getButtonText() != routeLbl)
        routeButton.setButtonText (routeLbl);

    const bool lm = isLiteMode();
    if (detailLiteBtn.getToggleState() != lm)
        detailLiteBtn.setToggleState (lm, juce::dontSendNotification);
    detailLiteBtn.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
    detailLiteBtn.setColour (juce::TextButton::textColourOnId,   Palette::readableOn (Palette::yellow));
    const auto liteLbl = lm ? language->T ("⚡ 軽量ON", "⚡ Lite ON")
                            : language->T ("⚡ 軽量", "⚡ Lite");
    if (detailLiteBtn.getButtonText() != liteLbl)
        detailLiteBtn.setButtonText (liteLbl);

    const auto langLbl = juce::String::fromUTF8 (gz::i18n::shortBadge (getGlobalLanguageId()));
    if (globalLangBtn.getButtonText() != langLbl)
        globalLangBtn.setButtonText (langLbl);
}

void VocalGzzioContent::updateABButtons()
{
   #if VOCALGZZIO_TRIAL
    // A/B relies on state snapshots, which are unavailable in the trial edition.
    // Keep the restriction and its translated explanation together for every refresh.
    for (auto* button : { &abA, &abB, &abCopy })
    {
        button->setEnabled (false);
        button->setToggleState (false, juce::dontSendNotification);
        button->setTooltip (language->T ("A/B比較は製品版で利用できます", "A/B comparison is available in the full version."));
    }
    abCopy.setButtonText (juce::String ("A") + juce::String::fromUTF8 ("\xe2\x96\xb6") + "B");
   #else
    abA.setTooltip (language->T ("設定Aに切り替えます（2つの音作りを聴き比べられます）", "Switch to slot A (compare two different sound setups)"));
    abB.setTooltip (language->T ("設定Bに切り替えます（2つの音作りを聴き比べられます）", "Switch to slot B (compare two different sound setups)"));
    abCopy.setTooltip (language->T ("今のスロットの設定をもう一方のスロットへコピーします", "Copy the current slot's settings to the other slot"));
    const int cur = processor.getAbCurrent();   // v2.1.0: 状態はプロセッサが持つ
    abA.setToggleState (cur == 0, juce::dontSendNotification);
    abB.setToggleState (cur == 1, juce::dontSendNotification);
    abCopy.setButtonText (cur == 0
        ? juce::String ("A") + juce::String::fromUTF8 ("\xe2\x96\xb6") + "B"    // A▶B
        : juce::String ("B") + juce::String::fromUTF8 ("\xe2\x96\xb6") + "A");  // B▶A
   #endif
}

void VocalGzzioContent::savePreset()
{
    chooser = std::make_unique<juce::FileChooser> (language->T ("声の設定を保存", "Save voice settings"),
                  juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                      .getChildFile ("VocalGzzio.xml"),
                  "*.xml");
    juce::Component::SafePointer<VocalGzzioContent> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::saveMode
                          | juce::FileBrowserComponent::warnAboutOverwriting,
        [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr) return;
            auto f = fc.getResult();
            if (f != juce::File())
                if (auto xml = safe->processor.copyApvtsStateThreadSafe().createXml())
                    xml->writeTo (f);
        });
}

void VocalGzzioContent::loadPreset()
{
    chooser = std::make_unique<juce::FileChooser> (language->T ("声の設定を読み込む", "Load voice settings"),
                  juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                  "*.xml");
    juce::Component::SafePointer<VocalGzzioContent> safe (this);
    chooser->launchAsync (juce::FileBrowserComponent::openMode
                          | juce::FileBrowserComponent::canSelectFiles,
        [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr) return;
            auto f = fc.getResult();
            if (f.existsAsFile())
                if (auto xml = juce::XmlDocument::parse (f))
                    if (xml->hasTagName (safe->processor.copyApvtsStateThreadSafe().getType()))
                    {
                        safe->processor.replaceApvtsStateThreadSafe (juce::ValueTree::fromXml (*xml));
                        safe->refreshPresetDisplays();
                    }
        });
}

//==============================================================================
void VocalGzzioContent::paint (juce::Graphics& g)
{
    if (isOverview()) { paintOverview (g); return; }
    // v7.0.0: 『ゆるふわ』選択時は丸文字フォントを自動有効化（簡体字・繁体字・韓国語など日英以外はシステムフォントへ安全切替）
    GzzioLnF::setUseKawaiiFont ((juiceTheme() || (knobInnerArtOn && pastelTheme())) && getGlobalLanguageId() <= 1);

    // v1.7.0: themed backdrop first. Yuru-kawa paints its own static background
    // (mint gradient + bokeh + mascot); when it does, we skip the neutral one so
    // the header bar and cards still draw ON TOP. No theme -> neutral dark bg.
    if ((accessMode == 1 || accessMode == 3) || effectiveLiteMode() || ! themePainter.paint (g))
    {
        g.setGradientFill (juce::ColourGradient (Palette::bgTop, 0, 0,
                                                 Palette::bgBot, 0, (float) getHeight(), false));
        g.fillRect (getLocalBounds());

        // 装飾アートON時のみ宵祭ランタン光学ボケを加える（標準スタジオモード時はフラット＆クリーン）
        if (themeMode == 0 && knobInnerArtOn && (accessMode == 0 || accessMode == 2))
        {
            g.setGradientFill (juce::ColourGradient (Palette::green.withAlpha (0.06f),
                0.0f, (float) getHeight(), juce::Colours::transparentBlack,
                (float) getWidth() * 0.75f, 0.0f, false));
            g.fillRect (getLocalBounds());
            vg::horology_ui::HorologyGuillocheRenderer::drawAtmosphericLanternBokeh (
                g, getLocalBounds().toFloat(),
                juce::jlimit (0.15f, 1.0f, processor.getMasteringDensityDb() * 0.10f + 0.35f), 1);
        }
    }

    const int eraNow = processor.getActiveUiEra();
    const bool isV10 = (eraNow == 100 && ! showAllKnobs);
    const bool isV13 = (eraNow == 130 && ! showAllKnobs);

    // ---- header bar (72 px: taller row 1 for larger, legible combos) ----
    const int hdrH = isV10 ? 156 : (heroArea.isEmpty() ? juce::jmax (72, cleanArea.getY() - 8) : juce::jmax (72, heroArea.getY() - 8));
    auto hdr = getLocalBounds().withHeight (hdrH);
    g.setColour (Palette::panel);
    g.fillRect (hdr);
    g.setColour (juce::Colours::white.withAlpha (0.04f));       // top elevation highlight
    g.fillRect (hdr.withHeight (1));
    g.setColour (Palette::panelLn);
    g.fillRect (hdr.withY (hdr.getBottom() - 1).withHeight (1));

    if (isV10)
    {
        // 🕰️ 初代 v1.0.0 中央マスコット＆ブランドヘッダ (v1.0.0_ui.png 完全一致)
        const int cx = getWidth() / 2;
        if (mascot.isValid() || kawaiiMascot.isValid())
        {
            juce::Rectangle<float> badge ((float) cx - 22.0f, 3.0f, 44.0f, 44.0f);
            g.drawImage (mascot.isValid() ? mascot : kawaiiMascot,
                         badge, juce::RectanglePlacement::centred, false);
        }
        g.setColour (Palette::ink);
        g.setFont (GzzioLnF::uiFont (17.5f, true));
        g.drawText (language->title(), juce::Rectangle<int> (cx - 140, 44, 280, 18), juce::Justification::centred);
        g.setColour (Palette::inkSoft);
        g.setFont (GzzioLnF::uiFont (10.5f, false));
        g.drawText ("G'zzio / VOCAL CHANNEL STRIP", juce::Rectangle<int> (cx - 140, 59, 280, 13), juce::Justification::centred);

        const int legId = processor.getLegacyVersionId();
        const auto& vSpec = getLegacyVersionSpec (legId);
        detailVerBadgeRect = { 12, 12, 178, 32 };
        const auto vf = detailVerBadgeRect.toFloat();
        g.setColour (Palette::yellow.withAlpha (0.28f));
        g.fillRoundedRectangle (vf, 7.5f);
        g.setColour (Palette::yellowDk);
        g.drawRoundedRectangle (vf.reduced (0.6f), 7.5f, 1.4f);
        g.setColour (Palette::ink);
        const juce::String vLabel = juce::String::fromUTF8 ("🕰 ") + vSpec.verTag + juce::String::fromUTF8 (" ▼ ") + language->T ("世代再現", "Legacy");
        fitText (g, vLabel, detailVerBadgeRect.reduced (6, 2), juce::Justification::centred, 18.0f, true);

        detailReturnLatestRect = { 196, 12, 164, 32 };
        const auto rf = detailReturnLatestRect.toFloat();
        g.setColour (Palette::blue.withAlpha (0.22f));
        g.fillRoundedRectangle (rf, 7.5f);
        g.setColour (Palette::blue.withAlpha (0.90f));
        g.drawRoundedRectangle (rf.reduced (0.6f), 7.5f, 1.4f);
        g.setColour (Palette::ink);
        fitText (g, language->T ("↺ 最新画面へ戻す", "↺ Latest v6.2.0"),
                 detailReturnLatestRect.reduced (6, 2), juce::Justification::centred, 15.5f, true);
    }
    else
    {
        if ((! knobInnerArtOn || themeMode == 0) && eraNow >= 300)
        {
            const juce::Rectangle<float> mark (12.0f, 12.0f, 54.0f, 54.0f);
            const auto markCol = (! knobInnerArtOn && themeMode != 3) ? Palette::blue : Palette::yellow;
            if (! knobInnerArtOn)
            {
                g.setColour (markCol.withAlpha (0.15f));
                g.fillRoundedRectangle (mark, 10.0f);
                g.setColour (markCol.withAlpha (0.78f));
                g.drawRoundedRectangle (mark.reduced (0.6f), 10.0f, 1.2f);
                g.setColour (markCol);
            }
            else
            {
                g.setColour (markCol);
                g.fillRoundedRectangle (mark, 13.0f);
                g.setColour (Palette::bgBot);
            }
            const float heights[] = { 13.0f, 26.0f, 36.0f, 21.0f, 10.0f };
            for (int i = 0; i < 5; ++i)
                g.fillRoundedRectangle (mark.getX() + 11.5f + i * 6.8f,
                    mark.getCentreY() - heights[i] * 0.5f, 3.6f, heights[i], 1.8f);
        }
        else if (kawaiiMascot.isValid() || mascot.isValid())
        {
            juce::Rectangle<float> badge (10.0f, 8.0f, 60.0f, 60.0f);
            g.setColour (Palette::badge);
            g.fillRoundedRectangle (badge, 12.0f);
            g.setColour (Palette::panelLn);
            g.drawRoundedRectangle (badge.reduced (0.5f), 12.0f, 1.0f);
            const auto& mImg = (eraNow < 240 && themeMode != 1 && mascot.isValid()) ? mascot
                             : (kawaiiMascot.isValid() ? kawaiiMascot : mascot);
            g.drawImage (mImg, badge.reduced (3.0f), juce::RectanglePlacement::centred, false);
        }

        // v1.5.0 brand: butter title on navy (site palette), single clean pass
        // v5.0.0: 左上ブランド欄どこをクリックしても歴代バージョン切替が開き、バージョン文字も大きく(18.5px太字・高さ32px)表示
        g.setFont (GzzioLnF::uiFont (20.0f, true));
        {
            const juce::Rectangle<int> tr (76, 4, 172, 24);
            g.setColour (isV13 ? Palette::yellow : Palette::ink);
            g.drawText (language->title(), tr, juce::Justification::centredLeft);
        }

        g.setColour (Palette::accentOn (Palette::inkSoft, Palette::bgTop));
        g.setFont (GzzioLnF::uiFont (14.0f, false));
        g.drawText (isV13 ? juce::String ("G'zzio / VOCAL CHANNEL STRIP")
                          : language->T ("あなたの声を、主役に。", "Put your voice first."),
                    juce::Rectangle<int> (78, 27, 170, 17),
                    juce::Justification::centredLeft);
        {
            const int legId = processor.getLegacyVersionId();
            const bool isLeg = (legId > 0);
            const auto& vSpec = getLegacyVersionSpec (legId);
            detailVerBadgeRect     = isLeg ? juce::Rectangle<int> (76, 45, 108, 32) : juce::Rectangle<int> (76, 45, 170, 32);
            detailReturnLatestRect = isLeg ? juce::Rectangle<int> (188, 45, 58, 32) : juce::Rectangle<int>();
            const auto vf = detailVerBadgeRect.toFloat();
            const auto vCol = isLeg ? Palette::yellow : Palette::ice;
            g.setColour (isLeg ? vCol.withAlpha (0.28f) : vCol.withAlpha (0.16f));
            g.fillRoundedRectangle (vf, 7.5f);
            g.setColour (isLeg ? vCol.withAlpha (0.92f) : vCol.withAlpha (0.78f));
            g.drawRoundedRectangle (vf.reduced (0.6f), 7.5f, 1.4f);
            g.setColour (Palette::accentOn (isLeg ? vCol : Palette::ink, Palette::panel));
            const juce::String vLabel = isLeg
                ? (juce::String::fromUTF8 ("🕰 ") + vSpec.verTag + juce::String::fromUTF8 (" ▼"))
                : (juce::String ("v") + JucePlugin_VersionString + juce::String::fromUTF8 (" ▼ ") + language->T ("歴代切替", "Versions")
                  #if VOCALGZZIO_TRIAL
                   + language->T ("(体験)", "(TRIAL)")
                  #endif
                  );
            fitText (g, vLabel, detailVerBadgeRect.reduced (5, 2), juce::Justification::centred, 17.5f, true);

            if (isLeg)
            {
                const auto rf = detailReturnLatestRect.toFloat();
                g.setColour (Palette::ice.withAlpha (0.22f));
                g.fillRoundedRectangle (rf, 7.5f);
                g.setColour (Palette::ice.withAlpha (0.88f));
                g.drawRoundedRectangle (rf.reduced (0.6f), 7.5f, 1.3f);
                g.setColour (Palette::accentOn (Palette::ink, Palette::panel));
                fitText (g, language->T ("↺最新", "↺New"),
                         detailReturnLatestRect.reduced (4, 2), juce::Justification::centred, 14.5f, true);
            }
        }
    }

    // ---- v1.4.0 stream-loudness meter (header): low / good / hot zones ----
    // Practice for stream mic level: sitting in green = too quiet; aim for the
    // yellow "good" zone; brief red is fine, constant red clips. Maps RMS dB.
    if (! lvMeterArea.isEmpty() && ! updateNotice.isVisible())
    {
        auto lm = lvMeterArea;
        const int topH = juce::jmax (12, lm.getHeight() * 38 / 100);
        const int barH = juce::jmax (7,  lm.getHeight() * 22 / 100);
        // v2.0.0: どのモードでも背景に沈まない色へ(以前は淡色地でほぼ読めなかった)
        g.setColour (Palette::accentOn (Palette::inkSoft, Palette::bgTop));
        fitText (g, language->lv_label(), lm.removeFromTop (topH),
                 juce::Justification::centredLeft, 9.5f, true);

        auto bar = lm.removeFromTop (barH).toFloat().reduced (0.0f, 1.0f);
        // zone thresholds along the bar (relative): green .. yellow .. red
        const float gGood = 0.55f, gHot = 0.82f;
        g.setColour (Palette::green.withAlpha (0.30f));
        g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * gGood), 2.0f);
        g.setColour (Palette::yellow.withAlpha (0.34f));
        g.fillRoundedRectangle (bar.withX (bar.getX() + bar.getWidth() * gGood)
                                   .withWidth (bar.getWidth() * (gHot - gGood)), 2.0f);
        g.setColour (Palette::salmon.withAlpha (0.34f));
        g.fillRoundedRectangle (bar.withX (bar.getX() + bar.getWidth() * gHot)
                                   .withWidth (bar.getWidth() * (1.0f - gHot)), 2.0f);

        // current level marker (RMS dB -60..0 -> 0..1)
        const float rms = processor.getOutputRmsDb();
        const float t   = juce::jlimit (0.0f, 1.0f, (rms + 40.0f) / 40.0f);   // -40..0 dB usable span
        const float mx  = bar.getX() + t * bar.getWidth();
        const bool  clip = processor.getOutputLevel() > 0.98f;
        const juce::Colour zc = t < gGood ? Palette::green : t < gHot ? Palette::yellow : Palette::salmon;
        g.setColour (zc);
        g.fillRoundedRectangle (mx - 2.0f, bar.getY() - 1.0f, 4.0f, bar.getHeight() + 2.0f, 1.5f);

        // zone caption
        g.setColour (Palette::accentOn (Palette::inkSoft, Palette::bgTop));
        juce::String cap = clip ? juce::String::fromUTF8 ("\xe2\x9a\xa0 ") + language->lv_clip()
                          : t < gGood ? language->lv_low() : t < gHot ? language->lv_good() : language->lv_high();
        fitText (g, cap, lm, juce::Justification::centredLeft, 9.34f, false);
    }

    // ---- v1.5.0 hero band: title + hint / latest auto-setup result ----
    if (! heroArea.isEmpty())
    {
        auto r = heroArea.toFloat();
        const float heroA = (! knobInnerArtOn || accessMode == 1 || accessMode == 3) ? 0.98f
                          : oceanStarTheme() ? 0.52f
                          : (themeMode == 2 || themeMode == 4 || themeMode == 5 || themeMode == 6) ? 0.82f
                          : 0.94f;
        const float heroRad = knobInnerArtOn ? 14.0f : 10.0f;
        g.setColour ((! knobInnerArtOn ? Palette::panel : Palette::panel2).withMultipliedAlpha (heroA));
        g.fillRoundedRectangle (r, heroRad);
        g.setColour (! knobInnerArtOn ? Palette::panelLn
                   : (oceanStarTheme() && (accessMode == 0 || accessMode == 2) ? Palette::metalMid.withAlpha (0.78f) : Palette::yellow.withAlpha (0.55f)));
        g.drawRoundedRectangle (r.reduced (0.5f), heroRad, knobInnerArtOn ? 1.4f : 1.0f);
        // v2.0.0: 明るいモードでは黄がクリーム地に溶けていたので読める濃さへ寄せる
        g.setColour (Palette::accentOn (Palette::yellow, Palette::panel2));
        // v2.12.0: 118px 固定の見出しで「おまか…」になっていた。fitText で受ける。
        // 詳細画面 (!heroBig) では左端の席に「総合画面 (overviewReturn)」ボタンが居るので、
        // その後ろに「おまかせ設定」を重ね描きしない（heroBig のときだけ見出しを描く）。
        if (heroBig && ! heroTitleArea.isEmpty())
            fitText (g, language->hero_title(), heroTitleArea,
                     juce::Justification::centredLeft, 20.0f, true);
        g.setColour (autoSetupMsg.isNotEmpty() ? Palette::ink : Palette::inkSoft);
        g.setFont (cfont (heroBig ? 14.0f : 12.5f, autoSetupMsg.isNotEmpty()));
        // かんたんモードは中央の大ボタンの右側へ、結果/ヒントを描く
        // v2.9.0: 右端はセッション席(バッジの左)で止める。以前は帯の右端まで
        // 描いていたので、そのままだとバッジの下へ潜り込む。
        const int msgX = heroBig ? songSetupButton.getRight() + 18
                                 : songSetupButton.getRight() + 14;
        const int msgR = (srcModeBox.isVisible() && ! srcModeLabelArea.isEmpty())
                            ? srcModeLabelArea.getX() - 12
                            : (checkupButton.isVisible() ? checkupButton.getX() - 12
                                                         : latBadgeArea.getX() - 12);
        if (msgR > msgX + 40)
        {
            const juce::String hoverBanner = (hoveredRailModule >= 0 && advancedMode && ! focusMode)
                                                 ? getRailHoverBannerForTest() : juce::String();
            if (hoverBanner.isNotEmpty())
            {
                g.setColour (Palette::accentOn (Palette::yellow, Palette::panel2));
                g.setFont (GzzioLnF::uiFont (14.0f, true));
                g.drawFittedText (hoverBanner,
                                  juce::Rectangle<int> (msgX, heroArea.getY() + 1, msgR - msgX, heroArea.getHeight() - 2),
                                  juce::Justification::centredLeft, 2, 0.88f);
            }
            else
            {
                const bool emphMsg = autoSetupMsg.isNotEmpty();
                g.setColour (autoSetupMsg.isNotEmpty() ? Palette::ink : Palette::inkSoft);
                fitText (g, autoSetupMsg.isNotEmpty() ? autoSetupMsg
                            : heroBig ? language->easy_go_hint() : language->hero_hint(),
                         juce::Rectangle<int> (msgX, heroArea.getY(),
                                               msgR - msgX, heroArea.getHeight()),
                         juce::Justification::centredLeft,
                         heroBig ? 14.0f : 12.8f, emphMsg);
            }
        }

        // ---- v2.9.0 追加遅延バッジ（クリックで歴代バージョン呼び出し・世代タイムマシンも開ける） ----
        // 「ゼロ遅延」は宣伝文句ではなく測った数字だ、というのが製品の芯なので、
        // いま何サンプル足しているかを常に出す。0なら緑、足していたら黄。
        {
            const int  lat    = processor.addedLatencySamples();
            const double sr   = processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 48000.0;
            const bool  zero  = (lat <= 0);
            const int   legId = processor.getLegacyVersionId();
            const bool  isLeg = (legId > 0);
            const auto& vSpec = getLegacyVersionSpec (legId);
            auto br = latBadgeArea.toFloat();
            const auto bCol = isLeg ? Palette::yellow : (zero ? Palette::green : Palette::yellow);
            g.setColour (bCol.withAlpha (isLeg ? 0.22f : 0.16f));
            g.fillRoundedRectangle (br, 8.0f);
            g.setColour (bCol.withAlpha (0.78f));
            g.drawRoundedRectangle (br.reduced (0.6f), 8.0f, 1.2f);
            // ★メンバをそのまま removeFromTop すると毎回の再描画で領域が縮む。
            //   かならずコピーを削る。
            auto badge = latBadgeArea.reduced (2, 1);
            g.setColour (isLeg ? Palette::accentOn (Palette::yellow, Palette::panel2) : Palette::inkSoft);
            const juce::String topTxt = isLeg
                ? (juce::String::fromUTF8 ("🕰 ") + vSpec.verTag + juce::String::fromUTF8 (" ▼"))
                : (language->lat_badge_label() + juce::String::fromUTF8 (" ▼"));
            fitText (g, topTxt, badge.removeFromTop (15),
                     juce::Justification::centred, 10.5f, isLeg);
            g.setColour (Palette::accentOn (zero ? Palette::green : Palette::yellow, Palette::panel2));
            const juce::String botTxt = (isLeg && processor.getLegacyEcoGate() ? language->T ("省負荷 ", "ECO ") : juce::String())
                + "+" + juce::String (lat * 1000.0 / sr, 1) + " ms";
            fitText (g, botTxt, badge, juce::Justification::centred, heroBig ? 16.0f : 13.5f, true);
        }
    }

    auto drawPanel = [&g, this] (juce::Rectangle<int> area, const juce::String& title)
    {
        if (area.isEmpty()) return;      // v2.4.0 かんたんモードで使わないパネル
        auto r = area.toFloat();
        const float panelA = (! knobInnerArtOn || accessMode == 1 || accessMode == 3) ? 0.98f
                           : oceanStarTheme() ? 0.42f
                           : (themeMode == 2 || themeMode == 4 || themeMode == 5 || themeMode == 6) ? 0.78f
                           : (themeMode == 9 ? 0.90f : 1.0f);
        const float pRad = knobInnerArtOn ? 14.0f : 10.0f;
        if (knobInnerArtOn && oceanStarTheme() && (accessMode == 0 || accessMode == 2))
        {
            g.setGradientFill (juce::ColourGradient (Palette::panel.withMultipliedAlpha (panelA), r.getX(), r.getY(),
                                                     Palette::mirrorBot.withMultipliedAlpha (panelA * 0.92f), r.getX(), r.getBottom(), false));
            g.fillRoundedRectangle (r, pRad);

            // 詳細画面でも各パネル内部に世界観モチーフを描く
            {
                juce::Graphics::ScopedSaveState ss (g);
                juce::Path clipP;
                clipP.addRoundedRectangle (r.reduced (1.0f), 13.0f);
                g.reduceClipRegion (clipP);
                if (themeMode == 15)
                {
                    ThemePainter::drawCausticWaveMesh (g, r, juce::Colour (0xff80ffdb), 0.14f, 3);
                    ThemePainter::drawWaterDroplet (g, r.getRight() - 18.0f, r.getY() + 14.0f, 3.8f, juce::Colour (0xff00f5d4), 0.85f);
                }
                else if (themeMode == 17)
                {
                    ThemePainter::drawMapleLeaf (g, r.getRight() - 20.0f, r.getY() + 14.0f, 6.2f, 0.45f,
                                                 juce::Colour (0xffef4444), 0.72f);
                    ThemePainter::drawSnowCrystal (g, r.getRight() - 36.0f, r.getY() + 15.0f, 5.0f, 0.25f,
                                                   juce::Colour (0xffe0f2fe), 0.78f);
                }
            }
            g.setColour (Palette::metalHi.withAlpha (0.42f));
            g.drawRoundedRectangle (r.reduced (3.4f), 11.5f, 1.0f);
            g.setColour (Palette::metalMid.withAlpha (0.78f));
            g.drawRoundedRectangle (r.reduced (0.5f), pRad, 1.35f);
        }
        else if (knobInnerArtOn && liverTheme() && (accessMode == 0 || accessMode == 2))
        {
            g.setGradientFill (juce::ColourGradient (Palette::panel.withMultipliedAlpha (0.92f), r.getX(), r.getY(),
                                                     Palette::mirrorBot.withMultipliedAlpha (0.94f), r.getX(), r.getBottom(), false));
            g.fillRoundedRectangle (r, pRad);
            g.setColour (Palette::metalHi.withAlpha (0.55f));
            g.drawRoundedRectangle (r.reduced (3.2f), 11.5f, 1.0f);
            g.setColour (Palette::metalMid.withAlpha (0.85f));
            g.drawRoundedRectangle (r.reduced (0.5f), pRad, 1.4f);
        }
        else
        {
            const bool lightCard = Palette::panel.getPerceivedBrightness() > 0.55f;
            if (! effectiveLiteMode() && accessMode != 3)
            {
                g.setColour (lightCard ? Palette::panelLn.withAlpha (0.18f) : juce::Colours::black.withAlpha (0.26f));
                g.fillRoundedRectangle (r.translated (0.0f, 2.0f), pRad);
                g.setGradientFill (juce::ColourGradient (
                    Palette::panel.brighter (lightCard ? 0.01f : 0.022f).withMultipliedAlpha (panelA), r.getX(), r.getY(),
                    Palette::panel.darker   (lightCard ? 0.02f : 0.028f).withMultipliedAlpha (panelA), r.getX(), r.getBottom(), false));
            }
            else
            {
                g.setColour (Palette::panel.withMultipliedAlpha (panelA));
            }
            g.fillRoundedRectangle (r, pRad);
            if (accessMode == 0 || accessMode == 2)
            {
                g.setColour (juce::Colours::white.withAlpha (lightCard ? 0.50f : 0.045f)); // top elevation highlight
                g.fillRect (r.reduced (10.0f, 0.0f).withHeight (1.0f).translated (0.0f, 1.0f));
            }
            g.setColour ((accessMode == 1) ? Palette::yellow : Palette::panelLn);
            g.drawRoundedRectangle (r.reduced (0.5f), pRad, (accessMode == 1) ? 2.2f : 1.0f);
        }
        if (title.isNotEmpty())
        {
            g.setColour (knobInnerArtOn ? Palette::yellow : Palette::blue);   // clean studio section chip
            g.fillRoundedRectangle ((float) area.getX() + 14.0f, (float) area.getY() + 8.0f,
                                    3.5f, 13.0f, 1.75f);
            g.setColour (Palette::ink);
            fitText (g, title, area.withTrimmedLeft (24).withWidth (164).withHeight (22).translated (0, 3),
                     juce::Justification::centredLeft, 13.5f, true);
        }
    };
    // v2.10.0 音源モードの見出し（コンボの左に置く。どちらのモードでも出す）
    if (! srcModeLabelArea.isEmpty() && srcModeBox.isVisible())
    {
        g.setColour (Palette::ink.withAlpha (0.75f));
        fitText (g, language->src_label(), srcModeLabelArea,
                 juce::Justification::centredRight, 13.0f, true);   // v2.12.0「音の…」対策
    }

    // ---- v3.1 §4「1つずつ」の中央 ----
    if (focusMode && ! focusHeadArea.isEmpty())
    {
        auto sc2 = [this] (float v) { return v * fontScale; };
        // 見出し: 番号（実際の順）＋ 名前
        {
            g.setColour (Palette::ink);
            //  番号は「いま実際に何番目を通るか」。列のカードと同じ数字にする。
            const juce::String num = focusModule == 8 ? language->end_in_mark()
                                   : focusModule == 9 ? language->end_out_mark()
                                   : juce::String (pathRail.displayPosOf (focusModule) + 1);
            const auto bigF = cfont (26.0f, true);
            g.setFont (bigF);
            const int numW = juce::GlyphArrangement::getStringWidthInt (bigF, num) + 16;
            auto nameArea = focusHeadArea.withTrimmedLeft (numW).withHeight ((int) sc2 (34));
            //  番号は名前と同じ行に、同じ高さでそろえる（下にずれて見えていた）
            g.drawText (num, focusHeadArea.withWidth (numW).withHeight (nameArea.getHeight()),
                        juce::Justification::centredLeft);
            const juce::String nm = focusModule == 8 ? language->end_in_name()
                                  : focusModule == 9 ? language->end_out_name()
                                  : juce::String::fromUTF8 (language->english
                                        ? gz::ModuleChain::enName (focusModule)
                                        : gz::ModuleChain::jpName (focusModule));
            g.drawText (nm, nameArea, juce::Justification::centredLeft);
            g.setColour (Palette::inkSoft);
            g.setFont (cfont (17.0f));
            const juce::String nt = focusModule == 8 ? language->end_in_note()
                                  : focusModule == 9 ? language->end_out_note()
                                  : juce::String::fromUTF8 (language->english
                                        ? gz::ModuleChain::enNote (focusModule)
                                        : gz::ModuleChain::jpNote (focusModule));
            g.drawText (nt, focusHeadArea.withTrimmedLeft (numW).withTop (nameArea.getBottom()),
                        juce::Justification::topLeft);
        }
        // 説明の箱（ツマミに乗ると、その使いかたが出る）。席が無いときは出さない。
        if (! focusTipArea.isEmpty())
        {
            const auto r = focusTipArea.toFloat();
            g.setColour (Palette::panel2.withAlpha (0.9f));
            g.fillRoundedRectangle (r, 12.0f);
            g.setColour (Palette::panelLn);
            g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);
            const auto body = focusTipArea.reduced ((int) sc2 (14), (int) sc2 (10));
            const bool has = focusTipText.isNotEmpty();
            g.setColour (has ? Palette::ink : Palette::inkSoft.withAlpha (0.75f));
            g.setFont (cfont (has ? 17.0f : 15.0f));
            // ★日本語は drawFittedText では折れない。カードと同じ自前の折り返しを使う。
            const auto f = cfont (has ? 17.0f : 15.0f);
            const int lh = (int) sc2 (22);
            //  ★箱に入る行数までしか折らない。4行で折ってから2行しか描けない箱に
            //   入れると、はみ出した行が下の物に重なる（実際そうなった）。
            const int maxRows = juce::jmax (1, body.getHeight() / lh);
            //  入/出はスイッチが無い。なぜ無いのかを、何にも触れていないときに言う。
            const juce::String idle = focusModule >= 8 ? language->end_why() : language->focus_hint();
            const auto rows = railGeom::wrapJa (f, has ? focusTipText : idle,
                                                body.getWidth(), maxRows);
            for (int i = 0; i < rows.size(); ++i)
                g.drawText (rows[i], body.withTop (body.getY() + i * lh).withHeight (lh),
                            juce::Justification::centredLeft);
        }
        // ---- 右1/4「ぜんたい」----
        if (! focusSideArea.isEmpty())
        {
            const auto r = focusSideArea.toFloat();
            g.setColour (Palette::panel.withMultipliedAlpha (themeMode == 2 ? 0.72f : 1.0f));
            g.fillRoundedRectangle (r, 14.0f);
            g.setColour (Palette::panelLn);
            g.drawRoundedRectangle (r.reduced (0.5f), 14.0f, 1.2f);

            auto inner = focusSideArea.reduced ((int) sc2 (14), (int) sc2 (12));
            g.setColour (Palette::ink);
            g.setFont (cfont (20.0f, true));
            g.drawText (language->side_title(), inner.withHeight ((int) sc2 (26)),
                        juce::Justification::centredLeft);

            // 入出力メーター。案A の「マイクの音 / 出ていく音」。
            //  ★数字ではなく帯で出す。ここは「出ているか / 割れていないか」を
            //   横目で見る所なので、読む物にしない。
            if (! focusMeterArea.isEmpty())
            {
                auto m = focusMeterArea;
                const int lh = (int) sc2 (20), bh2 = (int) sc2 (14);
                auto bar = [&] (const juce::String& name, float lvl)
                {
                    g.setColour (Palette::inkSoft);
                    g.setFont (cfont (15.0f));
                    g.drawText (name, m.removeFromTop (lh), juce::Justification::centredLeft);
                    auto b = m.removeFromTop (bh2).toFloat();
                    g.setColour (Palette::track.withAlpha (0.8f));
                    g.fillRoundedRectangle (b, 7.0f);
                    //  -60dB を左端、0dB を右端。人の耳に近い出かたにする。
                    const float db = juce::Decibels::gainToDecibels (lvl, -60.0f);
                    const float t  = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
                    if (t > 0.001f)
                    {
                        g.setColour (db > -1.0f ? Palette::salmon : Palette::green);
                        g.fillRoundedRectangle (b.withWidth (juce::jmax (7.0f, b.getWidth() * t)), 7.0f);
                    }
                    m.removeFromTop ((int) sc2 (8));
                };
                bar (language->side_in(),  processor.getInputLevel());
                bar (language->side_out(), processor.getOutputLevel());
            }

            // 文字/画面の大きさ。スライダーは子コンポーネントなので、ここは見出しだけ。
            auto labelFor = [&] (const juce::Rectangle<int>& sl, const juce::String& nm, double v)
            {
                auto lr = juce::Rectangle<int> (inner.getX(), sl.getY() - (int) sc2 (24),
                                                inner.getWidth(), (int) sc2 (24));
                g.setColour (Palette::ink);
                g.setFont (cfont (17.0f, true));
                g.drawText (nm, lr, juce::Justification::centredLeft);
                g.setColour (Palette::inkSoft);
                g.drawText (juce::String (juce::roundToInt (v * 100.0)) + "%", lr,
                            juce::Justification::centredRight);
            };
            labelFor (fontSlider.getBounds(), language->side_fontsize(), fontSlider.getValue());
            labelFor (zoomSlider.getBounds(), language->side_zoom(),     zoomSlider.getValue());

            //  ひとこと（設計書§4-0 の宣言をそのまま画面に出す）
            {
                auto nr = focusSideArea.withTop (zoomSlider.getBottom() + (int) sc2 (10))
                                       .reduced ((int) sc2 (14), 0)
                                       .withHeight ((int) sc2 (72));
                g.setColour (Palette::inkSoft.withAlpha (0.85f));
                const auto f = cfont (14.0f);
                g.setFont (f);
                const auto rows = railGeom::wrapJa (f, language->side_note(), nr.getWidth(), 4);
                const int nlh = (int) sc2 (19);
                for (int i = 0; i < rows.size(); ++i)
                    g.drawText (rows[i], nr.withTop (nr.getY() + i * nlh).withHeight (nlh),
                                juce::Justification::centredLeft);
            }
        }

    }

    if (! advancedMode)
    {
        // ---- v2.8.0 見えないのに効いているエフェクトの案内帯 ----
        // 「声が変なままなのに、直す場所が画面のどこにも無い」を無くすための帯。
        if (fxHiddenActive && ! fxWarnArea.isEmpty())
        {
            const auto r = fxWarnArea.toFloat();
            g.setColour (Palette::salmon.withAlpha (0.16f));
            g.fillRoundedRectangle (r, 8.0f);
            g.setColour (Palette::salmon.withAlpha (0.55f));
            g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.2f);
            g.setColour (Palette::accentOn (Palette::ink, Palette::panel));
            g.setFont (cfont (13.0f, true));
            g.drawText (language->fxwarn_msg(),
                        fxWarnArea.withTrimmedLeft (14).withTrimmedRight (156),
                        juce::Justification::centredLeft);
        }

        if (! voiceStageArea.isEmpty())
        {
            // ★ v8.0.0『かんたん』画面オーバーホール：巨大な空白ポスターを廃止し、1クリックで即完成する6大ボーカルシーン直通デッキへ刷新！
            //   （設計書§4準拠：全テキスト 14.0px 以上を厳守し、老眼・初心者でも一目で選べて迷わない大型カード設計）
            drawPanel (voiceStageArea, juce::String());
            const bool lightDeck = Palette::panel.getPerceivedBrightness() > 0.55f;
            const auto hdrArea = voiceStageArea.reduced (16, 10).withHeight (26);
            g.setColour (Palette::accentOn (Palette::yellow, Palette::panel));
            g.setFont (cfont (16.5f, true));
            g.drawText (language->T ("★ 1クリック・かんたん音作り（目的を選ぶだけ）",
                                     "★ 1-Click Vocal Scene Deck — Pick Your Style"),
                        hdrArea, juce::Justification::centredLeft, false);

            static const char* const kSceneTitleJa[6] = {
                "🎤 歌枠・カラオケ",
                "🎸 弾き語り・アコギ",
                "⚡ SYNCROOM合奏",
                "🎙️ 歌ってみた録音",
                "❄️ 特別バラードBN",
                "💬 雑談・トーク配信"
            };
            static const char* const kSceneTitleEn[6] = {
                "🎤 Karaoke / Stream",
                "🎸 Acoustic Solo",
                "⚡ SYNCROOM 0ms",
                "🎙️ Vocal Cover MIX",
                "❄️ Special Ballad BN",
                "💬 Talk / Podcast"
            };
            static const char* const kSceneSubJa[6] = {
                "高音刺さりゼロ・心地よい余韻",
                "生ギターと溶け合う目の前の声",
                "遅延0.0ms・合奏バンド抜け",
                "一本芯の抜ける王道ロックMIX",
                "落ちサビ近接〜冬ホール開放",
                "部屋ノイズ浄化・聞きやすい声量"
            };
            static const char* const kSceneSubEn[6] = {
                "Smooth high & hall air",
                "30cm acoustic warmth",
                "0.0ms zero-lag session",
                "Front-row studio rock",
                "Close verse to hall bloom",
                "Clean room & clear talk"
            };
            const juce::Colour sceneCols[6] = {
                Palette::salmon,
                Palette::yellow,
                Palette::green,
                Palette::ice,
                Palette::blue,
                Palette::green.interpolatedWith (Palette::ice, 0.45f)
            };

            static constexpr int kEasyRefMap[6] = { 3, 1, 5, 0, 6, -1 };
            for (int si = 0; si < 6; ++si)
            {
                const auto& cr = easySceneRects[(size_t) si];
                if (cr.isEmpty()) continue;
                const auto cf = cr.toFloat();
                const bool isSel = (activeEasyScene == si)
                                || (activeEasyScene < 0 && kEasyRefMap[si] >= 0 && vividActiveRefMix == kEasyRefMap[si]);
                const juce::Colour sc = sceneCols[si];

                g.setColour (isSel ? sc.withAlpha (lightDeck ? 0.18f : 0.24f)
                                   : (lightDeck ? Palette::panel2.brighter (0.02f) : Palette::panel2.darker (0.14f)));
                g.fillRoundedRectangle (cf, 10.0f);

                g.setColour (isSel ? sc : sc.withAlpha (0.72f));
                g.fillRoundedRectangle (cf.getX() + 6.0f, cf.getY() + 9.0f, 4.0f, cf.getHeight() - 18.0f, 2.0f);

                g.setColour (isSel ? sc : (lightDeck ? Palette::panelLn.darker (0.08f) : Palette::panelLn));
                g.drawRoundedRectangle (cf.reduced (0.6f), 10.0f, isSel ? 2.0f : 1.1f);

                g.setColour (Palette::accentOn (Palette::ink, Palette::panel));
                g.setFont (cfont (16.0f, true));
                g.drawText (language->T (kSceneTitleJa[si], kSceneTitleEn[si]),
                            juce::Rectangle<int> (cr.getX() + 16, cr.getY() + 8, cr.getWidth() - 24, 24),
                            juce::Justification::centredLeft, false);

                g.setColour (isSel ? Palette::accentOn (sc, Palette::panel) : Palette::accentOn (Palette::inkSoft, Palette::panel));
                g.setFont (cfont (14.2f, isSel));
                g.drawText (language->T (kSceneSubJa[si], kSceneSubEn[si]),
                            juce::Rectangle<int> (cr.getX() + 16, cr.getY() + 34, cr.getWidth() - 22, cr.getHeight() - 40),
                            juce::Justification::centredLeft, false);
            }
        }

        // かんたん画面は一列のダイヤルと三つの処理段階で案内する。
        // 見出しもヒントも、ツマミが大きくなったぶんに合わせて大きく描く
        // (パネル見出しの既定 13.5px のままだと、下のツマミに完全に負ける)。
        drawPanel (cleanArea, juce::String());
        const int hh = 36;
        g.setColour (Palette::yellow);
        g.fillRoundedRectangle ((float) cleanArea.getX() + 16.0f, (float) cleanArea.getY() + 12.0f,
                                5.0f, 18.0f, 2.5f);
        g.setColour (Palette::accentOn (Palette::ink, Palette::panel));
        g.setFont (cfont (17.5f, true));
        g.drawText (language->easy_panel(),
                    cleanArea.withTrimmedLeft (30).withHeight (hh).translated (0, 5),
                    juce::Justification::centredLeft);
        g.setColour (Palette::accentOn (Palette::inkSoft, Palette::panel));
        g.setFont (cfont (12.5f, false));
        g.drawText (language->T ("まずは静かな状態でノイズを学習", "Stay quiet, then learn the room noise"),
                    cleanArea.withHeight (hh).translated (0, 5).withTrimmedRight (446),
                    juce::Justification::centredRight);

        // 調整の流れは、対応するつまみの真下にまとめて置く（v2.4.0再現時は不要）。
        if (eraNow > 240 || showAllKnobs)
        {
            auto guide = cleanArea.withTrimmedTop (cleanArea.getHeight() - 57).reduced (20, 9);
            const char* groupNames[] = { "整える  /  入力とノイズ", "磨く  /  声の輪郭と音量", "届ける  /  ひびきと仕上げ" };
            const char* groupNamesEn[] = { "Clean / Input & noise", "Shape / Tone & level", "Deliver / Space & output" };
            const juce::Colour groupColours[] = { Palette::green, Palette::blue, Palette::yellow };
            const int shownKnobs = revMixK.slider.isVisible() ? 6 : 5;
            const int pairWidth = guide.getWidth() * 2 / shownKnobs;
            const int groupWidths[] = { pairWidth, pairWidth, guide.getWidth() - pairWidth * 2 };
            for (int i = 0; i < 3; ++i)
            {
                auto group = guide.removeFromLeft (groupWidths[i]).reduced (8, 0);
                g.setColour (groupColours[i].withAlpha (0.35f));
                g.fillRect (group.getX(), group.getY(), group.getWidth(), 1);
                g.setColour (Palette::accentOn (groupColours[i], Palette::panel));
                g.setFont (GzzioLnF::uiFont (14.0f, true));
                g.drawText (language->T (groupNames[i], groupNamesEn[i]), group.withTrimmedTop (8),
                            juce::Justification::centred);
            }
        }
    }
    else
    {
    const bool legacyEnSec = (isV10 || isV13);
    drawPanel (cleanArea, legacyEnSec ? juce::String ("1. CLEAN UP") : language->T ("\x31\x20\xe3\x81\x8d\xe3\x82\x8c\xe3\x81\x84\xe3\x81\xab\xe3\x81\x99\xe3\x82\x8b", "1 CLEAN UP"));
    drawPanel (dynArea,   legacyEnSec ? juce::String ("2. DYNAMICS") : language->T ("\x32\x20\xe9\x9f\xb3\xe9\x87\x8f\xe3\x82\x92\xe3\x81\x9d\xe3\x82\x8d\xe3\x81\x88\xe3\x82\x8b", "2 LEVEL"));
    // v3.0「つぶさない」がいま何dBゆるめているか。**数字を出す**のは、
    //  「判断が曖昧で雑」と言われたときの答えが「賢くします」ではなく
    //  「何をどう測ってそう決めたかを見せます」だと思っているから（点検と同じ思想）。
    if (! crushReadArea.isEmpty() && crushBtn.getToggleState())
    {
        const float db = processor.getCrushGuardDb();
        g.setColour (db > 0.3f ? Palette::accentOn (Palette::green, Palette::panel)
                               : Palette::inkSoft.withAlpha (0.6f));
        fitText (g, juce::String (db, 1) + " dB", crushReadArea,
                 juce::Justification::centredRight, 13.0f, true);
    }
    drawPanel (toneArea,  legacyEnSec ? juce::String ("3. TONE") : language->T ("\x33\x20\xe9\x9f\xb3\xe8\x89\xb2\xe3\x82\x92\xe3\x81\xa4\xe3\x81\x8f\xe3\x82\x8b", "3 TONE"));
    drawPanel (spaceArea, isV10 ? juce::String ("4. OUTPUT / SPACE") : juce::String()); // 見出しの席を明示的なリバーブ入／切に使う。
    // v1.6.0: caption for the reverb-type pulldown in the section-4 header
    // v3.0-c: 席は resized() が実測で決める（空なら「テンポフィット」に譲った合図）
    if (! revTypeLabArea.isEmpty())
    {
        g.setColour (Palette::accentOn (Palette::inkSoft, Palette::panel));   // v2.0.0 読める濃さへ
        fitText (g, language->T ("\xe3\x81\xb2\xe3\x81\xb3\xe3\x81\x8d\xe3\x81\xae\xe7\xa8\xae\xe9\xa1\x9e", "Reverb type"),
                 revTypeLabArea, juce::Justification::centredRight, 11.5f, true);
    }
    drawPanel (seqArea, (eraNow <= 170 && ! showAllKnobs) ? language->T ("ダイナミックEQ", "DYNAMIC EQ") : juce::String());   // header hosts the EQ | effects tabs

    if (! seqArea.isEmpty() && currentTab == 0)
    {
        // The EQ graph itself is drawn by the EQGraph child component (eqGraphArea).
        // Info line in the gap between the graph and the knob strip shows the
        // description of the last selected preset (default: usage hint).
        g.setColour (Palette::accentOn (Palette::inkSoft, Palette::panel));   // v2.0.0
        // v3.0-c ★1行 drawText だったので、150% では末尾が「…」で切れていた。
        //  説明文は**折り返してよい**（設計書 §4）。2行まで使って省略しない。
        const auto info = infoText.isNotEmpty() ? infoText : language->subtitle_hint();
        const auto ifont = cfont (12.0f);
        const int  need  = juce::GlyphArrangement::getStringWidthInt (ifont, info);
        const int  lines = (need > seqArea.getWidth() - 8) ? 2 : 1;
        g.setFont (ifont);
        g.drawFittedText (info,
                          juce::Rectangle<int> (seqArea.getX() + 4, eqGraphArea.getBottom() + 3,
                                                seqArea.getWidth() - 8, lines * 18),
                          juce::Justification::centredTop, lines, 1.0f);

        // ---- v6.0.0 Carbon Live Mastering & 6-Stage Signal-Budget Console ----
        // 自動スマートEQ時（seqMode == 0）に右下ベイへBS.1770 LUFS / dBTP / Crest と6系統リアルタイム活動量を表示し、
        // 詳細画面のデッドスペースを一掃してプロ用マスタリング・テレメトリデッキとして活用する
        const int seqModeNow = (int) std::lround (processor.apvts.getRawParameterValue ("seq_mode")->load());
        if (eraNow >= 600 && seqModeNow == 0 && ! focusMode && seqArea.getWidth() >= 520)
        {
            const auto knobStripR = seqArea.withTrimmedTop (seqArea.getHeight() - 118).reduced (8, 4);
            auto deckR = knobStripR.withTrimmedLeft (222).reduced (2, 2);
            if (deckR.getWidth() >= 260 && deckR.getHeight() >= 86)
            {
                const bool lightDeck = Palette::panel.getPerceivedBrightness() > 0.55f;
                const auto df = deckR.toFloat();
                g.setColour (lightDeck ? Palette::panel2.darker (0.02f) : Palette::bgBot.withAlpha (0.86f));
                g.fillRoundedRectangle (df, 8.0f);
                g.setColour (lightDeck ? Palette::panelLn.darker (0.10f) : Palette::panelLn.withAlpha (0.85f));
                g.drawRoundedRectangle (df.reduced (0.5f), 8.0f, 1.0f);

                // 上段 4連 BS.1770-4 / True Peak / Crest ハードウェアリードアウト
                auto topStrip = deckR.reduced (8, 5).removeFromTop (24);
                const float sLufs = processor.getCarbonShortTermLufs();
                const float mLufs = processor.getCarbonMomentaryLufs();
                const float tpDb  = processor.getCarbonTruePeakDbtp();
                const float crDb  = processor.getVocalCrestFactorDb();
                const juce::String sStr = (sLufs <= -68.0f) ? "-inf" : juce::String (sLufs, 1);
                const juce::String mStr = (mLufs <= -68.0f) ? "-inf" : juce::String (mLufs, 1);
                const juce::String tStr = (tpDb  <= -68.0f) ? "-inf" : ((tpDb >= 0.0f ? "+" : "") + juce::String (tpDb, 1));
                const juce::String cStr = juce::String (crDb, 1) + "dB";

                struct OledCell { juce::String tag; juce::String val; juce::Colour col; };
                const OledCell cells[4] = {
                    { "S-LUFS", sStr, Palette::green },
                    { "M-LUFS", mStr, Palette::ice },
                    { "dBTP",   tStr, tpDb > -1.0f ? Palette::salmon : Palette::yellow },
                    { "CREST",  cStr, Palette::blue }
                };
                const int cellGap = 5;
                const int cellW   = (topStrip.getWidth() - cellGap * 3) / 4;
                for (int ci = 0; ci < 4; ++ci)
                {
                    const juce::Rectangle<int> cr (topStrip.getX() + ci * (cellW + cellGap), topStrip.getY(), cellW, topStrip.getHeight());
                    g.setColour (lightDeck ? Palette::panel : Palette::panel2.withAlpha (0.88f));
                    g.fillRoundedRectangle (cr.toFloat(), 5.0f);
                    g.setColour (cells[ci].col.withAlpha (0.55f));
                    g.drawRoundedRectangle (cr.toFloat().reduced (0.5f), 5.0f, 0.9f);
                    g.setColour (Palette::inkSoft);
                    fitText (g, cells[ci].tag, cr.withWidth (cr.getWidth() * 46 / 100).withTrimmedLeft (4),
                             juce::Justification::centredLeft, 14.0f, true);
                    g.setColour (Palette::ink);
                    fitText (g, cells[ci].val, cr.withTrimmedLeft (cr.getWidth() * 44 / 100).withTrimmedRight (4),
                             juce::Justification::centredRight, 14.0f, true);
                }

                // 下段 2列×3段 = 6系統のCarbon信号バジェット活動バー
                auto barGrid = deckR.reduced (8, 5).withTrimmedTop (29);
                struct StageBar { juce::String name; float db; float maxDb; juce::Colour col; const char* pfx; };
                const float dsDb   = processor.getCarbonDeEssGrDb();
                const float grDb   = juce::jmax (0.0f, processor.getGainReductionDb());
                const float upDb   = processor.getUpwardAirMeterDb();
                const float polDb  = processor.getJpopPolishReliefDb();
                const float prmDb  = processor.getMasteringDensityDb() + processor.getRearBusAuthorityDb();
                const float pckDb  = processor.getCarbonReverbPocketDb();
                const StageBar sBars[6] = {
                    { language->T ("サ行保護", "DE-ESS"),  dsDb,  12.0f, Palette::green,  "-" },
                    { language->T ("圧縮GR",   "COMP"),    grDb,  15.0f, Palette::yellow, "-" },
                    { language->T ("小声浮上", "UPWARD"),  upDb,   8.0f, Palette::yellow, "+" },
                    { language->T ("艶・喉楽", "POLISH"),  polDb,  6.0f, Palette::blue,   "-" },
                    { language->T ("倍音密度", "PRISM"),   prmDb,  8.0f, Palette::yellow, "+" },
                    { language->T ("Mポケット", "POCKET"), pckDb,  4.0f, Palette::ice,    "-" }
                };
                const int colGap = 8;
                const int colW   = (barGrid.getWidth() - colGap) / 2;
                const int rowH   = juce::jmax (18, barGrid.getHeight() / 3);
                for (int bi = 0; bi < 6; ++bi)
                {
                    const int colIdx = bi % 2;
                    const int rowIdx = bi / 2;
                    const juce::Rectangle<int> br (barGrid.getX() + colIdx * (colW + colGap),
                                                   barGrid.getY() + rowIdx * rowH, colW, rowH - 2);
                    const auto lblR = br.withWidth (66);
                    const auto valR = br.withTrimmedLeft (br.getWidth() - 48);
                    const auto trkR = juce::Rectangle<int> (lblR.getRight() + 3, br.getCentreY() - 4,
                                                            juce::jmax (16, valR.getX() - lblR.getRight() - 6), 8).toFloat();
                    g.setColour (Palette::inkSoft);
                    fitText (g, sBars[bi].name, lblR, juce::Justification::centredLeft, 14.0f, false);
                    g.setColour (Palette::track);
                    g.fillRoundedRectangle (trkR, 3.5f);
                    const float norm = juce::jlimit (0.0f, 1.0f, sBars[bi].db / sBars[bi].maxDb);
                    if (norm > 0.01f)
                    {
                        g.setColour (sBars[bi].col.withAlpha (0.90f));
                        g.fillRoundedRectangle (trkR.withWidth (juce::jmax (4.0f, trkR.getWidth() * norm)), 3.5f);
                    }
                    g.setColour (norm > 0.02f ? Palette::ink : Palette::inkSoft);
                    fitText (g, juce::String (sBars[bi].pfx) + juce::String (sBars[bi].db, 1) + "dB",
                             valR, juce::Justification::centredRight, 14.0f, norm > 0.02f);
                }
            }
        }
    }
    else if (! seqArea.isEmpty())
    {
        // effects tab: section mini-headers, hairline separators, description strip
        g.setColour (Palette::accentOn (Palette::inkSoft, Palette::panel));   // v2.0.0
        g.setFont (cfont (11.0f, true));
        g.drawText (language->fx_sec_space(), fxRow1.withHeight (18).withTrimmedLeft (14),
                    juce::Justification::centredLeft);
        g.drawText (language->fx_sec_delay(), fxRow2.withHeight (18).withTrimmedLeft (14),
                    juce::Justification::centredLeft);
        g.drawText (language->fx_sec_char(),  fxRow3.withHeight (18).withTrimmedLeft (14),
                    juce::Justification::centredLeft);
        g.setColour (Palette::panelLn.withAlpha (0.6f));
        g.fillRect (fxRow2.getX() + 8, fxRow2.getY() - 1, fxRow2.getWidth() - 16, 1);
        g.fillRect (fxRow3.getX() + 8, fxRow3.getY() - 1, fxRow3.getWidth() - 16, 1);

        // ---- v1.9.0: framed "Auto-Tune / Key" band ----
        {
            auto abx = analysisArea.toFloat();
            g.setColour (Palette::panel2);
            g.fillRoundedRectangle (abx, 8.0f);
            g.setColour (Palette::ice.withAlpha (0.55f));
            g.drawRoundedRectangle (abx.reduced (0.5f), 8.0f, 1.2f);

            // faint divider between the auto-tune column and the key-detect column
            if (! keyColArea.isEmpty())
            {
                g.setColour (Palette::ice.withAlpha (0.25f));
                g.fillRect (keyColArea.getX() - 6, analysisArea.getY() + 10, 1, analysisArea.getHeight() - 20);
            }

            g.setColour (Palette::ice);
            g.setFont (cfont (11.5f, true));
            g.drawText (language->at_sec_title(),   // "オートチューン" over the left column
                        juce::Rectangle<int> (atColArea.getX(), analysisArea.getY() + 2, atColArea.getWidth(), 15),
                        juce::Justification::centredLeft);
            g.drawText (language->keydetect_head(),  // "キー検出"
                        juce::Rectangle<int> (keyColArea.getX(), analysisArea.getY() + 2, keyColArea.getWidth(), 15),
                        juce::Justification::centredLeft);

            // slider labels ("補正" / "速さ")
            g.setColour (Palette::inkSoft);
            fitText (g, language->at_amount_label(), atLabelAmt, juce::Justification::centredLeft, 10.5f, false);
            fitText (g, language->at_speed_label(),  atLabelSpd, juce::Justification::centredLeft, 10.5f, false);
            fitText (g, language->orn_label(),       atLabelOrn, juce::Justification::centredLeft, 10.5f, false);

            // v2.7.0: いま何を守っているかを出す。効いているのが目で分かると、
            // 「本当に働いているのか」という不安が消える(数字は嘘をつかない)。
            {
                const float pr = processor.getOrnProtect();
                if (pr > 0.12f)
                {
                    const int kd = processor.getOrnKind();
                    g.setColour (Palette::ice.withAlpha (juce::jlimit (0.35f, 1.0f, pr)));
                    g.drawText (kd == 2 ? language->orn_kobu() : language->orn_scoop(),
                                ornStatusArea, juce::Justification::centredLeft);
                    g.setColour (Palette::inkSoft);
                }
            }

            // key-detection result read-out (below the buttons in the key column)
            juce::Rectangle<int> res (keyColArea.getX(), keyColArea.getY() + 30,
                                      keyColArea.getWidth(), juce::jmax (14, keyColArea.getHeight() - 30));
            juce::String rtxt;
            if (keyScaleMsg.isNotEmpty()) rtxt = keyScaleMsg;
            if (chordMsg.isNotEmpty())    rtxt += (rtxt.isNotEmpty() ? juce::String ("\n") : juce::String()) + chordMsg;
            const bool haveRes = rtxt.isNotEmpty();
            g.setColour (haveRes ? Palette::ink : Palette::inkSoft.withAlpha (0.7f));
            g.setFont (cfont (10.5f, false));
            g.drawFittedText (haveRes ? rtxt : language->at_detect_hint(),
                              res, juce::Justification::topLeft, 2, 0.9f);
        }

        g.setColour (Palette::accentOn (Palette::inkSoft, Palette::panel));   // v2.0.0
        g.setFont (cfont (10.5f));
        g.drawText (fxInfoText.isNotEmpty() ? fxInfoText : language->fx_hint(),
                    juce::Rectangle<int> (seqArea.getX(), seqArea.getBottom() - 22,
                                          seqArea.getWidth(), 15),
                    juce::Justification::centred);
    }
    }   // end of advanced-only panels (v2.4.0)

    if (juiceTheme() || knobInnerArtOn || eraNow < 300)
        drawJuiceServer (g);   // v1.7.0 / v7.0.0 corner juice dispenser (yuru-kawa & decorative themes)

    // v1.7.0 yuru-kawa: puniguji as a BIG, translucent ("see-through") hero in the
    // bottom-right. Large presence, but low opacity so the controls under it stay
    // usable and readable.
    if ((juiceTheme() || knobInnerArtOn || eraNow < 300) && pastelTheme() && kawaiiMascot.isValid())
    {
        const float mh = 500.0f;
        const float mw = mh * (float) kawaiiMascot.getWidth() / (float) kawaiiMascot.getHeight();
        const float mx = -mw * 0.26f;                        // anchored LEFT (part off-edge)
        const float my = (float) getHeight() - mh * 0.82f;   // anchored bottom
        // v2.11.0 よる: 白っぽい絵なので、昼と同じ濃さだと暗い下地で浮きすぎる。
        // 薄くしたうえで、後ろに月あかりのかさを敷いて「照らされている」ようにする。
        if (nightTheme())
        {
            const float cx = mx + mw * 0.5f, cy = my + mh * 0.42f;
            const float hr = mh * 0.62f;
            g.setGradientFill (juce::ColourGradient (juce::Colour (0x1ef3e6b8), cx, cy,
                                                     juce::Colour (0x00f3e6b8), cx + hr, cy, true));
            g.fillEllipse (cx - hr, cy - hr, hr * 2.0f, hr * 2.0f);
        }
        g.setOpacity (nightTheme() ? 0.26f : 0.38f);
        g.drawImageTransformed (kawaiiMascot,
            juce::AffineTransform::scale (mw / (float) kawaiiMascot.getWidth(),
                                          mh / (float) kawaiiMascot.getHeight())
                .translated (mx, my), false);
        g.setOpacity (1.0f);
    }

    // v8.2.0 プラグイン前段の外部入力トラブル（AG03バッファ不足プツプツ・電子ビープピピピ・前段ADC飽和）バナー表示
    const int upIssueSub = processor.getUpstreamInputIssue();
    if (upIssueSub > 0)
    {
        const juce::String upMsg = gz::i18n::upstreamIssueMessage (getGlobalLanguageId(), upIssueSub);
        if (upMsg.isNotEmpty())
        {
            const juce::Rectangle<float> banR (16.0f, 8.0f, (float) getWidth() - 32.0f, 34.0f);
            g.setColour (juce::Colour (0xf21e1305));
            g.fillRoundedRectangle (banR, 8.0f);
            g.setColour (juce::Colour (0xfff59e0b));
            g.drawRoundedRectangle (banR.reduced (0.5f), 8.0f, 1.8f);
            g.setColour (juce::Colour (0xfffef3c7));
            g.setFont (GzzioLnF::fitFont (GzzioLnF::uiFont (14.8f, true), upMsg, (int) banR.getWidth() - 24));
            g.drawText (upMsg, banR.toNearestInt().reduced (12, 0), juce::Justification::centred, false);
        }
    }
}

void VocalGzzioContent::placeRow (juce::Rectangle<int> area, std::initializer_list<Knob*> ks)
{
    placeRowVec (area, std::vector<Knob*> (ks));
}

void VocalGzzioContent::placeRowVec (juce::Rectangle<int> area, const std::vector<Knob*>& ks)
{
    const float hdrScale = juce::jmin (1.35f, juce::jmax (1.0f, fontScale / 1.5f));
    const int headerTop = (rowScale > 1.05f)
                        ? juce::roundToInt (22.0f * rowScale)
                        : juce::jmax (26, juce::roundToInt (22.0f * hdrScale) + 5);
    area.removeFromTop (headerTop);   // panel header (scales with header buttons so knob labels never touch header controls)
    area.reduce (8, 2);
    // v1.5.0: label / value boxes grow with the text-size slider (they used to be
    // fixed 16/18 px, which silently capped the font growth via drawFittedText).
    // v2.4.0: かんたんモードは rowScale で「文字も箱もまとめて」大きくする。
    //         箱だけ広げても drawFittedText の都合で字は大きくならないので、
    //         Label の "fontH" プロパティ(GzzioLnF::getLabelFont が読む)も上げる。
    const float fs     = fontScale * rowScale;
    const int   maxBox = (rowScale > 1.05f) ? 48 : juce::jmax (20, area.getHeight() * 23 / 100);
    const int   labH   = juce::jlimit (16, maxBox, juce::roundToInt (13.0f * fs));
    const int   valH   = juce::jlimit (18, maxBox, juce::roundToInt (12.5f * fs));
    const int   tbW    = juce::roundToInt (78.0f * rowScale);
    // v3.1 ★出していないツマミの席は詰める。
    //  「使いかた」で ことば・艶 などを画面から出さなくなったので、席を空けたままだと
    //  行の途中に穴が開いて、壊れて見える（実際そう見えた）。
    //  nullptr は今までどおり「わざと空けた余白」なので席を1つ使う。
    //  出していないツマミ（setVisible(false)）だけを席から外す。
    int n = 0;
    for (auto* k : ks)
        if (k == nullptr || k->slider.isVisible()) ++n;
    const int cw = area.getWidth() / juce::jmax (1, n);
    int i = 0;
    for (auto* k : ks)
    {
        if (k != nullptr && ! k->slider.isVisible())
            continue;       // 席そのものを使わない（次のツマミが左へ詰まる）
        if (k != nullptr)   // nullptr = 空き枠(セル幅をそろえるための余白)
        {
            k->slider.getProperties().set ("wideGlass", rowScale > 1.05f);
            k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, juce::jmin (tbW, cw - 4), valH);
            juce::Rectangle<int> cell (area.getX() + i * cw, area.getY(), cw, area.getHeight());
            k->label.setBounds (cell.removeFromTop (labH));
            k->slider.setBounds (cell.reduced (1));

            // ツマミ名と、下の数値表示のフォント（v8.2.0: 余白を活かして視認性・太字コントラストを向上）
            k->label.getProperties().set ("fontH", 13.0 * rowScale);
            k->label.getProperties().set ("bold",  true);
            for (auto* c : k->slider.getChildren())
                if (auto* lb = dynamic_cast<juce::Label*> (c))
                {
                    lb->getProperties().set ("fontH", 14.0 * rowScale);
                    lb->getProperties().set ("bold",  true);
                }
        }
        ++i;
    }
}

void VocalGzzioContent::resized()
{
    if (isOverview()) { resizedOverview(); return; }
    const int W   = getWidth();
    const int H   = getHeight();
    const int pad = 12;
    const int bh  = 22;
    const int eraNow = processor.getActiveUiEra();
    const bool isV10 = (eraNow == 100 && ! showAllKnobs);
    const bool isV13 = (eraNow == 130 && ! showAllKnobs);
    for (auto& nr : navSwitchTabRects) nr = {};
    for (auto& er : easySceneRects) er = {};
    voiceStageArea = {};

    // ======================= 🕰️ 初代 v1.0.0 1列縦積み専用レイアウト (v1.0.0_ui.png 完全一致) =======================
    if (isV10)
    {
        heroArea = heroTitleArea = latBadgeArea = srcModeLabelArea = lvMeterArea = {};
        crossArea = seqArea = eqGraphArea = analysisArea = atColArea = keyColArea = {};
        revTypeLabArea = crushReadArea = fxWarnArea = {};
        focusHeadArea = focusTipArea = focusFinishArea = focusSideArea = focusMeterArea = {};
        focusEmpty.setVisible (false);
        focusCompare.setVisible (false);
        railView.setVisible (false);
        fontSliderLabel.setVisible (false); fontSlider.setVisible (false);
        zoomSliderLabel.setVisible (false); zoomSlider.setVisible (false);
        themePainter.setBounds (getLocalBounds());

        sizePopBtn.setBounds (W - pad - 140, 12, 140, 32);
        updateNotice.setBounds (200, 12, juce::jmax (120, sizePopBtn.getX() - 212), 28);
        updateNotice.setVisible (latestUpdateTag.isNotEmpty());

        const int fullW = W - pad * 2;
        const int barY = 74, barH = 26;
        voiceBox   .setBounds (pad,       barY, 220, barH);
        micBox     .setBounds (pad + 226, barY, 200, barH);
        sceneSolo  .setBounds (pad + 436, barY, 106, barH);
        sceneTalk  .setBounds (pad + 546, barY, 106, barH);
        sceneBand  .setBounds (pad + 656, barY, 106, barH);
        abA        .setBounds (pad + 774, barY, 34,  barH);
        abB        .setBounds (pad + 812, barY, 34,  barH);
        abCopy     .setBounds (pad + 850, barY, 50,  barH);
        saveButton .setBounds (pad + 906, barY, 68,  barH);
        loadButton .setBounds (pad + 978, barY, 68,  barH);
        resetButton.setBounds (W - pad - 80, barY, 80, barH);

        int y0 = 108;
        const int avail  = H - 8 - y0;
        const int tunerH = 84;
        const int cardH  = juce::jmax (116, (avail - tunerH - 8 * 4) / 4);
        tuner.setVisible (true);
        tuner.setBounds (pad, y0, fullW, tunerH); y0 += tunerH + 8;
        cleanArea = { pad, y0, fullW, cardH };    y0 += cardH + 8;
        dynArea   = { pad, y0, fullW, cardH };    y0 += cardH + 8;
        toneArea  = { pad, y0, fullW, cardH };    y0 += cardH + 8;
        spaceArea = { pad, y0, fullW, juce::jmax (116, H - 8 - y0) };

        placeRow (cleanArea, { &gate, &lowCut, &mudK, &harshK, &denoiseK });
        placeRow (dynArea,   { &comp1K, &comp2K, &attackK, &releaseK, &deessK });
        placeRow (toneArea,  { &presenceK, &airK, &warmthK, &sustainK, nullptr });
        placeRow (spaceArea, { &makeupK, &mixK, &widthK, &doublerK, &delayK, &revSizeK, &revMixK });

        learnButton.setBounds (cleanArea.getRight() - 84, cleanArea.getY() + 3, 78, 19);
        placeLamp (lampGate, gate);
        placeLamp (lampDn,   denoiseK);
        placeLamp (lampDs,   deessK);
        placeLamp (lampDbl,  doublerK);
        placeLamp (lampDly,  delayK);
        placeLamp (lampRev,  revMixK);
        return;
    }

    // cell placer without a panel header (shared by several sections)
    auto placeCells = [fs2 = fontScale] (juce::Rectangle<int> area, std::initializer_list<Knob*> ks)
    {
        const int maxBox = juce::jmax (18, area.getHeight() * 24 / 100);
        const int labH = juce::jlimit (15, maxBox, juce::roundToInt (12.0f * fs2));
        const int valH = juce::jlimit (18, maxBox, juce::roundToInt (12.0f * fs2));
        const int n  = (int) ks.size();
        const int cw = area.getWidth() / juce::jmax (1, n);
        int i = 0;
        for (auto* k : ks)
        {
            k->slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, juce::jmin (76, cw - 4), valH);
            juce::Rectangle<int> cell (area.getX() + i * cw, area.getY(), cw, area.getHeight());
            k->label.setBounds (cell.removeFromTop (labH));
            k->slider.setBounds (cell.reduced (1));
            ++i;
        }
    };

    // ======================= ヘッダ ==========================================
    //
    // v2.12.0 ★ヘッダの席取りを作り直した。ここは指摘そのものへの返事なので、
    //  何が壊れていて、なぜこの形にしたのかを残す。
    //
    //  壊れていたこと:
    //   1段目は ロゴ252 + コンボ3本×170 = 762px を左から使い、そこへ右から
    //   368px のテーマチップ帯を**重ねて**いた。1280px の窓に対して合計は
    //   1130px。使いかたボタン3つ(弾き語り/トーク配信/Band)の居場所は最初から
    //   無く、Band がチップの下敷きになって消えていた。2段目も RESET が
    //   幅58px に押し込まれて「RES…」になっていた。
    //
    //  直しかた（3つ）:
    //   (a) テーマチップ6枚をヘッダから追い出した。「一度決めたら滅多に触らない
    //       設定」が、いちばん良い席を368pxも占めていた。しかも文字は11.5px固定で
    //       文字サイズを上げても大きくならない——読めない文字が特等席にいた。
    //       行き先は「文字・見た目」の吹き出し（132x40px・文字16px）。
    //   (b) 幅は**測って**決める。固定幅は、文字を大きくすればいつか必ず破れる。
    //   (c) それでも入りきらないときは、**縮めずに段を増やす**。
    //       縮めれば「…」になる＝論外。だから 150% では3段に組み替える。
    //       （どの%でも同じ位置に見えることより、読めることを優先する）
    //
    //  段組み A（2段・既定）        段組み B（3段・大きい文字）
    //   1: コンボ3 + 使いかた3 + 見た目   1: 使いかた3 ......... 見た目
    //   2: A/B/保存/読込/RESET + メーター 2: コンボ3 ......... かんたんモード
    //      ......... かんたんモード       3: A/B/保存/読込/RESET + メーター
    // =========================================================================
    auto* lnf = dynamic_cast<GzzioLnF*> (&getLookAndFeel());
    const float fRatio = juce::jmax (1.0f, fontScale / 1.5f);   // ユーザーの%（1.0=100%）
    const int   rowH   = juce::roundToInt (36.0f * juce::jmin (1.35f, fRatio));
    const int   gapY   = 6;

    // --- それぞれの「文字が入る幅」をまず測る -------------------------------
    juce::TextButton* scenes[3] = { &sceneSolo, &sceneTalk, &sceneBand };
    int sceneW[3] = { 96, 88, 78 };                 // LnF が取れないときの保険
    int sceneTotal = 0;
    for (int i = 0; i < 3; ++i)
    {
        if (lnf != nullptr) sceneW[i] = lnf->buttonWidthFor (*scenes[i], rowH, 24);
        sceneTotal += sceneW[i] + 6;
    }
    const int lookW = lnf != nullptr ? juce::jmax (124, lnf->buttonWidthFor (sizePopBtn, rowH, 28))
                                     : 148;
    // v3.0「効果のオンオフ」も実測（英語表記でも切れないように）。
    // v3.0-c: くわしい画面では左の常設列が本体なので、このボタンは
    //         **かんたんモードのときだけ**出す。ヘッダに 152px 返ってくる。
    modPopBtn.setVisible (! advancedMode);
    const int modsW = ! advancedMode
                        ? (lnf != nullptr ? juce::jmax (128, lnf->buttonWidthFor (modPopBtn, rowH, 28))
                                          : 152)
                        : 0;
    // コンボは「いま出ている文字」が切れない幅（矢印と余白で+46px）。
    auto comboNeed = [this, lnf, rowH] (juce::ComboBox& c, const juce::String& placeholder)
    {
        if (lnf == nullptr) return 165;
        const float cFontH = juce::jmin ((float) (rowH + 2) * 0.72f,
                                         (accessMode == 1 ? 16.0f : 14.0f) * fontScale);
        const auto  f = GzzioLnF::uiFont (cFontH, accessMode == 1);
        const auto& t = c.getText().isNotEmpty() ? c.getText() : placeholder;
        return juce::jmax (juce::GlyphArrangement::getStringWidthInt (f, t),
                           juce::GlyphArrangement::getStringWidthInt (f, placeholder)) + 52;
    };
    const int comboNeedW = juce::jmax (comboNeed (voiceBox, language->voice_placeholder()),
                                       juce::jmax (comboNeed (micBox, language->mic_placeholder()),
                                                   comboNeed (eqPresetBox,
                                                              language->eqpreset_placeholder())));
    const bool modernTopTools = (processor.getLegacyVersionId() == 0);
    detailMuteBtn.setVisible (modernTopTools);
    detailLiteBtn.setVisible (modernTopTools);
    globalLangBtn.setVisible (modernTopTools);
    routeButton  .setVisible (eraNow >= 210 || showAllKnobs);
    detailMonMuteBtn.setVisible (processor.isStandalone() && ! focusMode && (eraNow >= 590 || showAllKnobs));
    syncQuickAssistButtons();

    const int effSwitchW = modernTopTools ? 452 : kSwitchW;
    const int btnRowW = [&]
    {
        int t = 0;
        for (auto* b : { &abA, &abB, &abCopy, &saveButton, &loadButton, &resetButton })
            t += (lnf != nullptr ? lnf->buttonWidthFor (*b, rowH, 18) : 54) + 6;
        if (routeButton.isVisible())
            t += (lnf != nullptr ? juce::jmax (96, lnf->buttonWidthFor (routeButton, rowH, 18)) : 104) + 6;
        if (modernTopTools)
        {
            for (auto* b : { &detailMuteBtn, &detailLiteBtn, &globalLangBtn })
                t += (lnf != nullptr ? juce::jmax (74, lnf->buttonWidthFor (*b, rowH, 18)) : 84) + 6;
        }
        if (detailMonMuteBtn.isVisible())
            t += (lnf != nullptr ? juce::jmax (86, lnf->buttonWidthFor (detailMonMuteBtn, rowH, 18)) : 96) + 6;
        return t;
    }();

    // --- A で入るか？ v8.3.0: 3軸コンボに最低200pxを確保し、狭い窓での文字潰れを物理的にゼロ化 ---
    const int kLogoW = 252, kMeterW = modernTopTools ? 164 : 250;
    const int tuneW = lnf != nullptr ? juce::jmax (128, lnf->buttonWidthFor (tuningPopBtn, rowH, 24)) : 140;
    const int safeComboNeedW = juce::jmax (200, comboNeedW);
    const bool fitsA = (kLogoW + safeComboNeedW * 3 + 16 + sceneTotal + 12 + lookW + tuneW + 8 <= W - pad)
                    && (kLogoW + btnRowW + 10 + kMeterW + 10 + effSwitchW <= W - pad);
    const int rows = fitsA ? 2 : 3;

    int yRow = 8;
    int x    = kLogoW;
    const int comboH = juce::jmax (32, rowH + 3);

    if (fitsA)
    {
        // --- 段組み A: 1段目 = コンボ3 + 使いかた3 + 見た目 -------------------
        sizePopBtn.setBounds (W - pad - lookW, yRow, lookW, rowH);
        tuningPopBtn.setBounds (sizePopBtn.getX() - 8 - tuneW, yRow, tuneW, rowH);
        const int span      = tuningPopBtn.getX() - 12 - x - sceneTotal;
        const int maxComboA = juce::jmax (200, span / 3 - 5);
        const int comboW    = juce::jmin (maxComboA, juce::jlimit (200, 260, safeComboNeedW));
        for (auto* c : { &voiceBox, &micBox, &eqPresetBox })
        { c->setBounds (x, yRow, comboW, comboH); x += comboW + 6; }
        x += 5;
        for (int i = 0; i < 3; ++i)
        { scenes[i]->setBounds (x, yRow + 1, sceneW[i], rowH); x += sceneW[i] + 6; }
        yRow += comboH + gapY;
    }
    else
    {
        // --- 段組み B: 1段目 = 使いかた3 ......... 見た目 --------------------
        sizePopBtn.setBounds (W - pad - lookW, yRow, lookW, rowH);
        for (int i = 0; i < 3; ++i)
        { scenes[i]->setBounds (x, yRow, sceneW[i], rowH); x += sceneW[i] + 6; }
        yRow += rowH + gapY;

        // 2段目 = コンボ3（広幅で文字潰れゼロ） ......... 画面切替バー
        tuningPopBtn.setBounds (sizePopBtn.getX() - 8 - tuneW, 8, tuneW, rowH);
        x = kLogoW;
        const int span      = (W - pad - effSwitchW - 14) - x;
        const int maxComboB = juce::jmax (170, span / 3 - 6);
        const int comboW    = juce::jmin (maxComboB, juce::jlimit (200, 360, safeComboNeedW));
        for (auto* c : { &voiceBox, &micBox, &eqPresetBox })
        { c->setBounds (x, yRow, comboW, comboH); x += comboW + 6; }
        yRow += comboH + gapY;
    }

    // --- 統一5画面スイッチャー (最新世代) / かんたんスイッチ (歴代世代) -------
    crossArea = { W - pad - effSwitchW,
                  rows == 2 ? 8 + comboH + gapY : 8 + rowH + gapY,
                  effSwitchW, juce::jmax (kSwitchH, rowH) };
    if (modernTopTools)
    {
        const int tabGap = 3;
        const int innerX = crossArea.getX() + 4;
        const int innerY = crossArea.getY() + 3;
        const int innerH = juce::jmax (24, crossArea.getHeight() - 6);
        const int tabWs[5] = { 84, 88, 92, 82, 86 };
        int txNav = innerX;
        for (int ti = 0; ti < 5; ++ti)
        {
            navSwitchTabRects[(size_t) ti] = { txNav, innerY, tabWs[ti], innerH };
            txNav += tabWs[ti] + tabGap;
        }
    }
    themePainter.setBounds (getLocalBounds());

    // --- 最終段: A/B/保存/読込/RESET + 🔇ミュート/⚡軽量/🌐言語 + 音量メーター ---
    x = kLogoW;
    auto place = [&] (juce::TextButton& b, int minW)
    {
        const int bw = lnf != nullptr ? juce::jmax (minW, lnf->buttonWidthFor (b, rowH, 18))
                                      : minW;
        b.setBounds (x, yRow, bw, rowH);
        x += bw + 6;
    };
    place (abA, 34); place (abB, 34); place (abCopy, 46);
    place (saveButton, 54); place (loadButton, 54); place (resetButton, 58);
    if (routeButton.isVisible())
        place (routeButton, 98);
    if (modernTopTools)
    {
        place (detailMuteBtn, 92);
        if (detailMonMuteBtn.isVisible())
            place (detailMonMuteBtn, 92);
        place (detailLiteBtn, 76);
        place (globalLangBtn, 82);
    }
    else if (detailMonMuteBtn.isVisible())
    {
        place (detailMonMuteBtn, 92);
    }

    const int modsRight = (modsW > 0)
                            ? (rows == 2 ? crossArea.getX() - 8 - modsW : W - pad - modsW)
                            : (rows == 2 ? crossArea.getX() - 8 : W - pad);
    if (modsW > 0) modPopBtn.setBounds (modsRight, yRow, modsW, rowH);

    const int meterX = juce::jmax (modernTopTools ? (x + 10) : 600, x + 10);
    const int availMeterW = modsRight - 10 - meterX;
    lvMeterArea  = (availMeterW >= 96)
                 ? juce::Rectangle<int> (meterX, yRow - 2, juce::jmin (kMeterW, availMeterW), juce::jmax (30, rowH + 4))
                 : juce::Rectangle<int>();
    updateNotice.setBounds (meterX, yRow, juce::jmax (120, availMeterW), rowH);
    updateNotice.setVisible (latestUpdateTag.isNotEmpty() && availMeterW >= 120);
    yRow += rowH + gapY;

    // v2.12.0: 極小スライダー2本(高さ13px)は廃止。値の器としてだけ残して隠す。
    //  文字を大きくするための操作が、いちばん小さくて押しにくい——本末転倒だった。
    //  実物は「文字・見た目」ボタン → 吹き出しの大きなスライダー(高さ34px)。
    fontSliderLabel.setVisible (false); fontSlider.setVisible (false);
    zoomSliderLabel.setVisible (false); zoomSlider.setVisible (false);
    fontSlider.setBounds (W - pad - 80, 40, 78, 13);
    zoomSlider.setBounds (W - pad - 80, 55, 78, 13);
    juce::ignoreUnused (bh);

    // ---- v1.5.0 hero band: one-press auto setup, right under the header ----
    // v2.4.0: かんたんモードでは、この2つのボタンが主役なので大きくする。
    //         (ツマミだけ大きくしてボタンが小さいままだと、視線の行き先が逆になる)
    // v2.12.0: ヘッダが2段/3段で伸び縮みするので、開始位置はその下端に追従させる。
    heroBig  = ! advancedMode;
    heroTitleArea = {};                       // かんたんモードのときだけ resized が埋める
    if (isV13)
    {
        // 🕰️ v1.3.0 はおまかせ設定ヒーロー帯も「かんたんモード」スイッチも存在しない (v1.3.0_ui.png 完全一致)
        heroArea = {};
        latBadgeArea = {};
        srcModeLabelArea = {};
        crossArea = {};
        lvMeterArea = {};
    }
    else
    {
        heroArea = { pad, juce::jmax (78, yRow), W - pad * 2, heroBig ? 76 : 50 };
        overviewReturn.setBounds (heroArea.getX() + 8, heroArea.getY() + (heroArea.getHeight() - 36) / 2, 120, 36);

        // v2.9.0 セッションモード: ヒーロー帯の右端に「セッション」スイッチと
        // 「追加遅延 +0.0ms」バッジを置く。**かんたん/こだわりのどちらでも同じ位置**に
        // 出すので、セッション中にモードを行き来しても迷子にならない。
        // 先に席を取ってから、残りの幅で中央のボタンとヒント文を割り振る。
        const int kSrcBoxW   = 112;    // v2.10.0 音源モード(うた/アコギ/しゃべり)
        const int kSrcLabW   = 62;     //          その見出し「音の種類」
        const int kSessBtnW  = 116;
        const int kSessBadgeW = 108;
        const int kChkBtnW    = 66;    // v2.10.0 点検
        const int kSessBlockW = kSrcLabW + 4 + kSrcBoxW + 12
                              + kChkBtnW + 8 + kSessBadgeW + 8 + kSessBtnW + 12;
        {
            const int sbH = 36;
            const int yTop = heroArea.getY() + (heroArea.getHeight() - sbH) / 2;
            sessionButton.setBounds (heroArea.getRight() - 12 - kSessBtnW, yTop, kSessBtnW, sbH);
            const int badgeRight = sessionButton.isVisible() ? (sessionButton.getX() - 8) : (heroArea.getRight() - 12);
            latBadgeArea = { badgeRight - kSessBadgeW, heroArea.getY() + 3,
                             kSessBadgeW, heroArea.getHeight() - 6 };
            // 点検はバッジのすぐ左。バッジの数字の「出どころ」を確かめる場所なので、隣が自然。
            checkupButton.setBounds (latBadgeArea.getX() - 8 - kChkBtnW, yTop, kChkBtnW, sbH);
            // 音源モードは点検のさらに左。見出し「音の種類」はその左に描く。
            srcModeBox.setBounds (checkupButton.getX() - 12 - kSrcBoxW, yTop, kSrcBoxW, sbH);
            srcModeLabelArea = { srcModeBox.getX() - 4 - kSrcLabW, heroArea.getY() + 3,
                                 kSrcLabW, heroArea.getHeight() - 6 };
        }

        if (heroBig)
        {
            const int bw = 340, heroBtnH = 56;
            const int cx = (W - kSessBlockW) / 2;
            const int autoW = 168;
            int songX = cx - bw / 2;
            int autoX = songX - 12 - autoW;
            const int titleNeed = juce::GlyphArrangement::getStringWidthInt (
                cfont (20.0f, true), language->hero_title());
            const int leftAnchor = overviewReturn.isVisible() ? (overviewReturn.getRight() + 10) : (heroArea.getX() + 14);
            heroTitleArea = { leftAnchor, heroArea.getY(),
                              juce::jmax (132, titleNeed + 8), heroArea.getHeight() };
            if (autoX < heroTitleArea.getRight() + 12)
            {
                const int shift = heroTitleArea.getRight() + 12 - autoX;
                autoX += shift; songX += shift;
            }
            const int rightStop = (srcModeBox.isVisible() ? srcModeLabelArea.getX() : latBadgeArea.getX()) - 12;
            if (songX + bw > rightStop) songX = juce::jmax (autoX + autoW + 12, rightStop - bw);
            songSetupButton.setBounds (songX, heroArea.getY() + (heroArea.getHeight() - heroBtnH) / 2, bw, heroBtnH);
            autoSetupButton.setBounds (autoX, heroArea.getY() + (heroArea.getHeight() - 44) / 2,
                                       autoW, 44);
            songSetupButton.getProperties().set ("fontH", 20.0);
            autoSetupButton.getProperties().set ("fontH", 15.0);
        }
        else
        {
            const int bw = 128, heroBtnH = 36;
            auto hb = heroArea.reduced (10, (heroArea.getHeight() - heroBtnH) / 2);
            if (overviewReturn.isVisible())
                hb.removeFromLeft (128);                   // overviewReturn button slot
            autoSetupButton.setBounds (hb.removeFromLeft (bw).withHeight (heroBtnH));
            hb.removeFromLeft (8);
            songSetupButton.setBounds (hb.removeFromLeft (bw).withHeight (heroBtnH));
            songSetupButton.getProperties().remove ("fontH");
            autoSetupButton.getProperties().remove ("fontH");
        }
    }

    // ---- left column: tuner + CLEAN UP / DYNAMICS / TONE (big knobs) ----
    const int top   = heroArea.isEmpty() ? juce::jmax (76, yRow + 4) : (heroArea.getBottom() + 8);
    const int gap   = 6;

    // ================= v3.0-c 「音のとおり道」の常設列 ========================
    const bool showRail = advancedMode && (eraNow >= 300);
    const int  railGap  = 10;
    const int  leftW    = (advancedMode && ! showRail) ? 580 : 520;   // v2.3.0: 1段目が7ノブになったぶん左列を拡張（v1.0〜v2.4再現時は2列構成のため580px）
    int railW = 0;
    if (showRail)
    {
        // ★列の幅は「文字%」で太らせない。
        //  最初は文字に合わせて広げたが、150%で列が 100px 太り、そのぶん右のEQ側が
        //  痩せて「自動」コンボが「エフェクト」に重なった（ui_fit が 125%/150% で
        //  検出）。**新しい物を足したせいで、前からあった物が壊れる**のがいちばん悪い。
        //  なので取り分は 100% のときの幅に固定し、文字が大きいぶんは
        //  カードの中で縦に積む＋列を縦にスクロールさせて吸収する。
        //  窓を横に広げたぶんだけは、列も広がってよい（右列の取り分を割らない範囲で）。
        const int kRightMin = 804;             // 100%のときの右列の幅。ここは削らない
        //  ★スクロールバーのぶんは**先に**足しておく（第23歩）。
        //   あとから引くだけだと、カードの取り分が 12px 減って「名前＋スイッチ」が
        //   横に並ばなくなり、途中の何枚かだけが縦積みになる（列の途中で形が変わる）。
        //   入/出を足して列がスクロールするようになった回に、実際にそうなった。
        const int kBar = 12;
        pathRail.setUiScale (1.0f);
        const int natural = juce::jlimit (196, 260, pathRail.wantedWidth() + kBar);
        pathRail.setUiScale (fRatio);
        const int want  = juce::jmax (natural, pathRail.wantedWidth() + kBar);
        const int spare = juce::jmax (0, W - pad * 2 - natural - railGap - leftW - 12 - kRightMin);
        railW = natural + juce::jmin (spare, want - natural);
        const int railH = juce::jmax (200, (H - 8) - top);
        railView.setBounds (pad, top, railW, railH);
        int inner = railW;
        if (pathRail.preferredHeight (inner) > railH) inner -= kBar; // スクロールバーのぶん
        pathRail.setSize (inner, pathRail.preferredHeight (inner));
        railView.setVisible (true);
    }
    else
    {
        railView.setVisible (false);
    }
    const int leftX = pad + (showRail ? railW + railGap : 0);
    int y = top;

    // ================= v2.4.0 かんたんモードの専用レイアウト =================
    // 旧「スタンダード」は右列(EQ/エフェクト)もツマミも全部出ていて、名前ほど
    // 簡単ではなかった。かんたんモードでは画面を横いっぱいに使い、
    //   おまかせ設定 → チューナー → よく使う7ツマミ
    // だけにする。ツマミが大きくなるぶん、初めての人でも触る場所に迷わない。
    if (! advancedMode)
    {
        const int fullW   = W - pad * 2;
        tuner.setVisible (true);
        const int bgStrip = 46;                       // 下部は背景が見える帯(共通)
        // ジュースグラスは drawJuiceKnob で「セル幅×0.62 / セル高×0.88」に描かれる。
        // セル幅は 1336/7 ≒ 190 なのでグラス幅は約118px。高さを伸ばすほど細長い
        // 試験管になるので、パネル高は使える高さの45%(最大330px)で頭打ちにし、
        // 余りはチューナーへ回す。ツマミだけ縦に伸びる、という崩れ方を防ぐ。
        // 上から素直に積む。余りは下(背景とマスコットが出る帯)へ逃がす。
        // 上下に振り分けると、おまかせ設定とチューナーの間に用途のない空白が
        // できて「間延びした」見え方になる。
        int availTop = top;
        // v2.8.0: 見えないのに効いているエフェクトがあるときだけ、上に案内の帯を出す
        fxWarnArea = {};
        if (fxHiddenActive)
        {
            fxWarnArea = { pad, availTop, fullW, 30 };
            fxWarnButton.setBounds (fxWarnArea.getRight() - 148, fxWarnArea.getY() + 3, 140, 24);
            availTop += 34;
        }
        const int avail   = H - bgStrip - availTop - 8;
        const int tunerH  = 240;
        const int panelH  = juce::jmin (390, avail - tunerH - 14);
        if (eraNow <= 240 && ! showAllKnobs)
        {
            // 🕰️ v2.4.0 かんたんモード (v2.4.0_simple.png 完全一致: 横幅いっぱいの大型チューナー＋よく使う7ツマミ)
            tuner.setBounds (pad, availTop, fullW, tunerH);
            voiceStageArea = {};
            cleanArea = { pad, availTop + tunerH + 14, fullW, panelH };
            dynArea = toneArea = spaceArea = seqArea = {};
            eqGraphArea = analysisArea = atColArea = keyColArea = {};

            rowScale = 1.45f;
            placeRow (cleanArea, { &denoiseK, &mudK, &harshK, &comp2K, &deessK, &revMixK, &mixK });
            rowScale = 1.0f;
            learnButton.setBounds (cleanArea.getRight() - 120, cleanArea.getY() + 6, 108, 28);
            relearnBtn.setVisible (false);
            dnClearButton.setVisible (false);
            reverbPower.setVisible (false);
            placeLamp (lampDn,  denoiseK);
            placeLamp (lampDs,  deessK);
            placeLamp (lampRev, revMixK);
            crushBtn.setVisible (false);
            crushReadArea = {};
            return;
        }
        const int stageW = juce::roundToInt ((float) fullW * 0.50f);
        tuner.setBounds (pad, availTop, fullW - stageW - 14, tunerH);
        voiceStageArea = { pad + fullW - stageW, availTop, stageW, tunerH };
        {
            const auto cardsZone = voiceStageArea.reduced (14, 10).withTrimmedTop (32);
            const int cGapX = 8, cGapY = 8;
            const int cw = (cardsZone.getWidth() - cGapX * 2) / 3;
            const int ch = (cardsZone.getHeight() - cGapY) / 2;
            for (int si = 0; si < 6; ++si)
            {
                const int col = si % 3;
                const int row = si / 3;
                easySceneRects[(size_t) si] = {
                    cardsZone.getX() + col * (cw + cGapX),
                    cardsZone.getY() + row * (ch + cGapY),
                    cw, ch
                };
            }
        }
        cleanArea = { pad, availTop + tunerH + 14, fullW, panelH };
        // 使わないパネルは空にしておく(paint 側は空なら描かない)
        dynArea = toneArea = spaceArea = seqArea = {};
        eqGraphArea = analysisArea = atColArea = keyColArea = {};

        rowScale = 1.55f;                             // ツマミ名も数値も一回り大きく
        // v2.4.0: マイク音量を先頭に(いちばん基本の「小さい/大きい」を直す場所)
        placeRow (cleanArea.withTrimmedBottom (57), { &inGainK, &denoiseK, &comp2K, &presenceK, &revMixK, &makeupK });
        rowScale = 1.0f;
        learnButton.setBounds (cleanArea.getRight() - 146, cleanArea.getY() + 6, 134, 32);
        relearnBtn.setVisible (false);   // かんたん画面では出さない（トーク自動が面倒を見る）
        // v2.10.0 かんたんモードでも「学習ずみ」を出す(こちらの方が事故りやすい:
        // 10秒おまかせが毎回、自動でノイズ床を学習し直しているのはこの画面)。
        dnClearButton.setBounds (learnButton.getX() - 8 - 116, cleanArea.getY() + 6, 116, 32);

        placeLamp (lampDn,  denoiseK);
        placeLamp (lampRev, revMixK);
        reverbPower.setBounds (dnClearButton.getX() - 8 - 142, cleanArea.getY() + 6, 142, 32);
        crushBtn.setVisible (false);
        crushReadArea = {};
        return;
    }

    // ================= v3.1 §4「1つずつ」の専用レイアウト =================
    //  設計書§4「中央 = 選んだモジュールの詳細。ツマミは一度に最大7個まで」。
    //  左の列（音のとおり道）はそのまま。中央に、選んだ1枚の中身だけを大きく置く。
    //  ★ツマミそのものは今までと同じ物を使い回す（作り直すと値が飛ぶ）。
    //   ここでやるのは「どこへ置くか」だけ。
    if (focusMode)
    {
        //  100%表示のときの実寸で書き、文字% を掛ける（設計書§4-0 の規律）。
        auto sc2 = [this] (int v) { return juce::roundToInt ((float) v * fontScale); };
        fxWarnArea = {};
        const int cx = leftX;
        int cw = W - pad - cx;
        int fy = top;

        // ---- 右1/4「ぜんたい」（設計書§4）----
        //  入出力メーターと、文字/画面の大きさ。
        //  ★案A には「表示をかるくする」もあるが、その正体だった軽量モードは
        //   v2.12.0 で**撤廃した**もの。撤廃した物を、設計図に残っているという
        //   理由だけで戻すのは、決めたことを忘れるのと同じなので入れない。
        //  ★狭いときは出さない。出すために中央を潰したら本末転倒。
        const int sideW = sc2 (272);
        if (cw >= sideW + sc2 (560))
        {
            focusSideArea = { cx + cw - sideW, fy, sideW, juce::jmax (sc2 (200), (H - 10) - fy) };
            cw -= sideW + sc2 (12);
        }
        else
            focusSideArea = {};

        // ★チューナーは「1つずつ」では出さない（設計図・案A のとおり）。
        //  出すか出さないかで席の残りが 130px 変わり、その 130px を巡って
        //  説明の箱と「しあげ」が席を奪い合う。実測すると、チューナーを出した
        //  とたんに 8つの箱のうち 5つで「しあげ」が消えていた（ui_focus が検出）。
        //  チューナーは「1つずつ」を切れば元の画面にいつでもある物なので、
        //  ここでは譲る。迷ったら、**消える物を作らないほう**を選ぶ。
        const int headH0 = sc2 (62);
        tuner.setVisible (false);

        // 見出し（番号＋名前＋ひとこと）
        focusHeadArea = { cx, fy, cw, headH0 };
        fy += headH0 + sc2 (6);

        //  ★スイッチ帯の高さは、席を割り当てる**前**に出す。
        //   あとから「ツマミの席の中から借りる」形にすると、借りきれないときに
        //   説明の箱へはみ出す（実際そうなった: へんしん の2段目が箱に重なった）。
        std::vector<juce::Component*> ex;
        for (auto* c : focusExtras (focusModule)) if (c->isVisible()) ex.push_back (c);
        const int exRows = ex.empty() ? 0 : ((ex.size() > 5) ? 2 : 1);
        const int exH    = ex.empty() ? 0 : (exRows * sc2 (34) + sc2 (8));

        //  ★その使いかたで中身が丸ごと消える箱（しゃべりの「へんしん」など）。
        //   ここを**席を配る前**に知っておく。空だと分かっているのに
        //   「ツマミに乗せると説明が出ます」の箱と「くらべる」を出すと、
        //   どちらも空振りする物になる（押せるのに効かない物は作らない）。
        int visKnobs = 0;
        for (auto* k : focusKnobs (focusModule)) if (k->slider.isVisible()) ++visKnobs;
        const bool nothing = (visKnobs == 0 && ex.empty());

        // ★席の割り当ては「上から順に、残りを見ながら」1回で決める。
        //  ここを「希望を引き算 → 足りなければ下限で止める」形で書くと、
        //  下限どうしの合計が窓を越えたときに**重なる**（実際2回やった:
        //  説明の箱にツマミが乗り、次はスイッチ帯が乗った）。
        //  下限で止めた物どうしは、止めた瞬間に互いを知らないので必ずぶつかる。
        //  なので残りを1本の変数で持ち回して、**引けるぶんしか引かない**。
        const int focusGapY = sc2 (8);
        const int bottom  = H - 10;
        const int knobTop = fy;
        int rest = juce::jmax (sc2 (200), bottom - knobTop);   // ここから配る

        const int compareH = sc2 (44);       // 押す物。縮めない
        const int wantKnob = sc2 (190) + exH, minKnob = sc2 (96) + exH;
        const int wantTip  = sc2 (112),       minTip  = sc2 (76);
        juce::ignoreUnused (wantKnob);

        //  ★配りかた: まず**下限で全部の席を確保**し、余りを希望の順に配る。
        //   「欲しいぶんを上から取って、残りを次へ」だと、先に取った物が
        //   余力を吸い切って、後ろの物が席ゼロで消える。
        //   実際それで、スイッチ帯のある5つの箱から「しあげ」が消えていた
        //   （ui_focus が 8つの箱ぜんぶを見て見つけた。目で見て気づける物ではない）。
        int knobH = minKnob, tipH = 0;
        int fixed = compareH + focusGapY;                // ツマミ→次
        if (nothing) fixed = 0;                          // くらべるも出さない
        if (! nothing && rest >= minKnob + fixed + minTip + focusGapY)
        { tipH = minTip; fixed += focusGapY; }           // 説明→くらべる のぶん

        int surplus = rest - (knobH + tipH + fixed);
        if (surplus < 0)
        {
            //  足りないときに削る順: 説明 → ツマミ。
            int cut = -surplus;
            const int c1 = juce::jmin (cut, tipH);
            if (c1 > 0 && c1 == tipH) fixed -= focusGapY;
            tipH -= c1; cut -= c1;
            knobH = juce::jmax (sc2 (60) + exH, knobH - cut);
            surplus = 0;
        }
        if (tipH > 0)
        {   const int add = juce::jmin (surplus, wantTip - tipH);
            tipH += add; surplus -= add; }
        knobH += juce::jmax (0, surplus);

        //  上から順に置くだけ。引けるぶんしか引いていないので、重ならない。
        int py = knobTop + knobH + focusGapY;
        if (tipH > 0) { focusTipArea = { cx, py, cw, tipH }; py += tipH + focusGapY; }
        else            focusTipArea = {};
        focusCompare.setBounds (cx, py, cw, compareH);
        focusFinishArea = {};

        auto ks = focusKnobs (focusModule);
        std::vector<Knob*> shownK;
        for (auto* k : ks) if (k->slider.isVisible()) shownK.push_back (k);
        const int n = (int) shownK.size();
        //  空の席をそのまま見せると「壊れている」と読まれるので、理由を書く。
        focusEmpty.scale = fontScale;
        focusEmpty.setVisible (nothing);
        if (nothing) focusEmpty.setBounds (cx, knobTop, cw, knobH);
        //  ★2行にするのは「2行ぶんの高さが本当にある」ときだけ。
        //   高さを見ずに2行へ割ると、1行あたり90pxになってグラスが**潰れた
        //   横棒**になる（実際そうなった）。9本なら1行でも1本155pxとれるので、
        //   横に並べたほうがずっと読める。
        const int knobBand = knobH - exH;
        const int rows2 = (n > 7 && knobBand >= sc2 (300)) ? 2 : 1;
        const int focusRowH = knobBand / rows2;
        //  ★横幅も絞る。1〜3本しか無い箱に 1400px を等分させると、グラスだけ
        //   バカでかくなって「ここが主役」に見える（サ行おさえ は1本しかない）。
        const int perCell = sc2 (196);
        for (int r = 0; r < rows2; ++r)
        {
            const int from = (r * n) / rows2, to = ((r + 1) * n) / rows2;
            std::vector<Knob*> line (shownK.begin() + from, shownK.begin() + to);
            const int lw = juce::jmin (cw, (int) line.size() * perCell);
            placeRowVec ({ cx + (cw - lw) / 2, knobTop + r * focusRowH, lw, focusRowH }, line);
        }
        //  スイッチ帯
        if (! ex.empty())
        {
            const int bh2 = sc2 (34);
            const int ey0 = knobTop + knobBand + sc2 (8);
            for (int r = 0; r < exRows; ++r)
            {
                const int from = (r * (int) ex.size()) / exRows;
                const int to   = ((r + 1) * (int) ex.size()) / exRows;
                const int cnt  = juce::jmax (1, to - from);
                const int ew   = juce::jmin (sc2 (150), (cw - (cnt - 1) * sc2 (8)) / cnt);
                const int tot  = cnt * ew + (cnt - 1) * sc2 (8);
                int ex0 = cx + (cw - tot) / 2;
                for (int i = from; i < to; ++i)
                {
                    ex[(size_t) i]->setBounds (ex0, ey0 + r * bh2, ew, sc2 (30));
                    ex0 += ew + sc2 (8);
                }
            }
        }
        // しあげ（出口）は、どの箱を見ていても触れるように常に置く。
        //  ★幅は絞る。2本しか無い行に 1400px を等分させると、グラスだけ
        //   バカでかくなって「ここが主役」に見えてしまう（実際そうなった）。
        // 使わない席は空に（paint 側は空なら描かない）
        cleanArea = dynArea = toneArea = spaceArea = seqArea = {};
        eqGraphArea = analysisArea = atColArea = keyColArea = {};
        crushBtn.setVisible (false);
        crushReadArea = {};
        //  ★「ひびきの種類」の見出しも消す。ここを消し忘れていて、
        //   ふつうの画面で最後に決まった席のまま、1つずつの右下に
        //   文字だけが浮いていた（スクショで見つけた。検査は部品しか見ないので
        //   **描くだけの文字**は数えられない）。
        revTypeLabArea = {};

        // ---- 「ぜんたい」の中身 ----
        //  文字/画面の大きさは、これまで「文字・見た目」の吹き出しの中にしか
        //  無かった（ヘッダの極小スライダーは v2.12.0 で撤去）。ここでは
        //  設計書§4-0 のとおり **高さ 32px の大きなスライダー**で常設する。
        //  値の器はもとの fontSlider / zoomSlider をそのまま使う（吹き出しと同じ物）。
        if (! focusSideArea.isEmpty())
        {
            auto r = focusSideArea.reduced (sc2 (14), sc2 (12));
            r.removeFromTop (sc2 (26));                       // 見出し「ぜんたい」
            focusMeterArea = r.removeFromTop (sc2 (86));      // マイクの音 / 出ていく音
            r.removeFromTop (sc2 (14));
            const int lh = sc2 (24), sh = sc2 (32);
            r.removeFromTop (lh);                             // 「文字の大きさ  115%」
            //  ★数値は見出しの右に描いているので、スライダー自身の数値欄は消す
            //   （両方出すと「100%  100%」と二重に見える。実際そうなった）。
            fontSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            zoomSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            //  色はテーマから取り直す（既定のままだと、明るいテーマの中で
            //  ここだけ JUCE の青が残る）。
            for (auto* sl : { &fontSlider, &zoomSlider })
            {
                sl->setSliderStyle (juce::Slider::LinearHorizontal);
                sl->setColour (juce::Slider::backgroundColourId, Palette::track);
                sl->setColour (juce::Slider::trackColourId,      Palette::green);
                sl->setColour (juce::Slider::thumbColourId,      Palette::green);
            }
            fontSlider.setBounds (r.removeFromTop (sh));
            r.removeFromTop (sc2 (18));
            r.removeFromTop (lh);                             // 「画面の大きさ  100%」
            zoomSlider.setBounds (r.removeFromTop (sh));
            fontSlider.setVisible (true);
            zoomSlider.setVisible (true);
        }
        else
        {
            focusMeterArea = {};
            fontSlider.setVisible (false);
            zoomSlider.setVisible (false);
        }
        return;
    }

    focusHeadArea = focusTipArea = focusFinishArea = {};
    focusEmpty.setVisible (false);
    focusSideArea = focusMeterArea = {};
    focusCompare.setVisible (false);
    //  ふつうの画面では、文字/画面の大きさは「文字・見た目」の吹き出しの中だけ
    //  （v2.12.0 でヘッダの極小スライダーを撤去したときの決定）。器に戻す。
    fontSlider.setVisible (false);
    zoomSlider.setVisible (false);
    tuner.setVisible (true);     // 1つずつ で譲ったときのために、必ず戻す

    fxWarnArea = {};                              // v2.8.0: 案内帯はかんたんモード専用

    // v2.12.0 ★左列の高さを「余っている分だけ」に直した。
    //  それまでは チューナー160 + パネル166×3 + 隙間 = top+676 の**固定**で、
    //  top=128・H=790 のとき既に 14px はみ出していた(3段目の数値が窓の縁に
    //  張り付いていたのはこれ)。文字を大きくしてヘッダが3段になると、
    //  そのぶん丸ごと下へ押し出されて数値が切れる。
    //  高さは残りから逆算する。ツマミが少し小さくなっても、切れるよりは良い。
    const int colBottom = H - 8;
    const int availLeft = juce::jmax (360, colBottom - top);
    const int tunerH    = 240;
    const int panelH    = juce::jmax (120, (availLeft - tunerH - gap * 3) / 3);
    tuner.setBounds (leftX, y, leftW, tunerH);     // v1.8.3: チューナーを圧縮し3行を同高に
    y += tunerH + gap;

    cleanArea = { leftX, y, leftW, panelH }; y += panelH + gap;
    dynArea   = { leftX, y, leftW, panelH }; y += panelH + gap;
    toneArea  = { leftX, y, leftW, panelH };       // v1.8.3: 他行と同高=ノブ同径

    // v2.3.0: ポップ/リップを追加して7ノブに(左列を520pxへ広げて径を確保)
    // v2.6.0: ジー音(電源ハムの自動除去)を掃除セクションへ追加して8ノブ
    placeRow (cleanArea, { &gate, &lowCut, &mudK, &harshK, &denoiseK, &popK, &lipK, &humK });
    // v2.4.0: マイク音量(入力トリム)と音量キープ(Vocal Rider相当)を追加して7ノブ
    placeRow (dynArea,   { &inGainK, &proxK, &comp1K, &comp2K, &attackK, &releaseK, &deessK, &rideK });
    // v1.8.3: 音色のノブ径を他セクション(5ノブ行)と同径化。
    // placeRow は area幅をノブ数で等分するため、4ノブだと1本あたりが広く=大きくなる。
    // ダミー1枠ぶん右に余白を確保して5等分にそろえ、実ノブは左4枠に置く。
    // v2.4.0: なめらか を音色セクションの先頭に追加(6ノブ)
    // v2.6.0: ことば(子音エンハンサー)を追加して7ノブ(他セクションと同数)
    placeRow (toneArea, { &resK, &pickK, &consK, &presenceK, &airK, &warmthK, &sustainK, &ringK });

    // ---- right column: dynamic EQ (top) + OUTPUT / SPACE (bottom) ----
    const int eqX = leftX + leftW + 12;
    const int rW  = W - pad - eqX;

    // v1.8.3: 下部は背景(季節/オーロラ)が見える帯。
    // v2.12.0: 文字が大きくてヘッダが3段のときは、この飾りの帯を先に譲る
    //          (飾りより、ツマミの名前と数値が切れないことが先)。
    const int kBgStrip = (rows == 3 ? 12 : 46);
    spaceArea = { eqX, H - kBgStrip - 158, rW, 158 };
    // v2.0.0: サビリフトを仕上げ列の末尾に追加(8ノブ)
    placeRow (spaceArea, { &makeupK, &mixK, &widthK, &doublerK, &delayK, &revSizeK, &revMixK, &liftK });
    // v1.6.0: reverb-type selector lives in the section-4 header (both modes)
    // v3.0-c ★ここも固定席(getRight()-178 から 170px / 見出しは -274 から 90px)
    //  だった。文字を150%にすると見出しもコンボの中身も伸びて、左隣の
    //  「テンポフィット」に食い込む（ui_fit が検出）。実測して右から詰める。
    {
        const int hy = spaceArea.getY() + 3;
        int rx = spaceArea.getRight() - 8;
        int cbW = 170;
        if (lnf != nullptr)
        {
            const auto cf = lnf->getComboBoxFont (revTypeBox);
            int longest = 0;
            for (int i = 0; i < revTypeBox.getNumItems(); ++i)
                longest = juce::jmax (longest, juce::GlyphArrangement::getStringWidthInt (
                                                   cf, revTypeBox.getItemText (i)));
            cbW = juce::jmax (120, longest + 46);      // 矢印と余白
        }
        const int cbH = juce::jmax (22, juce::roundToInt (22.0f * juce::jmin (1.35f, fRatio)));
        revTypeBox.setBounds (rx - cbW, hy, cbW, cbH);
        rx -= cbW + 8;
        const int labW = juce::GlyphArrangement::getStringWidthInt (
            cfont (11.5f, true),
            language->T ("\xe3\x81\xb2\xe3\x81\xb3\xe3\x81\x8d\xe3\x81\xae\xe7\xa8\xae\xe9\xa1\x9e", "Reverb type")) + 6;
        revTypeLabArea = { rx - labW, hy, labW, cbH };
        revHeaderLeft  = rx - labW - 10;              // ここより左が「テンポフィット」の取り分
    }

    seqArea = { eqX, top, rW, spaceArea.getY() - gap - top };

    // knob strip pinned to the bottom of the EQ panel
    auto knobStrip = seqArea.withTrimmedTop (seqArea.getHeight() - 118).reduced (8, 4);
    eqGraphArea   = seqArea.reduced (12).withTrimmedTop (16).withTrimmedBottom (140);
    eqGraph.setBounds (eqGraphArea);

    // manual = 6 knobs across; auto = 2 knobs (v6.0.0: docked left to make room for Carbon Mastering Console)
    placeCells (knobStrip, { &seqF1K, &seqD1K, &seqF2K, &seqD2K, &seqF3K, &seqD3K });
    {
        const int eraSeq = processor.getActiveUiEra();
        if (eraSeq >= 600 && ! focusMode && seqArea.getWidth() >= 520)
        {
            auto autoRow = knobStrip.withWidth (214);
            placeCells (autoRow, { &seqAmountK, &seqFocusK });
        }
        else
        {
            const int autoW = 340;
            auto autoRow = knobStrip.withWidth (autoW)
                                    .withX (knobStrip.getX() + (knobStrip.getWidth() - autoW) / 2);
            placeCells (autoRow, { &seqAmountK, &seqFocusK });
        }
    }

    // ---- v1.4.0: effects-tab layout (same region as the EQ tab, visibility switches) ----
    {
        auto fx = seqArea.withTrimmedTop (26).reduced (10, 4);
        fx.removeFromBottom (20);                      // description strip (painted)
        analysisArea = fx.removeFromBottom (104);      // v1.9.0: taller band = Auto-Tune + Key
        fx.removeFromBottom (4);
        const int fxBandH = fx.getHeight() / 3;
        fxRow1 = fx.removeFromTop (fxBandH);
        fxRow2 = fx.removeFromTop (fxBandH);
        fxRow3 = fx;

        auto r1 = fxRow1; r1.removeFromTop (20); r1.reduce (8, 2);
        // v2.12.0 ★ここも固定幅88pxで「ボイス…」「5人ユ…」に切れていた。
        //  2列(ボイス変換/5人ユニゾン と ハモ種別/ハモだけ)の幅を実測して席を取る。
        auto bW = [lnf] (juce::TextButton& b, int fb)
            { return lnf != nullptr ? juce::jmax (fb, lnf->buttonWidthFor (b, 26, 18)) : fb; };
        //  ただし上限も要る。150% では「5人ユニゾン」だけで 248px 必要になり、
        //  素直に測ると左の4ツマミ(ダッキング/コーラス/息/エモ)の席が消える
        //  ——実際に一度そうなった。ここは**取り合い**なので上限で止め、
        //  はみ出すぶんは fitFont が文字を縮めて受け止める。
        //  (エフェクト面の本当の作り直しは v3.0 のモジュール化で行う)
        const int colA = juce::jlimit (96, 132, juce::jmax (bW (vcOnButton, 96),
                                                            bW (jnOnButton, 96)));
        const int colB = juce::jlimit (92, 124, bW (jnSoloButton, 92));
        auto vrow = r1.removeFromRight (juce::jlimit (410, r1.getWidth() * 64 / 100,
                                                      colA + colB + 12 + 300));
        // v2.0.0: 息・エモを空間セクションに追加(4ノブ)
        placeCells (r1, { &duckK, &choAmtK, &brK, &emoK });
        auto vb = vrow.removeFromLeft (colA + 8);
        vcOnButton.setBounds (vb.getX() + 4, vb.getCentreY() - 27, colA, 26);
        jnOnButton.setBounds (vb.getX() + 4, vb.getCentreY() + 1,  colA, 26);
        auto hb = vrow.removeFromLeft (colB + 4);
        jnHarmBox.setBounds (hb.getX() + 2, hb.getCentreY() - 27, colB, 26);
        jnSoloButton.setBounds (hb.getX() + 2, hb.getCentreY() + 1, colB, 26);
        placeCells (vrow, { &vcPitchK, &vcFormK, &jnMixK });

        auto r2 = fxRow2; r2.removeFromTop (20); r2.reduce (8, 2);
        auto c2 = r2.removeFromLeft (185);
        dlySyncBox.setBounds (c2.getX() + 4, c2.getCentreY() - 28, 168, 26);
        tapButton .setBounds (c2.getX() + 4, c2.getCentreY() + 4, 72, 24);
        placeCells (r2, { &bpmK, &dlyMsK, &dlyFbK, &dlyHcK });

        auto r3 = fxRow3; r3.removeFromTop (20); r3.reduce (8, 2);
        auto c3 = r3.removeFromLeft (185);
        charBox    .setBounds (c3.getX() + 4, c3.getCentreY() - 28, 168, 26);
        megaTypeBox.setBounds (c3.getX() + 4, c3.getCentreY() + 4, 168, 26);
        auto mb = r3.removeFromRight (204);
        auto mbR = mb.removeFromRight (100);
        if (processor.isStandalone())
        {
            streamButton.setBounds (mbR.getX() + 2, mbR.getCentreY() - 28, 96, 26);
            padMapButton.setBounds (mbR.getX() + 2, mbR.getCentreY() + 2,  96, 26);
            midiButton  .setBounds (mb.getX()  + 4, mb.getCentreY() - 28,  96, 26);
            stageButton .setBounds (mb.getX()  + 4, mb.getCentreY() + 2,   96, 26);
        }
        else
        {
            padMapButton.setBounds (mbR.getX() + 2, mbR.getCentreY() - 28, 96, 26);
            stageButton .setBounds (mbR.getX() + 2, mbR.getCentreY() + 2,  96, 26);
            midiButton  .setBounds (mb.getX()  + 4, mb.getCentreY() - 13,  96, 26);
        }
        placeCells (r3, { &megaAmtK, &roboFreqK, &roboMixK });

        // v1.9.0: the framed band now hosts AUTO-TUNE (left) and KEY DETECT (right).
        // The existing Krumhansl key scan feeds auto-tune's key/scale on completion.
        auto ab = analysisArea.reduced (10, 4);
        ab.removeFromTop (17);                        // section header row (painted)
        atColArea  = ab.removeFromLeft (ab.getWidth() * 60 / 100);
        ab.removeFromLeft (12);
        keyColArea = ab;

        {   // --- auto-tune column: row1 = ON/Key/Scale, row2 = Amount/Speed sliders ---
            auto col = atColArea;
            auto row1 = col.removeFromTop (28);
            col.removeFromTop (6);
            // v2.7.0: row2 を上下2段に分け、下段に「こぶし」を置く。
            // analysisArea は 104px あり、ヘッダ17 + row1(28) + 6 を引いても
            // 45px 残るので、22px ずつの2段がちょうど収まる。
            auto row2 = col.removeFromTop (22);
            col.removeFromTop (1);
            auto row3 = col.removeFromTop (22);
            // v2.12.0: 96px 固定だと「ピッチ補正」が「ピッチ…」に切れていた
            //  （ランプ20px + 余白8px を引くと 68px しか残らない）。実測に切替。
            atOnButton.setBounds (row1.removeFromLeft (
                lnf != nullptr ? juce::jmax (96, lnf->buttonWidthFor (atOnButton, 24, 14)) : 116)
                    .reduced (1, 2));
            row1.removeFromLeft (6);
            atKeyBox  .setBounds (row1.removeFromLeft (56).reduced (0, 1));
            row1.removeFromLeft (6);
            atScaleBox.setBounds (row1.reduced (0, 1));
            auto amtCell = row2.removeFromLeft (row2.getWidth() / 2);
            auto spdCell = row2;
            // v1.9.1: 英語だと "Amount"/"Speed" が 40px で見切れていた
            const int labW = language->english ? 58 : 40;
            atLabelAmt = amtCell.removeFromLeft (labW);
            atAmountSlider.setBounds (amtCell.reduced (2, 1));
            atLabelSpd = spdCell.removeFromLeft (labW);
            atSpeedSlider .setBounds (spdCell.reduced (2, 1));
            // 下段: 「こぶし」スライダー(左半分) + いま守っている表示(右半分)
            auto ornCell = row3.removeFromLeft (row3.getWidth() / 2);
            atLabelOrn = ornCell.removeFromLeft (labW);
            ornSlider.setBounds (ornCell.reduced (2, 1));
            ornStatusArea = row3;
        }

        {   // --- key-detect column: two buttons on top, result read-out painted below ---
            auto col = keyColArea;
            auto kR1 = col.removeFromTop (28);
            keyScaleButton.setBounds (kR1.removeFromLeft (juce::jmin (150, kR1.getWidth() * 52 / 100)));
            kR1.removeFromLeft (6);
            analyzeButton .setBounds (kR1);
            // v2.9.0: ここにあった「低遅延」ボタンは廃止。セッションはヒーロー帯へ。
        }
    }

    // LEARN / 学習ずみ / じどう学習: CLEAN UP パネル見出し右側に実測幅で整然と配置
    //  席順: [じどう学習] [学習ずみ] [ノイズを測る]（ui_fit が重なりと文字潰れを毎回見張る）
    {
        const int clH = 20;
        const int maxRightW = juce::jmax (220, cleanArea.getWidth() - 196);
        int lw = lnf != nullptr ? juce::jmax (86, lnf->buttonWidthFor (learnButton, clH, 12)) : 92;
        int cw = lnf != nullptr ? juce::jmax (74, lnf->buttonWidthFor (dnClearButton, clH, 12)) : 78;
        int rw = lnf != nullptr ? juce::jmax (92, lnf->buttonWidthFor (relearnBtn, clH, 12)) : 104;
        const int totalNeed = lw + 6 + cw + 6 + rw;
        if (totalNeed > maxRightW && totalNeed > 0)
        {
            const float scaleW = (float) (maxRightW - 12) / (float) (lw + cw + rw);
            lw = juce::jmax (76, juce::roundToInt ((float) lw * scaleW));
            cw = juce::jmax (68, juce::roundToInt ((float) cw * scaleW));
            rw = juce::jmax (82, maxRightW - 12 - lw - cw);
        }
        const int cy = cleanArea.getY() + 3;
        const int learnX = cleanArea.getRight() - 6 - lw;
        const int clearX = learnX - 6 - cw;
        learnButton  .setBounds (learnX, cy, lw, clH);
        dnClearButton.setBounds (clearX, cy, cw, clH);
        relearnBtn   .setVisible (eraNow >= 300 || showAllKnobs);
        const int relearnX = dnClearButton.isVisible() ? (clearX - 6 - rw) : (learnX - 6 - rw);
        relearnBtn   .setBounds (relearnX, cy, rw, clH);
    }
    // v3.0「つぶさない」: 音量そろえの見出し右。幅は実測（文字が切れないように）
    {
        const int h = juce::jmax (20, juce::roundToInt (20.0f * juce::jmin (1.35f, fRatio)));
        const int w = lnf != nullptr ? juce::jmax (110, lnf->buttonWidthFor (crushBtn, h, 18)) : 130;
        crushBtn.setVisible (eraNow >= 300 || showAllKnobs);
        crushBtn.setBounds (dynArea.getRight() - 8 - w, dynArea.getY() + 3, w, h);
        crushReadArea = { dynArea.getRight() - 8 - w - 76, dynArea.getY() + 3, 72, h };
    }
    // (v1.5.0: auto-setup buttons moved to the hero band above the columns)
    // TEMPO FIT: v2.8.0 ★位置を直した。
    // 右端に置いていたが、同じ場所に「ひびきの種類」プルダウン
    // (getRight()-178 から 170px) があり、110px のうち 108px が下敷きに
    // なっていた。プルダウンのほうが手前なので、押すとプルダウンが開く＝
    // **このボタンは事実上押せなかった**。
    // 右側はプルダウンとその見出し(getRight()-274 から 90px)で埋まっているので、
    // パネル見出し「4 ひろがり・仕上げ」の右隣、左寄りの空き地へ移す。
    // v2.12.0: この行の固定幅(110/56/100/72)も実測に置き換え。「EQ OFF」が
    //  72px に対して 86px 必要で、150% で「EQ O…」になっていた。
    const int tabH = juce::jmax (20, juce::roundToInt (20.0f * juce::jmin (1.35f, fRatio)));
    auto fitW = [lnf] (juce::TextButton& b, int h, int fb, int padPx = 16)
        { return lnf != nullptr ? juce::jmax (fb, lnf->buttonWidthFor (b, h, padPx)) : fb; };

    // v2.12.0 ★x+168 の固定席をやめた。パネル見出し「4 ひろがり・仕上げ」は
    //  cfont(13.5) ＝ 文字サイズに追随するので、150% では 168px の席まで
    //  伸びてボタンと重なり「仕上ゲンポフィット」と読めていた。
    //  見出しの実幅を測って、その右隣に置く。
    {

        const int powerW = fitW (reverbPower, tabH, 156);
        reverbPower.setBounds (spaceArea.getX() + 12, spaceArea.getY() + 3, powerW, tabH);
        const int tfX = reverbPower.getRight() + 14;
        const int tfW = fitW (tempoFitButton, tabH, 110);
        // 入り切らないときは、まず**見出し「ひびきの種類」を譲る**。
        //  コンボには中身（ノーマル/ルーム/…）が出ていて、触れば説明も出るので、
        //  見出しが無くても意味は取れる。押せないボタンを作るよりは良い。
        if (tfX + tfW > revHeaderLeft)
        {
            revHeaderLeft += revTypeLabArea.getWidth() + 10;
            revTypeLabArea = {};
        }
        tempoFitButton.setBounds (tfX, spaceArea.getY() + 3, tfW, tabH);
        tempoFitButton.setVisible (tfX + tfW <= revHeaderLeft);
        if (! revTypeBox.isVisible()) revTypeLabArea = {};
    }
    // Smart EQ mode + on/off: top-right inside the panel header (EQ tab only)
    {
        // 「EQ ON」と「EQ OFF」で幅が変わるので、広いほう(OFF)で席を取る
        //  ——押すたびに箱の幅が動くのは、それ自体が落ち着かない。
        const int wOn = fitW (seqOnButton, tabH, 72) + 10;
        seqOnButton.setBounds (seqArea.getRight() - 6 - wOn, seqArea.getY() + 3, wOn, tabH);
        seqModeBox .setBounds (seqOnButton.getX() - 6 - 84,  seqArea.getY() + 2, 84, tabH + 1);
    }
    // right-column tabs + v5.9.0 quick singing assist buttons: left-to-center of the panel header
    {
        int tx = seqArea.getX() + 10;
        const int we = fitW (tabEqButton, tabH, 56);
        tabEqButton.setBounds (tx, seqArea.getY() + 3, we, tabH); tx += we + 8;
        const int wf = fitW (tabFxButton, tabH, 100);
        tabFxButton.setBounds (tx, seqArea.getY() + 3, wf, tabH); tx += wf + 10;

        const int eraQuick = processor.getActiveUiEra();
        const bool wantQuick = (! isOverview() && advancedMode && ! focusMode && eraQuick >= 590);
        const int rightLimit = (seqModeBox.isVisible() ? seqModeBox.getX() - 8 : seqArea.getRight() - 10);
        const int wSkill = fitW (singSkillBtn, tabH, 92);
        const int wPitch = fitW (quickPitchBtn, tabH, 88);
        const int wSafu  = fitW (detailMicSafuBtn, tabH, 106);
        const bool fitSkill = wantQuick && (tx + wSkill <= rightLimit);
        singSkillBtn.setBounds (tx, seqArea.getY() + 3, wSkill, tabH);
        singSkillBtn.setVisible (fitSkill);
        tx += wSkill + 6;
        const bool fitPitch = fitSkill && (tx + wPitch <= rightLimit);
        quickPitchBtn.setBounds (tx, seqArea.getY() + 3, wPitch, tabH);
        quickPitchBtn.setVisible (fitPitch);
        tx += wPitch + 6;
        const bool fitSafu = fitPitch && (tx + wSafu <= rightLimit);
        detailMicSafuBtn.setBounds (tx, seqArea.getY() + 3, wSafu, tabH);
        detailMicSafuBtn.setVisible (fitSafu);
    }

    // red lamps at knob centres (after every knob has its bounds)
    placeLamp (lampGate, gate);
    placeLamp (lampDn,   denoiseK);
    placeLamp (lampDs,   deessK);
    placeLamp (lampDbl,  doublerK);
    placeLamp (lampDly,  delayK);
    placeLamp (lampRev,  revMixK);
    placeLamp (lampMega, megaAmtK);
    placeLamp (lampCho,  choAmtK);
    placeLamp (lampRobo, roboMixK);
}

//==============================================================================
// Editor: owns LookAndFeel and scales the whole GUI proportionally.
// The content lives at a fixed base size in its own coordinate space; we apply
// an affine scale so knobs, panels, AND text all grow together by ratio.
//==============================================================================
//==============================================================================
// v1.7.0 theme cross-switch (header). A compact 5-cell "plus": centre = neutral,
// left = yuru-kawa; right/up/down are reserved for future themes (they fall back
// to neutral for now). Clicking a cell recolours the whole UI palette at once.
juce::Rectangle<int> VocalGzzioContent::crossHit (int idx) const
{
    // v2.4.0: ＊型グリッド + 中央N をやめ、上段=テーマ6枚のチップ / 下段=大きな
    //         「かんたんモード」スイッチ、という素直な2段にした。
    // v2.12.0 ★上段のテーマチップ6枚をここから外した。
    //   理由は resized() に書いたとおり2つ。(1) ヘッダ1段目に 368px の帯を
    //   右から重ねていたため「Band」が下敷きになって消えていた。
    //   (2) チップの文字は 11.5px 固定で、文字サイズを上げても大きくならず、
    //       いちばん読みにくい文字がいちばん良い席に座っていた。
    //   テーマは「文字・見た目」の吹き出しへ移し、大きな字で選べるようにした。
    //   ここに残るのは 6 = かんたんモードのスイッチだけ。
    if (idx == 6) return crossArea;
    return {};        // 0..5 は席を持たない(空矩形は contains() が必ず false)
}

// v2.12.0: 旧 v1.7.0 の「＊型アイコン版テーマスイッチ」(drawCrossSwitch) を削除した。
//  v2.4.0 でチップ版に置き換わってから一度も呼ばれておらず、しかも中の色表に
//  「2 軽量」「4 ゆるふわ軽量」という**もう存在しないモード**が残っていた。
//  読む人を惑わせるだけなので、実装ごと消す（履歴は git にある）。


void VocalGzzioContent::applyThemeToKnobs()
{
    // Push the per-theme arc colour into the shared LookAndFeel (owned by the
    // editor). Runs AFTER Palette::applyTheme, so Palette::ice already holds the
    // correct per-theme mint.
    if (auto* l = dynamic_cast<GzzioLnF*> (&getLookAndFeel()))
    {
        l->setThemeArc (Palette::ice);
        l->setUseKawaiiFont ((juiceTheme() || (knobInnerArtOn && pastelTheme())) && getGlobalLanguageId() <= 1);
        const int legId = processor.getLegacyVersionId();
        const int kStyle = (legId > 0)        ? getLegacyVersionSpec (legId).knobStyle
                         : liteMode           ? 5   // ⚡ 軽量モード: 最新世代のみ超高速フラットベクターダイヤル
                         : themeMode == 19    ? 8   // 🕰️ 初代 v1.0.0 クリーム・フラットリング
                         : juiceTheme()       ? 1   // 🌸 ゆるふわ: フルーツジュース硝子ダイヤル常時有効
                         : liverTheme()       ? 2   // V-Liver (Couture Cosmetics) jewel/star dial
                         : ! knobInnerArtOn   ? 0   // ★ モダン・プロスタジオ精密削り出しダイヤル（既定）
                         : oceanStarTheme()   ? 6   // 🌌🌊 星空・海・黄昏コレクション: 天球ガラスオーブ＆アストロラーベ金環ダイヤル
                         : themeMode == 9     ? 3   // Studio Pro movement dial
                         : themeMode == 6     ? 4   // Cyber Neon dual-ring dial
                                              : 0;
        l->setKnobStyle (kStyle);
    }

    // ★ テーマ切替時に、コンストラクタで固定されていた全ボタンの配色も現在の Palette で一斉更新する
    //   標準プロスタジオモード(!knobInnerArtOn)では 60-30-10 色階層（主役CTA=アンバー、選択状態=ブルー/グリーン、通常=マットパネル）に統一し、虹色の乱立を防止
    const bool lightTheme = Palette::panel.getPerceivedBrightness() > 0.55f;
    const bool cleanStudio = ! knobInnerArtOn;
    for (auto* ch : getChildren())
    {
        if (auto* btn = dynamic_cast<juce::TextButton*> (ch))
        {
            btn->setColour (juce::TextButton::buttonColourId,   Palette::panel2);
            btn->setColour (juce::TextButton::buttonOnColourId, Palette::green);
            btn->setColour (juce::TextButton::textColourOffId,  Palette::ink);
            btn->setColour (juce::TextButton::textColourOnId,   Palette::readableOn (Palette::green));
        }
    }

    const auto sceneOnCol = cleanStudio ? Palette::blue : Palette::yellow;
    songSetupButton.setColour (juce::TextButton::buttonColourId,  Palette::yellow);
    songSetupButton.setColour (juce::TextButton::textColourOffId, Palette::readableOn (Palette::yellow));
    autoSetupButton.setColour (juce::TextButton::buttonColourId,  (cleanStudio || lightTheme) ? Palette::panel2 : Palette::ice.withAlpha (0.22f));
    autoSetupButton.setColour (juce::TextButton::textColourOffId, Palette::ink);
    checkupButton  .setColour (juce::TextButton::buttonColourId,  (cleanStudio || lightTheme) ? Palette::panel2 : Palette::ice.withAlpha (0.20f));
    checkupButton  .setColour (juce::TextButton::textColourOffId, Palette::ink);
    resetButton    .setColour (juce::TextButton::buttonColourId,  cleanStudio ? Palette::panel2 : Palette::salmon);
    resetButton    .setColour (juce::TextButton::textColourOffId, cleanStudio ? Palette::ink    : juce::Colours::white);
    abA            .setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
    abA            .setColour (juce::TextButton::textColourOnId,   Palette::readableOn (Palette::yellow));
    abB            .setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
    abB            .setColour (juce::TextButton::textColourOnId,   Palette::readableOn (Palette::yellow));
    sceneSolo      .setColour (juce::TextButton::buttonOnColourId, sceneOnCol);
    sceneSolo      .setColour (juce::TextButton::textColourOnId,   Palette::readableOn (sceneOnCol));
    sceneTalk      .setColour (juce::TextButton::buttonOnColourId, sceneOnCol);
    sceneTalk      .setColour (juce::TextButton::textColourOnId,   Palette::readableOn (sceneOnCol));
    sceneBand      .setColour (juce::TextButton::buttonOnColourId, sceneOnCol);
    sceneBand      .setColour (juce::TextButton::textColourOnId,   Palette::readableOn (sceneOnCol));
    learnButton    .setColour (juce::TextButton::buttonColourId,  (cleanStudio || lightTheme) ? Palette::panel2 : Palette::green.withAlpha (0.18f));
    learnButton    .setColour (juce::TextButton::textColourOffId, Palette::ink);
    relearnBtn     .setColour (juce::TextButton::buttonOnColourId, Palette::green);
    crushBtn       .setColour (juce::TextButton::buttonOnColourId, Palette::green);
    sessionButton  .setColour (juce::TextButton::buttonOnColourId, Palette::green);
    sessionButton  .setColour (juce::TextButton::textColourOnId,   Palette::readableOn (Palette::green));
    reverbPower    .setColour (juce::TextButton::buttonOnColourId, Palette::green);
    atOnButton     .setColour (juce::TextButton::buttonOnColourId, Palette::blue);
    jnOnButton     .setColour (juce::TextButton::buttonOnColourId, cleanStudio ? Palette::blue : Palette::yellow);
    vcOnButton     .setColour (juce::TextButton::buttonOnColourId, cleanStudio ? Palette::ice  : Palette::salmon);
    tabEqButton    .setColour (juce::TextButton::buttonOnColourId, Palette::blue);
    tabFxButton    .setColour (juce::TextButton::buttonOnColourId, Palette::blue);
    singSkillBtn   .setColour (juce::TextButton::buttonOnColourId, Palette::green);
    singSkillBtn   .setColour (juce::TextButton::textColourOnId,   Palette::readableOn (Palette::green));
    quickPitchBtn  .setColour (juce::TextButton::buttonOnColourId, Palette::blue);
    quickPitchBtn  .setColour (juce::TextButton::textColourOnId,   Palette::readableOn (Palette::blue));
    tempoFitButton .setColour (juce::TextButton::buttonColourId,  (cleanStudio || lightTheme) ? Palette::panel2 : Palette::blue.withAlpha (0.18f));
    keyScaleButton .setColour (juce::TextButton::buttonColourId,  (cleanStudio || lightTheme) ? Palette::panel2 : Palette::ice.withAlpha (0.18f));
    analyzeButton  .setColour (juce::TextButton::buttonColourId,  (cleanStudio || lightTheme) ? Palette::panel2 : Palette::blue.withAlpha (0.18f));
    midiButton     .setColour (juce::TextButton::buttonColourId,  (cleanStudio || lightTheme) ? Palette::panel2 : Palette::green.withAlpha (0.18f));
    routeButton    .setColour (juce::TextButton::buttonColourId,  (cleanStudio || lightTheme) ? Palette::panel2 : Palette::blue.withAlpha (0.20f));
    stageButton    .setColour (juce::TextButton::buttonColourId,  (cleanStudio || lightTheme) ? Palette::panel2 : Palette::yellow.withAlpha (0.22f));
    streamButton   .setColour (juce::TextButton::buttonColourId,  (cleanStudio || lightTheme) ? Palette::panel2 : Palette::salmon.withAlpha (0.18f));
    tapButton      .setColour (juce::TextButton::buttonColourId,  (cleanStudio || lightTheme) ? Palette::panel2 : Palette::blue.withAlpha (0.18f));
    for (auto& power : overviewSectionPower)
    {
        power.setColour (juce::TextButton::buttonOnColourId, Palette::green);
        power.setColour (juce::TextButton::textColourOnId,   Palette::readableOn (Palette::green));
    }
    tuner.refreshLanguage();
    updateOverviewState();

    // Label / Slider text colours are assigned once at construction, so after a
    // theme switch they keep the OLD theme's ink and vanish (e.g. light text on
    // the light yuru-kawa cards). Refresh every child's text colours here.
    for (auto* ch : getChildren())
    {
        if (auto* lbl = dynamic_cast<juce::Label*> (ch))
            lbl->setColour (juce::Label::textColourId, Palette::ink);
        if (auto* sl = dynamic_cast<juce::Slider*> (ch))
        {
            sl->setColour (juce::Slider::textBoxTextColourId,       Palette::ink);
            sl->setColour (juce::Slider::textBoxOutlineColourId,    Palette::panelLn);
            sl->setColour (juce::Slider::textBoxBackgroundColourId, lightTheme ? juce::Colours::white.withAlpha (0.82f) : Palette::track.withAlpha (0.35f));
        }
        ch->repaint();
    }
}

void VocalGzzioContent::forceSeason (int s)
{
    // v1.8.3: 季節は15秒周期。各季の中央(遷移と重ならない位置)へ合わせる
    themePainter.animT = 15.0f * (float) juce::jlimit (0, 3, s) + 6.0f;
    themePainter.freezeTime = true;          // 検証: この季節で固定
    repaint();
}

// v1.8.0: re-apply every user-facing string in the current language (language->english).
// Painted strings switch automatically; widgets that cached text are re-set here.
void VocalGzzioContent::refreshLanguage()
{
    // Rebuild text without notifying attachments: language changes must not alter sound.
    checkupButton.setButtonText (language->checkup_label());
    checkupButton.setTooltip (language->checkup_tip());
    miniBarButton.setButtonText (language->T ("ミニバー", "Mini-Bar"));
    miniBarButton.setTooltip (language->T ("OBSや歌詞・コメント欄の隅に置けるコンパクトな配信ミニバー画面（520×115px・最前面ピン留め可）に切り替えます。",
                                           "Switch to the compact Streaming Mini-Bar (520x115 px, optional Always-on-Top pin) for OBS, lyrics, and chat."));
    crushBtn.setButtonText (language->crush_label());
    crushBtn.setTooltip (language->crush_tip());
    dnClearButton.setButtonText (language->dnlearn_done());
    dnClearButton.setTooltip (language->dnclear_tip());
    seqOnButton.setTooltip (language->seq_on_tip());
    const int eqMode = seqModeBox.getSelectedId();
    seqModeBox.clear (juce::dontSendNotification);
    seqModeBox.addItem (language->seq_mode_auto(), 1);
    seqModeBox.addItem (language->seq_mode_manual(), 2);
    seqModeBox.setSelectedId (eqMode, juce::dontSendNotification);
    seqModeBox.setTooltip (language->seq_mode_tip());
    sessionButton.setButtonText (language->session_label());
    sessionButton.setTooltip (language->session_tip());
    sizePopBtn.setTooltip (language->fontsize_tip());
    modPopBtn.setTooltip (language->mods_tip());
    tuningPopBtn.setTooltip (language->T ("大きな音程表示を開きます。ギターの弦を一本ずつ合わせるときにも使えます。", "Opens the large pitch display. Use guitar tuning to tune one string at a time."));
    focusCompare.setButtonText (language->compare_label());
    focusCompare.setTooltip (language->compare_tip());
    fontSliderLabel.setText (language->fontsize_label(), juce::dontSendNotification);
    fontSliderLabel.setTooltip (language->fontsize_tip());
    fontSlider.setTooltip (language->fontsize_tip());
    zoomSliderLabel.setText (language->zoom_label(), juce::dontSendNotification);
    zoomSliderLabel.setTooltip (language->zoom_tip());
    zoomSlider.setTooltip (language->zoom_tip());
    autoSetupButton.setTooltip (language->autoset_tip());
    songSetupButton.setTooltip (language->autoset_sing_tip());
    tempoFitButton.setTooltip (language->tempofit_tip());
    keyScaleButton.setTooltip (language->keyscale_tip());
    analyzeButton.setTooltip (language->chord_tip());
    tapButton.setTooltip (language->tap_tip());
    revTypeBox.setTooltip (language->rev_type_tip());
    dlySyncBox.setTooltip (language->dly_sync_tip());
    megaTypeBox.setTooltip (language->mega_type_tip());
    atKeyBox.setTooltip (language->at_on_tip());
    resetButton.setTooltip (language->T ("全てのツマミを初期値に戻します", "Returns every knob to its default value") + "\n" + language->note_reset());
    updateNotice.setTooltip (language->T ("最新バージョンのダウンロードページ（GitHub Releases）を開きます。",
                                          "Opens the latest release download page (GitHub Releases)."));
    if (latestUpdateTag.isNotEmpty())
        updateNotice.setButtonText (language->T ("🆙 新しいバージョン ", "🆙 Version ")
                                    + latestUpdateTag
                                    + language->T (" を公開中 → クリックで入手", " is out -> click to get it"));
    outVolK.label.setText (language->T ("最終音量", "OUT VOL"), juce::dontSendNotification);
    outVolK.slider.setTooltip (language->T ("全体の最終音量を0%〜250%（100%=標準等倍）で音質劣化なく直感的に調整します。",
                                            "Adjusts final output volume cleanly from 0% to 250% (100% = unity) with zero saturation loss."));
    updateABButtons();
    for (auto* lamp : { &lampGate, &lampDn, &lampDbl, &lampDly, &lampDs, &lampRobo, &lampCho, &lampRev, &lampMega })
        lamp->btn.setTooltip (language->lamp_tip());
   #if VOCALGZZIO_TRIAL
    saveButton.setTooltip (language->trial_nosave());
    loadButton.setTooltip (language->trial_nosave());
   #else
    saveButton.setTooltip (language->T ("今の設定をファイルに保存します", "Save current settings to a file"));
    loadButton.setTooltip (language->T ("保存した設定ファイルを読み込みます", "Load settings from a saved file"));
   #endif
    // Transient messages belong to the old language; subsequent status updates repopulate them.
    infoText.clear();
    fxInfoText.clear();
    autoSetupMsg.clear();
    keyScaleMsg.clear();
    dnLearnMsgPending.clear();

    const int sourceId = srcModeBox.getSelectedId();
    srcModeBox.clear (juce::dontSendNotification);
    srcModeBox.addItem (language->src_uta(), 1);
    srcModeBox.addItem (language->src_gita(), 2);
    srcModeBox.addItem (language->src_shaberi(), 3);
    srcModeBox.addItem (language->src_hikigatari(), 4);
    srcModeBox.setSelectedId (sourceId, juce::dontSendNotification);
    srcModeBox.setTooltip (language->src_tip());
    learnButton.setButtonText (language->T ("ノイズを測る", "Learn noise"));
    learnButton.setTooltip (language->learn_tip() + "\n" + language->note_learn());
    relearnBtn.setButtonText (language->dn_relearn_label());
    relearnBtn.setTooltip (language->dn_relearn_tip());
    // v2.8.0: 英語UIへ切り替えたときに案内帯も訳す
    fxWarnButton.setButtonText (language->fxwarn_label());
    fxWarnButton.setTooltip (language->fxwarn_tip());
    // v2.12.0: ここが抜けていて、ブランド(英語)で「Text・見た目」と混ざっていた
    sizePopBtn.setButtonText (language->look_label());
    modPopBtn.setButtonText (language->mods_label());
    pathRail.refreshText();       // v3.0-c 常設列（見出し・8枚の名前とひとこと）

    gate.label.setText (language->T ("\xe3\x82\xb2\xe3\x83\xbc\xe3\x83\x88", "GATE"), juce::dontSendNotification);
    gate.slider.setTooltip (language->gate_tip());
    lowCut.label.setText (language->T ("\xe3\x83\xad\xe3\x83\xbc\xe3\x82\xab\xe3\x83\x83\xe3\x83\x88", "LOW CUT"), juce::dontSendNotification);
    lowCut.slider.setTooltip (language->lowcut());
    mudK.label.setText (language->T ("\xe3\x81\x93\xe3\x82\x82\xe3\x82\x8a", "MUD"), juce::dontSendNotification);
    mudK.slider.setTooltip (language->mud());
    harshK.label.setText (language->T ("\xe3\x82\xad\xe3\x83\xb3\xe3\x82\xad\xe3\x83\xb3", "HARSH"), juce::dontSendNotification);
    harshK.slider.setTooltip (language->harsh());
    denoiseK.label.setText (language->T ("\xe3\x83\x8e\xe3\x82\xa4\xe3\x82\xba\xe9\x99\xa4\xe5\x8e\xbb", "DENOISE"), juce::dontSendNotification);
    denoiseK.slider.setTooltip (language->denoise_tip());
    comp1K.label.setText (language->T ("\xe3\x83\x94\xe3\x83\xbc\xe3\x82\xaf\xe5\x9c\xa7\xe7\xb8\xae", "PEAK"), juce::dontSendNotification);
    comp1K.slider.setTooltip (language->comp1_tip());
    comp2K.label.setText (language->T ("\xe3\x81\xaa\xe3\x82\x89\xe3\x81\x97\xe5\x9c\xa7\xe7\xb8\xae", "LEVELER"), juce::dontSendNotification);
    comp2K.slider.setTooltip (language->comp2_tip());
    attackK.label.setText (language->T ("\xe3\x82\xa2\xe3\x82\xbf\xe3\x83\x83\xe3\x82\xaf", "ATTACK"), juce::dontSendNotification);
    attackK.slider.setTooltip (language->attack());
    releaseK.label.setText (language->T ("\xe3\x83\xaa\xe3\x83\xaa\xe3\x83\xbc\xe3\x82\xb9", "RELEASE"), juce::dontSendNotification);
    releaseK.slider.setTooltip (language->release());
    deessK.label.setText (language->T ("\xe3\x82\xb5\xe8\xa1\x8c\xe3\x81\x8a\xe3\x81\x95\xe3\x81\x88", "DE-ESS"), juce::dontSendNotification);
    deessK.slider.setTooltip (language->deess());
    presenceK.label.setText (language->T ("\xe3\x83\x8c\xe3\x82\xb1\xe6\x84\x9f", "PRESENCE"), juce::dontSendNotification);
    presenceK.slider.setTooltip (language->presence());
    airK.label.setText (language->T ("\xe3\x82\xad\xe3\x83\xa9\xe3\x82\xad\xe3\x83\xa9", "AIR"), juce::dontSendNotification);
    airK.slider.setTooltip (language->air());
    ringK.label.setText (language->ring_label(), juce::dontSendNotification);
    ringK.slider.setTooltip (language->ring_tip());
    warmthK.label.setText (language->T ("\xe3\x81\x82\xe3\x81\x9f\xe3\x81\x9f\xe3\x81\x8b\xe3\x81\xbf", "WARMTH"), juce::dontSendNotification);
    warmthK.slider.setTooltip (language->warmth());
    sustainK.label.setText (language->T ("\xe3\x81\xae\xe3\x81\xb3", "SUSTAIN"), juce::dontSendNotification);
    sustainK.slider.setTooltip (language->sustain_tip());
    makeupK.label.setText (language->T ("\xe4\xbb\x95\xe4\xb8\x8a\xe3\x81\x92\xe9\x9f\xb3\xe9\x87\x8f", "MAKEUP"), juce::dontSendNotification);
    makeupK.slider.setTooltip (language->makeup());
    mixK.label.setText (language->T ("\xe3\x82\xa8\xe3\x83\x95\xe3\x82\xa7\xe3\x82\xaf\xe3\x83\x88\xe9\x87\x8f", "FX MIX"), juce::dontSendNotification);
    mixK.slider.setTooltip (language->mix());
    widthK.label.setText (language->T ("\xe3\x81\xb2\xe3\x82\x8d\xe3\x81\x8c\xe3\x82\x8a", "WIDTH"), juce::dontSendNotification);
    widthK.slider.setTooltip (language->width());
    doublerK.label.setText (language->T ("\xe3\x81\x8b\xe3\x81\x95\xe3\x81\xad", "DOUBLER"), juce::dontSendNotification);
    doublerK.slider.setTooltip (language->doubler());
    delayK.label.setText (language->T ("\xe3\x82\x84\xe3\x81\xbe\xe3\x81\xb3\xe3\x81\x93", "ECHO"), juce::dontSendNotification);
    delayK.slider.setTooltip (language->delay_tip());
    revSizeK.label.setText (language->T ("\xe9\x83\xa8\xe5\xb1\x8b\xe3\x81\xae\xe5\xba\x83\xe3\x81\x95", "ROOM SIZE"), juce::dontSendNotification);
    revSizeK.slider.setTooltip (language->revsize());
    revMixK.label.setText (language->T ("\xe3\x81\xb2\xe3\x81\xb3\xe3\x81\x8d", "REVERB"), juce::dontSendNotification);
    revMixK.slider.setTooltip (language->revmix());
    seqAmountK.label.setText (language->seq_amount_label(), juce::dontSendNotification);
    seqAmountK.slider.setTooltip (language->seq_amount_tip());
    seqFocusK.label.setText (language->seq_focus_label(), juce::dontSendNotification);
    seqFocusK.slider.setTooltip (language->seq_focus_tip());
    seqF1K.label.setText (language->seq_freq_label(), juce::dontSendNotification);
    seqF1K.slider.setTooltip (language->seq_freq_tip());
    seqD1K.label.setText (language->seq_depth_label(), juce::dontSendNotification);
    seqD1K.slider.setTooltip (language->seq_depth_tip());
    seqF2K.label.setText (language->seq_freq_label(), juce::dontSendNotification);
    seqF2K.slider.setTooltip (language->seq_freq_tip());
    seqD2K.label.setText (language->seq_depth_label(), juce::dontSendNotification);
    seqD2K.slider.setTooltip (language->seq_depth_tip());
    seqF3K.label.setText (language->seq_freq_label(), juce::dontSendNotification);
    seqF3K.slider.setTooltip (language->seq_freq_tip());
    seqD3K.label.setText (language->seq_depth_label(), juce::dontSendNotification);
    seqD3K.slider.setTooltip (language->seq_depth_tip());
    duckK.label.setText (language->duck_label(), juce::dontSendNotification);
    duckK.slider.setTooltip (language->duck_tip());
    choAmtK.label.setText (language->cho_label(), juce::dontSendNotification);
    choAmtK.slider.setTooltip (language->cho_tip());
    dlyFbK.label.setText (language->dly_fb_label(), juce::dontSendNotification);
    dlyFbK.slider.setTooltip (language->dly_fb_tip());
    dlyHcK.label.setText (language->dly_hc_label(), juce::dontSendNotification);
    dlyHcK.slider.setTooltip (language->dly_hc_tip());
    megaAmtK.label.setText (language->mega_amt_label(), juce::dontSendNotification);
    megaAmtK.slider.setTooltip (language->mega_amt_tip());
    roboFreqK.label.setText (language->robo_freq_label(), juce::dontSendNotification);
    roboFreqK.slider.setTooltip (language->robo_freq_tip());
    roboMixK.label.setText (language->robo_mix_label(), juce::dontSendNotification);
    roboMixK.slider.setTooltip (language->robo_mix_tip());
    vcPitchK.label.setText (language->vc_pitch_label(), juce::dontSendNotification);
    vcPitchK.slider.setTooltip (language->vc_pitch_tip());
    vcFormK.label.setText (language->vc_form_label(), juce::dontSendNotification);
    vcFormK.slider.setTooltip (language->vc_form_tip());
    jnMixK.label.setText (language->jn_mix_label(), juce::dontSendNotification);
    jnMixK.slider.setTooltip (language->jn_mix_tip());
    bpmK.slider.setTooltip (language->bpm_tip());
    dlyMsK.slider.setTooltip (language->dly_ms_tip());

    sceneSolo.setButtonText (language->scene_solo());
    sceneTalk.setButtonText (language->scene_talk());
    sceneBand.setButtonText (language->T ("バンド", "Band"));
    saveButton.setButtonText (language->T ("保存", "Save"));
    loadButton.setButtonText (language->T ("読込", "Load"));
    resetButton.setButtonText (language->T ("初期化", "Reset"));
    autoSetupButton.setButtonText (language->autoset_label());
    songSetupButton.setButtonText (advancedMode ? language->autoset_sing_label() : language->easy_sing_label());
    tempoFitButton .setButtonText (language->tempofit_label());
    keyScaleButton .setButtonText (language->keyscale_label());
    analyzeButton  .setButtonText (language->chord_label());
    tabFxButton    .setButtonText (language->fx_tab_fx());
    singSkillBtn   .setButtonText (language->sing_skill_label());
    singSkillBtn   .setTooltip    (language->sing_skill_tip());
    quickPitchBtn  .setButtonText (language->quick_pitch_label());
    quickPitchBtn  .setTooltip    (language->quick_pitch_tip());
    detailMicSafuBtn.setButtonText (processor.getMicSafuModeName (language->english));
    detailMicSafuBtn.setTooltip    (language->T ("追加遅延0.0msで「あー」発声中のパリパリ・チリチリ放電音、劣化した風防スポンジのサフー共鳴尾、スピーカー擦れ歪みを除去します（クリックで OFF ➔ 標準 ➔ 強力）。",
                                                 "Zero-latency (0.0 ms) repair for mid-vowel capsule crackle, degraded foam chuffing tails, and diaphragm rub & buzz (click: OFF -> Auto -> Deep)."));
    detailMonMuteBtn.setButtonText (processor.getMonitorMute()
                                        ? language->T ("返しミュート", "Self-Mute")
                                        : language->T ("返し音: ON", "Monitor: ON"));
    detailMonMuteBtn.setTooltip    (language->T ("スタンドアロン起動時に、自分のヘッドホン／スピーカーへの返し音だけをミュートします（配信出力や録音はそのまま継続）。自分の生声やオーディオIFのダイレクトモニターと重なって二重に聴こえる時にONにしてください。",
                                                 "Mutes local headphone/speaker self-monitoring in Standalone while keeping Stream Output and recording active."));
    detailMuteBtn.setTooltip       (language->T ("マイク出力を8msの滑らかなフェードで即座に無音化します（咳払い・くしゃみ・急な通話時にポップノイズゼロで消音。VST3/REAPER・単体起動版の両方で動作）。",
                                                 "Smoothly mutes microphone output in 8 ms with zero pop noise (works in both DAW VST3/AU and Standalone)."));
    detailLiteBtn.setTooltip       (language->T ("音声DSPの重い副次ステージと画面アニメーションを一括で超軽量ライブモードへ切り替え、REAPER等でのCPU負荷を約75〜85%削減します。",
                                                 "Switches both heavy secondary DSP stages and UI animations into True Ultra-Lite Live Mode, cutting CPU load by ~75-85%."));
    globalLangBtn.setTooltip       (language->T ("表示言語を世界10言語（日本語・英語・中国語簡体/繁体・韓国語・スペイン語・ポルトガル語・フランス語・ドイツ語・インドネシア語）から切り替えます。",
                                                 "Switch UI language among 10 global music-production languages (JA / EN / ZH-Hans / ZH-Hant / KO / ES / PT / FR / DE / ID)."));
    syncQuickAssistButtons();
    vcOnButton.setButtonText (language->vc_on_label());
    jnOnButton.setButtonText (language->jn_on_label());
    vcOnButton.setTooltip (language->vc_pitch_tip());
    jnOnButton.setTooltip (language->jn_mix_tip());

    voiceBox   .setTextWhenNothingSelected (language->voice_placeholder());
    micBox     .setTextWhenNothingSelected (language->mic_placeholder());
    fillMicBox (language, micBox);                     // v1.9.0: generic mic names are bilingual
    eqPresetBox.setTextWhenNothingSelected (language->eqpreset_placeholder());
    eqPresetBox.setTooltip (language->eqpreset_tip() + "\n" + language->note_override());
    tuner.refreshLanguage();                 // v1.9.1: おんぷレール等

    // v5.0: 3軸直交プリセット（声質・発声 / マイク・環境 / 曲調・ジャンル）を日英切り替えで再構築
    {
        fillVoiceBox    (language, voiceBox);
        fillEqPresetBox (language, eqPresetBox);

        const int cKeep = charBox.getSelectedId();
        charBox.clear (juce::dontSendNotification);
        for (int i = 0; i < gzzio::kNumCharPresets; ++i) charBox.addItem (charItemName (language, i), i + 1);
        if (cKeep > 0) charBox.setSelectedId (cKeep, juce::dontSendNotification);

        fillComboFromChoiceParam (revTypeBox,  "rev_type");
        fillComboFromChoiceParam (dlySyncBox,  "dly_sync");
        fillComboFromChoiceParam (megaTypeBox, "mega_type");
    }
    charBox    .setTextWhenNothingSelected (language->char_placeholder());
    voiceBox.setTooltip (voiceBox.getSelectedId() > 0 ? voiceItemDescription (language, voiceBox.getSelectedId() - 1)
                                                      : language->voicebox_tip() + "\n" + language->note_override());
    micBox.setTooltip (micBox.getSelectedId() > 0 ? micItemDescription (language, micBox.getSelectedId() - 1)
                                                 : language->micbox_tip() + "\n" + language->note_override());
    eqPresetBox.setTooltip (eqPresetBox.getSelectedId() > 0 ? eqItemDescription (language, eqPresetBox.getSelectedId() - 1)
                                                           : language->eqpreset_tip() + "\n" + language->note_override());
    charBox.setTooltip (charBox.getSelectedId() > 0 ? charItemDescription (language, charBox.getSelectedId() - 1)
                                                   : language->char_tip());
    {
        const int hkeep = jnHarmBox.getSelectedId();
        jnHarmBox.clear (juce::dontSendNotification);
        for (int hi = 0; hi < 18; ++hi)                    // v5.1.1: 全18モード
            jnHarmBox.addItem (language->jn_harm_item (hi), hi + 1);
        jnHarmBox.setSelectedId (hkeep > 0 ? hkeep : 1, juce::dontSendNotification);
        jnHarmBox.setTooltip (language->jn_harm_tip());
    }

    popK.label.setText (language->pop_label(), juce::dontSendNotification);   // v2.3.0
    popK.slider.setTooltip (language->pop_tip());
    lipK.label.setText (language->lip_label(), juce::dontSendNotification);
    lipK.slider.setTooltip (language->lip_tip());
    resK.label.setText (language->res_label(), juce::dontSendNotification);   // v2.4.0
    resK.slider.setTooltip (language->res_tip());
    inGainK.label.setText (language->mic_label(), juce::dontSendNotification);
    inGainK.slider.setTooltip (language->mic_tip());
    rideK.label.setText (language->ride_label(), juce::dontSendNotification);
    rideK.slider.setTooltip (language->ride_tip());
    humK.label.setText (language->hum_label(), juce::dontSendNotification);   // v2.6.0
    humK.slider.setTooltip (language->hum_tip());
    humShownHz = -1;                                    // 言語が変わったら出し直す
    consK.label.setText (language->cons_label(), juce::dontSendNotification);
    consK.slider.setTooltip (language->cons_tip());
    proxK.label.setText (language->prox_label(), juce::dontSendNotification);
    proxK.slider.setTooltip (language->prox_tip());
    pickK.label.setText (language->pick_label(), juce::dontSendNotification);
    pickK.slider.setTooltip (language->pick_tip());

    // v2.1.0/v2.2.0/v4.7.0 設定ボタンも言語に追随
    midiButton.setButtonText (language->midi_btn_label());
    midiButton.setTooltip (language->midi_btn_tip());
    padMapButton.setButtonText (language->T ("パッド割当", "Pad Map"));
    padMapButton.setTooltip (language->T ("ゲームコントローラーの各ボタン割当と推奨ライブプリセットを編集します。",
                                          "Customize game controller button assignments and recommended live presets."));
    routeButton.setButtonText (language->T ("入出力", "I/O"));
    routeButton.setTooltip (language->T ("マイク入力（自動モノラル／入力1モノラル／入力2モノラル／ステレオ）と、出力（モノラル／ステレオ）を切り替えます。",
                                         "Switch mic input (Auto Mono, Input 1 Mono, Input 2 Mono, Stereo) and output (Mono / Stereo)."));
    stageButton.setButtonText (language->T ("BGM録音", "BGM/REC"));
    stageButton.setTooltip (language->T ("カラオケ・BGMプレイヤー（キー変更・自動BGMダッキング・WDM混音選択）、1クリックWAV録音＆直前30秒さかのぼり保存、5秒声質ターゲット診断、絶叫セーフティガードを開きます。",
                                         "Opens Karaoke/BGM player, 1-click WAV recorder & 30s retroactive save, 5s Voice Target AI tuner, and Scream Safety Guard."));
    streamButton.setButtonText (language->so_btn_label());
    streamButton.setTooltip (language->so_btn_tip());

    // v2.0.0 エモート3ノブもテーマ言語に追随
    brK  .label.setText (language->br_label(),   juce::dontSendNotification);
    brK  .slider.setTooltip (language->br_tip());
    emoK .label.setText (language->emo_label(),  juce::dontSendNotification);
    emoK .slider.setTooltip (language->emo_tip());
    liftK.label.setText (language->lift_label(), juce::dontSendNotification);
    liftK.slider.setTooltip (language->lift_tip());
    jnSoloButton.setButtonText (language->jnsolo_label());
    jnSoloButton.setTooltip (language->jnsolo_tip());

    // v1.9.0 auto-tune: button text + scale combo re-labelled per language
    atOnButton.setButtonText (language->at_on_label());
    atOnButton.setTooltip (language->at_on_tip());
    {
        const int skeep = atScaleBox.getSelectedId();
        atScaleBox.clear (juce::dontSendNotification);
        for (int i = 0; i < 9; ++i) atScaleBox.addItem (scaleItemName (language, i), i + 1);
        atScaleBox.setSelectedId (skeep > 0 ? skeep : 2, juce::dontSendNotification);
        atScaleBox.setTooltip (language->at_on_tip());
    }
    atAmountSlider.setTooltip (language->at_amount_tip());
    atSpeedSlider .setTooltip (language->at_speed_tip());
    ornSlider     .setTooltip (language->orn_tip());        // v2.7.0

    refreshOverviewText();
    // Both the dial and its caption expose help, so keep their text in the same language.
    for (auto* k : { &gate, &lowCut, &mudK, &harshK, &denoiseK, &popK, &lipK, &resK,
                    &pickK, &inGainK, &rideK, &humK, &consK, &comp1K, &comp2K,
                    &attackK, &releaseK, &deessK, &presenceK, &airK, &warmthK,
                    &sustainK, &ringK, &liftK, &makeupK, &mixK, &widthK, &doublerK,
                    &delayK, &revSizeK, &revMixK, &seqAmountK, &seqFocusK,
                    &seqF1K, &seqD1K, &seqF2K, &seqD2K, &seqF3K, &seqD3K,
                    &duckK, &choAmtK, &bpmK, &dlyMsK, &dlyFbK, &dlyHcK,
                    &megaAmtK, &roboFreqK, &roboMixK, &vcPitchK, &proxK, &vcFormK,
                    &jnMixK, &brK, &emoK })
        k->label.setTooltip (k->slider.getTooltip());
    if (isOverview())
        updateOverviewVisibility();
    resized();
    repaint();
}

void VocalGzzioContent::setGlobalLanguage (int langId, bool manual)
{
    const int clamped = juce::jlimit (0, (int) gz::i18n::Count - 1, langId);
    language->setLangId (clamped, manual);
    GzzioLnF::setLangId (clamped);
    GzzioLnF::setUseKawaiiFont ((juiceTheme() || (knobInnerArtOn && pastelTheme())) && clamped <= 1);
    overviewBackdropKey.w = 0;
    refreshLanguage();
    if (manual && onUiStateChange)
        onUiStateChange ("ui_lang", clamped);
    repaint();
}

void VocalGzzioContent::openGlobalLanguagePopup (juce::Rectangle<int> anchorScreenBounds)
{
    juce::PopupMenu m;
    m.addSectionHeader (language->T ("🌐 表示言語を選択 / Language (10 Languages)", "🌐 Select UI Language (10 Languages)"));
    const int cur = getGlobalLanguageId();
    for (int i = 0; i < (int) gz::i18n::Count; ++i)
        m.addItem (500 + i, juce::String::fromUTF8 (gz::i18n::nativeName (i)), true, cur == i);

    if (! isShowing())
    {
        setGlobalLanguage ((cur + 1) % (int) gz::i18n::Count, true);
        return;
    }
    juce::Component::SafePointer<VocalGzzioContent> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (anchorScreenBounds),
                     [safe] (int res)
                     {
                         if (safe == nullptr || res < 500) return;
                         safe->setGlobalLanguage (res - 500, true);
                     });
}

void VocalGzzioContent::setHoveredRailModuleForTest (int mod)
{
    hoveredRailModule = juce::jlimit (-1, 9, mod);
    repaint();
}

juce::String VocalGzzioContent::getRailHoverBannerForTest() const
{
    if (hoveredRailModule < 0)
        return {};
    if (hoveredRailModule == 8)
        return language->T ("【入 マイクから】マイク入力と電源ハム除去を通る最初の入口です（常時ON）。",
                            "[Input] Initial microphone input & AC hum filter stage (always active).");
    if (hoveredRailModule == 9)
        return language->T ("【出 しあげ】最終音量（MAKEUP）とエフェクト混ざり量（FX MIX）・音割れ保護を通る出口です（常時ON）。",
                            "[Output] Final Makeup Volume, FX Mix blend & True-Peak safety stage (always active).");
    const char* pid = gz::ModuleChain::paramId (juce::jlimit (0, 7, hoveredRailModule));
    const auto* p   = processor.apvts.getRawParameterValue (pid);
    const bool isOn = (p == nullptr || p->load() > 0.5f);
    return gz::i18n::moduleHoverGuide (getGlobalLanguageId(), hoveredRailModule, isOn);
}

void VocalGzzioContent::setThemeMode (int m)
{
    const int clamped = juce::jlimit (0, 20, m);
    const bool wantAutoEn = (! language->manualOverride) && (clamped == 3);
    if (themeInitialised && themeMode == clamped && (language->manualOverride || language->english == wantAutoEn))
        return;
    themeInitialised = true;
    themeMode = clamped;         // 0..9 + 10..13 (クチュール5色) + 14..18 (星空・海・黄昏5色)
    if (themeMode == 1 || themeMode == 8) yuruNight = (themeMode == 8);
    if (Palette::isCoutureTheme (themeMode)) lastCoutureTheme = themeMode;
    if (Palette::isOceanStarTheme (themeMode)) lastOceanStarTheme = themeMode;
    if (themeMode != 0) lastTheme = themeMode;   // 中央Nトグルの復帰先

    // テーマ選択に連動して画面配置アーキテクチャ自体も最適化する（手動固定していない場合）
    if (! overviewLayoutManual)
    {
        overviewLayoutMode = (liverTheme() || (knobInnerArtOn && (themeMode == 1 || themeMode == 8))) ? 1  // V-Liver Stage
                           : (themeMode == 9)                                                         ? 2  // Studio Rack
                                                                                                      : 0; // Studio Cockpit
    }

    Palette::applyTheme (themeMode);             // 7=色覚CUD もそのまま 1:1
    if (accessMode > 0) Palette::applyAccessOverride (accessMode);
    // v1.9.0: ポップアップ/ツールチップ/ボタン/コンボボックス内部ラベルの色をテーマに追随させる
    if (auto* g = dynamic_cast<GzzioLnF*> (&getLookAndFeel())) g->refreshPaletteColours();
    sendLookAndFeelChange();

    // ブランド(3)で全UI英語化（※ユーザーが🌐10言語メニューから手動選択している言語は絶対に上書きしない）
    if (! language->manualOverride)
    {
        const int wantLang = (themeMode == 3) ? 1 : 0;
        if (language->effectiveLangId() != wantLang)
        {
            language->setLangId (wantLang, false);
            GzzioLnF::setLangId (wantLang);
            refreshLanguage();
        }
    }

    themePainter.setMode (themeMode, getLocalBounds());
    applyThemeToKnobs();
    eqGraph.resized(); // テーマ変更時にスペクトラムグリッド色キャッシュも更新
    // v3.0-c 常設列の色もここで取り直す（スクロールバーも地の色に合わせる）
    pathRail.refreshColours();
    railView.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId,
                                               Palette::inkSoft.withAlpha (0.55f));
    railView.getVerticalScrollBar().setColour (juce::ScrollBar::trackColourId,
                                               Palette::panel.withAlpha (0.0f));
    // v2.8.0: ここに advancedMode の条件が抜けていた。そのため
    //  ・かんたんモードでテーマを押すと EQ グラフがツマミの上に出てくる
    //  ・初期状態では 0x0 の大きさで「表示中」になり、誰にも見えないまま
    //    30Hz で 4096点FFTが回り続ける（無駄なCPU）
    // という2つが起きていた。タブ表示の判定と同じ式にそろえる。
    eqGraph.setVisible (isOverview() || (advancedMode && currentTab != 1));
    refreshOverviewText();
    if (isOverview())
    {
        updateOverviewVisibility();
        resizedOverview();
    }
    if (onUiStateChange) onUiStateChange ("ui_theme", themeMode);
    repaint();
}

void VocalGzzioContent::drawJuiceServer (juce::Graphics& g)
{
    if (! juiceTheme()) return;

    const float w = 64.0f, h = 94.0f;
    const float x = (float) getWidth()  - w - 12.0f;
    const float y = (float) getHeight() - h - 8.0f;

    // v2.11.0 よる: 夜の店先みたいに、サーバーだけがぼんやり光っている絵にする。
    // （中身のジュースは昼と同じ色。暗い下地なので、そのままで自然に光って見える）
    if (nightTheme())
    {
        const float cx = x + w * 0.5f, cy = y + h * 0.5f, hr = h * 1.15f;
        g.setGradientFill (juce::ColourGradient (juce::Colour (0x26ffcf8a), cx, cy,
                                                 juce::Colour (0x00ffcf8a), cx + hr, cy, true));
        g.fillEllipse (cx - hr, cy - hr, hr * 2.0f, hr * 2.0f);
    }

    // stand / legs
    g.setColour (juce::Colour (nightTheme() ? 0xff6b5f52 : 0xffd7c4ad));
    g.fillRoundedRectangle (x + w*0.14f, y + h*0.86f, w*0.72f, h*0.10f, 3.0f);
    g.fillRect (x + w*0.24f, y + h*0.92f, w*0.06f, h*0.08f);
    g.fillRect (x + w*0.70f, y + h*0.92f, w*0.06f, h*0.08f);

    // glass tank
    juce::Rectangle<float> tank (x + w*0.12f, y + h*0.18f, w*0.76f, h*0.66f);
    g.setColour (juce::Colour (0x30ffffff));
    g.fillRoundedRectangle (tank, 7.0f);

    // juice (mixed-fruit gradient), ~72% full, with a few bubbles
    {
        juce::Path clip; clip.addRoundedRectangle (tank.reduced (2.0f), 5.0f);
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (clip);
        const float top = tank.getY() + tank.getHeight() * 0.28f;
        juce::ColourGradient jg (juce::Colour (0xffffb14a), 0, top,
                                 juce::Colour (0xfff06aa0), 0, tank.getBottom(), false);
        jg.addColour (0.5, juce::Colour (0xfff5866a));
        g.setGradientFill (jg);
        g.fillRect (tank.withTop (top));
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.fillEllipse (tank.getX(), top - 3.5f, tank.getWidth(), 7.0f);
        g.setColour (juce::Colours::white.withAlpha (0.30f));
        for (int b = 0; b < 4; ++b)
            g.fillEllipse (tank.getX() + tank.getWidth() * (0.24f + 0.18f * b),
                           tank.getBottom() - tank.getHeight() * (0.18f + 0.13f * b), 3.0f, 3.0f);
    }
    g.setColour (juce::Colour (nightTheme() ? 0xff7d8790 : 0xffc2d0d8));
    g.drawRoundedRectangle (tank, 7.0f, 1.5f);

    // lid + knob
    g.setColour (juce::Colour (0xffef7896));
    g.fillRoundedRectangle (x + w*0.05f, y + h*0.07f, w*0.90f, h*0.13f, 5.0f);
    g.setColour (juce::Colour (0xffd94f6e));
    g.fillEllipse (x + w*0.44f, y + h*0.005f, w*0.12f, h*0.07f);

    // spigot / tap
    g.setColour (juce::Colour (0xffb6bec6));
    g.fillRoundedRectangle (x + w*0.40f, y + h*0.78f, w*0.20f, h*0.09f, 2.0f);
    g.fillRect (x + w*0.47f, y + h*0.84f, w*0.07f, h*0.07f);

    // cherry on top
    g.setColour (juce::Colour (0xffe23c50));
    g.fillEllipse (x + w*0.28f, y + h*0.00f, w*0.13f, w*0.13f);
    g.setColour (juce::Colour (0xff7a9a4a));
    g.drawLine (x + w*0.345f, y + h*0.02f, x + w*0.28f, y - h*0.055f, 1.5f);

    // two straws hinting the glasses are "served" from here
    g.setColour (juce::Colour (0xffef7896).withAlpha (0.60f));
    g.drawLine (x + w*0.16f, y + h*0.42f, x - w*0.55f, y + h*0.10f, 3.0f);
    g.drawLine (x + w*0.16f, y + h*0.56f, x - w*0.75f, y + h*0.50f, 3.0f);
}

// v2.12.0 テーマの名前。ヘッダのチップから「文字・見た目」の吹き出しへ引っ越した
// ので、描画側と選択パネルの両方から呼べる形にしてある(名前が2か所にあると必ず
// ずれる)。ゆるふわの席は ひる/よる の2状態で、いま出ている名前が現在の状態。
juce::String VocalGzzioContent::themeArmName (int i) const
{
    switch (i)
    {
        case 0:  return language->theme_plain();
        case 1:  return themeMode == 8 ? language->th_yoru()
                     : language->T ("\xe3\x82\x86\xe3\x82\x8b\xe3\x81\xb5\xe3\x82\x8f", "Yuru");
        case 2:  return language->T ("\xe8\x87\xaa\xe7\x84\xb6", "Nature");
        case 3:  return language->T ("\xe3\x83\x96\xe3\x83\xa9\xe3\x83\xb3\xe3\x83\x89", "Brand");
        case 4:  return language->T ("\xe3\x82\xa9\xe3\x83\xbc\xe3\x83\xad\xe3\x83\xa9", "Aurora");
        case 5:  return language->T ("\xe3\x83\xa9\xe3\x82\xa4\xe3\x83\x90\xe3\x83\xbc", "V-Liver");
        case 6:  return language->T ("\xe3\x82\xb9\xe3\x82\xbf\xe3\x82\xb8\xe3\x82\xaa", "Studio");
        case 7:  return language->T ("\xe3\x83\x8d\xe3\x82\xaa\xe3\x83\xb3", "Neon");
        default: return language->T ("\xe8\x89\xb2\xe8\xa6\x9a", "CUD");   // 8
    }
}

bool VocalGzzioContent::themeArmSelected (int i) const
{
    // ゆるふわの席は ひる(1) と よる(8) のどちらでも「選択中」、ライバーの席はクチュール5色すべてで「選択中」
    if (i == 4) return (themeMode == 4 || oceanStarTheme());
    if (i == 5) return liverTheme();
    return (themeMode == kThemeOfChip[i]) || (i == 1 && themeMode == 8);
}

void VocalGzzioContent::chooseTheme (int i)
{
    // v2.11.0: ゆるふわの席だけ2状態。ゆるふわを表示中にもう一度押すと
    //          ひる <-> よる が入れ替わる。ほかのテーマから戻ってきたときは、
    //          前に選んでいたほう(yuruNight)で戻す。
    if (i == 1)
    {
        const bool inYuru = (themeMode == 1 || themeMode == 8);
        if (inYuru) yuruNight = ! yuruNight;
        setThemeMode (yuruNight ? 8 : 1);
    }
    else if (i == 4)
    {
        if (oceanStarTheme())
            setThemeMode (Palette::themeOfOceanStar ((Palette::oceanStarIndex (themeMode) + 1) % 5));
        else if (themeMode == 4)
            setThemeMode (lastOceanStarTheme);
        else
            setThemeMode (4);
    }
    else if (i == 5)
    {
        if (liverTheme())
            setThemeMode (Palette::themeOfCouture ((Palette::coutureIndex (themeMode) + 1) % 5));
        else
            setThemeMode (lastCoutureTheme);
    }
    else if (i >= 0 && i < kThemeCount) setThemeMode (kThemeOfChip[i]);
}

// ヘッダの画面切替バー（最新v7.0.0では迷わない統一5画面ナビゲーション、歴代世代再現時は当時の「かんたんモード」スイッチを忠実描画）
void VocalGzzioContent::drawThemeCross (juce::Graphics& g)
{
    if (crossArea.isEmpty()) return;

    if (processor.getLegacyVersionId() == 0 && ! navSwitchTabRects[0].isEmpty())
    {
        const bool lightBar = Palette::panel.getPerceivedBrightness() > 0.55f;
        const auto dockF = crossArea.toFloat();
        g.setColour (lightBar ? Palette::panel2.darker (0.04f) : juce::Colour (0xff0c111b));
        g.fillRoundedRectangle (dockF, 9.0f);
        g.setColour (lightBar ? Palette::panelLn : juce::Colour (0xff273449));
        g.drawRoundedRectangle (dockF.reduced (0.5f), 9.0f, 1.1f);

        const juce::String labels[5] = {
            language->T ("🎛 メイン",   "🎛 Main"),
            language->T ("★ かんたん", "★ Easy"),
            language->T ("🌸 ゆるふわ", "🌸 Yurufuwa"),
            language->T ("🎚 14ノブ",   "🎚 14-Knob"),
            language->T ("🔧 詳細調整", "🔧 Detail")
        };
        const juce::Colour tabCols[5] = {
            juce::Colour (0xff38bdf8),
            Palette::green,
            juce::Colour (0xffe11d48),
            juce::Colour (0xfff59e0b),
            Palette::blue
        };
        const bool inYuru = (themeMode == 1 || themeMode == 8);
        const bool activeTab[5] = {
            isOverview() && overviewLayoutMode == 4 && ! inYuru,
            ! isOverview() && ! advancedMode,
            inYuru,
            isOverview() && overviewLayoutMode != 4,
            ! isOverview() && advancedMode
        };
        for (int ti = 0; ti < 5; ++ti)
        {
            const auto& tr = navSwitchTabRects[(size_t) ti];
            const auto tf  = tr.toFloat();
            const bool act = activeTab[ti];
            const bool hov = (crossHover == (100 + ti));
            if (act || hov)
            {
                g.setColour (act ? tabCols[ti].withAlpha (lightBar ? 0.20f : 0.28f)
                                 : Palette::panel.withAlpha (0.45f));
                g.fillRoundedRectangle (tf, 6.5f);
                g.setColour (act ? tabCols[ti] : Palette::panelLn);
                g.drawRoundedRectangle (tf.reduced (0.5f), 6.5f, act ? 1.5f : 1.0f);
                if (act)
                {
                    g.setColour (tabCols[ti]);
                    g.fillRoundedRectangle (tf.getX() + 10.0f, tf.getBottom() - 2.4f, tf.getWidth() - 20.0f, 2.0f, 1.0f);
                }
            }
            g.setColour (act ? (lightBar ? Palette::ink : juce::Colours::white)
                             : (lightBar ? Palette::inkSoft : juce::Colour (0xffcbd5e1)));
            auto f = GzzioLnF::fitFont (GzzioLnF::uiFont (14.5f, true), labels[ti], tr.getWidth() - 4);
            if (f.getHeight() < 14.0f)
                f = GzzioLnF::uiFont (14.0f, true);
            g.setFont (f);
            g.drawFittedText (labels[ti], tr.reduced (2, 0), juce::Justification::centred, 1, 0.84f);
        }
        return;
    }

    g.setColour (Palette::panel.withAlpha (0.55f));
    g.fillRoundedRectangle (crossHit (6).toFloat().expanded (4.0f, 3.0f), 10.0f);

    // ---- 下段: かんたんモードのスイッチ ----
    // 以前は「かんたん/こだわり」と名前が入れ替わるボタンで、いま何モードなのか
    // 押すまで分からなかった。ON/OFF が形で見える普通のスイッチにする。
    {
        const auto  r    = crossHit (6).toFloat();
        const bool  on   = ! advancedMode;
        const bool  hov  = (crossHover == 6);
        const auto  onCol = Palette::green;

        g.setColour (on ? onCol.withAlpha (hov ? 0.42f : 0.30f)
                        : Palette::panel2.withAlpha (hov ? 1.0f : 0.85f));
        g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (on ? onCol.darker (0.25f) : Palette::panelLn);
        g.drawRoundedRectangle (r.reduced (0.5f), r.getHeight() * 0.5f, hov ? 1.8f : 1.2f);

        // 文字は左、トグルの溝は右
        const float trackW = 44.0f, trackH = r.getHeight() - 12.0f;
        juce::Rectangle<float> track (r.getRight() - trackW - 7.0f,
                                      r.getCentreY() - trackH * 0.5f, trackW, trackH);
        g.setColour (on ? onCol.darker (0.15f) : Palette::inkSoft.withAlpha (0.35f));
        g.fillRoundedRectangle (track, trackH * 0.5f);
        const float kd = trackH - 4.0f;
        g.setColour (juce::Colours::white.withAlpha (0.96f));
        g.fillEllipse (on ? track.getRight() - kd - 2.0f : track.getX() + 2.0f,
                       track.getCentreY() - kd * 0.5f, kd, kd);

        g.setColour (Palette::accentOn (Palette::ink, Palette::panel));
        // v2.12.0: ここも 13px 固定だった。文字サイズのつまみを動かしても
        //  変わらない文字が画面に残っているのは、指摘のとおり良くない。
        //  スライダーの比(fontScale / kFontRebase = ユーザーの%)を掛ける。
        //  (fontScale はユーザーの% × 1.5。1.5 で割ると素の% に戻る)
        g.setFont (GzzioLnF::uiFont (juce::jlimit (14.0f, 20.0f,
                                                   14.0f * fontScale / 1.5f), true));
        g.drawText (language->mode_easy_switch(),
                    r.withTrimmedLeft (13).withTrimmedRight ((int) trackW + 12).toNearestInt(),
                    juce::Justification::centredLeft);
    }
}

void VocalGzzioContent::mouseDown (const juce::MouseEvent& e)
{
    if (isOverview() && handleOverviewMouseDown (e.getPosition()))
        return;

    if (! isOverview())
    {
        if (! advancedMode)
        {
            static constexpr int kEasyClickRefMap[6] = { 3, 1, 5, 0, 6, -1 };
            for (int si = 0; si < 6; ++si)
            {
                if (! easySceneRects[(size_t) si].isEmpty() && easySceneRects[(size_t) si].contains (e.getPosition()))
                {
                    activeEasyScene = si;
                    if (kEasyClickRefMap[si] >= 0)
                        applyReferenceMixPresetByIndex (kEasyClickRefMap[si], false);
                    else if (sceneTalk.onClick)
                        sceneTalk.onClick();
                    repaint();
                    return;
                }
            }
        }
        if (! detailReturnLatestRect.isEmpty() && processor.getLegacyVersionId() > 0
            && detailReturnLatestRect.contains (e.getPosition()))
        {
            applyLegacyVersion (0, true);
            return;
        }
        const juce::Rectangle<int> brandVerZone (8, 4, 240, 76);
        if ((! detailVerBadgeRect.isEmpty() && detailVerBadgeRect.contains (e.getPosition()))
            || brandVerZone.contains (e.getPosition()))
        {
            const auto anchor = detailVerBadgeRect.isEmpty() ? brandVerZone : detailVerBadgeRect;
            openLegacyVersionPopup (localAreaToGlobal (anchor));
            return;
        }
        if (! latBadgeArea.isEmpty() && latBadgeArea.contains (e.getPosition()))
        {
            // v5.1.2 追加遅延バッジ → 遅延モードをその場で選べるメニュー（歴代バージョン呼び出しも残す）
            const int  cur   = processor.getPitchLatencyMode();
            static const char* const kJa[4] = { "🚀 極限ゼロ感", "⚡ 超低遅延", "⭐ 標準（おすすめ）", "💎 最高音質" };
            static const char* const kEn[4] = { "🚀 Extreme", "⚡ Ultra-low", "⭐ Standard (recommended)", "💎 Studio HQ" };
            juce::PopupMenu m;
            m.addSectionHeader (language->T ("ピッチ補正・ボイチェンの遅延モード", "Pitch correction / voice changer latency"));
            for (int i = 0; i < VocalGzzioProcessor::kPitchLatModes; ++i)
            {
                const double msAt = processor.pitchLatencyMsFor (i, false);
                const double msVc = processor.pitchLatencyMsFor (i, true);
                m.addItem (100 + i, language->T (kJa[i], kEn[i])
                                    + language->T ("　補正 ", "  corr ") + juce::String (msAt, 1) + "ms"
                                    + language->T ("／ボイチェン ", " / VC ") + juce::String (msVc, 1) + "ms",
                           true, cur == i);
            }
            m.addSeparator();
            m.addItem (900, language->T ("🕰 歴代バージョン呼び出し…", "🕰 Legacy versions..."));
            juce::Component::SafePointer<VocalGzzioContent> safe (this);
            const auto anchor = localAreaToGlobal (latBadgeArea);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (anchor),
                             [safe, anchor] (int r)
                             {
                                 if (safe == nullptr || r <= 0) return;
                                 if (r == 900) { safe->openLegacyVersionPopup (anchor); return; }
                                 safe->processor.setPitchLatencyMode (r - 100);
                                 safe->repaint();
                             });
            return;
        }
    }

    // v2.12.0: テーマチップ(0..5)は「文字・見た目」の吹き出しへ引っ越したので、
    //          ここに残っているのは 6 =「かんたんモード」スイッチだけ。
    if (crossArea.isEmpty()) return;
    if (processor.getLegacyVersionId() == 0 && ! navSwitchTabRects[0].isEmpty())
    {
        for (int ti = 0; ti < 5; ++ti)
        {
            if (navSwitchTabRects[(size_t) ti].expanded (1, 2).contains (e.getPosition()))
            {
                if (ti == 0)
                {
                    if (themeMode == 1 || themeMode == 8) setThemeMode (0);
                    setOverviewLayoutMode (4, true);
                    setOverview (true);
                }
                else if (ti == 1)
                {
                    setOverview (false);
                    setAdvanced (false);
                }
                else if (ti == 2)
                {
                    if (themeMode != 1 && themeMode != 8)
                        setThemeMode (yuruNight ? 8 : 1);
                    else
                    {
                        yuruNight = ! yuruNight;
                        setThemeMode (yuruNight ? 8 : 1);
                    }
                    setOverviewLayoutMode (4, true);
                    setOverview (true);
                }
                else if (ti == 3)
                {
                    setOverviewLayoutMode (0, true);
                    setOverview (true);
                }
                else if (ti == 4)
                {
                    setOverview (false);
                    setAdvanced (true);
                }
                resized();
                repaint();
                return;
            }
        }
        return;
    }
    if (crossHit (6).contains (e.getPosition()))
        setAdvanced (! advancedMode);
}

void VocalGzzioContent::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (isOverview())
        handleOverviewMouseDoubleClick (e.getPosition());
}

void VocalGzzioContent::mouseDrag (const juce::MouseEvent& e)
{
    if (isOverview() && overviewLayoutMode == 4 && vividDragging >= 0)
    {
        handleVividHeroMouseDrag (e.getPosition());
        return;
    }
    if (isOverview() && argonDragging >= 0)
        handleOverviewMouseDrag (e.getPosition());
}

void VocalGzzioContent::mouseUp (const juce::MouseEvent&)
{
    if (vividDragging != -1 || vividCompareHeld)
        handleVividHeroMouseUp();

    if (argonDragging != -1 || argonGestureActive)
    {
        endArgonGestures();
        argonDragging = -1;
        repaintArgonControls (true, true);
    }
}

void VocalGzzioContent::mouseMove (const juce::MouseEvent& e)
{
    int h = -1;
    if (! crossArea.isEmpty())
    {
        if (processor.getLegacyVersionId() == 0 && ! navSwitchTabRects[0].isEmpty())
        {
            for (int ti = 0; ti < 5; ++ti)
                if (navSwitchTabRects[(size_t) ti].contains (e.getPosition()))
                { h = 100 + ti; break; }
        }
        else if (crossHit (6).contains (e.getPosition()))
        {
            h = 6;
        }
    }
    if (h != crossHover) { crossHover = h; repaint (crossArea.expanded (4, 4)); }
}

void VocalGzzioContent::mouseExit (const juce::MouseEvent&)
{
    if (crossHover != -1) { crossHover = -1; repaint (crossArea.expanded (80, 40)); }
}

void VocalGzzioContent::paintOverChildren (juce::Graphics& g)
{
    for (auto* c : getChildren())
        if (dynamic_cast<juce::CallOutBox*> (c) != nullptr && c->isVisible() && c->getAlpha() > 0.01f)
            return;

    if (! effectiveLiteMode() && (accessMode == 0 || accessMode == 2))
    {
        themePainter.setBounds (getLocalBounds());
        // 総合画面・詳細画面ともテーマ前景オーバーレイ（桜・雪・ブランド紋章・キラキラ星・ペンライト等）を表示
        themePainter.paintForeground (g);
    }

    // ★ 指が太い人・タブレットPCタッチ操作対応：「指上フローティング特大数値＆音変化2段ルーペ」
    //   ツマミやフェーダーを下から指で押さえると、指の腹と手のひらでツマミ下部の数値表示（TextBoxBelow）が
    //   完全に隠れてしまう問題を解決するため、ドラッグ操作中はツマミ／オーブ／バー／EQバンドの「真上」に
    //   22px太字の特大数値 ＋ 音の効き具合タグ＆初期値ガイド ＋ ライブ進捗メーターバーを自動ポップアップ表示する！
    {
        juce::Rectangle<int> anchor;
        juce::String loupeText;
        juce::String loupeSubText;
        juce::Colour loupeAccent = Palette::yellow;
        float loupeProp = -1.0f;

        if (activeDragKnob != nullptr && activeDragKnob->slider.isVisible())
        {
            anchor = activeDragKnob->slider.getBounds();
            if (activeDragKnob->label.isVisible() && ! activeDragKnob->label.getBounds().isEmpty())
                anchor = anchor.getUnion (activeDragKnob->label.getBounds());
            const juce::String lbl = activeDragKnob->label.getText().trim();
            const juce::String val = activeDragKnob->slider.getTextFromValue (activeDragKnob->slider.getValue()).trim();
            loupeText = (lbl.isNotEmpty() ? (lbl + " : ") : juce::String()) + val;

            loupeProp = (float) juce::jlimit (0.0, 1.0, activeDragKnob->slider.valueToProportionOfLength (activeDragKnob->slider.getValue()));
            float effInt = 0.0f;
            int   effDir = 1;
            juce::String tagJa, tagEn;
            GzzioLnF::queryKnobEffect (activeDragKnob->slider, loupeProp, effInt, effDir, tagJa, tagEn);
            loupeAccent = (effDir < 0) ? Palette::ice : Palette::yellow;

            juce::String defStr;
            if (activeDragKnob->slider.isDoubleClickReturnEnabled())
                defStr = activeDragKnob->slider.getTextFromValue (activeDragKnob->slider.getDoubleClickReturnValue()).trim();
            loupeSubText = (language->english ? tagEn : tagJa);
            if (defStr.isNotEmpty())
                loupeSubText += "  (" + language->T ("初期値: ", "Default: ") + defStr + ")";
        }
        else if (isOverview() && argonDragging == 0 && ! argonPadRect.isEmpty())
        {
            anchor = argonPadRect;
            const int vPct = juce::roundToInt (processor.apvts.getRawParameterValue ("argon_velvet")->load());
            const int fPct = juce::roundToInt (processor.apvts.getRawParameterValue ("argon_focus")->load());
            const int sPct = juce::roundToInt (processor.apvts.getRawParameterValue ("argon_silk")->load());
            const int hPct = juce::roundToInt (processor.apvts.getRawParameterValue ("argon_halo")->load());
            loupeText = language->T ("倍音 ", "VELVET ") + juce::String (vPct) + "%  /  "
                      + language->T ("声芯 ", "FOCUS ")  + juce::String (fPct) + "%  /  "
                      + language->T ("空気 ", "SILK ")   + juce::String (sPct) + "%  /  "
                      + language->T ("立体 ", "HALO ")   + juce::String (hPct) + "%";
            loupeSubText = language->T ("🎯 2D声質重力オーブ操作中 — 右上の [↺ 0%] または2タップで0%へ戻せます",
                                        "🎯 2D VOICE GRAVITY ORB — Tap [↺ 0%] or double-tap to reset to 0%");
            loupeProp   = juce::jlimit (0.0f, 1.0f, (float) (vPct + fPct + sPct + hPct) / 400.0f);
            loupeAccent = Palette::ice;
        }
        else if (isOverview() && argonDragging >= 1 && argonDragging <= 4)
        {
            const int bIdx = argonDragging - 1;
            anchor = argonBarRects[(size_t) bIdx];
            if (! anchor.isEmpty())
            {
                static const char* const kBarIds[4] = { "argon_velvet", "argon_focus", "argon_silk", "argon_halo" };
                static const char* const kBarJa[4]  = { "倍音 VELVET", "声芯 FOCUS", "空気 SILK", "立体 HALO" };
                static const char* const kBarEn[4]  = { "VELVET",      "FOCUS",      "SILK AIR",  "3D HALO" };
                static const char* const kDescJa[4] = {
                    "▲ 真空管の温かい偶数次倍音・声の太さ (左端タップ -5% / 右端タップ +5%)",
                    "▲ 声の芯と輪郭・近接プレゼンス強調 (左端タップ -5% / 右端タップ +5%)",
                    "▲ 息づかいと超高域のシルキーな空気感 (左端タップ -5% / 右端タップ +5%)",
                    "▲ 声を包む3Dステレオ残響ハロー (左端タップ -5% / 右端タップ +5%)"
                };
                static const char* const kDescEn[4] = {
                    "▲ Warm tube even harmonics & body (Tap left -5% / right +5%)",
                    "▲ Vocal core focus & intimate presence (Tap left -5% / right +5%)",
                    "▲ Silky high-frequency air & breath (Tap left -5% / right +5%)",
                    "▲ 3D stereo halo spatial width (Tap left -5% / right +5%)"
                };
                const juce::Colour kBarCols[4]      = { Palette::salmon, Palette::yellow, Palette::ice, Palette::blue };
                const int pct = juce::roundToInt (processor.apvts.getRawParameterValue (kBarIds[bIdx])->load());
                loupeText    = language->T (kBarJa[bIdx], kBarEn[bIdx]) + " : " + juce::String (pct) + "%";
                loupeSubText = language->T (kDescJa[bIdx], kDescEn[bIdx]);
                loupeProp    = juce::jlimit (0.0f, 1.0f, (float) pct * 0.01f);
                loupeAccent  = kBarCols[bIdx];
            }
        }
        else if (eqGraph.isVisible() && eqGraph.getDraggingBand() >= 0)
        {
            const int b = eqGraph.getDraggingBand();
            anchor = eqGraph.getBounds();
            const float pf = processor.apvts.getRawParameterValue (b == 0 ? "seq_f1" : b == 1 ? "seq_f2" : "seq_f3")->load();
            const float pd = processor.apvts.getRawParameterValue (b == 0 ? "seq_d1" : b == 1 ? "seq_d2" : "seq_d3")->load();
            const float pq = processor.apvts.getRawParameterValue (b == 0 ? "seq_q1" : b == 1 ? "seq_q2" : "seq_q3")->load();
            loupeText = language->T ("手動EQ バンド", "EQ BAND ") + juce::String (b + 1) + " : "
                      + juce::String (juce::roundToInt (pf)) + " Hz  /  -" + juce::String (pd, 1) + " dB  (Q " + juce::String (pq, 1) + ")";
            loupeSubText = language->T ("▼ 気になる共鳴・こもり帯域をピンポイント減衰 (ノード2タップでQ幅切替)",
                                        "▼ Attenuate resonant frequency (Double-tap node to cycle Q width)");
            loupeProp   = juce::jlimit (0.0f, 1.0f, pd / 15.0f);
            loupeAccent = Palette::yellow;
        }

        if (! anchor.isEmpty() && loupeText.isNotEmpty())
        {
            const auto fontMain = cfont (22.0f, true);
            const auto fontSub  = cfont (14.5f, true);
            const int textW1 = GzzioLnF::stringWidth (fontMain, loupeText);
            const int textW2 = loupeSubText.isNotEmpty() ? GzzioLnF::stringWidth (fontSub, loupeSubText) : 0;
            const int boxW   = juce::jlimit (220, getWidth() - 16, juce::jmax (textW1, textW2) + 42);
            const int boxH   = loupeSubText.isNotEmpty() ? 64 : 44;
            const int boxX   = juce::jlimit (8, getWidth() - boxW - 8, anchor.getCentreX() - boxW / 2);
            const int boxY   = (anchor.getY() >= boxH + 12) ? (anchor.getY() - boxH - 8)
                                                             : juce::jmin (getHeight() - boxH - 8, anchor.getBottom() + 8);
            const juce::Rectangle<int> loupeR (boxX, boxY, boxW, boxH);
            lastLoupeRect = loupeR.expanded (12, 12);
            const auto lf = loupeR.toFloat();

            g.setColour (juce::Colours::black.withAlpha (0.62f));
            g.fillRoundedRectangle (lf.translated (0.0f, 3.5f), 11.0f);
            g.setColour (Palette::bgTop.darker (0.72f).withAlpha (0.98f));
            g.fillRoundedRectangle (lf, 11.0f);
            g.setColour (loupeAccent);
            g.drawRoundedRectangle (lf.reduced (0.8f), 11.0f, 2.4f);

            // 下辺のライブ進捗バー（指で隠れないルーペ内部で現在位置0〜100%を視覚化）
            if (loupeProp >= 0.0f)
            {
                const juce::Rectangle<float> barTrack (lf.getX() + 12.0f, lf.getBottom() - 6.5f, lf.getWidth() - 24.0f, 3.6f);
                g.setColour (Palette::track.withAlpha (0.65f));
                g.fillRoundedRectangle (barTrack, 1.8f);
                if (loupeProp > 0.005f)
                {
                    g.setColour (loupeAccent);
                    g.fillRoundedRectangle (barTrack.withWidth (juce::jmax (6.0f, barTrack.getWidth() * loupeProp)), 1.8f);
                }
            }

            // 下向き／上向きポインタ三角（指で押さえているツマミの中心を指し示す）
            const float px = (float) juce::jlimit (loupeR.getX() + 18, loupeR.getRight() - 18, anchor.getCentreX());
            juce::Path tri;
            if (boxY < anchor.getY())
                tri.addTriangle (px - 7.5f, lf.getBottom() - 1.0f, px + 7.5f, lf.getBottom() - 1.0f, px, lf.getBottom() + 7.5f);
            else
                tri.addTriangle (px - 7.5f, lf.getY() + 1.0f,      px + 7.5f, lf.getY() + 1.0f,      px, lf.getY() - 7.5f);
            g.setColour (loupeAccent);
            g.fillPath (tri);

            if (loupeSubText.isNotEmpty())
            {
                g.setColour (Palette::ink);
                g.setFont (fontMain);
                g.drawFittedText (loupeText, loupeR.withHeight (34).reduced (14, 2).translated (0, 2),
                                  juce::Justification::centred, 1, 0.85f);
                g.setColour (loupeAccent.brighter (0.22f));
                g.setFont (fontSub);
                g.drawFittedText (loupeSubText, loupeR.withTrimmedTop (32).withTrimmedBottom (7).reduced (14, 0),
                                  juce::Justification::centred, 1, 0.85f);
            }
            else
            {
                g.setColour (Palette::ink);
                g.setFont (fontMain);
                g.drawFittedText (loupeText, loupeR.reduced (12, 2), juce::Justification::centred, 1, 0.85f);
            }
        }
        else
        {
            lastLoupeRect = {};
        }
    }

    if (isOverview()) return;

    // v7.0.0: 左列『音のとおり道』ホバー時の右側対象ツマミ＆タブ連動スポットライト描画
    if (advancedMode && ! focusMode && hoveredRailModule >= 0)
    {
        juce::Rectangle<int> unionBox, knobUnionBox;
        const juce::Colour spotCol = Palette::panel.getPerceivedBrightness() > 0.55f
                                   ? Palette::salmon : juce::Colour (0xfffbbf24);
        auto highlightRect = [&] (juce::Rectangle<int> br, bool isMainKnob = false)
        {
            if (br.isEmpty()) return;
            const auto bf = br.expanded (1, 1).toFloat();
            g.setColour (spotCol.withAlpha (0.12f));
            g.fillRoundedRectangle (bf, 7.0f);
            g.setColour (spotCol.withAlpha (0.95f));
            g.drawRoundedRectangle (bf, 7.0f, 1.9f);
            unionBox = unionBox.isEmpty() ? br : unionBox.getUnion (br);
            if (isMainKnob)
                knobUnionBox = knobUnionBox.isEmpty() ? br : knobUnionBox.getUnion (br);
        };

        for (auto* k : focusKnobs (hoveredRailModule))
        {
            if (k != nullptr && k->slider.isVisible() && ! k->slider.getBounds().isEmpty())
                highlightRect (k->slider.getBounds().getUnion (k->label.getBounds()), true);
        }
        for (auto* ex : focusExtras (hoveredRailModule))
        {
            if (ex != nullptr && ex->isVisible() && ! ex->getBounds().isEmpty())
                highlightRect (ex->getBounds(), false);
        }

        // 別タブ（EQ / エフェクト）に対象ツマミが隠れている場合は該当タブボタンをスポットライト強調
        bool hiddenOnOtherTab = false;
        if (hoveredRailModule == gz::ModuleChain::Totonoe && currentTab != 0 && tabEqButton.isVisible())
        {
            highlightRect (tabEqButton.getBounds(), false);
            hiddenOnOtherTab = true;
        }
        else if ((hoveredRailModule == gz::ModuleChain::Henshin || hoveredRailModule == gz::ModuleChain::Chara
                  || (hoveredRailModule == gz::ModuleChain::Hirogari && unionBox.isEmpty()))
                 && currentTab != 1 && tabFxButton.isVisible())
        {
            highlightRect (tabFxButton.getBounds(), false);
            hiddenOnOtherTab = true;
        }

        const auto anchorBox = (! hiddenOnOtherTab && ! knobUnionBox.isEmpty()) ? knobUnionBox : unionBox;
        if (! anchorBox.isEmpty())
        {
            const juce::String tagTxt = hiddenOnOtherTab
                ? language->T ("▼ クリックで対象タブへ", "▼ Click to open tab")
                : language->T ("▼ ここのツマミが対象", "▼ Target controls");
            const auto tagF = GzzioLnF::uiFont (14.0f, true);
            const int tw = juce::jlimit (122, 232, GzzioLnF::stringWidth (tagF, tagTxt) + 18);
            const int ty = (anchorBox.getY() >= 30) ? (anchorBox.getY() - 25) : juce::jmin (getHeight() - 26, anchorBox.getBottom() + 4);

            // パネル見出し（左端 x<356）にもヘッダー右側ボタン（じどう学習・つぶさない等）にも絶対に重ならない候補を選択
            auto hitsVisibleWidget = [&] (juce::Rectangle<int> cand)
            {
                for (auto* child : getChildren())
                    if (child != nullptr && child->isVisible() && child->getBounds().intersects (cand))
                        return true;
                return false;
            };
            const int candXs[4] = {
                hiddenOnOtherTab ? anchorBox.getX() : (anchorBox.getX() < 760 ? 356 : anchorBox.getX() + 124),
                anchorBox.getX() < 760 ? 378 : 1108,
                juce::jmax (anchorBox.getX() + 120, anchorBox.getRight() - tw),
                anchorBox.getX()
            };
            juce::Rectangle<int> badgeR (juce::jlimit (8, getWidth() - tw - 8, candXs[0]), ty, tw, 21);
            for (int ci = 0; ci < 4; ++ci)
            {
                const juce::Rectangle<int> cand (juce::jlimit (8, getWidth() - tw - 8, candXs[ci]), ty, tw, 21);
                if (! hitsVisibleWidget (cand))
                {
                    badgeR = cand;
                    break;
                }
            }
            g.setColour (spotCol);
            g.fillRoundedRectangle (badgeR.toFloat(), 5.5f);
            g.setColour (Palette::readableOn (spotCol));
            auto fitTagF = GzzioLnF::fitFont (tagF, tagTxt, tw - 10);
            if (fitTagF.getHeight() < 14.0f) fitTagF = tagF;
            g.setFont (fitTagF);
            g.drawFittedText (tagTxt, badgeR.reduced (4, 0), juce::Justification::centred, 1, 0.85f);
        }
    }

    drawThemeCross (g);
}

void VocalGzzioContent::openRoutePopup (juce::Rectangle<int> anchorScreenBounds)
{
    if (isShowing())
    {
        auto panel = std::make_unique<RouteOutPanel> (processor, language);
        launchManagedCallOut (std::move (panel), toLocalCallOutAnchor (anchorScreenBounds, routeButton.getBounds()));
    }
    else
    {
        processor.setInputRouteMode ((processor.getInputRouteMode() + 1) % 5);
    }
    repaint();
}

void VocalGzzioContent::openStreamOutPopup (juce::Rectangle<int> anchorScreenBounds)
{
    if (isShowing())
    {
        auto panel = std::make_unique<StreamOutPanel> (processor, language);
        launchManagedCallOut (std::move (panel), toLocalCallOutAnchor (anchorScreenBounds, streamButton.getBounds()));
    }
    repaint();
}

void VocalGzzioContent::openStandaloneAudioSettings()
{
    launchStandaloneAudioMonoDialog (processor, language);
}

void VocalGzzioContent::openStageStudioPopup (juce::Rectangle<int> anchorScreenBounds)
{
    if (isShowing())
    {
        const auto localAnchor = toLocalCallOutAnchor (anchorScreenBounds, stageButton.getBounds());
        auto panel = std::make_unique<StageStudioPanel> (*this, processor, language, localAnchor);
        launchManagedCallOut (std::move (panel), localAnchor);
    }
    else
    {
        processor.toggleBgmPlaying();
    }
    repaint();
}

void VocalGzzioContent::requestMiniBarMode (bool enable)
{
    if (auto* ed = findParentComponentOfClass<VocalGzzioEditor>())
        ed->setMiniBarMode (enable);
}

void VocalGzzioContent::openIrSelectorMenu (juce::Rectangle<int> anchorScreenBounds)
{
    juce::ignoreUnused (anchorScreenBounds);
    processor.clearCustomIrFile();
}

//==============================================================================
// 🕰️ 歴代バージョン呼び出し（世代タイムマシン）＆ オンデマンド遅延読み込み・世代別省負荷エンジン
//   - 全19世代の定義は static constexpr テーブルに保持（起動時のヒープ確保 0 バイト）
//   - プレビュー画像はポップアップが開いている間だけ「現在選択中の1枚」のみをオンデマンド読込し、
//     別世代への切替時やポップアップ閉鎖時に即座に解放（常駐メモリ 0 バイト）
//   - 旧世代を呼び出した際は、その世代に存在しなかった後発DSPを processBlock / updateParameters で
//     完全スリープ（0 CPU）させ、当時の軽快な動作負荷と画面構成を忠実に再現
//==============================================================================
const VocalGzzioContent::LegacyVersionSpec& VocalGzzioContent::getLegacyVersionSpec (int id) noexcept
{
    static constexpr LegacyVersionSpec kSpecs[kLegacyVersionCount] = {
        { 0,  820, "v" JucePlugin_VersionString,
          "最新 プロ仕様音質刷新・全DSP音割れ根治・フラット起動・縦型ジュース・パッド編集",
          "Current Flagship — Pro-Stealth DSP, Zero-Distortion, Flat Startup & Pad Map",
          "最新の『v" JucePlugin_VersionString " Pro-Stealth & Additive Studio Edition』！バレない自然な歌うま・音程補正、全SYNCROOMガード＆劣化修復の音割れ完全根治、ノイズゲート揺れ解消、完全フラット足し算起動・全プリセット無リバーブ化、部屋ノイズ学習の共有保持、連続ライブAI学習、ゆるふわ縦型ジュース復活、高FPS滑らかチューナー、詳細画面I/O常設、大文字歴代UI、コントローラー自由割当編集を搭載。",
          "Latest v" JucePlugin_VersionString " Flagship! Delivers undetectable Pro-Stealth pitch/singing support, zero-distortion SYNCROOM & Mic Fix DSP, hysteresis noise gate, flat additive startup with dry presets, shared room-noise profile, continuous live AI learning, tactile Yurufuwa vertical juice sliders, high-FPS tuner, always-visible Detailed I/O, large-font version history & customizable controller map.",
          "assets/styles-5.0.0.png", 0, true, 0, 4, 0 },

        { 1,  800, "v8.0.0",
          "全画面オーバーホール・完全実測計器・6大かんたんデッキ＆超軽量描画",
          "Grand Studio Overhaul, Honest Metering & Scoped Singing UI",
          "『v8.0.0 Grand Studio Overhaul Edition』世代。無音時の偽スペクトラム・偽メーターを撤廃した実測スタジオ計器、14ノブ画面を含む真・統一5画面ナビ、かんたん画面の1クリック6大ボーカルシーン直通デッキ、ゆるふわ100%パステル調和、歌唱時差分再描画を搭載。v8.1.0の『オケ馴染み接着＆OBS不割』モードは休止します。",
          "v8.0.0 Grand Studio Overhaul: Honest real-time studio metering, unified 5-screen nav across all 5 views including 14-Knob, 1-click 6-Scene Easy Deck, 100% harmonious Yurufuwa Pastel UI & dirty-rect singing UI optimization. Pauses v8.1 Oke-Glue & OBS -3.5dBTP mode.",
          "assets/styles-5.0.0.png", 0, true, 0, 4, 0 },

        { 2,  700, "v7.0.0",
          "真・超軽量DSP＆ゆるふわ完全復活＆統一5画面＆世界10言語",
          "True Ultra-Lite DSP, Yurufuwa Revival & Global 10-Lang",
          "『v7.0.0 Global & True Ultra-Lite & Yurufuwa Revival Edition』世代。⚡軽量ボタン直結の真・超軽量DSPモード、🌸ゆるふわパステルUI完全復活、統一5画面バー、詳細画面ミュート常設、左列ホバー連動スポットライト、世界10言語ネイティブ対応を搭載。",
          "v7.0.0 Global & True Ultra-Lite Edition: True Ultra-Lite DSP Mode linked to 1-click Lite button, Yurufuwa Pastel UI revival, unified 5-screen nav bar, always-visible Mute, Signal-Path hover spotlight & 10 global languages.",
          "assets/styles-5.0.0.png", 0, true, 0, 4, 0 },

        { 3,  690, "v6.9.0",
          "起動0秒音質ロック＆無変調シルク・ノイズ純化",
          "Zero-Drift Startup Lock & Silky Anti-Shafu Denoise",
          "『v6.9.0 Startup Zero-Drift & Silky Anti-Shafu Denoise Edition』世代。ノイズカット時の『シャフシャフ』変調音を根絶する連続シルク保護デノイザと、起動直後から一定の音質を保証する起動0秒プライミング＆SYNCROOM全ガード・特別版BNモードを搭載。",
          "v6.9.0 Startup Zero-Drift & Silky Anti-Shafu Denoise Edition: Eliminates high-band swishing/chattering during noise cut and locks vocal tone from t=0.00s.",
          "assets/styles-5.0.0.png", 0, true, 0, 4, 0 },

        { 4,  680, "v6.8.0",
          "SYNCROOM 防音室箱鳴り浄化・サビ高音鎮静＆マイク距離補正",
          "SYNCROOM 0ms Booth De-Box, Belt Silk & Mic Distance",
          "『v6.8.0 SYNCROOM Booth & Belt Silk Edition』世代。追加遅延0.00ms『簡易防音室580Hz箱鳴り動的デボックス浄化』『サビ高音3kHz耳刺さりシルク鎮静＆開放エアー』『マイク距離自動バランサー』、★特別版BNモード・★かんたん・老眼大字/色弱CUDを搭載。v6.9.0の無変調シルク純化＆起動0秒プライミングは従来動作へ戻ります。",
          "v6.8.0 SYNCROOM Booth & Belt Silk Edition: 0.00ms Soundproof-Booth 580Hz Dynamic De-Boxer, High-Chorus 3kHz Ear-Glare Silk Tamer & Mic-Distance Stabilizer. Reverts v6.9 Silky Anti-Shafu Denoise & Startup Zero-Drift priming.",
          "assets/styles-5.0.0.png", 0, true, 0, 4, 0 },

        { 5,  670, "v6.7.0",
          "SYNCROOM デュエット分離・子音リズム明瞭＆スマホ倍音翻訳",
          "SYNCROOM 0ms Duet Pocket, Rhythm Snap & Phone Bass",
          "『v6.7.0 SYNCROOM Duet & Smartphone Edition』世代。追加遅延0.00ms『非歯擦・子音リズム明瞭スナップ』『デュエット・ハモリ声被り分離ポケット』『スマホ小型スピーカー2f0/3f0倍音翻訳』、★特別版BNモード・★かんたん・老眼大字/色弱CUDを搭載。v6.8.0の『防音室浄化＆高音鎮静』モードは休止します。",
          "v6.7.0 SYNCROOM Duet & Smartphone Edition: 0.00ms Non-Sibilant Consonant Rhythm Snap, Duet Anti-Collision Pocket & Missing-Fundamental Smartphone Bass Translator. Pauses v6.8 Booth De-Box & Belt Silk mode.",
          "assets/styles-5.0.0.png", 0, true, 0, 4, 0 },

        { 6,  660, "v6.6.0",
          "★特別版BNモード・かんたん＆老眼/色弱CUD・吹かれ防御＆音程明瞭",
          "Special BN Mode, Easy/Presbyopia/CUD UI & 0ms De-Plosive / Pitch-Focus",
          "『v6.6.0 Special BN Mode & Plosive/Pitch-Focus Edition』世代。冬バラード落ちサビ〜50/58ms開放を再現する★特別版『BNモード』、★かんたん1クリック直通＆老眼大字・色弱CUD配慮、0.00ms『吹かれ防御＆密閉イヤモニ音程明瞭』を搭載。v6.7.0以降のモードは休止します。",
          "v6.6.0 Special BN Mode & Plosive/Pitch-Focus Edition: Winter ballad climax BN Mode, Easy/Presbyopia/CUD accessibility, and 0.00ms De-Plosive & IEM Pitch-Focus. Pauses v6.7+ modes.",
          "assets/styles-5.0.0.png", 0, true, 0, 4, 0 },

        { 7,  650, "v6.5.0",
          "SYNCROOM 夜・小声フルボイス倍音復元 ＆ DualSense自動補正・クリーン初期化",
          "SYNCROOM 0ms Night Full-Voice, DualSense Auto-Zero & Clean Reset",
          "『v6.5.0 SYNCROOM Night Full-Voice Edition』世代。深夜小声でも部屋のサー音を増やさず声帯閉鎖倍音と音圧を0.00ms復元する『夜・小声フルボイス』、DualSense中立補正、完全クリーン初期化を搭載。v6.6.0以降の『吹かれ防御＆音程明瞭』『特別版BNモード』等は休止します。",
          "v6.5.0 SYNCROOM Night Full-Voice Edition: 0.00ms glottal harmonic synthesis & noise-freeze upward rider, DualSense auto-zero & Clean Neutral Reset. Pauses v6.6+ modes.",
          "assets/styles-5.0.0.png", 0, true, 0, 4, 0 },

        { 8,  640, "v6.4.0",
          "SYNCROOM ハウリング瞬間ノッチ遮断・音漏れ抑制 ＆ 合奏超タイト残響",
          "SYNCROOM 0ms Anti-Howl Notch, Click-Bleed Guard & Tight Space",
          "『v6.4.0 SYNCROOM Anti-Howl Edition』世代。0.00ms『ハウリング瞬間ノッチ防御(-18dB)』、声の頭欠けゼロ『イヤモニ・クリック音漏れ抑制(-13dB)』、『相手送り:合奏超タイト残響』を搭載。v6.5.0以降の『夜・小声フルボイス』等は休止します。",
          "v6.4.0 SYNCROOM Anti-Howl Edition: 0.00ms Anti-Howl surgical notch (-18dB), headphone metronome click-bleed suppressor (-13dB), and Partner-Friendly Tight Space. Pauses v6.5+ modes.",
          "assets/styles-5.0.0.png", 0, true, 0, 4, 0 },

        { 9,  630, "v6.3.0",
          "SYNCROOM 0.0ms 合奏配信 ＆ MC自動ドライ・サビ不割ガード",
          "SYNCROOM 0.0ms Live Session & Auto-MC Dry Guard",
          "『v6.3.0 SYNCROOM Live Edition』世代。追加遅延0.00ms『SYNCROOM合奏エンジン（115Hzカブリ除去・2.85kHzバンドポケット・Aメロ浮上ライダー・-1.0dBTPサビ不割ガード）』と『MC自動ドライ』を搭載。v6.4.0以降のハウリング瞬間防御＆夜・小声フルボイスは休止します。",
          "v6.3.0 SYNCROOM Live Edition: Zero-latency 0.00ms SYNCROOM Session Engine and Auto-MC Talk Dry. Pauses v6.4+ Anti-Howl & Night Full-Voice.",
          "assets/styles-5.0.0.png", 0, true, 0, 4, 0 },

        { 10, 620, "v6.2.0",
          "Obsidian Acoustic Console ＆ 52帯域歌声ライブ音響ステージ",
          "Obsidian Acoustic Console & 52-Band Live Vocal Stage",
          "『v6.2.0 Obsidian Acoustic Console』世代。リアルタイム52帯域倍音スペクトラム＆4ノード直接ドラッグ対応『歌声ライブ音響ステージ』、31目盛り削り出しスタジオノブ、双翼倍音トーンフェーダー、L/R 34段マスタリングLED＆100mmフェーダーを搭載。v6.3.0のSYNCROOM合奏＆MC自動ドライは休止します。",
          "v6.2.0 Obsidian Acoustic Console: Live 52-band Vocal Acoustic Stage with 4 draggable nodes, 31-tick machined studio dials, and L/R 34-LED Mastering Console Fader. Pauses v6.3 SYNCROOM & Auto-MC engine.",
          "assets/styles-5.0.0.png", 0, true, 0, 4, 0 },

        { 11, 610, "v6.1.1",
          "Vivid Tactile Studio ＆ 5大リファレンスMIX・歴代バックナンバー",
          "Vivid Tactile Studio & 5 Reference MIX Recipes",
          "『v6.1.1 Vivid Tactile Studio』世代。4区画タクタイルコンソール、メイン画面1クリック5大リファレンスMIX、曲キー即選択、リアルタイム入力波形＆シェイク警告、日本の四季パノラマUIを搭載。",
          "v6.1.1 Vivid Tactile Studio: 4-bay tactile console, 1-click 5 Reference Vocal MIX presets, main-screen Key selector, live input waveform & Panoramic Four Seasons UI.",
          "assets/styles-5.0.0.png", 0, true, 0, 4, 0 },

        { 12, 600, "v6.0.0",
          "Carbon Studio Monolith（工業ハードウェアUI・BS.1770 LUFS・超高域保護De-Ess）",
          "Carbon Studio Monolith (CNC Hardware UI, BS.1770 LUFS & Air-Safe De-Esser)",
          "第6.0世代『Carbon Edition』。フォージドカーボン14ノブUI、2D音響ベクトルパッド、詳細画面ライブLUFS/dBTPコンソール、11.8kHz超高域保護ディエッサー、M/Sリバーブ・ボーカルポケット、ADAA無折り返し倍音＆スペクトル予算調停エンジンを搭載。",
          "v6.0 Carbon Edition: 14-knob Carbon Monolith UI, 2D Acoustic Vector Crosshair, BS.1770 LUFS/dBTP Mastering Console, >11.8kHz Air-Preserving De-Esser & M/S Reverb Vocal Pocket.",
          "assets/styles-5.0.0.png", 0, true, 0, 0, 0 },

        { 13, 590, "v5.9.0",
          "マイク劣化・パリパリ／サフー0.0ms修復 ＆ 標準日本語スタジオUI",
          "0.0ms Broken-Mic Crackle/Safu Repair & Pro Studio UI",
          "追加遅延0.0ms『マイク劣化・パリパリ／サフー修復』、『うた自動』マイク劣化自動検知、REAPER/DAW音途切れ切り分け診断、2タップ倍音純化、12種声質カルテを搭載したv5.9世代です。v6.0のCarbonスペクトル調停・超高域保護・M/Sポケットは休止します。",
          "v5.9 suite: Zero-latency (0.0ms) Broken-Mic Crackle/Safu/Rub-and-Buzz Repair with consonant protection, Auto-Setup mic anomaly detection, DAW dropout diagnosis & Pro-Studio UI. Pauses v6.0 Carbon engine.",
          "assets/styles-5.0.0.png", 0, true, 9, 0, 3 },

        { 14, 580, "v5.8.0",
          "プロスタジオUI刷新・REAPER低負荷＆音途切れ切り分け診断",
          "Pro Studio UI Redesign & REAPER Dropout Diagnosis",
          "プロスタジオ品質モダンUI＆高視認配色、REAPER/DAWリアルタイム音途切れ切り分け診断＆⚡DAWライブ超低負荷モード、2タップ位相ロック倍音純化世代です。v5.9以降のマイク劣化修復・Carbonエンジンは休止します。",
          "v5.8 suite: Modern Pro-Studio UI & WCAG color palette, Real-time DAW vs Plugin dropout diagnosis & Live Ultra-Low-CPU Mode, and Dual-Tap Harmonic Purifier. Pauses v5.9+ Mic Repair & Carbon engine.",
          "assets/styles-5.0.0.png", 0, true, 6, 0, 4 },

        { 15, 570, "v5.7.0",
          "12種J-Pop声質カルテ・AI倍音同期ノイズ純化・完パケ艶リリーフ",
          "12-Type J-Pop Vocal Karte, AI Harmonic Purifier & Auto Polish",
          "無音免疫12帯域・12タイプJ-Pop声質カルテ『うた自動』、6種ノイズ指紋学習＆歌唱中ピッチ同期ハーモニック声抽出、完パケ艶＆喉締めオートリリーフを搭載したv5.7世代です。",
          "v5.7 suite: 12-type J-Pop Vocal Karte Auto-Setup, 6-class AI Noise Fingerprint & Pitch-Sync Harmonic Voice Extractor, and Auto Vocal Polish & Throat-Strain Relief.",
          "assets/styles-5.0.0.png", 0, true, 14, 0, 6 },

        { 16, 560, "v5.6.0",
          "統合マスタリング・4大スタジオ物理ライブSE＆全19テーマWCAG高視認UI",
          "Unified Mastering, 4 Studio Physical Live SE & 19-Theme WCAG UI",
          "4大スタジオライブSE物理合成（拍手・キラ・ドラム・ベル）、5列スタジオラック画面、全19テーマWCAG 4.5:1高コントラストUI、声量10割開放、Smart Sleep超軽量エンジン世代です。v5.7の完パケ艶リリーフピルを休止します。",
          "4 studio physical Live SE, 5-column Studio Rack layout, 19-theme WCAG >=4.5:1 high-contrast UI, 100% Vocal Dynamics & Smart Sleep generation.",
          "assets/styles-5.0.0.png", 0, true, 9, 2, 3 },

        { 17, 550, "v5.5.0",
          "声量10割開放・Smart Sleep超軽量・配信ミニバー＆音ズレ補正",
          "Full Vocal Dynamics, Smart Sleep, Mini-Bar & Sync Offset",
          "天の川風景テーマ、声量10割ダイレクト開放、最終音量0〜250%無歪みゲイン、Smart Sleep超軽量エンジン、📌配信ミニバー、±300ms音ズレ補正、裏ホットキー、歌唱表現4種を搭載したv5.5世代です。",
          "v5.5 Milky Way flagship suite: 100% Vocal Dynamics mode, 0-250% clean Output Volume, Smart Sleep ultra-light engine, Streaming Mini-Bar, +/-300ms Sync Offset & Global Hotkeys.",
          "assets/styles-5.0.0.png", 0, true, 18, 0, 6 },

        { 18, 541, "v5.4.1",
          "カスタムSE 4枠ポン出し・1080pスリム総合画面＆配信安定化",
          "Custom 4-Slot SE Pads, 1080p Decluttered Overview & Stability",
          "黄昏グラデーション景観と自作音源（.wav/.mp3/.flac/.ogg/.aiff）をセットできるカスタムSE 4枠パッド＆1080p整理済み総合画面世代。v5.5以降の配信ミニバー・音ズレ補正・歌唱表現4種を休止します。",
          "Twilight vista, custom 4-slot user SE pads, and decluttered 1080p overview generation. Pauses v5.5+ Mini-Bar, Sync Offset, Tail Vibrato, Vowel Align & Mix Bridge.",
          "assets/styles-5.0.0.png", 0, true, 16, 0, 6 },

        { 19, 540, "v5.4.0",
          "総合画面すっきり整理・自作音源SEパッド＆操作レスポンス高速化",
          "Decluttered Overview, Custom Audio SE Pads & Fast UI Response",
          "深海ラグーン景観と情報密度を見直して見やすく整理した総合画面・自作音源SEポン出しパッド世代。v5.5の後発歌唱表現DSP（語尾ビブラート・母音統一・発音グルーヴ・ミックス接続）は完全スリープします。",
          "Deep Lagoon vista & streamlined overview layout with custom user SE pads and cached backdrop rendering. Post-v5.4 vocal expression DSP sleeps at 0 CPU.",
          "assets/styles-5.0.0.png", 0, true, 17, 0, 6 },

        { 20, 530, "v5.3.0",
          "アップワード空気感・ピッチスイートスポット＆歌い手返しモニター",
          "Upward Air Shimmer, Pitch Sweet-Spot & Singer Cue Monitor",
          "夜明けオペラ景観、小声の息遣いを艶やかに持ち上げるアップワード空気感、心地よいピッチ補正スイートスポット、歌い手専用返しモニター世代。v5.4以降のカスタムSE枠・v5.5表現DSPを休止します。",
          "Opera dusk vista, Upward Air shimmer, musical Pitch Sweet-Spot tuning, and Singer Cue Monitor generation. Pauses v5.4+ Custom SE slots and v5.5 expression DSP.",
          "assets/styles-5.0.0.png", 0, true, 15, 0, 6 },

        { 21, 520, "v5.2.0",
          "部屋反響カット・ブレス整音・BGM歌抜け＆自動ボーカルライダー",
          "Room De-Reverb, Breath Tamer, BGM Unmask & Auto Vocal Rider",
          "ミント・クチュールステージ配色と宅録の部屋鳴りを抑える反響カット、ブレス整音、カラオケBGM帯域アンマスク＆BGM連動ボーカルライダー世代。v5.3以降のアップワード空気感・返しモニター以降を休止します。",
          "Mint Couture Stage & Room De-Reverb, Breath Control, BGM Spectral Unmasking & BGM-linked Vocal Rider generation. Pauses v5.3+ Upward Air & Singer Cue.",
          "assets/styles-5.0.0.png", 0, true, 12, 1, 2 },

        { 22, 510, "v5.1.0",
          "4大名機マイクモデリング・サビ自動検知＆18種ハモリ拡張",
          "4 Legendary Studio Mic Models, Auto-Chorus & 18-Mode Harmony",
          "ノワール・ステージ配色、U87/C800G/SM7B/251の名機マイクモデリング、サビ自動検知ディレクター、18種ユニゾン＆ボイチェンクイックスタジオ世代。v5.2以降の部屋反響カット・BGM連動系を休止します。",
          "Noir Stage, 4 legendary studio mic models, Auto-Chorus Director, 18-mode harmony & Voice Changer Quick Studio. Pauses v5.2+ De-Reverb & BGM Unmask.",
          "assets/styles-5.0.0.png", 0, true, 11, 1, 2 },

        { 23, 500, "v5.0.0",
          "星空・海5景・3軸60種パレット・タッチ対応・サビ盛＆ライブSE",
          "Sky/Sea 5 Vistas, 3-Axis 60-Preset Palette, Touch & Live SE",
          "星空・海5景テーマ、3軸直交プリセット60種、指上特大ルーペ、1クリックサビ盛り、4種ライブSE、実測IR残響世代。v5.1以降のマイクモデリング＆サビ自動検知を休止します。",
          "5 Sky/Sea themes, 60 orthogonal 3-axis presets, touch loupe, manual Chorus Boost, Live SE pads, and IR reverb. Pauses v5.1+ Mic Modeler & Auto-Chorus.",
          "assets/styles-5.0.0.png", 0, true, 14, 0, 6 },

        { 24, 490, "v4.9.0",
          "星空・海・黄昏 5景コレクション＆天球ガラスオーブ",
          "Sky, Ocean & Dusk 5 Vistas & Celestial Glass Orb",
          "天球ガラスオーブ＆アストロラーベ金環ダイヤルと星空・深海5景テーマ世代。v5.0以降のサビブースト・ライブSEパッド・フッタードックを休止します。",
          "Celestial glass orb & astrolabe gold dials with 5 sky/ocean themes. Pauses v5.0+ Chorus Boost & Live SE dock.",
          "assets/styles-4.9.0.png", 0, true, 14, 0, 6 },

        { 25, 480, "v4.8.0",
          "歌枠ステージスタジオ（BGM・完パケ録音・声質診断）",
          "Stage Studio (BGM Player, FullMix WAV Rec & AI Voice Target)",
          "オーロラ・ティール Argon Cockpit 総合画面にBGMプレイヤー・30秒さかのぼり録音・5秒声質ターゲット診断を搭載した配信特化世代です。",
          "Aurora teal Argon Cockpit overview with BGM player, 30s retroactive WAV recording, and 5s AI voice target diagnosis.",
          "interface-compatibility-4.8.0.png", 0, true, 4, 0, 0 },

        { 26, 460, "v4.6.0",
          "Argon 2D声質重力オーブ＆4種類の総合画面構成",
          "Argon 2D Voice Gravity Orb & 4 Overview Architectures",
          "2D声質重力オーブ（倍音・声芯・空気・立体）と4種類の画面構成（コックピット/ライバー/ラック/クラシック）が確立された世代です。",
          "2D Voice Gravity Orb (Velvet/Focus/Silk/Halo) and 4 switchable overview architectures.",
          "overview-ja-4.6.0.png", 0, true, 0, 0, 0 },

        { 27, 440, "v4.4.0",
          "クチュール・コスメ 5色＆Vライバーステージ",
          "Couture Cosmetics 5 Palettes & V-Liver Stage",
          "女性Vライバー・歌い手向けのクチュール5色パレットと宝石ダイヤル・12連マカロンリボンを搭載した華やかな総合画面世代です。",
          "Couture Cosmetics 5 color palettes, jewel dials, and 12-dial ribbon tailored for V-Livers and singers.",
          "assets/archive-ui/v4.4.0_liver_stage.png", 0, true, 5, 1, 2 },

        { 28, 433, "v4.3.3",
          "3ステップ総合画面（オートミキサー＆実測部屋残響）",
          "3-Step Classic Overview (Auto-Mixer & Room IR Convolution)",
          "「1 整える・2 声をつくる・3 空間をつくる」の3カード総合画面と6種の部屋IR畳み込みリバーブ世代。Argon 4軸DSPは完全スリープします。",
          "Classic 3-card overview (Clean / Shape / Space) and 6 room IR spaces. Argon 4-axis DSP sleeps at 0 CPU.",
          "assets/archive-ui/v4.3.3_overview.png", 0, true, 0, 3, 10 },

        { 29, 400, "v4.0.0",
          "初代オーバービュー総合画面＆1クリックととのえる",
          "First-Gen Overview Screen & 1-Click Auto-Setup",
          "総合画面が初めて登場した記念すべき v4.0 世代。上部に大型チューナー、下部に3カードを並べたクラシック構成で軽快に動作します。",
          "The original v4.0 Overview generation with large top tuner, 3-card layout, and lightweight DSP.",
          "assets/archive-ui/v4.2.0_overview.png", 0, true, 0, 3, 10 },

        { 30, 310, "v3.1.0",
          "「音のとおり道」左列常設＆詳細3列スタジオ画面",
          "Signal Path Rail & 3-Column Studio Detail View",
          "左端に「音のとおり道」8モジュール列を常設した詳細3列レイアウト世代。「つぶさない」保護・自動ノイズ再学習・アコギピック抑制を搭載。",
          "3-column detail layout with the 8-module Signal Path Rail, Anti-Crush guard, and auto noise re-learn.",
          "assets/archive-ui/v4.3.3_detail.png", 1, true, 0, 0, 7 },

        { 31, 240, "v2.4.0",
          "かんたん1列モード（10秒おまかせ設定＋よく使う7ツマミ）",
          "Easy 1-Row Mode (10s Auto-Setup + 7 Essential Knobs)",
          "初めてでも迷わず触れる「かんたんモード」世代。10秒おまかせ設定・大型チューナー・よく使う7ツマミだけに絞った超低負荷レイアウトです。",
          "Easy 1-row mode with 10s Auto-Setup, large pitch tuner, and 7 essential giant knobs.",
          "assets/archive-ui/v2.4.0_simple.png", 1, false, 0, 0, 7 },

        { 32, 200, "v2.0.0",
          "エモート表現（息・エモ・サビリフト）＆伝統2列詳細画面",
          "Emote Expression (Breath/Emo/Chorus Lift) & 2-Column UI",
          "左列「音のとおり道」以前の伝統的な2列詳細画面。息・エモ・サビリフト・ピッチ補正・5人ユニゾンまでの構成で軽快に動作します。",
          "Classic 2-column detail UI with Breath/Emo/Chorus Lift, Auto-Tune, and 5-Voice Unison.",
          "assets/archive-ui/v1.9.0_standard.png", 1, true, 0, 0, 7 },

        { 33, 170, "v1.7.0",
          "ゆるふわパステル＆機械式ギア2列画面",
          "Yuru-Kawa Pastel & Mechanical Gear 2-Column UI",
          "大人気の「ゆるふわ」パステル配色と機械式デュアルギアツマミ・右下のジュースサーバーが登場した2列世代。ピッチ補正・ユニゾン休止で超低負荷。",
          "Beloved Yuru-Kawa pastel theme with dual-gear knobs and corner dispenser in a 2-column layout. Very low CPU.",
          "assets/archive-ui/v1.7.0_yurufuwa.png", 1, true, 1, 1, 7 },

        { 34, 130, "v1.3.0",
          "ダーク・ネイビー2列スタジオ＆スマート動的EQ",
          "Dark Navy 2-Column Studio & Smart Dynamic EQ",
          "ダーク・ネイビー配色と3バンド手動/自動スマート動的EQが確立された初期2列スタジオ世代。基本ストリップのみで極小CPU負荷で動作します。",
          "Early 2-column dark navy studio UI with 3-band Smart Dynamic EQ and core vocal strip at minimal CPU load.",
          "assets/archive-ui/v1.3.0_ui.png", 1, true, 20, 2, 9 },

        { 35, 100, "v1.0.0",
          "初代 クリーム・フラット1列縦積み（原点・最軽量モード）",
          "Original Cream Flat 1-Column Stack (Origin & Ultra-Light)",
          "記念すべき初代 VocalGzzio v1.0.0！明るいクリーム背景・フラットリングダイヤル・基本18ツマミ縦積み構成。後発DSPを全休止し最軽量で動作します。",
          "The original VocalGzzio v1.0.0! Warm cream flat UI, 1-column stacked 18-knob strip, and all post-v1.0 DSP asleep for minimum CPU.",
          "assets/archive-ui/v1.0.0_ui.png", 1, true, 19, 3, 8 }
    };
    return kSpecs[juce::jlimit (0, kLegacyVersionCount - 1, id)];
}

void VocalGzzioContent::applyLegacyVersion (int versionId, bool keepEcoGate)
{
    const auto& spec = getLegacyVersionSpec (versionId);
    if (! keepEcoGate)
        processor.setLegacyEcoGate (true);
    const bool eco = processor.getLegacyEcoGate();
    processor.setLegacyVersionState (spec.id, spec.era);
    if (spec.era < 590 && eco)
        processor.setMicSafuMode (0);
    lastAppliedLegacyVer = spec.id;
    lastAppliedLegacyEco = eco;
    detailReturnLatestRect = {};

    // 1. 先に世代固有の装飾フラグ・テーマ・総合画面アーキテクチャを適用
    //    (setThemeMode 内の refreshLanguage が v1.0.0 / v1.3.0 / v2.4.0 の英語ラベルを上書きしないよう順序を厳守)
    const bool wantHistoricArt = (spec.id > 0)
                              && (spec.knobStyle == 1 || spec.knobStyle == 2 || spec.knobStyle == 6 || spec.knobStyle == 7);
    setKnobInnerArtOn (wantHistoricArt);
    setThemeMode (spec.themeId);
    setOverviewLayoutMode (spec.ovLayout, true);

    // 2. 世代の画面モード（総合画面 vs 詳細/かんたん画面）と世代別ラベル・ツマミ可視性を確定
    focusMode = false;
    pathRail.focusBtn.setToggleState (false, juce::dontSendNotification);
    pathRail.setSelected (-1);
    advancedMode = spec.advMode;
    setOverview (spec.pageMode == 0);
    if (spec.pageMode != 0)
        setAdvanced (spec.advMode);

    applyThemeToKnobs();
    updateTabVisibility();
    overviewBackdropKey.w = 0;

    if (isOverview())
    {
        updateOverviewVisibility();
        resizedOverview();
    }
    else
    {
        resized();
    }
    tuner.resized();

    const juce::String msg = (spec.id == 0)
        ? language->T ("最新 v" JucePlugin_VersionString "（プロ仕様音質刷新・音割れ根治・フラット起動・縦型ジュース・詳細I/O・パッド編集）に戻しました。",
                       "Restored latest v" JucePlugin_VersionString " (Pro-Stealth DSP, Zero-Distortion, Flat Startup, Vertical Juice & Pad Map).")
        : (language->T ("歴代バージョン再現: ", "Recalled Legacy Version: ")
           + juce::String (spec.verTag) + " — "
           + juce::String::fromUTF8 (language->english ? spec.titleEn : spec.titleJa)
           + (eco ? language->T ("  [世代別省負荷ゲート ON: 未搭載の後発DSPを完全スリープ]",
                                 "  [Era Eco-Gate ON: Post-era DSP asleep at 0 CPU]")
                  : juce::String()));
    overviewHint = msg;
    infoText     = msg;
    autoSetupMsg = msg;
    if (onUiStateChange)
    {
        onUiStateChange ("ui_legacy_ver", spec.id);
        onUiStateChange ("ui_legacy_era", spec.era);
        onUiStateChange ("ui_legacy_eco", eco ? 1 : 0);
        onUiStateChange ("ui_arch",       spec.ovLayout);
        onUiStateChange ("ui_overview",   spec.pageMode == 0 ? 1 : 0);
    }
    repaint();
}

class LegacyVersionPopup : public juce::Component,
                           public EditorPopupLifecycleHook
{
public:
    explicit LegacyVersionPopup (VocalGzzioContent& ownerContent)
        : owner (ownerContent),
          safeOwner (&ownerContent),
          language (ownerContent.language),
          inspectedId (juce::jlimit (0, VocalGzzioContent::kLegacyVersionCount - 1,
                                     ownerContent.processor.getLegacyVersionId()))
    {
        setComponentID ("legacyVersionPopup");
        setSize (1260, 738);
        loadPreviewOnDemand (inspectedId, true);
    }

    ~LegacyVersionPopup() override
    {
        // ポップアップを閉じた瞬間にプレビュー画像メモリを即座に解放（常駐メモリ 0 バイト）
        cachedPreview = juce::Image();
        cachedId      = -1;
    }

    void detachBeforeEditorDestroyed() noexcept override
    {
        detached      = true;
        cachedPreview = juce::Image();
        cachedId      = -1;
    }

    void selectAndInspect (int id, bool applyImmediately)
    {
        if (detached || safeOwner == nullptr)
            return;
        inspectedId = juce::jlimit (0, VocalGzzioContent::kLegacyVersionCount - 1, id);
        if (applyImmediately)
            owner.applyLegacyVersion (inspectedId, true);
        loadPreviewOnDemand (inspectedId, applyImmediately);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        if (detached || safeOwner == nullptr)
            return;
        const auto bounds = getLocalBounds();
        const auto bf     = bounds.toFloat();

        const juce::Colour kBgTop  (0xff0d1520);
        const juce::Colour kBgBot  (0xff070c14);
        const juce::Colour kPanel  (0xff142030);
        const juce::Colour kPanel2 (0xff19283c);
        const juce::Colour kLn     (0xff2c4260);
        const juce::Colour kInk    (0xfff4f8fd);
        const juce::Colour kSoft   (0xffa4b8d0);
        const juce::Colour kGold   (0xfff5c84c);
        const juce::Colour kCyan   (0xff5ce1e6);
        const juce::Colour kGreen  (0xff3dd68c);
        const juce::Colour kSalmon (0xffff6e82);

        g.setGradientFill (juce::ColourGradient (kBgTop, 0.0f, 0.0f,
                                                 kBgBot, 0.0f, bf.getHeight(), false));
        g.fillRoundedRectangle (bf, 14.0f);
        g.setColour (kGold.withAlpha (0.85f));
        g.drawRoundedRectangle (bf.reduced (0.8f), 14.0f, 2.0f);

        // ---- 1. ヘッダーバー ----
        const juce::Rectangle<int> hdr (16, 12, getWidth() - 32, 46);
        g.setColour (kPanel2);
        g.fillRoundedRectangle (hdr.toFloat(), 10.0f);
        g.setColour (kLn);
        g.drawRoundedRectangle (hdr.toFloat().reduced (0.5f), 10.0f, 1.2f);

        g.setColour (kGold);
        g.setFont (GzzioLnF::uiFont (20.0f, true));
        const juce::String curVerStr (JucePlugin_VersionString);
        g.drawFittedText (language->english
                              ? ("Legacy Version Time Machine (v1.0.0 - v" + curVerStr + ")")
                              : (juce::String::fromUTF8 ("歴代バージョン呼び出し・世代タイムマシン (v1.0.0 〜 v") + curVerStr + ")"),
                          { hdr.getX() + 14, hdr.getY() + 2, 540, 24 },
                          juce::Justification::centredLeft, 1, 0.88f);

        g.setColour (kCyan);
        g.setFont (GzzioLnF::uiFont (13.8f, true));
        g.drawFittedText (language->T ("⚡ クリックで即ライブ切替＆実機プレビュー ／ ダブルクリックで確定して閉じる",
                                       "⚡ Click to live-switch & preview / Double-click to recall & close"),
                          { hdr.getX() + 14, hdr.getY() + 25, 620, 18 },
                          juce::Justification::centredLeft, 1, 0.88f);

        const bool ecoOn = owner.processor.getLegacyEcoGate();
        ecoBtnRect    = { hdr.getRight() - 476, hdr.getY() + 6, 224, 34 };
        latestBtnRect = { hdr.getRight() - 244, hdr.getY() + 6, 154, 34 };
        closeBtnRect  = { hdr.getRight() - 82,  hdr.getY() + 6, 72,  34 };

        auto drawBtn = [&] (juce::Rectangle<int> r, juce::Colour col, bool active, const juce::String& txt)
        {
            const auto rf = r.toFloat();
            g.setColour (active ? col.withAlpha (0.28f) : kPanel);
            g.fillRoundedRectangle (rf, 8.0f);
            g.setColour (active ? col : kLn.brighter (0.18f));
            g.drawRoundedRectangle (rf.reduced (0.5f), 8.0f, active ? 1.8f : 1.1f);
            g.setColour (kInk);
            g.setFont (GzzioLnF::uiFont (14.5f, true));
            g.drawFittedText (txt, r.reduced (6, 0), juce::Justification::centred, 1, 0.85f);
        };

        drawBtn (ecoBtnRect, kGreen, ecoOn,
                 ecoOn ? language->T ("世代別省負荷ゲート: ON", "Era Eco-Gate: ON")
                       : language->T ("世代別省負荷ゲート: OFF", "Era Eco-Gate: OFF"));
        drawBtn (latestBtnRect, kCyan, owner.processor.getLegacyVersionId() == 0,
                 language->english
                     ? (juce::String::fromUTF8 ("↺ Latest v") + curVerStr)
                     : (juce::String::fromUTF8 ("↺ 最新 v") + curVerStr + juce::String::fromUTF8 (" へ")));
        drawBtn (closeBtnRect, kSalmon, false,
                 language->T ("✕ 閉じる", "✕ Close"));

        // ---- 2. 左カラム：v8.3.0 大文字スクロール1列リスト（極小11.8px 3×12詰め込みを廃止し、16.5px見やすさ最優先設計！） ----
        const int leftX   = 16, leftY = 66, leftW = 588;
        const int listH   = getHeight() - leftY - 52;
        const int rowH    = 66;
        const int gapY    = 6;
        const int totalContentH = VocalGzzioContent::kLegacyVersionCount * (rowH + gapY);
        const int maxScroll     = juce::jmax (0, totalContentH - listH);
        scrollOffsetPx = juce::jlimit (0, maxScroll, scrollOffsetPx);

        listViewRect = { leftX, leftY, leftW - 18, listH };
        scrollTrackRect = { listViewRect.getRight() + 4, leftY, 12, listH };
        const int activeId = owner.processor.getLegacyVersionId();

        for (auto& r : cardRects) r = {};

        {
            juce::Graphics::ScopedSaveState ssList (g);
            g.reduceClipRegion (listViewRect);

            for (int i = 0; i < VocalGzzioContent::kLegacyVersionCount; ++i)
            {
                const int y = leftY + i * (rowH + gapY) - scrollOffsetPx;
                if (y + rowH < leftY || y > listViewRect.getBottom())
                    continue;

                const auto& sp = VocalGzzioContent::getLegacyVersionSpec (i);
                const juce::Rectangle<int> cardR (leftX, y, listViewRect.getWidth(), rowH);
                cardRects[(size_t) i] = cardR.getIntersection (listViewRect);

                const bool isAct  = (i == activeId);
                const bool isInsp = (i == inspectedId);
                const auto cf     = cardR.toFloat();
                const auto accCol = (i == 0) ? kCyan : (sp.era >= 500 ? juce::Colour (0xffa855f7) : (sp.era >= 400 ? kGold : kGreen));

                g.setColour (isInsp ? accCol.withAlpha (0.24f)
                                    : isAct ? accCol.withAlpha (0.14f)
                                            : kPanel);
                g.fillRoundedRectangle (cf, 10.0f);
                g.setColour (isInsp ? accCol : (isAct ? accCol.withAlpha (0.85f) : kLn));
                g.drawRoundedRectangle (cf.reduced (0.5f), 10.0f, isInsp ? 2.2f : (isAct ? 1.6f : 1.0f));

                // 大文字バージョンタグピル (16.2px bold)
                const juce::Rectangle<int> verPill (cardR.getX() + 10, cardR.getY() + 8, 96, 26);
                g.setColour (accCol.withAlpha (0.22f));
                g.fillRoundedRectangle (verPill.toFloat(), 6.0f);
                g.setColour (accCol);
                g.drawRoundedRectangle (verPill.toFloat().reduced (0.5f), 6.0f, 1.2f);
                g.setFont (GzzioLnF::uiFont (16.2f, true));
                g.drawFittedText (sp.verTag, verPill.reduced (4, 0), juce::Justification::centred, 1, 0.90f);

                // 画面種別・省負荷バッジ (14.0px bold)
                const juce::String modeTag = (sp.pageMode == 0)
                    ? (sp.ovLayout == 4 ? language->T ("Vivid総合", "Vivid")
                       : sp.ovLayout == 2 ? language->T ("5列Rack", "Rack")
                       : sp.ovLayout == 1 ? language->T ("Stage", "Stage")
                       : sp.ovLayout == 3 ? language->T ("3枚総合", "3-Card")
                                          : language->T ("総合", "Overview"))
                    : (sp.advMode ? (sp.era >= 300 ? language->T ("詳細3列", "3-Col")
                                     : (sp.era <= 100 ? language->T ("初代1列", "1-Col") : language->T ("伝統2列", "2-Col")))
                                  : language->T ("簡単1列", "1-Row"));
                const int sleepPct = juce::jlimit (0, 84, juce::jmax (1, (610 - sp.era) * 16 / 100));
                const juce::String ecoTag = (sp.era >= 600)
                    ? language->T ("FULL", "FULL")
                    : (language->T ("省負荷 -", "ECO -") + juce::String (sleepPct) + "%");
                g.setColour (isAct ? kGold : kSoft);
                g.setFont (GzzioLnF::uiFont (14.0f, true));
                g.drawFittedText ((isAct ? juce::String::fromUTF8 ("✓ 適用中 · ") : juce::String()) + modeTag + " / " + ecoTag,
                                  { verPill.getRight() + 10, cardR.getY() + 8, cardR.getWidth() - 126, 26 },
                                  juce::Justification::centredRight, 1, 0.88f);

                // 世代タイトル（16.5px bold・潰れゼロでくっきり判読！）
                g.setColour (kInk);
                g.setFont (GzzioLnF::uiFont (16.5f, true));
                g.drawFittedText (juce::String::fromUTF8 (language->english ? sp.titleEn : sp.titleJa),
                                  { cardR.getX() + 12, cardR.getY() + 36, cardR.getWidth() - 24, 24 },
                                  juce::Justification::centredLeft, 1, 0.88f);
            }
        }

        // スクロールバー描画
        g.setColour (kPanel2);
        g.fillRoundedRectangle (scrollTrackRect.toFloat(), 6.0f);
        if (maxScroll > 0)
        {
            const float thumbH = juce::jmax (38.0f, (float) listH * ((float) listH / (float) totalContentH));
            const float thumbY = (float) leftY + ((float) scrollOffsetPx / (float) maxScroll) * ((float) listH - thumbH);
            g.setColour (kCyan.withAlpha (0.85f));
            g.fillRoundedRectangle ((float) scrollTrackRect.getX() + 1.5f, thumbY, (float) scrollTrackRect.getWidth() - 3.0f, thumbH, 5.0f);
        }

        // 左下ページ送りボタン（マウスホイールなしでも楽に上下スクロール可能）
        const int navY = listViewRect.getBottom() + 8;
        pageUpRect   = { leftX,               navY, 175, 34 };
        pageDownRect = { leftX + 185,         navY, 175, 34 };
        drawBtn (pageUpRect,   kCyan, scrollOffsetPx > 0,         language->T ("▲ 上へスクロール", "▲ Scroll Up"));
        drawBtn (pageDownRect, kCyan, scrollOffsetPx < maxScroll, language->T ("▼ 下へスクロール", "▼ Scroll Down"));
        g.setColour (kSoft);
        g.setFont (GzzioLnF::uiFont (13.8f, true));
        g.drawFittedText (language->T ("ホイールで一覧スクロール可", "Mouse-wheel supported"),
                          { pageDownRect.getRight() + 10, navY, leftW - 375, 34 },
                          juce::Justification::centredRight, 1, 0.88f);

        // ---- 3. 右カラム：実機ライブプレビュー ＆ 世代別スリープDSP内訳・決定ドック ----
        const int rightX = leftX + leftW + 14;
        const int rightW = getWidth() - rightX - 16;
        const auto& insp = VocalGzzioContent::getLegacyVersionSpec (inspectedId);

        const juce::Rectangle<int> prevBox (rightX, leftY, rightW, 356);
        g.setColour (kPanel2);
        g.fillRoundedRectangle (prevBox.toFloat(), 11.0f);
        g.setColour (kLn.brighter (0.15f));
        g.drawRoundedRectangle (prevBox.toFloat().reduced (0.6f), 11.0f, 1.4f);

        const juce::Rectangle<int> imgArea = prevBox.reduced (10, 10).withTrimmedBottom (26);
        if (cachedPreview.isValid())
        {
            g.setColour (juce::Colour (0xff090e15));
            g.fillRoundedRectangle (imgArea.toFloat(), 8.0f);
            g.drawImageWithin (cachedPreview, imgArea.getX(), imgArea.getY(), imgArea.getWidth(), imgArea.getHeight(),
                               juce::RectanglePlacement::centred | juce::RectanglePlacement::onlyReduceInSize);
            g.setColour (kLn.brighter (0.25f));
            g.drawRoundedRectangle (imgArea.toFloat().reduced (0.5f), 8.0f, 1.1f);
        }
        else
        {
            drawSchematicEraPreview (g, imgArea, insp);
        }

        g.setColour (kSoft);
        g.setFont (GzzioLnF::uiFont (14.4f, true));
        const bool isLiveSnap = (inspectedId == activeId && cachedPreview.isValid());
        g.drawFittedText (isLiveSnap
                              ? (language->T ("● 実機ライブプレビュー: ", "● Live Preview: ")
                                 + juce::String (insp.verTag) + "  ("
                                 + juce::String (cachedPreview.getWidth()) + "x" + juce::String (cachedPreview.getHeight()) + ")")
                              : (language->T ("プレビュー: ", "Preview: ")
                                 + juce::String (insp.verTag)
                                 + language->T ("（カードクリックで即切替）", " (Click card to live-render)")),
                          { prevBox.getX() + 12, prevBox.getBottom() - 26, prevBox.getWidth() - 24, 22 },
                          juce::Justification::centredLeft, 1, 0.88f);

        // 下部：大文字世代解説 ＆ 省負荷スリープ対象DSP表示 ＆ 決定ボタン
        const juce::Rectangle<int> infoBox (rightX, prevBox.getBottom() + 10, rightW, getHeight() - (prevBox.getBottom() + 10) - 14);
        g.setColour (kPanel);
        g.fillRoundedRectangle (infoBox.toFloat(), 11.0f);
        g.setColour (kGold.withAlpha (0.80f));
        g.drawRoundedRectangle (infoBox.toFloat().reduced (0.6f), 11.0f, 1.5f);

        g.setColour (kGold);
        g.setFont (GzzioLnF::uiFont (20.5f, true));
        g.drawFittedText (juce::String (insp.verTag) + " : "
                          + juce::String::fromUTF8 (language->english ? insp.titleEn : insp.titleJa),
                          { infoBox.getX() + 14, infoBox.getY() + 10, infoBox.getWidth() - 28, 28 },
                          juce::Justification::centredLeft, 1, 0.88f);

        g.setColour (kInk);
        g.setFont (GzzioLnF::uiFont (15.5f, false));
        g.drawFittedText (juce::String::fromUTF8 (language->english ? insp.descEn : insp.descJa),
                          { infoBox.getX() + 14, infoBox.getY() + 42, infoBox.getWidth() - 28, 72 },
                          juce::Justification::topLeft, 3, 0.90f);

        // 省負荷ゲートで休止される後発DSPモジュールの明示
        const juce::String sleepSummary = (insp.era >= 600)
            ? language->T ("稼働DSP: Carbon/Vivid 全モジュール稼働（超高域保護De-Ess・M/Sリバーブポケット・ADAA倍音・0.0msマイク修復・Smart Sleep）",
                           "Active DSP: Full v6.x engine active (Air-Safe De-Ess + M/S Pocket + ADAA + 0.0ms Mic Repair + Smart Sleep)")
            : (insp.era >= 590)
                ? language->T ("省負荷スリープ対象: v6.0 Carbon調停・M/Sポケットを休止し、v5.9 0.0msマイク劣化修復＋Smart Sleepが稼働",
                               "Sleeping DSP: v6.0 Carbon engine asleep; v5.9 0.0ms Broken-Mic Repair + Smart Sleep active")
            : (insp.era >= 550)
                ? language->T ("⚡ 省負荷スリープ対象: v5.9 マイク劣化修復を休止し、v5.5〜v5.8の主要モジュールがオンデマンド稼働 (Smart Sleep有効)",
                               "⚡ Sleeping DSP: v5.9 Broken-Mic Repair asleep; v5.5-v5.8 core modules active with Smart Sleep")
            : (insp.era >= 540)
                ? language->T ("⚡ 省負荷スリープ対象: v5.5 語尾ビブラート・母音統一EQ・発音グルーヴ・ミックス接続・音ズレ遅延を完全休止 (0 CPU)",
                               "⚡ Sleeping DSP: v5.5 Tail Vibrato, Vowel Align, Onset Groove, Mix Bridge & Sync Delay asleep at 0 CPU")
            : (insp.era >= 530)
                ? language->T ("⚡ 省負荷スリープ対象: v5.4 自作SE枠 ＋ v5.5 歌唱表現4種・音ズレ補正を完全休止 (0 CPU)",
                               "⚡ Sleeping DSP: v5.4 Custom SE slots + v5.5 Vocal Expression 4-module suite asleep at 0 CPU")
            : (insp.era >= 520)
                ? language->T ("⚡ 省負荷スリープ対象: v5.3 アップワード空気感・ピッチスイートスポット・返しモニター以降を完全休止 (0 CPU)",
                               "⚡ Sleeping DSP: v5.3+ Upward Air, Pitch Sweet-Spot & Singer Cue Monitor asleep at 0 CPU")
            : (insp.era >= 510)
                ? language->T ("⚡ 省負荷スリープ対象: v5.2 部屋反響カット・ブレス整音・BGM歌抜け・BGMライダー以降を完全休止 (0 CPU)",
                               "⚡ Sleeping DSP: v5.2+ Room De-Reverb, Breath Tamer, BGM Unmask & BGM Rider asleep at 0 CPU")
            : (insp.era >= 500)
                ? language->T ("⚡ 省負荷スリープ対象: v5.1 4大名機マイクモデリング・サビ自動検知以降を完全休止 (0 CPU)",
                               "⚡ Sleeping DSP: v5.1+ 4 Studio Mic Modeler & Auto-Chorus Director asleep at 0 CPU")
            : (insp.era >= 440)
                ? language->T ("⚡ 省負荷スリープ対象: v5.0/v5.1 マイクモデリング・サビブースト・ライブSE合成を完全休止 (0 CPU)",
                               "⚡ Sleeping DSP: v5.0/v5.1 Mic Modeler, Chorus Boost & Live SE synthesis asleep at 0 CPU")
            : (insp.era >= 400)
                ? language->T ("⚡ 省負荷スリープ対象: Argon 4軸(倍音/声芯/空気/立体)・サビ演出・SEを完全休止 (0 CPU)",
                               "⚡ Sleeping DSP: Argon 4-axis engine, Chorus Boost & Live SE asleep at 0 CPU")
            : (insp.era >= 240)
                ? language->T ("⚡ 省負荷スリープ対象: Argon 4軸・ピック抑制・距離補正・自動再学習を完全休止 (0 CPU)",
                               "⚡ Sleeping DSP: Argon 4-axis, Pick Tamer, Proximity & Auto Re-learn asleep at 0 CPU")
            : (insp.era >= 180)
                ? language->T ("⚡ 省負荷スリープ対象: Argon 4軸・動的共振・ハム除去・子音・リップ/ポップを完全休止 (0 CPU)",
                               "⚡ Sleeping DSP: Argon, Resonance, Hum, Consonant, Lip/Pop & Rider asleep at 0 CPU")
            : language->T ("⚡ 省負荷スリープ対象: ピッチ補正・5人ユニゾン・声変換・エモート・Argon等すべての後発DSPを完全休止 (最軽量)",
                           "⚡ Sleeping DSP: Auto-Tune, 5-Voice Unison, Voice Changer, Emote & Argon all asleep (Ultra-Light)");

        g.setColour (kGreen);
        g.setFont (GzzioLnF::uiFont (14.6f, true));
        g.drawFittedText (sleepSummary,
                          { infoBox.getX() + 14, infoBox.getY() + 118, infoBox.getWidth() - 28, 36 },
                          juce::Justification::topLeft, 2, 0.88f);

        auditionBtnRect = { infoBox.getX() + 14,               infoBox.getBottom() - 48, (infoBox.getWidth() - 38) / 2, 38 };
        applyBtnRect    = { auditionBtnRect.getRight() + 10,   infoBox.getBottom() - 48, (infoBox.getWidth() - 38) / 2, 38 };

        drawBtn (auditionBtnRect, kCyan, true,
                 language->T ("🔊 開いたままこの世代を試す", "🔊 Try This Version Here"));
        drawBtn (applyBtnRect, kGold, true,
                 language->T ("✓ このバージョンで確定して閉じる", "✓ Recall Version & Close"));
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        if (detached || safeOwner == nullptr)
            return;
        const auto pt = e.getPosition();
        for (int i = 0; i < VocalGzzioContent::kLegacyVersionCount; ++i)
        {
            if (cardRects[(size_t) i].contains (pt))
            {
                if (inspectedId != i)
                {
                    inspectedId = i;
                    loadPreviewOnDemand (inspectedId, false);
                    repaint();
                }
                break;
            }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (detached || safeOwner == nullptr)
            return;
        const auto pt = e.getPosition();
        if (closeBtnRect.contains (pt))
        {
            if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
                box->dismiss();
            return;
        }
        if (ecoBtnRect.contains (pt))
        {
            owner.processor.setLegacyEcoGate (! owner.processor.getLegacyEcoGate());
            owner.applyLegacyVersion (owner.processor.getLegacyVersionId(), true);
            loadPreviewOnDemand (inspectedId, true);
            repaint();
            return;
        }
        if (latestBtnRect.contains (pt))
        {
            selectAndInspect (0, true);
            if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
                box->dismiss();
            return;
        }
        if (auditionBtnRect.contains (pt))
        {
            selectAndInspect (inspectedId, true);
            return;
        }
        if (applyBtnRect.contains (pt))
        {
            selectAndInspect (inspectedId, true);
            if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
                box->dismiss();
            return;
        }
        if (pageUpRect.contains (pt))
        {
            scrollOffsetPx = juce::jmax (0, scrollOffsetPx - 288);
            repaint();
            return;
        }
        if (pageDownRect.contains (pt))
        {
            scrollOffsetPx += 288;
            repaint();
            return;
        }
        if (scrollTrackRect.contains (pt))
        {
            const float norm = juce::jlimit (0.0f, 1.0f, (float) (pt.y - scrollTrackRect.getY()) / (float) juce::jmax (1, scrollTrackRect.getHeight()));
            const int totalH = VocalGzzioContent::kLegacyVersionCount * 72;
            const int maxScr = juce::jmax (0, totalH - listViewRect.getHeight());
            scrollOffsetPx = (int) std::round (norm * (float) maxScr);
            repaint();
            return;
        }
        for (int i = 0; i < VocalGzzioContent::kLegacyVersionCount; ++i)
        {
            if (cardRects[(size_t) i].contains (pt))
            {
                selectAndInspect (i, true);
                return;
            }
        }
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        if (detached || safeOwner == nullptr)
            return;
        scrollOffsetPx -= (int) std::round (wheel.deltaY * 180.0f);
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        if (detached || safeOwner == nullptr)
            return;
        const auto pt = e.getPosition();
        for (int i = 0; i < VocalGzzioContent::kLegacyVersionCount; ++i)
        {
            if (cardRects[(size_t) i].contains (pt))
            {
                selectAndInspect (i, true);
                if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
                    box->dismiss();
                return;
            }
        }
    }

private:
    juce::Image captureLiveOwnerSnapshot()
    {
        if (owner.getWidth() <= 0 || owner.getHeight() <= 0)
            return {};
        std::vector<std::pair<juce::Component*, float>> hiddenBoxes;
        for (auto* ch : owner.getChildren())
        {
            if (dynamic_cast<juce::CallOutBox*> (ch) != nullptr && ch->isVisible())
            {
                hiddenBoxes.emplace_back (ch, ch->getAlpha());
                ch->setAlpha (0.0f);
            }
        }
        juce::Image snap = owner.createComponentSnapshot (owner.getLocalBounds(), true, 0.41f);
        for (auto& kv : hiddenBoxes)
            kv.first->setAlpha (kv.second);
        return snap;
    }

    void drawSchematicEraPreview (juce::Graphics& g, juce::Rectangle<int> area,
                                  const VocalGzzioContent::LegacyVersionSpec& insp) const
    {
        const auto af = area.toFloat();
        juce::Colour bgT (0xff101620), bgB (0xff0a0e14), cardC (0xff17202c), accA (0xfff97316), accB (0xff38bdf8), inkC (0xfff3f7fc);
        if (insp.themeId == 19)      { bgT = juce::Colour (0xfff7f2e7); bgB = juce::Colour (0xffede4d3); cardC = juce::Colour (0xfffffcf5); accA = juce::Colour (0xffe07a5f); accB = juce::Colour (0xff3d5a80); inkC = juce::Colour (0xff26231e); }
        else if (insp.themeId == 20) { bgT = juce::Colour (0xff0f1c30); bgB = juce::Colour (0xff091220); cardC = juce::Colour (0xff162742); accA = juce::Colour (0xfff4c95d); accB = juce::Colour (0xff4ea8de); }
        else if (insp.themeId == 1)  { bgT = juce::Colour (0xfffaf0f4); bgB = juce::Colour (0xffe8f6f3); cardC = juce::Colour (0xffffffff); accA = juce::Colour (0xfff2849e); accB = juce::Colour (0xff64c4b8); inkC = juce::Colour (0xff3c3338); }
        else if (insp.themeId == 5 || insp.themeId == 12) { bgT = juce::Colour (0xfffdf2f7); bgB = juce::Colour (0xffeff8f6); cardC = juce::Colour (0xffffffff); accA = juce::Colour (0xffec4899); accB = juce::Colour (0xff14b8a6); inkC = juce::Colour (0xff342832); }
        else if (insp.themeId == 11) { bgT = juce::Colour (0xff1a1224); bgB = juce::Colour (0xff0f0a16); cardC = juce::Colour (0xff251a33); accA = juce::Colour (0xfff472b6); accB = juce::Colour (0xffc084fc); }
        else if (insp.themeId >= 14 && insp.themeId <= 18) { bgT = juce::Colour (0xff0c1830); bgB = juce::Colour (0xff060c1a); cardC = juce::Colour (0xff132442); accA = juce::Colour (0xfffbbf24); accB = juce::Colour (0xff38bdf8); }
        else if (insp.themeId == 9)  { bgT = juce::Colour (0xff181c22); bgB = juce::Colour (0xff101318); cardC = juce::Colour (0xff21262e); accA = juce::Colour (0xfff59e0b); accB = juce::Colour (0xff22d3ee); }
        else if (insp.themeId == 6)  { bgT = juce::Colour (0xff101426); bgB = juce::Colour (0xff090c18); cardC = juce::Colour (0xff181e36); accA = juce::Colour (0xff22d3ee); accB = juce::Colour (0xffa855f7); }

        g.setGradientFill (juce::ColourGradient (bgT, af.getX(), af.getY(), bgB, af.getX(), af.getBottom(), false));
        g.fillRoundedRectangle (af, 8.0f);

        const auto hdrR = af.reduced (10.0f, 8.0f).withHeight (26.0f);
        g.setColour (cardC.withAlpha (0.94f));
        g.fillRoundedRectangle (hdrR, 6.0f);
        g.setColour (accA);
        g.fillRoundedRectangle (hdrR.getX() + 8.0f, hdrR.getY() + 6.0f, 54.0f, 14.0f, 4.0f);
        g.setColour (inkC);
        g.setFont (GzzioLnF::uiFont (13.0f, true));
        g.drawFittedText (juce::String ("VocalGzzio ") + insp.verTag,
                          hdrR.withTrimmedLeft (70.0f).toNearestInt(), juce::Justification::centredLeft, 1);

        const auto bodyR = af.reduced (10.0f, 8.0f).withTrimmedTop (34.0f).withTrimmedBottom (28.0f);
        if (insp.pageMode == 0 && insp.ovLayout == 4)
        {
            const float thirdW = (bodyR.getWidth() - 16.0f) / 3.0f;
            for (int c = 0; c < 3; ++c)
            {
                const juce::Rectangle<float> cr (bodyR.getX() + c * (thirdW + 8.0f), bodyR.getY(), thirdW, bodyR.getHeight());
                g.setColour (cardC.withAlpha (0.94f));
                g.fillRoundedRectangle (cr, 8.0f);
                const auto ringCol = (c == 0) ? accB : (c == 1 ? accA : juce::Colour (0xff10b981));
                const float r = juce::jmin (cr.getWidth(), cr.getHeight()) * (c == 1 ? 0.31f : 0.23f);
                g.setColour (ringCol);
                g.drawEllipse (cr.getCentreX() - r, cr.getCentreY() - r, r * 2.0f, r * 2.0f, 3.2f);
            }
        }
        else if (insp.pageMode == 0)
        {
            const int cols = (insp.ovLayout == 2) ? 5 : 3;
            const float cw = (bodyR.getWidth() - (cols - 1) * 6.0f) / (float) cols;
            for (int c = 0; c < cols; ++c)
            {
                const juce::Rectangle<float> cr (bodyR.getX() + c * (cw + 6.0f), bodyR.getY(), cw, bodyR.getHeight());
                g.setColour (cardC.withAlpha (0.92f));
                g.fillRoundedRectangle (cr, 7.0f);
                g.setColour (c % 2 == 0 ? accB : accA);
                const int dials = (insp.ovLayout == 1) ? 4 : 3;
                for (int d = 0; d < dials; ++d)
                {
                    const float dx = cr.getX() + (d + 0.5f) * (cr.getWidth() / (float) dials);
                    const float dy = cr.getCentreY() + 14.0f;
                    g.drawEllipse (dx - 11.0f, dy - 11.0f, 22.0f, 22.0f, 2.2f);
                }
            }
        }
        else
        {
            const int cols = (! insp.advMode || insp.era <= 100) ? 1 : (insp.era >= 300 ? 3 : 2);
            const float cw = (bodyR.getWidth() - (cols - 1) * 8.0f) / (float) cols;
            for (int c = 0; c < cols; ++c)
            {
                const juce::Rectangle<float> cr (bodyR.getX() + c * (cw + 8.0f), bodyR.getY(), cw, bodyR.getHeight());
                g.setColour (cardC.withAlpha (0.94f));
                g.fillRoundedRectangle (cr, 7.0f);
                const int kCount = (! insp.advMode) ? 7 : 6;
                for (int k = 0; k < kCount; ++k)
                {
                    const float kx = cr.getX() + (k + 0.5f) * (cr.getWidth() / (float) kCount);
                    const float ky = cr.getY() + 42.0f;
                    g.setColour (k % 2 == 0 ? accA : accB);
                    g.drawEllipse (kx - 10.0f, ky - 10.0f, 20.0f, 20.0f, 2.2f);
                }
            }
        }

        const auto badgeR = af.reduced (14.0f, 8.0f).removeFromBottom (24.0f);
        g.setColour (juce::Colour (0xd80b1320));
        g.fillRoundedRectangle (badgeR, 6.0f);
        g.setColour (juce::Colour (0xfff5c84c));
        g.setFont (GzzioLnF::uiFont (12.8f, true));
        g.drawFittedText (juce::String (insp.verTag) + " — "
                          + juce::String::fromUTF8 (language->english ? insp.titleEn : insp.titleJa)
                          + language->T ("  [クリックで実機ライブ描画]", "  [Click to live-render]"),
                          badgeR.reduced (8.0f, 0.0f).toNearestInt(), juce::Justification::centred, 1);
        g.setColour (accA.withAlpha (0.75f));
        g.drawRoundedRectangle (af.reduced (0.8f), 8.0f, 1.5f);
    }

    void loadPreviewOnDemand (int id, bool forceRefreshLive)
    {
        if (detached || safeOwner == nullptr)
            return;
        const bool isCurrentActive = (id == owner.processor.getLegacyVersionId());
        if (! forceRefreshLive && cachedId == id && (cachedPreview.isValid() || ! isCurrentActive))
            return;

        cachedPreview = juce::Image();
        cachedId      = id;

        // 1. 現在適用中の世代なら、docs/ フォルダの有無に関係なく実機コンポーネントから最新ライブスナップショットを直接生成！
        if (isCurrentActive)
        {
            cachedPreview = captureLiveOwnerSnapshot();
            if (cachedPreview.isValid())
                return;
        }

        // 2. 未適用のホバー中カードは開発環境の docs/ アーカイブ画像があればオンデマンド読込（製品インストール環境では軽量シェマティック描画へフォールバック）
        const auto& spec = VocalGzzioContent::getLegacyVersionSpec (id);
        if (spec.previewPng == nullptr || spec.previewPng[0] == '\0')
            return;

        const juce::String relPath = juce::String ("docs/") + spec.previewPng;
        juce::File bases[4] = {
            juce::File::getCurrentWorkingDirectory(),
            juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory(),
            juce::File::getSpecialLocation (juce::File::currentApplicationFile).getParentDirectory(),
            juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory).getChildFile ("VocalGzzio")
        };
        for (auto dir : bases)
        {
            for (int depth = 0; depth < 5 && dir.isDirectory(); ++depth)
            {
                const auto cand = dir.getChildFile (relPath);
                if (cand.existsAsFile())
                {
                    cachedPreview = juce::ImageFileFormat::loadFrom (cand);
                    if (cachedPreview.isValid())
                        return;
                }
                const auto parent = dir.getParentDirectory();
                if (parent == dir)
                    break;
                dir = parent;
            }
        }
    }

    VocalGzzioContent& owner;
    juce::Component::SafePointer<VocalGzzioContent> safeOwner;
    bool detached { false };
    std::shared_ptr<tip::Language> language;
    int inspectedId    { 0 };
    int cachedId       { -1 };
    int scrollOffsetPx { 0 };
    juce::Rectangle<int> listViewRect, scrollTrackRect, pageUpRect, pageDownRect;
    juce::Image cachedPreview;
    std::array<juce::Rectangle<int>, VocalGzzioContent::kLegacyVersionCount> cardRects;
    juce::Rectangle<int> ecoBtnRect, latestBtnRect, closeBtnRect, auditionBtnRect, applyBtnRect;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LegacyVersionPopup)
};

void VocalGzzioContent::openLegacyVersionPopup (juce::Rectangle<int> anchorScreenBounds)
{
    for (auto* c : getChildren())
    {
        if (auto* box = dynamic_cast<juce::CallOutBox*> (c))
        {
            if (box->isVisible() && box->findChildWithID ("legacyVersionPopup") != nullptr)
            {
                box->toFront (true);
                return;
            }
        }
    }

    auto panel = std::make_unique<LegacyVersionPopup> (*this);
    const juce::Rectangle<int> safeAnchor = toLocalCallOutAnchor (
        anchorScreenBounds, juce::Rectangle<int> (getWidth() / 2 - 4, 48, 8, 4));
    auto& box = launchManagedCallOut (std::move (panel), safeAnchor);
    box.setArrowSize (0.0f);
    box.updatePosition (safeAnchor, { 12, 46, getWidth() - 24, getHeight() - 54 });
}

//==============================================================================
// 🎭 v5.1.0: ボイスチェンジャー＆声質変換クイックスタジオ (VoiceChangerQuickPanel)
//   - 総合画面の [ボイス変換] ボタンからワンクリックで起動し、詳細画面へ移動しなくても
//     「声の高さ (Pitch -12〜+12半音)」「声質・体格 (Formant -12〜+12半音)」「原音ブレンド (Mix 0〜100%)」
//     および「カワボ / ナチュラル女性 / イケボ / 少年 / マスコット / 魔王 / ロボ声 / 0リセット」を即座に操作可能！
//==============================================================================
class VoiceChangerQuickPanel : public juce::Component,
                               public EditorPopupLifecycleHook,
                               private juce::Timer
{
public:
    explicit VoiceChangerQuickPanel (VocalGzzioContent& ownerContent)
        : owner (ownerContent),
          safeOwner (&ownerContent),
          proc (ownerContent.processor),
          language (ownerContent.language)
    {
        setComponentID ("voiceChangerQuickPanel");
        setSize (640, 538);

        powerBtn.setClickingTogglesState (true);
        powerBtn.setColour (juce::TextButton::buttonOnColourId, Palette::salmon);
        powerAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "vc_on", powerBtn);
        powerBtn.onClick = [this]
        {
            if (detached || safeOwner == nullptr) return;
            if (powerBtn.getToggleState())
                ensureVoiceChangerReady();
            owner.updateOverviewState();
            repaint();
        };
        addAndMakeVisible (powerBtn);

        paletteBtn.setButtonText (language->T ("🎭 全12種キャラ声パレットを開く", "🎭 Open 12-Preset Palette"));
        paletteBtn.setColour (juce::TextButton::buttonColourId, Palette::blue.withAlpha (0.28f));
        paletteBtn.onClick = [this]
        {
            auto safeContent = safeOwner;
            if (auto* cb = findParentComponentOfClass<juce::CallOutBox>())
                cb->dismiss();
            juce::MessageManager::callAsync ([safeContent]
            {
                if (safeContent != nullptr)
                    safeContent->openPresetPalette (4, safeContent->vcOnButton.getBounds(), false);
            });
        };
        addAndMakeVisible (paletteBtn);

        // v5.1.2: 4段階遅延・音質モード切替ボタン ＋ 声質自動追従ボタン
        for (int i = 0; i < VocalGzzioProcessor::kPitchLatModes; ++i)
        {
            auto& b = latBtns[(size_t) i];
            b.setClickingTogglesState (true);
            b.setRadioGroupId (5110);
            b.setColour (juce::TextButton::buttonOnColourId,
                         i == 0 ? Palette::salmon : i == 1 ? Palette::green : i == 2 ? Palette::ice : Palette::yellow);
            b.setToggleState (proc.getPitchLatencyMode() == i, juce::dontSendNotification);
            b.onClick = [this, i]
            {
                if (latBtns[(size_t) i].getToggleState())
                {
                    proc.setPitchLatencyMode (i);
                    refreshButtonLabels();
                    owner.repaint();
                }
            };
            addAndMakeVisible (b);
        }

        formLinkBtn.setClickingTogglesState (true);
        formLinkBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
        formLinkBtn.setToggleState (proc.getVcFormantAutoLink(), juce::dontSendNotification);
        formLinkBtn.onClick = [this]
        {
            proc.setVcFormantAutoLink (formLinkBtn.getToggleState());
            refreshButtonLabels();
        };
        addAndMakeVisible (formLinkBtn);

        static const char* const kPresetJa[8] = {
            "🎀 カワボ・美少女 (+5.0/+3.2)",
            "🌸 ナチュラル女性 (+3.0/+2.0)",
            "👑 イケボ・低音男子 (-5.0/-2.8)",
            "🎧 少年・中性ボイス (-2.5/-1.5)",
            "🧚 マスコット・妖精 (+8.0/+4.8)",
            "😈 魔王・ダークボス (-7.5/-4.2)",
            "🤖 ロボット・メカ声 (Robo 85%)",
            "↺ 変化量 0リセット (Pitch/Form 0)"
        };
        static const char* const kPresetEn[8] = {
            "🎀 Kawaii Girl (+5.0/+3.2)",
            "🌸 Natural Female (+3.0/+2.0)",
            "👑 Deep Male Ikemen (-5.0/-2.8)",
            "🎧 Boyish / Neutral (-2.5/-1.5)",
            "🧚 Mascot / Fairy (+8.0/+4.8)",
            "😈 Dark Boss (-7.5/-4.2)",
            "🤖 Robot Vocoder (Robo 85%)",
            "↺ Reset Shift to 0.0 st"
        };

        for (int i = 0; i < 8; ++i)
        {
            auto& b = presetBtns[(size_t) i];
            b.setButtonText (language->T (kPresetJa[i], kPresetEn[i]));
            b.setColour (juce::TextButton::buttonColourId,
                         (i < 6) ? Palette::salmon.withAlpha (0.22f)
                       : (i == 6) ? Palette::ice.withAlpha (0.22f)
                                  : Palette::panel2);
            b.onClick = [this, i] { applyQuickPreset (i); };
            addAndMakeVisible (b);
        }

        auto setupSlider = [this] (juce::Slider& s, const juce::String& paramId, const juce::String& suffix,
                                   std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>& att)
        {
            s.setSliderStyle (juce::Slider::LinearHorizontal);
            s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 72, 26);
            s.setColour (juce::Slider::textBoxTextColourId, Palette::ink);
            s.setColour (juce::Slider::textBoxOutlineColourId, Palette::panelLn);
            s.setColour (juce::Slider::textBoxBackgroundColourId, Palette::track.withAlpha (0.45f));
            s.setColour (juce::Slider::trackColourId, Palette::salmon);
            s.setColour (juce::Slider::thumbColourId, Palette::yellow);
            s.setTextValueSuffix (suffix);
            addAndMakeVisible (s);
            att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, paramId, s);
            s.onValueChange = [this]
            {
                owner.updateOverviewState();
                repaint();
            };
        };

        setupSlider (pitchSlider, "vc_pitch", language->T (" 半音", " st"), pitchAttach);
        setupSlider (formSlider,  "vc_form",  language->T (" 半音", " st"), formAttach);
        setupSlider (mixSlider,   "vc_mix",   " %",                         mixAttach);

        pitchSlider.onValueChange = [this]
        {
            if (proc.getVcFormantAutoLink() && pitchSlider.isMouseButtonDown())
            {
                const float pVal = (float) pitchSlider.getValue();
                const float fVal = juce::jlimit (-12.0f, 12.0f, std::round (pVal * 0.62f * 10.0f) * 0.1f);
                if (auto* pf = proc.apvts.getParameter ("vc_form"))
                    pf->setValueNotifyingHost (proc.apvts.getParameterRange ("vc_form").convertTo0to1 (fVal));
            }
            owner.updateOverviewState();
            repaint();
        };

        // v5.1.1: 全18種ハモリ・ユニゾン クイック操作バー
        harmOnBtn.setClickingTogglesState (true);
        harmOnBtn.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
        harmOnAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "jn_on", harmOnBtn);
        harmOnBtn.onClick = [this]
        {
            if (harmOnBtn.getToggleState())
                ensureVoiceChangerReady();
            refreshButtonLabels();
            owner.updateOverviewState();
            owner.repaint();
        };
        addAndMakeVisible (harmOnBtn);

        for (int hi = 0; hi < 18; ++hi)
            harmBox.addItem (language->jn_harm_item (hi), hi + 1);
        harmAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, "jn_harm", harmBox);
        addAndMakeVisible (harmBox);

        harmSoloBtn.setClickingTogglesState (true);
        harmSoloBtn.setButtonText (language->jnsolo_label());
        harmSoloBtn.setColour (juce::TextButton::buttonOnColourId, Palette::ice);
        harmSoloAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, "jn_solo", harmSoloBtn);
        addAndMakeVisible (harmSoloBtn);

        chordFollowBtn.setClickingTogglesState (true);
        chordFollowBtn.setColour (juce::TextButton::buttonOnColourId, Palette::green);
        chordFollowBtn.setToggleState (proc.getChordFollowHarmOn(), juce::dontSendNotification);
        chordFollowBtn.setTooltip (language->T (
            "内蔵BGMやアプリ音取込（YouTube等）の伴奏和音をリアルタイム解析し、J-POP/アニソンで頻出する借用和音（III7 / IVm）やラスサビ半音転調でもハモリ音が濁らないよう和音構成音へスマート吸着します。",
            "Tracks live accompaniment chords from built-in BGM or App Audio Capture so borrowed chords (III7 / IVm) and final-chorus key modulations never clash with harmony voices."));
        chordFollowBtn.onClick = [this]
        {
            proc.setChordFollowHarmOn (chordFollowBtn.getToggleState());
            refreshButtonLabels();
        };
        addAndMakeVisible (chordFollowBtn);

        refreshButtonLabels();
        startTimerHz (10);
    }

    void resized() override
    {
        const int pad = 16;
        powerBtn  .setBounds (pad, 44, 298, 34);
        paletteBtn.setBounds (getWidth() - pad - 298, 44, 298, 34);

        // 4段階遅延モード ＋ 声質自動追従行
        {
            const int latY = 84;
            const int linkW = 150;
            const int latW = (getWidth() - pad * 2 - linkW - 6 * VocalGzzioProcessor::kPitchLatModes) / VocalGzzioProcessor::kPitchLatModes;
            for (int i = 0; i < VocalGzzioProcessor::kPitchLatModes; ++i)
                latBtns[(size_t) i].setBounds (pad + i * (latW + 6), latY, latW, 28);
            formLinkBtn.setBounds (getWidth() - pad - linkW, latY, linkW, 28);
        }

        const int gridY = 120;
        const int colW  = (getWidth() - pad * 2 - 8) / 2;
        const int rowH  = 33;
        const int gapY  = 5;
        for (int i = 0; i < 8; ++i)
        {
            const int col = i % 2;
            const int row = i / 2;
            presetBtns[(size_t) i].setBounds (pad + col * (colW + 8), gridY + row * (rowH + gapY), colW, rowH);
        }

        const int sTop = 280;
        const int sLabelW = 190;
        const int sW = getWidth() - pad * 2 - sLabelW;
        pitchSlider.setBounds (pad + sLabelW, sTop,      sW, 30);
        formSlider .setBounds (pad + sLabelW, sTop + 36, sW, 30);
        mixSlider  .setBounds (pad + sLabelW, sTop + 72, sW, 30);

        // 全18種ハモリ・ユニゾン クイック操作バー ＋ v5.5.0 伴奏コード追従スマートハモリ
        const int hTop = 426;
        harmOnBtn     .setBounds (pad, hTop, 196, 32);
        harmBox       .setBounds (pad + 202, hTop, 286, 32);
        harmSoloBtn   .setBounds (pad + 494, hTop, getWidth() - pad * 2 - 494, 32);
        chordFollowBtn.setBounds (pad, hTop + 37, getWidth() - pad * 2, 30);
    }

    void paint (juce::Graphics& g) override
    {
        g.setGradientFill (juce::ColourGradient (Palette::bgTop.brighter (0.04f), 0.0f, 0.0f,
                                                 Palette::bgBot.darker (0.10f),   0.0f, (float) getHeight(), false));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), 12.0f);
        g.setColour (Palette::salmon.withAlpha (0.85f));
        g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.8f), 12.0f, 1.8f);

        g.setColour (Palette::ink);
        g.setFont (GzzioLnF::uiFont (18.5f, true));
        g.drawFittedText (language->T ("🎭 ボイスチェンジャー・低遅延＆18種ハモリ統合スタジオ",
                                       "🎭 Voice Changer, Low-Latency & 18-Harmony Studio"),
                          { 16, 8, getWidth() - 32, 30 }, juce::Justification::centredLeft, 1);

        const int sTop = 280;
        const int sLabelW = 184;
        g.setFont (GzzioLnF::uiFont (15.5f, true));
        g.setColour (Palette::ink);
        g.drawFittedText (language->T ("🎵 声の高さ (Pitch)", "🎵 Pitch Shift"),
                          { 16, sTop, sLabelW, 30 }, juce::Justification::centredLeft, 1);
        g.drawFittedText (language->T ("🗣 声質・体格 (Formant)", "🗣 Formant Shift"),
                          { 16, sTop + 36, sLabelW, 30 }, juce::Justification::centredLeft, 1);
        g.drawFittedText (language->T ("🎚 ボイチェン混合 (Mix)", "🎚 Voice Changer Mix"),
                          { 16, sTop + 72, sLabelW, 30 }, juce::Justification::centredLeft, 1);

        g.setColour (Palette::panelLn.withAlpha (0.55f));
        g.drawHorizontalLine (400, 16.0f, (float) (getWidth() - 16));
        g.setColour (Palette::yellow);
        g.setFont (GzzioLnF::uiFont (13.5f, true));
        g.drawFittedText (language->T ("🎶 18種ハモリ＆5人ユニゾン（オク下/オク上/オクW/3度W/3声コーラス/4声ゴスペル/ペダル保持）",
                                       "🎶 18 Harmony Patterns & 5-Voice Unison (Octave / Double 3rd / 3-Voice Choir / 4-Voice Gospel / Drone)"),
                          { 16, 404, getWidth() - 32, 20 }, juce::Justification::centredLeft, 1);

        g.setColour (Palette::inkSoft);
        g.setFont (GzzioLnF::uiFont (12.5f, false));
        g.drawFittedText (language->T ("💡 雑談MC中もボイチェン維持（地声バレ防止）。声道ナチュラライザー搭載で高音・低音シフト時のケロつき・ボワつきを自動補正。",
                                       "💡 Vocal Tract Naturalizer eliminates metallic harshness and low-end rumble on extreme shifts."),
                          { 16, getHeight() - 26, getWidth() - 32, 20 }, juce::Justification::centredLeft, 1);
    }

    void detachBeforeEditorDestroyed() noexcept override
    {
        if (detached)
            return;
        detached = true;
        stopTimer();
        powerBtn.onClick       = nullptr;
        paletteBtn.onClick     = nullptr;
        formLinkBtn.onClick    = nullptr;
        harmOnBtn.onClick      = nullptr;
        harmSoloBtn.onClick    = nullptr;
        chordFollowBtn.onClick = nullptr;
        for (auto& b : latBtns)    b.onClick = nullptr;
        for (auto& b : presetBtns) b.onClick = nullptr;
        pitchSlider.onValueChange = nullptr;
        formSlider.onValueChange  = nullptr;
        mixSlider.onValueChange   = nullptr;
        powerAttach.reset();
        harmOnAttach.reset();
        harmSoloAttach.reset();
        harmAttach.reset();
        pitchAttach.reset();
        formAttach.reset();
        mixAttach.reset();
    }

private:
    void timerCallback() override
    {
        if (detached || safeOwner == nullptr || ! isShowing())
            return;
        refreshButtonLabels();
    }

    void ensureVoiceChangerReady()
    {
        auto setP = [this] (const juce::String& pid, float v)
        {
            if (auto* prm = proc.apvts.getParameter (pid))
                prm->setValueNotifyingHost (proc.apvts.getParameterRange (pid).convertTo0to1 (v));
        };
        setP ("mod_henshin", 1.0f);
        if (proc.apvts.getRawParameterValue ("session")->load() > 0.5f)
        {
            setP ("session", 0.0f);
            owner.applySessionLock();
        }
        const int sm = (int) proc.apvts.getRawParameterValue ("src_mode")->load();
        if (sm == 1 || sm == 3)
            setP ("src_mode", 0.0f);
    }

    void applyQuickPreset (int idx)
    {
        auto setP = [this] (const juce::String& pid, float v)
        {
            if (auto* prm = proc.apvts.getParameter (pid))
                prm->setValueNotifyingHost (proc.apvts.getParameterRange (pid).convertTo0to1 (v));
        };
        ensureVoiceChangerReady();

        if (idx >= 0 && idx < 6)
        {
            owner.charBox.setSelectedId (idx + 1, juce::sendNotificationSync);
        }
        else if (idx == 6)
        {
            // 🤖 ロボット・メカ声 (kCharPresets[6])
            owner.charBox.setSelectedId (7, juce::sendNotificationSync);
        }
        else
        {
            // ↺ 変化量 0リセット
            setP ("vc_pitch", 0.0f);
            setP ("vc_form",  0.0f);
            setP ("vc_mix",   100.0f);
            setP ("robo_mix", 0.0f);
            setP ("mega_amt", 0.0f);
        }
        refreshButtonLabels();
        owner.updateOverviewState();
        owner.repaint();
        repaint();
    }

    void refreshButtonLabels()
    {
        const bool vcOn = proc.apvts.getRawParameterValue ("vc_on")->load() > 0.5f;
        const float p   = proc.apvts.getRawParameterValue ("vc_pitch")->load();
        const float f   = proc.apvts.getRawParameterValue ("vc_form")->load();
        const auto fmtSigned = [] (float v) { return (v >= 0.0f ? "+" : "") + juce::String (v, 1); };
        powerBtn.setButtonText (vcOn
            ? (language->T ("🔌 ボイス変換: ON (", "🔌 Voice Changer: ON (")
               + fmtSigned (p) + " / " + fmtSigned (f) + language->T (" 半音)", " st)"))
            : language->T ("🔌 ボイス変換: OFF (クリックでON)", "🔌 Voice Changer: OFF (Click to ON)"));

        const int latMode = proc.getPitchLatencyMode();
        static const char* const kLatIconJa[4] = { "🚀 極限 ", "⚡ 超低 ", "⭐ 標準 ", "💎 高音質 " };
        static const char* const kLatIconEn[4] = { "🚀 Extreme ", "⚡ Ultra ", "⭐ Std ", "💎 HQ " };
        for (int i = 0; i < VocalGzzioProcessor::kPitchLatModes; ++i)
        {
            const double ms = proc.pitchLatencyMsFor (i, vcOn);
            latBtns[(size_t) i].setButtonText (language->T (kLatIconJa[i], kLatIconEn[i])
                                               + juce::String (ms, ms < 10.0 ? 1 : 0) + "ms");
            latBtns[(size_t) i].setToggleState (latMode == i, juce::dontSendNotification);
            latBtns[(size_t) i].setTooltip (language->T (
                i == 0 ? "ピッチ補正 約0.1ms(4サンプル＝実質ゼロ遅延)／ボイチェン 約5.3ms。骨伝導の自分の声とズレを感じない極限モード"
              : i == 1 ? "ピッチ補正 約0.1ms(実質ゼロ遅延)／ボイチェン 約10.6ms。雑談・コラボで喋りながらモニターする用途に"
              : i == 2 ? "ピッチ補正 約0.1ms(実質ゼロ遅延)／ボイチェン 約21.3ms。音質と遅延のバランスが最良の既定モード"
                       : "ピッチ補正・ボイチェンとも約42.6msの最高分解能。録音・書き出しや大きなピッチ移動に",
                i == 0 ? "Correction ~0.1ms (4 samples, virtually zero lag) / Voice changer ~5.3ms. Extreme mode"
              : i == 1 ? "Correction ~0.1ms (virtually zero lag) / Voice changer ~10.6ms. For talking while monitoring"
              : i == 2 ? "Correction ~0.1ms (virtually zero lag) / Voice changer ~21.3ms. Best balance (default)"
                       : "~42.6ms high-resolution engine for both. For recording and large pitch moves"));
        }

        const bool fLink = proc.getVcFormantAutoLink();
        formLinkBtn.setToggleState (fLink, juce::dontSendNotification);
        formLinkBtn.setButtonText (fLink
            ? language->T ("🔗 声質追従: ON", "🔗 Auto-Formant: ON")
            : language->T ("🔗 声質追従: OFF", "🔗 Auto-Formant: OFF"));

        const bool jnOn = proc.apvts.getRawParameterValue ("jn_on")->load() > 0.5f;
        harmOnBtn.setButtonText (jnOn
            ? language->T ("🎶 5人ハモリ: ON", "🎶 5-Voice Harmony: ON")
            : language->T ("🎶 5人ハモリ: OFF", "🎶 5-Voice Harmony: OFF"));

        const bool cfOn = proc.getChordFollowHarmOn();
        const juce::String liveChord = proc.getDetectedBgmChordName();
        chordFollowBtn.setToggleState (cfOn, juce::dontSendNotification);
        if (cfOn)
        {
            if (liveChord.isNotEmpty())
                chordFollowBtn.setButtonText (language->T ("🎹 伴奏コード追従スマートハモリ: ON  [現在コード: ", "🎹 Live Chord-Follow Harmony: ON  [Chord: ")
                                              + liveChord + "]");
            else
                chordFollowBtn.setButtonText (language->T ("🎹 伴奏コード追従スマートハモリ: ON (借用和音・ラスサビ転調の濁りを自動補正)",
                                                           "🎹 Live Chord-Follow Harmony: ON (Borrowed Chord & Key-Shift Safe)"));
        }
        else
        {
            chordFollowBtn.setButtonText (language->T ("🎹 伴奏コード追従スマートハモリ: OFF (固定キー・スケール度数のみ)",
                                                       "🎹 Live Chord-Follow Harmony: OFF (Fixed Scale Degrees Only)"));
        }
    }

    VocalGzzioContent& owner;
    juce::Component::SafePointer<VocalGzzioContent> safeOwner;
    VocalGzzioProcessor& proc;
    bool detached { false };
    std::shared_ptr<tip::Language> language;
    juce::TextButton powerBtn, paletteBtn, formLinkBtn, harmOnBtn, harmSoloBtn, chordFollowBtn;
    std::array<juce::TextButton, VocalGzzioProcessor::kPitchLatModes> latBtns;
    std::array<juce::TextButton, 8> presetBtns;
    juce::ComboBox harmBox;
    juce::Slider pitchSlider, formSlider, mixSlider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> powerAttach, harmOnAttach, harmSoloAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> harmAttach;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> pitchAttach, formAttach, mixAttach;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (VoiceChangerQuickPanel)
};

void VocalGzzioContent::openVoiceChangerPopup (juce::Rectangle<int> anchorScreenBounds)
{
    for (auto* c : getChildren())
    {
        if (auto* box = dynamic_cast<juce::CallOutBox*> (c))
        {
            if (box->findChildWithID ("voiceChangerQuickPanel") != nullptr)
            {
                box->toFront (true);
                return;
            }
        }
    }

    auto panel = std::make_unique<VoiceChangerQuickPanel> (*this);
    const juce::Rectangle<int> safeAnchor = toLocalCallOutAnchor (anchorScreenBounds, vcOnButton.getBounds());
    launchManagedCallOut (std::move (panel), safeAnchor);
}

//==============================================================================
// 📌 v5.5.0: 配信ミニバー（Streaming Mini-Bar: 520×115 px コンパクト常駐バー）
//   - OBS・YouTube歌詞・コメント欄・ゲーム画面の隅に邪魔にならず常駐できる省スペース＆超低GPU負荷モード
//   - リアルタイム入出力メーター / 🎤歌枠⇄💬雑談MC / 😷咳ミュート / ★サビ盛 / 👏SEポン出し / 伴奏キー± / ⏪30秒保存 / 📌最前面固定 / ↗通常画面
//==============================================================================
class StreamingMiniBarComponent : public juce::Component,
                                  private juce::Timer
{
public:
    StreamingMiniBarComponent (VocalGzzioEditor& ed, VocalGzzioProcessor& p, std::shared_ptr<tip::Language> lang)
        : editor (ed), processor (p), language (std::move (lang))
    {
        setComponentID ("streamingMiniBar");
        barLnf.setFontScale (1.42f);
        barLnf.refreshPaletteColours();
        setLookAndFeel (&barLnf);

        talkBtn.setClickingTogglesState (true);
        talkBtn.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
        talkBtn.onClick = [this]
        {
            processor.setLiveTalkMode (talkBtn.getToggleState());
            refreshLabels();
        };
        addAndMakeVisible (talkBtn);

        coughBtn.setClickingTogglesState (true);
        coughBtn.setColour (juce::TextButton::buttonOnColourId, Palette::salmon);
        coughBtn.onClick = [this]
        {
            processor.setCoughMute (coughBtn.getToggleState());
            refreshLabels();
        };
        addAndMakeVisible (coughBtn);

        chorusBtn.setClickingTogglesState (true);
        chorusBtn.setColour (juce::TextButton::buttonOnColourId, Palette::salmon);
        chorusBtn.onClick = [this]
        {
            processor.setChorusBoostMode (chorusBtn.getToggleState());
            refreshLabels();
        };
        addAndMakeVisible (chorusBtn);

        seBtn.setColour (juce::TextButton::buttonOnColourId, Palette::yellow);
        seBtn.onClick = [this]
        {
            if (juce::ModifierKeys::currentModifiers.isPopupMenu() || juce::ModifierKeys::currentModifiers.isShiftDown())
            {
                openSePopupMenu();
            }
            else
            {
                if (processor.getActiveLiveSe() >= 0)
                    processor.stopLiveSe();
                else
                    processor.triggerLiveSe (0);
                refreshLabels();
            }
        };
        addAndMakeVisible (seBtn);

        keyDownBtn.setButtonText (language->T ("♭-1", "♭-1"));
        keyDownBtn.onClick = [this]
        {
            processor.setBgmPitchSemi (processor.getBgmPitchSemi() - 1);
            refreshLabels();
        };
        addAndMakeVisible (keyDownBtn);

        keyZeroBtn.onClick = [this]
        {
            processor.setBgmPitchSemi (0);
            refreshLabels();
        };
        addAndMakeVisible (keyZeroBtn);

        keyUpBtn.setButtonText (language->T ("♯+1", "♯+1"));
        keyUpBtn.onClick = [this]
        {
            processor.setBgmPitchSemi (processor.getBgmPitchSemi() + 1);
            refreshLabels();
        };
        addAndMakeVisible (keyUpBtn);

        retroBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
        retroBtn.onClick = [this]
        {
            processor.saveRetroWavRecording();
            savedFlashTicks = 22;
            refreshLabels();
        };
        addAndMakeVisible (retroBtn);

        pinBtn.setClickingTogglesState (true);
        pinBtn.setColour (juce::TextButton::buttonOnColourId, Palette::ice);
        pinBtn.onClick = [this]
        {
            pinned = pinBtn.getToggleState();
            if (auto* top = getTopLevelComponent())
                top->setAlwaysOnTop (pinned);
            refreshLabels();
        };
        addAndMakeVisible (pinBtn);

        fullUiBtn.setColour (juce::TextButton::buttonColourId, Palette::panel2.brighter (0.04f));
        fullUiBtn.onClick = [this]
        {
            juce::Component::SafePointer<VocalGzzioEditor> safeEd (&editor);
            juce::MessageManager::callAsync ([safeEd]
            {
                if (safeEd != nullptr)
                    safeEd->setMiniBarMode (false);
            });
        };
        addAndMakeVisible (fullUiBtn);

        refreshLabels();
        // v8.3.0: 45Hz 滑らかチューナー針描画
    startTimerHz (45);
    }

    ~StreamingMiniBarComponent() override
    {
        setLookAndFeel (nullptr);
    }

    void resetPinState()
    {
        if (pinned)
        {
            pinned = false;
            pinBtn.setToggleState (false, juce::dontSendNotification);
            if (auto* top = getTopLevelComponent())
                top->setAlwaysOnTop (false);
        }
    }

    void refreshLabels()
    {
        barLnf.refreshPaletteColours();

        const bool isTalk = processor.getLiveTalkMode();
        talkBtn.setToggleState (isTalk, juce::dontSendNotification);
        talkBtn.setButtonText (isTalk ? language->T ("雑談MC中", "Talk MC")
                                      : language->T ("歌枠モード", "Singing"));
        talkBtn.setTooltip (language->T ("歌枠モードと雑談MCモード（残響・エコー・ハモリ一時オフ）を瞬時に切り替えます (Ctrl+Shift+T)。",
                                         "Instantly toggle Singing Mode and Talk MC Mode (Ctrl+Shift+T)."));

        const bool isMuted = processor.getCoughMute();
        coughBtn.setToggleState (isMuted, juce::dontSendNotification);
        coughBtn.setButtonText (isMuted ? language->T ("ミュート中", "MUTED")
                                        : language->T ("咳ミュート", "Cough Mute"));
        coughBtn.setTooltip (language->T ("マイク入力を8ms滑らかに無音遮断します (Ctrl+Shift+M トグル / F9 押している間だけミュート)。",
                                          "Smooth 8ms microphone mute (Ctrl+Shift+M toggle / Hold F9 push-to-mute)."));

        const bool isChorus = processor.getChorusBoostMode();
        chorusBtn.setToggleState (isChorus, juce::dontSendNotification);
        chorusBtn.setButtonText (isChorus ? language->T ("サビ演出:ON", "Chorus:ON")
                                          : language->T ("サビ演出", "Chorus"));
        chorusBtn.setTooltip (language->T ("サビ盛り演出（Chorus Boost）を切り替えます (Ctrl+Shift+S)。",
                                           "Toggle Chorus Boost (Ctrl+Shift+S)."));

        const int activeSe = processor.getActiveLiveSe();
        seBtn.setToggleState (activeSe >= 0, juce::dontSendNotification);
        seBtn.setButtonText (activeSe >= 0 ? language->T ("■ SE", "■ SE")
                                           : language->T ("▶ SE", "▶ SE"));
        seBtn.setTooltip (language->T ("クリックで拍手歓声SEを再生／停止、Shift+クリックまたは右クリックで全効果音メニューを開きます。",
                                       "Click to trigger/stop Applause SE; Shift+Click or right-click to open all SE pads."));

        const int semi = processor.getBgmPitchSemi();
        keyDownBtn.setTooltip (language->T ("内蔵BGMのキーを1半音下げます。", "Lower built-in BGM key by 1 semitone."));
        keyUpBtn  .setTooltip (language->T ("内蔵BGMのキーを1半音上げます。", "Raise built-in BGM key by 1 semitone."));
        keyZeroBtn.setButtonText (language->T ("伴奏 ", "BGM ")
                                  + (semi > 0 ? "+" : (semi == 0 ? "±" : ""))
                                  + juce::String (semi));
        keyZeroBtn.setTooltip (language->T ("クリックで内蔵BGMのキーを原曲(±0)に戻します。", "Click to reset BGM key to original (0)."));

        retroBtn.setButtonText (savedFlashTicks > 0
                                    ? language->T ("✓ 保存完了", "✓ Saved")
                                    : language->T ("30秒保存", "Save 30s"));
        retroBtn.setTooltip (language->T ("直前30秒をさかのぼってWAV保存します (Ctrl+Shift+R)。",
                                          "Save the last 30 seconds retroactively to WAV (Ctrl+Shift+R)."));

        pinBtn.setToggleState (pinned, juce::dontSendNotification);
        pinBtn.setButtonText (pinned ? language->T ("最前面:ON", "Pinned")
                                     : language->T ("最前面固定", "Pin Top"));
        pinBtn.setTooltip (language->T ("ミニバーをOBSやブラウザの最前面に固定します。",
                                        "Pin Mini-Bar always on top of OBS and browser windows."));

        fullUiBtn.setButtonText (language->T ("通常画面", "Full UI"));
        fullUiBtn.setTooltip (language->T ("元の通常サイズ画面（総合画面／詳細画面）へ戻ります。",
                                           "Return to the full-size VocalGzzio window."));
        repaint();
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced (8, 6);
        auto topRow = b.removeFromTop ((b.getHeight() - 6) / 2);
        b.removeFromTop (6);
        auto botRow = b;

        meterBoxRect = topRow.removeFromLeft (158);
        topRow.removeFromLeft (6);

        const int topGap = 5;
        const int topAvail = topRow.getWidth() - topGap * 3;
        const int wTalk   = topAvail * 29 / 100;
        const int wCough  = topAvail * 30 / 100;
        const int wChorus = topAvail * 25 / 100;
        talkBtn  .setBounds (topRow.removeFromLeft (wTalk));   topRow.removeFromLeft (topGap);
        coughBtn .setBounds (topRow.removeFromLeft (wCough));  topRow.removeFromLeft (topGap);
        chorusBtn.setBounds (topRow.removeFromLeft (wChorus)); topRow.removeFromLeft (topGap);
        seBtn    .setBounds (topRow);

        const int botGap = 4;
        keyDownBtn.setBounds (botRow.removeFromLeft (44)); botRow.removeFromLeft (3);
        keyZeroBtn.setBounds (botRow.removeFromLeft (78)); botRow.removeFromLeft (3);
        keyUpBtn  .setBounds (botRow.removeFromLeft (44)); botRow.removeFromLeft (6);

        const int remW = botRow.getWidth() - botGap * 2;
        const int wRetro = remW * 31 / 100;
        const int wPin   = remW * 32 / 100;
        retroBtn .setBounds (botRow.removeFromLeft (wRetro)); botRow.removeFromLeft (botGap);
        pinBtn   .setBounds (botRow.removeFromLeft (wPin));   botRow.removeFromLeft (botGap);
        fullUiBtn.setBounds (botRow);
    }

    void paint (juce::Graphics& g) override
    {
        const auto bf = getLocalBounds().toFloat();
        g.setGradientFill (juce::ColourGradient (Palette::bgTop.brighter (0.04f), 0.0f, 0.0f,
                                                 Palette::bgBot.darker (0.12f),   0.0f, bf.getHeight(), false));
        g.fillAll();
        g.setColour (Palette::ice.withAlpha (0.55f));
        g.drawRoundedRectangle (bf.reduced (1.0f), 6.0f, 1.4f);

        // 左上のリアルタイム IN / OUT レベルメーター＆ステータスカード
        const auto mf = meterBoxRect.toFloat();
        g.setColour (Palette::panel2.withAlpha (0.92f));
        g.fillRoundedRectangle (mf, 7.0f);
        g.setColour (processor.getCoughMute() ? Palette::salmon : Palette::panelLn);
        g.drawRoundedRectangle (mf.reduced (0.5f), 7.0f, 1.2f);

        auto inner = meterBoxRect.reduced (7, 4);
        auto hdr = inner.removeFromTop (14);
        g.setColour (Palette::ink);
        g.setFont (GzzioLnF::uiFont (12.5f, true));
        g.drawText ("VocalGzzio " JucePlugin_VersionString, hdr.withWidth (106), juce::Justification::centredLeft, false);

        const int syncMs = processor.getSyncOffsetMs();
        if (syncMs != 0)
        {
            g.setColour (Palette::yellow);
            g.setFont (GzzioLnF::uiFont (11.5f, true));
            g.drawText ((syncMs > 0 ? "+" : "") + juce::String (syncMs) + "ms",
                        hdr.withLeft (hdr.getRight() - 54), juce::Justification::centredRight, false);
        }
        else if (processor.isStandalone() && processor.getGlobalHotkeysOn())
        {
            g.setColour (Palette::ice);
            g.setFont (GzzioLnF::uiFont (11.5f, true));
            g.drawText ("HK:ON", hdr.withLeft (hdr.getRight() - 48), juce::Justification::centredRight, false);
        }

        inner.removeFromTop (2);
        auto drawMeterBar = [&] (juce::Rectangle<int> row, const char* tag, float linGain, juce::Colour col)
        {
            g.setColour (Palette::inkSoft);
            g.setFont (GzzioLnF::uiFont (11.0f, true));
            g.drawText (tag, row.removeFromLeft (26), juce::Justification::centredLeft, false);
            const auto tr = row.reduced (0, 2).toFloat();
            g.setColour (Palette::track);
            g.fillRoundedRectangle (tr, 3.0f);
            const float db = juce::Decibels::gainToDecibels (linGain, -60.0f);
            const float norm = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
            if (norm > 0.01f)
            {
                g.setColour (db > -1.5f ? Palette::salmon : (db > -9.0f ? Palette::yellow : col));
                g.fillRoundedRectangle (tr.withWidth (tr.getWidth() * norm), 3.0f);
            }
        };

        const int rowH = juce::jmax (8, inner.getHeight() / 2);
        drawMeterBar (inner.removeFromTop (rowH), "IN",  processor.getInputLevel(),  Palette::ice);
        drawMeterBar (inner,                      "OUT", processor.getOutputLevel(), Palette::green);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && seBtn.getBounds().contains (e.getPosition()))
            openSePopupMenu();
    }

private:
    void openSePopupMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader (language->T ("ライブ効果音サンプラー", "Live Sound Effects"));
        static const char* const kSeJa[4] = { "拍手歓声", "キラキラ", "ドラム", "チャイム" };
        static const char* const kSeEn[4] = { "Applause", "Sparkle",  "Drumroll", "Chime" };
        for (int i = 0; i < 4; ++i)
            m.addItem (10 + i, language->T (kSeJa[i], kSeEn[i]), true, processor.getActiveLiveSe() == i);
        m.addSeparator();
        for (int i = 0; i < 4; ++i)
        {
            if (processor.hasCustomSeLoaded (i))
                m.addItem (20 + i, "[" + juce::String (i + 1) + "] " + processor.getCustomSeTitle (i), true, processor.getActiveLiveSe() == 4 + i);
        }
        m.addItem (99, language->T ("■ 効果音を停止", "■ Stop SE"), processor.getActiveLiveSe() >= 0);

        juce::Component::SafePointer<StreamingMiniBarComponent> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&seBtn),
                         [safe] (int res)
                         {
                             if (safe == nullptr || res <= 0) return;
                             if (res >= 10 && res < 14) safe->processor.triggerLiveSe (res - 10);
                             else if (res >= 20 && res < 24) safe->processor.triggerLiveSe (4 + (res - 20));
                             else if (res == 99) safe->processor.stopLiveSe();
                             safe->refreshLabels();
                         });
    }

    void timerCallback() override
    {
        if (! isShowing())
            return;
        if (savedFlashTicks > 0)
            --savedFlashTicks;
        refreshLabels();
    }

    VocalGzzioEditor& editor;
    VocalGzzioProcessor& processor;
    std::shared_ptr<tip::Language> language;
    GzzioLnF barLnf;
    bool pinned { false };
    int savedFlashTicks { 0 };
    juce::Rectangle<int> meterBoxRect;
    juce::TextButton talkBtn, coughBtn, chorusBtn, seBtn;
    juce::TextButton keyDownBtn, keyZeroBtn, keyUpBtn, retroBtn, pinBtn, fullUiBtn;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StreamingMiniBarComponent)
};

//==============================================================================
VocalGzzioEditor::VocalGzzioEditor (VocalGzzioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), content (p)
{
    setLookAndFeel (&lnf);
    lnf.setKawaiiTypeface (juce::Typeface::createSystemTypefaceFor (
        BinaryData::kawaii_font_ttf, BinaryData::kawaii_font_ttfSize));
    addAndMakeVisible (content);
    content.setSize (baseW, baseH);

    // per-user UI prefs (font/zoom) in AppData: shared by every instance
    {
        juce::PropertiesFile::Options o;
        o.applicationName = "VocalGzzio";
        o.filenameSuffix  = ".settings";
        o.folderName      = "VocalGzzio";
        if (gz::isTestDataIsolated())
        {
            o.folderName = gz::dataDirectory().getFullPathName();
            o.osxLibrarySubFolder = "Application Support";
        }
        o.storageFormat   = juce::PropertiesFile::storeAsXML;
        o.millisecondsBeforeSaving = 2500;
        appProps.setStorageParameters (o);
    }
    auto* prefs = appProps.getUserSettings();
    const auto getTestEnv = [] (const char* name) -> juce::String
    {
        return juce::SystemStats::getEnvironmentVariable (name, {});
    };
    const bool hasTestEnvOverride = getTestEnv ("GZ_THEME").isNotEmpty()
                                 || getTestEnv ("GZ_TAB").isNotEmpty()
                                 || getTestEnv ("GZ_ADV").isNotEmpty()
                                 || getTestEnv ("GZ_ARCH").isNotEmpty()
                                 || getTestEnv ("GZ_LITE").isNotEmpty()
                                 || getTestEnv ("GZ_LANG").isNotEmpty()
                                 || getTestEnv ("GZ_HOVER_MOD").isNotEmpty()
                                 || getTestEnv ("GZ_SEASON").isNotEmpty()
                                 || getTestEnv ("GZ_LEGACY_VER").isNotEmpty()
                                 || getTestEnv ("GZ_MINIBAR").isNotEmpty();

    // v5.9.0: 過去のスナップショット実行等で英語(Brand: ui_theme=3)や縮小ズームが残っていた実環境を
    //         「ふつう（日本語・標準総合画面・100%/自動フィット）」へ1回限りクリーン移行する
    if (prefs != nullptr && ! gz::isTestDataIsolated() && ! hasTestEnvOverride
        && ! prefs->getBoolValue ("ui_default_futsuu_v590", false))
    {
        prefs->setValue ("ui_default_futsuu_v590", true);
        prefs->setValue ("ui_theme", 0);        // 0 = ふつう（日本語）
        prefs->setValue ("ui_overview", true);  // 標準総合画面
        prefs->setValue ("ui_lite", false);
        prefs->setValue ("ui_arch", 0);
        prefs->setValue ("ui_legacy_ver", 0);
        prefs->setValue ("ui_legacy_era", 600);
        prefs->removeValue ("ui_zoom");
        prefs->saveIfNeeded();
    }

    // corner-drag resize (keeps 1280x790 aspect, 70..140 percent)
    setResizable (true, true);
    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio ((double) baseW / (double) baseH);
        c->setSizeLimits (juce::roundToInt (baseW * 0.70f), juce::roundToInt (baseH * 0.70f),
                          juce::roundToInt (baseW * 1.40f), juce::roundToInt (baseH * 1.40f));
    }

    // restore saved prefs (defaults: font 100 percent of the rebased size, zoom 100)
    const float f0 = prefs != nullptr ? (float) prefs->getDoubleValue ("ui_font", 1.0) : 1.0f;
    float z0 = prefs != nullptr ? (float) prefs->getDoubleValue ("ui_zoom", 1.0) : 1.0f;
   #if ! VOCALGZZIO_TESTING
    // ★ タブレットPC・2-in-1ノートPC (Surface Pro 200% DPI = 1440×960 / FHD 125% = 1536×864 等) で
    //   初回起動時に画面外へはみ出すのを防ぐため、プライマリ画面の作業領域(userArea)に収まる倍率へ自動フィット
    if (prefs == nullptr || ! prefs->containsKey ("ui_zoom"))
    {
        if (const auto* disp = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        {
            const auto ua = disp->userArea;
            if (ua.getWidth() > 400 && ua.getHeight() > 300)
            {
                const float fitW = (float) (ua.getWidth()  - 28) / (float) baseW;
                const float fitH = (float) (ua.getHeight() - 48) / (float) baseH;
                const float fitZ = juce::jmin (1.0f, juce::jmin (fitW, fitH));
                if (fitZ < z0)
                    z0 = juce::jlimit (0.70f, 1.00f, std::floor (fitZ * 20.0f) / 20.0f);
            }
        }
    }
   #endif
    content.setUiPrefDisplays (juce::jlimit (0.80f, 1.50f, f0), juce::jlimit (0.70f, 1.40f, z0));
    lnf.setFontScale (juce::jlimit (0.80f, 1.50f, f0) * kFontRebase);
    content.setFontScale (juce::jlimit (0.80f, 1.50f, f0) * kFontRebase);
    applyScale (juce::jlimit (0.70f, 1.40f, z0));

    {
        if (p.isStandalone())
            p.ensureStandaloneAutosaveRestored();

        const bool revised = prefs == nullptr || prefs->getIntValue ("ui_layout_revision", 0) < 2;
        const bool adv  = revised || prefs->getBoolValue ("ui_advanced", true);
        const int  tab  = prefs != nullptr ? prefs->getIntValue ("ui_tab", 0) : 0;
        const bool rail = prefs != nullptr && prefs->getBoolValue ("ui_rail", false);
        int theme = prefs != nullptr ? prefs->getIntValue ("ui_theme", 0) : 0;
        if (const auto tm = getTestEnv ("GZ_THEME"); tm.isNotEmpty())   // test hook: force a theme
            theme = tm.getIntValue();

        int tabQ = tab, advQ = adv;
        if (const auto tb = getTestEnv ("GZ_TAB"); tb.isNotEmpty())     // test hook: force right-column tab
            tabQ = tb.getIntValue();
        if (const auto av = getTestEnv ("GZ_ADV"); av.isNotEmpty())     // test hook: force advanced mode
            advQ = av.getIntValue();
        content.restoreUiState (advQ, tabQ, rail, theme);
        if (prefs != nullptr && prefs->containsKey ("ui_lang"))
            content.setGlobalLanguage (prefs->getIntValue ("ui_lang", 0), prefs->getIntValue ("ui_lang", 0) != 0);
        if (const auto lg = getTestEnv ("GZ_LANG"); lg.isNotEmpty())
            content.setGlobalLanguage (lg.getIntValue(), true);
        if (getTestEnv ("GZ_THEME").isEmpty() && prefs != nullptr && prefs->containsKey ("ui_arch"))
            content.setOverviewLayoutMode (prefs->getIntValue ("ui_arch", 0), true);
        if (const auto ar = getTestEnv ("GZ_ARCH"); ar.isNotEmpty())
            content.setOverviewLayoutMode (ar.getIntValue(), true);
        if (p.getDawLiveEcoMode() || (prefs != nullptr && prefs->getBoolValue ("ui_lite", false)))
            content.setLiteMode (true);
        if (const auto lt = getTestEnv ("GZ_LITE"); lt.isNotEmpty())
            content.setLiteMode (lt.getIntValue() != 0);
        // v5.8.0: 既存ユーザー環境でもアップデート直後に新プロスタジオUI（装飾OFF）が有効になるよう1回限り移行
        if (prefs != nullptr && ! hasTestEnvOverride && ! prefs->getBoolValue ("ui_clean_studio_v580", false))
        {
            prefs->setValue ("ui_clean_studio_v580", true);
            prefs->setValue ("ui_decor_art_v580", 0);
            prefs->saveIfNeeded();
        }
        if (prefs != nullptr && prefs->containsKey ("ui_decor_art_v580"))
            content.setKnobInnerArtOn (prefs->getBoolValue ("ui_decor_art_v580", false));
        else if (p.hasUiStateProperty ("ui_decor_art_v580"))
            content.setKnobInnerArtOn ((bool) p.getUiStateProperty ("ui_decor_art_v580", false));
        else
            content.setKnobInnerArtOn (false);
        if (prefs != nullptr && prefs->containsKey ("ui_update_check"))
            content.setAutoUpdateCheckOn (prefs->getBoolValue ("ui_update_check", true));
        else if (p.hasUiStateProperty ("ui_update_check"))
            content.setAutoUpdateCheckOn ((bool) p.getUiStateProperty ("ui_update_check", true));
        content.setFocusedEditing (! revised && prefs->getBoolValue ("ui_focus", false));
        content.setOverview (revised || prefs->getBoolValue ("ui_overview", true));
        if (prefs != nullptr && revised && ! hasTestEnvOverride)
        {
            prefs->setValue ("ui_layout_revision", 2);
            prefs->setValue ("ui_focus", false);
            prefs->setValue ("ui_advanced", true);
            prefs->setValue ("ui_overview", true);
        }
        // v6.1.1: 実環境ユーザー（テスト隔離外）の初回・アップデート直後に新「VIVID TACTILE STUDIO × 5大リファレンスMIX」メイン画面を既定表示し、
        //         v6.0 -> v6.1.0 移行時に残っていた旧 ui_legacy_era=600 (v6.0.0誤吸着) も1回限りクリーンリセットする
        if (! gz::isTestDataIsolated() && ! hasTestEnvOverride)
        {
            if (prefs == nullptr || ! prefs->getBoolValue ("ui_vivid_hero_v630", false))
            {
                if (prefs != nullptr)
                {
                    prefs->setValue ("ui_vivid_hero_v630", true);
                    prefs->setValue ("ui_vivid_hero_v620", true);
                    prefs->setValue ("ui_vivid_hero_v611", true);
                    prefs->setValue ("ui_vivid_hero_v610", true);
                    prefs->setValue ("ui_vivid_hero_v600", true);
                    prefs->setValue ("ui_theme", 0);
                    prefs->setValue ("ui_arch", 4);
                    prefs->setValue ("ui_overview", true);
                    prefs->setValue ("ui_legacy_ver", 0);
                    prefs->setValue ("ui_legacy_era", 810);
                    prefs->saveIfNeeded();
                }
                p.setLegacyVersionState (0, 810);
                content.setThemeMode (0);
                content.setOverview (true);
                content.setOverviewLayoutMode (4, true);
            }
        }
        if (const auto ss = getTestEnv ("GZ_SEASON"); ss.isNotEmpty())  // test hook: force a season (0-3)
            content.forceSeason (ss.getIntValue());
        int prefLegacyVer = (prefs != nullptr && prefs->containsKey ("ui_legacy_ver"))
                          ? prefs->getIntValue ("ui_legacy_ver", -1) : -1;
        if (prefLegacyVer > 0 && prefs != nullptr && prefs->containsKey ("ui_legacy_era"))
        {
            const int savedEra = prefs->getIntValue ("ui_legacy_era", 640);
            for (int lid = 0; lid < VocalGzzioContent::kLegacyVersionCount; ++lid)
            {
                if (VocalGzzioContent::getLegacyVersionSpec (lid).era == savedEra)
                {
                    prefLegacyVer = lid;
                    break;
                }
            }
        }
        else if (prefLegacyVer >= 1 && prefLegacyVer <= 13 && (prefs == nullptr || ! prefs->containsKey ("ui_legacy_era")))
        {
            prefLegacyVer += 7;
        }
        else if (prefLegacyVer <= 0 && p.getLegacyVersionId() == 0)
        {
            p.setLegacyVersionState (0, 810);
            if (prefs != nullptr && ! hasTestEnvOverride && prefs->getIntValue ("ui_legacy_era", 810) != 810)
            {
                prefs->setValue ("ui_legacy_era", 810);
                prefs->saveIfNeeded();
            }
        }
        if (prefs != nullptr && prefs->containsKey ("ui_legacy_eco"))
            p.setLegacyEcoGate (prefs->getIntValue ("ui_legacy_eco", 1) != 0);

        // v7.0.0: VST3プロジェクトXMLで過去バージョン(p.getLegacyVersionId() > 0)が保存されていた場合は、
        // グローバルprefsの ui_legacy_ver=0 に上書きさせず、そのトラック固有の過去バージョンUIを最優先で復元する！
        if (const auto lv = getTestEnv ("GZ_LEGACY_VER"); lv.isNotEmpty())
            content.applyLegacyVersion (lv.getIntValue(), true);
        else if (p.getLegacyVersionId() > 0)
            content.applyLegacyVersion (p.getLegacyVersionId(), true);
        else if (prefLegacyVer > 0)
            content.applyLegacyVersion (prefLegacyVer, true);

        if (const auto hm = getTestEnv ("GZ_HOVER_MOD"); hm.isNotEmpty())
            content.setHoveredRailModuleForTest (hm.getIntValue());
    }

    // ---- v1.4.0 / v5.9.0: 初期復元完了後にのみUI状態保存コールバックを接続（GZ_THEME=3等のテスト環境変数がユーザー設定を上書きするのを完全防止） ----
    content.onScaleChange = [this, prefs, hasTestEnvOverride] (float s)
    {
        applyScale (s);
        if (prefs != nullptr && ! hasTestEnvOverride) prefs->setValue ("ui_zoom", (double) s);
    };
    content.onFontChange = [this, prefs, hasTestEnvOverride] (float f)
    {
        lnf.setFontScale (f * kFontRebase);
        content.setFontScale (f * kFontRebase);
        if (prefs != nullptr && ! hasTestEnvOverride) prefs->setValue ("ui_font", (double) f);
    };
    content.onUiStateChange = [prefs, hasTestEnvOverride] (const juce::String& key, int val)
    {
        if (prefs != nullptr && ! hasTestEnvOverride)
        {
            prefs->setValue (key, val);
            if (key.startsWith ("ui_legacy") || key == "ui_theme" || key == "ui_overview" || key == "ui_lang" || key == "ui_lite"
                || key == "ui_advanced" || key == "ui_arch" || key == "ui_decor_art_v580" || key == "ui_update_check")
                prefs->saveIfNeeded();
        }
    };
    content.getTuner().onRailChange = [prefs, hasTestEnvOverride] (bool r)
    {
        if (prefs != nullptr && ! hasTestEnvOverride) prefs->setValue ("ui_rail", r ? 1 : 0);
    };

    // 起動時1回だけのプロセス分離型アップデート確認（設定復元後に実行・Cubase終了ハング0ms）
    content.triggerUpdateCheck (false);

    if (p.isStandalone())
    {
        syncStandaloneAudioForCluster (p, false);
       #if JucePlugin_Build_Standalone
        const bool needDeferredAudioInit = (juce::StandalonePluginHolder::getInstance() != nullptr
            && juce::StandalonePluginHolder::getInstance()->deviceManager.getCurrentAudioDevice() == nullptr);
       #else
        const bool needDeferredAudioInit = false;
       #endif
        if (needDeferredAudioInit)
        {
            juce::Component::SafePointer<VocalGzzioEditor> safeEd (this);
            juce::MessageManager::callAsync ([safeEd]()
            {
                if (safeEd != nullptr)
                    syncStandaloneAudioForCluster (safeEd->processor, false);
            });
        }
        startTimerHz (25); // v5.5.0: Windows Standalone 裏画面・全角かな無敵グローバルホットキー監視 (25Hz)
    }

    if (const auto mb = juce::SystemStats::getEnvironmentVariable ("GZ_MINIBAR", {}); mb.isNotEmpty())
        if (mb.getIntValue() != 0)
            setMiniBarMode (true);
}

VocalGzzioEditor::~VocalGzzioEditor()
{
    stopTimer();
    content.onScaleChange   = nullptr;
    content.onFontChange    = nullptr;
    content.onUiStateChange = nullptr;
    content.getTuner().onRailChange = nullptr;
    content.closeAllManagedCallOuts();
    if (auto* mb = dynamic_cast<StreamingMiniBarComponent*> (miniBar.get()))
        mb->resetPinState();
    miniBar.reset();
    appProps.saveIfNeeded();
    setLookAndFeel (nullptr);
}

void VocalGzzioEditor::setMiniBarMode (bool enable)
{
    if (miniBarMode == enable)
        return;

    if (enable)
    {
        savedNormalScale = juce::jlimit (0.70f, 1.40f, uiScale);
        miniBarMode = true;

        content.closeAllManagedCallOuts();

        content.setVisible (false);
        if (miniBar == nullptr)
        {
            miniBar = std::make_unique<StreamingMiniBarComponent> (*this, processor, content.getLanguage());
            addChildComponent (*miniBar);
        }
        if (auto* mb = dynamic_cast<StreamingMiniBarComponent*> (miniBar.get()))
            mb->refreshLabels();
        miniBar->setVisible (true);

        if (auto* c = getConstrainer())
        {
            c->setFixedAspectRatio (0.0);
            c->setSizeLimits (460, 96, 960, 180);
        }
        setSize (miniW, miniH);
        resized();
    }
    else
    {
        miniBarMode = false;
        if (auto* mb = dynamic_cast<StreamingMiniBarComponent*> (miniBar.get()))
            mb->resetPinState();
        if (miniBar != nullptr)
            miniBar->setVisible (false);

        content.setVisible (true);
        if (auto* c = getConstrainer())
        {
            c->setFixedAspectRatio ((double) baseW / (double) baseH);
            c->setSizeLimits (juce::roundToInt (baseW * 0.70f), juce::roundToInt (baseH * 0.70f),
                              juce::roundToInt (baseW * 1.40f), juce::roundToInt (baseH * 1.40f));
        }
        applyScale (savedNormalScale);
        resized();
        content.repaint();
    }
}

void VocalGzzioEditor::timerCallback()
{
   #if JUCE_WINDOWS
    if (! processor.isStandalone() || ! processor.getGlobalHotkeysOn())
    {
        prevHkM = prevHkT = prevHkS = prevHkR = prevHkV = prevHkF9 = false;
        return;
    }

    const bool ctrl  = (GetAsyncKeyState (0x11) & 0x8000) != 0; // VK_CONTROL
    const bool shift = (GetAsyncKeyState (0x10) & 0x8000) != 0; // VK_SHIFT
    const bool alt   = (GetAsyncKeyState (0x12) & 0x8000) != 0; // VK_MENU

    const bool hkM  = (! alt && ctrl && shift && ((GetAsyncKeyState ('M')  & 0x8000) != 0));
    const bool hkT  = (! alt && ctrl && shift && ((GetAsyncKeyState ('T')  & 0x8000) != 0));
    const bool hkS  = (! alt && ctrl && shift && ((GetAsyncKeyState ('S')  & 0x8000) != 0));
    const bool hkR  = (! alt && ctrl && shift && ((GetAsyncKeyState ('R')  & 0x8000) != 0));
    const bool hkV  = (! alt && ctrl && shift && ((GetAsyncKeyState ('V')  & 0x8000) != 0));
    const bool hkF9 = (! alt && ! ctrl && ! shift && ((GetAsyncKeyState (0x78) & 0x8000) != 0)); // VK_F9

    bool changed = false;
    if (hkM && ! prevHkM)   { processor.toggleCoughMute(); changed = true; }
    if (hkT && ! prevHkT)   { processor.toggleLiveTalkMode(); changed = true; }
    if (hkS && ! prevHkS)   { processor.setChorusBoostMode (! processor.getChorusBoostMode()); changed = true; }
    if (hkR && ! prevHkR)   { processor.saveRetroWavRecording(); changed = true; }
    if (hkV && ! prevHkV)   { processor.cycleVocalCharPreset(); processor.updateObsNowPlayingOverlayFile(); changed = true; }
    if (hkF9 && ! prevHkF9) { processor.setCoughMute (true); changed = true; }
    if (! hkF9 && prevHkF9) { processor.setCoughMute (false); changed = true; }

    prevHkM  = hkM;
    prevHkT  = hkT;
    prevHkS  = hkS;
    prevHkR  = hkR;
    prevHkV  = hkV;
    prevHkF9 = hkF9;

    if (changed)
    {
        if (miniBarMode && miniBar != nullptr)
        {
            if (auto* mb = dynamic_cast<StreamingMiniBarComponent*> (miniBar.get()))
                mb->refreshLabels();
        }
        else if (content.isShowing())
        {
            content.repaint();
        }
    }
   #endif
}

void VocalGzzioEditor::applyScale (float s)
{
    uiScale = juce::jlimit (0.70f, 1.40f, s);
    setSize (juce::roundToInt (baseW * uiScale), juce::roundToInt (baseH * uiScale));
}

void VocalGzzioEditor::resized()
{
    if (getWidth() <= 0 || getHeight() <= 0)
        return;

    if (miniBarMode)
    {
        if (miniBar != nullptr)
            miniBar->setBounds (getLocalBounds());
        return;
    }

    // Any size change (zoom slider, corner drag, or host restore) lands here.
    const float s = juce::jlimit (0.70f, 1.40f, (float) getWidth() / (float) baseW);
    if (std::abs (s - uiScale) > 0.001f)
    {
        uiScale = s;
        content.syncZoomDisplay (uiScale);   // keep the slider in step, silently
        if (auto* pr = appProps.getUserSettings())
            pr->setValue ("ui_zoom", (double) uiScale);
    }
    content.setBounds (0, 0, baseW, baseH);
    content.setTransform (juce::AffineTransform::scale ((float) getWidth()  / (float) baseW,
                                                        (float) getHeight() / (float) baseH));
}
