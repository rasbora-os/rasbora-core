// SPDX-FileCopyrightText: 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "autobrightness.h"
#include "base/dbus.h"
#include "base/event_loop.h"
#include "base/file.h"
#include "lightsensor.h"
#include "support/wait.h"

using namespace cutefish::base;

namespace {

struct AutoBrightnessTest : ::testing::Test
{
    AutoBrightness::Output output()
    {
        return {
                [this] { return brightness; },
                [this](int percent, std::chrono::milliseconds) {
                    brightness = percent;
                    writes.push_back(percent);
                },
        };
    }

    file::TemporaryDirectory directory {"/tmp", "auto-brightness-test"};
    std::string file = directory.path() + "/services.conf";
    int brightness = 50;
    std::vector<int> writes;
};

} // namespace

TEST(AutoBrightnessCurve, RisesWithTheLightFromTheMinimumToFull)
{
    EXPECT_EQ(AutoBrightness::curve(0), AutoBrightness::kMinimum);
    EXPECT_EQ(AutoBrightness::curve(-3), AutoBrightness::kMinimum);
    EXPECT_EQ(AutoBrightness::curve(AutoBrightness::kBrightestLux), 100);
    EXPECT_EQ(AutoBrightness::curve(100000), 100);
    int previous = 0;
    for (double lux : {1.0, 10.0, 50.0, 300.0, 1000.0, 5000.0}) {
        const int value = AutoBrightness::curve(lux);
        EXPECT_GT(value, previous) << lux;
        previous = value;
    }
    // An office.
    EXPECT_NEAR(AutoBrightness::curve(300), 64, 3);
}

TEST_F(AutoBrightnessTest, FollowsTheLightOnlyWithASensor)
{
    Settings settings(file);
    AutoBrightness automatic(settings, output());
    EXPECT_TRUE(automatic.enabled());
    EXPECT_FALSE(automatic.active());

    automatic.setLight(1000);
    EXPECT_TRUE(writes.empty());

    automatic.setAvailable(true);
    automatic.setLight(1000);
    ASSERT_EQ(writes.size(), 1u);
    EXPECT_EQ(brightness, AutoBrightness::curve(1000));

    automatic.setLight(0);
    EXPECT_EQ(brightness, AutoBrightness::kMinimum);
}

TEST_F(AutoBrightnessTest, IgnoresTheSensorsNoise)
{
    Settings settings(file);
    AutoBrightness automatic(settings, output());
    automatic.setAvailable(true);
    automatic.setLight(300);
    const size_t count = writes.size();
    automatic.setLight(310);
    automatic.setLight(290);
    EXPECT_EQ(writes.size(), count);
}

TEST_F(AutoBrightnessTest, TheUsersChangeMovesTheCurveAndIsKept)
{
    {
        Settings settings(file);
        AutoBrightness automatic(settings, output());
        automatic.setAvailable(true);
        automatic.setLight(300);
        automatic.userChanged(AutoBrightness::curve(300) + 20);
        EXPECT_EQ(automatic.offset(), 20);

        automatic.setLight(10);
        EXPECT_EQ(brightness, AutoBrightness::curve(10) + 20);
    }
    Settings settings(file);
    AutoBrightness restored(settings, output());
    EXPECT_EQ(restored.offset(), 20);
}

TEST_F(AutoBrightnessTest, TheOffsetIsBounded)
{
    Settings settings(file);
    AutoBrightness automatic(settings, output());
    automatic.setAvailable(true);
    automatic.setLight(AutoBrightness::kBrightestLux);
    automatic.userChanged(1);
    EXPECT_EQ(automatic.offset(), -AutoBrightness::kMaximumOffset);
}

TEST_F(AutoBrightnessTest, TurnedOffItLeavesTheBrightnessAndForgetsNothing)
{
    {
        Settings settings(file);
        AutoBrightness automatic(settings, output());
        automatic.setAvailable(true);
        automatic.setEnabled(false);
        automatic.setLight(5000);
        EXPECT_TRUE(writes.empty());
        automatic.userChanged(10);
        EXPECT_EQ(automatic.offset(), 0);
    }
    Settings settings(file);
    AutoBrightness restored(settings, output());
    EXPECT_FALSE(restored.enabled());
    restored.setAvailable(true);
    restored.setLight(5000);
    restored.setEnabled(true);
    EXPECT_EQ(brightness, AutoBrightness::curve(5000));
}

TEST_F(AutoBrightnessTest, NothingIsSetWhileTheDisplayIsDimmedForIdleness)
{
    Settings settings(file);
    AutoBrightness automatic(settings, output());
    automatic.setAvailable(true);
    automatic.setLight(300);
    const size_t count = writes.size();

    automatic.setPaused(true);
    brightness = 10;
    automatic.setLight(5000);
    automatic.userChanged(10);
    EXPECT_EQ(writes.size(), count);
    EXPECT_EQ(automatic.offset(), 0);

    automatic.setPaused(false);
    EXPECT_EQ(brightness, AutoBrightness::curve(5000));
}

TEST_F(AutoBrightnessTest, NoAdjustableDisplayIsLeftAlone)
{
    Settings settings(file);
    brightness = -1;
    AutoBrightness automatic(settings, output());
    automatic.setAvailable(true);
    automatic.setLight(300);
    EXPECT_TRUE(writes.empty());
}

namespace {

// iio-sensor-proxy, on a connection of its own.
class FakeSensorProxy
{
public:
    explicit FakeSensorProxy(std::string unit)
        : m_bus(dbus::Connection::open(dbus::Connection::Bus::Session))
        , m_object(m_bus.get(), "/net/hadess/SensorProxy", "net.hadess.SensorProxy")
        , m_unit(std::move(unit))
    {
        m_object.addProperty("HasAmbientLight", [] { return true; });
        m_object.addProperty("LightLevelUnit", [this] { return m_unit; });
        m_object.addProperty("LightLevel", [this] { return level; });
        m_object.addMethod("ClaimLight", [this] { ++claims; });
        m_object.addMethod("ReleaseLight", [this] { ++releases; });
        EXPECT_TRUE(m_object.publish());
        EXPECT_TRUE(m_bus->requestName("net.hadess.SensorProxy"));
    }

    void setLevel(double value)
    {
        level = value;
        m_object.emitPropertiesChanged({"LightLevel"});
    }

    double level = 0;
    int claims = 0;
    int releases = 0;

private:
    std::unique_ptr<dbus::Connection> m_bus;
    dbus::Object m_object;
    std::string m_unit;
};

} // namespace

TEST(LightSensor, FollowsIioSensorProxyWhileClaimed)
{
    EventLoop loop;
    LightSensor sensor(dbus::Connection::session());
    std::vector<double> readings;
    auto subscription = sensor.luxChanged.connect([&](double lux) { readings.push_back(lux); });
    EXPECT_FALSE(sensor.available());

    auto proxy = std::make_unique<FakeSensorProxy>("lux");
    ASSERT_TRUE(testsupport::waitFor(loop, [&] { return sensor.available(); }));

    sensor.setClaimed(true);
    ASSERT_TRUE(testsupport::waitFor(loop, [&] { return proxy->claims == 1; }));
    proxy->setLevel(120);
    EXPECT_TRUE(testsupport::waitFor(loop, [&] { return !readings.empty() && readings.back() == 120; }));

    sensor.setClaimed(false);
    ASSERT_TRUE(testsupport::waitFor(loop, [&] { return proxy->releases == 1; }));

    proxy.reset();
    EXPECT_TRUE(testsupport::waitFor(loop, [&] { return !sensor.available(); }));
}

TEST(LightSensor, AVendorScaleIsNotUsed)
{
    EventLoop loop;
    FakeSensorProxy proxy("vendor");
    LightSensor sensor(dbus::Connection::session());
    testsupport::waitFor(loop, [] { return false; }, std::chrono::milliseconds(300));
    EXPECT_FALSE(sensor.available());
}
