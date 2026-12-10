#include <algorithm>
#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

#include "audit_engine.hpp"
#include "common.hpp"
#include "verify.hpp"

namespace {

using namespace audit;

void printRange(const std::string& label, const Range& r) {
    std::cout << "    " << label << ": [" << r.low << ", " << r.high << "] kg\n";
}

int runBatch(const std::string& root) {
    const auto lanes = loadLanes(root + "/screen/lanes.csv");
    const auto stocks = loadFreshStock(root + "/screen/fresh_stock.csv");
    const auto orders = loadWorkOrders(root + "/screen/work_orders.csv");
    const auto routes = loadRouteWindows(root + "/screen/route_windows.csv");
    const auto ports = loadPortCases(root + "/response_pair/shifted_intake.csv");
    const auto joint = loadJointPorts(root + "/lateral/joint_screen.csv");
    const auto tails = loadTailPaths(root + "/lateral/tail_paths.csv");

    RouteWindow circulate, drain;
    for (const auto& r : routes) {
        if (r.name == "circulate") circulate = r;
        if (r.name == "drain") drain = r;
    }
    const Lane& early = lanes.front();
    const Lane& late = lanes.back();

    std::cout << std::setprecision(4) << std::fixed;
    std::cout << "######## 批次复核报告 ########\n\n";

    // ---- Scenario 1: reclaim range from the prior batch ------------------
    std::cout << "【一】回料能力与冲洗窗口 (前段 early 筛段)\n";
    OnScreenMass carried;
    carried.length = early.xEnd - early.xBegin;
    carried.mobile = {3.2, 9.5, 2.1};   // kg still mobile on the screen
    carried.attached = {1.1, 0.0, 0.0}; // kg fixed fines on the cloth
    BatchReport rec = auditReclaim(carried, early, circulate,
                                   orders.front().availableRinse, 6.0);
    printRange("可直接回用回料", rec.reclaimableKg);
    for (int k = 0; k < kClasses; ++k) {
        printRange(std::string("  粒级 ") + char('0' + k), rec.byClass[k]);
    }
    std::cout << "    需留冲洗: " << (rec.rinseRequired ? "是" : "否")
              << " (需 " << rec.rinseLitresNeeded << " L)\n";
    std::cout << "    固体质量相对不闭合度: " << rec.closureGap
              << " (门限 0.5%)\n";
    std::cout << "    闭合台账: 开口=" << rec.ledger.at("opening_solids_kg")
              << "kg = 移动滞料 " << rec.ledger.at("screen_mobile_residue_kg")
              << " + 附着 " << rec.ledger.at("screen_attached_residue_kg")
              << " + 回料 " << rec.ledger.at("reclaimable_high_kg")
              << " + 入池 " << rec.ledger.at("to_offline_pool_kg") << "\n\n";
    assertClosure(rec);

    // ---- Scenario 2: two work-order plans, same inventory/clock ----------
    std::cout << "【二】两案对比 (同一剩余量、库存、交接时刻)\n";
    for (const auto& w : orders) {
        const FreshStock* stock = nullptr;
        for (const auto& f : stocks)
            if (f.order == w.name) stock = &f;
        if (stock == nullptr) {
            throw std::runtime_error("待核: 工单 " + w.name + " 无对应新料记录");
        }
        PlanContext cx{w, *stock, late, circulate, drain, carried};
        PlanReport pc = evaluateCirculate(cx);
        PlanReport pd = evaluateDrain(cx);
        std::cout << "  工单 " << w.name << " 交接 " << w.latestEnd << "s\n";
        for (const PlanReport& p : {pc, pd}) {
            std::cout << "    [" << p.planName << "] "
                      << (p.feasible ? "可兑现" : "需等待新证据") << '\n';
            printRange("      中粒级交付", p.mediumDelivered);
            printRange("      总交付", p.totalDelivered);
            std::cout << "      缺水 " << p.shortfallWater << " L, 缺时 "
                      << p.shortfallTime << " s";
            if (!p.blocker.empty()) std::cout << " -> " << p.blocker;
            std::cout << '\n';
            assertClosure(p);
        }
    }
    std::cout << '\n';

    // ---- Scenario 3: mid-batch weighed return after a screen move --------
    std::cout << "【三】筛面移动后续办 (随流颗粒 vs 固定附着细粉)\n";
    PortCase initial, followup;
    for (const auto& pp : ports) {
        if (pp.name == "initial") initial = pp;
        if (pp.name == "followup") followup = pp;
    }
    MoveContinuation mv = evaluateScreenMove(carried, initial, followup,
                                             early, followup.gradeWindowClose);
    for (const BatchReport& b : {mv.adjustIntake, mv.offlineRelease}) {
        std::cout << "    " << b.title << '\n';
        printRange("      可计回料", b.reclaimableKg);
        std::cout << "      恢复至可用级别还需 " << b.blockedSeconds << " s\n";
        assertClosure(b);
    }
    std::cout << '\n';

    // ---- Scenario 4: two-port lateral split ------------------------------
    std::cout << "【四】两道横向分口续办 (继承同一份左右出口承诺)\n";
    JointPort leftPort, rightPort;
    for (const auto& j : joint) {
        if (j.name == "discharge_left") leftPort = j;
        if (j.name == "discharge_right") rightPort = j;
    }
    TailPath leftTail, rightTail;
    for (const auto& t : tails) {
        if (t.intake == "left") leftTail = t;
        if (t.intake == "right") rightTail = t;
    }
    LateralPlan lp = evaluateLateralSplit(carried, leftPort, rightPort,
                                          leftTail, rightTail,
                                          orders.front().latestEnd);
    const PlanReport* sideReports[2] = {&lp.left, &lp.right};
    const std::string sideStores[2] = {leftTail.store, rightTail.store};
    for (int si = 0; si < 2; ++si) {
        const PlanReport& p = *sideReports[si];
        std::cout << "    " << p.planName << " "
                  << (p.feasible ? "可兑现" : "等待") << '\n';
        printRange("      中粒级承诺", p.mediumDelivered);
        const auto it = p.ledger.find("to_store_" + sideStores[si] + "_kg");
        const double toStore = (it == p.ledger.end()) ? 0.0 : it->second;
        std::cout << "      入池(" << sideStores[si] << ") " << toStore
                  << " kg, 缺时 " << p.shortfallTime << " s\n";
        assertClosure(p);
    }
    return 0;
}

void usage() {
    std::cerr << "用法:\n"
              << "  batch_audit verify <仓库根目录>\n"
              << "  batch_audit batch  <仓库根目录>\n";
}

}  // namespace

int main(int argc, char** argv) {
    try {
        if (argc != 3) {
            usage();
            return 2;
        }
        const std::string mode = argv[1];
        const std::string root = argv[2];
        if (mode == "verify") {
            return runVerification(root);
        }
        if (mode == "batch") {
            return runBatch(root);
        }
        usage();
        return 2;
    } catch (const std::exception& e) {
        // Explicit 待核 (pending verification) message and a clean non-zero
        // exit, including under AddressSanitizer.
        std::cerr << e.what() << '\n';
        return 3;
    }
}
