#ifndef POWER_GRID_CONNECTIVITY_H
#define POWER_GRID_CONNECTIVITY_H

#include "operating_graph.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <queue>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace power_grid {

struct ConnectivityResult {
    bool success = false;
    std::size_t componentCount = 0;
    std::uint64_t blackoutPopulation = 0;
    std::uint64_t poweredPopulation = 0;
    double unreachableDemandMW = 0.0;
    std::vector<std::string> bridgeEdgeIds;
    std::vector<std::string> articulationNodeIds;
    std::vector<std::vector<std::string>> components;
    std::string message;
};

struct EdgeFailureImpact {
    std::string edgeId;
    bool preservesComponentCount = false;
    std::uint64_t blackoutPopulation = 0;
    std::uint64_t newlyBlackoutPopulation = 0;
    double unreachableDemandMW = 0.0;
    double newlyUnreachableDemandMW = 0.0;
};

struct N1ReliabilityResult {
    bool success = false;
    std::size_t baselineComponentCount = 0;
    std::size_t testedEdgeCount = 0;
    std::size_t resilientFailureCount = 0;
    double graphConnectedReliability = 0.0;
    std::uint64_t baselineBlackoutPopulation = 0;
    double baselineUnreachableDemandMW = 0.0;
    std::vector<EdgeFailureImpact> edgeImpacts;
    std::string message;
};

inline ConnectivityResult analyzeConnectivity(
    const GraphDataset& graph,
    const std::vector<std::string>& operatingEdgeIds,
    const std::vector<Fault>& faults = {}) {
    ConnectivityResult result;
    if (graph.directed) {
        result.message = "Tarjan connectivity analysis requires an undirected graph.";
        return result;
    }

    detail::OperationalGraphView view;
    if (!detail::buildOperationalGraphView(
            graph, operatingEdgeIds, faults, view, result.message)) {
        return result;
    }

    struct AdjacentEdge {
        std::size_t neighbor;
        std::size_t edgeIndex;
    };

    const std::size_t nodeCount = view.nodes.size();
    const std::size_t noEdge = std::numeric_limits<std::size_t>::max();
    std::vector<std::vector<AdjacentEdge>> adjacency(nodeCount);
    for (std::size_t edgeIndex = 0; edgeIndex < view.edges.size(); ++edgeIndex) {
        const Edge& edge = *view.edges[edgeIndex];
        const std::size_t from = view.nodeIndices.at(edge.from);
        const std::size_t to = view.nodeIndices.at(edge.to);
        adjacency[from].push_back({ to, edgeIndex });
        adjacency[to].push_back({ from, edgeIndex });
    }

    std::vector<std::size_t> discovery(nodeCount, 0);
    std::vector<std::size_t> low(nodeCount, 0);
    std::vector<bool> articulation(nodeCount, false);
    std::size_t clock = 0;

    const std::function<void(std::size_t, std::size_t)> visit =
        [&](std::size_t node, std::size_t parentEdge) {
            discovery[node] = low[node] = ++clock;
            std::size_t childCount = 0;

            for (const AdjacentEdge& adjacent : adjacency[node]) {
                if (adjacent.edgeIndex == parentEdge) {
                    continue;
                }

                if (discovery[adjacent.neighbor] == 0) {
                    ++childCount;
                    visit(adjacent.neighbor, adjacent.edgeIndex);
                    low[node] = std::min(low[node], low[adjacent.neighbor]);

                    if (low[adjacent.neighbor] > discovery[node]) {
                        result.bridgeEdgeIds.push_back(
                            view.edges[adjacent.edgeIndex]->id);
                    }
                    if (parentEdge != noEdge &&
                        low[adjacent.neighbor] >= discovery[node]) {
                        articulation[node] = true;
                    }
                } else {
                    low[node] = std::min(low[node], discovery[adjacent.neighbor]);
                }
            }

            if (parentEdge == noEdge && childCount > 1) {
                articulation[node] = true;
            }
        };

    for (std::size_t node = 0; node < nodeCount; ++node) {
        if (discovery[node] == 0) {
            visit(node, noEdge);
        }
    }

    for (std::size_t node = 0; node < nodeCount; ++node) {
        if (articulation[node]) {
            result.articulationNodeIds.push_back(view.nodes[node]->id);
        }
    }
    std::sort(result.bridgeEdgeIds.begin(), result.bridgeEdgeIds.end());
    std::sort(result.articulationNodeIds.begin(),
              result.articulationNodeIds.end());

    std::vector<bool> visited(nodeCount, false);
    std::vector<bool> componentHasPlant;
    for (std::size_t start = 0; start < nodeCount; ++start) {
        if (visited[start]) {
            continue;
        }

        const std::size_t componentIndex = result.components.size();
        result.components.emplace_back();
        componentHasPlant.push_back(false);
        std::vector<std::size_t> pending{ start };
        visited[start] = true;

        while (!pending.empty()) {
            const std::size_t node = pending.back();
            pending.pop_back();
            const Node& current = *view.nodes[node];
            result.components.back().push_back(current.id);
            if (current.type == NodeType::PLANT) {
                componentHasPlant[componentIndex] = true;
            }
            for (const AdjacentEdge& adjacent : adjacency[node]) {
                if (!visited[adjacent.neighbor]) {
                    visited[adjacent.neighbor] = true;
                    pending.push_back(adjacent.neighbor);
                }
            }
        }
        std::sort(result.components.back().begin(),
                  result.components.back().end());
    }
    result.componentCount = result.components.size();

    for (std::size_t componentIndex = 0;
         componentIndex < result.components.size();
         ++componentIndex) {
        for (const std::string& nodeId : result.components[componentIndex]) {
            const Node& node = *view.nodes.at(view.nodeIndices.at(nodeId));
            if (node.type != NodeType::CITY) {
                continue;
            }

            if (!std::isfinite(node.demandMW) || node.demandMW < 0.0) {
                result.message = "City demand must be non-negative and finite.";
                return result;
            }
            std::uint64_t& population =
                componentHasPlant[componentIndex]
                    ? result.poweredPopulation
                    : result.blackoutPopulation;
            if (node.population >
                std::numeric_limits<std::uint64_t>::max() - population) {
                result.message = "City population total exceeds the supported range.";
                return result;
            }
            population += node.population;
            if (!componentHasPlant[componentIndex]) {
                if (!std::isfinite(result.unreachableDemandMW + node.demandMW)) {
                    result.message =
                        "Unreachable city demand exceeds the supported range.";
                    return result;
                }
                result.unreachableDemandMW += node.demandMW;
            }
        }
    }

    for (const Node& node : graph.nodes) {
        if (node.type != NodeType::CITY ||
            view.nodeIndices.count(node.id) > 0) {
            continue;
        }
        if (!std::isfinite(node.demandMW) || node.demandMW < 0.0) {
            result.message = "City demand must be non-negative and finite.";
            return result;
        }
        if (node.population >
            std::numeric_limits<std::uint64_t>::max() -
                result.blackoutPopulation) {
            result.message = "City population total exceeds the supported range.";
            return result;
        }
        result.blackoutPopulation += node.population;
        if (!std::isfinite(result.unreachableDemandMW + node.demandMW)) {
            result.message =
                "Unreachable city demand exceeds the supported range.";
            return result;
        }
        result.unreachableDemandMW += node.demandMW;
    }

    result.success = true;
    result.message = "Connectivity analysis completed.";
    return result;
}

inline N1ReliabilityResult analyzeN1Reliability(
    const GraphDataset& graph,
    const std::vector<std::string>& operatingEdgeIds,
    const std::vector<Fault>& baselineFaults = {}) {
    N1ReliabilityResult result;
    if (graph.directed) {
        result.message = "N-1 analysis requires an undirected graph.";
        return result;
    }

    detail::OperationalGraphView baselineView;
    if (!detail::buildOperationalGraphView(
            graph, operatingEdgeIds, baselineFaults, baselineView, result.message)) {
        return result;
    }
    if (baselineView.edges.empty()) {
        result.message = "N-1 reliability is undefined when no operating edges exist.";
        return result;
    }

    const ConnectivityResult baseline = analyzeConnectivity(
        graph, operatingEdgeIds, baselineFaults);
    if (!baseline.success) {
        result.message = baseline.message;
        return result;
    }
    result.baselineComponentCount = baseline.componentCount;
    result.baselineBlackoutPopulation = baseline.blackoutPopulation;
    result.baselineUnreachableDemandMW = baseline.unreachableDemandMW;

    std::vector<std::string> edgeIds;
    edgeIds.reserve(baselineView.edges.size());
    for (const Edge* edge : baselineView.edges) {
        edgeIds.push_back(edge->id);
    }
    std::sort(edgeIds.begin(), edgeIds.end());
    result.testedEdgeCount = edgeIds.size();

    for (const std::string& edgeId : edgeIds) {
        std::vector<Fault> faults = baselineFaults;
        faults.push_back({ FaultType::EDGE, edgeId });
        const ConnectivityResult afterFailure =
            analyzeConnectivity(graph, operatingEdgeIds, faults);
        if (!afterFailure.success) {
            result.message = afterFailure.message;
            return result;
        }

        EdgeFailureImpact impact;
        impact.edgeId = edgeId;
        impact.preservesComponentCount =
            afterFailure.componentCount == baseline.componentCount;
        impact.blackoutPopulation = afterFailure.blackoutPopulation;
        impact.unreachableDemandMW = afterFailure.unreachableDemandMW;
        if (afterFailure.blackoutPopulation > baseline.blackoutPopulation) {
            impact.newlyBlackoutPopulation =
                afterFailure.blackoutPopulation - baseline.blackoutPopulation;
        }
        if (afterFailure.unreachableDemandMW >
            baseline.unreachableDemandMW) {
            impact.newlyUnreachableDemandMW =
                afterFailure.unreachableDemandMW -
                baseline.unreachableDemandMW;
        }
        if (impact.preservesComponentCount) {
            ++result.resilientFailureCount;
        }
        result.edgeImpacts.push_back(impact);
    }

    result.graphConnectedReliability =
        static_cast<double>(result.resilientFailureCount) /
        static_cast<double>(result.testedEdgeCount);
    result.success = true;
    result.message = "N-1 analysis completed from an independent baseline per edge.";
    return result;
}
// ---------------------------------------------------------------------------
// BFS dem thanh phan lien thong (TPLT) + Graph Center dat may phat du phong.
//
// Quy trinh sau su co:
//   1) BFS tren do thi dang van hanh G' -> cac TPLT.
//   2) TPLT khong chua nha may (NodeType::PLANT) la khu vuc mat dien.
//   3) Moi khu vuc mat dien: chay Dijkstra tu tung dinh de tinh do lech tam
//      ecc(v) = max d(v, u); dinh co ecc nho nhat la vi tri dat may phat.
//
// Do phuc tap: BFS O(V + E); Graph Center O(V * (V + E) log V) cho moi TPLT.
// ---------------------------------------------------------------------------

namespace detail {

    struct WeightedArc {
        std::size_t to;
        double km;
    };

    using WeightedAdjacency = std::vector<std::vector<WeightedArc>>;

    inline bool buildWeightedAdjacency(const OperationalGraphView& view,
        WeightedAdjacency& adjacency,
        std::string& message) {
        adjacency.assign(view.nodes.size(), {});
        for (const Edge* edge : view.edges) {
            if (!std::isfinite(edge->lengthKm) || edge->lengthKm < 0.0) {
                message = "Edge length must be non-negative and finite.";
                return false;
            }
            const std::size_t from = view.nodeIndices.at(edge->from);
            const std::size_t to = view.nodeIndices.at(edge->to);
            adjacency[from].push_back({ to, edge->lengthKm });
            adjacency[to].push_back({ from, edge->lengthKm });
        }
        return true;
    }

    // BFS: moi phan tu tra ve la danh sach chi so dinh cua mot TPLT.
    inline std::vector<std::vector<std::size_t>> bfsComponents(
        const WeightedAdjacency& adjacency) {
        std::vector<std::vector<std::size_t>> components;
        std::vector<bool> visited(adjacency.size(), false);
        for (std::size_t start = 0; start < adjacency.size(); ++start) {
            if (visited[start]) {
                continue;
            }
            components.emplace_back();
            std::queue<std::size_t> pending;
            visited[start] = true;
            pending.push(start);
            while (!pending.empty()) {
                const std::size_t node = pending.front();
                pending.pop();
                components.back().push_back(node);
                for (const WeightedArc& arc : adjacency[node]) {
                    if (!visited[arc.to]) {
                        visited[arc.to] = true;
                        pending.push(arc.to);
                    }
                }
            }
        }
        return components;
    }

    // Dijkstra tu mot dinh tren G'; dinh khong toi duoc co khoang cach vo han.
    inline std::vector<double> shortestDistances(const WeightedAdjacency& adjacency,
        std::size_t source) {
        std::vector<double> dist(adjacency.size(),
            std::numeric_limits<double>::infinity());
        using Item = std::pair<double, std::size_t>;
        std::priority_queue<Item, std::vector<Item>, std::greater<Item>> pending;
        dist[source] = 0.0;
        pending.push({ 0.0, source });
        while (!pending.empty()) {
            const Item item = pending.top();
            pending.pop();
            if (item.first > dist[item.second]) {
                continue;
            }
            for (const WeightedArc& arc : adjacency[item.second]) {
                const double candidate = item.first + arc.km;
                if (candidate < dist[arc.to]) {
                    dist[arc.to] = candidate;
                    pending.push({ candidate, arc.to });
                }
            }
        }
        return dist;
    }

    inline bool componentHasPlant(const OperationalGraphView& view,
        const std::vector<std::size_t>& component) {
        for (std::size_t node : component) {
            if (view.nodes[node]->type == NodeType::PLANT) {
                return true;
            }
        }
        return false;
    }

}  // namespace detail

struct BfsComponentsResult {
    bool success = false;
    std::size_t componentCount = 0;
    std::vector<std::vector<std::string>> components;     // id da sap xep
    std::vector<bool> componentHasPlant;                   // song song voi components
    std::vector<std::vector<std::string>> isolatedAreas;   // TPLT khong co nha may
    std::string message;
};

inline BfsComponentsResult countComponentsBfs(
    const GraphDataset& graph,
    const std::vector<std::string>& operatingEdgeIds,
    const std::vector<Fault>& faults = {}) {
    BfsComponentsResult result;
    if (graph.directed) {
        result.message = "BFS component counting requires an undirected graph.";
        return result;
    }

    detail::OperationalGraphView view;
    if (!detail::buildOperationalGraphView(
        graph, operatingEdgeIds, faults, view, result.message)) {
        return result;
    }
    detail::WeightedAdjacency adjacency;
    if (!detail::buildWeightedAdjacency(view, adjacency, result.message)) {
        return result;
    }

    const auto components = detail::bfsComponents(adjacency);
    for (const auto& component : components) {
        std::vector<std::string> ids;
        ids.reserve(component.size());
        for (std::size_t node : component) {
            ids.push_back(view.nodes[node]->id);
        }
        std::sort(ids.begin(), ids.end());

        const bool hasPlant = detail::componentHasPlant(view, component);
        result.componentHasPlant.push_back(hasPlant);
        if (!hasPlant) {
            result.isolatedAreas.push_back(ids);
        }
        result.components.push_back(std::move(ids));
    }
    result.componentCount = result.components.size();
    result.success = true;
    result.message = "BFS component counting completed.";
    return result;
}

struct GeneratorPlacement {
    std::size_t componentIndex = 0;
    std::string nodeId;
    std::string label;
    double eccentricityKm = 0.0;     // khoang cach toi dinh xa nhat trong khu vuc
    double totalDistanceKm = 0.0;    // tong khoang cach (dung de phan xu khi hoa)
    std::size_t nodeCount = 0;
    std::uint64_t population = 0;
    double demandMW = 0.0;
};

struct BackupGeneratorResult {
    bool success = false;
    std::size_t componentCount = 0;
    std::vector<GeneratorPlacement> placements;  // moi khu vuc mat dien mot may phat
    std::string message;
};

// Graph Center cho tung khu vuc mat dien: chon dinh co ecc nho nhat; neu bang
// nhau chon tong khoang cach nho hon, sau do chon id nho hon (ket qua on dinh).
inline BackupGeneratorResult placeBackupGenerators(
    const GraphDataset& graph,
    const std::vector<std::string>& operatingEdgeIds,
    const std::vector<Fault>& faults = {}) {
    BackupGeneratorResult result;
    if (graph.directed) {
        result.message = "Backup generator placement requires an undirected graph.";
        return result;
    }

    detail::OperationalGraphView view;
    if (!detail::buildOperationalGraphView(
        graph, operatingEdgeIds, faults, view, result.message)) {
        return result;
    }
    detail::WeightedAdjacency adjacency;
    if (!detail::buildWeightedAdjacency(view, adjacency, result.message)) {
        return result;
    }

    const auto components = detail::bfsComponents(adjacency);
    result.componentCount = components.size();
    constexpr double kEpsilon = 1e-9;

    for (std::size_t componentIndex = 0; componentIndex < components.size();
        ++componentIndex) {
        std::vector<std::size_t> members = components[componentIndex];
        if (detail::componentHasPlant(view, members)) {
            continue;  // van duoc cap dien tu nha may
        }
        std::sort(members.begin(), members.end(),
            [&view](std::size_t a, std::size_t b) {
                return view.nodes[a]->id < view.nodes[b]->id;
            });

        bool found = false;
        std::size_t bestNode = 0;
        double bestEcc = 0.0;
        double bestSum = 0.0;
        for (std::size_t candidate : members) {
            const std::vector<double> dist =
                detail::shortestDistances(adjacency, candidate);
            double ecc = 0.0;
            double sum = 0.0;
            for (std::size_t other : members) {
                ecc = std::max(ecc, dist[other]);
                sum += dist[other];
            }
            const bool better =
                !found || ecc < bestEcc - kEpsilon ||
                (std::fabs(ecc - bestEcc) <= kEpsilon && sum < bestSum - kEpsilon);
            if (better) {
                found = true;
                bestNode = candidate;
                bestEcc = ecc;
                bestSum = sum;
            }
        }

        GeneratorPlacement placement;
        placement.componentIndex = componentIndex;
        placement.nodeId = view.nodes[bestNode]->id;
        placement.label = view.nodes[bestNode]->label;
        placement.eccentricityKm = bestEcc;
        placement.totalDistanceKm = bestSum;
        placement.nodeCount = members.size();
        for (std::size_t node : members) {
            const Node& city = *view.nodes[node];
            if (city.type != NodeType::CITY) {
                continue;
            }
            if (!std::isfinite(city.demandMW) || city.demandMW < 0.0) {
                result.message = "City demand must be non-negative and finite.";
                return result;
            }
            if (city.population >
                std::numeric_limits<std::uint64_t>::max() - placement.population) {
                result.message = "City population total exceeds the supported range.";
                return result;
            }
            placement.population += city.population;
            placement.demandMW += city.demandMW;
        }
        result.placements.push_back(std::move(placement));
    }

    result.success = true;
    result.message = "Backup generator placement completed.";
    return result;
}
}  // namespace power_grid

#endif  // POWER_GRID_CONNECTIVITY_H
