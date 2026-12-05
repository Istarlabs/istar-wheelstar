// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/statisticscontroller.h"
#include "core/logging.h"
#include "savegame/saveimport.h"
#include "ui/gametext.h"
#include "wheelstarsettings.h"

#include <KLocalizedString>

#include <QDir>
#include <QStandardPaths>
#include <QTime>
#include <QtConcurrent>

#include <utility>

using namespace Qt::StringLiterals;

namespace Wheelstar::Ui
{
    namespace
    {
        QString dataDirectory()
        {
            return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/istar-wheelstar"_L1;
        }

        /// The statistics database as the preferences describe it: PostgreSQL when it is asked for, otherwise a
        /// file of our own.
        Statistics::DatabaseConnection databaseConnection()
        {
            Statistics::DatabaseConnection connection;

            if (WheelstarSettings::databaseDriver() == "QPSQL"_L1)
            {
                connection.driver = u"QPSQL"_s;
                connection.host = WheelstarSettings::databaseHost();
                connection.port = WheelstarSettings::databasePort();
                connection.name = WheelstarSettings::databaseName();
                connection.user = WheelstarSettings::databaseUser();
                return connection;
            }

            QDir().mkpath(dataDirectory());
            connection.driver = u"QSQLITE"_s;
            connection.name = dataDirectory() + "/statistics.sqlite"_L1;
            return connection;
        }

        QString gearLabel(int gear)
        {
            if (gear < 0)
            {
                return u"R"_s;
            }

            return gear == 0 ? u"N"_s : QString::number(gear);
        }

        /// What the game's names are for its ids, as far as the telemetry told them: a job from the save game only
        /// has ids, and borrows the names another job brought.
        struct GameNames
        {
            QHash<QString, QString> cities;
            QHash<QString, QString> companies;
            QHash<QString, QString> cargoes;

            explicit GameNames(const QList<Statistics::JobRecord>& jobs)
            {
                const auto learn = [](QHash<QString, QString>& names, const QString& id, const QString& name)
                {
                    if (!id.isEmpty() && !name.isEmpty())
                    {
                        names.insert(id, name);
                    }
                };

                for (const Statistics::JobRecord& job : jobs)
                {
                    learn(cities, job.sourceCityId, job.sourceCity);
                    learn(cities, job.destinationCityId, job.destinationCity);
                    learn(companies, job.sourceCompanyId, job.sourceCompany);
                    learn(companies, job.destinationCompanyId, job.destinationCompany);
                    learn(cargoes, job.cargoId, job.cargo);
                }
            }

            static QString name(const QHash<QString, QString>& names, const QString& name, const QString& id)
            {
                return !name.isEmpty() ? name : names.value(id, nameFromId(id));
            }
        };

        QVariantMap jobToVariant(const Statistics::JobRecord& job, const GameNames& names)
        {
            // In-game minutes since the first day: 1440 to a day, the first day being day 1.
            const quint32 day = (job.gameTime / 1440) + 1;

            return {
                {u"game"_s, gameName(job.game)},
                {u"bus"_s, job.vehicle == Statistics::JobRecord::Vehicle::Bus},
                {u"gameTime"_s, job.gameTime},
                {u"passengers"_s, job.passengers},
                {u"stops"_s, job.stops},
                {u"satisfaction"_s, job.satisfaction},
                {u"fromSaveGame"_s, job.origin == Statistics::JobRecord::Origin::SaveGame},
                {u"delivered"_s, job.delivered},
                {u"finishedAt"_s, job.finishedAt.isValid() ? QVariant(job.finishedAt.toLocalTime()) : QVariant()},
                {u"gameDay"_s, day},
                {u"gameClock"_s, QTime(0, 0).addSecs(static_cast<int>(job.gameTime % 1440) * 60)},
                {u"from"_s, GameNames::name(names.cities, job.sourceCity, job.sourceCityId)},
                {u"fromCompany"_s, GameNames::name(names.companies, job.sourceCompany, job.sourceCompanyId)},
                {u"to"_s, GameNames::name(names.cities, job.destinationCity, job.destinationCityId)},
                {u"toCompany"_s, GameNames::name(names.companies, job.destinationCompany, job.destinationCompanyId)},
                {u"cargo"_s, GameNames::name(names.cargoes, job.cargo, job.cargoId)},
                {u"market"_s, marketName(job.market)},
                // The truck or bus as the save game names it, "vehicle.volvo.fh_2024".
                {u"truck"_s, vehicleName(job.truck.section(u'.', 1))},
                // Kilograms to tonnes.
                {u"tonnes"_s, job.mass / 1000.0},
                {u"plannedKilometres"_s, job.plannedKilometres},
                {u"drivenKilometres"_s, job.drivenKilometres},
                {u"revenue"_s, static_cast<double>(job.revenue)},
                {u"fines"_s, static_cast<double>(job.fines)},
                {u"currency"_s, currency(job.game)},
                {u"experience"_s, job.experience},
                {u"cargoDamage"_s, job.cargoDamage},
                {u"deliveryMinutes"_s, job.deliveryMinutes},
                {u"autoParked"_s, job.autoParked},
                {u"autoLoaded"_s, job.autoLoaded},
                {u"special"_s, job.special},
            };
        }

        QVariantMap eventToVariant(const Statistics::GameEventRecord& event)
        {
            using Kind = Statistics::GameEventRecord::Kind;
            QString what;

            switch (event.kind)
            {
                case Kind::Fine:
                    // i18n: %1 is the offence, "Red light"
                    what = i18n("Fine: %1", offenceName(event.detail));
                    break;
                case Kind::Toll:
                    what = i18n("Toll");
                    break;
                case Kind::Ferry:
                    // i18n: %1 and %2 are the ports
                    what = i18n("Ferry %1 → %2", event.from, event.to);
                    break;
                case Kind::Train:
                    // i18n: %1 and %2 are the stations
                    what = i18n("Train %1 → %2", event.from, event.to);
                    break;
            }

            return {
                {u"what"_s, what},
                {u"at"_s, event.occurredAt.toLocalTime()},
                {u"amount"_s, static_cast<double>(event.amount)},
                {u"currency"_s, currency(event.game)},
            };
        }

        /// One drive as QML reads it: the shares are fractions of the moving time, or of the driving time for the
        /// gears; the speeds are kilometres per hour. `events` are the fines, tolls and crossings, newest first, of
        /// which those during the drive are listed with it.
        QVariantMap sessionToVariant(const Statistics::SessionSummary& session,
                                     const QList<Statistics::GameEventRecord>& events)
        {
            QVariantList during;

            for (const Statistics::GameEventRecord& event : events)
            {
                if (event.game == session.game && event.occurredAt >= session.startedAt &&
                    event.occurredAt <= session.endedAt)
                {
                    during.prepend(eventToVariant(event));
                }
            }

            const double moving = session.movingSeconds;
            // A part of a whole as a fraction from 0 to 1 (the page multiplies by 100 for percent); 0 for an empty
            // whole instead of a division by zero.
            const auto share = [](double seconds, double whole) { return whole > 0 ? seconds / whole : 0.0; };

            QVariantList steering;

            for (const double seconds : session.steeringSeconds)
            {
                steering.append(share(seconds, moving));
            }

            QVariantList gears;

            for (const auto [gear, seconds] : session.gearSeconds.asKeyValueRange())
            {
                gears.append(QVariantMap{{u"label"_s, gearLabel(gear)},
                                         {u"fraction"_s, share(seconds, session.drivingSeconds)}});
            }

            // The protocol 3 figures, or nothing (null in QML) for a drive recorded before them.
            QVariantMap details;

            if (session.detailed)
            {
                const double gameKilometres = session.gameDistanceMetres.value_or(0) / 1000.0;
                details = {
                    {u"speeding"_s, share(session.speedingSeconds, moving)},
                    {u"speedingDistance"_s, share(session.speedingMetres, session.distanceMetres)},
                    // m/s to km/h, as for the speeds below.
                    {u"maxOverLimitKmh"_s, session.maxOverLimit * 3.6},
                    {u"cruiseControl"_s, share(session.cruiseSeconds, moving)},
                    {u"retarder"_s, share(session.retarderSeconds, moving)},
                    {u"motorBrake"_s, share(session.motorBrakeSeconds, moving)},
                    {u"fuelLitres"_s, session.fuelLitres},
                    // Litres per 100 of the game's kilometres, the way the truck's own computer shows consumption.
                    {u"fuelPer100Km"_s,
                     gameKilometres > 0 ? QVariant(session.fuelLitres / gameKilometres * 100.0) : QVariant()},
                    {u"truckWear"_s, session.truckWear},
                    {u"cargoDamage"_s, session.cargoDamage},
                };
            }

            return {
                // The truck games' figures (speed limit, cruise control, retarder, wear, cargo) mean nothing for a
                // racing game's drive, which leaves them at 0.
                {u"truck"_s, isTruckGame(session.game)},
                {u"events"_s, during},
                {u"details"_s, session.detailed ? QVariant(details) : QVariant()},
                {u"game"_s, gameName(session.game)},
                {u"startedAt"_s, session.startedAt.toLocalTime()},
                {u"endedAt"_s, session.endedAt.toLocalTime()},
                {u"drivingSeconds"_s, session.drivingSeconds},
                {u"movingSeconds"_s, moving},
                // The distance as the game shows it, in kilometres (1000 metres each); null for a drive recorded
                // before the plugin sent the odometer.
                {u"distanceKilometres"_s,
                 session.gameDistanceMetres ? QVariant(*session.gameDistanceMetres / 1000.0) : QVariant()},
                // The game speaks metres per second. 3.6 is 3600 seconds to the hour over 1000 metres to the
                // kilometre, so 10 m/s is 36 km/h.
                {u"averageKmh"_s, session.averageSpeed() * 3.6},
                {u"maxKmh"_s, session.maxSpeed * 3.6},
                {u"corrections"_s, session.steeringCorrections},
                // Corrections per minute of moving time: the count over the moving seconds turned into minutes.
                {u"correctionsPerMinute"_s, moving > 0 ? session.steeringCorrections / (moving / 60.0) : 0.0},
                {u"hardBrakes"_s, session.hardBrakes},
                {u"throttleIdle"_s, share(session.throttleIdleSeconds, moving)},
                {u"throttleFull"_s, share(session.throttleFullSeconds, moving)},
                {u"brake"_s, share(session.brakeSeconds, moving)},
                {u"steering"_s, steering},
                {u"gears"_s, gears},
            };
        }

        QVariantMap lapToVariant(const Statistics::LapRecord& lap)
        {
            const auto wheels = [](const Statistics::LapRecord::Wheels& values)
            {
                QVariantList list;

                for (const double value : values)
                {
                    list.append(value);
                }

                return list;
            };

            QVariantList sectors;

            for (const qint32 sector : lap.sectorTimes)
            {
                sectors.append(sector);
            }

            return {
                {u"game"_s, gameName(lap.game)},
                {u"car"_s, carName(lap.game, lap.car)},
                {u"track"_s, nameFromId(lap.track)},
                // Where one lap is compared with another: the same car on the same track.
                {u"combination"_s, QString(lap.car + u'@' + lap.track)},
                {u"session"_s, sessionTypeName(lap.sessionType)},
                {u"finishedAt"_s, lap.finishedAt.toLocalTime()},
                {u"lapNumber"_s, lap.lapNumber},
                {u"lapTime"_s, lap.lapTime},
                {u"sectorTimes"_s, sectors},
                {u"valid"_s, lap.valid ? QVariant(*lap.valid) : QVariant()},
                {u"fuelUsed"_s, lap.fuelUsed ? QVariant(*lap.fuelUsed) : QVariant()},
                {u"maxKmh"_s, lap.maxSpeed},
                {u"tyreTemperatures"_s, wheels(lap.tyreTemperatures)},
                {u"tyrePressures"_s, wheels(lap.tyrePressures)},
                {u"brakeTemperatures"_s, wheels(lap.brakeTemperatures)},
            };
        }
    } // namespace

    StatisticsController::StatisticsController(QObject* parent)
        : QObject(parent), m_store(databaseConnection(), dataDirectory() + "/pending-sessions"_L1)
    {
        connect(&m_watcher, &QFutureWatcher<LoadedSessions>::finished, this, &StatisticsController::onLoaded);
        connect(&m_gameNamesWatcher, &QFutureWatcher<bool>::finished, this,
                [this]
                {
                    if (m_gameNamesWatcher.result())
                    {
                        refresh();
                    }
                });

        // What could not be written last time, when the database was out of reach.
        m_store.flushPending();
    }

    const Statistics::SessionStore& StatisticsController::store() const
    {
        return m_store;
    }

    void StatisticsController::storeSession(const Statistics::SessionSummary& summary)
    {
        // The write is one INSERT, and a server that does not answer is given up on after a few seconds.
        if (m_store.save(summary))
        {
            qCInfo(WHEELSTAR) << "Saved the session of" << summary.startedAt << "," << summary.drivingSeconds << "s";
            refresh();
        }
        else
        {
            qCWarning(WHEELSTAR) << "The session could not be saved now; it is kept and tried again later";
        }
    }

    void StatisticsController::addGameEvent(const Telemetry::Event& event)
    {
        const auto record = m_jobTracker.add(event, QDateTime::currentDateTimeUtc());
        bool saved = false;

        if (const auto* job = std::get_if<Statistics::JobRecord>(&record))
        {
            saved = m_store.saveJob(*job);
        }
        else if (const auto* happened = std::get_if<Statistics::GameEventRecord>(&record))
        {
            saved = m_store.saveEvent(*happened);
        }

        if (saved)
        {
            refresh();
        }
    }

    QVariantList StatisticsController::sessions() const
    {
        return m_sessions;
    }

    QVariantList StatisticsController::jobs() const
    {
        return m_jobs;
    }

    QVariantList StatisticsController::laps() const
    {
        return m_laps;
    }

    void StatisticsController::storeLap(const Statistics::LapRecord& lap)
    {
        if (m_store.saveLap(lap))
        {
            qCInfo(WHEELSTAR) << "Saved lap" << lap.lapNumber << "on" << lap.track << "," << lap.lapTime << "ms";
            refresh();
        }
        else
        {
            qCWarning(WHEELSTAR) << "The lap could not be saved now; it is kept and tried again later";
        }
    }

    bool StatisticsController::loading() const
    {
        return m_watcher.isRunning();
    }

    QString StatisticsController::error() const
    {
        return m_error;
    }

    void StatisticsController::refresh()
    {
        if (m_watcher.isRunning())
        {
            m_stale = true;
            return;
        }

        // The store opens its own connection for every call, so it can be read from another thread.
        const Statistics::SessionStore store = m_store;
        // The game's names in the application's language: "de" is the game's "de_de".
        const QString language = gameLanguage();
        m_watcher.setFuture(QtConcurrent::run(
            [store, language]
            {
                LoadedSessions loaded;

                auto sessions = store.sessions();

                if (!sessions)
                {
                    loaded.error = sessions.error();
                    return loaded;
                }

                loaded.sessions = std::move(*sessions);
                // They all come from one database; when the first could be read, the others can too, and a
                // failure among them leaves that list empty.
                loaded.jobs = store.jobs(2000, language).value_or(QList<Statistics::JobRecord>{});
                loaded.events = store.events().value_or(QList<Statistics::GameEventRecord>{});
                loaded.laps = store.laps().value_or(QList<Statistics::LapRecord>{});
                return loaded;
            }));
        Q_EMIT changed();
    }

    void StatisticsController::refreshGameNames()
    {
        // The names come from the games' archives, which change only with an update; the fingerprint of their files
        // says when. A few seconds when they did, and not on the window's thread.
        const Statistics::SessionStore store = m_store;
        m_gameNamesWatcher.setFuture(QtConcurrent::run(
            [store]
            {
                bool written = false;

                for (const SaveGame::GameInstall& install : SaveGame::findGames(SaveGame::steamRoots()))
                {
                    const QString fingerprint = GameData::archivesFingerprint(install.directory);

                    if (store.gameLocaleFingerprint(SaveGame::telemetryGame(install.game)) == fingerprint)
                    {
                        continue;
                    }

                    const QList<GameData::GameName> names = GameData::readGameNames(install.directory);
                    qCDebug(WHEELSTAR) << "Read" << names.size() << "names from" << install.directory;
                    written =
                        store.writeGameLocale(SaveGame::telemetryGame(install.game), fingerprint, names) || written;
                }

                return written;
            }));
    }

    void StatisticsController::onLoaded()
    {
        const LoadedSessions loaded = m_watcher.result();

        m_sessions.clear();

        for (const Statistics::SessionSummary& session : loaded.sessions)
        {
            m_sessions.append(sessionToVariant(session, loaded.events));
        }

        m_jobs.clear();
        const GameNames names(loaded.jobs);

        for (const Statistics::JobRecord& job : loaded.jobs)
        {
            m_jobs.append(jobToVariant(job, names));
        }

        m_laps.clear();

        for (const Statistics::LapRecord& lap : loaded.laps)
        {
            m_laps.append(lapToVariant(lap));
        }

        m_error = loaded.error;
        Q_EMIT changed();
        Q_EMIT jobsRead(loaded.jobs);

        if (std::exchange(m_stale, false))
        {
            refresh();
        }
    }
} // namespace Wheelstar::Ui
