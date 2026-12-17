#pragma once
#include "sensorwatch/ui/renderer.h"
#include "sensorwatch/ui/widgets.h"
#include "sensorwatch/monitoring/history.h"
#include <vector>

namespace sensorwatch::ui
{
	struct ChartOptions
	{
		double warn = 0.0; // <= 0 means no threshold
		double crit = 0.0;
		double windowSec = 0.0; // visible time span ending at "now"; 0 = fit all data
		float mouseX = -1.0f; // for the hover crosshair / tooltip
		float mouseY = -1.0f;
	};

	void drawTemperatureChart(Renderer& r, const Rect& rect, const std::vector<HistorySample>& samples, const Theme& theme, const ChartOptions& opt);
	std::string formatRelativeTime(double secondsAgo);
}
