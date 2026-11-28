#pragma once

#include <string>

namespace dm {

enum class UiLang { ZhHans, ZhHant, En };

UiLang uiLang();
void setUiLang(UiLang lang);
// Loads the persisted language from %LOCALAPPDATA%\DataModelManagementTool.
void loadUiLang();
// Persists the current language selection.
void saveUiLang();

// Translates a UI string from the Simplified-Chinese source into the current
// language. Simplified returns the input; Traditional applies phrase + char
// mapping; English uses a curated phrase table and falls back to the source.
// Results are cached per language, so calling this every paint is cheap.
std::wstring tr(const std::wstring& text);

// Model data (entity/field/relation names, canvas content) must never be
// machine-converted. Wrap such drawing in a RawTextScope to bypass tr().
bool translationActive();
class RawTextScope {
public:
    RawTextScope();
    ~RawTextScope();
    RawTextScope(const RawTextScope&) = delete;
    RawTextScope& operator=(const RawTextScope&) = delete;
private:
    bool prev_;
};

} // namespace dm
