#include "CompassPanel.h"
#include <wx/dcbuffer.h>
#include <algorithm>
#include <cmath>

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kDegToRad = kPi / 180.0;

const wxColour kBgDark(15, 23, 42);
const wxColour kRingCol(71, 85, 105);
const wxColour kTickCol(148, 163, 184);
const wxColour kShipCol(248, 250, 252);
const wxColour kWindCol(56, 189, 248);     // Sky blue
const wxColour kSwellCol(251, 191, 36);    // Amber
const wxColour kCurrCol(52, 211, 153);     // Emerald
const wxColour kPressCol(192, 132, 252);    // Soft violet
const wxColour kTextLight(226, 232, 240);
const wxColour kTextMuted(148, 163, 184);
} // namespace

CompassPanel::CompassPanel(wxWindow* parent)
    : wxPanel(parent, wxID_ANY, wxDefaultPosition, wxSize(220, 220)) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetBackgroundColour(kBgDark);
    Bind(wxEVT_PAINT, &CompassPanel::OnPaint, this);
    Bind(wxEVT_SIZE, &CompassPanel::OnSize, this);
}

void CompassPanel::SetShipHeading(double headingDeg) {
    m_shipHeadingDeg = std::fmod(headingDeg, 360.0);
    if (m_shipHeadingDeg < 0.0) m_shipHeadingDeg += 360.0;
    Refresh(false);
}

void CompassPanel::SetWeatherPoint(const WeatherPoint& pt, bool valid) {
    m_weather = pt;
    m_hasWeather = valid;
    Refresh(false);
}

void CompassPanel::OnSize(wxSizeEvent& event) {
    Refresh(false);
    event.Skip();
}

void CompassPanel::DrawVectorArrow(wxDC& dc, int cx, int cy, double radius,
                                   double dirDeg, const wxColour& col,
                                   int width, bool pointsToCenter) {
    double rad = dirDeg * kDegToRad;
    double ux = std::sin(rad);
    double uy = -std::cos(rad);

    int xOuter = cx + static_cast<int>(std::round(ux * radius));
    int yOuter = cy + static_cast<int>(std::round(uy * radius));
    int xInner = cx + static_cast<int>(std::round(ux * (radius * 0.30)));
    int yInner = cy + static_cast<int>(std::round(uy * (radius * 0.30)));

    int sx = pointsToCenter ? xOuter : xInner;
    int sy = pointsToCenter ? yOuter : yInner;
    int ex = pointsToCenter ? xInner : xOuter;
    int ey = pointsToCenter ? yInner : yOuter;

    dc.SetPen(wxPen(col, width));
    dc.DrawLine(sx, sy, ex, ey);

    double dx = static_cast<double>(ex - sx);
    double dy = static_cast<double>(ey - sy);
    double len = std::hypot(dx, dy);
    if (len < 1.0) return;
    dx /= len;
    dy /= len;
    double px = -dy;
    double py = dx;

    int headLen = std::max(6, static_cast<int>(radius * 0.12));
    int headW = std::max(4, static_cast<int>(radius * 0.07));
    wxPoint pts[3] = {
        wxPoint(ex, ey),
        wxPoint(ex - static_cast<int>(dx * headLen - px * headW),
                ey - static_cast<int>(dy * headLen - py * headW)),
        wxPoint(ex - static_cast<int>(dx * headLen + px * headW),
                ey - static_cast<int>(dy * headLen + py * headW))
    };
    dc.SetBrush(wxBrush(col));
    dc.DrawPolygon(3, pts);
}

void CompassPanel::OnPaint(wxPaintEvent& event) {
    wxAutoBufferedPaintDC dc(this);
    wxSize sz = GetClientSize();
    int w = sz.GetWidth();
    int h = sz.GetHeight();

    dc.SetBackground(wxBrush(kBgDark));
    dc.Clear();

    bool compact = (w < 260 || h < 240);
    int topPad = compact ? 30 : 20;
    int bottomPad = compact ? 30 : 34;

    int cx = w / 2;
    int cy = topPad + (h - topPad - bottomPad) / 2;
    int minDim = std::min(w - 16, h - topPad - bottomPad);
    int radius = std::max(22, minDim / 2 - 4);

    // Outer compass ring
    dc.SetPen(wxPen(kRingCol, 2));
    dc.SetBrush(*wxTRANSPARENT_BRUSH);
    dc.DrawCircle(cx, cy, radius);

    // Degree ticks
    for (int deg = 0; deg < 360; deg += 30) {
        double rad = deg * kDegToRad;
        double ux = std::sin(rad);
        double uy = -std::cos(rad);
        int r1 = radius - ((deg % 90 == 0) ? 7 : 4);
        dc.SetPen(wxPen(kTickCol, (deg % 90 == 0) ? 2 : 1));
        dc.DrawLine(cx + static_cast<int>(ux * r1), cy + static_cast<int>(uy * r1),
                    cx + static_cast<int>(ux * radius), cy + static_cast<int>(uy * radius));
    }

    // Cardinal labels (hidden if very small)
    if (radius >= 36) {
        dc.SetFont(wxFontInfo(compact ? 7 : 8).Bold());
        dc.SetTextForeground(kTextMuted);
        dc.DrawText("N", cx - 4, cy - radius - (compact ? 11 : 14));
        dc.DrawText("S", cx - 4, cy + radius + 2);
        dc.DrawText("E", cx + radius + 3, cy - 6);
        dc.DrawText("W", cx - radius - (compact ? 11 : 13), cy - 6);
    }

    // Distinct expedition-vessel hull silhouette (pointed bow, parallel midbody, squared stern + centerline)
    double hRad = m_shipHeadingDeg * kDegToRad;
    double hx = std::sin(hRad);
    double hy = -std::cos(hRad);
    double px = -hy;
    double py = hx;

    auto toPt = [&](double along, double across) {
        return wxPoint(
            cx + static_cast<int>(std::round(hx * along + px * across)),
            cy + static_cast<int>(std::round(hy * along + py * across))
        );
    };

    double len = std::max(16.0, radius * 0.56);
    double beam = std::max(7.0, radius * 0.22);

    wxPoint hull[7] = {
        toPt( len * 0.52,  0.0),          // Bow tip
        toPt( len * 0.16,  beam * 0.44),  // Stbd bow shoulder
        toPt(-len * 0.22,  beam * 0.50),  // Stbd midbody/beam
        toPt(-len * 0.48,  beam * 0.36),  // Stbd stern quarter
        toPt(-len * 0.48, -beam * 0.36),  // Port stern quarter
        toPt(-len * 0.22, -beam * 0.50),  // Port midbody/beam
        toPt( len * 0.16, -beam * 0.44)   // Port bow shoulder
    };

    dc.SetPen(wxPen(kShipCol, 1));
    dc.SetBrush(wxBrush(kShipCol));
    dc.DrawPolygon(7, hull);

    // Centerline keel/heading line through the hull
    dc.SetPen(wxPen(kBgDark, 1));
    dc.DrawLine(toPt(-len * 0.42, 0.0), toPt(len * 0.45, 0.0));

    if (!m_hasWeather) {
        dc.SetFont(wxFontInfo(8).Bold());
        dc.SetTextForeground(kShipCol);
        dc.DrawText(wxString::Format("HDG %03.0f°", m_shipHeadingDeg), 6, 3);
        dc.SetFont(wxFontInfo(8));
        dc.SetTextForeground(kTextMuted);
        dc.DrawText("No forecast", 6, h - 16);
        return;
    }

    // Environmental vectors
    DrawVectorArrow(dc, cx, cy, radius * 0.92, m_weather.windDirFrom, kWindCol, 2, true);
    if (m_weather.swellHeightM > 0.05) {
        DrawVectorArrow(dc, cx, cy, radius * 0.78, m_weather.swellDirFrom, kSwellCol, 2, true);
    }
    if (m_weather.currentSpeedKn > 0.05) {
        DrawVectorArrow(dc, cx, cy, radius * 0.65, m_weather.currentDirTo, kCurrCol, 2, false);
    }

    // Four clean readouts:
    // Compact mode: 2 neat figures on top row, 2 neat figures on bottom row (no overlap)
    // Full mode: 4 clear figures without crowding
    dc.SetFont(wxFontInfo(compact ? 8 : 8).Bold());

    wxString f1 = wxString::Format("W %.0fkt %03.0f°", m_weather.windSpeedKn, m_weather.windDirFrom);
    wxString f2 = wxString::Format("S %.1fm @%.0fs", m_weather.swellHeightM, m_weather.swellPeriodS);
    wxString f3 = wxString::Format("Wv %.1fm", m_weather.waveHeightM);
    wxString f4 = wxString::Format("C %.1fkt", m_weather.currentSpeedKn);

    if (compact) {
        // Top row: Wind (left) & Swell (right)
        dc.SetTextForeground(kWindCol);
        dc.DrawText(f1, 6, 3);

        wxSize s2 = dc.GetTextExtent(f2);
        dc.SetTextForeground(kSwellCol);
        dc.DrawText(f2, std::max(w / 2 + 2, w - s2.GetWidth() - 6), 3);

        // Bottom row: Wave (left) & Current (right)
        dc.SetTextForeground(kPressCol);
        dc.DrawText(f3, 6, h - 15);

        wxSize s4 = dc.GetTextExtent(f4);
        dc.SetTextForeground(kCurrCol);
        dc.DrawText(f4, std::max(w / 2 + 2, w - s4.GetWidth() - 6), h - 15);
    } else {
        dc.SetTextForeground(kShipCol);
        dc.DrawText(wxString::Format("HDG %03.0f°", m_shipHeadingDeg), 6, 3);

        dc.SetTextForeground(kWindCol);
        dc.DrawText(wxString::Format("Wind: %.0f kt (G %.0f) %03.0f°",
                                     m_weather.windSpeedKn, m_weather.windGustKn, m_weather.windDirFrom),
                    6, h - 32);

        dc.SetTextForeground(kSwellCol);
        dc.DrawText(wxString::Format("Wave: %.1fm | Swell: %.1fm @ %.0fs | Cur: %.1fkt",
                                     m_weather.waveHeightM, m_weather.swellHeightM,
                                     m_weather.swellPeriodS, m_weather.currentSpeedKn),
                    6, h - 17);
    }
}
