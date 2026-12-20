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

size_t AutoBrightness::bucket(double lux, std::optional<size_t> current)
{
    if (!std::isfinite(lux) || lux < 0)
        lux = 0;

    if (!current || *current >= kBuckets.size()) {
        for (size_t i = 0; i < kBuckets.size(); ++i) {
            if (lux <= kBuckets[i].maximumLux)
                return i;
        }
        return kBuckets.size() - 1;
    }

    size_t index = *current;
    while (index + 1 < kBuckets.size() && lux > kBuckets[index].maximumLux)
        ++index;
    while (index > 0 && lux < kBuckets[index].minimumLux)
        --index;
    return index;
}

int AutoBrightness::level(size_t bucket)
{
    return std::min(kBuckets[bucket].percent, 100);
}

int AutoBrightness::curve(double lux)
{
    return level(bucket(lux));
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
        m_bucket.reset();
    changed();
    apply();
}

void AutoBrightness::setLight(double lux)
{
    if (!std::isfinite(lux) || lux < 0)
        return;
    m_bucket = bucket(lux, m_bucket);
    apply();
}

void AutoBrightness::userChanged(int percent)
{
    if (!active() || m_paused || !m_bucket)
        return;
    const int offset = std::clamp(percent - level(*m_bucket), -kMaximumOffset, kMaximumOffset);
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
    if (!active() || m_paused || !m_bucket || !m_output.brightness || !m_output.setBrightness)
        return;
    const int current = m_output.brightness();
    if (current < 0)
        return;
    const int target = std::clamp(level(*m_bucket) + m_offset, 1, 100);
    if (std::abs(target - current) < kStep)
        return;
    m_output.setBrightness(target, kFade);
}
