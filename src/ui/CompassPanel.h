#pragma once

#include <wx/wx.h>
#include "weather_client/WeatherTypes.h"

class CompassPanel : public wxPanel {
public:
    explicit CompassPanel(wxWindow* parent);

    void SetWeatherPoint(const WeatherPoint& pt, bool hasData);
    void SetShipHeading(double headingDeg);

private:
    void OnPaint(wxPaintEvent& event);

    WeatherPoint m_point;
    bool m_hasData = false;
    double m_headingDeg = 0.0;
};