#include "ViewerDialog.h"
#include "ocpn_plugin.h"
#include "weather_client/OpenMeteoClient.h"
#include <wx/dnd.h>
#include <wx/utils.h>
#include <cmath>
#include <thread>

namespace {
constexpr double kDegToRad = 3.14159265358979323846 / 180.0;
constexpr double kRadToDeg = 180.0 / 3.14159265358979323846;
constexpr double kEarthRadiusNm = 3440.065;

const wxColour kBgDark(15, 23, 42);     // #0f172a
const wxColour kBgPanel(30, 41, 59);    // #1e293b
const wxColour kFgLight(226, 232, 240); // #e2e8f0
const wxColour kFgMuted(148, 163, 184); // #94a3b8

wxStaticText* MakeLabel(wxWindow* parent, const wxString& text, const wxColour& col = kFgLight) {
    auto* lbl = new wxStaticText(parent, wxID_ANY, text);
    lbl->SetForegroundColour(col);
    return lbl;
}

double DistanceNm(double lat1, double lon1, double lat2, double lon2) {
    double dLat = (lat2 - lat1) * kDegToRad;
    double dLon = (lon2 - lon1) * kDegToRad;
    double a = std::sin(dLat * 0.5) * std::sin(dLat * 0.5) +
               std::cos(lat1 * kDegToRad) * std::cos(lat2 * kDegToRad) *
               std::sin(dLon * 0.5) * std::sin(dLon * 0.5);
    double c = 2.0 * std::atan2(std::sqrt(a), std::sqrt(1.0 - a));
    return kEarthRadiusNm * c;
}

double BearingDeg(double lat1, double lon1, double lat2, double lon2) {
    double phi1 = lat1 * kDegToRad;
    double phi2 = lat2 * kDegToRad;
    double dLon = (lon2 - lon1) * kDegToRad;
    double y = std::sin(dLon) * std::cos(phi2);
    double x = std::cos(phi1) * std::sin(phi2) -
               std::sin(phi1) * std::cos(phi2) * std::cos(dLon);
    double brg = std::atan2(y, x) * kRadToDeg;
    return std::fmod(brg + 360.0, 360.0);
}

class IceDropTarget : public wxFileDropTarget {
public:
    explicit IceDropTarget(ViewerDialog* owner) : m_owner(owner) {}
    bool OnDropFiles(wxCoord, wxCoord, const wxArrayString& filenames) override {
        if (filenames.IsEmpty() || !m_owner) return false;
        m_owner->HandleDroppedFile(filenames[0]);
        return true;
    }
private:
    ViewerDialog* m_owner = nullptr;
};
} // namespace

ViewerDialog::ViewerDialog(wxWindow* parent, IceProviderRegistry& iceRegistry, IceChartManager& iceManager)
    : wxDialog(parent, wxID_ANY, "Passage Planner", wxDefaultPosition, wxSize(410, 520),
               wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER | wxSTAY_ON_TOP),
      m_iceRegistry(iceRegistry),
      m_iceManager(iceManager) {

    SetBackgroundColour(kBgDark);
    SetForegroundColour(kFgLight);
    SetDropTarget(new IceDropTarget(this));

    auto* mainSizer = new wxBoxSizer(wxVERTICAL);

    // --- 1. Compact Position, Heading & GPS Lock ---
    auto* posRow = new wxBoxSizer(wxHORIZONTAL);
    posRow->Add(MakeLabel(this, "Lat:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 3);
    m_latInput = new wxTextCtrl(this, wxID_ANY, "-58.0000", wxDefaultPosition, wxSize(72, -1));
    posRow->Add(m_latInput, 1, wxRIGHT, 6);

    posRow->Add(MakeLabel(this, "Lon:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 3);
    m_lonInput = new wxTextCtrl(this, wxID_ANY, "-65.0000", wxDefaultPosition, wxSize(72, -1));
    posRow->Add(m_lonInput, 1, wxRIGHT, 6);

    posRow->Add(MakeLabel(this, "HDG:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 3);
    m_hdgSpin = new wxSpinCtrl(this, wxID_ANY, "180", wxDefaultPosition, wxSize(56, -1),
                               wxSP_ARROW_KEYS | wxSP_WRAP, 0, 359, 180);
    m_hdgSpin->Bind(wxEVT_SPINCTRL, &ViewerDialog::OnHeadingChanged, this);
    posRow->Add(m_hdgSpin, 0, wxRIGHT, 6);

    m_gpsCheck = new wxCheckBox(this, wxID_ANY, "GPS");
    m_gpsCheck->SetForegroundColour(kFgLight);
    m_gpsCheck->SetValue(true);
    m_gpsCheck->SetToolTip("Sync heading and position from OpenCPN GPS");
    posRow->Add(m_gpsCheck, 0, wxALIGN_CENTER_VERTICAL);

    mainSizer->Add(posRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 6);

    // --- 2. OpenCPN Route Selector & Transit Speed ---
    auto* routeRow = new wxBoxSizer(wxHORIZONTAL);
    routeRow->Add(MakeLabel(this, "Route:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);

    m_routeChoice = new wxChoice(this, wxID_ANY);
    m_routeChoice->Bind(wxEVT_CHOICE, &ViewerDialog::OnRouteSelected, this);
    routeRow->Add(m_routeChoice, 1, wxEXPAND | wxRIGHT, 4);

    auto* refreshBtn = new wxButton(this, wxID_ANY, "↻", wxDefaultPosition, wxSize(28, -1));
    refreshBtn->SetToolTip("Reload routes from OpenCPN");
    refreshBtn->Bind(wxEVT_BUTTON, &ViewerDialog::OnRefreshRoutes, this);
    routeRow->Add(refreshBtn, 0, wxRIGHT, 6);

    routeRow->Add(MakeLabel(this, "SOG:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 3);
    m_speedSpin = new wxSpinCtrl(this, wxID_ANY, "10", wxDefaultPosition, wxSize(52, -1),
                                 wxSP_ARROW_KEYS, 1, 30, 10);
    m_speedSpin->Bind(wxEVT_SPINCTRL, &ViewerDialog::OnSpeedChanged, this);
    routeRow->Add(m_speedSpin, 0);

    mainSizer->Add(routeRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 6);

    // --- 3. Model & Fetch ---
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

    // --- 4. Time Scrubber ---
    m_timeLabel = MakeLabel(this, "Forecast: --  (Right-click chart or select a route)");
    mainSizer->Add(m_timeLabel, 0, wxLEFT | wxRIGHT, 6);

    m_timeScrubber = new wxSlider(this, wxID_ANY, 0, 0, 144, wxDefaultPosition, wxDefaultSize, wxSL_HORIZONTAL);
    m_timeScrubber->Bind(wxEVT_SLIDER, &ViewerDialog::OnScrubberChanged, this);
    mainSizer->Add(m_timeScrubber, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

    // --- 5. Ship-Vector Compass Panel ---
    m_compass = new CompassPanel(this);
    m_compass->SetShipHeading(m_hdgSpin->GetValue());
    mainSizer->Add(m_compass, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);

    // --- 6. Ice Chart Source Bar + Master ON/OFF Toggle ---
    auto* iceRow = new wxBoxSizer(wxHORIZONTAL);
    iceRow->Add(MakeLabel(this, "Ice:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);

    m_iceChoice = new wxChoice(this, wxID_ANY);
    for (const auto& p : m_iceRegistry.GetProviders()) {
        m_iceChoice->Append(p.displayName);
    }
    m_iceChoice->SetSelection(0);
    iceRow->Add(m_iceChoice, 1, wxEXPAND | wxRIGHT, 4);

    m_dlIceBtn = new wxButton(this, wxID_ANY, "Get", wxDefaultPosition, wxSize(44, -1));
    m_dlIceBtn->SetToolTip("Download selected ice chart directly");
    m_dlIceBtn->Bind(wxEVT_BUTTON, &ViewerDialog::OnDownloadIce, this);
    iceRow->Add(m_dlIceBtn, 0, wxRIGHT, 4);

    auto* webBtn = new wxButton(this, wxID_ANY, "Web", wxDefaultPosition, wxSize(44, -1));
    webBtn->SetToolTip("Open download page in browser (drag & drop file here)");
    webBtn->Bind(wxEVT_BUTTON, &ViewerDialog::OnOpenIceWeb, this);
    iceRow->Add(webBtn, 0, wxRIGHT, 4);

    m_masterIceBtn = new wxToggleButton(this, wxID_ANY, "Ice: ON", wxDefaultPosition, wxSize(64, -1));
    m_masterIceBtn->SetValue(true);
    m_masterIceBtn->SetToolTip("Master switch: quickly show or hide all ice charts");
    m_masterIceBtn->Bind(wxEVT_TOGGLEBUTTON, &ViewerDialog::OnMasterIceToggle, this);
    iceRow->Add(m_masterIceBtn, 0);

    mainSizer->Add(iceRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

    // --- 7. Loaded Ice Layers Manager (with Publication Dates) ---
    auto* layerRow = new wxBoxSizer(wxHORIZONTAL);
    m_iceLayerList = new wxCheckListBox(this, wxID_ANY, wxDefaultPosition, wxSize(-1, 64));
    m_iceLayerList->SetBackgroundColour(kBgPanel);
    m_iceLayerList->SetForegroundColour(kFgLight);
    m_iceLayerList->Bind(wxEVT_CHECKLISTBOX, &ViewerDialog::OnIceLayerToggled, this);
    layerRow->Add(m_iceLayerList, 1, wxEXPAND | wxRIGHT, 4);

    auto* removeBtn = new wxButton(this, wxID_ANY, "✕", wxDefaultPosition, wxSize(28, 28));
    removeBtn->SetToolTip("Remove selected ice chart layer");
    removeBtn->Bind(wxEVT_BUTTON, &ViewerDialog::OnRemoveIceLayer, this);
    layerRow->Add(removeBtn, 0, wxALIGN_TOP);

    mainSizer->Add(layerRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);

    // --- 8. Status Bar ---
    m_statusText = MakeLabel(this, "Ready. Drag & drop .kmz/.zip/.shp ice charts here.", kFgMuted);
    mainSizer->Add(m_statusText, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);

    RefreshRouteList();
    RefreshIceLayerList();
    SetSizerAndFit(mainSizer);
}

void ViewerDialog::RefreshIceLayerList() {
    m_iceLayerList->Clear();
    m_layerIds.clear();

    auto summaries = m_iceManager.GetLayerSummaries();
    for (size_t i = 0; i < summaries.size(); ++i) {
        wxString label = wxString::Format("%s  [Pub: %s]",
                                          summaries[i].displayName,
                                          summaries[i].publishedDate);
        m_iceLayerList->Append(label);
        m_iceLayerList->Check(static_cast<unsigned int>(i), summaries[i].visible);
        m_layerIds.push_back(summaries[i].id);
    }
}

void ViewerDialog::HandleDroppedFile(const wxString& path) {
    std::string status;
    bool ok = m_iceManager.LoadLocalFile(path.ToStdString(), status);
    m_statusText->SetLabel(status);
    if (ok) {
        m_masterIceBtn->SetValue(true);
        m_masterIceBtn->SetLabel("Ice: ON");
        RefreshIceLayerList();
        RequestRefresh(GetOCPNCanvasWindow());
    }
}

void ViewerDialog::RefreshRouteList() {
    m_routeChoice->Clear();
    m_routeGuids.clear();
    m_activeRouteWpts.clear();

    m_routeChoice->Append("(Point Mode)");
    m_routeGuids.push_back("");

    wxArrayString guids = GetRouteGUIDArray();
    for (size_t i = 0; i < guids.GetCount(); ++i) {
        auto route = GetRoute_Plugin(guids[i]);
        if (!route || !route->pWaypointList || route->pWaypointList->GetCount() < 2) continue;

        wxString name = route->m_NameString.IsEmpty() ? wxString::Format("Route %zu", i + 1) : route->m_NameString;
        m_routeChoice->Append(name);
        m_routeGuids.push_back(guids[i]);
    }
    m_routeChoice->SetSelection(0);
}

void ViewerDialog::LoadSelectedRoute() {
    m_activeRouteWpts.clear();
    int sel = m_routeChoice->GetSelection();
    if (sel <= 0 || sel >= static_cast<int>(m_routeGuids.size())) return;

    auto route = GetRoute_Plugin(m_routeGuids[sel]);
    if (!route || !route->pWaypointList) return;

    for (auto* node = route->pWaypointList->GetFirst(); node; node = node->GetNext()) {
        PlugIn_Waypoint* wp = node->GetData();
        if (wp) m_activeRouteWpts.push_back({wp->m_lat, wp->m_lon});
    }

    if (m_activeRouteWpts.size() >= 2) {
        m_gpsCheck->SetValue(false);
        UpdateWeatherDisplay(m_timeScrubber->GetValue());
        TriggerFetch();
    }
}

bool ViewerDialog::InterpolateRouteAtHour(int hourIndex, double& outLat, double& outLon,
                                          double& outCourseDeg, double& outDistNm, double& outTotalNm) const {
    if (m_activeRouteWpts.size() < 2) return false;

    double totalNm = 0.0;
    for (size_t i = 0; i + 1 < m_activeRouteWpts.size(); ++i) {
        totalNm += DistanceNm(m_activeRouteWpts[i].lat, m_activeRouteWpts[i].lon,
                              m_activeRouteWpts[i + 1].lat, m_activeRouteWpts[i + 1].lon);
    }
    outTotalNm = totalNm;

    double targetNm = static_cast<double>(hourIndex) * static_cast<double>(m_speedSpin->GetValue());
    if (targetNm >= totalNm) {
        outDistNm = totalNm;
        size_t last = m_activeRouteWpts.size() - 1;
        outLat = m_activeRouteWpts[last].lat;
        outLon = m_activeRouteWpts[last].lon;
        outCourseDeg = BearingDeg(m_activeRouteWpts[last - 1].lat, m_activeRouteWpts[last - 1].lon,
                                  m_activeRouteWpts[last].lat, m_activeRouteWpts[last].lon);
        return true;
    }

    outDistNm = targetNm;
    double accum = 0.0;
    for (size_t i = 0; i + 1 < m_activeRouteWpts.size(); ++i) {
        double legNm = DistanceNm(m_activeRouteWpts[i].lat, m_activeRouteWpts[i].lon,
                                  m_activeRouteWpts[i + 1].lat, m_activeRouteWpts[i + 1].lon);
        if (accum + legNm >= targetNm && legNm > 1e-6) {
            double frac = (targetNm - accum) / legNm;
            outLat = m_activeRouteWpts[i].lat + frac * (m_activeRouteWpts[i + 1].lat - m_activeRouteWpts[i].lat);
            outLon = m_activeRouteWpts[i].lon + frac * (m_activeRouteWpts[i + 1].lon - m_activeRouteWpts[i].lon);
            outCourseDeg = BearingDeg(m_activeRouteWpts[i].lat, m_activeRouteWpts[i].lon,
                                      m_activeRouteWpts[i + 1].lat, m_activeRouteWpts[i + 1].lon);
            return true;
        }
        accum += legNm;
    }
    return false;
}

void ViewerDialog::OnRouteSelected(wxCommandEvent& event) { LoadSelectedRoute(); }

void ViewerDialog::OnRefreshRoutes(wxCommandEvent& event) {
    RefreshRouteList();
    m_statusText->SetLabel(wxString::Format("Loaded %zu route(s) from OpenCPN.", m_routeGuids.size() - 1));
}

void ViewerDialog::OnSpeedChanged(wxSpinEvent& event) {
    if (m_activeRouteWpts.size() >= 2) UpdateWeatherDisplay(m_timeScrubber->GetValue());
}

void ViewerDialog::SetTargetPosition(double lat, double lon, bool autoFetch) {
    m_gpsCheck->SetValue(false);
    m_routeChoice->SetSelection(0);
    m_activeRouteWpts.clear();
    m_latInput->SetValue(wxString::Format("%.4f", lat));
    m_lonInput->SetValue(wxString::Format("%.4f", lon));
    if (autoFetch) TriggerFetch();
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
    double rLat = 0.0, rLon = 0.0, rCourse = 0.0, rDist = 0.0, rTotal = 0.0;
    bool onRoute = InterpolateRouteAtHour(index, rLat, rLon, rCourse, rDist, rTotal);

    if (onRoute) {
        m_latInput->SetValue(wxString::Format("%.4f", rLat));
        m_lonInput->SetValue(wxString::Format("%.4f", rLon));
        int hdgInt = static_cast<int>(std::round(rCourse)) % 360;
        m_hdgSpin->SetValue(hdgInt);
        m_compass->SetShipHeading(rCourse);
    }

    if (m_forecast.hourly.empty()) {
        if (onRoute) {
            m_timeLabel->SetLabel(wxString::Format("+%02dh | Route %.1f / %.1f NM (COG %03.0f°)",
                                                   index, rDist, rTotal, rCourse));
        } else {
            m_timeLabel->SetLabel(wxString::Format("Forecast Offset: +%02dh UTC (no data)", index));
        }
        return;
    }

    if (index < 0) index = 0;
    if (index >= static_cast<int>(m_forecast.hourly.size())) {
        index = static_cast<int>(m_forecast.hourly.size()) - 1;
    }

    const auto& pt = m_forecast.hourly[index];
    if (onRoute) {
        m_timeLabel->SetLabel(wxString::Format("%s UTC (+%dh) | %.1f/%.1f NM",
                                               pt.isoTime, index, rDist, rTotal));
    } else {
        m_timeLabel->SetLabel(wxString::Format("Forecast: %s UTC  (+%dh)", pt.isoTime, index));
    }
    m_compass->SetWeatherPoint(pt, true);
}

void ViewerDialog::OnMasterIceToggle(wxCommandEvent& event) {
    bool on = m_masterIceBtn->GetValue();
    m_masterIceBtn->SetLabel(on ? "Ice: ON" : "Ice: OFF");
    m_iceManager.SetOverlayVisible(on);
    RequestRefresh(GetOCPNCanvasWindow());
}

void ViewerDialog::OnIceLayerToggled(wxCommandEvent& event) {
    int idx = event.GetInt();
    if (idx < 0 || idx >= static_cast<int>(m_layerIds.size())) return;
    bool checked = m_iceLayerList->IsChecked(static_cast<unsigned int>(idx));
    m_iceManager.SetLayerVisible(m_layerIds[idx], checked);
    RequestRefresh(GetOCPNCanvasWindow());
}

void ViewerDialog::OnRemoveIceLayer(wxCommandEvent& event) {
    int sel = m_iceLayerList->GetSelection();
    if (sel == wxNOT_FOUND || sel >= static_cast<int>(m_layerIds.size())) return;
    m_iceManager.RemoveLayer(m_layerIds[sel]);
    RefreshIceLayerList();
    RequestRefresh(GetOCPNCanvasWindow());
    m_statusText->SetLabel("Removed ice chart layer.");
}

void ViewerDialog::OnFetchWeather(wxCommandEvent& event) { TriggerFetch(); }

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
            }
            UpdateWeatherDisplay(m_timeScrubber->GetValue());
            m_statusText->SetLabel(wxString::Format("Fetched: %s | Run: %s",
                                                    m_forecast.fetchedAtUtc, m_forecast.modelRunUtc));
        });
    }).detach();
}

void ViewerDialog::OnDownloadIce(wxCommandEvent& event) {
    int sel = m_iceChoice->GetSelection();
    const auto& providers = m_iceRegistry.GetProviders();
    if (sel < 0 || sel >= static_cast<int>(providers.size())) return;

    IceProviderInfo selected = providers[sel];
    m_dlIceBtn->Disable();
    m_statusText->SetLabel("Downloading " + selected.displayName + "...");

    std::thread([this, selected]() {
        std::string status;
        bool ok = m_iceManager.DownloadProvider(selected, status);

        CallAfter([this, ok, status = std::move(status)]() {
            m_dlIceBtn->Enable();
            m_statusText->SetLabel(status);
            if (ok) {
                m_masterIceBtn->SetValue(true);
                m_masterIceBtn->SetLabel("Ice: ON");
                RefreshIceLayerList();
                RequestRefresh(GetOCPNCanvasWindow());
            }
        });
    }).detach();
}

void ViewerDialog::OnOpenIceWeb(wxCommandEvent& event) {
    int sel = m_iceChoice->GetSelection();
    const auto& providers = m_iceRegistry.GetProviders();
    if (sel < 0 || sel >= static_cast<int>(providers.size())) return;

    wxLaunchDefaultBrowser(providers[sel].pageUrl);
    m_statusText->SetLabel("Opened download page. Drag & drop the downloaded file here.");
}