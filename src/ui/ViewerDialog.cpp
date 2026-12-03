#include "ViewerDialog.h"
#include "weather_client/OpenMeteoClient.h"
#include <thread>

ViewerDialog::ViewerDialog(wxWindow* parent, IceProviderRegistry& iceRegistry)
    : wxDialog(parent, wxID_ANY, "Passage Planner", wxDefaultPosition, wxSize(460, 480),
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxSTAY_ON_TOP),
      m_iceRegistry(iceRegistry) {

    auto* mainSizer = new wxBoxSizer(wxVERTICAL);

    // --- 1. Target Position (Lat / Lon) ---
    auto* posRow = new wxBoxSizer(wxHORIZONTAL);
    posRow->Add(new wxStaticText(this, wxID_ANY, "Lat:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    m_latInput = new wxTextCtrl(this, wxID_ANY, "-64.8250", wxDefaultPosition, wxSize(90, -1));
    posRow->Add(m_latInput, 1, wxRIGHT, 10);

    posRow->Add(new wxStaticText(this, wxID_ANY, "Lon:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
    m_lonInput = new wxTextCtrl(this, wxID_ANY, "-62.8750", wxDefaultPosition, wxSize(90, -1));
    posRow->Add(m_lonInput, 1);
    mainSizer->Add(posRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 8);

    // --- 2. Weather Model & Fetch Button ---
    auto* topRow = new wxBoxSizer(wxHORIZONTAL);
    topRow->Add(new wxStaticText(this, wxID_ANY, "Model:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);

    wxArrayString models;
    models.Add("ECMWF IFS (9 km)");
    models.Add("Best Match Coastal");
    m_modelChoice = new wxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, models);
    m_modelChoice->SetSelection(0);
    topRow->Add(m_modelChoice, 1, wxEXPAND | wxRIGHT, 8);

    m_fetchBtn = new wxButton(this, wxID_ANY, "Fetch Weather");
    m_fetchBtn->Bind(wxEVT_BUTTON, &ViewerDialog::OnFetchWeather, this);
    topRow->Add(m_fetchBtn, 0);
    mainSizer->Add(topRow, 0, wxEXPAND | wxALL, 8);

    // --- 3. Time Scrubber ---
    m_timeLabel = new wxStaticText(this, wxID_ANY, "Forecast Time: --");
    mainSizer->Add(m_timeLabel, 0, wxLEFT | wxRIGHT, 8);

    m_timeScrubber = new wxSlider(this, wxID_ANY, 0, 0, 144, wxDefaultPosition, wxDefaultSize, wxSL_HORIZONTAL);
    m_timeScrubber->Bind(wxEVT_SLIDER, &ViewerDialog::OnScrubberChanged, this);
    mainSizer->Add(m_timeScrubber, 0, wxEXPAND | wxALL, 8);

    // --- 4. 3-Row Weather Readout Table ---
    auto* wxBox = new wxStaticBoxSizer(wxVERTICAL, this, "Passage Conditions");
    auto* grid = new wxFlexGridSizer(3, 2, 6, 12);
    grid->AddGrowableCol(1, 1);

    grid->Add(new wxStaticText(this, wxID_ANY, "Wind (10m):"), 0, wxALIGN_CENTER_VERTICAL);
    m_windVal = new wxStaticText(this, wxID_ANY, "-- kn  (-- deg)  |  -- hPa");
    grid->Add(m_windVal, 1, wxEXPAND);

    grid->Add(new wxStaticText(this, wxID_ANY, "Wind Waves:"), 0, wxALIGN_CENTER_VERTICAL);
    m_waveVal = new wxStaticText(this, wxID_ANY, "-- m  (-- deg)  |  -- s");
    grid->Add(m_waveVal, 1, wxEXPAND);

    grid->Add(new wxStaticText(this, wxID_ANY, "Swell / Curr:"), 0, wxALIGN_CENTER_VERTICAL);
    m_swellCurrVal = new wxStaticText(this, wxID_ANY, "-- m (-- deg)  |  -- kn (-- deg)");
    grid->Add(m_swellCurrVal, 1, wxEXPAND);

    wxBox->Add(grid, 1, wxEXPAND | wxALL, 6);
    mainSizer->Add(wxBox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

    // --- 5. Selectable Polar Ice Charts ---
    auto* iceBox = new wxStaticBoxSizer(wxVERTICAL, this, "Polar Ice Charts");
    for (const auto& provider : m_iceRegistry.GetProviders()) {
        wxString label = wxString::Format("%s (%s)", provider.displayName, provider.region);
        auto* cb = new wxCheckBox(this, wxID_ANY, label);
        cb->SetValue(provider.enabled);
        cb->Bind(wxEVT_CHECKBOX, &ViewerDialog::OnIceToggle, this);
        iceBox->Add(cb, 0, wxALL, 3);
        m_iceChecks.push_back({provider.id, cb});
    }

    auto* dlIceBtn = new wxButton(this, wxID_ANY, "Download Selected Ice Charts");
    dlIceBtn->Bind(wxEVT_BUTTON, &ViewerDialog::OnDownloadIce, this);
    iceBox->Add(dlIceBtn, 0, wxALIGN_RIGHT | wxTOP, 6);

    mainSizer->Add(iceBox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

    // --- 6. Status Bar ---
    m_statusText = new wxStaticText(this, wxID_ANY, "Ready.");
    mainSizer->Add(m_statusText, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

    SetSizerAndFit(mainSizer);
}

void ViewerDialog::OnScrubberChanged(wxCommandEvent& event) {
    UpdateWeatherDisplay(m_timeScrubber->GetValue());
}

void ViewerDialog::UpdateWeatherDisplay(int index) {
    if (m_forecast.hourly.empty()) {
        m_timeLabel->SetLabel(wxString::Format("Forecast Offset: +%02dh UTC (no data)", index));
        return;
    }

    if (index < 0) index = 0;
    if (index >= static_cast<int>(m_forecast.hourly.size())) {
        index = static_cast<int>(m_forecast.hourly.size()) - 1;
    }

    const auto& pt = m_forecast.hourly[index];
    m_timeLabel->SetLabel(wxString::Format("Forecast Time: %s UTC  (+%dh)", pt.isoTime, index));

    m_windVal->SetLabel(wxString::Format("%.1f kn (G %.1f)  %03.0f deg  |  %.0f hPa",
                                         pt.windSpeedKn, pt.windGustKn, pt.windDirFrom, pt.pressureHpa));

    m_waveVal->SetLabel(wxString::Format("%.1f m (Sig %.1f m)  %03.0f deg  |  %.1f s",
                                         pt.windWaveHeightM, pt.waveHeightM, pt.windWaveDirFrom, pt.windWavePeriodS));

    m_swellCurrVal->SetLabel(wxString::Format("%.1f m %03.0f deg (%.0fs)  |  %.2f kn -> %03.0f deg",
                                              pt.swellHeightM, pt.swellDirFrom, pt.swellPeriodS,
                                              pt.currentSpeedKn, pt.currentDirTo));
}

void ViewerDialog::OnIceToggle(wxCommandEvent& event) {
    for (const auto& item : m_iceChecks) {
        m_iceRegistry.SetEnabled(item.id, item.box->GetValue());
    }
    m_statusText->SetLabel("Active ice feeds: " + m_iceRegistry.SerializeEnabledKeys());
}

void ViewerDialog::OnFetchWeather(wxCommandEvent& event) {
    double lat = 0.0, lon = 0.0;
    if (!m_latInput->GetValue().ToDouble(&lat) || !m_lonInput->GetValue().ToDouble(&lon)) {
        m_statusText->SetLabel("Invalid Lat/Lon values.");
        return;
    }

    bool useBestMatch = (m_modelChoice->GetSelection() == 1);
    m_fetchBtn->Disable();
    m_statusText->SetLabel("Fetching Open-Meteo ECMWF + Marine data...");

    std::thread([this, lat, lon, useBestMatch]() {
        PointForecast result;
        std::string err;
        bool ok = OpenMeteoClient::FetchPointForecast(lat, lon, useBestMatch, result, err);

        CallAfter([this, ok, result = std::move(result), err = std::move(err)]() {
            m_fetchBtn->Enable();
            if (!ok) {
                m_statusText->SetLabel("Error: " + err);
                return;
            }
            m_forecast = result;
            int maxIdx = static_cast<int>(m_forecast.hourly.size()) - 1;
            if (maxIdx > 0) {
                m_timeScrubber->SetRange(0, maxIdx);
                m_timeScrubber->SetValue(0);
            }
            UpdateWeatherDisplay(0);
            m_statusText->SetLabel(wxString::Format("Loaded %zu forecast steps (%s).",
                                                    m_forecast.hourly.size(), m_forecast.fetchedAtUtc));
        });
    }).detach();
}

void ViewerDialog::OnDownloadIce(wxCommandEvent& event) {
    auto active = m_iceRegistry.GetEnabledProviders();
    m_statusText->SetLabel(wxString::Format("Queued %zu ice chart provider(s) for download.", active.size()));
}