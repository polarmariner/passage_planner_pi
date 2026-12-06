#include "IceChartManager.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kRadToDeg = 180.0 / kPi;

std::string GetCacheDir() {
#ifdef _WIN32
    const char* base = std::getenv("LOCALAPPDATA");
    fs::path dir = base ? fs::path(base) / "passage_planner_pi" / "ice_cache"
                        : fs::temp_directory_path() / "passage_planner_pi_ice";
#else
    const char* home = std::getenv("HOME");
    fs::path dir = home ? fs::path(home) / ".passage_planner_pi" / "ice_cache"
                        : fs::temp_directory_path() / "passage_planner_pi_ice";
#endif
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir.string();
}

std::string ToLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string Trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) start++;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) end--;
    return s.substr(start, end - start);
}

uint32_t ReadBE32(const unsigned char* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8)  |
           (static_cast<uint32_t>(p[3]));
}

uint16_t ReadLE16(const unsigned char* p) {
    uint16_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

int32_t ReadLE32(const unsigned char* p) {
    int32_t v = 0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

double ReadLEDouble(const unsigned char* p) {
    double v = 0.0;
    std::memcpy(&v, p, sizeof(v));
    return v;
}

std::string ExtractDateFromText(const std::string& text) {
    for (size_t i = 0; i + 7 < text.size(); ++i) {
        if (text[i] == '2' && text[i + 1] == '0' &&
            std::isdigit(static_cast<unsigned char>(text[i + 2])) &&
            std::isdigit(static_cast<unsigned char>(text[i + 3])) &&
            std::isdigit(static_cast<unsigned char>(text[i + 4])) &&
            std::isdigit(static_cast<unsigned char>(text[i + 5])) &&
            std::isdigit(static_cast<unsigned char>(text[i + 6]))) {

            int year = std::stoi(text.substr(i, 4));
            if (year < 2015 || year > 2035) continue;

            if (i + 7 < text.size() && std::isdigit(static_cast<unsigned char>(text[i + 7]))) {
                int month = std::stoi(text.substr(i + 4, 2));
                int day   = std::stoi(text.substr(i + 6, 2));
                if (month >= 1 && month <= 12 && day >= 1 && day <= 31) {
                    char buf[16];
                    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", year, month, day);
                    return buf;
                }
            }

            int doy = std::stoi(text.substr(i + 4, 3));
            if (doy >= 1 && doy <= 366) {
                std::tm t{};
                t.tm_year = year - 1900;
                t.tm_mon = 0;
                t.tm_mday = doy;
                std::mktime(&t);
                char buf[16];
                std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d",
                              t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
                return buf;
            }
        }
    }
    return "";
}

void PolarStereoToLatLon(double x, double y, bool isSouth, double centralMeridianDeg,
                         double& outLat, double& outLon) {
    constexpr double R = 6378137.0;
    double rho = std::hypot(x, y);
    if (rho < 1e-6) {
        outLat = isSouth ? -90.0 : 90.0;
        outLon = 0.0;
        return;
    }
    double k0 = (1.0 + std::sin(70.0 * kPi / 180.0)) * 0.5;
    double c = 2.0 * std::atan(rho / (2.0 * R * k0));
    if (isSouth) {
        outLat = -(kPi * 0.5 - c) * kRadToDeg;
        outLon = centralMeridianDeg + std::atan2(x, y) * kRadToDeg;
    } else {
        outLat = (kPi * 0.5 - c) * kRadToDeg;
        outLon = centralMeridianDeg + std::atan2(x, -y) * kRadToDeg;
    }
    while (outLon > 180.0) outLon -= 360.0;
    while (outLon < -180.0) outLon += 360.0;
}

struct DbfRecordAttr {
    std::string ct;
    std::string iceCode;
    std::string polyType;
};

bool ReadDbfAttributes(const std::string& dbfPath, std::vector<DbfRecordAttr>& outRows,
                       std::string& outHeaderDate) {
    std::ifstream ifs(dbfPath, std::ios::binary);
    if (!ifs) return false;

    std::vector<unsigned char> buf((std::istreambuf_iterator<char>(ifs)),
                                    std::istreambuf_iterator<char>());
    if (buf.size() < 32) return false;

    int yy = 1900 + static_cast<int>(buf[1]);
    int mm = static_cast<int>(buf[2]);
    int dd = static_cast<int>(buf[3]);
    if (yy >= 2000 && yy <= 2099 && mm >= 1 && mm <= 12 && dd >= 1 && dd <= 31) {
        char dbuf[16];
        std::snprintf(dbuf, sizeof(dbuf), "%04d-%02d-%02d", yy, mm, dd);
        outHeaderDate = dbuf;
    }

    uint32_t numRecords = static_cast<uint32_t>(ReadLE32(buf.data() + 4));
    uint16_t headerLen  = ReadLE16(buf.data() + 8);
    uint16_t recordLen  = ReadLE16(buf.data() + 10);
    if (recordLen == 0 || headerLen >= buf.size()) return false;

    struct FieldDef {
        std::string name;
        size_t offset = 0;
        size_t len = 0;
    };
    std::vector<FieldDef> fields;
    size_t fieldOffset = 1;

    for (size_t pos = 32; pos + 32 <= headerLen && buf[pos] != 0x0D; pos += 32) {
        char rawName[12] = {};
        std::memcpy(rawName, buf.data() + pos, 11);
        std::string fname = ToLower(Trim(rawName));
        size_t flen = static_cast<size_t>(buf[pos + 16]);
        fields.push_back({fname, fieldOffset, flen});
        fieldOffset += flen;
    }

    outRows.clear();
    outRows.reserve(numRecords);

    for (uint32_t r = 0; r < numRecords; ++r) {
        size_t recStart = static_cast<size_t>(headerLen) + static_cast<size_t>(r) * recordLen;
        if (recStart + recordLen > buf.size()) break;

        DbfRecordAttr attr;
        for (const auto& f : fields) {
            if (f.offset + f.len > recordLen) continue;
            std::string val = Trim(std::string(reinterpret_cast<const char*>(buf.data() + recStart + f.offset), f.len));
            if (f.name == "ct" || f.name == "conc") {
                attr.ct = val;
            } else if (f.name == "icecode" || f.name == "ice_type" || f.name == "icetype" || f.name == "class") {
                attr.iceCode = val;
            } else if (f.name == "poly_type" || f.name == "polytype") {
                attr.polyType = val;
            }
        }
        outRows.push_back(std::move(attr));
    }
    return !outRows.empty();
}

bool ApplyWmoColor(IceFeature& feat, const DbfRecordAttr& attr) {
    std::string pt = ToLower(attr.polyType);
    std::string ic = ToLower(attr.iceCode);
    std::string ct = Trim(attr.ct);

    if (pt == "l" || pt == "w" || ct == "00" || ic == "ice free" || ic == "land") {
        return false;
    }

    if (ct == "92" || ic.find("fast") != std::string::npos || ic == "fa") {
        feat.r = 156; feat.g = 163; feat.b = 175; feat.a = 255;
        return true;
    }
    if (ct == "90" || ct == "91" || ic.find("pack") != std::string::npos || ic.find("very close") != std::string::npos) {
        feat.r = 239; feat.g = 68; feat.b = 68; feat.a = 255;
        return true;
    }
    if (ct == "70" || ct == "78" || ct == "79" || ct == "80" || ct == "81" || ct == "89" ||
        ic.find("close drift") != std::string::npos) {
        feat.r = 249; feat.g = 115; feat.b = 22; feat.a = 255;
        return true;
    }
    if (ct == "40" || ct == "46" || ct == "50" || ct == "56" || ct == "60" || ct == "67" ||
        ic.find("miz") != std::string::npos || ic.find("marginal") != std::string::npos ||
        ic.find("open drift") != std::string::npos) {
        feat.r = 250; feat.g = 204; feat.b = 21; feat.a = 255;
        return true;
    }
    if (ct == "10" || ct == "13" || ct == "20" || ct == "23" || ct == "30" || ct == "34" ||
        ic.find("very open") != std::string::npos) {
        feat.r = 34; feat.g = 197; feat.b = 94; feat.a = 255;
        return true;
    }
    if (ct == "01" || ct == "02" || ic.find("open water") != std::string::npos) {
        feat.r = 56; feat.g = 189; feat.b = 248; feat.a = 180;
        return true;
    }

    // Unlabelled / ice-edge boundary: crisp white-silver outline with NO fill (a = 0)
    feat.r = 226; feat.g = 232; feat.b = 240; feat.a = 0;
    return true;
}

void AssignWmoColorFromText(IceFeature& feat, const std::string& contextText) {
    DbfRecordAttr attr;
    attr.iceCode = contextText;
    ApplyWmoColor(feat, attr);
}

} // namespace

bool IceChartManager::ParseKmlString(const std::string& kml, std::vector<IceFeature>& outFeatures,
                                     std::string& outDate) const {
    if (outDate.empty()) {
        outDate = ExtractDateFromText(kml.substr(0, std::min<size_t>(kml.size(), 2000)));
    }

    size_t pos = 0;
    size_t initialCount = outFeatures.size();

    while (true) {
        size_t pmStart = kml.find("<Placemark", pos);
        if (pmStart == std::string::npos) break;
        size_t pmEnd = kml.find("</Placemark>", pmStart);
        if (pmEnd == std::string::npos) break;

        std::string block = kml.substr(pmStart, pmEnd - pmStart);
        pos = pmEnd + 12;

        std::string name;
        size_t nStart = block.find("<name>");
        size_t nEnd = block.find("</name>");
        if (nStart != std::string::npos && nEnd != std::string::npos && nEnd > nStart + 6) {
            name = block.substr(nStart + 6, nEnd - (nStart + 6));
        }

        bool isPoly = (block.find("<Polygon") != std::string::npos);

        size_t cPos = 0;
        while (true) {
            size_t cStart = block.find("<coordinates>", cPos);
            if (cStart == std::string::npos) break;
            size_t cEnd = block.find("</coordinates>", cStart);
            if (cEnd == std::string::npos) break;

            std::string coordText = block.substr(cStart + 13, cEnd - (cStart + 13));
            cPos = cEnd + 14;

            IceFeature feat;
            feat.name = name;
            feat.isPolygon = isPoly;
            AssignWmoColorFromText(feat, name + " " + block.substr(0, std::min<size_t>(block.size(), 400)));

            std::istringstream iss(coordText);
            std::string token;
            while (iss >> token) {
                size_t comma1 = token.find(',');
                if (comma1 == std::string::npos) continue;
                size_t comma2 = token.find(',', comma1 + 1);

                double lon = std::strtod(token.substr(0, comma1).c_str(), nullptr);
                std::string latStr = (comma2 == std::string::npos)
                                         ? token.substr(comma1 + 1)
                                         : token.substr(comma1 + 1, comma2 - comma1 - 1);
                double lat = std::strtod(latStr.c_str(), nullptr);

                if (lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0) {
                    feat.points.push_back({lat, lon});
                }
            }

            if (feat.points.size() >= 2) {
                outFeatures.push_back(std::move(feat));
            }
        }
    }

    return outFeatures.size() > initialCount;
}

bool IceChartManager::ParseShpFile(const std::string& shpPath, const std::string& prjHint,
                                   std::vector<IceFeature>& outFeatures, std::string& outDate) const {
    std::ifstream ifs(shpPath, std::ios::binary);
    if (!ifs) return false;

    std::vector<unsigned char> buf((std::istreambuf_iterator<char>(ifs)),
                                    std::istreambuf_iterator<char>());
    if (buf.size() < 100) return false;

    if (outDate.empty()) {
        outDate = ExtractDateFromText(fs::path(shpPath).filename().string());
    }

    std::vector<DbfRecordAttr> dbfRows;
    std::string dbfDate;
    fs::path dbfPath = fs::path(shpPath);
    dbfPath.replace_extension(".dbf");
    if (fs::exists(dbfPath)) {
        ReadDbfAttributes(dbfPath.string(), dbfRows, dbfDate);
        if (outDate.empty() && !dbfDate.empty()) {
            outDate = dbfDate;
        }
    }

    std::string prjLow = ToLower(prjHint + " " + shpPath);
    bool isSouth = (prjLow.find("south") != std::string::npos ||
                    prjLow.find("antarc") != std::string::npos ||
                    prjLow.find("latitude_of_origin\",-90") != std::string::npos);

    double centralMeridian = 0.0;
    size_t cmPos = prjLow.find("central_meridian\",");
    if (cmPos != std::string::npos) {
        centralMeridian = std::strtod(prjLow.c_str() + cmPos + 18, nullptr);
    }

    size_t initialCount = outFeatures.size();
    size_t offset = 100;
    size_t recordIndex = 0;

    while (offset + 8 <= buf.size()) {
        uint32_t contentWords = ReadBE32(buf.data() + offset + 4);
        size_t contentBytes = static_cast<size_t>(contentWords) * 2;
        offset += 8;
        if (offset + contentBytes > buf.size() || contentBytes < 4) break;

        int32_t shapeType = ReadLE32(buf.data() + offset);
        bool isPoly = (shapeType == 5 || shapeType == 15 || shapeType == 25);
        bool isLine = (shapeType == 3 || shapeType == 13 || shapeType == 23);

        if ((isPoly || isLine) && contentBytes >= 44) {
            int32_t numParts  = ReadLE32(buf.data() + offset + 36);
            int32_t numPoints = ReadLE32(buf.data() + offset + 40);

            size_t partsOffset  = offset + 44;
            size_t pointsOffset = partsOffset + static_cast<size_t>(numParts) * 4;

            bool keepRecord = true;
            IceFeature colorTemplate;
            if (recordIndex < dbfRows.size()) {
                keepRecord = ApplyWmoColor(colorTemplate, dbfRows[recordIndex]);
            } else {
                AssignWmoColorFromText(colorTemplate, shpPath);
            }

            if (keepRecord && numParts > 0 && numPoints > 1 &&
                pointsOffset + static_cast<size_t>(numPoints) * 16 <= offset + contentBytes) {

                for (int32_t p = 0; p < numParts; ++p) {
                    int32_t startIdx = ReadLE32(buf.data() + partsOffset + static_cast<size_t>(p) * 4);
                    int32_t endIdx = (p + 1 < numParts)
                                         ? ReadLE32(buf.data() + partsOffset + static_cast<size_t>(p + 1) * 4)
                                         : numPoints;
                    if (startIdx < 0 || endIdx > numPoints || endIdx - startIdx < 2) continue;

                    IceFeature feat = colorTemplate;
                    feat.isPolygon = isPoly;

                    for (int32_t i = startIdx; i < endIdx; ++i) {
                        const unsigned char* ptPtr = buf.data() + pointsOffset + static_cast<size_t>(i) * 16;
                        double x = ReadLEDouble(ptPtr);
                        double y = ReadLEDouble(ptPtr + 8);

                        double lat = y, lon = x;
                        if (std::abs(x) > 180.0 || std::abs(y) > 90.0) {
                            PolarStereoToLatLon(x, y, isSouth, centralMeridian, lat, lon);
                        }

                        if (lat >= -90.0 && lat <= 90.0 && lon >= -180.0 && lon <= 180.0) {
                            feat.points.push_back({lat, lon});
                        }
                    }

                    if (feat.points.size() >= 2) {
                        outFeatures.push_back(std::move(feat));
                    }
                }
            }
        }
        offset += contentBytes;
        recordIndex++;
    }

    return outFeatures.size() > initialCount;
}

bool IceChartManager::ExtractArchiveAndParse(const std::string& archivePath, const std::string& workDir,
                                             std::vector<IceFeature>& outFeatures, std::string& outDate,
                                             std::string& outError) const {
    std::error_code ec;
    fs::remove_all(workDir, ec);
    fs::create_directories(workDir, ec);

    std::string cmd = "tar -xf \"" + archivePath + "\" -C \"" + workDir + "\"";
    if (std::system(cmd.c_str()) != 0) {
        outError = "Failed to unpack archive.";
        return false;
    }

    if (outDate.empty()) {
        outDate = ExtractDateFromText(fs::path(archivePath).filename().string());
    }

    std::string prjText;
    for (const auto& entry : fs::recursive_directory_iterator(workDir, ec)) {
        if (entry.is_regular_file() && ToLower(entry.path().extension().string()) == ".prj") {
            std::ifstream ifs(entry.path());
            std::ostringstream ss;
            ss << ifs.rdbuf();
            prjText = ss.str();
            break;
        }
    }

    bool parsedAny = false;
    for (const auto& entry : fs::recursive_directory_iterator(workDir, ec)) {
        if (!entry.is_regular_file()) continue;
        std::string ext = ToLower(entry.path().extension().string());

        if (ext == ".kml") {
            std::ifstream ifs(entry.path());
            std::ostringstream ss;
            ss << ifs.rdbuf();
            if (ParseKmlString(ss.str(), outFeatures, outDate)) parsedAny = true;
        } else if (ext == ".shp") {
            if (ParseShpFile(entry.path().string(), prjText, outFeatures, outDate)) parsedAny = true;
        }
    }

    if (!parsedAny) {
        outError = "No KML or Shapefile ice vectors found in archive.";
    }
    return parsedAny;
}

void IceChartManager::SaveLayerManifestLocked() const {
    fs::path manifest = fs::path(GetCacheDir()) / "layers.txt";
    std::ofstream ofs(manifest);
    if (!ofs) return;
    for (const auto& l : m_layers) {
        ofs << l.id << "|" << l.displayName << "|" << l.sourcePath << "|" << (l.visible ? "1" : "0") << "\n";
    }
}

void IceChartManager::UpsertLayer(IceChartLayer&& layer) {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (auto& existing : m_layers) {
        if (existing.id == layer.id) {
            existing = std::move(layer);
            m_overlayVisible = true;
            SaveLayerManifestLocked();
            return;
        }
    }
    m_layers.push_back(std::move(layer));
    m_overlayVisible = true;
    SaveLayerManifestLocked();
}

bool IceChartManager::DownloadProvider(const IceProviderInfo& provider, std::string& outStatus) {
    if (provider.downloadUrl.empty()) {
        outStatus = "Click 'Web' for " + provider.displayName + ", then drag & drop file here.";
        return false;
    }

    std::string cacheDir = GetCacheDir();
    fs::path dlPath = fs::path(cacheDir) / (provider.key + ".zip");
    fs::path extractDir = fs::path(cacheDir) / (provider.key + "_extracted");

    std::string cmd = "curl -sSL --fail --max-time 30 -o \"" + dlPath.string() + "\" \"" + provider.downloadUrl + "\"";
    if (std::system(cmd.c_str()) != 0 || !fs::exists(dlPath)) {
        outStatus = "Download failed for " + provider.displayName + " (check connection).";
        return false;
    }

    IceChartLayer layer;
    layer.id = provider.key;
    layer.displayName = provider.displayName;
    layer.sourcePath = dlPath.string();
    layer.visible = true;

    std::string err;
    if (!ExtractArchiveAndParse(dlPath.string(), extractDir.string(), layer.features, layer.publishedDate, err)) {
        outStatus = err;
        return false;
    }

    if (layer.publishedDate.empty()) layer.publishedDate = "Unknown date";
    size_t count = layer.features.size();
    std::string pub = layer.publishedDate;
    UpsertLayer(std::move(layer));

    outStatus = "Loaded " + provider.displayName + " (Pub: " + pub + ", " + std::to_string(count) + " polygons).";
    return true;
}

bool IceChartManager::LoadLocalFile(const std::string& filePath, std::string& outStatus) {
    fs::path p(filePath);
    if (!fs::exists(p)) {
        outStatus = "File not found.";
        return false;
    }

    IceChartLayer layer;
    layer.id = p.filename().string();
    layer.displayName = p.stem().string();
    layer.visible = true;

    fs::path cachedCopy = fs::path(GetCacheDir()) / ("local_" + p.filename().string());
    std::error_code copyEc;
    fs::copy_file(p, cachedCopy, fs::copy_options::overwrite_existing, copyEc);
    layer.sourcePath = fs::exists(cachedCopy) ? cachedCopy.string() : filePath;

    std::string ext = ToLower(p.extension().string());
    bool ok = false;
    std::string err;

    if (ext == ".kmz" || ext == ".zip") {
        fs::path extractDir = fs::path(GetCacheDir()) / ("local_" + p.stem().string());
        ok = ExtractArchiveAndParse(layer.sourcePath, extractDir.string(), layer.features, layer.publishedDate, err);
    } else if (ext == ".kml") {
        std::ifstream ifs(layer.sourcePath);
        std::ostringstream ss;
        ss << ifs.rdbuf();
        ok = ParseKmlString(ss.str(), layer.features, layer.publishedDate);
        if (!ok) err = "No ice vectors found in KML.";
    } else if (ext == ".shp") {
        std::string prjText;
        fs::path prjPath = p;
        prjPath.replace_extension(".prj");
        if (fs::exists(prjPath)) {
            std::ifstream ifs(prjPath);
            std::ostringstream ss;
            ss << ifs.rdbuf();
            prjText = ss.str();
        }
        ok = ParseShpFile(layer.sourcePath, prjText, layer.features, layer.publishedDate);
        if (!ok) err = "No ice vectors found in Shapefile.";
    } else {
        outStatus = "Drop a .kmz, .kml, .zip, or .shp ice chart file.";
        return false;
    }

    if (!ok || layer.features.empty()) {
        outStatus = err.empty() ? "Failed to parse ice file." : err;
        return false;
    }

    if (layer.publishedDate.empty()) layer.publishedDate = "Unknown date";
    size_t count = layer.features.size();
    std::string pub = layer.publishedDate;
    UpsertLayer(std::move(layer));

    outStatus = "Imported " + p.filename().string() + " (Pub: " + pub + ", " + std::to_string(count) + " polygons).";
    return true;
}

void IceChartManager::LoadCachedLayers() {
    fs::path manifest = fs::path(GetCacheDir()) / "layers.txt";
    std::ifstream ifs(manifest);
    if (!ifs) return;

    std::vector<IceChartLayer> restored;
    std::string line;
    while (std::getline(ifs, line)) {
        if (line.empty()) continue;
        std::stringstream ss(line);
        std::string id, name, pathStr, visStr;
        if (!std::getline(ss, id, '|') || !std::getline(ss, name, '|') ||
            !std::getline(ss, pathStr, '|') || !std::getline(ss, visStr)) {
            continue;
        }
        if (!fs::exists(pathStr)) continue;

        IceChartLayer layer;
        layer.id = id;
        layer.displayName = name;
        layer.sourcePath = pathStr;
        layer.visible = (visStr == "1");

        std::string ext = ToLower(fs::path(pathStr).extension().string());
        std::string err;
        bool ok = false;

        if (ext == ".kmz" || ext == ".zip") {
            fs::path extractDir = fs::path(GetCacheDir()) / (id + "_extracted");
            ok = ExtractArchiveAndParse(pathStr, extractDir.string(), layer.features, layer.publishedDate, err);
        } else if (ext == ".kml") {
            std::ifstream kifs(pathStr);
            std::ostringstream kss;
            kss << kifs.rdbuf();
            ok = ParseKmlString(kss.str(), layer.features, layer.publishedDate);
        } else if (ext == ".shp") {
            ok = ParseShpFile(pathStr, "", layer.features, layer.publishedDate);
        }

        if (ok && !layer.features.empty()) {
            if (layer.publishedDate.empty()) layer.publishedDate = "Unknown date";
            restored.push_back(std::move(layer));
        }
    }

    if (!restored.empty()) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_layers = std::move(restored);
        m_overlayVisible = true;
    }
}

std::vector<IceLayerSummary> IceChartManager::GetLayerSummaries() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<IceLayerSummary> out;
    out.reserve(m_layers.size());
    for (const auto& l : m_layers) {
        out.push_back({l.id, l.displayName, l.publishedDate, l.visible, l.features.size()});
    }
    return out;
}

void IceChartManager::SetLayerVisible(const std::string& id, bool visible) {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (auto& l : m_layers) {
        if (l.id == id) {
            l.visible = visible;
            SaveLayerManifestLocked();
            return;
        }
    }
}

void IceChartManager::RemoveLayer(const std::string& id) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_layers.erase(std::remove_if(m_layers.begin(), m_layers.end(),
                                  [&id](const IceChartLayer& l) { return l.id == id; }),
                   m_layers.end());
    SaveLayerManifestLocked();
}

void IceChartManager::SetOverlayVisible(bool visible) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_overlayVisible = visible;
}

bool IceChartManager::IsOverlayVisible() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_overlayVisible;
}

void IceChartManager::SetFillOpacity(int percent) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_fillOpacityPercent = std::clamp(percent, 0, 100);
}

int IceChartManager::GetFillOpacity() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_fillOpacityPercent;
}

std::vector<IceFeature> IceChartManager::GetFeatures() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<IceFeature> out;
    if (!m_overlayVisible) return out;
    double scale = static_cast<double>(m_fillOpacityPercent) / 100.0;
    for (const auto& l : m_layers) {
        if (!l.visible) continue;
        for (auto feat : l.features) {
            feat.a = static_cast<unsigned char>(std::clamp(std::round(feat.a * scale), 0.0, 255.0));
            out.push_back(std::move(feat));
        }
    }
    return out;
}
