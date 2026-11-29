// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "hardwaretest/testanalysis.h"

#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QVariant>
#include <QtQml/qqmlregistration.h>

#include <memory>
#include <optional>

namespace Wheelstar::Device
{
    class WheelDevice;
} // namespace Wheelstar::Device

namespace Wheelstar::HardwareTest
{
    class FfbTest;
} // namespace Wheelstar::HardwareTest

namespace Wheelstar::Ui
{
    /// The force feedback tests of the Tests page: the three runs one after another, each started from a prompt, and
    /// the report they add up to - or one imported from a CSV file. `Wheelstar.tests` in QML; the controller hands it
    /// the wheel and what the wheel does while a test runs.
    class TestController : public QObject
    {
        Q_OBJECT
        QML_NAMED_ELEMENT(WheelTests)
        QML_UNCREATABLE("Owned by the Wheelstar singleton, as Wheelstar.tests")

        Q_PROPERTY(Stage stage READ stage NOTIFY changed)
        Q_PROPERTY(bool hasReport READ hasReport NOTIFY changed)
        Q_PROPERTY(QVariantMap results READ results NOTIFY changed)

    public:
        enum class Stage
        {
            Idle,
            MinimumForcePrompt,
            MinimumForceReady,
            MinimumForceRunning,
            LinearityPrompt,
            StepPrompt,
            Running,
            Results,
        };
        Q_ENUM(Stage)

        explicit TestController(QObject* parent = nullptr);
        ~TestController() override;

        TestController(const TestController&) = delete;
        TestController& operator=(const TestController&) = delete;
        TestController(TestController&&) = delete;
        TestController& operator=(TestController&&) = delete;

        /// The wheel the tests run on; none while no wheel is attached. A test running on the previous one is
        /// cancelled.
        void setDevice(Device::WheelDevice* device);

        /// What the wheel reports while a test runs; nothing happens without one.
        void steeringSample(double position, qint64 timestamp);
        void buttonPressed();

        [[nodiscard]] Stage stage() const;
        [[nodiscard]] bool hasReport() const;
        [[nodiscard]] QVariantMap results() const;

        Q_INVOKABLE void start();
        Q_INVOKABLE void run();
        Q_INVOKABLE void previous();
        Q_INVOKABLE void importReport(const QUrl& file);
        Q_INVOKABLE void exportReport(const QUrl& file);
        Q_INVOKABLE [[nodiscard]] QString defaultReportName() const;
        /// One of the three result charts - 0 linearity, 1 step position and velocity, 2 acceleration - as
        /// {duration, left: {from, to, series: [{name, color, values}]}, right: {...}}, every line sampled at the
        /// same evenly spaced times over `duration` seconds.
        Q_INVOKABLE [[nodiscard]] QVariantMap chartData(int index) const;

    Q_SIGNALS:
        void changed();
        /// For the application's message dialog, as Wheelstar's own message().
        void message(const QString& title, const QString& text, bool error);

    private:
        void onFinished(bool succeeded, const QString& error);
        void cancel();

        QPointer<Device::WheelDevice> m_device;
        std::unique_ptr<HardwareTest::FfbTest> m_test;
        Stage m_stage = Stage::Idle;
        /// The prompt the running test was started from, to return to when it fails.
        Stage m_promptStage = Stage::Idle;
        std::optional<HardwareTest::TestAnalysis::Report> m_report;
    };
} // namespace Wheelstar::Ui
