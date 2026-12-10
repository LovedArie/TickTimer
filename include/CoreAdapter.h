#pragma once
// ---------------------------------------------------------------------------
// CoreAdapter — the ONE class that knows both sides of the contract
// (design-addendum-shells.md, SH-4, slice S4).
//
// It implements CorePort by calling AppCore. When a core class changes, this
// file's .cpp is where the change is absorbed; no shell is touched.
//
// AppCore builds its own adapter and hands it out as core.port(), so nobody
// has to remember to make one.
// ---------------------------------------------------------------------------

#include "CorePort.h"

class AppCore;

class CoreAdapter final : public CorePort
{
    Q_OBJECT

public:
    explicit CoreAdapter(AppCore& core);

    PageContext pageContext() const override;
    QString username() const override;
    QString dataFilePath() const override;
    bool    migrated() const override;
    bool    adopted() const override;
    QString recoveryMessage() const override;
    QString earlySaveError() const override;
    void    shutdown() override;
    void    backupBeforeApply() override;
    QString pomodoroTimeText() const override;
    int     pomodoroRound() const override;
    QVector<alarms::Alarm> schedule() const override;
    int  alarmHorizonHours() const override;
    void republishSchedule() override;
    void setPersonaProvider(std::function<QString()> provider) override;
    void setNowProvider(std::function<QDateTime()> provider) override;
    void enableSync(const QString& serverUrl, const QString& token) override;
    bool syncEnabled() const override;
    bool shareEnabled() const override;
    bool hasPendingConflict() const override;
    void markDirty() override;
    void syncNow() override;
    void setAutoSync(bool on) override;
    QVector<Task> tasks() const override;

private:
    AppCore& m_core;
};
