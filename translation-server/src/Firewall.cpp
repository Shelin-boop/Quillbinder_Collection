#include "Firewall.h"

#include <QCoreApplication>
#include <QDir>
#include <QThread>

#include <memory>
#include <string>
#include <utility>

#include <windows.h>
#include <netfw.h>
#include <shellapi.h>

namespace qbts {

namespace {

QString ownProgram() { return QDir::toNativeSeparators(QCoreApplication::applicationFilePath()); }

QString systemFolder()
{
    wchar_t folder[MAX_PATH + 1] = {};
    GetSystemDirectoryW(folder, MAX_PATH);
    return QString::fromWCharArray(folder);
}

// one COM object, released at the end of its block
template<typename T> struct Com {
    T *p = nullptr;
    Com() = default;
    Com(const Com &) = delete;
    Com &operator=(const Com &) = delete;
    ~Com()
    {
        if (p)
            p->Release();
    }
    T *operator->() const { return p; }
    void **out() { return reinterpret_cast<void **>(&p); }
};

QString taken(BSTR text)
{
    const QString s = text ? QString::fromWCharArray(text, int(SysStringLen(text))) : QString();
    SysFreeString(text);
    return s;
}

QString expanded(const QString &path)
{
    if (!path.contains(QLatin1Char('%')))
        return path;
    wchar_t to[32768];
    const DWORD n = ExpandEnvironmentStringsW(reinterpret_cast<const wchar_t *>(path.utf16()), to, DWORD(std::size(to)));
    return n > 0 && n <= std::size(to) ? QString::fromWCharArray(to) : path;
}

// Windows' own list of rules. Reading it needs no rights of the administrator.
Firewall::Report ask()
{
    Firewall::Report r;
    Com<INetFwPolicy2> policy;
    if (FAILED(CoCreateInstance(__uuidof(NetFwPolicy2), nullptr, CLSCTX_INPROC_SERVER, __uuidof(INetFwPolicy2), policy.out())))
        return r;
    long now = 0;
    if (FAILED(policy->get_CurrentProfileTypes(&now)))
        return r;
    for (const NET_FW_PROFILE_TYPE2 bit : {NET_FW_PROFILE2_DOMAIN, NET_FW_PROFILE2_PRIVATE, NET_FW_PROFILE2_PUBLIC}) {
        if (!(now & bit))
            continue;
        VARIANT_BOOL on = VARIANT_TRUE, all = VARIANT_FALSE;
        NET_FW_ACTION unasked = NET_FW_ACTION_BLOCK;
        if (FAILED(policy->get_FirewallEnabled(bit, &on)) || FAILED(policy->get_BlockAllInboundTraffic(bit, &all))
            || FAILED(policy->get_DefaultInboundAction(bit, &unasked)))
            return r;
        r.profiles << Firewall::Report::Profile{int(bit), on != VARIANT_FALSE, all != VARIANT_FALSE, unasked == NET_FW_ACTION_ALLOW};
    }
    Com<INetFwRules> rules;
    Com<IUnknown> each;
    Com<IEnumVARIANT> list;
    if (FAILED(policy->get_Rules(&rules.p)) || FAILED(rules->get__NewEnum(&each.p))
        || FAILED(each->QueryInterface(__uuidof(IEnumVARIANT), list.out())))
        return r;
    for (;;) {
        VARIANT v;
        VariantInit(&v);
        ULONG got = 0;
        if (list->Next(1, &v, &got) != S_OK || got != 1)
            break;
        Com<INetFwRule> rule;
        if (v.vt == VT_DISPATCH && v.pdispVal)
            v.pdispVal->QueryInterface(__uuidof(INetFwRule), rule.out());
        VariantClear(&v);
        if (!rule.p)
            continue;
        NET_FW_RULE_DIRECTION direction = NET_FW_RULE_DIR_OUT;
        VARIANT_BOOL enabled = VARIANT_FALSE;
        rule->get_Direction(&direction);
        rule->get_Enabled(&enabled);
        if (direction != NET_FW_RULE_DIR_IN || enabled == VARIANT_FALSE)
            continue;   // (most of the several hundred)
        Firewall::Rule o;
        BSTR text = nullptr;
        if (SUCCEEDED(rule->get_ApplicationName(&text)))
            o.program = expanded(taken(text));
        text = nullptr;
        if (SUCCEEDED(rule->get_ServiceName(&text)))
            o.limited = !taken(text).isEmpty();
        text = nullptr;
        LONG protocol = 256, profiles = 0;
        rule->get_Protocol(&protocol);
        o.protocol = int(protocol);
        if (SUCCEEDED(rule->get_LocalPorts(&text)))
            o.ports = taken(text);
        rule->get_Profiles(&profiles);
        o.profiles = int(profiles);
        NET_FW_ACTION action = NET_FW_ACTION_BLOCK;
        rule->get_Action(&action);
        o.allow = action == NET_FW_ACTION_ALLOW;
        Com<INetFwRule3> more;
        text = nullptr;
        if (SUCCEEDED(rule->QueryInterface(__uuidof(INetFwRule3), more.out())) && SUCCEEDED(more->get_LocalAppPackageId(&text)))
            o.limited = !taken(text).isEmpty() || o.limited;
        r.rules << o;
    }
    r.read = true;
    return r;
}

Firewall::Report askInItsThread()
{
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const Firewall::Report r = ask();
    if (SUCCEEDED(com))
        CoUninitialize();
    return r;
}

// Runs the command with the administrator's rights, after Windows' own question. cmd.exe and netsh.exe come from Windows' folder: no file
// that another program could have exchanged gets these rights.
int runAsAdministrator(const QString &command, HWND window)
{
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const std::wstring folder = systemFolder().toStdWString(), cmd = folder + L"\\cmd.exe";
    const std::wstring arguments = (QStringLiteral("/d /s /c \"") + command + QLatin1Char('"')).toStdWString();
    SHELLEXECUTEINFOW x = {};
    x.cbSize = sizeof x;
    x.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    x.hwnd = window;
    x.lpVerb = L"runas";
    x.lpFile = cmd.c_str();
    x.lpParameters = arguments.c_str();
    x.lpDirectory = folder.c_str();
    x.nShow = SW_HIDE;
    int result = -1;
    if (ShellExecuteExW(&x) && x.hProcess) {
        DWORD code = 1;
        if (WaitForSingleObject(x.hProcess, 60000) == WAIT_OBJECT_0)
            GetExitCodeProcess(x.hProcess, &code);
        CloseHandle(x.hProcess);
        result = int(code);
    } else if (GetLastError() != ERROR_CANCELLED) {
        result = 1;
    }
    if (SUCCEEDED(com))
        CoUninitialize();
    return result;
}

bool hasPort(const QString &ports, quint16 port)
{
    const QList<QStringView> parts = QStringView(ports).split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QStringView part : parts) {
        const QStringView p = part.trimmed();
        if (p == QLatin1String("*"))
            return true;
        const qsizetype to = p.indexOf(QLatin1Char('-'));
        const int first = p.left(to < 0 ? p.size() : to).toInt(), last = to < 0 ? first : p.mid(to + 1).toInt();
        if (first > 0 && port >= first && port <= last)
            return true;
    }
    return false;
}

const QLatin1String kRule("Quillbinder Translation Server");
// the addresses that the server answers (qb::translation::isLocalAddress): the home network and a private VPN
const QLatin1String kFrom("10.0.0.0/8,172.16.0.0/12,192.168.0.0/16,169.254.0.0/16,100.64.0.0/10");

QString netsh() { return QStringLiteral("\"%1\\netsh.exe\" advfirewall firewall ").arg(systemFolder()); }

} // namespace

// Windows' order: a rule that blocks wins over every rule that lets in. (When the person says no to Windows' own question at the first
// start of a server, Windows makes such a rule for the program.)
Firewall::State Firewall::judge(const Report &report, const QString &program, quint16 port)
{
    if (!report.read)
        return State::Unknown;
    const QString own = QDir::cleanPath(QDir::fromNativeSeparators(program));
    bool on = false, open = true;
    for (const Report::Profile &p : report.profiles) {
        if (!p.on)
            continue;
        on = true;
        bool allowed = p.allowsUnasked, blocked = p.blocksAll;
        for (const Rule &r : report.rules) {
            if (!r.enabled || !r.inbound || r.limited || !(r.profiles & p.bit) || (r.protocol != 6 && r.protocol != 256))
                continue;
            const bool ours = QDir::cleanPath(QDir::fromNativeSeparators(r.program)).compare(own, Qt::CaseInsensitive) == 0;
            const bool all = r.ports.isEmpty() || r.ports == QLatin1String("*");
            // for this program, or for every program with this port
            if (ours ? !all && !hasPort(r.ports, port) : !r.program.isEmpty() || all || !hasPort(r.ports, port))
                continue;
            (r.allow ? allowed : blocked) = true;
        }
        open = open && allowed && !blocked;
    }
    return !on ? State::None : open ? State::Open : State::Closed;
}

QString Firewall::closeCommand(const QString &program)
{
    return netsh() + QStringLiteral("delete rule name=all dir=in program=\"%1\"").arg(QDir::toNativeSeparators(program));
}

// First every rule for this program goes (one that blocks it, one for an earlier port), then the two it needs come: the port, and the
// question "where is the server?" of the devices (mDNS). For every kind of network, because Windows counts a new home network as a
// public one; from the private addresses only.
QString Firewall::openCommand(const QString &program, quint16 port)
{
    const QString add = netsh() + QStringLiteral("add rule name=\"%1\" dir=in action=allow program=\"%2\" profile=any remoteip=%3 protocol=%4 localport=%5");
    const QString native = QDir::toNativeSeparators(program);
    return closeCommand(program) + QStringLiteral(" & ")
           + add.arg(kRule, native, kFrom, QStringLiteral("TCP"), QString::number(port)) + QStringLiteral(" && ")
           + add.arg(kRule, native, kFrom, QStringLiteral("UDP"), QStringLiteral("5353"));
}

Firewall::~Firewall()
{
    for (QThread *t : {m_looking.data(), m_opening.data()}) {
        if (t) {
            t->disconnect(this);
            t->wait();
            delete t;
        }
    }
}

void Firewall::set(State state)
{
    m_state = state;
    m_name = state == State::None ? QString() : QStringLiteral("Windows Firewall");
    emit changed();
}

// (in a thread: the list takes a moment, and the window is not to wait for it)
void Firewall::refresh(quint16 port)
{
    if (m_looking) {
        m_again = port;
        return;
    }
    auto report = std::make_shared<Report>();
    m_looking = QThread::create([report, look = m_look ? m_look : askInItsThread] { *report = look(); });
    connect(m_looking, &QThread::finished, this, [this, report, port] {
        m_looking->deleteLater();
        m_looking = nullptr;
        if (m_again) {
            const int next = std::exchange(m_again, 0);
            return refresh(quint16(next));
        }
        set(judge(*report, ownProgram(), port));
    });
    m_looking->start(QThread::LowPriority);
}

void Firewall::open(quint16 port)
{
    if (m_opening)
        return;
    const QString command = openCommand(ownProgram(), port);
    auto code = std::make_shared<int>(1);
    const HWND window = GetActiveWindow();   // (Windows' question comes in front of it, not behind)
    m_opening = QThread::create([code, command, window, run = m_run] { *code = run ? run(command) : runAsAdministrator(command, window); });
    connect(m_opening, &QThread::finished, this, [this, code, port] {
        m_opening->deleteLater();
        m_opening = nullptr;
        emit opened(*code == 0, *code > 0 ? tr("Windows Firewall did not take the rule. Is another program in charge of the firewall?") : QString());
        refresh(port);
    });
    m_opening->start();
}

bool Firewall::openAndWait(quint16 port)
{
    const QString command = openCommand(ownProgram(), port);
    return (m_run ? m_run(command) : runAsAdministrator(command, GetForegroundWindow())) == 0;
}

bool Firewall::closeAndWait()
{
    const QString command = closeCommand(ownProgram());
    return (m_run ? m_run(command) : runAsAdministrator(command, GetForegroundWindow())) == 0;
}

} // namespace qbts
