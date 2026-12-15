#pragma once
#include <string>

namespace sensorwatch
{
	class Autostart
	{
		public:
			static std::string desktopFilePath();
			static bool isEnabled();
			static bool enable(const std::string& execPath);
			static bool disable();
	};
}
