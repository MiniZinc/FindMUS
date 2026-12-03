#ifndef __HIERMUS_PROBLEM_H_
#define __HIERMUS_PROBLEM_H_

#include <string>
#include <vector>

#include "Options.h"
#include "Types.h"

namespace HierMUS {

class SubsetMap;

class SubProblem {
protected:
  MapNode tree;
  MUSEnumOptions &mopts;
  int unknown_checks = 0;

public:
  explicit SubProblem(MUSEnumOptions &mo);
  virtual ~SubProblem();
  virtual std::string getSolStr(const Selection &b) = 0;
  // A MUS for output. With `may_not_be_minimal` the output says so; a
  // subproblem whose checks cannot time out need not override this.
  virtual std::string getMUSStr(const Selection &b, bool may_not_be_minimal) {
    (void)may_not_be_minimal;
    return getSolStr(b);
  }
  // A set the search stopped before shrinking, for output: not a MUS, and
  // the output says so.
  virtual std::string getLeftoverStr(const Selection &b) {
    return getSolStr(b);
  }
  // Checks whose result was unknown (the solver timed out). They count as
  // satisfiable, so after one a MUS may be missed or not be minimal.
  int unknownChecks() const { return unknown_checks; }
  virtual bool check(const Selection &b) = 0;
  virtual ShrunkSet getShrunk() { return {}; }
  virtual bool provedSAT() = 0;
  virtual MapNode &getTree();

  std::vector<std::string> leaf_names;

  void log(const std::string& msg, unsigned int level = 1) const;
  void error(const std::string& msg) const;
};

} // namespace HierMUS

#endif
