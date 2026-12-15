#pragma once

#include "SyncClient.h"
#include "Merge.h" // merge::Clash - a conflict is handed on WHOLE, not flattened

#include <QDateTime>
#include <QJsonObject>
#include <QObject>

class AppData;

// ---------------------------------------------------------------------------
// SyncService — the POLICY layer of sync. SyncClient moves bytes; this class
// decides what they mean, using two pieces of local state:
//
//   - lastSyncedRevision  — the server revision this device last agreed with
//   - dirty               — has AppData changed since then?
//
// Those two feed syncplan::decide()'s truth table; everything here is the thin
// async wiring around that pure decision. Both are persisted in QSettings —
// they are DEVICE state ("where does this machine stand relative to the
// server"), not domain data, exactly the settings-vs-domain split the app
// already lives by.
//
// The dirty flag rides AppData::changed() — every mutation already announces
// itself, so sync gets change-tracking for free. One guard: while we APPLY a
// pull, changed() fires too (replaceAll announces so the UI rebuilds), and
// without the m_applying flag the pull would mark itself dirty — an infinite
// "always out of sync" loop. Classic reentrancy guard, same family as the
// PopupFocusReason check in LabelEdit.
//
// Conflicts are NEVER resolved silently: decide() says Conflict → we hold the
// server's version aside, emit conflictDetected, and wait for a human to call
// resolveUseServer() or resolveKeepMine(). Losing data is a choice someone
// makes, not something that happens.
// ---------------------------------------------------------------------------

class SyncService : public QObject
{
    Q_OBJECT
public:
    // `accountKey` namespaces this device's sync state per account, so two
    // users on one machine don't share a revision counter or dirty flag.
    // Empty → the legacy global keys (unchanged behaviour for callers that
    // don't pass one).
    SyncService(AppData* data, SyncClient* client,
                const QString& accountKey = QString(),
                QObject* parent = nullptr);

    // One button, one entry point: pull the server's revision, run the truth
    // table, act. Ignored while a sync is already in flight.
    void syncNow();

    // Auto-sync (owner request: "manual isn't user friendly"). A DEBOUNCE,
    // not a heartbeat: every AppData change restarts a one-shot timer, so
    // the sync fires `debounceMs` after the LAST change in a burst — drag
    // a block through six slots and the server hears one push, not six.
    // Everything else is unchanged: the timeout simply calls syncNow(),
    // the same entry the button uses, with the same truth table and the
    // same never-silently-resolve conflict rule. Auto means auto-WHEN,
    // never auto-WHO-WINS.
    void setAutoSync(bool enabled, int debounceMs = 5000);

    // With auto-sync a conflict can now arrive while NO dialog is open —
    // the held-conflict state must be queryable, not just signalled, so a
    // later-opened SyncDialog (and Shell's nudge) can find it.
    bool hasPendingConflict() const { return m_heldServerRevision != 0; }

    // The two conflict resolutions, called by the dialog's buttons.
    void resolveUseServer();
    // v31.2 — what the last conflict could NOT merge, for the dialog to
    // name. Empty whenever there is no pending conflict.
    // v31.2 - what the last conflict could NOT merge, handed on whole so the
    // dialog can say which SIDE each row came from. It used to be flattened
    // to a QStringList of labels here, which threw away both the collection
    // and the shape of the disagreement and left the dialog with nothing to
    // describe. Empty whenever there is no pending conflict.
    QVector<merge::Clash> pendingClashes() const { return m_clashes; }

    // "Is any row actually governed by the two buttons?" False when every
    // clash is an edit-vs-delete, where both merge plans agree - see
    // merge::decidedByPreference.
    bool hasContestedClash() const;  // replace local with the held server version
    void resolveKeepMine();  // force-push local, overwriting the server

    // v30.4.5 — "this device has unsent work", asserted from OUTSIDE.
    //
    // Normally the service notices edits itself, by watching AppData. It
    // cannot notice edits made before it existed — and an offline session has
    // no sync service at all, so a whole evening of work can be invisible to
    // the one built afterwards.
    //
    // Calling syncNow() is NOT enough, and getting that wrong is how you lose
    // data: with dirty false and the server moved, the truth table says PULL,
    // which overwrites the very changes nobody knew about. Marked dirty, the
    // same situation is a CONFLICT, which is a human decision. That is the
    // difference between silent loss and a question.
    void markDirty() { setDirty(true); }

    int  lastRevision() const { return m_lastRevision; }
    bool dirty() const        { return m_dirty; }
    // The human answer to "when did this last work?" — a timestamp, not a
    // counter (owner feedback: "revision 0" reads as developer-speak, and
    // worse, as "synced zero times"). Invalid = never on this device.
    QDateTime lastSyncTime() const { return m_lastSyncTime; }

signals:
    void statusChanged(const QString& message);  // running commentary
    void finished(bool ok, const QString& message);
    void conflictDetected(int serverRevision);

private:
    void onPullFinished(SyncClient::Outcome outcome, int revision,
                        const QJsonObject& data);
    void onPushFinished(SyncClient::Outcome outcome, int revision);
    // False when the format floor refused the document (F.6): the caller
    // must stop - no push, no base, no success.
    [[nodiscard]] bool applyServerData(const QJsonObject& data, int revision);
    // The one sentence for "the server holds a newer TickTimer's planner".
    void refuseNewerServer();
    void setDirty(bool dirty);
    void persistState() const;

    // Per-account QSettings prefixes; see the ctor. Held so save and load
    // use the SAME keys.
    QString     m_revKey;
    QString     m_dirtyKey;

    AppData*    m_data;
    SyncClient* m_client;

    void recordSuccess();
    // The sync BASE: the document both sides last agreed on. Written at
    // every success, read when a conflict needs deciding. See Merge.h for
    // why a two-way merge without it silently resurrects deletions.
    QJsonObject loadBase() const;
    void        saveBase(const QJsonObject& doc) const;     // stamp + persist lastSyncTime, one place
    void clearHeldConflict(); // held state dies WHOLE (see the .cpp story)

    int         m_lastRevision = 0;
    QDateTime   m_lastSyncTime;
    // The race guard: every AppData change bumps m_generation; a push
    // remembers WHICH generation it serialized. On completion, dirty is
    // cleared only if nothing changed mid-flight — otherwise the edit made
    // while bytes were on the wire stays dirty and pushes on the next
    // debounce, instead of being silently marked "synced" when it never
    // left the machine.
    quint64     m_generation       = 0;
    quint64     m_pushedGeneration = 0;
    QString     m_timeKey;
    bool        m_dirty        = true; // see ctor note on the first-run default
    bool        m_applying     = false;
    bool        m_busy         = false;

    QJsonObject m_heldServerData;
    // v31.2 — the two candidate documents a conflict leaves behind. Both are
    // FULLY MERGED; they differ only in which side won the handful of
    // entities that were edited on both. So "keep mine" no longer throws the
    // other device's day away — it decides the contested rows and keeps
    // every uncontested one from both sides.
    QJsonObject m_mergedPreferringMine;
    QJsonObject m_mergedPreferringServer;
    QVector<merge::Clash> m_clashes;
    QString     m_basePath;
    QJsonObject m_pushedDoc; // what a push put on the wire, to become the base      // stashed during a conflict
    int         m_heldServerRevision = 0;

    class QTimer* m_autoTimer = nullptr; // the debounce (owned, child)
    bool          m_autoSync  = false;
};
