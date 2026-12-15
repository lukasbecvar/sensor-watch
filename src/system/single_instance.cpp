#include "sensorwatch/system/single_instance.h"
#include "sensorwatch/logging/logger.h"
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstring>
#include <cerrno>
#include <filesystem>
#include <fstream>
#include <signal.h>

namespace sensorwatch
{
	namespace fs = std::filesystem;

	static std::string runtimeDir()
	{
		const char* xdg = std::getenv("XDG_RUNTIME_DIR");
		if (xdg && *xdg)
		{
			return std::string(xdg);
		}
		const char* home = std::getenv("HOME");
		if (home && *home)
		{
			return std::string(home) + "/.local/share/sensorwatch";
		}
		return "/tmp";
	}

	SingleInstance::SingleInstance(std::string name) : name_(std::move(name)) {}
	SingleInstance::~SingleInstance()
	{
		if (fd_ >= 0)
		{
			// keep lock file; just close
			close(fd_);
			fd_ = -1;
		}
	}

	bool SingleInstance::acquire()
	{
		std::string dir = runtimeDir();
		std::error_code ec;
		fs::create_directories(dir, ec);
		std::string path = dir + "/" + name_ + ".lock";
		fd_ = ::open(path.c_str(), O_RDWR | O_CREAT, 0666);
		if (fd_ < 0)
		{
			Logger::instance().warn("SingleInstance: could not open lock file: " + std::string(strerror(errno)));
			// fail open as primary to not block app
			primary_ = true;
			return true;
		}
		if (flock(fd_, LOCK_EX | LOCK_NB) != 0)
		{
			primary_ = false;
			// store our pid? no
			return false;
		}
		
		// write pid
		if (ftruncate(fd_, 0) != 0)
		{
			// ignore
		}
		std::string pid = std::to_string(getpid());
		ssize_t ignored = ::write(fd_, pid.data(), pid.size());
		(void)ignored;
		primary_ = true;
		return true;
	}

	bool SingleInstance::notifyExisting()
	{
		std::string path = runtimeDir() + "/" + name_ + ".show";
		std::ofstream out(path, std::ios::trunc);
		if (!out.is_open())
		{
			return false;
		}
		out << "show\n";
		out.close();
		return true;
	}
}
