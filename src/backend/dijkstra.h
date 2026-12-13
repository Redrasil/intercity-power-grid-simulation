#ifndef POWER_GRID_DIJKSTRA_H
#define POWER_GRID_DIJKSTRA_H

#include "operating_graph.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <queue>
#include <string>
#include <utility>
#include <vector>

namespace power_grid {

    struct ShortestPathResult {
        bool success = false;
        bool reachable = false;
        double totalLengthKm = 0.0;
        std::string startNodeId;
        std::string targetNodeId;
        std::vector<std::string> pathNodeIds;
        std::vector<std::string> pathEdgeIds;
        std::string message;
    };

    // Tìm đường đi ngắn nhất từ trạm startNodeId đến trạm targetNodeId
    inline ShortestPathResult findShortestPath(
        const GraphDataset& graph,
        const std::vector<std::string>& operatingEdgeIds,
        const std::string& startNodeId,
        const std::string& targetNodeId,
        const std::vector<Fault>& faults = {}) {
        ShortestPathResult result;
        result.startNodeId = startNodeId;
        result.targetNodeId = targetNodeId;

        if (startNodeId.empty() || targetNodeId.empty()) {
            result.message = "Start and target node IDs must not be empty.";
            return result;
        }

        detail::OperationalGraphView view;
        if (!detail::buildOperationalGraphView(
            graph, operatingEdgeIds, faults, view, result.message)) {
            return result;
        }

        bool startExists = false;
        bool targetExists = false;
        for (const Node& node : graph.nodes) {
            if (node.id == startNodeId) {
                startExists = true;
            }
            if (node.id == targetNodeId) {
                targetExists = true;
            }
        }
        if (!startExists || !targetExists) {
            result.message = "Start and target node IDs must refer to existing nodes.";
            return result;
        }

        const auto startIt = view.nodeIndices.find(startNodeId);
        const auto targetIt = view.nodeIndices.find(targetNodeId);
        if (startIt == view.nodeIndices.end() || targetIt == view.nodeIndices.end()) {
            result.success = true;
            result.reachable = false;
            result.message = "Start or target node is currently offline due to a fault.";
            return result;
        }

        for (const Edge* edge : view.edges) {
            if (!std::isfinite(edge->lengthKm) || edge->lengthKm < 0.0) {
                result.message = "Edge lengths must be non-negative and finite.";
                return result;
            }
        }

        // Dựng danh sách kề từ các cạnh đang vận hành (đã lọc bỏ cạnh/đỉnh hỏng)
        struct AdjacentEdge {
            std::size_t neighbor;
            std::string edgeId;
            double lengthKm;
        };

        const std::size_t nodeCount = view.nodes.size();
        std::vector<std::vector<AdjacentEdge>> adjacency(nodeCount);
        for (const Edge* edge : view.edges) {
            const std::size_t from = view.nodeIndices.at(edge->from);
            const std::size_t to = view.nodeIndices.at(edge->to);
            adjacency[from].push_back({ to, edge->id, edge->lengthKm });
            if (!graph.directed) {
                adjacency[to].push_back({ from, edge->id, edge->lengthKm });
            }
        }

        for (auto& neighbors : adjacency) {
            std::sort(neighbors.begin(), neighbors.end(),
                [](const AdjacentEdge& left, const AdjacentEdge& right) {
                    return left.edgeId < right.edgeId;
                });
        }

        // --- BƯỚC 1: KHỞI TẠO KHOẢNG CÁCH & HÀNG ĐỢI ƯU TIÊN ---
        const std::size_t startIndex = startIt->second;
        const std::size_t targetIndex = targetIt->second;
        const double kInfinity = std::numeric_limits<double>::infinity();
        const std::size_t kNoParent = std::numeric_limits<std::size_t>::max();

        std::vector<double> dist(nodeCount, kInfinity);
        std::vector<std::size_t> parentNode(nodeCount, kNoParent);
        std::vector<std::string> parentEdgeId(nodeCount);
        dist[startIndex] = 0.0;

        using QueueEntry = std::pair<double, std::size_t>;
        std::priority_queue<QueueEntry,
            std::vector<QueueEntry>,
            std::greater<QueueEntry>> pq;
        pq.push({ 0.0, startIndex });

        // --- BƯỚC 2 & 3: CHỌN ĐỈNH MIN VÀ CẬP NHẬT ĐỈNH KỀ ---
        while (!pq.empty()) {
            const double currentDist = pq.top().first;
            const std::size_t u = pq.top().second;
            pq.pop();

            if (currentDist > dist[u]) {
                continue;
            }
            if (u == targetIndex) {
                break;
            }

            for (const AdjacentEdge& edge : adjacency[u]) {
                const double candidateDist = dist[u] + edge.lengthKm;
                if (candidateDist < dist[edge.neighbor]) {
                    dist[edge.neighbor] = candidateDist;
                    parentNode[edge.neighbor] = u;
                    parentEdgeId[edge.neighbor] = edge.edgeId;
                    pq.push({ candidateDist, edge.neighbor });
                }
            }
        }

        // --- BƯỚC 4: TRUY VẾT LỘ TRÌNH ĐỈNH VÀ CẠNH ---
        if (!std::isfinite(dist[targetIndex])) {
            result.success = true;
            result.reachable = false;
            result.message = "No operational path exists between start and target nodes.";
            return result;
        }

        std::vector<std::string> nodes;
        std::vector<std::string> edges;
        for (std::size_t curr = targetIndex;
            curr != kNoParent;
            curr = parentNode[curr]) {
            nodes.push_back(view.nodes[curr]->id);
            if (parentNode[curr] != kNoParent) {
                edges.push_back(parentEdgeId[curr]);
            }
        }
        std::reverse(nodes.begin(), nodes.end());
        std::reverse(edges.begin(), edges.end());

        result.success = true;
        result.reachable = true;
        result.totalLengthKm = dist[targetIndex];
        result.pathNodeIds = std::move(nodes);
        result.pathEdgeIds = std::move(edges);
        result.message = "Shortest path found.";
        return result;
    }

    // Hàm mở rộng: Tìm đường ngắn nhất từ trạm xuất phát đến đầu mút gần hơn của tuyến dây bị đứt
    inline ShortestPathResult findShortestPathToEdge(
        const GraphDataset& graph,
        const std::vector<std::string>& operatingEdgeIds,
        const std::string& startNodeId,
        const std::string& targetEdgeId,
        const std::vector<Fault>& faults = {}) {
        ShortestPathResult result;
        result.startNodeId = startNodeId;

        if (targetEdgeId.empty()) {
            result.message = "Target edge ID must not be empty.";
            return result;
        }

        const Edge* targetEdge = nullptr;
        for (const Edge& edge : graph.edges) {
            if (edge.id == targetEdgeId) {
                targetEdge = &edge;
                break;
            }
        }
        if (targetEdge == nullptr) {
            result.message = "Target edge ID must refer to an existing edge.";
            return result;
        }

        const ShortestPathResult pathToFrom = findShortestPath(
            graph, operatingEdgeIds, startNodeId, targetEdge->from, faults);
        if (!pathToFrom.success) {
            return pathToFrom;
        }

        const ShortestPathResult pathToTo = findShortestPath(
            graph, operatingEdgeIds, startNodeId, targetEdge->to, faults);
        if (!pathToTo.success) {
            return pathToTo;
        }

        if (!pathToFrom.reachable && !pathToTo.reachable) {
            result.success = true;
            result.reachable = false;
            result.message = "Neither endpoint of the target edge is reachable.";
            return result;
        }
        if (pathToFrom.reachable && !pathToTo.reachable) {
            return pathToFrom;
        }
        if (!pathToFrom.reachable && pathToTo.reachable) {
            return pathToTo;
        }

        if (pathToFrom.totalLengthKm != pathToTo.totalLengthKm) {
            return pathToFrom.totalLengthKm < pathToTo.totalLengthKm
                ? pathToFrom
                : pathToTo;
        }
        return pathToFrom.targetNodeId <= pathToTo.targetNodeId
            ? pathToFrom
            : pathToTo;
    }

}  // namespace power_grid

#endif  // POWER_GRID_DIJKSTRA_H