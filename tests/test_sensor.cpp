// sensor value tracking, status thresholds and availability
#include <gtest/gtest.h>
#include "sensorwatch/sensors/sensor.h"

using namespace sensorwatch;

TEST(SensorTest, MinMaxTracking)
{
	Sensor s("id1", "CPU", SensorCategory::CPU, "hwmon");
	s.update(50.0, true);
	s.update(40.0, true);
	s.update(70.0, true);
	EXPECT_DOUBLE_EQ(s.current(), 70.0);
	EXPECT_DOUBLE_EQ(s.minValue(), 40.0);
	EXPECT_DOUBLE_EQ(s.maxValue(), 70.0);
}

TEST(SensorTest, StatusThresholds)
{
	Sensor s("id2", "CPU", SensorCategory::CPU, "hwmon");
	s.setThresholds(80.0, 95.0);
	s.update(50.0, true);
	EXPECT_EQ(s.status(), SensorStatus::Normal);
	s.update(81.0, true);
	EXPECT_EQ(s.status(), SensorStatus::Warning);
	s.update(96.0, true);
	EXPECT_EQ(s.status(), SensorStatus::Critical);
}

TEST(SensorTest, ResetMinMax)
{
	Sensor s("id3", "CPU", SensorCategory::CPU, "hwmon");
	s.update(50.0, true);
	s.update(70.0, true);
	s.resetMinMax();
	EXPECT_DOUBLE_EQ(s.minValue(), 70.0);
	EXPECT_DOUBLE_EQ(s.maxValue(), 70.0);
}

TEST(SensorTest, InvalidReadingMarksUnavailable)
{
	Sensor s("id4", "CPU", SensorCategory::CPU, "hwmon");
	s.update(50.0, true);
	EXPECT_TRUE(s.available());
	s.update(0.0, false);
	EXPECT_FALSE(s.available());
	EXPECT_EQ(s.status(), SensorStatus::Unavailable);
	// min/max preserved
	EXPECT_DOUBLE_EQ(s.maxValue(), 50.0);
}
