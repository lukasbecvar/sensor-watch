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
	// explicit 1s spacing keeps the partial long-term bucket after the raw start
	HistoryBuffer h(3);
	const auto t0 = std::chrono::steady_clock::now() - std::chrono::seconds(10);
	h.pushAt(t0, 1.0);
	h.pushAt(t0 + std::chrono::seconds(1), 2.0);
	h.pushAt(t0 + std::chrono::seconds(2), 3.0);
	h.pushAt(t0 + std::chrono::seconds(3), 4.0);
	auto s = h.samples(std::chrono::seconds(60));
	ASSERT_EQ(s.size(), 3u);
	EXPECT_DOUBLE_EQ(s[0].valueC, 2.0);
	EXPECT_DOUBLE_EQ(s[2].valueC, 4.0);
}

TEST(HistoryTest, AllSamplesWithoutLongTermIsRaw)
{
	HistoryBuffer h(100);
	h.push(1.0);
	h.push(2.0);
	auto s = h.allSamples();
	ASSERT_EQ(s.size(), 2u);
	EXPECT_DOUBLE_EQ(s[0].valueC, 1.0);
	EXPECT_DOUBLE_EQ(s[1].valueC, 2.0);
}

TEST(HistoryTest, AllSamplesCoversWholeSessionWithBoundedMemory)
{
	using namespace std::chrono;
	// raw keeps only 60 samples, long-term at most 16 buckets of 10s
	HistoryBuffer h(60, 16, seconds(10));
	const auto t0 = steady_clock::now() - hours(10);
	const int total = 36000; // 10h at 1 sample/s
	for (int i = 0; i < total; ++i)
	{
		h.pushAt(t0 + seconds(i), static_cast<double>(i % 100));
	}
	EXPECT_LE(h.longTermSize(), 16u);
	EXPECT_GT(h.longTermBucketWidth().count(), 10.0);

	auto all = h.allSamples();
	ASSERT_GT(all.size(), 60u);
	EXPECT_LE(all.size(), 60u + 17u);
	// starts near the beginning of the session and ends with the newest raw sample
	EXPECT_LT(duration_cast<seconds>(all.front().t - t0).count(), 3600);
	EXPECT_EQ(all.back().t, t0 + seconds(total - 1));
	for (size_t i = 1; i < all.size(); ++i)
	{
		EXPECT_LT(all[i - 1].t, all[i].t);
	}
	// averaged buckets stay in the value range
	for (const auto& s : all)
	{
		EXPECT_GE(s.valueC, 0.0);
		EXPECT_LE(s.valueC, 99.0);
	}
}

TEST(HistoryTest, LongTermAveragesBuckets)
{
	using namespace std::chrono;
	HistoryBuffer h(2, 100, seconds(10));
	const auto t0 = steady_clock::now() - minutes(5);
	for (int i = 0; i < 30; ++i)
	{
		h.pushAt(t0 + seconds(i), i < 10 ? 10.0 : (i < 20 ? 20.0 : 30.0));
	}
	EXPECT_EQ(h.longTermSize(), 2u); // third bucket still open
	auto all = h.allSamples();
	ASSERT_GE(all.size(), 3u);
	EXPECT_DOUBLE_EQ(all[0].valueC, 10.0);
	EXPECT_DOUBLE_EQ(all[1].valueC, 20.0);
}

TEST(HistoryTest, ClearResetsEverything)
{
	HistoryBuffer h(10, 8, std::chrono::seconds(1));
	const auto t0 = std::chrono::steady_clock::now();
	for (int i = 0; i < 50; ++i)
	{
		h.pushAt(t0 + std::chrono::seconds(i), 1.0);
	}
	h.clear();
	EXPECT_EQ(h.longTermSize(), 0u);
	EXPECT_TRUE(h.allSamples().empty());
}

TEST(HistoryTest, WindowLongerThanRawUsesLongTermBuckets)
{
	using namespace std::chrono;
	// raw keeps only 60 samples (1 min at 1 sample/s), long-term buckets of 10s
	HistoryBuffer h(60, 4096, seconds(10));
	const auto t0 = steady_clock::now() - hours(5);
	for (int i = 0; i < 5 * 3600; ++i)
	{
		h.pushAt(t0 + seconds(i), 50.0);
	}
	const auto now = steady_clock::now();
	auto s = h.samples(hours(3));
	ASSERT_GT(s.size(), 60u);
	// covers (almost) the full 3h, but nothing older
	EXPECT_GE(s.front().t, now - hours(3));
	EXPECT_LE(s.front().t, now - hours(3) + seconds(30));
	for (size_t i = 1; i < s.size(); ++i)
	{
		EXPECT_LT(s[i - 1].t, s[i].t);
	}
}
