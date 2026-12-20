# Inter-City Power Grid Simulation

## Current interactive demo

The application entry point currently connects the shared graph model and backend algorithms to the Raylib Canvas using a small in-memory demonstration graph. Dataset import/export and the full control panel are not integrated yet; those will replace the temporary demo graph when the corresponding frontend modules are available.

Keyboard controls:

- `1`: display the Kruskal minimum spanning tree.
- `2`: show BFS components and blackout population for the current fault state.
- `3`: scan independent single-edge failures for graph-connected N-1 reliability.
- `4`: show Edmonds-Karp maximum flow for the current fault state.
- `5`: compare greedy, nearest-first, and exhaustive repair orders.
- `6`: show a Dijkstra route from the main plant to Bravo City.
- `7`: select graph-center locations for backup generators in areas without a functioning plant.
- `F`: toggle the demo's initial line faults.
- `0`: return to the overview; `R` fits the map; `Esc` exits.

The graph, Kruskal, BFS/Tarjan/N-1, Dijkstra, max-flow, and maintenance APIs are implemented under [`src/backend/`](src/backend/). Focused algorithm tests are in [`tests/backend_algorithms_test.cpp`](tests/backend_algorithms_test.cpp).