#include "Json.h"
#include "Image.h"

#include <stdlib.h>

namespace ui {

namespace {
const Json null_json;
const std::string empty_string;
const std::vector<Json> empty_array;
const std::map<std::string, Json, std::less<>> empty_object;
} // namespace

struct Json::Parser {
  std::string_view s;
  size_t i = 0;
  std::string error;
  int depth = 0;

  void ws() {
    while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r'))
      i++;
  }
  bool fail(const char *what) {
    if (error.empty())
      error = std::string(what) + " at offset " + std::to_string(i);
    return false;
  }
  bool literal(const char *word) {
    const std::string_view w(word);
    if (s.substr(i, w.size()) != w)
      return fail("invalid literal");
    i += w.size();
    return true;
  }
  static void append(std::string &out, unsigned cp) {
    if (cp < 0x80)
      out += (char)cp;
    else if (cp < 0x800)
      out += (char)(0xC0 | cp >> 6), out += (char)(0x80 | (cp & 0x3F));
    else if (cp < 0x10000)
      out += (char)(0xE0 | cp >> 12), out += (char)(0x80 | (cp >> 6 & 0x3F)), out += (char)(0x80 | (cp & 0x3F));
    else
      out += (char)(0xF0 | cp >> 18), out += (char)(0x80 | (cp >> 12 & 0x3F)), out += (char)(0x80 | (cp >> 6 & 0x3F)),
          out += (char)(0x80 | (cp & 0x3F));
  }
  bool hex4(unsigned &v) {
    if (i + 4 > s.size())
      return fail("short \\u escape");
    v = 0;
    for (int k = 0; k < 4; k++) {
      const char c = s[i++];
      v <<= 4;
      if (c >= '0' && c <= '9')
        v |= c - '0';
      else if (c >= 'a' && c <= 'f')
        v |= c - 'a' + 10;
      else if (c >= 'A' && c <= 'F')
        v |= c - 'A' + 10;
      else
        return fail("invalid \\u escape");
    }
    return true;
  }
  bool string(std::string &out) {
    i++; // "
    while (i < s.size()) {
      const char c = s[i++];
      if (c == '"')
        return true;
      if (c != '\\') {
        out += c;
        continue;
      }
      if (i >= s.size())
        break;
      const char e = s[i++];
      switch (e) {
      case '"': out += '"'; break;
      case '\\': out += '\\'; break;
      case '/': out += '/'; break;
      case 'b': out += '\b'; break;
      case 'f': out += '\f'; break;
      case 'n': out += '\n'; break;
      case 'r': out += '\r'; break;
      case 't': out += '\t'; break;
      case 'u': {
        unsigned cp = 0;
        if (!hex4(cp))
          return false;
        if (cp >= 0xD800 && cp < 0xDC00 && i + 1 < s.size() && s[i] == '\\' && s[i + 1] == 'u') {
          i += 2;
          unsigned lo = 0;
          if (!hex4(lo))
            return false;
          if (lo >= 0xDC00 && lo < 0xE000)
            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
        }
        append(out, cp);
        break;
      }
      default: return fail("invalid escape");
      }
    }
    return fail("unterminated string");
  }
  bool value(Json &v) {
    if (++depth > 200)
      return fail("nested too deeply");
    ws();
    if (i >= s.size())
      return fail("unexpected end");
    bool ok = true;
    const char c = s[i];
    if (c == '{') {
      v.type_ = Object;
      v.object_ = std::make_shared<std::map<std::string, Json, std::less<>>>();
      i++;
      ws();
      if (i < s.size() && s[i] == '}')
        i++;
      else
        for (;;) {
          ws();
          if (i >= s.size() || s[i] != '"') {
            ok = fail("expected key");
            break;
          }
          std::string key;
          if (!(ok = string(key)))
            break;
          ws();
          if (i >= s.size() || s[i] != ':') {
            ok = fail("expected ':'");
            break;
          }
          i++;
          Json member;
          if (!(ok = value(member)))
            break;
          (*v.object_)[std::move(key)] = std::move(member);
          ws();
          if (i < s.size() && s[i] == ',') {
            i++;
            continue;
          }
          if (i < s.size() && s[i] == '}') {
            i++;
            break;
          }
          ok = fail("expected ',' or '}'");
          break;
        }
    } else if (c == '[') {
      v.type_ = Array;
      v.array_ = std::make_shared<std::vector<Json>>();
      i++;
      ws();
      if (i < s.size() && s[i] == ']')
        i++;
      else
        for (;;) {
          Json item;
          if (!(ok = value(item)))
            break;
          v.array_->push_back(std::move(item));
          ws();
          if (i < s.size() && s[i] == ',') {
            i++;
            continue;
          }
          if (i < s.size() && s[i] == ']') {
            i++;
            break;
          }
          ok = fail("expected ',' or ']'");
          break;
        }
    } else if (c == '"') {
      v.type_ = String;
      ok = string(v.string_);
    } else if (c == 't') {
      v.type_ = Bool, v.bool_ = true;
      ok = literal("true");
    } else if (c == 'f') {
      v.type_ = Bool;
      ok = literal("false");
    } else if (c == 'n') {
      ok = literal("null");
    } else {
      const std::string num(s.substr(i, std::min<size_t>(64, s.size() - i)));
      char *end = nullptr;
      v.number_ = strtod(num.c_str(), &end);
      if (end == num.c_str())
        ok = fail("unexpected character");
      else {
        v.type_ = Number;
        i += end - num.c_str();
      }
    }
    depth--;
    return ok;
  }
};

Json Json::parse(std::string_view text, std::string *error) {
  Parser p;
  p.s = text;
  Json v;
  if (p.value(v)) {
    p.ws();
    if (p.i == text.size()) {
      if (error)
        error->clear();
      return v;
    }
    p.fail("trailing characters");
  }
  if (error)
    *error = p.error;
  return {};
}

Json Json::load(const std::string &path, std::string *error) {
  const std::vector<uint8_t> data = readFile(path);
  if (data.empty()) {
    if (error)
      *error = "cannot read " + path;
    return {};
  }
  return parse(std::string_view((const char *)data.data(), data.size()), error);
}

const std::string &Json::toString() const { return type_ == String ? string_ : empty_string; }

const Json &Json::operator[](size_t i) const { return type_ == Array && i < array_->size() ? (*array_)[i] : null_json; }

const std::vector<Json> &Json::items() const { return type_ == Array ? *array_ : empty_array; }

const Json &Json::operator[](std::string_view key) const {
  if (type_ != Object)
    return null_json;
  auto it = object_->find(key);
  return it == object_->end() ? null_json : it->second;
}

bool Json::contains(std::string_view key) const { return type_ == Object && object_->find(key) != object_->end(); }

const std::map<std::string, Json, std::less<>> &Json::members() const { return type_ == Object ? *object_ : empty_object; }

} // namespace ui
