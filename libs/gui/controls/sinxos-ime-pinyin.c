/******************************************************************************
* MIT licence
*
* Copyright (c) 2021 LVGL Kft
* 
* Permission is hereby granted, free of charge, to any person obtaining a copy 
* of this software and associated documentation files (the “Software”), to deal 
* in the Software without restriction, including without limitation the rights 
* to use, copy, modify, merge, publish, distribute, sublicense, and/or sell 
* copies of the Software, and to permit persons to whom the Software is furnished
* to do so, subject to the following conditions:
* 
* The above copyright notice and this permission notice shall be included in all 
* copies or substantial portions of the Software.
* 
* THE SOFTWARE IS PROVIDED “AS IS”, WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, 
* INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR 
* PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE 
* FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR 
* OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER 
* DEALINGS IN THE SOFTWARE.
*
********************************************************************************/

#include "sinxos/gui/controls/ltd-ime-pinyin.h"
#include "sinxos/gui/ltd-gui-global.h"
#include "sinxos/gui/controls/ltd-buttonmatrix.h"
#include "sinxos/gui/controls/ltd-keyboard.h"
#include "sinxos/gui/controls/ltd-input.h"
#include "sinxos/stdio.h"

#ifdef CONFIG_USE_IME_PINYIN

#define MY_CLASS    &ltd_ime_pinyin_class
#define cand_len LTD_GLOBAL_DEFAULT()->ime_cand_len


static void ltd_ime_pinyin_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_ime_pinyin_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj);
static void ltd_ime_pinyin_style_change_event(ltd_event_t * e);
static void ltd_ime_pinyin_kb_event(ltd_event_t * e);
static void ltd_ime_pinyin_cand_panel_event(ltd_event_t * e);

static void init_pinyin_dict(ltd_obj_t * obj, const ltd_pinyin_dict_t * dict);
static void pinyin_input_proc(ltd_obj_t * obj);
static void pinyin_page_proc(ltd_obj_t * obj, uint16_t btn);
static char * pinyin_search_matching(ltd_obj_t * obj, char * py_str, uint16_t * cand_num);
static void pinyin_ime_clear_data(ltd_obj_t * obj);

#ifdef CONFIG_IME_PINYIN_USE_K9_MODE
    static void pinyin_k9_init_data(ltd_obj_t * obj);
    static void pinyin_k9_get_legal_py(ltd_obj_t * obj, char * k9_input, const char * py9_map[]);
    static bool pinyin_k9_is_valid_py(ltd_obj_t * obj, char * py_str);
    static void pinyin_k9_fill_cand(ltd_obj_t * obj);
    static void pinyin_k9_cand_page_proc(ltd_obj_t * obj, uint16_t dir);
#endif

/**********************
 *  STATIC VARIABLES
 **********************/

const ltd_obj_class_t ltd_ime_pinyin_class = {
    .constructor_cb = ltd_ime_pinyin_constructor,
    .destructor_cb  = ltd_ime_pinyin_destructor,
    .width_def      = LTD_SIZE_CONTENT,
    .height_def     = LTD_SIZE_CONTENT,
    .group_def      = LTD_OBJ_CLASS_GROUP_DEF_TRUE,
    .instance_size  = sizeof(ltd_ime_pinyin_t),
    .base_class     = &ltd_obj_class,
    .name = "ime-pinyin",
};

#ifdef CONFIG_IME_PINYIN_USE_K9_MODE
static const char * ltd_btnm_def_pinyin_k9_map[CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM + 21] = {\
                                                                                      ",\0", "123\0",  "abc \0", "def\0",  LTD_SYMBOL_BACKSPACE"\0", "\n\0",
                                                                                      ".\0", "ghi\0", "jkl\0", "mno\0",  LTD_SYMBOL_KEYBOARD"\0", "\n\0",
                                                                                      "?\0", "pqrs\0", "tuv\0", "wxyz\0",  LTD_SYMBOL_NEW_LINE"\0", "\n\0",
                                                                                      LTD_SYMBOL_LEFT"\0", "\0"
                                                                                     };

static ltd_buttonmatrix_ctrl_t default_kb_ctrl_k9_map[CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM + 17] = { 1 };
static char   ltd_pinyin_k9_cand_str[CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM + 2][LTD_IME_PINYIN_K9_MAX_INPUT] = {0};
#endif

static char   ltd_pinyin_cand_str[CONFIG_IME_PINYIN_CAND_TEXT_NUM][4];
static char * ltd_btnm_def_pinyin_sel_map[CONFIG_IME_PINYIN_CAND_TEXT_NUM + 3];

#if CONFIG_IME_PINYIN_USE_DEFAULT_DICT
static const ltd_pinyin_dict_t ltd_ime_pinyin_def_dict[] = {
    { "a", "啊" },
    { "ai", "愛" },
    { "an", "安暗案" },
    { "ba", "吧把爸八" },
    { "bai", "百白敗" },
    { "ban", "半般辦" },
    { "bang", "旁" },
    { "bao", "保薄包報" },
    { "bei", "被背悲北杯備" },
    { "ben", "本" },
    { "bi", "必比避鼻彼筆秘閉" },
    { "bian", "便邊變変辺" },
    { "biao", "表標" },
    { "bie", "別" },
    { "bing", "病並氷" },
    { "bo", "波薄泊" },
    { "bu", "不布步部捕補歩" },
    { "ca", "察" },
    { "cai", "才材菜財採" },
    { "can", "参残參" },
    { "ce", "策側" },
    { "ceng", "曾" },
    { "cha", "差查茶" },
    { "chai", "差" },
    { "chan", "產産單" },
    { "chang", "場廠" },
    { "chao", "超朝" },
    { "che", "車" },
    { "cheng", "成程乗" },
    { "chi", "尺吃持赤池遅歯" },
    { "chong", "充种重種" },
    { "chu", "出初楚触處処" },
    { "chuan", "川船傳" },
    { "chuang", "創窓" },
    { "chun", "春" },
    { "ci", "此次辞差" },
    { "cong", "從従" },
    { "cu", "卒" },
    { "cun", "存村" },
    { "cuo", "錯" },
    { "da", "大打答達" },
    { "dai", "代待帯帶貸" },
    { "dan", "但担擔誕單単" },
    { "dang", "当党當黨" },
    { "dao", "到道盗導島辺" },
    { "de", "的得" },
    { "dei", "" },
    { "deng", "等" },
    { "di", "地得低底弟第締" },
    { "dian", "点电店點電" },
    { "diao", "調" },
    { "ding", "定町" },
    { "dong", "冬東動働凍" },
    { "du", "独度都渡読" },
    { "duan", "段断短斷" },
    { "dui", "對対" },
    { "duo", "多駄" },
    { "e", "嗯悪" },
    { "en", "嗯" },
    { "er", "而耳二兒" },
    { "fa", "乏法發発髪" },
    { "fan", "反返犯番仮販飯範払" },
    { "fang", "方放房坊訪" },
    { "fei", "非飛費" },
    { "fen", "分份" },
    { "feng", "風豐" },
    { "fou", "否不" },
    { "fu", "父夫富服符付附府幅婦復複負払" },
    { "gai", "改概該" },
    { "gan", "甘感敢" },
    { "gang", "港剛" },
    { "gao", "告高" },
    { "ge", "各格歌革割個" },
    { "gei", "給" },
    { "gen", "跟根" },
    { "geng", "更" },
    { "gong", "工共供功公" },
    { "gou", "夠構溝" },
    { "gu", "古故鼓" },
    { "guai", "掛" },
    { "guan", "官管慣館觀関關" },
    { "guang", "光広" },
    { "gui", "規帰" },
    { "guo", "果国裏菓國過" },
    { "hai", "孩海害還" },
    { "han", "寒漢" },
    { "hang", "航行" },
    { "hao", "好号" },
    { "he", "合和喝何荷" },
    { "hei", "黒" },
    { "hen", "很" },
    { "heng", "行横" },
    { "hou", "厚喉候後" },
    { "hu", "乎呼湖護" },
    { "hua", "化画花話畫劃" },
    { "huai", "壊劃" },
    { "huan", "緩環歡還換" },
    { "huang", "黄" },
    { "hui", "回会慧絵揮會" },
    { "hun", "混婚" },
    { "huo", "活或火獲" },
    { "i", "" },
    { "ji", "己计及机既急季寄技即集基祭系奇紀積計記済幾際極繼績機濟" },
    { "jia", "家加價" },
    { "jian", "件建健肩見減間検簡漸" },
    { "jiang", "降強講將港" },
    { "jiao", "叫教交角覚覺較學" },
    { "jie", "介借接姐皆届界解結階節價" },
    { "jin", "今近禁金僅進" },
    { "jing", "京境景静精經経" },
    { "jiu", "就久九酒究" },
    { "ju", "句具局居決挙據舉" },
    { "jue", "角覚覺" },
    { "jun", "均" },
    { "kai", "開" },
    { "kan", "看刊" },
    { "kang", "康" },
    { "kao", "考" },
    { "ke", "可刻科克客渇課" },
    { "ken", "肯" },
    { "kong", "空控" },
    { "kou", "口" },
    { "ku", "苦庫" },
    { "kuai", "快塊会會" },
    { "kuang", "況" },
    { "kun", "困" },
    { "kuo", "括拡適" },
    { "la", "拉啦落" },
    { "lai", "来來頼" },
    { "lao", "老絡落" },
    { "le", "了楽樂" },
    { "lei", "類" },
    { "leng", "冷" },
    { "li", "力立利理例礼離麗裡勵歷" },
    { "lian", "連練臉聯" },
    { "liang", "良量涼兩両" },
    { "liao", "料" },
    { "lie", "列" },
    { "lin", "林隣賃" },
    { "ling", "另令領" },
    { "liu", "六留流" },
    { "lu", "律路録緑陸履慮" },
    { "lv", "旅" },
    { "lun", "輪論" },
    { "luo", "落絡" },
    { "ma", "媽嗎嘛" },
    { "mai", "買売" },
    { "man", "滿" },
    { "mang", "忙" },
    { "mao", "毛猫貿" },
    { "me", "麼" },
    { "mei", "美妹每沒毎媒" },
    { "men", "們" },
    { "mi", "米密秘" },
    { "mian", "免面勉眠" },
    { "miao", "描" },
    { "min", "民皿" },
    { "ming", "命明名" },
    { "mo", "末模麼" },
    { "mou", "某" },
    { "mu", "母木目模" },
    { "na", "那哪拿內南" },
    { "nan", "男南難" },
    { "nao", "腦" },
    { "ne", "那哪呢" },
    { "nei", "内那哪內" },
    { "neng", "能" },
    { "ni", "你妳呢" },
    { "nian", "年念" },
    { "niang", "娘" },
    { "nin", "您" },
    { "ning", "凝" },
    { "niu", "牛" },
    { "nong", "農濃" },
    { "nu", "女努" },
    { "nuan", "暖" },
    { "o", "" },
    { "ou", "歐" },
    { "pa", "怕" },
    { "pai", "迫派排" },
    { "pan", "判番" },
    { "pang", "旁" },
    { "pei", "配" },
    { "peng", "朋" },
    { "pi", "疲否" },
    { "pian", "片便" },
    { "pin", "品貧" },
    { "ping", "平評" },
    { "po", "迫破泊頗" },
    { "pu", "普僕" },
    { "qi", "起其奇七气期泣企妻契気" },
    { "qian", "嵌浅千前鉛錢針" },
    { "qiang", "強將" },
    { "qiao", "橋繰" },
    { "qie", "且切契" },
    { "qin", "寝勤親" },
    { "qing", "青清情晴輕頃請軽" },
    { "qiu", "求秋球" },
    { "qu", "去取趣曲區" },
    { "quan", "全犬券" },
    { "que", "缺確卻" },
    { "ran", "然" },
    { "rang", "讓" },
    { "re", "熱" },
    { "ren", "人任認" },
    { "reng", "仍" },
    { "ri", "日" },
    { "rong", "容" },
    { "rou", "弱若肉" },
    { "ru", "如入" },
    { "ruan", "軟" },
    { "sai", "賽" },
    { "san", "三" },
    { "sao", "騒繰" },
    { "se", "色" },
    { "sen", "森" },
    { "sha", "砂" },
    { "shan", "善山單" },
    { "shang", "上尚商" },
    { "shao", "少紹" },
    { "shaung", "雙" },
    { "she", "社射設捨渉" },
    { "shei", "誰" },
    { "shen", "什申深甚身伸沈神" },
    { "sheng", "生声昇勝乗聲" },
    { "shi", "是失示食时事式十石施使世实史室市始柿氏士仕拭時視師試適実實識" },
    { "shou", "手首守受授" },
    { "shu", "束数暑殊樹書屬輸術" },
    { "shui", "水説說誰" },
    { "shuo", "数説說" },
    { "si", "思寺司四私似死価" },
    { "song", "送" },
    { "su", "速宿素蘇訴" },
    { "suan", "算酸" },
    { "sui", "隨雖歲歳" },
    { "sun", "孫" },
    { "suo", "所" },
    { "ta", "她他它牠" },
    { "tai", "太台態臺" },
    { "tan", "探談曇" },
    { "tang", "糖" },
    { "tao", "桃逃套討" },
    { "te", "特" },
    { "ti", "体提替題體戻" },
    { "tian", "天田" },
    { "tiao", "条條調" },
    { "tie", "鉄" },
    { "ting", "停庭聽町" },
    { "tong", "同童通痛统統" },
    { "tou", "投透頭" },
    { "tu", "土徒茶図" },
    { "tuan", "團" },
    { "tui", "推退" },
    { "tuo", "脱駄" },
    { "u", "" },
    { "v", "" },
    { "wai", "外" },
    { "wan", "完万玩晩腕灣" },
    { "wang", "忘望亡往網" },
    { "wei", "危位未味委為謂維違圍" },
    { "wen", "文温問聞" },
    { "wo", "我" },
    { "wu", "午物五無屋亡鳥務汚" },
    { "xi", "夕息西洗喜系昔席希析嬉膝細習係" },
    { "xia", "下夏狭暇" },
    { "xian", "先限嫌洗現見線顯" },
    { "xiang", "向相香像想象降項詳響" },
    { "xiao", "小笑消效校削咲" },
    { "xie", "写携些解邪械協謝寫契" },
    { "xin", "心信新辛" },
    { "xing", "行形性幸型星興" },
    { "xiong", "兄胸" },
    { "xiu", "休秀修" },
    { "xu", "須需許續緒続" },
    { "xuan", "選懸" },
    { "xue", "学雪削靴學" },
    { "xun", "訓訊" },
    { "ya", "呀押壓" },
    { "yan", "言顔研煙嚴厳験驗塩" },
    { "yang", "央洋陽樣様" },
    { "yao", "要揺腰薬曜" },
    { "ye", "也野夜邪業葉" },
    { "yi", "一已亦依以移意医易伊役異億義議藝醫訳" },
    { "yin", "因引音飲銀" },
    { "ying", "英迎影映應營営" },
    { "yong", "永用泳擁" },
    { "you", "又有右友由尤油遊郵誘優" },
    { "yu", "予育余雨浴欲愈御宇域語於魚與込" },
    { "yuan", "元原源院員円園遠猿願" },
    { "yue", "月越約楽" },
    { "yun", "雲伝運" },
    { "za", "雑" },
    { "zai", "在再載災" },
    { "zang", "蔵" },
    { "zao", "早造" },
    { "ze", "則擇責" },
    { "zen", "怎" },
    { "zeng", "曾增増" },
    { "zha", "札" },
    { "zhai", "宅擇" },
    { "zhan", "站展戰戦" },
    { "zhang", "丈長障帳張" },
    { "zhao", "找着朝招" },
    { "zhe", "者這" },
    { "zhen", "真震針" },
    { "zheng", "正整争政爭" },
    { "zhi", "之只知支止制至治直指值置智値紙製質誌織隻識職執" },
    { "zhong", "中种終重種眾" },
    { "zhou", "周州昼宙洲週" },
    { "zhu", "助主住柱株祝逐注著諸屬術" },
    { "zhuan", "专專転" },
    { "zhuang", "状狀" },
    { "zhui", "追" },
    { "zhun", "準" },
    { "zhuo", "着" },
    { "zi", "子自字姉資" },
    { "zong", "總" },
    { "zuo", "左做昨坐座作" },
    { "zu", "足祖族卒組" },
    { "zui", "最酔" },
    { "zou", "走" },
    {NULL, NULL}
};
#endif

/**********************
 *      MACROS
 **********************/

/**********************
 *   GLOBAL FUNCTIONS
 **********************/
ltd_obj_t * ltd_ime_pinyin_create(ltd_obj_t * parent)
{
    LTD_LOG_INFO("begin");
    ltd_obj_t * obj = ltd_obj_class_create_obj(MY_CLASS, parent);
    ltd_obj_class_init_obj(obj);
    return obj;
}

/*=====================
 * Setter functions
 *====================*/

void ltd_ime_pinyin_set_keyboard(ltd_obj_t * obj, ltd_obj_t * kb)
{
    if(kb) {
        LTD_ASSERT_OBJ(kb, &ltd_keyboard_class);
    }

    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;

    pinyin_ime->kb = kb;
    ltd_obj_set_parent(obj, ltd_obj_get_parent(kb));
    ltd_obj_set_parent(pinyin_ime->cand_panel, ltd_obj_get_parent(kb));
    ltd_obj_add_event_cb(pinyin_ime->kb, ltd_ime_pinyin_kb_event, GUI_EVENT_VALUE_CHANGED, obj);
    ltd_obj_align_to(pinyin_ime->cand_panel, pinyin_ime->kb, LTD_ALIGN_OUT_TOP_MID, 0, 0);
}

void ltd_ime_pinyin_set_dict(ltd_obj_t * obj, ltd_pinyin_dict_t * dict)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    init_pinyin_dict(obj, dict);
}

void ltd_ime_pinyin_set_mode(ltd_obj_t * obj, ltd_ime_pinyin_mode_t mode)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);
    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;

    LTD_ASSERT_OBJ(pinyin_ime->kb, &ltd_keyboard_class);

    pinyin_ime->mode = mode;

#ifdef CONFIG_IME_PINYIN_USE_K9_MODE
    if(pinyin_ime->mode == LTD_IME_PINYIN_MODE_K9) {
        pinyin_k9_init_data(obj);
        ltd_keyboard_set_map(pinyin_ime->kb, LTD_KEYBOARD_MODE_USER_1, (const char **)ltd_btnm_def_pinyin_k9_map,
                            default_kb_ctrl_k9_map);
        ltd_keyboard_set_mode(pinyin_ime->kb, LTD_KEYBOARD_MODE_USER_1);
    }
#endif
}

/*=====================
 * Getter functions
 *====================*/

ltd_obj_t * ltd_ime_pinyin_get_kb(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;

    return pinyin_ime->kb;
}

ltd_obj_t * ltd_ime_pinyin_get_cand_panel(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;

    return pinyin_ime->cand_panel;
}

const ltd_pinyin_dict_t * ltd_ime_pinyin_get_dict(ltd_obj_t * obj)
{
    LTD_ASSERT_OBJ(obj, MY_CLASS);

    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;

    return pinyin_ime->dict;
}

/*=====================
 * Other functions
 *====================*/

/**********************
 *   STATIC FUNCTIONS
 **********************/

static void ltd_ime_pinyin_constructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    LTD_TRACE_OBJ_CREATE("begin");

    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;

    uint16_t py_str_i = 0;
    uint16_t btnm_i = 0;
    for(btnm_i = 0; btnm_i < (CONFIG_IME_PINYIN_CAND_TEXT_NUM + 3); btnm_i++) {
        if(btnm_i == 0) {
            ltd_btnm_def_pinyin_sel_map[btnm_i] = "<";
        }
        else if(btnm_i == (CONFIG_IME_PINYIN_CAND_TEXT_NUM + 1)) {
            ltd_btnm_def_pinyin_sel_map[btnm_i] = ">";
        }
        else if(btnm_i == (CONFIG_IME_PINYIN_CAND_TEXT_NUM + 2)) {
            ltd_btnm_def_pinyin_sel_map[btnm_i] = "";
        }
        else {
            ltd_pinyin_cand_str[py_str_i][0] = ' ';
            ltd_btnm_def_pinyin_sel_map[btnm_i] = ltd_pinyin_cand_str[py_str_i];
            py_str_i++;
        }
    }

    pinyin_ime->mode = LTD_IME_PINYIN_MODE_K26;
    pinyin_ime->py_page = 0;
    pinyin_ime->ta_count = 0;
    pinyin_ime->cand_num = 0;
    memset(pinyin_ime->input_char, 0, sizeof(pinyin_ime->input_char));
    memset(pinyin_ime->py_num, 0, sizeof(pinyin_ime->py_num));
    memset(pinyin_ime->py_pos, 0, sizeof(pinyin_ime->py_pos));

    ltd_obj_add_flag(obj, LTD_OBJ_FLAG_HIDDEN);

#if CONFIG_IME_PINYIN_USE_DEFAULT_DICT
    init_pinyin_dict(obj, ltd_ime_pinyin_def_dict);
#endif

    /* Init pinyin_ime->cand_panel */
    pinyin_ime->cand_panel = ltd_buttonmatrix_create(ltd_obj_get_parent(obj));
    ltd_buttonmatrix_set_map(pinyin_ime->cand_panel, (const char **)ltd_btnm_def_pinyin_sel_map);
    ltd_obj_set_size(pinyin_ime->cand_panel, LTD_PCT(100), LTD_PCT(5));
    ltd_obj_add_flag(pinyin_ime->cand_panel, LTD_OBJ_FLAG_HIDDEN);

    ltd_buttonmatrix_set_one_checked(pinyin_ime->cand_panel, true);
    ltd_obj_remove_flag(pinyin_ime->cand_panel, LTD_OBJ_FLAG_CLICK_FOCUSABLE);

    /* Set cand_panel style*/
    // Default style
    ltd_obj_set_style_bg_opa(pinyin_ime->cand_panel, LTD_OPA_0, 0);
    ltd_obj_set_style_border_width(pinyin_ime->cand_panel, 0, 0);
    ltd_obj_set_style_pad_all(pinyin_ime->cand_panel, 8, 0);
    ltd_obj_set_style_pad_gap(pinyin_ime->cand_panel, 0, 0);
    ltd_obj_set_style_radius(pinyin_ime->cand_panel, 0, 0);
    ltd_obj_set_style_pad_gap(pinyin_ime->cand_panel, 0, 0);
    ltd_obj_set_style_base_dir(pinyin_ime->cand_panel, LTD_BASE_DIR_LTR, 0);

    // LTD_PART_ITEMS style
    ltd_obj_set_style_radius(pinyin_ime->cand_panel, 12, LTD_PART_ITEMS);
    ltd_obj_set_style_bg_color(pinyin_ime->cand_panel, ltd_color_white(), LTD_PART_ITEMS);
    ltd_obj_set_style_bg_opa(pinyin_ime->cand_panel, LTD_OPA_0, LTD_PART_ITEMS);
    ltd_obj_set_style_shadow_opa(pinyin_ime->cand_panel, LTD_OPA_0, LTD_PART_ITEMS);

    // LTD_PART_ITEMS | LTD_STATE_PRESSED style
    ltd_obj_set_style_bg_opa(pinyin_ime->cand_panel, LTD_OPA_COVER, LTD_PART_ITEMS | LTD_STATE_PRESSED);
    ltd_obj_set_style_bg_color(pinyin_ime->cand_panel, ltd_color_white(), LTD_PART_ITEMS | LTD_STATE_PRESSED);

    /* event handler */
    ltd_obj_add_event_cb(pinyin_ime->cand_panel, ltd_ime_pinyin_cand_panel_event, GUI_EVENT_VALUE_CHANGED, obj);
    ltd_obj_add_event_cb(obj, ltd_ime_pinyin_style_change_event, GUI_EVENT_STYLE_CHANGED, NULL);

#ifdef CONFIG_IME_PINYIN_USE_K9_MODE
    pinyin_ime->k9_input_str_len = 0;
    pinyin_ime->k9_py_ll_pos = 0;
    pinyin_ime->k9_legal_py_count = 0;
    memset(pinyin_ime->k9_input_str, 0, LTD_IME_PINYIN_K9_MAX_INPUT);

    pinyin_k9_init_data(obj);

    ltd_ll_init(&(pinyin_ime->k9_legal_py_ll), sizeof(ime_pinyin_k9_py_str_t));
#endif
}

static void ltd_ime_pinyin_destructor(const ltd_obj_class_t * class_p, ltd_obj_t * obj)
{
    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;

    if(ltd_obj_is_valid(pinyin_ime->kb))
        ltd_obj_delete(pinyin_ime->kb);

    if(ltd_obj_is_valid(pinyin_ime->cand_panel))
        ltd_obj_delete(pinyin_ime->cand_panel);
}

static void ltd_ime_pinyin_kb_event(ltd_event_t * e)
{
    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * kb = ltd_event_get_current_target(e);
    ltd_obj_t * obj = ltd_event_get_user_data(e);

    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;

#ifdef CONFIG_IME_PINYIN_USE_K9_MODE
    static const char * k9_py_map[8] = {"abc", "def", "ghi", "jkl", "mno", "pqrs", "tuv", "wxyz"};
#endif

    if(code == GUI_EVENT_VALUE_CHANGED) {
        uint16_t btn_id  = ltd_buttonmatrix_get_selected_button(kb);
        if(btn_id == LTD_BUTTONMATRIX_BUTTON_NONE) return;

        const char * txt = ltd_buttonmatrix_get_button_text(kb, ltd_buttonmatrix_get_selected_button(kb));
        if(txt == NULL) return;

        ltd_obj_t * ta = ltd_keyboard_get_textarea(pinyin_ime->kb);

#ifdef CONFIG_IME_PINYIN_USE_K9_MODE
        if(pinyin_ime->mode == LTD_IME_PINYIN_MODE_K9) {

            uint16_t tmp_button_str_len = strlen(pinyin_ime->input_char);
            if((btn_id >= 16) && (tmp_button_str_len > 0) && (btn_id < (16 + CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM))) {
                memset(pinyin_ime->input_char, 0, sizeof(pinyin_ime->input_char));
                strcat(pinyin_ime->input_char, txt);
                pinyin_input_proc(obj);

                for(int index = 0; index < (pinyin_ime->ta_count + tmp_button_str_len); index++) {
                    ltd_input_delete_char(ta);
                }

                pinyin_ime->ta_count = tmp_button_str_len;
                pinyin_ime->k9_input_str_len = tmp_button_str_len;
                ltd_input_add_text(ta, pinyin_ime->input_char);

                return;
            }
        }
#endif

        if(strcmp(txt, "Enter") == 0 || strcmp(txt, LTD_SYMBOL_NEW_LINE) == 0) {
            pinyin_ime_clear_data(obj);
            ltd_obj_add_flag(pinyin_ime->cand_panel, LTD_OBJ_FLAG_HIDDEN);
        }
        else if(strcmp(txt, LTD_SYMBOL_BACKSPACE) == 0) {
            // del input char
            if(pinyin_ime->ta_count > 0) {
                if(pinyin_ime->mode == LTD_IME_PINYIN_MODE_K26)
                    pinyin_ime->input_char[pinyin_ime->ta_count - 1] = '\0';
#ifdef CONFIG_IME_PINYIN_USE_K9_MODE
                else
                    pinyin_ime->k9_input_str[pinyin_ime->ta_count - 1] = '\0';
#endif

                pinyin_ime->ta_count--;
                if(pinyin_ime->ta_count <= 0) {
                    pinyin_ime_clear_data(obj);
                    ltd_obj_add_flag(pinyin_ime->cand_panel, LTD_OBJ_FLAG_HIDDEN);
                }
                else if(pinyin_ime->mode == LTD_IME_PINYIN_MODE_K26) {
                    pinyin_input_proc(obj);
                }
#ifdef CONFIG_IME_PINYIN_USE_K9_MODE
                else if(pinyin_ime->mode == LTD_IME_PINYIN_MODE_K9) {
                    pinyin_ime->k9_input_str_len = strlen(pinyin_ime->input_char) - 1;
                    pinyin_k9_get_legal_py(obj, pinyin_ime->k9_input_str, k9_py_map);
                    pinyin_k9_fill_cand(obj);
                    pinyin_input_proc(obj);
                    pinyin_ime->ta_count--;
                }
#endif
            }
        }
        else if((strcmp(txt, "ABC") == 0) || (strcmp(txt, "abc") == 0) || (strcmp(txt, "1#") == 0) ||
                (strcmp(txt, LTD_SYMBOL_OK) == 0)) {
            pinyin_ime_clear_data(obj);
            return;
        }
        else if(strcmp(txt, "123") == 0) {
            for(uint16_t i = 0; i < strlen(txt); i++)
                ltd_input_delete_char(ta);

            pinyin_ime_clear_data(obj);
            ltd_input_set_cursor_pos(ta, LTD_INPUT_CURSOR_LAST);
            ltd_ime_pinyin_set_mode(obj, LTD_IME_PINYIN_MODE_K9_NUMBER);
            ltd_keyboard_set_mode(kb, LTD_KEYBOARD_MODE_NUMBER);
            ltd_obj_add_flag(pinyin_ime->cand_panel, LTD_OBJ_FLAG_HIDDEN);
        }
        else if(strcmp(txt, LTD_SYMBOL_KEYBOARD) == 0) {
            if(pinyin_ime->mode == LTD_IME_PINYIN_MODE_K26) {
                ltd_ime_pinyin_set_mode(obj, LTD_IME_PINYIN_MODE_K9);
            }
            else if(pinyin_ime->mode == LTD_IME_PINYIN_MODE_K9) {
                ltd_ime_pinyin_set_mode(obj, LTD_IME_PINYIN_MODE_K26);
                ltd_keyboard_set_mode(pinyin_ime->kb, LTD_KEYBOARD_MODE_TEXT_LOWER);
            }
            else if(pinyin_ime->mode == LTD_IME_PINYIN_MODE_K9_NUMBER) {
                ltd_ime_pinyin_set_mode(obj, LTD_IME_PINYIN_MODE_K9);
            }
            pinyin_ime_clear_data(obj);
        }
        else if((pinyin_ime->mode == LTD_IME_PINYIN_MODE_K26) && ((txt[0] >= 'a' && txt[0] <= 'z') || (txt[0] >= 'A' && txt[0] <= 'Z'))) {
            strcat(pinyin_ime->input_char, txt);
            pinyin_input_proc(obj);
            pinyin_ime->ta_count++;
        }
#ifdef CONFIG_IME_PINYIN_USE_K9_MODE
        else if((pinyin_ime->mode == LTD_IME_PINYIN_MODE_K9) && (txt[0] >= 'a' && txt[0] <= 'z')) {
            for(uint16_t i = 0; i < 8; i++) {
                if((strcmp(txt, k9_py_map[i]) == 0) || (strcmp(txt, "abc ") == 0)) {
                    if(strcmp(txt, "abc ") == 0)    pinyin_ime->k9_input_str_len += strlen(k9_py_map[i]) + 1;
                    else                            pinyin_ime->k9_input_str_len += strlen(k9_py_map[i]);
                    pinyin_ime->k9_input_str[pinyin_ime->ta_count] = 50 + i;
                    pinyin_ime->k9_input_str[pinyin_ime->ta_count + 1] = '\0';

                    break;
                }
            }
            pinyin_k9_get_legal_py(obj, pinyin_ime->k9_input_str, k9_py_map);
            pinyin_k9_fill_cand(obj);
            pinyin_input_proc(obj);
        }
        else if(strcmp(txt, LTD_SYMBOL_LEFT) == 0) {
            pinyin_k9_cand_page_proc(obj, 0);
        }
        else if(strcmp(txt, LTD_SYMBOL_RIGHT) == 0) {
            pinyin_k9_cand_page_proc(obj, 1);
        }
#endif
    }
}

static void ltd_ime_pinyin_cand_panel_event(ltd_event_t * e)
{
    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * cand_panel = ltd_event_get_current_target(e);
    ltd_obj_t * obj = (ltd_obj_t *)ltd_event_get_user_data(e);

    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;

    if(code == GUI_EVENT_VALUE_CHANGED) {
        ltd_obj_t * ta = ltd_keyboard_get_textarea(pinyin_ime->kb);
        if(ta == NULL) return;

        uint32_t id = ltd_buttonmatrix_get_selected_button(cand_panel);
        if(id == LTD_BUTTONMATRIX_BUTTON_NONE) {
            return;
        }
        else if(id == 0) {
            pinyin_page_proc(obj, 0);
            return;
        }
        else if(id == (CONFIG_IME_PINYIN_CAND_TEXT_NUM + 1)) {
            pinyin_page_proc(obj, 1);
            return;
        }

        const char * txt = ltd_buttonmatrix_get_button_text(cand_panel, id);
        uint16_t index = 0;
        for(index = 0; index < pinyin_ime->ta_count; index++)
            ltd_input_delete_char(ta);

        ltd_input_add_text(ta, txt);

        pinyin_ime_clear_data(obj);
    }
}

static void pinyin_input_proc(ltd_obj_t * obj)
{
    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;

    pinyin_ime->cand_str = pinyin_search_matching(obj, pinyin_ime->input_char, &pinyin_ime->cand_num);
    if(pinyin_ime->cand_str == NULL) {
        return;
    }

    pinyin_ime->py_page = 0;

    for(uint8_t i = 0; i < CONFIG_IME_PINYIN_CAND_TEXT_NUM; i++) {
        memset(ltd_pinyin_cand_str[i], 0x00, sizeof(ltd_pinyin_cand_str[i]));
        ltd_pinyin_cand_str[i][0] = ' ';
    }

    // fill buf
    for(uint8_t i = 0; (i < pinyin_ime->cand_num && i < CONFIG_IME_PINYIN_CAND_TEXT_NUM); i++) {
        for(uint8_t j = 0; j < 3; j++) {
            ltd_pinyin_cand_str[i][j] = pinyin_ime->cand_str[i * 3 + j];
        }
    }

    ltd_obj_remove_flag(pinyin_ime->cand_panel, LTD_OBJ_FLAG_HIDDEN);
}

static void pinyin_page_proc(ltd_obj_t * obj, uint16_t dir)
{
    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;
    uint16_t page_num = pinyin_ime->cand_num / CONFIG_IME_PINYIN_CAND_TEXT_NUM;
    uint16_t remainder = pinyin_ime->cand_num % CONFIG_IME_PINYIN_CAND_TEXT_NUM;

    if(!pinyin_ime->cand_str) return;

    if(dir == 0) {
        if(pinyin_ime->py_page) {
            pinyin_ime->py_page--;
        }
    }
    else {
        if(remainder == 0) {
            page_num -= 1;
        }
        if(pinyin_ime->py_page < page_num) {
            pinyin_ime->py_page++;
        }
        else return;
    }

    for(uint8_t i = 0; i < CONFIG_IME_PINYIN_CAND_TEXT_NUM; i++) {
        memset(ltd_pinyin_cand_str[i], 0x00, sizeof(ltd_pinyin_cand_str[i]));
        ltd_pinyin_cand_str[i][0] = ' ';
    }

    // fill buf
    uint16_t offset = pinyin_ime->py_page * (3 * CONFIG_IME_PINYIN_CAND_TEXT_NUM);
    for(uint8_t i = 0; (i < pinyin_ime->cand_num && i < CONFIG_IME_PINYIN_CAND_TEXT_NUM); i++) {
        if((remainder > 0) && (pinyin_ime->py_page == page_num)) {
            if(i > remainder)
                break;
        }
        for(uint8_t j = 0; j < 3; j++) {
            ltd_pinyin_cand_str[i][j] = pinyin_ime->cand_str[offset + (i * 3) + j];
        }
    }
}

static void ltd_ime_pinyin_style_change_event(ltd_event_t * e)
{
    ltd_gui_event_code_t code = ltd_event_get_code(e);
    ltd_obj_t * obj = ltd_event_get_current_target(e);

    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;

    if(code == GUI_EVENT_STYLE_CHANGED) {
        const ltd_font_t * font = ltd_obj_get_style_text_font(obj, LTD_PART_MAIN);
        ltd_obj_set_style_text_font(pinyin_ime->cand_panel, font, 0);
    }
}

static void init_pinyin_dict(ltd_obj_t * obj, const ltd_pinyin_dict_t * dict)
{
    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;

    char headletter = 'a';
    uint16_t offset_sum = 0;
    uint16_t offset_count = 0;
    uint16_t letter_calc = 0;

    pinyin_ime->dict = dict;

    for(uint16_t i = 0; ; i++) {
        if((NULL == (dict[i].py)) || (NULL == (dict[i].py_mb))) {
            headletter = dict[i - 1].py[0];
            letter_calc = headletter - 'a';
            pinyin_ime->py_num[letter_calc] = offset_count;
            break;
        }

        if(headletter == (dict[i].py[0])) {
            offset_count++;
        }
        else {
            headletter = dict[i].py[0];
            letter_calc = headletter - 'a';
            pinyin_ime->py_num[letter_calc - 1] = offset_count;
            offset_sum += offset_count;
            pinyin_ime->py_pos[letter_calc] = offset_sum;

            offset_count = 1;
        }
    }
}

static char * pinyin_search_matching(ltd_obj_t * obj, char * py_str, uint16_t * cand_num)
{
    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;

    const ltd_pinyin_dict_t * cpHZ;
    uint8_t index, len = 0, offset;
    volatile uint8_t count = 0;

    if(*py_str == '\0')    return NULL;
    if(*py_str == 'i')     return NULL;
    if(*py_str == 'u')     return NULL;
    if(*py_str == 'v')     return NULL;
    if(*py_str == ' ')     return NULL;

    offset = py_str[0] - 'a';
    len = strlen(py_str);

    cpHZ  = &pinyin_ime->dict[pinyin_ime->py_pos[offset]];
    count = pinyin_ime->py_num[offset];

    while(count--) {
        for(index = 0; index < len; index++) {
            if(*(py_str + index) != *((cpHZ->py) + index)) {
                break;
            }
        }

        // perfect match
        if(len == 1 || index == len) {
            // The Chinese character in UTF-8 encoding format is 3 bytes
            * cand_num = strlen((const char *)(cpHZ->py_mb)) / 3;
            return (char *)(cpHZ->py_mb);
        }
        cpHZ++;
    }
    return NULL;
}

static void pinyin_ime_clear_data(ltd_obj_t * obj)
{
    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;

#ifdef CONFIG_IME_PINYIN_USE_K9_MODE
    if(pinyin_ime->mode == LTD_IME_PINYIN_MODE_K9) {
        pinyin_ime->k9_input_str_len = 0;
        pinyin_ime->k9_py_ll_pos = 0;
        pinyin_ime->k9_legal_py_count = 0;
        memset(pinyin_ime->k9_input_str, 0, LTD_IME_PINYIN_K9_MAX_INPUT);
        memset(ltd_pinyin_k9_cand_str, 0, sizeof(ltd_pinyin_k9_cand_str));
        for(uint8_t i = 0; i < CONFIG_IME_PINYIN_CAND_TEXT_NUM; i++) {
            strcpy(ltd_pinyin_k9_cand_str[i], " ");
        }
        strcpy(ltd_pinyin_k9_cand_str[CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM], LTD_SYMBOL_RIGHT"\0");
        strcpy(ltd_pinyin_k9_cand_str[CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM + 1], "\0");
        ltd_buttonmatrix_set_map(pinyin_ime->kb, (const char **)ltd_btnm_def_pinyin_k9_map);
    }
#endif

    pinyin_ime->ta_count = 0;
    for(uint8_t i = 0; i < CONFIG_IME_PINYIN_CAND_TEXT_NUM; i++) {
        memset(ltd_pinyin_cand_str[i], 0x00, sizeof(ltd_pinyin_cand_str[i]));
        ltd_pinyin_cand_str[i][0] = ' ';
    }
    memset(pinyin_ime->input_char, 0, sizeof(pinyin_ime->input_char));

    ltd_obj_add_flag(pinyin_ime->cand_panel, LTD_OBJ_FLAG_HIDDEN);
}

#ifdef CONFIG_IME_PINYIN_USE_K9_MODE
static void pinyin_k9_init_data(ltd_obj_t * obj)
{
    uint16_t py_str_i = 0;
    uint16_t btnm_i = 0;
    for(btnm_i = 19; btnm_i < (CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM + 21); btnm_i++) {
        if(py_str_i == CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM) {
            strcpy(ltd_pinyin_k9_cand_str[py_str_i], LTD_SYMBOL_RIGHT"\0");
        }
        else if(py_str_i == CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM + 1) {
            strcpy(ltd_pinyin_k9_cand_str[py_str_i], "\0");
        }
        else {
            strcpy(ltd_pinyin_k9_cand_str[py_str_i], " \0");
        }

        ltd_btnm_def_pinyin_k9_map[btnm_i] = ltd_pinyin_k9_cand_str[py_str_i];
        py_str_i++;
    }

    default_kb_ctrl_k9_map[0]  = LTD_BUTTONMATRIX_CTRL_CHECKED | 1;
    default_kb_ctrl_k9_map[1]  = LTD_BUTTONMATRIX_CTRL_NO_REPEAT | LTD_BUTTONMATRIX_CTRL_CLICK_TRIG | 1;
    default_kb_ctrl_k9_map[4]  = LTD_BUTTONMATRIX_CTRL_CHECKED | 1;
    default_kb_ctrl_k9_map[5]  = LTD_BUTTONMATRIX_CTRL_CHECKED | 1;
    default_kb_ctrl_k9_map[9]  = LTD_KEYBOARD_CTRL_BUTTON_FLAGS | 1;
    default_kb_ctrl_k9_map[10] = LTD_BUTTONMATRIX_CTRL_CHECKED | 1;
    default_kb_ctrl_k9_map[14] = LTD_BUTTONMATRIX_CTRL_CHECKED | 1;
    default_kb_ctrl_k9_map[15] = LTD_BUTTONMATRIX_CTRL_CHECKED | 1;
    default_kb_ctrl_k9_map[CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM + 16] = LTD_BUTTONMATRIX_CTRL_CHECKED | 1;
}

static void pinyin_k9_get_legal_py(ltd_obj_t * obj, char * k9_input, const char * py9_map[])
{
    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;

    uint16_t len = strlen(k9_input);

    if((len == 0) || (len >= LTD_IME_PINYIN_K9_MAX_INPUT)) {
        return;
    }

    char py_comp[LTD_IME_PINYIN_K9_MAX_INPUT] = {0};
    int mark[LTD_IME_PINYIN_K9_MAX_INPUT] = {0};
    int index = 0;
    int flag = 0;
    uint16_t count = 0;

    uint32_t ll_len = 0;
    ime_pinyin_k9_py_str_t * ll_index = NULL;

    ll_len = ltd_ll_get_len(&pinyin_ime->k9_legal_py_ll);
    ll_index = ltd_ll_get_head(&pinyin_ime->k9_legal_py_ll);

    while(index != -1) {
        if(index == len) {
            if(pinyin_k9_is_valid_py(obj, py_comp)) {
                if((count >= ll_len) || (ll_len == 0)) {
                    ll_index = ltd_ll_ins_tail(&pinyin_ime->k9_legal_py_ll);
                    strcpy(ll_index->py_str, py_comp);
                }
                else if((count < ll_len)) {
                    strcpy(ll_index->py_str, py_comp);
                    ll_index = ltd_ll_get_next(&pinyin_ime->k9_legal_py_ll, ll_index);
                }
                count++;
            }
            index--;
        }
        else {
            flag = mark[index];
            if((size_t)flag < strlen(py9_map[k9_input[index] - '2'])) {
                py_comp[index] = py9_map[k9_input[index] - '2'][flag];
                mark[index] = mark[index] + 1;
                index++;
            }
            else {
                mark[index] = 0;
                index--;
            }
        }
    }

    if(count > 0) {
        pinyin_ime->ta_count++;
        pinyin_ime->k9_legal_py_count = count;
    }
}

/*true: visible; false: not visible*/
static bool pinyin_k9_is_valid_py(ltd_obj_t * obj, char * py_str)
{
    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;

    const ltd_pinyin_dict_t * cpHZ = NULL;
    uint8_t index = 0, len = 0, offset = 0;
    volatile uint8_t count = 0;

    if(*py_str == '\0')    return false;
    if(*py_str == 'i')     return false;
    if(*py_str == 'u')     return false;
    if(*py_str == 'v')     return false;

    offset = py_str[0] - 'a';
    len = strlen(py_str);

    cpHZ  = &pinyin_ime->dict[pinyin_ime->py_pos[offset]];
    count = pinyin_ime->py_num[offset];

    while(count--) {
        for(index = 0; index < len; index++) {
            if(*(py_str + index) != *((cpHZ->py) + index)) {
                break;
            }
        }

        // perfect match
        if(len == 1 || index == len) {
            return true;
        }
        cpHZ++;
    }
    return false;
}

static void pinyin_k9_fill_cand(ltd_obj_t * obj)
{
    uint16_t index = 0, tmp_len = 0;
    ime_pinyin_k9_py_str_t * ll_index = NULL;

    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;

    tmp_len = pinyin_ime->k9_legal_py_count;

    if(tmp_len != cand_len) {
        memset(ltd_pinyin_k9_cand_str, 0, sizeof(ltd_pinyin_k9_cand_str));
        strcpy(ltd_pinyin_k9_cand_str[CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM], LTD_SYMBOL_RIGHT"\0");
        strcpy(ltd_pinyin_k9_cand_str[CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM + 1], "\0");
        cand_len = tmp_len;
    }

    ll_index = ltd_ll_get_head(&pinyin_ime->k9_legal_py_ll);
    strcpy(pinyin_ime->input_char, ll_index->py_str);

    for(uint8_t i = 0; i < CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM; i++) {
        strcpy(ltd_pinyin_k9_cand_str[i], " ");
    }

    while(ll_index) {
        if(index >= CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM)
            break;

        if(index < pinyin_ime->k9_legal_py_count) {
            strcpy(ltd_pinyin_k9_cand_str[index], ll_index->py_str);
        }

        ll_index = ltd_ll_get_next(&pinyin_ime->k9_legal_py_ll, ll_index); /*Find the next list*/
        index++;
    }
    pinyin_ime->k9_py_ll_pos = index;

    ltd_obj_t * ta = ltd_keyboard_get_textarea(pinyin_ime->kb);
    for(index = 0; index < pinyin_ime->k9_input_str_len; index++) {
        ltd_input_delete_char(ta);
    }
    pinyin_ime->k9_input_str_len = strlen(pinyin_ime->input_char);
    ltd_input_add_text(ta, pinyin_ime->input_char);
}

static void pinyin_k9_cand_page_proc(ltd_obj_t * obj, uint16_t dir)
{
    ltd_ime_pinyin_t * pinyin_ime = (ltd_ime_pinyin_t *)obj;

    ltd_obj_t * ta = ltd_keyboard_get_textarea(pinyin_ime->kb);
    uint16_t ll_len =  ltd_ll_get_len(&pinyin_ime->k9_legal_py_ll);

    if((ll_len > CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM) && (pinyin_ime->k9_legal_py_count > CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM)) {
        ime_pinyin_k9_py_str_t * ll_index = NULL;
        int count = 0;

        ll_index = ltd_ll_get_head(&pinyin_ime->k9_legal_py_ll);
        while(ll_index) {
            if(count >= pinyin_ime->k9_py_ll_pos)   break;

            ll_index = ltd_ll_get_next(&pinyin_ime->k9_legal_py_ll, ll_index); /*Find the next list*/
            count++;
        }

        if((NULL == ll_index) && (dir == 1))   return;

        memset(ltd_pinyin_k9_cand_str, 0, sizeof(ltd_pinyin_k9_cand_str));
        strcpy(ltd_pinyin_k9_cand_str[CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM], LTD_SYMBOL_RIGHT"\0");
        strcpy(ltd_pinyin_k9_cand_str[CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM + 1], "\0");

        // next page
        if(dir == 1) {
            for(uint8_t i = 0; i < CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM; i++) {
                strcpy(ltd_pinyin_k9_cand_str[i], " ");
            }

            count = 0;
            while(ll_index) {
                if(count >= (CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM - 1))
                    break;

                strcpy(ltd_pinyin_k9_cand_str[count], ll_index->py_str);
                ll_index = ltd_ll_get_next(&pinyin_ime->k9_legal_py_ll, ll_index); /*Find the next list*/
                count++;
            }
            pinyin_ime->k9_py_ll_pos += count - 1;

        }
        // previous page
        else {
            for(uint8_t i = 0; i < CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM; i++) {
                strcpy(ltd_pinyin_k9_cand_str[i], " ");
            }
            count = CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM - 1;
            ll_index = ltd_ll_get_prev(&pinyin_ime->k9_legal_py_ll, ll_index);
            while(ll_index) {
                if(count < 0)  break;

                strcpy(ltd_pinyin_k9_cand_str[count], ll_index->py_str);
                ll_index = ltd_ll_get_prev(&pinyin_ime->k9_legal_py_ll, ll_index); /*Find the previous list*/
                count--;
            }

            if(pinyin_ime->k9_py_ll_pos > CONFIG_IME_PINYIN_K9_CAND_TEXT_NUM)
                pinyin_ime->k9_py_ll_pos -= 1;
        }

        ltd_input_set_cursor_pos(ta, LTD_INPUT_CURSOR_LAST);
    }
}

#endif  /*CONFIG_IME_PINYIN_USE_K9_MODE*/

#endif  /*CONFIG_USE_IME_PINYIN*/
