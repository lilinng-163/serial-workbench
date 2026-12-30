# SPDX-License-Identifier: Apache-2.0
"""Packaged MCP OpenOCD workflow using a process fixture, never hardware."""

import argparse
import asyncio
import json
from pathlib import Path
import socket
import subprocess
import tempfile
import time

from mcp import ClientSession, StdioServerParameters
from mcp.client.stdio import stdio_client
from mcp.client.streamable_http import streamable_http_client
from smoke_native import unpack


async def check(url, bridge, config, rtt_fixture=None):
    async with streamable_http_client(url) as (read, write, _):
        async with ClientSession(read, write) as client:
            await client.initialize()
            tools = {item.name: item for item in (await client.list_tools()).tools}
            assert len(tools) == 11, list(tools.keys())
            assert all(name in tools for name in (
                "read_usage_guide", "get_status", "manage_connection", "send_data",
                "read_channel", "search_logs", "frame_script", "model_3d",
                "openocd_inspect", "openocd_control", "openocd_rtt"))
            guide = unpack(await client.call_tool("read_usage_guide", {"topic": "openocd"}))
            assert "preflight" in guide["guide"]
            state = unpack(await client.call_tool("openocd_inspect", {"action": "state"}))
            view_id = state["view_id"]
            state = unpack(await client.call_tool("openocd_control", {
                "action": "configure", "view_id": view_id, "revision": state["revision"], "patch": config, "title": "Board A"}))
            catalog = unpack(await client.call_tool("openocd_inspect", {"action": "list_configs", "view_id": view_id}))
            assert not catalog["error"] and "board/fixture.cfg" in catalog["boards"]
            check_result = unpack(await client.call_tool("openocd_inspect", {
                "action": "preflight", "view_id": view_id, "operation": "flash"}))
            assert check_result["ok"] and not check_result["hardware_checked"]
            assert check_result["binary_ranges"][0]["start"] == "0x8000000"
            preview = unpack(await client.call_tool("openocd_inspect", {"action": "preview", "view_id": view_id, "operation": "flash"}))
            assert preview["writes_flash"] and preview["revision"] == state["revision"]
            script_preview = unpack(await client.call_tool("openocd_inspect", {
                "action": "preview_scripts", "view_id": view_id, "operation": "flash"}))
            assert script_preview["dir_name"] == "flash" and len(script_preview["files"]) == 7
            export_root = Path(config["scripts_dir"]).parent / "mcp-exported-scripts"
            script_export = unpack(await client.call_tool("openocd_control", {
                "action": "export_scripts", "view_id": view_id, "output_dir": str(export_root), "operation": "server"}))
            assert script_export["dir_name"] == "debug" and (Path(script_export["output_dir"]) / "debug.ps1").is_file()
            second = unpack(await client.call_tool("openocd_control", {
                "action": "create", "title": "Board B", "configuration": {**config, "adapter_serial": "PROBE-B"}}))
            second_id = second["view_id"]
            assert second_id != view_id
            assert (await client.call_tool("get_openocd_state")).isError
            assert (await client.call_tool("configure_openocd", {
                "revision": state["revision"], "patch": {"verify": False}})).isError
            state = unpack(await client.call_tool("configure_openocd", {
                "view_id": view_id, "revision": state["revision"], "patch": {"adapter_serial": "PROBE-A"}}))
            same_second = unpack(await client.call_tool("get_openocd_state", {"view_id": second_id}))
            assert same_second["revision"] == second["revision"]
            assert same_second["configuration"]["adapter_serial"] == "PROBE-B"
            assert len(unpack(await client.call_tool("list_openocd_views"))["views"]) == 2
            params = StdioServerParameters(command=str(bridge), args=["--url", url])
            async with stdio_client(params) as (sr, sw):
                async with ClientSession(sr, sw) as other:
                    await other.initialize()
                    same = unpack(await other.call_tool("get_openocd_state", {"view_id": view_id}))
                    assert same["configuration"] == state["configuration"]
                    started = unpack(await other.call_tool("start_openocd", {
                        "view_id": view_id, "operation": "flash", "revision": state["revision"]}))
                    assert started["job_id"]
                    for _ in range(100):
                        finished = unpack(await client.call_tool("get_openocd_state", {"view_id": view_id}))
                        if not finished["running"]:
                            break
                        await asyncio.sleep(0.03)
                    assert finished["status"] == "succeeded", finished
                    independently = unpack(await other.call_tool("get_openocd_state", {"view_id": view_id}))
                    assert independently["records"] == finished["records"]
                    assert independently["next_cursor"] == finished["next_cursor"]
                    assert finished["exit_code"] == 0
                    idle_second = unpack(await other.call_tool("get_openocd_state", {"view_id": second_id}))
                    assert idle_second["status"] == "idle" and not idle_second["records"]
                    document = unpack(await other.call_tool("export_openocd_configuration", {"view_id": view_id}))
                    assert document["format"] == "serial-workbench.openocd" and document["version"] == 1
                    changed = unpack(await client.call_tool("configure_openocd", {
                        "view_id": view_id, "revision": finished["revision"], "patch": {"verify": False}}))
                    document["title"] = "Imported board"
                    imported = unpack(await other.call_tool("import_openocd_configuration", {
                        "view_id": view_id, "revision": changed["revision"], "document": document}))
                    assert imported["configuration"] == document["configuration"]
                    assert imported["title"] == "Imported board" and not imported["running"]
                    invalid = {**document, "version": 2}
                    assert (await client.call_tool("import_openocd_configuration", {
                        "view_id": view_id, "revision": imported["revision"], "document": invalid})).isError
                    unchanged = unpack(await client.call_tool("get_openocd_state", {"view_id": view_id}))
                    assert unchanged["revision"] == imported["revision"]
                    unpack(await other.call_tool("close_openocd_view", {"view_id": view_id}))
                    assert (await client.call_tool("get_openocd_state", {"view_id": view_id})).isError
                    remaining = unpack(await client.call_tool("list_openocd_views"))["views"]
                    assert len(remaining) == 1 and remaining[0]["view_id"] == second_id
                    assert unpack(await client.call_tool("get_openocd_state", {"view_id": second_id}))["configuration"] == second["configuration"]
                    unpack(await client.call_tool("close_openocd_view", {"view_id": second_id}))
                    assert not unpack(await client.call_tool("list_openocd_views"))["views"]
                    recreated = unpack(await client.call_tool("create_openocd_view", {"title": "Recreated"}))
                    assert recreated["view_id"] not in (view_id, second_id)
                    if rtt_fixture:
                        await check_rtt(client, other, recreated, config, rtt_fixture)
                    print("PASS packaged OpenOCD HTTP/STDIO: board pages, configuration export/import, scoped config, catalog, preview, fixture job, independent logs, isolated close/recreate")


async def check_rtt(client, other, view, config, fixture):
    view_id = view["view_id"]
    patch = {**config, "executable": str(fixture.resolve()), "images": [],
             "rtt_address": "0x2000002C", "rtt_size": "0x100"}
    view = unpack(await client.call_tool("configure_openocd", {
        "view_id": view_id, "revision": view["revision"], "patch": patch}))
    plan = unpack(await other.call_tool("preview_openocd", {"view_id": view_id, "operation": "rtt"}))
    assert plan["persistent"] and not plan["writes_flash"]
    active = unpack(await client.call_tool("start_openocd", {
        "view_id": view_id, "operation": "rtt", "revision": view["revision"]}))
    for _ in range(100):
        received = unpack(await client.call_tool("read_openocd_rtt", {"view_id": view_id}))
        if received["received_bytes"] > 0:
            break
        await asyncio.sleep(0.05)
    assert received["status"] == "connected", received
    assert "RTT heartbeat" in "".join(record["text"] for record in received["records"])
    independently = unpack(await other.call_tool("read_openocd_rtt", {"view_id": view_id}))
    assert independently["records"][:len(received["records"])] == received["records"]
    assert any("1b5b33326d" in record["hex"] for record in received["records"])
    assert (await client.call_tool("read_openocd_rtt", {"view_id": view_id, "limit": 201})).isError
    assert (await client.call_tool("configure_openocd", {
        "view_id": view_id, "revision": view["revision"], "patch": {"rtt_channel": 1}})).isError
    unpack(await other.call_tool("cancel_openocd", {"view_id": view_id, "job_id": active["job_id"]}))
    for _ in range(80):
        view = unpack(await client.call_tool("get_openocd_state", {"view_id": view_id}))
        if not view["running"]:
            break
        await asyncio.sleep(0.05)
    assert view["status"] == "cancelled", view
    last_cursor = unpack(await other.call_tool("read_openocd_rtt", {"view_id": view_id}))["latest_cursor"]

    # Existing-server mode never owns or terminates the server process.
    payload = "\x1b[33m[WARN] 已有 RTT 服务\x1b[0m\r\n".encode()
    after_reconnect = "\x1b[32m[INFO] RTT 继续接收\x1b[0m\r\n".encode()
    allow_drop = asyncio.Event()
    disconnected = asyncio.Event()
    connections = 0

    async def serve(reader, writer):
        nonlocal connections
        connections += 1
        first = connections == 1
        try:
            if first:
                # Split an ANSI sequence and a UTF-8 character across writes.
                for part in (payload[:3], payload[3:13], payload[13:]):
                    writer.write(part)
                    await writer.drain()
                    await asyncio.sleep(0.08)
                await allow_drop.wait()
            else:
                writer.write(after_reconnect)
                await writer.drain()
                await reader.read()
        finally:
            writer.close()
            await writer.wait_closed()
            if not first:
                disconnected.set()

    server = await asyncio.start_server(serve, "127.0.0.1", 0)
    async with server:
        port = server.sockets[0].getsockname()[1]
        view = unpack(await other.call_tool("configure_openocd", {
            "view_id": view_id, "revision": view["revision"], "patch": {
                "rtt_mode": "external", "rtt_port": port, "executable": "missing-openocd"}}))
        active = unpack(await client.call_tool("start_openocd", {
            "view_id": view_id, "operation": "rtt", "revision": view["revision"]}))
        for _ in range(80):
            received = unpack(await other.call_tool("read_openocd_rtt", {"view_id": view_id, "after": last_cursor}))
            if received["received_bytes"] == len(payload):
                break
            await asyncio.sleep(0.05)
        assert bytes.fromhex("".join(record["hex"] for record in received["records"])) == payload
        assert received["job_id"] == active["job_id"]
        match = unpack(await client.call_tool("search_openocd_rtt", {"view_id": view_id,
            "filter": {"text": "^\\[WARN\\] 已有 RTT 服务$", "regex": True, "case_sensitive": True}}))
        assert [row["text"] for row in match["rows"]] == ["[WARN] 已有 RTT 服务"]
        same = unpack(await other.call_tool("search_openocd_rtt", {"view_id": view_id}))
        assert same["rows"] == match["rows"] and same["filter"] == match["filter"]
        before_drop = received["next_cursor"]
        allow_drop.set()
        for _ in range(100):
            resumed = unpack(await other.call_tool("read_openocd_rtt", {"view_id": view_id, "after": before_drop}))
            if resumed["connection_bytes"] == len(after_reconnect) and resumed["connection"] == 2:
                break
            await asyncio.sleep(0.05)
        assert resumed["status"] == "connected" and resumed["job_id"] == active["job_id"]
        assert bytes.fromhex("".join(record["hex"] for record in resumed["records"])) == after_reconnect
        assert (await client.call_tool("search_openocd_rtt", {"view_id": view_id, "snapshot": match["snapshot"]})).isError
        combined = unpack(await other.call_tool("search_openocd_rtt", {"view_id": view_id,
            "filter": {"text": "RTT && 服务 || 继续接收", "regex": False, "logical": True}}))
        assert combined["total_matches"] == 2
        unpack(await other.call_tool("cancel_openocd", {"view_id": view_id, "job_id": active["job_id"]}))
        await asyncio.wait_for(disconnected.wait(), 3)
        assert server.is_serving()
    print("PASS RTT HTTP/STDIO: managed process, ANSI/UTF-8, reconnect, native search, independent cursors and cancellation")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--app-dir", type=Path, required=True)
    parser.add_argument("--fixture", type=Path, required=True)
    parser.add_argument("--rtt-fixture", type=Path)
    args = parser.parse_args()
    app = args.app_dir.resolve() / "SerialWorkbench.exe"
    bridge = app.with_name("SerialWorkbenchMCP.exe")
    assert args.fixture.is_file()
    with tempfile.TemporaryDirectory(prefix="openocd-http-", dir=Path("build")) as root:
        folder = Path(root).resolve()
        (folder / "scripts/board").mkdir(parents=True)
        (folder / "scripts/board/fixture.cfg").write_text("# test fixture\n", encoding="utf-8")
        firmware = folder / "firmware.bin"
        firmware.write_bytes(b"process fixture, not a real firmware image")
        settings = folder / "settings.json"
        settings.write_text(json.dumps({"allow_ai_control": True, "mcp_protocols": {"openocd": True}}), encoding="utf-8")
        config = {"executable": str(args.fixture.resolve()), "scripts_dir": str(folder / "scripts"),
                  "mode": "board", "board": "board/fixture.cfg",
                  "images": [{"path": str(firmware), "address": "0x08000000"}]}
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        process = subprocess.Popen([str(app), "--headless", "--settings", str(settings), "--mcp-port", str(port)])
        try:
            for _ in range(50):
                assert process.poll() is None, process.returncode
                try:
                    with socket.create_connection(("127.0.0.1", port), timeout=0.2):
                        break
                except OSError:
                    time.sleep(0.1)
            else:
                raise TimeoutError("Native MCP did not start")
            asyncio.run(check(f"http://127.0.0.1:{port}/mcp", bridge, config, args.rtt_fixture))
        finally:
            try:
                stopped = subprocess.run([str(app.with_name("SerialWorkbenchCLI.exe")), "stop", "--settings", str(settings)],
                                         capture_output=True, encoding="utf-8", errors="replace", timeout=10)
                assert stopped.returncode == 0, (stopped.stdout, stopped.stderr, process.poll())
                assert process.wait(timeout=10) == 0, process.returncode
            finally:
                if process.poll() is None:
                    process.terminate()
                    process.wait(timeout=5)


if __name__ == "__main__":
    main()
