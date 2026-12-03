#pragma once
// 0.100.0 (to-do item 135): what the model menus and the download window (ui/AiModelForm.h, ui/AiModelWindow.h) tell about a
// catalog model beyond the catalog itself: the room it takes on the disk, whether it fits this computer, and the files that
// models removed from the catalog left behind. No network and no widgets here.
//
//  - fitsThisComputer(): the one rule of the AI's memory (core/ModelMemory.h): a model that would bring the memory over 80 %
//    never loads. TooLarge: the model alone is over that line (it cannot be used here); FitsAfterUnload: the memory is in use
//    now so that the model loads only after Quillbinder's idle models, or other programs, give room; Fits: it loads now.
//  - removedModelFiles(): the files of models that are not in the catalog any more (0.99.0's Pocket TTS, other Qwen3-TTS
//    sizes, other transcription models). By default every folder of <data>/ai-models whose name is no catalog id. The
//    function that lists the files of the removed models for every place they are kept (package P3 of 0.100.0) is handed in
//    through setRemovedFilesProvider(); then its list is used.
//  - 0.100.0 (item 140): the model files that Speech Transcription up to 1.9 kept in its own folder (tools/speech-transcription/
//    models: Small, Medium, Large v3 and Large v3 Turbo, an own file the writer had copied there, and their ".part" files)
//    are always in the list, whichever way the rest of it was made: the add-on has one model now, in the catalog.
#include "core/AiCatalog.h"

#include <QList>
#include <QString>
#include <functional>

namespace qb {
namespace ai {

struct Fit {
    enum Kind { Unknown, Fits, FitsAfterUnload, TooLarge };
    Kind kind = Unknown;
    QString text;               // a sentence for the window
    bool usable() const { return kind == Fits || kind == FitsAfterUnload; }
};

Fit fitsThisComputer(const CatalogModel &m);

// bytes the model's folder takes on the disk now (0 when there is none)
qint64 sizeOnDisk(const CatalogModel &m);
qint64 folderSize(const QString &path);          // a file or a folder with everything in it

struct RemovedFile {
    QString path;               // a file or a folder
    qint64 size = 0;            // bytes (all of a folder)
    QString label;              // what the writer sees: the folder's or file's name
};
using RemovedFilesProvider = std::function<QList<RemovedFile>()>;
void setRemovedFilesProvider(RemovedFilesProvider provider);   // an empty function: the default again
QList<RemovedFile> removedModelFiles();
QString legacySpeechModelsDir();      // <data>/tools/speech-transcription/models
// Removes one entry of removedModelFiles() (a path that is not in the list is refused); false with the reason.
bool removeRemovedFile(const QString &path, QString *error = nullptr);

} // namespace ai
} // namespace qb
