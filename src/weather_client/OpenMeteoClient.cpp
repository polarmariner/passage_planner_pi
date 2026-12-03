#include "OpenMeteoClient.h"
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <iomanip>
#include <sstream>

#ifdef _WIN32
#define POPEN _popen
#define PCLOSE _pclose
#else
#define POPEN popen
#define PCLOSE pclose
#endif

namespace {

bool HttpGet(const std::string& url, std::string& outBody, std::string& outError) {
    std::string cmd = "curl -sS --fail --max-time 15 \"" + url + "\"";
    FILE* pipe = POPEN(cmd.c_str(), "r");
    if (!pipe) {
        outError = "Failed to launch curl.";
        return false;
    }

    char buffer[4096];
    outBody.clear();
    while (fgets(buffer, sizeof(buffer), pipe) != nullptr) {
        outBody += buffer;
    }

    int rc = PCLOSE(pipe);
    if (rc != 0 || outBody.empty()) {
        outError = "HTTP request failed (curl exit " + std::to_string(rc) + ").";
        return false;
    }
    return true;
}

// Extracts the raw text inside the JSON array for a given key inside the "hourly" block.
bool ExtractHourlyArrayRaw(const std::string& json, const std::string& key, std::string& outArray) {
    size_t hourlyPos = json.find("\"hourly\":");
    if (hourlyPos == std::string::npos) return false;

    std::string needle = "\"" + key + "\":";
    size_t keyPos = json.find(needle, hourlyPos);
    if (keyPos == std::string::npos) return false;

    size_t openBracket = json.find('[', keyPos + needle.size());
    if (openBracket == std::string::npos) return false;

    size_t closeBracket = json.find(']', openBracket);
    if (closeBracket == std::string::npos) return false;

    outArray = json.substr(openBracket + 1, closeBracket - openBracket - 1);
    return true;
}

std::vector<std::string> ParseStringArray(const std::string& json, const std::string& key) {
    std::vector<std::string> result;
    std::string raw;
    if (!ExtractHourlyArrayRaw(json, key, raw)) return result;

    std::stringstream ss(raw);
    std::string item;
    while (std::getline(ss, item, ',')) {
        size_t firstQuote = item.find('"');
        size_t lastQuote = item.rfind('"');
        if (firstQuote != std::string::npos && lastQuote != std::string::npos && lastQuote > firstQuote) {
            result.push_back(item.substr(firstQuote + 1, lastQuote - firstQuote - 1));
        } else {
            result.push_back("");
        }
    }
    return result;
}

std::vector<double> ParseDoubleArray(const std::string& json, const std::string& key) {
    std::vector<double> result;
    std::string raw;
    if (!ExtractHourlyArrayRaw(json, key, raw)) return result;

    std::stringstream ss(raw);
    std::string item;
    while (std::getline(ss, item, ',')) {
        if (item.find("null") != std::string::npos || item.empty()) {
            result.push_back(0.0);
        } else {
            result.push_back(std::strtod(item.c_str(), nullptr));
        }
    }
    return result;
}

double SafeAt(const std::vector<double>& v, size_t i) {
    return (i < v.size()) ? v[i] : 0.0;
}

std::string CurrentUtcIso() {
    std::time_t now = std::time(nullptr);
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &now);
#else
    gmtime_r(&now, &utc);
#endif
    std::ostringstream oss;
    oss << std::put_time(&utc, "%Y-%m-%d %H:%M UTC");
    return oss.str();
}

} // namespace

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

std::string OpenMeteoClient::BuildBestMatchUrl(double lat, double lon, int forecastDays) {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(4)
        << "https://api.open-meteo.com/v1/forecast"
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

bool OpenMeteoClient::FetchPointForecast(double lat, double lon, bool useBestMatch,
                                         PointForecast& outForecast, std::string& outError) {
    std::string atmoUrl = useBestMatch ? BuildBestMatchUrl(lat, lon) : BuildEcmwfUrl(lat, lon);
    std::string marineUrl = BuildMarineUrl(lat, lon);

    std::string atmoJson;
    if (!HttpGet(atmoUrl, atmoJson, outError)) {
        outError = "Atmospheric fetch failed: " + outError;
        return false;
    }

    // Marine data is optional (e.g. if a point falls inland), so don't fail the whole fetch if it errors
    std::string marineJson;
    std::string marineErr;
    bool hasMarine = HttpGet(marineUrl, marineJson, marineErr);

    auto times = ParseStringArray(atmoJson, "time");
    if (times.empty()) {
        outError = "No hourly data returned by Open-Meteo.";
        return false;
    }

    auto windSpd = ParseDoubleArray(atmoJson, "wind_speed_10m");
    auto windDir = ParseDoubleArray(atmoJson, "wind_direction_10m");
    auto windGst = ParseDoubleArray(atmoJson, "wind_gusts_10m");
    auto press   = ParseDoubleArray(atmoJson, "pressure_msl");

    std::vector<double> waveH, windWaveH, windWaveDir, windWavePer;
    std::vector<double> swellH, swellDir, swellPer, currSpd, currDir;

    if (hasMarine) {
        waveH       = ParseDoubleArray(marineJson, "wave_height");
        windWaveH   = ParseDoubleArray(marineJson, "wind_wave_height");
        windWaveDir = ParseDoubleArray(marineJson, "wind_wave_direction");
        windWavePer = ParseDoubleArray(marineJson, "wind_wave_period");
        swellH      = ParseDoubleArray(marineJson, "swell_wave_height");
        swellDir    = ParseDoubleArray(marineJson, "swell_wave_direction");
        swellPer    = ParseDoubleArray(marineJson, "swell_wave_period");
        currSpd     = ParseDoubleArray(marineJson, "ocean_current_velocity");
        currDir     = ParseDoubleArray(marineJson, "ocean_current_direction");
    }

    outForecast.lat = lat;
    outForecast.lon = lon;
    outForecast.fetchedAtUtc = CurrentUtcIso();
    outForecast.hourly.clear();
    outForecast.hourly.reserve(times.size());

    for (size_t i = 0; i < times.size(); ++i) {
        WeatherPoint pt;
        pt.isoTime         = times[i];
        pt.windSpeedKn     = SafeAt(windSpd, i);
        pt.windDirFrom     = SafeAt(windDir, i);
        pt.windGustKn      = SafeAt(windGst, i);
        pt.pressureHpa     = SafeAt(press, i);
        pt.waveHeightM     = SafeAt(waveH, i);
        pt.windWaveHeightM = SafeAt(windWaveH, i);
        pt.windWaveDirFrom = SafeAt(windWaveDir, i);
        pt.windWavePeriodS = SafeAt(windWavePer, i);
        pt.swellHeightM    = SafeAt(swellH, i);
        pt.swellDirFrom    = SafeAt(swellDir, i);
        pt.swellPeriodS    = SafeAt(swellPer, i);
        pt.currentSpeedKn  = SafeAt(currSpd, i);
        pt.currentDirTo    = SafeAt(currDir, i);
        outForecast.hourly.push_back(pt);
    }

    return true;
}