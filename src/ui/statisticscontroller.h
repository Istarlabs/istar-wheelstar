// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "statistics/jobtracker.h"
#include "statistics/sessionstore.h"
#include "telemetry/telemetryreceiver.h"

#include <QFutureWatcher>
#include <QObject>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

namespace Wheelstar::Ui
{
    /// The statistics database and what the Statistics and Jobs pages show of it: the recorded drives, the jobs and
    /// the costs on the road, read in the background. `Wheelstar.statistics` in QML; the controller hands it the
    /// drives the recorder finished and the game's events.
    class StatisticsController : public QObject
    {
        Q_OBJECT
        QML_ELEMENT
        QML_UNCREATABLE("Owned by the Wheelstar singleton, as Wheelstar.statistics")

        /// The recorded drives, newest first, each as a map; read in the background by refresh().
        Q_PROPERTY(QVariantList sessions READ sessions NOTIFY changed)
        /// The jobs, latest first by the game's clock, each as a map; read with the sessions.
        Q_PROPERTY(QVariantList jobs READ jobs NOTIFY changed)
        /// The laps of the racing games, latest first, each as a map; read with the sessions.
        Q_PROPERTY(QVariantList laps READ laps NOTIFY changed)
        Q_PROPERTY(bool loading READ loading NOTIFY changed)
        /// Why the database could not be read; empty when it could.
        Q_PROPERTY(QString error READ error NOTIFY changed)

    public:
        /// Opens the database the preferences describe, and writes what could not be written last time.
        explicit StatisticsController(QObject* parent = nullptr);

        [[nodiscard]] QVariantList sessions() const;
        [[nodiscard]] QVariantList jobs() const;
        [[nodiscard]] QVariantList laps() const;
        [[nodiscard]] bool loading() const;
        [[nodiscard]] QString error() const;

        /// The database itself, for the career: the game's names, the repairs, the import of deliveries.
        [[nodiscard]] const Statistics::SessionStore& store() const;

        /// Reads the recorded drives, jobs and costs on the road from the database in the background; changed() says
        /// when they are there.
        Q_INVOKABLE void refresh();

        /// Saves a drive the recorder finished.
        void storeSession(const Statistics::SessionSummary& summary);
        /// Saves a lap of a racing game.
        void storeLap(const Statistics::LapRecord& lap);
        /// Saves the job or the cost an event of the game finishes.
        void addGameEvent(const Telemetry::Event& event);
        /// Reads the installed games' names into the database in the background, when their archives changed.
        void refreshGameNames();

    Q_SIGNALS:
        void changed();
        /// The jobs the database knows, as just read.
        void jobsRead(const QList<Statistics::JobRecord>& jobs);

    private:
        /// What the background read of the database brings back.
        struct LoadedSessions
        {
            QList<Statistics::SessionSummary> sessions;
            QList<Statistics::JobRecord> jobs;
            QList<Statistics::GameEventRecord> events;
            QList<Statistics::LapRecord> laps;
            QString error;
        };

        void onLoaded();

        Statistics::SessionStore m_store;
        Statistics::JobTracker m_jobTracker;
        QFutureWatcher<LoadedSessions> m_watcher;
        /// Reads the names of the installed games into the database when their archives changed; true when it wrote.
        QFutureWatcher<bool> m_gameNamesWatcher;
        QVariantList m_sessions;
        QVariantList m_jobs;
        QVariantList m_laps;
        QString m_error;
        /// A session was saved while the database was being read: read again when that is done.
        bool m_stale = false;
    };
} // namespace Wheelstar::Ui
