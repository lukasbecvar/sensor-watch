#include "sensorwatch/ui/chart.h"
#include <algorithm>
#include <cstdio>
#include <cmath>

namespace sensorwatch::ui
{
	void drawTemperatureChart(Renderer& r, const Rect& rect, const std::vector<HistorySample>& samples, const Theme& theme, double warn, double crit, const std::string& label)
	{
		drawPanel(r, rect, theme);
		r.drawText(label, rect.x + 8, rect.y + 6, theme.text, 12.0f);
		const float padL = 40.0f;
		const float padR = 10.0f;
		const float padT = 24.0f;
		const float padB = 18.0f;
		SDL_FRect plot{rect.x + padL, rect.y + padT, rect.w - padL - padR, rect.h - padT - padB};
		if (plot.w < 10 || plot.h < 10)
		{
			return;
		}

		// background
		r.fillRect(plot, Color{20, 22, 28, 255});
		r.drawRect(plot, theme.border);

		// determine range
		double minV = 1000.0, maxV = -1000.0;
		for (auto& s : samples)
		{
			minV = std::min(minV, s.valueC); maxV = std::max(maxV, s.valueC);
		}
		if (samples.empty())
		{
			minV = 20; maxV = 100;
		}
		if (warn > 0)
		{
			minV = std::min(minV, warn - 10); maxV = std::max(maxV, warn + 10);
		}
		if (crit > 0)
		{
			maxV = std::max(maxV, crit + 10);
		}
		if (maxV - minV < 10.0)
		{
			maxV = minV + 10.0;
		}
		minV = std::floor(minV / 5.0) * 5.0;
		maxV = std::ceil(maxV / 5.0) * 5.0;
		if (minV < 0)
		{
			minV = 0;
		}

		auto yFor = [&](double v) -> float
		{
			double t = (v - minV) / (maxV - minV);
			if (t < 0)
			{
				t = 0;
			}
			if (t > 1)
			{
				t = 1;
			}
			return static_cast<float>(plot.y + plot.h - t * plot.h);
		};

		// grid and labels
		int steps = 5;
		for (int i = 0; i <= steps; ++i)
		{
			double v = minV + (maxV - minV) * i / steps;
			float y = yFor(v);
			r.drawLine(plot.x, y, plot.x + plot.w, y, Color{45, 50, 60, 255});
			char buf[32];
			std::snprintf(buf, sizeof(buf), "%3.0f", v);
			r.drawText(buf, rect.x + 4, y - 4, theme.textDim, 11.0f);
		}

		// threshold lines
		if (warn > 0)
		{
			float y = yFor(warn);
			r.drawLine(plot.x, y, plot.x + plot.w, y, theme.warn);
		}
		if (crit > 0)
		{
			float y = yFor(crit);
			r.drawLine(plot.x, y, plot.x + plot.w, y, theme.crit);
		}
		if (samples.size() < 2)
		{
			r.drawText("Collecting data...", plot.x + 10, plot.y + plot.h / 2 - 4, theme.textDim, 12.0f);
			return;
		}

		// determine x range from timestamps
		auto t0 = samples.front().t;
		auto t1 = samples.back().t;
		double span = std::chrono::duration<double>(t1 - t0).count();
		if (span < 1.0)
		{
			span = 1.0;
		}

		// polyline
		for (size_t i = 1; i < samples.size(); ++i)
		{
			double x0t = std::chrono::duration<double>(samples[i-1].t - t0).count() / span;
			double x1t = std::chrono::duration<double>(samples[i].t - t0).count() / span;
			float x0 = static_cast<float>(plot.x + x0t * plot.w);
			float x1 = static_cast<float>(plot.x + x1t * plot.w);
			float y0 = yFor(samples[i-1].valueC);
			float y1 = yFor(samples[i].valueC);
			// color by value
			Color c = theme.accent;
			double v = samples[i].valueC;
			if (crit > 0 && v >= crit)
			{
				c = theme.crit;
			}
			else if (warn > 0 && v >= warn)
			{
				c = theme.warn;
			}
			else
			{
				c = theme.good;
			}
			r.drawLine(x0, y0, x1, y1, c);
			
			// make slightly thicker
			r.drawLine(x0, y0+1, x1, y1+1, c);
		}

		// current value
		char buf[64];
		std::snprintf(buf, sizeof(buf), "Current: %.1f C", samples.back().valueC);
		r.drawText(buf, plot.x + 6, rect.y + rect.h - 16, theme.text, 11.0f);
	}
}
