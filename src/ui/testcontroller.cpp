// SPDX-FileCopyrightText: 2026 Pascal Klose
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ui/testcontroller.h"
#include "device/wheeldevice.h"
#include "hardwaretest/ffbtest.h"

#include <KLocalizedString>

#include <QColor>
#include <QDateTime>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace Wheelstar::Ui
{
    using HardwareTest::FfbTest;
    namespace TestAnalysis = HardwareTest::TestAnalysis;

    namespace
    {
        /// What a chart shows at most per line. The series are sampled every millisecond, 15 000 points for the
        /// linearity test, which the chart would draw no better and much slower.
        constexpr int ChartPoints = 1000;

        /// The widest range an imported report is analysed for when no wheel says otherwise.
        constexpr int ImportRange = 900;

        struct ChartLine
        {
            const TestAnalysis::Series* points;
            const char* color;
            QString name;
        };

        /// The value at `time`, interpolated; `cursor` remembers where the previous lookup ended.
        double valueAt(const TestAnalysis::Series& points, double time, qsizetype* cursor)
        {
            while (*cursor + 1 < points.size() && points.at(*cursor + 1).x() <= time)
            {
                ++*cursor;
            }

            const QPointF& before = points.at(*cursor);

            if (*cursor + 1 >= points.size() || time <= before.x())
            {
                return before.y();
            }

            const QPointF& after = points.at(*cursor + 1);
            return before.y() + ((after.y() - before.y()) * (time - before.x()) / (after.x() - before.x()));
        }

        /// One axis of a chart: its lines, all sampled at the same times, and the value range they span.
        QVariantMap chartAxis(const QList<ChartLine>& lines, double duration, double* minimum, double* maximum)
        {
            QVariantList series;

            for (const ChartLine& line : lines)
            {
                QVariantList values;
                values.reserve(ChartPoints);
                qsizetype cursor = 0;

                for (int index = 0; index < ChartPoints && !line.points->isEmpty(); ++index)
                {
                    const double value = valueAt(*line.points, duration * index / (ChartPoints - 1), &cursor);
                    *minimum = std::min(*minimum, value);
                    *maximum = std::max(*maximum, value);
                    values.append(value);
                }

                series.append(QVariantMap{{u"name"_s, line.name},
                                          {u"color"_s, QColor(QLatin1StringView(line.color))},
                                          {u"values"_s, values}});
            }

            return {{u"series"_s, series}};
        }

        /// Both axes, with their zeros at the same height as upstream's charts had them.
        QVariantMap chart(const QList<ChartLine>& left, const QList<ChartLine>& right)
        {
            double duration = 0;

            for (const auto& line : left + right)
            {
                if (!line.points->isEmpty())
                {
                    duration = std::max(duration, line.points->last().x());
                }
            }

            double leftMinimum = 0;
            double leftMaximum = 0;
            double rightMinimum = 0;
            double rightMaximum = 0;
            QVariantMap leftAxis = chartAxis(left, duration, &leftMinimum, &leftMaximum);
            QVariantMap rightAxis = chartAxis(right, duration, &rightMinimum, &rightMaximum);

            // Where zero sits, as a fraction from the bottom; the lower of the two is moved up to the other.
            const auto zeroAt = [](double minimum, double maximum)
            { return maximum > minimum ? -minimum / (maximum - minimum) : 0.0; };
            const double zero = std::max(zeroAt(leftMinimum, leftMaximum), zeroAt(rightMinimum, rightMaximum));

            for (auto [minimum, maximum] : {std::pair{&leftMinimum, &leftMaximum}, {&rightMinimum, &rightMaximum}})
            {
                if (*maximum <= *minimum)
                {
                    *maximum = *minimum + 1;
                }

                if (zero > 0 && zero < 1)
                {
                    *minimum = std::min(*minimum, -zero * *maximum / (1 - zero));
                }
            }

            leftAxis.insert(u"from"_s, leftMinimum);
            leftAxis.insert(u"to"_s, leftMaximum);
            rightAxis.insert(u"from"_s, rightMinimum);
            rightAxis.insert(u"to"_s, rightMaximum);

            return {{u"duration"_s, duration}, {u"left"_s, leftAxis}, {u"right"_s, rightAxis}};
        }
    } // namespace

    TestController::TestController(QObject* parent) : QObject(parent)
    {
    }

    TestController::~TestController() = default;

    void TestController::setDevice(Device::WheelDevice* device)
    {
        cancel();
        m_device = device;
    }

    void TestController::steeringSample(double position, qint64 timestamp)
    {
        if (m_test)
        {
            m_test->steeringSample(position, timestamp);
        }
    }

    void TestController::buttonPressed()
    {
        if (m_test)
        {
            m_test->buttonPressed();
        }
    }

    TestController::Stage TestController::stage() const
    {
        return m_stage;
    }

    bool TestController::hasReport() const
    {
        return m_report.has_value();
    }

    QVariantMap TestController::results() const
    {
        if (!m_report)
        {
            return {};
        }

        const auto& performance = m_report->performance;
        const auto rounded = [](double value, int decimals = 0) { return QString::number(value, 'f', decimals); };

        return {
            {u"latency"_s, rounded(1000 * performance.latency)},
            {u"maxVelocity"_s, rounded(performance.maxVelocity)},
            {u"maxAcceleration"_s, rounded(performance.maxAcceleration)},
            {u"maxDeceleration"_s, rounded(performance.maxDeceleration)},
            {u"timeToMaxAcceleration"_s, rounded(1000 * performance.timeToMaxAcceleration)},
            {u"timeToMaxDeceleration"_s, rounded(1000 * performance.timeToMaxDeceleration)},
            {u"meanAcceleration"_s, rounded(performance.meanAcceleration)},
            {u"meanDeceleration"_s, rounded(performance.meanDeceleration)},
            {u"residualDeceleration"_s, rounded(performance.residualDeceleration)},
            {u"estimatedSnr"_s, rounded(performance.estimatedSnr)},
            {u"minimumLevel"_s, rounded(m_report->linear.minimumLevelPercent, 1)},
        };
    }

    void TestController::start()
    {
        if (!m_device)
        {
            return;
        }

        cancel();
        m_test = std::make_unique<FfbTest>(m_device);
        connect(m_test.get(), &FfbTest::awaitingButton, this,
                [this]
                {
                    m_stage = Stage::MinimumForceReady;
                    Q_EMIT changed();
                });
        connect(m_test.get(), &FfbTest::forceRising, this,
                [this]
                {
                    m_stage = Stage::MinimumForceRunning;
                    Q_EMIT changed();
                });
        connect(m_test.get(), &FfbTest::finished, this, &TestController::onFinished);

        m_stage = Stage::MinimumForcePrompt;
        Q_EMIT changed();
    }

    void TestController::run()
    {
        if (!m_test || m_test->isRunning())
        {
            return;
        }

        m_promptStage = m_stage;

        switch (m_stage)
        {
            case Stage::MinimumForcePrompt:
                m_stage = Stage::MinimumForceReady;
                m_test->run(FfbTest::Stage::MinimumForce);
                break;
            case Stage::LinearityPrompt:
                m_stage = Stage::Running;
                m_test->run(FfbTest::Stage::Linearity);
                break;
            case Stage::StepPrompt:
                m_stage = Stage::Running;
                m_test->run(FfbTest::Stage::Step);
                break;
            default:
                return;
        }

        Q_EMIT changed();
    }

    void TestController::previous()
    {
        if (m_test && m_test->isRunning())
        {
            return;
        }

        switch (m_stage)
        {
            case Stage::LinearityPrompt:
                m_stage = Stage::MinimumForcePrompt;
                break;
            case Stage::StepPrompt:
                m_stage = Stage::LinearityPrompt;
                break;
            default:
                m_test.reset();
                m_stage = m_report ? Stage::Results : Stage::Idle;
                break;
        }

        Q_EMIT changed();
    }

    void TestController::onFinished(bool succeeded, const QString& error)
    {
        if (!m_test)
        {
            return;
        }

        if (!succeeded)
        {
            if (!error.isEmpty())
            {
                Q_EMIT message(i18n("Steering wheel not responding."), error, true);
            }

            m_stage = m_promptStage;
            Q_EMIT changed();
            return;
        }

        switch (m_stage)
        {
            case Stage::MinimumForceReady:
            case Stage::MinimumForceRunning:
                m_stage = Stage::LinearityPrompt;
                break;
            case Stage::Running:
                if (m_promptStage == Stage::LinearityPrompt)
                {
                    m_stage = Stage::StepPrompt;
                    break;
                }

                if (auto report = TestAnalysis::analyse(m_test->data(), m_test->wheelRange()))
                {
                    m_report = std::move(*report);
                    m_stage = Stage::Results;
                }
                else
                {
                    Q_EMIT message(i18n("Steering wheel not responding."), report.error(), true);
                    m_stage = m_report ? Stage::Results : Stage::Idle;
                }

                m_test.reset();
                break;
            default:
                break;
        }

        Q_EMIT changed();
    }

    void TestController::cancel()
    {
        if (m_test)
        {
            m_test.reset();
            m_stage = m_report ? Stage::Results : Stage::Idle;
            Q_EMIT changed();
        }
    }

    void TestController::importReport(const QUrl& file)
    {
        const auto data = TestAnalysis::importCsv(file.toLocalFile());
        const int range = m_device ? std::min(ImportRange, m_device->maxRange()) : ImportRange;
        auto report = data ? TestAnalysis::analyse(*data, range)
                           : std::expected<TestAnalysis::Report, QString>(std::unexpected(data.error()));

        if (!report)
        {
            Q_EMIT message(i18n("CSV file to import"), report.error(), true);
            return;
        }

        m_report = std::move(*report);
        m_stage = Stage::Results;
        Q_EMIT changed();
        Q_EMIT message(i18n("Test data imported."), i18n("New test data imported from CSV file."), false);
    }

    void TestController::exportReport(const QUrl& file)
    {
        if (!m_report)
        {
            return;
        }

        if (const auto exported = TestAnalysis::exportCsv(file.toLocalFile(), *m_report); !exported)
        {
            Q_EMIT message(i18n("CSV file to export"), exported.error(), true);
            return;
        }

        Q_EMIT message(i18n("Test data exported."), i18n("Current test data has been exported to a CSV file."), false);
    }

    QString TestController::defaultReportName() const
    {
        return u"report-%1.csv"_s.arg(QDateTime::currentDateTime().toString(u"yyyyMMddHHmmss"_s));
    }

    QVariantMap TestController::chartData(int index) const
    {
        if (!m_report)
        {
            return {};
        }

        const auto& linear = m_report->linear;
        const auto& performance = m_report->performance;

        switch (index)
        {
            case 0:
                return chart({{.points = &linear.fixedInput, .color = "blue", .name = i18n("Input force")},
                              {.points = &linear.linearity, .color = "purple", .name = i18n("Output force")}},
                             {});
            case 1:
                return chart(
                    {{.points = &performance.input, .color = "blue", .name = i18n("Input force")},
                     {.points = &performance.position, .color = "gold", .name = i18n("Angular displacement (raw)")},
                     {.points = &performance.filteredPosition,
                      .color = "darkorange",
                      .name = i18n("Angular displacement (smoothed)")}},
                    {{.points = &performance.velocity, .color = "lightgreen", .name = i18n("Angular velocity (raw)")},
                     {.points = &performance.filteredVelocity,
                      .color = "green",
                      .name = i18n("Angular velocity (smoothed)")}});
            case 2:
                return chart({{.points = &performance.input, .color = "blue", .name = i18n("Input force")}},
                             {{.points = &performance.acceleration,
                               .color = "orange",
                               .name = i18n("Angular acceleration (raw)")},
                              {.points = &performance.filteredAcceleration,
                               .color = "red",
                               .name = i18n("Angular acceleration (smoothed)")}});
            default:
                return {};
        }
    }
} // namespace Wheelstar::Ui
