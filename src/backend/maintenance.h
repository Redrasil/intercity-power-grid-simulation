#ifndef POWER_GRID_MAINTENANCE_H
#define POWER_GRID_MAINTENANCE_H

#include "connectivity.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace power_grid {

enum class RepairStrategy {
    GREEDY,
    NEAREST_FIRST,
    EXHAUSTIVE_OPTIMAL
};

struct RepairPlanResult {
    bool success = false;
    RepairStrategy strategy = RepairStrategy::GREEDY;
    std::vector<std::string> repairOrder;
    std::vector<std::uint64_t> populationWithoutPowerByStep;
    std::uint64_t cumulativePersonSteps = 0;
    std::string message;
};

struct RepairComparisonResult {
    bool success = false;
    RepairPlanResult greedy;
    RepairPlanResult nearestFirst;
    RepairPlanResult exhaustiveOptimal;
    std::string message;
};

namespace detail {

inline bool addPopulationSteps(
    std::uint64_t value,
    std::uint64_t& total) {
    if (value > std::numeric_limits<std::uint64_t>::max() - total) {
        return false;
    }
    total += value;
    return true;
}

inline std::vector<Fault> faultsAfterRepair(
    const std::vector<Fault>& faults,
    const std::string& repairedEdgeId) {
    std::vector<Fault> remaining;
    remaining.reserve(faults.size());
    for (const Fault& fault : faults) {
        if (fault.type != FaultType::EDGE || fault.targetId != repairedEdgeId) {
            remaining.push_back(fault);
        }
    }
    return remaining;
}

inline RepairPlanResult evaluateRepairOrder(
    const GraphDataset& graph,
    const std::vector<std::string>& operatingEdgeIds,
    const std::vector<Fault>& initialFaults,
    const std::vector<std::string>& order,
    RepairStrategy strategy) {
    RepairPlanResult result;
    result.strategy = strategy;
    result.repairOrder = order;
    std::vector<Fault> faults = initialFaults;

    for (const std::string& edgeId : order) {
        const ConnectivityResult state =
            analyzeConnectivity(graph, operatingEdgeIds, faults);
        if (!state.success) {
            result.message = state.message;
            return result;
        }
        result.populationWithoutPowerByStep.push_back(state.blackoutPopulation);
        if (!addPopulationSteps(
                state.blackoutPopulation, result.cumulativePersonSteps)) {
            result.message = "Cumulative person-steps exceed the supported range.";
            return result;
        }
        faults = faultsAfterRepair(faults, edgeId);
    }

    result.success = true;
    result.message = "Repair order evaluated using equal-duration person-steps.";
    return result;
}

inline bool prepareRepairInputs(
    const GraphDataset& graph,
    const std::vector<std::string>& operatingEdgeIds,
    const std::vector<Fault>& initialFaults,
    detail::OperationalGraphView& view,
    std::vector<std::string>& failedOperatingEdgeIds,
    std::string& error) {
    if (graph.directed) {
        error = "Repair-order analysis requires an undirected graph.";
        return false;
    }
    if (!detail::buildOperationalGraphView(
            graph, operatingEdgeIds, initialFaults, view, error)) {
        return false;
    }

    std::vector<std::string> selectedIds = operatingEdgeIds;
    std::sort(selectedIds.begin(), selectedIds.end());
    for (const Fault& fault : initialFaults) {
        if (fault.type == FaultType::EDGE &&
            std::binary_search(selectedIds.begin(), selectedIds.end(),
                               fault.targetId)) {
            failedOperatingEdgeIds.push_back(fault.targetId);
        }
    }
    std::sort(failedOperatingEdgeIds.begin(), failedOperatingEdgeIds.end());

    for (const std::string& edgeId : failedOperatingEdgeIds) {
        const Edge* edge = view.edgesById.at(edgeId);
        if (!std::isfinite(edge->lengthKm) || edge->lengthKm < 0.0) {
            error = "Failed operating edges must have finite non-negative lengths.";
            return false;
        }
    }
    return true;
}

}  // namespace detail

inline RepairComparisonResult compareRepairStrategies(
    const GraphDataset& graph,
    const std::vector<std::string>& operatingEdgeIds,
    const std::vector<Fault>& initialFaults,
    std::size_t exhaustiveFaultLimit = 6) {
    RepairComparisonResult result;
    detail::OperationalGraphView view;
    std::vector<std::string> failedEdgeIds;
    if (!detail::prepareRepairInputs(
            graph, operatingEdgeIds, initialFaults, view,
            failedEdgeIds, result.message)) {
        return result;
    }

    std::vector<std::string> greedyOrder;
    std::vector<std::string> remaining = failedEdgeIds;
    std::vector<Fault> activeFaults = initialFaults;
    while (!remaining.empty()) {
        const ConnectivityResult current =
            analyzeConnectivity(graph, operatingEdgeIds, activeFaults);
        if (!current.success) {
            result.message = current.message;
            return result;
        }

        std::string selected;
        std::uint64_t bestRecoveredPopulation = 0;
        bool haveSelection = false;
        for (const std::string& candidate : remaining) {
            const std::vector<Fault> candidateFaults =
                detail::faultsAfterRepair(activeFaults, candidate);
            const ConnectivityResult afterRepair =
                analyzeConnectivity(graph, operatingEdgeIds, candidateFaults);
            if (!afterRepair.success) {
                result.message = afterRepair.message;
                return result;
            }
            const std::uint64_t recoveredPopulation =
                current.blackoutPopulation > afterRepair.blackoutPopulation
                    ? current.blackoutPopulation - afterRepair.blackoutPopulation
                    : 0;
            if (!haveSelection ||
                recoveredPopulation > bestRecoveredPopulation ||
                (recoveredPopulation == bestRecoveredPopulation &&
                 candidate < selected)) {
                selected = candidate;
                bestRecoveredPopulation = recoveredPopulation;
                haveSelection = true;
            }
        }

        greedyOrder.push_back(selected);
        activeFaults = detail::faultsAfterRepair(activeFaults, selected);
        remaining.erase(
            std::find(remaining.begin(), remaining.end(), selected));
    }

    result.greedy = detail::evaluateRepairOrder(
        graph, operatingEdgeIds, initialFaults, greedyOrder,
        RepairStrategy::GREEDY);
    if (!result.greedy.success) {
        result.message = result.greedy.message;
        return result;
    }

    std::vector<std::string> nearestOrder = failedEdgeIds;
    std::sort(nearestOrder.begin(), nearestOrder.end(),
              [&view](const std::string& leftId, const std::string& rightId) {
                  const double leftLength = view.edgesById.at(leftId)->lengthKm;
                  const double rightLength = view.edgesById.at(rightId)->lengthKm;
                  return leftLength != rightLength
                             ? leftLength < rightLength
                             : leftId < rightId;
              });
    result.nearestFirst = detail::evaluateRepairOrder(
        graph, operatingEdgeIds, initialFaults, nearestOrder,
        RepairStrategy::NEAREST_FIRST);
    if (!result.nearestFirst.success) {
        result.message = result.nearestFirst.message;
        return result;
    }

    result.exhaustiveOptimal.strategy = RepairStrategy::EXHAUSTIVE_OPTIMAL;
    if (failedEdgeIds.size() > exhaustiveFaultLimit) {
        result.exhaustiveOptimal.message =
            "Exhaustive search skipped because the failed-edge count exceeds "
            "the configured limit.";
        result.success = true;
        result.message =
            "Greedy and nearest-first plans completed; exhaustive search skipped.";
        return result;
    }

    std::vector<std::string> candidateOrder = failedEdgeIds;
    std::sort(candidateOrder.begin(), candidateOrder.end());
    bool haveOptimalPlan = false;
    do {
        const RepairPlanResult candidate = detail::evaluateRepairOrder(
            graph, operatingEdgeIds, initialFaults, candidateOrder,
            RepairStrategy::EXHAUSTIVE_OPTIMAL);
        if (!candidate.success) {
            result.message = candidate.message;
            return result;
        }
        if (!haveOptimalPlan ||
            candidate.cumulativePersonSteps <
                result.exhaustiveOptimal.cumulativePersonSteps) {
            result.exhaustiveOptimal = candidate;
            haveOptimalPlan = true;
        }
    } while (std::next_permutation(
        candidateOrder.begin(), candidateOrder.end()));

    result.success = true;
    result.message = "Greedy, nearest-first, and exhaustive plans completed.";
    return result;
}

}  // namespace power_grid

#endif  // POWER_GRID_MAINTENANCE_H
