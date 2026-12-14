#include "WifiSetupHttp.h"

#include <strings.h>
#include <sys/socket.h>

#include <cerrno>
#include <cstring>

namespace papyrix::wifi_setup {
namespace {
constexpr std::string_view BAD_REQUEST =
    "HTTP/1.1 400 Bad Request\r\nContent-Type: text/html; charset=utf-8\r\n"
    "Connection: close\r\n\r\nInvalid network name or password. <a href='/'>Back</a>";
constexpr std::string_view REDIRECT =
    "HTTP/1.1 302 Found\r\nLocation: http://192.168.4.1/\r\nConnection: close\r\n\r\n";
constexpr std::string_view FORM =
    "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
    "Cache-Control: no-store\r\nConnection: close\r\n\r\n";
constexpr std::string_view SUCCESS =
    "HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\n"
    "Content-Length: 50\r\nConnection: close\r\n\r\n"
    "Credentials received. The device will connect now.";

bool equalHeader(std::string_view value, std::string_view expected) {
  return value.size() == expected.size() && strncasecmp(value.data(), expected.data(), value.size()) == 0;
}

bool wouldBlock() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
}  // namespace

void SetupHttp::start(uint32_t now) {
  started_ = now;
  used_ = bodyLength_ = 0;
  nextPart_ = -1;
  accepted_ = false;
  output_ = {};
  credential = {};
}

void SetupHttp::readHeaders(std::string_view headers) {
  output_ = BAD_REQUEST;
  const auto request = headers.substr(0, headers.find("\r\n"));
  const auto space = request.rfind(' ');
  if (space == request.npos || (request.substr(space) != " HTTP/1.1" && request.substr(space) != " HTTP/1.0")) return;
  const auto route = request.substr(0, space);
  const bool get = route.substr(0, 5) == "GET /";
  if (!get && route != "POST /save") return;

  headers.remove_prefix(request.size() + 2);
  std::string_view host, type, length;
  while (!headers.empty()) {
    const auto line = headers.substr(0, headers.find("\r\n"));
    headers.remove_prefix(line.size() + 2);
    const auto colon = line.find(':');
    if (colon == line.npos || !colon || line.substr(0, colon).find_first_of(" \t\r\n") != line.npos) return;
    const auto key = line.substr(0, colon);
    auto value = line.substr(colon + 1);
    while (!value.empty() && (value.front() == ' ' || value.front() == '\t')) value.remove_prefix(1);
    while (!value.empty() && (value.back() == ' ' || value.back() == '\t')) value.remove_suffix(1);
    if (equalHeader(key, "Transfer-Encoding")) return;
    std::string_view* field;
    if (equalHeader(key, "Host"))
      field = &host;
    else if (equalHeader(key, "Content-Type"))
      field = &type;
    else if (equalHeader(key, "Content-Length"))
      field = &length;
    else
      continue;
    if (field->data() || value.empty()) return;
    *field = value;
  }
  const bool local = host == "192.168.4.1" || host == "192.168.4.1:80";
  if (get) {
    if (route == "GET /" && local) {
      output_ = FORM;
      nextPart_ = 0;
    } else {
      output_ = REDIRECT;
    }
    return;
  }
  if (!local || !equalHeader(type.substr(0, type.find(';')), "text/plain")) return;
  size_t size = 0;
  for (char c : length) {
    if (c < '0' || c > '9') return;
    size = size * 10 + (c - '0');
    if (size > 256) return;
  }
  if (!size) return;
  bodyLength_ = size;
  output_ = {};
}

void SetupHttp::processInput() {
  if (!bodyLength_) {
    const std::string_view data(buffer_, used_);
    const auto end = data.find("\r\n\r\n");
    if (end == data.npos) {
      if (used_ == sizeof(buffer_)) output_ = BAD_REQUEST;
      return;
    }
    readHeaders(data.substr(0, end + 2));
    if (!output_.empty()) return;
    used_ -= end + 4;
    if (used_) memmove(buffer_, buffer_ + end + 4, used_);
  }
  if (used_ < bodyLength_) return;
  output_ = BAD_REQUEST;
  if (used_ != bodyLength_ ||
      !parseForm(buffer_, used_, token_, networks_, count_, credential.ssid, credential.password))
    return;
  if (!credential.password[0]) {
    const auto* saved = WIFI_STORE.findCredential(credential.ssid);
    if (saved && saved->password[0]) return;
  }
  accepted_ = true;
  output_ = SUCCESS;
}

void SetupHttp::nextFormPart() {
  if (nextPart_ == 0) {
    output_ = formStart();
    ++nextPart_;
    return;
  }
  const size_t index = nextPart_ - 1;
  if (index < count_) {
    const auto& network = networks_[index];
    output_ = {buffer_, formatNetwork(buffer_, sizeof(buffer_), index, network.ssid, network.secured)};
    ++nextPart_;
  } else {
    output_ = {buffer_, formatFormEnd(buffer_, sizeof(buffer_), token_)};
    nextPart_ = -1;
  }
}

SetupHttp::Result SetupHttp::poll(int client, uint32_t now) {
  if (now - started_ >= 5000) return Result::Close;
  if (output_.empty()) {
    const size_t limit = bodyLength_ ? bodyLength_ : sizeof(buffer_);
    const int n = recv(client, buffer_ + used_, limit - used_, MSG_DONTWAIT);
    if (n <= 0) return n < 0 && wouldBlock() ? Result::Pending : Result::Close;
    used_ += n;
    processInput();
    if (output_.empty()) return Result::Pending;
  }
  const int sent = send(client, output_.data(), output_.size(), MSG_DONTWAIT | MSG_NOSIGNAL);
  if (sent <= 0) return sent < 0 && wouldBlock() ? Result::Pending : Result::Close;
  output_.remove_prefix(sent);
  if (!output_.empty()) return Result::Pending;
  if (nextPart_ >= 0) {
    nextFormPart();
    return output_.empty() ? Result::Close : Result::Pending;
  }
  return accepted_ ? Result::Submitted : Result::Close;
}

}  // namespace papyrix::wifi_setup
