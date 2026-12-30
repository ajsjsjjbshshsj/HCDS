#pragma once

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <optional>
#include <string>

namespace records {

// 固定为本仓库的数值和无逗号标签。可选项缺失时留空。
struct Csv {
    std::ofstream file;
    Csv(const std::filesystem::path& path, const char* header) {
        file.exceptions(std::ios::failbit | std::ios::badbit);
        file.open(path, std::ios::binary);
        file << std::setprecision(std::numeric_limits<double>::max_digits10) << header << '\n';
    }

    template<class T> void field(const T& v) { file << ',' << v; }
    template<class T> void field(const std::optional<T>& v) {
        file << ',';
        if (v) file << *v;
    }
    template<class... Values> void row(const std::string& id, const Values&... fields) {
        file << id;
        (field(fields), ...);
        file << '\n';
    }
};

}  // namespace records
