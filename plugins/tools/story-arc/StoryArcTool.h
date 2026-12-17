// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// Writing tool "Story Arc Analyzer" (0.108.0, items 360 and 361; Project > Story Arc Analyzer...), a built-in part of the
// program (addons/tool-story-arc). Based on the source preview 0.1.0 of the Story Arc Analyzer, changed for Quillbinder (see
// Analysis.h).
#include "tools/ToolApi.h"

#include <QObject>
#include <QPointer>

namespace storyarc {
class ArcWindow;
}

class StoryArcTool : public QObject, public qb::tools::ToolInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QB_TOOL_IID)
    Q_INTERFACES(qb::tools::ToolInterface)
public:
    QString id() const override { return QStringLiteral("story-arc"); }
    QString name() const override;
    QString version() const override { return QStringLiteral("1.0"); }
    QList<qb::tools::Command> commands() const override;
    void setHost(qb::tools::ToolHost *host) override { m_host = host; }
    void run(const QString &commandKey) override;
    QString optionsPage() const override { return QString(); }
    qb::tools::OptionsSection *createOptions(QWidget *) override { return nullptr; }
    void shutdown() override;
    int openWindows() const override;

public slots:
    // for the tests: the open window (null: none)
    QObject *window() const;

private:
    qb::tools::ToolHost *m_host = nullptr;
    QPointer<storyarc::ArcWindow> m_window;
};
