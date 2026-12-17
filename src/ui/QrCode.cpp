// QR codes through ZXing-C++: see QrCode.h. (Compiled as C++20 with ZXing's headers; CMakeLists.txt.)
#include "ui/QrCode.h"

#include <cstring>

#ifdef QB_HAVE_ZXING
#include <BarcodeFormat.h>
#include <CreateBarcode.h>
#include <ReadBarcode.h>
#include <WriteBarcode.h>
#endif

namespace qb {
namespace qr {

#ifdef QB_HAVE_ZXING

bool available() { return true; }

QImage encode(const QString &text, int module)
{
    if (text.isEmpty() || module < 1 || module > 64)
        return QImage();
    try {
        const QByteArray utf8 = text.toUtf8();
        const ZXing::Barcode code = ZXing::CreateBarcodeFromText(std::string_view(utf8.constData(), size_t(utf8.size())),
                                                                 ZXing::CreatorOptions(ZXing::BarcodeFormat::QRCode));
        if (!code.isValid())
            return QImage();
        const ZXing::Image img = ZXing::WriteBarcodeToImage(code, ZXing::WriterOptions().scale(module).addQuietZones(true));
        if (img.width() <= 0 || img.height() <= 0 || img.format() != ZXing::ImageFormat::Lum)
            return QImage();
        QImage out(img.width(), img.height(), QImage::Format_Grayscale8);
        for (int y = 0; y < img.height(); ++y)
            std::memcpy(out.scanLine(y), img.data(0, y), size_t(img.width()));
        return out;
    } catch (...) { // (too long for a QR code, or no memory)
        return QImage();
    }
}

QString decode(const QImage &image)
{
    if (image.isNull())
        return QString();
    const QImage grey = image.convertToFormat(QImage::Format_Grayscale8);
    try {
        ZXing::ReaderOptions opts;
        opts.setFormats(ZXing::BarcodeFormat::QRCode);
        opts.setTryHarder(true);
        opts.setTryRotate(true);
        opts.setTryInvert(true);
        const ZXing::ImageView view(grey.constBits(), grey.width(), grey.height(), ZXing::ImageFormat::Lum, int(grey.bytesPerLine()));
        for (const ZXing::Barcode &b : ZXing::ReadBarcodes(view, opts))
            if (b.isValid()) {
                const std::string t = b.text();
                return QString::fromUtf8(t.data(), qsizetype(t.size()));
            }
    } catch (...) {
    }
    return QString();
}

QString readFrame(const QImage &frame)
{
    if (frame.isNull())
        return QString();
    const int side = qMax(frame.width(), frame.height());
    return decode(side > 1280 ? frame.scaled(frame.size() * (1280.0 / side), Qt::KeepAspectRatio, Qt::SmoothTransformation) : frame);
}

#else

bool available() { return false; }
QString readFrame(const QImage &) { return QString(); }
QImage encode(const QString &, int) { return QImage(); }
QString decode(const QImage &) { return QString(); }

#endif

} // namespace qr
} // namespace qb
