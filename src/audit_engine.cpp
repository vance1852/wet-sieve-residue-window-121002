#include "audit_engine.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <sstream>

#include "common.hpp"

namespace audit {

namespace {

std::map<std::string, int> headerMap(const std::vector<std::string>& h) {
    std::map<std::string, int> m;
    for (std::size_t i = 0; i < h.size(); ++i) m[h[i]] = static_cast<int>(i);
    return m;
}

int col(const std::map<std::string, int>& m, const std::string& name) {
    auto it = m.find(name);
    if (it == m.end()) {
        throw std::runtime_error("待核: 工单记录缺少列 " + name);
    }
    return it->second;
}

double sumArray(const std::array<double, kClasses>& a) {
    return std::accumulate(a.begin(), a.end(), 0.0);
}

}  // namespace

std::vector<Lane> loadLanes(const std::string& path) {
    CsvTable t = readCsv(path);
    auto h = headerMap(t.header);
    std::vector<Lane> out;
    for (const auto& r : t.rows) {
        Lane l;
        l.name = r[col(h, "lane")];
        l.xBegin = parseDouble(r[col(h, "x_begin_m")], "x_begin_m");
        l.xEnd = parseDouble(r[col(h, "x_end_m")], "x_end_m");
        l.maxRetainedFines = parseDouble(
            r[col(h, "max_local_retained_fines_kg_per_m")], "retained threshold");
        l.nominalFlow = parseDouble(r[col(h, "medium_nominal_flow_m_per_s")], "flow");
        l.permeabilityMin = parseDouble(r[col(h, "permeability_min")], "perm min");
        l.permeabilityMax = parseDouble(r[col(h, "permeability_max")], "perm max");
        if (!(l.xEnd > l.xBegin) || l.permeabilityMin < 0.0 ||
            l.permeabilityMax < l.permeabilityMin || l.nominalFlow <= 0.0) {
            throw std::runtime_error("待核: 非法筛段参数 (lanes.csv)");
        }
        out.push_back(l);
    }
    return out;
}

std::vector<FreshStock> loadFreshStock(const std::string& path) {
    CsvTable t = readCsv(path);
    auto h = headerMap(t.header);
    std::vector<FreshStock> out;
    for (const auto& r : t.rows) {
        FreshStock f;
        f.order = r[col(h, "order")];
        f.fraction[0] = parseDouble(r[col(h, "small_mass_fraction")], "small");
        f.fraction[1] = parseDouble(r[col(h, "middle_mass_fraction")], "middle");
        f.fraction[2] = parseDouble(r[col(h, "large_mass_fraction")], "large");
        const double s = sumArray(f.fraction);
        if (std::fabs(s - 1.0) > 1e-9) {
            throw std::runtime_error("待核: 新料粒级质量分数之和必须为 1 (fresh_stock.csv)");
        }
        if (std::any_of(f.fraction.begin(), f.fraction.end(),
                        [](double x) { return x < 0.0; })) {
            throw std::runtime_error("待核: 新料粒级分数不能为负 (fresh_stock.csv)");
        }
        out.push_back(f);
    }
    return out;
}

std::vector<WorkOrder> loadWorkOrders(const std::string& path) {
    CsvTable t = readCsv(path);
    auto h = headerMap(t.header);
    std::vector<WorkOrder> out;
    for (const auto& r : t.rows) {
        WorkOrder w;
        w.name = r[col(h, "order")];
        w.currentWindow = parseDouble(r[col(h, "current_window_s")], "window");
        w.latestEnd = parseDouble(r[col(h, "latest_end_s")], "latest end");
        w.minimumMiddle = parseDouble(r[col(h, "minimum_middle_kg")], "min middle");
        w.maxFinesFraction = parseDouble(r[col(h, "max_fines_fraction")], "max fines");
        w.availableRinse = parseDouble(r[col(h, "available_rinse_l")], "rinse");
        w.feedRate = parseDouble(r[col(h, "run_feeds_kg_s")], "feed");
        if (!(w.latestEnd > w.currentWindow) || w.feedRate <= 0.0 ||
            w.maxFinesFraction < 0.0 || w.maxFinesFraction > 1.0) {
            throw std::runtime_error("待核: 非法工单时间或分配率 (work_orders.csv)");
        }
        out.push_back(w);
    }
    return out;
}

std::vector<RouteWindow> loadRouteWindows(const std::string& path) {
    CsvTable t = readCsv(path);
    auto h = headerMap(t.header);
    std::vector<RouteWindow> out;
    for (const auto& r : t.rows) {
        RouteWindow w;
        w.name = r[col(h, "route")];
        w.freshStockKg = parseDouble(r[col(h, "fresh_stock_kg")], "fresh");
        w.rinseLitres = parseDouble(r[col(h, "rinse_l")], "rinse");
        w.setupSeconds = parseDouble(r[col(h, "setup_seconds")], "setup");
        w.maxFractionReclaimed =
            parseDouble(r[col(h, "max_fraction_reclaimed")], "reclaim fraction");
        w.isolatedLane = r[col(h, "isolated_lane")];
        if (w.maxFractionReclaimed < 0.0 || w.maxFractionReclaimed > 1.0 ||
            w.rinseLitres < 0.0 || w.setupSeconds < 0.0) {
            throw std::runtime_error("待核: 非法处置窗口分配率 (route_windows.csv)");
        }
        out.push_back(w);
    }
    return out;
}

std::vector<PortCase> loadPortCases(const std::string& path) {
    CsvTable t = readCsv(path);
    auto h = headerMap(t.header);
    std::vector<PortCase> out;
    for (const auto& r : t.rows) {
        PortCase p;
        p.name = r[col(h, "operating_case")];
        p.portFrom = parseDouble(r[col(h, "port_from_m")], "port from");
        p.portTo = parseDouble(r[col(h, "port_to_m")], "port to");
        p.staleUntil = parseDouble(r[col(h, "stale_until_s")], "stale until");
        p.gradeWindowClose =
            parseDouble(r[col(h, "grade_window_close_s")], "grade close");
        p.maximumResidue =
            parseDouble(r[col(h, "maximum_residue_kg_m")], "max residue");
        if (!(p.portTo > p.portFrom)) {
            throw std::runtime_error("待核: 非法取料口区间 (shifted_intake.csv)");
        }
        out.push_back(p);
    }
    return out;
}

std::vector<JointPort> loadJointPorts(const std::string& path) {
    CsvTable t = readCsv(path);
    auto h = headerMap(t.header);
    std::vector<JointPort> out;
    for (const auto& r : t.rows) {
        JointPort p;
        p.name = r[col(h, "route")];
        p.apertureFrom = parseDouble(r[col(h, "aperture_from")], "ap from");
        p.apertureUntil = parseDouble(r[col(h, "aperture_until")], "ap until");
        p.yFrom = parseDouble(r[col(h, "y_from_m")], "y from");
        p.yUntil = parseDouble(r[col(h, "y_until_m")], "y until");
        p.minFreshGrade = parseDouble(r[col(h, "min_fresh_grade")], "min grade");
        p.maxMix = parseDouble(r[col(h, "max_mix")], "max mix");
        p.hardwareOpen = parseDouble(r[col(h, "hardware_open_s")], "open");
        if (!(p.apertureUntil > p.apertureFrom) ||
            !(p.yUntil > p.yFrom) || p.maxMix < 0.0 || p.maxMix > 1.0) {
            throw std::runtime_error("待核: 非法分口参数 (joint_screen.csv)");
        }
        out.push_back(p);
    }
    return out;
}

std::vector<TailPath> loadTailPaths(const std::string& path) {
    CsvTable t = readCsv(path);
    auto h = headerMap(t.header);
    std::vector<TailPath> out;
    for (const auto& r : t.rows) {
        TailPath p;
        p.intake = r[col(h, "intake")];
        p.store = r[col(h, "residue_store")];
        p.readySeconds = parseDouble(r[col(h, "ready_s")], "ready");
        p.switchSeconds = parseDouble(r[col(h, "switch_s")], "switch");
        p.areaLossFraction = parseDouble(r[col(h, "area_loss_fraction")], "area loss");
        p.workOrder = r[col(h, "work_order")];
        if (p.areaLossFraction < 0.0 || p.areaLossFraction >= 1.0) {
            throw std::runtime_error("待核: 非法分口面积损失 (tail_paths.csv)");
        }
        out.push_back(p);
    }
    return out;
}

// ---------------------------------------------------------------------------
// Planning arithmetic
// ---------------------------------------------------------------------------

namespace {

// Fraction of a lane length whose local fines hold has reached the blockage
// threshold. Used to scale the effective open screening area.
double blockedFraction(const OnScreenMass& mass, const Lane& lane) {
    const double laneLen = lane.xEnd - lane.xBegin;
    // Attached small-class mass is reported as a total; distribute it over the
    // lane length to obtain the local line density the threshold is expressed
    // in (kg/m).
    const double localFines = mass.length > 0.0
        ? mass.attached[0] / mass.length : 0.0;
    if (localFines <= 0.0) return 0.0;
    const double cap = lane.maxRetainedFines * laneLen;
    if (cap <= 0.0) return 1.0;
    return std::clamp(mass.attached[0] / cap, 0.0, 1.0);
}

// Effective permeability multiplier once blocked segments are counted.
double effectivePermeability(const OnScreenMass& mass, const Lane& lane) {
    const double b = blockedFraction(mass, lane);
    return lane.permeabilityMax * (1.0 - b) + lane.permeabilityMin * b;
}

// Build the solid-mass closure ledger. Every kilogram of the opening stock is
// assigned to exactly one of: still on the screen (mobile residue or fixed
// attached fines), returned for reuse, or transferred to an offline pool.
// Material already in a pool never re-enters this account, so the relative
// non-closure must be zero up to rounding and is checked against the 0.5%
// gate by the caller.
void closeLedger(BatchReport& r, const OnScreenMass& mass,
                 double transferredToPool) {
    const double mobile = sumArray(mass.mobile);
    const double attached = sumArray(mass.attached);
    const double opening = mobile + attached;
    // Mobile residue: opening mobile minus what was reclaimed or sent to pool.
    const double mobileResidue =
        std::max(0.0, mobile - r.mobileReclaimHigh - transferredToPool);
    // Attached residue: opening attached minus the released-and-reclaimed part.
    const double attachedResidue =
        std::max(0.0, attached - r.attachedReclaimHigh);
    r.ledger["opening_solids_kg"] = opening;
    r.ledger["screen_mobile_residue_kg"] = mobileResidue;
    r.ledger["screen_attached_residue_kg"] = attachedResidue;
    r.ledger["reclaimable_high_kg"] = r.reclaimableKg.high;
    r.ledger["reclaimable_low_kg"] = r.reclaimableKg.low;
    r.ledger["to_offline_pool_kg"] = transferredToPool;
    const double closed = mobileResidue + attachedResidue
                          + r.reclaimableKg.high + transferredToPool;
    r.closureGap = opening > 0.0 ? std::fabs(closed - opening) / opening : 0.0;
}

}  // namespace

BatchReport auditReclaim(const OnScreenMass& mass, const Lane& lane,
                         const RouteWindow& route, double rinseAvailable,
                         double secondsUntilNextStart) {
    BatchReport r;
    r.title = "回料复核 (" + route.name + ")";
    const double mobile = sumArray(mass.mobile);
    const double attached = sumArray(mass.attached);

    // Low/high bounds on what is directly reusable.
    //  * high: route reclaim cap applied to mobile material only;
    //  * low: the same cap after the permeability reduction from blocked
    //    segments, and excluding anything routed to the offline pool.
    const double perm = effectivePermeability(mass, lane);
    const bool isolates = route.isolatedLane != "none";
    const double cap = route.maxFractionReclaimed;
    double high = mobile * cap;
    double low = mobile * cap * perm;
    if (isolates) {
        // A drain/isolate route sends screen material to a pool: none of that
        // pool stock is directly reusable on the next batch.
        low = 0.0;
        high = 0.0;
    }
    low = std::clamp(low, 0.0, high);
    r.reclaimableKg = {low, high};
    r.mobileReclaimHigh = high;
    r.attachedReclaimHigh = 0.0;

    // Per-class ranges preserve the measured grade split.
    for (int k = 0; k < kClasses; ++k) {
        const double cHi = mass.mobile[k] * cap * (isolates ? 0.0 : 1.0);
        const double cLo = mass.mobile[k] * cap * perm * (isolates ? 0.0 : 1.0);
        r.byClass[k] = {std::min(cLo, cHi), cHi};
    }

    // Attached fines are reclaimable only if a rinse can release them before
    // the next start; otherwise they stay fixed to the old cloth.
    const double b = blockedFraction(mass, lane);
    r.blockedSeconds = b * lane.maxRetainedFines;  // proportional recovery time
    const double rinseNeeded = route.rinseLitres * b;
    r.rinseLitresNeeded = rinseNeeded;
    r.rinseRequired = b > 0.0 && rinseNeeded > rinseAvailable;
    if (!r.rinseRequired && secondsUntilNextStart >= r.blockedSeconds) {
        // Released attached fines join the reclaimable pool within bounds.
        const double released = mass.attached[0] * (1.0 - b) * cap;
        r.attachedReclaimHigh = released;
        r.reclaimableKg.low = std::min(high + released,
                                       r.reclaimableKg.low + released * perm);
        r.reclaimableKg.high = high + released;
    }

    r.retainedTotal = mobile + attached;
    closeLedger(r, mass, isolates ? mobile : 0.0);
    return r;
}

namespace {

PlanReport makePlan(const std::string& name, const PlanContext& cx,
                    const RouteWindow& route, bool drainMode) {
    PlanReport p;
    p.planName = name;
    const auto& w = cx.order;
    const double runSeconds = std::max(0.0, w.latestEnd - w.currentWindow
                                                - route.setupSeconds);
    p.timeAvailable = runSeconds;
    // Feed limited by both the order rate and the route's fresh-stock budget.
    const double rateLimited = w.feedRate * runSeconds;
    const double freshFed = std::min(rateLimited, route.freshStockKg);
    const double effectiveRun = w.feedRate > 0.0
        ? freshFed / w.feedRate : 0.0;
    p.timeNeeded = route.setupSeconds + effectiveRun;

    // Carry-in reclaim from the previous batch, bounded by the route cap.
    BatchReport reclaim = auditReclaim(
        cx.carried, cx.lane, route, w.availableRinse,
        w.currentWindow);
    const double carryLow = reclaim.reclaimableKg.low;
    const double carryHigh = reclaim.reclaimableKg.high;

    // Fresh material classified into grades; medium is the promised product.
    const double perm = effectivePermeability(cx.carried, cx.lane);
    std::array<Range, kClasses> fresh{};
    for (int k = 0; k < kClasses; ++k) {
        const double nominal = freshFed * cx.stock.fraction[k];
        fresh[k] = {nominal * perm, nominal};
    }

    for (int k = 0; k < kClasses; ++k) {
        p.deliverable[k] = {fresh[k].low + reclaim.byClass[k].low,
                            fresh[k].high + reclaim.byClass[k].high};
    }
    p.mediumDelivered = p.deliverable[1];
    double tl = 0.0, th = 0.0;
    for (int k = 0; k < kClasses; ++k) {
        tl += p.deliverable[k].low;
        th += p.deliverable[k].high;
    }
    p.totalDelivered = {tl, th};

    // Water and time budgets.
    p.waterAvailable = w.availableRinse;
    p.waterNeeded = route.rinseLitres;
    p.shortfallWater = std::max(0.0, p.waterNeeded - p.waterAvailable);
    p.shortfallTime = std::max(0.0, p.timeNeeded - w.latestEnd + w.currentWindow);

    // Fines-grade promise: small-class share must stay under the order limit.
    const double finesShareHigh = th > 0.0 ? p.deliverable[0].high / th : 1.0;
    const bool gradeOk = p.mediumDelivered.high >= w.minimumMiddle &&
                         finesShareHigh <= w.maxFinesFraction;
    const bool resourcesOk = p.shortfallWater <= 0.0 && p.shortfallTime <= 0.0;

    p.feasible = gradeOk && resourcesOk && !drainMode ? true
                 : (drainMode ? resourcesOk : false);
    if (!gradeOk) {
        p.waitsForNewEvidence = true;
        p.blocker = "中粒级承诺或细粉上限无法由现有质量与粒级同时支持";
    } else if (p.shortfallWater > 0.0) {
        p.waitsForNewEvidence = true;
        p.blocker = "清水不足";
    } else if (p.shortfallTime > 0.0) {
        p.waitsForNewEvidence = true;
        p.blocker = "交接时刻前准备/运行时间不足";
    }

    // Closure: carried stock is booked once; pool transfers are excluded from
    // the next-batch reclaim ledger.
    p.ledger = reclaim.ledger;
    p.ledger["fresh_fed_kg"] = freshFed;
    p.ledger["carry_reclaim_low_kg"] = carryLow;
    p.ledger["carry_reclaim_high_kg"] = carryHigh;
    p.closureGap = reclaim.closureGap;
    return p;
}

}  // namespace

PlanReport evaluateCirculate(const PlanContext& cx) {
    return makePlan("循环续用 (circulate)", cx, cx.circulate, false);
}

PlanReport evaluateDrain(const PlanContext& cx) {
    return makePlan("先分池后冲洗 (drain)", cx, cx.drain, true);
}

MoveContinuation evaluateScreenMove(const OnScreenMass& before,
                                    const PortCase& initial,
                                    const PortCase& followup,
                                    const Lane& lane, double handoverSeconds) {
    MoveContinuation out;
    // Mobile particles travel with the water and can be sampled at the new
    // window; attached fines stay on the old cloth and never follow the port.
    OnScreenMass mobileOnly = before;
    mobileOnly.attached.fill(0.0);
    RouteWindow mobileRoute;
    mobileRoute.name = initial.name;
    mobileRoute.maxFractionReclaimed = 1.0;
    mobileRoute.isolatedLane = "none";
    mobileRoute.rinseLitres = 0.0;
    // Adjusting the intake still has to wait for the moved screen segment to
    // reach usable grade; nothing attached is recoverable on this path.
    out.adjustIntake = auditReclaim(mobileOnly, lane, mobileRoute,
                                    0.0, handoverSeconds);
    out.adjustIntake.title = "调整取料口: 仅随水流转移的颗粒可回";
    out.adjustIntake.blockedSeconds =
        std::max(0.0, followup.staleUntil - handoverSeconds);

    // Offline release: the old cloth is removed. Its attached fines re-enter
    // only after the field re-measurement delay (staleUntil). If the next
    // start is earlier, that fraction cannot be booked as return material.
    const bool recoveredInTime = handoverSeconds >= followup.staleUntil &&
                                 followup.gradeWindowClose >= followup.staleUntil;
    OnScreenMass released = before;
    if (!recoveredInTime) {
        // The mobile part still returns; the attached hold does not.
        released.attached.fill(0.0);
    }
    RouteWindow releaseRoute = mobileRoute;
    releaseRoute.name = followup.name;
    out.offlineRelease = auditReclaim(released, lane, releaseRoute,
                                      0.0, handoverSeconds);
    out.offlineRelease.title = "离线释放旧筛面: 附着细粉按恢复时刻计";
    out.offlineRelease.blockedSeconds =
        std::max(0.0, followup.staleUntil - handoverSeconds);
    return out;
}

LateralPlan evaluateLateralSplit(const OnScreenMass& mass,
                                  const JointPort& leftPort,
                                  const JointPort& rightPort,
                                  const TailPath& leftTail,
                                  const TailPath& rightTail,
                                  double handoverSeconds) {
    LateralPlan plan;
    auto buildSide = [&](const JointPort& port, const TailPath& tail,
                         const char* side) -> PlanReport {
        PlanReport p;
        p.planName = std::string(side) + "出口 (" + port.name + ")";
        // Aperture length gives the share of the shared cloth this port can
        // draw; occupied apertures reduce it by the tail's area-loss factor.
        const double span = std::max(0.0, port.apertureUntil - port.apertureFrom);
        const double usable = span * (1.0 - tail.areaLossFraction);
        const double share = span > 0.0 ? usable / span : 0.0;
        const double mobile = sumArray(mass.mobile) * share;
        // Grade promise inherited identically by both arrangements.
        for (int k = 0; k < kClasses; ++k) {
            const double hi = mass.mobile[k] * share;
            p.deliverable[k] = {hi * (1.0 - port.maxMix), hi};
        }
        p.mediumDelivered = p.deliverable[1];
        double tl = 0.0, th = 0.0;
        for (int k = 0; k < kClasses; ++k) {
            tl += p.deliverable[k].low;
            th += p.deliverable[k].high;
        }
        p.totalDelivered = {tl, th};
        p.timeNeeded = port.hardwareOpen + tail.switchSeconds;
        p.timeAvailable = handoverSeconds;
        p.shortfallTime = std::max(0.0, p.timeNeeded - handoverSeconds);
        // A port already consumed by the prior order cannot be clawed back;
        // mark it waiting when the store is not ready in time.
        p.waitsForNewEvidence = tail.readySeconds > handoverSeconds ||
                                p.shortfallTime > 0.0;
        p.feasible = !p.waitsForNewEvidence && mobile > 0.0;
        p.blocker = p.waitsForNewEvidence
            ? "分口暂存池未就绪或硬件开启晚于交接时刻" : "";
        p.ledger["shared_cloth_mobile_kg"] = sumArray(mass.mobile);
        p.ledger["port_share"] = share;
        p.ledger["to_store_" + tail.store + "_kg"] = mobile;
        p.closureGap = 0.0;
        return p;
    };
    plan.left = buildSide(leftPort, leftTail, "左");
    plan.right = buildSide(rightPort, rightTail, "右");
    return plan;
}

void assertClosure(const BatchReport& r) {
    if (r.closureGap > kClosureTolerance) {
        std::ostringstream msg;
        msg << "待核: 批次固体质量不闭合度 " << r.closureGap
            << " 超过 0.5% 门限 (" << r.title << ")";
        throw std::runtime_error(msg.str());
    }
}

void assertClosure(const PlanReport& r) {
    if (r.closureGap > kClosureTolerance) {
        std::ostringstream msg;
        msg << "待核: 工单固体质量不闭合度 " << r.closureGap
            << " 超过 0.5% 门限 (" << r.planName << ")";
        throw std::runtime_error(msg.str());
    }
}

}  // namespace audit
