// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/gametext.h"
#include "wheelstarsettings.h"

#include "acdata/cars.h"
#include "acdata/pages.h"

#include <KLocalizedString>

#include <QHash>
#include <QLocale>

using namespace Qt::StringLiterals;

namespace Wheelstar::Ui
{
    QString gameName(Telemetry::Game game)
    {
        switch (game)
        {
            case Telemetry::Game::EuroTruckSimulator2:
                return u"Euro Truck Simulator 2"_s;
            case Telemetry::Game::AmericanTruckSimulator:
                return u"American Truck Simulator"_s;
            case Telemetry::Game::AssettoCorsa:
                return u"Assetto Corsa"_s;
            case Telemetry::Game::AssettoCorsaCompetizione:
                return u"Assetto Corsa Competizione"_s;
            case Telemetry::Game::Unknown:
                break;
        }

        return i18n("Unknown game");
    }

    QString currency(Telemetry::Game game)
    {
        return game == Telemetry::Game::AmericanTruckSimulator ? u"$"_s : u"€"_s;
    }

    bool isTruckGame(Telemetry::Game game)
    {
        return game == Telemetry::Game::EuroTruckSimulator2 || game == Telemetry::Game::AmericanTruckSimulator;
    }

    QString carName(Telemetry::Game game, const QString& id)
    {
        if (game == Telemetry::Game::AssettoCorsaCompetizione)
        {
            if (const auto car = AcData::accCar(id))
            {
                return car->name.toString();
            }
        }

        return nameFromId(id);
    }

    QString sessionTypeName(int sessionType)
    {
        using AcData::SessionType;

        switch (static_cast<SessionType>(sessionType))
        {
            case SessionType::Practice:
                return i18nc("@item racing session type", "Practice");
            case SessionType::Qualify:
                return i18nc("@item racing session type", "Qualifying");
            case SessionType::Race:
                return i18nc("@item racing session type", "Race");
            case SessionType::Hotlap:
                return i18nc("@item racing session type", "Hotlap");
            case SessionType::TimeAttack:
                return i18nc("@item racing session type", "Time attack");
            case SessionType::Drift:
                return i18nc("@item racing session type", "Drift");
            case SessionType::Drag:
                return i18nc("@item racing session type", "Drag");
            case SessionType::Hotstint:
                return i18nc("@item racing session type", "Hotstint");
            case SessionType::HotstintSuperpole:
                return i18nc("@item racing session type", "Hotstint Superpole");
            case SessionType::Unknown:
                break;
        }

        return i18nc("@item racing session type the game did not name", "Session %1", sessionType);
    }

    QString gameLanguage()
    {
        const QString setting = WheelstarSettings::language();
        return (setting.isEmpty() ? QLocale::system() : QLocale(setting)).name();
    }

    QString nameFromId(const QString& id)
    {
        QString name = id;
        name.replace(u'_', u' ');

        if (!name.isEmpty())
        {
            name[0] = name[0].toUpper();
        }

        return name;
    }

    QString vehicleName(const QString& model)
    {
        if (model.isEmpty())
        {
            return {};
        }

        return nameFromId(model.section(u'.', 0, 0)) + u' ' + nameFromId(model.section(u'.', 1));
    }

    QString offenceName(const QString& offence)
    {
        // The order of the save game's counters, which is the SDK's order of fine_offence too.
        static const QHash<QString, KLocalizedString> Names = {
            {u"crash"_s, ki18nc("@item offence", "Crash")},
            {u"avoid_sleeping"_s, ki18nc("@item offence", "No rest when tired")},
            {u"wrong_way"_s, ki18nc("@item offence", "Wrong way")},
            {u"speeding_camera"_s, ki18nc("@item offence", "Speed camera")},
            {u"no_lights"_s, ki18nc("@item offence", "No lights")},
            {u"red_signal"_s, ki18nc("@item offence", "Red light")},
            {u"speeding"_s, ki18nc("@item offence", "Speeding")},
            {u"avoid_weighing"_s, ki18nc("@item offence", "Avoided the weigh station")},
            {u"illegal_trailer"_s, ki18nc("@item offence", "Illegal trailer")},
            {u"avoid_inspection"_s, ki18nc("@item offence", "Avoided an inspection")},
            {u"illegal_border_crossing"_s, ki18nc("@item offence", "Illegal border crossing")},
            {u"hard_shoulder_violation"_s, ki18nc("@item offence", "Driving on the hard shoulder")},
            {u"damaged_vehicle_usage"_s, ki18nc("@item offence", "Driving a damaged vehicle")},
            {u"generic"_s, ki18nc("@item offence", "Other offence")},
        };

        const auto found = Names.constFind(offence);
        return found != Names.cend() ? found->toString() : nameFromId(offence);
    }

    QString marketName(const QString& market)
    {
        // The delivery log's short names, the telemetry's long ones, and the bus job log's types.
        static const QHash<QString, KLocalizedString> Names = {
            {u"quick"_s, ki18nc("@item job market", "Quick job")},
            {u"quick_job"_s, ki18nc("@item job market", "Quick job")},
            {u"compn"_s, ki18nc("@item job market", "Freight market")},
            {u"freight_market"_s, ki18nc("@item job market", "Freight market")},
            {u"cargo"_s, ki18nc("@item job market", "Cargo market")},
            {u"cargo_market"_s, ki18nc("@item job market", "Cargo market")},
            {u"on_compn"_s, ki18nc("@item job market", "External contract")},
            {u"external_contracts"_s, ki18nc("@item job market", "External contract")},
            {u"spec_oversize"_s, ki18nc("@item job market", "Special transport")},
            {u"company_job"_s, ki18nc("@item job market", "Company job")},
        };

        const auto found = Names.constFind(market);
        return found != Names.cend() ? found->toString() : nameFromId(market);
    }
} // namespace Wheelstar::Ui
