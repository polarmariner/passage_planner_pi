#include "ViewerDialog.h"
#include "weather_client/OpenMeteoClient.h"
#include <cmath>
#include <thread>

ViewerDialog::ViewerDialog(wxWindow* parent, IceProviderRegistry& iceRegistry)
    : wxDialog(parent, wxID_ANY, "Passage Planner", wxDefaultPosition, wxSize(390, 480),
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxSTAY_ON_TOP),
      m_iceRegistry(iceRegistry) {

    auto* mainSizer = new wxBoxSizer(wxVERTICAL);

    // --- 1. Compact Position, Heading & GPS Lock ---
    auto* posRow = new wxBoxSizer(wxHORIZONTAL);
    posRow->Add(new wxStaticText(this, wxID_ANY, "Lat:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 3);
    m_latInput = new wxTextCtrl(this, wxID_ANY, "-58.0000", wxDefaultPosition, wxSize(72, -1));
    posRow->Add(m_latInput, 1, wxRIGHT, 6);

    posRow->Add(new wxStaticText(this, wxID_ANY, "Lon:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 3);
    m_lonInput = new wxTextCtrl(this, wxID_ANY, "-65.0000", wxDefaultPosition, wxSize(72, -1));
    posRow->Add(m_lonInput, 1, wxRIGHT, 6);

    posRow->Add(new wxStaticText(this, wxID_ANY, "HDG:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 3);
    m_hdgSpin = new wxSpinCtrl(this, wxID_ANY, "180", wxDefaultPosition, wxSize(58, -1),
                               wxSP_ARROW_KEYS | wxSP_WRAP, 0, 359, 180);
    m_hdgSpin->Bind(wxEVT_SPINCTRL, &ViewerDialog::OnHeadingChanged, this);
    posRow->Add(m_hdgSpin, 0, wxRIGHT, 6);

    m_gpsCheck = new wxCheckBox(this, wxID_ANY, "GPS");
    m_gpsCheck->SetValue(true);
    m_gpsCheck->SetToolTip("Sync heading and position from OpenCPN GPS");
    posRow->Add(m_gpsCheck, 0, wxALIGN_CENTER_VERTICAL);

    mainSizer->Add(posRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 6);

    // --- 2. Model & Fetch ---
    auto* topRow = new wxBoxSizer(wxHORIZONTAL);
    wxArrayString models;
    models.Add("ECMWF IFS (9 km)");
    models.Add("Best Match Coastal");
    m_modelChoice = new wxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, models);
    m_modelChoice->SetSelection(0);
    topRow->Add(m_modelChoice, 1, wxEXPAND | wxRIGHT, 6);

    m_fetchBtn = new wxButton(this, wxID_ANY, "Fetch Weather");
    m_fetchBtn->Bind(wxEVT_BUTTON, &ViewerDialog::OnFetchWeather, this);
    topRow->Add(m_fetchBtn, 0);
    mainSizer->Add(topRow, 0, wxEXPAND | wxALL, 6);

    // --- 3. Time Scrubber ---
    m_timeLabel = new wxStaticText(this, wxID_ANY, "Forecast: --  (Right-click chart to set point)");
    mainSizer->Add(m_timeLabel, 0, wxLEFT | wxRIGHT, 6);

    m_timeScrubber = new wxSlider(this, wxID_ANY, 0, 0, 144, wxDefaultPosition, wxDefaultSize, wxSL_HORIZONTAL);
    m_timeScrubber->Bind(wxEVT_SLIDER, &ViewerDialog::OnScrubberChanged, this);
    mainSizer->Add(m_timeScrubber, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

    // --- 4. Ship-Vector Compass Panel (with inline readings) ---
    m_compass = new CompassPanel(this);
    m_compass->SetShipHeading(m_hdgSpin->GetValue());
    mainSizer->Add(m_compass, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);

    // --- 5. Compact 2x2 Polar Ice Charts ---
    auto* iceBox = new wxStaticBoxSizer(wxVERTICAL, this, "Polar Ice Charts");
    auto* iceGrid = new wxGridSizer(2, 2, 2, 8);
    for (const auto& provider : m_iceRegistry.GetProviders()) {
        auto* cb = new wxCheckBox(this, wxID_ANY, provider.displayName);
        cb->SetValue(provider.enabled);
        cb->SetToolTip(provider.region);
        cb->Bind(wxEVT_CHECKBOX, &ViewerDialog::OnIceToggle, this);
        iceGrid->Add(cb, 0, wxALIGN_CENTER_VERTICAL);
        m_iceChecks.push_back({provider.id, cb});
    }
    iceBox->Add(iceGrid, 0, wxEXPAND | wxALL, 2);

    auto* dlIceBtn = new wxButton(this, wxID_ANY, "Download Selected Ice Charts");
    dlIceBtn->Bind(wxEVT_BUTTON, &ViewerDialog::OnDownloadIce, this);
    iceBox->Add(dlIceBtn, 0, wxALIGN_RIGHT | wxTOP, 4);

    mainSizer->Add(iceBox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);

    // --- 6. Status / Last Fetch Bar ---
    m_statusText = new wxStaticText(this, wxID_ANY, "Ready. Right-click chart for weather at cursor.");
    mainSizer->Add(m_statusText, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);

    SetSizerAndFit(mainSizer);
}

void ViewerDialog::SetTargetPosition(double lat, double lon, bool autoFetch) {
    m_gpsCheck->SetValue(false);
    m_latInput->SetValue(wxString::Format("%.4f", lat));
    m_lonInput->SetValue(wxString::Format("%.4f", lon));
    if (autoFetch) {
        TriggerFetch();
    }
}

void ViewerDialog::UpdateOwnShip(double lat, double lon, double headingDeg) {
    if (!m_gpsCheck || !m_gpsCheck->GetValue()) return;

    if (!std::isnan(headingDeg)) {
        int hdgInt = static_cast<int>(std::round(headingDeg)) % 360;
        if (hdgInt < 0) hdgInt += 360;
        m_hdgSpin->SetValue(hdgInt);
        m_compass->SetShipHeading(headingDeg);
    }

    if (!std::isnan(lat) && !std::isnan(lon) && (lat != 0.0 || lon != 0.0)) {
        m_latInput->SetValue(wxString::Format("%.4f", lat));
        m_lonInput->SetValue(wxString::Format("%.4f", lon));
    }
}

void ViewerDialog::OnScrubberChanged(wxCommandEvent& event) {
    UpdateWeatherDisplay(m_timeScrubber->GetValue());
}

void ViewerDialog::OnHeadingChanged(wxSpinEvent& event) {
    m_compass->SetShipHeading(m_hdgSpin->GetValue());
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
    m_timeLabel->SetLabel(wxString::Format("Forecast: %s UTC  (+%dh)", pt.isoTime, index));
    m_compass->SetWeatherPoint(pt, true);
}

void ViewerDialog::OnIceToggle(wxCommandEvent& event) {
    for (const auto& item : m_iceChecks) {
        m_iceRegistry.SetEnabled(item.id, item.box->GetValue());
    }
    m_statusText->SetLabel("Active ice feeds: " + m_iceRegistry.SerializeEnabledKeys());
}

void ViewerDialog::OnFetchWeather(wxCommandEvent& event) {
    TriggerFetch();
}

void ViewerDialog::TriggerFetch() {
    double lat = 0.0, lon = 0.0;
    if (!m_latInput->GetValue().ToDouble(&lat) || !m_lonInput->GetValue().ToDouble(&lon)) {
        m_statusText->SetLabel("Invalid Lat/Lon values.");
        return;
    }

    bool useBestMatch = (m_modelChoice->GetSelection() == 1);
    m_fetchBtn->Disable();
    m_statusText->SetLabel("Fetching Open-Meteo ECMWF + Marine...");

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
            m_statusText->SetLabel(wxString::Format("Fetched: %s  (%zu hrs)",
                                                    m_forecast.fetchedAtUtc, m_forecast.hourly.size()));
        });
    }).detach();
}

void ViewerDialog::OnDownloadIce(wxCommandEvent& event) {
    auto active = m_iceRegistry.GetEnabledProviders();
    m_statusText->SetLabel(wxString::Format("Queued %zu ice chart provider(s) for download.", active.size()));
}