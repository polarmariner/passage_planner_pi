#include "OpenMeteoClient.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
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
    std::string cmd = "curl -sS --fail --max-time 25 \"" + url + "\"";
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

std::vector<std::string> SplitJsonObjects(const std::string& json) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < json.size() && std::isspace(static_cast<unsigned char>(json[i]))) ++i;
    if (i >= json.size()) return out;

    if (json[i] == '{') {
        out.push_back(json);
        return out;
    }
    if (json[i] != '[') return out;

    int depth = 0;
    bool inString = false;
    bool escape = false;
    size_t objStart = std::string::npos;

    for (; i < json.size(); ++i) {
        char c = json[i];
        if (escape) { escape = false; continue; }
        if (c == '\\' && inString) { escape = true; continue; }
        if (c == '"') { inString = !inString; continue; }
        if (inString) continue;

        if (c == '{') {
            if (depth == 0) objStart = i;
            depth++;
        } else if (c == '}') {
            depth--;
            if (depth == 0 && objStart != std::string::npos) {
                out.push_back(json.substr(objStart, i - objStart + 1));
                objStart = std::string::npos;
            }
        }
    }
    return out;
}

double SafeAt(const std::vector<double>& v, size_t i) {
    return (i < v.size()) ? v[i] : 0.0;
}

std::string CurrentUtcShort() {
    std::time_t now = std::time(nullptr);
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &now);
#else
    gmtime_r(&now, &utc);
#endif
    std::ostringstream oss;
    oss << std::put_time(&utc, "%H:%M UTC");
    return oss.str();
}

std::string FetchEcmwfModelRunUtc() {
    const char* urls[2] = {
        "https://api.open-meteo.com/data/ecmwf_ifs/static/meta.json",
        "https://api.open-meteo.com/data/ecmwf_ifs025/static/meta.json"
    };

    for (const char* url : urls) {
        std::string body, err;
        if (!HttpGet(url, body, err)) continue;

        std::string key = "\"last_run_initialisation_time\":";
        size_t pos = body.find(key);
        if (pos == std::string::npos) continue;

        long long epoch = std::strtoll(body.c_str() + pos + key.size(), nullptr, 10);
        if (epoch <= 0) continue;

        std::time_t t = static_cast<std::time_t>(epoch);
        std::tm utc{};
#ifdef _WIN32
        gmtime_s(&utc, &t);
#else
        gmtime_r(&t, &utc);
#endif
        std::ostringstream oss;
        oss << std::put_time(&utc, "%Y-%m-%d %HZ");
        return oss.str();
    }
    return "Unknown";
}

bool ParseSingleForecastObject(double lat, double lon,
                               const std::string& atmoObj,
                               const std::string& marineObj,
                               const std::string& fetchedAt,
                               const std::string& modelRun,
                               PointForecast& outForecast) {
    auto times = ParseStringArray(atmoObj, "time");
    if (times.empty()) return false;

    auto windSpd = ParseDoubleArray(atmoObj, "wind_speed_10m");
    auto windDir = ParseDoubleArray(atmoObj, "wind_direction_10m");
    auto windGst = ParseDoubleArray(atmoObj, "wind_gusts_10m");
    auto press   = ParseDoubleArray(atmoObj, "pressure_msl");

    std::vector<double> waveH, windWaveH, windWaveDir, windWavePer;
    std::vector<double> swellH, swellDir, swellPer, currSpd, currDir;

    if (!marineObj.empty()) {
        waveH       = ParseDoubleArray(marineObj, "wave_height");
        windWaveH   = ParseDoubleArray(marineObj, "wind_wave_height");
        windWaveDir = ParseDoubleArray(marineObj, "wind_wave_direction");
        windWavePer = ParseDoubleArray(marineObj, "wind_wave_period");
        swellH      = ParseDoubleArray(marineObj, "swell_wave_height");
        swellDir    = ParseDoubleArray(marineObj, "swell_wave_direction");
        swellPer    = ParseDoubleArray(marineObj, "swell_wave_period");
        currSpd     = ParseDoubleArray(marineObj, "ocean_current_velocity");
        currDir     = ParseDoubleArray(marineObj, "ocean_current_direction");
    }

    outForecast.lat = lat;
    outForecast.lon = lon;
    outForecast.fetchedAtUtc = fetchedAt;
    outForecast.modelRunUtc = modelRun;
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

std::filesystem::path GetWeatherCachePath() {
#ifdef _WIN32
    const char* base = std::getenv("LOCALAPPDATA");
    std::filesystem::path dir = base ? std::filesystem::path(base) / "passage_planner_pi"
                                     : std::filesystem::temp_directory_path() / "passage_planner_pi";
#else
    const char* home = std::getenv("HOME");
    std::filesystem::path dir = home ? std::filesystem::path(home) / ".passage_planner_pi"
                                     : std::filesystem::temp_directory_path() / "passage_planner_pi";
#endif
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir / "weather_cache.txt";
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
                                         PointForecast& outForecast, std::string& outError,
                                         int forecastDays) {
    std::vector<std::pair<double, double>> single = {{lat, lon}};
    std::vector<PointForecast> results;
    if (!FetchBatchForecasts(single, useBestMatch, results, outError, forecastDays) || results.empty()) {
        return false;
    }
    outForecast = std::move(results.front());
    return true;
}

bool OpenMeteoClient::FetchBatchForecasts(const std::vector<std::pair<double, double>>& coords,
                                          bool useBestMatch,
                                          std::vector<PointForecast>& outForecasts,
                                          std::string& outError,
                                          int forecastDays) {
    if (coords.empty()) {
        outError = "No coordinates provided.";
        return false;
    }

    std::ostringstream latList, lonList;
    latList << std::fixed << std::setprecision(4);
    lonList << std::fixed << std::setprecision(4);
    for (size_t i = 0; i < coords.size(); ++i) {
        if (i > 0) { latList << ","; lonList << ","; }
        latList << coords[i].first;
        lonList << coords[i].second;
    }

    std::string atmoBase = useBestMatch
                               ? "https://api.open-meteo.com/v1/forecast"
                               : "https://api.open-meteo.com/v1/ecmwf";

    std::ostringstream atmoUrl;
    atmoUrl << atmoBase
            << "?latitude=" << latList.str()
            << "&longitude=" << lonList.str()
            << "&hourly=wind_speed_10m,wind_direction_10m,wind_gusts_10m,pressure_msl"
            << "&wind_speed_unit=kn&timezone=UTC&cell_selection=sea&forecast_days=" << forecastDays;

    std::ostringstream marineUrl;
    marineUrl << "https://marine-api.open-meteo.com/v1/marine"
              << "?latitude=" << latList.str()
              << "&longitude=" << lonList.str()
              << "&hourly=wave_height,wind_wave_height,wind_wave_direction,wind_wave_period,"
              << "swell_wave_height,swell_wave_direction,swell_wave_period,"
              << "ocean_current_velocity,ocean_current_direction"
              << "&velocity_unit=kn&timezone=UTC&cell_selection=sea&forecast_days=" << forecastDays;

    std::string atmoJson;
    if (!HttpGet(atmoUrl.str(), atmoJson, outError)) {
        outError = "Atmospheric fetch failed: " + outError;
        return false;
    }

    std::string marineJson, marineErr;
    bool hasMarine = HttpGet(marineUrl.str(), marineJson, marineErr);

    auto atmoObjs = SplitJsonObjects(atmoJson);
    auto marineObjs = hasMarine ? SplitJsonObjects(marineJson) : std::vector<std::string>{};

    if (atmoObjs.empty()) {
        outError = "No hourly data returned by Open-Meteo.";
        return false;
    }

    std::string fetchedAt = CurrentUtcShort();
    std::string modelRun = FetchEcmwfModelRunUtc();

    outForecasts.clear();
    outForecasts.reserve(atmoObjs.size());

    for (size_t i = 0; i < atmoObjs.size() && i < coords.size(); ++i) {
        PointForecast pf;
        std::string mObj = (i < marineObjs.size()) ? marineObjs[i] : "";
        if (ParseSingleForecastObject(coords[i].first, coords[i].second,
                                      atmoObjs[i], mObj, fetchedAt, modelRun, pf)) {
            outForecasts.push_back(std::move(pf));
        }
    }

    if (outForecasts.empty()) {
        outError = "Failed to parse Open-Meteo response.";
        return false;
    }
    return true;
}

bool OpenMeteoClient::FetchGridForecasts(double minLat, double maxLat, double minLon, double maxLon,
                                         int gridN, bool useBestMatch,
                                         std::vector<WeatherGridPoint>& outGrid,
                                         std::string& outError,
                                         int forecastDays) {
    gridN = std::clamp(gridN, 2, 8);
    minLat = std::clamp(minLat, -85.0, 85.0);
    maxLat = std::clamp(maxLat, -85.0, 85.0);
    if (maxLat <= minLat) {
        outError = "Invalid latitude bounds for grid.";
        return false;
    }

    std::vector<std::pair<double, double>> coords;
    coords.reserve(static_cast<size_t>(gridN) * static_cast<size_t>(gridN));

    // Row-major grid from south (minLat) to north (maxLat) and west (minLon) to east (maxLon)
    for (int r = 0; r < gridN; ++r) {
        double lat = minLat + (maxLat - minLat) * (static_cast<double>(r) + 0.5) / static_cast<double>(gridN);
        for (int c = 0; c < gridN; ++c) {
            double lon = minLon + (maxLon - minLon) * (static_cast<double>(c) + 0.5) / static_cast<double>(gridN);
            while (lon > 180.0) lon -= 360.0;
            while (lon < -180.0) lon += 360.0;
            coords.push_back({lat, lon});
        }
    }

    std::vector<PointForecast> forecasts;
    if (!FetchBatchForecasts(coords, useBestMatch, forecasts, outError, forecastDays)) {
        return false;
    }

    outGrid.clear();
    outGrid.reserve(forecasts.size());
    for (size_t i = 0; i < forecasts.size() && i < coords.size(); ++i) {
        outGrid.push_back({coords[i].first, coords[i].second, std::move(forecasts[i])});
    }
    return !outGrid.empty();
}

bool OpenMeteoClient::SaveForecastCache(const PointForecast& forecast) {
    if (forecast.hourly.empty()) return false;
    std::ofstream ofs(GetWeatherCachePath());
    if (!ofs) return false;

    ofs << std::fixed << std::setprecision(5)
        << forecast.lat << "|" << forecast.lon << "|"
        << forecast.fetchedAtUtc << "|" << forecast.modelRunUtc << "\n";

    for (const auto& pt : forecast.hourly) {
        ofs << pt.isoTime << ","
            << pt.windSpeedKn << "," << pt.windGustKn << "," << pt.windDirFrom << "," << pt.pressureHpa << ","
            << pt.waveHeightM << "," << pt.windWaveHeightM << "," << pt.windWaveDirFrom << "," << pt.windWavePeriodS << ","
            << pt.swellHeightM << "," << pt.swellDirFrom << "," << pt.swellPeriodS << ","
            << pt.currentSpeedKn << "," << pt.currentDirTo << "\n";
    }
    return true;
}

bool OpenMeteoClient::LoadForecastCache(PointForecast& outForecast) {
    std::ifstream ifs(GetWeatherCachePath());
    if (!ifs) return false;

    std::string header;
    if (!std::getline(ifs, header) || header.empty()) return false;

    std::stringstream hss(header);
    std::string latStr, lonStr, fetched, run;
    if (!std::getline(hss, latStr, '|') || !std::getline(hss, lonStr, '|') ||
        !std::getline(hss, fetched, '|') || !std::getline(hss, run)) {
        return false;
    }

    PointForecast loaded;
    loaded.lat = std::strtod(latStr.c_str(), nullptr);
    loaded.lon = std::strtod(lonStr.c_str(), nullptr);
    loaded.fetchedAtUtc = fetched;
    loaded.modelRunUtc = run;

    std::string line;
    while (std::getline(ifs, line)) {
        if (line.empty()) continue;
        std::stringstream lss(line);
        std::string tok;
        WeatherPoint pt;

        if (!std::getline(lss, pt.isoTime, ',')) continue;
        auto nextD = [&]() {
            return std::getline(lss, tok, ',') ? std::strtod(tok.c_str(), nullptr) : 0.0;
        };
        pt.windSpeedKn     = nextD();
        pt.windGustKn      = nextD();
        pt.windDirFrom     = nextD();
        pt.pressureHpa     = nextD();
        pt.waveHeightM     = nextD();
        pt.windWaveHeightM = nextD();
        pt.windWaveDirFrom = nextD();
        pt.windWavePeriodS = nextD();
        pt.swellHeightM    = nextD();
        pt.swellDirFrom    = nextD();
        pt.swellPeriodS    = nextD();
        pt.currentSpeedKn  = nextD();
        pt.currentDirTo    = nextD();
        loaded.hourly.push_back(std::move(pt));
    }

    if (loaded.hourly.empty()) return false;
    outForecast = std::move(loaded);
    return true;
}
