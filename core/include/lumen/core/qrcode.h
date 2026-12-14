#pragma once

#include <QByteArray>
#include <QImage>
#include <QList>

namespace lumen::core {

// A small QR Code encoder: byte mode, error correction level M, versions 1 to
// 10 (up to 213 bytes), enough for the address phones open. The mask with the
// lowest penalty is used.
class QrCode
{
public:
    // The code for `data`; invalid (size 0) if it does not fit version 10.
    static QrCode encode(const QByteArray &data);

    int size() const { return m_size; }      // modules per side, 17 + 4 * version
    int version() const { return m_version; }
    int mask() const { return m_mask; }
    bool valid() const { return m_size > 0; }
    bool dark(int x, int y) const { return m_modules.at(y * m_size + x); }

    // The picture: one pixel per module plus a 4 module quiet zone, scaled by
    // `scale` (black on white).
    QImage toImage(int scale = 1) const;

    // Reed-Solomon error correction codewords for `data` (GF(256), 0x11D).
    static QByteArray errorCorrection(const QByteArray &data, int count);

private:
    int m_size = 0;
    int m_version = 0;
    int m_mask = 0;
    QList<bool> m_modules;
};

} // namespace lumen::core
