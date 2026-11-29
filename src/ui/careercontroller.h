// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "savegame/saveimport.h"
#include "statistics/sessionstore.h"

#include <QFutureWatcher>
#include <QHash>
#include <QObject>
#include <QUrl>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

#include <optional>

namespace Wheelstar::Ui
{
    /// The career and the company as the newest save game of a profile knows them, for the Career and Company pages:
    /// read in the background, its deliveries imported into the jobs, the save exported. `Wheelstar.career` in QML;
    /// the controller hands it the jobs the database knows, to tell which deliveries are new.
    class CareerController : public QObject
    {
        Q_OBJECT
        QML_ELEMENT
        QML_UNCREATABLE("Owned by the Wheelstar singleton, as Wheelstar.career")

        /// The profiles of the games with a save, newest first: {name, game, savedAt}.
        Q_PROPERTY(QVariantList profiles READ profiles NOTIFY changed)
        /// The career of the profile load() read; empty before.
        Q_PROPERTY(QVariantMap summary READ summary NOTIFY changed)
        /// The company in the same save game: {garages, drivers, trucks, trailers, bank, repairs, …}; empty before.
        Q_PROPERTY(QVariantMap company READ company NOTIFY changed)
        Q_PROPERTY(bool loading READ loading NOTIFY changed)
        Q_PROPERTY(QString error READ error NOTIFY changed)

    public:
        /// `store` is the statistics database: the game's names, the repairs it keeps, the jobs imported into it.
        explicit CareerController(const Statistics::SessionStore& store, QObject* parent = nullptr);

        [[nodiscard]] QVariantList profiles() const;
        [[nodiscard]] QVariantMap summary() const;
        [[nodiscard]] QVariantMap company() const;
        [[nodiscard]] bool loading() const;
        [[nodiscard]] QString error() const;

        /// The jobs the database knows, as just read; how many deliveries of the save game are new depends on them.
        void setKnownJobs(const QList<Statistics::JobRecord>& jobs);

        /// Looks for the profiles again, then reads the save of the one at this index of profiles in the background;
        /// changed() says when it is there.
        Q_INVOKABLE void load(int profile = 0);
        /// Writes the deliveries of the save load() read that the database does not know yet.
        Q_INVOKABLE void importDeliveries();
        /// Writes everything in the save game load() read to this file, in the background; message() says how it
        /// went. `format` is "json" for JSON, anything else is the text dump.
        Q_INVOKABLE void exportSaveGame(const QUrl& file, const QString& format);

    Q_SIGNALS:
        void changed();
        /// Jobs were written to the database: the statistics are to be read again.
        void jobsWritten();
        void message(const QString& title, const QString& text, bool error);

    private:
        /// What the background read of a save game brings back.
        struct LoadedCareer
        {
            SaveGame::SaveGameProfile profile;
            SaveGame::Career career;
            SaveGame::Company company;
            QList<Statistics::JobRecord> deliveries;
            /// The game's names in the application's language, for what the save game knows by id.
            QHash<QString, QHash<QString, QString>> names;
            /// The repairs the database keeps, the latest first; or, without it (repairsKept false), the save game's.
            QList<Statistics::RepairRecord> repairs;
            bool repairsKept = false;
            QString error;
        };

        void onLoaded();
        void update();

        const Statistics::SessionStore& m_store;
        /// The jobs of the last read of the database, to tell which deliveries of a save game are new.
        QList<Statistics::JobRecord> m_knownJobs;

        QList<SaveGame::SaveGameProfile> m_profiles;
        QFutureWatcher<LoadedCareer> m_watcher;
        std::optional<LoadedCareer> m_loaded;
        /// The export of the save game running in the background: empty when it wrote, else why not.
        QFutureWatcher<QString> m_exportWatcher;
        QString m_exportTarget;
        QVariantMap m_summary;
        QVariantMap m_company;
        QString m_error;
    };
} // namespace Wheelstar::Ui
