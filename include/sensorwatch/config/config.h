#pragma once
#include "sensorwatch/sensors/sensor.h"
#include <string>
#include <map>
#include <vector>
#include <cstddef>

namespace sensorwatch
{
	struct AlarmConfig
	{
		double warning = 80.0;
		double critical = 95.0;
		bool enabled = true;
		bool sound = false;
		int cooldownSeconds = 60;
	};

	struct AppConfig
	{
		int refreshIntervalMs = 2000;
		std::string theme = "dark";
		bool startMinimized = false;
		bool startWithSystem = false;
		bool showTray = true;
		bool enableNotifications = true;
		std::string logLevel = "INFO";
		size_t logMaxBytes = 1024 * 1024;
		int logMaxFiles = 3;
		int historyMinutesDefault = 15; // 5/15/30/60, 0 = all time
		int alarmCooldownSeconds = 60;
		std::map<std::string, SensorConfig> sensors; // per sensor config keyed by sensor id
	};

	class Config
	{
		public:
			static std::string defaultPath();
			static std::string xdgConfigDir();
			static std::string xdgDataDir();
			static AppConfig defaults();
			static AppConfig load(const std::string& path);
			static bool save(const std::string& path, const AppConfig& cfg);
			static AppConfig parse(const std::string& text);
			static std::string serialize(const AppConfig& cfg);
	};
}
