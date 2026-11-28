#include "util.h"
#include "lang.h"
#include <commdlg.h>
#include <bcrypt.h>
#include <cstdio>
#include <cstring>
#include <cwctype>
#include <atomic>

namespace dm {

namespace {
std::atomic<unsigned long long> g_idCounter{1};
}

std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring out((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n);
    return out;
}

std::string wideToUtf8(const std::wstring& s) {
    if (s.empty()) return "";
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return "";
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), &out[0], n, nullptr, nullptr);
    return out;
}

std::wstring trim(const std::wstring& s) {
    size_t a = 0, b = s.size();
    while (a < b && iswspace(s[a])) ++a;
    while (b > a && iswspace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

std::wstring lower(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towlower(c);
    return s;
}

std::wstring upper(std::wstring s) {
    for (auto& c : s) c = (wchar_t)towupper(c);
    return s;
}

bool startsWith(const std::wstring& s, const std::wstring& prefix) {
    return s.size() >= prefix.size() && s.compare(0, prefix.size(), prefix) == 0;
}

bool endsWith(const std::wstring& s, const std::wstring& suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::vector<std::wstring> split(const std::wstring& s, wchar_t sep) {
    std::vector<std::wstring> out;
    size_t start = 0;
    for (size_t i = 0; i <= s.size(); ++i) {
        if (i == s.size() || s[i] == sep) {
            out.push_back(s.substr(start, i - start));
            start = i + 1;
        }
    }
    return out;
}

std::wstring join(const std::vector<std::wstring>& parts, const std::wstring& sep) {
    std::wstring out;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i) out += sep;
        out += parts[i];
    }
    return out;
}

std::wstring replaceAll(std::wstring s, const std::wstring& from, const std::wstring& to) {
    if (from.empty()) return s;
    size_t pos = 0;
    while ((pos = s.find(from, pos)) != std::wstring::npos) {
        s.replace(pos, from.size(), to);
        pos += to.size();
    }
    return s;
}

std::wstring formatInt(long long v) { return std::to_wstring(v); }

std::wstring newId(const wchar_t* prefix) {
    unsigned long long n = g_idCounter.fetch_add(1);
    unsigned long long t = (unsigned long long)GetTickCount64();
    wchar_t buf[96];
    swprintf(buf, 96, L"%s%llx_%llx", prefix ? prefix : L"x", t, n);
    return buf;
}

std::wstring escapeSqlString(const std::wstring& s) {
    std::wstring t = replaceAll(s, L"'", L"''");
    t = replaceAll(t, L"\r\n", L"\\n");
    t = replaceAll(t, L"\r", L"\\n");
    t = replaceAll(t, L"\n", L"\\n");
    return t;
}

std::wstring nowLocalString() {
    SYSTEMTIME st;
    GetLocalTime(&st);
    wchar_t buf[64];
    swprintf(buf, 64, L"%04d-%02d-%02d %02d:%02d:%02d",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return buf;
}

std::wstring currentBizDate(const std::wstring& pattern) {
    SYSTEMTIME st;
    GetLocalTime(&st);
    std::wstring p = pattern.empty() ? L"yyyyMMdd" : pattern;
    auto pad2 = [](int v) { wchar_t b[8]; swprintf(b, 8, L"%02d", v); return std::wstring(b); };
    auto pad4 = [](int v) { wchar_t b[8]; swprintf(b, 8, L"%04d", v); return std::wstring(b); };
    p = replaceAll(p, L"yyyy", pad4(st.wYear));
    p = replaceAll(p, L"MM", pad2(st.wMonth));
    p = replaceAll(p, L"dd", pad2(st.wDay));
    p = replaceAll(p, L"HH", pad2(st.wHour));
    p = replaceAll(p, L"mm", pad2(st.wMinute));
    p = replaceAll(p, L"ss", pad2(st.wSecond));
    return p;
}

std::wstring blendHexText(const std::wstring& hex, int percentWhite) {
    uint32_t v = 0;
    std::wstring h = hex;
    if (!h.empty() && h[0] == L'#') h = h.substr(1);
    if (h.size() == 6) {
        wchar_t* end = nullptr;
        v = (uint32_t)wcstoul(h.c_str(), &end, 16);
        if (!end || end != h.c_str() + 6) v = 0x3E63DD;
    } else {
        v = 0x3E63DD;
    }
    int p = std::max(0, std::min(100, percentWhite));
    int r = redOf(v), g = greenOf(v), b = blueOf(v);
    r = (r * (100 - p) + 255 * p) / 100;
    g = (g * (100 - p) + 255 * p) / 100;
    b = (b * (100 - p) + 255 * p) / 100;
    wchar_t buf[16];
    swprintf(buf, 16, L"#%02X%02X%02X", r, g, b);
    return buf;
}

bool readFileBytes(const std::wstring& path, std::string& out, std::wstring* error) {
    out.clear();
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        if (error) *error = L"无法打开文件（错误 " + formatInt(GetLastError()) + L"）";
        return false;
    }
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(h, &size)) {
        CloseHandle(h);
        if (error) *error = L"无法读取文件大小";
        return false;
    }
    if (size.QuadPart > 200LL * 1024 * 1024) {
        CloseHandle(h);
        if (error) *error = L"文件过大，超过 200MB";
        return false;
    }
    out.resize((size_t)size.QuadPart);
    size_t done = 0;
    DWORD got = 0;
    while (done < out.size()) {
        DWORD want = (DWORD)std::min<size_t>(out.size() - done, 1 << 20);
        if (!ReadFile(h, &out[done], want, &got, nullptr) || got == 0) {
            CloseHandle(h);
            if (error) *error = L"读取文件失败（错误 " + formatInt(GetLastError()) + L"）";
            out.clear();
            return false;
        }
        done += got;
    }
    CloseHandle(h);
    return true;
}

bool writeFileBytesAtomic(const std::wstring& path, const std::string& data, std::wstring* error) {
    // Unique per-call temp name (PID + tick) so concurrent saves never collide.
    std::wstring tmp = path + L".tmp-" + formatInt((long long)GetCurrentProcessId()) +
                       L"-" + formatInt((long long)GetTickCount());
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        if (error) *error = L"无法写入临时文件（错误 " + formatInt(GetLastError()) + L"）";
        return false;
    }
    size_t done = 0;
    DWORD wrote = 0;
    while (done < data.size()) {
        DWORD want = (DWORD)std::min<size_t>(data.size() - done, 1 << 20);
        if (!WriteFile(h, data.data() + done, want, &wrote, nullptr) || wrote == 0) {
            CloseHandle(h);
            DeleteFileW(tmp.c_str());
            if (error) *error = L"写入文件失败（错误 " + formatInt(GetLastError()) + L"）";
            return false;
        }
        done += wrote;
    }
    if (!FlushFileBuffers(h)) {
        CloseHandle(h);
        DeleteFileW(tmp.c_str());
        if (error) *error = L"写入文件失败：缓冲区刷新失败。";
        return false;
    }
    CloseHandle(h);
    // Prefer ReplaceFileW: it preserves the target's ACLs/attributes and keeps
    // a one-generation backup. Fall back to MoveFileEx when the target is new
    // or the filesystem does not support it.
    bool replaced = false;
    if (fileExists(path)) {
        std::wstring backup = path + L".bak";
        if (ReplaceFileW(path.c_str(), tmp.c_str(), backup.c_str(), REPLACEFILE_IGNORE_MERGE_ERRORS,
                         nullptr, nullptr)) {
            replaced = true;
        }
    }
    if (!replaced &&
        !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        if (error) *error = L"替换目标文件失败（错误 " + formatInt(GetLastError()) + L"）";
        return false;
    }
    return true;
}

bool fileExists(const std::wstring& path) {
    DWORD a = GetFileAttributesW(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::wstring fileName(const std::wstring& path) {
    size_t pos = path.find_last_of(L"\\/");
    return pos == std::wstring::npos ? path : path.substr(pos + 1);
}



std::wstring ensureDmtExtension(const std::wstring& path) {
    if (path.empty()) return path;
    size_t slash = path.find_last_of(L"\\/");
    size_t dot = path.find_last_of(L'.');
    if (dot == std::wstring::npos || (slash != std::wstring::npos && dot < slash)) return path + L".dmt";
    return path;
}

// Translate the human-readable descriptions of a Win32 filter string
// ("desc\0pattern\0desc\0pattern\0\0") while leaving glob patterns intact.
static std::wstring translateFilter(const wchar_t* filter) {
    if (!filter) return L"";
    std::wstring out;
    const wchar_t* p = filter;
    int index = 0;
    while (*p) {
        std::wstring seg(p);
        out += (index % 2 == 0) ? tr(seg) : seg;
        out.push_back(L'\0');
        p += seg.size() + 1;
        ++index;
    }
    out.push_back(L'\0');
    return out;
}

std::wstring getOpenFileName(HWND owner, const wchar_t* filter, const wchar_t* title) {
    std::wstring filterText = translateFilter(filter);
    std::wstring titleText = tr(title ? title : L"");
    wchar_t buf[MAX_PATH * 4] = {};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filterText.c_str();
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH * 4;
    ofn.lpstrTitle = titleText.c_str();
    ofn.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) return buf;
    return L"";
}

std::wstring getSaveFileName(HWND owner, const wchar_t* filter, const wchar_t* title, const wchar_t* ext, const std::wstring& suggested) {
    std::wstring filterText = translateFilter(filter);
    std::wstring titleText = tr(title ? title : L"");
    wchar_t buf[MAX_PATH * 4] = {};
    if (!suggested.empty()) wcsncpy(buf, suggested.c_str(), MAX_PATH * 4 - 1);
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filterText.c_str();
    ofn.lpstrFile = buf;
    ofn.nMaxFile = MAX_PATH * 4;
    ofn.lpstrTitle = titleText.c_str();
    ofn.lpstrDefExt = ext;
    ofn.Flags = OFN_EXPLORER | OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetSaveFileNameW(&ofn)) return buf;
    return L"";
}

bool copyTextToClipboard(HWND owner, const std::wstring& text) {
    if (!OpenClipboard(owner)) return false;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (!mem) {
        CloseClipboard();
        return false;
    }
    void* p = GlobalLock(mem);
    if (!p) {
        GlobalFree(mem);
        CloseClipboard();
        return false;
    }
    memcpy(p, text.c_str(), bytes);
    GlobalUnlock(mem);
    if (!SetClipboardData(CF_UNICODETEXT, mem)) {
        GlobalFree(mem);
        CloseClipboard();
        return false;
    }
    CloseClipboard();
    return true;
}

int scaleValue(int value, float scale) {
    return (int)std::lround((double)value * scale);
}

float dpiScaleForWindow(HWND hwnd) {
    typedef UINT (WINAPI *GetDpiForWindowFn)(HWND);
    static GetDpiForWindowFn fn = nullptr;
    static bool tried = false;
    if (!tried) {
        tried = true;
        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        if (user32) fn = (GetDpiForWindowFn)GetProcAddress(user32, "GetDpiForWindow");
    }
    if (fn && hwnd) {
        UINT dpi = fn(hwnd);
        if (dpi >= 72) return dpi / 96.0f;
    }
    HDC dc = GetDC(nullptr);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(nullptr, dc);
    return dpi > 0 ? dpi / 96.0f : 1.0f;
}

void enableHighDpi() {
    typedef BOOL (WINAPI *SetCtxFn)(void*);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        auto fn = (SetCtxFn)GetProcAddress(user32, "SetProcessDpiAwarenessContext");
        if (fn && fn((void*)-4)) return;
    }
    SetProcessDPIAware();
}

bool aesDecrypt(const std::string& iv, const std::string& cipher, std::string& plain, std::wstring* error) {
    static const BYTE keyBytes[32] = {
        0x4D,0x6F,0x64,0x65,0x6C,0x65,0x72,0x2D,0x41,0x45,0x53,0x2D,0x32,0x35,0x36,0x2D,
        0x44,0x61,0x74,0x61,0x43,0x72,0x61,0x66,0x74,0x2D,0x4B,0x65,0x79,0x2D,0x30,0x31
    };
    if (iv.size() != 16 || cipher.empty() || (cipher.size() % 16) != 0) {
        if (error) *error = L"加密文件格式不正确。";
        return false;
    }
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_KEY_HANDLE key = nullptr;
    bool ok = false;
    do {
        if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_AES_ALGORITHM, nullptr, 0))) break;
        if (!BCRYPT_SUCCESS(BCryptSetProperty(alg, BCRYPT_CHAINING_MODE,
                                              (PUCHAR)BCRYPT_CHAIN_MODE_CBC,
                                              (ULONG)sizeof(BCRYPT_CHAIN_MODE_CBC), 0))) break;
        DWORD objLen = 0, got = 0;
        if (!BCRYPT_SUCCESS(BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objLen,
                                              sizeof(objLen), &got, 0))) break;
        std::vector<BYTE> keyObj(objLen);
        if (!BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(alg, &key, keyObj.data(), objLen,
                                                       (PUCHAR)keyBytes, sizeof(keyBytes), 0))) break;
        std::vector<BYTE> ivBytes(iv.begin(), iv.end());
        std::vector<BYTE> out(cipher.size() + 16);
        ULONG outLen = 0;
        NTSTATUS st = BCryptDecrypt(key, (PUCHAR)cipher.data(), (ULONG)cipher.size(), nullptr,
                                    ivBytes.data(), (ULONG)ivBytes.size(), out.data(),
                                    (ULONG)out.size(), &outLen, BCRYPT_BLOCK_PADDING);
        if (!BCRYPT_SUCCESS(st)) break;
        out.resize(outLen);
        plain.assign((const char*)out.data(), out.size());
        ok = true;
    } while (false);
    if (key) BCryptDestroyKey(key);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    if (!ok && error) *error = L"AES 解密失败，模型文件可能已损坏。";
    return ok;
}

static bool deriveSaltedKey(const std::string& salt, std::vector<BYTE>& outKey, std::wstring* error) {
    static const BYTE baseKey[32] = {
        0x4D,0x6F,0x64,0x65,0x6C,0x65,0x72,0x2D,0x41,0x45,0x53,0x2D,0x32,0x35,0x36,0x2D,
        0x44,0x61,0x74,0x61,0x43,0x72,0x61,0x66,0x74,0x2D,0x4B,0x65,0x79,0x2D,0x30,0x31
    };
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    bool ok = false;
    DWORD objLen = 0, hashLen = 0, got = 0;
    std::vector<BYTE> hashObj;
    do {
        if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0))) break;
        if (!BCRYPT_SUCCESS(BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objLen,
                                              sizeof(objLen), &got, 0))) break;
        if (!BCRYPT_SUCCESS(BCryptGetProperty(alg, BCRYPT_HASH_LENGTH, (PUCHAR)&hashLen,
                                              sizeof(hashLen), &got, 0))) break;
        hashObj.resize(objLen);
        if (!BCRYPT_SUCCESS(BCryptCreateHash(alg, &hash, hashObj.data(), objLen, nullptr, 0, 0))) break;
        if (!BCRYPT_SUCCESS(BCryptHashData(hash, (PUCHAR)baseKey, sizeof(baseKey), 0))) break;
        if (!BCRYPT_SUCCESS(BCryptHashData(hash, (PUCHAR)salt.data(), (ULONG)salt.size(), 0))) break;
        outKey.assign(hashLen, 0);
        if (!BCRYPT_SUCCESS(BCryptFinishHash(hash, outKey.data(), hashLen, 0))) break;
        outKey.resize(32);
        ok = true;
    } while (false);
    if (hash) BCryptDestroyHash(hash);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    if (!ok && error) *error = L"密钥派生失败。";
    return ok;
}

static bool aesCryptSalted(bool encrypt, const std::string& salt, const std::string& iv,
                           const std::string& input, std::string& output, std::wstring* error) {
    if (salt.empty() || iv.size() != 16) {
        if (error) *error = L"加盐加密参数不正确。";
        return false;
    }
    if (!encrypt && (input.empty() || (input.size() % 16) != 0)) {
        if (error) *error = L"加密文件格式不正确。";
        return false;
    }
    std::vector<BYTE> keyBytes;
    if (!deriveSaltedKey(salt, keyBytes, error)) return false;

    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_KEY_HANDLE key = nullptr;
    bool ok = false;
    do {
        if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_AES_ALGORITHM, nullptr, 0))) break;
        if (!BCRYPT_SUCCESS(BCryptSetProperty(alg, BCRYPT_CHAINING_MODE,
                                              (PUCHAR)BCRYPT_CHAIN_MODE_CBC,
                                              (ULONG)sizeof(BCRYPT_CHAIN_MODE_CBC), 0))) break;
        DWORD objLen = 0, got = 0;
        if (!BCRYPT_SUCCESS(BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objLen,
                                              sizeof(objLen), &got, 0))) break;
        std::vector<BYTE> keyObj(objLen);
        if (!BCRYPT_SUCCESS(BCryptGenerateSymmetricKey(alg, &key, keyObj.data(), objLen,
                                                       keyBytes.data(), (ULONG)keyBytes.size(), 0))) break;
        std::vector<BYTE> ivBytes(iv.begin(), iv.end());
        std::vector<BYTE> out(input.size() + 32);
        ULONG outLen = 0;
        NTSTATUS st;
        if (encrypt) {
            st = BCryptEncrypt(key, (PUCHAR)input.data(), (ULONG)input.size(), nullptr,
                               ivBytes.data(), (ULONG)ivBytes.size(), out.data(),
                               (ULONG)out.size(), &outLen, BCRYPT_BLOCK_PADDING);
        } else {
            st = BCryptDecrypt(key, (PUCHAR)input.data(), (ULONG)input.size(), nullptr,
                               ivBytes.data(), (ULONG)ivBytes.size(), out.data(),
                               (ULONG)out.size(), &outLen, BCRYPT_BLOCK_PADDING);
        }
        if (!BCRYPT_SUCCESS(st)) break;
        out.resize(outLen);
        output.assign((const char*)out.data(), out.size());
        ok = true;
    } while (false);
    if (key) BCryptDestroyKey(key);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    if (!ok && error) *error = encrypt ? L"AES 加盐加密失败。" : L"AES 加盐解密失败，模型文件可能已损坏。";
    return ok;
}

bool aesEncryptSalted(const std::string& plain, std::string& salt, std::string& iv, std::string& cipher,
                      std::wstring* error) {
    std::vector<BYTE> saltBytes(16), ivBytes(16);
    if (!BCRYPT_SUCCESS(BCryptGenRandom(nullptr, saltBytes.data(), (ULONG)saltBytes.size(),
                                        BCRYPT_USE_SYSTEM_PREFERRED_RNG))) {
        if (error) *error = L"生成盐值失败。";
        return false;
    }
    if (!BCRYPT_SUCCESS(BCryptGenRandom(nullptr, ivBytes.data(), (ULONG)ivBytes.size(),
                                        BCRYPT_USE_SYSTEM_PREFERRED_RNG))) {
        if (error) *error = L"生成 IV 失败。";
        return false;
    }
    salt.assign((const char*)saltBytes.data(), saltBytes.size());
    iv.assign((const char*)ivBytes.data(), ivBytes.size());
    return aesCryptSalted(true, salt, iv, plain, cipher, error);
}

bool aesDecryptSalted(const std::string& salt, const std::string& iv, const std::string& cipher,
                      std::string& plain, std::wstring* error) {
    if (salt.size() != 16 || iv.size() != 16 || cipher.empty() || (cipher.size() % 16) != 0) {
        if (error) *error = L"加密文件格式不正确。";
        return false;
    }
    return aesCryptSalted(false, salt, iv, cipher, plain, error);
}

// ---------------------------------------------------------------------------
// HMAC-SHA256 (encrypt-then-MAC for the v3 .dmt container)
// ---------------------------------------------------------------------------
static bool hmacSha256(const std::vector<BYTE>& key, const std::string& data,
                       std::string& mac, std::wstring* error) {
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    bool ok = false;
    DWORD objLen = 0, hashLen = 0, got = 0;
    std::vector<BYTE> hashObj;
    do {
        if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr,
                                                         BCRYPT_ALG_HANDLE_HMAC_FLAG))) break;
        if (!BCRYPT_SUCCESS(BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objLen,
                                              sizeof(objLen), &got, 0))) break;
        if (!BCRYPT_SUCCESS(BCryptGetProperty(alg, BCRYPT_HASH_LENGTH, (PUCHAR)&hashLen,
                                              sizeof(hashLen), &got, 0))) break;
        hashObj.resize(objLen);
        if (!BCRYPT_SUCCESS(BCryptCreateHash(alg, &hash, hashObj.data(), objLen,
                                              (PUCHAR)key.data(), (ULONG)key.size(), 0))) break;
        if (!data.empty() &&
            !BCRYPT_SUCCESS(BCryptHashData(hash, (PUCHAR)data.data(), (ULONG)data.size(), 0))) break;
        std::vector<BYTE> digest(hashLen);
        if (!BCRYPT_SUCCESS(BCryptFinishHash(hash, digest.data(), hashLen, 0))) break;
        mac.assign((const char*)digest.data(), digest.size());
        ok = true;
    } while (false);
    if (hash) BCryptDestroyHash(hash);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    if (!ok && error) *error = L"消息认证码计算失败。";
    return ok;
}

static std::vector<BYTE> deriveMacKey(const std::string& salt, bool* ok) {
    static const BYTE baseKey[32] = {
        0x4D,0x6F,0x64,0x65,0x6C,0x65,0x72,0x2D,0x41,0x45,0x53,0x2D,0x32,0x35,0x36,0x2D,
        0x44,0x61,0x74,0x61,0x43,0x72,0x61,0x66,0x74,0x2D,0x4B,0x65,0x79,0x2D,0x30,0x31
    };
    static const char tag[] = "DMT-MAC";
    std::vector<BYTE> key;
    BCRYPT_ALG_HANDLE alg = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    bool done = false;
    do {
        if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0))) break;
        DWORD objLen = 0, hashLen = 0, got = 0;
        if (!BCRYPT_SUCCESS(BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objLen,
                                              sizeof(objLen), &got, 0))) break;
        if (!BCRYPT_SUCCESS(BCryptGetProperty(alg, BCRYPT_HASH_LENGTH, (PUCHAR)&hashLen,
                                              sizeof(hashLen), &got, 0))) break;
        std::vector<BYTE> hashObj(objLen);
        if (!BCRYPT_SUCCESS(BCryptCreateHash(alg, &hash, hashObj.data(), objLen, nullptr, 0, 0))) break;
        if (!BCRYPT_SUCCESS(BCryptHashData(hash, (PUCHAR)baseKey, sizeof(baseKey), 0))) break;
        if (!BCRYPT_SUCCESS(BCryptHashData(hash, (PUCHAR)salt.data(), (ULONG)salt.size(), 0))) break;
        if (!BCRYPT_SUCCESS(BCryptHashData(hash, (PUCHAR)tag, (ULONG)(sizeof(tag) - 1), 0))) break;
        key.assign(hashLen, 0);
        if (!BCRYPT_SUCCESS(BCryptFinishHash(hash, key.data(), hashLen, 0))) break;
        done = true;
    } while (false);
    if (hash) BCryptDestroyHash(hash);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    if (ok) *ok = done;
    return key;
}

bool saltedHmac(const std::string& salt, const std::string& data, std::string& mac,
                std::wstring* error) {
    bool ok = false;
    std::vector<BYTE> key = deriveMacKey(salt, &ok);
    if (!ok) {
        if (error) *error = L"密钥派生失败。";
        return false;
    }
    return hmacSha256(key, data, mac, error);
}

bool verifySaltedHmac(const std::string& salt, const std::string& data, const std::string& mac) {
    std::string expected;
    if (!saltedHmac(salt, data, expected, nullptr)) return false;
    if (expected.size() != mac.size()) return false;
    unsigned diff = 0;
    for (size_t i = 0; i < expected.size(); ++i)
        diff |= (unsigned)((unsigned char)expected[i] ^ (unsigned char)mac[i]);
    return diff == 0;
}

} // namespace dm
