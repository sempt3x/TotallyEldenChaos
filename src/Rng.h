#pragma once

namespace Chaos::Rng
{
	// One random engine for the whole mod (thread-safe).
	[[nodiscard]] int    Int(int a_min, int a_max);  // inclusive
	[[nodiscard]] std::int64_t Int64(std::int64_t a_min, std::int64_t a_max);
	[[nodiscard]] double Real(double a_min, double a_max);
	[[nodiscard]] bool   Chance(double a_probability);

	template <class T>
	[[nodiscard]] const T& Pick(const std::vector<T>& a_items)
	{
		return a_items[static_cast<std::size_t>(Int(0, static_cast<int>(a_items.size()) - 1))];
	}

	template <class It>
	void Shuffle(It a_first, It a_last);

	std::mt19937_64& Engine();  // only while holding Lock()
	std::mutex&      Lock();

	template <class It>
	void Shuffle(It a_first, It a_last)
	{
		std::scoped_lock guard(Lock());
		std::shuffle(a_first, a_last, Engine());
	}
}
