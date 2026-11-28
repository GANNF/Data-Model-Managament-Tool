#pragma once

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0601
#endif
#ifndef WINVER
#define WINVER 0x0601
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <string>
#include <vector>
#include <cstdint>
#include <algorithm>
#include <cmath>
#include <functional>

namespace dm {

std::wstring utf8ToWide(const std::string& s);
std::string wideToUtf8(const std::wstring& s);
std::wstring trim(const std::wstring& s);
std::wstring lower(std::wstring s);
std::wstring upper(std::wstring s);
bool startsWith(const std::wstring& s, const std::wstring& prefix);
bool endsWith(const std::wstring& s, const std::wstring& suffix);
std::vector<std::wstring> split(const std::wstring& s, wchar_t sep);
std::wstring join(const std::vector<std::wstring>& parts, const std::wstring& sep);
std::wstring replaceAll(std::wstring s, const std::wstring& from, const std::wstring& to);
std::wstring formatInt(long long v);
std::wstring newId(const wchar_t* prefix);
std::wstring escapeSqlString(const std::wstring& s);
std::wstring nowLocalString();
std::wstring currentBizDate(const std::wstring& pattern);
std::wstring blendHexText(const std::wstring& hex, int percentWhite);

bool readFileBytes(const std::wstring& path, std::string& out, std::wstring* error = nullptr);
bool writeFileBytesAtomic(const std::wstring& path, const std::string& data, std::wstring* error = nullptr);
bool aesDecrypt(const std::string& iv, const std::string& cipher, std::string& plain, std::wstring* error = nullptr);
bool aesEncryptSalted(const std::string& plain, std::string& salt, std::string& iv, std::string& cipher,
                      std::wstring* error = nullptr);
bool aesDecryptSalted(const std::string& salt, const std::string& iv, const std::string& cipher,
                      std::string& plain, std::wstring* error = nullptr);
// Encrypt-then-MAC helpers: HMAC-SHA256 with a key derived from the same
// fixed base key and the file salt. Used by the v3 .dmt container.
bool saltedHmac(const std::string& salt, const std::string& data, std::string& mac,
                std::wstring* error = nullptr);
bool verifySaltedHmac(const std::string& salt, const std::string& data, const std::string& mac);
bool fileExists(const std::wstring& path);
std::wstring fileName(const std::wstring& path);
std::wstring ensureDmtExtension(const std::wstring& path);
std::wstring getOpenFileName(HWND owner, const wchar_t* filter, const wchar_t* title);
std::wstring getSaveFileName(HWND owner, const wchar_t* filter, const wchar_t* title, const wchar_t* ext, const std::wstring& suggested);
bool copyTextToClipboard(HWND owner, const std::wstring& text);

// GDI+ colour helpers. Hex values are 0xRRGGBB.
inline Gdiplus::Color rgb(uint32_t hex, BYTE alpha = 255) {
    return Gdiplus::Color(alpha, (BYTE)((hex >> 16) & 0xFF), (BYTE)((hex >> 8) & 0xFF), (BYTE)(hex & 0xFF));
}
inline BYTE redOf(uint32_t hex) { return (BYTE)((hex >> 16) & 0xFF); }
inline BYTE greenOf(uint32_t hex) { return (BYTE)((hex >> 8) & 0xFF); }
inline BYTE blueOf(uint32_t hex) { return (BYTE)(hex & 0xFF); }

int scaleValue(int value, float scale);
float dpiScaleForWindow(HWND hwnd);
void enableHighDpi();

} // namespace dm
