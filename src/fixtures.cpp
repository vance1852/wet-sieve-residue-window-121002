#include "fixtures.hpp"

#include <algorithm>

#include "common.hpp"

namespace audit {

namespace {
std::map<std::string, int> columnIndex(const std::vector<std::string>& header) {
    std::map<std::string, int> out;
    for (std::size_t i = 0; i < header.size(); ++i) {
        out[header[i]] = static_cast<int>(i);
    }
    return out;
}
}  // namespace

RacewayReference loadRacewayReference(const std::string& path) {
    CsvTable table = readCsv(path);
    auto col = columnIndex(table.header);
    auto need = [&](const char* name) {
        auto it = col.find(name);
        if (it == col.end()) {
            throw std::runtime_error(std::string("待核: 记录缺少列 ") + name + " (" + path + ")");
        }
        return it->second;
    };
    const int iMesh = need("mesh"), ix = need("x_m"), it = need("time_s");
    const int iS = need("small_kg_m"), iM = need("medium_kg_m"), iL = need("large_kg_m");
    RacewayReference ref;
    for (const auto& row : table.rows) {
        const std::string& mesh = row[iMesh];
        int n;
        if (mesh == "coarse") n = 49;
        else if (mesh == "middle") n = 97;
        else if (mesh == "fine") n = 193;
        else throw std::runtime_error("待核: 未知筛档 '" + mesh + "' (" + path + ")");
        const double x = parseDouble(row[ix], "x_m");
        const double t = parseDouble(row[it], "time_s");
        auto& snap = ref.at[t][n];
        snap.n = n;
        snap.c.resize(3);
        snap.c[0].push_back(parseDouble(row[iS], "small_kg_m"));
        snap.c[1].push_back(parseDouble(row[iM], "medium_kg_m"));
        snap.c[2].push_back(parseDouble(row[iL], "large_kg_m"));
        snap.x.push_back(x);
        ref.xByMesh[n].push_back(x);
    }
    for (auto& [n, xs] : ref.xByMesh) {
        std::sort(xs.begin(), xs.end());
        xs.erase(std::unique(xs.begin(), xs.end()), xs.end());
        if (static_cast<int>(xs.size()) != n) {
            throw std::runtime_error("待核: 筛档节点数与坐标不一致 (" + path + ")");
        }
    }
    return ref;
}

AttachmentReference loadAttachmentReference(const std::string& path) {
    CsvTable table = readCsv(path);
    auto col = columnIndex(table.header);
    auto need = [&](const char* name) {
        auto it = col.find(name);
        if (it == col.end()) {
            throw std::runtime_error(std::string("待核: 记录缺少列 ") + name + " (" + path + ")");
        }
        return it->second;
    };
    const int iN = need("n"), ix = need("x_m"), it = need("t_s");
    const int iC = need("coarse_in_flow_kg_m");
    const int iF = need("fines_in_flow_kg_m");
    const int iH = need("static_reference_hold_kg_m");
    AttachmentReference ref;
    for (const auto& row : table.rows) {
        const int n = parseInt(row[iN], "n");
        const double x = parseDouble(row[ix], "x_m");
        const double t = parseDouble(row[it], "t_s");
        auto& triple = ref.at[t][n];
        triple[0].push_back(parseDouble(row[iC], "coarse_in_flow_kg_m"));
        triple[1].push_back(parseDouble(row[iF], "fines_in_flow_kg_m"));
        triple[2].push_back(parseDouble(row[iH], "static_reference_hold_kg_m"));
        ref.xByMesh[n].push_back(x);
    }
    for (auto& [n, xs] : ref.xByMesh) {
        std::sort(xs.begin(), xs.end());
        xs.erase(std::unique(xs.begin(), xs.end()), xs.end());
        if (static_cast<int>(xs.size()) != n) {
            throw std::runtime_error("待核: 附着对照节点数与坐标不一致 (" + path + ")");
        }
    }
    return ref;
}

LateralReference loadLateralReference(const std::string& path) {
    CsvTable table = readCsv(path);
    auto col = columnIndex(table.header);
    auto need = [&](const char* name) {
        auto it = col.find(name);
        if (it == col.end()) {
            throw std::runtime_error(std::string("待核: 记录缺少列 ") + name + " (" + path + ")");
        }
        return it->second;
    };
    const int iNx = need("nx"), iNy = need("ny"), ix = need("x_m"), iy = need("y_m");
    const int it = need("t_s"), iu = need("u_m_s"), iv = need("v_m_s");
    const int iSf = need("source_fines"), iSg = need("source_granules");
    const int iSd = need("source_deposit");
    const int iF = need("fines"), iG = need("granules"), iD = need("deposit");
    LateralReference ref;
    for (const auto& row : table.rows) {
        const int nx = parseInt(row[iNx], "nx");
        const int ny = parseInt(row[iNy], "ny");
        if (3 * ny != nx) {
            throw std::runtime_error("待核: 二维标定网格比例应为 nx=3 ny (" + path + ")");
        }
        auto& lv = ref.levels[nx];
        lv.nx = nx;
        lv.ny = ny;
        const double x = parseDouble(row[ix], "x_m");
        const double y = parseDouble(row[iy], "y_m");
        const int i = static_cast<int>(std::round(x / (2.4 / nx) - 0.5));
        const int j = static_cast<int>(std::round(y / (0.6 / ny) - 0.5));
        if (i < 0 || i >= nx || j < 0 || j >= ny) {
            throw std::runtime_error("待核: 二维坐标落在网格之外 (" + path + ")");
        }
        const std::size_t id = static_cast<std::size_t>(j) * nx + i;
        const double t = parseDouble(row[it], "t_s");
        if (lv.u.size() < static_cast<std::size_t>(nx * ny)) {
            lv.u.assign(nx * ny, 0.0);
            lv.v.assign(nx * ny, 0.0);
        }
        lv.u[id] = parseDouble(row[iu], "u_m_s");
        lv.v[id] = parseDouble(row[iv], "v_m_s");
        auto grow = [&](std::map<double, std::vector<double>>& fields,
                        double value) {
            auto& v = fields[t];
            if (v.size() < static_cast<std::size_t>(nx * ny)) {
                v.assign(nx * ny, 0.0);
            }
            v[id] = value;
        };
        grow(lv.srcGranules, parseDouble(row[iSg], "source_granules"));
        grow(lv.srcFines, parseDouble(row[iSf], "source_fines"));
        grow(lv.srcDeposit, parseDouble(row[iSd], "source_deposit"));
        auto& st = lv.states[t];
        if (st.granules.empty()) {
            st.granules.assign(nx * ny, 0.0);
            st.fines.assign(nx * ny, 0.0);
            st.deposit.assign(nx * ny, 0.0);
        }
        st.granules[id] = parseDouble(row[iG], "granules");
        st.fines[id] = parseDouble(row[iF], "fines");
        st.deposit[id] = parseDouble(row[iD], "deposit");
    }
    return ref;
}

}  // namespace audit
