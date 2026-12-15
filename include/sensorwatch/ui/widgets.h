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

	struct Theme
	{
		Color bg{18, 20, 24, 255};
		Color panel{28, 31, 38, 255};
		Color panelAlt{34, 38, 46, 255};
		Color border{55, 60, 72, 255};
		Color text{230, 233, 238, 255};
		Color textDim{160, 166, 178, 255};
		Color accent{90, 160, 255, 255};
		Color good{80, 200, 120, 255};
		Color warn{240, 180, 70, 255};
		Color crit{240, 90, 90, 255};
		Color muted{100, 105, 115, 255};
	};

	bool pointInRect(float px, float py, const Rect& r);
	void drawPanel(Renderer& r, const Rect& rect, const Theme& t, bool highlight=false);
	void drawButton(Renderer& r, const Rect& rect, const std::string& label, const Theme& t, bool hovered=false, bool active=false);
}
