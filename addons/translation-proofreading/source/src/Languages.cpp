#include "Languages.h"

#include <QCoreApplication>
#include <QHash>
#include <QRegularExpression>
#include <QSet>

namespace tp {

// the names of the languages in English, marked for the translation files (languageName() shows them in the add-on's language)
static const char *const kNames[] = {
    QT_TRANSLATE_NOOP("tp::Languages", "English"),   QT_TRANSLATE_NOOP("tp::Languages", "German"),
    QT_TRANSLATE_NOOP("tp::Languages", "Spanish"),   QT_TRANSLATE_NOOP("tp::Languages", "French"),
    QT_TRANSLATE_NOOP("tp::Languages", "Portuguese (Brazil)"), QT_TRANSLATE_NOOP("tp::Languages", "Italian"),
    QT_TRANSLATE_NOOP("tp::Languages", "Russian"),   QT_TRANSLATE_NOOP("tp::Languages", "Indonesian"),
    QT_TRANSLATE_NOOP("tp::Languages", "Turkish"),   QT_TRANSLATE_NOOP("tp::Languages", "Polish"),
    QT_TRANSLATE_NOOP("tp::Languages", "Dutch")};

const QList<Language> &languages()
{
    static const QList<Language> list{
        {QStringLiteral("en"), QStringLiteral("English"), QStringLiteral("English")},
        {QStringLiteral("de"), QStringLiteral("German"), QStringLiteral("Deutsch")},
        {QStringLiteral("es"), QStringLiteral("Spanish"), QStringLiteral("Español")},
        {QStringLiteral("fr"), QStringLiteral("French"), QStringLiteral("Français")},
        {QStringLiteral("pt"), QStringLiteral("Portuguese (Brazil)"), QStringLiteral("Português (Brasil)")},
        {QStringLiteral("it"), QStringLiteral("Italian"), QStringLiteral("Italiano")},
        {QStringLiteral("ru"), QStringLiteral("Russian"), QStringLiteral("Русский")},
        {QStringLiteral("id"), QStringLiteral("Indonesian"), QStringLiteral("Bahasa Indonesia")},
        {QStringLiteral("tr"), QStringLiteral("Turkish"), QStringLiteral("Türkçe")},
        {QStringLiteral("pl"), QStringLiteral("Polish"), QStringLiteral("Polski")},
        {QStringLiteral("nl"), QStringLiteral("Dutch"), QStringLiteral("Nederlands")},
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
        h.insert(QStringLiteral("es"), set("el la los las un una unos unas es de que y en por con para su sus lo se no más pero como "
                                           "esta este esto muy también fue ha han son era hay está estaba cuando yo tú él ella nosotros "
                                           "del al sin sobre entre"));
        h.insert(QStringLiteral("fr"), set("le la les un une des est et en que qui dans pour pas sur avec son sa ses au aux du ce cette "
                                           "ces il elle nous vous ils elles je tu mais ou où comme plus était avait sont ont très "
                                           "aussi être avoir de"));
        h.insert(QStringLiteral("pt"), set("o os as um uma uns umas é de que e em por com para seu sua seus suas não mais mas como "
                                           "esta este isso muito também foi tem são era há está estava quando eu você ele ela nós "
                                           "do da dos das no na nos nas ao à aos"));
        h.insert(QStringLiteral("it"), set("il lo la gli le un una uno è di che e in per con non più ma come questo questa molto anche "
                                           "era sono ha hanno quando io tu lui lei noi voi loro del della dei delle nel nella al alla "
                                           "sul sulla"));
        h.insert(QStringLiteral("nl"), set("de het een en van dat is niet op te in voor met zijn ze hij zij wij jullie ik je dit die "
                                           "maar ook als naar bij uit nog wel dan was waren heeft hebben wordt worden er om aan over hem haar zag liep niemand "
                                           "gaan oude weg door ons onze mijn jouw geen niets iets alles"));
        h.insert(QStringLiteral("pl"), set("i w nie na się że to jest z do jak ale co po tak za od przez dla czy był była było są "
                                           "ten ta te tego jego jej ich mnie ci go ją być będzie już tylko bardzo"));
        h.insert(QStringLiteral("tr"), set("ve bir bu da de için ile değil çok ama gibi daha ne ben sen o biz siz onlar var yok mi mı "
                                           "mu mü olarak kadar sonra şey her ki ya veya çünkü"));
        h.insert(QStringLiteral("id"), set("yang dan di ke dari ini itu dengan untuk tidak adalah pada akan juga saya kamu dia kami "
                                           "mereka atau sudah ada telah oleh karena dalam bisa lebih sangat tetapi seperti"));
        h.insert(QStringLiteral("ru"), set("и в не на я что он с как а то все она так его но да ты к у же вы за бы по только её "
                                           "мне было вот от меня еще нет о из ему"));
        return h;
    }();
    return words;
}

} // namespace

QString detectLanguageOf(const QString &text, int *scoreOut)
{
    const QString lower = text.toLower();
    QHash<QString, int> score;
    int letters = 0, cyrillic = 0;
    for (QChar c : lower) {
        if (c.isLetter()) {
            ++letters;
            if (c.unicode() >= 0x400 && c.unicode() <= 0x4ff)
                ++cyrillic;
        }
        switch (c.unicode()) {
        case 0xdf: score[QStringLiteral("de")] += 3; break;            // ß
        case 0xe4: case 0xf6: case 0xfc: score[QStringLiteral("de")] += 1; break;   // ä ö ü (also nl, tr: a clue only)
        case 0xf1: case 0xbf: case 0xa1: score[QStringLiteral("es")] += 3; break;   // ñ ¿ ¡
        case 0xe3: case 0xf5: score[QStringLiteral("pt")] += 3; break;               // ã õ
        case 0xe7: score[QStringLiteral("fr")] += 1; score[QStringLiteral("pt")] += 1; score[QStringLiteral("tr")] += 1; break;   // ç
        case 0xe8: case 0xea: case 0xe0: case 0xf9: case 0xe2: case 0xee: case 0xf4: case 0xfb: case 0x153:
            score[QStringLiteral("fr")] += 1; break;
        case 0x11f: case 0x15f: case 0x131: score[QStringLiteral("tr")] += 3; break;   // ğ ş ı
        case 0x142: case 0x105: case 0x119: case 0x15b: case 0x17a: case 0x17c: case 0x107: case 0x144:
            score[QStringLiteral("pl")] += 3; break;   // ł ą ę ś ź ż ć ń
        default: break;
        }
    }
    if (letters == 0) {
        if (scoreOut)
            *scoreOut = 0;
        return QStringLiteral("en");
    }
    if (cyrillic * 2 > letters) {
        if (scoreOut)
            *scoreOut = 100;
        return QStringLiteral("ru");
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
    for (const QString &code : {QStringLiteral("en"), QStringLiteral("de"), QStringLiteral("es"), QStringLiteral("fr"),
                                QStringLiteral("pt"), QStringLiteral("it"), QStringLiteral("nl"), QStringLiteral("pl"),
                                QStringLiteral("tr"), QStringLiteral("id"), QStringLiteral("ru")})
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
