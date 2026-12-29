/*
    SPDX-FileCopyrightText: 2026 The sNote Authors

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "snotedrafts.h"

#include "kateapp.h"
#include "katedebug.h"

#include <KTextEditor/Document>
#include <KTextEditor/Message>

#include <KConfigGroup>
#include <KLocalizedString>

#include <QAction>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QUuid>

#include <algorithm>

// save that long after the first change, typing on does not delay it further
static constexpr int MinSaveInterval = 1500;
// for huge documents: spend at most 1/20 of the time with saving, but save at least once a minute
static constexpr int SaveCostFactor = 20;
static constexpr int MaxSaveInterval = 60000;

static QString draftSuffix()
{
    return QStringLiteral(".draft");
}

static QString draftFileKey()
{
    return QStringLiteral("draftFile");
}

static QString draftChecksumKey()
{
    return QStringLiteral("draftChecksum");
}

static bool writeTextFile(const QString &path, const QString &text, QString &error)
{
    // the text might be private, keep it readable for the user only
    const QString dir = QFileInfo(path).absolutePath();
    if (!QFileInfo::exists(dir)) {
        QDir().mkpath(dir);
        QFile::setPermissions(dir, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        error = file.errorString();
        return false;
    }
    file.setPermissions(QFile::ReadOwner | QFile::WriteOwner);

    const QByteArray data = text.toUtf8();
    if (file.write(data) != data.size() || !file.commit()) {
        error = file.errorString();
        return false;
    }
    return true;
}

static bool readTextFile(const QString &path, QString &text)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray data = file.readAll();
    if (file.error() != QFile::NoError) {
        return false;
    }
    text = QString::fromUtf8(data);
    return true;
}

static void postMessage(KTextEditor::Document *doc, KTextEditor::Message *message)
{
    message->setPosition(KTextEditor::Message::AboveView);
    message->setWordWrap(true);
    doc->postMessage(message);
}

SNoteDrafts::SNoteDrafts(QObject *parent)
    : QObject(parent)
    , m_saveInterval(MinSaveInterval)
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.callOnTimeout(this, &SNoteDrafts::saveNow);

    connect(KateApp::self()->documentManager(), &KateDocManager::documentCreated, this, &SNoteDrafts::watchDocument);
}

QString SNoteDrafts::draftsDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/drafts");
}

bool SNoteDrafts::wantsDraft(KTextEditor::Document *doc) const
{
    const auto *settings = KateApp::self()->stashManager();
    if (doc->url().isEmpty()) {
        return settings->stashNewUnsavedFiles && !doc->isEmpty();
    }

    // a file the user emptied is a change like any other
    return settings->stashUnsavedChanges && doc->isModified() && doc->url().isLocalFile();
}

SNoteDrafts::Draft *SNoteDrafts::findDraft(KTextEditor::Document *doc)
{
    const auto it = m_drafts.find(doc);
    return it != m_drafts.end() && it->second.doc == doc ? &it->second : nullptr;
}

bool SNoteDrafts::writeDraft(KTextEditor::Document *doc)
{
    Draft *draft = findDraft(doc);
    if (!draft) {
        const QString file = draftsDir() + u'/' + QUuid::createUuid().toString(QUuid::WithoutBraces) + draftSuffix();
        draft = &m_drafts.insert_or_assign(doc, Draft{.doc = doc, .file = file}).first->second;
    }

    if (!draft->dirty && QFile::exists(draft->file)) {
        return true;
    }

    QString error;
    if (!writeTextFile(draft->file, doc->text(), error)) {
        qCWarning(LOG_KATE, "Could not write draft %ls: %ls", qUtf16Printable(draft->file), qUtf16Printable(error));
        draft->dirty = true;
        showWriteError(doc, error);
        return false;
    }

    draft->dirty = false;
    m_writeErrorShown = false;
    return true;
}

void SNoteDrafts::writeSession(KConfig *config, std::span<KTextEditor::Document *const> documents)
{
    for (int i = 0; i < (int)documents.size(); ++i) {
        auto *doc = documents[i];
        KConfigGroup cg(config, QStringLiteral("Document %1").arg(i));

        // KTextEditor does not store the url for files inside the temp folder
        if (doc->url().isLocalFile() && !cg.hasKey("URL")) {
            cg.writeEntry("URL", doc->url().toString());
        }

        if (!wantsDraft(doc)) {
            m_drafts.erase(doc);
            cg.deleteEntry(draftFileKey());
            cg.deleteEntry(draftChecksumKey());
            continue;
        }

        // if writing failed an older draft is still better than none
        writeDraft(doc);
        const Draft *draft = findDraft(doc);
        if (!QFile::exists(draft->file)) {
            cg.deleteEntry(draftFileKey());
            cg.deleteEntry(draftChecksumKey());
            continue;
        }

        cg.writeEntry(draftFileKey(), QFileInfo(draft->file).fileName());
        if (doc->url().isEmpty()) {
            cg.deleteEntry(draftChecksumKey());
        } else {
            cg.writeEntry(draftChecksumKey(), draft->conflictChecksum.isEmpty() ? doc->checksum().toHex() : draft->conflictChecksum);
        }
    }

    // forget closed documents
    std::erase_if(m_drafts, [documents](const auto &entry) {
        return !entry.second.doc || std::find(documents.begin(), documents.end(), entry.first) == documents.end();
    });
}

void SNoteDrafts::sessionSynced()
{
    if (!m_restoreFinished) {
        return;
    }

    m_sessionOutdated = false;

    QSet<QString> used;
    for (auto &[doc, draft] : m_drafts) {
        draft.inSession = true;
        used.insert(QFileInfo(draft.file).fileName());
    }

    QDir dir(draftsDir());
    const auto files = dir.entryList({QLatin1Char('*') + draftSuffix()}, QDir::Files);
    for (const auto &file : files) {
        if (!used.contains(file)) {
            dir.remove(file);
        }
    }
}

void SNoteDrafts::restoreDraft(KTextEditor::Document *doc, const KConfigGroup &config)
{
    // only the name is stored, don't let it point out of our folder
    const QString fileName = QFileInfo(config.readEntry(draftFileKey(), QString())).fileName();
    if (fileName.isEmpty() || !fileName.endsWith(draftSuffix())) {
        return;
    }

    const QString file = draftsDir() + u'/' + fileName;
    QString text;
    if (!readTextFile(file, text)) {
        if (QFile::exists(file)) {
            keepUnreadableDraft(file, doc);
        }
        return;
    }

    const QUrl url = doc->url();
    const bool fileMissing = url.isLocalFile() && !QFileInfo::exists(url.toLocalFile());
    const QByteArray checksum = config.readEntry(draftChecksumKey(), QByteArray());
    const bool conflict = !url.isEmpty() && checksum != doc->checksum().toHex();

    // fails if the document is read-only, e.g. because the user lost the write permission
    if (!doc->setText(text)) {
        openDraftInNewDocument(file,
                               text,
                               i18n("This is your unsaved text of %1. It could not be put back into that file because the file is read-only.",
                                    url.toDisplayString(QUrl::PreferLocalFile)));
        return;
    }

    // an empty text is no change for the editor if the file is empty or gone
    if (!url.isEmpty()) {
        doc->setModified(true);
    }

    m_drafts.insert_or_assign(doc, Draft{.doc = doc, .file = file, .dirty = false, .conflictChecksum = conflict ? checksum : QByteArray()});
    if (conflict) {
        showConflict(doc, fileMissing);
    }
}

void SNoteDrafts::keepUnreadableDraft(const QString &file, KTextEditor::Document *doc)
{
    // rename it, else we would remove it with the next save
    const QString kept = file + QStringLiteral(".unreadable");
    QFile::rename(file, kept);
    qCWarning(LOG_KATE, "Could not read draft, kept as %ls", qUtf16Printable(kept));
    if (doc) {
        postMessage(doc,
                    new KTextEditor::Message(i18n("The unsaved text of this document could not be read. It was kept as %1.", kept),
                                             KTextEditor::Message::Error));
    }
}

KTextEditor::Document *SNoteDrafts::openDraftInNewDocument(const QString &file, const QString &text, const QString &message)
{
    auto *doc = KateApp::self()->documentManager()->createDoc();
    doc->setText(text);
    m_drafts.insert_or_assign(doc, Draft{.doc = doc, .file = file, .dirty = false});
    postMessage(doc, new KTextEditor::Message(message, KTextEditor::Message::Warning));
    return doc;
}

void SNoteDrafts::finishRestore()
{
    if (m_restoreFinished) {
        return;
    }

    QSet<QString> used;
    for (const auto &[doc, draft] : m_drafts) {
        used.insert(QFileInfo(draft.file).fileName());
    }

    const QDir dir(draftsDir());
    const auto files = dir.entryList({QLatin1Char('*') + draftSuffix()}, QDir::Files, QDir::Time | QDir::Reversed);
    for (const auto &fileName : files) {
        if (used.contains(fileName)) {
            continue;
        }

        QString text;
        if (!readTextFile(dir.filePath(fileName), text)) {
            keepUnreadableDraft(dir.filePath(fileName), nullptr);
        } else if (!text.isEmpty()) {
            openDraftInNewDocument(dir.filePath(fileName), text, i18n("This unsaved text was recovered after sNote was not closed properly."));
        }
    }

    m_restoreFinished = true;
}

void SNoteDrafts::watchDocument(KTextEditor::Document *doc)
{
    connect(doc, &KTextEditor::Document::textChanged, this, [this](KTextEditor::Document *changedDoc) {
        if (Draft *draft = findDraft(changedDoc)) {
            draft->dirty = true;
        }
        scheduleSave();
    });

    // saved, reloaded or undone to the saved state: the file on disk is what the next changes are based on
    connect(doc, &KTextEditor::Document::modifiedChanged, this, [this](KTextEditor::Document *changedDoc) {
        if (Draft *draft = findDraft(changedDoc); draft && !changedDoc->isModified()) {
            draft->conflictChecksum.clear();
            m_sessionOutdated = true;
        }
        scheduleSave();
    });
    connect(doc, &KTextEditor::Document::documentUrlChanged, this, [this] {
        m_sessionOutdated = true;
        scheduleSave();
    });
}

void SNoteDrafts::scheduleSave()
{
    if (m_restoreFinished && !m_saveTimer.isActive()) {
        m_saveTimer.start(m_saveInterval);
    }
}

void SNoteDrafts::saveNow()
{
    // e.g. a dialog about closing is open, try again later
    if (KateApp::self()->sessionManager()->isAutoSaveBlocked()) {
        scheduleSave();
        return;
    }

    QElapsedTimer timer;
    timer.start();

    // most of the time only text changed, no need to write the full session for that
    if (!writeChangedDrafts()) {
        KateApp::self()->sessionManager()->saveActiveSession(true, /*isAutoSave=*/true);
    }

    m_saveInterval = std::clamp<qint64>(timer.elapsed() * SaveCostFactor, MinSaveInterval, MaxSaveInterval);
}

bool SNoteDrafts::writeChangedDrafts()
{
    if (m_sessionOutdated) {
        return false;
    }

    const auto documents = KateApp::self()->documents();
    for (auto *doc : documents) {
        const Draft *draft = findDraft(doc);
        if (wantsDraft(doc) != (draft && draft->inSession)) {
            return false;
        }
    }

    bool success = true;
    for (auto *doc : documents) {
        if (const Draft *draft = findDraft(doc); draft && draft->dirty) {
            success = writeDraft(doc) && success;
        }
    }

    // e.g. disk full, keep trying
    if (!success) {
        scheduleSave();
    }
    return true;
}

void SNoteDrafts::showConflict(KTextEditor::Document *doc, bool fileMissing)
{
    auto *message = new KTextEditor::Message(fileMissing ? i18n("This file no longer exists on disk. You see your unsaved text, saving creates the file again.")
                                                         : i18n("This file was changed by another program while sNote was closed. You see your unsaved "
                                                                "text, saving replaces the version on disk."),
                                             KTextEditor::Message::Warning);

    auto *keep = new QAction(i18n("Keep My Text"), message);
    connect(keep, &QAction::triggered, this, [this, doc = QPointer(doc)] {
        if (Draft *draft = doc ? findDraft(doc) : nullptr) {
            draft->conflictChecksum.clear();
            m_sessionOutdated = true;
            scheduleSave();
        }
    });
    message->addAction(keep);

    if (!fileMissing) {
        auto *load = new QAction(i18n("Discard My Text and Load File"), message);
        connect(load, &QAction::triggered, this, [doc = QPointer(doc)] {
            if (doc) {
                // else we get asked to save it first
                doc->setModified(false);
                doc->documentReload();
            }
        });
        message->addAction(load);
    }

    postMessage(doc, message);
}

void SNoteDrafts::showWriteError(KTextEditor::Document *doc, const QString &error)
{
    if (m_writeErrorShown) {
        return;
    }
    m_writeErrorShown = true;
    postMessage(doc,
                new KTextEditor::Message(i18n("Your unsaved text could not be stored (%1). Save the file yourself before closing sNote.", error),
                                         KTextEditor::Message::Error));
}

#include "moc_snotedrafts.cpp"
