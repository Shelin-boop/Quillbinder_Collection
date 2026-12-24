#pragma once
// 0.110.0: the writer's own translation server (the program "Quillbinder Translation Server" on a strong computer): this device finds
// it in the network, is paired with it by the six digits both show, tries the connection and forgets it. Opened from the Translation
// Helper's options (ToolHost::showTranslationServer); the connection itself: core/translation/ServerLink.h.
#include <QDialog>
#include <QPointer>

class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;

namespace qb {
namespace translation {
class ServerLink;
}

class TranslationServerDialog : public QDialog
{
    Q_OBJECT
public:
    explicit TranslationServerDialog(translation::ServerLink *link, QWidget *parent = nullptr);
    ~TranslationServerDialog() override;

    // "192.168.1.20", "192.168.1.20:50574" or a computer's name; false: nothing that can be an address
    static bool parseAddress(const QString &text, QString *host, quint16 *port);

private:
    void refresh();
    void refreshFound();
    void connectTo(const QString &host, quint16 port);
    void showCode(const QString &code, const QString &server);
    void ended(bool paired, const QString &reason);
    void done(int result) override;

    translation::ServerLink *m_link;
    QGroupBox *m_mine = nullptr, *m_find = nullptr, *m_codeBox = nullptr;
    QLabel *m_mineText = nullptr, *m_mineState = nullptr, *m_findText = nullptr, *m_codeText = nullptr, *m_code = nullptr, *m_message = nullptr;
    QPushButton *m_check = nullptr, *m_forget = nullptr, *m_other = nullptr, *m_connect = nullptr, *m_match = nullptr, *m_differ = nullptr;
    QListWidget *m_list = nullptr;
    QLineEdit *m_address = nullptr;
    bool m_another = false;        // paired, and looking for another server
    bool m_confirmed = false;
};

} // namespace qb
