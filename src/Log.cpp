#include "Log.h"

#include "Paths.h"

#include <fstream>
#include <spdlog/sinks/base_sink.h>
#include <spdlog/sinks/msvc_sink.h>

namespace Chaos::Log
{
	namespace
	{
		// Rotate only at startup. The standard rotating sink truncates the current log
		// on a failed rename, e.g. when a viewer still has a previous session open.
		void Rotate(const std::filesystem::path& a_path, std::error_code& a_error)
		{
			namespace fs = std::filesystem;
			if (!fs::exists(a_path, a_error) || fs::file_size(a_path, a_error) == 0 || a_error) {
				return;
			}
			auto session = [&](int index) {
				return index == 0 ? a_path : a_path.parent_path() / std::format(L"{}.{}.log", a_path.stem().native(), index);
			};
			for (int index = 5; index > 0; --index) {
				const auto previous = session(index - 1);
				if (fs::exists(previous, a_error)) {
					fs::rename(previous, session(index), a_error);
				}
				if (a_error) {
					return;  // leave the locked log intact and append to the current session
				}
			}
		}

		// Use a native Windows path, including characters outside the ANSI code page.
		class SessionSink final : public spdlog::sinks::base_sink<std::mutex>
		{
		public:
			explicit SessionSink(const std::filesystem::path& a_path)
			{
				_file.exceptions(std::ios::badbit | std::ios::failbit);
				_file.open(a_path, std::ios::binary | std::ios::app);
			}

		private:
			void sink_it_(const spdlog::details::log_msg& a_message) override
			{
				spdlog::memory_buf_t text;
				formatter_->format(a_message, text);
				_file.write(text.data(), static_cast<std::streamsize>(text.size()));
			}

			void flush_() override { _file.flush(); }

			std::ofstream _file;
		};
	}

	void Init()
	{
		std::vector<spdlog::sink_ptr> sinks;
		std::error_code rotationError;
		try {
			const auto path = Paths::LogFile();
			Rotate(path, rotationError);
			sinks.push_back(std::make_shared<SessionSink>(path));
		} catch (const std::exception&) {
			// The debugger output still works in a read-only mod folder.
		}
		sinks.push_back(std::make_shared<spdlog::sinks::msvc_sink_mt>(false));

		auto log = std::make_shared<spdlog::logger>("TotallyEldenChaos", sinks.begin(), sinks.end());
		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);  // a crash must not lose the last lines
		log->set_pattern("[%Y-%m-%d %T.%e] [thread %t] [%l] %v");
		spdlog::set_default_logger(std::move(log));
		if (rotationError) {
			logger::warn("Could not rotate session logs (error {}), continuing in the current log", rotationError.value());
		}
	}
}
