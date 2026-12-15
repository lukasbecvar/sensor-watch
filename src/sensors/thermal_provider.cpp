#include "sensorwatch/sensors/thermal_provider.h"
#include "sensorwatch/logging/logger.h"
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cctype>

namespace sensorwatch
{
	namespace fs = std::filesystem;

	std::string ThermalZoneProvider::readFile(const std::string& path)
	{
		std::ifstream in(path);
		if (!in.is_open()) return {};
		std::string s;
		std::getline(in, s);
		while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || std::isspace(static_cast<unsigned char>(s.back())))) s.pop_back();
		return s;
	}

	std::optional<double> ThermalZoneProvider::readTempC(const std::string& path)
	{
		std::ifstream in(path);
		if (!in.is_open()) return std::nullopt;
		long raw = 0;
		if (!(in >> raw)) return std::nullopt;
		double v = static_cast<double>(raw);
		// thermal_zone temps are usually millidegrees
		if (v > 1000.0 || v < -1000.0) v = v / 1000.0;
		if (v < -60.0 || v > 200.0) return std::nullopt;
		return v;
	}

	static std::string lower(std::string s)
	{
		std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
		return s;
	}

	SensorCategory ThermalZoneProvider::classify(const std::string& type)
	{
		std::string t = lower(type);
		if (t.find("x86_pkg_temp") != std::string::npos || t.find("cpu") != std::string::npos || t.find("tctl") != std::string::npos || t.find("tdie") != std::string::npos || t.find("coretemp") != std::string::npos || t.find("k10temp") != std::string::npos || t.find("soc") != std::string::npos) return SensorCategory::CPU;
		if (t.find("gpu") != std::string::npos || t.find("amdgpu") != std::string::npos) return SensorCategory::GPU;
		if (t.find("nvme") != std::string::npos) return SensorCategory::Storage;
		if (t.find("pch") != std::string::npos || t.find("acpitz") != std::string::npos || t.find("board") != std::string::npos) return SensorCategory::Motherboard;
		return SensorCategory::Other;
	}

	std::vector<std::shared_ptr<Sensor>> ThermalZoneProvider::discover()
	{
		std::vector<std::shared_ptr<Sensor>> out;
		const fs::path base("/sys/class/thermal");
		std::error_code ec;
		if (!fs::exists(base, ec)) return out;

		for (const auto& entry : fs::directory_iterator(base, ec))
		{
			if (ec) break;
			if (!entry.is_directory(ec)) continue;
			std::string name = entry.path().filename().string();
			if (name.rfind("thermal_zone", 0) != 0) continue;
			std::string type = readFile(entry.path().string() + "/type");
			if (type.empty()) type = name;
			std::string tempPath = entry.path().string() + "/temp";
			if (!fs::exists(tempPath, ec)) continue;

			std::string id = "thermal:" + name + ":" + type;
			// avoid duplicating obvious CPU package sensors that hwmon already exposes?
			// keep them but mark as thermal source; SensorManager dedupes by id only.
			auto sensor = std::make_shared<Sensor>(id, type + " (" + name + ")", classify(type), "thermal_zone");
			SensorCategory cat = classify(type);
			if (cat == SensorCategory::CPU) sensor->setThresholds(80.0, 95.0);
			else if (cat == SensorCategory::GPU) sensor->setThresholds(80.0, 95.0);
			else if (cat == SensorCategory::Storage) sensor->setThresholds(60.0, 75.0);
			else sensor->setThresholds(80.0, 95.0);
			Zone z;
			z.id = id;
			z.type = type;
			z.tempPath = tempPath;
			z.sensor = sensor;
			zones_.push_back(z);
			out.push_back(sensor);
		}

		discovered_ = true;
		Logger::instance().info("thermal_zone: discovered " + std::to_string(out.size()) + " zones");
		return out;
	}

	void ThermalZoneProvider::poll()
	{
		if (!discovered_) return;
		for (auto& z : zones_)
		{
			auto v = readTempC(z.tempPath);
			if (v.has_value())
			{
				z.sensor->update(*v, true);
			}
			else
			{
				z.sensor->update(0.0, false);
			}
		}
	}
}
