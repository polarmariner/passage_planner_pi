#include "IceProviderRegistry.h"
#include <algorithm>
#include <cctype>
#include <sstream>

namespace {
std::string TrimCopy(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

std::string ToLowerCopy(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}
} // namespace

IceProviderRegistry::IceProviderRegistry() {
    m_providers = {
        {
            IceProviderId::IceLogisticsPortal,
            "ice_logistics_antarctic",
            "Ice Logistics — Antarctic (Web/Drop)",
            "Antarctic / Weddell / Peninsula",
            "SHP/ZIP/KML",
            "https://www.icelogistics.info/ice-charts?region=Antarctic",
            "",
            true
        },
        {
            IceProviderId::MetNorway,
            "met_norway_arctic",
            "MET Norway — Arctic Daily (Auto)",
            "Arctic / Svalbard / Barents",
            "SIGRID-3 ZIP",
            "https://cryo.met.no/",
            "https://cryo.met.no/en/latest-ice-charts",
            true
        },
        {
            IceProviderId::DmiGreenland,
            "dmi_greenland",
            "DMI Greenland (Web/Drop)",
            "Greenland",
            "SIGRID-3 / GeoJSON",
            "https://ocean.dmi.dk/arctic/icecharts.php",
            "",
            true
        },
        {
            IceProviderId::CisCanada,
            "cis_canada",
            "Canadian Ice Service (Web/Drop)",
            "Arctic / Canadian Waters",
            "SIGRID-3 / SHP",
            "https://iceweb1.cis.ec.gc.ca/",
            "",
            true
        },
        {
            IceProviderId::UsnicAntarctic,
            "usnic_antarctic",
            "USNIC Antarctic MIZ (Legacy/Auto)",
            "Antarctic",
            "SHP ZIP",
            "https://usicecenter.gov/Products/AntarcticDaily",
            "https://usicecenter.gov/File/Download?pId=19",
            false
        }
    };
}

const std::vector<IceProviderInfo>& IceProviderRegistry::GetProviders() const {
    return m_providers;
}

std::vector<IceProviderInfo> IceProviderRegistry::GetEnabledProviders() const {
    std::vector<IceProviderInfo> out;
    for (const auto& p : m_providers) {
        if (p.enabled) out.push_back(p);
    }
    return out;
}

void IceProviderRegistry::SetEnabled(IceProviderId id, bool enabled) {
    for (auto& p : m_providers) {
        if (p.id == id) {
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

void IceProviderRegistry::DeserializeEnabledKeys(const std::string& csv) {
    for (auto& p : m_providers) p.enabled = false;

    std::stringstream ss(csv);
    std::string token;
    while (std::getline(ss, token, ',')) {
        std::string key = ToLowerCopy(TrimCopy(token));
        if (key.empty()) continue;
        for (auto& p : m_providers) {
            if (ToLowerCopy(p.key) == key) {
                p.enabled = true;
                break;
            }
        }
    }
}
