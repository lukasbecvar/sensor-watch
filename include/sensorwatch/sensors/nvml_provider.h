#pragma once
#include "sensorwatch/sensors/provider.h"
#include <vector>
#include <string>

namespace sensorwatch
{
	class NvmlProvider : public ISensorProvider
	{
		public:
			NvmlProvider();
			~NvmlProvider() override;
			std::string name() const override { return "nvml"; }
			std::vector<std::shared_ptr<Sensor>> discover() override;
			void poll() override;

		private:
			struct Gpu
			{
				void* device = nullptr; // nvmlDevice_t
				std::string name;
				std::string id;
				std::shared_ptr<Sensor> tempSensor;
				std::shared_ptr<Sensor> hotspotSensor; // may be null
				std::shared_ptr<Sensor> memSensor; // may be null
			};

			bool load();
			void unload();
			void* lib_ = nullptr;
			bool attempted_ = false;
			bool available_ = false;
			using nvmlReturn_t = int;
			using nvmlDevice_t = void*;
			nvmlReturn_t (*nvmlInit_v2_)() = nullptr;
			nvmlReturn_t (*nvmlShutdown_)() = nullptr;
			nvmlReturn_t (*nvmlDeviceGetCount_v2_)(unsigned int*) = nullptr;
			nvmlReturn_t (*nvmlDeviceGetHandleByIndex_v2_)(unsigned int, nvmlDevice_t*) = nullptr;
			nvmlReturn_t (*nvmlDeviceGetName_)(nvmlDevice_t, char*, unsigned int) = nullptr;
			nvmlReturn_t (*nvmlDeviceGetTemperature_)(nvmlDevice_t, int, unsigned int*) = nullptr;
			nvmlReturn_t (*nvmlDeviceGetTemperatureV_)(nvmlDevice_t, int /*sensorType*/, int* temp) = nullptr; // optional
			std::vector<Gpu> gpus_;
	};
}
