#ifndef POWER_GRID_MAX_FLOW_H
#define POWER_GRID_MAX_FLOW_H

#include "operating_graph.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <queue>
#include <string>
#include <unordered_map>
#include <vector>

namespace power_grid {

enum class CitySupplyStatus {
    NONE,
    PARTIAL,
    FULL
};

struct CityFlowResult {
    std::string cityId;
    double deliveredMW = 0.0;
    double demandMW = 0.0;
    CitySupplyStatus status = CitySupplyStatus::NONE;
};

struct MaxFlowResult {
    bool success = false;
    double totalDeliveredMW = 0.0;
    double totalDemandMW = 0.0;
    double unmetDemandMW = 0.0;
    double minCutCapacityMW = 0.0;
    std::vector<CityFlowResult> cityFlows;
    std::vector<std::string> minCutTransmissionEdgeIds;
    std::vector<std::string> minCutPlantIds;
    std::vector<std::string> minCutCityIds;
    std::string message;
};

inline MaxFlowResult calculateMaximumFlow(
    const GraphDataset& graph,
    const std::vector<std::string>& operatingEdgeIds,
    const std::vector<Fault>& faults = {}) {
    MaxFlowResult result;

    detail::OperationalGraphView view;
    if (!detail::buildOperationalGraphView(
            graph, operatingEdgeIds, faults, view, result.message)) {
        return result;
    }

    constexpr double kEpsilon = 1e-9;
    struct ResidualArc {
        std::size_t to;
        std::size_t reverseIndex;
        double residualCapacity;
    };
    struct ArcReference {
        std::size_t from;
        std::size_t arcIndex;
        double originalCapacity;
    };
    enum class CutArcType {
        TRANSMISSION,
        PLANT_SUPPLY,
        CITY_DEMAND
    };
    struct CutArc {
        std::size_t from;
        std::size_t to;
        double capacity;
        bool undirected;
        CutArcType type;
        std::string id;
    };

    const std::size_t source = view.nodes.size();
    const std::size_t sink = source + 1;
    std::vector<std::vector<ResidualArc>> residualGraph(sink + 1);
    std::vector<CutArc> cutArcs;
    std::unordered_map<std::string, ArcReference> citySinkArcs;

    const auto addDirectedArc = [&](std::size_t from,
                                    std::size_t to,
                                    double capacity,
                                    CutArcType type,
                                    const std::string& id) {
        const std::size_t forwardIndex = residualGraph[from].size();
        const std::size_t reverseIndex = residualGraph[to].size();
        residualGraph[from].push_back({ to, reverseIndex, capacity });
        residualGraph[to].push_back({ from, forwardIndex, 0.0 });
        cutArcs.push_back({ from, to, capacity, false, type, id });
        return ArcReference{ from, forwardIndex, capacity };
    };

    const auto addUndirectedArc = [&](std::size_t left,
                                      std::size_t right,
                                      double capacity,
                                      const std::string& id) {
        const std::size_t leftIndex = residualGraph[left].size();
        const std::size_t rightIndex = residualGraph[right].size();
        // Starting both residual directions at capacity enforces one shared line limit.
        residualGraph[left].push_back({ right, rightIndex, capacity });
        residualGraph[right].push_back({ left, leftIndex, capacity });
        cutArcs.push_back(
            { left, right, capacity, true, CutArcType::TRANSMISSION, id });
    };

    for (const Node* node : view.nodes) {
        if (!std::isfinite(node->supplyMW) || node->supplyMW < 0.0 ||
            !std::isfinite(node->demandMW) || node->demandMW < 0.0) {
            result.message = "Node supply and demand must be non-negative and finite.";
            return result;
        }
    }
    for (const Node& node : graph.nodes) {
        if (node.type == NodeType::CITY) {
            if (!std::isfinite(node.demandMW) || node.demandMW < 0.0 ||
                !std::isfinite(result.totalDemandMW + node.demandMW)) {
                result.message = "Total city demand must be finite and non-negative.";
                return result;
            }
            result.totalDemandMW += node.demandMW;
        }
    }

    for (const Node* node : view.nodes) {
        if (node->type == NodeType::PLANT) {
            addDirectedArc(
                source,
                view.nodeIndices.at(node->id),
                node->supplyMW,
                CutArcType::PLANT_SUPPLY,
                node->id);
        }
    }

    std::vector<const Edge*> sortedEdges = view.edges;
    std::sort(sortedEdges.begin(), sortedEdges.end(),
              [](const Edge* left, const Edge* right) {
                  return left->id < right->id;
              });
    for (const Edge* edge : sortedEdges) {
        if (!std::isfinite(edge->capacityMW) || edge->capacityMW < 0.0) {
            result.message = "Transmission capacities must be non-negative and finite.";
            return result;
        }
        const std::size_t from = view.nodeIndices.at(edge->from);
        const std::size_t to = view.nodeIndices.at(edge->to);
        if (graph.directed) {
            addDirectedArc(
                from, to, edge->capacityMW, CutArcType::TRANSMISSION, edge->id);
        } else {
            addUndirectedArc(from, to, edge->capacityMW, edge->id);
        }
    }

    for (const Node* node : view.nodes) {
        if (node->type == NodeType::CITY) {
            citySinkArcs.emplace(
                node->id,
                addDirectedArc(
                    view.nodeIndices.at(node->id),
                    sink,
                    node->demandMW,
                    CutArcType::CITY_DEMAND,
                    node->id));
        }
    }

    std::vector<std::size_t> parentNode(sink + 1);
    std::vector<std::size_t> parentArc(sink + 1);
    const std::size_t noParent = std::numeric_limits<std::size_t>::max();
    while (true) {
        std::fill(parentNode.begin(), parentNode.end(), noParent);
        std::queue<std::size_t> pending;
        parentNode[source] = source;
        pending.push(source);

        while (!pending.empty() && parentNode[sink] == noParent) {
            const std::size_t from = pending.front();
            pending.pop();
            for (std::size_t arcIndex = 0;
                 arcIndex < residualGraph[from].size();
                 ++arcIndex) {
                const ResidualArc& arc = residualGraph[from][arcIndex];
                if (arc.residualCapacity <= kEpsilon ||
                    parentNode[arc.to] != noParent) {
                    continue;
                }
                parentNode[arc.to] = from;
                parentArc[arc.to] = arcIndex;
                pending.push(arc.to);
                if (arc.to == sink) {
                    break;
                }
            }
        }

        if (parentNode[sink] == noParent) {
            break;
        }

        double augmentation = std::numeric_limits<double>::infinity();
        for (std::size_t node = sink; node != source; node = parentNode[node]) {
            augmentation = std::min(
                augmentation,
                residualGraph[parentNode[node]][parentArc[node]].residualCapacity);
        }
        if (!std::isfinite(augmentation) || augmentation <= kEpsilon ||
            !std::isfinite(result.totalDeliveredMW + augmentation)) {
            result.message = "Maximum-flow augmentation exceeded the supported range.";
            return result;
        }

        for (std::size_t node = sink; node != source; node = parentNode[node]) {
            const std::size_t from = parentNode[node];
            const std::size_t arcIndex = parentArc[node];
            ResidualArc& arc = residualGraph[from][arcIndex];
            ResidualArc& reverse = residualGraph[arc.to][arc.reverseIndex];
            arc.residualCapacity -= augmentation;
            if (arc.residualCapacity < kEpsilon) {
                arc.residualCapacity = 0.0;
            }
            reverse.residualCapacity += augmentation;
        }
        result.totalDeliveredMW += augmentation;
    }

    for (const Node& node : graph.nodes) {
        if (node.type != NodeType::CITY) {
            continue;
        }

        CityFlowResult city;
        city.cityId = node.id;
        city.demandMW = node.demandMW;
        const auto arc = citySinkArcs.find(node.id);
        if (arc != citySinkArcs.end()) {
            const ArcReference& reference = arc->second;
            const double residual =
                residualGraph[reference.from][reference.arcIndex].residualCapacity;
            city.deliveredMW =
                std::max(0.0, reference.originalCapacity - residual);
        }
        if (city.demandMW <= kEpsilon ||
            city.deliveredMW + kEpsilon >= city.demandMW) {
            city.status = CitySupplyStatus::FULL;
        } else if (city.deliveredMW <= kEpsilon) {
            city.status = CitySupplyStatus::NONE;
        } else {
            city.status = CitySupplyStatus::PARTIAL;
        }
        result.cityFlows.push_back(city);
    }

    result.unmetDemandMW =
        std::max(0.0, result.totalDemandMW - result.totalDeliveredMW);

    std::vector<bool> sourceSide(sink + 1, false);
    std::queue<std::size_t> reachable;
    sourceSide[source] = true;
    reachable.push(source);
    while (!reachable.empty()) {
        const std::size_t from = reachable.front();
        reachable.pop();
        for (const ResidualArc& arc : residualGraph[from]) {
            if (arc.residualCapacity > kEpsilon && !sourceSide[arc.to]) {
                sourceSide[arc.to] = true;
                reachable.push(arc.to);
            }
        }
    }

    for (const CutArc& arc : cutArcs) {
        const bool crossesCut = arc.undirected
                                    ? sourceSide[arc.from] != sourceSide[arc.to]
                                    : sourceSide[arc.from] && !sourceSide[arc.to];
        if (!crossesCut) {
            continue;
        }
        if (!std::isfinite(result.minCutCapacityMW + arc.capacity)) {
            result.message = "Minimum-cut capacity exceeds the supported range.";
            return result;
        }
        result.minCutCapacityMW += arc.capacity;
        switch (arc.type) {
        case CutArcType::TRANSMISSION:
            result.minCutTransmissionEdgeIds.push_back(arc.id);
            break;
        case CutArcType::PLANT_SUPPLY:
            result.minCutPlantIds.push_back(arc.id);
            break;
        case CutArcType::CITY_DEMAND:
            result.minCutCityIds.push_back(arc.id);
            break;
        }
    }

    std::sort(result.minCutTransmissionEdgeIds.begin(),
              result.minCutTransmissionEdgeIds.end());
    std::sort(result.minCutPlantIds.begin(), result.minCutPlantIds.end());
    std::sort(result.minCutCityIds.begin(), result.minCutCityIds.end());
    result.success = true;
    result.message = "Edmonds-Karp maximum flow completed.";
    return result;
}

}  // namespace power_grid

#endif  // POWER_GRID_MAX_FLOW_H
