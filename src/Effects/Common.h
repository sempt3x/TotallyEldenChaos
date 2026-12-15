#pragma once

#include "Effects/Effect.h"
#include "Lang.h"
#include "Rng.h"

// Building blocks shared by several effect files.
namespace Chaos::Effects
{
	inline const std::vector<std::string_view> kHpPointers{ Ptr::kHp, Ptr::kMaxHp };
	inline const std::vector<std::string_view> kFpPointers{ Ptr::kFp, Ptr::kMaxFp };

	// Keeps bits of a byte flag set while it runs; clears only the bits that were not set before
	// (e.g. if Cheat Engine had them on already).
	class FlagEffect : public Effect
	{
	public:
		FlagEffect(EffectInfo a_info, std::string_view a_pointer, std::uint8_t a_mask) :
			Effect(std::move(a_info)), _pointer(a_pointer), _mask(a_mask)
		{}

		void Start() override { _previous = SetFlagBits(_pointer, _mask, true).value_or(0); }
		void Tick(float) override { SetFlagBits(_pointer, _mask, true); }
		void Stop() override
		{
			if (const auto toClear = static_cast<std::uint8_t>(_mask & ~_previous); toClear != 0) {
				SetFlagBits(_pointer, toClear, false);
			}
		}

	private:
		std::string_view _pointer;
		std::uint8_t     _mask;
		std::uint8_t     _previous{ 0 };
	};

	// Watches the HP for hits and heals by the game (not for changes made by other effects, see SetOwnHp).
	class HpWatchEffect : public Effect
	{
	public:
		using Effect::Effect;

		void Start() override
		{
			_lastHp = Get<std::int32_t>(Ptr::kHp).value_or(-1);
			_seenChanges = OwnHpChanges();
		}

		void Tick(float) override
		{
			const auto hp = Get<std::int32_t>(Ptr::kHp);
			if (!hp) {
				return;
			}
			const auto own = static_cast<int>(OwnHpChanges() - _seenChanges);
			_seenChanges = OwnHpChanges();
			const int last = _lastHp < 0 ? -1 : _lastHp + own;
			_lastHp = *hp;
			if (last < 0 || *hp == last) {
				return;
			}
			if (*hp < last && *hp > 0) {  // death (0 HP) is left alone
				OnDamage(*hp, last - *hp);
			} else if (*hp > last && last > 0) {
				OnHeal(*hp, *hp - last);
			}
		}

	protected:
		virtual void OnDamage([[maybe_unused]] int a_hp, [[maybe_unused]] int a_amount) {}
		virtual void OnHeal([[maybe_unused]] int a_hp, [[maybe_unused]] int a_amount) {}

		void SetHp(int a_hp)
		{
			if (const auto max = Get<std::int32_t>(Ptr::kMaxHp)) {
				a_hp = std::clamp(a_hp, 0, *max);
			}
			if (SetOwnHp(a_hp)) {
				_lastHp = a_hp;
				_seenChanges = OwnHpChanges();
			}
		}

	private:
		int          _lastHp{ -1 };
		std::int64_t _seenChanges{ 0 };
	};

	struct Vec3
	{
		float x{ 0.0f }, y{ 0.0f }, z{ 0.0f };

		[[nodiscard]] float Distance(const Vec3& a_other) const
		{
			const float dx = x - a_other.x, dy = y - a_other.y, dz = z - a_other.z;
			return std::sqrt(dx * dx + dy * dy + dz * dz);
		}
	};

	inline const std::vector<std::string_view> kPositionPointers{ Ptr::kPosX, Ptr::kPosY, Ptr::kPosZ };
	inline constexpr float                     kMaxJump = 150.0f;  // farther = a warp/loading screen happened meanwhile

	// Effects that move the player directly (position in the physics module).
	class PositionEffect : public Effect
	{
	public:
		using Effect::Effect;

	protected:
		std::optional<Vec3> GetPosition()
		{
			const auto x = Get<float>(Ptr::kPosX);
			const auto y = Get<float>(Ptr::kPosY);
			const auto z = Get<float>(Ptr::kPosZ);
			if (!x || !y || !z || !std::isfinite(*x + *y + *z)) {
				return std::nullopt;
			}
			return Vec3{ *x, *y, *z };
		}

		void SetPosition(const Vec3& a_position)
		{
			Set<float>(Ptr::kPosX, a_position.x);
			Set<float>(Ptr::kPosY, a_position.y);
			Set<float>(Ptr::kPosZ, a_position.z);
		}

		bool SnapBack(const Vec3& a_target)
		{
			const auto now = GetPosition();
			if (!now || now->Distance(a_target) > kMaxJump) {
				return false;
			}
			SetPosition(a_target);
			return true;
		}
	};

	// Attributes (Vigor ... Arcane). Changing one also moves the soul level, like levelling up would.
	namespace Stats
	{
		inline constexpr std::array<std::pair<std::string_view, std::string_view>, 8> kNames{ {
			{ "Lebenskraft"sv, "Vigor"sv },
			{ "Geist"sv, "Mind"sv },
			{ "Ausdauer"sv, "Endurance"sv },
			{ "Stärke"sv, "Strength"sv },
			{ "Geschick"sv, "Dexterity"sv },
			{ "Intelligenz"sv, "Intelligence"sv },
			{ "Glaube"sv, "Faith"sv },
			{ "Arkanität"sv, "Arcane"sv },
		} };

		inline std::string_view Name(std::size_t a_index) { return Tr(kNames[a_index].first, kNames[a_index].second); }

		inline std::vector<std::string_view> Pointers()
		{
			std::vector<std::string_view> result(Ptr::kAttributes.begin(), Ptr::kAttributes.end());
			result.push_back(Ptr::kSoulLevel);
			return result;
		}

		inline std::optional<int> Read(std::size_t a_index) { return Offsets::Get<std::int32_t>(Ptr::kAttributes[a_index]); }

		inline bool Change(std::size_t a_index, int a_value, int* a_old = nullptr)
		{
			const auto old = Read(a_index);
			const auto level = Offsets::Get<std::int32_t>(Ptr::kSoulLevel);
			if (!old || !level) {
				return false;
			}
			a_value = std::clamp(a_value, 1, 99);
			if (!Offsets::Set<std::int32_t>(Ptr::kAttributes[a_index], a_value)) {
				return false;
			}
			Offsets::Set<std::int32_t>(Ptr::kSoulLevel, std::clamp(*level + a_value - *old, 1, 713));
			if (a_old) {
				*a_old = *old;
			}
			return true;
		}

		// random attribute below 99 gets +1; returns its name
		inline std::optional<std::string_view> LevelUp()
		{
			std::vector<std::size_t> candidates;
			for (std::size_t i = 0; i < kNames.size(); ++i) {
				if (const auto value = Read(i); value && *value < 99) {
					candidates.push_back(i);
				}
			}
			if (candidates.empty()) {
				return std::nullopt;
			}
			const auto index = Rng::Pick(candidates);
			const auto value = Read(index);
			return value && Change(index, *value + 1) ? std::optional(Name(index)) : std::nullopt;
		}
	}
}
