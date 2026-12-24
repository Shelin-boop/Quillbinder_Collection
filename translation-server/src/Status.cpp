#include "Status.h"

#include <QColor>
#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

namespace qbts {

QColor statusColor(Status status, int step)
{
    switch (status) {
    case Status::Off: return QColor(0x8a, 0x8a, 0x8a);
    case Status::Setup: return QColor(0xf0, 0xb4, 0x00);
    case Status::On: return QColor(0x2e, 0xb8, 0x4a);
    case Status::Working: return step ? QColor(0x9a, 0xdc, 0xff) : QColor(0x00, 0x8c, 0xff);
    case Status::Problem: return QColor(0xe0, 0x32, 0x32);
    }
    return QColor();
}

QIcon statusIcon(Status status, int step)
{
    static QSvgRenderer picture(QStringLiteral(":/server/quillbinder-translation-server.svg"));
    QIcon icon;
    for (const int size : {16, 22, 24, 32, 44, 48, 64, 128}) {
        QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        picture.render(&p, QRectF(0, 0, size, size));
        p.end();
        if (status == Status::Off) {   // (gray and paler: off is seen without knowing what the dot means)
            for (int y = 0; y < size; ++y) {
                auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
                for (int x = 0; x < size; ++x) {
                    const int g = qGray(line[x]), a = qAlpha(line[x]);
                    line[x] = qRgba(g * 6 / 10, g * 6 / 10, g * 6 / 10, a * 6 / 10);
                }
            }
        }
        p.begin(&image);
        p.setRenderHint(QPainter::Antialiasing);
        const double d = size * 0.46, at = size - d - size * 0.01;
        p.setPen(QPen(Qt::white, qMax(1.0, size * 0.05)));
        p.setBrush(statusColor(status, step));
        p.drawEllipse(QRectF(at, at, d, d));
        p.end();
        icon.addPixmap(QPixmap::fromImage(image));
    }
    return icon;
}

} // namespace qbts
