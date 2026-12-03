#pragma once

#include <wx/wx.h>
#include "ocpn_plugin.h"
#include "ice_charts/IceProviderRegistry.h"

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

private:
    int m_toolId = -1;
    wxBitmap m_panelIcon;
    IceProviderRegistry m_iceRegistry;
    ViewerDialog* m_viewerDialog = nullptr;
};