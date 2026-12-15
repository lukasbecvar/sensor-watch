#include "sensorwatch/sensors/sensor_manager.h"
#include "sensorwatch/logging/logger.h"
#include <algorithm>

namespace sensorwatch
{
	void SensorManager::addProvider(std::unique_ptr<ISensorProvider> provider)
	{
		std::lock_guard<std::mutex> lock(mu_);
		providers_.push_back(std::move(provider));
	}

	void SensorManager::mergeDiscovered(const std::vector<std::shared_ptr<Sensor>>& newly)
	{
		for (auto& s : newly)
		{
			if (!s)
			{
				continue;
			}
			bool found = false;
			for (auto& existing : sensors_)
			{
				if (existing && existing->id() == s->id())
				{
					found = true;
					break;
				}
			}
			if (!found)
			{
				sensors_.push_back(s);
			}
		}
	}

	size_t SensorManager::discover()
	{
		std::vector<std::unique_ptr<ISensorProvider>*> ptrs;
		{
			std::lock_guard<std::mutex> lock(mu_);
			for (auto& p : providers_) ptrs.push_back(&p);
		}
		std::vector<std::shared_ptr<Sensor>> discovered;
		for (auto* pp : ptrs)
		{
			auto& p = *pp;
			try
			{
				auto v = p->discover();
				discovered.insert(discovered.end(), v.begin(), v.end());
				Logger::instance().info("Sensor provider '" + p->name() + "' discovered " + std::to_string(v.size()) + " sensors");
			}
			catch (const std::exception& e)
			{
				Logger::instance().error("Sensor provider '" + p->name() + "' discovery error: " + e.what());
			}
			catch (...)
			{
				Logger::instance().error("Sensor provider '" + p->name() + "' discovery unknown error");
			}
		}
		std::lock_guard<std::mutex> lock(mu_);
		mergeDiscovered(discovered);
		int next = 0;
		for (auto& s : sensors_)
		{
			if (s->order() == 0)
			{
				s->setOrder(++next);
			}
			else
			{
				next = std::max(next, s->order());
			}
		}
		return sensors_.size();
	}

	void SensorManager::poll()
	{
		std::vector<ISensorProvider*> ptrs;
		std::vector<std::shared_ptr<Sensor>> sensors;
		{
			std::lock_guard<std::mutex> lock(mu_);
			for (auto& p : providers_) ptrs.push_back(p.get());
			sensors = sensors_;
		}
		for (auto* p : ptrs)
		{
			try
			{
				p->poll();
			}
			catch (const std::exception& e)
			{
				Logger::instance().warn(std::string("Provider poll error (") + p->name() + "): " + e.what());
			}
			catch (...)
			{
				Logger::instance().warn(std::string("Provider poll unknown error (") + p->name() + ")");
			}
		}
		(void)sensors;
	}

	std::vector<std::shared_ptr<Sensor>> SensorManager::all() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		return sensors_;
	}

	std::vector<std::shared_ptr<Sensor>> SensorManager::byCategory(SensorCategory cat) const
	{
		std::lock_guard<std::mutex> lock(mu_);
		std::vector<std::shared_ptr<Sensor>> out;
		for (auto& s : sensors_)
		{
			if (s && s->category() == cat)
			{
				out.push_back(s);
			}
		}
		std::sort(out.begin(), out.end(), [](auto& a, auto& b)
		{
			if (a->order() != b->order())
			{
				return a->order() < b->order();
			}
			return a->displayName() < b->displayName();
		});
		return out;
	}

	std::shared_ptr<Sensor> SensorManager::findById(const std::string& id) const
	{
		std::lock_guard<std::mutex> lock(mu_);
		for (auto& s : sensors_) if (s && s->id() == id) return s;
		return nullptr;
	}

	void SensorManager::resetMinMaxAll()
	{
		std::lock_guard<std::mutex> lock(mu_);
		for (auto& s : sensors_) if (s) s->resetMinMax();
	}

	void SensorManager::applyConfigs(const std::map<std::string, SensorConfig>& configs)
	{
		std::lock_guard<std::mutex> lock(mu_);
		for (auto& s : sensors_)
		{
			if (!s) continue;
			auto it = configs.find(s->id());
			if (it != configs.end()) s->applyConfig(it->second);
		}
	}

	std::map<std::string, SensorConfig> SensorManager::collectConfigs() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		std::map<std::string, SensorConfig> out;
		for (auto& s : sensors_)
		{
			if (!s) continue;
			out[s->id()] = s->config();
		}
		return out;
	}
}
