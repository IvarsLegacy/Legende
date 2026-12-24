// Legende - other mods of the load order that count for Legende (data/modlinks.json, docs/Modliste-Kandidaten.md).
// Quest ratings of mod quests are in data/quests_mods.json (same format as quests.json, read by the core). This file
// handles what is not a quest rating: a house / shop bought in another mod (purchase quest stage, deed or key in the
// inventory, a "bought" global), other one-off acts. Each link fires once per save.
//   when: stage ["plugin|id", n] | item "plugin|id" (in the player's inventory) | global ["plugin|id", min] | perk "plugin|id"
//   then: act (deeds.json id, recorded in "hold"), estate (type: house shop inn farm mine special -> estates_owned),
//         stat {key: add}
// A link whose plugin is not loaded never fires.
// topics: {id, line "plugin|INFO id", act}: an NPC speaks that dialogue line (TESTopicInfoEvent) -> the act, in the speaker's
// hold, each time (the act's dailyCap limits farming). Immersive Speechcraft: mugging, begging, gifts, provoking, tricks.
#include "Plugin.h"

#include <nlohmann/json.hpp>

#include <fstream>

namespace LGD::ModLinks
{
	using namespace Legende;
	namespace
	{
		struct Link { std::string id, act, estate, hold; nlohmann::json when, stat; };
		std::vector<Link> g_links;
		std::set<std::string> g_plugins;  // every plugin a link refers to (one switch per mod)
		struct TopicLink { std::string id, line, act; RE::FormID form = 0; bool looked = false; };
		std::vector<TopicLink> g_topics;

		void Collect(const nlohmann::json& j)
		{
			if (j.is_string()) { const auto s = j.get<std::string>(); if (auto b = s.find('|'); b != std::string::npos && b > 4) g_plugins.insert(s.substr(0, b)); }
			else if (j.is_array() || j.is_object()) for (auto& x : j) Collect(x);
		}

		RE::TESForm* Resolve(const std::string& spec)
		{
			const auto bar = spec.find('|');
			if (bar == std::string::npos) return nullptr;
			auto dh = RE::TESDataHandler::GetSingleton();
			const auto plugin = spec.substr(0, bar);
			if (!Integr::PluginOn(plugin)) return nullptr;  // mod missing or its link switched off: the link never fires
			return dh->LookupForm(static_cast<RE::FormID>(std::stoul(spec.substr(bar + 1), nullptr, 16)), plugin);
		}

		bool Holds(const nlohmann::json& w)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			if (!pc || w.empty()) return false;
			for (auto& [k, v] : w.items()) {
				if (k == "stage") {
					const auto spec = v[0].get<std::string>();
					if (!Resolve(spec)) return false;
					const auto bar = spec.find('|');
					if (!GameQuery().stageDone(spec.substr(0, bar), spec.substr(bar + 1), v[1].get<int>())) return false;
				} else if (k == "item") {
					auto f = Resolve(v.get<std::string>());
					auto obj = f ? f->As<RE::TESBoundObject>() : nullptr;
					if (!obj || pc->GetItemCount(obj) <= 0) return false;
				} else if (k == "global") {
					auto f = Resolve(v[0].get<std::string>());
					auto g = f ? f->As<RE::TESGlobal>() : nullptr;
					if (!g || g->value < v[1].get<float>()) return false;
				} else if (k == "perk") {
					auto f = Resolve(v.get<std::string>());
					auto perk = f ? f->As<RE::BGSPerk>() : nullptr;
					if (!perk || !pc->HasPerk(perk)) return false;
				} else return false;
			}
			return true;
		}
	}

	void Load(const std::string& dataFolder)
	{
		std::ifstream f(dataFolder + "/modlinks.json");
		auto j = nlohmann::json::parse(f, nullptr, false);
		if (j.is_discarded() || !j.contains("links")) { spdlog::info("modlinks.json missing"); return; }
		for (auto& l : j["links"]) {
			Link x;
			x.id = l.value("id", "");
			x.when = l.value("when", nlohmann::json::object());
			x.act = l.value("act", "");
			x.estate = l.value("estate", "");
			x.hold = l.value("hold", "");
			x.stat = l.value("stat", nlohmann::json::object());
			Collect(x.when);
			if (!x.id.empty()) g_links.push_back(std::move(x));
		}
		for (auto& t : j.value("topics", nlohmann::json::array())) {
			TopicLink x{ t.value("id", ""), t.value("line", ""), t.value("act", "") };
			Collect(t["line"]);
			if (!x.id.empty() && !x.line.empty() && !x.act.empty()) g_topics.push_back(std::move(x));
		}
		spdlog::info("mod links: {}, dialogue links: {}", g_links.size(), g_topics.size());
	}

	// game thread (TESTopicInfoEvent, Events.cpp): an NPC just began a dialogue line
	void OnTopic(RE::FormID info, RE::TESObjectREFR* speaker)
	{
		if (g_topics.empty() || !speaker) return;
		for (auto& x : g_topics) {
			if (!x.looked) {  // resolve once; the switch is checked each time below
				x.looked = true;
				const auto bar = x.line.find('|');
				if (auto f = RE::TESDataHandler::GetSingleton()->LookupForm(static_cast<RE::FormID>(std::stoul(x.line.substr(bar + 1), nullptr, 16)), x.line.substr(0, bar)))
					x.form = f->GetFormID();
			}
			if (!x.form || x.form != info || !Integr::PluginOn(x.line.substr(0, x.line.find('|')))) continue;
			auto pc = RE::PlayerCharacter::GetSingleton();
			std::scoped_lock l(Lock());
			auto& c = Engine();
			c.RecordAct(x.act, Now(), HoldOfRef(speaker), Witnesses(pc, 1500.0f));
			c.AddStat("modtopic:" + x.id, Now());
			spdlog::info("dialogue link {}: {} -> act {}", x.id, speaker->GetDisplayFullName() ? speaker->GetDisplayFullName() : "?", x.act);
			return;
		}
	}

	std::vector<std::string> Plugins() { return { g_plugins.begin(), g_plugins.end() }; }

	// game thread, on events (kHouse)
	void Tick()
	{
		if (g_links.empty()) return;
		auto pc = RE::PlayerCharacter::GetSingleton();
		std::scoped_lock l(Lock());
		auto& c = Engine();
		bool estates = false;
		for (auto& x : g_links) {
			const auto key = "modlink:" + x.id;
			if (c.Stat(key) || !Holds(x.when)) continue;
			c.state.stats[key] = 1;
			const Hold h = x.hold.empty() ? HoldOfRef(pc) : HoldFromCode(x.hold);
			if (!x.act.empty()) c.RecordAct(x.act, Now(), h, Witnesses(pc, 1500.0f));
			if (!x.estate.empty()) { c.AddStat("estates_mods", Now()); c.AddStat("estates_mods_" + x.estate, Now()); estates = true; }
			for (auto& [k, v] : x.stat.items()) c.AddStat(k, Now(), v.get<int>());
			spdlog::info("mod link {} fired", x.id);
		}
		if (estates) Estates::RecountOwned();
	}
}
