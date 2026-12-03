// End-to-end tests: run the findMUS binary on small models and check its
// output and exit codes.
//
// Usage: e2e_tests <findMUS binary> <findmus.msc> <source dir>
//
// MZN_STDLIB_DIR must point at the MiniZinc standard library.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "json_check.h"

using std::string;
using std::vector;

static int failures = 0;

static void fail(const string &what, const string &detail = "") {
  std::cerr << "FAIL: " << what << std::endl;
  if (!detail.empty())
    std::cerr << detail << std::endl;
  failures++;
}

static string quote(const string &s) {
  string out = "'";
  for (char c : s) {
    if (c == '\'')
      out += "'\\''";
    else
      out += c;
  }
  return out + "'";
}

struct Run {
  string command;
  string out; // stdout only
  int exit_code = -1;
};

static string findmus;

// Runs a shell command and captures its stdout, and also stderr when
// `with_stderr`.
static Run run_shell(const string &command, bool with_stderr = false) {
  Run r;
  r.command = command;
  // Otherwise stderr is not part of what is checked; keep the log quiet.
  FILE *p =
      popen((r.command + (with_stderr ? " 2>&1" : " 2>/dev/null")).c_str(), "r");
  if (p == nullptr) {
    fail("could not run: " + r.command);
    return r;
  }
  char buf[4096];
  size_t n;
  while ((n = fread(buf, 1, sizeof buf, p)) > 0)
    r.out.append(buf, n);
  int status = pclose(p);
  r.exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
  return r;
}

static string command_line(const vector<string> &args) {
  string command = quote(findmus);
  for (const string &a : args)
    command += " " + quote(a);
  return command;
}

// Runs findMUS and captures stdout, and also stderr when `with_stderr`.
static Run run(const vector<string> &args, bool with_stderr = false) {
  return run_shell(command_line(args), with_stderr);
}

// Seconds since `start`.
static double since(std::chrono::steady_clock::time_point start) {
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - start)
      .count();
}

static vector<string> lines(const string &text) {
  vector<string> result;
  std::istringstream is(text);
  for (string line; std::getline(is, line);)
    if (!line.empty())
      result.push_back(line);
  return result;
}

// Every line is a JSON object, and one contains all of `needles`.
static bool json_stream_has(const Run &r, const vector<string> &needles) {
  bool found = false;
  for (const string &l : lines(r.out)) {
    if (!json_check::is_valid(l) || l[0] != '{')
      return false;
    bool all = true;
    for (const string &n : needles)
      all = all && l.find(n) != string::npos;
    found = found || all;
  }
  return found;
}

static size_t count_prefix(const string &text, const string &prefix) {
  size_t n = 0;
  for (const string &l : lines(text))
    if (l.compare(0, prefix.size(), prefix) == 0)
      n++;
  return n;
}

// Every line of --json-stream output must be a JSON object, and the run must
// report at least one solution.
static void check_json_stream(const string &model, const vector<string> &extra) {
  vector<string> args = {model, "--json-stream"};
  args.insert(args.end(), extra.begin(), extra.end());
  Run r = run(args);
  if (r.exit_code != 0) {
    fail("exit code " + std::to_string(r.exit_code) + ": " + r.command, r.out);
    return;
  }
  size_t solutions = 0;
  for (const string &l : lines(r.out)) {
    if (!json_check::is_valid(l) || l[0] != '{') {
      fail("invalid JSON line from: " + r.command, l);
      return;
    }
    if (l.find("\"type\": \"solution\"") != string::npos)
      solutions++;
  }
  if (solutions == 0)
    fail("no solution reported by: " + r.command, r.out);
}

// --output-json (without --json-stream) wraps each MUS in markers; the text
// between them must be JSON.
static void check_output_json(const string &model) {
  Run r = run({model, "--output-json", "--no-progress"});
  if (r.exit_code != 0) {
    fail("exit code " + std::to_string(r.exit_code) + ": " + r.command, r.out);
    return;
  }
  const string start = "%%%mzn-json-start\n", end = "%%%mzn-json-end";
  size_t found = 0;
  for (size_t pos = r.out.find(start); pos != string::npos;
       pos = r.out.find(start, pos + 1)) {
    size_t body = pos + start.size();
    size_t stop = r.out.find(end, body);
    if (stop == string::npos) {
      fail("unterminated JSON block from: " + r.command, r.out);
      return;
    }
    string doc = r.out.substr(body, stop - body);
    if (!json_check::is_valid(doc))
      fail("invalid JSON block from: " + r.command, doc);
    // Nothing timed out, so nothing is marked.
    if (doc.find("\"may_not_be_minimal\": false") == string::npos)
      fail("JSON block without \"may_not_be_minimal\": false: " + r.command,
           doc);
    found++;
  }
  if (found == 0)
    fail("no JSON block from: " + r.command, r.out);
}

// Each enumerator finds every MUS of the latin squares example.
static void check_enumerators(const string &model) {
  const size_t expected = 12;
  const vector<vector<string>> configs = {
      {},
      {"--paramset", "fzn"},
      {"--use-old-enumer"},
      {"--paramset", "fzn", "--use-old-enumer"},
      {"--no-binarize", "--structure", "flat", "--remus"},
      {"--remus"},
      {"--remus", "--paramset", "fzn", "--shrink-alg", "lin"},
      {"--restarts"},
      {"--paramset", "fzn", "--restarts"},
  };
  for (const vector<string> &extra : configs) {
    vector<string> args = {model, "-a", "--output-brief", "--no-progress"};
    args.insert(args.end(), extra.begin(), extra.end());
    Run r = run(args);
    size_t got = count_prefix(r.out, "MUS:");
    if (r.exit_code != 0 || got != expected)
      fail("expected " + std::to_string(expected) + " MUSes and exit 0, got " +
               std::to_string(got) + " and exit " +
               std::to_string(r.exit_code) + ": " + r.command,
           r.out);
  }
}

// Every option the IDE can pass from findmus.msc must be accepted.
static void check_msc_flags(const string &msc_path, const string &model) {
  std::ifstream f(msc_path);
  if (!f.is_open()) {
    fail("cannot open " + msc_path);
    return;
  }
  std::stringstream ss;
  ss << f.rdbuf();
  const string msc = ss.str();

  // Matches ["--flag", "description", "type", "default"]
  static const std::regex entry(
      R"re(\[\s*"(-[^"]*)"\s*,\s*"[^"]*"\s*,\s*"([^"]*)"\s*,\s*"([^"]*)"\s*\])re");
  size_t checked = 0;
  for (auto it = std::sregex_iterator(msc.begin(), msc.end(), entry);
       it != std::sregex_iterator(); ++it) {
    const string flag = (*it)[1], type = (*it)[2], def = (*it)[3];
    if (flag == "--help")
      continue; // prints help instead of running
    vector<string> args = {model, "--no-progress", flag};
    if (type != "bool") {
      if (def.empty())
        continue; // no sensible value to pass
      args.push_back(def);
    }
    Run r = run(args);
    if (r.exit_code != 0)
      fail("option from findmus.msc rejected (exit " +
               std::to_string(r.exit_code) + "): " + r.command,
           r.out);
    checked++;
  }
  if (checked < 20)
    fail("only " + std::to_string(checked) + " options found in " + msc_path);
}

// Bad option values give a message and exit code 1. A crash also exits with 1
// (MiniZinc's handler catches it), so the message is checked too.
static void check_bad_options(const string &model) {
  const vector<vector<string>> cases = {
      {"-n", "abc"},  {"-n"},          {"-t", "10x"},
      {"--depth"},    {"--depth", "2x"}, {"--paramset"},
      {"--verbose-map", "-1"}, {"--solver-timelimit", "0"},
  };
  for (const vector<string> &c : cases) {
    vector<string> args = {model, "--no-progress"};
    args.insert(args.end(), c.begin(), c.end());
    Run r = run(args, true);
    if (r.exit_code != 1 || r.out.find("Option " + c[0]) == string::npos)
      fail("expected an error naming " + c[0] + " and exit 1, got exit " +
               std::to_string(r.exit_code) + ": " + r.command,
           r.out);
  }
}

// Bad option values, unknown options and wrong choices give a message and
// the usage on stderr only, so a --json-stream on stdout stays clean.
static void check_bad_option_streams(const string &model) {
  const vector<vector<string>> cases = {
      {"--bogus"},          {"--paramset", "nope"}, {"--depth", "deep"},
      {"--shrink-alg", "x"}, {"--structure", "x"},  {"--filter-mode", "x"},
      {"-n", "abc"},
  };
  for (const vector<string> &c : cases) {
    vector<string> args = {model, "--no-progress", "--json-stream"};
    args.insert(args.end(), c.begin(), c.end());
    Run out = run(args), all = run(args, true);
    if (out.exit_code != 1 || !out.out.empty())
      fail("expected exit 1 and nothing on stdout, got exit " +
               std::to_string(out.exit_code) + ": " + out.command,
           out.out);
    if (all.out.find("usage:") == string::npos)
      fail("no usage on stderr: " + all.command, all.out);
  }
}

// --help and --version exit 0, and both give the version that the solver
// configuration (findmus.msc) states.
static void check_help_and_version(const string &msc) {
  std::ifstream f(msc);
  std::stringstream ss;
  ss << f.rdbuf();
  std::smatch m;
  const string text = ss.str();
  if (!std::regex_search(text, m, std::regex("\"version\": \"([^\"]+)\""))) {
    fail("no version in " + msc, text);
    return;
  }
  const string version = m[1];

  Run r = run({"--version"});
  if (r.exit_code != 0 || r.out != "findMUS version " + version + "\n")
    fail("--version: expected \"findMUS version " + version +
             "\" and exit 0, got exit " + std::to_string(r.exit_code) + ": " +
             r.command,
         r.out);
  r = run({"--help"});
  if (r.exit_code != 0 || r.out.find("version: " + version) == string::npos ||
      r.out.find("Default: no limit") == string::npos)
    fail("--help: expected the help with version " + version +
             " and exit 0, got exit " + std::to_string(r.exit_code) + ": " +
             r.command,
         r.out);
}

// --solvers and --solvers-json list the available solvers.
static void check_solver_listing() {
  Run r = run({"--solvers"});
  if (r.exit_code != 0 || r.out.find("Available solver") == string::npos)
    fail("--solvers listed nothing: " + r.command, r.out);
  r = run({"--solvers-json"});
  if (r.exit_code != 0 || !json_check::is_valid(r.out) || r.out.find('[') != 0)
    fail("--solvers-json did not print a JSON array: " + r.command, r.out);
}

// In brief output each name group @{...} is closed before the ":(" that
// follows it.
static void check_brief_names(const string &model) {
  Run r = run({model, "--output-brief", "--no-progress"});
  size_t groups = 0;
  for (size_t at = r.out.find("@{"); at != string::npos;
       at = r.out.find("@{", at + 2)) {
    size_t colon = r.out.find(":(", at);
    if (colon == string::npos || r.out[colon - 1] != '}') {
      fail("unclosed @{ in brief output: " + r.command, r.out);
      return;
    }
    groups++;
  }
  if (groups == 0)
    fail("no named constraints in brief output: " + r.command, r.out);
}

// A missing oracle (.log) file is ignored; it must not drop the paths file,
// which would change the reported constraints.
static void check_missing_oracle(const string &model) {
  const vector<string> common = {"--output-brief", "--no-progress",
                                 "--no-stats"};
  vector<string> plain = {model}, with_oracle = {model, "/nonexistent/x.log"};
  plain.insert(plain.end(), common.begin(), common.end());
  with_oracle.insert(with_oracle.end(), common.begin(), common.end());
  Run a = run(plain), b = run(with_oracle);
  if (a.exit_code != 0 || b.exit_code != 0 || a.out != b.out)
    fail("missing oracle file changed the result: " + b.command,
         "without:\n" + a.out + "\nwith:\n" + b.out);
}

// A model that does not compile reports every MiniZinc error with its
// location, as plain text and, with --json-stream, as MiniZinc JSON errors.
static void check_model_errors(const string &model) {
  Run r = run({model, "--no-progress"}, true);
  for (const string &var : {"`n'", "`m'"})
    if (r.exit_code != 1 ||
        r.out.find("variable " + var + " must be defined") == string::npos)
      fail("expected the error for " + var + " and exit 1, got exit " +
               std::to_string(r.exit_code) + ": " + r.command,
           r.out);
  if (r.out.find("missing_data.mzn:1.") == string::npos)
    fail("no error location from: " + r.command, r.out);

  r = run({model, "--json-stream"});
  size_t errors = 0;
  for (const string &l : lines(r.out)) {
    if (!json_check::is_valid(l) || l[0] != '{') {
      fail("invalid JSON line from: " + r.command, l);
      return;
    }
    if (l.find("\"type\": \"error\"") != string::npos &&
        l.find("\"location\"") != string::npos)
      errors++;
  }
  if (r.exit_code != 1 || errors != 2)
    fail("expected 2 located JSON errors and exit 1, got " +
             std::to_string(errors) + " and exit " +
             std::to_string(r.exit_code) + ": " + r.command,
         r.out);
}

// --output-html escapes names: once the tags findMUS writes are removed, no
// '<' or '>' may be left.
static void check_output_html(const string &model) {
  Run r = run({model, "--output-html", "--no-progress", "--no-stats"});
  const string start = "%%%mzn-html-start\n", end = "%%%mzn-html-end";
  size_t pos = r.out.find(start);
  size_t stop = pos == string::npos ? pos : r.out.find(end, pos);
  if (r.exit_code != 0 || stop == string::npos) {
    fail("no HTML block from: " + r.command, r.out);
    return;
  }
  const string html = r.out.substr(pos + start.size(), stop - pos - start.size());
  static const std::regex tags(
      R"re(<div class="explanation" style="[^"]*">|<a href="[^"<>]*">|</a>|</div>|<br/>)re");
  const string text = std::regex_replace(html, tags, "");
  if (text.find_first_of("<>") != string::npos)
    fail("unescaped HTML from: " + r.command, html);
  if (text.find("&quot;different&quot;") == string::npos)
    fail("constraint name missing from HTML: " + r.command, html);
}

// A solver error stops the run with exit 1 instead of counting the check as
// satisfiable, which could silently lose MUSes. So do solver flags MiniZinc
// rejects, and --oracle-only without an oracle.
static void check_solver_errors(const string &model) {
  char dir_template[] = "/tmp/findmus-e2e-XXXXXX";
  const char *dir = mkdtemp(dir_template);
  if (dir == nullptr) {
    fail("cannot create a temporary directory");
    return;
  }
  const string d = dir;
  // A FlatZinc solver that reports an error for every model.
  {
    std::ofstream sh(d + "/error.sh");
    sh << "#!/bin/sh\necho '=====ERROR====='\n";
  }
  chmod((d + "/error.sh").c_str(), 0755);
  {
    std::ofstream msc(d + "/error.msc");
    msc << "{\"id\": \"test.findmus.error\", \"name\": \"Error\", "
        << "\"version\": \"1.0\", \"executable\": \"" << d << "/error.sh\", "
        << "\"supportsFzn\": true, \"needsSolns2Out\": true}\n";
  }
  // The failed subproblem is saved in the working directory.
  char cwd[4096];
  const bool have_cwd = getcwd(cwd, sizeof cwd) != nullptr;
  if (!have_cwd || chdir(dir) != 0) {
    fail("cannot change to " + d);
    return;
  }
  setenv("MZN_SOLVER_PATH", dir, 1);

  Run r = run({model, "--no-progress", "--subsolver", "test.findmus.error"},
              true);
  if (r.exit_code != 1 ||
      r.out.find("solver reported an error") == string::npos)
    fail("expected a solver error and exit 1, got exit " +
             std::to_string(r.exit_code) + ": " + r.command,
         r.out);
  std::ifstream saved(d + "/FINDMUS_failed_subproblem.fzn");
  if (!saved.is_open())
    fail("failed subproblem not saved: " + r.command, r.out);
  r = run({model, "--json-stream", "--subsolver", "test.findmus.error"});
  if (r.exit_code != 1 ||
      !json_stream_has(r, {"\"type\": \"error\"", "\"message\": ",
                           "solver reported an error"}))
    fail("expected a MiniZinc JSON error and exit 1, got exit " +
             std::to_string(r.exit_code) + ": " + r.command,
         r.out);

  unsetenv("MZN_SOLVER_PATH");
  if (chdir(cwd) != 0)
    fail("cannot change back to " + string(cwd));
  for (const char *f : {"error.sh", "error.msc", "FINDMUS_failed_subproblem.fzn"})
    std::remove((d + "/" + f).c_str());
  rmdir(dir);

  r = run({model, "--no-progress", "--solver-flags", "--no-such-flag"}, true);
  if (r.exit_code != 1 || r.out.find("--no-such-flag") == string::npos)
    fail("expected the bad solver flag to be reported and exit 1, got exit " +
             std::to_string(r.exit_code) + ": " + r.command,
         r.out);

  r = run({model, "--no-progress", "--oracle-only"}, true);
  if (r.exit_code != 1 || r.out.find("--oracle-only") == string::npos)
    fail("expected --oracle-only without an oracle to be refused, got exit " +
             std::to_string(r.exit_code) + ": " + r.command,
         r.out);
}

// --adapt-timelimit leaves the checks at least 100 ms, so the slower checks
// on the pigeonhole constraints do not time out and both MUSes are found.
static void check_adapt_timelimit(const string &model, const string &data) {
  Run r = run({model, data, "-a", "--output-brief", "--no-progress",
               "--adapt-timelimit"});
  size_t got = count_prefix(r.out, "MUS:");
  if (r.exit_code != 0 || got != 2)
    fail("expected 2 MUSes and exit 0, got " + std::to_string(got) +
             " and exit " + std::to_string(r.exit_code) + ": " + r.command,
         r.out);
  if (r.out.find("Adapting solver time limit to: 100 ms") == string::npos)
    fail("adapted limit not reported in ms: " + r.command, r.out);
}

// With 9 pigeons the pigeonhole checks take over a second, so with a 100 ms
// limit they time out. Each MUS found after a timeout is marked as possibly
// not minimal, and the run ends with a warning that MUSes may be missing.
static void check_timeouts(const string &model, const string &data) {
  const vector<string> common = {model, data, "-a", "--solver-timelimit",
                                 "100"};
  vector<string> args = common;
  args.insert(args.end(), {"--output-brief", "--no-progress"});
  Run r = run(args, true);
  if (r.exit_code != 0 || count_prefix(r.out, "MUS:") == 0)
    fail("expected a MUS and exit 0, got exit " +
             std::to_string(r.exit_code) + ": " + r.command,
         r.out);
  if (r.out.find("Note: this set may not be minimal") == string::npos)
    fail("MUS found after a timeout not marked: " + r.command, r.out);
  if (r.out.find("Warning: ") == string::npos ||
      r.out.find("timed out") == string::npos)
    fail("no warning about timed out checks: " + r.command, r.out);

  args = common;
  args.insert(args.end(), {"--json-stream", "--output-json"});
  r = run(args);
  bool warning = false, marked = false;
  for (const string &l : lines(r.out)) {
    if (!json_check::is_valid(l) || l[0] != '{') {
      fail("invalid JSON line from: " + r.command, l);
      return;
    }
    if (l.find("\"type\": \"warning\"") != string::npos)
      warning = true;
    if (l.find("\"type\": \"solution\"") != string::npos &&
        l.find("\"may_not_be_minimal\": true") != string::npos)
      marked = true;
  }
  if (r.exit_code != 0 || !warning || !marked)
    fail("expected a JSON warning and a marked solution, got warning=" +
             std::to_string(warning) + " marked=" + std::to_string(marked) +
             " exit " + std::to_string(r.exit_code) + ": " + r.command,
         r.out);
}

// Ends of a run other than finding MUSes: a satisfiable model is a message,
// not an error (exit 0); an unsatisfiable background is an error (exit 1).
// With --json-stream both are JSON, and so is everything else on stdout.
static void check_early_exits(const string &satisfiable,
                              const string &bad_background,
                              const string &model) {
  Run r = run({satisfiable, "--no-progress"}, true);
  if (r.exit_code != 0 || r.out.find("satisfiable") == string::npos ||
      r.out.find("Error") != string::npos)
    fail("expected a message that the model is satisfiable and exit 0, got "
         "exit " + std::to_string(r.exit_code) + ": " + r.command,
         r.out);
  r = run({satisfiable, "--json-stream"});
  if (r.exit_code != 0 ||
      !json_stream_has(r, {"\"type\": \"comment\"", "satisfiable"}))
    fail("expected a JSON comment that the model is satisfiable, got exit " +
             std::to_string(r.exit_code) + ": " + r.command,
         r.out);

  r = run({bad_background, "--no-progress"}, true);
  if (r.exit_code != 1 || r.out.find("Error: The background") == string::npos)
    fail("expected a background error and exit 1, got exit " +
             std::to_string(r.exit_code) + ": " + r.command,
         r.out);
  r = run({bad_background, "--json-stream"});
  if (r.exit_code != 1 ||
      !json_stream_has(r, {"\"type\": \"error\"", "\"what\": ",
                           "\"message\": \"The background"}))
    fail("expected a MiniZinc JSON background error, got exit " +
             std::to_string(r.exit_code) + ": " + r.command,
         r.out);

  // A bad option prints its message and the usage on stderr only.
  r = run({model, "--json-stream", "-n", "abc"});
  if (r.exit_code != 1 || !r.out.empty())
    fail("expected nothing on stdout and exit 1, got exit " +
             std::to_string(r.exit_code) + ": " + r.command,
         r.out);
}

// --seed changes the random choices of the map_qx shrink, so the search
// takes a different path (other solver call counts) to the same MUSes; the
// same seed, or none, repeats a run exactly.
static void check_seed(const string &model) {
  // The MUSes found, in order, and the solver call counts (not the time).
  auto stats = [](const Run &r) {
    string key;
    for (const string &l : lines(r.out))
      if (l.compare(0, 4, "MUS:") == 0)
        key += l + "\n";
    size_t at = r.out.find("map:");
    return at == string::npos ? key : key + r.out.substr(at);
  };
  const vector<string> common = {model, "-a", "--output-brief", "--no-progress",
                                 "--paramset", "fzn"};
  Run plain = run(common), again = run(common);
  if (stats(plain) != stats(again))
    fail("two runs without --seed differ: " + plain.command,
         plain.out + "\n---\n" + again.out);
  bool changed = false;
  for (const char *seed : {"1", "2", "3"}) {
    vector<string> args = common;
    args.insert(args.end(), {"--seed", seed});
    Run r = run(args), r2 = run(args);
    if (r.exit_code != 0 || count_prefix(r.out, "MUS:") != 12)
      fail("expected 12 MUSes and exit 0: " + r.command, r.out);
    if (stats(r) != stats(r2))
      fail("the same seed gave different searches: " + r.command,
           r.out + "\n---\n" + r2.out);
    changed = changed || stats(r) != stats(plain);
  }
  if (!changed)
    fail("--seed made no difference to the search: " + plain.command,
         plain.out);
}

// With 10 pigeons a solver check runs for many seconds past its own limit
// (Gecode does not stop), which used to hold a run with -t 300 for over 20 s.
// The watchdog ends it about a second after the limit, with a warning, and
// removes the compiled model.
static void check_watchdog(const string &model, const string &data) {
  const vector<string> common = {model, data, "-a", "-t", "300",
                                 "--solver-timelimit", "100", "--no-progress"};
  auto start = std::chrono::steady_clock::now();
  Run r = run(common, true);
  double took = since(start);
  if (r.exit_code != 0 || took > 6)
    fail("expected exit 0 within 6 s, got exit " +
             std::to_string(r.exit_code) + " after " + std::to_string(took) +
             " s: " + r.command,
         r.out);
  if (r.out.find("Warning: The time limit (-t) passed while a solver check "
                 "was still running") == string::npos)
    fail("no warning that the watchdog stopped the run: " + r.command, r.out);

  vector<string> args = common;
  args.push_back("--json-stream");
  r = run(args);
  bool warned = false;
  for (const string &l : lines(r.out)) {
    if (!json_check::is_valid(l))
      fail("invalid JSON line from: " + r.command, l);
    warned = warned || (l.find("\"type\": \"warning\"") != string::npos &&
                        l.find("time limit (-t)") != string::npos);
  }
  if (!warned)
    fail("no JSON warning that the watchdog stopped the run: " + r.command,
         r.out);
}

// Ctrl-C during a check that does not stop ends the run a second later with
// a warning and exit 130; a second Ctrl-C ends it at once.
static void check_interrupt(const string &model, const string &data) {
  const string command = command_line({model, data, "-a", "--solver-timelimit",
                                       "100", "--no-progress"});
  for (int presses : {1, 2}) {
    string script = command + " & p=$!; sleep 1; kill -INT $p; ";
    if (presses == 2)
      script += "sleep 0.1; kill -INT $p; ";
    script += "wait $p";
    auto start = std::chrono::steady_clock::now();
    Run r = run_shell("sh -c " + quote(script), true);
    double took = since(start);
    const double limit = presses == 1 ? 6 : 4;
    if (r.exit_code != 130 || took > limit)
      fail("Ctrl-C x" + std::to_string(presses) +
               ": expected exit 130 within " + std::to_string(limit) +
               " s, got exit " + std::to_string(r.exit_code) + " after " +
               std::to_string(took) + " s: " + r.command,
           r.out);
    bool warned = r.out.find("Warning: Interrupted while a solver check was "
                             "running") != string::npos;
    if (warned != (presses == 1))
      fail("Ctrl-C x" + std::to_string(presses) +
               (presses == 1 ? ": no warning" : ": unexpected warning") +
               " about the interrupted check: " + r.command,
           r.out);
  }
}

// A run that stops early prints the set it was working on as "Leftover:",
// never as "MUS:", with a note that it is not a MUS.
static void check_leftover(const string &model) {
  // -t 1 stops the search before its first MUS. The start-up check also
  // gets only 1 ms, so on a busy machine it can fail instead: try again.
  Run r;
  for (int attempt = 0; attempt < 5; attempt++) {
    r = run({model, "-a", "-t", "1", "--no-progress", "--output-brief"}, true);
    if (r.out.find("Cannot prove the model unsatisfiable") == string::npos)
      break;
  }
  if (r.exit_code != 0 || count_prefix(r.out, "Leftover:") != 1)
    fail("expected one Leftover: line and exit 0: " + r.command, r.out);
  if (count_prefix(r.out, "MUS:") != 0)
    fail("a leftover set was printed as a MUS: " + r.command, r.out);
  if (r.out.find("Note: this set is not a MUS") == string::npos)
    fail("leftover set has no note: " + r.command, r.out);

  r = run({model, "-a", "-t", "1", "--no-progress", "--output-brief",
           "--no-leftover"},
          true);
  if (count_prefix(r.out, "Leftover:") != 0)
    fail("leftover printed despite --no-leftover: " + r.command, r.out);
}

int main(int argc, char **argv) {
  if (argc != 4) {
    std::cerr << "usage: e2e_tests <findMUS> <findmus.msc> <source dir>\n";
    return EXIT_FAILURE;
  }
  findmus = argv[1];
  const string msc = argv[2];
  const string src = argv[3];
  const string quoted = src + "/tests/models/quoted_names.mzn";
  const string latin = src + "/examples/minizinc/latin_squares/latin_squares.mzn";

  const vector<vector<string>> stream_configs = {
      {},
      {"--paramset", "hint", "--adapt-timelimit"},
      {"--output-html"},
      {"--output-json"},
      {"--output-brief"},
      {"--output-human"},
      {"-a", "--verbose"},
      {"--use-old-enumer", "-a"},
  };
  for (const string &model : {quoted, latin})
    for (const vector<string> &extra : stream_configs)
      check_json_stream(model, extra);

  check_output_json(quoted);
  check_enumerators(latin);
  check_seed(latin);
  check_leftover(latin);
  check_msc_flags(msc, latin);
  check_bad_options(latin);
  check_bad_option_streams(latin);
  check_help_and_version(msc);
  check_solver_listing();
  check_brief_names(src + "/tests/models/named.mzn");
  check_missing_oracle(latin);
  check_model_errors(src + "/tests/models/missing_data.mzn");
  check_output_html(quoted);
  check_solver_errors(latin);
  check_early_exits(src + "/tests/models/satisfiable.mzn",
                    src + "/tests/models/bad_background.mzn", latin);
  const string pigeons = src + "/tests/models/pigeonhole.mzn";
  check_adapt_timelimit(pigeons, src + "/tests/models/pigeonhole_6.dzn");
  check_timeouts(pigeons, src + "/tests/models/pigeonhole_9.dzn");
  check_watchdog(pigeons, src + "/tests/models/pigeonhole_10.dzn");
  check_interrupt(pigeons, src + "/tests/models/pigeonhole_10.dzn");

  if (failures) {
    std::cerr << failures << " end-to-end check(s) failed" << std::endl;
    return EXIT_FAILURE;
  }
  std::cout << "All end-to-end tests passed" << std::endl;
  return EXIT_SUCCESS;
}
