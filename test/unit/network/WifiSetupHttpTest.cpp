#include <SDCardManager.h>
#include <sys/socket.h>
#include <unistd.h>

#include <stdexcept>
#include <string>

#include "network/WifiSetupHttp.h"
#include "test_utils.h"

using namespace papyrix::wifi_setup;

namespace {
struct Client {
  int fd[2];
  Client() {
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, fd) != 0) throw std::runtime_error("socketpair failed");
  }
  ~Client() {
    close(fd[0]);
    close(fd[1]);
  }
  void write(const std::string& bytes) {
    if (send(fd[0], bytes.data(), bytes.size(), 0) != static_cast<ssize_t>(bytes.size()))
      throw std::runtime_error("incomplete test request");
  }
  std::string read() {
    char buf[8192];
    const int n = recv(fd[0], buf, sizeof(buf), MSG_DONTWAIT);
    return n > 0 ? std::string(buf, n) : "";
  }
};
}  // namespace

int main() {
  TestUtils::TestRunner runner("Phone setup HTTP");
  SdMan.reset();
  auto& store = papyrix::WIFI_STORE;
  store.clearAll();
  if (!runner.expectTrue(store.addCredential("Home", "saved-password"), "save protected network")) return 1;
  const char token[] = "1234567890abcdef1234567890abcdef";
  NetworkOption networks[16] = {{"Home", false}};
  for (int i = 1; i < 16; ++i) networks[i] = {"&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&", true};
  SetupHttp http(networks, 16, token);
  using Result = SetupHttp::Result;
  const std::string host = "Host: 192.168.4.1\r\n";
  const std::string post = "POST /save HTTP/1.1\r\n" + host + "Content-Type: text/plain\r\nContent-Length: ";
  auto request = [&](const std::string& data, Result expected) {
    Client client;
    client.write(data);
    http.start(0);
    auto result = Result::Pending;
    for (int i = 0; result == Result::Pending && i < 32; ++i) result = http.poll(client.fd[1], i);
    runner.expectTrue(result == expected, "request completes with the expected handoff");
    return client.read();
  };
  auto rejected = [&](const std::string& data) {
    const auto reply = request(data, Result::Close);
    return reply.find("HTTP/1.1 400") == 0;
  };
  const auto form = request("GET / HTTP/1.1\r\n" + host + "\r\n", Result::Close);
  runner.expectTrue(form.find("HTTP/1.1 200") == 0 && form.find(token) != std::string::npos &&
                        form.find("value=\"15\"") != std::string::npos && form.find("</html>") != std::string::npos,
                    "maximum escaped scan list includes the last network and complete form");
  const auto probe = request("GET /generate_204 HTTP/1.1\r\nHost: example.com\r\n\r\n", Result::Close);
  runner.expectTrue(probe.find("Location: http://192.168.4.1/") != std::string::npos && probe.find(token) == std::string::npos,
                    "connectivity probes receive a redirect without the session token");
  runner.expectTrue(rejected(post + "257\r\n\r\n"), "oversized request is rejected before waiting for its body");
  runner.expectTrue(rejected(post + "-1\r\n\r\n"), "signed length rejected");
  runner.expectTrue(rejected(post + "8x\r\n\r\n"), "partial length rejected");
  runner.expectTrue(rejected(post + "80\r\nContent-Length: 80\r\n\r\n"), "duplicate length rejected");
  runner.expectTrue(rejected(post + "80\r\nTransfer-Encoding: chunked\r\n\r\n"), "ambiguous framing rejected");
  runner.expectTrue(rejected("POST /other HTTP/1.1\r\n" + host + "Content-Length: 2048\r\n\r\n"),
                    "unknown upload path does not wait for a body");
  runner.expectTrue(rejected("POST /save HTTP/1.1\r\n" + host + "Content-Type: multipart/form-data\r\nContent-Length: 8\r\n\r\n"),
                    "multipart input is rejected before reading its body");
  runner.expectTrue(rejected("GET / HTTP/1.1\r\n" + std::string(2050, 'a')), "header space is bounded");
  const std::string body = "s=\r\no=Hidden\r\np=new password\r\nt=" + std::string(token) + "\r\n";
  const std::string header = post + std::to_string(body.size()) + "\r\n\r\n";
  {
    Client client;
    http.start(0);
    client.write(header + body.substr(0, 1));
    runner.expectTrue(http.poll(client.fd[1], 1) == Result::Pending && http.poll(client.fd[1], 2) == Result::Pending,
                      "a partial request returns control even without more data");
    client.write(body.substr(1, 1));
    runner.expectTrue(http.poll(client.fd[1], 4999) == Result::Pending && http.poll(client.fd[1], 5000) == Result::Close,
                      "incoming bytes cannot renew the total request deadline");
  }
  for (const std::string fields : {"s=0\r\no=\r\n", "s=\r\no=Home\r\n"}) {
    const auto blank = fields + "p=\r\nt=" + token + "\r\n";
    runner.expectTrue(rejected(post + std::to_string(blank.size()) + "\r\n\r\n" + blank),
                      "a saved protected name cannot switch to open via scanned or manual entry");
  }
  runner.expectTrue(rejected(header + body.substr(0, body.size() - 3) + "x\r\n"), "a stale token cannot trigger handoff");
  {
    Client client;
    http.start(0);
    client.write(header.substr(0, header.size() - 1));
    runner.expectTrue(http.poll(client.fd[1], 10) == Result::Pending, "wait for the last header byte");
    client.write("\n" + body.substr(0, 4));
    runner.expectTrue(http.poll(client.fd[1], 20) == Result::Pending, "wait for the remaining body");
    client.write(body.substr(4));
    auto result = http.poll(client.fd[1], 30);
    if (result == Result::Pending) result = http.poll(client.fd[1], 40);
    runner.expectTrue(result == Result::Submitted && client.read().find("HTTP/1.1 200") == 0 &&
                          std::string(http.credential.ssid) == "Hidden" && std::string(http.credential.password) == "new password",
                      "a valid fragmented request succeeds after rejected and interrupted requests");
  }
  return runner.allPassed() ? 0 : 1;
}
