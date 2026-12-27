#pragma once
// The small world the random test of Live Sync runs in (0.111.0; tests/lsprobe_tests.cpp): one process holds several devices, each with
// the program's real collab::Service, real TLS connections over the loopback interface and real files, and this file simulates what is
// around them:
//
//   time      nothing waits: when no device has anything to do, the clock jumps to the next timer. Two minutes until a failover take
//             milliseconds, and the order of the timers is the same in every run.
//   chance    the ids and keys come from the seed, so that a run can be repeated exactly.
//   network   every device has an address of its own (127.0.<street>.10 and up). The way between two devices can be cut: Closed (both ends see
//             the connection end at once: a network switched off) or Silent (nothing arrives any more and nobody is told: out of range).
//   sleep     a device's timers and connections stand still and go on later.
//   disk      a device's disk can be full; and a device can be killed at its nth change of the disk: its folder is copied as it is at
//             that moment, its connections end, and nothing it does afterwards leaves a trace.
//
// How it works: the test program defines the system calls Qt and the program use for these things (ppoll, clock_gettime, getentropy,
// connect, accept4, write, linkat, renameat2, unlink ...). A program's own functions come before those of the shared libraries, so Qt
// uses them. Whose work is done at a moment is known because every QObject is noted for the device that was at work when it was
// made (Qt's hook for new objects), and every event is delivered as that device (App::notify). Linux only, and only for this suite.
#include <QGuiApplication>
#include <QString>

#include <functional>

namespace sim {

constexpr int kMaxDevices = 8;

// Sets the few variables Qt reads at its start (no processor random numbers, no GLib loop, a fixed hash seed) and starts the
// program again with them when they were not set. First thing in main().
void prepareProcess(int argc, char **argv);
// From here on time and chance are simulated. Before the application object is made.
void begin(quint64 seed);
// milliseconds since begin()
qint64 nowMs();
// How far the source of chance has got: two runs that took the same way have the same number at their ends.
quint64 trail();
// how long this run has taken really
qint64 realMs();

class App : public QGuiApplication {
public:
    using QGuiApplication::QGuiApplication;
    bool notify(QObject *receiver, QEvent *event) override;
};

// ---- the devices
// A device's program is started (again): what is made inside As(life) from now on belongs to it.
int newLife(int device);
bool isDead(int life);
struct As {
    explicit As(int life);
    ~As();
    As(const As &) = delete;
    As &operator=(const As &) = delete;

private:
    int before;
};
// The devices' addresses are 127.0.<street>.10 and up: runs at the same time on one machine take a street each. Before begin().
void setStreet(int street);
// what the device `device` has as its address
QString addressOf(int device);
// The device's calendar is wrong by so much from now on (ms; everything of the device that asks for the date gets it; the time that
// only runs forward is right, as on a real computer)
void setCalendarOffset(int device, qint64 ms);

// ---- the network
enum class Way { Open, Closed, Silent };
void setWay(int a, int b, Way way);
Way way(int a, int b);
void setAsleep(int device, bool on);
bool asleep(int device);

// ---- the disk
// the folder that is the device's disk
void setRoot(int device, const QString &folder);
void setDiskFull(int device, bool on);
bool diskFull(int device);
// The device dies at its nth change of the disk from now on (1 = the next one); `image` gets its folder as it is then. 0: never.
void dieAtChange(int device, int nth, const QString &image);
// it dies now
void dieNow(int device, const QString &image);
// the changes of the disk since dieAtChange() or resetChanges()
int changes(int device);
// The test's own work on the devices' folders (copies, looks at them): not counted, never refused
struct Free {
    Free();
    ~Free();
};
// copies a folder with everything in it; false when a file could not be copied
bool copyTree(const QString &from, const QString &to);
void removeTree(const QString &folder);

// ---- the loop
// lets `ms` of simulated time pass; ends sooner when `until` says so (true then)
bool run(qint64 ms, const std::function<bool()> &until = {});
// The test goes on only when it is alive: after `seconds` of real time in which run() was not reached again, or of no end at all, the
// process says where it was and ends itself with code 99.
void watch(int seconds, const std::function<QByteArray()> &where);

} // namespace sim
