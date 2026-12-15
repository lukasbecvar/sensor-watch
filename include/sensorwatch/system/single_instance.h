#pragma once
#include <string>

namespace sensorwatch
{
	class SingleInstance
	{
		public:
			explicit SingleInstance(std::string name);
			~SingleInstance();
			bool acquire();
			bool isPrimary() const { return primary_; }
			bool notifyExisting();

		private:
			std::string name_;
			int fd_ = -1;
			bool primary_ = false;
	};
}
