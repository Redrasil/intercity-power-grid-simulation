#ifndef POWER_GRID_DIJKSTRA_H
#define POWER_GRID_DIJKSTRA_H

// Dijkstra tren luoi dien dang van hanh.
//
//   findShortestPath         : duong ngan nhat giua hai dinh tren do thi van hanh G'
//                              (bo qua canh/dinh nam trong faults).
//   computeShortestDistances : khoang cach tu mot dinh den moi dinh toi duoc.
//   planRepairRoute          : lo trinh cho doi sua chua tu kho den diem su co.
//                              Doi di tren toan bo do thi G (ke ca canh dang hong),
//                              vi doi di doc hanh lang duong day de toi noi sua.
//
// Trong so canh la lengthKm (>= 0). Do phuc tap moi lan chay: O((V + E) log V).

#include "operating_graph.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <queue>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace power_grid {

    namespace detail {

        struct DijkstraArc {
            std::size_t to;
            std::size_t edgeIndex;  // chi so trong view.edges
            double km;
        };

        using DijkstraAdjacency = std::vector<std::vector<DijkstraArc>>;

        struct DijkstraTree {
            std::vector<double> dist;
            std::vector<std::size_t> prevNode;
            std::vector<std::size_t> prevEdge;
        };

        inline constexpr std::size_t kNoIndex = std::numeric_limits<std::size_t>::max();

        inline bool buildDijkstraAdjacency(const GraphDataset& graph,
            const OperationalGraphView& view,
            DijkstraAdjacency& adjacency,
            std::string& message) {
            adjacency.assign(view.nodes.size(), {});
            for (std::size_t i = 0; i < view.edges.size(); ++i) {
                const Edge& edge = *view.edges[i];
                if (!std::isfinite(edge.lengthKm) || edge.lengthKm < 0.0) {
                    message = "Edge length must be non-negative and finite.";
                    return false;
                }
                const std::size_t from = view.nodeIndices.at(edge.from);
                const std::size_t to = view.nodeIndices.at(edge.to);
                adjacency[from].push_back({ to, i, edge.lengthKm });
                if (!graph.directed) {
                    adjacency[to].push_back({ from, i, edge.lengthKm });
                }
            }
            return true;
        }

        inline DijkstraTree runDijkstra(const DijkstraAdjacency& adjacency,
            std::size_t source) {
            DijkstraTree tree;
            tree.dist.assign(adjacency.size(), std::numeric_limits<double>::infinity());
            tree.prevNode.assign(adjacency.size(), kNoIndex);
            tree.prevEdge.assign(adjacency.size(), kNoIndex);

            using Item = std::pair<double, std::size_t>;
            std::priority_queue<Item, std::vector<Item>, std::greater<Item>> pending;
            tree.dist[source] = 0.0;
            pending.push({ 0.0, source });

            while (!pending.empty()) {
                const Item item = pending.top();
                pending.pop();
                if (item.first > tree.dist[item.second]) {
                    continue;  // ban ghi cu
                }
                for (const DijkstraArc& arc : adjacency[item.second]) {
                    const double candidate = item.first + arc.km;
                    if (candidate < tree.dist[arc.to]) {
                        tree.dist[arc.to] = candidate;
                        tree.prevNode[arc.to] = item.second;
                        tree.prevEdge[arc.to] = arc.edgeIndex;
                        pending.push({ candidate, arc.to });
                    }
                }
            }
            return tree;
        }

    }  // namespace detail

    struct ShortestPathResult {
        bool success = false;      // false: du lieu/tham so sai
        bool reachable = false;    // true: co duong tu source den target
        std::string sourceId;
        std::string targetId;
        double distanceKm = 0.0;
        std::vector<std::string> nodeIds;  // tu source den target
        std::vector<std::string> edgeIds;  // cac canh tren duong di, theo thu tu
        std::string message;
    };

    inline ShortestPathResult findShortestPath(
        const GraphDataset& graph,
        const std::vector<std::string>& operatingEdgeIds,
        const std::string& sourceId,
        const std::string& targetId,
        const std::vector<Fault>& faults = {}) {
        ShortestPathResult result;
        result.sourceId = sourceId;
        result.targetId = targetId;

        detail::OperationalGraphView view;
        if (!detail::buildOperationalGraphView(
            graph, operatingEdgeIds, faults, view, result.message)) {
            return result;
        }
        const auto sourceIt = view.nodeIndices.find(sourceId);
        const auto targetIt = view.nodeIndices.find(targetId);
        if (sourceIt == view.nodeIndices.end() || targetIt == view.nodeIndices.end()) {
            result.message = "Source or target node is missing or has failed.";
            return result;
        }

        detail::DijkstraAdjacency adjacency;
        if (!detail::buildDijkstraAdjacency(graph, view, adjacency, result.message)) {
            return result;
        }

        const detail::DijkstraTree tree =
            detail::runDijkstra(adjacency, sourceIt->second);
        result.success = true;
        if (!std::isfinite(tree.dist[targetIt->second])) {
            result.message = "Target is not reachable from source.";
            return result;
        }

        result.reachable = true;
        result.distanceKm = tree.dist[targetIt->second];
        for (std::size_t node = targetIt->second; node != detail::kNoIndex;
            node = tree.prevNode[node]) {
            result.nodeIds.push_back(view.nodes[node]->id);
            if (tree.prevEdge[node] != detail::kNoIndex) {
                result.edgeIds.push_back(view.edges[tree.prevEdge[node]]->id);
            }
        }
        std::reverse(result.nodeIds.begin(), result.nodeIds.end());
        std::reverse(result.edgeIds.begin(), result.edgeIds.end());
        result.message = "Shortest path found.";
        return result;
    }

    struct DistanceMapResult {
        bool success = false;
        std::string sourceId;
        // Chi chua cac dinh toi duoc tu source (ke ca chinh source, khoang cach 0).
        std::unordered_map<std::string, double> distanceKm;
        std::string message;
    };

    inline DistanceMapResult computeShortestDistances(
        const GraphDataset& graph,
        const std::vector<std::string>& operatingEdgeIds,
        const std::string& sourceId,
        const std::vector<Fault>& faults = {}) {
        DistanceMapResult result;
        result.sourceId = sourceId;

        detail::OperationalGraphView view;
        if (!detail::buildOperationalGraphView(
            graph, operatingEdgeIds, faults, view, result.message)) {
            return result;
        }
        const auto sourceIt = view.nodeIndices.find(sourceId);
        if (sourceIt == view.nodeIndices.end()) {
            result.message = "Source node is missing or has failed.";
            return result;
        }

        detail::DijkstraAdjacency adjacency;
        if (!detail::buildDijkstraAdjacency(graph, view, adjacency, result.message)) {
            return result;
        }

        const detail::DijkstraTree tree =
            detail::runDijkstra(adjacency, sourceIt->second);
        for (std::size_t node = 0; node < tree.dist.size(); ++node) {
            if (std::isfinite(tree.dist[node])) {
                result.distanceKm[view.nodes[node]->id] = tree.dist[node];
            }
        }
        result.success = true;
        result.message = "Shortest distances computed.";
        return result;
    }

    struct RepairRoute {
        bool success = false;
        bool found = false;
        std::string depotId;
        std::string faultTargetId;
        std::string arrivalNodeId;  // dau gan kho hon cua canh hong (hoac chinh dinh hong)
        double distanceKm = 0.0;
        std::vector<std::string> nodeIds;
        std::vector<std::string> edgeIds;
        std::string message;
    };

    // faultTargetId la id canh hoac id dinh bi su co. Doi sua chua di tren toan bo
    // do thi (khong ap dung faults) va den dau gan hon cua canh hong.
    inline RepairRoute planRepairRoute(const GraphDataset& graph,
        const std::string& depotId,
        const std::string& faultTargetId) {
        RepairRoute route;
        route.depotId = depotId;
        route.faultTargetId = faultTargetId;

        std::vector<std::string> allEdgeIds;
        allEdgeIds.reserve(graph.edges.size());
        for (const Edge& edge : graph.edges) {
            allEdgeIds.push_back(edge.id);
        }

        detail::OperationalGraphView view;
        if (!detail::buildOperationalGraphView(
            graph, allEdgeIds, {}, view, route.message)) {
            return route;
        }
        const auto depotIt = view.nodeIndices.find(depotId);
        if (depotIt == view.nodeIndices.end()) {
            route.message = "Depot node does not exist.";
            return route;
        }

        std::vector<std::string> targets;
        for (const Edge& edge : graph.edges) {
            if (edge.id == faultTargetId) {
                targets = { edge.from, edge.to };
                break;
            }
        }
        if (targets.empty()) {
            targets = { faultTargetId };
        }

        detail::DijkstraAdjacency adjacency;
        if (!detail::buildDijkstraAdjacency(graph, view, adjacency, route.message)) {
            return route;
        }
        const detail::DijkstraTree tree =
            detail::runDijkstra(adjacency, depotIt->second);

        std::size_t best = detail::kNoIndex;
        bool anyTargetExists = false;
        for (const std::string& targetId : targets) {
            const auto it = view.nodeIndices.find(targetId);
            if (it == view.nodeIndices.end()) {
                continue;
            }
            anyTargetExists = true;
            if (std::isfinite(tree.dist[it->second]) &&
                (best == detail::kNoIndex || tree.dist[it->second] < tree.dist[best])) {
                best = it->second;
            }
        }
        if (!anyTargetExists) {
            route.message = "Fault target does not exist.";
            return route;
        }

        route.success = true;
        if (best == detail::kNoIndex) {
            route.message = "Fault target is not reachable from the depot.";
            return route;
        }

        route.found = true;
        route.arrivalNodeId = view.nodes[best]->id;
        route.distanceKm = tree.dist[best];
        for (std::size_t node = best; node != detail::kNoIndex; node = tree.prevNode[node]) {
            route.nodeIds.push_back(view.nodes[node]->id);
            if (tree.prevEdge[node] != detail::kNoIndex) {
                route.edgeIds.push_back(view.edges[tree.prevEdge[node]]->id);
            }
        }
        std::reverse(route.nodeIds.begin(), route.nodeIds.end());
        std::reverse(route.edgeIds.begin(), route.edgeIds.end());
        route.message = "Repair route planned.";
        return route;
    }

}  // namespace power_grid

#endif  // POWER_GRID_DIJKSTRA_H
