// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "statistics/sessionrecorder.h"
#include "telemetry/sharedmemoryreader.h"
#include "telemetry/telemetryreceiver.h"

#include <QObject>
#include <QtQml/qqmlregistration.h>

namespace Wheelstar::Ui
{
    /// What the games report, live, and the drives recorded from it: the telemetry plugin in Euro Truck Simulator 2 /
    /// American Truck Simulator, and the shared memory of Assetto Corsa / Assetto Corsa Competizione, with their laps.
    /// `Wheelstar.telemetry` in QML; the controller hands the drives, the laps and the game's events on to the
    /// statistics.
    class TelemetryController : public QObject
    {
        Q_OBJECT
        QML_ELEMENT
        QML_UNCREATABLE("Owned by the Wheelstar singleton, as Wheelstar.telemetry")

        /// Whether the plugin is installed: its package brings the istar-wheelstar-ets2-plugin command. Without it,
        /// the pages about the games have nothing to show.
        Q_PROPERTY(bool pluginInstalled MEMBER m_pluginInstalled CONSTANT)
        /// Whether the racing games' shared memory pages were there since the start: their bridge is set up.
        Q_PROPERTY(bool racingPagesSeen READ racingPagesSeen NOTIFY changed)
        /// Whether a game is sending; the other properties are only meaningful while it is.
        Q_PROPERTY(bool active READ active NOTIFY changed)
        Q_PROPERTY(QString game READ game NOTIFY changed)
        /// Kilometres per hour.
        Q_PROPERTY(double speed READ speed NOTIFY changed)
        /// Positive forward, 0 neutral, negative reverse.
        Q_PROPERTY(int gear READ gear NOTIFY changed)

    public:
        /// Starts listening for the plugin.
        explicit TelemetryController(QObject* parent = nullptr);

        [[nodiscard]] bool pluginInstalled() const;
        [[nodiscard]] bool racingPagesSeen() const;
        [[nodiscard]] bool active() const;
        [[nodiscard]] QString game() const;
        [[nodiscard]] double speed() const;
        [[nodiscard]] int gear() const;

    Q_SIGNALS:
        void changed();
        /// A drive the recorder put together from the packets, once it is over.
        void sessionFinished(const Statistics::SessionSummary& summary);
        /// A job, a fine, a toll or a ferry the game reported.
        void eventReceived(const Telemetry::Event& event);
        /// A lap a racing game completed.
        void lapFinished(const Statistics::LapRecord& lap);

    private:
        Telemetry::TelemetryReceiver m_receiver;
        Telemetry::SharedMemoryReader m_racing;
        Statistics::SessionRecorder m_recorder;
        // ponytail: looked up once at start; installing the plugin while the application runs needs a restart.
        const bool m_pluginInstalled = Telemetry::pluginInstalled();
    };
} // namespace Wheelstar::Ui
