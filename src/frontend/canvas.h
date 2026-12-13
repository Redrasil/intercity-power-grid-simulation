#pragma once

#include <raylib.h>

#include <cstdint>
#include <functional>
#include <queue>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace frontend {

enum class CityRole {
    NormalCity = 0,
    PowerStation = 1,
    CentralHub = 2,
    DispatchBase = 3
};

enum class LineStatus {
    Normal = 0,
    Broken = 1,
    UnderRepair = 2,
    Restored = 3
};

struct GeoBounds {
    double minLatitude = 0.0;
    double maxLatitude = 0.0;
    double minLongitude = 0.0;
    double maxLongitude = 0.0;

    bool IsValid() const noexcept {
        return (maxLatitude > minLatitude) && (maxLongitude > minLongitude);
    }
};

struct CanvasNodeView {
    int id = -1;
    std::string name;
    CityRole role = CityRole::NormalCity;

    float worldX = 0.0f;
    float worldY = 0.0f;

    bool hasRelativeCoord = false;
    float relX = 0.5f;
    float relY = 0.5f;

    bool hasGeoCoord = false;
    double latitude = 0.0;
    double longitude = 0.0;

    bool hasFailure = false;
    bool repairCrewIncoming = false;
    bool isIsolated = false;
};

struct CanvasEdgeView {
    int id = -1;
    int fromNodeId = -1;
    int toNodeId = -1;
    double distanceKm = 0.0;
    double weight = 0.0;
    bool isDirected = false;
    LineStatus status = LineStatus::Normal;
};

struct CanvasGraphView {
    std::vector<CanvasNodeView> nodes;
    std::vector<CanvasEdgeView> edges;
    GeoBounds geoBounds;
};

struct EdgeEndpointPair {
    int u = -1;
    int v = -1;
};

struct MSTVisualResult {
    bool active = false;
    std::vector<int> mstEdgeIds;
    std::vector<EdgeEndpointPair> mstEndpointPairs;
    double totalWeight = 0.0;
};

struct PathVisualResult {
    bool active = false;
    int sourceNodeId = -1;
    int targetNodeId = -1;
    std::vector<int> orderedNodeIds;
    std::vector<int> pathEdgeIds;
    double totalDistanceKm = 0.0;
    bool animateRepairCrew = true;
};

struct ConnectivityVisualResult {
    bool active = false;
    int componentCount = 0;
    std::vector<std::vector<int>> components;
    std::unordered_map<int, int> nodeComponentMap;
};

struct FailureVisualState {
    bool active = false;
    std::unordered_set<int> failedEdgeIds;
    std::vector<EdgeEndpointPair> failedPairs;
    std::unordered_set<int> failedNodeIds;
    std::unordered_set<int> affectedNodeIds;
    std::unordered_set<int> repairingNodeIds;
    std::unordered_set<int> repairingEdgeIds;
    std::unordered_set<int> restoredEdgeIds;
};

enum class InteractionMode {
    SelectAndDrag = 0,
    AddCity = 1,
    AddPowerLine = 2
};

enum class CanvasEventType {
    NodeSelected = 0,
    EdgeSelected,
    SelectionCleared,
    NodeDisplayMoved,
    RequestAddNode,
    RequestRemoveNode,
    RequestAddEdge,
    RequestRemoveEdge
};

struct CanvasEvent {
    CanvasEventType type = CanvasEventType::SelectionCleared;
    int nodeId = -1;
    int secondNodeId = -1;
    int edgeId = -1;
    int suggestedNewId = -1;
    Vector2 worldPos{0.0f, 0.0f};
    Vector2 relativeMapPos{0.5f, 0.5f};
};

struct CanvasCallbacks {
    std::function<void(int nodeId)> onNodeSelected;
    std::function<void(int edgeId, int fromNodeId, int toNodeId)> onEdgeSelected;
    std::function<void()> onSelectionCleared;
    std::function<void(int nodeId, Vector2 newDisplayWorldPos)> onNodeDisplayMoved;
    std::function<void(int suggestedId, Vector2 worldPos, Vector2 relativeMapPos)> onRequestAddNode;
    std::function<void(int nodeId)> onRequestRemoveNode;
    std::function<void(int fromNodeId, int toNodeId)> onRequestAddEdge;
    std::function<void(int edgeId, int fromNodeId, int toNodeId)> onRequestRemoveEdge;
};

struct CanvasRenderOptions {
    bool showEdgeWeights = true;
    bool showNodeIds = true;
    bool showGridBackground = true;
    bool showLegend = true;
    bool showStatusOverlay = true;
    bool showIconsOnNodes = true;
    bool allowSelfLoops = false;
};

class Canvas {
public:
    Canvas();
    ~Canvas();

    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    bool LoadAssets(
        const std::string& mapPath = "assets/maps/vietnam_map.png",
        const std::string& cityIconPath = "assets/icons/city.png",
        const std::string& stationIconPath = "assets/icons/power_station.png",
        const std::string& repairIconPath = "assets/icons/repair_team.png"
    );
    void UnloadAssets();
    bool HasMapTexture() const noexcept { return mapLoaded_; }

    void SetViewport(Rectangle viewport, bool autoResizeWithWindow = false);
    void SetAutoFullWindow(bool enabled, float leftMargin = 0.0f, float topMargin = 0.0f,
                           float rightMargin = 0.0f, float bottomMargin = 0.0f);
    Rectangle GetViewport() const noexcept { return viewport_; }

    void ResetCameraToFitMap();
    float GetZoom() const noexcept { return camera_.zoom; }
    void SetZoom(float zoom);

    void Update(const CanvasGraphView& graph);
    void Draw(const CanvasGraphView& graph);

    void SetInteractionMode(InteractionMode mode);
    InteractionMode GetInteractionMode() const noexcept { return interactionMode_; }

    void SetCallbacks(const CanvasCallbacks& callbacks) { callbacks_ = callbacks; }
    bool PollEvent(CanvasEvent& outEvent);
    void ClearEvents();

    int GetSelectedNodeId() const noexcept { return selectedNodeId_; }
    int GetSelectedEdgeId() const noexcept { return selectedEdgeId_; }
    void SelectNode(int nodeId);
    void SelectEdge(int edgeId);
    void ClearSelection();

    void ResetDisplayPositions();

    void SetMSTResult(const MSTVisualResult& result);
    void ClearMSTResult();

    void SetShortestPath(const PathVisualResult& result);
    void ClearShortestPath();
    void RestartRepairAnimation() noexcept { repairAnimProgress_ = 0.0f; }

    void SetConnectivityResult(const ConnectivityVisualResult& result);
    void ClearConnectivityResult();

    void SetFailureState(const FailureVisualState& state);
    void SetEdgeFailure(int edgeId, bool failed = true);
    void SetNodeFailure(int nodeId, bool failed = true);
    void ClearFailureState();

    void ResetVisualization();

    CanvasRenderOptions& Options() noexcept { return options_; }
    const CanvasRenderOptions& Options() const noexcept { return options_; }

    Vector2 ScreenToWorld(Vector2 screenPos) const;
    Vector2 WorldToScreen(Vector2 worldPos) const;
    Vector2 WorldToRelativeMap(Vector2 worldPos) const;
    Vector2 RelativeMapToWorld(Vector2 relPos) const;

private:
    struct ParallelEdgeSlot {
        int slotIndex = 0;
        int totalInGroup = 1;
        bool flipped = false;
    };

    void RecomputeMapWorldBounds();
    void SyncViewportWithWindow();
    Vector2 ResolveNodeWorldPosition(const CanvasNodeView& node, const GeoBounds& geoBounds) const;

    int HitTestNode(const CanvasGraphView& graph, Vector2 worldMouse) const;
    int HitTestEdge(const CanvasGraphView& graph, Vector2 worldMouse) const;

    bool IsEdgeInMST(const CanvasEdgeView& edge) const;
    bool IsEdgeInShortestPath(const CanvasEdgeView& edge) const;
    bool IsEdgeFailed(const CanvasEdgeView& edge) const;
    bool IsEdgeRepairing(const CanvasEdgeView& edge) const;
    bool IsEdgeRestored(const CanvasEdgeView& edge) const;
    int GetNodeComponentIndex(int nodeId) const;
    int GetNodeOrderInPath(int nodeId) const;

    void RebuildParallelEdgeSlots(const CanvasGraphView& graph);
    Vector2 ComputeEdgeControlPoint(Vector2 p1, Vector2 p2, const ParallelEdgeSlot& slot, bool& isCurved) const;

    void EmitEvent(const CanvasEvent& ev);
    int SuggestUniqueNodeId(const CanvasGraphView& graph) const;

    void DrawBackgroundGrid() const;
    void DrawVietnamMap() const;
    void DrawEdges(const CanvasGraphView& graph);
    void DrawPendingEdgePreview(const CanvasGraphView& graph) const;
    void DrawRepairCrewAnimation(const CanvasGraphView& graph) const;
    void DrawNodes(const CanvasGraphView& graph) const;
    void DrawNodeLabels(const CanvasGraphView& graph);
    void DrawHudOverlays(const CanvasGraphView& graph) const;
    void DrawLegendOverlay() const;
    void DrawAlgorithmSummaryCards() const;
    void DrawHoverTooltip(const CanvasGraphView& graph) const;

    static Color GetComponentColor(int componentIndex) noexcept;

private:
    Rectangle viewport_{0.0f, 0.0f, 1280.0f, 720.0f};
    bool autoFullWindow_ = true;
    float marginLeft_ = 0.0f;
    float marginTop_ = 0.0f;
    float marginRight_ = 0.0f;
    float marginBottom_ = 0.0f;
    int lastScreenWidth_ = 0;
    int lastScreenHeight_ = 0;

    Camera2D camera_{};
    bool cameraInitialized_ = false;
    Rectangle mapWorldBounds_{0.0f, 0.0f, 720.0f, 1320.0f};

    Texture2D mapTexture_{};
    Texture2D cityIconTexture_{};
    Texture2D stationIconTexture_{};
    Texture2D repairIconTexture_{};
    bool mapLoaded_ = false;
    bool cityIconLoaded_ = false;
    bool stationIconLoaded_ = false;
    bool repairIconLoaded_ = false;
    std::string expectedMapPath_ = "assets/maps/vietnam_map.png";

    InteractionMode interactionMode_ = InteractionMode::SelectAndDrag;
    int hoveredNodeId_ = -1;
    int hoveredEdgeId_ = -1;
    int selectedNodeId_ = -1;
    int selectedEdgeId_ = -1;

    bool isDraggingNode_ = false;
    int draggedNodeId_ = -1;
    Vector2 dragNodeGrabOffset_{0.0f, 0.0f};
    bool nodeMovedDuringDrag_ = false;
    bool isPanningCamera_ = false;

    int pendingEdgeStartNodeId_ = -1;
    float selfLoopWarningTimer_ = 0.0f;

    std::unordered_map<int, Vector2> displayPosOverrides_;

    std::vector<ParallelEdgeSlot> parallelSlotsBuffer_;
    std::unordered_map<std::uint64_t, int> parallelGroupCounts_;
    std::unordered_map<std::uint64_t, int> parallelCurrentIdx_;
    std::vector<Rectangle> placedLabelRects_;
    std::vector<Vector2> resolvedPosCache_;
    std::unordered_map<int, std::size_t> nodeIndexLookup_;

    MSTVisualResult mstResult_;
    PathVisualResult pathResult_;
    ConnectivityVisualResult connectivityResult_;
    FailureVisualState failureState_;

    float animTime_ = 0.0f;
    float repairAnimProgress_ = 0.0f;

    CanvasRenderOptions options_;
    CanvasCallbacks callbacks_;
    std::queue<CanvasEvent> eventQueue_;
};

template <typename BackendNodeContainer, typename BackendEdgeContainer,
          typename NodeConverterFunc, typename EdgeConverterFunc>
CanvasGraphView BuildCanvasGraphView(
    const BackendNodeContainer& backendNodes,
    const BackendEdgeContainer& backendEdges,
    NodeConverterFunc&& convertNode,
    EdgeConverterFunc&& convertEdge,
    const GeoBounds& bounds = {}) {
    CanvasGraphView view;
    view.geoBounds = bounds;
    for (const auto& rawNode : backendNodes) {
        view.nodes.push_back(convertNode(rawNode));
    }
    for (const auto& rawEdge : backendEdges) {
        view.edges.push_back(convertEdge(rawEdge));
    }
    return view;
}

} // namespace frontend
