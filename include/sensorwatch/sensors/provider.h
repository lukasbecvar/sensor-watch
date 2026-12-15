#pragma once
#include "sensorwatch/sensors/sensor.h"
#include <memory>
#include <vector>

namespace sensorwatch
{
	class ISensorProvider
	{
		public:
			virtual ~ISensorProvider() = default;
			virtual std::string name() const = 0;
			virtual std::vector<std::shared_ptr<Sensor>> discover() = 0;
			virtual void poll() {}
	};
}
