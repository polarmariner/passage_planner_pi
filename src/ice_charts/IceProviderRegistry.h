#pragma once

#include "IceTypes.h"
#include <string>
#include <vector>

class IceProviderRegistry {
public:
    IceProviderRegistry();

    const std::vector<IceProviderInfo>& GetProviders() const;
    std::vector<IceProviderInfo> GetEnabledProviders() const;
    void SetEnabled(IceProviderId id, bool enabled);

    std::string SerializeEnabledKeys() const;
    void DeserializeEnabledKeys(const std::string& csv);

private:
    std::vector<IceProviderInfo> m_providers;
};