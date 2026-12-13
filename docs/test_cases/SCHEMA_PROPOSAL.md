# Inter-City Power Grid — Dataset Schema Proposal

**Status:** Working data and algorithm contract; see backend headers and focused tests
**Prepared by:** Member 5 (`docs/report`)  
**Target:** C++17, `std::ifstream` + `std::istringstream`  
**Proposed location:** `docs/test_cases/SCHEMA_PROPOSAL.md`

## 1. Goals

This format is intended to be:

- Easy to read and edit by hand.
- Straightforward to parse line-by-line in C++17.
- Explicit about section sizes, units, and identifiers.
- Extensible for line failures, node failures, and scheduled maintenance.
- Independent of the eventual `Graph` class implementation.

The format describes a **capacity-limited graph model**, not a physical AC/DC power-flow model. It does not represent Kirchhoff's laws, voltage, phase angle, reactive power, or electrical stability.

## 2. File grammar

A dataset is UTF-8 plain text. Every non-comment record occupies one line. Fields are separated by one or more spaces or tabs. Blank lines and lines whose first non-whitespace character is `#` are ignored.

The section order is fixed:

```text
GRID_DATASET 1
NAME <dataset_name>
DIRECTED <0_or_1>
OPERATING_MODE <MST|ALL_EDGES|MST_PLUS_REDUNDANCY>
REDUNDANCY_BUDGET <integer_cost_units>

NODES <count>
<node_record_1>
...
<node_record_count>

EDGES <count>
<edge_record_1>
...
<edge_record_count>

FAULTS <count>
<fault_record_1>
...
<fault_record_count>

MAINTENANCE_CANDIDATES <count>
<edge_id_1>
...
<edge_id_count>
```

All section headers are mandatory, including sections with count `0`. The count is the exact number of following data records in that section; comments and blank lines do not count.

### 2.1 Header fields

| Record | Type | Meaning |
|---|---|---|
| `GRID_DATASET` | integer | Schema version. This proposal defines version `1`. |
| `NAME` | token | Dataset identifier; use letters, digits, and underscores only. |
| `DIRECTED` | `0` or `1` | `0` means undirected physical lines; `1` means directed arcs. Use `0` for the current project concept unless the team explicitly changes the model. |
| `OPERATING_MODE` | enum | Graph view used by operational algorithms after design. `MST` means only Kruskal-selected edges; `ALL_EDGES` means all non-failed candidate edges; `MST_PLUS_REDUNDANCY` means MST plus edges selected by the redundancy routine. |
| `REDUNDANCY_BUDGET` | non-negative integer | Maximum sum of construction-cost units available to the redundancy-selection routine. It does not alter the Kruskal MST calculation. |

**Recommended default:** `DIRECTED 0`, `OPERATING_MODE MST`.

### 2.2 Node records

Exact field order:

```text
<node_id> <node_type> <label> <latitude> <longitude> <norm_x> <norm_y> <supply_mw> <demand_mw> <population>
```

| Field | Type / unit | Rules |
|---|---|---|
| `node_id` | token | Unique stable identifier, e.g. `P_HOA_BINH`. No spaces. |
| `node_type` | enum | `PLANT`, `CITY`, or `SUBSTATION`. |
| `label` | token | Human-readable label encoded with underscores instead of spaces. |
| `latitude` | decimal degrees | WGS84 latitude, range `[-90, 90]`. |
| `longitude` | decimal degrees | WGS84 longitude, range `[-180, 180]`. |
| `norm_x` | float | Normalized map x-coordinate in `[0, 1]`; 0 is left, 1 is right. |
| `norm_y` | float | Normalized map y-coordinate in `[0, 1]`; 0 is top, 1 is bottom. |
| `supply_mw` | non-negative MW | Generation supply limit available to the simulation. |
| `demand_mw` | non-negative MW | Consumer demand. |
| `population` | non-negative people | Population associated with a city for blackout-impact reporting. |

Node conventions:

- `PLANT`: `supply_mw > 0`, `demand_mw = 0`, `population = 0`.
- `CITY`: `supply_mw = 0`, `demand_mw > 0`, `population > 0`.
- `SUBSTATION`: supply, demand, and population are all `0`.
- IDs must be unique. Every edge endpoint and every fault/maintenance reference must resolve to an existing ID.
- Coordinates are map anchors, not necessarily the exact site of a real power facility.
- `norm_x` and `norm_y` are supplied directly for the team's chosen map image. They are not calculated by the parser from latitude/longitude.

### 2.3 Edge records

Exact field order:

```text
<edge_id> <from_node_id> <to_node_id> <construction_cost> <capacity_mw> <length_km>
```

| Field | Type / unit | Meaning |
|---|---|---|
| `edge_id` | token | Unique edge identifier. |
| `from_node_id` | token | First endpoint. |
| `to_node_id` | token | Second endpoint. |
| `construction_cost` | non-negative integer cost units | Used by Kruskal and the redundancy budget. The unit is an abstract simulation cost unless the team later defines a currency scale. |
| `capacity_mw` | non-negative decimal MW | Maximum flow permitted on this line. |
| `length_km` | non-negative decimal km | Modeled route length; used for display and Dijkstra. |

**Do not combine the three edge weights.** Construction cost, transmission capacity, and route length answer different questions and must remain separate in `Edge`.

For `DIRECTED 0`, each edge is an undirected physical connection. The max-flow implementation must still create the appropriate residual-network representation internally; do not silently treat an undirected line as two independent full-capacity physical lines without documenting the chosen flow convention.

All edges in this proposal are **candidate lines** for the design stage. Kruskal sorts them by `construction_cost`. For deterministic output, break equal-cost ties by ascending `edge_id` (lexicographic order). The MST of a disconnected candidate graph is a minimum spanning forest.

### 2.4 Fault records

Exact record forms:

```text
EDGE <edge_id>
NODE <node_id>
```

`FAULTS <count>` counts both forms. A fault is an **initial injected failure**. A failed edge is unavailable to connectivity, routing, and flow algorithms until repaired. A failed node is unavailable and all incident edges must be treated as unavailable while that node is failed.

A fault reference must exist and must not be duplicated. If a node fault and an edge fault overlap, the node failure takes precedence for connectivity and flow; the edge fault remains recorded as a separate injected condition for reporting.

### 2.5 Maintenance candidates

Each record under `MAINTENANCE_CANDIDATES <count>` is one existing `edge_id`. It means the application should evaluate a planned temporary shutdown of that edge, **not** that the edge is already failed.

For each candidate, report whether taking the line out of service disconnects any city from every functioning plant in the selected operating graph. A bridge in the full graph is not automatically unsafe if another functioning source can still reach the consumers; evaluate reachability against the actual operating graph and currently functioning plants.

## 3. Algorithm interpretation contract

To keep team implementations consistent, adopt these semantics unless the team agrees on a documented change:

1. **Kruskal:** run on all candidate edges whose endpoints are valid; sort by `(construction_cost, edge_id)`. It produces an MST for a connected graph or a minimum spanning forest otherwise.
2. **Operating graph:** the caller resolves `OPERATING_MODE` to an explicit list of built edge IDs (`operatingEdgeIds`), then passes that list and the relevant fault set to backend algorithms. The headers do not infer an MST-plus-redundancy selection.
3. **Tarjan:** run on the selected operating graph. For an undirected graph, return bridges and articulation points. If the graph is a tree, every edge is a bridge.
4. **N-1:** test each currently operating edge as a single additional failure, one at a time, from the same baseline state. Report newly disconnected city population and newly unreachable demand.
5. **Blackout population:** sum the `population` of cities that cannot reach any functioning plant. Do not count substations or plants.
6. **Max-flow:** use a super-source connected to each functioning plant with capacity equal to its available `supply_mw`; connect each city to a super-sink with capacity equal to its `demand_mw`; transmission edges use `capacity_mw`. Report total delivered MW and per-city sink-edge flow. For an undirected line, use a documented residual-network representation equivalent to a single net flow bounded by the line capacity.
7. **City status:** `GREEN` if served flow meets demand (within a documented tolerance); `YELLOW` if served flow is greater than zero but below demand; `GRAY` if served flow is zero or no functioning plant can reach it. Population without power is a separate reachability/impact metric; do not infer it solely from total max-flow.
8. **Per-city max-flow reproducibility:** total max-flow and min-cut capacity are invariant, but the distribution among city sink edges can differ when multiple maximum flows exist. For repeatable demo output, agree on deterministic adjacency/edge traversal order (recommended: input edge order, with node IDs as a final tie-breaker). In documentation, label a per-city allocation as a *reference valid flow* unless the implementation has adopted that deterministic rule.
9. **Dijkstra:** use `length_km` as the path weight. Exclude failed edges and failed nodes. State whether the requested route is between nodes or from a plant to a city.
10. **Repair comparisons:** all strategies use the same initial fault set and equal-duration repair steps. The objective is the sum of population without power over the `k` repair intervals (`N_0` through `N_(k-1)`); nearest-first sorts failed edges by their own `length_km`, greedy selects the largest immediate population recovery, and exhaustive optimal enumerates all orders only up to the configured small-fault limit. Ties use edge ID.
11. **Undirected max-flow convention:** for `DIRECTED 0`, each physical line has one shared capacity. The residual network starts with capacity in both directions and updates the paired residual capacities together; the resulting net flow on the line is bounded by the line capacity.

## 4. Suggested C++17 data structures

These are recommendations, not mandatory class definitions. Member 1 owns the shared graph model; coordinate exact names with them before implementation.

```cpp
#pragma once
#include <string>
#include <vector>
#include <cstdint>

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
};
```

### Suggested parser interface

```cpp
bool loadDataset(const std::string& path,
                 GraphDataset& out,
                 std::string& errorMessage);
```

The parser should validate counts, enums, numeric ranges, duplicate IDs, endpoint references, and trailing unexpected tokens. It should parse into a temporary `GraphDataset` and assign to `out` only after the entire file passes validation, avoiding partially loaded graphs after an error.

## 5. C++ parsing pattern

A simple line-oriented parser avoids the common problem where `operator>>` cannot distinguish comments or section boundaries:

```cpp
std::string line;
while (std::getline(file, line)) {
    auto first = line.find_first_not_of(" \t\r");
    if (first == std::string::npos) continue;
    if (line[first] == '#') continue;

    std::istringstream row(line);
    // Parse one header or one record from row.
    // After parsing expected fields, reject any unexpected extra token.
}
```

For each section, read exactly its declared number of **data records**, skipping comments and blank lines. Do not use `file >> node` for the entire file because comments and section headers need explicit handling.

## 6. Validation checklist for the team

- [ ] `GRID_DATASET` version is supported.
- [ ] All mandatory headers occur once and in the specified order.
- [ ] Every section has exactly its declared number of records.
- [ ] Node and edge IDs are unique.
- [ ] Node types and operating modes are valid enum values.
- [ ] Numeric values are finite and within their stated ranges.
- [ ] Plant/city/substation field conventions are respected.
- [ ] Every edge endpoint exists; self-loops are rejected unless explicitly supported.
- [ ] Fault and maintenance IDs resolve to existing records.
- [ ] Duplicate fault and maintenance records are rejected.
- [ ] No unparsed tokens remain on a record or after the final section.

## 7. Decisions requested from Members 1 and 4

**Member 1 — `graph.h`:**
1. Approve or propose changes to `Node`, `Edge`, and `GraphDataset` fields.
2. Confirm whether the shared graph is undirected.
3. Confirm how undirected line capacity is represented in max-flow.
4. Confirm deterministic Kruskal tie-breaking by edge ID.
5. Confirm the operating-graph representation after MST and redundancy selection.

**Member 4 — `file_io.h/.cpp`:**
1. Implement schema version `1` and the exact section order above.
2. Confirm the parser interface and error-reporting style.
3. Support comments, blank lines, and exact section counts.
4. Validate all cross-references and reject malformed input without partially replacing the current graph.

**Team-wide decision:** agree on the max-flow semantics and the meanings of `OPERATING_MODE` before algorithm integration. This proposal is ready for review, but it is not an adopted team standard until Members 1 and 4 approve it.
