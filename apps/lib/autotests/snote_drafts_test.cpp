/*
    SPDX-FileCopyrightText: 2026 The sNote Authors

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "kateapp.h"
#include "katemainwindow.h"
#include "kateviewmanager.h"
#include "kateviewspace.h"

#include <KConfigGroup>
#include <KLocalizedString>
#include <KSharedConfig>
#include <KTextEditor/Document>
#include <KTextEditor/View>

#include <QAbstractButton>
#include <QCommandLineParser>
#include <QDialog>
#include <QDir>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

/**
 * What the user expects from sNote: whatever happens between two starts, no text is lost.
 */
class SNoteDraftsTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();
    void cleanup();

    void untitledTextIsRestoredExactly();
    void modifiedFileIsRestored();
    void emptiedFileIsRestored();
    void closingDoesNotAsk();
    void savedFilesStayOpen();
    void textIsSavedWhileTyping();
    void draftIsRemovedAfterSave();
    void typingAfterSaveIsNoConflict();
    void closingTabKeepsOtherTexts();
    void fileChangedOnDisk();
    void fileChangedOnDiskLoadFile();
    void fileRemovedFromDisk();
    void readOnlyFile();
    void lostSessionFile();
    void unreadableDraftIsKept();
    void askIfDraftCanNotBeWritten();
    void closingWindowMovesDocuments();
    void draftsArePrivate();

private:
    void start();
    // close like the user does, everything must be on disk afterwards
    void stop();
    // like a crash or power loss: nothing is written anymore
    void kill();

    KTextEditor::Document *newDocument(const QString &text);
    KTextEditor::Document *openFile(const QString &path);
    KateMainWindow *window() const
    {
        return m_app->activeKateMainWindow();
    }
    QStringList tabTexts(KateMainWindow *mainWindow = nullptr) const;
    static QStringList draftFiles();
    static QString read(const QString &path);
    static void write(const QString &path, const QByteArray &data);
    QAbstractButton *button(const QString &text) const;

    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<QCommandLineParser> m_parser;
    std::unique_ptr<KateApp> m_app;
};

void SNoteDraftsTest::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    qApp->setApplicationName(QStringLiteral("snote"));
    KLocalizedString::setApplicationDomain(QByteArrayLiteral("kate"));

    m_parser = std::make_unique<QCommandLineParser>();
    for (const auto &name : {QStringLiteral("tempfile"), QStringLiteral("line"), QStringLiteral("column"), QStringLiteral("stdin"), QStringLiteral("encoding")}) {
        m_parser->addOption(QCommandLineOption(name));
    }
    m_parser->parse({QStringLiteral("snote")});
}

void SNoteDraftsTest::init()
{
    m_dir = std::make_unique<QTemporaryDir>();
    QVERIFY(m_dir->isValid());
    KConfig::setMainConfigName(m_dir->filePath(QStringLiteral("snoterc")));
    KConfigGroup(KSharedConfig::openConfig(), QStringLiteral("KTextEditor Document")).writeEntry("Swap File Mode", 0);
    KConfigGroup(KSharedConfig::openConfig(), QStringLiteral("General")).writeEntry("Show welcome view for new window", false);

    QVERIFY(SNoteDrafts::draftsDir().contains(QLatin1String("qttest")));
    QDir(SNoteDrafts::draftsDir()).removeRecursively();
    start();
}

void SNoteDraftsTest::cleanup()
{
    m_app.reset();
}

void SNoteDraftsTest::start()
{
    m_app = std::make_unique<KateApp>(*m_parser, KateApp::ApplicationKWrite, m_dir->filePath(QStringLiteral("sessions")));
    m_app->enablePersistentSession();
    QVERIFY(m_app->init());
    QVERIFY(window());
}

void SNoteDraftsTest::stop()
{
    // fail instead of waiting forever if we get asked something
    bool asked = false;
    QTimer watchdog;
    watchdog.callOnTimeout(this, [&asked] {
        if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
            asked = true;
            dialog->reject();
        }
    });
    watchdog.start(50);
    QVERIFY(window()->queryClose_internal());
    QVERIFY(!asked);
    QVERIFY(m_app->sessionManager()->saveActiveSession(true));
    m_app.reset();
}

void SNoteDraftsTest::kill()
{
    // keep the files as they are now, whatever is written while closing did not happen
    const QStringList dirs{SNoteDrafts::draftsDir(), m_dir->filePath(QStringLiteral("sessions"))};
    QHash<QString, QHash<QString, QByteArray>> content;
    for (const auto &dir : dirs) {
        const auto files = QDir(dir).entryInfoList(QDir::Files);
        for (const auto &file : files) {
            QFile f(file.filePath());
            QVERIFY(f.open(QIODevice::ReadOnly));
            content[dir][file.fileName()] = f.readAll();
        }
    }
    m_app.reset();
    for (const auto &dir : dirs) {
        const auto files = QDir(dir).entryList(QDir::Files);
        for (const auto &file : files) {
            QFile::remove(dir + u'/' + file);
        }
        for (auto it = content[dir].cbegin(); it != content[dir].cend(); ++it) {
            write(dir + u'/' + it.key(), it.value());
        }
    }
}

KTextEditor::Document *SNoteDraftsTest::newDocument(const QString &text)
{
    auto *doc = window()->viewManager()->createView()->document();
    doc->setText(text);
    return doc;
}

KTextEditor::Document *SNoteDraftsTest::openFile(const QString &path)
{
    return window()->openUrl(QUrl::fromLocalFile(path))->document();
}

QStringList SNoteDraftsTest::tabTexts(KateMainWindow *mainWindow) const
{
    QStringList texts;
    const auto tabs = (mainWindow ? mainWindow : window())->viewManager()->activeViewSpace()->documentList();
    for (const auto &tab : tabs) {
        // sNote adds a blank document if there is nothing else
        if (tab.doc() && !(tab.doc()->isEmpty() && tab.doc()->url().isEmpty())) {
            texts << tab.doc()->text();
        }
    }
    return texts;
}

QStringList SNoteDraftsTest::draftFiles()
{
    return QDir(SNoteDrafts::draftsDir()).entryList(QDir::Files);
}

QString SNoteDraftsTest::read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QStringLiteral("<unreadable>");
}

void SNoteDraftsTest::write(const QString &path, const QByteArray &data)
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(data), data.size());
}

QAbstractButton *SNoteDraftsTest::button(const QString &text) const
{
    const auto buttons = window()->findChildren<QAbstractButton *>();
    for (auto *b : buttons) {
        if (b->isVisible() && b->text().remove(u'&') == text) {
            return b;
        }
    }
    return nullptr;
}

void SNoteDraftsTest::untitledTextIsRestoredExactly()
{
    // trailing spaces, no newline at the end, tabs, other scripts
    const QStringList texts{QStringLiteral("  spaces at the end   \n\n\tlast line without newline"),
                            QString::fromUtf8("नमस्ते दुनिया ✓ 😀\r"),
                            QStringLiteral("\n\n")};
    for (const auto &text : texts) {
        newDocument(text);
    }
    const QStringList before = tabTexts();
    QCOMPARE(before.size(), 3);
    QCOMPARE(before[0], texts[0]);

    // more than once: nothing may add up
    for (int i = 0; i < 3; ++i) {
        stop();
        start();
        QCOMPARE(tabTexts(), before);
    }
}

void SNoteDraftsTest::modifiedFileIsRestored()
{
    const QString path = m_dir->filePath(QStringLiteral("a.txt"));
    write(path, "on disk\n");
    openFile(path)->setText(QStringLiteral("changed   \nnot saved"));

    stop();
    QCOMPARE(read(path), QStringLiteral("on disk\n"));

    start();
    QCOMPARE(tabTexts(), QStringList{QStringLiteral("changed   \nnot saved")});
    auto *doc = m_app->documentManager()->findDocument(QUrl::fromLocalFile(path));
    QVERIFY(doc);
    QVERIFY(doc->isModified());
    QVERIFY(!button(QStringLiteral("Keep My Text")));
}

void SNoteDraftsTest::emptiedFileIsRestored()
{
    const QString path = m_dir->filePath(QStringLiteral("a.txt"));
    write(path, "on disk\n");
    openFile(path)->clear();
    stop();
    start();
    auto *doc = m_app->documentManager()->findDocument(QUrl::fromLocalFile(path));
    QVERIFY(doc);
    QCOMPARE(doc->text(), QString());
    QVERIFY(doc->isModified());
    QCOMPARE(read(path), QStringLiteral("on disk\n"));
}

void SNoteDraftsTest::closingDoesNotAsk()
{
    const QString path = m_dir->filePath(QStringLiteral("a.txt"));
    write(path, "on disk\n");
    openFile(path)->setText(QStringLiteral("changed"));
    newDocument(QStringLiteral("untitled"));
    // checks that no dialog is shown
    stop();
}

void SNoteDraftsTest::savedFilesStayOpen()
{
    const QString path = m_dir->filePath(QStringLiteral("a.txt"));
    write(path, "on disk\n");
    openFile(path);
    stop();
    QVERIFY(draftFiles().isEmpty());
    start();
    QCOMPARE(tabTexts(), QStringList{QStringLiteral("on disk\n")});

    // files of the temp folder that are gone are no blank tabs
    stop();
    QVERIFY(QFile::remove(path));
    start();
    QVERIFY(!m_app->documentManager()->findDocument(QUrl::fromLocalFile(path)));
}

void SNoteDraftsTest::textIsSavedWhileTyping()
{
    auto *untitled = newDocument(QStringLiteral("first"));
    QTRY_COMPARE_WITH_TIMEOUT(draftFiles().size(), 1, 5000);
    const QString file = SNoteDrafts::draftsDir() + u'/' + draftFiles().constFirst();
    QCOMPARE(read(file), QStringLiteral("first"));

    // now only the text changes
    untitled->setText(QStringLiteral("second"));
    QTRY_COMPARE_WITH_TIMEOUT(read(file), QStringLiteral("second"), 5000);

    const QString path = m_dir->filePath(QStringLiteral("a.txt"));
    write(path, "on disk\n");
    openFile(path)->setText(QStringLiteral("changed"));
    QTRY_COMPARE_WITH_TIMEOUT(draftFiles().size(), 2, 5000);

    kill();
    start();
    QStringList texts = tabTexts();
    texts.sort();
    QCOMPARE(texts, (QStringList{QStringLiteral("changed"), QStringLiteral("second")}));
    QCOMPARE(read(path), QStringLiteral("on disk\n"));
}

void SNoteDraftsTest::draftIsRemovedAfterSave()
{
    const QString path = m_dir->filePath(QStringLiteral("a.txt"));
    write(path, "on disk\n");
    auto *doc = openFile(path);
    doc->setText(QStringLiteral("changed\n"));
    QTRY_COMPARE_WITH_TIMEOUT(draftFiles().size(), 1, 5000);
    QVERIFY(doc->documentSave());
    QTRY_COMPARE_WITH_TIMEOUT(draftFiles().size(), 0, 5000);

    kill();
    start();
    QCOMPARE(tabTexts(), QStringList{QStringLiteral("changed\n")});
    QVERIFY(!button(QStringLiteral("Keep My Text")));
}

void SNoteDraftsTest::typingAfterSaveIsNoConflict()
{
    const QString path = m_dir->filePath(QStringLiteral("a.txt"));
    write(path, "on disk\n");
    auto *doc = openFile(path);
    doc->setText(QStringLiteral("one\n"));
    QTRY_COMPARE_WITH_TIMEOUT(draftFiles().size(), 1, 5000);

    // faster than the save timer
    QVERIFY(doc->documentSave());
    doc->setText(QStringLiteral("two\n"));
    QTRY_COMPARE_WITH_TIMEOUT(read(SNoteDrafts::draftsDir() + u'/' + draftFiles().value(0)), QStringLiteral("two\n"), 5000);

    kill();
    start();
    QCOMPARE(tabTexts(), QStringList{QStringLiteral("two\n")});
    QTest::qWait(200);
    QVERIFY(!button(QStringLiteral("Keep My Text")));
}

void SNoteDraftsTest::closingTabKeepsOtherTexts()
{
    auto *a = newDocument(QStringLiteral("a"));
    newDocument(QStringLiteral("b"));
    newDocument(QStringLiteral("c"));
    QTRY_COMPARE_WITH_TIMEOUT(draftFiles().size(), 3, 5000);

    // crash after the tab was closed, but before the session is saved: the others must not get mixed up
    a->setModified(false);
    QVERIFY(m_app->documentManager()->closeDocument(a));
    kill();
    start();
    QCOMPARE(tabTexts(), (QStringList{QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}));

    // and with the session saved it is gone
    a = m_app->documents().constFirst();
    QCOMPARE(a->text(), QStringLiteral("a"));
    a->setModified(false);
    QVERIFY(m_app->documentManager()->closeDocument(a));
    stop();
    QCOMPARE(draftFiles().size(), 2);
    start();
    QCOMPARE(tabTexts(), (QStringList{QStringLiteral("b"), QStringLiteral("c")}));
}

void SNoteDraftsTest::fileChangedOnDisk()
{
    const QString path = m_dir->filePath(QStringLiteral("a.txt"));
    write(path, "on disk\n");
    openFile(path)->setText(QStringLiteral("mine"));
    stop();
    write(path, "theirs\n");

    // still a conflict on the second start if the user did not decide
    for (int i = 0; i < 2; ++i) {
        start();
        QCOMPARE(tabTexts(), QStringList{QStringLiteral("mine")});
        QTRY_VERIFY(button(QStringLiteral("Keep My Text")));
        stop();
        QCOMPARE(read(path), QStringLiteral("theirs\n"));
    }

    start();
    QTRY_VERIFY(button(QStringLiteral("Keep My Text")));
    button(QStringLiteral("Keep My Text"))->click();
    stop();
    start();
    QCOMPARE(tabTexts(), QStringList{QStringLiteral("mine")});
    QTest::qWait(200);
    QVERIFY(!button(QStringLiteral("Keep My Text")));
}

void SNoteDraftsTest::fileChangedOnDiskLoadFile()
{
    const QString path = m_dir->filePath(QStringLiteral("a.txt"));
    write(path, "on disk\n");
    openFile(path)->setText(QStringLiteral("mine"));
    stop();
    write(path, "theirs\n");

    start();
    QTRY_VERIFY(button(QStringLiteral("Discard My Text and Load File")));
    button(QStringLiteral("Discard My Text and Load File"))->click();
    QTRY_COMPARE(tabTexts(), QStringList{QStringLiteral("theirs\n")});
    stop();
    QVERIFY(draftFiles().isEmpty());
}

void SNoteDraftsTest::fileRemovedFromDisk()
{
    const QString path = m_dir->filePath(QStringLiteral("a.txt"));
    write(path, "on disk\n");
    openFile(path)->setText(QStringLiteral("mine\n"));
    stop();
    QVERIFY(QFile::remove(path));

    start();
    QCOMPARE(tabTexts(), QStringList{QStringLiteral("mine\n")});
    auto *doc = m_app->documentManager()->findDocument(QUrl::fromLocalFile(path));
    QVERIFY(doc);
    QVERIFY(doc->documentSave());
    QCOMPARE(read(path), QStringLiteral("mine\n"));
}

void SNoteDraftsTest::readOnlyFile()
{
#ifdef Q_OS_UNIX
    if (geteuid() == 0) {
        QSKIP("root can write everything");
    }
#endif
    const QString path = m_dir->filePath(QStringLiteral("a.txt"));
    write(path, "on disk\n");
    openFile(path)->setText(QStringLiteral("mine"));
    stop();
    QVERIFY(QFile::setPermissions(path, QFile::ReadOwner));

    // the text must be somewhere, also after the next start
    for (int i = 0; i < 2; ++i) {
        start();
        QVERIFY(tabTexts().contains(QStringLiteral("mine")));
        stop();
    }
    QCOMPARE(read(path), QStringLiteral("on disk\n"));
}

void SNoteDraftsTest::lostSessionFile()
{
    newDocument(QStringLiteral("a"));
    newDocument(QStringLiteral("b"));
    stop();
    QVERIFY(QDir(m_dir->filePath(QStringLiteral("sessions"))).removeRecursively());

    start();
    QStringList texts = tabTexts();
    texts.sort();
    QCOMPARE(texts, (QStringList{QStringLiteral("a"), QStringLiteral("b")}));

    // and the user sees one of them, not a blank document or the welcome page
    QVERIFY(window()->viewManager()->activeView());
    QVERIFY(texts.contains(window()->viewManager()->activeView()->document()->text()));
}

void SNoteDraftsTest::unreadableDraftIsKept()
{
#ifdef Q_OS_UNIX
    if (geteuid() == 0) {
        QSKIP("root can read everything");
    }
#endif
    newDocument(QStringLiteral("a"));
    stop();
    const QString file = SNoteDrafts::draftsDir() + u'/' + draftFiles().constFirst();
    QVERIFY(QFile::setPermissions(file, QFile::Permissions()));

    start();
    stop();
    const QString kept = file + QStringLiteral(".unreadable");
    QVERIFY(QFile::setPermissions(kept, QFile::ReadOwner | QFile::WriteOwner));
    QCOMPARE(read(kept), QStringLiteral("a"));
}

void SNoteDraftsTest::askIfDraftCanNotBeWritten()
{
#ifdef Q_OS_UNIX
    if (geteuid() == 0) {
        QSKIP("root can write everything");
    }
#endif
    QVERIFY(QDir().mkpath(SNoteDrafts::draftsDir()));
    QVERIFY(QFile::setPermissions(SNoteDrafts::draftsDir(), QFile::ReadOwner | QFile::ExeOwner));
    newDocument(QStringLiteral("a"));

    bool asked = false;
    QTimer watchdog;
    watchdog.callOnTimeout(this, [&asked] {
        if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
            asked = true;
            dialog->reject();
        }
    });
    watchdog.start(50);
    const bool closes = window()->queryClose_internal();
    QVERIFY(QFile::setPermissions(SNoteDrafts::draftsDir(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    QVERIFY(asked);
    QVERIFY(!closes);

    // works again
    stop();
    start();
    QCOMPARE(tabTexts(), QStringList{QStringLiteral("a")});
}

void SNoteDraftsTest::closingWindowMovesDocuments()
{
    newDocument(QStringLiteral("first window"));
    auto *first = window();
    auto *second = first->newWindow();
    QCOMPARE(m_app->mainWindowsCount(), 2);
    second->viewManager()->createView()->document()->setText(QStringLiteral("second window"));
    QVERIFY(tabTexts(second).contains(QStringLiteral("second window")));

    delete second;
    QCOMPARE(m_app->mainWindowsCount(), 1);
    QVERIFY(tabTexts(first).contains(QStringLiteral("first window")));
    QVERIFY(tabTexts(first).contains(QStringLiteral("second window")));

    stop();
    start();
    QVERIFY(tabTexts().contains(QStringLiteral("first window")));
    QVERIFY(tabTexts().contains(QStringLiteral("second window")));
}

void SNoteDraftsTest::draftsArePrivate()
{
    newDocument(QStringLiteral("a"));
    stop();
    const auto others = QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup | QFile::ReadOther | QFile::WriteOther | QFile::ExeOther;
    QVERIFY(!(QFile::permissions(SNoteDrafts::draftsDir()) & others));
    QVERIFY(!(QFile::permissions(SNoteDrafts::draftsDir() + u'/' + draftFiles().constFirst()) & others));
}

QTEST_MAIN(SNoteDraftsTest)

#include "snote_drafts_test.moc"
