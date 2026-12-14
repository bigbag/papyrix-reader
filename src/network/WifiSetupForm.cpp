#include "WifiSetupForm.h"

#include <Utf8.h>

#include <cstdio>
#include <cstring>
#include <string_view>

namespace papyrix::wifi_setup {

const char* formStart() {
  return "<!doctype html><html><head><meta charset=utf-8><meta name=viewport "
         "content='width=device-width,initial-scale=1'><title>Wi-Fi setup</title>"
         "<style>*{box-sizing:border-box}body{margin:0;padding:24px 16px;background:#000;color:#fff;"
         "font:17px -apple-system,BlinkMacSystemFont,'Segoe UI',sans-serif}main{max-width:26em;margin:auto}"
         "h1{color:#29ff42;font-size:1.5em}.card{background:#212121;border-radius:16px;padding:8px 16px 16px}"
         "label{display:block;color:#ccc;margin:16px 0 6px}select,input[name]{width:100%;padding:12px;"
         "border:1px solid #666;border-radius:24px;background:#000;color:#fff;font-size:1em}"
         "input[type=checkbox]{margin-right:8px;accent-color:#ffa600}button{width:100%;margin-top:20px;"
         "padding:12px;border:0;border-radius:24px;background:#ffa600;color:#000;font-size:1em;font-weight:600}"
         "</style></head><body><main><h1>Wi-Fi setup</h1><div class=card>"
         "<form method=post action='http://192.168.4.1/save' enctype=text/plain><label for=s>Network</label>"
         "<select id=s name=s><option value=\"\">Select a network</option>";
}

size_t formatNetwork(char* out, size_t capacity, int index, const char* ssid, bool secured) {
  const int prefix = snprintf(out, capacity, "<option value=\"%d\">[%s] \"", index, secured ? "Secured" : "Open");
  if (prefix < 0 || static_cast<size_t>(prefix) >= capacity) return 0;
  size_t used = static_cast<size_t>(prefix);
  const auto* next = reinterpret_cast<const unsigned char*>(ssid);
  while (*next) {
    const auto* start = next;
    const auto cp = utf8NextCodepoint(&next);
    if (cp < 0x20 || (cp >= 0x7f && cp <= 0xa0) || cp == UTF8_REPLACEMENT_CODEPOINT || (cp >= 0x2000 && cp <= 0x200f) ||
        (cp >= 0x2028 && cp <= 0x202f) || cp == 0xfeff) {
      constexpr char hex[] = "0123456789ABCDEF";
      while (start < next) {
        if (capacity - used <= 4) return 0;
        out[used++] = '\\';
        out[used++] = 'x';
        out[used++] = hex[*start >> 4];
        out[used++] = hex[*start & 15];
        ++start;
      }
      continue;
    }
    std::string_view escaped;
    switch (cp) {
      case '\\':
        escaped = "\\\\";
        break;
      case ' ':
        escaped = "&nbsp;";
        break;
      case '&':
        escaped = "&amp;";
        break;
      case '<':
        escaped = "&lt;";
        break;
      case '>':
        escaped = "&gt;";
        break;
      case '"':
        escaped = "&quot;";
        break;
      case '\'':
        escaped = "&#39;";
        break;
      default:
        escaped = {reinterpret_cast<const char*>(start), static_cast<size_t>(next - start)};
        break;
    }
    if (escaped.size() >= capacity - used) return 0;
    memcpy(out + used, escaped.data(), escaped.size());
    used += escaped.size();
  }
  static constexpr char end[] = "\"</option>";
  if (sizeof(end) > capacity - used) return 0;
  memcpy(out + used, end, sizeof(end));
  return used + sizeof(end) - 1;
}

size_t formatFormEnd(char* out, size_t capacity, const char* token) {
  const int size = snprintf(out, capacity,
                            "</select><label for=o>Other network name</label><input id=o name=o maxlength=32>"
                            "<label for=p>Password</label><input id=p name=p type=password maxlength=64>"
                            "<label><input type=checkbox onchange=\"this.form.p.type=this.checked?'text':'password'\">"
                            "Show password</label><input type=hidden name=t value='%s'"
                            "><button type=submit>Connect</button></form></div></main></body></html>",
                            token);
  return size < 0 || static_cast<size_t>(size) >= capacity ? 0 : static_cast<size_t>(size);
}

bool parseForm(const char* body, size_t length, const char* token, const NetworkOption* networks, size_t count,
               char* ssid, char* password) {
  if (!body || !token || !*token || !ssid || !password || length > 256) return false;
  std::string_view selected, other, pass, submittedToken;
  size_t pos = 0;
  while (pos < length) {
    if (pos + 3 > length || body[pos + 1] != '=') return false;
    std::string_view* field;
    switch (body[pos]) {
      case 's':
        field = &selected;
        break;
      case 'o':
        field = &other;
        break;
      case 'p':
        field = &pass;
        break;
      case 't':
        field = &submittedToken;
        break;
      default:
        return false;
    }
    if (field->data()) return false;
    pos += 2;
    size_t start = pos;
    while (pos < length && body[pos] != '\r') {
      unsigned char c = body[pos++];
      if (c < 0x20 || c == 0x7f) return false;
    }
    if (pos + 1 >= length || body[pos + 1] != '\n') return false;
    const size_t size = pos - start;
    if (size > (field == &pass ? 64u : 32u)) return false;
    *field = std::string_view(body + start, size);
    pos += 2;
  }
  if (submittedToken != token || !selected.data() || !other.data() || !pass.data() ||
      (selected.empty() && other.empty()) || (!pass.empty() && pass.size() < 8))
    return false;
  if (pass.size() == 64) {
    for (unsigned char c : pass) {
      if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
  }
  size_t index = 0;
  if (other.empty()) {
    for (char c : selected) {
      if (c < '0' || c > '9') return false;
      index = index * 10 + (c - '0');
      if (index >= count) return false;
    }
  } else {
    while (index < count && networks[index].ssid != other) ++index;
  }
  if (index < count && networks[index].secured == pass.empty()) return false;
  const std::string_view chosen = other.empty() ? std::string_view(networks[index].ssid) : other;
  memcpy(ssid, chosen.data(), chosen.size());
  ssid[chosen.size()] = '\0';
  memcpy(password, pass.data(), pass.size());
  password[pass.size()] = '\0';
  return true;
}

}  // namespace papyrix::wifi_setup
