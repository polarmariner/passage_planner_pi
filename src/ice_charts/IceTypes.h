#pragma once

#include <string>
#include <vector>

enum class IceProviderId {
    UsnicAntarctic,
    UsnicArctic,
    MetNorway,
    DmiGreenland,
    CisCanada,
    IceLogisticsPortal
};

struct IceProviderInfo {
    IceProviderId id;
    std::string key;
    std::string displayName;
    std::string region;
    std::string format;
    std::string pageUrl;      // Exact browser download page
    std::string downloadUrl;  // Direct file URL (empty if browser/drag-drop only)
    bool enabled = false;
};

struct IceLatLon {
    double lat = 0.0;
    double lon = 0.0;
};

struct IceFeature {
    std::string name;
    std::vector<IceLatLon> points;
    bool isPolygon = false;
    unsigned char r = 250;
    unsigned char g = 204;
    unsigned char b = 21;
    unsigned char a = 85;
};

struct IceChartLayer {
    std::string id;
    std::string displayName;
    std::string publishedDate; // Actual chart date (YYYY-MM-DD), not download time
    std::string sourcePath;    // Cached file path for offline reload
    bool visible = true;
    std::vector<IceFeature> features;
};

struct IceLayerSummary {
    std::string id;
    std::string displayName;
    std::string publishedDate;
    bool visible = true;
    size_t featureCount = 0;
};
