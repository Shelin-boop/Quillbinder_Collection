// 0.116.0: the example project (the welcome project) with every function. The story "The Ferry of Ashvale" that the pages of the tour send the
// reader to: what stands on the pages is true (the three plot lines, the two scenes at the same time and how to put them right, the snapshots, the
// marks of the revision pass, the collection, the second book of a series), in English and in German.
//
//   xvfb-run -a ./qb_v0116e_tests /tmp/shots       (QB_STORY_PART=story|windows|series|windows-de|pages|pages-de: one part;
//                                                   pages: a picture of every page, to look at)
// Exit code = number of failed checks.
static const char *kSuite = "v0116e";
#include <QProcess>
#include <QPainter>
#include <QSignalSpy>
#include <QStyleOptionGraphicsItem>
#include "compile/PageBook.h"
#include "core/OutlineProject.h"
#include "core/RevisionMarks.h"
#include "core/Series.h"
#include "core/Snapshots.h"
#include "ui/AppSettings.h"
#include "ui/BinderPanel.h"
#include "ui/Corkboard.h"
#include "ui/Inspector.h"
#include "ui/RevisionList.h"
#include "ui/RevisionPages.h"
#include "ui/RevisionWindow.h"
#include "v0116_story.h"

static bool german() { return language::active() == QLatin1String("de"); }
static QString in(const char *english, const char *deutsch) { return QString::fromUtf8(german() ? deutsch : english); }

static BinderItem *item(Project *p, const QString &title)
{
    for (BinderItem *it : p->allItems())
        if (it->title == title)
            return it;
    return nullptr;
}
// the example project in `dir`, made as Help > Welcome Project makes it
static std::unique_ptr<Project> example(const QString &dir, const QString &code)
{
    QString err;
    const QString root = language::welcomeRoot(code);
    outline::Result r = outline::build(outline::read(root + QS("/outline.json"), &err), root, dir, QS("Example ") + code);
    check(r.project != nullptr && r.warnings.isEmpty(), QS("%1: the example project is made, nothing is missing").arg(code), r.errors.join(QS("; ")) + r.warnings.join(QS("; ")) + err);
    return std::move(r.project);
}

static void storyPart(const QString &dir)
{
    for (const QString &code : {QS("en"), QS("de")}) {
        std::unique_ptr<Project> p = example(dir, code);
        if (!p)
            continue;
        const QString folder = p->folderPath(), index = p->indexPath();
        p.reset(); // (what counts is what is in the files)
        QString err;
        p = Project::open(index, &err);
        if (!p) {
            check(false, QS("%1: ... and opens").arg(code), err);
            continue;
        }
        // the story
        QStringList wrong;
        QList<BinderItem *> scenes;
        for (BinderItem *c : p->draft()->children) {
            if (!c->isFolder() || c->synopsis.isEmpty())
                wrong << c->title;
            scenes += c->children;
        }
        for (const BinderItem *s : std::as_const(scenes)) {
            const int words = int(p->docs()->text(s->id)->toPlainText().split(QRegularExpression(QS("\\s+")), Qt::SkipEmptyParts).size());
            if (s->synopsis.isEmpty() || s->label <= 0 || s->keywords.isEmpty() || words < 40 || words > 140 || !s->includeInCompile)
                wrong << QS("%1 (%2 words)").arg(s->title).arg(words);
        }
        QSet<int> labels, statuses;
        for (const BinderItem *s : std::as_const(scenes)) {
            labels.insert(s->label);
            statuses.insert(s->status);
        }
        check(p->draft()->children.size() == 3 && scenes.size() == 8 && wrong.isEmpty(), QS("%1: the story has three chapters and eight scenes, each with a synopsis, a label, and keywords").arg(code), wrong.join(QS(", ")));
        check(labels.size() == 3 && statuses.size() >= 4, QS("%1: three labels (through whose eyes) and several states of work").arg(code), QS("%1, %2").arg(labels.size()).arg(statuses.size()));
        check(p->compile.titleOverride == p->draft()->title, QS("%1: the finished book has the title of the story").arg(code), p->compile.titleOverride);
        // the collection and the search that the pages speak of
        int lanterns = 0;
        for (const BinderItem *s : std::as_const(scenes))
            lanterns += p->docs()->text(s->id)->toPlainText().contains(code == QS("de") ? QS("Laterne") : QS("lantern")) ? 1 : 0;
        check(p->collections.size() == 1 && p->collections.first().items.size() == 3 && lanterns == 3, QS("%1: one collection, with the three scenes in which the lantern appears").arg(code),
              QS("%1 collections, %2 scenes with the word").arg(p->collections.size()).arg(lanterns));
        // the snapshots
        const auto snaps = snapshots::list(p.get(), scenes.first()->id);
        check(scenes.first()->hasSnapshots && snaps.size() == 2, QS("%1: the first scene has two earlier versions").arg(code), QString::number(snaps.size()));
        check(scenes.value(6)->bookmarks.size() == 2, QS("%1: \"%2\" has two bookmarks").arg(code, scenes.value(6)->title), QString::number(scenes.value(6)->bookmarks.size()));
        // the revision pass
        const QList<revision::Mark> marks = p->revisionMarks()->all();
        QStringList lost;
        QSet<int> kinds;
        int done = 0;
        for (const revision::Mark &m : marks) {
            kinds.insert(int(m.kind));
            done += m.done ? 1 : 0;
            const QString text = p->docs()->text(m.document)->toPlainText();
            if (m.gone || m.note.isEmpty() || text.mid(m.at.start, m.at.end - m.at.start) != m.at.passage)
                lost << m.at.passage;
        }
        check(marks.size() == 6 && done == 1 && kinds.size() == 4 && lost.isEmpty(), QS("%1: six marks of a revision pass, each at its passage and with a note, one of them done").arg(code),
              QS("%1 marks, %2 done: %3").arg(marks.size()).arg(done).arg(lost.join(QS("; "))));
        // the plot grid
        Board *b = Board::of(p.get());
        QStringList few;
        for (const PlotLine &l : b->lines())
            if (l.name.isEmpty() || l.about.isEmpty() || !l.color.isValid() || b->notesOf(l.id) < 2)
                few << QS("%1: %2 notes").arg(l.name).arg(b->notesOf(l.id));
        QStringList silent;
        for (const BinderItem *s : std::as_const(scenes))
            if (!b->hasNotes(s->id))
                silent << s->title;
        check(b->lines().size() == 3 && few.isEmpty() && silent.isEmpty(), QS("%1: three plot lines with a color and notes in two scenes or more, and no scene without a note").arg(code), few.join(QS(", ")) + silent.join(QS(", ")));
        // the timeline: seven scenes in October 1923, one twenty years before, told in the middle
        const QList<Placed> order = storyOrder(bookRows(p.get()), *b);
        int back = 0;
        for (const Placed &o : order)
            back += o.told == Told::Back ? 1 : 0;
        check(b->calendar().kind == Calendar::Real && order.size() == 8 && order.first().scene == scenes.value(4)->id && back == 1 && order.first().told == Told::Back
                  && b->time(scenes.value(4)->id).when.year == 1903 && b->time(scenes.first()->id).when.year == 1923,
              QS("%1: every scene has a date; \"%2\" happens first and is the only look back").arg(code, scenes.value(4)->title), QS("%1 with a date, %2 looks back").arg(order.size()).arg(back));
        // the objects
        check(p->objects()->count() == 9, QS("%1: nine object sheets").arg(code), QString::number(p->objects()->count()));
        // what was marked on purpose is in files of the kind that every version since 0.100 carries along
        const QStringList kept = filesIn(folder + QS("/tooldata/plot-grid")) + filesIn(folder + QS("/tooldata/story-timeline")) + filesIn(folder + QS("/tooldata/who-appears")) + filesIn(folder + QS("/tooldata/revision"));
        check(kept.size() >= 3 + 8 + 8 + 1 + 6, QS("%1: all of it is in the project's folder").arg(code), QString::number(kept.size()));
    }
}

// What the pages tell the reader to try, in the program's windows
static void windowsPart(const QString &dir)
{
    const QString code = language::active();
    const QString tag = german() ? QS("-de") : QString();
    std::unique_ptr<Project> made = example(dir, code);
    if (!made)
        return;
    const QString index = made->indexPath();
    made.reset();
    Desk d(index, QSize(1400, 900));
    Project *p = d.p();
    if (!p)
        return;
    shot(d.w.get(), QS("first") + tag);
    // the status of a scene is stamped across its card: also a long German one stays inside the card (0.116.0; up to 0.115 it was cut off)
    {
        int cards = 0;
        QStringList outside;
        bool &stamps = AppSettings::instance().showStatusStamps;
        const bool before = stamps;
        for (Corkboard *board : d.w->findChildren<Corkboard *>())
            for (QGraphicsItem *g : board->scene()->items()) {
                auto *card = dynamic_cast<CardItem *>(g);
                if (!card || !card->isVisible())
                    continue;
                const QRectF r = card->boundingRect();
                const QRect inside(100, 100, int(r.width()) - 10, int(r.height()) - 14); // the paper of the card
                QImage im[2];
                for (int k = 0; k < 2; ++k) {
                    im[k] = QImage(inside.width() + 200, inside.height() + 200, QImage::Format_RGB32);
                    im[k].fill(Qt::white);
                    stamps = k == 1;
                    QPainter painter(&im[k]);
                    painter.translate(100, 100);
                    QStyleOptionGraphicsItem o;
                    card->paint(&painter, &o, nullptr);
                }
                QRect stamp;
                for (int y = 0; y < im[0].height(); ++y)
                    for (int x = 0; x < im[0].width(); ++x)
                        if (im[0].pixel(x, y) != im[1].pixel(x, y))
                            stamp |= QRect(x, y, 1, 1);
                ++cards;
                if (stamp.isEmpty() || !inside.contains(stamp))
                    outside << QS("stamp %1,%2 %3x%4 in a card of %5x%6").arg(stamp.x() - 100).arg(stamp.y() - 100).arg(stamp.width()).arg(stamp.height()).arg(inside.width()).arg(inside.height());
            }
        stamps = before;
        check(cards >= 2 && outside.isEmpty(), QS("the stamp of the status stays inside each of the %1 cards").arg(cards), outside.join(QS("; ")));
    }
    // who appears where
    StoryWindow *s = d.open(QS("storyAppears"));
    if (!s)
        return;
    s->resize(1280, 800);
    QTest::qWait(200);
    shot(s, QS("who") + tag);
    const auto object = [&](const QString &name) {
        for (const objects::Object *o : p->objects()->objects())
            if (o->name == name)
                return o->id;
        return QString();
    };
    const QString mara = object(QS("Mara Fenn")), tobias = object(QS("Tobias Quill")), elin = object(QS("Elin Fenn")), passenger = object(in("The Passenger", "Der Fahrgast"));
    const QString first = item(p, in("The Tenth Post", "Der zehnte Pfosten"))->id, crossing = item(p, in("The Crossing", "Die Überfahrt"))->id, night = item(p, in("Elin's Crossing", "Elins Überfahrt"))->id;
    check(s->who()->cell(first, mara).count > 0 && s->who()->cell(first, passenger).count == 0 && d.board()->mark(first, passenger) == Mark::Here && s->who()->cell(night, elin).count > 0 && s->who()->cell(night, tobias).count == 0,
          QS("who appears where: Mara is found in the first scene, the Passenger is there by a check mark of the writer, Elin is in her own scene and Tobias is not"));
    // "Write Tobias into the scene, and the table has changed already"
    {
        QTextCursor c(p->docs()->text(night));
        c.movePosition(QTextCursor::End);
        c.insertText(QS(" Tobias."));
        check(until([&] { return s->who()->pending() == 0 && s->who()->cell(night, tobias).count == 1; }), QS("... his name typed into her scene, and the table has him there"));
        c.movePosition(QTextCursor::End);
        for (int i = 0; i < 8; ++i)
            c.deletePreviousChar();
        check(until([&] { return s->who()->pending() == 0 && s->who()->cell(night, tobias).count == 0; }), QS("... and taken out again, he is gone"));
    }
    // the plot grid: the riddle of the posts is silent for long
    d.press(QS("storyPlot"));
    QTest::qWait(200);
    shot(s, QS("plot") + tag);
    // the timeline: the mistake on purpose
    d.press(QS("storyTime"));
    QTest::qWait(300);
    auto *button = s->findChild<QToolButton *>(QS("timeCheck"));
    check(button && button->isVisible() && button->text().startsWith(QS("2 ")), QS("the timeline: two to check, Mara and Tobias on the far bank and on the river at the same time"), button ? button->text() : QString());
    shot(s, QS("time") + tag);
    if (button)
        button->click();
    QTest::qWait(200);
    shot(s, QS("time-check") + tag);
    SceneTime t = d.board()->time(crossing);
    check(t.when.minute == 20 * 60 + 30, QS("... The Crossing begins at 20:30"));
    t.when.minute = 21 * 60 + 15;
    d.board()->setTime(crossing, t);
    check(until([&] { return button && (!button->isVisible() || button->text().startsWith(QS("0"))); }), QS("... its time changed to 21:15, and nothing is left to check"), button ? button->text() : QString());
    shot(s, QS("time-right") + tag);
    s->close();
    // the revision pass: the pages hold the story and nothing of the tour
    d.press(QS("revisionPass"));
    RevisionWindow *r = nullptr;
    until([&] {
        for (QWidget *w : QApplication::topLevelWidgets())
            if (auto *x = qobject_cast<RevisionWindow *>(w); x && x->isVisible())
                r = x;
        return r && !r->isMaking() && r->pages()->book();
    });
    check(r && r->pages()->book(), QS("the revision pass opens with the finished pages"));
    if (r && r->pages()->book()) {
        r->resize(1280, 860);
        QTest::qWait(300);
        const QString text = r->pages()->book()->text();
        check(text.contains(in("lantern", "Laterne")) && text.contains(in("kettle", "Kessel")) && !text.contains(QS("Live Sync")) && !text.contains(in("Feature Tour", "Funktionstour")),
              QS("... they hold the story, and no page of the tour"), text.left(300));
        shot(r, QS("revision") + tag);
        r->close();
    }
    d.press(QS("revisionList"));
    QTest::qWait(300);
    shot(d.w.get(), QS("revision-list") + tag);
    d.w->closeProject();
}

// The page "The World of a Series": this project starts a series, a new empty project joins, and a changed age comes back
static void seriesPart(const QString &dir)
{
    std::unique_ptr<Project> a = example(dir, QS("en"));
    if (!a)
        return;
    QString err;
    const QString other = QDir(dir).filePath(QS("two"));
    QDir().mkpath(other);
    std::unique_ptr<Project> b = Project::create(other, QS("The Second Ferry"), &err);
    if (!b) {
        check(false, QS("(the second book is made)"), err);
        return;
    }
    QStringList all;
    for (const objects::Object *o : a->objects()->objects())
        all << o->id;
    a->objects()->world()->start(QS("Ashvale"), a->title(), 1, all);
    check(a->save(&err), QS("the example project starts the series \"Ashvale\""), err);
    const series::Peer peer = series::readBook(a->folderPath());
    const series::JoinPlan plan = b->objects()->world()->planJoin(peer);
    check(plan.fresh.size() == 9 && plan.same.isEmpty() && plan.own.isEmpty(), QS("a new empty project that joins is offered all nine sheets"), QString::number(plan.fresh.size()));
    b->objects()->world()->join(peer, b->title(), 2, {}, plan.own, plan.fresh);
    check(b->save(&err) && b->objects()->count() == 9, QS("... and has them"), err);
    QString mara;
    for (const objects::Object *o : b->objects()->objects())
        if (o->name == QS("Mara Fenn"))
            mara = o->id;
    objects::Object o = *b->objects()->object(mara);
    o.values.insert(QS("age"), QS("35"));
    b->objects()->update(o);
    b->save(&err);
    const series::News news = a->objects()->world()->take(series::readBook(b->folderPath()));
    QString age;
    for (const objects::Object *x : a->objects()->objects())
        if (x->name == QS("Mara Fenn"))
            age = x->text(QS("age"));
    check(age == QS("35") && !news.isEmpty(), QS("Mara's age, changed in the second book, comes back into the example project"), age);
}

// A picture of every page of the tour, to look at (not part of a run)
static void pagesPart(const QString &dir)
{
    const QString code = language::active();
    std::unique_ptr<Project> made = example(dir, code);
    if (!made)
        return;
    const QString index = made->indexPath();
    made.reset();
    Desk d(index, QSize(1180, 900));
    int n = 0;
    for (BinderItem *it : d.p()->allItems()) {
        if (!it->hasText() || it->isFolder() || it->type != ItemType::Text)
            continue;
        d.w->findChild<BinderPanel *>()->select({it}, true);
        QTest::qWait(120);
        shot(d.w.get(), QS("page-%1-%2").arg(code).arg(++n, 2, 10, QLatin1Char('0')));
    }
}

int main(int argc, char **argv)
{
    QList<QPair<QByteArray, void (*)(const QString &)>> parts = {{"story", storyPart}, {"windows", windowsPart}, {"series", seriesPart}, {"windows-de", windowsPart}};
    if (qgetenv("QB_STORY_PART").startsWith("pages"))
        parts = {{"pages", pagesPart}, {"pages-de", pagesPart}};
    return storyMain(argc, argv, parts);
}
