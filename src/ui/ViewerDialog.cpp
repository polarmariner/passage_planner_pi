#include "ViewerDialog.h"
#include "ocpn_plugin.h"
#include <wx/dnd.h>
#include <wx/utils.h>
#include <algorithm>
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

bool InterpolateWaypointsAtDistance(const std::vector<RouteWaypoint>& wpts, double targetNm,
                                    double& outLat, double& outLon, double& outCourseDeg,
                                    double& outClampedDistNm, double& outTotalNm) {
    if (wpts.size() < 2) return false;

    double totalNm = 0.0;
    for (size_t i = 0; i + 1 < wpts.size(); ++i) {
        totalNm += DistanceNm(wpts[i].lat, wpts[i].lon, wpts[i + 1].lat, wpts[i + 1].lon);
    }
    outTotalNm = totalNm;

    if (targetNm <= 0.0) {
        outClampedDistNm = 0.0;
        outLat = wpts[0].lat;
        outLon = wpts[0].lon;
        outCourseDeg = BearingDeg(wpts[0].lat, wpts[0].lon, wpts[1].lat, wpts[1].lon);
        return true;
    }

    if (targetNm >= totalNm) {
        outClampedDistNm = totalNm;
        size_t last = wpts.size() - 1;
        outLat = wpts[last].lat;
        outLon = wpts[last].lon;
        outCourseDeg = BearingDeg(wpts[last - 1].lat, wpts[last - 1].lon,
                                  wpts[last].lat, wpts[last].lon);
        return true;
    }

    outClampedDistNm = targetNm;
    double accum = 0.0;
    for (size_t i = 0; i + 1 < wpts.size(); ++i) {
        double legNm = DistanceNm(wpts[i].lat, wpts[i].lon, wpts[i + 1].lat, wpts[i + 1].lon);
        if (accum + legNm >= targetNm && legNm > 1e-6) {
            double frac = (targetNm - accum) / legNm;
            outLat = wpts[i].lat + frac * (wpts[i + 1].lat - wpts[i].lat);
            outLon = wpts[i].lon + frac * (wpts[i + 1].lon - wpts[i].lon);
            outCourseDeg = BearingDeg(wpts[i].lat, wpts[i].lon, wpts[i + 1].lat, wpts[i + 1].lon);
            return true;
        }
        accum += legNm;
    }
    return false;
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
    : wxFrame(parent, wxID_ANY, "Passage Planner", wxDefaultPosition, wxSize(380, 530),
              wxDEFAULT_FRAME_STYLE | wxFRAME_FLOAT_ON_PARENT),
      m_iceRegistry(iceRegistry),
      m_iceManager(iceManager) {

    SetMinSize(wxSize(130, 145));
    Bind(wxEVT_CLOSE_WINDOW, &ViewerDialog::OnClose, this);

    m_rootPanel = new wxPanel(this);
    m_rootPanel->SetMinSize(wxSize(120, 130));
    m_rootPanel->SetBackgroundColour(kBgDark);
    m_rootPanel->SetForegroundColour(kFgLight);
    m_rootPanel->SetDropTarget(new IceDropTarget(this));

    auto* mainSizer = new wxBoxSizer(wxVERTICAL);

    // --- Collapsible Top Controls (Position, Route, Model, Chart Overlay) ---
    m_topControlsPanel = new wxPanel(m_rootPanel);
    m_topControlsPanel->SetBackgroundColour(kBgDark);
    auto* topCtrlSizer = new wxBoxSizer(wxVERTICAL);

    auto* posRow = new wxBoxSizer(wxHORIZONTAL);
    posRow->Add(MakeLabel(m_topControlsPanel, "Lat:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 3);
    m_latInput = new wxTextCtrl(m_topControlsPanel, wxID_ANY, "-58.0000", wxDefaultPosition, wxSize(72, -1));
    posRow->Add(m_latInput, 1, wxRIGHT, 6);

    posRow->Add(MakeLabel(m_topControlsPanel, "Lon:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 3);
    m_lonInput = new wxTextCtrl(m_topControlsPanel, wxID_ANY, "-65.0000", wxDefaultPosition, wxSize(72, -1));
    posRow->Add(m_lonInput, 1, wxRIGHT, 6);

    posRow->Add(MakeLabel(m_topControlsPanel, "HDG:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 3);
    m_hdgSpin = new wxSpinCtrl(m_topControlsPanel, wxID_ANY, "180", wxDefaultPosition, wxSize(56, -1),
                               wxSP_ARROW_KEYS | wxSP_WRAP, 0, 359, 180);
    m_hdgSpin->Bind(wxEVT_SPINCTRL, &ViewerDialog::OnHeadingChanged, this);
    posRow->Add(m_hdgSpin, 0, wxRIGHT, 6);

    m_gpsCheck = new wxCheckBox(m_topControlsPanel, wxID_ANY, "GPS");
    m_gpsCheck->SetForegroundColour(kFgLight);
    m_gpsCheck->SetValue(true);
    m_gpsCheck->SetToolTip("Sync heading and position from OpenCPN GPS");
    posRow->Add(m_gpsCheck, 0, wxALIGN_CENTER_VERTICAL);

    topCtrlSizer->Add(posRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 6);

    auto* routeRow = new wxBoxSizer(wxHORIZONTAL);
    routeRow->Add(MakeLabel(m_topControlsPanel, "Route:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);

    m_routeChoice = new wxChoice(m_topControlsPanel, wxID_ANY);
    m_routeChoice->Bind(wxEVT_CHOICE, &ViewerDialog::OnRouteSelected, this);
    routeRow->Add(m_routeChoice, 1, wxEXPAND | wxRIGHT, 4);

    auto* refreshBtn = new wxButton(m_topControlsPanel, wxID_ANY, "↻", wxDefaultPosition, wxSize(28, -1));
    refreshBtn->SetToolTip("Reload routes from OpenCPN");
    refreshBtn->Bind(wxEVT_BUTTON, &ViewerDialog::OnRefreshRoutes, this);
    routeRow->Add(refreshBtn, 0, wxRIGHT, 6);

    routeRow->Add(MakeLabel(m_topControlsPanel, "SOG:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 3);
    m_speedSpin = new wxSpinCtrl(m_topControlsPanel, wxID_ANY, "10", wxDefaultPosition, wxSize(52, -1),
                                 wxSP_ARROW_KEYS, 1, 30, 10);
    m_speedSpin->Bind(wxEVT_SPINCTRL, &ViewerDialog::OnSpeedChanged, this);
    routeRow->Add(m_speedSpin, 0);

    topCtrlSizer->Add(routeRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 6);

    auto* modelRow = new wxBoxSizer(wxHORIZONTAL);
    wxArrayString models;
    models.Add("ECMWF IFS 9km (Auto-Days)");
    models.Add("Best Match Coastal (Auto-Days)");
    m_modelChoice = new wxChoice(m_topControlsPanel, wxID_ANY, wxDefaultPosition, wxDefaultSize, models);
    m_modelChoice->SetSelection(0);
    modelRow->Add(m_modelChoice, 1, wxEXPAND | wxRIGHT, 6);

    m_fetchBtn = new wxButton(m_topControlsPanel, wxID_ANY, "Fetch Weather");
    m_fetchBtn->Bind(wxEVT_BUTTON, &ViewerDialog::OnFetchWeather, this);
    modelRow->Add(m_fetchBtn, 0);
    topCtrlSizer->Add(modelRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 6);

    auto* overlayRow = new wxBoxSizer(wxHORIZONTAL);
    overlayRow->Add(MakeLabel(m_topControlsPanel, "Chart:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);

    wxArrayString overlays;
    overlays.Add("Overlay: Off");
    overlays.Add("Wind Arrows");
    overlays.Add("Swell Arrows");
    overlays.Add("Current Arrows");
    m_overlayChoice = new wxChoice(m_topControlsPanel, wxID_ANY, wxDefaultPosition, wxDefaultSize, overlays);
    m_overlayChoice->SetSelection(0);
    m_overlayChoice->Bind(wxEVT_CHOICE, &ViewerDialog::OnOverlayModeChanged, this);
    overlayRow->Add(m_overlayChoice, 1, wxEXPAND | wxRIGHT, 6);

    m_heatCheck = new wxCheckBox(m_topControlsPanel, wxID_ANY, "Contour");
    m_heatCheck->SetForegroundColour(kFgLight);
    m_heatCheck->SetValue(true);
    m_heatCheck->SetToolTip("Show smooth contoured heat mesh behind weather arrows");
    m_heatCheck->Bind(wxEVT_CHECKBOX, &ViewerDialog::OnHeatTintToggled, this);
    overlayRow->Add(m_heatCheck, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);

    m_gridBtn = new wxButton(m_topControlsPanel, wxID_ANY, "Grid", wxDefaultPosition, wxSize(46, -1));
    m_gridBtn->SetToolTip("Refresh 7x7 weather grid for current OpenCPN chart view");
    m_gridBtn->Bind(wxEVT_BUTTON, &ViewerDialog::OnFetchGrid, this);
    overlayRow->Add(m_gridBtn, 0);

    topCtrlSizer->Add(overlayRow, 0, wxEXPAND | wxALL, 6);

    m_topControlsPanel->SetSizer(topCtrlSizer);
    mainSizer->Add(m_topControlsPanel, 0, wxEXPAND);

    // --- Always-Visible Time Scrubber + Compact Toggle ---
    auto* timeHeaderRow = new wxBoxSizer(wxHORIZONTAL);
    m_timeLabel = MakeLabel(m_rootPanel, "Forecast: --");
    m_timeLabel->SetMinSize(wxSize(40, -1));
    timeHeaderRow->Add(m_timeLabel, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);

    m_compactBtn = new wxToggleButton(m_rootPanel, wxID_ANY, "Compact", wxDefaultPosition, wxSize(60, 20));
    m_compactBtn->SetMinSize(wxSize(44, 18));
    m_compactBtn->SetToolTip("Collapse controls to just the compass and time scrubber");
    m_compactBtn->Bind(wxEVT_TOGGLEBUTTON, &ViewerDialog::OnCompactToggle, this);
    timeHeaderRow->Add(m_compactBtn, 0, wxALIGN_CENTER_VERTICAL);

    mainSizer->Add(timeHeaderRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 4);

    m_timeScrubber = new wxSlider(m_rootPanel, wxID_ANY, 0, 0, 167, wxDefaultPosition, wxSize(80, -1), wxSL_HORIZONTAL);
    m_timeScrubber->SetMinSize(wxSize(60, 18));
    m_timeScrubber->Bind(wxEVT_SLIDER, &ViewerDialog::OnScrubberChanged, this);
    mainSizer->Add(m_timeScrubber, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 2);

    // --- Always-Visible Scaling Ship-Vector Compass Panel ---
    m_compass = new CompassPanel(m_rootPanel);
    m_compass->SetMinSize(wxSize(70, 70));
    m_compass->SetShipHeading(m_hdgSpin->GetValue());
    mainSizer->Add(m_compass, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

    // --- Collapsible Ice Controls + Status ---
    m_iceControlsPanel = new wxPanel(m_rootPanel);
    m_iceControlsPanel->SetBackgroundColour(kBgDark);
    auto* iceCtrlSizer = new wxBoxSizer(wxVERTICAL);

    auto* iceRow = new wxBoxSizer(wxHORIZONTAL);
    iceRow->Add(MakeLabel(m_iceControlsPanel, "Ice:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);

    m_iceChoice = new wxChoice(m_iceControlsPanel, wxID_ANY);
    for (const auto& p : m_iceRegistry.GetProviders()) {
        m_iceChoice->Append(p.displayName);
    }
    m_iceChoice->SetSelection(0);
    iceRow->Add(m_iceChoice, 1, wxEXPAND | wxRIGHT, 4);

    m_dlIceBtn = new wxButton(m_iceControlsPanel, wxID_ANY, "Get", wxDefaultPosition, wxSize(44, -1));
    m_dlIceBtn->SetToolTip("Download selected ice chart directly");
    m_dlIceBtn->Bind(wxEVT_BUTTON, &ViewerDialog::OnDownloadIce, this);
    iceRow->Add(m_dlIceBtn, 0, wxRIGHT, 4);

    auto* webBtn = new wxButton(m_iceControlsPanel, wxID_ANY, "Web", wxDefaultPosition, wxSize(44, -1));
    webBtn->SetToolTip("Open download page in browser (drag & drop file here)");
    webBtn->Bind(wxEVT_BUTTON, &ViewerDialog::OnOpenIceWeb, this);
    iceRow->Add(webBtn, 0, wxRIGHT, 4);

    m_masterIceBtn = new wxToggleButton(m_iceControlsPanel, wxID_ANY, "Ice: ON", wxDefaultPosition, wxSize(64, -1));
    m_masterIceBtn->SetValue(true);
    m_masterIceBtn->SetToolTip("Master switch: quickly show or hide all ice charts");
    m_masterIceBtn->Bind(wxEVT_TOGGLEBUTTON, &ViewerDialog::OnMasterIceToggle, this);
    iceRow->Add(m_masterIceBtn, 0);

    iceCtrlSizer->Add(iceRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

    auto* opacityRow = new wxBoxSizer(wxHORIZONTAL);
    opacityRow->Add(MakeLabel(m_iceControlsPanel, "Fill Opacity:"), 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);
    m_opacitySlider = new wxSlider(m_iceControlsPanel, wxID_ANY, m_iceManager.GetFillOpacity(), 0, 100,
                                   wxDefaultPosition, wxDefaultSize, wxSL_HORIZONTAL);
    m_opacitySlider->Bind(wxEVT_SLIDER, &ViewerDialog::OnOpacityChanged, this);
    opacityRow->Add(m_opacitySlider, 1, wxALIGN_CENTER_VERTICAL | wxRIGHT, 6);

    m_opacityLabel = MakeLabel(m_iceControlsPanel, wxString::Format("%d%%", m_iceManager.GetFillOpacity()), kFgMuted);
    opacityRow->Add(m_opacityLabel, 0, wxALIGN_CENTER_VERTICAL);
    iceCtrlSizer->Add(opacityRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

    auto* layerRow = new wxBoxSizer(wxHORIZONTAL);
    m_iceLayerList = new wxCheckListBox(m_iceControlsPanel, wxID_ANY, wxDefaultPosition, wxSize(-1, 64));
    m_iceLayerList->SetBackgroundColour(kBgPanel);
    m_iceLayerList->SetForegroundColour(kFgLight);
    m_iceLayerList->Bind(wxEVT_CHECKLISTBOX, &ViewerDialog::OnIceLayerToggled, this);
    layerRow->Add(m_iceLayerList, 1, wxEXPAND | wxRIGHT, 4);

    auto* removeBtn = new wxButton(m_iceControlsPanel, wxID_ANY, "✕", wxDefaultPosition, wxSize(28, 28));
    removeBtn->SetToolTip("Remove selected ice chart layer");
    removeBtn->Bind(wxEVT_BUTTON, &ViewerDialog::OnRemoveIceLayer, this);
    layerRow->Add(removeBtn, 0, wxALIGN_TOP);

    iceCtrlSizer->Add(layerRow, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 4);

    m_statusText = MakeLabel(m_iceControlsPanel, "Ready. Drag & drop .kmz/.zip/.shp ice charts here.", kFgMuted);
    iceCtrlSizer->Add(m_statusText, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);

    m_iceControlsPanel->SetSizer(iceCtrlSizer);
    mainSizer->Add(m_iceControlsPanel, 0, wxEXPAND);

    m_rootPanel->SetSizer(mainSizer);

    auto* frameSizer = new wxBoxSizer(wxVERTICAL);
    frameSizer->Add(m_rootPanel, 1, wxEXPAND);
    SetSizer(frameSizer);
    SetClientSize(wxSize(380, 510));

    RefreshIceLayerList();

    if (OpenMeteoClient::LoadForecastCache(m_forecast)) {
        m_latInput->SetValue(wxString::Format("%.4f", m_forecast.lat));
        m_lonInput->SetValue(wxString::Format("%.4f", m_forecast.lon));
        int maxIdx = static_cast<int>(m_forecast.hourly.size()) - 1;
        if (maxIdx > 0) m_timeScrubber->SetRange(0, maxIdx);
        UpdateWeatherDisplay(0);
        m_statusText->SetLabel(wxString::Format("Cached: %s | Run: %s",
                                                m_forecast.fetchedAtUtc, m_forecast.modelRunUtc));
    }

    RefreshRouteList(true);
}

void ViewerDialog::SetViewportBounds(double minLat, double maxLat, double minLon, double maxLon) {
    m_hasVpBounds = true;
    m_vpMinLat = minLat;
    m_vpMaxLat = maxLat;
    m_vpMinLon = minLon;
    m_vpMaxLon = maxLon;
}

void ViewerDialog::OnClose(wxCloseEvent& event) {
    Hide();
    RequestRefresh(GetOCPNCanvasWindow());
}

void ViewerDialog::OnCompactToggle(wxCommandEvent& event) {
    bool compact = m_compactBtn->GetValue();
    m_topControlsPanel->Show(!compact);
    m_iceControlsPanel->Show(!compact);
    m_compactBtn->SetLabel(compact ? "Full" : "Compact");
    m_rootPanel->Layout();
    Layout();
    if (compact) {
        SetClientSize(wxSize(165, 175));
    } else {
        SetClientSize(wxSize(380, 510));
    }
}

void ViewerDialog::OnOverlayModeChanged(wxCommandEvent& event) {
    int sel = m_overlayChoice->GetSelection();
    m_overlayMode = static_cast<WeatherOverlayMode>(std::clamp(sel, 0, 3));
    if (m_overlayMode != WeatherOverlayMode::Off && m_weatherGrid.empty()) {
        TriggerGridFetch();
    } else {
        RequestRefresh(GetOCPNCanvasWindow());
    }
}

void ViewerDialog::OnHeatTintToggled(wxCommandEvent& event) {
    RequestRefresh(GetOCPNCanvasWindow());
}

void ViewerDialog::OnFetchGrid(wxCommandEvent& event) {
    if (m_overlayMode == WeatherOverlayMode::Off) {
        m_overlayMode = WeatherOverlayMode::Wind;
        m_overlayChoice->SetSelection(1);
    }
    TriggerGridFetch();
}

void ViewerDialog::TriggerGridFetch() {
    double minLat = m_vpMinLat, maxLat = m_vpMaxLat;
    double minLon = m_vpMinLon, maxLon = m_vpMaxLon;

    if (!m_hasVpBounds) {
        double lat = -58.0, lon = -65.0;
        m_latInput->GetValue().ToDouble(&lat);
        m_lonInput->GetValue().ToDouble(&lon);
        minLat = lat - 4.0; maxLat = lat + 4.0;
        minLon = lon - 6.0; maxLon = lon + 6.0;
    }

    bool useBestMatch = (m_modelChoice->GetSelection() == 1);
    int gridN = m_gridCols;
    m_gridBtn->Disable();
    m_statusText->SetLabel(wxString::Format("Fetching %dx%d weather grid...", gridN, gridN));

    std::thread([this, minLat, maxLat, minLon, maxLon, gridN, useBestMatch]() {
        std::vector<WeatherGridPoint> grid;
        std::string err;
        bool ok = OpenMeteoClient::FetchGridForecasts(minLat, maxLat, minLon, maxLon,
                                                        gridN, useBestMatch, grid, err, 7);

        CallAfter([this, ok, gridN, grid = std::move(grid), err = std::move(err)]() mutable {
            m_gridBtn->Enable();
            if (!ok || grid.empty()) {
                m_statusText->SetLabel("Grid error: " + err);
                return;
            }
            m_weatherGrid = std::move(grid);
            m_statusText->SetLabel(wxString::Format("Loaded %dx%d contoured grid.", gridN, gridN));
            RequestRefresh(GetOCPNCanvasWindow());
        });
    }).detach();
}

bool ViewerDialog::GetScrubMarker(double& outLat, double& outLon, double& outCourseDeg, int& outHour) const {
    if (!m_hasScrubMarker) return false;
    outLat = m_markerLat;
    outLon = m_markerLon;
    outCourseDeg = m_markerCourse;
    outHour = m_markerHour;
    return true;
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

void ViewerDialog::RefreshRouteList(bool selectActiveIfPresent) {
    m_routeChoice->Clear();
    m_routeGuids.clear();
    m_activeRouteWpts.clear();
    m_routeSamples.clear();
    m_hasScrubMarker = false;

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

    if (selectActiveIfPresent && m_routeChoice->GetCount() > 1) {
        m_routeChoice->SetSelection(1);
        LoadSelectedRoute();
    } else {
        m_routeChoice->SetSelection(0);
    }
}

void ViewerDialog::LoadSelectedRoute() {
    m_activeRouteWpts.clear();
    m_routeSamples.clear();
    m_hasScrubMarker = false;

    int sel = m_routeChoice->GetSelection();
    if (sel <= 0 || sel >= static_cast<int>(m_routeGuids.size())) {
        UpdateWeatherDisplay(m_timeScrubber->GetValue());
        RequestRefresh(GetOCPNCanvasWindow());
        return;
    }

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
    double targetNm = static_cast<double>(hourIndex) * static_cast<double>(m_speedSpin->GetValue());
    return InterpolateWaypointsAtDistance(m_activeRouteWpts, targetNm,
                                          outLat, outLon, outCourseDeg, outDistNm, outTotalNm);
}

void ViewerDialog::OnRouteSelected(wxCommandEvent& event) { LoadSelectedRoute(); }

void ViewerDialog::OnRefreshRoutes(wxCommandEvent& event) {
    RefreshRouteList(true);
    m_statusText->SetLabel(wxString::Format("Loaded %zu route(s) from OpenCPN.", m_routeGuids.size() - 1));
}

void ViewerDialog::OnSpeedChanged(wxSpinEvent& event) {
    if (m_activeRouteWpts.size() >= 2) UpdateWeatherDisplay(m_timeScrubber->GetValue());
}

void ViewerDialog::SetTargetPosition(double lat, double lon, bool autoFetch) {
    m_gpsCheck->SetValue(false);
    m_routeChoice->SetSelection(0);
    m_activeRouteWpts.clear();
    m_routeSamples.clear();
    m_hasScrubMarker = false;
    m_latInput->SetValue(wxString::Format("%.4f", lat));
    m_lonInput->SetValue(wxString::Format("%.4f", lon));
    RequestRefresh(GetOCPNCanvasWindow());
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
    if (m_overlayMode != WeatherOverlayMode::Off && !m_weatherGrid.empty()) {
        RequestRefresh(GetOCPNCanvasWindow());
    }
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

        m_hasScrubMarker = true;
        m_markerLat = rLat;
        m_markerLon = rLon;
        m_markerCourse = rCourse;
        m_markerHour = index;
        RequestRefresh(GetOCPNCanvasWindow());
    } else {
        m_hasScrubMarker = false;
    }

    const PointForecast* activeForecast = &m_forecast;
    if (onRoute && !m_routeSamples.empty()) {
        const RouteForecastSample* nearest = &m_routeSamples.front();
        double bestDiff = std::abs(nearest->distNm - rDist);
        for (const auto& s : m_routeSamples) {
            double diff = std::abs(s.distNm - rDist);
            if (diff < bestDiff) {
                bestDiff = diff;
                nearest = &s;
            }
        }
        activeForecast = &nearest->forecast;
    }

    if (activeForecast->hourly.empty()) {
        if (onRoute) {
            m_timeLabel->SetLabel(wxString::Format("+%02dh | %.1f/%.1f NM (COG %03.0f°)",
                                                   index, rDist, rTotal, rCourse));
        } else {
            m_timeLabel->SetLabel(wxString::Format("Forecast Offset: +%02dh UTC (no data)", index));
        }
        return;
    }

    if (index < 0) index = 0;
    if (index >= static_cast<int>(activeForecast->hourly.size())) {
        index = static_cast<int>(activeForecast->hourly.size()) - 1;
    }

    const auto& pt = activeForecast->hourly[index];
    if (onRoute) {
        m_timeLabel->SetLabel(wxString::Format("%s (+%dh) | %.0f/%.0f NM",
                                               pt.isoTime, index, rDist, rTotal));
    } else {
        m_timeLabel->SetLabel(wxString::Format("%s UTC (+%dh)", pt.isoTime, index));
    }
    m_compass->SetWeatherPoint(pt, true);
}

void ViewerDialog::OnMasterIceToggle(wxCommandEvent& event) {
    bool on = m_masterIceBtn->GetValue();
    m_masterIceBtn->SetLabel(on ? "Ice: ON" : "Ice: OFF");
    m_iceManager.SetOverlayVisible(on);
    RequestRefresh(GetOCPNCanvasWindow());
}

void ViewerDialog::OnOpacityChanged(wxCommandEvent& event) {
    int val = m_opacitySlider->GetValue();
    m_opacityLabel->SetLabel(wxString::Format("%d%%", val));
    m_iceManager.SetFillOpacity(val);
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
    bool useBestMatch = (m_modelChoice->GetSelection() == 1);

    if (m_activeRouteWpts.size() >= 2) {
        auto wpts = m_activeRouteWpts;
        int sog = m_speedSpin->GetValue();

        double totalNm = 0.0;
        for (size_t i = 0; i + 1 < wpts.size(); ++i) {
            totalNm += DistanceNm(wpts[i].lat, wpts[i].lon, wpts[i + 1].lat, wpts[i + 1].lon);
        }
        int transitDays = static_cast<int>(std::ceil(totalNm / (static_cast<double>(sog) * 24.0))) + 1;
        int forecastDays = std::clamp(transitDays, 3, 15);

        m_fetchBtn->Disable();
        m_statusText->SetLabel(wxString::Format("Batch-fetching %d-day weather along route...", forecastDays));

        std::thread([this, wpts = std::move(wpts), sog, totalNm, forecastDays, useBestMatch]() {
            double maxCoveredNm = std::min(totalNm, static_cast<double>(forecastDays) * 24.0 * static_cast<double>(sog));
            int numSamples = std::clamp(static_cast<int>(std::ceil(maxCoveredNm / 40.0)) + 1, 2, 30);

            std::vector<std::pair<double, double>> coords;
            std::vector<double> dists;
            coords.reserve(numSamples);
            dists.reserve(numSamples);

            for (int i = 0; i < numSamples; ++i) {
                double targetNm = (numSamples > 1)
                                      ? (maxCoveredNm * static_cast<double>(i) / static_cast<double>(numSamples - 1))
                                      : 0.0;
                double sLat = 0.0, sLon = 0.0, sCourse = 0.0, sClamped = 0.0, sTotal = 0.0;
                if (InterpolateWaypointsAtDistance(wpts, targetNm, sLat, sLon, sCourse, sClamped, sTotal)) {
                    coords.push_back({sLat, sLon});
                    dists.push_back(sClamped);
                }
            }

            std::vector<PointForecast> forecasts;
            std::string err;
            bool ok = OpenMeteoClient::FetchBatchForecasts(coords, useBestMatch, forecasts, err, forecastDays);

            std::vector<RouteForecastSample> samples;
            if (ok) {
                for (size_t i = 0; i < forecasts.size() && i < dists.size(); ++i) {
                    samples.push_back({dists[i], coords[i].first, coords[i].second, std::move(forecasts[i])});
                }
            }

            CallAfter([this, ok, forecastDays, samples = std::move(samples), err = std::move(err)]() mutable {
                m_fetchBtn->Enable();
                if (!ok || samples.empty()) {
                    m_statusText->SetLabel("Route fetch error: " + err);
                    return;
                }
                m_routeSamples = std::move(samples);
                m_forecast = m_routeSamples.front().forecast;
                OpenMeteoClient::SaveForecastCache(m_forecast);

                int maxIdx = static_cast<int>(m_forecast.hourly.size()) - 1;
                if (maxIdx > 0) m_timeScrubber->SetRange(0, maxIdx);
                UpdateWeatherDisplay(m_timeScrubber->GetValue());
                m_statusText->SetLabel(wxString::Format("Route (%zu pts, %dd) | Fetched: %s | Run: %s",
                                                        m_routeSamples.size(),
                                                        forecastDays,
                                                        m_forecast.fetchedAtUtc,
                                                        m_forecast.modelRunUtc));
            });
        }).detach();
        return;
    }

    double lat = 0.0, lon = 0.0;
    if (!m_latInput->GetValue().ToDouble(&lat) || !m_lonInput->GetValue().ToDouble(&lon)) {
        m_statusText->SetLabel("Invalid Lat/Lon values.");
        return;
    }

    m_routeSamples.clear();
    m_fetchBtn->Disable();
    m_statusText->SetLabel("Fetching 7-day ECMWF + Marine...");

    std::thread([this, lat, lon, useBestMatch]() {
        PointForecast result;
        std::string err;
        bool ok = OpenMeteoClient::FetchPointForecast(lat, lon, useBestMatch, result, err, 7);

        CallAfter([this, ok, result = std::move(result), err = std::move(err)]() {
            m_fetchBtn->Enable();
            if (!ok) {
                m_statusText->SetLabel("Error: " + err);
                return;
            }
            m_forecast = result;
            OpenMeteoClient::SaveForecastCache(m_forecast);
            int maxIdx = static_cast<int>(m_forecast.hourly.size()) - 1;
            if (maxIdx > 0) {
                m_timeScrubber->SetRange(0, maxIdx);
            }
            UpdateWeatherDisplay(m_timeScrubber->GetValue());
            m_statusText->SetLabel(wxString::Format("7d Fetched: %s | Run: %s",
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
