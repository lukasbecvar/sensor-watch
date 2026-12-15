#pragma once
#include "sensorwatch/ui/renderer.h"
#include "sensorwatch/ui/widgets.h"
#include "sensorwatch/monitoring/history.h"
#include <vector>

namespace sensorwatch::ui
{
	void drawTemperatureChart(Renderer& r, const Rect& rect, const std::vector<HistorySample>& samples, const Theme& theme, double warn, double crit, const std::string& label);
}
