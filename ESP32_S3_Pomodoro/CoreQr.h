#pragma once

// A QR code for the help page.

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------------------
// A QR code for the help page
// ---------------------------------------------------------------------------
// About shows a code a phone can open: the installer site's help, for an owner
// whose cube cannot be reached any other way - no network, and so no web app
// to read Help in. The address is fixed, so the code could have been drawn
// once and kept as art; it is encoded here instead, on the device and in the
// host test, so an address that changes takes its code with it and the test
// can read the result back against a reference.
//
// Deliberately small: byte mode, error correction level L, versions 1 to 5 -
// one Reed-Solomon block each, no version information - which holds 106 bytes.
// The glass is emissive and the code is read from a hand's width away, so the
// lowest level of correction buys the largest modules: the help address is
// version 3, 29 modules, four pixels each.
constexpr uint8_t QR_VERSION_MAX = 5;

constexpr uint8_t QR_SIZE_MAX = 17 + 4 * QR_VERSION_MAX;

constexpr uint8_t QR_ROW_BYTES = (QR_SIZE_MAX + 7) / 8;

// Data and error-correction codewords at level L, versions 1 to 5.
constexpr uint8_t QR_DATA_CODEWORDS[QR_VERSION_MAX + 1] = {0, 19, 34, 55, 80, 108};

constexpr uint8_t QR_EC_CODEWORDS[QR_VERSION_MAX + 1] = {0, 7, 10, 15, 20, 26};

struct QrCode {
  uint8_t version = 0;  // 0: the text does not fit version 5
  uint8_t size = 0;
  uint8_t mask = 0;
  uint8_t dark[QR_SIZE_MAX][QR_ROW_BYTES] = {};
  bool module(uint8_t x, uint8_t y) const {
    return x < size && y < size && ((dark[y][x >> 3] >> (x & 7)) & 1);
  }
};

// The largest text versions 1 to 5 hold in byte mode: the data codewords
// less four bits of mode and eight of length, at most.
constexpr size_t qrCapacityBytes(uint8_t version) {
  return version >= 1 && version <= QR_VERSION_MAX
             ? static_cast<size_t>(QR_DATA_CODEWORDS[version]) - 2
             : 0;
}

namespace qr_detail {

inline void put(uint8_t grid[QR_SIZE_MAX][QR_ROW_BYTES], int x, int y, bool on) {
  if (on) grid[y][x >> 3] |= static_cast<uint8_t>(1u << (x & 7));
  else grid[y][x >> 3] &= static_cast<uint8_t>(~(1u << (x & 7)));
}
inline bool get(const uint8_t grid[QR_SIZE_MAX][QR_ROW_BYTES], int x, int y) {
  return (grid[y][x >> 3] >> (x & 7)) & 1;
}

// GF(2^8) under the QR polynomial x^8 + x^4 + x^3 + x^2 + 1.
inline uint8_t gfMultiply(uint8_t x, uint8_t y) {
  unsigned z = 0;
  for (int i = 7; i >= 0; --i) {
    z = (z << 1) ^ ((z >> 7) * 0x11Du);
    z ^= ((y >> i) & 1u) * x;
  }
  return static_cast<uint8_t>(z);
}

// A module of the code itself, drawn into both grids: `dark` for its colour,
// `fixed` so the data and the mask leave it alone.
struct Painter {
  uint8_t (*dark)[QR_ROW_BYTES];
  uint8_t (*fixed)[QR_ROW_BYTES];
  int size;
  void set(int x, int y, bool on) const {
    put(dark, x, y, on);
    put(fixed, x, y, true);
  }
};

// The 15 format bits for level L (01) and a mask, with their BCH check.
inline uint16_t formatBits(uint8_t mask) {
  const unsigned data = (1u << 3) | mask;
  unsigned rem = data;
  for (int i = 0; i < 10; ++i) rem = (rem << 1) ^ ((rem >> 9) * 0x537u);
  return static_cast<uint16_t>(((data << 10) | (rem & 0x3FFu)) ^ 0x5412u);
}

inline void drawFormat(const Painter& p, uint8_t mask) {
  const uint16_t bits = formatBits(mask);
  auto bit = [bits](int i) { return ((bits >> i) & 1u) != 0; };
  for (int i = 0; i <= 5; ++i) p.set(8, i, bit(i));
  p.set(8, 7, bit(6));
  p.set(8, 8, bit(7));
  p.set(7, 8, bit(8));
  for (int i = 9; i < 15; ++i) p.set(14 - i, 8, bit(i));
  for (int i = 0; i < 8; ++i) p.set(p.size - 1 - i, 8, bit(i));
  for (int i = 8; i < 15; ++i) p.set(8, p.size - 15 + i, bit(i));
  p.set(8, p.size - 8, true);  // the dark module
}

inline bool maskHits(uint8_t mask, int x, int y) {
  switch (mask) {
    case 0: return (x + y) % 2 == 0;
    case 1: return y % 2 == 0;
    case 2: return x % 3 == 0;
    case 3: return (x + y) % 3 == 0;
    case 4: return (x / 3 + y / 2) % 2 == 0;
    case 5: return x * y % 2 + x * y % 3 == 0;
    case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
    default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
  }
}

inline void applyMask(uint8_t dark[QR_SIZE_MAX][QR_ROW_BYTES],
                      const uint8_t fixed[QR_SIZE_MAX][QR_ROW_BYTES], int size,
                      uint8_t mask) {
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      if (!get(fixed, x, y) && maskHits(mask, x, y)) {
        put(dark, x, y, !get(dark, x, y));
      }
    }
  }
}

// The standard's four penalties: runs of five or more, 2x2 blocks, the
// finder-like 1:1:3:1:1 with four light modules beside it, and imbalance.
inline long penalty(const uint8_t dark[QR_SIZE_MAX][QR_ROW_BYTES], int size) {
  long score = 0;
  for (int pass = 0; pass < 2; ++pass) {
    for (int a = 0; a < size; ++a) {
      int run = 1;
      for (int b = 1; b <= size; ++b) {
        const bool here = b < size && (pass ? get(dark, a, b) : get(dark, b, a)) ==
                                          (pass ? get(dark, a, b - 1) : get(dark, b - 1, a));
        if (here) {
          ++run;
        } else {
          if (run >= 5) score += 3 + (run - 5);
          run = 1;
        }
      }
      for (int b = 0; b + 11 <= size; ++b) {
        static const bool shapeA[11] = {1, 0, 1, 1, 1, 0, 1, 0, 0, 0, 0};
        static const bool shapeB[11] = {0, 0, 0, 0, 1, 0, 1, 1, 1, 0, 1};
        bool matchA = true, matchB = true;
        for (int k = 0; k < 11; ++k) {
          const bool m = pass ? get(dark, a, b + k) : get(dark, b + k, a);
          matchA = matchA && m == shapeA[k];
          matchB = matchB && m == shapeB[k];
        }
        if (matchA) score += 40;
        if (matchB) score += 40;
      }
    }
  }
  long darkCount = 0;
  for (int y = 0; y < size; ++y) {
    for (int x = 0; x < size; ++x) {
      const bool m = get(dark, x, y);
      darkCount += m;
      if (x + 1 < size && y + 1 < size && m == get(dark, x + 1, y) &&
          m == get(dark, x, y + 1) && m == get(dark, x + 1, y + 1)) {
        score += 3;
      }
    }
  }
  const long total = static_cast<long>(size) * size;
  // Ten for every whole five per cent the dark modules stray from half.
  long deviation = darkCount * 20 - total * 10;
  if (deviation < 0) deviation = -deviation;
  const long steps = (deviation + total - 1) / total - 1;
  if (steps > 0) score += steps * 10;
  return score;
}

}  // namespace qr_detail

// The smallest version that holds `text`, with the mask the penalties choose -
// or `forcedMask` (0 to 7), which the host test uses to compare all eight.
//
// `minVersion` lifts a short text to a larger version, which costs nothing but
// padding. The glass draws one size of code, version 3, so the web app's
// address - a version 2 text at its longest - is padded up to it rather than
// given a second geometry to keep inside the circle.
inline QrCode qrEncode(const char* text, int forcedMask = -1,
                       uint8_t minVersion = 1) {
  using namespace qr_detail;
  QrCode code;
  const size_t length = strlen(text);
  uint8_t version = minVersion < 1 ? 1 : minVersion;
  while (version <= QR_VERSION_MAX && length > qrCapacityBytes(version)) ++version;
  if (version > QR_VERSION_MAX) return code;
  const int size = 17 + 4 * version;
  const int dataCount = QR_DATA_CODEWORDS[version];
  const int ecCount = QR_EC_CODEWORDS[version];

  // The bit stream: byte mode, an 8-bit length, the text, a terminator of up
  // to four zero bits, zeros to the byte, then the alternating pad bytes.
  uint8_t codewords[QR_DATA_CODEWORDS[QR_VERSION_MAX] + QR_EC_CODEWORDS[QR_VERSION_MAX]] = {};
  int bitLength = 0;
  auto append = [&codewords, &bitLength](unsigned value, int count) {
    for (int i = count - 1; i >= 0; --i, ++bitLength) {
      if ((value >> i) & 1u) {
        codewords[bitLength >> 3] |= static_cast<uint8_t>(0x80u >> (bitLength & 7));
      }
    }
  };
  append(0x4, 4);
  append(static_cast<unsigned>(length), 8);
  for (size_t i = 0; i < length; ++i) append(static_cast<uint8_t>(text[i]), 8);
  const int capacityBits = dataCount * 8;
  append(0, capacityBits - bitLength < 4 ? capacityBits - bitLength : 4);
  append(0, (8 - bitLength % 8) % 8);
  for (uint8_t pad = 0xEC; bitLength < capacityBits; pad ^= 0xEC ^ 0x11) append(pad, 8);

  // Reed-Solomon over the one block.
  uint8_t divisor[QR_EC_CODEWORDS[QR_VERSION_MAX]] = {};
  divisor[ecCount - 1] = 1;
  uint8_t root = 1;
  for (int i = 0; i < ecCount; ++i) {
    for (int j = 0; j < ecCount; ++j) {
      divisor[j] = gfMultiply(divisor[j], root);
      if (j + 1 < ecCount) divisor[j] ^= divisor[j + 1];
    }
    root = gfMultiply(root, 0x02);
  }
  uint8_t* ec = codewords + dataCount;
  for (int i = 0; i < dataCount; ++i) {
    const uint8_t factor = codewords[i] ^ ec[0];
    for (int j = 0; j + 1 < ecCount; ++j) ec[j] = ec[j + 1];
    ec[ecCount - 1] = 0;
    for (int j = 0; j < ecCount; ++j) ec[j] ^= gfMultiply(divisor[j], factor);
  }

  // The fixed patterns: timing, three finders, one alignment pattern from
  // version 2, and the format area, reserved here and written per mask.
  uint8_t fixed[QR_SIZE_MAX][QR_ROW_BYTES] = {};
  const Painter paint{code.dark, fixed, size};
  for (int i = 0; i < size; ++i) {
    paint.set(6, i, i % 2 == 0);
    paint.set(i, 6, i % 2 == 0);
  }
  const int finders[3][2] = {{3, 3}, {size - 4, 3}, {3, size - 4}};
  for (const auto& centre : finders) {
    for (int dy = -4; dy <= 4; ++dy) {
      for (int dx = -4; dx <= 4; ++dx) {
        const int x = centre[0] + dx, y = centre[1] + dy;
        if (x < 0 || y < 0 || x >= size || y >= size) continue;
        const int ring = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
        paint.set(x, y, ring != 2 && ring != 4);
      }
    }
  }
  if (version >= 2) {
    const int at = size - 7;
    for (int dy = -2; dy <= 2; ++dy) {
      for (int dx = -2; dx <= 2; ++dx) {
        paint.set(at + dx, at + dy, (abs(dx) > abs(dy) ? abs(dx) : abs(dy)) != 1);
      }
    }
  }
  drawFormat(paint, 0);

  // The codewords, two columns at a time from the right, up then down,
  // stepping over the vertical timing column. Remainder bits stay light.
  const int totalBits = (dataCount + ecCount) * 8;
  int next = 0;
  for (int right = size - 1; right >= 1; right -= 2) {
    if (right == 6) right = 5;
    for (int vert = 0; vert < size; ++vert) {
      for (int j = 0; j < 2; ++j) {
        const int x = right - j;
        const bool upward = ((right + 1) & 2) == 0;
        const int y = upward ? size - 1 - vert : vert;
        if (!get(fixed, x, y) && next < totalBits) {
          put(code.dark, x, y, (codewords[next >> 3] >> (7 - (next & 7))) & 1);
          ++next;
        }
      }
    }
  }

  uint8_t mask = 0;
  if (forcedMask >= 0 && forcedMask <= 7) {
    mask = static_cast<uint8_t>(forcedMask);
  } else {
    long best = -1;
    for (uint8_t candidate = 0; candidate < 8; ++candidate) {
      applyMask(code.dark, fixed, size, candidate);
      drawFormat(paint, candidate);
      const long score = penalty(code.dark, size);
      if (best < 0 || score < best) {
        best = score;
        mask = candidate;
      }
      applyMask(code.dark, fixed, size, candidate);  // undone: XOR twice
    }
  }
  applyMask(code.dark, fixed, size, mask);
  drawFormat(paint, mask);
  code.version = version;
  code.size = static_cast<uint8_t>(size);
  code.mask = mask;
  return code;
}

// Device PIN's code: the web app's address, for the owner who would otherwise
// type the address off WiFi status into a phone. The bare address over http,
// exactly what the owner would type, and never the PIN: an address in a
// phone's history is harmless, a PIN in it is not. The longest IPv4 form must
// go into the one version the glass draws.
constexpr size_t WEB_APP_URL_SIZE = sizeof("http://255.255.255.255/");

static_assert(WEB_APP_URL_SIZE - 1 <= qrCapacityBytes(3),
              "the web app's address must fit the code the glass draws");

inline void webAppUrl(const char* ip, char* out, size_t size) {
  if (out == nullptr || size == 0) return;
  snprintf(out, size, "http://%s/", ip == nullptr ? "" : ip);
}
