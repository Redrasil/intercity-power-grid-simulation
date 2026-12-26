#include "../src/backend/connectivity.h"
#include "../src/backend/dijkstra.h"
#include "../src/backend/kruskal.h"
#include "../src/backend/maintenance.h"
#include "../src/backend/max_flow.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

void require(bool condition, const std::string& message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

std::vector<std::string> readRecords(const std::string& path) {
    std::ifstream input(path);
    require(input.good(), "could not open " + path);

    std::vector<std::string> records;
    std::string line;
    while (std::getline(input, line)) {
        const std::size_t comment = line.find('#');
        if (comment != std::string::npos) {
            line.erase(comment);
        }
        const std::size_t first = line.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) {
            continue;
        }
        const std::size_t last = line.find_last_not_of(" \t\r\n");
        records.push_back(line.substr(first, last - first + 1));
    }
    return records;
}

power_grid::GraphDataset readDataset(const std::string& path) {
    using namespace power_grid;
    const std::vector<std::string> records = readRecords(path);
    std::size_t cursor = 0;
    const auto next = [&]() {
        require(cursor < records.size(), "unexpected end of " + path);
        return std::istringstream(records[cursor++]);
    };

    GraphDataset graph;
    int schemaVersion = 0;
    {
        std::istringstream record = next();
        std::string key;
        record >> key >> schemaVersion;
        require(key == "GRID_DATASET" && schemaVersion == 1,
                "unsupported test dataset schema");
    }
    {
        std::istringstream record = next();
        std::string key;
        record >> key >> graph.name;
        require(key == "NAME", "expected NAME record");
    }
    {
        std::istringstream record = next();
        std::string key;
        int directed = 0;
        record >> key >> directed;
        require(key == "DIRECTED" && (directed == 0 || directed == 1),
                "expected DIRECTED record");
        graph.directed = directed != 0;
    }
    {
        std::istringstream record = next();
        std::string key;
        record >> key >> graph.operatingMode;
        require(key == "OPERATING_MODE", "expected OPERATING_MODE record");
    }
    {
        std::istringstream record = next();
        std::string key;
        record >> key >> graph.redundancyBudget;
        require(key == "REDUNDANCY_BUDGET", "expected REDUNDANCY_BUDGET record");
    }

    std::size_t count = 0;
    {
        std::istringstream record = next();
        std::string key;
        record >> key >> count;
        require(key == "NODES", "expected NODES record");
    }
    graph.nodes.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        std::istringstream record = next();
        Node node;
        std::string type;
        record >> node.id >> type >> node.label
               >> node.latitude >> node.longitude
               >> node.normX >> node.normY
               >> node.supplyMW >> node.demandMW >> node.population;
        require(static_cast<bool>(record), "invalid node record");
        if (type == "PLANT") {
            node.type = NodeType::PLANT;
        } else if (type == "CITY") {
            node.type = NodeType::CITY;
        } else if (type == "SUBSTATION") {
            node.type = NodeType::SUBSTATION;
        } else {
            require(false, "unknown node type in test data");
        }
        graph.nodes.push_back(node);
    }

    {
        std::istringstream record = next();
        std::string key;
        record >> key >> count;
        require(key == "EDGES", "expected EDGES record");
    }
    graph.edges.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        std::istringstream record = next();
        Edge edge;
        record >> edge.id >> edge.from >> edge.to
               >> edge.constructionCost >> edge.capacityMW >> edge.lengthKm;
        require(static_cast<bool>(record), "invalid edge record");
        graph.edges.push_back(edge);
    }

    {
        std::istringstream record = next();
        std::string key;
        record >> key >> count;
        require(key == "FAULTS", "expected FAULTS record");
    }
    graph.faults.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        std::istringstream record = next();
        std::string type;
        Fault fault;
        record >> type >> fault.targetId;
        if (type == "EDGE") {
            fault.type = FaultType::EDGE;
        } else if (type == "NODE") {
            fault.type = FaultType::NODE;
        } else {
            require(false, "unknown fault type in test data");
        }
        graph.faults.push_back(fault);
    }

    {
        std::istringstream record = next();
        std::string key;
        record >> key >> count;
        require(key == "MAINTENANCE_CANDIDATES",
                "expected MAINTENANCE_CANDIDATES record");
    }
    for (std::size_t index = 0; index < count; ++index) {
        std::istringstream record = next();
        std::string edgeId;
        record >> edgeId;
        graph.maintenanceCandidates.push_back(edgeId);
    }
    require(cursor == records.size(), "unexpected trailing dataset records");
    return graph;
}

std::vector<std::string> allEdgeIds(const power_grid::GraphDataset& graph) {
    std::vector<std::string> ids;
    ids.reserve(graph.edges.size());
    for (const power_grid::Edge& edge : graph.edges) {
        ids.push_back(edge.id);
    }
    return ids;
}

void testKruskalAndN1() {
    using namespace power_grid;
    const GraphDataset graph = readDataset(
        "docs/test_cases/test_case_1_sanity.txt");
    const MSTResult mst = findMinimumSpanningTree(graph);
    require(mst.success && mst.isSpanningTree, "case 1 MST should succeed");
    require(mst.totalConstructionCost == 13, "case 1 MST cost should be 13");

    std::vector<std::string> mstEdgeIds;
    for (const Edge& edge : mst.edges) {
        mstEdgeIds.push_back(edge.id);
    }
    const ConnectivityResult healthy =
        analyzeConnectivity(graph, mstEdgeIds);
    require(healthy.success && healthy.componentCount == 1,
            "healthy case 1 MST should be connected");
    require(healthy.bridgeEdgeIds.size() == 4,
            "every case 1 tree edge should be a bridge");

    const N1ReliabilityResult n1 =
        analyzeN1Reliability(graph, mstEdgeIds);
    require(n1.success && n1.testedEdgeCount == 4,
            "case 1 N-1 scan should test four healthy edges");
    require(n1.resilientFailureCount == 0 &&
                std::abs(n1.graphConnectedReliability) < 1e-12,
            "every case 1 MST edge failure should disconnect the graph");
    const std::vector<std::uint64_t> expectedBlackouts{
        45'000, 45'000, 35'000, 20'000
    };
    const std::vector<double> expectedUnreachableDemand{ 90.0, 90.0, 70.0, 40.0 };
    for (std::size_t index = 0; index < expectedBlackouts.size(); ++index) {
        require(n1.edgeImpacts[index].blackoutPopulation ==
                    expectedBlackouts[index],
                "case 1 N-1 blackout population mismatch");
        require(std::abs(n1.edgeImpacts[index].newlyUnreachableDemandMW -
                         expectedUnreachableDemand[index]) < 1e-9,
                "case 1 N-1 unreachable demand mismatch");
    }
}

void testTarjanAndFaultImpact() {
    using namespace power_grid;
    GraphDataset graph = readDataset(
        "docs/test_cases/test_case_4_multi_fault_maintenance.txt");
    const std::vector<std::string> edgeIds = allEdgeIds(graph);

    const ConnectivityResult healthy =
        analyzeConnectivity(graph, edgeIds);
    require(healthy.success && healthy.componentCount == 1,
            "healthy case 4 graph should be connected");
    const std::vector<std::string> expectedBridges{
        "E01", "E03", "E04", "E06", "E07", "E09", "E10", "E12", "E17"
    };
    require(healthy.bridgeEdgeIds == expectedBridges,
            "case 4 healthy bridge list mismatch");
    require(healthy.articulationNodeIds ==
                std::vector<std::string>{
                    "S_CENTRAL", "S_CORE", "S_EAST", "S_NORTH",
                    "S_SOUTH", "S_WEST"
                },
            "case 4 healthy articulation list mismatch");

    const ConnectivityResult afterFaults =
        analyzeConnectivity(graph, edgeIds, graph.faults);
    require(afterFaults.success && afterFaults.componentCount == 3,
            "case 4 faulted graph should have three components");
    require(afterFaults.blackoutPopulation == 45'000,
            "case 4 blackout population should be 45,000");
    require(afterFaults.bridgeEdgeIds ==
                std::vector<std::string>{
                    "E01", "E03", "E04", "E06", "E07",
                    "E09", "E10", "E12", "E13", "E16"
                },
            "case 4 faulted bridge list mismatch");
    require(afterFaults.articulationNodeIds ==
                std::vector<std::string>{
                    "S_CENTRAL", "S_CORE", "S_NORTH", "S_SOUTH"
                },
            "case 4 faulted articulation list mismatch");
}

void testMaximumFlow() {
    using namespace power_grid;
    const GraphDataset graph = readDataset(
        "docs/test_cases/test_case_3_bottleneck_overload.txt");
    const std::vector<std::string> edgeIds = allEdgeIds(graph);
    const ConnectivityResult connectivity =
        analyzeConnectivity(graph, edgeIds, graph.faults);
    require(connectivity.success &&
                connectivity.bridgeEdgeIds ==
                    std::vector<std::string>{ "E05", "E06", "E07", "E12" },
            "case 3 Tarjan bridge list mismatch");
    const N1ReliabilityResult n1 =
        analyzeN1Reliability(graph, edgeIds, graph.faults);
    require(n1.success && n1.testedEdgeCount == 12 &&
                n1.resilientFailureCount == 8 &&
                std::abs(n1.graphConnectedReliability - (8.0 / 12.0)) < 1e-12,
            "case 3 N-1 scan should preserve connectivity for 8 of 12 failures");
    require(n1.edgeImpacts[4].edgeId == "E05" &&
                n1.edgeImpacts[4].blackoutPopulation == 0,
            "case 3 plant-line failure should not blackout cities with alternate supply");

    const MaxFlowResult flow =
        calculateMaximumFlow(graph, edgeIds, graph.faults);
    require(flow.success, "case 3 max-flow should succeed");
    require(std::abs(flow.totalDeliveredMW - 155.0) < 1e-8,
            "case 3 max-flow should be 155 MW");
    require(std::abs(flow.unmetDemandMW - 65.0) < 1e-8,
            "case 3 unmet demand should be 65 MW");
    require(std::abs(flow.minCutCapacityMW - flow.totalDeliveredMW) < 1e-8,
            "case 3 min-cut should equal max-flow");
    const std::vector<std::string> expectedCut{
        "E02", "E03", "E10", "E11"
    };
    if (flow.minCutTransmissionEdgeIds != expectedCut) {
        std::cerr << "Observed transmission cut:";
        for (const std::string& edgeId : flow.minCutTransmissionEdgeIds) {
            std::cerr << ' ' << edgeId;
        }
        std::cerr << " (capacity " << flow.minCutCapacityMW << ")\n";
    }
    require(flow.minCutTransmissionEdgeIds == expectedCut,
            "case 3 transmission min-cut list mismatch");
    require(flow.minCutPlantIds == std::vector<std::string>{ "P_SOUTH" },
            "case 3 equivalent minimum cut should include Southern Plant supply");

    double cityFlowTotal = 0.0;
    const std::vector<std::pair<std::string, double>> expectedCityFlows{
        { "C_ALPHA", 50.0 },
        { "C_BRAVO", 44.0 },
        { "C_CHARLIE", 40.0 },
        { "C_DELTA", 21.0 }
    };
    require(flow.cityFlows.size() == expectedCityFlows.size(),
            "case 3 should return one flow result per city");
    for (const CityFlowResult& city : flow.cityFlows) {
        require(city.deliveredMW >= -1e-9 &&
                    city.deliveredMW <= city.demandMW + 1e-8,
                "city flow must stay within its demand");
        cityFlowTotal += city.deliveredMW;
    }
    for (std::size_t index = 0; index < expectedCityFlows.size(); ++index) {
        require(flow.cityFlows[index].cityId == expectedCityFlows[index].first &&
                    std::abs(flow.cityFlows[index].deliveredMW -
                             expectedCityFlows[index].second) < 1e-8,
                "case 3 deterministic per-city allocation mismatch");
    }
    require(std::abs(cityFlowTotal - flow.totalDeliveredMW) < 1e-8,
            "per-city delivery must sum to total max-flow");

    const MaxFlowResult repeated =
        calculateMaximumFlow(graph, edgeIds, graph.faults);
    require(repeated.success &&
                repeated.cityFlows.size() == flow.cityFlows.size(),
            "repeated max-flow should succeed deterministically");
    for (std::size_t index = 0; index < flow.cityFlows.size(); ++index) {
        require(flow.cityFlows[index].cityId == repeated.cityFlows[index].cityId &&
                    std::abs(flow.cityFlows[index].deliveredMW -
                             repeated.cityFlows[index].deliveredMW) < 1e-9,
                "per-city flow must be deterministic");
    }
}

void testRepairStrategies() {
    using namespace power_grid;
    const GraphDataset graph = readDataset(
        "docs/test_cases/test_case_4_multi_fault_maintenance.txt");
    const MaxFlowResult postFaultFlow =
        calculateMaximumFlow(graph, allEdgeIds(graph), graph.faults);
    require(postFaultFlow.success &&
                std::abs(postFaultFlow.totalDeliveredMW - 175.0) < 1e-8,
            "case 4 post-fault max-flow should be 175 MW");

    const RepairComparisonResult plans =
        compareRepairStrategies(graph, allEdgeIds(graph), graph.faults);
    require(plans.success, "case 4 repair comparison should succeed");
    require(plans.greedy.repairOrder ==
                std::vector<std::string>{
                    "E17", "E11", "E02", "E15", "E18"
                },
            "case 4 greedy repair order mismatch");
    require(plans.nearestFirst.repairOrder ==
                std::vector<std::string>{
                    "E17", "E02", "E15", "E18", "E11"
                },
            "case 4 nearest-first repair order mismatch");
    require(plans.exhaustiveOptimal.success &&
                plans.exhaustiveOptimal.repairOrder ==
                    std::vector<std::string>{
                        "E17", "E11", "E02", "E15", "E18"
                    },
            "case 4 exhaustive optimal repair order mismatch");
    require(plans.greedy.cumulativePersonSteps == 60'000 &&
                plans.nearestFirst.cumulativePersonSteps == 75'000 &&
                plans.exhaustiveOptimal.cumulativePersonSteps == 60'000,
            "case 4 person-step totals mismatch");
}

void testBfsBackupPlacementAndDijkstra() {
    using namespace power_grid;
    const GraphDataset graph = readDataset(
        "docs/test_cases/test_case_4_multi_fault_maintenance.txt");
    const std::vector<std::string> edgeIds = allEdgeIds(graph);

    const BfsComponentsResult bfs =
        countComponentsBfs(graph, edgeIds, graph.faults);
    require(bfs.success && bfs.componentCount == 3,
            "case 4 BFS should find three components after initial faults");
    require(bfs.isolatedAreas.size() == 2 &&
                bfs.isolatedAreas[0] ==
                    std::vector<std::string>{ "C_SEVEN", "S_EAST" } &&
                bfs.isolatedAreas[1] ==
                    std::vector<std::string>{ "C_EIGHT" },
            "case 4 BFS isolated areas mismatch");

    const BackupGeneratorResult placement =
        placeBackupGenerators(graph, edgeIds, graph.faults);
    require(placement.success && placement.placements.size() == 2,
            "case 4 should place one backup generator per isolated area");
    require(placement.placements[0].nodeId == "C_SEVEN" &&
                std::abs(placement.placements[0].eccentricityKm - 6.0) < 1e-9 &&
                placement.placements[0].population == 15'000,
            "case 4 East-area graph center mismatch");
    require(placement.placements[1].nodeId == "C_EIGHT" &&
                placement.placements[1].eccentricityKm == 0.0 &&
                placement.placements[1].population == 30'000,
            "isolated City Eight should be its own backup location");

    const ShortestPathResult path =
        findShortestPath(graph, edgeIds, "P_MAIN", "C_ONE", graph.faults);
    require(path.success && path.reachable &&
                std::abs(path.distanceKm - 42.0) < 1e-9,
            "case 4 Dijkstra should find the 42 km operating reroute");
    require(path.edgeIds ==
                std::vector<std::string>{ "E01", "E05", "E13", "E03" },
            "case 4 Dijkstra reroute edges mismatch");

    const RepairRoute route =
        planRepairRoute(graph, "P_MAIN", "E17");
    require(route.success && route.found &&
                std::abs(route.distanceKm - 28.0) < 1e-9 &&
                route.arrivalNodeId == "S_WEST",
            "repair crew should reach the nearer endpoint of failed E17");
}

void testParallelEdgesAndValidation() {
    using namespace power_grid;
    GraphDataset graph;
    Node plant;
    plant.id = "P";
    plant.type = NodeType::PLANT;
    plant.supplyMW = 8.0;
    Node city;
    city.id = "C";
    city.type = NodeType::CITY;
    city.demandMW = 8.0;
    city.population = 100;
    graph.nodes = { plant, city };
    graph.edges = {
        Edge{ "E1", "P", "C", 1, 5.0, 1.0 },
        Edge{ "E2", "P", "C", 2, 5.0, 2.0 }
    };

    const ConnectivityResult connectivity =
        analyzeConnectivity(graph, { "E1", "E2" });
    require(connectivity.success && connectivity.bridgeEdgeIds.empty(),
            "parallel edges should prevent either line being a bridge");
    require(connectivity.articulationNodeIds.empty(),
            "two parallel-connected vertices have no articulation point");

    const MaxFlowResult flow =
        calculateMaximumFlow(graph, { "E1", "E2" });
    require(flow.success && std::abs(flow.totalDeliveredMW - 8.0) < 1e-9,
            "parallel line capacity should be shared per line and summed");

    const std::vector<Fault> cityFault{ { FaultType::NODE, "C" } };
    const ConnectivityResult failedCity =
        analyzeConnectivity(graph, { "E1", "E2" }, cityFault);
    require(failedCity.success &&
                failedCity.blackoutPopulation == 100 &&
                std::abs(failedCity.unreachableDemandMW - 8.0) < 1e-9,
            "failed cities must remain in blackout and unreachable-demand totals");

    const MaxFlowResult withFailedCity =
        calculateMaximumFlow(graph, { "E1", "E2" }, cityFault);
    require(withFailedCity.success &&
                std::abs(withFailedCity.totalDeliveredMW) < 1e-9 &&
                std::abs(withFailedCity.unmetDemandMW - 8.0) < 1e-9,
            "failed city nodes must not receive flow and their demand stays unmet");

    const N1ReliabilityResult noEdges =
        analyzeN1Reliability(graph, {});
    require(!noEdges.success,
            "N-1 reliability must reject a zero-edge denominator");
}

}  // namespace

int main() {
    testKruskalAndN1();
    testTarjanAndFaultImpact();
    testMaximumFlow();
    testRepairStrategies();
    testBfsBackupPlacementAndDijkstra();
    testParallelEdgesAndValidation();
    std::cout << "All backend algorithm tests passed.\n";
    return 0;
}
