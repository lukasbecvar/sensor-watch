#pragma once
#include <string>
#include <cstdint>
#include <optional>
#include <chrono>
#include <mutex>
#include <atomic>

namespace sensorwatch
{
	enum class SensorCategory
	{
		CPU,
		GPU,
		Storage,
		Motherboard,
		Other
	};

	enum class SensorStatus
	{
		Normal,
		Warning,
		Critical,
		Unavailable
	};

	struct SensorReading
	{
		double valueC = 0.0;
		bool valid = false;
		std::chrono::steady_clock::time_point timestamp{};
	};

	struct SensorConfig
	{
		bool visible = true;
		std::string displayName;
		std::optional<double> warningThreshold;
		std::optional<double> criticalThreshold;
		bool alarmEnabled = true;
		int order = 0;
	};

	class Sensor
	{
		public:
			Sensor(std::string id, std::string name, SensorCategory category, std::string source);
			const std::string& id() const { return id_; }
			const std::string& name() const { return name_; }
			const std::string& source() const { return source_; }
			SensorCategory category() const { return category_; }
			void setDisplayName(std::string n);
			std::string displayName() const;
			void update(double valueC, bool valid);
			SensorReading reading() const;
			double current() const;
			double minValue() const;
			double maxValue() const;
			bool hasValue() const;
			bool available() const;
			std::chrono::steady_clock::time_point lastUpdate() const;
			void resetMinMax();
			SensorStatus status() const;
			void setThresholds(std::optional<double> warn, std::optional<double> crit);
			std::optional<double> warningThreshold() const;
			std::optional<double> criticalThreshold() const;
			void setVisible(bool v);
			bool visible() const;
			void setAlarmEnabled(bool v);
			bool alarmEnabled() const;
			void setOrder(int o);
			int order() const;
			SensorConfig config() const;
			void applyConfig(const SensorConfig& cfg);
			static const char* categoryName(SensorCategory c);
			static const char* statusName(SensorStatus s);

		private:
			std::string id_;
			std::string name_;
			std::string displayName_;
			SensorCategory category_;
			std::string source_;
			mutable std::mutex mu_;
			double current_ = 0.0;
			double min_ = 0.0;
			double max_ = 0.0;
			bool hasValue_ = false;
			bool available_ = false;
			std::chrono::steady_clock::time_point lastUpdate_{};
			std::optional<double> warn_;
			std::optional<double> crit_;
			bool visible_ = true;
			bool alarmEnabled_ = true;
			int order_ = 0;
	};
}
