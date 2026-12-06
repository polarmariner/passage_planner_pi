#include "PassagePlannerPlugin.h"
#include "ui/ViewerDialog.h"
#include <wx/dcmemory.h>
#include <algorithm>
#include <cmath>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <GL/gl.h>
#elif defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl.h>
#else
#include <GL/gl.h>
#endif

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;

double Cross2D(const wxPoint& a, const wxPoint& b, const wxPoint& c) {
    return static_cast<double>(b.x - a.x) * (c.y - a.y) -
           static_cast<double>(b.y - a.y) * (c.x - a.x);
}

bool PointInTriangle(const wxPoint& p, const wxPoint& a, const wxPoint& b, const wxPoint& c) {
    double d1 = Cross2D(p, a, b);
    double d2 = Cross2D(p, b, c);
    double d3 = Cross2D(p, c, a);
    bool hasNeg = (d1 < 0) || (d2 < 0) || (d3 < 0);
    bool hasPos = (d1 > 0) || (d2 > 0) || (d3 > 0);
    return !(hasNeg && hasPos);
}

void DrawFilledPolygonGL(const std::vector<wxPoint>& rawPts) {
    if (rawPts.size() < 3) return;

    std::vector<wxPoint> poly;
    poly.reserve(rawPts.size());
    for (const auto& pt : rawPts) {
        if (poly.empty() || std::abs(pt.x - poly.back().x) + std::abs(pt.y - poly.back().y) >= 2) {
            poly.push_back(pt);
        }
    }
    if (poly.size() >= 2 && poly.front() == poly.back()) poly.pop_back();
    if (poly.size() < 3 || poly.size() > 1500) return;

    double area2 = 0.0;
    for (size_t i = 0; i < poly.size(); ++i) {
        const auto& a = poly[i];
        const auto& b = poly[(i + 1) % poly.size()];
        area2 += static_cast<double>(a.x) * b.y - static_cast<double>(b.x) * a.y;
    }
    if (area2 < 0.0) std::reverse(poly.begin(), poly.end());

    std::vector<size_t> idx(poly.size());
    for (size_t i = 0; i < poly.size(); ++i) idx[i] = i;

    glBegin(GL_TRIANGLES);
    size_t guard = 0;
    while (idx.size() > 3 && guard++ < poly.size() * 2) {
        bool clipped = false;
        for (size_t i = 0; i < idx.size(); ++i) {
            size_t prev = idx[(i + idx.size() - 1) % idx.size()];
            size_t curr = idx[i];
            size_t next = idx[(i + 1) % idx.size()];

            if (Cross2D(poly[prev], poly[curr], poly[next]) <= 0.0) continue;

            bool hasInside = false;
            for (size_t j = 0; j < idx.size(); ++j) {
                size_t test = idx[j];
                if (test == prev || test == curr || test == next) continue;
                if (PointInTriangle(poly[test], poly[prev], poly[curr], poly[next])) {
                    hasInside = true;
                    break;
                }
            }
            if (!hasInside) {
                glVertex2i(poly[prev].x, poly[prev].y);
                glVertex2i(poly[curr].x, poly[curr].y);
                glVertex2i(poly[next].x, poly[next].y);
                idx.erase(idx.begin() + static_cast<ptrdiff_t>(i));
                clipped = true;
                break;
            }
        }
        if (!clipped) break;
    }
    if (idx.size() == 3) {
        glVertex2i(poly[idx[0]].x, poly[idx[0]].y);
        glVertex2i(poly[idx[1]].x, poly[idx[1]].y);
        glVertex2i(poly[idx[2]].x, poly[idx[2]].y);
    }
    glEnd();
}

void DrawScrubMarkerGL(const wxPoint& p, double courseDeg) {
    const float rOuter = 10.0f;
    const float rInner = 6.0f;

    glColor4ub(15, 23, 42, 220);
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(static_cast<float>(p.x), static_cast<float>(p.y));
    for (int i = 0; i <= 24; ++i) {
        double a = (2.0 * kPi * i) / 24.0;
        glVertex2f(static_cast<float>(p.x + rOuter * std::cos(a)),
                   static_cast<float>(p.y + rOuter * std::sin(a)));
    }
    glEnd();

    glColor4ub(34, 211, 238, 255);
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(static_cast<float>(p.x), static_cast<float>(p.y));
    for (int i = 0; i <= 24; ++i) {
        double a = (2.0 * kPi * i) / 24.0;
        glVertex2f(static_cast<float>(p.x + rInner * std::cos(a)),
                   static_cast<float>(p.y + rInner * std::sin(a)));
    }
    glEnd();

    double rad = courseDeg * kDegToRad;
    float dx = static_cast<float>(std::sin(rad));
    float dy = static_cast<float>(-std::cos(rad));
    glLineWidth(2.5f);
    glColor4ub(255, 255, 255, 240);
    glBegin(GL_LINES);
    glVertex2f(static_cast<float>(p.x), static_cast<float>(p.y));
    glVertex2f(static_cast<float>(p.x) + dx * 22.0f, static_cast<float>(p.y) + dy * 22.0f);
    glEnd();
}

void GetOverlayColor(WeatherOverlayMode mode, double val, unsigned char& r, unsigned char& g, unsigned char& b) {
    double t1 = 10.0, t2 = 20.0, t3 = 30.0; // Wind knots
    if (mode == WeatherOverlayMode::Swell) {
        t1 = 1.5; t2 = 3.0; t3 = 5.0; // Metres
    } else if (mode == WeatherOverlayMode::Current) {
        t1 = 0.5; t2 = 1.5; t3 = 2.5; // Knots
    }

    if (val < t1) {
        r = 56; g = 189; b = 248;  // Sky blue
    } else if (val < t2) {
        r = 34; g = 197; b = 94;   // Green
    } else if (val < t3) {
        r = 250; g = 204; b = 21;  // Amber/Yellow
    } else {
        r = 239; g = 68; b = 68;   // Red
    }
}

void DrawContouredHeatMeshGL(PlugIn_ViewPort* vp, const std::vector<WeatherGridPoint>& grid,
                              int gridCols, WeatherOverlayMode mode, int hourIdx) {
    if (gridCols < 2 || static_cast<int>(grid.size()) < gridCols * gridCols) return;
    int gridRows = static_cast<int>(grid.size()) / gridCols;
    if (gridRows < 2) return;

    struct CellNode {
        wxPoint pt;
        unsigned char r = 56, g = 189, b = 248;
        bool valid = false;
    };

    std::vector<CellNode> nodes(grid.size());
    for (int r = 0; r < gridRows; ++r) {
        for (int c = 0; c < gridCols; ++c) {
            size_t idx = static_cast<size_t>(r) * static_cast<size_t>(gridCols) + static_cast<size_t>(c);
            const auto& gp = grid[idx];
            if (gp.forecast.hourly.empty()) continue;

            int hIdx = std::clamp(hourIdx, 0, static_cast<int>(gp.forecast.hourly.size()) - 1);
            const auto& wpt = gp.forecast.hourly[hIdx];

            double val = 0.0;
            if (mode == WeatherOverlayMode::Wind) {
                val = wpt.windSpeedKn;
            } else if (mode == WeatherOverlayMode::Swell) {
                val = wpt.swellHeightM;
            } else if (mode == WeatherOverlayMode::Current) {
                val = wpt.currentSpeedKn;
            }

            GetCanvasPixLL(vp, &nodes[idx].pt, gp.lat, gp.lon);
            GetOverlayColor(mode, val, nodes[idx].r, nodes[idx].g, nodes[idx].b);
            nodes[idx].valid = true;
        }
    }

    // Subdivide each cell into a 3x3 bilinearly interpolated quad mesh for smooth contouring
    const int sub = 3;
    glBegin(GL_QUADS);
    for (int r = 0; r + 1 < gridRows; ++r) {
        for (int c = 0; c + 1 < gridCols; ++c) {
            size_t i00 = static_cast<size_t>(r) * static_cast<size_t>(gridCols) + static_cast<size_t>(c);
            size_t i10 = i00 + 1;
            size_t i01 = static_cast<size_t>(r + 1) * static_cast<size_t>(gridCols) + static_cast<size_t>(c);
            size_t i11 = i01 + 1;

            const auto& n00 = nodes[i00];
            const auto& n10 = nodes[i10];
            const auto& n01 = nodes[i01];
            const auto& n11 = nodes[i11];
            if (!n00.valid || !n10.valid || !n01.valid || !n11.valid) continue;

            for (int sr = 0; sr < sub; ++sr) {
                double v0 = static_cast<double>(sr) / sub;
                double v1 = static_cast<double>(sr + 1) / sub;
                for (int sc = 0; sc < sub; ++sc) {
                    double u0 = static_cast<double>(sc) / sub;
                    double u1 = static_cast<double>(sc + 1) / sub;

                    double uv[4][2] = {{u0, v0}, {u1, v0}, {u1, v1}, {u0, v1}};
                    for (int k = 0; k < 4; ++k) {
                        double u = uv[k][0];
                        double v = uv[k][1];
                        double w00 = (1.0 - u) * (1.0 - v);
                        double w10 = u * (1.0 - v);
                        double w01 = (1.0 - u) * v;
                        double w11 = u * v;

                        float px = static_cast<float>(w00 * n00.pt.x + w10 * n10.pt.x + w01 * n01.pt.x + w11 * n11.pt.x);
                        float py = static_cast<float>(w00 * n00.pt.y + w10 * n10.pt.y + w01 * n01.pt.y + w11 * n11.pt.y);

                        double rr = w00 * n00.r + w10 * n10.r + w01 * n01.r + w11 * n11.r;
                        double gg = w00 * n00.g + w10 * n10.g + w01 * n01.g + w11 * n11.g;
                        double bb = w00 * n00.b + w10 * n10.b + w01 * n01.b + w11 * n11.b;

                        glColor4ub(static_cast<unsigned char>(std::clamp(rr, 0.0, 255.0)),
                                   static_cast<unsigned char>(std::clamp(gg, 0.0, 255.0)),
                                   static_cast<unsigned char>(std::clamp(bb, 0.0, 255.0)),
                                   62);
                        glVertex2f(px, py);
                    }
                }
            }
        }
    }
    glEnd();
}

void DrawWeatherArrowGL(const wxPoint& p, double dirToDeg, double lenPx,
                        unsigned char r, unsigned char g, unsigned char b) {
    double rad = dirToDeg * kDegToRad;
    float dx = static_cast<float>(std::sin(rad));
    float dy = static_cast<float>(-std::cos(rad));
    float px = -dy;
    float py = dx;

    float halfLen = static_cast<float>(lenPx * 0.5);
    float sx = static_cast<float>(p.x) - dx * halfLen;
    float sy = static_cast<float>(p.y) - dy * halfLen;
    float ex = static_cast<float>(p.x) + dx * halfLen;
    float ey = static_cast<float>(p.y) + dy * halfLen;

    glLineWidth(2.2f);
    glColor4ub(r, g, b, 235);
    glBegin(GL_LINES);
    glVertex2f(sx, sy);
    glVertex2f(ex, ey);
    glEnd();

    float headLen = 7.0f;
    float headW = 4.5f;
    glBegin(GL_TRIANGLES);
    glVertex2f(ex, ey);
    glVertex2f(ex - dx * headLen + px * headW, ey - dy * headLen + py * headW);
    glVertex2f(ex - dx * headLen - px * headW, ey - dy * headLen - py * headW);
    glEnd();
}

} // namespace

static wxBitmap MakeSimpleIcon(int size) {
    wxBitmap bmp(size, size);
    wxMemoryDC dc(bmp);
    dc.SetBackground(wxBrush(wxColour(15, 23, 42)));
    dc.Clear();
    dc.SetPen(wxPen(wxColour(34, 211, 238), 2));
    dc.SetBrush(*wxTRANSPARENT_BRUSH);
    dc.DrawCircle(size / 2, size / 2, size / 3);
    dc.SelectObject(wxNullBitmap);
    return bmp;
}

PassagePlannerPlugin::PassagePlannerPlugin(void* ppimgr)
    : opencpn_plugin_118(ppimgr) {
    m_panelIcon = MakeSimpleIcon(32);
}

PassagePlannerPlugin::~PassagePlannerPlugin() = default;

int PassagePlannerPlugin::Init() {
    m_toolId = InsertPlugInTool(
        wxEmptyString,
        &m_panelIcon,
        &m_panelIcon,
        wxITEM_NORMAL,
        "Passage Planner",
        "ECMWF Weather, Vector Compass & Polar Ice Charts",
        nullptr,
        -1,
        0,
        this
    );

    wxMenuItem* pmi = new wxMenuItem(nullptr, -1, "Passage Planner: Weather Here");
    m_contextMenuId = AddCanvasContextMenuItem(pmi, this);

    m_iceManager.LoadCachedLayers();

    return WANTS_TOOLBAR_CALLBACK | WANTS_CONFIG |
           WANTS_OVERLAY_CALLBACK | WANTS_OPENGL_OVERLAY_CALLBACK |
           WANTS_NMEA_EVENTS | WANTS_CURSOR_LATLON;
}

bool PassagePlannerPlugin::DeInit() {
    if (m_contextMenuId != -1) {
        RemoveCanvasContextMenuItem(m_contextMenuId);
        m_contextMenuId = -1;
    }
    if (m_viewerDialog) {
        m_viewerDialog->Destroy();
        m_viewerDialog = nullptr;
    }
    if (m_toolId != -1) {
        RemovePlugInTool(m_toolId);
        m_toolId = -1;
    }
    return true;
}

int PassagePlannerPlugin::GetAPIVersionMajor() { return 1; }
int PassagePlannerPlugin::GetAPIVersionMinor() { return 18; }
int PassagePlannerPlugin::GetPlugInVersionMajor() { return 0; }
int PassagePlannerPlugin::GetPlugInVersionMinor() { return 1; }

wxBitmap* PassagePlannerPlugin::GetPlugInBitmap() { return &m_panelIcon; }
wxString PassagePlannerPlugin::GetCommonName() { return "PassagePlanner"; }
wxString PassagePlannerPlugin::GetShortDescription() {
    return "ECMWF passage weather, ship-vector compass, and polar ice charts";
}
wxString PassagePlannerPlugin::GetLongDescription() {
    return "Modular passage planning plugin for OpenCPN using Open-Meteo ECMWF/Marine data and selectable polar ice chart providers (USNIC, MET Norway, DMI).";
}

int PassagePlannerPlugin::GetToolbarToolCount() { return 1; }

void PassagePlannerPlugin::OnToolbarToolCallback(int id) {
    if (!m_viewerDialog) {
        m_viewerDialog = new ViewerDialog(GetOCPNCanvasWindow(), m_iceRegistry, m_iceManager);
    }
    bool show = !m_viewerDialog->IsShown();
    m_viewerDialog->Show(show);
    if (show) m_viewerDialog->Raise();
}

void PassagePlannerPlugin::SetCursorLatLon(double lat, double lon) {
    m_cursorLat = lat;
    m_cursorLon = lon;
}

void PassagePlannerPlugin::SetPositionFixEx(PlugIn_Position_Fix_Ex& pfix) {
    if (!m_viewerDialog) return;
    double hdg = !std::isnan(pfix.Hdt) ? pfix.Hdt : pfix.Cog;
    m_viewerDialog->UpdateOwnShip(pfix.Lat, pfix.Lon, hdg);
}

void PassagePlannerPlugin::OnContextMenuItemCallback(int id) {
    if (id != m_contextMenuId) return;
    if (!m_viewerDialog) {
        m_viewerDialog = new ViewerDialog(GetOCPNCanvasWindow(), m_iceRegistry, m_iceManager);
    }
    m_viewerDialog->SetTargetPosition(m_cursorLat, m_cursorLon, true);
    m_viewerDialog->Show(true);
    m_viewerDialog->Raise();
}

bool PassagePlannerPlugin::RenderOverlay(wxDC& dc, PlugIn_ViewPort* vp) {
    if (!vp) return false;
    if (m_viewerDialog) {
        m_viewerDialog->SetViewportBounds(vp->lat_min, vp->lat_max, vp->lon_min, vp->lon_max);
    }

    bool drewAnything = false;

    if (m_iceManager.IsOverlayVisible()) {
        auto features = m_iceManager.GetFeatures();
        for (const auto& feat : features) {
            if (feat.points.size() < 2) continue;
            std::vector<wxPoint> pts;
            pts.reserve(feat.points.size());
            for (const auto& ll : feat.points) {
                wxPoint p;
                GetCanvasPixLL(vp, &p, ll.lat, ll.lon);
                pts.push_back(p);
            }

            dc.SetPen(wxPen(wxColour(feat.r, feat.g, feat.b), 2));
            if (feat.isPolygon && pts.size() >= 3) {
                dc.SetBrush(wxBrush(wxColour(feat.r, feat.g, feat.b, feat.a)));
                dc.DrawPolygon(static_cast<int>(pts.size()), pts.data());
            } else {
                dc.DrawLines(static_cast<int>(pts.size()), pts.data());
            }
            drewAnything = true;
        }
    }

    if (m_viewerDialog && m_viewerDialog->IsShown()) {
        double mLat = 0.0, mLon = 0.0, mCourse = 0.0;
        int mHour = 0;
        if (m_viewerDialog->GetScrubMarker(mLat, mLon, mCourse, mHour)) {
            wxPoint p;
            GetCanvasPixLL(vp, &p, mLat, mLon);
            dc.SetPen(wxPen(wxColour(15, 23, 42), 2));
            dc.SetBrush(wxBrush(wxColour(34, 211, 238)));
            dc.DrawCircle(p, 7);
            dc.SetTextForeground(wxColour(255, 255, 255));
            dc.DrawText(wxString::Format("+%dh", mHour), p.x + 12, p.y - 8);
            drewAnything = true;
        }
    }

    return drewAnything;
}

bool PassagePlannerPlugin::RenderGLOverlay(wxGLContext* pcontext, PlugIn_ViewPort* vp) {
    if (!vp) return false;
    if (m_viewerDialog) {
        m_viewerDialog->SetViewportBounds(vp->lat_min, vp->lat_max, vp->lon_min, vp->lon_max);
    }

    auto features = m_iceManager.IsOverlayVisible() ? m_iceManager.GetFeatures() : std::vector<IceFeature>{};

    bool hasMarker = false;
    double mLat = 0.0, mLon = 0.0, mCourse = 0.0;
    int mHour = 0;
    WeatherOverlayMode wMode = WeatherOverlayMode::Off;
    bool heatTint = false;
    int hourIdx = 0;

    if (m_viewerDialog) {
        wMode = m_viewerDialog->GetOverlayMode();
        heatTint = m_viewerDialog->IsHeatTintEnabled();
        hourIdx = m_viewerDialog->GetCurrentHourIndex();
        if (m_viewerDialog->IsShown()) {
            hasMarker = m_viewerDialog->GetScrubMarker(mLat, mLon, mCourse, mHour);
        }
    }

    bool hasWeatherGrid = (wMode != WeatherOverlayMode::Off && m_viewerDialog && !m_viewerDialog->GetWeatherGrid().empty());

    if (features.empty() && !hasMarker && !hasWeatherGrid) return false;

    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_LINE_BIT);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_LINE_SMOOTH);
    glLineWidth(2.0f);

    // 1. Ice Chart Vectors & WMO Fills
    for (const auto& feat : features) {
        if (feat.points.size() < 2) continue;

        std::vector<wxPoint> pts;
        pts.reserve(feat.points.size());
        for (const auto& ll : feat.points) {
            wxPoint p;
            GetCanvasPixLL(vp, &p, ll.lat, ll.lon);
            pts.push_back(p);
        }

        if (feat.isPolygon && pts.size() >= 3 && feat.a > 0) {
            glColor4ub(feat.r, feat.g, feat.b, feat.a);
            DrawFilledPolygonGL(pts);
        }

        glColor4ub(feat.r, feat.g, feat.b, 235);
        glBegin(feat.isPolygon ? GL_LINE_LOOP : GL_LINE_STRIP);
        for (const auto& p : pts) {
            glVertex2i(p.x, p.y);
        }
        glEnd();
    }

    // 2. Smooth Contoured Heat Mesh + Weather Arrows
    if (hasWeatherGrid) {
        const auto& grid = m_viewerDialog->GetWeatherGrid();
        int gridCols = m_viewerDialog->GetGridCols();

        if (heatTint) {
            DrawContouredHeatMeshGL(vp, grid, gridCols, wMode, hourIdx);
        }

        for (const auto& gp : grid) {
            if (gp.forecast.hourly.empty()) continue;
            int idx = std::clamp(hourIdx, 0, static_cast<int>(gp.forecast.hourly.size()) - 1);
            const auto& pt = gp.forecast.hourly[idx];

            double val = 0.0;
            double dirTo = 0.0;
            if (wMode == WeatherOverlayMode::Wind) {
                val = pt.windSpeedKn;
                dirTo = pt.windDirFrom + 180.0;
            } else if (wMode == WeatherOverlayMode::Swell) {
                val = pt.swellHeightM;
                dirTo = pt.swellDirFrom + 180.0;
            } else if (wMode == WeatherOverlayMode::Current) {
                val = pt.currentSpeedKn;
                dirTo = pt.currentDirTo;
            }

            wxPoint p;
            GetCanvasPixLL(vp, &p, gp.lat, gp.lon);

            unsigned char r = 56, g = 189, b = 248;
            GetOverlayColor(wMode, val, r, g, b);
            DrawWeatherArrowGL(p, dirTo, 26.0, r, g, b);
        }
    }

    // 3. Route Scrub Marker
    if (hasMarker) {
        wxPoint p;
        GetCanvasPixLL(vp, &p, mLat, mLon);
        DrawScrubMarkerGL(p, mCourse);
    }

    glPopAttrib();
    return true;
}

extern "C" DECL_EXP opencpn_plugin* create_pi(void* ppimgr) {
    return new PassagePlannerPlugin(ppimgr);
}

extern "C" DECL_EXP void destroy_pi(opencpn_plugin* p) {
    delete p;
}
