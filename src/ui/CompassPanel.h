#pragma once

#include <wx/wx.h>
#include "weather_client/WeatherTypes.h"

class CompassPanel : public wxPanel {
public:
    explicit CompassPanel(wxWindow* parent);

    void SetShipHeading(double headingDeg);
    void SetWeatherPoint(const WeatherPoint& pt, bool valid);

private:
    void OnPaint(wxPaintEvent& event);
    void OnSize(wxSizeEvent& event);
    void DrawVectorArrow(wxDC& dc, int cx, int cy, double radius,
                         double dirDeg, const wxColour& col,
                         int width, bool pointsToCenter);

    double m_shipHeadingDeg = 0.0;
    WeatherPoint m_weather;
    bool m_hasWeather = false;
};
