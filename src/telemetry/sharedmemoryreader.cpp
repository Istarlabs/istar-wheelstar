// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#include "telemetry/sharedmemoryreader.h"

#include <QFile>

#include <utility>

using namespace std::chrono_literals;

namespace Wheelstar::Telemetry
{
    namespace
    {
        /// simshmbridge maps each page as a file of this size; the games' pages are smaller (800, 1588, 784 bytes).
        constexpr qint64 PageFileSize = 2048;

        /// While the pages are there, about the rate the truck plugin sends at (a packet per frame, some 60 a
        /// second), so the drive summary's thresholds hold for both. Without them, once a second is enough to notice
        /// the bridge coming up.
        constexpr auto ReadInterval = 16ms;
        constexpr auto LookInterval = 1s;

        /// The physics page standing still this long is a game that is gone without saying so (crashed, killed):
        /// the bridge's files stay behind with the last frame in them.
        constexpr qint64 SilentMilliseconds = 3000;

        QByteArray readPage(const QString& path)
        {
            QFile file(path);

            if (!file.open(QIODevice::ReadOnly))
            {
                return {};
            }

            return file.read(PageFileSize);
        }
    } // namespace

    SharedMemoryReader::SharedMemoryReader(QString directory, QObject* parent)
        : QObject(parent), m_directory(std::move(directory))
    {
        connect(&m_timer, &QTimer::timeout, this, &SharedMemoryReader::poll);
        m_timer.start(LookInterval);
    }

    bool SharedMemoryReader::isActive() const
    {
        return m_active;
    }

    bool SharedMemoryReader::pagesSeen() const
    {
        return m_pagesSeen;
    }

    Game SharedMemoryReader::game() const
    {
        return m_packet.game;
    }

    double SharedMemoryReader::speedKilometresPerHour() const
    {
        // Metres per second to kilometres per hour: 3600 seconds to the hour over 1000 metres to the kilometre.
        return static_cast<double>(m_packet.speed) * 3.6;
    }

    int SharedMemoryReader::gear() const
    {
        return m_packet.gear;
    }

    void SharedMemoryReader::poll()
    {
        const auto path = [this](const char* name) { return m_directory + u'/' + QLatin1StringView(name); };
        const auto frame = readFrame(readPage(path(AcData::PhysicsPageName)), readPage(path(AcData::GraphicsPageName)),
                                     readPage(path(AcData::StaticPageName)));

        if (!frame)
        {
            m_timer.setInterval(LookInterval);
            return;
        }

        if (!m_pagesSeen)
        {
            m_pagesSeen = true;
            Q_EMIT changed();
        }

        m_timer.setInterval(ReadInterval);

        // The game left the session (the main menu, or it is closing): the drive is over.
        if (frame->status == AcData::Status::Off)
        {
            m_laps.add(*frame, QDateTime::currentDateTimeUtc());

            if (m_live)
            {
                m_live = false;
                m_active = false;
                Packet closing = m_packet;
                closing.closing = 1;
                Q_EMIT packetReceived(closing);
                Q_EMIT changed();
            }

            return;
        }

        if (frame->physics.packetId == m_physicsPacket)
        {
            if (m_active && m_sinceChange.isValid() && m_sinceChange.elapsed() > SilentMilliseconds)
            {
                m_active = false;
                Q_EMIT changed();
            }

            return;
        }

        m_physicsPacket = frame->physics.packetId;
        m_sinceChange.restart();
        m_live = true;
        m_packet = packetFrom(*frame);
        m_active = m_packet.paused == 0;
        Q_EMIT packetReceived(m_packet);
        Q_EMIT changed();

        if (const auto lap = m_laps.add(*frame, QDateTime::currentDateTimeUtc()))
        {
            Q_EMIT lapCompleted(*lap);
        }
    }
} // namespace Wheelstar::Telemetry
