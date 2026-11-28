#pragma once

#include "model.h"
#include <string>
#include <vector>

namespace dm {

enum class DbFamily {
    Oracle,
    DB2,
    SqlServer,
    MySql,
    PostgreSql,
    Hive,
    Spark,
    ClickHouse,
    StarRocks,
    MaxCompute
};

struct DbProfile {
    std::wstring id;
    std::wstring name;
    std::wstring category;
    std::wstring vendor;
    DbFamily family;
    std::wstring quoteOpen;
    std::wstring quoteClose;
    std::wstring defaultSchema;
    bool warehouse;
};

struct DdlOptions {
    bool includeDrop = false;
    bool includeComments = true;
    bool includeFk = true;
    bool includePartition = true;
    bool includeBridge = true;
    bool qualifySchema = true;
};

const std::vector<DbProfile>& dbProfiles();
const DbProfile* findDbProfile(const std::wstring& id);
std::wstring dbDisplayName(const std::wstring& id);
std::wstring dbCategory(const std::wstring& id);
bool isWarehouseDb(const std::wstring& id);

std::wstring nativeTypeFor(const std::wstring& database, const Column& column);
std::wstring generateDdl(const Project& p, const std::wstring& database, const DdlOptions& options,
                         std::wstring* error = nullptr);

} // namespace dm
