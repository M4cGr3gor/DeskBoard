#include "model/Mime.h"

#include <cctype>
#include <cstdint>
#include <vector>

namespace {

constexpr int kMaxDepth = 8;  // multipart anidados: un correo malicioso no agota la pila

std::string lower(std::string_view s) {
  std::string out(s);
  for (auto& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

std::string_view trim(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n'))
    s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n'))
    s.remove_suffix(1);
  return s;
}

struct Part {
  std::string type;  // "text/calendar", en minúsculas
  std::string boundary, charset, name, encoding;
  std::string_view body;
};

// Parámetro de una cabecera: boundary="x"; charset=utf-8; filename="a.ics"
std::string headerParam(std::string_view value, std::string_view key) {
  const std::string low = lower(value);
  size_t pos = 0;
  while ((pos = low.find(key, pos)) != std::string::npos) {
    const bool startOk = pos == 0 || low[pos - 1] == ';' || low[pos - 1] == ' ' || low[pos - 1] == '\t';
    size_t i = pos + key.size();
    while (i < low.size() && (low[i] == ' ' || low[i] == '\t')) ++i;
    if (startOk && i < low.size() && low[i] == '=') {
      ++i;
      while (i < value.size() && (value[i] == ' ' || value[i] == '\t')) ++i;
      if (i < value.size() && value[i] == '"') {
        const size_t end = value.find('"', i + 1);
        return std::string(value.substr(i + 1, end == std::string_view::npos ? std::string_view::npos : end - i - 1));
      }
      size_t end = i;
      while (end < value.size() && value[end] != ';' && value[end] != ' ' && value[end] != '\t' && value[end] != '\r')
        ++end;
      return std::string(value.substr(i, end - i));
    }
    pos += key.size();
  }
  return {};
}

// Separa cabeceras (desplegadas) y cuerpo.
Part parsePart(std::string_view raw) {
  Part p;
  size_t bodyStart = std::string_view::npos, headerEnd = 0;
  for (size_t i = 0; i < raw.size(); ++i) {
    if (raw[i] != '\n') continue;
    const size_t next = i + 1;
    if (next < raw.size() && raw[next] == '\n') {
      headerEnd = i;
      bodyStart = next + 1;
      break;
    }
    if (next + 1 < raw.size() && raw[next] == '\r' && raw[next + 1] == '\n') {
      headerEnd = i;
      bodyStart = next + 2;
      break;
    }
  }
  if (bodyStart == std::string_view::npos) {
    headerEnd = raw.size();
    bodyStart = raw.size();
  }
  p.body = raw.substr(bodyStart);
  // Cabeceras desplegadas: una línea que empieza por espacio o tabulador continúa la anterior.
  std::vector<std::string> headers;
  size_t pos = 0;
  const std::string_view head = raw.substr(0, headerEnd);
  while (pos < head.size()) {
    size_t end = head.find('\n', pos);
    if (end == std::string_view::npos) end = head.size();
    std::string_view line = head.substr(pos, end - pos);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (!line.empty() && (line[0] == ' ' || line[0] == '\t') && !headers.empty())
      headers.back().append(" ").append(trim(line));
    else if (!line.empty())
      headers.emplace_back(line);
    pos = end + 1;
  }
  std::string contentType, disposition;
  for (const std::string& h : headers) {
    const size_t colon = h.find(':');
    if (colon == std::string::npos) continue;
    const std::string name = lower(trim(std::string_view(h).substr(0, colon)));
    const std::string_view value = trim(std::string_view(h).substr(colon + 1));
    if (name == "content-type") contentType = value;
    else if (name == "content-transfer-encoding") p.encoding = lower(value);
    else if (name == "content-disposition") disposition = value;
  }
  const size_t semi = contentType.find(';');
  p.type = lower(trim(std::string_view(contentType).substr(0, semi)));
  p.boundary = headerParam(contentType, "boundary");
  p.charset = lower(headerParam(contentType, "charset"));
  p.name = headerParam(disposition, "filename");
  if (p.name.empty()) p.name = headerParam(contentType, "name");
  return p;
}

// Trozos entre las líneas "--boundary" (sin el preámbulo ni el epílogo).
std::vector<std::string_view> splitMultipart(std::string_view body, const std::string& boundary) {
  std::vector<std::string_view> parts;
  const std::string delim = "--" + boundary;
  size_t pos = 0;
  std::optional<size_t> partStart;
  while (pos <= body.size()) {
    size_t end = body.find('\n', pos);
    if (end == std::string_view::npos) end = body.size();
    std::string_view line = body.substr(pos, end - pos);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    const std::string_view t = trim(line);
    if (t == delim || t == delim + "--") {
      if (partStart) parts.push_back(body.substr(*partStart, pos - *partStart));
      if (t != delim) return parts;  // cierre "--boundary--"
      partStart = end + 1 <= body.size() ? end + 1 : body.size();
    }
    pos = end + 1;
  }
  if (partStart && *partStart < body.size()) parts.push_back(body.substr(*partStart));  // sin cierre
  return parts;
}

std::string decodeBase64(std::string_view s) {
  auto val = [](char c) -> int {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
  };
  std::string out;
  uint32_t acc = 0;
  int bits = 0;
  for (char c : s) {
    const int v = val(c);
    if (v < 0) continue;  // saltos de línea, '=' y basura
    acc = (acc << 6) | static_cast<uint32_t>(v);
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out += static_cast<char>((acc >> bits) & 0xFF);
    }
  }
  return out;
}

std::string decodeQuotedPrintable(std::string_view s) {
  auto hex = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
  };
  std::string out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (s[i] != '=') {
      out += s[i];
      continue;
    }
    if (i + 1 < s.size() && s[i + 1] == '\n') {  // salto suave "=\n"
      ++i;
    } else if (i + 2 < s.size() && s[i + 1] == '\r' && s[i + 2] == '\n') {  // "=\r\n"
      i += 2;
    } else if (i + 2 < s.size() && hex(s[i + 1]) >= 0 && hex(s[i + 2]) >= 0) {
      out += static_cast<char>(hex(s[i + 1]) * 16 + hex(s[i + 2]));
      i += 2;
    } else {
      out += '=';
    }
  }
  return out;
}

void appendUtf8(std::string& out, uint32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

// windows-1252 (e iso-8859-1, que coincide fuera de 0x80–0x9F) -> UTF-8.
std::string latinToUtf8(std::string_view s) {
  static constexpr uint16_t k80[32] = {0x20AC, 0x81,   0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                                       0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8D,   0x017D, 0x8F,
                                       0x90,   0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                       0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D,   0x017E, 0x0178};
  std::string out;
  for (char ch : s) {
    const auto c = static_cast<unsigned char>(ch);
    appendUtf8(out, c >= 0x80 && c < 0xA0 ? k80[c - 0x80] : c);
  }
  return out;
}

std::string decodeBody(const Part& p) {
  std::string data = p.encoding == "base64"             ? decodeBase64(p.body)
                     : p.encoding == "quoted-printable" ? decodeQuotedPrintable(p.body)
                                                        : std::string(p.body);
  if (p.charset == "windows-1252" || p.charset == "iso-8859-1" || p.charset == "iso-8859-15" ||
      p.charset == "latin1" || p.charset == "cp1252")
    data = latinToUtf8(data);
  return data;
}

bool endsWithIcs(const std::string& name) {
  const std::string n = lower(name);
  return n.size() > 4 && n.compare(n.size() - 4, 4, ".ics") == 0;
}

// Recorre el árbol MIME. calendar: la primera parte text/calendar; attachment: el primer adjunto .ics.
void walk(std::string_view raw, int depth, std::optional<std::string>& calendar,
          std::optional<std::string>& attachment) {
  if (depth > kMaxDepth || calendar) return;
  const Part p = parsePart(raw);
  if (p.type.rfind("multipart/", 0) == 0 && !p.boundary.empty()) {
    for (std::string_view sub : splitMultipart(p.body, p.boundary)) walk(sub, depth + 1, calendar, attachment);
    return;
  }
  const bool isCalendar = p.type == "text/calendar" || p.type == "application/ics";
  if (!isCalendar && !(endsWithIcs(p.name) && !attachment)) return;
  std::string data = decodeBody(p);
  const size_t begin = data.find("BEGIN:VCALENDAR");
  if (begin == std::string::npos) return;
  data.erase(0, begin);
  if (isCalendar) calendar = std::move(data);
  else attachment = std::move(data);
}

}  // namespace

std::optional<std::string> extractCalendarFromEmail(std::string_view eml) {
  std::optional<std::string> calendar, attachment;
  walk(eml, 0, calendar, attachment);
  return calendar ? calendar : attachment;
}
