#pragma once
#include "sensorwatch/sensors/provider.h"
#include <map>
#include <string>
#include <vector>

namespace sensorwatch
{
	class HwmonProvider : public ISensorProvider
	{
		public:
			std::string name() const override { return "hwmon"; }
			std::vector<std::shared_ptr<Sensor>> discover() override;
			void poll() override;

		private:
			struct HwmonTemp
			{
				std::string id;
				std::string inputPath;
				std::string label;
				std::string chipName;
				SensorCategory category = SensorCategory::Other;
				std::shared_ptr<Sensor> sensor;
			};
			static std::string readFile(const std::string& path);
			static std::string trim(const std::string& s);
			static std::optional<double> readTempC(const std::string& path);
			static SensorCategory classify(const std::string& chip, const std::string& label, const std::string& devicePath);
			static std::string makeDisplayName(const std::string& chip, const std::string& label);
			std::vector<HwmonTemp> temps_;
			bool discovered_ = false;
	};
}
