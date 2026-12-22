#include "TextDoc.h"
#include "Font.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

std::string trimmed(const std::string &s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t'))
    a++;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t'))
    b--;
  return s.substr(a, b - a);
}

std::vector<std::string> splitString(const std::string &s, char sep) {
  std::vector<std::string> out;
  size_t start = 0;
  while (start <= s.size()) {
    size_t end = s.find(sep, start);
    if (end == std::string::npos)
      end = s.size();
    if (end > start)
      out.push_back(s.substr(start, end - start));
    start = end + 1;
  }
  return out;
}

bool equalsNoCase(const std::string &a, const std::string &b) {
  if (a.size() != b.size())
    return false;
  for (size_t i = 0; i < a.size(); i++)
    if (tolower((unsigned char)a[i]) != tolower((unsigned char)b[i]))
      return false;
  return true;
}

bool startsWithNoCase(const std::string &s, const std::string &prefix) {
  return s.size() >= prefix.size() && equalsNoCase(s.substr(0, prefix.size()), prefix);
}

bool endsWithNoCase(const std::string &s, const std::string &suffix) {
  return s.size() >= suffix.size() && equalsNoCase(s.substr(s.size() - suffix.size()), suffix);
}

int toInt(const std::string &s, int def) {
  const std::string t = trimmed(s);
  if (t.empty())
    return def;
  char *end = nullptr;
  const long v = strtol(t.c_str(), &end, 10);
  return end == t.c_str() ? def : (int)v;
}

void TextDoc::parse(const std::string &text) {
  lines_.clear();
  crlf_ = text.find("\r\n") != std::string::npos || text.empty();
  std::string section;
  size_t pos = 0;
  while (pos < text.size()) {
    size_t nl = text.find('\n', pos);
    const bool last = nl == std::string::npos;
    std::string l = text.substr(pos, last ? std::string::npos : nl - pos);
    pos = last ? text.size() : nl + 1;
    if (!l.empty() && l.back() == '\r')
      l.pop_back();
    Line line;
    line.text = l;
    const std::string t = trimmed(l);
    if (t.size() >= 2 && t.front() == '[' && t.back() == ']') {
      section = t.substr(1, t.size() - 2);
    } else if (!t.empty() && t[0] != ';' && t[0] != '#' && t.find('=') != std::string::npos) {
      const size_t eq = t.find('=');
      line.key = trimmed(t.substr(0, eq));
      line.value = trimmed(t.substr(eq + 1));
    }
    line.section = section;
    lines_.push_back(line);
  }
}

std::string TextDoc::toString() const {
  const char *nl = crlf_ ? "\r\n" : "\n";
  std::string out;
  for (const Line &l : lines_) {
    out += (l.key.empty() || !l.dirty) ? l.text : l.key + "=" + l.value;
    out += nl;
  }
  return out;
}

std::vector<uint8_t> TextDoc::toBytes() const {
  const std::string s = toString();
  return std::vector<uint8_t>(s.begin(), s.end());
}

int TextDoc::find(const std::string &section, const std::string &key) const {
  for (size_t i = 0; i < lines_.size(); ++i)
    if (lines_[i].section == section && lines_[i].key == key)
      return (int)i;
  return -1;
}

bool TextDoc::has(const std::string &section, const std::string &key) const { return find(section, key) >= 0; }

std::string TextDoc::get(const std::string &section, const std::string &key, const std::string &def) const {
  const int i = find(section, key);
  return i < 0 ? def : lines_[i].value;
}

int TextDoc::getInt(const std::string &section, const std::string &key, int def) const {
  const int i = find(section, key);
  if (i < 0)
    return def;
  const std::string &v = lines_[i].value;
  return toInt(v.substr(0, v.find(',')), def);
}

std::vector<int> TextDoc::getInts(const std::string &section, const std::string &key) const {
  std::vector<int> out;
  const int i = find(section, key);
  if (i < 0)
    return out;
  for (const std::string &p : splitString(lines_[i].value, ','))
    out.push_back(toInt(p));
  return out;
}

void TextDoc::set(const std::string &section, const std::string &key, const std::string &value) {
  const int i = find(section, key);
  if (i >= 0) {
    if (lines_[i].value != value) {
      lines_[i].value = value;
      lines_[i].dirty = true;
    }
    return;
  }
  // append after the last line of the section (before trailing blank lines)
  int last = -1, header = -1;
  for (size_t j = 0; j < lines_.size(); ++j) {
    if (lines_[j].section != section)
      continue;
    if (header < 0)
      header = (int)j;
    if (!trimmed(lines_[j].text).empty() || !lines_[j].key.empty())
      last = (int)j;
  }
  Line line;
  line.section = section;
  line.key = key;
  line.value = value;
  line.dirty = true;
  if (header < 0) {
    if (!lines_.empty() && !trimmed(lines_.back().text).empty())
      lines_.push_back(Line{std::string(), lines_.back().section, {}, {}});
    lines_.push_back(Line{"[" + section + "]", section, {}, {}});
    lines_.push_back(line);
    return;
  }
  lines_.insert(lines_.begin() + last + 1, line);
}

void TextDoc::setInt(const std::string &section, const std::string &key, int value) {
  set(section, key, std::to_string(value));
}

void TextDoc::remove(const std::string &section, const std::string &key) {
  const int i = find(section, key);
  if (i >= 0)
    lines_.erase(lines_.begin() + i);
}

std::vector<std::string> TextDoc::sections() const {
  std::vector<std::string> out;
  for (const Line &l : lines_) {
    if (l.section.empty())
      continue;
    bool seen = false;
    for (const std::string &s : out)
      seen |= s == l.section;
    if (!seen)
      out.push_back(l.section);
  }
  return out;
}

std::vector<std::string> TextDoc::keys(const std::string &section) const {
  std::vector<std::string> out;
  for (const Line &l : lines_)
    if (l.section == section && !l.key.empty())
      out.push_back(l.key);
  return out;
}

std::string toAnsi(const std::string &utf8) {
  std::string out;
  for (size_t i = 0; i < utf8.size();)
    out += (char)ui::toWindows1252(ui::decodeUtf8(utf8, i));
  return out;
}

static uint32_t lowerCase(uint32_t c) { return (c >= 'A' && c <= 'Z') || (c >= 0xC0 && c <= 0xDE && c != 0xD7) ? c + 32 : c; }

// lstrcmpi: "word sort", hyphens and apostrophes only count between otherwise equal texts
int wordCompare(const std::string &a, const std::string &b) {
  auto key = [](const std::string &s, bool strip) {
    std::u32string out;
    for (size_t i = 0; i < s.size();)
      if (const uint32_t c = ui::decodeUtf8(s, i); !strip || (c != '-' && c != '\''))
        out += (char32_t)lowerCase(c);
    return out;
  };
  const int r = key(a, true).compare(key(b, true));
  return r ? r : key(a, false).compare(key(b, false));
}
