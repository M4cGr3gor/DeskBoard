#pragma once
// Lector/escritor JSON mínimo: objetos, arrays, strings, enteros, booleanos y null.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

struct JsonValue {
  enum class Kind { Null, Bool, Number, String, Array, Object };
  Kind kind = Kind::Null;
  bool boolean = false;
  int64_t number = 0;
  std::wstring string;
  std::vector<JsonValue> array;
  std::vector<std::pair<std::wstring, JsonValue>> object;

  const JsonValue* get(std::wstring_view key) const;  // nullptr si no es objeto o no está
};

std::optional<JsonValue> parseJson(std::string_view utf8);
void appendJsonString(std::wstring& out, std::wstring_view s);  // con comillas y escapes

std::string toUtf8(std::wstring_view s);
std::wstring fromUtf8(std::string_view s);
