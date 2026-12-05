// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/telemetrycontroller.h"
#include "ui/gametext.h"

namespace Wheelstar::Ui
{
    TelemetryController::TelemetryController(QObject* parent) : QObject(parent)
    {
        connect(&m_receiver, &Telemetry::TelemetryReceiver::changed, this, &TelemetryController::changed);
        connect(&m_receiver, &Telemetry::TelemetryReceiver::packetReceived, &m_recorder,
                &Statistics::SessionRecorder::add);
        connect(&m_recorder, &Statistics::SessionRecorder::sessionFinished, this,
                &TelemetryController::sessionFinished);
        connect(&m_receiver, &Telemetry::TelemetryReceiver::eventReceived, this, &TelemetryController::eventReceived);
        // The racing games feed the same recorder: one game runs at a time.
        connect(&m_racing, &Telemetry::SharedMemoryReader::changed, this, &TelemetryController::changed);
        connect(&m_racing, &Telemetry::SharedMemoryReader::packetReceived, &m_recorder,
                &Statistics::SessionRecorder::add);
        connect(&m_racing, &Telemetry::SharedMemoryReader::lapCompleted, this, &TelemetryController::lapFinished);
        m_receiver.start();
    }

    bool TelemetryController::pluginInstalled() const
    {
        return m_pluginInstalled;
    }

    bool TelemetryController::racingPagesSeen() const
    {
        return m_racing.pagesSeen();
    }

    bool TelemetryController::active() const
    {
        return m_receiver.isActive() || m_racing.isActive();
    }

    QString TelemetryController::game() const
    {
        return gameName(m_racing.isActive() ? m_racing.game() : m_receiver.game());
    }

    double TelemetryController::speed() const
    {
        return m_racing.isActive() ? m_racing.speedKilometresPerHour() : m_receiver.speedKilometresPerHour();
    }

    int TelemetryController::gear() const
    {
        return m_racing.isActive() ? m_racing.gear() : m_receiver.gear();
    }
} // namespace Wheelstar::Ui
