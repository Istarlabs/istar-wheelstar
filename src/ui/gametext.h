// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "telemetry/telemetryreceiver.h"

#include <QString>

/// How the games' ids and names are shown: by the career, the company and the statistics alike.
namespace Wheelstar::Ui
{
    QString gameName(Telemetry::Game game);

    /// The currency the game pays in.
    QString currency(Telemetry::Game game);

    /// Whether it is one of the truck games, whose drives have speed limits, wear and cargo.
    bool isTruckGame(Telemetry::Game game);

    /// A racing game's car id as a name: ACC's from istar-acdata's table, else made of the id.
    QString carName(Telemetry::Game game, const QString& id);

    /// A racing game's session type (AcData::SessionType's number), in words.
    QString sessionTypeName(int sessionType);

    /// The language the game's names are wanted in, as QLocale names it ("de_DE"): the application's own, chosen in
    /// the preferences, else the system's.
    QString gameLanguage();

    /// An id of the game as a name, for what the telemetry never named: "smokd_sprats" is "Smokd sprats".
    QString nameFromId(const QString& id);

    /// A vehicle's definition as a name: "scania.r_2016" is "Scania R 2016", the brand and the model.
    QString vehicleName(const QString& model);

    /// An offence as the SDK and the save game name it, in words.
    QString offenceName(const QString& offence);

    /// A job market as the save game and the telemetry name it, in words.
    QString marketName(const QString& market);
} // namespace Wheelstar::Ui
