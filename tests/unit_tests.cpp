// Unit tests for small pieces of the library that do not need a solver.
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "NamePathMap.h"
#include "Node.h"
#include "Selection.h"
#include "Types.h"
#include "json_check.h"
#include "string_utils.h"

using namespace HierMUS;

static int failures = 0;

#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      std::cerr << __FILE__ << ":" << __LINE__ << ": CHECK failed: " #cond     \
                << std::endl;                                                  \
      failures++;                                                              \
    }                                                                          \
  } while (0)

static size_t count_iterations(const ExpandedNodeSet &s) {
  size_t n = 0;
  // Bounded, so a broken iterator fails the test instead of running off.
  for (auto it = s.begin(); it != s.end() && n <= s.size() + 1; ++it)
    n++;
  return n;
}

// Inserting a node that is already present must not add a second parent.
static void test_expanded_node_set_duplicate_insert() {
  MapNode a("a"), b("b"), p("p");
  ExpandedNodeSet s;
  s.insert(&a);
  s.insert(&b, &p);
  s.insert(&a);
  s.insert(&b, &b);

  CHECK(s.size() == 2);
  CHECK(s.get_roots().size() == 2);
  CHECK(count_iterations(s) == 2);

  // The first parent is kept.
  for (const ExpandedNode en : s) {
    if (en.child == &b)
      CHECK(en.parent == &p);
    if (en.child == &a)
      CHECK(en.parent == &a);
  }

  s.erase(&a);
  CHECK(s.size() == 1);
  CHECK(s.get_roots().size() == 1);
  CHECK(count_iterations(s) == 1);
}

// The union of overlapping selections selects each shared node once.
static void test_selection_union_overlap() {
  MapNode a("a"), b("b"), c("c");
  Selection s1, s2;
  s1.select(&a);
  s1.select(&b);
  s2.select(&b);
  s2.select(&c);

  Selection u = sel_union(s1, s2);
  CHECK(u.size() == 3);
  CHECK(u.const_included().size() == 3);
  CHECK(u.const_included().get_roots().size() == 3);
  CHECK(count_iterations(u.const_included()) == 3);
}

static void test_escape_json() {
  CHECK(utils::escape_json("plain") == "plain");
  CHECK(utils::escape_json("a\"b") == "a\\\"b");
  CHECK(utils::escape_json("a\\b") == "a\\\\b");
  CHECK(utils::escape_json("a\nb\rc\td") == "a\\nb\\rc\\td");
  CHECK(utils::escape_json(std::string("\x01", 1)) == "\\u0001");
  CHECK(utils::escape_json("x<y & 'z'") == "x<y & 'z'");

  const std::vector<std::string> tricky = {
      "",
      "quote \" backslash \\ slash /",
      "newline\ncarriage\rtab\tbell\a",
      std::string("nul\0inside", 10),
      "path|1|2;other|3|4",
      "unicode \xc3\xa9",
  };
  for (const std::string &t : tricky) {
    std::string doc = "{\"s\": \"" + utils::escape_json(t) + "\"}";
    CHECK(json_check::is_valid(doc));
  }
}

static void test_escape_html() {
  CHECK(utils::escape_html("plain 'x'") == "plain 'x'");
  CHECK(utils::escape_html("a<b>&\"c\"") == "a&lt;b&gt;&amp;&quot;c&quot;");
  CHECK(utils::escape_html("back\\slash") == "back\\slash");
}

// Names of constraints that are not in a paths file are their numbers, in
// any order of asking (a higher number first used to read past the end).
static void test_name_path_map_names() {
  NamePathMap m;
  CHECK(m.getName(5) == "5");
  CHECK(m.getName(0) == "0");
  CHECK(m.getName(100) == "100");
  CHECK(m.getName(5) == "5");
}

// Blank lines in a paths file are skipped.
static void test_name_path_map_blank_lines() {
  const std::filesystem::path p =
      std::filesystem::temp_directory_path() / "findmus_unit_test.paths";
  {
    std::ofstream f(p);
    f << "0\tc0\tpathA\n\n   \n1\tc1\tpathB\n\n";
  }
  NamePathMap m(p.string());
  CHECK(m.getNCons() == 2);
  CHECK(m.getPath("0") == "pathA");
  CHECK(m.getPath("1") == "pathB");
  std::filesystem::remove(p);
}

// A leftover set (the search stopped before shrinking it) is labelled and
// noted as not a MUS in every format, so it cannot be read as one.
static void test_leftover_summary() {
  ConstraintSet cs;
  ConstraintInfo ci;
  ci.leaf_name = "3";
  ci.name = "int_lin_le";
  ci.path = "m.mzn|1|1|1|5";
  cs.addConstraintInfo(ci.path, ci);

  const string mus = cs.getSummary(OUT_DEBUG);
  const string left =
      cs.getSummary(OUT_DEBUG, DEPTH_INSTANCE, ConstraintSet::LEFTOVER);
  CHECK(mus.compare(0, 5, "MUS: ") == 0);
  CHECK(left.compare(0, 10, "Leftover: ") == 0);
  CHECK(left.find("MUS:") == string::npos);
  CHECK(left.find("is not a MUS") != string::npos);
  CHECK(mus.find("is not a MUS") == string::npos);
  CHECK(cs.getSummary(OUT_NORMAL, DEPTH_INSTANCE, ConstraintSet::LEFTOVER)
            .compare(0, 10, "Leftover: ") == 0);
  CHECK(cs.getSummary(OUT_HUMAN, DEPTH_INSTANCE, ConstraintSet::LEFTOVER)
            .find("is not a MUS") != string::npos);
  CHECK(cs.getSummary(OUT_HTML, DEPTH_INSTANCE, ConstraintSet::LEFTOVER)
            .find("is not a MUS") != string::npos);

  const string json_mus = cs.getSummary(OUT_JSON);
  const string json_left =
      cs.getSummary(OUT_JSON, DEPTH_INSTANCE, ConstraintSet::LEFTOVER);
  CHECK(json_check::is_valid(json_mus));
  CHECK(json_check::is_valid(json_left));
  CHECK(json_mus.find("\"leftover\": false") != string::npos);
  CHECK(json_mus.find("\"may_not_be_minimal\": false") != string::npos);
  CHECK(json_left.find("\"leftover\": true") != string::npos);
  CHECK(json_left.find("\"may_not_be_minimal\": true") != string::npos);
}

static void test_json_check() {
  CHECK(json_check::is_valid("{\"a\": [1, -2.5e3, true, false, null, \"x\"]}"));
  CHECK(json_check::is_valid("  {}  "));
  CHECK(!json_check::is_valid("{\"a\": \"line\nbreak\"}"));
  CHECK(!json_check::is_valid("{\"a\": \"un\"escaped\"}"));
  CHECK(!json_check::is_valid("{\"a\": 1,}"));
  CHECK(!json_check::is_valid("{\"a\": 1} trailing"));
  CHECK(!json_check::is_valid("\\n\"}"));
}

int main() {
  test_expanded_node_set_duplicate_insert();
  test_selection_union_overlap();
  test_escape_json();
  test_escape_html();
  test_name_path_map_names();
  test_name_path_map_blank_lines();
  test_leftover_summary();
  test_json_check();

  if (failures) {
    std::cerr << failures << " check(s) failed" << std::endl;
    return EXIT_FAILURE;
  }
  std::cout << "All unit tests passed" << std::endl;
  return EXIT_SUCCESS;
}
