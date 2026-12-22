/* Clonk component text files (Scenario.txt, Player.txt, DefCore.txt, Title.txt, ...):
     [Section]
     Key=Value
   Values are the file's bytes (Windows-1252). Editing keeps comments, unknown keys and the order of
   everything; new keys are appended to their section, new sections to the end. Keys and sections
   are matched case sensitive like C4Compiler. */

#pragma once

#include <stdint.h>
#include <string>
#include <vector>

class TextDoc {
public:
  TextDoc() = default;
  explicit TextDoc(const std::string &content) { parse(content); }
  explicit TextDoc(const std::vector<uint8_t> &content) { parse(std::string(content.begin(), content.end())); }

  void parse(const std::string &content);
  std::string toString() const;
  std::vector<uint8_t> toBytes() const;

  bool has(const std::string &section, const std::string &key) const;
  std::string get(const std::string &section, const std::string &key, const std::string &def = {}) const;
  int getInt(const std::string &section, const std::string &key, int def = 0) const;
  // comma separated integers ("Climate=50,10,0,100")
  std::vector<int> getInts(const std::string &section, const std::string &key) const;

  void set(const std::string &section, const std::string &key, const std::string &value);
  void setInt(const std::string &section, const std::string &key, int value);
  void remove(const std::string &section, const std::string &key);

  std::vector<std::string> sections() const;
  std::vector<std::string> keys(const std::string &section) const;

private:
  struct Line {
    std::string text;    // original text (comments, blank lines, section headers)
    std::string section; // section the line belongs to
    std::string key;     // empty for non key lines
    std::string value;
    bool dirty = false; // written as key=value instead of the original text
  };
  std::vector<Line> lines_;
  bool crlf_ = true;

  int find(const std::string &section, const std::string &key) const;
};

// UTF-8 as the Windows-1252 bytes of the game's files
std::string toAnsi(const std::string &utf8);
// Trims spaces and tabs
std::string trimmed(const std::string &s);
// Splits at a separator, leaving out empty parts
std::vector<std::string> splitString(const std::string &s, char sep);
// ASCII case insensitive comparison
// lstrcmpi of UTF-8 texts: "word sort", hyphens and apostrophes only count between otherwise equal
// texts
int wordCompare(const std::string &a, const std::string &b);
bool equalsNoCase(const std::string &a, const std::string &b);
bool startsWithNoCase(const std::string &s, const std::string &prefix);
bool endsWithNoCase(const std::string &s, const std::string &suffix);
// strtol of the start, like atoi
int toInt(const std::string &s, int def = 0);
