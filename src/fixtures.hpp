#pragma once
// Loaders that turn the frozen reference CSVs into solver inputs.
#include <array>
#include <map>
#include <string>
#include <vector>

#include "solver1d.hpp"
#include "solver2d.hpp"

namespace audit {

// ---- 1D three-class raceway references (screen/entry_tail.csv, rear_tail) --
struct RacewaySnapshot1D {
    int n = 0;
    std::vector<double> x;
    std::vector<std::vector<double>> c;  // c[class][node], class 0=small
};

struct RacewayReference {
    std::map<int, std::vector<double>> xByMesh;          // mesh node count -> x
    std::map<double, std::map<int, RacewaySnapshot1D>> at;  // time -> n -> data
};

RacewayReference loadRacewayReference(const std::string& path);

// ---- 1D attachment reference pair -------------------------------------------
struct AttachmentReference {
    std::map<int, std::vector<double>> xByMesh;
    // time -> mesh n -> (coarse, fines, hold), each length n
    std::map<double, std::map<int, std::array<std::vector<double>, 3>>> at;
};

AttachmentReference loadAttachmentReference(const std::string& path);

// ---- 2D lateral reference ----------------------------------------------------
struct LateralReference {
    // mesh level keyed by nx (ny = nx/3)
    struct Level {
        int nx = 0, ny = 0;
        std::vector<double> u, v;
        // time -> per-cell source field
        std::map<double, std::vector<double>> srcGranules;
        std::map<double, std::vector<double>> srcFines;
        std::map<double, std::vector<double>> srcDeposit;
        // time -> state
        std::map<double, LateralState> states;
    };
    std::map<int, Level> levels;
};

LateralReference loadLateralReference(const std::string& path);

}  // namespace audit
