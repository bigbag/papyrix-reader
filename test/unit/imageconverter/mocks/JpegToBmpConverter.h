#pragma once

#include <Arduino.h>

#include <functional>

class FsFile;

inline bool gMockJpeg1BitFailure = false;

class JpegToBmpConverter {
  static bool writeMarker(Print& output);

 public:
  static bool jpegFileToBmpStream(FsFile&, Print& output) { return writeMarker(output); }
  static bool jpegFileToBmpStreamWithSize(FsFile&, Print& output, int, int,
                                          const std::function<bool()>& = nullptr, bool* = nullptr) {
    return writeMarker(output);
  }
  static bool jpegFileTo1BitBmpStream(FsFile&, Print& output) { return writeMarker(output); }
  static bool jpegFileTo1BitBmpStreamWithSize(FsFile&, Print& output, int, int,
                                              const std::function<bool()>& = nullptr, bool = false,
                                              bool* transientFailure = nullptr) {
    if (gMockJpeg1BitFailure) {
      if (transientFailure) *transientFailure = true;
      return false;
    }
    return writeMarker(output);
  }
};

inline bool JpegToBmpConverter::writeMarker(Print& output) {
  static const uint8_t marker[] = {'J', 'P', 'E', 'G'};
  return output.write(marker, sizeof(marker)) == sizeof(marker);
}
