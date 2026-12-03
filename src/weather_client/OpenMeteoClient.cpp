#include "OpenMeteoClient.h"
#include <iomanip>
#include <sstream>

std::string OpenMeteoClient::BuildEcmwfUrl(double lat, double lon, int forecastDays) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(4)
        << "https://api.open-meteo.com/v1/ecmwf"
        << "?latitude=" << lat
        << "&longitude=" << lon
        << "&hourly=wind_speed_10m,wind_direction_10m,wind_gusts_10m,pressure_msl"
        << "&wind_speed_unit=kn"
        << "&timezone=UTC"
        << "&cell_selection=sea"
        << "&forecast_days=" << forecastDays;
    return oss.str();
}

std::string OpenMeteoClient::BuildMarineUrl(double lat, double lon, int forecastDays) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(4)
        << "https://marine-api.open-meteo.com/v1/marine"
        << "?latitude=" << lat
        << "&longitude=" << lon
        << "&hourly=wave_height,wind_wave_height,wind_wave_direction,wind_wave_period,"
        << "swell_wave_height,swell_wave_direction,swell_wave_period,"
        << "ocean_current_velocity,ocean_current_direction"
        << "&velocity_unit=kn"
        << "&timezone=UTC"
        << "&cell_selection=sea"
        << "&forecast_days=" << forecastDays;
    return oss.str();
}