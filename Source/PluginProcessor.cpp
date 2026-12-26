#include <cmath>
#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
// v4.0.0 版(エディション)の目印
// ------------------------------------------------------------------
// 製品版(2,500円)と体験版(無料)を取り違えて配ると売上が消える。
// 人の目や zip の名前に頼らず、**出来上がったバイナリそのもの**から
// 機械で判別できるように、合い言葉を埋めておく。
// tools/pack_booth.py がこの文字列を読んで、袋詰めの直前に検査する。
// Macでは最適化と未使用セクション除去の両方を止める必要がある。
// volatile ポインターを宣言するだけでは、そのポインターごと消える。
extern "C"
   #if defined(__APPLE__) && defined(__clang__)
    __attribute__((used))
   #endif
const char VocalGzzioEditionMarker[] =
   #if VOCALGZZIO_TRIAL
    "VOCALGZZIO-EDITION:TRIAL";
   #elif VOCALGZZIO_LITE
    "VOCALGZZIO-EDITION:LITE";
   #else
    "VOCALGZZIO-EDITION:PRODUCT";
   #endif

// リンカの未使用データ削除(/OPT:REF)に消されないよう、volatile 経由で握っておく。
static const char* volatile gVocalGzzioEditionKeep = VocalGzzioEditionMarker;

//==============================================================================
VocalGzzioProcessor::VocalGzzioProcessor()
    : AudioProcessor (BusesProperties()
        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    // v5.4.1: コンストラクタ時点では JUCE 側で wrapperType がまだ設定されていないため、
    // autosave.xml の自動復元は単体起動版(isStandalone() == true)と確定した段階でのみ行う。
    // これにより DAW 上の VST3/AU トラック挿入時は常にクリーンな初期状態で立ち上がり、
    // 単体起動版の設定や別トラックの設定が混入しない。
   #if ! VOCALGZZIO_TRIAL
    if (gz::isTestDataIsolated())
    {
        legacyVersionId.store  (0,    std::memory_order_relaxed);
        legacyVersionEra.store (820,  std::memory_order_relaxed);
        legacyEcoGate.store    (true, std::memory_order_relaxed);
    }
   #endif
    // v8.3.0: コントローラー初期割当を推奨プリセット0（歌枠・配信ライブ標準）で初期化
    applyGamepadPreset (0);

    // v8.3.0: 初期起動時は「完全フラット（足し算方式）」へ統一！
    //   起動した瞬間から歌うま補正・リバーブ・ゲート・コンプ・AI学習が勝手にかかっている状態を廃止し、
    //   素のクリアな声から必要なエフェクトだけをユーザーが足していけるプロ仕様へ刷新する。
    if (! gz::isTestDataIsolated())
        resetToCleanNeutralState (false);

    apvts.state.addListener (this);
    stateDirty.store (false);
    usageLog.load();    // v2.10.0 使われ方（手元に貯めるだけ・送信しない）
    startTimer (500);   // autosave poll: writes ~1.2 s after the last change (Standalone only)
}

void VocalGzzioProcessor::applyGamepadPreset (int presetIdx) noexcept
{
    // 0: 歌枠・配信ライブ標準 / 1: SYNCROOM合奏・バンド / 2: 宅録・MIXチェック
    static constexpr int kPresets[3][gpSlotCount] = {
        // West, North, East, South, DUp, DRight, DLeft, DDown, L1, R1, L3, Start, Select
        { gpaCoughMute, gpaHarmonyToggle, gpaChorusBoost, gpaCompareDry,
          gpaAmbientToggle, gpaRewriteDelay, gpaPingPongDelay, gpaNextPreset,
          gpaTargetPrev, gpaTargetNext, gpaL3OrbLock, gpaLiveAiSing, gpaNoiseLearn },
        { gpaCoughMute, gpaAutoMcCycle, gpaSyncroomToggle, gpaReverbToggle,
          gpaVolUp, gpaNextPreset, gpaPrevPreset, gpaVolDown,
          gpaTargetPrev, gpaTargetNext, gpaMonitorMute, gpaLiveAiSing, gpaNoiseLearn },
        { gpaCompareDry, gpaPitchToggle, gpaReverbToggle, gpaSingSkillToggle,
          gpaVolUp, gpaNextPreset, gpaPrevPreset, gpaVolDown,
          gpaTargetPrev, gpaTargetNext, gpaL3OrbLock, gpaLiveAiSing, gpaNoiseLearn }
    };
    const int p = juce::jlimit (0, 2, presetIdx);
    for (int i = 0; i < gpSlotCount; ++i)
        gamepadActionMap[(size_t) i].store (kPresets[p][i], std::memory_order_relaxed);
    if (p == 0 && isStandalone())
        gamepadActionMap[(size_t) gpSouth].store (gpaMonitorMute, std::memory_order_relaxed);
    markStateDirty();
}

juce::String VocalGzzioProcessor::getGamepadSlotLabel (int slot, bool en)
{
    static const char* const kJa[gpSlotCount] = {
        "□ / X ボタン (左)", "△ / Y ボタン (上)", "○ / B ボタン (右)", "✕ / A ボタン (下)",
        "十字キー ↑ (上)", "十字キー → (右)", "十字キー ← (左)", "十字キー ↓ (下)",
        "L1 / LB バンパー", "R1 / RB バンパー", "L3 スティック押込", "START 長押し", "SELECT 長押し"
    };
    static const char* const kEn[gpSlotCount] = {
        "West (Square/X)", "North (Tri/Y)", "East (Circle/B)", "South (Cross/A)",
        "D-Pad Up", "D-Pad Right", "D-Pad Left", "D-Pad Down",
        "L1 / LB Bumper", "R1 / RB Bumper", "L3 Stick Click", "START (Hold)", "SELECT (Hold)"
    };
    if (slot < 0 || slot >= gpSlotCount) return {};
    return juce::String::fromUTF8 (en ? kEn[slot] : kJa[slot]);
}

juce::String VocalGzzioProcessor::getGamepadActionLabel (int action, bool en)
{
    static const char* const kJa[gpaActionCount] = {
        "割り当てなし (無効)",
        "マイク即消音 (咳ミュート)",
        "自動ハモリ ON/OFF",
        "サビ演出ブースト ON/OFF",
        "原音比較 (ドライ切替)",
        "返しモニター消音",
        "リバーブ ON/OFF",
        "自然音程補正 ON/OFF",
        "歌うま補正 ON/OFF",
        "SYNCROOM 0.0ms合奏 ON/OFF",
        "MC自動ドライ切替",
        "幻想アンビエント ON/OFF",
        "刻みリピートディレイ ON/OFF",
        "左右ピンポンディレイ ON/OFF",
        "次のMIXプリセットへ",
        "前のMIXプリセットへ",
        "L2/R2操作対象 ◀ 前へ",
        "L2/R2操作対象 ▶ 次へ",
        "質感パッド位置ロック",
        "歌自動AI学習 開始/確定",
        "部屋のノイズを測る",
        "声の大きさ +5%",
        "声の大きさ -5%"
    };
    static const char* const kEn[gpaActionCount] = {
        "Unassigned (None)",
        "Mic Instant Mute",
        "Auto Harmony ON/OFF",
        "Chorus Boost ON/OFF",
        "Compare Raw Voice",
        "Monitor Mute Toggle",
        "Reverb ON/OFF",
        "Auto Pitch ON/OFF",
        "Skill Assist ON/OFF",
        "SYNCROOM 0.0ms Live",
        "Auto-MC Talk Dry Cycle",
        "Ambient Bloom ON/OFF",
        "Stutter Delay ON/OFF",
        "Ping-Pong Delay ON/OFF",
        "Next MIX Preset",
        "Prev MIX Preset",
        "Trigger Target Prev",
        "Trigger Target Next",
        "Lock Texture Pad",
        "Live AI Sing Learn",
        "Measure Room Noise",
        "Master Volume +5%",
        "Master Volume -5%"
    };
    if (action < 0 || action >= gpaActionCount) return {};
    return juce::String::fromUTF8 (en ? kEn[action] : kJa[action]);
}

void VocalGzzioProcessor::applySingingSkillSuite (bool enable, int polishMode, bool withTailVib) noexcept
{
    intonationStabOn.store   (enable, std::memory_order_relaxed);
    pitchSweetSpotOn.store   (enable, std::memory_order_relaxed);
    onsetGrooveOn.store      (enable, std::memory_order_relaxed);
    vowelAlignOn.store       (enable, std::memory_order_relaxed);
    mixVoiceBridgeOn.store   (enable, std::memory_order_relaxed);
    tailVibratoOn.store      (enable && withTailVib, std::memory_order_relaxed);
    upwardAirOn.store        (enable, std::memory_order_relaxed);
    breathControlOn.store    (enable, std::memory_order_relaxed);
    micDistStabilizerOn.store(enable, std::memory_order_relaxed);
    jpopPolishMode.store     (enable ? juce::jlimit (0, 2, polishMode) : 0, std::memory_order_relaxed);
    carbonEngineOn.store     (enable, std::memory_order_relaxed);

    if (! enable)
    {
        meterIntonationStabCents.store (0.0f, std::memory_order_relaxed);
        meterPitchSweetSpotDb.store    (0.0f, std::memory_order_relaxed);
        meterOnsetGrooveDb.store       (0.0f, std::memory_order_relaxed);
        meterVowelAlignDb.store        (0.0f, std::memory_order_relaxed);
        meterMixVoiceBridgeDb.store    (0.0f, std::memory_order_relaxed);
        meterTailVibratoDb.store       (0.0f, std::memory_order_relaxed);
        meterUpwardAirDb.store         (0.0f, std::memory_order_relaxed);
        meterBreathControlDb.store     (0.0f, std::memory_order_relaxed);
        meterMicDistStabDb.store       (0.0f, std::memory_order_relaxed);
        meterJpopPolishReliefDb.store  (0.0f, std::memory_order_relaxed);
    }
    markStateDirty();
}

void VocalGzzioProcessor::applyProSingingInitialSetup()
{
    auto setP = [this] (const char* id, float v)
    {
        if (auto* prm = apvts.getParameter (id))
            prm->setValueNotifyingHost (apvts.getParameterRange (id).convertTo0to1 (v));
    };

    // v8.3.0: 明示呼び出し時も「リバーブOFF・立体ハローOFF・過剰ブーストなし・語尾フランジャーなし」の自然スタジオ基準
    setP ("gate",    -72.0f);
    setP ("gate_on",   0.0f);
    setP ("dn_relearn",0.0f);
    setP ("lowcut",   85.0f);
    setP ("mud",      -2.0f);
    setP ("harsh",    -1.0f);
    setP ("pop_amt",  25.0f);
    setP ("lip_amt",  15.0f);
    setP ("hum_amt",  30.0f);

    setP ("prox_amt",  18.0f);
    setP ("comp1",     22.0f);
    setP ("comp2",     24.0f);
    setP ("attack",    14.0f);
    setP ("release",  135.0f);
    setP ("deess",     28.0f);
    setP ("ds_on",      1.0f);
    setP ("ride_amt",  22.0f);
    setP ("crush_on",   0.0f);

    setP ("res_amt",   18.0f);
    setP ("cons_amt",  14.0f);
    setP ("presence",   1.4f);
    setP ("air",        1.2f);
    setP ("drive",      6.0f);
    setP ("sustain",    4.0f);
    setP ("ring",      12.0f);
    setP ("br_amt",     0.0f);
    setP ("emo_amt",    0.0f);

    setP ("seq_on",     0.0f);
    setP ("seq_mode",   0.0f);
    setP ("seq_amount", 32.0f);
    setP ("seq_focus",  50.0f);

    setP ("makeup",     1.5f);
    setP ("mix",      100.0f);
    setP ("width",      0.0f);
    setP ("doubler",    0.0f);
    setP ("dbl_on",     0.0f);
    setP ("delay",      0.0f);
    setP ("dly_on",     0.0f);
    setP ("dly_ms",   260.0f);
    setP ("dly_fb",    18.0f);
    setP ("dly_hc",  3600.0f);
    setP ("rev_type",   2.0f);
    setP ("revsize",   36.0f);
    setP ("revmix",     0.0f);
    setP ("revon",      0.0f);
    setP ("duck",       0.0f);
    setP ("lift_amt",   0.0f);

    setP ("argon_velvet", 16.0f);
    setP ("argon_focus",  22.0f);
    setP ("argon_silk",   18.0f);
    setP ("argon_halo",    0.0f);

    setP ("at_scale",   0.0f);
    setP ("at_amount", 48.0f);
    setP ("at_speed",  58.0f);
    setP ("orn_amt",   55.0f);

    applySingingSkillSuite (false, 0, false);
    proSingSetupApplied.store (true, std::memory_order_relaxed);
}

void VocalGzzioProcessor::resetExtendedLiveStates() noexcept
{
    padWahAmt.store             (0.0f,  std::memory_order_relaxed);
    padTargetSlot.store         (2,     std::memory_order_relaxed);
    padAmbientActive.store      (false, std::memory_order_relaxed);
    padRewriteDelayActive.store (false, std::memory_order_relaxed);
    padPingPongActive.store     (false, std::memory_order_relaxed);
    padL3Locked.store           (false, std::memory_order_relaxed);

    syncroomLiveMode.store        (false, std::memory_order_relaxed);
    autoMcMode.store              (0,     std::memory_order_relaxed);
    syncroomGuardMode.store       (1,     std::memory_order_relaxed);
    meterSyncroomRiderDb.store    (0.0f,  std::memory_order_relaxed);
    meterSyncroomGuardGrDb.store  (0.0f,  std::memory_order_relaxed);
    meterSyncroomRevScale.store   (1.0f,  std::memory_order_relaxed);
    meterSyncroomHowlHz.store     (0.0f,  std::memory_order_relaxed);
    meterSyncroomHowlDb.store     (0.0f,  std::memory_order_relaxed);
    meterSyncroomClickDb.store    (0.0f,  std::memory_order_relaxed);
    meterSyncroomNightDb.store    (0.0f,  std::memory_order_relaxed);
    meterSyncroomPlosiveDb.store  (0.0f,  std::memory_order_relaxed);
    meterSyncroomGaspDb.store     (0.0f,  std::memory_order_relaxed);
    meterSyncroomSnapDb.store     (0.0f,  std::memory_order_relaxed);
    meterSyncroomBoothSilkDb.store(0.0f,  std::memory_order_relaxed);
    meterAutoMcTalkActive.store   (false, std::memory_order_relaxed);
    meterSyncroomHowlActive.store (false, std::memory_order_relaxed);

    bnSpecialModeOn.store         (false, std::memory_order_relaxed);
    requestOrRunAudioReset (kPendingResetExtended);
    meterBnIntimacyDb.store       (0.0f,  std::memory_order_relaxed);
    meterBnTearBridgeDb.store     (0.0f,  std::memory_order_relaxed);
    meterBnGlareCushDb.store      (0.0f,  std::memory_order_relaxed);
    meterBnSpatialBloom.store     (1.0f,  std::memory_order_relaxed);

    micModelMode.store       (0,     std::memory_order_relaxed);
    lipDeclickOn.store       (false, std::memory_order_relaxed);
    micSafuMode.store        (0,     std::memory_order_relaxed);
    micSafuManualOff.store   (false, std::memory_order_relaxed);
    meterMicSafuCleanDb.store(0.0f,  std::memory_order_relaxed);

    liveTalkMode.store  (false,       std::memory_order_relaxed);
    coughMute.store     (false,       std::memory_order_relaxed);
    syncOffsetMs.store  (0,           std::memory_order_relaxed);
    auditionState.store (AuditionOff, std::memory_order_relaxed);
    auditionPos.store   (0,           std::memory_order_relaxed);
    markStateDirty();
}

void VocalGzzioProcessor::resetToCleanNeutralState (bool preserveNoiseProfile)
{
    for (auto* param : getParameters())
        param->setValueNotifyingHost (param->getDefaultValue());

    auto setP = [this] (const char* id, float v)
    {
        if (auto* prm = apvts.getParameter (id))
            prm->setValueNotifyingHost (apvts.getParameterRange (id).convertTo0to1 (v));
    };

    // 全カラーリング・コンプ・サチュレーション・残響・ピッチ系を完全に0%/0.0dB/OFFへクリアし、素の等倍クリーン声を保証
    setP ("in_gain",    0.0f);
    setP ("gate",     -80.0f);
    setP ("gate_on",    0.0f);
    setP ("denoise",    0.0f);
    setP ("dn_on",      preserveNoiseProfile && isDenoiseLearned() ? 1.0f : 0.0f);
    setP ("dn_relearn", 0.0f);
    setP ("lowcut",    60.0f);
    setP ("mud",        0.0f);
    setP ("harsh",      0.0f);
    setP ("pop_amt",    0.0f);
    setP ("lip_amt",    0.0f);
    setP ("hum_amt",    0.0f);
    setP ("prox_amt",   0.0f);
    setP ("pick_amt",   0.0f);
    setP ("comp1",      0.0f);
    setP ("comp2",      0.0f);
    setP ("deess",      0.0f);
    setP ("ds_on",      0.0f);
    setP ("ride_amt",   0.0f);
    setP ("crush_on",   0.0f);
    setP ("res_amt",    0.0f);
    setP ("cons_amt",   0.0f);
    setP ("presence",   0.0f);
    setP ("air",        0.0f);
    setP ("drive",      0.0f);
    setP ("sustain",    0.0f);
    setP ("ring",       0.0f);
    setP ("br_amt",     0.0f);
    setP ("emo_amt",    0.0f);
    setP ("lift_amt",   0.0f);
    setP ("seq_on",     0.0f);
    setP ("makeup",     0.0f);
    setP ("mix",      100.0f);
    setP ("width",      0.0f);
    setP ("doubler",    0.0f);
    setP ("dbl_on",     0.0f);
    setP ("delay",      0.0f);
    setP ("dly_on",     0.0f);
    setP ("revmix",     0.0f);
    setP ("revon",      0.0f);
    setP ("cho_amt",    0.0f);
    setP ("cho_on",     0.0f);
    setP ("mega_amt",   0.0f);
    setP ("mega_on",    0.0f);
    setP ("robo_mix",   0.0f);
    setP ("robo_on",    0.0f);
    setP ("at_on",      0.0f);
    setP ("at_scale",   0.0f);
    setP ("at_amount", 48.0f);
    setP ("at_speed",  58.0f);
    setP ("orn_amt",   55.0f);
    setP ("vc_on",      0.0f);
    setP ("jn_on",      0.0f);
    setP ("jn_solo",    0.0f);
    setP ("session",    0.0f);
    setP ("argon_velvet", 0.0f);
    setP ("argon_focus",  0.0f);
    setP ("argon_silk",   0.0f);
    setP ("argon_halo",   0.0f);
    for (int m = 0; m < gz::ModuleChain::Count; ++m)
        setP (gz::ModuleChain::paramId (m), 1.0f);

    {
        const juce::ScopedLock sl (stateTreeLock);
        for (int um = 0; um < 4; ++um)
        {
            auto child = apvts.state.getChildWithName ("usemode_" + juce::String (um));
            if (child.isValid())
                apvts.state.removeChild (child, nullptr);
        }
    }

    setChorusBoostMode (false);
    setAutoChorusMode (false);
    setVocalExprMode (0);
    setMasteringPrismMode (0);
    setOutputVolumePct (100.0f);
    setBgmUnmaskOn (false);
    setBgmVocalRiderOn (false);
    setRoomDereverbOn (false);
    setSingerCueMonitorOn (false);
    setBgmGuideMonitorOn (false);
    setVocalCharPreset (0);
    setSymphonicDoublerOn (false);
    setAutoApplauseOn (false);
    applySingingSkillSuite (false, 0, false);
    resetExtendedLiveStates();
    if (! preserveNoiseProfile)
        clearDenoiseLearn();
    clearCustomIrFile();
    requestOrRunAudioReset (kPendingResetReverb);

   #if ! VOCALGZZIO_TRIAL
    if (! gz::isTestDataIsolated() && isStandalone())
        flushAutosaveNow();
   #endif
}

bool VocalGzzioProcessor::migrateUntouchedLegacyStateIfNeeded()
{
    if (legacyVersionId.load (std::memory_order_relaxed) != 0)
        return false;

    const int vp = (int) getUiStateProperty ("ui_voice_preset", 0);
    const int mp = (int) getUiStateProperty ("ui_mic_preset",   0);
    const int ep = (int) getUiStateProperty ("ui_eq_preset",    0);
    const int fp = (int) getUiStateProperty ("finish_preset",  -1);
    const int sc = (int) getUiStateProperty ("ui_scene",       -1);
    if (vp != 0 || mp != 0 || ep != 0 || fp >= 0 || sc >= 0)
        return false;

    auto val = [this] (const char* id) -> float
    {
        auto* p = apvts.getRawParameterValue (id);
        return p != nullptr ? p->load() : 0.0f;
    };

    // v5.8.0以前の未操作ファクトリー初期状態（18パラメータ一致）のみ安全にv5.9.0プロ歌唱初期レシピへ昇格する
    const bool untouchedLegacy =
        (int) std::lround (val ("src_mode")) == 0
        && std::abs (val ("in_gain")  -   0.0f) < 0.25f
        && std::abs (val ("lowcut")   - 100.0f) < 1.5f
        && std::abs (val ("mud")      - (-3.0f)) < 0.25f
        && std::abs (val ("harsh")    - (-1.5f)) < 0.25f
        && std::abs (val ("comp1")    -  35.0f) < 0.5f
        && std::abs (val ("comp2")    -  30.0f) < 0.5f
        && std::abs (val ("presence") -   1.5f) < 0.25f
        && std::abs (val ("air")      -   2.0f) < 0.25f
        && std::abs (val ("drive")    -  15.0f) < 0.5f
        && val ("ride_amt")     < 0.25f
        && val ("res_amt")      < 0.25f
        && val ("sustain")      < 0.25f
        && val ("ring")         < 0.25f
        && val ("argon_velvet") < 0.25f
        && (int) std::lround (val ("rev_type")) == 0
        && std::abs (val ("revmix") - 10.0f) < 0.5f
        && val ("at_on") < 0.5f
        && val ("vc_on") < 0.5f
        && val ("jn_on") < 0.5f;

    if (! untouchedLegacy)
        return false;

    applyProSingingInitialSetup();
    return true;
}

VocalGzzioProcessor::~VocalGzzioProcessor()
{
    if (processorAliveFlag != nullptr)
        processorAliveFlag->store (false, std::memory_order_release);
    stopTimer();
    cancelPendingUpdate();          // v2.1.0: 実行待ちのMIDI切替を破棄
    appAudioCap.stop();             // v5.5.0: アプリ別音声取込ワーカーを安全停止
    snsVideoCancelFlag.store (true, std::memory_order_relaxed);
    if (snsVideoExportThread.joinable())
        snsVideoExportThread.join();
   #if ! VOCALGZZIO_TRIAL          // 体験版およびDAWプラグイン版は閉じるときも autosave を書かない
    if (isStandalone() && stateDirty.load())
        flushAutosaveNow();
   #endif
    closeStandaloneAppMutex();
    usageLog.save();                // v2.10.0 使われ方を手元へ（送信はしない）
    {
        const juce::ScopedLock sl (stateTreeLock);
        apvts.state.removeListener (this);
    }
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout
VocalGzzioProcessor::createParameterLayout()
{
    using P = juce::AudioParameterFloat;
    using R = juce::NormalisableRange<float>;

    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto freqRange = [] (float lo, float hi) {
        R r (lo, hi, 1.0f);
        r.setSkewForCentre (std::sqrt (lo * hi));
        return r;
    };

    using A = juce::AudioParameterFloatAttributes;
    auto unit = [] (const char* u) { return A().withLabel (u); };
    auto pid  = [] (const char* id) { return juce::ParameterID { id, 1 }; };

    // Cleanup
    layout.add (std::make_unique<P>(pid ("gate"),     "Gate",       R (-80.0f, -20.0f, 0.5f), -80.0f, unit ("dB")));
    layout.add (std::make_unique<P>(pid ("lowcut"),   "Low Cut",    freqRange (20.0f, 220.0f), 100.0f, unit ("Hz")));
    layout.add (std::make_unique<P>(pid ("mud"),      "Mud",        R (-12.0f, 0.0f, 0.1f),    -3.0f, unit ("dB")));
    layout.add (std::make_unique<P>(pid ("harsh"),    "Harsh",      R (-12.0f, 0.0f, 0.1f),    -1.5f, unit ("dB")));
    layout.add (std::make_unique<P>(pid ("denoise"),  "De-Noise",   R (0.0f, 100.0f, 1.0f),     0.0f, unit ("%")));
    // Dynamics
    layout.add (std::make_unique<P>(pid ("comp1"),    "Peak Comp",  R (0.0f, 100.0f, 1.0f),    35.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("comp2"),    "Level Comp", R (0.0f, 100.0f, 1.0f),    30.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("attack"),   "Attack",     R (1.0f, 60.0f, 1.0f),      8.0f, unit ("ms")));
    layout.add (std::make_unique<P>(pid ("release"),  "Release",    R (30.0f, 500.0f, 1.0f),  120.0f, unit ("ms")));
    layout.add (std::make_unique<P>(pid ("deess"),    "De-Esser",   R (0.0f, 100.0f, 1.0f),    35.0f, unit ("%")));
    // v2.3.0 口まわりのノイズ対策(初期値0% = 従来と完全に同じ音)
    layout.add (std::make_unique<P>(pid ("pop_amt"),  "De-Plosive", R (0.0f, 100.0f, 1.0f),     0.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("lip_amt"),  "De-Click",   R (0.0f, 100.0f, 1.0f),     0.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("res_amt"),  "Smooth (De-Resonance)", R (0.0f, 100.0f, 1.0f), 0.0f, unit ("%"))); // v2.4.0 なめらか
    // v3.1「ピックおさえ」(アコギだけ・設計書§3の追加ノブ)。
    //  既定 0 = 何もしない。既存のアコギの曲もビット単位で同じ音のまま開く。
    layout.add (std::make_unique<P>(pid ("pick_amt"), "Pick Tamer", R (0.0f, 100.0f, 1.0f), 0.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("in_gain"),  "Mic Volume", R (-24.0f, 24.0f, 0.1f),    0.0f, unit ("dB"))); // v2.4.0 マイク音量(入力トリム)
    layout.add (std::make_unique<P>(pid ("ride_amt"), "Volume Keep (Rider)", R (0.0f, 100.0f, 1.0f), 0.0f, unit ("%"))); // v2.4.0 音量キープ
    // v2.6.0 ジー音(電源ハム)の自動除去 / ことば(子音エンハンサー)。初期値0% = 従来と同じ音
    layout.add (std::make_unique<P>(pid ("hum_amt"),  "Hum Removal",  R (0.0f, 100.0f, 1.0f), 0.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("cons_amt"), "Consonant",    R (0.0f, 100.0f, 1.0f), 0.0f, unit ("%")));
    // v2.10.0 距離ならし（近接効果の自動補正）。初期値0% = 従来と完全に同じ音。
    // 「その人のいつもの距離」を40秒かけて覚え、そこからのずれだけを打ち消す。
    // 入力のいちばん手前に置く＝マイク音量の直後、原音コピーより前。
    layout.add (std::make_unique<P>(pid ("prox_amt"), "Proximity Evener", R (0.0f, 100.0f, 1.0f), 0.0f, unit ("%")));
    // v2.7.0 こぶし(しゃくり・こぶし保護)。初期値0% = 従来と完全に同じ挙動
    layout.add (std::make_unique<P>(pid ("orn_amt"),  "Ornament Guard", R (0.0f, 100.0f, 1.0f), 0.0f, unit ("%")));
    // Tone
    layout.add (std::make_unique<P>(pid ("presence"), "Presence",   R (-6.0f, 9.0f, 0.1f),      1.5f, unit ("dB")));
    // v1.9.5: 艶 — 歌手のフォルマント帯(3kHz)を母音のときだけ持ち上げる
    layout.add (std::make_unique<P>(pid ("ring"),     "Ring",       R (0.0f, 100.0f, 1.0f),     0.0f, unit ("%")));
    // v1.9.7: 低遅延モード（モニター用）。FFT窓 1024->512 で遅延が半分
    // v2.9.0 ★「低遅延」(768→384サンプル)を廃止して「セッション」に置き換えた。
    // 理由: オンラインセッションで快適とされる往復30msは**ネットとPCを通した合計の実測値**で、
    // 自分のパソコンの持ち分は半分も残らない。オーディオIFのAD/DAとバッファだけで
    // 7〜8ms使うので、プラグインに許される追加遅延は実質ゼロ。半分の8.7msでも足りない。
    // → 「減らす」ではなく「足さない」を保証する。ONの間は遅延をふやす3機能
    //   (ピッチ補正/ボイス変換/ハモリ)を素通しにして、申告も実測も0サンプルにする。
    layout.add (std::make_unique<juce::AudioParameterBool>(pid ("session"), "Session Mode", false));
    layout.add (std::make_unique<P>(pid ("air"),      "Air",        R (0.0f, 9.0f, 0.1f),       2.0f, unit ("dB")));
    layout.add (std::make_unique<P>(pid ("drive"),    "Warmth",     R (0.0f, 100.0f, 1.0f),    15.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("sustain"),  "Sustain",    R (0.0f, 100.0f, 1.0f),     0.0f, unit ("%")));
    // Output & space
    layout.add (std::make_unique<P>(pid ("makeup"),   "Makeup",     R (0.0f, 18.0f, 0.1f),      3.0f, unit ("dB")));
    layout.add (std::make_unique<P>(pid ("mix"),      "Mix",        R (0.0f, 100.0f, 1.0f),   100.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("width"),    "Width",      R (0.0f, 100.0f, 1.0f),     0.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("doubler"),  "Doubler",    R (0.0f, 100.0f, 1.0f),     0.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("delay"),    "Delay",      R (0.0f, 100.0f, 1.0f),     0.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("revsize"),  "Rev Size",   R (0.0f, 100.0f, 1.0f),    30.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("revmix"),   "Reverb",     R (0.0f, 100.0f, 1.0f),     0.0f, unit ("%")));
    layout.add (std::make_unique<juce::AudioParameterBool>(pid ("revon"), "Reverb On", false));

    // ---- v1.8.0 voice changer + 5-voice unison ----
    layout.add (std::make_unique<P>(pid ("vc_pitch"), "Voice Pitch",   R (-12.0f, 12.0f, 0.1f), 0.0f,  unit ("st")));
    layout.add (std::make_unique<P>(pid ("vc_form"),  "Voice Formant", R (-12.0f, 12.0f, 0.1f), 0.0f,  unit ("st")));
    layout.add (std::make_unique<P>(pid ("vc_mix"),   "Voice Mix",     R (0.0f, 100.0f, 1.0f),  100.0f, unit ("%")));
    layout.add (std::make_unique<juce::AudioParameterBool>(pid ("vc_on"), "Voice FX On", false));
    layout.add (std::make_unique<P>(pid ("jn_mix"),   "Unison Mix",    R (0.0f, 100.0f, 1.0f),  55.0f, unit ("%")));
    layout.add (std::make_unique<juce::AudioParameterBool>(pid ("jn_on"), "Unison x5 On", false));
    // v2.0.0: 9項目め「反行(Contrary)」を末尾に追加(既存プロジェクトの保存値は不変)。
    // v5.1.1: 18項目へ倍増（9..17を末尾に追加し、既存の0..8のインデックス互換を完全維持）。
    layout.add (std::make_unique<juce::AudioParameterChoice>(pid ("jn_harm"), "Unison Harmony",
                    juce::StringArray { "Unison", "3rd up", "3rd down", "6th up",
                                        "6th down", "5th up", "3rd + 5th", "Auto flip",
                                        "Contrary", "Octave down", "Octave up", "Octave W",
                                        "3rd W (up+down)", "4th up", "5th down",
                                        "3-voice Choir", "4-voice Gospel", "Pedal Drone" }, 0));
    // v1.9.9: ハモだけ出力（原音を消してハモリ声部だけを出す。別トラック録りや
    //         「自分の声を聴きながらハモリを重ねる」使い方のため）
    layout.add (std::make_unique<juce::AudioParameterBool>(pid ("jn_solo"), "Harmony Only", false));

    // ---- v2.0.0 エモート: ポップス/バラードを「感動的に聴かせる」ための3機能 ----
    // 息   = 小声のときだけ息の帯域(4.5kHz+)を持ち上げるアップワード・エキスパンダ
    // エモ = ロングトーンでリバーブと広がりがふわっと開く(サビ終わりの「泣き」)
    // サビリフト = サビを自動検出して空間系をまとめて持ち上げるオートアレンジ
    layout.add (std::make_unique<P>(pid ("br_amt"),   "Breath",      R (0.0f, 100.0f, 1.0f), 0.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("emo_amt"),  "Emo Bloom",   R (0.0f, 100.0f, 1.0f), 0.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("lift_amt"), "Chorus Lift", R (0.0f, 100.0f, 1.0f), 0.0f, unit ("%")));

    // ---- v1.9.0 auto-tune (pitch correction) ----
    // Choice labels are neutral/English here; the editor re-labels the combos per
    // language (same approach as jn_harm). Scale order matches gz::scale::* enum.
    layout.add (std::make_unique<juce::AudioParameterBool>(pid ("at_on"), "Pitch Correct On", false));
    layout.add (std::make_unique<juce::AudioParameterChoice>(pid ("at_key"), "Pitch Correct Key",
                    juce::StringArray { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" }, 0));
    layout.add (std::make_unique<juce::AudioParameterChoice>(pid ("at_scale"), "Pitch Correct Scale",
                    juce::StringArray { "Chromatic","Major","Minor","Harm Minor",
                                        "Penta Maj","Penta Min","Blues","Dorian","Mixolydian" }, 1));
    layout.add (std::make_unique<P>(pid ("at_amount"), "Pitch Correct Amount", R (0.0f, 100.0f, 1.0f), 48.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("at_speed"),  "Retune Speed",     R (0.0f, 100.0f, 1.0f), 58.0f, unit ("%")));

    // Smart Dynamic EQ (zero-latency IIR; auto resonance suppression + manual bands)
    layout.add (std::make_unique<juce::AudioParameterBool>(pid ("seq_on"), "Smart EQ On", false));
    // ---- v2.10.0 #77/#78 音源モード ----
    //  プリセットではない。**同じツマミが見る場所を持ち替える**。
    //  「こもり」「かたさ」「ぬけ」「きらめき」の中心も、ディエッサーが探す帯域も、
    //  なめらかが見張る範囲も、音源ごとに正しい場所が違う。歌の場所のまま
    //  アコギに使っても、ツマミは効いているのに狙いが外れる。
    //  ★うた(0)は既定。うたの数値は今までと1つも変えていないので、
    //    既存のプロジェクトは音が変わらない（dsp_srcmode でビット比較して確認）。
    //  ★v3.1「使いかた4種」: 弾き語りを**末尾に足した**。番号は 0=うた 1=アコギだけ
    //    2=しゃべり 3=弾き語り。**並べ替えていない**のがここの肝で、APVTS は選択肢を
    //    番号(非正規化値)で保存するため、末尾に足すぶんには古いプロジェクトが
    //    そのまま開く。1 の表示名だけ「アコギ」→「アコギだけ」に変えたが、
    //    保存されるのは番号なので、これも古い曲に影響しない。
    layout.add (std::make_unique<juce::AudioParameterChoice>(pid ("src_mode"), "Source Mode",
                    juce::StringArray { juce::String::fromUTF8 ("\xe3\x81\x86\xe3\x81\x9f"),                    // うた
                                        juce::String::fromUTF8 ("\xe3\x82\xa2\xe3\x82\xb3\xe3\x82\xae\xe3\x81\xa0\xe3\x81\x91"),  // アコギだけ
                                        juce::String::fromUTF8 ("\xe3\x81\x97\xe3\x82\x83\xe3\x81\xb9\xe3\x82\x8a"),              // しゃべり
                                        juce::String::fromUTF8 ("\xe5\xa3\xb0\xe3\x81\xa8\xe3\x82\xae\xe3\x82\xbf\xe3\x83\xbc") }, 0));   // 声とギター(弾き語り用)

    layout.add (std::make_unique<juce::AudioParameterChoice>(pid ("seq_mode"), "Smart EQ Mode",
                    juce::StringArray { juce::String::fromUTF8 ("\xe8\x87\xaa\xe5\x8b\x95"),      // 自動
                                        juce::String::fromUTF8 ("\xe6\x89\x8b\xe5\x8b\x95") }, 0)); // 手動
    layout.add (std::make_unique<P>(pid ("seq_amount"), "SEQ Amount", R (0.0f, 100.0f, 1.0f), 45.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("seq_focus"),  "SEQ Focus",  R (0.0f, 100.0f, 1.0f), 50.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("seq_f1"), "SEQ Freq 1", R (20.0f, 20000.0f, 1.0f, 0.30f),  350.0f, unit ("Hz")));
    layout.add (std::make_unique<P>(pid ("seq_d1"), "SEQ Depth 1", R (-15.0f, 15.0f, 0.1f),            6.0f, unit ("dB")));
    layout.add (std::make_unique<P>(pid ("seq_f2"), "SEQ Freq 2", R (20.0f, 20000.0f, 1.0f, 0.30f), 1500.0f, unit ("Hz")));
    layout.add (std::make_unique<P>(pid ("seq_d2"), "SEQ Depth 2", R (-15.0f, 15.0f, 0.1f),            6.0f, unit ("dB")));
    layout.add (std::make_unique<P>(pid ("seq_f3"), "SEQ Freq 3", R (20.0f, 20000.0f, 1.0f, 0.30f), 4500.0f, unit ("Hz")));
    layout.add (std::make_unique<P>(pid ("seq_d3"), "SEQ Depth 3", R (-15.0f, 15.0f, 0.1f),            6.0f, unit ("dB")));

    // Tuner
    layout.add (std::make_unique<P>(pid ("refpitch"), "Ref Pitch",  R (415.0f, 445.0f, 1.0f), 440.0f, unit ("Hz")));

    // ---- v1.4.0 ----
    using B = juce::AudioParameterBool;
    using C = juce::AudioParameterChoice;

    // v8.3.0: ゲート・AI学習は初期OFF（足し算方式）。ユーザーが明示ONにした時だけ動作する
    layout.add (std::make_unique<B>(pid ("gate_on"), "Gate On",     false));
    layout.add (std::make_unique<B>(pid ("dn_on"),   "De-Noise On", true));
    layout.add (std::make_unique<B>(pid ("dn_relearn"), "De-Noise AI Learn", false));
    layout.add (std::make_unique<B>(pid ("ds_on"),   "De-Esser On", true));
    layout.add (std::make_unique<B>(pid ("dbl_on"),  "Doubler On",  true));
    layout.add (std::make_unique<B>(pid ("dly_on"),  "Delay On",    true));
    layout.add (std::make_unique<B>(pid ("mega_on"), "Megaphone On", true));
    layout.add (std::make_unique<B>(pid ("cho_on"),  "Chorus On",   true));
    layout.add (std::make_unique<B>(pid ("robo_on"), "Robot On",    true));

    // reverb type (0 = legacy sound so old projects are unchanged; new types are
    // APPENDED so stored indices from v1.4/v1.5 keep their meaning)
    layout.add (std::make_unique<C>(pid ("rev_type"), "Reverb Type",
        juce::StringArray { juce::String::fromUTF8 ("\xe3\x83\x8e\xe3\x83\xbc\xe3\x83\x9e\xe3\x83\xab"),
                            juce::String::fromUTF8 ("\xe3\x83\xab\xe3\x83\xbc\xe3\x83\xa0"),
                            juce::String::fromUTF8 ("\xe3\x83\x97\xe3\x83\xac\xe3\x83\xbc\xe3\x83\x88"),
                            juce::String::fromUTF8 ("\xe3\x83\x9b\xe3\x83\xbc\xe3\x83\xab"),
                            juce::String::fromUTF8 ("\xe3\x83\x81\xe3\x83\xa3\xe3\x83\xbc\xe3\x83\x81"),
                            juce::String::fromUTF8 ("\xe3\x82\xb9\xe3\x83\x97\xe3\x83\xaa\xe3\x83\xb3\xe3\x82\xb0"),
                            juce::String::fromUTF8 ("\xe3\x82\xb7\xe3\x83\x9e\xe3\x83\xbc"),
                            // v4.0.0 へや: ここから先は物理で作った本物の部屋の畳み込み。
                            // 7 以上 = heya::Convolver を通す（従来の番号は動かさない）。
                            juce::String::fromUTF8 ("\xe3\x81\xb8\xe3\x82\x84\xef\xbc\x9a\xe3\x81\x8a\xe3\x81\xb5\xe3\x82\x8d"),
                            juce::String::fromUTF8 ("\xe3\x81\xb8\xe3\x82\x84\xef\xbc\x9a\xe3\x82\xab\xe3\x83\xa9\xe3\x82\xaa\xe3\x82\xb1\xe7\xae\xb1"),
                            juce::String::fromUTF8 ("\xe3\x81\xb8\xe3\x82\x84\xef\xbc\x9a\xe9\x8c\xb2\xe9\x9f\xb3\xe3\x82\xb9\xe3\x82\xbf\xe3\x82\xb8\xe3\x82\xaa"),
                            juce::String::fromUTF8 ("\xe3\x81\xb8\xe3\x82\x84\xef\xbc\x9a\xe3\x83\xa9\xe3\x82\xa4\xe3\x83\x96\xe3\x83\x8f\xe3\x82\xa6\xe3\x82\xb9"),
                            juce::String::fromUTF8 ("\xe3\x81\xb8\xe3\x82\x84\xef\xbc\x9a\xe3\x82\xb3\xe3\x83\xb3\xe3\x82\xb5\xe3\x83\xbc\xe3\x83\x88\xe3\x83\x9b\xe3\x83\xbc\xe3\x83\xab"),
                            juce::String::fromUTF8 ("\xe3\x81\xb8\xe3\x82\x84\xef\xbc\x9a\xe3\x83\x97\xe3\x83\xac\xe3\x83\xbc\xe3\x83\x88") }, 0));

    // delay: tempo sync + time + feedback + feedback highcut + manual BPM (host BPM wins)
    layout.add (std::make_unique<C>(pid ("dly_sync"), "Delay Sync",
        juce::StringArray { juce::String::fromUTF8 ("\x6d\x73\xe6\x8c\x87\xe5\xae\x9a"),
                            "1/4",
                            "1/8",
                            juce::String::fromUTF8 ("\xe4\xbb\x98\xe7\x82\xb9\x31\x2f\x38"),
                            juce::String::fromUTF8 ("\x31\x2f\x38\xe4\xb8\x89\xe9\x80\xa3"),
                            "1/16",
                            juce::String::fromUTF8 ("\xe4\xbb\x98\xe7\x82\xb9\x31\x2f\x34") }, 0));
    layout.add (std::make_unique<P>(pid ("dly_ms"),  "Delay Time",  R (60.0f, 900.0f, 1.0f),  340.0f, unit ("ms")));
    layout.add (std::make_unique<P>(pid ("dly_fb"),  "Delay FB",    R (0.0f, 90.0f, 1.0f),     28.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("dly_hc"),  "Delay HiCut", freqRange (1000.0f, 12000.0f), 5000.0f, unit ("Hz")));
    layout.add (std::make_unique<P>(pid ("bpm"),     "BPM",         R (50.0f, 300.0f, 1.0f),  120.0f, A()));

    // auto-duck: lower delay/reverb wet while the vocal is present
    layout.add (std::make_unique<P>(pid ("duck"),    "Ducking",     R (0.0f, 100.0f, 1.0f),     0.0f, unit ("%")));

    // megaphone / distortion
    layout.add (std::make_unique<C>(pid ("mega_type"), "Mega Type",
        juce::StringArray { juce::String::fromUTF8 ("\xe6\x8b\xa1\xe5\xa3\xb0\xe5\x99\xa8"),
                            juce::String::fromUTF8 ("\xe3\x83\xa9\xe3\x82\xb8\xe3\x82\xaa"),
                            juce::String::fromUTF8 ("\xe3\x83\xad\xe3\x83\xbc\xe3\x83\x95\xe3\x82\xa1\xe3\x82\xa4") }, 0));
    layout.add (std::make_unique<P>(pid ("mega_amt"), "Mega Amount", R (0.0f, 100.0f, 1.0f),    0.0f, unit ("%")));

    // chorus
    layout.add (std::make_unique<P>(pid ("cho_amt"),  "Chorus",      R (0.0f, 100.0f, 1.0f),    0.0f, unit ("%")));

    // robot voice (ring mod)
    layout.add (std::make_unique<P>(pid ("robo_freq"), "Robot Freq", freqRange (20.0f, 800.0f), 80.0f, unit ("Hz")));
    layout.add (std::make_unique<P>(pid ("robo_mix"),  "Robot Mix",  R (0.0f, 100.0f, 1.0f),    0.0f, unit ("%")));

    // F6-style manual bands: per-band Q (default keeps the old fixed 2.5 sound)
    layout.add (std::make_unique<P>(pid ("seq_q1"), "SEQ Q 1", R (0.5f, 8.0f, 0.1f), 2.5f, A()));
    layout.add (std::make_unique<P>(pid ("seq_q2"), "SEQ Q 2", R (0.5f, 8.0f, 0.1f), 2.5f, A()));
    layout.add (std::make_unique<P>(pid ("seq_q3"), "SEQ Q 3", R (0.5f, 8.0f, 0.1f), 2.5f, A()));

    // ---- v3.0「つぶさない」（音量が上がっても潰れないモード）------------------
    // 既定は OFF。ONにしたときだけ音が変わる（上げただけでは今までどおり）。
    layout.add (std::make_unique<juce::AudioParameterBool>(
        pid ("crush_on"), "Crush Guard", false));

    // ---- v3.0 モジュールのON/OFF（8個）----------------------------------------
    // 「De-noiseだけ使いたいのに他がかかる」への答え。**既定はすべてON**なので、
    // 上げただけでは音は一切変わらない。切ったところだけ素通しになる。
    // 自動化にも載る（ホストのオートメーションで曲中に切り替えられる）。
    for (int m = 0; m < gz::ModuleChain::Count; ++m)
        layout.add (std::make_unique<juce::AudioParameterBool>(
            pid (gz::ModuleChain::paramId (m)), gz::ModuleChain::paramName (m), true));

    // ---- v3.0-c 順番の分岐（案C）------------------------------------------------
    // 「起動順を選べるように」への答え。ただし8つを自由に並べ替えるのではなく、
    // **実際に要望が出る分岐だけ**を用意する。
    //
    //  なぜ自由な並べ替えにしないか:
    //   8つのうち3つ（おそうじ・音量そろえ・音色づくり）は、いまのコードで
    //   1か所にまとまっていない。しかもそれぞれ理由があって分かれている
    //   （例: 音量キープがサ行おさえの後にあるのは、サ行を削った後の音量で
    //    合わせないと「サ行のせいで音量が下がる」動きになるから）。
    //   1か所にまとめた瞬間、**いま保存してある設定の音が全部変わる**。
    //   それは受け入れられないので、分岐だけを足す形にした。
    //
    //  ★どれも既定は false ＝ いままでと**1サンプルも変わらない**。
    //    選んだ人だけ順番が変わる。（dsp_order がそれを毎回確かめている）
    layout.add (std::make_unique<juce::AudioParameterBool>(
        pid ("ord_deess"), "Order: De-Ess Before Comp", false));
    layout.add (std::make_unique<juce::AudioParameterBool>(
        pid ("ord_eq"),    "Order: Shape After Comp",   false));
    layout.add (std::make_unique<juce::AudioParameterBool>(
        pid ("ord_space"), "Order: Space Before Character", false));

    // v3.0-c 互換スイッチ。
    //  ON にすると、サビリフト/エモの検出を**キャラ声がONのときだけ**行う
    //  v2.12.0 以前の動きに戻る。既定は OFF（＝直った動き）だが、
    //  古いプロジェクトを開いたときは自動で ON になる（setStateInformation）。
    layout.add (std::make_unique<juce::AudioParameterBool>(
        pid ("lift_legacy"), "Legacy: Lift Needs Character", false));

    // ---- v4.4.0/v4.5.0 Argon Velvet Engine (母音感応2次倍音・声芯フォーカス・シルク空気感・モノラル互換バイノーラルHalo) ----
    // 既定値は 0% ＝ 既存のプリセットや回帰検査はビット単位で完全に同じ音を保つ。
    // 2D Voice Gravity Orb や Argon Target・自動設定を動かしたときに滑らかに働く。
    layout.add (std::make_unique<P>(pid ("argon_velvet"), "Argon Velvet",   R (0.0f, 100.0f, 1.0f), 0.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("argon_silk"),   "Argon Silk Air", R (0.0f, 100.0f, 1.0f), 0.0f, unit ("%")));
    layout.add (std::make_unique<P>(pid ("argon_halo"),   "Argon 3D Halo",  R (0.0f, 100.0f, 1.0f), 0.0f, unit ("%")));
    // 既存パラメーターの順序と AU オートメーションを保つため末尾に追加し、
    // 新規パラメーターだけ版ヒントを上げる（既存は 1 のまま）。
    layout.add (std::make_unique<P>(juce::ParameterID { "argon_focus", 2 },
                                  "Argon Focus", R (0.0f, 100.0f, 1.0f), 0.0f, unit ("%")));

    return layout;
}

//==============================================================================
// v3.0-c 分岐3「ひろがりを キャラ声の前へ」用に、キャラ声を関数へ出した。
//
//  ここは他の2つ（ととのえ／サ行おさえ）と事情が違う。
//  キャラ声は **2つの仕事**を持っている:
//    ・音を変える  … ロボ声・メガホン
//    ・音を測る    … エモ（ロングトーン）・サビリフト（サビ検出）
//  そして**ひろがりは「測った結果」だけを使う**（残響と広がりの送り量に掛ける）。
//
//  だから順番を入れ替えるときは、丸ごと後ろに回すのではなく
//  「測る所だけ先に済ませ、音を変える所を後ろに回す」のが正しい。
//  そうしないと、ひろがりが 0 を読んでサビリフトが効かなくなる。
//
//  doFx / doDetect の両方が true のときは、切り出す前と**1行も変わらない**。
//  （dsp_order [1] が既定の bit 一致を毎回確かめている）
//==============================================================================
void VocalGzzioProcessor::applyChara (juce::AudioBuffer<float>& buffer, bool doFx, bool doDetect)
{
    const int numCh      = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();

    // ===== モジュール7「キャラ声」（ロボ声・メガホン・エモ・サビリフト）=====
    // v3.0-b ひろがりと同じ。OFF なら丸ごと飛ばす。
    const bool charaRun = ! mods.isOff (gz::ModuleChain::Chara);
    if (doFx && charaRun) mods.save (gz::ModuleChain::Chara, buffer);

    // ---- v1.4.0 character FX: robot voice (ring mod) then megaphone ----
    if (doFx && charaRun)
    {
        const bool  roboOn = apvts.getRawParameterValue ("robo_on")->load() > 0.5f;
        const float roboM  = roboOn ? apvts.getRawParameterValue ("robo_mix")->load() * 0.01f : 0.0f;
        if (roboM > 0.001f)
        {
            const float f   = apvts.getRawParameterValue ("robo_freq")->load();
            const float inc = juce::MathConstants<float>::twoPi * f / (float) currentSampleRate;
            for (int n = 0; n < numSamples; ++n)
            {
                const float s = std::sin (roboPhase);
                roboPhase += inc;
                if (roboPhase > juce::MathConstants<float>::twoPi)
                    roboPhase -= juce::MathConstants<float>::twoPi;
                for (int ch = 0; ch < numCh; ++ch)
                {
                    const float x = buffer.getSample (ch, n);
                    buffer.setSample (ch, n, x * (1.0f - roboM) + x * s * roboM);
                }
            }
        }

        const bool  megaOn = apvts.getRawParameterValue ("mega_on")->load() > 0.5f;
        const float megaA  = megaOn ? apvts.getRawParameterValue ("mega_amt")->load() * 0.01f : 0.0f;
        if (megaA > 0.001f)
        {
            const int type = (int) apvts.getRawParameterValue ("mega_type")->load();
            scratch.makeCopyOf (buffer, true);
            juce::dsp::AudioBlock<float> mb (scratch);
            juce::dsp::ProcessContextReplacing<float> mc (mb);
            megaHP.process (mc);
            megaPeak.process (mc);
            megaLP.process (mc);

            const float mk   = 1.0f + megaA * (type == 1 ? 6.0f : 11.0f);   // radio drives softer
            const float qLev = type == 2 ? std::pow (2.0f, 9.0f - megaA * 6.0f) : 0.0f;   // lo-fi crush

            for (int ch = 0; ch < numCh; ++ch)
            {
                auto* w = buffer.getWritePointer (ch);
                auto* m = scratch.getReadPointer (juce::jmin (ch, scratch.getNumChannels() - 1));
                for (int n = 0; n < numSamples; ++n)
                {
                    float y = std::tanh (m[n] * mk) * 0.7f;
                    if (qLev > 0.0f)
                        y = std::round (y * qLev) / qLev;
                    w[n] = w[n] * (1.0f - megaA) + y * megaA;
                }
            }
        }
    }

    // ---- v2.0.0 エモ(ロングトーン検出) & サビリフト(サビ自動検出) ----
    // どちらも「検出だけ」をここで行い、後段の空間系(ひろがり・かさね・やまびこ・
    // ひびき)の送り量に係数として掛ける。音の経路そのものは一切変えないので、
    // 0%なら従来と完全に同じ音。遅延も増えない。
    // v3.0-c ★ここは `if (charaRun)` の中にあった。つまり
    //  **「キャラ声」を切ると、サビリフトが残響に効かなくなっていた。**
    //  サビリフトは「サビを見つけて残響を少し増やす」機能で、ロボ声やメガホンとは
    //  何の関係もない。キャラ声を使わない人ほど、切ったまま気づかない。
    //
    //  直したが、直した時点で**キャラ声を切っている人の音は変わる**（サビで残響が
    //  増えるようになる）。そこで、
    //   ・新しく置いたときは **直った動き**（既定）
    //   ・**v2.12.0 以前に保存されたプロジェクトを開いたときは、昔の動きのまま**
    //     （setStateInformation が ver<3 を見て lift_legacy を立てる）
    //   ・手で戻すスイッチも用意する（lift_legacy）
    //  としてある。「更新したら昔の曲の音が変わった」は起こさない。
    //
    //  ★検出を呼ぶ位置は1行も動かしていない（キャラ声の処理のあと・渡しの前）。
    //   ここを動かすと charaRun が true のときの音まで変わってしまう。
    const bool liftLegacy = apvts.getRawParameterValue ("lift_legacy")->load() > 0.5f;
    float& emoBloomNow = emoBloomNowV;   // v3.0-c 受け渡し用のメンバー（中身は同じ）
    float& liftNow     = liftNowV;
    if (doDetect) { emoBloomNow = 0.0f; liftNow = 0.0f; }
    if (doDetect && (charaRun || ! liftLegacy))
    {
        const float emoAmt  = apvts.getRawParameterValue ("emo_amt")->load()  * 0.01f;
        const float liftAmt = apvts.getRawParameterValue ("lift_amt")->load() * 0.01f;
        const float blockSec = (float) numSamples / (float) currentSampleRate;

        // ブロックRMS (処理後の歌声。空間系に入る直前のレベル)
        float sumSq = 0.0f;
        {
            const float* q = buffer.getReadPointer (0);
            for (int n = 0; n < numSamples; ++n) sumSq += q[n] * q[n];
        }
        const float rmsDb = 10.0f * std::log10 (juce::jmax (sumSq / (float) juce::jmax (1, numSamples), 1.0e-12f));

        if (emoAmt > 0.001f)
        {
            // 歌が -35dB より強いまま続いた時間を数える。0.35秒を超えたあたりから
            // 「ロングトーン」とみなして開き始め、1.2秒で全開。途切れたら素早く閉じる。
            if (rmsDb > -35.0f) emoHoldSec = juce::jmin (emoHoldSec + blockSec, 60.0f);   // v5.1.3 長時間でも飽和しない上限
            else                emoHoldSec  = 0.0f;
            const float t = juce::jlimit (0.0f, 1.0f, (emoHoldSec - 0.35f) / 0.85f);
            const float target = t * t * (3.0f - 2.0f * t) * emoAmt;        // smoothstep
            const float a = 1.0f - std::exp (-blockSec / (target > emoBloom ? 0.45f : 0.18f));
            emoBloom += (target - emoBloom) * a;
        }
        else { emoBloom = 0.0f; emoHoldSec = 0.0f; }
        emoBloomNow = emoBloom;

        if (liftAmt > 0.001f)
        {
            // 速い平均(1.2s)が遅い平均(8s)を約2.5dB上回る=サビ。ゆっくり持ち上げ、
            // Aメロに戻ったら少し早めに戻す。閾値付近のばたつきはsmoothstepで吸収。
            const float aF = 1.0f - std::exp (-blockSec / 1.2f);
            const float aS = 1.0f - std::exp (-blockSec / 8.0f);
            const bool v690Lift = (legacyVersionId.load (std::memory_order_relaxed) == 0
                                   || ! legacyEcoGate.load (std::memory_order_relaxed)
                                   || legacyVersionEra.load (std::memory_order_relaxed) >= 690)
                               && ! selfTestRunning.load (std::memory_order_relaxed);
            const float liftMinDb = v690Lift ? -43.0f : -55.0f;
            if (rmsDb > liftMinDb)   // 無音・部屋暗騒音は学習しない(曲間で基準が下がり切るのを防ぐ)
            {
                if (v690Lift && ! liftPrimed)
                {
                    liftFastDb = juce::jmax (liftFastDb, liftMinDb);
                    liftSlowDb = juce::jmax (liftSlowDb, liftMinDb);
                    liftPrimed = true;
                }
                liftFastDb += (rmsDb - liftFastDb) * aF;
                liftSlowDb += (rmsDb - liftSlowDb) * aS;
            }
            const float over = liftFastDb - liftSlowDb - 1.0f;               // dB
            const float t = juce::jlimit (0.0f, 1.0f, over / 3.0f);
            const float target = t * t * (3.0f - 2.0f * t) * liftAmt;
            const float a = 1.0f - std::exp (-blockSec / (target > liftVal ? 1.5f : 0.6f));
            liftVal += (target - liftVal) * a;
        }
        else { liftVal = 0.0f; liftFastDb = liftSlowDb = -60.0f; liftPrimed = false; }
        liftNow = liftVal;
        liftUI.store (liftNow);
    }

    if (doFx && charaRun) mods.restore (gz::ModuleChain::Chara, buffer);
    // ===== モジュール7「キャラ声」ここまで =====
}

//==============================================================================
// v3.0-c 順番の分岐（案C）用に、2つのモジュールを関数へ出した。
//
//  ここに出したのは「呼ぶ場所を2択にしたい」からで、中身は**1行も変えていない**。
//  切り出しても既定の音が変わらないことは dsp_order が毎回確かめる。
//
//  出せた理由: どちらの区間も、使っているものがすべてプロセッサの持ち物で、
//  processBlock の途中で作られた一時変数に依存していなかった。
//  （「ひろがり」は liftNow / emoBloomNow というキャラ声の中で計算される値に
//    依存しているので、そのままでは前に出せなかった。v3.0-c 第8歩で、
//    キャラ声を「測る所」と「音を変える所」に分けて解いた。上の applyChara 参照）
//==============================================================================
void VocalGzzioProcessor::applyTotonoe (juce::AudioBuffer<float>& buffer)
{
    const int numCh      = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();
    juce::dsp::AudioBlock<float> block (buffer);
    juce::dsp::ProcessContextReplacing<float> ctx (block);
    juce::ignoreUnused (numCh);

    // ---- subtractive EQ (v8.2.0: lowcut <= 20.5Hz のときは強制ローカットを完全バイパスし20Hz以下の超低域まで100%フラット保持) ----
    if (apvts.getRawParameterValue ("lowcut")->load() > 20.5f)
        hpf.process (ctx);
    mud.process (ctx);
    if (mud2On) mud2.process (ctx);   // v3.1 弾き語りだけ。胴鳴り 220Hz の2点目
    harsh.process (ctx);

    const int eraNow = (legacyEcoGate.load (std::memory_order_relaxed) && legacyVersionId.load (std::memory_order_relaxed) > 0)
                           ? legacyVersionEra.load (std::memory_order_relaxed) : 690;

    // ---- v2.4.0 なめらか(動的レゾナンス抑制) ----
    // 「こもり」「キンキン」(固定EQ)のあと・コンプの前。コンプより前に刺さりを
    // 削っておかないと、コンプが刺さりごと持ち上げてしまうため。ゼロ遅延。
    const float resAmt = (eraNow >= 240)
                       ? apvts.getRawParameterValue ("res_amt")->load() * 0.01f : 0.0f;
    resTamer.setAmount (resAmt);
    if (resAmt > 0.001f)
    {
        resTamer.process (buffer.getWritePointer (0),
                          numCh > 1 ? buffer.getWritePointer (1) : nullptr,
                          numSamples);
        meterRes.store (resTamer.lastMaxCutDb());
    }
    else if (meterRes.load() != 0.0f)
        meterRes.store (0.0f);

    // ---- v3.1「ピックおさえ」(アコギだけ) ----
    //  置き場所は なめらか の直後・コンプの前。なめらか と同じ理由で、
    //  頭を先に整えておかないとコンプが頭ごと持ち上げて余計に暴れる。
    //
    //  作り: 速い包絡(0.5ms) ÷ 遅い包絡(30ms) の比を見る。
    //   ・比が 1.4倍(約+3dB)を超えたら「いつもより飛び出した頭」
    //   ・2.8倍(約+9dB)で下げ量いっぱい
    //   ・下げるのは 1ms、戻すのは 60ms（下げ遅れは頭を素通しさせるので速く、
    //     戻しは音がしゃくり上がって聞こえないようゆっくり）
    //  ★先読みはしない。だから頭のいちばん先の数百usはすり抜ける。
    //   そこは意図どおりで、全部潰すと「弾いた感じ」が消える。
    //  ★dB へ直す log は使わない。1サンプルに2回 log10 を呼ぶと
    //   ここだけで無視できない負荷になるので、比のまま線で扱う。
    const float pickAmt = (srcPickOk && eraNow >= 310)
                        ? apvts.getRawParameterValue ("pick_amt")->load() * 0.01f : 0.0f;
    if (pickAmt > 0.001f)
    {
        const float minG = juce::Decibels::decibelsToGain (-9.0f * pickAmt);  // ブロックに1回
        float* L = buffer.getWritePointer (0);
        float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
        float peak = 0.0f;
        for (int n = 0; n < numSamples; ++n)
        {
            const float x = juce::jmax (std::abs (L[n]), R != nullptr ? std::abs (R[n]) : 0.0f);
            pickFast += (x > pickFast ? pickFastAtk : pickFastRel) * (x - pickFast);
            pickSlow += (x > pickSlow ? pickSlowAtk : pickSlowRel) * (x - pickSlow);

            //  (a)「いま頭か」… 速い包絡が遅い包絡の 1.41倍(+3dB)〜2.82倍(+9dB)
            const float ratio = pickFast / (pickSlow + 1.0e-9f);
            const float t = juce::jlimit (0.0f, 1.0f, (ratio - 1.41f) / (2.82f - 1.41f));

            //  (b)「その頭はいつもより大きいか」… ゆっくりした基準からの飛び出し。
            //   ★これが「そろえ」の本体。(a) だけだと強い頭も弱い頭も同じだけ下がる。
            //   基準は最近の頭の大きさ。無音で 0 へ落ちないよう、音があるときだけ動かす。
            if (pickFast > 1.0e-4f)                        // 約 -80dBFS 以上
            {
                if (! pickRefPrimed) { pickRef = pickFast; pickRefPrimed = true; }
                else pickRef += (pickFast > pickRef ? pickRefUp : pickRefDn) * (pickFast - pickRef);
            }
            const float over = pickFast / (pickRef + 1.0e-9f);
            //  基準どおり(1.0)で 0.4、2倍(+6dB)で 1.0。弱い頭は浅く、強い頭は深く。
            const float lvl = juce::jlimit (0.0f, 1.0f, (over - 1.0f));
            const float depth = t * (0.40f + 0.60f * lvl);

            const float target = 1.0f - depth * (1.0f - minG);
            const float c = (target < pickGain) ? pickDownCoef : pickUpCoef;
            pickGain += c * (target - pickGain);

            L[n] *= pickGain;
            if (R != nullptr) R[n] *= pickGain;
            peak = juce::jmax (peak, 1.0f - pickGain);
        }
        pickMeter.store (juce::jlimit (0.0f, 1.0f, peak * 2.5f));
    }
    else
    {
        //  0% のときは1サンプルも触らない。包絡だけ静かに戻しておく
        //  （次に上げた瞬間に古い値で暴れないように）。
        pickGain = 1.0f;
        pickFast *= 0.5f; pickSlow *= 0.5f;
        if (pickMeter.load() != 0.0f) pickMeter.store (0.0f);
    }
}

void VocalGzzioProcessor::applyDeEsser (juce::AudioBuffer<float>& buffer)
{
    const int numCh      = buffer.getNumChannels();
    const int numSamples = buffer.getNumSamples();

    // ---- de-esser (split-band style: detect >5.2k, duck a 6.5k high shelf) ----
    const float amount = apvts.getRawParameterValue ("deess")->load() * 0.01f;
    const bool  dsOn   = apvts.getRawParameterValue ("ds_on")->load() > 0.5f;
    if (amount > 0.001f && dsOn)
    {
        const int eraDs = (legacyEcoGate.load (std::memory_order_relaxed) && legacyVersionId.load (std::memory_order_relaxed) > 0)
                              ? legacyVersionEra.load (std::memory_order_relaxed) : 690;
        const bool useAirGuard = (eraDs >= 600) && carbonEngineOn.load (std::memory_order_relaxed)
                              && (dsDetect2Hz <= 0.0f)
                              && (dsAirPreScratch.getNumSamples() >= numSamples)
                              && (dsAirPreScratch.getNumChannels() >= juce::jmin (2, numCh));
        if (useAirGuard)
        {
            dsAirPreScratch.copyFrom (0, 0, buffer, 0, 0, numSamples);
            if (numCh > 1)
                dsAirPreScratch.copyFrom (1, 0, buffer, 1, 0, numSamples);
        }

        scratch.makeCopyOf (buffer, true);
        juce::dsp::AudioBlock<float> sblock (scratch);
        juce::dsp::ProcessContextReplacing<float> sctx (sblock);
        deessDetectHP.process (sctx);   // detector band

        // envelope of sibilant band (block-wise per sample)
        const float thr = juce::Decibels::decibelsToGain (-30.0f + (1.0f - amount) * 12.0f);
        const float maxCutDb = 12.0f * amount + 4.0f;   // up to ~16 dB

        auto* sL = scratch.getReadPointer (0);
        auto* sR = scratch.getReadPointer (juce::jmin (1, scratch.getNumChannels() - 1));
        auto* bL = buffer.getWritePointer (0);
        auto* bR = numCh > 1 ? buffer.getWritePointer (1) : nullptr;

        for (int n = 0; n < numSamples; ++n)
        {
            const float det = juce::jmax (std::abs (sL[n]), std::abs (sR[n]));
            dsEnv += (det > dsEnv ? dsEnvAtk : dsEnvRel) * (det - dsEnv);

            const float bb = juce::jmax (std::abs (bL[n]),
                                         bR != nullptr ? std::abs (bR[n]) : 0.0f);
            dsBroadEnv += (bb > dsBroadEnv ? dsBbAtk : dsBbRel) * (bb - dsBroadEnv);
            const float thrEff = juce::jmax (thr, dsBroadEnv * 0.30f);

            float wantDb = 0.0f;
            if (dsEnv > thrEff)
                wantDb = juce::jlimit (0.0f, maxCutDb,
                                       20.0f * std::log10 (dsEnv / thrEff) * 1.5f);
            dsCurrentReduction += 0.02f * (wantDb - dsCurrentReduction);

            if ((n & 31) == 0)
            {
                const auto co = ACoefs::makeHighShelf (currentSampleRate, dsShelfHzNow, 0.8f,
                                    juce::Decibels::decibelsToGain (-dsCurrentReduction));
                *dsShelfL.coefficients = co;
                *dsShelfR.coefficients = co;
            }
            bL[n] = dsShelfL.processSample (bL[n]);
            if (bR) bR[n] = dsShelfR.processSample (bR[n]);
        }

        if (useAirGuard)
        {
            carbonAirDeEss.restoreTopAirBlock (
                dsAirPreScratch.getReadPointer (0),
                numCh > 1 ? dsAirPreScratch.getReadPointer (1) : nullptr,
                bL, bR, numSamples, -dsCurrentReduction);
        }
        meterDS.store (juce::jlimit (0.0f, 1.0f, dsCurrentReduction / 16.0f));
    }
    else
    {
        dsCurrentReduction = 0.0f;
        meterDS.store (0.0f);
    }

    // ---- v3.1 2点目のサ行おさえ（弾き語りのフレット/ピックの音）----
    //  dsDetect2Hz == 0 の使いかた（うた・しゃべり・アコギだけ）では
    //  この中へ一度も入らない ＝ 今までと1サンプルも変わらない。
    if (dsDetect2Hz > 1.0f && amount > 0.001f && dsOn)
    {
        scratch2.makeCopyOf (buffer, true);
        juce::dsp::AudioBlock<float> s2block (scratch2);
        juce::dsp::ProcessContextReplacing<float> s2ctx (s2block);
        deessDetectBP2.process (s2ctx);      // 3kHz 前後だけを取り出す

        //  しきい値は1点目と同じ考え方（絶対値と、全体包絡の割合の大きい方）。
        //  下げ量は1点目の半分まで。フレットの音はサ行ほど耳につかないので、
        //  同じだけ下げると今度は「ギターが引っ込んだ」と聞こえる。
        const float thr      = juce::Decibels::decibelsToGain (-30.0f + (1.0f - amount) * 12.0f);
        const float maxCutDb = (12.0f * amount + 4.0f) * 0.5f;

        auto* sL = scratch2.getReadPointer (0);
        auto* sR = scratch2.getReadPointer (juce::jmin (1, scratch2.getNumChannels() - 1));
        auto* bL = buffer.getWritePointer (0);
        auto* bR = numCh > 1 ? buffer.getWritePointer (1) : nullptr;

        for (int n = 0; n < numSamples; ++n)
        {
            const float det = juce::jmax (std::abs (sL[n]), std::abs (sR[n]));
            dsEnv2 += (det > dsEnv2 ? dsEnvAtk : dsEnvRel) * (det - dsEnv2);

            //  全体包絡(dsBroadEnv)は1点目が同じブロックで更新済み。ここでは
            //  読むだけにして二重に進めない（進めると時定数が実質2倍速になる）。
            const float thrEff = juce::jmax (thr, dsBroadEnv * 0.30f);

            float wantDb = 0.0f;
            if (dsEnv2 > thrEff)
                wantDb = juce::jlimit (0.0f, maxCutDb,
                                       20.0f * std::log10 (dsEnv2 / thrEff) * 1.5f);
            dsCurrentReduction2 += 0.02f * (wantDb - dsCurrentReduction2);

            if ((n & 31) == 0)
            {
                const auto co = ACoefs::makePeakFilter (currentSampleRate, dsDipHzNow, dsDipQNow,
                                    juce::Decibels::decibelsToGain (-dsCurrentReduction2));
                *dsDipL.coefficients = co;
                *dsDipR.coefficients = co;
            }
            bL[n] = dsDipL.processSample (bL[n]);
            if (bR) bR[n] = dsDipR.processSample (bR[n]);
        }
        //  画面のメーターは1点目と2点目の大きい方（「いまサ行を抑えている」の表示）
        meterDS.store (juce::jlimit (0.0f, 1.0f,
                        juce::jmax (dsCurrentReduction, dsCurrentReduction2 * 2.0f) / 16.0f));
    }
    else
        dsCurrentReduction2 *= 0.9f;
}

//==============================================================================
void VocalGzzioProcessor::drainPendingAudioResetLocked() noexcept
{
    const std::uint32_t m = pendingAudioResetMask.exchange (0u, std::memory_order_acq_rel);
    if (m == 0u)
        return;
    if ((m & kPendingResetExtended) != 0u)
    {
        syncroomEngine.reset();
        bnClimaxEngine.reset();
    }
    if ((m & kPendingResetReverb) != 0u)
    {
        resetReverbState();
    }
}

void VocalGzzioProcessor::requestOrRunAudioReset (std::uint32_t mask) noexcept
{
    pendingAudioResetMask.fetch_or (mask, std::memory_order_acq_rel);
    const juce::SpinLock::ScopedTryLockType tl (dspProcessSpinLock);
    if (tl.isLocked())
        drainPendingAudioResetLocked();
}

void VocalGzzioProcessor::resetReverbState() noexcept
{
    reverb.reset();
    if (heyaReady.load()) heyaRev.reset();
    revHPF.reset(); revLPF.reset();
    for (auto* ring : { &preBufL, &preBufR, &springBufL, &springBufR, &shimBufL, &shimBufR })
        std::fill (ring->begin(), ring->end(), 0.0f);
    preWrite = springW = shimW = 0;
    springLpL = springLpR = shimPhase = 0.0f;
    shimLpL = shimLpR = shimHpL = shimHpR = 0.0f;
    shimFb.clear();
    revBypassGain = 0.0f;
    revWasRunning = false;
}

void VocalGzzioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;

    // v4.0.0 へや: **いつも用意する**（約9MB・約180ms）。
    // ------------------------------------------------------------------
    // もとは「初めて選ばれたときだけ用意する」倹約版だった。
    // が、用意はメッセージスレッド(handleAsyncUpdate)まかせで、
    // それが走らなければ heyaReady は false のまま。
    // その間は従来のタンク式が鳴るので、**部屋を選んでも音が変わらない**
    // ように見える（＝機能が丸ごと死んでいるのと同じ）。
    // 起動時に180ms払うほうが、静かに効かないより百倍まし。
    // v5.5.0 へや（空間IRゼロ遅延コンボリューション）:
    // プロセス内サンプルレート別キャッシュにより、初回 prepareToPlay で全6部屋のスペクトルを事前構築し、
    // 2回目以降は <1ms のメモリ複写のみで全6部屋が即応状態になる。
    // これにより再生中・配信中のライブ部屋切替・プリセット切替でもストール(0ms)・RTヒープ確保(0回)を保証する。
    const int safeBlock = juce::jmax (samplesPerBlock * 2, 8192);
    preparedBlockSize   = safeBlock;
    dawHealthInSplit    = false;
    pendingAudioResetMask.store (0u, std::memory_order_relaxed);
    dawHealth.prepare (sampleRate, samplesPerBlock);
    paramCacheSr = 0.0; // prepareToPlay 後に静的フィルタ係数を確実に再計算する
    heyaRev.prepare (sampleRate, samplesPerBlock, false);
    heyaReady.store (true);

    // ---- v1.8.0 voice changer + unison ----
    const int initWinOrd = gz::VoiceShifter::windowOrderForLatencyMode (sampleRate, pitchLatMode.load (std::memory_order_relaxed));
    const int initUnOrd  = std::max (initWinOrd, gz::VoiceShifter::windowOrderForLatencyMode (sampleRate, 1));
    // v5.5.0 小バッファ(32/64samples)・96kHz対策:
    // heyaRev(位相0.000)・vcSh L/R(位相0.333・左右完全同位相)・multiHarmSh(位相0.667)の
    // ホップ境界を3等分スタッガリングし、同一コールバック内で複数FFTエンジンが同時発火するのを防ぐ。
    for (auto& s : vcSh)
    {
        s.prepare (sampleRate);
        s.setHopPhaseRatio (0.333f);
        s.setWindow (initWinOrd);
    }
    for (auto& s : unSh) { s.prepare (sampleRate); s.setWindow (initUnOrd); }
    multiHarmSh.prepare (sampleRate);
    multiHarmSh.setHopPhaseRatio (0.667f);
    multiHarmSh.setWindow (initUnOrd);
    multiHarmWasRunning = false;
    for (int v = 0; v < 4; ++v)
        multiHarmOut[v].assign ((size_t) safeBlock, 0.0f);
    for (auto& s : tdSh) s.prepare (sampleRate);   // v5.1.4 ピッチ補正専用の超低遅延エンジン(4サンプル=0.08ms)
    tdWasActive = false;
    vcDualMonoSync = true;
    tdBodyLp[0] = tdBodyLp[1] = 0.0f;
    // v2.12.0 無声ガード(§6-3): 本人の声(ボイス変換・ピッチ補正)は子音を素通し、
    // ユニゾン/ハモリの分身は子音を黙らせる(4人分の「サッ」が重ならないように)。
    for (auto& s : vcSh) s.setUnvoicedGuard (1);
    for (auto& s : unSh) s.setUnvoicedGuard (2);
    for (int ch = 0; ch < 2; ++ch)
    {
        vcNatHp[ch].reset();
        vcNatBody[ch].reset();
        vcNatDeHarsh[ch].reset();
    }
    vcNatLastPitch = -999.0f;
    vcNatLastForm  = -999.0f;
    vcNatLastSr    = sampleRate;
    for (float& hs : jnHeldSemi) hs = 0.0f;
    jnPedalMidi = 60.0f;
    pitchDet.prepare (sampleRate);            // v1.9.0 auto-tune F0 detector
    pitchCorrection.reset();
    pitchWasTracking = false;
    atCorrection = 0.0f;
    atWetMix = 0.0f;
    vcWasActive = jnWasActive = false;
    vcMono.assign ((size_t) safeBlock, 0.0f);
    vcTmp .assign ((size_t) safeBlock, 0.0f);
    vcDry[0].assign ((size_t) safeBlock, 0.0f);   // v2.6.0 安全弁
    vcDry[1].assign ((size_t) safeBlock, 0.0f);
    {   // ensemble timing offsets per "member" (ms), clamped to the buffer
        const float ms[4] = { 11.0f, 17.0f, 24.0f, 31.0f };
        for (int v = 0; v < 4; ++v)
        {
            unDelaySmp[v] = juce::jlimit (1, 4095, (int) std::lround (ms[v] * 0.001 * sampleRate));
            unDelayW[v] = 0;
            std::fill (std::begin (unDelay[v]), std::end (unDelay[v]), 0.0f);
        }
    }
    // v2.6.0: 遅延の申告はこの関数の末尾で1回だけ行う(実行中は通知しない)。
    humKill.prepare (sampleRate);      // v2.6.0 ジー音
    consEnh.prepare (sampleRate);      // v2.6.0 ことば
    ornGuard.prepare (sampleRate);     // v2.7.0 こぶし

    juce::dsp::ProcessSpec spec;
    spec.sampleRate       = sampleRate;
    spec.maximumBlockSize = (juce::uint32) samplesPerBlock;
    spec.numChannels      = 2;

    hpf.prepare (spec); mud.prepare (spec); harsh.prepare (spec);
    mud2.prepare (spec);                                // v3.1 弾き語りの2点目
    *mud2.state = ACoefs::makePeakFilter (sampleRate, 220.0f, 1.3f, 1.0f);
    presence.prepare (spec); air.prepare (spec);
    ringL.prepare (spec); ringR.prepare (spec);          // v1.9.5 艶
    ringDet.prepare (spec); sibDet.prepare (spec);
    ringDet.coefficients = Coefficients::makeBandPass (sampleRate, 3000.0, 1.2f);
    sibDet .coefficients = Coefficients::makeBandPass (sampleRate, 7500.0, 0.9f);
    ringL.coefficients = ringR.coefficients = Coefficients::makePeakFilter (sampleRate, 3000.0, 1.4f, 1.0f);
    ringEnv = sibEnv = 0.0f; ringGainDb = 0.0f; ringApplied = -99.0f;
    deessDetectHP.prepare (spec);
    deessDetectBP2.prepare (spec);                      // v3.1 2点目の側鎖
    *deessDetectBP2.state = ACoefs::makeBandPass (sampleRate, 3000.0f, 1.1f);

    juce::dsp::ProcessSpec mono = spec; mono.numChannels = 1;
    dsShelfL.prepare (mono); dsShelfR.prepare (mono);
    dsDipL.prepare (mono);   dsDipR.prepare (mono);     // v3.1 2点目で下げる山
    //  ここで先に2次の係数を入れておく理由は dsShelf と同じ（音声側で確保しない）。
    dsDipL.coefficients = Coefficients::makePeakFilter (sampleRate, 3500.0, 1.2f, 1.0f);
    dsDipR.coefficients = Coefficients::makePeakFilter (sampleRate, 3500.0, 1.2f, 1.0f);
    onsetHissShelfL.prepare (mono); onsetHissShelfR.prepare (mono);
    onsetHissShelfL.coefficients = Coefficients::makeHighShelf (sampleRate, 5200.0, 0.707f, 1.0f);
    onsetHissShelfR.coefficients = Coefficients::makeHighShelf (sampleRate, 5200.0, 0.707f, 1.0f);
    dnOnsetHfSnr01 = 1.0f; onsetHissCutDb = 0.0f; onsetHissAppliedDb = -99.0f;
    upstreamMonitor.reset (sampleRate);
    dsEnv2 = 0.0f; dsCurrentReduction2 = 0.0f;
    // v2.8.0: ここで2次の係数を入れておく。入れておかないと、最初に音が来た
    // ときに次数が 1→2 に変わって Filter::reset() が1回だけメモリを確保する
    // (＝音声スレッドでの確保)。準備段階で済ませておけばゼロになる。
    dsShelfL.coefficients = Coefficients::makeHighShelf (sampleRate, 6500.0, 0.8f, 1.0f);
    dsShelfR.coefficients = Coefficients::makeHighShelf (sampleRate, 6500.0, 0.8f, 1.0f);
    for (int b = 0; b < seqBands; ++b) { seqPeakL[b].prepare (mono); seqPeakR[b].prepare (mono); seqDet[b].prepare (mono); }

    comp1.prepare (spec);
    comp2.prepare (spec);
    comp2.setAttack (25.0f);
    comp2.setRelease (250.0f);

    makeup.prepare (spec);
    makeup.setRampDurationSeconds (0.02);
    reverb.prepare (spec);

    const int maxCh = juce::jmax (2, getTotalNumInputChannels(), getTotalNumOutputChannels());
    dryBuffer.setSize (maxCh, safeBlock, false, false, true);
    scratch.setSize   (maxCh, safeBlock, false, false, true);
    scratch2.setSize  (maxCh, safeBlock, false, false, true);   // v3.1 2点目の側鎖
    // v3.0 モジュールの退避先。音声コールバックでは一切確保しないので、ここで取る。
    mods.prepare (sampleRate, safeBlock, maxCh);

    // gate constants (v8.3.0: -6dBヒステリシス＋90msホールドで境界の抜けたり戻ったりを根絶)
    gateEnvAtk      = 1.0f - std::exp (-1.0f / (0.004f * (float) sampleRate));
    gateEnvRel      = 1.0f - std::exp (-1.0f / (0.080f * (float) sampleRate));
    gateOpenCoef    = 1.0f - std::exp (-1.0f / (0.005f * (float) sampleRate));
    gateCloseCoef   = 1.0f - std::exp (-1.0f / (0.160f * (float) sampleRate));
    gateEnv = 0.0f; gateGain = 1.0f;
    gateOpenState   = false;
    gateHoldSamples = 0;
    gateHoldMax     = juce::jmax (1, (int) std::lround (0.090 * sampleRate));

    // ---- de-noise: LR4 crossovers @ 250 / 1200 / 5000 Hz ----
    for (auto* f : { &lrLP1, &lrHP1, &lrLP2, &lrHP2, &lrLP3, &lrHP3 })
    {
        f->prepare (spec);
        f->setType (juce::dsp::LinkwitzRileyFilterType::lowpass);
    }
    lrHP1.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
    lrHP2.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
    lrHP3.setType (juce::dsp::LinkwitzRileyFilterType::highpass);
    lrLP1.setCutoffFrequency (250.0f);  lrHP1.setCutoffFrequency (250.0f);
    lrLP2.setCutoffFrequency (1200.0f); lrHP2.setCutoffFrequency (1200.0f);
    lrLP3.setCutoffFrequency (5000.0f); lrHP3.setCutoffFrequency (5000.0f);
    for (auto* f : { &dnPhaseLow2, &dnPhaseLow3, &dnPhaseMid3 })
    {
        f->prepare (spec);
        f->setType (juce::dsp::LinkwitzRileyFilterType::allpass);
    }
    dnPhaseLow2.setCutoffFrequency (1200.0f);
    dnPhaseLow3.setCutoffFrequency (5000.0f);
    dnPhaseMid3.setCutoffFrequency (5000.0f);
    for (auto* f : { &dnDryPhase1, &dnDryPhase2, &dnDryPhase3 })
    {
        f->prepare (spec);
        f->setType (juce::dsp::LinkwitzRileyFilterType::allpass);
    }
    dnDryPhase1.setCutoffFrequency (250.0f);
    dnDryPhase2.setCutoffFrequency (1200.0f);
    dnDryPhase3.setCutoffFrequency (5000.0f);
    dnDryPhaseBuffer.setSize (maxCh, safeBlock, false, false, true);
    for (auto& b : bandBuf) b.setSize (maxCh, safeBlock, false, false, true);
    dnEnvAtk    = 1.0f - std::exp (-1.0f / (0.002f * (float) sampleRate));
    dnEnvRel    = 1.0f - std::exp (-1.0f / (0.060f * (float) sampleRate));
    dnOpenCoef  = 1.0f - std::exp (-1.0f / (0.003f * (float) sampleRate));
    dnCloseCoef = 1.0f - std::exp (-1.0f / (0.045f * (float) sampleRate));
    // v2.12.0 サフサフ対策(§6-1)
    dnFastOpen    = 1.0f - std::exp (-1.0f / (0.001f * (float) sampleRate));
    dnHoldSamples   = (int) (0.080 * sampleRate);
    dnVoiceHold     = 0;
    dnMid2VoiceHold = 0;
    dnHfVoiceHold   = 0;
    dnBootRefineFrames = 0;
    dnPostVoiceCoolSamples = 0;
    dnHfSustainCap     = 0;
    // v2.12.0 張り保護(§6-2)
    beltFastDb = -60.0f; beltSlowDb = -60.0f; beltNow = 0.0f; beltPrimed = false; beltPrimeHoldSamples = 0;
    // v3.0「つぶさない」の自動ヘッドルーム: 下げ20ms / 戻し1.5秒（ブロック単位）
    crushGuard = 0.0f; crushHeadDb = 0.0f; crushLastLinGain = 1.0f; crushMeterDb.store (0.0f);
    rideLastLinGain = 1.0f;
    micDistLastLinGain = 1.0f;
    crushHeadAtk = 1.0f - std::exp (-(float) samplesPerBlock / (0.020f * (float) sampleRate));
    crushHeadRel = 1.0f - std::exp (-(float) samplesPerBlock / (1.500f * (float) sampleRate));
    dsBroadEnv = 0.0f;
    dsBbAtk = 1.0f - std::exp (-1.0f / (0.010f * (float) sampleRate));
    dsBbRel = 1.0f - std::exp (-1.0f / (0.200f * (float) sampleRate));
    dnClassifier.prepare (sampleRate);
    dnInitialFollowCoef = 1.0f - std::exp (-1.0f / (0.35f * (float) sampleRate));
    dnLearnPeriodicFrames = 0;
    dnLearnStationaryFrames = 0;
    // v3.0 自動学びなおし
    dnRelearnCoef = 1.0f - std::exp (-1.0f / (2.0f * (float) sampleRate));   // τ≈2秒
    dnFallMax     = (int) (0.030 * sampleRate);
    for (auto& r : dnFallRun) r = 0;
    dnEnvSlowCoef = 1.0f - std::exp (-1.0f / (0.15f * (float) sampleRate));   // v3.1 さ行の頭
    dnEnvSlow3    = 0.0f;
    dnMed3Coef    = 1.0f - std::exp (-1.0f / (0.008f * (float) sampleRate));  // v6.9.0 8ms 対称平均
    dnBase3Coef   = 1.0f - std::exp (-1.0f / (0.180f * (float) sampleRate));  // v6.9.0 180ms 対称ベースライン
    dnMed3 = dnBase3 = 0.0f;
    dnBase3WarmSamples = 0;
    dnSoftOpen    = 1.0f - std::exp (-1.0f / (0.25f * (float) sampleRate));   // v3.1 そっと開ける(0.25秒)
    dnHfDuckCoef  = 1.0f - std::exp (-1.0f / (0.08f * (float) sampleRate));   // v3.1 高域抑えを下げる向き(0.08秒)

    // v3.1「ピックおさえ」の時定数
    pickFastAtk  = 1.0f - std::exp (-1.0f / (0.0005f * (float) sampleRate));  // 0.5ms
    pickFastRel  = 1.0f - std::exp (-1.0f / (0.020f  * (float) sampleRate));  // 20ms
    pickSlowAtk  = 1.0f - std::exp (-1.0f / (0.030f  * (float) sampleRate));  // 30ms
    pickSlowRel  = 1.0f - std::exp (-1.0f / (0.150f  * (float) sampleRate));  // 150ms
    pickDownCoef = 1.0f - std::exp (-1.0f / (0.001f  * (float) sampleRate));  // 下げる 1ms
    pickUpCoef   = 1.0f - std::exp (-1.0f / (0.060f  * (float) sampleRate));  // 戻す 60ms
    pickRefUp    = 1.0f - std::exp (-1.0f / (0.80f   * (float) sampleRate));  // 基準の上がり 0.8秒
    pickRefDn    = 1.0f - std::exp (-1.0f / (4.00f   * (float) sampleRate));  // 基準の下がり 4秒
    pickFast = pickSlow = 0.0f; pickGain = 1.0f; pickMeter.store (0.0f);
    pickRef = 0.0f; pickRefPrimed = false;
   #if VOCALGZZIO_TRIAL
    // 体験版のディップは「挿した瞬間」ではなく60秒後から。
    //  カウンタ0開始だと最初の0.6秒がいきなりディップになり、
    //  第一印象が「音が引っ込む壊れたプラグイン」になってしまう。
    trialCounter = (int) (sampleRate * 0.60);
   #endif
    for (int b = 0; b < 4; ++b) { dnEnv[b] = 0; dnGain[b] = 1; }
    // v1.5.0: a learned noise profile is part of the user's settings now, so it
    // survives prepareToPlay (levels are sample-rate independent).
    // ASIO (FireFace UC等) や SONAR 等の再初期化で prepareToPlay が先に呼ばれた場合も、
    // 保留中のプロファイル復元や解除コマンドをここで確実に反映する。
    if (dnProfilePending.exchange (false, std::memory_order_acquire))
    {
        dnLearned = dnLearnedShared.load();
        for (int b = 0; b < 4; ++b) dnFloor[b] = dnFloorShared[b].load();
    }
    int pendingClear = -1;
    if (dnLearnCommand.compare_exchange_strong (pendingClear, 0, std::memory_order_acq_rel))
    {
        dnLearned = false;
        dnLearnedShared.store (false);
        dnProfileValidation.store (0);
        for (int b = 0; b < 4; ++b)
        {
            dnFloor[b] = 1e-5f;
            dnLearnedAnchor[b] = 1e-5f;
            dnFloorShared[b].store (1e-5f);
            dnWarmHintShared[b].store (0.0f, std::memory_order_relaxed);
        }
    }
    if (! dnLearned)
    {
        bool haveWarmHint = false;
        for (int b = 0; b < 4; ++b)
        {
            const float w = dnWarmHintShared[b].load (std::memory_order_relaxed);
            if (std::isfinite (w) && w >= 1.5e-5f && w <= 0.05f)
                haveWarmHint = true;
        }
        for (int b = 0; b < 4; ++b)
        {
            const float w = dnWarmHintShared[b].load (std::memory_order_relaxed);
            dnFloor[b]         = (haveWarmHint && std::isfinite (w) && w >= 1.0e-6f && w <= 0.05f) ? w : 1e-5f;
            dnLearnedAnchor[b] = 1e-5f;
        }
        dnBootSeeded = haveWarmHint;
    }
    else
    {
        for (int b = 0; b < 4; ++b)
            if (dnLearnedAnchor[b] <= 1.0e-5f)
                dnLearnedAnchor[b] = dnFloor[b];
        dnBootSeeded = true;
    }
    const int eraPrep = (legacyEcoGate.load (std::memory_order_relaxed) && legacyVersionId.load (std::memory_order_relaxed) > 0)
                            ? legacyVersionEra.load (std::memory_order_relaxed) : 690;
    if (dnBootSeeded && eraPrep >= 690 && ! selfTestRunning.load (std::memory_order_relaxed))
    {
        dnEnvSlow3 = dnFloor[3] * 0.72f;
        dnMed3 = dnBase3 = dnFloor[3] * 0.56f;
        dnBase3WarmSamples = (int) (0.025 * sampleRate);
        for (int b = 0; b < 4; ++b)
            dnEnv[b] = dnFloor[b] * 0.72f;
        if (apvts.getRawParameterValue ("dn_on")->load() > 0.5f && ! mods.isOff (gz::ModuleChain::Souji))
        {
            const float initAmt = juce::jlimit (0.0f, 1.0f, apvts.getRawParameterValue ("denoise")->load() * 0.01f);
            const float initG   = juce::Decibels::decibelsToGain (-15.0f * initAmt);
            for (int b = 0; b < 4; ++b)
                dnGain[b] = initG;
        }
    }
    dnSilenceQuiet01 = 0.0f;
    learnCountdown.store (0);
    // 操作側が新しく送った学習／解除は消さず、次の音声ブロックで処理する。

    // ---- sustain constants ----
    susEnvAtk = 1.0f - std::exp (-1.0f / (0.005f * (float) sampleRate));
    susEnvRel = 1.0f - std::exp (-1.0f / (0.180f * (float) sampleRate));
    susEnv = 0; susLift = 0;
    warmPrevU[0] = warmPrevU[1] = 0.0f;
    warmPrevF1[0] = warmPrevF1[1] = 0.0f;
    susPrevU[0] = susPrevU[1] = 0.0f;
    susPrevF1[0] = susPrevF1[1] = 0.0f;

    // ---- v2.0.0 エモート ----
    {
        juce::dsp::ProcessSpec m1 = spec; m1.numChannels = 1;
        brShelfL.prepare (m1); brShelfR.prepare (m1);
        brShelfL.coefficients = brShelfR.coefficients =
            Coefficients::makeHighShelf (sampleRate, 4500.0, 0.71f, 1.0f);
        brEnvAtk = 1.0f - std::exp (-1.0f / (0.010f * (float) sampleRate));   // 10 ms
        brEnvRel = 1.0f - std::exp (-1.0f / (0.120f * (float) sampleRate));   // 120 ms
        brEnv = 0.0f; brGainDb = 0.0f; brApplied = -99.0f;
        emoHoldSec = 0.0f; emoBloom = 0.0f;
        liftFastDb = liftSlowDb = -60.0f; liftVal = 0.0f; liftPrimed = false; liftUI.store (0.0f);
        jnLastHarm = -1; jnHeldSemi[0] = jnHeldSemi[1] = 0.0f; jnContra.reset();
    }

    // ---- v2.3.0 ポップ / リップ 除去 ----
    {
        juce::dsp::ProcessSpec m1 = spec; m1.numChannels = 1;
        auto tc = [sampleRate] (float ms) { return 1.0f - std::exp (-1.0f / (ms * 0.001f * (float) sampleRate)); };

        for (int ch = 0; ch < 2; ++ch)
            for (int st = 0; st < 2; ++st)
            {
                popHp[ch][st].prepare (m1);
                lipLp[ch][st].prepare (m1);
                popHp[ch][st].coefficients = Coefficients::makeHighPass (sampleRate, 190.0, 0.707f);
                lipLp[ch][st].coefficients = Coefficients::makeLowPass  (sampleRate, 2200.0, 0.707f);
                popHp[ch][st].reset(); lipLp[ch][st].reset();
            }
        popDet.prepare (m1); lipDet.prepare (m1);
        popMidDet.prepare (m1); lipBodyDet.prepare (m1);
        resTamer.prepare (sampleRate);   // v2.4.0 なめらか
        resModeNow = -1;                 // v2.10.0 音源モードに合わせて組み直させる
        proxEvener.prepare (sampleRate); // v2.10.0 距離ならし
        popDet     .coefficients = Coefficients::makeLowPass  (sampleRate, 120.0, 0.707f); // 破裂音の帯域
        popMidDet  .coefficients = Coefficients::makeHighPass (sampleRate, 170.0, 0.707f); // 歌なら必ず出る倍音側
        lipDet     .coefficients = Coefficients::makeBandPass (sampleRate, 3500.0, 0.7f);  // 粘着音の帯域
        lipBodyDet .coefficients = Coefficients::makeLowPass  (sampleRate, 800.0, 0.707f); // 歌っているかの判定用
        popDet.reset(); lipDet.reset(); popMidDet.reset(); lipBodyDet.reset();

        // 実測で決めた定数(tools/dsp_popclick.cpp の検証結果):
        //   ポップ単体 -7.4dB / 口の粘着音 -7.0dB / 伸ばした歌声 0.0dB。
        //   低い男声の歌い出しにわずかに反応するが、戻りを15msにしてあるので
        //   影響は -2.8dB × 数十ms に収まる(ゼロ遅延のため先読みができない分の割り切り)。
        // v2.4.0 マイク音量(15msでなめす=ジッパーノイズ防止) と 音量キープ
        inGainA   = tc (15.0f);  inGainNow = 1.0f;
        rideRmsA  = tc (300.0f); // ラウドネス計測: フレーズ単位のゆっくりした窓
        rideSlewA = tc (700.0f); // ゲインの動き: 人がフェーダーを触る速さ
        rideEnv2  = 0.0f; rideGDb = 0.0f; ridePrimed = false;
        ridePrimeSamples = 0; ridePrimeSqSum = 0.0; ridePrimeSqCount = 0;

        popLfFastA = tc (0.35f); popLfFastR = tc (45.0f);
        popLfSlowA = tc (18.0f); popLfSlowR = tc (250.0f);   // 中速: 歌の立ち上がりは追従できる速さ
        popMidA    = tc (1.0f);  popMidR    = tc (120.0f);
        popGA      = tc (0.30f); popGR      = tc (15.0f);    // 戻りは速く(誤反応を長引かせない)
        lipFastA   = tc (0.15f); lipFastR   = tc (6.0f);
        lipSlowA   = tc (10.0f); lipSlowR   = tc (150.0f);
        lipBodyA   = tc (1.0f);  lipBodyR   = tc (140.0f);
        lipGA      = tc (0.4f);  lipGR      = tc (22.0f);
        popLfFast = popLfSlow = popMid = popG = 0.0f;
        lipFast = lipSlow = lipBody = lipG = 0.0f;
        meterPop.store (0.0f); meterLip.store (0.0f);
    }

    // de-esser envelope constants (fast attack, medium release)
    dsEnvAtk = 1.0f - std::exp (-1.0f / (0.0015f * (float) sampleRate));
    dsEnvRel = 1.0f - std::exp (-1.0f / (0.050f  * (float) sampleRate));
    dsEnv = 0; dsGain = 1; dsCurrentReduction = 0;

    // Smart Dynamic EQ: reset filters + envelope constants
    for (int b = 0; b < seqBands; ++b)
    {
        seqPeakL[b].reset(); seqPeakR[b].reset(); seqDet[b].reset();
        seqEnv[b] = 0.0f; seqCut[b] = 0.0f; seqTarget[b] = 0.0f;
        // detector = gentle band-pass around the band centre
        seqDet[b].coefficients = Coefficients::makeBandPass (sampleRate, seqFreqHz[b], 1.2f);
        seqPeakL[b].coefficients = Coefficients::makePeakFilter (sampleRate, seqFreqHz[b], 2.0f, 1.0f);
        seqPeakR[b].coefficients = Coefficients::makePeakFilter (sampleRate, seqFreqHz[b], 2.0f, 1.0f);
    }
    seqEnvAtk = 1.0f - std::exp (-1.0f / (0.0030f * (float) sampleRate));   // ~3 ms
    seqEnvRel = 1.0f - std::exp (-1.0f / (0.0800f * (float) sampleRate));   // ~80 ms
    meterSEQ.store (0.0f);

    // doubler buffer (max ~40 ms)
    dblBuf.assign ((size_t) ((int) (0.045 * sampleRate) + 8), 0.0f);
    dblWrite = 0; dblLfoPhase = 0;
    argonEngine.prepare (sampleRate);
    meterArgonVelvet.store (0.0f); meterArgonFocus.store (0.0f); meterArgonSilk.store (0.0f);
    meterArgonHalo.store (0.0f);   meterArgonVoiced.store (0.0f);

    // delay buffer (up to ~2 s for slow-tempo dotted notes)
    const int dlyLen = (int) (2.05 * sampleRate) + 8;
    dlyBufL.assign ((size_t) dlyLen, 0.0f);
    dlyBufR.assign ((size_t) dlyLen, 0.0f);
    dlyWrite = 0;
    dlyLpL = 0.0f; dlyLpR = 0.0f;
    dlyTimeSm = 0.34f;

    // ---- v1.4.0: character FX / chorus / reverb wet path / duck ----
    megaHP.prepare (spec); megaLP.prepare (spec); megaPeak.prepare (spec);
    roboPhase = 0.0f;

    chorus.prepare (spec);
    chorus.setCentreDelay (7.0f);
    chorus.setFeedback (0.0f);
    chorus.setMix (0.0f);

    revWet.setSize (2, safeBlock, false, false, true);
    preBufL.assign ((size_t) ((int) (0.09 * sampleRate) + 8), 0.0f);
    preBufR.assign (preBufL.size(), 0.0f);
    preWrite = 0;
    revHPF.prepare (spec); revLPF.prepare (spec);
    revBypassGain = 0.0f;
    revBypassStep = (float) (1.0 / (0.012 * sampleRate));
    revWasRunning = false;

    // v1.6.0 spring / shimmer state
    springBufL.assign ((size_t) ((int) (0.033 * sampleRate) + 8), 0.0f);
    springBufR.assign (springBufL.size(), 0.0f);
    springW = 0; springLpL = springLpR = 0.0f;
    shimBufL.assign ((size_t) ((int) (0.140 * sampleRate) + 8), 0.0f);   // > 4x grain
    shimBufR.assign (shimBufL.size(), 0.0f);
    shimW = 0; shimPhase = 0.0f;
    // v2.8.0: ホストが prepareToPlay より大きいブロックを渡してくることがある
    // (オフラインの書き出しなど)。ここが唯一その保険の無いブロック長バッファで、
    // 配列の外に書き込む＝クラッシュの原因になり得たので、余裕を持たせておく。
    // 使う側にも jmin を入れてある(二重の保険)。
    shimFb.setSize (2, safeBlock, false, false, true);
    shimFb.clear();
    shimLpL = shimLpR = shimHpL = shimHpR = 0.0f;

    // v2.8.0: Mixで混ぜ戻す原音を、加工側と同じだけ遅らせるためのリング。
    // 最大でシフターの申告遅延ぶん＋1ブロック＋余白があれば足りる。
    {
        // v5.1.1: 実行中に 💎最高音質モード(N=2048) へ切り替えても再確保不要なよう、最大窓サイズで確保する。
        const int maxLat = (1 << gz::VoiceShifter::recommendedWindowOrder (sampleRate));
        dryRing.setSize (2, maxLat + safeBlock + 8,
                         false, false, true);
        dryRing.clear();
        dryAligned.setSize (2, safeBlock, false, false, true);
        dryAligned.clear();
        dryRingW = 0;
    }

    duckGainBuf.assign ((size_t) safeBlock, 1.0f);
    duckEnv = 0.0f; duckGain = 1.0f;
    duckEnvAtk = 1.0f - std::exp (-1.0f / (0.002f * (float) sampleRate));
    duckEnvRel = 1.0f - std::exp (-1.0f / (0.080f * (float) sampleRate));
    duckAtk    = 1.0f - std::exp (-1.0f / (0.015f * (float) sampleRate));   // duck engages ~15 ms
    duckRel    = 1.0f - std::exp (-1.0f / (0.200f * (float) sampleRate));   // blooms back ~200 ms
    rmsAccum = 0.0f;
    meterDuckDb.store (0.0f, std::memory_order_relaxed);

    // v4.7.0 5秒試聴ルーパーのステレオバッファを事前確保（音声スレッドでの確保ゼロ）
    auditionMaxSamples = juce::jmax (4096, (int) std::lround (5.0 * sampleRate));
    auditionBuf.setSize (2, auditionMaxSamples, false, true, true);
    auditionBuf.clear();
    auditionState.store (AuditionOff, std::memory_order_relaxed);
    auditionPos.store (0, std::memory_order_relaxed);
    auditionLen.store (0, std::memory_order_relaxed);

    // v4.8.0 咳払い瞬間ミュート ＆ 絶叫セーフティガード ＆ カラオケBGM ＆ 30秒タイムマシン録音バッファ
    coughMuteGain = coughMute.load (std::memory_order_relaxed) ? 0.0f : 1.0f;
    coughMuteStep = (float) (1.0 / juce::jmax (32.0, 0.008 * sampleRate));
    screamGuardEnv = 0.0f;
    screamGuardHoldSamples = 0;
    meterScreamGuardDb.store (0.0f, std::memory_order_relaxed);
    floatPadGain = 1.0f;
    {
        const bool hamoDakeInit = apvts.getRawParameterValue ("jn_solo")->load() > 0.5f
                               && apvts.getRawParameterValue ("jn_on")->load()   > 0.5f;
        const float wetInit = hamoDakeInit ? 1.0f : apvts.getRawParameterValue ("mix")->load() * 0.01f;
        const float mkInit  = 1.0f + (juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("makeup")->load()) - 1.0f) * wetInit;
        makeupSmooth.reset (sampleRate, 0.010);
        makeupSmooth.setCurrentAndTargetValue (mkInit);

        const float ovPctInit = outputVolumePct.load (std::memory_order_relaxed);
        outVolSmooth.reset (sampleRate, 0.010);
        outVolSmooth.setCurrentAndTargetValue (ovPctInit <= 0.0f ? 0.0f : ovPctInit * 0.01f);
    }
    feedbackHoldSamples = 0;
    for (auto& e : inRouteEnergy) e = 0.0;
    inRouteCandidateCh = -1;
    inRouteHoldBlocks  = 0;

    bgmPitchRingL.assign ((size_t) ((int) (0.120 * sampleRate) + 16), 0.0f);
    bgmPitchRingR.assign (bgmPitchRingL.size(), 0.0f);
    bgmPitchRingW = 0;
    bgmPitchPhase = 0.0f;
    bgmDuckEnv = 0.0f;
    bgmDuckGain = 1.0f;
    meterBgmDuckDb.store (0.0f, std::memory_order_relaxed);
    bgmBlockScratch.setSize (2, juce::jmax (samplesPerBlock * 2, 8192), false, true, true);

    retroMaxSamples = juce::jlimit (48000, 48000 * 30, (int) std::lround (30.0 * sampleRate));
    if (retroDryBuf.getNumSamples() != retroMaxSamples)
    {
        retroDryBuf.setSize (2, retroMaxSamples, false, true, true);
        retroWetBuf.setSize (2, retroMaxSamples, false, true, true);
        retroBgmBuf.setSize (2, retroMaxSamples, false, true, true);
        retroDryBuf.clear();
        retroWetBuf.clear();
        retroBgmBuf.clear();
    }
    retroWritePos.store (0, std::memory_order_relaxed);
    retroFilled.store (0, std::memory_order_relaxed);
    retroBgmDirty = false;

    wavRecMaxSamples = juce::jmax (96000, (int) std::lround (120.0 * sampleRate));
    if (wavRecording.load (std::memory_order_relaxed) && wavRecDryBuf.getNumSamples() < wavRecMaxSamples)
    {
        wavRecDryBuf.setSize (2, wavRecMaxSamples, true, true, true);
        wavRecWetBuf.setSize (2, wavRecMaxSamples, true, true, true);
        wavRecBgmBuf.setSize (2, wavRecMaxSamples, true, true, true);
    }

    // v5.0.0 伴奏ボーカル除去フィルタ状態 ＆ サビ盛り上げエンベロープ ＆ 4種ライブSE波形（遅延合成）
    bgmVcLp160L = bgmVcLp160R = bgmVcLp8500L = bgmVcLp8500R = 0.0f;
    chorusBoostEnv = chorusBoostMode.load (std::memory_order_relaxed) ? 1.0f : 0.0f;

    // v5.2.0 柱A ＆ 柱B：伴奏「声ポケット」自動掘り・伴奏連動ボーカルライダー・ゼロ遅延部屋鳴り消し・息継ぎ＆Velvetセパレート初期化（確保ゼロ用）
    {
        const double safeSr = juce::jmax (16000.0, sampleRate);
        const float maxF    = (float) (safeSr * 0.44);
        static const float kUnmaskFreqs[4] = { 380.0f, 1000.0f, 2400.0f, 4200.0f };
        static const float kUnmaskQs[4]    = { 1.10f,  1.20f,   1.30f,   1.40f   };
        for (int b = 0; b < 4; ++b)
        {
            const float f = juce::jmin (kUnmaskFreqs[b], maxF);
            bgmUnmaskVocDet[b].prepare (mono);
            bgmUnmaskMidPeak[b].prepare (mono);
            bgmUnmaskVocDet[b].coefficients  = Coefficients::makeBandPass   (safeSr, f, kUnmaskQs[b]);
            bgmUnmaskMidPeak[b].coefficients = Coefficients::makePeakFilter (safeSr, f, kUnmaskQs[b], 1.0f);
            bgmUnmaskVocDet[b].reset();
            bgmUnmaskMidPeak[b].reset();
            bgmUnmaskEnv[b]       = 0.0f;
            bgmUnmaskCutDb[b]     = 0.0f;
            bgmUnmaskAppliedDb[b] = -99.0f;
        }
        meterBgmUnmaskDb.store (0.0f, std::memory_order_relaxed);

        bgmRiderVocEnv = 0.0f;
        bgmRiderBgmEnv = 0.0f;
        bgmRiderGainDb = 0.0f;
        meterBgmVocalRiderDb.store (0.0f, std::memory_order_relaxed);

        derevBoxDet.prepare (mono);
        derevBoxPeakL.prepare (mono);
        derevBoxPeakR.prepare (mono);
        derevBoxDet.coefficients   = Coefficients::makeBandPass   (safeSr, juce::jmin (460.0f, maxF), 0.80f);
        derevBoxPeakL.coefficients = Coefficients::makePeakFilter (safeSr, juce::jmin (460.0f, maxF), 0.85f, 1.0f);
        derevBoxPeakR.coefficients = Coefficients::makePeakFilter (safeSr, juce::jmin (460.0f, maxF), 0.85f, 1.0f);
        derevBoxDet.reset(); derevBoxPeakL.reset(); derevBoxPeakR.reset();
        derevFastEnv = derevSlowEnv = 0.0f;
        derevBoxFast = derevBoxSlow = 0.0f;
        derevBoxCutDb = 0.0f; derevBoxAppliedDb = -99.0f;
        derevTailGain = 1.0f;
        meterRoomDereverbDb.store (0.0f, std::memory_order_relaxed);

        breathLoDet.prepare (mono);
        breathHiDet.prepare (mono);
        velvetDeHarshL.prepare (mono);
        velvetDeHarshR.prepare (mono);
        breathLoDet.coefficients    = Coefficients::makeLowPass    (safeSr, juce::jmin (420.0f,  maxF), 0.707f);
        breathHiDet.coefficients    = Coefficients::makeHighPass   (safeSr, juce::jmin (1800.0f, maxF), 0.707f);
        velvetDeHarshL.coefficients = Coefficients::makePeakFilter (safeSr, juce::jmin (6800.0f, maxF), 1.15f, 1.0f);
        velvetDeHarshR.coefficients = Coefficients::makePeakFilter (safeSr, juce::jmin (6800.0f, maxF), 1.15f, 1.0f);
        breathLoDet.reset(); breathHiDet.reset();
        velvetDeHarshL.reset(); velvetDeHarshR.reset();
        breathLoEnv = breathHiEnv = 0.0f;
        breathHoldSec = 0.0f; breathGain = 1.0f;
        velvetCutDb = 0.0f; velvetAppliedDb = -99.0f;
        meterBreathControlDb.store (0.0f, std::memory_order_relaxed);

        // v5.3.0 新案①・②・④ 初期化（ヒープ確保ゼロ用事前確保）
        upwardEnv = upwardLiftDb = upAirLpL = upAirLpR = 0.0f;
        meterUpwardAirDb.store (0.0f, std::memory_order_relaxed);

        pitchSweetBodyL.prepare (mono);
        pitchSweetBodyR.prepare (mono);
        pitchSweetPinchL.prepare (mono);
        pitchSweetPinchR.prepare (mono);
        pitchSweetBodyL.coefficients  = Coefficients::makePeakFilter (safeSr, juce::jmin (260.0f,  maxF), 0.85f, 1.0f);
        pitchSweetBodyR.coefficients  = Coefficients::makePeakFilter (safeSr, juce::jmin (260.0f,  maxF), 0.85f, 1.0f);
        pitchSweetPinchL.coefficients = Coefficients::makePeakFilter (safeSr, juce::jmin (3300.0f, maxF), 1.25f, 1.0f);
        pitchSweetPinchR.coefficients = Coefficients::makePeakFilter (safeSr, juce::jmin (3300.0f, maxF), 1.25f, 1.0f);
        pitchSweetBodyL.reset(); pitchSweetBodyR.reset();
        pitchSweetPinchL.reset(); pitchSweetPinchR.reset();
        pitchSweetTrackHz = 220.0f;
        pitchSweetBodyDb = pitchSweetPinchDb = 0.0f;
        pitchSweetAppliedHz = -999.0f;
        pitchSweetAppliedBodyDb = pitchSweetAppliedPinchDb = -99.0f;
        meterPitchSweetSpotDb.store (0.0f, std::memory_order_relaxed);

        singerCueMudL.prepare (mono);
        singerCueMudR.prepare (mono);
        singerCueCoreL.prepare (mono);
        singerCueCoreR.prepare (mono);
        const auto cCueMud = Coefficients::makePeakFilter (safeSr, juce::jmin (210.0f, maxF), 0.90f,
                                 juce::Decibels::decibelsToGain (-3.2f));
        singerCueMudL.coefficients  = cCueMud;
        singerCueMudR.coefficients  = cCueMud;
        singerCueCoreL.coefficients = Coefficients::makePeakFilter (safeSr, juce::jmin (2450.0f, maxF), 1.15f, 1.0f);
        singerCueCoreR.coefficients = Coefficients::makePeakFilter (safeSr, juce::jmin (2450.0f, maxF), 1.15f, 1.0f);
        singerCueMudL.reset(); singerCueMudR.reset();
        singerCueCoreL.reset(); singerCueCoreR.reset();
        singerCueEnv = singerCueBoostDb = 0.0f;
        singerCueAppliedDb = -99.0f;
        meterSingerCueDb.store (0.0f, std::memory_order_relaxed);

        // v5.4.0 柱①〜④ 初期化（音声スレッドでのヒープ確保ゼロのため、2次IIR係数を事前設定）
        tailVibFormL.prepare (mono);
        tailVibFormR.prepare (mono);
        tailVibFormL.coefficients = Coefficients::makePeakFilter (safeSr, juce::jmin (2650.0f, maxF), 1.35f, 1.0f);
        tailVibFormR.coefficients = Coefficients::makePeakFilter (safeSr, juce::jmin (2650.0f, maxF), 1.35f, 1.0f);
        tailVibFormL.reset(); tailVibFormR.reset();
        tailVibHoldSec = tailVibDepthEnv = tailVibPhase = 0.0f;
        tailVibLastHz = 220.0f;
        tailVibAppliedDb = -99.0f;
        std::fill (std::begin (tailVibDelayBufL), std::end (tailVibDelayBufL), 0.0f);
        std::fill (std::begin (tailVibDelayBufR), std::end (tailVibDelayBufR), 0.0f);
        tailVibDelayW = 0;
        meterTailVibratoDb.store (0.0f, std::memory_order_relaxed);

        vowelDetLow.prepare (mono);
        vowelDetMid.prepare (mono);
        vowelDetHi.prepare (mono);
        vowelEqBodyL.prepare (mono);  vowelEqBodyR.prepare (mono);
        vowelEqHonkL.prepare (mono);  vowelEqHonkR.prepare (mono);
        vowelEqGlareL.prepare (mono); vowelEqGlareR.prepare (mono);
        vowelDetLow.coefficients   = Coefficients::makeBandPass   (safeSr, juce::jmin (360.0f,  maxF), 1.10f);
        vowelDetMid.coefficients   = Coefficients::makeBandPass   (safeSr, juce::jmin (1150.0f, maxF), 1.25f);
        vowelDetHi.coefficients    = Coefficients::makeBandPass   (safeSr, juce::jmin (2150.0f, maxF), 0.85f);
        vowelEqBodyL.coefficients  = Coefficients::makePeakFilter (safeSr, juce::jmin (360.0f,  maxF), 0.90f, 1.0f);
        vowelEqBodyR.coefficients  = Coefficients::makePeakFilter (safeSr, juce::jmin (360.0f,  maxF), 0.90f, 1.0f);
        vowelEqHonkL.coefficients  = Coefficients::makePeakFilter (safeSr, juce::jmin (1150.0f, maxF), 1.30f, 1.0f);
        vowelEqHonkR.coefficients  = Coefficients::makePeakFilter (safeSr, juce::jmin (1150.0f, maxF), 1.30f, 1.0f);
        vowelEqGlareL.coefficients = Coefficients::makePeakFilter (safeSr, juce::jmin (2150.0f, maxF), 1.35f, 1.0f);
        vowelEqGlareR.coefficients = Coefficients::makePeakFilter (safeSr, juce::jmin (2150.0f, maxF), 1.35f, 1.0f);
        vowelDetLow.reset(); vowelDetMid.reset(); vowelDetHi.reset();
        vowelEqBodyL.reset(); vowelEqBodyR.reset();
        vowelEqHonkL.reset(); vowelEqHonkR.reset();
        vowelEqGlareL.reset(); vowelEqGlareR.reset();
        vowelEnvLow = vowelEnvMid = vowelEnvHi = 0.0f;
        vowelBodyDb = vowelHonkDb = vowelGlareDb = 0.0f;
        vowelAppliedBodyDb = vowelAppliedHonkDb = vowelAppliedGlareDb = -99.0f;
        meterVowelAlignDb.store (0.0f, std::memory_order_relaxed);

        onsetSnapL.prepare (mono);
        onsetSnapR.prepare (mono);
        onsetSnapL.coefficients = Coefficients::makePeakFilter (safeSr, juce::jmin (1850.0f, maxF), 1.15f, 1.0f);
        onsetSnapR.coefficients = Coefficients::makePeakFilter (safeSr, juce::jmin (1850.0f, maxF), 1.15f, 1.0f);
        onsetSnapL.reset(); onsetSnapR.reset();
        onsetFastEnv = onsetSlowEnv = onsetGainDb = onsetSnapDb = 0.0f;
        onsetPrimed = false;
        onsetAppliedSnapDb = -99.0f;
        meterOnsetGrooveDb.store (0.0f, std::memory_order_relaxed);

        mixFundBp.prepare (mono);
        mixHarmBp.prepare (mono);
        mixBridgeBpL.prepare (mono);
        mixBridgeBpR.prepare (mono);
        mixFundBp.coefficients    = Coefficients::makeBandPass (safeSr, juce::jmin (280.0f,  maxF), 0.90f);
        mixHarmBp.coefficients    = Coefficients::makeBandPass (safeSr, juce::jmin (1250.0f, maxF), 1.05f);
        mixBridgeBpL.coefficients = Coefficients::makeBandPass (safeSr, juce::jmin (1350.0f, maxF), 0.95f);
        mixBridgeBpR.coefficients = Coefficients::makeBandPass (safeSr, juce::jmin (1350.0f, maxF), 0.95f);
        mixFundBp.reset(); mixHarmBp.reset();
        mixBridgeBpL.reset(); mixBridgeBpR.reset();
        mixFundEnv = mixHarmEnv = mixBridgeGain = 0.0f;
        subChestLp = subChestSmoothL = subChestSmoothR = subChestHpL = subChestHpR = 0.0f;
        subChestSign = subChestFlip = 1;
        meterMixVoiceBridgeDb.store (0.0f, std::memory_order_relaxed);

        // 次世代進化②：🎭 ゼロ遅延・1人デュエット「声キャラ瞬間モーフィング」用 3段フィルタ事前確保（RTヒープ確保ゼロ）
        for (int b = 0; b < 3; ++b)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                vocalCharBands[b][ch].prepare (mono);
                vocalCharBands[b][ch].coefficients = Coefficients::makePeakFilter (safeSr, juce::jmin (1000.0f, maxF), 1.0f, 1.0f);
                vocalCharBands[b][ch].reset();
            }
        }
        vocalCharLastPreset = -1;
        vocalCharLastSr     = 0.0;
        meterVocalCharDb.store (0.0f, std::memory_order_relaxed);

        // 次世代進化⑤：📏 AI 自動マイク距離・近接効果バランサー用フィルタ事前確保（RTヒープ確保ゼロ）
        micDistLoDet.prepare (mono);
        micDistMidDet.prepare (mono);
        micDistBodyL.prepare (mono);
        micDistBodyR.prepare (mono);
        micDistPresL.prepare (mono);
        micDistPresR.prepare (mono);
        micDistLoDet.coefficients  = Coefficients::makeBandPass   (safeSr, juce::jmin (155.0f,  maxF), 0.95f);
        micDistMidDet.coefficients = Coefficients::makeHighPass   (safeSr, juce::jmin (480.0f,  maxF), 0.707f);
        micDistBodyL.coefficients  = Coefficients::makeLowShelf   (safeSr, juce::jmin (185.0f,  maxF), 0.75f, 1.0f);
        micDistBodyR.coefficients  = Coefficients::makeLowShelf   (safeSr, juce::jmin (185.0f,  maxF), 0.75f, 1.0f);
        micDistPresL.coefficients  = Coefficients::makePeakFilter (safeSr, juce::jmin (3150.0f, maxF), 1.10f, 1.0f);
        micDistPresR.coefficients  = Coefficients::makePeakFilter (safeSr, juce::jmin (3150.0f, maxF), 1.10f, 1.0f);
        micDistLoDet.reset(); micDistMidDet.reset();
        micDistBodyL.reset(); micDistBodyR.reset();
        micDistPresL.reset(); micDistPresR.reset();
        micDistLoEnv = micDistMidEnv = micDistVocEnv = 0.0f;
        micDistLowDb = micDistPresDb = micDistGainDb = 0.0f;
        micDistAppliedLowDb = micDistAppliedPresDb = -99.0f;
        meterMicDistStabDb.store (0.0f, std::memory_order_relaxed);

        // 次世代進化⑥：👯 ゼロ遅延「壁ドン・シンフォニック・ダブラー」用リングバッファ事前確保（RTヒープ確保ゼロ）
        symDoublerRing.assign ((size_t) ((int) (0.045 * safeSr) + 64), 0.0f);
        symDoublerWrite = 0;
        symDoublerPhase = 0.0f;
        symDoublerLpL = symDoublerLpR = symDoublerHpL = symDoublerHpR = 0.0f;
        meterSymphonicDoublerDb.store (0.0f, std::memory_order_relaxed);

        // 次世代進化⑦：👏 歌い終わり検知「オート拍手・アンコール演出ディレクター」状態リセット
        applauseSungSec     = 0.0f;
        applauseQuietSec    = 0.0f;
        applauseCooldownSec = 0.0f;
    }
    {
        const double seSr = juce::jmax (8000.0, sampleRate);
        const int len0 = (int) std::lround (gzzio::studio_se::StudioLiveSoundEffectsEngine::getRecommendedDurationSeconds (0) * seSr); // 0: ♪拍手 (Studio Hall Applause & Formant Cheers)
        const int len1 = (int) std::lround (gzzio::studio_se::StudioLiveSoundEffectsEngine::getRecommendedDurationSeconds (1) * seSr); // 1: ✦キラ (Mustel Celesta + Harp + 36-Bar Mark Tree + Glass Harmonica)
        const int len2 = (int) std::lround (gzzio::studio_se::StudioLiveSoundEffectsEngine::getRecommendedDurationSeconds (2) * seSr); // 2: ●ドラム (Multi-Bounce Snare Press Roll + Timpani -> Crash & Gran Cassa Finale)
        const int len3 = (int) std::lround (gzzio::studio_se::StudioLiveSoundEffectsEngine::getRecommendedDurationSeconds (3) * seSr); // 3: ◆ベル (Musser Vibraphone + Tubular Bell + 5-Partial Carillon)
        {
            const juce::ScopedLock seSl (liveSeBuildLock);
            if (liveSeBufs[0].getNumSamples() != len0)
            {
                if (const int curSe = activeLiveSe.load (std::memory_order_acquire); curSe >= 0 && curSe < 4)
                    stopLiveSe();
                // 起動時はバッファ枠だけ事前確保（ヒープ再確保ゼロ）し、波形合成はボタン押下時に1個ずつ遅延生成する
                for (auto& st : liveSeBuildState)
                    st.store (0, std::memory_order_release);
                liveSeBufs[0].setSize (2, len0, false, true, true);
                liveSeBufs[1].setSize (2, len1, false, true, true);
                liveSeBufs[2].setSize (2, len2, false, true, true);
                liveSeBufs[3].setSize (2, len3, false, true, true);
            }
        }
        if (autoApplauseOn.load (std::memory_order_relaxed))
            ensureLiveSeBuilt (0);
        refreshSampleRateDependentMedia (sampleRate);
    }

    // AUTO SETUP analysis band-pass bank (side-chain only, never touches audio)
    {
        const float centres[asBands] = { 55.f, 150.f, 350.f, 1000.f, 3200.f, 6500.f, 12000.f };
        const float qs[asBands]      = { 0.7f, 0.8f,  0.9f,  0.7f,   0.9f,   1.0f,   0.7f    };
        for (int b = 0; b < asBands; ++b)
        {
            asBP[b].prepare (spec);
            *asBP[b].state = *Coefficients::makeBandPass (sampleRate, centres[b], qs[b]);
            asBandSum[b].store (0.0);
        }
        asPrepared = true;
    }
    asScratch.setSize (2, safeBlock, false, false, true);
    for (auto& c : chromaSum) c.store (0.0);
    // capture buffer holds the whole scan (max 12 s at the current rate) so the
    // audio thread only copies into it; analysis happens off-thread afterwards.
    keyCaptureBuf.assign ((size_t) juce::jmax (1, (int) (12.0 * sampleRate)), 0.0f);
    keyCaptureWrite.store (0);
    keyCaptureReady.store (false);
    keyAnalyzed = false;

    for (auto& sample : tunerBuf) sample.store (0.0f, std::memory_order_relaxed);
    tunerSequence.store (0);
    tunerPos.store (0);
    tunerChannelEnergy[0] = tunerChannelEnergy[1] = 0.0;
    tunerInputChannel = 0;

    // v5.5.0 Smart Sleep: 歌・トーク用のロックフリー F0 共有解析器 ＆ ユニゾンADT位相 ＆ 声⇄伴奏タイミングずれ補正リング事前確保（RT確保ゼロ）
    tunerPitchDet.prepare (sampleRate, 60.0f, 1100.0f, 0.015f);
    sharedVocalF0Hz.store (0.0f, std::memory_order_relaxed);
    sharedVocalF0Conf.store (0.0f, std::memory_order_relaxed);
    for (int v = 0; v < 4; ++v)
    {
        unLfoPhase[v]      = 0.25f * (float) v;
        unFormLp[v]        = 0.0f;
        unVocoderActive[v] = false;
    }
    jnWasActive = false;
    syncMaxSamples = (int) std::ceil (0.310 * juce::jmax (8000.0, sampleRate)) + safeBlock + 8;
    vocalSyncDelayBuf.setSize (2, syncMaxSamples, false, false, true);
    vocalSyncDelayBuf.clear();
    bgmSyncDelayBuf.setSize (2, syncMaxSamples, false, false, true);
    bgmSyncDelayBuf.clear();
    vocalSyncWritePos  = 0;
    bgmSyncWritePos    = 0;
    bgmSyncTailSamples = 0;
    lastAppliedSyncMs  = 0;
    syncCalibRunning.store (false, std::memory_order_relaxed);
    syncCalibPos.store (0, std::memory_order_relaxed);
    streamMixScratch.setSize (2, safeBlock, false, false, true);
    streamMixScratch.clear();
    bgmGuideScratch.setSize (1, safeBlock, false, false, true);
    bgmGuideScratch.clear();
    bgmGuideDelayBuf.setSize (1, syncMaxSamples, false, false, true);
    bgmGuideDelayBuf.clear();
    bgmGuideSyncWritePos = 0;
    bgmGuideLp160L = bgmGuideLp160R = bgmGuideLp8500L = bgmGuideLp8500R = 0.0f;
    meterBgmGuideDb.store (0.0f, std::memory_order_relaxed);

    // 次世代進化⑨：マスタリングプリズム ＆ 4x Hermite Inter-Sample True-Peak 状態初期化
    emptyMidiScratch.clear();
    prismRearHpL = prismRearHpR = prismRearLpL = prismRearLpR = prismRearEnv = 0.0f;
    prismRearPrevU[0] = prismRearPrevU[1] = 0.0f;
    prismRearPrevF1[0] = prismRearPrevF1[1] = 0.0f;
    prismSootheLp1L = prismSootheLp1R = prismSootheLp2L = prismSootheLp2R = 0.0f;
    prismHarshEnv = prismBroadEnv = 0.0f;
    tpHistL[0] = tpHistL[1] = tpHistR[0] = tpHistR[1] = 0.0f;
    crestPeakEnv = 0.0f; crestRmsSqEnv = 0.0f;
    meterMasteringDensityDb.store (0.0f, std::memory_order_relaxed);
    meterRearBusDb.store (0.0f, std::memory_order_relaxed);
    meterTruePeakRedDb.store (0.0f, std::memory_order_relaxed);
    meterVocalCrestDb.store (12.0f, std::memory_order_relaxed);

    // 次世代進化⑩ ＆ v5.7.0 統合軽量化：実稼働コアエンジンのみ事前準備（未使用15重複スイート排除・ヒープ確保ゼロ）
    {
        const double sciSr = juce::jmax (16000.0, sampleRate);
        masteringProEngine.prepare (sciSr);
        vocalScienceLab.prepare (sciSr, safeBlock);
        grammyChainRack.prepare (sciSr);
        spatialMasteringConsole.prepare (sciSr);
        karteAnalyzer.prepare (sciSr);
        aiNoisePurifier.prepare (sciSr);
        brokenMicSafuCanceller.prepare (sciSr);
        intonationStabilizer.prepare (sciSr);
        meterIntonationStabCents.store (0.0f, std::memory_order_relaxed);
        carbonBudget.reset();
        carbonAirDeEss.prepare (sciSr);
        carbonReverbPocket.prepare (sciSr);
        carbonTelemetry.prepare (sciSr);
        carbonMicAdaa[0].reset(); carbonMicAdaa[1].reset();
        carbonCharAdaa[0].reset(); carbonCharAdaa[1].reset();
        dsAirPreScratch.setSize (2, safeBlock, false, true, false);
        if (dnLearned)
            dnNoisePattern.store (aiNoisePurifier.classifyProfile (dnFloor), std::memory_order_relaxed);
        else
            dnNoisePattern.store (0, std::memory_order_relaxed);
        jpopPolishEngine.prepare (sciSr);
        syncroomEngine.prepare (sciSr);
        bnClimaxEngine.prepare (sciSr);
        dnSplitSleeping = false;
    }

    // v5.5.0 伴奏コード追従スマートハモリ用 36ビン複素リーキーフェーザ係数事前計算（C3..B5, 4分の1間引き更新・RT確保ゼロ）
    {
        const double srDec = juce::jmax (2000.0, sampleRate * 0.25);
        for (int k = 0; k < kChordBins; ++k)
        {
            const double midi = 48.0 + (double) k; // C3 (130.81Hz) .. B5 (987.77Hz)
            const double freq = 440.0 * std::pow (2.0, (midi - 69.0) / 12.0);
            const double tau  = (k < 12) ? 0.120 : ((k < 24) ? 0.085 : 0.060);
            const double r    = std::exp (-1.0 / (tau * srDec));
            const double w    = juce::MathConstants<double>::twoPi * freq / srDec;
            chordRotCos[k]    = (float) (r * std::cos (w));
            chordRotSin[k]    = (float) (r * std::sin (w));
            chordGainNorm[k]  = (float) (2.0 * (1.0 - r));
            chordPhasorRe[k]  = 0.0f;
            chordPhasorIm[k]  = 0.0f;
        }
        std::fill (std::begin (bgmChordChroma), std::end (bgmChordChroma), 0.0f);
        chordDecimPhase       = 0;
        lastDetectedChordCode = -1;
        bgmLiveChordCode.store (-1, std::memory_order_relaxed);
    }

    std::fill (std::begin (analyzerBuf), std::end (analyzerBuf), 0.0f);
    analyzerPos.store (0);
    for (int b = 0; b < seqBands; ++b)
    {
        seqCutUI [b].store (0.0f);
        seqFreqUI[b].store (seqFreqHz[b]);
    }

    // v2.6.0: 遅延の申告はここだけで行う。ホストがグラフを組む瞬間なので、
    // ここで伝えるぶんには何も壊れない(実行中に伝えると Cubase が固まる)。
    // プロジェクトを開いた時点でボイス変換やハモリがONなら、その遅延を申告する。
    {
        // 窓はprepare()がサンプルレートに合わせて選ぶ。
        // 96kHzでも低音の周期数を保ち、原音側の遅延と同じ値を申告する。
        // v2.9.0 セッションモード: ONの間は遅延をふやす3機能を素通しにする。
        const bool sessionOn = apvts.getRawParameterValue ("session")->load() > 0.5f;
        const int  prepEra   = (legacyEcoGate.load (std::memory_order_relaxed) && legacyVersionId.load (std::memory_order_relaxed) > 0)
                                   ? legacyVersionEra.load (std::memory_order_relaxed) : 690;
        const bool syncLive  = ((prepEra >= 630) && syncroomLiveMode.load (std::memory_order_relaxed))
                            || ((prepEra >= 650) && syncroomGuardMode.load (std::memory_order_relaxed) == 3)
                            || ((prepEra >= 660) && syncroomGuardMode.load (std::memory_order_relaxed) == 4)
                            || ((prepEra >= 670) && syncroomGuardMode.load (std::memory_order_relaxed) == 5)
                            || ((prepEra >= 680) && syncroomGuardMode.load (std::memory_order_relaxed) == 6)
                            || ((prepEra >= 810) && syncroomGuardMode.load (std::memory_order_relaxed) == 7);
        const bool zeroLatOn = sessionOn || syncLive;
        // v2.10.0 音源モードがアコギなら、ピッチ系はそもそも通さない。
        //  ここは updateParameters() より前に走るので、プロファイルを直接読む。
        // v3.1 ★voiceOnly ではなく pitchOk を見るようにした。
        //  「弾き語り」は声があるので ことば・艶 は要る(voiceOnly=true)が、
        //  和音が同時に鳴っているので単音前提のピッチ検出は誤動作する
        //  (pitchOk=false)。ここを voiceOnly のままにすると、申告する遅延と
        //  processBlock が実際に通す顔ぶれが食い違い、DAW がトラックを
        //  17.4ms 前へ引っ張って**歌だけ走る**。下の processBlock 側と必ず同じ条件にする。
        const bool voiceSrc = sourceProfile ((int) apvts.getRawParameterValue ("src_mode")->load()).pitchOk;
        // v3.0 ★モジュール「へんしん」も申告に効かせる。
        //  ここを忘れると、へんしんOFF＝実際は素通しなのに 768 サンプル(17.4ms)
        //  遅れると申告し続け、DAW がその嘘を信じてトラックを 17.4ms 前へ引っ張る
        //  ＝**歌だけ走る**。v2.9.0 のハモリで一度やった失敗と同じ形なので、
        //  processBlock 側の条件と必ず同じ顔ぶれにしておく。
        const bool henshinOn = apvts.getRawParameterValue (
                                   gz::ModuleChain::paramId (gz::ModuleChain::Henshin))->load() > 0.5f;
        const bool vcOn = apvts.getRawParameterValue ("vc_on")->load() > 0.5f && henshinOn && ! zeroLatOn && voiceSrc;
        const bool atOn = apvts.getRawParameterValue ("at_on")->load() > 0.5f && henshinOn && ! zeroLatOn && voiceSrc;
        // v2.9.0 ★ハモリ(jn_on)を申告から外した。
        //   ハモリは主メロの**横に**声を足す並列処理で、主メロ自体は遅れない。
        //   実測: ハモリだけONにすると申告768サンプルなのにピークは0サンプル
        //   = 17.4ms ぶん嘘の申告をしていた。DAWはその嘘を信じてトラックを
        //   17.4ms 前へ引っ張るので、**歌だけ走る**。さらに下の Mix そろえも
        //   voiceLatency を見ているため、原音だけ17.4ms遅れて混ざり
        //   (v2.8.0で直したはずの)コムフィルタが再発していた。
        //   主メロが実際に遅れるのは ボイス変換 / ピッチ補正 のときだけ。
       #if VOCALGZZIO_LITE
        const bool mainShifted = false;
       #else
        const bool mainShifted = vcOn || atOn;
       #endif
        voiceLatency = mainShifted ? mainPitchLatency (vcOn) : 0;
        setLatencySamples (voiceLatency);
        reportedLatency.store (voiceLatency);
    }
    updateParameters();

    // v2.2.0 配信出力: 本線のサンプリングレートが変わったら開き直す
    // (レート比が変わるため。止まっているときは何もしない)
    streamOut.setHostSampleRate (sampleRate);
    if (isStandalone())
    {
        ensureStandaloneAppMutex();
        if (juce::MessageManager::existsAndIsCurrentThread())
            ensureStandaloneAutosaveRestored();
        bool wantStart = false;
        bool needAutoCheck = false;
        juce::String devCopy;
        {
            const juce::ScopedLock sl (stateTreeLock);
            wantStart     = streamWanted && streamDevWanted.isNotEmpty()
                         && ! (standaloneVirtualLoopBlocked.load (std::memory_order_relaxed) && streamDevWanted.containsIgnoreCase ("VocalGzzio"));
            devCopy       = streamDevWanted;
            if (! wantStart && ! streamUserConfigured && ! streamAutoChecked)
            {
                streamAutoChecked = true;
                needAutoCheck     = true;
            }
        }
        if (wantStart)
            streamOut.start (devCopy, sampleRate);
        else if (needAutoCheck)
        {
            auto alive = processorAliveFlag;
            juce::MessageManager::callAsync ([this, alive]
            {
                if (alive != nullptr && alive->load (std::memory_order_acquire))
                    ensureStandaloneVirtualDriverActive();
            });
        }
    }
}

void VocalGzzioProcessor::ensureLiveSeBuilt (int index)
{
    if (index < 0 || index >= 4) return;
    if (liveSeBuildState[(size_t) index].load (std::memory_order_acquire) == 2) return;

    const juce::ScopedLock seSl (liveSeBuildLock);
    if (liveSeBuildState[(size_t) index].load (std::memory_order_relaxed) == 2) return;

    const double seSr = juce::jmax (8000.0, currentSampleRate);
    const int nSamples = liveSeBufs[index].getNumSamples();
    if (nSamples <= 0 || liveSeBufs[index].getNumChannels() < 2) return;

    // v8.2.1: 合成中は一時バッファへ描き、完成後にコピー＆ release-store することで音声スレッドとの競合をゼロにする
    juce::AudioBuffer<float> tmpSe (2, nSamples);
    auto* L = tmpSe.getWritePointer (0);
    auto* R = tmpSe.getWritePointer (1);
    juce::FloatVectorOperations::clear (L, nSamples);
    juce::FloatVectorOperations::clear (R, nSamples);

    // v5.5.0: プロ放送局・劇場クオリティの多層物理モデリング＆フォーリー合成エンジン（-6.8 dBFS マスタリング正規化）
    //   （※ 世代タイムマシンで旧世代が明示選択されている場合のみ、下の互換シンセへフォールバック）
    if (! (getLegacyEcoGate() && getLegacyVersionEra() < 550))
    {
        gzzio::studio_se::StudioLiveSoundEffectsEngine::renderStudioSeBuffer (index, L, R, nSamples, seSr);
        liveSeBufs[index].copyFrom (0, 0, tmpSe, 0, 0, nSamples);
        liveSeBufs[index].copyFrom (1, 0, tmpSe, 1, 0, nSamples);
        liveSeBuildState[(size_t) index].store (2, std::memory_order_release);
        return;
    }

    const float twoPi = juce::MathConstants<float>::twoPi;
    auto softAtk = [] (float dt, float atkSec) noexcept -> float
    {
        if (dt <= 0.0f) return 0.0f;
        if (dt >= atkSec) return 1.0f;
        return 0.5f * (1.0f - std::cos (juce::MathConstants<float>::pi * (dt / atkSec)));
    };

    if (index == 0)
    {
        // SE 0: ♪拍手（ホワイトノイズを一切使わない物理モデリング・パームクラップ群 ＋ 祝福マリンバ和音）
        //   旧版の連続フィルタノイズ（「サー／ザー」という安っぽいノイズ感）を完全撤廃し、
        //   手のひら空洞共鳴（Helmholtz 6モード減衰正弦波）の離散パチパチ音と、温かい木琴マリンバの祝福コードを合成。
        static const float palmModes[6] = { 690.0f, 940.0f, 1210.0f, 1490.0f, 1780.0f, 2120.0f };
        static const float palmWeights[6] = { 0.30f, 0.42f, 0.36f, 0.24f, 0.15f, 0.09f };
        struct ClapEvent { float t0; float pan; float pitchScale; float amp; };
        ClapEvent claps[32];
        for (int c = 0; c < 32; ++c)
        {
            const float u = (float) c / 31.0f;
            const float jitter = (c == 0) ? 0.0f : (0.018f * std::sin ((float) (c * 17 + 5) * 1.37f));
            claps[c].t0 = (c == 0) ? 0.0f : juce::jlimit (0.01f, 1.65f, 0.015f + u * 1.52f + jitter);
            claps[c].pan = 0.18f + 0.64f * (0.5f + 0.5f * std::sin ((float) (c * 11 + 3) * 1.91f));
            claps[c].pitchScale = 0.88f + 0.24f * (0.5f + 0.5f * std::cos ((float) (c * 7 + 2) * 1.63f));
            const float macro = (u < 0.15f ? (0.55f + 0.45f * (u / 0.15f)) : std::exp (-1.45f * (u - 0.15f)));
            claps[c].amp = macro;
        }
        static const float marimbaNotes[6] = { 523.25f, 659.25f, 783.99f, 1046.50f, 1174.66f, 1318.51f };
        static const float marimbaTimes[6] = { 0.00f,   0.08f,   0.16f,   0.24f,    0.34f,    0.45f    };

        for (int i = 0; i < nSamples; ++i)
        {
            const float t = (float) i / (float) seSr;
            float sL = 0.0f, sR = 0.0f;

            // 離散アコースティック・パームクラップ（各打撃は35msで完全減衰し、打撃間のノイズフロアは完全ゼロ）
            for (int c = 0; c < 32; ++c)
            {
                const float dt = t - claps[c].t0;
                if (dt > 0.0f && dt < 0.045f)
                {
                    const float env = softAtk (dt, 0.0022f) * std::exp (-92.0f * dt) * claps[c].amp;
                    const float bend = 1.0f + 0.14f * std::exp (-140.0f * dt);
                    float palm = 0.0f;
                    for (int m = 0; m < 6; ++m)
                        palm += palmWeights[m] * std::sin (twoPi * palmModes[m] * claps[c].pitchScale * bend * dt + (float) (c + m));
                    sL += palm * env * (1.0f - claps[c].pan);
                    sR += palm * env * claps[c].pan;
                }
            }

            // 温かい木琴マリンバ＆ローズの祝福アルペジオ（心地よい音楽的余韻）
            for (int n = 0; n < 6; ++n)
            {
                const float dt = t - marimbaTimes[n];
                if (dt > 0.0f && dt < 1.65f)
                {
                    const float atk = softAtk (dt, 0.006f);
                    const float f0  = marimbaNotes[n];
                    const float body = std::sin (twoPi * f0 * dt) * std::exp (-3.6f * dt)
                                     + 0.18f * std::sin (twoPi * f0 * 4.0f * dt) * std::exp (-26.0f * dt);
                    const float pan = 0.25f + 0.50f * ((float) n / 5.0f);
                    sL += body * atk * 0.55f * (1.0f - pan);
                    sR += body * atk * 0.55f * pan;
                }
            }
            L[i] = sL;
            R[i] = sR;
        }
    }
    else if (index == 1)
    {
        // SE 1: ✦キラ（アコースティック・セレスタ＆ハープの透明感グリッサンド）
        //   高次倍音は打鍵直後40msだけ繊細にきらめいて急速減衰させ、余韻は純粋で澄んだサイン波のみを残す。
        static const float freqs[10] = {
            523.25f, 587.33f, 659.25f, 783.99f, 880.00f,
            1046.50f, 1174.66f, 1318.51f, 1567.98f, 2093.00f
        };
        for (int i = 0; i < nSamples; ++i)
        {
            const float t = (float) i / (float) seSr;
            float sL = 0.0f, sR = 0.0f;
            for (int n = 0; n < 10; ++n)
            {
                const float dt = t - (float) n * 0.072f;
                if (dt > 0.0f)
                {
                    const float atk = softAtk (dt, 0.007f);
                    const float w = twoPi * freqs[n] * dt;
                    const float fund = std::sin (w) * std::exp (-3.4f * dt);
                    const float bell = (0.16f * std::sin (w * 2.0f) + 0.06f * std::sin (w * 4.0f)) * std::exp (-24.0f * dt);
                    const float tone = (fund + bell) * atk;
                    const float pan = 0.22f + 0.56f * ((n % 2 == 0) ? ((float) n / 9.0f) : (1.0f - (float) n / 9.0f));
                    sL += tone * (1.0f - pan);
                    sR += tone * pan;
                }
            }
            L[i] = sL;
            R[i] = sR;
        }
    }
    else if (index == 2)
    {
        // SE 2: ●ドラム（ホワイトノイズ不使用のアコースティック・ティンパニロール → 温かいブラス＆ローズのファンファーレ和音）
        //   旧版のホワイトノイズ連打＋波形クリップ（「壊れたスピーカーのバリバリ音」）を完全撤廃し、
        //   丸く温かいティンパニ膜モード共鳴のロールから、澄んだメジャー9thファンファーレ和音へ解決する。
        const int numHits = 18;
        const float rollDur = 1.02f;
        for (int i = 0; i < nSamples; ++i)
        {
            const float t = (float) i / (float) seSr;
            float sL = 0.0f, sR = 0.0f;

            // 0.00s .. 1.02s: ティンパニ／タムのマレット連打ロール（ノイズ一切なし）
            if (t < rollDur + 0.18f)
            {
                for (int h = 0; h < numHits; ++h)
                {
                    const float u = (float) h / (float) numHits;
                    const float hitTime = u * rollDur;
                    const float dt = t - hitTime;
                    if (dt > 0.0f && dt < 0.14f)
                    {
                        const float f0 = (h % 2 == 0) ? (130.81f + u * 18.0f) : (164.81f + u * 22.0f);
                        const float pitchEnv = 1.0f + 0.24f * std::exp (-48.0f * dt);
                        const float w = twoPi * f0 * pitchEnv * dt;
                        const float membrane = std::sin (w) * std::exp (-22.0f * dt)
                                             + 0.22f * std::sin (w * 1.59f) * std::exp (-45.0f * dt);
                        const float vel = 0.35f + 0.65f * u;
                        const float hit = membrane * softAtk (dt, 0.004f) * vel;
                        const float pan = (h % 2 == 0) ? 0.35f : 0.65f;
                        sL += hit * (1.0f - pan);
                        sR += hit * pan;
                    }
                }
            }

            // 1.05s .. 2.10s: 温かいファンファーレ和音（C4 - G4 - B4 - D5 - E5）
            if (t >= 1.05f)
            {
                const float dt = t - 1.05f;
                const float atk = softAtk (dt, 0.012f);
                static const float chord[5] = { 261.63f, 392.00f, 493.88f, 587.33f, 659.25f };
                static const float pans[5]  = { 0.50f,   0.30f,   0.70f,   0.38f,   0.62f   };
                const float envFund = std::exp (-2.6f * dt);
                const float envHarm = std::exp (-12.0f * dt);
                for (int k = 0; k < 5; ++k)
                {
                    const float w = twoPi * chord[k] * dt;
                    const float wDetune = twoPi * (chord[k] * 1.0015f) * dt;
                    const float voice = (0.55f * (std::sin (w) + std::sin (wDetune)) * envFund
                                       + 0.22f * std::sin (w * 2.0f) * envHarm
                                       + 0.07f * std::sin (w * 3.0f) * envHarm) * atk;
                    sL += voice * (1.0f - pans[k]);
                    sR += voice * pans[k];
                }
            }
            L[i] = sL;
            R[i] = sR;
        }
    }
    else if (index == 3)
    {
        // SE 3: ◆ベル（上品で丸みのあるビブラフォン・2音ピンポンチャイム）
        for (int i = 0; i < nSamples; ++i)
        {
            const float t = (float) i / (float) seSr;
            float sL = 0.0f, sR = 0.0f;
            const float tremL = 0.88f + 0.12f * std::sin (twoPi * 5.2f * t);
            const float tremR = 0.88f + 0.12f * std::cos (twoPi * 5.2f * t);

            // 第1音: A4 + E5 (温かい5度ハーモニー)
            {
                const float atk1 = softAtk (t, 0.008f);
                const float w1a = twoPi * 440.00f * t;
                const float w1b = twoPi * 659.25f * t;
                const float tone1 = (0.45f * std::sin (w1a) + 0.55f * std::sin (w1b)) * std::exp (-3.2f * t)
                                  + 0.14f * std::sin (w1b * 2.0f) * std::exp (-24.0f * t);
                sL += tone1 * atk1 * tremL * 0.62f;
                sR += tone1 * atk1 * tremR * 0.42f;
            }
            // 第2音: D4 + F#4 + D5 (柔らかく落ち着く解決和音)
            if (t >= 0.36f)
            {
                const float dt = t - 0.36f;
                const float atk2 = softAtk (dt, 0.009f);
                const float w2a = twoPi * 293.66f * dt;
                const float w2b = twoPi * 440.00f * dt;
                const float w2c = twoPi * 587.33f * dt;
                const float tone2 = (0.35f * std::sin (w2a) + 0.30f * std::sin (w2b) + 0.45f * std::sin (w2c)) * std::exp (-2.5f * dt)
                                  + 0.12f * std::sin (w2c * 2.0f) * std::exp (-22.0f * dt);
                sL += tone2 * atk2 * tremL * 0.44f;
                sR += tone2 * atk2 * tremR * 0.64f;
            }
            L[i] = sL;
            R[i] = sR;
        }
    }

    // ★ 全4種共通：ピーク正規化＆静音シーリング（最大ピーク 0.12f ≈ -18.4 dBFS に統一し、耳障りな爆音やクリップ歪みを100%防止）
    float maxPk = 0.0f;
    for (int i = 0; i < nSamples; ++i)
        maxPk = juce::jmax (maxPk, juce::jmax (std::abs (L[i]), std::abs (R[i])));

    const float targetPeak = (index == 0) ? 0.11f : 0.12f; // -19.1 dBFS ~ -18.4 dBFS（歌声の邪魔をしない上品なBGM音量）
    const float scale = (maxPk > 1.0e-5f) ? (targetPeak / maxPk) : 0.0f;
    const int fadeOutLen = juce::jmin (nSamples / 4, (int) (0.065 * seSr));
    const int fadeStart  = nSamples - fadeOutLen;

    for (int i = 0; i < nSamples; ++i)
    {
        float envOut = scale;
        if (i >= fadeStart && fadeOutLen > 0)
        {
            const float u = (float) (i - fadeStart) / (float) fadeOutLen;
            envOut *= 0.5f * (1.0f + std::cos (juce::MathConstants<float>::pi * u));
        }
        L[i] *= envOut;
        R[i] *= envOut;
    }

    liveSeBufs[index].copyFrom (0, 0, tmpSe, 0, 0, nSamples);
    liveSeBufs[index].copyFrom (1, 0, tmpSe, 1, 0, nSamples);
    liveSeBuildState[(size_t) index].store (2, std::memory_order_release);
}

void VocalGzzioProcessor::updateParameters()
{
    const auto sr = currentSampleRate;
    auto p = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    auto toGain = [] (float db) { return juce::Decibels::decibelsToGain (db); };

    // v2.8.0: ここは processBlock から毎ブロック呼ばれる。makeXxx (ヒープ確保)
    // ではなく ArrayCoefficients (確保なし) を使う。→ PluginProcessor.h の ACoefs 参照
    // v5.8.0: 128サンプル等の小バッファASIO環境で毎コールバック11基のIIR双二次フィルタ係数を
    // 再設計する無駄を省くため、パラメータ値・サンプルレート・モードが変化した時のみ係数を更新する。
    const int  eraNow  = (legacyEcoGate.load (std::memory_order_relaxed) && legacyVersionId.load (std::memory_order_relaxed) > 0)
                             ? legacyVersionEra.load (std::memory_order_relaxed) : 690;
    const int  srcMode = (eraNow >= 210) ? (int) apvts.getRawParameterValue ("src_mode")->load() : 0;
    const auto prof    = sourceProfile (srcMode);

    const float curLowcut = p ("lowcut");
    const float curMud    = p ("mud");
    const float curHarsh  = p ("harsh");
    const float curPres   = p ("presence");
    const float curAir    = p ("air");
    const bool  srOrModeChanged = (std::abs (sr - paramCacheSr) > 0.5 || srcMode != paramCacheSrcMode || eraNow != paramCacheEra);

    mud2On = (eraNow >= 310) && (prof.mudHz2 > 1.0f);
    dsDetect2Hz = (eraNow >= 310) ? prof.dsDetectHz2 : 0.0f;
    if (dsDetect2Hz > 1.0f)
    {
        dsDipHzNow = prof.dsDipHz2;
        dsDipQNow  = prof.dsDipQ2;
    }

    if (srOrModeChanged || curLowcut != paramCacheLowcut || curMud != paramCacheMud
        || curHarsh != paramCacheHarsh || curPres != paramCachePres || curAir != paramCacheAir)
    {
        paramCacheSr      = sr;
        paramCacheSrcMode = srcMode;
        paramCacheEra     = eraNow;
        paramCacheLowcut  = curLowcut;
        paramCacheMud     = curMud;
        paramCacheHarsh   = curHarsh;
        paramCachePres    = curPres;
        paramCacheAir     = curAir;

        *hpf.state      = ACoefs::makeHighPass   (sr, curLowcut, 0.707f);
        *mud.state      = ACoefs::makePeakFilter (sr, prof.mudHz,   prof.mudQ,   toGain (curMud));
        *harsh.state    = ACoefs::makePeakFilter (sr, prof.harshHz, prof.harshQ, toGain (curHarsh));
        *presence.state = ACoefs::makePeakFilter (sr, prof.presHz,  prof.presQ,  toGain (curPres));
        *air.state      = ACoefs::makeHighShelf  (sr, prof.airHz,   0.707f,      toGain (curAir));
        *deessDetectHP.state = ACoefs::makeHighPass (sr, prof.dsDetectHz, 0.9f);

        if (mud2On)
            *mud2.state = ACoefs::makePeakFilter (sr, prof.mudHz2, prof.mudQ2, toGain (curMud));
        if (dsDetect2Hz > 1.0f)
            *deessDetectBP2.state = ACoefs::makeBandPass (sr, dsDetect2Hz, 1.1f);
    }

    // なめらか(Resonance)の見張る範囲。モードが変わったときだけ組み直す。
    // Tamer::prepare は固定長配列に係数を書くだけで確保は起きないので、
    // 音声コールバックの中から呼んでも安全（dsp_noalloc で確認している）。
    if (srcMode != resModeNow)
    {
        resModeNow = srcMode;
        resTamer.prepare (sr, prof.resLoHz, prof.resHiHz);
    }
    // ディエッサーの棚と、歌かどうかの判定を音声側へ渡す
    dsShelfHzNow  = prof.dsShelfHz;
    srcVoiceOnly  = prof.voiceOnly;
    srcBreathOk   = prof.breathOk;
    srcSpaceOk    = prof.spaceOk;
    srcPitchOk    = prof.pitchOk;      // v3.1 ピッチ系だけ別扱い
    srcPickOk     = prof.pickOk;       // v3.1 ピックおさえ（アコギだけ）
    srcDnScale    = prof.dnScale;      // v3.1 使いかたごとのノイズ除去の効き

    // ---- v3.0「つぶさない」がONのときだけ効く量（0=いつもの声量、1=張っている）
    // なぜ「しきい値を上げる」のか:
    //   圧縮は「しきい値を超えたぶんを 1/比率 に縮める」。声を張る＝入力が上がる
    //   ＝超える量が増える＝**縮められる量も増える**。だから張るほど詰まる。
    //   張っている間だけしきい値を持ち上げれば、いつもの声量での効き（まとまり）は
    //   そのままに、張ったところだけ縮められずに抜ける。
    //   比率も少し寝かせる（4.0→2.8 / 2.5→1.6）。しきい値だけだと、超えた瞬間に
    //   同じ急さで潰れるので「壁に当たった」感じが残るため。
    // ---- v3.0「つぶさない」＋ v5.5.0「声量・抑揚幅モード」
    // 旧版では comp1(4.0:1) × comp2(2.5:1) = 10.0:1 の直列強圧縮になっていたため、
    // 「10割の声量で歌っても7割くらいにしか出ない」頭打ち感が発生していた。
    // 標準でも音楽的な比率（2.75:1 × 2.0:1）へ緩和し、「🎤抑揚10割開放 (exprMode=1)」または「つぶさない」ON時は
    // しきい値を +7.5 dB 持ち上げつつ比率を ~1.6:1 × ~1.3:1 まで寝かせて歌の熱量をそのまま開放する。
    const int exprMode = (eraNow >= 550 && ! selfTestRunning.load (std::memory_order_relaxed))
                             ? vocalExprMode.load (std::memory_order_relaxed) : 0;
    const float baseCg = (apvts.getRawParameterValue ("crush_on")->load() > 0.5f) ? crushGuard : 0.0f;
    const float cg = (exprMode == 1) ? juce::jmax (baseCg, 0.92f)
                   : (exprMode == 2) ? (baseCg * 0.25f)
                                     : baseCg;

    // comp1: fast peak catcher
    const float c1 = p ("comp1") * 0.01f;
    const float exprThr1 = (exprMode == 2) ? -2.5f : 0.0f;
    comp1.setThreshold (juce::jmap (c1, -8.0f, -29.0f) + 7.5f * cg + exprThr1);
    comp1.setRatio (juce::jmax (1.25f, (exprMode == 2 ? 3.2f : 2.75f) - 1.20f * cg));
    comp1.setAttack  (juce::jmax (1.0f, p ("attack") * (exprMode == 1 ? 0.75f : 0.5f)));
    comp1.setRelease (p ("release") * 0.6f);

    // comp2: slow leveller
    const float c2 = p ("comp2") * 0.01f;
    const float exprThr2 = (exprMode == 2) ? -3.0f : 0.0f;
    comp2.setThreshold (juce::jmap (c2, -10.0f, -33.5f) + 7.5f * cg + exprThr2);
    comp2.setRatio (juce::jmax (1.20f, (exprMode == 2 ? 2.4f : 2.00f) - 0.72f * cg));

    makeup.setGainDecibels (p ("makeup"));

    // ---- reverb types: legacy "normal" keeps the exact pre-1.4 sound ----
    // Vocal-practice values (2026 sources): Plate = the lead-vocal workhorse,
    // bright/dense; Hall = long, 30 ms predelay for ballads; Room = short and
    // close; Spring = band-limited boingy vintage; Shimmer = +1 oct sparkle in
    // the tail. Wet path always gets HPF/LPF so tails never turn muddy.
    {
        const int  type  = (int) apvts.getRawParameterValue ("rev_type")->load();
        const float s    = juce::jlimit (0.0f, 1.0f, p ("revsize") * 0.01f);
        const float rmix = juce::jlimit (0.0f, 1.0f, p ("revmix") * 0.01f);
        const bool  ecoNoIr = dawLiveEcoMode.load (std::memory_order_relaxed) && ! selfTestRunning.load (std::memory_order_relaxed);

        struct RevDef { float roomLo, roomHi, damp, width, hpHz, lpHz; };
        static const RevDef defs[7] = {
            { 0.00f, 1.00f, 0.55f, 1.0f,    20.0f, 20000.0f },   // normal (legacy)
            { 0.22f, 0.52f, 0.65f, 0.7f,   250.0f,  7500.0f },   // room
            { 0.42f, 0.74f, 0.30f, 1.0f,   300.0f,  9500.0f },   // plate
            { 0.62f, 0.94f, 0.45f, 1.0f,   250.0f,  8000.0f },   // hall
            { 0.85f, 1.00f, 0.50f, 1.0f,   200.0f,  6000.0f },   // church
            { 0.26f, 0.55f, 0.38f, 0.6f,   220.0f,  4500.0f },   // spring (narrow band)
            { 0.72f, 1.00f, 0.22f, 1.0f,   300.0f,  9000.0f }    // shimmer (open top)
        };
        // v4.0.0: 7以上は「へや」。DAWライブ超低負荷モード時は軽量タンク(Plate=2)へ自動切替する。
        const RevDef& d = defs[(type >= kHeyaFirst && ! ecoNoIr) ? 0 : (type >= kHeyaFirst ? 2 : juce::jlimit (0, 6, type))];
        if (type >= kHeyaFirst && eraNow >= 400 && ! ecoNoIr)
        {
            if (heyaReady.load())
            {
                // 実際に選ばれた部屋だけをオンデマンド構築（事前確保済みのためヒープ確保ゼロ）
                heyaRev.ensureRoomBuilt (type - kHeyaFirst);
                heyaRev.setRoom (type - kHeyaFirst);
                heyaRev.setSize (s);
            }
        }

        const int effRevKey = type + (ecoNoIr ? 1000 : 0);
        if (srOrModeChanged || effRevKey != paramCacheRevType || s != paramCacheRevSize || rmix != paramCacheRevMix)
        {
            paramCacheRevType = effRevKey;
            paramCacheRevSize = s;
            paramCacheRevMix  = rmix;

            juce::dsp::Reverb::Parameters rp;
            rp.roomSize = juce::jmap (s, d.roomLo, d.roomHi);
            rp.damping  = d.damp;
            rp.width    = d.width;
            // ON/OFFは共通の出口で12msフェード。ここで即座にゼロへ飛ばさない。
            rp.wetLevel = rmix;
            rp.dryLevel = 0.0f;   // dry stays in the main buffer; reverb runs on a wet-only copy
            reverb.setParameters (rp);

            *revHPF.state = ACoefs::makeHighPass (sr, d.hpHz, 0.707f);
            *revLPF.state = ACoefs::makeLowPass  (sr, d.lpHz, 0.707f);
        }
    }

    // ---- v1.4.0 megaphone: band-pass + horn resonance, drive applied per sample ----
    {
        const int   type = (int) apvts.getRawParameterValue ("mega_type")->load();
        const float amt  = juce::jlimit (0.0f, 1.0f, p ("mega_amt") * 0.01f);

        if (srOrModeChanged || type != paramCacheMegaType || amt != paramCacheMegaAmt)
        {
            paramCacheMegaType = type;
            paramCacheMegaAmt  = amt;
            struct MegaDef { float hpHz, lpHz, pkHz, pkQ, pkDbMax; };
            static const MegaDef mdefs[3] = {
                { 500.0f, 4000.0f, 1500.0f, 2.0f, 6.0f },   // bullhorn
                { 300.0f, 3400.0f, 1200.0f, 1.5f, 4.0f },   // radio
                { 200.0f, 3000.0f, 1000.0f, 1.0f, 3.0f }    // lo-fi
            };
            const MegaDef& m = mdefs[juce::jlimit (0, 2, type)];
            *megaHP.state   = ACoefs::makeHighPass   (sr, m.hpHz, 0.707f);
            *megaLP.state   = ACoefs::makeLowPass    (sr, m.lpHz, 0.707f);
            *megaPeak.state = ACoefs::makePeakFilter (sr, m.pkHz, m.pkQ,
                                  toGain (m.pkDbMax * amt));
        }
    }

    // ---- v1.4.0 chorus ----
    {
        const bool  on  = apvts.getRawParameterValue ("cho_on")->load() > 0.5f;
        const float amt = juce::jlimit (0.0f, 1.0f, p ("cho_amt") * 0.01f);
        if (srOrModeChanged || on != paramCacheChoOn || amt != paramCacheChoAmt)
        {
            paramCacheChoOn  = on;
            paramCacheChoAmt = amt;
            chorus.setRate (0.8f);
            chorus.setDepth (0.15f + amt * 0.25f);
            chorus.setMix (on ? amt * 0.5f : 0.0f);
        }
    }

    // ---- v5.1.0 柱③：🎙️ ゼロ遅延・名機マイク・モデリング（0=OFF, 1=800G真空管, 2=U87王道, 3=SM7B配信, 4=ASMR極艶） ----
    {
        const int mm = (eraNow >= 510) ? micModelMode.load (std::memory_order_relaxed) : 0;
        if (mm > 0 && (mm != micModLastMode || std::abs (sr - micModLastSr) > 1.0))
        {
            micModLastMode = mm;
            micModLastSr   = sr;
            const double safeSr = juce::jmax (16000.0, sr);
            const float maxF    = (float) (safeSr * 0.44);
            struct MicProfile { float hpHz, bodyHz, bodyQ, bodyDb, presHz, presQ, presDb, airHz, airDb; };
            static const MicProfile kProfiles[4] = {
                // 1: ✨ 800G 真空管 (Sony C-800G 風 — 10.5kHz シルクエアー＋すっきり中低域＋真空管2次倍音)
                { 65.0f, 255.0f, 1.15f, -1.6f, 3800.0f, 0.90f, +1.8f, 10500.0f, +4.2f },
                // 2: 👑 U87 王道 (Neumann U87 Ai 風 — 185Hz 胸声の厚み＋2.6kHz 王道ボーカルの芯)
                { 75.0f, 185.0f, 0.90f, +1.6f, 2600.0f, 0.85f, +2.4f,  9500.0f, +1.5f },
                // 3: 📻 SM7B 配信 (Shure SM7B 風 — タイトな低域＋放送局の温かみ＋4kHz耳痛緩和)
                { 85.0f, 155.0f, 1.00f, +2.2f, 2850.0f, 1.05f, +2.1f,  7500.0f, -1.2f },
                // 4: 💎 ASMR 極艶 (耳元リボン＆超高域ブレス — 140Hz 近接感＋3.2kHz 刺さり緩和＋11.5kHz 極艶エアー)
                { 55.0f, 140.0f, 0.90f, +2.0f, 3200.0f, 1.30f, -2.0f, 11500.0f, +4.8f }
            };
            const auto& mp = kProfiles[juce::jlimit (0, 3, mm - 1)];
            const auto cSub  = ACoefs::makeHighPass   (safeSr, juce::jmin (mp.hpHz,   maxF), 0.707f);
            const auto cBody = ACoefs::makePeakFilter (safeSr, juce::jmin (mp.bodyHz, maxF), mp.bodyQ, toGain (mp.bodyDb));
            const auto cPres = ACoefs::makePeakFilter (safeSr, juce::jmin (mp.presHz, maxF), mp.presQ, toGain (mp.presDb));
            const auto cAir  = ACoefs::makeHighShelf  (safeSr, juce::jmin (mp.airHz,  maxF), 0.707f,   toGain (mp.airDb));
            for (int ch = 0; ch < 2; ++ch)
            {
                *micModSub[ch].coefficients  = cSub;
                *micModBody[ch].coefficients = cBody;
                *micModPres[ch].coefficients = cPres;
                *micModAir[ch].coefficients  = cAir;
            }
        }
        else if (mm == 0 && micModLastMode != 0)
        {
            micModLastMode = 0;
            for (int ch = 0; ch < 2; ++ch)
            {
                micModSub[ch].reset();
                micModBody[ch].reset();
                micModPres[ch].reset();
                micModAir[ch].reset();
                micModDc[ch] = 0.0f;
            }
        }
    }

    // ---- 次世代進化②：🎭 ゼロ遅延・1人デュエット「声キャラ瞬間モーフィング」（0=OFF, 1=💎クール低音, 2=🌸スイート高音, 3=🌙ウィスパー吐息, 4=🔥パワフルロック） ----
    {
        const int vcp = (eraNow >= 550) ? vocalCharPreset.load (std::memory_order_relaxed) : 0;
        if (vcp > 0 && (vcp != vocalCharLastPreset || std::abs (sr - vocalCharLastSr) > 1.0))
        {
            vocalCharLastPreset = vcp;
            vocalCharLastSr     = sr;
            const double safeSr = juce::jmax (16000.0, sr);
            const float maxF    = (float) (safeSr * 0.44);
            struct CharProfile { float f1Hz, f1Q, f1Db, f2Hz, f2Q, f2Db, f3Hz, f3Q, f3Db, isShelf3; };
            static const CharProfile kCharProfiles[4] = {
                // 1: 💎 クール低音 (イケボ／少年低音フォルマント — 胸鳴り230Hz強化＋第2フォルマント下方シフト)
                {  230.0f, 1.05f, +3.8f, 1380.0f, 1.25f, +2.8f, 2550.0f, 1.35f, -3.5f, 0.0f },
                // 2: 🌸 スイート高音 (カワボ／アイドル艶フォルマント — 低域240Hz軽やか化＋第1/第2フォルマント上方シフト)
                {  240.0f, 1.05f, -3.6f,  740.0f, 1.20f, +2.2f, 2750.0f, 1.25f, +3.8f, 0.0f },
                // 3: 🌙 ウィスパー吐息 (バラード／ASMR吐息強調 — 1.15kHz芯を柔らげ＋3.9kHz/8.2kHzシルキーブレス開放)
                { 1150.0f, 1.20f, -2.8f, 3900.0f, 1.10f, +2.8f, 8200.0f, 0.707f, +4.2f, 1.0f },
                // 4: 🔥 パワフルロック (アニソン／ロック芯 — 190Hzボワつき整理＋1.75kHz/3.35kHzエッジ＆倍音ドライブ)
                {  190.0f, 1.10f, -2.5f, 1750.0f, 1.25f, +3.5f, 3350.0f, 1.15f, +3.0f, 0.0f }
            };
            const auto& cp = kCharProfiles[juce::jlimit (0, 3, vcp - 1)];
            const auto coef0 = ACoefs::makePeakFilter (safeSr, juce::jmin (cp.f1Hz, maxF), cp.f1Q, toGain (cp.f1Db));
            const auto coef1 = ACoefs::makePeakFilter (safeSr, juce::jmin (cp.f2Hz, maxF), cp.f2Q, toGain (cp.f2Db));
            const auto coef2 = (cp.isShelf3 > 0.5f)
                                   ? ACoefs::makeHighShelf  (safeSr, juce::jmin (cp.f3Hz, maxF), cp.f3Q, toGain (cp.f3Db))
                                   : ACoefs::makePeakFilter (safeSr, juce::jmin (cp.f3Hz, maxF), cp.f3Q, toGain (cp.f3Db));
            for (int ch = 0; ch < 2; ++ch)
            {
                *vocalCharBands[0][ch].coefficients = coef0;
                *vocalCharBands[1][ch].coefficients = coef1;
                *vocalCharBands[2][ch].coefficients = coef2;
            }
        }
        else if (vcp == 0 && vocalCharLastPreset != 0)
        {
            vocalCharLastPreset = 0;
            for (int b = 0; b < 3; ++b)
                for (int ch = 0; ch < 2; ++ch)
                    vocalCharBands[b][ch].reset();
            meterVocalCharDb.store (0.0f, std::memory_order_relaxed);
        }
    }
}

//==============================================================================
bool VocalGzzioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in  = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (isStandalone())
        return out.size() >= 1 && out.size() <= 16 && in.size() <= 16;
    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;
    // v5.4.1: DAW のモノラルボーカルトラックにステレオ空間系プラグインとして挿す「1ch入力 → 2ch出力」に正式対応
    return in == out || (in == juce::AudioChannelSet::mono() && out == juce::AudioChannelSet::stereo());
}

// v2.6.0: ブロック全体が有限か(NaN/Infを含まないか)を1回の加算走査で調べる。
// |x| の合計は打ち消し合わないので、どこかに NaN/Inf があれば合計も非有限になる。
// (全サンプル有限なのに合計だけ溢れるのは 1e38 級の壊れた音だけ = 検出して正解)
static inline bool gzBlockFinite (const float* p, int n) noexcept
{
    float acc = 0.0f;
    for (int i = 0; i < n; ++i) acc += std::abs (p[i]);
    return std::isfinite (acc);
}

// v5.8.0: 128サンプルASIOコールバックのCPUスパイクを防ぐ高速・連続・分割不変 dB 変換（誤差 < 0.01 dB）
static inline float gzFastGainToDb (float x, float minusInfDb = -80.0f) noexcept
{
    if (! (x > 1.0e-6f))
        return minusInfDb;
    std::uint32_t bits = 0;
    std::memcpy (&bits, &x, sizeof (float));
    const float exp2Val = (float) ((int) ((bits >> 23) & 0xFFu) - 127);
    bits = (bits & 0x007FFFFFu) | 0x3F800000u;
    float m = 1.0f;
    std::memcpy (&m, &bits, sizeof (float)); // m in [1, 2)
    const float u = m - 1.0f;
    // log2(1 + u) 4次ミニマックス多項式
    const float log2m = u * (1.4425449f + u * (-0.7181452f + u * (0.4575491f - 0.1819488f * u)));
    const float db = (exp2Val + log2m) * 6.0205999f;
    return db > minusInfDb ? db : minusInfDb;
}

static inline float gzFastDbToGain (float db) noexcept
{
    if (db <= -90.0f)
        return 0.0f;
    const float y = juce::jlimit (-24.0f, 24.0f, db * 0.16609640f); // db * log2(10)/20
    const int   i = (int) std::floor (y);
    const float f = y - (float) i; // f in [0, 1)
    // 2^f 4次ミニマックス多項式（境界 2^0 = 1.0, 2^1 = 2.0 連続）
    const float pow2f = 1.0f + f * (0.6931531f + f * (0.2401536f + f * (0.0558282f + 0.0108651f * f)));
    const std::uint32_t expBits = (std::uint32_t) ((i + 127) << 23);
    float scale = 1.0f;
    std::memcpy (&scale, &expBits, sizeof (float));
    return scale * pow2f;
}

void VocalGzzioProcessor::processBlock (juce::AudioBuffer<float>& fullBuffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int totalCh = fullBuffer.getNumChannels();
    const int numSamples = fullBuffer.getNumSamples();
    if (totalCh <= 0 || numSamples <= 0)
    {
        processMidiSwitches (midi);
        updateParameters();
        return;
    }
    struct OuterProcessSpinGuard
    {
        juce::SpinLock& lock;
        bool engaged;
        OuterProcessSpinGuard (juce::SpinLock& l, bool shouldEngage) noexcept : lock (l), engaged (shouldEngage)
        {
            if (engaged) lock.enter();
        }
        ~OuterProcessSpinGuard() noexcept
        {
            if (engaged) lock.exit();
        }
    };
    OuterProcessSpinGuard outerDspGuard (dspProcessSpinLock, ! dawHealthInSplit);
    if (! dawHealthInSplit)
    {
        drainPendingAudioResetLocked();
        dawHealth.beginCallback (numSamples, currentSampleRate);
    }

    // ホストが prepareToPlay の想定を超える巨大バッファ（オフライン書き出し・可変バッファモード等）を
    // 渡してきた場合でも、事前確保済みの preparedBlockSize 単位へ分割処理することでヒープ確保ゼロ・配列外参照ゼロを保証する。
    // 外側の1コールバック全体で dawHealth を計測し、再帰サブブロックでのホスト間隔誤検知を防ぐ。
    if (preparedBlockSize > 0 && numSamples > preparedBlockSize)
    {
        dawHealthInSplit = true;
        emptyMidiScratch.clear();
        const int nCh = juce::jmin (totalCh, 32);
        for (int offset = 0; offset < numSamples; offset += preparedBlockSize)
        {
            const int chunkLen = juce::jmin (preparedBlockSize, numSamples - offset);
            float* chPtrs[32] = {};
            for (int c = 0; c < nCh; ++c)
                chPtrs[c] = fullBuffer.getWritePointer (c, offset);
            juce::AudioBuffer<float> subBuf (chPtrs, nCh, chunkLen);
            processBlock (subBuf, offset == 0 ? midi : emptyMidiScratch);
        }
        dawHealthInSplit = false;
        dawHealth.endCallback();
        return;
    }
    const int numCh = juce::jmin (totalCh, 2);
    juce::AudioBuffer<float> buffer (fullBuffer.getArrayOfWritePointers(), numCh, numSamples);

    // ---- v3.0 モジュールのON/OFF ----
    // ここでこのブロックぶんの「渡し具合」を決めてしまう。以降の save/restore は
    // その値を読むだけなので、同じモジュールが離れた2か所にあっても足並みが揃う。
    // v3.0-c「くらべる」: 押している**間だけ**8つとも素通しにする。
    //  ★パラメータは1つも書き換えない。書き換えると、押した瞬間にホストの
    //   オートメーションが動き、離す前に保存やプリセット切替が起きると
    //   「全部OFFのまま保存された」事故になる。専用のフラグで切るのが安全。
    //   渡しは ModuleChain の 10ms クロスフェードに乗るので、プチッと言わない。
    const bool cmp = compareBypass.load (std::memory_order_relaxed);
    // v3.1「1つずつ」画面の くらべる は、その1枚だけを渡しにする。
    const int  cmpOne = compareOne.load (std::memory_order_relaxed);
    for (int m = 0; m < gz::ModuleChain::Count; ++m)
        mods.setOn (m, ! cmp && m != cmpOne
                       && apvts.getRawParameterValue (gz::ModuleChain::paramId (m))->load() > 0.5f);
    mods.beginBlock (numSamples);

    // ---- v3.0「つぶさない」----
    // 「音量が上がったときに音が潰れないようにするモード」。
    // crushGuard は前のブロックで測った張り具合(0..1)。OFF のときは 0 なので、
    // 掛かる場所すべてが今までと**同じ式**になる（＝1サンプルも変わらない）。
    // 🕰️ 世代タイムマシン・省負荷ゲート: 旧バージョンが選ばれているときは、
    // その世代以降に追加されたDSPステージを丸ごと休止させて当時の軽快なCPU負荷を再現する。
    const int   eraNow  = (legacyEcoGate.load (std::memory_order_relaxed) && legacyVersionId.load (std::memory_order_relaxed) > 0)
                              ? legacyVersionEra.load (std::memory_order_relaxed) : 820;
    const bool  dawEcoNow = dawLiveEcoMode.load (std::memory_order_relaxed)
                         && ! selfTestRunning.load (std::memory_order_relaxed);
    const bool  crushOn = (eraNow >= 300) && (apvts.getRawParameterValue ("crush_on")->load() > 0.5f);
    const float crushCg = crushOn ? crushGuard : 0.0f;

    // v8.2.0 プラグイン前段（AG03・ASIOバッファ不足プツプツ・電子ビープピピピ・前段ADC飽和）完全読み取り専用監視
    if (eraNow >= 820 && ! selfTestRunning.load (std::memory_order_relaxed))
    {
        upstreamMonitor.observeRawInput (buffer.getReadPointer (0),
                                         numCh > 1 ? buffer.getReadPointer (1) : nullptr,
                                         numSamples, currentSampleRate);
    }

    // ---- v2.6.0 入力の防火壁 ＋ v4.8.1 32bitフロート機(ZOOM UAC-232/432・Steinberg URX等)の0dBFS超え自動ヘッドルーム制御 ----
    // ホストや他のプラグインから NaN/Inf が一度でも流れ込むと、内部の再帰状態が汚染されるため入口で 0 に置き換える。
    // また、32bitフロート対応インターフェース(ZOOM UAC-232/432等)でゲイン調整なしに大声を出して |x| > 1.0f (+0dBFS超え) の
    // 浮動小数点信号がそのまま入ってきても絶対にクリップしないよう、0dBFS超えを検知した瞬間だけ滑らかに自動パッドを入れる。
    // (通常の16/24bit整数インターフェースでは |x| <= 1.0f のため 1サンプルも変化しない)
    // v5.4.1: 1ch入力→2ch出力のVST3構成では ch1 側が未初期化の出力専用バッファになるため、
    // 有効な入力チャンネル (0..sanitizeCh-1) のみを検査・パッドし、出力専用chは先にゼロクリアする。
    const int activeInCh = juce::jlimit (0, totalCh, getTotalNumInputChannels());
    const int sanitizeCh = activeInCh > 0 ? activeInCh : totalCh;
    float blockMaxIn = 0.0f;
    for (int ch = 0; ch < sanitizeCh; ++ch)
    {
        float* p = fullBuffer.getWritePointer (ch);
        if (! gzBlockFinite (p, numSamples))
        {
            for (int i = 0; i < numSamples; ++i)
                if (! std::isfinite (p[i])) p[i] = 0.0f;
        }
        for (int i = 0; i < numSamples; ++i)
        {
            const float a = std::abs (p[i]);
            if (a > blockMaxIn) blockMaxIn = a;
        }
    }
    for (int ch = sanitizeCh; ch < totalCh; ++ch)
        fullBuffer.clear (ch, 0, numSamples);
    if (blockMaxIn > 1.0f || floatPadGain < 0.9999f)
    {
        const float targetPad = (blockMaxIn > 1.0f) ? juce::jlimit (0.05f, 1.0f, 0.92f / blockMaxIn) : 1.0f;
        if (targetPad < floatPadGain)
            floatPadGain = targetPad; // 0dBFS超えの突発入力には即時追従してクリップを完全阻止
        else
            floatPadGain += 0.04f * (targetPad - floatPadGain); // 通常域へ戻ったら滑らかに復帰
        if (floatPadGain > 0.9995f) floatPadGain = 1.0f;

        for (int ch = 0; ch < sanitizeCh; ++ch)
            juce::FloatVectorOperations::multiply (fullBuffer.getWritePointer (ch), floatPadGain, numSamples);
    }

    // ---- v4.8.0 マイク入力の中央寄せルーティング（全インターフェース IN1〜IN4・多ch完全対応） ----
    // Roland Rubix 22/24/44、Yamaha AG03/06、Steinberg UR22C/UR44C、Focusrite Scarlett Solo/2i2/4i4、
    // MOTU M2/M4、SSL 2、Universal Audio Volt、RME Fireface 等を単体起動版(Standalone)で使う際、
    // 入力1〜4のどこにXLRマイクが挿さっていても、有効なマイク入力を両耳の中央(L=R)へ揃え、
    // 空いている反対chのプリアンプ熱雑音やDCオフセットの混入を入口で遮断する。
    if (numCh >= 2 && ! selfTestRunning.load (std::memory_order_relaxed))
    {
        const int availIn = juce::jmin (totalCh, juce::jmax (1, getTotalNumInputChannels()));
        if (availIn == 1)
        {
            autoCenterCh.store (0, std::memory_order_relaxed);
            juce::FloatVectorOperations::copy (buffer.getWritePointer (1), buffer.getReadPointer (0), numSamples);
        }
        else
        {
            const int routeMode = inputRouteMode.load (std::memory_order_relaxed);
            if (routeMode == 1) // IN 1 (左マイク固定)
            {
                autoCenterCh.store (0, std::memory_order_relaxed);
                juce::FloatVectorOperations::copy (buffer.getWritePointer (1), buffer.getReadPointer (0), numSamples);
            }
            else if (routeMode == 2) // IN 2 (右マイク固定 / Scarlett Solo 4th Gen XLR等)
            {
                autoCenterCh.store (1, std::memory_order_relaxed);
                juce::FloatVectorOperations::copy (buffer.getWritePointer (0), buffer.getReadPointer (1), numSamples);
            }
            else if (routeMode == 5) // IN 3 (Rubix 44 / UR44C / Scarlett 4i4 / MOTU M4 等の3ch目マイク)
            {
                const int srcCh = (availIn > 2) ? 2 : 0;
                autoCenterCh.store (srcCh, std::memory_order_relaxed);
                if (srcCh != 0)
                    juce::FloatVectorOperations::copy (buffer.getWritePointer (0), fullBuffer.getReadPointer (srcCh), numSamples);
                juce::FloatVectorOperations::copy (buffer.getWritePointer (1), buffer.getReadPointer (0), numSamples);
            }
            else if (routeMode == 6) // IN 4 (Rubix 44 / UR44C / Scarlett 4i4 / MOTU M4 等の4ch目マイク)
            {
                const int srcCh = (availIn > 3) ? 3 : 1;
                autoCenterCh.store (srcCh, std::memory_order_relaxed);
                juce::FloatVectorOperations::copy (buffer.getWritePointer (0), fullBuffer.getReadPointer (srcCh), numSamples);
                juce::FloatVectorOperations::copy (buffer.getWritePointer (1), buffer.getReadPointer (0), numSamples);
            }
            else if (routeMode == 3) // 全マイク合成 (IN 1+2 または IN 1〜4 のうち信号のあるchを合成)
            {
                const int scanCh = juce::jmin (availIn, 4);
                double e[4] = { 0.0, 0.0, 0.0, 0.0 };
                double maxE = 0.0;
                for (int c = 0; c < scanCh; ++c)
                {
                    const float* rc = fullBuffer.getReadPointer (c);
                    double s = 0.0;
                    for (int i = 0; i < numSamples; ++i)
                        s += (double) rc[i] * (double) rc[i];
                    e[c] = s / (double) juce::jmax (1, numSamples);
                    if (e[c] > maxE) maxE = e[c];
                }
                int activeMask = 0;
                int activeCount = 0;
                for (int c = 0; c < scanCh; ++c)
                {
                    if (e[c] > 1.0e-7 && e[c] >= maxE * 0.0625)
                    {
                        activeMask |= (1 << c);
                        ++activeCount;
                    }
                }
                if (activeCount <= 0)
                {
                    activeMask = 3; // IN 1 + IN 2
                    activeCount = 2;
                }
                const float mixScale = (activeCount == 1) ? 1.0f : (1.0f / (float) activeCount);
                float* L = buffer.getWritePointer (0);
                float* R = buffer.getWritePointer (1);
                for (int i = 0; i < numSamples; ++i)
                {
                    float sum = 0.0f;
                    for (int c = 0; c < scanCh; ++c)
                        if ((activeMask & (1 << c)) != 0)
                            sum += fullBuffer.getReadPointer (c)[i];
                    const float m = sum * mixScale;
                    L[i] = m;
                    R[i] = m;
                }
            }
            else if (routeMode == 0 && (isStandalone() || outputMonoMode.load (std::memory_order_relaxed)))
            {
                // 自動モノラル (IN 1〜4 のうち声が入っている端子を自動追従して中央 L=R へ配置)
                // 隣接サンプル差分 dx = rc[i] - rc[i-1] によるAC音声帯域エネルギーで判定するため、
                // 未接続端子のDCオフセットや50/60Hzハムで空き端子へ誤切り替えすることがない。
                const int scanCh = juce::jmin (availIn, 4);
                double e[4] = { 0.0, 0.0, 0.0, 0.0 };
                const double alpha = 1.0 - std::exp (-numSamples / (0.025 * juce::jmax (8000.0, currentSampleRate)));
                for (int c = 0; c < scanCh; ++c)
                {
                    const float* rc = fullBuffer.getReadPointer (c);
                    double acSum = 0.0;
                    float prev = numSamples > 0 ? rc[0] : 0.0f;
                    for (int i = 1; i < numSamples; ++i)
                    {
                        const float dx = rc[i] - prev;
                        prev = rc[i];
                        acSum += (double) dx * (double) dx;
                    }
                    e[c] = acSum / (double) juce::jmax (1, numSamples - 1);
                    inRouteEnergy[c] += alpha * (e[c] - inRouteEnergy[c]);
                }

                int activeCh = juce::jlimit (0, scanCh - 1, autoCenterCh.load (std::memory_order_relaxed));
                int bestCh = activeCh;
                double bestE = e[activeCh];

                // 1. まず IN 1 / IN 2 を優先判定（明確な声レベルのAC変動 > 1.6e-5 があるときのみ切り替え）
                // v6.9.0: 現在掴んでいるchが実質無音(< 1.0e-6)なら即応し、有音中は単発ポップ音1ブロックの誤吸着を防ぐため2連続ブロック持続を確認
                const bool curChSilent = (inRouteEnergy[activeCh] < 1.0e-6 && e[activeCh] < 1.0e-6);
                for (int c = 0; c < juce::jmin (scanCh, 2); ++c)
                {
                    if (e[c] > 1.6e-5 && e[c] > bestE * 3.5 && (curChSilent || inRouteEnergy[c] > inRouteEnergy[bestCh] * 2.2))
                    {
                        bestCh = c;
                        bestE = e[c];
                    }
                }
                // 2. IN 1 / IN 2 が両方無音(< 1.0e-6)で、IN 3 または IN 4 に単一マイク音声(> 5.0e-5)がある場合のみ追従
                // （MOTU M2/M4 や EVO 4/8 の IN 3-4 ステレオループバック e[2]≒e[3] は除外）
                if (scanCh > 2 && inRouteEnergy[0] < 1.0e-6 && inRouteEnergy[1] < 1.0e-6)
                {
                    for (int c = 2; c < scanCh; ++c)
                    {
                        const int otherLoopCh = (c == 2) ? 3 : 2;
                        const bool looksLikeStereoLoopback = (scanCh >= 4 && e[otherLoopCh] > e[c] * 0.45 && e[c] > e[otherLoopCh] * 0.45);
                        if (! looksLikeStereoLoopback && e[c] > 5.0e-5 && e[c] > bestE * 4.0 && inRouteEnergy[c] > inRouteEnergy[bestCh] * 2.5)
                        {
                            bestCh = c;
                            bestE = e[c];
                        }
                    }
                }
                if (bestCh != activeCh)
                {
                    if (curChSilent)
                    {
                        activeCh = bestCh;
                        autoCenterCh.store (activeCh, std::memory_order_relaxed);
                        inRouteCandidateCh = -1;
                        inRouteHoldBlocks  = 0;
                    }
                    else
                    {
                        if (inRouteCandidateCh == bestCh)
                            ++inRouteHoldBlocks;
                        else
                        {
                            inRouteCandidateCh = bestCh;
                            inRouteHoldBlocks  = 1;
                        }
                        if (inRouteHoldBlocks >= 2)
                        {
                            activeCh = bestCh;
                            autoCenterCh.store (activeCh, std::memory_order_relaxed);
                            inRouteCandidateCh = -1;
                            inRouteHoldBlocks  = 0;
                        }
                    }
                }
                else
                {
                    inRouteCandidateCh = -1;
                    inRouteHoldBlocks  = 0;
                }

                if (activeCh != 0)
                    juce::FloatVectorOperations::copy (buffer.getWritePointer (0), fullBuffer.getReadPointer (activeCh), numSamples);
                juce::FloatVectorOperations::copy (buffer.getWritePointer (1), buffer.getReadPointer (0), numSamples);
            }
        }
    }

    // ---- v2.6.0 ジー音(電源ハム)の自動除去 ----
    // 何よりも先に消す。理由は3つ。
    //  ・ローカット(既定100Hz)より前なので、ハムの基本波まで丸ごと見える
    //  ・ゲートやコンプがジーに反応して呼吸するのを防げる
    //  ・ボイス変換に入る前に消しておかないと、ピッチシフトでジーが
    //    ぐしゃぐしゃに散らばって、あとからでは絶対に取れなくなる
    {
        const float humAmt = (eraNow >= 260)
                           ? apvts.getRawParameterValue ("hum_amt")->load() * 0.01f : 0.0f;
        humKill.setAmount (humAmt);
        if (humAmt > 0.001f)
        {
            humKill.process (buffer.getWritePointer (0),
                             numCh > 1 ? buffer.getWritePointer (1) : nullptr,
                             numSamples);
            meterHumHz.store (humKill.detectedHz());
            meterHumDb.store (humKill.humLevelDb());
        }
        else if (meterHumHz.load() != 0) { meterHumHz.store (0); meterHumDb.store (-120.0f); }
    }

    processMidiSwitches (midi);   // v2.1.0: フットスイッチ/パッドの学習と切替検出

    updateParameters();

    // host tempo (0 when the host provides none -> manual BPM parameter is used)
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm()) hostBpm.store ((float) *b);
            else                        hostBpm.store (0.0f);
        }
        else hostBpm.store (0.0f);
    }
    else hostBpm.store (0.0f);

    // v1.5.0: adopt a denoise profile restored from saved state (message thread
    // wrote the shared atomics; the audio thread owns the working copies).
    if (dnProfilePending.exchange (false, std::memory_order_acq_rel))
    {
        dnLearned = dnLearnedShared.load();
        bool haveWarm = false;
        for (int b = 0; b < 4; ++b)
        {
            const float w = dnWarmHintShared[b].load (std::memory_order_relaxed);
            if (! dnLearned && std::isfinite (w) && w >= 1.5e-5f && w <= 0.05f)
                haveWarm = true;
        }
        for (int b = 0; b < 4; ++b)
        {
            const float w = dnWarmHintShared[b].load (std::memory_order_relaxed);
            dnFloor[b]         = dnLearned ? dnFloorShared[b].load()
                                           : ((haveWarm && std::isfinite (w) && w >= 1.0e-6f && w <= 0.05f) ? w : dnFloorShared[b].load());
            dnLearnedAnchor[b] = dnLearned ? dnFloor[b] : 1e-5f;
        }
        dnBootSeeded = dnLearned || haveWarm;
        dnBootRefineFrames = 0;
        if (dnBootSeeded && eraNow >= 690 && ! selfTestRunning.load (std::memory_order_relaxed))
        {
            dnEnvSlow3 = juce::jmax (dnEnvSlow3, dnFloor[3] * 0.72f);
            if (dnBase3 <= 1.0e-6f)
                dnMed3 = dnBase3 = dnFloor[3] * 0.56f;
        }
        if (dnLearned)
            dnNoisePattern.store (aiNoisePurifier.classifyProfile (dnFloor), std::memory_order_relaxed);
        else
        {
            aiNoisePurifier.reset();
            dnNoisePattern.store (haveWarm ? aiNoisePurifier.classifyProfile (dnFloor) : 0, std::memory_order_relaxed);
        }
    }

    // 学習の開始・やり直し・解除をブロック境界で反映する。
    // 操作側から集計配列を消すと、音声側の加算と競合して不定な床ができていた。
    const int dnCommand = dnLearnCommand.exchange (0, std::memory_order_acq_rel);
    if (dnCommand != 0)
    {
        for (auto& f : dnFloorLearn) f = 1e-6f;
        for (auto& row : dnHist) for (auto& count : row) count = 0;
        dnHistCount = 0;
        dnHistDecim = 0;
        dnLearnPeriodicFrames = 0;
        dnLearnStationaryFrames = 0;
        dnLearnResult.store (0);
        learnCountdown.store (dnCommand == 1 ? (int) (1.5 * currentSampleRate) : 0);
        if (dnCommand == -1)
        {
            dnLearned = false;
            dnBootSeeded = false;
            dnBootRefineFrames = 0;
            dnPostVoiceCoolSamples = 0;
            dnHfSustainCap = 0;
            dnMed3 = dnBase3 = 0.0f;
            dnBase3WarmSamples = 0;
            dnSilenceQuiet01 = 0.0f;
            dnLearnedShared.store (false);
            dnProfileValidation.store (0);
            dnClassifier.prepare (currentSampleRate);
            aiNoisePurifier.reset();
            dnNoisePattern.store (0, std::memory_order_relaxed);
            for (int b = 0; b < 4; ++b)
            {
                dnFloor[b]         = 1e-5f;
                dnLearnedAnchor[b] = 1e-5f;
                dnFloorShared[b].store (dnFloor[b]);
                dnWarmHintShared[b].store (0.0f, std::memory_order_relaxed);
            }
        }
    }

    // ---- v2.10.0 #73 ゼロ遅延の自己証明（入口） ----
    // 「測る」を押している約1秒だけ、入力を**こちらで作った信号に差し替える**。
    // 中身は無音＋インパルス1発だけ。チェーンをそのまま通し、出口で出てきた
    // 位置を見れば、その人の環境での実測遅延が分かる。
    // ※測っている間の出力は出口側で消すので、耳には何も届かない。
    if (selfTestRunning.load (std::memory_order_relaxed))
    {
        const int pos   = selfTestPos.load (std::memory_order_relaxed);
        const int impAt = (int) (currentSampleRate * 0.25);   // 落ち着かせてから入れる
        for (int ch = 0; ch < numCh; ++ch)
        {
            auto* d = buffer.getWritePointer (ch);
            juce::FloatVectorOperations::clear (d, numSamples);
            const int local = impAt - pos;
            if (local >= 0 && local < numSamples) d[local] = 1.0f;
        }
        selfTestImpactAt = impAt;
    }

    // ---- v2.4.0 マイク音量(入力トリム) ----
    // v2.8.0 ★位置を直した: 説明文には「ぜんぶの処理のいちばん手前で掛ける」と
    // 書いてあったのに、実際はゲート・ノイズ除去・ボイス変換のあと、しかも
    // INメーターを取ったあとに掛けていた。そのため
    //   ・マイク音量を上げても **INメーターが動かない**（壊れて見える）
    //   ・ゲートのしきい値が入力レベルに追従しない（小さい声が切られたまま）
    //   ・Mixで混ぜ戻す原音にトリムが乗らない
    // という3つが起きていた。ここ（メーターとゲートより前・原音コピーより前）が
    // 本来の位置。ジー音除去だけは意図的にこれより前に置いてある（学習中の
    // レベルが動かないほうが引き算が安定するため）。
    {
        const float tgt = juce::Decibels::decibelsToGain (
                              apvts.getRawParameterValue ("in_gain")->load());
        if (std::abs (tgt - 1.0f) > 1.0e-4f || std::abs (inGainNow - 1.0f) > 1.0e-4f)
        {
            auto* L = buffer.getWritePointer (0);
            auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
            for (int n = 0; n < numSamples; ++n)
            {
                inGainNow += inGainA * (tgt - inGainNow);
                L[n] *= inGainNow;
                if (R) R[n] *= inGainNow;
            }
        }
    }

    // ---- v4.7.0 5秒録って手放し聴き比べ「試聴ルーパー（Quick Audition Looper）」 ----
    // 歌いながら骨伝導が混ざった状態では、エフェクトの効き具合やテーマごとの声色を
    // 客観的に判断しづらい。ここ（入力トリム直後・原音コピー dryBuffer の直前）で
    // 5秒間の素の声を録音し、録音完了後は自動で手放しループ再生に切り替える。
    // 原音コピーより手前で差し替えるため、ループ再生中に 2D オーブや仕上がりプリセットを
    // 動かしてリアルタイムに音色を作れるだけでなく、「押して原音と比較」も同じ録音フレーズの
    // 未加工音と加工音を正確に比較できる。
    if (! selfTestRunning.load (std::memory_order_relaxed) && auditionBuf.getNumSamples() > 0)
    {
        const int audSt = auditionState.load (std::memory_order_acquire);
        const int maxCap = auditionBuf.getNumSamples();
        if (audSt == AuditionRecording)
        {
            int pos = auditionPos.load (std::memory_order_relaxed);
            const float* inL = buffer.getReadPointer (0);
            const float* inR = buffer.getReadPointer (numCh > 1 ? 1 : 0);
            float* recL = auditionBuf.getWritePointer (0);
            float* recR = auditionBuf.getWritePointer (1);
            for (int n = 0; n < numSamples; ++n)
            {
                if (pos < maxCap)
                {
                    recL[pos] = inL[n];
                    recR[pos] = inR[n];
                    ++pos;
                }
            }
            if (pos >= maxCap)
            {
                auditionLen.store (maxCap, std::memory_order_relaxed);
                auditionPos.store (0, std::memory_order_relaxed);
                auditionState.store (AuditionPlaying, std::memory_order_release);
            }
            else
            {
                auditionPos.store (pos, std::memory_order_relaxed);
            }
        }
        else if (audSt == AuditionPlaying)
        {
            const int loopLen = juce::jlimit (1, maxCap, auditionLen.load (std::memory_order_relaxed));
            int pos = auditionPos.load (std::memory_order_relaxed) % loopLen;
            const int xfadeSamples = juce::jmin (loopLen / 4, juce::jmax (32, (int) (0.012 * currentSampleRate)));
            const float* recL = auditionBuf.getReadPointer (0);
            const float* recR = auditionBuf.getReadPointer (1);
            float* outL = buffer.getWritePointer (0);
            float* outR = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
            for (int n = 0; n < numSamples; ++n)
            {
                float sL = recL[pos];
                float sR = recR[pos];
                // ループ終端の12msだけ先頭と滑らかにクロスフェードし、継ぎ目のプチノイズを防ぐ
                if (xfadeSamples > 0 && pos >= loopLen - xfadeSamples)
                {
                    const int headIdx = pos - (loopLen - xfadeSamples);
                    const float alpha = (float) headIdx / (float) xfadeSamples;
                    sL = sL * (1.0f - alpha) + recL[headIdx] * alpha;
                    sR = sR * (1.0f - alpha) + recR[headIdx] * alpha;
                }
                outL[n] = sL;
                if (outR != nullptr) outR[n] = sR;
                if (++pos >= loopLen) pos = 0;
            }
            auditionPos.store (pos, std::memory_order_relaxed);
        }
    }

    // ---- v4.8.0 柱④：😷 咳払い・くしゃみ瞬間ミュート（8msポップノイズゼロ遮断） ----
    // 原音コピー(dryBuffer)・リバーブ・ディレイ・コンプより手前で 8ms スムーズフェードにより遮断する。
    // これにより咳払いやくしゃみがリバーブの残響タンクに飛び込むのを防ぎつつ、直前の歌声の余韻は自然に消える。
    if (! selfTestRunning.load (std::memory_order_relaxed))
    {
        const bool wantMute = coughMute.load (std::memory_order_relaxed);
        const float targetG = wantMute ? 0.0f : 1.0f;
        if (std::abs (coughMuteGain - targetG) > 1.0e-5f || coughMuteGain < 0.9999f)
        {
            float* outL = buffer.getWritePointer (0);
            float* outR = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
            for (int n = 0; n < numSamples; ++n)
            {
                if (coughMuteGain < targetG)
                    coughMuteGain = juce::jmin (targetG, coughMuteGain + coughMuteStep);
                else if (coughMuteGain > targetG)
                    coughMuteGain = juce::jmax (targetG, coughMuteGain - coughMuteStep);
                outL[n] *= coughMuteGain;
                if (outR != nullptr) outR[n] *= coughMuteGain;
            }
        }
    }

    // ---- v2.10.0 距離ならし（近接効果の自動補正） ----
    // マイク音量の直後・原音コピーより前。ここが v2.8.0 で確定した「いちばん手前」。
    // 原音側にも掛かるので、Mix で混ぜ戻したときに太さが食い違わない。
    // 声が出ているときだけ学習する（無音でノイズの比を「いつも」と覚えないため）。
    {
        const float pa = (eraNow >= 240)
                       ? apvts.getRawParameterValue ("prox_amt")->load() * 0.01f : 0.0f;
        proxEvener.setAmount (pa);
        if (pa > 0.0f)
        {
            float rms = buffer.getRMSLevel (0, 0, numSamples);
            if (numCh > 1) rms = juce::jmax (rms, buffer.getRMSLevel (1, 0, numSamples));
            // v6.9.0: 無音時(-55〜-45dBFSの部屋空調・サー音)にノイズの低域/中域比を「いつもの声」と誤学習して
            // 起動ごとの音質差を起こすのを防ぐため、推定ノイズ床より明確に+9dB以上高い(-50dBFS以上)実発声のみ学習する
            const float noiseHint  = juce::jmax (2.5e-4f, (dnFloor[0] + dnFloor[1] + dnFloor[2]) * 1.4f);
            const bool  proxVoiced = (eraNow >= 690 && ! selfTestRunning.load (std::memory_order_relaxed))
                                         ? ((dnBootSeeded || rms > 0.012f) && rms > juce::jmax (0.0055f, noiseHint * 2.8f))
                                         : (rms > 0.0006f);
            proxEvener.process (buffer.getWritePointer (0),
                                numCh > 1 ? buffer.getWritePointer (1) : nullptr,
                                numSamples, proxVoiced);
        }
        proxCorrDb.store (proxEvener.currentCorrectionDb(), std::memory_order_relaxed);
    }

    // ---- v2.12.0 張り保護(§6-2): 「いつもの声量」に対して今どれだけ張っているか ----
    // 速い包絡(約60ms)と遅い基準(約4秒・そこそこ鳴っているときだけ動く)の差が
    // +6dB を超えたら「張っている」。0..1 にして「なめらか」へ渡す(2〜4kHzの
    // 削りを最大50%緩める)。張りっぱなしなら基準が追いつき、保護は自然に解ける。
    {
        float pk = 0.0f;
        for (int ch = 0; ch < juce::jmin (numCh, 2); ++ch)
            pk = juce::jmax (pk, buffer.getMagnitude (ch, 0, numSamples));
        const float pkDb = juce::Decibels::gainToDecibels (pk, -80.0f);
        const float aF = 1.0f - std::exp (-(float) numSamples / (0.060f * (float) currentSampleRate));
        const float aS = 1.0f - std::exp (-(float) numSamples / (4.0f   * (float) currentSampleRate));
        beltFastDb += aF * (pkDb - beltFastDb);
        // v3.0 ★最初の1回だけ、基準を「いま出ている声量」に合わせる。
        // v6.9.0 ★空調やプリアンプの部屋ノイズ(-46dBFS前後)や発声1ブロック目の立ち上がり途中(-44.9dB)で
        // 基準 beltSlowDb がロックされてしまい、起動後5〜8秒間ずっと「張っている(beltNow=1/crushGuard=1)」と誤判定して
        // 音質が変わるバグを根治。推定ノイズ床より明確に高い実発声のみでプライミングし、発声開始65msの母音ピークへ基準を合わせる。
        if (eraNow >= 690 && ! selfTestRunning.load (std::memory_order_relaxed))
        {
            const float beltNoiseHint = juce::jmax (2.5e-4f, (dnFloor[0] + dnFloor[1] + dnFloor[2]) * 1.4f);
            const bool  beltRealVoice = ((dnBootSeeded || pk > 0.020f) && pk > juce::jmax (0.011f, beltNoiseHint * 3.2f));
            if (beltRealVoice)
            {
                if (! beltPrimed)
                {
                    beltFastDb = pkDb - 3.0f;
                    beltSlowDb = beltFastDb - 2.6f;
                    beltPrimed = true;
                    beltPrimeHoldSamples = (int) (0.055 * currentSampleRate);
                }
                else if (beltPrimeHoldSamples > 0)
                {
                    // 平常歌唱では beltNow=0(6dB不感帯内)を100%保ちつつ、サビ+12dB張り上げ時(dsp_crush)の保護感度を維持する
                    beltSlowDb = beltFastDb - 2.6f;
                    beltPrimeHoldSamples = juce::jmax (0, beltPrimeHoldSamples - numSamples);
                }
                else if (beltFastDb > -45.0f)
                {
                    beltSlowDb += aS * (beltFastDb - beltSlowDb);
                }
            }
        }
        else if (beltFastDb > -45.0f)
        {
            if (! beltPrimed) { beltSlowDb = beltFastDb; beltPrimed = true; }
            else               beltSlowDb += aS * (beltFastDb - beltSlowDb);
        }
        beltNow = juce::jlimit (0.0f, 1.0f, (beltFastDb - beltSlowDb - 6.0f) / 6.0f);
        resTamer.setBeltProtect (beltNow);

        // v3.0「つぶさない」用に少しなめらかにする。beltNow はブロックごとに
        // ぱたぱた動くので、そのまま圧縮のしきい値に入れると音量が揺れて聞こえる。
        // 上がるのは速く(守りは遅れさせない)、下がるのはゆっくり(戻りで段差を作らない)。
        crushGuard += (beltNow > crushGuard ? 0.25f : 0.03f) * (beltNow - crushGuard);
    }

    dryBuffer.makeCopyOf (buffer, true);

    // ---- v5.5.0 ⚡ 音ズレ1クリック自動計測（入口：クリック音のマイク帰還オンセット検出・RT確保ゼロ） ----
    if (syncCalibRunning.load (std::memory_order_relaxed))
    {
        const int pos      = syncCalibPos.load (std::memory_order_relaxed);
        const int clickAt  = (int) (0.12 * juce::jmax (8000.0, currentSampleRate));
        const int minDetAt = clickAt + (int) (0.003 * juce::jmax (8000.0, currentSampleRate));
        const int maxDetAt = clickAt + (int) (0.305 * juce::jmax (8000.0, currentSampleRate));
        const float* d0 = dryBuffer.getReadPointer (0);
        const float* d1 = dryBuffer.getNumChannels() > 1 ? dryBuffer.getReadPointer (1) : d0;
        for (int n = 0; n < numSamples; ++n)
        {
            const int gIdx = pos + n;
            const float a  = juce::jmax (std::abs (d0[n]), std::abs (d1[n]));
            if (gIdx < clickAt - 16)
            {
                syncCalibNoisePeak = juce::jmax (syncCalibNoisePeak, a);
            }
            else if (gIdx >= minDetAt && gIdx <= maxDetAt && syncCalibDetectedAt < 0)
            {
                const float thr = juce::jmax (0.012f, syncCalibNoisePeak * 4.5f);
                if (a >= thr)
                {
                    syncCalibDetectedAt  = gIdx;
                    syncCalibDetectedAmp = a;
                }
            }
        }
        // 計測中の0.52秒間はボーカルエフェクト本線へマイク入力を流さず、リバーブ残響の回り込みを防ぐ
        for (int ch = 0; ch < numCh; ++ch)
            juce::FloatVectorOperations::clear (buffer.getWritePointer (ch), numSamples);
    }

    // ---- v5.1.0 柱③：🎙️ ゼロ遅延・名機マイク・モデリング（0=OFF, 1=800G真空管, 2=U87王道, 3=SM7B配信, 4=ASMR極艶） ----
    // 原音コピー(dryBuffer)の直後で適用するため、「押して原音と比較」や Mix=0% では素のマイク音と正確に聴き比べられる。
    {
        const int mm = (eraNow >= 510 && ! cmp && ! selfTestRunning.load (std::memory_order_relaxed))
                           ? micModelMode.load (std::memory_order_relaxed) : 0;
        if (mm > 0 && micModLastMode == mm)
        {
            const int chCount = juce::jmin (numCh, 2);
            for (int ch = 0; ch < chCount; ++ch)
            {
                float* p = buffer.getWritePointer (ch);
                auto& fSub  = micModSub[ch];
                auto& fBody = micModBody[ch];
                auto& fPres = micModPres[ch];
                auto& fAir  = micModAir[ch];
                float dc    = micModDc[ch];
                for (int n = 0; n < numSamples; ++n)
                {
                    float x = fAir.processSample (fPres.processSample (fBody.processSample (fSub.processSample (p[n]))));
                    if (mm == 1) // ✨ 800G 真空管: 偶数次2次倍音の艶やかな三極管サチュレーション
                    {
                        const float sq = x * x;
                        dc += 0.002f * (sq - dc);
                        x = x + 0.075f * (sq - dc);
                    }
                    else if (mm == 2) // 👑 U87 王道: トランスフォーマーの温かみある奇数次ソフト飽和（v6.0.0: 1次ADAAアンチエイリアシング）
                    {
                        if (eraNow >= 600 && ! dawEcoNow && carbonEngineOn.load (std::memory_order_relaxed))
                            x = carbonMicAdaa[ch].processTanh (x, 1.18f);
                        else
                            x = std::tanh (1.18f * x) * 0.8474576f;
                    }
                    p[n] = x;
                }
                micModDc[ch] = dc;
            }
        }
    }

    // ---- 次世代進化②：🎭 ゼロ遅延・1人デュエット「声キャラ瞬間モーフィング」 (0=OFF, 1=クール低音, 2=スイート高音, 3=ウィスパー吐息, 4=パワフルロック) ----
    {
        const int vcp = (eraNow >= 550 && ! cmp && ! selfTestRunning.load (std::memory_order_relaxed))
                            ? vocalCharPreset.load (std::memory_order_relaxed) : 0;
        if (vcp > 0 && vocalCharLastPreset == vcp)
        {
            const int chCount = juce::jmin (numCh, 2);
            float pkIn = 0.0f, pkOut = 0.0f;
            for (int ch = 0; ch < chCount; ++ch)
            {
                float* p = buffer.getWritePointer (ch);
                auto& b0 = vocalCharBands[0][ch];
                auto& b1 = vocalCharBands[1][ch];
                auto& b2 = vocalCharBands[2][ch];
                for (int n = 0; n < numSamples; ++n)
                {
                    const float inS = p[n];
                    pkIn = juce::jmax (pkIn, std::abs (inS));
                    float x = b2.processSample (b1.processSample (b0.processSample (inS)));
                    if (vcp == 4) // 🔥 パワフルロック: 奇数次ソフト倍音ドライブで太い芯を付与（v6.0.0: 1次ADAAアンチエイリアシング）
                    {
                        if (eraNow >= 600 && ! dawEcoNow && carbonEngineOn.load (std::memory_order_relaxed))
                            x = carbonCharAdaa[ch].processTanh (x, 1.22f);
                        else
                            x = std::tanh (1.22f * x) * 0.82f;
                    }
                    pkOut = juce::jmax (pkOut, std::abs (x));
                    p[n] = x;
                }
            }
            const float diffDb = (pkIn > 1.0e-4f)
                                 ? std::abs (juce::Decibels::gainToDecibels (pkOut / pkIn, -24.0f))
                                 : 0.0f;
            meterVocalCharDb.store (juce::jmax (1.2f, diffDb), std::memory_order_relaxed);
        }
        else if (meterVocalCharDb.load (std::memory_order_relaxed) > 0.0f)
        {
            meterVocalCharDb.store (0.0f, std::memory_order_relaxed);
        }
    }

    // ---- 次世代進化⑤：📏 AI 自動マイク距離・近接効果バランサー (AI Mic Distance & Proximity Stabilizer) ----
    // マイクに近づきすぎた時の低域近接効果（155Hz帯のボワつき）を最大 -4.8dB 自動カットし、
    // 逆に画面やコメントを見てマイクから離れた時の声の細りには 185Hz 胸鳴り(+3.6dB) ＋ 3.15kHz 存在感(+2.6dB) ＋ 距離ゲインを自動補填する。
    {
        const bool distSw = (eraNow >= 550) && micDistStabilizerOn.load (std::memory_order_relaxed)
                         && ! cmp && ! selfTestRunning.load (std::memory_order_relaxed);
        if (distSw)
        {
            const double safeSr = juce::jmax (16000.0, currentSampleRate);
            const float  maxF   = (float) (safeSr * 0.44);
            const float  envA   = 1.0f - std::exp (-1.0f / (0.015f * (float) safeSr));
            const auto*  rL     = buffer.getReadPointer (0);
            const auto*  rR     = numCh > 1 ? buffer.getReadPointer (1) : nullptr;
            for (int n = 0; n < numSamples; ++n)
            {
                const float m   = (rR != nullptr) ? 0.5f * (rL[n] + rR[n]) : rL[n];
                const float eLo = std::abs (micDistLoDet.processSample  (m));
                const float eMi = std::abs (micDistMidDet.processSample (m));
                const float eVo = std::abs (m);
                micDistLoEnv  += envA * (eLo - micDistLoEnv);
                micDistMidEnv += envA * (eMi - micDistMidEnv);
                micDistVocEnv += envA * (eVo - micDistVocEnv);
            }

            const float vocDb     = juce::Decibels::gainToDecibels (micDistVocEnv, -80.0f);
            const float vGate     = juce::jlimit (0.0f, 1.0f, (vocDb + 50.0f) / 14.0f);
            float wantLowDb       = 0.0f;
            float wantPresDb      = 0.0f;
            float wantDistGainDb  = 0.0f;

            if (vGate > 0.02f && (micDistLoEnv + micDistMidEnv) > 1.0e-5f)
            {
                const float proxRatio = micDistLoEnv / (micDistMidEnv + 1.0e-5f);
                if (proxRatio > 1.25f)
                {
                    // マイク超至近距離（近接効果過多）：185Hz以下のボワつきを最大 -4.8 dB 引き締め、音量飽和を最大 -2.0 dB 抑制
                    const float closeAmt = juce::jlimit (0.0f, 1.0f, (proxRatio - 1.25f) / 1.45f) * vGate;
                    wantLowDb      = -4.8f * closeAmt;
                    wantPresDb     =  0.8f * closeAmt;
                    wantDistGainDb = -2.0f * closeAmt * juce::jlimit (0.0f, 1.0f, (vocDb + 20.0f) / 12.0f);
                }
                else if (proxRatio < 0.85f)
                {
                    // マイクから離れた時：185Hzの胸鳴りを最大 +3.6 dB、3.15kHzの抜けを最大 +2.6 dB、距離減衰ゲインを最大 +3.2 dB 復元
                    const float farAmt = juce::jlimit (0.0f, 1.0f, (0.85f - proxRatio) / 0.55f) * vGate;
                    wantLowDb      = +3.6f * farAmt;
                    wantPresDb     = +2.6f * farAmt;
                    wantDistGainDb = +3.2f * farAmt * juce::jlimit (0.0f, 1.0f, (-18.0f - vocDb) / 18.0f);
                }
            }

            const float slew = 1.0f - std::exp (-(float) numSamples / (0.022f * (float) safeSr));
            micDistLowDb  += slew * (wantLowDb      - micDistLowDb);
            micDistPresDb += slew * (wantPresDb     - micDistPresDb);
            micDistGainDb += slew * (wantDistGainDb - micDistGainDb);

            if (std::abs (micDistLowDb - micDistAppliedLowDb) > 0.08f)
            {
                micDistAppliedLowDb = micDistLowDb;
                const auto cLo = ACoefs::makeLowShelf (safeSr, juce::jmin (185.0f, maxF), 0.75f,
                                     juce::Decibels::decibelsToGain (micDistAppliedLowDb));
                *micDistBodyL.coefficients = cLo;
                *micDistBodyR.coefficients = cLo;
            }
            if (std::abs (micDistPresDb - micDistAppliedPresDb) > 0.08f)
            {
                micDistAppliedPresDb = micDistPresDb;
                const auto cPr = ACoefs::makePeakFilter (safeSr, juce::jmin (3150.0f, maxF), 1.10f,
                                     juce::Decibels::decibelsToGain (micDistAppliedPresDb));
                *micDistPresL.coefficients = cPr;
                *micDistPresR.coefficients = cPr;
            }

            const float linG    = juce::Decibels::decibelsToGain (micDistGainDb);
            const float startG  = micDistLastLinGain;
            const float stepG   = (linG - startG) / (float) juce::jmax (1, numSamples);
            float       curG    = startG;
            auto* L = buffer.getWritePointer (0);
            auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
            for (int n = 0; n < numSamples; ++n)
            {
                curG += stepG;
                L[n] = micDistPresL.processSample (micDistBodyL.processSample (L[n])) * curG;
                if (R != nullptr)
                    R[n] = micDistPresR.processSample (micDistBodyR.processSample (R[n])) * curG;
            }
            micDistLastLinGain = linG;
            const float actDb = juce::jmax (std::abs (micDistLowDb),
                                            juce::jmax (std::abs (micDistPresDb), std::abs (micDistGainDb)));
            meterMicDistStabDb.store (juce::jmax (0.6f * vGate, actDb), std::memory_order_relaxed);
        }
        else if (micDistAppliedLowDb != -99.0f || meterMicDistStabDb.load (std::memory_order_relaxed) > 0.0f)
        {
            if (std::abs (micDistLastLinGain - 1.0f) > 1.0e-5f)
            {
                for (int ch = 0; ch < numCh; ++ch)
                    buffer.applyGainRamp (ch, 0, numSamples, micDistLastLinGain, 1.0f);
            }
            micDistLastLinGain = 1.0f;
            micDistLoEnv = micDistMidEnv = micDistVocEnv = 0.0f;
            micDistLowDb = micDistPresDb = micDistGainDb = 0.0f;
            micDistAppliedLowDb = micDistAppliedPresDb = -99.0f;
            micDistLoDet.reset(); micDistMidDet.reset();
            micDistBodyL.reset(); micDistBodyR.reset();
            micDistPresL.reset(); micDistPresR.reset();
            meterMicDistStabDb.store (0.0f, std::memory_order_relaxed);
        }
    }

    // ---- v1.4.0 & v5.7.0 AUTO SETUP: 7バンド互換統計 ＋ 無音免疫12帯域×音声学カルテ解析 ----
    if (autoSetupCountdown.load() > 0 && asPrepared)
    {
        if (karteNeedsReset.exchange (false, std::memory_order_relaxed))
        {
            karteAnalyzer.resetAccumulators();
            brokenMicSafuCanceller.resetKarteObservation();
        }

        double sums[asBands] = {};
        float  pk = asPeak.load();
        for (int b = 0; b < asBands; ++b)
        {
            asScratch.makeCopyOf (dryBuffer, true);
            juce::dsp::AudioBlock<float> ab (asScratch);
            juce::dsp::ProcessContextReplacing<float> ac (ab);
            asBP[b].process (ac);
            double s = 0.0;
            for (int ch = 0; ch < asScratch.getNumChannels(); ++ch)
            {
                const float* r = asScratch.getReadPointer (ch);
                for (int n = 0; n < numSamples; ++n) s += (double) r[n] * r[n];
            }
            sums[b] = s;
        }
        for (int ch = 0; ch < dryBuffer.getNumChannels(); ++ch)
        {
            const float* r = dryBuffer.getReadPointer (ch);
            for (int n = 0; n < numSamples; ++n) pk = juce::jmax (pk, std::abs (r[n]));
        }
        for (int b = 0; b < asBands; ++b) asBandSum[b].store (asBandSum[b].load() + sums[b]);
        asSampleCount.store (asSampleCount.load() + numSamples);
        asPeak.store (pk);

        // v5.7.0: 息継ぎ無音を自動除外する12帯域ファインスペクトル＋F0/H1-H2/HNR蓄積
        {
            const float* d0 = dryBuffer.getReadPointer (0);
            const float* d1 = dryBuffer.getNumChannels() > 1 ? dryBuffer.getReadPointer (1) : nullptr;
            const float floorHint = juce::jmax (dnFloor[1], dnFloor[2]);
            karteAnalyzer.pushBlock (d0, d1, numSamples,
                                     sharedVocalF0Hz.load (std::memory_order_relaxed),
                                     sharedVocalF0Conf.load (std::memory_order_relaxed),
                                     floorHint);
        }

        // level + dynamics statistics (used by the sing mode, cheap adds)
        // FireFace UC 等の多入力インターフェースで Mic 2 (ch 1) だけにマイクを挿した
        // 場合でも無音(-120dBFS)と誤測定しないよう、有効チャンネルの最大エネルギーを使う。
        {
            double ss = 0.0;
            for (int ch = 0; ch < juce::jmin (2, dryBuffer.getNumChannels()); ++ch)
            {
                const float* r = dryBuffer.getReadPointer (ch);
                double chSs = 0.0;
                for (int n = 0; n < numSamples; ++n) chSs += (double) r[n] * r[n];
                ss = juce::jmax (ss, chSs);
            }
            asSumSq.store (asSumSq.load() + ss);
            const float blockDb = (float) (10.0 * std::log10 (ss / juce::jmax (1, numSamples) + 1e-12));
            asBlockDbSum  .store (asBlockDbSum.load()   + blockDb);
            asBlockDbSqSum.store (asBlockDbSqSum.load() + (double) blockDb * blockDb);
            const int bc = asBlockCount.load() + 1;
            asBlockCount.store (bc);
            if (bc == 6 || (bc > 6 && blockDb < asMinBlockDb.load()))
                asMinBlockDb.store (blockDb);   // quietest block after warm-up
        }

        int left = autoSetupCountdown.load() - numSamples;
        autoSetupCountdown.store (left);
        if (asLiveContinuous.load (std::memory_order_relaxed))
        {
            const int64_t curSmp = asSampleCount.load();
            const int64_t nextPv = asLiveNextPreviewSmp.load (std::memory_order_relaxed);
            if (curSmp >= nextPv && nextPv > 0)
            {
                asLiveNextPreviewSmp.store (curSmp + (int64_t) (2.2 * currentSampleRate), std::memory_order_relaxed);
                asLivePreviewReady.store (true, std::memory_order_release);
            }
        }
        if (left <= 0)
        {
            asLiveContinuous.store (false, std::memory_order_relaxed);
            autoSetupResult.store (100);   // 100 = "ready to apply" flag for the editor
        }
    }

    // ---- v1.4.0 KEY/SCALE: capture the raw voice (cheap copy on the audio thread) ----
    // No pitch detection here: the autocorrelation used to run in this callback and its
    // burst overran small buffers. We now just store samples and analyse them off the
    // audio thread once the scan completes (finalizeKeyScanIfReady on the message thread).
    if (keyScanCountdown.load() > 0)
    {
        const int keyCh = juce::jlimit (0, juce::jmax (0, dryBuffer.getNumChannels() - 1), tunerInputChannel);
        const float* in = dryBuffer.getReadPointer (keyCh);
        const int cap = (int) keyCaptureBuf.size();
        int w = keyCaptureWrite.load (std::memory_order_relaxed);
        for (int n = 0; n < numSamples && w < cap; ++n) keyCaptureBuf[(size_t) w++] = in[n];
        keyCaptureWrite.store (w, std::memory_order_relaxed);

        const int left = juce::jmax (0, keyScanCountdown.load() - numSamples);
        keyScanCountdown.store (left);
        if (left == 0) keyCaptureReady.store (true, std::memory_order_release);
    }


    // Tuner feed only: summing stereo can cancel opposite-polarity inputs and
    // attenuate a quiet instrument connected to only one input by 6 dB. Keep
    // one channel, switching only when the other has clearly more energy.
    // Smoothed energy plus 6 dB hysteresis avoids sample-by-sample switching.
    const float* rawTunerInput  = nullptr;
    double       rawTunerEnergy = 0.0;
    {
        const float* dl = dryBuffer.getReadPointer (0);
        const float* dr = dryBuffer.getReadPointer (juce::jmin (1, dryBuffer.getNumChannels() - 1));
        double channelEnergy[2] {};
        for (int n = 0; n < numSamples; ++n)
        {
            channelEnergy[0] += (double) dl[n] * dl[n];
            channelEnergy[1] += (double) dr[n] * dr[n];
        }
        const double energyAlpha = 1.0 - std::exp (-numSamples / (0.030 * currentSampleRate));
        for (int ch = 0; ch < 2; ++ch)
            tunerChannelEnergy[ch] += energyAlpha
                * (channelEnergy[ch] / juce::jmax (1, numSamples) - tunerChannelEnergy[ch]);
        const int other = 1 - tunerInputChannel;
        if (tunerChannelEnergy[other] > 1.0e-10
            && tunerChannelEnergy[other] > 4.0 * tunerChannelEnergy[tunerInputChannel])
            tunerInputChannel = other;
        // v4.3.1 ★いま見ている側が「このブロックで完全に無音」のときは、平滑を
        //  待たずにすぐ乗り換える。
        //  平滑(30ms)＋6dBヒステリシスだけだと、直前が大きい音だった場合に
        //  乗り換えまで約0.3秒かかる。その間チューナーは無音の側を解析し続け、
        //  解析窓(32768サンプル)に無音が残るため音程がずれる。
        //  96kHz/192kHz では解析窓が時間として短く、残った無音の割合が大きい
        //  ので誤差が出た（実測: B0 を右だけに入れて 9.81セント / ui_tuner）。
        //  「完全な無音」(-120dBFS未満)だけを対象にするので、小さい楽器の音で
        //  ばたつくことはない。
        const double instantCurrent = channelEnergy[tunerInputChannel] / juce::jmax (1, numSamples);
        const double instantOther   = channelEnergy[other]             / juce::jmax (1, numSamples);
        if (instantOther > 1.0e-10 && instantCurrent < 1.0e-12)
            tunerInputChannel = other;
        const float* tunerInput = tunerInputChannel == 0 ? dl : dr;
        tunerSequence.fetch_add (1, std::memory_order_acq_rel);
        int pos = tunerPos.load (std::memory_order_relaxed);
        for (int n = 0; n < numSamples; ++n)
        {
            tunerBuf[pos].store (tunerInput[n], std::memory_order_relaxed);
            pos = (pos + 1) % tunerSize;
        }
        tunerPos.store (pos, std::memory_order_release);
        tunerSequence.fetch_add (1, std::memory_order_release);

        rawTunerInput  = tunerInput;
        rawTunerEnergy = channelEnergy[tunerInputChannel] / juce::jmax (1, numSamples);
    }

    // input meter
    {
        float pk = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
        {
            auto* q = dryBuffer.getReadPointer (ch);
            for (int n = 0; n < numSamples; ++n) pk = juce::jmax (pk, std::abs (q[n]));
        }
        const float cur = meterIn.load();
        meterIn.store (pk > cur ? pk : cur * 0.985f);
    }

    // ===== モジュール1「おそうじ」ここから（ゲート・ノイズ除去）=====
    // v3.0-b OFF なら丸ごと飛ばす（区間は2か所に分かれるが、フラグは1つ）
    const bool soujiRun = ! mods.isOff (gz::ModuleChain::Souji);
    // 「De-noiseだけ使いたいのに他がかかる」への答え。OFF なら、この区間を
    // 通る前と後で波形が1サンプルも変わらない（tools/dsp_modules で一致確認）。
    if (soujiRun) mods.save (gz::ModuleChain::Souji, buffer);

    // ---- de-noise (4-band adaptive downward expander, RX-style Learn) ----
    // ゲートより先に入力を測る。ゲートが閉じていても環境音を学習し、
    // 古い学習済みの床が固定されたままになることを防ぐ。
    {
        const bool  dnOn   = apvts.getRawParameterValue ("dn_on")->load() > 0.5f;
        const bool  dnRelearn = apvts.getRawParameterValue ("dn_relearn")->load() > 0.5f;
        // v3.1 使いかたごとに効きを変える（設計書§3）。ツマミの数字はそのまま、
        //  同じ 50% でも しゃべり=強め(×1.25) / アコギだけ・弾き語り=ひかえめ(×0.7)。
        //  うたは ×1.0 = 今までと同じ。上限は 1.0（ツマミ100%より強くはしない）。
        const float amount = juce::jlimit (0.0f, 1.0f,
                                apvts.getRawParameterValue ("denoise")->load() * 0.01f * srcDnScale);
        int learn = learnCountdown.load();
        const int  safuModeNow = (eraNow >= 590 && ! selfTestRunning.load (std::memory_order_relaxed))
                                     ? micSafuMode.load (std::memory_order_relaxed) : 0;
        const bool safuActive  = soujiRun && (safuModeNow > 0);
        const bool safuSentinelAllow = (eraNow >= 590 && soujiRun && safuModeNow == 0
                                        && ! micSafuManualOff.load (std::memory_order_relaxed)
                                        && autoSafuSentinelForceTest.load (std::memory_order_relaxed)
                                        && buffer.getMagnitude (0, numSamples) > 0.015f);
        const bool safuObserve = (eraNow >= 590 && ! selfTestRunning.load (std::memory_order_relaxed))
                                 && ((autoSetupCountdown.load (std::memory_order_relaxed) > 0) || safuSentinelAllow);

        // v5.7.0 Smart Sleep ＆ 位相整合保護:
        //  おそうじモジュール自体が完全OFF(soujiRun == false)かつ手動学習中でもない間は、
        //  毎ブロック4帯域コピー＋9基のLinkwitz-Rileyフィルタ通過を完全スリープしてCPU負荷を0にする。
        //  おそうじがONに復帰した最初のブロック(ModuleChainクロスフェード開始点)でクリーンリセットして再開する。
        const bool needDnSplit = (soujiRun && dnOn && amount > 0.001f) || (learn > 0);
        if (! needDnSplit)
        {
            dnSplitSleeping = true;
            dnSilenceQuiet01 = 0.0f;
            dnOnsetHfSnr01   = 1.0f;
            meterDN.store (meterDN.load() * 0.9f);
            meterDnHarmonicCleanDb.store (0.0f, std::memory_order_relaxed);
        }
        else
        {
            if (dnSplitSleeping)
            {
                lrLP1.reset(); lrHP1.reset();
                lrLP2.reset(); lrHP2.reset();
                lrLP3.reset(); lrHP3.reset();
                dnPhaseLow2.reset(); dnPhaseLow3.reset(); dnPhaseMid3.reset();
                dnDryPhase1.reset(); dnDryPhase2.reset(); dnDryPhase3.reset();
                aiNoisePurifier.reset();
                dnSplitSleeping = false;
            }

            // 直列分割では、下位帯域にも後段の位相回転を補わないと平坦に戻らない。
            bandBuf[0].makeCopyOf (buffer, true);
            bandBuf[1].makeCopyOf (buffer, true);
            {
                juce::dsp::AudioBlock<float> b0 (bandBuf[0]);
                juce::dsp::ProcessContextReplacing<float> c0 (b0);
                lrLP1.process (c0);                                  // band0 = LP250
                juce::dsp::AudioBlock<float> b1 (bandBuf[1]);
                juce::dsp::ProcessContextReplacing<float> c1x (b1);
                lrHP1.process (c1x);                                 // rest = HP250
            }
            bandBuf[2].makeCopyOf (bandBuf[1], true);
            {
                juce::dsp::AudioBlock<float> b1 (bandBuf[1]);
                juce::dsp::ProcessContextReplacing<float> c1x (b1);
                lrLP2.process (c1x);                                 // band1 = 250-1200
                juce::dsp::AudioBlock<float> b2 (bandBuf[2]);
                juce::dsp::ProcessContextReplacing<float> c2x (b2);
                lrHP2.process (c2x);                                 // rest = HP1200
            }
            bandBuf[3].makeCopyOf (bandBuf[2], true);
            {
                juce::dsp::AudioBlock<float> b2 (bandBuf[2]);
                juce::dsp::ProcessContextReplacing<float> c2x (b2);
                lrLP3.process (c2x);                                 // band2 = 1200-5000
                juce::dsp::AudioBlock<float> b3 (bandBuf[3]);
                juce::dsp::ProcessContextReplacing<float> c3x (b3);
                lrHP3.process (c3x);                                 // band3 = HP5000
            }
            {
                juce::dsp::AudioBlock<float> b0 (bandBuf[0]);
                juce::dsp::ProcessContextReplacing<float> c0 (b0);
                dnPhaseLow2.process (c0);
                dnPhaseLow3.process (c0);
                juce::dsp::AudioBlock<float> b1 (bandBuf[1]);
                juce::dsp::ProcessContextReplacing<float> c1x (b1);
                dnPhaseMid3.process (c1x);
            }
        }

        // おそうじを切っていても、明示的に始めた学習は最後まで測る。
        // 音を変えるかどうかと測定を分けないと、学習中表示が戻らなくなる。
        if (needDnSplit && ((soujiRun && amount > 0.001f && dnOn) || learn > 0))
        {
            const bool v570AiPurify = (eraNow >= 570 && ! selfTestRunning.load (std::memory_order_relaxed));
            const bool v690SilkyDn  = (eraNow >= 690 && ! selfTestRunning.load (std::memory_order_relaxed));
            const float curF0Hz     = sharedVocalF0Hz.load (std::memory_order_relaxed);
            const float curF0Conf   = sharedVocalF0Conf.load (std::memory_order_relaxed);
            dnNoisePattern.store (aiNoisePurifier.classifyProfile (dnFloor), std::memory_order_relaxed);

            const float maxAttenDb = dnOn ? 24.0f * amount : 0.0f;
            const int   holdFadeSpan = juce::jmax (1, dnHoldSamples / 4);
            const int   warmNeed = (int) (0.022 * currentSampleRate);
            const int   postVoiceSamples = (int) (0.240 * currentSampleRate);
            const int   sustainCapSamples = (int) (0.240 * currentSampleRate);
            const int   detChCount = juce::jmin (numCh, 2);
            const float* inPtr0 = buffer.getReadPointer (0);
            const float* inPtr1 = buffer.getReadPointer (juce::jmin (1, numCh - 1));
            float* bPtr0[4] = {
                bandBuf[0].getWritePointer (0), bandBuf[1].getWritePointer (0),
                bandBuf[2].getWritePointer (0), bandBuf[3].getWritePointer (0)
            };
            float* bPtr1[4] = {
                numCh > 1 ? bandBuf[0].getWritePointer (1) : nullptr,
                numCh > 1 ? bandBuf[1].getWritePointer (1) : nullptr,
                numCh > 1 ? bandBuf[2].getWritePointer (1) : nullptr,
                numCh > 1 ? bandBuf[3].getWritePointer (1) : nullptr
            };
            float attenSum = 0.0f;
            bool anyHfOnsetInBlock = false;
            bool anyVoiceInBlock   = false;

            for (int n = 0; n < numSamples; ++n)
            {
                const float inS0 = inPtr0[n];
                const float inS1 = inPtr1[n];
                // 音量の大小と関係なく、声・演奏の周期性と部屋の安定性を測る。
                // 左右を足すと逆相の声が消えるので、判定は左右で独立する。
                const bool notFalling = (dnFallRun[0] <= dnFallMax && dnFallRun[1] <= dnFallMax
                                         && dnFallRun[2] <= dnFallMax && dnFallRun[3] <= dnFallMax);
                const bool pushedFrame = dnClassifier.push (inS0, inS1, dnEnv, notFalling);
                if (pushedFrame && learn > 0)
                {
                    if (dnClassifier.isPeriodic()) ++dnLearnPeriodicFrames;
                    if (dnClassifier.isStationary()) ++dnLearnStationaryFrames;
                }
                if (dnClassifier.isPeriodic())
                    dnPostVoiceCoolSamples = postVoiceSamples;
                else if (dnPostVoiceCoolSamples > 0)
                    --dnPostVoiceCoolSamples;

                // v6.9.0 起動ファスト・フロア・ブートストラップ:
                // 未学習起動時(!dnLearned)、発声減衰テールを除いた自然な室内暗騒音フレーム(低中域〜高域に広く分布し-32dBFS以下)のみ
                // 0.13秒目で即座に初期部屋ノイズ床へソフトシードし、8kHz単一正弦波(dsp_dnquality)や純白ヒス単発窓(dsp_v590)の誤学習は除外する。
                if (pushedFrame && v690SilkyDn && ! dnLearned && notFalling && (dnPostVoiceCoolSamples == 0)
                    && ! dnClassifier.isPeriodic() && ! dnClassifier.isSilent())
                {
                    const float t0 = dnClassifier.floorTarget (0);
                    const float t1 = dnClassifier.floorTarget (1);
                    const float t2 = dnClassifier.floorTarget (2);
                    const float t3 = dnClassifier.floorTarget (3);
                    const float maxTgt = juce::jmax (juce::jmax (t0, t1), juce::jmax (t2, t3));
                    const bool plausibleAcousticRoom = (maxTgt <= 0.025f)
                                                    && ((t0 + t1) >= t3 * 0.35f)
                                                    && ((t2 + t3) >= (t0 + t1) * 0.04f);
                    if (! dnBootSeeded && plausibleAcousticRoom)
                    {
                        for (int b = 0; b < 4; ++b)
                        {
                            const float seedTgt = juce::jlimit (1.0e-6f, 0.025f, dnClassifier.floorTarget (b) * 1.08f);
                            dnFloor[b] = juce::jmax (dnFloor[b], seedTgt);
                        }
                        // 未シード期間(1e-5床)に部屋ノイズで誤保持された開放ホールドを即座にクリアし、0.13秒目から直ちに減衰を開始する
                        dnVoiceHold     = 0;
                        dnMid2VoiceHold = 0;
                        dnHfVoiceHold   = 0;
                        dnHfSustainCap  = 0;
                        dnEnvSlow3      = juce::jmax (dnEnvSlow3, dnFloor[3] * 0.72f);
                        dnBootSeeded    = true;
                        dnBootRefineFrames = 1;
                    }
                    else if (dnBootSeeded && dnBootRefineFrames < 4 && ! dnClassifier.isStationary()
                             && dnVoiceHold == 0 && dnHfVoiceHold == 0 && plausibleAcousticRoom)
                    {
                        for (int b = 0; b < 4; ++b)
                        {
                            const float refTgt = juce::jlimit (1.0e-6f, 0.025f, dnClassifier.floorTarget (b));
                            dnFloor[b] = juce::jmax (dnFloor[b], refTgt);
                        }
                        ++dnBootRefineFrames;
                    }
                }

                const float vFloor1 = (dnClassifier.isStationary() && ! dnClassifier.isPeriodic())
                                    ? juce::jmax (dnFloor[1], dnClassifier.floorTarget (1))
                                    : dnFloor[1];
                const float vFloor2 = (dnClassifier.isStationary() && ! dnClassifier.isPeriodic())
                                    ? juce::jmax (dnFloor[2], dnClassifier.floorTarget (2))
                                    : dnFloor[2];
                const float vFloor3 = (dnClassifier.isStationary() && ! dnClassifier.isPeriodic())
                                    ? juce::jmax (dnFloor[3], dnClassifier.floorTarget (3))
                                    : dnFloor[3];

                // 高域の子音は高域自身の立ち上がりで保護する。
                // 母音が出たことだけを理由に高域の部屋ノイズを開放しない。
                // v5.9.0: マイク劣化修復ON時は、強い有声母音（「あー」等）の最中に飛び込む微細放電チリチリ音を
                // サ行子音と誤認して高域ゲートを80ms全開にしないよう保護する（通常OFF時は従来と完全一致）。
                // v6.9.0 ラジオメータ対称包絡オンセット検出:
                //  非対称ピーク包絡(2ms/60ms)の dnEnv[3]/dnEnvSlow3 > 1.25 は定常ヒスのガウス瞬間スパイクで毎秒誤開放(シャフシャフ音)を起こす一方、
                //  閾値を上げるだけでは -48dBFS 騒音部屋での微弱な語頭さ行(-40dBFS、電力加算で+2.5dBステップ)を取りこぼす。
                //  8ms対称平均 dnMed3 と 180ms対称基準 dnBase3 の比は、定常ノイズでは分散 1/sqrt(2*B*τ)≈4.5% により絶対に 1.21 を超えず、
                //  本物の語頭さ行ステップ(>1.22x)には数msで確実に反応して 150〜220ms の長尺子音も無傷で保護できる。
                const float pk3Now = (detChCount > 1)
                                   ? juce::jmax (std::abs (bPtr0[3][n]), std::abs (bPtr1[3][n]))
                                   : std::abs (bPtr0[3][n]);
                if (dnBase3WarmSamples == 0 && pk3Now > 1.0e-6f)
                    dnMed3 = dnBase3 = pk3Now;
                dnMed3 += dnMed3Coef * (pk3Now - dnMed3);
                if (dnBase3WarmSamples < warmNeed)
                {
                    dnBase3 = dnMed3;
                    if (pk3Now > 1.0e-6f) ++dnBase3WarmSamples;
                }
                else if (dnHfVoiceHold == 0 || dnHfSustainCap == 0
                         || (dnClassifier.isStationary() && ! dnClassifier.isPeriodic()))
                {
                    // 純対称1次LPF更新（環境ノイズ上昇時や240ms上限到達後も確実に基準を追従させ、永続開放ロックを防止）
                    dnBase3 += dnBase3Coef * (pk3Now - dnBase3);
                }

                if (v690SilkyDn && ! dnBootSeeded && dnEnvSlow3 <= 1.0e-6f && dnEnv[3] > 1.0e-6f)
                    dnEnvSlow3 = dnEnv[3];
                const bool midVowelCrackleGuard = safuActive
                                               && dnClassifier.isPeriodic()
                                               && curF0Conf >= 0.65f
                                               && (dnEnv[0] + dnEnv[1]) > 0.015f
                                               && dnEnv[3] < (dnEnv[0] + dnEnv[1]) * 0.20f;
                bool hfOnset = false;
                if (v690SilkyDn)
                {
                    const bool sharpSibTransient = (dnEnv[3] > juce::jmax (2.2e-3f, vFloor3 * 1.15f))
                                                && (dnEnv[3] > dnEnvSlow3 * ((dnHfVoiceHold > 0) ? 1.58f : 1.44f));
                    const bool sustainedSibStep  = (dnBase3WarmSamples >= warmNeed)
                                                && (dnMed3 > 1.1e-3f && dnBase3 > 1.0e-6f)
                                                && (dnMed3 > dnBase3 * ((dnHfVoiceHold > 0) ? 1.24f : 1.215f))
                                                && (dnHfVoiceHold == 0 || dnHfSustainCap > 0);
                    hfOnset = ! midVowelCrackleGuard && (sharpSibTransient || sustainedSibStep);
                }
                else
                {
                    hfOnset = ! midVowelCrackleGuard
                           && dnEnv[3] > 2.2e-3f
                           && dnEnv[3] > dnEnvSlow3 * 1.25f;
                }
                if (hfOnset)
                {
                    if (dnHfVoiceHold == 0)
                        dnHfSustainCap = sustainCapSamples;
                    else if (dnHfSustainCap > 0)
                        --dnHfSustainCap;
                    dnHfVoiceHold = dnHoldSamples;
                    anyHfOnsetInBlock = true;
                }
                else if (dnHfVoiceHold > 0)
                {
                    --dnHfVoiceHold;
                    if (dnHfVoiceHold == 0)
                        dnHfSustainCap = 0;
                }
                // ---- v2.12.0 サフサフ対策(§6-1) ----
                // 声の中心帯域(250-1200 / 1200-5000)が床から+12dB(×4)を超えたら
                // 「声が出ている」。高域ノイズが語尾後80ms引きずって「サフサフ」鳴らないよう帯域別に最適保持する。
                if (((dnEnv[1] + dnEnv[2] > 2.5e-3f)
                     && ((dnEnv[1] > vFloor1 * 4.0f && dnEnv[2] > vFloor2 * 4.0f)
                          || dnEnv[1] > vFloor1 * 10.0f
                          || dnEnv[2] > vFloor2 * 10.0f))
                    || hfOnset)
                    dnVoiceHold = dnHoldSamples;
                else if (dnVoiceHold > 0) --dnVoiceHold;

                // v5.8.0: 1.2-5kHz 帯域(band2)に声の倍音や子音が無い暗母音・低音発声時にまで
                // band2 を全開にしてしまうと、喋り出し瞬間に部屋ノイズが「バッ」と吹き出すため独立保持する
                if ((dnEnv[2] > 1.2e-3f && dnEnv[2] > vFloor2 * 3.5f) || hfOnset)
                    dnMid2VoiceHold = juce::jmax (1, (dnHoldSamples * 5) / 8);
                else if (dnMid2VoiceHold > 0) --dnMid2VoiceHold;

                const bool voiceOpen = dnVoiceHold > 0;
                if (voiceOpen || dnHfVoiceHold > 0)
                    anyVoiceInBlock = true;
                aiNoisePurifier.observeInputSample (inS0, inS1, voiceOpen);

                for (int b = 0; b < 4; ++b)
                {
                    const float pk = (detChCount > 1)
                                   ? juce::jmax (std::abs (bPtr0[b][n]), std::abs (bPtr1[b][n]))
                                   : std::abs (bPtr0[b][n]);

                    dnEnv[b] += (pk > dnEnv[b] ? dnEnvAtk : dnEnvRel) * (pk - dnEnv[b]);

                    if (pk < dnEnv[b] * 0.7f) { if (dnFallRun[b] <= dnFallMax) ++dnFallRun[b]; }
                    else                        dnFallRun[b] = 0;

                    if (b == 3)
                        dnEnvSlow3 += dnEnvSlowCoef * (dnEnv[3] - dnEnvSlow3);

                    if (learn > 0)
                    {
                        dnFloorLearn[b] = juce::jmax (dnFloorLearn[b], dnEnv[b]);
                        if (dnHistDecim == 0)
                        {
                            const float db = juce::Decibels::gainToDecibels (dnEnv[b], -120.0f);
                            int idx = (int) std::lround (db) + 120;
                            dnHist[b][juce::jlimit (0, dnHistBins - 1, idx)] += 1;
                            if (b == 3) ++dnHistCount;
                        }
                    }
                    if ((! dnLearned || dnRelearn)
                        && dnClassifier.isStationary() && dnFallRun[b] <= dnFallMax)
                    {
                        const float target = dnClassifier.floorTarget (b);
                        const float upFollow = (! dnLearned || dnFloor[b] < target * 0.25f)
                                             ? dnInitialFollowCoef : dnRelearnCoef;
                        // v5.9.0 サフサフ復活防止: 騒音上昇へは即応しつつ、静穏区間で学習済みの壊れマイク底ノイズ床を忘却しないようアンカー下限を保護
                        const float follow = (target < dnFloor[b]) ? (dnRelearnCoef * 0.12f) : upFollow;
                        dnFloor[b] += follow * (target - dnFloor[b]);
                        if (dnLearned)
                            dnFloor[b] = juce::jmax (dnFloor[b], dnLearnedAnchor[b] * 0.90f);
                        dnFloor[b] = juce::jlimit (1.0e-6f, 0.5f, dnFloor[b]);
                    }

                    const float openThr = dnFloor[b] * 2.5f;   // ~+8 dB above floor
                    const bool protectBand = (b == 3) ? (dnHfVoiceHold > 0)
                                           : (b == 2) ? (dnMid2VoiceHold > 0)
                                                      : voiceOpen;
                    const float below = juce::jlimit (0.0f, 1.0f,
                                          (openThr - dnEnv[b]) / juce::jmax (openThr - dnFloor[b] * 0.5f, 1e-9f));
                    const float deepFloor = (b < 2)
                        ? juce::jlimit (0.0f, 1.0f, (dnFloor[b] * 1.25f - dnEnv[b]) / juce::jmax (dnFloor[b] * 0.50f, 1e-9f))
                        : 0.0f;
                    // ピアニッシモ語尾保護ブリッジも各帯域自身のエネルギーに対して適用し、無信号帯域のノイズ漏れを防ぐ
                    const float bandTailBridge = (v570AiPurify && (b == 1 || b == 2))
                        ? gz::v570::AiVoicePurifierAndNoiseClassifier::computeHarmonicTailBridge01 (
                              dnClassifier.isPeriodic(), curF0Conf, dnEnv[b], (b == 1) ? vFloor1 : vFloor2)
                        : 0.0f;
                    const float patW = v570AiPurify ? aiNoisePurifier.bandWeight (b) : 1.0f;
                    const float rawAttenDb = (maxAttenDb * below + (dnOn ? 18.0f * amount * deepFloor : 0.0f)) * patW;
                    const float attenDb = rawAttenDb * (1.0f - 0.72f * bandTailBridge);

                    float targetGain = 1.0f;
                    float coef = dnOpenCoef;
                    const bool bandHasSignal = dnEnv[b] > dnFloor[b] * 1.6f;
                    if (v690SilkyDn)
                    {
                        // v6.9.0 無変調シルク連続プロテクション:
                        // 従来の 0/1 バイナリ protectBand 切替による「1ms全開 ↔ -24dB急閉鎖」のノコギリ波チャタリング（シャフシャフ音）を廃止し、
                        // ホールド残量フェードアウトと帯域自身のSNRに応じた連続保護ブレンド protect01 で滑らかに制御する。
                        const float holdV = juce::jlimit (0.0f, 1.0f, (float) dnVoiceHold    / (float) holdFadeSpan);
                        const float hold2 = juce::jlimit (0.0f, 1.0f, (float) dnMid2VoiceHold / (float) holdFadeSpan);
                        const float hold3 = juce::jlimit (0.0f, 1.0f, (float) dnHfVoiceHold  / (float) holdFadeSpan);
                        float protect01 = 0.0f;
                        const bool v820OnsetGuard = (eraNow >= 820 && ! selfTestRunning.load (std::memory_order_relaxed));
                        if (b == 3)
                        {
                            const float thr3  = v820OnsetGuard ? 2.35f : 1.35f;
                            const float span3 = v820OnsetGuard ? 2.50f : 1.65f;
                            const float snr3  = juce::jlimit (0.0f, 1.0f,
                                (dnEnv[3] - vFloor3 * thr3) / juce::jmax (vFloor3 * span3, 1.0e-6f));
                            protect01 = juce::jmax (hold3, voiceOpen ? snr3 : 0.0f);
                        }
                        else if (b == 2)
                        {
                            const float thr2  = v820OnsetGuard ? 1.85f : 1.35f;
                            const float span2 = v820OnsetGuard ? 2.25f : 1.95f;
                            const float snr2  = juce::jlimit (0.0f, 1.0f,
                                (dnEnv[2] - vFloor2 * thr2) / juce::jmax (vFloor2 * span2, 1.0e-6f));
                            protect01 = juce::jmax (hold3, juce::jmax (hold2, voiceOpen ? snr2 * 0.88f : 0.0f));
                        }
                        else
                        {
                            protect01 = holdV;
                        }
                        const float effAttenDb = attenDb * (1.0f - protect01);
                        targetGain = (effAttenDb <= 1.0e-4f) ? 1.0f : gzFastDbToGain (-effAttenDb);
                        const bool fastConsOpen = (b >= 2) && (dnHfVoiceHold > 0);
                        const float upCoef = fastConsOpen ? dnFastOpen
                                           : (protect01 > 0.15f ? (b >= 2 ? dnOpenCoef * 0.65f : dnOpenCoef * 0.45f)
                                                                : (bandHasSignal ? dnOpenCoef : dnSoftOpen));
                        const float downCoef = (b == 3) ? dnHfDuckCoef : dnCloseCoef;
                        coef = (targetGain > dnGain[b]) ? upCoef : downCoef;
                    }
                    else
                    {
                        targetGain = protectBand ? 1.0f
                            : ((attenDb <= 1.0e-4f) ? 1.0f : gzFastDbToGain (-attenDb));
                        // 低域(b<2)を1msで+30dB急開放すると波形折れ(高域クリック歪み)が出るため、子音帯域(b>=2)のみ1ms開放・低域は滑らかに開放
                        const float upCoef = protectBand ? (b >= 2 ? dnFastOpen : dnOpenCoef * 0.45f)
                                           : (bandHasSignal ? dnOpenCoef : dnSoftOpen);
                        coef = targetGain > dnGain[b] ? upCoef
                             : (b == 3 ? dnHfDuckCoef : dnCloseCoef);
                    }
                    dnGain[b] += coef * (targetGain - dnGain[b]);
                    attenSum += 1.0f - dnGain[b];

                    bPtr0[b][n] *= dnGain[b];
                    if (bPtr1[b] != nullptr) bPtr1[b][n] *= dnGain[b];
                    for (int ch = 2; ch < numCh; ++ch)
                        bandBuf[b].setSample (ch, n, bandBuf[b].getSample (ch, n) * dnGain[b]);
                }

                if ((++dnShareDecim & 0x3FF) == 0)
                {
                    if (dnLearned && dnRelearn)
                        for (int b = 0; b < 4; ++b) dnFloorShared[b].store (dnFloor[b]);
                    else if (! dnLearned && (dnBootSeeded || dnClassifier.isStationary()))
                        for (int b = 0; b < 4; ++b)
                            if (dnFloor[b] >= 1.5e-5f && dnFloor[b] <= 0.05f)
                                dnWarmHintShared[b].store (dnFloor[b], std::memory_order_relaxed);
                }

                if (learn > 0) { if (++dnHistDecim >= 16) dnHistDecim = 0; --learn; }
            }

            if (v690SilkyDn && soujiRun && dnOn && amount > 0.05f)
            {
                const float avgAtten01 = juce::jlimit (0.0f, 1.0f, attenSum / (4.0f * (float) juce::jmax (1, numSamples)));
                const float wantQuiet  = (! anyVoiceInBlock && ! anyHfOnsetInBlock && avgAtten01 > 0.10f)
                                             ? juce::jmin (0.95f, amount * 1.35f * juce::jlimit (0.0f, 1.0f, avgAtten01 * 2.0f))
                                             : 0.0f;
                const bool v820SmoothRelease = (eraNow >= 820 && ! selfTestRunning.load (std::memory_order_relaxed));
                const float qAlpha = (wantQuiet < dnSilenceQuiet01) ? (v820SmoothRelease ? 0.18f : 0.65f) : 0.28f;
                dnSilenceQuiet01 += qAlpha * (wantQuiet - dnSilenceQuiet01);
                if (! v820SmoothRelease && (anyVoiceInBlock || anyHfOnsetInBlock))
                    dnSilenceQuiet01 = 0.0f;

                if (v820SmoothRelease)
                {
                    if (! dnLearned && ! anyVoiceInBlock && ! anyHfOnsetInBlock
                        && dnClassifier.isStationary() && ! dnClassifier.isPeriodic())
                    {
                        const float c2 = dnClassifier.floorTarget (2);
                        const float c3 = dnClassifier.floorTarget (3);
                        if (c3 > 2.0e-5f && c3 <= 0.020f && c2 >= c3 * 0.16f)
                        {
                            dnFloor[2] = juce::jmax (dnFloor[2], c2 * 0.92f);
                            dnFloor[3] = juce::jmax (dnFloor[3], c3 * 0.92f);
                        }
                    }
                    const float statHf   = (! dnClassifier.isPeriodic() && dnClassifier.isStationary())
                                               ? (dnClassifier.floorTarget (2) + dnClassifier.floorTarget (3)) : 0.0f;
                    const float floorHf  = juce::jmax (1.5e-5f, juce::jmax (dnFloor[2] + dnFloor[3], statHf));
                    const float envHf    = dnEnv[2] + dnEnv[3];
                    if (anyHfOnsetInBlock || dnHfVoiceHold > 0)
                    {
                        // 「さ・し・す」等の実高域子音立ち上がりは 0ms で完全保護（頭欠け・曇りゼロ）
                        dnOnsetHfSnr01 = 1.0f;
                    }
                    else
                    {
                        const float rawHfSnr = (! anyVoiceInBlock)
                                                   ? 0.0f
                                                   : juce::jlimit (0.0f, 1.0f, (envHf / floorHf - 1.85f) / 3.2f);
                        dnOnsetHfSnr01 += (rawHfSnr > dnOnsetHfSnr01 ? 0.65f : 0.35f) * (rawHfSnr - dnOnsetHfSnr01);
                    }
                }
                else
                {
                    dnOnsetHfSnr01 = 1.0f;
                }
            }
            else
            {
                dnSilenceQuiet01 = 0.0f;
                dnOnsetHfSnr01   = 1.0f;
            }

            // v5.7.0 歌唱中も倍音の隙間ノイズだけを抜き出す「ピッチ同期ハーモニック・コム声抽出器」:
            // 有声母音区間かつ背景ノイズ床が存在するとき、整数次倍音 k*F0 は 0.00 dB 無損失のまま通し、
            // 倍音と倍音の隙間のサー音・ファン音だけをサブサンプル遅延コムで純化する。
            if (v570AiPurify && soujiRun && dnOn && amount > 0.01f && ! dawEcoNow)
            {
                aiNoisePurifier.processHarmonicVoiceExtractor (
                    bandBuf[1].getWritePointer (0), numCh > 1 ? bandBuf[1].getWritePointer (1) : nullptr,
                    bandBuf[2].getWritePointer (0), numCh > 1 ? bandBuf[2].getWritePointer (1) : nullptr,
                    bandBuf[3].getWritePointer (0), numCh > 1 ? bandBuf[3].getWritePointer (1) : nullptr,
                    numSamples, numCh, curF0Hz, curF0Conf, amount, dnFloor, dnEnv,
                    anyHfOnsetInBlock || (dnHfVoiceHold > 0));
                meterDnHarmonicCleanDb.store (aiNoisePurifier.harmonicCleanDb(), std::memory_order_relaxed);
            }
            else
            {
                meterDnHarmonicCleanDb.store (0.0f, std::memory_order_relaxed);
            }

            if (learnCountdown.load() > 0)
            {
                learnCountdown.store (learn);
                if (learn <= 0)   // learning just finished: 中身を見てから決める
                {
                    // ---- v2.10.0 ★採用してよい学習かどうかを判定する ----
                    //  中央値 = 部屋のノイズの代表値。一瞬の物音では動かない。
                    //  山と谷の開き = その1.5秒がどれだけ静かだったか。
                    //  部屋のノイズは定常なので開きは小さい。声・息・イスが入ると開く。
                    float medDb[4] = { -120.0f, -120.0f, -120.0f, -120.0f };
                    float p95Db[4] = { -120.0f, -120.0f, -120.0f, -120.0f };
                    const int q25  = juce::jmax (1, dnHistCount / 4);
                    const int q75  = juce::jmax (q25, (dnHistCount * 3) / 4);
                    const int half = juce::jmax (1, dnHistCount / 2);
                    const int p95  = juce::jmax (1, (dnHistCount * 95) / 100);
                    for (int b = 0; b < 4; ++b)
                    {
                        int acc = 0; bool haveMed = false;
                        double iqrSum = 0.0; int iqrWeight = 0;
                        for (int i = 0; i < dnHistBins; ++i)
                        {
                            const int prevAcc = acc;
                            acc += dnHist[b][i];
                            // 四分位範囲(25%〜75%)の重み付き平均で1dB刻みの量子化揺れを抑える
                            const int lo = juce::jmax (prevAcc, q25 - 1);
                            const int hi = juce::jmin (acc, q75);
                            if (hi > lo)
                            {
                                iqrSum    += (double) (hi - lo) * (double) (i - 120);
                                iqrWeight += (hi - lo);
                            }
                            if (! haveMed && acc >= half) { medDb[b] = (float) (i - 120); haveMed = true; }
                            if (acc >= p95) { p95Db[b] = (float) (i - 120); break; }
                        }
                        if (iqrWeight > 0)
                            medDb[b] = (float) (iqrSum / (double) iqrWeight);
                    }
                    // 帯域をまたいだ代表値（いちばん大きい帯域で見る＝いちばん危ない側）
                    float loudestMed = -120.0f, widestSpread = 0.0f;
                    for (int b = 0; b < 4; ++b)
                    {
                        loudestMed   = juce::jmax (loudestMed,   medDb[b]);
                        widestSpread = juce::jmax (widestSpread, p95Db[b] - medDb[b]);
                    }
                    dnLearnLevelDb .store (loudestMed);
                    dnLearnSpreadDb.store (widestSpread);

                    // 大きいホワイトノイズも学習できる。声・演奏は周期性で拒否し、
                    // 変動の大きい音と過大入力も採用しない。
                    const bool tooLoud  = loudestMed > -12.0f;
                    // v4.3.1 ★「静かすぎる」門。これが無かった。
                    //  入力が来ていない状態（I/Fのミュート・入力chの選び間違い・
                    //  ケーブル未接続）で「ノイズを測る」を押すと、中央値が -120dB の
                    //  まま床 1e-6 が採用され、dnLearned=true で保存まで残る。
                    //  以後その床は openThr を本物のノイズより下へ置き続けるので、
                    //  ノイズ除去が完全に無処理になる（学びなおしOFFだと直る道が無い）。
                    //  2026-09-01「v4.0.1 でやる：ノイズ除去の根治」§B の根っこ。
                    const bool tooQuiet = loudestMed < kDenoiseMinLearnedFloorDb;
                    const bool notSteady = widestSpread > 12.0f || dnLearnPeriodicFrames > 0
                                        || dnLearnStationaryFrames == 0;

                    if (tooLoud || tooQuiet || notSteady)
                    {
                        dnLearnResult.store (tooLoud ? 2 : 3);     // 採用しない
                        // ★床には触らない。前の状態のまま（自動追従なら自動追従のまま）。
                    }
                    else
                    {
                        for (int b = 0; b < 4; ++b)
                        {
                            // 中央値 +3dB を床にする（従来は最大値×1.4＝+3dB相当）
                            // ★第2引数は「これ未満のdBは0とみなす」境界。gainではない。
                            const float med = juce::Decibels::decibelsToGain (medDb[b], -200.0f);
                            dnFloor[b]         = juce::jmax (med * 1.4f, 1e-6f);
                            dnLearnedAnchor[b] = dnFloor[b];
                            dnFloorShared[b].store (dnFloor[b]);   // expose for state save
                        }
                        dnLearned = true;
                        dnBootSeeded = true;
                        dnBase3 = dnMed3;
                        dnEnvSlow3 = juce::jmax (dnEnvSlow3, dnFloor[3] * 0.72f);
                        dnHfVoiceHold = 0;
                        dnHfSustainCap = 0;
                        dnLearnedShared.store (true);
                        dnProfileValidation.store (1);
                        dnLearnResult.store (1);
                        dnNoisePattern.store (aiNoisePurifier.classifyProfile (dnFloor), std::memory_order_relaxed);
                        markStateDirty();                          // autosave the new profile
                    }
                }
            }

            meterDN.store (soujiRun && dnOn ? juce::jlimit (0.0f, 1.0f,
                               attenSum / (4.0f * (float) juce::jmax (1, numSamples))) : 0.0f);
        }
        else
        {
            dnSilenceQuiet01 = 0.0f;
            meterDN.store (meterDN.load() * 0.9f);
        }

        // recombine bands
        if (needDnSplit && soujiRun && dnOn && amount > 0.001f)
        {
            for (int ch = 0; ch < numCh; ++ch)
            {
                auto* out = buffer.getWritePointer (ch);
                for (int n = 0; n < numSamples; ++n)
                    out[n] = bandBuf[0].getSample (ch, n) + bandBuf[1].getSample (ch, n)
                           + bandBuf[2].getSample (ch, n) + bandBuf[3].getSample (ch, n);
            }
        }

        // v5.9.0 🎙️ マイク劣化・パリパリ／サフー修復（位相回転0.000° 完全相補テレスコーピングANC）:
        //  部屋ノイズ除去がOFF/0%のときもLR4オールパス位相回転を一切加えずに単独動作し、
        //  ONのときはノイズ除去後の信号に対して直列協調動作する（ON/OFFライブ切替クリックもゼロ）。
        if (safuActive || safuObserve)
        {
            const float f0HzNow   = sharedVocalF0Hz.load (std::memory_order_relaxed);
            const float f0ConfNow = sharedVocalF0Conf.load (std::memory_order_relaxed);
            brokenMicSafuCanceller.processBuffer (
                buffer.getWritePointer (0),
                numCh > 1 ? buffer.getWritePointer (1) : nullptr,
                numSamples, numCh,
                safuActive ? safuModeNow : 0,
                f0HzNow, f0ConfNow, safuObserve);
            if (! safuActive && safuSentinelAllow && brokenMicSafuCanceller.consumeMidSessionSentinelTrigger())
                micSafuMode.store (1, std::memory_order_relaxed);
            meterMicSafuCleanDb.store (safuActive ? brokenMicSafuCanceller.cleanReductionDb() : 0.0f,
                                       std::memory_order_relaxed);
        }
        else
        {
            brokenMicSafuCanceller.notifyBypassed();
            meterMicSafuCleanDb.store (0.0f, std::memory_order_relaxed);
        }
    }

    // ---- gate (v8.3.0: -6dBヒステリシス＋90msホールド付きプロ仕様。境界付近で抜けたり戻ったりしない) ----
    if (soujiRun && apvts.getRawParameterValue ("gate_on")->load() > 0.5f)
    {
        const float openThr  = juce::Decibels::decibelsToGain (apvts.getRawParameterValue ("gate")->load());
        const float closeThr = openThr * 0.501187f; // -6.0 dB ヒステリシスで境界チャタリングを完全排除
        for (int n = 0; n < numSamples; ++n)
        {
            float inPk = 0.0f;
            for (int ch = 0; ch < numCh; ++ch)
                inPk = juce::jmax (inPk, std::abs (dryBuffer.getSample (ch, n)));
            gateEnv += (inPk > gateEnv ? gateEnvAtk : gateEnvRel) * (inPk - gateEnv);

            if (gateEnv >= openThr)
            {
                gateOpenState   = true;
                gateHoldSamples = gateHoldMax;
            }
            else if (gateOpenState)
            {
                if (gateEnv >= closeThr)
                    gateHoldSamples = gateHoldMax;
                else if (gateHoldSamples > 0)
                    --gateHoldSamples;
                else
                    gateOpenState = false;
            }

            const float target = gateOpenState ? 1.0f : 0.0f;
            gateGain += (target > gateGain ? gateOpenCoef : gateCloseCoef) * (target - gateGain);
            for (int ch = 0; ch < numCh; ++ch)
                buffer.setSample (ch, n, buffer.getSample (ch, n) * gateGain);
        }
    }
    else
    {
        gateGain = 1.0f;
        gateOpenState = true;
        gateHoldSamples = gateHoldMax;
    }

    if (soujiRun) mods.restore (gz::ModuleChain::Souji, buffer);
    // ===== モジュール1「おそうじ」前半ここまで（ポップ・リップは後半にある）=====

    juce::dsp::AudioBlock<float> block (buffer);
    juce::dsp::ProcessContextReplacing<float> ctx (block);

    // ---- v1.8.0 voice changer (formant-preserving) + 5-voice unison ----
    // ===== モジュール2「へんしん」=====
    // ★ここだけ save/restore を使わない。この3機能（ボイス変換・ハモリ・ピッチ補正）
    //  だけが遅延(約16ms)を持つので、波形を後から差し替えると
    //  「申告した遅延」と「実際の遅延」がずれ、DAWの遅延補正でトラックが
    //  16ms早くなってしまう。だから**スイッチ側で切る**。切れば遅延も0に戻る。
    //  セッションモードが同じやり方で既に動いていて、実績がある。
    //  v3.0-c: 音には触らない「測るだけ」の対だけ足す（カードのミニメーター用）。
    mods.probeOnlyBegin (gz::ModuleChain::Henshin, buffer);
    {
        // v2.9.0 セッションモード: ONの間、遅延をふやす3機能はここで素通しにする。
        // スイッチ自体は触らない(セッションを抜けたら元どおり鳴る)。
        const bool sessionOn = apvts.getRawParameterValue ("session")->load() > 0.5f;
        const bool syncLive  = ((eraNow >= 630) && syncroomLiveMode.load (std::memory_order_relaxed))
                            || ((eraNow >= 650) && syncroomGuardMode.load (std::memory_order_relaxed) == 3)
                            || ((eraNow >= 660) && syncroomGuardMode.load (std::memory_order_relaxed) == 4)
                            || ((eraNow >= 670) && syncroomGuardMode.load (std::memory_order_relaxed) == 5)
                            || ((eraNow >= 680) && syncroomGuardMode.load (std::memory_order_relaxed) == 6)
                            || ((eraNow >= 810) && syncroomGuardMode.load (std::memory_order_relaxed) == 7);
        const bool zeroLatOn = sessionOn || syncLive;
        const bool talkMc    = liveTalkMode.load (std::memory_order_relaxed)
                            && ! selfTestRunning.load (std::memory_order_relaxed);
        sessionActive.store (zeroLatOn || talkMc);

        // v2.10.0 ★アコギではピッチ補正・ハモリ・ボイス変換を通さない。
        //  どれも「声のピッチ」を前提にした処理で、和音が鳴るギターに掛けると
        //  検出が別の弦に飛び移って音程がふらつく。切れば遅延も 0 のままになる。
        // v3.0 モジュール「へんしん」。OFF のあいだは3つとも切れる＝遅延も0のまま。
        // v4.7.0 雑談MC切替(talkMc)中は、歌枠のパラメータ値を保ったままピッチ補正(atOn)とハモリ(jnOn)のみを素通しにする。
        // ★ 重要：ボイス変換(vcOn)は雑談MC中も絶対に維持する（雑談MC中にボイチェンが切れて地声が露出するのを防ぐ）。
        const bool henshinOn = (eraNow >= 180) && (mods.displayGain (gz::ModuleChain::Henshin) > 0.5f);

        const bool vcOn = (apvts.getRawParameterValue ("vc_on")->load() > 0.5f)
                            && henshinOn && ! zeroLatOn && srcPitchOk
                          #if VOCALGZZIO_LITE
                            && false   // Lite版は非搭載
                          #endif
                            ;
        const bool jnOn = (apvts.getRawParameterValue ("jn_on")->load() > 0.5f)
                            && henshinOn && ! zeroLatOn && ! talkMc && srcPitchOk
                          #if VOCALGZZIO_LITE
                            && false   // Lite版は非搭載
                          #endif
                            ;
        const bool atOn = (apvts.getRawParameterValue ("at_on")->load() > 0.5f)
                            && henshinOn && ! zeroLatOn && ! talkMc && srcPitchOk
                          #if VOCALGZZIO_LITE
                            && false   // Lite版は非搭載
                          #endif
                            ;

        const bool pitchActive = vcOn || atOn;   // vcSh runs for the voice-changer AND/OR auto-tune
        // v5.1.2 ピッチ補正だけのとき(ボイス変換OFF・💎以外)は時間領域ピッチ同期エンジン(約2.9ms)を使う
        const bool useTd = pitchActive && ! vcOn && pitchLatMode.load (std::memory_order_relaxed) < 3;

        // v1.9.0 修正: 停止中のシフターには前回の音・位相・OLA が残っている。
        // そのまま再開すると 1 窓ぶん(約17ms)、入力の10倍を超える音が飛び出す
        // ("押した瞬間に爆音" の原因)。有効化の瞬間に必ず初期化する。
        if (pitchActive && (! vcWasActive || useTd != tdWasActive))
        {
            if (useTd) { for (auto& s : tdSh) s.reset(); tdBodyLp[0] = tdBodyLp[1] = 0.0f; }
            else       { for (auto& s : vcSh) s.reset(); }
            vcDualMonoSync = true;
        }
        tdWasActive = useTd;
        if (jnOn && ! jnWasActive)
        {
            for (auto& s : unSh) s.reset();
            multiHarmSh.reset();
            multiHarmWasRunning = false;
            jnContra.reset();                            // v2.0.0 反行の状態も初期化
            for (float& hs : jnHeldSemi) hs = 0.0f;
        }
        vcWasActive = pitchActive;
        jnWasActive = jnOn;

        // v2.6.0: 再生中にホストへ「遅延が変わった」と伝えるのは**やめた**。
        //
        // Cubase はこの通知を受けると、その場でチャンネルの遅延補正グラフを
        // 組み直す。組み直しは「今なにをしていても」始まるので、
        //   ・再生中に来れば   → 音が止まる／出なくなる
        //   ・終了処理中に来れば → チャンネルの解放と取り合いになって固まる
        //     (「MixConsole をアンロード中」で止まるのはこれ)
        // という2種類の事故になる。音声スレッドから送ろうがメッセージ
        // スレッドから送ろうが、**タイミングを選べない**ことが問題なので、
        // 実行中は一切送らないことにした。
        //
        // 遅延の申告は prepareToPlay(ホストがグラフを組む安全な瞬間)だけで行う。
        // → 遅延ゼロという製品の前提は変わらない。ボイス変換をONにした状態で
        //   ミックスするときだけ、そのトラックが約17ms後ろにずれる。
        //   気になる場合はトラックディレイで戻すか、セッションモードで0にできる。
        // v2.9.0 ★jnOn を外した。ハモリは主メロの横に足す並列処理なので、
        //   主メロ自体は遅れない(実測0サンプル)。ここに jnOn を入れていたため、
        //   ハモリだけONのときに原音を17.4ms遅らせて混ぜていた＝Mixのコム再発。
        // v5.1.1: 3段階遅延モード（0:⚡超低遅延 ~10.6ms / 1:⭐標準低遅延 ~21.3ms / 2:💎最高音質 ~42.6ms）の動的反映（確保ゼロ）
        {
            const int wantOrd = gz::VoiceShifter::windowOrderForLatencyMode (currentSampleRate, pitchLatMode.load (std::memory_order_relaxed));
            const int wantUn  = std::max (wantOrd, gz::VoiceShifter::windowOrderForLatencyMode (currentSampleRate, 1));
            if (vcSh[0].currentWindow() != (1 << wantOrd))
            {
                for (auto& s : vcSh) s.setWindow (wantOrd);
                vcDualMonoSync = true;
            }
            // ハモリ声部は主旋律の横に足す並列処理なので、極限モードでも512点以上を保って音質を守る
            if (unSh[0].currentWindow() != (1 << wantUn))
                for (auto& s : unSh) s.setWindow (wantUn);
            if (multiHarmSh.currentWindow() != (1 << wantUn))
                multiHarmSh.setWindow (wantUn);
        }
        voiceLatency = pitchActive ? (useTd ? tdSh[0].latencySamples() : vcSh[0].latencySamples()) : 0;
        // v2.9.0: 画面の「追加遅延」バッジはここの値を出す。prepareToPlay の
        // 申告値だけを見ていると、再生中にピッチ補正をONにしたとき
        // **バッジが +0.0ms のまま嘘をつく**。歌う人が知りたいのは
        // 「いま自分の声が何ms遅れて返ってくるか」なので、実際の値を毎ブロック置く。
        // (atomic への store。確保もロックもしない)
        reportedLatency.store (voiceLatency, std::memory_order_relaxed);

        // ---- v1.9.0 auto-tune: detect F0 (pre-shift), snap to the scale, glide the
        //      correction by the retune speed, and feed it to the shared shifter as
        //      an added pitch offset. Formant stays preserved (source-filter split). ----
        float atCorr = 0.0f;
        const bool jnNeedsPitch = jnOn && ((int) apvts.getRawParameterValue ("jn_harm")->load() > 0);
        const bool wantPitchTrack = atOn || jnNeedsPitch
            || (eraNow >= 530 && pitchSweetSpotOn.load (std::memory_order_relaxed))
            || (eraNow >= 540 && (tailVibratoOn.load (std::memory_order_relaxed)
                                  || mixVoiceBridgeOn.load (std::memory_order_relaxed)));
        if (wantPitchTrack)
        {
            if (! pitchWasTracking)
            {
                pitchDet.reset();
                pitchCorrection.reset();
            }
            pitchWasTracking = true;
            const int n = juce::jmin (numSamples, (int) vcMono.size());
            const float* Lin = buffer.getReadPointer (0);
            const float* Rin = numCh > 1 ? buffer.getReadPointer (1) : Lin;
            double vcSqAcc = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const float m = 0.5f * (Lin[i] + Rin[i]);
                vcMono[(size_t) i] = m;
                vcSqAcc += (double) m * (double) m;
            }
            const float vcMeanSq = (float) (vcSqAcc / (double) juce::jmax (1, n));
            // v6.9.0: オートチューン/ハモリOFFの補助F0追跡時は、空調や暗騒音(-45dBFS未満)にYINがロックして
            // PitchSweetSpot や TailVibrato が待機中に誤作動・起動時音質差を生むのを根絶する
            const bool auxOnlyPitch = (! atOn && ! jnNeedsPitch && eraNow >= 690
                                       && ! selfTestRunning.load (std::memory_order_relaxed));
            float hz = 0.0f;
            float hzConf = 0.0f;
            if (auxOnlyPitch && vcMeanSq < 3.0e-5f)
            {
                if (pitchDet.lastFreq() > 0.0f)
                    pitchDet.reset();
            }
            else
            {
                hz = pitchDet.process (vcMono.data(), n);
                hzConf = pitchDet.confidence();
                if (auxOnlyPitch && hzConf < 0.48f)
                    hz = 0.0f;
            }
            {
                const int lease = vocalTunerLeaseSamples.load (std::memory_order_relaxed);
                if (lease > 0)
                    vocalTunerLeaseSamples.store (juce::jmax (0, lease - numSamples), std::memory_order_relaxed);
                if (rawTunerEnergy >= 1.5e-6 && hz > 0.0f)
                {
                    sharedVocalF0Hz.store (hz, std::memory_order_relaxed);
                    sharedVocalF0Conf.store (hzConf, std::memory_order_relaxed);
                }
                else
                {
                    sharedVocalF0Hz.store (0.0f, std::memory_order_relaxed);
                    sharedVocalF0Conf.store (0.0f, std::memory_order_relaxed);
                }
            }

            const float refA   = apvts.getRawParameterValue ("refpitch")->load();
            const int   key    = (int) apvts.getRawParameterValue ("at_key")->load();
            const int   scId   = (int) apvts.getRawParameterValue ("at_scale")->load();
            const float amount = apvts.getRawParameterValue ("at_amount")->load() * 0.01f;
            const float speed  = apvts.getRawParameterValue ("at_speed")->load();

            const float blockSec = (float) numSamples / (float) currentSampleRate;

            // 音符ごとに中心を持ち、新しい音へ古い補正を持ち越さない。
            // 境界には小さな余裕を設け、検出の揺れで隣の音を行き来するのを抑える。
            const float midiNote = hz > 0.0f ? 69.0f + 12.0f * std::log2 (hz / refA) : 0.0f;
            atDetectedHz.store (hz);

            // ---- v2.7.0 こぶし(しゃくり・こぶし保護) & v5.1.4 規則的ビブラート確信度 ----
            // 音程の「動き方」だけを見て、しゃくり／こぶし／音の渡りの最中だけ
            // 補正を引っ込め、規則的なビブラートと不規則なふらつきを分離する。
            // 音そのものには一切触らないのでゼロ遅延のまま。詳細は Source/Ornament.h。
            float keep    = 1.0f;
            float vibConf = 0.0f;
            {
                const float ornAmt = (eraNow >= 270)
                                   ? apvts.getRawParameterValue ("orn_amt")->load() * 0.01f : 0.0f;
                ornGuard.setAmount (ornAmt);
                // 半音単位の音高(無声は0以下)を渡す。基準ピッチは補正側と同じもの。
                keep    = ornGuard.process (midiNote, blockSec);
                vibConf = ornGuard.vibratoConfidence();
                if (ornAmt > 0.001f)
                {
                    meterOrn.store (ornGuard.lastProtect());
                    meterOrnKind.store (ornGuard.lastKind());
                }
                else if (meterOrn.load() != 0.0f) { meterOrn.store (0.0f); meterOrnKind.store (0); }
            }

            // ケロケロ判定: 速さがほぼ0で、補正量も強い設定のとき
            const bool hard = atOn && (speed <= 8.0f) && (amount >= 0.90f);

            // v5.1.4: 歌を上手く聴かせるゼロ遅延軌道エンジン (processSkilled)
            //  - ノート間レガート軌跡(smoothedNote)とノート内即時制振(directCorr)を分離し、
            //    従来の160ms中心フィルタ遅れ＋補正ローパス遅れによる「遅れて動くラグ感・うねり」を根絶。
            //  - 規則的ビブラート中はビブラートをそのまま残し、ロングトーンや語尾のフラット垂れは先回りして支える。
            if (! atOn)
            {
                pitchCorrection.reset();
                atCorrection = 0.0f;  // ハモリ用の検出だけで補正を有効にしない
            }
            else
            {
                atCorrection = pitchCorrection.processSkilled (midiNote, blockSec, key, scId, speed, amount, keep, vibConf);
            }
            atCorr = atCorrection;
            atCurrentCorrection.store (atCorr);

            // v1.9.0: 音程が合っているときはボコーダを通さず素の声のまま出す。
            // v5.1.1: 旧版(0.05半音〜0.02半音のヒステリシス＋15ms遷移)では、微修正中に
            //         atWetMix が中間値になって「補正前の原音」と「数セントずれた補正音」が混ざり、
            //         フランジャー/コーラス状の『うなり・二重声』が発生していた。
            //         0.002半音(0.2セント)以上の実補正がある間は 1.5ms で即座に 100% Wet へ振り切り、
            //         二重声のうなりを完全に根絶する（完全ゼロ時のインパルス自己診断は 0.0f のまま通過）。
            if (hard || (atOn && ! selfTestRunning.load (std::memory_order_relaxed) && hz > 0.0f))
            {
                // 本番のピッチ補正稼働中は原音(0%)へ中途半端に戻さず 100% シフター経路へ一貫固定し、元の声との二重混ざり・切替揺らぎを完全排除
                atWetMix = 1.0f;
            }
            else
            {
                const float mag = std::abs (atCorr);
                const float want = (mag > 0.002f) ? 1.0f : (mag < 0.0008f ? 0.0f : atWetMix);
                const float tauMix = (want > atWetMix) ? 0.0015f : 0.025f;
                const float aMix = 1.0f - std::exp (-blockSec / tauMix);
                atWetMix += (want - atWetMix) * aMix;
            }
        }
        else
        {
            atCorrection = 0.0f; atWetMix = 0.0f; pitchWasTracking = false; pitchCorrection.reset();
            atDetectedHz.store (0.0f); atCurrentCorrection.store (0.0f);
            if (meterOrn.load() != 0.0f) { meterOrn.store (0.0f); meterOrnKind.store (0); }

            // v5.5.0 & v5.7.0 Smart Sleep: 無音時は待機YIN負荷を完全0%にしつつ、
            // 有音時はチューナー表示中・うた自動測定中・AIピッチ同期デノイズ中・完パケ艶補正中に軽量F0追跡を供給する
            const int lease = vocalTunerLeaseSamples.load (std::memory_order_relaxed);
            if (lease > 0)
                vocalTunerLeaseSamples.store (juce::jmax (0, lease - numSamples), std::memory_order_relaxed);

            const bool needAuxPitch = (lease > 0)
                || (autoSetupCountdown.load (std::memory_order_relaxed) > 0)
                || (! dawEcoNow && ! selfTestRunning.load (std::memory_order_relaxed)
                    && ((eraNow >= 590 && (intonationStabOn.load (std::memory_order_relaxed)
                                        || micSafuMode.load (std::memory_order_relaxed) > 0
                                        || autoSafuSentinelForceTest.load (std::memory_order_relaxed)))
                        || (eraNow >= 530 && pitchSweetSpotOn.load (std::memory_order_relaxed))
                        || (eraNow >= 540 && (tailVibratoOn.load (std::memory_order_relaxed)
                                           || mixVoiceBridgeOn.load (std::memory_order_relaxed)))
                        || (eraNow >= 570 && (jpopPolishMode.load (std::memory_order_relaxed) > 0
                            || (soujiRun && apvts.getRawParameterValue ("dn_on")->load() > 0.5f
                                && apvts.getRawParameterValue ("denoise")->load() > 1.0f)))));

            // v6.9.0: チューナー非表示かつ自動測定外で、ノイズ除去自身が「声なし(dnVoiceHold==0)」と判定している暗騒音(-43.5dBFS未満)では
            // 補助YIN(tunerPitchDet)を完全スリープさせ、待機部屋ノイズでの無駄なO(N^2)自己相関負荷をゼロにする
            const bool auxIdleRoomNoise = (eraNow >= 690)
                                       && (lease <= 0)
                                       && (autoSetupCountdown.load (std::memory_order_relaxed) <= 0)
                                       && (dnVoiceHold == 0)
                                       && (rawTunerEnergy < 4.5e-5);

            if (needAuxPitch && ! auxIdleRoomNoise && rawTunerInput != nullptr && rawTunerEnergy >= 1.5e-6)
            {
                const float tHz = tunerPitchDet.process (rawTunerInput, numSamples);
                sharedVocalF0Hz.store (tHz, std::memory_order_relaxed);
                sharedVocalF0Conf.store (tHz > 0.0f ? tunerPitchDet.confidence() : 0.0f, std::memory_order_relaxed);
            }
            else
            {
                if (sharedVocalF0Hz.load (std::memory_order_relaxed) != 0.0f
                    || (rawTunerEnergy < 1.0e-9 && tunerPitchDet.lastFreq() > 0.0f))
                    tunerPitchDet.reset();
                sharedVocalF0Hz.store (0.0f, std::memory_order_relaxed);
                sharedVocalF0Conf.store (0.0f, std::memory_order_relaxed);
            }
        }

        if (pitchActive || jnOn)
        {
            const float vcPitRaw = vcOn ? apvts.getRawParameterValue ("vc_pitch")->load() : 0.0f;
            const float pit  = vcPitRaw + atCorr;
            const float frm  = vcOn ? apvts.getRawParameterValue ("vc_form")->load() : 0.0f;
            // 声変え時はユーザーのミックス。ピッチ補正だけのときは「補正が要る間だけ」通す。
            const float vmix = vcOn ? apvts.getRawParameterValue ("vc_mix")->load() * 0.01f : atWetMix;

            if (pitchActive)
            {
                const bool applyVcNat = vcOn
                                     && (std::abs (vcPitRaw) > 0.15f || std::abs (frm) > 0.15f)
                                     && vmix > 0.01f
                                     && ! selfTestRunning.load (std::memory_order_relaxed);
                if (applyVcNat)
                {
                    if (std::abs (vcPitRaw - vcNatLastPitch) > 0.05f
                        || std::abs (frm - vcNatLastForm) > 0.05f
                        || std::abs (currentSampleRate - vcNatLastSr) > 1.0)
                    {
                        vcNatLastPitch = vcPitRaw;
                        vcNatLastForm  = frm;
                        vcNatLastSr    = currentSampleRate;
                        const float hpHz = juce::jlimit (65.0f, 115.0f,
                            72.0f + juce::jmax (0.0f, -vcPitRaw * 3.0f - frm * 1.8f));
                        const float bodyDb = juce::jlimit (-2.4f, 2.6f,
                            vcPitRaw * 0.20f + frm * 0.16f);
                        const float deHarshDb = juce::jlimit (-3.2f, 1.6f,
                            -juce::jmax (0.0f, vcPitRaw * 0.25f + frm * 0.20f)
                            + juce::jmax (0.0f, -vcPitRaw * 0.12f));
                        const auto cHp   = ACoefs::makeHighPass (currentSampleRate, hpHz, 0.707f);
                        const auto cBody = ACoefs::makePeakFilter (currentSampleRate, 215.0f, 0.85f,
                                               juce::Decibels::decibelsToGain (bodyDb * vmix));
                        const auto cDeH  = ACoefs::makePeakFilter (currentSampleRate, 6200.0f, 1.35f,
                                               juce::Decibels::decibelsToGain (deHarshDb * vmix));
                        for (int ch = 0; ch < 2; ++ch)
                        {
                            *vcNatHp[ch].coefficients      = cHp;
                            *vcNatBody[ch].coefficients    = cBody;
                            *vcNatDeHarsh[ch].coefficients = cDeH;
                        }
                    }
                }

                const int activeCh = juce::jmin (numCh, 2);
                bool mirrorDualMonoShifter = false;
                if (activeCh == 2 && numSamples > 0)
                {
                    const bool sameInput = (std::memcmp (buffer.getReadPointer (0),
                                                         buffer.getReadPointer (1),
                                                         sizeof (float) * (size_t) numSamples) == 0);
                    if (vcDualMonoSync && sameInput)
                    {
                        mirrorDualMonoShifter = true;
                    }
                    else if (vcDualMonoSync && ! sameInput)
                    {
                        vcSh[1].copyRuntimeStateFrom (vcSh[0]);
                        tdSh[1].copyRuntimeStateFrom (tdSh[0]);
                        tdBodyLp[1]    = tdBodyLp[0];
                        vcDualMonoSync = false;
                    }
                }

                for (int ch = 0; ch < activeCh; ++ch)
                {
                    const int nn = juce::jmin (numSamples, (int) vcDry[ch].size());
                    juce::FloatVectorOperations::copy (vcDry[ch].data(), buffer.getReadPointer (ch), nn);
                }

                for (int ch = 0; ch < activeCh; ++ch)
                {
                    float* p = buffer.getWritePointer (ch);
                    const int nn = juce::jmin (numSamples, (int) vcDry[ch].size());
                    if (ch == 1 && mirrorDualMonoShifter)
                    {
                        // ch=0 のシフタ出力が既に buffer(1) へゼロ確保転写済み（2ch目の重複STFT負荷を完全省略）
                    }
                    else if (useTd)
                    {
                        // v5.1.4 ピッチ補正専用: 検出した周期でつなぐ時間領域エンジン(4サンプル=0.08ms、FFT窓の待ち時間なし)
                        tdSh[ch].setPitchHz (atDetectedHz.load (std::memory_order_relaxed));
                        tdSh[ch].setParams (atCorr, vmix);
                        tdSh[ch].processBlock (p, numSamples);

                        // v5.1.4 ピッチ補正連動・声芯フォルマント傾き補正(ゼロ遅延):
                        // フラットした高音を上へ引き上げた際(atCorr > 0)に時間領域シフトで声道共鳴が細く薄くなるのを防ぐため、
                        // シフト量に比例して 240Hz 帯の声芯(チェスト感)をわずかに補い、常に太く余裕のある歌声に保つ。
                        // atCorr == 0 のときは tiltGain == 0 で完全に恒等(ビット単位で素通し)。
                        const float tiltGain = (! selfTestRunning.load (std::memory_order_relaxed))
                                             ? juce::jlimit (-0.08f, 0.14f, atCorr * 0.09f * vmix) : 0.0f;
                        const float lpAlpha  = (float) (1.0 - std::exp (-2.0 * 3.14159265358979323846 * 240.0 / currentSampleRate));
                        float lpState = tdBodyLp[ch];
                        for (int i = 0; i < numSamples; ++i)
                        {
                            const float s = p[i];
                            if (std::isfinite (s))
                            {
                                lpState += lpAlpha * (s - lpState);
                                p[i] = s + tiltGain * lpState;
                            }
                        }
                        tdBodyLp[ch] = lpState;
                    }
                    else
                    {
                        vcSh[ch].setParams (pit, frm, vmix);
                        vcSh[ch].processBlock (p, numSamples);
                    }
                    if (ch == 0 && mirrorDualMonoShifter && activeCh == 2)
                        juce::FloatVectorOperations::copy (buffer.getWritePointer (1), p, numSamples);
                    if (applyVcNat)
                    {
                        const float warmDrive = 0.032f * vmix;
                        for (int i = 0; i < numSamples; ++i)
                        {
                            float x = vcNatHp[ch].processSample (p[i]);
                            x = vcNatBody[ch].processSample (x);
                            x = vcNatDeHarsh[ch].processSample (x);
                            // 声帯の非対称振動に近い微細な偶数次倍音でボイチェン特有の人工的な薄さを補う
                            x += warmDrive * (x * std::abs (x) - 0.30f * x * x * x);
                            p[i] = x;
                        }
                    }
                    if (! gzBlockFinite (p, numSamples))
                    {
                        juce::FloatVectorOperations::copy (p, vcDry[ch].data(), nn);
                        vcSh[ch].reset();
                        tdSh[ch].reset();
                        vcNatHp[ch].reset();
                        vcNatBody[ch].reset();
                        vcNatDeHarsh[ch].reset();
                        vcDualMonoSync = false;
                    }
                }
            }

            if (jnOn)
            {
                // mono feed (post voice-changer) for the 4 generated "members"
                const int n = juce::jmin (numSamples, (int) vcMono.size());
                const float* L = buffer.getReadPointer (0);
                const float* R = numCh > 1 ? buffer.getReadPointer (1) : L;
                for (int i = 0; i < n; ++i) vcMono[(size_t) i] = 0.5f * (L[i] + R[i]);

                const float jmix = apvts.getRawParameterValue ("jn_mix")->load() * 0.01f;
                const int   harm = juce::jlimit (0, 17, (int) apvts.getRawParameterValue ("jn_harm")->load());
                // 透明女性コーラス基準（☆彩☆ / ヲタみん参照）：過度なデチューンうなりとケロケロ・ケロ声フォルマント変質を排した自然な声質保持設計
                static const float dCents[4] = { +5.0f, -5.0f, +6.5f, -6.5f };
                static const float dForm [4] = { +0.35f, -0.35f, +0.45f, -0.35f };
                static const float pan   [4] = { -0.58f, +0.58f, -0.36f, +0.36f };
                // v1.9.8: ハモリを「半音固定」から「音階の度数」へ。
                // v5.1.1: 9種→18種へ倍増（0..8のインデックス互換は完全維持）。
                //   9=オク下, 10=オク上, 11=オクW(上下同時), 12=3度W(上3+下3),
                //   13=4度上(モダン), 14=5度下(重厚), 15=3声コーラス(下3+上3+上5),
                //   16=4声ゴスペル(下6+下3+上3+上5), 17=ペダル・ドローン(主音+5度保持)
                static const int hDeg[18][4] = {
                    {  0,  0,  0,  0 },   // 0  ユニゾン
                    {  0,  0, +2, +2 },   // 1  3度上
                    {  0,  0, -2, -2 },   // 2  3度下
                    {  0,  0, +5, +5 },   // 3  6度上(3度のオクターブ違い・柔らかい)
                    {  0,  0, -5, -5 },   // 4  6度下
                    {  0,  0, +4, +4 },   // 5  5度上(硬く澄んだ響き)
                    {  0,  0, +2, +4 },   // 6  3度＋5度
                    {  0,  0, +2, +2 },   // 7  おまかせ(上昇フレーズは下・下降は上)
                    {  0,  0,  0,  0 },   // 8  反行(メロディと逆に動く対旋律)
                    {  0,  0, -7, -7 },   // 9  オクターブ下(-12st)
                    {  0,  0, +7, +7 },   // 10 オクターブ上(+12st)
                    { -7, -7, +7, +7 },   // 11 オクターブW(上下オクターブ同時重ね)
                    {  0,  0, +2, -2 },   // 12 3度W(3度上＋3度下の同時重ね)
                    {  0,  0, +3, +3 },   // 13 4度上(都会的・モダンな4度ハモ)
                    {  0,  0, -4, -4 },   // 14 5度下(重厚な下5度パワーハモ)
                    {  0, -2, +2, +4 },   // 15 3声コーラス(上3度＋上5度＋下3度)
                    { -5, -2, +2, +4 },   // 16 4声ゴスペル(下6度＋下3度＋上3度＋上5度)
                    {  0,  0,  0,  0 },   // 17 ペダル・ドローン(主音＋5度を持続保持)
                };
                const int   hKey  = (int) apvts.getRawParameterValue ("at_key")->load();
                const int   hScId = (int) apvts.getRawParameterValue ("at_scale")->load();
                const float hzH   = atDetectedHz.load();

                // モードが変わったら、保持していた音程と反行の状態を捨てる
                if (harm != jnLastHarm)
                {
                    jnLastHarm = harm;
                    for (float& hs : jnHeldSemi) hs = 0.0f;
                    jnContra.reset();
                }

                float hSemi[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
                if (hzH > 0.0f && harm > 0)
                {
                    // v2.8.0: ここだけ 440Hz 固定だった。基準ピッチを 442 などに
                    // していると主メロは 442、ハモリは 440 の格子に乗るので、
                    // 常に十数セントずれて「うなり」が出ていた。
                    const float hRefA = juce::jmax (100.0f,
                                            apvts.getRawParameterValue ("refpitch")->load());
                    const float pH = 69.0f + 12.0f * std::log2 (hzH / hRefA);
                    int flip = 1;
                    if (harm == 7)   // 上昇フレーズなら下へ、下降フレーズなら上へ
                    {
                        flip = (pH > jnLastPitch + 0.25f) ? -1
                             : (pH < jnLastPitch - 0.25f ? +1 : jnLastDir);
                        jnLastDir = flip;
                    }
                    // v2.0.0: 平滑係数をブロック長に合わせる(小バッファでも同じ速さ)
                    {
                        const float aJn = 1.0f - std::exp (-(float) numSamples
                                                           / (0.060f * (float) currentSampleRate));
                        jnLastPitch += (pH - jnLastPitch) * aJn;
                    }

                    if (harm == 8)   // 反行: 2声とも同じ対旋律(デチューンで厚み)
                    {
                        const float cn = jnContra.update (pH, hKey, hScId);
                        hSemi[2] = hSemi[3] = cn - pH;
                    }
                    else if (harm == 17) // ペダル・ドローン: 歌い手の音域に近い主音(Root)と完全5度(+7st)を持続保持
                    {
                        const int oct = (int) std::round ((pH - (float) hKey) / 12.0f);
                        const float rootMidi = (float) (hKey + oct * 12);
                        jnPedalMidi = rootMidi;
                        hSemi[0] = hSemi[2] = juce::jlimit (-12.0f, 12.0f, rootMidi - pH);
                        hSemi[1] = hSemi[3] = juce::jlimit (-12.0f, 12.0f, (rootMidi + 7.0f) - pH);
                    }
                    else
                    {
                        // v5.5.0 柱3：🎹 伴奏コード追従スマートハモリ（借用和音 III7 / IVm やラスサビ半音転調の自動和音吸着）
                        float chromaPeak = 0.0f;
                        if (eraNow >= 550 && chordFollowHarmOn.load (std::memory_order_relaxed))
                        {
                            for (int pc = 0; pc < 12; ++pc)
                                chromaPeak = juce::jmax (chromaPeak, bgmChordChroma[pc]);
                        }
                        auto isConsonantInterval = [] (float candMidi, float leadMidi) noexcept -> bool
                        {
                            const int iv = std::abs ((int) std::lround (candMidi - leadMidi)) % 12;
                            return (iv == 3 || iv == 4 || iv == 5 || iv == 7 || iv == 8 || iv == 9);
                        };

                        for (int v = 0; v < 4; ++v)
                        {
                            const int deg = hDeg[harm][v] * flip;
                            if (deg == 0) continue;
                            if (deg == 7)       { hSemi[v] = +12.0f; continue; }
                            else if (deg == -7) { hSemi[v] = -12.0f; continue; }
                            float note = gz::scale::step (pH, hKey, hScId, deg);
                            // トライトーン(6半音)は強い濁り。1度ずらして避ける
                            if (std::abs ((int) std::lround (note - pH)) == 6)
                                note = gz::scale::step (pH, hKey, hScId, deg + (deg > 0 ? 1 : -1));

                            // 伴奏コードが鳴っており、ダイアトニック候補音が現在の伴奏コード構成音から外れている場合（例: C長調でE7のG#やFmのAb）、
                            // 半音上下の隣接音のうち伴奏クロマが強く主旋律とも協和する和音構成音へスマート吸着させる
                            if (chromaPeak > 0.004f)
                            {
                                const int pc0 = (((int) std::lround (note)) % 12 + 12) % 12;
                                const float e0 = bgmChordChroma[pc0];
                                if (e0 < chromaPeak * 0.36f)
                                {
                                    const float candPlus  = note + 1.0f;
                                    const float candMinus = note - 1.0f;
                                    const int pcPlus  = (pc0 + 1) % 12;
                                    const int pcMinus = (pc0 + 11) % 12;
                                    const float minNeed = juce::jmax (chromaPeak * 0.46f, e0 * 1.85f);
                                    const float ePlus  = isConsonantInterval (candPlus,  pH) ? bgmChordChroma[pcPlus]  : 0.0f;
                                    const float eMinus = isConsonantInterval (candMinus, pH) ? bgmChordChroma[pcMinus] : 0.0f;
                                    if (ePlus >= minNeed || eMinus >= minNeed)
                                        note = (ePlus >= eMinus) ? candPlus : candMinus;
                                }
                            }
                            hSemi[v] = note - pH;      // 歌い手の抑揚に寄り添う
                        }
                    }

                    for (int v = 0; v < 4; ++v)
                        jnHeldSemi[v] = hSemi[v];
                }
                else if (harm > 0)
                {
                    // v2.0.0/v5.1.1: 無声区間(子音・ブレス)は直前の4声すべてのハモリ音程を保持
                    for (int v = 0; v < 4; ++v)
                        hSemi[v] = jnHeldSemi[v];
                }

                float* outL = buffer.getWritePointer (0);
                float* outR = numCh > 1 ? buffer.getWritePointer (1) : outL;

                const bool soloOn = apvts.getRawParameterValue ("jn_solo")->load() > 0.5f;
                if (soloOn)
                {
                    juce::FloatVectorOperations::clear (outL, numSamples);
                    if (outR != outL) juce::FloatVectorOperations::clear (outR, numSamples);
                }

                // v5.5.0 Smart Sleep: ミックス0%（かつハモだけOFF）のときは4声すべての処理を完全スキップ（0 CPU）
                if (jmix <= 0.0001f && ! soloOn)
                {
                    if (jnWasActive)
                    {
                        if (multiHarmWasRunning) { multiHarmSh.reset(); multiHarmWasRunning = false; }
                        for (int v = 0; v < 4; ++v)
                        {
                            if (unVocoderActive[v]) { unSh[v].reset(); unVocoderActive[v] = false; }
                            unFormLp[v] = 0.0f;
                        }
                        jnWasActive = false;
                    }
                }
                else
                {
                    jnWasActive = true;
                    // 度数ハモリ選択時(harm > 0 && harm != 8 && harm != 17)は hDeg==0 の主旋律コピー(v=0,1)を混ぜず、純粋なハモリ声部のみを澄んだ定位で重ねる（二重声解消＆CPU削減）
                    const bool skipUnisonPair = (harm > 0 && harm != 8 && harm != 17);
                    const bool monoOpt = outputMonoMode.load (std::memory_order_relaxed)
                                      && ! selfTestRunning.load (std::memory_order_relaxed);
                    const float srSafe = (float) juce::jmax (16000.0, currentSampleRate);
                    const float formAlpha = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 1200.0f / srSafe);
                    static const float kUnLfoHz[4] = { 0.53f, 0.67f, 0.79f, 0.91f };

                    // v5.5.0 MultiVoiceHarmonyShifter: まず4声のうち位相ボコーダが必要なハモリ声部をまとめて設定し、
                    // 前進STFT＋位相微分＋フォルマント包絡＋ピーク所有権マップ解析を【1回だけ共通実行】する。
                    float voiceGain[4] = {};
                    bool  pureUnison[4] = {};
                    bool  anyShiftedVoice = false;
                    for (int v = 0; v < 4; ++v)
                    {
                        const bool isUnisonVoice = (harm > 0 && harm != 17 && hDeg[harm][v] == 0);
                        voiceGain[v]  = (skipUnisonPair && isUnisonVoice) ? 0.0f
                                      : (skipUnisonPair ? 0.64f : 0.45f) * jmix;
                        pureUnison[v] = (std::abs (hSemi[v]) < 0.001f);
                        // v7.0.0 ⚡軽量モード時は2048点STFT位相ボコーダのスパイクを完全休止し、ゼロFFT変調ADTダブラーへ自動切替
                        const bool useVocoder = (! dawEcoNow && voiceGain[v] > 0.0001f && ! pureUnison[v]
                                                 && (int) multiHarmOut[v].size() >= n);
                        multiHarmSh.setVoiceParams (v, useVocoder, dCents[v] / 100.0f + hSemi[v], dForm[v]);
                        unVocoderActive[v] = useVocoder;
                        if (useVocoder)
                            anyShiftedVoice = true;
                    }

                    if (anyShiftedVoice)
                    {
                        multiHarmWasRunning = true;
                        float* outPtrs[4] = {
                            multiHarmOut[0].data(), multiHarmOut[1].data(),
                            multiHarmOut[2].data(), multiHarmOut[3].data()
                        };
                        multiHarmSh.processBlock (vcMono.data(), outPtrs, n);
                    }
                    else if (multiHarmWasRunning)
                    {
                        multiHarmSh.reset();
                        multiHarmWasRunning = false;
                    }

                    for (int v = 0; v < 4; ++v)
                    {
                        const float g = voiceGain[v];
                        if (g <= 0.0001f)
                            continue;

                        const float panV = monoOpt ? 0.0f : pan[v];
                        const float gL = g * 0.5f * (1.0f - panV);
                        const float gR = g * 0.5f * (1.0f + panV);
                        float* dl = unDelay[(size_t) v].data();
                        int w = unDelayW[v];

                        // v5.5.0 Smart Sleep: 度数シフトの無い純ユニゾン声部（harm==0 の全4声、3度ハモ等の厚み用2声）は
                        // 重い 2048点 FFT 位相ボコーダを回さず、ゼロFFTの分数遅延モジュレーションADT＋1次フォルマント傾きで
                        // アタックの鮮度と厚みを保ったまま CPU 負荷を最大 60% 以上削減する。
                        if (pureUnison[v] || dawEcoNow)
                        {
                            const float baseD = (float) ((harm > 0) ? juce::jmax (8, (unDelaySmp[v] * 45) / 100)
                                                                    : juce::jmax (16, unDelaySmp[v]));
                            const float modDepth = juce::jmin (baseD - 2.0f, srSafe * 0.00012f * std::abs (dCents[v]));
                            const float lfoInc   = kUnLfoHz[v] / srSafe;
                            const float tiltAmt  = juce::jlimit (-0.28f, 0.32f, dForm[v] * 0.09f);
                            float phase = unLfoPhase[v];
                            float lp    = unFormLp[v];

                            for (int i = 0; i < n; ++i)
                            {
                                const float x = vcMono[(size_t) i];
                                lp += formAlpha * (x - lp);
                                dl[w] = x + tiltAmt * (x - lp);

                                const float dFrac = baseD + modDepth * std::sin (juce::MathConstants<float>::twoPi * phase);
                                const int   dInt  = (int) dFrac;
                                const float frac  = dFrac - (float) dInt;
                                int rp0 = w - dInt;     if (rp0 < 0) rp0 += 4096;
                                int rp1 = rp0 - 1;      if (rp1 < 0) rp1 += 4096;
                                const float s = dl[rp0] + frac * (dl[rp1] - dl[rp0]);

                                outL[i] += s * gL;
                                outR[i] += s * gR;

                                phase += lfoInc;
                                if (phase >= 1.0f) phase -= 1.0f;
                                if (++w >= 4096) w = 0;
                            }
                            unLfoPhase[v] = phase;
                            unFormLp[v]   = std::isfinite (lp) ? lp : 0.0f;
                            unDelayW[v]   = w;
                        }
                        else if (unVocoderActive[v])
                        {
                            float* shifted = multiHarmOut[v].data();
                            // v2.6.0 安全弁: 壊れたブロックはその声だけ1ブロック休ませて初期化し次から復帰する。
                            if (! gzBlockFinite (shifted, n))
                            {
                                std::fill (shifted, shifted + n, 0.0f);
                                multiHarmSh.resetVoice (v);
                            }

                            const int d = (harm > 0) ? juce::jmax (1, (unDelaySmp[v] * 45) / 100) : unDelaySmp[v];
                            for (int i = 0; i < n; ++i)
                            {
                                dl[w] = shifted[i];
                                int rp = w - d; if (rp < 0) rp += 4096;
                                const float s = dl[rp];
                                outL[i] += s * gL;
                                outR[i] += s * gR;
                                if (++w >= 4096) w = 0;
                            }
                            unDelayW[v] = w;
                        }
                    }
                }
            }
            else if (jnWasActive)
            {
                if (multiHarmWasRunning) { multiHarmSh.reset(); multiHarmWasRunning = false; }
                for (int v = 0; v < 4; ++v)
                {
                    if (unVocoderActive[v]) { unSh[v].reset(); unVocoderActive[v] = false; }
                    unFormLp[v] = 0.0f;
                }
                jnWasActive = false;
            }
        }
        else if (jnWasActive)
        {
            if (multiHarmWasRunning) { multiHarmSh.reset(); multiHarmWasRunning = false; }
            for (int v = 0; v < 4; ++v)
            {
                if (unVocoderActive[v]) { unSh[v].reset(); unVocoderActive[v] = false; }
                unFormLp[v] = 0.0f;
            }
            jnWasActive = false;
        }
    }

    mods.probeOnlyEnd (gz::ModuleChain::Henshin, buffer);
    // ===== モジュール2「へんしん」ここまで =====

    // ===== モジュール1「おそうじ」後半（ポップ・リップ）=====
    // コードの並び上、へんしんを挟んで2か所に分かれている。フラグは同じなので、
    // ひとつのスイッチで前半・後半とも切れる（渡し具合もブロック単位でそろう）。
    if (soujiRun) mods.save (gz::ModuleChain::Souji, buffer);

    // ---- v2.3.0 ポップ(破裂音) / リップ(口の粘着音) 除去 ----
    // ローカットの手前で処理する。検出側は加工前の低域を見たほうが確実なため。
    if (soujiRun)
    {
        const float popAmt = (eraNow >= 230)
                           ? apvts.getRawParameterValue ("pop_amt")->load() * 0.01f : 0.0f;
        const bool  declickSw = (eraNow >= 510) && lipDeclickOn.load (std::memory_order_relaxed);
        const float lipAmt = (eraNow >= 230)
                           ? juce::jmax (declickSw ? 0.65f : 0.0f,
                                         apvts.getRawParameterValue ("lip_amt")->load() * 0.01f) : 0.0f;

        if (popAmt > 0.001f || lipAmt > 0.001f || declickSw)
        {
            auto* L = buffer.getWritePointer (0);
            auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
            float popPk = 0.0f, lipPk = 0.0f;

            for (int n = 0; n < numSamples; ++n)
            {
                // v5.1.0 💧 2階差分トランジェント・ディクリッカー（口のペチャ音・舌打ちの瞬間パルス補間）
                if (declickSw)
                {
                    for (int ch = 0; ch < juce::jmin (numCh, 2); ++ch)
                    {
                        float* p = (ch == 0) ? L : R;
                        if (p == nullptr) break;
                        const float x0 = p[n];
                        const float d1 = std::abs (x0 - lipPrev1[ch]);
                        const float d2 = std::abs (x0 - 2.0f * lipPrev1[ch] + lipPrev2[ch]);
                        lipSlewEnv += 0.004f * (d1 - lipSlewEnv);
                        const float thr = juce::jmax (0.0025f, lipSlewEnv * 6.5f);
                        if (d2 > thr)
                        {
                            const float pred = 1.5f * lipPrev1[ch] - 0.5f * lipPrev2[ch];
                            const float atten = juce::jlimit (0.0f, 0.85f, (d2 - thr) / (thr * 3.0f + 1.0e-5f));
                            p[n] = x0 + atten * (pred - x0);
                            lipPk = juce::jmax (lipPk, atten);
                        }
                        lipPrev2[ch] = lipPrev1[ch];
                        lipPrev1[ch] = p[n];
                    }
                }

                const float x = (R != nullptr) ? 0.5f * (L[n] + R[n]) : L[n];

                // ===== ポップ(破裂音) =====
                // 「ぱ・ば行」は 120Hz 以下に短い爆発的なエネルギーが出る。
                // 低い歌声の基音と区別するため、(1)速い包絡が遅い包絡を大きく
                // 上回る＝突発的 (2)低域が中域より強い、の両方を条件にする。
                float gPop = 0.0f;
                if (popAmt > 0.001f)
                {
                    const float lf  = std::abs (popDet.processSample (x));
                    const float mid = std::abs (popMidDet.processSample (x));  // 170Hz以上(歌なら必ず出る)
                    popLfFast += (lf  > popLfFast ? popLfFastA : popLfFastR) * (lf  - popLfFast);
                    popLfSlow += (lf  > popLfSlow ? popLfSlowA : popLfSlowR) * (lf  - popLfSlow);
                    popMid    += (mid > popMid    ? popMidA    : popMidR)    * (mid - popMid);

                    if (popLfFast > 2.0e-4f)     // 無音では動かさない
                    {
                        const float burst = popLfFast / (popLfSlow * 2.0f + 1.0e-6f) - 1.0f;
                        const float domin = popLfFast / (popMid    * 1.6f + 1.0e-6f) - 1.0f;
                        gPop = juce::jlimit (0.0f, 1.0f, burst) * juce::jlimit (0.0f, 1.0f, domin);
                    }
                    gPop *= popAmt;
                }
                popG += (gPop > popG ? popGA : popGR) * (gPop - popG);
                popPk = juce::jmax (popPk, popG);

                // ===== リップ(口の粘着音) =====
                // 歌っていない静かな所で、3〜4kHz に一瞬だけ立つ鋭い音を狙う。
                // 歌の最中(bodyが大きい)は絶対に動かさないので子音は削れない。
                float gLip = 0.0f;
                if (lipAmt > 0.001f)
                {
                    const float hf = std::abs (lipDet.processSample (x));
                    const float bd = std::abs (lipBodyDet.processSample (x));   // 800Hz以下=歌っているか
                    lipFast += (hf > lipFast ? lipFastA : lipFastR) * (hf - lipFast);
                    lipSlow += (hf > lipSlow ? lipSlowA : lipSlowR) * (hf - lipSlow);
                    lipBody += (bd > lipBody ? lipBodyA : lipBodyR) * (bd - lipBody);

                    if (lipFast > 1.0e-4f && lipBody < 0.02f)      // 歌っていない区間のみ
                    {
                        const float spike = lipFast / (lipSlow * 4.0f + 1.0e-6f) - 1.0f;
                        gLip = juce::jlimit (0.0f, 1.0f, spike);
                    }
                    gLip *= lipAmt;
                }
                lipG += (gLip > lipG ? lipGA : lipGR) * (gLip - lipG);
                lipPk = juce::jmax (lipPk, lipG);

                // ===== 適用: 平行フィルタへ寄せる(係数の作り直しなし) =====
                for (int ch = 0; ch < juce::jmin (numCh, 2); ++ch)
                {
                    float* p = (ch == 0) ? L : R;
                    if (p == nullptr) break;
                    float v = p[n];
                    if (popG > 0.0005f)
                    {
                        float h = popHp[ch][1].processSample (popHp[ch][0].processSample (v));
                        v += popG * (h - v);
                    }
                    else { popHp[ch][0].processSample (v); popHp[ch][1].processSample (v); }

                    if (lipG > 0.0005f)
                    {
                        float l = lipLp[ch][1].processSample (lipLp[ch][0].processSample (v));
                        v += lipG * (l - v);
                    }
                    else { lipLp[ch][0].processSample (v); lipLp[ch][1].processSample (v); }

                    p[n] = v;
                }
            }
            meterPop.store (popPk);
            meterLip.store (lipPk);
        }
        else if (meterPop.load() > 0.0f || meterLip.load() > 0.0f)
        {
            popG = lipG = 0.0f;
            meterPop.store (0.0f); meterLip.store (0.0f);
            for (int ch = 0; ch < 2; ++ch)
                for (int st = 0; st < 2; ++st) { popHp[ch][st].reset(); lipLp[ch][st].reset(); }
        }

        // ---- v5.2.0 柱B-1：🏠 ゼロ遅延・部屋鳴り（反響・風呂場感）除去（Zero-Lag Room De-Reverb） ----
        // コンプやマキシマイザーが部屋の反響（特に 200Hz〜1.1kHz の箱鳴り反射と語尾の残響テール）を
        // 持ち上げてしまう前に、直接音(速い包絡)と室内反射音(遅い包絡)の比率から残響成分だけをゼロ遅延で吸収する。
        const bool derevSw = (eraNow >= 520) && roomDereverbOn.load (std::memory_order_relaxed)
                          && ! selfTestRunning.load (std::memory_order_relaxed);
        if (derevSw)
        {
            const double safeSr = juce::jmax (16000.0, currentSampleRate);
            const float maxF    = (float) (safeSr * 0.44);
            const float fAtk    = 1.0f - std::exp (-1.0f / (0.0018f * (float) safeSr)); // 1.8 ms (直接音アタック)
            const float fRel    = 1.0f - std::exp (-1.0f / (0.0260f * (float) safeSr)); // 26 ms
            const float sAtk    = 1.0f - std::exp (-1.0f / (0.0420f * (float) safeSr)); // 42 ms (部屋鳴りビルドアップ)
            const float sRel    = 1.0f - std::exp (-1.0f / (0.2100f * (float) safeSr)); // 210 ms (室内残響テール)
            const float gAtk    = 1.0f - std::exp (-1.0f / (0.0040f * (float) safeSr));
            const float gRel    = 1.0f - std::exp (-1.0f / (0.0450f * (float) safeSr));

            auto* L = buffer.getWritePointer (0);
            auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
            float maxDerevDb = 0.0f;

            for (int n = 0; n < numSamples; ++n)
            {
                const float m  = (R != nullptr) ? 0.5f * (L[n] + R[n]) : L[n];
                const float am = std::abs (m);
                const float bx = std::abs (derevBoxDet.processSample (m));

                derevFastEnv += (am > derevFastEnv ? fAtk : fRel) * (am - derevFastEnv);
                derevSlowEnv += (am > derevSlowEnv ? sAtk : sRel) * (am - derevSlowEnv);
                derevBoxFast += (bx > derevBoxFast ? fAtk : fRel) * (bx - derevBoxFast);
                derevBoxSlow += (bx > derevBoxSlow ? sAtk : sRel) * (bx - derevBoxSlow);

                // 1) 460Hz 箱鳴り・初期反射モードの動的吸収（最大 -6.5 dB）
                float wantBoxCutDb = 0.0f;
                if (derevBoxSlow > 1.5e-4f)
                {
                    const float boxTail = juce::jlimit (0.0f, 1.0f, (derevBoxSlow * 1.15f - derevBoxFast) / (derevBoxSlow + 1.0e-6f));
                    const float boxRatio = juce::jlimit (0.0f, 1.0f, derevBoxSlow / (derevFastEnv * 0.65f + 1.0e-5f));
                    wantBoxCutDb = 6.5f * juce::jlimit (0.0f, 1.0f, 0.55f * boxTail + 0.45f * boxRatio);
                }
                derevBoxCutDb += (wantBoxCutDb > derevBoxCutDb ? gAtk : gRel) * (wantBoxCutDb - derevBoxCutDb);

                if ((n & 31) == 0 && std::abs (derevBoxCutDb - derevBoxAppliedDb) > 0.08f)
                {
                    derevBoxAppliedDb = derevBoxCutDb;
                    const auto cBox = ACoefs::makePeakFilter (safeSr, juce::jmin (460.0f, maxF), 0.85f,
                                          juce::Decibels::decibelsToGain (-derevBoxAppliedDb));
                    *derevBoxPeakL.coefficients = cBox;
                    *derevBoxPeakR.coefficients = cBox;
                }

                // 2) 音節の隙間・語尾の広帯域残響テール抑制（最大 -6.0 dB、声のアタックは 100% 無傷で通す）
                float wantTailDb = 0.0f;
                if (derevSlowEnv > 1.2e-4f && derevFastEnv < derevSlowEnv * 0.88f)
                {
                    const float tailFrac = juce::jlimit (0.0f, 1.0f, (derevSlowEnv * 0.88f - derevFastEnv) / (derevSlowEnv * 0.70f + 1.0e-6f));
                    wantTailDb = 6.0f * tailFrac;
                }
                const float wantTailG = juce::Decibels::decibelsToGain (-wantTailDb);
                derevTailGain += (wantTailG < derevTailGain ? gRel : gAtk) * (wantTailG - derevTailGain);

                L[n] = derevBoxPeakL.processSample (L[n]) * derevTailGain;
                if (R != nullptr)
                    R[n] = derevBoxPeakR.processSample (R[n]) * derevTailGain;

                const float totDb = derevBoxCutDb + wantTailDb;
                if (totDb > maxDerevDb) maxDerevDb = totDb;
            }
            const float prevM = meterRoomDereverbDb.load (std::memory_order_relaxed);
            meterRoomDereverbDb.store (maxDerevDb > prevM ? maxDerevDb : prevM * 0.90f, std::memory_order_relaxed);
        }
        else if (meterRoomDereverbDb.load (std::memory_order_relaxed) > 0.0f || derevBoxAppliedDb > 0.0f)
        {
            derevFastEnv = derevSlowEnv = derevBoxFast = derevBoxSlow = derevBoxCutDb = 0.0f;
            derevBoxAppliedDb = -99.0f;
            derevTailGain = 1.0f;
            derevBoxDet.reset(); derevBoxPeakL.reset(); derevBoxPeakR.reset();
            meterRoomDereverbDb.store (0.0f, std::memory_order_relaxed);
        }

        // ---- v5.2.0 柱B-2 (前半)：🌬️ 息継ぎ（ブレス）自動整え（Smart Breath Leveler） ----
        // コンプの前に「無声の吸気音（ハッ・スッという息継ぎ）」を低域基音エネルギー欠如＋高域摩擦比から検知し、
        // ゲートのように不自然にブツ切りせず、自然な音量（最大 -6.5 dB）へ滑らかに整える。
        const bool breathSw = (eraNow >= 520) && breathControlOn.load (std::memory_order_relaxed)
                           && ! selfTestRunning.load (std::memory_order_relaxed);
        if (breathSw)
        {
            const double safeSr = juce::jmax (16000.0, currentSampleRate);
            const float envA    = 1.0f - std::exp (-1.0f / (0.0040f * (float) safeSr));
            const float envR    = 1.0f - std::exp (-1.0f / (0.0350f * (float) safeSr));
            const float gainA   = 1.0f - std::exp (-1.0f / (0.0080f * (float) safeSr));
            const float gainR   = 1.0f - std::exp (-1.0f / (0.0400f * (float) safeSr));
            const float invSr   = 1.0f / (float) safeSr;

            auto* L = buffer.getWritePointer (0);
            auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
            float maxBrCutDb = 0.0f;

            for (int n = 0; n < numSamples; ++n)
            {
                const float m  = (R != nullptr) ? 0.5f * (L[n] + R[n]) : L[n];
                const float lo = std::abs (breathLoDet.processSample (m));
                const float hi = std::abs (breathHiDet.processSample (m));

                breathLoEnv += (lo > breathLoEnv ? envA : envR) * (lo - breathLoEnv);
                breathHiEnv += (hi > breathHiEnv ? envA : envR) * (hi - breathHiEnv);

                // 有声母音は 420Hz 以下(breathLoEnv)に強い基音を持つ。
                // 息継ぎ（ブレス）は基音が極めて弱く、1.8kHz 以上(breathHiEnv)が優勢で中程度のレベルが 15ms 以上続く。
                const bool isBreathLike = (breathHiEnv > 2.5e-4f && breathHiEnv < 0.18f)
                                       && (breathHiEnv > breathLoEnv * 1.45f);
                if (isBreathLike)
                    breathHoldSec = juce::jmin (0.25f, breathHoldSec + invSr);
                else
                    breathHoldSec = juce::jmax (0.0f,  breathHoldSec - invSr * 3.0f);

                float wantCutDb = 0.0f;
                if (breathHoldSec > 0.012f)
                {
                    const float ratio = juce::jlimit (0.0f, 1.0f, (breathHiEnv / (breathLoEnv + 1.0e-5f) - 1.45f) / 2.5f);
                    const float holdW = juce::jlimit (0.0f, 1.0f, (breathHoldSec - 0.012f) / 0.025f);
                    wantCutDb = 6.5f * ratio * holdW;
                }
                const float wantG = juce::Decibels::decibelsToGain (-wantCutDb);
                breathGain += (wantG < breathGain ? gainA : gainR) * (wantG - breathGain);

                L[n] *= breathGain;
                if (R != nullptr) R[n] *= breathGain;

                const float appliedDb = -juce::Decibels::gainToDecibels (breathGain, -24.0f);
                if (appliedDb > maxBrCutDb) maxBrCutDb = appliedDb;
            }
            const float prevB = meterBreathControlDb.load (std::memory_order_relaxed);
            meterBreathControlDb.store (maxBrCutDb > prevB ? maxBrCutDb : prevB * 0.90f, std::memory_order_relaxed);
        }
        else if (breathGain < 0.999f || meterBreathControlDb.load (std::memory_order_relaxed) > 0.0f)
        {
            breathLoEnv = breathHiEnv = breathHoldSec = 0.0f;
            breathGain = 1.0f;
            breathLoDet.reset(); breathHiDet.reset();
            if (! breathSw) meterBreathControlDb.store (0.0f, std::memory_order_relaxed);
        }
    }

    if (soujiRun) mods.restore (gz::ModuleChain::Souji, buffer);
    // ===== モジュール1「おそうじ」ここまで =====

    // ===== モジュール3「ととのえ」（ローカット・こもり・キンキン・なめらか）=====
    // v3.0-c 順番の分岐: 既定は**圧縮の前**（いままでどおり）。
    //  「ととのえを圧縮の後へ」を選ぶと、ここは飛ばして音量そろえの後で呼ぶ。
    const bool totonoeRun = ! mods.isOff (gz::ModuleChain::Totonoe);   // v3.0-b OFFなら飛ばす
    const bool eqLate     = apvts.getRawParameterValue ("ord_eq")->load() > 0.5f;
    if (totonoeRun && ! eqLate)
    {
        mods.save (gz::ModuleChain::Totonoe, buffer);
        applyTotonoe (buffer);
        mods.restore (gz::ModuleChain::Totonoe, buffer);
    }
    // ===== モジュール3「ととのえ」ここまで（既定の場所）=====

    // ===== モジュール5「サ行おさえ」（分岐: 圧縮の前）=====
    //  「サ行おさえを圧縮の前へ」を選んだときだけ、ここで先に削る。
    //  圧縮がサ行に反応して音が波打つのを防ぎたい人向け。
    const bool sagyoRun   = ! mods.isOff (gz::ModuleChain::Sagyo);
    const bool deessEarly = apvts.getRawParameterValue ("ord_deess")->load() > 0.5f;
    if (sagyoRun && deessEarly)
    {
        mods.save (gz::ModuleChain::Sagyo, buffer);
        applyDeEsser (buffer);
        mods.restore (gz::ModuleChain::Sagyo, buffer);
    }


    // ===== モジュール4「音量そろえ」前半（圧縮1・2・SmartEQ）=====
    // v3.0-b OFF なら飛ばす。GRメーターも一緒に止めるので、切ったのに
    //  メーターだけ動いている、という嘘の表示にならない。
    const bool soroeRun = ! mods.isOff (gz::ModuleChain::Soroe);
    if (soroeRun) mods.save (gz::ModuleChain::Soroe, buffer);

    // ---- 2-stage compression with GR metering ----
    if (soroeRun)
    {
    float prePk = 0.0f;
    for (int ch = 0; ch < numCh; ++ch)
    {
        auto* q = buffer.getReadPointer (ch);
        for (int n = 0; n < numSamples; ++n) prePk = juce::jmax (prePk, std::abs (q[n]));
    }
    prePk = juce::jmax (prePk, 1e-7f);

    if (apvts.getRawParameterValue ("comp1")->load() > 0.5f) comp1.process (ctx);
    if (apvts.getRawParameterValue ("comp2")->load() > 0.5f) comp2.process (ctx);

    {
        float postPk = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
        {
            auto* q = buffer.getReadPointer (ch);
            for (int n = 0; n < numSamples; ++n) postPk = juce::jmax (postPk, std::abs (q[n]));
        }
        const float grDb = 20.0f * std::log10 (juce::jmax (postPk, 1e-7f) / prePk);
        const float cur  = meterGR.load();
        meterGR.store (grDb < cur ? grDb : cur * 0.90f + grDb * 0.10f);
    }

    // ---- Smart Dynamic EQ (after compression, per best practice) ----
    processSmartEQ (buffer);
    }   // ← soroeRun（圧縮＋SmartEQ）

    if (soroeRun) mods.restore (gz::ModuleChain::Soroe, buffer);
    // ===== モジュール4 前半ここまで（音量キープはサ行おさえの後にある）=====

    // ===== モジュール5「サ行おさえ」（既定の場所: 圧縮の後）=====
    if (sagyoRun && ! deessEarly)
    {
        mods.save (gz::ModuleChain::Sagyo, buffer);
        applyDeEsser (buffer);
        mods.restore (gz::ModuleChain::Sagyo, buffer);
    }
    else if (! sagyoRun && (dsCurrentReduction > 0.0f || meterDS.load (std::memory_order_relaxed) > 0.0f))
    {
        dsCurrentReduction = 0.0f;
        meterDS.store (0.0f, std::memory_order_relaxed);
    }
    // ===== モジュール5「サ行おさえ」ここまで =====


    // ===== モジュール4「音量そろえ」後半（音量キープ）=====
    if (soroeRun) mods.save (gz::ModuleChain::Soroe, buffer);

    // ---- v2.4.0 音量キープ(自動ゲインライド / Vocal Rider 相当) ----
    // ならし圧縮(コンプ=速い波)とは別系統。300msのラウドネスを見て、目標
    // (-18dBFS RMS)へ±9dBの範囲でゆっくりフェーダーを動かす。無音や息つぎ
    // (-45dBFS未満)ではゲインを凍結するので、ノイズ床を持ち上げない。
    // ただの掛け算なのでゼロ遅延のまま。コンプとディエッサーの後に置く。
    if (soroeRun)
    {
        const int exprRider = (eraNow >= 550 && ! selfTestRunning.load (std::memory_order_relaxed))
                                  ? vocalExprMode.load (std::memory_order_relaxed) : 0;
        const float rawAmt = (eraNow >= 240)
                           ? apvts.getRawParameterValue ("ride_amt")->load() * 0.01f : 0.0f;
        const float amt = (exprRider == 2 && soroeRun) ? juce::jmax (rawAmt, 0.55f)
                        : (exprRider == 1 && eraNow >= 690) ? (rawAmt * 0.56f) : rawAmt;
        if (amt > 0.001f)
        {
            auto* L = buffer.getWritePointer (0);
            auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
            const float maxDb = 9.0f;
            const float effCg = (exprRider == 1) ? juce::jmax (crushCg, 0.92f)
                              : (exprRider == 2) ? (crushCg * 0.25f) : crushCg;
            // v3.0「つぶさない」＋ v5.5.0 歌モード声量開放:
            //  うたモードではサビの大声を引き下げすぎないよう下方向の上限を絞り、小さい声を救う上方向(+9dB)はそのまま活かす。
            const int curSrcMode = (eraNow >= 210) ? (int) apvts.getRawParameterValue ("src_mode")->load() : 0;
            const float singDownScale = (curSrcMode == 0 && exprRider != 2) ? 0.52f : 1.0f;
            const float downMax = maxDb * singDownScale * (1.0f - 0.82f * effCg);
            // v6.9.0 起動初回発声プライミング: prepareToPlay 直後に rideEnv2=0 / rideGDb=0 から700msかけて動く際、
            // 起動第1声目と数秒後の定常声で音量差(最大1.7〜3.1dB)が出る初期ドリフト、および騒音部屋での誤ライドを根絶する
            const bool v690RideLock = (eraNow >= 690 && ! selfTestRunning.load (std::memory_order_relaxed));
            constexpr float kV690RideVoiceMinSq = 4.5e-5f; // ~ -43.5 dBFS ブロック実効値（空調ノイズや息継ぎ無音では完全凍結、小声歌唱-35dBFSは確実に追従）
            bool blkHasRealVoice = true;
            bool skipNormalIntegrateThisBlock = false;
            if (v690RideLock)
            {
                double sqAcc = 0.0;
                for (int n = 0; n < numSamples; ++n)
                {
                    const float x = (R != nullptr) ? 0.5f * (L[n] + R[n]) : L[n];
                    sqAcc += (double) x * (double) x;
                }
                const float blkMeanSq = (float) (sqAcc / (double) juce::jmax (1, numSamples));
                blkHasRealVoice = (blkMeanSq > kV690RideVoiceMinSq);
                if (! ridePrimed && blkHasRealVoice)
                {
                    const int skipSamples = (int) (0.032 * juce::jmax (8000.0, currentSampleRate));
                    const int doneSamples = (int) (0.068 * juce::jmax (8000.0, currentSampleRate));
                    if (ridePrimeSamples >= skipSamples)
                    {
                        ridePrimeSqSum   += sqAcc;
                        ridePrimeSqCount += numSamples;
                        rideEnv2 = (float) (ridePrimeSqSum / (double) juce::jmax (1, ridePrimeSqCount));
                    }
                    else
                    {
                        rideEnv2 = juce::jmax (blkMeanSq, 1.5e-3f);
                    }
                    const float initRmsDb = 10.0f * std::log10 (rideEnv2 + 1.0e-12f);
                    rideGDb = juce::jlimit (-downMax, maxDb, -18.0f - initRmsDb) * amt;
                    const float g = gzFastDbToGain (rideGDb);
                    buffer.applyGainRamp (0, 0, numSamples, rideLastLinGain, g);
                    if (R) buffer.applyGainRamp (1, 0, numSamples, rideLastLinGain, g);
                    rideLastLinGain = g;
                    ridePrimeSamples += numSamples;
                    if (ridePrimeSamples >= doneSamples && ridePrimeSqCount > 0)
                        ridePrimed = true;
                    skipNormalIntegrateThisBlock = true;
                }
            }
            if (! v690RideLock || (blkHasRealVoice && ! skipNormalIntegrateThisBlock))
            {
                for (int n = 0; n < numSamples; ++n)
                {
                    const float x = (R != nullptr) ? 0.5f * (L[n] + R[n]) : L[n];
                    // 有声ブロック内はゼロ交差サンプルも含めて全サンプル無偏積分することで定常値とのドリフトを 0.00 dB に保つ
                    rideEnv2 += rideRmsA * (x * x - rideEnv2);
                    const float rmsDb = 10.0f * std::log10 (rideEnv2 + 1.0e-12f);
                    if (rmsDb > -45.0f)
                    {
                        const float want = juce::jlimit (-downMax, maxDb, -18.0f - rmsDb) * amt;
                        rideGDb += rideSlewA * (want - rideGDb);
                    }
                    const float g = juce::Decibels::decibelsToGain (rideGDb);
                    L[n] *= g;
                    if (R) R[n] *= g;
                    rideLastLinGain = g;
                }
            }
            else if (std::abs (rideGDb) > 1.0e-4f || std::abs (rideLastLinGain - 1.0f) > 1.0e-5f)
            {
                const float g = juce::Decibels::decibelsToGain (rideGDb);
                buffer.applyGainRamp (0, 0, numSamples, rideLastLinGain, g);
                if (R) buffer.applyGainRamp (1, 0, numSamples, rideLastLinGain, g);
                rideLastLinGain = g;
            }
            meterRide.store (rideGDb);
        }
        else if (meterRide.load() != 0.0f || std::abs (rideLastLinGain - 1.0f) > 1.0e-5f)
        {
            if (std::abs (rideLastLinGain - 1.0f) > 1.0e-5f)
            {
                for (int ch = 0; ch < numCh; ++ch)
                    buffer.applyGainRamp (ch, 0, numSamples, rideLastLinGain, 1.0f);
            }
            rideLastLinGain = 1.0f;
            meterRide.store (0.0f);
            rideGDb = 0.0f;
        }
    }

    if (soroeRun) mods.restore (gz::ModuleChain::Soroe, buffer);
    // ===== モジュール4「音量そろえ」ここまで =====

    // ===== モジュール3「ととのえ」（分岐: 圧縮の後）=====
    //  「削った帯で圧縮を動かしたくない」人向け。既定では通らない。
    if (totonoeRun && eqLate)
    {
        mods.save (gz::ModuleChain::Totonoe, buffer);
        applyTotonoe (buffer);
        mods.restore (gz::ModuleChain::Totonoe, buffer);
    }


    // ===== モジュール6「音色づくり」前半（ことば・ヌケ感・キラキラ・息・艶）=====
    // v3.0-b OFF なら飛ばす（区間は「仕上げ音量」をまたいで2か所に分かれる）
    const bool neiroRun = ! mods.isOff (gz::ModuleChain::Neiro);
    if (neiroRun) mods.save (gz::ModuleChain::Neiro, buffer);

    // v6.0.0 Carbon Spectral & Dynamic Budget Arbitrator:
    // 音色づくり内の多段エンハンサ・上向き圧縮が同時重複して高域過多や息の持ち上げ過ぎを起こさないよう、
    // ブロック先頭で統合エネルギー予算を計算し、単独稼働時は1.0倍（無介入）・多重重複時のみ滑らかに上限配分する。
    gz::CarbonSpectralBudgetArbitrator::BudgetScalars cBudget {};
    if (neiroRun && eraNow >= 600 && carbonEngineOn.load (std::memory_order_relaxed)
        && ! selfTestRunning.load (std::memory_order_relaxed))
    {
        const float presReq  = apvts.getRawParameterValue ("presence")->load();
        const float ringPct  = apvts.getRawParameterValue ("ring")->load();
        const float afPct    = apvts.getRawParameterValue ("argon_focus")->load();
        const bool  sweetOn  = pitchSweetSpotOn.load (std::memory_order_relaxed);
        const int   polMode  = (! dawEcoNow && ! liveTalkMode.load (std::memory_order_relaxed))
                             ? jpopPolishMode.load (std::memory_order_relaxed) : 0;
        const float airReq   = apvts.getRawParameterValue ("air")->load();
        const float asPct    = apvts.getRawParameterValue ("argon_silk")->load();
        const bool  upOn     = upwardAirOn.load (std::memory_order_relaxed);
        const float susPct   = apvts.getRawParameterValue ("sustain")->load();
        const float ridePct  = apvts.getRawParameterValue ("ride_amt")->load();
        const int   prMode   = masteringPrismMode.load (std::memory_order_relaxed);
        cBudget = carbonBudget.computeBlockBudget (
            presReq, ringPct, afPct, sweetOn, polMode,
            airReq, asPct, upOn, susPct, ridePct, prMode);
    }

    // ---- v2.6.0 ことば(子音エンハンサー) ----
    // コンプ・ディエッサーの「あと」に置く。コンプは母音を持ち上げて子音を
    // 相対的に埋めてしまうので、埋まった状態を見てから起こしたほうが正確。
    // ディエッサーより後なので、サ行を持ち上げ直してしまう心配もない。
    if (neiroRun)
    {
        // v2.10.0 ことばは「子音」を探す処理。アコギには子音が無いので切る。
        const float consAmt = (srcVoiceOnly && eraNow >= 260)
                            ? apvts.getRawParameterValue ("cons_amt")->load() * 0.01f : 0.0f;
        consEnh.setAmount (consAmt);
        if (consAmt > 0.001f)
        {
            consEnh.process (buffer.getWritePointer (0),
                             numCh > 1 ? buffer.getWritePointer (1) : nullptr,
                             numSamples);
            meterCons.store (consEnh.lastBoostDb());
        }
        else if (meterCons.load() != 0.0f)
            meterCons.store (0.0f);
    }

    // ---- additive EQ ----
    if (neiroRun)
    {
        presence.process (ctx);
        air.process (ctx);

    }

    // ---- v2.0.0 息(Breath): 小声のときだけ息の帯域を持ち上げる ----
    // バラードの「ささやき」を近くに感じさせる定番処理。大声では何もしないので
    // 歯擦音がきつくならない(ディエッサーの逆向きの動き)。
    if (neiroRun)
    {
        // v2.10.0 息はささやき声のための処理。アコギ/しゃべりでは使わない。
        const float brAmt = (srcBreathOk && eraNow >= 200)
                          ? apvts.getRawParameterValue ("br_amt")->load() * 0.01f : 0.0f;
        if (brAmt > 0.001f)
        {
            const float* q = buffer.getReadPointer (0);
            float pk = 0.0f;
            for (int n = 0; n < numSamples; ++n) pk = juce::jmax (pk, std::abs (q[n]));
            brEnv += (pk > brEnv ? brEnvAtk : brEnvRel) * (pk - brEnv);
            const float envDb = 20.0f * std::log10 (juce::jmax (brEnv, 1.0e-6f));

            // -20dB以下から効き始め、-42dBで最大。上限 +8dB * amt。
            // v6.9.0: 無声の部屋暗騒音(-45dBFS以下)やノイズ除去抑圧中(dnSilenceQuiet01 > 0)に4.5kHzシェルフが残留サー音を持ち上げ直さないよう保護
            float want = 0.0f;
            if (envDb < -20.0f)
            {
                const float brFloorGate = (eraNow >= 690 && ! selfTestRunning.load (std::memory_order_relaxed))
                                              ? juce::jlimit (0.0f, 1.0f, (envDb + 35.0f) / 8.0f)
                                              : 1.0f;
                const float brOnsetHfGate = (eraNow >= 820 && ! selfTestRunning.load (std::memory_order_relaxed))
                                                ? (0.15f + 0.85f * dnOnsetHfSnr01) : 1.0f;
                want = juce::jlimit (0.0f, 8.0f, (-20.0f - envDb) * 0.36f) * brAmt * brFloorGate * (1.0f - dnSilenceQuiet01) * brOnsetHfGate;
            }
            brGainDb += 0.12f * (want - brGainDb);   // ~ブロック単位のスムージング

            if (std::abs (brGainDb - brApplied) > 0.25f)
            {
                brApplied = brGainDb;
                const auto c = ACoefs::makeHighShelf (currentSampleRate, 4500.0f, 0.71f,
                                   juce::Decibels::decibelsToGain (brApplied));   // v2.8.0: 確保なし
                *brShelfL.coefficients = c; *brShelfR.coefficients = c;
            }
            auto* L = buffer.getWritePointer (0);
            auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
            for (int i = 0; i < numSamples; ++i)
            {
                L[i] = brShelfL.processSample (L[i]);
                if (R) R[i] = brShelfR.processSample (R[i]);
            }
        }
        else if (brApplied != -99.0f)
        {
            brApplied = -99.0f; brGainDb = 0.0f;
            brShelfL.reset(); brShelfR.reset();
        }
    }

    // ---- v1.9.5 艶 (Ring): 母音のときだけ 3kHz を持ち上げる ----
    if (neiroRun)
    {
        // v2.10.0 艶は「母音のとき」を見て掛ける処理。アコギでは意味が無い。
        const float ringAmt = (srcVoiceOnly && eraNow >= 200)
                            ? apvts.getRawParameterValue ("ring")->load() * 0.01f : 0.0f;   // 0..1
        if (ringAmt > 0.001f)
        {
            const float sr    = (float) currentSampleRate;
            const float aAtk  = 1.0f - std::exp (-1.0f / (0.004f * sr));   // 4 ms
            const float aRel  = 1.0f - std::exp (-1.0f / (0.060f * sr));   // 60 ms
            auto* L = buffer.getWritePointer (0);
            auto* R = (numCh > 1) ? buffer.getWritePointer (1) : nullptr;

            for (int i = 0; i < numSamples; ++i)
            {
                const float m = R ? 0.5f * (L[i] + R[i]) : L[i];
                const float rb = std::abs (ringDet.processSample (m));
                const float sb = std::abs (sibDet .processSample (m));
                ringEnv += (rb - ringEnv) * (rb > ringEnv ? aAtk : aRel);
                sibEnv  += (sb - sibEnv ) * (sb > sibEnv  ? aAtk : aRel);
            }

            // 3kHz帯が高域帯より優勢なら母音、そうでなければサ行とみなす
            const float dom  = ringEnv / (ringEnv + sibEnv + 1.0e-9f);
            const float open = juce::jlimit (0.0f, 1.0f, (dom - 0.45f) / 0.25f);
            // 無音や暗騒音では持ち上げない
            const float lvl  = juce::jlimit (0.0f, 1.0f, (ringEnv - 0.0004f) / 0.004f);
            const float want = 6.0f * ringAmt * open * lvl;        // 最大 +6 dB

            // 引くのは速く、足すのはゆっくり（サ行で刺さらないように）
            const float g = (want < ringGainDb) ? 0.35f : 0.06f;
            ringGainDb += (want - ringGainDb) * g;

            if (std::abs (ringGainDb - ringApplied) > 0.15f)
            {
                ringApplied = ringGainDb;
                const auto c = ACoefs::makePeakFilter (currentSampleRate, 3000.0f, 1.4f,
                                   juce::Decibels::decibelsToGain (ringApplied));   // v2.8.0: 確保なし
                *ringL.coefficients = c; *ringR.coefficients = c;
            }
            for (int i = 0; i < numSamples; ++i)
            {
                L[i] = ringL.processSample (L[i]);
                if (R) R[i] = ringR.processSample (R[i]);
            }
        }
        else if (ringGainDb != 0.0f) { ringGainDb = 0.0f; ringApplied = -99.0f; ringL.reset(); ringR.reset(); }
    }

    // ---- v5.3.0 新案①：🪶 ささやき浮上・上向きコンプレッサー ＆ 💎 倍音ドルビーAエアー (Upward Lifter & Dolby-A Air) ----
    // 大きな声のピークは一切上から潰さず、消え入りそうなウィスパー・小さい歌い出し・語尾(-50dBFS〜-18dBFS)だけを
    // 下から最大 +5.2dB 滑らかに持ち上げ、さらに発声時のみ 5.2kHz 以上の超高域へドルビーA方式の動的倍音エアーを付与する。
    if (neiroRun)
    {
        const bool upSw = (eraNow >= 530) && upwardAirOn.load (std::memory_order_relaxed)
                       && ! selfTestRunning.load (std::memory_order_relaxed);
        if (upSw)
        {
            const double safeSr = juce::jmax (16000.0, currentSampleRate);
            const float envAtk  = 1.0f - std::exp (-1.0f / (0.0060f * (float) safeSr)); // 6 ms
            const float envRel  = 1.0f - std::exp (-1.0f / (0.0550f * (float) safeSr)); // 55 ms
            const float liftSlew = 1.0f - std::exp (-1.0f / (0.0120f * (float) safeSr));
            const float lpAlpha = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 5200.0f / (float) safeSr);

            auto* L = buffer.getWritePointer (0);
            auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
            float maxUpDb = 0.0f;

            for (int n = 0; n < numSamples; ++n)
            {
                const float xL = L[n];
                const float xR = (R != nullptr) ? R[n] : xL;
                const float pk = juce::jmax (std::abs (xL), std::abs (xR));
                upwardEnv += (pk > upwardEnv ? envAtk : envRel) * (pk - upwardEnv);
                const float envDb = gzFastGainToDb (upwardEnv, -80.0f);

                // 1) 上向きコンプレッサー：背景ヒス床(-40dBFS以下)は一切持ち上げず（「サフサフ」根絶）、-38dBFS〜-14dBFSの小声母音だけを自然に支える
                const bool v820HissGuard = (eraNow >= 820 && ! selfTestRunning.load (std::memory_order_relaxed))
                                        && soujiRun && (apvts.getRawParameterValue ("dn_on")->load() > 0.5f)
                                        && (apvts.getRawParameterValue ("denoise")->load() > 5.0f);
                const float quietGuard = (1.0f - dnSilenceQuiet01) * (v820HissGuard ? (0.22f + 0.78f * dnOnsetHfSnr01) : 1.0f);
                const float liftMinDb  = v820HissGuard ? -33.0f : -40.0f;
                float wantLiftDb = 0.0f;
                if (envDb > liftMinDb && envDb < -14.0f)
                {
                    const float floorGate = juce::jlimit (0.0f, 1.0f, (envDb - liftMinDb) / 8.0f);
                    const float quietSpan = juce::jlimit (0.0f, 1.0f, (-14.0f - envDb) / 24.0f);
                    wantLiftDb = 3.2f * floorGate * quietSpan * cBudget.upwardScale * quietGuard;
                }
                upwardLiftDb += liftSlew * (wantLiftDb - upwardLiftDb);
                const float liftGain = gzFastDbToGain (upwardLiftDb);

                // 2) ドルビーA方式・動的倍音エアー：明確に声が出ている区間だけ 5.2kHz 以上のシルキー倍音を付加（低SNR発声時はヒス励起を完全遮断）
                upAirLpL += lpAlpha * (xL - upAirLpL);
                upAirLpR += lpAlpha * (xR - upAirLpR);
                const float hfL = xL - upAirLpL;
                const float hfR = xR - upAirLpR;
                const float airGate  = juce::jlimit (0.0f, 1.0f, (envDb + (v820HissGuard ? 31.0f : 38.0f)) / 16.0f);
                const float hfSnrSq  = v820HissGuard ? (dnOnsetHfSnr01 * dnOnsetHfSnr01) : 1.0f;
                const float airDrive = 0.42f * airGate * cBudget.airScale * quietGuard * hfSnrSq;
                const float excL = (hfL / (1.0f + 2.4f * std::abs (hfL)) + 0.12f * hfL * std::abs (hfL)) * airDrive;
                const float excR = (hfR / (1.0f + 2.4f * std::abs (hfR)) + 0.12f * hfR * std::abs (hfR)) * airDrive;

                L[n] = xL * liftGain + excL;
                if (R != nullptr)
                    R[n] = xR * liftGain + excR;

                const float totDb = upwardLiftDb + 1.8f * airGate;
                if (totDb > maxUpDb) maxUpDb = totDb;
            }
            const float prevM = meterUpwardAirDb.load (std::memory_order_relaxed);
            meterUpwardAirDb.store (maxUpDb > prevM ? maxUpDb : prevM * 0.90f, std::memory_order_relaxed);
        }
        else if (upwardLiftDb > 0.001f || meterUpwardAirDb.load (std::memory_order_relaxed) > 0.0f)
        {
            upwardEnv = upwardLiftDb = upAirLpL = upAirLpR = 0.0f;
            meterUpwardAirDb.store (0.0f, std::memory_order_relaxed);
        }
    }

    // ---- v5.3.0 新案②：🎯 音程追従・オートスイートスポット (Pitch-Tracked Dynamic Body & Formant) ----
    // 検出したピッチ(Hz)をリアルタイム追跡し、ハイトーンや裏声(>260Hz)では声の土台(基音〜第2倍音)を自動で太らせつつ
    // 3.3kHzの喉締まり帯域を和らげ、低音Aメロ(<215Hz)では胸ボワつき(210Hz)を自動でスッキリ引き締める。
    if (neiroRun)
    {
        const bool ptSw = (eraNow >= 530) && pitchSweetSpotOn.load (std::memory_order_relaxed)
                       && ! dawEcoNow && ! selfTestRunning.load (std::memory_order_relaxed);
        if (ptSw)
        {
            const double safeSr = juce::jmax (16000.0, currentSampleRate);
            const float maxF    = (float) (safeSr * 0.44);
            const float atHzNow = atDetectedHz.load (std::memory_order_relaxed);
            const float detHz   = (atHzNow > 0.0f) ? atHzNow : sharedVocalF0Hz.load (std::memory_order_relaxed);
            const float bAlpha  = 1.0f - std::exp (-(float) numSamples / (0.018f * (float) safeSr));

            const bool pitchVoicedOk = (detHz >= 65.0f && detHz <= 1100.0f)
                                    && (eraNow < 690 || (beltFastDb > -42.0f
                                                         && sharedVocalF0Conf.load (std::memory_order_relaxed) >= 0.48f));
            if (pitchVoicedOk)
                pitchSweetTrackHz += bAlpha * (detHz - pitchSweetTrackHz);

            const float activeVoiced = pitchVoicedOk ? 1.0f
                                     : juce::jlimit (0.0f, 1.0f, (beltFastDb + 45.0f) / 15.0f);
            float wantBodyDb  = 0.0f;
            float wantPinchDb = 0.0f;
            float targetBodyHz = juce::jlimit (185.0f, 460.0f, pitchSweetTrackHz * 1.12f);

            if (pitchSweetTrackHz > 250.0f)
            {
                // 高音・ハイトーン域：声の土台を最大 +3.6 dB 太らせ、3.3kHz の喉締まり感を最大 -3.2 dB 緩和
                const float hiNorm = juce::jlimit (0.0f, 1.0f, (pitchSweetTrackHz - 250.0f) / 320.0f);
                wantBodyDb  =  3.6f * hiNorm * activeVoiced;
                wantPinchDb = -3.2f * hiNorm * activeVoiced;
            }
            else if (pitchSweetTrackHz < 215.0f)
            {
                // 低音チェスト域：210Hz のボワつきを最大 -2.8 dB 引き締め、3.2kHz の子音輪郭を最大 +1.8 dB 補助
                const float loNorm = juce::jlimit (0.0f, 1.0f, (215.0f - pitchSweetTrackHz) / 110.0f);
                targetBodyHz = 210.0f;
                wantBodyDb   = -2.8f * loNorm * activeVoiced;
                wantPinchDb  =  1.8f * loNorm * activeVoiced;
            }

            pitchSweetBodyDb  += bAlpha * (wantBodyDb  - pitchSweetBodyDb);
            pitchSweetPinchDb += bAlpha * (wantPinchDb - pitchSweetPinchDb);
            if (std::abs (wantBodyDb) < 1.0e-4f && std::abs (pitchSweetBodyDb) < 0.02f)
                pitchSweetBodyDb = 0.0f;
            if (std::abs (wantPinchDb) < 1.0e-4f && std::abs (pitchSweetPinchDb) < 0.02f)
                pitchSweetPinchDb = 0.0f;

            if (std::abs (pitchSweetBodyDb - pitchSweetAppliedBodyDb) > 0.06f
                || (pitchSweetBodyDb == 0.0f && pitchSweetAppliedBodyDb != 0.0f)
                || std::abs (targetBodyHz - pitchSweetAppliedHz) > 6.0f)
            {
                pitchSweetAppliedBodyDb = pitchSweetBodyDb;
                pitchSweetAppliedHz     = targetBodyHz;
                const auto cB = ACoefs::makePeakFilter (safeSr, juce::jmin (targetBodyHz, maxF), 0.85f,
                                    juce::Decibels::decibelsToGain (pitchSweetAppliedBodyDb));
                *pitchSweetBodyL.coefficients = cB;
                *pitchSweetBodyR.coefficients = cB;
            }
            if (std::abs (pitchSweetPinchDb - pitchSweetAppliedPinchDb) > 0.06f
                || (pitchSweetPinchDb == 0.0f && pitchSweetAppliedPinchDb != 0.0f))
            {
                pitchSweetAppliedPinchDb = pitchSweetPinchDb;
                const auto cP = ACoefs::makePeakFilter (safeSr, juce::jmin (3300.0f, maxF), 1.25f,
                                    juce::Decibels::decibelsToGain (pitchSweetAppliedPinchDb));
                *pitchSweetPinchL.coefficients = cP;
                *pitchSweetPinchR.coefficients = cP;
            }

            // v5.8.0 プチノイズ根絶: スイッチON中はゲイン0dB付近でもIIR遅延状態(z1,z2)を凍結させず常に連続駆動する
            {
                auto* L = buffer.getWritePointer (0);
                auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
                for (int n = 0; n < numSamples; ++n)
                {
                    L[n] = pitchSweetPinchL.processSample (pitchSweetBodyL.processSample (L[n]));
                    if (R != nullptr)
                        R[n] = pitchSweetPinchR.processSample (pitchSweetBodyR.processSample (R[n]));
                }
            }
            meterPitchSweetSpotDb.store (pitchSweetBodyDb, std::memory_order_relaxed);
        }
        else if (pitchSweetAppliedBodyDb != -99.0f || std::abs (meterPitchSweetSpotDb.load (std::memory_order_relaxed)) > 0.0f)
        {
            pitchSweetBodyDb = pitchSweetPinchDb = 0.0f;
            pitchSweetAppliedHz = -999.0f;
            pitchSweetAppliedBodyDb = pitchSweetAppliedPinchDb = -99.0f;
            pitchSweetBodyL.reset(); pitchSweetBodyR.reset();
            pitchSweetPinchL.reset(); pitchSweetPinchR.reset();
            meterPitchSweetSpotDb.store (0.0f, std::memory_order_relaxed);
        }
    }

    // ---- v5.4.0 柱①〜④ ＆ v5.9.0 柱⑤：歌が本当に上手く聴こえるゼロ遅延・歌唱力音作り5大エンジン ----
    if (neiroRun)
    {
        const double safeSr     = juce::jmax (16000.0, currentSampleRate);
        const float  maxF       = (float) (safeSr * 0.44);
        const bool   noTest     = ! selfTestRunning.load (std::memory_order_relaxed);
        const int    srcModeNow = (int) std::lround (apvts.getRawParameterValue ("src_mode")->load());

        // 0) v5.9.0 柱⑤：🎯 ゼロ遅延ドップラー微細ピッチ揺らぎダンパー (Vocal Intonation Stabilizer)
        //    オートチューンOFF時（報告遅延0サンプル）でも、持続母音の 1.2〜3.6Hz の無意識なピッチ揺らぎだけを
        //    滑らかに制振し、意図的な 5〜8Hz の歌唱ビブラートやしゃくり・子音は 100% 自然に保護する。
        const bool intStabSw = (eraNow >= 590)
                            && intonationStabOn.load (std::memory_order_relaxed)
                            && noTest && ! dawEcoNow
                            && (srcModeNow == 0)
                            && ! liveTalkMode.load (std::memory_order_relaxed)
                            && (apvts.getRawParameterValue ("at_on")->load() < 0.5f)
                            && (apvts.getRawParameterValue ("vc_on")->load() < 0.5f)
                            && (apvts.getRawParameterValue ("mix")->load() >= 98.0f);
        if (intStabSw)
        {
            const float f0Hz   = sharedVocalF0Hz.load (std::memory_order_relaxed);
            const float f0Conf = sharedVocalF0Conf.load (std::memory_order_relaxed);
            auto* L = buffer.getWritePointer (0);
            auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
            intonationStabilizer.processBlock (L, R, numSamples, f0Hz, f0Conf, 0.0f);
            meterIntonationStabCents.store (intonationStabilizer.getLastCorrectionCents(), std::memory_order_relaxed);
        }
        else if (meterIntonationStabCents.load (std::memory_order_relaxed) > 0.0f
                 || intonationStabilizer.getLastCorrectionCents() > 0.0f)
        {
            intonationStabilizer.reset();
            meterIntonationStabCents.store (0.0f, std::memory_order_relaxed);
        }

        // 1) 柱③：⚡ 歌い出し発声アタック＆グルーヴ整形 (Vocal Onset & Groove Articulator)
        //    フレーズや言葉の頭（最初の0〜35ms）をミリ秒単位で検知し、弱く遅れがちな歌い出しには
        //    1.85kHzの芯スナップ＋最大+2.8dBの立ち上がり補助を与え、逆に強すぎて割れる声門破裂アタックは最大-3.4dBクッションする。
        const bool onsetSw = (eraNow >= 540) && onsetGrooveOn.load (std::memory_order_relaxed) && noTest && ! dawEcoNow;
        if (onsetSw)
        {
            const float fastAtk  = 1.0f - std::exp (-1.0f / (0.0025f * (float) safeSr)); // 2.5 ms
            const float fastRel  = 1.0f - std::exp (-1.0f / (0.0280f * (float) safeSr)); // 28 ms
            const float slowAtk  = 1.0f - std::exp (-1.0f / (0.0850f * (float) safeSr)); // 85 ms
            const float slowRel  = 1.0f - std::exp (-1.0f / (0.1800f * (float) safeSr)); // 180 ms
            const float gainSlew = 1.0f - std::exp (-1.0f / (0.0040f * (float) safeSr)); // 4 ms

            auto* L = buffer.getWritePointer (0);
            auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
            float maxAbsOnsetDb = 0.0f;

            for (int n = 0; n < numSamples; ++n)
            {
                const float xL = L[n];
                const float xR = (R != nullptr) ? R[n] : xL;
                const float pk = juce::jmax (std::abs (xL), std::abs (xR));
                if (eraNow >= 690)
                {
                    // 起動直後の第1声でも息継ぎ後の再発声でも常に同じ約35msのアタック補助窓になるよう遅い包絡の下限を揃える
                    if (pk > 0.016f && onsetSlowEnv < pk * 0.25f)
                        onsetSlowEnv = pk * 0.25f;
                    onsetPrimed = true;
                }

                onsetFastEnv += (pk > onsetFastEnv ? fastAtk : fastRel) * (pk - onsetFastEnv);
                onsetSlowEnv += (pk > onsetSlowEnv ? slowAtk : slowRel) * (pk - onsetSlowEnv);

                const float fastDb = gzFastGainToDb (onsetFastEnv, -80.0f);
                const float slowDb = gzFastGainToDb (onsetSlowEnv, -80.0f);
                const float diffDb = fastDb - slowDb;

                float wantDb = 0.0f;
                if (fastDb > -11.0f && diffDb > 10.0f)
                {
                    // 突発的な強声門アタック（ガッとぶつかる頭）を最大 -3.4 dB 丸める
                    wantDb = -juce::jlimit (0.0f, 3.4f, (diffDb - 10.0f) * 0.42f);
                }
                else if (fastDb > -48.0f && fastDb <= -11.0f && diffDb > 1.5f)
                {
                    // 歌い出しの頭（最初の約28〜35ms）を最大 +2.8 dB 前に出してリズムポケットへ噛み合わせる
                    const float onsetShape = juce::jlimit (0.0f, 1.0f, (diffDb - 1.5f) / 6.0f);
                    wantDb = 2.8f * onsetShape;
                }
                onsetGainDb += gainSlew * (wantDb - onsetGainDb);

                if (std::abs (onsetGainDb) > maxAbsOnsetDb)
                    maxAbsOnsetDb = std::abs (onsetGainDb);

                const float g = gzFastDbToGain (onsetGainDb);
                L[n] = xL * g;
                if (R != nullptr) R[n] = xR * g;
            }

            // 歌い出し補助時のみ 1.85kHz の輪郭スナップフィルタを連動（v5.8.0: 0dB付近でも状態連続駆動でプチ音ゼロ）
            const float targetSnapDb = juce::jlimit (0.0f, 2.2f, onsetGainDb * 0.78f);
            onsetSnapDb += 0.35f * (targetSnapDb - onsetSnapDb);
            if (targetSnapDb < 1.0e-4f && onsetSnapDb < 0.02f)
                onsetSnapDb = 0.0f;
            if (std::abs (onsetSnapDb - onsetAppliedSnapDb) > 0.06f
                || (onsetSnapDb == 0.0f && onsetAppliedSnapDb != 0.0f))
            {
                onsetAppliedSnapDb = onsetSnapDb;
                const auto cS = ACoefs::makePeakFilter (safeSr, juce::jmin (1850.0f, maxF), 1.15f,
                                    juce::Decibels::decibelsToGain (onsetAppliedSnapDb));
                *onsetSnapL.coefficients = cS;
                *onsetSnapR.coefficients = cS;
            }
            {
                auto* L2 = buffer.getWritePointer (0);
                auto* R2 = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
                for (int n = 0; n < numSamples; ++n)
                {
                    L2[n] = onsetSnapL.processSample (L2[n]);
                    if (R2 != nullptr) R2[n] = onsetSnapR.processSample (R2[n]);
                }
            }
            const float prevM = meterOnsetGrooveDb.load (std::memory_order_relaxed);
            meterOnsetGrooveDb.store (maxAbsOnsetDb > prevM ? maxAbsOnsetDb : prevM * 0.88f, std::memory_order_relaxed);
        }
        else if (onsetAppliedSnapDb != -99.0f || meterOnsetGrooveDb.load (std::memory_order_relaxed) > 0.0f)
        {
            onsetFastEnv = onsetSlowEnv = onsetGainDb = onsetSnapDb = 0.0f;
            onsetPrimed = false;
            onsetAppliedSnapDb = -99.0f;
            onsetSnapL.reset(); onsetSnapR.reset();
            meterOnsetGrooveDb.store (0.0f, std::memory_order_relaxed);
        }

        // 2) 柱②：🗣️ 母音フォーム自動統一イコライザー (Vowel-Homogenizing Formant Equalizer)
        //    日本語5母音（あ・い・う・え・お）で第1/第2フォルマント(360Hz / 1150Hz / 2150Hz)のエネルギー偏りをリアルタイム計測し、
        //    「あ・え」の1.15kHz/2.15kHzの張り出しを抑えつつ、「い・う」の細りには360Hzの厚みと抜けを補って全母音の声質を揃える。
        const bool vowelSw = (eraNow >= 540) && vowelAlignOn.load (std::memory_order_relaxed) && noTest && ! dawEcoNow;
        if (vowelSw)
        {
            const float envAlpha = 1.0f - std::exp (-1.0f / (0.014f * (float) safeSr));
            const auto* rL = buffer.getReadPointer (0);
            const auto* rR = numCh > 1 ? buffer.getReadPointer (1) : nullptr;
            for (int n = 0; n < numSamples; ++n)
            {
                const float m = (rR != nullptr) ? 0.5f * (rL[n] + rR[n]) : rL[n];
                const float eLo = std::abs (vowelDetLow.processSample (m));
                const float eMi = std::abs (vowelDetMid.processSample (m));
                const float eHi = std::abs (vowelDetHi.processSample  (m));
                vowelEnvLow += envAlpha * (eLo - vowelEnvLow);
                vowelEnvMid += envAlpha * (eMi - vowelEnvMid);
                vowelEnvHi  += envAlpha * (eHi - vowelEnvHi);
            }

            const float totE = vowelEnvLow + vowelEnvMid + vowelEnvHi;
            const float voicedGate = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (totE, -80.0f) + 52.0f) / 14.0f);
            float wantBodyDb  = 0.0f;
            float wantHonkDb  = 0.0f;
            float wantGlareDb = 0.0f;

            if (voicedGate > 0.02f && totE > 1e-5f)
            {
                const float rLo = vowelEnvLow / totE;
                const float rMi = vowelEnvMid / totE;
                const float rHi = vowelEnvHi  / totE;

                // 「あ・お」の1.15kHzメガホン張り出しを抑制（最大 -3.0 dB）
                if (rMi > 0.30f)
                    wantHonkDb = -juce::jlimit (0.0f, 3.0f, (rMi - 0.30f) * 10.5f) * voicedGate;

                // 「え・い」の2.15kHz平たい刺さりを抑制（最大 -2.8 dB）、逆に「う・お」で引っ込む時は +1.8 dB 開放
                if (rHi > 0.25f)
                    wantGlareDb = -juce::jlimit (0.0f, 2.8f, (rHi - 0.25f) * 10.5f) * voicedGate;
                else if (rHi < 0.18f)
                    wantGlareDb =  juce::jlimit (0.0f, 1.8f, (0.18f - rHi) * 11.5f) * voicedGate;

                // 「い・え」で360Hzの胸の土台が抜けて細くなる時に +2.5 dB 補強、「う・お」で籠もる時は -2.0 dB 整理
                if (rLo < 0.35f)
                    wantBodyDb =  juce::jlimit (0.0f, 2.5f, (0.35f - rLo) * 11.5f) * voicedGate;
                else if (rLo > 0.46f)
                    wantBodyDb = -juce::jlimit (0.0f, 2.0f, (rLo - 0.46f) * 8.5f) * voicedGate;
            }

            const float blkSlew = 1.0f - std::exp (-(float) numSamples / (0.016f * (float) safeSr));
            vowelBodyDb  += blkSlew * (wantBodyDb  - vowelBodyDb);
            vowelHonkDb  += blkSlew * (wantHonkDb  - vowelHonkDb);
            vowelGlareDb += blkSlew * (wantGlareDb - vowelGlareDb);
            if (std::abs (wantBodyDb) < 1.0e-4f && std::abs (vowelBodyDb) < 0.02f)   vowelBodyDb  = 0.0f;
            if (std::abs (wantHonkDb) < 1.0e-4f && std::abs (vowelHonkDb) < 0.02f)   vowelHonkDb  = 0.0f;
            if (std::abs (wantGlareDb) < 1.0e-4f && std::abs (vowelGlareDb) < 0.02f) vowelGlareDb = 0.0f;

            if (std::abs (vowelBodyDb - vowelAppliedBodyDb) > 0.06f
                || (vowelBodyDb == 0.0f && vowelAppliedBodyDb != 0.0f))
            {
                vowelAppliedBodyDb = vowelBodyDb;
                const auto c = ACoefs::makePeakFilter (safeSr, juce::jmin (360.0f, maxF), 0.90f,
                                   juce::Decibels::decibelsToGain (vowelAppliedBodyDb));
                *vowelEqBodyL.coefficients = c;
                *vowelEqBodyR.coefficients = c;
            }
            if (std::abs (vowelHonkDb - vowelAppliedHonkDb) > 0.06f
                || (vowelHonkDb == 0.0f && vowelAppliedHonkDb != 0.0f))
            {
                vowelAppliedHonkDb = vowelHonkDb;
                const auto c = ACoefs::makePeakFilter (safeSr, juce::jmin (1150.0f, maxF), 1.30f,
                                   juce::Decibels::decibelsToGain (vowelAppliedHonkDb));
                *vowelEqHonkL.coefficients = c;
                *vowelEqHonkR.coefficients = c;
            }
            if (std::abs (vowelGlareDb - vowelAppliedGlareDb) > 0.06f
                || (vowelGlareDb == 0.0f && vowelAppliedGlareDb != 0.0f))
            {
                vowelAppliedGlareDb = vowelGlareDb;
                const auto c = ACoefs::makePeakFilter (safeSr, juce::jmin (2150.0f, maxF), 1.35f,
                                   juce::Decibels::decibelsToGain (vowelAppliedGlareDb));
                *vowelEqGlareL.coefficients = c;
                *vowelEqGlareR.coefficients = c;
            }

            // v5.8.0: 0dB付近でも3段Biquadを連続駆動し、息継ぎ後の再発声で遅延状態凍結クリックを起こさない
            {
                auto* L = buffer.getWritePointer (0);
                auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
                for (int n = 0; n < numSamples; ++n)
                {
                    L[n] = vowelEqGlareL.processSample (vowelEqHonkL.processSample (vowelEqBodyL.processSample (L[n])));
                    if (R != nullptr)
                        R[n] = vowelEqGlareR.processSample (vowelEqHonkR.processSample (vowelEqBodyR.processSample (R[n])));
                }
            }
            const float actDb = juce::jmax (std::abs (vowelBodyDb), juce::jmax (std::abs (vowelHonkDb), std::abs (vowelGlareDb)));
            meterVowelAlignDb.store (actDb, std::memory_order_relaxed);
        }
        else if (vowelAppliedBodyDb != -99.0f || meterVowelAlignDb.load (std::memory_order_relaxed) > 0.0f)
        {
            vowelEnvLow = vowelEnvMid = vowelEnvHi = 0.0f;
            vowelBodyDb = vowelHonkDb = vowelGlareDb = 0.0f;
            vowelAppliedBodyDb = vowelAppliedHonkDb = vowelAppliedGlareDb = -99.0f;
            vowelDetLow.reset(); vowelDetMid.reset(); vowelDetHi.reset();
            vowelEqBodyL.reset(); vowelEqBodyR.reset();
            vowelEqHonkL.reset(); vowelEqHonkR.reset();
            vowelEqGlareL.reset(); vowelEqGlareR.reset();
            meterVowelAlignDb.store (0.0f, std::memory_order_relaxed);
        }

        // 3) 柱④：🌉 ミックスボイス倍音ブリッジ ＆ 胸鳴りサブアンカー (Mix-Voice Bridge & Sub-Chest Anchor)
        //    換声点・裏声域で急に倍音が抜けてスカスカになる瞬間を検知し、第2・第3倍音(1.35kHz帯)を自動架橋して
        //    地声のように太く繋がるミックスボイスへ変換。さらに中低域にはゼロ遅延フリップフロップ1オクターブ下胸鳴りを添える。
        const bool mixSw = (eraNow >= 540) && mixVoiceBridgeOn.load (std::memory_order_relaxed) && noTest && ! dawEcoNow;
        if (mixSw)
        {
            const float atHzMix  = atDetectedHz.load (std::memory_order_relaxed);
            const float detHz    = (atHzMix > 0.0f) ? atHzMix : sharedVocalF0Hz.load (std::memory_order_relaxed);
            const float envAlpha = 1.0f - std::exp (-1.0f / (0.010f * (float) safeSr));

            const float pitchFactor = (detHz > 200.0f && detHz <= 1100.0f)
                ? juce::jlimit (0.35f, 1.0f, (detHz - 180.0f) / 220.0f) : 0.55f;

            auto* L = buffer.getWritePointer (0);
            auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
            float maxBridgeDb = 0.0f;

            for (int n = 0; n < numSamples; ++n)
            {
                const float xL = L[n];
                const float xR = (R != nullptr) ? R[n] : xL;
                const float m  = 0.5f * (xL + xR);

                const float fE = std::abs (mixFundBp.processSample (m));
                const float hE = std::abs (mixHarmBp.processSample (m));
                mixFundEnv += envAlpha * (fE - mixFundEnv);
                mixHarmEnv += envAlpha * (hE - mixHarmEnv);

                // v8.3.0: 地声での常時0.22ファズ混入を全廃！裏声・換声点(高音域)で中域倍音が薄い時だけ超低歪みな微細補強を添える
                const float totFH = mixFundEnv + mixHarmEnv + 1e-6f;
                const float thinRatio = (detHz >= 320.0f)
                    ? juce::jlimit (0.0f, 1.0f, (mixFundEnv / totFH - 0.16f) * 2.6f)
                    : juce::jlimit (0.0f, 1.0f, (mixFundEnv / totFH - 0.62f) * 2.6f);
                const float vGate     = juce::jlimit (0.0f, 1.0f, (gzFastGainToDb (totFH, -80.0f) + 46.0f) / 14.0f);
                const float wantBr    = (0.28f * thinRatio) * pitchFactor * vGate;
                mixBridgeGain += 0.0065f * (wantBr - mixBridgeGain);

                const float satL = std::tanh (1.20f * xL);
                const float satR = std::tanh (1.20f * xR);
                const float brL  = mixBridgeBpL.processSample (satL) * mixBridgeGain;
                const float brR  = mixBridgeBpR.processSample (satR) * mixBridgeGain;

                L[n] = xL + brL;
                if (R != nullptr) R[n] = xR + brR;

                const float eqDb = (mixBridgeGain * 6.5f);
                if (eqDb > maxBridgeDb) maxBridgeDb = eqDb;
            }
            const float prevM = meterMixVoiceBridgeDb.load (std::memory_order_relaxed);
            meterMixVoiceBridgeDb.store (maxBridgeDb > prevM ? maxBridgeDb : prevM * 0.90f, std::memory_order_relaxed);
        }
        else if (mixBridgeGain > 0.0005f || meterMixVoiceBridgeDb.load (std::memory_order_relaxed) > 0.0f)
        {
            mixFundEnv = mixHarmEnv = mixBridgeGain = 0.0f;
            subChestLp = subChestSmoothL = subChestSmoothR = subChestHpL = subChestHpR = 0.0f;
            subChestSign = subChestFlip = 1;
            mixFundBp.reset(); mixHarmBp.reset();
            mixBridgeBpL.reset(); mixBridgeBpR.reset();
            meterMixVoiceBridgeDb.store (0.0f, std::memory_order_relaxed);
        }

        // 4) 柱①：〰️ 語尾・ロングトーン自然ビブラート生成＆整波 (Natural Tail Vibrato & Throat Shimmer)
        //    歌い出し・歌詞の移動中は一切揺らさず、同一音が 0.24秒以上伸ばされたロングトーン・語尾だけを検知して
        //    5.6Hz の「微細ピッチ揺らぎ(±15cent) ＋ 2.65kHz 喉フォルマント揺らぎ(±1.8dB) ＋ 声門振幅シマー(±0.85dB)」を
        //    滑らかにフェードイン付加し、棒歌いの語尾をプロ歌手の豊かな自然ビブラートへ昇華させる。
        const bool vibSw = (eraNow >= 540) && tailVibratoOn.load (std::memory_order_relaxed)
                        && noTest && ! dawEcoNow && (srcModeNow != 2) && ! liveTalkMode.load (std::memory_order_relaxed)
                        && (apvts.getRawParameterValue ("at_on")->load() < 0.5f)
                        && (apvts.getRawParameterValue ("vc_on")->load() < 0.5f)
                        && (apvts.getRawParameterValue ("mix")->load() >= 98.0f);
        if (vibSw)
        {
            const float atHzVib = atDetectedHz.load (std::memory_order_relaxed);
            const float detHz   = (atHzVib > 0.0f) ? atHzVib : sharedVocalF0Hz.load (std::memory_order_relaxed);
            const float blockDt = (float) numSamples / (float) safeSr;
            const float maxHoldSec = (eraNow >= 690) ? 0.48f : 2.5f;
            const bool  voiced  = (eraNow >= 690)
                                ? (beltFastDb > -44.0f && ((detHz >= 65.0f && detHz <= 1050.0f) || beltFastDb > -36.0f))
                                : ((detHz >= 65.0f && detHz <= 1050.0f) || (beltFastDb > -40.0f));

            if (voiced)
            {
                if (detHz >= 65.0f && detHz <= 1050.0f)
                {
                    const float semiDiff = std::abs (12.0f * std::log2 (detHz / juce::jmax (50.0f, tailVibLastHz)));
                    if (semiDiff < 0.65f)
                    {
                        tailVibLastHz += 0.25f * (detHz - tailVibLastHz);
                        tailVibHoldSec = juce::jmin (maxHoldSec, tailVibHoldSec + blockDt);
                    }
                    else
                    {
                        tailVibLastHz  = detHz;
                        tailVibHoldSec = blockDt;
                    }
                }
                else
                {
                    tailVibHoldSec = juce::jmin (maxHoldSec, tailVibHoldSec + blockDt * 0.85f);
                }
            }
            else
            {
                tailVibHoldSec = juce::jmax (0.0f, tailVibHoldSec - blockDt * ((eraNow >= 690) ? 6.0f : 4.0f));
                if (eraNow >= 690 && tailVibHoldSec <= 0.0f && tailVibDepthEnv < 0.002f)
                    tailVibPhase = 0.0f;
            }

            // v8.3.0: シュワシュワ（0ms原音＋0.42ms遅延のジェットフランジャー混合）を完全廃止！
            //   1本タップの4点Catmull-Rom単一遅延線のみで処理するためコムフィルタ干渉が物理的に0.000dB。
            //   さらに歌手本来の自然ビブラート検知時は100%譲り、棒歌いが0.24秒以上続いたロングトーン語尾のみ±6.5セントの微細揺らぎを添える（初期OFF）。
            const float natVibGuard = juce::jlimit (0.0f, 1.0f, 1.0f - 1.15f * intonationStabilizer.getVibratoConfidence());
            const float wantDepth = (tailVibHoldSec > 0.18f)
                ? juce::jlimit (0.0f, 1.0f, (tailVibHoldSec - 0.18f) / 0.15f) * natVibGuard : 0.0f;
            const float depthAtk  = 1.0f - std::exp (-1.0f / (0.042f * (float) safeSr));
            const float depthRel  = 1.0f - std::exp (-1.0f / (0.045f * (float) safeSr));
            const float phaseInc  = juce::MathConstants<float>::twoPi * 5.45f / (float) safeSr;

            const float formDb = 0.55f * tailVibDepthEnv * std::sin (tailVibPhase + 0.45f);
            if (std::abs (formDb - tailVibAppliedDb) > 0.06f)
            {
                tailVibAppliedDb = formDb;
                const auto cV = ACoefs::makePeakFilter (safeSr, juce::jmin (2650.0f, maxF), 1.35f,
                                    juce::Decibels::decibelsToGain (tailVibAppliedDb));
                *tailVibFormL.coefficients = cV;
                *tailVibFormR.coefficients = cV;
            }

            auto* L = buffer.getWritePointer (0);
            auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
            const float baseDelaySmp = juce::jlimit (8.0f, 64.0f, std::round (0.00050f * (float) safeSr));
            const float modSpanSmp   = 0.000055f * (float) safeSr; // ±6セント相当の聴き手にバレない微細変調

            auto cr4 = [] (const float* buf, int idx, float fr) noexcept
            {
                const float ym1 = buf[(idx - 1) & 127];
                const float y0  = buf[ idx      & 127];
                const float y1  = buf[(idx + 1) & 127];
                const float y2  = buf[(idx + 2) & 127];
                const float c1  = 0.5f * (y1 - ym1);
                const float c2  = ym1 - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
                const float c3  = 0.5f * (y2 - ym1) + 1.5f * (y0 - y1);
                return ((c3 * fr + c2) * fr + c1) * fr + y0;
            };

            for (int n = 0; n < numSamples; ++n)
            {
                tailVibDepthEnv += (wantDepth > tailVibDepthEnv ? depthAtk : depthRel) * (wantDepth - tailVibDepthEnv);
                tailVibPhase    += phaseInc;
                if (tailVibPhase >= juce::MathConstants<float>::twoPi)
                    tailVibPhase -= juce::MathConstants<float>::twoPi;

                const float xL = L[n];
                const float xR = (R != nullptr) ? R[n] : xL;
                tailVibDelayBufL[tailVibDelayW & 127] = xL;
                tailVibDelayBufR[tailVibDelayW & 127] = xR;

                // 常時1本タップのみ読み出し（ドライ/ウェット混合によるジェットフランジャー干渉を物理的にゼロ化）
                const float lfo = std::sin (tailVibPhase);
                const float dly = (tailVibDepthEnv > 0.0005f)
                                ? juce::jlimit (4.0f, 118.0f, baseDelaySmp + modSpanSmp * tailVibDepthEnv * lfo)
                                : baseDelaySmp;
                const float rp  = (float) tailVibDelayW - dly;
                const int   i0  = (int) std::floor (rp);
                const float fr  = rp - (float) i0;

                const float modL = cr4 (tailVibDelayBufL, i0, fr);
                const float modR = cr4 (tailVibDelayBufR, i0, fr);
                const float ampShimmer = 1.0f + 0.025f * tailVibDepthEnv * std::cos (tailVibPhase);

                L[n] = tailVibFormL.processSample (modL) * ampShimmer;
                if (R != nullptr)
                    R[n] = tailVibFormR.processSample (modR) * ampShimmer;

                tailVibDelayW = (tailVibDelayW + 1) & 127;
            }
            meterTailVibratoDb.store (tailVibDepthEnv * 2.8f, std::memory_order_relaxed);
        }
        else if (tailVibAppliedDb != -99.0f || meterTailVibratoDb.load (std::memory_order_relaxed) > 0.0f)
        {
            tailVibHoldSec = tailVibDepthEnv = tailVibPhase = 0.0f;
            tailVibAppliedDb = -99.0f;
            std::fill (std::begin (tailVibDelayBufL), std::end (tailVibDelayBufL), 0.0f);
            std::fill (std::begin (tailVibDelayBufR), std::end (tailVibDelayBufR), 0.0f);
            tailVibFormL.reset(); tailVibFormR.reset();
            meterTailVibratoDb.store (0.0f, std::memory_order_relaxed);
        }
    }

    if (neiroRun) mods.restore (gz::ModuleChain::Neiro, buffer);
    // ===== モジュール6 前半ここまで（あたたかみ・のび・Argonの後段でクリーンに音量増幅する）=====

    // ---- Warmth + Sustain (のび) + dry/wet ----
    // v2.0.0: ハモだけ出力中は、Mixツマミの「原音を混ぜ戻す」側を無効にする。
    // ここで dry(=入力そのまま) が混ざると、せっかく消した原音が復活してしまう。
    const bool hamoDake = apvts.getRawParameterValue ("jn_solo")->load() > 0.5f
                       && apvts.getRawParameterValue ("jn_on")->load()   > 0.5f;
    const float wet = hamoDake ? 1.0f : apvts.getRawParameterValue ("mix")->load() * 0.01f;
    const float dry = 1.0f - wet;
    // v3.0「つぶさない」＋ v5.5.0「声量・抑揚幅モード」:
    //  あたたかみ(drive)と のび(sustain) は tanh の飽和なので、声を張った時や抑揚10割モード時は飽和量を抑え、
    //  さらに出力音量(makeup/out_vol)をすべての飽和回路の後段へ移動することで音量アップ時の歪みを根絶した。
    const int exprNeiro = (eraNow >= 550 && ! selfTestRunning.load (std::memory_order_relaxed))
                              ? vocalExprMode.load (std::memory_order_relaxed) : 0;
    const float effNeiroCg = (exprNeiro == 1) ? juce::jmax (crushCg, 0.92f)
                           : (exprNeiro == 2) ? (crushCg * 0.25f) : crushCg;
    const float driveAmt = apvts.getRawParameterValue ("drive")->load() * 0.01f
                             * (1.0f - 0.70f * effNeiroCg);
    const float k = 1.0f + driveAmt * 5.0f;
    const float susAmt = apvts.getRawParameterValue ("sustain")->load() * 0.01f
                             * (1.0f - 0.50f * effNeiroCg);

    // v2.8.0 ★Mixで混ぜ戻す原音を、加工側と同じだけ遅らせる。
    // ボイス変換/ピッチ補正/ハモリのどれかがONだと加工側は voiceLatency(約16ms)
    // 後ろにずれる。遅れていない原音をそこへ混ぜると 16ms のコムフィルタになり、
    // 62.5Hz おきに音が消える＝Mixを中間にしたときだけ「スカスカ」になっていた。
    // 原音は常にリングへ書き込み、必要なぶんだけ遅らせて読み出す。
    // (voiceLatency は prepareToPlay でしか変わらないので、ここは読むだけで安全)
    // 分割フィルターを足し戻した音は振幅が平坦でも位相が回っている。
    // 元の波形と混ぜると250/1200/5000Hz付近で打ち消しが起こるため、
    // おそうじ稼働中(soujiRun)は原音側にも同じ全域通過フィルターを通す。
    // v5.7.0 Smart Sleep: おそうじモジュール自体が完全OFFのときはバッファコピーと3基のフィルタをスキップして軽量化する。
    const bool dnMixPhase = soujiRun
        && apvts.getRawParameterValue ("dn_on")->load() > 0.5f
        && apvts.getRawParameterValue ("denoise")->load() * 0.01f * srcDnScale > 0.001f;
    // Mix < 100% (dry > 0) で実際に原音を混ぜ戻すときだけ全域通過位相補償フィルタを駆動し、通常の Mix=100% 時は12基のフィルタ負荷を完全ゼロにする
    if (dnMixPhase && dry > 0.0001f && wet > 0.0f)
    {
        dnDryPhaseBuffer.makeCopyOf (dryBuffer, true);
        juce::dsp::AudioBlock<float> phaseBlock (dnDryPhaseBuffer);
        juce::dsp::ProcessContextReplacing<float> phaseCtx (phaseBlock);
        dnDryPhase1.process (phaseCtx);
        dnDryPhase2.process (phaseCtx);
        dnDryPhase3.process (phaseCtx);
    }
    // 0%は加工を混ぜないので、位相補償もせず原音の波形をそのまま返す。
    const juce::AudioBuffer<float>* dryMixSrc = (dnMixPhase && dry > 0.0001f && wet > 0.0f)
        ? &dnDryPhaseBuffer : &dryBuffer;
    if (voiceLatency > 0 && dryRing.getNumSamples() > 0
        && numSamples <= dryAligned.getNumSamples())
    {
        const int ringLen = dryRing.getNumSamples();
        const int lat     = juce::jmin (voiceLatency, ringLen - 1);
        for (int ch = 0; ch < juce::jmin (2, numCh); ++ch)
        {
            const float* s = dryMixSrc->getReadPointer (juce::jmin (ch, dryMixSrc->getNumChannels() - 1));
            float*       r = dryRing.getWritePointer (ch);
            float*       o = dryAligned.getWritePointer (ch);
            int w = dryRingW;
            for (int n = 0; n < numSamples; ++n)
            {
                r[w] = s[n];
                int rd = w - lat; if (rd < 0) rd += ringLen;
                o[n] = r[rd];
                if (++w >= ringLen) w = 0;
            }
        }
        dryRingW = (dryRingW + numSamples) % ringLen;
        dryMixSrc = &dryAligned;
    }

    // v3.0 ★ここは元は1つのループで「あたたかみ・のび」と「Mix(原音の混ぜ戻し)」を
    //  まとめてやっていた。Mix は**どのモジュールにも属さない全体設定**なので、
    //  音色づくりを切ったときに一緒に消えてはいけない。2つのループに割った。
    //  （numSamples は 512 以下なので、2周しても実測で差は出なかった）
    // ===== モジュール6「音色づくり」後半（あたたかみ・のび）=====
    if (neiroRun) mods.save (gz::ModuleChain::Neiro, buffer);
    for (int n = 0; neiroRun && n < numSamples; ++n)
    {
        float pk = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
        {
            float x = buffer.getSample (ch, n);
            const int chIdx = juce::jlimit (0, 1, ch);
            if (driveAmt > 0.001f)
            {
                const float satW = gz::argon::VelvetEngine::adaaTanh (x * k, warmPrevU[chIdx], warmPrevF1[chIdx]) / k;
                // 小〜中音量の温かみ倍音はそのまま保ち、大音量時のみ 1/k 天井で頭打ちにならないよう原音の伸びを滑らかに還流
                const float cleanHead = (0.34f + 0.36f * effNeiroCg) * juce::jlimit (0.0f, 1.0f, std::abs (x) * 1.45f);
                x = satW + (x - satW) * cleanHead;
            }
            else
            {
                warmPrevU[chIdx]  = x * k;
                warmPrevF1[chIdx] = gz::argon::VelvetEngine::adaaTanhF1 (warmPrevU[chIdx]);
            }
            buffer.setSample (ch, n, x);
            pk = juce::jmax (pk, std::abs (x));
        }

        // 包絡と持ち上げ量は1サンプルに1回だけ更新し、左右へ同じ値を掛ける。
        // 以前は左を1ブロック処理した後、右全体へ最後のゲインを掛けていたため、
        // 同じ左右入力でも音像が揺れ、バッファを大きくすると差が増えていた。
        // 左右の最大値で検出するので、右だけの入力や逆相の入力も見落とさない。
        if (susAmt > 0.001f)
        {
            susEnv += (pk > susEnv ? susEnvAtk : susEnvRel) * (pk - susEnv);
            const float envDb = 20.0f * std::log10 (juce::jmax (susEnv, 1e-6f));
            float wantLift = 0.0f;
            if (envDb < -18.0f && envDb > -55.0f)
                wantLift = juce::jlimit (0.0f, 7.0f, (-18.0f - envDb) * 0.32f) * susAmt * (1.0f - dnSilenceQuiet01);
            susLift += 0.002f * (wantLift - susLift);

            const float lg = juce::Decibels::decibelsToGain (susLift);
            const float bias = 0.35f * susAmt;
            const float tanhBias = std::tanh (bias);
            for (int ch = 0; ch < numCh; ++ch)
            {
                const float x = buffer.getSample (ch, n);
                const int chIdx = juce::jlimit (0, 1, ch);
                const float u = x * lg * (1.0f + susAmt) + bias;
                const float sat  = gz::argon::VelvetEngine::adaaTanh (u, susPrevU[chIdx], susPrevF1[chIdx]) - tanhBias;
                buffer.setSample (ch, n, x * (1.0f - 0.5f * susAmt)
                    + sat * 0.5f * susAmt + x * (lg - 1.0f) * 0.6f);
            }
        }
        else
        {
            susPrevU[0] = susPrevU[1] = 0.0f;
            susPrevF1[0] = susPrevF1[1] = 0.0f;
        }
    }
    // v5.0.0 柱④ ＆ v5.1.0 柱②：サビ1クリック華やか演出（Chorus Boost）＋ 🤖 サビ自動検知オートブースト（Auto-Chorus Director）
    if (eraNow >= 510 && autoChorusMode.load (std::memory_order_relaxed)
        && ! liveTalkMode.load (std::memory_order_relaxed)
        && ! selfTestRunning.load (std::memory_order_relaxed))
    {
        const float blockSec = (float) numSamples / (float) juce::jmax (8000.0, currentSampleRate);
        const bool highVocalEnergy = (beltFastDb > -28.0f && (beltFastDb - beltSlowDb > 2.4f || beltNow > 0.15f))
                                  || (beltFastDb > -16.5f);
        if (highVocalEnergy)
        {
            autoChorusHoldSec = 2.4f; // サビ中の短いブレス（息継ぎ）でもブーストが途切れないよう2.4秒ホールド
            autoChorusTriggered.store (true, std::memory_order_relaxed);
        }
        else
        {
            autoChorusHoldSec = juce::jmax (0.0f, autoChorusHoldSec - blockSec);
            if (autoChorusHoldSec <= 0.0f || beltFastDb < -44.0f)
                autoChorusTriggered.store (false, std::memory_order_relaxed);
        }
    }
    else if (autoChorusTriggered.load (std::memory_order_relaxed))
    {
        autoChorusHoldSec = 0.0f;
        autoChorusTriggered.store (false, std::memory_order_relaxed);
    }

    const bool wantChorusBoost = (eraNow >= 500)
                              && (chorusBoostMode.load (std::memory_order_relaxed)
                                  || (eraNow >= 510 && autoChorusMode.load (std::memory_order_relaxed)
                                      && autoChorusTriggered.load (std::memory_order_relaxed)))
                              && ! liveTalkMode.load (std::memory_order_relaxed)
                              && ! selfTestRunning.load (std::memory_order_relaxed);
    const float cbAlpha = 1.0f - std::exp (-(float) numSamples / juce::jmax (1.0f, 0.025f * (float) currentSampleRate));
    chorusBoostEnv += cbAlpha * ((wantChorusBoost ? 1.0f : 0.0f) - chorusBoostEnv);

    if (neiroRun)
    {
        if (eraNow >= 440 && ! dawEcoNow)
        {
            const bool monoOpt = (outputMonoMode.load (std::memory_order_relaxed)
                               || liveTalkMode.load (std::memory_order_relaxed))
                              && ! selfTestRunning.load (std::memory_order_relaxed);
            const float arVelvet = apvts.getRawParameterValue ("argon_velvet")->load() * 0.01f;
            const float arFocus  = juce::jlimit (0.0f, 1.0f,
                                       (apvts.getRawParameterValue ("argon_focus")->load() * 0.01f + 0.12f * chorusBoostEnv)
                                       * cBudget.presenceScale);
            const float silkSnrScale = (eraNow >= 820 && ! selfTestRunning.load (std::memory_order_relaxed)
                                        && soujiRun && apvts.getRawParameterValue ("dn_on")->load() > 0.5f
                                        && apvts.getRawParameterValue ("denoise")->load() > 5.0f)
                                           ? (0.06f + 0.94f * dnOnsetHfSnr01) : 1.0f;
            const float arSilk   = juce::jlimit (0.0f, 1.0f,
                                       (apvts.getRawParameterValue ("argon_silk")->load()  * 0.01f + 0.18f * chorusBoostEnv)
                                       * cBudget.airScale * silkSnrScale);
            const float arHalo   = monoOpt ? 0.0f : juce::jlimit (0.0f, 1.0f, apvts.getRawParameterValue ("argon_halo")->load() * 0.01f + 0.22f * chorusBoostEnv);
            argonEngine.setParams (arVelvet, arSilk, arHalo, crushCg, srcVoiceOnly, arFocus);
            argonEngine.process (buffer.getWritePointer (0),
                                 numCh > 1 ? buffer.getWritePointer (1) : nullptr,
                                 numSamples);
            meterArgonVelvet.store (argonEngine.velvetActivity(), std::memory_order_relaxed);
            meterArgonFocus.store  (argonEngine.focusActivity(),  std::memory_order_relaxed);
            meterArgonSilk.store   (argonEngine.silkActivity(),   std::memory_order_relaxed);
            meterArgonHalo.store   (argonEngine.haloActivity(),   std::memory_order_relaxed);
            meterArgonVoiced.store (argonEngine.voicedRatioNow(), std::memory_order_relaxed);

            // ---- v5.2.0 柱B-2 (後半)：🌬️ 母音/子音セパレート高域保護 (Velvet Split) ----
            // Air / Presence / Silk Air を強く上げた状態でも、子音（サ行・ツ行の歯擦音）の瞬間だけ
            // 6.8kHz のベルベット・クッション（最大 -4.2 dB）を動的適用し、高域の艶は母音にだけ乗せてサ行の刺さりを100%防ぐ。
            if (eraNow >= 520 && breathControlOn.load (std::memory_order_relaxed)
                && ! selfTestRunning.load (std::memory_order_relaxed))
            {
                const double safeSr = juce::jmax (16000.0, currentSampleRate);
                const float maxF    = (float) (safeSr * 0.44);
                const float vRatio  = argonEngine.voicedRatioNow(); // 1.0=有声母音, 0.0=無声子音/サ行
                const float silkBoost = arSilk + juce::jmax (0.0f, apvts.getRawParameterValue ("air")->load() / 9.0f);
                const float unvoiced  = juce::jlimit (0.0f, 1.0f, (0.65f - vRatio) / 0.55f);
                const float wantVelvetCutDb = juce::jlimit (0.0f, 4.2f, unvoiced * (1.8f + 2.4f * juce::jmin (1.0f, silkBoost)));
                const float cAlpha = 1.0f - std::exp (-(float) numSamples / (0.006f * (float) safeSr));
                velvetCutDb += cAlpha * (wantVelvetCutDb - velvetCutDb);
                if (wantVelvetCutDb < 1.0e-4f && velvetCutDb < 0.02f)
                    velvetCutDb = 0.0f;

                if (std::abs (velvetCutDb - velvetAppliedDb) > 0.06f
                    || (velvetCutDb == 0.0f && velvetAppliedDb != 0.0f))
                {
                    velvetAppliedDb = velvetCutDb;
                    const auto cV = ACoefs::makePeakFilter (safeSr, juce::jmin (6800.0f, maxF), 1.15f,
                                        juce::Decibels::decibelsToGain (-velvetAppliedDb));
                    *velvetDeHarshL.coefficients = cV;
                    *velvetDeHarshR.coefficients = cV;
                }
                // v5.8.0: 有声母音(0dB)と子音(-4.2dB)の往復でBiquad内部状態が凍結しないよう常時連続駆動する
                {
                    auto* L = buffer.getWritePointer (0);
                    auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
                    for (int n = 0; n < numSamples; ++n)
                    {
                        L[n] = velvetDeHarshL.processSample (L[n]);
                        if (R != nullptr) R[n] = velvetDeHarshR.processSample (R[n]);
                    }
                    if (velvetCutDb > 0.05f)
                    {
                        const float curB = meterBreathControlDb.load (std::memory_order_relaxed);
                        if (velvetCutDb > curB)
                            meterBreathControlDb.store (velvetCutDb, std::memory_order_relaxed);
                    }
                }
            }
            else if (velvetAppliedDb != -99.0f)
            {
                velvetCutDb = 0.0f; velvetAppliedDb = -99.0f;
                velvetDeHarshL.reset(); velvetDeHarshR.reset();
            }

            // ---- v5.7.0 新機能：✨ J-Pop 完パケ艶＆喉締めオートリリーフ (Auto Vocal Polish) ----
            // 1.08kHz 鼻づまり・イキミ帯域と 3.88kHz ハイトーン喉締め痛覚帯域の突出瞬間だけを動的引き算しつつ、
            // 有声母音区間限定で 2.95kHz シンガーズ・フォルマントの抜けと 11.5kHz シルク艶を添える（サ行増加ゼロ）。
            {
                const int polMode = (eraNow >= 570 && ! dawEcoNow
                                     && ! liveTalkMode.load (std::memory_order_relaxed)
                                     && ! selfTestRunning.load (std::memory_order_relaxed))
                                        ? jpopPolishMode.load (std::memory_order_relaxed) : 0;
                if (polMode > 0)
                {
                    jpopPolishEngine.processBlock (
                        buffer.getWritePointer (0),
                        numCh > 1 ? buffer.getWritePointer (1) : nullptr,
                        numSamples, polMode,
                        argonEngine.voicedRatioNow(),
                        sharedVocalF0Hz.load (std::memory_order_relaxed));
                    meterJpopPolishReliefDb.store (jpopPolishEngine.reliefDb(), std::memory_order_relaxed);
                }
                else
                {
                    jpopPolishEngine.processBlock (nullptr, nullptr, 0, 0, 0.0f, 0.0f);
                    if (meterJpopPolishReliefDb.load (std::memory_order_relaxed) > 0.0f)
                        meterJpopPolishReliefDb.store (0.0f, std::memory_order_relaxed);
                }
            }

            // ---- 次世代進化⑨：💎 ワールドクラス・マスタリングプリズム ＆ パラレルリアバス音圧エンジン ----
            // 1) Paul Frindle / Sonnox Oxford Inflator 式 4次多項式ハーモニック・インフレーター:
            //    f(x) = sign(x)*(A|x| + B*x^2 + C*|x|^3 - D*(x^2 - 2|x|^3 + x^4))
            //    P(1.0) = 1.0 の不変条件により 0 dBFS のピークは 0.00 dB も増やさず、中低レベルの歌声の密度と倍音存在感だけを持ち上げる。
            // 2) Andrew Scheps 式「Parallel 1176 Rear-Bus Authority」:
            //    サ行と超低域を除いた 165Hz〜4.6kHz の声の芯だけを高速FET圧縮＋トランス飽和させ、100%無傷の原音アタックの背後へ並列ブレンドする。
            // 3) Jaycen Joshua / Soothe 式「動的スペクトル耳痛リゾルバ」:
            //    2.8kHz〜5.2kHz の局所的な共鳴ピークだけを広帯域包絡との比率で動的鎮静化する。
            if (eraNow >= 550 && ! selfTestRunning.load (std::memory_order_relaxed))
            {
                const int prismMode = masteringPrismMode.load (std::memory_order_relaxed);
                float inflatorMix = 0.0f;
                float rearBusMix  = 0.0f;
                float sootheDepth = 0.0f;
                if (prismMode == 1)      { inflatorMix = 0.72f; rearBusMix = 0.14f; sootheDepth = 0.35f; }
                else if (prismMode == 2) { inflatorMix = 0.32f; rearBusMix = 0.52f; sootheDepth = 0.40f; }
                else if (prismMode == 3) { inflatorMix = 0.82f; rearBusMix = 0.48f; sootheDepth = 0.75f; }
                else if (prismMode >= 4) { inflatorMix = 0.65f; rearBusMix = 0.38f; sootheDepth = 0.65f; }
                else
                {
                    // Auto Prism: Argon Velvet / Focus に連動（テスト等で全て0のときは完全バイパス 0.0）
                    inflatorMix = juce::jlimit (0.0f, 0.55f, arVelvet * 0.28f + arFocus * 0.16f + 0.10f * chorusBoostEnv);
                    rearBusMix  = juce::jlimit (0.0f, 0.35f, arVelvet * 0.16f + arFocus * 0.12f + 0.08f * chorusBoostEnv);
                    sootheDepth = juce::jlimit (0.0f, 0.50f, (arFocus + arSilk) * 0.22f);
                }
                const float prismQuietScale = 1.0f - 0.75f * dnSilenceQuiet01;
                inflatorMix *= (1.0f - 0.55f * effNeiroCg) * prismQuietScale;
                rearBusMix  *= (1.0f - 0.50f * effNeiroCg) * prismQuietScale;

                if (inflatorMix > 0.005f || rearBusMix > 0.005f)
                {
                    const float srSafe   = (float) juce::jmax (16000.0, currentSampleRate);
                    const float hpCoef   = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 165.0f  / srSafe);
                    const float lpCoef   = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 4600.0f / srSafe);
                    const float sLp1Coef = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 2600.0f / srSafe);
                    const float sLp2Coef = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 5400.0f / srSafe);
                    const float fetAtk   = 1.0f - std::exp (-1.0f / (0.0008f * srSafe)); // 0.8 ms 高速FETアタック
                    const float fetRel   = 1.0f - std::exp (-1.0f / (0.0650f * srSafe)); // 65 ms リリース
                    const float sAtk     = 1.0f - std::exp (-1.0f / (0.0020f * srSafe));
                    const float sRel     = 1.0f - std::exp (-1.0f / (0.0450f * srSafe));

                    auto applyInflator = [] (float v, float mixAmt) noexcept -> float
                    {
                        // Sonnox Inflator 4次多項式係数 (Curve = +36): A + B + C = 1.0, P(1.0) = 1.0
                        constexpr float kCurve = 36.0f;
                        constexpr float kA  = 1.0f + (kCurve + 50.0f) * 0.01f;                           // 1.86
                        constexpr float kB  = -kCurve * 0.02f;                                           // -0.72
                        constexpr float kC  = (kCurve - 50.0f) * 0.01f;                                  // -0.14
                        constexpr float kD  = 0.0625f - kCurve * 0.0025f + (kCurve * kCurve) / 40000.0f; // 0.0049
                        constexpr float kC1 = kB - kD;
                        constexpr float kC2 = kC + 2.0f * kD;

                        const float ax = std::abs (v);
                        if (ax <= 1.0e-7f || ax >= 1.0f)
                            return v;
                        const float poly = ax * (kA + ax * (kC1 + ax * (kC2 - kD * ax)));
                        const float y    = std::copysign (poly, v);
                        return v + (y - v) * mixAmt;
                    };

                    auto* L = buffer.getWritePointer (0);
                    auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
                    double inSqSum = 0.0, outSqSum = 0.0;
                    float maxRearBoostDb = 0.0f;

                    for (int n = 0; n < numSamples; ++n)
                    {
                        float xL = L[n];
                        float xR = (R != nullptr) ? R[n] : xL;
                        const float inMid = 0.5f * (xL + xR);
                        inSqSum += (double) inMid * (double) inMid;

                        // Stage A: Dynamic Spectral Harshness Soothe (2.6kHz〜5.4kHz 刺さり帯域の相対突出のみを動的鎮静)
                        if (sootheDepth > 0.01f)
                        {
                            prismSootheLp1L += sLp1Coef * (xL - prismSootheLp1L);
                            prismSootheLp2L += sLp2Coef * (xL - prismSootheLp2L);
                            const float harshL = prismSootheLp2L - prismSootheLp1L;
                            float harshR = harshL;
                            if (R != nullptr)
                            {
                                prismSootheLp1R += sLp1Coef * (xR - prismSootheLp1R);
                                prismSootheLp2R += sLp2Coef * (xR - prismSootheLp2R);
                                harshR = prismSootheLp2R - prismSootheLp1R;
                            }
                            const float hAbs = 0.5f * (std::abs (harshL) + std::abs (harshR));
                            const float bAbs = 0.5f * (std::abs (prismSootheLp1L) + std::abs (R != nullptr ? prismSootheLp1R : prismSootheLp1L));
                            prismHarshEnv += (hAbs > prismHarshEnv ? sAtk : sRel) * (hAbs - prismHarshEnv);
                            prismBroadEnv += (bAbs > prismBroadEnv ? sAtk : sRel) * (bAbs - prismBroadEnv);
                            const float excess = prismHarshEnv - prismBroadEnv * 0.58f;
                            if (excess > 0.002f && prismHarshEnv > 0.004f)
                            {
                                const float trim = juce::jlimit (0.0f, 0.42f * sootheDepth,
                                                                 (excess / (prismHarshEnv + 0.002f)) * 0.55f * sootheDepth);
                                xL -= harshL * trim;
                                if (R != nullptr) xR -= harshR * trim;
                            }
                        }

                        // Stage B: Andrew Scheps Parallel Rear-Bus Authority (165Hz〜4.6kHz 並列FET圧縮＋トランス倍音)
                        if (rearBusMix > 0.005f)
                        {
                            prismRearHpL += hpCoef * (xL - prismRearHpL);
                            prismRearLpL += lpCoef * ((xL - prismRearHpL) - prismRearLpL);
                            float midCoreL = prismRearLpL;
                            float midCoreR = midCoreL;
                            if (R != nullptr)
                            {
                                prismRearHpR += hpCoef * (xR - prismRearHpR);
                                prismRearLpR += lpCoef * ((xR - prismRearHpR) - prismRearLpR);
                                midCoreR = prismRearLpR;
                            }
                            const float corePk = juce::jmax (std::abs (midCoreL), std::abs (midCoreR));
                            prismRearEnv += (corePk > prismRearEnv ? fetAtk : fetRel) * (corePk - prismRearEnv);

                            // -28 dBFS (0.0398) 以上の声の芯を 8:1 で高密度圧縮し、小音量立上りもエルミート連続ランプで段差ゼロ接合
                            constexpr float kFetThr = 0.0398f;
                            const float kFetLowBoost = gzFastDbToGain (4.5f); // kFetThr で overDb=0 と厳密 C0 連続
                            float fetGain = 1.0f;
                            if (prismRearEnv > kFetThr)
                            {
                                const float overDb = gzFastGainToDb (prismRearEnv / kFetThr, 0.0f);
                                const float grDb   = overDb * (1.0f - 0.125f); // 8:1
                                fetGain = gzFastDbToGain (-grDb + 4.5f);
                            }
                            else if (prismRearEnv > 0.0005f)
                            {
                                const float ramp01   = juce::jlimit (0.0f, 1.0f, (prismRearEnv - 0.0005f) * (1.0f / 0.0030f));
                                const float smooth01 = ramp01 * ramp01 * (3.0f - 2.0f * ramp01);
                                fetGain = 1.0f + smooth01 * (kFetLowBoost - 1.0f);
                            }
                            const float satL = gz::argon::VelvetEngine::adaaTanh (midCoreL * fetGain * 1.45f, prismRearPrevU[0], prismRearPrevF1[0]) * 0.78f;
                            const float satR = (R != nullptr)
                                ? gz::argon::VelvetEngine::adaaTanh (midCoreR * fetGain * 1.45f, prismRearPrevU[1], prismRearPrevF1[1]) * 0.78f
                                : satL;
                            const float dryKeep = 1.0f - rearBusMix * 0.06f;
                            xL = xL * dryKeep + satL * (rearBusMix * 0.42f);
                            if (R != nullptr)
                                xR = xR * dryKeep + satR * (rearBusMix * 0.42f);
                            maxRearBoostDb = juce::jmax (maxRearBoostDb, rearBusMix * 4.2f);
                        }

                        // Stage C: Sonnox Inflator 4次多項式ハーモニック・インフレーター
                        if (inflatorMix > 0.005f)
                        {
                            xL = applyInflator (xL, inflatorMix);
                            if (R != nullptr)
                                xR = applyInflator (xR, inflatorMix);
                        }

                        L[n] = xL;
                        if (R != nullptr) R[n] = xR;
                        const float outMid = 0.5f * (xL + xR);
                        outSqSum += (double) outMid * (double) outMid;
                    }

                    const float densityLiftDb = (inSqSum > 1.0e-9 && outSqSum > inSqSum)
                        ? juce::jlimit (0.0f, 6.0f, (float) (10.0 * std::log10 (outSqSum / inSqSum)))
                        : (inflatorMix * 2.6f);
                    const float prevDen = meterMasteringDensityDb.load (std::memory_order_relaxed);
                    meterMasteringDensityDb.store ( prevDen + 0.25f * (densityLiftDb - prevDen), std::memory_order_relaxed);
                    const float prevRear = meterRearBusDb.load (std::memory_order_relaxed);
                    meterRearBusDb.store (prevRear + 0.25f * (maxRearBoostDb - prevRear), std::memory_order_relaxed);

                    // Prism Mode 4 (Grammy Pro Console Single-Pass Unified Chain):
                    // v5.7.0 重複排除＆軽量化：旧版の8段重複サチュレータ・リミッタ多重直列掛けを廃止し、
                    // Serban並列バス(MasteringProEngine)＋空間M/Sスカルプタ(SpatialMasteringConsole)の単一統合コンソールへ一本化
                    if (prismMode >= 4 && ! dawEcoNow)
                    {
                        auto* wL = buffer.getWritePointer (0);
                        auto* wR = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
                        masteringProEngine.setMacroMorphXY (0.68f, 0.64f);
                        spatialMasteringConsole.setConsoleParameters (0.42f, 0.38f, 0.40f, -0.3f);
                        masteringProEngine.processStereoBlock (wL, wR, numSamples);
                        // v6.0.0: 3サンプル先読み遅延による Mix=50% 時の 8kHz コムフィルタ打ち消しを根絶し、ゼロ遅延ソフト上限のみ適用
                        spatialMasteringConsole.processStereoBlock (wL, wR, numSamples, false);
                    }
                }
                else
                {
                    meterMasteringDensityDb.store (0.0f, std::memory_order_relaxed);
                    meterRearBusDb.store (0.0f, std::memory_order_relaxed);
                }
            }
        }
        else
        {
            meterArgonVelvet.store (0.0f, std::memory_order_relaxed);
            meterArgonFocus.store  (0.0f, std::memory_order_relaxed);
            meterArgonSilk.store   (0.0f, std::memory_order_relaxed);
            meterArgonHalo.store   (0.0f, std::memory_order_relaxed);
            meterArgonVoiced.store (0.0f, std::memory_order_relaxed);
            meterMasteringDensityDb.store (0.0f, std::memory_order_relaxed);
            meterRearBusDb.store (0.0f, std::memory_order_relaxed);
        }

        // v8.2.0 喋り始め「サフサフ／サーサー」ホワイトノイズ抑制（Onset Hiss Guard — Neiro最終段）：
        // Presence / Air / Breath / Dolby-A / Sustain / Argon Silk / Auto Polish / Inflator の全倍音・高域段を通過した最終段で、
        // 入力高域(>1.2kHz)がノイズ床付近で真の声倍音・子音を含まない立ち上がり瞬間のみ 3.4kHz ダイナミックハイシェルフで残留ホワイトノイズを吸収し、
        // 本来の高次倍音やサ行子音が立ち上がった瞬間には 0.00 dB へ完全透過する。
        {
            const bool hissGuardActive = (eraNow >= 820 && ! selfTestRunning.load (std::memory_order_relaxed))
                                      && soujiRun
                                      && (apvts.getRawParameterValue ("dn_on")->load() > 0.5f)
                                      && (apvts.getRawParameterValue ("denoise")->load() > 5.0f);
            if (hissGuardActive)
            {
                const float dnAmt01 = juce::jlimit (0.0f, 1.0f, apvts.getRawParameterValue ("denoise")->load() * 0.01f);
                const float hfBoost = juce::jmax (0.0f, apvts.getRawParameterValue ("presence")->load())
                                    + juce::jmax (0.0f, apvts.getRawParameterValue ("air")->load())
                                    + apvts.getRawParameterValue ("argon_silk")->load() * 0.06f;
                // 無音隙間はDenoise本体が処理するため0dB待機とし（頭の子音『さ・し・す』が0msから曇らない）、
                // 高域声倍音を伴わない母音立ち上がりかつ高域ブースト(Presence/Air/Silk)有効時のみ残留ホワイトノイズを滑らかに吸収する。
                const bool vowelLowHfOnset = (dnVoiceHold > 0) && (dnHfVoiceHold == 0) && (hfBoost > 0.15f);
                const float wantCut = vowelLowHfOnset
                                          ? juce::jlimit (0.0f, 12.0f,
                                                (1.0f - dnOnsetHfSnr01) * (2.6f + 0.85f * hfBoost) * (0.42f + 0.58f * dnAmt01))
                                          : 0.0f;
                if (dnHfVoiceHold > 0)
                    onsetHissCutDb = 0.0f;
                else
                    onsetHissCutDb += (wantCut > onsetHissCutDb ? 0.62f : 0.22f) * (wantCut - onsetHissCutDb);
                if (std::abs (onsetHissCutDb - onsetHissAppliedDb) > 0.08f)
                {
                    onsetHissAppliedDb = onsetHissCutDb;
                    const auto cH = ACoefs::makeHighShelf (juce::jmax (16000.0, currentSampleRate), 3400.0f, 0.707f,
                                        juce::Decibels::decibelsToGain (-onsetHissAppliedDb));
                    *onsetHissShelfL.coefficients = cH;
                    *onsetHissShelfR.coefficients = cH;
                }
                auto* L = buffer.getWritePointer (0);
                auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
                for (int i = 0; i < numSamples; ++i)
                {
                    L[i] = onsetHissShelfL.processSample (L[i]);
                    if (R != nullptr) R[i] = onsetHissShelfR.processSample (R[i]);
                }
            }
            else if (onsetHissAppliedDb != -99.0f)
            {
                onsetHissCutDb = 0.0f;
                onsetHissAppliedDb = -99.0f;
                onsetHissShelfL.reset();
                onsetHissShelfR.reset();
            }
        }
        mods.restore (gz::ModuleChain::Neiro, buffer);
    }
    else
    {
        // 音色づくりを切った後も、最後に処理した値が画面に残らないようにする。
        meterArgonVelvet.store (0.0f, std::memory_order_relaxed);
        meterArgonFocus.store  (0.0f, std::memory_order_relaxed);
        meterArgonSilk.store   (0.0f, std::memory_order_relaxed);
        meterArgonHalo.store   (0.0f, std::memory_order_relaxed);
        meterArgonVoiced.store (0.0f, std::memory_order_relaxed);
    }
    // ===== モジュール6「音色づくり」ここまで =====

    // ---- Mix(原音の混ぜ戻し) ---- ★モジュールに属さない全体設定
    for (int ch = 0; ch < numCh; ++ch)
    {
        auto* w = buffer.getWritePointer (ch);
        auto* d = dryMixSrc->getReadPointer (juce::jmin (ch, dryMixSrc->getNumChannels() - 1));
        for (int n = 0; n < numSamples; ++n)
            w[n] = w[n] * wet + d[n] * dry;
    }

    // ---- ワイヤレスコントローラー：アナログトリガー連続ボーカルワウ (L2/R2 Vocal Wah) ----
    {
        const float wantWah = selfTestRunning.load (std::memory_order_relaxed) ? 0.0f
                            : padWahAmt.load (std::memory_order_relaxed);
        if (wantWah > 0.001f || padWahEnv > 0.001f)
        {
            const float srSafe  = (float) juce::jmax (16000.0, currentSampleRate);
            const float wahSlew = 1.0f - std::exp (-1.0f / (0.012f * srSafe));
            auto* L = buffer.getWritePointer (0);
            auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
            for (int n = 0; n < numSamples; ++n)
            {
                padWahEnv += wahSlew * (wantWah - padWahEnv);
                const float fc = 480.0f * std::pow (5.8f, padWahEnv); // 480 Hz .. 2784 Hz ボーカルフォルマントスイープ
                const float f  = juce::jmin (0.72f, 2.0f * std::sin (juce::MathConstants<float>::pi * fc / srSafe));
                constexpr float qDamp = 0.32f; // Q ≈ 3.1

                const float inL = L[n];
                const float hpL = inL - padWahSvfLow[0] - qDamp * padWahSvfBand[0];
                padWahSvfBand[0] += f * hpL;
                padWahSvfLow[0]  += f * padWahSvfBand[0];
                const float mixW = juce::jmin (1.0f, padWahEnv * 1.35f);
                L[n] = inL * (1.0f - 0.62f * mixW) + padWahSvfBand[0] * (2.15f * mixW);

                if (R != nullptr)
                {
                    const float inR = R[n];
                    const float hpR = inR - padWahSvfLow[1] - qDamp * padWahSvfBand[1];
                    padWahSvfBand[1] += f * hpR;
                    padWahSvfLow[1]  += f * padWahSvfBand[1];
                    R[n] = inR * (1.0f - 0.62f * mixW) + padWahSvfBand[1] * (2.15f * mixW);
                }
            }
        }
        else
        {
            padWahSvfLow[0] = padWahSvfLow[1] = padWahSvfBand[0] = padWahSvfBand[1] = 0.0f;
        }
    }

    // ===== モジュール7「キャラ声」 =====
    // v3.0-c 分岐3: 「ひろがりを キャラ声の前へ」。
    //  既定(false)は いままでどおり キャラ声 → ひろがり。
    //  ON にすると ひろがり → キャラ声 になり、ロボ声やメガホンに
    //  残響が**後がけされなくなる**（＝声そのものが加工され、響きは素のまま）。
    //
    //  入れ替えても サビリフト／エモ が死なないように、
    //  ON のときは「測る所」だけ先に走らせる。ひろがりはその結果を読む。
    const bool spaceEarly = apvts.getRawParameterValue ("ord_space")->load() > 0.5f;
    applyChara (buffer, /*doFx*/ ! spaceEarly, /*doDetect*/ true);

    // 検出の結果。以前はキャラ声の区間で作られるローカル変数だった。
    // 関数へ出したので、ここで受け取ってから下の「ひろがり」で使う（名前も値も同じ）。
    const float emoBloomNow = emoBloomNowV;
    const float liftNow     = juce::jlimit (0.0f, 1.5f, liftNowV + 0.65f * chorusBoostEnv);

    // ===== モジュール8「ひろがり」（かさね・ひろがり・コーラス・やまびこ・ひびき）=====
    // v3.0-b ★ここから「OFF なら**処理そのものを飛ばす**」。
    //  v3.0-a では走らせて出力を捨てていた（音は素通しだが CPU は減らなかった）。
    //  ひろがりから始めたのは、チェーンでいちばん重いから
    //  （ディレイと ひびき のディレイライン、コーラス4声、ダッキング検出）。
    //  飛ばすので save/restore も要らない ＝ buffer に一切触らない ＝ 完全な素通し。
    //  渡し中（クロスフェード）のあいだは今までどおり走らせて混ぜる。
    // ---- v6.3.0 / v6.4.0 SYNCROOM 0.0ms 合奏ポケット・Aメロ浮上・MC自動ドライ・ハウリング＆クリック音漏れ防御 ----
    float syncMcRevScale = 1.0f;
    {
        const bool syncOnNow = (eraNow >= 630) && syncroomLiveMode.load (std::memory_order_relaxed)
                            && ! compareBypass.load (std::memory_order_relaxed)
                            && ! selfTestRunning.load (std::memory_order_relaxed);
        const int  mcModeNow = (eraNow >= 630 && ! compareBypass.load (std::memory_order_relaxed)
                             && ! selfTestRunning.load (std::memory_order_relaxed))
                             ? autoMcMode.load (std::memory_order_relaxed) : 0;
        const int  rawGuard  = syncroomGuardMode.load (std::memory_order_relaxed);
        const int  guardNow  = (eraNow >= 640 && ! compareBypass.load (std::memory_order_relaxed)
                             && ! selfTestRunning.load (std::memory_order_relaxed))
                             ? (((eraNow < 650 && rawGuard >= 3)
                              || (eraNow < 660 && rawGuard >= 4)
                              || (eraNow < 670 && rawGuard >= 5)
                              || (eraNow < 680 && rawGuard >= 6)
                              || (eraNow < 810 && rawGuard >= 7)) ? 1 : rawGuard) : 0;
        syncMcRevScale = syncroomEngine.processPreSpace (
            buffer.getWritePointer (0),
            numCh > 1 ? buffer.getWritePointer (1) : nullptr,
            numSamples, syncOnNow, mcModeNow, atDetectedHz.load (std::memory_order_relaxed), guardNow);
        const auto st = syncroomEngine.getTelemetry();
        meterSyncroomRiderDb.store    (st.riderGainDb,      std::memory_order_relaxed);
        meterSyncroomRevScale.store   (st.reverbScale,      std::memory_order_relaxed);
        meterAutoMcTalkActive.store   (st.mcTalkActive,     std::memory_order_relaxed);
        meterSyncroomHowlHz.store     (st.howlNotchHz,      std::memory_order_relaxed);
        meterSyncroomHowlDb.store     (st.howlCutDb,        std::memory_order_relaxed);
        meterSyncroomClickDb.store    (st.clickSuppressDb,  std::memory_order_relaxed);
        meterSyncroomNightDb.store    (st.nightVoiceLiftDb, std::memory_order_relaxed);
        meterSyncroomPlosiveDb.store  (st.plosiveCutDb,     std::memory_order_relaxed);
        meterSyncroomGaspDb.store     (st.gaspTameDb,       std::memory_order_relaxed);
        meterSyncroomSnapDb.store     (st.snapLiftDb,       std::memory_order_relaxed);
        meterSyncroomBoothSilkDb.store(st.boothSilkCutDb,   std::memory_order_relaxed);
        meterSyncroomOkeGlueDb.store  (st.okeGlueDb,        std::memory_order_relaxed);
        meterSyncroomHowlActive.store (st.howlGuardActive,  std::memory_order_relaxed);
    }

    // ---- v6.6.0 特別版『BNモード』（冬バラード 4:15〜4:45 落ちサビ微熱近接・泣きミックス倍音・語尾冬ホール開花） ----
    const bool bnNow = (eraNow >= 660)
                    && bnSpecialModeOn.load (std::memory_order_relaxed)
                    && ! compareBypass.load (std::memory_order_relaxed)
                    && ! selfTestRunning.load (std::memory_order_relaxed);
    float bnRevScale = 1.0f;
    {
        bnRevScale = bnClimaxEngine.processPreSpace (
            buffer.getWritePointer (0),
            numCh > 1 ? buffer.getWritePointer (1) : nullptr,
            numSamples, bnNow);
        const auto bt = bnClimaxEngine.getTelemetry();
        meterBnIntimacyDb.store   (bt.intimacyLiftDb, std::memory_order_relaxed);
        meterBnTearBridgeDb.store (bt.tearBridgeDb,   std::memory_order_relaxed);
        meterBnGlareCushDb.store  (bt.glareCushionDb, std::memory_order_relaxed);
        meterBnSpatialBloom.store (bt.spatialBloom,   std::memory_order_relaxed);
    }

    const bool spaceRun = ! mods.isOff (gz::ModuleChain::Hirogari);
    const bool talkMcSpace = liveTalkMode.load (std::memory_order_relaxed)
                          && ! selfTestRunning.load (std::memory_order_relaxed);
    if (spaceRun) mods.save (gz::ModuleChain::Hirogari, buffer);

    // ---- Doubler (modulated short delay, mono-safe L/R inversion) + Width ----
    if (spaceRun)
    {
        const bool monoOpt = outputMonoMode.load (std::memory_order_relaxed)
                          && ! selfTestRunning.load (std::memory_order_relaxed);
        const bool  dblOn    = apvts.getRawParameterValue ("dbl_on")->load() > 0.5f && ! talkMcSpace;
        const float dblAmt   = juce::jlimit (0.0f, 1.0f,
                                   (dblOn ? apvts.getRawParameterValue ("doubler")->load() * 0.01f : 0.0f)
                                   * (1.0f + 0.35f * liftNow) + (talkMcSpace ? 0.0f : 0.22f * chorusBoostEnv));
        const float widthAmt = (monoOpt || talkMcSpace) ? 0.0f : juce::jlimit (0.0f, 1.0f,
                                   apvts.getRawParameterValue ("width")->load() * 0.01f
                                   * (1.0f + 0.30f * emoBloomNow + 0.45f * liftNow)
                                   + 0.06f * emoBloomNow + 0.08f * liftNow + 0.20f * chorusBoostEnv);
        if (numCh >= 2 && (dblAmt > 0.001f || widthAmt > 0.001f))
        {
            auto* L = buffer.getWritePointer (0);
            auto* R = buffer.getWritePointer (1);
            const int sz = (int) dblBuf.size();
            const float baseDelay = 0.017f * (float) currentSampleRate;   // 17 ms
            const float lfoInc = juce::MathConstants<float>::twoPi * 0.7f / (float) currentSampleRate;

            for (int n = 0; n < numSamples; ++n)
            {
                const float mid = 0.5f * (L[n] + R[n]);
                dblBuf[(size_t) dblWrite] = mid;

                // modulated tap for the doubler voice
                dblLfoPhase += lfoInc;
                if (dblLfoPhase > juce::MathConstants<float>::twoPi)
                    dblLfoPhase -= juce::MathConstants<float>::twoPi;
                const float mod = std::sin (dblLfoPhase) * 0.004f * (float) currentSampleRate; // +-4ms
                float rpF = (float) dblWrite - (baseDelay + mod);
                while (rpF < 0) rpF += (float) sz;
                const int   i0 = (int) rpF % sz;
                const int   i1 = (i0 + 1) % sz;
                const float fr = rpF - std::floor (rpF);
                const float tap = dblBuf[(size_t) i0] * (1.0f - fr) + dblBuf[(size_t) i1] * fr;

                // fixed 12 ms tap for width decorrelation
                int wp = dblWrite - (int) (0.012f * (float) currentSampleRate);
                while (wp < 0) wp += sz;
                const float wtap = dblBuf[(size_t) wp];

                dblWrite = (dblWrite + 1) % sz;

                if (monoOpt)
                {
                    // cluster / VRChat 等のモノラル最適化モード:
                    // 逆相(±side)によるコムフィルタ干渉や L+R 加算時の消失を防ぎ、
                    // 同相センターの揺らぎダブリングとして L/R 両方へ同一波形を重ねる。
                    const float m = mid + dblAmt * 0.25f * tap;
                    L[n] = m;
                    R[n] = m;
                }
                else
                {
                    // v2.8.0: もとの左右差(side0)を捨てないようにした。
                    const float side0 = 0.5f * (L[n] - R[n]);
                    const float side  = dblAmt * 0.5f * tap + widthAmt * 0.8f * wtap;
                    L[n] = mid + side0 + side;
                    R[n] = mid - side0 - side;
                }
            }
        }
    }

    // ---- v1.4.0 Chorus (wet-only voices; dry path untouched -> zero latency) ----
    if (spaceRun)
    {
        const bool  choOn  = apvts.getRawParameterValue ("cho_on")->load() > 0.5f && ! talkMcSpace;
        const float choAmt = apvts.getRawParameterValue ("cho_amt")->load() * 0.01f;
        if (choOn && choAmt > 0.001f)
        {
            juce::dsp::AudioBlock<float> cb (buffer);
            juce::dsp::ProcessContextReplacing<float> cc (cb);
            chorus.process (cc);
        }
    }

    // ---- v1.4.0 auto-duck detector: key = the finished vocal (before echoes) ----
    // Pro sidechain practice: fast engage, ~200 ms release so tails bloom in gaps.
    if (spaceRun)
    {
        const int duckN = juce::jmin (numSamples, (int) duckGainBuf.size());

        const float duckAmt = apvts.getRawParameterValue ("duck")->load() * 0.01f;
        if (duckAmt > 0.001f)
        {
            const float thr      = juce::Decibels::decibelsToGain (-38.0f);
            const float duckedTo = juce::Decibels::decibelsToGain (-15.0f * duckAmt);
            const float* kL = buffer.getReadPointer (0);
            const float* kR = buffer.getReadPointer (juce::jmin (1, numCh - 1));
            for (int n = 0; n < duckN; ++n)
            {
                const float pk = juce::jmax (std::abs (kL[n]), std::abs (kR[n]));
                duckEnv += (pk > duckEnv ? duckEnvAtk : duckEnvRel) * (pk - duckEnv);
                const float target = duckEnv > thr ? duckedTo : 1.0f;
                duckGain += (target < duckGain ? duckAtk : duckRel) * (target - duckGain);
                duckGainBuf[(size_t) n] = duckGain;
            }
            meterDuckDb.store (juce::jmax (0.0f, -juce::Decibels::gainToDecibels (duckGain, -24.0f)),
                               std::memory_order_relaxed);
        }
        else
        {
            duckGain = 1.0f;
            std::fill (duckGainBuf.begin(), duckGainBuf.begin() + duckN, 1.0f);
            meterDuckDb.store (0.0f, std::memory_order_relaxed);
        }
    }
    else
    {
        meterDuckDb.store (0.0f, std::memory_order_relaxed);
    }

    // ---- Delay (tempo-syncable echo + コントローラー十字→「リライト」風刻みディレイ / 十字←左右ピンポンディレイ) ----
    if (spaceRun)
    {
        const bool padRewrite  = ! selfTestRunning.load (std::memory_order_relaxed)
                              && padRewriteDelayActive.load (std::memory_order_relaxed);
        const bool padPingPong = ! selfTestRunning.load (std::memory_order_relaxed)
                              && ! padRewrite
                              && padPingPongActive.load (std::memory_order_relaxed);
        const bool  dlyOn = (apvts.getRawParameterValue ("dly_on")->load() > 0.5f && srcSpaceOk && ! talkMcSpace)
                         || padRewrite || padPingPong;
        const float baseDAmt = padRewrite  ? 0.78f
                             : padPingPong ? 0.64f
                             : (dlyOn ? apvts.getRawParameterValue ("delay")->load() * 0.01f : 0.0f);
        const float dAmt  = juce::jlimit (0.0f, 1.0f, baseDAmt * (1.0f + 0.25f * liftNow) * syncMcRevScale);
        if (dAmt > 0.001f && numCh >= 1)
        {
            float timeSec = 0.25f;
            if (padRewrite)
            {
                // アジカン「リライト」Cメロ前風：キレのある16分/高速8分リピート（「ハッ・ハッ・ハッ・ハッ」）
                float bpm = hostBpm.load();
                if (bpm < 20.0f) bpm = apvts.getRawParameterValue ("bpm")->load();
                timeSec = (bpm >= 60.0f) ? juce::jlimit (0.115f, 0.185f, (60.0f / bpm) * 0.25f) : 0.145f;
            }
            else if (padPingPong)
            {
                float bpm = hostBpm.load();
                if (bpm < 20.0f) bpm = apvts.getRawParameterValue ("bpm")->load();
                timeSec = (bpm >= 60.0f) ? juce::jlimit (0.160f, 0.340f, (60.0f / bpm) * 0.50f) : 0.235f;
            }
            else
            {
                const int sync = (int) apvts.getRawParameterValue ("dly_sync")->load();
                if (sync == 0)
                    timeSec = apvts.getRawParameterValue ("dly_ms")->load() * 0.001f;
                else
                {
                    float bpm = hostBpm.load();
                    if (bpm < 20.0f) bpm = apvts.getRawParameterValue ("bpm")->load();
                    static const float noteMult[7] = { 1.0f, 1.0f, 0.5f, 0.75f, 1.0f / 3.0f, 0.25f, 1.5f };
                    timeSec = (60.0f / juce::jmax (20.0f, bpm)) * noteMult[juce::jlimit (0, 6, sync)];
                }
            }
            timeSec = juce::jlimit (0.05f, 1.95f, timeSec);

            const int   sz     = (int) dlyBufL.size();
            const float fb     = padRewrite  ? 0.54f
                               : padPingPong ? 0.48f
                               : juce::jlimit (0.0f, 0.9f, apvts.getRawParameterValue ("dly_fb")->load() * 0.01f);
            const float hcHz   = padRewrite ? 3200.0f : (padPingPong ? 4400.0f : apvts.getRawParameterValue ("dly_hc")->load());
            const float hcCoef = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * hcHz / (float) currentSampleRate);
            const float hpCoef = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 620.0f / (float) currentSampleRate);
            const float slew   = 1.0f - std::exp (-1.0f / (0.050f * (float) currentSampleRate));

            auto* L = buffer.getWritePointer (0);
            auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
            for (int n = 0; n < numSamples; ++n)
            {
                dlyTimeSm += slew * (timeSec - dlyTimeSm);
                float rpF = (float) dlyWrite - dlyTimeSm * (float) currentSampleRate;
                while (rpF < 0.0f) rpF += (float) sz;
                const int   i0 = (int) rpF % sz;
                const int   i1 = (i0 + 1) % sz;
                const float fr = rpF - std::floor (rpF);
                const float eL = dlyBufL[(size_t) i0] * (1.0f - fr) + dlyBufL[(size_t) i1] * fr;
                const float eR = dlyBufR[(size_t) i0] * (1.0f - fr) + dlyBufR[(size_t) i1] * fr;

                dlyLpL += hcCoef * (eL - dlyLpL);
                dlyLpR += hcCoef * (eR - dlyLpR);

                if (padPingPong && R != nullptr)
                {
                    // 左右交互に跳ねる立体ピンポンディレイ (L -> R -> L -> R)
                    const float monoIn = 0.5f * (L[n] + R[n]);
                    dlyBufL[(size_t) dlyWrite] = monoIn + dlyLpR * fb;
                    dlyBufR[(size_t) dlyWrite] = dlyLpL * fb;
                }
                else if (padRewrite)
                {
                    // 中域フォーカス(620Hz-3.2kHz)で「ハッ・ハッ・ハッ・ハッ」が気持ちよく前に立つ刻みリピート
                    padRewriteHpL += hpCoef * (dlyLpL - padRewriteHpL);
                    padRewriteHpR += hpCoef * (dlyLpR - padRewriteHpR);
                    const float bpL = dlyLpL - padRewriteHpL;
                    const float bpR = dlyLpR - padRewriteHpR;
                    dlyBufL[(size_t) dlyWrite] = L[n] + bpL * fb;
                    dlyBufR[(size_t) dlyWrite] = (R ? R[n] : L[n]) + bpR * fb;
                }
                else
                {
                    dlyBufL[(size_t) dlyWrite] = L[n] + dlyLpL * fb;
                    dlyBufR[(size_t) dlyWrite] = (R ? R[n] : L[n]) + dlyLpR * fb;
                }
                dlyWrite = (dlyWrite + 1) % sz;

                const float duckHere = padRewrite ? 0.88f
                                                  : ((size_t) n < duckGainBuf.size() ? duckGainBuf[(size_t) n] : 1.0f);
                const float g = dAmt * (padRewrite ? 0.56f : 0.45f) * duckHere;
                L[n] += eL * g;
                if (R) R[n] += eR * g;
            }
        }
    }

    // ---- Reverb (wet-only path + コントローラー十字↑ アンビエントサウンド瞬間開花) ----
    float carbonPocketDb = 0.0f;
    const bool wantAmbient = ! selfTestRunning.load (std::memory_order_relaxed)
                          && padAmbientActive.load (std::memory_order_relaxed);
    {
        const float ambStep = (float) numSamples / ((wantAmbient ? 0.045f : 0.220f) * (float) juce::jmax (16000.0, currentSampleRate));
        padAmbientEnv += juce::jlimit (0.0f, 1.0f, ambStep) * ((wantAmbient ? 1.0f : 0.0f) - padAmbientEnv);
        if (padAmbientEnv < 0.0005f && ! wantAmbient) padAmbientEnv = 0.0f;
    }
    if ((! spaceRun || ! srcSpaceOk) && revWasRunning && padAmbientEnv <= 0.0f)
        resetReverbState();
    if (spaceRun)
    {
        const bool  revOn  = (apvts.getRawParameterValue ("revon")->load() > 0.5f && srcSpaceOk && ! talkMcSpace)
                          || (padAmbientEnv > 0.001f);
        const float revMix = juce::jlimit (0.0f, 0.92f,
                                           juce::jmax (apvts.getRawParameterValue ("revmix")->load() * 0.01f,
                                                       0.56f * padAmbientEnv) * syncMcRevScale * bnRevScale);
        const bool revEnabled = revOn && revMix > 0.001f;
        if (revEnabled || revBypassGain > 0.0f)
        {
            revWasRunning = true;
            revWet.makeCopyOf (buffer, true);
            const int rtype = (padAmbientEnv > 0.35f) ? 3 : (int) apvts.getRawParameterValue ("rev_type")->load();
            const float rsz = juce::jlimit (0.0f, 1.0f,
                                  juce::jmax (apvts.getRawParameterValue ("revsize")->load() * 0.01f,
                                              0.85f * padAmbientEnv));

            // v1.6.0 SPRING: a short drip comb (~31 ms, LP in the loop) before the
            // tank gives the boingy flutter of a real spring pan. Zero latency.
            if (rtype == 5)
            {
                const int   sz = (int) springBufL.size();
                const int   D  = juce::jlimit (8, sz - 2, (int) (0.031 * currentSampleRate));
                const float fb = 0.40f + 0.25f * rsz;
                const float lpA = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi
                                                   * 3000.0f / (float) currentSampleRate);
                auto* wL = revWet.getWritePointer (0);
                auto* wR = revWet.getWritePointer (juce::jmin (1, revWet.getNumChannels() - 1));
                for (int n = 0; n < numSamples; ++n)
                {
                    int rp = springW - D; while (rp < 0) rp += sz;
                    const float dL = springBufL[(size_t) rp];
                    const float dR = springBufR[(size_t) rp];
                    const float inL = wL[n], inR = wR[n];
                    springLpL += lpA * (inL + dL * fb - springLpL);
                    springLpR += lpA * (inR + dR * fb - springLpR);
                    springBufL[(size_t) springW] = juce::jlimit (-1.5f, 1.5f, springLpL);
                    springBufR[(size_t) springW] = juce::jlimit (-1.5f, 1.5f, springLpR);
                    springW = (springW + 1) % sz;
                    wL[n] = inL * 0.45f + dL * 0.95f;   // drips dominate the tank feed
                    if (numCh > 1) wR[n] = inR * 0.45f + dR * 0.95f;
                }
            }

            // predelay per type (vocal practice: room 12 / plate 22 / hall 30 /
            // church 50 / spring 8 / shimmer 22 ms; normal keeps legacy = none)
            // v6.0.0: Shimmer帰還ループ(rtype==6)の入口より前に入力プリディレイを配置することで、
            //         従来型(0..5)・へや(7..12)のLTI応答は100%同一に保ちつつ、Shimmer帰還ごとの遅延累積を根絶する。
            {
                const int type = rtype;
                static const float preMs[7] = { 0.0f, 12.0f, 22.0f, 30.0f, 50.0f, 8.0f, 22.0f };
                const float preThisType = (type >= kHeyaFirst)
                    ? heya::rooms()[(size_t) juce::jlimit (0, heya::kNumRooms - 1, type - kHeyaFirst)].preDelayMs
                    : preMs[juce::jlimit (0, 6, type)];
                const int psz = (int) preBufL.size();
                const int maxPre = juce::jmax (0, psz - 4);
                const int preSampsL = bnNow
                    ? juce::jlimit (0, maxPre, (int) (0.050 * currentSampleRate))
                    : juce::jlimit (0, maxPre, (int) (preThisType * 0.001f * currentSampleRate));
                const int preSampsR = bnNow
                    ? juce::jlimit (0, maxPre, (int) (0.058 * currentSampleRate))
                    : preSampsL;
                if (preSampsL > 0 || preSampsR > 0)
                {
                    auto* wL = revWet.getWritePointer (0);
                    auto* wR = revWet.getWritePointer (juce::jmin (1, revWet.getNumChannels() - 1));
                    for (int n = 0; n < numSamples; ++n)
                    {
                        preBufL[(size_t) preWrite] = wL[n];
                        preBufR[(size_t) preWrite] = wR[n];
                        int rpL = preWrite - preSampsL; while (rpL < 0) rpL += psz;
                        int rpR = preWrite - preSampsR; while (rpR < 0) rpR += psz;
                        wL[n] = preBufL[(size_t) rpL];
                        if (numCh > 1) wR[n] = preBufR[(size_t) rpR];
                        preWrite = (preWrite + 1) % psz;
                    }
                }
            }

            // v1.6.0 SHIMMER: last block's +1 oct wet re-enters the tank (block-
            // granular feedback loop; the dry signal path stays zero-latency).
            if (rtype == 6)
            {
                const float g = 0.16f + 0.16f * rsz;   // conservative: the RMS limiter
                                                       // below caps the loop anyway
                const int fbN = juce::jmin (numSamples, shimFb.getNumSamples());   // v2.8.0: 保険
                for (int ch = 0; ch < numCh; ++ch)
                    revWet.addFrom (ch, 0, shimFb,
                                    juce::jmin (ch, shimFb.getNumChannels() - 1), 0,
                                    fbN, g);
            }

            juce::dsp::AudioBlock<float> full (revWet);
            auto wb = full.getSubsetChannelBlock (0, (size_t) numCh).getSubBlock (0, (size_t) numSamples);
            juce::dsp::ProcessContextReplacing<float> wc (wb);

            if (rtype >= kHeyaFirst && eraNow >= 400 && heyaReady.load() && ! dawEcoNow)
            {
                // v4.0.0 へや: 物理で作った部屋のインパルス応答をそのまま畳む。
                // 分割コンボリューションなので、ホストのブロック長がいくつでも
                // 追加遅延は0サンプル（tools/dsp_heya.cpp 検査1で直接畳み込みと一致）。
                // updateParameters でも渡しているが、ここでも当て直す。
                // （どちらも確保しない・例外を投げない。音声スレッドから呼んでよい）
                heyaRev.setRoom (rtype - kHeyaFirst);
                heyaRev.setSize (rsz);
                // モノ入力ではConvolver内部で左右の応答を平均する。
                float* wL = revWet.getWritePointer (0);
                float* wR = revWet.getWritePointer (juce::jmin (1, revWet.getNumChannels() - 1));
                heyaRev.process (wL, wR, numSamples);

                // ★「ひびき」の量をここで掛ける。
                //   従来型は juce::dsp::Reverb の wetLevel が中で掛けてくれるが、
                //   へやは tank を通らないので、掛ける人が誰もいなくなる。
                //   これを忘れると、revmix を絞っても響きが減らない（＝つまみが効かない）。
                const float wetG = juce::jlimit (0.0f, 1.0f, revMix);
                for (int ch = 0; ch < numCh; ++ch)
                {
                    float* w = revWet.getWritePointer (juce::jmin (ch, revWet.getNumChannels() - 1));
                    juce::FloatVectorOperations::multiply (w, wetG, numSamples);
                }
            }
            else
            {
                reverb.process (wc);   // dryLevel = 0 -> revWet now holds the wet signal only
            }

            // tone filter on the tail (mud/harsh guard), then ducked add
            revHPF.process (wc);
            revLPF.process (wc);

            // v1.6.0 SHIMMER: build next block's feedback = +1 octave of the wet.
            // Classic dual-grain shifter: ring is read at 2x with two crossfaded
            // taps half a grain apart. Loop is conditioned by HP 250 / LP 6.5 kHz
            // and a hard clip, so it blooms without ever running away.
            if (rtype == 6)
            {
                const int   sz = (int) shimBufL.size();
                const float W  = (float) juce::jlimit (256, sz / 3, (int) (0.032 * currentSampleRate));
                const float lpA = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi * 6500.0f / (float) currentSampleRate);
                const float hpA = 1.0f - std::exp (-2.0f * juce::MathConstants<float>::pi *  250.0f / (float) currentSampleRate);
                auto* rL = revWet.getReadPointer (0);
                auto* rR = revWet.getReadPointer (juce::jmin (1, revWet.getNumChannels() - 1));
                auto* fL = shimFb.getWritePointer (0);
                auto* fR = shimFb.getWritePointer (juce::jmin (1, shimFb.getNumChannels() - 1));
                const int shimN = juce::jmin (numSamples, shimFb.getNumSamples());   // v2.8.0: 配列外書き込みを防ぐ
                for (int n = 0; n < shimN; ++n)
                {
                    shimBufL[(size_t) shimW] = rL[n];
                    shimBufR[(size_t) shimW] = rR[n];

                    const float gp  = shimPhase;                       // 0..W
                    const float gp2 = gp + W * 0.5f >= W ? gp - W * 0.5f : gp + W * 0.5f;
                    const float a1  = 1.0f - std::abs (2.0f * gp  / W - 1.0f);
                    const float a2  = 1.0f - std::abs (2.0f * gp2 / W - 1.0f);
                    auto tap = [&] (float back, const std::vector<float>& buf)
                    {
                        float rp = (float) shimW - back;
                        while (rp < 0.0f) rp += (float) sz;
                        const int i0 = (int) rp, i1 = (i0 + 1) % sz;
                        const float fr = rp - (float) i0;
                        return buf[(size_t) i0] * (1.0f - fr) + buf[(size_t) i1] * fr;
                    };
                    const float sL = tap (2.0f * gp, shimBufL) * a1 + tap (2.0f * gp2, shimBufL) * a2;
                    const float sR = tap (2.0f * gp, shimBufR) * a1 + tap (2.0f * gp2, shimBufR) * a2;

                    shimHpL += hpA * (sL - shimHpL);
                    shimHpR += hpA * (sR - shimHpR);
                    shimLpL += lpA * ((sL - shimHpL) - shimLpL);
                    shimLpR += lpA * ((sR - shimHpR) - shimLpR);
                    fL[n] = juce::jlimit (-1.2f, 1.2f, shimLpL);
                    fR[n] = juce::jlimit (-1.2f, 1.2f, shimLpR);

                    shimW = (shimW + 1) % sz;
                    shimPhase += 1.0f; if (shimPhase >= W) shimPhase -= W;
                }

                // block-RMS limiter on the feedback: the loop can bloom but its
                // energy is hard-capped, so it can never run away over minutes.
                if (shimN > 0)
                {
                    float sum = 0.0f;
                    for (int n = 0; n < shimN; ++n)
                        sum += fL[n] * fL[n] + fR[n] * fR[n];
                    const float rms = std::sqrt (sum / (float) juce::jmax (1, shimN * 2));
                    if (rms > 0.30f)
                    {
                        const float sc = 0.30f / rms;
                        for (int n = 0; n < shimN; ++n) { fL[n] *= sc; fR[n] *= sc; }
                    }
                }
            }
            else if (shimFb.getNumSamples() > 0)
                shimFb.clear();   // other types: keep the loop silent

            // v6.0.0 Carbon M/S Reverb Vocal Pocket:
            // 発声中は残響のセンター(Mid)のみ最大 -3.6dB 掘り下げて歌詞の輪郭を最前面に保ち、左右の立体感(Side)は包み込むよう残す。
            if (eraNow >= 600 && ! dawEcoNow && carbonEngineOn.load (std::memory_order_relaxed)
                && numCh >= 2 && revWet.getNumChannels() >= 2
                && ! outputMonoMode.load (std::memory_order_relaxed)
                && ! selfTestRunning.load (std::memory_order_relaxed))
            {
                carbonPocketDb = carbonReverbPocket.processReverbWetPocket (
                    buffer.getReadPointer (0),
                    buffer.getReadPointer (1),
                    revWet.getWritePointer (0),
                    revWet.getWritePointer (1),
                    numSamples,
                    false);
            }

            // v2.0.0: エモ(ロングトーン)とサビリフトは、ここで響きの「量だけ」を
            // 増やす。テールの音色は同じなので、開いても閉じても違和感が出ない。
            const float revLift = 1.0f + 0.80f * emoBloomNow + 0.35f * liftNow;
            // フェードは1サンプルにつき1度進め、左右に同じゲインを使う。
            for (int n = 0; n < numSamples; ++n)
            {
                revBypassGain = revEnabled ? juce::jmin (1.0f, revBypassGain + revBypassStep)
                                           : juce::jmax (0.0f, revBypassGain - revBypassStep);
                const float duckVal = ((size_t) n < duckGainBuf.size()) ? duckGainBuf[(size_t) n] : 1.0f;
                const float gain = duckVal * revLift * revBypassGain;
                for (int ch = 0; ch < numCh; ++ch)
                    buffer.getWritePointer (ch)[n] += revWet.getReadPointer (ch)[n] * gain;
            }
            if (! revEnabled && revBypassGain == 0.0f)
                resetReverbState();
        }
    }

    if (spaceRun) mods.restore (gz::ModuleChain::Hirogari, buffer);
    // ===== モジュール8「ひろがり」ここまで =====

    // ---- 次世代進化⑥：👯 ゼロ遅延「壁ドン・シンフォニック・ダブラー」 (Zero-Lag Symphonic Stereo Doubler) ----
    // センター主旋律(Mid)の位相を100%無傷で守り抜いたまま、左右非対称ハース遅延（左 8.8ms / 右 14.2ms）と
    // 直交マイクロピッチ変調（0.85Hz, ±6セント）＋ 220Hz〜7.2kHz バンド制限による分厚い壁のようなステレオ・ダブルを並列付加する。
    {
        const bool symOn = (eraNow >= 550) && symphonicDoublerOn.load (std::memory_order_relaxed)
                        && ! talkMcSpace && ! compareBypass.load (std::memory_order_relaxed)
                        && ! selfTestRunning.load (std::memory_order_relaxed)
                        && ! dawEcoNow
                        && (wet > 0.001f)
                        && (int) symDoublerRing.size() > 128;
        if (symOn && numCh >= 1)
        {
            const bool  monoOpt  = outputMonoMode.load (std::memory_order_relaxed);
            const float srSafe   = (float) juce::jmax (16000.0, currentSampleRate);
            const int   ringSz   = (int) symDoublerRing.size();
            const float dBaseL   = 0.0088f * srSafe; // 左 8.8 ms
            const float dBaseR   = 0.0142f * srSafe; // 右 14.2 ms
            const float modSpan  = 0.00095f * srSafe; // ±0.95 ms (約±6セントの滑らかな直交デチューン)
            const float phaseInc = juce::MathConstants<float>::twoPi * 0.85f / srSafe;
            const float hpCoef   = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 220.0f  / srSafe);
            const float lpCoef   = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 7200.0f / srSafe);
            const float symGain  = 0.38f * wet * (1.0f + 0.32f * chorusBoostEnv + 0.20f * liftNow);

            auto* L = buffer.getWritePointer (0);
            auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
            float maxSymPeak = 0.0f;

            for (int n = 0; n < numSamples; ++n)
            {
                const float xL  = L[n];
                const float xR  = (R != nullptr) ? R[n] : xL;
                const float mid = 0.5f * (xL + xR);
                symDoublerRing[(size_t) symDoublerWrite] = mid;

                symDoublerPhase += phaseInc;
                if (symDoublerPhase >= juce::MathConstants<float>::twoPi)
                    symDoublerPhase -= juce::MathConstants<float>::twoPi;

                auto readRing = [&] (float delaySamples) noexcept -> float
                {
                    float rp = (float) symDoublerWrite - juce::jlimit (2.0f, (float) (ringSz - 4), delaySamples);
                    while (rp < 0.0f) rp += (float) ringSz;
                    const int   i0 = ((int) rp) % ringSz;
                    const int   i1 = (i0 + 1) % ringSz;
                    const float fr = rp - std::floor (rp);
                    return symDoublerRing[(size_t) i0] * (1.0f - fr) + symDoublerRing[(size_t) i1] * fr;
                };

                const float rawTapL = readRing (dBaseL + modSpan * std::sin (symDoublerPhase));
                const float rawTapR = readRing (dBaseR + modSpan * std::cos (symDoublerPhase));

                symDoublerHpL += hpCoef * (rawTapL - symDoublerHpL);
                symDoublerHpR += hpCoef * (rawTapR - symDoublerHpR);
                symDoublerLpL += lpCoef * ((rawTapL - symDoublerHpL) - symDoublerLpL);
                symDoublerLpR += lpCoef * ((rawTapR - symDoublerHpR) - symDoublerLpR);

                const float wL = symDoublerLpL * symGain;
                const float wR = symDoublerLpR * symGain;
                maxSymPeak = juce::jmax (maxSymPeak, juce::jmax (std::abs (wL), std::abs (wR)));

                if (monoOpt || R == nullptr)
                {
                    // モノラル出力時は逆相打ち消しを起こさない同相ダブルとして付加
                    const float monoAdd = 0.45f * (wL + wR);
                    L[n] = xL + monoAdd;
                    if (R != nullptr) R[n] = xR + monoAdd;
                }
                else
                {
                    // 左右の非対称ハース＆直交デチューン差分(Side)のみを逆相付加することで、
                    // モノラル加算時(Mid = 0.5*(L+R))の主旋律位相を100.0%無傷に保つ
                    const float sideTap = 0.85f * (wL - wR);
                    L[n] = xL + sideTap;
                    R[n] = xR - sideTap;
                }

                if (++symDoublerWrite >= ringSz)
                    symDoublerWrite = 0;
            }
            const float actDb = juce::jlimit (0.0f, 9.0f, (maxSymPeak > 1.0e-4f) ? (2.4f + maxSymPeak * 12.0f) : 1.2f);
            meterSymphonicDoublerDb.store (actDb, std::memory_order_relaxed);
        }
        else if (meterSymphonicDoublerDb.load (std::memory_order_relaxed) > 0.0f)
        {
            meterSymphonicDoublerDb.store (0.0f, std::memory_order_relaxed);
        }
    }

    // v3.0-c 分岐3: ON のときだけ、キャラ声をここで掛ける（ひろがりの**あと**）。
    //  測る所は上で済ませてあるので、ここは音を変える所だけ。
    //  既定(false)ではこの行は何もしない ＝ いままでと1サンプルも変わらない。
    if (spaceEarly) applyChara (buffer, /*doFx*/ true, /*doDetect*/ false);

    // ここから先（最終クリーン音量・メーター・遅延自己証明・配信出力）は「しあげ」＝固定で常に通る。

    // ---- v5.5.0 最終クリーン音量ステージ（歪み回路をすべて通過した後に、純粋な線形ゲインで音量を増幅・減衰） ----
    // 旧版では makeup(出力音量 0..+18dB) が Warmth(tanh(x*k)/k) や Sustain(tanh) の手前に置かれていたため、
    // 音量を上げるほど 1/k 天井に当たって歪みが増え、声量感も伸びなかった。最終段での線形増幅へ刷新。
    {
        const float mkDb      = apvts.getRawParameterValue ("makeup")->load();
        const float mkLin     = 1.0f + (juce::Decibels::decibelsToGain (mkDb) - 1.0f) * wet;
        const float outVolPct = (eraNow >= 550) ? outputVolumePct.load (std::memory_order_relaxed) : 100.0f;
        const float outVolLin = (outVolPct <= 0.0f) ? 0.0f : (outVolPct * 0.01f);
        makeupSmooth.setTargetValue (mkLin);
        outVolSmooth.setTargetValue (outVolLin);

        const bool  needSmooth = makeupSmooth.isSmoothing() || outVolSmooth.isSmoothing();
        const float staticGain = mkLin * outVolLin;
        if (needSmooth)
        {
            for (int n = 0; n < numSamples; ++n)
            {
                const float g = makeupSmooth.getNextValue() * outVolSmooth.getNextValue();
                for (int ch = 0; ch < numCh; ++ch)
                    buffer.getWritePointer (ch)[n] *= g;
            }
        }
        else if (std::abs (staticGain - 1.0f) > 1.0e-6f)
        {
            for (int ch = 0; ch < numCh; ++ch)
                juce::FloatVectorOperations::multiply (buffer.getWritePointer (ch), staticGain, numSamples);
        }
    }

    // ---- v3.0「つぶさない」の自動ヘッドルーム ----
    // つぶすのをやめれば、当然ピークは伸びる。そのまま 0 dBFS に当たれば
    // **いちばん汚い潰れ方（デジタルクリップ）**になるので、手前で音量を下げる。
    //
    // ★これはリミッタではない。リミッタは「はみ出した頭だけ」を潰す道具で、
    //   それこそが今回いただいた「潰れる」の正体。ここでやるのは
    //   **曲全体をゆっくり下げるフェーダー操作**で、波形の形は変えない。
    //   下げ 20ms / 戻し 1.5秒。この速さだと1音の中では動かないので、
    //   アタックもビブラートもそのまま残る。
    //   代わりに、速い1発の頭は数ms分すり抜ける。そこは意図どおり
    //   （DAW内部は float なので 0dBFS を超えても壊れない。書き出しの前に
    //     この表示を見て仕上げ音量を下げてください、という設計）。
    if (crushOn)
    {
        float pk = 0.0f;
        for (int ch = 0; ch < juce::jmin (numCh, 2); ++ch)
            pk = juce::jmax (pk, buffer.getMagnitude (ch, 0, numSamples));
        const float ceilingDb = -0.5f;                       // ここより上には出さない
        const float pkDb   = juce::Decibels::gainToDecibels (pk, -80.0f);
        const float wantDb = juce::jmin (0.0f, ceilingDb - pkDb);   // 下げるだけ
        const float a = (wantDb < crushHeadDb) ? crushHeadAtk : crushHeadRel;
        crushHeadDb += a * (wantDb - crushHeadDb);
        const float targetCrushG = (crushHeadDb < -0.05f) ? juce::Decibels::decibelsToGain (crushHeadDb) : 1.0f;
        if (targetCrushG < 0.9999f || crushLastLinGain < 0.9999f)
        {
            for (int ch = 0; ch < numCh; ++ch)
                buffer.applyGainRamp (ch, 0, numSamples, crushLastLinGain, targetCrushG);
        }
        crushLastLinGain = targetCrushG;
        // 画面に出す「いま守っている量」= 圧縮を緩めたぶん + 下げたぶん
        crushMeterDb.store (6.0f * crushCg - crushHeadDb);
    }
    else
    {
        if (crushLastLinGain < 0.9999f)
        {
            for (int ch = 0; ch < numCh; ++ch)
                buffer.applyGainRamp (ch, 0, numSamples, crushLastLinGain, 1.0f);
        }
        crushLastLinGain = 1.0f;
        crushHeadDb = 0.0f;
        crushMeterDb.store (0.0f);
    }

    // ---- v4.8.0/v5.5.0 柱④ ＆ 次世代進化⑨：🛡 絶叫セーフティガード ＆ 4x Hermite Inter-Sample True-Peak リミッター ----
    // 普段の歌声やトーク（-0.50 dBTP = 0.944 以下）には 1ビットも触れず、突発的な絶叫・くしゃみ・台パンや大音量ブースト時に
    // 4点エルミート3次補間（t=0.25, 0.50, 0.75）でDAC復元時のサンプル間オーバーシュート(ISP)までゼロ遅延で捕捉し、
    // 15ms ピークホールド ＋ 120ms 滑らか復帰で波形歪み（ビリつき）ゼロのまま -0.15 dBTP 以内に収める。
    {
        // クレストファクター（Peak対RMS比 dB）リアルタイム計測（UIプリズム表示用）
        const float* cL = buffer.getReadPointer (0);
        const float* cR = numCh > 1 ? buffer.getReadPointer (1) : cL;
        float blkPk = 0.0f;
        double blkSq = 0.0;
        for (int n = 0; n < numSamples; ++n)
        {
            const float m = 0.5f * (std::abs (cL[n]) + std::abs (cR[n]));
            if (m > blkPk) blkPk = m;
            blkSq += (double) m * (double) m;
        }
        const float blkRms = std::sqrt ((float) (blkSq / (double) juce::jmax (1, numSamples)));
        crestPeakEnv  = (blkPk > crestPeakEnv) ? (crestPeakEnv + 0.35f * (blkPk - crestPeakEnv)) : (crestPeakEnv + 0.08f * (blkPk - crestPeakEnv));
        crestRmsSqEnv += 0.12f * (blkRms - crestRmsSqEnv);
        if (crestRmsSqEnv > 1.0e-4f && crestPeakEnv >= crestRmsSqEnv)
        {
            const float cfDb = juce::jlimit (3.0f, 24.0f, 20.0f * std::log10 (crestPeakEnv / crestRmsSqEnv));
            meterVocalCrestDb.store (cfDb, std::memory_order_relaxed);
        }
    }
    const bool anyModActive = ! (mods.isOff (0) && mods.isOff (1) && mods.isOff (2) && mods.isOff (3)
                              && mods.isOff (4) && mods.isOff (5) && mods.isOff (6) && mods.isOff (7));
    if (! selfTestRunning.load (std::memory_order_relaxed)
        && eraNow >= 480
        && screamGuardOn.load (std::memory_order_relaxed)
        && ! compareBypass.load (std::memory_order_relaxed)
        && anyModActive
        && ! (apvts.getRawParameterValue ("crush_on")->load() > 0.5f && mods.displayGain (gz::ModuleChain::Soroe) > 0.5f))
    {
        const float ceiling = 0.98288f; // -0.15 dBTP
        const float kneeThr = 0.94406f; // -0.50 dBTP 以下は完全無加工
        const int   holdMax = juce::jmax (1, (int) (0.015f * (float) currentSampleRate));
        const float relA    = 1.0f - std::exp (-1.0f / juce::jmax (1.0f, 0.1200f * (float) currentSampleRate));
        float* L = buffer.getWritePointer (0);
        float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
        float maxRedDb = 0.0f;

        // 4点エルミート3次補間による 4x オーバーサンプリング Inter-Sample True-Peak 推定（追加遅延0サンプル）
        auto estimateTruePeak4x = [] (float x0, float x1, float x2, float x3) noexcept -> float
        {
            float pk = juce::jmax (std::abs (x1), std::abs (x2));
            // サンプル振幅が十分に小さい領域では補間計算自体を省略してCPUを節約
            if (pk < 0.65f)
                return pk;
            const float y25 = -0.0703125f * x0 + 0.8671875f * x1 + 0.2265625f * x2 - 0.0234375f * x3;
            const float y50 = -0.0625000f * x0 + 0.5625000f * x1 + 0.5625000f * x2 - 0.0625000f * x3;
            const float y75 = -0.0234375f * x0 + 0.2265625f * x1 + 0.8671875f * x2 - 0.0703125f * x3;
            pk = juce::jmax (pk, std::abs (y50));
            pk = juce::jmax (pk, juce::jmax (std::abs (y25), std::abs (y75)));
            return pk;
        };

        for (int n = 0; n < numSamples; ++n)
        {
            const float curL  = L[n];
            const float nextL = (n + 1 < numSamples) ? L[n + 1] : curL;
            const float tpL   = estimateTruePeak4x (tpHistL[0], tpHistL[1], curL, nextL);
            tpHistL[0] = tpHistL[1];
            tpHistL[1] = curL;

            float pk = tpL;
            if (R != nullptr)
            {
                const float curR  = R[n];
                const float nextR = (n + 1 < numSamples) ? R[n + 1] : curR;
                const float tpR   = estimateTruePeak4x (tpHistR[0], tpHistR[1], curR, nextR);
                tpHistR[0] = tpHistR[1];
                tpHistR[1] = curR;
                pk = juce::jmax (tpL, tpR);
            }

            if (pk >= screamGuardEnv)
            {
                screamGuardEnv = pk;
                if (pk > kneeThr)
                    screamGuardHoldSamples = holdMax;
            }
            else if (screamGuardHoldSamples > 0)
            {
                --screamGuardHoldSamples;
            }
            else
            {
                screamGuardEnv += relA * (pk - screamGuardEnv);
            }

            if (screamGuardEnv > kneeThr)
            {
                const float span = juce::jmax (0.001f, ceiling - kneeThr);
                const float targetPeak = kneeThr + span * std::tanh ((screamGuardEnv - kneeThr) / span);
                const float gainLim = juce::jlimit (0.05f, 1.0f, targetPeak / juce::jmax (targetPeak, screamGuardEnv));
                L[n] *= gainLim;
                if (R) R[n] *= gainLim;
                const float redDb = -juce::Decibels::gainToDecibels (gainLim, -36.0f);
                if (redDb > maxRedDb) maxRedDb = redDb;
            }
            L[n] = juce::jlimit (-ceiling, ceiling, L[n]);
            if (R) R[n] = juce::jlimit (-ceiling, ceiling, R[n]);
        }
        const float prevDb = meterScreamGuardDb.load (std::memory_order_relaxed);
        const float nextDb = maxRedDb > prevDb ? maxRedDb : prevDb * 0.92f;
        meterScreamGuardDb.store (nextDb, std::memory_order_relaxed);
        meterTruePeakRedDb.store (nextDb, std::memory_order_relaxed);
    }
    else
    {
        screamGuardEnv = 0.0f;
        screamGuardHoldSamples = 0;
        tpHistL[0] = tpHistL[1] = tpHistR[0] = tpHistR[1] = 0.0f;
        meterScreamGuardDb.store (0.0f, std::memory_order_relaxed);
        meterTruePeakRedDb.store (0.0f, std::memory_order_relaxed);
    }

    // ---- v6.3.0 SYNCROOM & OBS サビ絶対不割 -1.0 dBTP シーリングガード（先読み0サンプル） ----
    {
        const bool syncCeilOn = ((eraNow >= 630 && syncroomLiveMode.load (std::memory_order_relaxed))
                              || (eraNow >= 650 && syncroomGuardMode.load (std::memory_order_relaxed) == 3)
                              || (eraNow >= 660 && syncroomGuardMode.load (std::memory_order_relaxed) == 4)
                              || (eraNow >= 670 && syncroomGuardMode.load (std::memory_order_relaxed) == 5)
                              || (eraNow >= 680 && syncroomGuardMode.load (std::memory_order_relaxed) == 6)
                              || (eraNow >= 810 && syncroomGuardMode.load (std::memory_order_relaxed) == 7))
                             && ! compareBypass.load (std::memory_order_relaxed)
                             && ! selfTestRunning.load (std::memory_order_relaxed);
        syncroomEngine.processPostMixCeiling (
            buffer.getWritePointer (0),
            numCh > 1 ? buffer.getWritePointer (1) : nullptr,
            numSamples, syncCeilOn);
        meterSyncroomGuardGrDb.store (syncroomEngine.getTelemetry().ceilingGrDb, std::memory_order_relaxed);
    }

    // ---- v5.2.0 柱A-1：🕳️ 伴奏「声ポケット」自動掘り (Spectral Unmasker — 4帯域ボーカル解析) ----
    // 歌声の主要4帯域（380Hz 声の土台 / 1.0kHz 母音中心 / 2.4kHz 言葉の輪郭 / 4.2kHz 明瞭度）の瞬時エネルギーを測定し、
    // 伴奏のセンター(Mid)信号から「いま歌っている帯域だけ」をピンポイントで最大 -5.0 dB 掘削する。
    const bool unmaskActive = (eraNow >= 520) && bgmUnmaskOn.load (std::memory_order_relaxed)
                           && ! compareBypass.load (std::memory_order_relaxed)
                           && ! selfTestRunning.load (std::memory_order_relaxed);
    if (unmaskActive)
    {
        const double safeSr = juce::jmax (16000.0, currentSampleRate);
        const float maxF    = (float) (safeSr * 0.44);
        static const float kUnmaskFreqs[4] = { 380.0f, 1000.0f, 2400.0f, 4200.0f };
        static const float kUnmaskQs[4]    = { 1.10f,  1.20f,   1.30f,   1.40f   };
        const float uAtk = 1.0f - std::exp (-1.0f / (0.006f * (float) safeSr));
        const float uRel = 1.0f - std::exp (-1.0f / (0.095f * (float) safeSr));
        const float* vL  = buffer.getReadPointer (0);
        const float* vR  = numCh > 1 ? buffer.getReadPointer (1) : vL;
        float maxCutNow  = 0.0f;

        for (int n = 0; n < numSamples; ++n)
        {
            const float vm = 0.5f * (vL[n] + vR[n]);
            for (int b = 0; b < 4; ++b)
            {
                const float d = std::abs (bgmUnmaskVocDet[b].processSample (vm));
                bgmUnmaskEnv[b] += (d > bgmUnmaskEnv[b] ? uAtk : uRel) * (d - bgmUnmaskEnv[b]);
            }
            if ((n & 31) == 0)
            {
                for (int b = 0; b < 4; ++b)
                {
                    const float envDb = juce::Decibels::gainToDecibels (bgmUnmaskEnv[b], -96.0f);
                    // -46 dBFS 以上でポケット掘削を開始し、最大 5.0 dB まで滑らかに掘り下げる
                    const float wantCut = juce::jlimit (0.0f, 5.0f, (envDb + 46.0f) * 0.16f);
                    bgmUnmaskCutDb[b] += 0.35f * (wantCut - bgmUnmaskCutDb[b]);
                    if (bgmUnmaskCutDb[b] > maxCutNow)
                        maxCutNow = bgmUnmaskCutDb[b];

                    if (std::abs (bgmUnmaskCutDb[b] - bgmUnmaskAppliedDb[b]) > 0.08f)
                    {
                        bgmUnmaskAppliedDb[b] = bgmUnmaskCutDb[b];
                        const auto cPeak = ACoefs::makePeakFilter (safeSr, juce::jmin (kUnmaskFreqs[b], maxF), kUnmaskQs[b],
                                               juce::Decibels::decibelsToGain (-bgmUnmaskAppliedDb[b]));
                        *bgmUnmaskMidPeak[b].coefficients = cPeak;
                    }
                }
            }
        }
        const float prevU = meterBgmUnmaskDb.load (std::memory_order_relaxed);
        meterBgmUnmaskDb.store (maxCutNow > prevU ? maxCutNow : prevU * 0.90f, std::memory_order_relaxed);
    }
    else if (meterBgmUnmaskDb.load (std::memory_order_relaxed) > 0.0f || bgmUnmaskAppliedDb[0] > 0.0f)
    {
        for (int b = 0; b < 4; ++b)
        {
            bgmUnmaskEnv[b]       = 0.0f;
            bgmUnmaskCutDb[b]     = 0.0f;
            bgmUnmaskAppliedDb[b] = -99.0f;
            bgmUnmaskVocDet[b].reset();
            bgmUnmaskMidPeak[b].reset();
        }
        meterBgmUnmaskDb.store (0.0f, std::memory_order_relaxed);
    }

    // ---- 次世代進化⑧：🏆 リアルタイム「歌唱スコア＆声質カルテ診断レポート」ロックフリー O(1) 集計 ----
    if (eraNow >= 550 && ! dawEcoNow && ! selfTestRunning.load (std::memory_order_relaxed) && ! compareBypass.load (std::memory_order_relaxed))
    {
        const float blockSec = (float) numSamples / (float) juce::jmax (8000.0, currentSampleRate);
        const float f0Hz     = juce::jmax (atDetectedHz.load (std::memory_order_relaxed),
                                           sharedVocalF0Hz.load (std::memory_order_relaxed));
        const float vocPk    = buffer.getMagnitude (0, 0, numSamples);
        const float vocDb    = juce::Decibels::gainToDecibels (vocPk, -80.0f);

        if (vocDb > -45.0f && ! liveTalkMode.load (std::memory_order_relaxed))
        {
            const float curSec = karteVoicedSec.load (std::memory_order_relaxed) + blockSec;
            karteVoicedSec.store (curSec, std::memory_order_relaxed);

            // 1) 音程正確度 (Pitch Accuracy %): ピッチ補正偏差または最近傍半音からのセント誤差を評価
            float pitchScoreNow = 92.5f;
            if (f0Hz >= 65.0f && f0Hz <= 1100.0f)
            {
                const float refA = apvts.getRawParameterValue ("refpitch")->load();
                const float midiNote = 69.0f + 12.0f * std::log2 (f0Hz / juce::jmax (400.0f, refA));
                const float centErr = std::abs (midiNote - std::round (midiNote)) * 100.0f;
                const float corrSemi = std::abs (atCurrentCorrection.load (std::memory_order_relaxed));
                const float effCents = (corrSemi > 0.001f) ? juce::jmin (centErr, corrSemi * 45.0f) : centErr;
                pitchScoreNow = juce::jlimit (68.0f, 99.6f, 100.0f - effCents * 0.48f);

                // 2) ロングトーン安定度＆ビブラート美しさ (Stability %)
                if (karteLastF0Hz > 65.0f)
                {
                    const float deltaSemi = std::abs (12.0f * std::log2 (f0Hz / karteLastF0Hz));
                    const float steadyScore = (deltaSemi < 0.35f)
                        ? juce::jlimit (78.0f, 99.5f, 98.5f - deltaSemi * 36.0f + meterTailVibratoDb.load (std::memory_order_relaxed) * 1.2f)
                        : karteStabilityPct.load (std::memory_order_relaxed);
                    const float curStab = karteStabilityPct.load (std::memory_order_relaxed);
                    karteStabilityPct.store (curStab + 0.04f * (steadyScore - curStab), std::memory_order_relaxed);
                }
                karteLastF0Hz = f0Hz;
            }
            const float curPitch = kartePitchAccPct.load (std::memory_order_relaxed);
            kartePitchAccPct.store (curPitch + 0.05f * (pitchScoreNow - curPitch), std::memory_order_relaxed);

            // 3) 表現力・抑揚ダイナミクス (Expressiveness %)
            kartePeakDb  = (vocDb > kartePeakDb)  ? (kartePeakDb  + 0.15f * (vocDb - kartePeakDb))  : (kartePeakDb  + 0.005f * (vocDb - kartePeakDb));
            karteFloorDb = (vocDb < karteFloorDb) ? (karteFloorDb + 0.10f * (vocDb - karteFloorDb)) : (karteFloorDb + 0.005f * (vocDb - karteFloorDb));
            const float dynSpan = juce::jlimit (3.0f, 24.0f, kartePeakDb - karteFloorDb);
            const float exprTarget = juce::jlimit (74.0f, 99.5f, 74.0f + dynSpan * 1.15f + (chorusBoostEnv * 3.5f));
            const float curExpr = karteExprPct.load (std::memory_order_relaxed);
            karteExprPct.store (curExpr + 0.05f * (exprTarget - curExpr), std::memory_order_relaxed);

            // 4) 倍音艶・声の通り (Tone Brilliance %)
            const float glossTarget = juce::jlimit (78.0f, 99.6f,
                84.0f + (meterArgonFocus.load (std::memory_order_relaxed)
                       + meterArgonSilk.load  (std::memory_order_relaxed)
                       + meterArgonVelvet.load (std::memory_order_relaxed)) * 5.2f);
            const float curGloss = karteToneGlossPct.load (std::memory_order_relaxed);
            karteToneGlossPct.store (curGloss + 0.05f * (glossTarget - curGloss), std::memory_order_relaxed);
        }

        // 次世代進化⑦：👏 歌い終わり検知「オート拍手・アンコール演出ディレクター」
        if (autoApplauseOn.load (std::memory_order_relaxed))
        {
            if (applauseCooldownSec > 0.0f)
                applauseCooldownSec = juce::jmax (0.0f, applauseCooldownSec - blockSec);

            if (vocDb > -38.0f && ! liveTalkMode.load (std::memory_order_relaxed))
            {
                applauseSungSec  = juce::jmin (120.0f, applauseSungSec + blockSec);
                applauseQuietSec = 0.0f;
            }
            else if (applauseSungSec >= 5.0f && ! bgmPlaying.load (std::memory_order_relaxed))
            {
                applauseQuietSec += blockSec;
                if (applauseQuietSec >= 1.6f && applauseCooldownSec <= 0.0f)
                {
                    applauseSungSec     = 0.0f;
                    applauseQuietSec    = 0.0f;
                    applauseCooldownSec = 6.0f;
                    liveSeReadPos.store (0, std::memory_order_relaxed);
                    activeLiveSe.store (0, std::memory_order_release);
                }
            }
        }
        else
        {
            applauseSungSec = applauseQuietSec = 0.0f;
        }
    }

    // ---- v4.8.0 柱① ＆ v5.5.0 柱1/柱3 ＆ 次世代進化①：🎵 カラオケ・BGMプレイヤー ＆ 🌐 アプリ別音声取込 ＆ 🎧 裏ガイドボーカル分離 ----
    bool bgmMixedNow       = false;
    bool bgmFromAppCapNow  = false;
    bool bgmGuideActiveNow = false;
    const bool bgmSendToStream = bgmToStream.load (std::memory_order_relaxed);
    if (! selfTestRunning.load (std::memory_order_relaxed)
        && ! syncCalibRunning.load (std::memory_order_relaxed)
        && bgmBlockScratch.getNumSamples() >= numSamples)
    {
        float* dstL = bgmBlockScratch.getWritePointer (0);
        float* dstR = bgmBlockScratch.getWritePointer (1);
        bool hasBgmInput = false;

        if (bgmPlaying.load (std::memory_order_relaxed)
            && bgmLoadedSamples.load (std::memory_order_relaxed) > 0)
        {
            const juce::SpinLock::ScopedTryLockType tl (bgmAudioLock);
            if (tl.isLocked() && bgmAudioBuf != nullptr && bgmAudioBuf->getNumSamples() > 0)
            {
                const int bgmLen = bgmAudioBuf->getNumSamples();
                const float* srcL = bgmAudioBuf->getReadPointer (0);
                const float* srcR = bgmAudioBuf->getReadPointer (bgmAudioBuf->getNumChannels() > 1 ? 1 : 0);
                double rpos = bgmReadPos.load (std::memory_order_relaxed);
                const bool loop = bgmLooping.load (std::memory_order_relaxed);
                for (int n = 0; n < numSamples; ++n)
                {
                    float sL = 0.0f, sR = 0.0f;
                    int idx = (int) rpos;
                    if (idx >= bgmLen)
                    {
                        if (loop) { idx %= bgmLen; rpos = (double) idx; }
                        else
                        {
                            bgmPlaying.store (false, std::memory_order_relaxed);
                            rpos = 0.0;
                            idx  = -1;
                            if (eraNow >= 550 && autoApplauseOn.load (std::memory_order_relaxed))
                            {
                                liveSeReadPos.store (0, std::memory_order_relaxed);
                                activeLiveSe.store (0, std::memory_order_release);
                                applauseSungSec     = 0.0f;
                                applauseQuietSec    = 0.0f;
                                applauseCooldownSec = 6.0f;
                            }
                        }
                    }
                    if (idx >= 0 && idx < bgmLen)
                    {
                        sL = srcL[idx];
                        sR = srcR[idx];
                        rpos += 1.0;
                    }
                    dstL[n] = sL;
                    dstR[n] = sR;
                }
                bgmReadPos.store (rpos, std::memory_order_relaxed);
                hasBgmInput = true;
            }
        }
        else if (eraNow >= 550 && appAudioCap.isCapturing())
        {
            appAudioCap.pullStereo (dstL, dstR, numSamples, currentSampleRate);
            hasBgmInput      = true;
            bgmFromAppCapNow = true;
        }

        if (hasBgmInput)
        {
            const float bgmLinGain = juce::Decibels::decibelsToGain (bgmGainDb.load (std::memory_order_relaxed), -48.0f);
            const int semi = juce::jlimit (-6, 6, bgmPitchSemi.load (std::memory_order_relaxed));
            const float pitchRatio = semi == 0 ? 1.0f : std::pow (2.0f, (float) semi / 12.0f);
            const float duckAmt = bgmDuckAmt.load (std::memory_order_relaxed);
            const float duckThr = juce::Decibels::decibelsToGain (-38.0f);
            // 声ポケット自動掘り(unmaskActive)がONのときは、全帯域ダッキングの深さを半分に緩めて伴奏の迫力を残し、Mid帯域掘削で声を通す
            const float effDuckDb = unmaskActive ? (-8.0f * duckAmt) : (-14.0f * duckAmt);
            const float duckFloor = juce::Decibels::decibelsToGain (effDuckDb);
            const float dAtk = 1.0f - std::exp (-1.0f / juce::jmax (1.0f, 0.015f * (float) currentSampleRate));
            const float dRel = 1.0f - std::exp (-1.0f / juce::jmax (1.0f, 0.350f * (float) currentSampleRate));

            const float* vocL = buffer.getReadPointer (0);
            const float* vocR = numCh > 1 ? buffer.getReadPointer (1) : vocL;
            const int ringSz = (int) bgmPitchRingL.size();
            const float grainW = (float) juce::jlimit (256, juce::jmax (512, ringSz / 3), (int) (0.036 * currentSampleRate));
            const bool guideMonNow = (eraNow >= 550) && bgmGuideMonitorOn.load (std::memory_order_relaxed)
                                     && (bgmGuideScratch.getNumSamples() >= numSamples);
            const float guideLvl   = juce::jlimit (0.0f, 1.5f, bgmGuideMonitorLevel.load (std::memory_order_relaxed));
            float* guideBuf        = guideMonNow ? bgmGuideScratch.getWritePointer (0) : nullptr;
            float  guidePeak       = 0.0f;
            // 裏ガイドボーカルON時は、配信・録音へ送る伴奏(sL/sR)から自動で中央ボーカルを88%除去してカラオケ化する
            const bool vocalCancel = bgmVocalCancel.load (std::memory_order_relaxed) || guideMonNow;
            const float vcA160  = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 160.0f  / (float) juce::jmax (8000.0, currentSampleRate));
            const float vcA8500 = 1.0f - std::exp (-juce::MathConstants<float>::twoPi * 8500.0f / (float) juce::jmax (18000.0, currentSampleRate));
            const bool trackChordNow = (eraNow >= 550);

            for (int n = 0; n < numSamples; ++n)
            {
                float sL = dstL[n];
                float sR = dstR[n];

                // キー変更（±6半音・テンポ維持デュアルグレイン・ピッチシフター）
                // ※ボーカル除去・裏ガイド抽出の前にキー変更を行うことで、自分の耳へ返る裏ガイドボーカルも自動でキー変更に追従する
                if (semi != 0 && ringSz > 512)
                {
                    bgmPitchRingL[(size_t) bgmPitchRingW] = sL;
                    bgmPitchRingR[(size_t) bgmPitchRingW] = sR;
                    const float p1 = bgmPitchPhase;
                    const float p2 = (p1 + 0.5f < 1.0f) ? (p1 + 0.5f) : (p1 - 0.5f);
                    const float w1 = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * p1));
                    const float w2 = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * p2));
                    const float d1 = (pitchRatio >= 1.0f) ? ((1.0f - p1) * grainW) : (p1 * grainW);
                    const float d2 = (pitchRatio >= 1.0f) ? ((1.0f - p2) * grainW) : (p2 * grainW);
                    auto readTap = [ringSz, this] (float delaySamp, const std::vector<float>& rb) noexcept -> float
                    {
                        float rp = (float) bgmPitchRingW - delaySamp;
                        while (rp < 0.0f) rp += (float) ringSz;
                        const int i0 = ((int) rp) % ringSz;
                        const int i1 = (i0 + 1) % ringSz;
                        const float fr = rp - std::floor (rp);
                        return rb[(size_t) i0] * (1.0f - fr) + rb[(size_t) i1] * fr;
                    };
                    sL = readTap (d1, bgmPitchRingL) * w1 + readTap (d2, bgmPitchRingL) * w2;
                    sR = readTap (d1, bgmPitchRingR) * w1 + readTap (d2, bgmPitchRingR) * w2;
                    bgmPitchRingW = (bgmPitchRingW + 1) % ringSz;
                    bgmPitchPhase += std::abs (1.0f - pitchRatio) / grainW;
                    while (bgmPitchPhase >= 1.0f) bgmPitchPhase -= 1.0f;
                }

                // v5.0.0 柱① ＆ 次世代進化①：伴奏ボーカル除去 ＋ 裏ガイドボーカル分離抽出（Mid/Side Spectral Center Canceller）
                // 160Hz以下のベース・キックと8.5kHz以上のステレオ空気感はそのまま保ち、
                // 160Hz〜8.5kHzの中央定位ボーカル(Mid)だけを88%減衰させて配信・録音用伴奏をカラオケ化しつつ、
                // 引き算したボーカル成分を歌い手のヘッドホン専用「裏ガイドボーカル」として分離保持する。
                float extractedGuide = 0.0f;
                if (vocalCancel)
                {
                    bgmVcLp160L  += vcA160  * (sL - bgmVcLp160L);
                    bgmVcLp160R  += vcA160  * (sR - bgmVcLp160R);
                    bgmVcLp8500L += vcA8500 * (sL - bgmVcLp8500L);
                    bgmVcLp8500R += vcA8500 * (sR - bgmVcLp8500R);
                    const float midBandL = bgmVcLp8500L - bgmVcLp160L;
                    const float midBandR = bgmVcLp8500R - bgmVcLp160R;
                    const float centerVocal = 0.5f * (midBandL + midBandR);
                    extractedGuide = centerVocal * 0.88f;
                    sL -= extractedGuide;
                    sR -= extractedGuide;
                }

                // v5.5.0 柱3：キーシフト後・声ポケット掘削前の伴奏和音信号から 4分の1間引きで 36ビン・クロマを低負荷更新
                if (trackChordNow && ((chordDecimPhase++ & 3) == 0))
                {
                    const float chordIn = 0.5f * (sL + sR);
                    for (int binIdx = 0; binIdx < kChordBins; ++binIdx)
                    {
                        const float re = chordPhasorRe[binIdx];
                        const float im = chordPhasorIm[binIdx];
                        const float gx = chordGainNorm[binIdx] * chordIn;
                        chordPhasorRe[binIdx] = chordRotCos[binIdx] * re - chordRotSin[binIdx] * im + gx;
                        chordPhasorIm[binIdx] = chordRotSin[binIdx] * re + chordRotCos[binIdx] * im;
                    }
                }

                // v5.2.0 柱A-1：伴奏の Mid (中央) 信号だけを 4帯域ダイナミックEQで掘り、Side (ステレオ広がり) は 100% 温存
                if (unmaskActive)
                {
                    float mid  = 0.5f * (sL + sR);
                    const float side = 0.5f * (sL - sR);
                    for (int b = 0; b < 4; ++b)
                        mid = bgmUnmaskMidPeak[b].processSample (mid);
                    sL = mid + side;
                    sR = mid - side;
                }

                // 声優先オートBGMダッキング（声が出ている間だけBGMを自動で下げる）
                const float vPk = juce::jmax (std::abs (vocL[n]), std::abs (vocR[n]));
                bgmDuckEnv += (vPk > bgmDuckEnv ? dAtk : dRel) * (vPk - bgmDuckEnv);
                const float wantDuck = (duckAmt > 0.001f && bgmDuckEnv > duckThr) ? duckFloor : 1.0f;
                bgmDuckGain += (wantDuck < bgmDuckGain ? dAtk : dRel) * (wantDuck - bgmDuckGain);

                const float g = bgmLinGain * bgmDuckGain;
                dstL[n] = sL * g;
                dstR[n] = sR * g;
                if (guideBuf != nullptr)
                {
                    const float gv = extractedGuide * bgmLinGain * guideLvl;
                    guideBuf[n] = gv;
                    guidePeak = juce::jmax (guidePeak, std::abs (gv));
                }
            }
            meterBgmDuckDb.store (juce::jmax (0.0f, -juce::Decibels::gainToDecibels (bgmDuckGain, -24.0f)),
                                  std::memory_order_relaxed);
            if (guideMonNow)
            {
                bgmGuideActiveNow = true;
                meterBgmGuideDb.store (juce::Decibels::gainToDecibels (guidePeak, -60.0f), std::memory_order_relaxed);
            }
            else
            {
                meterBgmGuideDb.store (-60.0f, std::memory_order_relaxed);
            }
            bgmMixedNow = true;

            // 1ブロックに1回だけ 12音クロマ包絡と現在コード名バッジ（C / Fm / E7 等）を更新（RT確保・ロック一切なし）
            if (trackChordNow)
            {
                float rawChroma[12] = {};
                for (int binIdx = 0; binIdx < kChordBins; ++binIdx)
                {
                    const float octW = (binIdx < 24) ? 1.0f : 0.65f;
                    const float mag  = std::sqrt (chordPhasorRe[binIdx] * chordPhasorRe[binIdx]
                                                + chordPhasorIm[binIdx] * chordPhasorIm[binIdx]);
                    rawChroma[binIdx % 12] += mag * octW;
                }
                const double safeSr = juce::jmax (16000.0, currentSampleRate);
                const float cAtk = 1.0f - std::exp (-(float) numSamples / (0.065f * (float) safeSr));
                const float cRel = 1.0f - std::exp (-(float) numSamples / (0.180f * (float) safeSr));
                float peak = 0.0f;
                for (int pc = 0; pc < 12; ++pc)
                {
                    const float a = (rawChroma[pc] > bgmChordChroma[pc]) ? cAtk : cRel;
                    bgmChordChroma[pc] += a * (rawChroma[pc] - bgmChordChroma[pc]);
                    peak = juce::jmax (peak, bgmChordChroma[pc]);
                }

                if (peak < 0.004f)
                {
                    lastDetectedChordCode = -1;
                    bgmLiveChordCode.store (-1, std::memory_order_relaxed);
                }
                else
                {
                    float normC[12];
                    for (int pc = 0; pc < 12; ++pc)
                        normC[pc] = bgmChordChroma[pc] / peak;

                    float bestScore = 0.85f;
                    int   bestCode  = -1;
                    for (int r = 0; r < 12; ++r)
                    {
                        const float cR  = normC[r];
                        const float c3m = normC[(r + 3) % 12];
                        const float c3M = normC[(r + 4) % 12];
                        const float c5  = normC[(r + 7) % 12];
                        const float c7  = normC[(r + 10) % 12];
                        const float pen = normC[(r + 1) % 12] * 0.42f + normC[(r + 6) % 12] * 0.42f;

                        float sMaj = cR * 1.05f + c3M * 0.95f + c5 * 0.80f - c3m * 0.72f - pen;
                        float sMin = cR * 1.05f + c3m * 0.95f + c5 * 0.80f - c3M * 0.72f - pen;
                        float s7   = (c3M > 0.42f && c7 > 0.44f) ? (sMaj + c7 * 0.44f - 0.16f) : -1.0f;

                        const int codeMaj = r * 4 + 0;
                        const int codeMin = r * 4 + 1;
                        const int code7   = r * 4 + 2;
                        if (codeMaj == lastDetectedChordCode) sMaj += 0.14f;
                        if (codeMin == lastDetectedChordCode) sMin += 0.14f;
                        if (code7   == lastDetectedChordCode) s7   += 0.14f;

                        if (sMaj > bestScore) { bestScore = sMaj; bestCode = codeMaj; }
                        if (sMin > bestScore) { bestScore = sMin; bestCode = codeMin; }
                        if (s7   > bestScore) { bestScore = s7;   bestCode = code7;   }
                    }
                    lastDetectedChordCode = bestCode;
                    bgmLiveChordCode.store (bestCode, std::memory_order_relaxed);
                }
            }
        }
    }
    if (! bgmMixedNow)
    {
        meterBgmDuckDb.store (0.0f, std::memory_order_relaxed);
        float maxC = 0.0f;
        for (int pc = 0; pc < 12; ++pc)
        {
            bgmChordChroma[pc] *= 0.86f;
            maxC = juce::jmax (maxC, bgmChordChroma[pc]);
        }
        if (maxC < 0.002f && bgmLiveChordCode.load (std::memory_order_relaxed) != -1)
        {
            for (int binIdx = 0; binIdx < kChordBins; ++binIdx)
                chordPhasorRe[binIdx] = chordPhasorIm[binIdx] = 0.0f;
            lastDetectedChordCode = -1;
            bgmLiveChordCode.store (-1, std::memory_order_relaxed);
        }
    }

    // ---- v5.2.0 柱A-2：🎢 伴奏連動・知能ボーカルライダー (BGM-Linked Vocal Rider) ----
    // 伴奏の盛り上がりと歌声のラウドネス差をリアルタイム比較し、静かなAメロでは馴染ませ、
    // 伴奏が分厚くなるサビでは歌声を最大 +3.5 dB 自動で前へ押し出して声埋もれを防ぐ。
    if (! selfTestRunning.load (std::memory_order_relaxed)
        && eraNow >= 520
        && bgmVocalRiderOn.load (std::memory_order_relaxed)
        && ! compareBypass.load (std::memory_order_relaxed))
    {
        const double safeSr = juce::jmax (16000.0, currentSampleRate);
        const float vocAlpha = 1.0f - std::exp (-(float) numSamples / (0.180f * (float) safeSr));
        const float bgmAlpha = 1.0f - std::exp (-(float) numSamples / (0.240f * (float) safeSr));
        const float gainSlew = 1.0f - std::exp (-1.0f / (0.030f * (float) safeSr));

        float vocSq = 0.0f, bgmSq = 0.0f;
        const float* rL = buffer.getReadPointer (0);
        const float* rR = numCh > 1 ? buffer.getReadPointer (1) : rL;
        const float* bL = bgmMixedNow ? bgmBlockScratch.getReadPointer (0) : nullptr;
        const float* bR = bgmMixedNow ? bgmBlockScratch.getReadPointer (1) : nullptr;
        for (int n = 0; n < numSamples; ++n)
        {
            const float vm = 0.5f * (rL[n] + rR[n]);
            vocSq += vm * vm;
            if (bL != nullptr && bR != nullptr)
            {
                const float bm = 0.5f * (bL[n] + bR[n]);
                bgmSq += bm * bm;
            }
        }
        const float vocRms = std::sqrt (vocSq / (float) juce::jmax (1, numSamples));
        const float bgmRms = (bL != nullptr) ? std::sqrt (bgmSq / (float) juce::jmax (1, numSamples)) : 0.08f;
        bgmRiderVocEnv += vocAlpha * (vocRms - bgmRiderVocEnv);
        bgmRiderBgmEnv += bgmAlpha * (bgmRms - bgmRiderBgmEnv);

        const float vocDb = juce::Decibels::gainToDecibels (bgmRiderVocEnv, -80.0f);
        const float bgmDb = juce::Decibels::gainToDecibels (bgmRiderBgmEnv, -80.0f);
        float wantRiderDb = 0.0f;
        if (vocDb > -48.0f)
        {
            // 目標は「伴奏より約 +4.5 dB 前」。サビで伴奏が大きくなると自動で +3.5 dB までフェーダーを押し上げる
            const float targetVocDb = juce::jlimit (-26.0f, -10.0f, bgmDb + 4.5f);
            wantRiderDb = juce::jlimit (-2.5f, 3.5f, (targetVocDb - vocDb) * 0.55f);
        }

        float* wL = buffer.getWritePointer (0);
        float* wR = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
        const float ceiling = 0.98288f;
        const float knee    = 0.92000f;
        auto softCeil = [ceiling, knee] (float v) noexcept -> float
        {
            const float av = std::abs (v);
            if (av <= knee) return v;
            const float span = ceiling - knee;
            return std::copysign (knee + span * std::tanh ((av - knee) / span), v);
        };
        for (int n = 0; n < numSamples; ++n)
        {
            bgmRiderGainDb += gainSlew * (wantRiderDb - bgmRiderGainDb);
            const float g = juce::Decibels::decibelsToGain (bgmRiderGainDb);
            wL[n] = softCeil (wL[n] * g);
            if (wR != nullptr)
                wR[n] = softCeil (wR[n] * g);
        }
        meterBgmVocalRiderDb.store (bgmRiderGainDb, std::memory_order_relaxed);
    }
    else if (std::abs (bgmRiderGainDb) > 1.0e-4f || std::abs (meterBgmVocalRiderDb.load (std::memory_order_relaxed)) > 1.0e-4f)
    {
        bgmRiderVocEnv = bgmRiderBgmEnv = bgmRiderGainDb = 0.0f;
        meterBgmVocalRiderDb.store (0.0f, std::memory_order_relaxed);
    }

    // ---- v4.6.0 最終モノラル出力 (MONO OUT) ＆ マルチ出力ミラーリング ----
    if (! selfTestRunning.load (std::memory_order_relaxed))
    {
        if (outputMonoMode.load (std::memory_order_relaxed) && numCh >= 2)
        {
            float* L = buffer.getWritePointer (0);
            float* R = buffer.getWritePointer (1);
            for (int n = 0; n < numSamples; ++n)
            {
                const float m = 0.5f * (L[n] + R[n]);
                L[n] = m;
                R[n] = m;
            }
        }
    }

    // ---- v5.5.0 柱A：声 ⇄ 伴奏・BGM タイミングずれ補正（-300 ms 〜 +300 ms, 1ms刻み、事前確保リングで確保ゼロ） ----
    //   +1..+300 ms : 処理後のマイク歌声(buffer)を遅延させ、遅れて鳴るBGMと合わせる
    //   -300..-1 ms : 内蔵BGM伴奏(bgmBlockScratch)を遅延させ、ボイチェン等を通した歌声と合わせる
    if (! selfTestRunning.load (std::memory_order_relaxed) && syncMaxSamples > numSamples + 4)
    {
        const int syncMs = (eraNow >= 550) ? syncOffsetMs.load (std::memory_order_relaxed) : 0;
        if (syncMs != lastAppliedSyncMs)
        {
            if (syncMs <= 0 && lastAppliedSyncMs > 0)
            {
                vocalSyncDelayBuf.clear();
                vocalSyncWritePos = 0;
            }
            if (syncMs >= 0 && lastAppliedSyncMs < 0)
            {
                bgmSyncDelayBuf.clear();
                bgmGuideDelayBuf.clear();
                bgmSyncWritePos    = 0;
                bgmSyncTailSamples = 0;
            }
            lastAppliedSyncMs = syncMs;
        }

        if (syncMs > 0 && vocalSyncDelayBuf.getNumSamples() >= syncMaxSamples)
        {
            const int dSamples = juce::jlimit (1, syncMaxSamples - 2,
                                               juce::roundToInt ((double) syncMs * 0.001 * currentSampleRate));
            float* vL = buffer.getWritePointer (0);
            float* vR = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
            float* syncRingL = vocalSyncDelayBuf.getWritePointer (0);
            float* syncRingR = vocalSyncDelayBuf.getWritePointer (1);
            int wp = vocalSyncWritePos;
            for (int n = 0; n < numSamples; ++n)
            {
                syncRingL[wp] = vL[n];
                syncRingR[wp] = vR ? vR[n] : vL[n];
                int rp = wp - dSamples;
                if (rp < 0) rp += syncMaxSamples;
                vL[n] = syncRingL[rp];
                if (vR) vR[n] = syncRingR[rp];
                if (++wp >= syncMaxSamples) wp = 0;
            }
            vocalSyncWritePos = wp;
        }
        else if (syncMs < 0 && bgmSyncDelayBuf.getNumSamples() >= syncMaxSamples
                 && bgmBlockScratch.getNumSamples() >= numSamples)
        {
            const int dSamples = juce::jlimit (1, syncMaxSamples - 2,
                                               juce::roundToInt ((double) (-syncMs) * 0.001 * currentSampleRate));
            if (bgmMixedNow)
            {
                bgmSyncTailSamples = dSamples;
            }
            else if (bgmSyncTailSamples > 0)
            {
                bgmBlockScratch.clear (0, numSamples);
                bgmSyncTailSamples = juce::jmax (0, bgmSyncTailSamples - numSamples);
                bgmMixedNow = true;
            }

            if (bgmMixedNow)
            {
                float* bL = bgmBlockScratch.getWritePointer (0);
                float* bR = bgmBlockScratch.getWritePointer (1);
                float* syncRingL = bgmSyncDelayBuf.getWritePointer (0);
                float* syncRingR = bgmSyncDelayBuf.getWritePointer (1);
                float* gBuf  = (bgmGuideActiveNow && bgmGuideScratch.getNumSamples() >= numSamples
                                && bgmGuideDelayBuf.getNumSamples() >= syncMaxSamples)
                               ? bgmGuideScratch.getWritePointer (0) : nullptr;
                float* gRing = gBuf ? bgmGuideDelayBuf.getWritePointer (0) : nullptr;
                int wp = bgmSyncWritePos;
                for (int n = 0; n < numSamples; ++n)
                {
                    syncRingL[wp] = bL[n];
                    syncRingR[wp] = bR[n];
                    if (gBuf && gRing) gRing[wp] = gBuf[n];
                    int rp = wp - dSamples;
                    if (rp < 0) rp += syncMaxSamples;
                    bL[n] = syncRingL[rp];
                    bR[n] = syncRingR[rp];
                    if (gBuf && gRing) gBuf[n] = gRing[rp];
                    if (++wp >= syncMaxSamples) wp = 0;
                }
                bgmSyncWritePos = wp;
            }
        }
    }

    // ---- v4.8.0 柱② ＆ v5.0.0 柱②：1クリックWAV録音・30秒さかのぼり保存（純粋なWet歌声＋Dry生声＋BGM伴奏を分離キャプチャ） ----
    if (! selfTestRunning.load (std::memory_order_relaxed))
    {
        const float* dryL = dryBuffer.getReadPointer (0);
        const float* dryR = dryBuffer.getReadPointer (dryBuffer.getNumChannels() > 1 ? 1 : 0);
        const float* wetL = buffer.getReadPointer (0);
        const float* wetR = buffer.getReadPointer (numCh > 1 ? 1 : 0);
        const float* bgmL = bgmMixedNow ? bgmBlockScratch.getReadPointer (0) : nullptr;
        const float* bgmR = bgmMixedNow ? bgmBlockScratch.getReadPointer (1) : nullptr;

        if (anyModActive
            && eraNow >= 480
            && ! dawEcoNow
            && ! compareBypass.load (std::memory_order_relaxed)
            && ! retroFreeze.load (std::memory_order_acquire)
            && retroDryBuf.getNumSamples() >= retroMaxSamples
            && retroWetBuf.getNumSamples() >= retroMaxSamples
            && retroBgmBuf.getNumSamples() >= retroMaxSamples
            && retroMaxSamples > 0)
        {
            // v7.0.0: 6配列インタリーブ書き込みによるL3キャッシュミスを排除し、SIMD連続ブロック転送＋BGM未使用時の11.5MBゼロ書き込み省略へ最適化
            const int wp = retroWritePos.load (std::memory_order_relaxed);
            const int fl = retroFilled.load (std::memory_order_relaxed);
            const int c1 = juce::jmin (numSamples, retroMaxSamples - wp);
            const int c2 = numSamples - c1;

            auto copyRing = [wp, c1, c2] (float* dst, const float* src) noexcept
            {
                if (c1 > 0) juce::FloatVectorOperations::copy (dst + wp, src, c1);
                if (c2 > 0) juce::FloatVectorOperations::copy (dst, src + c1, c2);
            };
            auto clearRing = [wp, c1, c2] (float* dst) noexcept
            {
                if (c1 > 0) juce::FloatVectorOperations::clear (dst + wp, c1);
                if (c2 > 0) juce::FloatVectorOperations::clear (dst, c2);
            };

            copyRing (retroDryBuf.getWritePointer (0), dryL);
            copyRing (retroDryBuf.getWritePointer (1), dryR);
            copyRing (retroWetBuf.getWritePointer (0), wetL);
            copyRing (retroWetBuf.getWritePointer (1), wetR);

            if (bgmL != nullptr && bgmR != nullptr)
            {
                copyRing (retroBgmBuf.getWritePointer (0), bgmL);
                copyRing (retroBgmBuf.getWritePointer (1), bgmR);
                retroBgmDirty = true;
            }
            else if (retroBgmDirty)
            {
                clearRing (retroBgmBuf.getWritePointer (0));
                clearRing (retroBgmBuf.getWritePointer (1));
            }

            int nextWp = wp + numSamples;
            while (nextWp >= retroMaxSamples) nextWp -= retroMaxSamples;
            retroWritePos.store (nextWp, std::memory_order_relaxed);
            retroFilled.store (juce::jmin (retroMaxSamples, fl + numSamples), std::memory_order_relaxed);
        }

        if (wavRecording.load (std::memory_order_acquire)
            && wavRecDryBuf.getNumSamples() >= wavRecMaxSamples
            && wavRecWetBuf.getNumSamples() >= wavRecMaxSamples
            && wavRecBgmBuf.getNumSamples() >= wavRecMaxSamples)
        {
            int rp = wavRecPos.load (std::memory_order_relaxed);
            float* wdL = wavRecDryBuf.getWritePointer (0);
            float* wdR = wavRecDryBuf.getWritePointer (1);
            float* wwL = wavRecWetBuf.getWritePointer (0);
            float* wwR = wavRecWetBuf.getWritePointer (1);
            float* wbL = wavRecBgmBuf.getWritePointer (0);
            float* wbR = wavRecBgmBuf.getWritePointer (1);
            for (int n = 0; n < numSamples && rp < wavRecMaxSamples; ++n, ++rp)
            {
                wdL[rp] = dryL[n];
                wdR[rp] = dryR[n];
                wwL[rp] = wetL[n];
                wwR[rp] = wetR[n];
                wbL[rp] = bgmL ? bgmL[n] : 0.0f;
                wbR[rp] = bgmR ? bgmR[n] : 0.0f;
            }
            wavRecPos.store (rp, std::memory_order_relaxed);
        }

        // BGMの配信出力混音設定がONのときは、録音用Wetステム分離後にメイン出力＆StreamOutへミックスする
        // ※アプリ別音声取込(bgmFromAppCapNow)中はWindows上で元のアプリ音が既に自分のヘッドホンへ鳴っているため、
        //   既定(appAudioMonitorLocal == false)ではヘッドホン側(buffer)への二重加算を省いてフランジャー二重聴こえを防止し、
        //   録音(retroBgmBuf / wavRecBgmBuf)と配信出力(StreamOut)にだけ同期済み伴奏を合成する。
        const bool mixBgmToLocalNow = bgmMixedNow && (! bgmFromAppCapNow || appAudioMonitorLocal.load (std::memory_order_relaxed));
        if (mixBgmToLocalNow && bgmSendToStream)
        {
            buffer.addFrom (0, 0, bgmBlockScratch, 0, 0, numSamples);
            if (numCh > 1) buffer.addFrom (1, 0, bgmBlockScratch, 1, 0, numSamples);
        }

        // v5.0.0 柱③：4種ライブSEポン出しパッド＋自作音源カスタムSE 4枠のミキシング（自分の耳＆配信StreamOutの両方へ送出）
        const int seIdx = activeLiveSe.load (std::memory_order_acquire);
        if (seIdx >= 0 && seIdx < 4 && liveSeBuildState[(size_t) seIdx].load (std::memory_order_acquire) == 2)
        {
            const auto& seBuf = liveSeBufs[seIdx];
            const int seLen = seBuf.getNumSamples();
            int sePos = liveSeReadPos.load (std::memory_order_relaxed);
            if (sePos < seLen && seLen > 0)
            {
                const int toMix = juce::jmin (numSamples, seLen - sePos);
                buffer.addFrom (0, 0, seBuf, 0, sePos, toMix);
                if (numCh > 1)
                    buffer.addFrom (1, 0, seBuf, seBuf.getNumChannels() > 1 ? 1 : 0, sePos, toMix);
                sePos += toMix;
                liveSeReadPos.store (sePos, std::memory_order_relaxed);
                if (sePos >= seLen)
                    activeLiveSe.store (-1, std::memory_order_release);
            }
            else
            {
                activeLiveSe.store (-1, std::memory_order_release);
            }
        }
        else if (seIdx >= 4 && seIdx < 4 + kNumCustomSe)
        {
            const juce::SpinLock::ScopedTryLockType tl (bgmAudioLock);
            if (tl.isLocked())
            {
                const auto& cBuf = customSeAudioBufs[seIdx - 4];
                if (cBuf != nullptr && cBuf->getNumSamples() > 0)
                {
                    const int seLen = cBuf->getNumSamples();
                    int sePos = liveSeReadPos.load (std::memory_order_relaxed);
                    if (sePos < seLen)
                    {
                        const int toMix = juce::jmin (numSamples, seLen - sePos);
                        buffer.addFrom (0, 0, *cBuf, 0, sePos, toMix);
                        if (numCh > 1)
                            buffer.addFrom (1, 0, *cBuf, cBuf->getNumChannels() > 1 ? 1 : 0, sePos, toMix);
                        sePos += toMix;
                        liveSeReadPos.store (sePos, std::memory_order_relaxed);
                        if (sePos >= seLen)
                            activeLiveSe.store (-1, std::memory_order_release);
                    }
                    else
                    {
                        activeLiveSe.store (-1, std::memory_order_release);
                    }
                }
                else
                {
                    activeLiveSe.store (-1, std::memory_order_release);
                }
            }
        }
    }

    // output meter (peak + smoothed RMS for the stream-loudness display)
    {
        float pk = 0.0f, sumSq = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
        {
            auto* q = buffer.getReadPointer (ch);
            for (int n = 0; n < numSamples; ++n)
            {
                const float a = std::abs (q[n]);
                pk = juce::jmax (pk, a);
                sumSq += a * a;
            }
        }
        const float cur = meterOut.load();

    // ---- v2.10.0 #73 ゼロ遅延の自己証明（出口） ----
    if (selfTestRunning.load (std::memory_order_relaxed))
    {
        const int pos = selfTestPos.load (std::memory_order_relaxed);
        const auto* d = buffer.getReadPointer (0);
        for (int n = 0; n < numSamples; ++n)
        {
            const float a = std::abs (d[n]);
            if (a > selfTestBest) { selfTestBest = a; selfTestBestAt = pos + n; }
        }
        for (int ch = 0; ch < numCh; ++ch)
            juce::FloatVectorOperations::clear (buffer.getWritePointer (ch), numSamples);

        const int next = pos + numSamples;
        selfTestPos.store (next, std::memory_order_relaxed);
        if (next >= (int) (currentSampleRate * 1.0))
        {
            selfTestMeasured.store ((selfTestBestAt >= 0 && selfTestBest > 1.0e-6f)
                                        ? (selfTestBestAt - selfTestImpactAt) : -1);
            selfTestBest = 0.0f; selfTestBestAt = -1;
            selfTestRunning.store (false, std::memory_order_relaxed);
        }
    }

        meterOut.store (pk > cur ? pk : cur * 0.985f);

        const float ms = sumSq / (float) juce::jmax (1, numSamples * numCh);
        rmsAccum += 0.08f * (ms - rmsAccum);
        meterRmsDb.store (juce::jlimit (-60.0f, 0.0f,
                              10.0f * std::log10 (juce::jmax (rmsAccum, 1e-6f))));

        // v6.0.0 Carbon ITU-R BS.1770-4 K荷重LUFS・トゥルーピーク(dBTP)・64点ロックフリー履歴テレメトリ
        if (! dawEcoNow && ! selfTestRunning.load (std::memory_order_relaxed))
        {
            const float* outL = buffer.getReadPointer (0);
            const float* outR = numCh > 1 ? buffer.getReadPointer (1) : nullptr;
            const float compGrPosDb = juce::jmax (0.0f, -meterGR.load (std::memory_order_relaxed));
            const float deEssPosDb  = juce::jmax (0.0f, dsCurrentReduction);
            carbonTelemetry.processOutputBlock (
                outL, outR, numSamples,
                meterIntonationStabCents.load (std::memory_order_relaxed),
                compGrPosDb,
                deEssPosDb,
                carbonPocketDb);
        }
    }

    // analyzer feed (post-processing mono mix, zero latency: read-only tap; paused in Ultra-Lite Eco mode)
    if (! dawEcoNow)
    {
        const float* ol = buffer.getReadPointer (0);
        const float* om = buffer.getReadPointer (juce::jmin (1, numCh - 1));
        int pos = analyzerPos.load (std::memory_order_relaxed);
        for (int n = 0; n < numSamples; ++n)
        {
            analyzerBuf[pos] = 0.5f * (ol[n] + om[n]);
            pos = (pos + 1) % analyzerSize;
        }
        analyzerPos.store (pos, std::memory_order_release);
    }

    // ---- v2.2.0 配信出力: 仕上がった音を配信用デバイスへも流す ----
    // FIFOに書くだけ(ロック・確保なし)。配信側が詰まっても本線には影響しない。
    // v5.4.1: 単体起動版のメイン入出力に VocalGzzio Driver が誤選択されている場合はデジタル発振を防ぐため送出を遮断する。
    if (streamOut.isRunning() && ! standaloneVirtualLoopBlocked.load (std::memory_order_relaxed))
    {
        const bool needAppCapMixForStream = bgmMixedNow && bgmSendToStream
                                         && bgmFromAppCapNow && ! appAudioMonitorLocal.load (std::memory_order_relaxed)
                                         && streamMixScratch.getNumSamples() >= numSamples;
        if (needAppCapMixForStream)
        {
            streamMixScratch.copyFrom (0, 0, buffer, 0, 0, numSamples);
            streamMixScratch.copyFrom (1, 0, buffer, numCh > 1 ? 1 : 0, 0, numSamples);
            streamMixScratch.addFrom  (0, 0, bgmBlockScratch, 0, 0, numSamples);
            streamMixScratch.addFrom  (1, 0, bgmBlockScratch, 1, 0, numSamples);
            streamOut.push (streamMixScratch.getReadPointer (0), streamMixScratch.getReadPointer (1), numSamples);
        }
        else
        {
            const float* L = buffer.getReadPointer (0);
            const float* R = numCh > 1 ? buffer.getReadPointer (1) : L;
            streamOut.push (L, R, numSamples);
        }
    }

    // ---- 次世代進化①：🎧 歌い手専用「裏ガイドボーカル分離」モニター合成 ----
    // 配信出力(StreamOut)およびWAV録音(retroBgmBuf/wavRecBgmBuf)へのキャプチャが全て完了した直後に配置することで、
    // 配信・録音側にはボーカル除去済みの純カラオケ伴奏だけを送りつつ、
    // 歌い手のヘッドホン出力(buffer)にだけ抽出・キー変更済みの原曲ガイドボーカルを合成する。
    if (bgmGuideActiveNow
        && bgmGuideScratch.getNumSamples() >= numSamples
        && ! monitorMute.load (std::memory_order_relaxed)
        && ! compareBypass.load (std::memory_order_relaxed)
        && ! selfTestRunning.load (std::memory_order_relaxed))
    {
        buffer.addFrom (0, 0, bgmGuideScratch, 0, 0, numSamples);
        if (numCh > 1)
            buffer.addFrom (1, 0, bgmGuideScratch, 0, 0, numSamples);
    }
    else if (! bgmGuideActiveNow && meterBgmGuideDb.load (std::memory_order_relaxed) > -59.5f)
    {
        meterBgmGuideDb.store (-60.0f, std::memory_order_relaxed);
    }

    // ---- v5.3.0 新案④：🎧 骨伝導補正・歌い手専用モニターエンハンサー (Singer's Cue Monitor) ----
    // リスナーへ届く配信出力(StreamOut)およびWAV録音のキャプチャが終わった直後に配置することで、
    // 配信・録音の音質には1サンプルも影響を与えず、自分のヘッドホンへ返るモニター音だけ
    // 頭蓋骨の骨伝導でこもる 210Hz (-3.2dB) を引き算し、音程が取りやすい 2.45kHz のピッチ芯(最大+3.4dB)を際立たせる。
    if (eraNow >= 530 && singerCueMonitorOn.load (std::memory_order_relaxed)
        && ! monitorMute.load (std::memory_order_relaxed)
        && ! compareBypass.load (std::memory_order_relaxed)
        && ! selfTestRunning.load (std::memory_order_relaxed))
    {
        const double safeSr = juce::jmax (16000.0, currentSampleRate);
        const float maxF    = (float) (safeSr * 0.44);
        const float bAlpha  = 1.0f - std::exp (-(float) numSamples / (0.015f * (float) safeSr));

        const float pk = buffer.getMagnitude (0, numSamples);
        singerCueEnv += bAlpha * (pk - singerCueEnv);
        const float envDb = juce::Decibels::gainToDecibels (singerCueEnv, -80.0f);
        const float act   = juce::jlimit (0.0f, 1.0f, (envDb + 50.0f) / 22.0f);
        const float wantCoreDb = 3.4f * act;
        singerCueBoostDb += bAlpha * (wantCoreDb - singerCueBoostDb);

        if (std::abs (singerCueBoostDb - singerCueAppliedDb) > 0.08f)
        {
            singerCueAppliedDb = singerCueBoostDb;
            const auto cCore = ACoefs::makePeakFilter (safeSr, juce::jmin (2450.0f, maxF), 1.15f,
                                   juce::Decibels::decibelsToGain (singerCueAppliedDb));
            *singerCueCoreL.coefficients = cCore;
            *singerCueCoreR.coefficients = cCore;
        }

        auto* L = buffer.getWritePointer (0);
        auto* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
        for (int n = 0; n < numSamples; ++n)
        {
            L[n] = singerCueCoreL.processSample (singerCueMudL.processSample (L[n]));
            if (R != nullptr)
                R[n] = singerCueCoreR.processSample (singerCueMudR.processSample (R[n]));
        }
        meterSingerCueDb.store (singerCueBoostDb, std::memory_order_relaxed);
    }
    else if (singerCueAppliedDb != -99.0f || meterSingerCueDb.load (std::memory_order_relaxed) > 0.0f)
    {
        singerCueEnv = singerCueBoostDb = 0.0f;
        singerCueAppliedDb = -99.0f;
        singerCueMudL.reset(); singerCueMudR.reset();
        singerCueCoreL.reset(); singerCueCoreR.reset();
        meterSingerCueDb.store (0.0f, std::memory_order_relaxed);
    }

    // 🛡️ ハードウェアループバック／スピーカー発振（ハウリング）自動遮断ガード
    // AG03/AG06の「LOOPBACK」やRubix 44の「LOOPBACKスイッチ」がONのまま返しミュートがOFFだと、
    // 出力がそのまま入力へ戻って無限増幅（ピーッという発振）を起こす。
    // 入出力が同時に高レベルで0.35秒以上張り付いた場合はループバック発振と判定し、
    // 即座に「自分の耳への返しミュート(monitorMute)」を自動ONにして耳と機材を守る（配信出力StreamOutは維持）。
    if (isStandalone() && ! monitorMute.load (std::memory_order_relaxed)
        && auditionState.load (std::memory_order_relaxed) != AuditionPlaying
        && ! selfTestRunning.load (std::memory_order_relaxed))
    {
        const float inPkNow  = meterIn.load (std::memory_order_relaxed);
        const float outPkNow = buffer.getMagnitude (0, numSamples);
        if (inPkNow > 0.85f && outPkNow > 0.90f)
        {
            feedbackHoldSamples += numSamples;
            if (feedbackHoldSamples > (int) (0.35 * juce::jmax (8000.0, currentSampleRate)))
            {
                monitorMute.store (true, std::memory_order_relaxed);
                feedbackGuardTripped.store (true, std::memory_order_relaxed);
                feedbackHoldSamples = 0;
            }
        }
        else
        {
            feedbackHoldSamples = juce::jmax (0, feedbackHoldSamples - numSamples * 2);
        }
    }
    else
    {
        feedbackHoldSamples = 0;
    }

    // 🔇 自分の耳への返しミュート（cluster・通話・ボイチャ中の二重聴こえ防止）
    // 配信出力(StreamOut)へ声を送ったあと、メインのスピーカー/ヘッドホン出力から生声の返しだけを消す。
    const bool mixBgmToHeadphoneNow = bgmMixedNow && (! bgmFromAppCapNow || appAudioMonitorLocal.load (std::memory_order_relaxed));
    if (isStandalone() && monitorMute.load (std::memory_order_relaxed)
        && auditionState.load (std::memory_order_relaxed) != AuditionPlaying
        && ! selfTestRunning.load (std::memory_order_relaxed))
    {
        fullBuffer.clear();
        if (mixBgmToHeadphoneNow)
        {
            buffer.copyFrom (0, 0, bgmBlockScratch, 0, 0, numSamples);
            if (numCh > 1) buffer.copyFrom (1, 0, bgmBlockScratch, 1, 0, numSamples);
        }
    }
    else if (mixBgmToHeadphoneNow && ! bgmSendToStream)
    {
        // 🎧 自分の耳だけ（練習モード）のときは、WDM配信出力へ声だけを送ったあとにヘッドホン側へBGMを足す
        buffer.addFrom (0, 0, bgmBlockScratch, 0, 0, numSamples);
        if (numCh > 1) buffer.addFrom (1, 0, bgmBlockScratch, 1, 0, numSamples);
    }

    // ---- v5.5.0 ⚡ 音ズレ1クリック自動計測（出口：ウッドブロッククリック送出 ＆ 推奨オフセット自動反映） ----
    if (syncCalibRunning.load (std::memory_order_relaxed))
    {
        const double srSafe = juce::jmax (8000.0, currentSampleRate);
        const int pos      = syncCalibPos.load (std::memory_order_relaxed);
        const int clickAt  = (int) (0.12 * srSafe);
        const int clickLen = juce::jmax (64, (int) (0.010 * srSafe));
        const int minDetAt = clickAt + (int) (0.003 * srSafe);

        fullBuffer.clear();
        float* outL = buffer.getWritePointer (0);
        float* outR = numCh > 1 ? buffer.getWritePointer (1) : nullptr;
        for (int n = 0; n < numSamples; ++n)
        {
            const int rel = (pos + n) - clickAt;
            if (rel >= 0 && rel < clickLen)
            {
                const float t      = (float) ((double) rel / srSafe);
                const float attack = (rel < 32) ? ((float) rel / 32.0f) : 1.0f;
                const float decay  = std::exp (-t * 360.0f);
                const float wave   = 0.65f * std::sin (juce::MathConstants<float>::twoPi * 1350.0f * t)
                                   + 0.35f * std::sin (juce::MathConstants<float>::twoPi * 2700.0f * t);
                const float s = 0.58f * attack * decay * wave;
                outL[n] = s;
                if (outR != nullptr)
                    outR[n] = s;
            }
        }

        const int next = pos + numSamples;
        syncCalibPos.store (next, std::memory_order_relaxed);
        if (next >= (int) (0.52 * srSafe))
        {
            if (syncCalibDetectedAt >= minDetAt && syncCalibDetectedAmp > 0.0f)
            {
                const double rtMs  = (double) (syncCalibDetectedAt - clickAt) * 1000.0 / srSafe;
                const double dspMs = (double) voiceLatency * 1000.0 / srSafe;
                const int recMs    = juce::jlimit (-300, 300, -juce::roundToInt (rtMs + dspMs));
                syncOffsetMs.store (recMs, std::memory_order_relaxed);
                syncCalibMeasuredRtMs.store ((float) rtMs, std::memory_order_relaxed);
                syncCalibResultCode.store (1, std::memory_order_release);
                stateDirty.store (true, std::memory_order_relaxed);
            }
            else
            {
                syncCalibResultCode.store (-1, std::memory_order_release);
            }
            syncCalibRunning.store (false, std::memory_order_release);
        }
    }

    if (! selfTestRunning.load (std::memory_order_relaxed) && totalCh > 2 && numCh >= 2)
    {
        const float* L = fullBuffer.getReadPointer (0);
        const float* R = fullBuffer.getReadPointer (1);
        for (int ch = 2; ch < totalCh; ++ch)
            juce::FloatVectorOperations::copy (fullBuffer.getWritePointer (ch), (ch & 1) == 0 ? L : R, numSamples);
    }

   #if VOCALGZZIO_TRIAL
    // ---- 体験版: 60秒ごとに0.6秒だけ音量を落とす ----
    // 音質はいつでも確認できるが、そのまま作品には使えない。
    // 無音やノイズではなく滑らかなディップにしてあるので、不具合と誤解されにくい。
    {
        const int   period = (int) (currentSampleRate * 60.0);   // 60 s
        const int   dipLen = (int) (currentSampleRate * 0.60);   // 0.6 s
        const int   fade   = (int) (currentSampleRate * 0.15);   // 出入り 0.15 s
        const float floorG = 0.12f;                              // -18 dB まで
        const int   n      = buffer.getNumSamples();
        const int   chans  = buffer.getNumChannels();

        for (int i = 0; i < n; ++i)
        {
            const int phase = trialCounter % period;
            float g = 1.0f;
            if (phase < dipLen)
            {
                if      (phase < fade)            g = 1.0f - (1.0f - floorG) * ((float) phase / (float) fade);
                else if (phase > dipLen - fade)   g = floorG + (1.0f - floorG) * ((float) (phase - (dipLen - fade)) / (float) fade);
                else                              g = floorG;
            }
            if (g < 1.0f)
                for (int ch = 0; ch < chans; ++ch)
                    buffer.getWritePointer (ch)[i] *= g;
            // v2.8.0: 折り返さないと int を使い切って(48kHzで約12.4時間)
            // phase が負になり、g が 1 を大きく超えて**爆音**になり得た。
            if (++trialCounter >= period) trialCounter = 0;
        }
    }
   #endif

    if (! dawHealthInSplit)
        dawHealth.endCallback();
}

//==============================================================================
// AUTO SETUP: turn the 5 s band-energy capture into clean-up EQ moves.
// Frequency targets follow standard vocal-EQ practice: HPF 80-120 Hz, mud
// 250-500 Hz, harsh 3-5 kHz, air 10 kHz+, de-ess 5-9 kHz. Everything here lands
// in the zero-latency core chain; nothing adds delay.
juce::String VocalGzzioProcessor::getAutoVoiceProfileSummary (bool english) const
{
    const int arch = karteArchetype.load (std::memory_order_relaxed);
    if (arch > 0)
    {
        const float f0Hz = karteMeanF0Hz.load (std::memory_order_relaxed);
        if (english)
        {
            return juce::String (" [AI Karte: ")
                 + juce::String::fromUTF8 (gz::v570::JPopVocalKarteAnalyzer::archetypeNameEn (arch))
                 + " | ~" + juce::String (juce::roundToInt (f0Hz)) + "Hz | "
                 + juce::String::fromUTF8 (gz::v570::JPopVocalKarteAnalyzer::archetypeRecipeEn (arch)) + "]";
        }
        return juce::String::fromUTF8 (" 【声質カルテ: ")
             + juce::String::fromUTF8 (gz::v570::JPopVocalKarteAnalyzer::archetypeNameJa (arch))
             + juce::String::fromUTF8 ("（平均 ") + juce::String (juce::roundToInt (f0Hz)) + juce::String::fromUTF8 ("Hz）— ")
             + juce::String::fromUTF8 (gz::v570::JPopVocalKarteAnalyzer::archetypeRecipeJa (arch))
             + juce::String::fromUTF8 ("】");
    }

    const int reg  = juce::jlimit (0, 3, asVoiceRegIdx.load (std::memory_order_relaxed));
    const int phon = juce::jlimit (0, 4, asVoicePhonIdx.load (std::memory_order_relaxed));
    static const char* const regJa[4]  = { "ハイトーン・クリア", "ミッド・ナチュラル", "ローミッド・リッチ", "ディープ・チェスト" };
    static const char* const regEn[4]  = { "High-Clear", "Mid-Natural", "Low-Mid Rich", "Deep-Chest" };
    static const char* const phonJa[5] = { "ウィスパー・繊細発声", "ナチュラル発声", "ミックス・伸び重視", "パワフル・ベルティング", "高速子音・エッジ発声" };
    static const char* const phonEn[5] = { "Whisper/Airy", "Natural", "Mix/Sustained", "Powerful Belt", "Fast/Edgy" };
    if (english)
        return juce::String (" [Profile: ") + regEn[reg] + " x " + phonEn[phon] + "]";
    return juce::String::fromUTF8 (" 【声質診断: ")
         + juce::String::fromUTF8 (regJa[reg])
         + juce::String::fromUTF8 (" × ")
         + juce::String::fromUTF8 (phonJa[phon])
         + juce::String::fromUTF8 ("】");
}

void VocalGzzioProcessor::applyAutoSetup (bool livePreview)
{
    const int64_t n = asSampleCount.load();
    if (n < 4096)
        return;

    double e[asBands];
    double total = 1e-12;
    for (int b = 0; b < asBands; ++b) { e[b] = asBandSum[b].load() / (double) n; total += e[b]; }
    auto frac = [&] (int b) { return (float) (e[b] / total); };   // 0..1 share of energy

    const float rumble   = frac (0);           // <80 Hz
    const float bodyLow  = frac (1);           // 80-250
    const float mudShare = frac (2);           // 250-500
    const float midE     = frac (3);           // 500-2k
    const float pres     = frac (4);           // 2-5k
    const float sib      = frac (5);           // 5-9k
    const float airE     = frac (6);           // 9k+
    const float highSum  = pres + sib + airE;

    auto setP = [this] (const juce::String& id, float v)
    {
        if (auto* prm = apvts.getParameter (id))
            prm->setValueNotifyingHost (apvts.getParameterRange (id).convertTo0to1 (v));
    };

    const double n64   = (double) juce::jmax ((int64_t) 1, asSampleCount.load());
    const float  rmsDb = (float) (10.0 * std::log10 (asSumSq.load() / n64 + 1e-12));
    const float  pkDb  = juce::Decibels::gainToDecibels (juce::jmax (asPeak.load(), 1e-6f));
    const int    bc    = juce::jmax (1, asBlockCount.load());
    const float  mDb   = (float) (asBlockDbSum.load() / bc);
    const float  varDb = (float) juce::jmax (0.0, asBlockDbSqSum.load() / bc - (double) mDb * mDb);
    const float  sdDb  = std::sqrt (varDb);                  // phrase-to-phrase dynamics
    const float  floorDb = asMinBlockDb.load();              // quietest moment ~ room noise

    // v5.7.0 深層進化：無音・息継ぎを自動除外した12帯域×音声学(F0/H1-H2/HNR/シンガーズフォルマント/鼻声イキミ)カルテ診断
    const bool isTalkSetup = (asMode.load() == 0);
    const auto karte = karteAnalyzer.buildReport (rmsDb, sdDb, isTalkSetup);
    karteArchetype.store     (karte.archetype,          std::memory_order_relaxed);
    karteMeanF0Hz.store      (karte.meanF0Hz,           std::memory_order_relaxed);
    karteSpanSemitones.store (karte.pitchSpanSemitones, std::memory_order_relaxed);
    karteHnr01.store         (karte.hnr01,              std::memory_order_relaxed);
    karteAxisScores[0].store (karte.scoreClarity01,     std::memory_order_relaxed);
    karteAxisScores[1].store (karte.scoreWarmth01,      std::memory_order_relaxed);
    karteAxisScores[2].store (karte.scoreBreathGloss01, std::memory_order_relaxed);
    karteAxisScores[3].store (karte.scoreCorePower01,   std::memory_order_relaxed);
    karteAxisScores[4].store (karte.scoreSmoothness01,  std::memory_order_relaxed);
    karteAxisScores[5].store (karte.scoreExpressive01,  std::memory_order_relaxed);

    // 息継ぎ無音で全体平均RMSが下がりすぎて過大ブーストになる不具合を根治（純粋発声区間のRMSを優先）
    const float effectiveRmsDb = (karte.activeRmsDb > rmsDb + 1.0f) ? karte.activeRmsDb : rmsDb;
    const float effectiveSdDb  = karte.activeDynSdDb;
    const float crest          = pkDb - effectiveRmsDb;

    // 多次元声質プロファイリング（既存互換4×5インデックス ＋ 新規12タイプ声質カルテ）
    const float lowShare = rumble + bodyLow + mudShare;
    const float brightDb = 10.0f * std::log10 (juce::jmax (1.0e-4f, highSum)
                         / juce::jmax (1.0e-4f, lowShare));
    const float delta = brightDb + 12.0f;                    // + = 標準より明るい
    const float mudRatio  = mudShare / juce::jmax (1e-4f, bodyLow + midE);
    const float presShare = pres / juce::jmax (1e-4f, highSum);
    const float airShare  = airE / juce::jmax (1e-4f, highSum);
    const float sibShare  = sib  / juce::jmax (1e-4f, highSum);

    int regIdx = 1; // 0:High-Clear, 1:Mid-Natural, 2:LowMid-Rich, 3:Deep-Chest
    if      (delta >  2.5f && bodyLow < 0.22f) regIdx = 0;
    else if (bodyLow > 0.36f && delta < -3.0f) regIdx = 3;
    else if (delta < -1.8f || bodyLow > 0.26f) regIdx = 2;

    int phonIdx = 1; // 0:Whisper/Airy, 1:Natural, 2:Mix/Sustained, 3:Powerful Belt, 4:Fast/Edgy
    if      (karte.archetype == gz::v570::JPopVocalKarteAnalyzer::WhisperTransparent
             || (airShare > 0.32f && crest < 11.5f))         phonIdx = 0;
    else if (karte.archetype == gz::v570::JPopVocalKarteAnalyzer::FastSyllableVocalo
             || (crest > 15.2f && presShare > 0.42f))        phonIdx = 4;
    else if (karte.archetype == gz::v570::JPopVocalKarteAnalyzer::PowerfulBelting
             || karte.archetype == gz::v570::JPopVocalKarteAnalyzer::HighPressureRock
             || crest > 13.8f || effectiveSdDb > 5.5f)       phonIdx = 3;
    else if (karte.archetype == gz::v570::JPopVocalKarteAnalyzer::SilkyMixVoice
             || (midE > 0.34f && effectiveSdDb < 4.2f))      phonIdx = 2;

    asVoiceRegIdx.store  (regIdx,  std::memory_order_relaxed);
    asVoicePhonIdx.store (phonIdx, std::memory_order_relaxed);

    // ---- v5.7.0 SING mode: J-Pop学・歌ってみた・音声学に基づく12カルテ精密チェーン構築 ----
    if (! isTalkSetup)
    {
        // 1) level: 息継ぎ無音に惑わされない純粋歌唱レベルから -16 dBFS へ正確に整える
        setP ("makeup", juce::jlimit (0.0f, 12.0f, -16.0f - effectiveRmsDb));

        // 2) J-Pop 黄金則 1176(ピークキャッチ c1) + LA-2A(滑らかレベリング c2) 直列コンプ配分
        float c1 = crest > 15.0f ? 54.0f : crest > 11.0f ? 44.0f : 32.0f;
        float c2 = crest > 15.0f ? 42.0f : crest > 11.0f ? 35.0f : 28.0f;
        if (karte.archetype == gz::v570::JPopVocalKarteAnalyzer::WhisperTransparent)
        {
            // ウィスパー系は1176の速い潰しを控え、LA-2Aと上向きリフターで息の抑揚を生かす
            c1 = juce::jmin (c1, 28.0f);
            c2 = juce::jmax (c2, 38.0f);
        }
        else if (karte.archetype == gz::v570::JPopVocalKarteAnalyzer::AcousticNatural)
        {
            c1 *= 0.85f;
        }
        if (effectiveSdDb > 4.8f) c2 += 8.0f;
        setP ("comp1", juce::jlimit (0.0f, 70.0f, c1));
        setP ("comp2", juce::jlimit (0.0f, 70.0f, c2));

        const float atkMs = (phonIdx == 0) ? 14.0f : (phonIdx == 4) ? 4.5f : (phonIdx >= 3) ? 6.5f : 9.0f;
        const float relMs = (phonIdx == 0) ? 195.0f : (phonIdx == 4) ? 88.0f : (phonIdx == 3) ? 112.0f : 145.0f;
        setP ("attack",  atkMs);
        setP ("release", relMs);
        setP ("ride_amt", juce::jlimit (18.0f, 52.0f, 20.0f + effectiveSdDb * 4.0f));
        // v8.3.0: 歌自動AI学習はユーザーの「つぶさない(crush_on)」を勝手に上書きしない！

        // 3) 12帯域ファイン解析(400Hz箱鳴り・2.98kHzシンガーズフォルマント vs 4.1kHz外耳道痛覚)を融合した補正＆艶EQ
        const float boxExtraCut = juce::jlimit (0.0f, 2.2f, (karte.boxinessExcessDb - 2.0f) * 0.45f);
        const float harshExtraCut = juce::jlimit (0.0f, 2.4f, (-karte.singerFormantRatioDb - 1.5f) * 0.45f);
        const float sfExtraLift   = juce::jlimit (-0.6f, 1.4f, (1.0f - karte.singerFormantRatioDb) * 0.25f);

        setP ("lowcut", juce::jlimit (70.0f, 122.0f, 80.0f + rumble * 400.0f
                                    + (karte.meanF0Hz >= 270.0f ? 10.0f : 0.0f)));
        setP ("mud",   -juce::jlimit (0.0f, 8.5f, (mudRatio - 0.34f) * 21.0f + boxExtraCut));
        setP ("harsh", -juce::jlimit (0.0f, 7.5f, (presShare - 0.40f) * 19.0f + harshExtraCut));
        setP ("presence", juce::jlimit (0.4f, 3.6f, (0.30f - presShare) * 10.0f + 1.1f + sfExtraLift));
        setP ("air",   juce::jlimit (0.5f, 4.5f, (0.28f - airShare) * 18.0f + 0.8f
                                   + (karte.archetype == gz::v570::JPopVocalKarteAnalyzer::HuskySmokyEmo ? -0.4f : 0.2f)));
        // 胴の鳴っている声(bodyLow>=0.17)には 0% = 何も足さない（dsp_autoset 完全整合）
        setP ("drive", juce::jlimit (0.0f, 22.0f, (0.17f - bodyLow) * 240.0f));

        // 4) 動的共振おさえ(res_amt) ＆ 鼻声イキミ(1.1kHz)/刺さり(3.9kHz)/箱鳴り(400Hz)への Smart Dynamic EQ 自動連動
        const float resTarget = juce::jlimit (14.0f, 52.0f,
            16.0f + juce::jmax (0.0f, mudRatio - 0.32f) * 38.0f
                  + juce::jmax (0.0f, presShare - 0.38f) * 44.0f
                  + juce::jmax (0.0f, karte.nasalIkimiExcessDb - 1.8f) * 2.8f);
        setP ("res_amt", resTarget);
        if (mudRatio > 0.42f || presShare > 0.46f || karte.nasalIkimiExcessDb > 2.5f || karte.boxinessExcessDb > 3.0f)
        {
            setP ("seq_on",     1.0f);
            setP ("seq_mode",   0.0f);
            setP ("seq_amount", juce::jlimit (20.0f, 46.0f,
                22.0f + juce::jmax (0.0f, mudRatio + presShare - 0.74f) * 48.0f
                      + juce::jmax (0.0f, karte.nasalIkimiExcessDb - 1.5f) * 3.0f));
        }

        // 5) 日本語サ行ディエッサー ＋ 環境ノイズ（AI学習は勝手にONにしない）
        setP ("deess", juce::jlimit (18.0f, 56.0f, sibShare * 125.0f));
        const float dn = floorDb > -50.0f ? 38.0f : floorDb > -65.0f ? 26.0f : 18.0f;
        setP ("denoise", dn);
        setP ("hum_amt",  80.0f);
        setP ("cons_amt", juce::jlimit (12.0f, 38.0f, 22.0f + (0.28f - presShare) * 28.0f
                                      + (phonIdx == 4 ? 6.0f : 0.0f)));
        setP ("br_amt",   (phonIdx == 0) ? 16.0f : juce::jlimit (0.0f, 14.0f, (0.26f - airShare) * 32.0f + 4.0f));
        setP ("ring",     juce::jlimit (8.0f, 28.0f, 14.0f + (0.30f - presShare) * 28.0f));

        // 6) v8.3.0 足し算設計: リバーブ(0%・OFF)・立体ハロー(0%)・語尾ビブラート(OFF)・歌うま強制作動なし！
        setP ("sustain", (phonIdx == 0 || phonIdx == 2) ? 18.0f : 12.0f);
        setP ("width",   0.0f);
        setP ("doubler", 0.0f);
        setP ("delay",   0.0f);
        setP ("revsize", 36.0f);
        setP ("revmix",  0.0f);
        setP ("revon",   0.0f);
        setP ("mix",     100.0f);
        setP ("argon_velvet", juce::jlimit (10.0f, 44.0f, 20.0f + (0.17f - bodyLow) * 140.0f));
        setP ("argon_focus",  juce::jlimit (14.0f, 48.0f, 24.0f + (0.30f - presShare) * 80.0f));
        setP ("argon_silk",   juce::jlimit (12.0f, 52.0f, 22.0f + (0.28f - airShare) * 90.0f));
        setP ("argon_halo",   0.0f);

        if (! livePreview)
        {
            const int recSafu = brokenMicSafuCanceller.recommendedModeFromObservation();
            if (recSafu > 0)
                micSafuMode.store (juce::jmax (micSafuMode.load (std::memory_order_relaxed), recSafu),
                                   std::memory_order_relaxed);
            asBrightDb.store (delta);
            asSibPct.store (100.0f * sibShare);
            int r = delta > 2.0f ? 10 : delta < -2.0f ? 11 : 12;
            if (floorDb > -62.0f) r += 100;                          // noisy room: suggest LEARN
            autoSetupResult.store (r);
        }
        return;
    }

    // ---- TALK mode: 話し声・雑談・実況向けの無音免疫・明瞭化チェーン ----
    setP ("lowcut", juce::jlimit (75.0f, 125.0f, 82.0f + rumble * 400.0f));
    setP ("mud",   -juce::jlimit (0.0f, 8.5f, (mudRatio - 0.34f) * 22.0f
                                + juce::jlimit (0.0f, 2.0f, (karte.boxinessExcessDb - 2.0f) * 0.4f)));
    setP ("harsh", -juce::jlimit (0.0f, 7.0f, (presShare - 0.4f) * 20.0f));
    setP ("deess",  juce::jlimit (0.0f, 60.0f, sibShare * 130.0f));
    setP ("air",    juce::jlimit (0.0f, 4.5f, (0.28f - airShare) * 18.0f));
    setP ("res_amt", juce::jlimit (16.0f, 48.0f, 18.0f + juce::jmax (0.0f, mudRatio - 0.32f) * 38.0f));
    setP ("ride_amt", juce::jlimit (22.0f, 54.0f, 26.0f + effectiveSdDb * 4.0f));

    setP ("denoise", juce::jlimit (0.0f, 40.0f, asPeak.load() < 0.2f ? 30.0f : 20.0f));
    setP ("hum_amt",  80.0f);
    setP ("cons_amt", juce::jlimit (24.0f, 48.0f, 34.0f + (0.28f - presShare) * 25.0f));

    setP ("revmix", 0.0f);
    setP ("revon",  0.0f);
    setP ("delay",  0.0f);

    setP ("argon_velvet", juce::jlimit (8.0f, 36.0f, 16.0f + (0.17f - bodyLow) * 120.0f));
    setP ("argon_focus",  juce::jlimit (18.0f, 48.0f, 30.0f + (0.30f - presShare) * 80.0f));
    setP ("argon_silk",   juce::jlimit (10.0f, 38.0f, 16.0f + (0.28f - airShare) * 80.0f));
    setP ("argon_halo",   0.0f);
    if (! livePreview)
    {
        const int recSafu = brokenMicSafuCanceller.recommendedModeFromObservation();
        if (recSafu > 0)
            micSafuMode.store (juce::jmax (micSafuMode.load (std::memory_order_relaxed), recSafu),
                               std::memory_order_relaxed);
    }

    if (! livePreview)
    {
        int nearest = -1;
        asBrightDb.store (delta);
        asSibPct.store (100.0f * sibShare);
        if      (delta >  2.0f) nearest = 0;   // bright/condenser-ish
        else if (delta < -2.0f) nearest = 1;   // warm/dynamic-ish
        else                    nearest = 2;   // neutral
        autoSetupResult.store (nearest);
    }
}

// v1.4.0 Krumhansl-Schmuckler key finding. Correlates the captured chroma with
// the 24 major/minor probe-tone profiles; the best Pearson r gives tonic+mode.
// v1.4.0 P5: runs the (heavy) autocorrelation + chroma binning over the captured
// audio ONCE, on the message thread, after the scan window has filled. This is the
// work that used to run inside processBlock; moving it here keeps the audio callback
// real-time safe (no multi-millisecond burst -> no crackle at small buffer sizes).
void VocalGzzioProcessor::finalizeKeyScanIfReady()
{
    if (! keyCaptureReady.load (std::memory_order_acquire) || keyAnalyzed)
        return;
    keyAnalyzed = true;

    const int total = juce::jmin ((int) keyCaptureBuf.size(), keyCaptureWrite.load());
    const double sr = currentSampleRate > 0.0 ? currentSampleRate : 48000.0;
    for (auto& c : chromaSum) c.store (0.0);
    if (total < 2048) return;

    // Decimate to ~12 kHz first (voice fundamentals sit well below its Nyquist).
    // This shrinks the autocorrelation ~16x so the whole scan is analysed in a few
    // tens of ms on the message thread -- no audio-thread burst, no UI stall.
    const int D = juce::jlimit (1, 8, (int) std::lround (sr / 12000.0));
    const double dsr = sr / D;
    const int dn = total / D;
    std::vector<float> dec ((size_t) dn, 0.0f);
    for (int i = 0; i < dn; ++i)
    {
        float acc = 0.0f;
        for (int k = 0; k < D; ++k) acc += keyCaptureBuf[(size_t) (i * D + k)];
        dec[(size_t) i] = acc / (float) D;               // boxcar decimation (cheap anti-alias)
    }

    const int win = juce::jmin (1024, dn);
    const int hop = win;                                  // no overlap (histogram needs coverage, not density)
    const int minLag = juce::jmax (2, (int) (dsr / 1200.0));   // up to 1200 Hz
    const int maxLag = juce::jmin (win - 1, (int) (dsr / 70.0)); // down to 70 Hz
    if (maxLag <= minLag + 1) return;

    for (int start = 0; start + win <= dn; start += hop)
    {
        const float* w = dec.data() + start;
        double e = 0.0;
        for (int i = 0; i < win; ++i) e += (double) w[i] * w[i];
        if (e <= win * 1e-5) continue;                    // silence gate

        double bestV = 0.0; int bestLag = 0;
        for (int lag = minLag; lag < maxLag; ++lag)
        {
            double s = 0.0;
            for (int i = 0; i + lag < win; ++i) s += (double) w[i] * w[i + lag];
            if (s > bestV) { bestV = s; bestLag = lag; }
        }
        if (bestLag > 0)
        {
            const double f = dsr / (double) bestLag;
            if (f >= 70.0 && f <= 1200.0)
            {
                const double midi = 69.0 + 12.0 * std::log2 (f / 440.0);
                const int    pc   = ((int) std::llround (midi) % 12 + 12) % 12;
                chromaSum[pc].store (chromaSum[pc].load() + std::sqrt (e));
            }
        }
    }
}

bool VocalGzzioProcessor::getKeyResult (int& tonic, bool& isMinor, float& confidence)
{
    finalizeKeyScanIfReady();   // message-thread: analyse the capture on first call

    double chroma[12];
    double total = 0.0;
    for (int i = 0; i < 12; ++i) { chroma[i] = chromaSum[i].load(); total += chroma[i]; }
    if (total < 1e-6) return false;

    static const double MAJ[12] = { 6.35,2.23,3.48,2.33,4.38,4.09,2.52,5.19,2.39,3.66,2.29,2.88 };
    static const double MIN[12] = { 6.33,2.68,3.52,5.38,2.60,3.53,2.54,4.75,3.98,2.69,3.34,3.17 };

    const double cMean = total / 12.0;
    auto corr = [&] (const double* prof, int shift)
    {
        double pMean = 0.0; for (int i = 0; i < 12; ++i) pMean += prof[i]; pMean /= 12.0;
        double num = 0.0, dc = 0.0, dp = 0.0;
        for (int i = 0; i < 12; ++i)
        {
            const double cv = chroma[(i + shift) % 12] - cMean;
            const double pv = prof[i] - pMean;
            num += cv * pv; dc += cv * cv; dp += pv * pv;
        }
        return (dc > 0.0 && dp > 0.0) ? num / std::sqrt (dc * dp) : -1.0;
    };

    double best = -2.0; int bestKey = 0; bool bestMinor = false;
    for (int k = 0; k < 12; ++k)
    {
        const double rMaj = corr (MAJ, k);
        if (rMaj > best) { best = rMaj; bestKey = k; bestMinor = false; }
        const double rMin = corr (MIN, k);
        if (rMin > best) { best = rMin; bestKey = k; bestMinor = true; }
    }
    tonic = bestKey; isMinor = bestMinor;
    confidence = (float) juce::jlimit (0.0, 1.0, best);
    return true;
}

// bands for resonances that stick out above the spectral average and ducks them
// only while they are prominent. Manual mode lets the user place up to 3 bands.
void VocalGzzioProcessor::processSmartEQ (juce::AudioBuffer<float>& buffer)
{
    if (apvts.getRawParameterValue ("seq_on")->load() < 0.5f)
    {
        // relax gently when switched off
        for (int b = 0; b < seqBands; ++b)
        {
            seqCut[b] *= 0.9f; seqTarget[b] = 0.0f;
            seqCutUI[b].store (seqCut[b]);
        }
        meterSEQ.store (meterSEQ.load() * 0.9f);
        return;
    }

    const double sr    = currentSampleRate;
    const int    numCh = buffer.getNumChannels();
    const int    numSamples = buffer.getNumSamples();
    const int    mode  = (int) apvts.getRawParameterValue ("seq_mode")->load();   // 0 auto, 1 manual

    // ---- band configuration for this block ----
    int   N = seqBands;
    float wantF[seqBands], maxCut[seqBands], tiltDb[seqBands], qArr[seqBands];
    float Q, threshOff, ratio;

    auto pval = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    if (mode == 0)   // AUTO
    {
        N = seqBands;
        const float autoF[seqBands] = { 315.f, 630.f, 1250.f, 2500.f, 5000.f, 8000.f };
        const float amount = juce::jlimit (0.0f, 1.0f, pval ("seq_amount") * 0.01f);
        const float focus  = juce::jlimit (0.0f, 1.0f, pval ("seq_focus")  * 0.01f);
        Q         = 1.0f + focus * 3.0f;          // wider .. narrower
        threshOff = 9.0f - focus * 8.0f;          // easier to trigger at high focus
        ratio     = 0.7f;
        for (int b = 0; b < N; ++b)
        {
            wantF[b]  = autoF[b];
            maxCut[b] = amount * 12.0f;           // up to 12 dB
            tiltDb[b] = std::log2 (autoF[b] / 1500.0f) * 1.5f;   // highs trigger a bit more
            qArr[b]   = Q;
        }
    }
    else             // MANUAL (3 bands, F6-style: per-band freq 20Hz..20kHz / depth -15..+15dB / Q)
    {
        N = 3;
        const float maxEqHz = juce::jmin (20000.0f, (float) (sr * 0.46));
        wantF[0]  = juce::jlimit (20.0f, maxEqHz, pval ("seq_f1"));
        wantF[1]  = juce::jlimit (20.0f, maxEqHz, pval ("seq_f2"));
        wantF[2]  = juce::jlimit (20.0f, maxEqHz, pval ("seq_f3"));
        maxCut[0] = pval ("seq_d1"); maxCut[1] = pval ("seq_d2"); maxCut[2] = pval ("seq_d3");
        qArr[0]   = juce::jlimit (0.5f, 8.0f, pval ("seq_q1"));
        qArr[1]   = juce::jlimit (0.5f, 8.0f, pval ("seq_q2"));
        qArr[2]   = juce::jlimit (0.5f, 8.0f, pval ("seq_q3"));
        Q = qArr[0]; threshOff = 4.0f; ratio = 0.8f;
        for (int b = 0; b < N; ++b) tiltDb[b] = 0.0f;
    }

    // rebuild detector coeff only when a band's centre frequency changed
    for (int b = 0; b < N; ++b)
        if (std::abs (wantF[b] - seqFreqHz[b]) > 0.5f)
        {
            seqFreqHz[b] = wantF[b];
            *seqDet[b].coefficients = ACoefs::makeBandPass (sr, seqFreqHz[b], 1.2f);   // v2.8.0: 確保なし
        }

    // ---- sample loop ----
    float* L = buffer.getWritePointer (0);
    float* R = numCh > 1 ? buffer.getWritePointer (1) : nullptr;

    int idx = 0;
    for (int n = 0; n < numSamples; ++n)
    {
        const float det = R ? 0.5f * (L[n] + R[n]) : L[n];

        for (int b = 0; b < N; ++b)
        {
            const float d  = seqDet[b].processSample (det);
            const float ad = std::abs (d);
            seqEnv[b] += (ad > seqEnv[b] ? seqEnvAtk : seqEnvRel) * (ad - seqEnv[b]);
        }

        if ((idx & 31) == 0)
        {
            const int eraEq = (legacyEcoGate.load (std::memory_order_relaxed) && legacyVersionId.load (std::memory_order_relaxed) > 0)
                                  ? legacyVersionEra.load (std::memory_order_relaxed) : 820;
            const bool directManualEq = (mode == 1 && eraEq >= 820);
            // spectral average of the active bands (dB)
            float sumDb = 0.0f, lvl[seqBands];
            for (int b = 0; b < N; ++b) { lvl[b] = 20.0f * std::log10 (juce::jmax (seqEnv[b], 1e-6f)); sumDb += lvl[b]; }
            const float avgDb = sumDb / (float) N;

            float maxc = 0.0f;
            for (int b = 0; b < N; ++b)
            {
                if (directManualEq)
                {
                    // v8.2.0: 手動モード時は20Hz〜20kHz全域でユーザーの指定dB（カット+15dB〜ブースト-15dB）がそのまま直接効くフルレンジ手動パラメトリックEQとして動作
                    seqTarget[b] = juce::jlimit (-15.0f, 15.0f, maxCut[b]);
                }
                else
                {
                    const float eff    = lvl[b] + tiltDb[b];
                    const float excess = eff - avgDb - threshOff;
                    seqTarget[b] = excess > 0.0f ? juce::jmin (excess * ratio, juce::jmax (0.0f, maxCut[b])) : 0.0f;
                }

                // rebuild the peak coeff when the applied gain or Q moved enough
                if (std::abs (seqCut[b] - seqApplied[b]) > 0.05f
                     || std::abs (qArr[b] - seqAppliedQ[b]) > 0.02f)
                {
                    // v2.8.0: 32サンプルごとに new していた。確保なしの形へ。
                    const auto co = ACoefs::makePeakFilter (sr, seqFreqHz[b], qArr[b],
                                        juce::Decibels::decibelsToGain (-seqCut[b]));
                    *seqPeakL[b].coefficients = co;
                    *seqPeakR[b].coefficients = co;
                    seqApplied[b]  = seqCut[b];
                    seqAppliedQ[b] = qArr[b];
                }
                maxc = juce::jmax (maxc, std::abs (seqCut[b]));
            }
            meterSEQ.store (juce::jlimit (0.0f, 1.0f, maxc / 12.0f));
        }

        // smooth each cut toward its target (fast down-to-cut, slower release)
        for (int b = 0; b < N; ++b)
        {
            const float df = seqTarget[b] - seqCut[b];
            seqCut[b] += (df > 0.0f ? seqEnvAtk : seqEnvRel) * df;
        }

        // apply the peak filters in cascade
        float xL = L[n], xR = R ? R[n] : 0.0f;
        for (int b = 0; b < N; ++b)
        {
            xL = seqPeakL[b].processSample (xL);
            if (R) xR = seqPeakR[b].processSample (xR);
        }
        // guard against denormals / non-finite
        if (! std::isfinite (xL)) xL = 0.0f;
        L[n] = xL;
        if (R) { if (! std::isfinite (xR)) xR = 0.0f; R[n] = xR; }

        ++idx;
    }

    // mirror band state for the UI graph (display only, once per block)
    seqBandsUI.store (N);
    seqQUI.store (Q);
    for (int b = 0; b < seqBands; ++b)
    {
        seqCutUI [b].store (b < N ? seqCut[b] : 0.0f);
        seqFreqUI[b].store (seqFreqHz[b]);
        seqQBandUI[b].store (b < N ? qArr[b] : Q);
    }
}

//==============================================================================
void VocalGzzioProcessor::readTunerBuffer (std::vector<float>& dest) const
{
    dest.resize (tunerSize);
    // 音声処理は待たせない。描画側がコピー中の更新を検知したら取り直す。
    for (int attempt = 0; attempt < 3; ++attempt)
    {
        const unsigned before = tunerSequence.load (std::memory_order_acquire);
        if ((before & 1u) != 0) continue;
        const int pos = tunerPos.load (std::memory_order_acquire);
        for (int i = 0; i < tunerSize; ++i)
            dest[(size_t) i] = tunerBuf[(pos + i) % tunerSize].load (std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_acquire);
        if (before == tunerSequence.load (std::memory_order_acquire)) return;
    }
    std::fill (dest.begin(), dest.end(), 0.0f);
}

//==============================================================================
void VocalGzzioProcessor::readAnalyzerBuffer (std::vector<float>& dest) const
{
    dest.resize (analyzerSize);
    const int pos = analyzerPos.load (std::memory_order_acquire);
    for (int i = 0; i < analyzerSize; ++i)
        dest[(size_t) i] = analyzerBuf[(pos + i) % analyzerSize];
}

//==============================================================================
juce::AudioProcessorEditor* VocalGzzioProcessor::createEditor()
{
    return new VocalGzzioEditor (*this);
}

// ---- v1.5.0 state: params + learned denoise profile in one XML ----
//==============================================================================
// v2.1.0 MIDIスイッチ
// オーディオスレッド側: MIDIを見て「学習」か「実行待ちフラグ」だけを立てる。
// ロック・確保・ホスト通知は一切しない。実際の切替は handleAsyncUpdate で。
void VocalGzzioProcessor::processMidiSwitches (juce::MidiBuffer& midi)
{
    if (midi.getNumEvents() == 0) return;

    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        int type = 0, num = -1, ch = 0; bool press = false, release = false;

        if (m.isNoteOn())            { type = 1; num = m.getNoteNumber();      ch = m.getChannel(); press = true; }
        else if (m.isNoteOff())      { type = 1; num = m.getNoteNumber();      ch = m.getChannel(); release = true; }
        else if (m.isController())   { type = 2; num = m.getControllerNumber(); ch = m.getChannel();
                                       press   = m.getControllerValue() >= 64;
                                       release = m.getControllerValue() <  64; }
        else continue;

        // --- 学習モード: 次に来た操作(NoteOn/CCの押し込み)を割り当てる ---
        const int armed = midiLearnArmed.load();
        if (armed >= 0 && armed < kMidiSlots && press)
        {
            midiMap[armed].type.store (type);
            midiMap[armed].num .store (num);
            midiMap[armed].ch  .store (ch);
            midiCcOn[armed] = true;              // 割当直後の同じ押下では発火させない
            midiLearnArmed.store (-1);
            midiUiDirty.fetch_add (1);
            markStateDirty();                    // 割当は自動保存にも載せる
            continue;
        }

        // --- 割当と照合(チャンネル不問)。押した瞬間だけ発火(エッジ検出) ---
        for (int s = 0; s < kMidiSlots; ++s)
        {
            if (midiMap[s].type.load() != type || midiMap[s].num.load() != num) continue;
            if (press && ! midiCcOn[s])
            {
                midiCcOn[s] = true;
                midiPending.fetch_or (1u << s);
                triggerAsyncUpdate();
            }
            else if (release)
                midiCcOn[s] = false;
        }
    }
}

// メッセージスレッド側: フラグの立ったスロットのアクションを安全に実行する
void VocalGzzioProcessor::handleAsyncUpdate()
{
    const juce::uint32 pend = midiPending.exchange (0);
    if (pend == 0) return;

    auto toggleBool = [this] (const char* id)
    {
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->getValue() > 0.5f ? 0.0f : 1.0f);
    };
    auto cycleChoice = [this] (const char* id, int count, int step)
    {
        if (auto* p = apvts.getParameter (id))
        {
            const int cur  = (int) apvts.getRawParameterValue (id)->load();
            const int next = ((cur + step) % count + count) % count;
            p->setValueNotifyingHost (apvts.getParameterRange (id).convertTo0to1 ((float) next));
        }
    };

    for (int s = 0; s < kMidiSlots; ++s)
    {
        if ((pend & (1u << s)) == 0) continue;
        switch (midiMap[s].act.load())
        {
            case maAB:      abSwitch (1 - abCurrent.load());          break;
            case maRevOn:   toggleBool ("revon");                     break;
            case maRevType: cycleChoice ("rev_type", kHeyaFirst, +1); break;
            case maJnOn:    toggleBool ("jn_on");                     break;
            case maJnSolo:  toggleBool ("jn_solo");                   break;
            case maJnHarm:  cycleChoice ("jn_harm", 18, +1);          break;
            case maAtOn:    toggleBool ("at_on");                     break;
            case maVcOn:    toggleBool ("vc_on");                     break;
            case maDlyOn:   toggleBool ("dly_on");                    break;
            case maKeyUp:   cycleChoice ("at_key", 12, +1);           break;
            case maKeyDown: cycleChoice ("at_key", 12, -1);           break;
            default: break;
        }
    }
}

// v2.1.0 A/B(プロセッサ所有): 今の全状態を現スロットへ保存してから相手を読む。
// エディタが閉じていてもMIDIで切り替えられる。空のスロットへは「音を変えない」。
void VocalGzzioProcessor::abSwitch (int target)
{
    const juce::ScopedLock stateSl (stateTreeLock);
    target = juce::jlimit (0, 1, target);
    const int cur = abCurrent.load();
    if (target == cur) return;

    omitAbInState = true;                  // v2.8.0: 入れ子を防ぐ
    getStateInformation (abSlot[cur]);
    omitAbInState = false;

    // MIDI割当は「機材の設定」なのでA/Bでは入れ替えない(古い割当の復活を防ぐ)
    int keep[kMidiSlots][4];
    for (int s = 0; s < kMidiSlots; ++s)
    {
        keep[s][0] = midiMap[s].act.load();  keep[s][1] = midiMap[s].type.load();
        keep[s][2] = midiMap[s].num.load();  keep[s][3] = midiMap[s].ch.load();
    }

    auto& t = abSlot[target];
    suppressDeviceRestore = true;          // 配信先(機材設定)は持ち越す
    if (t.getSize() > 0)
        setStateInformation (t.getData(), (int) t.getSize());
    suppressDeviceRestore = false;

    for (int s = 0; s < kMidiSlots; ++s)
    {
        midiMap[s].act.store (keep[s][0]);  midiMap[s].type.store (keep[s][1]);
        midiMap[s].num.store (keep[s][2]);  midiMap[s].ch.store (keep[s][3]);
    }

    abCurrent.store (target);
    abUiDirty.fetch_add (1);
}

void VocalGzzioProcessor::abCopyToOther()
{
    const juce::ScopedLock stateSl (stateTreeLock);
    omitAbInState = true;                  // v2.8.0: 入れ子を防ぐ
    getStateInformation (abSlot[abCurrent.load() == 0 ? 1 : 0]);
    omitAbInState = false;
    abUiDirty.fetch_add (1);
}

std::unique_ptr<juce::XmlElement> VocalGzzioProcessor::makeStateXml()
{
    const juce::ScopedLock stateSl (stateTreeLock);
    auto root = std::make_unique<juce::XmlElement> ("VOCALGZZIO");
    root->setAttribute ("ver", 4);   // v3.0-c: 3 以降は「直ったサビリフト」
                                     // v4.0.0: 4 以降は「学びなおし既定ON」
    root->setAttribute ("savedAtMs", juce::String (juce::Time::currentTimeMillis()));
    if (auto params = apvts.copyState().createXml())
        root->addChildElement (params.release());
    auto* d = root->createNewChildElement ("DENOISE");
    d->setAttribute ("learned", dnLearnedShared.load());
    d->setAttribute ("validation", dnProfileValidation.load());
    for (int b = 0; b < 4; ++b)
    {
        d->setAttribute ("f" + juce::String (b), (double) dnFloorShared[b].load());
        const float w = dnWarmHintShared[b].load (std::memory_order_relaxed);
        if (std::isfinite (w) && w >= 1.5e-5f && w <= 0.05f)
            d->setAttribute ("w" + juce::String (b), (double) w);
    }

    // v2.2.0/v4.6.0 配信出力 ＆ 入出力ルーティングの設定
    auto* so = root->createNewChildElement ("STREAMOUT");
    so->setAttribute ("on", streamWanted ? 1 : 0);
    so->setAttribute ("dev", streamDevWanted);
    so->setAttribute ("user_cfg", streamUserConfigured ? 1 : 0);
    so->setAttribute ("route", inputRouteMode.load (std::memory_order_relaxed));
    so->setAttribute ("auto_ch", autoCenterCh.load (std::memory_order_relaxed));
    so->setAttribute ("mono", outputMonoMode.load (std::memory_order_relaxed) ? 1 : 0);
    so->setAttribute ("smono", streamOut.isForceMono() ? 1 : 0);
    so->setAttribute ("mon_mute", monitorMute.load (std::memory_order_relaxed) ? 1 : 0);

    // v2.8.0 ★A/Bのもう片方を保存する。
    // これまで abSlot[] はメモリの中だけにあり、保存していなかった。そのため
    // 「Aで作る → A→Bで写す → Aを詰める → 保存して開き直す」と **Bが空** に
    // なり、Bを押しても(空スロットは音を変えない仕様なので)無反応だった。
    // 作り比べた片方が消えるのは実作業でいちばん困るので、載せることにした。
    if (! omitAbInState)
    {
        auto* ab = root->createNewChildElement ("AB");
        ab->setAttribute ("cur", abCurrent.load());
        for (int s = 0; s < 2; ++s)
            if (abSlot[s].getSize() > 0)
                ab->setAttribute ("s" + juce::String (s), abSlot[s].toBase64Encoding());
    }

    // v2.1.0 MIDIスイッチの割当(プロジェクト・自動保存の両方に載る)
    auto* mm = root->createNewChildElement ("MIDIMAP");
    for (int s = 0; s < kMidiSlots; ++s)
    {
        auto* e = mm->createNewChildElement ("SLOT");
        e->setAttribute ("act",  midiMap[s].act.load());
        e->setAttribute ("type", midiMap[s].type.load());
        e->setAttribute ("num",  midiMap[s].num.load());
        e->setAttribute ("ch",   midiMap[s].ch.load());
    }

    // v4.6.0 へやカスタムIRパス保存
    const auto irPath = getCustomIrPath();
    if (hasCustomIr() && irPath.isNotEmpty())
    {
        auto* h = root->createNewChildElement ("HEYA");
        h->setAttribute ("customIr", irPath);
    }

    // 🕰️ 歴代バージョン呼び出し状態（世代タイムマシン＆省負荷ゲート）
    {
        auto* lv = root->createNewChildElement ("LEGACY_VER");
        lv->setAttribute ("id",  legacyVersionId.load (std::memory_order_relaxed));
        lv->setAttribute ("era", legacyVersionEra.load (std::memory_order_relaxed));
        lv->setAttribute ("eco", legacyEcoGate.load (std::memory_order_relaxed) ? 1 : 0);
    }

    // v5.1.0〜v5.3.0 サビ自動検知・名機マイクモデリング・リップノイズ除去・声ポケット掘削・伴奏連動ライダー・部屋鳴り除去・息継ぎ＆Velvet保護・ささやき浮上＆ダイヤ高域・音程追従スイートスポット・骨伝導モニター補正・歌枠セットリスト状態
    {
        auto* s51 = root->createNewChildElement ("STAGE_V51");
        s51->setAttribute ("autoChorus",   autoChorusMode.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("micModel",     micModelMode.load (std::memory_order_relaxed));
        s51->setAttribute ("lipDeclick",   lipDeclickOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("bgmUnmask",    bgmUnmaskOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("bgmRider",     bgmVocalRiderOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("roomDereverb", roomDereverbOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("breathCtrl",   breathControlOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("upwardAir",    upwardAirOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("pitchSweet",   pitchSweetSpotOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("singerCue",    singerCueMonitorOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("tailVibrato",  tailVibratoOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("vowelAlign",   vowelAlignOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("onsetGroove",  onsetGrooveOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("mixBridge",    mixVoiceBridgeOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("pitchLatMode4", pitchLatMode.load (std::memory_order_relaxed));
        s51->setAttribute ("vcFormLink",   vcFormAutoLink.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("syncOffsetMs", syncOffsetMs.load (std::memory_order_relaxed));
        s51->setAttribute ("globalHotkeys", globalHotkeysOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("chordFollowHarm", chordFollowHarmOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("appMonitorLocal", appAudioMonitorLocal.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("snsWatermark",    snsWatermarkOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("snsAvatarOn",     snsAvatarOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("bgmGuideMonitor", bgmGuideMonitorOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("bgmGuideLevel",   (double) bgmGuideMonitorLevel.load (std::memory_order_relaxed));
        s51->setAttribute ("vocalCharPreset", vocalCharPreset.load (std::memory_order_relaxed));
        s51->setAttribute ("micDistStab",     micDistStabilizerOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("symDoubler",      symphonicDoublerOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("autoApplause",    autoApplauseOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("vocalExprMode",   vocalExprMode.load (std::memory_order_relaxed));
        s51->setAttribute ("outVolPct",       (double) outputVolumePct.load (std::memory_order_relaxed));
        s51->setAttribute ("masterPrism",     masteringPrismMode.load (std::memory_order_relaxed));
        s51->setAttribute ("jpopPolish",      jpopPolishMode.load (std::memory_order_relaxed));
        s51->setAttribute ("karteArch",       karteArchetype.load (std::memory_order_relaxed));
        s51->setAttribute ("dawLiveEco",      dawLiveEcoMode.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("micSafuMode",     micSafuMode.load (std::memory_order_relaxed));
        s51->setAttribute ("intonationStab",  intonationStabOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("carbonEngine",    carbonEngineOn.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("syncroomLive",    syncroomLiveMode.load (std::memory_order_relaxed) ? 1 : 0);
        s51->setAttribute ("autoMcMode",      autoMcMode.load (std::memory_order_relaxed));
        s51->setAttribute ("syncGuardMode",   syncroomGuardMode.load (std::memory_order_relaxed));
        s51->setAttribute ("bnSpecialMode",   bnSpecialModeOn.load (std::memory_order_relaxed) ? 1 : 0);
        // v8.3.0: ゲームパッドカスタムボタン割当を保存
        {
            auto* gp = root->createNewChildElement ("GAMEPADMAP");
            for (int i = 0; i < gpSlotCount; ++i)
                gp->setAttribute ("s" + juce::String (i), gamepadActionMap[(size_t) i].load (std::memory_order_relaxed));
        }
        s51->setAttribute ("proSingV590",     1);
        s51->setAttribute ("proSingV600",     1);
        s51->setAttribute ("setlistCur",   currentSetlistIdx.load (std::memory_order_relaxed));
        const juce::ScopedLock sl (bgmMetaLock);
        if (snsAvatarClosedPath.isNotEmpty())
            s51->setAttribute ("snsAvatarClosed", snsAvatarClosedPath);
        if (snsAvatarOpenPath.isNotEmpty())
            s51->setAttribute ("snsAvatarOpen",   snsAvatarOpenPath);
        for (int s = 0; s < kNumCustomSe; ++s)
            s51->setAttribute ("customSe" + juce::String (s), customSePaths[(size_t) s]);
        for (const auto& item : setlistItems)
        {
            auto* el = s51->createNewChildElement ("SONG");
            el->setAttribute ("path",   item.filePath);
            el->setAttribute ("title",  item.title);
            el->setAttribute ("semi",   item.pitchSemi);
            el->setAttribute ("vc",     item.vocalCancel ? 1 : 0);
            el->setAttribute ("gain",   (double) item.bgmGainDb);
            el->setAttribute ("key",    item.detKey);
            el->setAttribute ("minor",  item.detMinor ? 1 : 0);
            el->setAttribute ("bpm",    item.detBpm);
            el->setAttribute ("velvet", (double) item.velvet);
            el->setAttribute ("focus",  (double) item.focus);
            el->setAttribute ("silk",   (double) item.silk);
            el->setAttribute ("halo",   (double) item.halo);
            el->setAttribute ("mic",    item.micModel);
            el->setAttribute ("revType", item.revType);
            el->setAttribute ("revMix", (double) item.revMix);
            el->setAttribute ("vcp",    item.vocalCharPreset);
            el->setAttribute ("guide",  item.guideMonitor ? 1 : 0);
        }
    }
    return root;
}

void VocalGzzioProcessor::applyStateXml (const juce::XmlElement& xml)
{
    const juce::ScopedLock stateSl (stateTreeLock);
    restoringState.store (true, std::memory_order_relaxed);
    // v3.1 ★状態を読み込むときは「使いかたごとの記憶」を必ず1回空振りさせる。
    //  読み込みで src_mode が変わると、次の呼び出しが
    //  「読み込む前の値」で「読み込んだばかりの記録」を上書きしてしまう。
    //  false にしておけば、次の1回は基準を取り直すだけで終わる。
    useModeArmed = false;
    auto swapParams = [this] (const juce::XmlElement& p)
    {
        replaceApvtsStateThreadSafe (juce::ValueTree::fromXml (p));
    };

    if (xml.hasTagName ("VOCALGZZIO"))
    {
        if (auto* p = xml.getChildByName (apvts.state.getType()))
            swapParams (*p);

        // ---- v3.0-c 古いプロジェクトは、昔の音のまま開く -------------------
        //  v3.0-c で「キャラ声を切るとサビリフトが残響に効かない」を直した。
        //  直したこと自体は正しいが、**すでに保存されている曲の音を変えては
        //  いけない**。保存に付いている ver が 3 未満なら、そのインスタンスだけ
        //  昔の動き(lift_legacy = ON)にして開く。
        //  新しく置いたときは既定の OFF ＝ 直った動きになる。
        //  ※ ver は保存時に必ず書かれるので、無いものは古いとみなす。
        if (xml.getIntAttribute ("ver", 0) < 3)
            if (auto* prm = apvts.getParameter ("lift_legacy"))
                prm->setValueNotifyingHost (1.0f);

        // v8.3.0: 部屋のノイズ測定データ(DENOISE)はハードウェア・部屋固有の共通プロファイル！
        //   A/B切替(suppressDeviceRestore)や、未学習(learned="0")のプリセット・トーンXML読込時に
        //   現在の学習済みノイズ床を勝手に消去・リセットしないよう完全保護する。
        if (auto* d = xml.getChildByName ("DENOISE"); d != nullptr && ! suppressDeviceRestore)
        {
            bool  learned = d->getBoolAttribute ("learned", false);
            if (! learned && dnLearnedShared.load (std::memory_order_relaxed))
            {
                // 既に部屋ノイズを学習済みなのに未学習XMLを読み込む場合は、既存の測定データを共有保持する
            }
            else
            {
            float f[4];
            for (int b = 0; b < 4; ++b)
                f[b] = (float) d->getDoubleAttribute ("f" + juce::String (b), 1e-5);

            // 新しい測定は音量だけで拒否しない。旧版の危険な学習は従来通り
            // 捨てる。NaN・無限大・範囲外の値は検証方式にかかわらず採用しない。
            const int validation = d->getIntAttribute ("validation", 0);
            bool validFloor = true;
            float loudest = 0.0f;
            for (float floor : f)
            {
                validFloor = validFloor && std::isfinite (floor) && floor >= 1e-6f && floor <= 0.5f;
                loudest = juce::jmax (loudest, floor);
            }
            const float minLearnedFloor =
                juce::Decibels::decibelsToGain (kDenoiseMinLearnedFloorDb) * 1.4f;
            const bool tooQuietFloor = loudest < minLearnedFloor;
            if (! validFloor || tooQuietFloor || (learned && validation < 1
                && juce::Decibels::gainToDecibels (loudest, -120.0f) > -45.0f))
            {
                learned = false;
                for (float& floor : f) floor = 1e-5f;
            }
            dnProfileValidation.store (learned ? validation : 0);

            dnLearnedShared.store (learned);
            for (int b = 0; b < 4; ++b)
            {
                dnFloorShared[b].store (f[b]);
                const float w = (! learned && d->hasAttribute ("w" + juce::String (b)))
                                    ? (float) d->getDoubleAttribute ("w" + juce::String (b), 0.0)
                                    : 0.0f;
                dnWarmHintShared[b].store ((std::isfinite (w) && w >= 1.5e-5f && w <= 0.05f) ? w : 0.0f,
                                           std::memory_order_relaxed);
            }
            dnProfilePending.store (true, std::memory_order_release);
            }
        }
        // v2.8.0: A/Bのもう片方を戻す。A/B切替そのものによる復元では触らない
        // (切替中に自分のスロットを上書きしてしまうため)。
        if (auto* ab = xml.getChildByName ("AB"); ab != nullptr && ! suppressDeviceRestore)
        {
            for (int s = 0; s < 2; ++s)
            {
                abSlot[s].reset();
                const auto b64 = ab->getStringAttribute ("s" + juce::String (s));
                if (b64.isNotEmpty()) abSlot[s].fromBase64Encoding (b64);
            }
            abCurrent.store (juce::jlimit (0, 1, ab->getIntAttribute ("cur", 0)));
            abUiDirty.fetch_add (1);
        }

        // v2.2.0: 配信先は「機材の設定」。A/B切替のたびに開き直すと音が途切れる
        // ので、A/B経由の復元では触らない(MIDI割当と同じ扱い)。
        if (auto* so = xml.getChildByName ("STREAMOUT"); so != nullptr && ! suppressDeviceRestore)
        {
            streamDevWanted      = so->getStringAttribute ("dev");
            streamWanted         = so->getIntAttribute ("on", 0) != 0;
            streamUserConfigured = so->getIntAttribute ("user_cfg", 0) != 0;
            inputRouteMode.store (juce::jlimit (0, 6, so->getIntAttribute ("route", 0)), std::memory_order_relaxed);
            if (so->hasAttribute ("auto_ch"))
                autoCenterCh.store (juce::jlimit (0, 7, so->getIntAttribute ("auto_ch", 0)), std::memory_order_relaxed);
            outputMonoMode.store (so->getIntAttribute ("mono", 0) != 0, std::memory_order_relaxed);
            streamOut.setForceMono (so->getIntAttribute ("smono", 0) != 0);
            monitorMute.store (so->getIntAttribute ("mon_mute", 0) != 0, std::memory_order_relaxed);
            // 単体起動版のときだけ、保存されていた配信先を開き直す（未設定時や通常スピーカーが誤って入っていた場合は VocalGzzio Driver (WDM) を自動接続）
            if (isStandalone())
            {
                if (! streamUserConfigured && ! gz::StreamOut::isVirtualLoopbackName (streamDevWanted))
                    streamDevWanted.clear();

                if (streamWanted && streamDevWanted.isNotEmpty())
                    streamOut.start (streamDevWanted, currentSampleRate);
                else if (! streamUserConfigured)
                    ensureStandaloneVirtualDriverActive();
                else
                    streamOut.stop();
            }
        }
        if (auto* mm = xml.getChildByName ("MIDIMAP"))   // v2.1.0
        {
            int s = 0;
            for (auto* e : mm->getChildIterator())
            {
                if (s >= kMidiSlots) break;
                midiMap[s].act .store (e->getIntAttribute ("act", 0));
                midiMap[s].type.store (e->getIntAttribute ("type", 0));
                midiMap[s].num .store (e->getIntAttribute ("num", -1));
                midiMap[s].ch  .store (e->getIntAttribute ("ch", 0));
                ++s;
            }
            midiUiDirty.fetch_add (1);
        }
        if (! suppressDeviceRestore)
        {
            if (auto* h = xml.getChildByName ("HEYA"))
            {
                const auto irPath = h->getStringAttribute ("customIr");
                if (irPath.isNotEmpty())
                    loadCustomIrFile (juce::File (irPath));
                else
                    clearCustomIrFile();
            }
            else
            {
                clearCustomIrFile();
            }

            if (auto* lv = xml.getChildByName ("LEGACY_VER"))
            {
                static constexpr int kEraMap[36] = { 820, 800, 700, 690, 680, 670, 660, 650, 640, 630, 620, 610, 600, 590, 580, 570, 560, 550, 541, 540, 530, 520, 510, 500, 490, 480, 460, 440, 433, 400, 310, 240, 200, 170, 130, 100 };
                const int rawId     = lv->getIntAttribute ("id",  0);
                int       loadedEra = juce::jlimit (100, 820, lv->getIntAttribute ("era", 820));
                int       loadedId  = juce::jlimit (0, 35, rawId);
                if (rawId <= 0)
                {
                    loadedId  = 0;
                    loadedEra = 820; // 最新版(id=0)が選ばれていた場合は v8.2.0 (era=820) へ自然昇格
                }
                else if (lv->hasAttribute ("era"))
                {
                    // 旧構成で保存されたプロジェクトも era 番号から現在の36世代IDへ正確にマッピングする
                    for (int i = 1; i < 36; ++i)
                    {
                        if (kEraMap[i] == loadedEra)
                        {
                            loadedId = i;
                            break;
                        }
                    }
                }
                else
                {
                    loadedEra = kEraMap[loadedId];
                }
                legacyVersionId.store  (loadedId,  std::memory_order_relaxed);
                legacyVersionEra.store (loadedEra, std::memory_order_relaxed);
                legacyEcoGate.store    (lv->getIntAttribute ("eco", 1) != 0, std::memory_order_relaxed);
            }
            else if (gz::isTestDataIsolated())
            {
                legacyVersionId.store  (0,    std::memory_order_relaxed);
                legacyVersionEra.store (820,  std::memory_order_relaxed);
                legacyEcoGate.store    (true, std::memory_order_relaxed);
            }

            if (auto* s51 = xml.getChildByName ("STAGE_V51"))
            {
                autoChorusMode.store     (s51->getIntAttribute ("autoChorus",   0) != 0, std::memory_order_relaxed);
                micModelMode.store       (juce::jlimit (0, 4, s51->getIntAttribute ("micModel", 0)), std::memory_order_relaxed);
                lipDeclickOn.store       (s51->getIntAttribute ("lipDeclick",   0) != 0, std::memory_order_relaxed);
                bgmUnmaskOn.store        (s51->getIntAttribute ("bgmUnmask",    0) != 0, std::memory_order_relaxed);
                bgmVocalRiderOn.store    (s51->getIntAttribute ("bgmRider",     0) != 0, std::memory_order_relaxed);
                roomDereverbOn.store     (s51->getIntAttribute ("roomDereverb", 0) != 0, std::memory_order_relaxed);
                breathControlOn.store    (s51->getIntAttribute ("breathCtrl",   0) != 0, std::memory_order_relaxed);
                upwardAirOn.store        (s51->getIntAttribute ("upwardAir",    0) != 0, std::memory_order_relaxed);
                pitchSweetSpotOn.store   (s51->getIntAttribute ("pitchSweet",   0) != 0, std::memory_order_relaxed);
                singerCueMonitorOn.store (s51->getIntAttribute ("singerCue",    0) != 0, std::memory_order_relaxed);
                tailVibratoOn.store      (s51->getIntAttribute ("tailVibrato",  0) != 0, std::memory_order_relaxed);
                vowelAlignOn.store       (s51->getIntAttribute ("vowelAlign",   0) != 0, std::memory_order_relaxed);
                onsetGrooveOn.store      (s51->getIntAttribute ("onsetGroove",  0) != 0, std::memory_order_relaxed);
                mixVoiceBridgeOn.store   (s51->getIntAttribute ("mixBridge",    0) != 0, std::memory_order_relaxed);
                // v5.1.2: 4段階化。旧3段階の保存値(0:10.6ms/1:21.3ms/2:42.6ms)は1つずらして同じ遅延へ移す
                if (s51->hasAttribute ("pitchLatMode4"))
                    pitchLatMode.store (juce::jlimit (0, kPitchLatModes - 1, s51->getIntAttribute ("pitchLatMode4", 2)), std::memory_order_relaxed);
                else if (s51->hasAttribute ("pitchLatMode"))
                    pitchLatMode.store (juce::jlimit (1, kPitchLatModes - 1, s51->getIntAttribute ("pitchLatMode", 1) + 1), std::memory_order_relaxed);
                else
                    pitchLatMode.store (2, std::memory_order_relaxed);
                vcFormAutoLink.store (s51->getIntAttribute ("vcFormLink", 0) != 0, std::memory_order_relaxed);
                syncOffsetMs.store   (juce::jlimit (-300, 300, s51->getIntAttribute ("syncOffsetMs", 0)), std::memory_order_relaxed);
                globalHotkeysOn.store (s51->getIntAttribute ("globalHotkeys", 1) != 0, std::memory_order_relaxed);
                chordFollowHarmOn.store    (s51->getIntAttribute ("chordFollowHarm", 1) != 0, std::memory_order_relaxed);
                appAudioMonitorLocal.store (s51->getIntAttribute ("appMonitorLocal", 0) != 0, std::memory_order_relaxed);
                snsWatermarkOn.store       (s51->getIntAttribute ("snsWatermark",    1) != 0, std::memory_order_relaxed);
                snsAvatarOn.store          (s51->getIntAttribute ("snsAvatarOn",     1) != 0, std::memory_order_relaxed);
                bgmGuideMonitorOn.store    (s51->getIntAttribute ("bgmGuideMonitor", 0) != 0, std::memory_order_relaxed);
                bgmGuideMonitorLevel.store (juce::jlimit (0.0f, 1.5f, (float) s51->getDoubleAttribute ("bgmGuideLevel", 0.65)), std::memory_order_relaxed);
                vocalCharPreset.store      (juce::jlimit (0, 4, s51->getIntAttribute ("vocalCharPreset", 0)), std::memory_order_relaxed);
                micDistStabilizerOn.store  (s51->getIntAttribute ("micDistStab", 0) != 0, std::memory_order_relaxed);
                symphonicDoublerOn.store   (s51->getIntAttribute ("symDoubler",  0) != 0, std::memory_order_relaxed);
                autoApplauseOn.store       (s51->getIntAttribute ("autoApplause", 0) != 0, std::memory_order_relaxed);
                if (autoApplauseOn.load (std::memory_order_relaxed))
                    ensureLiveSeBuilt (0);
                vocalExprMode.store        (juce::jlimit (0, 2, s51->getIntAttribute ("vocalExprMode", 0)), std::memory_order_relaxed);
                outputVolumePct.store      (juce::jlimit (0.0f, 250.0f, (float) s51->getDoubleAttribute ("outVolPct", 100.0)), std::memory_order_relaxed);
                masteringPrismMode.store   (juce::jlimit (0, kNumMasteringPrismModes - 1, s51->getIntAttribute ("masterPrism", 0)), std::memory_order_relaxed);
                jpopPolishMode.store       (juce::jlimit (0, 2, s51->getIntAttribute ("jpopPolish", 0)), std::memory_order_relaxed);
                karteArchetype.store       (juce::jlimit (0, 12, s51->getIntAttribute ("karteArch", 0)), std::memory_order_relaxed);
                dawLiveEcoMode.store       (s51->getIntAttribute ("dawLiveEco", 0) != 0, std::memory_order_relaxed);
                micSafuMode.store          (juce::jlimit (0, kNumMicSafuModes - 1, s51->getIntAttribute ("micSafuMode", 0)), std::memory_order_relaxed);
                intonationStabOn.store     (s51->getIntAttribute ("intonationStab", 0) != 0, std::memory_order_relaxed);
                carbonEngineOn.store       (s51->getIntAttribute ("carbonEngine", 1) != 0, std::memory_order_relaxed);
                syncroomLiveMode.store     (s51->getIntAttribute ("syncroomLive", 0) != 0, std::memory_order_relaxed);
                autoMcMode.store           (juce::jlimit (0, 2, s51->getIntAttribute ("autoMcMode", 0)), std::memory_order_relaxed);
                syncroomGuardMode.store    (juce::jlimit (0, 7, s51->getIntAttribute ("syncGuardMode", 1)), std::memory_order_relaxed);
                bnSpecialModeOn.store      (s51->getIntAttribute ("bnSpecialMode", 0) != 0, std::memory_order_relaxed);
                // v8.3.0: ゲームパッドカスタムボタン割当を復元（A/B切替時は機材設定として保持）
                if (! suppressDeviceRestore)
                {
                    if (auto* gp = xml.getChildByName ("GAMEPADMAP"))
                    {
                        for (int i = 0; i < gpSlotCount; ++i)
                            if (gp->hasAttribute ("s" + juce::String (i)))
                                gamepadActionMap[(size_t) i].store (
                                    juce::jlimit (0, (int) gpaActionCount - 1, gp->getIntAttribute ("s" + juce::String (i), 0)),
                                    std::memory_order_relaxed);
                    }
                }
                currentSetlistIdx.store (s51->getIntAttribute ("setlistCur", -1), std::memory_order_relaxed);
                {
                    const auto avClosed = s51->getStringAttribute ("snsAvatarClosed");
                    const auto avOpen   = s51->getStringAttribute ("snsAvatarOpen");
                    if (avClosed.isNotEmpty() && juce::File (avClosed).existsAsFile())
                        loadSnsAvatarImage (juce::File (avClosed), false);
                    if (avOpen.isNotEmpty() && juce::File (avOpen).existsAsFile())
                        loadSnsAvatarImage (juce::File (avOpen), true);
                }
                {
                    const juce::ScopedLock sl (bgmMetaLock);
                    setlistItems.clear();
                    for (auto* el : s51->getChildWithTagNameIterator ("SONG"))
                    {
                        if ((int) setlistItems.size() >= kMaxSetlistSongs) break;
                        SetlistItem item;
                        item.filePath    = el->getStringAttribute ("path");
                        item.title       = el->getStringAttribute ("title", "Song");
                        item.pitchSemi   = juce::jlimit (-6, 6, el->getIntAttribute ("semi", 0));
                        item.vocalCancel = el->getIntAttribute ("vc", 0) != 0;
                        item.bgmGainDb   = (float) el->getDoubleAttribute ("gain", -6.0);
                        item.detKey      = juce::jlimit (0, 11, el->getIntAttribute ("key", 0));
                        item.detMinor    = el->getIntAttribute ("minor", 0) != 0;
                        item.detBpm      = juce::jlimit (60, 240, el->getIntAttribute ("bpm", 120));
                        item.velvet      = (float) el->getDoubleAttribute ("velvet", 55.0);
                        item.focus       = (float) el->getDoubleAttribute ("focus",  62.0);
                        item.silk        = (float) el->getDoubleAttribute ("silk",   58.0);
                        item.halo        = (float) el->getDoubleAttribute ("halo",   45.0);
                        item.micModel    = juce::jlimit (0, 4, el->getIntAttribute ("mic", 0));
                        item.revType     = el->getIntAttribute ("revType", 7);
                        item.revMix      = (float) el->getDoubleAttribute ("revMix", 22.0);
                        item.vocalCharPreset = juce::jlimit (0, 4, el->getIntAttribute ("vcp", 0));
                        item.guideMonitor    = el->getIntAttribute ("guide", 0) != 0;
                        setlistItems.push_back (std::move (item));
                    }
                }
                for (int s = 0; s < kNumCustomSe; ++s)
                {
                    const auto sePath = s51->getStringAttribute ("customSe" + juce::String (s));
                    if (sePath.isNotEmpty() && juce::File (sePath).existsAsFile())
                        loadCustomSeFile (s, juce::File (sePath));
                    else
                        clearCustomSeSlot (s);
                }
            }
            const bool hasProSingV590 = (xml.getChildByName ("STAGE_V51") != nullptr
                                         && xml.getChildByName ("STAGE_V51")->hasAttribute ("proSingV590"));
            if (! gz::isTestDataIsolated() && ! hasProSingV590)
                migrateUntouchedLegacyStateIfNeeded();
        }
    }
    else if (xml.hasTagName (apvts.state.getType()))   // legacy v1.4.x chunk
    {
        swapParams (xml);
    }
    paramCacheSr = 0.0; // v6.9.0: 状態復元直後の次ブロックで静的IIR係数を確実に同期再計算する
    restoringState.store (false, std::memory_order_relaxed);
}

bool VocalGzzioProcessor::loadCustomSeFile (int slotIndex, const juce::File& file)
{
    const double targetSr = currentSampleRate > 1000.0 ? currentSampleRate : 48000.0;
    return loadCustomSeFileInternal (slotIndex, file, targetSr, true);
}

bool VocalGzzioProcessor::loadCustomSeFileInternal (int slotIndex, const juce::File& file, double targetSr, bool markDirty)
{
    if (slotIndex < 0 || slotIndex >= kNumCustomSe || ! file.existsAsFile() || targetSr <= 1000.0)
        return false;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
        return false;

    const int maxInSamples = (int) juce::jmin<juce::int64> (reader->lengthInSamples,
                                                            (juce::int64) std::lround (reader->sampleRate * 30.0)); // 最大30秒
    if (maxInSamples <= 0)
        return false;

    juce::AudioBuffer<float> rawBuf (2, maxInSamples);
    rawBuf.clear();
    reader->read (&rawBuf, 0, maxInSamples, 0, true, reader->numChannels > 1);
    if (reader->numChannels == 1)
        rawBuf.copyFrom (1, 0, rawBuf, 0, 0, maxInSamples);

    auto finalBuf = std::make_shared<juce::AudioBuffer<float>>();
    if (std::abs (reader->sampleRate - targetSr) < 1.0)
    {
        *finalBuf = std::move (rawBuf);
    }
    else
    {
        const double ratio = reader->sampleRate / targetSr;
        const int outSamples = juce::jmax (1, (int) std::lround ((double) maxInSamples / ratio));
        finalBuf->setSize (2, outSamples);
        for (int ch = 0; ch < 2; ++ch)
        {
            juce::LagrangeInterpolator interp;
            interp.process (ratio, rawBuf.getReadPointer (ch), finalBuf->getWritePointer (ch), outSamples);
        }
    }

    const int nOut = finalBuf->getNumSamples();
    if (nOut <= 0)
        return false;

    // 歌声と同時に鳴らしてもクリップしないようピークを安全天井（0.42f ≒ -7.5dBFS）以下に揃え、出だし・終端に3msフェードを入れてプチノイズを防ぐ
    float peak = 0.0f;
    for (int ch = 0; ch < 2; ++ch)
        peak = juce::jmax (peak, finalBuf->getMagnitude (ch, 0, nOut));
    const float gain = (peak > 0.42f) ? (0.42f / peak) : 1.0f;
    const int fadeLen = juce::jmin (nOut / 2, juce::jmax (1, (int) std::lround (0.003 * targetSr)));
    for (int ch = 0; ch < 2; ++ch)
    {
        float* d = finalBuf->getWritePointer (ch);
        for (int i = 0; i < nOut; ++i)
        {
            float env = gain;
            if (i < fadeLen)
                env *= (float) i / (float) fadeLen;
            else if (i >= nOut - fadeLen)
                env *= (float) (nOut - 1 - i) / (float) fadeLen;
            d[i] *= env;
        }
    }

    if (activeLiveSe.load (std::memory_order_acquire) == 4 + slotIndex)
        stopLiveSe();
    {
        const juce::SpinLock::ScopedLockType sl (bgmAudioLock);
        customSeAudioBufs[(size_t) slotIndex] = finalBuf;
        customSeSampleRates[(size_t) slotIndex] = targetSr;
        customSeLoadedFlags[(size_t) slotIndex].store (true, std::memory_order_release);
    }
    {
        const juce::ScopedLock sl (bgmMetaLock);
        customSeTitles[(size_t) slotIndex] = file.getFileNameWithoutExtension();
        customSePaths[(size_t) slotIndex]  = file.getFullPathName();
    }
    if (markDirty && ! restoringState)
        markStateDirty();
    return true;
}

void VocalGzzioProcessor::clearCustomSeSlot (int slotIndex)
{
    if (slotIndex < 0 || slotIndex >= kNumCustomSe)
        return;
    if (activeLiveSe.load (std::memory_order_acquire) == 4 + slotIndex)
        stopLiveSe();
    {
        const juce::SpinLock::ScopedLockType sl (bgmAudioLock);
        customSeAudioBufs[(size_t) slotIndex].reset();
        customSeSampleRates[(size_t) slotIndex] = 0.0;
        customSeLoadedFlags[(size_t) slotIndex].store (false, std::memory_order_release);
    }
    {
        const juce::ScopedLock sl (bgmMetaLock);
        customSeTitles[(size_t) slotIndex].clear();
        customSePaths[(size_t) slotIndex].clear();
    }
    if (! restoringState)
        markStateDirty();
}

void VocalGzzioProcessor::refreshSampleRateDependentMedia (double newSampleRate)
{
    if (newSampleRate <= 1000.0)
        return;

    // 1. カスタムSE 4枠：デバイスやホストのサンプルレートが切り替わった場合（44.1kHz <-> 48kHz <-> 96kHz）、
    //    元ファイルが存在すれば再デコードし、無ければメモリ上のバッファをリサンプリングしてピッチ・速度ずれを防ぐ。
    for (int s = 0; s < kNumCustomSe; ++s)
    {
        if (! customSeLoadedFlags[(size_t) s].load (std::memory_order_acquire))
            continue;
        const double oldSr = customSeSampleRates[(size_t) s];
        if (oldSr <= 1000.0 || std::abs (oldSr - newSampleRate) <= 1.0)
            continue;

        juce::String savedPath;
        {
            const juce::ScopedLock sl (bgmMetaLock);
            savedPath = customSePaths[(size_t) s];
        }
        if (savedPath.isNotEmpty() && juce::File (savedPath).existsAsFile())
        {
            if (loadCustomSeFileInternal (s, juce::File (savedPath), newSampleRate, false))
                continue;
        }

        std::shared_ptr<const juce::AudioBuffer<float>> oldBuf;
        {
            const juce::SpinLock::ScopedLockType sl (bgmAudioLock);
            oldBuf = customSeAudioBufs[(size_t) s];
        }
        if (oldBuf != nullptr && oldBuf->getNumSamples() > 0)
        {
            const double ratio = oldSr / newSampleRate;
            const int inSamples = oldBuf->getNumSamples();
            const int outSamples = juce::jmax (1, (int) std::lround ((double) inSamples / ratio));
            auto resampled = std::make_shared<juce::AudioBuffer<float>> (2, outSamples);
            for (int ch = 0; ch < 2; ++ch)
            {
                const int srcCh = juce::jmin (ch, oldBuf->getNumChannels() - 1);
                juce::LagrangeInterpolator interp;
                interp.process (ratio, oldBuf->getReadPointer (srcCh), resampled->getWritePointer (ch), outSamples);
            }
            if (activeLiveSe.load (std::memory_order_acquire) == 4 + s)
                stopLiveSe();
            const juce::SpinLock::ScopedLockType sl (bgmAudioLock);
            customSeAudioBufs[(size_t) s] = resampled;
            customSeSampleRates[(size_t) s] = newSampleRate;
        }
    }

    // 2. カラオケBGMバッファ：同様にサンプルレート変更時は再生位置比率を保ったままリサンプリングする。
    const int curBgmSamples = bgmLoadedSamples.load (std::memory_order_acquire);
    if (curBgmSamples > 0 && bgmLoadedSampleRate > 1000.0 && std::abs (bgmLoadedSampleRate - newSampleRate) > 1.0)
    {
        std::shared_ptr<const juce::AudioBuffer<float>> oldBgm;
        double oldReadPos = 0.0;
        {
            const juce::SpinLock::ScopedLockType sl (bgmAudioLock);
            oldBgm = bgmAudioBuf;
            oldReadPos = bgmReadPos.load (std::memory_order_relaxed);
        }
        if (oldBgm != nullptr && oldBgm->getNumSamples() > 0)
        {
            const double ratio = bgmLoadedSampleRate / newSampleRate;
            const int inSamples = oldBgm->getNumSamples();
            const int outSamples = juce::jmax (1, (int) std::lround ((double) inSamples / ratio));
            auto resampled = std::make_shared<juce::AudioBuffer<float>> (2, outSamples);
            for (int ch = 0; ch < 2; ++ch)
            {
                const int srcCh = juce::jmin (ch, oldBgm->getNumChannels() - 1);
                juce::LagrangeInterpolator interp;
                interp.process (ratio, oldBgm->getReadPointer (srcCh), resampled->getWritePointer (ch), outSamples);
            }
            const double normPos = juce::jlimit (0.0, 1.0, oldReadPos / (double) juce::jmax (1, inSamples));
            const juce::SpinLock::ScopedLockType sl (bgmAudioLock);
            bgmAudioBuf = resampled;
            bgmLoadedSampleRate = newSampleRate;
            bgmLoadedSamples.store (outSamples, std::memory_order_release);
            bgmReadPos.store (normPos * (double) juce::jmax (0, outSamples - 1), std::memory_order_relaxed);
        }
    }
}

bool VocalGzzioProcessor::loadCustomIrFile (const juce::File& file)
{
    if (! file.existsAsFile()) return false;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
        return false;

    const double targetSr = (currentSampleRate > 8000.0) ? currentSampleRate : 48000.0;
    const int maxReadSamples = (int) std::min<int64_t> (reader->lengthInSamples,
                                                        (int64_t) std::lround (4.0 * reader->sampleRate));
    if (maxReadSamples <= 0) return false;

    juce::AudioBuffer<float> rawBuf ((int) juce::jmin (2u, reader->numChannels), maxReadSamples);
    if (! reader->read (&rawBuf, 0, maxReadSamples, 0, true, true))
        return false;

    const float* inL = rawBuf.getReadPointer (0);
    const float* inR = rawBuf.getReadPointer (rawBuf.getNumChannels() > 1 ? 1 : 0);

    const double ratio = reader->sampleRate / targetSr;
    const int outLen = std::max (64, std::min ((int) std::lround (3.0 * targetSr),
                                               (int) std::lround ((double) maxReadSamples / ratio)));
    std::vector<float> resL ((size_t) outLen, 0.0f), resR ((size_t) outLen, 0.0f);

    for (int i = 0; i < outLen; ++i)
    {
        const double srcPos = (double) i * ratio;
        const int i0 = juce::jlimit (0, maxReadSamples - 1, (int) srcPos);
        const int i1 = juce::jlimit (0, maxReadSamples - 1, i0 + 1);
        const float frac = (float) (srcPos - (double) i0);
        resL[(size_t) i] = inL[i0] * (1.0f - frac) + inL[i1] * frac;
        resR[(size_t) i] = inR[i0] * (1.0f - frac) + inR[i1] * frac;
    }

    // 65Hz ハイパスで外部IRのDCオフセットと超低域の濁りを除去＋末尾20msフェードアウト
    heya::GenBiquad hpL, hpR;
    hpL.highpass (65.0, 0.707, targetSr);
    hpR.highpass (65.0, 0.707, targetSr);
    const int fadeLen = std::min (outLen / 4, std::max (16, (int) (0.020 * targetSr)));
    for (int i = 0; i < outLen; ++i)
    {
        float w = 1.0f;
        if (i >= outLen - fadeLen)
            w = (float) (outLen - 1 - i) / (float) std::max (1, fadeLen);
        resL[(size_t) i] = hpL.tick (resL[(size_t) i]) * w;
        resR[(size_t) i] = hpR.tick (resR[(size_t) i]) * w;
    }

    {
        const juce::ScopedLock sl (customIrLock);
        if (! heyaRev.loadCustomIr (resL.data(), resR.data(), outLen))
            return false;
        customIrPath = file.getFullPathName();
        customIrName = file.getFileNameWithoutExtension();
    }

    if (! restoringState)
    {
        const int curType = (int) apvts.getRawParameterValue ("rev_type")->load();
        if (curType < kHeyaFirst)
        {
            if (auto* p = apvts.getParameter ("rev_type"))
                p->setValueNotifyingHost (p->convertTo0to1 ((float) (kHeyaFirst + 2)));
        }
        if (auto* pOn = apvts.getParameter ("revon"))
            if (apvts.getRawParameterValue ("revon")->load() < 0.5f)
                pOn->setValueNotifyingHost (1.0f);
        markStateDirty();
    }
    return true;
}

void VocalGzzioProcessor::clearCustomIrFile()
{
    {
        const juce::ScopedLock sl (customIrLock);
        heyaRev.clearCustomIr();
        customIrPath.clear();
        customIrName.clear();
    }
    if (! restoringState)
        markStateDirty();
}

juce::String VocalGzzioProcessor::getCustomIrName() const
{
    const juce::ScopedLock sl (customIrLock);
    return customIrName;
}

juce::String VocalGzzioProcessor::getCustomIrPath() const
{
    const juce::ScopedLock sl (customIrLock);
    return customIrPath;
}

void VocalGzzioProcessor::getReverbIrCurve (float* dest, int nPoints) const noexcept
{
    if (dest == nullptr || nPoints <= 0) return;
    const int rtype = (int) apvts.getRawParameterValue ("rev_type")->load();
    const int room = (rtype >= kHeyaFirst) ? (rtype - kHeyaFirst) : 2;
    heyaRev.getDecayCurve (room, dest, nPoints);
}

// v2.10.0 #74 報告セット: 版・環境・いまの設定・使われ方を1枚にまとめる。
// 「再現しません」の往復を減らすための道具。**ネットワークは使わない**。
juce::String VocalGzzioProcessor::buildReportText() const
{
    juce::String s;
    s << "VocalGzzio 不具合報告セット\n";
    s << "====================================\n";
    s << "このファイルは自動送信されません。あなたが送ったときだけ作者に届きます。\n";
    s << "中身はぜんぶ文字なので、送る前にそのまま読めます。\n\n";

    s << "[版と環境]\n";
    s << "  VocalGzzio : " << JucePlugin_VersionString << "\n";
    s << "  形式       : " << juce::AudioProcessor::getWrapperTypeDescription (wrapperType) << "\n";
    s << "  ホスト     : " << juce::PluginHostType().getHostDescription() << "\n";
    s << "  OS         : " << juce::SystemStats::getOperatingSystemName() << "\n";
    s << "  CPU        : " << juce::SystemStats::getCpuModel()
      << " (" << juce::SystemStats::getNumCpus() << " コア)\n";
    s << "  メモリ     : " << juce::SystemStats::getMemorySizeInMegabytes() << " MB\n";
    s << "  書き出し日 : " << juce::Time::getCurrentTime().toISO8601 (true) << "\n\n";

    s << "[音の設定]\n";
    s << "  サンプリング周波数 : " << juce::String (getSampleRate(), 0) << " Hz\n";
    s << "  ブロック           : " << getBlockSize() << " サンプル";
    if (getSampleRate() > 0.0)
        s << " (" << juce::String (1000.0 * getBlockSize() / getSampleRate(), 2) << " ms)";
    s << "\n";
    s << "  申告している遅延   : " << reportedLatency.load() << " サンプル\n";
    s << "  セッションモード   : " << (sessionActive.load() ? "入" : "切") << "\n";
    s << "  DAWライブ超低負荷  : " << (dawLiveEcoMode.load() ? "入" : "切") << "\n\n";

    s << "[DAW リアルタイム負荷・音途切れ切り分け診断]\n";
    s << "  VocalGzzio 平均DSP負荷 : " << juce::String (getDawCpuLoadPct(), 1) << " %\n";
    s << "  VocalGzzio 最大DSP負荷 : " << juce::String (getDawPeakLoadPct(), 1) << " %\n";
    s << "  直近処理時間 / 許容時間: " << juce::String (getDawLastElapsedUs(), 0) << " us / "
      << juce::String (getDawBudgetUs(), 0) << " us (block=" << getDawLastBlockSize() << ")\n";
    s << "  プラグイン側負荷超過数 : " << (int) getDawPluginOverruns() << " 回\n";
    s << "  DAW/ASIO他トラック遅延 : " << (int) getDawHostDropouts() << " 回\n\n";

    s << "[ノイズ除去の診断]\n";
    auto value = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };
    s << "  おそうじ区画 : " << (value ("mod_souji") > 0.5f ? "入" : "切") << "\n";
    s << "  ノイズ除去   : " << (value ("dn_on") > 0.5f ? "入" : "切")
      << " / " << juce::String (value ("denoise"), 0) << "%\n";
    s << "  マイク劣化修復 : " << getMicSafuModeName (false)
      << " (直近抑圧 -" << juce::String (getMicSafuCleanDb(), 1) << " dB)\n";
    s << "  加工音の割合 : " << juce::String (value ("mix"), 0) << "%\n";
    s << "  原音比較中   : " << (compareBypass.load() ? "はい" : "いいえ")
      << " / 区画比較番号 " << compareOne.load() << "（-1は比較なし）\n";
    s << "  ノイズ学習   : " << (isDenoiseLearning() ? "測定中" : isDenoiseLearned() ? "学習済み" : "自動推定")
      << " / 自動学習 " << (value ("dn_relearn") > 0.5f ? "入" : "切") << "\n";
    s << "  無音時カット : " << (value ("gate_on") > 0.5f ? "入" : "切")
      << " / " << juce::String (value ("gate"), 1) << " dB\n";
    s << "  保存用のノイズ基準（低域から4帯域、dBFS） :";
    for (const auto& floor : dnFloorShared)
        s << " " << juce::String (juce::Decibels::gainToDecibels (floor.load(), -120.0f), 1);
    s << "\n  内部の除去動作指標 : " << juce::String (getDenoiseActivity(), 3)
      << "（0は減衰なし。機器の直接モニター音は測定対象外）\n\n";

    s << "[使われ方] ※手元に貯めているだけの数字です\n";
    s << "  はじめて使った日 : " << usageLog.getFirstSeen() << "\n";
    s << "  起動した回数     : " << usageLog.getLaunches() << "\n";
    {
        const auto& all = usageLog.all();
        const auto keys = all.getAllKeys();
        if (keys.isEmpty()) s << "  (まだ記録がありません)\n";
        for (const auto& k : keys)
        {
            const double sec = all[k].getDoubleValue();
            if (sec < 1.0) continue;
            s << "  " << k.paddedRight (' ', 16) << " : "
              << juce::String (sec / 60.0, 1) << " 分\n";
        }
    }
    s << "\n[いまの設定]\n";
    // v8.2.1: バックグラウンド自動保存等と競合しないよう stateTreeLock 保護下で複製書き出し
    {
        const juce::ScopedLock sl (stateTreeLock);
        if (auto xml = apvts.state.createXml())
            s << xml->toString() << "\n";
    }

    return s;
}

juce::File VocalGzzioProcessor::autosaveFile()
{
    return gz::dataDirectory().getChildFile ("autosave.xml");
}

void VocalGzzioProcessor::flushAutosaveNow()
{
    if (! isStandalone())
    {
        stateDirty.store (false);
        return;
    }
    auto f = autosaveFile();
    f.getParentDirectory().createDirectory();
    if (auto xml = makeStateXml())
        xml->writeTo (f, {});
    stateDirty.store (false);
}

void VocalGzzioProcessor::ensureStandaloneAutosaveRestored()
{
   #if VOCALGZZIO_TRIAL
    standaloneAutosaveChecked = true;
   #else
    if (standaloneAutosaveChecked || ! isStandalone() || gz::isTestDataIsolated())
        return;
    standaloneAutosaveChecked = true;

    auto f = autosaveFile();
    std::unique_ptr<juce::XmlElement> autoXml = f.existsAsFile() ? juce::XmlDocument::parse (f) : nullptr;
    const juce::int64 autoSavedMs = (autoXml != nullptr)
        ? autoXml->getStringAttribute ("savedAtMs").getLargeIntValue() : 0;

    std::unique_ptr<juce::XmlElement> settingsStateXml;
    juce::int64 settingsSavedMs = 0;
    const auto sf = gz::dataDirectory().getChildFile ("VocalGzzio.settings");
    if (sf.existsAsFile())
    {
        if (auto sxml = juce::XmlDocument::parse (sf))
        {
            for (auto* v = sxml->getFirstChildElement(); v != nullptr; v = v->getNextElement())
            {
                if (v->hasTagName ("VALUE") && v->getStringAttribute ("name") == "filterState")
                {
                    juce::MemoryBlock mb;
                    if (mb.fromBase64Encoding (v->getStringAttribute ("val")) && mb.getSize() > 0)
                    {
                        settingsStateXml = getXmlFromBinary (mb.getData(), (int) mb.getSize());
                        if (settingsStateXml != nullptr)
                            settingsSavedMs = settingsStateXml->getStringAttribute ("savedAtMs").getLargeIntValue();
                    }
                    break;
                }
            }
        }
    }

    // v6.9.0: ウィンドウ移動等で VocalGzzio.settings のファイル更新日時だけ新しくなった際に古い filterState が勝つ競合を排除し、
    // XML内部の実際のパラメータ保存時刻 savedAtMs を厳密比較して常に最新の状態を一意に復元する
    if (settingsStateXml != nullptr && (autoXml == nullptr || settingsSavedMs > autoSavedMs))
    {
        applyStateXml (*settingsStateXml);
        flushAutosaveNow();
    }
    else if (autoXml != nullptr)
    {
        applyStateXml (*autoXml);
    }
   #endif
}

void VocalGzzioProcessor::timerCallback()
{
    if (isStandalone())
    {
        ensureStandaloneAppMutex();
        ensureStandaloneAutosaveRestored();
    }

    // v3.1 使いかたが変わっていたら、その使いかたの値を出し入れする。
    //  画面のコンボからも即座に同じものを呼ぶので、ふつうはここは空振りする。
    //  ここが要るのは「画面が開いていないのにホストのオートメーションで
    //  使いかたが動いた」ときだけ。
    applyUseModeMemoryIfChanged();

   #if VOCALGZZIO_TRIAL
    stateDirty.store (false);      // 体験版は autosave を書かない
   #else
    if (! isStandalone())
    {
        stateDirty.store (false);  // v5.4.1: DAW/VST3版はプロジェクトチャンクにのみ保存し、グローバル autosave.xml を汚染しない
    }
    else if (stateDirty.load()
             && juce::Time::getMillisecondCounter() - lastDirtyMs.load() > 400)
    {
        flushAutosaveNow();
    }
   #endif
}

//==============================================================================
// v3.1「使いかた4種」— 使いかたごとにツマミの値を別に覚える（設計書§3）
//
//  記録は apvts.state の子 "usemode_0".."usemode_3" に、
//  パラメータの**正規化値(0..1)**で入れる。正規化値にしておくと、
//  あとで範囲を変えても壊れない（dB や Hz の生値で持つと範囲変更で意味が変わる）。
//  apvts.state はまるごと保存されるので、プロジェクトを開き直しても残る。
//
//  ★覚えない物は useModeMemorySkips() にまとめてある（曲そのものの設定・
//   互換スイッチ・その場のスイッチ）。ここを甘くすると、使いかたを変えただけで
//   「古い曲を昔の音で開く」設定まで動いてしまう。
void VocalGzzioProcessor::snapshotUseMode (int mode)
{
    if (mode < 0 || mode > 9) return;
    const juce::ScopedLock sl (stateTreeLock);
    auto child = apvts.state.getOrCreateChildWithName ("usemode_" + juce::String (mode), nullptr);
    for (auto* prm : getParameters())
        if (auto* wp = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm))
            if (! useModeMemorySkips (wp->paramID))
                child.setProperty (wp->paramID, wp->getValue(), nullptr);
}

bool VocalGzzioProcessor::restoreUseMode (int mode)
{
    if (mode < 0 || mode > 9) return false;
    std::vector<std::pair<juce::AudioProcessorParameterWithID*, float>> pendingUpdates;
    {
        const juce::ScopedLock sl (stateTreeLock);
        auto child = apvts.state.getChildWithName ("usemode_" + juce::String (mode));
        if (! child.isValid()) return false;      // その使いかたは初めて＝いまの音のまま

        for (auto* prm : getParameters())
            if (auto* wp = dynamic_cast<juce::AudioProcessorParameterWithID*> (prm))
            {
                if (useModeMemorySkips (wp->paramID)) continue;
                if (! child.hasProperty (wp->paramID)) continue;
                const float v = juce::jlimit (0.0f, 1.0f, (float) (double) child.getProperty (wp->paramID));
                if (std::abs (v - wp->getValue()) > 1.0e-6f)
                    pendingUpdates.emplace_back (wp, v);
            }
    }
    // ロックを解放してからホスト通知を行う（Cubase 側のリエントラント getState 呼び出しとのデッドロックを完全防止）
    for (const auto& kv : pendingUpdates)
    {
        kv.first->beginChangeGesture();
        kv.first->setValueNotifyingHost (kv.second);
        kv.first->endChangeGesture();
    }
    return true;
}

void VocalGzzioProcessor::applyUseModeMemoryIfChanged()
{
    const int cur = (int) apvts.getRawParameterValue ("src_mode")->load();

    //  ★状態を読み込んだ直後の1回は、必ず空振りさせる。
    //   ここで空振りさせないと、「読み込む前の値」で「読み込んだばかりの記録」を
    //   上書きしてしまう（＝プロジェクトを開くたびに設定が壊れる）。
    if (! useModeArmed)
    {
        useModeArmed = true;
        useModeLast  = cur;
        return;
    }
    if (cur == useModeLast) return;

    snapshotUseMode (useModeLast);   // 出ていく使いかたを覚える
    restoreUseMode  (cur);           // 入る使いかたを思い出す（初めてなら何もしない）
    useModeLast = cur;
}

void VocalGzzioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
   #if VOCALGZZIO_TRIAL
    // 体験版は設定を保存しない。空ではなく「体験版でした」だけを書く
    // （製品版がこれを読んでも既定のまま＝事故にならない）。
    juce::XmlElement t ("VOCALGZZIO_TRIAL_NOSAVE");
    copyXmlToBinary (t, destData);
    return;
   #endif
    if (auto xml = makeStateXml())
        copyXmlToBinary (*xml, destData);
}

void VocalGzzioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
   #if VOCALGZZIO_TRIAL
    juce::ignoreUnused (data, sizeInBytes);   // 体験版は読みもしない（毎回まっさら）
    return;
   #endif
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        // v5.4.1: autosave.xml とのタイムスタンプ比較・優先復元は単体起動版 (Standalone) のみに限定する。
        // DAW (VST3/AU) ではホストがプロジェクトファイルに保存したチャンクを100%忠実に復元し、
        // 別トラックや単体起動版の設定でプロジェクト状態が上書きされる事故を防止する。
        if (isStandalone())
        {
            ensureStandaloneAppMutex();
            standaloneAutosaveChecked = true;
            if (! gz::isTestDataIsolated())
            {
                const auto chunkMs = xml->getStringAttribute ("savedAtMs").getLargeIntValue();
                if (auto f = autosaveFile(); f.existsAsFile())
                {
                    if (auto autoXml = juce::XmlDocument::parse (f))
                    {
                        const auto autoSavedAttrMs = autoXml->getStringAttribute ("savedAtMs").getLargeIntValue();
                        const auto autoMs = (autoSavedAttrMs > 0) ? autoSavedAttrMs : f.getLastModificationTime().toMilliseconds();
                        if (autoMs > chunkMs)
                        {
                            applyStateXml (*autoXml);
                            return;
                        }
                    }
                }
            }
        }
        applyStateXml (*xml);
        if (isStandalone())
            markStateDirty();   // 単体起動版のみ autosave を最新状態と同期
    }
}

//==============================================================================
// v4.8.0 "Stage & Studio Complete Edition" — 4大機能（BGMプレイヤー / WAV録音＆30秒さかのぼり保存 / 5秒声質ターゲット診断）
//==============================================================================
bool VocalGzzioProcessor::loadBgmFile (const juce::File& file)
{
    if (! file.existsAsFile()) return false;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));
    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
        return false;

    const double targetSr = currentSampleRate > 1000.0 ? currentSampleRate : 48000.0;
    const int maxInSamples = (int) juce::jmin<juce::int64> (reader->lengthInSamples, (juce::int64) (reader->sampleRate * 600.0)); // 最大10分
    juce::AudioBuffer<float> rawBuf (2, maxInSamples);
    rawBuf.clear();
    reader->read (&rawBuf, 0, maxInSamples, 0, true, reader->numChannels > 1);
    if (reader->numChannels == 1)
        rawBuf.copyFrom (1, 0, rawBuf, 0, 0, maxInSamples);

    auto finalBuf = std::make_shared<juce::AudioBuffer<float>>();
    if (std::abs (reader->sampleRate - targetSr) < 1.0)
    {
        *finalBuf = std::move (rawBuf);
    }
    else
    {
        const double ratio = reader->sampleRate / targetSr;
        const int outSamples = juce::jmax (1, (int) ((double) maxInSamples / ratio));
        finalBuf->setSize (2, outSamples);
        for (int ch = 0; ch < 2; ++ch)
        {
            juce::LagrangeInterpolator interp;
            interp.process (ratio, rawBuf.getReadPointer (ch), finalBuf->getWritePointer (ch), outSamples);
        }
    }

    {
        const juce::SpinLock::ScopedLockType sl (bgmAudioLock);
        bgmAudioBuf = finalBuf;
        bgmLoadedSampleRate = targetSr;
        bgmLoadedSamples.store (finalBuf->getNumSamples(), std::memory_order_release);
        bgmReadPos.store (0.0, std::memory_order_relaxed);
    }
    {
        const juce::ScopedLock sl (bgmMetaLock);
        bgmTitle    = file.getFileNameWithoutExtension();
        bgmFilePath = file.getFullPathName();
    }
    bgmPitchSemi.store (0, std::memory_order_relaxed);
    analyzeBgmKeyAndBpm();
    bgmPlaying.store (true, std::memory_order_release);
    return true;
}

void VocalGzzioProcessor::loadBuiltinDemoBgm()
{
    const double sr = currentSampleRate > 1000.0 ? currentSampleRate : 48000.0;
    // 120 BPM, 8小節（16秒）の王道カノン進行（C -> G -> Am -> Em -> F -> C -> F -> G）エレクトリックピアノ＆ウォームパッド伴奏
    const int totalSamples = (int) (16.0 * sr);
    auto buf = std::make_shared<juce::AudioBuffer<float>> (2, totalSamples);
    buf->clear();
    float* L = buf->getWritePointer (0);
    float* R = buf->getWritePointer (1);

    struct Chord { int notes[4]; };
    static const Chord chords[8] = {
        { { 48, 60, 64, 67 } }, // C
        { { 43, 59, 62, 67 } }, // G
        { { 45, 60, 64, 69 } }, // Am
        { { 40, 59, 64, 67 } }, // Em
        { { 41, 57, 60, 65 } }, // F
        { { 48, 55, 60, 64 } }, // C
        { { 41, 57, 60, 65 } }, // F
        { { 43, 59, 62, 67 } }  // G
    };

    const int chordLen = totalSamples / 8;
    for (int c = 0; c < 8; ++c)
    {
        const int start = c * chordLen;
        const int end   = (c == 7) ? totalSamples : (c + 1) * chordLen;
        double freqs[4];
        for (int k = 0; k < 4; ++k)
            freqs[k] = 440.0 * std::pow (2.0, (chords[c].notes[k] - 69) / 12.0);

        for (int i = start; i < end; ++i)
        {
            const double t = (double) (i - start) / sr;
            const double beat = std::fmod (t, 0.5); // 四分音符パルス
            const float envPad = (float) (std::min (1.0, t / 0.08) * std::min (1.0, (2.0 - t) / 0.12));
            const float envEp  = (float) (std::exp (-beat * 4.2) * std::min (1.0, beat / 0.008));
            float sL = 0.0f, sR = 0.0f;
            for (int k = 0; k < 4; ++k)
            {
                const double ph = juce::MathConstants<double>::twoPi * freqs[k] * ((double) i / sr);
                const float pad = (float) (std::sin (ph) + 0.25 * std::sin (ph * 2.0 + 0.3));
                const float ep  = (float) (std::sin (ph + 0.6 * std::sin (ph * 2.0) * envEp));
                const float v   = (pad * 0.45f * envPad + ep * 0.55f * envEp) * (k == 0 ? 0.12f : 0.08f);
                const float panL = (k & 1) ? 0.82f : 1.0f;
                const float panR = (k & 1) ? 1.0f  : 0.82f;
                sL += v * panL;
                sR += v * panR;
            }
            L[i] = sL;
            R[i] = sR;
        }
    }

    {
        const juce::SpinLock::ScopedLockType sl (bgmAudioLock);
        bgmAudioBuf = buf;
        bgmLoadedSampleRate = sr;
        bgmLoadedSamples.store (totalSamples, std::memory_order_release);
        bgmReadPos.store (0.0, std::memory_order_relaxed);
    }
    {
        const juce::ScopedLock sl (bgmMetaLock);
        bgmTitle = juce::String::fromUTF8 ("内蔵デモ伴奏 (Canon Pop / Key: C / 120 BPM)");
        bgmFilePath.clear();
    }
    bgmPitchSemi.store (0, std::memory_order_relaxed);
    bgmDetectedKey.store (0, std::memory_order_relaxed);     // C
    bgmDetectedMinor.store (false, std::memory_order_relaxed); // Major
    bgmDetectedBpm.store (120, std::memory_order_relaxed);
    bgmBaseKey = 0; // C
    if (bgmSyncKey.load (std::memory_order_relaxed))
        applyBgmAutoKeyBpm();
}

void VocalGzzioProcessor::analyzeBgmKeyAndBpm()
{
    std::shared_ptr<const juce::AudioBuffer<float>> buf;
    {
        const juce::SpinLock::ScopedLockType sl (bgmAudioLock);
        buf = bgmAudioBuf;
    }
    if (buf == nullptr || buf->getNumSamples() < 4096)
        return;

    const double sr = currentSampleRate > 1000.0 ? currentSampleRate : 48000.0;
    const int totalSamples = buf->getNumSamples();
    // 曲のイントロ無音を避け、盛り上がりやすい前半〜中盤の最大18秒間を高速解析
    const int startSample = (totalSamples > (int) (24.0 * sr)) ? (int) (4.0 * sr) : 0;
    const int analyzeLen  = juce::jmin (totalSamples - startSample, (int) (18.0 * sr));
    if (analyzeLen < 2048)
        return;

    const float* L = buf->getReadPointer (0) + startSample;
    const float* R = buf->getReadPointer (buf->getNumChannels() > 1 ? 1 : 0) + startSample;

    // 1. 12音クロマ（C..B）解析：約6kHzへデシメーションし、MIDI 48(C3)〜83(B5) の36音で直交相関を取る
    const int decim = juce::jmax (1, (int) std::round (sr / 6000.0));
    const double decSr = sr / (double) decim;
    const int decLen = analyzeLen / decim;
    std::vector<float> mono ((size_t) decLen, 0.0f);
    for (int i = 0; i < decLen; ++i)
    {
        const int idx = i * decim;
        mono[(size_t) i] = 0.5f * (L[idx] + R[idx]);
    }

    float chroma[12] = {};
    for (int note = 48; note < 84; ++note)
    {
        const double freq = 440.0 * std::pow (2.0, (note - 69) / 12.0);
        if (freq >= decSr * 0.45) continue;
        const double w = juce::MathConstants<double>::twoPi * freq / decSr;
        const float coeff = (float) (2.0 * std::cos (w));
        // 0.25秒窓ごとにGoertzelエネルギーを積算
        const int winLen = juce::jmax (256, (int) (0.25 * decSr));
        double noteEnergy = 0.0;
        int winCount = 0;
        for (int w0 = 0; w0 + winLen <= decLen; w0 += winLen)
        {
            float s1 = 0.0f, s2 = 0.0f;
            for (int n = 0; n < winLen; ++n)
            {
                const float s0 = mono[(size_t) (w0 + n)] + coeff * s1 - s2;
                s2 = s1;
                s1 = s0;
            }
            const float power = s1 * s1 + s2 * s2 - coeff * s1 * s2;
            noteEnergy += (double) juce::jmax (0.0f, power);
            ++winCount;
        }
        if (winCount > 0)
            chroma[note % 12] += (float) std::sqrt (noteEnergy / (double) winCount);
    }

    // Krumhansl-Kessler 24調（12長調・12短調）プロファイル相関で主音と長調/短調を判定
    static const float kMajProf[12] = { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f };
    static const float kMinProf[12] = { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };
    int bestKey = 0;
    bool bestMinor = false;
    float bestScore = -1.0e9f;
    for (int root = 0; root < 12; ++root)
    {
        float majScore = 0.0f, minScore = 0.0f;
        for (int pc = 0; pc < 12; ++pc)
        {
            const float c = chroma[(root + pc) % 12];
            majScore += c * kMajProf[pc];
            minScore += c * kMinProf[pc];
        }
        if (majScore > bestScore) { bestScore = majScore; bestKey = root; bestMinor = false; }
        if (minScore > bestScore) { bestScore = minScore; bestKey = root; bestMinor = true;  }
    }

    // 2. テンポ（BPM 75..175）自動解析：100Hzオンセット包絡の自己相関
    const int hop = juce::jmax (1, (int) std::round (decSr / 100.0));
    const double envRate = decSr / (double) hop;
    const int numFrames = decLen / hop;
    int bestBpm = 120;
    if (numFrames >= 240)
    {
        std::vector<float> onset ((size_t) numFrames, 0.0f);
        float prevE = 0.0f;
        for (int f = 0; f < numFrames; ++f)
        {
            float e = 0.0f;
            const int base = f * hop;
            for (int n = 0; n < hop; ++n)
            {
                const float v = mono[(size_t) (base + n)];
                e += v * v;
            }
            e = std::sqrt (e / (float) hop);
            onset[(size_t) f] = juce::jmax (0.0f, e - prevE);
            prevE = e;
        }
        float maxBpmScore = -1.0f;
        for (int bpm = 78; bpm <= 172; ++bpm)
        {
            const int lag1 = juce::jmax (1, (int) std::round (envRate * 60.0 / (double) bpm));
            const int lag2 = lag1 * 2;
            if (lag2 >= numFrames) continue;
            float ac1 = 0.0f, ac2 = 0.0f;
            for (int f = 0; f + lag2 < numFrames; ++f)
            {
                ac1 += onset[(size_t) f] * onset[(size_t) (f + lag1)];
                ac2 += onset[(size_t) f] * onset[(size_t) (f + lag2)];
            }
            // 115〜135 BPM 付近のJ-POP標準テンポ帯に緩やかな事前重みを与えて倍テンポ誤判定を防ぐ
            const float prior = 1.0f - 0.0012f * std::abs ((float) bpm - 124.0f);
            const float score = (ac1 + 0.55f * ac2) * prior;
            if (score > maxBpmScore)
            {
                maxBpmScore = score;
                bestBpm = bpm;
            }
        }
    }

    bgmDetectedKey.store (bestKey, std::memory_order_relaxed);
    bgmDetectedMinor.store (bestMinor, std::memory_order_relaxed);
    bgmDetectedBpm.store (bestBpm, std::memory_order_relaxed);
    bgmBaseKey = bestKey;

    if (bgmSyncKey.load (std::memory_order_relaxed))
        applyBgmAutoKeyBpm();
}

void VocalGzzioProcessor::applyBgmAutoKeyBpm()
{
    const int detKey = juce::jlimit (0, 11, bgmDetectedKey.load (std::memory_order_relaxed));
    const bool detMin = bgmDetectedMinor.load (std::memory_order_relaxed);
    const int detBpm = juce::jlimit (60, 240, bgmDetectedBpm.load (std::memory_order_relaxed));
    const int semi   = juce::jlimit (-6, 6, bgmPitchSemi.load (std::memory_order_relaxed));
    const int effKey = (detKey + semi + 120) % 12;

    if (auto* pKey = apvts.getParameter ("at_key"))
        pKey->setValueNotifyingHost (pKey->convertTo0to1 ((float) effKey));
    if (auto* pScale = apvts.getParameter ("at_scale"))
        pScale->setValueNotifyingHost (pScale->convertTo0to1 (detMin ? 2.0f : 1.0f)); // 1=Major, 2=Minor
    if (auto* pBpm = apvts.getParameter ("bpm"))
        pBpm->setValueNotifyingHost (pBpm->convertTo0to1 ((float) detBpm));
    if (auto* pDlyMs = apvts.getParameter ("dly_ms"))
    {
        const float eighthMs = juce::jlimit (60.0f, 900.0f, 30000.0f / (float) detBpm);
        pDlyMs->setValueNotifyingHost (pDlyMs->convertTo0to1 (eighthMs));
    }
    markStateDirty();
}

juce::String VocalGzzioProcessor::getBgmKeyBpmSummary (bool english) const
{
    static const char* const kKeyNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int detKey = juce::jlimit (0, 11, bgmDetectedKey.load (std::memory_order_relaxed));
    const bool detMin = bgmDetectedMinor.load (std::memory_order_relaxed);
    const int detBpm = juce::jlimit (60, 240, bgmDetectedBpm.load (std::memory_order_relaxed));
    const int semi   = juce::jlimit (-6, 6, bgmPitchSemi.load (std::memory_order_relaxed));
    const int effKey = (detKey + semi + 120) % 12;

    juce::String s;
    s << (english ? "Detected: " : "自動解析: ")
      << kKeyNames[effKey] << (detMin ? "m" : " Maj")
      << " / " << detBpm << " BPM";
    return s;
}

const char* VocalGzzioProcessor::getMicModelName (int m, bool english) noexcept
{
    static const char* const kJa[5] = {
        "マイク補正: OFF",
        "800G 真空管",
        "U87 スタジオ",
        "SM7B 配信・実況",
        "ASMR リボン"
    };
    static const char* const kEn[5] = {
        "Mic Model: OFF",
        "800G Tube",
        "U87 Studio",
        "SM7B Broadcast",
        "ASMR Ribbon"
    };
    const int idx = juce::jlimit (0, 4, m);
    return english ? kEn[idx] : kJa[idx];
}

void VocalGzzioProcessor::clearBgm()
{
    bgmPlaying.store (false, std::memory_order_release);
    {
        const juce::SpinLock::ScopedLockType sl (bgmAudioLock);
        bgmAudioBuf.reset();
        bgmLoadedSampleRate = 0.0;
        bgmLoadedSamples.store (0, std::memory_order_release);
        bgmReadPos.store (0.0, std::memory_order_relaxed);
    }
    {
        const juce::ScopedLock sl (bgmMetaLock);
        bgmTitle.clear();
        bgmFilePath.clear();
    }
}

void VocalGzzioProcessor::setLipDeclickOn (bool b) noexcept
{
    lipDeclickOn.store (b, std::memory_order_relaxed);
    if (auto* p = apvts.getParameter ("lip_amt"))
    {
        const float cur = apvts.getRawParameterValue ("lip_amt")->load();
        if (b && cur < 55.0f)
            p->setValueNotifyingHost (p->convertTo0to1 (65.0f));
        else if (! b && std::abs (cur - 65.0f) < 1.0f)
            p->setValueNotifyingHost (p->convertTo0to1 (0.0f));
    }
    markStateDirty();
}

int VocalGzzioProcessor::getSetlistCount() const noexcept
{
    const juce::ScopedLock sl (bgmMetaLock);
    return (int) setlistItems.size();
}

VocalGzzioProcessor::SetlistItem VocalGzzioProcessor::getSetlistItem (int index) const
{
    const juce::ScopedLock sl (bgmMetaLock);
    if (index >= 0 && index < (int) setlistItems.size())
        return setlistItems[(size_t) index];
    return {};
}

int VocalGzzioProcessor::addCurrentSongToSetlist()
{
    if (! hasBgmLoaded())
        loadBuiltinDemoBgm();

    SetlistItem item;
    {
        const juce::ScopedLock sl (bgmMetaLock);
        item.filePath = bgmFilePath;
        item.title    = bgmTitle.isNotEmpty() ? bgmTitle : juce::String::fromUTF8 ("曲 ") + juce::String ((int) setlistItems.size() + 1);
    }
    item.pitchSemi   = bgmPitchSemi.load (std::memory_order_relaxed);
    item.vocalCancel = bgmVocalCancel.load (std::memory_order_relaxed);
    item.bgmGainDb   = bgmGainDb.load (std::memory_order_relaxed);
    item.detKey      = bgmDetectedKey.load (std::memory_order_relaxed);
    item.detMinor    = bgmDetectedMinor.load (std::memory_order_relaxed);
    item.detBpm      = bgmDetectedBpm.load (std::memory_order_relaxed);
    item.velvet      = apvts.getRawParameterValue ("argon_velvet")->load();
    item.focus       = apvts.getRawParameterValue ("argon_focus")->load();
    item.silk        = apvts.getRawParameterValue ("argon_silk")->load();
    item.halo        = apvts.getRawParameterValue ("argon_halo")->load();
    item.micModel    = micModelMode.load (std::memory_order_relaxed);
    item.revType     = (int) apvts.getRawParameterValue ("rev_type")->load();
    item.revMix      = apvts.getRawParameterValue ("revmix")->load();
    item.vocalCharPreset = vocalCharPreset.load (std::memory_order_relaxed);
    item.guideMonitor    = bgmGuideMonitorOn.load (std::memory_order_relaxed);

    int newIdx = 0;
    {
        const juce::ScopedLock sl (bgmMetaLock);
        // 同じ曲名/パスがあれば上書き更新、無ければ追加（最大32曲）
        int found = -1;
        for (int i = 0; i < (int) setlistItems.size(); ++i)
        {
            if (setlistItems[(size_t) i].title == item.title && setlistItems[(size_t) i].filePath == item.filePath)
            {
                found = i;
                break;
            }
        }
        if (found >= 0)
        {
            setlistItems[(size_t) found] = item;
            newIdx = found;
        }
        else
        {
            if ((int) setlistItems.size() >= kMaxSetlistSongs)
                setlistItems.erase (setlistItems.begin());
            setlistItems.push_back (item);
            newIdx = (int) setlistItems.size() - 1;
        }
    }
    currentSetlistIdx.store (newIdx, std::memory_order_relaxed);
    updateObsNowPlayingOverlayFile();
    markStateDirty();
    return newIdx;
}

bool VocalGzzioProcessor::loadSetlistSong (int index, bool autoPlay)
{
    SetlistItem item;
    {
        const juce::ScopedLock sl (bgmMetaLock);
        if (index < 0 || index >= (int) setlistItems.size())
            return false;
        item = setlistItems[(size_t) index];
    }
    currentSetlistIdx.store (index, std::memory_order_relaxed);

    if (item.filePath.isNotEmpty() && juce::File (item.filePath).existsAsFile())
        loadBgmFile (juce::File (item.filePath));
    else
        loadBuiltinDemoBgm();

    bgmVocalCancel.store (item.vocalCancel, std::memory_order_relaxed);
    bgmGainDb.store (item.bgmGainDb, std::memory_order_relaxed);
    bgmDetectedKey.store (item.detKey, std::memory_order_relaxed);
    bgmDetectedMinor.store (item.detMinor, std::memory_order_relaxed);
    bgmDetectedBpm.store (item.detBpm, std::memory_order_relaxed);
    bgmBaseKey = item.detKey;
    setBgmPitchSemi (item.pitchSemi);
    if (bgmSyncKey.load (std::memory_order_relaxed))
        applyBgmAutoKeyBpm();

    auto setP = [this] (const char* id, float val)
    {
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (val));
    };
    setP ("argon_velvet", item.velvet);
    setP ("argon_focus",  item.focus);
    setP ("argon_silk",   item.silk);
    setP ("argon_halo",   item.halo);
    setP ("rev_type",     (float) item.revType);
    setP ("revmix",       item.revMix);
    micModelMode.store (juce::jlimit (0, 4, item.micModel), std::memory_order_relaxed);
    vocalCharPreset.store (juce::jlimit (0, 4, item.vocalCharPreset), std::memory_order_relaxed);
    bgmGuideMonitorOn.store (item.guideMonitor, std::memory_order_relaxed);
    bgmPlaying.store (autoPlay, std::memory_order_release);
    updateObsNowPlayingOverlayFile();
    markStateDirty();
    return true;
}

bool VocalGzzioProcessor::nextSetlistSong()
{
    const int count = getSetlistCount();
    if (count <= 0) return false;
    const int cur = currentSetlistIdx.load (std::memory_order_relaxed);
    const int next = (cur + 1) % count;
    return loadSetlistSong (next, true);
}

bool VocalGzzioProcessor::prevSetlistSong()
{
    const int count = getSetlistCount();
    if (count <= 0) return false;
    const int cur = currentSetlistIdx.load (std::memory_order_relaxed);
    const int prev = (cur <= 0) ? (count - 1) : (cur - 1);
    return loadSetlistSong (prev, true);
}

void VocalGzzioProcessor::removeSetlistSong (int index)
{
    {
        const juce::ScopedLock sl (bgmMetaLock);
        if (index < 0 || index >= (int) setlistItems.size())
            return;
        setlistItems.erase (setlistItems.begin() + index);
        const int cur = currentSetlistIdx.load (std::memory_order_relaxed);
        if (setlistItems.empty())
            currentSetlistIdx.store (-1, std::memory_order_relaxed);
        else if (cur >= (int) setlistItems.size())
            currentSetlistIdx.store ((int) setlistItems.size() - 1, std::memory_order_relaxed);
    }
    markStateDirty();
}

void VocalGzzioProcessor::clearSetlist()
{
    {
        const juce::ScopedLock sl (bgmMetaLock);
        setlistItems.clear();
        currentSetlistIdx.store (-1, std::memory_order_relaxed);
    }
    markStateDirty();
}

void VocalGzzioProcessor::setBgmPitchSemi (int semi)
{
    const int clamped = juce::jlimit (-6, 6, semi);
    const int prev = bgmPitchSemi.exchange (clamped, std::memory_order_relaxed);
    if (bgmSyncKey.load (std::memory_order_relaxed))
    {
        if (bgmBaseKey < 0)
            bgmBaseKey = (int) apvts.getRawParameterValue ("at_key")->load();
        else if (prev != clamped)
        {
            const int curKey = (int) apvts.getRawParameterValue ("at_key")->load();
            bgmBaseKey = (curKey - prev + 120) % 12;
        }
        const int newKey = (bgmBaseKey + clamped + 120) % 12;
        if (auto* p = apvts.getParameter ("at_key"))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) newKey));
    }
}

juce::File VocalGzzioProcessor::getRecordingsDirectory() const
{
   #if VOCALGZZIO_TESTING
    auto dir = gz::dataDirectory().getChildFile ("VocalGzzio Recordings");
   #else
    auto dir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                   .getChildFile ("VocalGzzio Recordings");
   #endif
    if (! dir.isDirectory())
        dir.createDirectory();
    return dir;
}

bool VocalGzzioProcessor::writeDryWetWavPair (const juce::AudioBuffer<float>& drySrc,
                                              const juce::AudioBuffer<float>& wetSrc,
                                              int numFrames,
                                              const juce::String& prefixTag,
                                              const juce::AudioBuffer<float>* bgmSrc)
{
    if (numFrames <= 0) return false;
    const double sr = currentSampleRate > 1000.0 ? currentSampleRate : 48000.0;
    auto dir = getRecordingsDirectory();
    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S");
    auto wetFile = dir.getNonexistentChildFile ("VocalGzzio_" + prefixTag + "_" + stamp + juce::String::fromUTF8 ("_完成音(Wet)"), ".wav", false);
    auto dryFile = dir.getNonexistentChildFile ("VocalGzzio_" + prefixTag + "_" + stamp + juce::String::fromUTF8 ("_素の声(Dry)"), ".wav", false);

    // v5.0.0 柱②：-14.0 LUFS 自動音圧マスタリング ＆ -1.0 dBTP ソフトニー・ブリックウォールリミッターヘルパー
    auto applyAutoMaster14Lufs = [] (juce::AudioBuffer<float>& buf, int frames) -> float
    {
        double sumSq = 0.0;
        int gatedCount = 0;
        const int blockLen = 1024;
        const float gateThrSq = juce::Decibels::decibelsToGain (-52.0f) * juce::Decibels::decibelsToGain (-52.0f);
        const float* rL = buf.getReadPointer (0);
        const float* rR = buf.getReadPointer (buf.getNumChannels() > 1 ? 1 : 0);
        for (int b = 0; b < frames; b += blockLen)
        {
            const int n = juce::jmin (blockLen, frames - b);
            double blkSq = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const float xL = rL[b + i], xR = rR[b + i];
                blkSq += 0.5 * ((double) xL * xL + (double) xR * xR);
            }
            if (blkSq / (double) juce::jmax (1, n) > (double) gateThrSq)
            {
                sumSq += blkSq;
                gatedCount += n;
            }
        }
        float boostDb = 0.0f;
        if (gatedCount > 0)
        {
            const float curLufs = 10.0f * std::log10 ((float) (sumSq / (double) gatedCount) + 1.0e-12f);
            boostDb = juce::jlimit (-8.0f, 14.0f, -14.0f - curLufs);
        }
        const float linGain = juce::Decibels::decibelsToGain (boostDb);
        const float ceiling = 0.8912509f; // -1.0 dBTP
        const float knee    = 0.7079458f; // -3.0 dBFS
        for (int ch = 0; ch < buf.getNumChannels(); ++ch)
        {
            float* w = buf.getWritePointer (ch);
            for (int i = 0; i < frames; ++i)
            {
                float x = w[i] * linGain;
                const float ax = std::abs (x);
                if (ax > knee)
                    x = std::copysign (knee + (ceiling - knee) * std::tanh ((ax - knee) / (ceiling - knee)), x);
                w[i] = x;
            }
        }
        return boostDb;
    };

    const bool autoMaster = recAutoMaster.load (std::memory_order_relaxed);
    juce::AudioBuffer<float> wetOut (2, numFrames);
    for (int ch = 0; ch < 2; ++ch)
        wetOut.copyFrom (ch, 0, wetSrc, juce::jmin (ch, wetSrc.getNumChannels() - 1), 0, numFrames);
    float appliedGainDb = 0.0f;
    if (autoMaster)
        appliedGainDb = applyAutoMaster14Lufs (wetOut, numFrames);
    lastMasterGainDb.store (appliedGainDb, std::memory_order_relaxed);

    // BGMが鳴っていた場合は「歌声(Wet)＋伴奏(BGM)」を合成して -14 LUFS マスタリングした『完パケMIX(-14LUFS).wav』も同時書き出し
    bool hasBgmSignal = false;
    if (bgmSrc != nullptr && bgmSrc->getNumSamples() >= numFrames)
        hasBgmSignal = (bgmSrc->getMagnitude (0, numFrames) > 0.0005f);

    juce::WavAudioFormat wavFormat;
    bool okWet = false, okDry = false, okMix = false;
    JUCE_BEGIN_IGNORE_WARNINGS_MSVC (4996)
    {
        std::unique_ptr<juce::FileOutputStream> outWet (wetFile.createOutputStream());
        if (outWet != nullptr)
        {
            std::unique_ptr<juce::AudioFormatWriter> writer (wavFormat.createWriterFor (outWet.get(), sr, 2, 24, {}, 0));
            if (writer != nullptr)
            {
                outWet.release();
                okWet = writer->writeFromAudioSampleBuffer (wetOut, 0, numFrames);
            }
        }
    }
    {
        std::unique_ptr<juce::FileOutputStream> outDry (dryFile.createOutputStream());
        if (outDry != nullptr)
        {
            std::unique_ptr<juce::AudioFormatWriter> writer (wavFormat.createWriterFor (outDry.get(), sr, 2, 24, {}, 0));
            if (writer != nullptr)
            {
                outDry.release();
                okDry = writer->writeFromAudioSampleBuffer (drySrc, 0, numFrames);
            }
        }
    }
    if (hasBgmSignal && bgmSrc != nullptr)
    {
        auto mixFile = dir.getNonexistentChildFile ("VocalGzzio_" + prefixTag + "_" + stamp + juce::String::fromUTF8 ("_完パケMIX(-14LUFS)"), ".wav", false);
        juce::AudioBuffer<float> mixBuf (2, numFrames);
        for (int ch = 0; ch < 2; ++ch)
        {
            mixBuf.copyFrom (ch, 0, wetSrc, juce::jmin (ch, wetSrc.getNumChannels() - 1), 0, numFrames);
            mixBuf.addFrom  (ch, 0, *bgmSrc, juce::jmin (ch, bgmSrc->getNumChannels() - 1), 0, numFrames);
        }
        const float mixGainDb = applyAutoMaster14Lufs (mixBuf, numFrames);
        if (autoMaster)
            lastMasterGainDb.store (mixGainDb, std::memory_order_relaxed);
        std::unique_ptr<juce::FileOutputStream> outMix (mixFile.createOutputStream());
        if (outMix != nullptr)
        {
            std::unique_ptr<juce::AudioFormatWriter> writer (wavFormat.createWriterFor (outMix.get(), sr, 2, 24, {}, 0));
            if (writer != nullptr)
            {
                outMix.release();
                okMix = writer->writeFromAudioSampleBuffer (mixBuf, 0, numFrames);
            }
        }
    }
    JUCE_END_IGNORE_WARNINGS_MSVC
    if (okWet)
    {
        const float sec = (float) ((double) numFrames / sr);
        const juce::ScopedLock sl (bgmMetaLock);
        lastSavedWavStatus = juce::String::fromUTF8 ("✅ 保存完了 (")
                           + juce::String (sec, 1) + juce::String::fromUTF8 ("秒 / 24bit")
                           + (autoMaster ? juce::String::fromUTF8 (" / -14LUFS音圧最適化済") : juce::String())
                           + juce::String::fromUTF8 ("): ")
                           + wetFile.getFileName()
                           + (okMix ? juce::String::fromUTF8 (" ＋ 完パケMIX ＋ 素の声(Dry)") : juce::String::fromUTF8 (" ＋ 素の声(Dry)"));
    }
    return okWet && okDry;
}

void VocalGzzioProcessor::startWavRecording() noexcept
{
    if (wavRecMaxSamples <= 0)
        wavRecMaxSamples = juce::jmax (96000, (int) std::lround (120.0 * (currentSampleRate > 1000.0 ? currentSampleRate : 48000.0)));
    if (wavRecDryBuf.getNumSamples() < wavRecMaxSamples)
    {
        wavRecDryBuf.setSize (2, wavRecMaxSamples, false, true, true);
        wavRecWetBuf.setSize (2, wavRecMaxSamples, false, true, true);
        wavRecBgmBuf.setSize (2, wavRecMaxSamples, false, true, true);
    }
    wavRecPos.store (0, std::memory_order_relaxed);
    wavRecording.store (true, std::memory_order_release);
}

bool VocalGzzioProcessor::stopAndSaveWavRecording()
{
    if (! wavRecording.exchange (false, std::memory_order_acq_rel))
        return false;
    const int n = juce::jlimit (0, wavRecMaxSamples, wavRecPos.load (std::memory_order_relaxed));
    if (n < 1024)
    {
        const juce::ScopedLock sl (bgmMetaLock);
        lastSavedWavStatus = juce::String::fromUTF8 ("⚠ 録音時間が短すぎるため保存をキャンセルしました");
        return false;
    }
    return writeDryWetWavPair (wavRecDryBuf, wavRecWetBuf, n, juce::String::fromUTF8 ("録音"), &wavRecBgmBuf);
}

void VocalGzzioProcessor::toggleWavRecording()
{
    if (isWavRecording()) stopAndSaveWavRecording();
    else                  startWavRecording();
}

bool VocalGzzioProcessor::saveRetroWavRecording()
{
    const int filled = juce::jlimit (0, retroMaxSamples, retroFilled.load (std::memory_order_relaxed));
    if (filled < 1024 || retroMaxSamples <= 0)
    {
        const juce::ScopedLock sl (bgmMetaLock);
        lastSavedWavStatus = juce::String::fromUTF8 ("⚠ まだ直前の音声が貯まっていません（数秒歌ってから押してください）");
        return false;
    }

    retroFreeze.store (true, std::memory_order_release);
    const int wp = retroWritePos.load (std::memory_order_relaxed);
    juce::AudioBuffer<float> orderedDry (2, filled);
    juce::AudioBuffer<float> orderedWet (2, filled);
    juce::AudioBuffer<float> orderedBgm (2, filled);
    const int startIdx = (wp - filled + retroMaxSamples) % retroMaxSamples;
    const bool haveBgmBuf = (retroBgmBuf.getNumSamples() >= retroMaxSamples);
    for (int ch = 0; ch < 2; ++ch)
    {
        const float* sD = retroDryBuf.getReadPointer (ch);
        const float* sW = retroWetBuf.getReadPointer (ch);
        const float* sB = haveBgmBuf ? retroBgmBuf.getReadPointer (ch) : nullptr;
        float* dD = orderedDry.getWritePointer (ch);
        float* dW = orderedWet.getWritePointer (ch);
        float* dB = orderedBgm.getWritePointer (ch);
        for (int i = 0; i < filled; ++i)
        {
            const int idx = (startIdx + i) % retroMaxSamples;
            dD[i] = sD[idx];
            dW[i] = sW[idx];
            dB[i] = sB ? sB[idx] : 0.0f;
        }
    }
    retroFreeze.store (false, std::memory_order_release);
    return writeDryWetWavPair (orderedDry, orderedWet, filled, juce::String::fromUTF8 ("直前30秒さかのぼり"), &orderedBgm);
}

//==============================================================================
// v5.5.0: ⚡ 音ズレ1クリック自動計測 / 🌐 アプリ別カラオケ音声取込 / 🎹 コード名取得 / 🎬 SNS動画保存
void VocalGzzioProcessor::startSyncAutoCalibration() noexcept
{
    if (syncCalibRunning.load (std::memory_order_relaxed))
        return;
    syncCalibNoisePeak   = 0.0f;
    syncCalibDetectedAt  = -1;
    syncCalibDetectedAmp = 0.0f;
    syncCalibPos.store (0, std::memory_order_relaxed);
    syncCalibResultCode.store (0, std::memory_order_relaxed);
    syncCalibRunning.store (true, std::memory_order_release);
}

juce::String VocalGzzioProcessor::getSyncCalibStatusText (bool english) const
{
    if (syncCalibRunning.load (std::memory_order_relaxed))
        return english ? "Measuring speaker-to-mic click latency..."
                       : juce::String::fromUTF8 ("⚡ クリック音で往復遅延を自動計測中…（マイクをスピーカー/ヘッドホンへ近づけてください）");

    const int res = syncCalibResultCode.load (std::memory_order_acquire);
    if (res > 0)
    {
        const float rt = syncCalibMeasuredRtMs.load (std::memory_order_relaxed);
        const int off  = syncOffsetMs.load (std::memory_order_relaxed);
        return english ? ("Auto-synced: " + juce::String (off) + " ms (Round-trip " + juce::String (rt, 1) + " ms)")
                       : (juce::String::fromUTF8 ("✅ 自動補正完了: ") + juce::String (off)
                          + juce::String::fromUTF8 (" ms（実測往復 ") + juce::String (rt, 1) + " ms)");
    }
    if (res < 0)
        return english ? "Click not detected. Hold mic closer to speaker/headphones and retry."
                       : juce::String::fromUTF8 ("⚠ クリック音が検出できませんでした（マイクをヘッドホン/スピーカーに近づけて再実行するか、手動スライダーで調整してください）");

    return {};
}

bool VocalGzzioProcessor::startAppAudioCapture (juce::uint32 pid, const juce::String& label, bool english)
{
    juce::ignoreUnused (english);
    // ファイルBGMと同時再生して二重伴奏にならないよう、内蔵ファイルBGM再生中なら一時停止する
    if (bgmPlaying.load (std::memory_order_relaxed))
        bgmPlaying.store (false, std::memory_order_relaxed);

    return appAudioCap.start (pid, label);
}

juce::String VocalGzzioProcessor::getDetectedBgmChordName() const
{
    const int code = bgmLiveChordCode.load (std::memory_order_relaxed);
    if (code < 0)
        return {};
    static const char* const kRoots[12] = {
        "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"
    };
    const int root = (code / 4) % 12;
    const int qual = code & 3;
    juce::String name (kRoots[root]);
    if (qual == 1)      name += "m";
    else if (qual == 2) name += "7";
    return name;
}

bool VocalGzzioProcessor::exportLastTakeSnsVideoAsync (bool vertical9x16,
                                                       bool compareBeforeAfter,
                                                       const gz::SnsVideoExporter::Options& styleTemplate)
{
    if (snsVideoExporting.load (std::memory_order_acquire))
        return false;

    if (snsVideoExportThread.joinable())
        snsVideoExportThread.join();

    const double sr = currentSampleRate > 1000.0 ? currentSampleRate : 48000.0;
    juce::AudioBuffer<float> dryCopy, wetCopy, bgmCopy;
    int frames = 0;

    // 1) 直近に停止したWAV録音テイクがあれば全長（最大120秒）を使用し、無ければ直前30秒さかのぼりバッファから取得
    const int wavFrames = juce::jlimit (0, wavRecMaxSamples, wavRecPos.load (std::memory_order_relaxed));
    if (! wavRecording.load (std::memory_order_acquire)
        && wavFrames >= 1024
        && wavRecWetBuf.getNumSamples() >= wavFrames
        && wavRecDryBuf.getNumSamples() >= wavFrames)
    {
        frames = wavFrames;
        dryCopy.setSize (2, frames, false, false, false);
        wetCopy.setSize (2, frames, false, false, false);
        bgmCopy.setSize (2, frames, false, true,  false);
        for (int ch = 0; ch < 2; ++ch)
        {
            dryCopy.copyFrom (ch, 0, wavRecDryBuf, ch, 0, frames);
            wetCopy.copyFrom (ch, 0, wavRecWetBuf, ch, 0, frames);
            if (wavRecBgmBuf.getNumSamples() >= frames)
                bgmCopy.copyFrom (ch, 0, wavRecBgmBuf, ch, 0, frames);
        }
    }
    else
    {
        const int filled = juce::jlimit (0, retroMaxSamples, retroFilled.load (std::memory_order_relaxed));
        if (filled >= 1024 && retroMaxSamples > 0
            && retroWetBuf.getNumSamples() >= retroMaxSamples
            && retroDryBuf.getNumSamples() >= retroMaxSamples)
        {
            frames = filled;
            dryCopy.setSize (2, frames, false, false, false);
            wetCopy.setSize (2, frames, false, false, false);
            bgmCopy.setSize (2, frames, false, true,  false);

            retroFreeze.store (true, std::memory_order_release);
            const int wp = retroWritePos.load (std::memory_order_relaxed);
            const int startIdx = (wp - filled + retroMaxSamples) % retroMaxSamples;
            const bool haveBgm = (retroBgmBuf.getNumSamples() >= retroMaxSamples);
            for (int ch = 0; ch < 2; ++ch)
            {
                const float* sD = retroDryBuf.getReadPointer (ch);
                const float* sW = retroWetBuf.getReadPointer (ch);
                const float* sB = haveBgm ? retroBgmBuf.getReadPointer (ch) : nullptr;
                float* dD = dryCopy.getWritePointer (ch);
                float* dW = wetCopy.getWritePointer (ch);
                float* dB = bgmCopy.getWritePointer (ch);
                for (int i = 0; i < frames; ++i)
                {
                    const int idx = (startIdx + i) % retroMaxSamples;
                    dD[i] = sD[idx];
                    dW[i] = sW[idx];
                    dB[i] = sB != nullptr ? sB[idx] : 0.0f;
                }
            }
            retroFreeze.store (false, std::memory_order_release);
        }
    }

    if (frames < 1024)
    {
        const juce::ScopedLock sl (bgmMetaLock);
        const auto msg = styleTemplate.english
                             ? "⚠ Sing for a few seconds or record a WAV take before exporting an SNS video."
                             : juce::String::fromUTF8 ("⚠ まだ録音音声がありません（数秒歌うか、WAV録音を停止してから押してください）");
        snsVideoExportStatus = msg;
        lastSavedWavStatus   = msg;
        return false;
    }

    // 2) Dry(+BGM) と -14.0 LUFS マスタリング済み Wet(+BGM) を合成
    const bool hasBgm = (bgmCopy.getMagnitude (0, frames) > 0.0005f);
    juce::AudioBuffer<float> dryMix (2, frames);
    juce::AudioBuffer<float> wetMix (2, frames);
    for (int ch = 0; ch < 2; ++ch)
    {
        dryMix.copyFrom (ch, 0, dryCopy, ch, 0, frames);
        wetMix.copyFrom (ch, 0, wetCopy, ch, 0, frames);
        if (hasBgm)
        {
            dryMix.addFrom (ch, 0, bgmCopy, ch, 0, frames);
            wetMix.addFrom (ch, 0, bgmCopy, ch, 0, frames);
        }
    }

    // -14.0 LUFS 自動音圧最適化 + -1.0 dBTP ソフトニーリミッター（SNS投稿時に他動画に音負けしない標準音圧）
    {
        double sumSq = 0.0;
        int gatedCount = 0;
        const int blockLen = 1024;
        const float gateThrSq = juce::Decibels::decibelsToGain (-52.0f) * juce::Decibels::decibelsToGain (-52.0f);
        const float* rL = wetMix.getReadPointer (0);
        const float* rR = wetMix.getReadPointer (1);
        for (int b = 0; b < frames; b += blockLen)
        {
            const int n = juce::jmin (blockLen, frames - b);
            double blkSq = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const float xL = rL[b + i], xR = rR[b + i];
                blkSq += 0.5 * ((double) xL * xL + (double) xR * xR);
            }
            if (blkSq / (double) juce::jmax (1, n) > (double) gateThrSq)
            {
                sumSq += blkSq;
                gatedCount += n;
            }
        }
        float boostDb = 0.0f;
        if (gatedCount > 0)
        {
            const float curLufs = 10.0f * std::log10 ((float) (sumSq / (double) gatedCount) + 1.0e-12f);
            boostDb = juce::jlimit (-8.0f, 14.0f, -14.0f - curLufs);
        }
        const float linGain = juce::Decibels::decibelsToGain (boostDb);
        const float ceiling = 0.8912509f; // -1.0 dBTP
        const float knee    = 0.7079458f; // -3.0 dBFS
        for (int ch = 0; ch < 2; ++ch)
        {
            float* w = wetMix.getWritePointer (ch);
            for (int i = 0; i < frames; ++i)
            {
                float x = w[i] * linGain;
                const float ax = std::abs (x);
                if (ax > knee)
                    x = std::copysign (knee + (ceiling - knee) * std::tanh ((ax - knee) / (ceiling - knee)), x);
                w[i] = x;
            }
        }
    }

    gz::SnsVideoExporter::Options opt = styleTemplate;
    opt.width              = vertical9x16 ? 720 : 1280;
    opt.height             = vertical9x16 ? 1280 : 720;
    opt.fps                = 30;
    opt.compareBeforeAfter = compareBeforeAfter;
    opt.showWatermark      = snsWatermarkOn.load (std::memory_order_relaxed);
    opt.showAvatar         = snsAvatarOn.load (std::memory_order_relaxed);
    {
        const juce::ScopedLock sl (bgmMetaLock);
        opt.avatarClosedImg = snsAvatarClosedImg;
        opt.avatarOpenImg   = snsAvatarOpenImg;
    }
    if (opt.titleText.trim().isEmpty())
    {
        const auto appLbl = appAudioCap.isCapturing() ? appAudioCap.getActiveLabel() : getBgmTitle();
        opt.titleText = appLbl.isNotEmpty() ? appLbl : "VocalGzzio Studio Take";
    }
    if (opt.subTitleText.trim().isEmpty())
        opt.subTitleText = opt.english ? "-14 LUFS Auto-Mastered Vocal Mix"
                                       : juce::String::fromUTF8 ("-14 LUFS 自動音圧最適化ミックス");

    auto dir = getRecordingsDirectory();
    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S");
    const juce::String aspectTag = vertical9x16 ? "9x16_Shorts" : "16x9_SNS";
    const juce::String modeTag   = compareBeforeAfter ? "_BeforeAfter" : "";
    auto outFile = dir.getNonexistentChildFile ("VocalGzzio_" + aspectTag + modeTag + "_" + stamp, ".mp4", false);

    {
        const juce::ScopedLock sl (bgmMetaLock);
        snsVideoExportStatus = opt.english ? "🎬 Rendering SNS MP4 video..."
                                           : juce::String::fromUTF8 ("🎬 SNS投稿用MP4ビジュアライザ動画を書き出し中…");
        lastSavedWavStatus = snsVideoExportStatus;
    }

    snsVideoCancelFlag.store (false, std::memory_order_relaxed);
    snsVideoExportProgress.store (0.01f, std::memory_order_relaxed);
    snsVideoExporting.store (true, std::memory_order_release);

    snsVideoExportThread = std::thread ([this,
                                         outFile,
                                         sr,
                                         opt,
                                         dryBuf = std::move (dryMix),
                                         wetBuf = std::move (wetMix)]() mutable
    {
        juce::String errMsg;
        const bool ok = gz::SnsVideoExporter::exportMp4 (outFile, dryBuf, wetBuf, sr, opt,
                                                         &snsVideoExportProgress,
                                                         &snsVideoCancelFlag,
                                                         &errMsg);
        {
            const juce::ScopedLock sl (bgmMetaLock);
            if (ok)
            {
                lastSnsVideoFile = outFile;
                const double sec = (double) wetBuf.getNumSamples() / juce::jmax (1000.0, sr);
                snsVideoExportStatus = (opt.english ? "✅ Saved SNS MP4 (" : juce::String::fromUTF8 ("✅ SNS動画保存完了 ("))
                                     + juce::String (sec, 1)
                                     + (opt.english ? "s / H.264+AAC): " : juce::String::fromUTF8 ("秒 / MP4): "))
                                     + outFile.getFileName();
            }
            else
            {
                snsVideoExportStatus = juce::String::fromUTF8 ("⚠ ")
                                     + (errMsg.isNotEmpty() ? errMsg : juce::String::fromUTF8 ("MP4動画書き出しに失敗しました"));
            }
            lastSavedWavStatus = snsVideoExportStatus;
        }
        snsVideoExporting.store (false, std::memory_order_release);
    });

    return true;
}

bool VocalGzzioProcessor::runVoiceTargetDiagnosis (int targetStyle)
{
    targetStyle = juce::jlimit (0, 4, targetStyle);
    lastVoiceTargetStyle.store (targetStyle, std::memory_order_relaxed);

    const double sr = currentSampleRate > 1000.0 ? currentSampleRate : 48000.0;
    // 1) 5秒試聴ルーパーの録音があればそれを使い、無ければ直前30秒リングバッファの最新5秒を使う
    std::vector<float> mono;
    const int audLen = auditionLen.load (std::memory_order_relaxed);
    if (audLen >= (int) (0.5 * sr) && auditionBuf.getNumSamples() >= audLen)
    {
        mono.resize ((size_t) audLen);
        const float* L = auditionBuf.getReadPointer (0);
        const float* R = auditionBuf.getReadPointer (1);
        for (int i = 0; i < audLen; ++i) mono[(size_t) i] = 0.5f * (L[i] + R[i]);
    }
    else
    {
        const int filled = juce::jlimit (0, retroMaxSamples, retroFilled.load (std::memory_order_relaxed));
        const int analyzeLen = juce::jmin (filled, (int) (5.0 * sr));
        if (analyzeLen > 1024 && retroDryBuf.getNumSamples() >= retroMaxSamples)
        {
            mono.resize ((size_t) analyzeLen);
            const int wp = retroWritePos.load (std::memory_order_relaxed);
            const int startIdx = (wp - analyzeLen + retroMaxSamples) % retroMaxSamples;
            const float* L = retroDryBuf.getReadPointer (0);
            const float* R = retroDryBuf.getReadPointer (1);
            for (int i = 0; i < analyzeLen; ++i)
            {
                const int idx = (startIdx + i) % retroMaxSamples;
                mono[(size_t) i] = 0.5f * (L[idx] + R[idx]);
            }
        }
    }

    // 4帯域エネルギー（0:低中域温かみ 240Hz, 1:声芯 2000Hz, 2:サ行・輪郭 5200Hz, 3:空気感 10500Hz）を算出
    // ※16kHz / 22.05kHz (Bluetooth HFP / MME) 等の低サンプルレート環境でもナイキスト周波数超えアサートが起きないよう 0.44*sr 上限で安全クランプ
    float userNorm[4] = { 0.50f, 0.52f, 0.48f, 0.44f };
    bool measuredFromVoice = false;
    if (mono.size() >= 2048)
    {
        double eBand[4] = { 1e-9, 1e-9, 1e-9, 1e-9 };
        const float freqs[4] = { 240.0f, 2000.0f, 5200.0f, 10500.0f };
        const float qs[4]    = { 0.8f,   0.9f,    1.1f,    0.8f     };
        double totalVoiced = 0.0;
        const float maxSafeFreq = juce::jmax (100.0f, (float) (sr * 0.44));
        for (int b = 0; b < 4; ++b)
        {
            juce::dsp::IIR::Filter<float> bp;
            const float fClamped = juce::jlimit (40.0f, maxSafeFreq, freqs[b]);
            bp.coefficients = juce::dsp::IIR::Coefficients<float>::makeBandPass (sr, fClamped, qs[b]);
            if (bp.coefficients == nullptr) continue;
            double s = 0.0;
            for (size_t i = 0; i < mono.size(); ++i)
            {
                const float y = bp.processSample (mono[i]);
                s += (double) y * y;
                if (b == 0) totalVoiced += (double) mono[i] * mono[i];
            }
            eBand[b] = s / (double) mono.size();
        }
        const double rms = std::sqrt (totalVoiced / (double) mono.size());
        if (rms > 0.001)
        {
            measuredFromVoice = true;
            const double tot = eBand[0] + eBand[1] + eBand[2] + eBand[3] + 1e-9;
            const float dbRel[4] = {
                10.0f * std::log10 ((float) (eBand[0] / tot) + 1e-6f),
                10.0f * std::log10 ((float) (eBand[1] / tot) + 1e-6f),
                10.0f * std::log10 ((float) (eBand[2] / tot) + 1e-6f),
                10.0f * std::log10 ((float) (eBand[3] / tot) + 1e-6f)
            };
            userNorm[0] = juce::jlimit (0.15f, 0.92f, 0.65f + (dbRel[0] + 4.0f) * 0.05f);
            userNorm[1] = juce::jlimit (0.15f, 0.92f, 0.65f + (dbRel[1] + 5.0f) * 0.05f);
            userNorm[2] = juce::jlimit (0.15f, 0.92f, 0.60f + (dbRel[2] + 9.0f) * 0.05f);
            userNorm[3] = juce::jlimit (0.15f, 0.92f, 0.60f + (dbRel[3] + 12.0f) * 0.05f);
        }
    }

    struct TargetSpec
    {
        const char* name;
        float bands[4]; // 倍音VELVET, 声芯FOCUS, 空気SILK, 立体HALO の目標プロファイル
        float mudDb, presDb, airDb, deessPct, drivePct;
        float consPct, brPct, ringPct, susPct, resPct, ridePct;
    };
    static const TargetSpec specs[5] = {
        { "透明感ウィスパー（バラード・ASMR）",     { 0.42f, 0.56f, 0.88f, 0.68f }, -2.2f, 3.0f, 7.5f, 34.0f, 16.0f, 18.0f, 34.0f, 22.0f, 36.0f, 30.0f, 46.0f },
        { "芯のあるリードボーカル（王道ポップス）", { 0.68f, 0.86f, 0.64f, 0.44f }, -1.8f, 4.8f, 5.5f, 26.0f, 32.0f, 30.0f, 16.0f, 36.0f, 28.0f, 38.0f, 44.0f },
        { "ブライト・ポップ（華やか高域＆立体）",   { 0.54f, 0.78f, 0.84f, 0.62f }, -2.0f, 4.5f, 7.0f, 30.0f, 22.0f, 36.0f, 26.0f, 32.0f, 24.0f, 34.0f, 42.0f },
        { "ウォーム・ラジオ低音（落ち着いた深み）", { 0.84f, 0.70f, 0.42f, 0.24f }, -0.8f, 2.6f, 3.0f, 36.0f, 38.0f, 32.0f, 12.0f, 22.0f, 20.0f, 32.0f, 48.0f },
        { "アコースティック・弾き語り（中域輪郭）", { 0.60f, 0.82f, 0.58f, 0.36f }, -2.6f, 4.2f, 4.8f, 28.0f, 26.0f, 28.0f, 16.0f, 28.0f, 28.0f, 36.0f, 40.0f }
    };
    const auto& sp = specs[targetStyle];

    for (int b = 0; b < 4; ++b)
    {
        voiceDiagUserBands[b].store (userNorm[b], std::memory_order_relaxed);
        voiceDiagTargetBands[b].store (sp.bands[b], std::memory_order_relaxed);
    }

    // ユーザーの声の帯域バランスとの差分を加味して2Dオーブ4軸＋EQ＋声質補正DSPを自動調律
    const float diffBody  = userNorm[0] - 0.52f;
    const float diffFocus = 0.55f - userNorm[1];
    const float diffSib   = userNorm[2] - 0.50f;
    const float diffAir   = 0.48f - userNorm[3];

    const float outVelvet = juce::jlimit (10.0f, 95.0f, (sp.bands[0] - diffBody * 0.25f) * 100.0f);
    const float outFocus  = juce::jlimit (15.0f, 95.0f, (sp.bands[1] + diffFocus * 0.30f) * 100.0f);
    const float outSilk   = juce::jlimit (15.0f, 95.0f, (sp.bands[2] + diffAir * 0.30f) * 100.0f);
    const float outHalo   = juce::jlimit (5.0f,  90.0f, sp.bands[3] * 100.0f);
    const float outMud    = juce::jlimit (-6.0f, 0.0f,  sp.mudDb - juce::jmax (0.0f, diffBody * 4.5f));
    const float outPres   = juce::jlimit (0.0f,  8.0f,  sp.presDb + diffFocus * 3.0f);
    const float outAir    = juce::jlimit (0.0f,  9.0f,  sp.airDb  + diffAir * 3.5f);
    const float outDeess  = juce::jlimit (15.0f, 65.0f, sp.deessPct + diffSib * 30.0f);
    const float outRes    = juce::jlimit (20.0f, 65.0f, sp.resPct + juce::jmax (0.0f, diffBody) * 28.0f + juce::jmax (0.0f, -diffFocus) * 24.0f);
    const float outCons   = juce::jlimit (12.0f, 55.0f, sp.consPct + diffFocus * 26.0f);
    const float outBr     = juce::jlimit (6.0f,  48.0f, sp.brPct + diffAir * 24.0f);
    const float outRing   = juce::jlimit (12.0f, 48.0f, sp.ringPct + diffFocus * 22.0f);

    auto setP = [this] (const char* id, float val)
    {
        if (auto* p = apvts.getParameter (id))
            p->setValueNotifyingHost (p->convertTo0to1 (val));
    };
    setP ("argon_velvet", outVelvet);
    setP ("argon_focus",  outFocus);
    setP ("argon_silk",   outSilk);
    setP ("argon_halo",   outHalo);
    setP ("mud",          outMud);
    setP ("presence",     outPres);
    setP ("air",          outAir);
    setP ("deess",        outDeess);
    setP ("drive",        sp.drivePct);
    setP ("res_amt",      outRes);
    setP ("ride_amt",     sp.ridePct);
    setP ("cons_amt",     outCons);
    setP ("br_amt",       outBr);
    setP ("ring",         outRing);
    setP ("sustain",      sp.susPct);

    const char* voiceTypeTag = "中音域・ナチュラル型";
    if (measuredFromVoice && mono.size() >= 2048)
    {
        // v5.7.0: 5秒ターゲット診断でも12帯域・12タイプJ-Pop声質カルテ解析を実行し、カルテ統計とUI表示を同期更新
        gz::v570::JPopVocalKarteAnalyzer localKarte;
        localKarte.prepare (sr);
        const float floorEst = juce::jmax (1.0e-5f, dnFloor[1] + dnFloor[2]);
        for (size_t pos = 0; pos < mono.size(); pos += 512)
        {
            const int blk = (int) std::min<size_t> (512, mono.size() - pos);
            localKarte.pushBlock (mono.data() + pos, nullptr, blk, 0.0f, 0.0f, floorEst);
        }
        const double meanSqAll = [&]() {
            double s = 0.0;
            for (float v : mono) s += (double) v * (double) v;
            return s / (double) mono.size();
        }();
        const float fbRmsDb = (float) (10.0 * std::log10 (meanSqAll + 1.0e-12));
        const auto kr = localKarte.buildReport (fbRmsDb, 3.2f, targetStyle == 3);
        karteArchetype.store (kr.archetype, std::memory_order_relaxed);
        karteMeanF0Hz.store (kr.meanF0Hz, std::memory_order_relaxed);
        karteSpanSemitones.store (kr.pitchSpanSemitones, std::memory_order_relaxed);
        karteHnr01.store (kr.hnr01, std::memory_order_relaxed);
        karteAxisScores[0].store (kr.scoreClarity01,     std::memory_order_relaxed);
        karteAxisScores[1].store (kr.scoreWarmth01,      std::memory_order_relaxed);
        karteAxisScores[2].store (kr.scoreBreathGloss01, std::memory_order_relaxed);
        karteAxisScores[3].store (kr.scoreCorePower01,   std::memory_order_relaxed);
        karteAxisScores[4].store (kr.scoreSmoothness01,  std::memory_order_relaxed);
        karteAxisScores[5].store (kr.scoreExpressive01,  std::memory_order_relaxed);
        if (targetStyle != 3)
            jpopPolishMode.store (kr.recJpopPolishMode, std::memory_order_relaxed);
        voiceTypeTag = gz::v570::JPopVocalKarteAnalyzer::archetypeNameJa (kr.archetype);
    }
    else
    {
        if      (userNorm[0] > 0.62f && userNorm[3] < 0.45f) voiceTypeTag = "中低音リッチ・チェスト優位型";
        else if (userNorm[3] > 0.58f && userNorm[0] < 0.46f) voiceTypeTag = "ハイトーン・クリア＆ブレス型";
        else if (userNorm[1] > 0.62f)                        voiceTypeTag = "声芯・ベルティング優位型";
        else if (userNorm[0] > 0.58f && userNorm[1] < 0.48f) voiceTypeTag = "ウォーム・ソフト発声型";
    }

    {
        const juce::ScopedLock sl (bgmMetaLock);
        voiceTargetSummary = (measuredFromVoice
            ? (juce::String::fromUTF8 ("声質カルテ [") + juce::String::fromUTF8 (voiceTypeTag) + juce::String::fromUTF8 ("] → 「"))
            : juce::String::fromUTF8 ("標準プロファイルに基づき、「"))
            + juce::String::fromUTF8 (sp.name)
            + juce::String::fromUTF8 ("」へ4軸バランス（倍音 ") + juce::String ((int) outVelvet)
            + juce::String::fromUTF8 ("% / 声芯 ") + juce::String ((int) outFocus)
            + juce::String::fromUTF8 ("% / 空気 ") + juce::String ((int) outSilk)
            + juce::String::fromUTF8 ("% / 立体 ") + juce::String ((int) outHalo)
            + juce::String::fromUTF8 ("%）とEQ・艶リリーフを最適化しました。");
    }
    markStateDirty();
    return true;
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VocalGzzioProcessor();
}

#if JUCE_WINDOWS
#ifndef NOMINMAX
 #define NOMINMAX
#endif
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <functiondiscoverykeys_devpkey.h>

void VocalGzzioProcessor::ensureStandaloneAppMutex() noexcept
{
    if (! isStandalone() || standaloneMutexHandle != nullptr || gz::isTestDataIsolated())
        return;
   #if VOCALGZZIO_TRIAL
    standaloneMutexHandle = ::CreateMutexW (nullptr, FALSE, L"VocalGzzioTrialStandaloneMutex");
   #else
    standaloneMutexHandle = ::CreateMutexW (nullptr, FALSE, L"VocalGzzioStandaloneMutex");
   #endif
}

void VocalGzzioProcessor::closeStandaloneAppMutex() noexcept
{
    if (standaloneMutexHandle != nullptr)
    {
        ::CloseHandle ((HANDLE) standaloneMutexHandle);
        standaloneMutexHandle = nullptr;
    }
}
#else
void VocalGzzioProcessor::ensureStandaloneAppMutex() noexcept {}
void VocalGzzioProcessor::closeStandaloneAppMutex() noexcept {}
#endif

#if JUCE_WINDOWS

namespace
{
    struct GzPolicyConfigWin10 : public IUnknown
    {
        virtual HRESULT STDMETHODCALLTYPE GetMixFormat (PCWSTR, WAVEFORMATEX**) = 0;
        virtual HRESULT STDMETHODCALLTYPE GetDeviceFormat (PCWSTR, INT, WAVEFORMATEX**) = 0;
        virtual HRESULT STDMETHODCALLTYPE ResetDeviceFormat (PCWSTR) = 0;
        virtual HRESULT STDMETHODCALLTYPE SetDeviceFormat (PCWSTR, WAVEFORMATEX*, WAVEFORMATEX*) = 0;
        virtual HRESULT STDMETHODCALLTYPE GetProcessingPeriod (PCWSTR, INT, PINT64, PINT64) = 0;
        virtual HRESULT STDMETHODCALLTYPE SetProcessingPeriod (PCWSTR, PINT64) = 0;
        virtual HRESULT STDMETHODCALLTYPE GetShareMode (PCWSTR, void*) = 0;
        virtual HRESULT STDMETHODCALLTYPE SetShareMode (PCWSTR, void*) = 0;
        virtual HRESULT STDMETHODCALLTYPE GetPropertyValue (PCWSTR, const PROPERTYKEY&, PROPVARIANT*) = 0;
        virtual HRESULT STDMETHODCALLTYPE SetPropertyValue (PCWSTR, const PROPERTYKEY&, PROPVARIANT*) = 0;
        virtual HRESULT STDMETHODCALLTYPE SetDefaultEndpoint (PCWSTR wszDeviceId, ERole eRole) = 0;
        virtual HRESULT STDMETHODCALLTYPE SetEndpointVisibility (PCWSTR, INT) = 0;
    };

    static GzPolicyConfigWin10* createPolicyConfig()
    {
        static const GUID clsidPolicyConfig = { 0x870af99c, 0x171d, 0x4f9e, { 0xaf, 0x0d, 0xe6, 0x3d, 0xf4, 0x0c, 0x2b, 0xc9 } };
        static const GUID iidPolicyConfig10 = { 0xf8679f50, 0x850a, 0x41cf, { 0x9c, 0x72, 0x43, 0x0f, 0x29, 0x02, 0x90, 0xc8 } };
        static const GUID iidPolicyConfig7  = { 0x568b9108, 0x44bf, 0x40b4, { 0x90, 0x06, 0x86, 0xaf, 0xe5, 0xb5, 0xa6, 0x20 } };

        GzPolicyConfigWin10* pConfig = nullptr;
        HRESULT hr = CoCreateInstance (clsidPolicyConfig, nullptr, CLSCTX_ALL, iidPolicyConfig10, (void**) &pConfig);
        if (FAILED (hr) || pConfig == nullptr)
            hr = CoCreateInstance (clsidPolicyConfig, nullptr, CLSCTX_ALL, iidPolicyConfig7, (void**) &pConfig);
        return SUCCEEDED (hr) ? pConfig : nullptr;
    }

    static void setWindowsEndpointDefaultAllRoles (PCWSTR devId)
    {
        if (devId == nullptr || devId[0] == L'\0') return;
        if (auto* pConfig = createPolicyConfig())
        {
            pConfig->SetDefaultEndpoint (devId, eConsole);
            pConfig->SetDefaultEndpoint (devId, eMultimedia);
            pConfig->SetDefaultEndpoint (devId, eCommunications);
            pConfig->Release();
        }
    }

    static bool trySetMmDeviceSampleRate (IMMDevice* dev, DWORD targetSampleRate)
    {
        if (dev == nullptr || targetSampleRate < 8000) return false;
        LPWSTR wstrId = nullptr;
        if (FAILED (dev->GetId (&wstrId)) || wstrId == nullptr) return false;

        bool changed = false;
        if (auto* pConfig = createPolicyConfig())
        {
            WAVEFORMATEX* pwfx = nullptr;
            if (SUCCEEDED (pConfig->GetDeviceFormat (wstrId, 0, &pwfx)) && pwfx != nullptr)
            {
                if (pwfx->nSamplesPerSec != targetSampleRate && pwfx->nBlockAlign > 0)
                {
                    pwfx->nSamplesPerSec = targetSampleRate;
                    pwfx->nAvgBytesPerSec = pwfx->nSamplesPerSec * pwfx->nBlockAlign;
                    if (SUCCEEDED (pConfig->SetDeviceFormat (wstrId, pwfx, nullptr)))
                        changed = true;
                }
                CoTaskMemFree (pwfx);
            }
            pConfig->Release();
        }
        CoTaskMemFree (wstrId);
        return changed;
    }

    static juce::String getMmDeviceFriendlyName (IMMDevice* dev)
    {
        if (dev == nullptr) return {};
        IPropertyStore* props = nullptr;
        juce::String result;
        if (SUCCEEDED (dev->OpenPropertyStore (STGM_READ, &props)) && props != nullptr)
        {
            PROPVARIANT varName;
            PropVariantInit (&varName);
            if (SUCCEEDED (props->GetValue (PKEY_Device_FriendlyName, &varName)) && varName.vt == VT_LPWSTR && varName.pwszVal != nullptr)
                result = juce::String (varName.pwszVal);
            PropVariantClear (&varName);
            props->Release();
        }
        return result;
    }

    static double getMmDeviceSampleRate (IMMDevice* dev)
    {
        if (dev == nullptr) return 0.0;
        double sr = 0.0;
        IAudioClient* client = nullptr;
        if (SUCCEEDED (dev->Activate (__uuidof (IAudioClient), CLSCTX_ALL, nullptr, (void**) &client)) && client != nullptr)
        {
            WAVEFORMATEX* pwfx = nullptr;
            if (SUCCEEDED (client->GetMixFormat (&pwfx)) && pwfx != nullptr)
            {
                sr = (double) pwfx->nSamplesPerSec;
                CoTaskMemFree (pwfx);
            }
            client->Release();
        }
        return sr;
    }

    // サウンドハウス・Amazonで流通する主要60ブランド・160機種以上のインターフェース／配信ミキサー／USBマイク／VR機器を網羅
    static bool doesEndpointMatchHardware (const juce::String& wdmName, const juce::String& activeHwName)
    {
        if (wdmName.isEmpty() || activeHwName.isEmpty()) return false;
        static const char* const kBrandTokens[] = {
            // YAMAHA / Steinberg
            "AG03", "AG06", "AG08", "ZG01", "ZG02", "YH-G01", "UR12", "UR22", "UR24", "UR44", "UR816", "URX", "UR-RT", "IXO12", "IXO22", "IXO", "Steinberg", "Yamaha",
            // Roland / BOSS
            "Rubix", "BRIDGE CAST", "GO:MIXER", "VT-4", "E-4", "GIGCASTER", "Roland", "BOSS",
            // Focusrite
            "Focusrite", "Scarlett", "Vocaster", "Clarett",
            // Solid State Logic (SSL)
            "SSL", "Solid State Logic",
            // MOTU
            "MOTU", "M2", "M4", "M6", "UltraLite", "828", "Track16", "MicroBook",
            // Universal Audio
            "Volt", "Apollo", "Arrow", "Universal Audio",
            // RME
            "RME", "Babyface", "Fireface", "Digiface", "Madiface",
            // Audient
            "Audient", "iD4", "iD14", "iD24", "iD44", "EVO 4", "EVO 8", "EVO 16", "EVO",
            // audio-technica
            "AT-UMX3", "AT2020", "AT2040", "AT-BHA", "audio-technica", "Audio-Technica",
            // ZOOM (32bit float / Streaming / Podcast)
            "ZOOM", "UAC-232", "UAC-432", "UAC-", "AMS-22", "AMS-24", "AMS-44", "AMS-", "PodTrak", "LiveTrak",
            // TASCAM
            "TASCAM", "US-1x2", "US-2x2", "US-4x4", "US-32", "US-42", "MiNiSTUDIO", "Series 102", "Series 208", "Portacapture", "Mixcast", "FR-AV2",
            // PreSonus
            "PreSonus", "AudioBox", "Revelator", "Studio 24", "Studio 26", "Studio 68", "Studio 18", "Quantum",
            // Arturia & Native Instruments
            "MiniFuse", "AudioFuse", "Arturia", "Komplete", "Native Instruments",
            // Lewitt & Topping
            "Lewitt", "CONNECT 2", "CONNECT 6", "Topping", "E2x2", "E4x4",
            // RODE / Elgato / TC Helicon (Multi-bus Streaming Mixers)
            "RODECaster", "Streamer X", "AI-1", "RODE", "Rode",
            "Wave XLR", "Wave:3", "Wave:1", "Wave Link", "Elgato",
            "GoXLR", "TC-Helicon", "Perform-V",
            // Antelope Audio & Apogee & Neumann
            "Antelope", "Zen Go", "Zen Quadro", "Zen Tour", "Discrete",
            "Apogee", "Boom", "Duet", "Symphony",
            "Neumann", "MT 48",
            // Mackie / Blackstar / IK Multimedia / iConnectivity / Cranborne / Allen & Heath
            "Mackie", "Onyx", "ProFX", "M-Caster", "MainStream", "DLZ",
            "Blackstar", "Polar", "IK Multimedia", "AXE I/O", "iRig",
            "iConnectivity", "AUDIO4c", "Cranborne", "Camden", "Allen & Heath", "ZEDi",
            // Behringer & M-Audio
            "Behringer", "UMC", "UM2", "U-Phoria", "FLOW 8", "Xenyx",
            "M-Audio", "M-Track", "AIR 192",
            // Amazon Best-Selling Gaming Mixers / USB Mics / Headsets / VR
            "FIFINE", "AmpliGame", "SC3", "Maono", "Maonocaster", "AME2", "G1 NEO",
            "Razer", "Seiren", "Sound Blaster", "GC7", "SteelSeries", "GameDAC", "Arctis", "Sonar", "MixAmp", "Astro",
            "HyperX", "QuadCast", "SoloCast", "Yeti", "Blue Microphones", "Shure", "MV7", "MVX2U",
            "INZONE", "Logicool", "Logitech", "Oculus", "Quest", "Steam Streaming", "VIVE", "Index", "PICO"
        };
        for (const char* tok : kBrandTokens)
        {
            const juce::String t (tok);
            if (activeHwName.containsIgnoreCase (t) && wdmName.containsIgnoreCase (t))
                return true;
        }
        return false;
    }
}
#endif

double gz::StreamOut::inspectAndHealWindowsAudioForInterface (const juce::String& activeHardwareName,
                                                              juce::String* outRealSpeaker,
                                                              juce::String* outRealMic,
                                                              juce::String* outDiagReport)
{
   #if JUCE_WINDOWS
    // 1. Windowsの「通信時の音量80%減衰(ダッキング)」を「何もしない(3)」に設定
    {
        HKEY hKey = nullptr;
        if (RegCreateKeyExW (HKEY_CURRENT_USER, L"Software\\Microsoft\\Multimedia\\Audio",
                             0, nullptr, 0, KEY_SET_VALUE, nullptr, &hKey, nullptr) == ERROR_SUCCESS && hKey != nullptr)
        {
            const DWORD pref = 3; // 3 = Do nothing (何もしない)
            RegSetValueExW (hKey, L"UserDuckingPreference", 0, REG_DWORD, reinterpret_cast<const BYTE*> (&pref), sizeof (pref));
            RegCloseKey (hKey);
        }
    }

    double detectedRate = 0.0;
    double hwRenderRate = 0.0;
    juce::String hwRenderName;
    bool restoredDefaultSpk = false;
    bool alignedHwFormat = false;

    const HRESULT hrCom = CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED);
    IMMDeviceEnumerator* pEnum = nullptr;
    if (SUCCEEDED (CoCreateInstance (__uuidof (MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof (IMMDeviceEnumerator), (void**) &pEnum)) && pEnum != nullptr)
    {
        // 2. 既定の再生デバイス(スピーカー/ヘッドホン)が仮想ドライバに奪われていないか点検
        bool needRestoreRender = false;
        for (ERole role : { eConsole, eMultimedia, eCommunications })
        {
            IMMDevice* defDev = nullptr;
            if (SUCCEEDED (pEnum->GetDefaultAudioEndpoint (eRender, role, &defDev)) && defDev != nullptr)
            {
                const auto name = getMmDeviceFriendlyName (defDev);
                if (isVirtualLoopbackName (name))
                    needRestoreRender = true;
                else if (role == eConsole)
                {
                    if (outRealSpeaker != nullptr) *outRealSpeaker = name;
                    detectedRate = getMmDeviceSampleRate (defDev);
                }
                defDev->Release();
            }
        }

        // 3. 全アクティブ再生エンドポイントを走査し、(A) 既定スピーカー救出候補 と (B) 同一ハードウェアの全WDM再生バス(GAME/CHAT/MAIN/AUX等) を特定する
        std::vector<IMMDevice*> matchedRenderDevs;
        {
            IMMDeviceCollection* pCol = nullptr;
            if (SUCCEEDED (pEnum->EnumAudioEndpoints (eRender, DEVICE_STATE_ACTIVE, &pCol)) && pCol != nullptr)
            {
                UINT count = 0;
                pCol->GetCount (&count);
                IMMDevice* bestSpk = nullptr;
                int bestScore = -1000;
                for (UINT i = 0; i < count; ++i)
                {
                    IMMDevice* item = nullptr;
                    if (SUCCEEDED (pCol->Item (i, &item)) && item != nullptr)
                    {
                        const auto name = getMmDeviceFriendlyName (item);
                        if (! isVirtualLoopbackName (name))
                        {
                            int score = 10;
                            if (doesEndpointMatchHardware (name, activeHardwareName))
                            {
                                score += 90;
                                item->AddRef();
                                matchedRenderDevs.push_back (item);
                                if (hwRenderName.isEmpty())
                                {
                                    hwRenderName = name;
                                    hwRenderRate = getMmDeviceSampleRate (item);
                                }
                            }
                            if (name.containsIgnoreCase ("Rubix") || name.containsIgnoreCase ("Focusrite")
                                || name.containsIgnoreCase ("Steinberg") || name.containsIgnoreCase ("MOTU")
                                || name.containsIgnoreCase ("AG03") || name.containsIgnoreCase ("AG06")
                                || name.containsIgnoreCase ("AG08") || name.containsIgnoreCase ("ZG01")
                                || name.containsIgnoreCase ("ZG02") || name.containsIgnoreCase ("BRIDGE CAST")
                                || name.containsIgnoreCase ("AT-UMX3") || name.containsIgnoreCase ("Volt")
                                || name.containsIgnoreCase ("SSL") || name.containsIgnoreCase ("Audient")
                                || name.containsIgnoreCase ("RME") || name.containsIgnoreCase ("MiniFuse")
                                || name.containsIgnoreCase ("UAC-") || name.containsIgnoreCase ("GoXLR")
                                || name.containsIgnoreCase ("RODECaster") || name.containsIgnoreCase ("CONNECT")
                                || name.containsIgnoreCase ("E2x2") || name.containsIgnoreCase ("Zen Go")
                                || name.containsIgnoreCase ("Headphone")
                                || name.containsIgnoreCase (juce::String::fromUTF8 ("スピーカー"))
                                || name.containsIgnoreCase (juce::String::fromUTF8 ("ヘッドホン"))
                                || name.containsIgnoreCase ("OUT"))
                                score += 50;
                            if (name.containsIgnoreCase ("NVIDIA") || name.containsIgnoreCase ("AMD") || name.containsIgnoreCase ("Display"))
                                score -= 20;

                            if (score > bestScore)
                            {
                                if (bestSpk != nullptr) bestSpk->Release();
                                bestSpk = item;
                                bestSpk->AddRef();
                                bestScore = score;
                            }
                        }
                        item->Release();
                    }
                }
                if (bestSpk != nullptr)
                {
                    if (needRestoreRender || detectedRate <= 0.0)
                    {
                        const auto name = getMmDeviceFriendlyName (bestSpk);
                        if (outRealSpeaker != nullptr) *outRealSpeaker = name;
                        detectedRate = getMmDeviceSampleRate (bestSpk);
                        if (needRestoreRender)
                        {
                            LPWSTR wstrId = nullptr;
                            if (SUCCEEDED (bestSpk->GetId (&wstrId)) && wstrId != nullptr)
                            {
                                setWindowsEndpointDefaultAllRoles (wstrId);
                                restoredDefaultSpk = true;
                                CoTaskMemFree (wstrId);
                            }
                        }
                    }
                    bestSpk->Release();
                }
                pCol->Release();
            }
        }

        // 4. 全アクティブ録音エンドポイントを走査し、実マイク名と同一ハードウェアの全WDM録音バス(MAIN/CHAT/STREAM/LOOPBACK等)も特定する
        std::vector<IMMDevice*> matchedCaptureDevs;
        {
            IMMDevice* defCap = nullptr;
            if (SUCCEEDED (pEnum->GetDefaultAudioEndpoint (eCapture, eConsole, &defCap)) && defCap != nullptr)
            {
                const auto name = getMmDeviceFriendlyName (defCap);
                if (! isVirtualLoopbackName (name) && outRealMic != nullptr)
                    *outRealMic = name;
                defCap->Release();
            }

            IMMDeviceCollection* pCol = nullptr;
            if (SUCCEEDED (pEnum->EnumAudioEndpoints (eCapture, DEVICE_STATE_ACTIVE, &pCol)) && pCol != nullptr)
            {
                UINT count = 0;
                pCol->GetCount (&count);
                for (UINT i = 0; i < count; ++i)
                {
                    IMMDevice* item = nullptr;
                    if (SUCCEEDED (pCol->Item (i, &item)) && item != nullptr)
                    {
                        const auto name = getMmDeviceFriendlyName (item);
                        if (! isVirtualLoopbackName (name))
                        {
                            if (outRealMic != nullptr && outRealMic->isEmpty())
                                *outRealMic = name;
                            if (doesEndpointMatchHardware (name, activeHardwareName))
                            {
                                item->AddRef();
                                matchedCaptureDevs.push_back (item);
                            }
                        }
                        item->Release();
                    }
                }
                pCol->Release();
            }
        }

        // 5. 同一オーディオインターフェース（特にBRIDGE CAST / AG08 / ZG01 / GoXLR / RODECaster等のマルチバス機を含む）の
        //    全WDM再生バス・全WDM録音バスでサンプルレートが食い違っている場合、基準レートへ一括統一してクロック反転による音消えを根治する
        const double targetRate = (hwRenderRate >= 44100.0) ? hwRenderRate : ((detectedRate >= 44100.0) ? detectedRate : 48000.0);
        if (targetRate >= 44100.0)
        {
            for (auto* rDev : matchedRenderDevs)
            {
                const double rSr = getMmDeviceSampleRate (rDev);
                if (rSr > 0.0 && std::abs (rSr - targetRate) > 1.0)
                    if (trySetMmDeviceSampleRate (rDev, (DWORD) std::lround (targetRate)))
                        alignedHwFormat = true;
            }
            for (auto* cDev : matchedCaptureDevs)
            {
                const double cSr = getMmDeviceSampleRate (cDev);
                if (cSr > 0.0 && std::abs (cSr - targetRate) > 1.0)
                    if (trySetMmDeviceSampleRate (cDev, (DWORD) std::lround (targetRate)))
                        alignedHwFormat = true;
            }
            if (! matchedRenderDevs.empty())
                detectedRate = targetRate;
        }

        for (auto* rDev : matchedRenderDevs)  rDev->Release();
        for (auto* cDev : matchedCaptureDevs) cDev->Release();
        pEnum->Release();
    }
    if (SUCCEEDED (hrCom))
        CoUninitialize();

    if (outDiagReport != nullptr)
    {
        juce::String rep;
        if (hwRenderName.isNotEmpty())
            rep << juce::String::fromUTF8 ("機材WDM出力: ") << hwRenderName << " (" << (int) hwRenderRate << "Hz)";
        else if (outRealSpeaker != nullptr && outRealSpeaker->isNotEmpty())
            rep << juce::String::fromUTF8 ("既定スピーカー: ") << *outRealSpeaker << " (" << (int) detectedRate << "Hz)";

        if (restoredDefaultSpk)
            rep << juce::String::fromUTF8 (" [既定スピーカー救出済]");
        if (alignedHwFormat)
            rep << juce::String::fromUTF8 (" [全バスクロック統一済]");
        if (isExclusiveWrapperAsioName (activeHardwareName))
            rep << juce::String::fromUTF8 (" ⚠️排他ASIOラッパー検出(共有モード推奨)");
        *outDiagReport = rep;
    }

    return detectedRate;
   #else
    juce::ignoreUnused (activeHardwareName, outRealSpeaker, outRealMic, outDiagReport);
    return 0.0;
   #endif
}

double gz::StreamOut::rescueWindowsDefaultSpeakerAndGetSampleRate (juce::String* outRealSpeaker, juce::String* outRealMic)
{
    return inspectAndHealWindowsAudioForInterface ({}, outRealSpeaker, outRealMic, nullptr);
}

const char* VocalGzzioProcessor::getVocalCharPresetName (int preset, bool english) noexcept
{
    static const char* const kJa[5] = {
        "声質シフト: OFF (原音)",
        "01 クール・ロー (深み低音)",
        "02 ブライト・ハイ (透明高音)",
        "03 ウィスパー・エア (息感重視)",
        "04 ソリッド・ロック (倍音ドライブ)"
    };
    static const char* const kEn[5] = {
        "Voice Shift: OFF (Natural)",
        "01 Cool Low (Deep Formant)",
        "02 Bright High (Clear Formant)",
        "03 Whisper Air (Breathy)",
        "04 Solid Rock (Harmonic Drive)"
    };
    const int idx = juce::jlimit (0, 4, preset);
    return english ? kEn[idx] : kJa[idx];
}

bool VocalGzzioProcessor::loadSnsAvatarImage (const juce::File& file, bool isOpenMouth)
{
    if (! file.existsAsFile())
        return false;
    auto img = juce::ImageFileFormat::loadFrom (file);
    if (! img.isValid())
        return false;
    {
        const juce::ScopedLock sl (bgmMetaLock);
        if (isOpenMouth)
        {
            snsAvatarOpenImg  = img;
            snsAvatarOpenPath = file.getFullPathName();
        }
        else
        {
            snsAvatarClosedImg  = img;
            snsAvatarClosedPath = file.getFullPathName();
        }
    }
    snsAvatarOn.store (true, std::memory_order_relaxed);
    if (! restoringState)
        markStateDirty();
    return true;
}

void VocalGzzioProcessor::clearSnsAvatarImages()
{
    {
        const juce::ScopedLock sl (bgmMetaLock);
        snsAvatarClosedImg  = {};
        snsAvatarOpenImg    = {};
        snsAvatarClosedPath.clear();
        snsAvatarOpenPath.clear();
    }
    if (! restoringState)
        markStateDirty();
}

juce::File VocalGzzioProcessor::getObsOverlayHtmlFile() const
{
    return getRecordingsDirectory().getChildFile ("VocalGzzio_OBS_Overlay.html");
}

bool VocalGzzioProcessor::updateObsNowPlayingOverlayFile() const
{
    const auto outFile = getObsOverlayHtmlFile();
    outFile.getParentDirectory().createDirectory();

    static const char* const kKeyNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int detKey   = juce::jlimit (0, 11, bgmDetectedKey.load (std::memory_order_relaxed));
    const bool detMin  = bgmDetectedMinor.load (std::memory_order_relaxed);
    const int detBpm   = juce::jlimit (60, 240, bgmDetectedBpm.load (std::memory_order_relaxed));
    const int semi     = juce::jlimit (-6, 6, bgmPitchSemi.load (std::memory_order_relaxed));
    const int effKey   = (detKey + semi + 120) % 12;
    const int curIdx   = currentSetlistIdx.load (std::memory_order_relaxed);
    const int vcp      = vocalCharPreset.load (std::memory_order_relaxed);

    juce::String songTitle;
    juce::String nextTitle;
    int totalSongs = 0;
    {
        const juce::ScopedLock sl (bgmMetaLock);
        totalSongs = (int) setlistItems.size();
        if (curIdx >= 0 && curIdx < totalSongs)
        {
            songTitle = setlistItems[(size_t) curIdx].title;
            if (curIdx + 1 < totalSongs)
                nextTitle = setlistItems[(size_t) (curIdx + 1)].title;
        }
        if (songTitle.isEmpty())
            songTitle = bgmTitle;
    }
    if (songTitle.trim().isEmpty())
        songTitle = appAudioCap.isCapturing() ? appAudioCap.getActiveLabel() : juce::String::fromUTF8 ("VocalGzzio 歌枠ライブ");

    auto escHtml = [] (const juce::String& s) -> juce::String
    {
        return s.replace ("&", "&amp;")
                .replace ("<", "&lt;")
                .replace (">", "&gt;")
                .replace ("\"", "&quot;");
    };

    const juce::String semiStr = (semi > 0 ? ("+" + juce::String (semi)) : (semi < 0 ? juce::String (semi) : "±0"));
    const juce::String keyBadge = juce::String (kKeyNames[effKey]) + (detMin ? "m" : " Maj")
                                + " (Key " + semiStr + ")";
    const juce::String bpmBadge = juce::String (detBpm) + " BPM";
    const juce::String setBadge = (curIdx >= 0 && totalSongs > 0)
                                ? ("TRACK " + juce::String (curIdx + 1) + " / " + juce::String (totalSongs))
                                : juce::String ("ON AIR");
    const juce::String charBadge = (vcp > 0) ? juce::String::fromUTF8 (getVocalCharPresetName (vcp, false)) : juce::String();

    juce::String html;
    html << "<!DOCTYPE html>\n<html lang=\"ja\">\n<head>\n<meta charset=\"utf-8\">\n"
         << "<meta http-equiv=\"refresh\" content=\"3\">\n"
         << "<title>VocalGzzio OBS Now Playing Overlay</title>\n"
         << "<style>\n"
         << "  * { box-sizing: border-box; margin: 0; padding: 0; }\n"
         << "  body { background: transparent; font-family: 'Inter', 'Segoe UI', 'Hiragino Sans', 'Yu Gothic UI', 'Meiryo', sans-serif; overflow: hidden; padding: 16px; -webkit-font-smoothing: antialiased; }\n"
         << "  .card {\n"
         << "    display: inline-flex; flex-direction: column; gap: 10px;\n"
         << "    min-width: 440px; max-width: 780px;\n"
         << "    padding: 16px 22px 16px 20px;\n"
         << "    border-radius: 10px;\n"
         << "    background: rgba(14, 17, 23, 0.92);\n"
         << "    border: 1px solid rgba(255, 255, 255, 0.12);\n"
         << "    border-left: 3px solid #38bdf8;\n"
         << "    box-shadow: 0 12px 32px rgba(0, 0, 0, 0.48);\n"
         << "    color: #f1f5f9;\n"
         << "    font-variant-numeric: tabular-nums;\n"
         << "  }\n"
         << "  .top-row { display: flex; align-items: center; gap: 8px; flex-wrap: wrap; }\n"
         << "  .status-dot { width: 7px; height: 7px; border-radius: 50%; background: #10b981; display: inline-block; margin-right: 4px; }\n"
         << "  .pill {\n"
         << "    font-size: 11.5px; font-weight: 600; letter-spacing: 0.04em; padding: 3px 9px; border-radius: 4px;\n"
         << "    background: rgba(255, 255, 255, 0.06); border: 1px solid rgba(255, 255, 255, 0.12); color: #cbd5e1;\n"
         << "  }\n"
         << "  .pill.key { background: rgba(56, 189, 248, 0.12); border-color: rgba(56, 189, 248, 0.35); color: #7dd3fc; }\n"
         << "  .pill.char { background: rgba(255, 255, 255, 0.08); border-color: rgba(255, 255, 255, 0.18); color: #e2e8f0; }\n"
         << "  .title {\n"
         << "    font-size: 24px; font-weight: 700; letter-spacing: -0.01em; color: #ffffff;\n"
         << "    white-space: nowrap; overflow: hidden; text-overflow: ellipsis;\n"
         << "  }\n"
         << "  .next {\n"
         << "    font-size: 12px; color: #94a3b8; font-weight: 500; letter-spacing: 0.02em;\n"
         << "    border-top: 1px solid rgba(255, 255, 255, 0.07); padding-top: 7px;\n"
         << "  }\n"
         << "  .next-label { color: #64748b; font-weight: 700; margin-right: 6px; font-size: 11px; }\n"
         << "</style>\n</head>\n<body>\n"
         << "  <div class=\"card\">\n"
         << "    <div class=\"top-row\">\n"
         << "      <span class=\"pill\"><span class=\"status-dot\"></span>" << escHtml (setBadge) << "</span>\n"
         << "      <span class=\"pill key\">" << escHtml (keyBadge) << "</span>\n"
         << "      <span class=\"pill\">" << escHtml (bpmBadge) << "</span>\n";
    if (charBadge.isNotEmpty())
        html << "      <span class=\"pill char\">" << escHtml (charBadge) << "</span>\n";
    html << "    </div>\n"
         << "    <div class=\"title\">" << escHtml (songTitle) << "</div>\n";
    if (nextTitle.isNotEmpty())
        html << "    <div class=\"next\"><span class=\"next-label\">NEXT</span>" << escHtml (nextTitle) << "</div>\n";
    html << "  </div>\n</body>\n</html>\n";

    return outFile.replaceWithText (html, false, false, "\n");
}

void VocalGzzioProcessor::resetVocalKarte() noexcept
{
    kartePitchAccPct.store  (91.5f, std::memory_order_relaxed);
    karteStabilityPct.store (89.0f, std::memory_order_relaxed);
    karteExprPct.store      (88.0f, std::memory_order_relaxed);
    karteToneGlossPct.store (92.0f, std::memory_order_relaxed);
    karteVoicedSec.store    (0.0f,  std::memory_order_relaxed);
    karteLastF0Hz = 0.0f;
    kartePeakDb   = -32.0f;
    karteFloorDb  = -22.0f;
}

float VocalGzzioProcessor::getVocalKarteTotalScore() const noexcept
{
    const float p = juce::jlimit (60.0f, 100.0f, getVocalKartePitchAccuracyPct());
    const float s = juce::jlimit (60.0f, 100.0f, getVocalKarteStabilityPct());
    const float e = juce::jlimit (60.0f, 100.0f, getVocalKarteExpressivenessPct());
    const float g = juce::jlimit (60.0f, 100.0f, getVocalKarteToneGlossPct());
    return juce::jlimit (65.0f, 100.0f, 0.34f * p + 0.24f * s + 0.22f * e + 0.20f * g);
}

juce::String VocalGzzioProcessor::getVocalKarteRank() const
{
    const float sc = getVocalKarteTotalScore();
    if (sc >= 95.0f) return "SSS";
    if (sc >= 91.5f) return "SS";
    if (sc >= 87.5f) return "S";
    if (sc >= 82.0f) return "A";
    return "B";
}

juce::String VocalGzzioProcessor::getVocalKarteSummaryText (bool english) const
{
    const float total = getVocalKarteTotalScore();
    const float pitch = getVocalKartePitchAccuracyPct();
    const float stab  = getVocalKarteStabilityPct();
    const float expr  = getVocalKarteExpressivenessPct();
    const float gloss = getVocalKarteToneGlossPct();

    if (english)
    {
        return "Vocal Analysis Score: " + juce::String (total, 1) + " pts  [Rank " + getVocalKarteRank() + "]\n"
             + "  - Pitch Accuracy : " + juce::String (pitch, 1) + "%\n"
             + "  - Note Stability : " + juce::String (stab, 1)  + "%\n"
             + "  - Dynamic Range  : " + juce::String (expr, 1)  + "%\n"
             + "  - Tone Presence  : " + juce::String (gloss, 1) + "%";
    }

    juce::String advice;
    if (pitch <= stab && pitch <= expr)
        advice = juce::String::fromUTF8 ("推奨セッティング: 「裏ガイド分離」または「コード追従ハモリ」を有効にすると、基準ピッチのモニタリング精度が向上します。");
    else if (stab <= expr)
        advice = juce::String::fromUTF8 ("推奨セッティング: 「語尾ビブラート」および「マイク距離補正」を有効にすると、ロングトーン後半の安定感が増します。");
    else
        advice = juce::String::fromUTF8 ("推奨セッティング: 「シンフォニックW」および「サビ自動演出」を組み合わせると、サビの定位感とダイナミクスがさらに引き立ちます。");

    return juce::String::fromUTF8 ("総合スコア: ") + juce::String (total, 1) + juce::String::fromUTF8 (" 点   [Rank ") + getVocalKarteRank() + "]\n"
         + juce::String::fromUTF8 ("  ・ピッチ正確度: ") + juce::String (pitch, 1) + "%    "
         + juce::String::fromUTF8 ("・ロングトーン安定度: ") + juce::String (stab, 1) + "%\n"
         + juce::String::fromUTF8 ("  ・抑揚表現力  : ") + juce::String (expr, 1) + "%    "
         + juce::String::fromUTF8 ("・倍音・声芯明瞭度  : ") + juce::String (gloss, 1) + "%\n\n"
         + advice;
}

juce::File VocalGzzioProcessor::getVocalKarteHtmlFile() const
{
    return getRecordingsDirectory().getChildFile ("VocalGzzio_Vocal_Karte.html");
}

bool VocalGzzioProcessor::exportVocalKarteHtmlFile (bool english) const
{
    const auto outFile = getVocalKarteHtmlFile();
    outFile.getParentDirectory().createDirectory();

    const float total = getVocalKarteTotalScore();
    const float pitch = getVocalKartePitchAccuracyPct();
    const float stab  = getVocalKarteStabilityPct();
    const float expr  = getVocalKarteExpressivenessPct();
    const float gloss = getVocalKarteToneGlossPct();
    const auto  rank  = getVocalKarteRank();
    const auto  prof  = getAutoVoiceProfileSummary (english);

    juce::String songTitle;
    {
        const juce::ScopedLock sl (bgmMetaLock);
        const int curIdx = currentSetlistIdx.load (std::memory_order_relaxed);
        if (curIdx >= 0 && curIdx < (int) setlistItems.size())
            songTitle = setlistItems[(size_t) curIdx].title;
        if (songTitle.isEmpty())
            songTitle = bgmTitle;
    }
    if (songTitle.trim().isEmpty())
        songTitle = appAudioCap.isCapturing() ? appAudioCap.getActiveLabel() : juce::String::fromUTF8 ("Vocal Session");

    auto escHtml = [] (const juce::String& s) -> juce::String
    {
        return s.replace ("&", "&amp;")
                .replace ("<", "&lt;")
                .replace (">", "&gt;")
                .replace ("\"", "&quot;");
    };

    juce::String html;
    html << "<!DOCTYPE html>\n<html lang=\"ja\">\n<head>\n<meta charset=\"utf-8\">\n"
         << "<title>VocalGzzio Vocal Session Report</title>\n"
         << "<style>\n"
         << "  * { box-sizing: border-box; margin: 0; padding: 0; }\n"
         << "  body { background: #0b0d12; color: #f1f5f9; font-family: 'Inter', 'Segoe UI', 'Hiragino Sans', 'Yu Gothic UI', 'Meiryo', sans-serif; display: flex; justify-content: center; align-items: center; min-height: 100vh; padding: 32px; -webkit-font-smoothing: antialiased; font-variant-numeric: tabular-nums; }\n"
         << "  .karte {\n"
         << "    width: 100%; max-width: 660px; border-radius: 12px; padding: 32px;\n"
         << "    background: #12161f;\n"
         << "    border: 1px solid rgba(255, 255, 255, 0.10);\n"
         << "    box-shadow: 0 24px 48px rgba(0, 0, 0, 0.55);\n"
         << "  }\n"
         << "  .header { display: flex; justify-content: space-between; align-items: flex-start; border-bottom: 1px solid rgba(255, 255, 255, 0.08); padding-bottom: 18px; margin-bottom: 24px; }\n"
         << "  .brand { font-size: 11px; font-weight: 700; color: #64748b; letter-spacing: 0.12em; text-transform: uppercase; }\n"
         << "  .song { font-size: 20px; font-weight: 700; color: #f8fafc; margin-top: 6px; letter-spacing: -0.01em; }\n"
         << "  .rank-badge { display: flex; flex-direction: column; align-items: flex-end; }\n"
         << "  .rank-label { font-size: 10px; font-weight: 700; color: #64748b; letter-spacing: 0.1em; }\n"
         << "  .rank-val { font-size: 24px; font-weight: 800; color: #38bdf8; letter-spacing: 0.02em; margin-top: 2px; }\n"
         << "  .hero { display: flex; align-items: baseline; justify-content: space-between; background: #171c28; border: 1px solid rgba(255, 255, 255, 0.07); border-radius: 8px; padding: 20px 24px; margin-bottom: 20px; }\n"
         << "  .score-num { font-size: 46px; font-weight: 800; color: #ffffff; line-height: 1; letter-spacing: -0.02em; }\n"
         << "  .score-unit { font-size: 14px; font-weight: 600; color: #64748b; margin-left: 6px; }\n"
         << "  .grid { display: grid; grid-template-columns: 1fr 1fr; gap: 12px; margin-bottom: 20px; }\n"
         << "  .metric { background: #171c28; border: 1px solid rgba(255, 255, 255, 0.06); border-radius: 8px; padding: 14px 16px; }\n"
         << "  .m-top { display: flex; justify-content: space-between; font-size: 13px; font-weight: 600; color: #cbd5e1; margin-bottom: 10px; }\n"
         << "  .m-val { color: #f8fafc; font-weight: 700; }\n"
         << "  .bar-bg { height: 6px; background: rgba(255, 255, 255, 0.06); border-radius: 3px; overflow: hidden; }\n"
         << "  .bar-fg { height: 100%; background: #38bdf8; border-radius: 3px; }\n"
         << "  .footer { font-size: 12.5px; color: #94a3b8; line-height: 1.7; background: #171c28; padding: 14px 18px; border-radius: 8px; border-left: 3px solid #38bdf8; }\n"
         << "</style>\n</head>\n<body>\n"
         << "  <div class=\"karte\">\n"
         << "    <div class=\"header\">\n"
         << "      <div>\n"
         << "        <div class=\"brand\">VocalGzzio 5.5 — Studio Vocal Report</div>\n"
         << "        <div class=\"song\">" << escHtml (songTitle) << "</div>\n"
         << "      </div>\n"
         << "      <div class=\"rank-badge\"><span class=\"rank-label\">GRADE</span><span class=\"rank-val\">" << escHtml (rank) << "</span></div>\n"
         << "    </div>\n"
         << "    <div class=\"hero\">\n"
         << "      <div>\n"
         << "        <div style=\"font-size:11px;color:#64748b;font-weight:700;letter-spacing:0.08em;\">TOTAL SINGING SCORE / 総合スコア</div>\n"
         << "        <div style=\"font-size:12.5px;color:#94a3b8;margin-top:6px;\">" << escHtml (prof) << "</div>\n"
         << "      </div>\n"
         << "      <div><span class=\"score-num\">" << juce::String (total, 1) << "</span><span class=\"score-unit\">/ 100</span></div>\n"
         << "    </div>\n"
         << "    <div class=\"grid\">\n"
         << "      <div class=\"metric\"><div class=\"m-top\"><span>01 ピッチ正確度</span><span class=\"m-val\">" << juce::String (pitch, 1) << "%</span></div><div class=\"bar-bg\"><div class=\"bar-fg\" style=\"width:" << juce::String ((int) pitch) << "%\"></div></div></div>\n"
         << "      <div class=\"metric\"><div class=\"m-top\"><span>02 ロングトーン安定度</span><span class=\"m-val\">" << juce::String (stab, 1) << "%</span></div><div class=\"bar-bg\"><div class=\"bar-fg\" style=\"width:" << juce::String ((int) stab) << "%\"></div></div></div>\n"
         << "      <div class=\"metric\"><div class=\"m-top\"><span>03 抑揚・ダイナミクス</span><span class=\"m-val\">" << juce::String (expr, 1) << "%</span></div><div class=\"bar-bg\"><div class=\"bar-fg\" style=\"width:" << juce::String ((int) expr) << "%\"></div></div></div>\n"
         << "      <div class=\"metric\"><div class=\"m-top\"><span>04 倍音・声芯明瞭度</span><span class=\"m-val\">" << juce::String (gloss, 1) << "%</span></div><div class=\"bar-bg\"><div class=\"bar-fg\" style=\"width:" << juce::String ((int) gloss) << "%\"></div></div></div>\n"
         << "    </div>\n"
         << "    <div class=\"footer\">" << escHtml (getVocalKarteSummaryText (english)).replace ("\n", "<br>") << "</div>\n"
         << "  </div>\n</body>\n</html>\n";

    return outFile.replaceWithText (html, false, false, "\n");
}




