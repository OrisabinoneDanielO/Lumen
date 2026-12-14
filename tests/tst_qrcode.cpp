#include "lumen/core/qrcode.h"

#include <QTest>

#include <vector>

using lumen::core::QrCode;

namespace {

// Alignment pattern centres, version 2 to 10 (from the QR standard).
std::vector<int> centres(int version)
{
    static const std::vector<std::vector<int>> all = {{},           {6, 18},         {6, 22},         {6, 26}, {6, 30},
                                                      {6, 34},      {6, 22, 38},     {6, 24, 42},     {6, 26, 46},
                                                      {6, 28, 50}};
    return all[std::size_t(version - 1)];
}

// A reader written separately from the encoder: finds the function modules
// from the standard's layout, checks both copies of the format bits (BCH and
// the mask), unmasks, reads the codewords, takes out the interleaving and
// returns the byte-mode payload.
struct Reader
{
    const QrCode &qr;
    int n;
    std::vector<bool> fn;

    explicit Reader(const QrCode &code)
        : qr(code)
        , n(code.size())
        , fn(std::size_t(n * n), false)
    {
        const auto mark = [&](int x, int y) {
            if (x >= 0 && y >= 0 && x < n && y < n)
                fn[std::size_t(y * n + x)] = true;
        };
        for (int i = 0; i < n; ++i) {
            mark(6, i);
            mark(i, 6);
        }
        for (int i = 0; i < 9; ++i)
            for (int j = 0; j < 9; ++j) {
                mark(i, j);
                if (i < 8 && j < 9)
                    mark(n - 1 - i, j); // top right: 8 wide, 9 high
                if (i < 9 && j < 8)
                    mark(i, n - 1 - j); // bottom left: 9 wide, 8 high
            }
        const auto pos = centres(qr.version());
        for (std::size_t a = 0; a < pos.size(); ++a)
            for (std::size_t b = 0; b < pos.size(); ++b) {
                const bool corner = (a == 0 && b == 0) || (a == 0 && b + 1 == pos.size()) || (a + 1 == pos.size() && b == 0);
                if (corner)
                    continue;
                for (int dy = -2; dy <= 2; ++dy)
                    for (int dx = -2; dx <= 2; ++dx)
                        mark(pos[a] + dx, pos[b] + dy);
            }
        if (qr.version() >= 7)
            for (int i = 0; i < 6; ++i)
                for (int j = 0; j < 3; ++j) {
                    mark(n - 11 + j, i);
                    mark(i, n - 11 + j);
                }
    }

    static int bchRemainder(unsigned value, unsigned poly, int polyBits)
    {
        for (int i = 31 - polyBits; i >= 0; --i)
            if ((value >> (i + polyBits)) & 1u)
                value ^= poly << i;
        return int(value);
    }

    bool d(int x, int y) const { return qr.dark(x, y); }

    int formatBits(bool first) const
    {
        unsigned bits = 0;
        for (int i = 0; i < 15; ++i) {
            bool bit;
            if (first) {
                static const int xs[15] = {8, 8, 8, 8, 8, 8, 8, 8, 7, 5, 4, 3, 2, 1, 0};
                static const int ys[15] = {0, 1, 2, 3, 4, 5, 7, 8, 8, 8, 8, 8, 8, 8, 8};
                bit = d(xs[i], ys[i]);
            } else {
                bit = i < 8 ? d(n - 1 - i, 8) : d(8, n - 15 + i);
            }
            bits |= (bit ? 1u : 0u) << i;
        }
        return int(bits);
    }

    QByteArray read(int *maskOut, bool *ok) const
    {
        *ok = false;
        const int f1 = formatBits(true), f2 = formatBits(false);
        if (f1 != f2)
            return {};
        const unsigned format = unsigned(f1) ^ 0x5412u;
        if (bchRemainder(format, 0x537u, 10) != 0 || (format >> 13) != 0u) // level M is 00
            return {};
        const int mask = int((format >> 10) & 7u);
        *maskOut = mask;

        QByteArray raw;
        int bit = 0;
        quint8 current = 0;
        for (int right = n - 1; right >= 1; right -= 2) {
            if (right == 6)
                right = 5;
            for (int v = 0; v < n; ++v)
                for (int j = 0; j < 2; ++j) {
                    const int x = right - j;
                    const int y = (((right + 1) & 2) == 0) ? n - 1 - v : v;
                    if (fn[std::size_t(y * n + x)])
                        continue;
                    bool value = d(x, y);
                    const bool flip = mask == 0   ? (x + y) % 2 == 0
                                      : mask == 1 ? y % 2 == 0
                                      : mask == 2 ? x % 3 == 0
                                      : mask == 3 ? (x + y) % 3 == 0
                                      : mask == 4 ? (x / 3 + y / 2) % 2 == 0
                                      : mask == 5 ? x * y % 2 + x * y % 3 == 0
                                      : mask == 6 ? (x * y % 2 + x * y % 3) % 2 == 0
                                                  : ((x + y) % 2 + x * y % 3) % 2 == 0;
                    value = value != flip;
                    current = quint8((current << 1) | (value ? 1 : 0));
                    if (++bit % 8 == 0) {
                        raw.append(char(current));
                        current = 0;
                    }
                }
        }
        *ok = true;
        return raw;
    }
};

// Level M blocks for versions 1 to 10: {ec per block, blocks, data each, blocks2, data2}.
struct Blocks
{
    int ec, b1, d1, b2, d2;
};
constexpr Blocks blocksM[10] = {{10, 1, 16, 0, 0}, {16, 1, 28, 0, 0}, {26, 1, 44, 0, 0}, {18, 2, 32, 0, 0}, {24, 2, 43, 0, 0},
                                {16, 4, 27, 0, 0}, {18, 4, 31, 0, 0}, {22, 2, 38, 2, 39}, {22, 3, 36, 2, 37}, {26, 4, 43, 1, 44}};

// Reads the payload back and checks every block's error correction.
QByteArray decode(const QrCode &qr, QString *problem)
{
    const Reader reader(qr);
    int mask = 0;
    bool ok = false;
    const QByteArray raw = reader.read(&mask, &ok);
    if (!ok) {
        *problem = QStringLiteral("format information is not valid");
        return {};
    }
    if (mask != qr.mask()) {
        *problem = QStringLiteral("mask in the format bits differs");
        return {};
    }
    if (qr.version() >= 7) {
        unsigned bits = 0;
        for (int i = 0; i < 18; ++i)
            bits |= (qr.dark(qr.size() - 11 + i % 3, i / 3) ? 1u : 0u) << i;
        if ((bits >> 12) != unsigned(qr.version()) || Reader::bchRemainder(bits, 0x1F25u, 12) != 0) {
            *problem = QStringLiteral("version information is not valid");
            return {};
        }
    }
    const Blocks &spec = blocksM[qr.version() - 1];
    const int blocks = spec.b1 + spec.b2;
    std::vector<QByteArray> data(static_cast<std::size_t>(blocks)), ec(static_cast<std::size_t>(blocks));
    int at = 0;
    for (int i = 0; i < std::max(spec.d1, spec.d2); ++i)
        for (int b = 0; b < blocks; ++b)
            if (i < (b < spec.b1 ? spec.d1 : spec.d2))
                data[std::size_t(b)].append(raw[at++]);
    for (int i = 0; i < spec.ec; ++i)
        for (int b = 0; b < blocks; ++b)
            ec[std::size_t(b)].append(raw[at++]);
    QByteArray stream;
    for (int b = 0; b < blocks; ++b) {
        if (QrCode::errorCorrection(data[std::size_t(b)], spec.ec) != ec[std::size_t(b)]) {
            *problem = QStringLiteral("error correction does not match in block %1").arg(b);
            return {};
        }
        stream.append(data[std::size_t(b)]);
    }
    // 4 bits mode (0100), then the count (8 bits, 16 from version 10).
    const int countBits = qr.version() < 10 ? 8 : 16;
    unsigned header = 0;
    for (int i = 0; i < 4 + countBits; ++i)
        header = (header << 1) | ((quint8(stream[i / 8]) >> (7 - i % 8)) & 1u);
    if ((header >> countBits) != 4u) {
        *problem = QStringLiteral("not byte mode");
        return {};
    }
    const int count = int(header & ((1u << countBits) - 1u));
    QByteArray out;
    for (int k = 0; k < count; ++k) {
        unsigned byte = 0;
        for (int i = 0; i < 8; ++i) {
            const int pos = 4 + countBits + k * 8 + i;
            byte = (byte << 1) | ((quint8(stream[pos / 8]) >> (7 - pos % 8)) & 1u);
        }
        out.append(char(byte));
    }
    return out;
}

} // namespace

class TestQrCode : public QObject
{
    Q_OBJECT

private slots:
    // The worked example in the QR tutorials (HELLO WORLD, 1-M): the 10
    // error correction codewords for these 16 data codewords.
    void reedSolomonMatchesTheWorkedExample()
    {
        const QByteArray data = QByteArray::fromHex("205b0b78d172dc4d4340ec11ec11ec11");
        QCOMPARE(data.size(), 16);
        QCOMPARE(QrCode::errorCorrection(data, 10).toHex(), QByteArray("c4232777ebd7e7e25d17"));
    }

    void anAddressRoundTrips()
    {
        const QByteArray url = "http://192.168.1.20:8180/";
        const QrCode qr = QrCode::encode(url);
        QVERIFY(qr.valid());
        QCOMPARE(qr.version(), 2); // 25 bytes need version 2 at level M
        QCOMPARE(qr.size(), 25);
        QString problem;
        QCOMPARE(decode(qr, &problem), url);
        QVERIFY2(problem.isEmpty(), qPrintable(problem));
    }

    void everyVersionRoundTrips()
    {
        for (int length : {1, 14, 26, 42, 62, 84, 106, 122, 152, 180, 213}) {
            QByteArray data;
            for (int i = 0; i < length; ++i)
                data.append(char('A' + (i * 7 + length) % 58));
            const QrCode qr = QrCode::encode(data);
            QVERIFY2(qr.valid(), qPrintable(QString::number(length)));
            QString problem;
            const QByteArray back = decode(qr, &problem);
            QVERIFY2(problem.isEmpty(), qPrintable(QStringLiteral("%1 bytes (v%2): %3").arg(length).arg(qr.version()).arg(problem)));
            QCOMPARE(back, data);
        }
        QVERIFY(QrCode::encode(QByteArray(214, 'x')).size() == 0); // too long for version 10
    }

    void theFixedPatternsAreInPlace()
    {
        const QrCode qr = QrCode::encode("http://10.0.0.5:8180/");
        const int n = qr.size();
        // Finder pattern: 7x7 ring, 3x3 centre, light ring between.
        for (const auto &corner : {std::pair{0, 0}, std::pair{n - 7, 0}, std::pair{0, n - 7}}) {
            for (int y = 0; y < 7; ++y)
                for (int x = 0; x < 7; ++x) {
                    const bool edge = x == 0 || x == 6 || y == 0 || y == 6;
                    const bool centre = x >= 2 && x <= 4 && y >= 2 && y <= 4;
                    QCOMPARE(qr.dark(corner.first + x, corner.second + y), edge || centre);
                }
        }
        for (int i = 8; i < n - 8; ++i) {
            QCOMPARE(qr.dark(i, 6), i % 2 == 0); // timing
            QCOMPARE(qr.dark(6, i), i % 2 == 0);
        }
        QVERIFY(qr.dark(8, n - 8)); // the dark module
    }

    void theImageHasAQuietZone()
    {
        const QrCode qr = QrCode::encode("http://10.0.0.5:8180/");
        const QImage image = qr.toImage(3);
        QCOMPARE(image.width(), (qr.size() + 8) * 3);
        QCOMPARE(image.pixelColor(0, 0), QColor(Qt::white));
        QCOMPARE(image.pixelColor(4 * 3, 4 * 3), QColor(Qt::black)); // the first finder's corner
    }
};

QTEST_GUILESS_MAIN(TestQrCode)
#include "tst_qrcode.moc"
