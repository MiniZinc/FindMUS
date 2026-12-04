#ifndef __HIERMUS_OPTIONS_H_
#define __HIERMUS_OPTIONS_H_

#include "Types.h"

#include <atomic>
#include <chrono>
#include <ctime>
#include <random>
#include <string>

namespace HierMUS {

class DriverOptions {
public:
  vector<string> input_files; // Support mzn and dzn files
  string fznpath;
  string pathpath;
  string oraclepath;

  int maxmuses = 1; // Start in focus_mode
  bool frequent_stats = false;

  bool output_progress = true;
  bool output_stats = true;
  bool use_sections = false;

  string dump_dot_path;
  char filter_sep = ',';
  bool use_new_enumer = true;
  // For the demo subproblems (--demo), which only a build with
  // BUILD_FINDMUS_EXAMPLES accepts. Present in every build, so that the
  // library and the programs using it agree on this class's layout.
  string demo_name;
  string demo_path;
  int demo_rand_seed = 0;
  int demo_rand_cons = 0;
  int demo_rand_muses = 0;
  int demo_rand_mus_size = 0;
  bool list_solvers = false;
  bool list_solvers_json = false;

  bool compile_verbose = false;
  bool compile_stats = false;
  bool compile_domains = false;

  DriverOptions() { demo_rand_seed = (int)time(NULL); }

  void print_progress(float f) const;

  void print_intermediate_stats(
    std::chrono::time_point<std::chrono::system_clock> start_time,
    Statistics& stats, int sat_calls_d) const;

  void print_totals(
      std::chrono::time_point<std::chrono::system_clock> start_time,
      Statistics& stats) const;

  void print(const std::string& msg) const;
  // An error or a warning: on stderr, or as MiniZinc JSON with --json-stream.
  void error(const std::string& msg) const;
  void warning(const std::string& msg) const;
};

class MUSEnumOptions {
public:
  enum LOG_SOURCE {LOG_MAP, LOG_ENUM, LOG_SOLVE};

  bool verbose_final_stats = true;
  unsigned int verbose_map = 0;
  unsigned int verbose_enum = 0;
  unsigned int verbose_subsolve = 0;
  bool output_stats = true;
  bool use_sections = false;

  std::chrono::duration<double> timelimit;
  bool print_leftover = true;

  bool restarts_enabled = false;

  // FznSubProblem
  string mzn_stdlib_dir;
  bool subproblem_hard_functional_constraints = true;
  bool subproblem_hard_domain_constraints =
      false; // This should be false until context-find is implemented!

  bool subproblem_named_only = false;
  bool oracle_only = false;

  FilterMode subproblem_filter_mode = FILTER_FOREGROUND;
  std::vector<string> subproblem_name_filters;
  std::vector<string> subproblem_name_filters_excludes;
  std::vector<string> subproblem_path_filters;
  std::vector<string> subproblem_path_filters_excludes;
  InitialStructure subproblem_structure = STR_NORMAL;
  Binarize subproblem_binarize = BIN_ALL;
  bool subproblem_native_shrink = false;
  bool subproblem_native_shrink_ignore_min = false;
  bool subproblem_dump_timeouts = false;

  string subproblem_solver = "gecode_presolver";
  string subproblem_solver_flags = "";
  std::chrono::duration<double> subproblem_solver_time_limit =
      std::chrono::seconds(1);
  bool subproblem_adapt_time_limit = false;
  SubProblemOutputFormat subproblem_output_format = OUT_NORMAL;

  // SubsetMap
  MapDepth map_depth =
      DEPTH_INSTANCE; // DEPTH_INSTANCE should probably be the default in future
  unsigned int map_depth_max = 1;

  MusAlg map_enumeration_alg = ALG_MARCO;
  ShrinkAlg map_shrink_alg = SH_MAP_QX;
  bool map_shrink_frontier = false;
  bool map_enum_focus_mode = true;

  Statistics &stats;

  // Seed for the map solver's random choices (map_qx shrink); 0 keeps
  // Minisat's fixed default, so runs repeat exactly.
  int map_seed = 0;

  MUSEnumOptions() = delete;
  MUSEnumOptions(Statistics &s) : timelimit{-1}, stats(s) {}
  MUSEnumOptions &operator=(const MUSEnumOptions &mo) = delete;

  // Set by the Ctrl-C handler. The search stops at its next check, as if
  // the time limit had been reached.
  inline static std::atomic<bool> interrupted{false};

  // True once the overall time limit (-t) has passed or the run has been
  // interrupted: the search loops stop at the next call.
  bool timedOut() {
    if (interrupted)
      return true;
    if (timelimit.count() < 0)
      return false;
    stats.last_time = std::chrono::system_clock::now();
    std::chrono::duration<double> dur = stats.last_time - stats.start_time;
    return dur > timelimit;
  }

  // The time limit for the next solver check, in whole milliseconds: the
  // solver time limit, cut to what is left of the overall limit (-t). Never
  // 0, which solvers may read as "no limit".
  long long checkTimeLimitMs() const {
    std::chrono::duration<double> limit = subproblem_solver_time_limit;
    if (timelimit.count() >= 0) {
      std::chrono::duration<double> remaining =
          timelimit - (std::chrono::system_clock::now() - stats.start_time);
      if (remaining < limit)
        limit = remaining;
    }
    long long ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(limit).count();
    return ms < 1 ? 1 : ms;
  }

  void solution(const std::string& msg) const;
  void log(LOG_SOURCE source, const std::string& msg, unsigned int level) const;
  void error(LOG_SOURCE source, const std::string& msg) const;

};

namespace OptionsHelper {
void help_short(int exit_code = EXIT_SUCCESS);
void help_long(void);
void print_version(void);
void parse(DriverOptions &d, MUSEnumOptions &m, int argc, const char **argv);
void parse(DriverOptions &d, MUSEnumOptions &m,
           const std::vector<std::string> &args);
vector<string> expandParamSet(const vector<string> &in_args);
} // namespace OptionsHelper

} // namespace HierMUS

#endif
