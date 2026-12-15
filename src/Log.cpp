#include "Log.h"

#include "Paths.h"

#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/msvc_sink.h>

namespace Chaos::Log
{
	void Init()
	{
		std::vector<spdlog::sink_ptr> sinks;
		try {
			sinks.push_back(std::make_shared<spdlog::sinks::basic_file_sink_mt>(Paths::LogFile().string(), true));
		} catch (const std::exception&) {
			// mod folder not writable (or a path outside the ANSI code page): the debugger output still works
		}
		sinks.push_back(std::make_shared<spdlog::sinks::msvc_sink_mt>(false));

		auto log = std::make_shared<spdlog::logger>("TotallyEldenChaos", sinks.begin(), sinks.end());
		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);  // a crash must not lose the last lines
		log->set_pattern("[%H:%M:%S.%e] [%l] %v");
		spdlog::set_default_logger(std::move(log));
	}
}
