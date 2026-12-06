#pragma once

#include "IceTypes.h"
#include <mutex>
#include <string>
#include <vector>

class IceChartManager {
public:
    IceChartManager() = default;

    // Downloads a provider (if it has a direct downloadUrl) and adds/updates its layer.
    bool DownloadProvider(const IceProviderInfo& provider, std::string& outStatus);

    // Loads a local .kmz, .kml, .zip, or .shp file as its own layer.
    bool LoadLocalFile(const std::string& filePath, std::string& outStatus);

    // Reloads previously saved ice layers from local cache on startup
    void LoadCachedLayers();

    // Layer management
    std::vector<IceLayerSummary> GetLayerSummaries() const;
    void SetLayerVisible(const std::string& id, bool visible);
    void RemoveLayer(const std::string& id);

    // Master overlay toggle & fill opacity (0-100%)
    void SetOverlayVisible(bool visible);
    bool IsOverlayVisible() const;
    void SetFillOpacity(int percent);
    int GetFillOpacity() const;

    // Thread-safe copy of all currently visible features for OpenCPN rendering
    std::vector<IceFeature> GetFeatures() const;

private:
    bool ParseKmlString(const std::string& kml, std::vector<IceFeature>& outFeatures,
                        std::string& outDate) const;
    bool ParseShpFile(const std::string& shpPath, const std::string& prjHint,
                      std::vector<IceFeature>& outFeatures, std::string& outDate) const;
    bool ExtractArchiveAndParse(const std::string& archivePath, const std::string& workDir,
                                std::vector<IceFeature>& outFeatures, std::string& outDate,
                                std::string& outError) const;
    void UpsertLayer(IceChartLayer&& layer);
    void SaveLayerManifestLocked() const;

    mutable std::mutex m_mutex;
    std::vector<IceChartLayer> m_layers;
    bool m_overlayVisible = true;
    int m_fillOpacityPercent = 35;
};
