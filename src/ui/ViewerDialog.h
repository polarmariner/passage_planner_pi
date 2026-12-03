#pragma once

#include <wx/wx.h>
#include <vector>
#include "ice_charts/IceProviderRegistry.h"

class ViewerDialog : public wxDialog {
public:
    ViewerDialog(wxWindow* parent, IceProviderRegistry& iceRegistry);

private:
    void OnScrubberChanged(wxCommandEvent& event);
    void OnIceToggle(wxCommandEvent& event);
    void OnFetchWeather(wxCommandEvent& event);
    void OnDownloadIce(wxCommandEvent& event);

    IceProviderRegistry& m_iceRegistry;

    wxChoice* m_modelChoice = nullptr;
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