#include "backend/connectivity.h"
#include "backend/dijkstra.h"
#include "backend/graph.h"
#include "backend/kruskal.h"
#include "backend/maintenance.h"
#include "backend/max_flow.h"
#include "frontend/canvas.h"

#include <raylib.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

using power_grid::Edge;
using power_grid::Fault;
using power_grid::FaultType;
using power_grid::GraphDataset;
using power_grid::Node;
using power_grid::NodeType;

enum class DemoMode {
    OVERVIEW,
    MST,
    CONNECTIVITY,
    BACKUP_GENERATORS,
    N1,
    MAX_FLOW,
    REPAIRS,
    DIJKSTRA
};

struct DemoState {
    GraphDataset graph;
    power_grid::MSTResult mst;
    std::vector<std::string> operatingEdgeIds;
    std::vector<Fault> activeFaults;
    frontend::CanvasGraphView canvasGraph;
    std::unordered_map<std::string, int> nodeViewIds;
    std::unordered_map<std::string, int> edgeViewIds;
    DemoMode mode = DemoMode::OVERVIEW;
    std::string status;
    std::vector<std::string> details;
};

Node makeNode(const std::string& id,
              NodeType type,
              const std::string& label,
              double x,
              double y,
              double supplyMW = 0.0,
              double demandMW = 0.0,
              std::uint64_t population = 0) {
    Node node;
    node.id = id;
    node.type = type;
    node.label = label;
    node.normX = x;
    node.normY = y;
    node.supplyMW = supplyMW;
    node.demandMW = demandMW;
    node.population = population;
    return node;
}

Edge makeEdge(const std::string& id,
              const std::string& from,
              const std::string& to,
              std::int64_t cost,
              double capacityMW,
              double lengthKm) {
    Edge edge;
    edge.id = id;
    edge.from = from;
    edge.to = to;
    edge.constructionCost = cost;
    edge.capacityMW = capacityMW;
    edge.lengthKm = lengthKm;
    return edge;
}

GraphDataset makeDemoDataset() {
    GraphDataset graph;
    graph.name = "interactive_demo";
    graph.directed = false;
    graph.operatingMode = "ALL_EDGES";
    graph.nodes = {
        makeNode("P_MAIN", NodeType::PLANT, "Main Plant", 0.14, 0.50, 100.0),
        makeNode("S_CORE", NodeType::SUBSTATION, "Core Hub", 0.38, 0.50),
        makeNode("C_ALPHA", NodeType::CITY, "Alpha City", 0.67, 0.24, 0.0, 40.0, 20'000),
        makeNode("C_BRAVO", NodeType::CITY, "Bravo City", 0.67, 0.76, 0.0, 35.0, 25'000),
        makeNode("C_CHARLIE", NodeType::CITY, "Charlie City", 0.90, 0.50, 0.0, 20.0, 30'000)
    };
    graph.edges = {
        makeEdge("E01", "P_MAIN", "S_CORE", 1, 70.0, 100.0),
        makeEdge("E02", "S_CORE", "C_ALPHA", 2, 45.0, 60.0),
        makeEdge("E03", "S_CORE", "C_BRAVO", 3, 40.0, 75.0),
        makeEdge("E04", "C_ALPHA", "C_BRAVO", 4, 30.0, 35.0),
        makeEdge("E05", "S_CORE", "C_CHARLIE", 5, 25.0, 50.0),
        makeEdge("E06", "C_BRAVO", "C_CHARLIE", 6, 30.0, 40.0),
        makeEdge("E07", "P_MAIN", "C_ALPHA", 7, 25.0, 120.0)
    };
    graph.faults = {
        Fault{ FaultType::EDGE, "E05" },
        Fault{ FaultType::EDGE, "E06" }
    };
    return graph;
}

std::string joinIds(const std::vector<std::string>& ids) {
    std::string joined;
    for (const std::string& id : ids) {
        if (!joined.empty()) {
            joined += " -> ";
        }
        joined += id;
    }
    return joined.empty() ? "none" : joined;
}

frontend::CityRole toCanvasRole(NodeType type) {
    switch (type) {
    case NodeType::PLANT:
        return frontend::CityRole::PowerStation;
    case NodeType::SUBSTATION:
        return frontend::CityRole::CentralHub;
    case NodeType::CITY:
        return frontend::CityRole::NormalCity;
    }
    return frontend::CityRole::NormalCity;
}

bool initializeDemo(DemoState& state) {
    state.graph = makeDemoDataset();
    state.mst = power_grid::findMinimumSpanningTree(state.graph);
    if (!state.mst.success) {
        state.status = "Kruskal failed: " + state.mst.message;
        return false;
    }

    for (const Edge& edge : state.graph.edges) {
        state.operatingEdgeIds.push_back(edge.id);
    }
    state.activeFaults = state.graph.faults;

    state.canvasGraph.nodes.reserve(state.graph.nodes.size());
    for (std::size_t index = 0; index < state.graph.nodes.size(); ++index) {
        const Node& node = state.graph.nodes[index];
        const int viewId = static_cast<int>(index);
        state.nodeViewIds.emplace(node.id, viewId);

        frontend::CanvasNodeView canvasNode;
        canvasNode.id = viewId;
        canvasNode.name = node.label;
        canvasNode.role = toCanvasRole(node.type);
        canvasNode.hasRelativeCoord = true;
        canvasNode.relX = static_cast<float>(node.normX);
        canvasNode.relY = static_cast<float>(node.normY);
        state.canvasGraph.nodes.push_back(canvasNode);
    }

    state.canvasGraph.edges.reserve(state.graph.edges.size());
    for (std::size_t index = 0; index < state.graph.edges.size(); ++index) {
        const Edge& edge = state.graph.edges[index];
        const int viewId = static_cast<int>(index);
        state.edgeViewIds.emplace(edge.id, viewId);

        frontend::CanvasEdgeView canvasEdge;
        canvasEdge.id = viewId;
        canvasEdge.fromNodeId = state.nodeViewIds.at(edge.from);
        canvasEdge.toNodeId = state.nodeViewIds.at(edge.to);
        canvasEdge.distanceKm = edge.lengthKm;
        canvasEdge.weight = static_cast<double>(edge.constructionCost);
        canvasEdge.isDirected = state.graph.directed;
        state.canvasGraph.edges.push_back(canvasEdge);
    }

    state.status =
        "Demo graph ready. F toggles the two initial line faults.";
    return true;
}

frontend::FailureVisualState toCanvasFailures(
    const std::vector<Fault>& faults,
    const power_grid::ConnectivityResult& connectivity,
    const DemoState& state) {
    frontend::FailureVisualState visual;
    visual.active = !faults.empty();

    for (const Fault& fault : faults) {
        if (fault.type == FaultType::EDGE) {
            const auto viewId = state.edgeViewIds.find(fault.targetId);
            if (viewId != state.edgeViewIds.end()) {
                visual.failedEdgeIds.insert(viewId->second);
            }
        } else if (fault.type == FaultType::NODE) {
            const auto viewId = state.nodeViewIds.find(fault.targetId);
            if (viewId != state.nodeViewIds.end()) {
                visual.failedNodeIds.insert(viewId->second);
            }
        }
    }

    if (connectivity.success) {
        for (const std::vector<std::string>& component : connectivity.components) {
            const bool hasPlant = std::any_of(
                component.begin(), component.end(),
                [&state](const std::string& nodeId) {
                    const auto node = std::find_if(
                        state.graph.nodes.begin(), state.graph.nodes.end(),
                        [&nodeId](const Node& candidate) {
                            return candidate.id == nodeId;
                        });
                    return node != state.graph.nodes.end() &&
                           node->type == NodeType::PLANT;
                });
            if (hasPlant) {
                continue;
            }
            for (const std::string& nodeId : component) {
                const auto viewId = state.nodeViewIds.find(nodeId);
                if (viewId != state.nodeViewIds.end()) {
                    visual.affectedNodeIds.insert(viewId->second);
                }
            }
        }
    }
    return visual;
}

void setMode(DemoState& state, frontend::Canvas& canvas, DemoMode mode) {
    state.mode = mode;
    state.details.clear();
    canvas.ResetVisualization();
    canvas.ClearSelection();

    const bool n1Mode = mode == DemoMode::N1;
    const std::vector<Fault> noFaults;
    const std::vector<Fault>& displayFaults =
        n1Mode ? noFaults : state.activeFaults;
    const power_grid::ConnectivityResult connectivity =
        power_grid::analyzeConnectivity(
            state.graph, state.operatingEdgeIds, displayFaults);

    if (!connectivity.success) {
        state.status = "Connectivity analysis failed: " + connectivity.message;
        canvas.SetFailureState(
            toCanvasFailures(displayFaults, connectivity, state));
        return;
    }

    canvas.SetFailureState(
        toCanvasFailures(displayFaults, connectivity, state));

    if (mode == DemoMode::MST) {
        frontend::MSTVisualResult visual;
        visual.active = true;
        visual.totalWeight =
            static_cast<double>(state.mst.totalConstructionCost);
        for (const Edge& edge : state.mst.edges) {
            const auto edgeId = state.edgeViewIds.find(edge.id);
            if (edgeId != state.edgeViewIds.end()) {
                visual.mstEdgeIds.push_back(edgeId->second);
            }
        }
        canvas.SetMSTResult(visual);
        state.status = "Kruskal MST: " +
                       std::to_string(state.mst.edges.size()) +
                       " lines, cost " +
                       std::to_string(state.mst.totalConstructionCost) +
                       " units.";
        return;
    }

    if (mode == DemoMode::CONNECTIVITY || mode == DemoMode::OVERVIEW) {
        if (mode == DemoMode::CONNECTIVITY) {
            const power_grid::BfsComponentsResult bfs =
                power_grid::countComponentsBfs(
                    state.graph, state.operatingEdgeIds, displayFaults);
            if (!bfs.success) {
                state.status = "BFS failed: " + bfs.message;
                return;
            }

            frontend::ConnectivityVisualResult visual;
            visual.active = true;
            visual.componentCount = static_cast<int>(bfs.componentCount);
            for (const std::vector<std::string>& component : bfs.components) {
                const int componentIndex =
                    static_cast<int>(visual.components.size());
                std::vector<int> viewComponent;
                viewComponent.reserve(component.size());
                for (const std::string& nodeId : component) {
                    const auto viewId = state.nodeViewIds.find(nodeId);
                    if (viewId == state.nodeViewIds.end()) {
                        continue;
                    }
                    viewComponent.push_back(viewId->second);
                    visual.nodeComponentMap.emplace(
                        viewId->second, componentIndex);
                }
                visual.components.push_back(std::move(viewComponent));
            }
            canvas.SetConnectivityResult(visual);
            state.status =
                "BFS: " + std::to_string(bfs.componentCount) +
                " components | areas without a plant: " +
                std::to_string(bfs.isolatedAreas.size()) +
                " | blackout population: " +
                std::to_string(connectivity.blackoutPopulation);
            return;
        }

        state.status =
            "Tarjan: " + std::to_string(connectivity.componentCount) +
            " components | blackout population: " +
            std::to_string(connectivity.blackoutPopulation);
        return;
    }

    if (mode == DemoMode::BACKUP_GENERATORS) {
        const power_grid::BackupGeneratorResult placements =
            power_grid::placeBackupGenerators(
                state.graph, state.operatingEdgeIds, state.activeFaults);
        if (!placements.success) {
            state.status = "Backup placement failed: " + placements.message;
            return;
        }
        state.status =
            "Graph-center placements for " +
            std::to_string(placements.placements.size()) +
            " areas without an operating plant.";
        for (const power_grid::GeneratorPlacement& placement :
             placements.placements) {
            state.details.push_back(
                placement.nodeId + " (" + placement.label +
                "): eccentricity " +
                std::to_string(static_cast<int>(placement.eccentricityKm)) +
                " km, population " +
                std::to_string(placement.population) + ", demand " +
                std::to_string(static_cast<int>(placement.demandMW)) + " MW");
        }
        if (!placements.placements.empty()) {
            const auto viewId =
                state.nodeViewIds.find(placements.placements.front().nodeId);
            if (viewId != state.nodeViewIds.end()) {
                canvas.SelectNode(viewId->second);
            }
        }
        return;
    }

    if (mode == DemoMode::N1) {
        const power_grid::N1ReliabilityResult result =
            power_grid::analyzeN1Reliability(
                state.graph, state.operatingEdgeIds);
        if (!result.success) {
            state.status = "N-1 analysis failed: " + result.message;
            return;
        }
        state.status =
            "N-1 reliability: " +
            std::to_string(result.resilientFailureCount) + "/" +
            std::to_string(result.testedEdgeCount) +
            " edge failures preserve connectivity (" +
            std::to_string(
                static_cast<int>(result.graphConnectedReliability * 100.0)) +
            "%).";
        state.details.push_back(
            "Baseline bridges: " + joinIds(connectivity.bridgeEdgeIds));
        return;
    }

    if (mode == DemoMode::MAX_FLOW) {
        const power_grid::MaxFlowResult result =
            power_grid::calculateMaximumFlow(
                state.graph, state.operatingEdgeIds, state.activeFaults);
        if (!result.success) {
            state.status = "Max-Flow failed: " + result.message;
            return;
        }
        state.status =
            "Edmonds-Karp: " +
            std::to_string(static_cast<int>(result.totalDeliveredMW)) +
            "/" +
            std::to_string(static_cast<int>(result.totalDemandMW)) +
            " MW delivered; " +
            std::to_string(static_cast<int>(result.unmetDemandMW)) +
            " MW unmet.";
        for (const power_grid::CityFlowResult& city : result.cityFlows) {
            state.details.push_back(
                city.cityId + ": " +
                std::to_string(static_cast<int>(city.deliveredMW)) + "/" +
                std::to_string(static_cast<int>(city.demandMW)) + " MW");
        }
        return;
    }

    if (mode == DemoMode::REPAIRS) {
        const power_grid::RepairComparisonResult plans =
            power_grid::compareRepairStrategies(
                state.graph, state.operatingEdgeIds, state.activeFaults);
        if (!plans.success) {
            state.status = "Repair planning failed: " + plans.message;
            return;
        }
        state.status =
            "Repair objective: population without power per equal repair step.";
        state.details.push_back(
            "Greedy " + std::to_string(plans.greedy.cumulativePersonSteps) +
            " person-steps: " + joinIds(plans.greedy.repairOrder));
        state.details.push_back(
            "Nearest " +
            std::to_string(plans.nearestFirst.cumulativePersonSteps) +
            " person-steps: " + joinIds(plans.nearestFirst.repairOrder));
        if (plans.exhaustiveOptimal.success) {
            state.details.push_back(
                "Optimal " +
                std::to_string(
                    plans.exhaustiveOptimal.cumulativePersonSteps) +
                " person-steps: " +
                joinIds(plans.exhaustiveOptimal.repairOrder));
        } else {
            state.details.push_back(plans.exhaustiveOptimal.message);
        }
        return;
    }

    if (mode == DemoMode::DIJKSTRA) {
        const power_grid::ShortestPathResult path =
            power_grid::findShortestPath(
                state.graph, state.operatingEdgeIds,
                "P_MAIN", "C_BRAVO", state.activeFaults);
        if (!path.success || !path.reachable) {
            state.status = "Dijkstra failed: " + path.message;
            return;
        }

        frontend::PathVisualResult visual;
        visual.active = true;
        visual.sourceNodeId = state.nodeViewIds.at(path.sourceId);
        visual.targetNodeId = state.nodeViewIds.at(path.targetId);
        visual.totalDistanceKm = path.distanceKm;
        visual.animateRepairCrew = true;
        for (const std::string& nodeId : path.nodeIds) {
            visual.orderedNodeIds.push_back(state.nodeViewIds.at(nodeId));
        }
        for (const std::string& edgeId : path.edgeIds) {
            visual.pathEdgeIds.push_back(state.edgeViewIds.at(edgeId));
        }
        canvas.SetShortestPath(visual);
        state.status =
            "Dijkstra route " + path.sourceId + " -> " + path.targetId +
            ": " +
            std::to_string(static_cast<int>(path.distanceKm)) + " km.";
        state.details.push_back("Nodes: " + joinIds(path.nodeIds));
        state.details.push_back("Lines: " + joinIds(path.edgeIds));
    }
}

void updateGraphFailureMarkers(
    DemoState& state,
    const std::vector<Fault>& faults,
    const power_grid::ConnectivityResult& connectivity) {
    std::unordered_set<std::string> affectedNodeIds;
    if (connectivity.success) {
        for (const std::vector<std::string>& component : connectivity.components) {
            const bool hasPlant = std::any_of(
                component.begin(), component.end(),
                [&state](const std::string& nodeId) {
                    const auto node = std::find_if(
                        state.graph.nodes.begin(), state.graph.nodes.end(),
                        [&nodeId](const Node& candidate) {
                            return candidate.id == nodeId;
                        });
                    return node != state.graph.nodes.end() &&
                           node->type == NodeType::PLANT;
                });
            if (!hasPlant) {
                affectedNodeIds.insert(component.begin(), component.end());
            }
        }
    }

    for (std::size_t index = 0; index < state.graph.nodes.size(); ++index) {
        const Node& node = state.graph.nodes[index];
        frontend::CanvasNodeView& view = state.canvasGraph.nodes[index];
        view.hasFailure = false;
        view.isIsolated = affectedNodeIds.count(node.id) > 0;
        for (const Fault& fault : faults) {
            if (fault.type == FaultType::NODE && fault.targetId == node.id) {
                view.hasFailure = true;
            }
        }
    }

    for (std::size_t index = 0; index < state.graph.edges.size(); ++index) {
        const Edge& edge = state.graph.edges[index];
        frontend::CanvasEdgeView& view = state.canvasGraph.edges[index];
        view.status = frontend::LineStatus::Normal;
        for (const Fault& fault : faults) {
            if (fault.type == FaultType::EDGE && fault.targetId == edge.id) {
                view.status = frontend::LineStatus::Broken;
            }
        }
    }
}

const char* modeLabel(DemoMode mode) {
    switch (mode) {
    case DemoMode::OVERVIEW: return "Overview";
    case DemoMode::MST: return "Kruskal MST";
    case DemoMode::CONNECTIVITY: return "Connectivity";
    case DemoMode::BACKUP_GENERATORS: return "Backup generators";
    case DemoMode::N1: return "N-1 reliability";
    case DemoMode::MAX_FLOW: return "Max-Flow";
    case DemoMode::REPAIRS: return "Repair planning";
    case DemoMode::DIJKSTRA: return "Dijkstra route";
    }
    return "Unknown";
}

}  // namespace

int main() {
    constexpr int screenWidth = 1280;
    constexpr int screenHeight = 800;
    InitWindow(screenWidth, screenHeight, "Intercity Power Grid Simulation");
    SetTargetFPS(60);

    DemoState state;
    if (!initializeDemo(state)) {
        TraceLog(LOG_ERROR, "%s", state.status.c_str());
        CloseWindow();
        return 1;
    }

    frontend::Canvas canvas;
    if (!canvas.LoadAssets()) {
        TraceLog(LOG_WARNING,
                 "Some visual assets are unavailable; Canvas fallback rendering is active.");
    }

    frontend::CanvasCallbacks callbacks;
    callbacks.onNodeSelected = [&state](int nodeId) {
        const auto node = std::find_if(
            state.graph.nodes.begin(), state.graph.nodes.end(),
            [&state, nodeId](const Node& candidate) {
                return state.nodeViewIds.at(candidate.id) == nodeId;
            });
        if (node != state.graph.nodes.end()) {
            state.status = "Selected node: " + node->label;
        }
    };
    callbacks.onEdgeSelected = [&state](int edgeId, int, int) {
        const auto edge = std::find_if(
            state.graph.edges.begin(), state.graph.edges.end(),
            [&state, edgeId](const Edge& candidate) {
                return state.edgeViewIds.at(candidate.id) == edgeId;
            });
        if (edge != state.graph.edges.end()) {
            state.status = "Selected line: " + edge->id;
        }
    };
    callbacks.onRequestAddNode = [&state](int, Vector2, Vector2) {
        state.status = "Adding nodes requires the File I/O/editor module.";
    };
    callbacks.onRequestRemoveNode = [&state](int) {
        state.status = "Removing nodes requires the File I/O/editor module.";
    };
    callbacks.onRequestAddEdge = [&state](int, int) {
        state.status = "Adding lines requires the File I/O/editor module.";
    };
    callbacks.onRequestRemoveEdge = [&state](int, int, int) {
        state.status = "Removing lines requires the File I/O/editor module.";
    };
    canvas.SetCallbacks(callbacks);

    const auto refresh = [&state, &canvas]() {
        setMode(state, canvas, state.mode);
        const std::vector<Fault> noFaults;
        const std::vector<Fault>& displayFaults =
            state.mode == DemoMode::N1 ? noFaults : state.activeFaults;
        const power_grid::ConnectivityResult connectivity =
            power_grid::analyzeConnectivity(
                state.graph, state.operatingEdgeIds, displayFaults);
        updateGraphFailureMarkers(state, displayFaults, connectivity);
    };
    refresh();

    while (!WindowShouldClose()) {
        if (IsKeyPressed(KEY_ONE)) {
            state.mode = DemoMode::MST;
            refresh();
        } else if (IsKeyPressed(KEY_TWO)) {
            state.mode = DemoMode::CONNECTIVITY;
            refresh();
        } else if (IsKeyPressed(KEY_THREE)) {
            state.mode = DemoMode::N1;
            refresh();
        } else if (IsKeyPressed(KEY_FOUR)) {
            state.mode = DemoMode::MAX_FLOW;
            refresh();
        } else if (IsKeyPressed(KEY_FIVE)) {
            state.mode = DemoMode::REPAIRS;
            refresh();
        } else if (IsKeyPressed(KEY_SIX)) {
            state.mode = DemoMode::DIJKSTRA;
            refresh();
        } else if (IsKeyPressed(KEY_SEVEN)) {
            state.mode = DemoMode::BACKUP_GENERATORS;
            refresh();
        } else if (IsKeyPressed(KEY_ZERO)) {
            state.mode = DemoMode::OVERVIEW;
            refresh();
        }

        if (IsKeyPressed(KEY_F)) {
            state.activeFaults = state.activeFaults.empty()
                                     ? state.graph.faults
                                     : std::vector<Fault>{};
            refresh();
        }
        if (IsKeyPressed(KEY_R)) {
            canvas.ResetCameraToFitMap();
        }

        canvas.Update(state.canvasGraph);

        BeginDrawing();
        ClearBackground(Color{ 12, 17, 26, 255 });
        canvas.Draw(state.canvasGraph);

        const int panelWidth = std::min(GetScreenWidth() - 32, 980);
        DrawRectangleRounded(
            Rectangle{ 16.0f, 14.0f, static_cast<float>(panelWidth), 102.0f },
            0.08f, 6, Color{ 9, 14, 23, 235 });
        DrawRectangleRoundedLinesEx(
            Rectangle{ 16.0f, 14.0f, static_cast<float>(panelWidth), 102.0f },
            0.08f, 6, 1.0f, Color{ 64, 82, 108, 255 });

        DrawText("INTERCITY POWER GRID | BACKEND + CANVAS DEMO",
                 30, 24, 18, RAYWHITE);
        DrawText(
            "1 MST  2 BFS  3 N-1  4 Max-Flow  5 Repair  6 Dijkstra  "
            "7 Backup gen  0 Overview  "
            "F Toggle faults  R Fit map  Esc Exit",
            30, 49, 14, Color{ 180, 193, 212, 255 });
        DrawText(
            TextFormat("View: %s | Initial line faults: %s",
                       modeLabel(state.mode),
                       state.activeFaults.empty() ? "OFF" : "ON"),
            30, 70, 14, Color{ 114, 211, 165, 255 });
        DrawText(state.status.c_str(), 30, 91, 14, RAYWHITE);

        int detailY = 122;
        for (const std::string& detail : state.details) {
            if (detailY > GetScreenHeight() - 20) {
                break;
            }
            DrawText(detail.c_str(), 30, detailY, 14, Color{ 245, 204, 106, 255 });
            detailY += 19;
        }

        DrawFPS(GetScreenWidth() - 88, 24);
        EndDrawing();
    }

    canvas.UnloadAssets();
    CloseWindow();
    return 0;
}
