#include "common.hpp"

#include <sstream>

namespace audit {

CsvTable readCsv(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        throw std::runtime_error("待核: 无法打开输入记录 " + path);
    }
    CsvTable table;
    std::string line;
    if (!std::getline(in, line)) {
        throw std::runtime_error("待核: 输入记录缺少表头 " + path);
    }
    auto split = [](const std::string& text) {
        std::vector<std::string> out;
        std::string cell;
        bool quoted = false;
        for (std::size_t i = 0; i < text.size(); ++i) {
            char c = text[i];
            if (c == '"') {
                if (quoted && i + 1 < text.size() && text[i + 1] == '"') {
                    cell.push_back(c);
                    ++i;
                } else {
                    quoted = !quoted;
                }
            } else if (c == ',' && !quoted) {
                out.push_back(cell);
                cell.clear();
            } else if (c != '\r') {
                cell.push_back(c);
            }
        }
        if (quoted) {
            throw std::runtime_error("待核: CSV 字段引号未闭合");
        }
        out.push_back(cell);
        return out;
    };
    table.header = split(line);
    while (std::getline(in, line)) {
        if (line.empty() || line == "\r") {
            continue;
        }
        auto row = split(line);
        if (row.size() != table.header.size()) {
            std::ostringstream msg;
            msg << "待核: " << path << " 第 " << table.rows.size() + 2
                << " 行列宽 " << row.size() << " 与表头 " << table.header.size() << " 不一致";
            throw std::runtime_error(msg.str());
        }
        table.rows.push_back(std::move(row));
    }
    if (table.rows.empty()) {
        throw std::runtime_error("待核: 输入记录没有任何测量行 " + path);
    }
    return table;
}

double mustFinite(double value, const char* what) {
    if (!std::isfinite(value)) {
        throw std::runtime_error(std::string("待核: 出现非有限数值 (") + what + ")");
    }
    return value;
}

double parseDouble(const std::string& token, const char* what) {
    if (token.empty()) {
        throw std::runtime_error(std::string("待核: 缺失入口记录 (") + what + ")");
    }
    std::size_t used = 0;
    double value;
    try {
        value = std::stod(token, &used);
    } catch (const std::exception&) {
        throw std::runtime_error(std::string("待核: 非法数值 '") + token + "' (" + what + ")");
    }
    if (used != token.size()) {
        throw std::runtime_error(std::string("待核: 非法数值 '") + token + "' (" + what + ")");
    }
    return mustFinite(value, what);
}

int parseInt(const std::string& token, const char* what) {
    double value = parseDouble(token, what);
    if (std::fabs(value - std::round(value)) > 1e-9) {
        throw std::runtime_error(std::string("待核: 期望整数但得到 '") + token + "' (" + what + ")");
    }
    return static_cast<int>(std::round(value));
}

double interpPeriodicCubic(const std::vector<double>& f, double length, double x) {
    const std::size_t n = f.size();
    const double dx = length / static_cast<double>(n);
    double pos = x / dx;
    // Shift to a representative coordinate inside [0, n).
    pos = pos - n * std::floor(pos / static_cast<double>(n));
    long i = static_cast<long>(std::floor(pos));
    double theta = pos - static_cast<double>(i);
    auto at = [&](long idx) -> double {
        long k = idx % static_cast<long>(n);
        if (k < 0) {
            k += static_cast<long>(n);
        }
        return f[static_cast<std::size_t>(k)];
    };
    const double fm = at(i - 1), f0 = at(i), f1 = at(i + 1), f2 = at(i + 2);
    // Centered cubic Lagrange on nodes -1, 0, 1, 2.
    const double t = theta;
    return fm * (-t * (1.0 - t) * (2.0 - t) / 6.0)
         + f0 * ((1.0 - t) * (1.0 + t) * (2.0 - t) / 2.0)
         + f1 * (t * (1.0 + t) * (2.0 - t) / 2.0)
         - f2 * (t * (1.0 - t) * (1.0 + t) / 6.0);
}

double interpPeriodicLinear(const std::vector<double>& f, double length, double x) {
    const std::size_t n = f.size();
    const double dx = length / static_cast<double>(n);
    double pos = x / dx;
    pos = pos - n * std::floor(pos / static_cast<double>(n));
    long i = static_cast<long>(std::floor(pos));
    double theta = pos - static_cast<double>(i);
    auto at = [&](long idx) -> double {
        long k = idx % static_cast<long>(n);
        if (k < 0) {
            k += static_cast<long>(n);
        }
        return f[static_cast<std::size_t>(k)];
    };
    return at(i) * (1.0 - theta) + at(i + 1) * theta;
}

}  // namespace audit
