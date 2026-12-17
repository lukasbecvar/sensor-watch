#include "sensorwatch/ui/widgets.h"
#include <algorithm>
#include <cmath>

namespace sensorwatch::ui
{
	bool pointInRect(float px, float py, const Rect& r)
	{
		return px >= r.x && px <= r.x + r.w && py >= r.y && py <= r.y + r.h;
	}

	void drawPanel(Renderer& r, const Rect& rect, const Theme& t, bool highlight)
	{
		const SDL_FRect fr = toFRect(rect);
		r.fillRoundRect(fr, t.radius, highlight ? t.panelAlt : t.panel);
		r.strokeRoundRect(fr, t.radius, highlight ? mix(t.border, t.accent, 0.35f) : t.borderSoft, 1.0f);
	}

	void drawTextCentered(Renderer& r, const Rect& rect, const std::string& text, const Color& c, float sizePx)
	{
		const float tw = r.textWidth(text, sizePx);
		const float tx = rect.x + (rect.w - tw) / 2.0f;
		const float ty = rect.y + (rect.h - r.textHeight(sizePx)) / 2.0f;
		r.drawText(text, tx, ty, c, sizePx);
	}

	void drawButtonEx(Renderer& r, const Rect& rect, const std::string& label, const Theme& t, ButtonKind kind, bool hovered, float textSize)
	{
		const SDL_FRect fr = toFRect(rect);
		Color text = t.text;
		switch (kind)
		{
			case ButtonKind::Primary:
			{
				const Color base = hovered ? mix(t.accent, Color{255, 255, 255, 255}, 0.12f) : t.accent;
				r.fillRoundRectGradient(fr, t.radiusSmall, mix(base, Color{255, 255, 255, 255}, 0.06f), base);
				text = Color{255, 255, 255, 255};
				break;
			}
			case ButtonKind::Secondary:
				r.fillRoundRect(fr, t.radiusSmall, hovered ? t.panelAlt : Color{25, 29, 37, 255});
				r.strokeRoundRect(fr, t.radiusSmall, hovered ? mix(t.border, t.text, 0.12f) : t.border, 1.0f);
				break;
			case ButtonKind::Ghost:
				if (hovered)
				{
					r.fillRoundRect(fr, t.radiusSmall, t.panelAlt);
				}
				text = hovered ? t.text : t.textDim;
				break;
		}
		drawTextCentered(r, rect, label, text, textSize);
	}

	void drawButton(Renderer& r, const Rect& rect, const std::string& label, const Theme& t, bool hovered, bool active)
	{
		drawButtonEx(r, rect, label, t, active ? ButtonKind::Primary : ButtonKind::Secondary, hovered, 13.0f);
	}

	Rect segmentRect(const Rect& rect, int count, int index)
	{
		const float pad = 3.0f;
		const float w = (rect.w - pad * 2.0f) / static_cast<float>(std::max(1, count));
		return Rect{rect.x + pad + w * static_cast<float>(index), rect.y + pad, w, rect.h - pad * 2.0f};
	}

	void drawSegmented(Renderer& r, const Rect& rect, const std::vector<std::string>& labels, int activeIndex, int hoverIndex, const Theme& t, float textSize)
	{
		const SDL_FRect fr = toFRect(rect);
		r.fillRoundRect(fr, t.radiusSmall + 1.0f, t.inset);
		r.strokeRoundRect(fr, t.radiusSmall + 1.0f, t.borderSoft, 1.0f);
		const int n = static_cast<int>(labels.size());
		for (int i = 0; i < n; ++i)
		{
			const Rect s = segmentRect(rect, n, i);
			const bool active = i == activeIndex;
			const bool hover = i == hoverIndex;
			if (active)
			{
				r.fillRoundRect(toFRect(s), t.radiusSmall - 1.0f, withAlpha(t.accent, 46));
				r.strokeRoundRect(toFRect(s), t.radiusSmall - 1.0f, withAlpha(t.accent, 120), 1.0f);
			}
			else if (hover)
			{
				r.fillRoundRect(toFRect(s), t.radiusSmall - 1.0f, t.panelAlt);
			}
			drawTextCentered(r, s, labels[static_cast<size_t>(i)], active ? t.text : (hover ? t.text : t.textDim), textSize);
		}
	}

	void drawToggle(Renderer& r, const Rect& rect, bool on, bool hovered, const Theme& t)
	{
		const SDL_FRect fr = toFRect(rect);
		const float rad = rect.h * 0.5f;
		Color track = on ? t.accent : Color{44, 50, 62, 255};
		if (hovered)
		{
			track = mix(track, Color{255, 255, 255, 255}, 0.08f);
		}
		r.fillRoundRect(fr, rad, track);
		const float knobR = rad - 3.0f;
		const float cx = on ? rect.x + rect.w - rad : rect.x + rad;
		r.fillCircle(cx, rect.y + rad + 0.5f, knobR + 0.5f, Color{0, 0, 0, 60});
		r.fillCircle(cx, rect.y + rad, knobR, Color{248, 250, 252, 255});
	}

	void drawCheckbox(Renderer& r, const Rect& rect, bool checked, bool hovered, const Theme& t)
	{
		const SDL_FRect fr = toFRect(rect);
		if (checked)
		{
			r.fillRoundRect(fr, 5.0f, hovered ? mix(t.accent, Color{255, 255, 255, 255}, 0.12f) : t.accent);
			const float s = rect.w;
			std::vector<SDL_FPoint> tick = {
				SDL_FPoint{rect.x + s * 0.26f, rect.y + s * 0.52f},
				SDL_FPoint{rect.x + s * 0.43f, rect.y + s * 0.68f},
				SDL_FPoint{rect.x + s * 0.74f, rect.y + s * 0.34f},
			};
			r.drawPolyline(tick, {}, Color{255, 255, 255, 255}, 1.8f);
		}
		else
		{
			r.fillRoundRect(fr, 5.0f, t.inset);
			r.strokeRoundRect(fr, 5.0f, hovered ? mix(t.border, t.text, 0.25f) : t.border, 1.2f);
		}
	}

	float pillWidth(const Renderer& r, const std::string& text, float h, float textSize, bool dot)
	{
		const float padX = h * 0.5f;
		return padX * 2.0f + r.textWidth(text, textSize) + (dot ? 12.0f : 0.0f);
	}

	float drawPill(Renderer& r, float x, float y, float h, const std::string& text, const Color& fg, const Color& bg, float textSize, bool dot)
	{
		const float w = pillWidth(r, text, h, textSize, dot);
		r.fillRoundRect(SDL_FRect{x, y, w, h}, h * 0.5f, bg);
		float tx = x + h * 0.5f;
		if (dot)
		{
			r.fillCircle(tx + 3.0f, y + h * 0.5f, 3.0f, fg);
			tx += 12.0f;
		}
		r.drawText(text, tx, y + (h - r.textHeight(textSize)) / 2.0f, fg, textSize);
		return w;
	}
}
