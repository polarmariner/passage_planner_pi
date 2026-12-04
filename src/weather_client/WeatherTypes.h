#pragma once

#include <string>
#include <vector>

struct WeatherPoint {
    std::string isoTime;        // UTC ISO-8601 timestamp (e.g. "2026-12-03T12:00")

    // Atmospheric (ECMWF IFS 9 km)
    double windSpeedKn = 0.0;   // knots
    double windGustKn = 0.0;    // knots
    double windDirFrom = 0.0;   // degrees true (COMING FROM)
    double pressureHpa = 0.0;   // hPa (MSL)

    // Marine (Open-Meteo Marine / ECMWF WAM)
    double waveHeightM = 0.0;       // Significant wave height (m)
    double windWaveHeightM = 0.0;   // Wind wave height (m)
    double windWaveDirFrom = 0.0;   // degrees true (COMING FROM)
    double windWavePeriodS = 0.0;   // seconds

    double swellHeightM = 0.0;      // Primary swell height (m)
    double swellDirFrom = 0.0;      // degrees true (COMING FROM)
    double swellPeriodS = 0.0;      // seconds

    double currentSpeedKn = 0.0;    // knots
    double currentDirTo = 0.0;      // degrees true (GOING TOWARDS)
};

struct PointForecast {
    double lat = 0.0;
    double lon = 0.0;
    std::string fetchedAtUtc;
    std::string modelRunUtc;
    std::vector<WeatherPoint> hourly;
};