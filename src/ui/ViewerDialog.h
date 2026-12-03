#pragma once

#include <wx/wx.h>
#include <wx/spinctrl.h>
#include <vector>
#include "ice_charts/IceProviderRegistry.h"
#include "weather_client/WeatherTypes.h"
#include "ui/CompassPanel.h"

class ViewerDialog : public wxDialog {
public:
    ViewerDialog(wxWindow* parent, IceProviderRegistry& iceRegistry);

    void SetTargetPosition(double lat, double lon, bool autoFetch = false);
    void UpdateOwnShip(double lat, double lon, double headingDeg);

private:
    void OnScrubberChanged(wxCommandEvent& event);
    void OnHeadingChanged(wxSpinEvent& event);
    void OnIceToggle(wxCommandEvent& event);
    void OnFetchWeather(wxCommandEvent& event);
    void OnDownloadIce(wxCommandEvent& event);
    void TriggerFetch();
    void UpdateWeatherDisplay(int index);

    IceProviderRegistry& m_iceRegistry;
    PointForecast m_forecast;

    wxTextCtrl* m_latInput = nullptr;
    wxTextCtrl* m_lonInput = nullptr;
    wxSpinCtrl* m_hdgSpin = nullptr;
    wxCheckBox* m_gpsCheck = nullptr;
    wxChoice* m_modelChoice = nullptr;
    wxButton* m_fetchBtn = nullptr;
    wxSlider* m_timeScrubber = nullptr;
    wxStaticText* m_timeLabel = nullptr;

    CompassPanel* m_compass = nullptr;
    wxStaticText* m_statusText = nullptr;

    struct IceCheckItem {
        IceProviderId id;
        wxCheckBox* box;
    };
    std::vector<IceCheckItem> m_iceChecks;
};