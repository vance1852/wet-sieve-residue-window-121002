#pragma once
#include <string>
namespace audit {
// Runs every frozen calibration family and returns process exit code (0 ok).
// Prints the convergence and closure report to stdout.
int runVerification(const std::string& repoRoot);
}  // namespace audit
