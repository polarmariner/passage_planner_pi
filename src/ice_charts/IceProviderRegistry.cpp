#include "IceProviderRegistry.h"
#include <sstream>

IceProviderRegistry::IceProviderRegistry() {
    m_providers = {
        {
            IceProviderId::UsnicAntarctic,
            "usnic_antarctic",
            "USNIC Antarctic (Daily MIZ)",
            "Antarctica / Southern Ocean",
            "Shapefile ZIP / KMZ",
            "https://usicecenter.gov/Products/AntarcData",
            "https://usicecenter.gov/File/DownloadCurrent?pId=19",
            true
        },
        {
            IceProviderId::MetNorway,
            "met_norway",
            "MET Norway (Svalbard / Barents)",
            "Svalbard / Barents / E. Greenland",
            "SIGRID-3 Shapefile ZIP",
            "https://cryo.met.no/en/latest-ice-charts",
            "https://cryo.met.no/sites/cryo/files/latest/NIS_arctic_latest_pl_a.zip",
            false
        },
        {
            IceProviderId::UsnicArctic,
            "usnic_arctic",
            "USNIC Arctic (Daily / Weekly)",
            "Pan-Arctic",
            "Shapefile ZIP / KMZ",
            "https://usicecenter.gov/Products/ArcticData",
            "",
            false
        },
        {
            IceProviderId::DmiGreenland,
            "dmi_greenland",
            "DMI (Greenland & Icebergs)",
            "Greenland Waters",
            "SIGRID-3 Shapefile ZIP",
            "https://download.dmi.dk/public/ICESERVICE/",
            "",
            false
        },
        {
            IceProviderId::CisCanada,
            "cis_canada",
            "Canadian Ice Service",
            "Canadian Arctic",
            "SIGRID-3 Shapefile ZIP",
            "https://ice-glaces.ec.gc.ca/prods/sigrids/",
            "",
            false
        },
        {
            IceProviderId::IceLogisticsPortal,
            "ice_logistics",
            "Ice Logistics Portal (Global)",
            "Arctic & Antarctic",
            "SIGRID-3 Shapefile ZIP",
            "https://www.icelogistics.info/ice-charts",
            "",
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
    std::istringstream iss(csv);
    std::string token;
    while (std::getline(iss, token, ',')) {
        for (auto& p : m_providers) {
            if (p.key == token) p.enabled = true;
        }
    }
}