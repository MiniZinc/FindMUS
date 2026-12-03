#include <csignal>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <list>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#ifdef WIN32
#define NOMINMAX
#include <windows.h>
#undef ERROR
#endif

#include "HierMUSEnumer.h"
#include "OldMUSEnumer.h"

#include "FznSubProblem.h"
#include "NamePathMap.h"
#include "Options.h"

#ifdef BUILD_FINDMUS_EXAMPLES
#include "DemoSubProblems.h"
#include "FileSP.h"
#endif

#include <minizinc/file_utils.hh>
#include <minizinc/utils.hh>
#include <minizinc/solver.hh>

using namespace HierMUS;
using std::string;

namespace FindMUSState {

// The exit status after Ctrl-C ends the run without finishing, as a shell
// reports a process stopped by SIGINT.
static constexpr int EXIT_INTERRUPTED = 130;

// How long the current step may run on past the time limit (-t), or past
// Ctrl-C, before the watchdog ends the process.
static constexpr std::chrono::milliseconds GRACE{1000};

// The watchdog holds a run to its time limit. The search stops by itself at
// its next check once -t has passed or Ctrl-C was pressed, but a solver check
// runs inside this process and cannot be stopped from outside, and some
// ignore their own limit (Gecode on models with auxiliary variables). If the
// current step has not finished GRACE after the limit or Ctrl-C, the watchdog
// prints a warning and exits without waiting for it. Every MUS found so far
// has been printed already.
namespace Watchdog {
struct State {
  std::mutex lock;
  bool finished = false; // guarded by lock; the watchdog never fires after
  const DriverOptions *dro = nullptr;
  std::vector<string> temp_files;
};
// Never destroyed, so a watchdog that wakes during exit still finds it.
static State &state() {
  static State *s = new State;
  return *s;
}

[[noreturn]] static void fire(bool interrupted) {
  State &s = state();
  if (interrupted)
    s.dro->warning("Interrupted while a solver check was running: stopping "
                   "without waiting for it to finish.");
  else
    s.dro->warning(
        "The time limit (-t) passed while a solver check was still running, "
        "and the check did not stop at its own limit, so findMUS stopped "
        "without waiting for it. The MUSes printed so far are all that were "
        "found.");
  // Each file is alone in a directory of its own (MiniZinc's TmpFile), and
  // the directory goes once it is empty.
  for (const string &f : s.temp_files) {
    std::error_code ec;
    std::filesystem::remove(f, ec);
    std::filesystem::remove(std::filesystem::path(f).parent_path(), ec);
  }
  std::cout.flush();
  std::cerr.flush();
  std::_Exit(interrupted ? EXIT_INTERRUPTED : EXIT_SUCCESS);
}

static void watch(std::chrono::system_clock::time_point start,
                  std::chrono::duration<double> timelimit) {
  using namespace std::chrono;
  std::optional<system_clock::time_point> interrupted_at;
  for (;;) {
    std::this_thread::sleep_for(milliseconds(50));
    const system_clock::time_point now = system_clock::now();
    if (MUSEnumOptions::interrupted && !interrupted_at)
      interrupted_at = now;
    const bool over_interrupt = interrupted_at && now - *interrupted_at > GRACE;
    const bool over_time =
        timelimit.count() >= 0 && now - start > timelimit + GRACE;
    if (!over_interrupt && !over_time)
      continue;
    std::lock_guard<std::mutex> guard(state().lock);
    if (state().finished)
      return;
    fire(over_interrupt);
  }
}

// Starts watching. The time limit counts from `start`, as timedOut() does.
static void start(const DriverOptions &dro, const MUSEnumOptions &mo) {
  state().dro = &dro;
  std::thread(watch, mo.stats.start_time, mo.timelimit).detach();
}

// Temporary files to remove if the watchdog ends the process.
static void addTempFile(const string &path) {
  std::lock_guard<std::mutex> guard(state().lock);
  state().temp_files.push_back(path);
}

// The run is over: the watchdog must not fire from here on.
static void stop() {
  std::lock_guard<std::mutex> guard(state().lock);
  state().finished = true;
}

// Stops the watchdog when main returns, before the options it reads are
// destroyed; exit() runs stop() through atexit.
struct Guard {
  Guard() { std::atexit(stop); }
  ~Guard() { stop(); }
};
} // namespace Watchdog

// The first Ctrl-C asks the search to stop and print what it has; a second
// one ends the process at once.
#ifdef WIN32

static BOOL WINAPI handlesig(DWORD sig) {
  if (sig != CTRL_C_EVENT)
    return false;
  if (MUSEnumOptions::interrupted.exchange(true))
    std::_Exit(EXIT_INTERRUPTED);
  return true;
}

static void regHandler() { SetConsoleCtrlHandler(handlesig, true); }

#else

static void handlesig(int) {
  if (MUSEnumOptions::interrupted.exchange(true))
    std::_Exit(EXIT_INTERRUPTED);
  // Where signal() resets the handler after one signal, set it again.
  std::signal(SIGINT, handlesig);
}

static void regHandler() { std::signal(SIGINT, handlesig); }

#endif

static void run(DriverOptions &dro, MUSEnumOptions &mo, MusEnumerator &me) {
  std::chrono::time_point<std::chrono::system_clock> start_time =
      std::chrono::system_clock::now();
  Statistics &stats = me.getStatistics();

  dro.print_progress(0.0);

  int start_sat_calls = 0;
  while (!mo.timedOut() && me.search()) {
    me.printMUS();
    std::cout << std::flush;
    stats.nmuses++;

    if (dro.maxmuses > 0) {
      dro.print_progress(static_cast<float>(stats.nmuses) / dro.maxmuses * 100.0f);

      if (stats.nmuses >= dro.maxmuses)
        break;
    }

    int sat_calls_d = stats.sat_calls - start_sat_calls;
    if(dro.frequent_stats) {
      dro.print_intermediate_stats(start_time, stats, sat_calls_d);
    }

    start_sat_calls = stats.sat_calls;
  }

  if (mo.timedOut()) {
    me.printMUS();
  }

  if (me.unknownChecks() > 0) {
    std::stringstream ss;
    ss << me.unknownChecks()
       << " solver check(s) timed out and were counted as satisfiable, so "
          "MUSes may be missing and those marked may not be minimal. Raise "
          "--solver-timelimit (now "
       << std::chrono::duration_cast<std::chrono::milliseconds>(
              mo.subproblem_solver_time_limit)
              .count()
       << " ms)"
       << (mo.subproblem_adapt_time_limit ? " or drop --adapt-timelimit" : "")
       << ".";
    dro.warning(ss.str());
  }

  dro.print_progress(100.0);
  if(dro.output_stats) {
    dro.print_totals(start_time, stats);
  }
}
} // namespace FindMUSState

SubProblem *createProblem(DriverOptions &dro, MUSEnumOptions &mo,
                          std::list<MiniZinc::FileUtils::TmpFile> &temp_files) {
  SubProblem *problem = nullptr;
#ifdef BUILD_FINDMUS_EXAMPLES
  if (!dro.demo_name.empty()) {
    if (dro.demo_name == "hm5")
      problem = new HM5(mo);
    else if (dro.demo_name == "hm5_2")
      problem = new HM5_2(mo);
    else if (dro.demo_name == "file")
      problem = new FileSP(mo, dro.demo_path);
    else if (dro.demo_name == "glm")
      problem = new GLM(mo);
    else if (dro.demo_name == "fflat")
      problem = new FFLAT(mo);
    else if (dro.demo_name == "path")
      problem = new Path(mo);
    else if (dro.demo_name == "p1f")
      problem = new P1f(mo);
    else if (dro.demo_name == "rand")
      problem = new RandomProblem(mo, dro.demo_rand_seed, dro.demo_rand_cons,
                                  dro.demo_rand_muses, dro.demo_rand_mus_size);
  }
#endif
  if (!problem) {
    if (dro.input_files.empty()) {
      std::cerr << "No input files provided" << std::endl;
      OptionsHelper::help_short(EXIT_FAILURE);
    }
    if (dro.fznpath.empty()) {
      MiniZinc::Timer timer;
      MiniZinc::MznSolver solver(std::cerr, std::cerr, timer);
      vector<string> args{"--stdlib-dir", mo.mzn_stdlib_dir, "-c", "--solver",
                          mo.subproblem_solver};

      args.insert(args.end(), dro.input_files.begin(), dro.input_files.end());

      temp_files.emplace_back(".fzn");
      dro.fznpath = temp_files.back().name();
      temp_files.emplace_back(".paths");
      dro.pathpath = temp_files.back().name();

      if (dro.compile_domains)
        args.push_back("-g");
      if (dro.compile_verbose)
        args.push_back("--verbose");
      if (dro.compile_stats)
        args.push_back("-s");

      args.push_back("-o");
      args.push_back(dro.fznpath);
      args.push_back("--output-paths-to-file");
      args.push_back(dro.pathpath);
      args.push_back("--no-output-ozn");

      std::vector<string> args_vec(args);
      try {
        if (solver.run(args_vec, "", "minizinc") ==
            MiniZinc::SolverInstance::ERROR) {
          dro.error("Failed to compile model with args: " +
                    utils::join(args, " "));
          exit(EXIT_FAILURE);
        }
      } catch (const MiniZinc::Exception &e) {
        // Report it the way the minizinc driver does: print() includes the
        // location and lists every error when there are several, and json()
        // gives the error objects the IDE understands.
        if (dro.use_sections) {
          e.json(std::cout);
        } else {
          std::cerr << std::endl;
          e.print(std::cerr);
        }
        exit(EXIT_FAILURE);
      } catch (const std::exception &e) {
        dro.error(e.what());
        exit(EXIT_FAILURE);
      } catch (...) {
        dro.error("Unknown exception while compiling the model");
        exit(EXIT_FAILURE);
      }
    }

    if (dro.fznpath.empty()) {
      std::cerr << "No flatzinc file provided" << std::endl;
      OptionsHelper::help_short(EXIT_FAILURE);
    } else {
      std::ifstream checkpath(dro.fznpath);
      if (!checkpath.is_open()) {
        std::cerr << "Flatzinc file " << dro.fznpath << " cannot be opened."
                  << std::endl;
        OptionsHelper::help_short(EXIT_FAILURE);
      }
    }
    if (!dro.oraclepath.empty()) {
      std::ifstream checkpath(dro.oraclepath);
      if (!checkpath.is_open()) {
        dro.warning("Oracle file " + dro.oraclepath + " not found.");
        dro.oraclepath = "";
      }
    }
    if (dro.pathpath.empty()) {
      string base = dro.fznpath.substr(0, dro.fznpath.length() - 4);
      dro.pathpath = base + ".paths";
    }
    {
      std::ifstream checkpath(dro.pathpath);
      if (!checkpath.is_open()) {
        dro.warning("Path file " + dro.pathpath +
                    " not found. Compile with --output-paths to produce "
                    ".paths file. Using flat hierarchy.");
        dro.pathpath = "";
      }
    }
    problem = new FznSubProblem(dro.fznpath, dro.pathpath, mo, dro.oraclepath);
  }
  return problem;
}

void writeDotFile(const DriverOptions &dro, SubProblem *problem) {
  std::ofstream f(dro.dump_dot_path);
  if (!f.is_open()) {
    dro.print("Failed to write to file.");
    return;
  }
  DotWriter dw(f, problem->getTree());
  dw.print();
}

int main(int argc, const char **argv) {
#ifdef WIN32
  MiniZinc::OverflowHandler::install();
#else
  MiniZinc::OverflowHandler::install(argv);
#endif
  Statistics s;
  DriverOptions dro;
  MUSEnumOptions mo(s);
  OptionsHelper::parse(dro, mo, argc, argv);

  if (dro.list_solvers || dro.list_solvers_json) {
    MiniZinc::Timer timer;
    MiniZinc::MznSolver solver(std::cout, std::cerr, timer);
    vector<string> args;
    args.push_back("--stdlib-dir");
    args.push_back(mo.mzn_stdlib_dir);
    if (dro.list_solvers)
      args.push_back("--solvers");
    if (dro.list_solvers_json)
      args.push_back("--solvers-json");
    solver.run(args);
    exit(EXIT_SUCCESS);
  }

  FindMUSState::regHandler();
  FindMUSState::Watchdog::start(dro, mo);
  FindMUSState::Watchdog::Guard watchdog_guard;

  std::list<MiniZinc::FileUtils::TmpFile> temp_files;
  // Create SubProblem
  HierMUS::SubProblem *problem = createProblem(dro, mo, temp_files);
  for (const MiniZinc::FileUtils::TmpFile &f : temp_files)
    FindMUSState::Watchdog::addTempFile(f.name());

  if (!dro.dump_dot_path.empty()) {
    std::stringstream ss;
    ss << "Writing diagram to: " << dro.dump_dot_path << " and exiting.";
    dro.print(ss.str());
    writeDotFile(dro, problem);
    exit(EXIT_SUCCESS);
  }

  // Create MUS Enumerator
  MusEnumerator *me;
  if (dro.use_new_enumer) {
    me = new HierMUSEnumer(*problem, mo);
  } else {
    me = new OldMUSEnumer(*problem, mo);
  }

  // Sanity checks
  auto native_shrink = mo.subproblem_native_shrink;
  // Disable use of --diagnose flag for sanity check
  mo.subproblem_native_shrink = false;

  std::chrono::time_point<std::chrono::system_clock> check_unsat_starttime =
      std::chrono::system_clock::now();
  // Is the model unsat to begin with?
  if (problem->check(
          me->getRootSelector())) { // If unsat isn't proven, check returns SAT
    if (problem->provedSAT()) {
      // Not a failure: there is simply nothing to explain.
      dro.print("The model is satisfiable, so it has no MUS to find.");
      return EXIT_SUCCESS;
    } else {
      dro.error("Cannot prove the model unsatisfiable within the solver time "
                "limit. Set a larger limit with --solver-timelimit.");
    }
    return EXIT_FAILURE;
  }
  std::chrono::duration<double> check_unsat_time =
      std::chrono::system_clock::now() - check_unsat_starttime;

  // Is the background satisfiable:
  if (!problem->check(Selection())) {
    dro.error("The background (the constraints that are always kept) is not "
              "satisfiable, so no MUS can be found. Try --soft-defines.");
    return EXIT_FAILURE;
  }

  mo.subproblem_native_shrink = native_shrink; // Restore native setting
  if (mo.subproblem_adapt_time_limit) {
    // 1.5 times the first check, but at least 100 ms: a model that fails
    // straight away can still have subsets that take much longer, and a
    // check that times out counts as satisfiable. Never above the solver
    // time limit the user gave.
    const std::chrono::duration<double> floor = std::chrono::milliseconds(100);
    auto adapted = std::max<std::chrono::duration<double>>(
        1.5 * check_unsat_time, floor);
    if (adapted < mo.subproblem_solver_time_limit)
      mo.subproblem_solver_time_limit = adapted;
    std::stringstream ss;
    ss << "%% Adapting solver time limit to: "
       << std::chrono::duration_cast<std::chrono::milliseconds>(
              mo.subproblem_solver_time_limit)
              .count()
       << " ms";
    dro.print(ss.str());
  }

  // Print suggestion if using gen/hint
  if (mo.subproblem_structure == STR_GEN) {
    dro.print(
        "Note: Generalising model structure (stripping instance specific info). " \
        "Use \"--paramset mzn\" for more precise output");
  }
  if (mo.subproblem_native_shrink && mo.map_depth != DEPTH_PROGRAM) {
    dro.print("Note: Native shrink called without fzn depth. This may not work as expected");
  }

  FindMUSState::run(dro, mo, *me);

  delete me;

  return EXIT_SUCCESS;
}
