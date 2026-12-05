// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#include "statistics/laptracker.h"

#include <QTest>

using namespace Wheelstar::Statistics;
using Wheelstar::Telemetry::Game;
using Wheelstar::Telemetry::RacingFrame;

namespace
{
    /// Feeds frames a sixtieth of a second apart, as the reader reads them, and keeps the laps that came out.
    class Drive
    {
    public:
        Drive()
        {
            m_frame.game = Game::AssettoCorsaCompetizione;
            m_frame.status = AcData::Status::Live;
            m_frame.session = AcData::SessionType::Practice;
            m_frame.car = QStringLiteral("lamborghini_huracan_gt3_evo");
            m_frame.track = QStringLiteral("nurburgring");
            m_frame.lapValid = true;
            m_frame.physics.fuel = 60;
        }

        RacingFrame& frame()
        {
            return m_frame;
        }

        /// One frame as it stands now.
        void step()
        {
            m_now = m_now.addMSecs(16);

            if (const auto lap = m_tracker.add(m_frame, m_now))
            {
                m_laps.append(*lap);
            }
        }

        /// Drives `milliseconds` on the lap timer, `frames` frames of it.
        void drive(qint32 milliseconds, int frames = 10)
        {
            for (int i = 0; i < frames; ++i)
            {
                m_frame.currentLapTime += milliseconds / frames;
                step();
            }
        }

        /// The end of a sector, `split` milliseconds after the line.
        void endSector(qint32 split)
        {
            m_frame.lastSectorTime = split;
            ++m_frame.sectorIndex;
            step();
        }

        /// Crosses the line: the timer starts again; the lap counts if `counted`, its time then lastLapTime.
        void cross(bool counted, qint32 lapTime = 0, bool countFirst = false)
        {
            const auto count = [&]
            {
                if (counted)
                {
                    ++m_frame.completedLaps;
                    m_frame.lastLapTime = lapTime;
                }
            };

            if (countFirst)
            {
                count();
                step();
            }

            m_frame.currentLapTime = 7;
            m_frame.sectorIndex = 0;
            m_frame.lastSectorTime = 0;
            // ACC makes the new lap valid again at the line; Assetto Corsa does not say.
            if (m_frame.lapValid)
            {
                m_frame.lapValid = true;
            }
            step();

            if (!countFirst)
            {
                count();
                step();
            }
        }

        [[nodiscard]] const QList<LapRecord>& laps() const
        {
            return m_laps;
        }

    private:
        QList<LapRecord> m_laps;
        RacingFrame m_frame;
        LapTracker m_tracker;
        QDateTime m_now = QDateTime(QDate(2026, 12, 5), QTime(21, 0), QTimeZone::UTC);
    };
} // namespace

class LapTrackerTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void theOutLapIsNoLapAndTheNextOneIs()
    {
        Drive drive;
        drive.frame().lastLapTime = AcData::NoTime;
        drive.drive(100000);
        // Out of the pits and over the line: the timer starts again, the count does not rise.
        drive.cross(false);
        QVERIFY(drive.laps().isEmpty());

        drive.drive(83000);
        drive.endSector(83190);
        drive.drive(53000);
        drive.endSector(136780);
        drive.drive(23000);
        drive.cross(true, 160145);

        QCOMPARE(drive.laps().size(), 1);
        const LapRecord& lap = drive.laps().first();
        QCOMPARE(lap.lapNumber, 1);
        QCOMPARE(lap.lapTime, 160145);
        QCOMPARE(lap.sectorTimes, (QList<qint32>{83190, 53590, 23365}));
        QCOMPARE(lap.valid, std::optional<bool>(true));
        QCOMPARE(lap.car, QStringLiteral("lamborghini_huracan_gt3_evo"));
        QCOMPARE(lap.sessionType, 0);
    }

    void theCountMayRiseBeforeTheTimerStartsAgain()
    {
        Drive drive;
        drive.drive(100000);
        drive.endSector(40000);
        drive.endSector(80000);
        drive.drive(20000);
        drive.cross(true, 120000, true);

        QCOMPARE(drive.laps().size(), 1);
        QCOMPARE(drive.laps().first().sectorTimes, (QList<qint32>{40000, 40000, 40000}));
    }

    void aLapInvalidOnceStaysInvalid()
    {
        Drive drive;
        drive.drive(30000);
        drive.frame().lapValid = false;
        drive.drive(30000);
        drive.cross(true, 60000);
        drive.drive(60000);
        drive.cross(true, 60500);

        QCOMPARE(drive.laps().size(), 2);
        QCOMPARE(drive.laps().at(0).valid, std::optional<bool>(false));
        QCOMPARE(drive.laps().at(1).valid, std::optional<bool>(true));
    }

    void fuelIsWhatTheLapBurnt()
    {
        Drive drive;
        drive.drive(30000);
        drive.frame().physics.fuel = 57.5F;
        drive.drive(30000);
        drive.cross(true, 60000);

        QCOMPARE(drive.laps().first().fuelUsed, std::optional<double>(2.5));
    }

    void refuellingLeavesTheConsumptionUnknown()
    {
        Drive drive;
        drive.frame().physics.fuel = 10;
        drive.drive(30000);
        drive.frame().physics.fuel = 80;
        drive.drive(30000);
        drive.cross(true, 60000);

        QVERIFY(!drive.laps().first().fuelUsed.has_value());
    }

    void aMissedSplitLeavesTheSectorsUnknown()
    {
        Drive drive;
        drive.drive(30000);
        // A split later than the lap: a frame of the sector's end was missed and this one is stale.
        drive.endSector(70000);
        drive.drive(30000);
        drive.cross(true, 60000);

        QVERIFY(drive.laps().first().sectorTimes.isEmpty());
    }

    void assettoCorsaSaysNeitherValidityNorSectors()
    {
        Drive drive;
        drive.frame().game = Game::AssettoCorsa;
        drive.frame().lapValid.reset();
        drive.drive(30000);
        drive.endSector(30000);
        drive.drive(30000);
        drive.cross(true, 60000);

        QCOMPARE(drive.laps().size(), 1);
        QVERIFY(!drive.laps().first().valid.has_value());
        QVERIFY(drive.laps().first().sectorTimes.isEmpty());
    }

    void aPauseIsNotDriving()
    {
        Drive drive;
        drive.drive(30000);
        drive.frame().status = AcData::Status::Pause;
        drive.frame().physics.speedKmh = 400;
        drive.drive(0, 5);
        drive.frame().status = AcData::Status::Live;
        drive.frame().physics.speedKmh = 200;
        drive.drive(30000);
        drive.cross(true, 60000);

        QCOMPARE(drive.laps().first().maxSpeed, 200.0);
    }

    void leavingTheSessionForgetsTheLap()
    {
        Drive drive;
        drive.drive(30000);
        drive.cross(false);
        drive.drive(30000);
        drive.frame().status = AcData::Status::Off;
        drive.step();
        // Back in a new session, whose first crossing counts lap 1 of its own.
        drive.frame().status = AcData::Status::Live;
        drive.frame().completedLaps = 0;
        drive.frame().currentLapTime = 0;
        drive.drive(60000);
        drive.cross(true, 61000);

        QCOMPARE(drive.laps().size(), 1);
        QCOMPARE(drive.laps().first().lapTime, 61000);
    }

    void aLapSurvivesBeingKeptForLater()
    {
        LapRecord lap;
        lap.game = Game::AssettoCorsaCompetizione;
        lap.car = QStringLiteral("ferrari_488_gt3");
        lap.track = QStringLiteral("monza");
        lap.sessionType = 2;
        lap.finishedAt = QDateTime(QDate(2026, 12, 5), QTime(21, 0, 1, 250), QTimeZone::UTC);
        lap.lapNumber = 4;
        lap.lapTime = 107345;
        lap.sectorTimes = {35000, 37000, 35345};
        lap.valid = false;
        lap.maxSpeed = 271.5;
        lap.tyreTemperatures = {85, 86, 90, 91};

        const auto read = LapRecord::fromJson(lap.toJson());

        QVERIFY(read.has_value());
        QCOMPARE(read->finishedAt, lap.finishedAt);
        QCOMPARE(read->sectorTimes, lap.sectorTimes);
        QCOMPARE(read->valid, lap.valid);
        QVERIFY(!read->fuelUsed.has_value());
        QCOMPARE(read->tyreTemperatures, lap.tyreTemperatures);
        QVERIFY(!LapRecord::fromJson(QJsonObject{{QStringLiteral("record"), QStringLiteral("event")}}).has_value());
    }
};

QTEST_GUILESS_MAIN(LapTrackerTest)
#include "laptrackertest.moc"
