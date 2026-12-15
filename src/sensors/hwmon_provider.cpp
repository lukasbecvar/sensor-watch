#include "sensorwatch/sensors/hwmon_provider.h"
#include "sensorwatch/logging/logger.h"
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cctype>
#include <set>

namespace sensorwatch
{
	namespace fs = std::filesystem;

	std::string HwmonProvider::trim(const std::string& s)
	{
		size_t a = 0, b = s.size();
		while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
		while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
		return s.substr(a, b - a);
	}

	std::string HwmonProvider::readFile(const std::string& path)
	{
		std::ifstream in(path);
		if (!in.is_open()) return {};
		std::string s;
		std::getline(in, s);
		return trim(s);
	}

	std::optional<double> HwmonProvider::readTempC(const std::string& path)
	{
		std::ifstream in(path);
		if (!in.is_open())
		{
			return std::nullopt;
		}
		long raw = 0;
		if (!(in >> raw))
		{
			return std::nullopt;
		}
		// hwmon temps are millidegrees C
		double v = static_cast<double>(raw) / 1000.0;
		// sanity range
		if (v < -60.0 || v > 200.0)
		{
			return std::nullopt;
		}
		return v;
	}

	static std::string lower(std::string s)
	{
		std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c){ return static_cast<char>(std::tolower(c)); });
		return s;
	}

	SensorCategory HwmonProvider::classify(const std::string& chip, const std::string& label, const std::string& devicePath)
	{
		std::string c = lower(chip);
		std::string l = lower(label);
		std::string d = lower(devicePath);

		// GPU indicators
		if (c.find("amdgpu") != std::string::npos || c.find("nouveau") != std::string::npos ||
			c.find("nvidia") != std::string::npos || c.find("radeon") != std::string::npos ||
			l.find("gpu") != std::string::npos || l.find("edge") != std::string::npos ||
			l.find("junction") != std::string::npos || (l.find("mem") != std::string::npos && d.find("drm") != std::string::npos))
		{
			// but avoid misclassifying motherboard mem sensors
			if (c.find("amdgpu") != std::string::npos || c.find("nouveau") != std::string::npos || c.find("nvidia") != std::string::npos || d.find("/drm/") != std::string::npos)
			{
				return SensorCategory::GPU;
			}
		}

		// CPU indicators
		if (
			c.find("coretemp") != std::string::npos || c.find("k10temp") != std::string::npos ||
			c.find("zenpower") != std::string::npos || c.find("cpu_thermal") != std::string::npos ||
			c.find("k8temp") != std::string::npos || c.find("via_cputemp") != std::string::npos ||
			l.find("package") != std::string::npos || l.find("tctl") != std::string::npos ||
			l.find("tdie") != std::string::npos || l.find("tccd") != std::string::npos ||
			(l.find("core") != std::string::npos && d.find("cpu") != std::string::npos))
		{
			return SensorCategory::CPU;
		}
		
		// common labels
		if (l.find("cpu") != std::string::npos) return SensorCategory::CPU;

		// Storage
		if (c.find("nvme") != std::string::npos || c.find("drivetemp") != std::string::npos || (l.find("composite") != std::string::npos && c.find("nvme") != std::string::npos))
		{
			return SensorCategory::Storage;
		}

		// Motherboard / chipset / superio
		if (c.find("nct") != std::string::npos || c.find("it8") != std::string::npos ||
			c.find("w83") != std::string::npos || c.find("f718") != std::string::npos ||
			c.find("asus") != std::string::npos || c.find("gigabyte") != std::string::npos ||
			c.find("dell") != std::string::npos || c.find("thinkpad") != std::string::npos ||
			c.find("acpitz") != std::string::npos || c.find("pch") != std::string::npos ||
			l.find("pch") != std::string::npos || l.find("systin") != std::string::npos ||
			l.find("cputin") != std::string::npos || l.find("auxtin") != std::string::npos ||
			l.find("motherboard") != std::string::npos || l.find("mb") != std::string::npos ||
			l.find("acpi") != std::string::npos)
		{
			return SensorCategory::Motherboard;
		}

		// If device path looks like pci and has "nvme" or "ata" treat as storage
		if (d.find("nvme") != std::string::npos || d.find("/ata") != std::string::npos)
		{
			return SensorCategory::Storage;
		}

		// fallback: sensors named core/package on CPU hwmon often have cpu in path
		if (d.find("/cpu") != std::string::npos)
		{
			return SensorCategory::CPU;
		}

		return SensorCategory::Other;
	}

	std::string HwmonProvider::makeDisplayName(const std::string& chip, const std::string& label)
	{
		if (!label.empty() && label != chip)
		{
			return chip + " - " + label;
		}
		return chip;
	}

	std::vector<std::shared_ptr<Sensor>> HwmonProvider::discover()
	{
		std::vector<std::shared_ptr<Sensor>> out;
		const fs::path base("/sys/class/hwmon");
		std::error_code ec;
		if (!fs::exists(base, ec))
		{
			Logger::instance().warn("hwmon: /sys/class/hwmon not available");
			return out;
		}

		std::set<std::string> seenIds;
		for (const auto& entry : fs::directory_iterator(base, ec))
		{
			if (ec)
			{
				break;
			}
			if (!entry.is_directory(ec))
			{
				continue;
			}
			const std::string hwmonPath = entry.path().string();
			const std::string hwmonName = entry.path().filename().string();

			std::string chip = readFile(hwmonPath + "/name");
			if (chip.empty())
			{
				chip = hwmonName;
			}

			// resolve device path for classification
			std::string devicePath;
			{
				std::error_code e2;
				auto p = fs::canonical(entry.path() / "device", e2);
				if (!e2)
				{
					devicePath = p.string();
				}
				else
				{
					devicePath = hwmonPath;
				}
			}

			// find temp*_input
			for (const auto& f : fs::directory_iterator(entry.path(), ec))
			{
				if (ec)
				{
					ec.clear(); continue;
				}
				const std::string fn = f.path().filename().string();
				if (fn.size() < 11)
				{
					continue;
				}
				if (fn.rfind("temp", 0) != 0)
				{
					continue;
				}
				if (fn.find("_input") == std::string::npos)
				{
					continue;
				}
				// extract index: temp1_input
				std::string idx;
				for (size_t i = 4; i < fn.size(); ++i)
				{
					if (std::isdigit(static_cast<unsigned char>(fn[i])))
					{
						idx.push_back(fn[i]);
					}
					else
					{
						break;
					}
				}
				if (idx.empty())
				{
					continue;
				}
				std::string labelPath = hwmonPath + "/temp" + idx + "_label";
				std::string label = readFile(labelPath);
				if (label.empty())
				{
					label = "temp" + idx;
				}

				std::string inputPath = f.path().string();
				std::string id = "hwmon:" + chip + ":" + hwmonName + ":temp" + idx;
				// avoid duplicates
				if (!seenIds.insert(id).second)
				{
					continue;
				}

				SensorCategory cat = classify(chip, label, devicePath);
				std::string display = makeDisplayName(chip, label);
				auto sensor = std::make_shared<Sensor>(id, display, cat, "hwmon");
				// default thresholds by category
				if (cat == SensorCategory::CPU)
				{
					sensor->setThresholds(80.0, 95.0);
				}
				else if (cat == SensorCategory::GPU)
				{
					sensor->setThresholds(80.0, 95.0);
				}
				else if (cat == SensorCategory::Storage)
				{
					sensor->setThresholds(60.0, 75.0);
				}
				else
				{
					sensor->setThresholds(80.0, 95.0);
				}

				HwmonTemp ht;
				ht.id = id;
				ht.inputPath = inputPath;
				ht.label = label;
				ht.chipName = chip;
				ht.category = cat;
				ht.sensor = sensor;
				temps_.push_back(ht);
				out.push_back(sensor);
			}
		}

		// sort for stable display
		std::sort(out.begin(), out.end(), [](auto& a, auto& b)
		{
			if (a->category() != b->category())
			{
				return static_cast<int>(a->category()) < static_cast<int>(b->category());
			}
			return a->displayName() < b->displayName();
		});

		discovered_ = true;
		Logger::instance().info("hwmon: discovered " + std::to_string(out.size()) + " temperature inputs");
		return out;
	}

	void HwmonProvider::poll()
	{
		if (!discovered_)
		{
			return;
		}
		for (auto& t : temps_)
		{
			if (!t.sensor)
			{
				continue;
			}
			auto v = readTempC(t.inputPath);
			if (v.has_value())
			{
				t.sensor->update(*v, true);
			}
			else
			{
				t.sensor->update(0.0, false);
			}
		}
	}
}
