// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/careercontroller.h"
#include "ui/gametext.h"

#include <KLocalizedString>

#include <QFile>
#include <QtConcurrent>

#include <algorithm>
#include <ranges>
#include <utility>

using namespace Qt::StringLiterals;

namespace Wheelstar::Ui
{
    namespace
    {
        /// The money a profit log comes to: what came in, and what went out (wages, upkeep, fuel).
        std::pair<qint64, qint64> moneyOf(const QList<SaveGame::ProfitEntry>& log)
        {
            qint64 revenue = 0;
            qint64 costs = 0;

            for (const SaveGame::ProfitEntry& entry : log)
            {
                revenue += entry.revenue;
                costs += entry.wage + entry.maintenance + entry.fuel;
            }

            return {revenue, costs};
        }

        /// The company for QML. The save game knows cities, companies and cargoes by id only; `names` has the game's
        /// names in the application's language, and an id it does not know is made a name of. `repairs` are those the
        /// database keeps (`repairsKept`), else the save game's own last days; the latest first either way.
        QVariantMap companyToVariant(const SaveGame::Company& company,
                                     const QHash<QString, QHash<QString, QString>>& names,
                                     const QList<Statistics::RepairRecord>& repairs, bool repairsKept)
        {
            const auto named = [&names](const QString& kind, const QString& id)
            { return id.isEmpty() ? QString() : names.value(kind).value(id, nameFromId(id)); };
            // A save game has no names of drivers, only their numbers.
            const auto driverName = [&company](const QString& id)
            {
                return id == company.playerId ? i18nc("@item the player among the drivers", "You")
                                              : i18n("Driver %1", id.section(u'.', 1));
            };
            QHash<QString, const SaveGame::Truck*> trucks;

            for (const SaveGame::Truck& truck : company.trucks)
            {
                trucks.insert(truck.id, &truck);
            }

            const auto truckName = [&trucks](const QString& id)
            {
                const SaveGame::Truck* truck = trucks.value(id);
                return truck == nullptr ? QString() : vehicleName(truck->model);
            };

            QVariantList garages;
            qint64 revenue = 0;
            qint64 costs = 0;

            for (const TruckData::SaveGame::Garage& garage : company.garages)
            {
                const auto [garageRevenue, garageCosts] = moneyOf(garage.log);
                revenue += garageRevenue;
                costs += garageCosts;
                garages.append(QVariantMap{
                    {u"city"_s, named(u"city"_s, garage.cityId)},
                    {u"headquarters"_s, garage.cityId == company.headquartersCityId},
                    {u"slots"_s, garage.slotCount},
                    {u"trucks"_s, garage.truckIds.size()},
                    {u"drivers"_s, garage.driverIds.size()},
                    {u"trailers"_s, garage.trailers},
                    {u"productivity"_s, garage.productivity},
                    {u"revenue"_s, static_cast<double>(garageRevenue)},
                    {u"costs"_s, static_cast<double>(garageCosts)},
                });
            }

            // The headquarters first, then by city.
            std::ranges::sort(garages,
                              [](const QVariant& left, const QVariant& right)
                              {
                                  const QVariantMap a = left.toMap();
                                  const QVariantMap b = right.toMap();

                                  if (a.value(u"headquarters"_s) != b.value(u"headquarters"_s))
                                  {
                                      return a.value(u"headquarters"_s).toBool();
                                  }

                                  return QString::localeAwareCompare(a.value(u"city"_s).toString(),
                                                                     b.value(u"city"_s).toString()) < 0;
                              });

            QVariantList drivers;

            for (const TruckData::SaveGame::Driver& driver : company.drivers)
            {
                QVariantMap job;

                if (driver.job)
                {
                    job = {
                        {u"cargo"_s, named(u"cargo"_s, driver.job->cargoId)},
                        {u"from"_s, named(u"city"_s, driver.job->sourceCityId)},
                        {u"to"_s, named(u"city"_s, driver.job->destinationCityId)},
                        {u"kilometres"_s, driver.job->plannedKilometres},
                    };
                }

                const auto [driverRevenue, driverCosts] = moneyOf(driver.log);
                drivers.append(QVariantMap{
                    {u"name"_s, driverName(driver.id)},
                    {u"garage"_s, named(u"city"_s, driver.garageCityId)},
                    {u"hometown"_s, named(u"city"_s, driver.hometownId)},
                    {u"city"_s, named(u"city"_s, driver.currentCityId)},
                    {u"experience"_s, driver.experience},
                    {u"skills"_s,
                     QVariantList{driver.adr, driver.longDistance, driver.highValue, driver.fragile, driver.justInTime,
                                  driver.ecoDriving}},
                    {u"job"_s, job},
                    {u"truck"_s, truckName(driver.truckId)},
                    {u"revenue"_s, static_cast<double>(driverRevenue)},
                    {u"costs"_s, static_cast<double>(driverCosts)},
                });
            }

            // A truck or a bus: the save game keeps both alike.
            const auto motorVehicle = [&named, &driverName](const SaveGame::Truck& vehicle)
            {
                return QVariantMap{
                    {u"name"_s, vehicleName(vehicle.model)},
                    {u"plate"_s, vehicle.licensePlate},
                    {u"kilometres"_s, vehicle.odometer},
                    // The worst part is what a repair is about.
                    {u"wear"_s,
                     std::max({vehicle.engineWear, vehicle.transmissionWear, vehicle.cabinWear, vehicle.chassisWear,
                               vehicle.wheelsWear})},
                    {u"fuel"_s, vehicle.fuel},
                    {u"garage"_s, named(u"city"_s, vehicle.garageCityId)},
                    {u"driver"_s, vehicle.driverId.isEmpty() ? QString() : driverName(vehicle.driverId)},
                };
            };
            QVariantList truckList;
            QVariantList busList;
            QVariantList trailerList;

            for (const SaveGame::Truck& truck : company.trucks)
            {
                truckList.append(motorVehicle(truck));
            }

            for (const SaveGame::Truck& bus : company.buses)
            {
                busList.append(motorVehicle(bus));
            }

            for (const TruckData::SaveGame::Trailer& trailer : company.trailers)
            {
                trailerList.append(QVariantMap{
                    {u"name"_s, vehicleName(trailer.model)},
                    {u"plate"_s, nameFromId(trailer.bodyType)},
                    {u"kilometres"_s, trailer.odometer},
                    {u"wear"_s, trailer.bodyWear},
                    {u"garage"_s, named(u"city"_s, trailer.garageCityId)},
                });
            }

            QVariantList repairList;
            qint64 repairsTotal = 0;
            // The first day one was kept on: the latest first, so the last of the list.
            const qint64 repairsSince = repairs.isEmpty() ? 0 : repairs.last().day;

            for (const Statistics::RepairRecord& repair : repairs)
            {
                repairsTotal += repair.amount;
                repairList.append(
                    QVariantMap{{u"day"_s, repair.day}, {u"amount"_s, static_cast<double>(repair.amount)}});
            }

            const auto [ownRevenue, ownCosts] = moneyOf(company.playerLog);

            return {
                {u"headquarters"_s, named(u"city"_s, company.headquartersCityId)},
                {u"garages"_s, garages},
                {u"drivers"_s, drivers},
                {u"trucks"_s, truckList},
                {u"buses"_s, busList},
                {u"trailers"_s, trailerList},
                {u"revenue"_s, static_cast<double>(revenue)},
                {u"costs"_s, static_cast<double>(costs)},
                {u"ownRevenue"_s, static_cast<double>(ownRevenue)},
                {u"ownCosts"_s, static_cast<double>(ownCosts)},
                {u"repairs"_s, repairList},
                {u"repairsTotal"_s, static_cast<double>(repairsTotal)},
                {u"repairsSince"_s, repairsSince},
                {u"repairsKept"_s, repairsKept},
                {u"bank"_s,
                 QVariantMap{
                     {u"money"_s, static_cast<double>(company.bank.money)},
                     {u"loanLimit"_s, static_cast<double>(company.bank.loanLimit)},
                     {u"loans"_s, company.bank.loans},
                     {u"coinsuranceFixed"_s, static_cast<double>(company.bank.coinsuranceFixed)},
                     {u"coinsuranceRatio"_s, company.bank.coinsuranceRatio},
                     {u"overdraft"_s, company.bank.overdraft},
                 }},
            };
        }
    } // namespace

    CareerController::CareerController(const Statistics::SessionStore& store, QObject* parent)
        : QObject(parent), m_store(store)
    {
        connect(&m_watcher, &QFutureWatcher<LoadedCareer>::finished, this, &CareerController::onLoaded);
        connect(&m_exportWatcher, &QFutureWatcher<QString>::finished, this,
                [this]
                {
                    const QString error = m_exportWatcher.result();

                    if (error.isEmpty())
                    {
                        Q_EMIT message(i18n("Save game exported"), m_exportTarget, false);
                    }
                    else
                    {
                        Q_EMIT message(i18n("Error exporting the save game"), error, true);
                    }
                });
    }

    void CareerController::setKnownJobs(const QList<Statistics::JobRecord>& jobs)
    {
        m_knownJobs = jobs;
        update();
    }

    QVariantList CareerController::profiles() const
    {
        QVariantList result;

        for (const SaveGame::SaveGameProfile& profile : m_profiles)
        {
            result.append(QVariantMap{
                {u"name"_s, profile.name},
                {u"game"_s, gameName(SaveGame::telemetryGame(profile.game))},
                {u"savedAt"_s, profile.savedAt},
            });
        }

        return result;
    }

    QVariantMap CareerController::summary() const
    {
        return m_summary;
    }

    QVariantMap CareerController::company() const
    {
        return m_company;
    }

    bool CareerController::loading() const
    {
        return m_watcher.isRunning();
    }

    QString CareerController::error() const
    {
        return m_error;
    }

    void CareerController::load(int profile)
    {
        if (m_watcher.isRunning())
        {
            return;
        }

        m_profiles = SaveGame::findProfiles();

        if (profile < 0 || profile >= m_profiles.size())
        {
            m_loaded.reset();
            m_error = m_profiles.isEmpty()
                ? i18n("No save game of Euro Truck Simulator 2 or American Truck Simulator was found.")
                : QString();
            update();
            return;
        }

        const SaveGame::SaveGameProfile chosen = m_profiles.at(profile);
        // The store opens its own connection for every call, so it can be read from another thread.
        const Statistics::SessionStore store = m_store;
        const QString language = gameLanguage();
        m_watcher.setFuture(QtConcurrent::run(
            [chosen, store, language]
            {
                LoadedCareer loaded;
                loaded.profile = chosen;
                QFile file(chosen.newestSave);

                if (!file.open(QIODevice::ReadOnly))
                {
                    loaded.error = i18n("Cannot read \"%1\": %2", chosen.newestSave, file.errorString());
                    return loaded;
                }

                // Not readAll(): a file over the library's limit is refused before it is read.
                const auto document = SaveGame::readSiiFile(file);

                if (!document)
                {
                    loaded.error = SaveGame::errorText(document.error());
                    return loaded;
                }

                loaded.career = SaveGame::careerFrom(*document);
                loaded.deliveries = SaveGame::deliveriesFrom(*document, SaveGame::telemetryGame(chosen.game));
                loaded.company = SaveGame::companyFrom(*document);
                // Without the database the company is still shown, its places by their ids.
                loaded.names = store.gameNames(SaveGame::telemetryGame(chosen.game), language)
                                   .value_or(QHash<QString, QHash<QString, QString>>{});

                // The save game remembers the repairs of a few in-game days; the database keeps them. Without it, the
                // save game's last days are all there is.
                const Telemetry::Game game = SaveGame::telemetryGame(chosen.game);
                const QList<Statistics::RepairRecord> seen = SaveGame::repairsFrom(loaded.company, game);

                if (store.writeRepairs(seen) >= 0)
                {
                    if (auto kept = store.repairs(game))
                    {
                        loaded.repairs = std::move(*kept);
                        loaded.repairsKept = true;
                    }
                }

                if (!loaded.repairsKept)
                {
                    loaded.repairs = seen;
                    std::ranges::reverse(loaded.repairs);
                }
                return loaded;
            }));
        Q_EMIT changed();
    }

    void CareerController::onLoaded()
    {
        LoadedCareer loaded = m_watcher.result();
        m_error = loaded.error;

        if (loaded.error.isEmpty())
        {
            m_loaded = std::move(loaded);
        }
        else
        {
            m_loaded.reset();
        }

        update();
    }

    void CareerController::update()
    {
        m_summary.clear();
        m_company.clear();

        if (m_loaded)
        {
            const SaveGame::Career& career = m_loaded->career;
            QVariantList offences;

            for (qsizetype i = 0; i < std::ssize(SaveGame::Career::Offences); ++i)
            {
                const qint64 committed = career.offencesCommitted.value(i);
                const qint64 fined = career.offencesFined.value(i);

                // An offence never committed is not worth a row.
                if (committed == 0 && fined == 0)
                {
                    continue;
                }

                offences.append(QVariantMap{
                    {u"name"_s, offenceName(SaveGame::Career::Offences.at(static_cast<std::size_t>(i)))},
                    {u"committed"_s, committed},
                    {u"fined"_s, fined},
                    {u"paid"_s, static_cast<double>(career.finesPaid.value(i))},
                });
            }

            // The minutes of the "by mode" counters to hours, and the game's minutes to days: 60 and 1440.
            const auto hours = [](qint64 minutes) { return static_cast<double>(minutes) / 60.0; };

            m_summary = {
                {u"profile"_s, m_loaded->profile.name},
                {u"game"_s, gameName(SaveGame::telemetryGame(m_loaded->profile.game))},
                {u"savedAt"_s, m_loaded->profile.savedAt},
                {u"currency"_s, currency(SaveGame::telemetryGame(m_loaded->profile.game))},
                {u"experience"_s, career.experience},
                {u"money"_s, static_cast<double>(career.money)},
                {u"gameDays"_s, (career.gameTime / 1440) + 1},
                {u"truckKilometres"_s, career.kilometres.at(0)},
                {u"busKilometres"_s, career.kilometres.at(1)},
                {u"truckHours"_s, hours(career.realMinutes.at(0))},
                {u"busHours"_s, hours(career.realMinutes.at(1))},
                {u"deliveries"_s, career.deliveries},
                {u"busJobs"_s, career.busJobs},
                {u"cancelledJobs"_s, career.cancelledJobs},
                {u"visitedCities"_s, career.visitedCities},
                {u"garages"_s, career.garages},
                {u"ferryCrossings"_s, career.ferryCrossings},
                {u"fuelLitres"_s, career.fuelLitres},
                {u"fuelPrice"_s, static_cast<double>(career.fuelPrice)},
                {u"gasStationVisits"_s, career.gasStationVisits},
                {u"serviceVisits"_s, career.serviceVisits},
                {u"longestClean"_s, career.longestClean},
                {u"currentClean"_s, career.currentClean},
                {u"longestWithoutCargoDamage"_s, career.longestWithoutCargoDamage},
                {u"longestWithoutOffence"_s, career.longestWithoutOffence},
                {u"currentWithoutOffence"_s, career.currentWithoutOffence},
                {u"offences"_s, offences},
                {u"newDeliveries"_s, SaveGame::newDeliveries(m_loaded->deliveries, m_knownJobs).size()},
            };
            m_company = companyToVariant(m_loaded->company, m_loaded->names, m_loaded->repairs, m_loaded->repairsKept);
            m_company.insert(u"currency"_s, m_summary.value(u"currency"_s));
        }

        Q_EMIT changed();
    }

    void CareerController::importDeliveries()
    {
        if (!m_loaded)
        {
            return;
        }

        const QList<Statistics::JobRecord> fresh = SaveGame::newDeliveries(m_loaded->deliveries, m_knownJobs);
        // One transaction; a few hundred rows take well under a second even on the server.
        const int written = m_store.writeJobs(fresh);

        if (written < 0)
        {
            Q_EMIT message(i18n("Import"), i18n("The jobs could not be written to the database."), true);
            return;
        }

        Q_EMIT message(i18n("Import"), i18np("One job imported.", "%1 jobs imported.", written), false);
        Q_EMIT jobsWritten();
    }

    void CareerController::exportSaveGame(const QUrl& file, const QString& format)
    {
        // The dump is of the save the career shows, and one export at a time.
        if (!m_loaded || m_exportWatcher.isRunning())
        {
            return;
        }

        m_exportTarget = file.toLocalFile();
        const auto dumpFormat =
            format == QLatin1String("json") ? SaveGame::DumpFormat::Json : SaveGame::DumpFormat::Text;
        // The file dialog has already asked whether to overwrite the target.
        m_exportWatcher.setFuture(
            QtConcurrent::run(SaveGame::exportSaveGame, m_loaded->profile.newestSave, m_exportTarget, dumpFormat));
    }
} // namespace Wheelstar::Ui
