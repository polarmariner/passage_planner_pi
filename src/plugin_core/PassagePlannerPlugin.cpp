#include "PassagePlannerPlugin.h"
#include "ui/ViewerDialog.h"
#include <wx/dcmemory.h>
#include <cmath>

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
        m_viewerDialog = new ViewerDialog(GetOCPNCanvasWindow(), m_iceRegistry);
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
        m_viewerDialog = new ViewerDialog(GetOCPNCanvasWindow(), m_iceRegistry);
    }
    m_viewerDialog->SetTargetPosition(m_cursorLat, m_cursorLon, true);
    m_viewerDialog->Show(true);
    m_viewerDialog->Raise();
}

extern "C" DECL_EXP opencpn_plugin* create_pi(void* ppimgr) {
    return new PassagePlannerPlugin(ppimgr);
}

extern "C" DECL_EXP void destroy_pi(opencpn_plugin* p) {
    delete p;
}