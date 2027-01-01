#pragma once
// What the two files of the suite v0116r share: the counting of the checks and an invented book
#include "core/BinderItem.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/Project.h"
#include "core/RevisionMarks.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTest>
#include <QTextCursor>
#include <QTextDocument>
#include <QWidget>

#include <cstdio>
#include <memory>

#define QS QStringLiteral

extern int failures;
extern QString outDir;
bool check(bool ok, const QString &what, const QString &detail = QString());
void settle(int ms = 80);
void shot(QWidget *w, const QString &name);

// "The Lamplighter's Ledger", an invented book: three chapters with two scenes each, front matter outside the Draft
struct Book {
    std::unique_ptr<qb::Project> project;
    QList<qb::BinderItem *> chapters, scenes;
    QTextDocument *text(int scene) const { return project->docs()->text(scenes[scene]->id); }
    QString plain(int scene) const { return text(scene)->toPlainText(); }
};
Book makeBook(const QString &dir, int chapters = 3, int paragraphs = 6);

void windowChecks(); // v0116r_window.cpp
void lookChecks();
int syncDevice(); // v0116r_sync.cpp
int syncChecks(const QString &outDir, const QString &only);
