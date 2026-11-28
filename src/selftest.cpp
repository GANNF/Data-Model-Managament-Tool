#include "selftest.h"
#include "model.h"
#include "ddl.h"
#include "excel.h"
#include "report.h"
#include "util.h"

#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>
#include <sstream>
#include <fstream>

namespace dm {

namespace {

bool ensureDir(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    if (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) return true;
    return CreateDirectoryW(path.c_str(), nullptr) != 0;
}

std::wstring cwd() {
    wchar_t buf[2048] = {};
    GetCurrentDirectoryW(2048, buf);
    return buf;
}

struct TestReport {
    std::vector<std::wstring> lines;
    int pass = 0;
    int fail = 0;
    void check(bool ok, const std::wstring& name, const std::wstring& detail = L"") {
        if (ok) {
            ++pass;
            lines.push_back(L"[PASS] " + name);
        } else {
            ++fail;
            lines.push_back(L"[FAIL] " + name + (detail.empty() ? L"" : L" — " + detail));
        }
    }
};

} // namespace

int runSelfTest() {
    std::wstring base = cwd() + L"\\selftest-output";
    ensureDir(base);
    ensureDir(base + L"\\ddl");
    TestReport rep;
    rep.lines.push_back(L"Data Model Management Tool 1.0 · 自检报告");
    rep.lines.push_back(L"生成时间: " + nowLocalString());
    rep.lines.push_back(L"工作目录: " + cwd());
    rep.lines.push_back(L"");

    Project demo = createDemoProject();
    normalizeProject(demo);
    rep.check(demo.regions.size() == 4, L"示例模型包含 4 个区域");
    rep.check(demo.entities.size() == 9, L"示例模型包含 9 个实体");
    rep.check(demo.relations.size() == 6, L"示例模型包含 6 条关系");
    rep.check(demo.roots.size() >= 30, L"内置词根数量不少于 30");

    std::wstring err;
    std::wstring dmrPath = base + L"\\retail_demo.dmt";
    rep.check(saveProjectFile(dmrPath, demo, &err), L"保存 .dmt 单文件模型", err);
    Project loaded;
    rep.check(loadProjectFile(dmrPath, loaded, &err), L"加载 .dmt 单文件模型", err);
    rep.check(loaded.entities.size() == demo.entities.size(), L"实体数量往返一致");
    rep.check(loaded.relations.size() == demo.relations.size(), L"关系数量往返一致");
    rep.check(loaded.roots.size() == demo.roots.size(), L"词根数量往返一致");
    const Entity* loadedSummary = nullptr;
    for (const auto& e : loaded.entities) if (e.id == L"e_dws_customer") loadedSummary = &e;
    rep.check(loadedSummary && loadedSummary->partition.enabled, L"分区设置往返保留");
    rep.check(loadedSummary && loadedSummary->partition.path.find(L"${layer}") != std::wstring::npos,
              L"分区路径模板往返保留");

    std::string raw;
    readFileBytes(dmrPath, raw, nullptr);
    rep.check(raw.size() > 40 && raw.rfind("DMRAES1", 0) == 0, L".dmt 使用 AES 加密容器");
    rep.check(raw.find("Data Model Management Tool DMT") == std::string::npos && raw.find("\"entities\"") == std::string::npos,
              L".dmt 明文内容不可见");
    uint64_t savedStamp = 0;
    if (raw.size() >= 16) {
        for (int i = 0; i < 8; ++i) savedStamp |= (uint64_t)(unsigned char)raw[8 + i] << (i * 8);
    }
    rep.check(savedStamp > 0, L".dmt 文件头包含保存时间");

    std::wstring xlsxPath = base + L"\\model_roundtrip.xlsx";
    rep.check(exportModelXlsx(xlsxPath, demo, &err), L"导出 Excel 工作簿 (.xlsx)", err);
    Project excelLoaded;
    rep.check(importModelXlsx(xlsxPath, excelLoaded, &err), L"导入 Excel 工作簿 (.xlsx)", err);
    size_t demoColumns = 0, excelColumns = 0;
    for (const auto& e : demo.entities) demoColumns += e.columns.size();
    for (const auto& e : excelLoaded.entities) excelColumns += e.columns.size();
    rep.check(excelLoaded.regions.size() == demo.regions.size() &&
              excelLoaded.entities.size() == demo.entities.size() &&
              excelLoaded.relations.size() == demo.relations.size() &&
              demoColumns == excelColumns &&
              excelLoaded.name == demo.name && excelLoaded.database == demo.database,
              L"Excel 区域、实体、字段、关系、模型设置往返一致");

    std::wstring pdfPath = base + L"\\model_report.pdf";
    rep.check(exportModelReportPdf(pdfPath, demo, &err), L"导出模型报告 PDF", err);
    std::string pdfBytes;
    readFileBytes(pdfPath, pdfBytes, nullptr);
    rep.check(pdfBytes.size() > 2000 && pdfBytes.rfind("%PDF-", 0) == 0, L"PDF 报告包含有效文件头与内容");

    int unresolved = 0;
    std::wstring code = generateCode(L"客户订单金额", demo.roots, &unresolved);
    rep.check(code == L"CUST_ORDER_AMT" && unresolved == 0, L"词根生成：客户订单金额 → CUST_ORDER_AMT",
              L"实际: " + code);

    Project special = demo;
    Entity q;
    q.id = L"e_quote_test";
    q.regionId = special.regions.front().id;
    q.name = L"特殊\"实体";
    q.table = L"t_special_quote";
    q.comment = L"O'Reilly \"quoted\"\n第二行";
    q.x = 0;
    q.y = 0;
    Column qc;
    qc.id = L"c_quote_test";
    qc.name = L"金额'字段";
    qc.code = L"amount";
    qc.logicalType = L"decimal";
    qc.comment = L"it's a 'test'";
    q.columns.push_back(qc);
    special.entities.push_back(q);
    std::wstring specialPath = base + L"\\special_chars.dmt";
    rep.check(saveProjectFile(specialPath, special, &err), L"特殊字符模型保存", err);
    Project specialLoaded;
    rep.check(loadProjectFile(specialPath, specialLoaded, &err), L"特殊字符模型加载", err);
    const Entity* se = findEntity(specialLoaded, L"e_quote_test");
    rep.check(se && se->comment == q.comment, L"引号与换行内容往返一致");

    DdlOptions opt;
    opt.includeDrop = true;
    opt.includeComments = true;
    opt.includeFk = true;
    opt.includePartition = true;
    opt.includeBridge = true;
    opt.qualifySchema = true;
    for (const auto& db : dbProfiles()) {
        Project forDb = loaded;
        forDb.database = db.id;
        forDb.databases = { db.id };
        std::wstring sql = generateDdl(forDb, db.id, opt, &err);
        bool ok = !sql.empty() && sql.find(L"CREATE") != std::wstring::npos && err.empty();
        rep.check(ok, L"DDL 生成 · " + db.name, err);
        if (!sql.empty()) {
            std::wstring path = base + L"\\ddl\\" + db.id + L".sql";
            writeFileBytesAtomic(path, wideToUtf8(sql), nullptr);
        }
        if (db.id == L"Hive") {
            rep.check(sql.find(L"LOCATION '/data/warehouse/") != std::wstring::npos, L"Hive 生成 LOCATION 分区路径");
            rep.check(sql.find(L"PARTITIONED BY (dt STRING") != std::wstring::npos, L"Hive 生成分区字段");
            rep.check(sql.find(L"ALTER TABLE dw.dws_customer_sales ADD IF NOT EXISTS PARTITION") != std::wstring::npos,
                      L"Hive 生成分区挂载语句");
        } else if (db.id == L"Spark") {
            rep.check(sql.find(L"USING PARQUET") != std::wstring::npos, L"Spark 生成 USING PARQUET");
            rep.check(sql.find(L"PARTITIONED BY (dt)") != std::wstring::npos, L"Spark 生成分区子句");
        } else if (db.id == L"Oracle") {
            rep.check(sql.find(L"VARCHAR2(") != std::wstring::npos, L"Oracle 使用 VARCHAR2");
            rep.check(sql.find(L"COMMENT ON TABLE") != std::wstring::npos, L"Oracle 生成注释语句");
        } else if (db.id == L"SQLServer") {
            rep.check(sql.find(L"NVARCHAR(") != std::wstring::npos, L"SQL Server 使用 NVARCHAR");
            rep.check(sql.find(L"sp_addextendedproperty") != std::wstring::npos, L"SQL Server 生成扩展属性注释");
        } else if (db.id == L"MySQL") {
            rep.check(sql.find(L"ENGINE=InnoDB") != std::wstring::npos, L"MySQL 生成 InnoDB 表选项");
            rep.check(sql.find(L"FOREIGN KEY") != std::wstring::npos, L"MySQL 生成外键");
            rep.check(sql.find(L"_rel") != std::wstring::npos, L"MySQL 生成多对多中间表");
        } else if (db.id == L"PostgreSQL") {
            rep.check(sql.find(L"NUMERIC(") != std::wstring::npos, L"PostgreSQL 使用 NUMERIC");
        } else if (db.id == L"DM") {
            rep.check(sql.find(L"VARCHAR2(") != std::wstring::npos, L"达梦使用 VARCHAR2");
        } else if (db.id == L"GaussDB") {
            rep.check(sql.find(L"COMMENT ON") != std::wstring::npos, L"高斯生成 COMMENT ON");
        }
    }

    DdlOptions noOpt;
    noOpt.includeDrop = false;
    noOpt.includeComments = false;
    noOpt.includeFk = false;
    noOpt.includePartition = false;
    noOpt.includeBridge = false;
    noOpt.qualifySchema = false;
    Project mysqlProject = loaded;
    mysqlProject.database = L"MySQL";
    mysqlProject.databases = { L"MySQL" };
    std::wstring lean = generateDdl(mysqlProject, L"MySQL", noOpt, &err);
    rep.check(!lean.empty() && lean.find(L"DROP TABLE") == std::wstring::npos &&
              lean.find(L"FOREIGN KEY") == std::wstring::npos, L"DDL 选项可关闭 DROP/外键");

    rep.lines.push_back(L"");
    rep.lines.push_back(L"总计: " + formatInt(rep.pass) + L" 通过, " + formatInt(rep.fail) + L" 失败");
    std::wstring reportPath = base + L"\\selftest-report.txt";
    std::wstring report;
    for (const auto& line : rep.lines) report += line + L"\r\n";
    writeFileBytesAtomic(reportPath, wideToUtf8(report), nullptr);
    return rep.fail == 0 ? 0 : 1;
}

} // namespace dm
