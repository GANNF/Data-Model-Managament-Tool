#include "app.h"
#include "dialogs.h"
#include "excel.h"
#include "lang.h"
#include "layout.h"
#include "report.h"
#include "theme.h"
#include "util.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <windowsx.h>

namespace dm {

using namespace layout;

namespace {

int pngEncoderClsidForAction(CLSID* clsid) {
    UINT num = 0, size = 0;
    Gdiplus::GetImageEncodersSize(&num, &size);
    if (size == 0) return -1;
    std::vector<BYTE> buffer(size);
    auto* codecs = (Gdiplus::ImageCodecInfo*)buffer.data();
    Gdiplus::GetImageEncoders(num, size, codecs);
    for (UINT i = 0; i < num; ++i) {
        if (wcscmp(codecs[i].MimeType, L"image/png") == 0) {
            *clsid = codecs[i].Clsid;
            return (int)i;
        }
    }
    return -1;
}

std::wstring colorName(const std::wstring& hex) {
    if (hex.empty()) return L"自动";
    std::wstring h = lower(hex);
    if (h == L"#ff0000" || h == L"#e53935") return L"红色";
    if (h == L"#ff8000" || h == L"#fb8c00") return L"橙色";
    if (h == L"#ffff00" || h == L"#fdd835") return L"黄色";
    if (h == L"#00ff00" || h == L"#43a047") return L"绿色";
    if (h == L"#0000ff" || h == L"#1e88e5" || h == L"#1976d2") return L"蓝色";
    if (h == L"#4b0082" || h == L"#3949ab" || h == L"#303f9f") return L"靛色";
    if (h == L"#800080" || h == L"#8e24aa" || h == L"#6a1b9a") return L"紫色";
    if (h == L"#000000") return L"黑色";
    if (h == L"#ffffff") return L"白色";
    return hex;
}

std::wstring excelFileStem(const std::wstring& name) {
    std::wstring out = name.empty() ? L"模型" : name;
    for (wchar_t& c : out) {
        if (c == L'\\' || c == L'/' || c == L':' || c == L'*' || c == L'?' ||
            c == L'"' || c == L'<' || c == L'>' || c == L'|') c = L'_';
    }
    return out;
}

void mergeNewRoots(Project& p, const std::vector<WordRoot>& roots) {
    for (const auto& r : roots) {
        bool exists = false;
        for (const auto& x : p.roots) {
            if (lower(x.term) == lower(r.term)) { exists = true; break; }
        }
        if (!exists) p.roots.push_back(r);
    }
}

int logicalCardHeight(const Entity& e, ModelLevel level) {
    int rows = (int)e.columns.size();
    int rowH = level == ModelLevel::Physical ? 34 : 26;
    return laneHeader + 8 + rows * rowH + 8;
}

std::wstring uniqueTable(Project& p, const std::wstring& base) {
    std::vector<std::wstring> used;
    for (const auto& e : p.entities) used.push_back(e.table);
    return makeUnique(base, used);
}

void tileRegionEntities(Project& p, const Region& region) {
    std::vector<Entity*> list;
    for (auto& e : p.entities) if (e.regionId == region.id) list.push_back(&e);
    if (list.empty()) return;
    std::sort(list.begin(), list.end(), [](const Entity* a, const Entity* b) {
        if (a->table != b->table) return a->table < b->table;
        return a->name < b->name;
    });
    int n = (int)list.size();
    int cols = n <= 3 ? n : (int)std::ceil(std::sqrt((double)n * 1.6));
    cols = std::max(1, cols);
    int index = 0;
    int y = 0;
    while (index < n) {
        int rowCount = std::min(cols, n - index);
        int rowH = 0;
        for (int c = 0; c < rowCount; ++c)
            rowH = std::max(rowH, logicalCardHeight(*list[(size_t)index + (size_t)c], p.level));
        for (int c = 0; c < rowCount; ++c) {
            Entity* e = list[(size_t)index + (size_t)c];
            e->x = c * (CARD_W + 40);
            e->y = y;
        }
        y += rowH + 40;
        index += rowCount;
    }
}

void tileImportedEntities(Project& p) {
    for (const auto& region : p.regions) tileRegionEntities(p, region);
}

} // namespace

void App::addEntity(const std::wstring& regionId) {
    if (project_.regions.empty()) {
        addRegion();
        if (project_.regions.empty()) return;
    }
    std::wstring rid = regionId;
    if (rid.empty()) rid = activeRegionId_;
    if (rid.empty() || !findRegion(project_, rid)) rid = project_.regions.front().id;
    const Region* reg = findRegion(project_, rid);
    if (!reg) return;
    activeRegionId_ = rid;
    Entity e;
    e.id = newId(L"e");
    e.regionId = rid;
    e.x = 0;
    int maxBottom = 0;
    for (const auto& other : project_.entities) {
        if (other.regionId != rid) continue;
        int bottom = other.y + logicalCardHeight(other, project_.level) + 32;
        if (bottom > maxBottom) maxBottom = bottom;
    }
    e.y = maxBottom;
    e.partition.path = project_.rootPath + L"/${layer}/${table}";
    Entity result;
    std::vector<WordRoot> newRoots;
    if (!editEntityDialog(this, e, true, result, &newRoots)) return;
    if (result.id.empty()) result.id = e.id;
    if (result.columns.empty()) {
        showToast(L"实体至少需要一个字段", true);
        return;
    }
    pushUndo(L"新建实体「" + result.name + L"」");
    mergeNewRoots(project_, newRoots);
    if (result.regionId.empty() || !findRegion(project_, result.regionId)) result.regionId = rid;
    if (result.regionId != rid) {
        int maxBottom = 0;
        for (const auto& other : project_.entities) {
            if (other.regionId != result.regionId) continue;
            maxBottom = std::max(maxBottom, other.y + logicalCardHeight(other, project_.level) + 32);
        }
        result.y = maxBottom;
    }
    project_.entities.push_back(result);
    activeRegionId_ = result.regionId;
    afterModelChanged();
    selection_ = Selection::Entity;
    selectedId_ = result.id;
    selectedEntities_.clear();
    selectedEntities_.insert(result.id);
    selectedFieldEntityId_.clear();
    selectedFieldColumnId_.clear();
    focusRegion(result.regionId);
    showToast(L"已创建实体 " + result.name +
              (newRoots.empty() ? L"" : L"，新增词根 " + formatInt((long long)newRoots.size()) + L" 个"), false);
    invalidate();
}

void App::editEntity(const std::wstring& id, const std::wstring& focusColumnId) {
    Entity* e = findEntity(project_, id);
    if (!e) return;
    Entity updated;
    std::vector<WordRoot> newRoots;
    if (!editEntityDialog(this, *e, false, updated, &newRoots, focusColumnId)) return;
    std::wstring logMsg = L"编辑实体「" + e->name + L"」";
    std::vector<std::wstring> changes;
    for (const auto& oldCol : e->columns) {
        const Column* newCol = nullptr;
        for (const auto& c : updated.columns) if (c.id == oldCol.id) { newCol = &c; break; }
        if (!newCol) { changes.push_back(L"删除字段「" + oldCol.name + L"」"); continue; }
        std::wstring label = newCol->name.empty() ? oldCol.name : newCol->name;
        if (oldCol.logicalType != newCol->logicalType || oldCol.length != newCol->length ||
            oldCol.precision != newCol->precision || oldCol.scale != newCol->scale)
            changes.push_back(L"字段「" + label + L"」类型 " + columnCardType(oldCol) + L"→" + columnCardType(*newCol));
        if (oldCol.pk != newCol->pk) changes.push_back(L"字段「" + label + L"」主键变更");
        if (oldCol.color != newCol->color) changes.push_back(L"字段「" + label + L"」颜色 " + colorName(oldCol.color) + L"→" + colorName(newCol->color));
        if (oldCol.comment != newCol->comment) changes.push_back(L"字段「" + label + L"」备注变更");
    }
    for (const auto& newCol : updated.columns) {
        bool found = false;
        for (const auto& oldCol : e->columns) if (oldCol.id == newCol.id) { found = true; break; }
        if (!found) changes.push_back(L"新增字段「" + newCol.name + L"」");
    }
    if (e->indexes.size() != updated.indexes.size()) changes.push_back(L"索引变更");
    for (size_t i = 0; i < changes.size() && i < 6; ++i) logMsg += L"；" + changes[i];
    if (changes.size() > 6) logMsg += L" 等共 " + formatInt((long long)changes.size()) + L" 项";
    pushUndo(logMsg);
    mergeNewRoots(project_, newRoots);
    for (auto& x : project_.entities) {
        if (x.id == id) {
            updated.id = id;
            x = updated;
            break;
        }
    }
    activeRegionId_ = updated.regionId;
    afterModelChanged();
    selection_ = Selection::Entity;
    selectedId_ = updated.id;
    selectedEntities_.clear();
    selectedEntities_.insert(updated.id);
    selectedFieldEntityId_.clear();
    selectedFieldColumnId_.clear();
    if (!focusColumnId.empty()) {
        for (const auto& c : updated.columns) {
            if (c.id == focusColumnId) {
                selectedFieldEntityId_ = updated.id;
                selectedFieldColumnId_ = focusColumnId;
                break;
            }
        }
    }
    // Keep the current zoom/pan: editing an entity must not rescale the canvas.
    // If the entity moved to another region, switch the active view to it.
    if (activeRegionId_ != updated.regionId) {
        Region* old = findRegion(project_, activeRegionId_);
        if (old) old->zoom = zoom_;
        activeRegionId_ = updated.regionId;
        Region* reg = findRegion(project_, activeRegionId_);
        if (reg && reg->zoom > 0.0) {
            zoom_ = reg->zoom;
        }
        clampPan();
    }
    showToast(L"已保存实体 " + updated.name +
              (newRoots.empty() ? L"" : L"，新增词根 " + formatInt((long long)newRoots.size()) + L" 个"), false);
    invalidate();
}

void App::duplicateEntity(const std::wstring& id) {
    const Entity* src = findEntity(project_, id);
    if (!src) return;
    Entity e = *src;
    e.id = newId(L"e");
    e.name = src->name + L" 副本";
    e.table = uniqueTable(project_, src->table + L"_copy");
    e.x = src->x + 26;
    e.y = src->y + 30;
    for (auto& c : e.columns) c.id = newId(L"c");
    e.partition.path = project_.rootPath + L"/${layer}/${table}";
    // push_back may reallocate project_.entities, invalidating `src`; snapshot
    // the name first (used by the toast after the append).
    std::wstring srcName = src->name;
    pushUndo(L"复制实体");
    project_.entities.push_back(e);
    activeRegionId_ = e.regionId;
    afterModelChanged();
    selection_ = Selection::Entity;
    selectedId_ = e.id;
    selectedEntities_.clear();
    selectedEntities_.insert(e.id);
    selectedFieldEntityId_.clear();
    selectedFieldColumnId_.clear();
    showToast(L"已复制实体 " + srcName, false);
    invalidate();
}

void App::duplicateSelectedEntities() {
    if (selectedEntities_.empty()) return;
    std::vector<Entity> copies;
    std::vector<Relation> relCopies;
    std::map<std::wstring, std::wstring> idMap;
    std::vector<std::wstring> usedTables;
    for (const auto& e : project_.entities) usedTables.push_back(e.table);
    pushUndo(L"复制实体");
    for (const auto& src : project_.entities) {
        if (!selectedEntities_.count(src.id)) continue;
        Entity e = src;
        e.id = newId(L"e");
        e.name = src.name + L" 副本";
        e.table = makeUnique(src.table + L"_copy", usedTables);
        usedTables.push_back(e.table);
        e.x = src.x + 30;
        e.y = src.y + 30;
        for (auto& c : e.columns) c.id = newId(L"c");
        e.partition.path = project_.rootPath + L"/${layer}/${table}";
        idMap[src.id] = e.id;
        copies.push_back(e);
    }
    for (const auto& rel : project_.relations) {
        auto a = idMap.find(rel.sourceId);
        auto b = idMap.find(rel.targetId);
        if (a == idMap.end() || b == idMap.end()) continue;
        Relation r = rel;
        r.id = newId(L"rel");
        r.sourceId = a->second;
        r.targetId = b->second;
        relCopies.push_back(r);
    }
    for (auto& e : copies) project_.entities.push_back(e);
    for (auto& r : relCopies) project_.relations.push_back(r);
    selectedEntities_.clear();
    for (auto& e : copies) selectedEntities_.insert(e.id);
    if (!copies.empty()) {
        selectedId_ = copies.back().id;
        selection_ = Selection::Entity;
        activeRegionId_ = copies.back().regionId;
    }
    selectedFieldEntityId_.clear();
    selectedFieldColumnId_.clear();
    afterModelChanged();
    showToast(L"已复制 " + formatInt((long long)copies.size()) + L" 个实体", false);
    invalidate();
}

void App::copySelectedEntities() {
    clipboardEntities_.clear();
    clipboardRelations_.clear();
    for (const auto& e : project_.entities) {
        if (selectedEntities_.count(e.id)) clipboardEntities_.push_back(e);
    }
    for (const auto& r : project_.relations) {
        if (selectedEntities_.count(r.sourceId) && selectedEntities_.count(r.targetId))
            clipboardRelations_.push_back(r);
    }
    showToast(clipboardEntities_.empty() ? L"没有可复制的实体" : L"已复制 " + formatInt((long long)clipboardEntities_.size()) + L" 个实体", false);
}

void App::pasteEntities() {
    if (clipboardEntities_.empty()) {
        showToast(L"剪贴板中没有实体", true);
        return;
    }
    if (project_.regions.empty()) {
        showToast(L"请先创建分层区域", true);
        return;
    }
    std::map<std::wstring, std::wstring> idMap;
    std::vector<Entity> copies;
    std::vector<Relation> relCopies;
    std::vector<std::wstring> usedTables;
    for (const auto& e : project_.entities) usedTables.push_back(e.table);
    pushUndo(L"粘贴实体");
    for (const auto& src : clipboardEntities_) {
        Entity e = src;
        e.id = newId(L"e");
        e.name = src.name + L" 副本";
        e.table = makeUnique(src.table + L"_copy", usedTables);
        usedTables.push_back(e.table);
        e.x = src.x + 40;
        e.y = src.y + 40;
        if (!findRegion(project_, e.regionId)) {
            e.regionId = activeRegionId_.empty()
                ? (project_.regions.empty() ? L"" : project_.regions.front().id)
                : activeRegionId_;
        }
        for (auto& c : e.columns) c.id = newId(L"c");
        e.partition.path = project_.rootPath + L"/${layer}/${table}";
        idMap[src.id] = e.id;
        copies.push_back(e);
    }
    for (const auto& rel : clipboardRelations_) {
        auto a = idMap.find(rel.sourceId);
        auto b = idMap.find(rel.targetId);
        if (a == idMap.end() || b == idMap.end()) continue;
        Relation r = rel;
        r.id = newId(L"rel");
        r.sourceId = a->second;
        r.targetId = b->second;
        relCopies.push_back(r);
    }
    for (auto& e : copies) project_.entities.push_back(e);
    for (auto& r : relCopies) project_.relations.push_back(r);
    selectedEntities_.clear();
    for (auto& e : copies) selectedEntities_.insert(e.id);
    if (!copies.empty()) {
        selectedId_ = copies.back().id;
        selection_ = Selection::Entity;
        activeRegionId_ = copies.back().regionId;
    }
    selectedFieldEntityId_.clear();
    selectedFieldColumnId_.clear();
    afterModelChanged();
    showToast(L"已粘贴 " + formatInt((long long)copies.size()) + L" 个实体", false);
    invalidate();
}

void App::deleteEntity(const std::wstring& id) {
    const Entity* e = findEntity(project_, id);
    if (!e) return;
    int rels = relationCountForEntity(project_, id);
    std::wstring msg = L"确定删除实体“" + e->name + L"”吗？";
    if (rels > 0) msg += L"\n同时会删除 " + formatInt(rels) + L" 条关联关系。";
    if (!confirmDialog(this, L"删除实体", msg, L"删除实体", true)) return;
    pushUndo(L"删除实体「" + e->name + L"」");
    project_.relations.erase(std::remove_if(project_.relations.begin(), project_.relations.end(),
        [&](const Relation& r) { return r.sourceId == id || r.targetId == id; }), project_.relations.end());
    project_.entities.erase(std::remove_if(project_.entities.begin(), project_.entities.end(),
        [&](const Entity& x) { return x.id == id; }), project_.entities.end());
    selection_ = Selection::None;
    selectedId_.clear();
    selectedEntities_.clear();
    afterModelChanged();
    showToast(L"已删除实体", false);
    invalidate();
}

void App::deleteSelectedEntities() {
    if (selectedEntities_.size() <= 1) {
        if (!selectedId_.empty()) deleteEntity(selectedId_);
        return;
    }
    int relCount = 0;
    for (const auto& r : project_.relations) {
        if (selectedEntities_.count(r.sourceId) || selectedEntities_.count(r.targetId)) ++relCount;
    }
    std::wstring msg = L"确定删除选中的 " + formatInt((long long)selectedEntities_.size()) + L" 个实体吗？";
    if (relCount > 0) msg += L"\n同时会删除 " + formatInt(relCount) + L" 条关联关系。";
    if (!confirmDialog(this, L"删除实体", msg, L"删除实体", true)) return;
    std::wstring delNames;
    for (const auto& e : project_.entities) if (selectedEntities_.count(e.id)) {
        if (!delNames.empty()) delNames += L"、";
        delNames += e.name;
    }
    pushUndo(L"删除实体（" + delNames + L"）");
    project_.relations.erase(std::remove_if(project_.relations.begin(), project_.relations.end(),
        [&](const Relation& r) {
            return selectedEntities_.count(r.sourceId) || selectedEntities_.count(r.targetId);
        }), project_.relations.end());
    project_.entities.erase(std::remove_if(project_.entities.begin(), project_.entities.end(),
        [&](const Entity& e) { return selectedEntities_.count(e.id) > 0; }), project_.entities.end());
    selection_ = Selection::None;
    selectedId_.clear();
    selectedEntities_.clear();
    afterModelChanged();
    fitAll();
    showToast(L"已删除选中实体", false);
    invalidate();
}

void App::copyEntityAsImage() {
    const Entity* e = findEntity(project_, selectedId_);
    if (!e) {
        showToast(L"请先选择一个数据实体", true);
        return;
    }
    const Region* reg = findRegion(project_, e->regionId);
    if (!reg) return;
    int w = layout::cardW;
    int h = logicalCardHeight(*e, project_.level);
    int margin = std::max(4, (int)std::lround(10 * scale_));
    int px = std::max(16, (int)std::lround(w * scale_)) + margin * 2;
    int ph = std::max(16, (int)std::lround(h * scale_)) + margin * 2;
    Gdiplus::Bitmap bmp(px, ph, PixelFormat32bppARGB);
    Gdiplus::Graphics g(&bmp);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAlias);
    RECT card{ margin, margin, px - margin, ph - margin };
    paintEntityCard(g, *e, *reg, card, false, false);

    CLSID pngClsid;
    if (pngEncoderClsidForAction(&pngClsid) < 0) return;
    IStream* stream = nullptr;
    if (CreateStreamOnHGlobal(nullptr, TRUE, &stream) != S_OK || !stream) return;
    HRESULT saved = bmp.Save(stream, &pngClsid, nullptr);
    HGLOBAL clip = nullptr;
    if (saved == S_OK) {
        HGLOBAL hg = nullptr;
        if (GetHGlobalFromStream(stream, &hg) == S_OK && hg) {
            SIZE_T size = GlobalSize(hg);
            clip = GlobalAlloc(GMEM_MOVEABLE, size);
            if (clip) {
                void* dst = GlobalLock(clip);
                const void* src = GlobalLock(hg);
                if (dst && src) memcpy(dst, src, size);
                if (src) GlobalUnlock(hg);
                if (dst) GlobalUnlock(clip);
                if (!dst || !src) {
                    GlobalFree(clip);
                    clip = nullptr;
                }
            }
        }
    }
    stream->Release();

    HBITMAP hbm = nullptr;
    if (bmp.GetHBITMAP(Gdiplus::Color(255, 255, 255, 255), &hbm) != S_OK) hbm = nullptr;

    bool bitmapPlaced = false;
    bool pngPlaced = false;
    if (OpenClipboard(hwnd_)) {
        EmptyClipboard();
        if (hbm) {
            UINT fmt = RegisterClipboardFormatW(L"PNG");
            if (clip && SetClipboardData(fmt, clip)) pngPlaced = true;
            if (SetClipboardData(CF_BITMAP, hbm)) bitmapPlaced = true;
        }
        CloseClipboard();
    }
    if (!pngPlaced && clip) GlobalFree(clip);
    if (!bitmapPlaced && hbm) DeleteObject(hbm);
    showToast(L"已将实体「" + e->name + L"」复制为图片", false);
}

void App::addRelation(const std::wstring& sourceId, const std::wstring& targetId) {
    if (activeRegionId_.empty()) {
        showToast(L"请先选择一个模型区域", true);
        return;
    }
    std::vector<std::wstring> ids;
    for (const auto& e : project_.entities) if (e.regionId == activeRegionId_) ids.push_back(e.id);
    if (ids.size() < 2) {
        showToast(L"当前区域至少需要两个实体才能建立关系", true);
        return;
    }
    Relation r;
    r.id = newId(L"rel");
    r.sourceId = sourceId;
    r.targetId = targetId;
    if (r.sourceId.empty() || std::find(ids.begin(), ids.end(), r.sourceId) == ids.end()) {
        if (selection_ == Selection::Entity && std::find(ids.begin(), ids.end(), selectedId_) != ids.end())
            r.sourceId = selectedId_;
        else
            r.sourceId = ids.front();
    }
    if (r.targetId.empty() || r.targetId == r.sourceId || std::find(ids.begin(), ids.end(), r.targetId) == ids.end()) {
        for (const auto& id : ids) {
            if (id != r.sourceId) { r.targetId = id; break; }
        }
    }
    Relation result;
    if (!editRelationDialog(this, r, result)) return;
    pushUndo(L"建立关系「" + relationDisplayName(project_, result) + L"」");
    project_.relations.push_back(result);
    afterModelChanged();
    selection_ = Selection::Relation;
    selectedId_ = result.id;
    selectedEntities_.clear();
    selectedFieldEntityId_.clear();
    selectedFieldColumnId_.clear();
    showToast(L"已建立关系 " + relationDisplayName(project_, result), false);
    invalidate();
}

void App::editRelation(const std::wstring& id) {
    Relation* r = findRelation(project_, id);
    if (!r) return;
    Relation updated;
    if (!editRelationDialog(this, *r, updated)) return;
    pushUndo(L"编辑关系「" + relationDisplayName(project_, *r) + L"」");
    for (auto& x : project_.relations) {
        if (x.id == id) {
            updated.id = id;
            x = updated;
            break;
        }
    }
    afterModelChanged();
    showToast(L"已更新关系", false);
    invalidate();
}

void App::deleteRelation(const std::wstring& id) {
    const Relation* r = findRelation(project_, id);
    if (!r) return;
    if (!confirmDialog(this, L"删除关系", L"确定删除关系“" + relationDisplayName(project_, *r) + L"”吗？", L"删除关系", true)) return;
    pushUndo(L"删除关系「" + relationDisplayName(project_, *r) + L"」");
    project_.relations.erase(std::remove_if(project_.relations.begin(), project_.relations.end(),
        [&](const Relation& x) { return x.id == id; }), project_.relations.end());
    selection_ = Selection::None;
    selectedId_.clear();
    afterModelChanged();
    showToast(L"已删除关系", false);
    invalidate();
}

void App::addRegion() {
    Region r;
    r.color = L"#2563EB";
    Region result;
    if (!editRegionDialog(this, r, true, result)) return;
    pushUndo(L"新建区域");
    project_.regions.push_back(result);
    activeRegionId_ = result.id;
    afterModelChanged();
    focusRegion(result.id);
    showToast(L"已创建区域 " + result.name, false);
    invalidate();
}

void App::renameRegion(int index) {
    if (index < 0 || index >= (int)project_.regions.size()) return;
    Region result;
    if (!editRegionDialog(this, project_.regions[index], false, result)) return;
    pushUndo(L"编辑区域");
    result.id = project_.regions[index].id;
    project_.regions[index] = result;
    if (activeRegionId_ == result.id) activeRegionId_ = result.id;
    afterModelChanged();
    showToast(L"已更新区域", false);
    invalidate();
}

void App::deleteRegion(int index) {
    if (index < 0 || index >= (int)project_.regions.size()) return;
    if (project_.regions.size() <= 1) {
        showToast(L"至少需要保留一个模型区域", true);
        return;
    }
    const Region& reg = project_.regions[index];
    int count = entityCountInRegion(project_, reg.id);
    std::wstring msg = L"确定删除区域“" + reg.name + L"”吗？";
    if (count > 0) msg += L"\n该区域中的 " + formatInt(count) + L" 个实体及其关系也会被删除。";
    if (!confirmDialog(this, L"删除区域", msg, L"删除区域", true)) return;
    pushUndo(L"删除区域");
    std::wstring rid = reg.id;
    std::set<std::wstring> deadEntities;
    for (const auto& e : project_.entities) if (e.regionId == rid) deadEntities.insert(e.id);
    project_.relations.erase(std::remove_if(project_.relations.begin(), project_.relations.end(),
        [&](const Relation& r) { return deadEntities.count(r.sourceId) || deadEntities.count(r.targetId); }),
        project_.relations.end());
    project_.entities.erase(std::remove_if(project_.entities.begin(), project_.entities.end(),
        [&](const Entity& e) { return e.regionId == rid; }), project_.entities.end());
    project_.regions.erase(project_.regions.begin() + index);
    collapsedRegions_.erase(rid);
    sidebarScroll_ = 0;
    if (activeRegionId_ == rid) {
        activeRegionId_.clear();
        if (!project_.regions.empty()) activeRegionId_ = project_.regions.front().id;
    }
    selection_ = Selection::None;
    selectedId_.clear();
    selectedEntities_.clear();
    afterModelChanged();
    if (activeRegionId_.empty()) fitAll();
    else focusRegion(activeRegionId_);
    showToast(L"已删除区域", false);
    invalidate();
}

void App::moveRegion(int index, int delta) {
    int to = index + delta;
    if (index < 0 || index >= (int)project_.regions.size() || to < 0 || to >= (int)project_.regions.size()) return;
    pushUndo(L"调整区域顺序");
    std::swap(project_.regions[index], project_.regions[to]);
    afterModelChanged();
    invalidate();
}

void App::autoLayout() {
    if (activeRegionId_.empty()) {
        showToast(L"请先选择一个模型区域", true);
        return;
    }
    const Region* region = findRegion(project_, activeRegionId_);
    if (!region) return;
    bool hasEntity = false;
    for (const auto& e : project_.entities) if (e.regionId == activeRegionId_) { hasEntity = true; break; }
    if (!hasEntity) {
        showToast(L"当前区域还没有实体", false);
        return;
    }
    pushUndo(L"平铺当前区域");
    tileRegionEntities(project_, *region);
    afterModelChanged();
    fitAll();
    showToast(L"已平铺当前区域实体", false);
    invalidate();
}

void App::openSettingsDialog() {
    Project out;
    if (!editSettingsDialog(this, project_, out)) return;
    bool changed = out.name != project_.name || out.description != project_.description ||
                   out.database != project_.database || out.databases != project_.databases ||
                   out.schema != project_.schema || out.author != project_.author ||
                   out.rootPath != project_.rootPath;
    if (!changed) return;
    pushUndo(L"修改模型设置");
    project_.name = out.name;
    project_.description = out.description;
    project_.database = out.database;
    project_.databases = out.databases;
    project_.schema = out.schema;
    project_.author = out.author;
    project_.rootPath = out.rootPath;
    afterModelChanged();
    showToast(L"模型设置已更新", false);
    invalidate();
}

void App::openRootsDialog() {
    std::vector<WordRoot> out;
    if (!editWordRootsDialog(this, project_.roots, out)) return;
    bool changed = out.size() != project_.roots.size();
    if (!changed) {
        for (size_t i = 0; i < out.size(); ++i) {
            if (out[i].term != project_.roots[i].term || out[i].abbr != project_.roots[i].abbr ||
                out[i].category != project_.roots[i].category || out[i].description != project_.roots[i].description) {
                changed = true;
                break;
            }
        }
    }
    if (!changed) return;
    pushUndo(L"维护词根库");
    project_.roots = std::move(out);
    afterModelChanged();
    showToast(L"词根库已更新", false);
    invalidate();
}

void App::openDdlDialog() {
    std::wstring db = project_.database;
    editDdlDialog(this, db);
}

void App::importExcel() {
    if (!confirmDiscardChanges()) return;
    std::wstring path = getOpenFileName(hwnd(),
        L"Excel 工作簿 (*.xlsx)\0*.xlsx\0所有文件 (*.*)\0*.*\0\0",
        L"导入 Excel");
    if (path.empty()) return;
    Project imported;
    std::wstring error;
    auto progress = [this](int percent, const std::wstring& stage) {
        updateImportProgressWindow(percent, stage);
        MSG msg;
        HWND pump = nullptr;
        while (PeekMessageW(&msg, pump, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                PostQuitMessage((int)msg.wParam);
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    };
    importing_ = true;
    EnableWindow(hwnd_, FALSE);
    progress(1, L"开始导入");
    ULONGLONG importStarted = GetTickCount64();
    if (!importModelXlsx(path, imported, &error, progress)) {
        importing_ = false;
        hideImportProgressWindow();
        EnableWindow(hwnd_, TRUE);
        SetForegroundWindow(hwnd_);
        auditLine(L"导入失败\t" + path + L"\t" + error);
        alertDialog(this, L"导入 Excel 失败", error.empty() ? L"无法读取该 Excel 工作簿。" : error);
        return;
    }
    auditLine(L"导入 Excel\t" + path + L"\t" + formatInt((long long)(GetTickCount64() - importStarted)) +
              L"ms\t实体 " + formatInt((long long)imported.entities.size()));
    importing_ = false;
    hideImportProgressWindow();
    EnableWindow(hwnd_, TRUE);
    SetForegroundWindow(hwnd_);
    pushUndo(L"导入 Excel");
    // Preserve the existing audit trail: pushUndo logged the import into the
    // old project, whose log would otherwise be discarded with the swap.
    std::vector<ChangeLogEntry> priorLog = std::move(project_.changeLog);
    project_ = std::move(imported);
    project_.changeLog = std::move(priorLog);
    logChange(L"导入 Excel");
    tileImportedEntities(project_);
    filePath_.clear();
    demoMode_ = false;
    markDirty();
    collapsedCards_.clear();
    selection_ = Selection::None;
    selectedId_.clear();
    selectedEntities_.clear();
    selectedFieldEntityId_.clear();
    selectedFieldColumnId_.clear();
    clipboardEntities_.clear();
    clipboardRelations_.clear();
    query_.clear();
    if (searchEdit_) SetWindowTextW(searchEdit_, L"");
    activeRegionId_ = project_.regions.empty() ? L"" : project_.regions.front().id;
    collapsedRegions_.clear();
    rootCollapsed_ = false;
    sidebarScroll_ = 0;
    hoverCmd_ = CMD_NONE;
    fitAll();
    updateWindowTitle();
    invalidate();
    showToast(L"已从 Excel 导入 " + formatInt((long long)project_.entities.size()) + L" 个实体", false);
}

void App::exportExcel() {
    std::wstring suggested = excelFileStem(project_.name) + L"_模型数据.xlsx";
    std::wstring path = getSaveFileName(hwnd(),
        L"Excel 工作簿 (*.xlsx)\0*.xlsx\0所有文件 (*.*)\0*.*\0\0",
        L"导出 Excel", L"xlsx", suggested);
    if (path.empty()) return;
    std::wstring error;
    if (!exportModelXlsx(path, project_, &error)) {
        alertDialog(this, L"导出 Excel 失败", error.empty() ? L"无法写入该 Excel 工作簿。" : error);
        return;
    }
    showToast(project_.name + L"项目模型导出成功", false);
}

void App::openEntityBackgroundDialog() {
    if (selection_ != Selection::Entity || selectedEntities_.empty()) {
        showToast(L"请先选择数据实体", true);
        return;
    }
    const Entity* first = findEntity(project_, *selectedEntities_.begin());
    std::wstring color = first ? first->cardColor : L"";
    std::wstring chosen;
    if (!chooseEntityBackgroundColor(this, color, chosen)) return;
    std::wstring names;
    for (const auto& e : project_.entities) if (selectedEntities_.count(e.id)) {
        if (!names.empty()) names += L"、";
        names += e.name;
    }
    pushUndo(L"修改实体背景色（" + names + L"）→ " + colorName(chosen));
    for (auto& e : project_.entities) {
        if (selectedEntities_.count(e.id)) e.cardColor = chosen;
    }
    markDirty();
    showToast(chosen.empty() ? L"已恢复默认背景色" : L"实体背景色已更新", false);
}

void App::openEntityFontColorDialog() {
    if (selectedFieldColumnId_.empty() || selectedFieldEntityId_.empty()) {
        showToast(L"请先在画布上选择一个字段", true);
        return;
    }
    Entity* e = findEntity(project_, selectedFieldEntityId_);
    if (!e) return;
    Column* col = nullptr;
    for (auto& c : e->columns) if (c.id == selectedFieldColumnId_) col = &c;
    if (!col) return;
    std::wstring chosen;
    if (!chooseEntityFontColor(this, col->color, chosen)) return;
    pushUndo(L"修改字段字体颜色（" + e->name + L"." + col->name + L"）→ " + colorName(chosen));
    col->color = chosen;
    markDirty();
    showToast(L"字段字体颜色已更新", false);
}

void App::exportReportPdf() {
    std::wstring suggested = excelFileStem(project_.name) + L"_模型报告.pdf";
    std::wstring path = getSaveFileName(hwnd(),
        L"PDF 文档 (*.pdf)\0*.pdf\0所有文件 (*.*)\0*.*\0\0",
        L"导出模型报告", L"pdf", suggested);
    if (path.empty()) return;
    std::wstring error;
    if (!exportModelReportPdf(path, project_, &error)) {
        alertDialog(this, L"导出模型报告失败", error.empty() ? L"无法生成 PDF 报告。" : error);
        return;
    }
    showToast(L"模型报告 PDF 已导出", false);
}

bool App::captureEntityDoubleClickForTest(const std::wstring& path) {
    if (project_.entities.empty()) return false;
    SetEnvironmentVariableW(L"DM_DIALOG_CAPTURE_PATH", path.c_str());
    ensureBackBuffer();
    paint();
    RECT r = worldRectToScreen(entityWorldRect(project_.entities.front()));
    int x = (r.left + r.right) / 2;
    int y = (r.top + r.bottom) / 2;
    SendMessageW(hwnd_, WM_LBUTTONDBLCLK, MK_LBUTTON, MAKELPARAM(x, y));
    SetEnvironmentVariableW(L"DM_DIALOG_CAPTURE_PATH", nullptr);
    return true;
}

bool App::captureTooltipForTest(const std::wstring& path) {
    mouse_.x = S(37);
    mouse_.y = S(TITLE_H + MENU_H + TOOLBAR_H / 2);
    ensureBackBuffer();
    paint();
    bool ok = saveScreenshot(path);
    DestroyWindow(hwnd_);
    return ok;
}

bool App::captureFieldSelectionForTest(const std::wstring& path, float zoom) {
    if (zoom > 0.0f) { zoom_ = zoom; clampPan(); }
    for (const auto& e : project_.entities) {
        if (e.regionId != activeRegionId_ || e.columns.empty()) continue;
        ensureBackBuffer();
        paint();
        RECT card = worldRectToScreen(entityWorldRect(e));
        int x = card.left + (int)std::lround(S(140) * zoom_);
        int y = card.top + (int)std::lround((S(56) + S(34) + S(8)) * zoom_);
        entityHoverReady_ = true;
        onLButtonDown(x, y, 0);
        dragMode_ = DragMode::None;
        if (GetCapture() == hwnd_) ReleaseCapture();
        paint();
        bool ok = saveScreenshot(path);
        DestroyWindow(hwnd_);
        return ok;
    }
    return false;
}

bool App::captureImportProgressForTest(const std::wstring& shotPath) {
    updateImportProgressWindow(62, L"载入字段（9300 / 15000）");
    MSG msg;
    while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    hideImportProgressWindow();
    importProgressActive_ = true;
    importProgressPercent_ = 62;
    importProgressStage_ = L"载入字段（9300 / 15000）";
    ensureBackBuffer();
    paint();
    bool ok = saveScreenshot(shotPath);
    importProgressActive_ = false;
    DestroyWindow(hwnd_);
    return ok;
}

bool App::captureLargeDdlForTest(const std::wstring& xlsxPath, const std::wstring& shotPath) {
    Project imported;
    std::wstring err;
    if (!importModelXlsx(xlsxPath, imported, &err)) return false;
    project_ = std::move(imported);
    tileImportedEntities(project_);
    activeRegionId_ = project_.regions.empty() ? L"" : project_.regions.front().id;
    fitAll();
    ensureBackBuffer();
    paint();
    bool ok = captureDialogForTest(L"ddl", shotPath);
    DestroyWindow(hwnd_);
    return ok;
}

bool App::captureImportForTest(const std::wstring& xlsxPath, const std::wstring& shotPath) {
    Project imported;
    std::wstring err;
    if (!importModelXlsx(xlsxPath, imported, &err)) return false;
    project_ = std::move(imported);
    tileImportedEntities(project_);
    activeRegionId_ = project_.regions.empty() ? L"" : project_.regions.front().id;
    fitAll();
    ensureBackBuffer();
    paint();
    bool ok = saveScreenshot(shotPath);
    DestroyWindow(hwnd_);
    return ok;
}

bool App::captureCanvasZoomForTest(const std::wstring& path, float zoom) {
    zoom_ = zoom;
    panX_ = 0.0;
    panY_ = 0.0;
    clampPan();
    ensureBackBuffer();
    paint();
    bool ok = saveScreenshot(path);
    DestroyWindow(hwnd_);
    return ok;
}

bool App::captureMaximizedForTest(const std::wstring& path) {
    ShowWindow(hwnd_, SW_MAXIMIZE);
    UpdateWindow(hwnd_);
    RECT wr{};
    GetWindowRect(hwnd_, &wr);
    HMONITOR mon = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{ sizeof(mi) };
    if (GetMonitorInfoW(mon, &mi)) {
        std::wstring info = L"window=" + formatInt(wr.left) + L"," + formatInt(wr.top) + L"," +
                            formatInt(wr.right - wr.left) + L"x" + formatInt(wr.bottom - wr.top) +
                            L" work=" + formatInt(mi.rcWork.left) + L"," + formatInt(mi.rcWork.top) + L"," +
                            formatInt(mi.rcWork.right - mi.rcWork.left) + L"x" +
                            formatInt(mi.rcWork.bottom - mi.rcWork.top);
        writeFileBytesAtomic(L"max-info.txt", wideToUtf8(info), nullptr);
    }
    bool ok = saveScreenshot(path);
    DestroyWindow(hwnd_);
    return ok;
}

bool App::captureColorDialogForTest(const std::wstring& path) {
    SetEnvironmentVariableW(L"DM_DIALOG_CAPTURE_PATH", path.c_str());
    std::wstring out;
    chooseColorPalette(this, L"#DBEAFE", false, out);
    SetEnvironmentVariableW(L"DM_DIALOG_CAPTURE_PATH", nullptr);
    DestroyWindow(hwnd_);
    return true;
}

bool App::captureIndexDialogForTest(const std::wstring& path) {
    for (const auto& e : project_.entities) {
        if (e.regionId != activeRegionId_ || e.columns.empty()) continue;
        std::vector<IndexDef> initial = e.indexes;
        if (initial.empty()) {
            IndexDef idx;
            idx.id = L"idx_demo";
            idx.name = L"idx_" + lower(e.table) + L"_demo";
            idx.unique = true;
            for (const auto& c : e.columns) {
                idx.columns.push_back(c.code);
                if (idx.columns.size() >= 2) break;
            }
            initial.push_back(idx);
        }
        SetEnvironmentVariableW(L"DM_DIALOG_CAPTURE_PATH", path.c_str());
        std::vector<IndexDef> out;
        editEntityIndexesDialog(this, e.table, e.columns, initial, out);
        SetEnvironmentVariableW(L"DM_DIALOG_CAPTURE_PATH", nullptr);
        DestroyWindow(hwnd_);
        return true;
    }
    return false;
}

bool App::captureMultiCopyForTest(const std::wstring& path) {
    int picked = 0;
    for (const auto& e : project_.entities) {
        if (e.regionId != activeRegionId_) continue;
        selectedEntities_.insert(e.id);
        if (++picked >= 2) break;
    }
    if (selectedEntities_.size() < 2) return false;
    selection_ = Selection::Entity;
    duplicateSelectedEntities();
    fitAll();
    ensureBackBuffer();
    paint();
    bool ok = saveScreenshot(path);
    DestroyWindow(hwnd_);
    return ok;
}

bool App::captureDialogForTest(const std::wstring& kind, const std::wstring& path) {
    SetEnvironmentVariableW(L"DM_DIALOG_CAPTURE_PATH", path.c_str());
    if (kind == L"ddl") {
        SetEnvironmentVariableW(L"DM_DDL_AUTOGENERATE", L"1");
        openDdlDialog();
        SetEnvironmentVariableW(L"DM_DDL_AUTOGENERATE", nullptr);
    } else if (kind == L"entity" && !project_.entities.empty()) {
        editEntity(project_.entities.front().id);
    } else if (kind == L"entity-nopart") {
        for (const auto& e : project_.entities) {
            if (!e.partition.enabled && !e.columns.empty()) {
                editEntity(e.id);
                break;
            }
        }
    } else if (kind == L"quickfield" && !project_.entities.empty() &&
               !project_.entities.front().columns.empty()) {
        Column out;
        quickEditFieldDialog(this, project_.entities.front().id,
                             project_.entities.front().columns.front().id, out);
    } else if (kind == L"quickfield-decimal") {
        for (const auto& e : project_.entities) {
            for (const auto& c : e.columns) {
                if (c.logicalType != L"decimal") continue;
                Column out;
                quickEditFieldDialog(this, e.id, c.id, out);
                SetEnvironmentVariableW(L"DM_DIALOG_CAPTURE_PATH", nullptr);
                DestroyWindow(hwnd_);
                return true;
            }
        }
        DestroyWindow(hwnd_);
        return true;
    } else if (kind == L"relation" && !project_.relations.empty()) {
        editRelation(project_.relations.front().id);
    } else if (kind == L"settings") {
        openSettingsDialog();
    } else if (kind == L"confirm") {
        confirmDialog(this, L"删除实体", L"确定删除实体“订单原始”吗？\n该实体下的字段和关系也会被删除。", L"删除实体", true);
    } else if (kind == L"settings-pg") {
        std::wstring oldDb = project_.database;
        std::vector<std::wstring> oldDbs = project_.databases;
        project_.database = L"PostgreSQL";
        project_.databases = { L"PostgreSQL" };
        openSettingsDialog();
        project_.database = oldDb;
        project_.databases = oldDbs;
    } else if (kind == L"roots") {
        openRootsDialog();
    } else if (kind == L"region") {
        Region r;
        r.color = L"#2563EB";
        editRegionDialog(this, r, true, r);
    }
    SetEnvironmentVariableW(L"DM_DIALOG_CAPTURE_PATH", nullptr);
    if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
    return fileExists(path);
}

bool App::captureLevelForTest(const std::wstring& level, const std::wstring& path) {
    if (level == L"concept") project_.level = ModelLevel::Concept;
    else if (level == L"logical") project_.level = ModelLevel::Logical;
    else project_.level = ModelLevel::Physical;
    fitAll();
    bool ok = saveScreenshot(path);
    if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
    return ok;
}

void App::loadDemoForTest() {
    project_ = createDemoProject();
    normalizeProject(project_);
    activeRegionId_ = project_.regions.empty() ? L"" : project_.regions[std::min<size_t>(1, project_.regions.size() - 1)].id;
    filePath_.clear();
    demoMode_ = true;
    dirty_ = false;
    selection_ = Selection::None;
    selectedId_.clear();
    selectedEntities_.clear();
    selectedFieldEntityId_.clear();
    selectedFieldColumnId_.clear();
    collapsedRegions_.clear();
    rootCollapsed_ = false;
    sidebarScroll_ = 0;
    clipboardEntities_.clear();
    clipboardRelations_.clear();
    undoStack_.clear();
    redoStack_.clear();
    fitAll();
    updateWindowTitle();
    invalidate();
}

void App::openMainMenu(int index, const RECT& itemRect) {
    std::vector<MenuItem> items;
    if (index == 0) {
        items = {
            {L"新建模型", L"Ctrl+N", CMD_FILE_NEW},
            {L"打开模型…", L"Ctrl+O", CMD_FILE_OPEN},
            {L"保存", L"Ctrl+S", CMD_FILE_SAVE},
            {L"另存为…", L"Ctrl+Shift+S", CMD_FILE_SAVE_AS},
            {L"", L"", CMD_NONE, true},
            {L"导入 Excel…", L"", CMD_FILE_IMPORT_EXCEL},
            {L"导出", L"", CMD_NONE, false, false, false, true,
             { {L"导出 Excel 工作簿…", L"", CMD_FILE_EXPORT_EXCEL},
               {L"导出模型报告 (PDF)…", L"", CMD_FILE_EXPORT_REPORT} }},
            {L"", L"", CMD_NONE, true},
            {L"退出", L"Alt+F4", CMD_FILE_EXIT},
        };
    } else if (index == 1) {
        items = {
            {L"撤销", L"Ctrl+Z", CMD_EDIT_UNDO, false, false, false, !undoStack_.empty()},
            {L"重做", L"Ctrl+Y", CMD_EDIT_REDO, false, false, false, !redoStack_.empty()},
            {L"", L"", CMD_NONE, true},
            {L"复制实体", L"Ctrl+D", CMD_EDIT_DUPLICATE, false, false, false, selection_ == Selection::Entity},
            {L"复制", L"Ctrl+C", CMD_EDIT_COPY, false, false, false, selection_ == Selection::Entity},
            {L"粘贴", L"Ctrl+V", CMD_EDIT_PASTE, false, false, false, !clipboardEntities_.empty()},
            {L"删除选中", L"Delete", CMD_EDIT_DELETE, false, false, false, selection_ != Selection::None},
            {L"", L"", CMD_NONE, true},
            {L"查找实体", L"Ctrl+F", CMD_EDIT_FIND},
        };
    } else if (index == 2) {
        items = {
            {L"适应画布", L"Ctrl+0", CMD_VIEW_FIT},
            {L"放大", L"Ctrl++", CMD_VIEW_ZOOM_IN},
            {L"缩小", L"Ctrl+-", CMD_VIEW_ZOOM_OUT},
            {L"", L"", CMD_NONE, true},
            {L"平铺当前区域", L"Ctrl+L", CMD_VIEW_AUTOLAYOUT},
        };
    } else if (index == 3) {
        items = {
            {L"新建区域", L"", CMD_REGION_ADD},
            {L"新建实体", L"Ctrl+E", CMD_MODEL_NEW_ENTITY},
            {L"建立关系", L"Ctrl+R", CMD_MODEL_NEW_RELATION, false, false, false, !activeRegionId_.empty()},
            {L"", L"", CMD_NONE, true},
            {L"概念模型", L"", CMD_MODEL_LEVEL_CONCEPT, false, false, project_.level == ModelLevel::Concept},
            {L"逻辑模型", L"", CMD_MODEL_LEVEL_LOGICAL, false, false, project_.level == ModelLevel::Logical},
            {L"物理模型", L"", CMD_MODEL_LEVEL_PHYSICAL, false, false, project_.level == ModelLevel::Physical},
            {L"", L"", CMD_NONE, true},
            {L"模型设置…", L"", CMD_MODEL_SETTINGS},
            {L"词根库…", L"", CMD_MODEL_ROOTS},
        };
    } else if (index == 4) {
        items = {
            {L"生成建表脚本…", L"Ctrl+G", CMD_FILE_EXPORT_DDL},
            {L"词根库…", L"", CMD_MODEL_ROOTS},
            {L"模型设置…", L"", CMD_MODEL_SETTINGS},
            {L"", L"", CMD_NONE, true},
            {L"界面语言", L"", CMD_NONE, false, false, false, true,
             { {L"简体中文", L"", CMD_LANG_HANS, false, false, uiLang() == UiLang::ZhHans},
               {L"繁體中文", L"", CMD_LANG_HANT, false, false, uiLang() == UiLang::ZhHant},
               {L"English",   L"", CMD_LANG_EN,   false, false, uiLang() == UiLang::En} }},
            {L"", L"", CMD_NONE, true},
            {L"使用指南", L"F1", CMD_HELP_GUIDE},
        };
    } else {
        items = {
            {L"使用指南", L"F1", CMD_HELP_GUIDE},
            {L"关于 Data Model Management Tool", L"", CMD_HELP_ABOUT},
        };
    }
    POINT p{ itemRect.left, itemRect.bottom };
    ClientToScreen(hwnd_, &p);
    PopupMenu::show(hwnd_, p, items, [this](int cmd) { executeCommand(cmd); }, scale_);
}

void App::openExportMenu(const RECT& anchor) {
    POINT p{ anchor.left, anchor.bottom + S(4) };
    ClientToScreen(hwnd_, &p);
    std::vector<MenuItem> items = {
        {L"导出 Excel…", L"", CMD_FILE_EXPORT_EXCEL},
        {L"导出模型报告 (PDF)…", L"", CMD_FILE_EXPORT_REPORT},
    };
    PopupMenu::show(hwnd_, p, items, [this](int cmd) { executeCommand(cmd); }, scale_);
}

void App::openLevelMenu(const RECT& anchor) {
    POINT p{ anchor.left, anchor.bottom + S(4) };
    ClientToScreen(hwnd_, &p);
    std::vector<MenuItem> items = {
        {L"概念模型", L"", CMD_MODEL_LEVEL_CONCEPT, false, false, project_.level == ModelLevel::Concept},
        {L"逻辑模型", L"", CMD_MODEL_LEVEL_LOGICAL, false, false, project_.level == ModelLevel::Logical},
        {L"物理模型", L"", CMD_MODEL_LEVEL_PHYSICAL, false, false, project_.level == ModelLevel::Physical},
    };
    PopupMenu::show(hwnd_, p, items, [this](int cmd) { executeCommand(cmd); }, scale_);
}

void App::openDatabaseMenu(const RECT& anchor) {
    std::vector<MenuItem> items;
    const auto& profiles = dbProfiles();
    static const wchar_t* categories[] = {
        L"传统关系型数据库", L"国产信创数据库", L"大数据数仓", L"分析型数据库"
    };
    for (const wchar_t* category : categories) {
        bool headerAdded = false;
        for (size_t i = 0; i < profiles.size(); ++i) {
            if (profiles[i].category != category) continue;
            if (!headerAdded) {
                MenuItem h;
                h.label = category;
                h.header = true;
                items.push_back(h);
                headerAdded = true;
            }
            MenuItem it;
            it.label = profiles[i].name;
            it.cmd = CMD_DB_BASE + (int)i;
            it.checked = project_.database == profiles[i].id;
            items.push_back(it);
        }
    }
    POINT p{ anchor.left, anchor.bottom + S(2) };
    ClientToScreen(hwnd_, &p);
    PopupMenu::show(hwnd_, p, items, [this](int cmd) { executeCommand(cmd); }, scale_);
}

void App::openRegionContextMenu(int index, POINT screen) {
    if (index < 0 || index >= (int)project_.regions.size()) return;
    std::vector<MenuItem> items = {
        {L"重命名区域", L"", 1},
        {L"上移区域", L"", 3, false, false, false, index > 0},
        {L"下移区域", L"", 4, false, false, false, index + 1 < (int)project_.regions.size()},
        {L"", L"", CMD_NONE, true},
        {L"删除区域", L"", 2, false, false, false, project_.regions.size() > 1},
    };
    PopupMenu::show(hwnd_, screen, items, [this, index](int cmd) {
        if (cmd == 1) renameRegion(index);
        else if (cmd == 2) deleteRegion(index);
        else if (cmd == 3) moveRegion(index, -1);
        else if (cmd == 4) moveRegion(index, 1);
    }, scale_);
}

void App::openCanvasContextMenu(POINT screen) {
    std::vector<MenuItem> items = {
        {L"新建分层区域", L"", CMD_REGION_ADD},
        {L"新建实体", L"Ctrl+E", CMD_MODEL_NEW_ENTITY, false, false, false, !activeRegionId_.empty()},
        {L"建立关系", L"Ctrl+R", CMD_MODEL_NEW_RELATION, false, false, false, !activeRegionId_.empty()},
        {L"", L"", CMD_NONE, true},
        {L"平铺当前区域", L"Ctrl+L", CMD_VIEW_AUTOLAYOUT},
        {L"适应画布", L"Ctrl+0", CMD_VIEW_FIT},
    };
    PopupMenu::show(hwnd_, screen, items, [this](int cmd) { executeCommand(cmd); }, scale_);
}

void App::executeCommand(int cmd) {
    if (cmd >= CMD_DB_BASE && cmd < CMD_DB_BASE + 1000) {
        int idx = cmd - CMD_DB_BASE;
        const auto& profiles = dbProfiles();
        if (idx < 0 || idx >= (int)profiles.size()) return;
        if (profiles[idx].id == project_.database) return;
        pushUndo(L"切换数据库类型");
        project_.databases.erase(std::remove_if(project_.databases.begin(), project_.databases.end(),
            [&](const std::wstring& d) { return lower(d) == lower(profiles[idx].id); }),
            project_.databases.end());
        project_.databases.insert(project_.databases.begin(), profiles[idx].id);
        project_.database = profiles[idx].id;
        afterModelChanged();
        showToast(L"数据库已切换为 " + profiles[idx].name, false);
        invalidate();
        return;
    }
    if (cmd >= CMD_REGION_BASE && cmd < CMD_REGION_BASE + 400) {
        int idx = cmd - CMD_REGION_BASE;
        if (idx >= 0 && idx < (int)project_.regions.size()) focusRegion(project_.regions[idx].id);
        return;
    }
    if (cmd >= CMD_ENTITY_ADD_BASE && cmd < CMD_ENTITY_ADD_BASE + 10000) {
        int idx = cmd - CMD_ENTITY_ADD_BASE;
        if (idx >= 0 && idx < (int)project_.regions.size()) addEntity(project_.regions[idx].id);
        return;
    }
    if (cmd >= CMD_ENTITY_BASE && cmd < CMD_ENTITY_ADD_BASE) {
        int idx = cmd - CMD_ENTITY_BASE;
        if (idx >= 0 && idx < (int)project_.entities.size())
            selectEntity(project_.entities[idx].id, !query_.empty());
        return;
    }
    if (cmd >= CMD_SIDEBAR_ENTITY_BASE && cmd < CMD_SIDEBAR_ENTITY_BASE + 100000) {
        int idx = cmd - CMD_SIDEBAR_ENTITY_BASE;
        if (idx >= 0 && idx < (int)project_.entities.size())
            selectEntity(project_.entities[idx].id, true);
        return;
    }
    if (cmd >= CMD_SIDEBAR_TOGGLE_BASE && cmd < CMD_SIDEBAR_TOGGLE_BASE + 10000) {
        int idx = cmd - CMD_SIDEBAR_TOGGLE_BASE;
        if (idx >= 0 && idx < (int)project_.regions.size()) {
            const std::wstring& rid = project_.regions[idx].id;
            if (collapsedRegions_.count(rid)) collapsedRegions_.erase(rid);
            else collapsedRegions_.insert(rid);
            invalidate();
        }
        return;
    }
    if (cmd == CMD_SIDEBAR_ROOT_TOGGLE) {
        rootCollapsed_ = !rootCollapsed_;
        invalidate();
        return;
    }
    if (cmd == CMD_SIDEBAR_EXPAND_ALL) {
        rootCollapsed_ = false;
        collapsedRegions_.clear();
        invalidate();
        return;
    }
    if (cmd == CMD_SIDEBAR_COLLAPSE_ALL) {
        rootCollapsed_ = false;
        collapsedRegions_.clear();
        for (const auto& r : project_.regions) collapsedRegions_.insert(r.id);
        invalidate();
        return;
    }
    if (cmd >= CMD_RELATION_BASE && cmd < CMD_RELATION_BASE + 10000) {
        int idx = cmd - CMD_RELATION_BASE;
        if (idx >= 0 && idx < (int)project_.relations.size()) selectRelation(project_.relations[idx].id);
        return;
    }

    switch (cmd) {
        case CMD_TITLE_MIN: ShowWindow(hwnd_, SW_MINIMIZE); break;
        case CMD_TITLE_MAX:
            ShowWindow(hwnd_, IsZoomed(hwnd_) ? SW_RESTORE : SW_MAXIMIZE);
            break;
        case CMD_TITLE_CLOSE: closeApp(); break;
        case CMD_FILE_NEW: newProject(); break;
        case CMD_FILE_OPEN: openProject(); break;
        case CMD_FILE_SAVE: saveProject(false); break;
        case CMD_FILE_SAVE_AS: saveProject(true); break;
        case CMD_FILE_IMPORT_EXCEL: importExcel(); break;
        case CMD_FILE_EXPORT_EXCEL: exportExcel(); break;
        case CMD_FILE_EXPORT_REPORT: exportReportPdf(); break;
        case CMD_FILE_EXPORT_DDL: openDdlDialog(); break;
        case CMD_FILE_EXIT: PostMessageW(hwnd_, WM_CLOSE, 0, 0); break;
        case CMD_EDIT_UNDO: undo(); break;
        case CMD_EDIT_REDO: redo(); break;
        case CMD_EDIT_DUPLICATE:
            if (!selectedEntities_.empty()) duplicateSelectedEntities();
            else if (selection_ == Selection::Entity) duplicateEntity(selectedId_);
            break;
        case CMD_EDIT_COPY:
            copySelectedEntities();
            break;
        case CMD_EDIT_PASTE:
            pasteEntities();
            break;
        case CMD_EDIT_DELETE:
            if (selection_ == Selection::Entity) deleteSelectedEntities();
            else if (selection_ == Selection::Relation) deleteRelation(selectedId_);
            break;
        case CMD_EDIT_FIND:
            if (searchEdit_) {
                ShowWindow(searchEdit_, SW_SHOW);
                SetFocus(searchEdit_);
                SendMessageW(searchEdit_, EM_SETSEL, 0, -1);
            }
            break;
        case CMD_SEARCH_FOCUS:
            if (searchEdit_) {
                ShowWindow(searchEdit_, SW_SHOW);
                SetFocus(searchEdit_);
                SendMessageW(searchEdit_, EM_SETSEL, 0, -1);
            }
            break;
        case CMD_VIEW_FIT:
        case CMD_CANVAS_FIT:
            fitAll();
            break;
        case CMD_VIEW_ZOOM_IN:
        case CMD_CANVAS_ZOOM_IN: {
            RECT v = canvasViewRect();
            POINT p{ v.left, v.top };
            zoomAt(zoom_ * 1.2, p);
            break;
        }
        case CMD_VIEW_ZOOM_OUT:
        case CMD_CANVAS_ZOOM_OUT: {
            RECT v = canvasViewRect();
            POINT p{ v.left, v.top };
            zoomAt(zoom_ / 1.2, p);
            break;
        }
        case CMD_VIEW_AUTOLAYOUT: autoLayout(); break;
        case CMD_MODEL_NEW_ENTITY:
            addEntity(activeRegionId_);
            break;
        case CMD_MODEL_NEW_RELATION:
            addRelation(L"", L"");
            break;
        case CMD_MODEL_LEVEL_CONCEPT:
        case CMD_MODEL_LEVEL_LOGICAL:
        case CMD_MODEL_LEVEL_PHYSICAL: {
            ModelLevel lvl = cmd == CMD_MODEL_LEVEL_CONCEPT ? ModelLevel::Concept :
                             (cmd == CMD_MODEL_LEVEL_LOGICAL ? ModelLevel::Logical : ModelLevel::Physical);
            if (project_.level != lvl) {
                pushUndo(L"切换模型层级");
                project_.level = lvl;
                afterModelChanged();
                showToast(L"已切换到" + levelLabel(lvl), false);
                invalidate();
            }
            break;
        }
        case CMD_MODEL_SETTINGS: openSettingsDialog(); break;
        case CMD_MODEL_ROOTS: openRootsDialog(); break;
        case CMD_MODEL_CHANGELOG: changeLogDialog(this); break;
        case CMD_LANG_HANS:
        case CMD_LANG_HANT:
        case CMD_LANG_EN: {
            UiLang lang = cmd == CMD_LANG_HANS ? UiLang::ZhHans
                        : (cmd == CMD_LANG_HANT ? UiLang::ZhHant : UiLang::En);
            setUiLang(lang);
            saveUiLang();
            // The search box is a native EDIT created at startup: refresh its
            // cue banner so the placeholder follows the new language too.
            if (searchEdit_) {
                SendMessageW(searchEdit_, 0x1501 /*EM_SETCUEBANNER*/, FALSE,
                             (LPARAM)tr(L"搜索实体、表名或字段").c_str());
            }
            updateWindowTitle();
            showToast(L"界面语言已切换", false);
            invalidate();
            break;
        }
        case CMD_DB_PICK: {
            RECT anchor = findHitRect(CMD_DB_PICK, -1);
            if (anchor.right <= anchor.left) {
                anchor = makeRect(width_ - S(214), S(TITLE_H + 4), S(198), S(30));
            }
            openDatabaseMenu(anchor);
            break;
        }
        case CMD_HELP_GUIDE: guideDialog(this); break;
        case CMD_HELP_ABOUT: aboutDialog(this); break;
        case CMD_CANVAS_AUTOLAYOUT: autoLayout(); break;
        case CMD_QUICK_ENTITY:
            addEntity(activeRegionId_);
            break;
        case CMD_EXPORT_MENU:
            openExportMenu(makeRect(mouse_.x, mouse_.y, 1, 1));
            break;
        case CMD_ENTITY_BG_COLOR:
            openEntityBackgroundDialog();
            break;
        case CMD_ENTITY_FONT_COLOR:
            openEntityFontColorDialog();
            break;
        case CMD_LEVEL_PICK:
            openLevelMenu(makeRect(mouse_.x, mouse_.y, 1, 1));
            break;
        case CMD_REGION_ADD:
            addRegion();
            break;
        default:
            break;
    }
}

bool App::handleShortcut(MSG& msg) {
    if (PopupMenu::isOpen()) return false;
    if (msg.message != WM_KEYDOWN) return false;
    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    bool shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    HWND focus = GetFocus();
    bool inSearch = searchEdit_ && (focus == searchEdit_);
    if (ctrl) {
        if (inSearch) {
            switch (msg.wParam) {
                case 'Z': case 'Y': case 'C': case 'V': case 'X': case 'A':
                    return false;
                default: break;
            }
        }
        switch (msg.wParam) {
            case 'N': executeCommand(CMD_FILE_NEW); return true;
            case 'O': executeCommand(CMD_FILE_OPEN); return true;
            case 'S': executeCommand(shift ? CMD_FILE_SAVE_AS : CMD_FILE_SAVE); return true;
            case 'Z': executeCommand(CMD_EDIT_UNDO); return true;
            case 'Y': executeCommand(CMD_EDIT_REDO); return true;
            case 'D': executeCommand(CMD_EDIT_DUPLICATE); return true;
            case 'C': executeCommand(CMD_EDIT_COPY); return true;
            case 'V': executeCommand(CMD_EDIT_PASTE); return true;
            case 'E': executeCommand(CMD_MODEL_NEW_ENTITY); return true;
            case 'R': executeCommand(CMD_MODEL_NEW_RELATION); return true;
            case 'L': executeCommand(CMD_VIEW_AUTOLAYOUT); return true;
            case 'G': executeCommand(CMD_FILE_EXPORT_DDL); return true;
            case 'F': executeCommand(CMD_EDIT_FIND); return true;
            case '0': executeCommand(CMD_VIEW_FIT); return true;
            case VK_ADD:
            case VK_OEM_PLUS: executeCommand(CMD_VIEW_ZOOM_IN); return true;
            case VK_SUBTRACT:
            case VK_OEM_MINUS: executeCommand(CMD_VIEW_ZOOM_OUT); return true;
            default: break;
        }
        return false;
    }
    if (msg.wParam == VK_F1) { guideDialog(this); return true; }
    if (msg.wParam == VK_F2) {
        if (selection_ == Selection::Entity) editEntity(selectedId_);
        else if (selection_ == Selection::Relation) editRelation(selectedId_);
        return true;
    }
    if (msg.wParam == VK_DELETE && !inSearch) {
        if (selection_ == Selection::Entity) deleteSelectedEntities();
        else if (selection_ == Selection::Relation) deleteRelation(selectedId_);
        return true;
    }
    if (msg.wParam == VK_ESCAPE && !inSearch) {
        clearSelection();
        return true;
    }
    return false;
}

} // namespace dm
