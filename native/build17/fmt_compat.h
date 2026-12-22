#pragma once
// 1.7 beta build only: alandtse's CommonLibSSE-NG ships spdlog on std::format, without fmt.
// Legende's few fmt::format calls use std::format there (same format strings).
#include <format>
namespace fmt { using std::format; }
