#include "Legende/Legende.h"

#include <algorithm>
#include <deque>
#include <fstream>
#include <nlohmann/json.hpp>

using json = nlohmann::json;

namespace Legende
{
	namespace
	{
		const char* kHoldCodes[kHolds] = { "WR", "FK", "RE", "HA", "HJ", "PA", "WI", "EM", "RI", "SO" };
		const char* kRoleNames[] = { "commoner", "innkeeper", "bard", "guard", "merchant", "courtier", "jarl", "priest", "child", "beggar", "farmer", "miner", "hermit", "prisoner" };

		Axes ReadAxes(const json& j)
		{
			Axes a;
			if (!j.is_object()) return a;
			a.fame = j.value("fame", 0.0f);
			a.aedric = j.value("aedric", 0.0f);
			a.daedric = j.value("daedric", 0.0f);
			a.law = j.value("law", 0.0f);
			a.crime = j.value("crime", 0.0f);
			a.dependability = j.value("dependability", 0.0f);
			a.ambition = j.value("ambition", 0.0f);
			return a;
		}
		Vis ReadVis(const std::string& s) { return s == "secret" ? Vis::Secret : s == "rumor" ? Vis::Rumor : Vis::Public; }
		NewsSpec ReadNews(const json& j)
		{
			NewsSpec n;
			n.origin = j.contains("origin") ? HoldFromCode(j["origin"].get<std::string>()) : Hold::None;
			n.brisanz = j.value("brisanz", 0.0f);
			n.reach = static_cast<std::uint8_t>(j.value("reach", 0));
			n.vis = ReadVis(j.value("visibility", std::string("public")));
			if (j.contains("topics")) n.topics = j["topics"].get<std::vector<std::string>>();
			n.halfLifeDays = j.value("halfLifeDays", 30.0f);
			n.witnessedOnly = j.value("witnessedOnly", false);
			return n;
		}
		Condition ReadCond(const json& j)
		{
			Condition c;
			if (j.contains("not")) {
				c.kind = Condition::Kind::Not;
				for (auto& s : j["not"]) c.sub.push_back(ReadCond(s));
			} else if (j.contains("any")) {
				c.kind = Condition::Kind::Any;
				for (auto& s : j["any"]) c.sub.push_back(ReadCond(s));
			} else if (j.contains("completed")) {
				c.kind = Condition::Kind::Completed;
			} else if (j.contains("stageDone")) {
				c.kind = Condition::Kind::StageDone;
				c.stage = j["stageDone"].get<int>();
				if (j["quest"].is_object()) { c.plugin = j["quest"].value("plugin", ""); c.formId = j["quest"].value("id", ""); }
				else c.name = j["quest"].get<std::string>();
			} else if (j.contains("dead")) {
				c.kind = Condition::Kind::Dead;
				c.flag = j["dead"].get<bool>();
				if (j["actor"].is_object()) { c.plugin = j["actor"].value("plugin", ""); c.formId = j["actor"].value("id", ""); }
				else c.name = j["actor"].get<std::string>();
			} else if (j.contains("global")) {
				c.kind = Condition::Kind::Global;
				c.name = j["global"].get<std::string>(); c.op = j.value("op", "=="); c.value = std::to_string(j.value("value", 0));
				if (j.contains("form")) { c.plugin = j["form"].value("plugin", ""); c.formId = j["form"].value("id", ""); }
			} else if (j.contains("var")) {
				c.kind = Condition::Kind::Var;
				c.name = j["var"].get<std::string>(); c.op = j.value("op", "==");
				c.value = j["value"].is_string() ? j["value"].get<std::string>() : j["value"].dump();
			} else {
				c.kind = Condition::Kind::Raw;
				c.name = j.dump();
			}
			return c;
		}
		std::optional<json> ReadFile(const std::string& path, std::string& err)
		{
			std::ifstream f(path, std::ios::binary);
			if (!f) { err += "missing " + path + "\n"; return std::nullopt; }
			try {
				return json::parse(f, nullptr, true, true);
			} catch (const std::exception& e) {
				err += path + ": " + e.what() + "\n";
				return std::nullopt;
			}
		}
	}

	const char* HoldCode(Hold h) { return static_cast<std::size_t>(h) < kHolds ? kHoldCodes[static_cast<std::size_t>(h)] : (h == Hold::All ? "ALL" : "-"); }
	Hold HoldFromCode(const std::string& c)
	{
		if (c == "ALL") return Hold::All;
		for (std::size_t i = 0; i < kHolds; ++i)
			if (c == kHoldCodes[i]) return static_cast<Hold>(i);
		return Hold::None;
	}
	Role RoleFromName(const std::string& n)
	{
		for (std::size_t i = 0; i < std::size(kRoleNames); ++i)
			if (n == kRoleNames[i]) return static_cast<Role>(i);
		return Role::Commoner;
	}
	std::uint32_t FactionFlagFromName(const std::string& e)
	{
		static const std::pair<const char*, std::uint32_t> map[] = {
			{ "ForswornFaction", kFacForsworn }, { "ThalmorFaction", kFacThalmor }, { "ThievesGuildFaction", kFacThieves },
			{ "DarkBrotherhoodFaction", kFacDarkBrotherhood }, { "DLC1VampireFaction", kFacVampire }, { "VampireFaction", kFacVampire },
			{ "DLC1DawnguardFaction", kFacDawnguard }, { "SilverHandFaction", kFacSilverHand }, { "GuardFaction", kFacGuard },
			{ "VigilantOfStendarrFaction", kFacVigilant }, { "CompanionsFaction", kFacCompanions }, { "CollegeofWinterholdFaction", kFacCollege },
			{ "BanditFaction", kFacBandit }, { "CWImperialFaction", kFacImperial }, { "CWSonsFaction", kFacStormcloak }
		};
		for (auto& [n, f] : map)
			if (e == n) return f;
		return 0;
	}

	Axes& Axes::operator+=(const Axes& o)
	{
		fame += o.fame; aedric += o.aedric; daedric += o.daedric; law += o.law; crime += o.crime;
		dependability += o.dependability; ambition += o.ambition;
		return *this;
	}
	Axes Axes::operator*(float f) const { return { fame * f, aedric * f, daedric * f, law * f, crime * f, dependability * f, ambition * f }; }

	std::string Lower(std::string s)
	{
		std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return s;
	}

	const QuestDef* Data::Quest(const std::string& edid) const
	{
		auto it = questIndex.find(Lower(edid));
		return it == questIndex.end() ? nullptr : &quests[it->second];
	}
	const ActRule* Data::Act(const std::string& id) const
	{
		for (auto& a : acts)
			if (a.id == id) return &a;
		return nullptr;
	}

	std::string Data::LoadFolder(const std::string& folder)
	{
		std::string err;
		auto P = [&](const char* n) { return folder + "/" + n; };

		// world -------------------------------------------------------------
		if (auto w = ReadFile(P("world.json"), err)) {
			auto& J = *w;
			for (std::size_t i = 0; i < kHolds; ++i) {
				auto& h = J["holds"][kHoldCodes[i]];
				world.hub[i] = h.value("hub", 1.0f);
				auto s = h.value("side", std::string("none"));
				world.side[i] = s == "imperial" ? WarSide::Imperial : s == "stormcloak" ? WarSide::Stormcloak : WarSide::None;
			}
			// BFS hop distances; sea routes add extra hops to entering/leaving
			std::array<std::vector<std::size_t>, kHolds> adj;
			for (std::size_t i = 0; i < kHolds; ++i)
				for (auto& n : J["adjacent"][kHoldCodes[i]]) adj[i].push_back(static_cast<std::size_t>(HoldFromCode(n.get<std::string>())));
			std::array<int, kHolds> extra{};
			if (J.contains("seaRouteExtraHops"))
				for (auto& [k, v] : J["seaRouteExtraHops"].items()) extra[static_cast<std::size_t>(HoldFromCode(k))] = v.get<int>();
			for (std::size_t s = 0; s < kHolds; ++s) {
				// Dijkstra on tiny graph: edge cost 1 + extra of either end
				std::array<int, kHolds> d;
				d.fill(99);
				d[s] = 0;
				std::array<bool, kHolds> done{};
				for (std::size_t it = 0; it < kHolds; ++it) {
					std::size_t u = kHolds;
					for (std::size_t i = 0; i < kHolds; ++i)
						if (!done[i] && (u == kHolds || d[i] < d[u])) u = i;
					if (u == kHolds || d[u] >= 99) break;
					done[u] = true;
					for (auto v : adj[u]) {
						int c = 1 + std::max(extra[u], extra[v]);
						d[v] = std::min(d[v], d[u] + c);
					}
				}
				world.hops[s] = d;
			}
			auto& sp = J["spread"];
			world.daysPerHop[0] = sp["daysPerHop"].value("fast", 1.0f);
			world.daysPerHop[1] = sp["daysPerHop"].value("normal", 3.0f);
			world.daysPerHop[2] = sp["daysPerHop"].value("slow", 7.0f);
			world.saturation[0] = sp["localSaturationDays"].value("fast", 0.25f);
			world.saturation[1] = sp["localSaturationDays"].value("normal", 1.0f);
			world.saturation[2] = sp["localSaturationDays"].value("slow", 3.0f);
			world.visFactor[0] = sp["visibilityFactor"].value("public", 1.0f);
			world.visFactor[1] = sp["visibilityFactor"].value("rumor", 0.45f);
			world.visFactor[2] = sp["visibilityFactor"].value("secret", 0.0f);
			for (int i = 0; i < 5; ++i) world.reachMaxHops[i] = sp["reachMaxHops"][i].get<int>();
			world.listenerBase = J["listeners"].value("base", 0.55f);
			world.roleMult.fill(1.0f);
			for (auto& [k, v] : J["listeners"]["roles"].items()) world.roleMult[static_cast<std::size_t>(RoleFromName(k))] = v.get<float>();
		}

		// quests ------------------------------------------------------------
		// quests.json (vanilla, Skyrim Reputation / Tamriel Renown) + quests_mods.json (other mods of the load order;
		// a quest whose plugin is not loaded simply never matches)
		for (const char* file : { "quests.json", "quests_mods.json" }) {
		if (std::string(file) == "quests_mods.json" && !std::ifstream(P(file))) continue;  // optional
		auto q = ReadFile(P(file), err);
		if (!q) continue;
		{
			for (auto& e : (*q)["quests"]) {
				QuestDef d;
				d.edid = e["edid"].get<std::string>();
				d.name = e.value("name", d.edid);
				if (e["form"].is_object()) { d.plugin = e["form"].value("plugin", ""); d.formId = e["form"].value("id", ""); }
				d.news = ReadNews(e["news"]);
				for (auto& b : e["branches"]) {
					Branch br;
					for (auto& c : b["when"]) br.when.push_back(ReadCond(c));
					br.axes = ReadAxes(b["axes"]);
					if (b.contains("flags")) br.flags = b["flags"].get<std::vector<std::string>>();
					d.branches.push_back(std::move(br));
				}
				questIndex[Lower(d.edid)] = quests.size();
				quests.push_back(std::move(d));
			}
		}
		}

		// deeds -------------------------------------------------------------
		if (auto dj = ReadFile(P("deeds.json"), err)) {
			for (auto& k : (*dj)["kills"]) {
				KillRule r;
				r.id = k["id"].get<std::string>();
				auto& m = k["match"];
				r.isGuard = m.value("isGuard", false);
				r.isCivilian = m.contains("keyword") && m.value("hostileBeforeCombat", true) == false;
				if (m.contains("faction")) r.factions = m["faction"].get<std::vector<std::string>>();
				if (m.contains("race")) r.races = m["race"].get<std::vector<std::string>>();
				r.moral = k.value("moral", 0.0f);
				r.axes = ReadAxes(k.value("axes", json::object()));
				r.dailyCap = k.value("dailyCap", 0);
				if (k.contains("news") && k["news"].is_object()) {
					r.news = ReadNews(k["news"]);
					r.nickname = k["news"].value("nickname", "");
				}
				kills.push_back(std::move(r));
			}
			for (auto& a : (*dj)["acts"]) {
				ActRule r;
				r.id = a["id"].get<std::string>();
				r.moral = a["moral"].is_number() ? a["moral"].get<float>() : 0.0f;  // formula strings are handled in code
				r.axes = ReadAxes(a.value("axes", json::object()));
				r.dailyCap = a.value("dailyCap", 0);
				if (a.contains("news") && a["news"].is_object()) r.news = ReadNews(a["news"]);
				acts.push_back(std::move(r));
			}
		}

		// topics ------------------------------------------------------------
		if (auto tj = ReadFile(P("topics.json"), err)) {
			for (auto& [name, t] : (*tj)["topics"].items()) {
				TopicRule r;
				if (t.contains("holdRelevance"))
					for (auto& [h, v] : t["holdRelevance"].items()) {
						if (h == "*") r.starRel = v.get<float>();
						else if (auto hh = HoldFromCode(h); hh < Hold::Count) r.holdRel[static_cast<std::size_t>(hh)] = v.get<float>();
					}
				r.byWarSide = t.value("byWarSide", false);
				auto s = t.value("side", std::string());
				r.side = s == "imperial" ? WarSide::Imperial : s == "stormcloak" ? WarSide::Stormcloak : WarSide::None;
				r.faithMultiplier = t.value("faithMultiplier", false);
				r.stance = t.value("stance", 0);
				r.dark = t.value("dark", false);
				if (t.contains("factionStance"))
					for (auto& [f, v] : t["factionStance"].items())
						if (auto flag = FactionFlagFromName(f)) r.factionStance.emplace_back(flag, v.get<int>());
				if (t.contains("roleRelevance"))
					for (auto& [ro, v] : t["roleRelevance"].items()) r.roleRel[static_cast<std::size_t>(RoleFromName(ro))] = v.get<float>();
				topics[name] = r;
			}
		}

		// titles ------------------------------------------------------------
		if (auto tj = ReadFile(P("titles.json"), err)) {
			for (auto& t : (*tj)["titles"]) {
				TitleDef d;
				d.id = t["id"].get<std::string>();
				d.name = t["name"].get<std::string>();
				d.kind = t["kind"].get<std::string>();
				d.tone = t.value("tone", "");
				d.price = t.value("price", 0);
				d.minFame = t.value("minFame", 0);
				if (t.contains("minMoral")) d.minMoral = t["minMoral"].get<int>();
				if (t.contains("maxMoral")) d.maxMoral = t["maxMoral"].get<int>();
				d.fadeDays = t.value("fadeDays", 0.0f);
				d.dragon = t.value("dragon", false);
				d.suffix = t.value("suffix", false);
				if (t.contains("when")) {
					auto& w = t["when"];
					d.questDone = w.value("quest", "");
					if (w.contains("stat"))
						for (auto& [k, v] : w["stat"].items()) d.stats[k] = v.get<int>();
					if (w.contains("moral")) {
						int m = w["moral"].get<int>();
						if (m >= 0) d.moralAtLeast = m; else d.moralAtMost = m;
					}
					d.side = w.value("side", "");
					if (w.contains("any")) {
						auto& a = w["any"];
						if (a.contains("quest")) for (auto& q : a["quest"]) d.anyQuests.push_back(q.get<std::string>());
						if (a.contains("stat")) for (auto& [k, v] : a["stat"].items()) d.anyStats[k] = v.get<int>();
					}
				}
				titles.push_back(std::move(d));
			}
		}
		// Skyrim Reputation stat terms -------------------------------------
		if (auto sj = ReadFile(P("srstats.json"), err)) {
			auto& J = *sj;
			srStats = {};
			if (J.contains("axisMult"))
				for (auto& [k, v] : J["axisMult"].items()) srStats.axisMult[k] = v.get<float>();
			if (J.contains("keptUnderCowl"))
				for (auto& n : J["keptUnderCowl"]) srStats.keptUnderCowl.insert(n.get<std::string>());
			if (J.contains("thalmor")) {
				auto& t = J["thalmor"];
				srStats.thalmorKillMult = t.value("killMult", 0.1f);
				srStats.thalmorQuestMult = t.value("questMult", 1.0f);
				srStats.thalmorThreshold = t.value("threshold", 5.0f);
				if (t.contains("factions")) srStats.thalmorFactions = t["factions"].get<std::vector<std::string>>();
			}
			for (auto& r : J["rules"]) {
				SrStatRule x;
				x.id = r.value("id", "");
				x.axis = r.value("axis", "");
				if (r.contains("stat")) x.terms.emplace_back(r["stat"].get<std::string>(), 1.0f);
				if (r.contains("terms"))
					for (auto& [k, v] : r["terms"].items()) x.terms.emplace_back(k, v.get<float>());
				x.div = r.value("div", 1.0f);
				x.truncate = r.value("truncate", false);
				x.cap = r.value("cap", 0);
				x.mult = r.value("mult", 1.0f);
				x.nom = r.value("nom", 1.0f);
				x.sign = r.value("sign", 1.0f);
				x.racism = r.value("racism", false);
				if (x.nom == 0 || x.div == 0) { err += "srstats.json: rule " + x.id + " divides by 0\n"; continue; }
				srStats.rules.push_back(std::move(x));
			}
		}
		return err;
	}
}
