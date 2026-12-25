#pragma once

#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

// ============================================================================
// PanelState — what the debug panel remembers between runs
// ============================================================================
// Which sections are open, which map view is picked, whether F1 has hidden the
// panel. ImGui's own imgui.ini keeps only a window's place and size.
//
// A flat list of "name = number" lines in debug_panel.ini, beside imgui.ini
// in the folder the game is run from. It is written on every change (a few
// hundred bytes, on a click), so a crash loses nothing. Delete the file to go
// back to the defaults. Lines that make no sense are skipped.
// ============================================================================
class PanelState {
public:
  int get(const std::string &name, int fallback) const {
    auto it = m_values.find(name);
    return it == m_values.end() ? fallback : it->second;
  }
  // True if that changed anything.
  bool set(const std::string &name, int value) {
    auto [it, added] = m_values.emplace(name, value);
    if (!added && it->second == value)
      return false;
    it->second = value;
    return true;
  }

  std::string toText() const {
    std::string out;
    for (const auto &[name, value] : m_values)
      out += name + " = " + std::to_string(value) + "\n";
    return out;
  }
  void fromText(const std::string &text) {
    m_values.clear();
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
      const size_t at = line.rfind(" = ");
      if (at == std::string::npos || at == 0)
        continue;
      const char *number = line.c_str() + at + 3;
      char *end = nullptr;
      const long v = std::strtol(number, &end, 10);
      if (end != number)
        m_values[line.substr(0, at)] = (int)v;
    }
  }

  void load(const char *path) {
    std::ifstream in(path);
    std::stringstream text;
    if (in)
      text << in.rdbuf();
    fromText(text.str());
  }
  void save(const char *path) const { std::ofstream(path) << toText(); }

private:
  std::map<std::string, int> m_values;
};
