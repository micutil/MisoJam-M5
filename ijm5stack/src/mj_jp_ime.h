#ifndef __MJ_JP_IME_H__
#define __MJ_JP_IME_H__

#include <stdint.h>
#include <string.h>

// Implemented in keyboard.h (pushes raw bytes into IchigoJam key buffer)
static void mj_ime_raw_push(unsigned char ch);

// IME modes:
//   0: ASCII
//   1: Hiragana (Romaji)
//   2: Katakana (Romaji)
//   3: Kanji (Romaji + Space conversion)
static volatile int g_mj_ime_mode = 0;
static volatile int g_mj_ime_pref = 3; // default toggle target: Kanji IME
static volatile int g_mj_font_mode = 0; // 0: 16x16 Shinonome, 1: 8x8 Misaki (2x)

// Pending romaji buffer (up to 3 chars)
static char g_mj_rom[4] = {0, 0, 0, 0};
static int  g_mj_rom_len = 0;

// Yomi buffer for Kanji conversion (stores UTF-8 hiragana string)
#define MJ_YOMI_MAX_BYTES 48
static char g_mj_yomi[MJ_YOMI_MAX_BYTES + 4];
static int  g_mj_yomi_len = 0;
static int  g_mj_yomi_chars = 0;   // number of hiragana chars in g_mj_yomi
static int  g_mj_disp_chars = 0;   // number of chars currently on screen for active yomi/candidate
static int  g_mj_conv_active = 0;  // 1 while cycling candidates with Space
static int  g_mj_conv_idx = 0;     // current candidate index
static int  g_mj_conv_prefix_bytes = 0; // byte offset in g_mj_yomi where matched suffix starts
static int  g_mj_conv_prefix_chars = 0; // char count of unmatched prefix

static void mj_ime_emit_utf8_str(const char* s) {
  while (*s) {
    mj_ime_raw_push((unsigned char)*s++);
  }
}

static void mj_ime_emit_ucs(uint16_t u) {
  if (u < 0x80) {
    mj_ime_raw_push((unsigned char)u);
  } else if (u < 0x800) {
    mj_ime_raw_push((unsigned char)(0xC0 | (u >> 6)));
    mj_ime_raw_push((unsigned char)(0x80 | (u & 0x3F)));
  } else {
    mj_ime_raw_push((unsigned char)(0xE0 | (u >> 12)));
    mj_ime_raw_push((unsigned char)(0x80 | ((u >> 6) & 0x3F)));
    mj_ime_raw_push((unsigned char)(0x80 | (u & 0x3F)));
  }
}

static void mj_ime_bs_n(int n) {
  for (int i = 0; i < n; i++) {
    mj_ime_raw_push(0x08);
  }
}

static void mj_ime_clear_rom(void) {
  if (g_mj_rom_len > 0) {
    mj_ime_bs_n(g_mj_rom_len);
    g_mj_rom_len = 0;
    g_mj_rom[0] = 0;
  }
}

static void mj_ime_commit_yomi(void) {
  g_mj_yomi_len = 0;
  g_mj_yomi_chars = 0;
  g_mj_disp_chars = 0;
  g_mj_conv_active = 0;
  g_mj_conv_idx = 0;
  g_mj_conv_prefix_bytes = 0;
  g_mj_conv_prefix_chars = 0;
  g_mj_yomi[0] = 0;
}

static void mj_ime_reset(void) {
  g_mj_rom_len = 0;
  g_mj_rom[0] = 0;
  mj_ime_commit_yomi();
}

static const char* mj_ime_mode_name(int m) {
  switch (m) {
    case 0: return "ASCII";
    case 1: return "\xE3\x81\xB2\xE3\x82\x89\xE3\x81\x8C\xE3\x81\xAA"; // ひらがな
    case 2: return "\xE3\x82\xAB\xE3\x82\xBF\xE3\x82\xAB\xE3\x83\x8A"; // カタカナ
    case 3: return "\xE3\x81\x8B\xE3\x81\xAA\xE6\xBC\xA2\xE5\xAD\x97"; // かな漢字
    default: return "ASCII";
  }
}

static void mj_ime_set_mode(int m) {
  if (m < 0 || m > 3) m = 0;
  mj_ime_reset();
  g_mj_ime_mode = m;
  if (m >= 1 && m <= 3) g_mj_ime_pref = m;
}

static int mj_ime_get_mode(void) { return g_mj_ime_mode; }

static int mj_ime_toggle(void) {
  int next = (g_mj_ime_mode == 0) ? g_mj_ime_pref : 0;
  mj_ime_set_mode(next);
  return next;
}

static void mj_ime_set_font(int f) { g_mj_font_mode = (f != 0) ? 1 : 0; }
static int mj_ime_get_font(void) { return g_mj_font_mode; }

// Built-in compact Kana-to-Kanji dictionary (UTF-8)
typedef struct {
  const char* yomi;
  const char* cands; // '|' separated
} mj_dict_entry_t;

static const mj_dict_entry_t kMjDict[] = {
  // Basic greetings & common words
  {"あい", "愛|合|相|会"},
  {"あう", "会う|合う"},
  {"あお", "青|蒼"},
  {"あおい", "青い"},
  {"あか", "赤|紅"},
  {"あかい", "赤い"},
  {"あき", "秋|空き"},
  {"あさ", "朝|麻"},
  {"あし", "足|脚"},
  {"あした", "明日"},
  {"あたま", "頭"},
  {"あたらしい", "新しい"},
  {"あつい", "熱い|暑い|厚い"},
  {"あなた", "貴方"},
  {"あに", "兄"},
  {"あね", "姉"},
  {"あめ", "雨|飴"},
  {"あらし", "嵐"},
  {"あるく", "歩く"},
  {"あんぜん", "安全"},
  {"いえ", "家"},
  {"いき", "息|行き"},
  {"いく", "行く"},
  {"いけ", "池"},
  {"いし", "石|医師|意志"},
  {"いち", "一|位置|市"},
  {"いちばん", "一番"},
  {"いちご", "苺|一期"},
  {"いぬ", "犬"},
  {"いま", "今|居間"},
  {"いみ", "意味"},
  {"いる", "居る|要る"},
  {"いろ", "色"},
  {"いわ", "岩"},
  {"うた", "歌"},
  {"うたう", "歌う"},
  {"うち", "家|内"},
  {"うみ", "海"},
  {"うら", "裏|浦"},
  {"うえ", "上"},
  {"うしろ", "後ろ"},
  {"うさぎ", "兎"},
  {"うし", "牛"},
  {"うま", "馬"},
  {"え", "絵|柄"},
  {"えき", "駅"},
  {"えだ", "枝"},
  {"おと", "音"},
  {"おとこ", "男"},
  {"おんな", "女"},
  {"おや", "親"},
  {"おに", "鬼"},
  {"おう", "王|追う"},
  {"おおきい", "大きい"},
  {"おおい", "多い"},
  {"おわる", "終わる"},
  {"おわり", "終わり"},
  {"かい", "貝|回|会|階"},
  {"かお", "顔"},
  {"かく", "書く|描く|角"},
  {"かぎ", "鍵"},
  {"かぜ", "風|風邪"},
  {"かぞく", "家族"},
  {"かた", "方|肩|型"},
  {"かたち", "形"},
  {"かち", "勝ち|価値"},
  {"かつ", "勝つ"},
  {"かみ", "神|紙|髪"},
  {"かわ", "川|皮"},
  {"かんがえ", "考え"},
  {"かんじ", "漢字|感じ|幹事"},
  {"かんたん", "簡単"},
  {"き", "木|気|黄"},
  {"きいろ", "黄色"},
  {"きた", "北|来た"},
  {"きのう", "昨日"},
  {"きもち", "気持ち"},
  {"きょう", "今日|京|強"},
  {"きょうしつ", "教室"},
  {"きょく", "曲|局"},
  {"きり", "霧|桐"},
  {"きん", "金"},
  {"ぎん", "銀"},
  {"くち", "口"},
  {"くに", "国"},
  {"くも", "雲|蜘蛛"},
  {"くら", "蔵|倉"},
  {"くらい", "暗い|位"},
  {"くるま", "車"},
  {"くろ", "黒"},
  {"くろい", "黒い"},
  {"け", "毛"},
  {"けいさん", "計算"},
  {"けっか", "結果"},
  {"けん", "剣|県|券|犬"},
  {"こ", "子|小|個"},
  {"こえ", "声"},
  {"こころ", "心"},
  {"こたえ", "答え"},
  {"こと", "事|言"},
  {"ことば", "言葉"},
  {"こども", "子供"},
  {"こめ", "米"},
  {"こおり", "氷"},
  {"ご", "五|語|後"},
  {"ごご", "午後"},
  {"ごぜん", "午前"},
  {"ごはん", "ご飯"},
  {"さいこう", "最高"},
  {"さいしょ", "最初"},
  {"さいご", "最後"},
  {"さかな", "魚"},
  {"さき", "先|咲"},
  {"さく", "咲く|作"},
  {"さくら", "桜"},
  {"さけ", "酒|鮭"},
  {"さむい", "寒い"},
  {"さん", "三|山"},
  {"し", "四|市|死|詩"},
  {"しお", "塩"},
  {"しかく", "四角|資格"},
  {"しごと", "仕事"},
  {"した", "下|舌"},
  {"しち", "七"},
  {"しま", "島"},
  {"しろ", "白|城"},
  {"しろい", "白い"},
  {"しん", "新|真|心|神"},
  {"じ", "字|時|事"},
  {"じかん", "時間"},
  {"じしん", "地震|自信"},
  {"じぶん", "自分"},
  {"じゆう", "自由"},
  {"すい", "水"},
  {"すうじ", "数字"},
  {"すき", "好き"},
  {"すくない", "少ない"},
  {"すな", "砂"},
  {"せかい", "世界"},
  {"せいかい", "正解"},
  {"せん", "千|線|戦"},
  {"せんせい", "先生"},
  {"そと", "外"},
  {"そら", "空"},
  {"たいよう", "太陽"},
  {"たかい", "高い"},
  {"たから", "宝"},
  {"たけ", "竹"},
  {"たたかう", "戦う"},
  {"たべる", "食べる"},
  {"たま", "玉|弾|球"},
  {"ち", "地|血|知"},
  {"ちいさい", "小さい"},
  {"ちから", "力"},
  {"ちず", "地図"},
  {"ちゃ", "茶"},
  {"ちゅうい", "注意"},
  {"つき", "月"},
  {"つぎ", "次"},
  {"つくる", "作る"},
  {"つち", "土"},
  {"つよい", "強い"},
  {"て", "手"},
  {"てき", "敵"},
  {"てん", "点|天"},
  {"てんき", "天気"},
  {"でんき", "電気"},
  {"でんわ", "電話"},
  {"と", "戸|都"},
  {"とうきょう", "東京"},
  {"とおい", "遠い"},
  {"とき", "時"},
  {"ところ", "所"},
  {"とし", "年|都市"},
  {"とぶ", "飛ぶ"},
  {"ともだち", "友達"},
  {"とり", "鳥"},
  {"どうぶつ", "動物"},
  {"な", "名"},
  {"なか", "中"},
  {"ながい", "長い"},
  {"なつ", "夏"},
  {"なまえ", "名前"},
  {"なみ", "波"},
  {"なん", "何"},
  {"に", "二"},
  {"にし", "西"},
  {"にち", "日"},
  {"にほん", "日本"},
  {"にっぽん", "日本"},
  {"にほんご", "日本語"},
  {"にわ", "庭"},
  {"にんげん", "人間"},
  {"ぬの", "布"},
  {"ねこ", "猫"},
  {"ねつ", "熱"},
  {"ねる", "寝る"},
  {"の", "野"},
  {"のむ", "飲む"},
  {"のり", "海苔|糊"},
  {"は", "歯|葉|刃"},
  {"はい", "はい|灰|肺"},
  {"はこ", "箱"},
  {"はし", "橋|箸|端"},
  {"はしる", "走る"},
  {"はた", "旗|畑"},
  {"はな", "花|鼻|話"},
  {"はなし", "話"},
  {"はは", "母"},
  {"はやい", "早い|速い"},
  {"はる", "春|貼る"},
  {"ばん", "番|晩"},
  {"ばんごう", "番号"},
  {"ひ", "日|火|灯"},
  {"ひがし", "東"},
  {"ひかり", "光"},
  {"ひくい", "低い"},
  {"ひだり", "左"},
  {"ひと", "人"},
  {"ひとつ", "一つ"},
  {"ひめ", "姫"},
  {"ひゃく", "百"},
  {"ひる", "昼"},
  {"ひろい", "広い"},
  {"ふじ", "富士"},
  {"ふね", "船"},
  {"ふゆ", "冬"},
  {"ふるい", "古い"},
  {"ぶん", "文|分"},
  {"へいわ", "平和"},
  {"へや", "部屋"},
  {"へん", "変|辺"},
  {"ほし", "星"},
  {"ほのお", "炎"},
  {"ほん", "本"},
  {"ほんとう", "本当"},
  {"ぼうけん", "冒険"},
  {"まえ", "前"},
  {"まける", "負ける"},
  {"まけ", "負け"},
  {"まち", "町|街"},
  {"まつ", "松|待つ"},
  {"まど", "窓"},
  {"まほう", "魔法"},
  {"まる", "丸|円"},
  {"まん", "万|満"},
  {"み", "実|身|見"},
  {"みぎ", "右"},
  {"みず", "水"},
  {"みそ", "味噌"},
  {"みち", "道"},
  {"みどり", "緑"},
  {"みなみ", "南"},
  {"みみ", "耳"},
  {"みる", "見る"},
  {"みんな", "皆"},
  {"むかし", "昔"},
  {"むし", "虫"},
  {"むら", "村"},
  {"め", "目"},
  {"めいれい", "命令"},
  {"もじ", "文字"},
  {"もと", "元|本|下"},
  {"もの", "物|者"},
  {"もり", "森"},
  {"もんだい", "問題"},
  {"や", "矢|屋"},
  {"やく", "役|焼く"},
  {"やすい", "安い"},
  {"やすみ", "休み"},
  {"やま", "山"},
  {"ゆ", "湯"},
  {"ゆき", "雪"},
  {"ゆめ", "夢"},
  {"ゆうしゃ", "勇者"},
  {"よ", "世|夜|四"},
  {"よい", "良い"},
  {"よう", "用|様"},
  {"よこ", "横"},
  {"よむ", "読む"},
  {"よる", "夜|寄る"},
  {"よわい", "弱い"},
  {"らいねん", "来年"},
  {"らく", "楽"},
  {"りゆう", "理由"},
  {"りゅう", "龍|竜"},
  {"りょうり", "料理"},
  {"れい", "例|零|礼"},
  {"れきし", "歴史"},
  {"れんしゅう", "練習"},
  {"ろく", "六"},
  {"わ", "和|輪|話"},
  {"わかい", "若い"},
  {"わかる", "分かる"},
  {"わたし", "私"},
  {"わるい", "悪い"},
  // Tech / IchigoJam words
  {"がくせい", "学生"},
  {"がっこう", "学校"},
  {"がめん", "画面"},
  {"げんご", "言語"},
  {"しょうゆ", "醤油"},
  {"にゅうりょく", "入力"},
  {"ひょうじ", "表示"},
  {"へんかん", "変換"},
  {"ほぞん", "保存"},
  {"もくてき", "目的"},
  {"れんらく", "連絡"},
  {"たんご", "単語"},
  {"てすと", "テスト"}
};

static int mj_count_utf8_chars(const char* s, int byte_len) {
  int cnt = 0;
  for (int i = 0; i < byte_len; i++) {
    if (((unsigned char)s[i] & 0xC0) != 0x80) cnt++;
  }
  return cnt;
}

static const mj_dict_entry_t* mj_dict_lookup(const char* yomi) {
  for (unsigned i = 0; i < sizeof(kMjDict) / sizeof(kMjDict[0]); i++) {
    if (strcmp(kMjDict[i].yomi, yomi) == 0) return &kMjDict[i];
  }
  return 0;
}

static int mj_dict_get_cand(const mj_dict_entry_t* e, int idx, char* out, int out_sz) {
  const char* p = e->cands;
  int cur = 0;
  int total = 1;
  for (const char* q = p; *q; q++) {
    if (*q == '|') total++;
  }
  idx = idx % total;
  while (*p && cur < idx) {
    if (*p == '|') cur++;
    p++;
  }
  int n = 0;
  while (*p && *p != '|' && n < out_sz - 1) {
    out[n++] = *p++;
  }
  out[n] = 0;
  return total;
}

static void mj_ime_append_kana_str(const char* utf8_kana) {
  int klen = (int)strlen(utf8_kana);
  if (g_mj_ime_mode == 3) {
    if (g_mj_yomi_len + klen <= MJ_YOMI_MAX_BYTES) {
      memcpy(g_mj_yomi + g_mj_yomi_len, utf8_kana, klen);
      g_mj_yomi_len += klen;
      g_mj_yomi[g_mj_yomi_len] = 0;
      int cc = mj_count_utf8_chars(utf8_kana, klen);
      g_mj_yomi_chars += cc;
      g_mj_disp_chars += cc;
    } else {
      // Buffer full: commit previous and start fresh
      mj_ime_commit_yomi();
      memcpy(g_mj_yomi, utf8_kana, klen);
      g_mj_yomi_len = klen;
      g_mj_yomi[klen] = 0;
      g_mj_yomi_chars = mj_count_utf8_chars(utf8_kana, klen);
      g_mj_disp_chars = g_mj_yomi_chars;
    }
  }
  mj_ime_emit_utf8_str(utf8_kana);
}

// Convert hiragana UTF-8 string to katakana (if mode == 2) and emit
static void mj_ime_emit_kana_from_hira(const char* hira_utf8) {
  if (g_mj_ime_mode != 2) {
    mj_ime_append_kana_str(hira_utf8);
    return;
  }
  // Convert each 3-byte UTF-8 hiragana (U+3041..U+3096) to katakana (+0x60)
  char buf[16];
  int out = 0;
  const unsigned char* p = (const unsigned char*)hira_utf8;
  while (*p && out < (int)sizeof(buf) - 4) {
    if ((p[0] & 0xF0) == 0xE0 && p[1] && p[2]) {
      uint16_t u = ((uint16_t)(p[0] & 0x0F) << 12) | ((uint16_t)(p[1] & 0x3F) << 6) | (uint16_t)(p[2] & 0x3F);
      if (u >= 0x3041 && u <= 0x3096) u += 0x60;
      buf[out++] = (char)(0xE0 | (u >> 12));
      buf[out++] = (char)(0x80 | ((u >> 6) & 0x3F));
      buf[out++] = (char)(0x80 | (u & 0x3F));
      p += 3;
    } else {
      buf[out++] = (char)*p++;
    }
  }
  buf[out] = 0;
  mj_ime_append_kana_str(buf);
}

typedef struct {
  const char* rom;
  const char* hira;
} mj_rom_map_t;

static const mj_rom_map_t kMjRomMap[] = {
  // 3-char combinations (placed first so exact match works)
  {"kya","きゃ"},{"kyu","きゅ"},{"kyo","きょ"},
  {"sha","しゃ"},{"shi","し"},  {"shu","しゅ"},{"sho","しょ"},
  {"sya","しゃ"},{"syu","しゅ"},{"syo","しょ"},
  {"cha","ちゃ"},{"chi","ち"},  {"chu","ちゅ"},{"cho","ちょ"},
  {"tya","ちゃ"},{"tyu","ちゅ"},{"tyo","ちょ"},
  {"tsu","つ"},
  {"nya","にゃ"},{"nyu","にゅ"},{"nyo","にょ"},
  {"hya","ひゃ"},{"hyu","ひゅ"},{"hyo","ひょ"},
  {"mya","みゃ"},{"myu","みゅ"},{"myo","みょ"},
  {"rya","りゃ"},{"ryu","りゅ"},{"ryo","りょ"},
  {"gya","ぎゃ"},{"gyu","ぎゅ"},{"gyo","ぎょ"},
  {"zya","じゃ"},{"zyu","じゅ"},{"zyo","じょ"},
  {"jya","じゃ"},{"jyu","じゅ"},{"jyo","じょ"},
  {"bya","びゃ"},{"byu","びゅ"},{"byo","びょ"},
  {"pya","ぴゃ"},{"pyu","ぴゅ"},{"pyo","ぴょ"},
  {"dya","ぢゃ"},{"dyu","ぢゅ"},{"dyo","ぢょ"},
  {"ltu","っ"},  {"xtu","っ"},  {"ltsu","っ"},{"xtsu","っ"},
  {"lya","ゃ"},  {"lyu","ゅ"},  {"lyo","ょ"},
  {"xya","ゃ"},  {"xyu","ゅ"},  {"xyo","ょ"},
  {"lwa","ゎ"},  {"xwa","ゎ"},
  {"fya","ふゃ"},{"fyu","ふゅ"},{"fyo","ふょ"},
  {"tha","てゃ"},{"thi","てぃ"},{"thu","てゅ"},{"the","てぇ"},{"tho","てょ"},
  {"dha","でゃ"},{"dhi","でぃ"},{"dhu","でゅ"},{"dhe","でぇ"},{"dho","でょ"},
  {"che","ちぇ"},{"she","しぇ"},{"je","じぇ"},
  // 2-char combinations
  {"ka","か"},{"ki","き"},{"ku","く"},{"ke","け"},{"ko","こ"},
  {"sa","さ"},{"si","し"},{"su","す"},{"se","せ"},{"so","そ"},
  {"ta","た"},{"ti","ち"},{"tu","つ"},{"te","て"},{"to","と"},
  {"na","な"},{"ni","に"},{"nu","ぬ"},{"ne","ね"},{"no","の"},
  {"ha","は"},{"hi","ひ"},{"hu","ふ"},{"fu","ふ"},{"he","へ"},{"ho","ほ"},
  {"ma","ま"},{"mi","み"},{"mu","む"},{"me","め"},{"mo","も"},
  {"ya","や"},{"yu","ゆ"},{"yo","よ"},
  {"ra","ら"},{"ri","り"},{"ru","る"},{"re","れ"},{"ro","ろ"},
  {"wa","わ"},{"wi","うぃ"},{"we","うぇ"},{"wo","を"},
  {"ga","が"},{"gi","ぎ"},{"gu","ぐ"},{"ge","げ"},{"go","ご"},
  {"za","ざ"},{"zi","じ"},{"ji","じ"},{"zu","ず"},{"ze","ぜ"},{"zo","ぞ"},
  {"da","だ"},{"di","ぢ"},{"du","づ"},{"de","で"},{"do","ど"},
  {"ba","ば"},{"bi","び"},{"bu","ぶ"},{"be","べ"},{"bo","ぼ"},
  {"pa","ぱ"},{"pi","ぴ"},{"pu","ぷ"},{"pe","ぺ"},{"po","ぽ"},
  {"ja","じゃ"},{"ju","じゅ"},{"jo","じょ"},
  {"fa","ふぁ"},{"fi","ふぃ"},{"fe","ふぇ"},{"fo","ふぉ"},
  {"va","ゔぁ"},{"vi","ゔぃ"},{"vu","ゔ"},{"ve","ゔぇ"},{"vo","ゔぉ"},
  {"la","ぁ"},{"li","ぃ"},{"lu","ぅ"},{"le","ぇ"},{"lo","ぉ"},
  {"xa","ぁ"},{"xi","ぃ"},{"xu","ぅ"},{"xe","ぇ"},{"xo","ぉ"},
  {"nn","ん"},{"n'","ん"},
  // 1-char vowels
  {"a","あ"},{"i","い"},{"u","う"},{"e","え"},{"o","お"}
};

static const char* mj_rom_exact(const char* r) {
  for (unsigned i = 0; i < sizeof(kMjRomMap) / sizeof(kMjRomMap[0]); i++) {
    if (strcmp(kMjRomMap[i].rom, r) == 0) return kMjRomMap[i].hira;
  }
  return 0;
}

static int mj_rom_has_prefix(const char* r) {
  int len = (int)strlen(r);
  for (unsigned i = 0; i < sizeof(kMjRomMap) / sizeof(kMjRomMap[0]); i++) {
    if (strncmp(kMjRomMap[i].rom, r, len) == 0) return 1;
  }
  return 0;
}

static int mj_is_vowel_or_y(char c) {
  return c == 'a' || c == 'i' || c == 'u' || c == 'e' || c == 'o' || c == 'y' || c == 'n';
}

static int mj_handle_space_kanji(void) {
  if (g_mj_ime_mode != 3 || g_mj_yomi_len == 0) return 0;

  // Flush pending single 'n' as 'ん' before conversion
  if (g_mj_rom_len == 1 && g_mj_rom[0] == 'n') {
    mj_ime_clear_rom();
    mj_ime_emit_kana_from_hira("ん");
  } else if (g_mj_rom_len > 0) {
    mj_ime_clear_rom();
  }

  if (!g_mj_conv_active) {
    // Try longest-suffix match in g_mj_yomi (start from byte 0, then advance UTF-8 char by char)
    int off = 0;
    int pchars = 0;
    const mj_dict_entry_t* found = 0;
    while (off < g_mj_yomi_len) {
      found = mj_dict_lookup(g_mj_yomi + off);
      if (found) break;
      // Advance 1 UTF-8 char
      unsigned char c = (unsigned char)g_mj_yomi[off];
      int step = (c < 0x80) ? 1 : ((c < 0xE0) ? 2 : 3);
      off += step;
      pchars++;
    }
    if (!found) {
      // No dictionary match: commit yomi and emit normal space
      mj_ime_commit_yomi();
      return 0;
    }
    g_mj_conv_active = 1;
    g_mj_conv_idx = 0;
    g_mj_conv_prefix_bytes = off;
    g_mj_conv_prefix_chars = pchars;
  } else {
    g_mj_conv_idx++;
  }

  const mj_dict_entry_t* e = mj_dict_lookup(g_mj_yomi + g_mj_conv_prefix_bytes);
  if (!e) {
    mj_ime_commit_yomi();
    return 0;
  }
  char cand[64];
  mj_dict_get_cand(e, g_mj_conv_idx, cand, sizeof(cand));
  int suffix_disp = g_mj_disp_chars - g_mj_conv_prefix_chars;
  if (suffix_disp > 0) mj_ime_bs_n(suffix_disp);
  mj_ime_emit_utf8_str(cand);
  int cand_chars = mj_count_utf8_chars(cand, (int)strlen(cand));
  g_mj_disp_chars = g_mj_conv_prefix_chars + cand_chars;
  return 1;
}

static void mj_ime_feed(unsigned char ch) {
  if (ch == '\t' || ch == 0x0B) {
    mj_ime_toggle();
    return;
  }
  if (g_mj_ime_mode == 0) {
    mj_ime_raw_push(ch);
    return;
  }

  // Pass through UTF-8 multibyte sequences from Web/OS IME cleanly
  if (ch >= 0xC0) {
    if (g_mj_rom_len == 1 && g_mj_rom[0] == 'n') {
      mj_ime_clear_rom();
      mj_ime_emit_kana_from_hira("ん");
    } else {
      mj_ime_clear_rom();
    }
    mj_ime_commit_yomi();
    mj_ime_raw_push(ch);
    return;
  }
  if (ch >= 0x80) {
    mj_ime_raw_push(ch);
    return;
  }

  // Enter commits active candidate / yomi
  if (ch == '\r' || ch == '\n') {
    if (g_mj_rom_len == 1 && g_mj_rom[0] == 'n') {
      mj_ime_clear_rom();
      mj_ime_emit_kana_from_hira("ん");
    } else {
      mj_ime_clear_rom();
    }
    mj_ime_commit_yomi();
    mj_ime_raw_push(ch);
    return;
  }

  // Backspace
  if (ch == 0x08 || ch == 0x7F) {
    if (g_mj_rom_len > 0) {
      g_mj_rom_len--;
      g_mj_rom[g_mj_rom_len] = 0;
      mj_ime_raw_push(ch);
      return;
    }
    if (g_mj_conv_active) {
      // Cancel conversion and restore original yomi suffix
      int suffix_disp = g_mj_disp_chars - g_mj_conv_prefix_chars;
      if (suffix_disp > 0) mj_ime_bs_n(suffix_disp);
      const char* yomi_suf = g_mj_yomi + g_mj_conv_prefix_bytes;
      mj_ime_emit_utf8_str(yomi_suf);
      g_mj_conv_active = 0;
      g_mj_disp_chars = g_mj_yomi_chars;
      return;
    }
    if (g_mj_yomi_len > 0) {
      // Delete last UTF-8 char from yomi
      int i = g_mj_yomi_len - 1;
      while (i > 0 && ((unsigned char)g_mj_yomi[i] & 0xC0) == 0x80) i--;
      g_mj_yomi_len = i;
      g_mj_yomi[g_mj_yomi_len] = 0;
      if (g_mj_yomi_chars > 0) g_mj_yomi_chars--;
      if (g_mj_disp_chars > 0) g_mj_disp_chars--;
    }
    mj_ime_raw_push(ch);
    return;
  }

  // Space in Kanji mode
  if (ch == ' ' && g_mj_ime_mode == 3 && (g_mj_yomi_len > 0 || g_mj_rom_len > 0)) {
    if (mj_handle_space_kanji()) return;
    mj_ime_raw_push(' ');
    return;
  }

  // Non-alphabetic character
  char lower = (ch >= 'A' && ch <= 'Z') ? (char)(ch - 'A' + 'a') : (char)ch;
  if (lower < 'a' || lower > 'z') {
    if (g_mj_rom_len == 1 && g_mj_rom[0] == 'n') {
      mj_ime_clear_rom();
      mj_ime_emit_kana_from_hira("ん");
    } else {
      mj_ime_clear_rom();
    }
    mj_ime_commit_yomi();
    if (ch == '-') {
      mj_ime_emit_utf8_str("\xE3\x83\xBC"); // ー
    } else if (ch == '.') {
      mj_ime_emit_utf8_str("\xE3\x80\x82"); // 。
    } else if (ch == ',') {
      mj_ime_emit_utf8_str("\xE3\x80\x81"); // 、
    } else {
      mj_ime_raw_push(ch);
    }
    return;
  }

  // If currently cycling Kanji candidate, next letter commits current candidate and starts new yomi
  if (g_mj_conv_active) {
    mj_ime_commit_yomi();
  }

  // Pending 'n' + consonant (except n, y, vowels) -> 'ん'
  if (g_mj_rom_len == 1 && g_mj_rom[0] == 'n' && !mj_is_vowel_or_y(lower) && lower != '\'') {
    mj_ime_clear_rom();
    mj_ime_emit_kana_from_hira("ん");
  }

  // Double consonant (sokuon 'っ'): same consonant twice (except 'n')
  if (g_mj_rom_len == 1 && g_mj_rom[0] == lower && lower != 'n' &&
      lower != 'a' && lower != 'i' && lower != 'u' && lower != 'e' && lower != 'o') {
    mj_ime_clear_rom();
    mj_ime_emit_kana_from_hira("っ");
    g_mj_rom[0] = lower;
    g_mj_rom[1] = 0;
    g_mj_rom_len = 1;
    mj_ime_raw_push((unsigned char)lower);
    return;
  }

  if (g_mj_rom_len < 3) {
    g_mj_rom[g_mj_rom_len++] = lower;
    g_mj_rom[g_mj_rom_len] = 0;
  } else {
    mj_ime_clear_rom();
    g_mj_rom[0] = lower;
    g_mj_rom[1] = 0;
    g_mj_rom_len = 1;
  }

  const char* hira = mj_rom_exact(g_mj_rom);
  if (hira) {
    // Erase pending romaji chars (all except current key which hasn't been pushed yet)
    if (g_mj_rom_len > 1) mj_ime_bs_n(g_mj_rom_len - 1);
    g_mj_rom_len = 0;
    g_mj_rom[0] = 0;
    mj_ime_emit_kana_from_hira(hira);
    return;
  }

  if (mj_rom_has_prefix(g_mj_rom)) {
    mj_ime_raw_push((unsigned char)lower);
    return;
  }

  // Invalid sequence: drop old romaji and retry with current char alone
  if (g_mj_rom_len > 1) mj_ime_bs_n(g_mj_rom_len - 1);
  g_mj_rom[0] = lower;
  g_mj_rom[1] = 0;
  g_mj_rom_len = 1;
  hira = mj_rom_exact(g_mj_rom);
  if (hira) {
    g_mj_rom_len = 0;
    g_mj_rom[0] = 0;
    mj_ime_emit_kana_from_hira(hira);
  } else if (mj_rom_has_prefix(g_mj_rom)) {
    mj_ime_raw_push((unsigned char)lower);
  } else {
    g_mj_rom_len = 0;
    g_mj_rom[0] = 0;
    mj_ime_commit_yomi();
    mj_ime_raw_push(ch);
  }
}

#endif
