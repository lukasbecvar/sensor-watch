// alarm triggering, cooldown and recovery notifications
#include <gtest/gtest.h>
#include "sensorwatch/alarms/alarm_manager.h"
#include "sensorwatch/sensors/sensor.h"

using namespace sensorwatch;

class FakeNotifier: public NotificationService
{
	public:
		FakeNotifier(): NotificationService(nullptr) {}
		void notify(const std::string& title, const std::string& body, const std::string& urgency = "normal")
		{
			(void)urgency;
			titles.push_back(title);
			bodies.push_back(body);
		}
		std::vector<std::string> titles;
		std::vector<std::string> bodies;
};

TEST(AlarmTest, TriggersOnWarningAndCritical)
{
	FakeNotifier notifier;
	AlarmManager alarms(&notifier);
	alarms.setCooldownSeconds(0);

	auto s = std::make_shared<Sensor>("t1", "Test", SensorCategory::CPU, "test");
	s->setThresholds(80.0, 90.0);
	s->update(70.0, true);
	alarms.evaluate(s);
	EXPECT_TRUE(notifier.titles.empty());

	s->update(85.0, true);
	alarms.evaluate(s);
	ASSERT_FALSE(notifier.titles.empty());
	EXPECT_NE(notifier.bodies.back().find("HIGH"), std::string::npos);

	s->update(95.0, true);
	alarms.evaluate(s);
	EXPECT_NE(notifier.bodies.back().find("CRITICAL"), std::string::npos);
}

TEST(AlarmTest, RecoveryNotification)
{
	FakeNotifier notifier;
	AlarmManager alarms(&notifier);
	alarms.setCooldownSeconds(0);
	auto s = std::make_shared<Sensor>("t2", "Test2", SensorCategory::CPU, "test");
	s->setThresholds(80.0, 90.0);
	s->update(85.0, true);
	alarms.evaluate(s);
	s->update(70.0, true);
	alarms.evaluate(s);
	bool foundRecovery = false;
	for (auto& t : notifier.titles) if (t.find("recovered") != std::string::npos) foundRecovery = true;
	EXPECT_TRUE(foundRecovery);
}
