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
		Color bg = active ? t.accent : (hovered ? t.panelAlt : t.panel);
		SDL_FRect fr{rect.x, rect.y, rect.w, rect.h};
		r.fillRect(fr, bg);
		r.drawRect(fr, active ? t.accent : t.border);
		constexpr float kButtonTextSize = 13.0f;
		float tw = r.textWidth(label, kButtonTextSize);
		float tx = rect.x + (rect.w - tw) / 2.0f;
		float ty = rect.y + (rect.h - r.textHeight(kButtonTextSize)) / 2.0f;
		r.drawText(label, tx, ty, t.text, kButtonTextSize);
	}
}
