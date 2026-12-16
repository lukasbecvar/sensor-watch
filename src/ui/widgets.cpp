#include "sensorwatch/ui/widgets.h"

namespace sensorwatch::ui
{
	bool pointInRect(float px, float py, const Rect& r)
	{
		return px >= r.x && px <= r.x + r.w && py >= r.y && py <= r.y + r.h;
	}

	void drawPanel(Renderer& r, const Rect& rect, const Theme& t, bool highlight)
	{
		SDL_FRect fr{rect.x, rect.y, rect.w, rect.h};
		r.fillRect(fr, highlight ? t.panelAlt : t.panel);
		r.drawRect(fr, t.border);
	}

	void drawButton(Renderer& r, const Rect& rect, const std::string& label, const Theme& t, bool hovered, bool active)
	{
		Color bg = active ? t.accent : (hovered ? t.panelAlt : Color{42, 47, 58, 255});
		SDL_FRect fr{rect.x, rect.y, rect.w, rect.h};
		r.fillRect(fr, bg);
		constexpr float kButtonTextSize = 15.0f;
		const float tw = r.textWidth(label, kButtonTextSize);
		const float tx = rect.x + (rect.w - tw) / 2.0f;
		const float ty = rect.y + (rect.h - r.textHeight(kButtonTextSize)) / 2.0f;
		const Color textColor = active ? Color{255, 255, 255, 255} : (hovered ? t.text : Color{228, 233, 240, 255});
		r.drawText(label, tx, ty, textColor, kButtonTextSize);
	}
}
