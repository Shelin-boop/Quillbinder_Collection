#include "ui/DiffHtml.h"

namespace qb {

namespace {

// what is the same, without its middle: cut at the ends of paragraphs
QString shortened(const QString &t, int around, bool first, bool last)
{
    static const QString gap = QStringLiteral("[...]");
    // the end of what stays before the gap, the start of what stays after it
    qsizetype head = 0, tail = t.size();
    if (!first) {
        head = t.indexOf(QLatin1Char('\n'), qMin<qsizetype>(around, t.size()));
        head = head < 0 ? t.size() : head + 1;
    }
    if (!last) {
        const qsizetype from = t.size() - around;
        tail = from <= 0 ? 0 : t.lastIndexOf(QLatin1Char('\n'), from) + 1;
    }
    if (tail - head <= around)
        return t;
    return t.left(head) + gap + (last ? QString() : QStringLiteral("\n")) + t.mid(tail);
}

} // namespace

QString diffHtml(const QList<DiffOp> &ops, int around)
{
    QString html = QStringLiteral("<div style=\"white-space: pre-wrap;\">");
    for (qsizetype i = 0; i < ops.size(); ++i) {
        const DiffOp &op = ops.at(i);
        QString t = op.text;
        if (around >= 0 && op.type == DiffOp::Equal)
            t = shortened(t, around, i == 0, i == ops.size() - 1);
        t = t.toHtmlEscaped();
        t.replace(QLatin1Char('\n'), QLatin1String("<br>"));
        switch (op.type) {
        case DiffOp::Equal: html += t; break;
        case DiffOp::Insert: html += QStringLiteral("<span style=\"color:#1a5fd0; text-decoration:underline;\">%1</span>").arg(t); break;
        case DiffOp::Delete: html += QStringLiteral("<span style=\"color:#c02020; text-decoration:line-through;\">%1</span>").arg(t); break;
        }
    }
    return html + QStringLiteral("</div>");
}

} // namespace qb
