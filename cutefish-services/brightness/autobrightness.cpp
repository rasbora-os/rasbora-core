// SPDX-FileCopyrightText: 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "autobrightness.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

using namespace cutefish::base;

static constexpr auto kEnabledKey = "Brightness/Automatic";
static constexpr auto kOffsetKey = "Brightness/AutomaticOffset";

AutoBrightness::AutoBrightness(Settings &settings, Output output)
    : m_settings(settings)
    , m_output(std::move(output))
{
    m_enabled = m_settings.boolValue(kEnabledKey, m_enabled);
    m_offset = int(std::clamp<int64_t>(m_settings.intValue(kOffsetKey, 0), -kMaximumOffset, kMaximumOffset));
}

int AutoBrightness::curve(double lux)
{
    if (!std::isfinite(lux) || lux <= 0)
        return kMinimum;
    // Eyes follow the logarithm of the light.
    const double level = std::log10(1 + lux) / std::log10(1 + kBrightestLux);
    return int(std::lround(kMinimum + (100 - kMinimum) * std::clamp(level, 0.0, 1.0)));
}

void AutoBrightness::setEnabled(bool enabled)
{
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    m_settings.setValue(kEnabledKey, enabled);
    m_settings.sync();
    changed();
    apply();
}

void AutoBrightness::setAvailable(bool available)
{
    if (m_available == available)
        return;
    m_available = available;
    if (!available)
        m_lux.reset();
    changed();
    apply();
}

void AutoBrightness::setLight(double lux)
{
    if (!std::isfinite(lux) || lux < 0)
        return;
    m_lux = lux;
    apply();
}

void AutoBrightness::userChanged(int percent)
{
    if (!active() || m_paused || !m_lux)
        return;
    const int offset = std::clamp(percent - curve(*m_lux), -kMaximumOffset, kMaximumOffset);
    if (offset == m_offset)
        return;
    m_offset = offset;
    m_settings.setValue(kOffsetKey, offset);
    m_settings.sync();
}

void AutoBrightness::setPaused(bool paused)
{
    if (std::exchange(m_paused, paused) == paused)
        return;
    apply();
}

void AutoBrightness::apply()
{
    if (!active() || m_paused || !m_lux || !m_output.brightness || !m_output.setBrightness)
        return;
    const int current = m_output.brightness();
    if (current < 0)
        return;
    const int target = std::clamp(curve(*m_lux) + m_offset, 1, 100);
    if (std::abs(target - current) < kStep)
        return;
    m_output.setBrightness(target, kFade);
}
