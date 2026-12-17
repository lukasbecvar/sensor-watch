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

		SDL_FColor fcolor(const Color &c)
		{
			return SDL_FColor{c.r / 255.0f, c.g / 255.0f, c.b / 255.0f, c.a / 255.0f};
		}

		SDL_Vertex vtx(float x, float y, const Color &c)
		{
			SDL_Vertex v{};
			v.position = SDL_FPoint{x, y};
			v.color = fcolor(c);
			v.tex_coord = SDL_FPoint{0.0f, 0.0f};
			return v;
		}

		int cornerSegments(float radius)
		{
			return std::clamp(static_cast<int>(radius / 1.5f), 2, 12);
		}

		void roundRectPath(const SDL_FRect &r, float radius, float offset, int segments, std::vector<SDL_FPoint> &out)
		{
			out.clear();
			const float x = r.x - offset;
			const float y = r.y - offset;
			const float w = std::max(0.0f, r.w + 2.0f * offset);
			const float h = std::max(0.0f, r.h + 2.0f * offset);
			const float rr = std::clamp(radius + offset, 0.0f, std::min(w, h) * 0.5f);
			const float cx[4] = {x + rr, x + w - rr, x + w - rr, x + rr};
			const float cy[4] = {y + rr, y + rr, y + h - rr, y + h - rr};
			constexpr float kPi = 3.14159265358979f;
			for (int c = 0; c < 4; ++c)
			{
				const float a0 = kPi + c * (kPi * 0.5f);
				for (int i = 0; i <= segments; ++i)
				{
					const float a = a0 + (kPi * 0.5f) * static_cast<float>(i) / static_cast<float>(segments);
					out.push_back(SDL_FPoint{cx[c] + rr * std::cos(a), cy[c] + rr * std::sin(a)});
				}
			}
		}

		void appendStrip(std::vector<SDL_Vertex> &verts, std::vector<int> &idx, const std::vector<SDL_FPoint> &a, const Color &ca, const std::vector<SDL_FPoint> &b, const Color &cb, bool closed)
		{
			const int base = static_cast<int>(verts.size());
			const int n = static_cast<int>(a.size());
			for (int i = 0; i < n; ++i)
			{
				verts.push_back(vtx(a[i].x, a[i].y, ca));
			}
			for (int i = 0; i < n; ++i)
			{
				verts.push_back(vtx(b[i].x, b[i].y, cb));
			}
			const int count = closed ? n : n - 1;
			for (int i = 0; i < count; ++i)
			{
				const int j = (i + 1) % n;
				idx.insert(idx.end(), {base + i, base + j, base + n + i, base + j, base + n + j, base + n + i});
			}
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

	void Renderer::fillRoundRect(const SDL_FRect &rect, float radius, const Color &c)
	{
		fillRoundRectGradient(rect, radius, c, c);
	}

	void Renderer::fillRoundRectGradient(const SDL_FRect &rect, float radius, const Color &top, const Color &bottom)
	{
		if (!r_ || rect.w <= 0.0f || rect.h <= 0.0f)
		{
			return;
		}
		radius = std::clamp(radius, 0.0f, std::min(rect.w, rect.h) * 0.5f);
		const int seg = cornerSegments(radius);
		std::vector<SDL_FPoint> inner, outer;
		roundRectPath(rect, radius, -0.5f, seg, inner);
		roundRectPath(rect, radius, 0.5f, seg, outer);
		auto colorAt = [&](float y)
		{
			const float t = std::clamp((y - rect.y) / rect.h, 0.0f, 1.0f);
			return mix(top, bottom, t);
		};
		std::vector<SDL_Vertex> verts;
		std::vector<int> idx;
		verts.reserve(inner.size() * 2 + 1);
		verts.push_back(vtx(rect.x + rect.w * 0.5f, rect.y + rect.h * 0.5f, colorAt(rect.y + rect.h * 0.5f)));
		const int n = static_cast<int>(inner.size());
		for (int i = 0; i < n; ++i)
		{
			verts.push_back(vtx(inner[i].x, inner[i].y, colorAt(inner[i].y)));
		}
		for (int i = 0; i < n; ++i)
		{
			idx.insert(idx.end(), {0, 1 + i, 1 + (i + 1) % n});
		}
		for (int i = 0; i < n; ++i)
		{
			verts.push_back(vtx(outer[i].x, outer[i].y, withAlpha(colorAt(outer[i].y), 0)));
		}
		for (int i = 0; i < n; ++i)
		{
			const int j = (i + 1) % n;
			idx.insert(idx.end(), {1 + i, 1 + j, 1 + n + i, 1 + j, 1 + n + j, 1 + n + i});
		}
		SDL_RenderGeometry(r_, nullptr, verts.data(), static_cast<int>(verts.size()), idx.data(), static_cast<int>(idx.size()));
	}

	void Renderer::strokeRoundRect(const SDL_FRect &rect, float radius, const Color &c, float thickness)
	{
		if (!r_ || rect.w <= 0.0f || rect.h <= 0.0f || thickness <= 0.0f)
		{
			return;
		}
		radius = std::clamp(radius, 0.0f, std::min(rect.w, rect.h) * 0.5f);
		const int seg = cornerSegments(radius);
		// the stroke lies inside the rect: from -thickness to 0, with 0.5px feathering
		float p1 = -thickness + 0.5f;
		float p2 = -0.5f;
		Color solid = c;
		if (p1 > p2)
		{
			p1 = p2 = -thickness * 0.5f;
			solid.a = static_cast<uint8_t>(c.a * std::clamp(thickness, 0.0f, 1.0f));
		}
		std::vector<SDL_FPoint> a, b, cc, d;
		roundRectPath(rect, radius, -thickness - 0.5f, seg, a);
		roundRectPath(rect, radius, p1, seg, b);
		roundRectPath(rect, radius, p2, seg, cc);
		roundRectPath(rect, radius, 0.5f, seg, d);
		std::vector<SDL_Vertex> verts;
		std::vector<int> idx;
		appendStrip(verts, idx, a, withAlpha(solid, 0), b, solid, true);
		if (p1 < p2)
		{
			appendStrip(verts, idx, b, solid, cc, solid, true);
		}
		appendStrip(verts, idx, cc, solid, d, withAlpha(solid, 0), true);
		SDL_RenderGeometry(r_, nullptr, verts.data(), static_cast<int>(verts.size()), idx.data(), static_cast<int>(idx.size()));
	}

	void Renderer::fillCircle(float cx, float cy, float radius, const Color &c)
	{
		fillRoundRect(SDL_FRect{cx - radius, cy - radius, radius * 2.0f, radius * 2.0f}, radius, c);
	}

	void Renderer::drawLineAA(float x1, float y1, float x2, float y2, const Color &c, float thickness)
	{
		drawPolyline({SDL_FPoint{x1, y1}, SDL_FPoint{x2, y2}}, {}, c, thickness);
	}

	void Renderer::drawPolyline(const std::vector<SDL_FPoint> &pointsIn, const std::vector<Color> &colorsIn, const Color &c, float thickness)
	{
		if (!r_ || pointsIn.size() < 2)
		{
			return;
		}
		const bool perPoint = colorsIn.size() == pointsIn.size();
		std::vector<SDL_FPoint> pts;
		std::vector<Color> cols;
		pts.reserve(pointsIn.size());
		cols.reserve(pointsIn.size());
		for (std::size_t i = 0; i < pointsIn.size(); ++i)
		{
			if (!pts.empty())
			{
				const float dx = pointsIn[i].x - pts.back().x;
				const float dy = pointsIn[i].y - pts.back().y;
				if (dx * dx + dy * dy < 0.01f)
				{
					continue;
				}
			}
			pts.push_back(pointsIn[i]);
			cols.push_back(perPoint ? colorsIn[i] : c);
		}
		const int n = static_cast<int>(pts.size());
		if (n < 2)
		{
			return;
		}
		const float half = thickness * 0.5f;
		float inner = half - 0.5f;
		float alphaScale = 1.0f;
		if (inner < 0.0f)
		{
			alphaScale = std::clamp(thickness, 0.0f, 1.0f);
			inner = 0.0f;
		}
		const float outer = std::max(half, 0.5f) + 0.5f;

		std::vector<SDL_FPoint> normals(n);
		auto segNormal = [&](int i) -> SDL_FPoint
		{
			const float dx = pts[i + 1].x - pts[i].x;
			const float dy = pts[i + 1].y - pts[i].y;
			const float len = std::sqrt(dx * dx + dy * dy);
			return SDL_FPoint{-dy / len, dx / len};
		};
		for (int i = 0; i < n; ++i)
		{
			if (i == 0)
			{
				normals[i] = segNormal(0);
			}
			else if (i == n - 1)
			{
				normals[i] = segNormal(n - 2);
			}
			else
			{
				const SDL_FPoint a = segNormal(i - 1);
				const SDL_FPoint b = segNormal(i);
				SDL_FPoint m{a.x + b.x, a.y + b.y};
				const float len = std::sqrt(m.x * m.x + m.y * m.y);
				if (len < 1e-4f)
				{
					normals[i] = a;
					continue;
				}
				m.x /= len;
				m.y /= len;
				const float dot = std::max(0.5f, m.x * a.x + m.y * a.y); // miter limit 2
				normals[i] = SDL_FPoint{m.x / dot, m.y / dot};
			}
		}

		std::vector<SDL_Vertex> verts;
		std::vector<int> idx;
		verts.reserve(static_cast<std::size_t>(n) * 4);
		idx.reserve(static_cast<std::size_t>(n) * 18);
		const float offs[4] = {-outer, -inner, inner, outer};
		for (int i = 0; i < n; ++i)
		{
			Color solid = cols[i];
			solid.a = static_cast<uint8_t>(solid.a * alphaScale);
			for (int k = 0; k < 4; ++k)
			{
				const Color vc = (k == 0 || k == 3) ? withAlpha(solid, 0) : solid;
				verts.push_back(vtx(pts[i].x + normals[i].x * offs[k], pts[i].y + normals[i].y * offs[k], vc));
			}
		}
		for (int i = 0; i + 1 < n; ++i)
		{
			const int a = i * 4;
			const int b = (i + 1) * 4;
			for (int k = 0; k < 3; ++k)
			{
				if (k == 1 && inner <= 0.0f)
				{
					continue;
				}
				idx.insert(idx.end(), {a + k, a + k + 1, b + k, a + k + 1, b + k + 1, b + k});
			}
		}
		SDL_RenderGeometry(r_, nullptr, verts.data(), static_cast<int>(verts.size()), idx.data(), static_cast<int>(idx.size()));
	}

	void Renderer::fillAreaGradient(const std::vector<SDL_FPoint> &points, float baselineY, const Color &top, const Color &bottom)
	{
		if (!r_ || points.size() < 2)
		{
			return;
		}
		float minY = baselineY;
		for (const auto &p : points)
		{
			minY = std::min(minY, p.y);
		}
		const float span = std::max(1.0f, baselineY - minY);
		std::vector<SDL_Vertex> verts;
		std::vector<int> idx;
		verts.reserve(points.size() * 2);
		idx.reserve(points.size() * 6);
		for (const auto &p : points)
		{
			const float t = std::clamp((p.y - minY) / span, 0.0f, 1.0f);
			verts.push_back(vtx(p.x, p.y, mix(top, bottom, t)));
			verts.push_back(vtx(p.x, baselineY, bottom));
		}
		for (int i = 0; i + 1 < static_cast<int>(points.size()); ++i)
		{
			const int a = i * 2;
			const int b = (i + 1) * 2;
			idx.insert(idx.end(), {a, b, a + 1, b, b + 1, a + 1});
		}
		SDL_RenderGeometry(r_, nullptr, verts.data(), static_cast<int>(verts.size()), idx.data(), static_cast<int>(idx.size()));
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

	float Renderer::textAscent(float sizePx) const
	{
		return static_cast<float>(FontCatalog::instance().font(sizePx).ascent);
	}
}
