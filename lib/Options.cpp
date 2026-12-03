#include <minizinc/file_utils.hh>

#include "Options.h"
#include <limits>
#include <stdexcept>
#include <vector>

namespace HierMUS {

/////////////////
// Driver Options

void DriverOptions::print_progress(float f) const {
  if(output_progress) {
    if(use_sections) {
      std::cout << "{\"type\": \"progress\", \"progress\": "
        << std::fixed << std::setprecision(2) << f
        << "}" << std::endl;
    } else {
      std::cout << "%%%mzn-progress " << std::fixed << std::setprecision(2) << f << std::endl;
    }
  }
}

void DriverOptions::print_intermediate_stats(
  std::chrono::time_point<std::chrono::system_clock> start_time,
  Statistics& stats, int sat_calls_d) const {

  std::chrono::duration<double> dur =
      std::chrono::system_clock::now() - start_time;

  if(use_sections) {
    std::cout << "{\"type\": \"statistics\", \"statistics\": {"
      << "\"time\": " << std::setprecision(5) << dur.count() << ", "
      << "\"nmuses\": " << std::fixed << stats.nmuses << ", "
      << "\"map\": " << std::fixed << stats.map_calls << ", "
      << "\"sat\": " << std::fixed << stats.sat_calls << ", "
      << "\"total\": " << (stats.sat_calls + stats.map_calls) << ", "
      << "\"dsat\": " << sat_calls_d
      << "}}" << std::endl;
  } else {
    std::cout << "Intermediate Result: Time: " << std::fixed
              << std::setprecision(5) << dur.count()
              << "\tnmuses: " << stats.nmuses << "\t" << stats
              << "\tdsat: " << sat_calls_d << std::endl;
  }
}

void DriverOptions::print_totals(
    std::chrono::time_point<std::chrono::system_clock> start_time,
    Statistics& stats) const {
  std::chrono::duration<double> dur =
    std::chrono::system_clock::now() - start_time;
  if(use_sections) {
    std::cout << "{\"type\": \"statistics\", \"statistics\": {"
      << "\"time\": " << std::setprecision(5) << dur.count() << ", "
      << "\"nmuses\": " << stats.nmuses << ", "
      << "\"map\": " << stats.map_calls << ", "
      << "\"sat\": " << stats.sat_calls << ", "
      << "\"total\": " << (stats.sat_calls + stats.map_calls)
      << "}}" << std::endl;
  } else {
    std::cout << "Total Time: " << std::fixed << std::setprecision(5)
      << dur.count() << "\tnmuses: " << stats.nmuses << "\t"
      << stats << std::endl;
  }
}

// An error in the form the minizinc driver writes with --json-stream, so the
// IDE shows it like its own errors.
static void json_error(const std::string& msg) {
  std::cout << "{\"type\": \"error\", \"what\": \"findMUS error\", "
            << "\"message\": \"" << utils::escape_json(msg) << "\"}" << std::endl;
}

void DriverOptions::error(const std::string& msg) const {
  if(use_sections) {
    json_error(msg);
  } else {
    std::cerr << "Error: " << msg << std::endl;
  }
}

void DriverOptions::warning(const std::string& msg) const {
  if(use_sections) {
    std::cout << "{\"type\": \"warning\", \"message\": \"" << utils::escape_json(msg) << "\"}" << std::endl;
  } else {
    std::cerr << "Warning: " << msg << std::endl;
  }
}

void DriverOptions::print(const std::string& msg) const {
  if(use_sections) {
    std::cout << "{\"type\": \"comment\", \"comment\": \"" << utils::escape_json(msg) << "\\n\"}" << std::endl;
  } else {
    std::cout << msg << std::endl;
  }
}

/////////////////
// MUSEnumOptions
void MUSEnumOptions::solution(const std::string& msg) const {
  if(use_sections) {
    std::cout << "{\"type\": \"solution\", \"output\": {";
    switch(subproblem_output_format) {
      case OUT_JSON:
        std::cout << "\"object\": " << utils::escape(msg, "\n\r\t", {"", "", ""});
        break;
      case OUT_HTML:
        std::cout << "\"html\": \"" << utils::escape_json(msg) << "\"";
        break;
      default:
        std::cout << "\"raw\": \"" << utils::escape_json(msg) << "\"";
        break;
    };
    std::cout << "}}" << std::endl;
  } else {
    switch(subproblem_output_format) {
      case OUT_JSON:
        std::cout << "%%%mzn-json-start\n"
                  << msg
                  << "%%%mzn-json-end" << std::endl;
        break;
      case OUT_HTML:
        std::cout << "%%%mzn-html-start\n"
                  << msg
                  << "%%%mzn-html-end" << std::endl;
        break;
      default:
        std::cout << msg << std::endl;
        break;
    };
  }
}

void MUSEnumOptions::log(LOG_SOURCE source, const std::string& msg, unsigned int level) const {
  std::string prefix = "Log";
  if(source == LOG_MAP) {
    if(level > verbose_map) return;
    prefix = "MapSolver";
  } else if(source == LOG_ENUM) {
    if(level > verbose_enum) return;
    prefix = "Enumerator";
  } else if(source == LOG_SOLVE) {
    if(level > verbose_subsolve) return;
    prefix = "SubSolver";
  }

  if(use_sections) {
    std::cout << "{\"type\": \"comment\", "
              << "\"comment\": \"" << prefix << ": " << utils::escape_json(msg) << "\\n"
              << "\"}" << std::endl;
  } else {
    std::cout << prefix << ": " << msg << std::endl;
  }
}

void MUSEnumOptions::error(LOG_SOURCE source, const std::string& msg) const {
  std::string prefix = "Log";
  if(source == LOG_MAP) {
    prefix = "MapSolver";
  } else if(source == LOG_ENUM) {
    prefix = "Enumerator";
  } else if(source == LOG_SOLVE) {
    prefix = "SubSolver";
  }

  if(use_sections) {
    json_error(prefix + ": " + msg);
  } else {
    std::cerr << prefix << ": " << msg << std::endl;
  }
}

namespace OptionsHelper {
void help_short(int exit_code) {
  // After an error the usage goes to stderr with the message, keeping
  // stdout (a JSON stream with --json-stream) clean.
  std::ostream &os = exit_code == EXIT_SUCCESS ? std::cout : std::cerr;
  os << "findMUS: Explain an unsatisfiable model\n"
            << "  version: " << FINDMUS_VERSION << "\n"
            << "  usage: findMUS <model.mzn> [<data.dzn> ...] [options]\n"
            << "         findMUS <model.fzn> [<model.paths>] [options]\n"
            << "  options: [-a] [-n <n>] [-t <ms>]\n"
            << "           [--paramset {hint, mzn, fzn}]\n"
            << "           [--structure {normal, flat, gen, mix, idx, "
               "idxmix}]\n"
            << "           [--no-binarize]\n"
            << "           [--adapt-timelimit]\n"
            << "           [--depth {mzn, fzn, <n>}]\n"
            << "           [--verbose-{enum,map,subsolve} <v>]\n"
            << "           [--verbose-compile]\n"
            << "           [--verbose]\n"
            << "           [--help] [--version]\n"
            << std::endl;
  if (exit_code != EXIT_SUCCESS)
    exit(exit_code);
}

void help_long(void) {
  help_short();
  std::cout << "  model.mzn, data.dzn\n"
            << "    Unsatisfiable MiniZinc model and its data, compiled first\n"
            << "  model.fzn\n"
            << "    Unsatisfiable FlatZinc model, already compiled\n"
            << "  model.paths\n"
            << "    Symbol table for the FlatZinc model (--output-paths)\n"
            << "\n"
            << " Driver Options:\n"
            << "  --help\n"
            << "    Print this help and exit\n"
            << "  --version\n"
            << "    Print the version and exit\n"
            << "  --paramset hint,mzn,fzn\n"
            << "    Use preset parameter sets. Without one, the settings are\n"
            << "    those of mzn:\n"
            << "      hint: --structure gen --shrink-alg map_lin --depth mzn\n"
            << "      mzn: --shrink-alg map_qx --depth mzn\n"
            << "      fzn: --shrink-alg map_qx --depth fzn\n"
            << "  -n <n>   --nmuses <n>  --num-solutions\n"
            << "    Number of MUSes to find\n"
            << "  -a\n"
            << "    Find all MUSes\n"
            << "  --stdlib-dir <path>\n"
            << "    Set path to MiniZinc standard library\n";
#ifdef BUILD_FINDMUS_EXAMPLES
  std::cout << "  --demo <demo>\n"
            << "    Use demo model and tree. <string> must be one of:\n"
            << "      hm5, hm5_2, fflat, glm, rand\n"
            << "  --demo-rand-seed <n>\n"
            << "    For use with 'rand' demo, random seed\n"
            << "  --demo-rand-cons <n>\n"
            << "    For use with 'rand' demo, number of 'constraints'\n"
            << "  --demo-rand-muses <n>\n"
            << "    For use with 'rand' demo, number of MUSes\n"
            << "  --demo-rand-mus-size <n>\n"
            << "    For use with 'rand' demo, max constraints in a MUS\n";
#endif
  std::cout
      << "  --paths <path>\n"
      << "    Explicit path to paths file\n"
      << "  --oracle <path>\n"
      << "    Explicit path to oracle ('.log') file\n"
      << "  -t <ms>\n"
      << "    Stop after <ms> milliseconds, counted from the start (including\n"
      << "    compilation), and print what was found. A solver check that\n"
      << "    does not stop at its own limit is cut off about a second later.\n"
      << "    Default: no limit\n"
      << "  --no-leftover \n"
      << "    When the search stops early, do not print the set it was\n"
      << "    working on (labelled Leftover:, not a MUS)\n"
      << "  --frequent-stats\n"
      << "    Output high-level stats after each MUS (for logging)\n"
      << "  --progress\n"
      << "    Output progress directive for IDE showing progress towards\n"
      << "    finding target number of MUSes. (default)\n"
      << "  --no-progress\n"
      << "    Do not output progress directive for IDE showing progress "
         "towards\n"
      << "    finding target number of MUSes.\n"
      << "  --output-{html, json, brief, human}\n"
      << "    Output modes, html for use with MiniZincIDE, brief for testing, "
         "json\n"
      << "    for easier to parse output.\n"
      << "  --json-stream\n"
      << "    Use new sections output\n"
      << "  --use-old-enumer\n"
      << "    Use old approach (for testing only).\n"
      << "\n"
      << " Compiler Options:\n"
      << "  --domains  (-g)\n"
      << "    Record domain changes during compilation\n"
      << "  --verbose-compile\n"
      << "    Send --verbose to mzn2fzn\n"
      << "  -D<data>\n"
      << "    Include the given data assignment in the model.\n"
      << "\n"
      << " Enumeration Options:\n"
      << "  --shrink-alg lin,map_lin,qx,qx2,map_qx\tdefault: map_qx\n"
      << "    Shrink algorithm to use:\n"
      << "      lin:     linear shrink\n"
      << "      map_lin: linear shrink recording intermediate results in map\n"
      << "      qx:      use QuickXplain for shrink\n"
      << "      qx2:     use QuickXplain for shrink (use map for sat)\n"
      << "      map_qx:  use advanced map driven QuickXplain\n"
      << "  --depth mzn,fzn,<n>\tdefault: mzn\n"
      << "    Enumerate MUSes at the level of:\n"
      << "      mzn: the user's model\n"
      << "      fzn: the program level constraints (decomposition)\n"
      << "      <n>: integer, a custom depth\n"
      << "  --restarts\n"
      << "    Enable restart to flat mode if large run of sat sets "
         "encountered\n"
      << "  --seed <n>\n"
      << "    Seed (1 or more) for the random choices of the map_qx shrink.\n"
      << "    Default: a fixed seed, so runs repeat exactly\n"
      << "  --remus\n"
      << "    Use ReMUS instead of MARCO\n"
      << "\n"
      << " Subproblem: Solving options\n"
      << "  --solver <s>, --subsolver <s>\n"
      << "    Use solver <s> for SAT checking. Default: \"gecode_presolver\"\n"
      << "  --oracle-only\n"
      << "    If provided with oracle log, treat it as a full enumeration\n"
      << "  --solver-flags <f>\n"
      << "    Pass flags <f> to solver for SAT checking. Default: none\n"
      << "  --adapt-timelimit\n"
      << "    Set the solver timelimit to 1.5x the time of the first check,\n"
      << "    but at least 100 ms.\n"
      << "    Maximum timelimit is provided by --solver-timelimit option\n"
      << "  --solver-timelimit <ms>, --subsolver-timelimit\n"
      << "    Hard time limit for solver in milliseconds. Default: 1000\n"
      << "  --native-shrink\n"
      << "    Request unsat sets from the subsolver (--diagnose must be "
         "supported by solver)\n"
      << "  --native-shrink-ignore-min\n"
      << "    Treat MUS from solver as possible MUS regardless of solver's "
         "reporting\n"
      << "  --dump-timeouts\n"
      << "     Write timed out FlatZinc files (FINDMUS_timeout_<n>.fzn)\n"
      << "  Subproblem filtering options:\n"
      << "   --soft-defines\n"
      << "     Consider functional constraints as part of MUSes\n"
      << "   --hard-domains\n"
      << "     Consider domain constraints as part of the background\n"
      << "   --filter-mode fg,ex\n"
      << "     Change filter mode (Default: fg)\n"
      << "       fg: Foreground, excluded items go to the background\n"
      << "       ex: Exclusive, excluded items are omitted entirely\n"
      << "   --filter-named <names>   --filter-named-exclude <names>\n"
      << "     Include/exclude constraints with names that match <sep> "
         "separated <names>\n"
      << "     A special wildcard string of \"*\" matches all named "
         "constraints\n"
      << "   --filter-path <paths>    --filter-path-exclude <paths>\n"
      << "     Include/exclude based on <paths>\n"
      << "   --filter-sep <sep>\n"
      << "     Separator used for named and path filters\n"
      << "  Subproblem structure options:\n"
      << "   --structure flat,gen,normal,mix,idx,idxmix\n"
      << "     Alters initial structure: (Default: normal)\n"
      << "       flat:   Remove all structure\n"
      << "       gen:    Remove instance specific structure\n"
      << "       normal: No change\n"
      << "       mix:    Apply 'gen' before 'normal'\n"
      << "       idx:    Remove all location inforation\n"
      << "       idxmix: Apply 'idx' before 'normal'\n"
      << "   --no-binarize\n"
      << "     Do not add binary structure\n"
      << "\n"
      << " Verbosity Options:\n"
      << "  --verbose-{map,enum,subsolve} <n>:\n"
      << "    Set verbosity level for different components\n"
      << "  --verbose\n"
      << "    Set verbosity level of all components to 1\n"
      << "\n"
      << " Misc Options:\n"
      << "  --dump-dot <dot>\n"
      << "    Write tree in GraphViz format to file <dot>\n"
      << std::endl;
  exit(EXIT_SUCCESS);
}

void print_version(void) {
  std::cout << "findMUS version " << FINDMUS_VERSION << std::endl;
  exit(EXIT_SUCCESS);
}

void parse(DriverOptions &dro, MUSEnumOptions &mo, int argc, const char **argv) {
  std::vector<std::string> args;
  for (int i = 1; i < argc; i++)
    args.push_back(argv[i]);

  parse(dro, mo, args);
}

// The value that follows the option at args[i]. Exits with a message when the
// option is the last argument.
static const string &option_value(const vector<string> &args, int &i) {
  if (i + 1 >= static_cast<int>(args.size())) {
    std::cerr << "Option " << args[i] << " needs a value\n";
    help_short(EXIT_FAILURE);
  }
  return args[++i];
}

// `text` as a whole number of at least `min`. Exits with a message naming
// `option` otherwise, including for trailing characters such as "10x".
static int int_value(const string &option, const string &text,
                     int min = std::numeric_limits<int>::min()) {
  size_t used = 0;
  int n = 0;
  try {
    n = std::stoi(text, &used);
  } catch (const std::logic_error &) {
    used = 0;
  }
  if (used == 0 || used != text.size() || n < min) {
    std::cerr << "Option " << option << " needs a whole number"
              << (min != std::numeric_limits<int>::min()
                      ? " (" + std::to_string(min) + " or more)"
                      : "")
              << ", got: " << text << "\n";
    help_short(EXIT_FAILURE);
  }
  return n;
}

static int option_int(const vector<string> &args, int &i,
                      int min = std::numeric_limits<int>::min()) {
  const string option = args[i];
  return int_value(option, option_value(args, i), min);
}

vector<string> expandParamSet(const vector<string> &in_args) {
  vector<string> args;

  for (int i = 0; i < in_args.size(); i++) {
    if (in_args[i] == "--paramset") {
      const string &s = option_value(in_args, i);
      if (s == "hint") {
        args.push_back("--structure");
        args.push_back("gen");
        args.push_back("--shrink-alg");
        args.push_back("map_lin");
        args.push_back("--depth");
        args.push_back("mzn");
      } else if (s == "mzn") {
        args.push_back("--structure");
        args.push_back("normal");
        args.push_back("--shrink-alg");
        args.push_back("map_qx");
        args.push_back("--depth");
        args.push_back("mzn");
      } else if (s == "fzn") {
        args.push_back("--structure");
        args.push_back("normal");
        args.push_back("--shrink-alg");
        args.push_back("map_qx");
        args.push_back("--depth");
        args.push_back("fzn");
      } else {
        std::cerr
            << "Unknown paramset. Available options are {hint, mzn, fzn}\n";
        help_short(EXIT_FAILURE);
      }

    } else {
      args.push_back(in_args[i]);
    }
  }

  return args;
}

void parse(DriverOptions &dro, MUSEnumOptions &mo,
           const std::vector<std::string> &in_args) {
  vector<string> args = expandParamSet(in_args);

  for (int i = 0; i < args.size(); i++) {
    if (args[i] == "--help") {
      help_long();
    } else if (args[i] == "--version") {
      print_version();
    } else if (args[i] == "--print-args") {
      std::cout << "Args: " << utils::join(args, " ") << std::endl;
    } else if (args[i] == "--paramset") {
      std::cerr << "Paramset argument should have been expanded. This should "
                   "not happen.\n";
      help_short(EXIT_FAILURE);
    } else if (args[i][0] == '-' && args[i][1] == 'D') {
      dro.input_files.push_back(args[i]);
    } else if (args[i] == "--paths") {
      string p = option_value(args, i);
      if (!dro.pathpath.empty()) {
        std::cerr << "No support for multiple paths (.paths) input files: " << p
                  << "\n";
        help_short(EXIT_FAILURE);
      }
      dro.pathpath = p;
    } else if (args[i] == "--oracle") {
      string p = option_value(args, i);
      if (!dro.oraclepath.empty()) {
        std::cerr << "No support for multiple oracles (.log) input files: " << p
                  << "\n";
        help_short(EXIT_FAILURE);
      }
      dro.oraclepath = p;
    } else if (args[i] == "--shrink-frontier") {
      mo.map_shrink_frontier = true;
#ifdef MZN_SUPPORTS_SHRINK
    } else if (args[i] == "--native-shrink") {
      mo.subproblem_native_shrink = true;
    } else if (args[i] == "--native-shrink-ignore-min") {
      mo.subproblem_native_shrink_ignore_min = true;
#else
    } else if (args[i] == "--native-shrink") {
      std::cerr << "Error: --native-shrink not available. findMUS must be built with -DMZN_SUPPORTS_SHRINK" << std::endl;
      help_short(EXIT_FAILURE);
    } else if (args[i] == "--native-shrink-ignore-min") {
      std::cerr << "Error: --native-shrink-ignore-min not available. findMUS must be built with -DMZN_SUPPORTS_SHRINK" << std::endl;
      help_short(EXIT_FAILURE);
#endif
    } else if (args[i] == "--dump-timeouts") {
      mo.subproblem_dump_timeouts = true;
    } else if (args[i] == "--shrink-alg") {
      std::string alg = option_value(args, i);
      if (alg == "lin")
        mo.map_shrink_alg = SH_LIN;
      else if (alg == "map_lin")
        mo.map_shrink_alg = SH_MAP_LIN;
      else if (alg == "qx")
        mo.map_shrink_alg = SH_QX;
      else if (alg == "qx2")
        mo.map_shrink_alg = SH_QX2;
      else if (alg == "map_qx")
        mo.map_shrink_alg = SH_MAP_QX;
      else {
        std::cerr << "Incorrect shrink option. Available options are {<lin>, "
                     "map_lin, qx, map_qx}\n";
        help_short(EXIT_FAILURE);
      }
    } else if (args[i] == "--stdlib-dir") {
      mo.mzn_stdlib_dir = option_value(args, i);
    } else if (args[i] == "--no-progress") {
      dro.output_progress = false;
    } else if (args[i] == "--no-stats") {
      dro.output_stats = false;
      mo.output_stats = false;
    } else if (args[i] == "--stats") {
      dro.output_stats = true;
      mo.output_stats = true;
    } else if (args[i] == "--structure") {
      std::string type = option_value(args, i);
      if (type == "flat")
        mo.subproblem_structure = STR_FLAT;
      else if (type == "normal")
        mo.subproblem_structure = STR_NORMAL;
      else if (type == "gen")
        mo.subproblem_structure = STR_GEN;
      else if (type == "mix")
        mo.subproblem_structure = STR_GEN_MIX;
      else if (type == "idx")
        mo.subproblem_structure = STR_IDX;
      else if (type == "idxmix")
        mo.subproblem_structure = STR_IDX_MIX;
      else {
        std::cerr << "Incorrect structure setting. Available options are "
                     "{flat, <normal>, gen, mix}\n";
        help_short(EXIT_FAILURE);
      }
    } else if (args[i] == "--no-binarize") {
      mo.subproblem_binarize = BIN_NONE;
    } else if (args[i] == "--restarts") {
      mo.restarts_enabled = true;
    } else if (args[i] == "--nmuses" || args[i] == "-n" ||
               args[i] == "--num-solutions") {
      dro.maxmuses = option_int(args, i, 0);
      if (dro.maxmuses != 1) { // Disable focus mode
        mo.map_enum_focus_mode = false;
      }
    } else if (args[i] == "-a" || args[i] == "--all-solutions") {
      dro.maxmuses = 0;               // Find all MUSes
      mo.map_enum_focus_mode = false; // Don't use focus mode
    } else if (args[i] == "-t") {
      mo.timelimit = std::chrono::duration<double>(
          std::chrono::milliseconds(option_int(args, i)));
    } else if (args[i] == "--no-leftover") {
      mo.print_leftover = false;
    } else if (args[i] == "--seed") {
      mo.map_seed = option_int(args, i, 1);
    } else if (args[i] == "--remus") {
      mo.map_enumeration_alg = ALG_REMUS;
    } else if (args[i] == "--solvers") {
      dro.list_solvers = true;
    } else if (args[i] == "--solvers-json") {
      dro.list_solvers_json = true;
    } else if (args[i] == "--subsolver" || args[i] == "--solver") {
      mo.subproblem_solver = option_value(args, i);
    } else if (args[i] == "--oracle-only") {
      mo.oracle_only = true;
    } else if (args[i] == "--solver-flags") {
      mo.subproblem_solver_flags = option_value(args, i);
    } else if (args[i] == "--subsolver-timelimit" ||
               args[i] == "--solver-timelimit") {
      mo.subproblem_solver_time_limit = std::chrono::duration<double>(
          std::chrono::milliseconds(option_int(args, i, 1)));
    } else if (args[i] == "--adapt-timelimit") {
      mo.subproblem_adapt_time_limit = true;
    } else if (args[i] == "--depth") {
      std::string a = option_value(args, i);
      if (isdigit(a[0])) {
        mo.map_depth = DEPTH_CUSTOM;
        mo.map_depth_max = static_cast<unsigned int>(int_value("--depth", a, 0));
      } else {
        mo.map_depth_max = 0;
        if (a == "mzn")
          mo.map_depth = DEPTH_INSTANCE;
        else if (a == "fzn")
          mo.map_depth = DEPTH_PROGRAM;
        else {
          std::cerr << "Incorrect depth setting: Valid options are {<fzn>, "
                       "mzn} or a positive integer\n";
          help_short(EXIT_FAILURE);
        }
      }
    } else if (args[i] == "--soft-defines") {
      mo.subproblem_hard_functional_constraints = false;
    } else if (args[i] == "--hard-domains") {
      mo.subproblem_hard_domain_constraints = true;
    } else if (args[i] == "--named-only") {
      mo.subproblem_name_filters.clear();
      mo.subproblem_name_filters.emplace_back("*");
    } else if (args[i] == "--filter-sep") {
      dro.filter_sep = option_value(args, i)[0];
    } else if (args[i] == "--filter-mode") {
      std::string mode = option_value(args, i);
      if (mode == "fg")
        mo.subproblem_filter_mode = FILTER_FOREGROUND;
      else if (mode == "ex")
        mo.subproblem_filter_mode = FILTER_EXCLUSIVE;
      else {
        std::cerr << "Invalid filter mode. Available options are {fg, ex}\n";
        help_short(EXIT_FAILURE);
      }
    } else if (!string(args[i]).compare(0, 8, "--filter")) {
      std::string arg = args[i];
      std::string csfilter = option_value(args, i);
      vector<string> filters = utils::split(csfilter, dro.filter_sep);
      if (arg == "--filter-named-exclude") {
        mo.subproblem_name_filters_excludes.insert(
            mo.subproblem_name_filters_excludes.end(), filters.begin(),
            filters.end());
      } else if (arg == "--filter-named") {
        mo.subproblem_name_filters.insert(mo.subproblem_name_filters.end(),
                                          filters.begin(), filters.end());
      } else if (arg == "--filter-path-exclude") {
        mo.subproblem_path_filters_excludes.insert(
            mo.subproblem_path_filters_excludes.end(), filters.begin(),
            filters.end());
      } else if (arg == "--filter-path") {
        mo.subproblem_path_filters.insert(mo.subproblem_path_filters.end(),
                                          filters.begin(), filters.end());
      }
    } else if (args[i] == "--dump-dot") {
      dro.dump_dot_path = option_value(args, i);
    } else if (args[i] == "--verbose" || args[i] == "-v") {
      mo.verbose_final_stats = true;
      mo.verbose_enum = 1;
      mo.verbose_map = 1;
      mo.verbose_subsolve = 1;
      dro.compile_verbose = true;
    } else if (args[i] == "--verbose-compile") {
      dro.compile_verbose = true;
    } else if (args[i] == "-s") {
      dro.compile_stats = true;
      dro.output_stats = true;
      mo.output_stats = true;
    } else if (args[i] == "--domains" || args[i] == "-g") {
      dro.compile_domains = true;
    } else if (args[i] == "--verbose-enum") {
      mo.verbose_enum = static_cast<unsigned int>(option_int(args, i, 0));
    } else if (args[i] == "--verbose-map") {
      mo.verbose_map = static_cast<unsigned int>(option_int(args, i, 0));
    } else if (args[i] == "--verbose-subsolve") {
      mo.verbose_subsolve = static_cast<unsigned int>(option_int(args, i, 0));
    } else if (args[i] == "--frequent-stats") {
      dro.frequent_stats = true;
    } else if (args[i] == "--output-json") {
      mo.subproblem_output_format = OUT_JSON;
    } else if (args[i] == "--output-html") {
      mo.subproblem_output_format = OUT_HTML;
    } else if (args[i] == "--output-brief") {
      mo.subproblem_output_format = OUT_DEBUG;
    } else if (args[i] == "--output-human") {
      mo.subproblem_output_format = OUT_HUMAN;
    } else if (args[i] == "--json-stream") {
      dro.use_sections = true;
      mo.use_sections = true;
    } else if (args[i] == "--use-old-enumer") {
      dro.use_new_enumer = false;
    } else if (args[i] == "--no-intermediate-solutions" ||
               args[i] == "--intermediate-solutions") {
      // NOOP
#ifdef BUILD_FINDMUS_EXAMPLES
    } else if (args[i] == "--demo") {
      dro.demo_name = option_value(args, i);
      if (dro.demo_name == "file") {
        dro.demo_path = option_value(args, i);
      }
    } else if (args[i] == "--demo-rand-seed") {
      dro.demo_rand_seed = option_int(args, i);
    } else if (args[i] == "--demo-rand-cons") {
      dro.demo_rand_cons = option_int(args, i);
    } else if (args[i] == "--demo-rand-muses") {
      dro.demo_rand_muses = option_int(args, i);
    } else if (args[i] == "--demo-rand-mus-size") {
      dro.demo_rand_mus_size = option_int(args, i);
#endif
    } else {
      if (args[i] == "-") {
        std::cerr << "No support for reading from stdin (-)\n";
        help_short(EXIT_FAILURE);
      }
      if (args[i][0] == '-') {
        std::cerr << "Unknown argument: " << args[i] << "\n";
        help_short(EXIT_FAILURE);
      } else {
        dro.input_files.push_back(args[i]);
      }
    }
  }

  // Update fznpath and pathpath if available
  for (const string &p : dro.input_files) {
    if (p.size() > 3) {
      if (p.substr(p.size() - 3, 3) == "fzn") {
        if (!dro.fznpath.empty()) {
          std::cerr << "No support for multiple FlatZinc (.fzn) input files: "
                    << p << "\n";
          help_short(EXIT_FAILURE);
        }
        dro.fznpath = p;
      }
      if (p.substr(p.size() - 3, 3) == "ths") {
        if (!dro.pathpath.empty()) {
          std::cerr << "No support for multiple paths (.paths) input files: "
                    << p << "\n";
          help_short(EXIT_FAILURE);
        }
        dro.pathpath = p;
      }
      if (p.substr(p.size() - 3, 3) == "log") {
        if (!dro.oraclepath.empty()) {
          std::cerr << "No support for multiple oracle (.log) input files: "
                    << p << "\n";
          help_short(EXIT_FAILURE);
        }
        dro.oraclepath = p;
      }
    } else {
      std::cerr << "Unknown file: " << p << std::endl;
      help_short(EXIT_FAILURE);
    }
  }
  if (!dro.oraclepath.empty()) {
    dro.input_files.erase(std::remove(dro.input_files.begin(),
                                      dro.input_files.end(), dro.oraclepath),
                          dro.input_files.end());
  }

  // Sanity checks:
  if (!mo.subproblem_name_filters_excludes.empty()) {
    if (!mo.subproblem_name_filters.empty()) {
      for (const std::string &exclude : mo.subproblem_name_filters_excludes) {
        if (find(mo.subproblem_name_filters.begin(),
                 mo.subproblem_name_filters.end(),
                 exclude) != mo.subproblem_name_filters.end()) {
          mo.subproblem_name_filters.erase(
              std::remove(mo.subproblem_name_filters.begin(),
                          mo.subproblem_name_filters.end(), exclude),
              mo.subproblem_name_filters.end());
          mo.subproblem_name_filters_excludes.erase(
              std::remove(mo.subproblem_name_filters_excludes.begin(),
                          mo.subproblem_name_filters_excludes.end(), exclude),
              mo.subproblem_name_filters_excludes.end());
        }
      }
    }
  }

  if (mo.mzn_stdlib_dir.empty()) {
    mo.mzn_stdlib_dir = MiniZinc::FileUtils::share_directory();
    if (mo.mzn_stdlib_dir == "") {
      std::cerr << "Please set MZN_STDLIB_DIR or pass --stdlib-dir argument.\n";
      help_short(EXIT_FAILURE);
    }
  }
}

} // namespace OptionsHelper

} // namespace HierMUS
