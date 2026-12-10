#pragma once

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>

namespace ui::utils {

inline std::string trim(const std::string& s) {
    const auto a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) {
        return "";
    }
    const auto b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

inline std::string toLowerAscii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

inline std::string formatDoubleClean(double v) {
    std::ostringstream oss;
    oss << v;
    return oss.str();
}

inline std::string formatDoubleRounded(double v, int precision = 2) {
    if (std::fabs(v - std::round(v)) < 1e-9) {
        return std::to_string(static_cast<long long>(std::round(v)));
    }
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(precision) << v;
    return oss.str();
}

inline bool parseStrictInt(const std::string& s, int& out) {
    const std::string t = trim(s);
    if (t.empty()) {
        return false;
    }
    try {
        size_t pos = 0;
        const int val = std::stoi(t, &pos);
        if (pos != t.size()) {
            return false;
        }
        out = val;
        return true;
    } catch (...) {
        return false;
    }
}

inline bool parseStrictDouble(const std::string& s, double& out) {
    std::string t = trim(s);
    if (t.empty()) {
        return false;
    }
    std::replace(t.begin(), t.end(), ',', '.');
    try {
        size_t pos = 0;
        const double val = std::stod(t, &pos);
        if (pos != t.size()) {
            return false;
        }
        out = val;
        return true;
    } catch (...) {
        return false;
    }
}

}
