#include "sensorwatch/alarms/alarm_manager.h"
#include "sensorwatch/logging/logger.h"
#include <sstream>
#include <iomanip>

namespace sensorwatch
{
	AlarmManager::AlarmManager(NotificationService* notifier) : notifier_(notifier) {}
	bool AlarmManager::shouldNotify(const std::string& key, std::chrono::steady_clock::time_point now)
	{
		auto it = states_.find(key);
		if (it == states_.end())
		{
			return true;
		}
		auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(now - it->second.lastNotified).count();
		return elapsed >= cooldownSeconds_;
	}

	void AlarmManager::evaluate(const std::shared_ptr<Sensor>& sensor)
	{
		if (!sensor)
		{
			return;
		}
		if (!enabled_ || !sensor->alarmEnabled() || !sensor->visible())
		{
			// if disabled, clear active state silently
			std::lock_guard<std::mutex> lock(mu_);
			states_[sensor->id()].level = AlarmLevel::None;
			states_[sensor->id()].active = false;
			return;
		}

		const auto st = sensor->status();
		const double v = sensor->current();
		const std::string name = sensor->displayName();
		const std::string id = sensor->id();
		const auto now = std::chrono::steady_clock::now();
		AlarmLevel newLevel = AlarmLevel::None;
		if (st == SensorStatus::Critical)
		{
			newLevel = AlarmLevel::Critical;
		}
		else if (st == SensorStatus::Warning)
		{
			newLevel = AlarmLevel::Warning;
		}

		std::lock_guard<std::mutex> lock(mu_);
		auto& state = states_[id];
		const AlarmLevel prev = state.level;

		if (newLevel == AlarmLevel::None)
		{
			if (state.active)
			{
				state.active = false;
				state.level = AlarmLevel::None;
				state.lastNotified = now;
				AlarmEvent ev{id, name, AlarmLevel::None, v, true};
				events_.push_back(ev);
				if (events_.size() > 200)
				{
					events_.erase(events_.begin());
				}
				Logger::instance().info("Alarm recovery: " + name + " = " + std::to_string(v) + " C");
				if (notifier_)
				{
					notifier_->notify("SensorWatch - Temperature recovered", name + " returned to normal (" + std::to_string(static_cast<int>(v)) + " °C)", "normal");
				}
			}
			return;
		}

		bool escalate = (newLevel == AlarmLevel::Critical && prev != AlarmLevel::Critical);
		bool newAlarm = (!state.active && newLevel != AlarmLevel::None);
		bool remind = (state.active && shouldNotify(id, now) && newLevel == prev);
		if (newAlarm || escalate || remind)
		{
			state.active = true;
			state.level = newLevel;
			state.lastNotified = now;
			std::ostringstream ss;
			ss << name << " is " << (newLevel == AlarmLevel::Critical ? "CRITICAL" : "HIGH") << ": " << std::fixed << std::setprecision(1) << v << " °C";
			std::string msg = ss.str();
			AlarmEvent ev{id, name, newLevel, v, false};
			events_.push_back(ev);
			if (events_.size() > 200)
			{
				events_.erase(events_.begin());
			}
			if (newLevel == AlarmLevel::Critical)
			{
				Logger::instance().error("Alarm: " + msg);
			}
			else
			{
				Logger::instance().warn("Alarm: " + msg);
			}
			if (notifier_)
			{
				std::string title = (newLevel == AlarmLevel::Critical) ? "SensorWatch - Critical temperature" : "SensorWatch - High temperature";
				std::string urgency = (newLevel == AlarmLevel::Critical) ? "critical" : "normal";
				notifier_->notify(title, msg, urgency);
			}
		}
		else
		{
			state.level = newLevel;
			state.active = true;
		}
	}

	AlarmLevel AlarmManager::levelFor(const std::string& sensorId) const
	{
		std::lock_guard<std::mutex> lock(mu_);
		auto it = states_.find(sensorId);
		if (it == states_.end())
		{
			return AlarmLevel::None;
		}
		return it->second.level;
	}

	std::vector<AlarmManager::AlarmEvent> AlarmManager::recentEvents(size_t max) const
	{
		std::lock_guard<std::mutex> lock(mu_);
		if (events_.size() <= max)
		{
			return events_;
		}
		return std::vector<AlarmEvent>(events_.end() - static_cast<long>(max), events_.end());
	}
}
