# Inter-City Power Grid — Test Case Catalogue & Expected Results

**Owner:** Member 5 (`docs/report`)  
**Schema:** Version 1 — see [`SCHEMA_PROPOSAL.md`](SCHEMA_PROPOSAL.md)  
**Status:** Reference calculations. Backend checks cover Kruskal, Tarjan/N-1, Edmonds-Karp, and repair ordering against cases 1, 3, and 4; the full Raylib application is not yet integrated or validated.

## 1. Purpose and interpretation

The four datasets cover the project journey:

1. **Design:** minimum-cost connectivity with Kruskal.
2. **Diagnose:** bridges, articulation points, N-1 contingencies, and blackout population.
3. **Supply:** capacity-limited max-flow and min-cut.
4. **Fix:** Dijkstra rerouting, repair prioritization, and maintenance safety.

The graph is an abstract **capacity-limited flow network**. It is not an AC/DC electrical power-flow simulator and does not model voltage, resistance, phase angle, reactive power, or Kirchhoff's laws.

### Data provenance

- All construction costs are synthetic integer **cost units**, not currency or EVN construction estimates.
- All line capacities are modeled MW values, not published transmission-line ratings.
- All line lengths are modeled route lengths for Dijkstra/display, not surveyed transmission-line lengths or guaranteed road distances.
- Node latitude/longitude values are approximate geographic anchors for visualization. Normalized coordinates are illustrative placements for a Vietnam-shaped map canvas, not a surveyed map projection.
- Population and demand values are scenario inputs chosen to make the exercises reproducible. They must not be cited as current official population or electricity-demand statistics.
- Plant supply values are simulation limits, not a claim about current installed capacity or dispatchable output.

## 2. Shared calculation conventions

Use these conventions when comparing the hand calculations with the eventual C++ implementation:

1. **Kruskal:** sort by `(construction_cost, edge_id)` ascending. Accept an edge only when it joins two different components. The listed MST cost is the sum of accepted construction costs.
2. **Tarjan:** run on an undirected graph. A bridge is an edge whose removal increases the number of connected components. An articulation point is a vertex whose removal increases the number of connected components. Every edge of a tree is a bridge.
3. **Operating graph:** resolve the dataset's `OPERATING_MODE` to a list of built edge IDs, then apply failures. The backend functions take this operating-edge list explicitly. For case 2, the default file mode is `MST`; the redundancy experiment explicitly adds the two selected links described below.
4. **Faults:** injected faults are removed from the operating graph before post-fault connectivity, flow, and Dijkstra checks. A failed node, if present, would also disable all incident lines.
5. **Blackout population:** a city is counted as without power only if it cannot reach *any* functioning plant. Sum only the population values of those cities. A city may be reachable but partially supplied; that is a capacity shortfall, not a connectivity blackout.
6. **Max-flow:** attach a super-source to each functioning plant using `supply_mw`; attach each city to a super-sink using `demand_mw`; use `capacity_mw` on transmission lines. For an undirected line, paired residual capacities represent one shared physical-line limit.
7. **City status:** `GREEN` = demand fully met; `YELLOW` = positive flow below demand; `GRAY` = zero flow. A city can be `YELLOW` without contributing to blackout population if it remains connected to a plant.
8. **Per-city flow caveat:** maximum total flow and min-cut capacity are invariant, but several maximum-flow solutions can distribute MW differently among cities. Per-city values below are one valid reference allocation from a deterministic traversal. The team should fix adjacency traversal order (preferably input order with an ID tie-break) before treating these exact city allocations as a C++ acceptance test.
9. **N-1 reliability:** scan every currently operating edge once, testing each failure independently from the same baseline. The *graph-connected reliability ratio* is the number of failures that preserve the baseline component count divided by the number of tested edges; for a connected baseline this is the fraction that leave the graph connected. Also report newly blacked-out population and unreachable demand, because a disconnected component may still contain another plant.
10. **Maintenance:** temporarily remove one maintenance candidate from the stated operating graph and compare powered cities before and after. `BLOCKED` means at least one previously powered city loses access to every functioning plant. A line may be a graph bridge yet be safe for maintenance if every city still has access to another functioning plant.
11. **Dijkstra:** use `length_km`, not cost or capacity, as the path weight. Failed edges are excluded.
12. **Repair benchmark:** for case 4, each repair takes one equal time step. The objective is the sum of population without power over the `k` repair intervals (`N_0` through `N_(k-1)`). Greedy chooses the failed edge that immediately restores the largest population; ties use edge ID. Nearest-first sorts failed edges by their own `length_km`. Brute-force optimal minimizes person-steps over all repair permutations and is limited to small fault counts; ties use edge ID.

---

## Backend algorithm checks

From the repository root, compile and run the focused backend tests:

```powershell
g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror tests/backend_algorithms_test.cpp -o backend_algorithms_test.exe
.\backend_algorithms_test.exe
```

The checks cover the case 1 MST and N-1 impact, case 3 Tarjan/N-1 and max-flow allocation, and case 4 connectivity and repair strategies. They do not validate the Raylib UI or the not-yet-integrated application entry point.

Edmonds-Karp preserves node input order and traverses transmission edges by ascending edge ID. The case 3 test locks the resulting per-city reference allocation.

## 3. Test case 1 — Sanity grid

**File:** `test_case_1_sanity.txt`

| Property | Value |
|---|---:|
| Nodes | 5 (1 plant, 1 substation, 3 cities) |
| Candidate edges | 6 |
| Operating mode | `MST` |
| Injected faults | `EDGE E05` |
| Total city population | 45,000 |
| Total city demand | 90 MW |
| Plant supply | 100 MW |

### 3.1 Kruskal

Sorted candidate order:

`E04 (2) → E02 (3) → E01 (4) → E05 (4) → E03 (5) → E06 (10)`

Accepted MST edges:

| Accepted edge | Cost | Reason |
|---|---:|---|
| E04 — Ha Noi–Hai Phong | 2 | Joins two city components |
| E02 — North Hub–Ha Noi | 3 | Connects Hanoi to the hub |
| E01 — Hoa Binh–North Hub | 4 | Connects the plant |
| E05 — Hai Phong–Ninh Binh | 4 | Adds Ninh Binh |

`E03` and `E06` are rejected because their endpoints are already connected.

**MST cost = 2 + 3 + 4 + 4 = 13 cost units.**

### 3.2 Tarjan and N-1

On the healthy MST:

- Bridges: `E01, E02, E04, E05` (all four edges).
- Articulation points: `S_NORTH, C_HA_NOI, C_HAI_PHONG`.

Single-edge N-1 scan, one failure at a time from the healthy MST:

| Failed edge | Cities without a functioning plant | Population without power |
|---|---|---:|
| E01 | Ha Noi, Hai Phong, Ninh Binh | 45,000 |
| E02 | Ha Noi, Hai Phong, Ninh Binh | 45,000 |
| E04 | Hai Phong, Ninh Binh | 35,000 |
| E05 | Ninh Binh | 20,000 |

All 4 of 4 single failures disconnect the graph: **graph-connected reliability = 0/4 = 0%**.

### 3.3 Injected fault and BFS/DFS

The file injects `EDGE E05`.

Components after the fault:

- Plant-connected component: `P_HOA_BINH — S_NORTH — C_HA_NOI — C_HAI_PHONG`.
- Isolated component: `C_NINH_BINH`.

Only Ninh Binh cannot reach a functioning plant.

**Population without power = 20,000.**

Tarjan on the post-fault graph:

- Bridges: `E01, E02, E04`.
- Articulation points: `S_NORTH, C_HA_NOI`.

### 3.4 Max-flow

Healthy MST:

- Total demand = `20 + 30 + 40 = 90 MW`.
- Plant supply = `100 MW`.
- Max-flow = **90 MW**.
- Reference city flows: Ha Noi `20/20 GREEN`; Hai Phong `30/30 GREEN`; Ninh Binh `40/40 GREEN`.
- Min-cut: city-to-sink demand arcs `20 + 30 + 40 = 90 MW`.

After injected fault E05:

- Max-flow = **50 MW**.
- Ha Noi `20/20 GREEN`; Hai Phong `30/30 GREEN`; Ninh Binh `0/40 GRAY`.
- Min-cut: Ha Noi and Hai Phong sink arcs, `20 + 30 = 50 MW`.
- The 20,000 people in Ninh Binh are also the blackout population.

### 3.5 Repair, Dijkstra, maintenance

- Repair set: `{E05}`. Greedy, nearest-first, and optimal all repair `E05`; Ninh Binh's 20,000 people regain connectivity.
- Healthy-state shortest route from Hoa Binh to Ninh Binh: `P_HOA_BINH → S_NORTH → C_HA_NOI → C_HAI_PHONG → C_NINH_BINH`, edges `E01,E02,E04,E05`, total `45 km`. After E05 fails, no route exists until it is repaired.
- Maintenance is evaluated on the currently faulted graph:
  - `E01`: **BLOCKED**; Ha Noi and Hai Phong (25,000 people) would lose their remaining plant connection.
  - `E04`: **BLOCKED**; Hai Phong (15,000 people) would lose its plant connection.

---

## 4. Test case 2 — Vietnam-inspired regional grid

**File:** `test_case_2_regional_grid.txt`

| Property | Value |
|---|---:|
| Nodes | 22 (3 plants, 8 cities, 11 substations) |
| Candidate edges | 40 |
| Default operating mode | `MST` |
| Redundancy budget | 250 cost units |
| Injected faults | None |
| Total city population | 21,800,000 |
| Total city demand | 1,550 MW |
| Total plant supply | 2,400 MW |

### 4.1 Kruskal

The 21 backbone edges `E01` through `E21` have unique costs `1` through `21` and form a spanning tree. Kruskal accepts all of them.

**MST cost = 1 + 2 + ... + 21 = 231 cost units.**

All additional edges `E22` through `E40` are rejected by the MST because they close cycles after the backbone has connected all 22 nodes.

### 4.2 Tarjan and redundancy budget

On the MST:

- Bridges: `E01` through `E21` (all 21 edges).
- Articulation points: `C_DA_NANG, C_HO_CHI_MINH, C_HUE, P_HOA_BINH, P_IALY, S_CENTRAL_1, S_CENTRAL_2, S_CENTRAL_3, S_NORTH_1, S_NORTH_2, S_NORTH_3, S_SOUTH_1, S_SOUTH_3, S_SOUTH_4, S_SOUTH_5`.

Reference redundancy run using the 250-unit budget:

1. Cheapest unused edge: `E22`, cost 100.
2. Next cheapest: `E23`, cost 101.
3. Next edge `E24` costs 102, but `100 + 101 + 102 = 303`, exceeding the 250 budget.

Therefore add `E22` and `E23` only.

- Added redundancy cost: `201`.
- Total built cost: `231 + 201 = 432`.
- Built edge count: `23`.
- Remaining bridges: `E05` through `E21` (17 bridges).
- Remaining articulation points: `C_DA_NANG, C_HO_CHI_MINH, C_HUE, P_IALY, S_CENTRAL_1, S_CENTRAL_2, S_CENTRAL_3, S_NORTH_2, S_NORTH_3, S_SOUTH_1, S_SOUTH_3, S_SOUTH_4, S_SOUTH_5`.

The two extra links remove four backbone bridges (`E01`–`E04`) from the bridge set. This is a deliberately simple budget demonstration, not a claim that this greedy heuristic is globally optimal for every possible reliability objective.

### 4.3 N-1 reliability

On the 23-edge graph after adding E22 and E23:

- 6 of 23 single-edge failures leave the entire graph connected: **6/23 = 26.09% graph-connected reliability**.
- 17 of 23 failures disconnect the graph.
- However, only four single-edge failures make any city unable to reach every functioning plant:

| Failed edge | Newly unpowered city | Population without power |
|---|---|---:|
| E05 | Hai Phong | 2,000,000 |
| E07 | Vinh | 500,000 |
| E12 | Quy Nhon | 300,000 |
| E14 | Nha Trang | 450,000 |

For the other 19 single-edge failures, blackout population is zero. Some of those failures still split the graph, but each resulting consumer component retains access to at least one of the three plants.

For comparison, on the 21-edge MST before redundancy, graph-connected reliability is `0/21`; the five single failures that cause a blackout are `E04` (Ha Noi, 8,000,000), `E05` (Hai Phong, 2,000,000), `E07` (Vinh, 500,000), `E12` (Quy Nhon, 300,000), and `E14` (Nha Trang, 450,000).

### 4.4 Max-flow

The default MST and the reference MST-plus-`E22`/`E23` graph both have the following max-flow result:

- Total demand = **1,550 MW**.
- Total plant supply = **2,400 MW**.
- Max-flow = **1,500 MW**.
- Unserved demand = **50 MW**.

One valid reference allocation:

| City | Served / demand (MW) | Status |
|---|---:|---|
| Ha Noi | 350 / 350 | GREEN |
| Hai Phong | 180 / 180 | GREEN |
| Vinh | 120 / 120 | GREEN |
| Hue | 100 / 100 | GREEN |
| Da Nang | 160 / 160 | GREEN |
| Quy Nhon | 90 / 90 | GREEN |
| Nha Trang | 50 / 100 | YELLOW |
| Ho Chi Minh City | 450 / 450 | GREEN |

Min-cut capacity = **1,500 MW**, represented by:

- Physical line `E09`: 350 MW.
- Physical line `E17`: 500 MW.
- City-to-sink arcs for Ha Noi, Hai Phong, and Vinh: `350 + 180 + 120 = 650 MW`.

Total: `350 + 500 + 650 = 1,500 MW`.

The per-city allocation is a reference maximum flow; the team should fix traversal order before using exact city-level flows as a strict automated test.

### 4.5 Dijkstra and maintenance

- On the default MST, shortest route Son La → Ho Chi Minh City is `E01,E02,E03,E06,E08,E09,E10,E11,E13,E15,E16`, total **1,565 km**.
- After adding E22 and E23, the shortest route becomes `E22,E06,E08,E09,E10,E11,E13,E15,E16`, total **1,470 km**.
- Maintenance candidates `E03, E08, E15, E16` are **SAFE** in the MST-plus-redundancy operating graph: removing any one leaves every city connected to at least one functioning plant.

---

## 5. Test case 3 — Bottleneck and overload

**File:** `test_case_3_bottleneck_overload.txt`

| Property | Value |
|---|---:|
| Nodes | 10 (2 plants, 4 cities, 4 substations) |
| Candidate edges | 12 |
| Operating mode | `ALL_EDGES` |
| Injected faults | None |
| Total city population | 75,000 |
| Total city demand | 220 MW |
| Total plant supply | 160 MW |

### 5.1 Kruskal

Kruskal accepts, in order:

`E01, E02, E03, E04, E05, E06, E07, E08, E12`

Rejected cycle-forming edges: `E09, E10, E11`.

**MST cost = 1 + 2 + 3 + 4 + 5 + 6 + 7 + 8 + 23 = 59 cost units.**

On the MST:

- Bridges: `E01, E02, E03, E04, E05, E06, E07, E08, E12` (all 9 edges).
- Articulation points: `S_NORTH, S_MID, S_SOUTH`.

### 5.2 Tarjan on the full operating graph and N-1

On all 12 candidate edges:

- Bridges: `E05, E06, E07, E12`.
- Articulation point: `S_SOUTH`.

N-1 scan:

- 8 of 12 failures leave the graph connected: **66.67% graph-connected reliability**.
- Failure `E06` isolates Charlie City (30,000 people).
- Failure `E07` isolates Delta City (15,000 people).
- Failure `E05` disconnects the Southern Plant itself, but the remaining cross-ties allow every city to remain reachable from the Northern Plant; blackout population is zero.
- Failure `E12` isolates only an unused substation; blackout population is zero.

### 5.3 Max-flow and min-cut

- Demand = **220 MW**.
- Supply = **160 MW**.
- Max-flow = **155 MW**.
- Unserved demand = **65 MW**.

One valid reference allocation:

| City | Served / demand (MW) | Status |
|---|---:|---|
| Alpha City | 50 / 50 | GREEN |
| Bravo City | 44 / 70 | YELLOW |
| Charlie City | 40 / 60 | YELLOW |
| Delta City | 21 / 40 | YELLOW |

All four cities remain connected to a plant, so **blackout population = 0** despite 65 MW of unmet demand.

One minimum cut of **155 MW** uses these physical lines:

- `E02`: 50 MW
- `E03`: 40 MW
- `E05`: 60 MW
- `E10`: 1 MW
- `E11`: 4 MW

Total: `50 + 40 + 60 + 1 + 4 = 155 MW`.

The minimum cut is not unique. Edmonds-Karp's residual reachability may instead return transmission lines `E02, E03, E10, E11` (95 MW) plus the super-source-to-`P_SOUTH` supply arc (60 MW), also totaling 155 MW. Both cuts show that usable corridor capacity can be lower than total plant supply.

### 5.4 Dijkstra and maintenance

- Shortest route Northern Plant → Bravo City: `P_NORTH → S_MID → C_BRAVO`, edges `E11,E04`, total **24 km**.
- Maintenance candidates `E03`, `E05`, and `E08` are **SAFE** under the stated rule: removing any one does not make a city lose access to every functioning plant.

---

## 6. Test case 4 — Multi-fault maintenance and rerouting

**File:** `test_case_4_multi_fault_maintenance.txt`

| Property | Value |
|---|---:|
| Nodes | 15 (1 plant, 6 substations, 8 cities) |
| Candidate edges | 18 |
| Operating mode | `ALL_EDGES` |
| Injected faults | 5 failed lines |
| Total city population | 132,000 |
| Total city demand | 220 MW |
| Plant supply | 300 MW |

Injected faults: `E02, E11, E15, E17, E18`.

### 6.1 Kruskal

Accepted MST edges:

`E01,E02,E03,E04,E05,E06,E07,E08,E09,E10,E11,E12,E16,E17`

Rejected edges: `E13,E14,E15,E18`.

**MST cost = 1 + 2 + ... + 12 + 16 + 17 = 111 cost units.**

On the MST:

- Bridges: all 14 accepted edges.
- Articulation points: `S_CORE, S_NORTH, S_CENTRAL, S_SOUTH, S_EAST, S_WEST`.

### 6.2 Tarjan on the full graph and after faults

On the healthy 18-edge candidate graph:

- Bridges: `E01,E03,E04,E06,E07,E09,E10,E12,E17`.
- Articulation points: `S_CORE,S_NORTH,S_CENTRAL,S_SOUTH,S_EAST,S_WEST`.

After the five injected faults:

- Bridges: `E01,E03,E04,E06,E07,E09,E10,E12,E13,E16`.
- Articulation points: `S_CORE,S_NORTH,S_CENTRAL,S_SOUTH`.

### 6.3 BFS/DFS blackout components

After removing `E02,E11,E15,E17,E18`, the graph has three relevant components:

1. Plant-connected main component: `P_MAIN, S_CORE, S_NORTH, S_CENTRAL, S_SOUTH, S_WEST, C_ONE, C_TWO, C_THREE, C_FOUR, C_FIVE, C_SIX`.
2. Isolated East component: `S_EAST, C_SEVEN`; no plant is present.
3. Isolated city: `C_EIGHT`; no plant is present.

Population without power:

- City Seven: 15,000.
- City Eight: 30,000.

**Total population without power = 45,000.**

### 6.4 Max-flow after faults

Healthy graph before faults can deliver all **220 MW** of demand.

After the five failures:

- Max-flow = **175 MW**.
- Unserved demand = **45 MW**.

Reference city allocation:

| City | Served / demand (MW) | Status |
|---|---:|---|
| City One | 35 / 35 | GREEN |
| City Two | 25 / 30 | YELLOW |
| City Three | 40 / 40 | GREEN |
| City Four | 25 / 25 | GREEN |
| City Five | 30 / 30 | GREEN |
| City Six | 20 / 20 | GREEN |
| City Seven | 0 / 25 | GRAY |
| City Eight | 0 / 15 | GRAY |

Minimum cut capacity = **175 MW**, comprising:

- Physical line `E13`: 60 MW.
- City-to-sink arcs for City Three, City Four, City Five, and City Six: `40 + 25 + 30 + 20 = 115 MW`.

Total: `60 + 115 = 175 MW`.

### 6.5 Dijkstra rerouting

The direct line `E02` from Core Hub to North Hub is failed.

Shortest available route Main Plant → City One:

`P_MAIN → S_CORE → S_CENTRAL → S_NORTH → C_ONE`

Edges: `E01,E05,E13,E03`.

Length: `10 + 15 + 12 + 5 = 42 km`.

This is the intended reroute around failed edge `E02`.

### 6.6 Repair strategy comparison

Repair-time model: each repair consumes one equal time step. Start with 45,000 people without power.

Failed edges and their modeled lengths:

| Edge | Length (km) | Immediate population restored if repaired first |
|---|---:|---:|
| E02 | 8 | 0 |
| E11 | 30 | 15,000 |
| E15 | 15 | 15,000 |
| E17 | 5 | 30,000 |
| E18 | 18 | 15,000 |

Why these gains occur:

- Repairing `E17` reconnects City Eight (30,000 people).
- Repairing any one of `E11`, `E15`, or `E18` reconnects East Hub and City Seven (15,000 people).
- `E02` is not required for connectivity because the surviving route through `E05 + E13` already connects North Hub to the plant.

**Greedy:**

1. `E17` — restores 30,000 people.
2. `E11` — restores 15,000 people (ties with E15/E18; lowest edge ID wins).
3. `E02` — restores 0 additional people.
4. `E15` — restores 0 additional people.
5. `E18` — restores 0 additional people.

**Nearest-first:**

1. `E17` (5 km).
2. `E02` (8 km).
3. `E15` (15 km).
4. `E18` (18 km).
5. `E11` (30 km).

**Brute-force optimal:**

`E17 → E11 → E02 → E15 → E18` under the equal-duration person-step objective and edge-ID tie-break. It matches Greedy for this dataset.

Population-without-power over repair intervals:

| Strategy | Population-time calculation | Total |
|---|---|---:|
| Greedy | `45,000 + 15,000 + 0 + 0 + 0` | 60,000 person-steps |
| Nearest-first | `45,000 + 15,000 + 15,000 + 0 + 0` | 75,000 person-steps |
| Brute-force optimal | `45,000 + 15,000 + 0 + 0 + 0` | 60,000 person-steps |

This example intentionally demonstrates that nearest-first can waste one repair interval on an edge that restores no additional consumers, while Greedy and exhaustive optimal select a high-impact repair first.

### 6.7 Scheduled maintenance

Evaluate the maintenance candidates against the already faulted operating graph:

- `E01`: **BLOCKED**. Removing the plant's only connection disconnects Cities One through Six from the functioning plant: `12,000 + 18,000 + 22,000 + 10,000 + 16,000 + 9,000 = 87,000` people newly lose power.
- `E05`: **SAFE**. The Central Hub remains connected through `E08 + E14`.
- `E08`: **SAFE**. The South Hub remains connected through `E14 + E05`.

---

## 7. QA verification checklist

### File/parser checks

- [ ] UTF-8 text; blank lines and leading-whitespace `#` comments are ignored.
- [ ] `GRID_DATASET 1` is recognized.
- [ ] Header order is fixed and all mandatory sections exist, including zero-count sections.
- [ ] Declared node, edge, fault, and maintenance counts match the number of data records.
- [ ] IDs are unique and all edge endpoints/fault/maintenance references resolve.
- [ ] All normalized coordinates are in `[0,1]`.
- [ ] Node type conventions are respected (plants generate, cities consume, substations have zero supply/demand/population).
- [ ] Numeric fields are finite and non-negative; latitude/longitude ranges are checked.
- [ ] Parser rejects trailing unexpected fields and does not partially overwrite the current graph on failure.

### Algorithm checks

- [ ] Kruskal uses `(cost, edge_id)` tie-breaking and returns the listed MST edges/costs.
- [ ] Tarjan results are checked separately on the MST, full operating graph, and post-fault graph where listed.
- [ ] N-1 failures are tested independently from the same healthy baseline.
- [ ] Blackout population counts only cities unable to reach every functioning plant.
- [ ] Max-flow total and min-cut capacity match the invariant values in this README.
- [ ] Per-city max-flow values are compared only after deterministic traversal order is agreed.
- [ ] Dijkstra uses `length_km` and excludes failed edges.
- [ ] Repair strategies use the same fault set, equal repair duration, objective, and tie-break rule.
- [ ] Maintenance checks compare powered-city reachability before and after each temporary shutdown.

### Important implementation decisions still requiring team agreement

1. Member 1 and Member 2 must confirm the residual-network convention for undirected capacity-limited lines.
2. Member 1 and Member 4 must approve the schema and C++ data structures before the parser and graph model are implemented.
3. The team must choose deterministic max-flow adjacency traversal if exact per-city sink-edge flows are to be tested.
4. The team must confirm that `MST_PLUS_REDUNDANCY` uses the cheapest eligible links under the cost budget for the case 2 reference run.
5. Member 3 should check the normalized coordinates against the final Vietnam map asset and may adjust only the map-placement fields without changing graph IDs or algorithm weights.

## 8. Suggested adoption workflow

1. Share `SCHEMA_PROPOSAL.md` with Member 1 and Member 4.
2. Agree on the five implementation decisions above.
3. Implement the parser against case 1 first.
4. Verify Kruskal and Tarjan on case 1 before loading the larger regional dataset.
5. Run cases 3 and 4 once max-flow, fault handling, and repair comparison are implemented.
6. If the team changes the schema, increment its version and update all four datasets together.
