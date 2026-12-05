#include "backend/graph.h"
#include "backend/kruskal.h"

#include <exception>
#include <iomanip>
#include <iostream>

int main() {
    try {
        power_grid::Graph graph;
        graph.addVertex(0, "City A", 0.18, 0.30);
        graph.addVertex(1, "City B", 0.40, 0.22);
        graph.addVertex(2, "City C", 0.62, 0.38);
        graph.addVertex(3, "City D", 0.82, 0.24);
        graph.addVertex(4, "City E", 0.48, 0.72);

        graph.addEdge(0, 1, 120.0);
        graph.addEdge(0, 2, 260.0);
        graph.addEdge(1, 2, 90.0, true);
        graph.addEdge(1, 4, 180.0);
        graph.addEdge(2, 3, 110.0);
        graph.addEdge(2, 4, 140.0);
        graph.addEdge(3, 4, 230.0);

        const power_grid::MSTResult result = power_grid::findMinimumSpanningTree(graph);
        std::cout << result.message << '\n';
        for (const power_grid::Edge& edge : result.edges) {
            std::cout << graph.vertex(edge.from).name << " -- "
                      << graph.vertex(edge.to).name << " : "
                      << edge.weight << " km"
                      << (edge.required ? " [required]" : "") << '\n';
        }
        std::cout << std::fixed << std::setprecision(1)
                  << "Total grid length: " << result.totalWeight << " km\n";

        return result.success ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << "Error: " << error.what() << '\n';
        return 1;
    }
}
