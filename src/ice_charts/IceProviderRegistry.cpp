#include "IceProviderRegistry.h"
#include <sstream>

IceProviderRegistry::IceProviderRegistry() {
    m_providers = {
        {
            IceProviderId::UsnicAntarctic,
            "usnic_antarctic",
            "USNIC Antarctic",
            "Antarctica / Southern Ocean",
            "Daily MIZ / Weekly SIGRID-3 Shapefile",
            "https://usicecenter.gov/Catalog/AntarcGisDaily",
            true
        },
        {
            IceProviderId::UsnicArctic,
            "usnic_arctic",
            "USNIC Arctic",
            "Pan-Arctic",
            "Daily MIZ / Weekly SIGRID-3 Shapefile",
            "https://usicecenter.gov/Catalog/ArcticGisDaily",
            false
        },
        {
            IceProviderId::MetNorway,
            "met_norway",
            "MET Norway Ice Service",
            "Svalbard & European Arctic",
            "Vector Ice Concentration Chart",
            "https://www.icelogistics.info/ice-charts",
            false
        },
        {
            IceProviderId::DmiGreenland,
            "dmi_greenland",
            "DMI Greenland Ice Service",
            "Greenland Waters",
            "SIGRID-3 Shapefile (ZIP)",
            "https://www.icelogistics.info/ice-charts?area=Greenland",
            false
        }
    };
}

std::vector<IceProviderInfo> IceProviderRegistry::GetEnabledProviders() const {
    std::vector<IceProviderInfo> active;
    for (const auto& p : m_providers) {
        if (p.enabled) active.push_back(p);
    }
    return active;
}

void IceProviderRegistry::SetEnabled(IceProviderId id, bool enabled) {
    for (auto& p : m_providers) {
        if (p.id == id) {
            p.enabled = enabled;
            return;
        }
    }
}

bool IceProviderRegistry::IsEnabled(IceProviderId id) const {
    for (const auto& p : m_providers) {
        if (p.id == id) return p.enabled;
    }
    return false;
}

void IceProviderRegistry::SetEnabledByKey(const std::string& key, bool enabled) {
    for (auto& p : m_providers) {
        if (p.key == key) {
            p.enabled = enabled;
            return;
        }
    }
}

std::string IceProviderRegistry::SerializeEnabledKeys() const {
    std::ostringstream oss;
    bool first = true;
    for (const auto& p : m_providers) {
        if (!p.enabled) continue;
        if (!first) oss << ",";
        oss << p.key;
        first = false;
    }
    return oss.str();
}

void IceProviderRegistry::LoadEnabledKeys(const std::string& csv) {
    for (auto& p : m_providers) p.enabled = false;
    std::stringstream ss(csv);
    std::string token;
    while (std::getline(ss, token, ',')) {
        if (!token.empty()) SetEnabledByKey(token, true);
    }
}