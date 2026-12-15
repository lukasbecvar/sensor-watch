#include "sensorwatch/sensors/nvml_provider.h"
#include "sensorwatch/logging/logger.h"
#include <dlfcn.h>
#include <cstring>

namespace sensorwatch
{
	// NVML constants
	static constexpr int NVML_TEMPERATURE_GPU = 0;
	static constexpr int NVML_SUCCESS = 0;

	// NVML temperature sensors (nvmlTemperatureSensors_t)
	static constexpr int NVML_TEMPERATURE_SENSOR_GPU = 0;

	NvmlProvider::NvmlProvider() = default;
	NvmlProvider::~NvmlProvider() { unload(); }

	bool NvmlProvider::load()
	{
		if (attempted_) return available_;
		attempted_ = true;

		const char* candidates[] = {"libnvidia-ml.so.1", "libnvidia-ml.so"};
		for (const char* c : candidates) {
			lib_ = dlopen(c, RTLD_NOW | RTLD_LOCAL);
			if (lib_)
			{
				Logger::instance().info(std::string("NVML: loaded ") + c);
				break;
			}
		}
		if (!lib_)
		{
			Logger::instance().info("NVML: NVIDIA Management Library not available (this is normal on non-NVIDIA systems)");
			return false;
		}

		auto sym = [&](const char* name) -> void* { return dlsym(lib_, name); };
		nvmlInit_v2_ = reinterpret_cast<decltype(nvmlInit_v2_)>(sym("nvmlInit_v2"));
		nvmlShutdown_ = reinterpret_cast<decltype(nvmlShutdown_)>(sym("nvmlShutdown"));
		nvmlDeviceGetCount_v2_ = reinterpret_cast<decltype(nvmlDeviceGetCount_v2_)>(sym("nvmlDeviceGetCount_v2"));
		nvmlDeviceGetHandleByIndex_v2_ = reinterpret_cast<decltype(nvmlDeviceGetHandleByIndex_v2_)>(sym("nvmlDeviceGetHandleByIndex_v2"));
		nvmlDeviceGetName_ = reinterpret_cast<decltype(nvmlDeviceGetName_)>(sym("nvmlDeviceGetName"));
		nvmlDeviceGetTemperature_ = reinterpret_cast<decltype(nvmlDeviceGetTemperature_)>(sym("nvmlDeviceGetTemperature"));
		nvmlDeviceGetTemperatureV_ = reinterpret_cast<decltype(nvmlDeviceGetTemperatureV_)>(sym("nvmlDeviceGetTemperatureV"));

		if (!nvmlInit_v2_ || !nvmlShutdown_ || !nvmlDeviceGetCount_v2_ || !nvmlDeviceGetHandleByIndex_v2_ || !nvmlDeviceGetTemperature_)
		{
			Logger::instance().warn("NVML: required symbols missing; disabling NVML provider");
			unload();
			return false;
		}

		if (nvmlInit_v2_() != NVML_SUCCESS)
		{
			Logger::instance().warn("NVML: nvmlInit_v2 failed; disabling NVML provider");
			unload();
			return false;
		}

		available_ = true;
		return true;
	}

	void NvmlProvider::unload()
	{
		if (available_ && nvmlShutdown_)
		{
			nvmlShutdown_();
		}
		available_ = false;
		if (lib_)
		{
			dlclose(lib_);
			lib_ = nullptr;
		}
		nvmlInit_v2_ = nullptr;
		nvmlShutdown_ = nullptr;
		nvmlDeviceGetCount_v2_ = nullptr;
		nvmlDeviceGetHandleByIndex_v2_ = nullptr;
		nvmlDeviceGetName_ = nullptr;
		nvmlDeviceGetTemperature_ = nullptr;
		nvmlDeviceGetTemperatureV_ = nullptr;
	}

	std::vector<std::shared_ptr<Sensor>> NvmlProvider::discover()
	{
		std::vector<std::shared_ptr<Sensor>> out;
		if (!load())
		{
			return out;
		}

		unsigned int count = 0;
		if (nvmlDeviceGetCount_v2_(&count) != NVML_SUCCESS || count == 0)
		{
			Logger::instance().info("NVML: no NVIDIA GPUs found");
			return out;
		}

		for (unsigned int i = 0; i < count; ++i)
		{
			nvmlDevice_t dev = nullptr;
			if (nvmlDeviceGetHandleByIndex_v2_(i, &dev) != NVML_SUCCESS || !dev)
			{
				continue;
			}
			char nameBuf[96] = {0};
			if (nvmlDeviceGetName_)
			{
				nvmlDeviceGetName_(dev, nameBuf, sizeof(nameBuf));
			}
			std::string gpuName = nameBuf[0] ? std::string(nameBuf) : ("NVIDIA GPU " + std::to_string(i));
			Gpu g;
			g.device = dev;
			g.name = gpuName;
			g.id = "nvml:gpu" + std::to_string(i);

			auto tempSensor = std::make_shared<Sensor>(g.id + ":temp", gpuName + " - GPU Temp", SensorCategory::GPU, "nvml");
			tempSensor->setThresholds(80.0, 95.0);
			g.tempSensor = tempSensor;
			out.push_back(tempSensor);
			gpus_.push_back(g);
			Logger::instance().info("NVML: found GPU '" + gpuName + "'");
		}
		return out;
	}

	void NvmlProvider::poll()
	{
		if (!available_) return;
		for (auto& g : gpus_)
		{
			if (!g.device || !g.tempSensor)
			{
				continue;
			}
			unsigned int temp = 0;
			if (nvmlDeviceGetTemperature_ && nvmlDeviceGetTemperature_(g.device, NVML_TEMPERATURE_GPU, &temp) == NVML_SUCCESS)
			{
				double v = static_cast<double>(temp);
				if (v > 0.0 && v < 200.0)
				{
					g.tempSensor->update(v, true);
					continue;
				}
			}
			g.tempSensor->update(0.0, false);
		}
	}
}
