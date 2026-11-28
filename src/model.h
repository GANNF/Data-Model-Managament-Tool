#pragma once

#include "json.h"
#include <string>
#include <vector>
#include <array>

namespace dm {

enum class ModelLevel { Concept, Logical, Physical };

enum class Cardinality { OneToOne, OneToMany, ManyToMany };

struct Column {
    std::wstring id;
    std::wstring name;       // logical / Chinese name
    std::wstring code;       // physical column name
    std::wstring logicalType = L"varchar";
    int length = 128;
    int precision = 18;
    int scale = 2;
    bool pk = false;
    bool notNull = false;
    bool autoInc = false;
    std::wstring defaultValue;
    std::wstring comment;
    std::wstring nativeType; // optional physical override
    std::wstring color;      // optional field text color #RRGGBB
};

struct Partition {
    bool enabled = false;
    std::wstring field = L"dt";
    std::wstring fieldType = L"STRING";
    std::wstring format = L"yyyyMMdd";
    std::wstring path = L"/data/warehouse/${layer}/${table}";
    std::wstring storage = L"PARQUET";
};

struct IndexDef {
    std::wstring id;
    std::wstring name;
    std::vector<std::wstring> columns;
    bool unique = false;
    bool primary = false;
};

struct Entity {
    std::wstring id;
    std::wstring regionId;
    std::wstring name;
    std::wstring table;
    std::wstring comment;
    std::wstring database;  // optional per-entity database override
    std::wstring cardColor; // #RRGGBB, empty = default surface
    std::wstring fontColor; // #RRGGBB, empty = default text
    int x = 0;
    int y = 0;
    std::vector<Column> columns;
    Partition partition;
    std::vector<IndexDef> indexes;
};

struct Relation {
    std::wstring id;
    std::wstring name;
    std::wstring sourceId; // one side
    std::wstring targetId; // many side / FK table
    Cardinality cardinality = Cardinality::OneToMany;
    bool generateFk = true;
};

struct Region {
    std::wstring id;
    std::wstring name;
    std::wstring layer; // ODS, DWD, DWS, ADS, DIM, CUSTOM
    std::wstring color; // #RRGGBB
    double zoom = 1.0;
};

struct WordRoot {
    std::wstring id;
    std::wstring term;
    std::wstring abbr;
    std::wstring category;
    std::wstring description;
};

struct ChangeLogEntry {
    std::wstring time;
    std::wstring user;
    std::wstring host;
    std::wstring message;
};

struct Project {
    std::wstring name = L"未命名模型";
    std::wstring description = L"";
    std::wstring database = L"Hive";
    std::vector<std::wstring> databases;
    std::wstring schema = L"dw";
    std::wstring author = L"";
    std::wstring rootPath = L"/data/warehouse";
    ModelLevel level = ModelLevel::Physical;
    std::vector<Region> regions;
    std::vector<Entity> entities;
    std::vector<Relation> relations;
    std::vector<WordRoot> roots;
    std::vector<ChangeLogEntry> changeLog;
};

struct TypeOption {
    std::wstring id;
    std::wstring label;
    std::wstring hint;
};

struct RegionPalette {
    const wchar_t* layer;
    const wchar_t* name;
    const wchar_t* color;
};

const std::vector<TypeOption>& typeOptions();
// Types offered for a specific database/dialect (falls back to all types when
// the database is unknown).
std::vector<TypeOption> typeOptionsForDatabase(const std::wstring& database);
std::wstring typeLabel(const std::wstring& id);
bool isValidType(const std::wstring& id);
const std::vector<RegionPalette>& regionPalette();
const std::vector<WordRoot>& defaultWordRoots();
std::vector<Region> defaultRegions();
Project createBlankProject();
Project createDemoProject();

std::wstring levelId(ModelLevel level);
std::wstring levelLabel(ModelLevel level);
ModelLevel parseLevel(const std::wstring& id);
std::wstring cardinalityId(Cardinality c);
std::wstring cardinalityShort(Cardinality c);
Cardinality parseCardinality(const std::wstring& id);

Region* findRegion(Project& p, const std::wstring& id);
const Region* findRegion(const Project& p, const std::wstring& id);
Entity* findEntity(Project& p, const std::wstring& id);
const Entity* findEntity(const Project& p, const std::wstring& id);
Relation* findRelation(Project& p, const std::wstring& id);
const Relation* findRelation(const Project& p, const std::wstring& id);
Column* findColumn(Entity& e, const std::wstring& id);
const Column* findColumn(const Entity& e, const std::wstring& id);
int entityCountInRegion(const Project& p, const std::wstring& regionId);
int relationCountForEntity(const Project& p, const std::wstring& entityId);
int relationCountForRegion(const Project& p, const std::wstring& regionId);
std::wstring relationDisplayName(const Project& p, const Relation& r);

std::wstring generateCode(const std::wstring& text, const std::vector<WordRoot>& roots, int* unresolved = nullptr);
std::vector<std::wstring> unknownRootSegments(const std::wstring& text, const std::vector<WordRoot>& roots);
std::wstring suggestTableName(const std::wstring& entityName, const Region* region, const std::vector<WordRoot>& roots, int* unresolved = nullptr);
std::wstring makeUnique(const std::wstring& base, const std::vector<std::wstring>& existing);

void normalizeProject(Project& p);
json::Value projectToJson(const Project& p);
bool projectFromJson(const json::Value& value, Project& out, std::wstring* error);
std::string serializeProject(const Project& p);
bool deserializeProject(const std::string& text, Project& out, std::wstring* error);
bool saveProjectFile(const std::wstring& path, const Project& p, std::wstring* error);
bool loadProjectFile(const std::wstring& path, Project& out, std::wstring* error);

// Helpers for rendering and DDL.
std::wstring columnCardType(const Column& c);
std::wstring modelDefaultDatabase(const Project& p);
std::wstring entityDatabaseName(const Project& p, const Entity& e);
int primaryKeyCount(const Entity& e);

} // namespace dm
