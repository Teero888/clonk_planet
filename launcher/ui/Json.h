/* A small JSON reader for the launcher's data files (dialog templates, strings, menus). */

#pragma once

#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ui {

class Json {
public:
  enum Type { Null, Bool, Number, String, Array, Object };

  Json() = default;
  static Json parse(std::string_view text, std::string *error = nullptr);
  static Json load(const std::string &path, std::string *error = nullptr);

  Type type() const { return type_; }
  bool isNull() const { return type_ == Null; }
  bool isObject() const { return type_ == Object; }
  bool isArray() const { return type_ == Array; }
  bool isString() const { return type_ == String; }
  bool isNumber() const { return type_ == Number; }

  bool toBool(bool def = false) const { return type_ == Bool ? bool_ : type_ == Number ? number_ != 0 : def; }
  double toNumber(double def = 0) const { return type_ == Number ? number_ : def; }
  int toInt(int def = 0) const { return type_ == Number ? (int)(long long)number_ : def; }
  long long toInt64(long long def = 0) const { return type_ == Number ? (long long)number_ : def; }
  const std::string &toString() const;
  std::string toString(const std::string &def) const { return type_ == String ? string_ : def; }

  // Array
  size_t size() const { return type_ == Array ? array_->size() : type_ == Object ? object_->size() : 0; }
  const Json &operator[](size_t i) const;
  const std::vector<Json> &items() const;
  // Object (a missing key gives null)
  const Json &operator[](std::string_view key) const;
  const Json &operator[](const char *key) const { return (*this)[std::string_view(key)]; }
  bool contains(std::string_view key) const;
  const std::map<std::string, Json, std::less<>> &members() const;

private:
  struct Parser;
  Type type_ = Null;
  bool bool_ = false;
  double number_ = 0;
  std::string string_;
  std::shared_ptr<std::vector<Json>> array_;
  std::shared_ptr<std::map<std::string, Json, std::less<>>> object_;
};

} // namespace ui
