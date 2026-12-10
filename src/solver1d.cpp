#include "solver1d.hpp"

#include "common.hpp"

namespace audit {

namespace {

std::vector<double> advect(const std::vector<double>& f, double length,
                           double velocity, double dt, bool cellCentred) {
    std::vector<double> out(f.size());
    const double shift = velocity * dt;
    // On both point-node and cell-centred equidistant grids, expressing the
    // backtrace in node-index space (node j at integer j) gives identical
    // interpolation weights; the half-cell offset cancels target and source.
    (void)cellCentred;
    for (std::size_t i = 0; i < f.size(); ++i) {
        const double dx = length / static_cast<double>(f.size());
        const double xBack = static_cast<double>(i) * dx - shift;
        out[i] = interpPeriodicCubic(f, length, xBack);
    }
    return out;
}

}  // namespace

void stepRaceway(const RacewayModel& m, double dt,
                 std::vector<std::vector<double>>& c, bool cellCentred) {
    // Advection half: all three classes move with the water phase.
    for (int k = 0; k < 3; ++k) {
        c[k] = advect(c[k], m.length, m.velocity, dt, cellCentred);
    }
    // Reaction half (Heun): penetration removes mass, breakage moves it to
    // the adjacent smaller class so solid mass is conserved except for
    // penetration through the screen.
    auto rhs = [&](const std::vector<std::vector<double>>& y, int k, std::size_t i) {
        double r = -(m.removal[k] + m.breakup[k]) * y[k][i];
        if (k + 1 < 3) {
            r += m.breakup[k + 1] * y[k + 1][i];
        }
        return r;
    };
    auto y0 = c;
    for (int k = 0; k < 3; ++k) {
        for (std::size_t i = 0; i < c[k].size(); ++i) {
            c[k][i] = y0[k][i] + dt * rhs(y0, k, i);
        }
    }
    for (int k = 0; k < 3; ++k) {
        for (std::size_t i = 0; i < c[k].size(); ++i) {
            c[k][i] = y0[k][i] + 0.5 * dt * (rhs(y0, k, i) + rhs(c, k, i));
        }
    }
}

void stepAttachment(const AttachmentModel& m, double dt,
                    std::vector<double>& coarse,
                    std::vector<double>& fines,
                    std::vector<double>& hold,
                    bool cellCentred) {
    coarse = advect(coarse, m.length, m.velocity, dt, cellCentred);
    fines = advect(fines, m.length, m.velocity, dt, cellCentred);
    // Reactions. Coarse -> fines (breakup); fines -> hold (screen capture).
    // Net loss is zero: every captured kilogram stays on the screen.
    std::vector<double> c0 = coarse, f0 = fines, h0 = hold;
    auto stepEuler = [&](double s) {
        for (std::size_t i = 0; i < coarse.size(); ++i) {
            const double broken = m.breakupRate * c0[i];
            const double caught = m.captureRate * f0[i];
            coarse[i] = c0[i] - s * broken;
            fines[i] = f0[i] + s * broken - s * caught;
            hold[i] = h0[i] + s * caught;
        }
    };
    stepEuler(dt);
    // Heun correction using the Euler-predicted state.
    std::vector<double> c1 = coarse, f1 = fines, h1 = hold;
    for (std::size_t i = 0; i < coarse.size(); ++i) {
        const double b0 = m.breakupRate * c0[i];
        const double g0 = m.captureRate * f0[i];
        const double b1 = m.breakupRate * c1[i];
        const double g1 = m.captureRate * f1[i];
        coarse[i] = c0[i] - 0.5 * dt * (b0 + b1);
        fines[i] = f0[i] + 0.5 * dt * (b0 + b1 - g0 - g1);
        hold[i] = h0[i] + 0.5 * dt * (g0 + g1);
    }
}

}  // namespace audit
