// End-to-end tests: run the findMUS binary on small models and check its
// output and exit codes.
//
// Usage: e2e_tests <findMUS binary> <findmus.msc> <source dir>
//
// MZN_STDLIB_DIR must point at the MiniZinc standard library.
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include <sys/wait.h>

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

static Run run(const vector<string> &args) {
  Run r;
  r.command = quote(findmus);
  for (const string &a : args)
    r.command += " " + quote(a);
  // stderr is not part of the contract being checked; keep the log quiet.
  FILE *p = popen((r.command + " 2>/dev/null").c_str(), "r");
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

static vector<string> lines(const string &text) {
  vector<string> result;
  std::istringstream is(text);
  for (string line; std::getline(is, line);)
    if (!line.empty())
      result.push_back(line);
  return result;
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
  check_msc_flags(msc, latin);

  if (failures) {
    std::cerr << failures << " end-to-end check(s) failed" << std::endl;
    return EXIT_FAILURE;
  }
  std::cout << "All end-to-end tests passed" << std::endl;
  return EXIT_SUCCESS;
}
