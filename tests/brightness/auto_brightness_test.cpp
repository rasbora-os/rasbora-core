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

TEST(AutoBrightnessCurve, FollowsTheWindowsBucketsUpToFull)
{
    EXPECT_EQ(AutoBrightness::curve(-3), 10);
    EXPECT_EQ(AutoBrightness::curve(0), 10);
    EXPECT_EQ(AutoBrightness::curve(30), 25);
    EXPECT_EQ(AutoBrightness::curve(80), 40);
    // An office.
    EXPECT_EQ(AutoBrightness::curve(300), 55);
    EXPECT_EQ(AutoBrightness::curve(500), 85);
    EXPECT_EQ(AutoBrightness::curve(1000), 100);
    // Brighter buckets boost past what a panel's range can show.
    EXPECT_EQ(AutoBrightness::curve(8000), 100);
    EXPECT_EQ(AutoBrightness::curve(100000), 100);
}

TEST(AutoBrightnessCurve, StaysInABucketUntilTheLightLeavesItsRange)
{
    const size_t office = AutoBrightness::bucket(200);
    EXPECT_EQ(AutoBrightness::kBuckets[office].percent, 55);

    EXPECT_EQ(AutoBrightness::bucket(80, office), office);
    EXPECT_EQ(AutoBrightness::bucket(300, office), office);

    const size_t brighter = AutoBrightness::bucket(320, office);
    EXPECT_EQ(brighter, office + 1);
    EXPECT_EQ(AutoBrightness::bucket(200, brighter), brighter);
    EXPECT_EQ(AutoBrightness::bucket(140, brighter), office);
}

TEST(AutoBrightnessCurve, AJumpCrossesEveryBucketOnTheWay)
{
    const size_t dark = AutoBrightness::bucket(0);
    EXPECT_EQ(dark, 0u);
    const size_t sun = AutoBrightness::bucket(9000, dark);
    EXPECT_EQ(sun, AutoBrightness::kBuckets.size() - 1);
    EXPECT_EQ(AutoBrightness::bucket(20000, sun), sun);
    EXPECT_EQ(AutoBrightness::bucket(2, sun), dark);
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
    EXPECT_EQ(brightness, AutoBrightness::curve(0));
}

TEST_F(AutoBrightnessTest, IgnoresTheSensorsNoise)
{
    Settings settings(file);
    AutoBrightness automatic(settings, output());
    automatic.setAvailable(true);
    automatic.setLight(200);
    const size_t count = writes.size();
    automatic.setLight(290);
    automatic.setLight(70);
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

        automatic.setLight(2);
        EXPECT_EQ(brightness, AutoBrightness::curve(2) + 20);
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
    automatic.setLight(10000);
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
