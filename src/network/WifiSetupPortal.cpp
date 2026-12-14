#include "WifiSetupPortal.h"

#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstring>
#include <new>

#include "WifiSetupDns.h"
#include "WifiSetupHttp.h"
#include "ui/views/NetworkViews.h"

namespace papyrix {
namespace {
int bindSocket(int type, uint16_t port) {
  const int fd = socket(AF_INET, type, 0);
  if (fd < 0) return -1;
  const int reuse = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_port = htons(port);
  if (fcntl(fd, F_SETFL, O_NONBLOCK) < 0 || bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof(address)) < 0 ||
      (type == SOCK_STREAM && listen(fd, 2) < 0)) {
    close(fd);
    return -1;
  }
  return fd;
}

void pollDns(int fd) {
  sockaddr_in peer{};
  socklen_t size = sizeof(peer);
  uint8_t packet[512];
  const int n = recvfrom(fd, packet, sizeof(packet), MSG_DONTWAIT, reinterpret_cast<sockaddr*>(&peer), &size);
  if (n <= 0) return;
  const size_t length = wifi_setup::dnsResponse(packet, n);
  if (length) sendto(fd, packet, length, MSG_DONTWAIT, reinterpret_cast<sockaddr*>(&peer), size);
}
}  // namespace

struct WifiSetupPortal::Impl {
  int dns = -1;
  int listener = -1;
  int client = -1;
  wifi_setup::NetworkOption networks[ui::WifiListView::MAX_NETWORKS] = {};
  char token[33] = {};
  wifi_setup::SetupHttp http;
  uint32_t sentAt = 0;
  bool pending = false;

  explicit Impl(const ui::WifiListView& list) : http(networks, list.networkCount, token) {
    for (int i = 0; i < list.networkCount; ++i) {
      networks[i] = {list.networks[i].ssid, list.networks[i].secured};
    }
    uint8_t random[16];
    esp_fill_random(random, sizeof(random));
    constexpr char hex[] = "0123456789abcdef";
    for (size_t i = 0; i < sizeof(random); ++i) {
      token[2 * i] = hex[random[i] >> 4];
      token[2 * i + 1] = hex[random[i] & 15];
    }
  }

  ~Impl() {
    if (client >= 0) close(client);
    if (listener >= 0) close(listener);
    if (dns >= 0) close(dns);
  }
};

WifiSetupPortal::~WifiSetupPortal() { delete impl_; }

bool WifiSetupPortal::begin(const ui::WifiListView& list) {
  if (impl_ || heap_caps_get_largest_free_block(MALLOC_CAP_8BIT) < sizeof(Impl)) return false;
  impl_ = new (std::nothrow) Impl(list);
  if (!impl_) return false;
  impl_->dns = bindSocket(SOCK_DGRAM, 53);
  impl_->listener = bindSocket(SOCK_STREAM, 80);
  if (impl_->dns < 0 || impl_->listener < 0) {
    delete impl_;
    impl_ = nullptr;
    return false;
  }
  return true;
}

bool WifiSetupPortal::joined() const { return impl_ && WiFi.softAPgetStationNum() > 0; }

bool WifiSetupPortal::poll(char* ssid, char* password) {
  if (!impl_) return false;
  auto& portal = *impl_;
  const uint32_t now = millis();
  if (portal.pending) {
    if (now - portal.sentAt < 1500) return false;
    const auto& credential = portal.http.credential;
    std::memcpy(ssid, credential.ssid, sizeof(credential.ssid));
    std::memcpy(password, credential.password, sizeof(credential.password));
    portal.pending = false;
    return true;
  }
  pollDns(portal.dns);
  if (portal.client < 0) {
    portal.client = accept(portal.listener, nullptr, nullptr);
    if (portal.client < 0) return false;
    portal.http.start(now);
  }
  const auto result = portal.http.poll(portal.client, now);
  if (result != wifi_setup::SetupHttp::Result::Pending) {
    close(portal.client);
    portal.client = -1;
    if (result == wifi_setup::SetupHttp::Result::Submitted) {
      portal.sentAt = now;
      portal.pending = true;
    }
  }
  return false;
}

}  // namespace papyrix
