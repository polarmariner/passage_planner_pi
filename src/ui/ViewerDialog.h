#pragma once

#include <wx/wx.h>
#include <wx/checklst.h>
#include <wx/spinctrl.h>
#include <wx/tglbtn.h>
#include <string>
#include <vector>
#include "ice_charts/IceProviderRegistry.h"
#include "ice_charts/IceChartManager.h"
#include "weather_client/OpenMeteoClient.h"
#include "weather_client/WeatherTypes.h"
#include "ui/CompassPanel.h"

enum class WeatherOverlayMode {
    Off = 0,
    Wind,
    Swell,
    Current
};

struct RouteWaypoint {
    double lat = 0.0;
    double lon = 0.0;
};

struct RouteForecastSample {
    double distNm = 0.0;
    double lat = 0.0;
    double lon = 0.0;
    PointForecast forecast;
};

class ViewerDialog : public wxFrame {
public:
    ViewerDialog(wxWindow* parent, IceProviderRegistry& iceRegistry, IceChartManager& iceManager);

    void SetTargetPosition(double lat, double lon, bool autoFetch = false);
    void UpdateOwnShip(double lat, double lon, double headingDeg);
    void HandleDroppedFile(const wxString& path);
    void SetViewportBounds(double minLat, double maxLat, double minLon, double maxLon);

    bool GetScrubMarker(double& outLat, double& outLon, double& outCourseDeg, int& outHour) const;

    // Weather chart overlay accessors
    WeatherOverlayMode GetOverlayMode() const { return m_overlayMode; }
    bool IsHeatTintEnabled() const { return m_heatCheck && m_heatCheck->GetValue(); }
    int GetCurrentHourIndex() const { return m_timeScrubber ? m_timeScrubber->GetValue() : 0; }
    int GetGridCols() const { return m_gridCols; }
    const std::vector<WeatherGridPoint>& GetWeatherGrid() const { return m_weatherGrid; }

private:
    void RefreshRouteList(bool selectActiveIfPresent = true);
    void RefreshIceLayerList();
    void LoadSelectedRoute();
    bool InterpolateRouteAtHour(int hourIndex, double& outLat, double& outLon,
                                double& outCourseDeg, double& outDistNm, double& outTotalNm) const;

    void OnClose(wxCloseEvent& event);
    void OnCompactToggle(wxCommandEvent& event);
    void OnRouteSelected(wxCommandEvent& event);
    void OnRefreshRoutes(wxCommandEvent& event);
    void OnSpeedChanged(wxSpinEvent& event);
    void OnScrubberChanged(wxCommandEvent& event);
    void OnHeadingChanged(wxSpinEvent& event);
    void OnOverlayModeChanged(wxCommandEvent& event);
    void OnHeatTintToggled(wxCommandEvent& event);
    void OnFetchGrid(wxCommandEvent& event);
    void TriggerGridFetch();
    void OnMasterIceToggle(wxCommandEvent& event);
    void OnOpacityChanged(wxCommandEvent& event);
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
    std::vector<RouteForecastSample> m_routeSamples;
    std::vector<WeatherGridPoint> m_weatherGrid;
    int m_gridCols = 7;

    std::vector<wxString> m_routeGuids;
    std::vector<RouteWaypoint> m_activeRouteWpts;
    std::vector<std::string> m_layerIds;

    // Viewport bounds from OpenCPN canvas
    bool m_hasVpBounds = false;
    double m_vpMinLat = -65.0;
    double m_vpMaxLat = -55.0;
    double m_vpMinLon = -70.0;
    double m_vpMaxLon = -55.0;

    // Scrubbing marker state for OpenCPN chart overlay
    bool m_hasScrubMarker = false;
    double m_markerLat = 0.0;
    double m_markerLon = 0.0;
    double m_markerCourse = 0.0;
    int m_markerHour = 0;

    WeatherOverlayMode m_overlayMode = WeatherOverlayMode::Off;

    wxPanel* m_rootPanel = nullptr;
    wxPanel* m_topControlsPanel = nullptr;
    wxPanel* m_iceControlsPanel = nullptr;
    wxToggleButton* m_compactBtn = nullptr;

    wxTextCtrl* m_latInput = nullptr;
    wxTextCtrl* m_lonInput = nullptr;
    wxSpinCtrl* m_hdgSpin = nullptr;
    wxCheckBox* m_gpsCheck = nullptr;

    wxChoice* m_routeChoice = nullptr;
    wxSpinCtrl* m_speedSpin = nullptr;

    wxChoice* m_modelChoice = nullptr;
    wxButton* m_fetchBtn = nullptr;
    wxChoice* m_overlayChoice = nullptr;
    wxCheckBox* m_heatCheck = nullptr;
    wxButton* m_gridBtn = nullptr;
    wxSlider* m_timeScrubber = nullptr;
    wxStaticText* m_timeLabel = nullptr;

    CompassPanel* m_compass = nullptr;

    wxChoice* m_iceChoice = nullptr;
    wxButton* m_dlIceBtn = nullptr;
    wxToggleButton* m_masterIceBtn = nullptr;
    wxSlider* m_opacitySlider = nullptr;
    wxStaticText* m_opacityLabel = nullptr;
    wxCheckListBox* m_iceLayerList = nullptr;
    wxStaticText* m_statusText = nullptr;
};
