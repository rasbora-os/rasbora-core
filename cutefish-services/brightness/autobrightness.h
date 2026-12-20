// SPDX-FileCopyrightText: 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#ifndef AUTOBRIGHTNESS_H
#define AUTOBRIGHTNESS_H

#include <array>
#include <chrono>
#include <cstddef>
#include <functional>
#include <optional>

#include "base/settings.h"
#include "base/signal.h"

// Sets the screen's brightness from the light around it. A change the user
// makes while it runs moves every level by as much, and that stays for the
// next readings.
class AutoBrightness
{
public:
    struct Bucket
    {
        double minimumLux;
        double maximumLux;
        int percent;
    };

    // Windows 11's default ambient light response. Neighbouring buckets
    // overlap, and the brightness moves only once the light leaves the
    // current bucket's range. The last two boost past 100% where a panel can.
    static constexpr std::array<Bucket, 9> kBuckets {{
            {0, 10, 10},
            {5, 50, 25},
            {15, 100, 40},
            {60, 300, 55},
            {150, 400, 70},
            {250, 650, 85},
            {350, 2000, 100},
            {1000, 7000, 115},
            {5000, 10000, 130},
    }};
    // Smaller differences are the panel's rounding.
    static constexpr int kStep = 3;
    static constexpr int kMaximumOffset = 50;
    static constexpr std::chrono::milliseconds kFade{1500};

    struct Output
    {
        // In percent; negative while there is no adjustable display.
        std::function<int()> brightness;
        std::function<void(int percent, std::chrono::milliseconds fade)> setBrightness;
    };

    AutoBrightness(cutefish::base::Settings &settings, Output output);

    // The bucket for an amount of light: `current` while the light is still
    // in its range, otherwise the nearest one that holds it. With no current
    // bucket, the lowest that holds it.
    static size_t bucket(double lux, std::optional<size_t> current = std::nullopt);
    // The brightness for an amount of light with no bucket yet, before the
    // user's offset.
    static int curve(double lux);

    // Whether the user wants it; it only runs while a sensor is there too.
    bool enabled() const { return m_enabled; }
    bool available() const { return m_available; }
    bool active() const { return m_enabled && m_available; }
    int offset() const { return m_offset; }

    void setEnabled(bool enabled);
    void setAvailable(bool available);
    void setLight(double lux);
    // The user set the brightness, from Settings, the control centre or a key.
    void userChanged(int percent);
    // While the display is dimmed or off for idleness, its brightness is not
    // the user's and nothing is set.
    void setPaused(bool paused);

    cutefish::base::Signal<> changed;

private:
    static int level(size_t bucket);
    void apply();

    cutefish::base::Settings &m_settings;
    Output m_output;
    bool m_enabled = true;
    bool m_available = false;
    bool m_paused = false;
    std::optional<size_t> m_bucket;
    int m_offset = 0;
};

#endif
