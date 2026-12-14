#include "NetworkViews.h"

#include <I18n.h>
#include <qrcode.h>

#include <algorithm>
#include <cstdio>

namespace ui {

namespace {

constexpr int QR_VERSION = 4;
constexpr int QR_MODULES = 4 * QR_VERSION + 17;  // QR version formula
constexpr int QR_MODULE_SIZE = 6;
constexpr int QR_PADDING = 4 * QR_MODULE_SIZE;

void drawQRCode(const GfxRenderer& r, int x, int y, const char* data, bool fgBlack) {
  QRCode qrcode;
  uint8_t qrcodeData[qrcode_getBufferSize(QR_VERSION)];
  qrcode_initText(&qrcode, qrcodeData, QR_VERSION, ECC_LOW, data);

  constexpr int moduleSize = QR_MODULE_SIZE;
  const int qrSize = qrcode.size * moduleSize;

  // Draw background with padding
  r.fillRect(x - QR_PADDING, y - QR_PADDING, qrSize + QR_PADDING * 2, qrSize + QR_PADDING * 2, !fgBlack);

  // Draw QR modules
  for (uint8_t row = 0; row < qrcode.size; row++) {
    for (uint8_t col = 0; col < qrcode.size; col++) {
      if (qrcode_getModule(&qrcode, col, row)) {
        r.fillRect(x + col * moduleSize, y + row * moduleSize, moduleSize, moduleSize, fgBlack);
      }
    }
  }
}

}  // namespace

void render(const GfxRenderer& r, const Theme& t, const NetworkModeView& v) {
  r.clearScreen(t.backgroundColor);

  title(r, t, t.screenMarginTop, tr(NETWORK_MODE));

  const int joinIdx = v.itemCount - 2;
  const int setupIdx = joinIdx - 1;
  const int hotspotIdx = v.itemCount - 1;

  const int startY = NetworkModeView::LIST_START_Y;
  const int pitch = v.rowPitch(r.getScreenHeight(), t.itemHeight + NetworkModeView::ROW_SPACING);
  Theme rowTheme = t;
  rowTheme.itemHeight = pitch - NetworkModeView::ROW_SPACING;
  for (int i = 0; i < v.itemCount; i++) {
    const int y = startY + i * pitch;
    const char* label;
    if (v.showSaved && i == 0)
      label = tr(SAVED_NETWORKS);
    else if (i == setupIdx)
      label = tr(SETUP_VIA_PHONE);
    else if (i < setupIdx)
      label = tr(RECENT_NETWORK);
    else if (i == joinIdx)
      label = tr(JOIN_NETWORK);
    else
      label = tr(CREATE_HOTSPOT);
    menuItem(r, rowTheme, y, label, i == v.selected);
  }

  const int descY = startY + v.itemCount * pitch + 40;
  if (descY + r.getLineHeight(t.uiFontId) <= r.getScreenHeight() - 70) {
    if (v.selected == setupIdx) {
      centeredText(r, t, descY, tr(SETUP_CONNECT_PHONE));
    } else if (v.selected == hotspotIdx) {
      centeredText(r, t, descY, tr(CREATE_WIFI_HOTSPOT));
    } else if (!v.showSaved || v.selected != 0) {
      centeredText(r, t, descY, tr(CONNECT_WIFI));
    }
  }

  ButtonBar btns{tr(BACK), tr(SELECT), "", ""};
  buttonBar(r, t, btns);

  r.displayBuffer();
}

void render(const GfxRenderer& r, const Theme& t, const WifiSetupView& v) {
  r.clearScreen(t.backgroundColor);
  title(r, t, t.screenMarginTop, tr(SETUP_VIA_PHONE));
  if (v.stopFailed) {
    centeredText(r, t, r.getScreenHeight() / 2, tr(WIFI_STOP_FAILED));
    buttonBar(r, t, ButtonBar{tr(BACK), tr(RETRY)});
    r.displayBuffer();
    return;
  }

  char data[64];
  if (v.joined) {
    snprintf(data, sizeof(data), "http://192.168.4.1/");
  } else {
    snprintf(data, sizeof(data), "WIFI:T:WPA;S:%s;P:%s;;", WifiSetupView::SSID, v.password);
  }

  constexpr int qrSize = QR_MODULES * QR_MODULE_SIZE + QR_PADDING * 2;
  const int qrX = (r.getScreenWidth() - qrSize) / 2;
  const int qrY = 80;
  drawQRCode(r, qrX + QR_PADDING, qrY + QR_PADDING, data, true);

  const int labelY = qrY + qrSize + 15;
  const int lineHeight = r.getLineHeight(t.uiFontId);
  const int lines = centeredText(r, t, labelY, v.joined ? tr(SETUP_OPEN_PAGE) : tr(SETUP_CONNECT_PHONE));
  const int detailY = labelY + std::max(30, std::max(1, lines) * lineHeight + 1);
  if (v.joined) {
    centeredText(r, t, detailY, "http://192.168.4.1/");
  } else {
    const int ssidLines = centeredText(r, t, detailY, WifiSetupView::SSID);
    centeredText(r, t, detailY + std::max(30, std::max(1, ssidLines) * lineHeight + 1), v.password);
  }

  buttonBar(r, t, ButtonBar{tr(BACK)});
  r.displayBuffer();
}

void render(const GfxRenderer& r, const Theme& t, const WifiMenuView& v) {
  r.clearScreen(t.backgroundColor);
  title(r, t, t.screenMarginTop, v.title);
  const int pitch = v.rowPitch(r.getScreenHeight(), t.itemHeight + t.itemSpacing);
  Theme rowTheme = t;
  rowTheme.itemHeight = std::min<int>(t.itemHeight, pitch);
  for (int i = 0; i < v.count; ++i) {
    menuItem(r, rowTheme, 60 + i * pitch, v.items[i], i == v.selected);
  }
  buttonBar(r, t, v.buttons);
  r.displayBuffer();
}

void render(const GfxRenderer& r, const Theme& t, const WifiListView& v) {
  r.clearScreen(t.backgroundColor);

  title(r, t, t.screenMarginTop, v.phoneSetup ? tr(SETUP_VIA_PHONE) : tr(SELECT_NETWORK));

  if (v.scanning) {
    const int centerY = r.getScreenHeight() / 2;
    centeredText(r, t, centerY, v.statusText);
  } else if (v.networkCount == 0) {
    const int centerY = r.getScreenHeight() / 2;
    const int lineHeight = r.getLineHeight(t.uiFontId);
    const int messageLines = centeredText(r, t, centerY, tr(NO_NETWORKS_FOUND));
    const int hintY = centerY + std::max(30, std::max(1, messageLines) * lineHeight + 1);
    centeredText(r, t, hintY, tr(PRESS_CONFIRM_SCAN));
  } else {
    const int listStartY = WifiListView::LIST_START_Y;
    const int pageStart = v.getPageStart();
    const int pageEnd = v.getPageEnd();

    for (int i = pageStart; i < pageEnd; i++) {
      const int y = listStartY + (i - pageStart) * (t.itemHeight + t.itemSpacing);
      wifiEntry(r, t, y, v.networks[i].ssid, v.networks[i].signal, v.networks[i].secured, i == v.selected);
    }
  }

  ButtonBar btns = v.phoneSetup ? ButtonBar{tr(BACK)} : ButtonBar{tr(BACK), tr(CONNECT), "", tr(SCAN)};
  buttonBar(r, t, btns);

  r.displayBuffer();
}

void render(const GfxRenderer& r, const Theme& t, const WifiConnectingView& v) {
  r.clearScreen(t.backgroundColor);

  title(r, t, t.screenMarginTop, tr(CONNECTING_TITLE));

  const int centerY = r.getScreenHeight() / 2 - 60;
  const int lineHeight = r.getLineHeight(t.uiFontId);

  const int ssidLines = centeredText(r, t, centerY, v.ssid);
  const int statusY = centerY + std::max(40, std::max(1, ssidLines) * lineHeight + 1);
  const int statusLines = centeredText(r, t, statusY, v.statusMsg);

  if (v.status == WifiConnectingView::Status::Connected) {
    char ipLine[32];
    snprintf(ipLine, sizeof(ipLine), tr(FMT_IP), v.ipAddress);
    const int ipY = statusY + std::max(40, std::max(1, statusLines) * lineHeight + 1);
    centeredText(r, t, ipY, ipLine);
  }

  buttonBar(r, t, v.buttons);

  r.displayBuffer();
}

void render(const GfxRenderer& r, const Theme& t, const WebServerView& v) {
  r.clearScreen(t.backgroundColor);

  title(r, t, t.screenMarginTop, tr(WEB_SERVER));

  if (v.serverRunning) {
    // Build URL string
    char urlStr[32];
    snprintf(urlStr, sizeof(urlStr), "http://%s/", v.ipAddress);

    const int screenWidth = r.getScreenWidth();
    constexpr int qrSize = QR_MODULES * QR_MODULE_SIZE + QR_PADDING * 2;

    if (v.isApMode) {
      // AP mode: WiFi QR centered, AP name and URL as text below
      char wifiQR[64];
      snprintf(wifiQR, sizeof(wifiQR), "WIFI:S:%s;;", v.ssid);

      const int qrX = (screenWidth - qrSize) / 2;
      const int qrY = 80;

      drawQRCode(r, qrX + QR_PADDING, qrY + QR_PADDING, wifiQR, t.primaryTextBlack);

      const int labelY = qrY + qrSize + 15;
      const int lineHeight = r.getLineHeight(t.uiFontId);
      const int ssidLines = centeredText(r, t, labelY, v.ssid);
      const int urlY = labelY + std::max(30, std::max(1, ssidLines) * lineHeight + 1);
      centeredText(r, t, urlY, urlStr);
    } else {
      // STA mode: show single URL QR code centered
      const int qrX = (screenWidth - qrSize) / 2;
      const int qrY = 80;

      drawQRCode(r, qrX + QR_PADDING, qrY + QR_PADDING, urlStr, t.primaryTextBlack);

      // Label and network info below
      const int labelY = qrY + qrSize + 15;
      const int lineHeight = r.getLineHeight(t.uiFontId);
      const int urlLines = centeredText(r, t, labelY, urlStr);
      const int ssidY = labelY + std::max(30, std::max(1, urlLines) * lineHeight + 1);
      centeredText(r, t, ssidY, v.ssid);
    }
  } else {
    centeredText(r, t, 180, tr(SERVER_STOPPED));
  }

  ButtonBar btns{tr(STOP)};
  buttonBar(r, t, btns);

  r.displayBuffer();
}

}  // namespace ui
