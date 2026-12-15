#include "sensorwatch/sensors/storage_provider.h"
#include "sensorwatch/logging/logger.h"
#include <filesystem>
#include <fstream>
#include <algorithm>

namespace sensorwatch
{
	namespace fs = std::filesystem;

	std::string StorageProvider::readFile(const std::string& path)
	{
		std::ifstream in(path);
		if (!in.is_open()) return {};
		std::string s;
		std::getline(in, s);
		while (!s.empty() && (s.back()=='\n' || s.back()=='\r' || s.back()==' ')) s.pop_back();
		return s;
	}

	std::optional<double> StorageProvider::readTempMilliC(const std::string& path)
	{
		std::ifstream in(path);
		if (!in.is_open()) return std::nullopt;
		long raw = 0;
		if (!(in >> raw)) return std::nullopt;
		double v = static_cast<double>(raw) / 1000.0;
		if (v < -40.0 || v > 200.0) return std::nullopt;
		return v;
	}

	std::vector<std::shared_ptr<Sensor>> StorageProvider::discover()
	{
		std::vector<std::shared_ptr<Sensor>> out;
		std::error_code ec;
		const fs::path nvmeBase("/sys/class/nvme");
		if (fs::exists(nvmeBase, ec))
		{
			for (const auto& nv : fs::directory_iterator(nvmeBase, ec))
			{
				if (ec) { ec.clear(); continue; }
				if (!nv.is_directory(ec)) continue;
				std::string nvname = nv.path().filename().string(); // nvme0
				std::string model = readFile(nv.path().string() + "/model");
				if (model.empty()) model = nvname;
				std::vector<fs::path> hwmonDirs;
				fs::path devHwmon = nv.path() / "device" / "hwmon";
				if (fs::exists(devHwmon, ec))
				{
					for (auto& h : fs::directory_iterator(devHwmon, ec)) if (h.is_directory(ec)) hwmonDirs.push_back(h.path());
				}
				// also direct hwmon
				fs::path directHwmon = nv.path() / "hwmon";
				if (fs::exists(directHwmon, ec))
				{
					for (auto& h : fs::directory_iterator(directHwmon, ec)) if (h.is_directory(ec)) hwmonDirs.push_back(h.path());
				}

				for (auto& hdir : hwmonDirs)
				{
					for (auto& f : fs::directory_iterator(hdir, ec))
					{
						if (ec) { ec.clear(); continue; }
						std::string fn = f.path().filename().string();
						if (fn.find("temp") != 0 || fn.find("_input") == std::string::npos) continue;
						std::string idx;
						for (size_t i=4;i<fn.size();++i){ if (std::isdigit(static_cast<unsigned char>(fn[i]))) idx+=fn[i]; else break; }
						if (idx.empty()) continue;
						std::string label = readFile((hdir / ("temp" + idx + "_label")).string());
						if (label.empty()) label = "Composite";
						std::string id = "storage:nvme:" + nvname + ":temp" + idx;
						std::string display = model + " - " + label;
						auto sensor = std::make_shared<Sensor>(id, display, SensorCategory::Storage, "nvme");
						sensor->setThresholds(60.0, 75.0);
						Item it; it.id = id; it.tempPath = f.path().string(); it.sensor = sensor;
						items_.push_back(it);
						out.push_back(sensor);
					}
				}
			}
		}

		discovered_ = true;
		Logger::instance().info("storage: discovered " + std::to_string(out.size()) + " sensors");
		return out;
	}

	void StorageProvider::poll()
	{
		if (!discovered_) return;
		for (auto& it : items_)
		{
			auto v = readTempMilliC(it.tempPath);
			if (v.has_value()) it.sensor->update(*v, true);
			else it.sensor->update(0.0, false);
		}
	}
}
