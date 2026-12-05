// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "plugin/telemetry_packet.h"

#include "acdata/pages.h"

#include <QByteArrayView>
#include <QString>

#include <optional>

namespace Wheelstar::Telemetry
{
    /// One look at the three shared memory pages of Assetto Corsa or Assetto Corsa Competizione: what the drive and the
    /// lap statistics need of them, the same for both games, whose graphics pages differ.
    struct RacingFrame
    {
        Game game = Game::Unknown;
        AcData::Physics physics;
        AcData::Status status = AcData::Status::Off;
        AcData::SessionType session = AcData::SessionType::Unknown;
        qint32 completedLaps = 0;
        /// Milliseconds since the line was last crossed.
        qint32 currentLapTime = 0;
        /// Milliseconds; AcData::NoTime before the first lap.
        qint32 lastLapTime = AcData::NoTime;
        qint32 sectorIndex = 0;
        /// Milliseconds from the start of the lap to the end of the sector before sectorIndex: ACC writes the time
        /// since the line, not the sector's own (a capture of ACC 1.9: 83190, then 136780, in a lap of 160145).
        qint32 lastSectorTime = 0;
        /// Whether the lap is still valid; ACC only, Assetto Corsa's graphics page has no such field.
        std::optional<bool> lapValid;
        /// Metres the car has covered in the session.
        float distanceTravelled = 0;
        QString car;
        QString track;
    };

    /// The game whose pages these are. The two write the same page names, and Assetto Corsa only the first part of
    /// the physics and static pages, so the car settles it: one of ACC's (istar-acdata's table) is ACC.
    // ponytail: a car added to ACC after the table reads as Assetto Corsa; the game's process would settle it for good.
    [[nodiscard]] Game racingGame(const AcData::StaticInfo& info);

    /// The three pages as they are, or nothing when one is too short to be a page.
    [[nodiscard]] std::optional<RacingFrame> readFrame(QByteArrayView physics, QByteArrayView graphics,
                                                       QByteArrayView staticInfo);

    /// The frame as the truck plugin would have sent it, so the recorder and the drive summary take it as they are.
    /// Paused unless the game is live; what the racing games do not have (the speed limit, the wear) stays 0.
    [[nodiscard]] Packet packetFrom(const RacingFrame& frame);
} // namespace Wheelstar::Telemetry
