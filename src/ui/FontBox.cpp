#include "ui/FontBox.h"

#include "text/FontFaces.h"

#include <QGuiApplication>
#include <QLineEdit>

namespace qb {

namespace {
// Counts the changes of Qt's font list. It is connected before the first box is made, so it counts before any QFontComboBox fills its
// list anew: what the box signals while it does so is not the writer's choice.
int g_changes = 0;
QWidget *watched(QWidget *parent)
{
    static const bool once = [] {
        QObject::connect(qGuiApp, &QGuiApplication::fontDatabaseChanged, qGuiApp, [] { ++g_changes; });
        return true;
    }();
    Q_UNUSED(once)
    return parent;
}
} // namespace

FontBox::FontBox(QWidget *parent) : QFontComboBox(watched(parent)), m_family(currentFont().family()), m_seen(g_changes)
{
    connect(this, &QFontComboBox::currentFontChanged, this, [this](const QFont &f) { take(f.family()); });
    // the font that stands in for a missing one is current already for Qt: picking it tells nothing else
    connect(this, qOverload<int>(&QComboBox::activated), this, [this](int i) {
        if (i >= 0)
            take(itemText(i));
    });
    connect(qGuiApp, &QGuiApplication::fontDatabaseChanged, this, &FontBox::fontsChanged);
}

QString FontBox::shownName(const QString &family) { return fontfaces::isMissing(family) ? tr("%1 (missing)").arg(family) : family; }

QString FontBox::missingTip(const QString &family)
{
    return tr("%1 is not installed on this device. Text in it is shown in another font and keeps its own.").arg(family);
}

QString FontBox::typed() const
{
    const QString t = currentText().trimmed();
    return !isEditable() || t.isEmpty() || t == shownName(m_family) || (currentIndex() >= 0 && t == itemText(currentIndex())) ? m_family : t;
}

void FontBox::showIn(QComboBox *list, const QString &family)
{
    int i = family.isEmpty() ? 0 : -1;
    for (int k = 0; i < 0 && k < list->count(); ++k)
        if (list->itemData(k).toString().compare(family, Qt::CaseInsensitive) == 0)
            i = k;
    if (i < 0) {
        list->addItem(shownName(family), family);
        i = list->count() - 1;
    }
    list->setCurrentIndex(i);
    if (list->isEditable())
        list->setEditText(list->itemText(i));
}

QString FontBox::familyIn(const QComboBox *list)
{
    const int i = list->currentIndex();
    const QString t = list->currentText().trimmed();
    return i >= 0 && t == list->itemText(i) ? list->itemData(i).toString() : t;
}

void FontBox::take(const QString &family)
{
    if (m_quiet || m_seen != g_changes || family.isEmpty() || (family.compare(m_family, Qt::CaseInsensitive) == 0 && !m_missing))
        return;
    m_family = family;
    if (m_missing) {
        m_missing = false;
        setPlaceholderText(QString());
        setToolTip(m_plainTip);
    }
    emit familyChanged(m_family);
}

void FontBox::showMissing()
{
    const QString text = shownName(m_family);
    setCurrentIndex(-1);
    setPlaceholderText(text); // (a box that cannot be typed in)
    if (isEditable()) {
        setEditText(text);
        lineEdit()->setCursorPosition(0);
    }
}

void FontBox::setFamily(const QString &family)
{
    m_quiet = true;
    const bool was = m_missing;
    m_family = family.trimmed();
    m_missing = fontfaces::isMissing(m_family);
    if (m_missing) {
        if (!was)
            m_plainTip = toolTip();
        showMissing();
        setToolTip(missingTip(m_family));
    } else {
        if (was) {
            setPlaceholderText(QString());
            setToolTip(m_plainTip);
        }
        const QString here = fontfaces::resolve(m_family).family; // (a face name such as "SitkaTextItalic" shows its family)
        const QFont f(here.isEmpty() ? m_family : here);
        setCurrentFont(f);
        // (Qt does nothing for the font it holds already, though the box may show something else)
        const int i = findText(f.family(), Qt::MatchFixedString);
        if (i >= 0 && currentIndex() != i)
            setCurrentIndex(i);
        if (isEditable() && i >= 0 && currentText() != itemText(i))
            setEditText(itemText(i));
    }
    m_quiet = false;
}

void FontBox::clearFamily()
{
    m_quiet = true;
    if (m_missing) {
        m_missing = false;
        setPlaceholderText(QString());
        setToolTip(m_plainTip);
    }
    m_family.clear();
    setCurrentIndex(-1);
    if (isEditable())
        setEditText(QString());
    m_quiet = false;
}

// fonts were added: Qt filled the list anew and may have moved to another font; one that was missing may be here now
void FontBox::fontsChanged()
{
    // (0.111.0) the program ends: Qt empties its font list at the very end and tells the boxes, when it can no longer draw one. (Found on
    // a tablet by v018, whose windows stay open to the end: the program crashed there)
    if (QCoreApplication::closingDown())
        return;
    m_seen = g_changes;
    if (m_family.isEmpty())
        clearFamily();
    else
        setFamily(m_family);
}

} // namespace qb
