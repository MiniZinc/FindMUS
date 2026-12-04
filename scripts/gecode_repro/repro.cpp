// Reproducer for Gecode losing solutions on Windows ARM64, using Gecode's C++
// API only (no FlatZinc, no MiniZinc).
//
// For each case, a few variables over 1..3 and one or more constraints, it
// counts the solutions twice: with Gecode (depth-first search, all solutions)
// and by trying every assignment in plain C++. It also compares the first
// solution Gecode finds, branching in input order on the smallest value, with
// the first one in that order. Any difference is printed as WRONG and the exit
// status is 1.
//
// Cases: x rel y between two arrays (lexicographic, every relation, lengths 1
// to 4), distinct, and the model where this was found: a 3x3 matrix X with
// distinct(column 1), column 2 <lex column 1 and row 2 <lex row 3 (which has
// solutions, for example 3 1 1 / 1 1 1 / 2 1 1).
#include <gecode/int.hh>
#include <gecode/search.hh>

#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace Gecode;
using std::vector;

static const int LO = 1, HI = 3;

// The relation as plain C++: lexicographic comparison of two value lists.
static bool holds(IntRelType r, const vector<int> &a, const vector<int> &b) {
  int c = a < b ? -1 : (a > b ? 1 : 0); // std::vector compares lexicographically
  switch (r) {
  case IRT_EQ: return c == 0;
  case IRT_NQ: return c != 0;
  case IRT_LE: return c < 0;
  case IRT_LQ: return c <= 0;
  case IRT_GR: return c > 0;
  case IRT_GQ: return c >= 0;
  }
  return false;
}

struct Case {
  std::string name;
  int n; // variables
  std::function<void(Space &, const IntVarArray &)> post;
  std::function<bool(const vector<int> &)> check;
};

class Model : public Space {
public:
  IntVarArray x;
  Model(const Case &c) : x(*this, c.n, LO, HI) {
    c.post(*this, x);
    branch(*this, x, INT_VAR_NONE(), INT_VAL_MIN());
  }
  Model(Model &s) : Space(s) { x.update(*this, s.x); }
  Space *copy() override { return new Model(*this); }
};

static std::string show(const vector<int> &v) {
  if (v.empty()) return "none";
  std::ostringstream o;
  for (size_t i = 0; i < v.size(); i++) o << (i ? " " : "") << v[i];
  return o.str();
}

// Runs one case; returns whether Gecode agrees with the brute-force count.
static bool run(const Case &c) {
  // Brute force, in the order Gecode's search visits assignments.
  long expected = 0;
  vector<int> first_expected, v(c.n, LO);
  for (;;) {
    if (c.check(v)) {
      if (!expected) first_expected = v;
      expected++;
    }
    int i = c.n - 1;
    while (i >= 0 && v[i] == HI) v[i--] = LO;
    if (i < 0) break;
    v[i]++;
  }

  long found = 0;
  vector<int> first_found;
  Model *root = new Model(c);
  DFS<Model> dfs(root);
  delete root;
  while (Model *s = dfs.next()) {
    vector<int> sol;
    for (int i = 0; i < c.n; i++) sol.push_back(s->x[i].val());
    if (!c.check(sol))
      std::cout << c.name << ": Gecode's solution " << show(sol)
                << " violates the constraints\n";
    if (!found) first_found = sol;
    found++;
    delete s;
  }

  bool ok = found == expected && first_found == first_expected;
  std::cout << (ok ? "ok     " : "WRONG  ") << c.name << ": " << found
            << " solutions (expected " << expected << "), first "
            << show(first_found) << " (expected " << show(first_expected) << ")\n";
  return ok;
}

int main() {
  std::cout << "Gecode " << GECODE_VERSION << ", variables over " << LO << ".."
            << HI << "\n";
  const struct { IntRelType r; const char *name; } rels[] = {
      {IRT_LE, "<"}, {IRT_LQ, "<="}, {IRT_GR, ">"},
      {IRT_GQ, ">="}, {IRT_EQ, "=="}, {IRT_NQ, "!="}};

  vector<Case> cases;
  for (int len = 1; len <= 4; len++)
    for (const auto &r : rels) {
      IntRelType rt = r.r;
      cases.push_back(
          {"x " + std::string(r.name) + " y, lexicographic, length " + std::to_string(len),
           2 * len,
           [len, rt](Space &h, const IntVarArray &x) {
             IntVarArgs a, b;
             for (int i = 0; i < len; i++) { a << x[i]; b << x[len + i]; }
             rel(h, a, rt, b);
           },
           [len, rt](const vector<int> &v) {
             return holds(rt, vector<int>(v.begin(), v.begin() + len),
                          vector<int>(v.begin() + len, v.end()));
           }});
    }
  cases.push_back({"distinct, 3 variables", 3,
                   [](Space &h, const IntVarArray &x) { distinct(h, x); },
                   [](const vector<int> &v) {
                     return v[0] != v[1] && v[0] != v[2] && v[1] != v[2];
                   }});
  // X row by row: column j is X[j], X[3+j], X[6+j]; row i is X[3i .. 3i+2].
  cases.push_back(
      {"3x3: distinct(col 1), col 2 <lex col 1, row 2 <lex row 3", 9,
       [](Space &h, const IntVarArray &x) {
         IntVarArgs col1({x[0], x[3], x[6]}), col2({x[1], x[4], x[7]});
         IntVarArgs row2({x[3], x[4], x[5]}), row3({x[6], x[7], x[8]});
         distinct(h, col1);
         rel(h, col2, IRT_LE, col1);
         rel(h, row2, IRT_LE, row3);
       },
       [](const vector<int> &v) {
         vector<int> col1{v[0], v[3], v[6]}, col2{v[1], v[4], v[7]};
         vector<int> row2{v[3], v[4], v[5]}, row3{v[6], v[7], v[8]};
         return v[0] != v[3] && v[0] != v[6] && v[3] != v[6] &&
                holds(IRT_LE, col2, col1) && holds(IRT_LE, row2, row3);
       }});

  int wrong = 0;
  for (const Case &c : cases) wrong += !run(c);
  std::cout << (wrong ? std::to_string(wrong) + " of " + std::to_string(cases.size()) +
                            " cases wrong"
                      : "all answers right")
            << "\n";
  return wrong ? 1 : 0;
}
