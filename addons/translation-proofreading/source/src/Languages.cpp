#include "Languages.h"

#include <QCoreApplication>
#include <QHash>
#include <QRegularExpression>
#include <QSet>

namespace tp {

// the names of the languages in English, marked for the translation files (languageName() shows them in the add-on's language)
static const char *const kNames[] = {
    QT_TRANSLATE_NOOP("tp::Languages", "English"),   QT_TRANSLATE_NOOP("tp::Languages", "German")};

const QList<Language> &languages()
{
    static const QList<Language> list{
        {QStringLiteral("en"), QStringLiteral("English"), QStringLiteral("English")},
        {QStringLiteral("de"), QStringLiteral("German"), QStringLiteral("Deutsch")},
    };
    return list;
}

bool isLanguage(const QString &code)
{
    for (const Language &l : languages())
        if (l.code == code)
            return true;
    return false;
}

QString languageName(const QString &code)
{
    const QList<Language> &all = languages();
    for (int i = 0; i < all.size(); ++i)
        if (all.at(i).code == code)
            return QCoreApplication::translate("tp::Languages", kNames[i]);
    return code;
}

QString nativeName(const QString &code)
{
    for (const Language &l : languages())
        if (l.code == code)
            return l.native;
    return code;
}

QString languageLabel(const QString &code)
{
    const QString native = nativeName(code), name = languageName(code);
    return native == name ? name : QStringLiteral("%1 (%2)").arg(native, name);
}

QStringList languageCodes()
{
    QStringList out;
    for (const Language &l : languages())
        out << l.code;
    return out;
}

namespace {

// The most frequent words that tell a language from the others (no word is in a list that another language also uses much).
const QHash<QString, QSet<QString>> &clueWords()
{
    static const QHash<QString, QSet<QString>> words = [] {
        auto set = [](const char *list) {
            QSet<QString> s;
            for (const QString &w : QString::fromUtf8(list).split(QLatin1Char(' '), Qt::SkipEmptyParts))
                s.insert(w);
            return s;
        };
        QHash<QString, QSet<QString>> h;
        h.insert(QStringLiteral("en"), set("the and of to is that it was for on are with as his they be this have from or had by not but "
                                           "what were when we there can an your which their said if will each about how up out them she "
                                           "would other into has more her like him could been its who now my did only than you he i was "
                                           "don't i'm it's didn't"));
        h.insert(QStringLiteral("de"), set("der die das und ist nicht ein eine einen einem einer mit von zu den dem des auf für im sich "
                                           "auch als nach bei aus wie wir ihr sie er es ich du war hat haben wird noch nur schon aber "
                                           "oder wenn dann dass kein keine sein sind über zum zur"));
        return h;
    }();
    return words;
}

} // namespace

QString detectLanguageOf(const QString &text, int *scoreOut)
{
    const QString lower = text.toLower();
    QHash<QString, int> score;
    int letters = 0;
    for (QChar c : lower) {
        if (c.isLetter())
            ++letters;
        switch (c.unicode()) {
        case 0xdf: score[QStringLiteral("de")] += 3; break;            // ß
        case 0xe4: case 0xf6: case 0xfc: score[QStringLiteral("de")] += 1; break;   // ä ö ü
        default: break;
        }
    }
    if (letters == 0) {
        if (scoreOut)
            *scoreOut = 0;
        return QStringLiteral("en");
    }
    static const QRegularExpression wordRe(QStringLiteral("[\\p{L}']+"), QRegularExpression::UseUnicodePropertiesOption);
    const auto &clues = clueWords();
    for (auto it = wordRe.globalMatch(lower); it.hasNext();) {
        QString w = it.next().captured(0);
        w.replace(QChar(0x2019), QLatin1Char('\''));
        for (auto c = clues.constBegin(); c != clues.constEnd(); ++c)
            if (c.value().contains(w))
                score[c.key()] += 2;
    }
    // ties go to the language earlier in this list
    QString best = QStringLiteral("en");
    int top = 0;
    for (const QString &code : {QStringLiteral("en"), QStringLiteral("de")})
        if (score.value(code) > top) {
            top = score.value(code);
            best = code;
        }
    if (scoreOut)
        *scoreOut = top;
    return best;
}

QString dictionaryIdFor(const QString &code)
{
    return QStringLiteral("wiktionary-") + code;
}

QString languageFromSettings(const QString &envValue, const QString &settingValue, const QString &systemLocaleName)
{
    if (isLanguage(envValue))
        return envValue;
    if (isLanguage(settingValue))
        return settingValue;
    const QString sys = systemLocaleName.left(2).toLower();
    return isLanguage(sys) ? sys : QStringLiteral("en");
}

} // namespace tp
