#ifndef POWER_GRID_GRAPH_H
#define POWER_GRID_GRAPH_H

#include <cstdint>
#include <string>
#include <vector>

namespace power_grid {

enum class NodeType {
    PLANT,
    CITY,
    SUBSTATION
};

struct Node {
    std::string id;
    NodeType type{};
    std::string label;

    double latitude = 0.0;
    double longitude = 0.0;
    double normX = 0.0;
    double normY = 0.0;

    double supplyMW = 0.0;
    double demandMW = 0.0;
    std::uint64_t population = 0;
};

struct Edge {
    std::string id;
    std::string from;
    std::string to;

    std::int64_t constructionCost = 0;
    double capacityMW = 0.0;
    double lengthKm = 0.0;
};

enum class FaultType {
    EDGE,
    NODE
};

struct Fault {
    FaultType type{};
    std::string targetId;
};

struct GraphDataset {
    std::string name;
    bool directed = false;
    std::string operatingMode = "MST";
    std::int64_t redundancyBudget = 0;

    std::vector<Node> nodes;
    std::vector<Edge> edges;
    std::vector<Fault> faults;
    std::vector<std::string> maintenanceCandidates;
    // Runtime-only protected routes; this is not serialized by schema version 1.
    std::vector<std::string> requiredEdgeIds;
};

}  // namespace power_grid

#endif  // POWER_GRID_GRAPH_H
