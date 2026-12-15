#include "sensorwatch/sensors/sensor.h"
#include <limits>
#include <utility>

namespace sensorwatch
{
	Sensor::Sensor(std::string id, std::string name, SensorCategory category, std::string source): id_(std::move(id)), name_(std::move(name)), displayName_(name_), category_(category), source_(std::move(source)) {}

	void Sensor::setDisplayName(std::string n)
	{
		std::lock_guard<std::mutex> lock(mu_);
		displayName_ = std::move(n);
	}

	std::string Sensor::displayName() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		return displayName_.empty() ? name_ : displayName_;
	}

	void Sensor::update(double valueC, bool valid)
	{
		std::lock_guard<std::mutex> lock(mu_);
		lastUpdate_ = std::chrono::steady_clock::now();
		if (!valid)
		{
			available_ = false;
			return;
		}
		current_ = valueC;
		available_ = true;
		if (!hasValue_)
		{
			min_ = valueC;
			max_ = valueC;
			hasValue_ = true;
		}
		else
		{
			if (valueC < min_)
			{
				min_ = valueC;
			}
			if (valueC > max_)
			{
				max_ = valueC;
			}
		}
	}

	SensorReading Sensor::reading() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		return SensorReading{current_, available_, lastUpdate_};
	}

	double Sensor::current() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		return current_;
	}

	double Sensor::minValue() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		return hasValue_ ? min_ : 0.0;
	}

	double Sensor::maxValue() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		return hasValue_ ? max_ : 0.0;
	}

	bool Sensor::hasValue() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		return hasValue_;
	}

	bool Sensor::available() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		return available_;
	}

	std::chrono::steady_clock::time_point Sensor::lastUpdate() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		return lastUpdate_;
	}

	void Sensor::resetMinMax()
	{
		std::lock_guard<std::mutex> lock(mu_);
		if (hasValue_ && available_)
		{
			min_ = current_;
			max_ = current_;
		}
		else
		{
			hasValue_ = false;
			min_ = 0.0;
			max_ = 0.0;
		}
	}

	SensorStatus Sensor::status() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		if (!available_ || !hasValue_) return SensorStatus::Unavailable;
		if (crit_.has_value() && current_ >= *crit_) return SensorStatus::Critical;
		if (warn_.has_value() && current_ >= *warn_) return SensorStatus::Warning;
		return SensorStatus::Normal;
	}

	void Sensor::setThresholds(std::optional<double> warn, std::optional<double> crit)
	{
		std::lock_guard<std::mutex> lock(mu_);
		warn_ = warn;
		crit_ = crit;
	}

	std::optional<double> Sensor::warningThreshold() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		return warn_;
	}

	std::optional<double> Sensor::criticalThreshold() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		return crit_;
	}

	void Sensor::setVisible(bool v)
	{
		std::lock_guard<std::mutex> lock(mu_); visible_ = v;
	}

	bool Sensor::visible() const
	{
		std::lock_guard<std::mutex> lock(mu_); return visible_;
	}

	void Sensor::setAlarmEnabled(bool v)
	{
		std::lock_guard<std::mutex> lock(mu_); alarmEnabled_ = v;
	}

	bool Sensor::alarmEnabled() const
	{
		std::lock_guard<std::mutex> lock(mu_); return alarmEnabled_;
	}

	void Sensor::setOrder(int o)
	{
		std::lock_guard<std::mutex> lock(mu_); order_ = o;
	}

	int Sensor::order() const
	{
		std::lock_guard<std::mutex> lock(mu_); return order_;
	}

	SensorConfig Sensor::config() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		SensorConfig c;
		c.visible = visible_;
		c.displayName = displayName_;
		c.warningThreshold = warn_;
		c.criticalThreshold = crit_;
		c.alarmEnabled = alarmEnabled_;
		c.order = order_;
		return c;
	}

	void Sensor::applyConfig(const SensorConfig& cfg)
	{
		std::lock_guard<std::mutex> lock(mu_);
		visible_ = cfg.visible;
		if (!cfg.displayName.empty())
		{
			displayName_ = cfg.displayName;
		}
		warn_ = cfg.warningThreshold;
		crit_ = cfg.criticalThreshold;
		alarmEnabled_ = cfg.alarmEnabled;
		order_ = cfg.order;
	}

	const char* Sensor::categoryName(SensorCategory c)
	{
		switch (c)
		{
			case SensorCategory::CPU: return "CPU";
			case SensorCategory::GPU: return "GPU";
			case SensorCategory::Storage: return "Storage";
			case SensorCategory::Motherboard: return "Motherboard";
			case SensorCategory::Other: return "Other";
		}
		return "Other";
	}

	const char* Sensor::statusName(SensorStatus s)
	{
		switch (s)
		{
			case SensorStatus::Normal: return "Normal";
			case SensorStatus::Warning: return "Warning";
			case SensorStatus::Critical: return "Critical";
			case SensorStatus::Unavailable: return "Unavailable";
		}
		return "Unavailable";
	}
}
