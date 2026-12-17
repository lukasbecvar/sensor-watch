#pragma once
#include <SDL3/SDL.h>
#include <string>
#include <cstdint>
#include <vector>

namespace sensorwatch::ui
{
	struct Color
	{
		uint8_t r=255, g=255, b=255, a=255;
	};

	inline Color withAlpha(Color c, uint8_t a)
	{
		c.a = a;
		return c;
	}

	inline Color mix(const Color& a, const Color& b, float t)
	{
		auto lerp = [t](uint8_t x, uint8_t y) { return static_cast<uint8_t>(static_cast<float>(x) + (static_cast<float>(y) - static_cast<float>(x)) * t + 0.5f); };
		return Color{lerp(a.r, b.r), lerp(a.g, b.g), lerp(a.b, b.b), lerp(a.a, b.a)};
	}

	class Renderer
	{
		public:
			explicit Renderer(SDL_Renderer* r);
			void setDrawColor(const Color& c);
			void clear(const Color& c);
			void present();
			void fillRect(const SDL_FRect& r, const Color& c);
			void drawRect(const SDL_FRect& r, const Color& c);
			void drawLine(float x1,float y1,float x2,float y2,const Color& c);
			void fillRoundRect(const SDL_FRect& r, float radius, const Color& c);
			void strokeRoundRect(const SDL_FRect& r, float radius, const Color& c, float thickness = 1.0f);
			void fillRoundRectGradient(const SDL_FRect& r, float radius, const Color& top, const Color& bottom);
			void fillCircle(float cx, float cy, float radius, const Color& c);
			void drawLineAA(float x1, float y1, float x2, float y2, const Color& c, float thickness = 1.5f);
			void drawPolyline(const std::vector<SDL_FPoint>& points, const std::vector<Color>& colors, const Color& c, float thickness = 2.0f);
			void fillAreaGradient(const std::vector<SDL_FPoint>& points, float baselineY, const Color& top, const Color& bottom);
			void drawText(const std::string& text, float x, float y, const Color& c, float sizePx = 13.0f);
			float textWidth(const std::string& text, float sizePx = 13.0f) const;
			float textHeight(float sizePx = 13.0f) const;
			float textAscent(float sizePx = 13.0f) const;
			SDL_Renderer* raw() const { return r_; }

		private:
			SDL_Renderer* r_ = nullptr;
	};
}
