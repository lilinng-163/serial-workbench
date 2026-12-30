// SPDX-License-Identifier: Apache-2.0
#include "openocd_dialog.h"
#include "searchable_combo.h"
#include <algorithm>
#include <functional>

namespace sw
{
namespace
{
Combo *choice(const QString &name, const QList<QPair<QString, QString>> &items)
{
    auto combo = new Combo();
    combo->setObjectName(name);
    combo->setMinimumWidth(180);
    for (const auto &item : items) { combo->addItem(item.first, item.second); }
    return combo;
}

QFormLayout *form(QWidget *parent)
{
    auto layout = new QFormLayout(parent);
    layout->setContentsMargins(12, 18, 12, 12);
    layout->setVerticalSpacing(8);
    layout->setHorizontalSpacing(16);
    layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    return layout;
}

QWidget *fileField(QLineEdit *edit, QWidget *parent, bool directory, const QString &title, bool saveFile = false, const QString &filter = {})
{
    auto row = new QWidget();
    auto layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    auto browse = new QPushButton("浏览…");
    browse->setProperty("variant", "outline");
    browse->setAutoDefault(false);
    layout->addWidget(edit, 1);
    layout->addWidget(browse);
    QObject::connect(browse, &QPushButton::clicked, parent, [edit, parent, directory, title, saveFile, filter]
    {
        const auto path = directory ? QFileDialog::getExistingDirectory(parent, title, edit->text())
            : saveFile ? QFileDialog::getSaveFileName(parent, title, edit->text(), filter)
            : QFileDialog::getOpenFileName(parent, title, edit->text(), filter);
        if (!path.isEmpty() && !edit->isReadOnly()) { edit->setText(QDir::fromNativeSeparators(path)); }
    });
    return row;
}

QString actionButtonTitle(const QString &action)
{
    if (action == "verify") { return "开始校验"; }
    if (action == "erase") { return "开始擦除"; }
    if (action == "read") { return "开始回读"; }
    if (action == "probe") { return "探测目标"; }
    if (action == "reset") { return "复位运行"; }
    if (action == "halt") { return "暂停目标"; }
    if (action == "resume") { return "恢复运行"; }
    if (action == "server") { return "启动调试服务"; }
    if (action == "custom") { return "执行自定义 Tcl"; }
    return "开始烧录";
}

QJsonArray linesToArray(const QString &text)
{
    QJsonArray lines;
    for (const auto &raw : text.split('\n'))
    {
        const auto trimmed = raw.trimmed();
        if (!trimmed.isEmpty()) { lines.append(trimmed); }
    }
    return lines;
}

QString arrayToLines(const QJsonArray &values)
{
    QStringList lines;
    for (const auto &value : values) { lines.append(value.toString()); }
    return lines.join('\n');
}

Combo *configCombo(const QString &name, const QString &kind)
{
    auto combo = new SearchableCombo("搜索" + kind + "名称，例如 ST-Link、STM32 F4…");
    combo->setObjectName(name);
    combo->setEditable(true);
    combo->setInsertPolicy(QComboBox::NoInsert);
    combo->setMinimumWidth(200);
    combo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    combo->lineEdit()->setPlaceholderText("直接输入关键词搜索，展开选择，或填写 .cfg 完整路径");
    combo->setCompleter(nullptr);
    return combo;
}

void selectValue(Combo *combo, const QJsonValue &value)
{
    combo->setCurrentIndex(combo->findData(value.toString()));
}

QTabWidget *tabs(const QString &name)
{
    auto widget = new QTabWidget();
    widget->setObjectName(name);
    widget->setProperty("openocdTabs", true);
    widget->tabBar()->setDrawBase(false);
    return widget;
}

QPlainTextEdit *outputText(const QString &name)
{
    auto edit = new QPlainTextEdit();
    edit->setObjectName(name);
    edit->setReadOnly(true);
    edit->setLineWrapMode(QPlainTextEdit::NoWrap);
    edit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    return edit;
}
}

OpenOcdDialog::OpenOcdDialog(OpenOcdService *owner, QWidget *parent, bool embedded) : QDialog(parent), service(owner), embeddedMode(embedded)
{
    if (embedded) { setWindowFlags(Qt::Widget); }
    setObjectName("openOcdDialog");
    setWindowTitle("OpenOCD");
    setWindowIcon(QIcon(":/brand/lightning.svg"));
    if (embedded)
    {
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    }
    else
    {
        setAttribute(Qt::WA_DeleteOnClose);
        resize(1200, 850);
        setMinimumSize(780, 620);
    }
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(18, 14, 18, 12);
    layout->setSpacing(8);
    auto heading = new QLabel("OpenOCD");
    heading->setObjectName("openocdHeading");
    workspaceTabs = tabs("openocdWorkspaceTabs");
    workspaceTabs->setCornerWidget(heading, Qt::TopLeftCorner);
    workspaceTabs->tabBar()->setObjectName("openocdWorkspaceBar");
    layout->addWidget(workspaceTabs, 1);
    flashPage = new QWidget();
    auto flashLayout = new QVBoxLayout(flashPage);
    flashLayout->setContentsMargins(0, 12, 0, 0);
    flashLayout->setSpacing(12);
    workspaceTabs->addTab(flashPage, "烧录与调试");

    content = new QStackedWidget();
    flashLayout->addWidget(content, 1);
    split = new QSplitter(Qt::Horizontal);
    split->setObjectName("openocdSplit");
    split->setHandleWidth(10);
    split->setChildrenCollapsible(false);
    content->addWidget(split);
    compactTabs = tabs("openocdCompactTabs");
    content->addWidget(compactTabs);
    configurationTabs = tabs("openocdConfigurationTabs");
    configurationTabs->setMinimumWidth(360);
    configurationTabs->installEventFilter(this);
    split->addWidget(configurationTabs);
    auto editor = new QWidget();
    auto body = new QVBoxLayout(editor);
    body->setContentsMargins(0, 0, 8, 0);
    body->setSpacing(14);
    auto tool = new QGroupBox("工具与配置库");
    auto toolForm = form(tool);
    executable = new QLineEdit();
    executable->setObjectName("openocdExecutable");
    scripts = new QLineEdit();
    scripts->setObjectName("openocdScripts");
    scripts->setPlaceholderText("留空时从 OpenOCD 安装目录自动寻找");
    toolForm->addRow("OpenOCD", fileField(executable, this, false, "选择 OpenOCD 可执行文件"));
    toolForm->addRow("Scripts 目录", fileField(scripts, this, true, "选择 OpenOCD scripts 目录"));
    auto fileBar = new QWidget();
    fileBar->setObjectName("openocdFileBar");
    auto fileActions = new QHBoxLayout(fileBar);
    fileActions->setContentsMargins(0, 0, 0, 4);
    fileActions->setSpacing(8);
    auto importConfig = new QPushButton("导入配置…");
    importConfig->setObjectName("openocdImport");
    importConfig->setProperty("variant", "outline");
    auto exportConfig = new QPushButton("导出配置…");
    exportConfig->setObjectName("openocdExport");
    exportConfig->setProperty("variant", "outline");
    auto rescan = new QPushButton("重新扫描");
    rescan->setObjectName("openocdRescan");
    rescan->setProperty("variant", "outline");
    importConfig->setProperty("compactText", "导入");
    exportConfig->setProperty("compactText", "导出");
    rescan->setProperty("compactText", "扫描");
    for (auto button : {importConfig, exportConfig, rescan}) { button->setToolTip(button->text()); }
    for (auto button : {importConfig, exportConfig, rescan}) { button->setAutoDefault(false); }
    fileActions->addWidget(importConfig);
    fileActions->addWidget(exportConfig);
    fileActions->addWidget(rescan);
    workspaceTabs->setCornerWidget(fileBar, Qt::TopRightCorner);
    catalogHint = new QLabel();
    catalogHint->setWordWrap(true);
    catalogHint->setObjectName("muted");
    toolForm->addRow(catalogHint);

    columns = new QBoxLayout(QBoxLayout::LeftToRight);
    columns->setSpacing(14);
    auto device = new QGroupBox("目标设备");
    deviceForm = form(device);
    mode = choice("openocdMode", {{"调试器 + 芯片", "target"}, {"开发板配置", "board"}});
    board = configCombo("openocdBoard", "开发板");
    adapter = configCombo("openocdInterface", "调试器");
    target = configCombo("openocdTarget", "芯片");
    transport = choice("openocdTransport", {{"配置默认", "default"}, {"SWD", "swd"}, {"JTAG", "jtag"},
        {"HLA SWD", "hla_swd"}, {"HLA JTAG", "hla_jtag"}, {"DAP direct SWD", "dapdirect_swd"}, {"DAP direct JTAG", "dapdirect_jtag"},
        {"SWIM", "swim"}});
    speed = new QSpinBox();
    speed->setObjectName("openocdSpeed");
    speed->setRange(0, 100000);
    speed->setSuffix(" kHz");
    speed->setSpecialValueText("配置默认");
    adapterSerial = new QLineEdit();
    adapterSerial->setObjectName("openocdAdapterSerial");
    adapterSerial->setPlaceholderText("单板可留空；并行时每页使用不同序列号");
    deviceForm->addRow("配置方式", mode);
    deviceForm->addRow("开发板", board);
    deviceForm->addRow("调试器", adapter);
    deviceForm->addRow("芯片", target);
    deviceForm->addRow("传输方式", transport);
    deviceForm->addRow("探针序列号", adapterSerial);
    columns->addWidget(device, 1);

    auto flow = new QGroupBox("初始化与烧录流程");
    flowForm = form(flow);
    strategy = choice("openocdStrategy", {{"通用 · program", "program"}, {"Espressif · program_esp", "esp"}});
    startup = choice("openocdStartup", {{"推荐流程（自动初始化）", "default"}, {"init → reset init", "reset_init"},
        {"init → reset halt", "reset_halt"}, {"init → halt（不复位）", "halt"}});
    resetConfig = choice("openocdResetConfig", {{"沿用开发板 / 芯片配置", "board"}, {"无复位线 · none", "none"},
        {"软件复位 · none separate", "software"}, {"SRST 复位线 · srst_only", "srst_only"},
        {"复位下连接 · connect_under_reset", "connect_under_reset"}, {"复位下连接 · SRST (srst_nogate)", "connect_assert_srst"}});
    resetConfig->setToolTip("复位下连接需要实际接好 SRST，并且目标、探针均支持。默认沿用配置文件，不猜测接线。");
    autoResetFallback = new QCheckBox("普通连接失败时自动切换复位下连接重试");
    autoResetFallback->setObjectName("openocdAutoResetFallback");
    autoResetFallback->setToolTip("仅在复位接线为「沿用开发板 / 芯片配置」时生效；导出的脚本也会同步包含自动重试。");
    timeout = new QSpinBox();
    timeout->setRange(5, 600);
    timeout->setSuffix(" s");
    verify = new QCheckBox("写入后校验");
    verify->setObjectName("openocdVerify");
    resetRun = new QCheckBox("完成后复位运行");
    flowForm->addRow("烧录流程", strategy);
    flowForm->addRow("初始化", startup);
    flowForm->addRow("复位接线", resetConfig);
    flowForm->addRow("", autoResetFallback);
    flowForm->addRow("任务超时", timeout);
    flowHint = new QLabel();
    flowHint->setWordWrap(true);
    flowHint->setObjectName("muted");
    flowForm->addRow(flowHint);
    body->addLayout(columns);
    advanced = new QPushButton("初始化与高级设置…");
    advanced->setObjectName("openocdAdvanced");
    advanced->setProperty("variant", "outline");
    advanced->setAutoDefault(false);
    deviceForm->addRow(advanced);

    auto firmware = new QGroupBox("固件与操作");
    auto firmwareLayout = new QVBoxLayout(firmware);
    firmwareLayout->setContentsMargins(12, 18, 12, 12);
    firmwareLayout->setSpacing(8);
    auto actionRow = new QFormLayout();
    actionRow->setContentsMargins(0, 0, 0, 0);
    actionRow->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    action = choice("openocdAction", {
        {"烧录固件 (flash)", "flash"},
        {"校验固件 (verify)", "verify"},
        {"擦除区域 (erase)", "erase"},
        {"回读内存 / Flash (read)", "read"},
        {"探测目标与 Flash (probe)", "probe"},
        {"复位运行 (reset)", "reset"},
        {"暂停目标 (halt)", "halt"},
        {"恢复运行 (resume)", "resume"},
        {"调试服务 GDB / Telnet / Tcl (server)", "server"},
        {"自定义 Tcl (custom)", "custom"}
    });
    actionRow->addRow("操作类型", action);
    firmwareLayout->addLayout(actionRow);

    firmwarePanel = new QWidget(firmware);
    auto firmwarePanelLayout = new QVBoxLayout(firmwarePanel);
    firmwarePanelLayout->setContentsMargins(0, 0, 0, 0);
    firmwarePanelLayout->setSpacing(6);
    images = new QTableWidget(0, 2, firmwarePanel);
    images->setObjectName("openocdImages");
    images->setHorizontalHeaderLabels({"文件路径", "BIN 烧录地址"});
    images->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    images->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Fixed);
    images->setColumnWidth(1, 126);
    images->setWordWrap(false);
    images->setTextElideMode(Qt::ElideMiddle);
    images->verticalHeader()->hide();
    images->setSelectionBehavior(QAbstractItemView::SelectRows);
    connect(images->horizontalHeader(), &QHeaderView::geometriesChanged,
        this, &OpenOcdDialog::resizeFirmwareTable, Qt::QueuedConnection);
    auto filesRow = new QHBoxLayout();
    auto add = new QPushButton("选择固件…");
    auto remove = new QPushButton("移除选中");
    add->setProperty("variant", "outline");
    remove->setProperty("variant", "outline");
    auto fileHint = new QLabel("ELF / AXF / HEX / S19 / MOT 使用文件内地址；BIN 填 0x 地址。ESP 支持多分段。");
    fileHint->setWordWrap(true);
    fileHint->setObjectName("muted");
    filesRow->addWidget(add);
    filesRow->addWidget(remove);
    filesRow->addStretch();
    firmwarePanelLayout->addLayout(filesRow);
    firmwarePanelLayout->addWidget(images);
    firmwarePanelLayout->addWidget(fileHint);
    verifyRowWidget = new QWidget(firmwarePanel);
    auto verifyRow = new QHBoxLayout(verifyRowWidget);
    verifyRow->setContentsMargins(0, 0, 0, 0);
    verifyRow->addWidget(verify);
    verifyRow->addWidget(resetRun);
    verifyRow->addStretch();
    firmwarePanelLayout->addWidget(verifyRowWidget);
    firmwareLayout->addWidget(firmwarePanel);

    rangePanel = new QWidget(firmware);
    rangeForm = new QFormLayout(rangePanel);
    rangeForm->setContentsMargins(0, 0, 0, 0);
    rangeForm->setVerticalSpacing(8);
    rangeForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    rangeAddress = new QLineEdit();
    rangeAddress->setObjectName("openocdRangeAddress");
    rangeAddress->setPlaceholderText("例如 0x08000000");
    rangeLength = new QLineEdit();
    rangeLength->setObjectName("openocdRangeLength");
    rangeLength->setPlaceholderText("例如 0x4000 或 16384");
    readOutput = new QLineEdit();
    readOutput->setObjectName("openocdReadOutput");
    readOutput->setPlaceholderText("新输出 .bin 文件路径（不覆盖已有文件）");
    rangeForm->addRow("起始地址", rangeAddress);
    rangeForm->addRow("范围长度", rangeLength);
    rangeForm->addRow("输出文件", fileField(readOutput, this, false, "选择回读输出文件", true, "二进制文件 (*.bin);;所有文件 (*)"));
    firmwareLayout->addWidget(rangePanel);

    serverPanel = new QWidget(firmware);
    auto serverForm = new QFormLayout(serverPanel);
    serverForm->setContentsMargins(0, 0, 0, 0);
    serverForm->setVerticalSpacing(8);
    serverForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    const auto makePortSpin = [](const QString &name, int defaultVal)
    {
        auto spin = new QSpinBox();
        spin->setObjectName(name);
        spin->setRange(0, 65535);
        spin->setSpecialValueText("禁用");
        spin->setValue(defaultVal);
        return spin;
    };
    gdbPort = makePortSpin("openocdGdbPort", 3333);
    telnetPort = makePortSpin("openocdTelnetPort", 4444);
    tclPort = makePortSpin("openocdTclPort", 6666);
    serverForm->addRow("GDB 端口", gdbPort);
    serverForm->addRow("Telnet 端口", telnetPort);
    serverForm->addRow("Tcl 端口", tclPort);
    auto serverHint = new QLabel("启动后监听 127.0.0.1，可执行 reset halt 并持续保持，点击「取消任务」停止服务。端口设为 0 可单独禁用。");
    serverHint->setWordWrap(true);
    serverHint->setObjectName("muted");
    serverForm->addRow(serverHint);
    firmwareLayout->addWidget(serverPanel);

    customPanel = new QWidget(firmware);
    auto customForm = new QFormLayout(customPanel);
    customForm->setContentsMargins(0, 0, 0, 0);
    customForm->setVerticalSpacing(8);
    customForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    customScript = new QLineEdit();
    customScript->setObjectName("openocdCustomScript");
    customScript->setPlaceholderText("可选：先 source 自定义 .tcl / .cfg 脚本");
    customCommands = new QPlainTextEdit();
    customCommands->setObjectName("openocdCustomCommands");
    customCommands->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    customCommands->setPlaceholderText("每行一条 OpenOCD Tcl 命令，例如：\ninit\nreset halt\nmdw 0x08000000 16");
    customCommands->setFixedHeight(110);
    customForm->addRow("Tcl 脚本", fileField(customScript, this, false, "选择自定义 Tcl 脚本", false, "OpenOCD / Tcl 脚本 (*.tcl *.cfg);;所有文件 (*)"));
    customForm->addRow("Tcl 命令", customCommands);
    firmwareLayout->addWidget(customPanel);

    actionHint = new QLabel();
    actionHint->setWordWrap(true);
    actionHint->setObjectName("muted");
    firmwareLayout->addWidget(actionHint);
    firmwareLayout->addStretch();

    columns->addWidget(firmware, 1);
    body->addStretch();
    configurationTabs->addTab(scrollPanel(editor, "openocdScroll"), "目标与固件");
    auto advancedPage = new QWidget();
    auto advancedLayout = new QBoxLayout(QBoxLayout::LeftToRight, advancedPage);
    advancedColumns = advancedLayout;
    advancedLayout->setContentsMargins(0, 0, 8, 0);
    advancedLayout->setSpacing(14);
    advancedLayout->addWidget(flow, 1, Qt::AlignTop);
    auto adapterOptions = new QGroupBox("调试连接");
    auto adapterOptionsForm = form(adapterOptions);
    adapterOptionsForm->addRow("调试时钟", speed);
    beforeTarget = new QPlainTextEdit();
    beforeTarget->setObjectName("openocdBeforeTarget");
    beforeTarget->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    beforeTarget->setPlaceholderText("在加载芯片配置前执行的 Tcl（每行一条），例如：\nset WORKAREASIZE 0x4000");
    beforeTarget->setFixedHeight(84);
    adapterOptionsForm->addRow("芯片前置 Tcl", beforeTarget);
    auto defaultHint = new QLabel("调试时钟为 0 时沿用配置文件。多板并行时，请在目标页填写不同的调试器序列号。");
    defaultHint->setWordWrap(true);
    defaultHint->setObjectName("muted");
    adapterOptionsForm->addRow(defaultHint);
    advancedLayout->addWidget(adapterOptions, 1, Qt::AlignTop);
    configurationTabs->addTab(scrollPanel(advancedPage, "openocdAdvancedScroll"), "初始化与高级");
    auto toolPage = new QWidget();
    auto toolLayout = new QVBoxLayout(toolPage);
    toolLayout->setContentsMargins(0, 0, 8, 0);
    toolLayout->addWidget(tool);
    auto toolHint = new QLabel("更换 OpenOCD 或 Scripts 目录后，可重新扫描配置库。工具路径与烧录参数共享给 GUI / MCP。");
    toolHint->setObjectName("muted");
    toolHint->setWordWrap(true);
    toolLayout->addWidget(toolHint);
    toolLayout->addStretch();
    configurationTabs->addTab(scrollPanel(toolPage, "openocdToolScroll"), "OpenOCD 工具");

    configurationEditors = {mode, board, adapter, target, transport, flow, adapterOptions, firmware, importConfig};
    for (auto browse : tool->findChildren<QPushButton *>()) { configurationEditors.append(browse); }

    output = new QWidget();
    output->setObjectName("openocdOutputPane");
    output->setMinimumWidth(300);
    auto outputLayout = new QVBoxLayout(output);
    outputLayout->setContentsMargins(0, 0, 0, 0);
    outputLayout->setSpacing(6);
    resultTabs = tabs("openocdResultTabs");
    logs = outputText("openocdLogs");
    logs->setMinimumHeight(100);
    logs->setPlaceholderText("运行检查或任务后，OpenOCD 输出会显示在这里。");
    logs->setMaximumBlockCount(1500);
    plan = outputText("openocdPlan");
    resultTabs->addTab(logs, "运行日志");
    resultTabs->addTab(plan, "执行预览");

    auto scriptPage = new QWidget();
    scriptPage->setObjectName("openocdScriptPreviewPage");
    auto scriptPageLayout = new QVBoxLayout(scriptPage);
    scriptPageLayout->setContentsMargins(6, 6, 6, 6);
    scriptPageLayout->setSpacing(6);
    auto scriptBar = new QHBoxLayout();
    scriptFileChoice = new Combo();
    scriptFileChoice->setObjectName("openocdScriptFile");
    scriptFileChoice->setMinimumWidth(140);
    auto copyScript = new QPushButton("复制当前脚本");
    copyScript->setObjectName("openocdCopyScript");
    copyScript->setProperty("variant", "outline");
    copyScript->setAutoDefault(false);
    exportScriptsPreviewButton = new QPushButton("导出全部脚本…");
    exportScriptsPreviewButton->setObjectName("openocdExportScriptsPreview");
    exportScriptsPreviewButton->setProperty("variant", "outline");
    exportScriptsPreviewButton->setAutoDefault(false);
    scriptBar->addWidget(scriptFileChoice, 1);
    scriptBar->addWidget(copyScript);
    scriptBar->addWidget(exportScriptsPreviewButton);
    scriptPageLayout->addLayout(scriptBar);
    scriptPreview = outputText("openocdScriptPreview");
    scriptPageLayout->addWidget(scriptPreview, 1);
    resultTabs->addTab(scriptPage, "脚本预览");

    outputLayout->addWidget(resultTabs, 1);
    split->addWidget(output);
    split->setStretchFactor(0, 3);
    split->setStretchFactor(1, 2);
    split->setSizes({520, 480});
    split->handle(1)->setToolTip("左右拖动，调整配置区和日志区的宽度");

    status = new QLabel("尚未启动");
    status->setObjectName("openocdStatus");
    status->setWordWrap(true);
    status->setTextFormat(Qt::PlainText);
    layout->addWidget(status);
    progress = new QProgressBar();
    progress->setRange(0, 0);
    progress->setTextVisible(false);
    progress->setFixedHeight(4);
    progress->hide();
    layout->addWidget(progress);
    auto actions = new QHBoxLayout();
    version = new QPushButton("检查版本");
    version->setObjectName("openocdVersion");
    connectTarget = new QPushButton("连接检查");
    connectTarget->setObjectName("openocdConnect");
    connectTarget->setToolTip("初始化并暂停目标，不写闪存；显式选择 reset 时也会复位设备。");
    exportScriptsButton = new QPushButton("导出脚本…");
    exportScriptsButton->setObjectName("openocdExportScripts");
    exportScriptsButton->setToolTip("导出跨平台 7 文件 OpenOCD 脚本目录（flash.cfg / job.cfg / actions.tcl / .ps1 / .cmd / .sh / .py），外部引用固件、支持命令行覆盖参数与自动复位下连接重试。");
    flash = new QPushButton("开始烧录");
    flash->setObjectName("openocdFlash");
    flash->setProperty("primary", true);
    flash->setAutoDefault(false);
    cancelJob = new QPushButton("取消任务");
    cancelJob->setObjectName("openocdCancel");
    for (auto button : {version, connectTarget, exportScriptsButton, flash, cancelJob}) { button->setAutoDefault(false); }
    for (auto button : {version, connectTarget, exportScriptsButton, cancelJob}) { button->setProperty("variant", "outline"); }
    actions->addWidget(version);
    actions->addWidget(connectTarget);
    actions->addWidget(exportScriptsButton);
    actions->addStretch();
    actions->addWidget(cancelJob);
    actions->addWidget(flash);
    flashLayout->addLayout(actions);

    rttPage = createRttPage();
    workspaceTabs->addTab(rttPage, "RTT 日志");

    connect(rttSettings, &OpenOcdRttSettings::edited, this, &OpenOcdDialog::commit);
    connect(workspaceTabs, &QTabWidget::currentChanged, this, [this]
    {
        if (layoutReady) { refreshPlan(); }
        emit workspaceChanged();
    });
    connect(rttAction, &QPushButton::clicked, this, [this]
    {
        if (service->busy())
        {
            const auto state = service->state(0, 1);
            if (state["operation"] == "rtt") { cancelRun(state["job_id"].toString()); }
            return;
        }
        if (commit()) { run("rtt"); }
    });
    connect(rescan, &QPushButton::clicked, this, &OpenOcdDialog::refreshCatalog);
    connect(importConfig, &QPushButton::clicked, this, [this]
    {
        const auto revision = service->revision();
        const auto path = QFileDialog::getOpenFileName(this, "导入 OpenOCD 配置", {}, "OpenOCD 配置 (*.json)");
        if (path.isEmpty()) { return; }
        try { loadConfiguration(path, revision); }
        catch (const std::exception &exception) { status->setText(QString::fromUtf8(exception.what())); }
    });
    connect(exportConfig, &QPushButton::clicked, this, [this]
    {
        auto path = QFileDialog::getSaveFileName(this, "导出 OpenOCD 配置", "OpenOCD.json", "OpenOCD 配置 (*.json)");
        if (path.isEmpty()) { return; }
        if (QFileInfo(path).suffix().isEmpty()) { path += ".json"; }
        try { saveConfiguration(path); }
        catch (const std::exception &exception) { status->setText(QString::fromUtf8(exception.what())); }
    });
    connect(advanced, &QPushButton::clicked, this, [this] { configurationTabs->setCurrentIndex(1); });
    connect(exportScriptsButton, &QPushButton::clicked, this, &OpenOcdDialog::exportScriptsInteractive);
    connect(exportScriptsPreviewButton, &QPushButton::clicked, this, &OpenOcdDialog::exportScriptsInteractive);
    connect(copyScript, &QPushButton::clicked, this, [this]
    {
        if (auto clipboard = QGuiApplication::clipboard())
        {
            clipboard->setText(scriptPreview->toPlainText());
            status->setText("已复制当前脚本内容：" + scriptFileChoice->currentText());
        }
    });
    connect(scriptFileChoice, &Combo::currentIndexChanged, this, [this](int index)
    {
        if (index >= 0 && index < cachedScriptFiles.size())
        {
            scriptPreview->setPlainText(cachedScriptFiles[index].toObject()["content"].toString());
        }
    });
    for (auto edit : {executable, scripts, adapterSerial, rangeAddress, rangeLength, readOutput, customScript})
    {
        connect(edit, &QLineEdit::textChanged, this, &OpenOcdDialog::commit);
    }
    connect(beforeTarget, &QPlainTextEdit::textChanged, this, &OpenOcdDialog::commit);
    connect(customCommands, &QPlainTextEdit::textChanged, this, &OpenOcdDialog::commit);
    connect(executable, &QLineEdit::editingFinished, this, &OpenOcdDialog::refreshCatalog);
    connect(scripts, &QLineEdit::editingFinished, this, &OpenOcdDialog::refreshCatalog);
    for (auto combo : {mode, transport, startup, resetConfig, action}) { connect(combo, &Combo::currentIndexChanged, this, &OpenOcdDialog::commit); }
    for (auto combo : {board, adapter, target}) { connect(combo, &Combo::currentTextChanged, this, &OpenOcdDialog::commit); }
    connect(strategy, &Combo::currentIndexChanged, this, [this]
    {
        if (syncing) { return; }
        if (strategy->currentData() == "esp")
        {
            const QSignalBlocker blocker(startup);
            startup->setCurrentIndex(0);
        }
        commit();
    });
    for (auto spin : {speed, timeout, gdbPort, telnetPort, tclPort}) { connect(spin, &QSpinBox::valueChanged, this, &OpenOcdDialog::commit); }
    for (auto check : {verify, resetRun, autoResetFallback}) { connect(check, &QCheckBox::toggled, this, &OpenOcdDialog::commit); }
    connect(images, &QTableWidget::itemChanged, this, [this](QTableWidgetItem *item)
    {
        if (item->column() == 0)
        {
            const QSignalBlocker blocker(images);
            item->setToolTip(item->text());
        }
        commit();
    });
    connect(add, &QPushButton::clicked, this, [this]
    {
        const auto files = QFileDialog::getOpenFileNames(this, "选择固件", {}, "固件 (*.elf *.axf *.hex *.ihex *.s19 *.srec *.mot *.bin)");
        if (files.isEmpty() || service->busy()) { return; }
        syncing = true;
        if (strategy->currentData() != "esp") { images->setRowCount(0); }
        for (const auto &file : files)
        {
            if (images->rowCount() >= 16) { break; }
            const int row = images->rowCount();
            images->insertRow(row);
            images->setItem(row, 0, new QTableWidgetItem(QDir::fromNativeSeparators(file)));
            images->setItem(row, 1, new QTableWidgetItem());
            if (strategy->currentData() != "esp") { break; }
        }
        syncing = false;
        commit();
    });
    connect(remove, &QPushButton::clicked, this, [this]
    {
        QSet<int> selected;
        for (auto item : images->selectedItems()) { selected.insert(item->row()); }
        auto rows = selected.values();
        std::sort(rows.begin(), rows.end(), std::greater<int>());
        syncing = true;
        for (const int row : rows) { images->removeRow(row); }
        syncing = false;
        commit();
    });
    connect(version, &QPushButton::clicked, this, [this] { run("version"); });
    connect(connectTarget, &QPushButton::clicked, this, [this] { run("connect"); });
    connect(flash, &QPushButton::clicked, this, [this]
    {
        const auto selectedAction = action->currentData().toString();
        run(selectedAction.isEmpty() ? QStringLiteral("flash") : selectedAction);
    });
    connect(cancelJob, &QPushButton::clicked, this, [this]
    {
        const auto state = service->state(0, 1);
        if (state["operation"] != "rtt") { cancelRun(state["job_id"].toString()); }
    });
    connect(service, &OpenOcdService::configurationChanged, this, &OpenOcdDialog::load);
    connect(service, &OpenOcdService::stateChanged, this, &OpenOcdDialog::refreshState);
    clock.setInterval(500);
    connect(&clock, &QTimer::timeout, this, &OpenOcdDialog::refreshState);
    layoutTimer.setSingleShot(true);
    layoutTimer.setInterval(0);
    connect(&layoutTimer, &QTimer::timeout, this, &OpenOcdDialog::arrangeContent);
    load();
    layoutReady = true;
    arrangeContent();
}

OpenOcdDialog::Workspace OpenOcdDialog::workspace() const
{
    return workspaceTabs->currentWidget() == rttPage ? Workspace::Rtt : Workspace::Flash;
}

void OpenOcdDialog::selectWorkspace(Workspace target)
{
    workspaceTabs->setCurrentWidget(target == Workspace::Rtt ? rttPage : flashPage);
}

QWidget *OpenOcdDialog::createRttPage()
{
    auto page = new QWidget();
    auto layout = new QVBoxLayout(page);
    layout->setContentsMargins(8, 8, 8, 6);
    layout->setSpacing(8);

    rttSettings = new OpenOcdRttSettings();
    auto settings = scrollPanel(rttSettings, "openocdRttScroll");
    rttSettingsDialog = new QDialog(this);
    rttSettingsDialog->setObjectName("openocdRttSettingsDialog");
    rttSettingsDialog->setWindowTitle("RTT 连接设置");
    rttSettingsDialog->setWindowIcon(windowIcon());
    rttSettingsDialog->setMinimumSize(420, 360);
    rttSettingsDialog->resize(570, 670);
    auto settingsLayout = new QVBoxLayout(rttSettingsDialog);
    settingsLayout->addWidget(settings, 1);
    auto done = new QPushButton("关闭");
    done->setAutoDefault(false);
    settingsLayout->addWidget(done, 0, Qt::AlignRight);
    connect(done, &QPushButton::clicked, rttSettingsDialog, &QDialog::close);

    rttResultTabs = tabs("openocdRttResultTabs");
    rttConsole = new OpenOcdRttConsole(service);
    rttLogs = outputText("openocdRttLogs");
    rttLogs->setMaximumBlockCount(1500);
    rttPlan = outputText("openocdRttPlan");
    rttResultTabs->addTab(rttConsole, "RTT 终端");
    rttResultTabs->addTab(rttLogs, "连接日志");
    rttResultTabs->addTab(rttPlan, "执行预览");

    layout->addWidget(rttResultTabs, 1);

    auto actions = new QHBoxLayout();
    auto configure = new QPushButton("连接设置…");
    configure->setObjectName("openocdRttSettingsAction");
    configure->setProperty("variant", "outline");
    configure->setAutoDefault(false);
    actions->addWidget(configure);
    actions->addStretch();
    connect(configure, &QPushButton::clicked, this, [this]
    {
        rttSettingsDialog->show();
        rttSettingsDialog->raise();
        rttSettingsDialog->activateWindow();
    });
    rttAction = new QPushButton("启动 RTT");
    rttAction->setObjectName("openocdRttAction");
    rttAction->setAutoDefault(false);
    rttAction->setProperty("primary", true);
    rttAction->setMinimumWidth(128);
    actions->addWidget(rttAction);
    layout->addLayout(actions);
    return page;
}

void OpenOcdDialog::setAppearance(const Theme &theme, const QFont &font)
{
    rttConsole->setAppearance(theme, font);
    rttSettingsDialog->setPalette(theme.palette());
    rttSettingsDialog->setStyleSheet(theme.stylesheet());
}

void OpenOcdDialog::resizeEvent(QResizeEvent *event)
{
    QDialog::resizeEvent(event);
    if (layoutReady) { layoutTimer.start(); }
}

void OpenOcdDialog::accept()
{
    if (!embeddedMode) { QDialog::accept(); }
}

void OpenOcdDialog::reject()
{
    if (!embeddedMode) { QDialog::reject(); }
}

void OpenOcdDialog::saveConfiguration(const QString &path) const
{
    QSaveFile file(path);
    const auto data = QJsonDocument(service->exportConfiguration()).toJson(QJsonDocument::Indented);
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
    {
        fail("无法导出 OpenOCD 配置：" + file.errorString());
    }
}

void OpenOcdDialog::loadConfiguration(const QString &path, qint64 expectedRevision)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) { fail("无法读取 OpenOCD 配置：" + file.errorString()); }
    constexpr qint64 maximumBytes = 1024 * 1024;
    if (file.size() > maximumBytes) { fail("OpenOCD 配置文件不能超过 1 MiB"); }
    const auto data = file.read(maximumBytes + 1);
    if (data.size() > maximumBytes || file.error() != QFileDevice::NoError) { fail("无法完整读取 OpenOCD 配置"); }

    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(data, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) { fail("OpenOCD 配置应为有效的 JSON 对象"); }
    service->importConfiguration(document.object(), expectedRevision);
}

QJsonObject OpenOcdDialog::exportScriptsToDirectory(const QString &directory) const
{
    return service->exportScripts(directory, action->currentData().toString());
}

void OpenOcdDialog::exportScriptsInteractive()
{
    if (!service->busy()) { commit(); }
    const auto directory = QFileDialog::getExistingDirectory(this, "选择 OpenOCD 导出脚本的目标目录");
    if (directory.isEmpty()) { return; }
    try
    {
        const auto exported = exportScriptsToDirectory(directory);
        status->setText(QString("已导出 %1 个跨平台脚本文件到：%2")
            .arg(exported["files"].toArray().size())
            .arg(QDir::toNativeSeparators(exported["output_dir"].toString())));
    }
    catch (const std::exception &exception)
    {
        status->setText(QString::fromUtf8(exception.what()));
    }
}

bool OpenOcdDialog::eventFilter(QObject *object, QEvent *event)
{
    if (object == configurationTabs && event->type() == QEvent::Resize && layoutReady && !arranging) { layoutTimer.start(); }
    return QDialog::eventFilter(object, event);
}

void OpenOcdDialog::arrangeContent()
{
    if (!layoutReady || arranging) { return; }
    const QScopedValueRollback<bool> guard(arranging, true);
    // Keep file operations available on smaller windows without squeezing the mode tabs.
    workspaceTabs->cornerWidget(Qt::TopLeftCorner)->setVisible(width() >= 740);
    auto fileBar = workspaceTabs->cornerWidget(Qt::TopRightCorner);
    if (fileBar)
    {
        const bool small = width() < 740;
        for (auto button : fileBar->findChildren<QPushButton *>())
        {
            button->setText(small ? button->property("compactText").toString() : button->toolTip());
        }
    }
    const bool nextCompact = width() < 1000 || height() < 640;
    if (nextCompact != compact)
    {
        if (nextCompact)
        {
            configurationSizes = split->sizes();
            configurationTabs->setMinimumWidth(0);
            output->setMinimumWidth(0);
            compactTabs->addTab(configurationTabs, "配置");
            compactTabs->addTab(output, "运行输出");
            const auto state = service->state(0, 1);
            const bool flashBusy = state["running"].toBool() && state["operation"] != "rtt";
            compactTabs->setCurrentWidget(flashBusy ? output : static_cast<QWidget *>(configurationTabs));
            content->setCurrentWidget(compactTabs);
        }
        else
        {
            while (compactTabs->count() > 0) { compactTabs->removeTab(0); }
            configurationTabs->setMinimumWidth(360);
            output->setMinimumWidth(300);
            split->addWidget(configurationTabs);
            split->addWidget(output);
            content->setCurrentWidget(split);
            // Removing a tab explicitly hides its page. Reparenting it into a
            // splitter preserves that state, so show both after the transfer.
            configurationTabs->show();
            output->show();
            split->setSizes(configurationSizes.isEmpty() ? QList<int> {520, 480} : configurationSizes);
        }
        compact = nextCompact;
    }
    // Give firmware paths the full column when both groups fit vertically.
    const bool stackGroups = configurationTabs->width() < 680
        || (configurationTabs->width() < 860 && configurationTabs->height() >= 620);
    const auto direction = stackGroups ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight;
    columns->setDirection(direction);
    advancedColumns->setDirection(direction);

}

void OpenOcdDialog::load()
{
    if (syncing) { return; }
    syncing = true;
    const auto config = service->configuration();
    rttSettings->load(config);
    executable->setText(config["executable"].toString());
    scripts->setText(config["scripts_dir"].toString());
    selectValue(mode, config["mode"]);
    board->setEditText(config["board"].toString());
    adapter->setEditText(config["interface"].toString());
    target->setEditText(config["target"].toString());
    selectValue(transport, config["transport"]);
    selectValue(strategy, config["strategy"]);
    selectValue(startup, config["startup"]);
    const auto resetVal = config["reset_config"].toString();
    selectValue(resetConfig, resetVal == "srst_nogate" ? QJsonValue("connect_assert_srst") : QJsonValue(resetVal));
    selectValue(action, config["action"]);
    speed->setValue(config["speed_khz"].toInt());
    timeout->setValue(config["timeout_ms"].toInt() / 1000);
    gdbPort->setValue(config["gdb_port"].toInt());
    telnetPort->setValue(config["telnet_port"].toInt());
    tclPort->setValue(config["tcl_port"].toInt());
    adapterSerial->setText(config["adapter_serial"].toString());
    rangeAddress->setText(config["range_address"].toString());
    rangeLength->setText(config["range_length"].toString());
    readOutput->setText(config["read_output"].toString());
    customScript->setText(config["custom_script"].toString());
    beforeTarget->setPlainText(arrayToLines(config["before_target"].toArray()));
    customCommands->setPlainText(arrayToLines(config["custom_commands"].toArray()));
    verify->setChecked(config["verify"].toBool());
    resetRun->setChecked(config["reset_run"].toBool());
    autoResetFallback->setChecked(config["auto_reset_fallback"].toBool());
    images->setRowCount(0);
    for (const auto &value : config["images"].toArray())
    {
        const auto image = value.toObject();
        const int row = images->rowCount();
        images->insertRow(row);
        images->setItem(row, 0, new QTableWidgetItem(image["path"].toString()));
        images->setItem(row, 1, new QTableWidgetItem(image["address"].toString()));
    }
    syncing = false;
    refreshCatalog();
    refreshState();
    refreshPlan();
}

bool OpenOcdDialog::commit()
{
    if (syncing || service->busy()) { return false; }
    QJsonArray files;
    for (int row = 0; row < images->rowCount(); ++row)
    {
        files.append(QJsonObject {{"path", images->item(row, 0) ? images->item(row, 0)->text() : ""},
            {"address", images->item(row, 1) ? images->item(row, 1)->text() : ""}});
    }
    QJsonObject config {
        {"executable", executable->text()}, {"scripts_dir", scripts->text()}, {"mode", mode->currentData().toString()},
        {"board", board->currentText()}, {"interface", adapter->currentText()}, {"target", target->currentText()},
        {"transport", transport->currentData().toString()}, {"strategy", strategy->currentData().toString()}, {"startup", startup->currentData().toString()},
        {"reset_config", resetConfig->currentData().toString()}, {"action", action->currentData().toString()},
        {"speed_khz", speed->value()}, {"timeout_ms", timeout->value() * 1000},
        {"gdb_port", gdbPort->value()}, {"telnet_port", telnetPort->value()}, {"tcl_port", tclPort->value()},
        {"adapter_serial", adapterSerial->text()},
        {"range_address", rangeAddress->text()}, {"range_length", rangeLength->text()}, {"read_output", readOutput->text()},
        {"custom_script", customScript->text()},
        {"before_target", linesToArray(beforeTarget->toPlainText())},
        {"custom_commands", linesToArray(customCommands->toPlainText())},
        {"verify", verify->isChecked()}, {"reset_run", resetRun->isChecked()},
        {"auto_reset_fallback", autoResetFallback->isChecked()}, {"images", files}
    };
    const auto rtt = rttSettings->configuration();
    for (auto field = rtt.begin(); field != rtt.end(); ++field) { config[field.key()] = *field; }
    syncing = true;
    try { service->configure(config, service->revision()); }
    catch (const std::exception &exception)
    {
        syncing = false;
        status->setText(QString::fromUtf8(exception.what()));
        return false;
    }
    syncing = false;
    refreshState();
    refreshPlan();
    return true;
}

void OpenOcdDialog::refreshCatalog()
{
    const QScopedValueRollback<bool> guard(syncing, true);
    const auto catalog = service->catalog();
    const auto fill = [&](Combo *combo, const QString &key)
    {
        combo->hidePopup();
        const auto selected = combo->currentText();
        combo->clear();
        combo->addItem("");
        for (const auto &value : catalog[key].toArray()) { combo->addItem(value.toString()); }
        combo->setEditText(selected);
    };
    fill(board, "boards");
    fill(adapter, "interfaces");
    fill(target, "targets");
    const auto catalogError = catalog["error"].toString();
    catalogHint->setText(catalogError.isEmpty()
        ? QString("%1 个开发板 · %2 个调试器 · %3 个芯片配置%4 · 下拉框内可搜索")
            .arg(catalog["boards"].toArray().size()).arg(catalog["interfaces"].toArray().size()).arg(catalog["targets"].toArray().size())
            .arg(catalog["truncated"].toBool() ? "（列表已截断，可填写完整路径）" : "")
        : catalogError);
    if (!catalogError.isEmpty() && !service->busy() && workspaceTabs->currentWidget() == flashPage
        && service->configuration()["rtt_mode"] != "external")
    {
        configurationTabs->setCurrentIndex(2);
    }
}

void OpenOcdDialog::resizeFirmwareTable()
{
    const int visibleFiles = qBound(1, images->rowCount(), 6);
    const auto header = images->horizontalHeader();
    const int fileHeight = qMax(header->height(), header->sizeHint().height())
        + visibleFiles * images->verticalHeader()->defaultSectionSize() + 4;
    images->setFixedHeight(fileHeight);
}

void OpenOcdDialog::refreshScriptPreview()
{
    const auto selectedName = scriptFileChoice->currentText();
    try
    {
        const auto bundle = service->previewScripts(action->currentData().toString());
        cachedScriptFiles = bundle["files"].toArray();
        const QSignalBlocker blocker(scriptFileChoice);
        scriptFileChoice->clear();
        int restoreIndex = 0;
        for (int i = 0; i < cachedScriptFiles.size(); ++i)
        {
            const auto name = cachedScriptFiles[i].toObject()["name"].toString();
            scriptFileChoice->addItem(name);
            if (name == selectedName) { restoreIndex = i; }
        }
        if (scriptFileChoice->count() > 0)
        {
            scriptFileChoice->setCurrentIndex(restoreIndex);
            scriptPreview->setPlainText(cachedScriptFiles[restoreIndex].toObject()["content"].toString());
        }
    }
    catch (const std::exception &exception)
    {
        cachedScriptFiles = {};
        const QSignalBlocker blocker(scriptFileChoice);
        scriptFileChoice->clear();
        scriptPreview->setPlainText("完善目标与硬件配置后将在这里预览可导出的 7 个跨平台脚本文件。\n\n"
            + QString::fromUtf8(exception.what()));
    }
}

void OpenOcdDialog::refreshPlan()
{
    resizeFirmwareTable();
    const bool boardMode = mode->currentData() == "board";
    deviceForm->setRowVisible(board, boardMode);
    deviceForm->setRowVisible(adapter, !boardMode);
    deviceForm->setRowVisible(target, !boardMode);
    deviceForm->setRowVisible(transport, !boardMode);
    const auto selectedAction = action->currentData().toString().isEmpty()
        ? QStringLiteral("flash") : action->currentData().toString();
    firmwarePanel->setVisible(selectedAction == "flash" || selectedAction == "verify");
    verifyRowWidget->setVisible(selectedAction == "flash");
    rangePanel->setVisible(selectedAction == "erase" || selectedAction == "read");
    rangeForm->setRowVisible(2, selectedAction == "read");
    serverPanel->setVisible(selectedAction == "server");
    customPanel->setVisible(selectedAction == "custom");
    const QMap<QString, QString> simpleHints {
        {"probe", "探测当前连接的目标核心（targets）与 Flash 信息（flash banks），不写入闪存。"},
        {"reset", "连接目标并执行 reset run 使固件重新运行。"},
        {"halt", "连接目标并暂停 CPU 执行（halt），便于排查状态。"},
        {"resume", "连接目标并恢复 CPU 运行（resume）。"}
    };
    actionHint->setText(simpleHints.value(selectedAction));
    actionHint->setVisible(simpleHints.contains(selectedAction));
    flash->setText(actionButtonTitle(selectedAction));
    autoResetFallback->setEnabled(resetConfig->currentData() == "board");

    const bool esp = strategy->currentData() == "esp";
    startup->setEnabled(!esp);
    flowHint->setText(esp
        ? "使用匹配的 Espressif OpenOCD。program_esp 负责初始化；ESP32 使用 JTAG，不支持 SWD。分段地址请按工程填写。"
        : startup->currentData() == "default"
            ? "program 已包含 init → reset init。reset init 会执行板级初始化钩子；无需重复添加。"
            : startup->currentData() == "reset_init" ? "先初始化，复位暂停并执行板级钩子，再擦写固件。"
            : startup->currentData() == "reset_halt" ? "先初始化，复位后暂停，再擦写固件；不会执行 reset-init 钩子。"
            : "先初始化并暂停，不执行复位。仅适用于已经完成所需板级初始化的目标。");
    const bool showingRtt = workspaceTabs->currentWidget() == rttPage;
    auto previewText = showingRtt ? rttPlan : plan;
    try
    {
        const auto preview = service->preview(showingRtt ? "rtt" : selectedAction);
        const auto program = preview["executable"].toString();
        QString script;
        const auto ranges = preview["binary_ranges"].toArray();
        for (qsizetype index = 0; index < ranges.size(); ++index)
        {
            const auto range = ranges[index].toObject();
            script += QString("# BIN %1   %2 – %3（含末地址，%4 字节）\n")
                .arg(index + 1).arg(range["start"].toString(), range["end"].toString()).arg(range["bytes"].toInteger());
        }
        script += preview["script"].toString();
        previewText->setPlainText(program.isEmpty() ? script : program + "\n\n" + script);
    }
    catch (const std::exception &exception)
    {
        previewText->setPlainText("完善配置后将在这里显示执行步骤。\n\n" + QString::fromUtf8(exception.what()));
    }
    if (!showingRtt) { refreshScriptPreview(); }
}

void OpenOcdDialog::refreshState()
{
    auto state = service->state(logCursor, 200);
    const auto job = state["job_id"].toString();
    const auto operation = state["operation"].toString();
    const bool isRtt = operation == "rtt";
    auto jobLogs = isRtt ? rttLogs : logs;
    if (displayedJob != job)
    {
        displayedJob = job;
        jobLogs->clear();
        if (isRtt)
        {
            workspaceTabs->setCurrentWidget(rttPage);
            rttResultTabs->setCurrentWidget(rttConsole);
        }
        else
        {
            workspaceTabs->setCurrentWidget(flashPage);
            resultTabs->setCurrentWidget(logs);
            if (compact) { compactTabs->setCurrentWidget(output); }
        }
        logCursor = 0;
        state = service->state(logCursor, 200);
    }
    auto scroll = jobLogs->verticalScrollBar();
    const bool follow = scroll->value() >= scroll->maximum() - 2;
    auto cursor = jobLogs->textCursor();
    cursor.movePosition(QTextCursor::End);
    if (state["gap"].toBool() && logCursor > 0) { cursor.insertText("\n… 较早日志已超出保留范围 …\n"); }
    for (const auto &value : state["records"].toArray()) { cursor.insertText(value.toObject()["text"].toString()); }
    logCursor = state["next_cursor"].toInteger();
    if (follow) { scroll->setValue(scroll->maximum()); }
    const bool busy = state["running"].toBool();
    const bool stoppable = busy && state["status"] == "running";
    for (auto editor : configurationEditors) { editor->setEnabled(!busy); }
    for (auto edit : {executable, scripts, adapterSerial, rangeAddress, rangeLength, readOutput, customScript}) { edit->setReadOnly(busy); }
    beforeTarget->setReadOnly(busy);
    customCommands->setReadOnly(busy);
    rttSettings->setEnabled(!busy);
    version->setEnabled(!busy);
    connectTarget->setEnabled(!busy);
    flash->setEnabled(!busy);
    flash->setToolTip(busy && isRtt ? "停止 RTT 后可以执行其他操作" : QString());
    cancelJob->setVisible(busy && !isRtt);
    cancelJob->setEnabled(stoppable && !isRtt);
    rttAction->setEnabled(!busy || (isRtt && stoppable));
    rttAction->setText(busy && isRtt ? (stoppable ? "停止 RTT" : "正在停止 RTT…") : "启动 RTT");
    const auto rtt = state["rtt"].toObject();
    const auto rttPhase = rtt["status"].toString();
    const auto jobStatus = state["status"].toString();
    const auto received = rtt["received_bytes"].toInteger();
    progress->setVisible(busy && !(isRtt && rttPhase == "connected") && !state["server_ready"].toBool());
    if (rttWasActive && isRtt && !busy && received == 0 && (jobStatus == "failed" || jobStatus == "timed_out")
        && workspaceTabs->currentWidget() == rttPage && rttResultTabs->currentWidget() == rttConsole)
    {
        rttResultTabs->setCurrentWidget(rttLogs);
    }
    rttWasActive = busy && isRtt;
    if (busy && !clock.isActive()) { clock.start(); }
    if (!busy) { clock.stop(); }
    const QMap<QString, QString> titles {{"idle", "尚未启动"}, {"running", "正在执行"}, {"succeeded", "执行完成"},
        {"failed", "执行失败"}, {"cancelled", "已取消"}, {"cancelling", "正在结束进程"}, {"timed_out", "运行超时"}};
    QString text = titles.value(jobStatus);
    if (stoppable && isRtt)
    {
        if (rttPhase == "connected") { text = rtt["connection_bytes"].toInteger() ? "RTT 正在接收" : "RTT 已连接，等待固件输出"; }
        else if (rttPhase == "connecting" || rttPhase == "reconnecting")
        {
            text = (rttPhase == "reconnecting" ? "正在重连 RTT " : "正在连接 RTT ")
                + QString("%1:%2").arg(rtt["host"].toString()).arg(rtt["port"].toInt());
            const int attempts = rtt["connect_attempts"].toInt();
            if (attempts > 1) { text += QString(" · 第 %1 次尝试").arg(attempts); }
        }
        else { text = "正在启动 OpenOCD 并查找 RTT 控制块"; }
        const auto config = service->configuration();
        if (rttPhase == "connected" && config["rtt_mode"] == "managed" && config["rtt_gdb_port"].toInt() > 0)
        {
            text += QString(" · GDB 127.0.0.1:%1").arg(config["rtt_gdb_port"].toInt());
        }
    }
    else if (stoppable && operation == "flash") { text = "正在烧录"; }
    else if (stoppable && operation == "verify") { text = "正在校验固件"; }
    else if (stoppable && operation == "erase") { text = "正在擦除区域"; }
    else if (stoppable && operation == "read") { text = "正在回读内存 / Flash"; }
    else if (stoppable && operation == "probe") { text = "正在探测目标"; }
    else if (stoppable && operation == "reset") { text = "正在复位目标"; }
    else if (stoppable && operation == "halt") { text = "正在暂停目标"; }
    else if (stoppable && operation == "resume") { text = "正在恢复运行"; }
    else if (stoppable && operation == "custom") { text = "正在执行自定义 Tcl"; }
    else if (stoppable && operation == "server")
    {
        const auto config = service->configuration();
        text = state["server_ready"].toBool()
            ? QString("调试服务运行中 · GDB %1 · Telnet %2 · Tcl %3")
                .arg(config["gdb_port"].toInt())
                .arg(config["telnet_port"].toInt())
                .arg(config["tcl_port"].toInt())
            : "正在启动 OpenOCD 调试服务";
    }
    else if (stoppable && operation == "connect") { text = "正在检查连接"; }
    else if (stoppable && operation == "version") { text = "正在检查版本"; }
    if (!job.isEmpty()) { text += QString(" · %1 s").arg(state["elapsed_ms"].toInteger() / 1000.0, 0, 'f', 1); }
    if (!state["error"].toString().isEmpty()) { text += " · " + state["error"].toString(); }
    status->setText(text);
    if (state["has_more"].toBool()) { QTimer::singleShot(0, this, &OpenOcdDialog::refreshState); }
}

void OpenOcdDialog::run(const QString &operation)
{
    try { service->start(operation, service->revision()); }
    catch (const std::exception &exception) { status->setText(QString::fromUtf8(exception.what())); }
}

void OpenOcdDialog::cancelRun(const QString &jobId)
{
    try { service->cancel(jobId); }
    catch (const std::exception &exception) { status->setText(QString::fromUtf8(exception.what())); }
}
}
