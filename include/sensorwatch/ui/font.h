#pragma once
#include "sensorwatch/ui/font_data.h"
#include <cstddef>
#include <map>

namespace sensorwatch::ui
{
	class FontCatalog
	{
		public:
			static FontCatalog &instance();
			const fontdata::Font &font(float sizePx);
			FontCatalog(const FontCatalog &) = delete;
			FontCatalog &operator=(const FontCatalog &) = delete;

		private:
			FontCatalog();
			std::map<float, std::size_t> sizes_;
	};
}
