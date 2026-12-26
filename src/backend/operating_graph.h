#ifndef POWER_GRID_OPERATING_GRAPH_H
#define POWER_GRID_OPERATING_GRAPH_H

#include "graph.h"

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace power_grid {
namespace detail {

struct OperationalGraphView {
    std::vector<const Node*> nodes;
    std::vector<const Edge*> edges;
    std::unordered_map<std::string, std::size_t> nodeIndices;
    std::unordered_map<std::string, const Edge*> edgesById;
};

inline bool buildOperationalGraphView(
    const GraphDataset& graph,
    const std::vector<std::string>& operatingEdgeIds,
    const std::vector<Fault>& faults,
    OperationalGraphView& view,
    std::string& error) {
    view = OperationalGraphView{};
    error.clear();

    std::unordered_map<std::string, std::size_t> allNodeIndices;
    allNodeIndices.reserve(graph.nodes.size());
    for (std::size_t index = 0; index < graph.nodes.size(); ++index) {
        const std::string& id = graph.nodes[index].id;
        if (id.empty() || !allNodeIndices.emplace(id, index).second) {
            error = "Node IDs must be non-empty and unique.";
            return false;
        }
    }

    view.edgesById.reserve(graph.edges.size());
    for (const Edge& edge : graph.edges) {
        if (edge.id.empty() || !view.edgesById.emplace(edge.id, &edge).second) {
            error = "Edge IDs must be non-empty and unique.";
            return false;
        }
        if (edge.from.empty() || edge.to.empty() || edge.from == edge.to ||
            allNodeIndices.count(edge.from) == 0 ||
            allNodeIndices.count(edge.to) == 0) {
            error = "Every edge must connect two different existing nodes.";
            return false;
        }
    }

    std::unordered_set<std::string> failedEdgeIds;
    std::unordered_set<std::string> failedNodeIds;
    std::unordered_set<std::string> faultKeys;
    for (const Fault& fault : faults) {
        if (fault.targetId.empty()) {
            error = "Fault target IDs must not be empty.";
            return false;
        }

        std::string key;
        switch (fault.type) {
        case FaultType::EDGE:
            if (view.edgesById.count(fault.targetId) == 0) {
                error = "Every edge fault must refer to an existing edge.";
                return false;
            }
            key = "E:" + fault.targetId;
            failedEdgeIds.insert(fault.targetId);
            break;
        case FaultType::NODE:
            if (allNodeIndices.count(fault.targetId) == 0) {
                error = "Every node fault must refer to an existing node.";
                return false;
            }
            key = "N:" + fault.targetId;
            failedNodeIds.insert(fault.targetId);
            break;
        default:
            error = "Fault type is not supported.";
            return false;
        }

        if (!faultKeys.insert(key).second) {
            error = "Fault records must not be duplicated.";
            return false;
        }
    }

    std::unordered_set<std::string> selectedEdgeIds;
    selectedEdgeIds.reserve(operatingEdgeIds.size());
    for (const std::string& id : operatingEdgeIds) {
        if (id.empty() || !selectedEdgeIds.insert(id).second) {
            error = "Operating edge IDs must be non-empty and unique.";
            return false;
        }
        if (view.edgesById.count(id) == 0) {
            error = "Every operating edge ID must refer to an existing edge.";
            return false;
        }
    }

    view.nodes.reserve(graph.nodes.size());
    view.nodeIndices.reserve(graph.nodes.size());
    for (const Node& node : graph.nodes) {
        if (failedNodeIds.count(node.id) == 0) {
            const std::size_t index = view.nodes.size();
            view.nodeIndices.emplace(node.id, index);
            view.nodes.push_back(&node);
        }
    }

    view.edges.reserve(operatingEdgeIds.size());
    for (const std::string& id : operatingEdgeIds) {
        const Edge* edge = view.edgesById.at(id);
        if (failedEdgeIds.count(id) > 0 ||
            view.nodeIndices.count(edge->from) == 0 ||
            view.nodeIndices.count(edge->to) == 0) {
            continue;
        }
        view.edges.push_back(edge);
    }

    return true;
}

}  // namespace detail
}  // namespace power_grid

#endif  // POWER_GRID_OPERATING_GRAPH_H
