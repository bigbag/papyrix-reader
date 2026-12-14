#pragma once

namespace ui {
struct WifiListView;
}

namespace papyrix {

class WifiSetupPortal {
 public:
  WifiSetupPortal() = default;
  ~WifiSetupPortal();
  WifiSetupPortal(const WifiSetupPortal&) = delete;
  WifiSetupPortal& operator=(const WifiSetupPortal&) = delete;

  bool begin(const ui::WifiListView& list);
  bool joined() const;
  bool poll(char* ssid, char* password);

 private:
  struct Impl;
  Impl* impl_ = nullptr;
};

}  // namespace papyrix
