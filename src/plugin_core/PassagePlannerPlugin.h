#pragma once

#include <wx/wx.h>
#include "ocpn_plugin.h"
#include "ice_charts/IceProviderRegistry.h"
#include "ice_charts/IceChartManager.h"

class ViewerDialog;

class PassagePlannerPlugin : public opencpn_plugin_118 {
public:
    explicit PassagePlannerPlugin(void* ppimgr);
    ~PassagePlannerPlugin() override;

    int Init() override;
    bool DeInit() override;

    int GetAPIVersionMajor() override;
    int GetAPIVersionMinor() override;
    int GetPlugInVersionMajor() override;
    int GetPlugInVersionMinor() override;
    wxBitmap* GetPlugInBitmap() override;
    wxString GetCommonName() override;
    wxString GetShortDescription() override;
    wxString GetLongDescription() override;

    int GetToolbarToolCount() override;
    void OnToolbarToolCallback(int id) override;

    void SetCursorLatLon(double lat, double lon) override;
    void SetPositionFixEx(PlugIn_Position_Fix_Ex& pfix) override;
    void OnContextMenuItemCallback(int id) override;

    bool RenderOverlay(wxDC& dc, PlugIn_ViewPort* vp) override;
    bool RenderGLOverlay(wxGLContext* pcontext, PlugIn_ViewPort* vp) override;

private:
    int m_toolId = -1;
    int m_contextMenuId = -1;
    double m_cursorLat = 0.0;
    double m_cursorLon = 0.0;

    wxBitmap m_panelIcon;
    IceProviderRegistry m_iceRegistry;
    IceChartManager m_iceManager;
    ViewerDialog* m_viewerDialog = nullptr;
};