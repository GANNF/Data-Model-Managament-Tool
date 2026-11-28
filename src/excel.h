#pragma once

#include "model.h"
#include <functional>
#include <string>

namespace dm {

using ImportProgress = std::function<void(int percent, const std::wstring& stage)>;

bool exportModelXlsx(const std::wstring& path, const Project& project, std::wstring* error = nullptr);
bool importModelXlsx(const std::wstring& path, Project& project, std::wstring* error = nullptr,
                     ImportProgress progress = nullptr);

} // namespace dm
