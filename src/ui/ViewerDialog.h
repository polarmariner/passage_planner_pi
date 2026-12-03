#pragma once

#include <wx/wx.h>
#include <vector>
#include "ice_charts/IceProviderRegistry.h"
#include "weather_client/WeatherTypes.h"

class ViewerDialog : public wxDialog {
public:
    ViewerDialog(wxWindow* parent, IceProviderRegistry& iceRegistry);

private:
    void OnScrubberChanged(wxCommandEvent& event);
    void OnIceToggle(wxCommandEvent& event);
    void OnFetchWeather(wxCommandEvent& event);
    void OnDownloadIce(wxCommandEvent& event);
    void UpdateWeatherDisplay(int index);

    IceProviderRegistry& m_iceRegistry;
    PointForecast m_forecast;

    wxTextCtrl* m_latInput = nullptr;
    wxTextCtrl* m_lonInput = nullptr;
    wxChoice* m_modelChoice = nullptr;
    wxButton* m_fetchBtn = nullptr;
    wxSlider* m_timeScrubber = nullptr;
    wxStaticText* m_timeLabel = nullptr;

    wxStaticText* m_windVal = nullptr;
    wxStaticText* m_waveVal = nullptr;
    wxStaticText* m_swellCurrVal = nullptr;
    wxStaticText* m_statusText = nullptr;

    struct IceCheckItem {
        IceProviderId id;
        wxCheckBox* box;
    };
    std::vector<IceCheckItem> m_iceChecks;
};