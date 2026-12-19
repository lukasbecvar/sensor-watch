#include "sensorwatch/config/config.h"
#include "sensorwatch/logging/logger.h"
#include <fstream>
#include <sstream>
#include <filesystem>
#include <cstdlib>
#include <cctype>
#include <algorithm>

namespace sensorwatch
{
	namespace fs = std::filesystem;

	std::string Config::xdgConfigDir()
	{
		const char* xdg = std::getenv("XDG_CONFIG_HOME");
		if (xdg && *xdg)
		{
			return std::string(xdg) + "/sensorwatch";
		}
		const char* home = std::getenv("HOME");
		if (home && *home)
		{
			return std::string(home) + "/.config/sensorwatch";
		}
		return "/tmp/sensorwatch/config";
	}

	std::string Config::xdgDataDir()
	{
		const char* xdg = std::getenv("XDG_DATA_HOME");
		if (xdg && *xdg)
		{
			return std::string(xdg) + "/sensorwatch";
		}
		const char* home = std::getenv("HOME");
		if (home && *home)
		{
			return std::string(home) + "/.local/share/sensorwatch";
		}
		return "/tmp/sensorwatch/data";
	}

	std::string Config::defaultPath()
	{
		return xdgConfigDir() + "/config.toml";
	}

	AppConfig Config::defaults()
	{
		return AppConfig{};
	}

	static std::string trim(const std::string& s)
	{
		size_t a = 0, b = s.size();
		while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
		while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
		return s.substr(a, b - a);
	}

	static std::string unquote(const std::string& s)
	{
		std::string t = trim(s);
		if (t.size() >= 2 && ((t.front() == '"' && t.back() == '"') || (t.front() == '\'' && t.back() == '\'')))
		{
			return t.substr(1, t.size() - 2);
		}
		return t;
	}

	static bool parseBool(const std::string& s, bool def)
	{
		std::string v = unquote(s);
		std::transform(v.begin(), v.end(), v.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
		if (v == "true" || v == "1" || v == "yes" || v == "on")
		{
			return true;
		}
		if (v == "false" || v == "0" || v == "no" || v == "off")
		{
			return false;
		}
		return def;
	}

	static int parseInt(const std::string& s, int def)
	{
		try { size_t idx=0; int v = std::stoi(trim(s), &idx); (void)idx; return v; } catch (...) { return def; }
	}

	static double parseDouble(const std::string& s, double def)
	{
		try { size_t idx=0; double v = std::stod(trim(s), &idx); (void)idx; return v; } catch (...) { return def; }
	}

	AppConfig Config::parse(const std::string& text)
	{
		AppConfig cfg = defaults();
		std::istringstream iss(text);
		std::string line;
		std::string section;
		std::string currentSensorId;

		while (std::getline(iss, line))
		{
			bool inQuote = false;
			std::string out;
			for (size_t i = 0; i < line.size(); ++i)
			{
				char c = line[i];
				if (c == '"' )
				{
					inQuote = !inQuote;
				}
				if (c == '#' && !inQuote)
				{
					break;
				}
				out.push_back(c);
			}
			line = trim(out);
			if (line.empty())
			{
				continue;
			}

			if (line.front() == '[' && line.back() == ']')
			{
				section = trim(line.substr(1, line.size() - 2));
				currentSensorId.clear();
				const std::string prefix = "sensors.";
				if (section.rfind(prefix, 0) == 0)
				{
					currentSensorId = unquote(section.substr(prefix.size()));
				}
				continue;
			}

			auto eq = line.find('=');
			if (eq == std::string::npos)
			{
				continue;
			}
			std::string key = trim(line.substr(0, eq));
			std::string value = trim(line.substr(eq + 1));

			if (section.empty() || section == "app")
			{
				if (key == "refresh_interval_ms")
				{
					cfg.refreshIntervalMs = parseInt(value, cfg.refreshIntervalMs);
				}
				else if (key == "theme")
				{
					cfg.theme = unquote(value);
				}
				else if (key == "start_minimized")
				{
					cfg.startMinimized = parseBool(value, cfg.startMinimized);
				}
				else if (key == "start_with_system")
				{
					cfg.startWithSystem = parseBool(value, cfg.startWithSystem);
				}
				else if (key == "show_tray")
				{
					cfg.showTray = parseBool(value, cfg.showTray);
				}
				else if (key == "enable_notifications")
				{
					cfg.enableNotifications = parseBool(value, cfg.enableNotifications);
				}
				else if (key == "log_level")
				{
					cfg.logLevel = unquote(value);
				}
				else if (key == "log_max_bytes")
				{
					cfg.logMaxBytes = static_cast<size_t>(std::max(1024, parseInt(value, static_cast<int>(cfg.logMaxBytes))));
				}
				else if (key == "log_max_files")
				{
					cfg.logMaxFiles = std::max(1, parseInt(value, cfg.logMaxFiles));
				}
				else if (key == "history_minutes_default")
				{
					cfg.historyMinutesDefault = parseInt(value, cfg.historyMinutesDefault);
				}
				else if (key == "alarm_cooldown_seconds")
				{
					cfg.alarmCooldownSeconds = std::max(0, parseInt(value, cfg.alarmCooldownSeconds));
				}
				else if (key == "warning_temp_c")
				{
					cfg.warningTempC = parseDouble(value, cfg.warningTempC);
				}
			}
			else if (!currentSensorId.empty())
			{
				SensorConfig& sc = cfg.sensors[currentSensorId];
				if (key == "visible")
				{
					sc.visible = parseBool(value, sc.visible);
				}
				else if (key == "display_name")
				{
					sc.displayName = unquote(value);
				}
				else if (key == "warning")
				{
					sc.warningThreshold = parseDouble(value, 80.0);
				}
				else if (key == "critical")
				{
					sc.criticalThreshold = parseDouble(value, 95.0);
				}
				else if (key == "alarm_enabled")
				{
					sc.alarmEnabled = parseBool(value, sc.alarmEnabled);
				}
				else if (key == "order")
				{
					sc.order = parseInt(value, sc.order);
				}
				else if (key == "warning_enabled")
				{
					if (!parseBool(value, true))
					{
						sc.warningThreshold.reset();
					}
				}
				else if (key == "critical_enabled")
				{
					if (!parseBool(value, true))
					{
						sc.criticalThreshold.reset();
					}
				}
			}
		}

		// sanitize
		cfg.warningTempC = std::clamp(cfg.warningTempC, kWarningTempMinC, kWarningTempMaxC);
		if (cfg.refreshIntervalMs < 100)
		{
			cfg.refreshIntervalMs = 100;
		}
		if (cfg.refreshIntervalMs > 60000)
		{
			cfg.refreshIntervalMs = 60000;
		}
		if (cfg.historyMinutesDefault != 0 && cfg.historyMinutesDefault != 5 && cfg.historyMinutesDefault != 15 && cfg.historyMinutesDefault != 30 && cfg.historyMinutesDefault != 60 && cfg.historyMinutesDefault != 180 && cfg.historyMinutesDefault != 720)
		{
			cfg.historyMinutesDefault = 15;
		}
		return cfg;
	}

	AppConfig Config::load(const std::string& path)
	{
		std::ifstream in(path);
		if (!in.is_open())
		{
			return defaults();
		}
		std::ostringstream ss;
		ss << in.rdbuf();
		try
		{
			return parse(ss.str());
		}
		catch (const std::exception& e)
		{
			Logger::instance().error(std::string("Failed to parse config '") + path + "': " + e.what() + ". Using defaults.");
			return defaults();
		}
		catch (...)
		{
			Logger::instance().error(std::string("Failed to parse config '") + path + "': unknown error. Using defaults.");
			return defaults();
		}
	}

	static std::string escapeToml(const std::string& s)
	{
		std::string out;
		out.reserve(s.size() + 8);
		for (char c : s)
		{
			if (c == '\\' || c == '"')
			{
				out.push_back('\\'); out.push_back(c);
			}
			else if (c == '\n')
			{
				out += "\\n";
			}
			else out.push_back(c);
		}
		return out;
	}

	std::string Config::serialize(const AppConfig& cfg)
	{
		std::ostringstream o;
		o << "# SensorWatch configuration\n";
		o << "[app]\n";
		o << "refresh_interval_ms = " << cfg.refreshIntervalMs << "\n";
		o << "theme = \"" << escapeToml(cfg.theme) << "\"\n";
		o << "start_minimized = " << (cfg.startMinimized ? "true" : "false") << "\n";
		o << "start_with_system = " << (cfg.startWithSystem ? "true" : "false") << "\n";
		o << "show_tray = " << (cfg.showTray ? "true" : "false") << "\n";
		o << "enable_notifications = " << (cfg.enableNotifications ? "true" : "false") << "\n";
		o << "log_level = \"" << escapeToml(cfg.logLevel) << "\"\n";
		o << "log_max_bytes = " << cfg.logMaxBytes << "\n";
		o << "log_max_files = " << cfg.logMaxFiles << "\n";
		o << "history_minutes_default = " << cfg.historyMinutesDefault << "\n";
		o << "alarm_cooldown_seconds = " << cfg.alarmCooldownSeconds << "\n";
		o << "warning_temp_c = " << cfg.warningTempC << "\n\n";

		for (const auto& kv : cfg.sensors)
		{
			const auto& id = kv.first;
			const auto& sc = kv.second;
			o << "[sensors.\"" << escapeToml(id) << "\"]\n";
			o << "visible = " << (sc.visible ? "true" : "false") << "\n";
			o << "display_name = \"" << escapeToml(sc.displayName) << "\"\n";
			if (sc.warningThreshold.has_value()) o << "warning = " << *sc.warningThreshold << "\n";
			if (sc.criticalThreshold.has_value()) o << "critical = " << *sc.criticalThreshold << "\n";
			o << "alarm_enabled = " << (sc.alarmEnabled ? "true" : "false") << "\n";
			o << "order = " << sc.order << "\n\n";
		}
		return o.str();
	}

	bool Config::save(const std::string& path, const AppConfig& cfg)
	{
		try
		{
			fs::create_directories(fs::path(path).parent_path());
			std::ofstream out(path, std::ios::trunc);
			if (!out.is_open())
			{
				return false;
			}
			out << serialize(cfg);
			return out.good();
		}
		catch (const std::exception& e)
		{
			Logger::instance().error(std::string("Failed to save config '") + path + "': " + e.what());
			return false;
		}
	}
}
