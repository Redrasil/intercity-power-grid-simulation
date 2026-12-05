#ifndef POWER_GRID_KRUSKAL_H
#define POWER_GRID_KRUSKAL_H

#include "graph.h"

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <string>
#include <unordered_map>
#include <vector>

namespace power_grid {

struct MSTResult {
    bool success = false;
    bool requiredEdgesValid = true;
    double totalWeight = 0.0;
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

inline MSTResult findMinimumSpanningTree(const Graph& graph) {
    MSTResult result;
    const auto& vertices = graph.vertices();
    const auto& allEdges = graph.edges();
    const std::size_t vertexCount = vertices.size();

    if (vertexCount == 0) {
        result.message = "Cannot build a spanning tree for an empty graph.";
        return result;
    }

    std::unordered_map<VertexId, std::size_t> vertexIndices;
    vertexIndices.reserve(vertexCount);
    for (std::size_t index = 0; index < vertexCount; ++index) {
        vertexIndices.emplace(vertices[index].id, index);
    }

    detail::DisjointSet sets(vertexCount);

    const auto edgeOrder = [](const Edge& left, const Edge& right) {
        if (left.weight != right.weight) {
            return left.weight < right.weight;
        }
        return left.id < right.id;
    };

    std::vector<const Edge*> requiredEdges;
    std::vector<const Edge*> optionalEdges;
    requiredEdges.reserve(allEdges.size());
    optionalEdges.reserve(allEdges.size());
    for (const Edge& edge : allEdges) {
        (edge.required ? requiredEdges : optionalEdges).push_back(&edge);
    }
    std::sort(requiredEdges.begin(), requiredEdges.end(), edgeOrder);
    std::sort(optionalEdges.begin(), optionalEdges.end(), edgeOrder);

    const auto selectEdge = [&](const Edge& edge) {
        const auto from = vertexIndices.at(edge.from);
        const auto to = vertexIndices.at(edge.to);
        if (!sets.unite(from, to)) {
            return false;
        }
        result.edges.push_back(edge);
        result.totalWeight += edge.weight;
        return true;
    };

    for (const Edge* edge : requiredEdges) {
        if (!selectEdge(*edge)) {
            result.requiredEdgesValid = false;
            result.components = sets.components();
            result.message = "Required edges form a cycle; no spanning tree can satisfy them.";
            return result;
        }
    }

    for (const Edge* edge : optionalEdges) {
        if (result.edges.size() == vertexCount - 1) {
            break;
        }
        selectEdge(*edge);
    }

    result.components = sets.components();
    result.success = result.edges.size() == vertexCount - 1;
    result.message = result.success
                         ? "Minimum spanning tree found."
                         : "The graph is disconnected; only a minimum spanning forest was found.";
    return result;
}

}  // namespace power_grid

#endif  // POWER_GRID_KRUSKAL_H
