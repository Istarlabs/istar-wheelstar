// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#include "statistics/laptracker.h"

#include <algorithm>
#include <cstdlib>

namespace Wheelstar::Statistics
{
    namespace
    {
        /// The line crossing (the lap timer starting again) and the lap count rising belong to one lap when they are
        /// this close: a capture of ACC 1.9 has them one frame apart. A crossing without the count rising (the out lap)
        /// is then long gone when the next one comes.
        constexpr qint64 SameCrossingMilliseconds = 2000;

        /// The tank rising by more than this many litres within a lap is refuelling, and the lap's consumption is
        /// unknown. A full tank sloshing moves the gauge by far less.
        constexpr double RefuelLitres = 0.5;
    } // namespace

    std::optional<LapRecord> LapTracker::add(const Telemetry::RacingFrame& frame, const QDateTime& now)
    {
        if (frame.status == AcData::Status::Off)
        {
            *this = LapTracker{};
            return std::nullopt;
        }

        // A replay or the pause menu is not driving; what was gathered waits for the drive to go on.
        if (frame.status != AcData::Status::Live)
        {
            return std::nullopt;
        }

        if (m_previous &&
            (frame.completedLaps < m_previous->completedLaps || frame.car != m_previous->car ||
             frame.track != m_previous->track))
        {
            // A new session, or another car or track: nothing gathered belongs to it.
            *this = LapTracker{};
        }

        if (m_previous && frame.currentLapTime < m_previous->currentLapTime)
        {
            m_crossed = m_running;
            m_crossedAt = now;
            m_running = Running{};
        }

        if (m_previous && frame.completedLaps > m_previous->completedLaps)
        {
            m_countedAt = now;
        }

        gather(frame);

        std::optional<LapRecord> lap;

        if (m_crossed && m_countedAt && std::abs(m_crossedAt.msecsTo(*m_countedAt)) <= SameCrossingMilliseconds &&
            frame.lastLapTime > 0 && frame.lastLapTime != AcData::NoTime)
        {
            lap = finish(frame, *m_crossed, now);
            m_crossed.reset();
            m_countedAt.reset();
        }

        m_previous = frame;
        return lap;
    }

    void LapTracker::gather(const Telemetry::RacingFrame& frame)
    {
        const AcData::Physics& physics = frame.physics;
        Running& lap = m_running;

        if (m_previous && frame.sectorIndex != m_previous->sectorIndex && frame.sectorIndex > 0)
        {
            lap.splits.append(frame.lastSectorTime);
        }

        if (frame.lapValid && !*frame.lapValid)
        {
            lap.valid = false;
        }

        const double fuel = physics.fuel;

        if (!lap.fuelAtStart)
        {
            lap.fuelAtStart = fuel;
        }
        else if (fuel > lap.fuelAtEnd + RefuelLitres)
        {
            lap.refuelled = true;
        }

        lap.fuelAtEnd = fuel;
        lap.maxSpeed = std::max(lap.maxSpeed, static_cast<double>(physics.speedKmh));

        for (std::size_t wheel = 0; wheel < 4; ++wheel)
        {
            lap.tyreTemperatureSum.at(wheel) += physics.tyreCoreTemp.at(wheel);
            lap.tyrePressureSum.at(wheel) += physics.wheelPressure.at(wheel);
            lap.brakeTemperatureMax.at(wheel) =
                std::max(lap.brakeTemperatureMax.at(wheel), static_cast<double>(physics.brakeTemp.at(wheel)));
        }

        ++lap.samples;
    }

    LapRecord LapTracker::finish(const Telemetry::RacingFrame& frame, const Running& lap, const QDateTime& now) const
    {
        LapRecord record;
        record.game = frame.game;
        record.car = frame.car;
        record.track = frame.track;
        record.sessionType = static_cast<int>(frame.session);
        record.finishedAt = now;
        record.lapNumber = frame.completedLaps;
        record.lapTime = frame.lastLapTime;
        record.maxSpeed = lap.maxSpeed;
        record.brakeTemperatures = lap.brakeTemperatureMax;

        if (lap.samples > 0)
        {
            for (std::size_t wheel = 0; wheel < 4; ++wheel)
            {
                record.tyreTemperatures.at(wheel) = lap.tyreTemperatureSum.at(wheel) / lap.samples;
                record.tyrePressures.at(wheel) = lap.tyrePressureSum.at(wheel) / lap.samples;
            }
        }

        if (lap.fuelAtStart && !lap.refuelled)
        {
            record.fuelUsed = std::max(0.0, *lap.fuelAtStart - lap.fuelAtEnd);
        }

        // Only ACC says whether a lap is valid, and only ACC's sector times are checked against the game.
        if (frame.lapValid)
        {
            record.valid = lap.valid;

            // The splits are times since the line; each sector is what lies between two of them. A split missed (a
            // frame dropped at the sector's end) or out of order leaves the sectors unknown rather than wrong.
            const bool ordered = !lap.splits.isEmpty() && std::ranges::is_sorted(lap.splits) &&
                lap.splits.front() > 0 && lap.splits.back() < record.lapTime;

            if (ordered)
            {
                qint32 start = 0;

                for (const qint32 split : lap.splits)
                {
                    record.sectorTimes.append(split - start);
                    start = split;
                }

                record.sectorTimes.append(record.lapTime - start);
            }
        }

        return record;
    }
} // namespace Wheelstar::Statistics
