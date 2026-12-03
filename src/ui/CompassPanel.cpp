#include "CompassPanel.h"
#include <wx/dcbuffer.h>
#include <wx/graphics.h>
#include <cmath>
#include <memory>

namespace {
constexpr double kPi = 3.14159265358979323846;

double DegToScreenRad(double deg) {
    return (deg - 90.0) * kPi / 180.0;
}

void DrawArrow(wxGraphicsContext* gc, double x1, double y1, double x2, double y2,
               const wxColour& colour, double width) {
    gc->SetPen(wxPen(colour, static_cast<int>(width)));
    gc->SetBrush(wxBrush(colour));

    wxGraphicsPath line = gc->CreatePath();
    line.MoveToPoint(x1, y1);
    line.AddLineToPoint(x2, y2);
    gc->StrokePath(line);

    double angle = std::atan2(y2 - y1, x2 - x1);
    double headLen = 8.5;
    double headAngle = 0.45;

    wxGraphicsPath head = gc->CreatePath();
    head.MoveToPoint(x2, y2);
    head.AddLineToPoint(x2 - headLen * std::cos(angle - headAngle),
                        y2 - headLen * std::sin(angle - headAngle));
    head.AddLineToPoint(x2 - headLen * std::cos(angle + headAngle),
                        y2 - headLen * std::sin(angle + headAngle));
    head.CloseSubpath();
    gc->FillPath(head);
}
} // namespace

CompassPanel::CompassPanel(wxWindow* parent)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxSize(340, 270)) {
    SetMinSize(wxSize(320, 250));
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    Bind(wxEVT_PAINT, &CompassPanel::OnPaint, this);
}

void CompassPanel::SetWeatherPoint(const WeatherPoint& pt, bool hasData) {
    m_point = pt;
    m_hasData = hasData;
    Refresh();
}

void CompassPanel::SetShipHeading(double headingDeg) {
    m_headingDeg = std::fmod(headingDeg, 360.0);
    if (m_headingDeg < 0.0) m_headingDeg += 360.0;
    Refresh();
}

void CompassPanel::OnPaint(wxPaintEvent& event) {
    wxAutoBufferedPaintDC dc(this);
    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
    if (!gc) return;

    wxSize sz = GetClientSize();
    double w = sz.GetWidth();
    double h = sz.GetHeight();

    // Dark marine background
    gc->SetBrush(wxBrush(wxColour(15, 23, 42)));
    gc->SetPen(*wxTRANSPARENT_PEN);
    gc->DrawRectangle(0, 0, w, h);

    double legendH = 42.0;
    double cx = w * 0.5;
    double cy = (h - legendH) * 0.5;
    double radius = std::min(w, h - legendH) * 0.40;

    // Compass ring
    gc->SetPen(wxPen(wxColour(71, 85, 105), 2));
    gc->SetBrush(*wxTRANSPARENT_BRUSH);
    gc->DrawEllipse(cx - radius, cy - radius, radius * 2.0, radius * 2.0);

    // 30-degree ticks
    for (int deg = 0; deg < 360; deg += 30) {
        double rad = DegToScreenRad(deg);
        double inner = (deg % 90 == 0) ? radius - 8.0 : radius - 4.0;
        gc->SetPen(wxPen(wxColour(148, 163, 184), (deg % 90 == 0) ? 2 : 1));
        wxGraphicsPath tick = gc->CreatePath();
        tick.MoveToPoint(cx + inner * std::cos(rad), cy + inner * std::sin(rad));
        tick.AddLineToPoint(cx + radius * std::cos(rad), cy + radius * std::sin(rad));
        gc->StrokePath(tick);
    }

    // Cardinal labels (N / E / S / W)
    wxFont cardFont(9, wxFONTFAMILY_SWISS, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_BOLD);
    gc->SetFont(cardFont, wxColour(226, 232, 240));
    const char* labels[4] = {"N", "E", "S", "W"};
    for (int i = 0; i < 4; ++i) {
        double rad = DegToScreenRad(i * 90.0);
        double tw = 0, th = 0;
        gc->GetTextExtent(labels[i], &tw, &th);
        double lx = cx + (radius + 11.0) * std::cos(rad) - tw * 0.5;
        double ly = cy + (radius + 11.0) * std::sin(rad) - th * 0.5;
        gc->DrawText(labels[i], lx, ly);
    }

    // Ship silhouette rotated to heading
    gc->PushState();
    gc->Translate(cx, cy);
    gc->Rotate(m_headingDeg * kPi / 180.0);

    wxGraphicsPath ship = gc->CreatePath();
    ship.MoveToPoint(0.0, -22.0);     // Bow
    ship.AddLineToPoint(8.0, -5.0);   // Stbd shoulder
    ship.AddLineToPoint(7.0, 18.0);   // Stbd stern
    ship.AddLineToPoint(-7.0, 18.0);  // Port stern
    ship.AddLineToPoint(-8.0, -5.0);  // Port shoulder
    ship.CloseSubpath();

    gc->SetBrush(wxBrush(wxColour(203, 213, 225, 220)));
    gc->SetPen(wxPen(wxColour(255, 255, 255), 1));
    gc->DrawPath(ship);

    // Heading line ahead of bow
    gc->SetPen(wxPen(wxColour(248, 113, 113, 180), 1, wxPENSTYLE_SHORT_DASH));
    wxGraphicsPath hdgLine = gc->CreatePath();
    hdgLine.MoveToPoint(0.0, -22.0);
    hdgLine.AddLineToPoint(0.0, -radius + 6.0);
    gc->StrokePath(hdgLine);
    gc->PopState();

    // Environmental vectors
    if (m_hasData) {
        double rOuter = radius - 6.0;
        double rInner = 27.0;

        if (m_point.windSpeedKn > 0.1) {
            double rad = DegToScreenRad(m_point.windDirFrom);
            DrawArrow(gc.get(),
                      cx + rOuter * std::cos(rad), cy + rOuter * std::sin(rad),
                      cx + rInner * std::cos(rad), cy + rInner * std::sin(rad),
                      wxColour(34, 211, 238), 3.0); // Cyan
        }

        if (m_point.windWaveHeightM > 0.05) {
            double rad = DegToScreenRad(m_point.windWaveDirFrom);
            DrawArrow(gc.get(),
                      cx + (rOuter - 4.0) * std::cos(rad), cy + (rOuter - 4.0) * std::sin(rad),
                      cx + (rInner + 4.0) * std::cos(rad), cy + (rInner + 4.0) * std::sin(rad),
                      wxColour(251, 191, 36), 2.5); // Amber
        }

        if (m_point.swellHeightM > 0.05) {
            double rad = DegToScreenRad(m_point.swellDirFrom);
            DrawArrow(gc.get(),
                      cx + (rOuter - 2.0) * std::cos(rad), cy + (rOuter - 2.0) * std::sin(rad),
                      cx + (rInner + 2.0) * std::cos(rad), cy + (rInner + 2.0) * std::sin(rad),
                      wxColour(96, 165, 250), 2.5); // Blue
        }

        if (m_point.currentSpeedKn > 0.02) {
            double rad = DegToScreenRad(m_point.currentDirTo);
            DrawArrow(gc.get(),
                      cx + rInner * std::cos(rad), cy + rInner * std::sin(rad),
                      cx + (rOuter - 6.0) * std::cos(rad), cy + (rOuter - 6.0) * std::sin(rad),
                      wxColour(52, 211, 153), 2.5); // Emerald
        }
    }

    // 2-row inline legend with live readings
    wxFont legFont(8, wxFONTFAMILY_SWISS, wxFONTSTYLE_NORMAL, wxFONTWEIGHT_NORMAL);
    double row1Y = h - 36.0;
    double row2Y = h - 18.0;
    double col1X = 10.0;
    double col2X = w * 0.52;

    wxString windTxt  = m_hasData
        ? wxString::Format("■ Wind %.0fkn (G%.0f) %03.0f° %.0fhPa", m_point.windSpeedKn, m_point.windGustKn, m_point.windDirFrom, m_point.pressureHpa)
        : "■ Wind --";
    wxString waveTxt  = m_hasData
        ? wxString::Format("■ Wave %.1fm %03.0f° %.0fs", m_point.windWaveHeightM, m_point.windWaveDirFrom, m_point.windWavePeriodS)
        : "■ Wave --";
    wxString swellTxt = m_hasData
        ? wxString::Format("■ Swell %.1fm %03.0f° %.0fs", m_point.swellHeightM, m_point.swellDirFrom, m_point.swellPeriodS)
        : "■ Swell --";
    wxString currTxt  = m_hasData
        ? wxString::Format("■ Curr %.2fkn -> %03.0f°", m_point.currentSpeedKn, m_point.currentDirTo)
        : "■ Curr --";

    gc->SetFont(legFont, wxColour(34, 211, 238));
    gc->DrawText(windTxt, col1X, row1Y);

    gc->SetFont(legFont, wxColour(251, 191, 36));
    gc->DrawText(waveTxt, col2X, row1Y);

    gc->SetFont(legFont, wxColour(96, 165, 250));
    gc->DrawText(swellTxt, col1X, row2Y);

    gc->SetFont(legFont, wxColour(52, 211, 153));
    gc->DrawText(currTxt, col2X, row2Y);
}