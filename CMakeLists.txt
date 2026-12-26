cmake_minimum_required(VERSION 3.22)

project(VocalGzzio VERSION 8.3.0 LANGUAGES C CXX)
# 8.3.0 (Real-World Pro-Stealth Vocal Clarity, Zero-Distortion DSP Overhaul, Flat Additive Startup & Customizable Controller Edition): 実機REAPER・生マイク徹底検証から洗い出した全12項目の根本品質を一つ一つ再設計・実測検証 — ①「バレないプロ仕様」歌うま補正＆自然音程補正刷新（ジェットフランジャー化していた語尾ビブラートを1本タップCatmull-Rom化・±11セント人間味デッドゾーン導入・無声子音スプライス凍結・地声常時歪み排除）、②SYNCROOM全ガードモード＆劣化修復(BrokenMicSafu)の音割れ・硬さ・カリカリ完全根治（Mode3 48倍歪み撤廃、Mode4 二重ブースト＆-8.9dB急落撤廃、Mode7 ピーク追従包絡＋3.5dB広ニー-3.5dBTP天井、劣化修復の1サンプル波形切刻み＆88%再帰コム撤廃）、③初期起動完全フラット（足し算方式）・全プリセットのリバーブ(0%)/立体ハロー(0%)/勝手ON廃止・画面/用途切替時の「つぶさない」無断上書き根絶、④「ノイズを測る」測定データのプリセット/A-B/通常リセット間での完全共有保持、⑤ノイズゲートに-6dBヒステリシス＋90msホールド実装（「抜けたり戻ったり」根絶）、⑥「AI学習」名称刷新＆8秒固定撤廃・歌いながらリアルタイム追従できる連続ライブAI学習、⑦ゆるふわ縦型フルーツジュースグラス＆ジュースサーバー復活、⑧軽量化モード時も30〜45FPSで滑らかに動くチューナー＆音量バー、⑨詳細画面トップバーへ「入出力:モノ/ステレオ」常設・3軸コンボ幅確保・歴代バージョン大文字16.5pxスクロール一覧刷新、⑩全13ボタン自由編集＆推奨3プリセット付きコントローラー割当画面(GamepadMapPanel)、⑪恒久品質ルール台帳(docs/USER_QUALITY_RULES.md)と自動品質ゲート統合。
# 8.2.2 (Zero-Crackle Waveform Continuity & Permanent Audio/Release Quality-Gate Edition): プロモーション動画および実機歌唱時の5〜6秒付近等で発生していた『バリバリ音・波形段差（音割れ）』の根本原因と、同種ミスの再発要因をプロジェクト構造レベルで徹底調査し抜本根治 — ①SyncroomBroadcastEngine（厳密256バイトL1常駐維持）の非平滑0/1ブール有声ゲート(isTrueVoiced / isPureSibilant等)による1サンプル最大-10.8dB瞬間ジャンプを撤廃し、連続平滑有声包絡(vBlend)＋全実数域で厳密単調増加(f'(u)>0)のアナログテープ・ソフトシグモイド接着(1/sqrt(1+0.24u^2))へ全面刷新、②MasteringProEngine 2次逆微分のテイラー展開係数誤差(|x|=1.2での±64.0スパイク原因)修正＆無条件安定1次ADAA統一、③BrokenMicSafuCanceller 無声子音保護境界の連続スルー化、④Mastering Prism Stage B 小音量FET境界(+4.5dB段差)のエルミート連続ランプ化＆CrushGuard/MicDist/VocalRideのブロック境界ゲインランプ補間化、⑤ベトナム語コンパクトピル表記最適化、⑥再発防止の恒久品質ゲート（実音声多音素ダイナミック波形による全88プリセット×全モード連続性CTest『dsp_v822_zero_crackle_continuity_audit』、ui_snapshot --process-wav 内蔵波形段差・クリップ遮断ゲート、リポジトリ管理下の音声0.1秒全区間監査＆版整合CTest『verify_audio_and_release_gate.py』＆公式動画生成パイプライン『build_promo_videos.py』、PluginEditor/検査群の単一バージョン情報源化）を統合。
# 8.2.1 (Cubase & DAW VST3 Rock-Solid Stability Edition): Cubase等での不定期クラッシュ・終了時異常・UIプチフリーズを引き起こす全7系統のスレッド競合＆ライフサイクル不具合を一括根治 — ①全12箇所のポップアップ吹き出し（CallOutBox）を VocalGzzioContent 子階層管理＋ EditorPopupLifecycleHook へ統一し、吹き出し（プリセットパレット・BGM録音・入出力・MIDI設定・ボイチェン等）を開いたままプラグイン画面を閉じたりトラックを削除した際の非同期 ModalComponentManager 遅延破棄 Use-After-Free（0xC0000005）を100%解消、②Cubase バックグラウンド自動保存（IComponent::getState）と UI スレッドの apvts.state（ValueTree）・A/Bスロット・配信出力文字列への非同期同時アクセス競合を stateTreeLock 排他保護で完全根治、③全 callAsync / FileChooser::launchAsync の生参照・生ポインタキャプチャを SafePointer / 生存トークン保護へ全面刷新、④Cubase ASIO-Guard 並列先読み稼働中の「初期化」やライブSE波形生成による音声スレッド競合（heyaRev / reverb / syncroomEngine / liveSeBufs）をロックフリー要求マスク＋SpinLock・二段階アトミック状態遷移で完全保護、⑤DLLアンロード時（Windows ローダーロック下）まで残存していた四季背景 static juce::Image の最終インスタンス消滅時解放＆ VocalGzzioEditor メンバ破棄順序（appProps 寿命保証）の修正、⑥Shimmer リバーブ RMS リミッタの shimN 境界クランプ統一＆音声スレッド duckGainBuf.resize 排除、⑦コントローラー未接続時に毎秒240回走っていた XInput/WinMM HID ポーリングを2秒間隔ディスカバリ＋非表示時スリープへ最適化（接続時は単一スロット直結20Hz即応維持）。
# 8.2.0 (Global 15-Language DTM Expansion, Speech-Onset Zero-Hiss Engine, Full-Range 20Hz-20kHz Manual EQ, Upstream Hardware Glitch Detector & High-Visibility Typography Edition): 実機フィードバック＆世界展開に向けた5大抜本改修 — ①ノイズ除去ON時の喋り始め「サフサフ／サーサー」ホワイトノイズ吹き出し＆歌唱中高域ヒス増幅(+9.3dB)を根絶する『発声立ち上がりゼロヒス保護（Onset Hiss Guard & 高域実SNR連動ダイナミックシェルフ：dnSilenceQuiet01瞬間解除ステップ廃止＋高域SNR連動Upward/Breath/Dolby-A/Silk制御＋5.2kHz動的ヒス吸収）』、②手動EQ（Manual Smart EQ）の80Hz/120Hz制限と強制低域除去を完全撤廃し『20 Hz〜20,000 Hz 全帯域・±15 dB ブースト/カット両対応パラメトリックEQ＋20 Hz完全フラットバイパス対応ローカット（EQグラフ上でのLC直接ドラッグ対応）』を実現、③プラグイン処理前の生入力信号を0.00ms読み取り専用監視しAG03等のバッファ不足音飛び（プツプツ）・電子ビープ混入（ピピピピ）・前段ADC飽和を自動判別して画面に原因案内を出す試験機能『外部入力機器トラブル検知モニター（UpstreamInputSignalMonitor）』、④世界のDTM・歌枠主要15言語（日/英/簡中/繁中/韓/西/葡/仏/独/尼＋伊/波/土/越/泰）ネイティブ対応＆プリセットパレット・かんたん・14ノブ・詳細画面の英語残り解消、⑤メイン画面および各カードの文字・数値サイズ比率を引き上げた高視認タイポグラフィ刷新。
# 8.1.1 (REAPER VST3 Editor Timer Startup Crash Emergency Fix): REAPER等でプラグイン画面を開いた直後の初回30Hz UIタイマー（VocalGzzioContent::timerCallback）にて未登録パラメータID "warmth"（正しくは "drive"）への getRawParameterValue()->load() が nullptr 参照（0xC0000005）を起こしASIOバッファ反復音とともに即クラッシュしていた致命的不具合を完全根治 — ①timerCallback全域をnull安全な safeRaw 参照へ統一＆ "drive" / "argon_velvet" / "argon_silk" 実パラメータへ正常結線、②Overview.cpp『03 声色トーン』および PresetDefs.h 内の全 "warmth" 参照を正規ID "drive" へ統一、③実デスクトップウィンドウ表示（addToDesktop + isShowing()==true）状態での全画面・全テーマ・全世代 timerCallback 連続駆動＋並列 processBlock 耐久監査テストを追加。
# 8.1.0 (SYNCROOM Abbey-Road Oke-Glue Tape Saturation & OBS/Multi-Track -3.5dBTP Safe-Headroom Edition): SYNCROOM合奏・REAPERハブ配信・OBS歌枠の2大実戦課題『カラオケ伴奏から声だけペタッと浮く問題』と『OBS/合奏ルーム多重加算時の0dBFS音割れ問題』を0.00msで同時解決 — ①追加遅延0サンプル（0.00ms）・構造体256バイトL1常駐維持『オケ馴染みアナログテープ接着（kGuardOkeGlueObsHeadroom = 7）』（-50dBFS無音凍結ゲート付・有声コアへの有理パデ・テープ偶数/3次ソフトサチュレーション接着＋240〜420Hz伴奏衝突トリム＋歌唱中0.56xアビーロード残響ダッキング＆>5.1kHzデジタルエッジ吸収により、お風呂場感ゼロのまま市販2mix伴奏の懐へ歌声を密着）、②4点エルミート4x True-Peak推定『OBS＆多人数SYNCROOM合算不割 -3.5dBTP セーフヘッドルーム天井』（カラオケBGMや他楽器パートと加算してもマスター赤点灯・音割れを起こさない配信安全設計）、③新リファレンスプリセット『MIX 10｜SYNCROOM オケ馴染みテープ接着＆OBS合算不割』（全88種プリセット・世界10言語完全対応）、④v8.0.0全画面オーバーホール基盤継承＆歴代全36世代タイムマシン（v1.0.0〜v8.1.0・12×3完全対称グリッド）搭載。
# 8.0.0 (Grand Studio Overhaul Edition — Honest Real-Time Metering, Full 5-Screen Unified Navigation, 1-Click Easy Scene Deck, Dirty-Rect Singing UI Optimization & Zero-AI Studio Hardware Craft): ソフトウェア全画面・全操作系・描画負荷を根底から総点検し全面改修 — ①無音時に偽のスペクトラムやL/Rメーター・-14LUFS/-10dBを表示していたAIデモ風演出を完全撤廃し、無音時は静謐な-∞待機・発声時のみ実測信号で駆動する『完全実測スタジオ計器（Honest Real-Time Metering）』、②『🎚14ノブ』画面を含む全5画面（🎛メイン / ★かんたん / 🌸ゆるふわ / 🎚14ノブ / 🔧詳細調整）の右上同一位置に常設した『真・統一5画面ナビゲーション＆消音常設ヘッダー』、③メイン画面上部の5連テーマボタン混雑を『🎨テーマ・四季▼』へ統合整理し、下部デッキからコントローラー未接続時のL2/R2・PS記号（□△○✕）や初期ワウ表示を一掃した『人間中心スタジオコンソール造形＆連続ライトパイプゲージ』、④『🌸ゆるふわ』昼画面の黒塗りHUDバーと右下サーバー被りを解消し苺ミルク＆ローズガラスで100%統一した『ゆるふわパティスリー完全調和』、⑤『★かんたん』画面の巨大スローガン空白をシニア・初心者でも1クリックで用途別音作りが完了する『6大ボーカルシーン直通デッキ（歌枠・弾き語り・SYNCROOM・歌ってみた・特別BN・雑談）』へ刷新、⑥詳細画面の左列ホバースポットライト見出し被り解消＆コンボ省略ゼロ化、⑦歌唱中のメイン画面再描画を全面141万画素から計器3領域のみの差分再描画（Dirty-Rect Scoped Repaint）へ刷新し軽量モード10Hz連動と合わせて描画CPU負荷を75%以上削減、⑧歴代全35世代タイムマシン（v1.0.0〜v8.0.0・5×7対称グリッド）搭載。
# 7.0.0 (True Ultra-Lite DSP, Yurufuwa Revival, Unified 5-Screen Nav, Hover Signal-Path Spotlight & Global 10-Language Edition): 実機ハンズオン検証＆グローバル展開に向けた10大刷新 — ①UI『⚡軽量』ボタンと音声スレッド超低負荷モード(dawLiveEcoMode)を完全直結し、ADAA超越関数50%削減キャッシュ＆遡り34.5MBバッファSIMD連続ブロック化と合わせてCPU負荷を劇的削減・ASIOスパイクを根絶する『真・超軽量DSP連動エンジン』、②WCAG高視認コントラストを満たす本格苺ミルク＆マスカルポーネ配色・フルーツジュース硝子ツマミ・丸文字・ジュースサーバー・メイン画面専用パステルカフェデッキを備え上部バー1クリックで行き来できる『🌸ゆるふわUI完全復活』、③全モダン画面の同位置に統一配置された『5画面ナビゲーションバー（🎛メイン / ★かんたん / 🌸ゆるふわ / 🎚14ノブ / 🔧詳細調整）』、④VST3(REAPER)＆単体起動版の全画面で絶対に隠れない『🔇ミュート（8ms無音咳払い消音）』常設、⑤詳細画面・左列『音のとおり道』にマウスをかざすと右側の対象ツマミ群をスポットライト強調しOFF時の素通し効果を平易に案内する『左列ホバー連動スポットライト＆自動タブ切替』、⑥Eco-GateのON/OFFや画面復帰・VST3再オープン時も過去世代の本物のUI・配色・ツマミ造形を完全維持する『歴代全34世代タイムマシンUI完全固定（v1.0.0〜v7.0.0）』、⑦ノブ内部のAI幾何学図形や偽EQバー・未接続時のL2/R2表記を一掃した『精密削り出しスタジオダイヤル＆人間中心デザイン』、⑧音楽制作主要10言語（日本語・英語・簡体字・繁体字・韓国語・スペイン語・ポルトガル語・フランス語・ドイツ語・インドネシア語）＆言語別CJK最適フォント自動選択による『グローバル10言語ネイティブ対応』。
# 6.9.0 (Startup Zero-Drift Consistency & Silky Anti-Shafu Denoise Edition): 実機利用における『ノイズカット時のシャフシャフ音』と『起動直後の音質劣化・起動ごとの音質差』を徹底検証し完全根治 — ①『無変調シルク・ノイズ純化エンジン』（高域ノイズ床vFloor3相対マージン＆ヒステリシス導入による定常ヒス誤開放チャタリングゼロ化＋0/1階段スイッチ廃止による連続SNR比例プロテクション＆滑らかホールド減衰＋ピッチ同期ハーモニック声抽出の安定ロック＆26ms非対称フェードイン＋無声抑圧区間での後段Breath/UpwardAir/AutoPrism残留ヒス再増幅遮断ガードにより、さ行子音を100%無傷で守りながらシャフシャフ変調音を根絶）、②『起動0秒音質ロック・一貫性エンジン』（距離ならしproxEvenerの部屋ノイズ誤学習遮断＆65ms初回発声プライミング＋未学習デノイザの非周期1フレーム0.12秒ファスト・フロア・ブートストラップ＆ウォーム床ヒント復元＋音量キープrideEnv2/歌い出しonsetSlowEnvの初回発声プライミング＋単体起動版savedAtMs厳密状態復元＆多ch自動モノラル耐スパイク追従により、無音起動・発声中起動・騒音起動のすべてでt=0.00秒目から0.10dB以内の一定音質を保証）、③★特別版BNモード・★かんたん1クリック直通・老眼大字(WCAG AAA)＆色弱CUD・SYNCROOM全ガードモード完全継承、④全87種プリセット＆歴代全33世代タイムマシン（v1.0.0〜v6.9.0・3×11完全対称グリッド）。
# 6.8.0 (SYNCROOM Soundproof-Booth Dynamic De-Boxer, Belt Harshness Silk Tamer & Mic-Distance Auto-Balancer Edition): SYNCROOM＆歌枠配信で急増する簡易防音室（だんぼっち・OTODASU・吸音ブース）＆サビ高音絶唱の3大課題を解決 — ①追加遅延0サンプル（0.00ms）『防音室・箱鳴り動的デボックス浄化』（580Hz Q=2.0 Chamberlin SVF狭帯域ボックス共鳴抽出＋245〜400Hz密閉こもり引き算により段ボール/樹脂ブース特有の鼻づまり箱鳴りを最大-7dB以上ピンポイント消去）、②普段のAメロ/トーク明瞭度は無傷のままサビ高音ベルティングで突出する外耳道共振（1.7〜5.1kHz、中心3.1kHz）のみを最大-8dB以上動的に丸め密閉ブースに5.1kHz+の開放エアーを添える『サビ高音ベルティング動的シルク鎮静（無音時ノイズ増幅0.00dB）』、③Aメロ近接ボワつきとサビのけぞり声痩せを0ms双方向補正する『マイク距離・近接ティルト自動バランサー』（全機能統合で厳密256バイトL1常駐・ヒープ確保0）、④★特別版BNモード・★かんたん1クリック直通・老眼大字(WCAG AAA)＆色弱CUD完全継承、⑤全87種プリセット（MIX 09追加）＆歴代全32世代タイムマシン（v1.0.0〜v6.8.0）。
# 6.7.0 (SYNCROOM Duet Anti-Collision Pocket, Non-Sibilant Consonant Rhythm Snap & Smartphone Speaker Bass Translation Edition): SYNCROOMデュエット/ハモリ合奏＆スマホ視聴リスナー向け歌枠配信の3大課題を解決 — ①追加遅延0サンプル（0.00ms）『非歯擦・子音リズム明瞭スナップ』（P2P通信15〜30ms環境でモタつきやすい語頭18msアタックのみを位相0°で+3.4dB明瞭化し、サ行歯擦音と定常母音は0.00dB無変質維持）、②2人以上の歌声が重なって濁る360〜520Hz第1フォルマント衝突を引き算し主メロ/ハモリを分離する『デュエット・ハモリ声被り分離ポケット＆0.64xタイト残響』、③歌枠視聴者の75%を占めるスマホ小型スピーカーで消える男性/低音女子の基音（100〜220Hz）をヘッドホンの低域ボワつきゼロのまま2f0/3f0（240〜540Hz）倍音で太く聴かせる『スマホ視聴・欠落基音倍音翻訳』（全機能統合で厳密256バイトL1常駐・ヒープ確保0）、④★特別版BNモード・★かんたんモード1クリック直通・老眼大字(WCAG AAA)＆色弱CUD配慮完全継承、⑤全86種プリセット（MIX 08追加）＆歴代全31世代タイムマシン（v1.0.0〜v6.7.0）。
# 6.6.0 (SYNCROOM Close-Mic Plosive/Thump Shield, Zero-Lisp Gasp Tamer & IEM Pitch-Focus Edition): SYNCROOM近接ハンドマイク歌唱＆密閉イヤモニ合奏の3大課題を解決 — ①追加遅延0サンプル（0.00ms）『動的吹かれ（ポップノイズ）＆スタンド衝撃キャンセラ』（190Hzサブロー対高次倍音エネルギー比からパ行/バ行の「ボフッ」気流爆発・机振動のみを0.8msで識別して最大-16dB減算し、男性110Hzチェスト歌唱の太さは0.00dB無傷維持）、②サ行・タ行の子音（36ms以下）を一切削らず過大な吸気ブレス（「ヒュッ」）のみを滑らかに-7dB整音する『Zero-Lisp 過大ブレス整音』、③密閉型イヤモニ・ヘッドホンの頭蓋骨伝導こもり（190〜500Hz）を引き算し音程認識コア倍音（500〜1700Hz）を際立たせる『🎤 吹かれ防御＆音程明瞭（IEM Pitch-Focus）』モード（全機能統合で厳密256バイトL1常駐・ヒープ確保0）、④歴代全30世代タイムマシン（v1.0.0〜v6.6.0・3×10完全対称グリッド達成）。
# 6.5.0 (SYNCROOM Midnight Whisper-to-Full-Voice, DualSense Calibration & Pure Clean Reset Edition): SYNCROOM深夜マンション合奏＆OBS夜間歌枠の最大課題を解決 — ①追加遅延0サンプル（0.00ms）『🌙 夜・小声フルボイス倍音復元（有声母音限定・非対称声帯閉鎖H2/H3倍音シンセサイズ＋5cm超オンマイク近接ボワつき自動トリム＋無音凍結ゲート付+9.5dB小声浮上ライダー：部屋のサー音・ファン音を一切持ち上げず、小声歌唱でもバンドのエレキギターに負けない芯のある歌声を0ms復元、256バイトL1キャッシュ常駐）』、②Windows標準HIDドライバ接続時のSony DualSense未押下トリガー中間値（32767）自動キャリブレーション＆未搭載軸誤判定ガード、③『初期化』押下時の全拡張ライブエフェクト一括クリア＆純粋クリーン初期化、④歴代全29世代タイムマシン（v1.0.0〜v6.5.0）。
# 6.4.0 (SYNCROOM Anti-Howl, Click-Bleed Canceller & Groove-Tight Session Edition): SYNCROOM遠隔合奏＆OBS配信の無事故・高品質化をさらに深掘り — ①追加遅延0サンプル（0.00ms）『ハウリング瞬間ノッチ防御（650〜6800Hz正帰還ループ発振を18msで自動捕捉しQ=8.5/-18dBサージカルノッチで遮断・歌声ビブラート/ハイトーン誤検知ゼロ）』、②歌い出しの頭欠けゼロで無声隙間のヘッドホン音漏れメトロノームパルスのみを-13dB減衰する『0.0ms イヤモニ・クリック音漏れサプレッサ』、③合奏相手へのリバーブ濁りを防ぐ1クリック『相手送り: 合奏超タイト残響モード』＆歌声ライブ音響ステージOLEDカプセル統合（全252バイトL1キャッシュ常駐・64サンプルASIO CPU負荷0.5%未満）、④歴代全28世代タイムマシン（v1.0.0〜v6.4.0）。
# 6.3.0 (SYNCROOM Zero-Latency Broadcast & Auto-MC Masterpiece Edition): SYNCROOM遠隔合奏＆OBS歌枠特化進化 — ①追加遅延0サンプル（0.00ms）完全保証『SYNCROOM 合奏ゼロ遅延エンジン』（115Hz低域カブリ＆ヘッドホン漏れ除去＋2.85kHzバンド貫通ボーカルポケット＋-46dBFSノイズ凍結ゲート付Aメロ自動浮上ライダー＋4xエルミートTrue-Peak推定 -1.0dBTP サビ絶対不割シーリングガード、ヒープ確保0・超軽量O(1)設計）、②曲終わりのリバーブ切り忘れモワモワを解消する『MC自動ドライ（Auto-MC Talk Dry：歌唱持続母音と会話音節を0msリアルタイム判別しトーク中のみ残響・ディレイを-18dB自動減衰／1クリックMC固定ロック対応）』、③歌声ライブ音響ステージOLED HUDへの1クリック『⚡ SYNCROOM 0ms』『🎙 MC自動ドライ』カプセル＆-1.0dBTPレーザーガードライン統合、④プリセットパレットへの『MIX 06｜SYNCROOM 合奏ゼロ遅延』追加（全84種プリセット）＆歴代全27世代タイムマシン（v1.0.0〜v6.3.0）。
# 6.2.0 (Obsidian Acoustic Masterpiece Edition): 商用フラッグシップUI全面刷新 — ①リアルタイム48/52帯域倍音スペクトラム＆複合EQ彫刻カーブ＋4アンカーノード直接ドラッグ＋BS.1770 LUFS/dBTP/GR計器を統合した『歌声ライブ音響ステージ (Vocal Acoustic Stage)』を中央に新設、②31目盛り＆64溝ローレット削り出しスタジオノブ・SILK/VELVET双翼倍音バランス水平フェーダー・3重発光空間レーダーノブ・L/Rデュアル34段マスタリングLEDバーグラフ＆100mmスタジオコンソールフェーダーへ全操作系を刷新、③凹型ダークガラス・セグメントドック統合ヘッダー＆色分け2段階層5大リファレンスMIXカードリボン＆ダークガラス発光アクティブFXカルーセル＋LEDスリット付き7連パフォーマンスパッドでノイズ枠線と死にスペースを完全一掃、④歴代全26世代タイムマシン（v1.0.0〜v6.2.0）搭載。
# 6.1.1: 歴代バージョン呼び出し（バックナンバー全25世代 v1.0.0〜v6.1.1）完全修正 — ①最新世代(Slot 0)復帰時にVivid Tactile Studio(layout 4)へ確実に復元し各世代固有の配色・ノブ造形・初期英語ラベルを忠実再現、②軽量モード(ui_lite)有効時でも歴代世代の歯車/宝石/天球/初代ノブと背景演出が消えないよう優先順位を修正、③インストール環境でも外部PNG不要で実機画面をその場でオンデマンド縮小描画するリアルタイム・ライブプレビュー＆ダブルクリック即切替を実装、④四季パノラマUIや初代v1.0.0画面にも歴代切替・最新復帰ピルを常設、⑤v6.0→v6.1移行時の旧era=600誤判定による意図しない旧画面起動を解消。
# 6.1.0 (Vivid Tactile Studio & Reference MIX Edition): ①5大リファレンスMIXプリセット（01疾走ロック一本芯 / 02超近接アコギ弾き語り / 03透明クリスタルバラード / 04メロウ・ウォーム歌枠 / 05夏空ハイトーン＆透明3度ハモリ重唱）を新設しメイン画面1クリックバー＆プリセットパレット双方へ直結、②メイン画面に1クリック『曲キー選択』ピル＆リアルタイム『音声入力波形＋適正ゾーン/シェイク警告』カプセルを新設、③マイクロインタラクション反応（01物理ボタン沈み込み / 02スライド式トグル / 04・11測定プログレスリング＆完了チェック / 09上部トースト通知 / 10波紋リップル / 23選択枠スライド追従）を実装、④過剰な紫青ネオンハローを排した高視認スタジオ黒マット仕上げ＆遠目可読24px大数値表記＆目盛り付き音量メーターへ刷新、⑤歴代全25世代タイムマシン（v1.0.0〜v6.1.0）搭載。
# 6.0.0 (Carbon Studio Monolith Edition): Carbon アーキテクチャによる全面刷新 — ①プロスタジオ機材造形『Carbon Monolith』UI＆削り出しロータリーエンコーダ・暗色アノダイズドLEDスイッチ・2D音響ベクトルパッド・1クリック調号/スケール選択ピル・詳細画面リアルタイムLUFS/dBTP＆6系統ゲインバジェット計器、②DSP統合進化『Carbon Vocal Engine』（多段カスケード位相濁りを防ぐ統合スペクトル＆音圧バジェット調停器、>11.8kHzシルクエアー無傷保護スプリットDe-Esser、歌唱中M/S残響ボーカルポケット、1次ADAAアンチエイリアシング励起、ITU-R BS.1770-4 K重み付けLUFS/dBTP実測結線）、③並列Mixコムフィルタ・全OFF時バイパス漏れ・Shimmerプリディレイ順序の完全根治、④歴代全24世代タイムマシン（v1.0.0〜v6.0.0）搭載。
# 5.9.0: 新機能『🎙️マイク劣化・パリパリ／サフー修復（仮想リファレンスマイク・ピッチ周期差分ANC — カプセル湿気リーク放電の「あー」中パリパリ・チリチリ鎮圧、内部スポンジ共鳴サフー＆48ms残響尾消去、振動板擦れRub&Buzz抑制、さ/ふ/息継ぎ100%無傷保護、ゼロ遅延0.0ms）』、『うた自動』でのマイク劣化自動検知連携、有声母音中の高域放電によるデノイザー誤開放ガード、初回・更新時の標準日本語『ふつう』画面確実起動＆テスト設定完全隔離、歴代23世代タイムマシン（v1.0.0〜v5.9.0）を搭載。
# 5.8.0: REAPER等の低バッファ（128サンプル/ASIO）歌唱モニター環境向けゼロ・プチノイズ＆超低負荷刷新（動的IIRフィルタ凍結状態の完全解消、2タップ位相ロック静止クロスフェード方式ハーモニック声抽出、サブチェスト位相ステップ解消、YIN 2.67ms/128サンプル完全整数分割ホップ＆8サンプル間引き線形補間・事前確保ステレオサブバッファによるCPU負荷大幅削減）、新機能『📊 DAWリアルタイム負荷＆音途切れ切り分けモニター＋⚡DAWライブ超低負荷モード』、モダン・スタジオ配色＆フラット精密ノブへのUIデザイン全面刷新（全21テーマWCAG 2.1 ≥4.5:1保証）、歴代22世代タイムマシン（v1.0.0〜v5.8.0）を搭載。
# 5.7.0: 無音免疫12帯域スペクトル＆音声学（Sundbergシンガーズ・フォルマント / H1-H2 / HNR）に基づく12タイプJ-Pop声質カルテ『うた自動』再構築、6種ノイズパターン指紋学習＆歌唱中ピッチ同期ハーモニック・コム声抽出（語尾ピアニッシモ保護ブリッジ付）、新機能『✨J-Pop完パケ艶＆喉締めオートリリーフ（1.08kHzイキミ＆3.88kHz高音耳痛の動的緩和＋有声母音限定2.95kHz/11.5kHz艶付与）』、未使用15オーケストレータ排除＆単一パスPrism統合＆Denoise無稼働スリープによる超軽量・長時間安定化、歴代21世代タイムマシン（v1.0.0〜v5.7.0）を搭載。
# 5.6.0: Celestial / Sovereign / Supreme / HumanCentric / NextGen 5世代統合マスタリング・声道物理・複雑時計・感性共鳴オーケストレータ（無欠陥リアルタイム安全性、ADAA/LR4/LUT超軽量ゼロ劣化DSP、チェーン重複自動調停、4大スタジオライブSE物理モデリング刷新、全19テーマWCAG 2.1コントラスト比4.5:1以上保証＆ポップアップ透過漏れ完全解消、歴代20世代タイムマシン v1.0.0〜v5.6.0）を搭載。
# 5.5.0: Smart Sleep超軽量エンジン（UIスレッド重複YIN廃止・音声スレッドロックフリーF0共有・最小化/非表示時UI描画0%休止・純ユニゾン声部ゼロFFT化・0.5秒無音スリープ）、ワンクリック『📌配信ミニバー（520×115px・最前面ピン留め対応）』＆『✨こだわり詳細』折りたたみ整理、声⇄伴奏『音ズレ』ミリ秒補正スライダー（±300ms）、裏画面・全角かな無敵グローバルホットキー（Windows Standalone版）、OBS標準VST3・ループバック・外部仮想ケーブル連携ガイド統合を搭載。
# 5.4.1: クリーンWindows環境向けMSVC静的ランタイム(/MT)統合、初回起動時の自動マイクミュート解除＆1クリック解除バナー、DAW/VST3と単体起動版の設定完全分離、1chモノラル入力→2chステレオ出力VST3バス対応、MP3デコード標準有効化、ARM64安全スキップ＆WDM重複ノード自動整理、アプリ内説明書ボタン、セットリスト32曲統一＆カスタムSEサンプルレート自動追従を搭載。
# 5.4.0: ボーカル歌唱表現4大エンジン（「〰️語尾ナチュラル・ビブラート＆喉揺らしシマー」「🗣️母音フォーム統一・イコライザー」「⚡歌い出し発声アタック＆リズムポケット・シェイパー」「🌉ミックスボイス・倍音ブリッジ＆胸鳴りアンカー」）および「🎵自作音源カスタムSE 4枠ポン出しパッド（.wav/.mp3/.flac/.ogg/.aiff対応）」を搭載、空間IRメニューを整理。
# 5.3.0: 新案①「ささやき浮上・上向きコンプレッサー（Upward Micro-Detail Lifter）＆倍音ドルビーAエアー（Dolby-A Trick Harmonic Air）」、新案②「音程追従・オートスイートスポット（Pitch-Tracked Dynamic Body & Formant — ハイトーン自動太らせ・喉締まり緩和＆低音ボワつき自動スッキリ）」、新案④「骨伝導補正・歌い手専用モニターエンハンサー（Singer's Cue Monitor — 配信・録音本線は無傷のまま自分のヘッドホン返しだけ音程芯をくっきり補正）」を搭載。
# 5.2.0: 柱A「伴奏『声ポケット』自動掘り（Spectral Unmasker — Trackspacer方式 4帯域Mid専用ダイナミック掘削）＆伴奏連動・知能ボーカルライダー（BGM-Linked Vocal Rider）」、柱B「ゼロ遅延・部屋鳴り除去（Zero-Lag Room De-Reverb）＆息継ぎ自動整え・母音/子音セパレート（Smart Breath Leveler & Velvet Split）」を搭載。
# 5.1.0: 伴奏キー（調・長調/短調）＆BPM 1秒自動解析エンジン（Auto-Key & Auto-Tempo Lock）、サビ自動検知オートブースト（Auto-Chorus Director）、ゼロ遅延4大名機マイク・モデリング（✨800G真空管／👑U87王道／📻SM7B配信／💎ASMR極艶）、歴代14世代タイムマシン（v1.0.0〜v5.1.0）を搭載。
# 5.0.0: 原曲1クリック伴奏ボーカル除去（Mid/Sideスペクトル・センターキャンセラー）、SNS・YouTube投稿用「-14 LUFS自動音圧マスタリング＆完パケMIX同時書き出し」、歌枠・VC・cluster盛り上げ「4種ライブSEポン出しパッド（拍手歓声／✨キラキラ／🥁ドラムロール／🔔チャイム）」、サビ1クリック華やか演出「🔥サビ盛り上げモード（Chorus Boost）」を搭載。
# 4.9.0: 星空・海・黄昏5大風景コレクション（01銀河・02碧海・03朝焼・04晩秋・05蒼劇＆天球水鏡オーブ）、4種の表示・操作スタイル切替（標準デザイン／◉くっきり大文字／★かんたん3ステップ／●マット・具体表記）、文字・UIサイズ全域の自動フィット刷新、仮想ドライバ導入時の既定デバイス自動保護を搭載。
# 4.8.0: カラオケ・BGMプレイヤー内蔵（キー変更・自動BGMダッキング・WDM混音選択）、1クリックWAV録音＆直前30秒さかのぼり保存、5秒声質ターゲット診断（2Dオーブ自動調律）、絶叫セーフティガード＆咳払い瞬間ミュートを搭載。
# 4.7.0: 歌枠⇄雑談MCのワンクリック瞬間切替、5秒録って手放しで聴き比べられる試聴ルーパー、声優先ダッキングの直結操作を総合画面へ搭載。
# 4.6.0: 深層ノイズ＆微弱ハム徹底除去、スタンドアロン片耳マイク自動センター＆モノラル出力、SYNCROOM等の外部仮想デバイス同時出力ブリッジを総合画面へ搭載。
# 4.5.0: 声芯の調整、自動設定との連携、操作の安全性と配布整合性を改善。
# ★2026-10-15: 4.3.3 → 4.4.0 (Gemini4Argon Edition: Argon Velvet Engine & 4 Workspace Architectures + Lite Mode)
# ★2026-08-18: 3.0.0 → 3.1.0。v3.0.0 は 8/13 に GitHub でリリース済みのため、
#  開発版の番号を1つ進めた（リリース済みの番号を開発で使い回さない）。

# ★2026-08-13: 2.12.0 → 3.0.0 に上げた。
#  v3.0 の開発中もずっと 2.12.0 のままだったので、
#   ・画面左上の表示
#   ・exe のプロパティ
#   ・インストーラーのファイル名（Installer.iss がここを読む）
#  が すべて「リリース済みの v2.12.0」と同じ番号になっていた。
#  実際に installer_output\VocalGzzio_Setup_v2.12.0.exe が
#  開発版に上書きされる事故が起きたので、番号ごと切り離した。
#  開発中のインストーラーには installer.bat が -dev を付ける。

# v2.9.0: 構成した瞬間に版を出す。
# ここに出る番号が、画面左上の表示(JucePlugin_VersionString)と
# exe のプロパティ(FILEVERSION)の**両方**の出どころ。
# ★版を上げたときは build フォルダを消してから構成すること。
#   Visual Studio(MSBuild)は juceaide が作る版リソースを日付だけで判断するため、
#   作り置きの build に対して構成し直しても古い番号のまま残ることがある。
#   （「入れ直したのに画面の版が古いまま」の原因はこれ）
message(STATUS "VocalGzzio: バージョン ${PROJECT_VERSION} で構成します")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# v5.4.1: Visual C++ 再頒布可能パッケージ未導入のクリーンな Windows 環境でも
# MSVCP140.dll / VCRUNTIME140.dll 不足エラーを起こさず単体で動作するよう、MSVC CRT を静的リンク(/MT)に統一する。
if (MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.12
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

find_package(Python3 COMPONENTS Interpreter QUIET)
if(Python3_Interpreter_FOUND AND EXISTS "${juce_SOURCE_DIR}/modules/juce_audio_devices/native/juce_WASAPI_windows.cpp")
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/patch_juce_wasapi.py"
                "${juce_SOURCE_DIR}/modules/juce_audio_devices/native/juce_WASAPI_windows.cpp"
        OUTPUT_QUIET ERROR_QUIET)
endif()

# Plugin formats per platform: AU is added on macOS so the same tree builds
# Mac binaries (e.g. on a GitHub Actions macOS runner). iOS/AUv3 is built
# separately via Xcode (see docs/iOS guide).
if(APPLE)
  set(GZ_FORMATS AU VST3 Standalone)
else()
  set(GZ_FORMATS VST3 Standalone)
endif()

# v3.0 体験版は「別の製品」としてビルドする（詳細は下の option の所）。
#  名前と PLUGIN_CODE を変える → 製品版と同じPCに共存でき、DAWも別物として見る。
#  ※ option() は下にあるが、-DVOCALGZZIO_TRIAL=ON はキャッシュに先に入るのでここで読める。
if (VOCALGZZIO_TRIAL)
    set(GZ_PRODUCT "VocalGzzio Trial")
    set(GZ_PLUGCODE Vcgt)
    set(GZ_BUNDLE "com.gzzio.vocalgzzio.trial")
    message(STATUS "VocalGzzio: 体験版として構成します (PRODUCT_NAME='VocalGzzio Trial')")
else()
    set(GZ_PRODUCT "VocalGzzio")
    set(GZ_PLUGCODE Vcgj)
    set(GZ_BUNDLE "com.gzzio.vocalgzzio")
endif()

juce_add_plugin(VocalGzzio
    PLUGIN_MANUFACTURER_CODE  Gzzo
    PLUGIN_CODE               ${GZ_PLUGCODE}
    COMPANY_NAME              "Gzzio"
    BUNDLE_ID                 "${GZ_BUNDLE}"
    FORMATS                   ${GZ_FORMATS}
    PRODUCT_NAME              "${GZ_PRODUCT}"
    ICON_BIG                  Resources/app_icon.png
    MICROPHONE_PERMISSION_ENABLED TRUE
    MICROPHONE_PERMISSION_TEXT "歌声や楽器を音声入力から取り込み、加工して再生します。"
    VST3_CATEGORIES           Fx Dynamics EQ
    # v1.9.0: ship the VST3 WITHOUT a moduleinfo.json manifest. The JUCE 8 auto-
    # manifest (VST3 SDK "moduleinfo") is the common failure point for VST3 scans
    # in several newer hosts (SONAR 2025, FL Studio 2025, Reason, Waveform, JUCE
    # hosts): if the class UID written into the manifest does not match the
    # binary's factory UID, findClassMatchingDescription() returns no match and
    # the host silently excludes the plug-in. On Windows the manifest step can
    # also fail/produce a blank file ($(PROCESSOR_ARCHITECTURE) quirk). With the
    # manifest disabled, hosts fall back to loading the module and enumerating its
    # factory directly (the classic, universally-supported path) — a hair slower
    # to scan, but recognised everywhere.
    VST3_AUTO_MANIFEST        FALSE
    IS_SYNTH                  FALSE
    # v2.1.0: MIDIスイッチ（フットスイッチ/パッドでA/B・ひびき等を切替）のため
    # MIDI入力バスを有効にする。これがFALSEだとVST3にMIDI入力端子が生えず、
    # DAWからMIDIをルーティングできない（単体起動版も受け取れない）。
    NEEDS_MIDI_INPUT          TRUE
    NEEDS_MIDI_OUTPUT         FALSE)

juce_add_binary_data(VocalGzzioAssets
    SOURCES
    Resources/character.png
    Resources/puniguji_kawaii.png
    Resources/kawaii_font.ttf
    Resources/season_spring.jpg
    Resources/season_summer.jpg
    Resources/season_autumn.jpg
    Resources/season_winter.jpg)

target_sources(VocalGzzio PRIVATE
    Source/PluginProcessor.cpp
    Source/Overview.cpp
    Source/PluginEditor.cpp)
if (APPLE)
    target_sources(VocalGzzio PRIVATE Source/VocalGamepadController_mac.mm)
    target_link_libraries(VocalGzzio PUBLIC "-framework GameController")
endif()

# v1.9.2: 日本語ロケールのWindowsではMSVCがソースをCP932として読み、
# 全角で終わるコメント行が次の行を巻き込んでコメント化してしまう。
# /utf-8 を渡してUTF-8として解釈させる（C4819警告も消える）。
if (MSVC)
    target_compile_options(VocalGzzio PRIVATE /utf-8)
endif()

# ==================================================================
#  版（エディション）の切り替え   ★ここを取り違えると売上が消えます★
# ------------------------------------------------------------------
#  v4.0.0 で整理。以前はこの説明文が LITE の真上に置かれていて、
#  「体験版を作るつもりで LITE をONにする」と、時間制限のない
#  ほぼ製品版を無料配布してしまう配置になっていた。
#
#  VOCALGZZIO_TRIAL … 体験版（BOOTH 無料ダウンロード用）。
#      60秒ごとに0.6秒だけ音量が -18dB まで滑らかに下がる。
#      画面のバージョン表示の右に「　体験版」と出る。
#
#  VOCALGZZIO_LITE  … 別物。時間制限は無い。
#      声質変換・ハモリ・音程補正 を丸ごと外した機能制限版。
#      ★これは「無料版」ではありません。BOOTH では使いません。
#
#  製品版(2,500円) = 両方 OFF        体験版(無料) = TRIAL だけ ON
# ==================================================================
option(VOCALGZZIO_LITE  "Feature-limited edition (no pitch tools). This is NOT the free trial." OFF)
option(VOCALGZZIO_TRIAL "Free trial: output dips 0.6s every 60s" OFF)

if (VOCALGZZIO_LITE AND VOCALGZZIO_TRIAL)
    message(FATAL_ERROR
        "VOCALGZZIO_LITE と VOCALGZZIO_TRIAL は同時に立てられません。"
        " 無料配布するのは TRIAL の方です。")
endif()

if (VOCALGZZIO_LITE)
    target_compile_definitions(VocalGzzio PUBLIC VOCALGZZIO_LITE=1)
    message(STATUS "**************************************************")
    message(STATUS "  VocalGzzio: LITE 版（機能制限・時間制限なし）")
    message(STATUS "  これは体験版ではありません。無料で配るなら")
    message(STATUS "  -DVOCALGZZIO_TRIAL=ON を使ってください。")
    message(STATUS "**************************************************")
elseif (VOCALGZZIO_TRIAL)
    target_compile_definitions(VocalGzzio PUBLIC VOCALGZZIO_TRIAL=1)
    message(STATUS "==================================================")
    message(STATUS "  VocalGzzio: 体験版（60秒ごとに0.6秒ディップ）")
    message(STATUS "  → 無料配布用。zip 名に _体験版 を必ず付けること")
    message(STATUS "==================================================")
else()
    message(STATUS "==================================================")
    message(STATUS "  VocalGzzio: 製品版（制限なし・販売用）")
    message(STATUS "==================================================")
endif()

# ---- JUCE 8 のライセンス表示について（2026-08 調査） ----------------
#  JUCE 8 はスプラッシュ画面そのものを廃止した。
#  juce_gui_basics.cpp:60 に
#    #ifdef JUCE_DISPLAY_SPLASH_SCREEN
#      JUCE_COMPILER_WARNING("This version of JUCE does not use the
#                             splash screen, the flag ... is ignored")
#  とあり、この旗を立てると**警告が増えるだけ**で何も起きない。
#  JUCE_REPORT_APP_USAGE も JUCE 8 のソースには存在しない。
#  よって Starter(無料・年商2万ドル未満)で商用配布する場合でも、
#  ここに書き足す必要はない。書き足さないのが正解。
# --------------------------------------------------------------------
target_compile_definitions(VocalGzzio PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_USE_MP3AUDIOFORMAT=1
    JUCE_VST3_CAN_REPLACE_VST2=0)
if (WIN32)
    target_compile_definitions(VocalGzzio PUBLIC JUCE_ASIO=1)
    target_link_libraries(VocalGzzio PUBLIC mfplat mfreadwrite mfuuid winmm)
    # v5.5.0: Windows 11 の最新カーネル保護・署名審査への適合に万全を期すため、
    # 独自仮想ドライバ（VocalGzzio Driver / VocalGzzioWdmInstaller.exe）の同梱は次期以降のロードマップへ一旦見送り、
    # 現在は安定実績の高い OBS 標準 VST3 プラグイン直接読込・オーディオIF内蔵ループバック・
    # 外部仮想ケーブル（VB-CABLE / Yamaha SYNCROOM Driver 等）によるゼロ遅延連携をご案内しております。
endif()

option(VOCALGZZIO_BUILD_TESTS "Build the regression checks with CTest" OFF)
target_link_libraries(VocalGzzio PRIVATE
    VocalGzzioAssets
    juce::juce_audio_utils
    juce::juce_dsp
    PUBLIC
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
if (NOT VOCALGZZIO_BUILD_TESTS)
    target_link_libraries(VocalGzzio PUBLIC juce::juce_recommended_lto_flags)
endif()

# 同じ実装と設定で、Windows / macOS / Linux の回帰検査を実行する。
# 通常の配布用ビルドでは検査と設定保存先の切替を無効にしておく。
if (VOCALGZZIO_BUILD_TESTS)
    enable_testing()
    target_compile_definitions(VocalGzzio PUBLIC VOCALGZZIO_TESTING=1)
    add_subdirectory(tools)
endif()



