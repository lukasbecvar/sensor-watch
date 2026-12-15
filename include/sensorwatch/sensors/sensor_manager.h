#pragma once
#include "sensorwatch/sensors/provider.h"
#include <memory>
#include <vector>
#include <mutex>
#include <functional>
#include <map>

namespace sensorwatch
{
	class SensorManager
	{
		public:
			void addProvider(std::unique_ptr<ISensorProvider> provider);
			size_t discover();
			void poll();
			std::vector<std::shared_ptr<Sensor>> all() const;
			std::vector<std::shared_ptr<Sensor>> byCategory(SensorCategory cat) const;
			std::shared_ptr<Sensor> findById(const std::string& id) const;
			void resetMinMaxAll();
			void applyConfigs(const std::map<std::string, SensorConfig>& configs);
			std::map<std::string, SensorConfig> collectConfigs() const;

		private:
			void mergeDiscovered(const std::vector<std::shared_ptr<Sensor>>& newly);
			mutable std::mutex mu_;
			std::vector<std::unique_ptr<ISensorProvider>> providers_;
			std::vector<std::shared_ptr<Sensor>> sensors_;
	};
}
