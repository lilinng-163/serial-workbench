// SPDX-License-Identifier: Apache-2.0
#include "mcp.h"
#include "openocd.h"
#include <cmath>

namespace sw
{
namespace
{
qint64 integer(const QJsonObject &arguments, const QString &key, qint64 fallback = -1)
{
    const auto value = arguments.value(key);
    if (value.isUndefined() && fallback >= 0) { return fallback; }
    if (!value.isDouble() || value.toDouble() < 0 || value.toDouble() > 9007199254740991.0
        || std::floor(value.toDouble()) != value.toDouble())
    {
        fail("必须提供非负整数 " + key);
    }
    return value.toInteger();
}

QString resolveOpenOcdAction(const QString &toolName, const QJsonObject &arguments)
{
    if (toolName == "openocd_inspect")
    {
        const auto action = arguments["action"].toString();
        if (action == "list_views") { return "list_openocd_views"; }
        if (action == "list_configs") { return "list_openocd_configs"; }
        if (action == "state") { return "get_openocd_state"; }
        if (action == "preflight") { return "preflight_openocd"; }
        if (action == "preview") { return "preview_openocd"; }
        if (action == "export_config") { return "export_openocd_configuration"; }
        if (action == "preview_scripts") { return "preview_openocd_scripts"; }
        fail("openocd_inspect.action 应为 list_views、list_configs、state、preflight、preview、export_config 或 preview_scripts");
    }
    if (toolName == "openocd_control")
    {
        const auto action = arguments["action"].toString();
        if (action == "create") { return "create_openocd_view"; }
        if (action == "close") { return "close_openocd_view"; }
        if (action == "configure") { return "configure_openocd"; }
        if (action == "import_config") { return "import_openocd_configuration"; }
        if (action == "start") { return "start_openocd"; }
        if (action == "cancel") { return "cancel_openocd"; }
        if (action == "export_scripts") { return "export_openocd_scripts"; }
        fail("openocd_control.action 应为 create、close、configure、import_config、start、cancel 或 export_scripts");
    }
    if (toolName == "openocd_rtt")
    {
        const auto action = arguments["action"].toString();
        if (action == "read") { return "read_openocd_rtt"; }
        if (action == "search") { return "search_openocd_rtt"; }
        fail("openocd_rtt.action 应为 read 或 search");
    }
    return toolName;
}
}

QJsonObject McpServer::openOcdTool(const QString &rawName, const QJsonObject &arguments)
{
    requireProtocol("openocd");
    const auto name = resolveOpenOcdAction(rawName, arguments);
    const bool writes = name == "configure_openocd" || name == "start_openocd" || name == "cancel_openocd"
        || name == "create_openocd_view" || name == "close_openocd_view" || name == "import_openocd_configuration"
        || name == "export_openocd_scripts";
    if (writes && !engine->allowControl) { fail("AI 控制未开启，请在设置 → AI / MCP 中允许控制"); }
    if (name == "list_openocd_views")
    {
        QJsonArray views;
        for (auto view : engine->openocdViews)
        {
            const auto state = view->state(0, 1);
            const auto config = view->configuration();
            views.append(QJsonObject {{"view_id", view->viewId}, {"title", view->title}, {"has_page", view->hasPage},
                {"running", view->busy()}, {"status", state["status"]}, {"operation", state["operation"]},
                {"job_id", state["job_id"]}, {"revision", view->revision()},
                {"adapter_serial", config["adapter_serial"]}, {"target", config["target"]},
                {"board", config["board"]}, {"action", config["action"]}});
        }
        return {{"views", views}};
    }
    if (name == "create_openocd_view")
    {
        if (arguments.contains("configuration") && !arguments["configuration"].isObject()) { fail("configuration 必须是对象"); }
        if (arguments.contains("title") && (!arguments["title"].isString() || arguments["title"].toString().size() > 200)) { fail("title 应为最多 200 个字符的字符串"); }
        if (arguments.contains("activate") && !arguments["activate"].isBool()) { fail("activate 必须为布尔值"); }
        if (openOcdViewHandler) { return openOcdViewHandler(name, arguments); }
        return engine->createOpenOcdView(arguments["title"].toString(), arguments["configuration"].toObject())->state();
    }
    if (name == "close_openocd_view")
    {
        const auto id = arguments["view_id"].toString();
        if (id.isEmpty()) { fail("关闭页面必须明确指定 view_id"); }
        if (engine->openOcdView(id)->busy()) { fail("该页面仍有活动任务，请先完成或取消"); }
        if (openOcdViewHandler) { return openOcdViewHandler(name, arguments); }
        engine->removeOpenOcdView(id);
        return {{"closed", id}};
    }
    if ((writes || arguments.contains("view_id")) && (!arguments["view_id"].isString() || arguments["view_id"].toString().isEmpty()))
    {
        fail("view_id 必须是非空字符串");
    }
    auto service = engine->openOcdView(arguments["view_id"].toString());
    if (name == "list_openocd_configs")
    {
        return service->catalog(arguments["executable"].toString(), arguments["scripts_dir"].toString());
    }
    if (name == "get_openocd_state" || name == "read_openocd_rtt")
    {
        const auto limit = integer(arguments, "limit", 100);
        if (limit < 1 || limit > 200) { fail("limit 范围 1..200"); }
        const auto after = integer(arguments, "after", 0);
        return name == "read_openocd_rtt" ? service->readRtt(after, int(limit)) : service->state(after, int(limit));
    }
    if (name == "search_openocd_rtt")
    {
        const auto offset = integer(arguments, "offset", 0);
        const auto limit = integer(arguments, "limit", 100);
        if (offset > 512 * 1024 || limit < 1 || limit > 200) { fail("RTT 搜索分页参数超出范围"); }
        if (arguments.contains("snapshot") && !arguments["snapshot"].isString()) { fail("snapshot 必须是字符串"); }
        if (arguments.contains("filter"))
        {
            if (!arguments["filter"].isObject()) { fail("filter 必须是对象"); }
            if (arguments.contains("snapshot")) { fail("更新筛选条件时请省略 snapshot"); }
            service->setRttFilter(patchedSearchFilter(service->rttFilter(), arguments["filter"].toObject()));
        }
        return service->searchRtt(int(offset), int(limit), arguments["snapshot"].toString());
    }
    if (name == "preflight_openocd")
    {
        if (!arguments["operation"].isString()) { fail("preflight 必须明确指定 operation"); }
        const auto op = arguments["operation"].toString();
        QJsonObject result {{"view_id", service->viewId}, {"revision", service->revision()},
            {"operation", op}, {"ok", false}, {"hardware_checked", false}};
        QJsonArray issues;
        if (service->busy())
        {
            issues.append(QJsonObject {{"code", "busy"}, {"message", "当前页面已有运行中的任务"}});
        }
        QJsonObject plan;
        try
        {
            plan = service->preview(op);
        }
        catch (const std::runtime_error &exception)
        {
            issues.append(QJsonObject {{"code", "invalid_plan"}, {"message", QString::fromUtf8(exception.what())}});
        }
        if (!plan.isEmpty())
        {
            result["writes_flash"] = plan["writes_flash"];
            result["touches_hardware"] = plan["touches_hardware"];
            result["binary_ranges"] = plan["binary_ranges"].toArray();
            if (plan["touches_hardware"].toBool())
            {
                try
                {
                    engine->checkOpenOcdProbe(service);
                }
                catch (const std::runtime_error &exception)
                {
                    issues.append(QJsonObject {{"code", "probe_conflict"}, {"message", QString::fromUtf8(exception.what())}});
                }
            }
        }
        result["issues"] = issues;
        result["ok"] = issues.isEmpty();
        return result;
    }
    if (name == "preview_openocd") { return service->preview(arguments["operation"].toString(service->configuration()["action"].toString("flash"))); }
    if (name == "preview_openocd_scripts") { return service->previewScripts(arguments["operation"].toString()); }
    if (name == "export_openocd_scripts")
    {
        if (!arguments["output_dir"].isString() || arguments["output_dir"].toString().trimmed().isEmpty())
        {
            fail("export_scripts 必须提供绝对目录路径 output_dir");
        }
        return service->exportScripts(arguments["output_dir"].toString(), arguments["operation"].toString());
    }
    if (name == "export_openocd_configuration") { return service->exportConfiguration(); }
    if (name == "import_openocd_configuration")
    {
        if (!arguments["document"].isObject()) { fail("document 必须是 OpenOCD 配置对象"); }
        service->importConfiguration(arguments["document"].toObject(), integer(arguments, "revision"));
        if (!service->hasPage && openOcdViewHandler) { openOcdViewHandler("ensure_openocd_view", {{"view_id", service->viewId}}); }
    }
    else if (name == "configure_openocd")
    {
        if (!arguments["patch"].isObject()) { fail("必须提供 patch 对象"); }
        if (arguments.contains("title") && (!arguments["title"].isString() || arguments["title"].toString().trimmed().isEmpty()
            || arguments["title"].toString().size() > 200)) { fail("title 应为 1..200 个字符"); }
        service->configure(arguments["patch"].toObject(), integer(arguments, "revision"));
        if (!service->hasPage && openOcdViewHandler) { openOcdViewHandler("ensure_openocd_view", {{"view_id", service->viewId}}); }
        if (arguments.contains("title"))
        {
            service->title = arguments["title"].toString().trimmed();
            emit engine->openOcdViewsChanged();
        }
    }
    else if (name == "start_openocd")
    {
        if (integer(arguments, "revision") != service->revision()) { fail("OpenOCD 配置已更改，请重新读取 revision"); }
        const auto op = arguments["operation"].toString();
        service->preview(op);
        if (!service->hasPage && openOcdViewHandler) { openOcdViewHandler("ensure_openocd_view", {{"view_id", service->viewId}}); }
        service->start(op, integer(arguments, "revision"));
    }
    else if (name == "cancel_openocd")
    {
        service->cancel(arguments["job_id"].toString());
    }
    return service->state();
}

QJsonArray McpServer::openOcdTools() const
{
    const QJsonObject string {{"type", "string"}};
    const QJsonObject boolean {{"type", "boolean"}};
    const QJsonObject nonNegativeInt {{"type", "integer"}, {"minimum", 0}};
    const QJsonObject portInt {{"type", "integer"}, {"minimum", 0}, {"maximum", 65535}};
    const QJsonObject viewId {{"type", "string"}, {"minLength", 1}, {"description", "Board page id from openocd_inspect(action=list_views). Required for all mutations except create; read-only actions may omit only when exactly one page exists."}};
    const auto choice = [](const QJsonArray &values)
    {
        return QJsonObject {{"type", "string"}, {"enum", values}};
    };
    const QJsonObject operation = choice({
        "version", "connect", "flash", "verify", "erase", "read",
        "probe", "reset", "halt", "resume", "server", "custom", "rtt"
    });
    const QJsonObject patchProperties {
        {"executable", string}, {"scripts_dir", string},
        {"mode", choice({"board", "target"})}, {"board", string}, {"interface", string}, {"target", string},
        {"transport", choice({"default", "swd", "jtag", "hla_swd", "hla_jtag", "dapdirect_swd", "dapdirect_jtag", "swim"})},
        {"speed_khz", QJsonObject {{"type", "integer"}, {"minimum", 0}, {"maximum", 100000}}},
        {"adapter_serial", string},
        {"reset_config", choice({"board", "none", "software", "srst_only", "connect_under_reset", "connect_assert_srst", "srst_nogate"})},
        {"strategy", choice({"program", "esp"})}, {"startup", choice({"default", "reset_init", "reset_halt", "halt"})},
        {"action", choice({"flash", "verify", "erase", "read", "probe", "reset", "halt", "resume", "server", "custom"})},
        {"before_target", QJsonObject {{"type", "array"}, {"maxItems", 32}, {"items", string}}},
        {"auto_reset_fallback", boolean},
        {"verify", boolean}, {"reset_run", boolean},
        {"timeout_ms", QJsonObject {{"type", "integer"}, {"minimum", 5000}, {"maximum", 600000}}},
        {"range_address", string}, {"range_length", string}, {"read_output", string},
        {"custom_commands", QJsonObject {{"type", "array"}, {"maxItems", 64}, {"items", string}}},
        {"custom_script", string},
        {"gdb_port", portInt}, {"telnet_port", portInt}, {"tcl_port", portInt},
        {"rtt_mode", choice({"managed", "external"})},
        {"rtt_host", string}, {"rtt_address", string}, {"rtt_size", string}, {"rtt_id", string},
        {"rtt_startup", choice({"attach", "resume", "reset_run"})},
        {"rtt_channel", QJsonObject {{"type", "integer"}, {"minimum", 0}, {"maximum", 255}}},
        {"rtt_poll_ms", QJsonObject {{"type", "integer"}, {"minimum", 1}, {"maximum", 1000}}},
        {"rtt_port", portInt}, {"rtt_gdb_port", portInt},
        {"images", QJsonObject {{"type", "array"}, {"maxItems", 16}, {"items", QJsonObject {
            {"type", "object"}, {"additionalProperties", false}, {"properties", QJsonObject {{"path", string}, {"address", string}}}, {"required", QJsonArray {"path"}}}}}}
    };
    const QJsonObject patchSchema {{"type", "object"}, {"additionalProperties", false}, {"properties", patchProperties}};

    QJsonArray result;
    const auto add = [&](const QString &name, const QString &description, const QJsonObject &properties, const QJsonArray &required, bool read)
    {
        result.append(QJsonObject {{"name", name}, {"description", description},
            {"inputSchema", QJsonObject {{"type", "object"}, {"additionalProperties", false}, {"properties", properties}, {"required", required}}},
            {"annotations", QJsonObject {{"readOnlyHint", read}, {"destructiveHint", !read}, {"openWorldHint", !read}}}});
    };

    add("openocd_inspect",
        "Read-only OpenOCD inspection. Requires OpenOCD access (no AI control). Actions: "
        "list_views (list board pages, view_id, revision, probe serial, status); "
        "list_configs (discover board/interface/target .cfg files without launching OpenOCD); "
        "state (read config, revision, active job, server_ready, exit_code, diagnosis, reset_retried and incremental logs via after/limit); "
        "preflight (requires operation; checks local plan and shared probe conflicts, returns ok, issues and inclusive BIN ranges; no hardware or port checks); "
        "preview (validate & preview generated Tcl for any of 13 operations: version, connect, flash, verify, erase, read, probe, reset, halt, resume, server, custom, rtt); "
        "export_config (return versioned JSON config matching GUI Export); "
        "preview_scripts (preview the 7-file cross-platform script bundle: flash.cfg, job.cfg, actions.tcl, .ps1, .cmd, .sh, .py without writing disk).",
        {
            {"action", choice({"list_views", "list_configs", "state", "preflight", "preview", "export_config", "preview_scripts"})},
            {"view_id", viewId},
            {"executable", string},
            {"scripts_dir", string},
            {"after", nonNegativeInt},
            {"limit", QJsonObject {{"type", "integer"}, {"minimum", 1}, {"maximum", 200}}},
            {"operation", operation}
        },
        {"action"}, true);

    add("openocd_control",
        "Full OpenOCD control & script export. Requires OpenOCD access AND AI control. Actions: "
        "create (new OpenOCD tab with optional title/configuration/activate); "
        "close (close idle OpenOCD view_id); "
        "configure (patch shared GUI config using current revision; supports board/target, transport incl. swim, before_target, reset_config, auto_reset_fallback, images ELF/AXF/HEX/S19/MOT/BIN, erase/read ranges, GDB/Telnet/Tcl ports, custom Tcl, RTT); "
        "import_config (import GUI JSON document using current revision); "
        "start (run async job for any operation: version, connect, flash, verify, erase, read, probe, reset, halt, resume, server [persistent GDB/Telnet/Tcl], custom, rtt [persistent]); "
        "cancel (stop active job_id); "
        "export_scripts (write self-contained 7-file cross-platform scripts to output_dir/<action_or_debug>/ with external firmware refs, runtime CLI overrides, and auto connect_assert_srst retry).",
        {
            {"action", choice({"create", "close", "configure", "import_config", "start", "cancel", "export_scripts"})},
            {"view_id", viewId},
            {"revision", nonNegativeInt},
            {"title", string},
            {"activate", boolean},
            {"configuration", patchSchema},
            {"patch", patchSchema},
            {"document", QJsonObject {{"type", "object"}}},
            {"operation", operation},
            {"job_id", string},
            {"output_dir", string}
        },
        {"action"}, false);

    add("openocd_rtt",
        "Read or search an OpenOCD board's bounded RTT journal without consuming it. Requires OpenOCD access (no AI control). "
        "action=read returns raw hex, UTF-8 text (with ANSI), timestamp and seq using independent after/limit cursors; "
        "action=search searches retained RTT lines (syncing optional filter with GUI search box; supports text, case_sensitive, whole_word, regex, logical && / ||).",
        {
            {"action", choice({"read", "search"})},
            {"view_id", viewId},
            {"after", nonNegativeInt},
            {"offset", nonNegativeInt},
            {"limit", QJsonObject {{"type", "integer"}, {"minimum", 1}, {"maximum", 200}}},
            {"snapshot", string},
            {"filter", QJsonObject {{"type", "object"}, {"additionalProperties", false}, {"properties", QJsonObject {
                {"text", string}, {"case_sensitive", boolean}, {"whole_word", boolean}, {"regex", boolean}, {"logical", boolean}}}}}
        },
        {"action"}, true);

    return result;
}
}
