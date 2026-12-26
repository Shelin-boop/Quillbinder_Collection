#pragma once
// A list of fonts that shows the font a text, a style or a setting really names (0.111.0). Qt's QFontComboBox shows, and gives back,
// the font that stands in for one that is not installed: the toolbar named the wrong font, and a window that was only confirmed with
// OK wrote the substitute into the project. This box keeps the name: a font this device does not have shows as "Name (missing)", and
// family() gives the name back as it was set until the writer picks another one.
#include <QFontComboBox>

namespace qb {

class FontBox : public QFontComboBox
{
    Q_OBJECT
public:
    explicit FontBox(QWidget *parent = nullptr);
    // shows the family (also one that is not installed); no signal
    void setFamily(const QString &family);
    // the family as it was set, or the one that was picked
    QString family() const { return m_family; }
    // the same for a box that can be typed in: a name typed by hand counts
    QString typed() const;
    bool isMissing() const { return m_missing; }
    // shows nothing (several fonts in the selection, or no text)
    void clearFamily();
    // "Name (missing)"; the name itself for a font that is here
    static QString shownName(const QString &family);
    static QString missingTip(const QString &family);
    // For a plain list of fonts (entries with the family as their data, the first one "none"): shows the family, adding it when it is
    // not installed; and what the list says, also a name typed by hand
    static void showIn(QComboBox *list, const QString &family);
    static QString familyIn(const QComboBox *list);

signals:
    // the writer picked another font (or a caller used QFontComboBox::setCurrentFont)
    void familyChanged(const QString &family);

private:
    void take(const QString &family);
    void showMissing();
    void fontsChanged();
    QString m_family, m_plainTip;
    bool m_missing = false, m_quiet = false;
    int m_seen; // the changes of the font list this box has followed
};

} // namespace qb
