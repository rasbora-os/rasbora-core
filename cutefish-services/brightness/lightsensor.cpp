// SPDX-FileCopyrightText: 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#include "lightsensor.h"

#include "log.h"

using namespace cutefish::base;

static constexpr auto kService = "net.hadess.SensorProxy";
static constexpr auto kPath = "/net/hadess/SensorProxy";

LightSensor::LightSensor(dbus::Connection *system)
    : m_system(system)
    , m_proxy(system, kService, kPath, kService)
{
    if (!m_system)
        return;
    m_matches.push_back(m_proxy.onPropertiesChanged(
            [this](const dbus::VariantMap &changed, const std::vector<std::string> &) { read(changed); }));
    m_owner = m_system->watchName(kService, [this](const std::string &owner) { ownerChanged(owner); });
}

LightSensor::~LightSensor()
{
    if (m_present && m_claimed)
        m_proxy.send("ReleaseLight");
}

void LightSensor::setClaimed(bool claimed)
{
    if (m_claimed == claimed)
        return;
    m_claimed = claimed;
    if (!m_present)
        return;
    if (claimed)
        claim();
    else
        m_proxy.send("ReleaseLight");
}

void LightSensor::ownerChanged(const std::string &owner)
{
    m_present = !owner.empty();
    if (!m_present) {
        m_has = false;
        setAvailable(false);
        return;
    }
    m_pending = m_proxy.getAllAsync([this](const dbus::Reply &reply) {
        if (reply.isError())
            return;
        if (const auto properties = reply.value<dbus::VariantMap>())
            read(*properties);
    });
    if (m_claimed)
        claim();
}

void LightSensor::claim()
{
    // Claiming makes the proxy start reading and send LightLevel.
    m_claim = m_proxy.callAsync("ClaimLight", [](const dbus::Reply &reply) {
        if (reply.isError())
            CF_WARNING(services::log()) << "Cannot claim the light sensor:" << reply.error().message;
    });
}

void LightSensor::read(const dbus::VariantMap &properties)
{
    if (const auto it = properties.find("LightLevelUnit"); it != properties.end()) {
        if (const auto unit = it->second.get<std::string>())
            m_lux = *unit == "lux";
    }
    if (const auto it = properties.find("HasAmbientLight"); it != properties.end()) {
        if (const auto has = it->second.get<bool>())
            m_has = *has;
    }
    setAvailable(m_present && m_has && m_lux);
    if (!m_available)
        return;
    if (const auto it = properties.find("LightLevel"); it != properties.end()) {
        if (const auto level = it->second.get<double>())
            luxChanged(*level);
    }
}

void LightSensor::setAvailable(bool available)
{
    if (m_available == available)
        return;
    m_available = available;
    availableChanged(available);
}
