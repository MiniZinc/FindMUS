#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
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

// What a run did, for comparing two runs of the same test.
struct Trace {
  vector<string> muses; // in the order found
  int map_calls = 0;
  int sat_calls = 0;
  int restarts = 0;
  bool operator==(const Trace &o) const {
    return muses == o.muses && map_calls == o.map_calls &&
           sat_calls == o.sat_calls && restarts == o.restarts;
  }
};

// Replaces the value of every "-t" in the test table when set (--timelimit),
// for slow runs such as under Valgrind, where 1 s is not enough for latin.
static string timelimit_override;

bool run_test(size_t id, const vector<string> &test_args, string path,
              Trace *trace = nullptr) {
  Statistics stats;
  DriverOptions dro;
  MUSEnumOptions mo(stats);

  vector<string> args = test_args;
  for (size_t k = 0; k + 1 < args.size(); k++)
    if (args[k] == "-t" && !timelimit_override.empty())
      args[k + 1] = timelimit_override;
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
    std::set<string> leaves = s.getLeaves();
    if (trace)
      trace->muses.push_back(
          utils::join(vector<string>(leaves.begin(), leaves.end()), " "));
    if (!seen.insert(leaves).second) {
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
  if (trace) {
    trace->map_calls = mstats.map_calls;
    trace->sat_calls = mstats.sat_calls;
    trace->restarts = mstats.restarts;
    return result == "PASS";
  }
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

struct TestCase {
  vector<string> args;
  string spec;
};

// Every combination of argument set and spec file, spec by spec.
static vector<TestCase> test_table() {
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
    // ReMUS on the hierarchy (it used to block the finer MUSes inside the
    // coarse sets it found).
    {"-t", "1000", "--paramset", "fzn", "--remus"},
    {"-t", "1000", "--paramset", "fzn", "--remus", "--no-binarize"},
    {"-t", "1000", "--paramset", "fzn", "--remus", "--shrink-alg", "map_lin"},
    {"-t", "1000", "--paramset", "fzn", "--remus", "--shrink-alg", "lin"},
    {"-t", "1000", "--paramset", "fzn", "--remus", "--shrink-alg", "qx"},
    {"-t", "1000", "--paramset", "fzn", "--remus", "-a"},
    {"-t", "1000", "--paramset", "fzn", "--remus", "--restarts"},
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

  vector<TestCase> tests;
  for (const string &spec : spec_files)
    for (const vector<string> &args : test_args)
      tests.push_back({args, spec});
  return tests;
}

size_t count_tests() { return test_table().size(); }

void run_tests_traced(size_t id, Trace &trace) {
  const vector<TestCase> tests = test_table();
  const TestCase &t = tests.at(id);
  run_test(id, t.args, t.spec, &trace);
}

bool run_tests(vector<size_t> ids) {
  const vector<TestCase> tests = test_table();

  if (ids.empty()) {
    for (int i = 0; i < tests.size(); i++) {
      ids.push_back(i);
    }
  }

  bool all_pass = true;
  vector<string> fails;

  for (size_t id : ids) {
    const TestCase &t = tests.at(id);
    bool result = run_test(id, t.args, t.spec);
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
// Runs every test twice, with the heap rearranged in between, and fails if
// any run differs. The search must not depend on where nodes are allocated.
bool check_determinism(size_t ntests) {
  vector<size_t> differing;
  for (size_t id = 0; id < ntests; id++) {
    Trace first, second;
    run_tests_traced(id, first);
    {
      // Allocate blocks of assorted sizes and free every other one, leaving
      // holes that later allocations may fill.
      vector<std::unique_ptr<char[]>> junk;
      for (size_t k = 0; k < 2000; k++)
        junk.emplace_back(new char[1 + (k * 7919 + id * 104729) % 4096]);
      for (size_t k = 0; k < junk.size(); k += 2)
        junk[k].reset();
      run_tests_traced(id, second);
    }
    if (!(first == second))
      differing.push_back(id);
  }
  std::cout << "Determinism: " << ntests - differing.size() << "/" << ntests
            << " tests repeat exactly";
  if (!differing.empty()) {
    vector<string> ids;
    for (size_t id : differing)
      ids.push_back(std::to_string(id));
    std::cout << "; differ: " << utils::join(ids, " ");
  }
  std::cout << std::endl;
  return differing.empty();
}
} // namespace HierMUS

int main(int argc, char **argv) {
  if (argc == 2 && std::string(argv[1]) == "--determinism")
    return HierMUS::check_determinism(HierMUS::count_tests()) ? EXIT_SUCCESS
                                                              : EXIT_FAILURE;
  // Usage: tests [--timelimit <ms>] [id,id,...]
  std::vector<size_t> ids;
  size_t i = 1;
  while (i < argc) {
    std::string s = std::string(argv[i]);
    if (s == "--timelimit" && i + 1 < argc) {
      HierMUS::timelimit_override = argv[i + 1];
      i += 2;
      continue;
    }
    auto tests = utils::split(s, ',');
    for (auto &t : tests) {
      ids.push_back(std::stoi(t));
    }
    i++;
  }

  return HierMUS::run_tests(ids) ? EXIT_SUCCESS : EXIT_FAILURE;
}
