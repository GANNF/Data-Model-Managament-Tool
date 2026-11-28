#include "app.h"
#include "lang.h"
#include "layout.h"
#include "theme.h"
#include "util.h"

#include <algorithm>
#include <cmath>
#include <cwchar>

namespace dm {

using namespace layout;

namespace {

std::wstring sanitizeName(const std::wstring& s) {
    std::wstring out;
    for (wchar_t c : s) {
        if (c == L'\\' || c == L'/' || c == L':' || c == L'*' || c == L'?' || c == L'"' ||
            c == L'<' || c == L'>' || c == L'|') out.push_back(L'_');
        else out.push_back(c);
    }
    out = trim(out);
    return out.empty() ? L"未命名模型" : out;
}

void addHitRect(std::vector<Hit>& hits, RECT r, int cmd, int data = 0) {
    if (r.right <= r.left || r.bottom <= r.top) return;
    Hit h;
    h.r = r;
    h.cmd = cmd;
    h.data = data;
    hits.push_back(h);
}

int rw(const RECT& r) { return r.right - r.left; }
int rh(const RECT& r) { return r.bottom - r.top; }
float rw(const Gdiplus::RectF& r) { return r.Width; }

Gdiplus::Color fromHex(const std::wstring& hex, BYTE alpha = 255) {
    std::wstring h = hex;
    if (!h.empty() && h[0] == L'#') h = h.substr(1);
    uint32_t v = h.size() == 6 ? (uint32_t)wcstoul(h.c_str(), nullptr, 16) : 0x3E63DD;
    return rgb(v, alpha);
}

std::wstring truncateForWidth(Gdiplus::Graphics& g, const std::wstring& s, Gdiplus::Font& f, float maxW) {
    if (maxW <= 0) return L"";
    Gdiplus::SizeF sz = measureText(g, s, f, 10000.0f);
    if (sz.Width <= maxW) return s;
    std::wstring out = s;
    while (out.size() > 1) {
        out.pop_back();
        Gdiplus::SizeF s2 = measureText(g, out + L"…", f, 10000.0f);
        if (s2.Width <= maxW) return out + L"…";
    }
    return L"…";
}

} // namespace

void App::paint() {
    if (!backDC_) return;
    bool fastDrag = dragMode_ != DragMode::None && dragMode_ != DragMode::Sidebar;
    tooltipText_.clear();
    hits_.clear();
    Gdiplus::Graphics g(backDC_);
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    g.SetCompositingQuality(Gdiplus::CompositingQualityHighQuality);
    if (!fastDrag) {
        Gdiplus::RectF full(0, 0, (float)width_, (float)height_);
        fillRect(g, full, rgb(theme::BG));
    }
    paintCanvas(g);
    if (!fastDrag) {
        paintTitlebar(g);
        paintMenuBar(g);
        paintToolbar(g);
        paintSidebar(g);
        paintStatusbar(g);
        paintToast(g);
        Gdiplus::Pen border(rgb(theme::BORDER_STRONG), 1.0f);
        g.DrawRectangle(&border, 0.5f, 0.5f, (float)width_ - 1.0f, (float)height_ - 1.0f);
        paintTooltip(g);
        paintImportProgress(g);
    }
}

void App::paintImportProgress(Gdiplus::Graphics& g) {
    if (!importProgressActive_) return;
    Gdiplus::RectF full(0, 0, (float)width_, (float)height_);
    fillRect(g, full, Gdiplus::Color(110, 15, 23, 42));
    int w = std::min(S(520), std::max(S(320), width_ - S(100)));
    int h = S(154);
    int x = (width_ - w) / 2;
    int y = (height_ - h) / 2;
    Gdiplus::RectF panel((float)x, (float)y, (float)w, (float)h);
    fillRoundRect(g, panel, 12.0f * scale_, rgb(theme::SURFACE));
    strokeRoundRect(g, panel, 12.0f * scale_, rgb(theme::BORDER), 1.0f * scale_);
    drawText(g, L"正在导入 Excel", *fonts_.boldLg,
             Gdiplus::RectF((float)x + S(24), (float)y + S(18), (float)w - S(48), S(24)), rgb(theme::TEXT));
    drawText(g, importProgressStage_.empty() ? L"准备数据…" : importProgressStage_, *fonts_.sm,
             Gdiplus::RectF((float)x + S(24), (float)y + S(50), (float)w - S(48), S(20)), rgb(theme::MUTED));
    Gdiplus::RectF bar((float)x + S(24), (float)y + S(88), (float)w - S(48), S(10));
    fillRoundRect(g, bar, 5.0f * scale_, rgb(theme::SURFACE_SOFT));
    float pct = (float)std::max(0, std::min(100, importProgressPercent_)) / 100.0f;
    if (pct > 0.0f) fillRoundRect(g, Gdiplus::RectF(bar.X, bar.Y, std::max(6.0f * scale_, bar.Width * pct), bar.Height),
                                  5.0f * scale_, rgb(theme::ACCENT));
    drawText(g, formatInt(importProgressPercent_) + L"%", *fonts_.boldBase,
             Gdiplus::RectF((float)x + S(24), (float)y + S(108), (float)w - S(48), S(24)),
             rgb(theme::ACCENT), Gdiplus::StringAlignmentFar);
}

void App::paintTitlebar(Gdiplus::Graphics& g) {
    int th = S(TITLE_H);
    Gdiplus::RectF tr(0, 0, (float)width_, (float)th);
    Gdiplus::LinearGradientBrush grad(tr, rgb(0xF3F3F3), rgb(0xE9E9E9), Gdiplus::LinearGradientModeHorizontal);
    g.FillRectangle(&grad, tr);
    fillRect(g, Gdiplus::RectF(0, 0, (float)width_, 1.0f * scale_), rgb(theme::BORDER));

    Gdiplus::RectF logo = SRectF(18, 8, 30, 30);
    Gdiplus::LinearGradientBrush logoBrush(logo, rgb(0x6C8CFF), rgb(theme::ACCENT), Gdiplus::LinearGradientModeVertical);
    Gdiplus::GraphicsPath logoPath;
    float lr = 9.0f * scale_;
    float d = lr * 2;
    logoPath.AddArc(logo.X, logo.Y, d, d, 180, 90);
    logoPath.AddArc(logo.X + logo.Width - d, logo.Y, d, d, 270, 90);
    logoPath.AddArc(logo.X + logo.Width - d, logo.Y + logo.Height - d, d, d, 0, 90);
    logoPath.AddArc(logo.X, logo.Y + logo.Height - d, d, d, 90, 90);
    logoPath.CloseFigure();
    g.FillPath(&logoBrush, &logoPath);
    drawIcon(g, Icon::Database, SRectF(24, 14, 18, 18), rgb(0xFFFFFF), 1.7f * scale_);

    // Brand title follows the UI language: Chinese builds show the localized
    // product name, English keeps the original wordmark.
    if (uiLang() == UiLang::En) {
        drawText(g, L"Data Model", *fonts_.boldLg, SRectF(58, 2, 160, 24), rgb(theme::TEXT));
        drawText(g, L"Management Tool", *fonts_.xs, SRectF(58, 24, 160, 16), rgb(theme::MUTED));
    } else {
        drawText(g, uiLang() == UiLang::ZhHant ? L"資料模型管理工具" : L"数据模型管理工具",
                 *fonts_.boldBase, SRectF(58, 2, 168, 44), rgb(theme::TEXT),
                 Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter);
    }
    Gdiplus::Pen sep(rgb(theme::BORDER_STRONG), 1.0f);
    g.DrawLine(&sep, (float)S(232), (float)S(13), (float)S(232), (float)S(33));

    std::wstring fname = fileName(filePath_);
    if (fname.empty()) fname = sanitizeName(project_.name) + L".dmt";
    {
        RawTextScope raw; // file name is data, never translated
        fname = truncateForWidth(g, fname, *fonts_.boldBase, (float)std::max(S(120), width_ - S(232 + 3 * 44 + 110)));
        if (dirty_) {
            Gdiplus::SolidBrush dot(rgb(0xD4A017));
            g.FillEllipse(&dot, (float)S(246), (float)S(21), (float)S(6), (float)S(6));
        }
        drawText(g, fname, *fonts_.boldBase, SRectF(dirty_ ? 258 : 248, 0, width_ - S(248 + 3 * 44 + 90), 46),
                 rgb(theme::TEXT), Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter, false, true);
    }
    if (demoMode_) {
        Gdiplus::SizeF sz;
        {
            RawTextScope raw;
            sz = measureText(g, fname, *fonts_.boldBase, 2000.0f);
        }
        int bx = (dirty_ ? 258 : 248) + (int)sz.Width + S(12);
        int maxX = width_ - S(3 * 44) - S(50);
        if (bx + S(40) < maxX) {
            fillRoundRect(g, Gdiplus::RectF((float)bx, (float)S(15), (float)S(38), (float)S(18)),
                          9.0f * scale_, rgb(theme::ACCENT_SOFT));
            drawText(g, L"示例", *fonts_.xs, Gdiplus::RectF((float)bx, (float)S(15), (float)S(38), (float)S(18)), rgb(theme::ACCENT));
        }
    }

    int bw = S(44);
    for (int i = 0; i < 3; ++i) {
        int bx = width_ - (3 - i) * bw;
        RECT r = makeRect(bx, 0, bw, th);
        bool hover = pointInRect(r, mouse_);
        int cmd = i == 0 ? CMD_TITLE_MIN : (i == 1 ? CMD_TITLE_MAX : CMD_TITLE_CLOSE);
        if (hover) {
            bool close = i == 2;
            fillRoundRect(g, Gdiplus::RectF((float)bx + 6 * scale_, 6.0f * scale_, (float)bw - 12 * scale_, (float)th - 12 * scale_),
                          7.0f * scale_, close ? rgb(theme::DANGER) : rgb(theme::SURFACE_SOFT));
        }
        Icon icon = i == 0 ? Icon::Min : (i == 1 ? (IsZoomed(hwnd_) ? Icon::Copy : Icon::Max) : Icon::Close);
        Gdiplus::Color color = i == 2 && hover ? rgb(0xFFFFFF) : rgb(theme::TEXT2);
        drawIcon(g, icon, Gdiplus::RectF((float)bx + (bw - S(16)) / 2.0f, (th - S(16)) / 2.0f, (float)S(16), (float)S(16)),
                 color, 1.7f * scale_);
        addHitRect(hits_, r, cmd);
    }
}

void App::paintMenuBar(Gdiplus::Graphics& g) {
    RECT mr = menuRect();
    fillRect(g, Gdiplus::RectF((float)mr.left, (float)mr.top, (float)(mr.right - mr.left), (float)(mr.bottom - mr.top)),
             rgb(theme::SURFACE));
    Gdiplus::Pen line(rgb(theme::BORDER), 1.0f);
    g.DrawLine(&line, (float)mr.left, (float)mr.bottom - 1, (float)mr.right, (float)mr.bottom - 1);

    const wchar_t* labels[] = { L"文件", L"编辑", L"视图", L"模型", L"工具", L"帮助" };
    const int cmds[] = { CMD_MENU_FILE, CMD_MENU_EDIT, CMD_MENU_VIEW, CMD_MENU_MODEL, CMD_MENU_TOOLS, CMD_MENU_HELP };
    Gdiplus::Font* menuFont = const_cast<Gdiplus::Font*>(systemMenuFont(scale_));
    int x = S(12);
    for (int i = 0; i < 6; ++i) {
        Gdiplus::SizeF sz = measureText(g, labels[i], *menuFont, 500.0f);
        int w = (int)sz.Width + S(4);
        RECT r = makeRect(x, mr.top + S(3), w, mr.bottom - mr.top - S(6));
        bool hover = pointInRect(r, mouse_);
        if (hover) fillRoundRect(g, Gdiplus::RectF((float)r.left, (float)r.top, (float)w, (float)rh(r)),
                                 6.0f * scale_, rgb(theme::SURFACE_SOFT));
        drawText(g, labels[i], *menuFont, Gdiplus::RectF((float)r.left, (float)r.top, (float)w, (float)rh(r)),
                 hover ? rgb(theme::ACCENT) : rgb(theme::TEXT2));
        addHitRect(hits_, r, cmds[i]);
        x += w;
    }

}

void App::paintToolbar(Gdiplus::Graphics& g) {
    RECT tr = toolbarRect();
    fillRect(g, Gdiplus::RectF((float)tr.left, (float)tr.top, (float)(tr.right - tr.left), (float)(tr.bottom - tr.top)),
             rgb(theme::SURFACE_ALT));
    Gdiplus::Pen line(rgb(theme::BORDER), 1.0f);
    g.DrawLine(&line, (float)tr.left, (float)tr.bottom - 1, (float)tr.right, (float)tr.bottom - 1);

    auto button = [&](int x, int w, const std::wstring& label, Icon icon, int cmd, bool primary, bool enabled,
                      bool ghost = false, bool iconOnly = false) {
        int y = tr.top + S(7);
        RECT r = makeRect(x, y, w, S(32));
        bool over = pointInRect(r, mouse_);
        bool hover = enabled && over;
        Gdiplus::RectF rf((float)r.left, (float)r.top, (float)w, (float)rh(r));
        if (primary) {
            fillRoundRect(g, rf, 7.0f * scale_, rgb(hover ? theme::ACCENT_HOVER : theme::ACCENT));
        } else if (ghost) {
            if (hover) fillRoundRect(g, rf, 7.0f * scale_, rgb(theme::SURFACE_SOFT));
        } else {
            fillRoundRect(g, rf, 7.0f * scale_, rgb(hover ? 0xF0F4FB : theme::SURFACE));
            strokeRoundRect(g, rf, 7.0f * scale_, rgb(theme::BORDER), 1.0f * scale_);
        }
        Gdiplus::Color fg = primary ? rgb(0xFFFFFF) : (enabled ? rgb(theme::TEXT2) : rgb(theme::FAINT));
        int iconSize = S(iconOnly ? 16 : 14);
        if (iconOnly) {
            drawIcon(g, icon, Gdiplus::RectF((float)(r.left + (w - iconSize) / 2), (float)(r.top + (r.bottom - r.top - iconSize) / 2),
                                             (float)iconSize, (float)iconSize), fg, 1.7f * scale_);
            if (over && !label.empty()) {
                tooltipText_ = dm::tr(label); // pre-translate: tooltip drawing is raw
                tooltipAnchor_ = r;
            }
        } else if (!label.empty()) {
            drawIcon(g, icon, Gdiplus::RectF((float)r.left + 10 * scale_, (float)(r.top + (r.bottom - r.top - iconSize) / 2),
                                             (float)iconSize, (float)iconSize), fg, 1.5f * scale_);
            drawText(g, label, *fonts_.boldSm,
                     Gdiplus::RectF((float)r.left + 28 * scale_, (float)r.top, (float)w - 32 * scale_, (float)rh(r)), fg);
        } else {
            drawIcon(g, icon, Gdiplus::RectF((float)(r.left + (w - iconSize) / 2), (float)(r.top + (r.bottom - r.top - iconSize) / 2),
                                             (float)iconSize, (float)iconSize), fg, 1.6f * scale_);
        }
        if (enabled) addHitRect(hits_, r, cmd);
    };

    int x = S(20);
    button(x, S(34), L"新建实体 (Ctrl+E)", Icon::Plus, CMD_MODEL_NEW_ENTITY, true, true, false, true);
    x += S(40);
    int activeEntityCount = activeRegionId_.empty() ? 0 : entityCountInRegion(project_, activeRegionId_);
    button(x, S(34), L"建立关系 (Ctrl+R)", Icon::Relation, CMD_MODEL_NEW_RELATION, false, activeEntityCount >= 2, false, true);
    x += S(44);
    fillRect(g, Gdiplus::RectF((float)x, (float)(tr.top + S(12)), 1.0f, (float)S(22)), rgb(theme::BORDER));
    x += S(8);
    button(x, S(30), L"撤销 (Ctrl+Z)", Icon::Undo, CMD_EDIT_UNDO, false, !undoStack_.empty(), true, true);
    x += S(34);
    button(x, S(30), L"重做 (Ctrl+Y)", Icon::Redo, CMD_EDIT_REDO, false, !redoStack_.empty(), true, true);
    x += S(38);
    fillRect(g, Gdiplus::RectF((float)x, (float)(tr.top + S(12)), 1.0f, (float)S(22)), rgb(theme::BORDER));
    x += S(8);
    button(x, S(34), L"平铺当前区域 (Ctrl+L)", Icon::Layout, CMD_VIEW_AUTOLAYOUT, false, !project_.entities.empty(), false, true);
    x += S(40);
    button(x, S(34), L"适应画布 (Ctrl+0)", Icon::Fit, CMD_VIEW_FIT, false, true, false, true);
    x += S(40);
    button(x, S(34), L"实体背景色", Icon::Spark, CMD_ENTITY_BG_COLOR, false,
           selection_ == Selection::Entity && !selectedEntities_.empty(), false, true);
    x += S(40);
    button(x, S(34), L"字段字体颜色（先选择字段）", Icon::Edit, CMD_ENTITY_FONT_COLOR, false,
           !selectedFieldColumnId_.empty(), false, true);
    x += S(40);
    button(x, S(34), L"变更日志", Icon::Info, CMD_MODEL_CHANGELOG, false, true, false, true);

    int ddlW = S(34);
    int rootsW = S(34);
    int saveW = S(30);
    int exportW = S(34);
    int exportX = width_ - S(20) - ddlW - S(7) - rootsW - S(7) - saveW - S(7) - exportW;
    int levelW = S(112);
    int levelX = std::min((width_ - levelW) / 2, exportX - S(8) - levelW);
    int levelY = tr.top + S(7);
    RECT levelR = makeRect(levelX, levelY, levelW, S(32));
    bool levelHover = pointInRect(levelR, mouse_);
    fillRoundRect(g, Gdiplus::RectF((float)levelR.left, (float)levelR.top, (float)levelW, (float)rh(levelR)),
                  4.0f * scale_, rgb(levelHover ? theme::SURFACE : theme::SURFACE_ALT));
    strokeRoundRect(g, Gdiplus::RectF((float)levelR.left, (float)levelR.top, (float)levelW, (float)rh(levelR)),
                    4.0f * scale_, rgb(theme::BORDER_STRONG), 1.0f * scale_);
    drawIcon(g, Icon::Layers, Gdiplus::RectF((float)levelR.left + 9 * scale_, (float)levelY + 9 * scale_,
                                             (float)S(14), (float)S(14)), rgb(theme::ACCENT), 1.5f * scale_);
    drawText(g, levelLabel(project_.level), *fonts_.sm,
             Gdiplus::RectF((float)levelR.left + 28 * scale_, (float)levelR.top, (float)levelW - 46 * scale_, (float)rh(levelR)),
             rgb(theme::TEXT2));
    drawIcon(g, Icon::ChevronDown, Gdiplus::RectF((float)(levelR.right - 18 * scale_), (float)levelY + 10 * scale_,
                                                  (float)S(11), (float)S(11)), rgb(theme::MUTED), 1.3f * scale_);
    addHitRect(hits_, levelR, CMD_LEVEL_PICK);

    int ddlX = width_ - S(20) - ddlW;
    int rootsX = ddlX - S(7) - rootsW;
    int saveX = rootsX - S(7) - saveW;
    button(exportX, exportW, L"导出 Excel / 模型报告", Icon::Download, CMD_EXPORT_MENU, false, true, false, true);
    button(saveX, saveW, L"保存 (Ctrl+S)", Icon::Save, CMD_FILE_SAVE, false, true, true, true);
    button(rootsX, rootsW, L"词根库", Icon::Book, CMD_MODEL_ROOTS, false, true, false, true);
    button(ddlX, ddlW, L"生成 DDL (Ctrl+G)", Icon::Code, CMD_FILE_EXPORT_DDL, true, true, false, true);
}

void App::paintSidebar(Gdiplus::Graphics& g) {
    RECT sb = sidebarRect();
    fillRect(g, Gdiplus::RectF((float)sb.left, (float)sb.top, (float)(sb.right - sb.left), (float)(sb.bottom - sb.top)),
             rgb(theme::SIDEBAR));
    Gdiplus::Pen border(rgb(theme::BORDER), 1.0f);
    g.DrawLine(&border, (float)sb.right - 1, (float)sb.top, (float)sb.right - 1, (float)sb.bottom);

    int top = sb.top;
    RECT card = makeRect(S(16), top + S(16), S(220), S(96));
    fillRoundRect(g, Gdiplus::RectF((float)card.left, (float)card.top, (float)rw(card), (float)rh(card)),
                  12.0f * scale_, rgb(theme::SURFACE_ALT));
    strokeRoundRect(g, Gdiplus::RectF((float)card.left, (float)card.top, (float)rw(card), (float)rh(card)),
                    12.0f * scale_, rgb(theme::BORDER), 1.0f * scale_);
    fillRoundRect(g, Gdiplus::RectF((float)card.left, (float)card.top + 12 * scale_, 3.0f * scale_, 72.0f * scale_),
                  2.0f * scale_, rgb(theme::ACCENT));
    drawText(g, L"当前模型", *fonts_.xs, Gdiplus::RectF((float)card.left + 16 * scale_, (float)card.top + 10 * scale_,
                                                       (float)card.right - 44 * scale_, (float)S(16)), rgb(theme::MUTED));
    {
        // Data names must stay verbatim, except the untitled default which is
        // shown localized (e.g. "Untitled Model").
        std::wstring modelName = project_.name;
        if (modelName.empty() || modelName == L"未命名模型" || modelName == tr(L"未命名模型"))
            modelName = tr(L"未命名模型");
        RawTextScope raw; // model name is data
        drawText(g, modelName, *fonts_.boldBase, Gdiplus::RectF((float)card.left + 16 * scale_, (float)card.top + 28 * scale_,
                                                                (float)card.right - 44 * scale_, (float)S(22)),
                 rgb(theme::TEXT), Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter, false, true);
    }
    drawIcon(g, Icon::Gear, Gdiplus::RectF((float)card.right - 30 * scale_, (float)card.top + 12 * scale_,
                                           (float)S(14), (float)S(14)), rgb(theme::MUTED), 1.3f * scale_);

    int badgeY = card.top + S(56);
    std::wstring dbHint;
    if (project_.databases.empty() || project_.databases.size() == 1) {
        std::wstring db = project_.databases.empty() ? dbDisplayName(project_.database)
                                                     : dbDisplayName(project_.databases.front());
        dbHint = L"单库项目（" + db + L"）";
    } else {
        std::wstring names;
        size_t maxCount = std::min<size_t>(project_.databases.size(), 3);
        for (size_t i = 0; i < maxCount; ++i) {
            if (!names.empty()) names += L"+";
            names += dbDisplayName(project_.databases[i]);
        }
        if (project_.databases.size() > maxCount) names += L"+…";
        dbHint = L"多库项目（" + names + L"）";
    }
    drawText(g, truncateForWidth(g, dbHint, *fonts_.xs, (float)S(188)),
             *fonts_.xs, Gdiplus::RectF((float)card.left + 16 * scale_, (float)badgeY,
                                        (float)card.right - (float)card.left - 32 * scale_, (float)S(20)),
             rgb(theme::ACCENT), Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter, false, true);
    drawText(g, formatInt((long long)project_.regions.size()) + L" 区域  ·  " +
                 formatInt((long long)project_.entities.size()) + L" 实体",
             *fonts_.xs, Gdiplus::RectF((float)card.left + 16 * scale_, (float)card.top + 80 * scale_,
                                        (float)card.right - 28 * scale_, (float)S(14)), rgb(theme::MUTED));
    addHitRect(hits_, card, CMD_MODEL_SETTINGS);

    RECT search = makeRect(S(16), top + S(122), S(220), S(38));
    fillRoundRect(g, Gdiplus::RectF((float)search.left, (float)search.top, (float)rw(search), (float)rh(search)),
                  9.0f * scale_, rgb(searchFocused_ ? 0xFFFFFF : 0xF5F7FB));
    strokeRoundRect(g, Gdiplus::RectF((float)search.left, (float)search.top, (float)rw(search), (float)rh(search)),
                    9.0f * scale_, rgb(searchFocused_ ? theme::ACCENT : theme::BORDER), (searchFocused_ ? 1.5f : 1.0f) * scale_);
    drawIcon(g, Icon::Search, Gdiplus::RectF((float)search.left + 12 * scale_, (float)search.top + 11 * scale_,
                                             (float)S(16), (float)S(16)), rgb(theme::MUTED), 1.5f * scale_);
    if (query_.empty() && !searchFocused_) {
        drawText(g, L"搜索实体、表名或字段", *fonts_.sm,
                 Gdiplus::RectF((float)search.left + 36 * scale_, (float)search.top, (float)rw(search) - 44 * scale_,
                                (float)rh(search)), rgb(theme::FAINT));
    }
    addHitRect(hits_, search, CMD_SEARCH_FOCUS);

    int headerY = top + S(176);
    bool searching = !query_.empty();
    drawText(g, searching ? L"搜索结果" : L"模型区域", *fonts_.boldSm,
             Gdiplus::RectF((float)S(18), (float)headerY, (float)S(150), (float)S(20)), rgb(theme::TEXT));
    if (!searching) {
        RECT expandAll = makeRect(S(166), headerY - S(2), S(20), S(20));
        RECT collapseAll = makeRect(S(190), headerY - S(2), S(20), S(20));
        fillRoundRect(g, Gdiplus::RectF((float)expandAll.left, (float)expandAll.top, (float)rw(expandAll), (float)rh(expandAll)),
                      5.0f * scale_, rgb(theme::SURFACE_SOFT));
        fillRoundRect(g, Gdiplus::RectF((float)collapseAll.left, (float)collapseAll.top, (float)rw(collapseAll), (float)rh(collapseAll)),
                      5.0f * scale_, rgb(theme::SURFACE_SOFT));
        drawIcon(g, Icon::ChevronDown, Gdiplus::RectF((float)expandAll.left + 5 * scale_, (float)expandAll.top + 5 * scale_,
                                                      (float)S(10), (float)S(10)), rgb(theme::TEXT2), 1.5f * scale_);
        drawIcon(g, Icon::ChevronRight, Gdiplus::RectF((float)collapseAll.left + 5 * scale_, (float)collapseAll.top + 5 * scale_,
                                                       (float)S(10), (float)S(10)), rgb(theme::TEXT2), 1.5f * scale_);
        addHitRect(hits_, expandAll, CMD_SIDEBAR_EXPAND_ALL);
        addHitRect(hits_, collapseAll, CMD_SIDEBAR_COLLAPSE_ALL);
        if (pointInRect(expandAll, mouse_)) {
            tooltipText_ = tr(L"全部展开");
            tooltipAnchor_ = expandAll;
        } else if (pointInRect(collapseAll, mouse_)) {
            tooltipText_ = tr(L"全部折叠");
            tooltipAnchor_ = collapseAll;
        }
        RECT addRegion = makeRect(S(214), headerY - S(2), S(22), S(22));
        fillRoundRect(g, Gdiplus::RectF((float)addRegion.left, (float)addRegion.top, 22.0f * scale_, 22.0f * scale_),
                      7.0f * scale_, rgb(theme::ACCENT_SOFT));
        drawIcon(g, Icon::Plus, Gdiplus::RectF((float)addRegion.left + 4 * scale_, (float)addRegion.top + 4 * scale_,
                                               (float)S(14), (float)S(14)), rgb(theme::ACCENT), 1.7f * scale_);
        addHitRect(hits_, addRegion, CMD_REGION_ADD);
    } else {
        std::wstring countText = formatInt((long long)sidebarNodes().size()) + L" 项";
        drawText(g, countText, *fonts_.sm, Gdiplus::RectF((float)S(150), (float)headerY, (float)S(86), (float)S(20)),
                 rgb(theme::MUTED), Gdiplus::StringAlignmentFar);
    }

    int listY = top + S(204);
    int rowH = sidebarRowHeight();
    int visible = sidebarVisibleRows();
    std::vector<SidebarNode> nodes = sidebarNodes();
    int maxScroll = std::max(0, (int)nodes.size() - visible);
    sidebarScroll_ = std::max(0, std::min(sidebarScroll_, maxScroll));
    for (int i = sidebarScroll_; i < (int)nodes.size() && i < sidebarScroll_ + visible; ++i) {
        const SidebarNode& node = nodes[(size_t)i];
        int y = listY + (i - sidebarScroll_) * rowH;
        if (node.root) {
            RECT r = makeRect(S(12), y, S(208), rowH - S(1));
            bool hover = pointInRect(r, mouse_) || hoverCmd_ == CMD_SIDEBAR_ROOT_TOGGLE;
            if (hover) fillRoundRect(g, Gdiplus::RectF((float)r.left, (float)r.top, (float)rw(r), (float)rh(r)),
                                     7.0f * scale_, rgb(theme::SURFACE_SOFT));
            if (hover) {
                tooltipText_ = tr(L"全部模型") + L"  ·  " + formatInt((long long)project_.regions.size()) +
                               L" " + tr(L"区域") + L" / " +
                               formatInt((long long)project_.entities.size()) + L" " + tr(L"实体");
                tooltipAnchor_ = r;
            }
            RECT pm = makeRect(S(16), y + S(5), S(18), S(18));
            fillRoundRect(g, Gdiplus::RectF((float)pm.left, (float)pm.top, (float)rw(pm), (float)rh(pm)),
                          4.0f * scale_, rgb(theme::SURFACE));
            strokeRoundRect(g, Gdiplus::RectF((float)pm.left, (float)pm.top, (float)rw(pm), (float)rh(pm)),
                            4.0f * scale_, rgb(theme::BORDER_STRONG), 1.0f * scale_);
            drawText(g, rootCollapsed_ ? L"+" : L"−", *fonts_.sm,
                     Gdiplus::RectF((float)pm.left, (float)pm.top, (float)rw(pm), (float)rh(pm)),
                     rgb(theme::TEXT2), Gdiplus::StringAlignmentCenter);
            drawText(g, L"全部模型", *fonts_.sm,
                     Gdiplus::RectF((float)S(40), (float)y, (float)S(90), (float)rh(r)),
                     rgb(theme::TEXT), Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter);
            std::wstring totalText = formatInt((long long)project_.regions.size()) + L" 区域 · " +
                                     formatInt((long long)project_.entities.size()) + L" 实体";
            drawText(g, totalText, *fonts_.xs,
                     Gdiplus::RectF((float)S(132), (float)y, (float)S(100), (float)rh(r)),
                     rgb(theme::MUTED), Gdiplus::StringAlignmentFar);
            addHitRect(hits_, r, CMD_SIDEBAR_ROOT_TOGGLE);
            continue;
        }
        if (node.entity) {
            if (node.entityIndex < 0 || node.entityIndex >= (int)project_.entities.size()) continue;
            const Entity& e = project_.entities[(size_t)node.entityIndex];
            RECT r = makeRect(S(82), y, S(136), rowH - S(1));
            bool selected = selection_ == Selection::Entity &&
                            (selectedEntities_.count(e.id) || selectedId_ == e.id);
            bool hover = pointInRect(r, mouse_) || hoverCmd_ == CMD_SIDEBAR_ENTITY_BASE + node.entityIndex;
            if (selected) fillRoundRect(g, Gdiplus::RectF((float)r.left, (float)r.top, (float)rw(r), (float)rh(r)),
                                        7.0f * scale_, rgb(theme::ACCENT_SOFT));
            else if (hover) fillRoundRect(g, Gdiplus::RectF((float)r.left, (float)r.top, (float)rw(r), (float)rh(r)),
                                          7.0f * scale_, rgb(theme::SURFACE_SOFT));
            if (hover) {
                tooltipText_ = e.name + L"  ·  " + e.table + L"  ·  " + formatInt((int)e.columns.size()) + L" " + tr(L"个字段");
                tooltipAnchor_ = r;
            }
            Gdiplus::Pen branch(rgb(theme::BORDER), 1.0f * scale_);
            g.DrawLine(&branch, (float)S(76), (float)y, (float)S(76), (float)(y + rowH - S(3)));
            g.DrawLine(&branch, (float)S(76), (float)(y + S(12)), (float)S(82), (float)(y + S(12)));
            const Region* reg = findRegion(project_, e.regionId);
            Gdiplus::SolidBrush dot(reg ? fromHex(reg->color) : rgb(theme::ACCENT));
            g.FillEllipse(&dot, (float)S(88), (float)(y + S(11)), 6.0f * scale_, 6.0f * scale_);
            {
                RawTextScope raw; // entity name is data
                drawText(g, e.name, *fonts_.sm,
                         Gdiplus::RectF((float)S(100), (float)y, (float)S(96), (float)rh(r)),
                         selected ? rgb(theme::ACCENT) : rgb(theme::TEXT), Gdiplus::StringAlignmentNear,
                         Gdiplus::StringAlignmentCenter, false, true);
            }
            drawText(g, formatInt((int)e.columns.size()), *fonts_.xs,
                     Gdiplus::RectF((float)S(202), (float)y, (float)S(12), (float)rh(r)),
                     rgb(theme::FAINT), Gdiplus::StringAlignmentFar);
            addHitRect(hits_, r, CMD_SIDEBAR_ENTITY_BASE + node.entityIndex);
        } else {
            if (node.regionIndex < 0 || node.regionIndex >= (int)project_.regions.size()) continue;
            const Region& reg = project_.regions[(size_t)node.regionIndex];
            RECT r = makeRect(S(28), y, S(190), rowH - S(1));
            bool active = reg.id == activeRegionId_;
            bool hover = pointInRect(r, mouse_) || hoverCmd_ == CMD_REGION_BASE + node.regionIndex;
            if (active) fillRoundRect(g, Gdiplus::RectF((float)r.left, (float)r.top, (float)rw(r), (float)rh(r)),
                                      7.0f * scale_, rgb(theme::ACCENT_SOFT));
            else if (hover) fillRoundRect(g, Gdiplus::RectF((float)r.left, (float)r.top, (float)rw(r), (float)rh(r)),
                                          7.0f * scale_, rgb(theme::SURFACE_SOFT));
            if (hover) {
                tooltipText_ = reg.name + L" (" + reg.layer + L")  ·  " +
                               formatInt(entityCountInRegion(project_, reg.id)) + L" " + tr(L"实体");
                tooltipAnchor_ = r;
            }
            bool collapsed = collapsedRegions_.count(reg.id) > 0;
            RECT pm = makeRect(S(32), y + S(5), S(18), S(18));
            fillRoundRect(g, Gdiplus::RectF((float)pm.left, (float)pm.top, (float)rw(pm), (float)rh(pm)),
                          4.0f * scale_, rgb(theme::SURFACE));
            strokeRoundRect(g, Gdiplus::RectF((float)pm.left, (float)pm.top, (float)rw(pm), (float)rh(pm)),
                            4.0f * scale_, rgb(theme::BORDER_STRONG), 1.0f * scale_);
            drawText(g, collapsed ? L"+" : L"−", *fonts_.sm,
                     Gdiplus::RectF((float)pm.left, (float)pm.top, (float)rw(pm), (float)rh(pm)),
                     rgb(theme::TEXT2), Gdiplus::StringAlignmentCenter);
            Gdiplus::SolidBrush dot(fromHex(reg.color));
            g.FillEllipse(&dot, (float)S(56), (float)(y + S(12)), 6.0f * scale_, 6.0f * scale_);
            std::wstring regionText = reg.name + L" (" + reg.layer + L")";
            {
                RawTextScope raw; // region name is data
                drawText(g, regionText, *fonts_.sm,
                         Gdiplus::RectF((float)S(68), (float)y, (float)S(112), (float)rh(r)),
                         active ? rgb(theme::ACCENT) : rgb(theme::TEXT2), Gdiplus::StringAlignmentNear,
                         Gdiplus::StringAlignmentCenter, false, true);
            }
            drawText(g, formatInt(entityCountInRegion(project_, reg.id)), *fonts_.sm,
                     Gdiplus::RectF((float)S(184), (float)y, (float)S(30), (float)rh(r)),
                     rgb(theme::MUTED), Gdiplus::StringAlignmentFar);
            addHitRect(hits_, r, CMD_REGION_BASE + node.regionIndex);
            addHitRect(hits_, makeRect(S(32), y + S(5), S(18), S(18)), CMD_SIDEBAR_TOGGLE_BASE + node.regionIndex);
        }
    }

    if (query_.empty() && project_.regions.empty()) {
        drawText(g, L"暂无区域，点击上方 + 创建", *fonts_.xs,
                 Gdiplus::RectF((float)S(20), (float)(listY + rowH + S(14)), (float)S(212), (float)S(20)),
                 rgb(theme::MUTED), Gdiplus::StringAlignmentCenter);
    }

    if (nodes.empty()) {
        std::wstring line1 = searching ? L"没有匹配的实体" : L"尚未创建区域";
        std::wstring line2 = searching ? L"试试实体名、表名或字段名" : L"点击右上角 + 自定义\n分层名称与识别色";
        drawText(g, line1, *fonts_.base, Gdiplus::RectF((float)S(20), (float)(listY + S(28)), (float)S(212), (float)S(24)),
                 rgb(theme::TEXT2), Gdiplus::StringAlignmentCenter);
        drawText(g, line2, *fonts_.sm, Gdiplus::RectF((float)S(20), (float)(listY + S(56)), (float)S(212), (float)S(48)),
                 rgb(theme::MUTED), Gdiplus::StringAlignmentCenter, Gdiplus::StringAlignmentNear, true);
    }

    if (maxScroll > 0) {
        RECT track = sidebarTrackRect();
        fillRoundRect(g, Gdiplus::RectF((float)track.left, (float)track.top, (float)rw(track), (float)rh(track)),
                      4.0f * scale_, rgb(0xEEF2F8));
        int th = sidebarThumbHeight();
        int ty = sidebarThumbTop();
        fillRoundRect(g, Gdiplus::RectF((float)track.left, (float)ty, (float)rw(track), (float)th),
                      4.0f * scale_, rgb(0xAEBBD0));
        addHitRect(hits_, track, CMD_SIDEBAR_SCROLL);
    }
}

void App::paintCanvas(Gdiplus::Graphics& g) {
    const Region* active = activeRegionId_.empty() ? nullptr : findRegion(project_, activeRegionId_);
    RECT content = contentRect();
    RECT frame = canvasFrameRect();
    RECT view = canvasViewRect();
    Gdiplus::RectF contentF((float)content.left, (float)content.top, (float)(content.right - content.left), (float)(content.bottom - content.top));
    Gdiplus::RectF frameF((float)frame.left, (float)frame.top, (float)(frame.right - frame.left), (float)(frame.bottom - frame.top));
    fillRect(g, contentF, rgb(theme::BG));
    fillRect(g, frameF, rgb(theme::CANVAS));
    Gdiplus::Pen framePen(rgb(theme::BORDER_STRONG), 1.0f * scale_);
    g.DrawRectangle(&framePen, frameF);

    double step = 24.0 * zoom_;
    if (step < 13.0) step *= 2.0;
    double originX = view.left + panX_;
    double originY = view.top + panY_;
    int firstX = (int)std::floor((view.left - originX) / step);
    int lastX = (int)std::ceil((view.right - originX) / step);
    int firstY = (int)std::floor((view.top - originY) / step);
    int lastY = (int)std::ceil((view.bottom - originY) / step);
    Gdiplus::Pen minorPen(rgb(0xE5EBF4), 1.0f);
    Gdiplus::Pen majorPen(rgb(0xD8E1EE), 1.0f);
    for (int i = firstX; i <= lastX; ++i) {
        double x = originX + i * step;
        Gdiplus::Pen* pen = (i % 5 == 0) ? &majorPen : &minorPen;
        g.DrawLine(pen, (float)x, (float)view.top, (float)x, (float)view.bottom);
    }
    for (int i = firstY; i <= lastY; ++i) {
        double y = originY + i * step;
        Gdiplus::Pen* pen = (i % 5 == 0) ? &majorPen : &minorPen;
        g.DrawLine(pen, (float)view.left, (float)y, (float)view.right, (float)y);
    }

    if (!active) {
        paintEmptyState(g, view);
        return;
    }

    Gdiplus::GraphicsState savedState = g.Save();
    g.TranslateTransform((float)(view.left + panX_), (float)(view.top + panY_));
    g.ScaleTransform((float)zoom_, (float)zoom_);
    g.SetClip(Gdiplus::RectF((float)(-panX_ / zoom_), (float)(-panY_ / zoom_),
                             (float)((view.right - view.left) / zoom_),
                             (float)((view.bottom - view.top) / zoom_)),
              Gdiplus::CombineModeReplace);

    for (const auto& rel : project_.relations) {
        if (!isRelationVisible(rel)) continue;
        bool selected = selection_ == Selection::Relation && selectedId_ == rel.id;
        paintRelation(g, rel, selected);
    }
    for (int i = 0; i < (int)project_.entities.size(); ++i) {
        const Entity& e = project_.entities[i];
        if (e.regionId != active->id) continue;
        const Region* reg = findRegion(project_, e.regionId);
        if (!reg) continue;
        RECT wr = entityWorldRect(e);
        RECT screenR = worldRectToScreen(wr);
        if (screenR.right < view.left || screenR.left > view.right ||
            screenR.bottom < view.top || screenR.top > view.bottom) continue;
        bool selected = selection_ == Selection::Entity &&
                        (selectedEntities_.count(e.id) || selectedId_ == e.id);
        bool hovered = (hoverCmd_ == CMD_ENTITY_BASE + i);
        paintEntityCard(g, e, *reg, wr, selected, hovered);
        if (selected || hovered) paintMiniPorts(g, e, wr, selected);
    }
    g.Restore(savedState);

    for (int i = 0; i < (int)project_.entities.size(); ++i) {
        if (project_.entities[i].regionId != active->id) continue;
        RECT r = worldRectToScreen(entityWorldRect(project_.entities[i]));
        if (r.right < view.left || r.left > view.right || r.bottom < view.top || r.top > view.bottom) continue;
        RECT hitRect{};
        if (!IntersectRect(&hitRect, &r, &view)) continue;
        addHitRect(hits_, hitRect, CMD_ENTITY_BASE + i);
    }

    for (int i = 0; i < (int)project_.entities.size(); ++i) {
        const Entity& e = project_.entities[i];
        if (e.regionId != active->id) continue;
        RECT card = worldRectToScreen(entityWorldRect(e));
        if (card.right < view.left || card.left > view.right || card.bottom < view.top || card.top > view.bottom) continue;
        int rows = entityRowCount(e);
        int rowH = project_.level == ModelLevel::Physical ? 34 : 26;
        std::vector<const Column*> ordered;
        for (const auto& c : e.columns) if (c.pk) ordered.push_back(&c);
        for (const auto& c : e.columns) if (!c.pk) ordered.push_back(&c);
        int fieldLeft = card.left + (int)std::lround(S(8) * zoom_);
        int fieldWidth = rw(card) - (int)std::lround(S(16) * zoom_);
        int fieldTop = card.top + (int)std::lround(S(56) * zoom_);
        int fieldRowH = (int)std::lround(S(rowH) * zoom_);
        for (int row = 0; row < rows && row < (int)ordered.size(); ++row) {
            const Column* c = ordered[(size_t)row];
            int colIndex = (int)(c - e.columns.data());
            RECT fr = makeRect(fieldLeft, fieldTop + row * fieldRowH, fieldWidth, fieldRowH);
            RECT fh{};
            if (!IntersectRect(&fh, &fr, &view)) continue;
            addHitRect(hits_, fh, CMD_CANVAS_FIELD_BASE + i, colIndex);
        }
    }

    if (dragMode_ == DragMode::Relation) {
        const Entity* src = findEntity(project_, relationSourceId_);
        if (src) {
            Gdiplus::GraphicsState dragState = g.Save();
            g.SetClip(Gdiplus::RectF((float)view.left, (float)view.top,
                                     (float)(view.right - view.left), (float)(view.bottom - view.top)),
                      Gdiplus::CombineModeReplace);
            POINT p = entityPortScreen(*src, true);
            Gdiplus::Pen pen(rgb(theme::ACCENT), 2.0f * scale_);
            pen.SetDashStyle(Gdiplus::DashStyleDash);
            g.DrawLine(&pen, (float)p.x, (float)p.y, (float)relationDragPoint_.x, (float)relationDragPoint_.y);
            Gdiplus::SolidBrush dot(rgb(theme::ACCENT));
            g.FillEllipse(&dot, (float)relationDragPoint_.x - 4 * scale_, (float)relationDragPoint_.y - 4 * scale_,
                          8.0f * scale_, 8.0f * scale_);
            g.Restore(dragState);
        }
    }
    if (dragMode_ == DragMode::Marquee) {
        Gdiplus::RectF mr((float)marquee_.left, (float)marquee_.top,
                          (float)(marquee_.right - marquee_.left), (float)(marquee_.bottom - marquee_.top));
        fillRoundRect(g, mr, 2.0f * scale_, rgb(theme::ACCENT, 24));
        Gdiplus::Pen pen(rgb(theme::ACCENT), 1.0f * scale_);
        pen.SetDashStyle(Gdiplus::DashStyleDash);
        g.DrawRectangle(&pen, mr);
    }

    if (entityCountInRegion(project_, active->id) == 0) paintEmptyState(g, view);

    int pw = S(188), ph = S(36);
    RECT pill = makeRect(view.left + S(20), view.bottom - ph - S(16), pw, ph);
    drawSoftShadow(g, Gdiplus::RectF((float)pill.left, (float)pill.top, (float)pw, (float)ph), 9.0f * scale_, 5);
    fillRoundRect(g, Gdiplus::RectF((float)pill.left, (float)pill.top, (float)pw, (float)ph), 9.0f * scale_, rgb(theme::SURFACE));
    strokeRoundRect(g, Gdiplus::RectF((float)pill.left, (float)pill.top, (float)pw, (float)ph), 9.0f * scale_, rgb(theme::BORDER), 1.0f * scale_);
    RECT minus = makeRect(pill.left, pill.top, S(36), ph);
    RECT plus = makeRect(pill.left + S(36) + S(66), pill.top, S(36), ph);
    RECT fit = makeRect(pill.left + S(138), pill.top, S(50), ph);
    drawIcon(g, Icon::Min, Gdiplus::RectF((float)minus.left + 12 * scale_, (float)minus.top + 10 * scale_, (float)S(16), (float)S(16)),
             rgb(theme::TEXT2), 1.8f * scale_);
    drawText(g, formatInt((long long)std::lround(zoom_ * 100)) + L"%", *fonts_.boldSm,
             Gdiplus::RectF((float)pill.left + 36 * scale_, (float)pill.top, (float)S(66), (float)ph), rgb(theme::TEXT2),
             Gdiplus::StringAlignmentCenter);
    drawIcon(g, Icon::Plus, Gdiplus::RectF((float)plus.left + 12 * scale_, (float)plus.top + 10 * scale_, (float)S(16), (float)S(16)),
             rgb(theme::TEXT2), 1.8f * scale_);
    drawText(g, L"适应", *fonts_.xs, Gdiplus::RectF((float)fit.left, (float)fit.top, (float)(fit.right - fit.left), (float)ph),
             rgb(theme::ACCENT), Gdiplus::StringAlignmentCenter);
    addHitRect(hits_, minus, CMD_CANVAS_ZOOM_OUT);
    addHitRect(hits_, plus, CMD_CANVAS_ZOOM_IN);
    addHitRect(hits_, fit, CMD_CANVAS_FIT);
}

void App::paintEntityCard(Gdiplus::Graphics& g, const Entity& e, const Region& region, const RECT& rect,
                          bool selected, bool hovered) {
    Gdiplus::RectF r((float)rect.left, (float)rect.top, (float)(rect.right - rect.left), (float)(rect.bottom - rect.top));
    if (dragMode_ == DragMode::None) drawSoftShadow(g, r, 12.0f * scale_, 6);
    auto safeColor = [](const std::wstring& hex, const Gdiplus::Color& fallback) {
        if (hex.size() == 7 && hex[0] == L'#') return fromHex(hex);
        return fallback;
    };
    Gdiplus::Color cardFill = safeColor(e.cardColor, rgb(theme::SURFACE));
    Gdiplus::Color textColor = safeColor(e.fontColor, rgb(theme::TEXT));
    Gdiplus::Color mutedColor = e.fontColor.empty() ? rgb(theme::MUTED)
        : Gdiplus::Color(175, textColor.GetR(), textColor.GetG(), textColor.GetB());
    bool customFill = !e.cardColor.empty();
    fillRoundRect(g, r, 12.0f * scale_, cardFill);
    Gdiplus::Color border = selected ? rgb(theme::ACCENT) : (hovered ? fromHex(region.color) : rgb(0x64748B));
    strokeRoundRect(g, r, 12.0f * scale_, border, (selected ? 2.0f : (hovered ? 1.5f : 1.0f)) * scale_);
    fillRect(g, Gdiplus::RectF(r.X + 12 * scale_, r.Y, rw(r) - 24 * scale_, 3.0f * scale_), fromHex(region.color));

    // header icon
    Gdiplus::RectF iconBox(r.X + 14 * scale_, r.Y + 14 * scale_, 28.0f * scale_, 28.0f * scale_);
    fillRoundRect(g, iconBox, 8.0f * scale_, fromHex(blendHexText(region.color, 88)));
    drawIcon(g, Icon::Table, Gdiplus::RectF(iconBox.X + 6 * scale_, iconBox.Y + 6 * scale_, iconBox.Width - 12 * scale_, iconBox.Height - 12 * scale_),
             fromHex(region.color), 1.5f * scale_);

    int rightBadge = (int)(r.X + rw(r) - 16 * scale_);
    if (project_.level == ModelLevel::Physical && e.partition.enabled) {
        Gdiplus::RectF pill((float)rightBadge - 42.0f * scale_, r.Y + 14 * scale_, 42.0f * scale_, 19.0f * scale_);
        fillRoundRect(g, pill, 5.0f * scale_, rgb(theme::SUCCESS_SOFT));
        drawText(g, L"分区", *fonts_.xs, pill, rgb(theme::SUCCESS), Gdiplus::StringAlignmentCenter);
        rightBadge -= (int)(48 * scale_);
    }
    int pkCount = primaryKeyCount(e);
    if (project_.level != ModelLevel::Concept && pkCount > 0) {
        Gdiplus::RectF pill((float)rightBadge - 38.0f * scale_, r.Y + 14 * scale_, 38.0f * scale_, 19.0f * scale_);
        fillRoundRect(g, pill, 5.0f * scale_, rgb(0xFEF3C7));
        drawText(g, L"PK " + formatInt(pkCount), *fonts_.xs, pill, rgb(0xB45309), Gdiplus::StringAlignmentCenter);
        rightBadge -= (int)(44 * scale_);
    }
    // Fallback captions are UI text; resolve them before entering raw mode.
    const std::wstring logicalFallback = tr(L"逻辑实体");
    const std::wstring conceptFallback = tr(L"概念实体");
    {
        RawTextScope raw; // entity name / table / description are data
        drawText(g, e.name, *fonts_.boldMd, Gdiplus::RectF(r.X + 52 * scale_, r.Y + 10 * scale_,
                                                           (float)(rightBadge - S(52)) - r.X, (float)S(22)),
                 textColor, Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter, false, true);
        std::wstring subtitle;
        if (project_.level == ModelLevel::Physical) subtitle = e.table;
        else if (project_.level == ModelLevel::Logical) subtitle = e.comment.empty() ? logicalFallback : e.comment;
        else subtitle = e.comment.empty() ? conceptFallback : e.comment;
        drawText(g, subtitle, project_.level == ModelLevel::Physical ? *fonts_.monoSm : *fonts_.sm,
                 Gdiplus::RectF(r.X + 52 * scale_, r.Y + 30 * scale_,
                                (float)(rightBadge - S(52)) - r.X, (float)S(18)),
                 mutedColor, Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter, false, true);
    }

    Gdiplus::Pen sep(rgb(theme::BORDER), 1.0f * scale_);
    g.DrawLine(&sep, r.X + 12 * scale_, r.Y + (float)S(54), r.X + rw(r) - 12 * scale_, r.Y + (float)S(54));

    // Field-list fold toggle (top-right of the card header). Keep it visible
    // while folded even if fields dropped to <=3, otherwise it cannot unfold.
    bool foldedCard = collapsedCards_.count(e.id) > 0;
    if ((int)e.columns.size() > 3 || foldedCard) {
        drawIcon(g, foldedCard ? Icon::ChevronRight : Icon::ChevronDown,
                 Gdiplus::RectF(r.X + rw(r) - 27 * scale_, r.Y + 6 * scale_,
                                12 * scale_, 12 * scale_),
                 rgb(theme::MUTED), 1.4f * scale_);
    }

    int rows = entityRowCount(e);
    int rowH = project_.level == ModelLevel::Physical ? 34 : 26;
    int rowY = (int)(r.Y + 56 * scale_);
    std::vector<const Column*> ordered;
    ordered.reserve(e.columns.size());
    for (const auto& c : e.columns) if (c.pk) ordered.push_back(&c);
    int pkShown = std::min((int)ordered.size(), rows);
    for (const auto& c : e.columns) if (!c.pk) ordered.push_back(&c);
    for (int i = 0; i < rows; ++i) {
        const Column& c = *ordered[(size_t)i];
        Gdiplus::RectF row(r.X + 8 * scale_, (float)rowY, rw(r) - 16 * scale_, (float)(rowH * scale_));
        if (i % 2 == 1) {
            if (customFill) fillRoundRect(g, row, 5.0f * scale_, Gdiplus::Color(16, 0, 0, 0));
            else fillRoundRect(g, row, 5.0f * scale_, rgb(0xFAFBFE));
        }
        bool fieldSelected = selectedFieldEntityId_ == e.id && selectedFieldColumnId_ == c.id;
        if (fieldSelected) {
            fillRoundRect(g, row, 5.0f * scale_, rgb(theme::ACCENT_SOFT));
            strokeRoundRect(g, row, 5.0f * scale_, rgb(theme::ACCENT), 1.5f * scale_);
        }
        if (c.pk) {
            drawIcon(g, Icon::Key, Gdiplus::RectF(row.X + 6 * scale_, row.Y + (rowH - 12) * scale_ / 2.0f, 12.0f * scale_, 12.0f * scale_),
                     rgb(0xD4A017), 1.5f * scale_);
        } else {
            Gdiplus::SolidBrush dot(rgb(theme::BORDER_STRONG));
            g.FillEllipse(&dot, row.X + 10 * scale_, row.Y + (rowH - 4) * scale_ / 2.0f, 4.0f * scale_, 4.0f * scale_);
        }
        std::wstring compact = lower(columnCardType(c)); // types shown lower-case on the canvas
        Gdiplus::Color rowText = safeColor(c.color, textColor);
        Gdiplus::Color rowMuted = c.color.empty() ? mutedColor
            : Gdiplus::Color(190, rowText.GetR(), rowText.GetG(), rowText.GetB());
        RawTextScope raw; // field name / type / code are data
        if (project_.level == ModelLevel::Concept) {
            drawText(g, c.name, *fonts_.base, Gdiplus::RectF(row.X + 26 * scale_, row.Y, row.Width - 36 * scale_, row.Height),
                     rowText, Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter, false, true);
        } else if (project_.level == ModelLevel::Logical) {
            drawText(g, c.name, *fonts_.base, Gdiplus::RectF(row.X + 26 * scale_, row.Y, row.Width - 120 * scale_, row.Height),
                     rowText, Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter, false, true);
            drawText(g, compact, *fonts_.xs, Gdiplus::RectF(row.X + row.Width - 120 * scale_, row.Y, 112.0f * scale_, row.Height),
                     rowText, Gdiplus::StringAlignmentFar);
        } else {
            drawText(g, c.name, *fonts_.base, Gdiplus::RectF(row.X + 26 * scale_, row.Y,
                                                             row.Width - 140 * scale_, 20.0f * scale_),
                     rowText, Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter, false, true);
            drawText(g, compact, *fonts_.xs, Gdiplus::RectF(row.X + row.Width - 132 * scale_, row.Y + 2 * scale_,
                                                             124.0f * scale_, 16.0f * scale_),
                     rowText, Gdiplus::StringAlignmentFar);
            drawText(g, c.code, *fonts_.monoSm, Gdiplus::RectF(row.X + 26 * scale_, row.Y + 19 * scale_,
                                                               row.Width - 148 * scale_, 15.0f * scale_),
                     rowText, Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter, false, true);
        }
        rowY += S(rowH);
    }
    if (pkShown > 0 && pkShown < rows) {
        float dividerY = (float)(r.Y + 56 * scale_ + pkShown * rowH * scale_);
        Gdiplus::Pen pkLine(rgb(0x475569), 1.4f * scale_);
        g.DrawLine(&pkLine, r.X + 26 * scale_, dividerY, r.X + rw(r) - 14 * scale_, dividerY);
    }
    // Folded cards summarise the hidden field list.
    bool folded = collapsedCards_.count(e.id) > 0;
    if (folded && !e.columns.empty()) {
        drawText(g, formatInt((int)e.columns.size()) + L" " + tr(L"个字段"), *fonts_.xs,
                 Gdiplus::RectF(r.X + 30 * scale_, (float)rowY, rw(r) - 46 * scale_, 20.0f * scale_),
                 rgb(theme::ACCENT));
    }
}

void App::paintMiniPorts(Gdiplus::Graphics& g, const Entity& e, const RECT& card, bool selected) {
    (void)e;
    (void)selected;
    float cy = (card.top + card.bottom) / 2.0f;
    for (int side = 0; side < 2; ++side) {
        float cx = side == 0 ? (float)card.left : (float)card.right;
        Gdiplus::SolidBrush outer(rgb(0xFFFFFF));
        g.FillEllipse(&outer, cx - 7 * scale_, cy - 7 * scale_, 14 * scale_, 14 * scale_);
        Gdiplus::SolidBrush inner(rgb(theme::ACCENT));
        g.FillEllipse(&inner, cx - 5 * scale_, cy - 5 * scale_, 10 * scale_, 10 * scale_);
    }
}

void App::paintRelation(Gdiplus::Graphics& g, const Relation& rel, bool selected) {
    Gdiplus::PointF p0, p1, p2, p3;
    if (!relationCurve(rel, p0, p1, p2, p3)) return;
    Gdiplus::Color color = selected ? rgb(theme::ACCENT) : rgb(0x8FA0B8);
    Gdiplus::Pen pen(color, (selected ? 2.6f : 1.6f) * scale_);
    pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
    if (!rel.generateFk) pen.SetDashStyle(Gdiplus::DashStyleDash);
    g.DrawBezier(&pen, p0, p1, p2, p3);

    auto markEnd = [&](const Gdiplus::PointF& p, const Gdiplus::PointF& toward, Cardinality card) {
        float dx = toward.X - p.X, dy = toward.Y - p.Y;
        float len = std::sqrt(dx * dx + dy * dy);
        if (len < 0.001f) return;
        dx /= len; dy /= len;
        float nx = -dy, ny = dx;
        float baseX = p.X + dx * 12 * scale_;
        float baseY = p.Y + dy * 12 * scale_;
        if (card == Cardinality::OneToOne) {
            g.DrawLine(&pen, p.X + nx * 6 * scale_, p.Y + ny * 6 * scale_, p.X - nx * 6 * scale_, p.Y - ny * 6 * scale_);
        } else {
            g.DrawLine(&pen, p.X, p.Y, baseX + nx * 6 * scale_, baseY + ny * 6 * scale_);
            g.DrawLine(&pen, p.X, p.Y, baseX, baseY);
            g.DrawLine(&pen, p.X, p.Y, baseX - nx * 6 * scale_, baseY - ny * 6 * scale_);
        }
    };
    markEnd(p0, p1, rel.cardinality == Cardinality::ManyToMany ? Cardinality::ManyToMany : Cardinality::OneToOne);
    markEnd(p3, p2, rel.cardinality == Cardinality::OneToOne ? Cardinality::OneToOne : Cardinality::ManyToMany);

    Gdiplus::PointF mid = bezierPoint(p0, p1, p2, p3, 0.5f);
    RawTextScope rawRelation; // relation name is data; measure and draw raw
    std::wstring label = cardinalityShort(rel.cardinality);
    if (selected) {
        std::wstring nm = relationDisplayName(project_, rel);
        if (!nm.empty()) label = nm + L"  ·  " + label;
    }
    Gdiplus::SizeF sz = measureText(g, label, *fonts_.xs, 400.0f);
    float w = sz.Width + 12 * scale_;
    float h = 19 * scale_;
    Gdiplus::RectF pill(mid.X - w / 2, mid.Y - h / 2, w, h);
    fillRoundRect(g, pill, 6.0f * scale_, rgb(theme::SURFACE));
    strokeRoundRect(g, pill, 6.0f * scale_, selected ? rgb(theme::ACCENT) : rgb(theme::BORDER), 1.0f * scale_);
    drawText(g, label, *fonts_.xs, pill, selected ? rgb(theme::ACCENT) : rgb(theme::TEXT2), Gdiplus::StringAlignmentCenter);
}

bool App::relationCurve(const Relation& r, Gdiplus::PointF& p0, Gdiplus::PointF& p1,
                        Gdiplus::PointF& p2, Gdiplus::PointF& p3) const {
    const Entity* a = findEntity(project_, r.sourceId);
    const Entity* b = findEntity(project_, r.targetId);
    if (!a || !b) return false;
    RECT ra = entityWorldRect(*a);
    RECT rb = entityWorldRect(*b);
    float acx = (ra.left + ra.right) / 2.0f, acy = (ra.top + ra.bottom) / 2.0f;
    float bcx = (rb.left + rb.right) / 2.0f, bcy = (rb.top + rb.bottom) / 2.0f;
    float dx = bcx - acx, dy = bcy - acy;
    if (std::fabs(dx) > std::fabs(dy) * 0.7f) {
        bool right = dx >= 0;
        p0 = Gdiplus::PointF(right ? (float)ra.right : (float)ra.left, acy);
        p3 = Gdiplus::PointF(right ? (float)rb.left : (float)rb.right, bcy);
        float bend = std::max(40.0f * scale_, std::fabs(dx) * 0.42f);
        p1 = Gdiplus::PointF(p0.X + (right ? bend : -bend), p0.Y);
        p2 = Gdiplus::PointF(p3.X - (right ? bend : -bend), p3.Y);
    } else {
        bool down = dy >= 0;
        p0 = Gdiplus::PointF(acx, down ? (float)ra.bottom : (float)ra.top);
        p3 = Gdiplus::PointF(bcx, down ? (float)rb.top : (float)rb.bottom);
        float gap = std::fabs(p3.Y - p0.Y);
        float bend = std::max(6.0f * scale_, std::min(36.0f * scale_, gap * 0.35f));
        p1 = Gdiplus::PointF(p0.X, p0.Y + (down ? bend : -bend));
        p2 = Gdiplus::PointF(p3.X, p3.Y - (down ? bend : -bend));
    }
    return true;
}

Gdiplus::PointF App::bezierPoint(const Gdiplus::PointF& p0, const Gdiplus::PointF& p1,
                                 const Gdiplus::PointF& p2, const Gdiplus::PointF& p3, float t) {
    float u = 1.0f - t;
    float x = u * u * u * p0.X + 3 * u * u * t * p1.X + 3 * u * t * t * p2.X + t * t * t * p3.X;
    float y = u * u * u * p0.Y + 3 * u * u * t * p1.Y + 3 * u * t * t * p2.Y + t * t * t * p3.Y;
    return Gdiplus::PointF(x, y);
}

void App::paintStatusbar(Gdiplus::Graphics& g) {
    RECT sr = statusRect();
    fillRect(g, Gdiplus::RectF((float)sr.left, (float)sr.top, (float)(sr.right - sr.left), (float)(sr.bottom - sr.top)),
             rgb(theme::SURFACE));
    Gdiplus::Pen line(rgb(theme::BORDER), 1.0f);
    g.DrawLine(&line, (float)sr.left, (float)sr.top, (float)sr.right, (float)sr.top);
    Gdiplus::SolidBrush dot(rgb(theme::SUCCESS));
    g.FillEllipse(&dot, (float)S(18), (float)(sr.top + S(11)), 6.0f * scale_, 6.0f * scale_);
    drawText(g, statusHint_.empty() ? L"就绪" : statusHint_, *fonts_.xs,
             Gdiplus::RectF((float)S(32), (float)sr.top, (float)S(300), (float)S(STATUS_H)), rgb(theme::TEXT2));
    bool hasPath = !filePath_.empty();
    std::wstring path = hasPath
        ? filePath_
        : tr(demoMode_ ? L"示例模型 · 可另存为 .dmt" : L"未命名模型 · 可另存为 .dmt");
    if (hasPath) {
        RawTextScope rawPath; // file path is data
        drawText(g, path, *fonts_.xs, Gdiplus::RectF((float)S(340), (float)sr.top,
                                                     (float)std::max(100, width_ - S(340 + 430)), (float)S(STATUS_H)),
                 rgb(theme::MUTED), Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter, false, true);
    } else {
        drawText(g, path, *fonts_.xs, Gdiplus::RectF((float)S(340), (float)sr.top,
                                                     (float)std::max(100, width_ - S(340 + 430)), (float)S(STATUS_H)),
                 rgb(theme::MUTED), Gdiplus::StringAlignmentNear, Gdiplus::StringAlignmentCenter, false, true);
    }
    std::wstring stats = formatInt((long long)project_.regions.size()) + L" 区域 · " +
                         formatInt((long long)project_.entities.size()) + L" 实体 · " +
                         formatInt((long long)project_.relations.size()) + L" 关系 · " +
                         levelLabel(project_.level) + L" · " +
                         formatInt((long long)std::lround(zoom_ * 100)) + L"%";
    drawText(g, stats, *fonts_.xs, Gdiplus::RectF((float)width_ - S(410), (float)sr.top,
                                                  (float)S(394), (float)S(STATUS_H)),
             rgb(theme::MUTED), Gdiplus::StringAlignmentFar);
    if (dirty_) {
        drawText(g, L"● 未保存", *fonts_.xs, Gdiplus::RectF((float)width_ - S(520), (float)sr.top,
                                                            (float)S(100), (float)S(STATUS_H)),
                 rgb(theme::WARNING), Gdiplus::StringAlignmentFar);
    }
}

void App::paintToast(Gdiplus::Graphics& g) {
    if (toast_.empty() || (LONG)(GetTickCount() - toastUntil_) >= 0) return;
    Gdiplus::SizeF sz = measureText(g, toast_, *fonts_.base, (float)S(600));
    int w = std::min(S(620), (int)sz.Width + S(76));
    int h = S(42);
    int x = (width_ - w) / 2;
    int y = height_ - S(STATUS_H) - h - S(18);
    Gdiplus::RectF r((float)x, (float)y, (float)w, (float)h);
    drawSoftShadow(g, r, 10.0f * scale_, 6);
    fillRoundRect(g, r, 10.0f * scale_, toastError_ ? rgb(0x7F1D1D) : rgb(0x111C2E));
    drawIcon(g, toastError_ ? Icon::Warning : Icon::Check,
             Gdiplus::RectF((float)x + 16 * scale_, (float)y + 13 * scale_, (float)S(16), (float)S(16)),
             toastError_ ? rgb(0xFECACA) : rgb(0x86EFAC), 1.6f * scale_);
    drawText(g, toast_, *fonts_.base, Gdiplus::RectF((float)x + 42 * scale_, (float)y,
                                                     (float)w - 54 * scale_, (float)h), rgb(0xF8FAFC));
}

void App::paintTooltip(Gdiplus::Graphics& g) {
    if (tooltipText_.empty()) return;
    // tooltipText_ may be raw model data (entity/region names) or a
    // pre-translated UI caption; measure and draw with translation off so the
    // bubble always matches the painted string.
    Gdiplus::SizeF sz;
    {
        RawTextScope raw;
        sz = measureText(g, tooltipText_, *fonts_.sm, 500.0f);
    }
    int w = (int)sz.Width + S(20);
    int h = S(26);
    int x = tooltipAnchor_.left + (tooltipAnchor_.right - tooltipAnchor_.left - w) / 2;
    int y = tooltipAnchor_.bottom + S(6);
    x = std::max(S(8), std::min(x, width_ - w - S(8)));
    if (y + h > height_ - S(STATUS_H) - S(4)) y = tooltipAnchor_.top - h - S(6);
    Gdiplus::RectF r((float)x, (float)y, (float)w, (float)h);
    drawSoftShadow(g, r, 8.0f * scale_, 4);
    fillRoundRect(g, r, 6.0f * scale_, rgb(0x111C2E));
    {
        RawTextScope raw; // tooltip holds entity name / table (data)
        drawText(g, tooltipText_, *fonts_.sm, r, rgb(0xF8FAFC), Gdiplus::StringAlignmentCenter);
    }
}

void App::paintEmptyState(Gdiplus::Graphics& g, const RECT& view) {
    const Region* active = activeRegionId_.empty() ? nullptr : findRegion(project_, activeRegionId_);
    int w = S(470), h = S(232);
    int x = view.left + (view.right - view.left - w) / 2;
    int y = view.top + (view.bottom - view.top - h) / 2;
    Gdiplus::RectF r((float)x, (float)y, (float)w, (float)h);
    drawSoftShadow(g, r, 16.0f * scale_, 10);
    fillRoundRect(g, r, 16.0f * scale_, rgb(theme::SURFACE));
    strokeRoundRect(g, r, 16.0f * scale_, rgb(theme::BORDER), 1.0f * scale_);
    Gdiplus::RectF icon((float)x + (w - S(52)) / 2.0f, (float)y + S(24), 52.0f * scale_, 52.0f * scale_);
    fillRoundRect(g, icon, 15.0f * scale_, active ? rgb(theme::ACCENT_SOFT) : rgb(theme::SURFACE_SOFT));
    drawIcon(g, active ? Icon::Table : Icon::Layers,
             Gdiplus::RectF(icon.X + S(14), icon.Y + S(14), (float)S(24), (float)S(24)),
             active ? rgb(theme::ACCENT) : rgb(theme::TEXT2), 1.8f * scale_);
    drawText(g, active ? L"当前区域还没有实体" : L"创建第一个分层区域",
             *fonts_.boldXl, Gdiplus::RectF((float)x, (float)y + S(86), (float)w, (float)S(30)),
             rgb(theme::TEXT), Gdiplus::StringAlignmentCenter);
    std::wstring desc = active
        ? L"在「" + active->name + L"」中创建实体，双击实体即可编辑字段与属性。"
        : L"区域完全自定义，可自由命名 ODS、明细层、汇总层、财务域等分层。";
    drawText(g, desc, *fonts_.sm,
             Gdiplus::RectF((float)x + S(34), (float)y + S(120), (float)w - S(68), (float)S(42)),
             rgb(theme::MUTED), Gdiplus::StringAlignmentCenter, Gdiplus::StringAlignmentNear, true);
    int btnW = S(160), btnH = S(38);
    RECT btn = makeRect(x + (w - btnW) / 2, y + S(176), btnW, btnH);
    fillRoundRect(g, Gdiplus::RectF((float)btn.left, (float)btn.top, (float)(btn.right - btn.left), (float)(btn.bottom - btn.top)),
                  8.0f * scale_, rgb(pointInRect(btn, mouse_) ? theme::ACCENT_HOVER : theme::ACCENT));
    drawIcon(g, Icon::Plus, Gdiplus::RectF((float)btn.left + S(20), (float)btn.top + S(11),
                                          (float)S(16), (float)S(16)), rgb(0xFFFFFF), 1.6f * scale_);
    drawText(g, active ? L"新建实体" : L"新建区域", *fonts_.boldSm,
             Gdiplus::RectF((float)btn.left + S(44), (float)btn.top,
                            (float)(btn.right - btn.left) - S(50), (float)(btn.bottom - btn.top)), rgb(0xFFFFFF));
    addHitRect(hits_, btn, active ? CMD_MODEL_NEW_ENTITY : CMD_REGION_ADD);
}

} // namespace dm
