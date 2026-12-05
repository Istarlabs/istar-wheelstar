// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#include "statistics/laprecord.h"

#include <QJsonArray>

using namespace Qt::StringLiterals;

namespace Wheelstar::Statistics
{
    namespace
    {
        QJsonArray wheelsToJson(const LapRecord::Wheels& wheels)
        {
            QJsonArray array;

            for (const double wheel : wheels)
            {
                array.append(wheel);
            }

            return array;
        }

        LapRecord::Wheels wheelsFromJson(const QJsonValue& value)
        {
            const QJsonArray array = value.toArray();
            LapRecord::Wheels wheels{};

            for (qsizetype i = 0; i < std::min<qsizetype>(array.size(), 4); ++i)
            {
                wheels.at(static_cast<std::size_t>(i)) = array.at(i).toDouble();
            }

            return wheels;
        }
    } // namespace

    QJsonObject LapRecord::toJson() const
    {
        QJsonArray sectors;

        for (const qint32 sector : sectorTimes)
        {
            sectors.append(sector);
        }

        return {
            {u"record"_s, u"lap"_s},
            {u"game"_s, static_cast<int>(game)},
            {u"car"_s, car},
            {u"track"_s, track},
            {u"sessionType"_s, sessionType},
            {u"finishedAt"_s, finishedAt.toString(Qt::ISODateWithMs)},
            {u"lapNumber"_s, lapNumber},
            {u"lapTime"_s, lapTime},
            {u"sectorTimes"_s, sectors},
            {u"valid"_s, valid ? QJsonValue(*valid) : QJsonValue()},
            {u"fuelUsed"_s, fuelUsed ? QJsonValue(*fuelUsed) : QJsonValue()},
            {u"maxSpeed"_s, maxSpeed},
            {u"tyreTemperatures"_s, wheelsToJson(tyreTemperatures)},
            {u"tyrePressures"_s, wheelsToJson(tyrePressures)},
            {u"brakeTemperatures"_s, wheelsToJson(brakeTemperatures)},
        };
    }

    std::optional<LapRecord> LapRecord::fromJson(const QJsonObject& object)
    {
        if (object.value(u"record"_s).toString() != "lap"_L1)
        {
            return std::nullopt;
        }

        LapRecord lap;
        lap.game = static_cast<Telemetry::Game>(object.value(u"game"_s).toInt());
        lap.car = object.value(u"car"_s).toString();
        lap.track = object.value(u"track"_s).toString();
        lap.sessionType = object.value(u"sessionType"_s).toInt(-1);
        lap.finishedAt = QDateTime::fromString(object.value(u"finishedAt"_s).toString(), Qt::ISODateWithMs);
        lap.lapNumber = object.value(u"lapNumber"_s).toInt();
        lap.lapTime = object.value(u"lapTime"_s).toInt();

        for (const auto& sector : object.value(u"sectorTimes"_s).toArray())
        {
            lap.sectorTimes.append(sector.toInt());
        }

        if (const QJsonValue valid = object.value(u"valid"_s); valid.isBool())
        {
            lap.valid = valid.toBool();
        }

        if (const QJsonValue fuel = object.value(u"fuelUsed"_s); fuel.isDouble())
        {
            lap.fuelUsed = fuel.toDouble();
        }

        lap.maxSpeed = object.value(u"maxSpeed"_s).toDouble();
        lap.tyreTemperatures = wheelsFromJson(object.value(u"tyreTemperatures"_s));
        lap.tyrePressures = wheelsFromJson(object.value(u"tyrePressures"_s));
        lap.brakeTemperatures = wheelsFromJson(object.value(u"brakeTemperatures"_s));
        return lap;
    }
} // namespace Wheelstar::Statistics
