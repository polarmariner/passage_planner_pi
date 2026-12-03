#pragma once

#include "WeatherTypes.h"
#include <string>

class OpenMeteoClient {
public:
    // Builds the Open-Meteo ECMWF IFS atmospheric forecast URL (knots, UTC, sea cell preference)
    static std::string BuildEcmwfUrl(double lat, double lon, int forecastDays = 7);

    // Builds the Open-Meteo Marine forecast URL (wind waves, swell, currents, sea cell preference)
    static std::string BuildMarineUrl(double lat, double lon, int forecastDays = 7);
};