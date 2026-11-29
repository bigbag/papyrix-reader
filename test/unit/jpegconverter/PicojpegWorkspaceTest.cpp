#include <picojpeg.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

struct Input {
  std::vector<unsigned char> bytes;
  size_t offset = 0;
  bool abort = false;
};

static unsigned char readBytes(unsigned char* out, unsigned char size, unsigned char* read, void* data) {
  auto& input = *static_cast<Input*>(data);
  if (input.abort) return PJPG_STREAM_READ_ERROR;
  const size_t count = std::min<size_t>(size, input.bytes.size() - input.offset);
  std::memcpy(out, input.bytes.data() + input.offset, count);
  input.offset += count;
  *read = static_cast<unsigned char>(count);
  return 0;
}

static Input load(const char* path) {
  Input input;
  FILE* file = std::fopen(path, "rb");
  if (!file) return input;
  unsigned char buf[512];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof(buf), file)) != 0) input.bytes.insert(input.bytes.end(), buf, buf + n);
  std::fclose(file);
  return input;
}

static bool decode(pjpeg_decoder_t& decoder, Input input, std::vector<unsigned char>& pixels) {
  pjpeg_image_info_t info;
  if (pjpeg_decode_init(&decoder, &info, readBytes, &input, PJPG_GRAYSCALE_ONLY)) return false;
  for (int i = 0; i < info.m_MCUSPerRow * info.m_MCUSPerCol; ++i) {
    if (pjpeg_decode_mcu(&decoder)) return false;
    pixels.insert(pixels.end(), info.m_pMCUBufR, info.m_pMCUBufR + 256);
  }
  return pjpeg_decode_mcu(&decoder) == PJPG_NO_MORE_BLOCKS;
}

int main() {
  const Input first = load(PROGRESSIVE_FIXTURES "/baseline.jpg");
  const Input second = load(PROGRESSIVE_FIXTURES "/black-baseline.jpg");
  if (first.bytes.empty() || second.bytes.empty()) return 1;
  auto decoder = std::make_unique<pjpeg_decoder_t>();
  std::vector<unsigned char> expectedFirst, expectedSecond;
  if (!decode(*decoder, first, expectedFirst) || !decode(*decoder, second, expectedSecond)) return 2;
  for (int repeat = 0; repeat < 3; ++repeat) {
    Input a = first, b = second;
    auto da = std::make_unique<pjpeg_decoder_t>();
    auto db = std::make_unique<pjpeg_decoder_t>();
    pjpeg_image_info_t ia, ib;
    if (pjpeg_decode_init(da.get(), &ia, readBytes, &a, PJPG_GRAYSCALE_ONLY) ||
        pjpeg_decode_init(db.get(), &ib, readBytes, &b, PJPG_GRAYSCALE_ONLY))
      return 3;
    if (ia.m_pMCUBufR == ib.m_pMCUBufR || ia.m_pMCUBufG == ib.m_pMCUBufG ||
        ia.m_pMCUBufB == ib.m_pMCUBufB)
      return 10;
    std::vector<unsigned char> actualA, actualB;
    int na = ia.m_MCUSPerRow * ia.m_MCUSPerCol, nb = ib.m_MCUSPerRow * ib.m_MCUSPerCol;
    for (int i = 0; i < std::max(na, nb); ++i) {
      if (i < na) {
        if (pjpeg_decode_mcu(da.get())) return 4;
        actualA.insert(actualA.end(), ia.m_pMCUBufR, ia.m_pMCUBufR + 256);
      }
      if (i < nb) {
        if (pjpeg_decode_mcu(db.get())) return 5;
        actualB.insert(actualB.end(), ib.m_pMCUBufR, ib.m_pMCUBufR + 256);
      }
    }
    if (actualA != expectedFirst || actualB != expectedSecond) return 6;
  }
  Input malformed{{0, 1, 2, 3}};
  pjpeg_image_info_t info;
  if (!pjpeg_decode_init(decoder.get(), &info, readBytes, &malformed, PJPG_GRAYSCALE_ONLY)) return 7;
  Input aborted = first;
  aborted.abort = true;
  if (pjpeg_decode_init(decoder.get(), &info, readBytes, &aborted, PJPG_GRAYSCALE_ONLY) != PJPG_STREAM_READ_ERROR)
    return 8;
  std::vector<unsigned char> recovered;
  return decode(*decoder, first, recovered) && recovered == expectedFirst ? 0 : 9;
}
