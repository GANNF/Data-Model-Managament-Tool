#include "ddl.h"
#include "lang.h"
#include "util.h"
#include <set>
#include <sstream>

namespace dm {

namespace {

const std::vector<DbProfile> kProfiles = {
    {L"Oracle", L"Oracle Database", L"传统关系型数据库", L"Oracle", DbFamily::Oracle, L"\"", L"\"", L"", false},
    {L"DB2", L"IBM Db2", L"传统关系型数据库", L"IBM", DbFamily::DB2, L"\"", L"\"", L"", false},
    {L"SQLServer", L"Microsoft SQL Server", L"传统关系型数据库", L"Microsoft", DbFamily::SqlServer, L"[", L"]", L"dbo", false},
    {L"MySQL", L"MySQL", L"传统关系型数据库", L"Oracle", DbFamily::MySql, L"`", L"`", L"", false},
    {L"PostgreSQL", L"PostgreSQL", L"传统关系型数据库", L"PostgreSQL", DbFamily::PostgreSql, L"\"", L"\"", L"public", false},
    {L"GaussDB", L"高斯数据库 GaussDB", L"国产信创数据库", L"华为", DbFamily::PostgreSql, L"\"", L"\"", L"public", false},
    {L"GoldenDB", L"GoldenDB", L"国产信创数据库", L"中兴通讯", DbFamily::MySql, L"`", L"`", L"", false},
    {L"GBase", L"GBase 8a", L"国产信创数据库", L"南大通用", DbFamily::MySql, L"`", L"`", L"", false},
    {L"DM", L"达梦 DM8", L"国产信创数据库", L"达梦数据", DbFamily::Oracle, L"\"", L"\"", L"", false},
    {L"TiDB", L"TiDB", L"国产信创数据库", L"PingCAP", DbFamily::MySql, L"`", L"`", L"", false},
    {L"TDSQL", L"TDSQL", L"国产信创数据库", L"腾讯云", DbFamily::MySql, L"`", L"`", L"", false},
    {L"OceanBase", L"OceanBase", L"国产信创数据库", L"蚂蚁集团", DbFamily::MySql, L"`", L"`", L"", false},
    {L"Hive", L"Apache Hive", L"大数据数仓", L"Apache", DbFamily::Hive, L"`", L"`", L"default", true},
    {L"Spark", L"Apache Spark SQL", L"大数据数仓", L"Apache", DbFamily::Spark, L"`", L"`", L"default", true},
    {L"ClickHouse", L"ClickHouse", L"分析型数据库", L"ClickHouse", DbFamily::ClickHouse, L"`", L"`", L"default", false},
    {L"StarRocks", L"StarRocks", L"分析型数据库", L"StarRocks", DbFamily::StarRocks, L"`", L"`", L"", false},
    {L"Doris", L"Apache Doris", L"分析型数据库", L"Apache", DbFamily::StarRocks, L"`", L"`", L"", false},
    {L"MaxCompute", L"阿里云 MaxCompute", L"大数据数仓", L"阿里云", DbFamily::MaxCompute, L"`", L"`", L"default", true},
};

const std::set<std::wstring>& reservedWords() {
    static const std::set<std::wstring> words = {
        L"add", L"all", L"alter", L"and", L"any", L"as", L"asc", L"between", L"by", L"case", L"check",
        L"column", L"comment", L"constraint", L"create", L"current", L"date", L"default", L"delete",
        L"desc", L"distinct", L"drop", L"else", L"end", L"exists", L"false", L"from", L"group", L"having",
        L"in", L"index", L"inner", L"insert", L"int", L"into", L"is", L"join", L"key", L"left", L"level",
        L"like", L"limit", L"not", L"null", L"number", L"on", L"or", L"order", L"outer", L"partition",
        L"primary", L"references", L"right", L"row", L"rows", L"select", L"set", L"size", L"table",
        L"then", L"time", L"to", L"true", L"union", L"unique", L"update", L"user", L"using", L"values",
        L"view", L"when", L"where", L"with",
    };
    return words;
}

std::wstring clampText(const std::wstring& s, size_t maxLen) {
    if (s.size() <= maxLen) return s;
    return s.substr(0, maxLen);
}

std::wstring safeConstraint(const std::wstring& raw) {
    std::wstring out;
    for (wchar_t c : raw) {
        if ((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_')
            out.push_back(c);
        else if (c == L' ')
            out.push_back(L'_');
    }
    while (!out.empty() && out.back() == L'_') out.pop_back();
    if (out.empty()) out = L"constraint";
    out = lower(out);
    return clampText(out, 60);
}

bool needsQuote(const std::wstring& id) {
    if (id.empty()) return true;
    wchar_t first = id[0];
    if (!((first >= L'a' && first <= L'z') || (first >= L'A' && first <= L'Z') || first == L'_')) return true;
    for (wchar_t c : id) {
        if (!((c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_'))
            return true;
    }
    return reservedWords().count(lower(id)) > 0;
}

std::wstring quoteId(const DbProfile& db, const std::wstring& id) {
    if (!needsQuote(id)) return id;
    std::wstring inner = id;
    if (db.family == DbFamily::SqlServer) {
        inner = replaceAll(inner, L"]", L"]]");
        return db.quoteOpen + inner + db.quoteClose;
    }
    if (db.quoteOpen == L"`") {
        inner = replaceAll(inner, L"`", L"``");
        return L"`" + inner + L"`";
    }
    if (db.quoteOpen == L"\"") {
        inner = replaceAll(inner, L"\"", L"\"\"");
        return L"\"" + inner + L"\"";
    }
    return db.quoteOpen + inner + db.quoteClose;
}

std::wstring effectiveSchema(const Project& p, const DbProfile& db) {
    std::wstring s = trim(p.schema);
    if (s.empty()) s = db.defaultSchema;
    return s;
}

std::wstring qualify(const Project& p, const DbProfile& db, const std::wstring& table, bool includeSchema) {
    std::wstring schema = effectiveSchema(p, db);
    std::wstring qtable = quoteId(db, table);
    if (includeSchema && !schema.empty()) return quoteId(db, schema) + L"." + qtable;
    return qtable;
}

std::wstring formatNativeForDb(const DbProfile& db, const Column& c) {
    if (!trim(c.nativeType).empty()) return trim(c.nativeType);
    int len = std::max(1, c.length);
    int prec = std::max(1, c.precision);
    int scale = std::max(0, std::min(c.scale, prec));
    const std::wstring& t = c.logicalType;
    auto dec = [&](int maxPrecision) {
        int p2 = std::min(prec, maxPrecision);
        int s2 = std::min(scale, p2);
        return std::wstring(L"DECIMAL(") + formatInt(p2) + L"," + formatInt(s2) + L")";
    };
    switch (db.family) {
        case DbFamily::Oracle:
            if (t == L"smallint") return L"NUMBER(5)";
            if (t == L"float") return L"BINARY_FLOAT";
            if (t == L"double") return L"BINARY_DOUBLE";
            if (t == L"char") return L"CHAR(" + formatInt(std::max(1, len)) + L")";
            if (t == L"time") return L"DATE";
            if (t == L"int") return L"NUMBER(10)";
            if (t == L"bigint") return L"NUMBER(19)";
            if (t == L"decimal") return L"NUMBER(" + formatInt(std::min(prec, 38)) + L"," + formatInt(std::min(scale, std::min(prec, 38))) + L")";
            if (t == L"varchar") return L"VARCHAR2(" + formatInt(len) + L")";
            if (t == L"text") return L"CLOB";
            if (t == L"date") return L"DATE";
            if (t == L"datetime") return L"TIMESTAMP";
            if (t == L"boolean") return L"NUMBER(1)";
            if (t == L"blob") return L"BLOB";
            if (t == L"json") return L"CLOB";
            break;
        case DbFamily::DB2:
            if (t == L"smallint") return L"SMALLINT";
            if (t == L"float") return L"REAL";
            if (t == L"double") return L"DOUBLE";
            if (t == L"char") return L"CHAR(" + formatInt(std::max(1, len)) + L")";
            if (t == L"time") return L"TIME";
            if (t == L"int") return L"INTEGER";
            if (t == L"bigint") return L"BIGINT";
            if (t == L"decimal") return dec(31);
            if (t == L"varchar") return L"VARCHAR(" + formatInt(len) + L")";
            if (t == L"text") return L"CLOB";
            if (t == L"date") return L"DATE";
            if (t == L"datetime") return L"TIMESTAMP";
            if (t == L"boolean") return L"SMALLINT";
            if (t == L"blob") return L"BLOB";
            if (t == L"json") return L"CLOB";
            break;
        case DbFamily::SqlServer:
            if (t == L"smallint") return L"SMALLINT";
            if (t == L"float") return L"REAL";
            if (t == L"double") return L"FLOAT";
            if (t == L"char") return len > 4000 ? L"NVARCHAR(MAX)" : L"NCHAR(" + formatInt(std::max(1, len)) + L")";
            if (t == L"time") return L"TIME";
            if (t == L"int") return L"INT";
            if (t == L"bigint") return L"BIGINT";
            if (t == L"decimal") return dec(38);
            if (t == L"varchar") return len > 4000 ? L"NVARCHAR(MAX)" : L"NVARCHAR(" + formatInt(len) + L")";
            if (t == L"text") return L"NVARCHAR(MAX)";
            if (t == L"date") return L"DATE";
            if (t == L"datetime") return L"DATETIME2";
            if (t == L"boolean") return L"BIT";
            if (t == L"blob") return L"VARBINARY(MAX)";
            if (t == L"json") return L"NVARCHAR(MAX)";
            break;
        case DbFamily::MySql:
            if (t == L"smallint") return L"SMALLINT";
            if (t == L"float") return L"FLOAT";
            if (t == L"double") return L"DOUBLE";
            if (t == L"char") return L"CHAR(" + formatInt(std::max(1, len)) + L")";
            if (t == L"time") return L"TIME";
            if (t == L"int") return L"INT";
            if (t == L"bigint") return L"BIGINT";
            if (t == L"decimal") return dec(65);
            if (t == L"varchar") return L"VARCHAR(" + formatInt(len) + L")";
            if (t == L"text") return L"LONGTEXT";
            if (t == L"date") return L"DATE";
            if (t == L"datetime") return L"DATETIME";
            if (t == L"boolean") return L"TINYINT(1)";
            if (t == L"blob") return L"LONGBLOB";
            if (t == L"json") return L"JSON";
            break;
        case DbFamily::PostgreSql:
            if (t == L"smallint") return L"SMALLINT";
            if (t == L"float") return L"REAL";
            if (t == L"double") return L"DOUBLE PRECISION";
            if (t == L"char") return L"CHAR(" + formatInt(std::max(1, len)) + L")";
            if (t == L"time") return L"TIME";
            if (t == L"int") return L"INTEGER";
            if (t == L"bigint") return L"BIGINT";
            if (t == L"decimal") return L"NUMERIC(" + formatInt(std::min(prec, 38)) + L"," + formatInt(std::min(scale, std::min(prec, 38))) + L")";
            if (t == L"varchar") return L"VARCHAR(" + formatInt(len) + L")";
            if (t == L"text") return L"TEXT";
            if (t == L"date") return L"DATE";
            if (t == L"datetime") return L"TIMESTAMP";
            if (t == L"boolean") return L"BOOLEAN";
            if (t == L"blob") return L"BYTEA";
            if (t == L"json") return L"JSONB";
            break;
        case DbFamily::Hive:
        case DbFamily::Spark:
        case DbFamily::MaxCompute:
            if (t == L"smallint") return L"SMALLINT";
            if (t == L"float") return L"FLOAT";
            if (t == L"double") return L"DOUBLE";
            if (t == L"char") return L"CHAR(" + formatInt(std::max(1, len)) + L")";
            if (t == L"time") return L"STRING";
            if (t == L"int") return L"INT";
            if (t == L"bigint") return L"BIGINT";
            if (t == L"decimal") return dec(38);
            if (t == L"varchar" || t == L"text" || t == L"json") return L"STRING";
            if (t == L"date") return L"DATE";
            if (t == L"datetime") return L"TIMESTAMP";
            if (t == L"boolean") return L"BOOLEAN";
            if (t == L"blob") return L"BINARY";
            break;
        case DbFamily::ClickHouse:
            if (t == L"smallint") return L"Int16";
            if (t == L"float") return L"Float32";
            if (t == L"double") return L"Float64";
            if (t == L"char") return L"FixedString(" + formatInt(std::max(1, len)) + L")";
            if (t == L"time") return L"DateTime";
            if (t == L"int") return L"Int32";
            if (t == L"bigint") return L"Int64";
            if (t == L"decimal") return L"Decimal(" + formatInt(std::min(prec, 38)) + L"," + formatInt(std::min(scale, 18)) + L")";
            if (t == L"varchar" || t == L"text" || t == L"blob" || t == L"json") return L"String";
            if (t == L"date") return L"Date";
            if (t == L"datetime") return L"DateTime";
            if (t == L"boolean") return L"UInt8";
            break;
        case DbFamily::StarRocks:
            if (t == L"smallint") return L"SMALLINT";
            if (t == L"float") return L"FLOAT";
            if (t == L"double") return L"DOUBLE";
            if (t == L"char") return L"CHAR(" + formatInt(std::max(1, len)) + L")";
            if (t == L"time") return L"DATETIME";
            if (t == L"int") return L"INT";
            if (t == L"bigint") return L"BIGINT";
            if (t == L"decimal") return dec(38);
            if (t == L"varchar") return L"VARCHAR(" + formatInt(len) + L")";
            if (t == L"text" || t == L"blob") return L"STRING";
            if (t == L"date") return L"DATE";
            if (t == L"datetime") return L"DATETIME";
            if (t == L"boolean") return L"BOOLEAN";
            if (t == L"json") return L"JSON";
            break;
    }
    return L"VARCHAR(" + formatInt(std::max(1, len)) + L")";
}

bool inlineColumnComments(DbFamily f) {
    return f == DbFamily::MySql || f == DbFamily::Hive || f == DbFamily::Spark ||
           f == DbFamily::ClickHouse || f == DbFamily::StarRocks || f == DbFamily::MaxCompute;
}

// Backslash-escape dialects treat "\" as an escape character inside string
// literals; a trailing "\" would swallow the closing quote.
bool backslashEscapes(DbFamily f) {
    return f == DbFamily::MySql || f == DbFamily::Hive || f == DbFamily::Spark ||
           f == DbFamily::ClickHouse || f == DbFamily::StarRocks || f == DbFamily::MaxCompute;
}

std::wstring escapeLiteral(const DbProfile& db, const std::wstring& text) {
    if (backslashEscapes(db.family)) {
        std::wstring t = replaceAll(text, L"\\", L"\\\\");
        t = replaceAll(t, L"'", L"''");
        t = replaceAll(t, L"\r\n", L"\\n");
        t = replaceAll(t, L"\r", L"\\n");
        t = replaceAll(t, L"\n", L"\\n");
        return t;
    }
    return escapeSqlString(text);
}

std::wstring sanitizeComment(const std::wstring& text) {
    std::wstring t = replaceAll(text, L"\r\n", L" ");
    t = replaceAll(t, L"\r", L" ");
    t = replaceAll(t, L"\n", L" ");
    return t;
}

bool supportsIfNotExists(const DbProfile& db) {
    return db.family != DbFamily::Oracle && db.family != DbFamily::DB2 &&
           db.family != DbFamily::SqlServer;
}

bool isRelational(const DbProfile& db) {
    return db.family == DbFamily::Oracle || db.family == DbFamily::DB2 || db.family == DbFamily::SqlServer ||
           db.family == DbFamily::MySql || db.family == DbFamily::PostgreSql;
}

std::wstring identityClause(const DbProfile& db) {
    switch (db.family) {
        case DbFamily::Oracle: return db.id == L"DM" ? L"IDENTITY(1,1)" : L"GENERATED BY DEFAULT AS IDENTITY";
        case DbFamily::DB2: return L"GENERATED BY DEFAULT AS IDENTITY";
        case DbFamily::SqlServer: return L"IDENTITY(1,1)";
        case DbFamily::MySql: return L"AUTO_INCREMENT";
        case DbFamily::PostgreSql: return L"GENERATED BY DEFAULT AS IDENTITY";
        default: return L"";
    }
}

struct DdlColumn {
    std::wstring code;
    std::wstring native;
    std::wstring comment;
    std::wstring defaultValue;
    bool notNull = false;
    bool autoInc = false;
};

struct TableDef {
    std::wstring name;
    std::wstring comment;
    std::vector<DdlColumn> columns;
    std::vector<std::wstring> primaryKey;
    bool partition = false;
    std::wstring partitionField;
    std::wstring partitionType;
    std::wstring partitionFormat;
    std::wstring partitionPath;
    std::wstring storage = L"PARQUET";
    const Region* region = nullptr;
    bool bridge = false;
};

std::wstring partitionBasePath(const Project& p, const TableDef& t) {
    std::wstring base = trim(t.partitionPath);
    if (base.empty()) {
        base = trim(p.rootPath);
        if (base.empty()) base = L"/data/warehouse";
        if (base.find(L"${") == std::wstring::npos) base += L"/${layer}/${table}";
    }
    std::wstring layer = t.region ? lower(t.region->layer) : L"data";
    base = replaceAll(base, L"${layer}", layer);
    base = replaceAll(base, L"${table}", lower(t.name));
    base = replaceAll(base, L"${schema}", lower(p.schema));
    base = replaceAll(base, L"${bizdate}", currentBizDate(t.partitionFormat));
    while (base.size() > 1 && base.back() == L'/') base.pop_back();
    return base;
}

std::wstring tablePathExample(const Project& p, const TableDef& t) {
    std::wstring base = partitionBasePath(p, t);
    if (base.empty()) return base;
    std::wstring suffix = t.partitionField + L"=" + currentBizDate(t.partitionFormat);
    if (endsWith(base, suffix)) return base;
    return base + L"/" + suffix;
}

TableDef makeEntityTable(const Project& p, const Entity& e, const Region* region) {
    TableDef t;
    t.name = e.table;
    t.comment = e.comment;
    t.region = region;
    t.partition = e.partition.enabled;
    t.partitionField = e.partition.field;
    t.partitionType = e.partition.fieldType;
    t.partitionFormat = e.partition.format;
    t.partitionPath = e.partition.path;
    t.storage = e.partition.storage;
    for (const auto& c : e.columns) {
        DdlColumn d;
        d.code = c.code;
        d.native = nativeTypeFor(entityDatabaseName(p, e), c);
        d.comment = c.comment;
        d.defaultValue = c.defaultValue;
        d.notNull = c.notNull;
        d.autoInc = c.autoInc;
        t.columns.push_back(d);
        if (c.pk) t.primaryKey.push_back(c.code);
    }
    return t;
}

std::wstring columnLine(const DbProfile& db, const TableDef& t, const DdlColumn& c, bool isPartition) {
    std::wstring line = L"  " + quoteId(db, c.code) + L" " + c.native;
    if (isPartition) return line;
    if (db.family == DbFamily::Hive || db.family == DbFamily::MaxCompute) {
        if (!c.comment.empty()) line += L" COMMENT '" + escapeLiteral(db, c.comment) + L"'";
        return line;
    }
    if (c.notNull) line += L" NOT NULL";
    if (!c.defaultValue.empty() && !c.autoInc) line += L" DEFAULT " + sanitizeComment(c.defaultValue);
    if (c.autoInc) {
        std::wstring idc = identityClause(db);
        if (!idc.empty()) line += L" " + idc;
    }
    if (inlineColumnComments(db.family) && !c.comment.empty()) {
        line += L" COMMENT '" + escapeLiteral(db, c.comment) + L"'";
    }
    (void)t;
    return line;
}

std::wstring tableCommentSql(const Project& p, const DbProfile& db, const TableDef& t, bool qualifySchema) {
    std::wstring qname = qualify(p, db, t.name, qualifySchema);
    std::wstring out;
    if (!t.comment.empty() && db.family == DbFamily::SqlServer) {
        std::wstring schema = effectiveSchema(p, db);
        if (schema.empty()) schema = L"dbo";
        out += L"EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'" + escapeLiteral(db, t.comment) +
               L"', @level0type=N'SCHEMA', @level0name=N'" + escapeLiteral(db, schema) +
               L"', @level1type=N'TABLE', @level1name=N'" + escapeLiteral(db, t.name) + L"';\r\n";
        for (const auto& c : t.columns) {
            if (c.comment.empty()) continue;
            out += L"EXEC sys.sp_addextendedproperty @name=N'MS_Description', @value=N'" + escapeLiteral(db, c.comment) +
                   L"', @level0type=N'SCHEMA', @level0name=N'" + escapeLiteral(db, schema) +
                   L"', @level1type=N'TABLE', @level1name=N'" + escapeLiteral(db, t.name) +
                   L"', @level2type=N'COLUMN', @level2name=N'" + escapeLiteral(db, c.code) + L"';\r\n";
        }
        return out;
    }
    if (!t.comment.empty()) {
        out += L"COMMENT ON TABLE " + qname + L" IS '" + escapeLiteral(db, t.comment) + L"';\r\n";
    }
    for (const auto& c : t.columns) {
        if (c.comment.empty()) continue;
        out += L"COMMENT ON COLUMN " + qname + L"." + quoteId(db, c.code) + L" IS '" +
               escapeLiteral(db, c.comment) + L"';\r\n";
    }
    return out;
}

std::wstring renderCreateTable(const Project& p, const DbProfile& db, const TableDef& t, const DdlOptions& opt) {
    std::wstring out;
    std::wstring qname = qualify(p, db, t.name, opt.qualifySchema);
    std::wstring qnameRaw = qname;

    if (opt.includeDrop) {
        switch (db.family) {
            case DbFamily::Oracle:
                out += L"DROP TABLE " + qnameRaw + L" CASCADE CONSTRAINTS PURGE;\r\n\r\n";
                break;
            case DbFamily::DB2:
                out += L"DROP TABLE " + qnameRaw + L";\r\n\r\n";
                break;
            case DbFamily::SqlServer:
                out += L"IF OBJECT_ID(N'" + replaceAll(qnameRaw, L"'", L"''") +
                       L"', N'U') IS NOT NULL DROP TABLE " + qnameRaw + L";\r\n\r\n";
                break;
            default:
                out += L"DROP TABLE IF EXISTS " + qnameRaw + L";\r\n\r\n";
                break;
        }
    }

    std::vector<DdlColumn> cols = t.columns;
    std::wstring partitionType = t.partitionType.empty() ? L"STRING" : t.partitionType;
    if (t.partition && opt.includePartition) {
        if (db.family == DbFamily::Hive || db.family == DbFamily::MaxCompute) {
            auto it = std::remove_if(cols.begin(), cols.end(), [&](const DdlColumn& c) {
                return lower(c.code) == lower(t.partitionField);
            });
            cols.erase(it, cols.end());
        } else if (db.family == DbFamily::Spark) {
            bool found = false;
            for (const auto& c : cols) if (lower(c.code) == lower(t.partitionField)) found = true;
            if (!found) {
                DdlColumn pc;
                pc.code = t.partitionField;
                pc.native = partitionType;
                pc.comment = L"分区字段";
                cols.push_back(pc);
            }
        }
    }

    out += L"CREATE ";
    if (t.partition && db.family == DbFamily::Hive) out += L"EXTERNAL ";
    out += L"TABLE ";
    if (supportsIfNotExists(db)) out += L"IF NOT EXISTS ";
    out += qname + L" (\r\n";

    std::vector<std::wstring> lines;
    for (const auto& c : cols) lines.push_back(columnLine(db, t, c, false));

    if (!t.primaryKey.empty() && isRelational(db)) {
        std::vector<std::wstring> pkQuoted;
        for (const auto& k : t.primaryKey) pkQuoted.push_back(quoteId(db, k));
        std::wstring pkList = join(pkQuoted, L", ");
        if (db.family == DbFamily::MySql) {
            lines.push_back(L"  PRIMARY KEY (" + pkList + L")");
        } else {
            lines.push_back(L"  CONSTRAINT " + quoteId(db, safeConstraint(L"pk_" + t.name)) +
                            L" PRIMARY KEY (" + pkList + L")");
        }
    }

    for (size_t i = 0; i < lines.size(); ++i) {
        out += lines[i];
        if (i + 1 < lines.size()) out += L",";
        out += L"\r\n";
    }
    out += L")";

    if (db.family == DbFamily::Hive) {
        if (!t.comment.empty()) out += L"\r\nCOMMENT '" + escapeLiteral(db, t.comment) + L"'";
        if (t.partition && opt.includePartition) {
            out += L"\r\nPARTITIONED BY (" + quoteId(db, t.partitionField) + L" " + partitionType;
            out += L" COMMENT '分区字段')";
        }
        if (t.partition && opt.includePartition) {
            if (upper(t.storage) == L"TEXTFILE") {
                out += L"\r\nROW FORMAT DELIMITED FIELDS TERMINATED BY '\\t'";
            }
            out += L"\r\nSTORED AS " + (t.storage.empty() ? L"PARQUET" : upper(t.storage));
            out += L"\r\nLOCATION '" + escapeLiteral(db, partitionBasePath(p, t)) + L"'";
        } else if (upper(t.storage) == L"TEXTFILE") {
            out += L"\r\nROW FORMAT DELIMITED FIELDS TERMINATED BY '\\t'";
            out += L"\r\nSTORED AS TEXTFILE";
        }
        out += L";\r\n";
    } else if (db.family == DbFamily::Spark) {
        out += L"\r\nUSING " + (t.storage.empty() ? L"PARQUET" : upper(t.storage));
        if (t.partition && opt.includePartition) {
            out += L"\r\nPARTITIONED BY (" + quoteId(db, t.partitionField) + L")";
            out += L"\r\nLOCATION '" + escapeLiteral(db, partitionBasePath(p, t)) + L"'";
        }
        if (!t.comment.empty()) out += L"\r\nCOMMENT '" + escapeLiteral(db, t.comment) + L"'";
        out += L";\r\n";
    } else if (db.family == DbFamily::MaxCompute) {
        if (!t.comment.empty()) out += L"\r\nCOMMENT '" + escapeLiteral(db, t.comment) + L"'";
        if (t.partition && opt.includePartition) {
            out += L"\r\nPARTITIONED BY (" + quoteId(db, t.partitionField) + L" " + partitionType + L")";
        }
        out += L"\r\nSTORED AS ALIORC;\r\n";
    } else if (db.family == DbFamily::ClickHouse) {
        std::wstring order = t.primaryKey.empty() && !t.columns.empty() ? t.columns.front().code : L"";
        if (!t.primaryKey.empty()) {
            std::vector<std::wstring> pks;
            for (const auto& k : t.primaryKey) pks.push_back(quoteId(db, k));
            order = join(pks, L", ");
        }
        out += L"\r\nENGINE = MergeTree()";
        bool hasPartField = false;
        for (const auto& c : t.columns) if (lower(c.code) == lower(t.partitionField)) hasPartField = true;
        if (t.partition && opt.includePartition && hasPartField) {
            out += L"\r\nPARTITION BY " + quoteId(db, t.partitionField);
        }
        if (!order.empty()) out += L"\r\nORDER BY (" + order + L")";
        if (!t.comment.empty()) out += L"\r\nCOMMENT '" + escapeLiteral(db, t.comment) + L"'";
        out += L";\r\n";
    } else if (db.family == DbFamily::StarRocks) {
        out += L"\r\nENGINE=OLAP";
        if (!t.comment.empty()) out += L"\r\nCOMMENT='" + escapeLiteral(db, t.comment) + L"'";
        if (!t.primaryKey.empty()) {
            out += L"\r\nDISTRIBUTED BY HASH(" + quoteId(db, t.primaryKey.front()) + L") BUCKETS 8";
        }
        out += L";\r\n";
    } else if (db.family == DbFamily::MySql) {
        if (db.id == L"GBase") out += L"\r\nENGINE=EXPRESS DEFAULT CHARSET=utf8mb4";
        else out += L"\r\nENGINE=InnoDB DEFAULT CHARSET=utf8mb4";
        if (!t.comment.empty()) out += L" COMMENT='" + escapeLiteral(db, t.comment) + L"'";
        out += L";\r\n";
    } else {
        out += L";\r\n";
    }

    if (!inlineColumnComments(db.family) && opt.includeComments) {
        std::wstring comments = tableCommentSql(p, db, t, opt.qualifySchema);
        if (!comments.empty()) out += L"\r\n" + comments;
    }

    if (t.partition && opt.includePartition) {
        if (db.family == DbFamily::Hive) {
            std::wstring base = partitionBasePath(p, t);
            std::wstring example = tablePathExample(p, t);
            out += L"\r\n-- " + tr(L"分区路径") + L": " + sanitizeComment(example) + L"\r\n";
            out += L"ALTER TABLE " + qname + L" ADD IF NOT EXISTS PARTITION (" +
                   quoteId(db, t.partitionField) + L"='" + escapeLiteral(db, currentBizDate(t.partitionFormat)) + L"')\r\n";
            out += L"  LOCATION '" + escapeLiteral(db, example) + L"';\r\n";
            (void)base;
        } else if (db.family == DbFamily::Spark) {
            out += L"\r\n-- " + tr(L"分区路径") + L": " + sanitizeComment(tablePathExample(p, t)) + L"\r\n";
        } else if (db.family == DbFamily::MaxCompute) {
            out += L"\r\nALTER TABLE " + qname + L" ADD IF NOT EXISTS PARTITION (" +
                   quoteId(db, t.partitionField) + L"='" + escapeLiteral(db, currentBizDate(t.partitionFormat)) + L"');\r\n";
        } else if (db.family == DbFamily::ClickHouse) {
            out += L"\r\n-- " + tr(L"数据目录由 storage_policy 管理，建议基路径") + L": " + partitionBasePath(p, t) + L"\r\n";
        } else {
            out += L"\r\n-- " + tr(L"分区字段") + L": " + t.partitionField + tr(L"，建议基路径") + L": " + partitionBasePath(p, t) + L"\r\n";
        }
    }
    return out;
}

std::wstring fkStatement(const Project& p, const DbProfile& db, const std::wstring& childTable,
                         const std::vector<std::wstring>& childCols, const std::wstring& parentTable,
                         const std::vector<std::wstring>& parentCols, const std::wstring& name, bool qualifySchema) {
    std::wstring cq = qualify(p, db, childTable, qualifySchema);
    std::wstring pq = qualify(p, db, parentTable, qualifySchema);
    std::vector<std::wstring> cc, pc;
    for (auto& c : childCols) cc.push_back(quoteId(db, c));
    for (auto& c : parentCols) pc.push_back(quoteId(db, c));
    return L"ALTER TABLE " + cq + L" ADD CONSTRAINT " + quoteId(db, safeConstraint(name)) +
           L" FOREIGN KEY (" + join(cc, L", ") + L") REFERENCES " + pq + L" (" + join(pc, L", ") + L");\r\n";
}

bool supportsExplicitIndexes(const DbProfile& db) {
    return db.family == DbFamily::Oracle || db.family == DbFamily::DB2 ||
           db.family == DbFamily::SqlServer || db.family == DbFamily::MySql ||
           db.family == DbFamily::PostgreSql;
}

std::wstring renderIndexes(const Project& p, const DbProfile& db, const Entity& e, bool qualifySchema) {
    if (!supportsExplicitIndexes(db) || e.indexes.empty()) return L"";
    std::wstring out;
    std::wstring table = qualify(p, db, e.table, qualifySchema);
    for (const auto& idx : e.indexes) {
        if (idx.columns.empty()) continue;
        std::vector<std::wstring> cols;
        for (const auto& code : idx.columns) cols.push_back(quoteId(db, code));
        out += L"CREATE " + std::wstring(idx.unique ? L"UNIQUE " : L"") + L"INDEX " +
               quoteId(db, idx.name) + L" ON " + table + L" (" + join(cols, L", ") + L");\r\n";
    }
    return out;
}

std::wstring bridgeName(const Entity& a, const Entity& b, const std::vector<std::wstring>& used) {
    std::wstring name = lower(a.table) + L"_" + lower(b.table) + L"_rel";
    if (name.size() > 100) name = name.substr(0, 100);
    return makeUnique(name, used);
}

} // namespace

const std::vector<DbProfile>& dbProfiles() { return kProfiles; }

const DbProfile* findDbProfile(const std::wstring& id) {
    for (const auto& p : kProfiles) {
        if (p.id == id || lower(p.id) == lower(id)) return &p;
    }
    return nullptr;
}

std::wstring dbDisplayName(const std::wstring& id) {
    const DbProfile* p = findDbProfile(id);
    return p ? p->name : id;
}

std::wstring dbCategory(const std::wstring& id) {
    const DbProfile* p = findDbProfile(id);
    return p ? p->category : L"";
}

bool isWarehouseDb(const std::wstring& id) {
    const DbProfile* p = findDbProfile(id);
    return p && p->warehouse;
}

std::wstring nativeTypeFor(const std::wstring& database, const Column& column) {
    const DbProfile* db = findDbProfile(database);
    if (!db) db = findDbProfile(L"PostgreSQL");
    return formatNativeForDb(*db, column);
}

std::wstring generateDdl(const Project& p, const std::wstring& database, const DdlOptions& options,
                         std::wstring* error) {
    const DbProfile* db = findDbProfile(database);
    if (!db) {
        if (error) *error = L"未知数据库类型：" + database;
        return L"";
    }
    if (p.entities.empty()) {
        if (error) *error = L"模型中还没有数据实体。";
        return L"";
    }

    std::wstring out;
    // Generated metadata comments follow the UI language; entity/region names
    // stay verbatim (only the labels are translated).
    const std::wstring colon = tr(L"：");
    out += L"-- ==================================================\r\n";
    out += L"-- " + tr(L"模型") + colon + sanitizeComment(p.name) + L"    " +
           tr(L"作者") + colon + sanitizeComment(p.author.empty() ? L"-" : p.author) + L"\r\n";
    out += L"-- " + tr(L"目标数据库") + colon + db->name + L"    Schema" + colon +
           effectiveSchema(p, *db) + L"\r\n";
    out += L"-- ==================================================\r\n\r\n";

    auto firstPk = [&](const Entity& e) -> const Column* {
        for (const auto& c : e.columns) if (c.pk) return &c;
        return e.columns.empty() ? nullptr : &e.columns.front();
    };

    auto renderEntity = [&](const Entity& e, const Region* region) {
        TableDef t = makeEntityTable(p, e, region);
        out += renderCreateTable(p, *db, t, options);
        out += renderIndexes(p, *db, e, options.qualifySchema);
    };

    auto regionOf = [&](const Entity& e) -> const Region* {
        return findRegion(p, e.regionId);
    };

    // Entities grouped by their region, preserving region order.
    std::set<std::wstring> grouped;
    for (const auto& r : p.regions) {
        bool any = false;
        for (const auto& e : p.entities) {
            if (e.regionId != r.id) continue;
            if (!any) {
                out += L"-- " + tr(L"区域") + colon + sanitizeComment(r.name) + tr(L"（") +
                       sanitizeComment(r.layer) + tr(L"）") + L"\r\n";
                any = true;
            }
            renderEntity(e, &r);
            grouped.insert(e.id);
        }
        if (any) out += L"\r\n";
    }
    bool anyOrphan = false;
    for (const auto& e : p.entities) {
        if (grouped.count(e.id)) continue;
        if (!anyOrphan) {
            out += L"-- " + tr(L"区域") + colon + tr(L"未分组") + L"\r\n";
            anyOrphan = true;
        }
        renderEntity(e, regionOf(e));
    }
    if (anyOrphan) out += L"\r\n";

    // Foreign keys (relational targets only, skipped for the many side of M:N).
    if (options.includeFk && isRelational(*db)) {
        bool anyFk = false;
        for (const auto& rel : p.relations) {
            if (!rel.generateFk) continue;
            const Entity* src = findEntity(p, rel.sourceId);
            const Entity* dst = findEntity(p, rel.targetId);
            if (!src || !dst) continue;
            if (rel.cardinality == Cardinality::ManyToMany) continue;
            std::vector<std::wstring> parentCols, childCols;
            for (const auto& c : src->columns) if (c.pk) parentCols.push_back(c.code);
            for (const auto& c : dst->columns) if (c.pk) childCols.push_back(c.code);
            if (parentCols.empty() || childCols.empty()) continue;
            if (!anyFk) {
                out += L"-- ------------------------------------------------------------------\r\n";
                anyFk = true;
            }
            out += fkStatement(p, *db, dst->table, childCols, src->table, parentCols,
                               L"fk_" + dst->table + L"_" + src->table, options.qualifySchema);
        }
        if (anyFk) out += L"\r\n";
    }

    // N:M bridge tables.
    if (options.includeBridge) {
        std::vector<std::wstring> usedNames;
        for (const auto& e : p.entities) usedNames.push_back(e.table);
        bool anyBridge = false;
        for (const auto& rel : p.relations) {
            if (rel.cardinality != Cardinality::ManyToMany) continue;
            const Entity* a = findEntity(p, rel.sourceId);
            const Entity* b = findEntity(p, rel.targetId);
            if (!a || !b || a->columns.empty() || b->columns.empty()) continue;
            const Column* pa = firstPk(*a);
            const Column* pb = firstPk(*b);
            if (!pa || !pb) continue;
            TableDef bridge;
            bridge.bridge = true;
            bridge.name = bridgeName(*a, *b, usedNames);
            usedNames.push_back(bridge.name);
            bridge.comment = L"N:M 关系桥接表：" + a->name + L" ↔ " + b->name;
            bridge.region = regionOf(*a);
            DdlColumn ca;
            ca.code = lower(a->table) + L"_id";
            ca.native = pa->nativeType.empty() ? nativeTypeFor(entityDatabaseName(p, *a), *pa) : pa->nativeType;
            ca.comment = a->name + L" 主键";
            ca.notNull = true;
            DdlColumn cb;
            cb.code = lower(b->table) + L"_id";
            cb.native = pb->nativeType.empty() ? nativeTypeFor(entityDatabaseName(p, *b), *pb) : pb->nativeType;
            cb.comment = b->name + L" 主键";
            cb.notNull = true;
            bridge.columns.push_back(ca);
            bridge.columns.push_back(cb);
            bridge.primaryKey = { ca.code, cb.code };
            if (!anyBridge) {
                out += L"-- " + tr(L"N:M 桥接表") + L"\r\n";
                anyBridge = true;
            }
            out += renderCreateTable(p, *db, bridge, options);
            if (options.includeFk && isRelational(*db)) {
                out += fkStatement(p, *db, bridge.name, { ca.code }, a->table, { pa->code },
                                   L"fk_" + bridge.name + L"_" + a->table, options.qualifySchema);
                out += fkStatement(p, *db, bridge.name, { cb.code }, b->table, { pb->code },
                                   L"fk_" + bridge.name + L"_" + b->table, options.qualifySchema);
            }
        }
        if (anyBridge) out += L"\r\n";
    }

    out += L"-- " + tr(L"脚本结束") + L"\r\n";
    return out;
}

} // namespace dm
