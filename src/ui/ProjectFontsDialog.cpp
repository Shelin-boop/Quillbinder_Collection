#include "ui/ProjectFontsDialog.h"

#include "ui/HintLabel.h"
#include "ui/LiveSyncDialogs.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace qb {

QString ProjectFontsDialog::hereText(const ProjectFonts::Row &r)
{
    if (r.state == ProjectFonts::State::Damaged)
        return tr("Not usable");
    if (r.missing)
        return tr("Missing");
    return r.fromProject ? tr("Came with the project") : tr("Installed");
}

QString ProjectFontsDialog::projectText(const ProjectFonts::Row &r, ProjectFonts::Answer answer, bool shared)
{
    switch (r.state) {
    case ProjectFonts::State::InProject:
        return r.uses > 0 ? tr("Yes") : tr("Yes, no longer used");
    case ProjectFonts::State::NotSent:
        return shared && answer == ProjectFonts::Answer::Send ? tr("Will be sent") : tr("Not sent");
    case ProjectFonts::State::Restricted:
        return tr("Not sent: restricted license");
    case ProjectFonts::State::NoFile:
        return tr("Not sent: no font file");
    case ProjectFonts::State::Removed:
        return tr("Removed");
    case ProjectFonts::State::NotHere:
        return tr("No");
    case ProjectFonts::State::Damaged:
        return tr("Damaged file");
    }
    return QString();
}

ProjectFontsDialog::ProjectFontsDialog(ProjectFonts *fonts, QWidget *parent) : QDialog(parent), m_fonts(fonts)
{
    setObjectName(QStringLiteral("projectFontsDialog"));
    setWindowTitle(tr("Fonts of This Project"));
    setModal(false);
    setAttribute(Qt::WA_DeleteOnClose);
    resize(600, 440);
    auto *v = new QVBoxLayout(this);
    auto *intro = new QLabel(tr("A device that does not have a font shows its texts in another one, with other lines and pages. The texts keep "
                                "their font all the same. Fonts in the project are known to Quillbinder only; they are not installed on the device."),
                             this);
    intro->setWordWrap(true);
    hintlabel::style(intro);
    v->addWidget(intro);
    m_tree = new QTreeWidget(this);
    m_tree->setObjectName(QStringLiteral("projectFontsTree"));
    m_tree->setAccessibleName(tr("Fonts of This Project"));
    m_tree->setHeaderLabels({tr("Font"), tr("On this device"), tr("In the project")});
    m_tree->setRootIsDecorated(false);
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_tree->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_tree->header()->setStretchLastSection(false);
    v->addWidget(m_tree, 1);
    m_empty = new QLabel(this);
    m_empty->setObjectName(QStringLiteral("projectFontsEmpty"));
    v->addWidget(m_empty);
    m_about = new QLabel(this);
    m_about->setObjectName(QStringLiteral("projectFontsAbout"));
    m_about->setWordWrap(true);
    m_about->setAccessibleName(tr("About the selected font"));
    m_about->setMinimumHeight(m_about->fontMetrics().lineSpacing() * 2);
    m_about->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    v->addWidget(m_about);
    auto *row = new QHBoxLayout;
    m_remove = new QPushButton(tr("Remove from the Project"), this);
    m_remove->setObjectName(QStringLiteral("projectFontRemove"));
    m_again = new QPushButton(tr("Allow Again"), this);
    m_again->setObjectName(QStringLiteral("projectFontAgain"));
    m_again->setToolTip(tr("Takes back that the font was removed: a device that has it may send it again."));
    row->addWidget(m_remove);
    row->addWidget(m_again);
    row->addStretch(1);
    v->addLayout(row);
    m_send = new QCheckBox(tr("Send the fonts of this device that the project uses"), this);
    m_send->setObjectName(QStringLiteral("projectFontsSend"));
    v->addWidget(m_send);
    auto *license = new QLabel(ProjectFonts::licenseText(), this);
    license->setObjectName(QStringLiteral("projectFontsLicense"));
    license->setWordWrap(true);
    v->addWidget(license);
    auto *last = new QHBoxLayout;
    auto *close = new QPushButton(tr("Close"), this);
    close->setObjectName(QStringLiteral("projectFontsClose"));
    last->addStretch(1);
    last->addWidget(close);
    v->addLayout(last);

    connect(m_tree, &QTreeWidget::currentItemChanged, this, &ProjectFontsDialog::updateButtons);
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    connect(m_send, &QCheckBox::clicked, this, [this](bool on) {
        if (m_fonts)
            m_fonts->setAnswer(on ? ProjectFonts::Answer::Send : ProjectFonts::Answer::DoNotSend);
    });
    connect(m_remove, &QPushButton::clicked, this, [this] {
        const ProjectFonts::Row *r = current();
        if (!r || !m_fonts)
            return;
        const QString family = r->family;
        if (livesync::confirmAction(this, tr("Remove Font"),
                                    tr("Remove \"%1\" from this project? Devices that do not have it installed show its texts in another font "
                                       "from the next start on. The texts keep the name of the font.").arg(family),
                                    tr("Remove"))
            && m_fonts)
            m_fonts->remove(family);
    });
    connect(m_again, &QPushButton::clicked, this, [this] {
        const ProjectFonts::Row *r = current();
        if (r && m_fonts)
            m_fonts->addAgain(r->family);
    });
    if (m_fonts) {
        connect(m_fonts, &ProjectFonts::changed, this, &ProjectFontsDialog::refresh);
        connect(m_fonts, &QObject::destroyed, this, &QDialog::close); // (the project was closed)
        m_fonts->readNow();
    }
    refresh();
}

const ProjectFonts::Row *ProjectFontsDialog::current() const
{
    const int i = m_tree->currentItem() ? m_tree->currentItem()->data(0, Qt::UserRole).toInt() : -1;
    return i >= 0 && i < m_rows.size() ? &m_rows.at(i) : nullptr;
}

void ProjectFontsDialog::refresh()
{
    if (!m_fonts)
        return;
    const ProjectFonts::Row *was = current();
    const QString family = was ? was->family : QString();
    m_rows = m_fonts->rows();
    const bool shared = m_fonts->canChange();
    {
        const QSignalBlocker quiet(m_tree);
        m_tree->clear();
        for (int i = 0; i < m_rows.size(); ++i) {
            const ProjectFonts::Row &r = m_rows.at(i);
            auto *it = new QTreeWidgetItem(m_tree, {r.family, hereText(r), projectText(r, m_fonts->answer(), shared)});
            it->setData(0, Qt::UserRole, i);
            it->setToolTip(0, r.family);
            if (!r.missing && r.state != ProjectFonts::State::Damaged)
                it->setFont(0, QFont(r.family, font().pointSize()));
            if (r.family == family)
                m_tree->setCurrentItem(it);
        }
    }
    m_empty->setVisible(m_rows.isEmpty());
    m_empty->setText(m_fonts->read() ? tr("This project names no font of its own.") : tr("The project's files are being read..."));
    {
        const QSignalBlocker quiet(m_send);
        m_send->setChecked(m_fonts->answer() == ProjectFonts::Answer::Send);
    }
    m_send->setEnabled(shared);
    updateButtons();
}

void ProjectFontsDialog::updateButtons()
{
    const ProjectFonts::Row *r = current();
    const bool can = m_fonts && m_fonts->canChange();
    m_remove->setEnabled(can && r && !r->files.isEmpty());
    m_again->setEnabled(can && r && r->state == ProjectFonts::State::Removed);
    if (!r) {
        m_about->clear();
        return;
    }
    QString s;
    switch (r->state) {
    case ProjectFonts::State::InProject:
        s = tr("%n font file(s) in the project, %1.", nullptr, int(r->files.size())).arg(QLocale().formattedDataSize(r->bytes));
        if (r->missing)
            s += QLatin1Char(' ') + tr("This device cannot use them.");
        break;
    case ProjectFonts::State::NotSent:
        s = tr("This device has the font; other devices may not. It is sent when the box below is checked.");
        break;
    case ProjectFonts::State::Restricted:
        s = tr("The font itself says that its license does not allow passing it on. Install it on the other devices by hand.");
        break;
    case ProjectFonts::State::NoFile:
        s = tr("This device has no file of the font that could be sent. Install the font on the other devices by hand.");
        break;
    case ProjectFonts::State::Removed:
        s = tr("The font was taken out of the project; no device sends it again by itself.");
        break;
    case ProjectFonts::State::NotHere:
        s = tr("Its texts are shown in another font here and keep the name of this one. Install it on this device by hand, or open the "
               "project on a device that has it and send it from there.");
        break;
    case ProjectFonts::State::Damaged:
        s = tr("The file is not a sound font and is not used. It can be removed.");
        break;
    }
    m_about->setText(s);
}

namespace livesync {

ProjectFontsDialog *showProjectFontsDialog(QWidget *parent, ProjectFonts *fonts)
{
    static QPointer<ProjectFontsDialog> open;
    if (!fonts)
        return nullptr;
    if (open && open->property("qbFonts").value<QObject *>() != fonts) {
        open->close();
        open = nullptr;
    }
    if (!open) {
        open = new ProjectFontsDialog(fonts, parent);
        open->setProperty("qbFonts", QVariant::fromValue<QObject *>(fonts));
    }
    open->show();
    open->raise();
    open->activateWindow();
    return open;
}

} // namespace livesync

} // namespace qb
