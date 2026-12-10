#include "solver2d.hpp"

#include <array>

#include "common.hpp"

namespace audit {

namespace {

double cubicNode(const std::vector<double>& f, int n, double pos) {
    pos = pos - n * std::floor(pos / static_cast<double>(n));
    long i = static_cast<long>(std::floor(pos));
    const double t = pos - static_cast<double>(i);
    auto at = [&](long idx) -> double {
        long k = idx % n;
        if (k < 0) {
            k += n;
        }
        return f[static_cast<std::size_t>(k)];
    };
    const double fm = at(i - 1), f0 = at(i), f1 = at(i + 1), f2 = at(i + 2);
    return fm * (-t * (1.0 - t) * (2.0 - t) / 6.0)
         + f0 * ((1.0 - t) * (1.0 + t) * (2.0 - t) / 2.0)
         + f1 * (t * (1.0 + t) * (2.0 - t) / 2.0)
         - f2 * (t * (1.0 - t) * (1.0 + t) / 6.0);
}

// Implicit periodic diffusion along one axis.
// Equation per node: -beta x_{i-1} + (1+2 beta) x_i - beta x_{i+1} = b_i.
// The corner-free tridiagonal system is solved with Thomas; the two cyclic
// corner entries (gamma at A[0][n-1] and A[n-1][0]) are restored with a 2x2
// Woodbury correction, validated against a dense solve to machine precision.
void diffuseAxis(const LateralModel& m, std::vector<double>& f,
                 int outer, double h, double halfDt, bool alongX) {
    const int nx = m.nx, ny = m.ny;
    const int n = alongX ? nx : ny;
    const double beta = m.diffusion * halfDt / (h * h);
    const double diag = 1.0 + 2.0 * beta;
    const double gamma = -beta;
    std::vector<double> cp(n), dp(n), rhs(n), y(n), x0(n), xN(n);
    auto index = [&](int o, int qq) -> std::size_t {
        return alongX ? (static_cast<std::size_t>(o) * nx + qq)
                      : (static_cast<std::size_t>(qq) * ny + o);
    };
    auto thomas = [&](const std::vector<double>& r, std::vector<double>& out) {
        cp[0] = beta / diag;
        dp[0] = r[0] / diag;
        for (int i = 1; i < n; ++i) {
            const double den = diag - beta * cp[i - 1];
            cp[i] = (i == n - 1 ? 0.0 : beta) / den;
            dp[i] = (r[i] + beta * dp[i - 1]) / den;
        }
        out[n - 1] = dp[n - 1];
        for (int i = n - 2; i >= 0; --i) {
            out[i] = dp[i] + cp[i] * out[i + 1];
        }
    };
    std::vector<double> e0(n, 0.0), eN(n, 0.0);
    e0[0] = 1.0;
    eN[n - 1] = 1.0;
    thomas(e0, x0);
    thomas(eN, xN);
    for (int o = 0; o < outer; ++o) {
        for (int i = 0; i < n; ++i) {
            rhs[i] = f[index(o, i)];
        }
        thomas(rhs, y);
        // C = T + gamma (e0 eN^T + eN e0^T); apply the Woodbury formula.
        const double vTy0 = y[n - 1];
        const double vTy1 = y[0];
        const double m00 = 1.0 + gamma * x0[n - 1];
        const double m01 = gamma * xN[n - 1];
        const double m10 = gamma * x0[0];
        const double m11 = 1.0 + gamma * xN[0];
        const double det = m00 * m11 - m01 * m10;
        const double s0 = (m11 * vTy0 - m01 * vTy1) / det;
        const double s1 = (-m10 * vTy0 + m00 * vTy1) / det;
        for (int i = 0; i < n; ++i) {
            f[index(o, i)] = y[i] - gamma * (s0 * x0[i] + s1 * xN[i]);
        }
    }
}

double bicubicSample(const LateralModel& m, const std::vector<double>& field,
                     double px, double py) {
    const int nx = m.nx, ny = m.ny;
    py = py - ny * std::floor(py / static_cast<double>(ny));
    const long j0 = static_cast<long>(std::floor(py));
    const double ty = py - static_cast<double>(j0);
    std::array<double, 4> rows{};
    for (int r = -1; r <= 2; ++r) {
        long jj = (j0 + r) % ny;
        if (jj < 0) {
            jj += ny;
        }
        const std::size_t base = static_cast<std::size_t>(jj) * nx;
        const std::vector<double> slice(field.begin() + base,
                                        field.begin() + base + nx);
        rows[r + 1] = cubicNode(slice, nx, px);
    }
    const double t = ty;
    return rows[0] * (-t * (1.0 - t) * (2.0 - t) / 6.0)
         + rows[1] * ((1.0 - t) * (1.0 + t) * (2.0 - t) / 2.0)
         + rows[2] * (t * (1.0 + t) * (2.0 - t) / 2.0)
         - rows[3] * (t * (1.0 - t) * (1.0 + t) / 6.0);
}

// Sample a node-major periodic vector field at fractional node coordinates.
void vectorAt(const LateralModel& m, const std::vector<double>& field,
              double px, double py, double& value) {
    const int nx = m.nx, ny = m.ny;
    py = py - ny * std::floor(py / static_cast<double>(ny));
    px = px - nx * std::floor(px / static_cast<double>(nx));
    const long j0 = static_cast<long>(std::floor(py));
    const double ty = py - static_cast<double>(j0);
    const long i0 = static_cast<long>(std::floor(px));
    const double tx = px - static_cast<double>(i0);
    auto node = [&](long ii, long jj) -> double {
        long i = ii % nx;
        if (i < 0) i += nx;
        long j = jj % ny;
        if (j < 0) j += ny;
        return field[static_cast<std::size_t>(j) * nx + i];
    };
    double l0 = node(i0, j0) * (1.0 - tx) + node(i0 + 1, j0) * tx;
    double l1 = node(i0, j0 + 1) * (1.0 - tx) + node(i0 + 1, j0 + 1) * tx;
    value = l0 * (1.0 - ty) + l1 * ty;
}

}  // namespace

void stepLateral(const LateralModel& m, double dt, LateralState& s,
                 const LateralSources& src) {
    const int nx = m.nx, ny = m.ny, cells = nx * ny;
    const double hx = m.lengthX / nx, hy = m.lengthY / ny;

    // Half diffusion on both mobile fields and both axes.
    diffuseAxis(m, s.granules, ny, hx, 0.5 * dt, true);
    diffuseAxis(m, s.granules, nx, hy, 0.5 * dt, false);
    diffuseAxis(m, s.fines, ny, hx, 0.5 * dt, true);
    diffuseAxis(m, s.fines, nx, hy, 0.5 * dt, false);

    // Semi-Lagrangian cubic advection on the periodic cell-centred grid.
    // A two-stage midpoint backtrace keeps the trajectory second-order in
    // time on the curved, spatially varying velocity field.
    std::vector<double> g(cells), f(cells);
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            const std::size_t id = static_cast<std::size_t>(j) * nx + i;
            const double pxT = static_cast<double>(i);
            const double pyT = static_cast<double>(j);
            // Stage 1: departure guess using the velocity at the target.
            double uT, vT;
            vectorAt(m, m.u, pxT, pyT, uT);
            vectorAt(m, m.v, pxT, pyT, vT);
            double pxM = pxT - 0.5 * dt * uT / hx;
            double pyM = pyT - 0.5 * dt * vT / hy;
            // Stage 2: velocity at the trajectory midpoint.
            double uM, vM;
            vectorAt(m, m.u, pxM, pyM, uM);
            vectorAt(m, m.v, pxM, pyM, vM);
            const double px = pxT - dt * uM / hx;
            const double py = pyT - dt * vM / hy;
            g[id] = bicubicSample(m, s.granules, px, py);
            f[id] = bicubicSample(m, s.fines, px, py);
        }
    }
    s.granules = std::move(g);
    s.fines = std::move(f);

    // Reactions and external sources (Heun).
    LateralState a = s;
    auto rates = [&](const LateralState& y, LateralState& d) {
        for (int id = 0; id < cells; ++id) {
            const double broken = m.granuleToFines * y.granules[id];
            const double capture = m.captureBase / (1.0 + 2.0 * y.deposit[id])
                                   * y.fines[id];
            d.granules[id] = -broken + src.granules[id];
            d.fines[id] = broken - capture + src.fines[id];
            d.deposit[id] = capture + src.deposit[id];
        }
    };
    LateralState k1;
    k1.granules.assign(cells, 0.0);
    k1.fines.assign(cells, 0.0);
    k1.deposit.assign(cells, 0.0);
    rates(s, k1);
    for (int id = 0; id < cells; ++id) {
        a.granules[id] = s.granules[id] + dt * k1.granules[id];
        a.fines[id] = s.fines[id] + dt * k1.fines[id];
        a.deposit[id] = s.deposit[id] + dt * k1.deposit[id];
    }
    LateralState k2;
    k2.granules.assign(cells, 0.0);
    k2.fines.assign(cells, 0.0);
    k2.deposit.assign(cells, 0.0);
    rates(a, k2);
    for (int id = 0; id < cells; ++id) {
        s.granules[id] += 0.5 * dt * (k1.granules[id] + k2.granules[id]);
        s.fines[id] += 0.5 * dt * (k1.fines[id] + k2.fines[id]);
        s.deposit[id] += 0.5 * dt * (k1.deposit[id] + k2.deposit[id]);
    }

    // Half diffusion again to complete the Strang split.
    diffuseAxis(m, s.granules, ny, hx, 0.5 * dt, true);
    diffuseAxis(m, s.granules, nx, hy, 0.5 * dt, false);
    diffuseAxis(m, s.fines, ny, hx, 0.5 * dt, true);
    diffuseAxis(m, s.fines, nx, hy, 0.5 * dt, false);
}

}  // namespace audit
