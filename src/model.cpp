#include "model.h"
#include "ddl.h"
#include "util.h"
#include <cwctype>
#include <set>
#include <map>

namespace dm {

namespace {

const wchar_t* kFormat = L"Data Model Management Tool DMT";
const int kVersion = 1;

Region makeRegion(const wchar_t* id, const wchar_t* name, const wchar_t* layer, const wchar_t* color) {
    Region r;
    r.id = id;
    r.name = name;
    r.layer = layer;
    r.color = color;
    return r;
}

Column makeColumn(const wchar_t* id, const wchar_t* name, const wchar_t* code, const wchar_t* type,
                  int len, bool pk, bool nn, const wchar_t* comment) {
    Column c;
    c.id = id;
    c.name = name;
    c.code = code;
    c.logicalType = type;
    c.length = len;
    c.pk = pk;
    c.notNull = nn || pk;
    c.comment = comment ? comment : L"";
    return c;
}

Entity makeEntity(const wchar_t* id, const wchar_t* region, const wchar_t* name, const wchar_t* table,
                  int x, int y, const wchar_t* comment, std::vector<Column> cols) {
    Entity e;
    e.id = id;
    e.regionId = region;
    e.name = name;
    e.table = table;
    e.x = x;
    e.y = y;
    e.comment = comment ? comment : L"";
    e.columns = std::move(cols);
    return e;
}

Relation makeRelation(const wchar_t* id, const wchar_t* source, const wchar_t* target,
                      Cardinality card, const wchar_t* name) {
    Relation r;
    r.id = id;
    r.sourceId = source;
    r.targetId = target;
    r.cardinality = card;
    r.name = name ? name : L"";
    return r;
}

bool validColor(const std::wstring& c) {
    if (c.size() != 7 || c[0] != L'#') return false;
    for (size_t i = 1; i < 7; ++i) {
        wchar_t ch = c[i];
        if (!((ch >= L'0' && ch <= L'9') || (ch >= L'a' && ch <= L'f') || (ch >= L'A' && ch <= L'F'))) return false;
    }
    return true;
}

std::wstring normalizeAbbr(const std::wstring& s) {
    std::wstring out = trim(s);
    while (!out.empty() && out.front() == L'_') out.erase(out.begin());
    while (!out.empty() && out.back() == L'_') out.pop_back();
    return upper(out);
}

std::wstring hexCodepoint(unsigned int cp) {
    wchar_t buf[16];
    swprintf(buf, 16, L"U%04X", cp);
    return buf;
}

bool isAsciiAlnum(wchar_t c) {
    return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9');
}

class RootMatcher {
public:
    explicit RootMatcher(const std::vector<WordRoot>& roots) {
        for (const auto& r : roots) {
            if (r.term.empty() || r.abbr.empty()) continue;
            entries_.push_back(&r);
        }
        std::sort(entries_.begin(), entries_.end(), [](const WordRoot* a, const WordRoot* b) {
            if (a->term.size() != b->term.size()) return a->term.size() > b->term.size();
            return a->term < b->term;
        });
    }
    const WordRoot* match(const std::wstring& text, size_t pos) const {
        for (const auto* r : entries_) {
            if (pos + r->term.size() > text.size()) continue;
            bool ok = true;
            for (size_t i = 0; i < r->term.size(); ++i) {
                wchar_t a = text[pos + i];
                wchar_t b = r->term[i];
                if (a >= 128 || b >= 128) {
                    if (a != b) { ok = false; break; }
                } else {
                    if (towlower(a) != towlower(b)) { ok = false; break; }
                }
            }
            if (ok) return r;
        }
        return nullptr;
    }
private:
    std::vector<const WordRoot*> entries_;
};

void appendRootTokens(std::vector<std::wstring>& tokens, const std::wstring& abbr) {
    for (auto& piece : split(abbr, L'_')) {
        std::wstring t = trim(piece);
        if (!t.empty()) tokens.push_back(upper(t));
    }
}

} // namespace

const std::vector<TypeOption>& typeOptions() {
    static const std::vector<TypeOption> options = {
        {L"int", L"INT", L"常规整数"},
        {L"bigint", L"BIGINT", L"64 位整数"},
        {L"smallint", L"SMALLINT", L"16 位整数"},
        {L"decimal", L"DECIMAL", L"金额 / 比率"},
        {L"float", L"FLOAT", L"单精度浮点"},
        {L"double", L"DOUBLE", L"双精度浮点"},
        {L"varchar", L"VARCHAR", L"变长文本"},
        {L"char", L"CHAR", L"定长文本"},
        {L"text", L"TEXT", L"大文本"},
        {L"date", L"DATE", L"日期"},
        {L"time", L"TIME", L"时间"},
        {L"datetime", L"TIMESTAMP", L"日期时间"},
        {L"boolean", L"BOOLEAN", L"是 / 否"},
        {L"blob", L"BLOB", L"二进制"},
        {L"json", L"JSON", L"半结构化"},
    };
    return options;
}

std::wstring typeLabel(const std::wstring& id) {
    for (const auto& t : typeOptions()) if (t.id == id) return t.label;
    return id;
}

// Which logical types each dialect family can actually represent. The list is
// intentionally conservative: it hides types a family has no native mapping for
// so the picker matches the selected database.
static bool familySupportsType(DbFamily family, const std::wstring& id) {
    const bool warehouse = family == DbFamily::Hive || family == DbFamily::Spark ||
                           family == DbFamily::ClickHouse || family == DbFamily::StarRocks ||
                           family == DbFamily::MaxCompute;
    if (warehouse) {
        if (id == L"time") return false;    // Hive/Spark/ClickHouse/StarRocks have no TIME
        if (id == L"json") return family == DbFamily::ClickHouse || family == DbFamily::StarRocks;
        return true;
    }
    switch (family) {
    case DbFamily::Oracle:
    case DbFamily::DB2:
        return id != L"json"; // no native JSON column type
    case DbFamily::SqlServer:
        return id != L"json";
    default:
        return true; // MySQL / PostgreSQL families support the full list
    }
}

std::vector<TypeOption> typeOptionsForDatabase(const std::wstring& database) {
    std::vector<TypeOption> out;
    const DbProfile* db = findDbProfile(database);
    for (const auto& t : typeOptions()) {
        if (!db || familySupportsType(db->family, t.id)) out.push_back(t);
    }
    if (out.empty()) out = typeOptions();
    return out;
}

bool isValidType(const std::wstring& id) {
    for (const auto& t : typeOptions()) if (t.id == id) return true;
    return false;
}

const std::vector<RegionPalette>& regionPalette() {
    static const std::vector<RegionPalette> p = {
        {L"ODS", L"贴源层", L"#64748B"},
        {L"DWD", L"明细层", L"#2563EB"},
        {L"DWS", L"汇总层", L"#7C3AED"},
        {L"ADS", L"应用层", L"#0E9F6E"},
        {L"DIM", L"维表层", L"#D97706"},
        {L"FACT", L"事实层", L"#0891B2"},
        {L"CUSTOM", L"自定义层", L"#DB2777"},
    };
    return p;
}

const std::vector<WordRoot>& defaultWordRoots() {
    static const std::vector<WordRoot> roots = {
        {L"root_cust", L"客户", L"CUST", L"业务实体", L"客户主数据"},
        {L"root_order", L"订单", L"ORDER", L"业务实体", L"交易订单"},
        {L"root_product", L"商品", L"PRODUCT", L"业务实体", L"商品主数据"},
        {L"root_product2", L"产品", L"PRODUCT", L"业务实体", L"产品同商品"},
        {L"root_sale", L"销售", L"SALE", L"业务实体", L"销售业务"},
        {L"root_detail", L"明细", L"DETAIL", L"修饰词", L"明细层对象"},
        {L"root_summary", L"汇总", L"SUMMARY", L"修饰词", L"汇总层对象"},
        {L"root_overview", L"总览", L"OVERVIEW", L"修饰词", L"全局总览"},
        {L"root_rank", L"排行", L"RANK", L"修饰词", L"排名结果"},
        {L"root_id", L"编号", L"ID", L"属性", L"唯一标识"},
        {L"root_id2", L"标识", L"ID", L"属性", L"唯一标识"},
        {L"root_name", L"名称", L"NAME", L"属性", L"对象名称"},
        {L"root_amt", L"金额", L"AMT", L"度量", L"货币金额"},
        {L"root_qty", L"数量", L"QTY", L"度量", L"计数或数量"},
        {L"root_date", L"日期", L"DATE", L"时间", L"业务日期"},
        {L"root_time", L"时间", L"TIME", L"时间", L"业务时间"},
        {L"root_status", L"状态", L"STATUS", L"属性", L"业务状态"},
        {L"root_type", L"类型", L"TYPE", L"属性", L"分类类型"},
        {L"root_region", L"地区", L"REGION", L"属性", L"地理地区"},
        {L"root_city", L"城市", L"CITY", L"属性", L"城市"},
        {L"root_dept", L"部门", L"DEPT", L"业务实体", L"组织部门"},
        {L"root_emp", L"员工", L"EMP", L"业务实体", L"企业员工"},
        {L"root_channel", L"渠道", L"CHANNEL", L"属性", L"销售渠道"},
        {L"root_level", L"等级", L"LEVEL", L"属性", L"等级 / 级别"},
        {L"root_discount", L"折扣", L"DISCOUNT", L"度量", L"折扣金额或比例"},
        {L"root_price", L"单价", L"PRICE", L"度量", L"单位价格"},
        {L"root_register", L"注册", L"REGISTER", L"动作", L"注册动作"},
        {L"root_last", L"最近", L"LAST", L"修饰词", L"最近一次"},
        {L"root_avg", L"平均", L"AVG", L"修饰词", L"平均值"},
        {L"root_total", L"总计", L"TOTAL", L"修饰词", L"合计"},
        {L"root_stat", L"统计", L"STAT", L"修饰词", L"统计口径"},
        {L"root_original", L"原始", L"ORIG", L"修饰词", L"原始数据"},
        {L"root_source", L"来源", L"SOURCE", L"属性", L"数据来源"},
        {L"root_system", L"系统", L"SYS", L"属性", L"业务系统"},
    };
    return roots;
}

std::vector<Region> defaultRegions() {
    return {
        makeRegion(L"r_ods", L"贴源层", L"ODS", L"#64748B"),
        makeRegion(L"r_dwd", L"明细层", L"DWD", L"#2563EB"),
        makeRegion(L"r_dws", L"汇总层", L"DWS", L"#7C3AED"),
        makeRegion(L"r_ads", L"应用层", L"ADS", L"#0E9F6E"),
    };
}

Project createBlankProject() {
    Project p;
    p.name = L"未命名模型";
    p.database = L"PostgreSQL";
    p.databases = { L"PostgreSQL" };
    p.schema = L"public";
    p.rootPath = L"/data/warehouse";
    p.level = ModelLevel::Physical;
    p.regions.clear();
    p.roots = defaultWordRoots();
    return p;
}

Project createDemoProject() {
    Project p;
    p.name = L"零售数据中台示例";
    p.database = L"Hive";
    p.schema = L"dw";
    p.author = L"Data Model Management Tool";
    p.rootPath = L"/data/warehouse";
    p.level = ModelLevel::Physical;
    p.regions = defaultRegions();
    p.roots = defaultWordRoots();

    Entity odsOrder = makeEntity(L"e_ods_order", L"r_ods", L"订单原始", L"ods_order", 0, 0,
        L"订单业务系统贴源表", {
            makeColumn(L"c_od1", L"订单编号", L"order_id", L"bigint", 19, true, true, L"订单唯一标识"),
            makeColumn(L"c_od2", L"客户编号", L"customer_id", L"bigint", 19, false, true, L"客户唯一标识"),
            makeColumn(L"c_od3", L"商品编号", L"product_id", L"bigint", 19, false, true, L"商品唯一标识"),
            makeColumn(L"c_od4", L"订单金额", L"order_amt", L"decimal", 18, false, false, L"订单成交金额"),
            makeColumn(L"c_od5", L"订单时间", L"order_time", L"datetime", 0, false, false, L"下单时间"),
            makeColumn(L"c_od6", L"来源系统", L"source_sys", L"varchar", 32, false, false, L"来源业务系统"),
        });
    odsOrder.partition.enabled = true;
    odsOrder.partition.field = L"dt";
    odsOrder.partition.path = L"/data/warehouse/${layer}/${table}";
    odsOrder.partition.storage = L"PARQUET";

    Entity odsCustomer = makeEntity(L"e_ods_customer", L"r_ods", L"客户原始", L"ods_customer", 360, 0,
        L"客户业务系统贴源表", {
            makeColumn(L"c_oc1", L"客户编号", L"customer_id", L"bigint", 19, true, true, L"客户唯一标识"),
            makeColumn(L"c_oc2", L"客户名称", L"customer_name", L"varchar", 128, false, true, L"客户姓名"),
            makeColumn(L"c_oc3", L"手机号", L"mobile", L"varchar", 32, false, false, L"联系电话"),
            makeColumn(L"c_oc4", L"城市", L"city", L"varchar", 64, false, false, L"所在城市"),
            makeColumn(L"c_oc5", L"注册日期", L"register_date", L"date", 0, false, false, L"客户注册日期"),
        });

    Entity dwdCustomer = makeEntity(L"e_dwd_customer", L"r_dwd", L"客户明细", L"dwd_customer", 0, 0,
        L"客户维度明细数据", {
            makeColumn(L"c_dc1", L"客户编号", L"customer_id", L"bigint", 19, true, true, L"客户唯一标识"),
            makeColumn(L"c_dc2", L"客户名称", L"customer_name", L"varchar", 128, false, true, L"客户姓名"),
            makeColumn(L"c_dc3", L"客户等级", L"customer_level", L"varchar", 16, false, false, L"客户等级"),
            makeColumn(L"c_dc4", L"城市", L"city", L"varchar", 64, false, false, L"所在城市"),
            makeColumn(L"c_dc5", L"注册日期", L"register_date", L"date", 0, false, false, L"客户注册日期"),
        });
    dwdCustomer.cardColor = L"#EFF6FF";
    dwdCustomer.fontColor = L"#1D4ED8";

    Entity dwdOrder = makeEntity(L"e_dwd_order", L"r_dwd", L"订单明细", L"dwd_order", 360, 0,
        L"订单交易明细事实", {
            makeColumn(L"c_do1", L"订单编号", L"order_id", L"bigint", 19, true, true, L"订单唯一标识"),
            makeColumn(L"c_do2", L"客户编号", L"customer_id", L"bigint", 19, false, true, L"关联客户"),
            makeColumn(L"c_do3", L"商品编号", L"product_id", L"bigint", 19, false, true, L"关联商品"),
            makeColumn(L"c_do4", L"订单金额", L"order_amt", L"decimal", 18, false, false, L"订单成交金额"),
            makeColumn(L"c_do5", L"折扣金额", L"discount_amt", L"decimal", 18, false, false, L"优惠金额"),
            makeColumn(L"c_do6", L"订单时间", L"order_time", L"datetime", 0, false, false, L"下单时间"),
        });

    Entity dwdProduct = makeEntity(L"e_dwd_product", L"r_dwd", L"商品明细", L"dwd_product", 720, 0,
        L"商品维度明细数据", {
            makeColumn(L"c_dp1", L"商品编号", L"product_id", L"bigint", 19, true, true, L"商品唯一标识"),
            makeColumn(L"c_dp2", L"商品名称", L"product_name", L"varchar", 128, false, true, L"商品名称"),
            makeColumn(L"c_dp3", L"商品分类", L"category", L"varchar", 64, false, false, L"商品分类"),
            makeColumn(L"c_dp4", L"销售单价", L"unit_price", L"decimal", 18, false, false, L"商品单价"),
        });

    Entity dwsCustomer = makeEntity(L"e_dws_customer", L"r_dws", L"客户销售汇总", L"dws_customer_sales", 0, 0,
        L"按客户粒度的销售汇总", {
            makeColumn(L"c_ds1", L"客户编号", L"customer_id", L"bigint", 19, true, true, L"客户唯一标识"),
            makeColumn(L"c_ds2", L"客户名称", L"customer_name", L"varchar", 128, false, true, L"客户姓名"),
            makeColumn(L"c_ds3", L"订单数", L"order_cnt", L"bigint", 19, false, false, L"累计订单数量"),
            makeColumn(L"c_ds4", L"销售总额", L"total_amt", L"decimal", 18, false, false, L"累计销售金额"),
            makeColumn(L"c_ds5", L"平均金额", L"avg_amt", L"decimal", 18, false, false, L"笔均销售金额"),
            makeColumn(L"c_ds6", L"最近下单日期", L"last_order_date", L"date", 0, false, false, L"最近一次下单日期"),
        });
    dwsCustomer.partition.enabled = true;
    dwsCustomer.partition.field = L"dt";
    dwsCustomer.partition.path = L"/data/warehouse/${layer}/${table}";
    dwsCustomer.partition.storage = L"PARQUET";

    Entity dwsProduct = makeEntity(L"e_dws_product", L"r_dws", L"商品销售汇总", L"dws_product_sales", 360, 0,
        L"按商品粒度的销售汇总", {
            makeColumn(L"c_dsp1", L"商品编号", L"product_id", L"bigint", 19, true, true, L"商品唯一标识"),
            makeColumn(L"c_dsp2", L"商品名称", L"product_name", L"varchar", 128, false, true, L"商品名称"),
            makeColumn(L"c_dsp3", L"销售数量", L"sale_qty", L"bigint", 19, false, false, L"累计销售数量"),
            makeColumn(L"c_dsp4", L"销售金额", L"sale_amt", L"decimal", 18, false, false, L"累计销售金额"),
            makeColumn(L"c_dsp5", L"统计日期", L"stat_date", L"date", 0, false, false, L"统计业务日期"),
        });
    dwsProduct.partition.enabled = true;
    dwsProduct.partition.field = L"dt";
    dwsProduct.partition.path = L"/data/warehouse/${layer}/${table}";
    dwsProduct.partition.storage = L"PARQUET";

    Entity adsOverview = makeEntity(L"e_ads_overview", L"r_ads", L"销售总览", L"ads_sales_overview", 0, 0,
        L"管理驾驶舱销售总览", {
            makeColumn(L"c_ao1", L"统计日期", L"stat_date", L"date", 0, true, true, L"统计业务日期"),
            makeColumn(L"c_ao2", L"渠道", L"channel", L"varchar", 32, true, true, L"销售渠道"),
            makeColumn(L"c_ao3", L"订单数", L"order_cnt", L"bigint", 19, false, false, L"订单数量"),
            makeColumn(L"c_ao4", L"成交总额", L"gmv", L"decimal", 18, false, false, L"成交总额"),
        });

    Entity adsRank = makeEntity(L"e_ads_rank", L"r_ads", L"客户价值排行", L"ads_customer_rank", 360, 0,
        L"客户价值排行榜", {
            makeColumn(L"c_ar1", L"客户编号", L"customer_id", L"bigint", 19, true, true, L"客户唯一标识"),
            makeColumn(L"c_ar2", L"客户名称", L"customer_name", L"varchar", 128, false, true, L"客户姓名"),
            makeColumn(L"c_ar3", L"销售总额", L"total_amt", L"decimal", 18, false, false, L"累计销售金额"),
            makeColumn(L"c_ar4", L"排名", L"rank_no", L"int", 10, false, false, L"价值排名"),
        });

    p.entities = {odsOrder, odsCustomer, dwdCustomer, dwdOrder, dwdProduct,
                  dwsCustomer, dwsProduct, adsOverview, adsRank};
    p.relations = {
        makeRelation(L"rel_cust_order", L"e_dwd_customer", L"e_dwd_order", Cardinality::OneToMany, L"客户下单"),
        makeRelation(L"rel_cust_sales", L"e_dwd_customer", L"e_dws_customer", Cardinality::OneToMany, L"客户销售汇总"),
        makeRelation(L"rel_prod_sales", L"e_dwd_product", L"e_dws_product", Cardinality::OneToMany, L"商品销售汇总"),
        makeRelation(L"rel_order_prod", L"e_dwd_order", L"e_dwd_product", Cardinality::ManyToMany, L"订单商品"),
        makeRelation(L"rel_sales_rank", L"e_dws_customer", L"e_ads_rank", Cardinality::OneToOne, L"客户价值排行"),
        makeRelation(L"rel_ods_dwd", L"e_ods_order", L"e_dwd_order", Cardinality::OneToOne, L"订单数据加工"),
    };
    for (auto& rel : p.relations) {
        if (rel.id == L"rel_order_prod") rel.generateFk = false;
    }
    normalizeProject(p);
    return p;
}

std::wstring levelId(ModelLevel level) {
    switch (level) {
        case ModelLevel::Concept: return L"concept";
        case ModelLevel::Logical: return L"logical";
        default: return L"physical";
    }
}

std::wstring levelLabel(ModelLevel level) {
    switch (level) {
        case ModelLevel::Concept: return L"概念模型";
        case ModelLevel::Logical: return L"逻辑模型";
        default: return L"物理模型";
    }
}

ModelLevel parseLevel(const std::wstring& id) {
    if (id == L"concept") return ModelLevel::Concept;
    if (id == L"logical") return ModelLevel::Logical;
    return ModelLevel::Physical;
}

std::wstring cardinalityId(Cardinality c) {
    switch (c) {
        case Cardinality::OneToOne: return L"1:1";
        case Cardinality::OneToMany: return L"1:N";
        default: return L"N:M";
    }
}



std::wstring cardinalityShort(Cardinality c) { return cardinalityId(c); }

Cardinality parseCardinality(const std::wstring& id) {
    if (id == L"1:1") return Cardinality::OneToOne;
    if (id == L"N:M") return Cardinality::ManyToMany;
    return Cardinality::OneToMany;
}

Region* findRegion(Project& p, const std::wstring& id) {
    for (auto& r : p.regions) if (r.id == id) return &r;
    return nullptr;
}
const Region* findRegion(const Project& p, const std::wstring& id) {
    for (const auto& r : p.regions) if (r.id == id) return &r;
    return nullptr;
}
Entity* findEntity(Project& p, const std::wstring& id) {
    for (auto& e : p.entities) if (e.id == id) return &e;
    return nullptr;
}
const Entity* findEntity(const Project& p, const std::wstring& id) {
    for (const auto& e : p.entities) if (e.id == id) return &e;
    return nullptr;
}
Relation* findRelation(Project& p, const std::wstring& id) {
    for (auto& r : p.relations) if (r.id == id) return &r;
    return nullptr;
}
const Relation* findRelation(const Project& p, const std::wstring& id) {
    for (const auto& r : p.relations) if (r.id == id) return &r;
    return nullptr;
}
Column* findColumn(Entity& e, const std::wstring& id) {
    for (auto& c : e.columns) if (c.id == id) return &c;
    return nullptr;
}
const Column* findColumn(const Entity& e, const std::wstring& id) {
    for (const auto& c : e.columns) if (c.id == id) return &c;
    return nullptr;
}
int entityCountInRegion(const Project& p, const std::wstring& regionId) {
    int n = 0;
    for (const auto& e : p.entities) if (e.regionId == regionId) ++n;
    return n;
}
int relationCountForEntity(const Project& p, const std::wstring& entityId) {
    int n = 0;
    for (const auto& r : p.relations) if (r.sourceId == entityId || r.targetId == entityId) ++n;
    return n;
}
int relationCountForRegion(const Project& p, const std::wstring& regionId) {
    int n = 0;
    for (const auto& r : p.relations) {
        const Entity* a = findEntity(p, r.sourceId);
        const Entity* b = findEntity(p, r.targetId);
        if (a && b && a->regionId == regionId && b->regionId == regionId) ++n;
    }
    return n;
}


std::wstring relationDisplayName(const Project& p, const Relation& r) {
    if (!trim(r.name).empty()) return r.name;
    const Entity* s = findEntity(p, r.sourceId);
    const Entity* t = findEntity(p, r.targetId);
    return (s ? s->name : L"?") + std::wstring(L" → ") + (t ? t->name : L"?");
}

std::wstring generateCode(const std::wstring& text, const std::vector<WordRoot>& roots, int* unresolved) {
    if (unresolved) *unresolved = 0;
    RootMatcher matcher(roots);
    std::vector<std::wstring> tokens;
    std::wstring ascii;
    bool prevLower = false;

    auto flushAscii = [&]() {
        if (!ascii.empty()) {
            tokens.push_back(upper(ascii));
            ascii.clear();
        }
        prevLower = false;
    };

    for (size_t i = 0; i < text.size();) {
        wchar_t c = text[i];
        if (isAsciiAlnum(c)) {
            if (!ascii.empty() && prevLower && c >= L'A' && c <= L'Z') flushAscii();
            ascii.push_back(c);
            prevLower = (c >= L'a' && c <= L'z');
            ++i;
            continue;
        }
        flushAscii();
        if (c == L'_' || c == L'-' || c == L' ' || c == L'\t' || c == L'/' || c == L'.') {
            ++i;
            continue;
        }
        const WordRoot* root = matcher.match(text, i);
        if (root) {
            appendRootTokens(tokens, normalizeAbbr(root->abbr));
            i += root->term.size();
            continue;
        }
        // Unknown CJK character: encode it so the generated name stays unique.
        unsigned int cp = (unsigned int)c;
        if (c >= 0xD800 && c <= 0xDBFF && i + 1 < text.size()) {
            wchar_t lo = text[i + 1];
            if (lo >= 0xDC00 && lo <= 0xDFFF) {
                cp = 0x10000 + (((unsigned int)c - 0xD800) << 10) + ((unsigned int)lo - 0xDC00);
                ++i;
            }
        }
        tokens.push_back(hexCodepoint(cp));
        if (unresolved) ++(*unresolved);
        ++i;
    }
    flushAscii();

    std::vector<std::wstring> clean;
    for (auto& t : tokens) {
        std::wstring x = normalizeAbbr(t);
        if (!x.empty()) clean.push_back(x);
    }
    return join(clean, L"_");
}

std::vector<std::wstring> unknownRootSegments(const std::wstring& text, const std::vector<WordRoot>& roots) {
    RootMatcher matcher(roots);
    std::vector<std::wstring> out;
    std::wstring current;
    auto flush = [&]() {
        if (!current.empty()) {
            if (std::find(out.begin(), out.end(), current) == out.end()) out.push_back(current);
            current.clear();
        }
    };
    for (size_t i = 0; i < text.size();) {
        wchar_t c = text[i];
        if (isAsciiAlnum(c)) {
            flush();
            ++i;
            continue;
        }
        if (c == L'_' || c == L'-' || c == L' ' || c == L'\t' || c == L'/' || c == L'.' ||
            c == L'（' || c == L'）' || c == L'(' || c == L')' || c == L'、' || c == L'，' || c == L',') {
            flush();
            ++i;
            continue;
        }
        const WordRoot* root = matcher.match(text, i);
        if (root) {
            flush();
            i += root->term.size();
            continue;
        }
        current.push_back(c);
        ++i;
    }
    flush();
    return out;
}

std::wstring suggestTableName(const std::wstring& entityName, const Region* region,
                              const std::vector<WordRoot>& roots, int* unresolved) {
    int u = 0;
    std::wstring code = generateCode(entityName, roots, &u);
    if (unresolved) *unresolved = u;
    if (code.empty()) code = L"ENTITY";
    code = lower(code);
    if (region && !region->layer.empty()) {
        std::wstring prefix;
        for (wchar_t c : lower(region->layer)) {
            if ((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L'_') prefix.push_back(c);
        }
        if (prefix.empty()) prefix = L"area";
        prefix += L"_";
        if (!startsWith(code, prefix)) code = prefix + code;
    }
    return code;
}

std::wstring makeUnique(const std::wstring& base, const std::vector<std::wstring>& existing) {
    std::set<std::wstring> used;
    for (auto& e : existing) used.insert(lower(e));
    if (!used.count(lower(base))) return base;
    for (int i = 2; i < 10000; ++i) {
        std::wstring cand = base + L"_" + formatInt(i);
        if (!used.count(lower(cand))) return cand;
    }
    return base;
}



int primaryKeyCount(const Entity& e) {
    int n = 0;
    for (const auto& c : e.columns) if (c.pk) ++n;
    return n;
}



void normalizeProject(Project& p) {
    if (trim(p.name).empty()) p.name = L"未命名模型";
    if (trim(p.database).empty()) p.database = L"PostgreSQL";
    std::vector<std::wstring> dbs;
    std::set<std::wstring> seenDb;
    for (const auto& d : p.databases) {
        std::wstring name = trim(d);
        if (name.empty() || !seenDb.insert(lower(name)).second) continue;
        dbs.push_back(name);
    }
    if (dbs.empty()) dbs.push_back(trim(p.database).empty() ? L"PostgreSQL" : p.database);
    p.databases = std::move(dbs);
    bool currentInList = false;
    for (const auto& d : p.databases) if (lower(d) == lower(p.database)) currentInList = true;
    if (!currentInList) p.database = p.databases.front();
    if (trim(p.schema).empty()) p.schema = L"public";
    if (trim(p.rootPath).empty()) p.rootPath = L"/data/warehouse";
    if (p.regions.empty() && !p.entities.empty()) {
        Region r;
        r.id = newId(L"r");
        r.name = L"未分类区域";
        r.layer = L"CUSTOM";
        r.color = L"#64748B";
        p.regions.push_back(r);
    }

    std::set<std::wstring> ids;
    const auto& palette = regionPalette();
    for (size_t i = 0; i < p.regions.size(); ++i) {
        auto& r = p.regions[i];
        if (trim(r.id).empty() || ids.count(r.id)) r.id = newId(L"r");
        ids.insert(r.id);
        if (trim(r.name).empty()) r.name = L"区域 " + formatInt((long long)i + 1);
        if (trim(r.layer).empty()) r.layer = L"CUSTOM";
        r.layer = upper(r.layer);
        if (!validColor(r.color)) {
            r.color = palette[i % palette.size()].color;
        }
        // Zoom is persisted in .dmt; clamp so a crafted/huge value cannot make
        // the canvas grid loop draw millions of lines.
        if (!(r.zoom >= 0.05 && r.zoom <= 2.0)) r.zoom = 1.0;
    }

    for (auto& e : p.entities) {
        if (trim(e.id).empty()) e.id = newId(L"e");
        if (trim(e.name).empty()) e.name = L"未命名实体";
        if (!findRegion(p, e.regionId)) e.regionId = p.regions.front().id;
        if (!trim(e.database).empty()) {
            bool validDb = false;
            for (const auto& d : p.databases) if (lower(d) == lower(e.database)) validDb = true;
            if (!validDb) e.database.clear();
        }
        if (trim(e.table).empty()) {
            const Region* r = findRegion(p, e.regionId);
            int u = 0;
            e.table = suggestTableName(e.name, r, p.roots, &u);
            if (e.table.empty()) e.table = L"entity";
        }
        if (e.x < 0) e.x = 0;
        if (e.y < 0) e.y = 0;
        for (auto& c : e.columns) {
            if (trim(c.id).empty()) c.id = newId(L"c");
            if (trim(c.name).empty()) c.name = L"未命名字段";
            if (trim(c.code).empty()) c.code = generateCode(c.name, p.roots);
            if (c.code.empty()) c.code = L"column";
            if (!isValidType(c.logicalType)) c.logicalType = L"varchar";
            c.length = std::max(1, std::min(c.length, 65535));
            c.precision = std::max(1, std::min(c.precision, 38));
            c.scale = std::max(0, std::min(c.scale, c.precision));
            if (c.pk) c.notNull = true;
        }
        std::vector<std::wstring> usedIndexNames;
        std::vector<IndexDef> normalIndexes;
        IndexDef primaryIndex;
        bool hadPrimary = false;
        for (auto& idx : e.indexes) {
            if (trim(idx.id).empty()) idx.id = newId(L"idx");
            std::vector<std::wstring> cols;
            for (const auto& code : idx.columns) {
                for (const auto& c : e.columns) {
                    if (lower(c.code) == lower(code)) { cols.push_back(c.code); break; }
                }
            }
            if (cols.empty()) continue;
            if (idx.primary) {
                if (!hadPrimary) {
                    primaryIndex = idx;
                    hadPrimary = true;
                }
                continue;
            }
            if (trim(idx.name).empty()) idx.name = L"idx_" + lower(e.table) + L"_" + formatInt((long long)normalIndexes.size() + 1);
            idx.name = makeUnique(idx.name, usedIndexNames);
            usedIndexNames.push_back(idx.name);
            idx.columns = cols;
            normalIndexes.push_back(idx);
        }
        std::vector<std::wstring> primaryCols;
        for (const auto& c : e.columns) if (c.pk) primaryCols.push_back(c.code);
        std::vector<IndexDef> cleanIndexes;
        if (!primaryCols.empty()) {
            IndexDef pk = hadPrimary ? primaryIndex : IndexDef{};
            if (trim(pk.id).empty()) pk.id = L"pk_" + e.id;
            if (trim(pk.name).empty() || lower(pk.name) == lower(L"pk_" + e.table))
                pk.name = L"pkidx_" + lower(e.table);
            pk.name = makeUnique(pk.name, usedIndexNames);
            pk.columns = primaryCols;
            pk.unique = true;
            pk.primary = true;
            cleanIndexes.push_back(pk);
        }
        for (auto& idx : normalIndexes) cleanIndexes.push_back(idx);
        e.indexes = std::move(cleanIndexes);
        if (e.partition.field.empty()) e.partition.field = L"dt";
        if (e.partition.fieldType.empty()) e.partition.fieldType = L"STRING";
        if (e.partition.format.empty()) e.partition.format = L"yyyyMMdd";
        if (e.partition.path.empty()) e.partition.path = L"/data/warehouse/${layer}/${table}";
        if (e.partition.storage.empty()) e.partition.storage = L"PARQUET";
    }

    std::vector<Relation> clean;
    for (auto& r : p.relations) {
        if (!findEntity(p, r.sourceId) || !findEntity(p, r.targetId)) continue;
        if (r.sourceId == r.targetId) continue;
        if (trim(r.id).empty()) r.id = newId(L"rel");
        clean.push_back(r);
    }
    p.relations.swap(clean);

    for (auto& r : p.roots) {
        if (trim(r.id).empty()) r.id = newId(L"root");
        if (trim(r.term).empty()) continue;
        if (trim(r.abbr).empty()) r.abbr = upper(r.term);
        if (trim(r.category).empty()) r.category = L"自定义";
    }
    p.roots.erase(std::remove_if(p.roots.begin(), p.roots.end(),
                                 [](const WordRoot& r) { return trim(r.term).empty(); }), p.roots.end());
}

namespace {

json::Value columnToJson(const Column& c) {
    json::Value j = json::Value::object();
    j.set("id", c.id);
    j.set("name", c.name);
    j.set("code", c.code);
    j.set("type", c.logicalType);
    j.set("length", c.length);
    j.set("precision", c.precision);
    j.set("scale", c.scale);
    j.set("pk", c.pk);
    j.set("notNull", c.notNull);
    j.set("autoInc", c.autoInc);
    j.set("defaultValue", c.defaultValue);
    j.set("comment", c.comment);
    j.set("nativeType", c.nativeType);
    j.set("color", c.color);
    return j;
}

Column columnFromJson(const json::Value& j) {
    Column c;
    c.id = j.getWString("id");
    c.name = j.getWString("name");
    c.code = j.getWString("code");
    c.logicalType = j.getWString("type", L"varchar");
    c.length = (int)j.getInt("length", 128);
    c.precision = (int)j.getInt("precision", 18);
    c.scale = (int)j.getInt("scale", 2);
    c.pk = j.getBool("pk");
    c.notNull = j.getBool("notNull");
    c.autoInc = j.getBool("autoInc");
    c.defaultValue = j.getWString("defaultValue");
    c.comment = j.getWString("comment");
    c.nativeType = j.getWString("nativeType");
    c.color = j.getWString("color");
    return c;
}

json::Value partitionToJson(const Partition& p) {
    json::Value j = json::Value::object();
    j.set("enabled", p.enabled);
    j.set("field", p.field);
    j.set("fieldType", p.fieldType);
    j.set("format", p.format);
    j.set("path", p.path);
    j.set("storage", p.storage);
    return j;
}

Partition partitionFromJson(const json::Value& j) {
    Partition p;
    p.enabled = j.getBool("enabled");
    p.field = j.getWString("field", L"dt");
    p.fieldType = j.getWString("fieldType", L"STRING");
    p.format = j.getWString("format", L"yyyyMMdd");
    p.path = j.getWString("path", L"/data/warehouse/${layer}/${table}");
    p.storage = j.getWString("storage", L"PARQUET");
    return p;
}

json::Value indexToJson(const IndexDef& idx) {
    json::Value j = json::Value::object();
    j.set("id", idx.id);
    j.set("name", idx.name);
    j.set("unique", idx.unique);
    j.set("primary", idx.primary);
    json::Value cols = json::Value::array();
    for (const auto& c : idx.columns) cols.push(json::Value(c));
    j.set("columns", cols);
    return j;
}

IndexDef indexFromJson(const json::Value& j) {
    IndexDef idx;
    idx.id = j.getWString("id");
    idx.name = j.getWString("name");
    idx.unique = j.getBool("unique");
    idx.primary = j.getBool("primary");
    const json::Value* cols = j.getArray("columns");
    if (cols) for (const auto& c : cols->items()) {
        if (c.isString()) idx.columns.push_back(c.asString());
    }
    return idx;
}

json::Value entityToJson(const Entity& e) {
    json::Value j = json::Value::object();
    j.set("id", e.id);
    j.set("regionId", e.regionId);
    j.set("name", e.name);
    j.set("table", e.table);
    j.set("comment", e.comment);
    j.set("database", e.database);
    j.set("cardColor", e.cardColor);
    j.set("fontColor", e.fontColor);
    j.set("x", e.x);
    j.set("y", e.y);
    j.set("partition", partitionToJson(e.partition));
    json::Value cols = json::Value::array();
    for (const auto& c : e.columns) cols.push(columnToJson(c));
    j.set("columns", cols);
    json::Value indexes = json::Value::array();
    for (const auto& idx : e.indexes) indexes.push(indexToJson(idx));
    j.set("indexes", indexes);
    return j;
}

Entity entityFromJson(const json::Value& j) {
    Entity e;
    e.id = j.getWString("id");
    e.regionId = j.getWString("regionId");
    e.name = j.getWString("name");
    e.table = j.getWString("table");
    e.comment = j.getWString("comment");
    e.database = j.getWString("database");
    e.cardColor = j.getWString("cardColor");
    e.fontColor = j.getWString("fontColor");
    e.x = (int)j.getInt("x");
    e.y = (int)j.getInt("y");
    const json::Value* part = j.find("partition");
    if (part && part->isObject()) e.partition = partitionFromJson(*part);
    const json::Value* cols = j.getArray("columns");
    if (cols) for (const auto& c : cols->items()) e.columns.push_back(columnFromJson(c));
    const json::Value* indexes = j.getArray("indexes");
    if (indexes) for (const auto& idx : indexes->items()) {
        if (idx.isObject()) e.indexes.push_back(indexFromJson(idx));
    }
    return e;
}

json::Value relationToJson(const Relation& r) {
    json::Value j = json::Value::object();
    j.set("id", r.id);
    j.set("name", r.name);
    j.set("sourceId", r.sourceId);
    j.set("targetId", r.targetId);
    j.set("cardinality", cardinalityId(r.cardinality));
    j.set("generateFk", r.generateFk);
    return j;
}

Relation relationFromJson(const json::Value& j) {
    Relation r;
    r.id = j.getWString("id");
    r.name = j.getWString("name");
    r.sourceId = j.getWString("sourceId");
    r.targetId = j.getWString("targetId");
    r.cardinality = parseCardinality(j.getWString("cardinality", L"1:N"));
    r.generateFk = j.getBool("generateFk", true);
    return r;
}

} // namespace

json::Value projectToJson(const Project& p) {
    json::Value j = json::Value::object();
    j.set("name", p.name);
    j.set("description", p.description);
    j.set("database", p.database);
    json::Value dbs = json::Value::array();
    for (const auto& d : p.databases) dbs.push(json::Value(d));
    j.set("databases", dbs);
    j.set("schema", p.schema);
    j.set("author", p.author);
    j.set("rootPath", p.rootPath);
    j.set("level", levelId(p.level));

    json::Value regions = json::Value::array();
    for (const auto& r : p.regions) {
        json::Value jr = json::Value::object();
        jr.set("id", r.id);
        jr.set("name", r.name);
        jr.set("layer", r.layer);
        jr.set("color", r.color);
        jr.set("zoom", json::Value(r.zoom));
        regions.push(jr);
    }
    j.set("regions", regions);

    json::Value entities = json::Value::array();
    for (const auto& e : p.entities) entities.push(entityToJson(e));
    j.set("entities", entities);

    json::Value relations = json::Value::array();
    for (const auto& r : p.relations) relations.push(relationToJson(r));
    j.set("relations", relations);

    json::Value roots = json::Value::array();
    for (const auto& r : p.roots) {
        json::Value jr = json::Value::object();
        jr.set("id", r.id);
        jr.set("term", r.term);
        jr.set("abbr", r.abbr);
        jr.set("category", r.category);
        jr.set("description", r.description);
        roots.push(jr);
    }
    j.set("wordRoots", roots);

    json::Value logs = json::Value::array();
    for (const auto& e : p.changeLog) {
        json::Value jl = json::Value::object();
        jl.set("time", e.time);
        jl.set("user", e.user);
        jl.set("host", e.host);
        jl.set("message", e.message);
        logs.push(jl);
    }
    j.set("changeLog", logs);
    return j;
}

bool projectFromJson(const json::Value& value, Project& out, std::wstring* error) {
    if (!value.isObject()) {
        if (error) *error = L"模型数据格式错误：project 不是对象";
        return false;
    }
    Project p;
    p.name = value.getWString("name", L"未命名模型");
    p.description = value.getWString("description");
    p.database = value.getWString("database", L"PostgreSQL");
    const json::Value* dbs = value.getArray("databases");
    if (dbs) for (const auto& d : dbs->items()) {
        if (d.isString()) p.databases.push_back(d.asString());
    }
    p.schema = value.getWString("schema", L"public");
    p.author = value.getWString("author");
    p.rootPath = value.getWString("rootPath", L"/data/warehouse");
    p.level = parseLevel(value.getWString("level", L"physical"));

    const json::Value* regions = value.getArray("regions");
    if (regions) {
        for (const auto& jr : regions->items()) {
            if (!jr.isObject()) continue;
            Region r;
            r.id = jr.getWString("id");
            r.name = jr.getWString("name");
            r.layer = jr.getWString("layer", L"CUSTOM");
            r.color = jr.getWString("color", L"#64748B");
            r.zoom = jr.getNumber("zoom", 1.0);
            p.regions.push_back(r);
        }
    }
    const json::Value* entities = value.getArray("entities");
    if (entities) {
        for (const auto& je : entities->items()) {
            if (je.isObject()) p.entities.push_back(entityFromJson(je));
        }
    }
    const json::Value* relations = value.getArray("relations");
    if (relations) {
        for (const auto& jr : relations->items()) {
            if (jr.isObject()) p.relations.push_back(relationFromJson(jr));
        }
    }
    const json::Value* roots = value.getArray("wordRoots");
    if (roots) {
        for (const auto& jr : roots->items()) {
            if (!jr.isObject()) continue;
            WordRoot r;
            r.id = jr.getWString("id");
            r.term = jr.getWString("term");
            r.abbr = jr.getWString("abbr");
            r.category = jr.getWString("category", L"自定义");
            r.description = jr.getWString("description");
            p.roots.push_back(r);
        }
    } else {
        p.roots = defaultWordRoots();
    }
    const json::Value* logs = value.getArray("changeLog");
    if (logs) {
        for (const auto& jl : logs->items()) {
            if (!jl.isObject()) continue;
            ChangeLogEntry e;
            e.time = jl.getWString("time");
            e.user = jl.getWString("user");
            e.host = jl.getWString("host");
            e.message = jl.getWString("message");
            // Bound untrusted/oversized entries so a crafted file cannot bloat
            // memory or every subsequent save.
            constexpr size_t kMaxText = 512;
            if (e.time.size() > kMaxText) e.time.resize(kMaxText);
            if (e.user.size() > kMaxText) e.user.resize(kMaxText);
            if (e.host.size() > kMaxText) e.host.resize(kMaxText);
            if (e.message.size() > kMaxText) e.message.resize(kMaxText);
            p.changeLog.push_back(std::move(e));
        }
        constexpr size_t kMaxEntries = 400;
        if (p.changeLog.size() > kMaxEntries) {
            p.changeLog.erase(p.changeLog.begin(),
                              p.changeLog.begin() + (p.changeLog.size() - kMaxEntries));
        }
    }
    normalizeProject(p);
    out = std::move(p);
    return true;
}

std::string serializeProject(const Project& p) {
    json::Value doc = json::Value::object();
    doc.set("format", kFormat);
    doc.set("version", kVersion);
    doc.set("generator", L"Data Model Management Tool 1.0");
    doc.set("savedAt", nowLocalString());
    doc.set("project", projectToJson(p));
    // Compact output: .dmt is encrypted anyway, and pretty printing inflated
    // files (and every undo snapshot) by 40-50%.
    return doc.dump(false);
}

bool deserializeProject(const std::string& text, Project& out, std::wstring* error) {
    json::Value doc;
    std::string err;
    if (!json::parse(text, doc, err)) {
        if (error) *error = L"文件解析失败：" + utf8ToWide(err);
        return false;
    }
    if (!doc.isObject()) {
        if (error) *error = L"不是有效的 .dmt 模型文件";
        return false;
    }
    std::wstring format = doc.getWString("format");
    if (!format.empty() && format != kFormat && format != L"DataCraft DMR") {
        if (error) *error = L"不支持的模型文件格式：" + format;
        return false;
    }
    long long version = doc.getInt("version", 1);
    if (version > 100) {
        if (error) *error = L"模型文件版本过新，请升级 Data Model Management Tool";
        return false;
    }
    const json::Value* project = doc.find("project");
    if (!project) {
        if (error) *error = L"模型文件缺少 project 数据";
        return false;
    }
    return projectFromJson(*project, out, error);
}

bool saveProjectFile(const std::wstring& path, const Project& p, std::wstring* error) {
    std::string text = serializeProject(p);
    std::string salt, iv, cipher;
    if (!aesEncryptSalted(text, salt, iv, cipher, error)) return false;
    // v3 container: magic(7) version(1) stamp(8) salt(16) iv(16) mac(32) cipher
    // Header bytes 0..47 are covered by the HMAC together with the ciphertext.
    std::string file;
    file.reserve(80 + cipher.size());
    file.append("DMRAES1", 7);
    file.push_back((char)3);
    FILETIME ft{};
    GetSystemTimeAsFileTime(&ft);
    uint64_t stamp = ((uint64_t)ft.dwHighDateTime << 32) | (uint64_t)ft.dwLowDateTime;
    for (int i = 0; i < 8; ++i) file.push_back((char)((stamp >> (i * 8)) & 0xFF));
    file += salt;
    file += iv;
    std::string mac;
    if (!saltedHmac(salt, file + cipher, mac, error)) return false;
    file += mac;
    file += cipher;
    // The loader refuses >200MB; never write a file we cannot reopen.
    if (file.size() > 200u * 1024u * 1024u) {
        if (error) *error = L"模型数据过大，超过 200MB 上限，无法保存。";
        return false;
    }
    if (!writeFileBytesAtomic(path, file, error)) return false;
    return true;
}

bool loadProjectFile(const std::wstring& path, Project& out, std::wstring* error) {
    std::string text;
    if (!readFileBytes(path, text, error)) return false;
    if (text.size() >= 32 && text.compare(0, 7, "DMRAES1") == 0) {
        unsigned char version = (unsigned char)text[7];
        if (version == 1) {
            std::string iv = text.substr(16, 16);
            std::string cipher = text.substr(32);
            std::string plain;
            if (!aesDecrypt(iv, cipher, plain, error)) return false;
            return deserializeProject(plain, out, error);
        }
        if (version == 2) {
            if (text.size() < 48) {
                if (error) *error = L"加密模型文件不完整。";
                return false;
            }
            std::string salt = text.substr(16, 16);
            std::string iv = text.substr(32, 16);
            std::string cipher = text.substr(48);
            std::string plain;
            if (!aesDecryptSalted(salt, iv, cipher, plain, error)) return false;
            return deserializeProject(plain, out, error);
        }
        if (version == 3) {
            if (text.size() < 80) {
                if (error) *error = L"加密模型文件不完整。";
                return false;
            }
            std::string salt = text.substr(16, 16);
            std::string iv = text.substr(32, 16);
            std::string mac = text.substr(48, 32);
            std::string cipher = text.substr(80);
            if (cipher.empty() || (cipher.size() % 16) != 0) {
                if (error) *error = L"加密模型文件不完整。";
                return false;
            }
            // Verify integrity before decrypting (rejects bit-flip tampering).
            if (!verifySaltedHmac(salt, text.substr(0, 48) + cipher, mac)) {
                if (error) *error = L"模型文件校验失败，文件可能已损坏或被篡改。";
                return false;
            }
            std::string plain;
            if (!aesDecryptSalted(salt, iv, cipher, plain, error)) return false;
            return deserializeProject(plain, out, error);
        }
        if (error) *error = L"不支持的加密模型版本。";
        return false;
    }
    // Older plain JSON .dmt files remain readable.
    return deserializeProject(text, out, error);
}

std::wstring modelDefaultDatabase(const Project& p) {
    if (!p.databases.empty()) return p.databases.front();
    return p.database.empty() ? L"PostgreSQL" : p.database;
}

std::wstring entityDatabaseName(const Project& p, const Entity& e) {
    return e.database.empty() ? modelDefaultDatabase(p) : e.database;
}

std::wstring columnCardType(const Column& c) {
    std::wstring label = typeLabel(c.logicalType);
    if (c.logicalType == L"decimal") {
        return label + L"(" + std::to_wstring(c.precision) + L"," + std::to_wstring(c.scale) + L")";
    }
    if (c.logicalType == L"varchar" || c.logicalType == L"char" || c.logicalType == L"nvarchar" ||
        c.logicalType == L"varchar2" || c.logicalType == L"string") {
        return label + L"(" + std::to_wstring(c.length) + L")";
    }
    return label;
}

} // namespace dm
