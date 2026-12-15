#include "sensorwatch/logging/logger.h"
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <filesystem>
#include <iostream>

namespace sensorwatch
{
	namespace fs = std::filesystem;

	Logger& Logger::instance()
	{
		static Logger inst;
		return inst;
	}

	void Logger::init(const std::string& directory, LogLevel level, size_t maxBytes, int maxFiles)
	{
		std::lock_guard<std::mutex> lock(mu_);
		dir_ = directory;
		level_ = level;
		maxBytes_ = maxBytes == 0 ? 1024 * 1024 : maxBytes;
		maxFiles_ = maxFiles < 1 ? 1 : maxFiles;
		try
		{
			fs::create_directories(dir_);
		} catch (...) { }
		path_ = dir_ + "/sensorwatch.log";
		initialized_ = true;
		openLocked();
	}

	void Logger::setLevel(LogLevel level)
	{
		std::lock_guard<std::mutex> lock(mu_);
		level_ = level;
	}

	LogLevel Logger::level() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		return level_;
	}

	std::string Logger::filePath() const
	{
		std::lock_guard<std::mutex> lock(mu_);
		return path_;
	}

	static std::string timestampNow()
	{
		using namespace std::chrono;
		auto now = system_clock::now();
		auto t = system_clock::to_time_t(now);
		auto ms = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;
		std::tm tm{};
		localtime_r(&t, &tm);
		std::ostringstream oss;
		oss << std::put_time(&tm, "%Y-%m-%d %H:%M:%S") << '.' << std::setfill('0') << std::setw(3) << ms.count();
		return oss.str();
	}

	const char* Logger::levelName(LogLevel l)
	{
		switch (l)
		{
			case LogLevel::Debug: return "DEBUG";
			case LogLevel::Info: return "INFO";
			case LogLevel::Warning: return "WARNING";
			case LogLevel::Error: return "ERROR";
		}
		return "INFO";
	}

	LogLevel Logger::parseLevel(const std::string& s)
	{
		std::string v = s;
		for (auto& c : v) c = static_cast<char>(::toupper(static_cast<unsigned char>(c)));
		if (v == "DEBUG") return LogLevel::Debug;
		if (v == "WARNING" || v == "WARN") return LogLevel::Warning;
		if (v == "ERROR") return LogLevel::Error;
		return LogLevel::Info;
	}

	void Logger::openLocked()
	{
		if (!initialized_)
		{
			return;
		}
		if (out_.is_open())
		{
			out_.close();
		}
		out_.open(path_, std::ios::app);
	}

	std::string Logger::makeRotatedName(int index) const
	{
		return path_ + "." + std::to_string(index);
	}

	void Logger::rotateIfNeeded()
	{
		if (!initialized_)
		{
			return;
		}
		std::error_code ec;
		auto sz = fs::file_size(path_, ec);
		if (ec || sz < maxBytes_)
		{
			return;
		}
		if (out_.is_open()) out_.close();
		for (int i = maxFiles_ - 1; i >= 1; --i) {
			std::error_code e2;
			fs::remove(makeRotatedName(i + 1), e2);
			if (fs::exists(makeRotatedName(i), e2))
			{
				fs::rename(makeRotatedName(i), makeRotatedName(i + 1), e2);
			}
		}
		std::error_code e3;
		fs::rename(path_, makeRotatedName(1), e3);
		openLocked();
	}

	void Logger::log(LogLevel level, const std::string& message)
	{
		std::lock_guard<std::mutex> lock(mu_);
		if (static_cast<int>(level) < static_cast<int>(level_)) return;
		if (!initialized_)
		{
			std::cerr << "[" << levelName(level) << "] " << message << std::endl;
			return;
		}
		rotateIfNeeded();
		if (!out_.is_open())
		{
			openLocked();
		}
		if (out_.is_open())
		{
			out_ << timestampNow() << " [" << levelName(level) << "] " << message << '\n';
			out_.flush();
		}
	}

	void Logger::debug(const std::string& m)
	{
		log(LogLevel::Debug, m);
	}
	
	void Logger::info(const std::string& m)
	{
		log(LogLevel::Info, m);
	}
	
	void Logger::warn(const std::string& m)
	{
		log(LogLevel::Warning, m);
	}
	
	void Logger::error(const std::string& m)
	{
		log(LogLevel::Error, m);
	}

	void Logger::flush()
	{
		std::lock_guard<std::mutex> lock(mu_);
		if (out_.is_open())
		{
			out_.flush();
		}
	}
}
