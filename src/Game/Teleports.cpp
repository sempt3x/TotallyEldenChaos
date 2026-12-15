#include "Game/Teleports.h"

#include "Game/Catalogs.h"
#include "Game/JsonFile.h"
#include "Paths.h"

namespace Chaos::Teleports
{
	namespace
	{
		struct Data
		{
			bool                              includeDlc{ false };
			std::unordered_set<std::uint32_t> exclude{ 11102950 };
			std::vector<Target>               bosses;
		};

		std::mutex g_lock;
		Data       g_data;

		std::vector<Target> DefaultBosses()
		{
			return {
				{ "Margit, das grausame Omen", "Margit, the Fell Omen", 10002951, false },
				{ "Godrick der Verpflanzte", "Godrick the Grafted", 10002950, false },
				{ "Rennala (Große Bibliothek)", "Rennala (Grand Library)", 14002950, false },
				{ "Sternengeißel Radahn", "Starscourge Radahn", 1052382950, false },
				{ "Rykard, Fürst der Blasphemie", "Rykard, Lord of Blasphemy", 16002950, false },
				{ "Morgott (Elden-Thron)", "Morgott (Elden Throne)", 11002950, false },
				{ "Malenia, Göttin der Fäulnis", "Malenia, Goddess of Rot", 15002950, false },
				{ "Maliketh, die Schwarze Klinge", "Maliketh, the Black Blade", 13002950, false },
			};
		}
	}

	void Load()
	{
		Data        data;
		std::string error;
		const auto  json = JsonFile::Load(Paths::TeleportsFile(), error);
		if (!json || !json->is_object()) {
			logger::warn("teleports.json: {} - using the built-in list", error.empty() ? "not an object" : error);
			data.bosses = DefaultBosses();
		} else {
			data.includeDlc = json->value("includeDlc", false);
			if (const auto it = json->find("randomExclude"); it != json->end() && it->is_array()) {
				data.exclude.clear();
				for (const auto& v : *it) {
					if (const auto id = JsonFile::ParseNumber(v)) {
						data.exclude.insert(static_cast<std::uint32_t>(*id));
					}
				}
			}
			if (const auto it = json->find("bossTargets"); it != json->end() && it->is_array()) {
				for (const auto& v : *it) {
					if (!v.is_object()) {
						continue;
					}
					Target target;
					target.name = v.value("name", "");
					target.nameEn = v.value("nameEn", "");
					target.dlc = v.value("dlc", false);
					if (const auto id = v.find("graceId"); id != v.end()) {
						target.graceId = static_cast<std::uint32_t>(JsonFile::ParseNumber(*id).value_or(0));
					}
					if (target.graceId > 1000 && !target.name.empty()) {
						data.bosses.push_back(std::move(target));
					}
				}
			}
		}
		logger::info("teleports.json: {} boss targets, DLC {}, {} excluded", data.bosses.size(), data.includeDlc ? "on" : "off", data.exclude.size());
		std::scoped_lock guard(g_lock);
		g_data = std::move(data);
	}

	bool IncludeDlc()
	{
		std::scoped_lock guard(g_lock);
		return g_data.includeDlc;
	}

	std::vector<Target> BossTargets()
	{
		std::scoped_lock    guard(g_lock);
		std::vector<Target> result;
		for (const auto& target : g_data.bosses) {
			if (g_data.includeDlc || !target.dlc) {
				result.push_back(target);
			}
		}
		return result;
	}

	std::vector<std::uint32_t> RandomCandidates()
	{
		std::scoped_lock           guard(g_lock);
		std::vector<std::uint32_t> result;
		for (const auto& grace : Catalogs::Graces()) {
			if ((g_data.includeDlc || !grace.dlc) && !g_data.exclude.contains(grace.id)) {
				result.push_back(grace.id);
			}
		}
		return result;
	}

	std::string GraceName(std::uint32_t a_graceId)
	{
		for (const auto& grace : Catalogs::Graces()) {
			if (grace.id == a_graceId) {
				return grace.region.empty() ? std::string(grace.name) : std::format("{} ({})", grace.name, grace.region);
			}
		}
		return std::format("#{}", a_graceId);
	}
}
