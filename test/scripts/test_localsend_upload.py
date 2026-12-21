#!/usr/bin/env python3
"""Check upload allocation and empty-file cleanup with the real handler."""

import os
from pathlib import Path
import subprocess
import tempfile

from test_clock_app import block

ROOT = Path(__file__).resolve().parents[2]

HARNESS = r'''
#include <RuntimeState.h>
#include <LocalsendHttp.h>
#include <LocalsendService.h>
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#undef LOG_INF
#define LOG_INF(...)
constexpr int O_WRONLY = 1, O_CREAT = 2, O_TRUNC = 4;
constexpr const char* RECEIVE_DIR = "/received";
constexpr uint32_t CLIENT_READ_TIMEOUT_MS = 2500;
uint32_t nowMs() { return static_cast<uint32_t>(millis()); }

struct Card;
struct FsFile {
  Card* card = nullptr;
  explicit operator bool() const { return card != nullptr; }
  size_t write(const uint8_t* bytes, size_t size);
  bool sync() const { return true; }
  void close() { card = nullptr; }
};
struct Card {
  bool present = false;
  std::string path;
  std::string bytes;
  size_t bytesWritten = 0;
  bool exists(const char* name) const { return present && path == name; }
  FsFile open(const char* name, int) {
    present = true;
    path = name;
    bytes.clear();
    return {this};
  }
  void remove(const char* name) {
    assert(path == name);
    present = false;
    bytes.clear();
  }
} SdMan;
size_t FsFile::write(const uint8_t* bytes, size_t size) {
  card->bytes.append(reinterpret_cast<const char*>(bytes), size);
  card->bytesWritten += size;
  return size;
}

struct Client {
  std::string bytes;
  size_t offset = 0;
  int available() const { return static_cast<int>(bytes.size() - offset); }
  bool connected() const { return offset < bytes.size(); }
  int read(uint8_t* out, size_t room) {
    const size_t count = std::min(room, bytes.size() - offset);
    std::memcpy(out, bytes.data() + offset, count);
    offset += count;
    return static_cast<int>(count);
  }
};
class LineReader {
 public:
  explicit LineReader(Client& client) : client_(client) {}
  uint32_t budgetMs = 120000;
  uint32_t startedMs = 0;
  bool aborted() const { return false; }
  void pumpInput() {}
  @BODY_READ@
  @CHUNK_READ@
 private:
  Client& client_;
};

struct State {
  LocalsendService service;
  uint32_t filesReceived = 0;
  char lastFileName[129] = {};
  bool needsRender = false;
};
RuntimeState<State> state;
int responseCode = 0;
void sendEmpty(LineReader&, int code) { responseCode = code; }
@UPLOAD@

uint32_t randomValue() { return 0x12345678; }
void credential(const char* json, const char* key, char out[17]) {
  const char* value = std::strstr(json, key);
  assert(value);
  std::memcpy(out, value + std::strlen(key), 16);
  out[16] = '\0';
}

void check(bool chunked, uint64_t size, size_t largestBlock, const char* wire,
           int status, const char* savedBody, size_t expectedFrees = 0, size_t expectedWritten = 0) {
  testResetLargestFreeBlock();
  state.reset();
  assert(state.create());
  state->service.begin("PapyriX", "0123456789abcdef", 53317, randomValue);
  LocalsendIncomingFile incoming{"f1", "file.epub", size};
  constexpr const char* sender = "192.168.1.2";
  assert(state->service.prepareUpload(&incoming, 1, 0, sender) == LocalsendPrepareStatus::Ok);
  char json[512];
  assert(state->service.buildPrepareResponse(json, sizeof(json)));
  char session[17], token[17], target[256];
  credential(json, "\"sessionId\":\"", session);
  credential(json, "\"f1\":\"", token);
  std::snprintf(target, sizeof(target), "/api/localsend/v2/upload?sessionId=%s&fileId=f1&token=%s", session, token);
  Client client{wire};
  LineReader io(client);
  SdMan = {};
  responseCode = 0;
  testSetManualMillis(0);
  testSetLargestFreeBlock(largestBlock);
  const size_t frees = testHeapCapsFreeCount();
  handleUpload(io, target, size, chunked, sender);
  assert(testHeapCapsFreeCount() == frees + expectedFrees);
  if (expectedWritten) assert(SdMan.bytesWritten == expectedWritten);
  assert(responseCode == status);
  assert(SdMan.present == (savedBody != nullptr));
  if (savedBody) {
    assert(SdMan.bytes == savedBody);
    assert(state->filesReceived == 1);
    assert(std::strcmp(state->lastFileName, "file.epub") == 0);
  } else {
    assert(state->filesReceived == 0);
  }
  state.reset();
  testResetLargestFreeBlock();
}

int main() {
  check(false, 0, 128, "", 200, "");
  check(true, 0, 128, "0\r\n\r\n", 200, "");
  check(false, 1, 128, "x", 500, nullptr);
  check(false, 1, 200000, "x", 200, "x", 1);
  check(false, 1, 128, "x", 500, nullptr);
  check(true, 1, 200000, "1\r\nx\r\n0\r\n\r\n", 200, "x", 1);
  check(false, 2, 200000, "x", 500, nullptr, 1, 1);
  check(true, 2, 200000, "1\r\nx\r\n", 500, nullptr, 1, 1);
  check(true, 0, 128, "1\r\nx\r\n0\r\n\r\n", 500, nullptr);
  check(true, 0, 128, "0\r\n", 500, nullptr);
  std::puts("PASS: LocalSend empty uploads, OOM, and partial-file cleanup");
}
'''


def main():
    source = (ROOT / "src/apps/LocalsendApp.cpp").read_text()
    harness = HARNESS.replace("@BODY_READ@", block(source, "bool readBodyTo("))
    harness = harness.replace("@CHUNK_READ@", block(source, "bool readChunkedBodyTo("))
    harness = harness.replace("@UPLOAD@", block(source, "void handleUpload("))
    with tempfile.TemporaryDirectory(prefix="papyrix-localsend-upload-") as directory:
        path = Path(directory)
        cpp = path / "upload.cpp"
        cpp.write_text(harness)
        binary = path / "upload"
        subprocess.run([
            os.environ.get("CXX", "c++"), "-std=c++17",
            f"-I{ROOT / 'test/mocks'}", f"-I{ROOT / 'lib/Memory/src'}",
            f"-I{ROOT / 'lib/FsHelpers/src'}",
            f"-I{ROOT / 'lib/Localsend/src'}", str(cpp),
            str(ROOT / "lib/Localsend/src/LocalsendService.cpp"),
            str(ROOT / "lib/Localsend/src/LocalsendHttp.cpp"), "-o", str(binary),
            str(ROOT / "test/mocks/platform_stubs.cpp"),
        ], check=True)
        subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
