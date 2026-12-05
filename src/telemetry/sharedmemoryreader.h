// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "statistics/laptracker.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

namespace Wheelstar::Telemetry
{
    /// Reads the shared memory of Assetto Corsa and Assetto Corsa Competizione, which a bridge in the game's Proton
    /// prefix (simshmbridge) makes files under /dev/shm, and says what TelemetryReceiver says for the truck games.
    class SharedMemoryReader : public QObject
    {
        Q_OBJECT

    public:
        /// Looks for the pages in `directory`, from now on.
        explicit SharedMemoryReader(QString directory = QStringLiteral("/dev/shm"), QObject* parent = nullptr);

        /// The game is live: frames arrive and it is not paused.
        [[nodiscard]] bool isActive() const;
        /// Whether the pages were there at any time since the start: the bridge is set up.
        [[nodiscard]] bool pagesSeen() const;
        [[nodiscard]] Game game() const;
        [[nodiscard]] double speedKilometresPerHour() const;
        /// Positive forward, 0 neutral, negative reverse.
        [[nodiscard]] int gear() const;

    Q_SIGNALS:
        /// Every new frame, as the truck plugin's packet; the last one says `closing` when the game left the session.
        void packetReceived(const Wheelstar::Telemetry::Packet& packet);
        /// A lap was completed.
        void lapCompleted(const Wheelstar::Statistics::LapRecord& lap);
        /// A frame arrived, or the game stopped writing.
        void changed();

    private:
        void poll();

        QString m_directory;
        QTimer m_timer;
        /// Since the physics page last changed: the game writes it hundreds of times a second while it runs.
        QElapsedTimer m_sinceChange;
        Statistics::LapTracker m_laps;
        Packet m_packet;
        qint32 m_physicsPacket = -1;
        bool m_active = false;
        bool m_live = false;
        bool m_pagesSeen = false;
    };
} // namespace Wheelstar::Telemetry
