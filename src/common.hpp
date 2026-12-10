#pragma once
// Shared small utilities: CSV parsing, finite values, cubic periodic interpolation.
#include <cmath>
#include <cstddef>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace audit {

struct CsvTable {
    std::vector<std::string> header;
    std::vector<std::vector<std::string>> rows;
};

CsvTable readCsv(const std::string& path);
double mustFinite(double value, const char* what);
double parseDouble(const std::string& token, const char* what);
int parseInt(const std::string& token, const char* what);

// Periodic cubic Lagrange interpolation on an equidistant grid of length n
// covering the periodic domain [0, length). x may be outside [0, length).
double interpPeriodicCubic(const std::vector<double>& f, double length, double x);

// Linear periodic interpolation (used for the blockage multiplier field).
double interpPeriodicLinear(const std::vector<double>& f, double length, double x);

}  // namespace audit
