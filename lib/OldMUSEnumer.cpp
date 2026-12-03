#include <iostream>
#include <vector>

#include "Marco.h"
#include "OldMUSEnumer.h"
#include "ReMUS.h"

namespace HierMUS {
using std::vector;

void allow_excludes(Selection &s) {
  s.allow_excludes();
}

OldMUSEnumer::OldMUSEnumer(SubProblem &prob, MUSEnumOptions &mo)
    : MusEnumerator(prob, mo), needs_expansion{true} {
  if (mopts.map_enumeration_alg == ALG_REMUS) {
    inner_enum = new ReMUS(prob, mo, subsetMap);
  } else if (mopts.map_enumeration_alg == ALG_MARCO) {
    inner_enum = new Marco(prob, mo, subsetMap);
  }

  inner_enum->setUnsatCallback([&](const Selection &s) {
    frontier = sel_union(frontier, s);
    if (!mopts.map_enum_focus_mode) {
      allow_excludes(frontier);
    }

    std::stringstream ss;
    ss << "OldMUSEnumer: SubEnumerator adding set: " << s
       << " to frontier, resulting in " << frontier;
    log(ss.str());
  });

  Selection root = subsetMap->getRootSelector();
  frontier = subsetMap->expand(root, root);
  inner_enum->setFrontier(frontier);
  needs_expansion = !frontier.isLeaves();
  frontier = empty_selection;
  subsetMap->enableTempBlocking();
}
OldMUSEnumer::~OldMUSEnumer() { delete subsetMap; }

void OldMUSEnumer::setFrontier(const Selection &) {}

bool OldMUSEnumer::search() {
  while (inner_enum->search()) {
    if (!needs_expansion) {
      current_mus = inner_enum->getCurrentMUS();
      return true;
    }
  }

  current_mus = empty_selection;
  if (needs_expansion) {
    frontier = subsetMap->expand(frontier, frontier);
    if (!mopts.map_enum_focus_mode)
      allow_excludes(frontier);

    needs_expansion = !frontier.isLeaves();
    inner_enum->setFrontier(frontier);
    frontier = empty_selection;
    subsetMap->reset();
    return search();
  }

  return false;
}

void OldMUSEnumer::printMUS(void) {
  if (mopts.timedOut()) {
    if (frontier.empty()) {
      log("Finished early. No remaining frontier.");
    } else if (mopts.print_leftover) {
      log("Finished early. Last frontier, not shrunk to a MUS:", 0);
      mopts.solution(subProblem.getLeftoverStr(frontier));
    } else {
      log("Finished early. Remaining frontier not printed (--no-leftover)", 0);
    }
    return;
  }
  if (!current_mus.empty()) {
    reportMUS(current_mus);
  }
}

Statistics &OldMUSEnumer::getStatistics(void) {
  return inner_enum->getStatistics();
}

} // namespace HierMUS
