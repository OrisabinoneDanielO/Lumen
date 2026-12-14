#include "lumen/core/qrcode.h"

#include <QPainter>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <vector>

namespace lumen::core {

namespace {

// Level M: error correction codewords per block, and the blocks as
// {count, data codewords each} for up to two groups (versions 1 to 10).
struct Spec
{
    int ecPerBlock;
    int blocks1, data1;
    int blocks2, data2;
};
constexpr Spec specs[10] = {
    {10, 1, 16, 0, 0}, {16, 1, 28, 0, 0}, {26, 1, 44, 0, 0}, {18, 2, 32, 0, 0}, {24, 2, 43, 0, 0},
    {16, 4, 27, 0, 0}, {18, 4, 31, 0, 0}, {22, 2, 38, 2, 39}, {22, 3, 36, 2, 37}, {26, 4, 43, 1, 44},
};
// Alignment pattern centres (version 2 and up).
const std::array<std::array<int, 3>, 10> alignment = {{{0, 0, 0}, {6, 18, 0}, {6, 22, 0}, {6, 26, 0}, {6, 30, 0},
                                                        {6, 34, 0}, {6, 22, 38}, {6, 24, 42}, {6, 26, 46}, {6, 28, 50}}};

int dataCodewords(int version)
{
    const Spec &s = specs[version - 1];
    return s.blocks1 * s.data1 + s.blocks2 * s.data2;
}

struct Tables
{
    std::array<quint8, 256> exp{};
    std::array<quint8, 256> log{};
    Tables()
    {
        int x = 1;
        for (int i = 0; i < 255; ++i) {
            exp[i] = quint8(x);
            log[x] = quint8(i);
            x <<= 1;
            if (x & 0x100)
                x ^= 0x11D;
        }
        exp[255] = exp[0];
    }
};
const Tables &tables()
{
    static const Tables t;
    return t;
}
quint8 multiply(quint8 a, quint8 b)
{
    if (!a || !b)
        return 0;
    return tables().exp[(tables().log[a] + tables().log[b]) % 255];
}

class Bits
{
public:
    void append(quint32 value, int count)
    {
        for (int i = count - 1; i >= 0; --i)
            m_bits.push_back(((value >> i) & 1) != 0);
    }
    int size() const { return int(m_bits.size()); }
    QByteArray bytes() const
    {
        QByteArray out(qsizetype((m_bits.size() + 7) / 8), 0);
        for (std::size_t i = 0; i < m_bits.size(); ++i)
            if (m_bits[i])
                out[qsizetype(i / 8)] = char(quint8(out[qsizetype(i / 8)]) | (0x80 >> (i % 8)));
        return out;
    }

private:
    std::vector<bool> m_bits;
};

class Grid
{
public:
    explicit Grid(int version)
        : m_size(17 + 4 * version)
        , m_dark(std::size_t(m_size) * std::size_t(m_size), false)
        , m_function(std::size_t(m_size) * std::size_t(m_size), false)
    {
        // Timing patterns, finders with separators, alignment, version info.
        for (int i = 0; i < m_size; ++i) {
            set(6, i, i % 2 == 0, true);
            set(i, 6, i % 2 == 0, true);
        }
        finder(3, 3);
        finder(m_size - 4, 3);
        finder(3, m_size - 4);
        if (version >= 2) {
            const auto &pos = alignment[std::size_t(version - 1)];
            const int n = pos[2] ? 3 : 2;
            for (int a = 0; a < n; ++a) {
                for (int b = 0; b < n; ++b) {
                    if ((a == 0 && b == 0) || (a == 0 && b == n - 1) || (a == n - 1 && b == 0))
                        continue;
                    for (int dy = -2; dy <= 2; ++dy)
                        for (int dx = -2; dx <= 2; ++dx)
                            set(pos[std::size_t(a)] + dx, pos[std::size_t(b)] + dy,
                                std::max(std::abs(dx), std::abs(dy)) != 1, true);
                }
            }
        }
        reserveFormat();
        if (version >= 7) {
            quint32 rem = quint32(version);
            for (int i = 0; i < 12; ++i)
                rem = (rem << 1) ^ ((rem >> 11) * 0x1F25);
            const quint32 bits = (quint32(version) << 12) | rem;
            for (int i = 0; i < 18; ++i) {
                const bool bit = ((bits >> i) & 1) != 0;
                const int a = m_size - 11 + i % 3, b = i / 3;
                set(a, b, bit, true);
                set(b, a, bit, true);
            }
        }
    }

    int size() const { return m_size; }
    bool dark(int x, int y) const { return m_dark[index(x, y)]; }
    void set(int x, int y, bool dark, bool function = false)
    {
        m_dark[index(x, y)] = dark;
        if (function)
            m_function[index(x, y)] = true;
    }
    bool isFunction(int x, int y) const { return m_function[index(x, y)]; }

    void placeData(const QByteArray &codewords)
    {
        int bit = 0;
        const int total = int(codewords.size()) * 8;
        for (int right = m_size - 1; right >= 1; right -= 2) {
            if (right == 6)
                right = 5;
            for (int v = 0; v < m_size; ++v) {
                for (int j = 0; j < 2; ++j) {
                    const int x = right - j;
                    const bool upward = ((right + 1) & 2) == 0;
                    const int y = upward ? m_size - 1 - v : v;
                    if (isFunction(x, y))
                        continue;
                    if (bit < total) {
                        m_dark[index(x, y)] = ((quint8(codewords[bit / 8]) >> (7 - bit % 8)) & 1) != 0;
                        ++bit;
                    }
                }
            }
        }
    }

    void applyMask(int mask)
    {
        for (int y = 0; y < m_size; ++y) {
            for (int x = 0; x < m_size; ++x) {
                bool flip = false;
                switch (mask) {
                case 0: flip = (x + y) % 2 == 0; break;
                case 1: flip = y % 2 == 0; break;
                case 2: flip = x % 3 == 0; break;
                case 3: flip = (x + y) % 3 == 0; break;
                case 4: flip = (x / 3 + y / 2) % 2 == 0; break;
                case 5: flip = x * y % 2 + x * y % 3 == 0; break;
                case 6: flip = (x * y % 2 + x * y % 3) % 2 == 0; break;
                default: flip = ((x + y) % 2 + x * y % 3) % 2 == 0; break;
                }
                if (flip && !isFunction(x, y))
                    m_dark[index(x, y)] = !m_dark[index(x, y)];
            }
        }
    }

    // Level M is 00; the 15 bits are BCH protected and XORed with 0x5412.
    void drawFormat(int mask)
    {
        const quint32 data = quint32(mask);
        quint32 rem = data;
        for (int i = 0; i < 10; ++i)
            rem = (rem << 1) ^ ((rem >> 9) * 0x537);
        const quint32 bits = ((data << 10) | rem) ^ 0x5412;
        const auto bit = [&](int i) { return ((bits >> i) & 1) != 0; };
        for (int i = 0; i <= 5; ++i)
            set(8, i, bit(i), true);
        set(8, 7, bit(6), true);
        set(8, 8, bit(7), true);
        set(7, 8, bit(8), true);
        for (int i = 9; i < 15; ++i)
            set(14 - i, 8, bit(i), true);
        for (int i = 0; i < 8; ++i)
            set(m_size - 1 - i, 8, bit(i), true);
        for (int i = 8; i < 15; ++i)
            set(8, m_size - 15 + i, bit(i), true);
        set(8, m_size - 8, true, true); // the always-dark module
    }

    int penalty() const
    {
        int result = 0;
        const int n = m_size;
        static const bool p1[11] = {true, false, true, true, true, false, true, false, false, false, false};
        static const bool p2[11] = {false, false, false, false, true, false, true, true, true, false, true};
        const std::size_t cells = static_cast<std::size_t>(n);
        std::vector<bool> line(cells, false);
        for (int pass = 0; pass < 2; ++pass) {
            for (int a = 0; a < n; ++a) {
                for (int b = 0; b < n; ++b)
                    line[std::size_t(b)] = pass == 0 ? dark(b, a) : dark(a, b);
                int run = 1;
                for (int b = 1; b < n; ++b) {
                    if (line[std::size_t(b)] == line[std::size_t(b - 1)]) {
                        ++run;
                        if (run == 5)
                            result += 3;
                        else if (run > 5)
                            ++result;
                    } else {
                        run = 1;
                    }
                }
                for (int b = 0; b + 11 <= n; ++b) {
                    bool m1 = true, m2 = true;
                    for (int k = 0; k < 11; ++k) {
                        m1 = m1 && line[std::size_t(b + k)] == p1[k];
                        m2 = m2 && line[std::size_t(b + k)] == p2[k];
                    }
                    result += (m1 ? 40 : 0) + (m2 ? 40 : 0);
                }
            }
        }
        for (int y = 0; y + 1 < n; ++y)
            for (int x = 0; x + 1 < n; ++x)
                if (dark(x, y) == dark(x + 1, y) && dark(x, y) == dark(x, y + 1) && dark(x, y) == dark(x + 1, y + 1))
                    result += 3;
        int darkCount = 0;
        for (bool d : m_dark)
            darkCount += d ? 1 : 0;
        const int percent = darkCount * 100 / (n * n);
        result += std::abs(percent - 50) / 5 * 10;
        return result;
    }

private:
    std::size_t index(int x, int y) const { return std::size_t(y) * std::size_t(m_size) + std::size_t(x); }
    void finder(int cx, int cy)
    {
        for (int dy = -4; dy <= 4; ++dy) {
            for (int dx = -4; dx <= 4; ++dx) {
                const int x = cx + dx, y = cy + dy;
                if (x < 0 || y < 0 || x >= m_size || y >= m_size)
                    continue;
                const int d = std::max(std::abs(dx), std::abs(dy));
                set(x, y, d != 2 && d != 4, true);
            }
        }
    }
    // The format information's places are kept from data (the timing
    // modules that cross them stay as they are).
    void reserveFormat()
    {
        for (int i = 0; i < 9; ++i) {
            m_function[index(8, i)] = true;
            m_function[index(i, 8)] = true;
        }
        for (int i = 0; i < 8; ++i) {
            m_function[index(m_size - 1 - i, 8)] = true;
            m_function[index(8, m_size - 1 - i)] = true;
        }
    }

    int m_size;
    std::vector<bool> m_dark;
    std::vector<bool> m_function;
};

} // namespace

QByteArray QrCode::errorCorrection(const QByteArray &data, int count)
{
    // Generator polynomial (x - a^0)(x - a^1)...(x - a^(count-1)).
    QByteArray generator(count, 0);
    generator[count - 1] = 1;
    quint8 root = 1;
    for (int i = 0; i < count; ++i) {
        for (int j = 0; j < count; ++j) {
            generator[j] = char(multiply(quint8(generator[j]), root));
            if (j + 1 < count)
                generator[j] = char(quint8(generator[j]) ^ quint8(generator[j + 1]));
        }
        root = multiply(root, 2);
    }
    QByteArray result(count, 0);
    for (char byte : data) {
        const quint8 factor = quint8(byte) ^ quint8(result[0]);
        result.remove(0, 1);
        result.append(char(0));
        for (int i = 0; i < count; ++i)
            result[i] = char(quint8(result[i]) ^ multiply(quint8(generator[i]), factor));
    }
    return result;
}

QrCode QrCode::encode(const QByteArray &data)
{
    QrCode code;
    int version = 0;
    for (int v = 1; v <= 10; ++v) {
        const int countBits = v < 10 ? 8 : 16;
        if (4 + countBits + int(data.size()) * 8 <= dataCodewords(v) * 8) {
            version = v;
            break;
        }
    }
    if (version == 0)
        return code;

    const int capacity = dataCodewords(version) * 8;
    Bits bits;
    bits.append(0x4, 4); // byte mode
    bits.append(quint32(data.size()), version < 10 ? 8 : 16);
    for (char byte : data)
        bits.append(quint8(byte), 8);
    bits.append(0, std::min(4, capacity - bits.size()));
    bits.append(0, (8 - bits.size() % 8) % 8);
    QByteArray codewords = bits.bytes();
    for (quint8 pad = 0xEC; int(codewords.size()) < dataCodewords(version); pad ^= 0xEC ^ 0x11)
        codewords.append(char(pad));

    // Split into blocks, add each one's error correction, interleave.
    const Spec &spec = specs[version - 1];
    QList<QByteArray> dataBlocks, ecBlocks;
    int offset = 0;
    for (int b = 0; b < spec.blocks1 + spec.blocks2; ++b) {
        const int length = b < spec.blocks1 ? spec.data1 : spec.data2;
        dataBlocks.append(codewords.mid(offset, length));
        ecBlocks.append(errorCorrection(dataBlocks.last(), spec.ecPerBlock));
        offset += length;
    }
    QByteArray all;
    for (int i = 0; i < std::max(spec.data1, spec.data2); ++i)
        for (const QByteArray &block : dataBlocks)
            if (i < block.size())
                all.append(block[i]);
    for (int i = 0; i < spec.ecPerBlock; ++i)
        for (const QByteArray &block : ecBlocks)
            all.append(block[i]);

    Grid grid(version);
    grid.placeData(all);
    int bestMask = 0, bestPenalty = -1;
    for (int mask = 0; mask < 8; ++mask) {
        grid.applyMask(mask);
        grid.drawFormat(mask);
        const int penalty = grid.penalty();
        if (bestPenalty < 0 || penalty < bestPenalty) {
            bestPenalty = penalty;
            bestMask = mask;
        }
        grid.applyMask(mask); // undo
    }
    grid.applyMask(bestMask);
    grid.drawFormat(bestMask);

    code.m_version = version;
    code.m_mask = bestMask;
    code.m_size = grid.size();
    for (int y = 0; y < code.m_size; ++y)
        for (int x = 0; x < code.m_size; ++x)
            code.m_modules.append(grid.dark(x, y));
    return code;
}

QImage QrCode::toImage(int scale) const
{
    if (!valid())
        return {};
    const int quiet = 4;
    const int side = (m_size + 2 * quiet) * scale;
    QImage image(side, side, QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    for (int y = 0; y < m_size; ++y)
        for (int x = 0; x < m_size; ++x)
            if (dark(x, y))
                painter.fillRect((x + quiet) * scale, (y + quiet) * scale, scale, scale, Qt::black);
    return image;
}

} // namespace lumen::core
