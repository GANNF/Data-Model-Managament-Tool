#include "app.h"
#include "dialogs.h"
#include "lang.h"
#include "layout.h"
#include "util.h"
#include "theme.h"

#include <windowsx.h>
#include <dwmapi.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <algorithm>
#include <cmath>
#include <vector>
#include <string>

namespace dm {

using namespace layout;

namespace {

int pngEncoderClsid(CLSID* clsid) {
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

const wchar_t* kMainClass = L"DataModelManagementToolMain";
const wchar_t* kAppTitle = L"Data Model Management Tool";
const wchar_t* kImportProgressClass = L"DataModelManagementToolProgress";

struct ImportProgressView {
    std::wstring title = L"正在导入 Excel";
    int percent = 0;
    std::wstring stage;
};

LRESULT CALLBACK ImportProgressProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    ImportProgressView* view = (ImportProgressView*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (msg == WM_NCCREATE) {
        auto* cs = (CREATESTRUCTW*)lp;
        view = (ImportProgressView*)cs->lpCreateParams;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)view);
    }
    if (!view) return DefWindowProcW(hwnd, msg, wp, lp);
    if (msg == WM_ERASEBKGND) return 1;
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HBRUSH white = CreateSolidBrush(RGB(255, 255, 255));
        FillRect(dc, &rc, white);
        DeleteObject(white);
        FrameRect(dc, &rc, (HBRUSH)GetStockObject(GRAY_BRUSH));
        SetBkMode(dc, TRANSPARENT);
        int dpi = GetDeviceCaps(dc, LOGPIXELSY);
        HFONT title = CreateFontW(-MulDiv(16, dpi, 96), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                  CLEARTYPE_QUALITY, DEFAULT_PITCH, uiFontFamilyName().c_str());
        HFONT body = CreateFontW(-MulDiv(12, dpi, 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                 DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 CLEARTYPE_QUALITY, DEFAULT_PITCH, uiFontFamilyName().c_str());
        HGDIOBJ old = SelectObject(dc, title);
        SetTextColor(dc, RGB(31, 41, 55));
        RECT titleRect{ 22, 16, rc.right - 22, 44 };
        std::wstring titleText = tr(view->title);
        std::wstring stageText = tr(view->stage);
        DrawTextW(dc, titleText.c_str(), -1, &titleRect, DT_SINGLELINE | DT_VCENTER);
        SelectObject(dc, body);
        SetTextColor(dc, RGB(100, 116, 139));
        RECT sr{ 22, 46, rc.right - 22, 68 };
        DrawTextW(dc, stageText.c_str(), -1, &sr, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        RECT bar{ 22, 84, rc.right - 22, 96 };
        HBRUSH bg = CreateSolidBrush(RGB(241, 245, 249));
        FillRect(dc, &bar, bg);
        DeleteObject(bg);
        RECT fillBar = bar;
        fillBar.right = bar.left + (int)((bar.right - bar.left) * std::max(0, std::min(100, view->percent)) / 100.0);
        if (fillBar.right > fillBar.left) {
            HBRUSH accent = CreateSolidBrush(RGB(0, 103, 192));
            FillRect(dc, &fillBar, accent);
            DeleteObject(accent);
        }
        FrameRect(dc, &bar, (HBRUSH)GetStockObject(GRAY_BRUSH));
        SelectObject(dc, title);
        SetTextColor(dc, RGB(0, 103, 192));
        wchar_t pct[16];
        wsprintfW(pct, L"%d%%", view->percent);
        RECT pr{ 22, 106, rc.right - 22, 136 };
        DrawTextW(dc, pct, -1, &pr, DT_SINGLELINE | DT_VCENTER | DT_RIGHT);
        SelectObject(dc, old);
        DeleteObject(title);
        DeleteObject(body);
        EndPaint(hwnd, &ps);
        return 0;
    }
    if (msg == WM_NCDESTROY) {
        delete view;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}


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

void setWindowRegion(HWND hwnd, int w, int h, float scale, bool rounded) {
    if (!rounded) {
        SetWindowRgn(hwnd, nullptr, TRUE);
        return;
    }
    int r = scaleValue(12, scale);
    HRGN region = CreateRoundRectRgn(0, 0, w + 1, h + 1, r, r);
    SetWindowRgn(hwnd, region, TRUE);
}

LRESULT CALLBACK SearchSubclass(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
    App* app = (App*)ref;
    if (!app) return DefSubclassProc(hwnd, msg, wp, lp);
    if (msg == WM_KEYDOWN && wp == VK_RETURN) {
        SetFocus(app->hwnd());
        return 0;
    }
    if (msg == WM_KEYDOWN && wp == VK_ESCAPE) {
        SetWindowTextW(hwnd, L"");
        SetFocus(app->hwnd());
        return 0;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

} // namespace

const wchar_t* mainWindowClass() { return kMainClass; }

App::App(HINSTANCE instance, int showCmd) : instance_(instance), showCmd_(showCmd) {
    project_ = createBlankProject();
    demoMode_ = false;
    dirty_ = false;
    selection_ = Selection::None;
}

App::~App() {
    PopupMenu::closeActive();
    hideImportProgressWindow();
    releaseBackBuffer();
    if (searchFont_) DeleteObject(searchFont_);
    if (searchBrush_) DeleteObject(searchBrush_);
    if (iconLarge_) DestroyIcon(iconLarge_);
    if (iconSmall_) DestroyIcon(iconSmall_);
    if (auditHandle_) {
        auditLine(L"===== " + nowLocalString() + L" 会话结束 =====");
        flushAudit();
        CloseHandle(auditHandle_);
        auditHandle_ = nullptr;
    }
}

bool App::init() {
    enableHighDpi();
    registerUiClasses(instance_);

    WNDCLASSEXW progressClass{};
    progressClass.cbSize = sizeof(progressClass);
    progressClass.lpfnWndProc = ImportProgressProc;
    progressClass.hInstance = instance_;
    progressClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    progressClass.lpszClassName = kImportProgressClass;
    RegisterClassExW(&progressClass);

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DROPSHADOW | CS_DBLCLKS;
    wc.lpfnWndProc = App::WndProcStatic;
    wc.hInstance = instance_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kMainClass;
    wc.hIcon = LoadIconW(instance_, MAKEINTRESOURCEW(1));
    wc.hIconSm = LoadIconW(instance_, MAKEINTRESOURCEW(1));
    if (!wc.hIcon) wc.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    if (!wc.hIconSm) wc.hIconSm = LoadIconW(nullptr, IDI_APPLICATION);
    RegisterClassExW(&wc);

    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    float initialScale = dpiScaleForWindow(nullptr);
    int workW = (int)(work.right - work.left);
    int workH = (int)(work.bottom - work.top);
    int w = std::min((int)std::lround(1600 * initialScale), workW - 80);
    int h = std::min((int)std::lround(980 * initialScale), workH - 80);
    w = std::max(w, std::min((int)std::lround(1280 * initialScale), workW - 20));
    h = std::max(h, std::min((int)std::lround(720 * initialScale), workH - 20));
    int x = work.left + (workW - w) / 2;
    int y = work.top + (workH - h) / 2;

    hwnd_ = CreateWindowExW(WS_EX_APPWINDOW, kMainClass, kAppTitle,
                            WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU | WS_CLIPCHILDREN,
                            x, y, w, h, nullptr, nullptr, instance_, this);
    if (!hwnd_) return false;
    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, (LONG_PTR)this);
    iconLarge_ = LoadIconW(instance_, MAKEINTRESOURCEW(1));
    iconSmall_ = LoadIconW(instance_, MAKEINTRESOURCEW(1));
    if (iconLarge_) SendMessageW(hwnd_, WM_SETICON, ICON_BIG, (LPARAM)iconLarge_);
    if (iconSmall_) SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, (LPARAM)iconSmall_);

    scale_ = dpiScaleForWindow(hwnd_);
    // Load the persisted UI language before creating any control that carries
    // UI text (search placeholder, window title) so they start translated.
    loadUiLang();
    fonts_.build(scale_);
    GetClientRect(hwnd_, &work);
    width_ = work.right;
    height_ = work.bottom;
    setWindowRegion(hwnd_, width_, height_, scale_, true);
    createSearchBox();
    layoutSearchBox();
    updateWindowTitle();

    wchar_t localAppData[MAX_PATH] = {};
    bool haveProfile = SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, 0, localAppData));
    if (haveProfile) {
        recoveryPath_ = std::wstring(localAppData) + L"\\DataModelManagementTool";
        CreateDirectoryW(recoveryPath_.c_str(), nullptr);
        recoveryPath_ += L"\\autosave.dmt";
        auditPath_ = std::wstring(localAppData) + L"\\DataModelManagementTool\\operation.log";
    }
    // Full audit trail: every change, independent of the 400-entry in-model log.
    auto openAudit = [](const std::wstring& path) -> HANDLE {
        return CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    };
    if (!auditPath_.empty()) {
        WIN32_FILE_ATTRIBUTE_DATA fad{};
        if (GetFileAttributesExW(auditPath_.c_str(), GetFileExInfoStandard, &fad) &&
            fad.nFileSizeHigh == 0 && fad.nFileSizeLow > 4u * 1024u * 1024u) {
            std::wstring rotated = auditPath_ + L".1";
            DeleteFileW(rotated.c_str());
            MoveFileExW(auditPath_.c_str(), rotated.c_str(), MOVEFILE_REPLACE_EXISTING);
        }
        auditHandle_ = openAudit(auditPath_);
    }
    if (auditHandle_ == nullptr || auditHandle_ == INVALID_HANDLE_VALUE) {
        auditHandle_ = nullptr;
        // Fall back next to the executable when the profile directory is
        // unavailable (locked-down sandbox or portable install).
        wchar_t module[MAX_PATH] = {};
        if (GetModuleFileNameW(nullptr, module, MAX_PATH) > 0) {
            std::wstring dir = module;
            size_t slash = dir.find_last_of(L"\\/");
            if (slash != std::wstring::npos) {
                std::wstring fallback = dir.substr(0, slash) + L"\\operation.log";
                HANDLE h = openAudit(fallback);
                if (h != INVALID_HANDLE_VALUE) {
                    auditHandle_ = h;
                    auditPath_ = fallback;
                }
            }
        }
    }
    if (auditHandle_) {
        auditLine(L"===== " + nowLocalString() + L" 会话开始 =====");
        flushAudit();
    }
    {
        wchar_t user[256] = {};
        DWORD userLen = GetEnvironmentVariableW(L"USERNAME", user, 256);
        cachedUser_ = (userLen > 0 && userLen < 256) ? std::wstring(user) : L"未知用户";
        wchar_t host[MAX_COMPUTERNAME_LENGTH + 1] = {};
        DWORD hostLen = MAX_COMPUTERNAME_LENGTH + 1;
        cachedHost_ = GetComputerNameW(host, &hostLen) ? std::wstring(host) : L"未知主机";
    }
    loadRecoveryIfPresent();
    SetTimer(hwnd_, 10, 5000, nullptr);
    updateWindowTitle();

    ShowWindow(hwnd_, showCmd_);
    UpdateWindow(hwnd_);
    applyActiveRegionView();
    initialViewDone_ = true;
    InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
}

int App::run() {
    MSG msg;
    BOOL ret;
    while ((ret = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
        if (msg.message == WM_KEYDOWN && handleShortcut(msg)) continue;
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (ret == -1) return 0; // message-loop error: don't spin
    return (int)msg.wParam;
}

LRESULT CALLBACK App::WndProcStatic(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    App* self = (App*)GetWindowLongPtrW(hwnd, GWLP_USERDATA);
    if (msg == WM_NCCREATE) {
        auto* cs = (CREATESTRUCTW*)lp;
        self = (App*)cs->lpCreateParams;
        if (self) {
            self->hwnd_ = hwnd;
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, (LONG_PTR)self);
        }
    }
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    return self->wndProc(hwnd, msg, wp, lp);
}

void App::createSearchBox() {
    searchEdit_ = CreateWindowExW(0, L"EDIT", L"",
                                  WS_CHILD | WS_VISIBLE | ES_LEFT | ES_AUTOHSCROLL | WS_TABSTOP,
                                  0, 0, 10, 10, hwnd_, (HMENU)1001, instance_, nullptr);
    if (!searchEdit_) return;
    searchFont_ = CreateFontW(-controlFontPixelHeight(scale_), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                              OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                              uiFontFamilyName().c_str());
    SendMessageW(searchEdit_, WM_SETFONT, (WPARAM)searchFont_, TRUE);
    SendMessageW(searchEdit_, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(0, 0));
    SendMessageW(searchEdit_, EM_SETCUEBANNER, FALSE, (LPARAM)tr(L"搜索实体、表名或字段").c_str());
    searchBrush_ = CreateSolidBrush(RGB(245, 247, 251));
    SetWindowSubclass(searchEdit_, SearchSubclass, 1, (DWORD_PTR)this);
    layoutSearchBox();
}

void App::layoutSearchBox() {
    if (!searchEdit_) return;
    int x = S(46);
    int y = S(TITLE_H + MENU_H + TOOLBAR_H + 132);
    int w = S(176);
    int h = S(22);
    SetWindowPos(searchEdit_, HWND_TOP, x, y, w, h, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    ShowWindow(searchEdit_, (searchFocused_ || !query_.empty()) ? SW_SHOW : SW_HIDE);
}

void App::setupFonts() {
    fonts_.build(scale_);
    if (searchEdit_) {
        // Select the new font first: deleting a font still selected into the
        // EDIT control fails silently and leaks the old HFONT.
        HFONT old = searchFont_;
        searchFont_ = CreateFontW(-controlFontPixelHeight(scale_), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                                  OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                                  uiFontFamilyName().c_str());
        SendMessageW(searchEdit_, WM_SETFONT, (WPARAM)searchFont_, TRUE);
        if (old) DeleteObject(old);
    }
}

void App::ensureBackBuffer() {
    if (backDC_ && backW_ == width_ && backH_ == height_ && backBmp_) return;
    releaseBackBuffer();
    HDC screen = GetDC(hwnd_);
    backDC_ = CreateCompatibleDC(screen);
    backBmp_ = CreateCompatibleBitmap(screen, width_, height_);
    if (backDC_ && backBmp_) {
        backOldBmp_ = SelectObject(backDC_, backBmp_);
    }
    ReleaseDC(hwnd_, screen);
    backW_ = width_;
    backH_ = height_;
}

void App::releaseBackBuffer() {
    if (backDC_ && backBmp_) {
        // Unselect the bitmap first, otherwise DeleteObject fails silently
        // and the full-window backbuffer leaks on every resize.
        if (backOldBmp_) SelectObject(backDC_, backOldBmp_);
        DeleteObject(backBmp_);
        backOldBmp_ = nullptr;
        backBmp_ = nullptr;
    } else if (backBmp_) {
        // DC creation failed earlier; the bitmap is not selected anywhere.
        DeleteObject(backBmp_);
        backOldBmp_ = nullptr;
        backBmp_ = nullptr;
    }
    if (backDC_) {
        DeleteDC(backDC_);
        backDC_ = nullptr;
    }
    backW_ = backH_ = 0;
}

void App::invalidate() {
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void App::markDirty() {
    dirty_ = true;
    recoverySuppressed_ = false; // user edits after a discard re-enable autosave
    ++dirtyRev_;
    updateWindowTitle();
    invalidate();
}

void App::updateImportProgressWindow(int percent, const std::wstring& stage) {
    updateProgressWindow(L"正在导入 Excel", percent, stage);
}

void App::updateProgressWindow(const std::wstring& title, int percent, const std::wstring& stage) {
    if (!hwnd_) return;
    if (!importProgressHwnd_ || !IsWindow(importProgressHwnd_)) {
        auto* view = new ImportProgressView();
        view->title = title;
        int w = S(500), h = S(170);
        RECT wr{};
        GetWindowRect(hwnd_, &wr);
        int x = wr.left + ((wr.right - wr.left) - w) / 2;
        int y = wr.top + ((wr.bottom - wr.top) - h) / 2;
        importProgressHwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kImportProgressClass, L"",
                                              WS_POPUP | WS_BORDER, x, y, w, h, hwnd_, nullptr,
                                              instance_, view);
        if (!importProgressHwnd_) {
            delete view;
            return;
        }
    }
    auto* view = (ImportProgressView*)GetWindowLongPtrW(importProgressHwnd_, GWLP_USERDATA);
    if (view) {
        view->title = title;
        view->percent = percent;
        view->stage = stage;
    }
    InvalidateRect(importProgressHwnd_, nullptr, FALSE);
    UpdateWindow(importProgressHwnd_);
    if (!IsWindowVisible(importProgressHwnd_)) ShowWindow(importProgressHwnd_, SW_SHOWNOACTIVATE);
}

void App::hideImportProgressWindow() {
    if (importProgressHwnd_ && IsWindow(importProgressHwnd_)) {
        DestroyWindow(importProgressHwnd_);
    }
    importProgressHwnd_ = nullptr;
}

void App::updateWindowTitle() {
    if (!hwnd_) return;
    std::wstring title = fileName(filePath_);
    if (title.empty()) title = sanitizeName(project_.name) + L".dmt";
    const wchar_t* brand = uiLang() == UiLang::En ? L"Data Model Management Tool"
                          : (uiLang() == UiLang::ZhHant ? L"資料模型管理工具" : L"数据模型管理工具");
    // The file name is data: never run it through the translator.
    std::wstring wt = title + (dirty_ ? L" *" : L"") + L" — " + brand;
    SetWindowTextW(hwnd_, wt.c_str());
}

bool App::saveScreenshot(const std::wstring& path) {
    if (!hwnd_ || IsIconic(hwnd_)) return false;
    RECT cr;
    GetClientRect(hwnd_, &cr);
    width_ = cr.right;
    height_ = cr.bottom;
    ensureBackBuffer();
    if (!backBmp_) return false;
    paint();
    Gdiplus::Bitmap image(backBmp_, nullptr);
    CLSID clsid;
    if (pngEncoderClsid(&clsid) < 0) return false;
    return image.Save(path.c_str(), &clsid, nullptr) == Gdiplus::Ok;
}

void App::showToast(const std::wstring& message, bool error) {
    toast_ = message;
    toastError_ = error;
    toastUntil_ = GetTickCount() + 3000;
    if (hwnd_) {
        SetTimer(hwnd_, 1, 3000, nullptr);
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void App::setStatusHint(const std::wstring& text) {
    if (statusHint_ == text) return;
    statusHint_ = text;
    if (hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void App::auditLine(const std::wstring& text) {
    if (!auditHandle_) return;
    auditBuffer_ += wideToUtf8(text + L"\r\n");
    if (auditBuffer_.size() >= 32u * 1024u) flushAudit();
}

void App::flushAudit() {
    if (!auditHandle_) { auditBuffer_.clear(); return; }
    if (!auditBuffer_.empty()) {
        DWORD written = 0;
        WriteFile(auditHandle_, auditBuffer_.data(), (DWORD)auditBuffer_.size(), &written, nullptr);
        auditBuffer_.clear();
    }
    FlushFileBuffers(auditHandle_);
}

void App::logChange(const std::wstring& message) {
    ChangeLogEntry e;
    e.message = message;
    e.time = nowLocalString();
    // Identity is resolved once at startup: querying user/host on every edit
    // showed up in burst-edit profiles.
    e.user = cachedUser_.empty() ? L"未知用户" : cachedUser_;
    e.host = cachedHost_.empty() ? L"未知主机" : cachedHost_;
    auditLine(e.time + L"\t" + e.user + L"\t" + e.host + L"\t" + message);
    project_.changeLog.push_back(std::move(e));
    // Keep the in-model log bounded: unbounded growth also inflates every undo
    // snapshot (each snapshot serializes the whole log). The complete record
    // lives in operation.log.
    constexpr size_t kMaxLogEntries = 400;
    if (project_.changeLog.size() > kMaxLogEntries) {
        project_.changeLog.erase(project_.changeLog.begin(),
                                 project_.changeLog.begin() +
                                     (project_.changeLog.size() - kMaxLogEntries));
    }
    dirty_ = true;
}

void App::pushUndo(const std::wstring& label) {
    logChange(label);
    UndoState st;
    st.label = label;
    st.project = project_;
    undoStack_.push_back(std::move(st));
    if (undoStack_.size() > 50) undoStack_.erase(undoStack_.begin());
    redoStack_.clear();
}

void App::undo() {
    if (undoStack_.empty()) {
        showToast(L"没有可撤销的操作", false);
        return;
    }
    UndoState st = std::move(undoStack_.back());
    undoStack_.pop_back();
    UndoState cur;
    cur.label = st.label;
    cur.project = project_;
    redoStack_.push_back(std::move(cur));
    if (redoStack_.size() > 50) redoStack_.erase(redoStack_.begin());
    project_ = std::move(st.project);
    selection_ = Selection::None;
    selectedId_.clear();
    selectedEntities_.clear();
    selectedFieldEntityId_.clear();
    selectedFieldColumnId_.clear();
    hoverEntityId_.clear();
    entityHoverReady_ = false;
    if (hwnd_) KillTimer(hwnd_, 3);
    if (!activeRegionId_.empty() && !findRegion(project_, activeRegionId_)) activeRegionId_.clear();
    logChange(L"撤销：" + cur.label);
    afterModelChanged();
    showToast(L"已撤销：" + cur.label, false);
    invalidate();
}

void App::redo() {
    if (redoStack_.empty()) {
        showToast(L"没有可重做的操作", false);
        return;
    }
    UndoState st = std::move(redoStack_.back());
    redoStack_.pop_back();
    UndoState cur;
    cur.label = st.label;
    cur.project = project_;
    undoStack_.push_back(std::move(cur));
    if (undoStack_.size() > 50) undoStack_.erase(undoStack_.begin());
    project_ = std::move(st.project);
    selection_ = Selection::None;
    selectedId_.clear();
    selectedEntities_.clear();
    selectedFieldEntityId_.clear();
    selectedFieldColumnId_.clear();
    hoverEntityId_.clear();
    entityHoverReady_ = false;
    if (hwnd_) KillTimer(hwnd_, 3);
    logChange(L"重做：" + cur.label);
    afterModelChanged();
    showToast(L"已重做", false);
    invalidate();
}

void App::clearSelection() {
    selection_ = Selection::None;
    selectedId_.clear();
    selectedEntities_.clear();
    selectedFieldEntityId_.clear();
    selectedFieldColumnId_.clear();
    invalidate();
}

void App::selectEntity(const std::wstring& id, bool focus) {
    const Entity* e = findEntity(project_, id);
    if (!e) return;
    selectedFieldEntityId_.clear();
    selectedFieldColumnId_.clear();
    selection_ = Selection::Entity;
    selectedId_ = id;
    selectedEntities_.clear();
    selectedEntities_.insert(id);
    if (focus) {
        activeRegionId_ = e->regionId;
        fitAll();
    } else {
        activeRegionId_ = e->regionId;
    }
    invalidate();
}

void App::selectRelation(const std::wstring& id) {
    const Relation* r = findRelation(project_, id);
    if (!r) return;
    selectedEntities_.clear();
    selectedFieldEntityId_.clear();
    selectedFieldColumnId_.clear();
    selection_ = Selection::Relation;
    selectedId_ = id;
    invalidate();
}

RECT App::contentRect() const {
    return makeRect(S(SIDEBAR_W), S(TITLE_H + MENU_H + TOOLBAR_H), width_ - S(SIDEBAR_W),
                    height_ - S(TITLE_H + MENU_H + TOOLBAR_H) - S(STATUS_H));
}
RECT App::sidebarRect() const {
    return makeRect(0, S(TITLE_H + MENU_H + TOOLBAR_H), S(SIDEBAR_W),
                    height_ - S(TITLE_H + MENU_H + TOOLBAR_H) - S(STATUS_H));
}

std::vector<App::SidebarNode> App::sidebarNodes() const {
    std::vector<SidebarNode> nodes;
    if (!query_.empty()) {
        for (int i = 0; i < (int)project_.entities.size(); ++i) {
            if (!entityMatchesSearch(project_.entities[(size_t)i])) continue;
            SidebarNode n;
            n.entity = true;
            n.entityIndex = i;
            for (int r = 0; r < (int)project_.regions.size(); ++r) {
                if (project_.regions[(size_t)r].id == project_.entities[(size_t)i].regionId) {
                    n.regionIndex = r;
                    break;
                }
            }
            nodes.push_back(n);
        }
        return nodes;
    }
    SidebarNode root;
    root.root = true;
    nodes.push_back(root);
    if (rootCollapsed_) return nodes;
    for (int r = 0; r < (int)project_.regions.size(); ++r) {
        SidebarNode rn;
        rn.regionIndex = r;
        nodes.push_back(rn);
        if (collapsedRegions_.count(project_.regions[(size_t)r].id)) continue;
        for (int i = 0; i < (int)project_.entities.size(); ++i) {
            if (project_.entities[(size_t)i].regionId != project_.regions[(size_t)r].id) continue;
            SidebarNode en;
            en.entity = true;
            en.regionIndex = r;
            en.entityIndex = i;
            nodes.push_back(en);
        }
    }
    return nodes;
}

int App::sidebarListTop() const { return sidebarRect().top + S(204); }
int App::sidebarListHeight() const {
    return std::max(S(40), height_ - S(STATUS_H) - S(12) - sidebarListTop());
}
int App::sidebarRowHeight() const { return S(28); }
int App::sidebarVisibleRows() const {
    return std::max(1, sidebarListHeight() / sidebarRowHeight());
}
int App::sidebarMaxScroll() const {
    int total = (int)sidebarNodes().size();
    return std::max(0, total - sidebarVisibleRows());
}
int App::sidebarThumbHeight() const {
    int track = sidebarListHeight();
    int total = (int)sidebarNodes().size();
    int visible = sidebarVisibleRows();
    if (total <= visible) return track;
    return std::max(S(32), track * visible / std::max(1, total));
}
int App::sidebarThumbTop() const {
    int maxScroll = sidebarMaxScroll();
    int track = sidebarListHeight();
    int thumb = sidebarThumbHeight();
    if (maxScroll <= 0) return sidebarListTop();
    int scroll = std::max(0, std::min(sidebarScroll_, maxScroll));
    return sidebarListTop() + (track - thumb) * scroll / maxScroll;
}
RECT App::sidebarTrackRect() const {
    return makeRect(sidebarRect().right - S(16), sidebarListTop(), S(8), sidebarListHeight());
}
RECT App::canvasAreaRect() const { return contentRect(); }
RECT App::canvasFrameRect() const {
    RECT c = contentRect();
    RECT f = makeRect(c.left + S(12), c.top + S(12), c.right - c.left - S(24), c.bottom - c.top - S(24));
    if (f.right <= f.left || f.bottom <= f.top) f = c;
    return f;
}

RECT App::canvasViewRect() const {
    RECT f = canvasFrameRect();
    return makeRect(f.left + 1, f.top + 1, f.right - f.left - 2, f.bottom - f.top - 2);
}
RECT App::toolbarRect() const {
    return makeRect(0, S(TITLE_H + MENU_H), width_, S(TOOLBAR_H));
}
RECT App::statusRect() const {
    return makeRect(0, height_ - S(STATUS_H), width_, S(STATUS_H));
}
RECT App::menuRect() const {
    return makeRect(0, S(TITLE_H), width_, S(MENU_H));
}
RECT App::titleRect() const {
    return makeRect(0, 0, width_, S(TITLE_H));
}

int App::entityRowCount(const Entity& e) const {
    if (collapsedCards_.count(e.id)) return 0; // user folded the field list
    return (int)e.columns.size(); // expanded cards show every field
}

int App::entityCardHeight(const Entity& e) const {
    int rows = entityRowCount(e);
    bool folded = collapsedCards_.count(e.id) > 0 && !e.columns.empty();
    int rowH = project_.level == ModelLevel::Physical ? 34 : 26;
    // Accumulate per-row DPI rounding exactly like paintEntityCard (rowY += S(rowH)).
    return S(LANE_HEADER + 8) + rows * S(rowH) + S(folded ? 22 : 8);
}

double App::worldWidth() const {
    if (activeRegionId_.empty()) return S(1100);
    double maxRight = S(900);
    for (const auto& e : project_.entities) {
        if (e.regionId != activeRegionId_) continue;
        RECT r = entityWorldRect(e);
        maxRight = std::max(maxRight, (double)r.right + S(CANVAS_MARGIN));
    }
    return maxRight;
}

double App::worldHeight() const {
    if (activeRegionId_.empty()) return S(720);
    double maxBottom = S(650);
    for (const auto& e : project_.entities) {
        if (e.regionId != activeRegionId_) continue;
        RECT r = entityWorldRect(e);
        maxBottom = std::max(maxBottom, (double)r.bottom + S(CANVAS_MARGIN));
    }
    return maxBottom;
}

RECT App::entityWorldRect(const Entity& e) const {
    int x = S(e.x);
    int y = S(e.y);
    return makeRect(x, y, S(CARD_W), entityCardHeight(e));
}

Gdiplus::PointF App::worldToScreen(double wx, double wy) const {
    RECT view = canvasViewRect();
    return Gdiplus::PointF((float)(view.left + panX_ + wx * zoom_), (float)(view.top + panY_ + wy * zoom_));
}

Gdiplus::PointF App::screenToWorld(double sx, double sy) const {
    RECT view = canvasViewRect();
    return Gdiplus::PointF((float)((sx - view.left - panX_) / zoom_), (float)((sy - view.top - panY_) / zoom_));
}

RECT App::worldRectToScreen(const RECT& r) const {
    Gdiplus::PointF a = worldToScreen(r.left, r.top);
    Gdiplus::PointF b = worldToScreen(r.right, r.bottom);
    return makeRect((int)std::lround(a.X), (int)std::lround(a.Y),
                    (int)std::lround(b.X - a.X), (int)std::lround(b.Y - a.Y));
}



POINT App::entityPortScreen(const Entity& e, bool right) const {
    RECT r = worldRectToScreen(entityWorldRect(e));
    POINT p;
    p.x = right ? r.right : r.left;
    p.y = (r.top + r.bottom) / 2;
    return p;
}

void App::fitAll() {
    RECT view = canvasViewRect();
    if (view.right <= view.left || view.bottom <= view.top) return;
    double ww = worldWidth();
    double wh = worldHeight();
    double zx = (view.right - view.left - S(72)) / std::max(1.0, ww);
    double zy = (view.bottom - view.top - S(60)) / std::max(1.0, wh);
    zoom_ = std::max(0.05, std::min(1.0, std::min(zx, zy)));
    panX_ = 0.0;
    panY_ = 0.0;
    Region* reg = findRegion(project_, activeRegionId_);
    if (reg) reg->zoom = zoom_;
    initialViewDone_ = true;
    invalidate();
}



void App::applyActiveRegionView() {
    Region* reg = findRegion(project_, activeRegionId_);
    if (reg && reg->zoom > 0.0) {
        zoom_ = reg->zoom;
        panX_ = 0.0;
        panY_ = 0.0;
        clampPan();
        initialViewDone_ = true;
        invalidate();
    } else {
        fitAll();
    }
}

void App::focusRegion(const std::wstring& regionId) {
    if (!activeRegionId_.empty()) {
        Region* old = findRegion(project_, activeRegionId_);
        if (old) old->zoom = zoom_;
    }
    activeRegionId_ = regionId;
    selectedFieldEntityId_.clear();
    selectedFieldColumnId_.clear();
    rootCollapsed_ = false;
    if (!regionId.empty()) collapsedRegions_.erase(regionId);
    if (selection_ == Selection::Entity) {
        const Entity* e = findEntity(project_, selectedId_);
        if (!e || (!regionId.empty() && e->regionId != regionId)) {
            selection_ = Selection::None;
            selectedId_.clear();
            selectedEntities_.clear();
        }
    } else if (selection_ == Selection::Relation) {
        if (!regionId.empty()) {
            const Relation* r = findRelation(project_, selectedId_);
            if (!r || !isRelationVisible(*r)) {
                selection_ = Selection::None;
                selectedId_.clear();
            }
        }
    }
    if (regionId.empty()) {
        fitAll();
        return;
    }
    Region* reg = findRegion(project_, regionId);
    if (reg && reg->zoom > 0.0) {
        zoom_ = reg->zoom;
        panX_ = 0.0;
        panY_ = 0.0;
        clampPan();
    } else {
        fitAll();
    }
}

void App::zoomAt(double newZoom, POINT anchor) {
    newZoom = std::max(0.05, std::min(2.0, newZoom));
    if (std::fabs(newZoom - zoom_) < 0.0001) return;
    RECT view = canvasViewRect();
    Gdiplus::PointF w = screenToWorld(anchor.x, anchor.y);
    zoom_ = newZoom;
    panX_ = (anchor.x - view.left) - w.X * zoom_;
    panY_ = (anchor.y - view.top) - w.Y * zoom_;
    clampPan();
    Region* reg = findRegion(project_, activeRegionId_);
    if (reg) reg->zoom = zoom_;
    invalidate();
}

void App::clampPan() {
    RECT view = canvasViewRect();
    double vw = view.right - view.left;
    double vh = view.bottom - view.top;
    double ww = worldWidth() * zoom_;
    double wh = worldHeight() * zoom_;
    if (ww <= vw) panX_ = 0.0;
    else panX_ = std::max(vw - ww, std::min(0.0, panX_));
    if (wh <= vh) panY_ = 0.0;
    else panY_ = std::max(vh - wh, std::min(0.0, panY_));
}

std::wstring App::suggestedFileName() const {
    return sanitizeName(project_.name) + L".dmt";
}

bool App::doSave(const std::wstring& pathIn) {
    std::wstring path = ensureDmtExtension(pathIn);
    std::wstring err;
    ULONGLONG started = GetTickCount64();
    if (!saveProjectFile(path, project_, &err)) {
        auditLine(L"保存失败\t" + path + L"\t" + err);
        flushAudit();
        alertDialog(this, L"保存失败", err.empty() ? L"无法写入模型文件。" : err);
        return false;
    }
    auditLine(L"保存模型\t" + path + L"\t" + formatInt((long long)(GetTickCount64() - started)) + L"ms");
    flushAudit();
    filePath_ = path;
    dirty_ = false;
    demoMode_ = false;
    // A manual save supersedes the crash-recovery copy; leaving it behind can
    // resurrect an older snapshot after a later crash.
    clearRecovery();
    autosavedRev_ = dirtyRev_;
    autosaveFailed_ = false;
    updateWindowTitle();
    showToast(L"模型已保存到 " + fileName(path), false);
    invalidate();
    return true;
}

bool App::saveProject(bool saveAs) {
    std::wstring path = filePath_;
    if (path.empty() || saveAs) {
        static const wchar_t filter[] =
            L"Data Model Management Tool 模型文件 (*.dmt)\0*.dmt\0所有文件 (*.*)\0*.*\0\0";
        std::wstring suggested = saveAs && !filePath_.empty() ? fileName(filePath_) : suggestedFileName();
        path = getSaveFileName(hwnd_, filter, L"保存数据模型", L"dmt", suggested);
        if (path.empty()) return false;
    }
    return doSave(path);
}

bool App::confirmDiscardChanges() {
    if (!dirty_) return true;
    int r = unsavedDialog(this);
    if (r == 2) return false;
    if (r == 1) {
        // User explicitly discarded: stop autosaving this state so a later
        // crash cannot resurrect a model the user chose to throw away.
        clearRecovery();
        recoverySuppressed_ = true;
        return true;
    }
    return saveProject(false);
}

void App::closeApp() {
    if (closing_) return;
    closing_ = true;
    if (!confirmDiscardChanges()) {
        closing_ = false;
        return;
    }
    clearRecovery();
    DestroyWindow(hwnd_);
}

void App::autosaveRecovery() {
    if (recoveryPath_.empty()) return;
    if (!dirty_ || demoMode_ || importing_ || recoverySuppressed_) return;
    // Skip the full re-encrypt + fsync when nothing changed since the last write.
    if (autosavedRev_ == dirtyRev_) return;
    std::wstring err;
    if (!saveProjectFile(recoveryPath_, project_, &err)) {
        if (!autosaveFailed_) {
            autosaveFailed_ = true;
            showToast(L"自动保存失败：" + (err.empty() ? L"无法写入恢复文件" : err), true);
        }
        return;
    }
    autosaveFailed_ = false;
    autosavedRev_ = dirtyRev_;
}

void App::loadRecoveryIfPresent() {
    if (recoveryPath_.empty() || !fileExists(recoveryPath_)) return;
    Project recovered;
    std::wstring err;
    if (!loadProjectFile(recoveryPath_, recovered, &err)) return;
    project_ = std::move(recovered);
    filePath_.clear();
    demoMode_ = false;
    dirty_ = true;
    undoStack_.clear();
    redoStack_.clear();
    clipboardEntities_.clear();
    clipboardRelations_.clear();
    selection_ = Selection::None;
    selectedId_.clear();
    selectedEntities_.clear();
    selectedFieldEntityId_.clear();
    selectedFieldColumnId_.clear();
    activeRegionId_ = project_.regions.empty() ? L"" : project_.regions.front().id;
    collapsedRegions_.clear();
    collapsedCards_.clear();
    rootCollapsed_ = false;
    sidebarScroll_ = 0;
    query_.clear();
    if (searchEdit_) SetWindowTextW(searchEdit_, L"");
    showToast(L"已恢复上次未保存的模型", false);
}

void App::clearRecovery() {
    if (!recoveryPath_.empty()) DeleteFileW(recoveryPath_.c_str());
}

void App::newProject() {
    if (!confirmDiscardChanges()) return;
    project_ = createBlankProject();
    filePath_.clear();
    dirty_ = true;
    demoMode_ = false;
    undoStack_.clear();
    redoStack_.clear();
    clipboardEntities_.clear();
    clipboardRelations_.clear();
    selection_ = Selection::None;
    selectedId_.clear();
    selectedEntities_.clear();
    selectedFieldEntityId_.clear();
    selectedFieldColumnId_.clear();
    activeRegionId_.clear();
    collapsedRegions_.clear();
    collapsedCards_.clear();
    rootCollapsed_ = false;
    sidebarScroll_ = 0;
    query_.clear();
    if (searchEdit_) SetWindowTextW(searchEdit_, L"");
    searchFocused_ = false;
    layoutSearchBox();
    initialViewDone_ = false;
    fitAll();
    updateWindowTitle();
    showToast(L"已新建空白模型，选择区域后开始创建实体", false);
    invalidate();
}

void App::openProject() {
    if (!confirmDiscardChanges()) return;
    static const wchar_t filter[] =
        L"Data Model Management Tool 模型文件 (*.dmt)\0*.dmt\0所有文件 (*.*)\0*.*\0\0";
    std::wstring path = getOpenFileName(hwnd_, filter, L"打开数据模型");
    if (path.empty()) return;
    Project p;
    std::wstring err;
    ULONGLONG started = GetTickCount64();
    if (!loadProjectFile(path, p, &err)) {
        auditLine(L"打开失败\t" + path + L"\t" + err);
        flushAudit();
        alertDialog(this, L"打开失败", err.empty() ? L"无法读取模型文件。" : err);
        return;
    }
    auditLine(L"打开模型\t" + path + L"\t" + formatInt((long long)(GetTickCount64() - started)) +
              L"ms\t实体 " + formatInt((long long)p.entities.size()));
    flushAudit();
    project_ = std::move(p);
    filePath_ = path;
    dirty_ = false;
    demoMode_ = false;
    undoStack_.clear();
    redoStack_.clear();
    clipboardEntities_.clear();
    clipboardRelations_.clear();
    selection_ = Selection::None;
    selectedId_.clear();
    selectedEntities_.clear();
    selectedFieldEntityId_.clear();
    selectedFieldColumnId_.clear();
    activeRegionId_.clear();
    if (!project_.regions.empty()) activeRegionId_ = project_.regions.front().id;
    collapsedRegions_.clear();
    collapsedCards_.clear();
    rootCollapsed_ = false;
    sidebarScroll_ = 0;
    query_.clear();
    if (searchEdit_) SetWindowTextW(searchEdit_, L"");
    searchFocused_ = false;
    layoutSearchBox();
    initialViewDone_ = false;
    applyActiveRegionView();
    updateWindowTitle();
    showToast(L"已打开 " + fileName(path), false);
    invalidate();
}

void App::afterModelChanged() {
    normalizeProject(project_);
    if (selection_ == Selection::Entity && !findEntity(project_, selectedId_)) {
        selection_ = Selection::None;
        selectedId_.clear();
    }
    if (selection_ == Selection::Relation && !findRelation(project_, selectedId_)) {
        selection_ = Selection::None;
        selectedId_.clear();
    }
    for (auto it = selectedEntities_.begin(); it != selectedEntities_.end();) {
        if (!findEntity(project_, *it)) it = selectedEntities_.erase(it);
        else ++it;
    }
    if (selection_ == Selection::Entity) {
        if (selectedId_.empty() || !findEntity(project_, selectedId_)) {
            selectedId_ = selectedEntities_.empty() ? L"" : *selectedEntities_.begin();
            if (selectedId_.empty()) selection_ = Selection::None;
        }
        if (!selectedId_.empty() && !selectedEntities_.count(selectedId_))
            selectedEntities_.insert(selectedId_);
    } else {
        selectedEntities_.clear();
    }
    if (!selectedFieldColumnId_.empty()) {
        if (selection_ != Selection::Entity || selectedFieldEntityId_ != selectedId_) {
            selectedFieldEntityId_.clear();
            selectedFieldColumnId_.clear();
        } else {
            const Entity* fe = findEntity(project_, selectedFieldEntityId_);
            bool found = false;
            if (fe) for (const auto& c : fe->columns) if (c.id == selectedFieldColumnId_) { found = true; break; }
            if (!found) {
                selectedFieldEntityId_.clear();
                selectedFieldColumnId_.clear();
            }
        }
    }
    if (!hoverEntityId_.empty() && !findEntity(project_, hoverEntityId_)) {
        hoverEntityId_.clear();
        entityHoverReady_ = false;
        if (hwnd_) KillTimer(hwnd_, 3);
    }
    if (!activeRegionId_.empty() && !findRegion(project_, activeRegionId_)) {
        activeRegionId_.clear();
        if (!project_.regions.empty()) activeRegionId_ = project_.regions.front().id;
    }
    clampPan();
    markDirty();
}

bool App::isEntityVisible(const Entity& e) const {
    if (activeRegionId_.empty()) return false;
    return e.regionId == activeRegionId_;
}

bool App::isRelationVisible(const Relation& r) const {
    if (activeRegionId_.empty()) return false;
    const Entity* a = findEntity(project_, r.sourceId);
    const Entity* b = findEntity(project_, r.targetId);
    return a && b && a->regionId == activeRegionId_ && b->regionId == activeRegionId_;
}

bool App::entityMatchesSearch(const Entity& e) const {
    if (query_.empty()) return true;
    std::wstring q = lower(trim(query_));
    if (q.empty()) return true;
    if (lower(e.name).find(q) != std::wstring::npos) return true;
    if (lower(e.table).find(q) != std::wstring::npos) return true;
    if (lower(e.comment).find(q) != std::wstring::npos) return true;
    for (const auto& c : e.columns) {
        if (lower(c.name).find(q) != std::wstring::npos) return true;
        if (lower(c.code).find(q) != std::wstring::npos) return true;
    }
    return false;
}

RECT App::findHitRect(int cmd, int data) const {
    for (const auto& h : hits_) {
        if (h.cmd == cmd && (data < 0 || h.data == data)) return h.r;
    }
    return RECT{0, 0, 0, 0};
}

LRESULT App::wndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_NCCALCSIZE:
            if (wp) return 0;
            break;
        case WM_NCHITTEST: {
            POINT p{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            RECT wr;
            GetWindowRect(hwnd, &wr);
            int border = S(6);
            int localX = p.x - wr.left;
            int localY = p.y - wr.top;
            int w = wr.right - wr.left;
            int h = wr.bottom - wr.top;
            bool left = localX < border, right = localX >= w - border;
            bool top = localY < border, bottom = localY >= h - border;
            if (top && left) return HTTOPLEFT;
            if (top && right) return HTTOPRIGHT;
            if (bottom && left) return HTBOTTOMLEFT;
            if (bottom && right) return HTBOTTOMRIGHT;
            if (left) return HTLEFT;
            if (right) return HTRIGHT;
            if (top) return HTTOP;
            if (bottom) return HTBOTTOM;
            if (localY < S(TITLE_H) && localX < w - S(3 * 44)) return HTCAPTION;
            return HTCLIENT;
        }
        case WM_NCLBUTTONDOWN:
            if (wp == HTCAPTION && IsZoomed(hwnd)) return 0;
            break;
        case WM_GETMINMAXINFO: {
            auto* mmi = (MINMAXINFO*)lp;
            mmi->ptMinTrackSize.x = S(1280);
            mmi->ptMinTrackSize.y = S(720);
            HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi{ sizeof(mi) };
            if (GetMonitorInfoW(mon, &mi)) {
                RECT work = mi.rcWork;
                APPBARDATA abd{ sizeof(APPBARDATA) };
                if (SHAppBarMessage(ABM_GETTASKBARPOS, &abd)) {
                    if (abd.uEdge == ABE_BOTTOM && abd.rc.top > work.top && abd.rc.top < work.bottom) {
                        work.bottom = std::min(work.bottom, abd.rc.top);
                    } else if (abd.uEdge == ABE_TOP && abd.rc.bottom > work.top && abd.rc.bottom < work.bottom) {
                        work.top = std::max(work.top, abd.rc.bottom);
                    } else if (abd.uEdge == ABE_LEFT && abd.rc.right > work.left && abd.rc.right < work.right) {
                        work.left = std::max(work.left, abd.rc.right);
                    } else if (abd.uEdge == ABE_RIGHT && abd.rc.left > work.left && abd.rc.left < work.right) {
                        work.right = std::min(work.right, abd.rc.left);
                    }
                }
                int workW = std::max(1, (int)(work.right - work.left));
                int workH = std::max(1, (int)(work.bottom - work.top));
                mmi->ptMinTrackSize.x = std::min(S(1280), workW);
                mmi->ptMinTrackSize.y = std::min(S(720), workH);
                mmi->ptMaxPosition.x = work.left - mi.rcMonitor.left;
                mmi->ptMaxPosition.y = work.top - mi.rcMonitor.top;
                mmi->ptMaxSize.x = workW;
                mmi->ptMaxSize.y = workH;
                mmi->ptMaxTrackSize.x = workW;
                mmi->ptMaxTrackSize.y = workH;
            }
            return 0;
        }
        case WM_CAPTURECHANGED:
            // Losing capture (Alt-Tab, another app grabbing the mouse) must end
            // any drag, otherwise the canvas stays "stuck" in drag mode.
            if (dragMode_ != DragMode::None) {
                dragMode_ = DragMode::None;
                dragEntityId_.clear();
                relationSourceId_.clear();
                pendingClickCmd_ = CMD_NONE;
                dragMoved_ = false;
                dragUndoPushed_ = false;
                ReleaseCapture();
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED) {
                if (wp == SIZE_MAXIMIZED && !adjustingMaximize_) {
                    HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
                    MONITORINFO mi{ sizeof(mi) };
                    if (GetMonitorInfoW(mon, &mi)) {
                        adjustingMaximize_ = true;
                        SetWindowPos(hwnd, nullptr, mi.rcWork.left, mi.rcWork.top,
                                     mi.rcWork.right - mi.rcWork.left, mi.rcWork.bottom - mi.rcWork.top,
                                     SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
                        adjustingMaximize_ = false;
                    }
                }
                RECT rc;
                GetClientRect(hwnd, &rc);
                width_ = rc.right;
                height_ = rc.bottom;
                releaseBackBuffer();
                setWindowRegion(hwnd, width_, height_, scale_, !IsZoomed(hwnd));
                layoutSearchBox();
                if (!initialViewDone_) {
                    fitAll();
                    initialViewDone_ = true;
                } else {
                    clampPan();
                }
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_DPICHANGED: {
            RECT* suggested = (RECT*)lp;
            scale_ = dpiScaleForWindow(hwnd);
            setupFonts();
            SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
                         suggested->right - suggested->left, suggested->bottom - suggested->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            setWindowRegion(hwnd, width_, height_, scale_, !IsZoomed(hwnd));
            layoutSearchBox();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(hwnd, &ps);
            ensureBackBuffer();
            if (backDC_) {
                paint();
                RECT update = ps.rcPaint;
                if (update.right <= update.left || update.bottom <= update.top) {
                    update = makeRect(0, 0, width_, height_);
                }
                int w = update.right - update.left;
                int h = update.bottom - update.top;
                if (w > 0 && h > 0) {
                    BitBlt(dc, update.left, update.top, w, h, backDC_, update.left, update.top, SRCCOPY);
                }
            }
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORSTATIC: {
            if ((HWND)lp == searchEdit_) {
                HDC dc = (HDC)wp;
                SetTextColor(dc, RGB(23, 32, 51));
                SetBkColor(dc, RGB(245, 247, 251));
                return (LRESULT)searchBrush_;
            }
            break;
        }
        case WM_COMMAND: {
            int id = LOWORD(wp);
            int code = HIWORD(wp);
            if (id == 1001 && searchEdit_) {
                if (code == EN_CHANGE) {
                    wchar_t buf[512] = {};
                    GetWindowTextW(searchEdit_, buf, 512);
                    query_ = buf;
                    sidebarScroll_ = 0;
                    ShowWindow(searchEdit_, (searchFocused_ || !query_.empty()) ? SW_SHOW : SW_HIDE);
                    InvalidateRect(hwnd, nullptr, FALSE);
                } else if (code == EN_SETFOCUS || code == EN_KILLFOCUS) {
                    searchFocused_ = (code == EN_SETFOCUS);
                    ShowWindow(searchEdit_, (searchFocused_ || !query_.empty()) ? SW_SHOW : SW_HIDE);
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            }
            return 0;
        }
        case WM_MOUSEMOVE:
            onMouseMove(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), wp);
            return 0;
        case WM_MOUSELEAVE:
            trackingMouse_ = false;
            KillTimer(hwnd, 3);
            hoverEntityId_.clear();
            entityHoverReady_ = false;
            if (hoverCmd_ != CMD_NONE) {
                hoverCmd_ = CMD_NONE;
                hoverData_ = 0;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            return 0;
        case WM_LBUTTONDOWN:
            SetFocus(hwnd);
            onLButtonDown(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), wp);
            return 0;
        case WM_LBUTTONUP:
            onLButtonUp(GET_X_LPARAM(lp), GET_Y_LPARAM(lp), wp);
            return 0;
        case WM_LBUTTONDBLCLK:
            onDoubleClick(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
            return 0;
        case WM_MBUTTONDOWN:
            onMiddleDown(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
            return 0;
        case WM_MBUTTONUP:
            if (dragMode_ == DragMode::Pan) {
                dragMode_ = DragMode::None;
                if (GetCapture() == hwnd_) ReleaseCapture();
            }
            return 0;
        case WM_RBUTTONUP:
            onRightClick(GET_X_LPARAM(lp), GET_Y_LPARAM(lp));
            return 0;
        case WM_MOUSEWHEEL: {
            POINT screen{ GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
            POINT p = screen;
            ScreenToClient(hwnd, &p);
            onMouseWheel(GET_WHEEL_DELTA_WPARAM(wp), p);
            return 0;
        }
        case WM_TIMER:
            if (wp == 1) {
                KillTimer(hwnd, 1);
                toast_.clear();
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (wp == 3) {
                KillTimer(hwnd, 3);
                if (!hoverEntityId_.empty()) {
                    entityHoverReady_ = true;
                    InvalidateRect(hwnd, nullptr, FALSE);
                    POINT p;
                    if (GetCursorPos(&p) && ScreenToClient(hwnd, &p)) {
                        SetCursor(LoadCursorW(nullptr, IDC_ARROW));
                    }
                }
            } else if (wp == 98) {
                KillTimer(hwnd, 98);
                saveScreenshot(L"screenshot-main.png");
                DestroyWindow(hwnd);
            } else if (wp == 99) {
                KillTimer(hwnd, 99);
                DestroyWindow(hwnd);
            } else if (wp == 10) {
                autosaveRecovery();
            }
            return 0;
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE) {
                if (PopupMenu::isOpen()) PopupMenu::closeActive();
                else clearSelection();
                return 0;
            }
            return 0;
        case WM_CLOSE:
            closeApp();
            return 0;
        case WM_DESTROY:
            KillTimer(hwnd, 1);
            releaseBackBuffer();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace dm
