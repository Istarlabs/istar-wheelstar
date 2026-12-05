// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#include "telemetry/racingframe.h"

#include <QTest>

#include <cstring>

using namespace Wheelstar::Telemetry;

namespace
{
    /// A page as simshmbridge maps it: 2048 bytes, zero where the game writes nothing.
    QByteArray page()
    {
        return {2048, '\0'};
    }

    template <typename T>
    void put(QByteArray& data, qsizetype offset, T value)
    {
        std::memcpy(data.data() + offset, &value, sizeof(T));
    }

    void putText(QByteArray& data, qsizetype offset, const QString& text)
    {
        std::memcpy(data.data() + offset, text.utf16(), static_cast<std::size_t>(text.size()) * 2);
    }

    struct Pages
    {
        QByteArray physics = page();
        QByteArray graphics = page();
        QByteArray staticInfo = page();
    };

    /// The offsets are istar-acdata's (pages.h), as a capture of ACC 1.9 confirmed them.
    Pages accPages()
    {
        Pages pages;
        put(pages.physics, 0, qint32{17});
        put(pages.physics, 4, 0.75F); // gas
        put(pages.physics, 12, 40.0F); // fuel
        put(pages.physics, 16, qint32{0}); // gear: reverse
        put(pages.physics, 20, qint32{2500}); // rpm
        put(pages.physics, 24, 0.5F); // steerAngle
        put(pages.physics, 28, 36.0F); // speedKmh
        put(pages.physics, 364, 1.0F); // clutch: engaged
        put(pages.graphics, 4, qint32{2}); // status: live
        put(pages.graphics, 8, qint32{2}); // session: race
        put(pages.graphics, 132, qint32{3}); // completedLaps
        put(pages.graphics, 156, 2500.0F); // distanceTraveled
        put(pages.graphics, 1408, qint32{0}); // isValidLap
        putText(pages.staticInfo, 68, QStringLiteral("lamborghini_huracan_gt3_evo"));
        putText(pages.staticInfo, 134, QStringLiteral("nurburgring"));
        return pages;
    }
} // namespace

class RacingFrameTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void readsAnAccFrame()
    {
        const Pages pages = accPages();
        const auto frame = readFrame(pages.physics, pages.graphics, pages.staticInfo);

        QVERIFY(frame.has_value());
        QCOMPARE(frame->game, Game::AssettoCorsaCompetizione);
        QCOMPARE(frame->car, QStringLiteral("lamborghini_huracan_gt3_evo"));
        QCOMPARE(frame->track, QStringLiteral("nurburgring"));
        QCOMPARE(frame->status, AcData::Status::Live);
        QCOMPARE(frame->session, AcData::SessionType::Race);
        QCOMPARE(frame->completedLaps, 3);
        QCOMPARE(frame->lapValid, std::optional<bool>(false));
    }

    void aCarOutsideAccsTableIsAssettoCorsa()
    {
        Pages pages = accPages();
        putText(pages.staticInfo, 68, QStringLiteral("ks_ferrari_488_gt3"));

        const auto frame = readFrame(pages.physics, pages.graphics, pages.staticInfo);

        QVERIFY(frame.has_value());
        QCOMPARE(frame->game, Game::AssettoCorsa);
        // Assetto Corsa's graphics page has no isValidLap.
        QVERIFY(!frame->lapValid.has_value());
    }

    void aMissingPageIsNoFrame()
    {
        const Pages pages = accPages();
        QVERIFY(!readFrame(pages.physics, {}, pages.staticInfo).has_value());
        QVERIFY(!readFrame(pages.physics.left(100), pages.graphics, pages.staticInfo).has_value());
    }

    void translatesToThePluginsPacket()
    {
        const Pages pages = accPages();
        const Packet packet = packetFrom(*readFrame(pages.physics, pages.graphics, pages.staticInfo));

        QCOMPARE(packet.game, Game::AssettoCorsaCompetizione);
        QCOMPARE(packet.paused, 0);
        QCOMPARE(packet.speed, 10.0F); // 36 km/h
        QCOMPARE(packet.gear, -1);
        QCOMPARE(packet.engineRpm, 2500.0F);
        QCOMPARE(packet.steering, 0.5F);
        QCOMPARE(packet.throttle, 0.75F);
        QCOMPARE(packet.clutch, 0.0F); // engaged is the pedal released
        QCOMPARE(packet.fuel, 40.0F);
        QCOMPARE(packet.odometer, 2.5F);
    }

    void anythingButLiveIsPaused()
    {
        Pages pages = accPages();
        put(pages.graphics, 4, qint32{3}); // status: pause

        QCOMPARE(packetFrom(*readFrame(pages.physics, pages.graphics, pages.staticInfo)).paused, 1);
    }
};

QTEST_GUILESS_MAIN(RacingFrameTest)
#include "racingframetest.moc"
