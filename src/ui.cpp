#include "ui.h"
#include "lang.h"
#include "util.h"
#include <commctrl.h>
#include <windowsx.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace dm {

namespace {

HINSTANCE g_instance = nullptr;
const wchar_t* kPopupClass = L"Data Model Management ToolPopupMenu";
const wchar_t* kDialogClass = L"Data Model Management ToolDialog";
bool g_classesReady = false;

LRESULT CALLBACK PopupWndProc(HWND, UINT, WPARAM, LPARAM);

std::unique_ptr<Gdiplus::Font> makeFont(Gdiplus::FontFamily* family, float px, int style) {
    return std::make_unique<Gdiplus::Font>(family, px, style, Gdiplus::UnitPixel);
}

void addRoundPath(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& r, float radius) {
    float rr = std::min(radius, 5.0f);
    float d = rr * 2.0f;
    if (d > r.Width) d = r.Width;
    if (d > r.Height) d = r.Height;
    if (d <= 0.0f) {
        path.AddRectangle(r);
        return;
    }
    path.AddArc(r.X, r.Y, d, d, 180.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y, d, d, 270.0f, 90.0f);
    path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0.0f, 90.0f);
    path.AddArc(r.X, r.Y + r.Height - d, d, d, 90.0f, 90.0f);
    path.CloseFigure();
}

std::wstring systemUiFontFamily() {
    NONCLIENTMETRICSW ncm{};
    ncm.cbSize = sizeof(ncm);
    if (SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0)) {
        std::wstring name = ncm.lfMessageFont.lfFaceName;
        if (!name.empty()) return name;
    }
    return L"Segoe UI";
}

std::wstring fontFamilyName() {
    static std::wstring name;
    if (!name.empty()) return name;
    name = systemUiFontFamily();
    return name;
}

std::wstring monoFamilyName() {
    static std::wstring name;
    if (!name.empty()) return name;
    const wchar_t* candidates[] = { L"Cascadia Code", L"Consolas", L"Courier New" };
    for (auto* c : candidates) {
        Gdiplus::FontFamily f(c);
        if (f.IsAvailable()) { name = c; return name; }
    }
    name = L"Cascadia Code";
    return name;
}

void drawPolyline(Gdiplus::Graphics& g, Gdiplus::Pen& pen, const Gdiplus::PointF* pts, int count) {
    for (int i = 1; i < count; ++i) g.DrawLine(&pen, pts[i - 1], pts[i]);
}

} // namespace

const std::wstring& uiFontFamilyName() {
    static std::wstring name = fontFamilyName();
    return name;
}

const std::wstring& codeFontFamilyName() {
    static std::wstring name = monoFamilyName();
    return name;
}

const Gdiplus::Font* systemMenuFont(float scale) {
    static Gdiplus::Font* font = nullptr;
    static float lastScale = 0.0f;
    if (font && scale == lastScale) return font;
    delete font;
    font = new Gdiplus::Font(fontFamilyName().c_str(), 12.0f * scale,
                             Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    lastScale = scale;
    return font;
}

int controlFontPixelHeight(float scale) {
    return std::max(10, (int)std::lround(12.0f * scale));
}

void FontSet::build(float dpiScale) {
    scale = dpiScale;
    family = std::make_unique<Gdiplus::FontFamily>(fontFamilyName().c_str());
    monoFamily = std::make_unique<Gdiplus::FontFamily>(monoFamilyName().c_str());
    auto px = [&](float v) { return v * dpiScale; };
    float controlPx = (float)controlFontPixelHeight(dpiScale);
    xs = makeFont(family.get(), controlPx, Gdiplus::FontStyleRegular);
    sm = makeFont(family.get(), controlPx, Gdiplus::FontStyleRegular);
    base = makeFont(family.get(), controlPx, Gdiplus::FontStyleRegular);
    md = makeFont(family.get(), controlPx, Gdiplus::FontStyleRegular);
    lg = makeFont(family.get(), px(16.0f), Gdiplus::FontStyleRegular);
    xl = makeFont(family.get(), px(19.0f), Gdiplus::FontStyleRegular);
    title = makeFont(family.get(), px(22.0f), Gdiplus::FontStyleRegular);
    hero = makeFont(family.get(), px(30.0f), Gdiplus::FontStyleRegular);
    boldSm = makeFont(family.get(), controlPx, Gdiplus::FontStyleBold);
    boldBase = makeFont(family.get(), controlPx, Gdiplus::FontStyleBold);
    boldMd = makeFont(family.get(), controlPx, Gdiplus::FontStyleBold);
    boldLg = makeFont(family.get(), px(16.0f), Gdiplus::FontStyleBold);
    boldXl = makeFont(family.get(), px(19.0f), Gdiplus::FontStyleBold);
    boldTitle = makeFont(family.get(), px(22.0f), Gdiplus::FontStyleBold);
    boldHero = makeFont(family.get(), px(30.0f), Gdiplus::FontStyleBold);
    mono = makeFont(monoFamily.get(), controlPx, Gdiplus::FontStyleRegular);
    monoSm = makeFont(monoFamily.get(), controlPx, Gdiplus::FontStyleRegular);
    monoBold = makeFont(monoFamily.get(), controlPx, Gdiplus::FontStyleBold);
}

void fillRoundRect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, const Gdiplus::Color& color) {
    Gdiplus::GraphicsPath path;
    addRoundPath(path, r, radius);
    Gdiplus::SolidBrush brush(color);
    g.FillPath(&brush, &path);
}

void strokeRoundRect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, const Gdiplus::Color& color, float width) {
    Gdiplus::GraphicsPath path;
    addRoundPath(path, r, radius);
    Gdiplus::Pen pen(color, width);
    pen.SetAlignment(Gdiplus::PenAlignmentCenter);
    g.DrawPath(&pen, &path);
}

void fillRect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, const Gdiplus::Color& color) {
    Gdiplus::SolidBrush brush(color);
    g.FillRectangle(&brush, r);
}

void drawSoftShadow(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, int spread) {
    for (int i = spread; i >= 1; --i) {
        float off = (float)i * 0.55f;
        Gdiplus::RectF rr(r.X - off, r.Y - off + 2.0f, r.Width + off * 2.0f, r.Height + off * 2.0f);
        int alpha = std::max(2, 10 - i);
        fillRoundRect(g, rr, radius + off, Gdiplus::Color((BYTE)alpha, 15, 23, 42));
    }
}

void drawText(Gdiplus::Graphics& g, const std::wstring& textIn, Gdiplus::Font& font, const Gdiplus::RectF& rect,
              const Gdiplus::Color& color, Gdiplus::StringAlignment h, Gdiplus::StringAlignment v,
              bool wrap, bool ellipsis, int lineLimit) {
    if (textIn.empty()) return;
    const std::wstring text = translationActive() ? tr(textIn) : textIn;
    Gdiplus::StringFormat fmt;
    fmt.SetAlignment(h);
    fmt.SetLineAlignment(v);
    fmt.SetHotkeyPrefix(Gdiplus::HotkeyPrefixNone);
    if (!wrap) fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    if (ellipsis) {
        fmt.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
        if (!wrap) fmt.SetFormatFlags(fmt.GetFormatFlags() | Gdiplus::StringFormatFlagsLineLimit);
    }
    (void)lineLimit;
    Gdiplus::SolidBrush brush(color);
    g.DrawString(text.c_str(), (INT)text.size(), &font, rect, &fmt, &brush);
}

Gdiplus::SizeF measureText(Gdiplus::Graphics& g, const std::wstring& textIn, Gdiplus::Font& font, float maxWidth, bool wrap) {
    const std::wstring text = translationActive() ? tr(textIn) : textIn;
    Gdiplus::RectF layout(0.0f, 0.0f, maxWidth, 10000.0f);
    Gdiplus::RectF bounds;
    Gdiplus::StringFormat fmt;
    if (!wrap) fmt.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
    g.MeasureString(text.c_str(), (INT)text.size(), &font, layout, &fmt, &bounds);
    return Gdiplus::SizeF(bounds.Width + 1.0f, bounds.Height + 1.0f);
}

void drawIcon(Gdiplus::Graphics& g, Icon icon, const Gdiplus::RectF& r, const Gdiplus::Color& color, float width) {
    if (icon == Icon::None) return;
    float side = std::min(r.Width, r.Height);
    float cx = r.X + r.Width / 2.0f;
    float cy = r.Y + r.Height / 2.0f;
    float s = side * 0.5f;
    Gdiplus::Pen pen(color, width);
    pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
    pen.SetLineJoin(Gdiplus::LineJoinRound);
    Gdiplus::SolidBrush brush(color);
    Gdiplus::RectF box(cx - s * 0.66f, cy - s * 0.66f, s * 1.32f, s * 1.32f);

    switch (icon) {
        case Icon::Plus:
            g.DrawLine(&pen, cx - s * 0.6f, cy, cx + s * 0.6f, cy);
            g.DrawLine(&pen, cx, cy - s * 0.6f, cx, cy + s * 0.6f);
            break;
        case Icon::Close:
        case Icon::CloseSmall:
            g.DrawLine(&pen, cx - s * 0.45f, cy - s * 0.45f, cx + s * 0.45f, cy + s * 0.45f);
            g.DrawLine(&pen, cx + s * 0.45f, cy - s * 0.45f, cx - s * 0.45f, cy + s * 0.45f);
            break;
        case Icon::Min:
            g.DrawLine(&pen, cx - s * 0.55f, cy, cx + s * 0.55f, cy);
            break;
        case Icon::Max:
            g.DrawRectangle(&pen, box);
            break;
        case Icon::ChevronDown: {
            Gdiplus::PointF p[] = { {cx - s * 0.48f, cy - s * 0.2f}, {cx, cy + s * 0.28f}, {cx + s * 0.48f, cy - s * 0.2f} };
            drawPolyline(g, pen, p, 3);
            break;
        }
        case Icon::ChevronRight: {
            Gdiplus::PointF p[] = { {cx - s * 0.18f, cy - s * 0.45f}, {cx + s * 0.3f, cy}, {cx - s * 0.18f, cy + s * 0.45f} };
            drawPolyline(g, pen, p, 3);
            break;
        }
        case Icon::Check: {
            Gdiplus::PointF p[] = { {cx - s * 0.5f, cy}, {cx - s * 0.1f, cy + s * 0.4f}, {cx + s * 0.55f, cy - s * 0.42f} };
            drawPolyline(g, pen, p, 3);
            break;
        }
        case Icon::Search:
        case Icon::ZoomIn:
        case Icon::ZoomOut: {
            g.DrawEllipse(&pen, cx - s * 0.62f, cy - s * 0.62f, s * 0.95f, s * 0.95f);
            g.DrawLine(&pen, cx + s * 0.18f, cy + s * 0.18f, cx + s * 0.62f, cy + s * 0.62f);
            if (icon == Icon::ZoomIn) {
                g.DrawLine(&pen, cx - s * 0.48f, cy - s * 0.15f, cx - s * 0.04f, cy - s * 0.15f);
                g.DrawLine(&pen, cx - s * 0.26f, cy - s * 0.37f, cx - s * 0.26f, cy + s * 0.07f);
            } else if (icon == Icon::ZoomOut) {
                g.DrawLine(&pen, cx - s * 0.48f, cy - s * 0.15f, cx - s * 0.04f, cy - s * 0.15f);
            }
            break;
        }
        case Icon::Database: {
            float w = s * 1.1f, h = s * 0.42f;
            g.DrawEllipse(&pen, cx - w / 2, cy - s * 0.58f, w, h);
            g.DrawArc(&pen, cx - w / 2, cy - s * 0.58f + h * 0.5f, w, h, 0, 180);
            g.DrawLine(&pen, cx - w / 2, cy - s * 0.58f + h / 2, cx - w / 2, cy + s * 0.45f);
            g.DrawLine(&pen, cx + w / 2, cy - s * 0.58f + h / 2, cx + w / 2, cy + s * 0.45f);
            g.DrawArc(&pen, cx - w / 2, cy + s * 0.45f - h / 2, w, h, 0, 180);
            break;
        }
        case Icon::Table: {
            g.DrawRectangle(&pen, box);
            g.DrawLine(&pen, box.X, box.Y + box.Height * 0.33f, box.X + box.Width, box.Y + box.Height * 0.33f);
            g.DrawLine(&pen, box.X + box.Width * 0.5f, box.Y, box.X + box.Width * 0.5f, box.Y + box.Height);
            break;
        }
        case Icon::Relation: {
            Gdiplus::RectF a(cx - s * 0.7f, cy - s * 0.6f, s * 0.55f, s * 0.55f);
            Gdiplus::RectF b(cx + s * 0.15f, cy + s * 0.05f, s * 0.55f, s * 0.55f);
            g.DrawEllipse(&pen, a);
            g.DrawEllipse(&pen, b);
            g.DrawLine(&pen, a.X + a.Width, a.Y + a.Height, b.X, b.Y);
            break;
        }
        case Icon::Link: {
            g.DrawArc(&pen, cx - s * 0.7f, cy - s * 0.32f, s * 0.7f, s * 0.64f, 90, 210);
            g.DrawArc(&pen, cx, cy - s * 0.32f, s * 0.7f, s * 0.64f, 270, 210);
            g.DrawLine(&pen, cx - s * 0.18f, cy, cx + s * 0.18f, cy);
            break;
        }
        case Icon::Layout: {
            float w = s * 0.52f;
            g.DrawRectangle(&pen, cx - s * 0.75f, cy - s * 0.7f, w, s * 0.52f);
            g.DrawRectangle(&pen, cx + s * 0.18f, cy - s * 0.7f, w, s * 0.52f);
            g.DrawRectangle(&pen, cx - s * 0.75f, cy + s * 0.1f, w, s * 0.52f);
            g.DrawRectangle(&pen, cx + s * 0.18f, cy + s * 0.1f, s * 0.52f, s * 0.52f);
            break;
        }
        case Icon::Layers: {
            Gdiplus::PointF a[] = { {cx - s * 0.7f, cy - s * 0.1f}, {cx, cy - s * 0.55f}, {cx + s * 0.7f, cy - s * 0.1f}, {cx, cy + s * 0.35f} };
            drawPolyline(g, pen, a, 4);
            g.DrawLine(&pen, cx - s * 0.7f, cy + s * 0.05f, cx, cy + s * 0.5f);
            g.DrawLine(&pen, cx + s * 0.7f, cy + s * 0.05f, cx, cy + s * 0.5f);
            break;
        }
        case Icon::Fit: {
            float a = s * 0.55f;
            g.DrawLine(&pen, cx - s * 0.65f, cy - a, cx - s * 0.65f, cy - s * 0.65f);
            g.DrawLine(&pen, cx - s * 0.65f, cy - s * 0.65f, cx - a, cy - s * 0.65f);
            g.DrawLine(&pen, cx + s * 0.65f, cy - a, cx + s * 0.65f, cy - s * 0.65f);
            g.DrawLine(&pen, cx + s * 0.65f, cy - s * 0.65f, cx + a, cy - s * 0.65f);
            g.DrawLine(&pen, cx - s * 0.65f, cy + a, cx - s * 0.65f, cy + s * 0.65f);
            g.DrawLine(&pen, cx - s * 0.65f, cy + s * 0.65f, cx - a, cy + s * 0.65f);
            g.DrawLine(&pen, cx + s * 0.65f, cy + a, cx + s * 0.65f, cy + s * 0.65f);
            g.DrawLine(&pen, cx + s * 0.65f, cy + s * 0.65f, cx + a, cy + s * 0.65f);
            break;
        }
        case Icon::Undo:
        case Icon::Redo: {
            bool redo = icon == Icon::Redo;
            float dir = redo ? 1.0f : -1.0f;
            g.DrawArc(&pen, cx - s * 0.65f, cy - s * 0.55f, s * 1.2f, s * 1.0f, redo ? 200 : 160, redo ? 140 : 140);
            float ax = cx + dir * s * 0.55f;
            Gdiplus::PointF p[] = { {ax, cy - s * 0.12f}, {ax, cy - s * 0.58f}, {ax - dir * s * 0.38f, cy - s * 0.34f} };
            drawPolyline(g, pen, p, 3);
            break;
        }
        case Icon::Book: {
            g.DrawRectangle(&pen, cx - s * 0.72f, cy - s * 0.6f, s * 1.42f, s * 1.2f);
            g.DrawLine(&pen, cx, cy - s * 0.6f, cx, cy + s * 0.6f);
            g.DrawLine(&pen, cx - s * 0.45f, cy - s * 0.28f, cx - s * 0.16f, cy - s * 0.28f);
            g.DrawLine(&pen, cx + s * 0.16f, cy - s * 0.28f, cx + s * 0.45f, cy - s * 0.28f);
            break;
        }
        case Icon::Gear: {
            g.DrawEllipse(&pen, cx - s * 0.4f, cy - s * 0.4f, s * 0.8f, s * 0.8f);
            for (int i = 0; i < 8; ++i) {
                float ang = (float)i * 3.14159265f / 4.0f;
                g.DrawLine(&pen, cx + std::cos(ang) * s * 0.52f, cy + std::sin(ang) * s * 0.52f,
                           cx + std::cos(ang) * s * 0.72f, cy + std::sin(ang) * s * 0.72f);
            }
            break;
        }
        case Icon::Code: {
            Gdiplus::PointF a[] = { {cx - s * 0.2f, cy - s * 0.55f}, {cx - s * 0.65f, cy}, {cx - s * 0.2f, cy + s * 0.55f} };
            Gdiplus::PointF b[] = { {cx + s * 0.2f, cy - s * 0.55f}, {cx + s * 0.65f, cy}, {cx + s * 0.2f, cy + s * 0.55f} };
            drawPolyline(g, pen, a, 3);
            drawPolyline(g, pen, b, 3);
            g.DrawLine(&pen, cx + s * 0.08f, cy - s * 0.65f, cx - s * 0.08f, cy + s * 0.65f);
            break;
        }
        case Icon::Save: {
            Gdiplus::RectF rr(cx - s * 0.6f, cy - s * 0.6f, s * 1.2f, s * 1.2f);
            g.DrawRectangle(&pen, rr);
            g.DrawRectangle(&pen, cx - s * 0.3f, cy - s * 0.6f, s * 0.6f, s * 0.42f);
            g.DrawRectangle(&pen, cx - s * 0.36f, cy + s * 0.18f, s * 0.72f, s * 0.42f);
            break;
        }
        case Icon::Folder:
        case Icon::Partition: {
            Gdiplus::PointF pts[] = { {cx - s * 0.72f, cy - s * 0.42f}, {cx - s * 0.2f, cy - s * 0.42f},
                                      {cx - s * 0.05f, cy - s * 0.25f}, {cx + s * 0.72f, cy - s * 0.25f},
                                      {cx + s * 0.72f, cy + s * 0.55f}, {cx - s * 0.72f, cy + s * 0.55f} };
            g.DrawPolygon(&pen, pts, 6);
            if (icon == Icon::Partition) {
                g.DrawLine(&pen, cx - s * 0.25f, cy + s * 0.02f, cx - s * 0.25f, cy + s * 0.38f);
                g.DrawLine(&pen, cx + s * 0.25f, cy + s * 0.02f, cx + s * 0.25f, cy + s * 0.38f);
            }
            break;
        }
        case Icon::Trash: {
            g.DrawLine(&pen, cx - s * 0.62f, cy - s * 0.45f, cx + s * 0.62f, cy - s * 0.45f);
            g.DrawLine(&pen, cx - s * 0.22f, cy - s * 0.62f, cx + s * 0.22f, cy - s * 0.62f);
            g.DrawRectangle(&pen, cx - s * 0.48f, cy - s * 0.28f, s * 0.96f, s * 0.82f);
            g.DrawLine(&pen, cx - s * 0.18f, cy - s * 0.05f, cx - s * 0.18f, cy + s * 0.4f);
            g.DrawLine(&pen, cx + s * 0.18f, cy - s * 0.05f, cx + s * 0.18f, cy + s * 0.4f);
            break;
        }
        case Icon::Copy: {
            g.DrawRectangle(&pen, cx - s * 0.62f, cy - s * 0.55f, s * 0.78f, s * 0.95f);
            g.DrawRectangle(&pen, cx - s * 0.22f, cy - s * 0.78f, s * 0.78f, s * 0.95f);
            break;
        }
        case Icon::Edit: {
            Gdiplus::PointF pts[] = { {cx - s * 0.55f, cy + s * 0.55f}, {cx - s * 0.42f, cy + s * 0.12f},
                                      {cx + s * 0.35f, cy - s * 0.65f}, {cx + s * 0.62f, cy - s * 0.38f},
                                      {cx - s * 0.15f, cy + s * 0.38f} };
            drawPolyline(g, pen, pts, 5);
            g.DrawLine(&pen, cx - s * 0.55f, cy + s * 0.55f, cx - s * 0.15f, cy + s * 0.38f);
            break;
        }
        case Icon::Key: {
            g.DrawEllipse(&pen, cx - s * 0.72f, cy - s * 0.5f, s * 0.52f, s * 0.52f);
            g.DrawLine(&pen, cx - s * 0.28f, cy - s * 0.22f, cx + s * 0.68f, cy + s * 0.42f);
            g.DrawLine(&pen, cx + s * 0.28f, cy + s * 0.2f, cx + s * 0.48f, cy + s * 0.02f);
            g.DrawLine(&pen, cx + s * 0.46f, cy + s * 0.32f, cx + s * 0.62f, cy + s * 0.16f);
            break;
        }
        case Icon::Info:
        case Icon::Warning: {
            if (icon == Icon::Info) {
                g.DrawEllipse(&pen, cx - s * 0.65f, cy - s * 0.65f, s * 1.3f, s * 1.3f);
                g.FillEllipse(&brush, cx - s * 0.07f, cy - s * 0.42f, s * 0.14f, s * 0.14f);
                g.DrawLine(&pen, cx, cy - s * 0.1f, cx, cy + s * 0.42f);
            } else {
                Gdiplus::PointF pts[] = { {cx, cy - s * 0.65f}, {cx + s * 0.68f, cy + s * 0.55f}, {cx - s * 0.68f, cy + s * 0.55f} };
                g.DrawPolygon(&pen, pts, 3);
                g.DrawLine(&pen, cx, cy - s * 0.15f, cx, cy + s * 0.18f);
                g.FillEllipse(&brush, cx - s * 0.06f, cy + s * 0.33f, s * 0.12f, s * 0.12f);
            }
            break;
        }
        case Icon::ArrowRight: {
            g.DrawLine(&pen, cx - s * 0.6f, cy, cx + s * 0.55f, cy);
            Gdiplus::PointF pts[] = { {cx + s * 0.2f, cy - s * 0.35f}, {cx + s * 0.58f, cy}, {cx + s * 0.2f, cy + s * 0.35f} };
            drawPolyline(g, pen, pts, 3);
            break;
        }
        case Icon::Drag: {
            for (int i = -1; i <= 1; ++i) {
                g.FillEllipse(&brush, cx - s * 0.05f + i * s * 0.32f, cy - s * 0.5f, s * 0.1f, s * 0.1f);
                g.FillEllipse(&brush, cx - s * 0.05f + i * s * 0.32f, cy - s * 0.05f, s * 0.1f, s * 0.1f);
                g.FillEllipse(&brush, cx - s * 0.05f + i * s * 0.32f, cy + s * 0.4f, s * 0.1f, s * 0.1f);
            }
            break;
        }
        case Icon::Download:
        case Icon::Upload: {
            bool down = icon == Icon::Download;
            g.DrawLine(&pen, cx, cy - s * 0.62f, cx, cy + s * 0.18f);
            float d = down ? 1.0f : -1.0f;
            Gdiplus::PointF p[] = { {cx - s * 0.32f, cy + s * (down ? -0.15f : 0.18f)},
                                    {cx, cy + s * (down ? 0.2f : -0.15f)},
                                    {cx + s * 0.32f, cy + s * (down ? -0.15f : 0.18f)} };
            (void)d;
            drawPolyline(g, pen, p, 3);
            g.DrawLine(&pen, cx - s * 0.55f, cy + s * 0.58f, cx + s * 0.55f, cy + s * 0.58f);
            break;
        }
        case Icon::Spark: {
            Gdiplus::PointF pts[] = { {cx, cy - s * 0.7f}, {cx + s * 0.18f, cy - s * 0.18f}, {cx + s * 0.7f, cy},
                                      {cx + s * 0.18f, cy + s * 0.18f}, {cx, cy + s * 0.7f}, {cx - s * 0.18f, cy + s * 0.18f},
                                      {cx - s * 0.7f, cy}, {cx - s * 0.18f, cy - s * 0.18f} };
            g.FillPolygon(&brush, pts, 8);
            break;
        }
        case Icon::Filter: {
            Gdiplus::PointF pts[] = { {cx - s * 0.68f, cy - s * 0.55f}, {cx + s * 0.68f, cy - s * 0.55f},
                                      {cx + s * 0.12f, cy + s * 0.02f}, {cx + s * 0.12f, cy + s * 0.62f},
                                      {cx - s * 0.08f, cy + s * 0.42f}, {cx - s * 0.08f, cy + s * 0.02f} };
            g.DrawPolygon(&pen, pts, 6);
            break;
        }
        case Icon::Refresh: {
            g.DrawArc(&pen, cx - s * 0.6f, cy - s * 0.6f, s * 1.2f, s * 1.2f, 30, 280);
            Gdiplus::PointF pts[] = { {cx + s * 0.48f, cy - s * 0.38f}, {cx + s * 0.68f, cy + s * 0.02f}, {cx + s * 0.22f, cy - s * 0.03f} };
            g.FillPolygon(&brush, pts, 3);
            break;
        }
        default:
            g.DrawEllipse(&pen, box);
            break;
    }
}

int hitTestHits(const std::vector<Hit>& hits, POINT pt) {
    for (int i = (int)hits.size() - 1; i >= 0; --i) {
        if (pointInRect(hits[i].r, pt)) return i;
    }
    return -1;
}

namespace {
int pngEncoder(CLSID* clsid) {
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
}

void registerUiClasses(HINSTANCE instance) {
    if (g_classesReady) return;
    g_instance = instance;
    WNDCLASSEXW pc{};
    pc.cbSize = sizeof(pc);
    pc.style = CS_DROPSHADOW | CS_SAVEBITS;
    pc.lpfnWndProc = PopupWndProc;
    pc.hInstance = instance;
    pc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    pc.lpszClassName = kPopupClass;
    RegisterClassExW(&pc);

    WNDCLASSEXW dc{};
    dc.cbSize = sizeof(dc);
    dc.style = CS_DROPSHADOW;
    dc.lpfnWndProc = DialogBase::WndProcStatic;
    dc.hInstance = instance;
    dc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    dc.lpszClassName = kDialogClass;
    RegisterClassExW(&dc);
    g_classesReady = true;
}

// ---------------------------------------------------------------------------
// Popup menu
// ---------------------------------------------------------------------------

namespace {

struct PopupState {
    HWND hwnd = nullptr;
    HWND owner = nullptr;
    std::vector<MenuItem> items;
    std::vector<RECT> rows;
    std::vector<int> rowItem;
    std::function<void(int)> callback;
    int hover = -1;
    float scale = 1.0f;
    int width = 0;
    int height = 0;
    int pad = 6;
    int itemH = 30;
    int sepH = 7;
    int headerH = 22;
    int hoverItem = -1;
    bool closing = false;
    bool submenuOpen = false;
};

PopupState* g_popup = nullptr;

void showNativeSubmenu(PopupState* st, const MenuItem& item, const RECT& row) {
    if (!st || item.submenu.empty()) return;
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    for (const auto& child : item.submenu) {
        if (child.separator) {
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        } else {
            UINT flags = MF_STRING;
            if (!child.enabled) flags |= MF_GRAYED;
            if (child.checked) flags |= MF_CHECKED;
            AppendMenuW(menu, flags, (UINT_PTR)child.cmd, child.label.c_str());
        }
    }
    POINT p{ row.right, row.bottom };
    ClientToScreen(st->hwnd, &p);
    st->submenuOpen = true;
    // TrackPopupMenu must not run while our popup holds mouse capture:
    // the captured mouse events never reach the native menu, so every item
    // click just dismissed it without selecting.
    bool hadCapture = GetCapture() == st->hwnd;
    if (hadCapture) ReleaseCapture();
    int cmd = (int)TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN | TPM_TOPALIGN,
                                  p.x, p.y, 0, st->hwnd, nullptr);
    st->submenuOpen = false;
    DestroyMenu(menu);
    if (cmd == 0 && st->hwnd && IsWindow(st->hwnd)) {
        // Menu dismissed without selection: resume normal popup tracking.
        if (hadCapture) SetCapture(st->hwnd);
        return;
    }
    if (cmd != 0) {
        HWND owner = st->owner;
        auto cb = st->callback;
        PopupMenu::closeActive();
        if (owner) SetForegroundWindow(owner);
        if (cb) cb(cmd);
    }
}


// Real paint is implemented below with fonts to keep it readable.
LRESULT CALLBACK PopupWndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    PopupState* st = (PopupState*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (msg == WM_NCCREATE) {
        auto* cs = (CREATESTRUCTW*)lp;
        st = (PopupState*)cs->lpCreateParams;
        st->hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)st);
    }
    if (!st) return DefWindowProcW(hwnd, msg, wp, lp);
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            HDC mem = CreateCompatibleDC(dc);
            HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
            HGDIOBJ old = SelectObject(mem, bmp);
            {
                Gdiplus::Graphics g(mem);
                g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
                g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
                Gdiplus::RectF full(0, 0, (float)rc.right, (float)rc.bottom);
                fillRect(g, full, rgb(theme::SURFACE));
                Gdiplus::Font* menuFont = const_cast<Gdiplus::Font*>(systemMenuFont(st->scale));
                // Menu items were translated when the popup was built; drawing
                // them raw avoids a second pass (which would double-convert in
                // Traditional Chinese).
                RawTextScope rawMenu;
                // rows
                int y = st->pad;
                for (size_t i = 0; i < st->items.size(); ++i) {
                    const auto& it = st->items[i];
                    int h = it.separator ? st->sepH : (it.header ? st->headerH : st->itemH);
                    Gdiplus::RectF r((float)st->pad, (float)(y + 1), (float)(st->width - st->pad * 2), (float)(h - 2));
                    if (it.separator) {
                        Gdiplus::Pen pen(rgb(theme::BORDER), 1.0f);
                        g.DrawLine(&pen, r.X + 8, r.Y + r.Height / 2, r.X + r.Width - 8, r.Y + r.Height / 2);
                    } else if (it.header) {
                        drawText(g, upper(it.label), *menuFont, Gdiplus::RectF(r.X + 10, r.Y, r.Width - 20, r.Height),
                                 rgb(theme::MUTED), Gdiplus::StringAlignmentNear);
                    } else {
                        int idx = (int)i;
                        if (idx == st->hoverItem && it.enabled) {
                            fillRoundRect(g, Gdiplus::RectF(r.X + 2, r.Y, r.Width - 4, r.Height), 7.0f * st->scale, rgb(theme::ACCENT_SOFT));
                        }
                        Gdiplus::Color fg = it.enabled ? rgb(theme::TEXT) : rgb(theme::FAINT);
                        if (it.checked) {
                            drawIcon(g, Icon::Check, Gdiplus::RectF(r.X + 6, r.Y + (r.Height - 14 * st->scale) / 2, 14 * st->scale, 14 * st->scale), rgb(theme::ACCENT), 2.0f * st->scale);
                        }
                        float labelRight = it.shortcut.empty() ? 24.0f * st->scale : 110.0f * st->scale;
                        if (!it.submenu.empty()) labelRight = 32.0f * st->scale;
                        drawText(g, it.label, *menuFont, Gdiplus::RectF(r.X + 20 * st->scale, r.Y, r.Width - labelRight, r.Height), fg);
                        if (!it.shortcut.empty()) {
                            drawText(g, it.shortcut, *menuFont, Gdiplus::RectF(r.X + r.Width - 92 * st->scale, r.Y, 80 * st->scale, r.Height),
                                     rgb(theme::MUTED), Gdiplus::StringAlignmentFar);
                        }
                        if (!it.submenu.empty()) {
                            drawIcon(g, Icon::ChevronRight,
                                     Gdiplus::RectF(r.X + r.Width - 24 * st->scale, r.Y + (r.Height - 12 * st->scale) / 2,
                                                    12 * st->scale, 12 * st->scale),
                                     rgb(theme::MUTED), 1.4f * st->scale);
                        }
                    }
                    y += h;
                }
                Gdiplus::Pen border(rgb(theme::BORDER), 1.0f);
                g.DrawRectangle(&border, 0, 0, rc.right - 1, rc.bottom - 1);
            }
            BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
            SelectObject(mem, old);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            POINT p{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            int hit = -1;
            for (size_t i = 0; i < st->rows.size(); ++i) {
                if (pointInRect(st->rows[i], p)) { hit = st->rowItem[i]; break; }
            }
            if (hit >= 0) {
                const auto& it = st->items[hit];
                if (!it.enabled || it.separator || it.header) hit = -1;
            }
            if (hit != st->hoverItem) {
                st->hoverItem = hit;
                SetCursor(LoadCursorW(nullptr, hit >= 0 ? IDC_HAND : IDC_ARROW));
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
            TrackMouseEvent(&tme);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (st->hoverItem != -1) {
                st->hoverItem = -1;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONDOWN: {
            POINT p{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            int item = -1;
            for (size_t i = 0; i < st->rows.size(); ++i) {
                if (pointInRect(st->rows[i], p)) { item = st->rowItem[i]; break; }
            }
            if (item >= 0 && st->items[item].enabled && !st->items[item].separator && !st->items[item].header) {
                if (!st->items[item].submenu.empty()) {
                    showNativeSubmenu(st, st->items[item], st->rows[(size_t)item]);
                    return 0;
                }
                int cmd = st->items[item].cmd;
                auto cb = st->callback;
                HWND owner = st->owner;
                PopupMenu::closeActive();
                if (owner) SetForegroundWindow(owner);
                if (cb) cb(cmd);
            } else {
                PopupMenu::closeActive();
            }
            return 0;
        }
        case WM_RBUTTONDOWN:
        case WM_MBUTTONDOWN:
            PopupMenu::closeActive();
            return 0;
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) PopupMenu::closeActive();
            return 0;
        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE && st && !st->closing && !st->submenuOpen) PopupMenu::closeActive();
            return 0;
        case WM_NCDESTROY:
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

bool PopupMenu::isOpen() { return g_popup && g_popup->hwnd && IsWindow(g_popup->hwnd); }

void PopupMenu::closeActive() {
    if (!g_popup) return;
    PopupState* st = g_popup;
    g_popup = nullptr;
    st->closing = true;
    if (st->hwnd && IsWindow(st->hwnd)) {
        if (GetCapture() == st->hwnd) ReleaseCapture();
        DestroyWindow(st->hwnd);
    }
    HWND owner = st->owner;
    delete st;
    if (owner && IsWindow(owner)) {
        SetForegroundWindow(owner);
        SetFocus(owner);
    }
}

void PopupMenu::show(HWND owner, POINT screenPoint, std::vector<MenuItem> itemsIn,
                     std::function<void(int)> callback, float scale) {
    closeActive();
    if (itemsIn.empty()) return;
    std::vector<MenuItem> items = std::move(itemsIn);
    for (auto& it : items) {
        it.label = tr(it.label);
        it.shortcut = tr(it.shortcut);
        for (auto& child : it.submenu) {
            child.label = tr(child.label);
            child.shortcut = tr(child.shortcut);
        }
    }
    auto* st = new PopupState();
    st->owner = owner;
    st->items = std::move(items);
    st->callback = std::move(callback);
    st->scale = scale;
    st->pad = (int)std::lround(4 * scale);
    int menuItemH = std::max(18, GetSystemMetrics(SM_CYMENU));
    st->itemH = menuItemH;
    st->sepH = std::max(4, menuItemH / 2);
    st->headerH = menuItemH;

    int maxChars = 8;
    for (const auto& it : st->items) {
        int n = (int)it.label.size() + (int)it.shortcut.size() + 4;
        maxChars = std::max(maxChars, n);
    }
    st->width = (int)std::lround(std::min(340.0f, std::max(200.0f, maxChars * 12.0f + 52.0f)) * scale);
    int h = st->pad * 2;
    int y = st->pad;
    for (size_t i = 0; i < st->items.size(); ++i) {
        const auto& it = st->items[i];
        int ih = it.separator ? st->sepH : (it.header ? st->headerH : st->itemH);
        RECT r{ 0, y, st->width, y + ih };
        st->rows.push_back(r);
        st->rowItem.push_back((int)i);
        y += ih;
        h += ih;
    }
    st->height = h;

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    int x = screenPoint.x;
    int yy = screenPoint.y;
    if (x + st->width > work.right) x = work.right - st->width - 8;
    if (yy + st->height > work.bottom) yy = screenPoint.y - st->height;
    if (yy < work.top) yy = work.top + 4;
    if (x < work.left) x = work.left + 4;

    st->hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kPopupClass, L"", WS_POPUP,
                               x, yy, st->width, st->height, owner, nullptr, g_instance, st);
    if (!st->hwnd) {
        delete st;
        return;
    }
    g_popup = st;
    HRGN region = CreateRoundRectRgn(0, 0, st->width + 1, st->height + 1,
                                     (int)std::lround(4 * scale), (int)std::lround(4 * scale));
    SetWindowRgn(st->hwnd, region, TRUE);
    ShowWindow(st->hwnd, SW_SHOW);
    SetWindowPos(st->hwnd, HWND_TOPMOST, x, yy, st->width, st->height, SWP_SHOWWINDOW);
    SetForegroundWindow(st->hwnd);
    SetFocus(st->hwnd);
    SetCapture(st->hwnd);
    InvalidateRect(st->hwnd, nullptr, FALSE);
}

// ---------------------------------------------------------------------------
// Dialog base
// ---------------------------------------------------------------------------

namespace {

LRESULT CALLBACK EditSubclassProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR ref) {
    DialogBase* dlg = (DialogBase*)ref;
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        if (dlg) dlg->invalidate();
    }
    if (dlg && dlg->blockEditNewline((int)id)) {
        if (msg == WM_KEYDOWN && wp == VK_RETURN) return 0;
        if (msg == WM_CHAR && (wp == L'\r' || wp == L'\n')) return 0;
    }
    if (msg == WM_PAINT && dlg) {
        LRESULT result = DefSubclassProc(hwnd, msg, wp, lp);
        // EM_SETCUEBANNER does not work for multiline edits: paint the localized
        // placeholder ourselves while the control is empty.
        LONG style = GetWindowLongW(hwnd, GWL_STYLE);
        if ((style & ES_MULTILINE) != 0 && GetWindowTextLengthW(hwnd) == 0) {
            std::wstring hint = dlg->editPlaceholder((int)id);
            if (!hint.empty()) {
                HDC dc = GetDC(hwnd);
                if (dc) {
                    RECT rc;
                    GetClientRect(hwnd, &rc);
                    rc.left += 7;
                    rc.right -= 7;
                    rc.top += 5;
                    HFONT font = (HFONT)SendMessageW(hwnd, WM_GETFONT, 0, 0);
                    HGDIOBJ oldFont = SelectObject(dc, font ? font : GetStockObject(DEFAULT_GUI_FONT));
                    int oldMode = SetBkMode(dc, TRANSPARENT);
                    COLORREF oldColor = SetTextColor(dc, RGB(0x9A, 0xA3, 0xB2));
                    DrawTextW(dc, hint.c_str(), (int)hint.size(), &rc,
                              DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL);
                    SetTextColor(dc, oldColor);
                    SetBkMode(dc, oldMode);
                    SelectObject(dc, oldFont);
                    ReleaseDC(hwnd, dc);
                }
            }
        }
        return result;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

} // namespace

DialogBase::DialogBase(App* app, std::wstring title, int logicalWidth, int logicalHeight)
    : app_(app), title_(std::move(title)), logicalW_(logicalWidth), logicalH_(logicalHeight) {
    if (!g_instance) g_instance = GetModuleHandleW(nullptr);
}

DialogBase::~DialogBase() {
    PopupMenu::closeActive();
    if (hwnd_ && IsWindow(hwnd_)) {
        SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    if (fieldBrush_) DeleteObject(fieldBrush_);
    if (darkBrush_) DeleteObject(darkBrush_);
    if (editFont_) DeleteObject(editFont_);
    if (monoFont_) DeleteObject(monoFont_);
}

RECT DialogBase::SRect(int x, int y, int w, int h) const {
    return makeRect(S(x), S(y), S(w), S(h));
}

Gdiplus::RectF DialogBase::SRectF(int x, int y, int w, int h) const {
    return Gdiplus::RectF((float)S(x), (float)S(y), (float)S(w), (float)S(h));
}

int DialogBase::footerTop() const { return height_ - S(68); }

void DialogBase::createChildren() {
    fieldBrush_ = CreateSolidBrush(RGB(247, 249, 253));
    darkBrush_ = CreateSolidBrush(RGB(15, 23, 42));
    editFont_ = CreateFontW(-controlFontPixelHeight(scale_), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                            uiFontFamilyName().c_str());
    monoFont_ = CreateFontW(-controlFontPixelHeight(scale_), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH,
                            codeFontFamilyName().c_str());

    for (auto& e : edits_) {
        DWORD style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_LEFT;
        if (e.multiline) {
            style |= ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL;
            if (e.wantReturn) style |= ES_WANTRETURN;
            if (e.dark) style |= ES_READONLY;
        } else {
            style |= ES_AUTOHSCROLL;
        }
        HWND edit = CreateWindowExW(0, L"EDIT", L"", style, 0, 0, 10, 10, hwnd_, (HMENU)(INT_PTR)e.id,
                                    g_instance, nullptr);
        if (!edit) continue;
        SendMessageW(edit, WM_SETFONT, (WPARAM)(e.multiline ? monoFont_ : editFont_), TRUE);
        SendMessageW(edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(S(8), S(8)));
        SendMessageW(edit, EM_SETLIMITTEXT, 0x7FFFFFF0, 0);
        SetWindowSubclass(edit, EditSubclassProc, (UINT_PTR)e.id, (DWORD_PTR)this);
        e.hwnd = edit;
    }
    layoutChildren();
}

void DialogBase::layoutChildren() {
    for (auto& e : edits_) {
        if (!e.hwnd) continue;
        RECT r = e.rect;
        int left = r.left + S(10);
        int right = r.right - S(10);
        int top = r.top + (e.multiline ? S(8) : S(1));
        int bottom = r.bottom - (e.multiline ? S(8) : S(1));
        if (right < left) right = left + 10;
        if (bottom < top) bottom = top + 10;
        SetWindowPos(e.hwnd, HWND_TOP, left, top, right - left, bottom - top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
}

void DialogBase::addEdit(int id, RECT rect, const std::wstring& initial, const std::wstring& placeholder,
                         bool multiline, bool dark, bool readOnly, bool wantReturn) {
    TextField f;
    f.id = id;
    f.rect = rect;
    f.dark = dark;
    f.multiline = multiline;
    f.wantReturn = wantReturn;
    edits_.push_back(f);
    pendingTexts_[id] = initial;
    pendingPlaceholders_[id] = placeholder;
    pendingReadOnly_[id] = readOnly;
}

void DialogBase::compactControls() {
    int editH = S(26);
    for (auto& e : edits_) {
        if (e.multiline) continue;
        int cy = (e.rect.top + e.rect.bottom) / 2;
        e.rect.top = cy - editH / 2;
        e.rect.bottom = e.rect.top + editH;
    }
    int comboH = S(26);
    for (auto& c : combos_) {
        int cy = (c.rect.top + c.rect.bottom) / 2;
        c.rect.top = cy - comboH / 2;
        c.rect.bottom = c.rect.top + comboH;
        int w = c.rect.right - c.rect.left;
        int nw = std::min(w, std::max(S(104), (int)std::lround(w * 0.6)));
        c.rect.right = c.rect.left + nw;
    }
}

void DialogBase::compactButtons() {
    int buttonH = S(32);
    int gap = S(12);
    std::vector<RECT> orig;
    orig.reserve(buttons_.size());
    for (const auto& b : buttons_) orig.push_back(b.rect);

    // Uniform height (anchor to the original bottom).
    for (auto& b : buttons_) {
        int bottom = b.rect.bottom;
        b.rect.top = bottom - buttonH;
        b.rect.bottom = bottom;
    }

    // Desired widths based on the translated label (CJK chars are ~14px,
    // Latin glyphs ~8px at 100% scale). Allow modest growth for English so
    // captions are not clipped, but stay anchored to the original right edge.
    std::vector<int> widths(buttons_.size());
    for (size_t i = 0; i < buttons_.size(); ++i) {
        const std::wstring lab = tr(buttons_[i].label);
        int textW = 0;
        for (wchar_t c : lab) textW += (c < 128) ? 8 : 14;
        int desired;
        if (buttons_[i].fitContent) {
            // Icon-like buttons ("+", "-", "↑") size to their glyph.
            desired = std::max(S(32), S(16 + textW));
            widths[i] = desired;
        } else {
            desired = std::max(S(64), S(24 + textW));
            int origW = (int)(orig[i].right - orig[i].left);
            widths[i] = std::min(std::max(origW, desired), origW + S(56));
        }
    }

    // Group buttons that share the same bottom row and lay them out right-to-left.
    std::vector<int> idx(buttons_.size());
    for (size_t i = 0; i < idx.size(); ++i) idx[i] = (int)i;
    std::sort(idx.begin(), idx.end(), [&](int a, int b) {
        if (std::abs(orig[a].bottom - orig[b].bottom) > S(4)) return orig[a].bottom < orig[b].bottom;
        return orig[a].left < orig[b].left;
    });

    size_t i = 0;
    while (i < idx.size()) {
        // Collect the whole bottom row first.
        std::vector<int> row;
        row.push_back(idx[i]);
        size_t j = i;
        while (j + 1 < idx.size() &&
               std::abs(orig[idx[j + 1]].bottom - orig[idx[i]].bottom) <= S(4)) {
            ++j;
            row.push_back(idx[j]);
        }
        std::sort(row.begin(), row.end(), [&](int a, int b) { return orig[a].left < orig[b].left; });

        // Split the row into clusters separated by a large horizontal gap.
        std::vector<std::vector<int>> clusters;
        std::vector<int> cur;
        for (size_t k = 0; k < row.size(); ++k) {
            int id = row[k];
            if (!cur.empty() && orig[id].left - orig[cur.back()].right > S(60)) {
                clusters.push_back(cur);
                cur.clear();
            }
            cur.push_back(id);
        }
        if (!cur.empty()) clusters.push_back(cur);

        for (const auto& grp : clusters) {
            int anchor = orig[grp.back()].right;
            int right = anchor;
            for (auto it = grp.rbegin(); it != grp.rend(); ++it) {
                int id = *it;
                int w = widths[id];
                buttons_[id].rect.right = right;
                buttons_[id].rect.left = right - w;
                right = buttons_[id].rect.left - gap;
            }
        }
        i = j + 1;
    }
}

void DialogBase::setEditRect(int id, RECT rect) {
    for (auto& e : edits_) {
        if (e.id != id) continue;
        e.rect = rect;
        if (!e.hwnd) return;
        int left = rect.left + S(10);
        int right = rect.right - S(10);
        int top = rect.top + (e.multiline ? S(8) : S(1));
        int bottom = rect.bottom - (e.multiline ? S(8) : S(1));
        if (right < left) right = left + 10;
        if (bottom < top) bottom = top + 10;
        SetWindowPos(e.hwnd, HWND_TOP, left, top, right - left, bottom - top, SWP_NOACTIVATE);
        return;
    }
}

void DialogBase::setEditVisible(int id, bool visible) {
    for (auto& e : edits_) {
        if (e.id != id) continue;
        if (!e.hwnd) return;
        ShowWindow(e.hwnd, visible ? SW_SHOW : SW_HIDE);
        if (!visible && GetFocus() == e.hwnd) SetFocus(hwnd_);
        return;
    }
}

void DialogBase::addCombo(int id, RECT rect, std::vector<std::wstring> items, int index) {
    ComboField c;
    c.id = id;
    c.rect = rect;
    c.items = std::move(items);
    c.index = index;
    combos_.push_back(c);
}

void DialogBase::addToggle(int id, RECT box, const std::wstring& label, bool checked, bool enabled) {
    ToggleField t;
    t.id = id;
    t.box = box;
    t.label = label;
    t.checked = checked;
    t.enabled = enabled;
    t.hit = box;
    // Generous hit area so the full CJK label tail is clickable.
    t.hit.right += S((int)label.size() * 17 + 40);
    t.hit.top -= S(4);
    t.hit.bottom += S(4);
    toggles_.push_back(t);
}

void DialogBase::addButton(int id, RECT rect, const std::wstring& label, ButtonStyle style, bool enabled, bool fitContent) {
    DialogButton b;
    b.id = id;
    b.rect = rect;
    b.label = label;
    b.style = style;
    b.enabled = enabled;
    b.fitContent = fitContent;
    buttons_.push_back(b);
}

void DialogBase::addHit(RECT r, int cmd, int data) {
    Hit h;
    h.r = r;
    h.cmd = cmd;
    h.data = data;
    hits_.push_back(h);
}

int DialogBase::exec(HWND owner) {
    owner_ = owner;
    registerUiClasses(g_instance);

    RECT work{};
    HMONITOR mon = MonitorFromWindow(owner ? owner : GetDesktopWindow(), MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{ sizeof(mi) };
    if (GetMonitorInfoW(mon, &mi)) work = mi.rcWork;
    else SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    if (work.right <= work.left || work.bottom <= work.top) {
        work = RECT{ 0, 0, 1600, 900 };
    }

    scale_ = owner ? dpiScaleForWindow(owner) : 1.0f;
    float fitX = (float)(work.right - work.left - 36) / std::max(1, logicalW_);
    float fitY = (float)(work.bottom - work.top - 36) / std::max(1, logicalH_);
    scale_ = std::max(0.62f, std::min(scale_, std::min(fitX, fitY)));
    int w = S(logicalW_);
    int h = S(logicalH_);
    width_ = w;
    height_ = h;

    int x = work.left + (work.right - work.left - w) / 2;
    int y = work.top + (work.bottom - work.top - h) / 2;
    if (owner && IsWindow(owner)) {
        RECT orc;
        GetWindowRect(owner, &orc);
        x = orc.left + ((orc.right - orc.left) - w) / 2;
        y = orc.top + ((orc.bottom - orc.top) - h) / 2;
    }
    x = std::max((int)work.left + 8, std::min(x, (int)work.right - w - 8));
    y = std::max((int)work.top + 8, std::min(y, (int)work.bottom - h - 8));

    hwnd_ = CreateWindowExW(WS_EX_CONTROLPARENT | WS_EX_TOOLWINDOW, kDialogClass, tr(title_).c_str(),
                            WS_POPUP | WS_CLIPCHILDREN, x, y, w, h, owner, nullptr, g_instance, this);
    if (!hwnd_) return 0;
    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, (LONG_PTR)this);
    fonts_.build(scale_);
    onBuild();
    compactControls();
    compactButtons();
    createChildren();
    for (auto& e : edits_) {
        auto it = pendingTexts_.find(e.id);
        if (it != pendingTexts_.end()) SetWindowTextW(e.hwnd, it->second.c_str());
        auto pit = pendingPlaceholders_.find(e.id);
        if (pit != pendingPlaceholders_.end() && !pit->second.empty()) {
            std::wstring cue = tr(pit->second);
            SendMessageW(e.hwnd, EM_SETCUEBANNER, FALSE, (LPARAM)cue.c_str());
        }
        auto rit = pendingReadOnly_.find(e.id);
        if (rit != pendingReadOnly_.end() && rit->second) {
            SendMessageW(e.hwnd, EM_SETREADONLY, TRUE, 0);
        }
    }
    layoutChildren();
    HRGN region = CreateRoundRectRgn(0, 0, w + 1, h + 1, S(6), S(6));
    SetWindowRgn(hwnd_, region, TRUE);
    built_ = true;
    onAfterBuild();

    if (owner) EnableWindow(owner, FALSE);
    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);
    SetForegroundWindow(hwnd_);
    wchar_t capture[MAX_PATH * 2] = {};
    DWORD capLen = GetEnvironmentVariableW(L"DM_DIALOG_CAPTURE_PATH", capture, MAX_PATH * 2);
    if (capLen > 0 && capLen < MAX_PATH * 2) {
        capturePath_ = capture;
        SetTimer(hwnd_, 77, 1300, nullptr);
    }
    for (auto& e : edits_) {
        if (e.hwnd && !e.dark) { SetFocus(e.hwnd); break; }
    }
    onShown();

    MSG msg;
    while (hwnd_ && IsWindow(hwnd_)) {
        BOOL got = GetMessageW(&msg, nullptr, 0, 0);
        if (got == -1) break;
        if (got == 0) {
            if (msg.message == WM_QUIT) PostQuitMessage((int)msg.wParam);
            break;
        }
        if (msg.message == WM_QUIT) {
            PostQuitMessage((int)msg.wParam);
            break;
        }
        if (msg.message == WM_KEYDOWN && (msg.hwnd == hwnd_ || IsChild(hwnd_, msg.hwnd))) {
            if (msg.wParam == VK_ESCAPE) {
                cancel();
                continue;
            }
            if (msg.wParam == VK_RETURN) {
                bool multiline = false;
                if (msg.hwnd != hwnd_) {
                    LONG style = GetWindowLongW(msg.hwnd, GWL_STYLE);
                    if ((style & ES_MULTILINE) != 0) multiline = true;
                }
                if (!multiline) {
                    submit();
                    continue;
                }
            }
        }
        if (msg.hwnd == hwnd_ || IsChild(hwnd_, msg.hwnd)) {
            if (IsDialogMessageW(hwnd_, &msg)) continue;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    int result = result_;
    if (owner && IsWindow(owner)) {
        EnableWindow(owner, TRUE);
        SetForegroundWindow(owner);
        SetFocus(owner);
    }
    if (hwnd_ && IsWindow(hwnd_)) {
        DestroyWindow(hwnd_);
    }
    hwnd_ = nullptr;
    return result;
}

void DialogBase::close(int result) {
    result_ = result;
    if (hwnd_ && IsWindow(hwnd_)) {
        PopupMenu::closeActive();
        onClosed(result);
        // Re-enable and activate the owner BEFORE destroying the dialog.
        // Destroying the foreground popup leaves activation to the system;
        // while the owner is still disabled the system hands focus to the
        // next application window and our main window sinks below it.
        HWND owner = owner_;
        if (owner && IsWindow(owner)) {
            EnableWindow(owner, TRUE);
            SetForegroundWindow(owner);
            SetFocus(owner);
        }
        DestroyWindow(hwnd_);
    }
}

void DialogBase::submit() { close(1); }
void DialogBase::cancel() { close(0); }

void DialogBase::setError(const std::wstring& msg) {
    error_ = msg;
    invalidate();
}
void DialogBase::clearError() {
    if (error_.empty()) return;
    error_.clear();
    invalidate();
}
void DialogBase::invalidate() {
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

std::wstring DialogBase::getText(int id) const {
    for (const auto& e : edits_) {
        if (e.id == id && e.hwnd) {
            int n = GetWindowTextLengthW(e.hwnd);
            std::wstring s((size_t)n + 1, L'\0');
            GetWindowTextW(e.hwnd, &s[0], n + 1);
            s.resize((size_t)n);
            return s;
        }
    }
    return L"";
}
void DialogBase::setText(int id, const std::wstring& text) {
    for (auto& e : edits_) {
        if (e.id == id && e.hwnd) SetWindowTextW(e.hwnd, text.c_str());
    }
}
HWND DialogBase::getEdit(int id) const {
    for (const auto& e : edits_) if (e.id == id) return e.hwnd;
    return nullptr;
}
int DialogBase::getComboIndex(int id) const {
    for (const auto& c : combos_) if (c.id == id) return c.index;
    return 0;
}
void DialogBase::setComboIndex(int id, int index) {
    for (auto& c : combos_) if (c.id == id) c.index = index;
    invalidate();
}
bool DialogBase::getToggle(int id) const {
    for (const auto& t : toggles_) if (t.id == id) return t.checked;
    return false;
}
void DialogBase::setToggle(int id, bool checked) {
    for (auto& t : toggles_) if (t.id == id) t.checked = checked;
    invalidate();
}

bool DialogBase::blockEditNewline(int id) const {
    for (const auto& e : edits_) {
        if (e.id == id) return e.multiline && !e.wantReturn;
    }
    return false;
}

std::wstring DialogBase::editPlaceholder(int id) const {
    auto it = pendingPlaceholders_.find(id);
    if (it == pendingPlaceholders_.end() || it->second.empty()) return L"";
    return tr(it->second);
}

void DialogBase::drawLabel(Gdiplus::Graphics& g, const std::wstring& text, int x, int y, bool muted, bool bold) {
    drawText(g, text, bold ? *fonts_.boldSm : *fonts_.sm, SRectF(x, y, 300, 18),
             muted ? rgb(theme::MUTED) : rgb(theme::TEXT2), Gdiplus::StringAlignmentNear);
}
void DialogBase::drawEyebrow(Gdiplus::Graphics& g, const std::wstring& text, int x, int y, int w) {
    drawText(g, text, *fonts_.boldSm, SRectF(x, y, w, 16), rgb(theme::MUTED), Gdiplus::StringAlignmentNear);
}
void DialogBase::drawSectionTitle(Gdiplus::Graphics& g, const std::wstring& text, int x, int y, int w) {
    drawText(g, text, *fonts_.boldMd, SRectF(x, y, w, 22), rgb(theme::TEXT));
}
void DialogBase::drawHint(Gdiplus::Graphics& g, const std::wstring& text, int x, int y, int w) {
    drawText(g, text, *fonts_.sm, SRectF(x, y, w, 20), rgb(theme::MUTED));
}
void DialogBase::drawField(Gdiplus::Graphics& g, int id, const std::wstring& label) {
    const TextField* f = findEdit(id);
    if (!f) return;
    drawLabel(g, label, (int)std::lround(f->rect.left / scale_), (int)std::lround((f->rect.top - S(22)) / scale_));
    Gdiplus::RectF r((float)f->rect.left, (float)f->rect.top, (float)(f->rect.right - f->rect.left), (float)(f->rect.bottom - f->rect.top));
    bool focus = f->hwnd && GetFocus() == f->hwnd;
    fillRoundRect(g, r, 8.0f * scale_, f->dark ? rgb(0x0F172A) : rgb(focus ? 0xFFFFFF : 0xF7F9FD));
    strokeRoundRect(g, r, 8.0f * scale_, rgb(focus ? theme::ACCENT : 0xC9D5E6), (focus ? 1.6f : 1.0f) * scale_);
}
void DialogBase::drawCombo(Gdiplus::Graphics& g, int id, const std::wstring& label) {
    const ComboField* c = nullptr;
    for (const auto& x : combos_) if (x.id == id) c = &x;
    if (!c) return;
    drawLabel(g, label, (int)std::lround(c->rect.left / scale_), (int)std::lround((c->rect.top - S(22)) / scale_));
    Gdiplus::RectF r((float)c->rect.left, (float)c->rect.top, (float)(c->rect.right - c->rect.left), (float)(c->rect.bottom - c->rect.top));
    fillRoundRect(g, r, 8.0f * scale_, rgb(c->enabled ? theme::SURFACE : theme::SURFACE_ALT));
    strokeRoundRect(g, r, 8.0f * scale_, rgb(c->enabled ? 0xC9D5E6 : theme::BORDER), 1.0f * scale_);
    std::wstring value = (c->index >= 0 && c->index < (int)c->items.size()) ? c->items[c->index] : L"";
    drawText(g, value, *fonts_.sm, Gdiplus::RectF(r.X + 10 * scale_, r.Y, r.Width - 38 * scale_, r.Height), rgb(c->enabled ? theme::TEXT : theme::FAINT));
    drawIcon(g, Icon::ChevronDown, Gdiplus::RectF(r.X + r.Width - 24 * scale_, r.Y + (r.Height - 12 * scale_) / 2, 12 * scale_, 12 * scale_), rgb(c->enabled ? theme::MUTED : theme::FAINT), 1.4f * scale_);
}
void DialogBase::drawToggle(Gdiplus::Graphics& g, int id) {
    const ToggleField* t = nullptr;
    for (const auto& x : toggles_) if (x.id == id) t = &x;
    if (!t) return;
    Gdiplus::RectF box((float)t->box.left, (float)t->box.top, (float)(t->box.right - t->box.left), (float)(t->box.bottom - t->box.top));
    Gdiplus::Color fillColor = t->checked ? (t->enabled ? rgb(theme::ACCENT) : rgb(theme::BORDER_STRONG))
                                         : rgb(theme::SURFACE);
    fillRoundRect(g, box, 5.0f * scale_, fillColor);
    if (!t->checked) strokeRoundRect(g, box, 5.0f * scale_, rgb(theme::BORDER_STRONG), 1.2f * scale_);
    if (t->checked) {
        drawIcon(g, Icon::Check, Gdiplus::RectF(box.X + 3 * scale_, box.Y + 3 * scale_, box.Width - 6 * scale_, box.Height - 6 * scale_),
                 rgb(0xFFFFFF), 2.0f * scale_);
    }
    drawText(g, t->label, *fonts_.base, Gdiplus::RectF(box.X + box.Width + 9 * scale_, box.Y - 2 * scale_, 400 * scale_, box.Height + 4 * scale_),
             t->enabled ? rgb(theme::TEXT2) : rgb(theme::MUTED));
}
void DialogBase::drawButton(Gdiplus::Graphics& g, const DialogButton& b, bool hovered) {
    Gdiplus::RectF r((float)b.rect.left, (float)b.rect.top, (float)(b.rect.right - b.rect.left), (float)(b.rect.bottom - b.rect.top));
    Gdiplus::Color fill, border, text;
    switch (b.style) {
        case ButtonStyle::Primary:
            fill = rgb(hovered ? theme::ACCENT_HOVER : theme::ACCENT);
            border = fill;
            text = rgb(0xFFFFFF);
            break;
        case ButtonStyle::Danger:
            fill = rgb(hovered ? theme::DANGER_SOFT : theme::SURFACE);
            border = rgb(theme::DANGER);
            text = rgb(theme::DANGER);
            break;
        case ButtonStyle::Ghost:
            fill = rgb(hovered ? theme::SURFACE_SOFT : theme::SURFACE);
            border = Gdiplus::Color(0, 0, 0, 0);
            text = rgb(theme::TEXT2);
            break;
        default:
            fill = rgb(hovered ? 0xF0F4FB : 0xFFFFFF);
            border = rgb(theme::BORDER);
            text = rgb(theme::TEXT2);
            break;
    }
    if (!b.enabled) {
        fill = rgb(0xF1F4F9);
        border = rgb(theme::BORDER);
        text = rgb(theme::FAINT);
    }
    fillRoundRect(g, r, 8.0f * scale_, fill);
    if (border.GetA() > 0) strokeRoundRect(g, r, 8.0f * scale_, border, 1.0f * scale_);
    drawText(g, b.label, *fonts_.boldBase, r, text, Gdiplus::StringAlignmentCenter);
}

void DialogBase::paint() {
    if (!hwnd_) return;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    HDC dc = GetDC(hwnd_);
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
    HGDIOBJ old = SelectObject(mem, bmp);
    hits_.clear();
    {
        Gdiplus::Graphics g(mem);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
        Gdiplus::RectF full(0, 0, (float)rc.right, (float)rc.bottom);
        fillRect(g, full, rgb(theme::SURFACE));

        // title bar
        Gdiplus::RectF titleRect(0, 0, (float)rc.right, (float)S(58));
        fillRect(g, titleRect, rgb(theme::SURFACE));
        Gdiplus::Pen div(rgb(theme::BORDER), 1.0f * scale_);
        g.DrawLine(&div, 0.0f, (float)S(58), (float)rc.right, (float)S(58));
        fillRoundRect(g, SRectF(20, 15, 28, 28), 8.0f * scale_, rgb(theme::ACCENT_SOFT));
        drawIcon(g, Icon::Layers, SRectF(25, 20, 18, 18), rgb(theme::ACCENT), 1.6f * scale_);
        drawText(g, title_, *fonts_.boldLg, SRectF(60, 0, logicalW_ - 130, 58), rgb(theme::TEXT));

        int closeW = 52, closeH = 58;
        RECT closeRect = SRect(logicalW_ - closeW, 0, closeW, closeH);
        bool closeHover = hoverCmd_ == CMD_DIALOG_CANCEL;
        int closeWidthPx = closeRect.right - closeRect.left;
        int closeHeightPx = closeRect.bottom - closeRect.top;
        if (closeHover) fillRect(g, Gdiplus::RectF((float)closeRect.left, 0, (float)closeWidthPx, (float)closeHeightPx), rgb(theme::DANGER_SOFT));
        drawIcon(g, Icon::Close, Gdiplus::RectF((float)closeRect.left + (closeWidthPx - S(16)) / 2.0f,
                                                (closeHeightPx - S(16)) / 2.0f, S(16), S(16)),
                 rgb(closeHover ? theme::DANGER : theme::MUTED), 1.7f * scale_);
        addHit(closeRect, CMD_DIALOG_CANCEL);

        onPaint(g, rc);

        // footer divider
        int ft = footerTop();
        g.DrawLine(&div, (float)S(24), (float)ft, (float)(rc.right - S(24)), (float)ft);
        if (!error_.empty()) {
            drawIcon(g, Icon::Warning, SRectF(24, logicalH_ - 45, 16, 16), rgb(theme::DANGER), 1.4f * scale_);
            drawText(g, error_, *fonts_.base, SRectF(46, logicalH_ - 48, logicalW_ - 330, 22), rgb(theme::DANGER), Gdiplus::StringAlignmentNear,
                     Gdiplus::StringAlignmentCenter, false, true);
        }
        for (const auto& b : buttons_) {
            bool hover = hoverCmd_ == b.id;
            drawButton(g, b, hover);
            addHit(b.rect, b.id);
        }
        Gdiplus::Pen border(rgb(theme::BORDER), 1.0f);
        g.DrawRectangle(&border, 0, 0, rc.right - 1, rc.bottom - 1);
    }
    BitBlt(dc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(hwnd_, dc);
}

DialogBase::TextField* DialogBase::findEdit(int id) {
    for (auto& e : edits_) if (e.id == id) return &e;
    return nullptr;
}
const DialogBase::TextField* DialogBase::findEdit(int id) const {
    for (const auto& e : edits_) if (e.id == id) return &e;
    return nullptr;
}
const DialogBase::TextField* DialogBase::findEditByHwnd(HWND hwnd) const {
    for (const auto& e : edits_) if (e.hwnd == hwnd) return &e;
    return nullptr;
}
DialogBase::ComboField* DialogBase::findCombo(int id) {
    for (auto& c : combos_) if (c.id == id) return &c;
    return nullptr;
}
const DialogBase::ComboField* DialogBase::findCombo(int id) const {
    for (const auto& c : combos_) if (c.id == id) return &c;
    return nullptr;
}
DialogBase::ToggleField* DialogBase::findToggle(int id) {
    for (auto& t : toggles_) if (t.id == id) return &t;
    return nullptr;
}

void DialogBase::showComboPopup(ComboField& c) {
    if (!c.enabled) return;
    std::vector<MenuItem> items;
    for (size_t i = 0; i < c.items.size(); ++i) {
        MenuItem it;
        it.label = c.items[i];
        it.cmd = (int)i + 1;
        it.checked = (int)i == c.index;
        items.push_back(it);
    }
    POINT p{ c.rect.left, c.rect.bottom + S(2) };
    ClientToScreen(hwnd_, &p);
    int id = c.id;
    PopupMenu::show(hwnd_, p, items, [this, id](int cmd) {
        if (cmd <= 0) return;
        auto* cc = findCombo(id);
        if (!cc) return;
        cc->index = cmd - 1;
        onComboChanged(id);
        invalidate();
    }, scale_); // same font size as the dialog labels
}

int DialogBase::hitTest(POINT pt) const {
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
        if (pointInRect(it->r, pt)) return it->cmd;
    }
    for (const auto& c : combos_) if (c.enabled && pointInRect(c.rect, pt)) return CMD_DIALOG_OK + 200 + c.id;
    for (const auto& t : toggles_) if (pointInRect(t.hit, pt)) return CMD_DIALOG_OK + 400 + t.id;
    return CMD_NONE;
}

void DialogBase::updateButtonHover(POINT pt) {
    int newHover = CMD_NONE;
    for (auto it = hits_.rbegin(); it != hits_.rend(); ++it) {
        if (pointInRect(it->r, pt)) { newHover = it->cmd; break; }
    }
    if (newHover == CMD_NONE) {
        for (const auto& c : combos_) if (c.enabled && pointInRect(c.rect, pt)) { newHover = CMD_DIALOG_OK + 200 + c.id; break; }
    }
    if (newHover == CMD_NONE) {
        for (const auto& t : toggles_) if (pointInRect(t.hit, pt)) { newHover = CMD_DIALOG_OK + 400 + t.id; break; }
    }
    if (newHover != hoverCmd_) {
        hoverCmd_ = newHover;
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
    bool hand = newHover != CMD_NONE;
    SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
}

void DialogBase::captureWindow() {
    if (!hwnd_ || capturePath_.empty()) return;
    RECT wr;
    GetWindowRect(hwnd_, &wr);
    int w = wr.right - wr.left;
    int h = wr.bottom - wr.top;
    if (w <= 0 || h <= 0) return;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, w, h);
    HGDIOBJ old = SelectObject(mem, bmp);
    BOOL ok = BitBlt(mem, 0, 0, w, h, screen, wr.left, wr.top, SRCCOPY);
    SelectObject(mem, old);
    if (ok) {
        Gdiplus::Bitmap image(bmp, nullptr);
        CLSID clsid;
        if (pngEncoder(&clsid) >= 0) image.Save(capturePath_.c_str(), &clsid, nullptr);
    }
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
}

LRESULT DialogBase::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(hwnd, &ps);
            paint();
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            POINT p{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            updateButtonHover(p);
            onContentMouseMove(p);
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
            TrackMouseEvent(&tme);
            return 0;
        }
        case WM_MOUSELEAVE:
            if (hoverCmd_ != CMD_NONE) {
                hoverCmd_ = CMD_NONE;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_TIMER:
            if (wp == 77 && !capturePath_.empty()) {
                KillTimer(hwnd, 77);
                captureWindow();
                cancel();
                return 0;
            }
            onTimer(wp);
            return 0;
        case WM_NOTIFY: {
            onNotify((NMHDR*)lp);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            POINT p{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            int id = hitTest(p);
            if (id == CMD_DIALOG_CANCEL) {
                cancel();
                return 0;
            }
            for (const auto& b : buttons_) {
                if (b.id == id && b.enabled) {
                    if (id == CMD_DIALOG_OK) submit();
                    else if (id == CMD_DIALOG_CANCEL) cancel();
                    else onButton(id);
                    return 0;
                }
            }
            for (auto& c : combos_) {
                if (pointInRect(c.rect, p)) {
                    showComboPopup(c);
                    return 0;
                }
            }
            for (auto& t : toggles_) {
                if (pointInRect(t.hit, p)) {
                    if (!t.enabled) return 0;
                    t.checked = !t.checked;
                    onToggleChanged(t.id);
                    InvalidateRect(hwnd_, nullptr, FALSE);
                    return 0;
                }
            }
            SetFocus(hwnd_);
            onContentClick(p);
            return 0;
        }
        case WM_LBUTTONDBLCLK: {
            POINT p{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            onContentClick(p);
            return 0;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORSTATIC: {
            HDC dc = (HDC)wp;
            HWND child = (HWND)lp;
            const TextField* f = findEditByHwnd(child);
            if (f && f->dark) {
                SetTextColor(dc, RGB(226, 232, 240));
                SetBkColor(dc, RGB(15, 23, 42));
                return (LRESULT)darkBrush_;
            }
            SetTextColor(dc, RGB(23, 32, 51));
            SetBkColor(dc, RGB(247, 249, 253));
            return (LRESULT)fieldBrush_;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            int code = HIWORD(wp);
            if (code == EN_CHANGE && built_) onEditChanged(id);
            return 0;
        }
        case WM_NCHITTEST: {
            POINT p{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            ScreenToClient(hwnd, &p);
            if (p.y < S(58) && p.x < S(logicalW_ - 52)) return HTCAPTION;
            return HTCLIENT;
        }
        case WM_KEYDOWN:
            onDialogKey(wp);
            return 0;
        case WM_MOUSEWHEEL:
            onMouseWheel(GET_WHEEL_DELTA_WPARAM(wp));
            return 0;
        case WM_CLOSE:
            cancel();
            return 0;
        case WM_SETCURSOR:
            break;
        case WM_NCDESTROY:
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            hwnd_ = nullptr;
            break;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT CALLBACK DialogBase::WndProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    DialogBase* self = (DialogBase*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (msg == WM_NCCREATE) {
        auto* cs = (CREATESTRUCTW*)lp;
        self = (DialogBase*)cs->lpCreateParams;
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self);
    }
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    return self->wndProc(hwnd, msg, wp, lp);
}

} // namespace dm
