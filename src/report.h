#pragma once

#include "model.h"
#include <string>

namespace dm {

bool exportModelReportPdf(const std::wstring& path, const Project& project, std::wstring* error = nullptr);

} // namespace dm
