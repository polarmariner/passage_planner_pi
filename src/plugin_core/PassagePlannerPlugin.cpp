#include "PassagePlannerPlugin.h"
#include <wx/dcmemory.h>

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

    return WANTS_TOOLBAR_CALLBACK | WANTS_CONFIG | WANTS_OVERLAY_CALLBACK | WANTS_OPENGL_OVERLAY_CALLBACK;
}

bool PassagePlannerPlugin::DeInit() {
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
    wxMessageBox("Passage Planner v0.1.0 loaded cleanly on OpenCPN 5.10.2 (API 118).",
                 "Passage Planner", wxOK | wxICON_INFORMATION);
}

extern "C" DECL_EXP opencpn_plugin* create_pi(void* ppimgr) {
    return new PassagePlannerPlugin(ppimgr);
}

extern "C" DECL_EXP void destroy_pi(opencpn_plugin* p) {
    delete p;
}