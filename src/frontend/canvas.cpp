#include "canvas.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace frontend {

namespace {

constexpr Color kBgDark             = { 12, 17, 26, 255 };
constexpr Color kGridMinor          = { 22, 30, 46, 255 };
constexpr Color kGridMajor          = { 33, 45, 68, 255 };
constexpr Color kMapFrameFill       = { 17, 25, 39, 235 };
constexpr Color kMapFrameBorder     = { 58, 92, 142, 190 };

constexpr Color kNodeNormalBlue     = { 52, 152, 219, 255 };
constexpr Color kNodeStationGreen   = { 46, 204, 113, 255 };
constexpr Color kNodeSelectedYellow = { 241, 196, 15, 255 };
constexpr Color kNodeFailureRed     = { 231, 76, 60, 255 };
constexpr Color kNodeRepairOrange   = { 230, 126, 34, 255 };

constexpr Color kEdgeNormalGray     = { 132, 146, 166, 215 };
constexpr Color kEdgeDimmedGray     = { 88, 100, 118, 145 };
constexpr Color kEdgeMstGreen       = { 46, 204, 113, 255 };
constexpr Color kEdgeSelectedYellow = { 250, 204, 21, 255 };
constexpr Color kEdgeFailureRed     = { 239, 68, 68, 255 };
constexpr Color kEdgeRepairCyan     = { 56, 189, 248, 255 };
constexpr Color kEdgeRestoredTeal   = { 20, 184, 166, 255 };

constexpr Color kHudPanelBg         = { 15, 23, 36, 228 };
constexpr Color kHudPanelBorder     = { 64, 88, 122, 200 };
constexpr Color kPillBg             = { 14, 20, 31, 215 };
constexpr Color kTextPrimary        = { 236, 242, 250, 255 };
constexpr Color kTextSecondary      = { 164, 178, 198, 255 };

constexpr float kDefaultMapHeight   = 1100.0f;
constexpr float kFallbackMapAspect  = 0.54f;
constexpr float kMinZoom            = 0.28f;
constexpr float kMaxZoom            = 4.50f;
constexpr float kBaseNodeRadius     = 14.0f;
constexpr float kStationNodeRadius  = 16.5f;

float ClampFloat(float value, float minVal, float maxVal) noexcept {
    if (value < minVal) return minVal;
    if (value > maxVal) return maxVal;
    return value;
}

float DistanceSq(Vector2 a, Vector2 b) noexcept {
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    return dx * dx + dy * dy;
}

float DistancePointToSegment(Vector2 p, Vector2 a, Vector2 b) noexcept {
    const float vx = b.x - a.x;
    const float vy = b.y - a.y;
    const float lenSq = vx * vx + vy * vy;
    if (lenSq <= 1e-5f) {
        return std::sqrt(DistanceSq(p, a));
    }
    float t = ((p.x - a.x) * vx + (p.y - a.y) * vy) / lenSq;
    t = ClampFloat(t, 0.0f, 1.0f);
    const Vector2 proj{ a.x + t * vx, a.y + t * vy };
    return std::sqrt(DistanceSq(p, proj));
}

Vector2 EvalQuadBezier(Vector2 p0, Vector2 c, Vector2 p2, float t) noexcept {
    const float u = 1.0f - t;
    return Vector2{
        u * u * p0.x + 2.0f * u * t * c.x + t * t * p2.x,
        u * u * p0.y + 2.0f * u * t * c.y + t * t * p2.y
    };
}

Vector2 EvalQuadBezierTangent(Vector2 p0, Vector2 c, Vector2 p2, float t) noexcept {
    const float u = 1.0f - t;
    Vector2 d{
        2.0f * u * (c.x - p0.x) + 2.0f * t * (p2.x - c.x),
        2.0f * u * (c.y - p0.y) + 2.0f * t * (p2.y - c.y)
    };
    const float len = std::sqrt(d.x * d.x + d.y * d.y);
    if (len > 1e-5f) {
        d.x /= len;
        d.y /= len;
    }
    return d;
}

std::uint64_t MakeUndirectedPairKey(int a, int b) noexcept {
    const int lo = (a < b) ? a : b;
    const int hi = (a < b) ? b : a;
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(lo)) << 32) |
            static_cast<std::uint64_t>(static_cast<std::uint32_t>(hi));
}

const char* GetRoleDisplayName(CityRole role) noexcept {
    switch (role) {
        case CityRole::PowerStation: return "Power Station (Tram phat)";
        case CityRole::CentralHub:   return "Central Hub (Trung tam)";
        case CityRole::DispatchBase: return "Dispatch Base (Tram bao tri)";
        case CityRole::NormalCity:
        default:                     return "City (Thanh pho tieu thu)";
    }
}

} // namespace

Canvas::Canvas() {
    mapWorldBounds_ = Rectangle{
        -kDefaultMapHeight * kFallbackMapAspect * 0.5f,
        -kDefaultMapHeight * 0.5f,
        kDefaultMapHeight * kFallbackMapAspect,
        kDefaultMapHeight
    };
    camera_.target = Vector2{ 0.0f, 0.0f };
    camera_.offset = Vector2{ viewport_.x + viewport_.width * 0.5f, viewport_.y + viewport_.height * 0.5f };
    camera_.rotation = 0.0f;
    camera_.zoom = 0.60f;
}

Canvas::~Canvas() {
    UnloadAssets();
}

bool Canvas::LoadAssets(
    const std::string& mapPath,
    const std::string& cityIconPath,
    const std::string& stationIconPath,
    const std::string& repairIconPath) {
    UnloadAssets();
    expectedMapPath_ = mapPath;

    if (!IsWindowReady()) {
        TraceLog(LOG_WARNING, "CANVAS: LoadAssets() called before InitWindow().");
        return false;
    }

    auto loadTexSafe = [](const std::string& path, bool& loadedFlag) -> Texture2D {
        loadedFlag = false;
        if (path.empty() || !FileExists(path.c_str())) {
            return Texture2D{};
        }
        Texture2D tex = LoadTexture(path.c_str());
        if (IsTextureValid(tex)) {
            GenTextureMipmaps(&tex);
            SetTextureFilter(tex, TEXTURE_FILTER_TRILINEAR);
            loadedFlag = true;
        }
        return tex;
    };

    mapTexture_         = loadTexSafe(mapPath, mapLoaded_);
    cityIconTexture_    = loadTexSafe(cityIconPath, cityIconLoaded_);
    stationIconTexture_ = loadTexSafe(stationIconPath, stationIconLoaded_);
    repairIconTexture_  = loadTexSafe(repairIconPath, repairIconLoaded_);

    if (!mapLoaded_) {
        TraceLog(LOG_WARNING, "CANVAS: Missing map file '%s'. Using fallback coordinate frame.", mapPath.c_str());
    }

    RecomputeMapWorldBounds();
    ResetCameraToFitMap();
    return mapLoaded_ && cityIconLoaded_ && stationIconLoaded_ && repairIconLoaded_;
}

void Canvas::UnloadAssets() {
    if (IsWindowReady()) {
        if (mapLoaded_ && IsTextureValid(mapTexture_)) {
            UnloadTexture(mapTexture_);
        }
        if (cityIconLoaded_ && IsTextureValid(cityIconTexture_)) {
            UnloadTexture(cityIconTexture_);
        }
        if (stationIconLoaded_ && IsTextureValid(stationIconTexture_)) {
            UnloadTexture(stationIconTexture_);
        }
        if (repairIconLoaded_ && IsTextureValid(repairIconTexture_)) {
            UnloadTexture(repairIconTexture_);
        }
    }
    mapTexture_ = Texture2D{};
    cityIconTexture_ = Texture2D{};
    stationIconTexture_ = Texture2D{};
    repairIconTexture_ = Texture2D{};
    mapLoaded_ = false;
    cityIconLoaded_ = false;
    stationIconLoaded_ = false;
    repairIconLoaded_ = false;
}

void Canvas::RecomputeMapWorldBounds() {
    float aspect = kFallbackMapAspect;
    if (mapLoaded_ && mapTexture_.height > 0) {
        aspect = static_cast<float>(mapTexture_.width) / static_cast<float>(mapTexture_.height);
    }
    const float worldH = kDefaultMapHeight;
    const float worldW = worldH * aspect;
    mapWorldBounds_ = Rectangle{ -worldW * 0.5f, -worldH * 0.5f, worldW, worldH };
}

void Canvas::SetViewport(Rectangle viewport, bool autoResizeWithWindow) {
    viewport_ = viewport;
    autoFullWindow_ = autoResizeWithWindow;
    if (!cameraInitialized_) {
        ResetCameraToFitMap();
        cameraInitialized_ = true;
    } else {
        camera_.offset = Vector2{
            viewport_.x + viewport_.width * 0.5f,
            viewport_.y + viewport_.height * 0.5f
        };
    }
}

void Canvas::SetAutoFullWindow(bool enabled, float leftMargin, float topMargin,
                               float rightMargin, float bottomMargin) {
    autoFullWindow_ = enabled;
    marginLeft_ = leftMargin;
    marginTop_ = topMargin;
    marginRight_ = rightMargin;
    marginBottom_ = bottomMargin;
    if (enabled && IsWindowReady()) {
        SyncViewportWithWindow();
    }
}

void Canvas::SyncViewportWithWindow() {
    if (!autoFullWindow_ || !IsWindowReady()) {
        return;
    }
    const int sw = GetScreenWidth();
    const int sh = GetScreenHeight();
    if (sw <= 0 || sh <= 0) {
        return;
    }
    const bool sizeChanged = (sw != lastScreenWidth_) || (sh != lastScreenHeight_);
    lastScreenWidth_ = sw;
    lastScreenHeight_ = sh;

    const float w = std::max(120.0f, static_cast<float>(sw) - marginLeft_ - marginRight_);
    const float h = std::max(120.0f, static_cast<float>(sh) - marginTop_ - marginBottom_);
    viewport_ = Rectangle{ marginLeft_, marginTop_, w, h };

    if (!cameraInitialized_) {
        ResetCameraToFitMap();
        cameraInitialized_ = true;
    } else if (sizeChanged) {
        camera_.offset = Vector2{
            viewport_.x + viewport_.width * 0.5f,
            viewport_.y + viewport_.height * 0.5f
        };
    }
}

void Canvas::ResetCameraToFitMap() {
    RecomputeMapWorldBounds();
    camera_.target = Vector2{
        mapWorldBounds_.x + mapWorldBounds_.width * 0.5f,
        mapWorldBounds_.y + mapWorldBounds_.height * 0.5f
    };
    camera_.offset = Vector2{
        viewport_.x + viewport_.width * 0.5f,
        viewport_.y + viewport_.height * 0.5f
    };
    camera_.rotation = 0.0f;

    if (mapWorldBounds_.width > 1.0f && mapWorldBounds_.height > 1.0f &&
        viewport_.width > 1.0f && viewport_.height > 1.0f) {
        const float padFactor = 0.88f;
        const float zoomX = (viewport_.width * padFactor) / mapWorldBounds_.width;
        const float zoomY = (viewport_.height * padFactor) / mapWorldBounds_.height;
        camera_.zoom = ClampFloat(std::min(zoomX, zoomY), kMinZoom, kMaxZoom);
    } else {
        camera_.zoom = 0.60f;
    }
    cameraInitialized_ = true;
}

void Canvas::SetZoom(float zoom) {
    camera_.zoom = ClampFloat(zoom, kMinZoom, kMaxZoom);
}

Vector2 Canvas::ScreenToWorld(Vector2 screenPos) const {
    return GetScreenToWorld2D(screenPos, camera_);
}

Vector2 Canvas::WorldToScreen(Vector2 worldPos) const {
    return GetWorldToScreen2D(worldPos, camera_);
}

Vector2 Canvas::WorldToRelativeMap(Vector2 worldPos) const {
    if (mapWorldBounds_.width <= 1e-4f || mapWorldBounds_.height <= 1e-4f) {
        return Vector2{ 0.5f, 0.5f };
    }
    return Vector2{
        (worldPos.x - mapWorldBounds_.x) / mapWorldBounds_.width,
        (worldPos.y - mapWorldBounds_.y) / mapWorldBounds_.height
    };
}

Vector2 Canvas::RelativeMapToWorld(Vector2 relPos) const {
    return Vector2{
        mapWorldBounds_.x + relPos.x * mapWorldBounds_.width,
        mapWorldBounds_.y + relPos.y * mapWorldBounds_.height
    };
}

Vector2 Canvas::ResolveNodeWorldPosition(const CanvasNodeView& node, const GeoBounds& geoBounds) const {
    const auto itOverride = displayPosOverrides_.find(node.id);
    if (itOverride != displayPosOverrides_.end()) {
        return itOverride->second;
    }

    if (node.hasRelativeCoord) {
        return RelativeMapToWorld(Vector2{ node.relX, node.relY });
    }

    if (node.hasGeoCoord && geoBounds.IsValid()) {
        const float normX = static_cast<float>(
            (node.longitude - geoBounds.minLongitude) / (geoBounds.maxLongitude - geoBounds.minLongitude));
        const float normY = static_cast<float>(
            1.0 - (node.latitude - geoBounds.minLatitude) / (geoBounds.maxLatitude - geoBounds.minLatitude));
        return RelativeMapToWorld(Vector2{ normX, normY });
    }

    return Vector2{ node.worldX, node.worldY };
}

void Canvas::SetInteractionMode(InteractionMode mode) {
    interactionMode_ = mode;
    pendingEdgeStartNodeId_ = -1;
    isDraggingNode_ = false;
    draggedNodeId_ = -1;
}

bool Canvas::PollEvent(CanvasEvent& outEvent) {
    if (eventQueue_.empty()) {
        return false;
    }
    outEvent = eventQueue_.front();
    eventQueue_.pop();
    return true;
}

void Canvas::ClearEvents() {
    std::queue<CanvasEvent> empty;
    std::swap(eventQueue_, empty);
}

void Canvas::EmitEvent(const CanvasEvent& ev) {
    eventQueue_.push(ev);
    switch (ev.type) {
        case CanvasEventType::NodeSelected:
            if (callbacks_.onNodeSelected) callbacks_.onNodeSelected(ev.nodeId);
            break;
        case CanvasEventType::EdgeSelected:
            if (callbacks_.onEdgeSelected) callbacks_.onEdgeSelected(ev.edgeId, ev.nodeId, ev.secondNodeId);
            break;
        case CanvasEventType::SelectionCleared:
            if (callbacks_.onSelectionCleared) callbacks_.onSelectionCleared();
            break;
        case CanvasEventType::NodeDisplayMoved:
            if (callbacks_.onNodeDisplayMoved) callbacks_.onNodeDisplayMoved(ev.nodeId, ev.worldPos);
            break;
        case CanvasEventType::RequestAddNode:
            if (callbacks_.onRequestAddNode) callbacks_.onRequestAddNode(ev.suggestedNewId, ev.worldPos, ev.relativeMapPos);
            break;
        case CanvasEventType::RequestRemoveNode:
            if (callbacks_.onRequestRemoveNode) callbacks_.onRequestRemoveNode(ev.nodeId);
            break;
        case CanvasEventType::RequestAddEdge:
            if (callbacks_.onRequestAddEdge) callbacks_.onRequestAddEdge(ev.nodeId, ev.secondNodeId);
            break;
        case CanvasEventType::RequestRemoveEdge:
            if (callbacks_.onRequestRemoveEdge) callbacks_.onRequestRemoveEdge(ev.edgeId, ev.nodeId, ev.secondNodeId);
            break;
    }
}

void Canvas::SelectNode(int nodeId) {
    selectedNodeId_ = nodeId;
    selectedEdgeId_ = -1;
}

void Canvas::SelectEdge(int edgeId) {
    selectedEdgeId_ = edgeId;
    selectedNodeId_ = -1;
}

void Canvas::ClearSelection() {
    selectedNodeId_ = -1;
    selectedEdgeId_ = -1;
    pendingEdgeStartNodeId_ = -1;
}

void Canvas::ResetDisplayPositions() {
    displayPosOverrides_.clear();
}

void Canvas::SetMSTResult(const MSTVisualResult& result) {
    mstResult_ = result;
}

void Canvas::ClearMSTResult() {
    mstResult_ = MSTVisualResult{};
}

void Canvas::SetShortestPath(const PathVisualResult& result) {
    pathResult_ = result;
    repairAnimProgress_ = 0.0f;
}

void Canvas::ClearShortestPath() {
    pathResult_ = PathVisualResult{};
    repairAnimProgress_ = 0.0f;
}

void Canvas::SetConnectivityResult(const ConnectivityVisualResult& result) {
    connectivityResult_ = result;
    if (connectivityResult_.nodeComponentMap.empty() && !connectivityResult_.components.empty()) {
        for (std::size_t compIdx = 0; compIdx < connectivityResult_.components.size(); ++compIdx) {
            for (int nid : connectivityResult_.components[compIdx]) {
                connectivityResult_.nodeComponentMap[nid] = static_cast<int>(compIdx);
            }
        }
    }
    if (connectivityResult_.componentCount <= 0 && !connectivityResult_.components.empty()) {
        connectivityResult_.componentCount = static_cast<int>(connectivityResult_.components.size());
    }
}

void Canvas::ClearConnectivityResult() {
    connectivityResult_ = ConnectivityVisualResult{};
}

void Canvas::SetFailureState(const FailureVisualState& state) {
    failureState_ = state;
}

void Canvas::SetEdgeFailure(int edgeId, bool failed) {
    if (failed) {
        failureState_.active = true;
        failureState_.failedEdgeIds.insert(edgeId);
        failureState_.restoredEdgeIds.erase(edgeId);
    } else {
        failureState_.failedEdgeIds.erase(edgeId);
        failureState_.restoredEdgeIds.insert(edgeId);
    }
}

void Canvas::SetNodeFailure(int nodeId, bool failed) {
    if (failed) {
        failureState_.active = true;
        failureState_.failedNodeIds.insert(nodeId);
    } else {
        failureState_.failedNodeIds.erase(nodeId);
    }
}

void Canvas::ClearFailureState() {
    failureState_ = FailureVisualState{};
}

void Canvas::ResetVisualization() {
    ClearMSTResult();
    ClearShortestPath();
    ClearConnectivityResult();
    ClearFailureState();
}

bool Canvas::IsEdgeInMST(const CanvasEdgeView& edge) const {
    if (!mstResult_.active) {
        return false;
    }
    for (int id : mstResult_.mstEdgeIds) {
        if (id == edge.id && edge.id >= 0) {
            return true;
        }
    }
    for (const auto& pair : mstResult_.mstEndpointPairs) {
        if ((pair.u == edge.fromNodeId && pair.v == edge.toNodeId) ||
            (!edge.isDirected && pair.u == edge.toNodeId && pair.v == edge.fromNodeId)) {
            return true;
        }
    }
    return false;
}

bool Canvas::IsEdgeInShortestPath(const CanvasEdgeView& edge) const {
    if (!pathResult_.active) {
        return false;
    }
    if (!pathResult_.pathEdgeIds.empty()) {
        for (int id : pathResult_.pathEdgeIds) {
            if (id == edge.id && edge.id >= 0) {
                return true;
            }
        }
        return false;
    }
    if (pathResult_.orderedNodeIds.size() >= 2) {
        for (std::size_t i = 0; i + 1 < pathResult_.orderedNodeIds.size(); ++i) {
            const int u = pathResult_.orderedNodeIds[i];
            const int v = pathResult_.orderedNodeIds[i + 1];
            if ((u == edge.fromNodeId && v == edge.toNodeId) ||
                (!edge.isDirected && u == edge.toNodeId && v == edge.fromNodeId)) {
                return true;
            }
        }
    }
    return false;
}

bool Canvas::IsEdgeFailed(const CanvasEdgeView& edge) const {
    if (edge.status == LineStatus::Broken) {
        return true;
    }
    if (!failureState_.active) {
        return false;
    }
    if (failureState_.failedEdgeIds.count(edge.id) > 0) {
        return true;
    }
    for (const auto& pair : failureState_.failedPairs) {
        if ((pair.u == edge.fromNodeId && pair.v == edge.toNodeId) ||
            (!edge.isDirected && pair.u == edge.toNodeId && pair.v == edge.fromNodeId)) {
            return true;
        }
    }
    return false;
}

bool Canvas::IsEdgeRepairing(const CanvasEdgeView& edge) const {
    if (edge.status == LineStatus::UnderRepair) {
        return true;
    }
    if (failureState_.active && failureState_.repairingEdgeIds.count(edge.id) > 0) {
        return true;
    }
    return IsEdgeInShortestPath(edge);
}

bool Canvas::IsEdgeRestored(const CanvasEdgeView& edge) const {
    if (edge.status == LineStatus::Restored) {
        return true;
    }
    return failureState_.active && (failureState_.restoredEdgeIds.count(edge.id) > 0);
}

int Canvas::GetNodeComponentIndex(int nodeId) const {
    if (!connectivityResult_.active) {
        return -1;
    }
    const auto it = connectivityResult_.nodeComponentMap.find(nodeId);
    if (it != connectivityResult_.nodeComponentMap.end()) {
        return it->second;
    }
    return -1;
}

int Canvas::GetNodeOrderInPath(int nodeId) const {
    if (!pathResult_.active) {
        return -1;
    }
    for (std::size_t i = 0; i < pathResult_.orderedNodeIds.size(); ++i) {
        if (pathResult_.orderedNodeIds[i] == nodeId) {
            return static_cast<int>(i) + 1;
        }
    }
    return -1;
}

void Canvas::RebuildParallelEdgeSlots(const CanvasGraphView& graph) {
    parallelSlotsBuffer_.assign(graph.edges.size(), ParallelEdgeSlot{});
    parallelGroupCounts_.clear();
    parallelCurrentIdx_.clear();

    for (const auto& edge : graph.edges) {
        const std::uint64_t key = MakeUndirectedPairKey(edge.fromNodeId, edge.toNodeId);
        parallelGroupCounts_[key] += 1;
    }

    for (std::size_t i = 0; i < graph.edges.size(); ++i) {
        const auto& edge = graph.edges[i];
        const std::uint64_t key = MakeUndirectedPairKey(edge.fromNodeId, edge.toNodeId);
        const int slot = parallelCurrentIdx_[key]++;
        parallelSlotsBuffer_[i].slotIndex = slot;
        parallelSlotsBuffer_[i].totalInGroup = parallelGroupCounts_[key];
        parallelSlotsBuffer_[i].flipped = (edge.fromNodeId > edge.toNodeId);
    }
}

Vector2 Canvas::ComputeEdgeControlPoint(Vector2 p1, Vector2 p2, const ParallelEdgeSlot& slot, bool& isCurved) const {
    const Vector2 mid{ (p1.x + p2.x) * 0.5f, (p1.y + p2.y) * 0.5f };
    if (slot.totalInGroup <= 1) {
        isCurved = false;
        return mid;
    }
    isCurved = true;

    const Vector2 canonStart = slot.flipped ? p2 : p1;
    const Vector2 canonEnd   = slot.flipped ? p1 : p2;
    const float dx = canonEnd.x - canonStart.x;
    const float dy = canonEnd.y - canonStart.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len <= 1e-4f) {
        isCurved = false;
        return mid;
    }

    const Vector2 normal{ -dy / len, dx / len };
    const float centeredSlot = static_cast<float>(slot.slotIndex) - 0.5f * static_cast<float>(slot.totalInGroup - 1);
    const float offsetMagnitude = centeredSlot * 38.0f;

    return Vector2{
        mid.x + normal.x * offsetMagnitude,
        mid.y + normal.y * offsetMagnitude
    };
}

int Canvas::SuggestUniqueNodeId(const CanvasGraphView& graph) const {
    int maxId = 0;
    for (const auto& node : graph.nodes) {
        if (node.id > maxId) {
            maxId = node.id;
        }
    }
    return maxId + 1;
}

int Canvas::HitTestNode(const CanvasGraphView& graph, Vector2 worldMouse) const {
    const float invZoomScale = ClampFloat(1.0f / std::sqrt(std::max(camera_.zoom, 0.25f)), 0.75f, 1.65f);
    for (int i = static_cast<int>(graph.nodes.size()) - 1; i >= 0; --i) {
        const auto& node = graph.nodes[static_cast<std::size_t>(i)];
        const Vector2 pos = (static_cast<std::size_t>(i) < resolvedPosCache_.size())
            ? resolvedPosCache_[static_cast<std::size_t>(i)]
            : ResolveNodeWorldPosition(node, graph.geoBounds);
        const float baseR = (node.role == CityRole::PowerStation || node.role == CityRole::CentralHub)
            ? kStationNodeRadius : kBaseNodeRadius;
        const float hitR = (baseR + 4.0f) * invZoomScale;
        if (DistanceSq(worldMouse, pos) <= hitR * hitR) {
            return node.id;
        }
    }
    return -1;
}

int Canvas::HitTestEdge(const CanvasGraphView& graph, Vector2 worldMouse) const {
    const float threshold = std::max(7.0f, 9.0f / std::max(camera_.zoom, 0.35f));
    float bestDist = threshold;
    int bestEdgeId = -1;

    for (std::size_t i = 0; i < graph.edges.size(); ++i) {
        const auto& edge = graph.edges[i];
        const auto itU = nodeIndexLookup_.find(edge.fromNodeId);
        const auto itV = nodeIndexLookup_.find(edge.toNodeId);
        if (itU == nodeIndexLookup_.end() || itV == nodeIndexLookup_.end()) {
            continue;
        }
        const Vector2 p1 = resolvedPosCache_[itU->second];
        const Vector2 p2 = resolvedPosCache_[itV->second];

        bool isCurved = false;
        const ParallelEdgeSlot slot = (i < parallelSlotsBuffer_.size()) ? parallelSlotsBuffer_[i] : ParallelEdgeSlot{};
        const Vector2 ctrl = ComputeEdgeControlPoint(p1, p2, slot, isCurved);

        float dist = 1e9f;
        if (!isCurved) {
            dist = DistancePointToSegment(worldMouse, p1, p2);
        } else {
            constexpr int kSampleCount = 12;
            Vector2 prev = p1;
            for (int s = 1; s <= kSampleCount; ++s) {
                const float t = static_cast<float>(s) / static_cast<float>(kSampleCount);
                const Vector2 curr = EvalQuadBezier(p1, ctrl, p2, t);
                dist = std::min(dist, DistancePointToSegment(worldMouse, prev, curr));
                prev = curr;
            }
        }

        if (dist < bestDist) {
            bestDist = dist;
            bestEdgeId = edge.id;
        }
    }
    return bestEdgeId;
}

void Canvas::Update(const CanvasGraphView& graph) {
    SyncViewportWithWindow();

    const float dt = GetFrameTime();
    animTime_ += dt;
    if (selfLoopWarningTimer_ > 0.0f) {
        selfLoopWarningTimer_ = std::max(0.0f, selfLoopWarningTimer_ - dt);
    }

    if (pathResult_.active && pathResult_.animateRepairCrew && pathResult_.orderedNodeIds.size() >= 2) {
        repairAnimProgress_ += dt * 0.28f;
        if (repairAnimProgress_ > 1.0f) {
            repairAnimProgress_ -= 1.0f;
        }
    }

    resolvedPosCache_.resize(graph.nodes.size());
    nodeIndexLookup_.clear();
    nodeIndexLookup_.reserve(graph.nodes.size());
    for (std::size_t i = 0; i < graph.nodes.size(); ++i) {
        resolvedPosCache_[i] = ResolveNodeWorldPosition(graph.nodes[i], graph.geoBounds);
        nodeIndexLookup_[graph.nodes[i].id] = i;
    }
    RebuildParallelEdgeSlots(graph);

    const Vector2 mouseScreen = GetMousePosition();
    const bool mouseInViewport = CheckCollisionPointRec(mouseScreen, viewport_);
    const Vector2 mouseWorld = ScreenToWorld(mouseScreen);

    if (mouseInViewport) {
        const float wheel = GetMouseWheelMove();
        if (std::fabs(wheel) > 1e-4f) {
            const Vector2 worldBeforeZoom = ScreenToWorld(mouseScreen);
            camera_.offset = mouseScreen;
            camera_.target = worldBeforeZoom;
            const float zoomFactor = (wheel > 0.0f) ? 1.12f : (1.0f / 1.12f);
            camera_.zoom = ClampFloat(camera_.zoom * zoomFactor, kMinZoom, kMaxZoom);
        }

        if (IsKeyPressed(KEY_R)) {
            ResetCameraToFitMap();
        }
    }

    if (mouseInViewport && (IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE) ||
        (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && pendingEdgeStartNodeId_ < 0))) {
        isPanningCamera_ = true;
    }
    if (isPanningCamera_) {
        if (IsMouseButtonDown(MOUSE_BUTTON_MIDDLE) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) {
            const Vector2 delta = GetMouseDelta();
            if (camera_.zoom > 1e-4f) {
                camera_.target.x -= delta.x / camera_.zoom;
                camera_.target.y -= delta.y / camera_.zoom;
            }
        } else {
            isPanningCamera_ = false;
        }
    }

    if (mouseInViewport && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && pendingEdgeStartNodeId_ >= 0) {
        pendingEdgeStartNodeId_ = -1;
    }

    if (mouseInViewport && !isDraggingNode_) {
        hoveredNodeId_ = HitTestNode(graph, mouseWorld);
        hoveredEdgeId_ = (hoveredNodeId_ < 0) ? HitTestEdge(graph, mouseWorld) : -1;
    } else if (!isDraggingNode_) {
        hoveredNodeId_ = -1;
        hoveredEdgeId_ = -1;
    }

    if (mouseInViewport && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (interactionMode_ == InteractionMode::SelectAndDrag) {
            if (hoveredNodeId_ >= 0) {
                selectedNodeId_ = hoveredNodeId_;
                selectedEdgeId_ = -1;
                isDraggingNode_ = true;
                draggedNodeId_ = hoveredNodeId_;
                nodeMovedDuringDrag_ = false;

                const auto itIdx = nodeIndexLookup_.find(hoveredNodeId_);
                if (itIdx != nodeIndexLookup_.end()) {
                    const Vector2 nodePos = resolvedPosCache_[itIdx->second];
                    dragNodeGrabOffset_ = Vector2{ nodePos.x - mouseWorld.x, nodePos.y - mouseWorld.y };
                } else {
                    dragNodeGrabOffset_ = Vector2{ 0.0f, 0.0f };
                }

                CanvasEvent ev{};
                ev.type = CanvasEventType::NodeSelected;
                ev.nodeId = selectedNodeId_;
                EmitEvent(ev);
            } else if (hoveredEdgeId_ >= 0) {
                selectedEdgeId_ = hoveredEdgeId_;
                selectedNodeId_ = -1;

                CanvasEvent ev{};
                ev.type = CanvasEventType::EdgeSelected;
                ev.edgeId = selectedEdgeId_;
                for (const auto& e : graph.edges) {
                    if (e.id == selectedEdgeId_) {
                        ev.nodeId = e.fromNodeId;
                        ev.secondNodeId = e.toNodeId;
                        break;
                    }
                }
                EmitEvent(ev);
            } else {
                if (selectedNodeId_ >= 0 || selectedEdgeId_ >= 0) {
                    ClearSelection();
                    CanvasEvent ev{};
                    ev.type = CanvasEventType::SelectionCleared;
                    EmitEvent(ev);
                }
            }
        } else if (interactionMode_ == InteractionMode::AddCity) {
            if (hoveredNodeId_ < 0) {
                CanvasEvent ev{};
                ev.type = CanvasEventType::RequestAddNode;
                ev.suggestedNewId = SuggestUniqueNodeId(graph);
                ev.worldPos = mouseWorld;
                ev.relativeMapPos = WorldToRelativeMap(mouseWorld);
                EmitEvent(ev);
            }
        } else if (interactionMode_ == InteractionMode::AddPowerLine) {
            if (hoveredNodeId_ >= 0) {
                if (pendingEdgeStartNodeId_ < 0) {
                    pendingEdgeStartNodeId_ = hoveredNodeId_;
                    selectedNodeId_ = hoveredNodeId_;
                    selectedEdgeId_ = -1;
                } else {
                    if (hoveredNodeId_ == pendingEdgeStartNodeId_ && !options_.allowSelfLoops) {
                        selfLoopWarningTimer_ = 2.0f;
                    } else {
                        CanvasEvent ev{};
                        ev.type = CanvasEventType::RequestAddEdge;
                        ev.nodeId = pendingEdgeStartNodeId_;
                        ev.secondNodeId = hoveredNodeId_;
                        EmitEvent(ev);
                        pendingEdgeStartNodeId_ = -1;
                    }
                }
            } else {
                pendingEdgeStartNodeId_ = -1;
            }
        }
    }

    if (isDraggingNode_ && draggedNodeId_ >= 0) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            const Vector2 delta = GetMouseDelta();
            if (std::fabs(delta.x) > 0.01f || std::fabs(delta.y) > 0.01f) {
                nodeMovedDuringDrag_ = true;
            }
            if (nodeMovedDuringDrag_) {
                const Vector2 newPos{ mouseWorld.x + dragNodeGrabOffset_.x, mouseWorld.y + dragNodeGrabOffset_.y };
                displayPosOverrides_[draggedNodeId_] = newPos;
                const auto itIdx = nodeIndexLookup_.find(draggedNodeId_);
                if (itIdx != nodeIndexLookup_.end()) {
                    resolvedPosCache_[itIdx->second] = newPos;
                }
            }
        } else {
            if (nodeMovedDuringDrag_) {
                CanvasEvent ev{};
                ev.type = CanvasEventType::NodeDisplayMoved;
                ev.nodeId = draggedNodeId_;
                ev.worldPos = displayPosOverrides_[draggedNodeId_];
                ev.relativeMapPos = WorldToRelativeMap(ev.worldPos);
                EmitEvent(ev);
            }
            isDraggingNode_ = false;
            draggedNodeId_ = -1;
            nodeMovedDuringDrag_ = false;
        }
    }

    if (IsKeyPressed(KEY_DELETE) || IsKeyPressed(KEY_BACKSPACE)) {
        if (selectedNodeId_ >= 0) {
            CanvasEvent ev{};
            ev.type = CanvasEventType::RequestRemoveNode;
            ev.nodeId = selectedNodeId_;
            selectedNodeId_ = -1;
            EmitEvent(ev);
        } else if (selectedEdgeId_ >= 0) {
            CanvasEvent ev{};
            ev.type = CanvasEventType::RequestRemoveEdge;
            ev.edgeId = selectedEdgeId_;
            for (const auto& e : graph.edges) {
                if (e.id == selectedEdgeId_) {
                    ev.nodeId = e.fromNodeId;
                    ev.secondNodeId = e.toNodeId;
                    break;
                }
            }
            selectedEdgeId_ = -1;
            EmitEvent(ev);
        }
    }
}

void Canvas::Draw(const CanvasGraphView& graph) {
    if (viewport_.width <= 1.0f || viewport_.height <= 1.0f) {
        return;
    }

    if (resolvedPosCache_.size() != graph.nodes.size()) {
        resolvedPosCache_.resize(graph.nodes.size());
        nodeIndexLookup_.clear();
        for (std::size_t i = 0; i < graph.nodes.size(); ++i) {
            resolvedPosCache_[i] = ResolveNodeWorldPosition(graph.nodes[i], graph.geoBounds);
            nodeIndexLookup_[graph.nodes[i].id] = i;
        }
        RebuildParallelEdgeSlots(graph);
    }

    BeginScissorMode(
        static_cast<int>(viewport_.x),
        static_cast<int>(viewport_.y),
        static_cast<int>(viewport_.width),
        static_cast<int>(viewport_.height));

    DrawRectangleRec(viewport_, kBgDark);
    if (options_.showGridBackground) {
        DrawBackgroundGrid();
    }

    BeginMode2D(camera_);
    DrawVietnamMap();
    DrawEdges(graph);
    DrawPendingEdgePreview(graph);
    DrawNodes(graph);
    DrawRepairCrewAnimation(graph);
    EndMode2D();

    DrawNodeLabels(graph);
    DrawHudOverlays(graph);
    DrawRectangleLinesEx(viewport_, 1.0f, Color{ 42, 56, 80, 220 });

    EndScissorMode();
}

void Canvas::DrawBackgroundGrid() const {
    const float baseStep = 48.0f * ClampFloat(camera_.zoom, 0.5f, 2.0f);
    const Vector2 originScreen = WorldToScreen(Vector2{ 0.0f, 0.0f });

    const float startX = viewport_.x + std::fmod(originScreen.x - viewport_.x, baseStep);
    const float startY = viewport_.y + std::fmod(originScreen.y - viewport_.y, baseStep);

    int col = 0;
    for (float x = startX - baseStep; x <= viewport_.x + viewport_.width + baseStep; x += baseStep, ++col) {
        if (x < viewport_.x || x > viewport_.x + viewport_.width) continue;
        const Color c = (col % 4 == 0) ? kGridMajor : kGridMinor;
        DrawLineV(Vector2{ x, viewport_.y }, Vector2{ x, viewport_.y + viewport_.height }, c);
    }

    int row = 0;
    for (float y = startY - baseStep; y <= viewport_.y + viewport_.height + baseStep; y += baseStep, ++row) {
        if (y < viewport_.y || y > viewport_.y + viewport_.height) continue;
        const Color c = (row % 4 == 0) ? kGridMajor : kGridMinor;
        DrawLineV(Vector2{ viewport_.x, y }, Vector2{ viewport_.x + viewport_.width, y }, c);
    }
}

void Canvas::DrawVietnamMap() const {
    if (mapLoaded_ && IsTextureValid(mapTexture_)) {
        const Rectangle shadowRect{
            mapWorldBounds_.x + 8.0f,
            mapWorldBounds_.y + 8.0f,
            mapWorldBounds_.width,
            mapWorldBounds_.height
        };
        DrawRectangleRounded(shadowRect, 0.02f, 6, Color{ 4, 8, 15, 160 });

        const Rectangle srcRect{
            0.0f, 0.0f,
            static_cast<float>(mapTexture_.width),
            static_cast<float>(mapTexture_.height)
        };
        DrawTexturePro(
            mapTexture_,
            srcRect,
            mapWorldBounds_,
            Vector2{ 0.0f, 0.0f },
            0.0f,
            Color{ 225, 235, 248, 225 });
        DrawRectangleLinesEx(mapWorldBounds_, 2.0f / std::max(camera_.zoom, 0.35f), kMapFrameBorder);
    } else {
        DrawRectangleRec(mapWorldBounds_, kMapFrameFill);

        constexpr int kVerticalDivs = 6;
        constexpr int kHorizontalDivs = 12;
        for (int i = 1; i < kVerticalDivs; ++i) {
            const float x = mapWorldBounds_.x + (mapWorldBounds_.width * static_cast<float>(i)) / kVerticalDivs;
            DrawLineV(
                Vector2{ x, mapWorldBounds_.y },
                Vector2{ x, mapWorldBounds_.y + mapWorldBounds_.height },
                Color{ 36, 54, 82, 160 });
        }
        for (int j = 1; j < kHorizontalDivs; ++j) {
            const float y = mapWorldBounds_.y + (mapWorldBounds_.height * static_cast<float>(j)) / kHorizontalDivs;
            DrawLineV(
                Vector2{ mapWorldBounds_.x, y },
                Vector2{ mapWorldBounds_.x + mapWorldBounds_.width, y },
                Color{ 36, 54, 82, 160 });
        }

        DrawRectangleLinesEx(mapWorldBounds_, 2.5f / std::max(camera_.zoom, 0.35f), kMapFrameBorder);
    }
}

void Canvas::DrawEdges(const CanvasGraphView& graph) {
    const float invZoom = ClampFloat(1.0f / std::sqrt(std::max(camera_.zoom, 0.35f)), 0.65f, 1.75f);
    const float faultPulse = 0.5f + 0.5f * std::sin(animTime_ * 7.5f);

    for (std::size_t i = 0; i < graph.edges.size(); ++i) {
        const auto& edge = graph.edges[i];
        const auto itU = nodeIndexLookup_.find(edge.fromNodeId);
        const auto itV = nodeIndexLookup_.find(edge.toNodeId);
        if (itU == nodeIndexLookup_.end() || itV == nodeIndexLookup_.end()) {
            continue;
        }

        const Vector2 p1 = resolvedPosCache_[itU->second];
        const Vector2 p2 = resolvedPosCache_[itV->second];

        bool isCurved = false;
        const ParallelEdgeSlot slot = (i < parallelSlotsBuffer_.size()) ? parallelSlotsBuffer_[i] : ParallelEdgeSlot{};
        const Vector2 ctrl = ComputeEdgeControlPoint(p1, p2, slot, isCurved);

        const bool isSelected  = (edge.id == selectedEdgeId_ && edge.id >= 0);
        const bool isHovered   = (edge.id == hoveredEdgeId_ && edge.id >= 0);
        const bool isFailed    = IsEdgeFailed(edge);
        const bool isRepairing = IsEdgeRepairing(edge);
        const bool isMst       = IsEdgeInMST(edge);
        const bool isRestored  = IsEdgeRestored(edge);

        Color lineColor = mstResult_.active ? kEdgeDimmedGray : kEdgeNormalGray;
        float thickness = 2.8f * invZoom;
        bool drawGlow = false;

        if (isRestored) {
            lineColor = kEdgeRestoredTeal;
            thickness = 3.6f * invZoom;
        }
        if (isMst) {
            lineColor = kEdgeMstGreen;
            thickness = 4.4f * invZoom;
            drawGlow = true;
        }
        if (isRepairing) {
            lineColor = kEdgeRepairCyan;
            thickness = 4.6f * invZoom;
            drawGlow = true;
        }
        if (isFailed) {
            lineColor = ColorLerp(Color{ 165, 28, 28, 225 }, kEdgeFailureRed, faultPulse);
            thickness = (4.2f + 1.2f * faultPulse) * invZoom;
            drawGlow = true;
        }
        if (isSelected) {
            lineColor = kEdgeSelectedYellow;
            thickness = 5.0f * invZoom;
            drawGlow = true;
        } else if (isHovered) {
            lineColor = ColorBrightness(lineColor, 0.25f);
            thickness += 1.0f * invZoom;
        }

        auto drawSegmentOrCurve = [&](float width, Color col) {
            if (!isCurved) {
                DrawLineEx(p1, p2, width, col);
            } else {
                constexpr int kCurveSegments = 18;
                Vector2 prev = p1;
                for (int s = 1; s <= kCurveSegments; ++s) {
                    const float t = static_cast<float>(s) / static_cast<float>(kCurveSegments);
                    const Vector2 curr = EvalQuadBezier(p1, ctrl, p2, t);
                    DrawLineEx(prev, curr, width, col);
                    prev = curr;
                }
            }
        };

        if (drawGlow) {
            drawSegmentOrCurve(thickness * 2.3f, Fade(lineColor, 0.22f));
        }

        if (isFailed && !isCurved) {
            DrawLineDashed(p1, p2, static_cast<int>(14.0f * invZoom), static_cast<int>(8.0f * invZoom), lineColor);
        } else {
            drawSegmentOrCurve(thickness, lineColor);
        }

        if (isMst && !isFailed) {
            const float pulseT = std::fmod(animTime_ * 0.45f + static_cast<float>(i) * 0.17f, 1.0f);
            const Vector2 pulsePos = isCurved ? EvalQuadBezier(p1, ctrl, p2, pulseT) : Vector2{
                p1.x + (p2.x - p1.x) * pulseT,
                p1.y + (p2.y - p1.y) * pulseT
            };
            DrawCircleV(pulsePos, 4.2f * invZoom, Fade(RAYWHITE, 0.85f));
        }

        if (isRepairing || edge.isDirected) {
            const Vector2 midPt = isCurved ? EvalQuadBezier(p1, ctrl, p2, 0.5f) : Vector2{
                (p1.x + p2.x) * 0.5f, (p1.y + p2.y) * 0.5f
            };
            Vector2 dir = isCurved ? EvalQuadBezierTangent(p1, ctrl, p2, 0.5f) : Vector2{
                p2.x - p1.x, p2.y - p1.y
            };
            const float dLen = std::sqrt(dir.x * dir.x + dir.y * dir.y);
            if (dLen > 1e-4f) {
                dir.x /= dLen;
                dir.y /= dLen;
                if (isRepairing && pathResult_.orderedNodeIds.size() >= 2) {
                    for (std::size_t k = 0; k + 1 < pathResult_.orderedNodeIds.size(); ++k) {
                        if (pathResult_.orderedNodeIds[k] == edge.toNodeId &&
                            pathResult_.orderedNodeIds[k + 1] == edge.fromNodeId) {
                            dir.x = -dir.x;
                            dir.y = -dir.y;
                            break;
                        }
                    }
                }
                const Vector2 perp{ -dir.y, dir.x };
                const float arrowSize = 7.5f * invZoom;
                const Vector2 tip{ midPt.x + dir.x * arrowSize, midPt.y + dir.y * arrowSize };
                const Vector2 left{ midPt.x - dir.x * arrowSize * 0.6f + perp.x * arrowSize * 0.65f,
                                    midPt.y - dir.y * arrowSize * 0.6f + perp.y * arrowSize * 0.65f };
                const Vector2 right{ midPt.x - dir.x * arrowSize * 0.6f - perp.x * arrowSize * 0.65f,
                                     midPt.y - dir.y * arrowSize * 0.6f - perp.y * arrowSize * 0.65f };
                DrawTriangle(tip, right, left, lineColor);
            }
        }

        if (isFailed) {
            const Vector2 midPt = isCurved ? EvalQuadBezier(p1, ctrl, p2, 0.5f) : Vector2{
                (p1.x + p2.x) * 0.5f, (p1.y + p2.y) * 0.5f
            };
            const float markR = (8.5f + 2.0f * faultPulse) * invZoom;
            DrawCircleV(midPt, markR, Color{ 30, 10, 12, 235 });
            DrawCircleLinesEx(midPt, markR, 2.0f * invZoom, kEdgeFailureRed);
            const float cross = markR * 0.52f;
            DrawLineEx(Vector2{ midPt.x - cross, midPt.y - cross },
                       Vector2{ midPt.x + cross, midPt.y + cross }, 2.2f * invZoom, RAYWHITE);
            DrawLineEx(Vector2{ midPt.x - cross, midPt.y + cross },
                       Vector2{ midPt.x + cross, midPt.y - cross }, 2.2f * invZoom, RAYWHITE);
        }
    }
}

void Canvas::DrawPendingEdgePreview(const CanvasGraphView& graph) const {
    if (interactionMode_ != InteractionMode::AddPowerLine || pendingEdgeStartNodeId_ < 0) {
        return;
    }
    const auto itStart = nodeIndexLookup_.find(pendingEdgeStartNodeId_);
    if (itStart == nodeIndexLookup_.end()) {
        return;
    }
    const Vector2 startPos = resolvedPosCache_[itStart->second];
    const Vector2 mouseWorld = ScreenToWorld(GetMousePosition());
    const float invZoom = ClampFloat(1.0f / std::sqrt(std::max(camera_.zoom, 0.35f)), 0.7f, 1.6f);

    DrawLineDashed(startPos, mouseWorld, static_cast<int>(12.0f * invZoom),
                   static_cast<int>(6.0f * invZoom), kNodeSelectedYellow);
    DrawCircleV(mouseWorld, 5.0f * invZoom, kNodeSelectedYellow);
}

void Canvas::DrawRepairCrewAnimation(const CanvasGraphView& graph) const {
    if (!pathResult_.active || !pathResult_.animateRepairCrew || pathResult_.orderedNodeIds.size() < 2) {
        return;
    }

    float totalGeomLen = 0.0f;
    Vector2 lastValidPt{ 0.0f, 0.0f };
    bool hasAnySegment = false;

    for (std::size_t i = 0; i + 1 < pathResult_.orderedNodeIds.size(); ++i) {
        const auto itA = nodeIndexLookup_.find(pathResult_.orderedNodeIds[i]);
        const auto itB = nodeIndexLookup_.find(pathResult_.orderedNodeIds[i + 1]);
        if (itA == nodeIndexLookup_.end() || itB == nodeIndexLookup_.end()) {
            continue;
        }
        const Vector2 pA = resolvedPosCache_[itA->second];
        const Vector2 pB = resolvedPosCache_[itB->second];
        const float segLen = std::sqrt(DistanceSq(pA, pB));
        if (segLen > 1e-3f) {
            totalGeomLen += segLen;
            lastValidPt = pB;
            hasAnySegment = true;
        }
    }

    if (!hasAnySegment || totalGeomLen <= 1e-3f) {
        return;
    }

    float targetDist = repairAnimProgress_ * totalGeomLen;
    Vector2 crewPos = lastValidPt;
    for (std::size_t i = 0; i + 1 < pathResult_.orderedNodeIds.size(); ++i) {
        const auto itA = nodeIndexLookup_.find(pathResult_.orderedNodeIds[i]);
        const auto itB = nodeIndexLookup_.find(pathResult_.orderedNodeIds[i + 1]);
        if (itA == nodeIndexLookup_.end() || itB == nodeIndexLookup_.end()) {
            continue;
        }
        const Vector2 pA = resolvedPosCache_[itA->second];
        const Vector2 pB = resolvedPosCache_[itB->second];
        const float segLen = std::sqrt(DistanceSq(pA, pB));
        if (segLen <= 1e-3f) {
            continue;
        }
        if (targetDist <= segLen) {
            const float localT = targetDist / segLen;
            crewPos = Vector2{
                pA.x + (pB.x - pA.x) * localT,
                pA.y + (pB.y - pA.y) * localT
            };
            break;
        }
        targetDist -= segLen;
    }

    const float invZoom = ClampFloat(1.0f / std::sqrt(std::max(camera_.zoom, 0.35f)), 0.75f, 1.65f);
    const float beaconR = 13.0f * invZoom;
    const float pulseR = beaconR * (1.25f + 0.35f * std::sin(animTime_ * 6.0f));

    DrawCircleV(crewPos, pulseR, Fade(kNodeRepairOrange, 0.28f));
    DrawCircleV(crewPos, beaconR, kNodeRepairOrange);
    DrawCircleLinesEx(crewPos, beaconR + 1.5f * invZoom, 2.0f * invZoom, RAYWHITE);

    if (repairIconLoaded_ && IsTextureValid(repairIconTexture_)) {
        const float iconSize = beaconR * 1.35f;
        const Rectangle src{ 0.0f, 0.0f,
                             static_cast<float>(repairIconTexture_.width),
                             static_cast<float>(repairIconTexture_.height) };
        const Rectangle dst{ crewPos.x - iconSize * 0.5f, crewPos.y - iconSize * 0.5f, iconSize, iconSize };
        DrawTexturePro(repairIconTexture_, src, dst, Vector2{ 0.0f, 0.0f }, 0.0f, RAYWHITE);
    } else {
        const float arm = beaconR * 0.48f;
        DrawLineEx(Vector2{ crewPos.x - arm, crewPos.y }, Vector2{ crewPos.x + arm, crewPos.y }, 2.5f * invZoom, RAYWHITE);
        DrawLineEx(Vector2{ crewPos.x, crewPos.y - arm }, Vector2{ crewPos.x, crewPos.y + arm }, 2.5f * invZoom, RAYWHITE);
    }
}

void Canvas::DrawNodes(const CanvasGraphView& graph) const {
    const float invZoom = ClampFloat(1.0f / std::sqrt(std::max(camera_.zoom, 0.35f)), 0.72f, 1.65f);
    const float pulse = 0.5f + 0.5f * std::sin(animTime_ * 6.5f);

    for (std::size_t i = 0; i < graph.nodes.size(); ++i) {
        const auto& node = graph.nodes[i];
        const Vector2 pos = resolvedPosCache_[i];

        const bool isSelected = (node.id == selectedNodeId_) || (node.id == pendingEdgeStartNodeId_);
        const bool isHovered  = (node.id == hoveredNodeId_);
        const bool isFailed   = node.hasFailure ||
                                (failureState_.active && failureState_.failedNodeIds.count(node.id) > 0);
        const bool isAffected = node.isIsolated ||
                                (failureState_.active && failureState_.affectedNodeIds.count(node.id) > 0);
        const bool isRepairTarget = node.repairCrewIncoming ||
                                    (failureState_.active && failureState_.repairingNodeIds.count(node.id) > 0) ||
                                    (pathResult_.active && node.id == pathResult_.targetNodeId);
        const bool isRepairSource = (pathResult_.active && node.id == pathResult_.sourceNodeId);

        Color fillColor = kNodeNormalBlue;
        if (node.role == CityRole::PowerStation || node.role == CityRole::CentralHub || isRepairSource) {
            fillColor = kNodeStationGreen;
        }
        if (isRepairTarget) {
            fillColor = kNodeRepairOrange;
        }
        if (isFailed) {
            fillColor = kNodeFailureRed;
        }
        if (isSelected) {
            fillColor = kNodeSelectedYellow;
        }

        float radius = ((node.role == CityRole::PowerStation || node.role == CityRole::CentralHub)
                        ? kStationNodeRadius : kBaseNodeRadius) * invZoom;
        if (isHovered) {
            radius *= 1.16f;
        }

        const int compIdx = GetNodeComponentIndex(node.id);
        if (compIdx >= 0) {
            const Color compColor = GetComponentColor(compIdx);
            DrawCircleV(pos, radius + 7.5f * invZoom, Fade(compColor, 0.24f));
            DrawCircleLinesEx(pos, radius + 6.5f * invZoom, 2.4f * invZoom, compColor);
        }

        if (isFailed) {
            const float alertR = radius + (5.0f + 7.0f * pulse) * invZoom;
            DrawCircleV(pos, alertR, Fade(kNodeFailureRed, 0.30f * (1.0f - 0.5f * pulse)));
        } else if (isAffected) {
            DrawCircleLinesEx(pos, radius + 5.0f * invZoom, 1.8f * invZoom, Fade(kNodeRepairOrange, 0.75f));
        }

        DrawCircleV(pos, radius + 3.5f * invZoom, Fade(fillColor, isHovered || isSelected ? 0.42f : 0.22f));
        DrawCircleV(pos, radius, fillColor);

        const Color rimColor = (isSelected || isHovered)
            ? RAYWHITE
            : Color{ 226, 236, 248, 225 };
        DrawCircleLinesEx(pos, radius, (isSelected ? 2.6f : 1.8f) * invZoom, rimColor);

        if (options_.showIconsOnNodes) {
            const bool isStation = (node.role == CityRole::PowerStation || node.role == CityRole::CentralHub);
            const Texture2D& iconTex = isStation ? stationIconTexture_ : cityIconTexture_;
            const bool iconReady = isStation ? stationIconLoaded_ : cityIconLoaded_;

            if (iconReady && IsTextureValid(iconTex)) {
                const float iconSize = radius * 1.18f;
                const Rectangle src{ 0.0f, 0.0f, static_cast<float>(iconTex.width), static_cast<float>(iconTex.height) };
                const Rectangle dst{ pos.x - iconSize * 0.5f, pos.y - iconSize * 0.5f, iconSize, iconSize };
                const Color iconTint = isSelected ? Color{ 28, 32, 40, 235 } : RAYWHITE;
                DrawTexturePro(iconTex, src, dst, Vector2{ 0.0f, 0.0f }, 0.0f, iconTint);
            } else if (isStation) {
                DrawPoly(pos, 6, radius * 0.45f, 0.0f, isSelected ? Color{ 25, 30, 38, 230 } : RAYWHITE);
            } else {
                DrawCircleV(pos, radius * 0.28f, isSelected ? Color{ 25, 30, 38, 230 } : Fade(RAYWHITE, 0.88f));
            }
        }
    }
}

void Canvas::DrawNodeLabels(const CanvasGraphView& graph) {
    placedLabelRects_.clear();
    placedLabelRects_.reserve(graph.nodes.size() * 2 + graph.edges.size());

    const Font font = GetFontDefault();
    const float invZoom = ClampFloat(1.0f / std::sqrt(std::max(camera_.zoom, 0.35f)), 0.72f, 1.65f);

    for (std::size_t i = 0; i < graph.nodes.size(); ++i) {
        const auto& node = graph.nodes[i];
        const Vector2 screenPos = WorldToScreen(resolvedPosCache_[i]);

        if (screenPos.x < viewport_.x - 80.0f || screenPos.x > viewport_.x + viewport_.width + 80.0f ||
            screenPos.y < viewport_.y - 60.0f || screenPos.y > viewport_.y + viewport_.height + 60.0f) {
            continue;
        }

        const float baseR = ((node.role == CityRole::PowerStation || node.role == CityRole::CentralHub)
                            ? kStationNodeRadius : kBaseNodeRadius) * invZoom * camera_.zoom;
        placedLabelRects_.push_back(Rectangle{
            screenPos.x - baseR - 4.0f,
            screenPos.y - baseR - 4.0f,
            (baseR + 4.0f) * 2.0f,
            (baseR + 4.0f) * 2.0f
        });

        char labelBuf[160];
        if (options_.showNodeIds) {
            if (!node.name.empty()) {
                std::snprintf(labelBuf, sizeof(labelBuf), "%s (#%d)", node.name.c_str(), node.id);
            } else {
                std::snprintf(labelBuf, sizeof(labelBuf), "City #%d", node.id);
            }
        } else {
            std::snprintf(labelBuf, sizeof(labelBuf), "%s",
                          node.name.empty() ? TextFormat("City #%d", node.id) : node.name.c_str());
        }

        constexpr float fontSize = 14.0f;
        constexpr float spacing = 1.0f;
        const Vector2 textSize = MeasureTextEx(font, labelBuf, fontSize, spacing);
        const Rectangle pillRect{
            screenPos.x - textSize.x * 0.5f - 6.0f,
            screenPos.y + baseR + 5.0f,
            textSize.x + 12.0f,
            textSize.y + 4.0f
        };

        DrawRectangleRounded(pillRect, 0.35f, 4, kPillBg);
        const bool highlighted = (node.id == selectedNodeId_) || (node.id == hoveredNodeId_);
        if (highlighted) {
            DrawRectangleRoundedLinesEx(pillRect, 0.35f, 4, 1.0f, kNodeSelectedYellow);
        }
        DrawTextEx(
            font,
            labelBuf,
            Vector2{ pillRect.x + 6.0f, pillRect.y + 2.0f },
            fontSize,
            spacing,
            highlighted ? kNodeSelectedYellow : kTextPrimary);

        placedLabelRects_.push_back(pillRect);

        const int pathOrder = GetNodeOrderInPath(node.id);
        if (pathOrder > 0) {
            char stepBuf[16];
            std::snprintf(stepBuf, sizeof(stepBuf), "%d", pathOrder);
            const Vector2 badgeCenter{ screenPos.x + baseR + 6.0f, screenPos.y - baseR - 4.0f };
            DrawCircleV(badgeCenter, 9.5f, kEdgeRepairCyan);
            DrawCircleLinesEx(badgeCenter, 9.5f, 1.5f, RAYWHITE);
            const int tw = MeasureText(stepBuf, 12);
            DrawText(stepBuf, static_cast<int>(badgeCenter.x) - tw / 2,
                     static_cast<int>(badgeCenter.y) - 6, 12, Color{ 10, 16, 26, 255 });
        }
    }

    if (!options_.showEdgeWeights) {
        return;
    }

    for (std::size_t i = 0; i < graph.edges.size(); ++i) {
        const auto& edge = graph.edges[i];
        const auto itU = nodeIndexLookup_.find(edge.fromNodeId);
        const auto itV = nodeIndexLookup_.find(edge.toNodeId);
        if (itU == nodeIndexLookup_.end() || itV == nodeIndexLookup_.end()) {
            continue;
        }

        const Vector2 p1 = resolvedPosCache_[itU->second];
        const Vector2 p2 = resolvedPosCache_[itV->second];
        const Vector2 s1 = WorldToScreen(p1);
        const Vector2 s2 = WorldToScreen(p2);

        const float screenLen = std::sqrt(DistanceSq(s1, s2));
        if (screenLen < 58.0f) {
            continue;
        }

        bool isCurved = false;
        const ParallelEdgeSlot slot = (i < parallelSlotsBuffer_.size()) ? parallelSlotsBuffer_[i] : ParallelEdgeSlot{};
        const Vector2 ctrl = ComputeEdgeControlPoint(p1, p2, slot, isCurved);
        const Vector2 midWorld = isCurved ? EvalQuadBezier(p1, ctrl, p2, 0.5f) : Vector2{
            (p1.x + p2.x) * 0.5f, (p1.y + p2.y) * 0.5f
        };
        const Vector2 midScreen = WorldToScreen(midWorld);

        if (!CheckCollisionPointRec(midScreen, viewport_)) {
            continue;
        }

        char weightBuf[64];
        const double displayVal = (edge.distanceKm > 0.0) ? edge.distanceKm : edge.weight;
        if (edge.distanceKm > 0.0) {
            std::snprintf(weightBuf, sizeof(weightBuf), "%.1f km", displayVal);
        } else {
            std::snprintf(weightBuf, sizeof(weightBuf), "%.1f", displayVal);
        }

        constexpr float wFontSize = 12.0f;
        const Vector2 wSize = MeasureTextEx(font, weightBuf, wFontSize, 1.0f);

        Vector2 screenNormal{ -(s2.y - s1.y) / screenLen, (s2.x - s1.x) / screenLen };
        const float candidateOffsets[3] = { -13.0f, 13.0f, 0.0f };

        bool foundCleanSpot = false;
        Rectangle chosenRect{};
        for (float offsetPx : candidateOffsets) {
            const Vector2 candCenter{
                midScreen.x + screenNormal.x * offsetPx,
                midScreen.y + screenNormal.y * offsetPx
            };
            const Rectangle candRect{
                candCenter.x - wSize.x * 0.5f - 4.0f,
                candCenter.y - wSize.y * 0.5f - 2.0f,
                wSize.x + 8.0f,
                wSize.y + 4.0f
            };
            bool collides = false;
            for (const auto& occupied : placedLabelRects_) {
                if (CheckCollisionRecs(candRect, occupied)) {
                    collides = true;
                    break;
                }
            }
            if (!collides) {
                chosenRect = candRect;
                foundCleanSpot = true;
                break;
            }
        }

        if (!foundCleanSpot) {
            continue;
        }

        Color weightTextCol = kTextSecondary;
        if (IsEdgeFailed(edge)) {
            weightTextCol = kEdgeFailureRed;
        } else if (IsEdgeInShortestPath(edge)) {
            weightTextCol = kEdgeRepairCyan;
        } else if (IsEdgeInMST(edge)) {
            weightTextCol = kEdgeMstGreen;
        }

        DrawRectangleRounded(chosenRect, 0.35f, 4, Color{ 11, 16, 26, 210 });
        DrawTextEx(font, weightBuf, Vector2{ chosenRect.x + 4.0f, chosenRect.y + 2.0f },
                   wFontSize, 1.0f, weightTextCol);
        placedLabelRects_.push_back(chosenRect);
    }
}

void Canvas::DrawHudOverlays(const CanvasGraphView& graph) const {
    const Font font = GetFontDefault();

    const char* modeText = "Mode: Select / Drag City";
    Color modeAccent = kNodeNormalBlue;
    if (interactionMode_ == InteractionMode::AddCity) {
        modeText = "Mode: Add City (Click on Canvas)";
        modeAccent = kNodeStationGreen;
    } else if (interactionMode_ == InteractionMode::AddPowerLine) {
        modeText = (pendingEdgeStartNodeId_ < 0)
            ? "Mode: Add Line (Select Start City)"
            : TextFormat("Mode: Add Line (Start #%d -> Click End City)", pendingEdgeStartNodeId_);
        modeAccent = kNodeSelectedYellow;
    }

    char topBarBuf[196];
    std::snprintf(topBarBuf, sizeof(topBarBuf), "%s  |  Zoom: %.0f%%  |  [R] Fit Map",
                  modeText, camera_.zoom * 100.0f);
    const Vector2 barTextSize = MeasureTextEx(font, topBarBuf, 14.0f, 1.0f);
    const Rectangle topBarRect{
        viewport_.x + 14.0f,
        viewport_.y + 12.0f,
        barTextSize.x + 22.0f,
        28.0f
    };
    DrawRectangleRounded(topBarRect, 0.30f, 6, kHudPanelBg);
    DrawRectangleRoundedLinesEx(topBarRect, 0.30f, 6, 1.2f, modeAccent);
    DrawTextEx(font, topBarBuf, Vector2{ topBarRect.x + 11.0f, topBarRect.y + 7.0f }, 14.0f, 1.0f, kTextPrimary);

    float nextBannerY = topBarRect.y + topBarRect.height + 6.0f;
    if (!mapLoaded_) {
        const char* missingMsg = TextFormat("Fallback Map Frame (Missing raster: %s)", expectedMapPath_.c_str());
        const Vector2 mSize = MeasureTextEx(font, missingMsg, 13.0f, 1.0f);
        const Rectangle warnRect{ viewport_.x + 14.0f, nextBannerY, mSize.x + 20.0f, 24.0f };
        DrawRectangleRounded(warnRect, 0.30f, 6, Color{ 44, 31, 14, 220 });
        DrawRectangleRoundedLinesEx(warnRect, 0.30f, 6, 1.0f, kNodeRepairOrange);
        DrawTextEx(font, missingMsg, Vector2{ warnRect.x + 10.0f, warnRect.y + 5.0f }, 13.0f, 1.0f, kNodeSelectedYellow);
        nextBannerY += 30.0f;
    }

    if (selfLoopWarningTimer_ > 0.0f) {
        const char* loopWarn = "Cannot connect a city to itself (Self-loop blocked)!";
        const Vector2 lwSize = MeasureTextEx(font, loopWarn, 13.0f, 1.0f);
        const Rectangle lwRect{ viewport_.x + 14.0f, nextBannerY, lwSize.x + 20.0f, 24.0f };
        DrawRectangleRounded(lwRect, 0.30f, 6, Color{ 58, 18, 22, 235 });
        DrawRectangleRoundedLinesEx(lwRect, 0.30f, 6, 1.0f, kNodeFailureRed);
        DrawTextEx(font, loopWarn, Vector2{ lwRect.x + 10.0f, lwRect.y + 5.0f }, 13.0f, 1.0f, RAYWHITE);
    }

    if (options_.showStatusOverlay) {
        DrawAlgorithmSummaryCards();
    }
    if (options_.showLegend) {
        DrawLegendOverlay();
    }

    DrawHoverTooltip(graph);
}

void Canvas::DrawAlgorithmSummaryCards() const {
    const Font font = GetFontDefault();
    const float cardWidth = 295.0f;
    const float cardX = viewport_.x + viewport_.width - cardWidth - 14.0f;
    float curY = viewport_.y + 12.0f;

    if (mstResult_.active) {
        const std::size_t edgeCount = !mstResult_.mstEdgeIds.empty()
            ? mstResult_.mstEdgeIds.size()
            : mstResult_.mstEndpointPairs.size();
        const Rectangle card{ cardX, curY, cardWidth, 68.0f };
        DrawRectangleRounded(card, 0.16f, 6, kHudPanelBg);
        DrawRectangleRoundedLinesEx(card, 0.16f, 6, 1.4f, kEdgeMstGreen);

        DrawTextEx(font, "KRUSKAL - MINIMUM SPANNING TREE",
                   Vector2{ card.x + 12.0f, card.y + 9.0f }, 13.0f, 1.0f, kEdgeMstGreen);
        DrawTextEx(font, TextFormat("Selected MST Lines: %zu", edgeCount),
                   Vector2{ card.x + 12.0f, card.y + 28.0f }, 13.0f, 1.0f, kTextPrimary);
        DrawTextEx(font, TextFormat("Total MST Weight: %.2f", mstResult_.totalWeight),
                   Vector2{ card.x + 12.0f, card.y + 46.0f }, 13.0f, 1.0f, kNodeSelectedYellow);
        curY += card.height + 8.0f;
    }

    if (pathResult_.active) {
        std::string routeStr;
        for (std::size_t i = 0; i < pathResult_.orderedNodeIds.size(); ++i) {
            if (i > 0) routeStr += " -> ";
            routeStr += "#" + std::to_string(pathResult_.orderedNodeIds[i]);
            if (routeStr.size() > 30 && i + 1 < pathResult_.orderedNodeIds.size()) {
                routeStr += " -> ... -> #" + std::to_string(pathResult_.orderedNodeIds.back());
                break;
            }
        }
        if (routeStr.empty()) {
            routeStr = "No reachable route";
        }

        const Rectangle card{ cardX, curY, cardWidth, 84.0f };
        DrawRectangleRounded(card, 0.16f, 6, kHudPanelBg);
        DrawRectangleRoundedLinesEx(card, 0.16f, 6, 1.4f, kEdgeRepairCyan);

        DrawTextEx(font, "DIJKSTRA - REPAIR DISPATCH ROUTE",
                   Vector2{ card.x + 12.0f, card.y + 9.0f }, 13.0f, 1.0f, kEdgeRepairCyan);
        DrawTextEx(font, TextFormat("From #%d to #%d  |  Dist: %.2f km",
                   pathResult_.sourceNodeId, pathResult_.targetNodeId, pathResult_.totalDistanceKm),
                   Vector2{ card.x + 12.0f, card.y + 28.0f }, 13.0f, 1.0f, kTextPrimary);
        DrawTextEx(font, TextFormat("Order: %s", routeStr.c_str()),
                   Vector2{ card.x + 12.0f, card.y + 48.0f }, 12.0f, 1.0f, kNodeSelectedYellow);
        DrawTextEx(font, pathResult_.animateRepairCrew ? "Status: Repair Crew En Route" : "Status: Route Ready",
                   Vector2{ card.x + 12.0f, card.y + 64.0f }, 12.0f, 1.0f, kNodeRepairOrange);
        curY += card.height + 8.0f;
    }

    if (connectivityResult_.active) {
        const bool fragmented = (connectivityResult_.componentCount > 1);
        const Color accent = fragmented ? kNodeRepairOrange : kNodeStationGreen;
        const Rectangle card{ cardX, curY, cardWidth, 64.0f };
        DrawRectangleRounded(card, 0.16f, 6, kHudPanelBg);
        DrawRectangleRoundedLinesEx(card, 0.16f, 6, 1.4f, accent);

        DrawTextEx(font, "BFS - CONNECTED COMPONENTS",
                   Vector2{ card.x + 12.0f, card.y + 9.0f }, 13.0f, 1.0f, accent);
        DrawTextEx(font, TextFormat("Connected Components: %d", connectivityResult_.componentCount),
                   Vector2{ card.x + 12.0f, card.y + 28.0f }, 13.0f, 1.0f, kTextPrimary);
        DrawTextEx(font, fragmented ? "Alert: Grid partitioned / Area isolated!" : "Status: Grid fully connected",
                   Vector2{ card.x + 12.0f, card.y + 45.0f }, 12.0f, 1.0f,
                   fragmented ? kNodeFailureRed : kNodeStationGreen);
    }
}

void Canvas::DrawLegendOverlay() const {
    if (viewport_.height < 340.0f || viewport_.width < 480.0f) {
        return;
    }
    const Font font = GetFontDefault();
    const float legendW = 218.0f;
    const float legendH = 196.0f;
    const Rectangle box{
        viewport_.x + 14.0f,
        viewport_.y + viewport_.height - legendH - 14.0f,
        legendW,
        legendH
    };

    DrawRectangleRounded(box, 0.10f, 6, kHudPanelBg);
    DrawRectangleRoundedLinesEx(box, 0.10f, 6, 1.0f, kHudPanelBorder);
    DrawTextEx(font, "LEGEND (QUY UOC MAU)", Vector2{ box.x + 12.0f, box.y + 9.0f }, 12.0f, 1.0f, kTextPrimary);

    struct LegendItem {
        Color color;
        bool isLine;
        const char* label;
    };
    const LegendItem items[] = {
        { kNodeNormalBlue,     false, "Normal City (Thanh pho)" },
        { kNodeStationGreen,   false, "Power Station / Hub" },
        { kNodeSelectedYellow, false, "Selected Node / Line" },
        { kNodeFailureRed,     false, "Fault / Disconnected" },
        { kNodeRepairOrange,   false, "Repair Crew Incoming" },
        { kEdgeNormalGray,     true,  "Normal Power Line" },
        { kEdgeMstGreen,       true,  "MST Optimal Line (Kruskal)" },
        { kEdgeRepairCyan,     true,  "Repair Route (Dijkstra)" }
    };

    float rowY = box.y + 30.0f;
    for (const auto& item : items) {
        if (item.isLine) {
            DrawLineEx(Vector2{ box.x + 12.0f, rowY + 6.0f },
                       Vector2{ box.x + 28.0f, rowY + 6.0f }, 3.2f, item.color);
        } else {
            DrawCircleV(Vector2{ box.x + 20.0f, rowY + 6.0f }, 5.5f, item.color);
        }
        DrawTextEx(font, item.label, Vector2{ box.x + 36.0f, rowY }, 12.0f, 1.0f, kTextSecondary);
        rowY += 20.0f;
    }
}

void Canvas::DrawHoverTooltip(const CanvasGraphView& graph) const {
    if (hoveredNodeId_ < 0 && hoveredEdgeId_ < 0) {
        return;
    }

    const Font font = GetFontDefault();
    std::vector<std::string> lines;
    Color borderAccent = kHudPanelBorder;

    if (hoveredNodeId_ >= 0) {
        const auto itIdx = nodeIndexLookup_.find(hoveredNodeId_);
        if (itIdx == nodeIndexLookup_.end()) return;
        const auto& node = graph.nodes[itIdx->second];
        const Vector2 dispPos = resolvedPosCache_[itIdx->second];

        borderAccent = kNodeNormalBlue;
        lines.push_back(TextFormat("City: %s (ID: #%d)",
                        node.name.empty() ? "Unnamed" : node.name.c_str(), node.id));
        lines.push_back(TextFormat("Role: %s", GetRoleDisplayName(node.role)));
        lines.push_back(TextFormat("Display Pos: (%.1f, %.1f)", dispPos.x, dispPos.y));
        if (node.hasGeoCoord) {
            lines.push_back(TextFormat("Geo Coord: %.4f N, %.4f E", node.latitude, node.longitude));
        } else if (node.hasRelativeCoord) {
            lines.push_back(TextFormat("Map Rel Coord: (%.3f, %.3f)", node.relX, node.relY));
        }

        const int comp = GetNodeComponentIndex(node.id);
        if (comp >= 0) {
            lines.push_back(TextFormat("BFS Component: #%d", comp + 1));
        }
        if (node.hasFailure || (failureState_.active && failureState_.failedNodeIds.count(node.id) > 0)) {
            lines.push_back("Status: FAULT / INCIDENT ACTIVE");
            borderAccent = kNodeFailureRed;
        } else if (node.repairCrewIncoming ||
                   (failureState_.active && failureState_.repairingNodeIds.count(node.id) > 0)) {
            lines.push_back("Status: Repair Crew Incoming");
            borderAccent = kNodeRepairOrange;
        }
    } else if (hoveredEdgeId_ >= 0) {
        const CanvasEdgeView* foundEdge = nullptr;
        for (const auto& e : graph.edges) {
            if (e.id == hoveredEdgeId_) {
                foundEdge = &e;
                break;
            }
        }
        if (!foundEdge) return;

        std::string fromName = "#" + std::to_string(foundEdge->fromNodeId);
        std::string toName   = "#" + std::to_string(foundEdge->toNodeId);
        const auto itU = nodeIndexLookup_.find(foundEdge->fromNodeId);
        const auto itV = nodeIndexLookup_.find(foundEdge->toNodeId);
        if (itU != nodeIndexLookup_.end() && !graph.nodes[itU->second].name.empty()) {
            fromName = graph.nodes[itU->second].name + " (#" + std::to_string(foundEdge->fromNodeId) + ")";
        }
        if (itV != nodeIndexLookup_.end() && !graph.nodes[itV->second].name.empty()) {
            toName = graph.nodes[itV->second].name + " (#" + std::to_string(foundEdge->toNodeId) + ")";
        }

        const char* statusText = "Normal Operation";
        borderAccent = kEdgeNormalGray;
        if (IsEdgeFailed(*foundEdge)) {
            statusText = "BROKEN / FAULT";
            borderAccent = kEdgeFailureRed;
        } else if (IsEdgeRepairing(*foundEdge)) {
            statusText = "Repair Dispatch Route (Dijkstra)";
            borderAccent = kEdgeRepairCyan;
        } else if (IsEdgeInMST(*foundEdge)) {
            statusText = "Selected in MST (Kruskal)";
            borderAccent = kEdgeMstGreen;
        } else if (IsEdgeRestored(*foundEdge)) {
            statusText = "Restored After Maintenance";
            borderAccent = kEdgeRestoredTeal;
        }

        lines.push_back(TextFormat("Power Line #%d", foundEdge->id));
        lines.push_back(TextFormat("From: %s", fromName.c_str()));
        lines.push_back(TextFormat("To:   %s", toName.c_str()));
        lines.push_back(TextFormat("Distance: %.2f km  |  Weight: %.2f", foundEdge->distanceKm, foundEdge->weight));
        lines.push_back(TextFormat("Status: %s", statusText));
    }

    if (lines.empty()) {
        return;
    }

    float maxLineW = 0.0f;
    for (const auto& l : lines) {
        const Vector2 sz = MeasureTextEx(font, l.c_str(), 13.0f, 1.0f);
        if (sz.x > maxLineW) maxLineW = sz.x;
    }

    const float padX = 12.0f;
    const float padY = 9.0f;
    const float lineStep = 18.0f;
    const float boxW = maxLineW + padX * 2.0f;
    const float boxH = static_cast<float>(lines.size()) * lineStep + padY * 2.0f - 2.0f;

    const Vector2 mouse = GetMousePosition();
    float tipX = mouse.x + 16.0f;
    float tipY = mouse.y + 16.0f;
    if (tipX + boxW > viewport_.x + viewport_.width - 8.0f) {
        tipX = mouse.x - boxW - 12.0f;
    }
    if (tipY + boxH > viewport_.y + viewport_.height - 8.0f) {
        tipY = mouse.y - boxH - 12.0f;
    }
    tipX = std::max(viewport_.x + 8.0f, tipX);
    tipY = std::max(viewport_.y + 8.0f, tipY);

    const Rectangle tipRect{ tipX, tipY, boxW, boxH };
    DrawRectangleRounded(tipRect, 0.12f, 6, Color{ 10, 15, 25, 244 });
    DrawRectangleRoundedLinesEx(tipRect, 0.12f, 6, 1.4f, borderAccent);

    for (std::size_t i = 0; i < lines.size(); ++i) {
        const Color col = (i == 0) ? kNodeSelectedYellow : kTextPrimary;
        DrawTextEx(font, lines[i].c_str(),
                   Vector2{ tipRect.x + padX, tipRect.y + padY + static_cast<float>(i) * lineStep },
                   13.0f, 1.0f, col);
    }
}

Color Canvas::GetComponentColor(int componentIndex) noexcept {
    static constexpr Color kPalette[] = {
        { 56, 189, 248, 255 },
        { 168, 85, 247, 255 },
        { 251, 146, 60, 255 },
        { 52, 211, 153, 255 },
        { 244, 114, 182, 255 },
        { 250, 204, 21, 255 },
        { 96, 165, 250, 255 },
        { 163, 230, 53, 255 }
    };
    constexpr int kCount = static_cast<int>(sizeof(kPalette) / sizeof(kPalette[0]));
    const int idx = ((componentIndex % kCount) + kCount) % kCount;
    return kPalette[idx];
}

} // namespace frontend
