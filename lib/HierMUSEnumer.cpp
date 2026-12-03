#include <algorithm>
#include <iostream>
#include <vector>

#include "HierMUSEnumer.h"
#include "Marco.h"
#include "ReMUS.h"

namespace HierMUS {
using std::vector;

HierMUSEnumer::HierMUSEnumer(SubProblem &prob, MUSEnumOptions &mo)
    : MusEnumerator(prob, mo), frontier_idx{0},
      track_muses{mo.restarts_enabled} {
  if (mo.map_enumeration_alg == ALG_REMUS) {
    if (mo.subproblem_structure != STR_FLAT ||
        mo.subproblem_binarize != BIN_NONE) {
      error("Warning: Hierarchical ReMUS has not been implemented. "
            "Results will be incorrect!");
    }
    inner_enum = new ReMUS(prob, mo, subsetMap);
  } else {
    inner_enum = new Marco(prob, mo, subsetMap);
  }

  inner_enum->setUnsatCallback([&](const Selection &s) {
    {
      std::stringstream ss;
      ss << "SubEnumerator adding set: " << s << " to candidates";
      log(ss.str());
    }

    if (frontier_idx != -1) {
      {
        std::stringstream ss;
        ss << "Unsetting: " << candidates[frontier_idx];
        log(ss.str());
      }
      candidates[frontier_idx].setMinimal(false);
    }
    unsatUnion = sel_union(unsatUnion, s);

    candidates.push_back(subsetMap->expand(s, s));
  });

  Statistics &stats = inner_enum->getStatistics();
  stats.restarts_enabled = mo.restarts_enabled;
  stats.addCounts(subProblem.getTree().getCounts());

  Selection root = subsetMap->getRootSelector();
  root.setMinimal(true);
  candidates.push_back(root);
  loadNextCandidate();
}
HierMUSEnumer::~HierMUSEnumer() { delete subsetMap; }

void HierMUSEnumer::setFrontier(const Selection &) {}

void HierMUSEnumer::loadNextCandidate() {
  Statistics &stats = inner_enum->getStatistics();
  if (stats.shouldRestart()) {
    log("Restarting in flat mode");
    // Keep every set the hierarchical search had not finished with; see
    // searchDeferred().
    for (const Selection &c : candidates)
      defer(c);
    defer(current_frontier);
    candidates.clear();
    // The frontier and the sets found below it belonged to the list just
    // cleared, so there is nothing left to expand.
    frontier_idx = -1;
    unsatUnion = {};
    Selection leaves = subsetMap->getLeavesSelector();
    leaves.setMinimal(false);
    candidates.push_back(leaves);
    stats.restarts_enabled = false;
    stats.should_restart = false;
    stats.restarts++;
  }

  // Expand frontier
  if (frontier_idx != -1) {
    if (unsatUnion.empty()) {
      candidates[frontier_idx] =
          subsetMap->expand(candidates[frontier_idx], candidates[frontier_idx]);
    } else {
      candidates[frontier_idx] =
          subsetMap->expand(candidates[frontier_idx], unsatUnion);
      unsatUnion = {};
    }
  }

  Selection top = candidates.back();
  candidates.pop_back();
  if (!top.isLeaves()) {
    frontier_idx = static_cast<int>(candidates.size());
    candidates.push_back(top);
  } else {
    frontier_idx = -1;
  }
  current_frontier = top;
  inner_enum->setFrontier(top);
}

// The leaves (constraint ids) of the nodes a selection includes. A partly
// expanded selection can still select a parent whose child was excluded, so
// the included nodes, not the selected ones, define the set.
static std::set<std::string> includedLeaves(const Selection &s) {
  std::set<std::string> leaves;
  for (const MapNode *node : s.const_included().get_nodes()) {
    std::set<std::string> node_leaves = node->getLeaves();
    leaves.insert(node_leaves.begin(), node_leaves.end());
  }
  return leaves;
}

void HierMUSEnumer::recordMUS(const Selection &mus) {
  if (track_muses)
    found_muses.push_back(includedLeaves(mus));
}

void HierMUSEnumer::defer(const Selection &candidate) {
  if (candidate.const_included().empty())
    return;
  Selection flat; // selects the included nodes directly, for reporting
  for (const MapNode *node : candidate.const_included().get_nodes())
    flat.select(node);
  deferred.push_back({includedLeaves(candidate), flat});
}

// Called once the search on the leaves is exhausted. Every deferred set is
// unsatisfiable, and every MUS the leaves search could not reach equals one
// of them, so taking them smallest first, a set is a MUS exactly when no MUS
// already reported is a subset of it.
bool HierMUSEnumer::searchDeferred() {
  if (deferred_next == 0)
    std::stable_sort(deferred.begin(), deferred.end(),
                     [](const Deferred &a, const Deferred &b) {
                       return a.leaves.size() < b.leaves.size();
                     });
  while (deferred_next < deferred.size()) {
    const Deferred &d = deferred[deferred_next++];
    bool contains_mus = std::any_of(
        found_muses.begin(), found_muses.end(),
        [&](const std::set<std::string> &mus) {
          return std::includes(d.leaves.begin(), d.leaves.end(), mus.begin(),
                               mus.end());
        });
    if (contains_mus)
      continue;
    log("Reporting a set dropped by the restart");
    current_mus = d.selection;
    current_mus.setMinimal(true);
    current_is_deferred = true;
    recordMUS(current_mus);
    return true;
  }
  return false;
}

bool HierMUSEnumer::search() {
  current_mus = empty_selection;
  current_is_deferred = false;
  while (!mopts.timedOut()) {
    if (inner_enum->search()) {
      if (frontier_idx != -1) {
        {
          std::stringstream ss;
          ss << "Unsetting: " << candidates[frontier_idx];
          log(ss.str());
        }
        candidates[frontier_idx].setMinimal(false);
      }
      current_mus = inner_enum->getCurrentMUS();
      recordMUS(current_mus);
      return true;
    }
    // A pending restart must still happen when no candidates are left, or the
    // frontier it interrupted is abandoned.
    if (candidates.empty() && !inner_enum->getStatistics().shouldRestart())
      return searchDeferred();
    loadNextCandidate();
  }
  return false;
}

void HierMUSEnumer::printMUS(void) {
  if (mopts.timedOut()) {
    if (candidates.empty()) {
      log("Finished early. No remaining candidates.");
    } else if (mopts.print_leftover) {
      log("Finished early. Last (non-minimal) candidate:", 0);
      mopts.solution(subProblem.getSolStr(candidates.back()));
    } else {
      log("Finished early. Remaining candidate not printed (--no-leftover)", 0);
    }
    return;
  }
  if (!current_mus.empty()) {
    // A dropped set is a MUS only if every check before it was exact; it
    // was found before the MUSes it is compared with, so any timeout counts.
    reportMUS(current_mus,
              current_is_deferred && subProblem.unknownChecks() > 0);
  }
}

Statistics &HierMUSEnumer::getStatistics(void) {
  return inner_enum->getStatistics();
}

} // namespace HierMUS
