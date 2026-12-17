#pragma once
// The system's key store (0.99.0, to-do item 113): the passphrase of the writer's key is remembered per device, so
// that it is typed once and the key is unlocked at the start of each session. Behind this small interface:
//   - system(): QtKeychain 0.18.0 (src/third_party/qtkeychain): Linux KWallet (kwalletd6 on Plasma 6, kwalletd5) or
//     the Secret Service (GNOME and others; libsecret loaded at run time), Windows Credential Manager, Android
//     Keystore. Never QtKeychain's "insecure fallback" (a plain file). A build without QtKeychain, or a system
//     without a key store: Status::NoBackend, and the writer types the passphrase once per session.
//   - the Quillbinder wallet (0.99.0, Live Sync; Wallet.h): where the system has no key store, system() falls back to the
//     wallet (one file in the data folder, sealed under a master passphrase that is asked once per program session
//     through Wallet::setUnlockHandler). Without a handler (or when the writer cancels) the answer is the same as
//     before: NoBackend (or Denied after a cancel).
//   - memory(): kept in memory only, for the tests (builds with the test switches: QB_TEST_KEYSTORE=memory makes
//     system() one too, shared by the whole program run).
// Test builds: QB_TEST_KEYSTORE=file:<path> keeps the entries in one plain file (so that program instances of a test keep
// their identities across restarts; never in a release build).
// The calls wait for the store's answer (the store may show a dialog of its own, e.g. KWallet asking for the wallet's
// password); meanwhile the program's windows are drawn, but take no input.
#include <QByteArray>
#include <QString>
#include <QStringList>
#include <atomic>
#include <functional>
#include <memory>

class QObject;

namespace qb {
namespace crypto {

class Wallet;

class KeyStore {
public:
    enum class Status {
        Ok,
        NotFound,  // nothing kept under that name
        NoBackend, // no key store on this system (or in this build)
        Denied,    // the store refused (locked, or the writer said no)
        Failed,    // anything else (the store's words in *error)
    };
    virtual ~KeyStore() = default;
    // what it is, for the writer ("KWallet or the Secret Service", "Windows Credential Manager", ...)
    virtual QString name() const = 0;
    virtual Status write(const QString &entry, const QByteArray &secret, QString *error = nullptr) = 0;
    virtual Status read(const QString &entry, QByteArray *secret, QString *error = nullptr) = 0;
    virtual Status remove(const QString &entry, QString *error = nullptr) = 0;

    // REST-5 (0.100.0): the calls without waiting. The answer comes later, always through the event loop of `context`'s thread (never
    // inside the call), as done(status, secret, error); `context` ends the callback when it is destroyed. The window stays usable
    // meanwhile; the writer's action that needs the answer goes on in `done`. A store that has no thread of its own for the call
    // (the test stores) answers at the next turn of the event loop.
    using Done = std::function<void(Status status, const QByteArray &secret, const QString &error)>;
    struct Pending {
        std::atomic<bool> finished{false};
        std::function<void()> onStop;
        // "Stop waiting": done is called at once with Failed and a sentence that says so; the late answer is dropped, and a
        // passphrase that the store takes after all is removed again (the writer was told that it was not kept)
        void stop()
        {
            if (onStop)
                onStop();
        }
    };
    virtual std::shared_ptr<Pending> readAsync(const QString &entry, QObject *context, Done done);
    virtual std::shared_ptr<Pending> writeAsync(const QString &entry, const QByteArray &secret, QObject *context, Done done);
    virtual std::shared_ptr<Pending> removeAsync(const QString &entry, QObject *context, Done done);

    // REST-5: the call of the sync functions above, made in the window's thread, shows a note with "Stop waiting" when the key
    // store has not answered after a few seconds (a wallet prompt that waits for the writer is not a hang, so the wait is the
    // writer's to end). The handler (set by the program's window) runs a small modal wait until `finished()` is true or the
    // writer stops; it returns true when the writer stopped. None set (the tests, a program without windows): the wait ends by
    // its own timeout.
    using WaitHandler = std::function<bool(const std::function<bool()> &finished)>;
    static void setWaitHandler(WaitHandler handler);
    static WaitHandler currentWaitHandler();

    // ---- 0.103.0 (item 212): where this device keeps its secrets, by the writer's choice: the system's key store (with the Quillbinder
    // wallet where a system has none), or the wallet alone, under a PIN of the writer's. Kept in the program's settings; System until the
    // writer chose.
    enum class Place { System, Pin };
    static Place place();
    static bool placeChosen();         // the writer chose, either way
    static void setPlace(Place place); // the setting alone: what is kept is moved by moveSecrets()
    // the two places themselves, whatever is chosen
    static KeyStore &at(Place place);
    // Copies `entries` (those that are there) from one store to the other, and reads each one back: all of them, or none (what was copied
    // before a failure is taken out again) and false with *error. Nothing is removed from `from`; *moved gets the names that were copied.
    static bool moveSecrets(KeyStore &from, KeyStore &to, const QStringList &entries, QStringList *moved, QString *error = nullptr);

    // 0.106.2: the sentence after "Stop waiting" (a write: the passphrase was not kept), with where to choose the Quillbinder PIN
    static QString stoppedWaitingText(bool write);
    // the service name entries are kept under ("Quillbinder")
    static QString service();
    // the entry of a key's passphrase: "OpenPGP passphrase <fingerprint>"
    static QString passphraseEntry(const QString &fingerprint);
    // the system's key store (see above); the program keeps one
    static KeyStore &system();
    // the system's store with a wallet behind it, as system() builds it (for the tests: any primary, any wallet)
    static std::unique_ptr<KeyStore> withWallet(std::unique_ptr<KeyStore> primary, Wallet *wallet);
    // a store in memory (a new, empty one each time)
    static std::unique_ptr<KeyStore> memory();
};

} // namespace crypto
} // namespace qb
