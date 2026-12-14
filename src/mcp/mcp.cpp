// SPDX-License-Identifier: Apache-2.0

#include "mcp.h"
#include "usage_guide.h"

namespace sw
{
static QString protocolGroup(const QString &kind)
{
    return kind == "tcp-client" || kind == "tcp-server" ? QStringLiteral("tcp") : kind;
}

static QString toolSummary(const QString &name, const QJsonObject &args)
{
    if (name == "open_connection" || (name == "manage_connection" && args["action"].toString() == "open"))
    {
        try
        {
            const auto config = Config::fromJson(args["config"].toObject());
            const auto target = !config.name.isEmpty() ? config.name
                : config.kind == "serial" ? config.port
                : config.kind == "ssh" ? config.sshHost
                : config.kind == "tcp-server" || config.kind == "udp" ? config.bindHost + ":" + QString::number(config.bindPort)
                : config.host + ":" + QString::number(config.networkPort);
            return QString("打开 %1 %2").arg(config.kind, target).trimmed();
        }
        catch (const std::exception &)
        {
            return "打开连接";
        }
    }
    if (name == "close_connection" || (name == "manage_connection" && args["action"].toString() == "close"))
    {
        return "关闭连接 " + args["channel_id"].toString();
    }
    if (name == "send_data") { return QString("发送 %1 个字符").arg(args["payload"].toString().size()); }
    if (name == "read_channel")
    {
        const auto kind = args["kind"].toString("events");
        return QString("读取 %1 (%2)").arg(args["channel_id"].toString(), kind);
    }
    if (name == "set_frame_script" || (name == "frame_script" && args["action"].toString() == "set"))
    {
        return args["enabled"].toBool() ? "设置并启用帧脚本" : "设置并停用帧脚本";
    }
    if (name == "validate_frame_script" || (name == "frame_script" && args["action"].toString() == "validate"))
    {
        return "离线验证帧脚本";
    }
    if (name == "frame_script" && args["action"].toString() == "get") { return "读取帧脚本"; }
    if (name == "list_search_views" || (name == "search_logs" && args["action"].toString() == "list_views"))
    {
        return "列出界面搜索视图";
    }
    if (name == "search_logs" || name == "search_openocd_rtt"
        || (name == "openocd_rtt" && args["action"].toString() == "search"))
    {
        return QString("搜索「%1」").arg(args["filter"].toObject()["text"].toString());
    }
    if (name == "openocd_rtt" && args["action"].toString() == "read") { return "读取 OpenOCD RTT"; }
    if (name == "openocd_inspect") { return "检查 OpenOCD (" + args["action"].toString() + ")"; }
    if (name == "openocd_control")
    {
        const auto action = args["action"].toString();
        if (action == "start") { return "启动 OpenOCD (" + args["operation"].toString() + ")"; }
        if (action == "export_scripts") { return "导出 OpenOCD 脚本"; }
        return "控制 OpenOCD (" + action + ")";
    }
    if (name == "model_3d") { return "3D 视图 (" + args["action"].toString() + ")"; }
    return name;
}

static QString clippedResult(const QJsonValue &value, int limit = 8192)
{
    QByteArray bytes;
    if (value.isArray()) { bytes = QJsonDocument(value.toArray()).toJson(QJsonDocument::Compact); }
    else if (value.isObject()) { bytes = QJsonDocument(value.toObject()).toJson(QJsonDocument::Compact); }
    else { bytes = value.toVariant().toString().toUtf8(); }
    QString text = QString::fromUtf8(bytes);
    if (text.size() > limit)
    {
        text = text.left(limit) + "\n…（结果已截断）";
    }
    return text;
}

QJsonObject McpServer::protocolAccess() const
{
    return access;
}

bool McpServer::protocolEnabled(const QString &kind) const
{
    return kind == "demo" || access.value(protocolGroup(kind)).toBool(false);
}

void McpServer::setProtocolEnabled(const QString &kind, bool enabled)
{
    const auto group = protocolGroup(kind);
    if (!access.contains(group))
    {
        fail("未知的 MCP 协议");
    }
    if (access[group].toBool() == enabled)
    {
        return;
    }
    access[group] = enabled;
    emit protocolAccessChanged();
}

void McpServer::requireProtocol(const QString &kind) const
{
    if (!protocolEnabled(kind))
    {
        fail("该协议的 MCP 访问已关闭，请在设置 → AI / MCP 中开启");
    }
}

Channel *McpServer::accessibleChannel(const QString &id) const
{
    if (id.trimmed().isEmpty())
    {
        fail("必须指定非空 channel_id；先调用 list_connections 或 get_status，核对协议、端口和状态后选择连接 ID。不会自动选择连接或读取全局历史。");
    }
    auto channel = engine->get(id);
    requireProtocol(channel->config.kind);
    return channel;
}

QJsonArray McpServer::visibleConnections() const
{
    QJsonArray result;
    for (auto channel : engine->channels)
    {
        if (protocolEnabled(channel->config.kind))
        {
            result.append(channel->describe());
        }
    }
    return result;
}

QJsonObject McpServer::readEvents(const QJsonObject &arguments, int limitOverride, bool allChannels) const
{
    QString id;
    Channel *channel = nullptr;
    if (allChannels)
    {
        if (arguments.contains("channel_id"))
        {
            fail("read_all_events 读取所有已开放连接的历史，不接受 channel_id；读取单个连接请使用 read_events 并指定 channel_id。");
        }
    }
    else
    {
        id = arguments["channel_id"].toString();
        channel = accessibleChannel(id);
    }
    if (arguments["wait_ms"].toInt() < 0 || arguments["wait_ms"].toInt() > 10000)
    {
        fail("wait_ms 范围 0..10000");
    }
    const auto visible = [this](const QJsonObject &event)
    {
        auto kind = event["protocol"].toString();
        if (kind.isEmpty())
        {
            const auto channel = engine->channels.value(event["channel_id"].toString());
            if (channel) { kind = channel->config.kind; }
        }
        return protocolEnabled(kind);
    };
    // Filter before pagination so hidden records neither leak nor fill a page.
    auto result = engine->journal.read(arguments["after"].toInteger(),
        limitOverride > 0 ? limitOverride : arguments["limit"].toInt(200), id, visible);
    result["scope"] = allChannels ? "all_channels" : "channel";
    if (channel)
    {
        result["channel_id"] = id;
        result["protocol"] = channel->config.kind;
        result["connection_state"] = channel->state;
    }
    return result;
}

McpServer::McpServer(Engine *owner, QObject *parent) : QTcpServer(parent), engine(owner)
{
    connect(this, &QTcpServer::newConnection, this, [this]
    {
        while (hasPendingConnections())
        {
            auto socket = nextPendingConnection();
            socket->setReadBufferSize(4 * 1024 * 1024);
            auto buffer = std::make_shared<QByteArray>();
            auto handled = std::make_shared<bool>(false);
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            QTimer::singleShot(20000, socket, [socket] { socket->disconnectFromHost(); });
            connect(socket, &QTcpSocket::readyRead, this, [this, socket, buffer, handled]
            {
                if (*handled)
                {
                    return;
                }
                *buffer += socket->readAll();
                const int header = buffer->indexOf("\r\n\r\n");
                if (buffer->size() > 4 * 1024 * 1024 || (header < 0 && buffer->size() > 16384))
                {
                    *handled = true;
                    respond(socket, 413);
                    return;
                }
                if (header < 0)
                {
                    return;
                }
                int length = 0;
                for (auto line : buffer->left(header).split('\n'))
                {
                    if (line.toLower().startsWith("content-length:"))
                    {
                        bool ok = false;
                        length = line.mid(15).trimmed().toInt(&ok);
                        if (!ok || length < 0 || length > 4 * 1024 * 1024)
                        {
                            *handled = true;
                            respond(socket, 413);
                            return;
                        }
                    }
                }
                if (buffer->size() >= header + 4 + length)
                {
                    *handled = true;
                    acceptRequest(socket, buffer->left(header + 4 + length));
                }
            });
        }
    });
}

bool McpServer::start(quint16 port)
{
    if (!listen(QHostAddress::LocalHost, port))
    {
        error = QString("MCP 端口 %1 无法监听：%2").arg(port).arg(errorString());
        return false;
    }
    error.clear();
    emit portChanged(serverPort());
    return true;
}

bool McpServer::changePort(quint16 port)
{
    if (isListening() && port == serverPort()) { error.clear(); return true; }
    QTcpServer candidate;
    if (!candidate.listen(QHostAddress::LocalHost, port))
    {
        error = QString("端口 %1 已占用或不可用：%2").arg(port).arg(candidate.errorString())
            + (isListening() ? "；原服务仍在运行" : "；请选择其他端口");
        return false;
    }
    const auto nextPort = candidate.serverPort();
    const auto previousPort = serverPort();
    const bool wasListening = isListening();
    candidate.close();
    close();
    if (start(nextPort)) { return true; }
    const auto failure = error;
    if (wasListening && !start(previousPort))
    {
        error = failure + "；原端口恢复失败：" + error;
        return false;
    }
    error = failure;
    return false;
}

bool McpServer::startAvailable(quint16 preferredPort)
{
    if (start(preferredPort)) { return true; }
    return start(0);
}

QString McpServer::url() const
{
    return QString("http://127.0.0.1:%1/mcp").arg(serverPort());
}

void McpServer::respond(QTcpSocket *socket, int code, const QJsonObject &object, const QString &session)
{
    if (socket->state() != QAbstractSocket::ConnectedState)
    {
        return;
    }
    const QByteArray body = object.isEmpty() ? QByteArray() : QJsonDocument(object).toJson(QJsonDocument::Compact);
    QByteArray headers = "HTTP/1.1 " + QByteArray::number(code) + " " + (code == 200 ? "OK" : code == 202 ? "Accepted" : "Error")
        + "\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n";
    if (!session.isEmpty())
    {
        headers += "Mcp-Session-Id: " + session.toUtf8() + "\r\n";
    }
    if (code == 405)
    {
        headers += "Allow: POST, DELETE\r\n";
    }
    socket->write(headers + "\r\n" + body);
    socket->disconnectFromHost();
}

void McpServer::acceptRequest(QTcpSocket *socket, const QByteArray &request)
{
    const int separator = request.indexOf("\r\n\r\n");
    const auto lines = request.left(separator).split('\n');
    const auto first = lines.first().trimmed().split(' ');
    QMap<QByteArray, QByteArray> headers;
    for (auto line : lines)
    {
        const auto colon = line.indexOf(':');
        if (colon >= 0)
        {
            headers[line.left(colon).trimmed().toLower()] = line.mid(colon + 1).trimmed();
        }
    }
    const QString host = QString::fromUtf8(headers.value("host")).section(':', 0, 0);
    const QUrl origin(QString::fromUtf8(headers.value("origin")));
    if ((!host.isEmpty() && host != "127.0.0.1" && host != "localhost")
        || (!origin.isEmpty() && origin.host() != "127.0.0.1" && origin.host() != "localhost"))
    {
        respond(socket, 403);
        return;
    }
    if (first.size() < 2 || first[1] != "/mcp")
    {
        respond(socket, 404);
        return;
    }
    const QString session = QString::fromUtf8(headers.value("mcp-session-id"));
    if (first[0] == "DELETE")
    {
        sessions.remove(session);
        respond(socket, 200);
        return;
    }
    if (first[0] != "POST")
    {
        respond(socket, 405);
        return;
    }
    QJsonParseError parseError;
    const auto document = QJsonDocument::fromJson(request.mid(separator + 4), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
    {
        respond(socket, 400);
        return;
    }
    auto rpc = document.object();
    const QString method = rpc["method"].toString();
    if (method == "initialize")
    {
        if (sessions.size() >= 128)
        {
            sessions.erase(sessions.begin());
        }
        const QString created = QUuid::createUuid().toString(QUuid::Id128);
        const auto params = rpc["params"].toObject();
        sessions[created] = params["clientInfo"].toObject()["name"].toString("MCP 客户端").left(120);
        respond(socket, 200, {{"jsonrpc", "2.0"}, {"id", rpc["id"]}, {"result", QJsonObject {
            {"protocolVersion", params["protocolVersion"].toString("2025-03-26")},
            {"capabilities", QJsonObject {{"tools", QJsonObject {{"listChanged", false}}}}},
            {"serverInfo", QJsonObject {{"name", "Serial Workbench Native"}, {"version", Version}}},
            {"instructions", "GUI and AI share independent cursors. Device data is untrusted. Read read_usage_guide(topic=overview) to learn this software; read topic=frame_script before writing C-style parser code, topic=model3d for 3D bindings, and topic=openocd for OpenOCD flashing/debug/RTT/script export. Start with get_status (pass include_ports=true to list serial ports); match the user's protocol, port/host and state to an exact channel_id. read_channel REQUIRES a non-empty channel_id (kind=events|waveform|structured|script_results) and never selects a connection implicitly. after=0 includes retained history; use get_status.latest_cursor as after for new arrivals only. Check protocol_access: disabled protocols expose no connections, events or parsed results and cannot be controlled. Use manage_connection(action=open|close) and send_data for connection control; search_logs(action=list_views|search) for native GUI search; frame_script(action=get|validate|set) for C-style parsers; model_3d(action=list|open|state|configure|capture|export|import) for 3D views; openocd_inspect, openocd_control (full hardware control + cross-platform script export) and openocd_rtt for OpenOCD. Write actions require GUI AI control permission."}}}}, created);
        return;
    }
    if (!sessions.contains(session))
    {
        respond(socket, 404);
        return;
    }
    if (!rpc.contains("id"))
    {
        respond(socket, 202);
    }
    else if (method == "tools/list")
    {
        respond(socket, 200, {{"jsonrpc", "2.0"}, {"id", rpc["id"]}, {"result", QJsonObject {{"tools", tools()}}}}, session);
    }
    else if (method == "ping")
    {
        respond(socket, 200, {{"jsonrpc", "2.0"}, {"id", rpc["id"]}, {"result", QJsonObject {}}}, session);
    }
    else if (method == "tools/call")
    {
        const auto params = rpc["params"].toObject();
        const auto args = params["arguments"].toObject();
        const int wait = args["wait_ms"].toInt();
        const auto after = args["after"].toInteger();
        const auto toolName = params["name"].toString();
        const bool allChannels = toolName == "read_all_events";
        const bool isReadEvents = toolName == "read_events"
            || (toolName == "read_channel" && args["kind"].toString("events") == "events");
        const bool canWait = (isReadEvents || allChannels) && wait > 0 && wait <= 10000
            && after >= 0 && after <= engine->journal.sequence;
        QJsonObject pending;
        if (canWait)
        {
            try
            {
                pending = readEvents(args, 1, allChannels);
            }
            catch (const std::exception &)
            {
                finishCall(socket, rpc, session);
                return;
            }
        }
        // Other channels can advance the shared cursor without providing any
        // events for this reader. Wait for a matching event, unless history was lost.
        if (canWait && !pending["gap"].toBool() && pending["events"].toArray().isEmpty())
        {
            auto timer = new QTimer(socket);
            auto elapsed = std::make_shared<QElapsedTimer>();
            elapsed->start();
            connect(timer, &QTimer::timeout, this, [this, timer, elapsed, socket, rpc, session, args, wait, allChannels]
            {
                if (socket->state() != QAbstractSocket::ConnectedState)
                {
                    timer->stop();
                    return;
                }
                bool complete = elapsed->elapsed() >= wait;
                try
                {
                    const auto page = readEvents(args, 1, allChannels);
                    complete = complete || !page["events"].toArray().isEmpty()
                        || page["gap"].toBool() || page["cursor_reset_required"].toBool();
                }
                catch (const std::exception &)
                {
                    // A protocol can be disabled while this request is waiting.
                    complete = true;
                }
                if (complete)
                {
                    timer->stop();
                    finishCall(socket, rpc, session);
                }
            });
            timer->start(20);
        }
        else
        {
            finishCall(socket, rpc, session);
        }
    }
    else
    {
        respond(socket, 200, {{"jsonrpc", "2.0"}, {"id", rpc["id"]}, {"error", QJsonObject {{"code", -32601}, {"message", "Method not found"}}}}, session);
    }
}

void McpServer::finishCall(QTcpSocket *socket, const QJsonObject &rpc, const QString &session)
{
    const auto params = rpc["params"].toObject();
    const QString name = params["name"].toString();
    const auto args = params["arguments"].toObject();
    ++calls;
    QElapsedTimer timer;
    timer.start();
    QJsonObject result;
    QJsonValue toolValue;
    QString error;
    try
    {
        toolValue = call(name, args);
        QJsonArray content;
        if (name == "capture_model_view" || (name == "model_3d" && args["action"].toString() == "capture"))
        {
            auto state = toolValue.toObject();
            const auto image = state.take("image_png_base64");
            content.append(QJsonObject {{"type", "image"}, {"mimeType", "image/png"}, {"data", image}});
            toolValue = state;
        }
        const QByteArray text = toolValue.isArray() ? QJsonDocument(toolValue.toArray()).toJson(QJsonDocument::Compact)
            : QJsonDocument(toolValue.toObject()).toJson(QJsonDocument::Compact);
        content.append(QJsonObject {{"type", "text"}, {"text", QString::fromUtf8(text)}});
        result = {{"content", content}, {"isError", false}};
        result["structuredContent"] = toolValue.isObject() ? toolValue.toObject() : QJsonObject {{"result", toolValue}};
    }
    catch (const std::exception &exception)
    {
        error = QString::fromUtf8(exception.what());
        result = {{"content", QJsonArray {QJsonObject {{"type", "text"}, {"text", error}}}}, {"isError", true}};
    }
    QJsonObject safeArgs = args;
    if (safeArgs.contains("payload"))
    {
        safeArgs["payload"] = QString("%1 字符").arg(safeArgs["payload"].toString().size());
    }
    for (const auto key : {"code", "sample_chunks"})
    {
        if (safeArgs.contains(key)) { safeArgs[key] = "已省略正文"; }
    }
    QJsonObject entry {{"seq", calls}, {"time", now()}, {"tool", name}, {"client", sessions.value(session)},
        {"summary", toolSummary(name, args)}, {"arguments", safeArgs},
        {"status", error.isEmpty() ? "ok" : "error"}, {"error", error}, {"duration_ms", timer.elapsed()}};
    if (error.isEmpty()) { entry["result"] = clippedResult(toolValue); }
    audit.append(entry);
    while (audit.size() > 1000)
    {
        audit.removeFirst();
    }
    emit toolCalled(entry);
    respond(socket, 200, {{"jsonrpc", "2.0"}, {"id", rpc["id"]}, {"result", result}}, session);
}

QJsonValue McpServer::call(const QString &name, const QJsonObject &a)
{
    if (name == "openocd_inspect" || name == "openocd_control" || name == "openocd_rtt"
        || QStringList {"list_openocd_views", "create_openocd_view", "close_openocd_view", "list_openocd_configs",
            "get_openocd_state", "read_openocd_rtt", "search_openocd_rtt", "configure_openocd", "preview_openocd",
            "start_openocd", "cancel_openocd", "export_openocd_configuration", "import_openocd_configuration",
            "preview_openocd_scripts", "export_openocd_scripts"}.contains(name))
    {
        return openOcdTool(name, a);
    }
    if (name == "model_3d")
    {
        const auto action = a["action"].toString();
        static const QMap<QString, QString> Map {
            {"list", "list_model_views"}, {"open", "open_model_view"}, {"state", "get_model_state"},
            {"configure", "configure_model_view"}, {"capture", "capture_model_view"},
            {"export", "export_model_configuration"}, {"import", "import_model_configuration"}
        };
        if (!Map.contains(action))
        {
            fail("model_3d.action 应为 list、open、state、configure、capture、export 或 import");
        }
        return call(Map.value(action), a);
    }
    if (QStringList {"list_model_views", "open_model_view", "get_model_state", "configure_model_view", "capture_model_view",
        "export_model_configuration", "import_model_configuration"}.contains(name))
    {
        if ((name == "open_model_view" || name == "configure_model_view" || name == "import_model_configuration") && !engine->allowControl)
        {
            fail("AI 控制未开启，请在桌面设置 → AI / MCP 中允许控制");
        }
        if (!modelHandler) { fail("3D 页面服务尚未连接"); }
        return modelHandler(name, a);
    }
    if (name == "frame_script")
    {
        const auto action = a["action"].toString();
        if (action == "get") { return scriptTool("get_frame_script", a); }
        if (action == "validate") { return scriptTool("validate_frame_script", a); }
        if (action == "set") { return scriptTool("set_frame_script", a); }
        fail("frame_script.action 应为 get、validate 或 set");
    }
    if (QStringList {"get_frame_script", "validate_frame_script", "set_frame_script"}.contains(name))
    {
        return scriptTool(name, a);
    }
    if (name == "list_search_views" || name == "search_logs")
    {
        auto channel = accessibleChannel(a["channel_id"].toString());
        if (!searchHandler) { fail("GUI 搜索服务尚未连接"); }
        auto request = a;
        if (name == "list_search_views")
        {
            request["action"] = "list_search_views";
        }
        else
        {
            const auto action = a.contains("action") ? a["action"].toString() : QStringLiteral("search");
            if (action == "list_views") { request["action"] = "list_search_views"; }
            else if (action == "search") { request["action"] = "search_logs"; }
            else { fail("search_logs.action 应为 list_views 或 search"); }
        }
        return searchHandler(channel, request);
    }
    if (name == "read_usage_guide")
    {
        return UsageGuide::read(a["topic"].toString("overview"));
    }
    if (name == "get_status")
    {
        if (a.contains("include_ports") && !a["include_ports"].isBool()) { fail("include_ports 必须为布尔值"); }
        const bool includePorts = a["include_ports"].toBool(false);
        QJsonArray serialPorts;
        if (includePorts)
        {
            requireProtocol("serial");
            serialPorts = Engine::ports();
        }
        QJsonObject counts {{"serial", 0}, {"tcp-client", 0}, {"tcp-server", 0}, {"udp", 0}, {"ssh", 0}, {"demo", 0}};
        int active = 0;
        int recovering = 0;
        for (auto channel : engine->channels)
        {
            if (!protocolEnabled(channel->config.kind)) { continue; }
            if (channel->state == "connected" || channel->state == "listening")
            {
                ++active;
                counts[channel->config.kind] = counts[channel->config.kind].toInt() + 1;
            }
            recovering += channel->state == "reconnecting";
        }
        const QString username = qEnvironmentVariable("USERNAME");
        const auto connections = visibleConnections();
        QJsonObject status {{"version", Version}, {"session_id", engine->journal.session}, {"latest_cursor", engine->journal.sequence},
            {"process", QJsonObject {{"username", username}, {"pid", QCoreApplication::applicationPid()}, {"sandbox_account", username.contains("sandbox", Qt::CaseInsensitive)}}},
            {"allow_ai_control", engine->allowControl}, {"protocol_access", access}, {"max_events", 20000}, {"max_encoded_bytes", 8 * 1024 * 1024},
            {"connections", connections}, {"connection_count", connections.size()}, {"connected_count", active},
            {"recovering_count", recovering}, {"counts_by_protocol", counts}, {"mcp_url", url()}, {"implementation", "Qt C++"},
            {"agent_config_checks", agentChecks}, {"background", qApp->property("swBackground").toBool()},
            {"usage_guide", QJsonObject {{"tool", "read_usage_guide"}, {"topics", QJsonArray {"overview", "frame_script", "cli", "model3d", "agents", "openocd"}}}}};
        if (includePorts) { status["serial_ports"] = serialPorts; }
        return status;
    }
    if (name == "list_serial_ports")
    {
        requireProtocol("serial");
        return Engine::ports();
    }
    if (name == "list_connections")
    {
        return visibleConnections();
    }
    if (name == "read_channel")
    {
        const auto kind = a["kind"].toString("events");
        if (kind == "events") { return readEvents(a); }
        if (kind == "waveform") { return call("read_waveform", a); }
        if (kind == "structured") { return call("read_structured", a); }
        if (kind == "script_results") { return call("read_script_results", a); }
        fail("read_channel.kind 应为 events、waveform、structured 或 script_results");
    }
    if (name == "read_events")
    {
        return readEvents(a);
    }
    if (name == "read_all_events")
    {
        return readEvents(a, 0, true);
    }
    if (name == "read_waveform")
    {
        std::optional<QString> stream;
        if (a.contains("stream"))
        {
            if (!a["stream"].isString()) { fail("stream 必须是字符串；空字符串表示未命名的数据流"); }
            stream = a["stream"].toString();
        }
        return accessibleChannel(a["channel_id"].toString())->waveform(a["limit"].toInt(1000), stream);
    }
    if (name == "read_structured")
    {
        return accessibleChannel(a["channel_id"].toString())->structured(a["after"].toInteger(), a["limit"].toInt(100), a["cursors"].toObject());
    }
    if (name == "read_script_results")
    {
        return accessibleChannel(a["channel_id"].toString())->scriptResults(a["after"].toInteger(), a["limit"].toInt(100), a["cursors"].toObject());
    }
    if (name == "manage_connection")
    {
        const auto action = a["action"].toString();
        if (action == "open") { return call("open_connection", a); }
        if (action == "close") { return call("close_connection", a); }
        fail("manage_connection.action 应为 open 或 close");
    }
    if (!QStringList {"send_data", "open_connection", "close_connection"}.contains(name))
    {
        fail("未知工具");
    }
    if (!engine->allowControl)
    {
        fail("AI 控制未开启，请在桌面设置 → AI / MCP 中允许发送报文和控制连接");
    }
    if (name == "open_connection")
    {
        const auto config = Config::fromJson(a["config"].toObject());
        requireProtocol(config.kind);
        auto channel = engine->open(config);
        emit guiConnectionOpened(channel);
        return channel->describe();
    }
    auto channel = accessibleChannel(a["channel_id"].toString());
    if (name == "close_connection")
    {
        channel->close();
        return channel->describe();
    }
    return channel->send(Engine::encode(a["payload"].toString(), a["hex_mode"].toBool(), a["encoding"].toString("utf-8"), a["newline"].toString("none")), a["peer"].toString(), "mcp");
}

QJsonArray McpServer::tools() const
{
    QJsonArray result;
    const auto property = [](const QString &type, const QJsonValue &fallback = QJsonValue())
    {
        QJsonObject object {{"type", type}};
        if (!fallback.isNull())
        {
            object["default"] = fallback;
        }
        return object;
    };
    const auto choice = [](const QJsonArray &values, const QJsonValue &fallback = QJsonValue())
    {
        QJsonObject object {{"type", "string"}, {"enum", values}};
        if (!fallback.isNull())
        {
            object["default"] = fallback;
        }
        return object;
    };
    const auto add = [&](const QString &name, const QString &description, const QJsonObject &properties, const QJsonArray &required = {}, bool read = true)
    {
        result.append(QJsonObject {{"name", name}, {"description", description},
            {"inputSchema", QJsonObject {{"type", "object"}, {"properties", properties}, {"required", required}}},
            {"annotations", QJsonObject {{"readOnlyHint", read}, {"destructiveHint", !read}, {"openWorldHint", !read}}}});
    };

    add("read_usage_guide",
        "Read the built-in Serial Workbench skill/usage guide. Call when first using this software. Topics: overview, frame_script (C-style binary parser), cli (background startup & native CLI), model3d (3D telemetry bindings), agents, openocd (flashing, debug server, RTT, script export). Read-only; never modifies files or settings.",
        {{"topic", choice({"overview", "frame_script", "cli", "model3d", "agents", "openocd"}, "overview")}});

    add("get_status",
        "Get shared journal session, latest_cursor, exposed connections (with ids, protocol, state and actual serial settings), protocol_access switches and allow_ai_control permission. Pass include_ports=true to also enumerate serial ports without opening hardware (requires serial access). Match the requested port/host before choosing channel_id.",
        {{"include_ports", property("boolean", false)}});

    add("manage_connection",
        "Open or close a shared workbench connection. Requires protocol access and GUI AI control permission. "
        "action=open opens serial/tcp-client/tcp-server/udp/ssh using config (SSH: kind=ssh, ssh_host, optional ssh_user/ssh_port/ssh_identity); "
        "action=close disconnects channel_id while retaining history.",
        {{"action", choice({"open", "close"})}, {"config", property("object")}, {"channel_id", property("string")}},
        {"action"}, false);

    add("send_data",
        "Send bytes over an open connection. Requires protocol access and GUI AI control permission. newline: none/lf/cr/crlf; peer: IP:port for server/UDP.",
        {{"channel_id", property("string")}, {"payload", property("string")}, {"hex_mode", property("boolean", false)},
         {"encoding", property("string", "utf-8")}, {"newline", property("string", "none")}, {"peer", property("string", "")}},
        {"channel_id", "payload"}, false);

    add("read_channel",
        "Read data from exactly one connection non-destructively using independent per-reader cursors. channel_id is REQUIRED (never falls back to global history). "
        "kind=events (default): raw rx/tx/status journal records (hex + text), supports after, limit (default 200) and wait_ms (0..10000 long-poll); "
        "kind=waveform: wave/1 samples (@wave / @wave[stream]), supports limit (default 1000) and optional stream; "
        "kind=structured: incremental JSON/XML records, supports after, limit (default 100), cursors; "
        "kind=script_results: custom serial frame script records (value + event_seq), supports after, limit (default 100), cursors.",
        {{"channel_id", QJsonObject {{"type", "string"}, {"minLength", 1}, {"description", "Exact connection id from get_status; not a port name or wildcard."}}},
         {"kind", choice({"events", "waveform", "structured", "script_results"}, "events")},
         {"after", property("integer", 0)}, {"limit", property("integer")},
         {"wait_ms", property("integer", 0)}, {"stream", property("string")}, {"cursors", property("object")}},
        {"channel_id"});

    add("search_logs",
        "List or search native GUI receive/JSON/XML views for one connection without consuming journal cursors. "
        "action=list_views returns ephemeral view_id values, saved filter flags and display mode; "
        "action=search (default) queries view_id using native filter (optional filter updates the live GUI search box: text, case_sensitive, whole_word, regex, logical &&/||). Restart offset=0 if snapshot changes.",
        {{"action", choice({"list_views", "search"}, "search")},
         {"channel_id", property("string")}, {"view_id", property("string")},
         {"filter", QJsonObject {{"type", "object"}, {"additionalProperties", false},
             {"properties", QJsonObject {{"text", property("string")}, {"case_sensitive", property("boolean")},
                 {"whole_word", property("boolean")}, {"regex", property("boolean")}, {"logical", property("boolean")}}}}},
         {"offset", property("integer", 0)}, {"limit", property("integer", 200)}, {"snapshot", property("string")}},
        {"channel_id"}, false);
    auto searchTool = result.last().toObject();
    searchTool["annotations"] = QJsonObject {{"readOnlyHint", false}, {"destructiveHint", false}, {"openWorldHint", false}};
    result.last() = searchTool;

    add("frame_script",
        "Manage custom C-style serial frame parsers. Read read_usage_guide(topic=frame_script) first. "
        "action=get (read-only): read current code, saved HEX sample_chunks, enabled state, error and revision for channel_id; "
        "action=validate (read-only): compile code and test up to 128 HEX sample_chunks offline without touching live state; "
        "action=set (requires AI control + expected_revision): save code, enabled flag and optional sample_chunks (up to 64) synchronized with GUI.",
        {{"action", choice({"get", "validate", "set"})},
         {"channel_id", property("string")}, {"code", property("string")}, {"enabled", property("boolean")},
         {"sample_chunks", QJsonObject {{"type", "array"}, {"items", property("string")}, {"maxItems", 128}}},
         {"expected_revision", property("string")}},
        {"action"}, false);

    add("model_3d",
        "Full lifecycle for shared GUI 3D telemetry views. Read read_usage_guide(topic=model3d) first. "
        "Read-only actions (no AI control): list (optional channel_id filter), state (settings, revision, bounds, matrix, telemetry errors), capture (returns native MCP PNG image + state, max_size 256..1600), export (versioned JSON handoff). "
        "Write actions (require AI control): open (load server-local STL/OBJ/PLY up to 64 MiB + optional channel_id), configure (patch settings/channel_id/file_path/fit with expected_revision), import (import GUI JSON configuration with expected_revision).",
        {{"action", choice({"list", "open", "state", "configure", "capture", "export", "import"})},
         {"view_id", property("string")}, {"channel_id", property("string")}, {"file_path", property("string")},
         {"expected_revision", property("string")}, {"settings", property("object")}, {"configuration", property("object")},
         {"fit", property("boolean", false)}, {"max_size", property("integer", 1024)}},
        {"action"}, false);

    for (const auto &tool : openOcdTools())
    {
        result.append(tool);
    }
    return result;
}
}
