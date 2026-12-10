#pragma once
// Periodic one-dimensional transport solvers used by both the independent
// raceway calibration (three breakage classes with screen penetration) and
// the attachment reference pair (coarse/fines with a static captured hold).
#include <vector>

namespace audit {

struct RacewayModel {
    double length = 0.0;
    double velocity = 0.0;
    double removal[3] = {0.0, 0.0, 0.0};   // screen penetration, per second
    double breakup[3] = {0.0, 0.0, 0.0};   // transfer to the next smaller class
};

// One semi-Lagrangian + Heun step for the three-class periodic raceway.
// c[class][node] are line densities (kg/m) on an equidistant periodic grid.
// cellCentred selects the coordinate convention: node i sits at i dx when
// false, at (i + 0.5) dx when true.
void stepRaceway(const RacewayModel& model, double dt,
                 std::vector<std::vector<double>>& c, bool cellCentred = false);

struct AttachmentModel {
    double length = 0.0;
    double velocity = 0.0;
    double breakupRate = 0.0;   // coarse -> flowing fines, per second
    double captureRate = 0.0;   // flowing fines -> static hold, per second
};

// One step. coarse/fines are transported; hold stays fixed to the screen.
// The attachment reference uses a cell-centred periodic grid.
void stepAttachment(const AttachmentModel& model, double dt,
                    std::vector<double>& coarse,
                    std::vector<double>& fines,
                    std::vector<double>& hold,
                    bool cellCentred = true);

}  // namespace audit
