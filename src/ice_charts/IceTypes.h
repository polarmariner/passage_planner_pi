#pragma once

#include <string>
#include <vector>
#include <wx/colour.h>

enum class IceProviderId {
    UsnicAntarctic,
    UsnicArctic,
    MetNorway,
    DmiGreenland
};

struct GeoPoint {
    double lat = 0.0;
    double lon = 0.0;
};

struct IcePolygon {
    IceProviderId provider;
    int concentrationTenths = 0; // 0 = Ice Free, 1..10 = WMO tenths (9+ = 10)
    std::string stageOfDev;      // Optional WMO SIGRID-3 stage code
    std::vector<GeoPoint> outerRing;
};

struct IceProviderInfo {
    IceProviderId id;
    std::string key;          // Saved in config (e.g. "usnic_antarctic")
    std::string displayName;  // Shown in UI checkbox
    std::string region;
    std::string formatNote;
    std::string catalogUrl;
    bool enabled = false;
};

// Standard WMO sea-ice concentration color table (semi-transparent for chart overlays)
inline wxColour WmoConcentrationColour(int tenths, unsigned char alpha = 110) {
    if (tenths <= 0) return wxColour(150, 200, 255, alpha); // Open water / bergy water
    if (tenths <= 3) return wxColour(140, 255, 160, alpha); // 1-3/10 Very Open Drift (Green)
    if (tenths <= 6) return wxColour(255, 255, 0,   alpha); // 4-6/10 Open Drift (Yellow)
    if (tenths <= 8) return wxColour(255, 125, 7,   alpha); // 7-8/10 Close Drift (Orange)
    return wxColour(255, 0, 0, alpha);                      // 9-10/10 Very Close / Compact (Red)
}