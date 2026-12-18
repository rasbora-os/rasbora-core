// SPDX-FileCopyrightText: 2026 chengzhi23 <thanhtranngoc2211@gmail.com>
// SPDX-License-Identifier: BSD-3-Clause

#ifndef LIGHTSENSOR_H
#define LIGHTSENSOR_H

#include <vector>

#include "base/dbus.h"
#include "base/signal.h"

// The ambient light sensor, through iio-sensor-proxy on the system bus.
class LightSensor
{
public:
    explicit LightSensor(cutefish::base::dbus::Connection *system);
    ~LightSensor();

    LightSensor(const LightSensor &) = delete;
    LightSensor &operator=(const LightSensor &) = delete;

    // A sensor that reports lux; vendor units have no scale to follow.
    bool available() const { return m_available; }

    // The sensor reads only while it is claimed.
    void setClaimed(bool claimed);

    cutefish::base::Signal<bool> availableChanged;
    cutefish::base::Signal<double> luxChanged;

private:
    void ownerChanged(const std::string &owner);
    void read(const cutefish::base::dbus::VariantMap &properties);
    void claim();
    void setAvailable(bool available);

    cutefish::base::dbus::Connection *m_system;
    cutefish::base::dbus::Proxy m_proxy;
    cutefish::base::dbus::NameWatch m_owner;
    std::vector<cutefish::base::dbus::Match> m_matches;
    cutefish::base::dbus::PendingCall m_pending;
    cutefish::base::dbus::PendingCall m_claim;
    bool m_present = false;
    bool m_available = false;
    bool m_claimed = false;
    bool m_has = false;
    bool m_lux = false;
};

#endif
