// SPDX-License-Identifier: Apache-2.0
#include "window.h"
#include "start_page.h"
#include "json_tools.h"
#include "file_transfer_dialog.h"
#include "update_dialog.h"
#include "ssh_dialogs.h"
#include <QtTest>

class DialogResizeTests : public QObject
{
    Q_OBJECT
private:
    void capture(QWidget *widget, const QString &name)
    {
        const auto directory = qEnvironmentVariable("SW_DIALOG_CAPTURE_DIR");
        if (directory.isEmpty()) { return; }
        QDir().mkpath(directory);
        QVERIFY(widget->grab().save(directory + "/" + name + ".png"));
    }

    void compact(QDialog *dialog, const QSize &size, QWidget *action)
    {
        dialog->show();
        dialog->resize(size);
        QTRY_COMPARE_WITH_TIMEOUT(dialog->size(), size, 1000);
        if (action)
        {
            QVERIFY(action->isVisible());
            const QRect bounds(action->mapTo(dialog, QPoint()), action->size());
            QVERIFY2(dialog->rect().contains(bounds), qPrintable(dialog->windowTitle()));
        }
        auto scroll = dialog->findChild<QScrollArea *>("dialogContentScroll");
        QVERIFY(scroll);
        QCOMPARE(scroll->widget()->parentWidget(), scroll->viewport());
        auto content = dialog->findChild<QWidget *>("dialogContent");
        QVERIFY(content);
        QVERIFY(content->height() >= scroll->viewport()->height());
    }

    void reach(QDialog *dialog, QWidget *field)
    {
        auto scroll = dialog->findChild<QScrollArea *>("dialogContentScroll");
        QVERIFY(scroll && field);
        for (auto parent = field->parentWidget(); parent && parent != dialog; parent = parent->parentWidget())
        {
            if (auto enclosing = qobject_cast<QScrollArea *>(parent))
            {
                scroll = enclosing;
                break;
            }
        }
        const auto visible = [&]
        {
            const auto center = field->mapTo(scroll->widget(), field->rect().center());
            scroll->ensureVisible(center.x(), center.y(), field->width() / 2 + 1, field->height() / 2 + 1);
            const QRect bounds(field->mapTo(scroll->viewport(), QPoint()), field->size());
            return scroll->viewport()->rect().contains(bounds);
        };
        QTRY_VERIFY_WITH_TIMEOUT(visible(), 1000);
    }

private slots:
    void initTestCase()
    {
        QApplication::setStyle("Fusion");
        QApplication::setFont(sw::Theme::interfaceFont());
    }

    void startPageNavigationAndDraft()
    {
        QTemporaryDir directory;
        sw::Engine engine;
        sw::McpServer mcp(&engine);
        sw::Window window(&engine, &mcp, directory.filePath("start.json"));
        window.resize(1320, 840);
        window.show();
        sw::showStartPage(&window);
        auto start = window.findChild<QWidget *>("startPage");
        auto kind = window.findChild<QComboBox *>("startKind");
        auto host = window.findChild<QLineEdit *>("startHost");
        auto go = window.findChild<QPushButton *>("startConnect");
        QVERIFY(start && kind && host && go);
        QTRY_VERIFY(start->isVisible() && !window.workspace->isVisible());
        QVERIFY(window.rail->width() > 200);
        window.showAiActivity({{"tool", "get_status"}, {"status", "ok"}});
        QVERIFY(window.aiToast->isVisible());
        kind->setCurrentIndex(4);
        host->setText("example.invalid");
        go->click();
        QVERIFY(window.workspace->isVisible() && !start->isVisible());
        QCOMPARE(window.protocol->currentIndex(), 4);
        QCOMPARE(window.sshTarget->currentText(), QString("example.invalid"));
        QVERIFY(engine.channels.isEmpty());
        sw::showStartPage(&window);
        window.resize(480, 640);
        auto collapse = window.findChild<sw::IconButton *>("navCollapse");
        QVERIFY(collapse);
        collapse->click();
        QTRY_VERIFY(window.rail->isHidden());
        collapse->click();
        QVERIFY(!window.rail->isHidden());
        auto open = window.findChild<sw::IconButton *>("rail_openocd");
        QVERIFY(open);
        open->click();
        QTRY_VERIFY(!start->isVisible() && window.active->isInstrument());
        QCOMPARE(window.active->instrument->kind, QString("openocd"));
        QVERIFY(engine.channels.isEmpty());
        window.close();
    }

    void startPortPopupTracksDevices()
    {
        QTemporaryDir directory;
        sw::Engine engine;
        sw::McpServer mcp(&engine);
        sw::Window window(&engine, &mcp, directory.filePath("ports.json"));
        QJsonArray available;
        window.portProvider = [&available] { return available; };
        window.refreshPorts();
        window.portTimer.setInterval(80);
        window.resize(1260, 800);
        window.show();
        sw::showStartPage(&window);
        auto port = window.findChild<QComboBox *>("startPort");
        auto baud = window.findChild<QComboBox *>("startBaud");
        QVERIFY(port && baud);
        QVERIFY(!window.findChild<QWidget *>("navSessions"));
        QVERIFY(!window.findChild<QWidget *>("startOptions"));
        QVERIFY(!window.findChild<QWidget *>("startShortcut"));
        QTest::qWait(200);
        QCOMPARE(port->geometry().center().y(), baud->geometry().center().y());
        QTest::mouseClick(port, Qt::LeftButton);
        QTRY_VERIFY(port->view()->isVisible());
        QCOMPARE(port->currentIndex(), -1);
        QVERIFY(!port->model()->index(0, 0).flags().testFlag(Qt::ItemIsEnabled));
        QTest::qWait(180);
        capture(port->view()->window(), "empty-ports");
        available = {QJsonObject {{"port", "COM42"}}, QJsonObject {{"port", "COM44"}}};
        QTRY_COMPARE(port->count(), 2);
        QVERIFY(port->view()->isVisible());
        QTest::qWait(200);
        auto row = port->model()->index(0, 0);
        QVERIFY(row.flags().testFlag(Qt::ItemIsEnabled));
        const auto position = port->view()->visualRect(row).center();
        QVERIFY(port->view()->viewport()->rect().contains(position));
        QTest::mouseMove(port->view()->viewport(), position);
        QTest::qWait(250);
        capture(port->view()->window(), "available-ports");
        QTest::mouseClick(port->view()->viewport(), Qt::LeftButton, {}, position);
        QTRY_COMPARE_WITH_TIMEOUT(port->currentText(), QString("COM42"), 1500);
        baud->setFocus();
        QTest::qWait(200);
        capture(&window, "start-baud-focus");
        available.removeFirst();
        QTRY_COMPARE(port->currentIndex(), -1);
        QCOMPARE(port->itemText(0), QString("COM44"));
        QTest::mouseClick(port, Qt::LeftButton, {}, QPoint(port->width() - 14, port->height() / 2));
        QTRY_VERIFY(port->view()->isVisible());
        port->hidePopup();
        QVERIFY(engine.channels.isEmpty());
    }

    void independentNavigationAndParameters()
    {
        QTemporaryDir directory;
        sw::Engine engine;
        sw::McpServer mcp(&engine);
        sw::Window window(&engine, &mcp, directory.filePath("navigation.json"));
        window.resize(1320, 840);
        window.show();
        auto nav = window.findChild<sw::IconButton *>("workspaceNavigation");
        auto close = window.findChild<sw::IconButton *>("closeParameters");
        auto panel = window.findChild<QScrollArea *>("parameterScroll");
        auto receive = window.findChild<sw::IconButton *>("rail_receive");
        QVERIFY(nav && close && panel && receive);
        QTRY_VERIFY(window.rail->width() > 200 && panel->isHidden());
        window.parameterToggle->click();
        QTRY_VERIFY(panel->isVisible() && window.rail->width() > 200);
        QTRY_COMPARE(panel->geometry().right(), window.centralWidget()->width() - 1);
        QVERIFY(window.workspace->geometry().right() < panel->x());
        QTest::qWait(120);
        capture(&window, "receive-parameters");
        nav->click();
        QTRY_COMPARE(window.rail->width(), 54);
        QVERIFY(panel->isVisible());
        window.resize(480, 640);
        QTRY_VERIFY(window.rail->isHidden() && nav->isVisible());
        QVERIFY(panel->isVisible());
        nav->click();
        QTRY_VERIFY(window.rail->isVisible() && panel->isVisible());
        QTRY_COMPARE(panel->geometry().right(), window.centralWidget()->width() - 1);
        QVERIFY(window.workspace->geometry().intersects(panel->geometry()));
        QTest::qWait(120);
        capture(&window, "receive-overlay");
        auto shade = window.findChild<QWidget *>("parameterShade");
        QVERIFY(shade && shade->isVisible());
        QVERIFY(!shade->mask().contains(nav->mapToGlobal(nav->rect().center()) - shade->mapToGlobal(QPoint())));
        QTest::mouseClick(shade, Qt::LeftButton);
        QTRY_VERIFY(panel->isHidden() && shade->isHidden());
        window.parameterToggle->click();
        QTRY_COMPARE(window.parameterMotion.state(), QAbstractAnimation::Stopped);
        panel->verticalScrollBar()->setValue(panel->verticalScrollBar()->maximum());
        window.resizeParameters(700);
        QTRY_VERIFY(panel->x() > nav->mapTo(window.centralWidget(), nav->rect().topRight()).x());
        QVERIFY(panel->rect().contains(close->mapTo(panel, close->rect().center())));
        QTest::mouseClick(close, Qt::LeftButton);
        QTRY_VERIFY(panel->isHidden());
        QTest::mouseClick(window.parameterToggle, Qt::LeftButton);
        QVERIFY(panel->isVisible());
        window.activate(window.tabs->currentIndex());
        QVERIFY(panel->isVisible());
        nav->click();
        sw::showStartPage(&window);
        QVERIFY(window.rail->isHidden() && panel->isHidden());
        window.resize(1320, 840);
        QTRY_VERIFY(window.rail->isVisible() && window.rail->width() == 54);
        receive->click();
        QVERIFY(window.workspace->isVisible() && panel->isHidden());
        QCOMPARE(window.rail->width(), 54);
        nav->click();
        QTRY_VERIFY(window.rail->width() == 232 && panel->isHidden());
    }

    void panelMotionReversesAndSettles()
    {
        QTemporaryDir directory;
        sw::Engine engine;
        sw::McpServer mcp(&engine);
        sw::Window window(&engine, &mcp, directory.filePath("motion.json"));
        window.resize(1320, 840);
        window.show();
        QTest::qWait(100);
        const bool effects = QApplication::isEffectEnabled(Qt::UI_General);
        auto restore = qScopeGuard([effects] { QApplication::setEffectEnabled(Qt::UI_General, effects); });
        QApplication::setEffectEnabled(Qt::UI_General, true);
        auto panel = window.findChild<QScrollArea *>("parameterScroll");
        QVERIFY(panel);
        window.toggleNavigation();
        window.navigationMotion.setCurrentTime(95);
        const int halfway = window.rail->width();
        QVERIFY(halfway > 54 && halfway < 232);
        window.toggleNavigation();
        QCOMPARE(window.rail->width(), halfway);
        QTRY_COMPARE(window.rail->width(), 232);

        window.parameterToggle->click();
        window.parameterMotion.setCurrentTime(95);
        const int partial = panel->x();
        QVERIFY(partial > window.centralWidget()->width() - window.parameterWidth);
        QVERIFY(partial < window.centralWidget()->width());
        QCOMPARE(panel->width(), window.parameterWidth);
        window.parameterToggle->click();
        QCOMPARE(panel->x(), partial);
        QTRY_VERIFY(panel->isHidden());
        QCOMPARE(window.centralWidget()->layout()->contentsMargins().right(), 0);

        window.parameterToggle->click();
        window.parameterMotion.setCurrentTime(70);
        sw::showStartPage(&window);
        QVERIFY(panel->isHidden());
        QCOMPARE(window.parameterMotion.state(), QAbstractAnimation::Stopped);
        QCOMPARE(window.centralWidget()->layout()->contentsMargins().right(), 0);
        QApplication::setEffectEnabled(Qt::UI_General, false);
        window.toggleNavigation();
        QCOMPARE(window.rail->width(), 54);
        QCOMPARE(window.navigationMotion.state(), QAbstractAnimation::Stopped);
    }

    void settingsAllPagesAndRestore()
    {
        QTemporaryDir directory;
        sw::Engine engine;
        sw::McpServer server(&engine);
        const auto path = directory.filePath("settings.json");
        const QSize size(440, 320);
        {
            sw::Window window(&engine, &server, path);
            window.openSettings();
            auto dialog = window.settingsDialog;
            auto pages = dialog->findChild<sw::DetachableTabs *>("settingsPages");
            auto mcpPages = dialog->findChild<sw::DetachableTabs *>("mcpPages");
            for (int page = 0; page < pages->count(); ++page)
            {
                pages->setCurrentIndex(page);
                for (int tab = 0; tab < mcpPages->count(); ++tab)
                {
                    mcpPages->setCurrentIndex(tab);
                    dialog->resize(size);
                    QTRY_COMPARE_WITH_TIMEOUT(dialog->size(), size, 1000);
                }
            }
            pages->setCurrentIndex(1);
            mcpPages->setCurrentIndex(1);
            auto scroll = dialog->findChild<QScrollArea *>("mcpScroll");
            QVERIFY(scroll);
            QVERIFY(scroll->verticalScrollBar()->maximum() > 0);
            scroll->verticalScrollBar()->setValue(scroll->verticalScrollBar()->maximum());
            capture(dialog, "settings-compact");
            auto clients = dialog->findChild<QScrollArea *>("clientsScroll");
            auto last = clients->findChild<QPushButton *>("check_kimi");
            QVERIFY(last);
            clients->ensureWidgetVisible(last, 0, 0);
            QTRY_VERIFY(clients->viewport()->rect().contains(last->mapTo(clients->viewport(), last->rect().center())));
            mcpPages->setCurrentIndex(2);
            dialog->resize(980, 760);
            QApplication::processEvents();
            const auto expandedTable = window.auditTable->size();
            dialog->resize(size);
            QApplication::processEvents();
            QTRY_VERIFY(window.auditTable->height() < expandedTable.height() - 200);
            QCOMPARE(dialog->size(), size);
            auto done = dialog->findChildren<QPushButton *>().last();
            QVERIFY(dialog->rect().contains(QRect(done->mapTo(dialog, QPoint()), done->size())));
            dialog->accept();
            window.close();
        }
        sw::Window restored(&engine, &server, path);
        restored.openSettings();
        QTRY_COMPARE(restored.settingsDialog->size(), size);
        restored.settingsDialog->reject();
        restored.close();
    }

    void curveAndAxisSettings()
    {
        sw::WavePlot plot;
        plot.setStyleSheet(sw::Theme::make(false).stylesheet());
        QTimer::singleShot(0, &plot, [&]
        {
            auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(4000, dialog, &QDialog::reject);
            auto buttons = dialog->findChild<QDialogButtonBox *>();
            compact(dialog, QSize(400, 240), buttons->button(QDialogButtonBox::Save));
            auto width = dialog->findChild<QDoubleSpinBox *>("waveCurveWidth");
            reach(dialog, width);
            width->setValue(3.5);
            capture(dialog, "curve-compact");
            dialog->accept();
        });
        plot.openCurveSettings("temperature");
        QCOMPARE(plot.curveStyle("temperature").width, 3.5);
        QTimer::singleShot(0, &plot, [&]
        {
            auto dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            QVERIFY(dialog);
            QTimer::singleShot(4000, dialog, &QDialog::reject);
            compact(dialog, QSize(480, 280), dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Save));
            auto unit = dialog->findChild<QLineEdit *>("waveYUnit");
            reach(dialog, unit);
            unit->setText("°C");
            capture(dialog, "axes-compact");
            dialog->accept();
        });
        plot.openPlotSettings();
        QCOMPARE(plot.yAxisUnit(), QString("°C"));
    }

    void fileTransferAndUpdate()
    {
        QWidget parent;
        parent.setStyleSheet(sw::Theme::make(false).stylesheet());
        sw::SerialTransfer transfer;
        sw::FileTransferDialog file(&transfer, &parent);
        file.status->setText(QString("设备返回较长的状态信息。 ").repeated(25));
        compact(&file, QSize(480, 280), file.start);
        reach(&file, file.path);
        file.direction->setCurrentIndex(1);
        file.protocol->setCurrentIndex(0);
        reach(&file, file.expectedSize);
        capture(&file, "file-transfer-compact");
        file.reject();
        sw::UpdateService service;
        sw::UpdateDialog update(&service, &parent);
        compact(&update, QSize(440, 280), update.findChild<QPushButton *>("updateAction"));
        emit service.downloadProgress(123, 1000);
        QApplication::processEvents();
        QCOMPARE(update.size(), QSize(440, 280));
        capture(&update, "update-compact");
        update.hide();
    }

    void jsonAndScriptEditors()
    {
        QTemporaryDir directory;
        sw::Engine engine;
        sw::McpServer server(&engine);
        sw::Window window(&engine, &server, directory.filePath("settings.json"));
        auto json = sw::showJsonAssistant(&window, "{\"humi\":60}");
        compact(json, QSize(560, 320), nullptr);
        auto tabs = json->findChild<QTabWidget *>("jsonAssistantTabs");
        for (int index = 0; index < tabs->count(); ++index)
        {
            tabs->setCurrentIndex(index);
            QApplication::processEvents();
            QCOMPARE(json->size(), QSize(560, 320));
        }
        capture(json, "json-compact");
        json->reject();
        auto pane = window.newConnection();
        pane->openScriptEditor();
        auto script = pane->scriptDialog;
        QVERIFY(script);
        auto save = script->findChild<QPushButton *>("primary");
        compact(script, QSize(560, 320), save);
        reach(script, script->findChild<QPushButton *>("checkScript"));
        capture(script, "script-compact");
        script->reject();
        window.close();
    }

    void sshAuthentication_data()
    {
        QTest::addColumn<bool>("confirmation");
        QTest::newRow("password") << false;
        QTest::newRow("host-key") << true;
    }

    void sshAuthentication()
    {
        QFETCH(bool, confirmation);
        QWidget parent;
        sw::SshAuthPrompt prompt;
        prompt.host = QString("device-name-").repeated(15);
        prompt.message = QString("Fingerprint and authentication prompt. ").repeated(30);
        prompt.confirmation = confirmation;
        prompt.canRemember = !confirmation;
        sw::showSshAuthPrompt(&prompt, &parent, sw::Theme::make(false));
        auto dialog = parent.findChild<QDialog *>("sshAuthenticationDialog");
        QVERIFY(dialog);
        compact(dialog, QSize(440, 260), dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Cancel));
        if (!confirmation) { reach(dialog, dialog->findChild<QLineEdit *>("sshPassword")); }
        capture(dialog, confirmation ? "ssh-host-compact" : "ssh-password-compact");
        dialog->reject();
    }

    void standardPickers()
    {
        QWidget parent;
        parent.setStyleSheet(sw::Theme::make(false).stylesheet());
        const auto check = [&](QDialog *dialog, const QString &name)
        {
            dialog->show();
            QApplication::processEvents();
            dialog->resize(dialog->minimumSizeHint().expandedTo(QSize(500, 360)));
            QTest::qWait(40);
            const auto small = dialog->size();
            QVERIFY(small.height() <= 560);
            dialog->resize(900, 640);
            QApplication::processEvents();
            dialog->resize(small);
            QTRY_COMPARE(dialog->size(), small);
            capture(dialog, name);
            dialog->reject();
        };
        QFontDialog font(&parent);
        font.setOption(QFontDialog::DontUseNativeDialog);
        check(&font, "font-picker-compact");
        QColorDialog color(Qt::red, &parent);
        color.setOption(QColorDialog::DontUseNativeDialog);
        check(&color, "color-picker-compact");
    }

    void sshCacheAndWaveHelp()
    {
        QTemporaryDir directory;
        sw::Engine engine;
        engine.sshExecutable = QCoreApplication::applicationDirPath() + "/fake_ssh.exe";
        sw::Config config;
        config.kind = "ssh";
        config.sshHost = "cache-resize-test";
        QWidget parent;
        bool checked = false;
        QTimer::singleShot(0, &parent, [&]
        {
            auto dialog = parent.findChild<QDialog *>("sshCacheDialog");
            QVERIFY(dialog);
            QTimer::singleShot(4000, dialog, &QDialog::reject);
            compact(dialog, QSize(440, 260), dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Cancel));
            reach(dialog, dialog->findChild<QCheckBox *>("sshClearFingerprints"));
            capture(dialog, "ssh-cache-compact");
            checked = true;
            dialog->reject();
        });
        sw::clearSshCache(config, &engine, &parent, sw::Theme::make(false));
        QVERIFY(checked);
        sw::McpServer server(&engine);
        sw::Window window(&engine, &server, directory.filePath("settings.json"));
        window.waveHelp();
        QDialog *help = nullptr;
        for (auto dialog : window.findChildren<QDialog *>())
        {
            if (dialog->windowTitle() == "数值报文格式") { help = dialog; }
        }
        QVERIFY(help);
        help->resize(360, 240);
        QTRY_COMPARE(help->size(), QSize(360, 240));
        QVERIFY(help->findChild<QTextBrowser *>()->verticalScrollBar()->maximum() > 0);
        capture(help, "wave-help-compact");
        help->close();
        window.close();
    }

    void sendNewlineFitsAllLabels()
    {
        QTemporaryDir directory;
        sw::Engine engine;
        sw::McpServer server(&engine);
        sw::Window window(&engine, &server, directory.filePath("settings.json"));
        window.resize(480, 640);
        window.show();
        auto combo = window.active->newline;
        auto sidebar = window.findChild<QScrollArea *>("parameterScroll");
        QVERIFY(sidebar);
        QTRY_VERIFY(sidebar->isHidden());
        QVERIFY(combo->isVisible());
        auto monitor = window.active->monitorPage;
        QVERIFY(monitor->rect().contains(QRect(combo->mapTo(monitor, QPoint()), combo->size())));
        for (int index = 0; index < combo->count(); ++index)
        {
            combo->setCurrentIndex(index);
            QStyleOptionComboBox option;
            option.initFrom(combo);
            option.frame = combo->hasFrame();
            option.currentText = combo->currentText();
            const auto textRect = combo->style()->subControlRect(QStyle::CC_ComboBox, &option,
                QStyle::SC_ComboBoxEditField, combo);
            const int textWidth = combo->fontMetrics().horizontalAdvance(option.currentText);
            QVERIFY2(textRect.width() >= textWidth, qPrintable(QString("%1: %2 px available, %3 px needed")
                .arg(option.currentText).arg(textRect.width()).arg(textWidth)));
        }
        capture(&window, "send-newline-compact");
    }

    void quickStartOpensLocalDemo()
    {
        QTemporaryDir directory;
        sw::Engine engine;
        sw::McpServer server(&engine);
        sw::Window window(&engine, &server, directory.filePath("settings.json"));
        window.show();
        auto help = window.findChild<QPushButton *>("quickStartButton");
        QVERIFY(help);
        help->click();
        auto dialog = window.findChild<QDialog *>("quickStartDialog");
        QVERIFY(dialog);
        dialog->resize(420, 320);
        auto browser = dialog->findChild<QTextBrowser *>();
        auto demo = dialog->findChild<QPushButton *>("quickStartDemo");
        QVERIFY(browser && demo);
        QTRY_VERIFY(browser->verticalScrollBar()->maximum() > 0);
        QVERIFY(dialog->rect().contains(QRect(demo->mapTo(dialog, QPoint()), demo->size())));
        capture(dialog, "quick-start-compact");
        demo->click();
        QVERIFY(window.active && window.active->instrument);
        QCOMPARE(window.active->instrument->kind, QString("waveform"));
        QCOMPARE(window.active->sourceKey, sw::Config::waveformDemo().key());
        QCOMPARE(engine.channels.size(), 1);
    }

    void dataFontDialogOpensWithEffectsVisible()
    {
        QTemporaryDir directory;
        sw::Engine engine;
        sw::McpServer server(&engine);
        sw::Window window(&engine, &server, directory.filePath("settings.json"));
        window.openSettings();
        auto choice = window.settingsDialog->findChild<QPushButton *>("dataFontChoice");
        QVERIFY(choice);
        bool checked = false;
        QTimer::singleShot(300, &window, [&]
        {
            auto dialog = window.settingsDialog->findChild<QFontDialog *>();
            if (!dialog) { dialog = qobject_cast<QFontDialog *>(QApplication::activeModalWidget()); }
            if (!dialog)
            {
                if (auto modal = QApplication::activeModalWidget()) { modal->close(); }
                return;
            }
            QVERIFY(dialog->width() >= 560);
            QVERIFY(dialog->height() >= 560);
            for (auto box : dialog->findChildren<QGroupBox *>())
            {
                if (box->findChildren<QCheckBox *>().size() >= 2)
                {
                    QVERIFY(box->isVisible());
                    QVERIFY(dialog->contentsRect().contains(box->geometry()));
                    checked = true;
                }
            }
            capture(dialog, "data-font-dialog");
            dialog->reject();
        });
        choice->click();
        QVERIFY(checked);
        window.close();
    }
};

QTEST_MAIN(DialogResizeTests)
#include "dialog_resize_tests.moc"
