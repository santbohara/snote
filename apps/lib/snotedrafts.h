/*
    SPDX-FileCopyrightText: 2026 The sNote Authors

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#pragma once

#include "kateprivate_export.h"

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>

#include <span>
#include <unordered_map>

class KConfig;
class KConfigGroup;

namespace KTextEditor
{
class Document;
}

/**
 * Keeps the unsaved text of all open documents on disk, so that sNote can be
 * closed at any time without asking and shows the same text on the next start.
 *
 * Only used if KateApp::hasPersistentSession() is true, Kate and a plain KWrite
 * use KateStashManager instead.
 *
 * One draft is one UTF-8 file with exactly the text of the document. The session
 * file refers to it from the group of the document. Rules to never lose text:
 *  - a draft file belongs to one document for its whole life, its name never
 *    depends on the tab position
 *  - drafts are replaced atomically
 *  - drafts are only removed after a session file that no longer refers to them
 *    was written to disk, never while restoring
 *  - drafts nobody refers to on startup are opened, not removed
 */
class KATE_PRIVATE_EXPORT SNoteDrafts : public QObject
{
    Q_OBJECT

public:
    explicit SNoteDrafts(QObject *parent = nullptr);

    /**
     * Folder the drafts are stored in.
     */
    static QString draftsDir();

    /**
     * Does this document have text that is only kept by a draft?
     */
    bool wantsDraft(KTextEditor::Document *doc) const;

    /**
     * Ensure the current text of the document is on disk.
     * @return false if that failed, the text is then only in memory
     */
    bool writeDraft(KTextEditor::Document *doc);

    /**
     * Write all wanted drafts and refer to them in the session config.
     * Call sessionSynced() after the config was written to disk.
     */
    void writeSession(KConfig *config, std::span<KTextEditor::Document *const> documents);

    /**
     * The config passed to writeSession() is on disk, remove what it no longer needs.
     */
    void sessionSynced();

    /**
     * Put the unsaved text back into a document that was just restored from the session.
     */
    void restoreDraft(KTextEditor::Document *doc, const KConfigGroup &config);

    /**
     * Call after all documents are restored. Opens drafts the session does not know about,
     * e.g. because the session file got lost, and starts the saving while typing.
     */
    void finishRestore();

private:
    struct Draft {
        // to notice if a new document got the address of a deleted one
        QPointer<KTextEditor::Document> doc;
        QString file;
        // text changed since the draft was written
        bool dirty = true;
        // the session file on disk refers to this draft
        bool inSession = false;
        // the file on disk changed while we were closed and the user did not decide yet
        // what to keep: checksum of the version the unsaved text is based on
        QByteArray conflictChecksum;
    };

    Draft *findDraft(KTextEditor::Document *doc);
    void watchDocument(KTextEditor::Document *doc);
    void scheduleSave();
    void saveNow();
    bool writeChangedDrafts();
    void showConflict(KTextEditor::Document *doc, bool fileMissing);
    void keepUnreadableDraft(const QString &file, KTextEditor::Document *doc);
    void showWriteError(KTextEditor::Document *doc, const QString &error);
    KTextEditor::Document *openDraftInNewDocument(const QString &file, const QString &text, const QString &message);

    std::unordered_map<KTextEditor::Document *, Draft> m_drafts;
    QTimer m_saveTimer;
    int m_saveInterval;
    // before that, nothing may be saved or removed
    bool m_restoreFinished = false;
    // more than just the text of known drafts changed since the last session save
    bool m_sessionOutdated = false;
    // show a failing disk only once until it works again
    bool m_writeErrorShown = false;
};
