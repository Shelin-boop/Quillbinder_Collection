// SPDX-License-Identifier: GPL-3.0-or-later
// Based on the source preview 0.1.0 of the Story Arc Analyzer, changed for Quillbinder 0.108.0 (see Analysis.h).
#include "StoryArcTool.h"
#include "ArcWindow.h"

using namespace qb::tools;

QString StoryArcTool::name() const { return tr("Story Arc Analyzer"); }

QList<Command> StoryArcTool::commands() const
{
    Command c;
    c.key = QStringLiteral("story-arc.show");
    c.text = tr("Story Arc Analyzer\u2026");
    c.place = QStringLiteral("project");
    c.icon = QStringLiteral("view-statistics");
    c.toolTip = tr("The tension of the Draft, document by document, on this computer");
    c.needsProject = true;
    return {c};
}

void StoryArcTool::run(const QString &)
{
    if (!m_host || !m_host->hasProject())
        return;
    if (!m_window)
        m_window = new storyarc::ArcWindow(m_host, m_host->window());
    m_window->show();
    m_window->raise();
    m_window->activateWindow();
}

void StoryArcTool::shutdown()
{
    delete m_window.data();
    m_window = nullptr;
}

int StoryArcTool::openWindows() const { return m_window && m_window->isVisible() ? 1 : 0; }

QObject *StoryArcTool::window() const { return m_window.data(); }
