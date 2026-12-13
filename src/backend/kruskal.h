#ifndef POWER_GRID_KRUSKAL_H
#define POWER_GRID_KRUSKAL_H

#include "graph.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numeric>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace power_grid {

struct MSTResult {
    bool success = false;
    bool isSpanningTree = false;
    bool requiredEdgesValid = true;
    std::int64_t totalConstructionCost = 0;
    std::size_t components = 0;
    std::vector<Edge> edges;
    std::string message;
};

namespace detail {

class DisjointSet {
public:
    explicit DisjointSet(std::size_t size) : parent_(size), rank_(size, 0), components_(size) {
        std::iota(parent_.begin(), parent_.end(), 0);
    }

    bool unite(std::size_t left, std::size_t right) {
        left = find(left);
        right = find(right);
        if (left == right) {
            return false;
        }

        if (rank_[left] < rank_[right]) {
            std::swap(left, right);
        }
        parent_[right] = left;
        if (rank_[left] == rank_[right]) {
            ++rank_[left];
        }
        --components_;
        return true;
    }

    std::size_t components() const noexcept {
        return components_;
    }

private:
    std::size_t find(std::size_t item) {
        if (parent_[item] != item) {
            parent_[item] = find(parent_[item]);
        }
        return parent_[item];
    }

    std::vector<std::size_t> parent_;
    std::vector<std::size_t> rank_;
    std::size_t components_;
};

}  // namespace detail

inline MSTResult findMinimumSpanningTree(const GraphDataset& graph) {
    MSTResult result;
    const std::size_t nodeCount = graph.nodes.size();
    const auto& allEdges = graph.edges;

    if (nodeCount == 0) {
        result.message = "Cannot build a spanning tree for an empty graph.";
        return result;
    }
    if (graph.directed) {
        result.message = "Kruskal requires an undirected graph.";
        return result;
    }

    std::unordered_map<std::string, std::size_t> nodeIndices;
    nodeIndices.reserve(nodeCount);
    for (std::size_t index = 0; index < nodeCount; ++index) {
        const std::string& id = graph.nodes[index].id;
        if (id.empty() || !nodeIndices.emplace(id, index).second) {
            result.message = "Node IDs must be non-empty and unique.";
            return result;
        }
    }

    std::unordered_map<std::string, const Edge*> edgesById;
    edgesById.reserve(allEdges.size());
    for (const Edge& edge : allEdges) {
        if (edge.id.empty() || !edgesById.emplace(edge.id, &edge).second) {
            result.message = "Edge IDs must be non-empty and unique.";
            return result;
        }
        if (edge.from.empty() || edge.to.empty() || edge.from == edge.to) {
            result.message = "Edges must connect two different nodes.";
            return result;
        }
        if (nodeIndices.count(edge.from) == 0 || nodeIndices.count(edge.to) == 0) {
            result.message = "Every edge endpoint must refer to an existing node.";
            return result;
        }
        if (edge.constructionCost < 0 ||
            !std::isfinite(edge.capacityMW) || edge.capacityMW < 0.0 ||
            !std::isfinite(edge.lengthKm) || edge.lengthKm < 0.0) {
            result.message = "Edge cost, capacity, and length must be non-negative and finite.";
            return result;
        }
    }

    std::unordered_set<std::string> requiredIds;
    std::vector<const Edge*> requiredEdges;
    std::vector<const Edge*> optionalEdges;
    requiredEdges.reserve(graph.requiredEdgeIds.size());
    optionalEdges.reserve(allEdges.size());
    for (const std::string& id : graph.requiredEdgeIds) {
        const auto edge = edgesById.find(id);
        if (id.empty() || edge == edgesById.end()) {
            result.requiredEdgesValid = false;
            result.message = "Every required edge ID must refer to an existing edge.";
            return result;
        }
        if (!requiredIds.insert(id).second) {
            result.requiredEdgesValid = false;
            result.message = "Required edge IDs must not be duplicated.";
            return result;
        }
        requiredEdges.push_back(edge->second);
    }

    for (const Edge& edge : allEdges) {
        if (requiredIds.count(edge.id) == 0) {
            optionalEdges.push_back(&edge);
        }
    }

    const auto byId = [](const Edge* left, const Edge* right) {
        return left->id < right->id;
    };
    const auto byCostThenId = [](const Edge* left, const Edge* right) {
        if (left->constructionCost != right->constructionCost) {
            return left->constructionCost < right->constructionCost;
        }
        return left->id < right->id;
    };
    std::sort(requiredEdges.begin(), requiredEdges.end(), byId);
    std::sort(optionalEdges.begin(), optionalEdges.end(), byCostThenId);

    detail::DisjointSet sets(nodeCount);
    bool costOverflow = false;
    const auto selectEdge = [&](const Edge& edge) {
        if (edge.constructionCost >
            std::numeric_limits<std::int64_t>::max() - result.totalConstructionCost) {
            costOverflow = true;
            return false;
        }

        const std::size_t from = nodeIndices.at(edge.from);
        const std::size_t to = nodeIndices.at(edge.to);
        if (!sets.unite(from, to)) {
            return false;
        }

        result.edges.push_back(edge);
        result.totalConstructionCost += edge.constructionCost;
        return true;
    };

    for (const Edge* edge : requiredEdges) {
        if (!selectEdge(*edge)) {
            result.components = sets.components();
            if (costOverflow) {
                result.message = "Total construction cost exceeds the supported range.";
            } else {
                result.requiredEdgesValid = false;
                result.message = "Required edges form a cycle; no spanning tree can satisfy them.";
            }
            return result;
        }
    }

    for (const Edge* edge : optionalEdges) {
        if (result.edges.size() == nodeCount - 1) {
            break;
        }
        selectEdge(*edge);
        if (costOverflow) {
            result.components = sets.components();
            result.message = "Total construction cost exceeds the supported range.";
            return result;
        }
    }

    result.components = sets.components();
    result.success = true;
    result.isSpanningTree = result.components == 1;
    result.message = result.isSpanningTree
                         ? "Minimum spanning tree found."
                         : "The graph is disconnected; minimum spanning forest found.";
    return result;
}

}  // namespace power_grid

#endif  // POWER_GRID_KRUSKAL_H
