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
        m_receiver.start();
    }

    bool TelemetryController::pluginInstalled() const
    {
        return m_pluginInstalled;
    }

    bool TelemetryController::active() const
    {
        return m_receiver.isActive();
    }

    QString TelemetryController::game() const
    {
        return gameName(m_receiver.game());
    }

    double TelemetryController::speed() const
    {
        return m_receiver.speedKilometresPerHour();
    }

    int TelemetryController::gear() const
    {
        return m_receiver.gear();
    }
} // namespace Wheelstar::Ui
