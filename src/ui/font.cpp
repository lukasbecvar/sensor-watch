#include "sensorwatch/ui/font.h"
#include <iterator>
#include <utility>

namespace sensorwatch::ui
{
	FontCatalog::FontCatalog()
	{
		for (std::size_t i = 0; i < std::size(fontdata::kFonts); ++i)
		{
			sizes_.emplace(fontdata::kFonts[i].size, i);
		}
	}

	FontCatalog &FontCatalog::instance()
	{
		static FontCatalog catalog;
		return catalog;
	}

	const fontdata::Font &FontCatalog::font(float sizePx)
	{
		auto it = sizes_.lower_bound(sizePx);
		if (it == sizes_.end())
		{
			return fontdata::kFonts[sizes_.rbegin()->second];
		}
		if (it == sizes_.begin())
		{
			return fontdata::kFonts[it->second];
		}
		const auto previous = std::prev(it);
		const float before = sizePx - previous->first;
		const float after = it->first - sizePx;
		return fontdata::kFonts[(before <= after ? previous : it)->second];
	}
}
