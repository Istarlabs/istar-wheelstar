// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "plugin/telemetry_packet.h"

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>

#include <array>
#include <optional>

namespace Wheelstar::Statistics
{
    /// One completed lap of a racing game, in aggregates: the samples are not kept.
    struct LapRecord
    {
        /// Front left, front right, rear left, rear right.
        using Wheels = std::array<double, 4>;

        Telemetry::Game game = Telemetry::Game::Unknown;
        /// The game's id of the car ("lamborghini_huracan_gt3_evo") and the track ("nurburgring").
        QString car;
        QString track;
        /// The game's session type number (AcData::SessionType): 0 practice, 1 qualifying, 2 race ...
        int sessionType = -1;
        /// When the line was crossed.
        QDateTime finishedAt;
        /// The lap's number in its session, from 1.
        int lapNumber = 0;
        /// Milliseconds.
        qint32 lapTime = 0;
        /// Milliseconds each, in the order driven; empty when the game's sectors are not known (Assetto Corsa's are
        /// not checked against the game yet).
        QList<qint32> sectorTimes;
        /// Nothing where the game does not say (Assetto Corsa).
        std::optional<bool> valid;
        /// Litres; nothing when the tank was filled during the lap.
        std::optional<double> fuelUsed;
        /// Kilometres per hour.
        double maxSpeed = 0;
        /// The means over the lap: °C and psi.
        Wheels tyreTemperatures{};
        Wheels tyrePressures{};
        /// The hottest each brake got, °C.
        Wheels brakeTemperatures{};

        [[nodiscard]] QJsonObject toJson() const;
        /// Nothing for an object that is not a lap.
        static std::optional<LapRecord> fromJson(const QJsonObject& object);
    };
} // namespace Wheelstar::Statistics
