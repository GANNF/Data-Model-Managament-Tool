#pragma once

#include "ui.h"
#include "model.h"
#include "ddl.h"
#include <string>
#include <vector>
#include <set>
#include <cstdio>

namespace dm {

// Main window class name, used by single-instance activation.
const wchar_t* mainWindowClass();

class App {
public:
    enum class Selection { None, Entity, Relation };

    App(HINSTANCE instance, int showCmd);
    ~App();

    bool init();
    int run();

    HWND hwnd() const { return hwnd_; }
    HINSTANCE instance() const { return instance_; }
    Project& project() { return project_; }
    const Project& project() const { return project_; }
    float uiScale() const { return scale_; }
    FontSet& fonts() { return fonts_; }
    const FontSet& fonts() const { return fonts_; }
    int S(int v) const { return scaleValue(v, scale_); }
    RECT SRect(int x, int y, int w, int h) const { return makeRect(S(x), S(y), S(w), S(h)); }
    Gdiplus::RectF SRectF(int x, int y, int w, int h) const {
        return Gdiplus::RectF((float)S(x), (float)S(y), (float)S(w), (float)S(h));
    }
    const std::wstring& filePath() const { return filePath_; }
    bool dirty() const { return dirty_; }
    Selection selection() const { return selection_; }
    const std::wstring& selectedId() const { return selectedId_; }
    const std::wstring& activeRegionId() const { return activeRegionId_; }

    void invalidate();
    void markDirty();
    void pushUndo(const std::wstring& label = L"修改模型");
    void logChange(const std::wstring& message);
    // Buffered, append-only audit file with every change (survives the model
    // log cap) plus load/save timing lines for performance tracing.
    void auditLine(const std::wstring& text);
    void flushAudit();
    std::wstring auditPath_;
    HANDLE auditHandle_ = nullptr;
    std::string auditBuffer_;
    std::wstring cachedUser_;
    std::wstring cachedHost_;
    void showToast(const std::wstring& message, bool error = false);
    void setStatusHint(const std::wstring& text);
    void updateProgressWindow(const std::wstring& title, int percent, const std::wstring& stage);
    void hideImportProgressWindow();
    bool confirmDiscardChanges();
    void deleteSelectedEntities();
    void copyEntityAsImage();
    bool saveProject(bool saveAs);
    void openDdlDialog();
    void importExcel();
    void exportExcel();
    void exportReportPdf();
    void openEntityBackgroundDialog();
    void openEntityFontColorDialog();
    void openSettingsDialog();
    void openRootsDialog();
    bool saveScreenshot(const std::wstring& path);
    bool captureDialogForTest(const std::wstring& kind, const std::wstring& path);
    bool captureLevelForTest(const std::wstring& level, const std::wstring& path);
    bool captureEntityDoubleClickForTest(const std::wstring& path);
    bool captureTooltipForTest(const std::wstring& path);
    bool captureFieldSelectionForTest(const std::wstring& path, float zoom = 1.0f);
    bool captureIndexDialogForTest(const std::wstring& path);
    bool captureColorDialogForTest(const std::wstring& path);
    bool captureMaximizedForTest(const std::wstring& path);
    bool captureCanvasZoomForTest(const std::wstring& path, float zoom);
    bool captureImportForTest(const std::wstring& xlsxPath, const std::wstring& shotPath);
    bool captureLargeDdlForTest(const std::wstring& xlsxPath, const std::wstring& shotPath);
    bool captureImportProgressForTest(const std::wstring& shotPath);
    bool captureMultiCopyForTest(const std::wstring& path);
    void loadDemoForTest();

private:
    enum class DragMode { None, Entity, Pan, Marquee, Relation, Sidebar, Click };
    struct SidebarNode {
        bool root = false;
        bool entity = false;
        int regionIndex = 0;
        int entityIndex = 0;
    };
    struct UndoState {
        std::wstring label;
        Project project; // value copy: cheaper than JSON and side-effect free
    };

    static LRESULT CALLBACK WndProcStatic(HWND, UINT, WPARAM, LPARAM);
    LRESULT wndProc(HWND, UINT, WPARAM, LPARAM);
    bool handleShortcut(MSG& msg);

    void createWindow(int showCmd);
    void setupFonts();
    void layoutSearchBox();
    void createSearchBox();
    void ensureBackBuffer();
    void releaseBackBuffer();
    void paint();
    void paintTitlebar(Gdiplus::Graphics& g);
    void paintMenuBar(Gdiplus::Graphics& g);
    void paintToolbar(Gdiplus::Graphics& g);
    void paintSidebar(Gdiplus::Graphics& g);
    std::vector<SidebarNode> sidebarNodes() const;
    int sidebarListTop() const;
    int sidebarListHeight() const;
    int sidebarRowHeight() const;
    int sidebarVisibleRows() const;
    int sidebarMaxScroll() const;
    int sidebarThumbHeight() const;
    int sidebarThumbTop() const;
    RECT sidebarTrackRect() const;
    void paintCanvas(Gdiplus::Graphics& g);
    void paintImportProgress(Gdiplus::Graphics& g);
    void updateImportProgressWindow(int percent, const std::wstring& stage);
    void paintStatusbar(Gdiplus::Graphics& g);
    void paintToast(Gdiplus::Graphics& g);
    void paintTooltip(Gdiplus::Graphics& g);
    void paintEmptyState(Gdiplus::Graphics& g, const RECT& canvas);
    void paintEntityCard(Gdiplus::Graphics& g, const Entity& e, const Region& region, const RECT& rect,
                         bool selected, bool hovered);
    void paintRelation(Gdiplus::Graphics& g, const Relation& r, bool selected);
    void paintMiniPorts(Gdiplus::Graphics& g, const Entity& e, const RECT& card, bool selected);
    bool relationCurve(const Relation& r, Gdiplus::PointF& p0, Gdiplus::PointF& p1,
                       Gdiplus::PointF& p2, Gdiplus::PointF& p3) const;
    static Gdiplus::PointF bezierPoint(const Gdiplus::PointF& p0, const Gdiplus::PointF& p1,
                                       const Gdiplus::PointF& p2, const Gdiplus::PointF& p3, float t);

    RECT contentRect() const;
    RECT sidebarRect() const;
    RECT canvasAreaRect() const;
    RECT canvasFrameRect() const;
    RECT canvasViewRect() const;
    RECT toolbarRect() const;
    RECT statusRect() const;
    RECT menuRect() const;
    RECT titleRect() const;
    RECT entityWorldRect(const Entity& e) const;
    int entityCardHeight(const Entity& e) const;
    int entityRowCount(const Entity& e) const;
    double worldWidth() const;
    double worldHeight() const;
    Gdiplus::PointF worldToScreen(double wx, double wy) const;
    Gdiplus::PointF screenToWorld(double sx, double sy) const;
    RECT worldRectToScreen(const RECT& r) const;
        POINT entityPortScreen(const Entity& e, bool right) const;

        void fitAll();
    void applyActiveRegionView();
    void focusRegion(const std::wstring& regionId);
    void zoomAt(double newZoom, POINT anchor);
    void clampPan();
    void autoLayout();
    void newProject();
    void openProject();
    bool doSave(const std::wstring& path);
    void closeApp();
    void updateWindowTitle();
    void autosaveRecovery();
    void loadRecoveryIfPresent();
    void clearRecovery();
    void afterModelChanged();
    void undo();
    void redo();
    void clearSelection();
    void selectEntity(const std::wstring& id, bool focus);
    void selectRelation(const std::wstring& id);
    void onMouseMove(int x, int y, WPARAM buttons);
    void onLButtonDown(int x, int y, WPARAM buttons);
    void onLButtonUp(int x, int y, WPARAM buttons);
    void onDoubleClick(int x, int y);
    void onMiddleDown(int x, int y);
    void onRightClick(int x, int y);
    void onMouseWheel(int delta, POINT pt);
    void addEntity(const std::wstring& regionId);
    void editEntity(const std::wstring& id, const std::wstring& focusColumnId = L"");
    void duplicateEntity(const std::wstring& id);
    void duplicateSelectedEntities();
    void copySelectedEntities();
    void pasteEntities();
    void deleteEntity(const std::wstring& id);
    void addRelation(const std::wstring& sourceId = L"", const std::wstring& targetId = L"");
    void editRelation(const std::wstring& id);
    void deleteRelation(const std::wstring& id);
    void addRegion();
    void renameRegion(int index);
    void deleteRegion(int index);
    void moveRegion(int index, int delta);
    void openMainMenu(int index, const RECT& itemRect);
    void openExportMenu(const RECT& anchor);
    void openLevelMenu(const RECT& anchor);
    void openDatabaseMenu(const RECT& anchor);
    void openRegionContextMenu(int index, POINT screen);
    void openCanvasContextMenu(POINT screen);
    void executeCommand(int cmd);
    bool isEntityVisible(const Entity& e) const;
    bool isRelationVisible(const Relation& r) const;
    bool entityMatchesSearch(const Entity& e) const;
    int hitTestRelation(POINT pt) const;
    RECT findHitRect(int cmd, int data) const;
    void refreshSearch();
        std::wstring suggestedFileName() const;

    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    int showCmd_ = SW_SHOW;
    Project project_;
    std::wstring filePath_;
    std::wstring recoveryPath_;
        bool dirty_ = false;
    bool demoMode_ = true;
    Selection selection_ = Selection::None;
    std::wstring selectedId_;
    std::wstring activeRegionId_;
    FontSet fonts_;
    float scale_ = 1.0f;
    int width_ = 1600;
    int height_ = 980;
    HDC backDC_ = nullptr;
    HBITMAP backBmp_ = nullptr;
    HGDIOBJ backOldBmp_ = nullptr;
    int backW_ = 0;
    int backH_ = 0;
    std::vector<Hit> hits_;
    int hoverCmd_ = CMD_NONE;
    int hoverData_ = 0;
    POINT mouse_{};
    bool trackingMouse_ = false;
    HWND searchEdit_ = nullptr;
    HFONT searchFont_ = nullptr;
    HBRUSH searchBrush_ = nullptr;
    std::wstring query_;
    bool searchFocused_ = false;

    double zoom_ = 0.9;
    double panX_ = 0.0;
    double panY_ = 0.0;
    bool initialViewDone_ = false;
    bool adjustingMaximize_ = false;
    bool importProgressActive_ = false;
    int importProgressPercent_ = 0;
    std::wstring importProgressStage_;
    HWND importProgressHwnd_ = nullptr;
    bool importing_ = false;
    bool recoverySuppressed_ = false;
    // Autosave only rewrites the recovery file when the model revision moved.
    unsigned long long dirtyRev_ = 0;
    unsigned long long autosavedRev_ = 0;
    bool autosaveFailed_ = false;
    int sidebarScroll_ = 0;
    int sidebarDragStartY_ = 0;
    int sidebarDragStartScroll_ = 0;
    int pendingClickCmd_ = 0;
    RECT pendingClickRect_{};
    std::wstring tooltipText_;
    RECT tooltipAnchor_{};
    std::wstring selectedFieldEntityId_;
    std::wstring selectedFieldColumnId_;
    std::wstring hoverEntityId_;
    bool entityHoverReady_ = false;
    DWORD entityHoverSince_ = 0;
    std::vector<Entity> clipboardEntities_;
    std::vector<Relation> clipboardRelations_;
    std::set<std::wstring> collapsedRegions_;
    // Per-entity field-list collapse state on the canvas (session only).
    std::set<std::wstring> collapsedCards_;
    bool rootCollapsed_ = false;
    std::set<std::wstring> selectedEntities_;
    DragMode dragMode_ = DragMode::None;
    bool dragMoved_ = false;
    bool dragUndoPushed_ = false;
    POINT dragStartScreen_{};
        std::wstring dragEntityId_;
    int dragEntityStartX_ = 0;
    int dragEntityStartY_ = 0;
        double panStartX_ = 0.0;
    double panStartY_ = 0.0;
    RECT marquee_{};
    std::wstring relationSourceId_;
    POINT relationDragPoint_{};

    std::vector<UndoState> undoStack_;
    std::vector<UndoState> redoStack_;
    std::wstring toast_;
    bool toastError_ = false;
    DWORD toastUntil_ = 0;
    std::wstring statusHint_;
    bool closing_ = false;
    HICON iconLarge_ = nullptr;
    HICON iconSmall_ = nullptr;
};

} // namespace dm
