// bounded temperature history buffer
#include <gtest/gtest.h>
#include "sensorwatch/monitoring/history.h"
#include <thread>

using namespace sensorwatch;

TEST(HistoryTest, PushAndSample)
{
	HistoryBuffer h(10);
	h.push(10.0);
	h.push(20.0);
	auto s = h.samples(std::chrono::seconds(60));
	ASSERT_EQ(s.size(), 2u);
	EXPECT_DOUBLE_EQ(s[0].valueC, 10.0);
	EXPECT_DOUBLE_EQ(s[1].valueC, 20.0);
}

TEST(HistoryTest, Bounded)
{
	HistoryBuffer h(3);
	h.push(1.0);
	h.push(2.0);
	h.push(3.0);
	h.push(4.0);
	auto s = h.samples(std::chrono::seconds(60));
	ASSERT_EQ(s.size(), 3u);
	EXPECT_DOUBLE_EQ(s[0].valueC, 2.0);
	EXPECT_DOUBLE_EQ(s[2].valueC, 4.0);
}
