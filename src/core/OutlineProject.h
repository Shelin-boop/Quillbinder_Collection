#pragma once
// A project built from an outline (0.40): the welcome project of the program
// and the project templates of add-ons (tools/qb-template.cpp) are written as
// an outline file (JSON) with Markdown files beside it, and made into a real
// project here. The format is described in tools/qb-template.cpp; in short:
//
//   { "name": "...", "labels": [...], "statuses": [...], "sectionTypes": [...],
//     "draft": [ITEM...], "research": [ITEM...], "root": [ITEM...], "rootFirst": [ITEM...],
//     "keywords": [...], "projectBookmarks": ["title"], "collections": [...],
//     "objects": [OBJECT...], "objectTemplates": "standard" (the built-in object categories,
//     not the writer's own templates for new projects) }
//   ITEM   = { "title", "type", "icon", "synopsis", "text" | "textFile", "notes" | "notesFile",
//              "label", "status", "keywords", "bookmarks", "snapshots", "children": [ITEM...],
//              "mindmap": BOARD, "stickyNotes": [NOTE...] (0.103.1), SCENE (0.116.0) }
//   BOARD  = { "notes": [{"id": 1, "text": "...", "x": 0, "y": 0, "width": 160, "fontSize": 12,
//                         "bold": true, "fill": "#hex", "textColor": "#hex", "border": 1,
//                         "shape": "rounded|square|jagged|cloud", "shadow": true, "faded": true,
//                         "icons": {"topLeft": "icon id", ...}}],
//              "lines": [{"from": 1, "to": 2, "arrow": "none|to|from|both", "label": "...",
//                         "color": "#hex", "icon": "icon id"}],
//              "shapes": [{"id": 20, "x": 0, "y": 0, "w": 100, "h": 80, "fill": "#hex", "magnetic": true}] }
//   NOTE   = { "text": "...", "color": 0 (yellow), "side": "right" | "left", "height": 20 (percent of the editor's height) }
//   OBJECT = { "category": "characters", "name": "...", "folder": "...", "color": "#hex",
//              "values": { "<field id>": "text" | true | ["names of objects" or "titles of documents"] } }
//
// 0.116.0, what the planning views and the revision pass keep beside the texts:
//   "plotLines": [{"name": "...", "color": "#hex", "about": "..."}], "storyCalendar": a calendar as the timeline keeps it ({"kind": "real"}),
//   "compileTitle": the book's title when it is compiled, "draftSynopsis": the words of the Draft's card
//   SCENE  = "plot": {"<name of a plot line>": "note"},
//            "when": {"day": "1923-10-12" (or the number of a day of the story), "time": "20:30" | "early|morning|noon|afternoon|evening|night",
//                     "minutes": how long it lasts},
//            "who": {"<name of an object>": "here" | "mentioned" | "not"},
//            "revisionMarks": [{"passage": "words of the text", "kind": "mark|rewrite|cut|check|idea", "note": "...", "done": true}]
//   A "status" may be one of the standard ones by its English name, in every language.
//
// In texts, {{APP}} is the program's name, [words](qb-title:Title) a link to the
// document of that title and [words](qbobj-name:Name) a link to the object of that name.
// 0.106.0 (item 255): ![what it shows](outline:pictures/name.jpg){width=600} is a picture from the outline's folder (for the
// welcome project: the folder of the language), stored in the project like a picture inserted from a file.
// The folder of the files may be a resource folder (":/welcome").
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <memory>

namespace qb {

class Project;

namespace outline {

struct Result {
    std::unique_ptr<Project> project; // null when it failed
    QStringList errors;               // something the outline names is missing (the project is not made)
    QStringList warnings;             // made all the same
};

// Makes the project "name" in parentDir from the outline and saves it.
// baseDir: where the files named by the outline are (a folder or ":/resource/folder").
Result build(const QJsonObject &outline, const QString &baseDir, const QString &parentDir, const QString &name);

// Reads an outline file (JSON); an empty object and *error when it cannot.
QJsonObject read(const QString &path, QString *error = nullptr);

} // namespace outline
} // namespace qb
