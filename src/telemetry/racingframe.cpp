// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#include "telemetry/racingframe.h"

#include "acdata/cars.h"
#include "acdata/parser.h"

namespace Wheelstar::Telemetry
{
    Game racingGame(const AcData::StaticInfo& info)
    {
        return AcData::accCar(AcData::text(info.carModel)) ? Game::AssettoCorsaCompetizione : Game::AssettoCorsa;
    }

    std::optional<RacingFrame> readFrame(QByteArrayView physics, QByteArrayView graphics, QByteArrayView staticInfo)
    {
        // Assetto Corsa's static page is the shorter one, so it is read as such first, only to learn the car.
        const auto info = AcData::parseStaticInfo(staticInfo, AcData::Game::AssettoCorsa);

        if (!info)
        {
            return std::nullopt;
        }

        RacingFrame frame;
        frame.game = racingGame(*info);
        frame.car = AcData::text(info->carModel);
        frame.track = AcData::text(info->track);

        const bool acc = frame.game == Game::AssettoCorsaCompetizione;
        const auto parsedPhysics =
            AcData::parsePhysics(physics, acc ? AcData::Game::AssettoCorsaCompetizione : AcData::Game::AssettoCorsa);

        if (!parsedPhysics)
        {
            return std::nullopt;
        }

        frame.physics = *parsedPhysics;

        // The two graphics pages share their start, up to the fields read here except isValidLap.
        const auto fill = [&frame](const auto& page)
        {
            frame.status = page.status;
            frame.session = page.session;
            frame.completedLaps = page.completedLaps;
            frame.currentLapTime = page.iCurrentTime;
            frame.lastLapTime = page.iLastTime;
            frame.sectorIndex = page.currentSectorIndex;
            frame.lastSectorTime = page.lastSectorTime;
            frame.distanceTravelled = page.distanceTraveled;
        };

        if (acc)
        {
            const auto page = AcData::parseAccGraphics(graphics);

            if (!page)
            {
                return std::nullopt;
            }

            fill(*page);
            frame.lapValid = page->isValidLap != 0;
        }
        else
        {
            const auto page = AcData::parseAcGraphics(graphics);

            if (!page)
            {
                return std::nullopt;
            }

            fill(*page);
        }

        return frame;
    }

    Packet packetFrom(const RacingFrame& frame)
    {
        const AcData::Physics& physics = frame.physics;

        Packet packet;
        packet.game = frame.game;
        packet.paused = frame.status == AcData::Status::Live ? 0 : 1;
        // Kilometres per hour to metres per second: 1000 metres to the kilometre over 3600 seconds to the hour.
        packet.speed = physics.speedKmh / 3.6F;
        packet.engineRpm = static_cast<float>(physics.rpm);
        // The games count 0 reverse, 1 neutral, 2 first; the packet counts -1, 0, 1.
        packet.gear = physics.gear - 1;
        // Positive turns the car left in ACC 1.9: the world velocity turns towards -x while it is positive, which in
        // the games' Direct3D axes (x right, z ahead) is left. The trucks count the same way.
        packet.steering = physics.steerAngle;
        packet.throttle = physics.gas;
        packet.brake = physics.brake;
        // The games give the clutch's engagement, 1 with the pedal released; the packet has the pedal's travel.
        packet.clutch = 1.0F - physics.clutch;
        packet.fuel = physics.fuel;
        // Metres to kilometres. It starts again at 0 with every session, which the summary takes as a fall that adds
        // nothing.
        packet.odometer = frame.distanceTravelled / 1000.0F;
        return packet;
    }
} // namespace Wheelstar::Telemetry
