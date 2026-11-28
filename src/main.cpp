#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <exception>
#include <string>

#include "app.h"
#include "selftest.h"

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int showCmd) {
    // Single instance: a second launch just brings the existing window forward.
    HANDLE singleInstance = CreateMutexW(nullptr, TRUE, L"Local\\DataModelManagementTool.SingleInstance");
    bool alreadyRunning = singleInstance && GetLastError() == ERROR_ALREADY_EXISTS;
    if (alreadyRunning) {
        HWND existing = FindWindowW(dm::mainWindowClass(), nullptr);
        if (existing) {
            if (IsIconic(existing)) ShowWindow(existing, SW_RESTORE);
            SetForegroundWindow(existing);
        }
        if (singleInstance) CloseHandle(singleInstance);
        return 0;
    }

    Gdiplus::GdiplusStartupInput input;
    ULONG_PTR token = 0;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok) {
        MessageBoxW(nullptr, L"无法初始化 GDI+ 图形引擎。", L"Data Model Management Tool", MB_ICONERROR | MB_OK);
        return 1;
    }

    int exitCode = 1;
    try {
    if (wcsstr(GetCommandLineW(), L"--selftest") != nullptr) {
        exitCode = dm::runSelfTest();
    } else {
        dm::App app(instance, showCmd);
        if (app.init()) {
            if (wcsstr(GetCommandLineW(), L"--cycle-max") != nullptr) {
                ShowWindow(app.hwnd(), SW_MAXIMIZE);
                ShowWindow(app.hwnd(), SW_RESTORE);
            }
            if (wcsstr(GetCommandLineW(), L"--maximized") != nullptr) {
                ShowWindow(app.hwnd(), SW_MAXIMIZE);
            }
            if (wcsstr(GetCommandLineW(), L"--demo") != nullptr) {
                app.loadDemoForTest();
            }
            if (wcsstr(GetCommandLineW(), L"--shot-ddl-large") != nullptr) {
                app.captureLargeDdlForTest(L"large-import.xlsx", L"screenshot-ddl-large.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-ddl") != nullptr) {
                app.captureDialogForTest(L"ddl", L"screenshot-ddl.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-dblclick") != nullptr) {
                app.captureEntityDoubleClickForTest(L"screenshot-dblclick.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-field-zoom") != nullptr) {
                app.captureFieldSelectionForTest(L"screenshot-field-zoom.png", 1.35f);
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-field") != nullptr) {
                app.captureFieldSelectionForTest(L"screenshot-field.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-progress") != nullptr) {
                app.captureImportProgressForTest(L"screenshot-progress.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-import") != nullptr) {
                app.captureImportForTest(L"large-import.xlsx", L"screenshot-import.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-zoom200") != nullptr) {
                app.captureCanvasZoomForTest(L"screenshot-zoom200.png", 2.0f);
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-canvas70") != nullptr) {
                app.captureCanvasZoomForTest(L"screenshot-canvas70.png", 0.70f);
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-max") != nullptr) {
                app.captureMaximizedForTest(L"screenshot-max.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-color") != nullptr) {
                app.captureColorDialogForTest(L"screenshot-color.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-index") != nullptr) {
                app.captureIndexDialogForTest(L"screenshot-index.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-quickfield-decimal") != nullptr) {
                app.captureDialogForTest(L"quickfield-decimal", L"screenshot-quickfield-decimal.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-quickfield") != nullptr) {
                app.captureDialogForTest(L"quickfield", L"screenshot-quickfield.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-copy") != nullptr) {
                app.captureMultiCopyForTest(L"screenshot-copy.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-tooltip") != nullptr) {
                app.captureTooltipForTest(L"screenshot-tooltip.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-entity-nopart") != nullptr) {
                app.captureDialogForTest(L"entity-nopart", L"screenshot-entity-nopart.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-entity") != nullptr) {
                app.captureDialogForTest(L"entity", L"screenshot-entity.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-relation") != nullptr) {
                app.captureDialogForTest(L"relation", L"screenshot-relation.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-confirm") != nullptr) {
                app.captureDialogForTest(L"confirm", L"screenshot-confirm.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-settings-pg") != nullptr) {
                app.captureDialogForTest(L"settings-pg", L"screenshot-settings-pg.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-settings") != nullptr) {
                app.captureDialogForTest(L"settings", L"screenshot-settings.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-roots") != nullptr) {
                app.captureDialogForTest(L"roots", L"screenshot-roots.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-region") != nullptr) {
                app.captureDialogForTest(L"region", L"screenshot-region.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-concept") != nullptr) {
                app.captureLevelForTest(L"concept", L"screenshot-concept.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--shot-logical") != nullptr) {
                app.captureLevelForTest(L"logical", L"screenshot-logical.png");
                exitCode = 0;
            } else if (wcsstr(GetCommandLineW(), L"--screenshot") != nullptr) {
                SetTimer(app.hwnd(), 98, 1400, nullptr);
                exitCode = app.run();
            } else if (wcsstr(GetCommandLineW(), L"--smoke") != nullptr) {
                SetTimer(app.hwnd(), 99, 1500, nullptr);
                exitCode = app.run();
            } else {
                exitCode = app.run();
            }
        } else {
            MessageBoxW(nullptr, L"无法创建主窗口。", L"Data Model Management Tool", MB_ICONERROR | MB_OK);
        }
    }
    } catch (const std::exception& ex) {
        // Last-resort guard: report instead of terminating silently.
        std::string what = ex.what();
        int n = MultiByteToWideChar(CP_ACP, 0, what.c_str(), -1, nullptr, 0);
        std::wstring msg((size_t)n, L'\0');
        MultiByteToWideChar(CP_ACP, 0, what.c_str(), -1, &msg[0], n);
        MessageBoxW(nullptr, (L"程序遇到未处理的错误：\n" + msg).c_str(),
                    L"Data Model Management Tool", MB_ICONERROR | MB_OK);
        exitCode = 2;
    } catch (...) {
        MessageBoxW(nullptr, L"程序遇到未知错误。", L"Data Model Management Tool", MB_ICONERROR | MB_OK);
        exitCode = 2;
    }

    Gdiplus::GdiplusShutdown(token);
    if (singleInstance) {
        ReleaseMutex(singleInstance);
        CloseHandle(singleInstance);
    }
    return exitCode;
}
