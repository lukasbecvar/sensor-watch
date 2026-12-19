// config parsing, validation and serialization
#include <gtest/gtest.h>
#include "sensorwatch/config/config.h"

using namespace sensorwatch;

TEST(ConfigTest, DefaultsAreSane)
{
	AppConfig cfg = Config::defaults();
	EXPECT_EQ(cfg.refreshIntervalMs, 2000);
	EXPECT_EQ(cfg.historyMinutesDefault, 15);
	EXPECT_TRUE(cfg.enableNotifications);
	EXPECT_DOUBLE_EQ(cfg.warningTempC, 90.0);
}

TEST(ConfigTest, WarningTempParsedClampedAndSaved)
{
	EXPECT_DOUBLE_EQ(Config::parse("[app]\nwarning_temp_c = 85\n").warningTempC, 85.0);
	EXPECT_DOUBLE_EQ(Config::parse("[app]\nwarning_temp_c = 5\n").warningTempC, kWarningTempMinC);
	EXPECT_DOUBLE_EQ(Config::parse("[app]\nwarning_temp_c = 500\n").warningTempC, kWarningTempMaxC);
	AppConfig cfg;
	cfg.warningTempC = 77.0;
	EXPECT_DOUBLE_EQ(Config::parse(Config::serialize(cfg)).warningTempC, 77.0);
}

TEST(ConfigTest, ParseBasicValues)
{
	std::string text = R"(
[app]
refresh_interval_ms = 5000
theme = "dark"
start_minimized = true
enable_notifications = false
log_level = "DEBUG"
history_minutes_default = 30
)";
	AppConfig cfg = Config::parse(text);
	EXPECT_EQ(cfg.refreshIntervalMs, 5000);
	EXPECT_EQ(cfg.theme, "dark");
	EXPECT_TRUE(cfg.startMinimized);
	EXPECT_FALSE(cfg.enableNotifications);
	EXPECT_EQ(cfg.logLevel, "DEBUG");
	EXPECT_EQ(cfg.historyMinutesDefault, 30);
}

TEST(ConfigTest, HistoryAllTimeIsAccepted)
{
	AppConfig cfg = Config::parse("[app]\nhistory_minutes_default = 0\n");
	EXPECT_EQ(cfg.historyMinutesDefault, 0);
	EXPECT_EQ(Config::parse("[app]\nhistory_minutes_default = 180\n").historyMinutesDefault, 180);
	EXPECT_EQ(Config::parse("[app]\nhistory_minutes_default = 720\n").historyMinutesDefault, 720);
	AppConfig bad = Config::parse("[app]\nhistory_minutes_default = 7\n");
	EXPECT_EQ(bad.historyMinutesDefault, 15);
}

TEST(ConfigTest, ParseSensorTable)
{
	std::string text = R"(
[sensors."hwmon:k10temp:temp1"]
visible = false
display_name = "CPU Package"
warning = 75
critical = 90
alarm_enabled = true
order = 2
)";
	AppConfig cfg = Config::parse(text);
	ASSERT_EQ(cfg.sensors.count("hwmon:k10temp:temp1"), 1u);
	auto sc = cfg.sensors["hwmon:k10temp:temp1"];
	EXPECT_FALSE(sc.visible);
	EXPECT_EQ(sc.displayName, "CPU Package");
	ASSERT_TRUE(sc.warningThreshold.has_value());
	EXPECT_DOUBLE_EQ(*sc.warningThreshold, 75.0);
	ASSERT_TRUE(sc.criticalThreshold.has_value());
	EXPECT_DOUBLE_EQ(*sc.criticalThreshold, 90.0);
	EXPECT_TRUE(sc.alarmEnabled);
	EXPECT_EQ(sc.order, 2);
}

TEST(ConfigTest, MalformedDoesNotCrashAndUsesDefaults)
{
	std::string text = "this is not = [valid toml but our parser should be tolerant\n[app\nrefresh_interval_ms = nope";
	AppConfig cfg = Config::parse(text);
	// should fall back/default for invalid int
	EXPECT_GE(cfg.refreshIntervalMs, 100);
	EXPECT_LE(cfg.refreshIntervalMs, 60000);
}

TEST(ConfigTest, SerializeRoundTrip)
{
	AppConfig cfg = Config::defaults();
	cfg.refreshIntervalMs = 1000;
	cfg.historyMinutesDefault = 60;
	SensorConfig sc;
	sc.visible = true;
	sc.displayName = "CPU";
	sc.warningThreshold = 80.0;
	sc.criticalThreshold = 95.0;
	sc.alarmEnabled = true;
	sc.order = 1;
	cfg.sensors["hwmon:test:temp1"] = sc;

	std::string s = Config::serialize(cfg);
	AppConfig cfg2 = Config::parse(s);
	EXPECT_EQ(cfg2.refreshIntervalMs, 1000);
	EXPECT_EQ(cfg2.historyMinutesDefault, 60);
	ASSERT_EQ(cfg2.sensors.count("hwmon:test:temp1"), 1u);
	EXPECT_EQ(cfg2.sensors["hwmon:test:temp1"].displayName, "CPU");
}
