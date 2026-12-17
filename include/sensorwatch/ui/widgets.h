#pragma once
#include "sensorwatch/ui/renderer.h"
#include <string>
#include <vector>
#include <functional>

namespace sensorwatch::ui
{
	struct Rect
	{
		float x=0, y=0, w=0, h=0;
	};

	inline SDL_FRect toFRect(const Rect& r)
	{
		return SDL_FRect{r.x, r.y, r.w, r.h};
	}

	struct Theme
	{
		Color bg{12, 14, 18, 255};
		Color chrome{16, 18, 23, 255}; // title bar + sidebar
		Color panel{21, 24, 31, 255}; // cards
		Color panelAlt{28, 32, 41, 255}; // hovered / selected card
		Color inset{15, 17, 22, 255}; // inputs, chart plot, tracks
		Color border{37, 42, 53, 255};
		Color borderSoft{29, 33, 42, 255};
		Color text{233, 236, 242, 255};
		Color textDim{142, 150, 166, 255};
		Color textFaint{94, 101, 116, 255};
		Color accent{99, 152, 255, 255};
		Color good{52, 211, 153, 255};
		Color warn{251, 191, 36, 255};
		Color crit{248, 113, 113, 255};
		Color muted{100, 108, 122, 255};
		float radius = 10.0f;
		float radiusSmall = 7.0f;
	};

	enum class ButtonKind
	{
		Secondary, // subtle filled
		Primary, // accent filled
		Ghost // transparent until hovered
	};

	bool pointInRect(float px, float py, const Rect& r);
	void drawPanel(Renderer& r, const Rect& rect, const Theme& t, bool highlight=false);
	void drawButton(Renderer& r, const Rect& rect, const std::string& label, const Theme& t, bool hovered=false, bool active=false);
	void drawButtonEx(Renderer& r, const Rect& rect, const std::string& label, const Theme& t, ButtonKind kind, bool hovered, float textSize = 13.0f);
	void drawTextCentered(Renderer& r, const Rect& rect, const std::string& text, const Color& c, float sizePx);
	Rect segmentRect(const Rect& rect, int count, int index);
	void drawSegmented(Renderer& r, const Rect& rect, const std::vector<std::string>& labels, int activeIndex, int hoverIndex, const Theme& t, float textSize = 12.0f);
	void drawToggle(Renderer& r, const Rect& rect, bool on, bool hovered, const Theme& t);
	void drawCheckbox(Renderer& r, const Rect& rect, bool checked, bool hovered, const Theme& t);
	float drawPill(Renderer& r, float x, float y, float h, const std::string& text, const Color& fg, const Color& bg, float textSize = 11.0f, bool dot = false);
	float pillWidth(const Renderer& r, const std::string& text, float h, float textSize = 11.0f, bool dot = false);
}
