#pragma once
// File > Options (0.21: laid out as Scrivener's Options window).
//
// What the writer sees: a row of large icons at the top (General, Editing,
// Behaviors, Appearance, Corrections, Keyboard, Sharing, Backup, and Extras
// for what Scrivener does not have: mind maps, objects, add-ons, crash
// reports). Each section shows a list of pages on the left (or tabs), the
// options on the right. At the bottom: Manage (save and load all options as
// a file, themes), Defaults (everything back to the standard), OK, Cancel,
// Apply.
//
// How it works: every page is built from the current settings
// (AppSettings, MindMapPrefs, the zoom settings); nothing changes until OK or
// Apply, which call apply() and write every field back. The sections and
// pages are found by their names (showSection), so other windows can open
// the dialog at a page ("Options > Behaviors > Playback").
//
// Why one class: the pages share the Apply button and need each other's
// values only rarely; a page is a function that builds widgets and stores
// the pointers the apply() function reads.

#include <memory>
#include <vector>
#include "tools/ToolApi.h"
#include "ui/AlignButtons.h"
#include "ui/ProjectLook.h"

#include <functional>
#include "ui/Theme.h"

#include <QColor>
#include "core/ProjectTypes.h"
#include <QDialog>
#include <QHash>
#include <QPointer>

class QListWidget;
class QLineEdit;
class QStackedWidget;
class QLineEdit;
class QSpinBox;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QPushButton;
class QLabel;
class QToolButton;
class QVBoxLayout;
class QTabWidget;
class QFormLayout;
class QTableWidget;

namespace qb {

class FontBox;
class PaperCombo;

class ThemePreview;
class KeyboardPage;
namespace handwriting { class HandwritingPage; }
namespace readaloud { class ReadAloudPage; }
class PronunciationPage;
class EncryptionPage;

class OptionsDialog : public QDialog
{
    Q_OBJECT
public:
    // The pages of 0.20 (callers and tests open the dialog with these); each one
    // is now a section of the icon row (Plugins: Extras; its page "Add-ons and Plugins" went with 0.114.0: Help > Troubleshooting and
    // Development > System Information).
    enum Page { General = 0, Appearance, Editing, Behaviors, Keyboard, Backup, Plugins };
    // The sections of the icon row, in Scrivener's order plus Extras.
    enum Section { SGeneral = 0, SEditing, SBehaviors, SAppearance, SCorrections, SKeyboard, SSharing, SBackup, SEncryption, SLiveSync, SReadAloud, SExtras, SectionCount };

    explicit OptionsDialog(QWidget *parent = nullptr, int page = 0);
    ~OptionsDialog() override;

    // 0.62: the options shown and changed are the program's (all projects) or the open project's.
    // The scope is chosen at the top; changing it reopens the window (run() does that).
    enum OptionScope { AllProjects = 0, ThisProject = 1 };
    enum { SwitchScope = 7 };   // exec() result: open again in the other scope
    int optionScope() const { return m_optScope; }
    // Opens the window (setup may choose a section), again after a change of scope.
    static int run(QWidget *parent, const std::function<void(OptionsDialog &)> &setup = {}, int page = 0);
    // 0.114.0: General > AI Models, the one place of the models, voices and dictionaries, at the model `select` when one is named: in the
    // options that are open already (never a second window over or behind them), else in a new window over `parent`.
    static void showAiModels(QWidget *parent, const QString &select = QString());
    static OptionsDialog *shown();   // the options that are open now (null: none)
    // The scope the next window opens with (-1: this project when one is open and its
    // settings come first, else all projects).
    static void setNextScope(int scope);
    // The number of options the project keeps a value of its own for.
    static int projectValueCount();
    KeyboardPage *keyboardPage() const { return m_keyboard; }
    void accept() override;
    void apply();   // store everything without closing

    // Shows a section and, when given, a page of it by its name ("Playback", "Revisions").
    void showSection(int section, const QString &page = QString());
    // Sections of writing tools (tool interface 1.1, 0.61) follow Extras in the icon row.
    bool showToolSection(const QString &toolId);
    QStringList toolSections() const { return m_toolSectionIds; }
    QStringList pageNames(int section) const;   // the pages (or tabs) of a section, for tests and the manual
    // 0.109.0 (the audit of 2026-12-18, item 379): the search over the settings (the field "optSearch" at the top): every
    // label, check box, choice and group of every section and page whose text holds all the words; choosing a hit shows its
    // section and page and puts the keyboard on the setting
    struct SettingHit {
        int section = 0;     // the index in the icon row (writing tools' sections follow Extras)
        QString page;        // the page or tab of the section ("" = none)
        QString text;        // the setting's own text
        QPointer<QWidget> widget;
    };
    QList<SettingHit> findSettings(const QString &words) const;
    void showSetting(const SettingHit &hit);
    void setSearch(const QString &words);   // as typed into the field
    // the text a search for a setting starts with (Help > Find Command: "Find in settings"), for the next window
    static void setNextSearch(const QString &words);

    // Appearance (0.40.2): the pages show and change the look of the open project or the
    // look new projects get; the colors of menus and panels (General) and the interface
    // font belong to the whole program in both. Without a project only ScopeNew is there.
    enum LookScope { ScopeProject = 0, ScopeNew = 1 };
    void setLookScope(int scope);
    int lookScope() const { return m_scope; }

    // Appearance page, also used by the tests (the buttons open color and
    // font dialogs and then call these).
    void selectTheme(const QString &id);
    void setOwnColor(const QString &key, const QColor &color);          // invalid color: back to the theme
    void setOwnFont(const QString &key, const theme::FontSpec &font);   // unset font: back to the theme
    void resetLook();
    QColor shownColor(const QString &key) const;
    int ownChanges() const { return int(m_ownColors.size() + m_ownFonts.size()); }
    // Saves theme + own changes under a new name and selects it; empty on failure.
    QString saveLookAsTheme(const QString &name, QString *error);

    // Manage > Save Options to File / Load Options from File (also used by the tests)
    bool saveOptionsToFile(const QString &file, QString *error = nullptr);
    // Manage > Save Theme Options to File: a temporary file beside the target, checked, then put in place
    static bool saveThemeToFile(const QString &file, const theme::Theme &look, QString *error = nullptr);
    bool loadOptionsFromFile(const QString &file, QString *error = nullptr);
    // Defaults: every option back to the standard (asks first when "ask" is true)
    bool restoreDefaults(bool ask);

    // 0.95.0 (item 98): Appearance > Standard Colors (also used by the tests). `which`: "label0" ... "label5" (the color of the
    // label), "text0" ... "text5" (the text color popup), "highlight0" ... "highlight5", "textStart", "highlightStart".
    void setStandardColor(const QString &which, const QColor &color);
    void setStandardLabelName(int index, const QString &name);
    QColor standardColor(const QString &which) const;
    void resetStandardColors();   // the Defaults button (OK or Apply keeps it)
    // 0.95.0 (item 95): Manage > Profiles (the window and the file questions are the main window's)
    bool exportProfileToFile(const QString &file, QString *error = nullptr);

protected:
    void resizeEvent(QResizeEvent *e) override;

private:
    void fitPages();   // 0.103.0 (item 209): the icon row in one line, as wide as the window
    // building blocks
    QWidget *subPages(int section, const QList<std::pair<QString, QWidget *>> &pages, const QString &listName);
    QWidget *tabbed(int section, const QList<std::pair<QString, QWidget *>> &pages, const QString &tabsName);
    static QWidget *page(QFormLayout **form);   // a page with a form, top aligned

    // the sections
    QWidget *generalSection();
    QWidget *editingSection();
    QWidget *behaviorsSection();
    QWidget *appearanceSection();
    QWidget *correctionsSection();
    QWidget *sharingSection();
    QWidget *backupSection();
    QWidget *encryptionSection();
    QWidget *readAloudSection();   // 0.100.0: the top point Read Aloud (Voice, Pronunciation)
    QWidget *extrasSection();

    // Appearance: one page per part of the window, with its options, fonts and colors
    QWidget *appearancePage(int which);
    void refreshLook();
    void storeScope();   // the Appearance widgets -> m_scopeLooks[m_scope]
    void loadScope();    // m_scopeLooks[m_scope] -> the Appearance widgets
    void reloadThemes(const QString &selectId);
    theme::Theme shownTheme() const;
    void fillManageMenu();

    // sections of writing tools on the General page (tools/ToolApi.h)
    std::vector<std::unique_ptr<tools::OptionsSection>> m_toolSections;
    QStringList m_toolSectionIds;   // tools with a section of their own, in the order of the icon row
    QListWidget *m_pages = nullptr;             // the icon row ("optionPages")
    QLineEdit *m_search = nullptr;              // (379) "optSearch"
    QListWidget *m_hits = nullptr;              // (379) "optSearchHits", under the field while it holds words
    QList<SettingHit> m_hitList;
    QFont m_pagesFont;                          // its font as it is without fitPages()
    QStackedWidget *m_stack = nullptr;          // one widget per section, each in a scrolling area ("optionsScroll")
    QHash<int, QListWidget *> m_subLists;       // the page list of a section
    QHash<int, QTabWidget *> m_tabs;            // ... or its tabs
    KeyboardPage *m_keyboard = nullptr;
    EncryptionPage *m_encryption = nullptr;   // File > Options > Encryption (0.99.0)
    class QMenu *m_manageMenu = nullptr;

    // General
    QCheckBox *m_openLast, *m_portal;
    QCheckBox *m_reopenFullScreen = nullptr; // 0.106.0 (item 258)
    QSpinBox *m_recentCount, *m_autosave;
    QCheckBox *m_snapOnSave;
    QLineEdit *m_forename, *m_surname, *m_street, *m_city, *m_state, *m_zip, *m_country, *m_phone, *m_email;
    QLineEdit *m_deviceName = nullptr;
    class PortableSetup *m_portableSetup = nullptr; // W4b: General > This Computer (the portable program)
    QLineEdit *m_sharedTemplates, *m_citations;
    QComboBox *m_sepMerge, *m_sepScratch;
    QLineEdit *m_sepMergeCustom, *m_sepScratchCustom;
    QCheckBox *m_autoQuit;
    QSpinBox *m_autoQuitMinutes;

    // Editing
    QCheckBox *m_reloadZoom;
    QComboBox *m_zoomArea;
    QSpinBox *m_zoomPercent;
    QHash<QString, double> m_zoomDefaults;      // area -> default zoom, applied with OK
    QComboBox *m_rulerUnit;
    QDoubleSpinBox *m_rulerSnap;
    QCheckBox *m_overtype, *m_dateCustom;
    QLineEdit *m_dateFormat;
    QComboBox *m_liveCounts;
    QCheckBox *m_noColorAnnotations, *m_notesBeforePunct, *m_blockCursor;
    QSpinBox *m_blockWidth;
    QList<QPushButton *> m_revButtons;
    QList<QColor> m_revColors;
    QCheckBox *m_newAutoFont;
    qb::AlignButtons *m_newAlign; // 0.40.3: four alignments instead of "Justify text"
    bool m_clearNewStyles = false;
    FontBox *m_newFont;
    QDoubleSpinBox *m_newSize, *m_newSpacing, *m_newIndent, *m_newParaSpacing;

    // Behaviors
    QComboBox *m_compScreen;
    QCheckBox *m_compHideMain, *m_compEsc;
    QComboBox *m_linkOpens;
    QCheckBox *m_backLinks;
    QCheckBox *m_corkDoubleClick;
    QComboBox *m_dragFormat = nullptr;
    QCheckBox *m_dropOnText = nullptr, *m_dragChildren = nullptr, *m_reopenQuickRefs = nullptr;
    QCheckBox *m_folderCork, *m_subdocsAsFolders;
    QDoubleSpinBox *m_mediaRewind = nullptr;   // Playback (add-on "Media Playback")
    QSpinBox *m_mediaSkip = nullptr;
    QComboBox *m_mediaBackend = nullptr;
    QCheckBox *m_mediaRemember = nullptr;
    QCheckBox *m_returnEndsSynopsis, *m_returnCreates;
    QCheckBox *m_snapNotify;

    // Appearance
    QComboBox *m_theme;
    PaperCombo *m_pagePaper = nullptr;    // 0.112.0: the paper of Page View (m_scopePapers)
    QCheckBox *m_fixedWidth, *m_titles, *m_typewriter, *m_stamps, *m_tint, *m_labelBinder;
    QCheckBox *m_labelIcons = nullptr, *m_fullPath = nullptr, *m_progressLines = nullptr;
    QSpinBox *m_binderIndent = nullptr, *m_editorWidth = nullptr, *m_cardWidth = nullptr;
    QSpinBox *m_textBorder = nullptr;
    QComboBox *m_lookScope = nullptr;
    int m_scope = ScopeNew;
    // 0.62: the scope of all options
    int m_optScope = AllProjects;
    bool m_suspendedLayer = false;
    QCheckBox *m_projectFirst = nullptr;
    QComboBox *m_language = nullptr;
    QCheckBox *m_groupDigits = nullptr;
    QSpinBox *m_aiThreads = nullptr;      // 0.99.0: General > AI Models
    QCheckBox *m_aiSaving = nullptr;      // 0.104.0 (item 233): the energy-saving mode
    bool m_aiSavingWas = false;
    QSpinBox *m_aiUnload = nullptr;
    QLabel *m_aiMemory = nullptr;
    QComboBox *m_scopeCombo = nullptr;
    QLabel *m_scopeInfo = nullptr;
    QPushButton *m_scopeReset = nullptr;
    void updateScopeInfo();
    // 0.90.1: where each option is kept (OptionsDialogStorage.cpp, ui/OptionStorage.*)
    void markStorage();
    void refreshStorage();
    void showProjectValues();
    look::Values m_scopeLooks[2];
    PageSetup m_scopePapers[2], m_scopePapersWere[2]; // 0.112.0: the paper of Page View, as it is here and as it was
    bool m_hasProject = false;
    QComboBox *m_toolbarIcons = nullptr;
    QListWidget *m_areas = nullptr;
    QStackedWidget *m_areaStack = nullptr;
    ThemePreview *m_preview = nullptr;
    QLabel *m_ownInfo = nullptr;
    QLabel *m_contrastNote = nullptr; // 0.99.0 (UR-17)
    QPushButton *m_resetLook = nullptr;
    QMap<QString, QColor> m_ownColors;
    QMap<QString, QString> m_ownFonts;
    QHash<QString, QPushButton *> m_colorButtons, m_fontButtons;
    QHash<QString, QToolButton *> m_colorResets, m_fontResets;
    QHash<QString, QLabel *> m_lookLabels;
    QMap<theme::Role, QColor> m_shown;

    // Corrections
    QCheckBox *m_capSentences, *m_capI, *m_quotes, *m_dashes, *m_ellipsis, *m_scriptNoSmart;
    QComboBox *m_quoteStyle;
    QCheckBox *m_detectUrls, *m_detectLinks, *m_completions, *m_substitutionsOn;
    QList<QPair<QString, QString>> m_substitutions;
    QCheckBox *m_spell, *m_spellNumbers;
    QComboBox *m_spellLang, *m_spellUnderline;
    void fillSpellLanguages(const QString &current);

    // Appearance > Standard Colors (0.95.0)
    QWidget *standardColorsPage();
    void refreshStandardColors();
    QList<Label> m_stdLabels;
    QList<QColor> m_stdText, m_stdHighlight;
    QColor m_stdTextStart, m_stdHighlightStart;
    QMap<QString, QPushButton *> m_stdButtons;
    QList<QLineEdit *> m_stdLabelNames;

    // Sharing
    QCheckBox *m_importComments, *m_importFootnotes, *m_importIgnoreStyles, *m_htmlAsText;
    QComboBox *m_encoding, *m_exportFormat, *m_docConverter;
    QCheckBox *m_exportComments, *m_exportNotes;

    // Backup
    QCheckBox *m_backupClose, *m_backupOpen, *m_backupManual;
    QSpinBox *m_backupKeep;
    QLineEdit *m_backupDir;

    // Extras
    QCheckBox *m_mmEnterEnds, *m_mmEnterCreates, *m_mmUseSelected, *m_mmDashed, *m_mmAutoSize;
    QSpinBox *m_mmFaded, *m_mmIconSize, *m_mmNoteBorder;
    QDoubleSpinBox *m_mmNoteSize, *m_mmNoteWidth;
    QComboBox *m_mmNoteShape;
    QPushButton *m_mmNoteFill;
    QColor m_mmFill;
    // the background of boards without a color of their own, light and dark themes (0.21.1)
    QPushButton *m_mmBgLightBtn = nullptr, *m_mmBgDarkBtn = nullptr;
    QColor m_mmBgLight, m_mmBgDark;
    QLabel *m_objectsTemplates = nullptr;
    bool m_resetObjectTemplates = false;
    QSpinBox *m_freezeSeconds, *m_keepReports;
    readaloud::ReadAloudPage *m_readAloud = nullptr;           // 0.99.0 (item 114): Read Aloud > Voice (a top point since 0.100.0)
    PronunciationPage *m_pronunciation = nullptr;              // 0.100.0 (item 136): Read Aloud > Pronunciation
    handwriting::HandwritingPage *m_handwriting = nullptr;   // 0.99.0: Extras > Handwriting
};

} // namespace qb
