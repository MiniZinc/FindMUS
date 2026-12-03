#include <csignal>
#include <cstdio>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <list>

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

  std::list<MiniZinc::FileUtils::TmpFile> temp_files;
  // Create SubProblem
  HierMUS::SubProblem *problem = createProblem(dro, mo, temp_files);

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
