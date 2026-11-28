#include "lang.h"

#include <cstring>
#include <shlobj.h>
#include <algorithm>
#include <unordered_map>
#include <utility>

namespace dm {

namespace {

UiLang g_lang = UiLang::ZhHans;
bool g_trActive = true;
std::unordered_map<std::wstring, std::wstring> g_cache;

std::wstring langFilePath() {
    wchar_t path[MAX_PATH] = {};
    if (SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, path) != S_OK) return L"";
    std::wstring dir = std::wstring(path) + L"\\DataModelManagementTool";
    CreateDirectoryW(dir.c_str(), nullptr);
    return dir + L"\\ui-language";
}

// ---------------------------------------------------------------- English --
const std::pair<const wchar_t*, const wchar_t*> kEn[] = {
#include "lang_en.inc"
};
// ------------------------------------------------- Traditional (phrases) --
const std::pair<const wchar_t*, const wchar_t*> kHantPhrase[] = {
    { L"数据实体", L"資料實體" }, { L"数据库", L"資料庫" }, { L"数据类型", L"資料類型" },
    { L"数据", L"資料" }, { L"字段颜色", L"欄位顏色" }, { L"字段", L"欄位" },
    { L"主键索引", L"主鍵索引" }, { L"主键", L"主鍵" }, { L"外键", L"外鍵" },
    { L"唯一索引", L"唯一索引" }, { L"普通索引", L"一般索引" },
    { L"变更日志", L"變更日誌" }, { L"日志", L"日誌" },
    { L"词根库", L"詞根庫" }, { L"词根", L"詞根" },
    { L"设置", L"設定" }, { L"保存", L"儲存" }, { L"另存为", L"另存新檔" },
    { L"打开", L"開啟" }, { L"新建", L"新增" }, { L"复制", L"複製" }, { L"粘贴", L"貼上" },
    { L"删除", L"刪除" }, { L"导入", L"匯入" }, { L"导出", L"匯出" },
    { L"生成", L"產生" }, { L"预览", L"預覽" }, { L"选择", L"選擇" },
    { L"确定", L"確定" }, { L"关闭", L"關閉" }, { L"搜索", L"搜尋" },
    { L"撤销", L"復原" }, { L"缩放", L"縮放" }, { L"适应画布", L"適應畫布" },
    { L"画布", L"畫布" }, { L"区域", L"區域" }, { L"关系", L"關聯" },
    { L"默认", L"預設" }, { L"备注", L"備註" }, { L"说明", L"說明" },
    { L"名称", L"名稱" }, { L"类型", L"類型" }, { L"长度", L"長度" },
    { L"快速编辑", L"快速編輯" }, { L"模型报告", L"模型報告" }, { L"脚本", L"腳本" },
    { L"分区", L"分區" }, { L"层级", L"層級" }, { L"逻辑", L"邏輯" },
    { L"图片", L"圖片" }, { L"窗口", L"視窗" }, { L"界面语言", L"介面語言" },
    { L"复杂", L"複雜" }, { L"界面", L"介面" }, { L"后台", L"後台" }, { L"发布", L"發佈" },
    { L"数据表", L"資料表" }, { L"表名", L"表名" }, { L"关系图", L"關聯圖" },
};

// ------------------------------------------------ Traditional (per char) --
const std::pair<wchar_t, wchar_t> kHantChar[] = {
    { L'爱', L'愛' }, { L'碍', L'礙' }, { L'袄', L'襖' }, { L'罢', L'罷' }, { L'办', L'辦' },
    { L'帮', L'幫' }, { L'宝', L'寶' }, { L'报', L'報' }, { L'币', L'幣' }, { L'边', L'邊' },
    { L'变', L'變' }, { L'标', L'標' }, { L'别', L'別' }, { L'滨', L'濱' },
    { L'补', L'補' }, { L'参', L'參' }, { L'残', L'殘' }, { L'灿', L'燦' },
    { L'层', L'層' }, { L'尝', L'嚐' }, { L'长', L'長' }, { L'偿', L'償' }, { L'厂', L'廠' },
    { L'车', L'車' }, { L'尘', L'塵' }, { L'陈', L'陳' }, { L'称', L'稱' }, { L'诚', L'誠' },
    { L'迟', L'遲' }, { L'冲', L'衝' }, { L'丑', L'醜' }, { L'础', L'礎' },
    { L'处', L'處' }, { L'触', L'觸' }, { L'传', L'傳' }, { L'创', L'創' }, { L'纯', L'純' },
    { L'词', L'詞' }, { L'辞', L'辭' }, { L'从', L'從' }, { L'丛', L'叢' }, { L'错', L'錯' },
    { L'达', L'達' }, { L'带', L'帶' }, { L'贷', L'貸' }, { L'单', L'單' }, { L'担', L'擔' },
    { L'胆', L'膽' }, { L'弹', L'彈' }, { L'当', L'當' }, { L'党', L'黨' }, { L'档', L'檔' },
    { L'导', L'導' }, { L'灯', L'燈' }, { L'邓', L'鄧' }, { L'敌', L'敵' }, { L'递', L'遞' },
    { L'点', L'點' }, { L'电', L'電' }, { L'顶', L'頂' }, { L'订', L'訂' }, { L'东', L'東' },
    { L'动', L'動' }, { L'冻', L'凍' }, { L'栋', L'棟' }, { L'独', L'獨' }, { L'读', L'讀' },
    { L'赌', L'賭' }, { L'镀', L'鍍' }, { L'断', L'斷' }, { L'缎', L'緞' }, { L'队', L'隊' },
    { L'对', L'對' }, { L'吨', L'噸' }, { L'顿', L'頓' }, { L'夺', L'奪' }, { L'堕', L'墮' },
    { L'鹅', L'鵝' }, { L'额', L'額' }, { L'恶', L'惡' }, { L'儿', L'兒' }, { L'尔', L'爾' },
    { L'发', L'發' }, { L'罚', L'罰' }, { L'阀', L'閥' }, { L'范', L'範' }, { L'访', L'訪' },
    { L'纺', L'紡' }, { L'飞', L'飛' }, { L'废', L'廢' }, { L'费', L'費' }, { L'坟', L'墳' },
    { L'奋', L'奮' }, { L'粪', L'糞' }, { L'风', L'風' }, { L'冯', L'馮' }, { L'凤', L'鳳' },
    { L'妇', L'婦' }, { L'复', L'復' }, { L'负', L'負' }, { L'讣', L'訃' }, { L'该', L'該' },
    { L'盖', L'蓋' }, { L'纲', L'綱' }, { L'钢', L'鋼' }, { L'岗', L'崗' },
    { L'钢', L'鋼' }, { L'个', L'個' }, { L'给', L'給' }, { L'巩', L'鞏' }, { L'沟', L'溝' },
    { L'构', L'構' }, { L'购', L'購' }, { L'够', L'夠' }, { L'蛊', L'蠱' }, { L'顾', L'顧' },
    { L'刮', L'颳' }, { L'关', L'關' }, { L'观', L'觀' }, { L'馆', L'館' }, { L'惯', L'慣' },
    { L'贯', L'貫' }, { L'广', L'廣' }, { L'归', L'歸' }, { L'龟', L'龜' }, { L'规', L'規' },
    { L'贵', L'貴' }, { L'国', L'國' }, { L'过', L'過' }, { L'骇', L'駭' }, { L'韩', L'韓' },
    { L'汉', L'漢' }, { L'号', L'號' }, { L'鹤', L'鶴' }, { L'横', L'橫' },
    { L'红', L'紅' }, { L'后', L'後' }, { L'胡', L'鬍' }, { L'壶', L'壺' }, { L'护', L'護' },
    { L'沪', L'滬' }, { L'华', L'華' }, { L'划', L'劃' }, { L'画', L'畫' }, { L'话', L'話' },
    { L'怀', L'懷' }, { L'坏', L'壞' }, { L'欢', L'歡' }, { L'环', L'環' }, { L'还', L'還' },
    { L'缓', L'緩' }, { L'换', L'換' }, { L'唤', L'喚' }, { L'黄', L'黃' }, { L'汇', L'匯' },
    { L'会', L'會' }, { L'讳', L'諱' }, { L'贿', L'賄' }, { L'秽', L'穢' }, { L'诲', L'誨' },
    { L'绘', L'繪' }, { L'浑', L'渾' }, { L'货', L'貨' }, { L'祸', L'禍' }, { L'击', L'擊' },
    { L'饥', L'饑' }, { L'机', L'機' }, { L'积', L'積' }, { L'击', L'擊' }, { L'鸡', L'雞' },
    { L'绩', L'績' }, { L'极', L'極' }, { L'辑', L'輯' }, { L'级', L'級' }, { L'几', L'幾' },
    { L'计', L'計' }, { L'记', L'記' }, { L'际', L'際' }, { L'剂', L'劑' }, { L'济', L'濟' },
    { L'继', L'繼' }, { L'价', L'價' }, { L'驾', L'駕' }, { L'歼', L'殲' }, { L'监', L'監' },
    { L'坚', L'堅' }, { L'笺', L'箋' }, { L'检', L'檢' }, { L'减', L'減' }, { L'简', L'簡' },
    { L'见', L'見' }, { L'荐', L'薦' }, { L'贱', L'賤' }, { L'践', L'踐' }, { L'鉴', L'鑑' },
    { L'键', L'鍵' }, { L'箭', L'箭' }, { L'江', L'江' }, { L'将', L'將' }, { L'浆', L'漿' },
    { L'姜', L'薑' }, { L'讲', L'講' }, { L'酱', L'醬' }, { L'胶', L'膠' }, { L'教', L'教' },
    { L'阶', L'階' }, { L'节', L'節' }, { L'杰', L'傑' }, { L'洁', L'潔' }, { L'结', L'結' },
    { L'诫', L'誡' }, { L'届', L'屆' }, { L'紧', L'緊' }, { L'谨', L'謹' }, { L'进', L'進' },
    { L'尽', L'盡' }, { L'劲', L'勁' }, { L'惊', L'驚' }, { L'经', L'經' }, { L'惊', L'驚' },
    { L'静', L'靜' }, { L'竞', L'競' }, { L'敬', L'敬' }, { L'旧', L'舊' }, { L'剧', L'劇' },
    { L'据', L'據' }, { L'惧', L'懼' }, { L'卷', L'捲' }, { L'觉', L'覺' }, { L'决', L'決' },
    { L'绝', L'絕' }, { L'军', L'軍' }, { L'开', L'開' }, { L'凯', L'凱' }, { L'颗', L'顆' },
    { L'课', L'課' }, { L'垦', L'墾' }, { L'恳', L'懇' }, { L'夸', L'誇' }, { L'块', L'塊' },
    { L'亏', L'虧' }, { L'困', L'困' }, { L'扩', L'擴' }, { L'阔', L'闊' }, { L'蜡', L'蠟' },
    { L'腊', L'臘' }, { L'来', L'來' }, { L'蓝', L'藍' }, { L'栏', L'欄' }, { L'拦', L'攔' },
    { L'篮', L'籃' }, { L'兰', L'蘭' }, { L'烂', L'爛' }, { L'劳', L'勞' }, { L'涝', L'澇' },
    { L'乐', L'樂' }, { L'类', L'類' }, { L'泪', L'淚' }, { L'离', L'離' },
    { L'礼', L'禮' }, { L'丽', L'麗' }, { L'厉', L'厲' }, { L'励', L'勵' }, { L'历', L'歷' },
    { L'隶', L'隸' }, { L'联', L'聯' }, { L'怜', L'憐' }, { L'莲', L'蓮' }, { L'练', L'練' },
    { L'炼', L'煉' }, { L'粮', L'糧' }, { L'两', L'兩' }, { L'辆', L'輛' }, { L'疗', L'療' },
    { L'辽', L'遼' }, { L'猎', L'獵' }, { L'临', L'臨' }, { L'邻', L'鄰' }, { L'鳞', L'鱗' },
    { L'灵', L'靈' }, { L'岭', L'嶺' }, { L'领', L'領' }, { L'刘', L'劉' }, { L'龙', L'龍' },
    { L'楼', L'樓' }, { L'卢', L'盧' }, { L'庐', L'廬' }, { L'炉', L'爐' }, { L'鲁', L'魯' },
    { L'陆', L'陸' }, { L'录', L'錄' }, { L'虑', L'慮' }, { L'率', L'率' }, { L'绿', L'綠' },
    { L'峦', L'巒' }, { L'乱', L'亂' }, { L'抡', L'掄' }, { L'轮', L'輪' }, { L'论', L'論' },
    { L'罗', L'羅' }, { L'络', L'絡' }, { L'骆', L'駱' }, { L'妈', L'媽' }, { L'马', L'馬' },
    { L'玛', L'瑪' }, { L'码', L'碼' }, { L'骂', L'罵' }, { L'吗', L'嗎' }, { L'买', L'買' },
    { L'卖', L'賣' }, { L'迈', L'邁' }, { L'麦', L'麥' }, { L'脉', L'脈' }, { L'满', L'滿' },
    { L'猫', L'貓' }, { L'门', L'門' }, { L'闷', L'悶' }, { L'们', L'們' }, { L'蒙', L'蒙' },
    { L'梦', L'夢' }, { L'迷', L'謎' }, { L'弥', L'彌' }, { L'觅', L'覓' }, { L'绵', L'綿' },
    { L'缅', L'緬' }, { L'庙', L'廟' }, { L'灭', L'滅' }, { L'悯', L'憫' },
    { L'鸣', L'鳴' }, { L'铭', L'銘' }, { L'谬', L'謬' }, { L'谋', L'謀' }, { L'亩', L'畝' },
    { L'纳', L'納' }, { L'难', L'難' }, { L'脑', L'腦' }, { L'恼', L'惱' }, { L'闹', L'鬧' },
    { L'内', L'內' }, { L'腻', L'膩' }, { L'酿', L'釀' }, { L'鸟', L'鳥' }, { L'聂', L'聶' },
    { L'宁', L'寧' }, { L'拧', L'擰' }, { L'牛', L'牛' }, { L'纽', L'紐' }, { L'农', L'農' },
    { L'浓', L'濃' }, { L'诺', L'諾' }, { L'盘', L'盤' }, { L'赔', L'賠' }, { L'佩', L'佩' },
    { L'喷', L'噴' }, { L'鹏', L'鵬' }, { L'骗', L'騙' }, { L'飘', L'飄' }, { L'频', L'頻' },
    { L'贫', L'貧' }, { L'苹', L'蘋' }, { L'凭', L'憑' }, { L'评', L'評' }, { L'泼', L'潑' },
    { L'扑', L'撲' }, { L'铺', L'鋪' }, { L'仆', L'僕' }, { L'朴', L'樸' }, { L'谱', L'譜' },
    { L'齐', L'齊' }, { L'骑', L'騎' }, { L'岂', L'豈' }, { L'启', L'啟' }, { L'弃', L'棄' },
    { L'气', L'氣' }, { L'讫', L'訖' }, { L'迁', L'遷' }, { L'佥', L'僉' }, { L'浅', L'淺' },
    { L'谴', L'譴' }, { L'枪', L'槍' }, { L'强', L'強' }, { L'抢', L'搶' }, { L'桥', L'橋' },
    { L'侨', L'僑' }, { L'乔', L'喬' }, { L'窃', L'竊' }, { L'亲', L'親' }, { L'钦', L'欽' },
    { L'轻', L'輕' }, { L'倾', L'傾' }, { L'请', L'請' }, { L'庆', L'慶' }, { L'琼', L'瓊' },
    { L'穷', L'窮' }, { L'区', L'區' }, { L'驱', L'驅' }, { L'趋', L'趨' },
    { L'龋', L'齲' }, { L'权', L'權' }, { L'劝', L'勸' }, { L'却', L'卻' }, { L'确', L'確' },
    { L'让', L'讓' }, { L'扰', L'擾' }, { L'热', L'熱' }, { L'认', L'認' }, { L'韧', L'韌' },
    { L'荣', L'榮' }, { L'绒', L'絨' }, { L'软', L'軟' }, { L'锐', L'銳' }, { L'润', L'潤' },
    { L'洒', L'灑' }, { L'萨', L'薩' }, { L'赛', L'賽' }, { L'伞', L'傘' }, { L'丧', L'喪' },
    { L'扫', L'掃' }, { L'涩', L'澀' }, { L'杀', L'殺' }, { L'刹', L'剎' }, { L'纱', L'紗' },
    { L'筛', L'篩' }, { L'晒', L'曬' }, { L'删', L'刪' }, { L'闪', L'閃' }, { L'陕', L'陝' },
    { L'赡', L'贍' }, { L'伤', L'傷' }, { L'赏', L'賞' }, { L'烧', L'燒' }, { L'绍', L'紹' },
    { L'设', L'設' }, { L'绅', L'紳' }, { L'审', L'審' }, { L'肾', L'腎' }, { L'渗', L'滲' },
    { L'声', L'聲' }, { L'胜', L'勝' }, { L'圣', L'聖' }, { L'师', L'師' }, { L'时', L'時' },
    { L'湿', L'濕' }, { L'实', L'實' }, { L'诗', L'詩' }, { L'试', L'試' }, { L'势', L'勢' },
    { L'视', L'視' }, { L'适', L'適' }, { L'释', L'釋' }, { L'饰', L'飾' }, { L'寿', L'壽' },
    { L'兽', L'獸' }, { L'书', L'書' }, { L'属', L'屬' }, { L'术', L'術' }, { L'树', L'樹' },
    { L'帅', L'帥' }, { L'双', L'雙' }, { L'谁', L'誰' }, { L'顺', L'順' }, { L'说', L'說' },
    { L'硕', L'碩' }, { L'丝', L'絲' }, { L'苏', L'蘇' }, { L'诉', L'訴' },
    { L'肃', L'肅' }, { L'虽', L'雖' }, { L'随', L'隨' }, { L'岁', L'歲' }, { L'孙', L'孫' },
    { L'损', L'損' }, { L'缩', L'縮' }, { L'锁', L'鎖' }, { L'台', L'臺' }, { L'态', L'態' },
    { L'摊', L'攤' }, { L'谈', L'談' }, { L'坛', L'壇' }, { L'叹', L'嘆' }, { L'汤', L'湯' },
    { L'涛', L'濤' }, { L'讨', L'討' }, { L'腾', L'騰' }, { L'誊', L'謄' }, { L'体', L'體' },
    { L'条', L'條' }, { L'铁', L'鐵' }, { L'厅', L'廳' }, { L'听', L'聽' }, { L'统', L'統' },
    { L'头', L'頭' }, { L'图', L'圖' }, { L'涂', L'塗' }, { L'团', L'團' }, { L'颓', L'頹' },
    { L'蜕', L'蛻' }, { L'脱', L'脫' }, { L'驮', L'馱' }, { L'妥', L'妥' }, { L'拓', L'拓' },
    { L'湾', L'灣' }, { L'万', L'萬' }, { L'网', L'網' }, { L'韦', L'韋' }, { L'违', L'違' },
    { L'围', L'圍' }, { L'为', L'為' }, { L'维', L'維' }, { L'伟', L'偉' }, { L'伪', L'偽' },
    { L'卫', L'衛' }, { L'谓', L'謂' }, { L'温', L'溫' }, { L'闻', L'聞' }, { L'问', L'問' },
    { L'稳', L'穩' }, { L'涡', L'渦' }, { L'无', L'無' }, { L'芜', L'蕪' }, { L'吴', L'吳' },
    { L'误', L'誤' }, { L'务', L'務' }, { L'雾', L'霧' }, { L'牺', L'犧' }, { L'习', L'習' },
    { L'戏', L'戲' }, { L'细', L'細' }, { L'虾', L'蝦' }, { L'辖', L'轄' },
    { L'峡', L'峽' }, { L'侠', L'俠' }, { L'狭', L'狹' }, { L'吓', L'嚇' }, { L'纤', L'纖' },
    { L'鲜', L'鮮' }, { L'贤', L'賢' }, { L'衔', L'銜' }, { L'显', L'顯' }, { L'险', L'險' },
    { L'现', L'現' }, { L'献', L'獻' }, { L'县', L'縣' }, { L'线', L'線' }, { L'宪', L'憲' },
    { L'陷', L'陷' }, { L'限', L'限' }, { L'乡', L'鄉' }, { L'详', L'詳' }, { L'响', L'響' },
    { L'项', L'項' }, { L'象', L'像' }, { L'萧', L'蕭' }, { L'销', L'銷' }, { L'晓', L'曉' },
    { L'啸', L'嘯' }, { L'协', L'協' }, { L'挟', L'挾' }, { L'胁', L'脅' }, { L'谐', L'諧' },
    { L'写', L'寫' }, { L'泻', L'瀉' }, { L'谢', L'謝' }, { L'兴', L'興' }, { L'选', L'選' },
    { L'学', L'學' }, { L'询', L'詢' }, { L'训', L'訓' }, { L'讯', L'訊' }, { L'逊', L'遜' },
    { L'压', L'壓' }, { L'鸦', L'鴉' }, { L'鸭', L'鴨' }, { L'哑', L'啞' }, { L'亚', L'亞' },
    { L'严', L'嚴' }, { L'岩', L'巖' }, { L'颜', L'顏' }, { L'阎', L'閻' }, { L'盐', L'鹽' },
    { L'厌', L'厭' }, { L'验', L'驗' }, { L'阳', L'陽' }, { L'养', L'養' }, { L'样', L'樣' },
    { L'痒', L'癢' }, { L'谣', L'謠' }, { L'药', L'藥' }, { L'爷', L'爺' }, { L'业', L'業' },
    { L'叶', L'葉' }, { L'医', L'醫' }, { L'义', L'義' }, { L'亿', L'億' }, { L'忆', L'憶' },
    { L'议', L'議' }, { L'异', L'異' }, { L'译', L'譯' }, { L'阴', L'陰' }, { L'银', L'銀' },
    { L'隐', L'隱' }, { L'应', L'應' }, { L'英', L'英' }, { L'樱', L'櫻' }, { L'鹰', L'鷹' },
    { L'营', L'營' }, { L'蝇', L'蠅' }, { L'赢', L'贏' }, { L'拥', L'擁' }, { L'佣', L'傭' },
    { L'涌', L'湧' }, { L'优', L'優' }, { L'忧', L'憂' }, { L'邮', L'郵' }, { L'犹', L'猶' },
    { L'诱', L'誘' }, { L'与', L'與' }, { L'屿', L'嶼' }, { L'语', L'語' }, { L'玉', L'玉' },
    { L'吁', L'籲' }, { L'誉', L'譽' }, { L'预', L'預' }, { L'驭', L'馭' }, { L'鸳', L'鴛' },
    { L'渊', L'淵' }, { L'园', L'園' }, { L'员', L'員' }, { L'圆', L'圓' }, { L'缘', L'緣' },
    { L'源', L'源' }, { L'约', L'約' }, { L'跃', L'躍' }, { L'钥', L'鑰' }, { L'岳', L'嶽' },
    { L'粤', L'粵' }, { L'悦', L'悅' }, { L'阅', L'閱' }, { L'云', L'雲' }, { L'运', L'運' },
    { L'晕', L'暈' }, { L'韵', L'韻' }, { L'杂', L'雜' }, { L'灾', L'災' }, { L'载', L'載' },
    { L'赞', L'讚' }, { L'脏', L'臟' }, { L'凿', L'鑿' }, { L'枣', L'棗' }, { L'责', L'責' },
    { L'择', L'擇' }, { L'则', L'則' }, { L'泽', L'澤' }, { L'贼', L'賊' }, { L'赠', L'贈' },
    { L'扎', L'紮' }, { L'札', L'札' }, { L'铡', L'鍘' }, { L'斋', L'齋' }, { L'债', L'債' },
    { L'战', L'戰' }, { L'张', L'張' }, { L'涨', L'漲' }, { L'帐', L'帳' }, { L'账', L'賬' },
    { L'胀', L'脹' }, { L'赵', L'趙' }, { L'蛰', L'蟄' }, { L'辙', L'轍' }, { L'针', L'針' },
    { L'侦', L'偵' }, { L'珍', L'珍' }, { L'诊', L'診' }, { L'镇', L'鎮' }, { L'阵', L'陣' },
    { L'挣', L'掙' }, { L'睁', L'睜' }, { L'征', L'徵' }, { L'郑', L'鄭' }, { L'证', L'證' },
    { L'织', L'織' }, { L'职', L'職' }, { L'执', L'執' }, { L'纸', L'紙' }, { L'挚', L'摯' },
    { L'掷', L'擲' }, { L'帙', L'帙' }, { L'质', L'質' }, { L'钟', L'鐘' }, { L'终', L'終' },
    { L'种', L'種' }, { L'众', L'眾' }, { L'肿', L'腫' }, { L'重', L'重' }, { L'州', L'州' },
    { L'周', L'週' }, { L'昼', L'晝' }, { L'皱', L'皺' }, { L'驻', L'駐' }, { L'铸', L'鑄' },
    { L'筑', L'築' }, { L'注', L'註' }, { L'祝', L'祝' }, { L'著', L'著' }, { L'转', L'轉' },
    { L'赚', L'賺' }, { L'桩', L'樁' }, { L'庄', L'莊' }, { L'装', L'裝' }, { L'壮', L'壯' },
    { L'状', L'狀' }, { L'坠', L'墜' }, { L'赘', L'贅' }, { L'谆', L'諄' }, { L'浊', L'濁' },
    { L'兹', L'茲' }, { L'资', L'資' }, { L'渍', L'漬' }, { L'踪', L'蹤' }, { L'综', L'綜' },
    { L'总', L'總' }, { L'纵', L'縱' }, { L'邹', L'鄒' }, { L'组', L'組' }, { L'钻', L'鑽' },
    { L'醉', L'醉' }, { L'尊', L'尊' }, { L'遵', L'遵' }, { L'昨', L'昨' }, { L'左', L'左' },
    { L'笔', L'筆' }, { L'册', L'冊' }, { L'侧', L'側' }, { L'蚂', L'螞' }, { L'蚁', L'蟻' },
    { L'败', L'敗' }, { L'备', L'備' }, { L'闭', L'閉' }, { L'编', L'編' }, { L'并', L'並' },
    { L'财', L'財' }, { L'仓', L'倉' }, { L'产', L'產' }, { L'储', L'儲' }, { L'调', L'調' },
    { L'叠', L'疊' }, { L'间', L'間' }, { L'脚', L'腳' }, { L'径', L'徑' }, { L'库', L'庫' },
    { L'逻', L'邏' }, { L'钮', L'鈕' }, { L'识', L'識' }, { L'输', L'輸' }, { L'题', L'題' },
    { L'贴', L'貼' }, { L'须', L'須' }, { L'虚', L'虛' }, { L'绪', L'緒' }, { L'续', L'續' },
    { L'缀', L'綴' }, { L'准', L'準' },
    { L'户', L'戶' }, { L'门', L'門' }, { L'闻', L'聞' }, { L'阅', L'閱' }, { L'联', L'聯' },
    { L'补', L'補' }, { L'装', L'裝' }, { L'见', L'見' }, { L'观', L'觀' }, { L'览', L'覽' },
    { L'觉', L'覺' }, { L'宽', L'寬' }, { L'宾', L'賓' }, { L'济', L'濟' }, { L'范', L'範' },
    { L'属', L'屬' }, { L'层', L'層' }, { L'履', L'履' }, { L'屡', L'屢' }, { L'岩', L'巖' },
    { L'出', L'出' }, { L'录', L'錄' }, { L'于', L'於' }, { L'余', L'餘' }, { L'谷', L'穀' },
    { L'几', L'幾' }, { L'风', L'風' }, { L'飞', L'飛' }, { L'饥', L'飢' }, { L'饭', L'飯' },
    { L'饮', L'飲' }, { L'饱', L'飽' }, { L'饲', L'飼' }, { L'馆', L'館' }, { L'驱', L'驅' },
    { L'驶', L'駛' }, { L'验', L'驗' }, { L'骑', L'騎' }, { L'骗', L'騙' }, { L'络', L'絡' },
    { L'绝', L'絕' }, { L'纲', L'綱' }, { L'织', L'織' }, { L'组', L'組' }, { L'终', L'終' },
    { L'经', L'經' }, { L'维', L'維' }, { L'缩', L'縮' }, { L'稳', L'穩' }, { L'坛', L'壇' },
    { L'术', L'術' }, { L'朴', L'樸' }, { L'机', L'機' }, { L'权', L'權' }, { L'条', L'條' },
    { L'来', L'來' }, { L'扬', L'揚' }, { L'扫', L'掃' }, { L'块', L'塊' }, { L'声', L'聲' },
    { L'报', L'報' }, { L'坏', L'壞' }, { L'坛', L'壇' }, { L'场', L'場' }, { L'块', L'塊' },
    { L'坏', L'壞' }, { L'坠', L'墜' }, { L'垫', L'墊' }, { L'执', L'執' }, { L'扩', L'擴' },
    { L'扫', L'掃' }, { L'尘', L'塵' }, { L'坛', L'壇' }, { L'坟', L'墳' }, { L'块', L'塊' },
    { L'坚', L'堅' }, { L'坛', L'壇' }, { L'坝', L'壩' }, { L'坞', L'塢' }, { L'坟', L'墳' },
    { L'坠', L'墜' }, { L'垫', L'墊' }, { L'执', L'執' }, { L'拥', L'擁' }, { L'拦', L'攔' },
    { L'拥', L'擁' }, { L'拨', L'撥' }, { L'择', L'擇' }, { L'挂', L'掛' }, { L'指', L'指' },
    { L'按', L'按' }, { L'挥', L'揮' }, { L'损', L'損' }, { L'换', L'換' }, { L'据', L'據' },
    { L'掷', L'擲' }, { L'摈', L'擯' }, { L'摆', L'擺' }, { L'摄', L'攝' }, { L'摆', L'擺' },
    { L'敌', L'敵' }, { L'数', L'數' }, { L'斋', L'齋' }, { L'斗', L'鬥' }, { L'斩', L'斬' },
    { L'断', L'斷' }, { L'无', L'無' }, { L'旧', L'舊' }, { L'时', L'時' }, { L'昙', L'曇' },
    { L'显', L'顯' }, { L'晓', L'曉' }, { L'暂', L'暫' }, { L'暖', L'暖' }, { L'暗', L'暗' },
    { L'术', L'術' }, { L'机', L'機' }, { L'杀', L'殺' }, { L'杂', L'雜' }, { L'权', L'權' },
    { L'条', L'條' }, { L'来', L'來' }, { L'杨', L'楊' }, { L'枝', L'枝' }, { L'杯', L'杯' },
    { L'枢', L'樞' }, { L'构', L'構' }, { L'析', L'析' }, { L'林', L'林' }, { L'果', L'果' },
    { L'枝', L'枝' }, { L'枪', L'槍' }, { L'枫', L'楓' }, { L'枢', L'樞' }, { L'样', L'樣' },
    { L'核', L'核' }, { L'根', L'根' }, { L'格', L'格' }, { L'栽', L'栽' }, { L'桧', L'檜' },
    { L'桥', L'橋' }, { L'档', L'檔' }, { L'检', L'檢' }, { L'楼', L'樓' }, { L'概', L'概' },
    { L'模', L'模' }, { L'横', L'橫' }, { L'樱', L'櫻' }, { L'欧', L'歐' }, { L'欢', L'歡' },
    { L'款', L'款' }, { L'歃', L'歃' }, { L'残', L'殘' }, { L'殇', L'殤' }, { L'段', L'段' },
    { L'毁', L'毀' }, { L'毙', L'斃' }, { L'气', L'氣' }, { L'氢', L'氫' }, { L'氧', L'氧' },
    { L'氩', L'氬' }, { L'汉', L'漢' }, { L'汇', L'匯' }, { L'汤', L'湯' }, { L'沟', L'溝' },
    { L'没', L'沒' }, { L'沤', L'漚' }, { L'沥', L'瀝' }, { L'沦', L'淪' }, { L'沧', L'滄' },
    { L'沫', L'沫' }, { L'浅', L'淺' }, { L'法', L'法' }, { L'泞', L'濘' }, { L'洁', L'潔' },
    { L'浊', L'濁' }, { L'测', L'測' }, { L'济', L'濟' }, { L'浑', L'渾' }, { L'浓', L'濃' },
    { L'浙', L'浙' }, { L'涝', L'澇' }, { L'浦', L'浦' }, { L'涛', L'濤' }, { L'润', L'潤' },
    { L'涨', L'漲' }, { L'烫', L'燙' }, { L'渍', L'漬' }, { L'渐', L'漸' }, { L'渑', L'澠' },
    { L'渔', L'漁' }, { L'渗', L'滲' }, { L'温', L'溫' }, { L'游', L'遊' }, { L'湾', L'灣' },
    { L'湿', L'濕' }, { L'溃', L'潰' }, { L'滚', L'滾' }, { L'滞', L'滯' }, { L'满', L'滿' },
    { L'滤', L'濾' }, { L'滥', L'濫' }, { L'滨', L'濱' }, { L'滩', L'灘' }, { L'滴', L'滴' },
    { L'漏', L'漏' }, { L'潜', L'潛' }, { L'澜', L'瀾' }, { L'灭', L'滅' }, { L'灯', L'燈' },
    { L'灵', L'靈' }, { L'灶', L'竈' }, { L'灸', L'灸' }, { L'灼', L'灼' }, { L'灾', L'災' },
    { L'炉', L'爐' }, { L'点', L'點' }, { L'炼', L'煉' }, { L'炽', L'熾' }, { L'烁', L'爍' },
    { L'烂', L'爛' }, { L'烛', L'燭' }, { L'烟', L'煙' }, { L'烦', L'煩' }, { L'烧', L'燒' },
    { L'热', L'熱' }, { L'焕', L'煥' }, { L'焘', L'燾' }, { L'然', L'然' }, { L'煎', L'煎' },
    { L'献', L'獻' }, { L'煤', L'煤' }, { L'焕', L'煥' }, { L'爱', L'愛' }, { L'爵', L'爵' },
    { L'父', L'父' }, { L'爷', L'爺' }, { L'爻', L'爻' }, { L'爽', L'爽' }, { L'牍', L'牘' },
    { L'牦', L'犛' }, { L'牧', L'牧' }, { L'物', L'物' }, { L'牲', L'牲' }, { L'特', L'特' },
    { L'牺', L'犧' }, { L'状', L'狀' }, { L'独', L'獨' }, { L'狮', L'獅' }, { L'猎', L'獵' },
    { L'猫', L'貓' }, { L'献', L'獻' }, { L'玄', L'玄' }, { L'率', L'率' }, { L'玉', L'玉' },
    { L'王', L'王' }, { L'玛', L'瑪' }, { L'环', L'環' }, { L'现', L'現' }, { L'玻', L'玻' },
    { L'珍', L'珍' }, { L'玲', L'玲' }, { L'珊', L'珊' }, { L'珍', L'珍' }, { L'球', L'球' },
    { L'理', L'理' }, { L'琉', L'琉' }, { L'琴', L'琴' }, { L'琼', L'瓊' }, { L'瑙', L'瑙' },
    { L'璧', L'璧' }, { L'瓢', L'瓢' }, { L'甘', L'甘' }, { L'甚', L'甚' }, { L'甜', L'甜' },
    { L'生', L'生' }, { L'用', L'用' }, { L'甩', L'甩' }, { L'田', L'田' }, { L'由', L'由' },
    { L'电', L'電' }, { L'画', L'畫' }, { L'畅', L'暢' }, { L'界', L'界' }, { L'畏', L'畏' },
    { L'胃', L'胃' }, { L'背', L'背' }, { L'胜', L'勝' }, { L'胡', L'鬍' }, { L'胧', L'朧' },
    { L'脑', L'腦' }, { L'腼', L'靦' }, { L'腊', L'臘' }, { L'臣', L'臣' }, { L'自', L'自' },
    { L'至', L'至' }, { L'致', L'致' }, { L'舂', L'舂' }, { L'舌', L'舌' }, { L'舍', L'捨' },
    { L'舒', L'舒' }, { L'舜', L'舜' }, { L'舞', L'舞' }, { L'舟', L'舟' }, { L'航', L'航' },
    { L'般', L'般' }, { L'舰', L'艦' }, { L'舱', L'艙' }, { L'艰', L'艱' }, { L'色', L'色' },
    { L'艳', L'艷' }, { L'节', L'節' }, { L'芒', L'芒' }, { L'芋', L'芋' }, { L'芍', L'芍' },
    { L'艺', L'藝' }, { L'芨', L'芨' }, { L'芒', L'芒' }, { L'芊', L'芊' }, { L'芋', L'芋' },
};

const wchar_t* const* kHantCharIndex = nullptr;
std::unordered_map<wchar_t, wchar_t> g_hantMap;

void buildHantMap() {
    if (!g_hantMap.empty()) return;
    for (const auto& kv : kHantChar) {
        // First entry wins (most common mapping).
        g_hantMap.emplace(kv.first, kv.second);
    }
}

std::wstring toHant(const std::wstring& text) {
    buildHantMap();
    // Phrase replacements first (longest match wins by table order of phrases).
    std::wstring out;
    out.reserve(text.size());
    size_t i = 0;
    while (i < text.size()) {
        size_t bestLen = 0;
        const wchar_t* best = nullptr;
        for (const auto& kv : kHantPhrase) {
            std::wstring src(kv.first);
            if (src.size() > bestLen && text.compare(i, src.size(), src) == 0) {
                bestLen = src.size();
                best = kv.second;
            }
        }
        if (best) {
            out += best;
            i += bestLen;
            continue;
        }
        auto it = g_hantMap.find(text[i]);
        if (it != g_hantMap.end()) out.push_back(it->second);
        else out.push_back(text[i]);
        ++i;
    }
    return out;
}

// Longest-match phrase scanner so dynamically composed strings
// ("已删除实体「客户」") translate their static parts while data names stay.
struct EnPhrase {
    std::wstring zh;
    std::wstring en;
};

const std::unordered_map<wchar_t, std::vector<EnPhrase>>& enPhraseIndex() {
    static std::unordered_map<wchar_t, std::vector<EnPhrase>> idx;
    if (idx.empty()) {
        for (const auto& kv : kEn) {
            if (!kv.first || !*kv.first) continue;
            EnPhrase p;
            p.zh = kv.first;
            p.en = kv.second;
            idx[kv.first[0]].push_back(std::move(p));
        }
        for (auto& bucket : idx) {
            std::sort(bucket.second.begin(), bucket.second.end(),
                      [](const EnPhrase& a, const EnPhrase& b) { return a.zh.size() > b.zh.size(); });
        }
    }
    return idx;
}

std::wstring toEn(const std::wstring& text) {
    const auto& idx = enPhraseIndex();
    std::wstring out;
    out.reserve(text.size() + 8);
    size_t i = 0;
    while (i < text.size()) {
        auto bucket = idx.find(text[i]);
        const EnPhrase* best = nullptr;
        if (bucket != idx.end()) {
            for (const auto& p : bucket->second) {
                if (p.zh.size() <= text.size() - i && text.compare(i, p.zh.size(), p.zh) == 0) {
                    best = &p;
                    break; // bucket is sorted longest-first
                }
            }
        }
        if (best) {
            out += best->en;
            i += best->zh.size();
        } else {
            out.push_back(text[i]);
            ++i;
        }
    }
    return out;
}

} // namespace

UiLang uiLang() { return g_lang; }

void setUiLang(UiLang lang) {
    if (g_lang == lang) return;
    g_lang = lang;
    g_cache.clear();
}

void loadUiLang() {
    // Optional override for testing/support: DM_UI_LANG=en|hant|hans
    wchar_t envLang[16] = {};
    if (GetEnvironmentVariableW(L"DM_UI_LANG", envLang, 16) > 0) {
        std::wstring v = envLang;
        if (v == L"en") { g_lang = UiLang::En; return; }
        if (v == L"hant") { g_lang = UiLang::ZhHant; return; }
        if (v == L"hans") { g_lang = UiLang::ZhHans; return; }
    }
    std::wstring path = langFilePath();
    if (path.empty()) return;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    char buf[16] = {};
    DWORD read = 0;
    if (ReadFile(h, buf, sizeof(buf) - 1, &read, nullptr) && read > 0) {
        std::string v(buf, read);
        // trim
        while (!v.empty() && (v.back() == '\r' || v.back() == '\n' || v.back() == ' ')) v.pop_back();
        if (v == "hant") g_lang = UiLang::ZhHant;
        else if (v == "en") g_lang = UiLang::En;
        else g_lang = UiLang::ZhHans;
    }
    CloseHandle(h);
}

void saveUiLang() {
    std::wstring path = langFilePath();
    if (path.empty()) return;
    const char* v = g_lang == UiLang::ZhHant ? "hant" : (g_lang == UiLang::En ? "en" : "hans");
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD wrote = 0;
    WriteFile(h, v, (DWORD)strlen(v), &wrote, nullptr);
    CloseHandle(h);
}

std::wstring tr(const std::wstring& text) {
    if (text.empty()) return text;
    if (!g_trActive) return text;
    if (g_lang == UiLang::ZhHans) return text;
    auto it = g_cache.find(text);
    if (it != g_cache.end()) return it->second;
    std::wstring out = g_lang == UiLang::En ? toEn(text) : toHant(text);
    if (g_cache.size() < 8192) g_cache.emplace(text, out);
    return out;
}

bool translationActive() { return g_trActive; }

RawTextScope::RawTextScope() : prev_(g_trActive) { g_trActive = false; }
RawTextScope::~RawTextScope() { g_trActive = prev_; }

} // namespace dm
