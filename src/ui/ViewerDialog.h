#pragma once

#include <wx/wx.h>
#include <wx/checklst.h>
#include <wx/spinctrl.h>
#include <wx/tglbtn.h>
#include <string>
#include <vector>
#include "ice_charts/IceProviderRegistry.h"
#include "ice_charts/IceChartManager.h"
#include "weather_client/WeatherTypes.h"
#include "ui/CompassPanel.h"

struct RouteWaypoint {
    double lat = 0.0;
    double lon = 0.0;
};

class ViewerDialog : public wxDialog {
public:
    ViewerDialog(wxWindow* parent, IceProviderRegistry& iceRegistry, IceChartManager& iceManager);

    void SetTargetPosition(double lat, double lon, bool autoFetch = false);
    void UpdateOwnShip(double lat, double lon, double headingDeg);
    void HandleDroppedFile(const wxString& path);

private:
    void RefreshRouteList();
    void RefreshIceLayerList();
    void LoadSelectedRoute();
    bool InterpolateRouteAtHour(int hourIndex, double& outLat, double& outLon,
                                double& outCourseDeg, double& outDistNm, double& outTotalNm) const;

    void OnRouteSelected(wxCommandEvent& event);
    void OnRefreshRoutes(wxCommandEvent& event);
    void OnSpeedChanged(wxSpinEvent& event);
    void OnScrubberChanged(wxCommandEvent& event);
    void OnHeadingChanged(wxSpinEvent& event);
    void OnMasterIceToggle(wxCommandEvent& event);
    void OnIceLayerToggled(wxCommandEvent& event);
    void OnRemoveIceLayer(wxCommandEvent& event);
    void OnFetchWeather(wxCommandEvent& event);
    void OnDownloadIce(wxCommandEvent& event);
    void OnOpenIceWeb(wxCommandEvent& event);
    void TriggerFetch();
    void UpdateWeatherDisplay(int index);

    IceProviderRegistry& m_iceRegistry;
    IceChartManager& m_iceManager;
    PointForecast m_forecast;

    std::vector<wxString> m_routeGuids;
    std::vector<RouteWaypoint> m_activeRouteWpts;
    std::vector<std::string> m_layerIds;

    wxTextCtrl* m_latInput = nullptr;
    wxTextCtrl* m_lonInput = nullptr;
    wxSpinCtrl* m_hdgSpin = nullptr;
    wxCheckBox* m_gpsCheck = nullptr;

    wxChoice* m_routeChoice = nullptr;
    wxSpinCtrl* m_speedSpin = nullptr;

    wxChoice* m_modelChoice = nullptr;
    wxButton* m_fetchBtn = nullptr;
    wxSlider* m_timeScrubber = nullptr;
    wxStaticText* m_timeLabel = nullptr;

    CompassPanel* m_compass = nullptr;

    wxChoice* m_iceChoice = nullptr;
    wxButton* m_dlIceBtn = nullptr;
    wxToggleButton* m_masterIceBtn = nullptr;
    wxCheckListBox* m_iceLayerList = nullptr;
    wxStaticText* m_statusText = nullptr;
};