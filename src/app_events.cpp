#include "app.h"
#include "dialogs.h"
#include "layout.h"
#include "theme.h"
#include "util.h"

#include <windowsx.h>
#include <algorithm>
#include <cmath>

namespace dm {

using namespace layout;

namespace {

float distancePointSegment(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay;
    float len2 = dx * dx + dy * dy;
    if (len2 < 0.0001f) return std::sqrt((px - ax) * (px - ax) + (py - ay) * (py - ay));
    float t = ((px - ax) * dx + (py - ay) * dy) / len2;
    t = std::max(0.0f, std::min(1.0f, t));
    float qx = ax + t * dx, qy = ay + t * dy;
    return std::sqrt((px - qx) * (px - qx) + (py - qy) * (py - qy));
}

int entityIndexFromCmd(int cmd) {
    if (cmd >= CMD_ENTITY_BASE && cmd < CMD_ENTITY_ADD_BASE) return cmd - CMD_ENTITY_BASE;
    return -1;
}

} // namespace

int App::hitTestRelation(POINT pt) const {
    int best = -1;
    float bestDist = 8.0f * scale_;
    for (int idx = 0; idx < (int)project_.relations.size(); ++idx) {
        const auto& rel = project_.relations[idx];
        Gdiplus::PointF p0, p1, p2, p3;
        if (!isRelationVisible(rel)) continue;
        if (!relationCurve(rel, p0, p1, p2, p3)) continue;
        Gdiplus::PointF prev = worldToScreen(p0.X, p0.Y);
        for (int i = 1; i <= 28; ++i) {
            float t = (float)i / 28.0f;
            Gdiplus::PointF w = bezierPoint(p0, p1, p2, p3, t);
            Gdiplus::PointF cur = worldToScreen(w.X, w.Y);
            float d = distancePointSegment((float)pt.x, (float)pt.y, prev.X, prev.Y, cur.X, cur.Y);
            if (d < bestDist) {
                bestDist = d;
                best = idx;
            }
            prev = cur;
        }
    }
    return best;
}

void App::onMouseMove(int x, int y, WPARAM buttons) {
    mouse_.x = x;
    mouse_.y = y;
    (void)buttons;
    if (!trackingMouse_) {
        TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd_, 0 };
        TrackMouseEvent(&tme);
        trackingMouse_ = true;
    }

    RECT view = canvasViewRect();
    if (dragMode_ == DragMode::Click) return;
    if (dragMode_ == DragMode::Sidebar) {
        int trackH = sidebarListHeight();
        int thumbH = sidebarThumbHeight();
        int denom = trackH - thumbH;
        int maxScroll = sidebarMaxScroll();
        if (denom > 0) {
            int delta = (y - sidebarDragStartY_) * maxScroll / denom;
            sidebarScroll_ = std::max(0, std::min(sidebarDragStartScroll_ + delta, maxScroll));
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        return;
    }
    if (dragMode_ == DragMode::Pan) {
        panX_ = panStartX_ + (x - dragStartScreen_.x);
        panY_ = panStartY_ + (y - dragStartScreen_.y);
        clampPan();
        InvalidateRect(hwnd_, &view, FALSE);
        return;
    }
    if (dragMode_ == DragMode::Entity) {
        int dx = x - dragStartScreen_.x;
        int dy = y - dragStartScreen_.y;
        if (!dragMoved_ && std::abs(dx) + std::abs(dy) > 2) {
            if (!dragUndoPushed_) {
                pushUndo(L"移动实体");
                dragUndoPushed_ = true;
            }
            dragMoved_ = true;
        }
        if (dragMoved_) {
            Entity* e = findEntity(project_, dragEntityId_);
            double startX = S(dragEntityStartX_);
            double startY = S(dragEntityStartY_);
            double wx = startX + dx / zoom_;
            double wy = startY + dy / zoom_;
            if (e) {
                e->x = std::max(0, (int)std::lround(wx / scale_));
                e->y = std::max(0, (int)std::lround(wy / scale_));
                if (!dirty_) markDirty();
                InvalidateRect(hwnd_, &view, FALSE);
            }
        }
        SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
        return;
    }
    if (dragMode_ == DragMode::Relation) {
        relationDragPoint_.x = x;
        relationDragPoint_.y = y;
        InvalidateRect(hwnd_, &view, FALSE);
        SetCursor(LoadCursorW(nullptr, IDC_CROSS));
        return;
    }
    if (dragMode_ == DragMode::Marquee) {
        marquee_.left = std::min((int)dragStartScreen_.x, x);
        marquee_.top = std::min((int)dragStartScreen_.y, y);
        marquee_.right = std::max((int)dragStartScreen_.x, x);
        marquee_.bottom = std::max((int)dragStartScreen_.y, y);
        InvalidateRect(hwnd_, &view, FALSE);
        return;
    }

    int hi = hitTestHits(hits_, POINT{ x, y });
    int newCmd = CMD_NONE, newData = 0;
    if (hi >= 0) {
        newCmd = hits_[hi].cmd;
        newData = hits_[hi].data;
    }
    if (newCmd != hoverCmd_ || newData != hoverData_) {
        hoverCmd_ = newCmd;
        hoverData_ = newData;
        if (newCmd == CMD_NONE) setStatusHint(L"就绪");
        else if (newCmd >= CMD_ENTITY_BASE && newCmd < CMD_ENTITY_ADD_BASE)
            setStatusHint(L"拖动卡片调整位置 · 双击编辑 · 拖动右侧圆点建立关系");
        else if (newCmd >= CMD_REGION_BASE && newCmd < CMD_REGION_BASE + 400)
            setStatusHint(L"单击聚焦该区域 · 右键可重命名、排序或删除");
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    std::wstring underEntity;
    if (newCmd >= CMD_ENTITY_BASE && newCmd < CMD_ENTITY_ADD_BASE) {
        int ei = newCmd - CMD_ENTITY_BASE;
        if (ei >= 0 && ei < (int)project_.entities.size()) underEntity = project_.entities[(size_t)ei].id;
    } else if (newCmd >= CMD_CANVAS_FIELD_BASE && newCmd < CMD_CANVAS_FIELD_BASE + 100000) {
        int ei = newCmd - CMD_CANVAS_FIELD_BASE;
        if (ei >= 0 && ei < (int)project_.entities.size()) underEntity = project_.entities[(size_t)ei].id;
    }
    if (underEntity != hoverEntityId_) {
        hoverEntityId_ = underEntity;
        entityHoverReady_ = false;
        entityHoverSince_ = GetTickCount();
        KillTimer(hwnd_, 3);
        if (!hoverEntityId_.empty()) SetTimer(hwnd_, 3, 1000, nullptr);
    } else if (!hoverEntityId_.empty() && !entityHoverReady_ &&
               GetTickCount() - entityHoverSince_ >= 1000) {
        entityHoverReady_ = true;
        KillTimer(hwnd_, 3);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    bool hand = false;
    if (!underEntity.empty()) {
        hand = !entityHoverReady_;
    } else if (newCmd == CMD_NONE) {
        if (pointInRect(canvasViewRect(), POINT{ x, y }) &&
            project_.relations.size() <= 200) { // avoid O(R*E) scans on big models
            int ridx = hitTestRelation(POINT{ x, y });
            if (ridx >= 0) hand = true;
        }
    } else {
        hand = true;
    }
    SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
}

void App::onLButtonDown(int x, int y, WPARAM buttons) {
    (void)buttons;
    mouse_.x = x;
    mouse_.y = y;
    if (dragMode_ != DragMode::None) return;
    // Fold / unfold the field list via the card-header chevron. The chevron is
    // painted in world units, so the hit box must scale with the current zoom.
    if (pointInRect(canvasViewRect(), POINT{ x, y })) {
        for (int i = (int)project_.entities.size() - 1; i >= 0; --i) {
            const Entity& e = project_.entities[(size_t)i];
            bool folded = collapsedCards_.count(e.id) > 0;
            if (!isEntityVisible(e) || ((int)e.columns.size() <= 3 && !folded)) continue;
            RECT card = worldRectToScreen(entityWorldRect(e));
            int off = (int)std::lround(28 * scale_ * zoom_);
            int w = (int)std::lround(22 * scale_ * zoom_);
            int top = (int)std::lround(4 * scale_ * zoom_);
            int ch = (int)std::lround(20 * scale_ * zoom_);
            if (x >= card.right - off && x < card.right - off + w &&
                y >= card.top + top && y < card.top + top + ch) {
                if (folded) collapsedCards_.erase(e.id);
                else collapsedCards_.insert(e.id);
                InvalidateRect(hwnd_, nullptr, FALSE);
                return;
            }
        }
    }
    int hi = hitTestHits(hits_, POINT{ x, y });
    if (hi >= 0) {
        Hit h = hits_[hi];
        if (h.cmd == CMD_NONE) return;
        if (h.cmd >= CMD_MENU_FILE && h.cmd <= CMD_MENU_HELP) {
            openMainMenu(h.cmd - CMD_MENU_FILE, h.r);
            return;
        }
        if ((h.cmd == CMD_REGION_ADD || h.cmd == CMD_MODEL_NEW_ENTITY || h.cmd == CMD_QUICK_ENTITY) &&
            pointInRect(canvasViewRect(), POINT{ x, y })) {
            pendingClickCmd_ = h.cmd;
            pendingClickRect_ = h.r;
            dragMode_ = DragMode::Click;
            dragStartScreen_ = POINT{ x, y };
            SetCapture(hwnd_);
            return;
        }
        if (h.cmd >= CMD_CANVAS_FIELD_BASE && h.cmd < CMD_CANVAS_FIELD_BASE + 100000) {
            int ei = h.cmd - CMD_CANVAS_FIELD_BASE;
            int ci = h.data;
            if (ei >= 0 && ei < (int)project_.entities.size()) {
                Entity& e = project_.entities[(size_t)ei];
                if (ci >= 0 && ci < (int)e.columns.size()) {
                    selection_ = Selection::Entity;
                    selectedId_ = e.id;
                    selectedEntities_.clear();
                    selectedEntities_.insert(e.id);
                    selectedFieldEntityId_ = e.id;
                    selectedFieldColumnId_ = e.columns[(size_t)ci].id;
                    dragMode_ = DragMode::Entity;
                    dragEntityId_ = e.id;
                    dragStartScreen_ = POINT{ x, y };
                    dragEntityStartX_ = e.x;
                    dragEntityStartY_ = e.y;
                    dragMoved_ = false;
                    dragUndoPushed_ = false;
                    SetCapture(hwnd_);
                    setStatusHint(L"已选择字段「" + e.columns[(size_t)ci].name + L"」· 拖动移动实体 · 双击编辑 · 右键设置主键/颜色");
                    InvalidateRect(hwnd_, nullptr, FALSE);
                }
            }
            return;
        }
        if (h.cmd == CMD_SIDEBAR_ROOT_TOGGLE) {
            rootCollapsed_ = !rootCollapsed_;
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }
        if (h.cmd == CMD_SIDEBAR_SCROLL) {
            RECT track = sidebarTrackRect();
            int ty = sidebarThumbTop();
            int th = sidebarThumbHeight();
            RECT thumb = makeRect(track.left, ty, track.right - track.left, th);
            if (!pointInRect(thumb, POINT{ x, y })) {
                int page = sidebarVisibleRows();
                sidebarScroll_ += (y < ty ? -page : page);
                sidebarScroll_ = std::max(0, std::min(sidebarScroll_, sidebarMaxScroll()));
            }
            sidebarDragStartY_ = y;
            sidebarDragStartScroll_ = sidebarScroll_;
            dragMode_ = DragMode::Sidebar;
            SetCapture(hwnd_);
            InvalidateRect(hwnd_, nullptr, FALSE);
            return;
        }
        if (h.cmd >= CMD_SIDEBAR_ENTITY_BASE && h.cmd < CMD_SIDEBAR_ENTITY_BASE + 100000) {
            int idx = h.cmd - CMD_SIDEBAR_ENTITY_BASE;
            if (idx >= 0 && idx < (int)project_.entities.size())
                selectEntity(project_.entities[idx].id, true);
            return;
        }
        if (h.cmd >= CMD_SIDEBAR_TOGGLE_BASE && h.cmd < CMD_SIDEBAR_TOGGLE_BASE + 10000) {
            int idx = h.cmd - CMD_SIDEBAR_TOGGLE_BASE;
            if (idx >= 0 && idx < (int)project_.regions.size()) {
                const std::wstring& rid = project_.regions[idx].id;
                if (collapsedRegions_.count(rid)) collapsedRegions_.erase(rid);
                else collapsedRegions_.insert(rid);
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return;
        }
        if (h.cmd >= CMD_ENTITY_BASE && h.cmd < CMD_ENTITY_ADD_BASE) {
            int idx = h.cmd - CMD_ENTITY_BASE;
            if (idx < 0 || idx >= (int)project_.entities.size()) return;
            Entity& e = project_.entities[idx];
            if (GetKeyState(VK_CONTROL) & 0x8000) {
                selection_ = Selection::Entity;
                selectedId_ = e.id;
                selectedFieldEntityId_.clear();
                selectedFieldColumnId_.clear();
                if (selectedEntities_.count(e.id)) {
                    selectedEntities_.erase(e.id);
                    if (selectedEntities_.empty()) {
                        selection_ = Selection::None;
                        selectedId_.clear();
                    } else {
                        selectedId_ = *selectedEntities_.begin();
                    }
                } else {
                    selectedEntities_.insert(e.id);
                }
                InvalidateRect(hwnd_, nullptr, FALSE);
                return;
            }
            bool wasSelected = selection_ == Selection::Entity && selectedId_ == e.id;
            if (wasSelected) {
                POINT left = entityPortScreen(e, false);
                POINT right = entityPortScreen(e, true);
                float dl = std::hypot((float)(x - left.x), (float)(y - left.y));
                float dr = std::hypot((float)(x - right.x), (float)(y - right.y));
                if (std::min(dl, dr) <= std::max(6.0f, 9.0f * scale_ * (float)zoom_)) {
                    dragMode_ = DragMode::Relation;
                    relationSourceId_ = e.id;
                    relationDragPoint_ = POINT{ x, y };
                    SetCapture(hwnd_);
                    setStatusHint(L"拖到目标实体上以建立关系");
                    InvalidateRect(hwnd_, nullptr, FALSE);
                    return;
                }
                selectEntity(e.id, false);
            } else {
                selectEntity(e.id, false);
            }
            dragMode_ = DragMode::Entity;
            dragStartScreen_ = POINT{ x, y };
            dragEntityId_ = e.id;
            dragEntityStartX_ = e.x;
            dragEntityStartY_ = e.y;
            dragMoved_ = false;
            dragUndoPushed_ = false;
            SetCapture(hwnd_);
            return;
        }
        if (h.cmd >= CMD_REGION_BASE && h.cmd < CMD_REGION_BASE + 400) {
            int idx = h.cmd - CMD_REGION_BASE;
            if (idx >= 0 && idx < (int)project_.regions.size()) {
                focusRegion(project_.regions[idx].id);
                InvalidateRect(hwnd_, nullptr, FALSE);
            }
            return;
        }
        executeCommand(h.cmd);
        return;
    }
    RECT view = canvasViewRect();
    if (pointInRect(view, POINT{ x, y })) {
        int ridx = hitTestRelation(POINT{ x, y });
        if (ridx >= 0) {
            selectRelation(project_.relations[ridx].id);
            return;
        }
        selection_ = Selection::None;
        selectedId_.clear();
        selectedEntities_.clear();
        selectedFieldEntityId_.clear();
        selectedFieldColumnId_.clear();
        if (GetKeyState(VK_CONTROL) & 0x8000) {
            dragMode_ = DragMode::Marquee;
            dragStartScreen_ = POINT{ x, y };
            marquee_ = makeRect(x, y, 0, 0);
            SetCapture(hwnd_);
            setStatusHint(L"按住 Ctrl 拖动框选多个实体");
        } else {
            dragMode_ = DragMode::Pan;
            dragStartScreen_ = POINT{ x, y };
            panStartX_ = panX_;
            panStartY_ = panY_;
            SetCapture(hwnd_);
            SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
            setStatusHint(L"拖动画布 · Ctrl+拖动框选多个实体");
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void App::onLButtonUp(int x, int y, WPARAM buttons) {
    (void)buttons;
    if (GetCapture() == hwnd_) ReleaseCapture();
    DragMode mode = dragMode_;
    dragMode_ = DragMode::None;
    if (mode == DragMode::Click) {
        bool inside = pointInRect(pendingClickRect_, POINT{ x, y });
        int cmd = pendingClickCmd_;
        pendingClickCmd_ = 0;
        if (inside && cmd) executeCommand(cmd);
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    if (mode == DragMode::Relation) {
        int target = -1;
        int hi = hitTestHits(hits_, POINT{ x, y });
        if (hi >= 0) {
            int cmd = hits_[hi].cmd;
            if (cmd >= CMD_ENTITY_BASE && cmd < CMD_ENTITY_ADD_BASE) target = cmd - CMD_ENTITY_BASE;
            else if (cmd >= CMD_CANVAS_FIELD_BASE && cmd < CMD_CANVAS_FIELD_BASE + 100000)
                target = cmd - CMD_CANVAS_FIELD_BASE;
        }
        std::wstring source = relationSourceId_;
        relationSourceId_.clear();
        InvalidateRect(hwnd_, nullptr, FALSE);
        if (target >= 0 && target < (int)project_.entities.size() && project_.entities[target].id != source) {
            addRelation(source, project_.entities[target].id);
        } else {
            showToast(L"请将圆点拖到目标实体上", false);
        }
        return;
    }
    if (mode == DragMode::Entity) {
        if (dragMoved_) setStatusHint(L"就绪");
        dragEntityId_.clear();
        InvalidateRect(hwnd_, nullptr, FALSE);
        return;
    }
    if (mode == DragMode::Marquee) {
        selectedEntities_.clear();
        for (int i = 0; i < (int)project_.entities.size(); ++i) {
            if (!isEntityVisible(project_.entities[i])) continue;
            RECT r = worldRectToScreen(entityWorldRect(project_.entities[i]));
            if (r.right >= marquee_.left && r.left <= marquee_.right &&
                r.bottom >= marquee_.top && r.top <= marquee_.bottom) {
                selectedEntities_.insert(project_.entities[i].id);
            }
        }
        marquee_ = RECT{0, 0, 0, 0};
        if (!selectedEntities_.empty()) {
            selection_ = Selection::Entity;
            selectedId_ = *selectedEntities_.begin();
        } else {
            // Empty marquee: clear any stale single-selection highlight.
            selection_ = Selection::None;
            selectedId_.clear();
        }
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    if (mode == DragMode::Pan) {
        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    if (mode == DragMode::Sidebar) {
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void App::onDoubleClick(int x, int y) {
    // A double-click on the fold chevron is a fold toggle, not an edit request.
    if (pointInRect(canvasViewRect(), POINT{ x, y })) {
        for (int i = (int)project_.entities.size() - 1; i >= 0; --i) {
            const Entity& e = project_.entities[(size_t)i];
            bool folded = collapsedCards_.count(e.id) > 0;
            if (!isEntityVisible(e) || ((int)e.columns.size() <= 3 && !folded)) continue;
            RECT card = worldRectToScreen(entityWorldRect(e));
            int off = (int)std::lround(28 * scale_ * zoom_);
            int w = (int)std::lround(22 * scale_ * zoom_);
            int top = (int)std::lround(4 * scale_ * zoom_);
            int ch = (int)std::lround(20 * scale_ * zoom_);
            if (x >= card.right - off && x < card.right - off + w &&
                y >= card.top + top && y < card.top + top + ch) {
                return;
            }
        }
    }
    int hi = hitTestHits(hits_, POINT{ x, y });
    if (hi >= 0) {
        int cmd = hits_[hi].cmd;
        if (cmd >= CMD_CANVAS_FIELD_BASE && cmd < CMD_CANVAS_FIELD_BASE + 100000) {
            int ei = cmd - CMD_CANVAS_FIELD_BASE;
            int ci = hits_[hi].data;
            if (ei >= 0 && ei < (int)project_.entities.size()) {
                const Entity& e = project_.entities[(size_t)ei];
                if (ci >= 0 && ci < (int)e.columns.size()) {
                    std::wstring eid = e.id;
                    std::wstring cid = e.columns[(size_t)ci].id;
                    if (!entityHoverReady_) {
                        editEntity(eid, cid);
                    } else {
                        Column updated;
                        if (quickEditFieldDialog(this, eid, cid, updated)) {
                            Entity* ent = findEntity(project_, eid);
                            if (ent) {
                                bool duplicated = false;
                                for (const auto& c : ent->columns) {
                                    if (c.id != cid && lower(c.code) == lower(updated.code)) {
                                        duplicated = true;
                                        break;
                                    }
                                }
                                if (duplicated) {
                                    showToast(L"字段英文名称已存在", true);
                                    return;
                                }
                                for (auto& col : ent->columns) {
                                    if (col.id != cid) continue;
                                    std::wstring keepId = col.id;
                                    std::wstring fld = col.name.empty() ? updated.name : col.name;
                                    std::wstring detail = L"修改字段「" + ent->name + L"." + fld + L"」";
                                    if (col.logicalType != updated.logicalType || col.length != updated.length ||
                                        col.precision != updated.precision || col.scale != updated.scale)
                                        detail += L" 类型 " + columnCardType(col) + L"→" + columnCardType(updated);
                                    if (col.pk != updated.pk) detail += L" 主键变更";
                                    if (col.color != updated.color)
                                        detail += L" 颜色 " + (col.color.empty() ? L"自动" : col.color) + L"→" +
                                                  (updated.color.empty() ? L"自动" : updated.color);
                                    pushUndo(detail);
                                    col = updated;
                                    col.id = keepId;
                                    selectedFieldEntityId_ = eid;
                                    selectedFieldColumnId_ = cid;
                                    afterModelChanged();
                                    break;
                                }
                            }
                        }
                    }
                }
            }
            return;
        }
        if (cmd >= CMD_ENTITY_BASE && cmd < CMD_ENTITY_ADD_BASE) {
            int idx = cmd - CMD_ENTITY_BASE;
            if (idx >= 0 && idx < (int)project_.entities.size())
                editEntity(project_.entities[idx].id);
            return;
        }
        if (cmd >= CMD_SIDEBAR_ENTITY_BASE && cmd < CMD_SIDEBAR_ENTITY_BASE + 100000) {
            int idx = cmd - CMD_SIDEBAR_ENTITY_BASE;
            if (idx >= 0 && idx < (int)project_.entities.size())
                editEntity(project_.entities[idx].id);
            return;
        }
        if (cmd == CMD_MODEL_NEW_ENTITY || cmd == CMD_QUICK_ENTITY) {
            addEntity(activeRegionId_);
            return;
        }
    }
    RECT view = canvasViewRect();
    if (pointInRect(view, POINT{ x, y })) {
        int ridx = hitTestRelation(POINT{ x, y });
        if (ridx >= 0) {
            editRelation(project_.relations[ridx].id);
            return;
        }
    }
}

void App::onMiddleDown(int x, int y) {
    RECT view = canvasViewRect();
    if (!pointInRect(view, POINT{ x, y })) return;
    dragMode_ = DragMode::Pan;
    dragStartScreen_ = POINT{ x, y };
    panStartX_ = panX_;
    panStartY_ = panY_;
    SetCapture(hwnd_);
    SetCursor(LoadCursorW(nullptr, IDC_SIZEALL));
}

void App::onRightClick(int x, int y) {
    POINT screen{ x, y };
    ClientToScreen(hwnd_, &screen);
    int hi = hitTestHits(hits_, POINT{ x, y });
    if (hi >= 0) {
        int cmd = hits_[hi].cmd;
        if (cmd >= CMD_CANVAS_FIELD_BASE && cmd < CMD_CANVAS_FIELD_BASE + 100000) {
            int ei = cmd - CMD_CANVAS_FIELD_BASE;
            int ci = hits_[hi].data;
            if (ei < 0 || ei >= (int)project_.entities.size()) return;
            Entity& ent = project_.entities[(size_t)ei];
            if (ci < 0 || ci >= (int)ent.columns.size()) return;
            std::wstring eid = ent.id;
            std::wstring cid = ent.columns[(size_t)ci].id;
            selectEntity(eid, false);
            selectedFieldEntityId_ = eid;
            selectedFieldColumnId_ = cid;
            std::vector<MenuItem> items = {
                {L"编辑字段（名称 / 类型）…", L"", 1},
                {L"设置字段字体颜色…", L"", 2},
                {L"切换主键", L"", 3},
                {L"", L"", CMD_NONE, true},
                {L"删除字段", L"", 4},
            };
            PopupMenu::show(hwnd_, screen, items, [this, eid, cid](int c) {
                Entity* e = findEntity(project_, eid);
                if (!e) return;
                Column* col = nullptr;
                for (auto& x : e->columns) if (x.id == cid) col = &x;
                if (!col) return;
                if (c == 1) {
                    editEntity(eid, cid);
                } else if (c == 2) {
                    std::wstring chosen;
                    if (!chooseColorPalette(this, col->color, true, chosen, hwnd())) return;
                    pushUndo(L"修改字段字体颜色");
                    col->color = chosen;
                    afterModelChanged();
                    showToast(L"字段字体颜色已更新", false);
                } else if (c == 3) {
                    pushUndo(L"切换主键");
                    col->pk = !col->pk;
                    if (col->pk) col->notNull = true;
                    afterModelChanged();
                } else if (c == 4) {
                    if (e->columns.size() <= 1) {
                        showToast(L"实体至少需要一个字段", true);
                        return;
                    }
                    pushUndo(L"删除字段");
                    for (size_t i = 0; i < e->columns.size(); ++i) {
                        if (e->columns[i].id == cid) { e->columns.erase(e->columns.begin() + i); break; }
                    }
                    selectedFieldColumnId_.clear();
                    selectedFieldEntityId_.clear();
                    afterModelChanged();
                }
            }, scale_);
            return;
        }
        if (cmd >= CMD_ENTITY_BASE && cmd < CMD_ENTITY_ADD_BASE) {
            int idx = cmd - CMD_ENTITY_BASE;
            if (idx < 0 || idx >= (int)project_.entities.size()) return;
            std::wstring id = project_.entities[idx].id;
            selectEntity(id, false);
            std::vector<MenuItem> items = {
                {L"编辑实体", L"Enter", 1},
                {L"复制实体", L"Ctrl+D", 2},
                {L"建立关系", L"", 3, false, false, false, project_.entities.size() >= 2},
                {L"复制为图片 (PNG)", L"", 5},
                {L"", L"", CMD_NONE, true},
                {L"删除实体", L"Delete", 4},
            };
            PopupMenu::show(hwnd_, screen, items, [this, id](int c) {
                if (c == 1) editEntity(id);
                else if (c == 2) duplicateEntity(id);
                else if (c == 3) addRelation(id, L"");
                else if (c == 4) deleteEntity(id);
                else if (c == 5) copyEntityAsImage();
            }, scale_);
            return;
        }
        if (cmd >= CMD_REGION_BASE && cmd < CMD_REGION_BASE + 400) {
            openRegionContextMenu(cmd - CMD_REGION_BASE, screen);
            return;
        }
    }
    RECT view = canvasViewRect();
    if (pointInRect(view, POINT{ x, y })) {
        int ridx = hitTestRelation(POINT{ x, y });
        if (ridx >= 0) {
            std::wstring id = project_.relations[ridx].id;
            selectRelation(id);
            std::vector<MenuItem> items = {
                {L"编辑关系", L"", 1},
                {L"删除关系", L"", 2},
            };
            PopupMenu::show(hwnd_, screen, items, [this, id](int c) {
                if (c == 1) editRelation(id);
                else if (c == 2) deleteRelation(id);
            }, scale_);
            return;
        }
        openCanvasContextMenu(screen);
    }
}

void App::onMouseWheel(int delta, POINT pt) {
    if (pointInRect(canvasViewRect(), pt)) {
        double factor = delta > 0 ? 1.12 : 1.0 / 1.12;
        zoomAt(zoom_ * factor, pt);
        return;
    }
    if (pointInRect(sidebarRect(), pt)) {
        sidebarScroll_ -= delta / WHEEL_DELTA * 3;
        if (sidebarScroll_ < 0) sidebarScroll_ = 0;
        sidebarScroll_ = std::min(sidebarScroll_, sidebarMaxScroll());
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

} // namespace dm
