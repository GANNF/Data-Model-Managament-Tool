#include "dialogs.h"
#include "app.h"
#include "lang.h"
#include "util.h"
#include "theme.h"
#include <algorithm>
#include <commdlg.h>
#include <cstring>
#include <cwctype>
#include <map>
#include <richedit.h>
#include <cstdlib>
#include <sstream>
#include <set>

namespace dm {

namespace {

int toInt(const std::wstring& s, int def, int lo, int hi) {
    std::wstring t = trim(s);
    if (t.empty()) return def;
    wchar_t* end = nullptr;
    long v = wcstol(t.c_str(), &end, 10);
    if (end == t.c_str()) return def;
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    return (int)v;
}

std::wstring codeFromName(const std::wstring& name, const std::vector<WordRoot>& roots, bool lowerCase = true) {
    std::wstring c = generateCode(name, roots);
    if (c.empty()) c = L"COL";
    return lowerCase ? lower(c) : c;
}

Gdiplus::Color colorFromHex(const std::wstring& hex, const Gdiplus::Color& fallback) {
    if (hex.size() != 7 || hex[0] != L'#') return fallback;
    return rgb((uint32_t)wcstoul(hex.c_str() + 1, nullptr, 16));
}

std::wstring sanitizeFileStem(const std::wstring& s) {
    std::wstring out;
    for (wchar_t c : s) {
        if (c == L'\\' || c == L'/' || c == L':' || c == L'*' || c == L'?' || c == L'"' ||
            c == L'<' || c == L'>' || c == L'|') out.push_back(L'_');
        else out.push_back(c);
    }
    out = trim(out);
    return out.empty() ? L"模型" : out;
}

int countSubstring(const std::wstring& text, const std::wstring& needle) {
    if (needle.empty()) return 0;
    int n = 0;
    size_t pos = 0;
    while ((pos = text.find(needle, pos)) != std::wstring::npos) {
        ++n;
        pos += needle.size();
    }
    return n;
}

void drawPill(Gdiplus::Graphics& g, const Gdiplus::RectF& r, const std::wstring& text, Gdiplus::Font& font,
              const Gdiplus::Color& fill, const Gdiplus::Color& fg, float radius) {
    fillRoundRect(g, r, radius, fill);
    drawText(g, text, font, r, fg, Gdiplus::StringAlignmentCenter);
}

// Approximate rendered width of a label at 100% scale (CJK ~15px, Latin ~8px).
int approxTextWidth(const std::wstring& s) {
    int w = 0;
    for (wchar_t c : s) w += (c < 128) ? 8 : 15;
    return w;
}

// Horizontal advance needed by one checkbox: box + gap + localized caption + gap.
int toggleAdvance(const wchar_t* label, int gap = 26) {
    return 18 + 9 + approxTextWidth(tr(label)) + gap;
}

// Empty field names are shown localized (the stored value stays empty).
std::wstring displayFieldName(const std::wstring& name) {
    return name.empty() ? tr(L"未命名") : name;
}

// Type name without parameters, e.g. "VARCHAR(128)" -> "VARCHAR".
std::wstring nativeTypeBase(const std::wstring& native) {
    size_t paren = native.find(L'(');
    std::wstring out = paren == std::wstring::npos ? native : native.substr(0, paren);
    while (!out.empty() && (out.back() == L' ' || out.back() == L'\t')) out.pop_back();
    return out;
}

// Lower-case, parameter-less type name and dedupe key for the picker.
std::wstring typeKeyFor(const std::wstring& db, const TypeOption& t) {
    Column probe;
    probe.logicalType = t.id;
    std::wstring native = nativeTypeFor(db, probe);
    if (native.empty()) native = t.label;
    return lower(nativeTypeBase(native));
}

std::vector<TypeOption> filterTypesForDatabase(const std::wstring& db) {
    std::vector<TypeOption> out;
    std::set<std::wstring> seen;
    for (const auto& t : typeOptionsForDatabase(db)) {
        std::wstring key = typeKeyFor(db, t);
        if (key.empty() || !seen.insert(key).second) continue;
        out.push_back(t);
    }
    return out;
}

struct SqlRun {
    std::wstring text;
    Gdiplus::Color color;
    bool bold = false;
};

const std::set<std::wstring>& sqlKeywords() {
    static const std::set<std::wstring> keywords = {
        L"select", L"from", L"where", L"create", L"table", L"if", L"not", L"exists", L"drop",
        L"alter", L"add", L"constraint", L"primary", L"key", L"foreign", L"references", L"unique",
        L"comment", L"on", L"column", L"partitioned", L"by", L"partition", L"stored", L"as",
        L"location", L"row", L"format", L"delimited", L"fields", L"terminated", L"using", L"engine",
        L"default", L"charset", L"auto_increment", L"identity", L"generated", L"always", L"null",
        L"and", L"or", L"in", L"is", L"values", L"insert", L"update", L"delete", L"set", L"index",
        L"distributed", L"buckets", L"properties", L"order", L"group", L"having", L"join", L"left",
        L"right", L"inner", L"outer", L"limit", L"asc", L"desc", L"cascade", L"purge", L"object_id",
        L"exec", L"sp_addextendedproperty", L"level0type", L"level0name", L"level1type", L"level1name",
        L"level2type", L"level2name", L"merge", L"tree", L"duplicate", L"replication_num",
    };
    return keywords;
}

const std::set<std::wstring>& sqlTypes() {
    static const std::set<std::wstring> types = {
        L"int", L"integer", L"bigint", L"smallint", L"tinyint", L"decimal", L"numeric", L"number",
        L"float", L"double", L"varchar", L"varchar2", L"nvarchar", L"char", L"string", L"text",
        L"clob", L"blob", L"date", L"time", L"datetime", L"datetime2", L"timestamp", L"boolean", L"bit",
        L"json", L"jsonb", L"raw", L"binary", L"varbinary", L"longtext", L"longblob",
        L"uint8", L"int32", L"int64", L"map", L"array", L"struct",
    };
    return types;
}

void appendSqlRun(std::vector<SqlRun>& runs, const std::wstring& text, const Gdiplus::Color& color, bool bold) {
    if (text.empty()) return;
    if (!runs.empty() && runs.back().bold == bold && runs.back().color.GetValue() == color.GetValue()) {
        runs.back().text += text;
        return;
    }
    runs.push_back(SqlRun{ text, color, bold });
}

void tokenizeSqlLine(const std::wstring& line, std::vector<SqlRun>& runs) {
    const Gdiplus::Color normal = rgb(0x1F2937);
    const Gdiplus::Color keyword = rgb(0x1D4ED8);
    const Gdiplus::Color type = rgb(0x7C3AED);
    const Gdiplus::Color stringColor = rgb(0xB91C1C);
    const Gdiplus::Color number = rgb(0x047857);
    const Gdiplus::Color comment = rgb(0x6B7280);
    const Gdiplus::Color ident = rgb(0x92400E);
    std::wstring plain;
    size_t i = 0;
    auto flush = [&]() {
        if (!plain.empty()) {
            appendSqlRun(runs, plain, normal, false);
            plain.clear();
        }
    };
    while (i < line.size()) {
        wchar_t c = line[i];
        if (c == L'-' && i + 1 < line.size() && line[i + 1] == L'-') {
            flush();
            appendSqlRun(runs, line.substr(i), comment, false);
            return;
        }
        if (c == L'\'') {
            flush();
            size_t j = i + 1;
            while (j < line.size()) {
                if (line[j] == L'\'' && j + 1 < line.size() && line[j + 1] == L'\'') { j += 2; continue; }
                if (line[j] == L'\'') { ++j; break; }
                ++j;
            }
            appendSqlRun(runs, line.substr(i, j - i), stringColor, false);
            i = j;
            continue;
        }
        if (c == L'\x60') {
            flush();
            size_t j = line.find(L'\x60', i + 1);
            j = (j == std::wstring::npos) ? line.size() : j + 1;
            appendSqlRun(runs, line.substr(i, j - i), ident, false);
            i = j;
            continue;
        }
        if (iswdigit(c) && (i == 0 || !iswalnum(line[i - 1]))) {
            flush();
            size_t j = i;
            while (j < line.size() && (iswdigit(line[j]) || line[j] == L'.')) ++j;
            appendSqlRun(runs, line.substr(i, j - i), number, false);
            i = j;
            continue;
        }
        if (iswalpha(c) || c == L'_') {
            flush();
            size_t j = i + 1;
            while (j < line.size() && (iswalnum(line[j]) || line[j] == L'_' || line[j] == L'$')) ++j;
            std::wstring word = lower(line.substr(i, j - i));
            if (sqlKeywords().count(word)) appendSqlRun(runs, line.substr(i, j - i), keyword, true);
            else if (sqlTypes().count(word)) appendSqlRun(runs, line.substr(i, j - i), type, false);
            else appendSqlRun(runs, line.substr(i, j - i), normal, false);
            i = j;
            continue;
        }
        plain.push_back(c);
        ++i;
    }
    flush();
}

void tokenizeSqlBlockLine(const std::wstring& line, bool& inBlock, std::vector<SqlRun>& runs) {
    const Gdiplus::Color comment = rgb(0x6B7280);
    size_t i = 0;
    while (i < line.size()) {
        if (inBlock) {
            size_t end = line.find(L"*/", i);
            if (end == std::wstring::npos) {
                appendSqlRun(runs, line.substr(i), comment, false);
                return;
            }
            appendSqlRun(runs, line.substr(i, end + 2 - i), comment, false);
            i = end + 2;
            inBlock = false;
            continue;
        }
        size_t start = line.find(L"/*", i);
        if (start == std::wstring::npos) {
            std::vector<SqlRun> tmp;
            tokenizeSqlLine(line.substr(i), tmp);
            for (const auto& r : tmp) appendSqlRun(runs, r.text, r.color, r.bold);
            return;
        }
        if (start > i) {
            std::vector<SqlRun> tmp;
            tokenizeSqlLine(line.substr(i, start - i), tmp);
            for (const auto& r : tmp) appendSqlRun(runs, r.text, r.color, r.bold);
        }
        size_t end = line.find(L"*/", start + 2);
        if (end == std::wstring::npos) {
            appendSqlRun(runs, line.substr(start), comment, false);
            inBlock = true;
            return;
        }
        appendSqlRun(runs, line.substr(start, end + 2 - start), comment, false);
        i = end + 2;
    }
}

std::string rtfEscape(const std::wstring& text) {
    std::string out;
    out.reserve(text.size() * 2);
    for (wchar_t c : text) {
        if (c == L'\\' || c == L'{' || c == L'}') {
            out.push_back('\\');
            out.push_back((char)c);
        } else if (c == L'\r' || c == L'\n') {
            out.push_back(' ');
        } else if (c < 128) {
            out.push_back((char)c);
        } else {
            out += "\\u";
            out += std::to_string((int)(short)c);
            out.push_back('?');
        }
    }
    return out;
}

struct RtfStreamData {
    const std::string* text = nullptr;
    size_t pos = 0;
};

DWORD CALLBACK rtfStreamCallback(DWORD_PTR cookie, LPBYTE buffer, LONG cb, LONG* pcb) {
    auto* data = (RtfStreamData*)cookie;
    if (!data || !data->text) {
        *pcb = 0;
        return 0;
    }
    size_t left = data->text->size() - data->pos;
    size_t take = std::min<size_t>(left, (size_t)cb);
    if (take > 0) {
        memcpy(buffer, data->text->data() + data->pos, take);
        data->pos += take;
    }
    *pcb = (LONG)take;
    return 0;
}

std::vector<std::wstring> splitSqlLines(const std::wstring& sql) {
    std::vector<std::wstring> lines;
    std::wstring cur;
    for (wchar_t c : sql) {
        if (c == L'\n') {
            if (!cur.empty() && cur.back() == L'\r') cur.pop_back();
            lines.push_back(cur);
            cur.clear();
        } else if (c == L'\r') {
            // ignore; newline will terminate
        } else {
            cur.push_back(c);
        }
    }
    if (!cur.empty() || lines.empty()) lines.push_back(cur);
    return lines;
}

// ---------------------------------------------------------------------------
// Entity editor
// ---------------------------------------------------------------------------

class EntityEditorDialog : public DialogBase {
public:
    EntityEditorDialog(App* app, const Entity& initial, bool isNew, const std::wstring& focusColumnId = L"")
        : DialogBase(app, isNew ? L"新建数据实体" : L"编辑数据实体", 1180, 920),
          entity_(initial), isNew_(isNew) {
        if (isNew_ && trim(entity_.name) == L"新建实体") entity_.name.clear();
        if (entity_.columns.empty()) {
            Column c;
            c.id = newId(L"c");
            c.name = L"主键编号";
            c.code = L"id";
            c.logicalType = L"bigint";
            c.pk = true;
            c.notNull = true;
            c.comment = L"主键标识";
            entity_.columns.push_back(c);
        }
        selectedField_ = 0;
        if (!focusColumnId.empty()) {
            for (size_t i = 0; i < entity_.columns.size(); ++i) {
                if (entity_.columns[i].id == focusColumnId) { selectedField_ = (int)i; break; }
            }
        }
        for (const auto& c : entity_.columns) originalFieldIds_.insert(c.id);
    }

    const Entity& result() const { return entity_; }
    const std::vector<WordRoot>& resultRoots() const { return newRoots_; }

protected:
    static constexpr int ENT_NAME = 101;
    static constexpr int ENT_REGION = 102;
    static constexpr int ENT_TABLE = 103;
    static constexpr int ENT_COMMENT = 104;
    static constexpr int ENT_DB = 105;
    static constexpr int PART_FIELD = 110;
    static constexpr int PART_FORMAT = 111;
    static constexpr int PART_STORAGE = 112;
    static constexpr int PART_PATH = 113;
    static constexpr int PART_TOGGLE = 114;
    static constexpr int FLD_NAME = 201;
    static constexpr int FLD_CODE = 202;
    static constexpr int FLD_TYPE = 203;
    static constexpr int FLD_NATIVE = 204;
    static constexpr int FLD_LENGTH = 205;
    static constexpr int FLD_PREC = 206;
    static constexpr int FLD_SCALE = 207;
    static constexpr int FLD_DEFAULT = 208;
    static constexpr int FLD_COMMENT = 209;
    static constexpr int FLD_PK = 210;
    static constexpr int FLD_NOTNULL = 211;
    static constexpr int FLD_AUTO = 212;
    static constexpr int BTN_ADD = 600;
    static constexpr int BTN_DEL = 601;
    static constexpr int BTN_UP = 602;
    static constexpr int BTN_DOWN = 603;
    static constexpr int BTN_GEN = 604;
    static constexpr int BTN_INDEX = 605;

    // Dialect-specific logical types shown in the field type picker.
    std::vector<TypeOption> types_;

    std::wstring activeDatabase() const {
        auto* c = findCombo(ENT_DB);
        if (c && c->index > 0 && c->index < (int)dbIds_.size()) return dbIds_[(size_t)c->index];
        return app_->project().database.empty() ? L"PostgreSQL" : app_->project().database;
    }

    std::vector<std::wstring> typeComboItems() const {
        std::vector<std::wstring> items;
        std::wstring db = activeDatabase();
        for (const auto& t : types_) items.push_back(typeKeyFor(db, t));
        return items;
    }

    int typeIndexOf(const std::wstring& logicalType) const {
        for (size_t i = 0; i < types_.size(); ++i) if (types_[i].id == logicalType) return (int)i;
        return -1;
    }

    void onBuild() override {
        addEdit(ENT_NAME, SRect(28, 112, 520, 40), entity_.name, L"例如：客户明细");
        int regionIndex = 0;
        std::vector<std::wstring> regionNames;
        for (size_t i = 0; i < app_->project().regions.size(); ++i) {
            const auto& r = app_->project().regions[i];
            regionNames.push_back(r.layer + L"  ·  " + r.name);
            if (r.id == entity_.regionId) regionIndex = (int)i;
        }
        if (entity_.regionId.empty() && !app_->project().regions.empty()) {
            entity_.regionId = app_->project().regions.front().id;
        }
        addCombo(ENT_REGION, SRect(620, 112, 532, 40), regionNames, regionIndex);
        addEdit(ENT_TABLE, SRect(28, 182, 360, 40), entity_.table, L"留空按词根自动生成");
        dbIds_.clear();
        dbIds_.push_back(L"");
        std::vector<std::wstring> dbNames = { L"跟随模型默认" };
        int dbIndex = 0;
        std::vector<std::wstring> selectedDbs = app_->project().databases;
        if (selectedDbs.empty()) selectedDbs.push_back(app_->project().database.empty() ? L"PostgreSQL" : app_->project().database);
        for (const auto& d : selectedDbs) {
            dbIds_.push_back(d);
            dbNames.push_back(dbDisplayName(d));
            if (lower(d) == lower(entity_.database)) dbIndex = (int)dbIds_.size() - 1;
        }
        addCombo(ENT_DB, SRect(400, 182, 200, 40), dbNames, dbIndex);
        addEdit(ENT_COMMENT, SRect(620, 182, 532, 40), entity_.comment, L"实体业务含义", true, false, false, true);

        addButton(BTN_ADD, SRect(330, 226, 32, 32), L"+", ButtonStyle::Primary, true, true);
        addButton(BTN_DEL, SRect(370, 226, 32, 32), L"-", ButtonStyle::Secondary, true, true);
        addButton(BTN_UP, SRect(410, 226, 32, 32), L"↑", ButtonStyle::Ghost, true, true);
        addButton(BTN_DOWN, SRect(450, 226, 32, 32), L"↓", ButtonStyle::Ghost, true, true);

        // Type picker follows the selected database's dialect.
        types_ = filterTypesForDatabase(activeDatabase());
        int typeIndex = typeIndexOf(entity_.columns[selectedField_].logicalType);
        if (typeIndex < 0) typeIndex = typeIndexOf(L"varchar");
        if (typeIndex < 0) typeIndex = types_.empty() ? -1 : 0;
        addEdit(FLD_NAME, SRect(742, 302, 184, 36), entity_.columns[selectedField_].name, L"逻辑名称");
        addEdit(FLD_CODE, SRect(934, 302, 184, 36), entity_.columns[selectedField_].code, L"物理字段");
        addCombo(FLD_TYPE, SRect(742, 368, 200, 36), typeComboItems(), typeIndex);
        addEdit(FLD_NATIVE, SRect(950, 368, 170, 36), entity_.columns[selectedField_].nativeType, L"留空自动映射");
        addEdit(FLD_LENGTH, SRect(742, 434, 80, 36), formatInt(entity_.columns[selectedField_].length));
        addEdit(FLD_PREC, SRect(830, 434, 80, 36), formatInt(entity_.columns[selectedField_].precision));
        addEdit(FLD_SCALE, SRect(918, 434, 80, 36), formatInt(entity_.columns[selectedField_].scale));
        addButton(BTN_GEN, SRect(1006, 434, 136, 36), L"生成物理名", ButtonStyle::Secondary);
        addButton(BTN_INDEX, SRect(600, 226, 76, 34), L"索引…", ButtonStyle::Secondary);
        // Lay the three checkboxes out from their localized captions so the
        // full "Primary Key" / "NOT NULL" / "Auto Increment" text always fits.
        int pkX = 742;
        int nnX = pkX + toggleAdvance(L"主键", 16);
        int auX = nnX + toggleAdvance(L"非空", 16);
        addToggle(FLD_PK, SRect(pkX, 488, 18, 18), L"主键", entity_.columns[selectedField_].pk);
        addToggle(FLD_NOTNULL, SRect(nnX, 488, 18, 18), L"非空", entity_.columns[selectedField_].notNull);
        addToggle(FLD_AUTO, SRect(auX, 488, 18, 18), L"自增", entity_.columns[selectedField_].autoInc);
        addEdit(FLD_DEFAULT, SRect(742, 540, 392, 36), entity_.columns[selectedField_].defaultValue, L"默认值（原样输出）");
        addEdit(FLD_COMMENT, SRect(742, 612, 392, 52), entity_.columns[selectedField_].comment, L"字段业务含义", true, false, false, true);

        addToggle(PART_TOGGLE, SRect(1040, 692, 18, 18), L"启用", entity_.partition.enabled);
        addEdit(PART_FIELD, SRect(742, 738, 120, 34), entity_.partition.field, L"dt");
        addEdit(PART_FORMAT, SRect(872, 738, 130, 34), entity_.partition.format, L"yyyyMMdd");
        std::vector<std::wstring> storageItems = { L"PARQUET", L"ORC", L"AVRO", L"TEXTFILE" };
        int storageIndex = 0;
        for (size_t i = 0; i < storageItems.size(); ++i) if (storageItems[i] == entity_.partition.storage) storageIndex = (int)i;
        addCombo(PART_STORAGE, SRect(1012, 738, 122, 34), storageItems, storageIndex);
        addEdit(PART_PATH, SRect(742, 804, 392, 34), entity_.partition.path, L"/data/warehouse/${layer}/${table}");

        addButton(CMD_DIALOG_CANCEL, SRect(916, 868, 100, 38), L"取消", ButtonStyle::Secondary);
        addButton(CMD_DIALOG_OK, SRect(1028, 868, 124, 38), isNew_ ? L"创建实体" : L"保存修改", ButtonStyle::Primary);
    }

    void onAfterBuild() override {
        syncFormFromSelected();
        updateTypeControls();
        updatePartitionEnabled();
    }

    void onPaint(Gdiplus::Graphics& g, const RECT&) override {
        drawSectionTitle(g, L"基本信息", 28, 72, 300);
        drawLabel(g, L"实体逻辑名称 *", 28, 92);
        drawLabel(g, L"所属区域", 620, 92);
        drawLabel(g, L"物理表名", 28, 162);
        drawLabel(g, L"数据库", 400, 162);
        drawLabel(g, L"业务说明", 620, 162);
        drawField(g, ENT_NAME, L"");
        drawCombo(g, ENT_REGION, L"");
        drawField(g, ENT_TABLE, L"");
        drawCombo(g, ENT_DB, L"");
        drawField(g, ENT_COMMENT, L"");

        drawSectionTitle(g, L"字段定义", 28, 232, 200);
        drawText(g, L"逻辑名自动匹配词根", *fonts().sm,
                 Gdiplus::RectF((float)S(158), (float)S(234), (float)S(180), (float)S(18)), rgb(theme::MUTED));

        RECT header = SRect(28, 260, 680, 30);
        fillRoundRect(g, Gdiplus::RectF((float)header.left, (float)header.top, (float)(header.right - header.left),
                                        (float)(header.bottom - header.top)), 6.0f * scale_, rgb(0xF1F4F9));
        struct Col { int x; int w; const wchar_t* title; };
        Col cols[] = {
            {28, 36, L"#"}, {64, 130, L"逻辑名称"}, {194, 130, L"物理字段"}, {324, 116, L"类型"},
            {446, 90, L"主键"}, {536, 84, L"非空"}, {620, 88, L"注释"},
        };
        for (const auto& c : cols) {
            drawText(g, c.title, *fonts().boldSm, SRectF(c.x + 6, 260, c.w - 6, 30), rgb(theme::TEXT2));
        }
        RECT table = SRect(28, 290, 680, 320);
        fillRect(g, Gdiplus::RectF((float)table.left, (float)table.top, (float)(table.right - table.left),
                                   (float)(table.bottom - table.top)), rgb(0xFFFFFF));
        int visibleRows = 10;
        int end = std::min((int)entity_.columns.size(), scroll_ + visibleRows);
        for (int i = scroll_; i < end; ++i) {
            const Column& c = entity_.columns[i];
            int row = i - scroll_;
            RECT rr = SRect(28, 290 + row * 32, 680, 32);
            bool sel = i == selectedField_;
            bool hover = i == hoveredField_;
            if (sel) fillRect(g, Gdiplus::RectF((float)rr.left, (float)rr.top, (float)(rr.right - rr.left), (float)(rr.bottom - rr.top)),
                              rgb(theme::ACCENT_SOFT));
            else if (hover) fillRect(g, Gdiplus::RectF((float)rr.left, (float)rr.top, (float)(rr.right - rr.left), (float)(rr.bottom - rr.top)),
                                     rgb(0xF8FAFE));
            Gdiplus::Pen line(rgb(theme::BORDER), 1.0f * scale());
            g.DrawLine(&line, (float)rr.left + 6 * scale(), (float)rr.bottom - 1, (float)rr.right - 6 * scale(), (float)rr.bottom - 1);
            drawText(g, formatInt(i + 1), *fonts().sm, SRectF(34, 290 + row * 32, 28, 32), rgb(theme::MUTED));
            const std::wstring emptyName = tr(L"未命名");
            {
                RawTextScope rawRow; // field name / code / comment are data
                drawText(g, c.name.empty() ? emptyName : c.name, *fonts().base, SRectF(70, 290 + row * 32, 122, 32),
                         rgb(theme::TEXT), Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter, false, true);
                drawText(g, c.code, *fonts().monoSm, SRectF(200, 290 + row * 32, 122, 32), rgb(theme::TEXT2),
                         Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter, false, true);
            }
            drawText(g, lower(nativeTypeFor(activeDatabase(), c)), *fonts().sm, SRectF(330, 290 + row * 32, 108, 32),
                     rgb(theme::TEXT2), Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter, false, true);
            if (c.pk) drawPill(g, SRectF(450, 296 + row * 32, 30, 18), L"PK", *fonts().xs, rgb(theme::ACCENT_SOFT),
                               rgb(theme::ACCENT), 4.0f * scale());
            if (c.notNull) drawText(g, L"●", *fonts().sm, SRectF(540, 290 + row * 32, 24, 32), rgb(theme::SUCCESS),
                                    Gdiplus::StringAlignmentCenter);
            {
                RawTextScope rawComment; // field comment is data
                drawText(g, c.comment, *fonts().sm, SRectF(624, 290 + row * 32, 80, 32), rgb(theme::MUTED),
                         Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter, false, true);
            }
        }
        if (entity_.columns.empty()) {
            drawText(g, L"尚无字段，点击“新增字段”开始", *fonts().base, SRectF(28, 290, 680, 320),
                     rgb(theme::MUTED), Gdiplus::StringAlignmentCenter);
        }
        if ((int)entity_.columns.size() > visibleRows) {
            int total = (int)entity_.columns.size();
            fillRoundRect(g, SRectF(710, 290, 6, 320), 3.0f * scale_, rgb(0xE8EDF5));
            int th = std::max(28, 320 * visibleRows / total);
            int ty = 290 + (320 - th) * scroll_ / std::max(1, total - visibleRows);
            fillRoundRect(g, SRectF(710, ty, 6, th), 3.0f * scale_, rgb(0xB7C3D6));
        }

        drawSectionTitle(g, L"实体配色", 28, 628, 300);
        drawText(g, L"实体字体", *fonts().xs, SRectF(28, 656, 100, 16), rgb(theme::MUTED));
        drawText(g, L"当前字段字体", *fonts().xs, SRectF(28, 726, 120, 16), rgb(theme::MUTED));
        auto drawColorCell = [&](const std::wstring& hex, int y) {
            Gdiplus::RectF box((float)S(28), (float)S(y), (float)S(24), (float)S(24));
            fillRoundRect(g, box, 4.0f * scale_, hex.empty() ? rgb(theme::SURFACE_ALT) : colorFromHex(hex, rgb(theme::SURFACE)));
            strokeRoundRect(g, box, 4.0f * scale_, rgb(theme::BORDER_STRONG), 1.0f * scale());
            RECT def = SRect(56, y, 44, 24);
            fillRoundRect(g, Gdiplus::RectF((float)def.left, (float)def.top, (float)(def.right - def.left), (float)(def.bottom - def.top)),
                          4.0f * scale_, rgb(theme::SURFACE_ALT));
            strokeRoundRect(g, Gdiplus::RectF((float)def.left, (float)def.top, (float)(def.right - def.left), (float)(def.bottom - def.top)),
                            4.0f * scale_, rgb(theme::BORDER), 1.0f * scale());
            drawText(g, L"默认", *fonts().xs, Gdiplus::RectF((float)def.left, (float)def.top, (float)(def.right - def.left), (float)(def.bottom - def.top)),
                     rgb(theme::TEXT2), Gdiplus::StringAlignmentCenter);
        };
        drawColorCell(entity_.fontColor, 676);
        std::wstring fieldColor;
        if (selectedField_ >= 0 && selectedField_ < (int)entity_.columns.size())
            fieldColor = entity_.columns[(size_t)selectedField_].color;
        if (fieldColor.empty()) fieldColor = entity_.fontColor;
        drawColorCell(fieldColor, 746);
        drawText(g, L"使用内置色板；默认表示自动配色", *fonts().xs,
                 SRectF(28, 790, 440, 16), rgb(theme::FAINT), Gdiplus::StringAlignmentNear,
                 Gdiplus::StringAlignmentCenter, false, true);

        // Right-hand inline field editor
        Gdiplus::RectF panel = SRectF(724, 246, 428, 596);
        fillRoundRect(g, panel, 12.0f * scale_, rgb(theme::SURFACE_ALT));
        strokeRoundRect(g, panel, 12.0f * scale_, rgb(theme::BORDER), 1.0f * scale());
        drawText(g, L"字段属性", *fonts().boldMd, SRectF(742, 258, 200, 22), rgb(theme::TEXT));
        drawLabel(g, L"逻辑名称", 742, 284);
        drawLabel(g, L"物理字段", 934, 284);
        drawLabel(g, L"数据类型", 742, 350);
        drawLabel(g, L"原生类型覆盖", 934, 350);
        if (isDecimalType()) {
            drawLabel(g, L"精度", 742, 416);
            drawLabel(g, L"小数位", 862, 416);
        } else {
            drawLabel(g, L"长度", 742, 416);
        }
        drawField(g, FLD_NAME, L"");
        drawField(g, FLD_CODE, L"");
        drawCombo(g, FLD_TYPE, L"");
        drawField(g, FLD_NATIVE, L"");
        if (isDecimalType()) {
            drawField(g, FLD_PREC, L"");
            drawField(g, FLD_SCALE, L"");
        } else {
            drawField(g, FLD_LENGTH, L"");
        }
        drawToggle(g, FLD_PK);
        drawToggle(g, FLD_NOTNULL);
        drawToggle(g, FLD_AUTO);
        drawLabel(g, L"默认值", 742, 522);
        drawLabel(g, L"备注", 742, 594);
        drawField(g, FLD_DEFAULT, L"");
        drawField(g, FLD_COMMENT, L"");

        Gdiplus::Pen div(rgb(theme::BORDER), 1.0f * scale());
        g.DrawLine(&div, (float)S(742), (float)S(666), (float)S(1134), (float)S(666));
        drawText(g, L"分区与存储（大数据数仓）", *fonts().boldMd, SRectF(742, 676, 280, 22), rgb(theme::TEXT));
        drawToggle(g, PART_TOGGLE);
        if (partitionEnabled_) {
            drawLabel(g, L"分区字段", 742, 720);
            drawLabel(g, L"日期格式", 872, 720);
            drawLabel(g, L"存储格式", 1012, 720);
            drawField(g, PART_FIELD, L"");
            drawField(g, PART_FORMAT, L"");
            drawCombo(g, PART_STORAGE, L"");
            drawLabel(g, L"分区基础路径", 742, 786);
            drawField(g, PART_PATH, L"");
            drawText(g, L"支持 ${layer}、${table}、${schema}、${bizdate}", *fonts().xs,
                     SRectF(1010, 786, 124, 16), rgb(theme::MUTED), Gdiplus::StringAlignmentFar);
        } else {
            drawHint(g, L"勾选“启用”后可配置分区字段、日期格式、存储格式和分区路径。", 742, 730, 392);
        }
    }

    void onContentClick(POINT pt) override {
        RECT entColor = SRect(28, 676, 24, 24);
        RECT entDef = SRect(56, 676, 44, 24);
        RECT fldColor = SRect(28, 746, 24, 24);
        RECT fldDef = SRect(56, 746, 44, 24);
        if (pointInRect(entColor, pt)) {
            std::wstring chosen;
            if (chooseColorPalette(app_, entity_.fontColor, true, chosen, hwnd())) { entity_.fontColor = chosen; invalidate(); }
            return;
        }
        if (pointInRect(entDef, pt)) { entity_.fontColor.clear(); invalidate(); return; }
        if (selectedField_ >= 0 && selectedField_ < (int)entity_.columns.size()) {
            Column& col = entity_.columns[(size_t)selectedField_];
            if (pointInRect(fldColor, pt)) {
                std::wstring effective = col.color.empty() ? entity_.fontColor : col.color;
                std::wstring chosen;
                if (chooseColorPalette(app_, effective, true, chosen, hwnd())) { col.color = chosen; invalidate(); }
                return;
            }
            if (pointInRect(fldDef, pt)) { col.color.clear(); invalidate(); return; }
        }
        RECT table = SRect(28, 290, 680, 320);
        if (pointInRect(table, pt)) {
            int row = (pt.y - table.top) / S(32);
            int idx = scroll_ + row;
            if (idx >= 0 && idx < (int)entity_.columns.size()) {
                DWORD now = GetTickCount();
                bool dbl = (now - lastClick_ < 420 && idx == lastRow_);
                selectField(idx);
                lastClick_ = now;
                lastRow_ = idx;
                if (dbl) {
                    SetFocus(getEdit(FLD_NAME));
                    SendMessageW(getEdit(FLD_NAME), EM_SETSEL, 0, -1);
                }
            }
            return;
        }
    }

    void onContentMouseMove(POINT pt) override {
        RECT table = SRect(28, 290, 680, 320);
        int hov = -1;
        if (pointInRect(table, pt)) {
            int idx = scroll_ + (pt.y - table.top) / S(32);
            if (idx >= 0 && idx < (int)entity_.columns.size()) hov = idx;
        }
        if (hov != hoveredField_) {
            hoveredField_ = hov;
            invalidate();
        }
    }

    void onMouseWheel(int delta) override {
        if ((int)entity_.columns.size() <= 10) return;
        int old = scroll_;
        scroll_ -= delta / WHEEL_DELTA;
        scroll_ = std::max(0, std::min(scroll_, (int)entity_.columns.size() - 10));
        if (old != scroll_) invalidate();
    }

    void onButton(int cmd) override {
        if (cmd == BTN_ADD) addField();
        else if (cmd == BTN_DEL) deleteField();
        else if (cmd == BTN_UP) moveField(-1);
        else if (cmd == BTN_DOWN) moveField(1);
        else if (cmd == BTN_GEN) generatePhysicalName();
        else if (cmd == BTN_INDEX) {
            std::vector<IndexDef> indexes;
            if (editEntityIndexesDialog(app_, entity_.table, entity_.columns, entity_.indexes, indexes, hwnd())) {
                entity_.indexes = std::move(indexes);
                invalidate();
            }
        }
    }

    void onComboChanged(int id) override {
        if (id == ENT_REGION) {
            if (trim(getText(ENT_TABLE)).empty()) {
                auto* c = findCombo(ENT_REGION);
                const Region* r = c && c->index >= 0 && c->index < (int)app_->project().regions.size()
                                      ? &app_->project().regions[c->index] : nullptr;
                int u = 0;
                std::wstring t = suggestTableName(getText(ENT_NAME), r, app_->project().roots, &u);
                if (!t.empty()) setText(ENT_TABLE, t);
            }
        } else if (id == ENT_DB) {
            // Rebuild the type list for the newly selected database.
            applyFieldForm();
            types_ = filterTypesForDatabase(activeDatabase());
            auto* c = findCombo(FLD_TYPE);
            if (c && !types_.empty()) {
                int idx = typeIndexOf(entity_.columns[selectedField_].logicalType);
                if (idx < 0) idx = typeIndexOf(L"varchar");
                if (idx < 0) idx = 0;
                c->items = typeComboItems();
                c->index = idx;
                entity_.columns[selectedField_].logicalType = types_[(size_t)idx].id;
                updateTypeControls();
            }
        } else if (id == FLD_TYPE) {
            applyFieldForm();
            updateTypeControls();
        }
        invalidate();
    }

    void onToggleChanged(int id) override {
        if (id == PART_TOGGLE) updatePartitionEnabled();
        else applyFieldForm();
        invalidate();
    }

    void onEditChanged(int id) override {
        if (updatingForm_) return; // programmatic setText must not kill auto-code
        if (id == ENT_NAME) {
            if (trim(getText(ENT_TABLE)).empty()) {
                auto* c = findCombo(ENT_REGION);
                const Region* r = c && c->index >= 0 && c->index < (int)app_->project().regions.size()
                                      ? &app_->project().regions[c->index] : nullptr;
                int u = 0;
                std::wstring t = suggestTableName(getText(ENT_NAME), r, app_->project().roots, &u);
                if (!t.empty() && trim(getText(ENT_NAME)) != L"新建实体") setText(ENT_TABLE, t);
            }
        } else if (id >= FLD_NAME && id <= FLD_COMMENT) {
            if (id == FLD_CODE) autoCode_ = false;
            applyFieldForm();
            if (id == FLD_NAME && autoCode_) {
                std::wstring name = trim(getText(FLD_NAME));
                if (!name.empty()) {
                    int unresolved = 0;
                    std::wstring raw = generateCode(name, app_->project().roots, &unresolved);
                    if (unresolved == 0 && !raw.empty()) {
                        std::wstring code = uniqueFieldCode(lower(raw), selectedField_);
                        updatingForm_ = true;
                        setText(FLD_CODE, code);
                        updatingForm_ = false;
                        if (selectedField_ >= 0 && selectedField_ < (int)entity_.columns.size())
                            entity_.columns[selectedField_].code = code;
                    }
                }
            }
        }
        invalidate();
    }

    void onDialogKey(WPARAM key) override {
        if (key == VK_UP && selectedField_ > 0) {
            selectField(selectedField_ - 1);
        } else if (key == VK_DOWN && selectedField_ + 1 < (int)entity_.columns.size()) {
            selectField(selectedField_ + 1);
        } else if (key == VK_DELETE) {
            deleteField();
        } else if (key == VK_INSERT) {
            addField();
        } else if (key == VK_F2) {
            SetFocus(getEdit(FLD_NAME));
            SendMessageW(getEdit(FLD_NAME), EM_SETSEL, 0, -1);
        }
    }

    void submit() override {
        applyFieldForm();
        std::wstring name = trim(getText(ENT_NAME));
        if (name.empty()) {
            setError(L"请填写实体逻辑名称。");
            SetFocus(getEdit(ENT_NAME));
            return;
        }
        if (entity_.columns.empty()) {
            setError(L"请至少添加一个字段。");
            return;
        }
        std::wstring table = trim(getText(ENT_TABLE));
        auto* regionCombo = findCombo(ENT_REGION);
        const Region* region = regionCombo && regionCombo->index >= 0 &&
                               regionCombo->index < (int)app_->project().regions.size()
                                   ? &app_->project().regions[regionCombo->index] : nullptr;
        if (!region) {
            setError(L"请选择所属区域。");
            return;
        }
        auto* dbCombo = findCombo(ENT_DB);
        if (dbCombo && dbCombo->index >= 0 && dbCombo->index < (int)dbIds_.size())
            entity_.database = dbIds_[dbCombo->index];
        if (table.empty()) {
            int unresolved = 0;
            table = suggestTableName(name, region, app_->project().roots, &unresolved);
            setText(ENT_TABLE, table);
        }
        for (const auto& e : app_->project().entities) {
            if (e.id != entity_.id && lower(e.table) == lower(table)) {
                setError(L"物理表名“" + table + L"”已被实体“" + e.name + L"”使用。");
                SetFocus(getEdit(ENT_TABLE));
                return;
            }
        }

        for (auto& c : entity_.columns) {
            c.name = trim(c.name);
            c.code = trim(c.code);
            if (c.name.empty()) {
                setError(L"字段逻辑名称不能为空。");
                return;
            }
        }
        std::vector<WordRoot> allRoots = app_->project().roots;
        allRoots.insert(allRoots.end(), newRoots_.begin(), newRoots_.end());
        for (size_t i = 0; i < entity_.columns.size(); ++i) {
            Column& c = entity_.columns[i];
            bool newField = isNew_ || originalFieldIds_.find(c.id) == originalFieldIds_.end();
            if (!newField) continue;
            std::wstring oldAuto = codeFromName(c.name, app_->project().roots);
            bool autoCode = c.code.empty() || lower(c.code) == lower(oldAuto) ||
                            c.code.find(L"U+") != std::wstring::npos || c.code == L"new_field";
            auto markUnresolved = [&](const std::wstring& term) {
                for (const auto& r : allRoots) if (lower(r.term) == lower(term)) return;
                WordRoot r;
                r.id = newId(L"wr");
                r.term = term;
                r.abbr = L"AUTO" + formatInt((int)newRoots_.size() + 1);
                bool exists = true;
                int guard = 0;
                while (exists && guard++ < 1000) {
                    exists = false;
                    for (const auto& root : allRoots) {
                        if (lower(root.abbr) == lower(r.abbr)) { exists = true; break; }
                    }
                    if (exists) r.abbr += L"_X";
                }
                r.category = L"自动补充";
                r.description = L"由字段“" + c.name + L"”自动添加，请完善英文缩写";
                newRoots_.push_back(r);
                allRoots.push_back(r);
            };
            auto segments = unknownRootSegments(c.name, allRoots);
            for (const auto& seg : segments) markUnresolved(seg);
            if (!segments.empty() && autoCode) {
                std::wstring code = codeFromName(c.name, allRoots);
                c.code = code;
            }
        }

        std::set<std::wstring> codes;
        for (auto& c : entity_.columns) {
            if (c.code.empty()) c.code = codeFromName(c.name, allRoots);
            if (c.pk) c.notNull = true;
            if (codes.count(lower(c.code))) {
                setError(L"字段物理名“" + c.code + L"”重复，请修改后再保存。");
                return;
            }
            codes.insert(lower(c.code));
        }
        entity_.name = name;
        entity_.table = table;
        entity_.comment = trim(getText(ENT_COMMENT));
        entity_.regionId = region->id;
        entity_.partition.enabled = getToggle(PART_TOGGLE);
        entity_.partition.field = trim(getText(PART_FIELD));
        entity_.partition.format = trim(getText(PART_FORMAT));
        entity_.partition.path = trim(getText(PART_PATH));
        auto* storage = findCombo(PART_STORAGE);
        if (storage && storage->index >= 0 && storage->index < (int)storage->items.size())
            entity_.partition.storage = storage->items[storage->index];
        if (entity_.partition.enabled) {
            if (entity_.partition.field.empty()) {
                setError(L"启用分区后必须填写分区字段。");
                return;
            }
            if (entity_.partition.path.empty()) {
                setError(L"启用分区后必须填写分区基础路径。");
                return;
            }
        }
        for (auto& c : entity_.columns) if (c.id.empty()) c.id = newId(L"c");
        if (entity_.id.empty()) entity_.id = newId(L"e");
        close(1);
    }

private:
    const Region* regionAt(int index) const {
        if (index < 0 || index >= (int)app_->project().regions.size()) return nullptr;
        return &app_->project().regions[index];
    }

    void updatePartitionEnabled() {
        bool en = getToggle(PART_TOGGLE);
        partitionEnabled_ = en;
        setEditVisible(PART_FIELD, en);
        setEditVisible(PART_FORMAT, en);
        setEditVisible(PART_PATH, en);
        if (auto* storage = findCombo(PART_STORAGE)) storage->enabled = en;
        invalidate();
    }

    void ensureFieldVisible() {
        if (selectedField_ < scroll_) scroll_ = selectedField_;
        if (selectedField_ >= scroll_ + 10) scroll_ = selectedField_ - 9;
    }

    void selectField(int index) {
        if (index < 0 || index >= (int)entity_.columns.size()) return;
        selectedField_ = index;
        ensureFieldVisible();
        syncFormFromSelected();
        invalidate();
    }

    void syncFormFromSelected() {
        if (selectedField_ < 0 || selectedField_ >= (int)entity_.columns.size()) return;
        updatingForm_ = true;
        const Column& c = entity_.columns[selectedField_];
        // Default names are stored canonically; show them localized.
        setText(FLD_NAME, displayFieldName(c.name));
        setText(FLD_CODE, c.code);
        setText(FLD_NATIVE, c.nativeType);
        setText(FLD_LENGTH, formatInt(c.length));
        setText(FLD_PREC, formatInt(c.precision));
        setText(FLD_SCALE, formatInt(c.scale));
        setText(FLD_DEFAULT, c.defaultValue);
        setText(FLD_COMMENT, c.comment);
        int idx = 0;
        idx = typeIndexOf(c.logicalType);
        setComboIndex(FLD_TYPE, idx);
        setToggle(FLD_PK, c.pk);
        setToggle(FLD_NOTNULL, c.notNull);
        setToggle(FLD_AUTO, c.autoInc);
        autoCode_ = lower(c.code) == lower(uniqueFieldCode(codeFromName(c.name, app_->project().roots), selectedField_));
        updatingForm_ = false;
        updateTypeControls();
    }

    bool isDecimalType() const {
        auto* c = findCombo(FLD_TYPE);
        return c && c->index >= 0 && c->index < (int)types_.size() &&
               types_[(size_t)c->index].id == L"decimal";
    }

    void updateTypeControls() {
        if (!findCombo(FLD_TYPE)) return;
        bool decimal = isDecimalType();
        setEditVisible(FLD_LENGTH, !decimal);
        setEditVisible(FLD_PREC, decimal);
        setEditVisible(FLD_SCALE, decimal);
        if (decimal) {
            setEditRect(FLD_PREC, SRect(742, 439, 110, 26));
            setEditRect(FLD_SCALE, SRect(862, 439, 110, 26));
        } else {
            setEditRect(FLD_LENGTH, SRect(742, 439, 160, 26));
        }
    }

    void applyFieldForm() {
        if (updatingForm_ || selectedField_ < 0 || selectedField_ >= (int)entity_.columns.size()) return;
        Column& c = entity_.columns[selectedField_];
        std::wstring nameText = trim(getText(FLD_NAME));
        // The empty-name placeholder is displayed localized; don't persist it.
        if (nameText == tr(L"未命名")) nameText.clear();
        c.name = nameText;
        c.code = trim(getText(FLD_CODE));
        c.nativeType = trim(getText(FLD_NATIVE));
        auto* typeCombo = findCombo(FLD_TYPE);
        if (typeCombo && typeCombo->index >= 0 && typeCombo->index < (int)types_.size())
            c.logicalType = types_[(size_t)typeCombo->index].id;
        c.length = toInt(getText(FLD_LENGTH), 128, 1, 65535);
        c.precision = toInt(getText(FLD_PREC), 18, 1, 38);
        c.scale = toInt(getText(FLD_SCALE), 2, 0, c.precision);
        c.pk = getToggle(FLD_PK);
        c.notNull = getToggle(FLD_NOTNULL) || c.pk;
        c.autoInc = getToggle(FLD_AUTO);
        c.defaultValue = getText(FLD_DEFAULT);
        c.comment = getText(FLD_COMMENT);
        if (c.pk && !getToggle(FLD_NOTNULL)) setToggle(FLD_NOTNULL, true);
    }

    void addField() {
        applyFieldForm();
        Column c;
        c.id = newId(L"c");
        c.name = tr(L"新字段");
        c.code = uniqueFieldCode(L"new_field");
        c.logicalType = L"varchar";
        c.length = 128;
        entity_.columns.push_back(c);
        selectedField_ = (int)entity_.columns.size() - 1;
        ensureFieldVisible();
        syncFormFromSelected();
        autoCode_ = true;
        clearError();
        SetFocus(getEdit(FLD_NAME));
        SendMessageW(getEdit(FLD_NAME), EM_SETSEL, 0, -1);
        invalidate();
    }

    std::wstring uniqueFieldCode(const std::wstring& base, int exclude = -1) {
        std::set<std::wstring> used;
        for (int i = 0; i < (int)entity_.columns.size(); ++i) {
            if (i != exclude) used.insert(lower(entity_.columns[(size_t)i].code));
        }
        if (!used.count(lower(base))) return base;
        for (int i = 2; i < 1000; ++i) {
            std::wstring v = base + L"_" + formatInt(i);
            if (!used.count(lower(v))) return v;
        }
        return base;
    }

    void deleteField() {
        if (entity_.columns.size() <= 1) {
            setError(L"实体至少需要保留一个字段。");
            return;
        }
        if (selectedField_ < 0 || selectedField_ >= (int)entity_.columns.size()) return;
        entity_.columns.erase(entity_.columns.begin() + selectedField_);
        if (selectedField_ >= (int)entity_.columns.size()) selectedField_ = (int)entity_.columns.size() - 1;
        ensureFieldVisible();
        syncFormFromSelected();
        clearError();
        invalidate();
    }

    void moveField(int delta) {
        int to = selectedField_ + delta;
        if (selectedField_ < 0 || to < 0 || to >= (int)entity_.columns.size()) return;
        std::swap(entity_.columns[selectedField_], entity_.columns[to]);
        selectedField_ = to;
        ensureFieldVisible();
        syncFormFromSelected();
        invalidate();
    }

    void generatePhysicalName() {
        applyFieldForm();
        if (selectedField_ < 0 || selectedField_ >= (int)entity_.columns.size()) return;
        std::wstring name = trim(getText(FLD_NAME));
        if (name.empty()) {
            setError(L"请先填写逻辑名称。");
            return;
        }
        int unresolved = 0;
        std::wstring raw = generateCode(name, app_->project().roots, &unresolved);
        if (unresolved > 0 || raw.empty()) {
            setError(L"词根库中没有完整匹配，未生成物理名。");
            return;
        }
        std::wstring code = uniqueFieldCode(lower(raw), selectedField_);
        setText(FLD_CODE, code);
        entity_.columns[selectedField_].code = code;
        autoCode_ = true;
        clearError();
        invalidate();
    }

    Entity entity_;
    bool isNew_ = false;
    int selectedField_ = 0;
    int hoveredField_ = -1;
    int scroll_ = 0;
    DWORD lastClick_ = 0;
    int lastRow_ = -1;
    bool updatingForm_ = false;
    bool autoCode_ = true;
    bool partitionEnabled_ = false;
    std::set<std::wstring> originalFieldIds_;
    std::vector<WordRoot> newRoots_;
    std::vector<std::wstring> dbIds_;
};

// ---------------------------------------------------------------------------
// Column editor
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// Relation editor
// ---------------------------------------------------------------------------

enum { ID_REL_NAME = 301, ID_REL_SOURCE = 302, ID_REL_TARGET = 303, ID_REL_FK = 304 };

class EntityIndexDialog : public DialogBase {
public:
    EntityIndexDialog(App* app, const std::wstring& table, const std::vector<Column>& columns,
                      const std::vector<IndexDef>& initial)
        : DialogBase(app, L"索引设置", 760, 560), table_(table), columns_(columns), indexes_(initial) {}

    const std::vector<IndexDef>& result() const { return indexes_; }

protected:
    static constexpr int IDX_NAME = 801;
    static constexpr int IDX_UNIQUE = 802;
    static constexpr int IDX_PK = 812;
    static constexpr int IDX_NORMAL = 813;
    static constexpr int BTN_IDX_ADD = 810;
    static constexpr int BTN_IDX_DEL = 811;
    static constexpr int IDX_TO_RIGHT = 820;
    static constexpr int IDX_TO_LEFT = 821;
    static constexpr int IDX_ALL_RIGHT = 822;
    static constexpr int IDX_ALL_LEFT = 823;

    void onBuild() override {
        addEdit(IDX_NAME, SRect(280, 118, 420, 40), L"", L"索引名称");
        addToggle(IDX_PK, SRect(280, 170, 18, 18), L"主键索引", false, false);
        addToggle(IDX_UNIQUE, SRect(390, 170, 18, 18), L"唯一索引", false);
        addToggle(IDX_NORMAL, SRect(500, 170, 18, 18), L"普通索引", true);
        addButton(IDX_TO_RIGHT, SRect(478, 272, 44, 32), L">", ButtonStyle::Secondary);
        addButton(IDX_TO_LEFT, SRect(478, 312, 44, 32), L"<", ButtonStyle::Secondary);
        addButton(IDX_ALL_RIGHT, SRect(478, 352, 44, 32), L">>", ButtonStyle::Secondary);
        addButton(IDX_ALL_LEFT, SRect(478, 392, 44, 32), L"<<", ButtonStyle::Secondary);
        addButton(BTN_IDX_ADD, SRect(28, 500, 100, 36), L"新增索引", ButtonStyle::Primary);
        addButton(BTN_IDX_DEL, SRect(138, 500, 84, 36), L"删除", ButtonStyle::Secondary);
        addButton(CMD_DIALOG_CANCEL, SRect(528, 500, 100, 36), L"取消", ButtonStyle::Secondary);
        addButton(CMD_DIALOG_OK, SRect(640, 500, 100, 36), L"保存", ButtonStyle::Primary);
    }

    void onAfterBuild() override {
        listFont_ = CreateFontW(-controlFontPixelHeight(scale()), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                                uiFontFamilyName().c_str());
        DWORD style = WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | WS_TABSTOP | LBS_EXTENDEDSEL | LBS_NOINTEGRALHEIGHT;
        availList_ = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", style,
                                     S(280), S(212), S(190), S(272), hwnd(), (HMENU)(INT_PTR)830,
                                     GetModuleHandleW(nullptr), nullptr);
        selList_ = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", style,
                                   S(530), S(212), S(190), S(272), hwnd(), (HMENU)(INT_PTR)831,
                                   GetModuleHandleW(nullptr), nullptr);
        if (availList_) {
            SendMessageW(availList_, WM_SETFONT, (WPARAM)listFont_, TRUE);
            SendMessageW(availList_, LB_SETHORIZONTALEXTENT, S(520), 0);
        }
        if (selList_) {
            SendMessageW(selList_, WM_SETFONT, (WPARAM)listFont_, TRUE);
            SendMessageW(selList_, LB_SETHORIZONTALEXTENT, S(520), 0);
        }
        if (!indexes_.empty()) selectIndex(0);
        else syncForm();
    }

    void captureSelected() {
        if (selected_ < 0 || selected_ >= (int)indexes_.size()) return;
        auto& idx = indexes_[(size_t)selected_];
        idx.name = trim(getText(IDX_NAME));
        idx.unique = idx.primary ? true : getToggle(IDX_UNIQUE);
        idx.columns = selCodes_;
    }

    void onEditChanged(int id) override {
        if (id == IDX_NAME) {
            captureSelected();
            invalidate();
        }
    }

    void onToggleChanged(int id) override {
        if (selected_ < 0 || selected_ >= (int)indexes_.size()) return;
        if (indexes_[(size_t)selected_].primary) {
            selectIndex(selected_);
            return;
        }
        auto& idx = indexes_[(size_t)selected_];
        if (id == IDX_PK) {
            idx.primary = true;
            idx.unique = true;
        } else if (id == IDX_UNIQUE) {
            idx.primary = false;
            idx.unique = true;
        } else if (id == IDX_NORMAL) {
            idx.primary = false;
            idx.unique = false;
        }
        selectIndex(selected_);
        invalidate();
    }

    void onPaint(Gdiplus::Graphics& g, const RECT&) override {
        auto rw = [](const RECT& r) { return r.right - r.left; };
        auto rh = [](const RECT& r) { return r.bottom - r.top; };
        drawEyebrow(g, L"索引定义（主键索引由主键自动生成，一个数据实体只能有一个主键索引。其他索引可按需定义）", 28, 66, 720);
        drawLabel(g, L"索引名称", 280, 100);
        drawField(g, IDX_NAME, L"");
        drawToggle(g, IDX_PK);
        drawToggle(g, IDX_UNIQUE);
        drawToggle(g, IDX_NORMAL);

        RECT list = SRect(28, 100, 240, 384);
        fillRoundRect(g, Gdiplus::RectF((float)list.left, (float)list.top, (float)(list.right - list.left), (float)(list.bottom - list.top)),
                      6.0f * scale_, rgb(theme::SURFACE_ALT));
        strokeRoundRect(g, Gdiplus::RectF((float)list.left, (float)list.top, (float)(list.right - list.left), (float)(list.bottom - list.top)),
                        6.0f * scale_, rgb(theme::BORDER), 1.0f * scale_);
        if (indexes_.empty()) {
            drawText(g, L"暂无索引，点击“新增索引”", *fonts().sm,
                     Gdiplus::RectF((float)list.left, (float)list.top, (float)(list.right - list.left), (float)(list.bottom - list.top)),
                     rgb(theme::MUTED), Gdiplus::StringAlignmentCenter);
        }
        for (int i = 0; i < (int)indexes_.size() && i < 10; ++i) {
            RECT row = makeRect(list.left + S(6), list.top + S(6) + i * S(34), (list.right - list.left) - S(12), S(32));
            if (i == selected_) fillRoundRect(g, Gdiplus::RectF((float)row.left, (float)row.top, (float)rw(row), (float)rh(row)),
                                              4.0f * scale_, rgb(theme::ACCENT_SOFT));
            {
                RawTextScope rawIndex; // index name is model data
                drawText(g, indexes_[(size_t)i].name, *fonts().boldSm,
                         Gdiplus::RectF((float)row.left + S(8), (float)row.top, (float)rw(row) - S(100), (float)rh(row)),
                         rgb(theme::TEXT), Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter, false, true);
            }
            drawText(g, indexes_[(size_t)i].primary ? L"PRIMARY" :
                     (indexes_[(size_t)i].unique ? L"UNIQUE" : L"INDEX"),
                     *fonts().xs,
                     Gdiplus::RectF((float)row.right - S(92), (float)row.top, (float)S(84), (float)rh(row)),
                     indexes_[(size_t)i].primary ? rgb(theme::ACCENT) :
                     (indexes_[(size_t)i].unique ? rgb(theme::WARNING) : rgb(theme::MUTED)),
                     Gdiplus::StringAlignmentFar);
        }

        drawText(g, L"可选字段", *fonts().boldSm, SRectF(280, 196, 190, 16), rgb(theme::TEXT2));
        drawText(g, L"已选字段", *fonts().boldSm, SRectF(530, 196, 190, 16), rgb(theme::TEXT2));
    }

    void onContentClick(POINT pt) override {
        RECT list = SRect(28, 100, 240, 384);
        for (int i = 0; i < (int)indexes_.size() && i < 10; ++i) {
            RECT row = makeRect(list.left + S(6), list.top + S(6) + i * S(34), (list.right - list.left) - S(12), S(32));
            if (pointInRect(row, pt)) { selectIndex(i); return; }
        }
    }

    void onButton(int cmd) override {
        if (cmd == IDX_TO_RIGHT) moveField(true, false);
        else if (cmd == IDX_TO_LEFT) moveField(false, false);
        else if (cmd == IDX_ALL_RIGHT) moveField(true, true);
        else if (cmd == IDX_ALL_LEFT) moveField(false, true);
        else if (cmd == BTN_IDX_ADD) {
            captureSelected();
            IndexDef idx;
            idx.id = newId(L"idx");
            idx.name = L"idx_" + lower(table_) + L"_" + formatInt((long long)indexes_.size() + 1);
            indexes_.push_back(idx);
            selectIndex((int)indexes_.size() - 1);
        } else if (cmd == BTN_IDX_DEL) {
            if (selected_ < 0 || selected_ >= (int)indexes_.size()) return;
            if (indexes_[(size_t)selected_].primary) {
                setError(L"主键索引由主键自动生成，不能删除。");
                return;
            }
            indexes_.erase(indexes_.begin() + selected_);
            if (selected_ >= (int)indexes_.size()) selected_ = (int)indexes_.size() - 1;
            selectIndex(selected_);
        }
    }

    void submit() override {
        captureSelected();
        std::set<std::wstring> names;
        for (auto& idx : indexes_) {
            idx.name = trim(idx.name);
            if (idx.name.empty() || idx.columns.empty()) {
                setError(L"每个索引都需要名称和至少一个字段。");
                return;
            }
            if (!names.insert(lower(idx.name)).second) {
                setError(L"索引名称重复：" + idx.name);
                return;
            }
        }
        DialogBase::submit();
    }

private:
    std::wstring fieldLabel(const std::wstring& code) const {
        for (const auto& c : columns_) if (c.code == code) return c.name + L" (" + c.code + L")";
        return code;
    }

    void rebuildFieldLists() {
        if (availList_) SendMessageW(availList_, WM_SETREDRAW, FALSE, 0);
        if (selList_) SendMessageW(selList_, WM_SETREDRAW, FALSE, 0);
        if (availList_) {
            SendMessageW(availList_, LB_RESETCONTENT, 0, 0);
            for (const auto& code : availCodes_) SendMessageW(availList_, LB_ADDSTRING, 0, (LPARAM)fieldLabel(code).c_str());
        }
        if (selList_) {
            SendMessageW(selList_, LB_RESETCONTENT, 0, 0);
            for (const auto& code : selCodes_) SendMessageW(selList_, LB_ADDSTRING, 0, (LPARAM)fieldLabel(code).c_str());
        }
        if (availList_) { SendMessageW(availList_, WM_SETREDRAW, TRUE, 0); InvalidateRect(availList_, nullptr, TRUE); }
        if (selList_) { SendMessageW(selList_, WM_SETREDRAW, TRUE, 0); InvalidateRect(selList_, nullptr, TRUE); }
    }

    void moveField(bool toRight, bool all) {
        if (selected_ < 0 || selected_ >= (int)indexes_.size()) return;
        if (indexes_[(size_t)selected_].primary) return;
        HWND from = toRight ? availList_ : selList_;
        if (!from) return;
        std::vector<std::wstring>& fromCodes = toRight ? availCodes_ : selCodes_;
        std::vector<std::wstring>& toCodes = toRight ? selCodes_ : availCodes_;
        std::vector<int> pickedPos;
        if (all) {
            pickedPos.resize(fromCodes.size());
            for (size_t i = 0; i < fromCodes.size(); ++i) pickedPos[i] = (int)i;
        } else {
            int count = (int)SendMessageW(from, LB_GETSELCOUNT, 0, 0);
            if (count <= 0) return;
            std::vector<int> pos((size_t)count);
            SendMessageW(from, LB_GETSELITEMS, (WPARAM)count, (LPARAM)pos.data());
            pickedPos.assign(pos.begin(), pos.end());
            std::sort(pickedPos.begin(), pickedPos.end());
        }
        std::vector<std::wstring> moving;
        for (int p : pickedPos) if (p >= 0 && p < (int)fromCodes.size()) moving.push_back(fromCodes[(size_t)p]);
        for (int i = (int)pickedPos.size() - 1; i >= 0; --i) {
            int p = pickedPos[(size_t)i];
            if (p >= 0 && p < (int)fromCodes.size()) fromCodes.erase(fromCodes.begin() + p);
        }
        toCodes.insert(toCodes.end(), moving.begin(), moving.end());
        captureSelected();
        rebuildFieldLists();
        invalidate();
    }

    void selectIndex(int index) {
        if (index < 0 || index >= (int)indexes_.size()) { selected_ = -1; syncForm(); return; }
        if (index != selected_) captureSelected();
        selected_ = index;
        const auto& idx = indexes_[(size_t)index];
        selCodes_ = idx.columns;
        availCodes_.clear();
        for (const auto& c : columns_) {
            if (std::find(selCodes_.begin(), selCodes_.end(), c.code) == selCodes_.end())
                availCodes_.push_back(c.code);
        }
        setToggle(IDX_PK, idx.primary);
        setToggle(IDX_UNIQUE, !idx.primary && idx.unique);
        setToggle(IDX_NORMAL, !idx.primary && !idx.unique);
        setText(IDX_NAME, idx.name);
        HWND nameEdit = getEdit(IDX_NAME);
        if (nameEdit) SendMessageW(nameEdit, EM_SETREADONLY, idx.primary ? TRUE : FALSE, 0);
        if (availList_) EnableWindow(availList_, idx.primary ? FALSE : TRUE);
        if (selList_) EnableWindow(selList_, idx.primary ? FALSE : TRUE);
        rebuildFieldLists();
        invalidate();
    }

    void syncForm() {
        selected_ = -1;
        setText(IDX_NAME, L"");
        setToggle(IDX_PK, false);
        setToggle(IDX_UNIQUE, false);
        setToggle(IDX_NORMAL, true);
        selCodes_.clear();
        availCodes_.clear();
        rebuildFieldLists();
    }

    std::wstring table_;
    std::vector<Column> columns_;
    std::vector<IndexDef> indexes_;
    int selected_ = -1;
    std::vector<std::wstring> availCodes_;
    std::vector<std::wstring> selCodes_;
    HWND availList_ = nullptr;
    HWND selList_ = nullptr;
    HFONT listFont_ = nullptr;

public:
    ~EntityIndexDialog() override { if (listFont_) DeleteObject(listFont_); }

protected:
};

class FieldQuickDialog : public DialogBase {
public:
    FieldQuickDialog(App* app, const Column& column, const std::wstring& database,
                     const std::wstring& inheritedColor = L"")
        : DialogBase(app, L"快速编辑字段", 460, 560), column_(column), database_(database),
          inheritedColor_(inheritedColor) {
        int u = 0;
        std::wstring generated = generateCode(column_.name, app_->project().roots, &u);
        autoCode_ = column_.code.empty() || (!generated.empty() && lower(column_.code) == lower(generated));
        types_ = filterTypesForDatabase(database_);
    }

    const Column& result() const { return column_; }

protected:
    static constexpr int Q_NAME = 901;
    static constexpr int Q_CODE = 902;
    static constexpr int Q_TYPE = 903;
    static constexpr int Q_PK = 904;
    static constexpr int Q_LENGTH = 905;
    static constexpr int Q_PREC = 906;
    static constexpr int Q_SCALE = 907;
    static constexpr int Q_DEFAULT = 910;
    static constexpr int Q_COMMENT = 911;
    static constexpr int Q_NOTNULL = 912;
    static constexpr int Q_AUTO = 913;

    std::wstring database_;
    std::vector<TypeOption> types_;

    int typeIndexOf(const std::wstring& logicalType) const {
        for (size_t i = 0; i < types_.size(); ++i) if (types_[i].id == logicalType) return (int)i;
        return -1;
    }

    std::vector<std::wstring> typeComboItems() const {
        std::vector<std::wstring> items;
        for (const auto& t : types_) items.push_back(typeKeyFor(database_, t));
        return items;
    }

    void onBuild() override {
        addEdit(Q_NAME, SRect(20, 96, 420, 30), column_.name, L"中文名称");
        addEdit(Q_CODE, SRect(20, 150, 420, 30), column_.code, L"英文名称");
        int idx = typeIndexOf(column_.logicalType);
        if (idx < 0) idx = typeIndexOf(L"varchar");
        if (idx < 0) idx = types_.empty() ? -1 : 0;
        addCombo(Q_TYPE, SRect(20, 206, 180, 30), typeComboItems(), idx);
        addEdit(Q_LENGTH, SRect(208, 206, 68, 30), formatInt(column_.length), L"长度");
        addEdit(Q_PREC, SRect(284, 206, 54, 30), formatInt(column_.precision), L"精度");
        addEdit(Q_SCALE, SRect(346, 206, 74, 30), formatInt(column_.scale), L"小数位");
        // Checkbox row sized from the localized captions (Primary Key /
        // NOT NULL / Auto Increment) so nothing is clipped or overlapped.
        int qpkX = 20;
        int qnnX = qpkX + toggleAdvance(L"主键", 16);
        int qauX = qnnX + toggleAdvance(L"非空", 16);
        addToggle(Q_PK, SRect(qpkX, 252, 18, 18), L"主键", column_.pk);
        addToggle(Q_NOTNULL, SRect(qnnX, 252, 18, 18), L"非空", column_.notNull);
        addToggle(Q_AUTO, SRect(qauX, 252, 18, 18), L"自增", column_.autoInc);
        addEdit(Q_DEFAULT, SRect(20, 340, 420, 34), column_.defaultValue, L"默认值");
        addEdit(Q_COMMENT, SRect(20, 394, 420, 86), column_.comment, L"字段备注", true, false, false, true);
        addButton(CMD_DIALOG_CANCEL, SRect(268, 500, 80, 30), L"取消", ButtonStyle::Secondary);
        addButton(CMD_DIALOG_OK, SRect(356, 500, 84, 30), L"保存", ButtonStyle::Primary);
    }

    void onAfterBuild() override {
        updateTypeControls();
    }

    void onComboChanged(int id) override {
        if (id == Q_TYPE) {
            updateTypeControls();
            invalidate();
        }
    }

    void onEditChanged(int id) override {
        if (updating_) return;
        if (id == Q_CODE) {
            autoCode_ = false;
            return;
        }
        if (id == Q_NAME && autoCode_) {
            int u = 0;
            std::wstring raw = generateCode(trim(getText(Q_NAME)), app_->project().roots, &u);
            if (u == 0 && !raw.empty()) {
                updating_ = true;
                setText(Q_CODE, raw);
                updating_ = false;
            }
        }
    }

    void onButton(int cmd) override {
        (void)cmd;
    }

    void onContentClick(POINT pt) override {
        RECT colorBox = SRect(20, 292, 24, 24);
        if (pointInRect(colorBox, pt)) {
            std::wstring chosen;
            if (chooseColorPalette(app_, currentColor(), true, chosen, hwnd())) {
                column_.color = chosen;
                invalidate();
            }
            return;
        }
        RECT defaultBox = SRect(48, 292, 44, 24);
        if (pointInRect(defaultBox, pt)) {
            column_.color.clear();
            invalidate();
            return;
        }
    }

    void onPaint(Gdiplus::Graphics& g, const RECT&) override {
        drawLabel(g, L"字段中文名称", 20, 76);
        drawField(g, Q_NAME, L"");
        drawLabel(g, L"字段英文名称 / 物理字段", 20, 130);
        drawField(g, Q_CODE, L"");
        drawLabel(g, L"数据类型", 20, 190);
        drawCombo(g, Q_TYPE, L"");
        if (textType()) {
            drawLabel(g, L"长度", 208, 190);
            drawField(g, Q_LENGTH, L"");
        } else if (decimalType()) {
            drawLabel(g, L"精度", 284, 190);
            drawLabel(g, L"小数位", 346, 190);
            drawField(g, Q_PREC, L"");
            drawField(g, Q_SCALE, L"");
        }
        drawToggle(g, Q_PK);
        drawToggle(g, Q_NOTNULL);
        drawToggle(g, Q_AUTO);
        drawText(g, L"字段颜色", *fonts().xs, SRectF(20, 276, 120, 16), rgb(theme::TEXT));
        Gdiplus::RectF box = SRectF(20, 292, 24, 24);
        fillRoundRect(g, box, 4.0f * scale(), column_.color.empty() && inheritedColor_.empty() ? rgb(theme::SURFACE_ALT) : colorFromHex(currentColor(), rgb(theme::SURFACE)));
        strokeRoundRect(g, box, 4.0f * scale(), rgb(theme::BORDER_STRONG), 1.0f * scale());
        RECT defaultBox = SRect(48, 292, 44, 24);
        fillRoundRect(g, Gdiplus::RectF((float)defaultBox.left, (float)defaultBox.top, (float)(defaultBox.right - defaultBox.left), (float)(defaultBox.bottom - defaultBox.top)),
                      4.0f * scale(), rgb(theme::SURFACE_ALT));
        strokeRoundRect(g, Gdiplus::RectF((float)defaultBox.left, (float)defaultBox.top, (float)(defaultBox.right - defaultBox.left), (float)(defaultBox.bottom - defaultBox.top)),
                        4.0f * scale(), rgb(theme::BORDER), 1.0f * scale());
        drawText(g, L"默认", *fonts().xs, Gdiplus::RectF((float)defaultBox.left, (float)defaultBox.top, (float)(defaultBox.right - defaultBox.left), (float)(defaultBox.bottom - defaultBox.top)),
                 rgb(theme::TEXT2), Gdiplus::StringAlignmentCenter);
        drawLabel(g, L"默认值", 20, 322);
        drawField(g, Q_DEFAULT, L"");
        drawLabel(g, L"备注", 20, 380);
        drawField(g, Q_COMMENT, L"");
    }

    void submit() override {
        std::wstring name = trim(getText(Q_NAME));
        std::wstring code = trim(getText(Q_CODE));
        if (name.empty()) { setError(L"请输入字段中文名称。"); return; }
        if (code.empty()) { setError(L"请输入字段英文名称。"); return; }
        column_.name = name;
        column_.code = code;
        auto* c = findCombo(Q_TYPE);
        if (c && c->index >= 0 && c->index < (int)types_.size()) {
            std::wstring newType = types_[(size_t)c->index].id;
            if (newType != column_.logicalType) column_.nativeType.clear();
            column_.logicalType = newType;
        }
        if (decimalType()) {
            column_.precision = toInt(getText(Q_PREC), column_.precision, 1, 38);
            column_.scale = toInt(getText(Q_SCALE), column_.scale, 0, column_.precision);
        } else if (textType()) {
            column_.length = toInt(getText(Q_LENGTH), column_.length, 1, 65535);
        }
        column_.pk = getToggle(Q_PK);
        column_.notNull = getToggle(Q_NOTNULL);
        column_.autoInc = getToggle(Q_AUTO);
        if (column_.pk) column_.notNull = true;
        column_.defaultValue = getText(Q_DEFAULT);
        column_.comment = getText(Q_COMMENT);
        DialogBase::submit();
    }

private:
    bool decimalType() const {
        auto* c = findCombo(Q_TYPE);
        return c && c->index >= 0 && c->index < (int)types_.size() &&
               types_[(size_t)c->index].id == L"decimal";
    }
    bool textType() const {
        auto* c = findCombo(Q_TYPE);
        if (!c || c->index < 0 || c->index >= (int)types_.size()) return false;
        const std::wstring& id = types_[(size_t)c->index].id;
        return id == L"varchar" || id == L"char" || id == L"text";
    }
    void updateTypeControls() {
        bool dec = decimalType();
        bool txt = textType();
        setEditVisible(Q_LENGTH, txt);
        setEditVisible(Q_PREC, dec);
        setEditVisible(Q_SCALE, dec);
        invalidate();
    }

    std::wstring currentColor() const {
        return column_.color.empty() ? inheritedColor_ : column_.color;
    }

    Column column_;
    std::wstring inheritedColor_;
    bool autoCode_ = true;
    bool updating_ = false;
};

class RelationEditorDialog : public DialogBase {
public:
    RelationEditorDialog(App* app, const Relation& initial)
        : DialogBase(app, initial.id.empty() ? L"建立实体关系" : L"编辑实体关系", 680, 560),
          relation_(initial) {}

    const Relation& result() const { return relation_; }

protected:
    void onBuild() override {
        addEdit(ID_REL_NAME, SRect(28, 104, 624, 40), relation_.name, L"例如：客户下单（可选）");
        entityIds_.clear();
        std::vector<std::wstring> names;
        int sourceIndex = 0, targetIndex = 0;
        std::wstring activeRegion = app_->activeRegionId();
        for (size_t i = 0; i < app_->project().entities.size(); ++i) {
            const auto& e = app_->project().entities[i];
            bool keep = activeRegion.empty() || e.regionId == activeRegion ||
                        e.id == relation_.sourceId || e.id == relation_.targetId;
            if (!keep) continue;
            entityIds_.push_back(e.id);
            names.push_back(e.name + L"  ·  " + e.table);
            if (e.id == relation_.sourceId) sourceIndex = (int)entityIds_.size() - 1;
            if (e.id == relation_.targetId) targetIndex = (int)entityIds_.size() - 1;
        }
        if (relation_.sourceId.empty() && !entityIds_.empty()) sourceIndex = 0;
        if (relation_.targetId.empty() && entityIds_.size() > 1) targetIndex = 1;
        addCombo(ID_REL_SOURCE, SRect(28, 180, 624, 40), names, sourceIndex);
        addCombo(ID_REL_TARGET, SRect(28, 256, 624, 40), names, targetIndex);
        cardinality_ = relation_.cardinality;
        addToggle(ID_REL_FK, SRect(28, 420, 18, 18), L"物理外键（实线，并写入 DDL）", relation_.generateFk);
        addButton(CMD_DIALOG_CANCEL, SRect(428, 508, 100, 38), L"取消", ButtonStyle::Secondary);
        addButton(CMD_DIALOG_OK, SRect(540, 508, 112, 38), L"保存关系", ButtonStyle::Primary);
    }

    void onPaint(Gdiplus::Graphics& g, const RECT&) override {
        drawEyebrow(g, L"关系定义", 28, 66, 300);
        drawLabel(g, L"关系名称", 28, 84);
        drawLabel(g, L"源实体（1 端）", 28, 160);
        drawLabel(g, L"目标实体（N 端 / 外键表）", 28, 236);
        drawField(g, ID_REL_NAME, L"");
        drawCombo(g, ID_REL_SOURCE, L"");
        drawCombo(g, ID_REL_TARGET, L"");
        drawText(g, L"关系基数", *fonts().boldMd, SRectF(28, 306, 200, 22), rgb(theme::TEXT));
        const wchar_t* titles[] = { L"一对一", L"一对多", L"多对多" };
        const wchar_t* codes[] = { L"1 : 1", L"1 : N", L"N : M" };
        const wchar_t* descs[] = { L"共享主键", L"目标表持有外键", L"生成关系中间表" };
        for (int i = 0; i < 3; ++i) {
            int x = 28 + i * 214;
            RECT r = SRect(x, 330, 196, 66);
            bool sel = (int)cardinality_ == i;
            fillRoundRect(g, Gdiplus::RectF((float)r.left, (float)r.top, (float)(r.right - r.left), (float)(r.bottom - r.top)),
                          9.0f * scale(), rgb(sel ? theme::ACCENT_SOFT : 0xFAFBFE));
            strokeRoundRect(g, Gdiplus::RectF((float)r.left, (float)r.top, (float)(r.right - r.left), (float)(r.bottom - r.top)),
                            9.0f * scale(), rgb(sel ? theme::ACCENT : theme::BORDER), (sel ? 1.6f : 1.0f) * scale());
            drawText(g, titles[i], *fonts().boldBase, SRectF(x + 14, 338, 120, 22), rgb(sel ? theme::ACCENT : theme::TEXT));
            drawText(g, codes[i], *fonts().boldSm, SRectF(x + 14, 360, 100, 20), rgb(theme::TEXT2));
            drawText(g, descs[i], *fonts().sm, SRectF(x + 66, 360, 118, 20), rgb(theme::MUTED));
            cardRects_[i] = r;
        }
        drawToggle(g, ID_REL_FK);
        drawHint(g, L"源实体为主表（1 端），目标实体为从表（N 端）；关闭外键后画布显示虚线，且不写 DDL 外键。", 28, 450, 624);
    }

    void onContentClick(POINT pt) override {
        for (int i = 0; i < 3; ++i) {
            if (pointInRect(cardRects_[i], pt)) {
                cardinality_ = (Cardinality)i;
                invalidate();
                return;
            }
        }
    }

    void submit() override {
        auto* sc = findCombo(ID_REL_SOURCE);
        auto* tc = findCombo(ID_REL_TARGET);
        if (!sc || !tc || sc->index < 0 || tc->index < 0 || sc->index >= (int)entityIds_.size() ||
            tc->index >= (int)entityIds_.size()) {
            setError(L"请选择源实体和目标实体。");
            return;
        }
        std::wstring source = entityIds_[sc->index];
        std::wstring target = entityIds_[tc->index];
        if (source == target) {
            setError(L"源实体和目标实体不能相同。");
            return;
        }
        relation_.name = trim(getText(ID_REL_NAME));
        relation_.sourceId = source;
        relation_.targetId = target;
        relation_.cardinality = cardinality_;
        relation_.generateFk = getToggle(ID_REL_FK);
        if (relation_.id.empty()) relation_.id = newId(L"rel");
        close(1);
    }

private:
    Relation relation_;
    std::vector<std::wstring> entityIds_;
    Cardinality cardinality_ = Cardinality::OneToMany;
    RECT cardRects_[3]{};
};

// ---------------------------------------------------------------------------
// Region editor
// ---------------------------------------------------------------------------

enum { ID_REGION_NAME = 401, ID_REGION_LAYER = 402 };

class RegionEditorDialog : public DialogBase {
public:
    RegionEditorDialog(App* app, const Region& initial, bool isNew)
        : DialogBase(app, isNew ? L"新建模型区域" : L"编辑模型区域", 560, 440), region_(initial), isNew_(isNew) {
        if (region_.color.empty()) region_.color = L"#3E63DD";
    }

    const Region& result() const { return region_; }

protected:
    void onBuild() override {
        addEdit(ID_REGION_NAME, SRect(28, 104, 504, 40), region_.name, L"例如：客户主题域 / 汇总层");
        addEdit(ID_REGION_LAYER, SRect(28, 180, 504, 40), region_.layer, L"例如：ODS、DWD、DWS 或自定义编码");
        swatches_ = { L"#64748B", L"#2563EB", L"#7C3AED", L"#0E9F6E", L"#D97706", L"#0891B2", L"#DB2777", L"#DC2626", L"#0EA5E9" };
        addButton(CMD_DIALOG_CANCEL, SRect(308, 388, 100, 38), L"取消", ButtonStyle::Secondary);
        addButton(CMD_DIALOG_OK, SRect(420, 388, 112, 38), isNew_ ? L"创建区域" : L"保存区域", ButtonStyle::Primary);
    }

    void onPaint(Gdiplus::Graphics& g, const RECT&) override {
        drawEyebrow(g, L"区域信息", 28, 66, 300);
        drawLabel(g, L"区域名称 *", 28, 84);
        drawLabel(g, L"分层编码 *", 28, 160);
        drawField(g, ID_REGION_NAME, L"");
        drawField(g, ID_REGION_LAYER, L"");
        drawLabel(g, L"识别色", 28, 244);
        for (size_t i = 0; i < swatches_.size(); ++i) {
            int x = 28 + (int)i * 52;
            RECT r = SRect(x, 268, 34, 34);
            Gdiplus::RectF rr((float)r.left, (float)r.top, 34.0f * scale(), 34.0f * scale());
            fillRoundRect(g, rr, 17.0f * scale(), rgb(0xFFFFFF));
            fillRoundRect(g, Gdiplus::RectF(rr.X + 4 * scale(), rr.Y + 4 * scale(), rr.Width - 8 * scale(), rr.Height - 8 * scale()),
                          13.0f * scale(), rgbFromHex(swatches_[i]));
            if (lower(swatches_[i]) == lower(region_.color))
                strokeRoundRect(g, Gdiplus::RectF(rr.X - 2 * scale(), rr.Y - 2 * scale(), rr.Width + 4 * scale(), rr.Height + 4 * scale()),
                                19.0f * scale(), rgb(theme::TEXT), 1.6f * scale());
            swatchRects_[i] = r;
        }
        drawHint(g, L"分层编码用于物理表名前缀与路径变量 ${layer}，例如 ODS、DWD、财务域。", 28, 320, 504);
    }

    void onContentClick(POINT pt) override {
        for (size_t i = 0; i < swatches_.size(); ++i) {
            if (pointInRect(swatchRects_[i], pt)) {
                region_.color = swatches_[i];
                invalidate();
                return;
            }
        }
    }

    void submit() override {
        std::wstring name = trim(getText(ID_REGION_NAME));
        if (name.empty()) {
            setError(L"区域名称不能为空。");
            SetFocus(getEdit(ID_REGION_NAME));
            return;
        }
        for (const auto& r : app_->project().regions) {
            if (r.id != region_.id && lower(r.name) == lower(name)) {
                setError(L"区域名称已存在。");
                return;
            }
        }
        std::wstring layer = upper(trim(getText(ID_REGION_LAYER)));
        if (layer.empty()) {
            setError(L"请填写分层编码，例如 ODS、DWD 或自定义编码。");
            SetFocus(getEdit(ID_REGION_LAYER));
            return;
        }
        region_.name = name;
        region_.layer = layer;
        if (region_.id.empty()) region_.id = newId(L"r");
        close(1);
    }

private:
    static Gdiplus::Color rgbFromHex(const std::wstring& hex) {
        std::wstring h = hex;
        if (!h.empty() && h[0] == L'#') h = h.substr(1);
        uint32_t v = h.size() == 6 ? (uint32_t)wcstoul(h.c_str(), nullptr, 16) : 0x3E63DD;
        return rgb(v);
    }
    Region region_;
    bool isNew_ = false;
    std::vector<std::wstring> swatches_;
    RECT swatchRects_[9]{};
};

// ---------------------------------------------------------------------------
// Word root editor and list
// ---------------------------------------------------------------------------

enum {
    ID_ROOTS_SEARCH = 505,
};

class WordRootsDialog : public DialogBase {
public:
    WordRootsDialog(App* app, const std::vector<WordRoot>& initial)
        : DialogBase(app, L"词根库", 900, 700), roots_(initial) {
        rebuildFilter();
    }

    const std::vector<WordRoot>& result() const { return roots_; }

protected:
    void onBuild() override {
        addEdit(ID_ROOTS_SEARCH, SRect(590, 92, 282, 38), L"", L"搜索逻辑名称 / 物理名称 / 说明");
        addButton(700, SRect(28, 526, 100, 36), L"新增词根", ButtonStyle::Primary);
        addButton(701, SRect(138, 526, 84, 36), L"编辑", ButtonStyle::Secondary);
        addButton(702, SRect(232, 526, 84, 36), L"删除", ButtonStyle::Secondary);
        addButton(704, SRect(330, 526, 100, 36), L"导入词根", ButtonStyle::Secondary);
        addButton(705, SRect(440, 526, 100, 36), L"导出词根", ButtonStyle::Secondary);
        addButton(703, SRect(732, 526, 150, 36), L"补充默认词根", ButtonStyle::Secondary);
        addButton(CMD_DIALOG_CANCEL, SRect(648, 648, 100, 38), L"取消", ButtonStyle::Secondary);
        addButton(CMD_DIALOG_OK, SRect(760, 648, 112, 38), L"保存词根库", ButtonStyle::Primary);
    }

    void onPaint(Gdiplus::Graphics& g, const RECT&) override {
        drawSectionTitle(g, L"逻辑名称与物理名称", 28, 70, 360);
        drawText(g, formatInt((long long)roots_.size()) + L" 个词根", *fonts().sm, SRectF(200, 74, 120, 20), rgb(theme::MUTED));
        drawLabel(g, L"搜索", 590, 72);
        drawField(g, ID_ROOTS_SEARCH, L"");
        drawHint(g, L"逻辑名称决定物理命名，例如 客户编号 → CUST_ID、销售金额 → SALE_AMT。", 28, 578, 844);
        if (!status_.empty()) {
            drawText(g, status_, *fonts().sm, SRectF(28, 602, 844, 18), rgb(theme::SUCCESS));
        }
        RECT header = SRect(28, 144, 844, 32);
        fillRoundRect(g, Gdiplus::RectF((float)header.left, (float)header.top, (float)(header.right - header.left), (float)(header.bottom - header.top)),
                      6.0f * scale(), rgb(0xF1F4F9));
        drawText(g, L"逻辑名称", *fonts().boldSm, SRectF(40, 144, 150, 32), rgb(theme::TEXT2));
        drawText(g, L"物理名称", *fonts().boldSm, SRectF(200, 144, 130, 32), rgb(theme::TEXT2));
        drawText(g, L"说明", *fonts().boldSm, SRectF(340, 144, 520, 32), rgb(theme::TEXT2));
        int visible = 10;
        int end = std::min((int)filtered_.size(), scroll_ + visible);
        for (int i = scroll_; i < end; ++i) {
            int idx = filtered_[i];
            const auto& r = roots_[idx];
            int row = i - scroll_;
            RECT rr = SRect(28, 176 + row * 34, 844, 34);
            if (idx == selected_) fillRect(g, Gdiplus::RectF((float)rr.left, (float)rr.top, (float)(rr.right - rr.left), (float)(rr.bottom - rr.top)), rgb(theme::ACCENT_SOFT));
            else if (i % 2 == 1) fillRect(g, Gdiplus::RectF((float)rr.left, (float)rr.top, (float)(rr.right - rr.left), (float)(rr.bottom - rr.top)), rgb(0xFBFCFE));
            Gdiplus::Pen line(rgb(theme::BORDER), 1.0f * scale());
            g.DrawLine(&line, (float)rr.left + 8 * scale(), (float)rr.bottom - 1, (float)rr.right - 8 * scale(), (float)rr.bottom - 1);
            {
                RawTextScope rawRoot; // root term / abbreviation / description are data
                drawText(g, r.term, *fonts().base, SRectF(40, 176 + row * 34, 150, 34), rgb(theme::TEXT));
                drawPill(g, SRectF(200, 183 + row * 34, 90, 20), r.abbr, *fonts().monoSm, rgb(0xEDF1FF), rgb(theme::ACCENT), 4.0f * scale());
                drawText(g, r.description, *fonts().sm, SRectF(340, 176 + row * 34, 520, 34), rgb(theme::MUTED),
                         Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter, false, true);
            }
        }
        if (filtered_.empty()) {
            drawText(g, L"没有匹配的词根", *fonts().base, SRectF(28, 176, 844, 120), rgb(theme::MUTED), Gdiplus::StringAlignmentCenter);
        }
        if ((int)filtered_.size() > visible) {
            int total = (int)filtered_.size();
            fillRoundRect(g, SRectF(864, 176, 4, 340), 2.0f * scale(), rgb(0xE8EDF5));
            int th = std::max(28, 340 * visible / total);
            int ty = 176 + (340 - th) * scroll_ / std::max(1, total - visible);
            fillRoundRect(g, SRectF(864, ty, 4, th), 2.0f * scale(), rgb(0xB7C3D6));
        }
    }

    void onContentClick(POINT pt) override {
        if (pt.y >= S(176) && pt.y < S(516)) {
            int row = (pt.y - S(176)) / S(34);
            int idx = scroll_ + row;
            if (idx >= 0 && idx < (int)filtered_.size()) {
                DWORD now = GetTickCount();
                bool dbl = (now - lastClick_ < 420 && roots_[filtered_[idx]].id == lastSelectedId_);
                selected_ = filtered_[idx];
                lastClick_ = now;
                lastSelectedId_ = roots_[selected_].id;
                invalidate();
                if (dbl) editSelected();
            }
        }
    }

    void onEditChanged(int id) override {
        if (id == ID_ROOTS_SEARCH) {
            query_ = getText(ID_ROOTS_SEARCH);
            scroll_ = 0;
            rebuildFilter();
            invalidate();
        }
    }

    void onMouseWheel(int delta) override {
        if ((int)filtered_.size() <= 10) return;
        int old = scroll_;
        scroll_ -= delta / WHEEL_DELTA;
        scroll_ = std::max(0, std::min(scroll_, (int)filtered_.size() - 10));
        if (old != scroll_) invalidate();
    }

    void onButton(int cmd) override {
        if (cmd == 700) addRoot();
        else if (cmd == 701) editSelected();
        else if (cmd == 702) deleteSelected();
        else if (cmd == 703) restoreDefaults();
        else if (cmd == 704) importRoots();
        else if (cmd == 705) exportRoots();
    }

    void submit() override {
        if (GetFocus() == getEdit(ID_ROOTS_SEARCH)) {
            SetFocus(hwnd());
            return;
        }
        for (size_t i = 0; i < roots_.size(); ++i) {
            for (size_t j = i + 1; j < roots_.size(); ++j) {
                if (lower(roots_[i].term) == lower(roots_[j].term)) {
                    setError(L"词根“" + roots_[i].term + L"”重复，请先合并。");
                    return;
                }
            }
        }
        close(1);
    }

    const std::vector<WordRoot>& roots() const { return roots_; }

private:
    void rebuildFilter() {        filtered_.clear();
        std::wstring q = lower(trim(query_));
        for (size_t i = 0; i < roots_.size(); ++i) {
            const auto& r = roots_[i];
            if (q.empty() || lower(r.term).find(q) != std::wstring::npos ||
                lower(r.abbr).find(q) != std::wstring::npos || lower(r.description).find(q) != std::wstring::npos) {
                filtered_.push_back((int)i);
            }
        }
        if (selected_ < 0 || selected_ >= (int)roots_.size()) selected_ = filtered_.empty() ? -1 : filtered_.front();
    }
    void addRoot();
    static std::vector<std::wstring> parseCsvLine(const std::wstring& line) {
        std::vector<std::wstring> out;
        std::wstring cur;
        bool quoted = false;
        for (size_t i = 0; i < line.size(); ++i) {
            wchar_t c = line[i];
            if (c == L'"') {
                if (quoted && i + 1 < line.size() && line[i + 1] == L'"') {
                    cur.push_back(L'"');
                    ++i;
                } else {
                    quoted = !quoted;
                }
            } else if (c == L',' && !quoted) {
                out.push_back(cur);
                cur.clear();
            } else {
                cur.push_back(c);
            }
        }
        out.push_back(cur);
        return out;
    }
    static std::wstring csvEscape(const std::wstring& value) {
        if (value.find_first_of(L",\"\r\n") == std::wstring::npos) return value;
        std::wstring out = L"\"";
        for (wchar_t c : value) {
            if (c == L'"') out += L"\"\"";
            else out.push_back(c);
        }
        out += L"\"";
        return out;
    }
    void importRoots() {
        std::wstring path = getOpenFileName(hwnd(),
            L"CSV 词根文件 (*.csv)\0*.csv\0所有文件 (*.*)\0*.*\0\0", L"导入词根库");
        if (path.empty()) return;
        std::string bytes;
        std::wstring err;
        if (!readFileBytes(path, bytes, &err)) {
            setError(L"读取词根文件失败：" + err);
            return;
        }
        if (bytes.size() >= 3 && (unsigned char)bytes[0] == 0xEF &&
            (unsigned char)bytes[1] == 0xBB && (unsigned char)bytes[2] == 0xBF)
            bytes.erase(0, 3);
        std::wstring text = utf8ToWide(bytes);
        size_t pos = 0;
        int lineNo = 0, added = 0, updated = 0;
        while (pos <= text.size()) {
            size_t end = text.find(L'\n', pos);
            std::wstring line = text.substr(pos, end == std::wstring::npos ? std::wstring::npos : end - pos);
            if (!line.empty() && line.back() == L'\r') line.pop_back();
            pos = (end == std::wstring::npos) ? text.size() + 1 : end + 1;
            ++lineNo;
            if (trim(line).empty()) continue;
            std::vector<std::wstring> cells = parseCsvLine(line);
            if (cells.empty()) continue;
            std::wstring term = trim(cells[0]);
            if (lineNo == 1 && (lower(term) == L"词根" || lower(term) == L"逻辑名称" || lower(term) == L"term")) continue;
            if (term.empty()) continue;
            std::wstring abbr = cells.size() > 1 ? upper(trim(cells[1])) : L"";
            std::wstring normalized;
            for (wchar_t c : abbr) {
                if ((c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_') normalized.push_back(c);
            }
            if (normalized.empty()) {
                bool ascii = true;
                for (wchar_t c : term) if (c > 127) { ascii = false; break; }
                if (ascii) normalized = upper(term);
            }
            if (normalized.empty()) continue;
            // New format: 逻辑名称,物理名称,说明. Legacy 4-column files keep the
            // category cell in column 3.
            std::wstring category = L"自定义";
            std::wstring desc;
            if (cells.size() >= 4) {
                category = trim(cells[2]);
                if (category.empty()) category = L"自定义";
                desc = trim(cells[3]);
            } else if (cells.size() == 3) {
                desc = trim(cells[2]);
            }
            int found = -1;
            for (size_t i = 0; i < roots_.size(); ++i) {
                if (lower(roots_[i].term) == lower(term)) { found = (int)i; break; }
            }
            if (found >= 0) {
                roots_[(size_t)found].abbr = normalized;
                roots_[(size_t)found].category = category;
                roots_[(size_t)found].description = desc;
                ++updated;
            } else {
                WordRoot r;
                r.id = newId(L"root");
                r.term = term;
                r.abbr = normalized;
                r.category = category;
                r.description = desc;
                roots_.push_back(r);
                ++added;
            }
        }
        rebuildFilter();
        status_ = L"已导入 " + formatInt(added) + L" 个，更新 " + formatInt(updated) + L" 个词根";
        clearError();
        invalidate();
    }
    void exportRoots() {
        std::wstring path = getSaveFileName(hwnd(),
            L"CSV 词根文件 (*.csv)\0*.csv\0所有文件 (*.*)\0*.*\0\0", L"导出词根库", L"csv", L"词根库.csv");
        if (path.empty()) return;
        std::wstring text = L"逻辑名称,物理名称,说明\r\n";
        for (const auto& r : roots_) {
            text += csvEscape(r.term) + L"," + csvEscape(r.abbr) + L"," +
                    csvEscape(r.description) + L"\r\n";
        }
        std::string bytes = "\xEF\xBB\xBF" + wideToUtf8(text);
        std::wstring err;
        if (!writeFileBytesAtomic(path, bytes, &err)) {
            setError(L"写入词根文件失败：" + err);
            return;
        }
        status_ = L"词根库已导出：" + fileName(path);
        clearError();
        invalidate();
    }
    void editSelected() {
        if (selected_ < 0 || selected_ >= (int)roots_.size()) return;
        WordRoot updated;
        if (!editWordRootSingle(app_, roots_[selected_], updated)) return;
        for (size_t i = 0; i < roots_.size(); ++i) {
            if ((int)i != selected_ && lower(roots_[i].term) == lower(updated.term)) {
                setError(L"词根“" + updated.term + L"”已存在。");
                return;
            }
        }
        roots_[selected_] = updated;
        clearError();
        rebuildFilter();
        invalidate();
    }
    bool editWordRootSingle(App* app, const WordRoot& initial, WordRoot& out);
    void deleteSelected() {
        if (selected_ < 0 || selected_ >= (int)roots_.size()) return;
        roots_.erase(roots_.begin() + selected_);
        if (selected_ >= (int)roots_.size()) selected_ = (int)roots_.size() - 1;
        clearError();
        rebuildFilter();
        invalidate();
    }
    void restoreDefaults() {
        int added = 0;
        std::set<std::wstring> existing;
        for (const auto& r : roots_) existing.insert(lower(r.term));
        for (const auto& r : defaultWordRoots()) {
            if (existing.insert(lower(r.term)).second) {
                roots_.push_back(r);
                ++added;
            }
        }
        rebuildFilter();
        invalidate();
        if (added == 0) setError(L"默认词根已全部存在。");
        else {
            clearError();
            status_ = L"已补充 " + formatInt(added) + L" 个默认词根。";
        }
    }

    std::vector<WordRoot> roots_;
    std::vector<int> filtered_;
    int selected_ = -1;
    int scroll_ = 0;
    std::wstring query_;
    std::wstring status_;
    DWORD lastClick_ = 0;
    std::wstring lastSelectedId_;
};

// Free helper defined after both classes to create the nested editor.
bool editWordRootSingleDialog(App* app, HWND owner, const WordRoot& initial, WordRoot& out) {
    class RootDialog : public DialogBase {
    public:
        RootDialog(App* app, const WordRoot& r) : DialogBase(app, r.id.empty() ? L"新增词根" : L"编辑词根", 620, 500), root_(r) {}
        const WordRoot& result() const { return root_; }
    protected:
        void onBuild() override {
            addEdit(1, SRect(28, 104, 564, 40), root_.term, L"例如：客户");
            addEdit(2, SRect(28, 180, 564, 40), root_.abbr, L"例如：CUST");
            addEdit(4, SRect(28, 256, 564, 40), root_.description, L"可选");
            addButton(CMD_DIALOG_CANCEL, SRect(368, 448, 100, 38), L"取消", ButtonStyle::Secondary);
            addButton(CMD_DIALOG_OK, SRect(480, 448, 112, 38), L"保存词根", ButtonStyle::Primary);
        }
        void onPaint(Gdiplus::Graphics& g, const RECT&) override {
            drawEyebrow(g, L"词根定义", 28, 66, 300);
            drawLabel(g, L"逻辑名称 *", 28, 84);
            drawLabel(g, L"物理名称 *", 28, 160);
            drawLabel(g, L"语义说明", 28, 236);
            drawField(g, 1, L"");
            drawField(g, 2, L"");
            drawField(g, 4, L"");
            drawHint(g, L"示例：客户编号 → CUST_ID，销售金额 → SALE_AMT。", 28, 332, 564);
        }
        void submit() override {
            std::wstring term = trim(getText(1));
            std::wstring abbr = trim(getText(2));
            if (term.empty()) { setError(L"中文词根不能为空。"); return; }
            if (abbr.empty()) {
                bool ascii = true;
                for (wchar_t c : term) if (c > 127) ascii = false;
                if (!ascii) { setError(L"请填写英文缩写。"); return; }
                abbr = upper(term);
            }
            std::wstring normalized;
            for (wchar_t c : upper(abbr)) if ((c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_') normalized.push_back(c);
            if (normalized.empty()) { setError(L"英文缩写不合法。"); return; }
            root_.term = term;
            root_.abbr = normalized;
            if (root_.category.empty()) root_.category = L"自定义";
            root_.description = trim(getText(4));
            if (root_.id.empty()) root_.id = newId(L"root");
            close(1);
        }
    private:
        WordRoot root_;
    };
    RootDialog dlg(app, initial);
    if (dlg.exec(owner) != 1) return false;
    out = dlg.result();
    return true;
}

bool WordRootsDialog::editWordRootSingle(App* app, const WordRoot& initial, WordRoot& out) {
    return editWordRootSingleDialog(app, hwnd(), initial, out);
}

void WordRootsDialog::addRoot() {
    WordRoot r;
    r.category = L"属性";
    WordRoot out;
    if (!editWordRootSingleDialog(app_, hwnd(), r, out)) return;
    for (const auto& x : roots_) {
        if (lower(x.term) == lower(out.term)) {
            setError(L"词根“" + out.term + L"”已存在。");
            return;
        }
    }
    roots_.push_back(out);
    selected_ = (int)roots_.size() - 1;
    clearError();
    rebuildFilter();
    invalidate();
}

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------

enum {
    ID_SET_NAME = 601,
    ID_SET_DB = 602,
    ID_SET_SCHEMA = 603,
    ID_SET_AUTHOR = 604,
    ID_SET_ROOTPATH = 605,
    ID_SET_DESC = 606,
};

class SettingsDialog : public DialogBase {
public:
    SettingsDialog(App* app, const Project& initial)
        : DialogBase(app, L"模型设置", 820, 720), project_(initial) {}

    const Project& result() const { return project_; }

protected:
    static constexpr int DB_BASE = 610;

    void onBuild() override {
        // A fresh model carries the untitled default; show it localized so the
        // initial text in the name box follows the UI language.
        std::wstring nameText = project_.name;
        if (nameText.empty() || nameText == L"未命名模型" || nameText == tr(L"未命名模型"))
            nameText = tr(L"未命名模型");
        addEdit(ID_SET_NAME, SRect(28, 104, 764, 40), nameText, L"模型名称");
        addEdit(ID_SET_DESC, SRect(28, 182, 764, 76), project_.description, L"模型说明（可选）", true, false, false, true);
        dbIds_.clear();
        for (size_t i = 0; i < dbProfiles().size(); ++i) dbIds_.push_back(dbProfiles()[i].id);
        for (size_t i = 0; i < dbIds_.size(); ++i) {
            int col = (int)(i % 3), row = (int)(i / 3);
            bool selected = false;
            for (const auto& d : project_.databases) if (lower(d) == lower(dbIds_[i])) selected = true;
            addToggle(DB_BASE + (int)i, SRect(28 + col * 258, 312 + row * 30, 16, 16), dbIds_[i], selected);
        }
        addEdit(ID_SET_SCHEMA, SRect(28, 518, 360, 40), project_.schema, L"public / dw");
        addEdit(ID_SET_AUTHOR, SRect(412, 518, 380, 40), project_.author, L"可选");
        addEdit(ID_SET_ROOTPATH, SRect(28, 594, 764, 40), project_.rootPath, L"/data/warehouse");
        addButton(CMD_DIALOG_CANCEL, SRect(576, 660, 100, 34), L"取消", ButtonStyle::Secondary);
        addButton(CMD_DIALOG_OK, SRect(688, 660, 104, 34), L"保存", ButtonStyle::Primary);
    }

    void onPaint(Gdiplus::Graphics& g, const RECT&) override {
        drawEyebrow(g, L"模型与数据库", 28, 66, 300);
        drawLabel(g, L"模型名称 *", 28, 84);
        drawLabel(g, L"模型说明", 28, 162);
        drawField(g, ID_SET_NAME, L"");
        drawField(g, ID_SET_DESC, L"");
        int count = 0;
        for (size_t i = 0; i < dbIds_.size(); ++i) if (getToggle(DB_BASE + (int)i)) ++count;
        drawLabel(g, L"目标数据库（可多选，已选 " + formatInt(count) + L" 个）", 28, 288);
        for (size_t i = 0; i < dbIds_.size(); ++i) drawToggle(g, DB_BASE + (int)i);
        drawLabel(g, L"Schema / 数据库", 28, 498);
        drawLabel(g, L"模型作者", 412, 498);
        drawField(g, ID_SET_SCHEMA, L"");
        drawField(g, ID_SET_AUTHOR, L"");
        bool warehouse = isWarehouse();
        if (warehouse) {
            drawLabel(g, L"数仓存储根路径", 28, 574);
            drawField(g, ID_SET_ROOTPATH, L"");
        }
    }

    void onAfterBuild() override {
        updateRootVisibility();
    }

    void onToggleChanged(int id) override {
        if (id >= DB_BASE) updateRootVisibility();
    }

    void submit() override {
        std::wstring name = trim(getText(ID_SET_NAME));
        if (name.empty()) {
            setError(L"模型名称不能为空。");
            SetFocus(getEdit(ID_SET_NAME));
            return;
        }
        // The box pre-fills the localized "untitled" caption; store the
        // canonical default so the model data stays language-independent.
        if (name == tr(L"未命名模型")) name = L"未命名模型";
        std::vector<std::wstring> selected;
        for (size_t i = 0; i < dbIds_.size(); ++i)
            if (getToggle(DB_BASE + (int)i)) selected.push_back(dbIds_[i]);
        if (selected.empty()) {
            setError(L"请至少选择一个数据库。");
            return;
        }
        project_.name = name;
        project_.description = trim(getText(ID_SET_DESC));
        project_.databases = selected;
        project_.database = selected.front();
        project_.schema = trim(getText(ID_SET_SCHEMA));
        project_.author = trim(getText(ID_SET_AUTHOR));
        if (isWarehouse()) {
            project_.rootPath = trim(getText(ID_SET_ROOTPATH));
            if (project_.rootPath.empty()) project_.rootPath = L"/data/warehouse";
        }
        close(1);
    }

private:
    bool isWarehouse() const {
        for (size_t i = 0; i < dbIds_.size(); ++i)
            if (getToggle(DB_BASE + (int)i) && isWarehouseDb(dbIds_[i])) return true;
        return false;
    }

    void updateRootVisibility() {
        HWND h = GetDlgItem(hwnd(), ID_SET_ROOTPATH);
        if (h) ShowWindow(h, isWarehouse() ? SW_SHOW : SW_HIDE);
        invalidate();
    }

    Project project_;
    std::vector<std::wstring> dbIds_;
};

// ---------------------------------------------------------------------------
// DDL dialog
// ---------------------------------------------------------------------------

enum {
    ID_DDL_DB = 701,
    ID_DDL_SQL = 702,
    ID_DDL_ENTITY_PICK = 704,
    ID_DDL_GENERATE = 705,
    ID_DDL_DROP = 710,
    ID_DDL_COMMENTS = 711,
    ID_DDL_FK = 712,
    ID_DDL_PARTITION = 713,
    ID_DDL_BRIDGE = 714,
    ID_DDL_SCHEMA = 715,
    ID_DDL_COPY = 720,
    ID_DDL_SAVE = 721,
};

class EntityMultiSelectDialog : public DialogBase {
public:
    EntityMultiSelectDialog(App* app, std::vector<std::wstring> ids, std::vector<std::wstring> labels,
                            std::set<std::wstring> selected)
        : DialogBase(app, L"选择数据实体", 620, 640), ids_(std::move(ids)), labels_(std::move(labels)) {
        for (size_t i = 0; i < ids_.size(); ++i) {
            if (selected.count(ids_[i])) rightIndex_.push_back((int)i);
            else leftIndex_.push_back((int)i);
        }
    }

    ~EntityMultiSelectDialog() override { if (listFont_) DeleteObject(listFont_); }

    const std::vector<std::wstring>& result() const { return result_; }

protected:
    enum { ID_TO_RIGHT = 803, ID_TO_LEFT = 804, ID_ALL_RIGHT = 805, ID_ALL_LEFT = 806 };
    void onBuild() override {
        addButton(ID_TO_RIGHT, SRect(282, 236, 52, 36), L">", ButtonStyle::Secondary);
        addButton(ID_TO_LEFT, SRect(282, 284, 52, 36), L"<", ButtonStyle::Secondary);
        addButton(ID_ALL_RIGHT, SRect(282, 332, 52, 36), L">>", ButtonStyle::Secondary);
        addButton(ID_ALL_LEFT, SRect(282, 380, 52, 36), L"<<", ButtonStyle::Secondary);
        addButton(CMD_DIALOG_CANCEL, SRect(400, 586, 88, 32), L"取消", ButtonStyle::Secondary);
        addButton(CMD_DIALOG_OK, SRect(500, 586, 96, 32), L"确定", ButtonStyle::Primary);
    }

    void onAfterBuild() override {
        listFont_ = CreateFontW(-controlFontPixelHeight(scale()), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                                uiFontFamilyName().c_str());
        DWORD style = WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | WS_TABSTOP | LBS_EXTENDEDSEL | LBS_NOINTEGRALHEIGHT;
        left_ = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", style,
                                S(24), S(124), S(250), S(432), hwnd(), (HMENU)(INT_PTR)810,
                                GetModuleHandleW(nullptr), nullptr);
        right_ = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"", style,
                                 S(346), S(124), S(250), S(432), hwnd(), (HMENU)(INT_PTR)811,
                                 GetModuleHandleW(nullptr), nullptr);
        if (left_) {
            SendMessageW(left_, WM_SETFONT, (WPARAM)listFont_, TRUE);
            SendMessageW(left_, LB_SETHORIZONTALEXTENT, S(520), 0);
        }
        if (right_) {
            SendMessageW(right_, WM_SETFONT, (WPARAM)listFont_, TRUE);
            SendMessageW(right_, LB_SETHORIZONTALEXTENT, S(520), 0);
        }
        rebuildLists();
        if (left_) SetFocus(left_);
    }

    void onPaint(Gdiplus::Graphics& g, const RECT&) override {
        drawText(g, L"选择需要生成 DDL 的数据实体", *fonts().boldMd, SRectF(24, 60, 560, 22), rgb(theme::TEXT));
        drawText(g, L"左侧选择后点击 > 移至右侧，生成 DDL 以右侧为准。", *fonts().sm,
                 SRectF(24, 84, 560, 18), rgb(theme::MUTED));
        drawText(g, L"可选实体", *fonts().boldSm, SRectF(24, 108, 250, 16), rgb(theme::TEXT2));
        drawText(g, L"已选实体", *fonts().boldSm, SRectF(346, 108, 250, 16), rgb(theme::TEXT2));
        drawText(g, L"已选 " + formatInt((long long)rightIndex_.size()) + L" / " + formatInt((long long)ids_.size()),
                 *fonts().sm, SRectF(24, 586, 320, 32), rgb(theme::ACCENT), Gdiplus::StringAlignmentNear,
                 Gdiplus::StringAlignmentCenter);
    }

    void onButton(int cmd) override {
        if (cmd == ID_TO_RIGHT) moveSelection(left_, right_, leftIndex_, rightIndex_, false);
        else if (cmd == ID_TO_LEFT) moveSelection(right_, left_, rightIndex_, leftIndex_, false);
        else if (cmd == ID_ALL_RIGHT) moveSelection(left_, right_, leftIndex_, rightIndex_, true);
        else if (cmd == ID_ALL_LEFT) moveSelection(right_, left_, rightIndex_, leftIndex_, true);
        invalidate();
    }

    void submit() override {
        result_.clear();
        for (int idx : rightIndex_) result_.push_back(ids_[(size_t)idx]);
        if (result_.empty()) {
            setError(L"请至少选择一个数据实体。");
            return;
        }
        DialogBase::submit();
    }

private:
    void rebuildLists() {
        if (left_) SendMessageW(left_, WM_SETREDRAW, FALSE, 0);
        if (right_) SendMessageW(right_, WM_SETREDRAW, FALSE, 0);
        if (left_) {
            SendMessageW(left_, LB_RESETCONTENT, 0, 0);
            for (int idx : leftIndex_) SendMessageW(left_, LB_ADDSTRING, 0, (LPARAM)labels_[(size_t)idx].c_str());
        }
        if (right_) {
            SendMessageW(right_, LB_RESETCONTENT, 0, 0);
            for (int idx : rightIndex_) SendMessageW(right_, LB_ADDSTRING, 0, (LPARAM)labels_[(size_t)idx].c_str());
        }
        if (left_) {
            SendMessageW(left_, WM_SETREDRAW, TRUE, 0);
            InvalidateRect(left_, nullptr, TRUE);
        }
        if (right_) {
            SendMessageW(right_, WM_SETREDRAW, TRUE, 0);
            InvalidateRect(right_, nullptr, TRUE);
        }
    }

    void moveSelection(HWND from, HWND to, std::vector<int>& fromIdx, std::vector<int>& toIdx, bool all) {
        if (!from || !to) return;
        std::vector<int> pickedPos;
        if (all) {
            pickedPos.resize(fromIdx.size());
            for (size_t i = 0; i < fromIdx.size(); ++i) pickedPos[i] = (int)i;
        } else {
            int count = (int)SendMessageW(from, LB_GETSELCOUNT, 0, 0);
            if (count <= 0) return;
            std::vector<int> pos((size_t)count);
            SendMessageW(from, LB_GETSELITEMS, (WPARAM)count, (LPARAM)pos.data());
            pickedPos.assign(pos.begin(), pos.end());
            std::sort(pickedPos.begin(), pickedPos.end());
        }
        std::vector<int> moveIdx;
        for (int p : pickedPos) {
            if (p >= 0 && p < (int)fromIdx.size()) moveIdx.push_back(fromIdx[(size_t)p]);
        }
        // erase selected positions (reverse order to keep indices valid)
        for (int i = (int)pickedPos.size() - 1; i >= 0; --i) {
            int p = pickedPos[(size_t)i];
            if (p >= 0 && p < (int)fromIdx.size()) fromIdx.erase(fromIdx.begin() + p);
        }
        toIdx.insert(toIdx.end(), moveIdx.begin(), moveIdx.end());
        rebuildLists();
    }

    std::vector<std::wstring> ids_;
    std::vector<std::wstring> labels_;
    std::vector<int> leftIndex_;
    std::vector<int> rightIndex_;
    std::vector<std::wstring> result_;
    HWND left_ = nullptr;
    HWND right_ = nullptr;
    HFONT listFont_ = nullptr;
};

std::vector<std::wstring> pickEntitiesDialog(App* app, const std::vector<std::wstring>& ids,
                                            const std::vector<std::wstring>& labels,
                                            const std::set<std::wstring>& selected) {
    EntityMultiSelectDialog dlg(app, ids, labels, selected);
    if (dlg.exec(app->hwnd()) != 1) return {};
    return dlg.result();
}

class DdlDialog : public DialogBase {
public:
    DdlDialog(App* app, const std::wstring& database)
        : DialogBase(app, L"生成建表脚本", 1140, 800), database_(database) {}

    ~DdlDialog() override {
        if (codeFont_) DeleteObject(codeFont_);
    }

    const std::wstring& database() const { return database_; }

protected:
    void onBuild() override {
        dbIds_.clear();
        std::vector<std::wstring> names;
        int di = 0;
        std::vector<std::wstring> selectedDbs = app_->project().databases;
        if (selectedDbs.empty()) selectedDbs.push_back(app_->project().database.empty() ? L"PostgreSQL" : app_->project().database);
        for (const auto& id : selectedDbs) {
            const DbProfile* p = findDbProfile(id);
            if (!p) continue;
            dbIds_.push_back(p->id);
            names.push_back(p->name);
            if (p->id == database_) di = (int)dbIds_.size() - 1;
        }
        if (dbIds_.empty()) {
            dbIds_.push_back(L"PostgreSQL");
            names.push_back(L"PostgreSQL");
            di = 0;
        }
        if (di >= 0 && di < (int)dbIds_.size()) database_ = dbIds_[(size_t)di];
        addCombo(ID_DDL_DB, SRect(28, 104, 340, 42), names, di);
        entityIds_.clear();
        entityNames_.clear();
        selectedEntityIds_.clear();
        for (const auto& e : app_->project().entities) {
            entityIds_.push_back(e.id);
            entityNames_.push_back(e.name + L"  ·  " + e.table);
            selectedEntityIds_.insert(e.id);
        }
        addToggle(ID_DDL_DROP, SRect(28, 254, 18, 18), L"包含 DROP TABLE 语句", false);        addToggle(ID_DDL_COMMENTS, SRect(28, 290, 18, 18), L"生成表与字段注释", true);
        addToggle(ID_DDL_FK, SRect(28, 326, 18, 18), L"生成外键约束", true);
        addToggle(ID_DDL_PARTITION, SRect(28, 362, 18, 18), L"生成分区与存储路径", true);
        addToggle(ID_DDL_BRIDGE, SRect(28, 398, 18, 18), L"生成 N:M 关系中间表", true);
        addToggle(ID_DDL_SCHEMA, SRect(28, 434, 18, 18), L"限定 Schema 前缀", true);

        addButton(ID_DDL_COPY, SRect(724, 748, 108, 38), L"复制 SQL", ButtonStyle::Secondary);
        addButton(ID_DDL_SAVE, SRect(844, 748, 108, 38), L"保存 .sql", ButtonStyle::Secondary);
        addButton(CMD_DIALOG_CANCEL, SRect(972, 748, 116, 38), L"关闭", ButtonStyle::Primary);
        addButton(ID_DDL_GENERATE, SRect(28, 620, 160, 38), L"生成 DDL", ButtonStyle::Primary);
    }

    void onAfterBuild() override {
        createCodeEditor();
        syncDatabaseFromCombo();
        resetPreview();
    }

    void onShown() override {
        SetFocus(hwnd());
        SetTimer(hwnd(), 7, 80, nullptr);
        wchar_t autoGen[8] = {};
        if (GetEnvironmentVariableW(L"DM_DDL_AUTOGENERATE", autoGen, 8) > 0)
            SetTimer(hwnd(), 8, 80, nullptr);
    }

    void onTimer(UINT_PTR id) override {
        if (id == 8) {
            KillTimer(hwnd(), 8);
            onButton(ID_DDL_GENERATE);
            invalidate();
            return;
        }
        if (id != 7 || !codeEdit_) return;
        int first = (int)SendMessageW(codeEdit_, EM_GETFIRSTVISIBLELINE, 0, 0);
        if (first == lastFirstLine_) return;
        lastFirstLine_ = first;
        RECT gutter = SRect(402, 124, 48, 568);
        InvalidateRect(hwnd(), &gutter, FALSE);
    }

    void onClosed(int) override {
        if (hwnd()) KillTimer(hwnd(), 7);
    }

    void onPaint(Gdiplus::Graphics& g, const RECT&) override {
        drawEyebrow(g, L"目标与选项", 28, 66, 340);
        drawLabel(g, L"数据库类型", 28, 84);
        drawCombo(g, ID_DDL_DB, L"");
        drawLabel(g, L"生成范围", 28, 178);
        drawToggle(g, ID_DDL_DROP);
        drawToggle(g, ID_DDL_COMMENTS);
        drawToggle(g, ID_DDL_FK);
        drawToggle(g, ID_DDL_PARTITION);
        drawToggle(g, ID_DDL_BRIDGE);
        drawToggle(g, ID_DDL_SCHEMA);
        drawText(g, dbCategory(database_), *fonts().base, SRectF(28, 154, 340, 22), rgb(theme::ACCENT));
        RECT picker = SRect(28, 198, 340, 38);
        fillRoundRect(g, Gdiplus::RectF((float)picker.left, (float)picker.top, (float)(picker.right - picker.left), (float)(picker.bottom - picker.top)),
                      6.0f * scale(), rgb(theme::SURFACE_ALT));
        strokeRoundRect(g, Gdiplus::RectF((float)picker.left, (float)picker.top, (float)(picker.right - picker.left), (float)(picker.bottom - picker.top)),
                        6.0f * scale(), rgb(theme::BORDER_STRONG), 1.0f * scale());
        drawText(g, L"选择数据实体…", *fonts().sm,
                 Gdiplus::RectF((float)picker.left + S(10), (float)picker.top, (float)(picker.right - picker.left) - S(20),
                                (float)(picker.bottom - picker.top)), rgb(theme::TEXT2));
        std::wstring scope = selectedEntityIds_.size() == entityIds_.size()
                                 ? L"全部 " + formatInt((long long)entityIds_.size())
                                 : L"已选 " + formatInt((long long)selectedEntityIds_.size()) + L" / " +
                                       formatInt((long long)entityIds_.size());
        drawText(g, scope, *fonts().xs, Gdiplus::RectF((float)picker.left, (float)picker.top,
                                                      (float)(picker.right - picker.left) - S(10), (float)(picker.bottom - picker.top)),
                 rgb(theme::ACCENT), Gdiplus::StringAlignmentFar, Gdiplus::StringAlignmentCenter);
        addHit(picker, ID_DDL_ENTITY_PICK);

        Gdiplus::RectF info = SRectF(28, 476, 340, 132);
        fillRoundRect(g, info, 12.0f * scale(), rgb(theme::SURFACE_ALT));
        strokeRoundRect(g, info, 12.0f * scale(), rgb(theme::BORDER), 1.0f * scale());
        drawIcon(g, Icon::Code, SRectF(44, 464, 24, 24), rgb(theme::ACCENT), 1.8f * scale());
        drawText(g, L"物理模型 · 建表脚本", *fonts().boldBase, SRectF(78, 460, 260, 24), rgb(theme::TEXT));
        drawText(g, L"SQL 行数  " + formatInt(sqlLines_), *fonts().sm, SRectF(44, 496, 280, 20), rgb(theme::TEXT2));
        drawText(g, L"建表对象  " + formatInt(tableCount_), *fonts().sm, SRectF(44, 520, 280, 20), rgb(theme::TEXT2));
        drawText(g, L"外键 / 关系  " + formatInt(fkCount_), *fonts().sm, SRectF(44, 544, 280, 20), rgb(theme::TEXT2));
        drawText(g, app_->project().name, *fonts().sm, SRectF(44, 566, 300, 18), rgb(theme::MUTED),
                 Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter, false, true);

        drawText(g, L"SQL 预览", *fonts().boldMd, SRectF(402, 84, 300, 22), rgb(theme::TEXT));
        Gdiplus::RectF badge = SRectF(936, 84, 176, 22);
        fillRoundRect(g, badge, 6.0f * scale(), rgb(theme::ACCENT_SOFT));
        drawText(g, L"可选择文本 · Ctrl+C", *fonts().xs, badge, rgb(theme::ACCENT), Gdiplus::StringAlignmentCenter);
        drawSqlPreview(g);
        drawLineNumbers(g);
        drawText(g, L"UTF-8  ·  " + dbDisplayName(database_) + L"  ·  共 " + formatInt((long long)sqlLineCache_.size()) + L" 行",
                 *fonts().sm, SRectF(402, 706, 520, 18), rgb(theme::MUTED));
        if (!status_.empty()) {
            drawText(g, status_, *fonts().sm, SRectF(720, 706, 392, 18), rgb(theme::SUCCESS), Gdiplus::StringAlignmentFar);
        }
    }

    void onContentClick(POINT pt) override {
        if (pointInRect(SRect(28, 198, 340, 38), pt)) {
            openEntityPicker();
            return;
        }
        if (pt.x >= S(390) && pt.x < S(1112) && pt.y >= S(108) && pt.y < S(712)) {
            SetFocus(hwnd());
            int top = S(124), bottom = S(692);
            int total = (int)sqlLineCache_.size();
            int visible = visibleCodeLines();
            if (pt.x >= S(1092) && total > visible) {
                float ratio = (float)(pt.y - top) / std::max(1, bottom - top);
                scrollCodeTo((int)(ratio * total));
            }
        }
    }

    // Apply a target first-visible line to the code control so the gutter,
    // the scrollbar and the control state stay in sync.
    void scrollCodeTo(int line) {
        int total = (int)sqlLineCache_.size();
        int visible = visibleCodeLines();
        line = std::max(0, std::min(line, std::max(0, total - visible)));
        if (codeEdit_ && codeLineHeight_ > 0) {
            POINT pt{ 0, line * codeLineHeight_ };
            SendMessageW(codeEdit_, EM_SETSCROLLPOS, 0, (LPARAM)&pt);
        }
        codeScroll_ = line;
        invalidate();
    }

    void onMouseWheel(int delta) override {
        int total = (int)sqlLineCache_.size();
        int visible = visibleCodeLines();
        if (total <= visible) return;
        scrollCodeTo(codeScroll_ - delta / WHEEL_DELTA * 3);
    }

    void onNotify(NMHDR* hdr) override {
        if (hdr && hdr->hwndFrom == codeEdit_ && hdr->code == EN_VSCROLL) {
            RECT gutter = SRect(402, 124, 48, 568);
            InvalidateRect(hwnd(), &gutter, FALSE);
        }
    }

    void onDialogKey(WPARAM key) override {
        int total = (int)sqlLineCache_.size();
        int visible = visibleCodeLines();
        if (key == VK_UP) scrollCodeTo(codeScroll_ - 1);
        else if (key == VK_DOWN) scrollCodeTo(codeScroll_ + 1);
        else if (key == VK_PRIOR) scrollCodeTo(codeScroll_ - visible);
        else if (key == VK_NEXT) scrollCodeTo(codeScroll_ + visible);
        else return;
    }

    void onComboChanged(int id) override {
        if (id == ID_DDL_DB) {
            syncDatabaseFromCombo();
            resetPreview();
        }
    }

    void onToggleChanged(int id) override {
        (void)id;
        resetPreview();
    }

    void onButton(int cmd) override {
        if (cmd == ID_DDL_ENTITY_PICK) {
            openEntityPicker();
        } else if (cmd == ID_DDL_GENERATE) {
            generateNow();
            invalidate();
        } else if (cmd == ID_DDL_COPY) {
            if (copyTextToClipboard(hwnd(), sql_)) {
                status_ = L"已复制到剪贴板";
                clearError();
            } else {
                setError(L"复制到剪贴板失败。");
            }
            invalidate();
        } else if (cmd == ID_DDL_SAVE) {
            saveSql();
        }
    }

private:
    int codeTop() const { return S(124); }
    int codeBottom() const { return S(692); }
    int visibleCodeLines() const {
        return std::max(1, (codeBottom() - codeTop()) / S(19));
    }

    void drawSqlPreview(Gdiplus::Graphics& g) {
        Gdiplus::RectF frame = SRectF(390, 108, 722, 592);
        fillRoundRect(g, frame, 6.0f * scale(), rgb(theme::SURFACE));
        strokeRoundRect(g, frame, 6.0f * scale(), rgb(theme::BORDER_STRONG), 1.0f * scale());
        fillRect(g, Gdiplus::RectF(frame.X + 1, frame.Y + 1, 3.0f * scale(), frame.Height - 2), rgb(theme::ACCENT));
        fillRect(g, SRectF(402, 124, 48, 568), rgb(theme::SURFACE_ALT));
        fillRect(g, SRectF(450, 124, 1, 568), rgb(theme::BORDER));
    }

    void drawLineNumbers(Gdiplus::Graphics& g) {
        if (!codeEdit_ || sqlLineCache_.empty() || codeLineHeight_ <= 0 || !codeFont_ || codeTmHeight_ <= 0)
            return;
        int first = (int)SendMessageW(codeEdit_, EM_GETFIRSTVISIBLELINE, 0, 0);
        if (first < 0) first = 0;
        POINT scroll{0, 0};
        SendMessageW(codeEdit_, EM_GETSCROLLPOS, 0, (LPARAM)&scroll);
        int offset = scroll.y % codeLineHeight_;
        if (offset < 0) offset += codeLineHeight_;
        int y0 = codeTop() + codeTextTop_ - offset;
        int height = codeBottom() - codeTop();
        int total = (int)SendMessageW(codeEdit_, EM_GETLINECOUNT, 0, 0);
        if (total <= 0) total = (int)sqlLineCache_.size();
        if (first >= total) first = std::max(0, total - 1);
        int count = height / codeLineHeight_ + 2;
        // Draw with the *same GDI font* the RichEdit uses and align on the cell
        // top of the line box (RichEdit with exact spacing places the baseline at
        // lineBottom - descent), so digits share the code baseline exactly.
        Gdiplus::Color faint = rgb(theme::FAINT);
        HDC dc = g.GetHDC();
        HGDIOBJ oldFont = SelectObject(dc, codeFont_);
        int oldMode = SetBkMode(dc, TRANSPARENT);
        COLORREF oldColor = SetTextColor(dc, RGB(faint.GetR(), faint.GetG(), faint.GetB()));
        for (int i = 0; i < count && first + i < total; ++i) {
            int y = y0 + i * codeLineHeight_;
            if (y < codeTop()) continue;
            if (y >= codeBottom()) break;
            int cellTop = y + codeLineHeight_ - codeTmHeight_;
            RECT nr{ S(400), cellTop, S(446), cellTop + codeTmHeight_ };
            std::wstring num = formatInt((long long)(first + i + 1));
            DrawTextW(dc, num.c_str(), (int)num.size(), &nr, DT_RIGHT | DT_SINGLELINE | DT_NOPREFIX);
        }
        SetTextColor(dc, oldColor);
        SetBkMode(dc, oldMode);
        SelectObject(dc, oldFont);
        g.ReleaseHDC(dc);
    }

    void createCodeEditor() {
        static bool richLoaded = false;
        if (!richLoaded) {
            LoadLibraryW(L"Msftedit.dll");
            richLoaded = true;
        }
        codeEdit_ = CreateWindowExW(0, MSFTEDIT_CLASS, L"",
            WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL |
                ES_READONLY | ES_NOHIDESEL,
            S(454), S(124), S(636), S(568), hwnd(), nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!codeEdit_) {
            codeEdit_ = CreateWindowExW(0, L"EDIT", L"",
                WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_AUTOHSCROLL |
                    ES_READONLY | ES_NOHIDESEL,
                S(454), S(124), S(636), S(568), hwnd(), nullptr, GetModuleHandleW(nullptr), nullptr);
        }
        if (!codeEdit_) return;
        codeFont_ = CreateFontW(-controlFontPixelHeight(scale()), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH,
                                codeFontFamilyName().c_str());
        SendMessageW(codeEdit_, WM_SETFONT, (WPARAM)codeFont_, TRUE);
        SendMessageW(codeEdit_, EM_SETUNDOLIMIT, 0, 0);
        SendMessageW(codeEdit_, EM_EXLIMITTEXT, 0, 0x7FFFFFF0);
        SendMessageW(codeEdit_, EM_SETEVENTMASK, 0, ENM_SCROLL | ENM_SCROLLEVENTS);
        SendMessageW(codeEdit_, EM_SETBKGNDCOLOR, 0, (LPARAM)RGB(255, 255, 255));
        SendMessageW(codeEdit_, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(S(8), S(8)));
        HDC dc = GetDC(codeEdit_);
        HGDIOBJ old = SelectObject(dc, codeFont_);
        TEXTMETRICW tm{};
        GetTextMetricsW(dc, &tm);
        codeLineHeight_ = std::max(1, (int)tm.tmHeight + (int)tm.tmExternalLeading);
        codeTmHeight_ = std::max(1, (int)tm.tmHeight);
        SelectObject(dc, old);
        ReleaseDC(codeEdit_, dc);
        // Zero paragraph spacing so RichEdit's line pitch equals codeLineHeight_.
        PARAFORMAT2 pf{};
        pf.cbSize = sizeof(pf);
        pf.dwMask = PFM_SPACEBEFORE | PFM_SPACEAFTER | PFM_LINESPACING;
        pf.dySpaceBefore = 0;
        pf.dySpaceAfter = 0;
        pf.bLineSpacingRule = 0;
        SendMessageW(codeEdit_, EM_SETPARAFORMAT, 0, (LPARAM)&pf);
        RECT fmtRect{};
        SendMessageW(codeEdit_, EM_GETRECT, 0, (LPARAM)&fmtRect);
        codeTextTop_ = std::max(0, (int)fmtRect.top);
    }

    void applyCodeColors() {
        if (!codeEdit_) return;
        std::vector<std::vector<SqlRun>> lines;
        lines.reserve(sqlLineCache_.size());
        std::vector<COLORREF> colors;
        std::map<COLORREF, int> colorIndex;
        auto ensureColor = [&](const Gdiplus::Color& c) {
            COLORREF cr = RGB(c.GetR(), c.GetG(), c.GetB());
            auto it = colorIndex.find(cr);
            if (it != colorIndex.end()) return it->second;
            colors.push_back(cr);
            int index = (int)colors.size();
            colorIndex[cr] = index;
            return index;
        };
        ensureColor(rgb(0x1F2937));
        bool inBlockComment = false;
        for (const auto& line : sqlLineCache_) {
            std::vector<SqlRun> runs;
            tokenizeSqlBlockLine(line, inBlockComment, runs);
            for (const auto& run : runs) ensureColor(run.color);
            lines.push_back(std::move(runs));
        }
        std::string codeFace = wideToUtf8(codeFontFamilyName());
        std::string rtf = "{\\rtf1\\ansi\\ansicpg1252\\deff0{\\fonttbl{\\f0\\fmodern " + codeFace + ";}}{\\colortbl ;";
        for (COLORREF c : colors) {
            rtf += "\\red" + std::to_string(GetRValue(c)) + "\\green" + std::to_string(GetGValue(c)) +
                   "\\blue" + std::to_string(GetBValue(c)) + ";";
        }
        rtf += "}\\viewkind4\\uc1\\pard\\f0\\fs21 ";
        for (const auto& runs : lines) {
            for (const auto& run : runs) {
                if (run.text.empty()) continue;
                COLORREF cr = RGB(run.color.GetR(), run.color.GetG(), run.color.GetB());
                int index = colorIndex.count(cr) ? colorIndex[cr] : 1;
                rtf += "\\cf" + std::to_string(index) + " ";
                if (run.bold) rtf += "\\b ";
                rtf += rtfEscape(run.text);
                if (run.bold) rtf += "\\b0 ";
            }
            rtf += "\\par\n";
        }
        rtf += "}";
        SendMessageW(codeEdit_, WM_SETREDRAW, FALSE, 0);
        RtfStreamData stream{&rtf, 0};
        EDITSTREAM es{};
        es.dwCookie = (DWORD_PTR)&stream;
        es.pfnCallback = rtfStreamCallback;
        SendMessageW(codeEdit_, EM_STREAMIN, SF_RTF, (LPARAM)&es);
        if (es.dwError != 0) {
            std::wstring plain;
            plain.reserve(sql_.size());
            for (wchar_t c : sql_) {
                if (c == L'\r') continue; // CRLF/LF all collapse to a single CR line break
                if (c == L'\n') plain.push_back(L'\r');
                else plain.push_back(c);
            }
            SetWindowTextW(codeEdit_, plain.c_str());
        }
        CHARRANGE all{ 0, -1 };
        SendMessageW(codeEdit_, EM_EXSETSEL, 0, (LPARAM)&all);
        CHARFORMATW base{};
        base.cbSize = sizeof(base);
        base.dwMask = CFM_FACE | CFM_SIZE;
        base.dwEffects = 0;
        int dpi = 96;
        HDC dc = GetDC(codeEdit_);
        if (dc) {
            dpi = GetDeviceCaps(dc, LOGPIXELSY);
            ReleaseDC(codeEdit_, dc);
        }
        base.yHeight = (LONG)MulDiv(controlFontPixelHeight(scale()), 1440, dpi);
        wcsncpy(base.szFaceName, codeFontFamilyName().c_str(), LF_FACESIZE - 1);
        SendMessageW(codeEdit_, EM_SETCHARFORMAT, SCF_SELECTION, (LPARAM)&base);
        // Force one exact, integral-pixel line pitch for every line. Mixed
        // Chinese/English lines otherwise fall back to a taller CJK font line
        // box, and a fractional pitch makes the gutter numbers drift.
        // NOTE: for rule 4, dyLineSpacing is in TWIPS (1/20 pt), not pixels.
        {
            double wanted = std::max((double)codeLineHeight_,
                                     (double)controlFontPixelHeight(scale()) * 1.35) + 4.0;
            int pitch = (int)std::lround(wanted);
            int dy = (int)std::lround((double)pitch * 1440.0 / dpi);
            if (dy < 20) dy = 20;
            PARAFORMAT2 pf{};
            pf.cbSize = sizeof(pf);
            pf.dwMask = PFM_LINESPACING;
            pf.bLineSpacingRule = 4; // exact spacing, dyLineSpacing in twips
            pf.dyLineSpacing = dy;
            SendMessageW(codeEdit_, EM_SETPARAFORMAT, 0, (LPARAM)&pf);
            codeLineHeight_ = (int)std::lround((double)dy * dpi / 1440.0);
        }
        CHARRANGE top{ 0, 0 };
        SendMessageW(codeEdit_, EM_EXSETSEL, 0, (LPARAM)&top);
        SendMessageW(codeEdit_, EM_SCROLLCARET, 0, 0);
        SendMessageW(codeEdit_, WM_SETREDRAW, TRUE, 0);
        lastFirstLine_ = -1;
        InvalidateRect(codeEdit_, nullptr, TRUE);
        invalidate();
    }


    void syncDatabaseFromCombo() {
        auto* c = findCombo(ID_DDL_DB);
        if (c && c->index >= 0 && c->index < (int)dbIds_.size()) database_ = dbIds_[(size_t)c->index];
    }

    void openEntityPicker() {
        auto picked = pickEntitiesDialog(app_, entityIds_, entityNames_, selectedEntityIds_);
        if (!picked.empty()) {
            selectedEntityIds_.clear();
            selectedEntityIds_.insert(picked.begin(), picked.end());
            resetPreview();
            invalidate();
        }
    }

    void resetPreview() {
        sql_.clear();
        sqlLineCache_.clear();
        sqlLines_ = 0;
        tableCount_ = 0;
        fkCount_ = 0;
        codeScroll_ = 0;
        lastFirstLine_ = -1;
        status_.clear();
        if (codeEdit_) SetWindowTextW(codeEdit_, tr(L"点击左侧“生成 DDL”按钮生成建表脚本。").c_str());
        invalidate();
    }

    void generateNow() {
        app_->updateProgressWindow(L"正在生成 DDL", 8, L"读取模型与选项");
        DdlOptions opt;
        opt.includeDrop = getToggle(ID_DDL_DROP);
        opt.includeComments = getToggle(ID_DDL_COMMENTS);
        opt.includeFk = getToggle(ID_DDL_FK);
        opt.includePartition = getToggle(ID_DDL_PARTITION);
        opt.includeBridge = getToggle(ID_DDL_BRIDGE);
        opt.qualifySchema = getToggle(ID_DDL_SCHEMA);
        std::wstring err;
        Project filtered = app_->project();
        if (selectedEntityIds_.size() < filtered.entities.size()) {
            filtered.entities.erase(std::remove_if(filtered.entities.begin(), filtered.entities.end(),
                [&](const Entity& e) { return !selectedEntityIds_.count(e.id); }), filtered.entities.end());
        }
        filtered.relations.erase(std::remove_if(filtered.relations.begin(), filtered.relations.end(),
            [&](const Relation& r) {
                const Entity* a = findEntity(filtered, r.sourceId);
                const Entity* b = findEntity(filtered, r.targetId);
                return !a || !b;
            }), filtered.relations.end());
        sql_ = generateDdl(filtered, database_, opt, &err);
        app_->updateProgressWindow(L"正在生成 DDL", 58, L"生成建表语句");
        if (!err.empty()) {
            setError(err);
            sql_.clear();
        }
        app_->updateProgressWindow(L"正在生成 DDL", 72, L"建立行号索引");
        sqlLineCache_ = splitSqlLines(sql_);
        app_->updateProgressWindow(L"正在生成 DDL", 84, L"写入预览");
        applyCodeColors();
        app_->updateProgressWindow(L"正在生成 DDL", 94, L"统计脚本");
        sqlLines_ = (int)sqlLineCache_.size();
        codeScroll_ = 0;
        lastFirstLine_ = -1;
        tableCount_ = countSubstring(sql_, L"CREATE TABLE") + countSubstring(sql_, L"CREATE EXTERNAL TABLE");
        fkCount_ = countSubstring(sql_, L"FOREIGN KEY");
        status_.clear();
        if (sql_.empty() && err.empty()) setError(L"没有可生成的表。");
        app_->hideImportProgressWindow();
    }

    void saveSql() {
        if (sql_.empty()) {
            setError(L"当前没有可保存的 SQL。");
            return;
        }
        std::wstring suggested = sanitizeFileStem(app_->project().name) + L"_" + database_ + L".sql";
        std::wstring path = getSaveFileName(hwnd(), L"SQL 脚本 (*.sql)\0*.sql\0所有文件 (*.*)\0*.*\0\0",
                                            L"保存建表脚本", L"sql", suggested);
        if (path.empty()) return;
        std::wstring err;
        if (!writeFileBytesAtomic(path, wideToUtf8(sql_), &err)) {
            setError(err.empty() ? L"保存失败。" : err);
            return;
        }
        status_ = L"已保存：" + fileName(path);
        clearError();
    }

    std::vector<std::wstring> dbIds_;
    std::wstring database_;
    std::vector<std::wstring> entityIds_;
    std::vector<std::wstring> entityNames_;
    std::set<std::wstring> selectedEntityIds_;
    std::wstring sql_;
    std::wstring status_;
    HWND codeEdit_ = nullptr;
    HFONT codeFont_ = nullptr;
    int codeLineHeight_ = 0;
    int codeTextTop_ = 0;
    int codeTmHeight_ = 0;
    int lastFirstLine_ = -1;
    std::vector<std::wstring> sqlLineCache_;
    int codeScroll_ = 0;
    int sqlLines_ = 0;
    int tableCount_ = 0;
    int fkCount_ = 0;
};

} // namespace

bool editDdlDialog(App* app, std::wstring& databaseInOut) {
    DdlDialog dlg(app, databaseInOut);
    int r = dlg.exec(app->hwnd());
    databaseInOut = dlg.database();
    return r == 1;
}

bool editEntityDialog(App* app, const Entity& initial, bool isNew, Entity& out,
                      std::vector<WordRoot>* newRoots, const std::wstring& focusColumnId) {
    EntityEditorDialog dlg(app, initial, isNew, focusColumnId);
    if (dlg.exec(app->hwnd()) != 1) return false;
    out = dlg.result();
    if (newRoots) *newRoots = dlg.resultRoots();
    return true;
}

bool editEntityIndexesDialog(App* app, const std::wstring& table, const std::vector<Column>& columns,
                             const std::vector<IndexDef>& initial, std::vector<IndexDef>& out, HWND owner) {
    EntityIndexDialog dlg(app, table, columns, initial);
    if (dlg.exec(owner ? owner : app->hwnd()) != 1) return false;
    out = dlg.result();
    return true;
}

bool quickEditFieldDialog(App* app, const std::wstring& entityId, const std::wstring& columnId, Column& out) {
    const Entity* entity = findEntity(app->project(), entityId);
    if (!entity) return false;
    const Column* column = nullptr;
    for (const auto& c : entity->columns) if (c.id == columnId) { column = &c; break; }
    if (!column) return false;
    FieldQuickDialog dlg(app, *column, entityDatabaseName(app->project(), *entity), entity->fontColor);
    if (dlg.exec(app->hwnd()) != 1) return false;
    out = dlg.result();
    return true;
}

bool editRelationDialog(App* app, const Relation& initial, Relation& out) {
    RelationEditorDialog dlg(app, initial);
    if (dlg.exec(app->hwnd()) != 1) return false;
    out = dlg.result();
    return true;
}

bool editRegionDialog(App* app, const Region& initial, bool isNew, Region& out) {
    RegionEditorDialog dlg(app, initial, isNew);
    if (dlg.exec(app->hwnd()) != 1) return false;
    out = dlg.result();
    return true;
}

bool editWordRootsDialog(App* app, const std::vector<WordRoot>& initial, std::vector<WordRoot>& out) {
    WordRootsDialog dlg(app, initial);
    if (dlg.exec(app->hwnd()) != 1) return false;
    out = dlg.result();
    return true;
}

bool editSettingsDialog(App* app, const Project& initial, Project& out) {
    SettingsDialog dlg(app, initial);
    if (dlg.exec(app->hwnd()) != 1) return false;
    out = dlg.result();
    return true;
}

namespace {

class ColorPaletteDialog : public DialogBase {
public:
    ColorPaletteDialog(App* app, const std::wstring& initial, bool fontMode)
        : DialogBase(app, fontMode ? L"字段字体颜色" : L"实体背景色", 520, 440),
          initial_(initial), color_(initial), fontMode_(fontMode) {}

    const std::wstring& result() const { return color_; }

protected:
    void onBuild() override {
        addButton(CMD_DIALOG_CANCEL, SRect(424, 388, 72, 30), L"取消", ButtonStyle::Secondary);
    }

    void onPaint(Gdiplus::Graphics& g, const RECT&) override {
        drawText(g, fontMode_ ? L"选择字段字体颜色" : L"选择数据实体背景色", *fonts().boldMd,
                 SRectF(24, 64, 470, 22), rgb(theme::TEXT));
        RECT autoRect = SRect(24, 104, 40, 24);
        Gdiplus::RectF autoF((float)autoRect.left, (float)autoRect.top, (float)(autoRect.right - autoRect.left), (float)(autoRect.bottom - autoRect.top));
        fillRoundRect(g, autoF, 5.0f * scale(), color_.empty() ? rgb(theme::ACCENT_SOFT) : rgb(theme::SURFACE_ALT));
        strokeRoundRect(g, autoF, 5.0f * scale(), color_.empty() ? rgb(theme::ACCENT) : rgb(theme::BORDER),
                        1.0f * scale());
        drawText(g, L"自动", *fonts().xs, autoF, rgb(theme::TEXT2), Gdiplus::StringAlignmentCenter);
        for (int i = 0; i < (int)palette().size(); ++i) {
            int col = i % 8, row = i / 8;
            int x = 76 + col * 46, y = 104 + row * 30;
            Gdiplus::RectF r((float)S(x), (float)S(y), (float)S(40), (float)S(24));
            fillRoundRect(g, r, 4.0f * scale(), colorFromHex(palette()[(size_t)i], rgb(theme::SURFACE)));
            bool selected = lower(color_) == lower(palette()[(size_t)i]);
            strokeRoundRect(g, r, 4.0f * scale(), selected ? rgb(theme::ACCENT) : rgb(theme::BORDER),
                            (selected ? 2.0f : 1.0f) * scale());
        }
        drawText(g, L"背景色会随 .dmt 与 Excel 保存。", *fonts().sm, SRectF(24, 352, 460, 16), rgb(theme::MUTED));
    }

    void onContentClick(POINT pt) override {
        RECT autoRect = SRect(24, 104, 40, 24);
        if (pointInRect(autoRect, pt)) {
            color_.clear();
            close(1);
            return;
        }
        for (int i = 0; i < (int)palette().size(); ++i) {
            int col = i % 8, row = i / 8;
            RECT r = SRect(76 + col * 46, 104 + row * 30, 40, 24);
            if (pointInRect(r, pt)) {
                color_ = palette()[(size_t)i];
                close(1);
                return;
            }
        }
    }

private:
    static const std::vector<std::wstring>& palette() {
        static const std::vector<std::wstring> colors = {
            // 红（浅→纯红）
            L"#FFF0F0", L"#FFD6D6", L"#FFB3B3", L"#FF8A8A", L"#FF5C5C", L"#FF3333", L"#FF1A1A", L"#E53935",
            // 橙
            L"#FFF4E6", L"#FFE2C2", L"#FFD1A1", L"#FFB866", L"#FF9F33", L"#FF8C1A", L"#FF7A00", L"#FB8C00",
            // 黄
            L"#FFFDE7", L"#FFF9C4", L"#FFF59D", L"#FFEE58", L"#FFEB3B", L"#FFE600", L"#FFD500", L"#FDD835",
            // 绿
            L"#F1F8E9", L"#DCEDC8", L"#C5E1A5", L"#AED581", L"#8BC34A", L"#66BB6A", L"#4CAF50", L"#43A047",
            // 蓝
            L"#E3F2FD", L"#BBDEFB", L"#90CAF9", L"#64B5F6", L"#42A5F5", L"#2196F3", L"#1E88E5", L"#1976D2",
            // 靛
            L"#E8EAF6", L"#C5CAE9", L"#9FA8DA", L"#7986CB", L"#5C6BC0", L"#3F51B5", L"#3949AB", L"#303F9F",
            // 紫
            L"#F3E5F5", L"#E1BEE7", L"#CE93D8", L"#BA68C8", L"#AB47BC", L"#9C27B0", L"#8E24AA", L"#6A1B9A",
            // 黑
            L"#FFFFFF", L"#F5F5F5", L"#E0E0E0", L"#BDBDBD", L"#9E9E9E", L"#757575", L"#424242", L"#000000",
        };
        return colors;
    }
    std::wstring initial_;
    std::wstring color_;
    bool fontMode_ = false;
};

class MessageDialog : public DialogBase {
public:
    MessageDialog(App* app, const std::wstring& title, const std::wstring& message, const std::wstring& okLabel,
                  bool danger, bool confirmMode, int unsavedMode)
        : DialogBase(app, title, 500, unsavedMode ? 300 : (confirmMode ? 270 : 250)),
          message_(message), okLabel_(okLabel), danger_(danger), confirmMode_(confirmMode),
          unsavedMode_(unsavedMode), h_(unsavedMode ? 300 : (confirmMode ? 270 : 250)) {}

    int choice() const { return choice_; }

protected:
    void onBuild() override {
        if (unsavedMode_) {
            addButton(900, SRect(204, h_ - 54, 84, 34), L"取消", ButtonStyle::Secondary);
            addButton(901, SRect(296, h_ - 54, 88, 34), L"不保存", ButtonStyle::Secondary);
            addButton(902, SRect(392, h_ - 54, 92, 34), L"保存", ButtonStyle::Primary);
        } else if (confirmMode_) {
            addButton(CMD_DIALOG_CANCEL, SRect(304, h_ - 54, 80, 34), L"取消", ButtonStyle::Secondary);
            addButton(CMD_DIALOG_OK, SRect(394, h_ - 54, 90, 34), okLabel_,
                      danger_ ? ButtonStyle::Danger : ButtonStyle::Primary);
        } else {
            addButton(CMD_DIALOG_OK, SRect(394, h_ - 54, 90, 34), L"确定", ButtonStyle::Primary);
        }
    }

    void onPaint(Gdiplus::Graphics& g, const RECT&) override {
        int h = unsavedMode_ ? 150 : 130;
        drawText(g, message_, *fonts().base, SRectF(28, 82, 444, h), rgb(theme::TEXT2),
                 Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentNear, true);
    }

    void onButton(int cmd) override {
        if (cmd == 900) choice_ = 2;
        else if (cmd == 901) choice_ = 1;
        else if (cmd == 902) choice_ = 0;
        else if (cmd == CMD_DIALOG_OK) choice_ = 1;
        else if (cmd == CMD_DIALOG_CANCEL) choice_ = 0;
        close(choice_ == 2 ? 0 : 1);
    }

    // Enter must trigger the default button, not an implicit cancel.
    void submit() override {
        if (unsavedMode_) onButton(902);        // 保存
        else if (confirmMode_) onButton(CMD_DIALOG_OK);
        else onButton(CMD_DIALOG_OK);
    }

private:
    std::wstring message_;
    std::wstring okLabel_;
    bool danger_ = false;
    bool confirmMode_ = false;
    int unsavedMode_ = 0;
    int choice_ = 0;
    int h_ = 250;

    void cancel() override {
        choice_ = unsavedMode_ ? 2 : 0;
        DialogBase::cancel();
    }
};

class InfoDialog : public DialogBase {
public:
    InfoDialog(App* app, const std::wstring& title, const std::wstring& text, int h)
        : DialogBase(app, title, 620, h), text_(text), h_(h) {}
protected:
    void onBuild() override { addButton(CMD_DIALOG_OK, SRect(504, h_ - 54, 88, 34), L"关闭", ButtonStyle::Primary); }
    void onPaint(Gdiplus::Graphics& g, const RECT&) override {
        drawText(g, text_, *fonts().base, SRectF(28, 82, 564, h_ - 150), rgb(theme::TEXT2),
                 Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentNear, true);
    }
private:
    std::wstring text_;
    int h_ = 340;
};

class ChangeLogDialog : public DialogBase {
public:
    ChangeLogDialog(App* app)
        : DialogBase(app, L"模型变更日志", 720, 560), app_(app) {}

protected:
    void onBuild() override {
        addButton(101, SRect(496, 514, 100, 32), L"导出文本", ButtonStyle::Secondary);
        addButton(CMD_DIALOG_CANCEL, SRect(608, 514, 88, 32), L"关闭", ButtonStyle::Primary);
    }

    void onAfterBuild() override {
        listFont_ = CreateFontW(-controlFontPixelHeight(scale()), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                                uiFontFamilyName().c_str());
        list_ = CreateWindowExW(WS_EX_CLIENTEDGE, L"LISTBOX", L"",
                                WS_CHILD | WS_VISIBLE | WS_VSCROLL | WS_HSCROLL | WS_TABSTOP | LBS_NOINTEGRALHEIGHT,
                                S(24), S(96), S(672), S(392), hwnd(), (HMENU)(INT_PTR)820,
                                GetModuleHandleW(nullptr), nullptr);
        if (!list_) return;
        SendMessageW(list_, WM_SETFONT, (WPARAM)listFont_, TRUE);
        SendMessageW(list_, LB_SETHORIZONTALEXTENT, S(1400), 0);
        for (const auto& e : app_->project().changeLog) {
            std::wstring line = L"[" + e.time + L"]  " + e.user + L"@" + e.host + L"  " + e.message;
            line = tr(line);
            SendMessageW(list_, LB_ADDSTRING, 0, (LPARAM)line.c_str());
        }
        SetFocus(list_);
    }

    void onPaint(Gdiplus::Graphics& g, const RECT&) override {
        drawText(g, L"模型变更日志", *fonts().boldMd, SRectF(24, 60, 600, 22), rgb(theme::TEXT));
        drawText(g, L"时间 · 用户@主机 · 操作内容", *fonts().sm, SRectF(24, 82, 600, 16), rgb(theme::MUTED));
    }

    void onButton(int cmd) override {
        if (cmd == 101) exportText();
    }

    void exportText() {
        std::wstring text;
        text += L"模型变更日志\r\n";
        text += L"==================================================\r\n";
        for (const auto& e : app_->project().changeLog) {
            text += L"[" + e.time + L"]  " + e.user + L"@" + e.host + L"  " + e.message + L"\r\n";
        }
        std::wstring path = getSaveFileName(hwnd(), L"文本文件 (*.txt)\0*.txt\0所有文件 (*.*)\0*.*\0\0",
                                            L"导出变更日志", L"txt", L"变更日志.txt");
        if (path.empty()) return;
        std::wstring err;
        if (!writeFileBytesAtomic(path, wideToUtf8(text), &err)) {
            setError(err.empty() ? L"导出失败。" : err);
        } else if (app_) {
            app_->showToast(L"变更日志已导出：" + fileName(path), false);
        }
    }

private:
    App* app_ = nullptr;
    HWND list_ = nullptr;
    HFONT listFont_ = nullptr;

public:
    ~ChangeLogDialog() override { if (listFont_) DeleteObject(listFont_); }

protected:
};

} // namespace

void changeLogDialog(App* app) {
    ChangeLogDialog dlg(app);
    dlg.exec(app->hwnd());
}

bool chooseColorPalette(App* app, const std::wstring& initial, bool fontMode, std::wstring& out, HWND owner) {
    ColorPaletteDialog dlg(app, initial, fontMode);
    if (dlg.exec(owner ? owner : app->hwnd()) != 1) return false;
    out = dlg.result();
    return true;
}

bool chooseEntityBackgroundColor(App* app, const std::wstring& initial, std::wstring& out) {
    return chooseColorPalette(app, initial, false, out);
}

bool chooseEntityFontColor(App* app, const std::wstring& initial, std::wstring& out) {
    return chooseColorPalette(app, initial, true, out);
}

bool confirmDialog(App* app, const std::wstring& title, const std::wstring& message,
                   const std::wstring& okLabel, bool danger) {
    MessageDialog dlg(app, title, message, okLabel, danger, true, 0);
    return dlg.exec(app->hwnd()) == 1 && dlg.choice() != 0;
}

void alertDialog(App* app, const std::wstring& title, const std::wstring& message) {
    MessageDialog dlg(app, title, message, L"确定", false, false, 0);
    dlg.exec(app->hwnd());
}

int unsavedDialog(App* app) {
    MessageDialog dlg(app, L"未保存的修改", L"当前模型有未保存的修改。\n\n保存后再继续，或者放弃修改。",
                      L"保存", false, false, 1);
    dlg.exec(app->hwnd());
    return dlg.choice();
}

void aboutDialog(App* app) {
    InfoDialog dlg(app, L"关于 Data Model Management Tool",
                   L"Data Model Management Tool\n\n"
                   L"本地数据模型管理工具，支持分层区域、实体字段、关系、索引、词根库、Excel 往返、"
                   L"18 种数据库方言 DDL、模型报告 PDF 和 .dmt 加密模型文件。\n\n"
                   L"版本 1.0 · 原生 C++17 / Win32 / GDI+", 340);
    dlg.exec(app->hwnd());
}

void guideDialog(App* app) {
    InfoDialog dlg(app, L"Data Model Management Tool 使用指南",
                   L"1. 左侧选择区域，工具栏新建实体；双击实体编辑。\n"
                   L"2. 拖动卡片调整位置；拖右侧圆点建立关系；Ctrl+滚轮缩放画布。\n"
                   L"3. 双击字段打开快速编辑；右键设置字段颜色或切换主键。\n"
                   L"4. 文件 → 导入 Excel 可批量导入；导入大量实体会自动平铺。\n"
                   L"5. 生成 DDL 时先选择实体，再点击“生成 DDL”；可复制或保存 SQL。\n"
                   L"6. 文件 → 导出模型报告可生成 PDF；Ctrl+S 保存 .dmt。", 560);
    dlg.exec(app->hwnd());
}

} // namespace dm
