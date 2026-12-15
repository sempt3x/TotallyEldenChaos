#include "Effects/Common.h"

#include "Game/GameFunctions.h"
#include "Game/Teleports.h"

namespace Chaos
{
	namespace
	{
		using namespace Effects;

		const std::vector<std::string_view> kPositionGroup{ "position" };
		const std::vector<std::string_view> kStaminaGroup{ "stamina" };

		class TeleportUp final : public Effect
		{
		public:
			TeleportUp() :
				Effect({ .id = "movement.teleport_up",
					.name = "Ab in die Luft (15 m)",
					.nameEn = "Up, Up and Away (15 m)",
					.description = "Der Spieler wird senkrecht nach oben versetzt – und fällt.",
					.descriptionEn = "The player is moved straight up – and falls.",
					.category = Category::kMovement,
					.pointers = { Ptr::kPosY } })
			{}

			void Start() override
			{
				if (const auto y = Get<float>(Ptr::kPosY)) {
					Set<float>(Ptr::kPosY, *y + 15.0f);
				}
			}
		};

		class WarpEffect : public Effect
		{
		public:
			explicit WarpEffect(EffectInfo a_info) :
				Effect(std::move(a_info))
			{}

		protected:
			void WarpTo(std::uint32_t a_graceId, std::string_view a_name)
			{
				if (Game::WarpToGrace(a_graceId)) {
					Log(std::format("warp to {} ({})", a_name, a_graceId));
				} else {
					Warn(std::format("warp to {} ({}) failed", a_name, a_graceId));
				}
			}
		};

		class RandomWarp final : public WarpEffect
		{
		public:
			RandomWarp() :
				WarpEffect({ .id = "movement.random_warp",
					.name = "Zufälliger Teleport",
					.nameEn = "Random Teleport",
					.description = "Warp zu einem zufälligen Ort der Gnade – irgendwo in der Zwischenwelt.",
					.descriptionEn = "Warp to a random Site of Grace – somewhere in the Lands Between.",
					.category = Category::kMovement,
					.cooldown = 180.0f,
					.groups = kPositionGroup,
					.patterns = { "LuaWarp", "CSLuaEventManager" } })
			{}

			bool CanStart() override { return !Teleports::RandomCandidates().empty(); }

			void Start() override
			{
				const auto candidates = Teleports::RandomCandidates();
				if (candidates.empty()) {
					Warn("no targets (check teleports.json)");
					return;
				}
				const auto target = Rng::Pick(candidates);
				WarpTo(target, Teleports::GraceName(target));
			}
		};

		class BossWarp final : public WarpEffect
		{
		public:
			BossWarp() :
				WarpEffect({ .id = "movement.boss_warp",
					.name = "Boss-Teleport",
					.nameEn = "Boss Teleport",
					.description = "Warp direkt zu einem zufälligen Boss aus der Liste in teleports.json.",
					.descriptionEn = "Warp straight to a random boss from the list in teleports.json.",
					.category = Category::kMovement,
					.cooldown = 180.0f,
					.groups = kPositionGroup,
					.patterns = { "LuaWarp", "CSLuaEventManager" } })
			{}

			bool CanStart() override { return !Teleports::BossTargets().empty(); }

			void Start() override
			{
				const auto targets = Teleports::BossTargets();
				if (targets.empty()) {
					Warn("no boss targets (check teleports.json)");
					return;
				}
				const auto& target = Rng::Pick(targets);
				WarpTo(target.graceId, target.nameEn.empty() ? target.name : target.nameEn);
			}
		};

		class Freeze final : public FlagEffect
		{
		public:
			Freeze() :
				FlagEffect({ .id = "movement.freeze",
							   .name = "Eingefroren",
							   .nameEn = "Frozen",
							   .description = "Die Figur erstarrt komplett – keine Bewegung, keine Animation. Gegner machen weiter.",
							   .descriptionEn = "The character freezes completely – no movement, no animation. Enemies keep going.",
							   .category = Category::kMovement,
							   .seconds = 8.0f,
							   .cooldown = 90.0f,
							   .groups = kPositionGroup,
							   .pointers = { Ptr::kChrFlags2 } },
					Ptr::kChrFlags2, 0x01)  // NoUpdate
			{}
		};

		class ControlsOff final : public Effect
		{
		public:
			ControlsOff() :
				Effect({ .id = "movement.controls_off",
					.name = "Controller weg",
					.nameEn = "Controller Unplugged",
					.description = "Alle Eingaben werden ignoriert – Hände weg vom Controller!",
					.descriptionEn = "All input is ignored – hands off the controller!",
					.category = Category::kMovement,
					.seconds = 6.0f,
					.cooldown = 90.0f,
					.groups = kPositionGroup,
					.pointers = { Ptr::kControlsDisabled } })
			{}

			void Start() override { Tick(0.0f); }
			void Tick(float) override { Set<std::uint8_t>(Ptr::kControlsDisabled, 1); }
			void Stop() override { Set<std::uint8_t>(Ptr::kControlsDisabled, 0); }
		};

		class Rewind final : public PositionEffect
		{
		public:
			Rewind() :
				PositionEffect({ .id = "movement.rewind",
					.name = "Zurückspulen",
					.nameEn = "Rewind",
					.description = "Nach 10 s stehst du wieder dort, wo du jetzt bist.",
					.descriptionEn = "In 10 s you're put back where you are now.",
					.category = Category::kMovement,
					.seconds = 10.0f,
					.groups = kPositionGroup,
					.pointers = kPositionPointers })
			{}

			void Start() override { _start = GetPosition(); }
			void Stop() override
			{
				if (_start) {
					SnapBack(*_start);
				}
				_start.reset();
			}

		private:
			std::optional<Vec3> _start;
		};

		class LagKing final : public PositionEffect
		{
		public:
			LagKing() :
				PositionEffect({ .id = "movement.lag_king",
					.name = "Lag-König",
					.nameEn = "Lag King",
					.description = "Gummiband-Effekt wie bei schlechtem Internet.",
					.descriptionEn = "Rubber-bands you back like bad internet.",
					.category = Category::kMovement,
					.length = Length::kShort,
					.groups = kPositionGroup,
					.pointers = kPositionPointers })
			{}

			void Start() override
			{
				_anchor = GetPosition();
				_next = NowMs() + kInterval;
			}

			void Tick(float) override
			{
				if (NowMs() < _next) {
					return;
				}
				_next = NowMs() + kInterval;
				if (_anchor) {
					SnapBack(*_anchor);
				}
				_anchor = GetPosition();
			}

		private:
			static constexpr std::int64_t kInterval = 1500;
			std::optional<Vec3>           _anchor;
			std::int64_t                  _next{ 0 };
		};

		class TeleportFever final : public PositionEffect
		{
		public:
			TeleportFever() :
				PositionEffect({ .id = "movement.teleport_fever",
					.name = "Teleport-Fieber",
					.nameEn = "Teleport Fever",
					.description = "Du wirst dreimal durch die Gegend geworfen.",
					.descriptionEn = "Throws you around three times.",
					.category = Category::kMovement,
					.seconds = 9.0f,
					.groups = kPositionGroup,
					.pointers = kPositionPointers })
			{}

			void Start() override
			{
				_hops = 0;
				_next = NowMs();
				Tick(0.0f);
			}

			void Tick(float) override
			{
				if (_hops >= 3 || NowMs() < _next) {
					return;
				}
				const auto position = GetPosition();
				if (!position) {
					return;
				}
				++_hops;
				_next = NowMs() + 3000;
				const double angle = Rng::Real(0.0, std::numbers::pi * 2.0);
				const float  distance = 6.0f + static_cast<float>(Rng::Real(0.0, 6.0));
				SetPosition({ position->x + std::cos(static_cast<float>(angle)) * distance, position->y + 4.0f,
					position->z + std::sin(static_cast<float>(angle)) * distance });
			}

		private:
			int          _hops{ 0 };
			std::int64_t _next{ 0 };
		};

		class Rooted final : public FlagEffect
		{
		public:
			Rooted() :
				FlagEffect({ .id = "movement.rooted",
							   .name = "Wurzeln geschlagen",
							   .nameEn = "Rooted",
							   .description = "Die Füße kleben am Boden – angreifen geht, laufen nicht.",
							   .descriptionEn = "Your feet are glued to the ground – you can attack, but not walk.",
							   .category = Category::kMovement,
							   .seconds = 10.0f,
							   .groups = kPositionGroup,
							   .pointers = { Ptr::kChrFlags } },
					Ptr::kChrFlags, 0x20)  // NoMove
			{}
		};

		// --- stamina ------------------------------------------------------------------------------

		class NoStamina final : public Effect
		{
		public:
			NoStamina() :
				Effect({ .id = "stamina.none",
					.name = "Keine Ausdauer",
					.nameEn = "No Stamina",
					.description = "Ausdauer bleibt auf 0 – kein Rollen, kein Sprinten.",
					.descriptionEn = "Stamina stays at 0 – no rolling, no sprinting.",
					.category = Category::kStamina,
					.length = Length::kShort,
					.groups = kStaminaGroup,
					.pointers = { Ptr::kStamina } })
			{}

			void Start() override { Tick(0.0f); }
			void Tick(float) override { Set<std::int32_t>(Ptr::kStamina, 0); }
		};

		class InfiniteStamina final : public Effect
		{
		public:
			InfiniteStamina() :
				Effect({ .id = "stamina.infinite",
					.name = "Unendlich Ausdauer",
					.nameEn = "Infinite Stamina",
					.description = "Ausdauer bleibt voll – rollen ohne Ende.",
					.descriptionEn = "Stamina stays full – roll forever.",
					.category = Category::kStamina,
					.length = Length::kNormal,
					.groups = kStaminaGroup,
					.pointers = { Ptr::kStamina, Ptr::kMaxStamina } })
			{}

			void Start() override { Tick(0.0f); }
			void Tick(float) override
			{
				if (const auto max = Get<std::int32_t>(Ptr::kMaxStamina); max && *max > 0) {
					Set<std::int32_t>(Ptr::kStamina, *max);
				}
			}
		};

		class HeavyLegs final : public Effect
		{
		public:
			HeavyLegs() :
				Effect({ .id = "stamina.heavy_legs",
					.name = "Schwere Beine",
					.nameEn = "Heavy Legs",
					.description = "Rollen, Springen und Sprinten kosten doppelt Ausdauer.",
					.descriptionEn = "Rolling, jumping and sprinting cost double stamina.",
					.category = Category::kStamina,
					.length = Length::kNormal,
					.groups = kStaminaGroup,
					.pointers = { Ptr::kStamina } })
			{}

			void Start() override { _last = Get<std::int32_t>(Ptr::kStamina).value_or(-1); }
			void Tick(float) override
			{
				auto stamina = Get<std::int32_t>(Ptr::kStamina);
				if (!stamina) {
					return;
				}
				if (_last >= 0 && *stamina < _last) {
					*stamina = std::max(0, *stamina - (_last - *stamina));
					Set<std::int32_t>(Ptr::kStamina, *stamina);
				}
				_last = *stamina;
			}

		private:
			int _last{ -1 };
		};
	}

	void AddMovementEffects(EffectList& a_list)
	{
		a_list.push_back(std::make_unique<TeleportUp>());
		a_list.push_back(std::make_unique<RandomWarp>());
		a_list.push_back(std::make_unique<BossWarp>());
		a_list.push_back(std::make_unique<Freeze>());
		a_list.push_back(std::make_unique<ControlsOff>());
		a_list.push_back(std::make_unique<Rewind>());
		a_list.push_back(std::make_unique<LagKing>());
		a_list.push_back(std::make_unique<TeleportFever>());
		a_list.push_back(std::make_unique<Rooted>());
		a_list.push_back(std::make_unique<NoStamina>());
		a_list.push_back(std::make_unique<InfiniteStamina>());
		a_list.push_back(std::make_unique<HeavyLegs>());
	}
}
