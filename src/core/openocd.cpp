// SPDX-License-Identifier: Apache-2.0
#include "openocd.h"
#include "core.h"
#include <cmath>
#include <algorithm>
#include <QTcpServer>
#include <string>
#include <limits>
#ifdef Q_OS_WIN
#include <QtCore/qt_windows.h>
#endif

namespace sw
{
namespace
{
constexpr qsizetype MaxLogBytes = 256 * 1024;

QJsonObject defaults()
{
    const auto found = QStandardPaths::findExecutable("openocd");
    return {
        {"executable", found.isEmpty() ? "openocd" : found},
        {"scripts_dir", ""},
        {"mode", "target"},
        {"board", ""},
        {"interface", ""},
        {"target", ""},
        {"transport", "default"},
        {"speed_khz", 0},
        {"adapter_serial", ""},
        {"reset_config", "board"},
        {"strategy", "program"},
        {"startup", "default"},
        {"verify", true},
        {"reset_run", true},
        {"timeout_ms", 120000},
        {"images", QJsonArray {}},
        {"rtt_mode", "managed"},
        {"rtt_address", ""},
        {"rtt_size", "0x100"},
        {"rtt_id", "SEGGER RTT"},
        {"rtt_channel", 0},
        {"rtt_poll_ms", 10},
        {"rtt_startup", "attach"},
        {"rtt_host", "127.0.0.1"},
        {"rtt_port", 0},
        {"rtt_gdb_port", 0},
        {"action", "flash"},
        {"before_target", QJsonArray {}},
        {"auto_reset_fallback", false},
        {"range_address", ""},
        {"range_length", ""},
        {"read_output", ""},
        {"custom_commands", QJsonArray {}},
        {"custom_script", ""},
        {"gdb_port", 3333},
        {"telnet_port", 4444},
        {"tcl_port", 6666}
    };
}

void checkChoice(const QJsonObject &object, const QString &key, const QStringList &values)
{
    if (!values.contains(object[key].toString())) { fail("OpenOCD " + key + " 选项无效"); }
}

QJsonObject normalized(const QJsonObject &base, const QJsonObject &patch)
{
    auto result = base;
    for (auto it = patch.begin(); it != patch.end(); ++it)
    {
        if (!base.contains(it.key())) { fail("未知 OpenOCD 设置：" + it.key()); }
        if (it->type() != base[it.key()].type()) { fail("OpenOCD 设置类型不正确：" + it.key()); }
        if (it->isString() && (it->toString().size() > 4096 || it->toString().contains(QChar::Null)))
        {
            fail("OpenOCD 设置文本过长或包含空字符");
        }
        result[it.key()] = *it;
    }
    checkChoice(result, "mode", {"board", "target"});
    checkChoice(result, "transport", {"default", "swd", "jtag", "hla_swd", "hla_jtag", "dapdirect_swd", "dapdirect_jtag", "swim"});
    checkChoice(result, "reset_config", {"board", "none", "software", "srst_only", "connect_under_reset", "connect_assert_srst", "srst_nogate"});
    checkChoice(result, "strategy", {"program", "esp"});
    checkChoice(result, "startup", {"default", "reset_init", "reset_halt", "halt"});
    checkChoice(result, "action", {"flash", "verify", "erase", "read", "probe", "reset", "halt", "resume", "server", "custom"});
    checkChoice(result, "rtt_mode", {"managed", "external"});
    checkChoice(result, "rtt_startup", {"attach", "resume", "reset_run"});
    const QMap<QString, QPair<int, int>> intRanges {
        {"rtt_channel", {0, 255}}, {"rtt_poll_ms", {1, 1000}},
        {"rtt_port", {0, 65535}}, {"rtt_gdb_port", {0, 65535}},
        {"gdb_port", {0, 65535}}, {"telnet_port", {0, 65535}}, {"tcl_port", {0, 65535}}
    };
    for (auto it = intRanges.begin(); it != intRanges.end(); ++it)
    {
        const double value = result[it.key()].toDouble();
        if (!std::isfinite(value) || value != std::floor(value) || value < it->first || value > it->second)
        {
            fail("OpenOCD 参数范围不正确：" + it.key());
        }
    }
    if (result["rtt_id"].toString().isEmpty() || result["rtt_id"].toString().toUtf8().size() > 15
        || result["rtt_id"].toString().contains('\n') || result["rtt_id"].toString().contains('\r'))
    {
        fail("RTT 标识应为 1..15 字节的单行文本");
    }
    for (const auto &key : {"speed_khz", "timeout_ms"})
    {
        const double value = result[key].toDouble();
        const int minimum = QString(key) == "timeout_ms" ? 5000 : 0;
        const int maximum = QString(key) == "timeout_ms" ? 600000 : 100000;
        if (!std::isfinite(value) || value != std::floor(value) || value < minimum || value > maximum)
        {
            fail(QString("OpenOCD %1 范围 %2..%3").arg(key).arg(minimum).arg(maximum));
        }
    }
    const auto beforeTarget = result["before_target"].toArray();
    if (beforeTarget.size() > 32) { fail("before_target 最多支持 32 条前置指令"); }
    for (const auto &line : beforeTarget)
    {
        if (!line.isString() || line.toString().size() > 512 || line.toString().contains(QChar::Null)
            || line.toString().contains('\n') || line.toString().contains('\r'))
        {
            fail("before_target 每项必须为单行 Tcl 字符串（最多 512 字符）");
        }
    }
    const auto customCommands = result["custom_commands"].toArray();
    if (customCommands.size() > 64) { fail("custom_commands 最多支持 64 条指令"); }
    for (const auto &line : customCommands)
    {
        if (!line.isString() || line.toString().size() > 4096 || line.toString().contains(QChar::Null))
        {
            fail("custom_commands 每项必须为有效字符串");
        }
    }
    const auto images = result["images"].toArray();
    if (images.size() > 16) { fail("OpenOCD 最多支持 16 个固件分段"); }
    for (const auto &value : images)
    {
        if (!value.isObject()) { fail("固件分段必须是对象"); }
        const auto image = value.toObject();
        for (auto it = image.begin(); it != image.end(); ++it)
        {
            if ((it.key() != "path" && it.key() != "address") || !it->isString()
                || it->toString().size() > 4096 || it->toString().contains(QChar::Null))
            {
                fail("固件分段只接受字符串 path 和 address");
            }
        }
    }
    return result;
}

QString executablePath(const QString &value)
{
    const auto path = QStandardPaths::findExecutable(value.trimmed());
    if (path.isEmpty()) { fail("未找到 OpenOCD 可执行文件，请选择 openocd 程序"); }
#ifdef Q_OS_WIN
    if (QFileInfo(path).suffix().compare("exe", Qt::CaseInsensitive) != 0)
    {
        fail("请选择 OpenOCD .exe，不支持批处理或 shell 脚本");
    }
#endif
    return QFileInfo(path).absoluteFilePath();
}

QString scriptsPath(const QString &executable, const QString &configured)
{
    if (!configured.trimmed().isEmpty())
    {
        const QFileInfo info(configured.trimmed());
        if (!info.isDir()) { fail("OpenOCD scripts 目录不存在"); }
        return info.absoluteFilePath();
    }
    const QDir root(QFileInfo(executable).absolutePath() + "/..");
    for (const auto &relative : {"share/openocd/scripts", "openocd/scripts", "scripts"})
    {
        const auto path = root.absoluteFilePath(relative);
        if (QFileInfo(path).isDir()) { return QDir::cleanPath(path); }
    }
    fail("未自动找到 scripts 目录，请选择所用 OpenOCD 发行包的 scripts 文件夹");
}

bool hasNonAscii(const QString &text)
{
    return std::any_of(text.begin(), text.end(), [](QChar character) { return character.unicode() > 127; });
}

QString nativeToolPath(const QString &path)
{
#ifdef Q_OS_WIN
    // Some Windows OpenOCD/Jim builds use ANSI fopen, not UTF-8 paths. An
    // existing 8.3 alias lets script libraries retain their relative includes.
    if (hasNonAscii(path))
    {
        const auto native = QDir::toNativeSeparators(path);
        const auto size = GetShortPathNameW(reinterpret_cast<LPCWSTR>(native.utf16()), nullptr, 0);
        if (size > 0)
        {
            std::wstring shortened(size, L'\0');
            const auto written = GetShortPathNameW(reinterpret_cast<LPCWSTR>(native.utf16()), shortened.data(), size);
            if (written > 0 && written < size)
            {
                const auto result = QString::fromWCharArray(shortened.data(), written);
                if (!hasNonAscii(result)) { return QDir::fromNativeSeparators(result); }
            }
        }
        fail("当前 OpenOCD 不兼容该配置目录的中文路径，且系统没有可用的短路径。请将 OpenOCD / .cfg 放到英文目录；中文固件文件会自动暂存兼容。路径：" + path);
    }
#endif
    return path;
}

// Tcl double-quoted words still substitute $, [] and backslashes. Escape all
// substitution syntax, including newlines; a filename can never become code.
QString tclWord(const QString &value)
{
    QString result = "\"";
    for (const auto c : value)
    {
        if (c == '\n') { result += "\\n"; }
        else if (c == '\r') { result += "\\r"; }
        else if (c == '\t') { result += "\\t"; }
        else
        {
            if (c == '\\' || c == '"' || c == '$' || c == '[' || c == ']' || c == '{' || c == '}') { result += '\\'; }
            result += c;
        }
    }
    return result + '"';
}

QString configPath(const QString &root, const QString &value, const QString &kind)
{
    if (value.trimmed().isEmpty()) { fail("请选择 OpenOCD " + kind + " 配置"); }
    const auto path = QDir::isAbsolutePath(value) ? value : QDir(root).absoluteFilePath(value);
    const QFileInfo info(path);
    if (!info.isFile() || info.suffix().compare("cfg", Qt::CaseInsensitive) != 0)
    {
        fail("配置文件不存在或不是 .cfg：" + path);
    }
    return nativeToolPath(QDir::fromNativeSeparators(info.absoluteFilePath()));
}

QString hexAddress(const QString &text)
{
    const auto trimmed = text.trimmed();
    static const QRegularExpression pattern("^(?:0[xX][0-9a-fA-F]{1,16}|[0-9]{1,20})$");
    bool ok = false;
    const auto number = trimmed.toULongLong(&ok, trimmed.startsWith("0x", Qt::CaseInsensitive) ? 16 : 10);
    if (!pattern.match(trimmed).hasMatch() || !ok) { fail("地址和范围应为 0x 开头的十六进制数或十进制数"); }
    return "0x" + QString::number(number, 16);
}

void addBinaryRange(QJsonArray &ranges, const QString &address, qint64 size)
{
    const quint64 first = address.toULongLong(nullptr, 16);
    const quint64 offset = quint64(size - 1);
    if (offset > std::numeric_limits<quint64>::max() - first)
    {
        fail("BIN 文件末地址超过 64 位地址空间：" + address);
    }
    const auto last = first + offset;
    for (qsizetype i = 0; i < ranges.size(); ++i)
    {
        const auto other = ranges[i].toObject();
        if (first <= other["end"].toString().toULongLong(nullptr, 16)
            && last >= other["start"].toString().toULongLong(nullptr, 16))
        {
            fail(QString("BIN 第 %1 段与第 %2 段地址重叠（%3 与 %4），请核对分区表")
                .arg(ranges.size() + 1).arg(i + 1).arg(address, other["start"].toString()));
        }
    }
    ranges.append(QJsonObject {{"start", address}, {"end", "0x" + QString::number(last, 16)}, {"bytes", size}});
}

QJsonObject diagnoseFailure(const QString &log, const QString &status, bool missingMarker)
{
    struct Rule
    {
        QString pattern;
        QString code;
        QString hint;
    };
    static const Rule rules[] {
        {"LIBUSB_ERROR_ACCESS", "usb_access", "检查 USB 驱动和当前用户的设备访问权限"},
        {"LIBUSB_ERROR_BUSY", "usb_busy", "检查其他调试器进程是否占用了探针"},
        {"address already in use", "port_busy", "核对监听端口和已有的调试服务"},
        {"can't find ", "script_missing", "检查 scripts 目录与配置中的引用路径"},
        {"no program_esp", "esp_command_missing", "核对 Espressif OpenOCD 版本与目标配置"},
        {"verification failed", "verify_failed", "核对固件版本和烧录地址，避免盲目重烧"},
        {"verify failed", "verify_failed", "核对固件版本和烧录地址，避免盲目重烧"},
        {"unable to find a matching", "probe_missing", "核对探针连接、接口配置和序列号"},
        {"init mode failed", "target_init", "检查目标供电、调试接线、接口速度与复位配置"}
    };
    if (status == "timed_out") { return {{"code", "timeout"}, {"hint", "检查目标响应和超时设置"}}; }
    for (const auto &rule : rules)
    {
        if (log.contains(rule.pattern, Qt::CaseInsensitive))
        {
            return {{"code", rule.code}, {"hint", rule.hint}, {"matched", rule.pattern}};
        }
    }
    if (missingMarker) { return {{"code", "missing_marker"}, {"hint", "未收到完成标记，请检查脚本是否提前退出"}}; }
    return {{"code", "unknown"}};
}

QString resetConfigCommand(const QString &wiring)
{
    if (wiring == "none") { return "reset_config none"; }
    if (wiring == "software") { return "reset_config none separate"; }
    if (wiring == "srst_only") { return "reset_config srst_only"; }
    if (wiring == "connect_under_reset") { return "reset_config srst_only connect_assert_srst"; }
    if (wiring == "connect_assert_srst" || wiring == "srst_nogate") { return "reset_config srst_only srst_nogate connect_assert_srst"; }
    return {};
}

QString firmwareType(const QString &suffix)
{
    if (suffix == "bin") { return "bin"; }
    if (suffix == "elf" || suffix == "axf") { return "elf"; }
    if (suffix == "hex" || suffix == "ihex") { return "ihex"; }
    if (suffix == "s19" || suffix == "srec" || suffix == "mot") { return "s19"; }
    return {};
}

QStringList initializeCommands(const QString &startup, bool connectionOnly)
{
    const auto reset = startup == "default" ? (connectionOnly ? "halt" : "reset init")
        : startup == "reset_init" ? "reset init" : startup == "reset_halt" ? "reset halt" : "halt";
    return {"init", reset};
}
}

OpenOcdService::OpenOcdService(QObject *parent) : QObject(parent), config(defaults())
{
#ifdef Q_OS_WIN
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *arguments)
    {
        arguments->flags |= CREATE_NO_WINDOW;
    });
#endif
    initializeRtt();
    process.setProcessChannelMode(QProcess::MergedChannels);
    deadline.setSingleShot(true);
    killTimer.setSingleShot(true);
    connect(&process, &QProcess::readyReadStandardOutput, this, &OpenOcdService::readOutput);
    connect(&process, &QProcess::finished, this, &OpenOcdService::finish);
    connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError processError)
    {
        if (processError == QProcess::FailedToStart && running)
        {
            error = "无法启动 OpenOCD：" + process.errorString();
            finish(-1, QProcess::CrashExit);
        }
    });
    connect(&deadline, &QTimer::timeout, this, [this] { stop("timed_out"); });
    connect(&killTimer, &QTimer::timeout, this, [this]
    {
        if (process.state() != QProcess::NotRunning) { process.kill(); }
    });
}

OpenOcdService::~OpenOcdService()
{
    closeRtt();
    disconnect(&process, nullptr, this, nullptr);
    if (process.state() != QProcess::NotRunning)
    {
        process.kill();
        process.waitForFinished(1500);
    }
}

void OpenOcdService::restore(const QJsonObject &saved)
{
    if (busy()) { fail("OpenOCD 运行期间不能恢复配置"); }
    config = normalized(defaults(), saved);
    ++configRevision;
    emit configurationChanged();
}

void OpenOcdService::configure(const QJsonObject &patch, qint64 expectedRevision)
{
    if (busy()) { fail("OpenOCD 正在运行，请完成或取消后再修改配置"); }
    if (expectedRevision != configRevision) { fail("OpenOCD 配置已更改，请重新读取 revision"); }
    const auto next = normalized(config, patch);
    if (next == config) { return; }
    config = next;
    ++configRevision;
    emit configurationChanged();
}

QJsonObject OpenOcdService::exportConfiguration() const
{
    return {
        {"format", "serial-workbench.openocd"},
        {"version", 1},
        {"title", title},
        {"configuration", config}
    };
}

void OpenOcdService::importConfiguration(const QJsonObject &document, qint64 expectedRevision)
{
    if (busy()) { fail("OpenOCD 正在运行，请完成或取消后再导入配置"); }
    if (expectedRevision != configRevision) { fail("OpenOCD 配置已更改，请重新读取 revision"); }

    for (auto field = document.begin(); field != document.end(); ++field)
    {
        if (!QStringList {"format", "version", "title", "configuration"}.contains(field.key()))
        {
            fail("未知 OpenOCD 配置文件字段：" + field.key());
        }
    }
    if (document["format"] != "serial-workbench.openocd" || document["version"] != 1
        || !document["configuration"].isObject())
    {
        fail("不支持的 OpenOCD 配置格式或版本");
    }

    auto nextTitle = title;
    if (document.contains("title"))
    {
        const auto value = document["title"];
        if (!value.isString() || value.toString().trimmed().isEmpty() || value.toString().size() > 200
            || value.toString().contains(QChar::Null))
        {
            fail("OpenOCD 配置名称应为 1..200 个字符");
        }
        nextTitle = value.toString().trimmed();
    }

    // Import replaces the configuration. Missing fields use defaults rather
    // than inheriting another board's firmware or probe settings.
    const auto next = normalized(defaults(), document["configuration"].toObject());
    if (next == config && nextTitle == title) { return; }

    config = next;
    title = nextTitle;
    ++configRevision;
    emit configurationChanged();
}

QJsonObject OpenOcdService::catalog(const QString &executable, const QString &scriptsDirectory) const
{
    QJsonObject result {{"boards", QJsonArray {}}, {"interfaces", QJsonArray {}}, {"targets", QJsonArray {}},
        {"truncated", false}, {"error", ""}};
    try
    {
        const auto program = executablePath(executable.isEmpty() ? config["executable"].toString() : executable);
        result["executable"] = program;
        const auto root = scriptsPath(program, scriptsDirectory.isEmpty() ? config["scripts_dir"].toString() : scriptsDirectory);
        result["scripts_dir"] = root;
        int count = 0;
        for (const auto &group : {"board", "interface", "target"})
        {
            QStringList names;
            QDirIterator files(QDir(root).filePath(group), {"*.cfg"}, QDir::Files, QDirIterator::Subdirectories);
            while (files.hasNext())
            {
                const auto file = files.next();
                if (++count > 4096)
                {
                    result["truncated"] = true;
                    break;
                }
                names.append(QDir(root).relativeFilePath(file));
            }
            names.sort(Qt::CaseInsensitive);
            result[QString(group) + "s"] = QJsonArray::fromStringList(names);
        }
    }
    catch (const std::exception &exception)
    {
        result["error"] = QString::fromUtf8(exception.what());
    }
    return result;
}

QJsonObject OpenOcdService::preview(const QString &requested) const
{
    static const QStringList SupportedOperations {
        "version", "connect", "flash", "verify", "erase", "read",
        "probe", "reset", "halt", "resume", "server", "custom", "rtt"
    };
    if (!SupportedOperations.contains(requested))
    {
        fail("OpenOCD operation 无效，支持：" + SupportedOperations.join("、"));
    }
    if (requested == "rtt" && config["rtt_mode"] == "external")
    {
        if (config["rtt_host"].toString().trimmed().isEmpty() || config["rtt_port"].toInt() == 0)
        {
            fail("接入已有 RTT 服务需要填写主机和端口（1..65535）");
        }
        return {{"view_id", viewId}, {"operation", requested}, {"revision", configRevision},
            {"writes_flash", false}, {"touches_hardware", false}, {"external", true},
            {"script", "只连接已有 RTT TCP 服务，不启动 OpenOCD、不发送数据、不复位目标。"}};
    }
    const auto program = executablePath(config["executable"].toString());
    const bool writesFlash = requested == "flash" || requested == "erase" || requested == "custom";
    QJsonObject result {{"view_id", viewId}, {"executable", program}, {"operation", requested}, {"revision", configRevision},
        {"writes_flash", writesFlash}, {"touches_hardware", requested != "version"}};
    if (requested == "version")
    {
        result["arguments"] = QJsonArray {"--version"};
        result["script"] = "";
        return result;
    }
    const auto root = scriptsPath(program, config["scripts_dir"].toString());
    const bool rtt = requested == "rtt";
    const bool server = requested == "server";
    const bool persistent = rtt || server;
    const int gdbPort = rtt ? config["rtt_gdb_port"].toInt() : server ? config["gdb_port"].toInt() : 0;
    const int telnetPort = server ? config["telnet_port"].toInt() : 0;
    const int tclPort = server ? config["tcl_port"].toInt() : 0;
    if (server)
    {
        if ((gdbPort && gdbPort == telnetPort) || (gdbPort && gdbPort == tclPort) || (telnetPort && telnetPort == tclPort))
        {
            fail("调试服务的 GDB、Telnet 与 Tcl 端口不能重复");
        }
    }
    QStringList setup {
        "bindto 127.0.0.1",
        "gdb_port " + (gdbPort ? QString::number(gdbPort) : "disabled"),
        "tcl_port " + (tclPort ? QString::number(tclPort) : "disabled"),
        "telnet_port " + (telnetPort ? QString::number(telnetPort) : "disabled")
    };
    const auto source = [&](const QString &kind)
    {
        return "source " + tclWord(configPath(root, config[kind].toString(), kind));
    };
    const auto appendBeforeTarget = [&]()
    {
        for (const auto &value : config["before_target"].toArray())
        {
            const auto line = value.toString().trimmed();
            if (!line.isEmpty()) { setup.append(line); }
        }
    };
    if (config["mode"] == "board")
    {
        appendBeforeTarget();
        setup.append(source("board"));
    }
    else
    {
        setup.append(source("interface"));
        if (config["transport"] != "default") { setup.append("transport select " + config["transport"].toString()); }
        appendBeforeTarget();
        setup.append(source("target"));
    }
    if (config["speed_khz"].toInt() > 0) { setup.append("adapter speed " + QString::number(config["speed_khz"].toInt())); }
    if (!config["adapter_serial"].toString().trimmed().isEmpty())
    {
        setup.append("adapter serial " + tclWord(config["adapter_serial"].toString().trimmed()));
    }
    const auto wiringCommand = resetConfigCommand(config["reset_config"].toString());
    if (!wiringCommand.isEmpty())
    {
        setup.append(wiringCommand);
    }
    QStringList commands;
    QJsonArray stagedImages;
    QJsonArray binaryRanges;
    const auto startup = config["startup"].toString();
    const auto validateRange = [&](QString &addressOut, QString &lengthOut)
    {
        addressOut = hexAddress(config["range_address"].toString());
        lengthOut = hexAddress(config["range_length"].toString());
        const auto length = lengthOut.mid(2).toULongLong(nullptr, 16);
        const auto first = addressOut.mid(2).toULongLong(nullptr, 16);
        if (length == 0 || first > std::numeric_limits<quint64>::max() - length)
        {
            fail("地址范围长度必须大于 0，且不能超出 64 位地址空间");
        }
    };
    if (rtt)
    {
        const auto address = hexAddress(config["rtt_address"].toString());
        const auto size = hexAddress(config["rtt_size"].toString());
        const auto length = size.mid(2).toULongLong(nullptr, 16);
        const auto first = address.mid(2).toULongLong(nullptr, 16);
        if (length == 0 || length > 16 * 1024 * 1024 || first > std::numeric_limits<quint64>::max() - length)
        {
            fail("RTT 搜索范围应为 1 字节到 16 MiB，且不能超出地址空间");
        }
        const int port = config["rtt_port"].toInt();
        if (port && port == gdbPort) { fail("RTT 与 GDB 端口不能相同"); }
        commands.append("init");
        if (config["rtt_startup"] == "reset_run") { commands.append({"reset run", "sleep 500"}); }
        else if (config["rtt_startup"] == "resume") { commands.append("resume"); }
        commands.append("rtt setup " + address + " " + size + " " + tclWord(config["rtt_id"].toString()));
        commands.append("rtt polling_interval " + QString::number(config["rtt_poll_ms"].toInt()));
        // Some OpenOCD releases report success from 'rtt start' before the
        // control block is available. Confirm it before exposing the TCP port.
        commands.append("for {set sw_rtt_try 0} {$sw_rtt_try < 8} {incr sw_rtt_try} {\n"
            "        if {![catch {rtt start; rtt channels} sw_rtt_error]} { break }\n"
            "        if {$sw_rtt_try == 7} { error \"RTT control block or channels not ready: $sw_rtt_error\" }\n"
            "        sleep 250\n"
            "    }");
        commands.append("rtt server start " + (port ? QString::number(port) : QString("@RTT_PORT@"))
            + " " + QString::number(config["rtt_channel"].toInt()));
        result["persistent"] = true;
        result["gdb_port"] = gdbPort;
    }
    else if (requested == "connect") { commands = initializeCommands(startup, true); }
    else if (requested == "probe")
    {
        commands = {"init", "targets", "flash banks"};
    }
    else if (requested == "reset")
    {
        commands = {"init", "catch {poll off}", "reset run"};
    }
    else if (requested == "halt")
    {
        commands = {"init", "halt"};
    }
    else if (requested == "resume")
    {
        commands = {"init", "catch {poll off}", "resume"};
    }
    else if (requested == "server")
    {
        commands = {"init", "catch {reset halt}"};
        result["persistent"] = true;
        result["gdb_port"] = gdbPort;
        result["telnet_port"] = telnetPort;
        result["tcl_port"] = tclPort;
    }
    else if (requested == "erase")
    {
        QString address;
        QString length;
        validateRange(address, length);
        commands = {"init", "reset init", "flash erase_address " + address + " " + length};
    }
    else if (requested == "read")
    {
        QString address;
        QString length;
        validateRange(address, length);
        const auto outputText = config["read_output"].toString().trimmed();
        if (outputText.isEmpty()) { fail("回读内存/Flash 需要指定输出文件路径 read_output"); }
        const QFileInfo outputInfo(outputText);
        if (!QFileInfo(outputInfo.absolutePath()).isDir()) { fail("回读输出文件的父目录不存在：" + outputInfo.absolutePath()); }
        if (outputInfo.exists()) { fail("为防止误覆盖，回读输出文件必须是不存在的新路径：" + outputInfo.absoluteFilePath()); }
        const auto parentPath = nativeToolPath(QDir::fromNativeSeparators(outputInfo.absolutePath()));
        const auto outputPath = QDir::cleanPath(parentPath + "/" + outputInfo.fileName());
        commands = {"init", "halt", "dump_image " + tclWord(outputPath) + " " + address + " " + length};
    }
    else if (requested == "custom")
    {
        const auto scriptPath = config["custom_script"].toString().trimmed();
        if (!scriptPath.isEmpty())
        {
            const QFileInfo info(scriptPath);
            if (!info.isFile() || !info.isReadable()) { fail("自定义 Tcl 脚本不存在或不可读：" + scriptPath); }
            commands.append("source " + tclWord(nativeToolPath(QDir::fromNativeSeparators(info.absoluteFilePath()))));
        }
        for (const auto &value : config["custom_commands"].toArray())
        {
            const auto line = value.toString().trimmed();
            if (!line.isEmpty()) { commands.append(line); }
        }
        if (commands.isEmpty()) { fail("自定义操作需要提供 custom_commands 或 custom_script"); }
    }
    else if (requested == "verify")
    {
        const auto images = config["images"].toArray();
        if (images.isEmpty()) { fail("校验需要至少添加一个固件文件"); }
        if (images.size() != 1) { fail("校验一次使用一个 ELF / AXF / HEX / S19 / BIN 固件"); }
        const auto image = images.first().toObject();
        const QFileInfo file(image["path"].toString());
        if (image["path"].toString().isEmpty() || !file.isFile() || file.size() <= 0)
        {
            fail("固件文件不存在或为空：" + image["path"].toString());
        }
        const auto suffix = file.suffix().toLower();
        const auto type = firmwareType(suffix);
        if (type.isEmpty()) { fail("固件支持 ELF / AXF、HEX、S19 / SREC / MOT 和 BIN"); }
        const bool binary = type == "bin";
        const auto addressText = image["address"].toString().trimmed();
        if (binary && addressText.isEmpty()) { fail("BIN 文件必须明确填写校验地址，不会猜测芯片地址"); }
        if (!binary && !addressText.isEmpty()) { fail("ELF / AXF / HEX / S19 使用文件内地址，请将地址栏留空"); }
        const auto address = binary ? hexAddress(addressText) : QString();
        if (binary) { addBinaryRange(binaryRanges, address, file.size()); }
        auto imagePath = QDir::fromNativeSeparators(file.absoluteFilePath());
#ifdef Q_OS_WIN
        if (hasNonAscii(imagePath))
        {
            const auto staged = QString("firmware-0.%1").arg(suffix);
            stagedImages.append(QJsonObject {{"source", imagePath}, {"path", staged}});
            imagePath = staged;
        }
#endif
        commands = {"init", "reset halt",
            "verify_image " + tclWord(imagePath) + " " + (binary ? address : "0") + " " + type};
    }
    else
    {
        const auto images = config["images"].toArray();
        const bool esp = config["strategy"] == "esp";
        if (images.isEmpty()) { fail("请添加要烧录的固件"); }
        if (!esp && images.size() != 1) { fail("通用烧录一次使用一个 ELF / AXF / HEX / S19 / BIN；多个 BIN 分段请使用 Espressif 流程"); }
        if (esp && startup != "default") { fail("Espressif 流程由 program_esp 处理初始化，请选择推荐流程"); }
        if (esp && config["mode"] == "target"
            && (config["transport"] == "swd" || config["transport"] == "hla_swd" || config["transport"] == "dapdirect_swd"
                || config["transport"] == "swim"))
        {
            fail("Espressif 流程使用 JTAG，请选择配置默认或 JTAG");
        }
        if (esp)
        {
            commands.append("if {[llength [info commands program_esp]] == 0} {error \"Selected OpenOCD has no program_esp; use Espressif OpenOCD and matching configs\"}");
        }
        else if (startup != "default") { commands = initializeCommands(startup, false); }
        for (qsizetype index = 0; index < images.size(); ++index)
        {
            const auto image = images[index].toObject();
            const QFileInfo file(image["path"].toString());
            if (image["path"].toString().isEmpty() || !file.isFile() || file.size() <= 0)
            {
                fail("固件文件不存在或为空：" + image["path"].toString());
            }
            const auto suffix = file.suffix().toLower();
            const auto type = firmwareType(suffix);
            if (type.isEmpty())
            {
                fail("固件支持 ELF / AXF、HEX、S19 / SREC / MOT 和 BIN");
            }
            if (esp && type != "bin") { fail("Espressif program_esp 需要 BIN 文件"); }
            const bool binary = type == "bin";
            const auto addressText = image["address"].toString().trimmed();
            if (binary && addressText.isEmpty()) { fail("BIN 文件必须明确填写烧录地址，不会猜测芯片地址"); }
            if (!binary && !addressText.isEmpty()) { fail("ELF / AXF / HEX / S19 使用文件内地址，请将地址栏留空"); }
            const auto address = binary ? hexAddress(addressText) : QString();
            if (binary) { addBinaryRange(binaryRanges, address, file.size()); }
            auto imagePath = QDir::fromNativeSeparators(file.absoluteFilePath());
#ifdef Q_OS_WIN
            if (hasNonAscii(imagePath))
            {
                const auto staged = QString("firmware-%1.%2").arg(index).arg(suffix);
                stagedImages.append(QJsonObject {{"source", imagePath}, {"path", staged}});
                imagePath = staged;
            }
#endif
            const auto path = tclWord(imagePath);
            const bool verify = config["verify"].toBool();
            const bool reset = config["reset_run"].toBool() && index + 1 == images.size();
            if (esp)
            {
                commands.append("program_esp " + path + " " + address + (verify ? " verify" : "") + (reset ? " reset" : ""));
            }
            else if (startup == "default")
            {
                // program already calls init + reset init. Never duplicate them.
                commands.append("program " + path + (verify ? " verify" : "") + (reset ? " reset" : "")
                    + (binary ? " " + address : ""));
            }
            else
            {
                const auto imageArgs = path + " " + (binary ? address : "0") + " " + type;
                commands.append("flash write_image erase " + imageArgs);
                if (verify) { commands.append("verify_image " + imageArgs); }
                if (reset) { commands.append("reset run"); }
            }
        }
    }
    // catch also covers config hooks and missing vendor commands. Only a marker
    // after every requested operation plus a zero exit code counts as success.
    const auto script = "if {[catch {\n    " + (setup + commands).join("\n    ")
        + "\n} sw_error]} {\n    echo $sw_error\n    shutdown error\n}\n"
        + "echo SW_OPENOCD_COMPLETE\n" + (persistent ? QString() : QString("shutdown\n"));
    result["scripts_dir"] = root;
    result["arguments"] = QJsonArray {"-s", nativeToolPath(root), "-f", "<generated-job.cfg>"};
    result["binary_ranges"] = binaryRanges;
    result["staged_images"] = stagedImages;
    result["script"] = script;
    result["steps"] = QJsonArray::fromStringList(commands);
    return result;
}

void OpenOcdService::appendLog(const QString &text)
{
    for (qsizetype offset = 0; offset < text.size(); offset += 8192)
    {
        const auto part = text.mid(offset, 8192);
        records.append(QJsonObject {{"seq", ++sequence}, {"time", QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)}, {"text", part}});
        logBytes += part.toUtf8().size();
        while (!records.isEmpty() && (logBytes > MaxLogBytes || records.size() > 1000))
        {
            logBytes -= records.takeFirst()["text"].toString().toUtf8().size();
        }
    }
}

void OpenOcdService::readOutput()
{
    if (!process.isOpen()) { return; }
    const QString text = decoder.decode(process.readAllStandardOutput());
    if (text.isEmpty()) { return; }
    appendLog(text);
    markerPending += text;
    qsizetype newline = 0;
    while ((newline = markerPending.indexOf('\n')) >= 0)
    {
        if (markerPending.left(newline).trimmed() == marker)
        {
            completedMarker = true;
            if (operation == "rtt" && rttStatus == "starting") { connectRtt(); }
            if (operation == "server") { deadline.stop(); }
        }
        markerPending.remove(0, newline + 1);
    }
    markerPending = markerPending.right(8192);
    emit stateChanged();
}

QJsonObject OpenOcdService::state(qint64 after, int limit) const
{
    if (after < 0 || after > sequence || limit < 1 || limit > 200) { fail("OpenOCD after 应为 0..latest_cursor，limit 应为 1..200"); }
    QJsonArray page;
    qint64 cursor = records.isEmpty() ? sequence : after;
    for (const auto &record : records)
    {
        if (record["seq"].toInteger() <= after) { continue; }
        page.append(record);
        cursor = record["seq"].toInteger();
        if (page.size() >= limit) { break; }
    }
    return {{"view_id", viewId}, {"title", title}, {"configuration", config}, {"revision", configRevision}, {"job_id", jobId},
        {"status", status}, {"running", running}, {"operation", operation}, {"error", error},
        {"diagnosis", diagnosis}, {"reset_retried", autoResetRetried},
        {"server_ready", operation == "server" && running && completedMarker},
        {"rtt", readRtt(rttSequence, 1)},
        {"exit_code", exitCode < 0 ? QJsonValue() : QJsonValue(exitCode)},
        {"elapsed_ms", running ? elapsed.elapsed() : durationMs}, {"records", page},
        {"next_cursor", cursor}, {"latest_cursor", sequence},
        {"gap", records.isEmpty() ? after < sequence : after + 1 < records.first()["seq"].toInteger()}, {"has_more", cursor < sequence}};
}

void OpenOcdService::start(const QString &requested, qint64 expectedRevision)
{
    if (busy()) { fail("OpenOCD 已有运行中的任务"); }
    if (expectedRevision != configRevision) { fail("OpenOCD 配置已更改，请重新预览并使用当前 revision"); }
    const auto plan = preview(requested);
    const bool external = plan["external"].toBool();
    if (requested != "version" && !external)
    {
        if (auto engine = qobject_cast<Engine *>(parent())) { engine->checkOpenOcdProbe(this); }
    }
    QTcpServer reservation;
    int port = config["rtt_port"].toInt();
    if (requested == "rtt" && !external)
    {
        if (!reservation.listen(QHostAddress::LocalHost, quint16(port)))
        {
            if (port && reservation.serverError() == QAbstractSocket::AddressInUseError)
            {
                fail(QString("RTT 端口 %1 已被占用。可将端口设为 0 自动选择，或接入该端口上的已有 RTT 服务。").arg(port));
            }
            fail("无法绑定 RTT 端口：" + reservation.errorString());
        }
        port = reservation.serverPort();
        if (port == config["rtt_gdb_port"].toInt()) { fail("RTT 自动端口与 GDB 冲突，请重试或指定其他端口"); }
    }
    workspace = std::make_unique<QTemporaryDir>(QDir::tempPath() + "/sw-openocd-XXXXXX");
    if (!workspace->isValid()) { fail("无法创建 OpenOCD 临时工作目录"); }
    QStringList arguments;
    for (const auto &value : plan["arguments"].toArray()) { arguments.append(value.toString()); }
    const auto nextJobId = QUuid::createUuid().toString(QUuid::Id128);
    marker = "SW_OPENOCD_COMPLETE_" + nextJobId;
    if (requested != "version" && !external)
    {
        for (const auto &value : plan["staged_images"].toArray())
        {
            const auto image = value.toObject();
            if (!QFile::copy(image["source"].toString(), workspace->filePath(image["path"].toString())))
            {
                fail("无法暂存中文路径的固件，请检查临时目录空间与文件权限：" + image["source"].toString());
            }
        }
        QFile script(workspace->filePath("job.cfg"));
        activeScript = plan["script"].toString().replace("echo SW_OPENOCD_COMPLETE\n", "echo " + marker + "\n")
            .replace("@RTT_PORT@", QString::number(port));
        const auto bytes = activeScript.toUtf8();
        if (!script.open(QIODevice::WriteOnly) || script.write(bytes) != bytes.size()) { fail("无法写入 OpenOCD 任务配置"); }
        script.close();
        // Relative ASCII name also works when the Windows temp parent is Unicode.
        arguments[arguments.size() - 1] = "job.cfg";
    }
    else
    {
        activeScript.clear();
    }
    jobId = nextJobId;
    operation = requested;
    status = "running";
    error.clear();
    exitCode = -1;
    durationMs = 0;
    records.clear();
    diagnosis = {};
    attemptStart = sequence;
    logBytes = 0;
    // Sequence stays monotonic across jobs. Readers may retain independent cursors.
    completedMarker = false;
    autoResetRetried = false;
    markerPending.clear();
    decoder.resetState();
    elapsed.start();
    running = true;
    if (requested == "rtt") { resetRtt(port); }
    if (external)
    {
        deadline.start(config["timeout_ms"].toInt());
        connectRtt();
        emit stateChanged();
        return;
    }
    process.setProgram(plan["executable"].toString());
    process.setArguments(arguments);
    process.setWorkingDirectory(workspace->path());
    deadline.start(requested == "version" ? qMin(10000, config["timeout_ms"].toInt()) : config["timeout_ms"].toInt());
    reservation.close();
    process.start(QIODevice::ReadOnly);
    emit stateChanged();
}

void OpenOcdService::finish(int code, QProcess::ExitStatus exitStatus)
{
    if (!running) { return; }
    readOutput();
    if (markerPending.trimmed() == marker) { completedMarker = true; }
    deadline.stop();
    killTimer.stop();
    const bool persistent = operation == "rtt" || operation == "server";
    const bool canAutoResetRetry = status == "running" && operation != "version"
        && !(operation == "rtt" && config["rtt_mode"] == "external")
        && !completedMarker && !autoResetRetried
        && (exitStatus != QProcess::NormalExit || code != 0)
        && config["auto_reset_fallback"].toBool() && config["reset_config"] == "board"
        && workspace && workspace->isValid() && !activeScript.isEmpty();
    if (canAutoResetRetry)
    {
        autoResetRetried = true;
        auto retryScript = activeScript;
        const auto injectAt = retryScript.indexOf("\n    init\n");
        if (injectAt >= 0)
        {
            retryScript.insert(injectAt, "\n    reset_config srst_only connect_assert_srst");
        }
        else
        {
            const auto sourcePos = retryScript.lastIndexOf("\n    source ");
            if (sourcePos >= 0)
            {
                const auto lineEnd = retryScript.indexOf('\n', sourcePos + 1);
                if (lineEnd >= 0) { retryScript.insert(lineEnd, "\n    reset_config srst_only connect_assert_srst"); }
            }
        }
        QFile script(workspace->filePath("job.cfg"));
        const auto bytes = retryScript.toUtf8();
        if (script.open(QIODevice::WriteOnly | QIODevice::Truncate) && script.write(bytes) == bytes.size())
        {
            script.close();
            appendLog("\n[OpenOCD] 普通连接失败，自动切换为复位下连接 (connect_assert_srst) 重试...\n");
            attemptStart = sequence;
            completedMarker = false;
            markerPending.clear();
            decoder.resetState();
            deadline.start(config["timeout_ms"].toInt());
            process.start(QIODevice::ReadOnly);
            emit stateChanged();
            return;
        }
    }
    if (operation == "rtt") { closeRtt(); }
    durationMs = elapsed.elapsed();
    running = false;
    exitCode = code;
    if (status == "cancelling")
    {
        status = "cancelled";
        error = operation == "rtt" ? "RTT 查看已停止"
            : operation == "server" ? "OpenOCD 调试服务已停止"
            : "任务已取消；目标可能已被暂停或部分写入，请核对设备后重新操作";
    }
    else if (status == "timed_out")
    {
        if (error.isEmpty()) { error = "OpenOCD 运行超时，已结束本次进程；请检查日志和设备状态"; }
    }
    else if (persistent || exitStatus != QProcess::NormalExit || code != 0 || (operation != "version" && !completedMarker))
    {
        status = "failed";
        if (error.isEmpty())
        {
            if (operation == "rtt")
            {
                error = completedMarker ? "OpenOCD 已退出，RTT 会话结束。请查看连接日志。"
                    : "OpenOCD 未能启动 RTT。请在连接日志中检查探针、控制块与端口。";
            }
            else if (operation == "server")
            {
                error = completedMarker ? "OpenOCD 调试服务已意外退出，请查看日志。"
                    : "OpenOCD 调试服务启动失败，请检查探针、目标配置与端口。";
            }
            else { error = code == 0 ? "OpenOCD 未完成全部步骤，请查看日志" : "OpenOCD 执行失败，请查看日志和退出码"; }
        }
    }
    else { status = "succeeded"; }
    if (status == "failed" || status == "timed_out")
    {
        QString log;
        for (const auto &record : records)
        {
            if (record["seq"].toInteger() > attemptStart) { log += record["text"].toString(); }
        }
        diagnosis = diagnoseFailure(log, status, code == 0 && !completedMarker && operation != "version");
        const auto hint = diagnosis["hint"].toString();
        if (!hint.isEmpty()) { appendLog("\n[OpenOCD] 排查建议：" + hint + "\n"); }
    }
    activeScript.clear();
    workspace.reset();
    emit stateChanged();
}

void OpenOcdService::stop(const QString &reason)
{
    if (!running || status == "cancelling" || status == "timed_out") { return; }
    status = reason;
    deadline.stop();
    if (operation == "rtt")
    {
        if (reason == "timed_out")
        {
            if (rttStatus == "reconnecting") { error = "RTT 重连超时 " + rttEndpoint() + "。请查看连接日志。"; }
            else if (rttStatus == "connecting") { error = "连接 RTT 服务超时 " + rttEndpoint() + "。请核对主机和端口。"; }
            else { error = "OpenOCD 启动 RTT 超时。请在连接日志中检查探针和目标状态。"; }
            appendLog(error + "\n");
        }
        closeRtt();
        if (config["rtt_mode"] == "external")
        {
            finish(0, QProcess::NormalExit);
            return;
        }
    }
    process.terminate();
    if (process.state() != QProcess::NotRunning) { killTimer.start(800); }
    emit stateChanged();
}

void OpenOcdService::cancel(const QString &expectedJobId)
{
    if (!running || expectedJobId != jobId) { fail("OpenOCD job_id 不匹配或任务已结束"); }
    stop("cancelling");
}
}
