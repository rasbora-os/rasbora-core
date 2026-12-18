// SPDX-FileCopyrightText: 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#ifndef AUTOBRIGHTNESS_H
#define AUTOBRIGHTNESS_H

#include <chrono>
#include <functional>
#include <optional>

#include "base/settings.h"
#include "base/signal.h"

// Sets the screen's brightness from the light around it, as macOS does. A
// change the user makes while it runs moves the whole curve by as much, and
// that stays for the next readings.
class AutoBrightness
{
public:
    // In percent of the panel's range.
    static constexpr int kMinimum = 5;
    // Direct sunlight; anything brighter is full brightness.
    static constexpr double kBrightestLux = 10000;
    // Smaller changes are the sensor's noise.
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

    // The brightness for an amount of light, before the user's offset.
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
    void apply();

    cutefish::base::Settings &m_settings;
    Output m_output;
    bool m_enabled = true;
    bool m_available = false;
    bool m_paused = false;
    std::optional<double> m_lux;
    int m_offset = 0;
};

#endif
