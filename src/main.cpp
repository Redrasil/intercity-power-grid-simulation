#include "backend/graph.h"
#include "backend/kruskal.h"

#include <iomanip>
#include <iostream>

int main() {
    power_grid::GraphDataset dataset;
    dataset.name = "sanity_grid";
    dataset.directed = false;
    dataset.operatingMode = "MST";

    dataset.nodes = {
        {"P_HOA_BINH", power_grid::NodeType::PLANT, "Hoa_Binh_Hydro",
         20.817, 105.337, 0.48, 0.27, 100.0, 0.0, 0},
        {"S_NORTH", power_grid::NodeType::SUBSTATION, "Northern_Hub",
         20.950, 105.650, 0.53, 0.29, 0.0, 0.0, 0},
        {"C_HA_NOI", power_grid::NodeType::CITY, "Ha_Noi",
         21.028, 105.854, 0.58, 0.25, 0.0, 20.0, 10000},
        {"C_HAI_PHONG", power_grid::NodeType::CITY, "Hai_Phong",
         20.844, 106.688, 0.68, 0.28, 0.0, 30.0, 15000},
        {"C_NINH_BINH", power_grid::NodeType::CITY, "Ninh_Binh",
         20.250, 105.974, 0.59, 0.37, 0.0, 40.0, 20000},
    };

    dataset.edges = {
        {"E01", "P_HOA_BINH", "S_NORTH", 4, 100.0, 10.0},
        {"E02", "S_NORTH", "C_HA_NOI", 3, 100.0, 15.0},
        {"E03", "S_NORTH", "C_HAI_PHONG", 5, 50.0, 20.0},
        {"E04", "C_HA_NOI", "C_HAI_PHONG", 2, 70.0, 8.0},
        {"E05", "C_HAI_PHONG", "C_NINH_BINH", 4, 40.0, 12.0},
        {"E06", "C_HA_NOI", "C_NINH_BINH", 10, 30.0, 25.0},
    };

    const power_grid::MSTResult result = power_grid::findMinimumSpanningTree(dataset);
    std::cout << result.message << '\n';
    if (!result.success) {
        return 1;
    }

    double totalLengthKm = 0.0;
    for (const power_grid::Edge& edge : result.edges) {
        std::cout << edge.id << ": " << edge.from << " -- " << edge.to
                  << " | " << edge.constructionCost << " cost units"
                  << " | " << edge.lengthKm << " km\n";
        totalLengthKm += edge.lengthKm;
    }

    std::cout << "MST construction cost: " << result.totalConstructionCost << " cost units\n"
              << std::fixed << std::setprecision(1)
              << "Total selected route length: " << totalLengthKm << " km\n";

    return result.isSpanningTree ? 0 : 1;
}
