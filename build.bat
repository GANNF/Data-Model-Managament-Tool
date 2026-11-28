@echo off
setlocal
cd /d "%~dp0"

where g++ >nul 2>nul
if errorlevel 1 (
    echo [ERROR] g++ not found in PATH. Install TDM-GCC 10.3+ and retry.
    exit /b 1
)

set "WINDRES=windres"
where windres >nul 2>nul
if errorlevel 1 (
    set "WINDRES=D:\TDM-GCC-64\bin\windres.exe"
    if not exist "%WINDRES%" (
        echo [ERROR] windres not found. Install TDM-GCC and retry.
        exit /b 1
    )
)

if not exist build mkdir build

echo [1/3] Compiling resources...
"%WINDRES%" -I resources resources\app.rc -O coff -o build\app_res.o
if errorlevel 1 exit /b 1

echo [2/3] Compiling and linking Data Model Management Tool...
g++ -std=c++17 -O2 -DNDEBUG -municode -mwindows -Isrc ^
    -static-libgcc -static-libstdc++ ^
    src\main.cpp src\app.cpp src\app_paint.cpp src\app_actions.cpp src\app_events.cpp ^
    src\ui.cpp src\dialogs.cpp src\model.cpp src\ddl.cpp src\json.cpp src\lang.cpp src\util.cpp src\selftest.cpp src\excel.cpp src\report.cpp ^
    build\app_res.o ^
    -o build\DataModelManagementTool.exe ^
    -lgdiplus -lgdi32 -lcomdlg32 -lole32 -luuid -lshell32 -lcomctl32 -ldwmapi -lshlwapi -lbcrypt
if errorlevel 1 exit /b 1

copy /Y build\DataModelManagementTool.exe DataModelManagementTool.exe >nul

echo [3/3] Done.
echo   build\DataModelManagementTool.exe
echo   DataModelManagementTool.exe
echo.
echo Run "build.bat test" to execute the built-in self-test as well.
if /I "%~1"=="test" (
    start /wait "" build\DataModelManagementTool.exe --selftest
)
exit /b 0
