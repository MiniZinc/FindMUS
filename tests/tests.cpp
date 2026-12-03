#include <chrono>
#include <cstdlib>
#include <iostream>
#include <set>
#include <sstream>
#include <string>

#include "FileSP.h"
#include "FznSubProblem.h"
#include "HierMUSEnumer.h"
#include "Options.h"

#include "../include/string_utils.h"
#include <minizinc/file_utils.hh>

namespace HierMUS {
using std::string;
using std::vector;

bool run_test(size_t id, const vector<string> &args, string path) {
  Statistics stats;
  DriverOptions dro;
  MUSEnumOptions mo(stats);

  auto n_args = OptionsHelper::expandParamSet(args);
  OptionsHelper::parse(dro, mo, n_args);

  FileSP filesp(mo, path);
  string basepath = MiniZinc::FileUtils::base_name(path);

  HierMUS::SubProblem *problem = static_cast<HierMUS::SubProblem *>(&filesp);
  HierMUSEnumer me(*problem, mo);

  string result = "PASS";

  // Every reported set must be a MUS, and none may be reported twice, so a
  // matching count means exactly the expected MUSes were found.
  std::set<std::set<string>> seen;
  while (!mo.timedOut() && me.search()) {
    const Selection &s = me.getCurrentMUS();
    if (!filesp.isMUS(s)) {
      result = " BADMUS";
      break;
    }
    if (!seen.insert(s.getLeaves()).second) {
      result = " DUPMUS";
      break;
    }
    stats.nmuses++;
  }
  if (mo.timedOut())
    result = "TIMEOUT";
  if (result == "PASS" && stats.nmuses != filesp.muses.size())
    result = " MISSED";

  const Statistics &mstats = me.getStatistics();
  std::cout << std::setw(2) << id << ": "
            << utils::join(
                   {
                       basepath,
                       result == "PASS" ? "PASS" : "FAIL",
                       result == "PASS" ? "       " : result,
                       std::to_string(mstats.map_calls),
                       std::to_string(mstats.sat_calls),
                       std::to_string(stats.nmuses),
                       "restarts=" + std::to_string(mstats.restarts),
                       utils::join(n_args, " "),
                   },
                   "\t")
            << std::endl;

  return result == "PASS";
}

bool run_tests(vector<size_t> ids) {
  vector<vector<string>> test_args = {
    {"-t", "1000", "--paramset", "fzn", "--no-binarize", "--structure", "flat", "--shrink-alg", "map_lin"},
    {"-t", "1000", "--paramset", "fzn", "--structure", "flat", "--shrink-alg", "map_lin"},
    {"-t", "1000", "--paramset", "fzn", "--no-binarize"},
    {"-t", "1000", "--paramset", "fzn", "--shrink-alg", "lin"},
    {"-t", "1000", "--paramset", "fzn", "--shrink-alg", "qx"},
    {"-t", "1000", "--paramset", "fzn", "--shrink-alg", "qx2"},
    {"-t", "1000", "--paramset", "fzn", "--shrink-alg", "map_lin"},
    {"-t", "1000", "--paramset", "fzn", "--no-binarize", "--structure", "flat", "--remus", "--shrink-alg", "map_lin"},
    {"-t", "1000", "--paramset", "fzn", "--no-binarize", "--structure", "flat", "--remus"},
    {"-t", "1000", "--paramset", "fzn", "--restarts"},
    {"-t", "1000", "--paramset", "fzn", "--restarts", "--shrink-alg", "lin"},
    {"-t", "1000", "--paramset", "fzn", "--restarts", "--shrink-alg", "map_lin"},
    {"-t", "1000", "--paramset", "fzn", "--restarts", "--no-binarize"},
    {"-t", "1000", "--paramset", "fzn", "--restarts", "-a"},
    {"-t", "1000", "--paramset", "fzn", "--restarts", "-a", "--shrink-alg", "map_lin"},
  };
  const string specs = string(FINDMUS_SOURCE_DIR) + "/examples/specs/";
  vector<string> spec_files = {
      specs + "dep.mus", specs + "indep.mus", specs + "hm5.mus",
      specs + "latin.mus", specs + "p1f.mus"};

  struct tpair {
    int args;
    int spec;
  };

  vector<struct tpair> tests;

  for (int sf = 0; sf < spec_files.size(); sf++) {
    for (int ta = 0; ta < test_args.size(); ta++) {
      tests.push_back({ta, sf});
    }
  }

  bool group_by_args = false;
  if (group_by_args) {
    std::sort(tests.begin(), tests.end(),
              [](const tpair &a, const tpair &b) { return a.args < b.args; });
  }

  if (ids.empty()) {
    for (int i = 0; i < tests.size(); i++) {
      ids.push_back(i);
    }
  }

  bool all_pass = true;
  vector<string> fails;

  for (size_t id : ids) {
    auto &t = tests.at(id);
    bool result = run_test(id, test_args[t.args], spec_files[t.spec]);
    if (!result)
      fails.push_back(std::to_string(id));
    all_pass = all_pass && result;
  }

  std::cout << "Passed: (" << ids.size() - fails.size() << "/" << ids.size() << ")\t";
  std::cout << "Failed: (" << fails.size() << "/" << ids.size() << "):\t";
  if (!fails.empty()) {
    std::cout << utils::join(fails, " ");
  }
  std::cout << std::endl;

  return all_pass;
}
} // namespace HierMUS

int main(int argc, char **argv) {
  std::vector<size_t> ids;
  size_t i = 1;
  while (i < argc) {
    std::string s = std::string(argv[i]);
    auto tests = utils::split(s, ',');
    for (auto &t : tests) {
      ids.push_back(std::stoi(t));
    }
    i++;
  }

  return HierMUS::run_tests(ids) ? EXIT_SUCCESS : EXIT_FAILURE;
}
