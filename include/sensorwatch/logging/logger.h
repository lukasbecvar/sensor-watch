#pragma once
#include <string>
#include <fstream>
#include <mutex>
#include <cstddef>

namespace sensorwatch
{
	enum class LogLevel
	{
		Debug = 0,
		Info = 1,
		Warning = 2,
		Error = 3
	};

	class Logger
	{
		public:
			static Logger& instance();
			void init(const std::string& directory, LogLevel level = LogLevel::Info, size_t maxBytes = 1024 * 1024, int maxFiles = 3);
			void setLevel(LogLevel level);
			LogLevel level() const;
			void log(LogLevel level, const std::string& message);
			void debug(const std::string& m);
			void info(const std::string& m);
			void warn(const std::string& m);
			void error(const std::string& m);
			void flush();
			std::string filePath() const;
			static LogLevel parseLevel(const std::string& s);
			static const char* levelName(LogLevel l);

		private:
			Logger() = default;
			void rotateIfNeeded();
			void openLocked();
			std::string makeRotatedName(int index) const;
			mutable std::mutex mu_;
			std::ofstream out_;
			std::string dir_;
			std::string path_;
			LogLevel level_ = LogLevel::Info;
			size_t maxBytes_ = 1024 * 1024;
			int maxFiles_ = 3;
			bool initialized_ = false;
	};
}
