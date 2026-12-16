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

		// Somewhere in the open world, away from any Site of Grace: a lake, a cliff, the middle of a forest. Only the
		// area around the player has ground, so it first warps to a random grace (loading screen) and then carries the
		// player a few hundred metres in a random direction, in hops that give the game time to load what is below.
		class Anywhere final : public PositionEffect
		{
		public:
			Anywhere() :
				PositionEffect({ .id = "movement.anywhere",
					.name = "Irgendwo im Nirgendwo",
					.nameEn = "Middle of Nowhere",
					.description = "Du fällst an einem völlig zufälligen Ort vom Himmel – vielleicht auch ins Wasser.",
					.descriptionEn = "You drop from the sky at a completely random place – maybe into the water.",
					.category = Category::kMovement,
					.seconds = 30.0f,
					.cooldown = 180.0f,
					.groups = kPositionGroup,
					.pointers = { Ptr::kPosX, Ptr::kPosY, Ptr::kPosZ, Ptr::kDataFlags },
					.patterns = { "LuaWarp", "CSLuaEventManager" } })
			{}

			bool CanStart() override { return !Candidates().empty(); }

			void Start() override
			{
				_phase = Phase::kDone;
				_attempt = 0;
				_protected = false;
				const auto candidates = Candidates();
				if (candidates.empty()) {
					Warn("no places (check teleports.json)");
					return;
				}
				_grace = Rng::Pick(candidates);
				if (!Game::WarpToGrace(_grace)) {
					Warn(std::format("warp to {} failed", _grace));
					return;
				}
				Log(std::format("loading the area around {}", Teleports::GraceName(_grace)));
				_phase = Phase::kLoading;
				_started = _lastTick = NowMs();
			}

			void Tick(float) override
			{
				const auto now = NowMs();
				const auto gap = now - _lastTick;  // no ticks during loading screens
				_lastTick = now;
				if (_phase == Phase::kDone) {
					return;
				}
				if (_phase == Phase::kLoading) {
					if (gap > kLoadingGap) {
						_phase = Phase::kSettle;
						_next = now + kSettleTime;
					} else if (now - _started > 15'000) {
						Warn("no loading screen after the warp");
						_phase = Phase::kDone;
					}
					return;
				}
				if (_phase == Phase::kSettle) {
					if (gap > kLoadingGap) {
						_next = now + kSettleTime;
					}
					if (now < _next) {
						return;
					}
					if (const auto position = GetPosition()) {
						_origin = *position;
						TakeOff(now);
					}
					return;
				}

				const auto hp = Get<std::int32_t>(Ptr::kHp);
				if (gap > kLoadingGap || (hp && *hp <= 0)) {
					Finish("died or loading screen on the way");
					return;
				}
				auto position = GetPosition();
				if (!position) {
					return;
				}
				Protect();
				// The game may move the origin of its coordinates while the player travels: follow it.
				if (position->Distance(_expected) > kOriginShift) {
					const Vec3 shift{ position->x - _expected.x, position->y - _expected.y, position->z - _expected.z };
					_origin = { _origin.x + shift.x, _origin.y + shift.y, _origin.z + shift.z };
					_target = { _target.x + shift.x, _target.y + shift.y, _target.z + shift.z };
					Log("the game moved its coordinate origin");
				}
				_expected = *position;
				if (_phase == Phase::kFly) {
					Fly(now);
				} else {
					Fall(now, *position);
				}
			}

			void Stop() override
			{
				// paused or out of time in mid-air: back to the grace instead of a deadly fall
				if ((_phase == Phase::kFly || _phase == Phase::kFall) && NowMs() - _lastTick < kLoadingGap) {
					SetPosition(_origin);
				}
				_phase = Phase::kDone;
				Unprotect();
			}

		private:
			enum class Phase
			{
				kLoading,
				kSettle,
				kFly,
				kFall,
				kDone
			};

			static constexpr std::int64_t kLoadingGap = 1000;
			static constexpr std::int64_t kSettleTime = 3500;  // standing up at the grace
			static constexpr std::int64_t kHopTime = 1500;
			static constexpr std::int64_t kLandedTime = 1500;
			static constexpr std::int64_t kMaxFall = 14'000;
			static constexpr float        kHeight = 35.0f;
			static constexpr float        kBelowMap = 200.0f;
			static constexpr float        kOriginShift = 50.0f;
			static constexpr int          kAttempts = 2;
			static constexpr std::uint8_t kNoDeadNoDamage = 0x03;

			// graces in the open world: IDs with ten digits (map m60, with the DLC m61)
			static std::vector<std::uint32_t> Candidates()
			{
				auto result = Teleports::RandomCandidates();
				std::erase_if(result, [](std::uint32_t a_id) { return a_id < 1'000'000'000u; });
				return result;
			}

			void TakeOff(std::int64_t a_now)
			{
				++_attempt;
				_angle = static_cast<float>(Rng::Real(0.0, std::numbers::pi * 2.0));
				_hops = 1 + static_cast<int>(Rng::Real(0.0, 2.999));
				_target = { _origin.x, _origin.y + kHeight, _origin.z };
				_phase = Phase::kFly;
				_next = a_now + 300;
				Protect();
				Place();
			}

			void Fly(std::int64_t a_now)
			{
				if (a_now >= _next) {
					if (_hops == 0) {
						_phase = Phase::kFall;
						_fallStart = _still = a_now;
						_lastY = _target.y;
						return;
					}
					--_hops;
					_next = a_now + kHopTime;
					const auto step = static_cast<float>(Rng::Real(80.0, 150.0));
					_target.x += std::cos(_angle) * step;
					_target.z += std::sin(_angle) * step;
				}
				Place();
			}

			void Fall(std::int64_t a_now, const Vec3& a_position)
			{
				if (std::abs(a_position.y - _lastY) > 0.05f) {
					_lastY = a_position.y;
					_still = a_now;
				}
				if (a_position.y < _origin.y - kBelowMap) {  // no ground there, or inside a mountain
					if (_attempt < kAttempts) {
						Log("no ground there, trying another direction");
						TakeOff(a_now);
					} else {
						Finish("no ground there, back to the grace");
						SetPosition(_origin);
					}
				} else if (a_now - _still > kLandedTime) {
					const float dx = a_position.x - _origin.x, dz = a_position.z - _origin.z;
					Finish(std::format("landed {:.0f} m away from {}, {:+.0f} m in height", std::sqrt(dx * dx + dz * dz), Teleports::GraceName(_grace),
						a_position.y - _origin.y));
				} else if (a_now - _fallStart > kMaxFall) {
					Finish("still moving after the fall");
				}
			}

			void Place()
			{
				SetPosition(_target);
				_expected = _target;
			}

			void Finish(std::string_view a_message)
			{
				Log(a_message);
				_phase = Phase::kDone;
				Unprotect();
			}

			void Protect()
			{
				const auto before = SetFlagBits(Ptr::kDataFlags, kNoDeadNoDamage, true);
				if (!_protected && before) {
					_flagsBefore = *before;
					_protected = true;
				}
			}

			void Unprotect()
			{
				if (const auto toClear = static_cast<std::uint8_t>(kNoDeadNoDamage & ~_flagsBefore); _protected && toClear != 0) {
					SetFlagBits(Ptr::kDataFlags, toClear, false);
				}
				_protected = false;
			}

			Phase         _phase{ Phase::kDone };
			std::uint32_t _grace{ 0 };
			int           _attempt{ 0 };
			int           _hops{ 0 };
			float         _angle{ 0.0f };
			float         _lastY{ 0.0f };
			Vec3          _origin, _target, _expected;
			std::int64_t  _started{ 0 }, _lastTick{ 0 }, _next{ 0 }, _fallStart{ 0 }, _still{ 0 };
			std::uint8_t  _flagsBefore{ 0 };
			bool          _protected{ false };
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
		a_list.push_back(std::make_unique<Anywhere>());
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
