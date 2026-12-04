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

    // Outer dark halo
    glColor4ub(15, 23, 42, 220);
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(static_cast<float>(p.x), static_cast<float>(p.y));
    for (int i = 0; i <= 24; ++i) {
        double a = (2.0 * kPi * i) / 24.0;
        glVertex2f(static_cast<float>(p.x + rOuter * std::cos(a)),
                   static_cast<float>(p.y + rOuter * std::sin(a)));
    }
    glEnd();

    // Inner bright cyan dot
    glColor4ub(34, 211, 238, 255);
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(static_cast<float>(p.x), static_cast<float>(p.y));
    for (int i = 0; i <= 24; ++i) {
        double a = (2.0 * kPi * i) / 24.0;
        glVertex2f(static_cast<float>(p.x + rInner * std::cos(a)),
                   static_cast<float>(p.y + rInner * std::sin(a)));
    }
    glEnd();

    // Heading vector pointer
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

    auto features = m_iceManager.IsOverlayVisible() ? m_iceManager.GetFeatures() : std::vector<IceFeature>{};

    bool hasMarker = false;
    double mLat = 0.0, mLon = 0.0, mCourse = 0.0;
    int mHour = 0;
    if (m_viewerDialog && m_viewerDialog->IsShown()) {
        hasMarker = m_viewerDialog->GetScrubMarker(mLat, mLon, mCourse, mHour);
    }

    if (features.empty() && !hasMarker) return false;

    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_LINE_BIT);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_LINE_SMOOTH);
    glLineWidth(2.0f);

    for (const auto& feat : features) {
        if (feat.points.size() < 2) continue;

        std::vector<wxPoint> pts;
        pts.reserve(feat.points.size());
        for (const auto& ll : feat.points) {
            wxPoint p;
            GetCanvasPixLL(vp, &p, ll.lat, ll.lon);
            pts.push_back(p);
        }

        if (feat.isPolygon && pts.size() >= 3) {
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
