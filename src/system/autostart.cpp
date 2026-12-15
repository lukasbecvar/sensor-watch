#include "sensorwatch/system/autostart.h"
#include "sensorwatch/logging/logger.h"
#include "sensorwatch/config/config.h"
#include <filesystem>
#include <fstream>

namespace sensorwatch
{
	namespace fs = std::filesystem;

	std::string Autostart::desktopFilePath()
	{
		const char* xdg = std::getenv("XDG_CONFIG_HOME");
		std::string base;
		if (xdg && *xdg)
		{
			base = xdg;
		}
		else
		{
			const char* home = std::getenv("HOME");
			base = (home && *home) ? (std::string(home) + "/.config") : "/tmp";
		}
		return base + "/autostart/sensorwatch.desktop";
	}

	bool Autostart::isEnabled()
	{
		std::error_code ec;
		return fs::exists(desktopFilePath(), ec);
	}

	bool Autostart::enable(const std::string& execPath)
	{
		try
		{
			auto path = desktopFilePath();
			fs::create_directories(fs::path(path).parent_path());
			std::ofstream out(path, std::ios::trunc);
			if (!out.is_open())
			{
				return false;
			}
			out << "[Desktop Entry]\n";
			out << "Type=Application\n";
			out << "Name=SensorWatch\n";
			out << "Comment=Hardware temperature monitoring\n";
			out << "Exec=" << execPath << " --minimized\n";
			out << "Icon=sensorwatch\n";
			out << "Terminal=false\n";
			out << "X-GNOME-Autostart-enabled=true\n";
			out << "Categories=System;Monitor;\n";
			out.close();
			Logger::instance().info("Autostart enabled: " + path);
			return true;
		}
		catch (const std::exception& e)
		{
			Logger::instance().error(std::string("Autostart enable failed: ") + e.what());
			return false;
		}
	}

	bool Autostart::disable()
	{
		try
		{
			std::error_code ec;
			fs::remove(desktopFilePath(), ec);
			Logger::instance().info("Autostart disabled");
			return !ec;
		}
		catch (...)
		{
			return false;
		}
	}
}
