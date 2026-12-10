#pragma once
// Two-dimensional periodic advection-diffusion solver for the lateral screen
// calibration. Three fields are carried on the same cell-centred grid:
//   granules (mobile coarse), fines (mobile), deposit (captured, immobile).
#include <vector>

namespace audit {

struct LateralModel {
    double lengthX = 2.4;
    double lengthY = 0.6;
    int nx = 0;
    int ny = 0;
    double diffusion = 0.0011;          // m^2/s for both mobile classes
    double granuleToFines = 0.26;       // per second
    double captureBase = 0.31;          // fines -> deposit, per second
    // Spatially varying velocity and external sources, node-major ny rows of nx.
    std::vector<double> u, v;
    // Sources are recorded at the reference output times; the engine
    // interpolates them linearly in time between records.
    std::vector<double> sourceTimes;
    std::vector<std::vector<double>> sourceGranules;
    std::vector<std::vector<double>> sourceFines;
    std::vector<std::vector<double>> sourceDeposit;
};

struct LateralState {
    std::vector<double> granules, fines, deposit;
};

// Source field set interpolated to the current time (same layout as state).
struct LateralSources {
    std::vector<double> granules, fines, deposit;
};

// One Strang-split step: half diffusion, advection, reactions+sources,
// half diffusion. All diffusion updates are implicit (periodic tridiagonal).
void stepLateral(const LateralModel& m, double dt, LateralState& s,
                 const LateralSources& src);

}  // namespace audit
