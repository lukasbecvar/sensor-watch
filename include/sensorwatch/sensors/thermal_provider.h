#pragma once
#include "sensorwatch/sensors/provider.h"
#include <vector>
#include <string>

namespace sensorwatch
{
	class ThermalZoneProvider : public ISensorProvider
	{
		public:
			std::string name() const override { return "thermal_zone"; }
			std::vector<std::shared_ptr<Sensor>> discover() override;
			void poll() override;

		private:
			struct Zone
			{
				std::string id;
				std::string type;
				std::string tempPath;
				std::shared_ptr<Sensor> sensor;
			};
			std::vector<Zone> zones_;
			bool discovered_ = false;
			static std::string readFile(const std::string& path);
			static std::optional<double> readTempC(const std::string& path);
			static SensorCategory classify(const std::string& type);
	};
}
