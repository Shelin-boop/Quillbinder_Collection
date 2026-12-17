#include "core/VoiceEngine.h"

#include "core/AiEngine.h"
#include "core/TestSwitches.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QLibrary>
#include <QMutexLocker>

#if defined(Q_OS_WIN) && defined(_M_X64)
#include <intrin.h>
#endif

namespace qb {
namespace ai {

#if defined(Q_OS_WIN) && defined(_M_X64)
namespace {
// Windows 0.104.0 (item 199): what x86-64-v3 stands for (AVX, AVX2, BMI1, BMI2, F16C, FMA, LZCNT, MOVBE), and a system that
// saves the AVX registers; the faster build of libqbvoice needs it (Linux asks GCC's __builtin_cpu_supports, MSVC has no such)
bool hasX86_64v3()
{
    int r[4] = {0, 0, 0, 0};
    __cpuid(r, 0);
    if (r[0] < 7)
        return false;
    __cpuid(r, 1);
    const bool fma = r[2] & (1 << 12), movbe = r[2] & (1 << 22), osxsave = r[2] & (1 << 27), avx = r[2] & (1 << 28),
               f16c = r[2] & (1 << 29);
    if (!(fma && movbe && osxsave && avx && f16c) || (_xgetbv(0) & 0x6) != 0x6)
        return false;
    __cpuidex(r, 7, 0);
    const bool bmi1 = r[1] & (1 << 3), avx2 = r[1] & (1 << 5), bmi2 = r[1] & (1 << 8);
    __cpuid(r, static_cast<int>(0x80000000u));
    if (static_cast<unsigned>(r[0]) < 0x80000001u)
        return false;
    __cpuid(r, static_cast<int>(0x80000001u));
    const bool lzcnt = r[2] & (1 << 5);
    return bmi1 && avx2 && bmi2 && lzcnt;
}
} // namespace
#endif

QString voiceEngineId() { return QStringLiteral("voice-engine"); }

QString voiceLibrary()
{
    if (QB_TEST_ENV_SET("QB_VOICE_ENGINE_LIB")) {
        const QString f = QB_TEST_ENV("QB_VOICE_ENGINE_LIB");
        return QFileInfo::exists(f) ? QFileInfo(f).absoluteFilePath() : QString();
    }
    const PackageState p = package(voiceEngineId());
    if (!p.usable())
        return QString();
    const QString lib = p.dir + QStringLiteral("/engine/lib/");
#if defined(Q_OS_WIN)
    QString f;
#if defined(_M_X64)
    // (Windows 0.104.0) the faster build where the processor has what it needs, as on Linux; the other one runs everywhere
    if (hasX86_64v3())
        f = lib + QLatin1String(QBVOICE_LIBRARY_WINDOWS_AVX2);
#endif
    if (f.isEmpty() || !QFileInfo::exists(f))
        f = lib + QLatin1String(QBVOICE_LIBRARY_WINDOWS);
#elif defined(Q_OS_ANDROID)
    const QString f = lib + QLatin1String(QBVOICE_LIBRARY_ANDROID);
#else
    QString f;
#if defined(__x86_64__)
    // the faster build needs what x86-64-v3 stands for (processors since about 2013); the other one runs everywhere
    if (__builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma") && __builtin_cpu_supports("bmi2"))
        f = lib + QLatin1String(QBVOICE_LIBRARY_LINUX_AVX2);
#endif
    if (f.isEmpty() || !QFileInfo::exists(f))
        f = lib + QLatin1String(QBVOICE_LIBRARY_LINUX);
#endif
    return QFileInfo::exists(f) ? f : QString();
}

bool voiceEngineUsable(QString *why)
{
#if defined(__x86_64__) && defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    if (!__builtin_cpu_supports("sse4.2") || !__builtin_cpu_supports("popcnt")) { // (what x86-64-v2 stands for)
        if (why)
            *why = QCoreApplication::translate("qb::ai", "The small voices need a processor made after about 2009.");
        return false;
    }
#endif
    if (voiceLibrary().isEmpty()) {
        if (why)
            *why = QCoreApplication::translate("qb::ai", "The engine of the small voices is not installed.");
        return false;
    }
    if (why)
        why->clear();
    return true;
}

VoiceEngine &VoiceEngine::instance()
{
    static VoiceEngine e;
    return e;
}

bool VoiceEngine::ensureLoaded(QString *error)
{
    QMutexLocker g(&m_mutex);
    if (m_api)
        return true;
    auto failed = [&](const QString &why) {
        if (error)
            *error = why;
        return false;
    };
    QString why;
    if (!voiceEngineUsable(&why))
        return failed(why);
    auto *lib = new QLibrary(voiceLibrary());
    if (!lib->load()) {
        const QString e = lib->errorString();
        delete lib;
        return failed(QCoreApplication::translate("qb::ai", "The engine of the small voices could not be loaded: %1").arg(e));
    }
    auto get = reinterpret_cast<qbvoice_get_api_fn>(lib->resolve("qbvoice_get_api"));
    const qbvoice_api *api = get ? get(QBVOICE_API_VERSION) : nullptr;
    if (!api || api->version < QBVOICE_API_VERSION || api->size < int(sizeof(qbvoice_api))) {
        lib->unload();
        delete lib;
        return failed(QCoreApplication::translate("qb::ai", "The installed engine of the small voices is older than this version of "
                                                            "Quillbinder needs. Install it again from the settings page."));
    }
    m_lib = lib;
    m_api = api;
    return true;
}

QString VoiceEngine::version() const
{
    return m_api ? QString::fromUtf8(m_api->engine_version()) : QString();
}

void VoiceEngine::unloadForTests()
{
    QMutexLocker g(&m_mutex);
    if (m_lib) {
        m_lib->unload();
        delete m_lib;
    }
    m_lib = nullptr;
    m_api = nullptr;
}

} // namespace ai
} // namespace qb
