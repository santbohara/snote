/*
    SPDX-FileCopyrightText: 2001-2022 Christoph Cullmann <cullmann@kde.org>
    SPDX-FileCopyrightText: 2001 Joseph Wenninger <jowenn@kde.org>
    SPDX-FileCopyrightText: 2001 Anders Lund <anders.lund@lund.tdcadsl.dk>
    SPDX-FileCopyrightText: 2026 The sNote Authors

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "kateapp.h"

#include <KAboutData>
#include <KConfigGroup>
#include <KLocalizedString>
#include <KMessageBox>
#include <KSharedConfig>
#include <KTextEditor/MainWindow>

#ifdef WITH_DBUS
#include <KDBusService>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#endif

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QIcon>
#include <QLockFile>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QTimer>

static void addOptions(QCommandLineParser &parser)
{
    parser.addOption({{QStringLiteral("n"), QStringLiteral("new")},
                      i18n("Use an own window that asks to save and is not restored, e.g. to use sNote as editor of other programs.")});
    parser.addOption({{QStringLiteral("e"), QStringLiteral("encoding")}, i18n("Set encoding for the file to open."), i18n("encoding")});
    parser.addOption({{QStringLiteral("l"), QStringLiteral("line")}, i18n("Navigate to this line."), i18n("line")});
    parser.addOption({{QStringLiteral("c"), QStringLiteral("column")}, i18n("Navigate to this column."), i18n("column")});
    parser.addOption({{QStringLiteral("i"), QStringLiteral("stdin")}, i18n("Read the contents of stdin.")});
    parser.addOption({QStringLiteral("tempfile"), i18n("The files/URLs opened by the application will be deleted after use")});
    parser.addOption({QStringLiteral("self-test"), i18n("Starts the application in self-test mode for some basic functions checks and quits afterwards")});
    parser.addPositionalArgument(QStringLiteral("urls"), i18n("Documents to open."), i18n("[urls...]"));
}

#ifdef WITH_DBUS
/**
 * Pass our stdin to an already running sNote, only we can read it.
 * @return false if there is none
 */
static bool passStdinToRunningInstance(const QString &serviceName, const QString &encoding)
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.interface() || !bus.interface()->isServiceRegistered(serviceName).value()) {
        return false;
    }

    QString text;
    if (QFile input; input.open(stdin, QIODevice::ReadOnly)) {
        const QByteArray data = input.readAll();
        auto decoder = QStringDecoder(encoding.toUtf8().constData());
        text = decoder.isValid() ? decoder.decode(data) : QString::fromLocal8Bit(data);
        text.replace(QLatin1String("\r\n"), QLatin1String("\n"));
        text.replace(u'\r', u'\n');
    }

    const auto call = [&bus, &serviceName](const QString &method, const QVariantList &arguments) {
        auto message = QDBusMessage::createMethodCall(serviceName, QStringLiteral("/MainApplication"), QStringLiteral("org.kde.Kate.Application"), method);
        message.setArguments(arguments);
        return bus.call(message).type() != QDBusMessage::ErrorMessage;
    };
    if (!call(QStringLiteral("openInput"), {text, encoding})) {
        qWarning("The running sNote did not accept the text from stdin");
        return false;
    }
    call(QStringLiteral("activate"), {qEnvironmentVariable("XDG_ACTIVATION_TOKEN")});
    return true;
}
#endif

int main(int argc, char **argv)
{
    // shared with Kate and KWrite, needed before the application is created
    KateApp::initPreApplicationCreation(false /* never detach */);

    QApplication app(argc, argv);

    // enforce application name even if the executable is renamed
    QApplication::setApplicationName(QStringLiteral("snote"));
    KLocalizedString::setApplicationDomain(QByteArrayLiteral("kate"));

    KAboutData aboutData(QStringLiteral("snote"),
                         QStringLiteral("sNote"),
                         QStringLiteral(SNOTE_VERSION),
                         i18n("Text editor that keeps your unsaved text"),
                         KAboutLicense::GPL_V2,
                         i18n("(c) 2000-2024 The Kate Authors, 2026 The sNote Authors"),
                         i18n("Based on KWrite %1 by the Kate Authors.", QStringLiteral(KATE_VERSION)),
                         QString());

    // together with the application name: local.snote, must match the desktop file
    aboutData.setOrganizationDomain(QByteArrayLiteral("local"));
    aboutData.setDesktopFileName(QStringLiteral("local.snote"));
    KateApp::initPostApplicationCreation(aboutData);

    // prefer the installed icon, that has extra drawings for small sizes
    const QIcon icon = QIcon::fromTheme(QStringLiteral("snote"), QIcon(QStringLiteral(":/snote/snote.svg")));
    aboutData.setProgramLogo(icon);

    // our bugs are not the bugs of the KDE developers
    aboutData.setBugAddress(QByteArray());
    KAboutData::setApplicationData(aboutData);

#ifndef Q_OS_MACOS // skip this on macOS to have proper mime-type icon visible
    QApplication::setWindowIcon(icon);
#endif

    QCommandLineParser parser;
    aboutData.setupCommandLine(&parser);
    addOptions(parser);
    parser.process(app);

    const bool selfTest = parser.isSet(QStringLiteral("self-test"));
    if (selfTest) {
        QStandardPaths::setTestModeEnabled(true);
    }
    aboutData.processCommandLine(&parser);

    const bool standalone = selfTest || parser.isSet(QStringLiteral("new"));

#ifdef WITH_DBUS
    if (!standalone && parser.isSet(QStringLiteral("stdin"))
        && passStdinToRunningInstance(QStringLiteral("local.snote"), parser.value(QStringLiteral("encoding")))) {
        return 0;
    }

    // if sNote is already running, this passes our arguments to it and exits
    KDBusService dbusService((standalone ? KDBusService::Multiple : KDBusService::Unique) | KDBusService::NoExitOnFailure);
#endif

    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/snote");
    QDir().mkpath(dataDir);

    // Two processes with the same session would remove the unsaved text of each other.
    // DBus normally ensures that there is only one, but it might not be there.
    QLockFile sessionLock(dataDir + QStringLiteral("/session.lock"));
    sessionLock.setStaleLockTime(0);
    const bool ownsSession = !standalone && sessionLock.tryLock(100);

    if (ownsSession) {
        // Our drafts replace the swap files of the editor. After a crash a swap file would
        // turn the document read-only until the user decides what to do with it.
        KConfigGroup editorConfig(KSharedConfig::openConfig(), QStringLiteral("KTextEditor Document"));
        if (!editorConfig.hasKey("Swap File Mode")) {
            editorConfig.writeEntry("Swap File Mode", 0);
        }
    }

    KateApp kateApp(parser, KateApp::ApplicationKWrite, dataDir + QStringLiteral("/sessions"));
    if (ownsSession) {
        kateApp.enablePersistentSession();
    }
    if (!kateApp.init()) {
        return 0;
    }

    if (!standalone && !ownsSession) {
        QTimer::singleShot(0, &kateApp, [&kateApp] {
            KMessageBox::information(kateApp.activeMainWindow() ? kateApp.activeMainWindow()->window() : nullptr,
                                     i18n("Another sNote is already using your open documents. This window will ask you to save when you close it."));
        });
    }

#ifdef WITH_DBUS
    QObject::connect(&dbusService,
                     &KDBusService::activateRequested,
                     &kateApp,
                     [&kateApp](const QStringList &arguments, const QString &workingDirectory) {
                         QCommandLineParser remoteParser;
                         addOptions(remoteParser);
                         if (!arguments.isEmpty() && remoteParser.parse(arguments)) {
                             // relative paths are relative to the folder of the other process
                             const QString oldDirectory = QDir::currentPath();
                             QDir::setCurrent(workingDirectory);
                             kateApp.openArguments(remoteParser);
                             QDir::setCurrent(oldDirectory);
                         }
                         kateApp.activate(qEnvironmentVariable("XDG_ACTIVATION_TOKEN"));
                     });
#endif

    if (selfTest) {
        QTimer::singleShot(500, &app, &QCoreApplication::quit);
    }

    return QApplication::exec();
}
