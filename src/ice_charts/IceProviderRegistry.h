#pragma once

#include "IceTypes.h"
#include <vector>

class IceProviderRegistry {
public:
    IceProviderRegistry();

    const std::vector<IceProviderInfo>& GetProviders() const { return m_providers; }
    std::vector<IceProviderInfo> GetEnabledProviders() const;

    void SetEnabled(IceProviderId id, bool enabled);
    bool IsEnabled(IceProviderId id) const;

    void SetEnabledByKey(const std::string& key, bool enabled);
    std::string SerializeEnabledKeys() const;
    void LoadEnabledKeys(const std::string& csv);

private:
    std::vector<IceProviderInfo> m_providers;
};