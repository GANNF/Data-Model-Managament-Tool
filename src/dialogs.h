#pragma once

#include "model.h"
#include "ui.h"
#include <string>
#include <vector>

namespace dm {

class App;

bool editEntityDialog(App* app, const Entity& initial, bool isNew, Entity& out,
                      std::vector<WordRoot>* newRoots = nullptr, const std::wstring& focusColumnId = L"");
bool editEntityIndexesDialog(App* app, const std::wstring& table, const std::vector<Column>& columns,
                             const std::vector<IndexDef>& initial, std::vector<IndexDef>& out,
                             HWND owner = nullptr);
bool quickEditFieldDialog(App* app, const std::wstring& entityId, const std::wstring& columnId, Column& out);
bool editRelationDialog(App* app, const Relation& initial, Relation& out);
bool editRegionDialog(App* app, const Region& initial, bool isNew, Region& out);
bool editWordRootsDialog(App* app, const std::vector<WordRoot>& initial, std::vector<WordRoot>& out);
bool editSettingsDialog(App* app, const Project& initial, Project& out);
bool editDdlDialog(App* app, std::wstring& databaseInOut);
bool chooseEntityBackgroundColor(App* app, const std::wstring& initial, std::wstring& out);
bool chooseEntityFontColor(App* app, const std::wstring& initial, std::wstring& out);
bool chooseColorPalette(App* app, const std::wstring& initial, bool fontMode, std::wstring& out, HWND owner = nullptr);
bool confirmDialog(App* app, const std::wstring& title, const std::wstring& message,
                   const std::wstring& okLabel = L"确定", bool danger = false);
void alertDialog(App* app, const std::wstring& title, const std::wstring& message);
int unsavedDialog(App* app);
void aboutDialog(App* app);
void guideDialog(App* app);
void changeLogDialog(App* app);

} // namespace dm
