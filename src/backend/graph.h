#ifndef POWER_GRID_GRAPH_H
#define POWER_GRID_GRAPH_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace power_grid {

using VertexId = int;
using EdgeId = std::size_t;

struct Vertex {
    VertexId id;
    std::string name;
    double x;
    double y;
};

struct Edge {
    EdgeId id;
    VertexId from;
    VertexId to;
    double weight;
    bool required;
};

class Graph {
public:
    void addVertex(VertexId id, std::string name, double x = 0.0, double y = 0.0) {
        if (hasVertex(id)) {
            throw std::invalid_argument("Vertex IDs must be unique.");
        }
        if (!std::isfinite(x) || !std::isfinite(y)) {
            throw std::invalid_argument("Vertex coordinates must be finite.");
        }

        vertices_.push_back(Vertex{id, std::move(name), x, y});
    }

    EdgeId addEdge(VertexId from, VertexId to, double weight, bool required = false) {
        if (from == to) {
            throw std::invalid_argument("Self-loops are not supported.");
        }
        if (!hasVertex(from) || !hasVertex(to)) {
            throw std::invalid_argument("Both edge endpoints must exist in the graph.");
        }
        if (!std::isfinite(weight) || weight <= 0.0) {
            throw std::invalid_argument("Edge weight must be a positive finite number.");
        }

        const EdgeId id = nextEdgeId_++;
        edges_.push_back(Edge{id, from, to, weight, required});
        return id;
    }

    void setEdgeRequired(EdgeId id, bool required) {
        auto edge = std::find_if(edges_.begin(), edges_.end(),
                                 [id](const Edge& candidate) { return candidate.id == id; });
        if (edge == edges_.end()) {
            throw std::out_of_range("Edge ID was not found.");
        }
        edge->required = required;
    }

    bool removeEdge(EdgeId id) {
        const auto oldSize = edges_.size();
        edges_.erase(std::remove_if(edges_.begin(), edges_.end(),
                                    [id](const Edge& edge) { return edge.id == id; }),
                     edges_.end());
        return edges_.size() != oldSize;
    }

    bool removeVertex(VertexId id) {
        const auto oldSize = vertices_.size();
        vertices_.erase(std::remove_if(vertices_.begin(), vertices_.end(),
                                       [id](const Vertex& vertex) { return vertex.id == id; }),
                        vertices_.end());
        if (vertices_.size() == oldSize) {
            return false;
        }

        edges_.erase(std::remove_if(edges_.begin(), edges_.end(),
                                    [id](const Edge& edge) {
                                        return edge.from == id || edge.to == id;
                                    }),
                     edges_.end());
        return true;
    }

    bool hasVertex(VertexId id) const {
        return std::any_of(vertices_.begin(), vertices_.end(),
                           [id](const Vertex& vertex) { return vertex.id == id; });
    }

    const Vertex& vertex(VertexId id) const {
        const auto found = std::find_if(vertices_.begin(), vertices_.end(),
                                        [id](const Vertex& candidate) {
                                            return candidate.id == id;
                                        });
        if (found == vertices_.end()) {
            throw std::out_of_range("Vertex ID was not found.");
        }
        return *found;
    }

    const std::vector<Vertex>& vertices() const noexcept {
        return vertices_;
    }

    const std::vector<Edge>& edges() const noexcept {
        return edges_;
    }

private:
    std::vector<Vertex> vertices_;
    std::vector<Edge> edges_;
    EdgeId nextEdgeId_ = 0;
};

}  // namespace power_grid

#endif  // POWER_GRID_GRAPH_H
