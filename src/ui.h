#pragma once

#include "theme.h"
#include "model.h"
#include <gdiplus.h>
#include <memory>
#include <string>
#include <vector>
#include <map>
#include <functional>

namespace dm {

class App;

struct FontSet {
    std::unique_ptr<Gdiplus::FontFamily> family;
    std::unique_ptr<Gdiplus::FontFamily> monoFamily;
    std::unique_ptr<Gdiplus::Font> xs, sm, base, md, lg, xl, title, hero;
    std::unique_ptr<Gdiplus::Font> boldSm, boldBase, boldMd, boldLg, boldXl, boldTitle, boldHero;
    std::unique_ptr<Gdiplus::Font> mono, monoSm;
    std::unique_ptr<Gdiplus::Font> monoBold;
    float scale = 1.0f;

    void build(float dpiScale);
};

enum class Icon {
    None, Plus, Relation, Layout, Fit, Undo, Redo, Close, Min, Max, ChevronDown, ChevronRight,
    Check, Search, Database, Book, Gear, Code, Save, Folder, Trash, Copy, Edit, ZoomIn, ZoomOut,
    Key, Link, Partition, Info, Warning, Table, ArrowRight, Drag, Download, Upload, Spark, Layers,
    Filter, Refresh, CloseSmall
};

void registerUiClasses(HINSTANCE instance);

void fillRoundRect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, const Gdiplus::Color& color);
void strokeRoundRect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, const Gdiplus::Color& color, float width = 1.0f);
void fillRect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, const Gdiplus::Color& color);
void drawSoftShadow(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, int spread = 10);
void drawText(Gdiplus::Graphics& g, const std::wstring& text, Gdiplus::Font& font, const Gdiplus::RectF& rect,
              const Gdiplus::Color& color, Gdiplus::StringAlignment h = Gdiplus::StringAlignmentNear,
              Gdiplus::StringAlignment v = Gdiplus::StringAlignmentCenter, bool wrap = false, bool ellipsis = false,
              int lineLimit = 0);
Gdiplus::SizeF measureText(Gdiplus::Graphics& g, const std::wstring& text, Gdiplus::Font& font, float maxWidth = 10000.0f,
                           bool wrap = false);
void drawIcon(Gdiplus::Graphics& g, Icon icon, const Gdiplus::RectF& r, const Gdiplus::Color& color, float width = 1.6f);
int hitTestHits(const std::vector<Hit>& hits, POINT pt);
const Gdiplus::Font* systemMenuFont(float scale);
int controlFontPixelHeight(float scale);
const std::wstring& uiFontFamilyName();
const std::wstring& codeFontFamilyName();

struct MenuItem {
    std::wstring label;
    std::wstring shortcut;
    int cmd = CMD_NONE;
    bool separator = false;
    bool header = false;
    bool checked = false;
    bool enabled = true;
    std::vector<MenuItem> submenu;
};

class PopupMenu {
public:
    static void show(HWND owner, POINT screenPoint, std::vector<MenuItem> items,
                     std::function<void(int)> callback, float scale);
    static void closeActive();
    static bool isOpen();

private:
    PopupMenu() = default;
};

class DialogBase {
public:
    DialogBase(App* app, std::wstring title, int logicalWidth, int logicalHeight);
    virtual ~DialogBase();

    int exec(HWND owner);
    HWND hwnd() const { return hwnd_; }
    float scale() const { return scale_; }
    int S(int v) const { return scaleValue(v, scale_); }
    RECT SRect(int x, int y, int w, int h) const;
    Gdiplus::RectF SRectF(int x, int y, int w, int h) const;
    static LRESULT CALLBACK WndProcStatic(HWND, UINT, WPARAM, LPARAM);

    void setError(const std::wstring& msg);
    void clearError();
    void invalidate();
    void close(int result);

    std::wstring getText(int id) const;
    void setText(int id, const std::wstring& text);
    HWND getEdit(int id) const;
    int getComboIndex(int id) const;
    void setComboIndex(int id, int index);
    bool getToggle(int id) const;
    void setToggle(int id, bool checked);
    bool blockEditNewline(int id) const;
    // Translated placeholder for an edit (multiline edits paint it themselves,
    // because EM_SETCUEBANNER only works on single-line controls).
    std::wstring editPlaceholder(int id) const;

protected:
    enum class ButtonStyle { Primary, Secondary, Danger, Ghost };

    struct TextField {
        int id = 0;
        HWND hwnd = nullptr;
        RECT rect{};
        bool dark = false;
        bool multiline = false;
        bool wantReturn = false;
    };
    struct ComboField {
        int id = 0;
        RECT rect{};
        std::vector<std::wstring> items;
        int index = 0;
        bool enabled = true;
    };
    struct ToggleField {
        int id = 0;
        RECT box{};
        RECT hit{};
        std::wstring label;
        bool checked = false;
        bool enabled = true;
    };
    struct DialogButton {
        int id = 0;
        RECT rect{};
        std::wstring label;
        ButtonStyle style = ButtonStyle::Secondary;
        bool enabled = true;
        bool fitContent = false; // size the button to its caption (icon-like buttons)
    };

    virtual void onBuild() {}
    virtual void onAfterBuild() {}
    virtual void onShown() {}
    virtual void onPaint(Gdiplus::Graphics& g, const RECT& client) {}
    virtual void onContentClick(POINT pt) { (void)pt; }
    virtual void onContentMouseMove(POINT pt) { (void)pt; }
    virtual void onMouseWheel(int delta) { (void)delta; }
    virtual void onNotify(NMHDR* hdr) { (void)hdr; }
    virtual void onTimer(UINT_PTR id) { (void)id; }
    virtual void onButton(int cmd) { (void)cmd; }
    virtual void onToggleChanged(int id) { (void)id; }
    virtual void onComboChanged(int id) { (void)id; }
    virtual void onEditChanged(int id) { (void)id; }
    virtual void onDialogKey(WPARAM key) { (void)key; }
    virtual void onClosed(int result) { (void)result; }
    virtual void submit();
    virtual void cancel();

    void addEdit(int id, RECT rect, const std::wstring& initial, const std::wstring& placeholder = L"",
                 bool multiline = false, bool dark = false, bool readOnly = false, bool wantReturn = false);
    void addCombo(int id, RECT rect, std::vector<std::wstring> items, int index = 0);
    void addToggle(int id, RECT box, const std::wstring& label, bool checked, bool enabled = true);
    void addButton(int id, RECT rect, const std::wstring& label, ButtonStyle style = ButtonStyle::Secondary,
                   bool enabled = true, bool fitContent = false);
    void compactControls();
    void compactButtons();
    void setEditRect(int id, RECT rect);
    void setEditVisible(int id, bool visible);

    void drawLabel(Gdiplus::Graphics& g, const std::wstring& text, int x, int y, bool muted = false, bool bold = false);
    void drawEyebrow(Gdiplus::Graphics& g, const std::wstring& text, int x, int y, int w);
    void drawField(Gdiplus::Graphics& g, int id, const std::wstring& label);
    void drawCombo(Gdiplus::Graphics& g, int id, const std::wstring& label);
    void drawToggle(Gdiplus::Graphics& g, int id);
    void drawSectionTitle(Gdiplus::Graphics& g, const std::wstring& text, int x, int y, int w);
    void drawButton(Gdiplus::Graphics& g, const DialogButton& b, bool hovered);
    void drawHint(Gdiplus::Graphics& g, const std::wstring& text, int x, int y, int w);
    FontSet& fonts() { return fonts_; }
    const FontSet& fonts() const { return fonts_; }
    std::vector<Hit>& hits() { return hits_; }
    void addHit(RECT r, int cmd, int data = 0);
    int contentTop() const { return S(58); }
    int footerTop() const;
    ComboField* findCombo(int id);
    const ComboField* findCombo(int id) const;

    App* app_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND owner_ = nullptr;
    std::wstring title_;
    std::wstring capturePath_;
    int logicalW_ = 0;
    int logicalH_ = 0;
    int width_ = 0;
    int height_ = 0;
    float scale_ = 1.0f;
    int result_ = 0;
    FontSet fonts_;
    std::vector<TextField> edits_;
    std::vector<ComboField> combos_;
    std::vector<ToggleField> toggles_;
    std::vector<DialogButton> buttons_;
    std::vector<Hit> hits_;
    std::wstring error_;
    int hoverCmd_ = CMD_NONE;
    HBRUSH fieldBrush_ = nullptr;
    HBRUSH darkBrush_ = nullptr;
    HFONT editFont_ = nullptr;
    HFONT monoFont_ = nullptr;

private:
    LRESULT wndProc(HWND, UINT, WPARAM, LPARAM);
    void createChildren();
    void layoutChildren();
    void paint();
    int hitTest(POINT pt) const;
    TextField* findEdit(int id);
    const TextField* findEdit(int id) const;
    const TextField* findEditByHwnd(HWND hwnd) const;
    ToggleField* findToggle(int id);
    void showComboPopup(ComboField& c);
    void updateButtonHover(POINT pt);
    void captureWindow();
    int dialogDpi() const;
    bool built_ = false;
    bool darkEditUsed_ = false;
    std::map<int, std::wstring> pendingTexts_;
    std::map<int, std::wstring> pendingPlaceholders_;
    std::map<int, bool> pendingReadOnly_;
};

} // namespace dm
