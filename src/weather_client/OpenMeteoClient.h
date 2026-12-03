#pragma once

#include "WeatherTypes.h"
#include <string>

class OpenMeteoClient {
public:
    static std::string BuildEcmwfUrl(double lat, double lon, int forecastDays = 7);
    static std::string BuildBestMatchUrl(double lat, double lon, int forecastDays = 7);
    static std::string BuildMarineUrl(double lat, double lon, int forecastDays = 7);

    // Fetches atmospheric + marine forecasts and merges them into outForecast.
    // Safe to call from a background thread.
    static bool FetchPointForecast(double lat, double lon, bool useBestMatch,
                                   PointForecast& outForecast, std::string& outError);
};