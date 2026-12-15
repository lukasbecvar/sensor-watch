#pragma once
#include <SDL3/SDL.h>
#include <string>
#include <cstdint>

namespace sensorwatch::ui
{
	struct Color
	{
		uint8_t r=255, g=255, b=255, a=255;
	};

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
			void drawText(const std::string& text, float x, float y, const Color& c, float sizePx = 13.0f);
			float textWidth(const std::string& text, float sizePx = 13.0f) const;
			float textHeight(float sizePx = 13.0f) const;
			SDL_Renderer* raw() const { return r_; }

		private:
			SDL_Renderer* r_ = nullptr;
	};
}
