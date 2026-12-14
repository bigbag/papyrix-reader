#include "network/WifiSetupDns.h"
#include "network/WifiSetupForm.h"
#include "test_utils.h"

#include <string>

int main() {
  TestUtils::TestRunner runner("WifiSetupForm");
  using namespace papyrix::wifi_setup;
  char ssid[33] = {}, password[65] = {};
  const NetworkOption networks[] = {{"Home", true}, {"Caf\xe9", false}};
  constexpr const char* token = "0123456789abcdef0123456789abcdef";
  auto submit = [&](const std::string& body) {
    return parseForm(body.data(), body.size(), token, networks, 2, ssid, password);
  };
  auto valid = [&](const std::string& fields) { return submit(fields + "t=" + token + "\r\n"); };
  runner.expectFalse(submit("s=1\r\no=\r\np=\r\n"), "missing session token rejected");
  runner.expectFalse(submit("s=1\r\no=\r\np=\r\nt=0123456789abcdef0123456789abcdee\r\n"),
                     "a token from a different session is rejected");
  runner.expectFalse(valid("s=1\r\no=\r\np=\r\nt=wrong\r\n"), "duplicate token rejected");
  runner.expectFalse(valid("s=0\r\no=\r\np=\r\n"), "secured scan result requires a password");
  runner.expectTrue(valid("s=0\r\no=\r\np=12345678\r\n"), "secured scan result accepts a password");
  runner.expectFalse(valid("s=\r\no=Home\r\np=\r\n"), "typing a scanned secured SSID still requires a password");
  runner.expectTrue(valid("s=0\r\no=Guest\r\np=\r\n"), "manual open network overrides the selected network");
  runner.expectTrue(valid("s=1\r\no=\r\np=\r\n"), "open network accepted");
  runner.expectEqual("Caf\xe9", std::string(ssid), "selected network keeps its original bytes");
  runner.expectFalse(valid("s=1\r\no=\r\np=12345678\r\n"), "open selection rejects a stale password");
  runner.expectFalse(valid("s=0\r\no=Caf\xe9\r\np=12345678\r\n"), "typed open network rejects a stale password");
  runner.expectTrue(valid("s=0\r\no=Caf\xe9\r\np=\r\n"), "typed open network accepts an empty password");
  runner.expectTrue(valid("s=1\r\no=Guest\r\np=12345678\r\n"), "manual override accepts a password");
  runner.expectTrue(valid("s=1\r\no=Home\r\np=12345678\r\n"), "manual secured network accepts a password");
  runner.expectFalse(valid("s=1\r\no=Home\r\np=\r\n"), "manual secured network requires a password");
  runner.expectFalse(valid("s=2\r\no=\r\np=\r\n"), "unknown scan result rejected");
  runner.expectTrue(valid("s=0\r\no=Hidden=network\r\np=12345678\r\n"), "manual network accepted");
  runner.expectEqual("Hidden=network", std::string(ssid), "manual network takes priority");
  runner.expectFalse(valid("s=\r\no=\r\np=\r\n"), "empty SSID rejected");
  runner.expectFalse(valid("s=0\r\no=\r\np=short\r\n"), "short password rejected");
  runner.expectTrue(valid("s=\r\no=" + std::string(32, 's') + "\r\np=" + std::string(64, 'a') + "\r\n"),
                    "maximum lengths accepted");
  runner.expectTrue(valid("s=0\r\no=\r\np=" + std::string(63, 'z') + "\r\n"), "63-byte passphrase accepted");
  runner.expectTrue(valid("s=0\r\no=\r\np=" + std::string(32, 'A') + std::string(32, '9') + "\r\n"),
                    "mixed-case hexadecimal key accepted");
  runner.expectFalse(valid("s=0\r\no=\r\np=" + std::string(63, 'a') + "g\r\n"),
                     "64-byte non-hex key rejected");
  runner.expectFalse(valid("s=\r\no=Guest\r\np=" + std::string(63, 'a') + "\xc3\r\n"),
                     "64-byte non-ASCII key rejected");
  runner.expectFalse(valid("s=\r\no=" + std::string(33, 's') + "\r\np=\r\n"), "long SSID rejected");
  runner.expectFalse(valid("s=0\r\no=\r\np=" + std::string(65, 'a') + "\r\n"), "long password rejected");
  runner.expectFalse(valid("s=-1\r\no=\r\np=12345678\r\n"), "negative selection rejected");
  runner.expectFalse(valid("s=1x\r\no=\r\np=\r\n"), "partial number rejected");
  runner.expectFalse(valid("s=1\r\no=\r\n"), "missing password field is not a blank password");
  runner.expectFalse(valid("s=1\r\np=\r\n"), "missing network name field rejected");
  runner.expectFalse(valid("o=Guest\r\np=\r\n"), "missing selector rejected");
  runner.expectFalse(valid("s=1\r\no=\r\np=\r\np=12345678\r\n"), "duplicate password rejected");
  runner.expectFalse(valid("s=1\r\no=\r\no=Guest\r\np=\r\n"), "duplicate network name rejected");
  runner.expectFalse(valid("s=\r\no=Guest\troom\r\np=\r\n"), "control character in SSID rejected");
  runner.expectFalse(valid("s=1\r\no=\r\np=1234567" + std::string(1, '\0') + "\r\n"), "embedded NUL rejected");
  const std::string hidden = "s=\r\no= Café +&= \r\np= a=b+&%# \r\nt=" + std::string(token) + "\r\n";
  runner.expectTrue(parseForm(hidden.data(), hidden.size(), token, nullptr, 0, ssid, password) &&
                        std::string(ssid) == " Café +&= " && std::string(password) == " a=b+&%# ",
                    "manual entry without a scan keeps UTF-8, spaces and punctuation");
  runner.expectFalse(submit(hidden.substr(0, hidden.size() - 1)), "truncated last line rejected");
  runner.expectFalse(valid("s=0\r\no=\r\np=\r\n"), "invalid selection does not replace the manual entry");
  runner.expectTrue(std::string(ssid) == " Café +&= " && std::string(password) == " a=b+&%# ",
                    "a rejected form does not partially replace credentials");
  runner.expectFalse(valid("s=1\r\no=\r\np=\r\ns=0\r\n"), "duplicate field rejected");
  runner.expectFalse(valid("s=1\r\no=\r\np=\r\nx=y\r\n"), "unknown field rejected");
  runner.expectFalse(valid("s=1\r\no=\r\np=\r\n" + std::string("\0", 1)), "NUL rejected");
  runner.expectFalse(valid("s=1\no=\np=\n"), "malformed lines rejected");
  char chunk[640];
  std::string html = formStart();
  size_t size = formatNetwork(chunk, sizeof(chunk), 0, "a\"<&'", false);
  html.append(chunk, size);
  size = formatFormEnd(chunk, sizeof(chunk), token);
  html.append(chunk, size);
  runner.expectTrue(html.find("a&quot;&lt;&amp;&#39;") != std::string::npos, "network escaped in HTML");
  runner.expectTrue(html.find("a\"<&'") == std::string::npos, "network cannot inject HTML");
  runner.expectTrue(html.find("action='http://192.168.4.1/save' enctype=text/plain") != std::string::npos &&
                        html.find(std::string("name=t value='") + token + "'") != std::string::npos,
                    "form preserves text/plain action and session token");
  const std::string maxSsid(32, '"');
  const size_t networkSize = formatNetwork(chunk, sizeof(chunk), 123, maxSsid.c_str(), true);
  runner.expectTrue(networkSize > 0 && std::string(chunk).find(std::string(32, '"')) == std::string::npos,
                    "maximum escaped SSID fits and is escaped");
  runner.expectTrue(formatNetwork(chunk, networkSize, 123, maxSsid.c_str(), true) == 0 &&
                        formatNetwork(chunk, networkSize + 1, 123, maxSsid.c_str(), true) == networkSize,
                    "network output checks exact buffer boundary");
  const size_t endSize = formatFormEnd(chunk, sizeof(chunk), token);
  runner.expectTrue(endSize > 0 && formatFormEnd(chunk, endSize, token) == 0 &&
                        formatFormEnd(chunk, endSize + 1, token) == endSize,
                    "form end checks exact buffer boundary");
  formatNetwork(chunk, sizeof(chunk), 0, "Cafe", false);
  const std::string openOption(chunk);
  formatNetwork(chunk, sizeof(chunk), 1, "Cafe", true);
  runner.expectTrue(openOption.find("[Open] \"Cafe\"") != std::string::npos &&
                        std::string(chunk).find("[Secured] \"Cafe\"") != std::string::npos,
                    "open and secured networks have distinct prefixed labels");
  formatNetwork(chunk, sizeof(chunk), 2, " Home  WiFi ", true);
  runner.expectTrue(std::string(chunk).find("\"&nbsp;Home&nbsp;&nbsp;WiFi&nbsp;\"") != std::string::npos,
                    "network labels preserve leading, repeated and trailing spaces");
  formatNetwork(chunk, sizeof(chunk), 0, "Caf\xe9", true);
  runner.expectTrue(std::string(chunk).find("Caf\\xE9") != std::string::npos, "invalid UTF-8 bytes stay identifiable");
  formatNetwork(chunk, sizeof(chunk), 1, "Caf\\xE9", true);
  runner.expectTrue(std::string(chunk).find("Caf\\\\xE9") != std::string::npos, "literal escapes stay distinct");
  formatNetwork(chunk, sizeof(chunk), 2, "Café\xc2\xa0WiFi", true);
  runner.expectTrue(std::string(chunk).find("Café\\xC2\\xA0WiFi") != std::string::npos,
                    "nonbreaking spaces differ from ordinary spaces without changing readable UTF-8");
  formatNetwork(chunk, sizeof(chunk), 3, "a\tb", true);
  runner.expectTrue(std::string(chunk).find("a\\x09b") != std::string::npos, "tabs do not collapse into spaces");
  uint8_t query[512] = {1, 2, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 3, 'w', 'w', 'w', 0, 0, 1, 0, 1};
  runner.expectTrue(dnsResponse(query, 20) == 0, "truncated DNS question ignored");
  runner.expectTrue(dnsResponse(query, 21) == 37 && query[7] == 1 && !memcmp(query + 33, "\xc0\xa8\x04\x01", 4),
                    "the phone resolves a connectivity check to the hotspot");
  runner.expectTrue(dnsResponse(query, 37) == 0, "DNS replies are not answered");
  query[2] = 1;
  query[18] = 28;
  runner.expectTrue(dnsResponse(query, 21) == 21 && query[7] == 0, "IPv6 lookup gets an empty answer");
  query[2] = 1;
  query[3] = 0;
  query[12] = 0xc0;
  runner.expectTrue(dnsResponse(query, 21) == 0, "compressed question ignored");
  query[12] = 63;
  runner.expectTrue(dnsResponse(query, 21) == 0, "truncated label ignored");
  query[12] = 3;
  query[5] = 2;
  runner.expectTrue(dnsResponse(query, 21) == 0, "multiple questions ignored");
  query[5] = 1;
  query[18] = 1;
  query[11] = 1;
  const uint8_t option[] = {0, 0, 41, 4, 208, 0, 0, 0, 0, 0, 0};
  memcpy(query + 21, option, sizeof(option));
  runner.expectTrue(dnsResponse(query, 32) == 37 && query[11] == 0 && query[21] == 0xc0,
                    "a phone DNS probe with an optional record gets one IPv4 answer");
  return runner.allPassed() ? 0 : 1;
}
