// A minimal JSON validator for tests. It only answers "is this one complete,
// well-formed JSON value?", which is all the output checks need, so the tests
// do not depend on a JSON library.
#ifndef FINDMUS_TESTS_JSON_CHECK_H
#define FINDMUS_TESTS_JSON_CHECK_H

#include <cctype>
#include <cstring>
#include <string>

namespace json_check {

class Validator {
  const std::string &s;
  size_t i = 0;

  void ws() {
    while (i < s.size() && std::strchr(" \t\r\n", s[i]) != nullptr)
      i++;
  }
  bool lit(const char *w) {
    size_t n = std::strlen(w);
    if (s.compare(i, n, w) != 0)
      return false;
    i += n;
    return true;
  }
  bool digits() {
    size_t start = i;
    while (i < s.size() && std::isdigit(static_cast<unsigned char>(s[i])))
      i++;
    return i > start;
  }
  bool number() {
    if (i < s.size() && s[i] == '-')
      i++;
    if (i < s.size() && s[i] == '0')
      i++;
    else if (!digits())
      return false;
    if (i < s.size() && s[i] == '.') {
      i++;
      if (!digits())
        return false;
    }
    if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
      i++;
      if (i < s.size() && (s[i] == '+' || s[i] == '-'))
        i++;
      if (!digits())
        return false;
    }
    return true;
  }
  bool string() {
    if (i >= s.size() || s[i] != '"')
      return false;
    i++;
    while (i < s.size()) {
      unsigned char c = static_cast<unsigned char>(s[i]);
      if (c == '"') {
        i++;
        return true;
      }
      if (c < 0x20)
        return false; // raw control characters are not allowed
      if (c == '\\') {
        i++;
        if (i >= s.size())
          return false;
        char e = s[i];
        if (e == 'u') {
          for (int k = 0; k < 4; k++) {
            i++;
            if (i >= s.size() ||
                !std::isxdigit(static_cast<unsigned char>(s[i])))
              return false;
          }
        } else if (std::strchr("\"\\/bfnrt", e) == nullptr) {
          return false;
        }
      }
      i++;
    }
    return false;
  }
  bool array() {
    i++; // '['
    ws();
    if (i < s.size() && s[i] == ']') {
      i++;
      return true;
    }
    while (true) {
      if (!value())
        return false;
      ws();
      if (i < s.size() && s[i] == ',') {
        i++;
        continue;
      }
      if (i < s.size() && s[i] == ']') {
        i++;
        return true;
      }
      return false;
    }
  }
  bool object() {
    i++; // '{'
    ws();
    if (i < s.size() && s[i] == '}') {
      i++;
      return true;
    }
    while (true) {
      ws();
      if (!string())
        return false;
      ws();
      if (i >= s.size() || s[i] != ':')
        return false;
      i++;
      if (!value())
        return false;
      ws();
      if (i < s.size() && s[i] == ',') {
        i++;
        continue;
      }
      if (i < s.size() && s[i] == '}') {
        i++;
        return true;
      }
      return false;
    }
  }
  bool value() {
    ws();
    if (i >= s.size())
      return false;
    switch (s[i]) {
    case '{':
      return object();
    case '[':
      return array();
    case '"':
      return string();
    case 't':
      return lit("true");
    case 'f':
      return lit("false");
    case 'n':
      return lit("null");
    default:
      return number();
    }
  }

public:
  explicit Validator(const std::string &text) : s(text) {}
  bool valid() {
    i = 0;
    if (!value())
      return false;
    ws();
    return i == s.size();
  }
};

inline bool is_valid(const std::string &text) {
  return Validator(text).valid();
}

} // namespace json_check

#endif
