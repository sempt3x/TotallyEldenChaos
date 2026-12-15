#include "Rng.h"

namespace Chaos::Rng
{
	std::mutex& Lock()
	{
		static std::mutex lock;
		return lock;
	}

	std::mt19937_64& Engine()
	{
		static std::mt19937_64 engine{ std::random_device{}() ^ static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()) };
		return engine;
	}

	int Int(int a_min, int a_max)
	{
		if (a_max <= a_min) {
			return a_min;
		}
		std::scoped_lock guard(Lock());
		return std::uniform_int_distribution<int>(a_min, a_max)(Engine());
	}

	double Real(double a_min, double a_max)
	{
		if (a_max <= a_min) {
			return a_min;
		}
		std::scoped_lock guard(Lock());
		return std::uniform_real_distribution<double>(a_min, a_max)(Engine());
	}

	bool Chance(double a_probability)
	{
		return Real(0.0, 1.0) < a_probability;
	}
}
