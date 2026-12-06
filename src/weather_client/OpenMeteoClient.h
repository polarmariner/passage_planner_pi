#pragma once

#include "WeatherTypes.h"
#include <string>
#include <utility>
#include <vector>

struct WeatherGridPoint {
    double lat = 0.0;
    double lon = 0.0;
    PointForecast forecast;
};

class OpenMeteoClient {
public:
    static std::string BuildEcmwfUrl(double lat, double lon, int forecastDays = 15);
    static std::string BuildBestMatchUrl(double lat, double lon, int forecastDays = 15);
    static std::string BuildMarineUrl(double lat, double lon, int forecastDays = 15);

    static bool FetchPointForecast(double lat, double lon, bool useBestMatch,
                                   PointForecast& outForecast, std::string& outError,
                                   int forecastDays = 15);

    // Batch-fetches multiple lat/lon points along a route in a single HTTP request per API.
    static bool FetchBatchForecasts(const std::vector<std::pair<double, double>>& coords,
                                    bool useBestMatch,
                                    std::vector<PointForecast>& outForecasts,
                                    std::string& outError,
                                    int forecastDays = 15);

    // Fetches a gridN x gridN weather grid over a bounding box in a single batch call.
    static bool FetchGridForecasts(double minLat, double maxLat, double minLon, double maxLon,
                                   int gridN, bool useBestMatch,
                                   std::vector<WeatherGridPoint>& outGrid,
                                   std::string& outError,
                                   int forecastDays = 7);

    static bool SaveForecastCache(const PointForecast& forecast);
    static bool LoadForecastCache(PointForecast& outForecast);
};
