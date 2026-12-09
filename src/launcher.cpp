#include "launcher.h"

#include "appconfig.h"
#include "winapps.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>

#ifdef Q_OS_WIN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#  include <objbase.h>
#  include <shellapi.h>
#  include <shlobj.h>
#endif

namespace {

#ifdef Q_OS_WIN
void hideConsoleWindow(QProcess::CreateProcessArguments *args)
{
    args->flags |= CREATE_NO_WINDOW;
    args->startupInfo->dwFlags |= STARTF_USESHOWWINDOW;
    args->startupInfo->wShowWindow = SW_HIDE;
}

// 走 ShellExecuteEx：行为跟资源管理器里双击一模一样。
// verb 传 L"open" 就是正常打开；传 L"runas" 就是"以管理员身份运行"（会弹 UAC）。
bool shellExecute(const QString &file, const QString &params, const QString &workDir,
                  const wchar_t *verb, int showCmd)
{
    const QString nativeFile = QDir::toNativeSeparators(file);
    const QString nativeDir = workDir.isEmpty() ? QString() : QDir::toNativeSeparators(workDir);

    SHELLEXECUTEINFOW sei;
    ZeroMemory(&sei, sizeof(sei));
    sei.cbSize = sizeof(sei);
    // 不加这个标志的话 ShellExecuteEx 可能异步返回，那时下面这些缓冲区已经没了
    sei.fMask = SEE_MASK_NOASYNC;
    sei.lpVerb = verb;
    sei.lpFile = reinterpret_cast<LPCWSTR>(nativeFile.utf16());
    sei.lpParameters = params.isEmpty() ? nullptr : reinterpret_cast<LPCWSTR>(params.utf16());
    sei.lpDirectory = nativeDir.isEmpty() ? nullptr : reinterpret_cast<LPCWSTR>(nativeDir.utf16());
    sei.nShow = showCmd;
    return ShellExecuteExW(&sei) != FALSE;
}
#endif

// 展开 %LOCALAPPDATA% 等环境变量（资源管理器运行 .lnk 会自动展开，CreateProcess 不会）
QString expandEnvVars(const QString &text)
{
#ifdef Q_OS_WIN
    if (!text.contains(QLatin1Char('%')))
        return text;
    const wchar_t *src = reinterpret_cast<const wchar_t *>(text.utf16());
    const DWORD need = ExpandEnvironmentStringsW(src, nullptr, 0);
    if (need == 0 || need > 32768)
        return text;
    QString out(static_cast<int>(need), QChar());
    const DWORD written =
        ExpandEnvironmentStringsW(src, reinterpret_cast<wchar_t *>(out.data()), need);
    if (written == 0 || written > need)
        return text;
    out.resize(static_cast<int>(written - 1));
    return out;
#else
    return text;
#endif
}

// bat/cmd/ps1 走的是 shell 命令行：换行符可以直接起新命令，
// 参数里不允许出现（多行输入框里很容易误粘进来）
QString sanitizeArgsForShell(const QString &args)
{
    QString s = args;
    s.remove(QLatin1Char('\r'));
    s.remove(QLatin1Char('\n'));
    return s.trimmed();
}

bool startSilent(const QString &program, const QStringList &arguments, const QString &workDir)
{
    QProcess proc;
    proc.setProgram(program);
    proc.setArguments(arguments);
    if (!workDir.isEmpty())
        proc.setWorkingDirectory(workDir);
#ifdef Q_OS_WIN
    proc.setCreateProcessArgumentsModifier(hideConsoleWindow);
#endif
    return proc.startDetached();
}

// 带参数启动：参数是用户写的一整串，直接当命令行尾巴丢给 CreateProcess，
// 不再经过 Qt 的逐项加引号（否则 "a b" 这种写法会被改掉）。
bool startWithArgs(const QString &program, const QString &nativeArgs, const QString &workDir)
{
    QProcess proc;
    proc.setProgram(program);
    if (!workDir.isEmpty())
        proc.setWorkingDirectory(workDir);
#ifdef Q_OS_WIN
    proc.setNativeArguments(nativeArgs);
    proc.setCreateProcessArgumentsModifier(hideConsoleWindow);
#else
    proc.setArguments(QProcess::splitCommand(nativeArgs));
#endif
    return proc.startDetached();
}

// 找可用的 Python：设置里指定的优先，其次 PATH 里的 pythonw / pyw / python
// 注意：Store 版 Python 在 WindowsApps 下也是 0 字节别名（真身在 Program Files\WindowsApps），
// 所以不能按文件大小过滤，别名本身可以正常启动
QString resolvePython()
{
    const QString configured = AppConfig::instance().pythonPath();
    if (!configured.isEmpty() && QFile::exists(configured))
        return configured;

    const QStringList candidates = {QStringLiteral("pythonw.exe"), QStringLiteral("pyw.exe"),
                                    QStringLiteral("python.exe")};
    for (const QString &name : candidates) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty())
            return found;
    }
    return QString();
}

// 沿着 .lnk 快捷方式链条最多跟踪 5 层（带循环保护），返回最终存在的目标路径；
// 目标不存在或无法解析时停留在最后一个存在的路径（通常是 .lnk 自身）。
QString resolveShortcutChain(const QString &path)
{
    QString current = QFileInfo(path).absoluteFilePath();
    QSet<QString> visited;
    for (int depth = 0; depth < 5; ++depth) {
        const QFileInfo fi(current);
        if (fi.suffix().compare(QStringLiteral("lnk"), Qt::CaseInsensitive) != 0)
            break;
        const QString key = current.toLower();
        if (visited.contains(key))
            break;
        visited.insert(key);

        const QString target = fi.symLinkTarget();
        if (target.isEmpty())
            break;
        const QFileInfo tfi(target);
        if (!tfi.exists())
            break;
        current = tfi.absoluteFilePath();
    }
    return current;
}

} // namespace

bool Launcher::run(const QString &path, const QString &args)
{
    // 商店应用（UWP）：没有真实文件，按 AUMID 激活
    if (WinApps::isShellAppPath(path))
        return WinApps::activate(WinApps::aumidFromPath(path), args.trimmed());

    const QFileInfo fi(path);
    if (!fi.exists())
        return false;

    const QString suffix = fi.suffix().toLower();
    const QString nativePath = QDir::toNativeSeparators(fi.absoluteFilePath());
    const QString workDir = fi.absolutePath();
    const QString extra = args.trimmed();
    const bool hasArgs = !extra.isEmpty();

    // 带参数启动：把程序本身找出来，参数原样接在后面。
    // 文件夹没有"命令行参数"这回事（走 startWithArgs 只会失败），直接按普通方式打开
    if (hasArgs && !fi.isDir()) {
        QString program = nativePath;
        QString dir = workDir;

        // .lnk 自己吃不下参数，先沿快捷方式链条解析出最终目标程序，再把参数给它
        if (suffix == "lnk") {
            const QString target = resolveShortcutChain(fi.absoluteFilePath());
            if (!target.isEmpty() && target != fi.absoluteFilePath()) {
                program = QDir::toNativeSeparators(target);
                dir = QFileInfo(target).absolutePath();
            }
        }

        const QString expanded = expandEnvVars(extra);
        const QString progSuffix = QFileInfo(program).suffix().toLower();
        if (progSuffix == "bat" || progSuffix == "cmd") {
            // 参数原样丢给 shell，由它套 cmd /c ""脚本" 参数"
            return shellExecute(program, sanitizeArgsForShell(expanded), dir, L"open",
                                SW_SHOWNORMAL);
        }
        if (progSuffix == "ps1") {
            return startWithArgs(QStringLiteral("powershell.exe"),
                                 QStringLiteral("-NoProfile -ExecutionPolicy Bypass -File \"%1\" %2")
                                     .arg(program, sanitizeArgsForShell(expanded)),
                                 dir);
        }
        if (progSuffix == "py") {
            const QString python = resolvePython();
            if (python.isEmpty())
                return false;
            return startWithArgs(python,
                                 QStringLiteral("\"%1\" %2")
                                     .arg(program, sanitizeArgsForShell(expanded)),
                                 dir);
        }
        if (progSuffix == "exe" || progSuffix.isEmpty()) {
            // 不能套 CREATE_NO_WINDOW + SW_HIDE，否则 GUI 主窗口会被隐藏；走 shell 打开
            return shellExecute(program, expanded, dir, L"open", SW_SHOWNORMAL);
        }
        // 其它类型没有"命令行参数"这回事，按普通方式打开
    }

    if (suffix == "bat" || suffix == "cmd") {
        // 以前是 cmd.exe /c + CREATE_NO_WINDOW + SW_HIDE：控制台窗口被藏起来了，
        // 需要交互或看输出的脚本（比如 start_napcat.bat 要扫码登录、要一直挂着）就表现成
        // "点了没反应"。交给 shell 打开，和双击 .bat 完全一致：控制台可见，
        // 里面的 start / pause / 交互都正常。
        return shellExecute(nativePath, QString(), workDir, L"open", SW_SHOWNORMAL);
    }

    if (suffix == "ps1") {
        return startSilent("powershell.exe",
                           {"-NoProfile", "-ExecutionPolicy", "Bypass", "-File", nativePath},
                           workDir);
    }

    if (suffix == "py") {
        const QString python = resolvePython();
        if (python.isEmpty())
            return false; // 没有可用的 Python，交给上层提示
        return startSilent(python, {nativePath}, workDir);
    }

    // exe / lnk / url / 文件夹 / 其他文档：交给 Shell 打开，行为与资源管理器一致
    return QDesktopServices::openUrl(QUrl::fromLocalFile(fi.absoluteFilePath()));
}

bool Launcher::runAsAdmin(const QString &path, const QString &args)
{
#ifdef Q_OS_WIN
    // 商店应用（UWP）没有可提权的进程，还是按 AUMID 激活；
    // 调用方看到返回值就知道"这不是以管理员身份跑的"
    if (WinApps::isShellAppPath(path))
        return WinApps::activate(WinApps::aumidFromPath(path), args.trimmed());

    const QFileInfo fi(path);
    if (!fi.exists())
        return false;

    QString file = fi.absoluteFilePath();
    QString dir = fi.absolutePath();
    const QString params = sanitizeArgsForShell(expandEnvVars(args));

    // .lnk 提权要提权它最终指向的那个程序，参数得我们自己接上去
    if (fi.suffix().compare(QStringLiteral("lnk"), Qt::CaseInsensitive) == 0) {
        const QString target = resolveShortcutChain(fi.absoluteFilePath());
        if (!target.isEmpty() && target != fi.absoluteFilePath()) {
            file = target;
            dir = QFileInfo(target).absolutePath();
        }
    }

    const QString progSuffix = QFileInfo(file).suffix().toLower();

    // 脚本类：真正要提权的是解释器，脚本路径当第一个参数
    if (progSuffix == "ps1") {
        const QString script = QStringLiteral("-NoProfile -ExecutionPolicy Bypass -File \"%1\"")
                                   .arg(QDir::toNativeSeparators(file));
        return shellExecute(QStringLiteral("powershell.exe"),
                            params.isEmpty() ? script
                                             : script + QLatin1Char(' ') + params,
                            dir, L"runas", SW_SHOWNORMAL);
    }
    if (progSuffix == "py") {
        const QString python = resolvePython();
        if (python.isEmpty())
            return false;
        const QString script =
            QStringLiteral("\"%1\"").arg(QDir::toNativeSeparators(file));
        return shellExecute(python,
                            params.isEmpty() ? script : script + QLatin1Char(' ') + params,
                            dir, L"runas", SW_SHOWNORMAL);
    }

    // .bat / .cmd / .exe / .url / 文件夹 / 解出目标的 .lnk：
    // 交给 shell 用 runas 动词提权，.bat 会被 cmd 接管，跟系统右键菜单里那条是同一个行为
    return shellExecute(file, params, dir, L"runas", SW_SHOWNORMAL);
#else
    Q_UNUSED(path)
    Q_UNUSED(args)
    return false;
#endif
}

void Launcher::revealInExplorer(const QString &path)
{
#ifdef Q_OS_WIN
    // 商店应用没有文件可定位，直接打开「所有应用」那个目录
    if (WinApps::isShellAppPath(path)) {
        ShellExecuteW(nullptr, L"open", L"shell:AppsFolder", nullptr, nullptr, SW_SHOWNORMAL);
        return;
    }

    const QString resolved = resolveShortcutChain(path);
    const QFileInfo fi(resolved);
    const QString native = QDir::toNativeSeparators(fi.absoluteFilePath());

    // 以前是 startDetached("explorer.exe", {"/select,", path})：一是 /select, 被拆成了
    // 两个参数，二是顺带套了 CREATE_NO_WINDOW + SW_HIDE，explorer 窗口直接"隐身"，
    // 看起来就是点了没反应。改用官方接口，选中并弹出所在文件夹。
    const HRESULT hrCo = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool uninit = SUCCEEDED(hrCo) && hrCo != S_FALSE;

    PIDLIST_ABSOLUTE pidl = ILCreateFromPathW(reinterpret_cast<PCWSTR>(native.utf16()));
    if (pidl) {
        const HRESULT hr = SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0);
        ILFree(pidl);
        if (uninit)
            CoUninitialize();
        if (SUCCEEDED(hr))
            return;
    } else if (uninit) {
        CoUninitialize();
    }

    // 兜底：至少把所在目录打开，别什么都不发生
    QDesktopServices::openUrl(
        QUrl::fromLocalFile(fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath()));
#else
    QProcess::startDetached("xdg-open", {QFileInfo(path).absolutePath()});
#endif
}

void Launcher::openContainingFolder(const QString &path)
{
    const QString resolved = resolveShortcutChain(path);
    const QFileInfo fi(resolved);
    QDesktopServices::openUrl(QUrl::fromLocalFile(fi.isDir() ? fi.absoluteFilePath()
                                                              : fi.absolutePath()));
}
