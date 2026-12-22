#pragma once
#include <juce_core/juce_core.h>
#include <unordered_map>
#include <string>

namespace gz { namespace i18n
{

//==============================================================================
// VocalGzzio v8.2.0 世界15言語ネイティブ翻訳エンジン（Global 15-Language DTM & Vocal Engine）
// 世界の音楽制作・DTM・歌ってみた（カバー歌唱）・歌枠配信が盛んな主要15言語・地域をフルカバーし、
// 音声スレッドには一切触れず（ゼロ遅延・ゼロ音声干渉）、全画面UIと機器診断メッセージをネイティブ表示する。
//==============================================================================
enum LangId : int
{
    Ja     = 0,  // 日本語
    En     = 1,  // English (北米・英国・豪州・北欧・インド等)
    ZhHans = 2,  // 简体中文 (中国本土・Bilibili/網易DTM圏)
    ZhHant = 3,  // 繁體中文 (台湾・香港)
    Ko     = 4,  // 한국어 (韓国・K-POPカバー/Chzzk/SOOP歌枠圏)
    Es     = 5,  // Español (スペイン・メキシコ・アルゼンチン・中南米)
    Pt     = 6,  // Português (ブラジル・ポルトガル)
    Fr     = 7,  // Français (フランス・カナダ・ベルギー)
    De     = 8,  // Deutsch (ドイツ・オーストリア・スイス DAW中核圏)
    Id     = 9,  // Bahasa Indonesia (インドネシア・東南アジアVTuber圏)
    It     = 10, // Italiano (イタリア・欧州DTM圏)
    Pl     = 11, // Polski (ポーランド・中東欧DTM/ロック制作圏)
    Tr     = 12, // Türkçe (トルコ・ボーカル録音/配信圏)
    Vi     = 13, // Tiếng Việt (ベトナム・カバー歌唱/配信圏)
    Th     = 14, // ไทย (タイ・バンド/歌枠/VTuber圏)
    Count  = 15
};

inline const char* nativeName (int id) noexcept
{
    static constexpr const char* kNames[Count] = {
        "日本語",
        "English",
        "简体中文",
        "繁體中文",
        "한국어",
        "Español",
        "Português",
        "Français",
        "Deutsch",
        "Bahasa Indonesia",
        "Italiano",
        "Polski",
        "Türkçe",
        "Tiếng Việt",
        "ไทย"
    };
    return kNames[juce::jlimit (0, (int) Count - 1, id)];
}

inline const char* shortBadge (int id) noexcept
{
    static constexpr const char* kBadges[Count] = {
        "🌐JP",
        "🌐EN",
        "🌐简体",
        "🌐繁體",
        "🌐한국",
        "🌐ES",
        "🌐PT",
        "🌐FR",
        "🌐DE",
        "🌐ID",
        "🌐IT",
        "🌐PL",
        "🌐TR",
        "🌐VI",
        "🌐TH"
    };
    return kBadges[juce::jlimit (0, (int) Count - 1, id)];
}

struct MultiEntry
{
    const char* enKey;
    const char* zhHans;
    const char* zhHant;
    const char* ko;
    const char* es;
    const char* pt;
    const char* fr;
    const char* de;
    const char* id;
};

struct ExtEntry5
{
    const char* enKey;
    const char* it;
    const char* pl;
    const char* tr;
    const char* vi;
    const char* th;
};

inline const std::unordered_map<std::string, const MultiEntry*>& tableByEn()
{
    static constexpr MultiEntry kEntries[] =
    {
        // --- 統一5画面ナビゲーション＆上部クイック機能 ---
        { "Main",            "主控台",   "主控台",   "메인",     "Principal", "Principal", "Principal", "Haupt",     "Utama" },
        { "🎛 Main",         "🎛 主控台", "🎛 主控台", "🎛 메인",   "🎛 Principal","🎛 Principal","🎛 Principal","🎛 Haupt",  "🎛 Utama" },
        { "★ Easy",          "★ 简易",   "★ 簡易",   "★ 간편",   "★ Fácil",   "★ Fácil",   "★ Facile",  "★ Einfach", "★ Mudah" },
        { "Easy",            "简易",     "簡易",     "간편",     "Fácil",     "Fácil",     "Facile",    "Einfach",   "Mudah" },
        { "◀ Main",          "◀ 主控台", "◀ 主控台", "◀ 메인",   "◀ Principal","◀ Principal","◀ Principal","◀ Haupt",  "◀ Utama" },
        { "🌸 Pastel",       "🌸 柔和粉", "🌸 柔和粉", "🌸 파스텔", "🌸 Pastel",  "🌸 Pastel",  "🌸 Pastel",  "🌸 Pastell", "🌸 Pastel" },
        { "🌸 Yurufuwa",     "🌸 柔和粉", "🌸 柔和粉", "🌸 파스텔", "🌸 Pastel",  "🌸 Pastel",  "🌸 Pastel",  "🌸 Pastell", "🌸 Pastel" },
        { "🎚 14-Knob",      "🎚 14旋钮", "🎚 14旋鈕", "🎚 14노브", "🎚 14 Knobs","🎚 14 Knobs","🎚 14 Pot.", "🎚 14 Regler","🎚 14 Knob" },
        { "🔧 Detail",       "🔧 精细调节","🔧 精細調節","🔧 상세조정","🔧 Detalle", "🔧 Detalhe", "🔧 Détails", "🔧 Detail",  "🔧 Detail" },
        { "Detail",          "精细调节", "精細調節", "상세조정", "Detalle",   "Detalhe",   "Détails",   "Detail",    "Detail" },
        { "🔇 Mute",         "🔇 静音",   "🔇 靜音",   "🔇 음소거", "🔇 Silencio","🔇 Mudo",    "🔇 Muet",    "🔇 Stumm",   "🔇 Bisukan" },
        { "🔇 Muted",        "🔇 已静音", "🔇 已靜音", "🔇 음소거중","🔇 Silenciado","🔇 Mudo",  "🔇 Coupé",   "🔇 Stumm!",  "🔇 Dibisukan" },
        { "🔇 MUTED",        "🔇 已静音", "🔇 已靜音", "🔇 음소거중","🔇 SILENCIO","🔇 MUDO",    "🔇 MUET",    "🔇 STUMM",   "🔇 BISU" },
        { "🔇MUTE",          "🔇静音",   "🔇靜音",   "🔇음소거", "🔇MUTE",    "🔇MUDO",    "🔇MUET",    "🔇STUMM",   "🔇BISU" },
        { "⚡ Lite",         "⚡ 超轻量", "⚡ 超輕量", "⚡ 초경량", "⚡ Ligero",  "⚡ Leve",    "⚡ Léger",   "⚡ Leicht",  "⚡ Ringan" },
        { "⚡LITE",          "⚡轻量",   "⚡輕量",   "⚡초경량", "⚡LIGERO",  "⚡LEVE",    "⚡LÉGER",   "⚡LEICHT",  "⚡RINGAN" },
        { "⚡ Lite ON",      "⚡ 轻量开", "⚡ 輕量開", "⚡ 경량 ON","⚡ Ligero ON","⚡ Leve ON", "⚡ Léger ON","⚡ Leicht AN","⚡ Ringan ON" },
        { "Self-Mute",       "监听静音", "監聽靜音", "모니터음소거","Monitor OFF","Retorno OFF","Retour OFF","Monitor AUS","Monitor OFF" },
        { "Monitor: ON",     "耳返: 开", "耳返: 開", "모니터: ON","Monitor: ON","Retorno: ON","Retour: ON","Monitor: AN","Monitor: ON" },
        { "Text & Look",     "字体与外观","字體與外觀","글자·테마", "Texto/Tema","Texto/Tema","Texte/Thème","Text & Stil","Teks & Tema" },
        { "Mini-Bar",        "迷你栏",   "迷你欄",   "미니바",   "Mini-Barra","Mini-Barra","Mini-Barre","Mini-Leiste","Mini-Bar" },
        { "Save",            "保存",     "儲存",     "저장",     "Guardar",   "Salvar",    "Sauver",    "Speichern", "Simpan" },
        { "Load",            "读取",     "讀取",     "불러오기", "Cargar",    "Abrir",     "Charger",   "Laden",     "Muat" },
        { "Reset",           "重置",     "重置",     "초기화",   "Reiniciar", "Resetar",   "Réinit.",   "Reset",     "Reset" },
        { "I/O",             "输入输出", "輸入輸出", "입출력",   "E/S",       "E/S",       "E/S",       "E/A",       "I/O" },
        { "BGM/REC",         "伴奏录音", "伴奏錄音", "반주·녹음","BGM/GRAB",  "BGM/GRAV",  "BGM/ENR",   "BGM/AUFN",  "BGM/REKAM" },
        { "Text",            "字号",     "字號",     "글자크기", "Texto",     "Texto",     "Texte",     "Schrift",   "Teks" },
        { "Zoom",            "缩放",     "縮放",     "화면크기", "Zoom",      "Zoom",      "Zoom",      "Zoom",      "Zoom" },

        // --- シーン・自動設定・アクセシビリティ ---
        { "Talk Stream",     "直播聊天", "直播聊天", "토크 방송","Charla",    "Live Chat", "Discussion","Talk-Stream","Siaran Ngobrol" },
        { "Acoustic",        "弹唱独唱", "彈唱獨唱", "어쿠스틱", "Acústico",  "Acústico",  "Acoustique","Akustik",   "Akustik" },
        { "Band",            "乐队摇滚", "樂團搖滾", "밴드",     "Banda",     "Banda",     "Groupe",    "Band",      "Band" },
        { "Learn noise",     "采集底噪", "採集底噪", "노이즈학습","Medir ruido","Medir ruído","Mesurer bruit","Rauschen lernen","Ukur Bising" },
        { "Auto learn",      "自动追踪", "自動追蹤", "자동학습", "Auto-ruido","Auto-ruído","Auto-bruit","Auto-Lernen","Auto-ajar" },
        { "Crush guard",     "防破音保护","防破音保護","음압보호", "Anti-ahogo","Anti-esmag.","Anti-écrase","Übersteuer-Schutz","Anti-Pecah" },
        { "Reverb ON",       "混响 开",  "混響 開",  "리버브 ON","Reverb ON", "Reverb ON", "Réverbe ON","Hall AN",   "Reverb ON" },
        { "Reverb OFF",      "混响 关",  "混響 關",  "리버브 OFF","Reverb OFF","Reverb OFF","Réverbe OFF","Hall AUS",  "Reverb OFF" },
        { "Voice type...",   "音色与发声…","音色與發聲…","목소리 타입…","Tipo de voz…","Tipo de voz…","Type de voix…","Stimmtyp…","Tipe suara…" },
        { "Mic & room...",   "麦克风与环境…","麥克風與環境…","마이크·환경…","Micro y sala…","Micro e sala…","Micro & pièce…","Mikro & Raum…","Mikrofon & ruang…" },
        { "1. Voice Type",   "① 音色与发声","① 音色與發聲","① 목소리 타입","1. Tipo de voz","1. Tipo de voz","1. Type de voix","1. Stimmtyp","1. Tipe Suara" },
        { "2. Mic & Room",   "② 麦克风环境","② 麥克風環境","② 마이크·환경","2. Micro y sala","2. Micro e sala","2. Micro & pièce","2. Mikro & Raum","2. Mikrofon" },
        { "3. Music Genre",  "③ 曲风与流派","③ 曲風與流派","③ 곡조·장르", "3. Género",    "3. Gênero",    "3. Style musical","3. Musikstil",  "3. Genre Musik" },
        { "★ 1-Click Vocal Scene Deck — Pick Your Style", "★ 一键场景音色台（点击即刻完成调音）", "★ 一鍵場景音色台（點擊即刻完成調音）", "★ 원클릭 보컬 씬 덱 (목적만 고르면 즉시 완성)", "★ Escenas Vocales en 1 Clic", "★ Cenas Vocais em 1 Clique", "★ Scènes Vocales en 1 Clic", "★ 1-Klick Gesangsszenen", "★ Pilihan Adegan Vokal 1-Klik" },
        { "🎤 Karaoke / Stream", "🎤 歌回·卡拉OK", "🎤 歌回·卡拉OK", "🎤 노래방·방송", "🎤 Karaoke / Live", "🎤 Karaokê / Live", "🎤 Karaoké / Live", "🎤 Karaoke / Stream", "🎤 Karaoke / Live" },
        { "🎸 Acoustic Solo",    "🎸 吉他弹唱",   "🎸 吉他彈唱",   "🎸 어쿠스틱 탄창", "🎸 Acústico Solo", "🎸 Voz e Violão", "🎸 Acoustique Solo","🎸 Akustik-Solo",    "🎸 Akustik Solo" },
        { "⚡ SYNCROOM 0ms",     "⚡ 零延迟合奏", "⚡ 零延遲合奏", "⚡ 합주 제로지연", "⚡ Sesión 0ms",    "⚡ Sessão 0ms",   "⚡ Session 0ms",    "⚡ Session 0ms",     "⚡ Sesi 0ms" },
        { "🎙️ Vocal Cover MIX",  "🎙️ 翻唱录音MIX","🎙️ 翻唱錄音MIX","🎙️ 커버 녹음 MIX", "🎙️ Cover Estudio", "🎙️ Cover Estúdio","🎙️ Cover Studio",   "🎙️ Studio-Cover",    "🎙️ Rekaman Cover" },
        { "❄️ Special Ballad BN","❄️ 抒情慢歌BN", "❄️ 抒情慢歌BN", "❄️ 감성 발라드BN", "❄️ Balada BN",     "❄️ Balada BN",    "❄️ Ballade BN",     "❄️ Ballade BN",      "❄️ Balada BN" },
        { "💬 Talk / Podcast",   "💬 杂谈·播客",  "💬 雜談·播客",  "💬 토크·잡담",     "💬 Charla / Voz",  "💬 Bate-papo",    "💬 Discussion",     "💬 Talk / Podcast",  "💬 Obrolan / Podcast" },
        { "Smooth high & hall air",   "高音柔和不刺耳·舒适混响", "高音柔和不刺耳·舒適殘響", "고음 자극 제로·부드러운 여운", "Agudos suaves y hall",  "Agudos suaves e hall",  "Aigus doux & hall",     "Sanfte Höhen & Hall",   "Nada tinggi lembut" },
        { "30cm acoustic warmth",     "木吉他融合·眼前30cm人声", "木吉他融合·眼前30cm人聲", "통기타와 어우러지는 눈앞 보컬", "Calidez acústica 30cm", "Violão íntimo 30cm",    "Acoustique proche 30cm","30cm Akustik-Wärme",    "Vokal akustik 30cm" },
        { "0.0ms zero-lag session",   "0.0ms零延迟·乐队穿透防破", "0.0ms零延遲·樂團穿透防破", "0.0ms 무지연·밴드 합주 선명", "0.0ms sesión sin lag",  "0.0ms sessão sem lag",  "0.0ms session zéro lag","0.0ms Band-Session",    "0.0ms sesi tanpa lag" },
        { "Front-row studio rock",    "核心扎实·王道摇滚录音MIX", "核心紮實·王道搖滾錄音MIX", "단단한 코어의 정통 록 MIX",  "Rock frontal estudio",  "Rock frontal estúdio",  "Rock studio frontal",   "Direkter Studio-Rock",  "Vokal rock studio" },
        { "Close verse to hall bloom","主歌贴耳低语〜副歌大厅绽放","主歌貼耳低語〜副歌大廳綻放","잔잔한 벌스〜겨울 홀 개화",  "Verso íntimo a hall",   "Verso íntimo ao hall",  "Couplet proche au hall","Strophe bis Saal-Blüte","Bait dekat ke hall" },
        { "Clean room & clear talk",  "房间底噪净化·清晰舒适音量","房間底噪淨化·清晰舒適音量","방 잡음 정화·또렷한 토크 음량","Sala limpia y voz clara","Sala limpa e voz clara","Pièce propre & voix",   "Raum-Clean & klare Sprache","Ruang bersih & jelas" },
        { "One-touch setup",          "一键自动调音", "一鍵自動調音", "원터치 자동 설정", "Ajuste en 1 clic", "Ajuste em 1 clique", "Réglage 1 clic", "1-Klick-Setup", "Setel 1-Klik" },
        { "Auto Talk",                "聊天自动",     "聊天自動",     "토크 자동",       "Auto Charla",      "Auto Voz",           "Auto Voix",      "Auto-Talk",     "Auto Bicara" },
        { "Auto Sing",                "演唱自动",     "演唱自動",     "보컬 자동",       "Auto Canto",       "Auto Canto",         "Auto Chant",     "Auto-Gesang",   "Auto Nyanyi" },
        { "Auto (10 s)",              "演唱自动 (10秒)","演唱自動 (10秒)","보컬 자동 (10초)","Auto (10 s)",     "Auto (10 s)",        "Auto (10 s)",    "Auto (10 s)",   "Auto (10 dtk)" },
        { "YOUR VOICE",               "人声核心调节", "人聲核心調節", "보컬 핵심 조절",  "TU VOZ",           "SUA VOZ",            "VOTRE VOIX",     "DEINE STIMME",  "SUARA ANDA" },
        { "Input",                    "输入音量",     "輸入音量",     "입력 음량",       "Entrada",          "Entrada",            "Entrée",         "Eingang",       "Input" },
        { "Output",                   "输出音量",     "輸出音量",     "출력 음량",       "Salida",           "Saída",              "Sortie",         "Ausgang",       "Output" },
        { "Volume",                   "输出音量",     "輸出音量",     "출력 음량",       "Volumen",          "Volume",             "Volume",         "Lautstärke",    "Volume" },
        { "Reverb ON / OFF",          "混响 开 / 关", "混響 開 / 關", "리버브 켜기/끄기","Reverb ON / OFF",  "Reverb ON / OFF",    "Réverbe ON/OFF", "Hall AN / AUS", "Reverb ON / OFF" },
        { "Tuner",                    "调音表",       "調音表",       "튜너",            "Afinador",         "Afinador",           "Accordeur",      "Tuner",         "Tuner" },
        { "CHECK",                    "体检",         "體檢",         "점검",            "TEST",             "TESTE",              "TEST",           "CHECK",         "CEK" },
        { "Low latency",              "低延迟模式",   "低延遲模式",   "저지연 모드",     "Baja latencia",    "Baixa latência",     "Basse latence",  "Niedrige Latenz","Latensi rendah" },
        { "Versions",                 "历史版本",     "歷史版本",     "버전 전환",       "Versiones",        "Versões",            "Versions",       "Versionen",     "Versi" },

        // --- かんたん画面・チューナー・ガイド文（英語残り解消） ---
        { "Vocal pitch",              "人声音高检测", "人聲音高檢測", "보컬 음정 측정",  "Afinación vocal",  "Afinação vocal",     "Hauteur vocale", "Gesangs-Tonhöhe","Nada Vokal" },
        { "In tune / stable",         "音准稳定",     "音準穩定",     "음정 정확·안정",  "Afinado / estable","Afinado / estável",  "Juste / stable", "Stimmt / stabil","Tepat / stabil" },
        { "Sing a note",              "请发声演唱",   "請發聲演唱",   "소리를 내보세요", "Canta una nota",   "Cante uma nota",     "Chantez une note","Ton singen",   "Nyanyikan nada" },
        { "Input pitch",              "当前输入音高", "目前輸入音高", "현재 입력 음정",  "Nota detectada",   "Nota de entrada",    "Note détectée",  "Eingangston",   "Nada input" },
        { "Listening",                "等待发声…",    "等待發聲…",    "음성 대기 중…",   "Escuchando…",      "Ouvindo…",           "Écoute…",        "Hört zu…",      "Mendengar…" },
        { "Aim for the centre",       "保持在中央绿区即为标准音准","保持在中央綠區即為標準音準","중앙 초록선에 맞추면 정확한 음정","Apunta al centro verde","Mire no centro verde","Visez le centre vert","Auf die Mitte zielen","Arahkan ke tengah" },
        { "Stay quiet, then learn the room noise", "先保持安静1.5秒，点击右侧采集环境底噪", "先保持安靜1.5秒，點擊右側採集環境底噪", "조용한 상태에서 노이즈 학습을 눌러주세요", "Guarda silencio y mide el ruido de sala", "Fique em silêncio e meça o ruído", "Restez calme puis calibrez le bruit", "Kurz still sein & Raumrauschen lernen", "Diam sejenak lalu ukur bising ruang" },
        { "One press: stay quiet for 2 seconds, then sing for 8 seconds", "点击后：先安静2秒测底噪，再唱8秒自动完成", "點擊後：先安靜2秒測底噪，再唱8秒自動完成", "클릭 후 2초 조용히 → 8초 노래하면 자동 완성", "1 clic: 2s silencio + 8s cantando", "1 clique: 2s silêncio + 8s cantando", "1 clic : 2s silence + 8s chant", "1 Klick: 2s Stille + 8s Singen", "1 klik: 2d diam + 8d bernyanyi" },
        { "Clean / Input & noise",    "① 净化 · 输入与降噪", "① 淨化 · 輸入與降噪", "① 클린 · 입력 및 잡음 제거", "① Limpieza y entrada", "① Limpeza e entrada", "① Entrée & nettoyage", "① Eingang & Rauschen", "① Input & Pembersih" },
        { "Shape / Tone & level",     "② 塑形 · 均衡与音色", "② 塑形 · 均衡與音色", "② 다듬기 · 음량 및 음색",   "② Nivel y tono",       "② Nível e timbre",    "② Niveau & timbre",    "② Pegel & Klangfarbe", "② Level & Warna Suara" },
        { "Deliver / Space & output", "③ 空间 · 混响与输出", "③ 空間 · 混響與輸出", "③ 마무리 · 공간감 및 출력", "③ Espacio y salida",   "③ Espaço e saída",    "③ Espace & sortie",    "③ Raum & Ausgang",     "③ Ruang & Output" },
        { "Stream level meter",       "直播响度表",   "直播響度表",   "방송 음량 레벨",  "Nivel de stream",  "Nível da live",      "Niveau stream",  "Stream-Pegel",  "Level siaran" },
        { "just right",               "音量适中",     "音量適中",     "적정 음량",       "nivel óptimo",     "nível ideal",        "niveau idéal",   "optimal",       "pas" },
        { "Source",                   "音源模式",     "音源模式",     "음원 모드",       "Fuente",           "Fonte",              "Source",         "Quelle",        "Sumber" },
        { "Pitch history",            "音高轨迹",     "音高軌跡",     "음정 그래프",     "Historial pitch",  "Histórico pitch",    "Courbe pitch",   "Tonhöhenverlauf","Riwayat nada" },
        { "Range check",              "音域测试",     "音域測試",     "음역대 측정",     "Rango vocal",      " Alcance vocal",     "Tessiture",      "Stimmumfang",   "Cek jangkauan" },
        { "Hold to compare",          "按住对比原声", "按住對比原聲", "누르는 동안 원음비교","Mantén p/ comparar","Segure p/ comparar","Maintenir=comparer","Halten=Vergleich","Tahan=bandingkan" },
        { "Choose a finish",          "选择整体音色…","選擇整體音色…","사운드 스타일 선택…","Elegir acabado…", "Escolher estilo…",   "Choisir un style…","Stil wählen…",  "Pilih gaya…" },

        // --- 14ノブ画面・詳細調整画面のラベル群（英語残り解消） ---
        { "VOICE TEXTURE PAD & 4-AXIS BALANCE", "人声质感触控板 · 四轴音色平衡", "人聲質感觸控板 · 四軸音色平衡", "보컬 질감 패드 & 4축 음색 밸런스", "PAD DE TEXTURA VOCAL Y 4 EJES", "PAD DE TEXTURA VOCAL 4 EIXOS", "PAD TEXTURE VOCALE 4 AXES", "STIMMTEXTUR-PAD & 4-ACHSEN", "PAD TEKSTUR VOKAL 4 SUMBU" },
        { "Drag target to balance 4-axis vocal texture", "拖动靶心调节四轴人声质感", "拖動靶心調節四軸人聲質感", "타겟을 드래그해 4축 보컬 질감 조절", "Arrastra para equilibrar los 4 ejes", "Arraste para equilibrar 4 eixos", "Glissez pour doser les 4 axes", "Ziehen für 4-Achsen-Klang", "Geser untuk 4 sumbu tekstur" },
        { "01 CLEAN",                 "01 纯净降噪",  "01 純淨降噪",  "01 클린 정화",    "01 LIMPIEZA",      "01 LIMPEZA",         "01 NETTOYAGE",   "01 REINIGUNG",  "01 PEMBERSIH" },
        { "02 CHARACTER",             "02 核心塑形",  "02 核心塑形",  "02 음색·다이내믹","02 CARÁCTER",      "02 CARÁTER",         "02 CARACTÈRE",   "02 CHARAKTER",  "02 KARAKTER" },
        { "03 SPACE",                 "03 空间混响",  "03 空間混響",  "03 공간·리버브",  "03 ESPACIO",       "03 ESPAÇO",          "03 ESPACE",      "03 RAUM/HALL",  "03 RUANG" },
        { "1 CLEAN UP",               "1 净化降噪",   "1 淨化降噪",   "1 노이즈 정화",   "1 LIMPIEZA",       "1 LIMPEZA",          "1 NETTOYAGE",    "1 REINIGUNG",   "1 PEMBERSIH" },
        { "2 LEVEL",                  "2 动态均衡",   "2 動態均衡",   "2 음량·다이내믹", "2 NIVELACIÓN",     "2 COMPRESSÃO",       "2 DYNAMIQUE",    "2 DYNAMIK",     "2 LEVEL" },
        { "3 TONE",                   "3 光泽塑形",   "3 光澤塑形",   "3 음색·배음",     "3 TONO Y BRILLO",  "3 TIMBRE",           "3 TIMBRE",       "3 KLANGFARBE",  "3 WARNA SUARA" },
        { "More",                     "展开详情",     "展開詳情",     "상세보기",        "Más",              "Mais",               "Plus",           "Mehr",          "Detail" },
        { "Noise reduction",          "智能降噪",     "智慧降噪",     "노이즈 제거",     "Reducción ruido",  "Redução de ruído",   "Réduction bruit","Rauschminderung","Reduksi bising" },
        { "Denoise",                  "背景降噪",     "背景降噪",     "배경 노이즈제거", "Reducción ruido",  "Redução de ruído",   "Débruiteur",     "Entrauschen",   "Hapus bising" },
        { "Noise gate",               "静音门限",     "靜音門限",     "노이즈 게이트",   "Puerta de ruido",  "Noise gate",         "Noise gate",     "Noise-Gate",    "Noise gate" },
        { "Low cut",                  "低切滤波",     "低切濾波",     "로우컷(저음컷)",  "Corte de graves",  "Corte de graves",    "Coupe-bas",      "Low-Cut",       "Potong rendah" },
        { "Low Cut",                  "低切滤波",     "低切濾波",     "로우컷",          "Corte graves",     "Corte graves",       "Coupe-bas",      "Low-Cut",       "Low Cut" },
        { "Low mids",                 "消除浑浊",     "消除渾濁",     "중저음 먹먹함",   "Medios-graves",    "Médios-graves",      "Bas-médiums",    "Tiefmitten",    "Mid-rendah" },
        { "Mud Cut",                  "去浑浊",       "去渾濁",       "먹먹함 제거",     "Corte barro",      "Corte abafado",      "Anti-boue",      "Mulm-Cut",      "Anti-keruh" },
        { "Leveling",                 "音量均衡",     "音量均衡",     "음량 균일화",     "Nivelación",       "Nivelamento",        "Nivellement",    "Leveling",      "Perata suara" },
        { "De-essing",                "齿音柔化",     "齒音柔化",     "치찰음 억제",     "De-esser",         "De-esser",           "Dé-esseur",      "De-Esser",      "Peredam desis" },
        { "Presence",                 "人声穿透",     "人聲穿透",     "보컬 존재감",     "Presencia",        "Presença",           "Présence",       "Präsenz",       "Kehadiran" },
        { "Warmth",                   "温暖胆味",     "溫暖真空管",   "따뜻한 배음",     "Calidez",          "Calor",              "Chaleur",        "Wärme",         "Kehangatan" },
        { "Silk Air",                 "丝绸空气感",   "絲綢空氣感",   "실크 공기감",     "Aire seda",        "Ar de seda",         "Air soyeux",     "Seiden-Luft",   "Udara sutra" },
        { "Reverb",                   "空间混响",     "空間混響",     "리버브 잔향",     "Reverb",           "Reverb",             "Réverbe",        "Hall",          "Reverb" },
        { "Reverb mix",               "混响比例",     "混響比例",     "리버브 양",       "Mezcla reverb",    "Mix de reverb",      "Dosage réverbe", "Hall-Anteil",   "Campuran reverb" },
        { "Reverb size",              "空间大小",     "空間大小",     "리버브 크기",     "Tamaño reverb",    "Tamanho da sala",    "Taille salle",   "Hall-Größe",    "Ukuran ruang" },
        { "Room size",                "房间大小",     "房間大小",     "공간 크기",       "Tamaño sala",      "Tamanho da sala",    "Taille pièce",   "Raumgröße",     "Ukuran ruang" },
        { "Delay mix",                "回声比例",     "回聲比例",     "딜레이(에코) 양", "Mezcla delay",     "Mix de delay",       "Dosage écho",    "Delay-Anteil",  "Campuran gema" },
        { "Stereo width",             "立体声宽度",   "立體聲寬度",   "스테레오 넓이",   "Ancho estéreo",    "Largura estéreo",    "Largeur stéréo", "Stereobreite",  "Lebar stereo" },
        { "Signal path (top to bottom)", "信号流向（从上至下依次处理）", "訊號流向（由上而下依序處理）", "신호 처리 순서 (위에서 아래로)", "Ruta de señal (arriba a abajo)", "Fluxo de sinal (topo→base)", "Chemin du signal (haut→bas)", "Signalfluss (oben nach unten)", "Alur sinyal (atas ke bawah)" },
        { "From the mic",             "麦克风输入",   "麥克風輸入",   "마이크 입력",     "Entrada micro",    "Entrada do mic",     "Entrée micro",   "Vom Mikrofon",  "Dari mikrofon" },
        { "Mic volume, hum, distance","输入增益·电流声·距离均衡","輸入增益·電流聲·距離均衡","마이크 음량·험 노이즈·거리 보정","Volumen mic, zumbido, distancia","Ganho, ruído AC e distância","Gain micro, ronflette, distance","Mikropegel, Brummen, Abstand","Volume mic, dengung, jarak" },
        { "Pick voice x mic x scene for one-shot setup / click any number to type a value", "自由组合「音色×麦克风×曲风」一键成音 / 双击或点击数字可直接输入数值", "自由組合「音色×麥克風×曲風」一鍵成音 / 點擊數字可直接輸入數值", "목소리×마이크×장르 조합으로 즉시 완성 / 숫자를 클릭해 직접 값 입력 가능", "Combina voz × micro × estilo / haz clic en cualquier número para escribir", "Combine voz × mic × estilo / clique em qualquer número para digitar", "Combinez voix × micro × style / cliquez sur un chiffre pour saisir", "Stimme × Mikro × Stil kombinieren / Zahl anklicken zum Eingeben", "Kombinasi suara × mic × genre / klik angka untuk ketik nilai" },
        { "Spectrum",                 "实时频谱",     "即時頻譜",     "실시간 스펙트럼", "Espectro",         "Espectro",           "Spectre",        "Spektrum",      "Spektrum" },
        { "EQ curve",                 "EQ曲线 (20Hz-20kHz)","EQ曲線 (20Hz-20kHz)","EQ 커브 (20Hz-20kHz)","Curva EQ","Curva EQ",           "Courbe EQ",      "EQ-Kurve",      "Kurva EQ" },
        { "After auto EQ",            "智能动态EQ后", "智慧動態EQ後", "자동 EQ 적용 후", "Tras Auto-EQ",     "Após Auto-EQ",       "Après Auto-EQ",  "Nach Auto-EQ",  "Setelah Auto-EQ" },

        // --- 88種プリセットパレット完全多言語化 ---
        { "Preset Palette",           "88种音色预设库","88種音色預設庫","프리셋 팔레트 (88종)","Paleta de Presets","Paleta de Presets","Palette de Presets","Preset-Palette","Palet Preset" },
        { "01 Voice: ",               "01 音色: ",    "01 音色: ",    "01 목소리: ",     "01 Voz: ",         "01 Voz: ",           "01 Voix : ",     "01 Stimme: ",   "01 Suara: " },
        { "02 Mic: ",                 "02 麦克风: ",  "02 麥克風: ",  "02 마이크: ",     "02 Micro: ",       "02 Mic: ",           "02 Micro : ",    "02 Mikro: ",    "02 Mic: " },
        { "03 Genre: ",               "03 曲风: ",    "03 曲風: ",    "03 장르: ",       "03 Estilo: ",      "03 Estilo: ",        "03 Style : ",    "03 Stil: ",     "03 Genre: " },
        { "None",                     "未选择",       "未選擇",       "선택 안 됨",      "Ninguno",          "Nenhum",             "Aucun",          "Keine",         "Belum dipilih" },
        { "Keep Open: ON",            "保持打开试听: 开","保持開啟試聽: 開","열어둔 채 비교: ON","Mantener abierto: ON","Manter aberto: ON","Garder ouvert: ON","Offen halten: AN","Tetap buka: ON" },
        { "Click & Close",            "点击即选并关闭","點擊即選並關閉","클릭 시 즉시 적용","Clic y cerrar",    "Clicar e fechar",    "Clic & fermer",  "Klick & zu",    "Klik & tutup" },
        { "Clear 3-Axis",             "清空三轴叠加", "清空三軸疊加", "3축 조합 초기화", "Limpiar 3 ejes",   "Limpar 3 eixos",     "Effacer 3 axes", "3-Achsen Reset","Reset 3 Sumbu" },
        { "✓ Done",                   "✓ 完成",       "✓ 完成",       "✓ 닫기",          "✓ Listo",          "✓ Concluir",         "✓ Fermer",       "✓ Fertig",      "✓ Selesai" },
        { "Ref MIX & Finish (16)",    "名曲MIX与成品 (16)","名曲MIX與成品 (16)","레퍼런스 MIX·완성형 (16)","MIX Ref. y Acabado (16)","MIX Ref. e Estilo (16)","MIX Réf. & Finition (16)","Ref-MIX & Finish (16)","MIX Ref & Hasil (16)" },
        { "01 Voice & Fix (20)",      "01 音色与修音 (20)","01 音色與修音 (20)","01 목소리·고민 보정 (20)","01 Voz y Corrección (20)","01 Voz e Correção (20)","01 Voix & Correction (20)","01 Stimme & Korrektur (20)","01 Suara & Koreksi (20)" },
        { "02 Mic & Room (20)",       "02 麦克风与房间 (20)","02 麥克風與房間 (20)","02 마이크·방 환경 (20)","02 Micro y Sala (20)","02 Mic e Sala (20)","02 Micro & Pièce (20)","02 Mikro & Raum (20)","02 Mikrofon & Ruang (20)" },
        { "03 Genre & Style (20)",    "03 曲风与流派 (20)","03 曲風與流派 (20)","03 곡조·장르 스타일 (20)","03 Género y Estilo (20)","03 Gênero e Estilo (20)","03 Genre & Style (20)","03 Genre & Stil (20)","03 Genre & Gaya (20)" },
        { "04 Voice Changer (12)",    "04 变声与特效 (12)","04 變聲與特效 (12)","04 보이스체인저·연출 (12)","04 Efectos de Voz (12)","04 Modulador de Voz (12)","04 Effets Vocaux (12)","04 Stimmeffekte (12)","04 Pengubah Suara (12)" },
        { "01 Reference Vocal, SYNCROOM & Special BN Mode Recipes (10 Complete Setups)", "01 大师参考翻唱MIX · SYNCROOM零延迟 · 特别版BN模式（10种一键完整调音）", "01 大師參考翻唱MIX · SYNCROOM零延遲 · 特別版BN模式（10種一鍵完整調音）", "01 레퍼런스 보컬 · SYNCROOM 합주 · 특별판 BN모드 (10종 원클릭 완성 세팅)", "01 Recetas Vocales de Referencia, SYNCROOM 0ms y Modo BN (10 Ajustes Completos)", "01 Receitas Vocais de Referência, SYNCROOM 0ms e Modo BN (10 Setups)", "01 Recettes Vocales de Référence, SYNCROOM 0ms & Mode BN (10 Setups)", "01 Referenz-Vocal-MIX, SYNCROOM 0ms & Spezial-BN (10 Komplett-Setups)", "01 Resep Vokal Referensi, SYNCROOM 0ms & Mode BN (10 Setup Lengkap)" },
        { "02 Standard Quick Finish Presets (6 Types)", "02 标准快速成品音色（6种基础风格）", "02 標準快速成品音色（6種基礎風格）", "02 기본 빠른 완성 프리셋 (6종 스타일)", "02 Acabados Rápidos Estándar (6 Tipos)", "02 Acabamentos Rápidos Padrão (6 Tipos)", "02 Finitions Rapides Standard (6 Types)", "02 Standard Schnell-Finishes (6 Typen)", "02 Preset Cepat Standar (6 Tipe)" },
        { "✓ CURRENTLY SELECTED PRESET", "✓ 当前已选中的预设说明", "✓ 目前已選中的預設說明", "✓ 현재 선택된 프리셋 상세 설명", "✓ PRESET SELECCIONADO ACTUALMENTE", "✓ PRESET SELECIONADO ATUALMENTE", "✓ PRESET ACTUELLEMENT SÉLECTIONNÉ", "✓ AKTUELL GEWÄHLTES PRESET", "✓ PRESET YANG SEDANG DIPILIH" },
        { "● PREVIEWING (Tap again to apply)", "● 正在预览说明（再次点击即可应用）", "● 正在預覽說明（再次點擊即可套用）", "● 설명 미리보기 중 (한 번 더 클릭하면 적용)", "● VISTA PREVIA (Clic de nuevo p/ aplicar)", "● PRÉVIA (Clique novamente p/ aplicar)", "● APERÇU (Recliquez pour appliquer)", "● VORSCHAU (Erneut klicken zum Anwenden)", "● PRATINJAU (Klik lagi untuk terapkan)" },
        { "Touch, drag or hover any card", "将鼠标移至任意卡片即可查看调音配方", "將滑鼠移至任意卡片即可查看調音配方", "카드 위에 마우스를 올리면 상세 레시피 표시", "Pasa el cursor sobre cualquier tarjeta", "Passe o cursor sobre qualquer cartão", "Survolez une carte pour voir la recette", "Karte überfahren für Details", "Arahkan kursor ke kartu mana saja" },
        { "Large Cards (1-10)",       "特大卡片 (01-10)","特大卡片 (01-10)","특대 카드 (01-10)","Tarjetas Grandes","Cartões Grandes",     "Grandes Cartes", "Große Karten",  "Kartu Besar" },
        { "◀ Prev",                   "◀ 上一项",     "◀ 上一項",     "◀ 이전",          "◀ Ant.",           "◀ Ant.",             "◀ Préc.",        "◀ Zurück",      "◀ Sebelum" },
        { "Next ▶",                   "下一项 ▶",     "下一項 ▶",     "다음 ▶",          "Sig. ▶",           "Próx. ▶",            "Suiv. ▶",        "Weiter ▶",      "Lanjut ▶" },
        { "▶ Audition Here",          "▶ 保持打开试听","▶ 保持開啟試聽","▶ 열어둔 채 시연","▶ Probar Aquí",    "▶ Ouvir Aqui",       "▶ Écouter ici",  "▶ Hier testen", "▶ Uji Dengar" },
        { "✓ Apply & Close",          "✓ 应用并关闭", "✓ 套用並關閉", "✓ 이 프리셋 적용","✓ Aplicar y Cerrar","✓ Aplicar e Fechar", "✓ Appliquer",    "✓ Anwenden",    "✓ Terapkan" },
        { "✓ Active",                 "✓ 已启用",     "✓ 已啟用",     "✓ 선택됨",        "✓ Activo",         "✓ Ativo",            "✓ Actif",        "✓ Aktiv",       "✓ Aktif" },
        { "  [✓ ACTIVE]",             "  [✓ 当前启用]","  [✓ 目前啟用]","  [✓ 현재 적용중]","  [✓ ACTIVO]",     "  [✓ ATIVO]",        "  [✓ ACTIF]",    "  [✓ AKTIV]",   "  [✓ AKTIF]" },
        { "Tap / Click",              "点击应用",     "點擊套用",     "클릭하여 적용",   "Clic p/ aplicar",  "Clique p/ aplicar",  "Cliquer",        "Anwenden",      "Klik terapkan" },

        // --- 名盤MIX 01〜10 ＆ 仕上がり 6種 タイトル・解説多言語化 ---
        { "MIX 01 | Straight Rock Core (High-Cut Guitar Rock)", "MIX 01｜疾速摇滚·扎实单核穿透（高穿透吉他摇滚）", "MIX 01｜疾速搖滾·紮實單核穿透（高穿透吉他搖滾）", "MIX 01 | 질주 록 · 단단한 원코어 직진 보컬 (강렬한 기타 록)", "MIX 01 | Rock Directo Frontal (Voz Firme sobre Guitarras)", "MIX 01 | Rock Frontal Puro (Corte sobre Guitarras)", "MIX 01 | Rock Frontal Pur (Voix Percutante)", "MIX 01 | Direkter Studio-Rock (Durchsetzungsstark)", "MIX 01 | Vokal Rock Tajam & Fokus Depan" },
        { "MIX 02 | Up-Close Acoustic Live (Guitar Pocket & Intimacy)", "MIX 02｜超近距木吉他弹唱（消除箱体打架·眼前30cm呼吸感）", "MIX 02｜超近距木吉他彈唱（消除箱體打架·眼前30cm呼吸感）", "MIX 02 | 초근접 어쿠스틱 라이브 (통기타 분리 & 눈앞 30cm 현장감)", "MIX 02 | Acústico Íntimo 30cm (Voz y Guitarra Separadas)", "MIX 02 | Voz e Violão Íntimo 30cm (Acústico ao Vivo)", "MIX 02 | Acoustique Intime 30cm (Guitare & Voix)", "MIX 02 | Nah-Akustik Live (30cm Präsenz & Gitarren-Raum)", "MIX 02 | Akustik Live Dekat 30cm (Jernih & Intim)" },
        { "MIX 03 | Crystal Breath Ballad (Whisper Lift & Hall Tail)", "MIX 03｜透明水晶抒情慢歌（轻声气息浮现·尾音音乐厅绽放）", "MIX 03｜透明水晶抒情慢歌（輕聲氣息浮現·尾音音樂廳綻放）", "MIX 03 | 투명 크리스탈 발라드 (숨소리 부각 & 끝음 콘서트홀 여운)", "MIX 03 | Balada Cristal (Susurro Claro y Cola de Hall)", "MIX 03 | Balada Cristal (Sussurro Nítido e Hall)", "MIX 03 | Ballade Cristalline (Souffle & Grand Hall)", "MIX 03 | Kristall-Ballade (Hauch-Lift & Konzertsaal)", "MIX 03 | Balada Kristal (Napas Lembut & Gema Hall)" },
        { "MIX 04 | Mellow Warm Stream (Zero Harshness & Velvet Body)", "MIX 04｜温柔丝绒歌回直播（高音零刺耳·久听不累温暖包裹）", "MIX 04｜溫柔絲絨歌回直播（高音零刺耳·久聽不累溫暖包裹）", "MIX 04 | 부드러운 멜로우 노래방송 (고음 자극 제로 · 따뜻한 벨벳 질감)", "MIX 04 | Stream Cálido y Suave (Cero Aspereza en Agudos)", "MIX 04 | Live Vocal Suave (Zero Aspereza e Corpo Veludo)", "MIX 04 | Stream Doux & Velouté (Zéro Dureté d'Aigus)", "MIX 04 | Sanfter Gesangs-Stream (Null Härte & Samt-Körper)", "MIX 04 | Siaran Lagu Lembut (Bebas Tajam & Hangat)" },
        { "MIX 05 | Summer High-Tone & Clear 3rd Harmony", "MIX 05｜夏空高音穿透 & 清透三度和声（副歌绽放自然重唱）", "MIX 05｜夏空高音穿透 & 清透三度和聲（副歌綻放自然重唱）", "MIX 05 | 청량 하이톤 & 투명한 3도 자동 화음 (후렴 개방감 코러스)", "MIX 05 | Agudos Brillantes + Armonía de 3ª Transparente", "MIX 05 | Agudos Abertos + Harmonia de 3ª Cristalina", "MIX 05 | Aigus Lumineux & Harmonie Tierce Naturelle", "MIX 05 | Klare Höhen & Natürliche Terz-Harmonie", "MIX 05 | Nada Tinggi Cerah + Harmoni Ke-3 Jernih" },
        { "MIX 06 | SYNCROOM 0.0ms Band Session & De-Plosive / Pitch-Focus / Night Full-Voice Guard", "MIX 06｜SYNCROOM 0.0ms零延迟乐队合奏 & 防喷麦/啸叫抑制/夜间轻声饱满守护", "MIX 06｜SYNCROOM 0.0ms零延遲樂團合奏 & 防噴麥/嘯叫抑制/夜間輕聲飽滿守護", "MIX 06 | SYNCROOM 0.0ms 밴드 합주 & 파열음·하울링 차단·야간 소음량 풀보이스", "MIX 06 | Sesión Banda SYNCROOM 0.0ms + Anti-Acople y Voz Nocturna", "MIX 06 | Sessão Banda SYNCROOM 0.0ms + Anti-Microfonia e Voz Noturna", "MIX 06 | Session Groupe SYNCROOM 0.0ms + Anti-Larsen & Voix Nuit", "MIX 06 | SYNCROOM 0.0ms Band-Session & Anti-Feedback-Schutz", "MIX 06 | Sesi Band SYNCROOM 0.0ms & Anti-Feedback" },
        { "MIX 07 | ★ Special Edition BN Mode — Winter Ballad Intimate Drop-Chorus to Soaring Climax Bloom", "MIX 07｜★特别版 BN模式 — 冬日情歌贴耳轻唱至终章副歌50/58ms恢弘绽放", "MIX 07｜★特別版 BN模式 — 冬日情歌貼耳輕唱至終章副歌50/58ms恢弘綻放", "MIX 07 | ★특별판 BN모드 — 겨울 발라드 속삭이는 벌스부터 클라이맥스 홀 개화까지", "MIX 07 | ★ Modo Especial BN — Balada Invernal Íntima a Clímax Épico", "MIX 07 | ★ Modo Especial BN — Balada de Inverno Íntima ao Clímax", "MIX 07 | ★ Mode Spécial BN — Ballade d'Hiver Intime au Refrain Final", "MIX 07 | ★ Spezial-BN-Modus — Winter-Ballade Intim bis Finale-Blüte", "MIX 07 | ★ Mode Khusus BN — Balada Musim Dingin Intim ke Klimaks" },
        { "MIX 08 | SYNCROOM 0.0ms Duet Separation, Consonant Rhythm Snap & Smartphone Bass Translation", "MIX 08｜SYNCROOM 0.0ms双人合唱分离 · 咬字节奏清脆 & 手机外放低音增强", "MIX 08｜SYNCROOM 0.0ms雙人合唱分離 · 咬字節奏清脆 & 手機外放低音增強", "MIX 08 | SYNCROOM 0.0ms 듀엣 보컬 분리 · 자음 리듬 스냅 & 스마트폰 저음 보강", "MIX 08 | Dúo SYNCROOM 0.0ms, Claridad Rítmica y Graves para Móvil", "MIX 08 | Dueto SYNCROOM 0.0ms, Ritmo Nítido e Graves p/ Celular", "MIX 08 | Duo SYNCROOM 0.0ms, Diction Rythmique & Basses Mobile", "MIX 08 | SYNCROOM 0.0ms Duett-Trennung, Konsonanten-Snap & Handy-Bass", "MIX 08 | Duet SYNCROOM 0.0ms, Artikulasi & Bass HP" },
        { "MIX 09 | SYNCROOM 0.0ms Soundproof-Booth De-Boxer, High-Belt Silk Tamer & Mic-Distance Balancer", "MIX 09｜SYNCROOM 0.0ms隔音舱去闷箱音 · 高音飙歌柔滑护耳 & 麦克风距离平衡", "MIX 09｜SYNCROOM 0.0ms隔音艙去悶箱音 · 高音飆歌柔滑護耳 & 麥克風距離平衡", "MIX 09 | SYNCROOM 0.0ms 방음부스 박스음 제거 · 고음 귀따가움 진정 & 거리 보정", "MIX 09 | Cabina 0.0ms Sin Sonido Encajonado + Control de Agudos Fuertes", "MIX 09 | Cabine 0.0ms Sem Som de Caixa + Suavização de Agudos Fortes", "MIX 09 | Cabine 0.0ms Anti-Boîte + Douceur d'Aigus Puissants", "MIX 09 | 0.0ms Kabinen-Entdröhnung, High-Belt-Seide & Abstands-Balance", "MIX 09 | Ruang Kedap 0.0ms Anti-Kotak & Nada Tinggi Halus" },
        { "MIX 10 | SYNCROOM 0.0ms Abbey-Road Oke-Glue Tape Cohesion & OBS -3.5dBTP Broadcast Safe Ceiling", "MIX 10｜SYNCROOM 0.0ms磁带伴奏贴合混音 & OBS合唱绝不破音 (-3.5dBTP安全天花板)", "MIX 10｜SYNCROOM 0.0ms磁帶伴奏貼合混音 & OBS合唱絕不破音 (-3.5dBTP安全天花板)", "MIX 10 | SYNCROOM 0.0ms 반주 밀착 테이프 글루 & OBS 합창 피크방지 (-3.5dBTP 안전천장)", "MIX 10 | Cohesión de Cinta 0.0ms con Pista + Techo Seguro OBS -3.5dBTP", "MIX 10 | Coesão de Fita 0.0ms com Playback + Teto Seguro OBS -3.5dBTP", "MIX 10 | Cohésion Bande 0.0ms avec Instru + Plafond Sûr OBS -3.5dBTP", "MIX 10 | 0.0ms Band-Glue mit Playback & OBS -3.5dBTP Sicherheits-Limit", "MIX 10 | Menyatu dengan Musik 0.0ms & Anti-Pecah OBS -3.5dBTP" },
        { "Zero-latency 0.00ms vocal-to-backing cohesion: analog tape crest glue + Abbey-Road active-phrase reverb ducking seats your voice naturally inside stereo karaoke/band mixes while locking a -3.5 dBTP safe ceiling against OBS/SYNCROOM sum clipping.",
          "0.00ms零延迟解决人声与伴奏脱节：模拟磁带峰值粘合＋Abbey-Road演唱中混响闪避让人声自然融入伴奏，同时锁定 -3.5 dBTP 安全上限，彻底杜绝OBS歌回与多人合奏破音。",
          "0.00ms零延遲解決人聲與伴奏脫節：類比磁帶峰值黏合＋Abbey-Road演唱中殘響閃避讓人聲自然融入伴奏，同時鎖定 -3.5 dBTP 安全上限，徹底杜絕OBS歌回與多人合奏破音。",
          "0.00ms 무지연 반주 밀착: 아날로그 테이프 글루 + 애비로드 가창 중 리버브 더킹으로 목소리가 노래방 MR·밴드 반주에 자연스럽게 녹아들며, -3.5 dBTP 안전 천장으로 OBS·다인 합주 클리핑을 원천 차단합니다.",
          "Cohesión vocal 0.00ms sin latencia: saturación suave de cinta + ducking Abbey-Road integran tu voz en la pista karaoke/banda con techo seguro de -3.5 dBTP contra saturación en OBS.",
          "Coesão vocal 0.00ms sem latência: cola analógica de fita + ducking Abbey-Road encaixam sua voz no playback com teto seguro de -3.5 dBTP contra clipagem no OBS/SYNCROOM.",
          "Cohésion vocale 0.00ms : colle analogique à bande + ducking Abbey-Road intègrent naturellement la voix dans l'instru tout en verrouillant un plafond sûr à -3.5 dBTP pour OBS.",
          "0.00ms Latenzfreie Playback-Verschmelzung: Analog-Tape-Glue + Abbey-Road Hall-Ducking betten die Stimme ins Playback ein und sichern -3.5 dBTP Headroom gegen OBS-Übersteuerung.",
          "Menyatukan vokal ke musik iringan 0.00ms tanpa latensi: analog tape glue + ducking reverb Abbey-Road dengan batas aman -3.5 dBTP agar OBS/SYNCROOM tidak pernah pecah." },
        { "Natural",                  "自然原声",     "自然原聲",     "내추럴(자연스러움)","Natural",         "Natural",            "Naturel",        "Natürlich",     "Alami" },
        { "Vocal Forward",            "人声靠前清晰", "人聲靠前清晰", "보컬 최전열 부각", "Voz al Frente",    "Voz à Frente",       "Voix en Avant",  "Stimme Vorne",  "Vokal Maju" },
        { "Warm & Intimate",          "温暖贴耳亲密", "溫暖貼耳親密", "따뜻하고 친밀한 톤","Cálido e Íntimo", "Quente e Íntimo",    "Chaud & Intime", "Warm & Nah",    "Hangat & Intim" },
        { "Dense & Driven",           "饱满摇滚力量", "飽滿搖滾力量", "두껍고 힘있는 록", "Denso y Potente",  "Denso e Forte",      "Dense & Puissant","Dicht & Kräftig","Tebal & Kuat" },
        { "Speech Focus",             "清晰口播杂谈", "清晰口播雜談", "또렷한 토크·방송", "Voz Hablada Clara","Fala Nítida",        "Voix Parlée",    "Sprach-Fokus",  "Fokus Bicara" },
        { "Wide Ballad",              "宽广抒情大厅", "寬廣抒情大廳", "넓게 울리는 발라드","Balada Amplia",   "Balada Ampla",       "Grande Ballade", "Weite Ballade", "Balada Luas" },

        // --- メイン画面ヒーロー・SYNCROOM・ライブ演出 ---
        { "Dark",            "暗黑录音棚","暗黑錄音室","스튜디오블랙","Estudio",  "Estúdio",   "Studio",    "Studio",   "Studio" },
        { "Spring",          "春·樱花",  "春·櫻花",  "봄·벚꽃",  "Primavera", "Primavera", "Printemps", "Frühling", "Semi" },
        { "Summer",          "夏·碧海",  "夏·碧海",  "여름·바다","Verano",    "Verão",     "Été",       "Sommer",   "Panas" },
        { "Autumn",          "秋·红叶",  "秋·紅葉",  "가을·단풍","Otoño",     "Outono",    "Automne",   "Herbst",   "Gugur" },
        { "Winter",          "冬·初雪",  "冬·初雪",  "겨울·설경","Invierno",  "Inverno",   "Hiver",     "Winter",   "Dingin" },
        { "Vocal",           "演唱",     "演唱",     "보컬",     "Voz",       "Vocal",     "Chant",     "Gesang",   "Vokal" },
        { "Harmony",         "和声",     "和聲",     "하모니",   "Armonía",   "Harmonia",  "Harmonie",  "Harmonie", "Harmoni" },
        { "Auto Setup",      "智能调音", "智慧調音", "자동 세팅","Auto Ajuste","Auto Ajuste","Auto-Réglage","Auto-Setup","Auto Setel" },
        { "Text/CUD▼",       "大字/色弱▼","大字/色弱▼","큰글씨/색약▼","Texto/CUD▼","Texto/CUD▼","Texte/CUD▼","Text/CUD▼","Teks/CUD▼" },
        { "PRESET BROWSER",  "三轴音色库","三軸音色庫","프리셋 브라우저","EXPLORADOR","NAVEGADOR","PRÉRÉGLAGES","PRESETS","DAFTAR PRESET" },
        { "All Presets (88) ▼","全部预设 (88) ▼","全部預設 (88) ▼","전체 프리셋 (88) ▼","88 Presets ▼","88 Presets ▼","88 Presets ▼","88 Presets ▼","88 Preset ▼" },
        { "All Presets (87) ▼","全部预设 (87) ▼","全部預設 (87) ▼","전체 프리셋 (87) ▼","87 Presets ▼","87 Presets ▼","87 Presets ▼","87 Presets ▼","87 Preset ▼" },
        { "10 Mix Glue & OBS","10 伴奏贴合&防爆","10 伴奏貼合&防爆","10 반주밀착&OBS","10 Mezcla & OBS","10 Mix & OBS","10 Mix & OBS","10 Mix-Glue & OBS","10 Mix & OBS" },
        { "01 Rock Core",    "01 疾速摇滚","01 疾速搖滾","01 질주 록","01 Rock Puro","01 Rock Puro","01 Rock Pur","01 Rock-Kern","01 Rock Inti" },
        { "Single-Core Rock","穿透吉他墙","穿透吉他牆","선명한 록 보컬","Voz rock frontal","Rock frontal","Voix rock directe","Direkter Rock","Vokal rock tajam" },
        { "02 Close Acoustic","02 近距弹唱","02 近距彈唱","02 어쿠스틱","02 Acústico","02 Acústico","02 Acoustique","02 Akustik","02 Akustik" },
        { "30cm Acoustic",   "木吉他呼吸感","木吉他呼吸感","눈앞 30cm 라이브","Acústico 30cm","Acústico 30cm","Acoustique 30cm","30cm Akustik","Akustik 30cm" },
        { "03 Crystal Ballad","03 透明抒情","03 透明抒情","03 투명 발라드","03 Balada Cristal","03 Balada Cristal","03 Ballade Cristal","03 Kristall-Ballade","03 Balada Kristal" },
        { "Whisper & Hall",  "气息与大厅混响","氣息與大廳殘響","숨소리·홀 여운","Susurro y Hall","Sussurro & Hall","Souffle & Hall","Hauch & Saal","Napas & Hall" },
        { "04 Mellow Stream","04 温柔歌回","04 溫柔歌回","04 부드러운 방송","04 Stream Suave","04 Live Suave","04 Stream Doux","04 Sanfter Stream","04 Siaran Lembut" },
        { "Zero-Harsh Velvet","高音不刺耳","高音不刺耳","고음 자극 제로","Terciopelo suave","Veludo sem brilho duro","Velours sans dureté","Samtig ohne Härte","Lembut tanpa tajam" },
        { "05 Summer Harmony","05 夏空和声","05 夏空和聲","05 청량+화음","05 Armonía Alta","05 Harmonia Clara","05 Harmonie Claire","05 Sommer-Chor","05 Harmoni Cerah" },
        { "High + 3rd Harm", "高音通透+三度","高音通透+三度","시원한 고음+3도","Agudos + 3ª arm.","Agudos + 3ª harm.","Aigus + tierce","Höhen + Terz","Nada tinggi + 3rd" },
        { "★ Special BN",    "★特别 BN模式","★特別 BN模式","★특별 BN모드","★ Modo BN Esp.","★ Modo BN Esp.","★ Mode BN Spéc.","★ Spezial-BN","★ Mode BN Khusus" },
        { "Winter Climax BN","冬日抒情爆发","冬日抒情爆發","겨울 발라드 클라이맥스","Balada invierno","Balada inverno","Ballade d'hiver","Winter-Ballade","Balada Musim Dingin" },
        { "HARMONY & PITCH KEY","歌曲调号·和声","歌曲調號·和聲","곡 키·화음 스케일","TONALIDAD Y CORO","TOM & HARMONIA","TONALITÉ & CHŒUR","TONART & HARMONIE","NADA & HARMONI" },
        { "Chromatic ▼",     "半音阶 ▼", "半音階 ▼", "반음계 ▼",  "Cromático ▼","Cromático ▼","Chromatique ▼","Chromatisch ▼","Kromatik ▼" },
        { "CLEAN",           "纯净降噪", "純淨降噪", "클린 정화", "LIMPIEZA",  "LIMPEZA",   "NETTOYAGE", "REINIGUNG", "PEMBERSIH" },
        { "Noise Learn",     "噪声采样", "噪聲採樣", "노이즈 학습","Captar Ruido","Medir Ruído","Calibrer","Rauschen lernen","Ukur Bising" },
        { "Room Noise Cut",  "环境底噪净化","環境底噪淨化","환경 잡음 정화","Corte ruido sala","Corte de ruído","Coupe-bruit salle","Raumrauschen-Cut","Potong bising ruang" },
        { "CLARITY",         "人声通透", "人聲通透", "보컬 선명도","CLARIDAD", "CLAREZA",   "CLARTÉ",    "KLARHEIT",  "KEJERNIHAN" },
        { "3.4kHz FOCUS",    "3.4kHz穿透","3.4kHz穿透","3.4kHz 선명","FOCO 3.4kHz","FOCO 3.4kHz","FOCUS 3.4kHz","3.4kHz FOKUS","FOKUS 3.4kHz" },
        { "Front Presence",  "最前排聚焦","最前排聚焦","최전열 포커스","Presencia frontal","Presença frontal","Présence avant","Front-Präsenz","Fokus vokal depan" },
        { "VOICE TONE",      "音色冷暖", "音色冷暖", "음색 밸런스","TONO DE VOZ","TIMBRE VOCAL","TIMBRE VOIX","STIMMFARBE","WARNA SUARA" },
        { "COOL / WARM",     "冷暖平衡", "冷暖平衡", "쿨 / 웜 균형","FRÍO / CÁLIDO","FRIO / QUENTE","FROID / CHAUD","KÜHL / WARM","SEJUK / HANGAT" },
        { "◀ Crystal Air",   "◀ 透明空气感","◀ 透明空氣感","◀ 투명 에어","◀ Aire Cristal","◀ Ar Cristal","◀ Air Cristallin","◀ Kristall-Luft","◀ Udara Jernih" },
        { "Tube Velvet ▶",   "电子管丝绒 ▶","真空管絲絨 ▶","진공관 벨벳 ▶","Terciopelo ▶","Veludo Valv. ▶","Velours Lampe ▶","Röhrensamt ▶","Beludru Tabung ▶" },
        { "COOL",            "清透",     "清透",     "쿨·투명",  "FRÍO",      "FRIO",      "FROID",     "KÜHL",      "SEJUK" },
        { "WARM",            "温暖",     "溫暖",     "따뜻함",   "CÁLIDO",    "QUENTE",    "CHAUD",     "WARM",      "HANGAT" },
        { "3D SPACE",        "空间混响", "空間混響", "3D 공간 잔향","ESPACIO 3D","ESPAÇO 3D", "ESPACE 3D", "3D-RAUM",   "RUANG 3D" },
        { "VOCAL POCKET",    "立体余韵", "立體餘韻", "입체 여운", "BOLSILLO VOZ","ENCAIXE VOZ","ESPACE VOCAL","VOKAL-RAUM","RUANG VOKAL" },
        { "Hall ",           "大厅 ",    "大廳 ",    "홀 ",      "Hall ",     "Hall ",     "Hall ",     "Saal ",     "Hall " },
        { "Plate ",          "板式 ",    "板式 ",    "플레이트 ","Placa ",    "Placa ",    "Plaque ",   "Platte ",   "Pelat " },
        { "Room ",           "房间 ",    "房間 ",    "룸 ",      "Sala ",     "Sala ",     "Pièce ",    "Raum ",     "Ruang " },
        { "50/58ms Bloom",   "50/58ms绽放","50/58ms綻放","50/58ms 개화","50/58ms Flor","50/58ms Bloom","50/58ms Éclat","50/58ms Blüte","50/58ms Mekar" },
        { "Auto Ducking",    "尾音闪避混响","尾音閃避殘響","끝음 더킹","Auto Ducking","Auto Ducking","Auto-Ducking","Auto-Ducking","Auto Ducking" },
        { "MASTER LEVEL",    "主输出音量","主輸出音量","마스터 음량","NIVEL MÁSTER","NÍVEL MASTER","NIVEAU MASTER","MASTER-PEGEL","LEVEL MASTER" },
        { "STUDIO FADER",    "最终推子", "最終推桿", "최종 페이더","FADER ESTUDIO","FADER ESTÚDIO","FADER STUDIO","STUDIO-FADER","FADER STUDIO" },
        { "SMOOTH RETURN",   "平滑复位", "平滑復位", "부드러운 복귀","RETORNO SUAVE","RETORNO SUAVE","RETOUR DOUX","SANFTER RÜCKLAUF","KEMBALI HALUS" },
        { "Smooth Return (L2 Ready)","平滑恢复原音 (支持L2)","平滑恢復原音 (支援L2)","효과 부드럽게 복귀 (L2)","Retorno suave (L2)","Retorno suave (L2)","Retour doux (L2)","Sanft zurück (L2)","Kembali halus (L2)" },
        { "TOUCH EXPRESS",   "触控试奏条","觸控試奏條","터치 연주 바","BARRA EXPRESIÓN","BARRA EXPRESSÃO","BARRE EXPRESS.","TOUCH-EXPRESSION","BAR EKSPRESI" },
        { "Drag Here to Express FX","左右拖动实时演奏效果","左右拖動即時演奏效果","드래그하여 실시간 효과 연주","Arrastra para expresar FX","Arraste para tocar FX","Glisser pour jouer l'effet","Ziehen für Live-FX","Geser untuk efek live" },
        { "◀ PREV FX",       "◀ 上一效果","◀ 上一效果","◀ 이전 효과","◀ EFECTO ANT.","◀ EFEITO ANT.","◀ EFFET PRÉC.","◀ VORH. FX","◀ EFEK SEBELUM" },
        { "NEXT FX ▶",       "下一效果 ▶","下一效果 ▶","다음 효과 ▶","SIG. EFECTO ▶","PRÓX. EFEITO ▶","EFFET SUIV. ▶","NÄCHST. FX ▶","EFEK LANJUT ▶" },
        { "OUTPUT VOLUME",   "输出音量", "輸出音量", "출력 음량","VOLUMEN SALIDA","VOLUME SAÍDA","VOLUME SORTIE","AUSGANGSPEGEL","VOLUME OUTPUT" },
        { "VOCAL WAH",       "人声哇音 · WAH","人聲哇音 · WAH","보컬 와우 · WAH","VOCAL WAH","VOCAL WAH","WAH VOCAL","VOKAL-WAH","WAH VOKAL" },
        { "Click to audition Vocal Wah, or drag the right Touch Bar to sweep live","点击试听人声哇音，或拖动右侧触控条实时扫频演奏","點擊試聽人聲哇音，或拖動右側觸控條即時掃頻演奏","클릭하여 와우 시연 ON/OFF · 오른쪽 바를 드래그해 실시간 연주","Clic para probar Vocal Wah o arrastra la barra derecha en vivo","Clique para ouvir o Wah ou arraste a barra direita ao vivo","Cliquez pour tester le Wah ou glissez la barre droite en direct","Klicken für Wah-Test oder rechte Leiste live ziehen","Klik untuk coba Wah atau geser bar kanan secara langsung" },
        { "Chorus+",         "副歌增强", "副歌增強", "후렴 부스트","Estribillo+","Refrão+",   "Refrain+",  "Refrain+",  "Reff+" },
        { "Ambient",         "氛围残响", "氛圍殘響", "앰비언트", "Ambiente",  "Ambiente",  "Ambiance",  "Ambiente",  "Ambien" },
        { "Stutter",         "切片回声", "切片回音", "스터터 딜레이","Stutter",  "Stutter",   "Stutter",   "Stutter",   "Stutter" },
        { "PingPong",        "乒乓回声", "乒乓回音", "핑퐁 딜레이","PingPong",  "PingPong",  "PingPong",  "PingPong",  "PingPong" },
        { "Ping-Pong",       "乒乓回声", "乒乓回音", "핑퐁 딜레이","Ping-Pong", "Ping-Pong", "Ping-Pong", "Ping-Pong", "Ping-Pong" },
        { "NOISE CUT",       "纯净降噪", "純淨降噪", "노이즈 컷","CORTE RUIDO","CORTE RUÍDO","COUPE-BRUIT","RAUSCHFILTER","POTONG BISING" },
        { "VOCAL CLARITY",   "人声通透度","人聲通透度","보컬 선명도","CLARIDAD VOZ","CLAREZA VOZ","CLARTÉ VOIX","STIMMENKLARHEIT","KEJERNIHAN VOKAL" },
        { "SPACE REVERB",    "空间混响 · SPACE","空間混響 · SPACE","공간 리버브 · SPACE","REVERB ESPACIAL","REVERB ESPACIAL","RÉVERBE","RAUMHALL","REVERB RUANG" },
        { "🎨 Theme / View ▼","🎨 背景·四季 ▼","🎨 背景·四季 ▼","🎨 배경·사계절 ▼","🎨 Tema / Fondo ▼","🎨 Tema / Fundo ▼","🎨 Thème ▼","🎨 Thema ▼","🎨 Tema ▼" },
        { "🌸 Pastel / Theme▼","🌸 草莓粉·四季▼","🌸 草莓粉·四季▼","🌸 파스텔·사계▼","🌸 Pastel / Tema▼","🌸 Pastel / Tema▼","🌸 Pastel ▼","🌸 Pastell ▼","🌸 Pastel ▼" },
        { "🌙 Berry / Theme▼","🌙 夜莓·四季▼", "🌙 夜莓·四季▼", "🌙 밤카페·사계▼","🌙 Noche / Tema▼", "🌙 Noite / Tema▼", "🌙 Nuit ▼",  "🌙 Nacht ▼",  "🌙 Malam ▼" },
        { "↺ FX RESET",      "↺ 效果归零",   "↺ 效果歸零",   "↺ 효과 리셋",  "↺ RESET FX",     "↺ RESET FX",     "↺ RÉINIT FX","↺ FX-RESET", "↺ RESET FX" },
        { "Click to Reset Live FX","点击将演出效果恢复至0%","點擊將演出效果恢復至0%","클릭하여 라이브 효과를 0%로 초기화","Clic para reiniciar FX a 0%","Clique para zerar FX","Clic pour remettre à 0%","Klick für 0% Reset","Klik untuk reset 0%" },
        { "LIVE EXPRESS",    "触控表现条",   "觸控表現條",   "터치 표현 바", "EXPRESIÓN VIVO", "EXPRESSÃO LIVE", "EXPRESSION", "LIVE-REGLER","BAR EKSPRESI" },
        { "Drag Left / Right to Express","左右拖动实时增减效果","左右拖動即時增減效果","좌우 드래그로 실시간 효과 연주","Arrastra izq./der. en vivo","Arraste esq./dir. ao vivo","Glissez gauche/droite","Links/rechts ziehen","Geser kiri/kanan" },
        { "Smoothly swell space reverb tail during chorus endings with right Expression Bar","副歌尾音想拉长余韵时，拖动右侧表现条平滑增减空间混响","副歌尾音想拉長餘韻時，拖動右側表現條平滑增減空間殘響","후렴 끝 여운을 넓히고 싶을 때 오른쪽 표현 바로 잔향을 부드럽게 조절","Aumenta suavemente la cola de reverb en finales de estribillo","Aumente suavemente a cauda de reverb no fim do refrão","Amplifiez la réverbe en fin de refrain via la barre droite","Hallfahne am Refrain-Ende rechts sanft aufziehen","Perluas ekor reverb di akhir reff dengan bar kanan" },
        { "HARMONY BLEND",   "和声混合量",   "和聲混合量",   "하모니 블렌드","MEZCLA ARMONÍA", "MIX HARMONIA",   "MIX HARMONIE","HARMONIE-MIX","MIX HARMONI" },
        { "Mic Mute",        "麦克风静音",   "麥克風靜音",   "마이크 음소거","Silenciar Mic",  "Mudo Microfone", "Micro Muet", "Mikro Stumm","Bisu Mikrofon" },
        { "INPUT MONITOR",   "输入电平监视", "輸入電平監視", "입력 레벨 감시","MONITOR ENTRADA","MONITOR ENTRADA","ENTRÉE MICRO","EINGANGSPEGEL","MONITOR INPUT" },
        { "SYNCROOM LIVE",   "SYNCROOM合奏","SYNCROOM合奏","SYNCROOM 합주","SYNCROOM VIVO","SYNCROOM LIVE","SYNCROOM LIVE","SYNCROOM LIVE","SYNCROOM LIVE" },
        { "SPECIAL BN MODE", "特别版 BN模式","特別版 BN模式","특별판 BN모드","MODO BN ESP.","MODO BN ESP.","MODE BN SPÉC.","SPEZIAL-BN","MODE BN KHUSUS" },
        { "REFERENCE MIX",   "大师参考混音","大師參考混音","레퍼런스 믹스","MIX REFERENCIA","MIX REFERÊNCIA","MIX RÉFÉRENCE","REFERENZ-MIX","MIX REFERENSI" },
        { "LIVE FX PADS",    "直播一键演出垫","直播一鍵演出墊","라이브 원터치 연출","PADS EFECTOS VIVO","PADS EFEITO LIVE","PADS EFFETS LIVE","LIVE-FX-PADS","PAD EFEK LIVE" },

        // --- 主要ノブ名（かんたん＆詳細共通） ---
        { "GATE",            "噪声门",   "噪聲門",   "게이트",   "PUERTA",    "GATE",      "PORTAIL",   "GATE",      "GATE" },
        { "LOW CUT",         "低切",     "低切",     "로우컷",   "CORTE BAJO","CORTE GRAVE","COUPE-BAS", "LOW-CUT",   "POTONG RENDAH" },
        { "MUD",             "去浑浊",   "去渾濁",   "먹먹함제거","ANTI-BARRO","ANTI-LAMA", "ANTI-BOUE", "MULM",      "ANTI-KERUH" },
        { "HARSH",           "去刺耳",   "去刺耳",   "치찰·쏘임","SUAVIZAR",  "SUAVIZAR",  "DOUCEUR",   "SCHÄRFE",   "ANTI-TAJAM" },
        { "DENOISE",         "智能降噪", "智慧降噪", "노이즈제거","REDUC.RUIDO","RED.RUÍDO","DÉBRUITEUR","ENTRAUSCHEN","HAPUS BISING" },
        { "PEAK",            "峰值压缩", "峰值壓縮", "피크압축", "COMP.PICO", "COMP.PICO", "COMP.CRÊTE","SPITZEN",   "KOMP.PUNCAK" },
        { "LEVELER",         "音量均衡", "音量均衡", "레벨러",   "NIVELADOR", "NIVELADOR", "NIVELEUR",  "LEVELER",   "PERATA SUARA" },
        { "ATTACK",          "起音速度", "起音速度", "어택",     "ATAQUE",    "ATAQUE",    "ATTAQUE",   "ATTACK",    "SERANG" },
        { "RELEASE",         "释放速度", "釋放速度", "릴리즈",   "LIBERACIÓN","RELEASE",   "RELÂCHE",   "RELEASE",   "LEPAS" },
        { "DE-ESS",          "去齿音",   "去齒音",   "디에서",   "DE-ESSER",  "DE-ESSER",  "DÉ-ESSEUR", "DE-ESSER",  "DE-ESSER" },
        { "PRESENCE",        "人声穿透", "人聲穿透", "존재감",   "PRESENCIA", "PRESENÇA",  "PRÉSENCE",  "PRÄSENZ",   "KEHADIRAN" },
        { "AIR",             "空气光泽", "空氣光澤", "공기감",   "AIRE",      "AR/BRILHO", "AIR",       "LUFT/GLANZ","UDARA/KILAU" },
        { "WARMTH",          "温暖饱和", "溫暖飽和", "따뜻함",   "CALIDEZ",   "CALOR",     "CHALEUR",   "WÄRME",     "HANGAT" },
        { "SUSTAIN",         "尾音延展", "尾音延展", "서스테인", "SOSTÉN",    "SUSTAIN",   "SOUTIEN",   "SUSTAIN",   "PANJANG NADA" },
        { "MAKEUP",          "增益补偿", "增益補償", "음량보정", "GANANCIA",  "GANHO",     "GAIN SORTIE","MAKEUP",   "ANGKAT SUARA" },
        { "OUT VOL",         "最终音量", "最終音量", "최종음량", "VOL.FINAL", "VOL.FINAL", "VOL.FINAL", "ENDLAUTST.","VOL.AKHIR" },
        { "FX MIX",          "效果干湿", "效果乾濕", "이펙트량", "MEZCLA FX", "MIX FX",    "MIX FX",    "FX-MIX",    "CAMPUR FX" },
        { "WIDTH",           "立体宽广", "立體寬廣", "입체폭",   "ANCHURA",   "LARGURA",   "LARGEUR",   "BREITE",    "LEBAR STEREO" },
        { "DOUBLER",         "双重人声", "雙重人聲", "더블러",   "DOBLADOR",  "DOBRADOR",  "DOUBLEUR",  "DOUBLER",   "PENGGANDA" },
        { "ECHO",            "回声延迟", "回聲延遲", "에코",     "ECO",       "ECO",       "ÉCHO",      "ECHO",      "GEMA" },
        { "ROOM SIZE",       "空间大小", "空間大小", "공간크기", "TAMAÑO",    "TAM.SALA",  "TAILLE",    "RAUMGRÖSSE","UKURAN RUANG" },
        { "REVERB",          "混响量",   "混響量",   "리버브",   "REVERB",    "REVERB",    "RÉVERBE",   "HALL",      "REVERB" },

        // --- 左列「音のとおり道」8モジュール＆操作ボタン ---
        { "Signal path",     "声音信号通道","聲音訊號通道","신호 흐름(ON/OFF)","Ruta de señal","Fluxo de áudio","Chemin du son","Signalfluss","Jalur Suara" },
        { "Effects on/off",  "模块开关", "模組開關", "효과 ON/OFF","Efectos ON/OFF","Efeitos ON/OFF","Effets ON/OFF","Effekte AN/AUS","Efek ON/OFF" },
        { "All on",          "全部开启", "全部開啟", "모두 켜기","Todo ON",   "Tudo ON",   "Tout activer","Alle AN",  "Semua ON" },
        { "All off",         "全部关闭", "全部關閉", "모두 끄기","Todo OFF",  "Tudo OFF",  "Tout couper","Alle AUS",  "Semua OFF" },
        { "Compare",         "原声对比", "原聲對比", "원음비교", "Comparar",  "Comparar",  "Comparer",  "Vergleich", "Bandingkan" },
        { "One by one",      "单项聚焦", "單項聚焦", "하나씩보기","Uno a uno", "Um por um", "Un par un", "Einzeln",   "Satu per satu" },
        { "Clean",           "净化降噪", "淨化降噪", "노이즈정화","Limpieza",  "Limpeza",   "Nettoyage", "Reinigung", "Pembersih" },
        { "Clean up",        "净化降噪", "淨化降噪", "노이즈정화","Limpieza",  "Limpeza",   "Nettoyage", "Reinigung", "Pembersih" },
        { "Transform",       "音高与和声","音高與和聲","피치·하모니","Transformar","Transformar","Transformer","Umwandeln","Transformasi" },
        { "Shape",           "均衡塑形", "均衡塑形", "음색정돈", "Ecualizar", "Modelagem", "Égalisation","Form-EQ",  "Pembentuk EQ" },
        { "Level",           "动态压缩", "動態壓縮", "음량정렬", "Nivelación","Compressão","Niveau",    "Kompressor","Perata Level" },
        { "De-ess",          "齿音柔化", "齒音柔化", "치찰음억제","De-esser",  "De-esser",  "Dé-esseur", "De-Esser",  "Peredam Desis" },
        { "Dynamic",         "智能动EQ", "智慧動EQ", "다이내믹EQ","EQ Dinámico","EQ Dinâmico","EQ Dynamique","Dynamik-EQ","EQ Dinamis" },
        { "Tone",            "光泽倍音", "光澤倍音", "음색·배음","Tono/Brillo","Timbre",    "Timbre",    "Klangfarbe","Warna Suara" },
        { "Character",       "特殊声效", "特殊聲效", "캐릭터보이스","Efecto Voz","Efeito Voz","Effet Voix","Stimmeffekt","Efek Karakter" },
        { "Space",           "空间混响", "空間混響", "공간·리버브","Espacio",   "Espaço",    "Espace",    "Raum/Hall", "Ruang & Gema" },
        { "Removes noise and hiss",        "消除底噪与杂音",  "消除底噪與雜音",  "잡음과 히스 제거",     "Elimina ruido y siseo",   "Remove ruído e chiado",    "Supprime bruit et souffle", "Entfernt Rauschen",      "Hapus bising & desis" },
        { "Changes and harmonises the voice","修音·和声·变声", "修音·和聲·變聲", "음정보정·화음·변조",   "Afina y armoniza la voz", "Afina e harmoniza a voz",  "Accorde et harmonise",      "Pitch & Harmonie",       "Koreksi nada & harmoni" },
        { "Smooths harsh bands",           "消除浑浊与刺耳频段","消除渾濁與刺耳頻段","먹먹함·거친 대역 정돈","Suaviza bandas ásperas",  "Suaviza frequências duras","Adoucit les bandes dures",  "Glättet harte Frequenzen","Haluskan frekuensi tajam" },
        { "Evens out loud and quiet",      "平衡轻声与高音音量","平衡輕聲與高音音量","작은소리와 큰소리 정렬","Iguala volumen suave/alto","Nivela voz baixa e forte","Égalise voix douce et forte","Gleicht Lautstärke aus", "Ratakan volume suara" },
        { "Tames sibilance",               "柔化刺耳齿音",    "柔化刺耳齒音",    "날카로운 치찰음 억제", "Suaviza las eses (S/Sh)", "Suaviza sibilância (S)",   "Adoucit les sifflantes",    "Zähmt Zischlaute",       "Redam desis huruf S" },
        { "Shapes brightness and body",    "塑造明亮度与厚度","塑造明亮度與厚度","밝기와 두께감 형성",   "Moldea brillo y cuerpo",  "Modela brilho e corpo",    "Sculpte clarté et corps",   "Formt Glanz & Fülle",    "Bentuk kilau & tebal" },
        { "Robot, megaphone and more",     "电音·扩音器与特效","電音·擴音器與特效","로봇·메가폰 특수효과", "Robot, megáfono y más",   "Robô, megafone e mais",    "Robot, mégaphone et plus",  "Roboter, Megafon u.m.",  "Robot, megafon & efek" },
        { "Adds width and reverb",         "增添立体声与混响","增添立體聲與混響","공간감과 리버브 추가", "Añade amplitud y reverb", "Adiciona largura e reverb","Ajoute largeur et réverbe", "Fügt Breite & Hall hinzu","Tambah lebar & reverb" }
    };

    static const auto s_map = []()
    {
        std::unordered_map<std::string, const MultiEntry*> m;
        m.reserve (sizeof (kEntries) / sizeof (kEntries[0]) * 2);
        for (const auto& e : kEntries)
            m.emplace (e.enKey, &e);
        return m;
    }();
    return s_map;
}

// 追加5大DTM市場（イタリア語・ポーランド語・トルコ語・ベトナム語・タイ語）対訳テーブル
inline const std::unordered_map<std::string, const ExtEntry5*>& extTableByEn()
{
    static constexpr ExtEntry5 kExt[] =
    {
        { "🎛 Main",          "🎛 Principale", "🎛 Główny",      "🎛 Ana Ekran",  "🎛 Chính",       "🎛 หน้าหลัก" },
        { "Main",             "Principale",    "Główny",         "Ana Ekran",     "Chính",          "หน้าหลัก" },
        { "★ Easy",           "★ Facile",      "★ Prosty",       "★ Kolay",       "★ Dễ dùng",      "★ โหมดง่าย" },
        { "Easy",             "Facile",        "Prosty",         "Kolay",         "Dễ dùng",        "โหมดง่าย" },
        { "◀ Main",           "◀ Principale",  "◀ Główny",       "◀ Ana Ekran",   "◀ Chính",        "◀ หน้าหลัก" },
        { "🌸 Pastel",        "🌸 Pastello",   "🌸 Pastel",      "🌸 Pastel",     "🌸 Pastel",      "🌸 พาสเทล" },
        { "🎚 14-Knob",       "🎚 14 Manop.",  "🎚 14 Pokręteł", "🎚 14 Düğme",   "🎚 14 Núm",      "🎚 14 ปุ่มหมุน" },
        { "🔧 Detail",        "🔧 Dettagli",   "🔧 Szczegóły",   "🔧 Detay",      "🔧 Chi tiết",    "🔧 ละเอียด" },
        { "🔇MUTE",           "🔇MUTO",        "🔇WYCISZ",       "🔇SESSİZ",      "🔇TẮT TIẾNG",    "🔇ปิดเสียง" },
        { "⚡LITE",           "⚡LEGGERO",     "⚡LEKKI",        "⚡HAFİF",       "⚡SIÊU NHẸ",     "⚡โหมดเบา" },
        { "Vocal",            "Voce",          "Wokal",          "Vokal",         "Giọng hát",      "ร้องเพลง" },
        { "Acoustic",         "Acustico",      "Akustyczny",     "Akustik",       "Acoustic",       "อะคูสติก" },
        { "Harmony",          "Armonia",       "Harmonia",       "Armoni",        "Hòa âm",         "ประสานเสียง" },
        { "Compare",          "Confronta",     "Porównaj",       "Karşılaştır",   "So sánh",        "เทียบเสียง" },
        { "Auto Setup",       "Auto Setup",    "Auto-Strojenie", "Oto Ayar",      "Tự động chỉnh",  "ตั้งค่าอัตโนมัติ" },
        { "Text/CUD▼",        "Testo/CUD▼",    "Tekst/CUD▼",     "Yazı/CUD▼",     "Chữ to/CUD▼",    "ตัวใหญ่/CUD▼" },
        { "🎨 Theme / View ▼","🎨 Tema ▼",     "🎨 Motyw ▼",     "🎨 Tema ▼",     "🎨 Giao diện ▼", "🎨 ธีม/ฤดูกาล ▼" },
        { "PRESET BROWSER",   "LIBRERIA",      "PRESETY",        "PRESETLER",     "THƯ VIỆN MIX",   "คลังพรีเซ็ต" },
        { "All Presets (88) ▼","88 Preset ▼",  "88 Presetów ▼",  "88 Preset ▼",   "88 Preset ▼",    "พรีเซ็ต (88) ▼" },
        { "10 Mix Glue & OBS","10 Mix & OBS",  "10 Mix & OBS",   "10 Mix & OBS",  "10 Hòa nhạc&OBS","10 กลืนดนตรี&OBS" },
        { "01 Rock Core",     "01 Rock Puro",  "01 Rock Wokal",  "01 Rock Vokal", "01 Rock Mạnh",   "01 ร็อกคมชัด" },
        { "02 Close Acoustic","02 Acustico",   "02 Akustyk 30cm","02 Akustik",    "02 Acoustic Gần","02 อะคูสติกใกล้" },
        { "03 Crystal Ballad","03 Ballata",    "03 Ballada",     "03 Balad",      "03 Ballad Trong","03 บัลลาดใส" },
        { "04 Mellow Stream", "04 Live Morbido","04 Łagodny Live","04 Yumuşak Yayın","04 Live Êm Dịu","04 ไลฟ์นุ่มนวล" },
        { "05 Summer Harmony","05 Coro Chiaro","05 Jasna Harm.", "05 Parlak Armoni","05 Hòa Âm Cao", "05 ประสานเสียงใส" },
        { "★ Special BN",     "★ Modo BN",     "★ Tryb BN",      "★ Özel BN",     "★ Chế độ BN",    "★ โหมดพิเศษ BN" },
        { "HARMONY & PITCH KEY","TONALITÀ",    "TONACJA",        "TON & MAKAM",   "TONG & HÒA ÂM",  "คีย์เพลง·ประสาน" },
        { "Chromatic ▼",      "Cromatico ▼",   "Chromatyczna ▼", "Kromatik ▼",    "Bán âm ▼",       "โครมาติก ▼" },
        { "CLEAN",            "PULIZIA",       "OCZYSZCZANIE",   "TEMİZLİK",      "LỌC NHIỄU",      "ตัดเสียงรบกวน" },
        { "Noise Learn",      "Misura Rumore", "Ucz szumu",      "Gürültü Öğren", "Học nhiễu",      "จับเสียงรบกวน" },
        { "Room Noise Cut",   "Taglio rumore", "Redukcja szumu", "Ortam Gürültüsü","Khử ồn phòng",  "ลดเสียงรบกวนห้อง" },
        { "CLARITY",          "CHIAREZZA",     "KLAROWNOŚĆ",     "NETLİK",        "ĐỘ SÁNG RÕ",     "ความคมชัดเสียงร้อง" },
        { "Front Presence",   "Presenza voce", "Bliski wokal",   "Ön Plan Vokal", "Giọng nổi bật",  "เสียงร้องโดดเด่น" },
        { "VOICE TONE",       "TIMBRO VOCE",   "BARWA GŁOSU",    "SES TONU",      "SẮC THÁI GIỌNG", "โทนเสียงร้อง" },
        { "COOL",             "FRESCO",        "CHŁODNY",        "PARLAK",        "TRONG SÁNG",     "ใสกังวาน" },
        { "WARM",             "CALDO",         "CIEPŁY",         "SICAK",         "ẤM ÁP",          "อบอุ่นนุ่มลึก" },
        { "3D SPACE",         "SPAZIO 3D",     "PRZESTRZEŃ 3D",  "3D MEKAN",      "KHÔNG GIAN 3D",  "มิติก้องกังวาน 3D" },
        { "MASTER LEVEL",     "LIVELLO MASTER","POZIOM MASTER",  "ANA SES",       "ÂM LƯỢNG TỔNG",  "ระดับเสียงหลัก" },
        { "STUDIO FADER",     "FADER STUDIO",  "SUWAK MASTER",   "ANA FADER",     "FADER ĐẦU RA",   "เฟดเดอร์เอาต์พุต" },
        { "SPACE REVERB",     "RIVERBERO",     "POGŁOS SPACE",   "MEKAN REVERB",  "VANG KHÔNG GIAN","รีเวิร์บมิติกว้าง" },
        { "VOCAL WAH",        "VOCAL WAH",     "WOKAL WAH",      "VOKAL WAH",     "WAH GIỌNG HÁT",  "วาวเสียงร้อง" },
        { "HARMONY BLEND",    "MIX ARMONIA",   "MIKS HARMONII",  "ARMONİ KARIŞIM","ĐỘ DÀY HÒA ÂM",  "ผสมเสียงประสาน" },
        { "↺ FX RESET",       "↺ RESET FX",    "↺ RESET FX",     "↺ FX SIFIRLA",  "↺ ĐẶT LẠI FX",   "↺ รีเซ็ตเอฟเฟกต์" },
        { "LIVE EXPRESS",     "ESPRESSIONE",   "EKSPRESJA LIVE", "CANLI İFADE",   "THANH DIỄN CẢM", "แถบควบคุมสด" },
        { "Mic Mute",         "Muto Mic",      "Wycisz Mikr.",   "Mik. Sessiz",   "Tắt Mic",        "ปิดไมค์" },
        { "Chorus+",          "Ritornello+",   "Refren+",        "Nakarat+",      "Điệp khúc+",     "บูสต์ท่อนฮุก" },
        { "Ambient",          "Ambiente",      "Ambient",        "Ambiyans",      "Vang Mơ Màng",   "แอมเบียนต์" },
        { "Stutter",          "Stutter",       "Stutter",        "Stutter",       "Lặp Nhịp",       "ดีเลย์สับจังหวะ" },
        { "Ping-Pong",        "Ping-Pong",     "Ping-Pong",      "Ping-Pong",     "Ping-Pong",      "ปิงปองซ้ายขวา" },
        { "Preset Palette",   " Libreria 88 Preset","Paleta 88 Presetów","88 Preset Paleti","Bảng 88 Preset","คลังพรีเซ็ต 88 แบบ" },
        { "Ref MIX & Finish (16)","MIX Rif. & Stili (16)","MIX Ref. i Style (16)","Ref MIX & Stil (16)","MIX Mẫu & Hoàn thiện (16)","MIX อ้างอิง & สำเร็จรูป (16)" },
        { "01 Voice & Fix (20)","01 Voce & Fix (20)","01 Głos i Korekta (20)","01 Ses & Onarım (20)","01 Giọng & Sửa lỗi (20)","01 เนื้อเสียง & แก้ปัญหา (20)" },
        { "02 Mic & Room (20)","02 Mic & Stanza (20)","02 Mikrofon i Pokój (20)","02 Mik. & Oda (20)","02 Mic & Phòng (20)","02 ไมโครโฟน & ห้อง (20)" },
        { "03 Genre & Style (20)","03 Genere & Stile (20)","03 Gatunek i Styl (20)","03 Tür & Tarz (20)","03 Thể loại nhạc (20)","03 แนวเพลง & สไตล์ (20)" },
        { "04 Voice Changer (12)","04 Effetti Voce (12)","04 Zmieniacz Głosu (12)","04 Ses Değiştirici (12)","04 Đổi giọng & FX (12)","04 เปลี่ยนเสียง & เอฟเฟกต์ (12)" }
    };

    static const auto s_ext = []()
    {
        std::unordered_map<std::string, const ExtEntry5*> m;
        m.reserve (sizeof (kExt) / sizeof (kExt[0]) * 2);
        for (const auto& e : kExt)
            m.emplace (e.enKey, &e);
        return m;
    }();
    return s_ext;
}

inline juce::String translate (int langId, const char* jp, const char* en)
{
    if (langId <= (int) Ja)
        return juce::String::fromUTF8 (jp != nullptr ? jp : "");
    if (langId == (int) En || en == nullptr || en[0] == '\0')
        return juce::String::fromUTF8 (en != nullptr ? en : (jp != nullptr ? jp : ""));

    if (langId >= (int) It && langId <= (int) Th)
    {
        const auto& ext = extTableByEn();
        const auto it = ext.find (std::string (en));
        if (it != ext.end() && it->second != nullptr)
        {
            const auto& e = *it->second;
            const char* out = en;
            switch (langId)
            {
                case It: out = e.it; break;
                case Pl: out = e.pl; break;
                case Tr: out = e.tr; break;
                case Vi: out = e.vi; break;
                case Th: out = e.th; break;
                default: out = en;   break;
            }
            if (out != nullptr && out[0] != '\0')
                return juce::String::fromUTF8 (out);
        }
        return juce::String::fromUTF8 (en);
    }

    const auto& tbl = tableByEn();
    const auto it = tbl.find (std::string (en));
    if (it != tbl.end() && it->second != nullptr)
    {
        const auto& e = *it->second;
        const char* out = en;
        switch (langId)
        {
            case ZhHans: out = e.zhHans; break;
            case ZhHant: out = e.zhHant; break;
            case Ko:     out = e.ko;     break;
            case Es:     out = e.es;     break;
            case Pt:     out = e.pt;     break;
            case Fr:     out = e.fr;     break;
            case De:     out = e.de;     break;
            case Id:     out = e.id;     break;
            default:     out = en;       break;
        }
        if (out != nullptr && out[0] != '\0')
            return juce::String::fromUTF8 (out);
    }
    return juce::String::fromUTF8 (en);
}

// プラグイン前段（AG03・オーディオIF・バッファ設定起因）の入力信号異常メッセージ（世界15言語対応）
inline juce::String upstreamIssueMessage (int langId, int issueCode)
{
    if (issueCode <= 0 || issueCode > 3)
        return {};
    const int lid = juce::jlimit (0, (int) Count - 1, langId);
    static constexpr const char* kMsgs[Count][3] = {
        // 0: Ja
        {
            "⚠️ 入力機器側で音飛び(プツプツ)検知：プラグイン原因ではなく前段バッファ不足です（AG03/ASIOバッファを128〜256へ上げてください）",
            "⚠️ 入力機器側で電子ビープ音(ピピピ)検知：プラグイン前段（AG03/USBコントローラ等）から既に混入しています",
            "⚠️ 入力機器側で音割れ検知：インターフェース本体のGAINツマミを少し下げてください（プラグイン到達前に飽和中）"
        },
        // 1: En
        {
            "⚠️ Upstream audio dropout/crackle detected BEFORE plugin: Increase your audio interface/ASIO buffer size to 128-256 samples",
            "⚠️ Upstream electronic beep tone detected BEFORE plugin: Check your audio interface (e.g. AG03/USB controller) input",
            "⚠️ Upstream ADC hard clipping detected BEFORE plugin: Lower the hardware GAIN knob on your audio interface"
        },
        // 2: ZhHans
        {
            "⚠️ 检测到插件前端输入断音(噼啪声)：非插件故障，请将声卡/ASIO缓冲区调大至 128〜256",
            "⚠️ 检测到插件前端电子蜂鸣声(滴滴声)：信号在进入插件前已由声卡(如AG03/USB控制器)混入",
            "⚠️ 检测到插件前端硬件爆音：请调低声卡上的实体 GAIN 增益旋钮（进入插件前已削波）"
        },
        // 3: ZhHant
        {
            "⚠️ 偵測到外掛前端輸入斷音(劈啪聲)：非外掛問題，請將錄音介面/ASIO緩衝區調大至 128〜256",
            "⚠️ 偵測到外掛前端電子蜂鳴音(嗶嗶聲)：訊號在進入外掛前已由錄音介面(如AG03/USB)混入",
            "⚠️ 偵測到外掛前端硬體破音：請調低錄音介面本體的 GAIN 旋鈕（進入外掛前已飽和）"
        },
        // 4: Ko
        {
            "⚠️ 플러그인 이전 입력 끊김(푸츠푸츠) 감지: 플러그인 원인이 아닌 버퍼 부족입니다 (AG03/ASIO 버퍼를 128~256으로 올려주세요)",
            "⚠️ 플러그인 이전 전자 비프음(삐삐삐) 감지: 오디오 인터페이스(AG03/USB 컨트롤러 등)에서 이미 유입되고 있습니다",
            "⚠️ 플러그인 이전 입력 클리핑 감지: 오디오 인터페이스 본체의 GAIN 노브를 조금 낮춰주세요"
        },
        // 5: Es
        {
            "⚠️ Cortes de audio detectados ANTES del plugin: Aumenta el búfer ASIO/interfaz a 128-256 muestras",
            "⚠️ Pitido electrónico detectado ANTES del plugin: Revisa tu interfaz de audio (ej. AG03/USB)",
            "⚠️ Saturación de entrada detectada ANTES del plugin: Baja la ganancia física (GAIN) en tu interfaz"
        },
        // 6: Pt
        {
            "⚠️ Falhas/estalos detectados ANTES do plugin: Aumente o buffer ASIO/interface para 128-256 amostras",
            "⚠️ Bipe eletrônico detectado ANTES do plugin: Verifique sua interface de áudio (ex: AG03/USB)",
            "⚠️ Clipagem física detectada ANTES do plugin: Reduza o botão GAIN na sua interface de áudio"
        },
        // 7: Fr
        {
            "⚠️ Coupures audio détectées AVANT le plugin : Augmentez le buffer ASIO/interface à 128-256 échantillons",
            "⚠️ Bip électronique détecté AVANT le plugin : Vérifiez votre interface audio (ex. AG03/USB)",
            "⚠️ Saturation matérielle détectée AVANT le plugin : Baissez le bouton GAIN de votre interface"
        },
        // 8: De
        {
            "⚠️ Audio-Aussetzer VOR dem Plugin erkannt: Bitte ASIO-/Interface-Puffergröße auf 128–256 erhöhen",
            "⚠️ Elektronischer Piepton VOR dem Plugin erkannt: Bitte Audio-Interface (z.B. AG03/USB) prüfen",
            "⚠️ Hardware-Übersteuerung VOR dem Plugin erkannt: Bitte GAIN-Regler am Audio-Interface senken"
        },
        // 9: Id
        {
            "⚠️ Suara putus-putus terdeteksi SEBELUM plugin: Naikkan ukuran buffer ASIO/interface ke 128-256",
            "⚠️ Bunyi bip elektronik terdeteksi SEBELUM plugin: Periksa audio interface Anda (mis. AG03/USB)",
            "⚠️ Kliping input terdeteksi SEBELUM plugin: Kecilkan kenop GAIN fisik pada audio interface Anda"
        },
        // 10: It
        {
            "⚠️ Dropout audio rilevato PRIMA del plugin: Aumenta il buffer ASIO/scheda audio a 128-256 campioni",
            "⚠️ Bip elettronico rilevato PRIMA del plugin: Controlla la scheda audio (es. AG03/USB)",
            "⚠️ Clipping ingresso rilevato PRIMA del plugin: Abbassa la manopola GAIN sulla scheda audio"
        },
        // 11: Pl
        {
            "⚠️ Wykryto trzaski bufora PRZED wtyczką: Zwiększ bufor ASIO/interfejsu do 128-256 próbek",
            "⚠️ Wykryto sygnał pisku PRZED wtyczką: Sprawdź interfejs audio (np. AG03/USB)",
            "⚠️ Wykryto przesterowanie PRZED wtyczką: Zmniejsz pokrętło GAIN na interfejsie audio"
        },
        // 12: Tr
        {
            "⚠️ Eklenti ÖNCESİ ses kesilmesi algılandı: Ses kartı/ASIO arabellek boyutunu 128-256'ya yükseltin",
            "⚠️ Eklenti ÖNCESİ elektronik bip sesi algılandı: Ses kartınızı (örn. AG03/USB) kontrol edin",
            "⚠️ Eklenti ÖNCESİ giriş distorsiyonu: Ses kartı üzerindeki fiziksel GAIN düğmesini kısın"
        },
        // 13: Vi
        {
            "⚠️ Phát hiện tiếng nổ lụp bụp TRƯỚC plugin: Hãy tăng Buffer Size của soundcard/ASIO lên 128-256",
            "⚠️ Phát hiện tiếng bíp điện tử TRƯỚC plugin: Kiểm tra soundcard (VD: AG03/USB controller)",
            "⚠️ Phát hiện vỡ tiếng đầu vào TRƯỚC plugin: Hãy vặn nhỏ nút GAIN vật lý trên soundcard"
        },
        // 14: Th
        {
            "⚠️ ตรวจพบเสียงสะดุดก่อนเข้าปลั๊กอิน: โปรดเพิ่มขนาด Buffer ของซาวด์การ์ด/ASIO เป็น 128-256",
            "⚠️ ตรวจพบเสียงบี๊บอิเล็กทรอนิกส์ก่อนเข้าปลั๊กอิน: โปรดตรวจสอบซาวด์การ์ด (เช่น AG03/USB)",
            "⚠️ ตรวจพบเสียงแตกจากต้นทางก่อนเข้าปลั๊กอิน: โปรดลดปุ่ม GAIN บนซาวด์การ์ดของคุณลงเล็กน้อย"
        }
    };
    return juce::String::fromUTF8 (kMsgs[lid][issueCode - 1]);
}

// 左列「音のとおり道」8モジュール（0..7）のホバー解説（全15言語ネイティブ対応）
inline juce::String moduleHoverGuide (int langId, int modIdx, bool isCurrentlyOn)
{
    static constexpr const char* kGuides[Count][8] = {
        // 0: Ja (日本語)
        {
            "【1. おそうじ】エアコンの「サーッ」音・電源ハム・吹かれ・リップノイズを入口で除去します（OFFでノイズ除去を素通し）。",
            "【2. へんしん】ピッチ補正（自然/ケロケロ）・自動ハモリ重唱・ボイス変換・こぶしを制御します（OFFで音程変換を素通し）。",
            "【3. ととのえ】ローカット(20Hz〜)・こもり除去・キンキン抑制EQで声の濁りと耳刺さりを整えます（OFFで基本EQを素通し）。",
            "【4. 音量そろえ】2段コンプレッサー・20Hz〜20kHz手動対応スマートEQ・音量キープで小声とサビを揃えます（OFFで圧縮を素通し）。",
            "【5. サ行おさえ】耳に刺さる「サ・シ・ツ」の歯擦音（5〜9kHz）だけを滑らかに抑えます（OFFでディエッサーを素通し）。",
            "【6. 音色づくり】ヌケ感・キラキラ空気感・あたたかみ倍音・のび・Argon艶で声色を磨きます（OFFで音色付加を素通し）。",
            "【7. キャラ声】ロボ声・メガホン・ラジオ声・エモ質感・サビリフト演出を加えます（OFFで特殊演出を素通し）。",
            "【8. ひろがり】ダブラー・ステレオ幅・やまびこディレイ・空間リバーブで余韻を添えます（OFFで空間残響を完全ドライ化）。"
        },
        // 1: En (English)
        {
            "[1. Clean up] Removes room hiss, AC hum, plosive pops, and lip clicks at input (OFF bypasses all noise cleaning).",
            "[2. Transform] Controls pitch correction, 5-voice harmony, voice changer, and vocal ornaments (OFF bypasses pitch FX).",
            "[3. Shape] Sculpts full-range low-cut (from 20Hz), mud cut, and harshness smoothing EQ (OFF bypasses tonal shaping EQ).",
            "[4. Level] Evens out whispers and chorus belts with dual compressors & 20Hz-20kHz Smart/Manual EQ (OFF bypasses dynamics).",
            "[5. De-ess] Smoothly tames piercing 5-9 kHz 'S/Sh' sibilance only (OFF bypasses de-esser).",
            "[6. Tone] Shapes presence, air sheen, tube warmth, sustain, and Argon Velvet harmonic gloss (OFF bypasses tone color).",
            "[7. Character] Adds robot, megaphone, telephone/radio lo-fi, and chorus lift effects (OFF bypasses character FX).",
            "[8. Space] Adds stereo doubler, width, delay echo, and room/hall reverb (OFF makes vocal 100% dry)."
        },
        // 2: ZhHans (简体中文)
        {
            "【1. 净化降噪】在入口消除空调底噪、电流声、喷麦与口水音，并抑制开口底噪上浮（关闭则直通降噪模块）。",
            "【2. 音高与和声】控制自动修音、多声部智能和声与变声器（关闭则直通音高变换）。",
            "【3. 均衡塑形】通过20Hz起全频低切、去浑浊与去刺耳频段EQ净化人声轮廓（关闭则直通基础均衡）。",
            "【4. 动态压缩】双段压缩、20Hz-20kHz全频手动/智能EQ与自动推子平衡轻声与高音（关闭则直通压缩）。",
            "【5. 齿音柔化】精准抑制刺耳的5~9kHz齿音嘶声（关闭则直通去齿音）。",
            "【6. 光泽倍音】塑造穿透度、空气感、温暖胆味倍音、尾音延展与Argon丝绸光泽（关闭则直通染色）。",
            "【7. 特殊声效】添加电音机器人、扩音器电话音与副歌抬升特效（关闭则直通特效）。",
            "【8. 空间混响】增添双重人声、立体声宽度、回声与混响空间（关闭则变为纯干声）。"
        },
        // 3: ZhHant (繁體中文)
        {
            "【1. 淨化降噪】在入口消除冷氣底噪、電流聲、噴麥與唇齒雜音，並防止開口白噪音上浮（關閉則直通降噪模組）。",
            "【2. 音高與和聲】控制自動修音、多聲部智慧和聲與變聲器（關閉則直通音高變換）。",
            "【3. 均衡塑形】透過20Hz起全頻低切、去渾濁與去刺耳頻段EQ淨化人聲輪廓（關閉則直通基礎均衡）。",
            "【4. 動態壓縮】雙段壓縮、20Hz-20kHz全頻手動/智慧EQ與自動推桿平衡輕聲與副歌高音（關閉則直通壓縮）。",
            "【5. 齒音柔化】精準抑制刺耳的5~9kHz齒音嘶聲（關閉則直通去齒音）。",
            "【6. 光澤倍音】塑造穿透感、空氣感、溫暖真空管倍音、尾音延展與Argon絲綢光澤（關閉則直通染色）。",
            "【7. 特殊聲效】加入機器人電音、擴音器電話音與副歌抬升特效（關閉則直通特效）。",
            "【8. 空間混響】增添雙重人聲、立體聲寬度、回音與殘響空間（關閉則變為純乾聲）。"
        },
        // 4: Ko (한국어)
        {
            "【1. 노이즈정화】에어컨 잡음·전원 험·팝·립 노이즈 및 말 첫머리 화이트노이즈 부각을 입구에서 제거합니다 (끄면 바이패스).",
            "【2. 피치·하모니】오토튠 음정 보정·자동 화음·보이스 체인저를 제어합니다 (끄면 피치 변환 바이패스).",
            "【3. 음색정돈】20Hz부터 자유로운 로우컷·먹먹함 제거·거친 고역 정돈 EQ로 목소리를 다듬습니다 (끄면 기본 EQ 바이패스).",
            "【4. 음량정렬】2단 컴프레서·20Hz~20kHz 전대역 수동/자동 EQ·자동 라이더로 음량을 맞춥니다 (끄면 다이내믹 바이패스).",
            "【5. 치찰음억제】귀를 찌르는 5~9kHz 'ㅅ/ㅆ/ㅊ' 치찰음만 부드럽게 억제합니다 (끄면 디에서 바이패스).",
            "【6. 음색·배음】존재감·공기감·따뜻한 배음·서스테인·Argon 실크 윤기를 더합니다 (끄면 음색 착색 바이패스).",
            "【7. 캐릭터보이스】로봇 보이스·메가폰·라디오 질감·후렴 리프트 연출을 더합니다 (끄면 특수효과 바이패스).",
            "【8. 공간·리버브】더블러·스테레오 폭·에코·리버브 잔향을 더합니다 (끄면 완전 드라이 보컬)."
        },
        // 5: Es (Español)
        {
            "[1. Limpieza] Elimina siseo de sala, zumbido AC, golpes de aire y clics labiales (OFF omite la limpieza).",
            "[2. Transformar] Controla afinación vocal, armonía a 5 voces y cambiador de voz (OFF omite pitch/armonía).",
            "[3. Ecualizar] Recorta graves desde 20Hz, turbidez y asperezas con EQ de precisión (OFF omite el EQ base).",
            "[4. Nivelación] Iguala susurros y notas altas con doble compresor y EQ 20Hz-20kHz (OFF omite dinámica).",
            "[5. De-esser] Suaviza únicamente las eses estridentes de 5-9 kHz (OFF omite el de-esser).",
            "[6. Tono/Brillo] Añade presencia, aire, calidez valvular, sustain y brillo Argon (OFF omite color tonal).",
            "[7. Efecto Voz] Efectos de robot, megáfono, radio lo-fi y realce de estribillo (OFF omite efectos especiales).",
            "[8. Espacio] Añade doblador estéreo, amplitud, eco delay y reverb de sala (OFF deja la voz 100% seca)."
        },
        // 6: Pt (Português)
        {
            "[1. Limpeza] Remove chiado de sala, ruído AC, puffs de ar e cliques labiais na entrada (OFF desativa limpeza).",
            "[2. Transformar] Controla afinação vocal, harmonia de 5 vozes e modulador de voz (OFF desativa pitch/harmonia).",
            "[3. Modelagem] Ajusta corte de graves desde 20Hz, som abafado e aspereza com EQ limpo (OFF desativa EQ base).",
            "[4. Compressão] Nivela sussurros e refrões fortes com compressor duplo e EQ 20Hz-20kHz (OFF desativa dinâmica).",
            "[5. De-esser] Suaviza apenas a sibilância estridente de 5-9 kHz (OFF desativa o de-esser).",
            "[6. Timbre] Modela presença, brilho de ar, calor valvulado, sustain e brilho Argon (OFF desativa cor tonal).",
            "[7. Efeito Voz] Adiciona voz robótica, megafone, rádio lo-fi e impulso de refrão (OFF desativa efeitos).",
            "[8. Espaço] Adiciona dobra estéreo, largura, delay e reverb de sala/hall (OFF deixa a voz 100% seca)."
        },
        // 7: Fr (Français)
        {
            "[1. Nettoyage] Supprime souffle, bourdonnement, plosives et bruits de bouche à l'entrée (OFF contourne le nettoyage).",
            "[2. Transformer] Contrôle la correction de pitch, l'harmonie à 5 voix et le vocodeur (OFF contourne le pitch).",
            "[3. Égalisation] Ajuste coupe-bas dès 20Hz, fréquences sourdes et dureté avec l'EQ (OFF contourne l'EQ de forme).",
            "[4. Niveau] Égalise murmures et refrains puissants via double compresseur et EQ 20Hz-20kHz (OFF contourne la dynamique).",
            "[5. Dé-esseur] Adoucit uniquement les sifflantes agressives de 5-9 kHz (OFF contourne le dé-esseur).",
            "[6. Timbre] Sculpte présence, air, chaleur à lampe, sustain et éclat Argon (OFF contourne la coloration).",
            "[7. Effet Voix] Ajoute voix robot, mégaphone, radio lo-fi et boost de refrain (OFF contourne les effets spéciaux).",
            "[8. Espace] Ajoute doubleur stéréo, largeur, écho delay et réverbe (OFF rend la voix 100% sèche)."
        },
        // 8: De (Deutsch)
        {
            "[1. Reinigung] Entfernt Raumrauschen, Netzbrummen, Plosive und Mundklicks am Eingang (AUS umgeht Rauschfilter).",
            "[2. Umwandeln] Steuert Tonhöhenkorrektur, 5-stimmige Harmonie und Stimmwandler (AUS umgeht Pitch-Effekte).",
            "[3. Form-EQ] Formt Low-Cut ab 20Hz, Mulm-Absenkung und Härte-Glättung (AUS umgeht den Basis-EQ).",
            "[4. Kompressor] Gleicht Flüstern und Refrains mit Doppel-Kompressor & 20Hz-20kHz EQ aus (AUS umgeht Dynamik).",
            "[5. De-Esser] Zähmt gezielt scharfe 5-9 kHz Zischlaute (AUS umgeht den De-Esser).",
            "[6. Klangfarbe] Verleiht Präsenz, Luftglanz, Röhrenwärme, Sustain und Argon-Seidenglanz (AUS umgeht Klangfarbe).",
            "[7. Stimmeffekt] Fügt Roboter-, Megafon-, Radio-Lo-Fi- und Refrain-Lift-Effekte hinzu (AUS umgeht Spezialeffekte).",
            "[8. Raum/Hall] Fügt Stereo-Doppler, Breite, Echo-Delay und Raum-/Saal-Hall hinzu (AUS macht die Stimme 100% trocken)."
        },
        // 9: Id (Bahasa Indonesia)
        {
            "[1. Pembersih] Menghapus desis ruangan, dengung AC, letupan napas, dan bunyi bibir (OFF melewati pembersih bising).",
            "[2. Transformasi] Mengatur koreksi nada, harmoni 5 suara, dan pengubah suara (OFF melewati efek pitch/harmoni).",
            "[3. Pembentuk EQ] Merapikan low-cut mulai 20Hz, suara mendem, dan frekuensi tajam (OFF melewati EQ dasar).",
            "[4. Perata Level] Meratakan bisikan halus dan reff keras dengan kompresor ganda & EQ 20Hz-20kHz (OFF melewati dinamika).",
            "[5. Peredam Desis] Menghaluskan desis huruf 'S/Sh' tajam di 5-9 kHz saja (OFF melewati de-esser).",
            "[6. Warna Suara] Membentuk kejelasan, kilau udara, kehangatan tabung, sustain, dan kilau Argon (OFF melewati warna nada).",
            "[7. Efek Karakter] Menambah efek robot, megafon, radio lo-fi, dan angkatan reff (OFF melewati efek karakter).",
            "[8. Ruang & Gema] Menambah doubler stereo, lebar ruang, gema delay, dan reverb (OFF membuat vokal 100% kering)."
        },
        // 10: It (Italiano)
        {
            "[1. Pulizia] Rimuove fruscio ambientale, ronzio AC, plosive e click labiali in ingresso (OFF bypassa la pulizia).",
            "[2. Trasforma] Controlla intonazione vocale, armonia a 5 voci e voice changer (OFF bypassa pitch/armonia).",
            "[3. Equalizza] Modella filtro passa-alto da 20Hz, basse gonfie e asprezze (OFF bypassa l'EQ di forma).",
            "[4. Livello] Uniforma sussurri e ritornelli forti con doppio compressore ed EQ 20Hz-20kHz (OFF bypassa la dinamica).",
            "[5. De-esser] Addolcisce solo le sibilanti pungenti tra 5 e 9 kHz (OFF bypassa il de-esser).",
            "[6. Timbro] Scolpisce presenza, aria, calore valvolare, sustain e seta Argon (OFF bypassa la colorazione).",
            "[7. Effetti Voce] Aggiunge voce robot, megafono, radio lo-fi e spinta ritornello (OFF bypassa gli effetti).",
            "[8. Spazio] Aggiunge doubler stereo, ampiezza, eco delay e riverbero (OFF lascia la voce 100% asciutta)."
        },
        // 11: Pl (Polski)
        {
            "[1. Oczyszczanie] Usuwa szum tła, przydźwięk sieci, głoski wybuchowe i mlaskanie na wejściu (OFF omija czyszczenie).",
            "[2. Transformacja] Steruje korekcją intonacji, 5-głosową harmonią i zmieniaczem głosu (OFF omija efekty pitch).",
            "[3. Korekcja EQ] Kształtuje filtr dolnozaporowy od 20Hz, dudnienie i ostrość pasma (OFF omija korektor bazowy).",
            "[4. Wyrównanie] Wyrównuje szept i głośny refren podwójnym kompresorem oraz EQ 20Hz-20kHz (OFF omija dynamikę).",
            "[5. De-esser] Łagodzi wyłącznie ostre sybilanty 'S/Sz' w paśmie 5-9 kHz (OFF omija de-esser).",
            "[6. Barwa] Nadaje prezencję, powietrze, lampowe ciepło, sustain i jedwabisty połysk Argon (OFF omija barwę).",
            "[7. Efekt Głosu] Dodaje głos robota, megafon, radio lo-fi i podbicie refrenu (OFF omija efekty specjalne).",
            "[8. Przestrzeń] Dodaje doubler stereo, szerokość, echo delay i pogłos sali (OFF pozostawia wokal 100% suchy)."
        },
        // 12: Tr (Türkçe)
        {
            "[1. Temizlik] Oda tıslamasını, elektrik uğultusunu, patlamalı harfleri ve ağız seslerini temizler (OFF devre dışı bırakır).",
            "[2. Dönüştür] Ses치/entonasyon düzeltme, 5 sesli armoni ve ses değiştiriciyi yönetir (OFF pitch efektini atlar).",
            "[3. Şekillendir] 20Hz'den başlayan low-cut, boğukluk giderme ve sertlik yumuşatma EQ katı (OFF temel EQ'yu atlar).",
            "[4. Seviye] Fısıltı ve güçlü nakaratları çift kompresör ve 20Hz-20kHz EQ ile dengeler (OFF dinamiği atlar).",
            "[5. De-esser] Yalnızca kulak tırmalayan 5-9 kHz 'S/Ş' tıslamalarını yumuşatır (OFF de-esser'ı atlar).",
            "[6. Ses Tonu] Ön plan netlik, hava parlaklığı, lambalı sıcaklık ve Argon ipeksi parlaklık katar (OFF renk katını atlar).",
            "[7. Karakter FX] Robot, megafon, radyo lo-fi ve nakarat yükseltme efektleri ekler (OFF özel efektleri atlar).",
            "[8. Mekan/Reverb] Stereo دابlır, genişlik, eko gecikme ve salon reverbi ekler (OFF sesi %100 kuru bırakır)."
        },
        // 13: Vi (Tiếng Việt)
        {
            "[1. Lọc nhiễu] Khử tiếng xì phòng, ù điện, âm bật hơi và tiếng môi ngay đầu vào (TẮT để bỏ qua lọc nhiễu).",
            "[2. Biến đổi] Điều khiển chỉnh cao độ, hòa âm 5 bè và đổi giọng hát (TẮT để bỏ qua hiệu ứng cao độ).",
            "[3. Tạo hình EQ] Cắt trầm từ 20Hz, khử tiếng đục ồm và làm mượt dải chói gắt (TẮT để bỏ qua EQ cơ bản).",
            "[4. Cân bằng âm] Cân bằng tiếng thì thầm và điệp khúc lớn bằng компрессор kép & EQ 20Hz-20kHz (TẮT bỏ qua nén).",
            "[5. Khử âm gió] Chỉ làm dịu âm xuýt 'S/X' chói tai ở dải 5-9 kHz (TẮT để bỏ qua de-esser).",
            "[6. Sắc thái] Tạo độ sáng rõ, độ thoáng khí, độ ấm bóng đèn và ánh lụa Argon (TẮT để bỏ qua màu âm).",
            "[7. Giọng hiệu ứng] Thêm giọng robot, loa phóng thanh, radio cổ điển và nâng điệp khúc (TẮT bỏ qua hiệu ứng).",
            "[8. Không gian] Thêm nhân đôi giọng, mở rộng stereo, tiếng vọng delay và reverb (TẮT giữ giọng mộc 100%)."
        },
        // 14: Th (ไทย)
        {
            "[1. ตัดเสียงรบกวน] ขจัดเสียงซ่าในห้อง เสียงจี่ไฟ เสียงลมกระแทกไมค์ และเสียงริมฝีปากตั้งแต่ต้นทาง (ปิดเพื่อข้ามการลดนอยส์)",
            "[2. ปรับคีย์·ประสาน] ควบคุมการจูนเสียงร้อง ประสานเสียงอัตโนมัติ 5 แนว และเปลี่ยนโทนเสียง (ปิดเพื่อข้ามระบบพิทช์)",
            "[3. ปรับแต่ง EQ] ปรับโลว์คัตตั้งแต่ 20Hz ลดความอู้อี้ และลดความบาดหูด้วย EQ แม่นยำ (ปิดเพื่อข้าม EQ พื้นฐาน)",
            "[4. เกลี่ยความดัง] สมดุลเสียงกระซิบและท่อนฮุกทรงพลังด้วยคอมเพรสเซอร์คู่และ EQ 20Hz-20kHz (ปิดเพื่อข้ามไดนามิก)",
            "[5. ลดเสียงซิบ] ลดเฉพาะเสียง 'ซ/ส' ที่บาดหูในช่วง 5-9 kHz ให้นุ่มนวล (ปิดเพื่อข้าม De-esser)",
            "[6. โทนและประกาย] เติมความคมชัด ประกายอากาศ ความอุ่นหลอดสุญญากาศ และความเงางาม Argon (ปิดเพื่อข้ามสีสันเสียง)",
            "[7. เอฟเฟกต์เสียง] เพิ่มเสียงหุ่นยนต์ โทรโข่ง วิทยุวินเทจ และพลังยกท่อนฮุก (ปิดเพื่อข้ามเอฟเฟกต์พิเศษ)",
            "[8. มิติและรีเวิร์บ] เพิ่มดับเบิลเลอร์ ความกว้างสเตอริโอ ดีเลย์ และรีเวิร์บห้องโถง (ปิดเพื่อให้ได้เสียงร้องแห้ง 100%)"
        }
    };

    static constexpr const char* kBadgeOn[Count] = {
        "  [現在: ON — 右側の強調枠のツマミが効いています]",
        "  [NOW: ON — Highlighted knobs on the right are active]",
        "  [当前: 开启 — 右侧高亮框内的旋钮正在生效]",
        "  [目前: 開啟 — 右側高亮框內的旋鈕正在生效]",
        "  [현재: 켜짐 — 오른쪽 강조 테두리의 노브가 작동 중]",
        "  [AHORA: ON — Los controles resaltados a la derecha están activos]",
        "  [AGORA: ON — Os controles destacados à direita estão ativos]",
        "  [ÉTAT: ON — Les réglages encadrés à droite sont actifs]",
        "  [JETZT: EIN — Markierte Regler rechts sind aktiv]",
        "  [STATUS: ON — Kenop yang disorot di kanan sedang aktif]",
        "  [STATO: ON — Le manopole evidenziate a destra sono attive]",
        "  [STAN: WŁ. — Podświetlone pokrętła po prawej są aktywne]",
        "  [DURUM: AÇIK — Sağda vurgulanan düğmeler aktif]",
        "  [TRẠNG THÁI: BẬT — Các núm viền sáng bên phải đang hoạt động]",
        "  [สถานะ: เปิด — ปุ่มหมุนในกรอบสว่างทางขวาทำงานอยู่]"
    };
    static constexpr const char* kBadgeOff[Count] = {
        "  [現在: OFF — この区画は素通し（バイパス）中です]",
        "  [NOW: OFF — This stage is currently bypassed]",
        "  [当前: 关闭 — 此模块已直通旁路]",
        "  [目前: 關閉 — 此模組已直通旁路]",
        "  [현재: 꺼짐 — 이 구간은 바이패스(직결) 상태입니다]",
        "  [AHORA: OFF — Esta etapa está en bypass]",
        "  [AGORA: OFF — Este módulo está em bypass]",
        "  [ÉTAT: OFF — Cet étage est actuellement contourné]",
        "  [JETZT: AUS — Diese Stufe ist auf Bypass geschaltet]",
        "  [STATUS: OFF — Bagian ini sedang dilewati (bypass)]",
        "  [STATO: OFF — Questo modulo è attualmente in bypass]",
        "  [STAN: WYŁ. — Ten moduł jest obecnie pominięty (bypass)]",
        "  [DURUM: KAPALI — Bu kat şu anda devre dışı (bypass)]",
        "  [TRẠNG THÁI: TẮT — Khu vực này đang đi thẳng (bypass)]",
        "  [สถานะ: ปิด — ส่วนนี้กำลังส่งสัญญาณผ่านตรง (Bypass)]"
    };

    const int lid = juce::jlimit (0, (int) Count - 1, langId);
    const int idx = juce::jlimit (0, 7, modIdx);
    return juce::String::fromUTF8 (kGuides[lid][idx])
         + juce::String::fromUTF8 (isCurrentlyOn ? kBadgeOn[lid] : kBadgeOff[lid]);
}

}} // namespace gz::i18n
