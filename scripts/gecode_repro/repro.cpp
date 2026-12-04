// Reproducer for Gecode reporting a satisfiable model unsatisfiable on Windows
// ARM64, using Gecode's C++ API only (no FlatZinc, no MiniZinc).
//
// X is a 3x3 matrix of variables over 1..3, row by row. The constraints:
//   D: distinct(column 1)
//   G: column 2 <lex column 1
//   L: row 2 <lex row 3
// D, G and L together have solutions, for example X = 3 1 1 / 1 1 1 / 2 1 1.
//
// For every combination of the constraints and each propagation level of
// distinct, prints whether search finds a solution, and whether the example
// solution is accepted when all variables are fixed to it. Exits 1 if any
// answer is wrong.
#include <gecode/int.hh>
#include <gecode/search.hh>

#include <iostream>
#include <string>

using namespace Gecode;

static const int witness[9] = {3, 1, 1, 1, 1, 1, 2, 1, 1};

class Repro : public Space {
public:
  IntVarArray x;

  Repro(const std::string &cons, IntPropLevel ipl, bool fix) : x(*this, 9, 1, 3) {
    IntVarArgs col1({x[0], x[3], x[6]});
    IntVarArgs col2({x[1], x[4], x[7]});
    IntVarArgs row2({x[3], x[4], x[5]});
    IntVarArgs row3({x[6], x[7], x[8]});
    if (cons.find('D') != std::string::npos)
      distinct(*this, col1, ipl);
    if (cons.find('G') != std::string::npos)
      rel(*this, col2, IRT_LE, col1); // lexicographic
    if (cons.find('L') != std::string::npos)
      rel(*this, row2, IRT_LE, row3); // lexicographic
    if (fix)
      for (int i = 0; i < 9; i++)
        rel(*this, x[i], IRT_EQ, witness[i]);
    branch(*this, x, INT_VAR_NONE(), INT_VAL_MIN());
  }
  Repro(Repro &s) : Space(s) { x.update(*this, s.x); }
  Space *copy() override { return new Repro(*this); }
};

// Prints the first solution, or "none".
static bool solve(const std::string &cons, IntPropLevel ipl, bool fix) {
  Repro *root = new Repro(cons, ipl, fix);
  DFS<Repro> dfs(root);
  delete root;
  Repro *s = dfs.next();
  if (!s) {
    std::cout << "none";
    return false;
  }
  for (int i = 0; i < 9; i++)
    std::cout << s->x[i].val() << (i % 3 == 2 && i < 8 ? " / " : i < 8 ? " " : "");
  delete s;
  return true;
}

int main() {
  std::cout << "Gecode " << GECODE_VERSION << "\n";
  const struct { IntPropLevel ipl; const char *name; } ipls[] = {
      {IPL_DEF, "IPL_DEF"}, {IPL_VAL, "IPL_VAL"},
      {IPL_BND, "IPL_BND"}, {IPL_DOM, "IPL_DOM"}};
  // Every combination is satisfiable, so every answer should be a solution.
  const char *combos[] = {"DGL", "DG", "DL", "GL", "D", "G", "L"};
  int wrong = 0;
  for (const auto &p : ipls)
    for (const char *c : combos)
      for (bool fix : {false, true}) {
        std::cout << c << " " << p.name << (fix ? " fixed to the example: " : " search: ");
        bool ok = solve(c, p.ipl, fix);
        std::cout << (ok ? "  ok" : "  WRONG") << "\n";
        wrong += !ok;
      }
  std::cout << (wrong ? std::to_string(wrong) + " wrong answers" : "all answers right") << "\n";
  return wrong ? 1 : 0;
}
