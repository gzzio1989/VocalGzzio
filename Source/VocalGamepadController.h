#pragma once
#include <juce_core/juce_core.h>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <algorithm>

#if JUCE_WINDOWS
namespace gz_win_pad
{
    // windows.h / mmsystem.h の near/far/min/max マクロ汚染を100%回避するABI完全一致Win32定義
    #pragma pack(push, 1)
    struct XInputGamepadRaw
    {
        std::uint16_t wButtons;
        std::uint8_t  bLeftTrigger;
        std::uint8_t  bRightTrigger;
        std::int16_t  sThumbLX;
        std::int16_t  sThumbLY;
        std::int16_t  sThumbRX;
        std::int16_t  sThumbRY;
    };
    struct XInputStateRaw
    {
        std::uint32_t    dwPacketNumber;
        XInputGamepadRaw Gamepad;
    };
    struct JoyInfoExRaw
    {
        std::uint32_t dwSize;
        std::uint32_t dwFlags;
        std::uint32_t dwXpos;
        std::uint32_t dwYpos;
        std::uint32_t dwZpos;
        std::uint32_t dwRpos;
        std::uint32_t dwUpos;
        std::uint32_t dwVpos;
        std::uint32_t dwButtons;
        std::uint32_t dwButtonNumber;
        std::uint32_t dwPOV;
        std::uint32_t dwReserved1;
        std::uint32_t dwReserved2;
    };
    struct JoyCapsWRaw
    {
        std::uint16_t wMid;
        std::uint16_t wPid;
        wchar_t       szPname[32];
        std::uint32_t wXmin, wXmax, wYmin, wYmax, wZmin, wZmax;
        std::uint32_t wNumButtons, wPeriodMin, wPeriodMax;
        std::uint32_t wRmin, wRmax, wUmin, wUmax, wVmin, wVmax;
        std::uint32_t wCaps, wMaxAxes, wNumAxes, wMaxButtons;
        wchar_t       szRegKey[32];
        wchar_t       szOEMVxD[260];
    };
    #pragma pack(pop)

    static_assert (sizeof (JoyInfoExRaw) == 52,  "WinMM JOYINFOEX ABI");
    static_assert (sizeof (JoyCapsWRaw)  == 728, "WinMM JOYCAPSW ABI");

    using PFN_XInputGetState = std::uint32_t (__stdcall*) (std::uint32_t, XInputStateRaw*);
    extern "C" __declspec(dllimport) void* __stdcall LoadLibraryW (const wchar_t* lpLibFileName);
    extern "C" __declspec(dllimport) void* __stdcall GetProcAddress (void* hModule, const char* lpProcName);
    extern "C" __declspec(dllimport) int   __stdcall FreeLibrary (void* hLibModule);
    extern "C" __declspec(dllimport) unsigned int __stdcall joyGetNumDevs();
    extern "C" __declspec(dllimport) unsigned int __stdcall joyGetPosEx (unsigned int uJoyID, JoyInfoExRaw* pji);
    extern "C" __declspec(dllimport) unsigned int __stdcall joyGetDevCapsW (std::uintptr_t uJoyID, JoyCapsWRaw* pjc, unsigned int cbjc);
}
#endif

namespace gz
{
// PlayStation (DualSense/DS4) / Nintendo Switch Pro / Xbox / 汎用ワイヤレスコントローラー統合入力状態
struct GamepadState
{
    bool         connected { false };
    int          brand     { 0 }; // 0=汎用, 1=PlayStation(△○×□), 2=Switch(XYAB), 3=Xbox(YXBA)
    juce::String deviceName;

    float lx { 0.0f }, ly { 0.0f }; // 左スティック (-1..+1, 右+, 下+) -> Argon声の質感パッド
    float rx { 0.0f }, ry { 0.0f }; // 右スティック (-1..+1) -> 音色・プリセット選択
    float l2 { 0.0f }, r2 { 0.0f }; // L2 / R2 アナログトリガー (0..1, 遊びデッドゾーン処理済)

    bool l1     { false }, r1     { false }; // L1 / R1 バンパー -> 操作対象スライド切替
    bool dUp    { false }, dDown  { false }; // 十字キー↑(アンビエント) / ↓(プリセット順送り)
    bool dLeft  { false }, dRight { false }; // 十字キー←(ピンポンディレイ) / →(リライト風刻みディレイ)

    bool btnWest  { false }; // 左ボタン (PS: □ / Xbox: X / Switch: Y) -> ミュート
    bool btnNorth { false }; // 上ボタン (PS: △ / Xbox: Y / Switch: X) -> 美しいハモリ
    bool btnEast  { false }; // 右ボタン (PS: ○ / Xbox: B / Switch: A) -> サビ演出リフト
    bool btnSouth { false }; // 下ボタン (PS: × / Xbox: A / Switch: B) -> 原音比較 / 返しミュート

    bool l3     { false }, r3    { false }; // L3押し込み(質感パッド位置確定ロック) / R3押し込み
    bool select { false }, start { false }; // SELECT長押し(ノイズ学習) / START長押し(うた自動)
};

#if JUCE_MAC
bool pollMacGameController (GamepadState& outState) noexcept;
#endif

class VocalGamepadPoller
{
public:
    VocalGamepadPoller() = default;
    ~VocalGamepadPoller()
    {
       #if JUCE_WINDOWS
        if (xinputDll != nullptr)
            gz_win_pad::FreeLibrary (xinputDll);
       #endif
    }

    static float applyDeadzone (float v, float dz) noexcept
    {
        const float a = std::abs (v);
        if (a <= dz) return 0.0f;
        const float norm = (a - dz) / std::max (0.01f, 1.0f - dz);
        return std::copysign (std::min (1.0f, norm), v);
    }

    // v6.5.0: Windows標準HIDドライバ(WinMM)でSony DualSense等の未押下U/V軸が中間値(32767 -> 0.5000)を返す環境でも
    // ボーカルワウ等が常時ONに誤作動しないよう、L2/R2デジタルスイッチビットと休止基準点自動較正で0..1を算出する。
    static float evalPlayStationTrigger01 (float rawAxis01, bool digitalTriggerPressed, float& ioRestBaseline) noexcept
    {
        const float clampedRaw = std::clamp (rawAxis01, 0.0f, 1.0f);
        if (! digitalTriggerPressed)
        {
            if (clampedRaw <= 0.15f || (clampedRaw >= 0.42f && clampedRaw <= 0.58f))
                ioRestBaseline = clampedRaw;
            return 0.0f;
        }
        if (std::abs (clampedRaw - ioRestBaseline) <= 0.04f)
            return 1.0f;
        const float span  = std::max (0.15f, 1.0f - ioRestBaseline);
        const float moved = std::clamp ((clampedRaw - ioRestBaseline) / span, 0.0f, 1.0f);
        return applyDeadzone (moved, 0.10f);
    }

    // v6.5.0: WinMM JOYCAPS_HASZ/R/U 未搭載の2軸ペダル・仮想HID等で dwZpos=0 が -1.0 スティック入力に化けるのを防止
    static float evalOptionalCenteredAxis (std::uint32_t raw, std::uint32_t lo, std::uint32_t hi,
                                           bool hasAxisCap, float deadzone) noexcept
    {
        if (! hasAxisCap || hi <= lo)
            return 0.0f;
        const float u = ((float) raw - (float) lo) / (float) (hi - lo);
        return applyDeadzone (std::clamp (u * 2.0f - 1.0f, -1.0f, 1.0f), deadzone);
    }

    void forceImmediateRescan() noexcept
    {
        hasScannedOnce = false;
    }

    bool poll (GamepadState& out) noexcept
    {
        out = GamepadState{};

       #if JUCE_MAC
        return pollMacGameController (out);
       #elif JUCE_WINDOWS
        ensureXInputLoaded();

        auto readXInputSlot = [this] (std::uint32_t idx, GamepadState& dst) noexcept -> bool
        {
            if (fnXInputGetState == nullptr || idx >= 4u)
                return false;
            gz_win_pad::XInputStateRaw xs {};
            if (fnXInputGetState (idx, &xs) != 0u)
                return false;

            dst.connected  = true;
            dst.brand      = 3;
            dst.deviceName = "Xbox / XInput Controller";
            const std::uint16_t b = xs.Gamepad.wButtons;
            dst.dUp        = (b & 0x0001u) != 0;
            dst.dDown      = (b & 0x0002u) != 0;
            dst.dLeft      = (b & 0x0004u) != 0;
            dst.dRight     = (b & 0x0008u) != 0;
            dst.start      = (b & 0x0010u) != 0;
            dst.select     = (b & 0x0020u) != 0;
            dst.l3         = (b & 0x0040u) != 0;
            dst.r3         = (b & 0x0080u) != 0;
            dst.l1         = (b & 0x0100u) != 0;
            dst.r1         = (b & 0x0200u) != 0;
            dst.btnSouth   = (b & 0x1000u) != 0; // A
            dst.btnEast    = (b & 0x2000u) != 0; // B
            dst.btnWest    = (b & 0x4000u) != 0; // X
            dst.btnNorth   = (b & 0x8000u) != 0; // Y

            dst.l2 = applyDeadzone ((float) xs.Gamepad.bLeftTrigger  / 255.0f, 0.12f);
            dst.r2 = applyDeadzone ((float) xs.Gamepad.bRightTrigger / 255.0f, 0.12f);
            dst.lx = applyDeadzone ((float) xs.Gamepad.sThumbLX / 32767.0f, 0.16f);
            dst.ly = applyDeadzone (-(float) xs.Gamepad.sThumbLY / 32767.0f, 0.16f);
            dst.rx = applyDeadzone ((float) xs.Gamepad.sThumbRX / 32767.0f, 0.22f);
            dst.ry = applyDeadzone (-(float) xs.Gamepad.sThumbRY / 32767.0f, 0.22f);
            return true;
        };

        auto readWinMmSlot = [this] (unsigned int id, GamepadState& dst, bool queryCaps) noexcept -> bool
        {
            gz_win_pad::JoyInfoExRaw ji {};
            ji.dwSize  = sizeof (gz_win_pad::JoyInfoExRaw);
            ji.dwFlags = 0x000000FFu; // JOY_RETURNALL
            if (gz_win_pad::joyGetPosEx (id, &ji) != 0u)
                return false;

            if (queryCaps)
            {
                cachedCaps = {};
                cachedBrand = 0;
                cachedDevName = "Wireless Controller";
                if (gz_win_pad::joyGetDevCapsW ((std::uintptr_t) id, &cachedCaps, sizeof (cachedCaps)) == 0u)
                {
                    cachedDevName = juce::String (cachedCaps.szPname);
                    if (cachedCaps.wMid == 0x054Cu || cachedDevName.containsIgnoreCase ("Wireless Controller") || cachedDevName.containsIgnoreCase ("DualSense") || cachedDevName.containsIgnoreCase ("DUALSHOCK"))
                    {
                        cachedBrand = 1; // Sony PlayStation
                        if (! cachedDevName.containsIgnoreCase ("Dual"))
                            cachedDevName = "PlayStation Controller";
                    }
                    else if (cachedCaps.wMid == 0x057Eu || cachedDevName.containsIgnoreCase ("Pro Controller") || cachedDevName.containsIgnoreCase ("Joy-Con"))
                    {
                        cachedBrand = 2; // Nintendo Switch
                        cachedDevName = "Switch Controller";
                    }
                    else if (cachedCaps.wMid == 0x045Eu)
                    {
                        cachedBrand = 3; // Xbox
                    }
                }
            }

            const auto& caps = cachedCaps;
            const int brand = cachedBrand;
            dst.connected  = true;
            dst.brand      = brand;
            dst.deviceName = cachedDevName;

            auto normAxis = [] (std::uint32_t raw, std::uint32_t lo, std::uint32_t hi) noexcept -> float
            {
                if (hi <= lo) return 0.0f;
                const float u = ((float) raw - (float) lo) / (float) (hi - lo);
                return std::clamp (u * 2.0f - 1.0f, -1.0f, 1.0f);
            };
            const std::uint32_t xLo = (caps.wXmax > caps.wXmin) ? caps.wXmin : 0u;
            const std::uint32_t xHi = (caps.wXmax > caps.wXmin) ? caps.wXmax : 65535u;
            const std::uint32_t yLo = (caps.wYmax > caps.wYmin) ? caps.wYmin : 0u;
            const std::uint32_t yHi = (caps.wYmax > caps.wYmin) ? caps.wYmax : 65535u;
            const std::uint32_t zLo = (caps.wZmax > caps.wZmin) ? caps.wZmin : 0u;
            const std::uint32_t zHi = (caps.wZmax > caps.wZmin) ? caps.wZmax : 65535u;
            const std::uint32_t rLo = (caps.wRmax > caps.wRmin) ? caps.wRmin : 0u;
            const std::uint32_t rHi = (caps.wRmax > caps.wRmin) ? caps.wRmax : 65535u;
            const std::uint32_t uLo = (caps.wUmax > caps.wUmin) ? caps.wUmin : 0u;
            const std::uint32_t uHi = (caps.wUmax > caps.wUmin) ? caps.wUmax : 65535u;
            const std::uint32_t vLo = (caps.wVmax > caps.wVmin) ? caps.wVmin : 0u;
            const std::uint32_t vHi = (caps.wVmax > caps.wVmin) ? caps.wVmax : 65535u;

            dst.lx = applyDeadzone (normAxis (ji.dwXpos, xLo, xHi), 0.16f);
            dst.ly = applyDeadzone (normAxis (ji.dwYpos, yLo, yHi), 0.16f);

            const bool hasZ = (caps.wCaps & 0x0001u) != 0; // JOYCAPS_HASZ
            const bool hasR = (caps.wCaps & 0x0002u) != 0; // JOYCAPS_HASR
            const bool hasU = (caps.wCaps & 0x0004u) != 0; // JOYCAPS_HASU
            const bool hasV = (caps.wCaps & 0x0008u) != 0; // JOYCAPS_HASV

            const std::uint32_t b = ji.dwButtons;
            if (brand == 1) // PlayStation DualSense / DualShock 4
            {
                dst.btnWest  = (b & (1u << 0)) != 0; // □
                dst.btnSouth = (b & (1u << 1)) != 0; // ×
                dst.btnEast  = (b & (1u << 2)) != 0; // ○
                dst.btnNorth = (b & (1u << 3)) != 0; // △
                dst.l1       = (b & (1u << 4)) != 0;
                dst.r1       = (b & (1u << 5)) != 0;
                dst.select   = (b & (1u << 8)) != 0;
                dst.start    = (b & (1u << 9)) != 0;
                dst.l3       = (b & (1u << 10)) != 0;
                dst.r3       = (b & (1u << 11)) != 0;

                dst.rx = evalOptionalCenteredAxis (ji.dwZpos, zLo, zHi, hasZ, 0.22f);
                dst.ry = evalOptionalCenteredAxis (ji.dwRpos, rLo, rHi, hasR, 0.22f);
                const float rawL2 = hasU ? ((float) (ji.dwUpos - uLo) / (float) std::max (1u, uHi - uLo)) : 0.0f;
                const float rawR2 = hasV ? ((float) (ji.dwVpos - vLo) / (float) std::max (1u, vHi - vLo)) : 0.0f;
                dst.l2 = evalPlayStationTrigger01 (rawL2, (b & (1u << 6)) != 0, psRestL2);
                dst.r2 = evalPlayStationTrigger01 (rawR2, (b & (1u << 7)) != 0, psRestR2);
            }
            else if (brand == 2) // Nintendo Switch Pro Controller
            {
                dst.btnSouth = (b & (1u << 0)) != 0; // B
                dst.btnEast  = (b & (1u << 1)) != 0; // A
                dst.btnWest  = (b & (1u << 2)) != 0; // Y
                dst.btnNorth = (b & (1u << 3)) != 0; // X
                dst.l1       = (b & (1u << 4)) != 0;
                dst.r1       = (b & (1u << 5)) != 0;
                dst.l2       = (b & (1u << 6)) ? 1.0f : 0.0f;
                dst.r2       = (b & (1u << 7)) ? 1.0f : 0.0f;
                dst.select   = (b & (1u << 8)) != 0;
                dst.start    = (b & (1u << 9)) != 0;
                dst.l3       = (b & (1u << 10)) != 0;
                dst.r3       = (b & (1u << 11)) != 0;
                dst.rx       = evalOptionalCenteredAxis (ji.dwUpos, uLo, uHi, hasU, 0.22f);
                dst.ry       = evalOptionalCenteredAxis (ji.dwRpos, rLo, rHi, hasR, 0.22f);
            }
            else
            {
                dst.btnWest  = (b & (1u << 0)) != 0;
                dst.btnSouth = (b & (1u << 1)) != 0;
                dst.btnEast  = (b & (1u << 2)) != 0;
                dst.btnNorth = (b & (1u << 3)) != 0;
                dst.l1       = (b & (1u << 4)) != 0;
                dst.r1       = (b & (1u << 5)) != 0;
                dst.l2       = (b & (1u << 6)) ? 1.0f : 0.0f;
                dst.r2       = (b & (1u << 7)) ? 1.0f : 0.0f;
                dst.select   = (b & (1u << 8)) != 0;
                dst.start    = (b & (1u << 9)) != 0;
                dst.l3       = (b & (1u << 10)) != 0;
                dst.r3       = (b & (1u << 11)) != 0;
                dst.rx       = evalOptionalCenteredAxis (ji.dwZpos, zLo, zHi, hasZ, 0.22f);
                dst.ry       = evalOptionalCenteredAxis (ji.dwRpos, rLo, rHi, hasR, 0.22f);
            }

            if (ji.dwPOV != 65535u && ji.dwPOV <= 36000u)
            {
                const std::uint32_t deg = ji.dwPOV / 100u;
                dst.dUp    = (deg >= 315u || deg <= 45u);
                dst.dRight = (deg >= 45u  && deg <= 135u);
                dst.dDown  = (deg >= 135u && deg <= 225u);
                dst.dLeft  = (deg >= 225u && deg <= 315u);
            }
            return true;
        };

        // v8.2.1 Cubase UIスレッド保護：接続済みのコントローラーがある場合はその1スロットのみを高速直結読み出しし、
        // 未接続時は全12スロット（XInput 0..3 + WinMM 0..7）の再スキャンを2.0秒間隔へ制限して PnP HID ロック・USB MIDI 競合を根絶する。
        const juce::uint32 nowMs = juce::Time::getMillisecondCounter();
        if (activeBackend == 1)
        {
            if (readXInputSlot (activeSlot, out))
                return true;
            activeBackend = 0;
            lastDiscoveryMs = nowMs;
            hasScannedOnce  = true;
            return false;
        }
        if (activeBackend == 2)
        {
            if (readWinMmSlot (activeSlot, out, false))
                return true;
            activeBackend = 0;
            lastDiscoveryMs = nowMs;
            hasScannedOnce  = true;
            return false;
        }

        if (hasScannedOnce && (std::uint32_t) (nowMs - lastDiscoveryMs) < 2000u)
            return false;
        hasScannedOnce  = true;
        lastDiscoveryMs = nowMs;

        // 1. XInput (Xbox Series / One / XInput互換ワイヤレスパッド)
        for (std::uint32_t idx = 0; idx < 4u; ++idx)
        {
            if (readXInputSlot (idx, out))
            {
                activeBackend = 1;
                activeSlot    = idx;
                return true;
            }
        }

        // 2. WinMM / HID (PlayStation DualSense / DualShock 4 / Nintendo Switch Pro / 汎用パッド)
        const unsigned int numDevs = gz_win_pad::joyGetNumDevs();
        for (unsigned int id = 0; id < std::min (numDevs, 8u); ++id)
        {
            if (readWinMmSlot (id, out, true))
            {
                activeBackend = 2;
                activeSlot    = id;
                return true;
            }
        }
        return false;
       #else
        return false;
       #endif
    }

private:
    float psRestL2 { 0.50f };
    float psRestR2 { 0.50f };
    bool  hasScannedOnce { false };
   #if JUCE_WINDOWS
    int                           activeBackend    { 0 }; // 0=未接続, 1=XInput, 2=WinMM
    std::uint32_t                 activeSlot       { 0 };
    juce::uint32                  lastDiscoveryMs  { 0 };
    gz_win_pad::JoyCapsWRaw       cachedCaps       {};
    int                           cachedBrand      { 0 };
    juce::String                  cachedDevName;
    void*                         xinputDll        { nullptr };
    gz_win_pad::PFN_XInputGetState fnXInputGetState { nullptr };
    bool                          xinputChecked    { false };

    void ensureXInputLoaded() noexcept
    {
        if (xinputChecked) return;
        xinputChecked = true;
        const wchar_t* dlls[] = { L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll" };
        for (auto* name : dlls)
        {
            if (void* h = gz_win_pad::LoadLibraryW (name))
            {
                auto fn = reinterpret_cast<gz_win_pad::PFN_XInputGetState> (gz_win_pad::GetProcAddress (h, "XInputGetState"));
                if (fn != nullptr)
                {
                    xinputDll        = h;
                    fnXInputGetState = fn;
                    return;
                }
                gz_win_pad::FreeLibrary (h);
            }
        }
    }
   #endif
};
} // namespace gz
