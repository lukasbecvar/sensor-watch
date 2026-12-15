#pragma once
#include "sensorwatch/sensors/provider.h"
#include <vector>
#include <string>

namespace sensorwatch
{
	class StorageProvider : public ISensorProvider
	{
		public:
			std::string name() const override { return "storage"; }
			std::vector<std::shared_ptr<Sensor>> discover() override;
			void poll() override;

		private:
			struct Item
			{
				std::string id;
				std::string tempPath;
				std::shared_ptr<Sensor> sensor;
			};
			std::vector<Item> items_;
			bool discovered_ = false;
			static std::string readFile(const std::string& path);
			static std::optional<double> readTempMilliC(const std::string& path);
	};
}
