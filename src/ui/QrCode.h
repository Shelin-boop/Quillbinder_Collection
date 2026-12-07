#pragma once
// 1.0 (card N4): QR codes, for Live Sync's invitations (the code of the link is shown as a QR code on every system and read
// by the tablet's camera). Through ZXing-C++ 3.1.1 (src/third_party/zxing-cpp, linked statically); a build without it
// (QB_ZXING off) has none: available() is false, encode() gives a null image and decode() "".
#include <QImage>
#include <QString>

namespace qb {
namespace qr {

bool available();
// the QR code of `text` (UTF-8) as a black-on-white picture, `module` pixels per module, with the quiet zone of 4 modules
// around it; a null image when the text is too long for a QR code or there is no ZXing
QImage encode(const QString &text, int module = 6);
// the text of a QR code found in the picture ("" when there is none); turned, mirrored-light and small codes are looked
// for too
QString decode(const QImage &image);
// a camera frame: made smaller first (the long side at most 1280 pixels), then read as decode() does
QString readFrame(const QImage &frame);

} // namespace qr
} // namespace qb
