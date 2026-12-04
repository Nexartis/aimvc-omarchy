#include "cast/qr_matrix.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace {

// GF(256) arithmetic with primitive polynomial 0x11d (x^8 + x^4 + x^3 + x^2 + 1)
struct Gf256 {
    std::array<uint8_t, 512> exp{};
    std::array<uint8_t, 256> log{};

    Gf256() {
        int v = 1;
        for (int i = 0; i < 255; ++i) {
            exp[i] = static_cast<uint8_t>(v);
            log[v] = static_cast<uint8_t>(i);
            v <<= 1;
            if (v & 0x100)
                v ^= 0x11d;
        }
        for (int i = 255; i < 512; ++i)
            exp[i] = exp[i - 255];
    }

    uint8_t mul(uint8_t a, uint8_t b) const {
        if (a == 0 || b == 0)
            return 0;
        return exp[log[a] + log[b]];
    }
};

const Gf256 &gf() {
    static const Gf256 table;
    return table;
}

std::vector<uint8_t> rsComputeRemainder(const uint8_t *data, int dataLen, int ecLen) {
    // Build generator polynomial of degree ecLen
    std::vector<uint8_t> gen(ecLen + 1, 0);
    gen[0] = 1;
    for (int i = 0; i < ecLen; ++i) {
        const uint8_t root = gf().exp[i];
        for (int j = i + 1; j >= 1; --j)
            gen[j] = static_cast<uint8_t>(gen[j] ^ gf().mul(gen[j - 1], root));
    }

    std::vector<uint8_t> rem(ecLen, 0);
    for (int i = 0; i < dataLen; ++i) {
        const uint8_t factor = static_cast<uint8_t>(data[i] ^ rem[0]);
        for (int j = 0; j < ecLen - 1; ++j)
            rem[j] = static_cast<uint8_t>(rem[j + 1] ^ gf().mul(gen[j + 1], factor));
        rem[ecLen - 1] = gf().mul(gen[ecLen], factor);
    }
    return rem;
}

// Version parameters for Error Correction Level L (Versions 1..10).
struct VersionSpec {
    int version;
    int totalCodewords;
    int ecPerBlock;
    int numBlocks;
    int byteCapacity;
};

constexpr VersionSpec kVersionSpecs[] = {
    {1, 26, 7, 1, 17},
    {2, 44, 10, 1, 32},
    {3, 70, 15, 1, 53},
    {4, 100, 20, 1, 78},
    {5, 134, 26, 1, 106},
    {6, 172, 18, 2, 134},
    {7, 196, 20, 2, 154},
    {8, 242, 24, 2, 192},
    {9, 292, 30, 2, 230},
    {10, 346, 18, 4, 271},
};

std::vector<int> alignmentCenters(int version) {
    if (version <= 1)
        return {};
    static const std::array<std::vector<int>, 11> kTable = {
        std::vector<int>{},
        std::vector<int>{},
        std::vector<int>{6, 18},
        std::vector<int>{6, 22},
        std::vector<int>{6, 26},
        std::vector<int>{6, 30},
        std::vector<int>{6, 34},
        std::vector<int>{6, 22, 38},
        std::vector<int>{6, 24, 42},
        std::vector<int>{6, 26, 46},
        std::vector<int>{6, 28, 50},
    };
    return kTable[version];
}

void appendBits(std::vector<uint8_t> &bits, uint32_t value, int count) {
    for (int i = count - 1; i >= 0; --i)
        bits.push_back(static_cast<uint8_t>((value >> i) & 1u));
}

int computeFormatBits(int mask) {
    // EC Level L = 01 (binary)
    const int data = (0b01 << 3) | (mask & 0x7);
    int rem = data;
    for (int i = 0; i < 10; ++i)
        rem = (rem << 1) ^ ((rem >> 9) * 0x537);
    return ((data << 10) | rem) ^ 0x5412;
}

int computeVersionBits(int version) {
    int rem = version;
    for (int i = 0; i < 12; ++i)
        rem = (rem << 1) ^ ((rem >> 11) * 0x1f25);
    return (version << 12) | rem;
}

} // namespace

QrMatrix QrMatrix::encode(const QString &text) {
    const QByteArray payload = text.toUtf8();
    if (payload.isEmpty() || payload.size() > 271)
        return {};

    const VersionSpec *spec = nullptr;
    for (const auto &s : kVersionSpecs) {
        if (payload.size() <= s.byteCapacity) {
            spec = &s;
            break;
        }
    }
    if (!spec)
        return {};

    const int ver = spec->version;
    const int size = ver * 4 + 17;
    const int totalDataCodewords = spec->totalCodewords - spec->ecPerBlock * spec->numBlocks;

    // 1. Build Byte-mode bit stream
    std::vector<uint8_t> bits;
    bits.reserve(static_cast<size_t>(totalDataCodewords) * 8);
    appendBits(bits, 0b0100, 4); // Byte mode indicator
    appendBits(bits, static_cast<uint32_t>(payload.size()), ver <= 9 ? 8 : 16);
    for (unsigned char c : payload)
        appendBits(bits, c, 8);

    const int maxBits = totalDataCodewords * 8;
    const int term = std::min(4, maxBits - static_cast<int>(bits.size()));
    appendBits(bits, 0, term);
    while (bits.size() % 8 != 0)
        bits.push_back(0);

    std::vector<uint8_t> dataCw;
    dataCw.reserve(totalDataCodewords);
    for (size_t i = 0; i < bits.size(); i += 8) {
        uint8_t b = 0;
        for (int j = 0; j < 8; ++j)
            b = static_cast<uint8_t>((b << 1) | bits[i + j]);
        dataCw.push_back(b);
    }
    const uint8_t padBytes[2] = {0xec, 0x11};
    int padIdx = 0;
    while (static_cast<int>(dataCw.size()) < totalDataCodewords)
        dataCw.push_back(padBytes[(padIdx++) & 1]);

    // 2. Split into RS blocks and interleave data + EC codewords
    const int numBlocks = spec->numBlocks;
    const int shortBlocks = numBlocks - (spec->totalCodewords % numBlocks);
    const int shortBlockTotal = spec->totalCodewords / numBlocks;
    const int shortDataLen = shortBlockTotal - spec->ecPerBlock;

    std::vector<std::vector<uint8_t>> dataBlocks(numBlocks);
    std::vector<std::vector<uint8_t>> ecBlocks(numBlocks);
    int offset = 0;
    for (int b = 0; b < numBlocks; ++b) {
        const int dLen = shortDataLen + (b >= shortBlocks ? 1 : 0);
        dataBlocks[b].assign(dataCw.begin() + offset, dataCw.begin() + offset + dLen);
        ecBlocks[b] = rsComputeRemainder(dataBlocks[b].data(), dLen, spec->ecPerBlock);
        offset += dLen;
    }

    std::vector<uint8_t> allCw;
    allCw.reserve(spec->totalCodewords);
    const int maxDataLen = shortDataLen + (shortBlocks < numBlocks ? 1 : 0);
    for (int i = 0; i < maxDataLen; ++i) {
        for (int b = 0; b < numBlocks; ++b) {
            if (i < static_cast<int>(dataBlocks[b].size()))
                allCw.push_back(dataBlocks[b][i]);
        }
    }
    for (int i = 0; i < spec->ecPerBlock; ++i) {
        for (int b = 0; b < numBlocks; ++b)
            allCw.push_back(ecBlocks[b][i]);
    }

    // 3. Place function patterns
    QByteArray mods(size * size, 0);
    QByteArray isFunc(size * size, 0);

    auto setFunc = [&](int x, int y, bool dark) {
        if (x < 0 || y < 0 || x >= size || y >= size)
            return;
        mods[y * size + x] = dark ? 1 : 0;
        isFunc[y * size + x] = 1;
    };

    auto drawFinder = [&](int cx, int cy) {
        for (int dy = -4; dy <= 4; ++dy) {
            for (int dx = -4; dx <= 4; ++dx) {
                const int d = std::max(std::abs(dx), std::abs(dy));
                const bool dark = (d != 2 && d != 4);
                setFunc(cx + dx, cy + dy, dark);
            }
        }
    };
    drawFinder(3, 3);
    drawFinder(size - 4, 3);
    drawFinder(3, size - 4);

    // Timing patterns
    for (int i = 0; i < size; ++i) {
        if (!isFunc[6 * size + i])
            setFunc(i, 6, (i % 2) == 0);
        if (!isFunc[i * size + 6])
            setFunc(6, i, (i % 2) == 0);
    }

    // Alignment patterns
    const auto centers = alignmentCenters(ver);
    for (int cy : centers) {
        for (int cx : centers) {
            if ((cx == 6 && cy == 6) || (cx == 6 && cy == size - 7) || (cx == size - 7 && cy == 6))
                continue;
            for (int dy = -2; dy <= 2; ++dy) {
                for (int dx = -2; dx <= 2; ++dx)
                    setFunc(cx + dx, cy + dy, std::max(std::abs(dx), std::abs(dy)) != 1);
            }
        }
    }

    // Reserve format & dark module
    for (int i = 0; i <= 5; ++i)
        setFunc(8, i, false);
    setFunc(8, 7, false);
    setFunc(8, 8, false);
    setFunc(7, 8, false);
    for (int i = 9; i < 15; ++i)
        setFunc(14 - i, 8, false);
    for (int i = 0; i < 8; ++i)
        setFunc(size - 1 - i, 8, false);
    for (int i = 8; i < 15; ++i)
        setFunc(8, size - 15 + i, false);
    setFunc(8, size - 8, true); // Dark module

    // Version info for Version >= 7
    if (ver >= 7) {
        const int vbits = computeVersionBits(ver);
        for (int i = 0; i < 18; ++i) {
            const bool bit = ((vbits >> i) & 1) != 0;
            const int a = size - 11 + (i % 3);
            const int b = i / 3;
            setFunc(a, b, bit);
            setFunc(b, a, bit);
        }
    }

    // 4. Zigzag data placement
    int bitIdx = 0;
    const int totalBits = static_cast<int>(allCw.size()) * 8;
    for (int right = size - 1; right >= 1; right -= 2) {
        if (right == 6)
            right = 5;
        for (int vert = 0; vert < size; ++vert) {
            for (int j = 0; j < 2; ++j) {
                const int x = right - j;
                const bool upward = (((right + 1) & 2) == 0);
                const int y = upward ? (size - 1 - vert) : vert;
                if (!isFunc[y * size + x] && bitIdx < totalBits) {
                    const uint8_t cw = allCw[bitIdx >> 3];
                    const bool dark = ((cw >> (7 - (bitIdx & 7))) & 1) != 0;
                    mods[y * size + x] = dark ? 1 : 0;
                    ++bitIdx;
                }
            }
        }
    }

    // 5. Apply Mask 0 ((x + y) % 2 == 0) — simple, clean, universally readable
    const int mask = 0;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            if (!isFunc[y * size + x] && ((x + y) % 2 == 0))
                mods[y * size + x] ^= 1;
        }
    }

    // Write format bits for mask 0
    const int fbits = computeFormatBits(mask);
    auto writeFmt = [&](int idx, int x, int y) {
        mods[y * size + x] = ((fbits >> idx) & 1) ? 1 : 0;
    };
    for (int i = 0; i <= 5; ++i)
        writeFmt(i, 8, i);
    writeFmt(6, 8, 7);
    writeFmt(7, 8, 8);
    writeFmt(8, 7, 8);
    for (int i = 9; i < 15; ++i)
        writeFmt(i, 14 - i, 8);
    for (int i = 0; i < 8; ++i)
        writeFmt(i, size - 1 - i, 8);
    for (int i = 8; i < 15; ++i)
        writeFmt(i, 8, size - 15 + i);

    QrMatrix out;
    out.size = size;
    out.modules = mods;
    return out;
}

QVariantList QrMatrix::toVariantList() const {
    QVariantList list;
    list.reserve(modules.size());
    for (char c : modules)
        list.append(static_cast<int>(c));
    return list;
}
