#include "Effects/Effect.h"

#include "Lang.h"

namespace Chaos
{
	std::int64_t NowMs()
	{
		return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
	}

	std::string_view Effect::Name() const { return Tr(_info.name, _info.nameEn); }
	std::string_view Effect::Description() const { return Tr(_info.description, _info.descriptionEn); }

	bool Effect::SharesGroup(const Effect& a_other) const
	{
		for (const auto group : _info.groups) {
			if (std::ranges::find(a_other._info.groups, group) != a_other._info.groups.end()) {
				return true;
			}
		}
		return false;
	}

	bool Effect::IsAvailable() const
	{
		return std::ranges::all_of(_info.pointers, [](std::string_view p) { return Offsets::HasPointer(p); }) &&
		       std::ranges::all_of(_info.patterns, [](std::string_view p) { return Offsets::HasPattern(p); });
	}

	std::string Effect::MissingRequirements() const
	{
		std::string result;
		for (const auto p : _info.pointers) {
			if (!Offsets::HasPointer(p)) {
				result += std::format("{}pointer {}", result.empty() ? "" : ", ", p);
			}
		}
		for (const auto p : _info.patterns) {
			if (!Offsets::HasPattern(p)) {
				result += std::format("{}pattern {}", result.empty() ? "" : ", ", p);
			}
		}
		return result;
	}

	bool Effect::SetOwnHp(std::int32_t a_hp)
	{
		const auto before = Get<std::int32_t>(Ptr::kHp);
		if (!Set<std::int32_t>(Ptr::kHp, a_hp)) {
			return false;
		}
		if (before) {
			_ownHpChanges += static_cast<std::int64_t>(a_hp) - *before;
		}
		return true;
	}

	std::optional<std::uint8_t> Effect::SetFlagBits(std::string_view a_pointer, std::uint8_t a_mask, bool a_on)
	{
		const auto current = Get<std::uint8_t>(a_pointer);
		if (!current) {
			return std::nullopt;
		}
		const auto updated = a_on ? static_cast<std::uint8_t>(*current | a_mask) : static_cast<std::uint8_t>(*current & ~a_mask);
		if (updated != *current) {
			Set<std::uint8_t>(a_pointer, updated);
		}
		return static_cast<std::uint8_t>(*current & a_mask);
	}

	void Effect::Warn(std::string_view a_message)
	{
		const auto now = std::chrono::steady_clock::now();
		if (_lastWarning.time_since_epoch().count() != 0 && now - _lastWarning < 5s) {
			return;
		}
		_lastWarning = now;
		logger::warn("Effect '{}': {}", _info.id, a_message);
	}

	void Effect::Log(std::string_view a_message)
	{
		logger::info("Effect '{}': {}", _info.id, a_message);
	}

	void Effect::WarnAccess(std::string_view a_action, std::string_view a_pointer)
	{
		Warn(std::format("could not {} '{}'", a_action, a_pointer));
	}
}
