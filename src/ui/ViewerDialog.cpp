#include "ViewerDialog.h"

ViewerDialog::ViewerDialog(wxWindow* parent, IceProviderRegistry& iceRegistry)
    : wxDialog(parent, wxID_ANY, "Passage Planner", wxDefaultPosition, wxSize(420, 440),
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxSTAY_ON_TOP),
      m_iceRegistry(iceRegistry) {

    auto* mainSizer = new wxBoxSizer(wxVERTICAL);

    // --- 1. Weather Model & Time Scrubber ---
    auto* topRow = new wxBoxSizer(wxHORIZONTAL);
    topRow->Add(new wxStaticText(this, wxID_ANY, "Model:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);

    wxArrayString models;
    models.Add("ECMWF IFS (9 km)");
    models.Add("Best Match Coastal");
    m_modelChoice = new wxChoice(this, wxID_ANY, wxDefaultPosition, wxDefaultSize, models);
    m_modelChoice->SetSelection(0);
    topRow->Add(m_modelChoice, 1, wxEXPAND | wxRIGHT, 8);

    auto* fetchBtn = new wxButton(this, wxID_ANY, "Fetch Weather");
    fetchBtn->Bind(wxEVT_BUTTON, &ViewerDialog::OnFetchWeather, this);
    topRow->Add(fetchBtn, 0);
    mainSizer->Add(topRow, 0, wxEXPAND | wxALL, 8);

    m_timeLabel = new wxStaticText(this, wxID_ANY, "Forecast Offset: +00h UTC");
    mainSizer->Add(m_timeLabel, 0, wxLEFT | wxRIGHT, 8);

    m_timeScrubber = new wxSlider(this, wxID_ANY, 0, 0, 144, wxDefaultPosition, wxDefaultSize, wxSL_HORIZONTAL);
    m_timeScrubber->Bind(wxEVT_SLIDER, &ViewerDialog::OnScrubberChanged, this);
    mainSizer->Add(m_timeScrubber, 0, wxEXPAND | wxALL, 8);

    // --- 2. 3-Row Weather Readout Table ---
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

    // --- 3. Selectable Polar Ice Charts ---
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

    // --- 4. Status Bar ---
    m_statusText = new wxStaticText(this, wxID_ANY, "Ready.");
    mainSizer->Add(m_statusText, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

    SetSizerAndFit(mainSizer);
}

void ViewerDialog::OnScrubberChanged(wxCommandEvent& event) {
    int hrs = m_timeScrubber->GetValue();
    m_timeLabel->SetLabel(wxString::Format("Forecast Offset: +%02dh UTC", hrs));
}

void ViewerDialog::OnIceToggle(wxCommandEvent& event) {
    for (const auto& item : m_iceChecks) {
        m_iceRegistry.SetEnabled(item.id, item.box->GetValue());
    }
    m_statusText->SetLabel("Active ice feeds: " + m_iceRegistry.SerializeEnabledKeys());
}

void ViewerDialog::OnFetchWeather(wxCommandEvent& event) {
    m_statusText->SetLabel("Weather fetch queued (" + m_modelChoice->GetStringSelection() + ") — HTTP client next.");
}

void ViewerDialog::OnDownloadIce(wxCommandEvent& event) {
    auto active = m_iceRegistry.GetEnabledProviders();
    m_statusText->SetLabel(wxString::Format("Queued %zu ice chart provider(s) for download.", active.size()));
}