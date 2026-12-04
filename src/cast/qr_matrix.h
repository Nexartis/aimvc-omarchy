#pragma once

#include <QByteArray>
#include <QString>
#include <QVariantList>

// Lightweight zero-dependency ISO/IEC 18004 Byte-mode QR Code generator
// (Error Correction Level L, Versions 1..10, up to 271 UTF-8 bytes).
// Used to render razor-sharp scannable LAN Cast QR codes directly in QML.
class QrMatrix {
public:
    int size = 0;
    QByteArray modules; // size * size bytes: 1 = dark, 0 = light

    bool isValid() const { return size > 0 && modules.size() == size * size; }
    bool at(int x, int y) const { return isValid() && modules.at(y * size + x) != 0; }

    // Encode UTF-8 text into a QR matrix. Returns invalid QrMatrix if too long.
    static QrMatrix encode(const QString &text);

    // Flat 0/1 integer list for fast QML Canvas rendering.
    QVariantList toVariantList() const;
};
