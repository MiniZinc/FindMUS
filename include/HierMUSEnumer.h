#ifndef __HIERMUS_HIERMUS_H_
#define __HIERMUS_HIERMUS_H_

#include <set>
#include <string>
#include <vector>

#include "MusEnumerator.h"

namespace HierMUS {
class HierMUSEnumer : public MusEnumerator {
private:
  Selection unsatUnion;
  std::vector<Selection> candidates;
  MusEnumerator *inner_enum;

  void loadNextCandidate(void);
  int frontier_idx;
  Selection current_frontier; // the frontier the inner enumerator is exploring

  // Restarts. A restart drops the hierarchical candidates and continues on
  // the leaves. A MUS whose leaves are exactly those of a dropped candidate
  // cannot be found on the leaves (the map blocks supersets of the coarser
  // set), so the dropped sets are kept and checked once the leaves are done.
  struct Deferred {
    std::set<std::string> leaves;
    Selection selection;
  };
  bool track_muses;
  std::vector<std::set<std::string>> found_muses;
  std::vector<Deferred> deferred;
  size_t deferred_next = 0;
  bool current_is_deferred = false;
  void recordMUS(const Selection &mus);
  void defer(const Selection &candidate);
  bool searchDeferred(void);

public:
  HierMUSEnumer(SubProblem &p, MUSEnumOptions &mo);
  ~HierMUSEnumer();

  void setFrontier(const Selection &f);
  bool search(void);
  void printMUS(void);
  Statistics &getStatistics(void);
};
} // namespace HierMUS

#endif
