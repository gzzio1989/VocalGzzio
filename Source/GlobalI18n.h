#pragma once
#include <juce_core/juce_core.h>
#include <unordered_map>
#include <string>

namespace gz { namespace i18n
{

//==============================================================================
// VocalGzzio v7.0.0 グローバル10言語ネイティブ翻訳エンジン
// 音楽制作・DTM・歌ってみた・配信が盛んな主要10言語をカバーし、
// 音声スレッドには一切触れず（ゼロ遅延・ゼロ音声干渉）、UI文字列のみ高速切替する。
//==============================================================================
enum LangId : int
{
    Ja     = 0, // 日本語
    En     = 1, // English
    ZhHans = 2, // 简体中文 (中国本土)
    ZhHant = 3, // 繁體中文 (台湾・香港)
    Ko     = 4, // 한국어 (韓国)
    Es     = 5, // Español (スペイン・中南米)
    Pt     = 6, // Português (ブラジル・ポルトガル)
    Fr     = 7, // Français (フランス・カナダ)
    De     = 8, // Deutsch (ドイツ・欧州DAW圏)
    Id     = 9, // Bahasa Indonesia (インドネシア・東南アジア配信圏)
    Count  = 10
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
        "Bahasa Indonesia"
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
        "🌐ID"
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

inline const std::unordered_map<std::string, const MultiEntry*>& tableByEn()
{
    // 主要画面タブ・ボタン・全ノブ・8モジュール・SYNCROOM・アクセシビリティの10言語対訳辞書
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
        { "⚡ Lite",         "⚡ 超轻量", "⚡ 超輕量", "⚡ 초경량", "⚡ Ligero",  "⚡ Leve",    "⚡ Léger",   "⚡ Leicht",  "⚡ Ringan" },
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
        { "Auto (10 s)",              "演唱自动 (10秒)","演唱自動 (10秒)","보컬 자동 (10초)","Auto (10 s)",     "Auto (10 s)",        "Auto (10 s)",    "Auto (10 s)",   "Auto (10 dtk)" },
        { "YOUR VOICE",               "人声核心调节", "人聲核心調節", "보컬 핵심 조절",  "TU VOZ",           "SUA VOZ",            "VOTRE VOIX",     "DEINE STIMME",  "SUARA ANDA" },
        { "Input",                    "输入音量",     "輸入音量",     "입력 음량",       "Entrada",          "Entrada",            "Entrée",         "Eingang",       "Input" },
        { "Output",                   "输出音量",     "輸出音量",     "출력 음량",       "Salida",           "Saída",              "Sortie",         "Ausgang",       "Output" },
        { "Reverb ON / OFF",          "混响 开 / 关", "混響 開 / 關", "리버브 켜기/끄기","Reverb ON / OFF",  "Reverb ON / OFF",    "Réverbe ON/OFF", "Hall AN / AUS", "Reverb ON / OFF" },
        { "Tuner",                    "调音表",       "調音表",       "튜너",            "Afinador",         "Afinador",           "Accordeur",      "Tuner",         "Tuner" },
        { "CHECK",                    "体检",         "體檢",         "점검",            "TEST",             "TESTE",              "TEST",           "CHECK",         "CEK" },
        { "Low latency",              "低延迟模式",   "低延遲模式",   "저지연 모드",     "Baja latencia",    "Baixa latência",     "Basse latence",  "Niedrige Latenz","Latensi rendah" },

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
        { "Adds width and reverb",         "增添立体声与混响","增添立體聲與混響","공간감과 리버브 추가", "Añade amplitud y reverb", "Adiciona largura e reverb","Ajoute largeur et réverbe", "Fügt Breite & Hall hinzu","Tambah lebar & reverb" },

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
        { "LIVE FX PADS",    "直播一键演出垫","直播一鍵演出墊","라이브 원터치 연출","PADS EFECTOS VIVO","PADS EFEITO LIVE","PADS EFFETS LIVE","LIVE-FX-PADS","PAD EFEK LIVE" }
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

inline juce::String translate (int langId, const char* jp, const char* en)
{
    if (langId <= (int) Ja)
        return juce::String::fromUTF8 (jp != nullptr ? jp : "");
    if (langId == (int) En || en == nullptr || en[0] == '\0')
        return juce::String::fromUTF8 (en != nullptr ? en : (jp != nullptr ? jp : ""));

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
    // 辞書未登録の長文ツールチップ等は国際共通の英語へ安全にフォールバック（文字化け・空文字ゼロ）
    return juce::String::fromUTF8 (en);
}

// 左列「音のとおり道」8モジュール（0..7: Souji/Henshin/Totonoe/Soroe/Sagyo/Neiro/Chara/Hirogari）のホバー解説（全10言語ネイティブ対応）
inline juce::String moduleHoverGuide (int langId, int modIdx, bool isCurrentlyOn)
{
    static constexpr const char* kGuides[Count][8] = {
        // 0: Ja (日本語)
        {
            "【1. おそうじ】エアコンの「サーッ」音・電源ハム・吹かれ・リップノイズを入口で除去します（OFFでノイズ除去を素通し）。",
            "【2. へんしん】ピッチ補正（自然/ケロケロ）・自動ハモリ重唱・ボイス変換・こぶしを制御します（OFFで音程変換を素通し）。",
            "【3. ととのえ】ローカット・こもり除去・キンキン抑制EQで声の濁りと耳刺さりを整えます（OFFで基本EQを素通し）。",
            "【4. 音量そろえ】2段コンプレッサー・動的スマートEQ・音量キープで小声とサビを揃えます（OFFで音量圧縮を素通し）。",
            "【5. サ行おさえ】耳に刺さる「サ・シ・ツ」の歯擦音（5〜9kHz）だけを滑らかに抑えます（OFFでディエッサーを素通し）。",
            "【6. 音色づくり】ヌケ感・キラキラ空気感・あたたかみ倍音・のび・Argon艶で声色を磨きます（OFFで音色付加を素通し）。",
            "【7. キャラ声】ロボ声・メガホン・ラジオ声・エモ質感・サビリフト演出を加えます（OFFで特殊演出を素通し）。",
            "【8. ひろがり】ダブラー・ステレオ幅・やまびこディレイ・空間リバーブで余韻を添えます（OFFで空間残響を完全ドライ化）。"
        },
        // 1: En (English)
        {
            "[1. Clean up] Removes room hiss, AC hum, plosive pops, and lip clicks at input (OFF bypasses all noise cleaning).",
            "[2. Transform] Controls pitch correction, 5-voice harmony, voice changer, and vocal ornaments (OFF bypasses pitch FX).",
            "[3. Shape] Sculpts low-cut, mud cut, and harshness smoothing EQ (OFF bypasses tonal shaping EQ).",
            "[4. Level] Evens out whispers and loud chorus belts with dual compressors, Smart EQ & rider (OFF bypasses dynamics).",
            "[5. De-ess] Smoothly tames piercing 5-9 kHz 'S/Sh' sibilance only (OFF bypasses de-esser).",
            "[6. Tone] Shapes presence, air sheen, tube warmth, sustain, and Argon Velvet harmonic gloss (OFF bypasses tone color).",
            "[7. Character] Adds robot, megaphone, telephone/radio lo-fi, and chorus lift effects (OFF bypasses character FX).",
            "[8. Space] Adds stereo doubler, width, delay echo, and room/hall reverb (OFF makes vocal 100% dry)."
        },
        // 2: ZhHans (简体中文)
        {
            "【1. 净化降噪】在入口消除空调底噪、电流声、喷麦与口水音（关闭则直通降噪模块）。",
            "【2. 音高与和声】控制自动修音、多声部智能和声与变声器（关闭则直通音高变换）。",
            "【3. 均衡塑形】通过低切、去浑浊与去刺耳频段EQ净化人声轮廓（关闭则直通基础均衡）。",
            "【4. 动态压缩】双段压缩、智能动态EQ与自动推子平衡轻声与高音（关闭则直通压缩）。",
            "【5. 齿音柔化】精准抑制刺耳的5~9kHz齿音嘶声（关闭则直通去齿音）。",
            "【6. 光泽倍音】塑造穿透度、空气感、温暖胆味倍音、尾音延展与Argon丝绸光泽（关闭则直通染色）。",
            "【7. 特殊声效】添加电音机器人、扩音器电话音与副歌抬升特效（关闭则直通特效）。",
            "【8. 空间混响】增添双重人声、立体声宽度、回声与混响空间（关闭则变为纯干声）。"
        },
        // 3: ZhHant (繁體中文)
        {
            "【1. 淨化降噪】在入口消除冷氣底噪、電流聲、噴麥與唇齒雜音（關閉則直通降噪模組）。",
            "【2. 音高與和聲】控制自動修音、多聲部智慧和聲與變聲器（關閉則直通音高變換）。",
            "【3. 均衡塑形】透過低切、去渾濁與去刺耳頻段EQ淨化人聲輪廓（關閉則直通基礎均衡）。",
            "【4. 動態壓縮】雙段壓縮、智慧動態EQ與自動推桿平衡輕聲與副歌高音（關閉則直通壓縮）。",
            "【5. 齒音柔化】精準抑制刺耳的5~9kHz齒音嘶聲（關閉則直通去齒音）。",
            "【6. 光澤倍音】塑造穿透感、空氣感、溫暖真空管倍音、尾音延展與Argon絲綢光澤（關閉則直通染色）。",
            "【7. 特殊聲效】加入機器人電音、擴音器電話音與副歌抬升特效（關閉則直通特效）。",
            "【8. 空間混響】增添雙重人聲、立體聲寬度、回音與殘響空間（關閉則變為純乾聲）。"
        },
        // 4: Ko (한국어)
        {
            "【1. 노이즈정화】에어컨 잡음·전원 험·팝 노이즈·립 노이즈를 입구에서 제거합니다 (끄면 노이즈 제거 바이패스).",
            "【2. 피치·하모니】오토튠 음정 보정·자동 화음·보이스 체인저를 제어합니다 (끄면 피치 변환 바이패스).",
            "【3. 음색정돈】로우컷·먹먹함 제거·거친 고역 정돈 EQ로 목소리를 다듬습니다 (끄면 기본 EQ 바이패스).",
            "【4. 음량정렬】2단 컴프레서·스마트 동적 EQ·자동 라이더로 속삭임과 고음을 맞춥니다 (끄면 다이내믹 바이패스).",
            "【5. 치찰음억제】귀를 찌르는 5~9kHz 'ㅅ/ㅆ/ㅊ' 치찰음만 부드럽게 억제합니다 (끄면 디에서 바이패스).",
            "【6. 음색·배음】존재감·공기감·따뜻한 배음·서스테인·Argon 실크 윤기를 더합니다 (끄면 음색 착색 바이패스).",
            "【7. 캐릭터보이스】로봇 보이스·메가폰·라디오 질감·후렴 리프트 연출을 더합니다 (끄면 특수효과 바이패스).",
            "【8. 공간·리버브】더블러·스테레오 폭·에코·리버브 잔향을 더합니다 (끄면 완전 드라이 보컬)."
        },
        // 5: Es (Español)
        {
            "[1. Limpieza] Elimina siseo de sala, zumbido AC, golpes de aire y clics labiales (OFF omite la limpieza).",
            "[2. Transformar] Controla afinación vocal, armonía a 5 voces y cambiador de voz (OFF omite pitch/armonía).",
            "[3. Ecualizar] Recorta graves, turbidez y asperezas con EQ de precisión (OFF omite el EQ base).",
            "[4. Nivelación] Iguala susurros y notas altas con doble compresor, Smart EQ y rider (OFF omite dinámica).",
            "[5. De-esser] Suaviza únicamente las eses estridentes de 5-9 kHz (OFF omite el de-esser).",
            "[6. Tono/Brillo] Añade presencia, aire, calidez valvular, sustain y brillo Argon (OFF omite color tonal).",
            "[7. Efecto Voz] Efectos de robot, megáfono, radio lo-fi y realce de estribillo (OFF omite efectos especiales).",
            "[8. Espacio] Añade doblador estéreo, amplitud, eco delay y reverb de sala (OFF deja la voz 100% seca)."
        },
        // 6: Pt (Português)
        {
            "[1. Limpeza] Remove chiado de sala, ruído AC, puffs de ar e cliques labiais na entrada (OFF desativa limpeza).",
            "[2. Transformar] Controla afinação vocal, harmonia de 5 vozes e modulador de voz (OFF desativa pitch/harmonia).",
            "[3. Modelagem] Ajusta corte de graves, som abafado e aspereza com EQ limpo (OFF desativa EQ base).",
            "[4. Compressão] Nivela sussurros e refrões fortes com compressor duplo, Smart EQ e rider (OFF desativa dinâmica).",
            "[5. De-esser] Suaviza apenas a sibilância estridente de 5-9 kHz (OFF desativa o de-esser).",
            "[6. Timbre] Modela presença, brilho de ar, calor valvulado, sustain e brilho Argon (OFF desativa cor tonal).",
            "[7. Efeito Voz] Adiciona voz robótica, megafone, rádio lo-fi e impulso de refrão (OFF desativa efeitos).",
            "[8. Espaço] Adiciona dobra estéreo, largura, delay e reverb de sala/hall (OFF deixa a voz 100% seca)."
        },
        // 7: Fr (Français)
        {
            "[1. Nettoyage] Supprime souffle, bourdonnement, plosives et bruits de bouche à l'entrée (OFF contourne le nettoyage).",
            "[2. Transformer] Contrôle la correction de pitch, l'harmonie à 5 voix et le vocodeur (OFF contourne le pitch).",
            "[3. Égalisation] Ajuste coupe-bas, fréquences sourdes et dureté avec l'EQ (OFF contourne l'EQ de forme).",
            "[4. Niveau] Égalise murmures et refrains puissants via double compresseur et Smart EQ (OFF contourne la dynamique).",
            "[5. Dé-esseur] Adoucit uniquement les sifflantes agressives de 5-9 kHz (OFF contourne le dé-esseur).",
            "[6. Timbre] Sculpte présence, air, chaleur à lampe, sustain et éclat Argon (OFF contourne la coloration).",
            "[7. Effet Voix] Ajoute voix robot, mégaphone, radio lo-fi et boost de refrain (OFF contourne les effets spéciaux).",
            "[8. Espace] Ajoute doubleur stéréo, largeur, écho delay et réverbe (OFF rend la voix 100% sèche)."
        },
        // 8: De (Deutsch)
        {
            "[1. Reinigung] Entfernt Raumrauschen, Netzbrummen, Plosive und Mundklicks am Eingang (AUS umgeht Rauschfilter).",
            "[2. Umwandeln] Steuert Tonhöhenkorrektur, 5-stimmige Harmonie und Stimmwandler (AUS umgeht Pitch-Effekte).",
            "[3. Form-EQ] Formt Low-Cut, Mulm-Absenkung und Härte-Glättung (AUS umgeht den Basis-EQ).",
            "[4. Kompressor] Gleicht Flüstern und laute Refrains mit Doppel-Kompressor & Smart-EQ aus (AUS umgeht Dynamik).",
            "[5. De-Esser] Zähmt gezielt scharfe 5-9 kHz Zischlaute (AUS umgeht den De-Esser).",
            "[6. Klangfarbe] Verleiht Präsenz, Luftglanz, Röhrenwärme, Sustain und Argon-Seidenglanz (AUS umgeht Klangfarbe).",
            "[7. Stimmeffekt] Fügt Roboter-, Megafon-, Radio-Lo-Fi- und Refrain-Lift-Effekte hinzu (AUS umgeht Spezialeffekte).",
            "[8. Raum/Hall] Fügt Stereo-Doppler, Breite, Echo-Delay und Raum-/Saal-Hall hinzu (AUS macht die Stimme 100% trocken)."
        },
        // 9: Id (Bahasa Indonesia)
        {
            "[1. Pembersih] Menghapus desis ruangan, dengung AC, letupan napas, dan bunyi bibir (OFF melewati pembersih bising).",
            "[2. Transformasi] Mengatur koreksi nada, harmoni 5 suara, dan pengubah suara (OFF melewati efek pitch/harmoni).",
            "[3. Pembentuk EQ] Merapikan low-cut, suara mendem, dan frekuensi tajam (OFF melewati EQ dasar).",
            "[4. Perata Level] Meratakan bisikan halus dan reff keras dengan kompresor ganda & Smart EQ (OFF melewati dinamika).",
            "[5. Peredam Desis] Menghaluskan desis huruf 'S/Sh' tajam di 5-9 kHz saja (OFF melewati de-esser).",
            "[6. Warna Suara] Membentuk kejelasan, kilau udara, kehangatan tabung, sustain, dan kilau Argon (OFF melewati warna nada).",
            "[7. Efek Karakter] Menambah efek robot, megafon, radio lo-fi, dan angkatan reff (OFF melewati efek karakter).",
            "[8. Ruang & Gema] Menambah doubler stereo, lebar ruang, gema delay, dan reverb (OFF membuat vokal 100% kering)."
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
        "  [STATUS: ON — Kenop yang disorot di kanan sedang aktif]"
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
        "  [STATUS: OFF — Bagian ini sedang dilewati (bypass)]"
    };

    const int lid = juce::jlimit (0, (int) Count - 1, langId);
    const int idx = juce::jlimit (0, 7, modIdx);
    return juce::String::fromUTF8 (kGuides[lid][idx])
         + juce::String::fromUTF8 (isCurrentlyOn ? kBadgeOn[lid] : kBadgeOff[lid]);
}

}} // namespace gz::i18n
