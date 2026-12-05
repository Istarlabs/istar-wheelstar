// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "statistics/laprecord.h"
#include "telemetry/racingframe.h"

#include <optional>

namespace Wheelstar::Statistics
{
    /// Turns the frames of a racing game into its completed laps. Pure: the caller says when a frame was seen.
    ///
    /// What a capture of ACC 1.9 showed, and this follows: the lap timer (currentLapTime) starts again at every
    /// crossing of the line, but only a crossing that raises completedLaps ends a lap - the out lap from the pits
    /// crosses it without. lastLapTime is then the lap's time. isValidLap returns to 1 at every crossing, so a lap is
    /// valid only if it stayed so throughout.
    class LapTracker
    {
    public:
        /// Feeds one frame; the lap it completed, if it did.
        std::optional<LapRecord> add(const Telemetry::RacingFrame& frame, const QDateTime& now);

    private:
        /// What is gathered over the lap being driven.
        struct Running
        {
            QList<qint32> splits;
            bool valid = true;
            std::optional<double> fuelAtStart;
            double fuelAtEnd = 0;
            bool refuelled = false;
            double maxSpeed = 0;
            LapRecord::Wheels tyreTemperatureSum{};
            LapRecord::Wheels tyrePressureSum{};
            LapRecord::Wheels brakeTemperatureMax{};
            int samples = 0;
        };

        void gather(const Telemetry::RacingFrame& frame);
        [[nodiscard]] LapRecord finish(const Telemetry::RacingFrame& frame, const Running& lap,
                                       const QDateTime& now) const;

        Running m_running;
        /// The lap that ended at the last crossing, until completedLaps says whether it counted.
        std::optional<Running> m_crossed;
        QDateTime m_crossedAt;
        /// When completedLaps last rose; it may come a frame before the crossing as well as after it.
        std::optional<QDateTime> m_countedAt;
        std::optional<Telemetry::RacingFrame> m_previous;
    };
} // namespace Wheelstar::Statistics
