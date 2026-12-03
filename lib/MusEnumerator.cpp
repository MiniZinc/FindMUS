#include <sstream>
#include <string>

#include "MinisatSubsetMap.h"
#include "MusEnumerator.h"

namespace HierMUS {
using std::set;
using std::string;

void MusEnumerator::log(const std::string& msg, unsigned int level) const {
  mopts.log(MUSEnumOptions::LOG_ENUM, msg, level);
}

void MusEnumerator::error(const std::string& msg) const {
  mopts.error(MUSEnumOptions::LOG_ENUM, msg);
}

bool MusEnumerator::shrink(Selection &m, const NodeSet &c) {
  switch (mopts.map_shrink_alg) {
  case SH_MAP_QX:
    return qx_with_map(m, c);
  case SH_QX:
    return qx(m, c);
  case SH_QX2:
    return qx2(m, c);
  case SH_MAP_LIN:
    return linear_shrink_with_map(m, c);
  case SH_LIN:
    return linear_shrink(m, c);
  }
  assert(false);
  return false;
}

bool MusEnumerator::process_native(Selection &model) {
  if (!mopts.subproblem_native_shrink)
    return false;

  ShrunkSet shrunk = subProblem.getShrunk();

  if (shrunk.con_ids.empty()) {
    error("Not supported: MusEnumerator::native_shrink");
    exit(EXIT_FAILURE);
  }

  log("Using MusEnumerator::native_shrink");

  if (mopts.map_shrink_frontier) {
    model.shrinkTo(shrunk.con_ids);
    return false;
  }

  // This just works on the flat leaf nodes
  model = subsetMap->convertConIds(shrunk.con_ids);

  return shrunk.minimal;
}

bool MusEnumerator::linear_shrink(Selection &model,
                                  const NodeSet &criticals) {
  if (process_native(model))
    return true;

  NodeSet selected_copy = model.const_selected();
  for (const MapNode *mn : selected_copy) {
    if (model.size() == 1)
      break;
    if (mopts.timedOut())
      return false;
    if (criticals.find(mn) != criticals.end())
      continue;
    if (!model.isSelected(mn))
      continue;

    model.exclude(mn);
    stats.madeSatCheck();
    if (subProblem.check(model)) {
      stats.foundSatSet();
      model.select(mn);
    } else {
      stats.foundUnSatSet();
      if (process_native(model))
        return true;
    }
  }
  return true;
}

bool MusEnumerator::linear_shrink_with_map(Selection &model,
                                           const NodeSet &) {
  if (process_native(model))
    return true;

  Selection u = model;
  do {
    subsetMap->pushTempBlockSupersets(u);
    stats.madeMapCall();
    Selection m = subsetMap->getSelection(u);
    subsetMap->popTempBlock();

    if (m.empty())
      break;
    if (mopts.timedOut())
      return false;

    stats.madeSatCheck();
    if (subProblem.check(m)) {
      stats.foundSatSet();
      subsetMap->blockSubsets(m);
    } else {
      stats.foundUnSatSet();
      if (process_native(m))
        return true;
      u = m;
    }
  } while (true);
  model = u;

  model.updateIncludeExclude();
  return true;
}

#define QXTimeOut OptionalSelection()
#define QXEarlyMin(S) OptionalSelection(S, true, true);
#define QXEarlyNonMin(S) OptionalSelection(S, true, false);

OptionalSelection MusEnumerator::qx_back(Selection B, size_t D, Selection C,
                                         const NodeSet &criticals) {
  if (mopts.timedOut())
    return QXTimeOut;

  if (D > 0 && !B.empty()) {
    stats.madeSatCheck();
    if (!subProblem.check(B)) {
      stats.foundUnSatSet();

      if (mopts.subproblem_native_shrink) {
        if (process_native(B))
          return QXEarlyMin(B);
        return QXEarlyNonMin(B);
      }

      return empty_sel(C);
    } else {
      stats.foundSatSet();
    }
  }
  if (C.size() == 1)
    return C;

  Selection C1, C2;
  sel_split(C, C1, C2);

  OptionalSelection D2, D1;
  if (C2.size() == 1 && is_subset(C2, criticals)) {
    D2 = C2;
  } else {
    D2 = qx_back(sel_union(B, C1), C1.size(), C2, criticals);
    if (D2.timedout || D2.early_return)
      return D2;
  }

  if (C1.size() == 1 && is_subset(C1, criticals)) {
    D1 = C1;
  } else {
    D1 = qx_back(sel_union(B, D2.get()), D2.get().size(), C1,
                 criticals);
    if (D1.timedout || D1.early_return)
      return D1;
  }

  return sel_union(D1.get(), D2.get());
}

bool MusEnumerator::qx(Selection &model, const NodeSet &criticals) {
  if (process_native(model))
    return true;

  OptionalSelection res{model};
  do {
    res = qx_back({}, 0, res.get(), criticals);
    if (res.timedout)
      return false;
  } while (res.early_return && !res.is_min);

  model = res.get();
  model.updateIncludeExclude();
  return true;
}

OptionalSelection MusEnumerator::qx2_back(Selection B, size_t D, Selection C,
                                          const NodeSet &criticals) {
  if (mopts.timedOut())
    return QXTimeOut;

  if (D > 0) {
    stats.madeMapCall();
    if (!subsetMap->getSelection(B).empty()) {
      stats.madeSatCheck();
      if (!subProblem.check(B)) {
        stats.foundUnSatSet();

        if (mopts.subproblem_native_shrink) {
          if (process_native(B))
            return QXEarlyMin(B);
          return QXEarlyNonMin(B);
        }

        return empty_sel(C);
      } else {
        stats.foundSatSet();
        subsetMap->blockSubsets(B);
      }
    }
  }
  if (C.size() == 1)
    return C;

  Selection C1, C2;
  // sel_split(mopts, C, C1, C2);
  sel_split(C, C1, C2);

  OptionalSelection D2, D1;
  if (C2.size() == 1 && is_subset(C2, criticals)) {
    D2 = C2;
  } else {
    D2 = qx2_back(sel_union(B, C1), C1.size(), C2, criticals);
    if (D2.timedout || D2.early_return)
      return D2;
  }

  if (C1.size() == 1 && is_subset(C1, criticals)) {
    D1 = C1;
  } else {
    D1 = qx2_back(sel_union(B, D2.get()), D2.get().size(), C1,
                  criticals);
    if (D1.timedout || D1.early_return)
      return D1;
  }

  return sel_union(D1.get(), D2.get());
}

bool MusEnumerator::qx2(Selection &model, const NodeSet &criticals) {
  if (process_native(model))
    return true;

  OptionalSelection res{model};
  do {
    res = qx2_back({}, 0, res.get(), criticals);
    if (res.timedout)
      return false;
  } while (res.early_return && !res.is_min);

  model = res.get();
  model.updateIncludeExclude();
  return true;
}

static int indent = 0;
inline void QXLOG(MUSEnumOptions &mopts, const std::string& msg) {
  if (mopts.verbose_enum) {
    std::stringstream ss;
    ss << string(indent * 2, ' ') << "QX: " << msg;
    mopts.log(MUSEnumOptions::LOG_ENUM, ss.str(), 1);
  }
}

OptionalSelection
MusEnumerator::qx_back_with_map(Selection B, size_t D, Selection C,
                                const NodeSet &criticals) {
  std::stringstream ss;
  ss << "START: B:" << B.const_included() << " D:" << D << " C:" << C.const_included() << " crits:" << criticals;
  QXLOG(mopts, ss.str()); indent++;
  if (mopts.timedOut())
    return QXTimeOut;

  if (D > 0 && !B.empty()) {
    stats.madeMapCall();
    if (!subsetMap->getSelection(B).empty()) {
      stats.madeSatCheck();
      if (subProblem.check(B)) {
        stats.foundSatSet();
        subsetMap->blockSubsets(B);
      } else {
        stats.foundUnSatSet();

        if (mopts.subproblem_native_shrink) {
          indent--; QXLOG(mopts, "Returning native unsat set");
          if (process_native(B))
            return QXEarlyMin(B);
          return QXEarlyNonMin(B);
        }

        indent--; QXLOG(mopts, "Returning empty");
        subsetMap->blockSupersets(B);
        return empty_sel(C);
      }
    }
  }

  if (C.size() == 1) {
    indent--; QXLOG(mopts, "returning C <- |C| == 1");
    return C;
  }

  Selection C1, C2;
  stats.madeMapCall();
  C1 = subsetMap->getRandomSelection(C, B, true);
  if (C1.empty()) {
    indent--; QXLOG(mopts, "returning C <- |C1| == 0");
    return C;
  }
  C2 = C.get_diff(C1);

  OptionalSelection D2, D1;
  if (C2.size() == 1 && is_subset(C2, criticals)) {
    D2 = C2;
  } else {
    D2 = qx_back_with_map(sel_union(B, C1), C1.size(), C2, criticals);
    if (D2.timedout || D2.early_return) {
      indent--; QXLOG(mopts, "returning D2 because of timeout or early_return");
      return D2;
    }
  }

  if (C1.size() == 1 && is_subset(C1, criticals)) {
    D1 = C1;
  } else {
    D1 = qx_back_with_map(sel_union(B, D2.get()), D2.get().size(), C1,
                          criticals);
    if (D1.timedout || D1.early_return) {
      indent--; QXLOG(mopts, "returning D1 because of timeout or early_return");
      return D1;
    }
  }

  indent--; QXLOG(mopts, "returning D1 U D2");
  return sel_union(D1.get(), D2.get());
}

bool MusEnumerator::qx_with_map(Selection &model,
                                const NodeSet &criticals) {
  if (process_native(model))
    return true;

  OptionalSelection res{model};
  do {
    res = qx_back_with_map({}, 0, res.get(), criticals);
    if (res.timedout)
      return false;
  } while (res.early_return && !res.is_min);

  model = res.get();
  model.updateIncludeExclude();
  return true;
}

MusEnumerator::MusEnumerator(SubProblem &prob, MUSEnumOptions &mo, SubsetMap *m)
    : mopts(mo), subsetMap(m ? m : new MinisatSubsetMap(&prob, mo)),
      subProblem(prob) {}
MusEnumerator::~MusEnumerator() {}

void MusEnumerator::setUnsatCallback(
    std::function<void(const Selection &)> cb) {
  unsat_callback = cb;
}

Statistics &MusEnumerator::getStatistics(void) { return stats; }

void MusEnumerator::reportMUS(const Selection &mus, bool may_not_be_minimal) {
  int unknown = subProblem.unknownChecks();
  if (unknown > unknown_at_last_mus)
    may_not_be_minimal = true;
  unknown_at_last_mus = unknown;
  mopts.solution(subProblem.getMUSStr(mus, may_not_be_minimal));
}

void MusEnumerator::printMUS(void) {
  if (current_mus.empty())
    return;
  reportMUS(current_mus);
}

const Selection &MusEnumerator::getCurrentMUS(void) { return current_mus; }

Selection MusEnumerator::getRootSelector(void) {
  return subsetMap->getRootSelector();
}
Selection MusEnumerator::getLeavesSelector(void) {
  return subsetMap->getLeavesSelector();
}

} // namespace HierMUS
