#include "model/Json.h"

#include <windows.h>

#include <cmath>
#include <cstdlib>

namespace {

class Parser {
 public:
  explicit Parser(std::string_view s) : s_(s) {}

  std::optional<JsonValue> parseDocument() {
    auto v = value(0);
    skipWs();
    if (!v || pos_ != s_.size()) return std::nullopt;
    return v;
  }

 private:
  static constexpr int kMaxDepth = 64;
  std::string_view s_;
  size_t pos_ = 0;

  void skipWs() {
    while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\n' || s_[pos_] == '\r')) ++pos_;
  }
  bool consume(char c) {
    skipWs();
    if (pos_ < s_.size() && s_[pos_] == c) { ++pos_; return true; }
    return false;
  }
  bool literal(std::string_view word) {
    if (s_.substr(pos_, word.size()) != word) return false;
    pos_ += word.size();
    return true;
  }

  std::optional<JsonValue> value(int depth) {
    if (depth > kMaxDepth) return std::nullopt;
    skipWs();
    if (pos_ >= s_.size()) return std::nullopt;
    JsonValue v;
    const char c = s_[pos_];
    if (c == '{') return object(depth);
    if (c == '[') return array(depth);
    if (c == '"') {
      auto str = string();
      if (!str) return std::nullopt;
      v.kind = JsonValue::Kind::String;
      v.string = std::move(*str);
      return v;
    }
    if (literal("true")) { v.kind = JsonValue::Kind::Bool; v.boolean = true; return v; }
    if (literal("false")) { v.kind = JsonValue::Kind::Bool; return v; }
    if (literal("null")) return v;
    return number();
  }

  // Enteros, y también decimales/exponentes (un archivo editado a mano con "10.0" no debe darse por corrupto):
  // se redondean al entero más cercano.
  std::optional<JsonValue> number() {
    const size_t start = pos_;
    auto digits = [&] {
      size_t n = 0;
      while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') { ++pos_; ++n; }
      return n;
    };
    if (pos_ < s_.size() && s_[pos_] == '-') ++pos_;
    if (!digits()) return std::nullopt;
    if (pos_ < s_.size() && s_[pos_] == '.') {
      ++pos_;
      if (!digits()) return std::nullopt;
    }
    if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
      ++pos_;
      if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
      if (!digits()) return std::nullopt;
    }
    const std::string text(s_.substr(start, pos_ - start));
    const double d = std::strtod(text.c_str(), nullptr);
    if (!(d > -9e15 && d < 9e15)) return std::nullopt;
    JsonValue v;
    v.kind = JsonValue::Kind::Number;
    v.number = std::llround(d);
    return v;
  }

  static int hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  }

  std::optional<std::wstring> string() {
    ++pos_;  // comilla de apertura
    std::wstring out;
    size_t runStart = pos_;
    auto flush = [&] { out += fromUtf8(s_.substr(runStart, pos_ - runStart)); };
    while (pos_ < s_.size()) {
      const char c = s_[pos_];
      if (c == '"') {
        flush();
        ++pos_;
        return out;
      }
      if (static_cast<unsigned char>(c) < 0x20) return std::nullopt;
      if (c != '\\') { ++pos_; continue; }
      flush();
      if (++pos_ >= s_.size()) return std::nullopt;
      switch (s_[pos_]) {
        case '"': out += L'"'; break;
        case '\\': out += L'\\'; break;
        case '/': out += L'/'; break;
        case 'b': out += L'\b'; break;
        case 'f': out += L'\f'; break;
        case 'n': out += L'\n'; break;
        case 'r': out += L'\r'; break;
        case 't': out += L'\t'; break;
        case 'u': {
          if (pos_ + 4 >= s_.size()) return std::nullopt;
          int code = 0;
          for (int i = 1; i <= 4; ++i) {
            const int h = hex(s_[pos_ + i]);
            if (h < 0) return std::nullopt;
            code = code * 16 + h;
          }
          out += static_cast<wchar_t>(code);
          pos_ += 4;
          break;
        }
        default: return std::nullopt;
      }
      ++pos_;
      runStart = pos_;
    }
    return std::nullopt;
  }

  std::optional<JsonValue> array(int depth) {
    ++pos_;
    JsonValue v;
    v.kind = JsonValue::Kind::Array;
    if (consume(']')) return v;
    do {
      auto item = value(depth + 1);
      if (!item) return std::nullopt;
      v.array.push_back(std::move(*item));
    } while (consume(','));
    if (!consume(']')) return std::nullopt;
    return v;
  }

  std::optional<JsonValue> object(int depth) {
    ++pos_;
    JsonValue v;
    v.kind = JsonValue::Kind::Object;
    if (consume('}')) return v;
    do {
      skipWs();
      if (pos_ >= s_.size() || s_[pos_] != '"') return std::nullopt;
      auto key = string();
      if (!key || !consume(':')) return std::nullopt;
      auto item = value(depth + 1);
      if (!item) return std::nullopt;
      v.object.emplace_back(std::move(*key), std::move(*item));
    } while (consume(','));
    if (!consume('}')) return std::nullopt;
    return v;
  }
};

}  // namespace

const JsonValue* JsonValue::get(std::wstring_view key) const {
  if (kind != Kind::Object) return nullptr;
  for (auto& [k, v] : object)
    if (k == key) return &v;
  return nullptr;
}

std::optional<JsonValue> parseJson(std::string_view utf8) {
  if (utf8.size() >= 3 && utf8.substr(0, 3) == "\xEF\xBB\xBF") utf8.remove_prefix(3);
  return Parser(utf8).parseDocument();
}

void appendJsonString(std::wstring& out, std::wstring_view s) {
  static const wchar_t* kHex = L"0123456789abcdef";
  out += L'"';
  for (wchar_t c : s) {
    switch (c) {
      case L'"': out += L"\\\""; break;
      case L'\\': out += L"\\\\"; break;
      case L'\n': out += L"\\n"; break;
      case L'\r': out += L"\\r"; break;
      case L'\t': out += L"\\t"; break;
      default:
        if (c < 0x20) {
          out += L"\\u00";
          out += kHex[(c >> 4) & 0xF];
          out += kHex[c & 0xF];
        } else {
          out += c;
        }
    }
  }
  out += L'"';
}

std::string toUtf8(std::wstring_view s) {
  if (s.empty()) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0, nullptr, nullptr);
  std::string out(static_cast<size_t>(n), '\0');
  WideCharToMultiByte(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n, nullptr, nullptr);
  return out;
}

std::wstring fromUtf8(std::string_view s) {
  if (s.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
  std::wstring out(static_cast<size_t>(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
  return out;
}
