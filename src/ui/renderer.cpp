#include "sensorwatch/ui/renderer.h"
#include "sensorwatch/ui/font.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace sensorwatch::ui
{
	namespace
	{
		uint32_t decodeUtf8(const std::string &text, std::size_t i, std::size_t *consumed)
		{
			const unsigned char c = static_cast<unsigned char>(text[i]);
			if (c < 0x80)
			{
				*consumed = 1;
				return c;
			}
			if ((c & 0xE0) == 0xC0 && i + 1 < text.size()
				&& (static_cast<unsigned char>(text[i + 1]) & 0xC0) == 0x80)
			{
				*consumed = 2;
				return ((c & 0x1F) << 6) | (static_cast<unsigned char>(text[i + 1]) & 0x3F);
			}
			if ((c & 0xF0) == 0xE0 && i + 2 < text.size()
				&& (static_cast<unsigned char>(text[i + 1]) & 0xC0) == 0x80
				&& (static_cast<unsigned char>(text[i + 2]) & 0xC0) == 0x80)
			{
				*consumed = 3;
				return ((c & 0x0F) << 12) | ((static_cast<unsigned char>(text[i + 1]) & 0x3F) << 6) | (static_cast<unsigned char>(text[i + 2]) & 0x3F);
			}
			if ((c & 0xF8) == 0xF0 && i + 3 < text.size()
				&& (static_cast<unsigned char>(text[i + 1]) & 0xC0) == 0x80
				&& (static_cast<unsigned char>(text[i + 2]) & 0xC0) == 0x80
				&& (static_cast<unsigned char>(text[i + 3]) & 0xC0) == 0x80)
			{
				*consumed = 4;
				return ((c & 0x07) << 18) | ((static_cast<unsigned char>(text[i + 1]) & 0x3F) << 12) | ((static_cast<unsigned char>(text[i + 2]) & 0x3F) << 6) | (static_cast<unsigned char>(text[i + 3]) & 0x3F);
			}
			*consumed = 1;
			return c;
		}

		std::size_t glyphIndex(uint32_t cp, std::size_t glyphCount)
		{
			if (glyphCount == 0)
			{
				return 0;
			}
			if (cp >= 32 && cp < 127)
			{
				const std::size_t idx = static_cast<std::size_t>(cp - 32);
				if (idx < glyphCount)
				{
					return idx;
				}
			}
			if (cp == 0x00B0 && glyphCount > 95)
			{
				return 95;
			}
			const std::size_t fallback = static_cast<std::size_t>('?' - 32);
			return fallback < glyphCount ? fallback : 0;
		}

		SDL_Texture *atlasTexture(SDL_Renderer *renderer, const fontdata::Font &font)
		{
			if (!renderer || font.atlasWidth == 0 || font.atlasHeight == 0 || !font.alpha)
			{
				return nullptr;
			}
			static std::map<std::pair<SDL_Renderer *, const fontdata::Font *>, SDL_Texture *> cache;
			const auto key = std::make_pair(renderer, &font);
			const auto it = cache.find(key);
			if (it != cache.end())
			{
				return it->second;
			}
			const std::size_t pixelCount = static_cast<std::size_t>(font.atlasWidth) * font.atlasHeight;
			std::vector<uint8_t> pixels(pixelCount * 4);
			for (std::size_t i = 0; i < pixelCount; ++i)
			{
				pixels[i * 4 + 0] = 255;
				pixels[i * 4 + 1] = 255;
				pixels[i * 4 + 2] = 255;
				pixels[i * 4 + 3] = font.alpha[i];
			}
			SDL_Texture *texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, font.atlasWidth, font.atlasHeight);
			if (!texture)
			{
				return nullptr;
			}
			SDL_UpdateTexture(texture, nullptr, pixels.data(), static_cast<int>(font.atlasWidth * 4));
			SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
			SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
			cache.emplace(key, texture);
			return texture;
		}
	}

	Renderer::Renderer(SDL_Renderer *r) : r_(r) {}

	void Renderer::setDrawColor(const Color &c)
	{
		SDL_SetRenderDrawColor(r_, c.r, c.g, c.b, c.a);
	}

	void Renderer::clear(const Color &c)
	{
		setDrawColor(c);
		SDL_RenderClear(r_);
	}

	void Renderer::present()
	{
		SDL_RenderPresent(r_);
	}

	void Renderer::fillRect(const SDL_FRect &rect, const Color &c)
	{
		setDrawColor(c);
		SDL_RenderFillRect(r_, &rect);
	}

	void Renderer::drawRect(const SDL_FRect &rect, const Color &c)
	{
		setDrawColor(c);
		SDL_RenderRect(r_, &rect);
	}

	void Renderer::drawLine(float x1, float y1, float x2, float y2, const Color &c)
	{
		setDrawColor(c);
		SDL_RenderLine(r_, x1, y1, x2, y2);
	}

	void Renderer::drawText(const std::string &text, float x, float y, const Color &c, float sizePx)
	{
		if (!r_ || text.empty())
		{
			return;
		}
		const fontdata::Font &font = FontCatalog::instance().font(sizePx);
		if (!font.glyphs || font.glyphCount == 0 || font.atlasWidth == 0)
		{
			return;
		}
		SDL_Texture *atlas = atlasTexture(r_, font);
		if (!atlas)
		{
			return;
		}
		SDL_SetTextureColorMod(atlas, c.r, c.g, c.b);
		SDL_SetTextureAlphaMod(atlas, c.a);
		const float startX = std::round(x);
		float penX = startX;
		float penY = std::round(y);
		for (std::size_t i = 0; i < text.size();)
		{
			std::size_t consumed = 1;
			const uint32_t cp = decodeUtf8(text, i, &consumed);
			i += consumed;
			if (cp == '\n')
			{
				penX = startX;
				penY += static_cast<float>(font.height);
				continue;
			}
			const auto &g = font.glyphs[glyphIndex(cp, font.glyphCount)];
			const float glyphX = penX + static_cast<float>(g.xoff);
			penX += static_cast<float>(g.advance);
			if (g.w == 0 || g.h == 0)
			{
				continue;
			}
			const uint32_t sx = g.offset % font.atlasWidth;
			const uint32_t sy = g.offset / font.atlasWidth;
			if (sx + g.w > font.atlasWidth || sy + g.h > font.atlasHeight)
			{
				continue;
			}
			const SDL_FRect src{
				static_cast<float>(sx),
				static_cast<float>(sy),
				static_cast<float>(g.w),
				static_cast<float>(g.h)
			};
			const SDL_FRect dst{
				glyphX,
				penY + static_cast<float>(g.yoff),
				static_cast<float>(g.w),
				static_cast<float>(g.h)
			};
			SDL_RenderTexture(r_, atlas, &src, &dst);
		}
	}

	float Renderer::textWidth(const std::string &text, float sizePx) const
	{
		if (text.empty())
		{
			return 0.0f;
		}
		const fontdata::Font &font = FontCatalog::instance().font(sizePx);
		if (!font.glyphs || font.glyphCount == 0)
		{
			return 0.0f;
		}
		float maxWidth = 0.0f;
		float lineWidth = 0.0f;
		for (std::size_t i = 0; i < text.size();)
		{
			std::size_t consumed = 1;
			const uint32_t cp = decodeUtf8(text, i, &consumed);
			i += consumed;
			if (cp == '\n')
			{
				maxWidth = std::max(maxWidth, lineWidth);
				lineWidth = 0.0f;
				continue;
			}
			lineWidth += static_cast<float>(font.glyphs[glyphIndex(cp, font.glyphCount)].advance);
		}
		return std::max(maxWidth, lineWidth);
	}

	float Renderer::textHeight(float sizePx) const
	{
		return static_cast<float>(FontCatalog::instance().font(sizePx).height);
	}
}
