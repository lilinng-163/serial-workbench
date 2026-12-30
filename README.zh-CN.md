<!-- SPDX-License-Identifier: Apache-2.0 -->
<div align="center">
  <img src="resources/brand/lightning.svg" width="88" alt="Serial Workbench 标志">
  <h1>Serial Workbench</h1>
  <p><strong>设备、终端与 AI，共享同一个调试会话。</strong></p>
  <p>面向串口、TCP、UDP 和 SSH 的原生桌面调试工作台，集成波形工具与 MCP。</p>
  <p>
    <a href="https://github.com/lilinng-163/serial-workbench/releases/latest"><img src="https://img.shields.io/github/v/release/lilinng-163/serial-workbench?style=flat-square&color=497b58" alt="最新版本"></a>
    <img src="https://img.shields.io/badge/platform-Windows_x64-497b58?style=flat-square" alt="Windows x64">
    <img src="https://img.shields.io/badge/Qt-6.9%2B-41cd52?style=flat-square&logo=qt&logoColor=white" alt="Qt 6.9 及以上">
    <img src="https://img.shields.io/badge/MCP-HTTP_%2B_STDIO-d89032?style=flat-square" alt="HTTP 与 STDIO MCP">
    <a href="LICENSE"><img src="https://img.shields.io/github/license/lilinng-163/serial-workbench?style=flat-square" alt="Apache 2.0 许可证"></a>
  </p>
  <p><a href="README.md">English</a> · <strong>简体中文</strong></p>
  <p><a href="https://github.com/lilinng-163/serial-workbench/releases/latest">下载</a> · <a href="#快速开始">快速开始</a> · <a href="#ai--mcp">AI / MCP</a> · <a href="#使用文档">使用文档</a> · <a href="https://github.com/lilinng-163/serial-workbench/issues">问题反馈</a></p>
</div>

![收发工作台与分组导航](docs/images/home-light.png)

## 为什么使用 Serial Workbench？

在一个应用里保持设备连接，查看输出、检查结构化数据、调节参数，同时让 AI 通过 MCP 分析同一份会话。界面和各个 AI 客户端拥有独立读取游标，互不消耗对方的数据。

基于 **Qt 6 / C++17**。Windows 桌面程序与原生 MCP 桥均无需安装 Python 或 Qt SDK。

## ✨ 功能

| | 可以做什么 |
| --- | --- |
| 🔌 **连接调试** | 串口、TCP 客户端/服务端、UDP、SSH；独立标签、实时端口发现与串口断线恢复。 |
| 🖥️ **SSH 终端** | 专用交互终端，保留 **一万行滚动历史**，支持选择复制、ANSI 颜色、输入法和远端 PTY 尺寸同步。 |
| 📈 **数值波形** | 最多 16 路命名曲线，缩放、平移、光标检查；四路定宽实时读数，可自行选择通道。 |
| 🧊 **3D 模型** | 导入 STL、OBJ、PLY，选择连接与命名数据流，绑定欧拉角/四元数，支持轴映射、手动 XYZ 平移、模型选色及平滑参数标签切换。 |
| 🧩 **JSON / XML** | 独立页面共享连接，增量提取与结构化查看，并提供 JSON 助手。 |
| 🕘 **版本回溯** | 在设置中查看最近三个正式版本的特性并下载安装包，窗口底部显示当前运行版本。 |
| 🎛️ **串口控制** | 滑块、数字输入、开关、按钮和下拉框；控件组、自由拖动缩放并跟随窗口宽度、预设与各控件独立自动发送。 |
| 📦 **文件与协议** | 可调分块和间隔的原始发送、XMODEM-CRC 和 XMODEM-1K 文件传输，以及带持久状态和校验函数的 C 风格帧脚本。 |
| 💾 **OpenOCD** | 多板独立工作台标签页，GUI / MCP 共用配置、任务和日志；支持 **13 种操作**（`version`、`connect`、`flash`、`verify`、`erase`、`read`、`probe`、`reset`、`halt`、`resume`、持久 GDB/Telnet/Tcl `server`、自定义 `custom` Tcl 与 `rtt`）、ELF/AXF/HEX/S19/MOT/BIN、`SWIM` 传输、`before_target` 前置命令、连接失败自动 `connect_assert_srst` 重试、JSON 配置导入导出与 **7 文件跨平台脚本导出**（`flash.cfg`、`job.cfg`、`actions.tcl`、`.ps1`、`.cmd`、`.sh`、`.py`）。全宽 RTT 彩色终端支持 GUI/MCP 原生搜索。使用外部 OpenOCD 安装。[使用指南](skills/serial-workbench/references/openocd.md)。 |
| 🤖 **AI 协作** | Streamable HTTP / STDIO MCP、按协议开放、默认只读，以及独立的 AI 控制权限。 |
| 🎨 **工作空间** | 可分离标签、浅色/深色主题、选色盘与十六进制主题色、自定义背景、数据字体与各页面一键清空。 |

## 📸 界面预览

<table>
  <tr>
    <td width="50%"><img src="docs/images/ssh-terminal.png" alt="带滚动历史的 SSH 专用终端"><br><strong>SSH 终端</strong> · 示例输出与历史回看</td>
    <td width="50%"><img src="docs/images/home-dark.png" alt="深色收发工作台"><br><strong>深色模式</strong> · 分组工具和连接参数</td>
  </tr>
  <tr>
    <td><img src="docs/images/json.png" alt="JSON 数据查看"><br><strong>JSON 查看</strong> · 结构化演示数据</td>
    <td><img src="docs/images/xml.png" alt="XML 数据查看"><br><strong>XML 查看</strong> · 结构化演示数据</td>
  </tr>
  <tr>
    <td><img src="docs/images/serial-controls.png" alt="串口控制面板"><br><strong>串口控制</strong> · 参数卡片与控件组</td>
    <td><img src="docs/images/ai-settings.png" alt="AI 与 MCP 设置"><br><strong>AI / MCP</strong> · 客户端配置与权限</td>
  </tr>
</table>

以上图片均由实际应用使用生成的演示数据或本地测试会话截取。当前应用界面为中文。

## 📥 下载

**[下载最新版本 →](https://github.com/lilinng-163/serial-workbench/releases/latest)**

v0.15.50 精简 MCP 为 11 个工具（完整兼容旧工具名），新增 OpenOCD 全 13 种操作的 AI 接管与 7 文件跨平台脚本导出、下拉框未展开直搜，并修复首次打开不弹更新提示的问题。[查看更新说明](docs/releases/0.15.50.md)。

| 文件 | 适合的使用方式 |
| --- | --- |
| `SerialWorkbench-<版本>-windows-x64-setup.exe` | 安装版，提供快捷方式和卸载入口，推荐使用。 |
| `SerialWorkbench-<版本>-windows-x64-portable.zip` | 便携版，完整解压后运行 `SerialWorkbench.exe`。 |
| `SerialWorkbench-<版本>-windows-x64.exe` | 单文件启动器，自动展开并复用本地运行库缓存。 |
| `SHA256SUMS.txt` | 使用 `Get-FileHash -Algorithm SHA256` 核对下载文件。 |

安装包内含运行库与 MCP 桥。SSH 使用 Windows OpenSSH 客户端（`ssh.exe`）。安装器会检测可见窗口、后台实例与 MCP 桥接，提供保存设置后关闭并继续的选项；静默安装只有显式传入 `/CLOSEAPPLICATIONS` 才会关闭。升级后重新连接 Agent。安装版配置保存在 `%LOCALAPPDATA%/SerialWorkbench/settings.json`，便携版保存在程序目录。详见[安装与升级](docs/windows-installer.md)。

Windows 安装器在开始菜单直接显示透明 Logo 的启动入口，升级时迁移旧快捷方式文件夹。

启动检查更新时，如果两个来源都失败或超时，会在 5、15、60 秒后依次重试；从已运行的后台实例首次打开桌面窗口时也会立即重新检查更新。检查成功后仍按正常的六小时间隔进行。

## 快速开始

在连接参数栏中点击 **快速上手**，或按 **F1** 打开软件内教程。没有设备时可以直接打开演示波形。

1. 安装或解压后启动 **Serial Workbench**。程序不会自动连接硬件。
2. 选择 **串口 / TCP 客户端 / TCP 服务端 / UDP / SSH**，填写连接参数后建立连接。
3. 串口、网络连接可使用收发日志与发送栏，或切换交互终端。**SSH 直接进入终端**，不提供日志模式切换和串口式发送栏。
4. 点击 **+ → 新建控件页面**，添加波形、JSON、XML、串口控制或 **3D 模型**页面，再选择数据来源；多个页面可共享一个连接。
5. 打开 **设置 → AI / MCP**，将 AI 客户端接入正在运行的工作台。

收发日志、串口收发小窗和 JSON/XML 记录列表使用统一搜索开关：**Aa** 区分大小写、**ab** 全词匹配、**.*** 正则表达式、**&&** 逻辑匹配，默认全部关闭。开启逻辑匹配后，`温度 && 报警 || 故障` 表示“同时包含温度与报警，或者包含故障”，`&&` 优先于 `||`；搜索内容本身含运算符时加双引号，例如 `"A||B"`。正则与逻辑可组合，正则项内的运算符也可用双引号保护。表达式无效时显示警示边框，悬停可查看原因，记录继续显示。搜索设置随页面或小窗保存；暂停显示时也能重新筛选，筛选不改变 MCP 共享历史。

没有设备时，可在波形数据来源里选择 **Demo · 演示波形**，或通过命令行启动演示：

```powershell
.\SerialWorkbench.exe --demo --view waveform
```


MCP 客户端现提供精简后的 **11 个按功能聚合的工具**（同时在服务端完全兼容旧版细分工具名）：`search_logs` 原生调用 GUI 搜索，`frame_script` 读取、试解析并应用串口脚本，`model_3d` 全生命周期操作 3D 视图，`openocd_inspect` / `openocd_control` / `openocd_rtt` 完整接管 OpenOCD 硬件操作与跨平台脚本导出。写入需要 AI 控制权限和最新 revision，不覆盖 GUI 未保存内容。安装器默认勾选检测到的 Agent skill，也可在设置 → AI / MCP → Agent 接入 → 配置 skill 中随时安装或更新；启动及切换端口时只读检查各 Agent 的 MCP 地址。详见 [Agent 接入说明](docs/agent-integration.md)。

通过 MCP 修改脚本时，也要把匹配当前协议的 HEX `sample_chunks` 传给 `set_frame_script`，同步更新 GUI 试解析输入；先离线验证，未保存的样本受覆盖保护。脚本编辑器统一使用 skill/指南流程，移除了单独的 AI 提示词窗口。

### 工作区导航

启动后直接进入工作区。选择左侧 **新建连接**，在右栏中选择协议并填写参数。SSH 输入主机别名或地址后按回车即可发起连接，认证和主机指纹确认仍按需显示。左栏按设备实例分组。展开 **串口** 下的连接，可以切换收发页或打开该连接的控制、波形、JSON、XML 和 3D 工具。切换工具的数据源后，左栏随之更新。展开 **OpenOCD** 下的板卡，可直达该板的 **烧录与调试** 或 **RTT 日志**，两者共用一个板卡标签。切换顶部标签时，左栏同步选中对应设备的功能。右键已打开的项目可以重命名或关闭对应标签。需要第二个同类页面时请用标签栏的 **＋**。左上角按钮只控制导航。收发页右上角的 **连接参数**（窄窗显示插头图标）打开右栏，窄窗下覆盖在收发区上方，可点击遮罩关闭。宽窗导航和参数栏的开合动画支持中途反向。切换页面会关闭右栏，返回时不会自动打开。OpenOCD 等工具在各自页面配置。收发区域变窄时，筛选框会移到工具按钮下方。

### 自定义主题色

打开 **设置 → 外观 → 主题色**，主色调整背景与面板的色相，撞色可以独立设置。两者均支持选色盘和 `#RRGGBB` / `#RGB`（例如 `#4080E0`），点击“应用”、按回车或离开输入框即可立即保存。无效格式会提示并保留原颜色。按钮保留所选撞色；链接、图标、TX 日志、波形、边框和选区根据浅色/深色表面调整明暗，避免白色或黑色撞色让内容消失。输入的颜色值原样保存，各窗口和收发小窗同步；“恢复默认主题色/撞色”回到原有配色。背景图片和数据字体仍可独立设置。

### 终端与工作区快捷操作

| 操作 | 快捷键 / 交互 |
| --- | --- |
| 回看终端历史 | 鼠标滚轮或终端滚动条；按住左键拖过上/下边缘可自动滚动、跨屏选中 |
| 复制 / 中断 | `Ctrl+C` 有选区时复制，无选区时向远端发送中断字符 |
| 复制 / 粘贴 | `Ctrl+Shift+C` / `Ctrl+Shift+V`；右键粘贴可单独开关 |
| 选择 SSH 文字 | `Shift` + 方向键；`Ctrl+Shift` + 左右方向键按词选择 |
| 调整数据字号 | `Ctrl` + 鼠标滚轮 |
| 重命名标签 | 右键菜单，或 `F2` |
| 关闭 / 分离标签 | 中键关闭；拖出标签栏或通过右键菜单分离 |

回看历史时，新输出不会把画面强制拉回底部；开始输入时返回实时屏幕。一键清空只重置本地显示，保留 MCP 共享历史。

### 显示设备波形

每个采样发送一行 **wave/1** 报文：

```text
@wave temperature=25.50,voltage=3.300,rpm=1200
```

```c
printf("@wave temperature=%.2f,voltage=%.3f,rpm=%d\r\n",
       (double)temperature, (double)voltage, rpm);
```

使用命名字段，以 CR、LF 或 CRLF 结束。每帧最多 16 路通道。纯数字、普通日志、JSON 和脚本结果分别处理，不会混入波形。详见[波形专用协议](docs/wave-protocol.md)。

支持命名数据流：`@wave[imu] roll=10,pitch=20,yaw=30` 与 `@wave[motor] rpm=1200`。连接、对端和流名分别隔离，曲线与实时数值显示流名；模型页选择 `imu`，MCP 使用 `read_waveform` 的 `stream="imu"`。空流名只匹配旧的 `@wave ...`。模型位置与姿态分别更新；手动世界坐标 XYZ 平移无需遥测，模型颜色可跟随主题，也可用选色盘或十六进制输入。

## 命令行与后台运行

安装目录包含 `SerialWorkbenchCLI.exe`，与 GUI 共享配置和连接：

```powershell
.\SerialWorkbenchCLI.exe start
.\SerialWorkbenchCLI.exe status
.\SerialWorkbenchCLI.exe call get_status
.\SerialWorkbenchCLI.exe show
```

新配置默认只读；已授权发送/连接控制时可用 `start --allow-control` 开启并保存。`--settings` 选择独立配置，`call TOOL --args-file request.json` 传复杂参数，`install-skill AGENT` 和 `configure-agent AGENT` 更新接入。`stop` 会关闭共享实例的所有连接。完整命令与退出码见 [CLI 指南](skills/serial-workbench/references/cli.md)。

## AI / MCP

Skill 安装使用完整内置指南清单，包含 OpenOCD/RTT。更新前的内容归档在 Agent 发现目录之外，具体路径见安装结果。[查看接入指南](docs/agent-integration.md)。


STDIO 接入可自动启动后台工作台，不必先打开界面。设置 → AI / MCP → Agent 接入默认勾选“后台自动启动（STDIO）”。固定 HTTP 接入仍可使用，当前地址在设置或 `SerialWorkbenchCLI status` 中查看；以下 HTTP 示例需要先运行工作台。

### 接入 AI 客户端

设置页可配置本机已安装的 Codex、Claude Code、Claude Desktop、OpenCode、Pi、Hermes、OpenClaw 和 Grok Build。程序只更新 Serial Workbench 对应条目，保留其他客户端设置。也可手动接入：

<details>
<summary><strong>Codex</strong></summary>

```powershell
codex mcp add serial-workbench --url http://127.0.0.1:8765/mcp
```

或在 `~/.codex/config.toml` 中加入：

```toml
[mcp_servers.serial-workbench]
url = "http://127.0.0.1:8765/mcp"
```

</details>

<details>
<summary><strong>Claude Code</strong></summary>

```powershell
claude mcp add --transport http serial-workbench http://127.0.0.1:8765/mcp
```

</details>

<details>
<summary><strong>OpenCode</strong></summary>

V1 `opencode.json` / `opencode.jsonc` 可合并以下条目：

```json
{
  "mcp": {
    "serial-workbench": {
      "type": "remote",
      "url": "http://127.0.0.1:8765/mcp",
      "enabled": true
    }
  }
}
```

采用 `mcp.servers` 的 V2 配置可使用应用内的版本识别与配置功能，详见 [Agent 接入](docs/agent-integration.md)。

</details>

<details>
<summary><strong>Claude Desktop / STDIO 客户端</strong></summary>

将路径替换为自己的安装目录：

```json
{
  "mcpServers": {
    "serial-workbench": {
      "command": "C:/path/to/SerialWorkbench/SerialWorkbenchMCP.exe",
      "args": []
    }
  }
}
```

不传 `--url` 时，桥接程序按需启动或复用后台实例；显式指定 `--url` 则只连接该地址。修改配置后，在 AI 客户端重新加载 MCP 连接。

</details>

当前提供 **25 个客户端适配入口**与 **16 个 skill 安装目标**，涵盖 Cursor、VS Code / Copilot、Cline、Kilo、Kiro、Qoder、Zed、Antigravity、Qwen Code 等。设置页可搜索，也可用 `SerialWorkbenchCLI agents` 查看；Antigravity 桌面端、IDE 和 CLI 的 MCP 与 Skill 统一使用 `~/.gemini/config/`。每个入口可导出配置，路径尚未确认或依版本变化的客户端通过导入接入。其他兼容 MCP 的客户端使用 `export-agent generic`。详见[格式与路径说明](docs/agent-integration.md)。

### AI 可以做什么（11 个精简 MCP 工具）

| 目标 | MCP 工具 |
| --- | --- |
| 了解使用流程、脚本、3D 与 OpenOCD 指南 | `read_usage_guide`（`overview`、`frame_script`、`cli`、`model3d`、`agents`、`openocd`） |
| 发现会话、权限与串口列表 | `get_status`（传入 `include_ports=true` 同时枚举串口） |
| 打开或关闭连接 | `manage_connection`（`action=open\|close`），需要 AI 控制权限 |
| 发送数据或命令 | `send_data`，需要 AI 控制权限 |
| 读取原始输出、波形、JSON/XML 或脚本结果 | `read_channel`（指定 `channel_id` 与 `kind=events\|waveform\|structured\|script_results`），独立游标 |
| 列出或搜索界面显示内容 | `search_logs`（`action=list_views\|search`），与 GUI 共用大小写、全词、正则和逻辑开关 |
| 读取、离线验证或部署串口 C 风格脚本 | `frame_script`（`action=get\|validate\|set`），`set` 需要 AI 控制权限与最新 revision |
| 3D 模型全生命周期与 PNG 截图 | `model_3d`（`action=list\|open\|state\|configure\|capture\|export\|import`） |
| 只读检查 OpenOCD 与预览跨平台脚本 | `openocd_inspect`（`action=list_views\|list_configs\|state\|preflight\|preview\|export_config\|preview_scripts`） |
| 完整接管 OpenOCD 与导出 7 文件脚本包 | `openocd_control`（`action=create\|close\|configure\|import_config\|start\|cancel\|export_scripts`），支持全部 13 种操作（含持久 GDB/Telnet/Tcl `server`、`erase`、`read`、`verify`、`probe`、`custom`、`rtt`），需开启 OpenOCD 访问与 AI 控制权限 |
| 读取或搜索 OpenOCD RTT 日志 | `openocd_rtt`（`action=read\|search`），独立游标与 GUI 同步搜索 |

启动前可用 `openocd_inspect(action="preflight", view_id=..., operation="flash")` 检查本地计划、页面占用及当前实例内的探针冲突。执行预览和 API 都显示 BIN 地址范围（含末地址），分段重叠会被拦截。预检不访问硬件，也不测试端口可用性。失败后可查看 `state.diagnosis` 和日志中的排查建议。

服务端继续兼容所有旧版细分工具名。

可以这样向 AI 提问：

> 读取我当前串口最近的 200 条记录，分析启动失败的原因。之后使用 next_cursor 继续，不要重复分析旧输出。

> 检查 temperature 和 voltage 通道的突变，并与原始接收记录关联。

> 导入我指定路径的 STL，只绑定这台设备的 imu 流，通过姿态状态和截图检查四元数映射是否正确。

修改绑定前读取 [3D MCP 指南](skills/serial-workbench/references/model3d.md)。后台实例可不弹窗截图，但仍需要桌面 OpenGL 环境。保留的姿态或截图不能证明硬件已执行命令，要结合采用帧序号、错误和原始回包判断。

附带的 [Serial Workbench skill](skills/serial-workbench/SKILL.md) 说明连接选择、增量读取、原生搜索与 C 风格帧脚本。AI 可直接调用 `read_usage_guide` 获取正文，也可在安装器中选装对应 Agent 的 skill。AI 打开的连接和应用的脚本会同步显示在界面中；活动提示可直接打开调用详情与调用日志。

### 权限与共享历史

- 新配置默认只允许 AI 读取；发送、建立和关闭连接需要开启 **允许 AI 发送报文和控制连接**。
- 串口、TCP、UDP、SSH 分别设置开放范围。关闭某协议后，MCP 隐藏对应连接与历史，本地操作继续工作。
- 服务仅监听本机回环地址，不启用鉴权；本机可访问该端口的程序能够读取权限允许的数据。
- 共享历史最多保留 20000 条记录或 8 MiB。每个读者保存自己的游标，继续读取时检查 `gap` 与 `session_id`。终端滚动历史是独立的显示缓冲区。
- WSL、容器、远程 Agent 的 `127.0.0.1` 指向各自环境，需要使用能访问 Windows 主机的客户端配置。

## 使用文档

| 文档 | 内容 |
| --- | --- |
| [Agent 接入](docs/agent-integration.md) | 客户端格式、配置路径与连接检查 |
| [波形专用协议](docs/wave-protocol.md) | 分帧、通道名、数值类型与限制 |
| [3D 模型与姿态](docs/model3d.md) | 模型导入、串口字段绑定、欧拉角、四元数和坐标转换 |
| [版本回溯](docs/version-history.md) | 最近正式版本的特性与安装包 |
| [串口控制](docs/serial-controls.md) | 控件组、预设、模板和自动发送 |
| [帧脚本](docs/frame-scripts.md) | C 风格解析 API、校验与示例 |
| [JSON 助手](docs/json-assistant.md) | JSON 结构化工具 |
| [串口文件传输](docs/serial-file-transfer.md) | 原始发送节奏、XMODEM-CRC 和 XMODEM-1K |
| [实时端口发现](docs/live-ports.md) | 端口检测与 USB 设备信息 |
| [Windows 安装](docs/windows-installer.md) | 安装、升级、卸载与分发验证 |
| [项目结构](docs/project-structure.md) | 源码组织 |
| [Docker 开发](docker/README.md) | Linux 构建环境 |

## 从源码构建

Windows 构建需要 **Qt 6.9+**（Widgets、Network、SerialPort、Core5Compat、Svg、OpenGLWidgets、Concurrent、Test）、**CMake 3.21+**、Ninja 和匹配的 C++17 编译器。当前发行包使用 Qt 6.11.1 与 MinGW 13.1。3D 视图需要支持 OpenGL 2.1 或以上的图形环境。

```powershell
git clone https://github.com/lilinng-163/serial-workbench.git
cd serial-workbench

$env:QTDIR = 'C:/Qt/6.11.1/mingw_64'
$env:MINGW_BIN = 'C:/Qt/Tools/mingw1310_64/bin'
.\scripts\build.ps1
```

构建脚本会编译应用、运行原生测试，并将 Qt 运行库部署到 `dist/SerialWorkbenchNative`。Python 仅用于可选集成测试：

```powershell
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r tests/integration/requirements.txt
.\.venv\Scripts\python.exe tests/integration/smoke_native.py --expected-version 0.15.37
```

安装 NSIS，并提供匹配的 Qt 源码目录收集许可证，即可生成安装包、单文件启动器和便携 ZIP：

```powershell
.\scripts\package-release.ps1 -QtSourceRoot 'C:/Qt/6.11.1/Src' -MakeNSIS makensis
```

分发文件与 SHA-256 校验文件位于 `dist/releases/`。开发测试工具、个人配置和自定义背景图片不会进入发行包。

## 参与贡献

欢迎提交问题和聚焦具体功能的 Pull Request。反馈问题时，请附应用版本、Windows 版本、连接类型、复现步骤，以及截图或示例报文；提交前移除凭据和私人设备数据。代码改动请运行相关原生测试。

## 许可证

[Apache-2.0](LICENSE)。随附库、字体和 Agent 图标保留各自许可证与署名，分发包中的 `licenses/` 和对应源码目录均可查看。
