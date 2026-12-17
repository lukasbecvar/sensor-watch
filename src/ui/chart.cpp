#include "sensorwatch/ui/chart.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace sensorwatch::ui
{
	namespace
	{
		double niceStep(double range, int targetTicks)
		{
			const double raw = range / std::max(1, targetTicks);
			const double steps[] = {1, 2, 2.5, 5, 10, 20, 25, 50, 100};
			for (double s : steps)
			{
				if (s >= raw)
				{
					return s;
				}
			}
			return 100.0;
		}

		void drawDashedH(Renderer& r, float x0, float x1, float y, const Color& c)
		{
			for (float x = x0; x < x1; x += 9.0f)
			{
				r.drawLineAA(x, y, std::min(x + 5.0f, x1), y, c, 1.2f);
			}
		}

		struct Point
		{
			float x;
			float y;
			double v;
			double ago;
		};
	}

	std::string formatRelativeTime(double secondsAgo)
	{
		char buf[48];
		const long s = static_cast<long>(std::llround(std::max(0.0, secondsAgo)));
		if (s < 1)
		{
			return "now";
		}
		if (s < 60)
		{
			std::snprintf(buf, sizeof(buf), "-%lds", s);
		}
		else if (s < 3600)
		{
			const long m = s / 60;
			if (m < 10 && s % 60 != 0)
			{
				std::snprintf(buf, sizeof(buf), "-%ldm %02lds", m, s % 60);
			}
			else
			{
				std::snprintf(buf, sizeof(buf), "-%ldm", m);
			}
		}
		else if (s < 86400)
		{
			std::snprintf(buf, sizeof(buf), "-%ldh %02ldm", s / 3600, (s % 3600) / 60);
		}
		else
		{
			std::snprintf(buf, sizeof(buf), "-%ldd %ldh", s / 86400, (s % 86400) / 3600);
		}
		return buf;
	}

	void drawTemperatureChart(Renderer& r, const Rect& rect, const std::vector<HistorySample>& samples, const Theme& theme, const ChartOptions& opt)
	{
		constexpr float padL = 36.0f;
		constexpr float padR = 8.0f;
		constexpr float padT = 8.0f;
		constexpr float padB = 22.0f;
		const SDL_FRect plot{rect.x + padL, rect.y + padT, rect.w - padL - padR, rect.h - padT - padB};
		if (plot.w < 20 || plot.h < 20)
		{
			return;
		}

		// value range: fit the data, pull in thresholds only when the data gets close
		double minV = 1e9, maxV = -1e9;
		for (const auto& s : samples)
		{
			minV = std::min(minV, s.valueC);
			maxV = std::max(maxV, s.valueC);
		}
		if (samples.empty())
		{
			minV = 30.0;
			maxV = 60.0;
		}
		const double dataMin = minV;
		const bool showWarn = opt.warn > 0 && maxV >= opt.warn - 15.0;
		const bool showCrit = opt.crit > 0 && maxV >= opt.crit - 10.0;
		if (showWarn)
		{
			maxV = std::max(maxV, opt.warn + 2.0);
		}
		if (showCrit)
		{
			maxV = std::max(maxV, opt.crit + 2.0);
		}
		const double pad = std::max(2.0, (maxV - minV) * 0.12);
		minV -= pad;
		maxV += pad;
		if (maxV - minV < 8.0)
		{
			const double mid = (maxV + minV) / 2.0;
			minV = mid - 4.0;
			maxV = mid + 4.0;
		}
		const double step = niceStep(maxV - minV, 4);
		minV = std::floor(minV / step) * step;
		maxV = std::ceil(maxV / step) * step;
		if (minV < 0 && dataMin >= 0)
		{
			minV = 0;
		}

		auto yFor = [&](double v) -> float
		{
			const double t = std::clamp((v - minV) / (maxV - minV), 0.0, 1.0);
			return static_cast<float>(plot.y + plot.h - t * plot.h);
		};

		// grid + y labels
		const Color gridColor = withAlpha(theme.border, 150);
		for (double v = minV; v <= maxV + 1e-6; v += step)
		{
			const float y = std::round(yFor(v)) + 0.5f;
			r.drawLine(plot.x, y, plot.x + plot.w, y, gridColor);
			char buf[32];
			std::snprintf(buf, sizeof(buf), std::fmod(step, 1.0) != 0.0 ? "%.1f\xC2\xB0" : "%.0f\xC2\xB0", v);
			const float tw = r.textWidth(buf, 11.0f);
			r.drawText(buf, plot.x - 8.0f - tw, y - r.textHeight(11.0f) / 2.0f, theme.textFaint, 11.0f);
		}

		// time range
		const auto now = std::chrono::steady_clock::now();
		double span = opt.windowSec;
		if (span <= 0.0)
		{
			span = samples.empty() ? 60.0 : std::chrono::duration<double>(now - samples.front().t).count();
		}
		span = std::max(span, 10.0);

		// x labels
		const int xTicks = 4;
		for (int i = 0; i <= xTicks; ++i)
		{
			const double frac = static_cast<double>(i) / xTicks;
			const float x = plot.x + static_cast<float>(frac) * plot.w;
			const std::string label = formatRelativeTime(span * (1.0 - frac));
			const float tw = r.textWidth(label, 11.0f);
			float tx = x - tw / 2.0f;
			if (i == 0)
			{
				tx = x;
			}
			else if (i == xTicks)
			{
				tx = x - tw;
			}
			r.drawText(label, tx, plot.y + plot.h + 6.0f, theme.textFaint, 11.0f);
			if (i > 0 && i < xTicks)
			{
				r.drawLine(std::round(x) + 0.5f, plot.y, std::round(x) + 0.5f, plot.y + plot.h, withAlpha(theme.border, 70));
			}
		}

		// thresholds
		if (showWarn)
		{
			drawDashedH(r, plot.x, plot.x + plot.w, yFor(opt.warn), withAlpha(theme.warn, 150));
		}
		if (showCrit)
		{
			drawDashedH(r, plot.x, plot.x + plot.w, yFor(opt.crit), withAlpha(theme.crit, 170));
		}

		if (samples.size() < 2)
		{
			const std::string msg = "Collecting data...";
			r.drawText(msg, plot.x + (plot.w - r.textWidth(msg, 13.0f)) / 2.0f, plot.y + plot.h / 2.0f - 8.0f, theme.textDim, 13.0f);
			return;
		}

		// project + decimate to ~1 point per 2px column
		std::vector<Point> pts;
		pts.reserve(std::min<size_t>(samples.size(), static_cast<size_t>(plot.w)));
		const float colW = 2.0f;
		int curCol = -1;
		double accV = 0.0, accAgo = 0.0;
		int accN = 0;
		auto flush = [&]()
		{
			if (accN == 0)
			{
				return;
			}
			const double v = accV / accN;
			const double ago = accAgo / accN;
			const float x = plot.x + static_cast<float>((1.0 - ago / span) * plot.w);
			pts.push_back(Point{x, yFor(v), v, ago});
			accV = accAgo = 0.0;
			accN = 0;
		};
		for (const auto& s : samples)
		{
			const double ago = std::chrono::duration<double>(now - s.t).count();
			if (ago > span)
			{
				continue;
			}
			const float x = plot.x + static_cast<float>((1.0 - ago / span) * plot.w);
			const int col = static_cast<int>((x - plot.x) / colW);
			if (col != curCol)
			{
				flush();
				curCol = col;
			}
			accV += s.valueC;
			accAgo += ago;
			++accN;
		}
		flush();
		if (pts.size() < 2)
		{
			return;
		}

		std::vector<SDL_FPoint> line;
		std::vector<Color> colors;
		line.reserve(pts.size());
		colors.reserve(pts.size());
		auto colorFor = [&](double v) -> Color
		{
			if (opt.crit > 0 && v >= opt.crit)
			{
				return theme.crit;
			}
			if (opt.warn > 0 && v >= opt.warn)
			{
				return theme.warn;
			}
			return theme.accent;
		};
		for (const auto& p : pts)
		{
			line.push_back(SDL_FPoint{p.x, p.y});
			colors.push_back(colorFor(p.v));
		}

		SDL_Rect prevClip{};
		const bool hadClip = SDL_GetRenderClipRect(r.raw(), &prevClip) && prevClip.w > 0 && prevClip.h > 0;
		SDL_Rect clip{static_cast<int>(plot.x), static_cast<int>(plot.y) - 4, static_cast<int>(plot.w) + 4, static_cast<int>(plot.h) + 8};
		SDL_SetRenderClipRect(r.raw(), &clip);
		r.fillAreaGradient(line, plot.y + plot.h, withAlpha(theme.accent, 70), withAlpha(theme.accent, 0));
		r.drawPolyline(line, colors, theme.accent, 2.0f);

		// last value marker
		const Point& last = pts.back();
		const Color lc = colorFor(last.v);
		r.fillCircle(last.x, last.y, 7.0f, withAlpha(lc, 45));
		r.fillCircle(last.x, last.y, 3.5f, lc);
		SDL_SetRenderClipRect(r.raw(), hadClip ? &prevClip : nullptr);

		// hover crosshair + tooltip
		if (opt.mouseX >= plot.x && opt.mouseX <= plot.x + plot.w && opt.mouseY >= plot.y && opt.mouseY <= plot.y + plot.h)
		{
			const auto it = std::min_element(pts.begin(), pts.end(), [&](const Point& a, const Point& b)
			{
				return std::fabs(a.x - opt.mouseX) < std::fabs(b.x - opt.mouseX);
			});
			const Point& p = *it;
			r.drawLine(std::round(p.x) + 0.5f, plot.y, std::round(p.x) + 0.5f, plot.y + plot.h, withAlpha(theme.text, 60));
			const Color pc = colorFor(p.v);
			r.fillCircle(p.x, p.y, 5.5f, theme.panel);
			r.fillCircle(p.x, p.y, 4.0f, pc);

			char vbuf[32];
			std::snprintf(vbuf, sizeof(vbuf), "%.1f \xC2\xB0""C", p.v);
			const std::string tbuf = formatRelativeTime(p.ago);
			const float w = std::max(r.textWidth(vbuf, 13.0f), r.textWidth(tbuf, 11.0f)) + 20.0f;
			const float h = 42.0f;
			float tx = p.x + 12.0f;
			if (tx + w > plot.x + plot.w)
			{
				tx = p.x - 12.0f - w;
			}
			float ty = std::clamp(p.y - h - 10.0f, plot.y, plot.y + plot.h - h);
			const SDL_FRect box{tx, ty, w, h};
			r.fillRoundRect(SDL_FRect{tx, ty + 2.0f, w, h}, 8.0f, Color{0, 0, 0, 90});
			r.fillRoundRect(box, 8.0f, theme.panelAlt);
			r.strokeRoundRect(box, 8.0f, theme.border, 1.0f);
			r.drawText(vbuf, tx + 10.0f, ty + 6.0f, theme.text, 13.0f);
			r.drawText(tbuf, tx + 10.0f, ty + 24.0f, theme.textDim, 11.0f);
		}
	}
}
