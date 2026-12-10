#pragma once
// Operational batch-audit domain model and planning logic.
//
// This layer turns the calibrated transport behaviour into the figures the
// shift crew needs: how much return material is still reclaimable, whether a
// rinse interval must be reserved, and how much classified product the next
// work order can produce before handover.
//
// Accounting rules enforced throughout:
//   * material already routed to an offline pool or otherwise unmeasured is
//     never counted again as reclaimable return on the next batch;
//   * a stock that exists once in a cycle cannot be zeroed and re-booked;
//   * every report closes on solid mass (retained + transferred + exits);
//   * two continuation plans always inherit the same physical inventory and
//     the same handover instant, so they are directly comparable.
#include <array>
#include <map>
#include <string>
#include <vector>

namespace audit {

constexpr int kClasses = 3;  // small (fines), medium, large
constexpr double kClosureTolerance = 0.005;  // 0.5% relative non-closure

struct Lane {
    std::string name;
    double xBegin = 0.0, xEnd = 0.0;
    double maxRetainedFines = 0.0;   // kg/m local hold threshold
    double nominalFlow = 0.0;        // m/s
    double permeabilityMin = 0.0;    // blocked-limit screening multiplier
    double permeabilityMax = 0.0;    // clean screening multiplier
};

struct FreshStock {
    std::string order;
    std::array<double, kClasses> fraction{};
};

struct WorkOrder {
    std::string name;
    double currentWindow = 0.0;   // s, relative to the previous window origin
    double latestEnd = 0.0;       // s, hard handover instant
    double minimumMiddle = 0.0;   // kg of medium-class usable product
    double maxFinesFraction = 0.0;
    double availableRinse = 0.0;  // litres
    double feedRate = 0.0;        // kg/s
};

struct RouteWindow {
    std::string name;
    double freshStockKg = 0.0;
    double rinseLitres = 0.0;
    double setupSeconds = 0.0;
    double maxFractionReclaimed = 0.0;
    std::string isolatedLane;     // "none" or a lane name
};

struct PortCase {
    std::string name;
    double portFrom = 0.0, portTo = 0.0;
    double staleUntil = 0.0;
    double gradeWindowClose = 0.0;
    double maximumResidue = 0.0;
};

struct JointPort {
    std::string name;
    double apertureFrom = 0.0, apertureUntil = 0.0;
    double yFrom = 0.0, yUntil = 0.0;
    double minFreshGrade = 0.0;
    double maxMix = 0.0;
    double hardwareOpen = 0.0;
};

struct TailPath {
    std::string intake;
    std::string store;
    double readySeconds = 0.0;
    double switchSeconds = 0.0;
    double areaLossFraction = 0.0;
    std::string workOrder;
};

// Mass held on the screen at a continuation instant.
struct OnScreenMass {
    std::array<double, kClasses> mobile{};   // kg, moves with the water
    std::array<double, kClasses> attached{}; // kg, fixed to the screen cloth
    double length = 0.0;
};

// A bounded estimate: every operational number that cannot be fixed by one
// measurement alone is reported as a range supported by both total mass and
// the measured grade distribution.
struct Range {
    double low = 0.0, high = 0.0;
};

struct BatchReport {
    std::string title;
    Range reclaimableKg;                 // directly reusable return material
    double mobileReclaimHigh = 0.0;     // mobile portion of the high bound
    double attachedReclaimHigh = 0.0;   // released-attached portion of high
    double retainedTotal = 0.0;          // what remains on the screen
    std::array<Range, kClasses> byClass{};
    bool rinseRequired = false;
    double rinseLitresNeeded = 0.0;
    double blockedSeconds = 0.0;         // time a lane stays below usable grade
    std::map<std::string, double> ledger; // closure bookkeeping
    double closureGap = 0.0;
};

struct PlanReport {
    std::string planName;
    bool feasible = false;
    std::array<Range, kClasses> deliverable{};
    Range mediumDelivered;
    Range totalDelivered;
    double waterNeeded = 0.0, waterAvailable = 0.0;
    double timeNeeded = 0.0, timeAvailable = 0.0;
    double shortfallWater = 0.0;
    double shortfallTime = 0.0;
    bool waitsForNewEvidence = false;
    std::string blocker;
    std::map<std::string, double> ledger;
    double closureGap = 0.0;
};

// ---- loading -------------------------------------------------------------- //
std::vector<Lane> loadLanes(const std::string& path);
std::vector<FreshStock> loadFreshStock(const std::string& path);
std::vector<WorkOrder> loadWorkOrders(const std::string& path);
std::vector<RouteWindow> loadRouteWindows(const std::string& path);
std::vector<PortCase> loadPortCases(const std::string& path);
std::vector<JointPort> loadJointPorts(const std::string& path);
std::vector<TailPath> loadTailPaths(const std::string& path);

// ---- planning ------------------------------------------------------------- //
// Reclaimable return range given the on-screen mass, the local hold threshold
// and the maximum reclaim fraction of the chosen route. Attached fines only
// count if they can leave the original cloth before the next start.
BatchReport auditReclaim(const OnScreenMass& mass, const Lane& lane,
                         const RouteWindow& route, double rinseAvailable,
                         double secondsUntilNextStart);

// Two work-order plans compared against one inventory and one handover clock.
struct PlanContext {
    WorkOrder order;
    FreshStock stock;
    Lane lane;
    RouteWindow circulate;
    RouteWindow drain;
    OnScreenMass carried;
};
PlanReport evaluateCirculate(const PlanContext& cx);
PlanReport evaluateDrain(const PlanContext& cx);

// Continuation across a screen move: separate mobile particles that travel
// with the flow from attached fines fixed to the old cloth.
struct MoveContinuation {
    BatchReport adjustIntake;   // move the sampling/intake window
    BatchReport offlineRelease; // release the old cloth offline first
};
MoveContinuation evaluateScreenMove(const OnScreenMass& before,
                                    const PortCase& initial,
                                    const PortCase& followup,
                                    const Lane& lane, double handoverSeconds);

// Two-port lateral screen split honouring shared left/right grade promises.
struct LateralPlan {
    PlanReport left;
    PlanReport right;
};
LateralPlan evaluateLateralSplit(const OnScreenMass& mass,
                                  const JointPort& leftPort,
                                  const JointPort& rightPort,
                                  const TailPath& leftTail,
                                  const TailPath& rightTail,
                                  double handoverSeconds);

// Throws a 待核 exception if a report's solid-mass closure exceeds the 0.5%
// gate. Applied to every continuation ledger before results are released.
void assertClosure(const BatchReport& r);
void assertClosure(const PlanReport& r);

}  // namespace audit
