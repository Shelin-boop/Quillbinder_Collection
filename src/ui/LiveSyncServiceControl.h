#pragma once
// The service behind the screens (0.99.0, work package 5): implements LiveSyncControl (ui/LiveSyncControl.h) on a
// collab::Service that runs inside this program. The program that has Live Sync switched on runs the service itself (its
// socket serves the windows of other programs of this device); the status model it gives out stays the same object whether
// the service runs or not.
#include "core/collab/PutOnServer.h"
#include "core/collab/Service.h"
#include "ui/LiveSyncControl.h"

#include <QElapsedTimer>
#include <QPointer>
#include <QTimer>

namespace qb {
namespace livesync {

// Windows 0.100.0 (audit WINwincode-4): before the program ends for a setup program that replaces it (true), or after the
// setup did not start (false)
void prepareForSetup(bool on);

// 1.0 (card N3): what the service needs to switch WAN on with the program's settings (the device's internet key from the key
// store, the program's server, the secrets of projects' own servers); `on` false with *error when the key cannot be had
collab::Service::WanConfig wanConfigFromSettings(bool on, QString *error = nullptr);

class ServiceControl : public LiveSyncControl
{
    Q_OBJECT
public:
    // an own service with the default configuration (this device's identity and data folder), or one made by the caller
    // (suites); `external` is not owned
    explicit ServiceControl(collab::Service *external = nullptr, QObject *parent = nullptr);
    ~ServiceControl() override;

    collab::Service *service() const { return m_svc; }
    // called once when the program starts: with Live Sync switched on in the settings it waits to be used (0.103.0, item 212: until
    // 0.102.0 the service started here, and the key store asked for its password at every start of the program)
    void startIfEnabled();
    static constexpr int kServerWakeMs = 2000; // (0.112.0) after it, when a server with locks may ask this device
    bool waiting() const override { return m_waiting && !m_svc->isRunning(); }
    bool wake() override;

    collab::KeyAccess *keys() override { return m_svc->keyAccess(); }
    collab::StatusModel *model() override { return m_svc->statusModel(); }
    collab::StatusActions *actions() override { return m_svc->statusActions(); }
    bool enabled() const override { return m_svc->isRunning() || m_waiting; }
    void setEnabled(bool on) override;
    QString unavailableReason() const override { return m_unavailable; }
    QString deviceName() const override { return prefDeviceName(); }
    void setDeviceName(const QString &name) override;
    bool keepHosting() const override { return prefKeepHosting(); }
    void setKeepHosting(bool on) override;
    QStringList addresses() const override;
    int port() const override { return m_svc->port(); }
    QString fingerprint() const override { return m_svc->isRunning() ? m_svc->fingerprint() : QString(); }
    QString protocolText() const override;
    void removeDevice(const QString &deviceId) override;

    bool wanEnabled() const override { return m_svc->isRunning() || !m_waiting ? m_svc->wanOn() : prefWanOn(); }
    void setWanEnabled(bool on) override;
    WanInfo wanInfo() const override;
    void wanSettingsChanged() override;
    collab::WanServer projectServer(const QString &uuid) const override;
    bool setProjectServer(const QString &uuid, const collab::WanServer &server, QString *error) override;

    QList<DiscoveredDevice> discovered() const override;
    void openPairingWindow() override;
    void closePairingWindow() override;
    bool pairingWindowOpen() const override { return m_svc->pairingOpen(); }
    void pairWith(const QString &key) override;
    void pairWithAddress(const QString &address) override;
    void answerPairing(bool codesMatch) override { m_svc->confirmPairing(codesMatch); }
    void cancelPairing() override { m_svc->confirmPairing(false); }

    bool shareProject(const QString &folder, QString *error) override;
    EarlierSharing earlierSharing(const QString &folder) const override;
    QString takeFolderNote(const QString &uuid) override { return m_svc ? m_svc->takeFolderNote(uuid) : QString(); }
    bool putEarlierSharingAside(const QString &folder, QString *error) override;
    QList<RemoteProject> remoteProjects() const override;
    QList<CannotOpen> cannotOpen() const override;
    void noteCannotOpen(const QString &uuid, bool cannot) override { m_svc->noteCannotOpen(uuid, cannot); }
    void leaveCopy(const QString &uuid) override;
    void join(const QString &deviceId, const QString &uuid) override;
    QList<QPair<QString, QString>> reachableHosts() const override;
    void askToJoin(const QString &deviceId) override;
    void cancelAskToJoin() override { m_svc->cancelAskToJoin(); }
    QList<QPair<QString, QString>> projectsToOffer(const QString &deviceId) const override { return m_svc->projectsToOffer(deviceId); }
    void answerAccessAsk(const QString &deviceId, const QString &uuid, AccessEntry::Role role) override;
    void setPairingAccess(const QString &uuid, AccessEntry::Role role) override;

    QList<AccessEntry> access(const QString &uuid) const override;
    void setAccess(const QString &uuid, const QString &deviceId, AccessEntry::Role role) override;
    void setPriority(const QString &uuid, const QStringList &deviceIdsInOrder) override { m_svc->setPriority(uuid, deviceIdsInOrder); emit accessChanged(uuid); }
    void transferHosting(const QString &uuid, const QString &deviceId) override;
    QString mainServer(const QString &uuid) const override;

    QList<ServerDevice> servers() const override;
    QString putOnServerRefusal(const QString &folder, const QString &deviceId) const override;
    bool putOnServer(const QString &folder, const QString &deviceId, QString *error) override;
    QString puttingOnServer(int *step = nullptr) const override;
    QPair<int, int> puttingFiles() const override;
    QList<VaultQuestion> vaultQuestions() const override;
    void answerVault(const QString &server, const QString &kind, bool allow) override;

    QList<DraftInfo> drafts(const QString &uuid) const override;
    // "Keep hosting when the last window is closed": the program is about to end with projects hosted for other devices, so the
    // hosting goes to a Live Sync service process (`quillbinder --live-sync-service`), which shows its small status window. False when
    // there was nothing to hand over or the service process did not answer (then *problem says so). `program` is the program's file (default: this one).
    bool handOffHosting(const QString &program = QString(), QString *problem = nullptr);
    // the sentence for a pairing's end code (PAIRING_BUSY, MISMATCH, COMMITMENT ...); a sentence stays as it is
    static QString pairingReasonText(const QString &code);
    // a program that starts while such a service process runs asks it to end, then hosts in its own process again
    bool takeBackFromServiceProcess(int timeoutMs = 10000);
    void compareDraft(const QString &id) override { draftAction(DraftAction::Compare, id); }
    void keepDraftAsCopy(const QString &id) override { draftAction(DraftAction::KeepAsCopy, id); }
    void takeOverDraft(const QString &id) override { draftAction(DraftAction::TakeOver, id); }
    void deleteDraft(const QString &id) override;

    collab::JoinCode invite(const QString &uuid, QString *error) override { return m_svc->invite(uuid, error); }
    void endInvite(const collab::JoinCode &code) override { m_svc->endInvite(code.secret); }
    void answerJoin(bool allow, AccessEntry::Role role) override;
    void joinWithCode(const QString &codeOrLink) override;
    void cancelCodeJoin() override { m_svc->cancelCodeJoin(); }
    NetState netState(const QString &uuid) const override;

    void handOver(const QString &uuid, const QString &resource) override { m_svc->answerEditRequest(uuid, resource, true); }
    void decline(const QString &uuid, const QString &resource) override { m_svc->answerEditRequest(uuid, resource, false); }

    // 0.106.2 (item 270): one look of the follow of a join. The copy has no time limit: the message comes when it is whole, however
    // long it takes (before: "The copy did not finish in time." after 60 s, while the copy went on); only a copy that never starts
    // (no session after 60 s), that the host ends, or whose host cannot be reached for 5 minutes on end gives up.
    enum class JoinStep { Wait, Done, Failed, NeverStarted, HostGone };
    static JoinStep joinStep(bool haveSession, bool sessionFailed, bool copyWhole, qint64 waitedMs, qint64 offlineMs = 0);

private:
    bool startService(); // false: m_unavailable says why
    bool m_waiting = false, m_waking = false;
    void draftAction(DraftAction::Kind kind, const QString &id);
    // a join whose copy is under way: done when the copy is whole (or the service says it cannot)
    void followJoin(const QString &uuid, const QString &folder);
    void wire();
    void applyWan();
    QString m_wanError;
    collab::Service *m_svc = nullptr;
    bool m_owned = false;
    QString m_unavailable;
    QHash<QString, QTimer *> m_joins;
    QString m_codeUuid; // (card N4) the project of the join with a code under way
    mutable QElapsedTimer m_fetched;
    collab::PutOnServer *m_put = nullptr; // 0.111.0
    int m_putStep = 0;
};

} // namespace livesync
} // namespace qb
