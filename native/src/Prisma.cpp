// Legende - the Book of Legend: one web page for everything (view/Legende/menu.html), shown by Prisma UI or, when Prisma UI
// is not installed, by Magelight UI (same page, loaded from Data\PrismaUI\views\Legende by its absolute path).
// Opened by the lesser power "Book of Legend" (Legende.esp 0x890, no cost) or by activating a property sign.
// Tabs: Overview, Standing, Effects, Reputation, Titles, Property, Chronicle, Statistics, Settings; sub pages for long lists and
// the page of a single property. The overview is the long main page with the most important values (user wish 2026-12-18);
// the other pages keep one topic each. Controller first (gamepad forwarded below). All texts English (the game is English).
// The page sends lgSend("close" | "back" | "tab:<id>" | "act:<action>"); actions run on the game thread, then the page is redrawn.
#include "Plugin.h"
#include "Legende/Econ.h"
#include "PrismaUI_API.h"
#include "MagelightUI_API.h"

#include <SimpleIni.h>

#include <nlohmann/json.hpp>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <thread>

namespace LGD { void TranslateJson(nlohmann::json& j, const char* key = nullptr); }  // Translate.cpp

namespace LGD::Book
{
	using namespace Legende;
	using json = nlohmann::json;

	namespace
	{
		PRISMA_UI_API::IVPrismaUI1* prisma = nullptr;
		PrismaView                  view = 0;
		// Magelight UI (second host): its own API, views, UI mode; used only when Prisma UI is missing
		namespace ML = MAGELIGHT_API;
		const ML::MagelightApi4* ml = nullptr;
		ML::ModId                mlMod = 0;
		ML::ViewId               mlView = 0;
		std::atomic<bool>           ready = false;
		bool                        open = false;
		std::string                 tab = "overview", estate, sub, message;  // sub: a sub page of the tab ("unearned", "market:WR" ...)
		bool                        atSign = false;  // opened at a property sign: a small window for this one property, back closes it
		// Esc / B safety net: the page answers every key with lgSend; if it stays silent (page script broken, listener not
		// registered), the player would be stuck in a focused window. Nexus report 24.12. (1.6.640): no way out at a sign.
		std::atomic<std::uint32_t>  g_escGen = 0, g_answered = 0;
		void WatchEscape();
		void MarkOpened();  // below, next to the input sink

		// --- the two hosts behind one small set of calls ---
		bool UiValid()
		{
			if (prisma) return prisma->IsValid(view);
			return ml && mlView && ml->IsViewValid(mlView);
		}
		void UiInvoke(const std::string& js)  // UI thread for Prisma; Magelight takes any thread
		{
			if (prisma) { if (prisma->IsValid(view)) prisma->Invoke(view, js.c_str()); }
			else if (ml && mlView) ml->InvokeJS(mlView, js.c_str());
		}
		void UiShowFocus(const std::string& js)
		{
			if (prisma) {
				if (!prisma->IsValid(view)) return;
				prisma->Show(view);
				prisma->Invoke(view, js.c_str());
				prisma->Focus(view, true);
			} else if (ml && mlView) {
				ml->ShowView(mlView, true);
				ml->InvokeJS(mlView, js.c_str());
				const auto r = ml->RequestUIMode(mlView, ML::kUIModeFlagPause);  // paused, as with Prisma
				if (r != ML::Result::Ok) spdlog::warn("Magelight UI refused the book (result {}): another page holds the UI", static_cast<int>(r));
			}
		}
		void UiHide()
		{
			if (prisma) {
				if (!prisma->IsValid(view)) return;
				prisma->Unfocus(view);
				prisma->Hide(view);
				// 1.3.3 (Nexus 31.12., 1.6.1170: still no way out at a sign): check that the window really let go, a moment later
				std::thread([] {
					std::this_thread::sleep_for(std::chrono::milliseconds(300));
					SKSE::GetTaskInterface()->AddUITask([] {
						if (open || !prisma || !prisma->IsValid(view)) return;
						const bool focus = prisma->HasFocus(view), shown = !prisma->IsHidden(view);
						if (!focus && !shown) return;
						spdlog::warn("book still {} after closing - hiding it again", focus ? "focused" : "shown");
						prisma->Hide(view);
						prisma->Unfocus(view);
					});
				}).detach();
			}
			else if (ml && mlView) { ml->ReleaseUIMode(mlMod); ml->ShowView(mlView, false); }
		}

		// look of the book (Settings > Book), kept in Legende.ini [Book]
		const std::pair<const char*, const char*> kThemes[] = { { "gold", "Nordic Gold" }, { "parchment", "Parchment" }, { "frost", "Frost" }, { "daedric", "Daedric" }, { "dwemer", "Dwemer" },
			{ "rose", "Gothic Rose" }, { "juniper", "Juniper" }, { "sapphire", "Sapphire" }, { "burgundy", "Burgundy" }, { "violet", "Midnight Violet" }, { "goldsilver", "Gold and Silver" } };
		std::string g_theme = "gold";
		bool        g_colors = true, g_bookLoaded = false;
		const std::string kIni = "Data/SKSE/Plugins/Legende/Legende.ini";
		void LoadBookLook()
		{
			if (g_bookLoaded) return;
			g_bookLoaded = true;
			CSimpleIniA ini;
			ini.SetUnicode();
			ini.LoadFile(kIni.c_str());
			g_theme = ini.GetValue("Book", "Theme", "gold");
			g_colors = ini.GetBoolValue("Book", "Colors", true);
		}
		void SaveBookLook()
		{
			CSimpleIniA ini;
			ini.SetUnicode();
			ini.LoadFile(kIni.c_str());
			ini.SetValue("Book", "Theme", g_theme.c_str());
			ini.SetBoolValue("Book", "Colors", g_colors);
			if (ini.SaveFile(kIni.c_str()) < 0) spdlog::warn("could not write {}", kIni);
		}
		const char* ThemeName(const std::string& id)
		{
			for (auto& [k, n] : kThemes) if (id == k) return n;
			return kThemes[0].second;
		}

		const std::pair<const char*, const char*> kTabs[] = { { "overview", "Overview" }, { "standing", "Standing" }, { "effects", "Effects" },
			{ "axes", "Reputation" }, { "titles", "Titles" }, { "property", "Property" }, { "chronicle", "Chronicle" }, { "stats", "Statistics" },
			{ "settings", "Settings" } };

		const char* TypeLabel(const std::string& t)
		{
			if (t == "house") return "House";
			if (t == "shop") return "Shop";
			if (t == "inn") return "Inn";
			if (t == "farm") return "Farm";
			if (t == "mine") return "Mine";
			if (t == "special") return "Special";
			return "Property";
		}
		// painted art for the page (view/Legende/img): hold crest, property type icon, property painting
		std::string Crest(Hold h)
		{
			if (h == Hold::None) return "";
			std::string c = HoldCode(h);
			for (auto& ch : c) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
			return c == "so" ? "rr" : c;  // Solstheim: Raven Rock's crest
		}
		const char* TypeIcon(const std::string& t)
		{
			if (t == "house") return "house";
			if (t == "shop") return "shop";
			if (t == "inn") return "inn";
			if (t == "farm") return "farm";
			if (t == "mine") return "mine";
			return "crown";
		}
		std::string EstateArt(const Property& p)
		{
			std::string n = p.name;
			for (auto& ch : n) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
			if (n.find("mill") != std::string::npos) return "estate_mill";
			if (n.find("stable") != std::string::npos) return "estate_stable";
			if (p.type == "house" || p.type == "shop" || p.type == "inn" || p.type == "farm" || p.type == "mine") return "estate_" + p.type;
			return "estate_special";
		}
		const char* RentLabel(int lvl)  // rent level 0..4
		{
			static const char* n[] = { "No rent", "Low rent", "Usual rent", "High rent", "Extortionate rent" };
			return n[std::clamp(lvl, 0, 4)];
		}
		const char* BuyWithRent(int lvl)
		{
			static const char* n[] = { "Buy, no rent", "Buy with low rent", "Buy with usual rent", "Buy with high rent", "Buy with extortionate rent" };
			return n[std::clamp(lvl, 0, 4)];
		}
		std::string Gold(int g) { return g >= 10000000 ? std::string(Tr("not for sale")) : std::to_string(g) + Tr(" gold"); }
		std::string Signed(float v) { return fmt::format("{:+.0f}", v); }
		// a deed's moral points; empty when it only spreads fame (a paid good word, a notice board job): "+0" reads like a bug
		std::string DeedValue(float v) { return std::abs(v) < 0.5f ? std::string() : Signed(v); }
		// when it happened, the way people say it ("day 214" means nothing to a player; tests that age news gave "day -8")
		std::string Ago(double day, double now)
		{
			const int n = static_cast<int>(std::floor(std::max(0.0, now - day)));
			if (n == 0) return "today";
			if (n == 1) return "yesterday";
			return TrF("{} days ago", n);
		}
		// 1.3.0: texts of menu.html (T("...") there) - translation template entries
		constexpr const char* kViewTexts[] = { "The legend of", "you", "no title yet", "Thane here", "Outcast", "Morality", "Fame", "Standing", "Nothing here yet.", "On", "Off", "Folded away. ", "E or click", " opens this section.", " folds this section away.", "Open", "Fold", "Choose", "Select", "Back", "Close", "page", "Book of Legend" };  // TRWORDS
		// level words: shown translated, the English word stays in "lvl" for the page's badge colours  // TRWORDS
		constexpr const char* kLevelWords[] = { "neutral", "good", "virtuous", "radiant", "holy", "tainted", "corrupted", "depraved", "demonic", "hated", "suspected", "distrusted", "stranger", "familiar", "honored", "revered", "unknown", "known locally", "known", "famous", "renowned", "legendary" };  // TRWORDS
		const char* MoralWord(float v)
		{
			const float a = std::abs(v);
			if (a < 100) return "neutral";
			if (v > 0) return a < 250 ? "good" : a < 400 ? "virtuous" : a < 480 ? "radiant" : "holy";
			return a < 250 ? "tainted" : a < 350 ? "corrupted" : a < 480 ? "depraved" : "demonic";
		}
		const char* StandingWord(float s)  // Tamriel Renown's tiers
		{
			if (s <= -60) return "hated";
			if (s <= -25) return "suspected";
			if (s <= -10) return "distrusted";
			if (s < 15) return "stranger";
			if (s < 40) return "familiar";
			if (s < 75) return "honored";
			return "revered";
		}
		const char* FameWord(float f)
		{
			if (f < 50) return "unknown";
			if (f < 150) return "known locally";
			if (f < 300) return "known";
			if (f < 500) return "famous";
			if (f < 750) return "renowned";
			return "legendary";
		}
		std::string WornTitle(const Core& c)
		{
			for (auto& t : c.data.titles) if (t.id == c.state.activeTitle) return UI::TitleName(t.name);
			return "";
		}

		json Row(std::string group, std::string name, std::string a = "", std::string b = "", std::string c = "")
		{
			return json{ { "group", std::move(group) }, { "name", std::move(name) }, { "a", std::move(a) }, { "b", std::move(b) }, { "c", std::move(c) } };
		}
		json Card(const std::string& label, const std::string& value) { return json{ { "label", label }, { "value", value } }; }
		json GoRow(std::string group, std::string name, std::string action, std::string detail, std::string c = "")
		{
			auto r = Row(std::move(group), std::move(name), "", "", std::move(c));
			r["action"] = std::move(action);
			r["go"] = true;
			r["detail"] = std::move(detail);
			return r;
		}

		// ------------------------------------------------------------------------------------------- pages
		std::string RumourLabel(Core& c, const std::string& coreTarget);  // rumours section below
		// Overview: the main page. Everything important at one glance, scrolls with up / down; A on a row opens its page.
		void PageOverview(json& d, Core& c, double now)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			const Hold here = pc ? HoldOfRef(pc) : Hold::None;
			const float m = c.Moral(), fame = c.Fame();
			const std::string worn = WornTitle(c);
			// hero banner: who you are and how Skyrim sees you
			{
				int owned = 0, thane = 0, week = 0;
				for (auto& p : Estates::All()) if (Estates::Level(p) > 0) { ++owned; week += Estates::IncomeWeek(p); }
				for (std::size_t i = 0; i < kHolds; ++i) if (IsThaneOf(static_cast<Hold>(i))) ++thane;
				json hero;
				hero["name"] = pc && pc->GetDisplayFullName() ? pc->GetDisplayFullName() : "";
				hero["title"] = worn;
				hero["moral"] = { { "value", m }, { "word", MoralWord(m) } };
				hero["fame"] = { { "value", fame }, { "word", FameWord(fame) } };
				if (here != Hold::None) {
					const float s = c.HoldStanding(here, now);
					hero["here"] = { { "hold", UI::HoldLabel(here) }, { "value", s }, { "word", StandingWord(s) }, { "thane", IsThaneOf(here) }, { "crest", Crest(here) } };
				}
				hero["outcast"] = c.state.outcast;
				d["hero"] = hero;
				d["chips"] = json::array({
					json{ { "icon", "sword" }, { "label", "Kills" }, { "value", std::to_string(c.Stat(EthosStat(0))) }, { "go", "stats" } },
					json{ { "icon", "hand" }, { "label", "Thefts" }, { "value", std::to_string(c.Stat(EthosStat(1))) }, { "go", "stats" } },
					json{ { "icon", "scroll" }, { "label", "Quests" }, { "value", std::to_string(c.Stat("game:Quests Completed")) }, { "go", "stats" } },
					json{ { "icon", "crown" }, { "label", "Thane" }, { "value", fmt::format("{} / 9", thane) }, { "go", "standing" } },
					json{ { "icon", "house" }, { "label", "Property" }, { "value", std::to_string(owned) }, { "go", "property" } },
					json{ { "icon", "coin" }, { "label", "Per week" }, { "value", Gold(week) }, { "go", "property" } } });
				d["closed"] = json::array({ "You", "Skyrim", "Property", "Numbers" });  // folded until opened; the banner already shows the gist
			}
			auto& rows = d["rows"];
			const auto e = c.Effects(here, now);

			// needs attention
			const char* att = "Needs attention";
			if (Estates::GoldWaiting() > 0) {
				auto r = Row(att, "Collect income", "", "", Gold(Estates::GoldWaiting()));
				r["action"] = "collect";
				r["detail"] = "Your steward pays out what your properties have earned.";
				rows.push_back(r);
			}
			if (e.guardsHostile) rows.push_back(GoRow(att, "The guards here attack you", "goto:standing", "Your standing in this hold is too low."));
			const auto& v = Verdacht();
			if (v.vampire > 0) rows.push_back(GoRow(att, "People whisper you are a vampire", "rumours:vampire", "Feed regularly and keep away from people after feeding. Or pay someone to tell a different story.", fmt::format("{} / 9", v.vampire)));
			if (v.werewolf > 0) rows.push_back(GoRow(att, "People whisper you are a werewolf", "rumours:werewolf", "Transform less often and stay away from people after a transformation. Or pay someone to tell a different story.", fmt::format("{} / 9", v.werewolf)));
			if (auto dark = c.DarkRumours(here, now); !dark.empty())
				rows.push_back(GoRow(att, "Dark stories about you go round", "rumours", "Bold people may attack you. Pay someone to tell a different story.", std::to_string(dark.size())));
			for (auto& p : c.PendingRumours())
				rows.push_back(GoRow(att, "Your story is on its way", "rumours", RumourLabel(c, p.target) + " (" + UI::HoldLabel(p.hold) + ")", fmt::format("{} %", p.chance)));
			if (c.disguised) { auto r = Row(att, "Gray Cowl: nobody recognises you", "", "", "hooded"); r["detail"] = "Whatever you do now is blamed on the Gray Fox."; rows.push_back(r); }
			if (c.state.outcast) { auto r = Row(att, "You are an outcast", "", "", "!"); r["detail"] = "The holds are hostile, the riffraff takes you in. Above -350 morality you are forgiven."; rows.push_back(r); }

			// latest news
			{
				int shown = 0;
				for (auto it = c.state.deeds.rbegin(); it != c.state.deeds.rend() && shown < 8; ++it) {
					const auto& dd = *it;
					if (dd.news.vis == Vis::Secret && !dd.surfaced) continue;
					++shown;
					const float moral = dd.moral + dd.axes.MoralScore() * c.settings.axisToMoral;
					auto r = GoRow("Latest news", UI::DeedLabel(c, dd), "goto:chronicle", "What people tell about you. The whole list is in the Chronicle.", DeedValue(moral));
					r["a"] = Ago(dd.day, now);
					if (dd.news.origin != Hold::None) r["b"] = UI::HoldLabel(dd.news.origin);
					rows.push_back(r);
				}
				if (!shown) rows.push_back(GoRow("Latest news", "Nobody has heard of you yet", "goto:chronicle", "Deeds become news when people see them or hear of them."));
			}

			// you
			const char* you = "You";
			{
				auto r = GoRow(you, "Morality", "goto:axes", "From -500 (demonic) to +500 (holy). Good and evil deeds change it; the six reputation axes feed into it.", Signed(m));
				r["a"] = MoralWord(m);
				r["bar"] = m / 5.0f;
				rows.push_back(r);
			}
			{
				auto r = GoRow(you, "Fame", "goto:chronicle", "0 to 1000. Grows when word of your deeds spreads. Famous heroes make even small deeds news.", fmt::format("{:.0f} / 1000", fame));
				r["a"] = FameWord(fame);
				r["bar"] = fame / 10.0f;
				rows.push_back(r);
			}
			{
				std::string names;
				for (auto& id : c.ActiveNicknames(now))
					for (auto& t : c.data.titles) if (t.id == id) names += (names.empty() ? "" : ", ") + UI::TitleName(t.name);
				auto r = GoRow(you, "Title", "goto:titles", "The title you wear stands with your name, and people address you by it.", worn.empty() ? "none" : worn);
				if (!names.empty()) r["a"] = Tr("nicknames: ") + names;
				rows.push_back(r);
			}

			// here
			if (here != Hold::None) {
				const std::string grp = std::string(Tr("Here: ")) + UI::HoldLabel(here);
				const float s = c.HoldStanding(here, now);
				auto r = GoRow(grp, "Standing", "goto:standing", "-100 to +100. Rises when people here hear of good deeds.", Signed(s));
				r["a"] = StandingWord(s);
				r["lvl"] = StandingWord(s);
				if (Realm::PlayerRules(here)) r["b"] = "you are Jarl here";  // Realmforge
				else if (IsThaneOf(here)) r["b"] = "you are Thane here";
				r["bar"] = s;
				rows.push_back(r);
				if (c.settings.gameEffects) {
					auto pct = [](float mult) { return fmt::format("{:+.0f} %", (mult - 1.0f) * 100.0f); };
					rows.push_back(GoRow(grp, "Prices at merchants", "goto:effects", "Buying / selling compared to normal prices, depending on your standing here.",
						Tr("buy ") + pct(e.barterBuyMult) + Tr(" / sell ") + pct(e.barterSellMult)));
					if (e.fleeChance > 0) rows.push_back(GoRow(grp, "People flee from you", "goto:effects", "Your soul is so dark that people who know you, or see the marks on you, run away. Not guards, not the bold.", fmt::format("{:.0f} %", e.fleeChance * 100)));
				}
			}

			// all holds: best and worst
			{
				Hold best = Hold::None, worst = Hold::None;
				float bs = -1000, ws = 1000;
				int thane = 0;
				for (std::size_t i = 0; i < kHolds; ++i) {
					const Hold h = static_cast<Hold>(i);
					const float s = c.HoldStanding(h, now);
					if (s > bs) { bs = s; best = h; }
					if (s < ws) { ws = s; worst = h; }
					if (IsThaneOf(h)) ++thane;
				}
				if (best != Hold::None) { auto r = GoRow("Skyrim", "Best standing", "goto:standing", "The hold that thinks best of you.", Signed(bs)); r["a"] = UI::HoldLabel(best); r["bar"] = bs; r["crest"] = Crest(best); rows.push_back(r); }
				if (worst != Hold::None && worst != best) { auto r = GoRow("Skyrim", "Worst standing", "goto:standing", "The hold that thinks least of you.", Signed(ws)); r["a"] = UI::HoldLabel(worst); r["bar"] = ws; r["crest"] = Crest(worst); rows.push_back(r); }
				rows.push_back(GoRow("Skyrim", "Thane of", "goto:standing", "In how many holds you are Thane.", TrF("{} holds", thane)));
			}

			// property
			{
				int owned = 0, week = 0;
				for (auto& p : Estates::All()) if (Estates::Level(p) > 0) { ++owned; week += Estates::IncomeWeek(p); }
				rows.push_back(GoRow("Property", "Properties", "goto:property", "Houses, shops, inns, farms and mines you own.", std::to_string(owned)));
				if (owned) rows.push_back(GoRow("Property", "Income per week", "goto:property", "What your properties earn each week, before the miners' wages.", Gold(week)));
			}

			// numbers
			rows.push_back(GoRow("Numbers", "Kills", "goto:stats", "Everyone and everything you have killed, by kind under Statistics.", std::to_string(c.Stat(EthosStat(0)))));
			rows.push_back(GoRow("Numbers", "Quests completed", "goto:stats", "From the game's own statistics.", std::to_string(c.Stat("game:Quests Completed"))));
			d["hint"] = "Up / down scrolls; LB / RB or A / D turns the page.";
		}

		// Standing: one row per hold
		void PageStanding(json& d, Core& c, double now)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			const Hold here = pc ? HoldOfRef(pc) : Hold::None;
			for (std::size_t i = 0; i < kHolds; ++i) {
				const Hold h = static_cast<Hold>(i);
				const float s = c.HoldStanding(h, now);
				std::string note = h == here ? "you are here" : "";
				if (IsThaneOf(h)) note += note.empty() ? "Thane" : ", Thane";
				auto r = Row("", UI::HoldLabel(h), StandingWord(s), note, Signed(s));
				r["lvl"] = StandingWord(s);
				r["bar"] = s;
				r["crest"] = Crest(h);
				r["detail"] = std::string("Standing from -100 to +100. ") + (IsThaneOf(h) ? "You are Thane here." : "It rises when people here hear of good deeds.");
				d["rows"].push_back(r);
			}
		}

		// ------------------------------------------------------------------ rumours (Effects > Rumours)
		// the page names targets without colons (sub pages go back at the last colon): vampire, werewolf, praise, d<deed id>
		std::string CoreTarget(const std::string& t) { return t.size() > 1 && t[0] == 'd' && std::isdigit(static_cast<unsigned char>(t[1])) ? "deed:" + t.substr(1) : t; }
		std::string PageTarget(const DarkRumour& r) { return r.kind == "deed" ? "d" + std::to_string(r.deedId) : r.kind; }

		std::string RumourLabel(Core& c, const std::string& coreTarget)
		{
			if (coreTarget == "vampire") return "People whisper you are a vampire";
			if (coreTarget == "werewolf") return "People whisper you are a werewolf";
			if (coreTarget == "praise") return "A good word about you";
			for (auto& dd : c.state.deeds)
				if ("deed:" + std::to_string(dd.id) == coreTarget) return UI::DeedLabel(c, dd);
			return "A story about you";
		}

		// who would spread it: the nearest bard, innkeeper or beggar within a few steps
		struct Spreader { RE::Actor* a = nullptr; Role role = Role::Commoner; bool capital = false; };
		Spreader FindSpreader()
		{
			Spreader s;
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto pl = RE::ProcessLists::GetSingleton();
			if (!pc || !pl) return s;
			float best = 900.0f;
			pl->ForEachHighActor([&](RE::Actor* a) {
				if (a && a != pc && !a->IsDead() && a->Is3DLoaded() && !a->IsHostileToActor(pc) && !a->IsInCombat()) {
					const float dist = a->GetPosition().GetDistance(pc->GetPosition());
					const Role r = ListenerOf(a).role;
					if (dist < best && (r == Role::Bard || r == Role::Innkeeper || r == Role::Beggar)) { best = dist; s.a = a; s.role = r; }
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			for (auto loc = pc->GetCurrentLocation(); loc && !s.capital; loc = loc->parentLoc) s.capital = loc->HasKeywordString("LocTypeCity");
			return s;
		}
		const char* RoleWord(Role r) { return r == Role::Bard ? "bard" : r == Role::Innkeeper ? "innkeeper" : "beggar"; }

		std::string PayRumour(const std::string& pageTarget, int tier)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			auto gold = RE::TESForm::LookupByID<RE::TESBoundObject>(0xF);
			const auto sp = FindSpreader();
			if (!pc || !gold) return "";
			if (!sp.a) return "Nobody here to spread it. Find a bard, an innkeeper or a beggar.";
			const int price = Core::RumourPrice(tier);
			if (pc->GetItemCount(gold) < price) return "You don't have enough gold for that.";
			std::string why;
			if (!Engine().StartRumour(CoreTarget(pageTarget), tier, sp.role, HoldOfRef(pc), sp.capital, Now(), why)) return why;
			pc->RemoveItem(gold, price, RE::ITEM_REMOVE_REASON::kRemove, nullptr, sp.a);
			spdlog::info("rumour paid: {} tier {} via {} ({}), {} gold", CoreTarget(pageTarget), tier, sp.a->GetDisplayFullName(), RoleWord(sp.role), price);
			sub = "rumours";
			return TrF("{} takes the gold. Word gets round within a day.", sp.a->GetDisplayFullName());
		}

		void PageRumours(json& d, Core& c, double now, Hold here)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			const int gold = pc ? ActorGold(pc) : 0;
			const auto sp = FindSpreader();
			auto& rows = d["rows"];
			const auto pend = c.PendingRumours();
			d["summary"] = json::array({ Card("spreads it", sp.a ? std::string(sp.a->GetDisplayFullName()) : std::string("nobody near")),
				Card("your gold", Gold(gold)), Card("on its way", std::to_string(pend.size())) });
			const std::string target = sub.size() > 8 ? sub.substr(8) : "";
			if (!target.empty()) {  // the three offers for one story
				const std::string ct = CoreTarget(target);
				const bool busy = c.Stat("rumour:" + ct + ":due") != 0;
				d["sub"] = RumourLabel(c, ct);
				const char* names[] = { "", "A word in passing", "A well-told story", "Spread far and wide" };
				for (int t = 1; t <= 3; ++t) {
					const int chance = Core::RumourChance(t, sp.role, sp.capital);
					auto r = Row("Pay for it", names[t], sp.a ? TrF("{} % believed", chance) : "", "", Gold(Core::RumourPrice(t)));
					r["action"] = fmt::format("rumour:{}:{}", target, t);
					r["dim"] = !sp.a || busy || gold < Core::RumourPrice(t);
					r["detail"] = busy ? std::string("That story is already on its way.") :
						!sp.a ? std::string("Stand next to a bard, an innkeeper or a beggar: they spread it.") :
						TrF("{} the {} spreads it. Settles within a day. Caught paying ({} % risk), the bribe becomes the story.", sp.a->GetDisplayFullName(), RoleWord(sp.role), Core::RumourCaughtChance(sp.role));
					rows.push_back(r);
				}
				return;
			}
			d["sub"] = here == Hold::None ? "" : std::string(Tr("here: ")) + UI::HoldLabel(here);
			for (auto& p : pend) {
				auto r = Row("On its way", RumourLabel(c, p.target), UI::HoldLabel(p.hold), "", fmt::format("{} %", p.chance));
				r["detail"] = "Settles about a day after you paid, when you come by. It comes true with this chance.";
				rows.push_back(r);
			}
			for (auto& r0 : AllDarkRumours(here, now)) {
				auto r = GoRow("Stories about you", RumourLabel(c, r0.kind == "deed" ? "deed:" + std::to_string(r0.deedId) : r0.kind), "sub:rumours:" + PageTarget(r0),
					"Pay someone to tell a different story. While dark stories go round, a bold person may attack you.", fmt::format("{:.0f} %", r0.strength * 100.0f));
				rows.push_back(r);
			}
			if (rows.empty() || rows.back()["group"] != "Stories about you")
				rows.push_back(Row("Stories about you", "No dark stories about you here", "", "", ""));
			for (auto& r0 : c.Gossip(here, now)) {
				auto r = GoRow("Gossip about your heart", RumourLabel(c, "deed:" + std::to_string(r0.deedId)), "sub:rumours:" + PageTarget(r0),
					"People talk about your love life and your friendships. Friends and lovers who hear it think less of you. Pay someone to tell it differently.",
					fmt::format("{:.0f} %", r0.strength * 100.0f));
				rows.push_back(r);
			}
			rows.push_back(GoRow("Your good name", "Spread a good word about yourself", "sub:rumours:praise", "A paid good word raises your standing in this hold, if people believe it."));
		}

		// Effects: what the reputation does here and now
		void PageEffects(json& d, Core& c, double now)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			const Hold here = pc ? HoldOfRef(pc) : Hold::None;
			if (sub.starts_with("rumours")) { PageRumours(d, c, now, here); return; }
			d["sub"] = here == Hold::None ? "" : std::string(Tr("here: ")) + UI::HoldLabel(here);
			if (!c.settings.gameEffects) { d["empty"] = "Gameplay effects are switched off in the settings."; return; }
			auto& rows = d["rows"];
			const auto e = c.Effects(here, now);
			auto pct = [](float mult) { return fmt::format("{:+.0f} %", (mult - 1.0f) * 100.0f); };
			auto add = [&](const char* n, std::string v, const char* why) { auto r = Row("", n, "", "", std::move(v)); r["detail"] = why; rows.push_back(r); };
			{
				const auto dark = AllDarkRumours(here, now);
				rows.push_back(GoRow("", "Rumours", "sub:rumours", "Pay a bard, innkeeper or beggar to spread your version of a story.",
					dark.empty() ? std::string("") : TrF("{} dark", dark.size())));
			}
			add("Buying prices", pct(e.barterBuyMult), e.barterHalved ? "Your standing, at half strength: another discount works here too (Economy Overhaul's haggling perks or an Adventurers Guild crest stamp)."
				: "Merchants ask more or less, depending on your standing.");
			add("Selling prices", pct(e.barterSellMult), "This much more or less merchants pay you.");
			add("Speech", Signed(e.speechBonus + e.speechPenalty), "Fame opens doors. A hood also hides a good name.");
			add("Sneak / pickpocket", Signed(e.sneakBonus) + " / " + Signed(e.pickpocketBonus), "A shady name helps in the shadows.");
			add("Shout cooldown", pct(e.shoutCooldownMult), "The Dragonborn's legend makes the Voice return faster.");
			add("People flee from you", fmt::format("{:.0f} %", e.fleeChance * 100), "From morality -300 people who know you, or see the dark marks on you, run away (up to 60 % at -500). Not guards, not the bold.");
			add("Guards", e.guardsHostile ? "hostile" : "calm", "At a very low standing the guards of a hold attack you.");
		}

		// Reputation: Skyrim Reputation's six axes, each explained
		void PageAxes(json& d, Core& c)
		{
			const auto ax = c.TotalAxes();
			const std::tuple<const char*, float, const char*> axes[] = {
				{ "Aedric", ax.aedric, "Service to the gods: temples, Vigilants, blessings." }, { "Daedric", ax.daedric, "Pacts with Daedra: artifacts, sacrifices, dark shrines." },
				{ "Law", ax.law, "Law and order: bounties, guards, Thanes." }, { "Crime", ax.crime, "Theft, murder, guilds of the shadows." },
				{ "Dependability", ax.dependability, "Keeping your word: finishing jobs, not betraying friends." },
				{ "Ambition", ax.ambition, "Power and wealth at any price." } };
			for (auto& [n, v, why] : axes) {
				auto r = Row("", n, "", "", fmt::format("{:.0f}", v));
				r["bar"] = std::clamp(v, -100.0f, 100.0f);
				r["detail"] = why;
				d["rows"].push_back(r);
			}
			d["summary"] = json::array({ Card("morality", Signed(c.Moral())), Card("from the axes", Signed(ax.MoralScore() * c.settings.axisToMoral)) });
			d["hint"] = "The six axes from Skyrim Reputation. They feed into your morality.";
		}

		// Titles: what you have; nicknames and the titles still to earn on their own pages
		void PageTitles(json& d, Core& c, double now)
		{
			const auto unlocked = c.UnlockedTitles(now);
			auto has = [&](const std::string& id) { return std::find(unlocked.begin(), unlocked.end(), id) != unlocked.end() || c.state.ownedTitles.contains(id); };
			auto& rows = d["rows"];
			if (sub == "nicknames") {
				d["back"] = true; d["page"] = "Nicknames";
				for (auto& id : c.ActiveNicknames(now))
					for (auto& t : c.data.titles) if (t.id == id) { auto r = Row("", UI::TitleName(t.name)); r["detail"] = "That is what people call you. You can't shake off a nickname, but it fades if you stop."; rows.push_back(r); }
				d["empty"] = "Nobody gives you a nickname yet.";
				return;
			}
			if (sub == "unearned") {
				d["back"] = true; d["page"] = "Not earned yet";
				for (auto& t : c.data.titles) {
					if (has(t.id) || t.kind == "nickname") continue;
					auto r = Row(t.kind == "bought" ? "Sold by the town crier" : "Earned by deeds", UI::TitleName(t.name), t.kind == "bought" ? Gold(t.price) : "",
						t.minFame ? TrF("needs fame {}", t.minFame) : "");
					r["dim"] = true;
					r["detail"] = t.kind == "bought" ? "The town crier sells you this title." : "You have to earn this title.";
					rows.push_back(r);
				}
				d["empty"] = "You already have every title.";
				return;
			}
			int own = 0, missing = 0;
			for (auto& t : c.data.titles) if (t.kind != "nickname") (has(t.id) ? own : missing)++;
			const auto nicks = c.ActiveNicknames(now).size();
			d["summary"] = json::array({ Card("titles earned", std::to_string(own)), Card("still open", std::to_string(missing)), Card("nicknames", std::to_string(nicks)) });
			if (!c.state.activeTitle.empty()) { auto r = Row("Your titles", "Wear no title", "", "", "take off"); r["action"] = "title:"; rows.push_back(r); }
			for (auto& t : c.data.titles) {
				if (t.kind == "nickname" || !has(t.id)) continue;
				auto r = Row("Your titles", UI::TitleName(t.name), t.kind == "bought" ? "bought" : "earned", "", c.state.activeTitle == t.id ? "worn" : "wear");
				r["action"] = "title:" + t.id;
				r["detail"] = "The title you wear stands with your name, and people address you by it.";
				rows.push_back(r);
			}
			rows.push_back(GoRow("More", "Nicknames", "sub:nicknames", "What people say behind your back.", std::to_string(nicks)));
			rows.push_back(GoRow("More", "Not earned yet", "sub:unearned", "All titles you can still get.", std::to_string(missing)));
		}

		// Property: your property; the market behind a page per hold
		void PageEstates(json& d, Core& c)
		{
			const auto& all = Estates::All();
			auto& rows = d["rows"];
			if (all.empty()) { d["empty"] = "No property data (data/estates.json is missing)."; return; }
			if (sub.starts_with("market")) {
				d["back"] = true;
				std::string hold = sub.size() > 7 ? sub.substr(7) : "";
				for (auto& ch : hold) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));  // test commands arrive in lower case
				if (hold.empty()) {
					d["page"] = "For sale";
					for (std::size_t i = 0; i < kHolds; ++i) {
						const Hold h = static_cast<Hold>(i);
						int n = 0;
						for (auto& p : all) if (!Estates::Level(p) && p.hold == h && Estates::TownOn(p)) ++n;
						if (n) { auto r = GoRow("", UI::HoldLabel(h), "sub:market:" + std::string(HoldCode(h)), "Properties for sale here.", std::to_string(n)); r["crest"] = Crest(h); rows.push_back(r); }
					}
					d["empty"] = "You already own everything.";
					return;
				}
				d["page"] = UI::HoldLabel(HoldFromCode(hold));
				for (auto& p : all) {
					if (Estates::Level(p) || HoldCode(p.hold) != hold || !Estates::TownOn(p)) continue;
					auto r = Row("", p.name, TypeLabel(p.type), p.city, Gold(p.price));
					r["dim"] = true;
					r["icon"] = TypeIcon(p.type);
					r["detail"] = TrF("Earns about {} per week. Buy it at the sign on site.", Gold(Estates::IncomeWeek(p, 3)));
					rows.push_back(r);
				}
				return;
			}
			int owned = 0, week = 0, forSale = 0;
			for (auto& p : all) { if (Estates::Level(p) > 0) { ++owned; week += Estates::WeekNow(p); } else if (Estates::TownOn(p)) ++forSale; }
			d["summary"] = json::array({ Card("properties", std::to_string(owned)), Card("net per week", Gold(week)),
				Card("wages per week", Gold(Estates::UpkeepWeek())), Card("ready to collect", Gold(Estates::GoldWaiting())) });
			{
				const int day = static_cast<int>(Now());
				const auto ev = Legende::Econ::EventOn(day);
				const int left = Legende::Econ::EventDaysLeft(day);
				auto r = Row("Trade", Legende::Econ::EventName(ev), left == 1 ? "until tomorrow" : TrF("{} more days", left), "", "");
				r["detail"] = std::string(Tr(Legende::Econ::EventText(ev))) + Tr(" Trade changes every 4 days.");
				rows.push_back(r);
			}
			if (const int crates = Estates::CratesAll(); crates > 0) {
				auto r = Row("Steward", "Collect supply crates", "", "", std::to_string(crates));
				r["action"] = "crates"; r["detail"] = "Your mines, farms, inns and shops send part of their goods: ingots, wheat, mead, leather.";
				rows.push_back(r);
			}
			if (Estates::GoldWaiting() > 0) {
				auto r = Row("Steward", "Collect income", "", "", Gold(Estates::GoldWaiting()));
				r["action"] = "collect"; r["detail"] = "Your steward pays out what your properties have earned.";
				rows.push_back(r);
			}
			for (auto& p : all) {
				const int lvl = Estates::Level(p);
				if (!lvl) continue;
				auto r = Row("Your property", p.name, TypeLabel(p.type), p.city.empty() ? UI::HoldLabel(p.hold) : p.city, Gold(Estates::WeekNow(p)) + Tr(" / week"));
				r["action"] = "estate:" + p.id;
				r["go"] = true;
				r["icon"] = TypeIcon(p.type);
				std::string det = p.type == "special" ? "" : fmt::format("{}, {}. ", Legende::Econ::kTierName[Estates::Tier(p)], Legende::Econ::kGuardName[Estates::Guard(p)]);
				if (const int dmg = Estates::DamagedDays(p)) det += dmg == 1 ? std::string(Tr("Raided: earns half for 1 more day. ")) : TrF("Raided: earns half for {} more days. ", dmg);
				det += p.type == "farm" || p.type == "mine" || p.type == "special" ? "Expand, guard or sell." : std::string(Tr(RentLabel(lvl - 1))) + Tr(". Rent, expand, guard or sell.");
				r["detail"] = det;
				rows.push_back(r);
			}
			rows.push_back(GoRow("More", "For sale", "sub:market", "All properties still for sale, by hold.", std::to_string(forSale)));
		}

		void PageEstate(json& d, Core& c)
		{
			const Property* p = nullptr;
			for (auto& x : Estates::All()) if (x.id == estate) p = &x;
			d["tabs"] = json::array();
			d["back"] = true;
			if (!p) { d["empty"] = "Unknown property."; return; }
			const int lvl = Estates::Level(*p);
			d["title"] = p->name;
			d["page"] = TypeLabel(p->type);
			d["art"] = EstateArt(*p);
			d["owned"] = lvl > 0;
			d["sub"] = p->city.empty() ? UI::HoldLabel(p->hold) : p->city;
			if (atSign) {  // at the sign: one small window, the property's name on top
				d["compact"] = true;
				d["page"] = p->name;
				d["sub"] = fmt::format("{} · {}", TypeLabel(p->type), d["sub"].get<std::string>());
			}
			auto pc = RE::PlayerCharacter::GetSingleton();
			const int gold = pc ? ActorGold(pc) : 0;
			// a mine's ore pays the miners first: show what is left for the owner, the wages go into the hint
			const int gross = lvl ? Estates::IncomeWeek(*p) : Estates::IncomeWeek(*p, 3);
			d["summary"] = json::array({ Card(lvl ? "yours" : "price", lvl ? "yes" : Gold(p->price)),
				Card(lvl || p->upkeepWeek ? "net per week" : "income per week", Gold(lvl ? Estates::WeekNow(*p) : gross - p->upkeepWeek)), Card("your gold", Gold(gold)) });
			auto& rows = d["rows"];
			const bool rent = p->type != "farm" && p->type != "mine" && p->type != "special";
			const std::string earnings = p->upkeepWeek ?
				TrF("The ore is worth {} a week; the miners keep {} as wages. Your steward collects the rest; take it in the Book of Legend.", Gold(gross), Gold(p->upkeepWeek)) :
				"Your steward collects the earnings. Collect them in the Book of Legend.";
			if (!lvl) {
				for (int r = rent ? 0 : 2; r <= (rent ? 4 : 2); ++r) {
					std::string what = TypeLabel(p->type);
					std::transform(what.begin(), what.end(), what.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
					auto x = Row(rent ? "Buy" : "", rent ? std::string(BuyWithRent(r)) : Tr("Buy the ") + Tr(what),
						Gold(Estates::IncomeWeek(*p, r + 1) - p->upkeepWeek) + Tr(" / week"), "", Gold(p->price));
					x["action"] = fmt::format("buy:{}:{}", p->id, r);
					x["dim"] = gold < p->price;
					x["detail"] = r >= 4 ? "Extortion brings gold, but the tenants talk, and that costs standing." :
						r == 0 ? "No rent: the tenants will thank you, but there is no gold." : rent ? "Your steward collects the rent. Collect it in the Book of Legend." : earnings;
					rows.push_back(x);
				}
				if (p->type == "special") rows.back()["detail"] = "Special property: earns nothing itself, but 5 % more on all other income.";
			} else {
				if (rent)
					for (int r = 0; r <= 4; ++r) {
						auto x = Row("Rent", RentLabel(r), r == lvl - 1 ? "current" : "", "", Gold(Estates::IncomeWeek(*p, r + 1)) + Tr(" / week"));
						x["action"] = fmt::format("rent:{}:{}", p->id, r);
						rows.push_back(x);
					}
				using namespace Legende;
				const int tier = Estates::Tier(*p), guard = Estates::Guard(*p);
				if (p->type != "special") {
					auto st = Row("Status", Econ::kTierName[tier], Econ::kGuardName[guard], "",
						Estates::RaidChanceNow(*p) > 0 ? TrF("{:.1f} % raid risk", Estates::RaidChanceNow(*p) * 100.0f) : "");
					std::string det = TrF("Income {} a week, wages {}.", Gold(Estates::IncomeWeek(*p)), Gold(Estates::WagesWeek(*p)));
					if (const float hb = Estates::HoldBonus(p->hold); hb > 0.001f) det += TrF(" Bonus in this hold: +{:.0f} % (more property here, cleared dungeons, slain dragons).", hb * 100.0f);
					if (const float cut = Econ::BountyCut(Estates::Bounty(p->hold)); cut > 0.001f) det += TrF(" Your unpaid bounty here: the jarl seizes {:.0f} %.", cut * 100.0f);
					if (const int dmg = Estates::DamagedDays(*p)) det += dmg == 1 ? std::string(Tr(" Raided: earns half for 1 more day.")) : TrF(" Raided: earns half for {} more days.", dmg);
					if (Econ::HasCrates(p->type)) det += TrF(" Supply crate every 3 days: {} ({} waiting).", Econ::CrateFor(p->type).label, Estates::Crates(*p));
					st["detail"] = det;
					rows.push_back(st);
				}
				if (Econ::Upgradable(p->type) && tier < Econ::kMaxTier) {
					const int cost = Econ::UpgradeCost(p->price, tier + 1);
					const int after = static_cast<int>(std::lround(Estates::IncomeWeek(*p) * Econ::TierIncome(tier + 1) / Econ::TierIncome(tier)));
					auto x = Row("Expand", std::string(Tr("Expand: ")) + Tr(Econ::kTierName[tier + 1]), Gold(after) + Tr(" / week"), "", Gold(cost));
					x["action"] = "upgrade:" + p->id;
					x["dim"] = gold < cost;
					x["detail"] = TrF("Income x{:.2f} instead of x{:.2f}.{}", Econ::TierIncome(tier + 1), Econ::TierIncome(tier),
						p->upkeepWeek ? " The miners' wages rise too." : Econ::HasCrates(p->type) ? " Bigger supply crates." : "");
					rows.push_back(x);
				}
				if (p->type != "special" && guard < Econ::kMaxGuard) {
					const int cost = Econ::GuardCost(p->price, guard + 1);
					auto x = Row("Guards", std::string(Tr("Hire: ")) + Tr(Econ::kGuardName[guard + 1]), Gold(Econ::GuardWageWeek(Estates::IncomeWeek(*p), guard + 1)) + Tr(" / week"), "", Gold(cost));
					x["action"] = "guard:" + p->id;
					x["dim"] = gold < cost;
					x["detail"] = guard + 1 == Econ::kMaxGuard ?
						"Raids become rare, and most raiders are driven off with their loot taken from them." :
						TrF("Raids {:.0f} % less likely, and they carry off less.", (1.0f - Econ::kGuardRisk[guard + 1]) * 100.0f);
					rows.push_back(x);
				}
				auto s = Row("Sell", "Sell", "", "", Gold(p->sellPrice));
				s["action"] = "sell:" + p->id;
				s["detail"] = "The selling price is lower than the buying price.";
				rows.push_back(s);
			}
		}

		void PageChronicle(json& d, Core& c, double now)
		{
			auto pc = RE::PlayerCharacter::GetSingleton();
			const Hold here = pc ? HoldOfRef(pc) : Hold::None;
			int shown = 0;
			for (auto it = c.state.deeds.rbegin(); it != c.state.deeds.rend() && shown < 50; ++it) {
				const auto& dd = *it;
				if (dd.news.vis == Vis::Secret && !dd.surfaced) continue;
				++shown;
				const float moral = dd.moral + dd.axes.MoralScore() * c.settings.axisToMoral;
				auto r = Row("", UI::DeedLabel(c, dd), Ago(dd.day, now), dd.news.origin == Hold::None ? "" : UI::HoldLabel(dd.news.origin), DeedValue(moral));
				if (here != Hold::None && dd.news.isNews()) r["detail"] = TrF("About {:.0f} % of the people here have heard of it.", c.Coverage(dd, here, now) * 100.0f);
				d["rows"].push_back(r);
			}
			d["hint"] = "What people tell about you, newest first.";
			if (!shown) d["empty"] = "Nobody has heard of you yet.";
		}

		// Statistics: two short sub pages instead of one long list
		void PageStats(json& d, Core& c)
		{
			auto& rows = d["rows"];
			if (sub == "fights") {
				d["back"] = true; d["page"] = "Fights";
				static const std::pair<int, const char*> kills[] = { { 2, "Bandits" }, { 3, "Forsworn" }, { 4, "Vampires" }, { 5, "Warlocks" }, { 6, "Necromancers" },
					{ 7, "Guards" }, { 8, "Civilians" }, { 9, "Draugr" }, { 10, "Skeletons" }, { 11, "Dragon priests" }, { 12, "Falmer" }, { 13, "Chaurus" },
					{ 14, "Frostbite spiders" }, { 15, "Trolls" }, { 16, "Giants" }, { 17, "Sabre cats" }, { 18, "Ice wraiths" }, { 19, "Spriggans" },
					{ 20, "Hagravens" }, { 21, "Dremora" }, { 22, "Atronachs" }, { 23, "Dragons" }, { 24, "Werewolves" }, { 25, "Animals" } };
				for (auto& [id, n] : kills) if (c.Stat(EthosStat(id))) rows.push_back(Row("", n, "", "", std::to_string(c.Stat(EthosStat(id)))));
				if (c.Stat("thalmor_killed")) rows.push_back(Row("", "Thalmor", "", "", std::to_string(c.Stat("thalmor_killed"))));
				d["empty"] = "You haven't killed anyone yet.";
				return;
			}
			if (sub == "deeds") {
				d["back"] = true; d["page"] = "Deeds and habits";
				static const std::pair<const char*, const char*> game[] = { { "game:Quests Completed", "Quests completed" }, { "game:Locations Discovered", "Locations discovered" },
					{ "game:Dungeons Cleared", "Dungeons cleared" }, { "game:Books Read", "Books read" }, { "game:Persuasions", "Persuasions" },
					{ "game:Intimidations", "Intimidations" }, { "game:Bribes", "Bribes" }, { "game:Days Jailed", "Days in jail" }, { "game:Trespasses", "Trespasses" },
					{ "game:Jail Escapes", "Jail escapes" }, { "game:Brawls Won", "Brawls won" }, { "game:Items Stolen", "Items stolen" },
					{ "game:Pockets Picked", "Pockets picked" }, { "game:Souls Trapped", "Souls trapped" }, { "temple_donations_gold", "Temple donations (gold)" },
					{ "beggar_gifts", "Gifts to beggars" }, { "shouts_in_town", "Shouts in town" }, { "drinks_given", "Rounds bought" },
					{ "affairs_known", "Affairs found out" } };
				for (auto& [k, n] : game) if (c.Stat(k)) rows.push_back(Row("", n, "", "", std::to_string(c.Stat(k))));
				d["empty"] = "Nothing counted yet.";
				return;
			}
			d["summary"] = json::array({ Card("kills", std::to_string(c.Stat(EthosStat(0)))), Card("thefts", std::to_string(c.Stat(EthosStat(1)))),
				Card("quests", std::to_string(c.Stat("game:Quests Completed"))) });
			rows.push_back(GoRow("", "Fights", "sub:fights", "Whom you have killed, by kind."));
			rows.push_back(GoRow("", "Deeds and habits", "sub:deeds", "Persuasion, bribery, donations, jail and more."));
		}

		void PageSettings(json& d, Core& c)
		{
			auto& s = c.settings;
			{
				auto r = Row("Book", "Style", "", "", ThemeName(g_theme));
				r["action"] = "ui:theme";
				r["detail"] = "Choose the look of this book: Nordic Gold, Parchment, Frost, Daedric, Dwemer, Gothic Rose, Juniper, Sapphire, Burgundy, Midnight Violet or Gold and Silver.";
				d["rows"].push_back(r);
				auto c2 = Row("Book", "Good in green, bad in red");
				c2["toggle"] = g_colors;
				c2["action"] = "ui:colors";
				c2["detail"] = "Colours gains green and losses red. Off: every value in the colour of the style.";
				d["rows"].push_back(c2);
			}
			const std::tuple<const char*, const char*, bool, const char*, const char*> mods[] = {
				{ "Values", "Morality from deeds", s.moral, "Moral", "Good and evil deeds change your morality." },
				{ "Values", "Fame and news", s.news, "News", "Word of your deeds spreads and makes you known." },
				{ "Values", "Standing per hold", s.standing, "Standing", "Every hold has its own opinion of you." },
				{ "Values", "Titles and nicknames", s.titles, "Titles", "Earn, buy and wear titles." },
				{ "Values", "Vampire and werewolf rumours", s.vampireWerewolf, "VampireWerewolf", "People notice signs you want to hide." },
				{ "World", "Greetings", s.greetings, "Greetings", "Voiced greetings from Skyrim Reputation, depending on your reputation." },
				{ "World", "Reactions and gestures", s.npcBehavior, "NPCBehavior", "Applause, fleeing, mockery, stepping aside." },
				{ "World", "Attacks over dark rumours", s.rumourAttacks, "RumourAttacks", "While people say you are a vampire, werewolf or murderer, a bold one may attack. At most once a day per place, never in an inn." },
				{ "World", "Remarks as you pass", s.remarks, "Remarks", "What people say about you as you pass: a subtitle line, spoken aloud in 21 voice types (other voices show the line only). Whispered stories, your title, praise and insults." },
				{ "World", "Raids on your property", s.estateRaids, "EstateRaids", "Bandits, Forsworn and vampires raid your property now and then and carry off part of the income. Guards protect it." },
				{ "World", "Contracts from the Jarl and the guilds", s.contracts, "Contracts", "A courier brings contracts from the Jarl of a hold where you own property, from the Companions and from the Thieves Guild. Real deeds fulfil them; the courier brings the pay." },
				{ "World", "Gameplay effects", s.gameEffects, "GameEffects", "Prices, bonuses, fleeing and guards depending on your standing." },
				{ "World", "Factions and courier letters", s.factionsLetters, "FactionsLetters", "Guilds react, letters arrive." },
				{ "World", "Relationships (Heartbound)", s.relationships, "Relationships", "Your reputation affects Heartbound." },
				{ "World", "Notifications (top left)", s.notifications, "Notifications", "Short messages on important changes." },
				{ "World", "Dragonborn and dragon talk", s.dragonTalk, "DragonbornComments", "People call you Dragonborn, praise you as Alduin's bane and talk of the dragons you slew; the herald cries it. Switch off for an Alternate Start character who is not the Dragonborn." },
				{ "Morality", "Transformation", s.transformation, "Transformation", "Sigil, eyes, aura, halo or horns." },
				{ "Morality", "Outcasts (from -400)", s.outcast, "Outcast", "From -400 morality the holds turn against you." } };
			{  // Skyrim Reputation's race scores: how people judge the player's race before they know the deeds
				auto r = Row("Values", "Judged by your race", "", "", s.racism <= 0 ? "Off" : s.racism < 1 ? "Mild" : s.racism > 1 ? "Harsh" : "Normal");
				r["action"] = "race:next";
				r["detail"] = "Skyrim has its prejudices. Dark Elves and Orcs are thought daedric, Khajiit and Argonians criminal, High Elves and Bretons self-serving; Nords and Imperials are trusted more. Your deeds can change all of it. Normal, Mild (half), Off, or Harsh (one and a half). Only the bad part changes.";
				d["rows"].push_back(r);
			}
			{  // 1.2.1: volume of the voiced remarks (whispers are half of it)
				auto r = Row("World", "Volume of remarks", "", "", std::to_string(std::lround(s.remarkVolume * 100.0f)) + " %");
				r["action"] = "remvol:next";
				r["detail"] = "How loud people say their remarks as you pass: 100, 75, 50 or 25 %. Whispered gossip is always half as loud. To hear none, switch \"Remarks as you pass\" off.";
				d["rows"].push_back(r);
			}
			for (auto& [g, n, on, key, why] : mods) {
				auto r = Row(g, n);
				r["toggle"] = on;
				r["action"] = std::string("mod:") + key;
				r["detail"] = why;
				d["rows"].push_back(r);
			}
			// property switches for city overhauls: the whole system and single towns (signs disappear, nothing to buy there)
			{
				auto r = Row("Property", "Property for sale (signs)");
				r["toggle"] = Estates::PropertyOn();
				r["action"] = "prop:all";
				r["detail"] = "Signs at 125 houses, shops, inns, farms and mines where you can buy them. Off: no signs anywhere, nothing new to buy. Property you own keeps earning.";
				d["rows"].push_back(r);
				if (Estates::PropertyOn())
					for (std::size_t i = 0; i < Estates::Towns().size(); ++i) {
						const auto& t = Estates::Towns()[i];
						auto tr = Row("Property", t == "Countryside" ? "Farms and mines outside the towns" : t);
						tr["toggle"] = Estates::TownEnabled(t);
						tr["action"] = "prop:" + std::to_string(i);
						tr["detail"] = "Switch a town off if a city overhaul changes it: its signs disappear and nothing there can be bought. Property you own there keeps earning.";
						d["rows"].push_back(tr);
					}
			}
			// links to other mods: installed ones only (the SKSE menu also lists the missing ones), by index so a
			// plugin name with an apostrophe never reaches the page's script
			const auto& links = Integr::All();
			for (std::size_t i = 0; i < links.size(); ++i) {
				if (!Integr::Present(links[i])) continue;
				auto r = Row("Other mods", links[i].name);
				r["toggle"] = Integr::Enabled(links[i].id);
				r["action"] = "integr:" + std::to_string(i);
				r["detail"] = links[i].what;
				d["rows"].push_back(r);
			}
			d["hint"] = "Fine tuning for morality and the list of all links to other mods are in the SKSE menu.";
		}

		std::string Build()
		{
			std::scoped_lock l(Lock());
			auto& c = Engine();
			const double now = Now();
			Estates::Tick();  // income waiting, as of today
			json d;
			d["title"] = "Book of Legend";
			LoadBookLook();
			d["ui"] = { { "theme", g_theme }, { "colors", g_colors } };
			// 1.3.0: fixed texts of menu.html (the page asks T("...")); translated here, keys stay English
			if (HasTranslation()) {
				auto& t = d["ui"]["t"] = json::object();
				for (const char* v : kViewTexts) if (const char* tr = Tr(v); tr != v) t[v] = tr;
				for (const char* w : kLevelWords) if (const char* tr = Tr(w); tr != w) t[w] = tr;
			}
			d["sub"] = WornTitle(c);
			d["tab"] = tab;
			d["tabs"] = json::array();
			for (auto& [id, n] : kTabs) d["tabs"].push_back({ { "id", id }, { "name", n } });
			d["rows"] = json::array();
			d["summary"] = json::array();
			if (!estate.empty()) PageEstate(d, c);
			else if (tab == "standing") PageStanding(d, c, now);
			else if (tab == "effects") PageEffects(d, c, now);
			else if (tab == "axes") PageAxes(d, c);
			else if (tab == "property") PageEstates(d, c);
			else if (tab == "titles") PageTitles(d, c, now);
			else if (tab == "chronicle") PageChronicle(d, c, now);
			else if (tab == "stats") PageStats(d, c);
			else if (tab == "settings") PageSettings(d, c);
			else PageOverview(d, c, now);
			if (!message.empty()) { d["hint"] = message; if (d["rows"].empty()) d["empty"] = message; }
			TranslateJson(d);  // translation.json: every text value, ids stay
			return d.dump(-1, ' ', false, json::error_handler_t::replace);
		}

		void Render()
		{
			const std::string js = "render(" + Build() + ");";
			SKSE::GetTaskInterface()->AddUITask([js] { UiInvoke(js); });
		}

		void Close()
		{
			open = false;
			estate.clear();
			sub.clear();
			message.clear();
			UiHide();
		}

		void Act(const std::string& a)
		{
			std::scoped_lock l(Lock());
			message.clear();
			auto split = [](const std::string& s) { std::vector<std::string> v; std::stringstream ss(s); std::string x; while (std::getline(ss, x, ':')) v.push_back(x); return v; };
			const auto p = split(a);
			if (p.empty()) return;
			if (p[0] == "collect") { const int g = Estates::Collect(); message = g ? Tr("Paid out: ") + Gold(g) + "." : "Nothing is waiting."; }
			else if (p[0] == "crates") message = Estates::ClaimCrates();
			else if (p[0] == "upgrade" && p.size() > 1) message = Estates::Upgrade(p[1]);
			else if (p[0] == "guard" && p.size() > 1) message = Estates::HireGuard(p[1]);
			else if (p[0] == "estate" && p.size() > 1) { estate = p[1]; atSign = false; }
			else if (p[0] == "sub") sub = a.size() > 4 ? a.substr(4) : "";
			else if (p[0] == "rumours") { tab = "effects"; estate.clear(); sub = p.size() > 1 ? "rumours:" + p[1] : "rumours"; }
			else if (p[0] == "rumour" && p.size() > 2) message = PayRumour(p[1], std::atoi(p[2].c_str()));
			else if (p[0] == "goto" && p.size() > 1) { tab = p[1]; sub.clear(); estate.clear(); }
			else if (p[0] == "buy" && p.size() > 2) message = Estates::Buy(p[1], std::stoi(p[2]));
			else if (p[0] == "rent" && p.size() > 2) message = Estates::SetRent(p[1], std::stoi(p[2]));
			else if (p[0] == "sell" && p.size() > 1) { message = Estates::Sell(p[1]); if (!atSign) estate.clear(); }
			else if (p[0] == "title") {
				if (p.size() < 2 || p[1].empty()) Engine().state.activeTitle.clear();
				else Engine().SetActiveTitle(p[1], Now());
			} else if (p[0] == "ui" && p.size() > 1) {
				if (p[1] == "theme") {
					std::size_t i = 0;
					for (std::size_t k = 0; k < std::size(kThemes); ++k) if (g_theme == kThemes[k].first) i = k;
					g_theme = kThemes[(i + 1) % std::size(kThemes)].first;
				} else if (p[1] == "colors") g_colors = !g_colors;
				SaveBookLook();
			} else if (p[0] == "integr" && p.size() > 1) {
				const auto& links = Integr::All();
				const auto i = static_cast<std::size_t>(std::atoi(p[1].c_str()));
				if (i < links.size() && Integr::Present(links[i])) Integr::Set(links[i].id, !Integr::Enabled(links[i].id));
			} else if (p[0] == "remvol") {  // 100 -> 75 -> 50 -> 25 -> 100 %
				auto& v = Engine().settings.remarkVolume;
				v = v > 0.8f ? 0.75f : v > 0.6f ? 0.5f : v > 0.3f ? 0.25f : 1.0f;
				SaveRemarkVolume(v);
			} else if (p[0] == "race") {  // Normal -> Mild -> Off -> Harsh -> Normal
				auto& r = Engine().settings.racism;
				r = r >= 1.5f ? 1.0f : r >= 1.0f ? 0.5f : r > 0.0f ? 0.0f : 1.5f;
				SaveRacism(r);
			} else if (p[0] == "prop" && p.size() > 1) {
				if (p[1] == "all") Estates::SetPropertyOn(!Estates::PropertyOn());
				else if (const auto i = static_cast<std::size_t>(std::atoi(p[1].c_str())); i < Estates::Towns().size())
					Estates::SetTown(Estates::Towns()[i], !Estates::TownEnabled(Estates::Towns()[i]));
			} else if (p[0] == "mod" && p.size() > 1) {
				auto& s = Engine().settings;
				const std::pair<const char*, bool*> keys[] = { { "Moral", &s.moral }, { "News", &s.news }, { "Standing", &s.standing }, { "Titles", &s.titles },
					{ "VampireWerewolf", &s.vampireWerewolf }, { "Greetings", &s.greetings }, { "NPCBehavior", &s.npcBehavior }, { "RumourAttacks", &s.rumourAttacks }, { "Remarks", &s.remarks }, { "EstateRaids", &s.estateRaids }, { "Contracts", &s.contracts }, { "GameEffects", &s.gameEffects },
					{ "FactionsLetters", &s.factionsLetters }, { "Relationships", &s.relationships }, { "Notifications", &s.notifications }, { "DragonbornComments", &s.dragonTalk },
					{ "Transformation", &s.transformation }, { "Outcast", &s.outcast } };
				for (auto& [k, v] : keys)  // the test entry (DebugBook) hands the command over in lower case
					if (_stricmp(p[1].c_str(), k) == 0) { *v = !*v; SaveModuleSetting(k, *v); }
			}
		}

		void OnCommand(const char* arg)
		{
			g_answered = g_escGen.load();  // the page is alive: any message answers the last Esc / B
			std::string c = arg ? arg : "";
			SKSE::GetTaskInterface()->AddTask([c] {
				if (c == "close") { SKSE::GetTaskInterface()->AddUITask([] { Close(); }); return; }
				if (c == "back") {  // B / Esc on a sub page: one level up (market:WR -> market -> tab)
					std::scoped_lock l(Lock());
					message.clear();
					if (!estate.empty() && atSign) { SKSE::GetTaskInterface()->AddUITask([] { Close(); }); return; }
					if (!estate.empty()) estate.clear();
					else if (auto colon = sub.rfind(':'); colon != std::string::npos) sub = sub.substr(0, colon);
					else sub.clear();
				}
				else if (c.starts_with("tab:")) { std::scoped_lock l(Lock()); tab = c.substr(4); estate.clear(); sub.clear(); message.clear(); }
				else if (c.starts_with("act:")) {
					Act(c.substr(4));
					std::scoped_lock l(Lock());
					spdlog::info("book action {} -> \"{}\"", c.substr(4), message);  // 1.3.3: what the player chose and the answer
				}
				Render();
			});
		}
		void OnPageLog(const char* m) { spdlog::info("book page: {}", m ? m : ""); }

		void Show()
		{
			// Magelight loads a hidden page late and delivers calls made before DOM ready afterwards: never wait for it there
			if (!prisma && !ml) { Notify("Legende: the Book of Legend needs Prisma UI or Magelight UI."); return; }
			if (prisma && !ready) { Notify("Legende: the Book of Legend is not ready yet."); return; }
			if (!open) MarkOpened();
			open = true;
			WatchEscape();
			const std::string js = "render(" + Build() + ");";
			SKSE::GetTaskInterface()->AddUITask([js] { UiShowFocus(js); });
		}
	}

	namespace
	{
		// the power: Legende.esp 0x890; property signs: LegendeWelt.esp base 0xB00 (Estates::BySign)
		struct CastSink : RE::BSTEventSink<RE::TESSpellCastEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const RE::TESSpellCastEvent* e, RE::BSTEventSource<RE::TESSpellCastEvent>*) override
			{
				if (!e || !e->object || !e->object->IsPlayerRef()) return RE::BSEventNotifyControl::kContinue;
				auto dh = RE::TESDataHandler::GetSingleton();
				auto power = dh ? dh->LookupForm(0x890, kEsp) : nullptr;
				if (power && e->spell == power->GetFormID()) Open("overview");
				return RE::BSEventNotifyControl::kContinue;
			}
		} g_cast;
		struct ActivateSink : RE::BSTEventSink<RE::TESActivateEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const RE::TESActivateEvent* e, RE::BSTEventSource<RE::TESActivateEvent>*) override
			{
				if (!e || !e->actionRef || !e->actionRef->IsPlayerRef() || !e->objectActivated) return RE::BSEventNotifyControl::kContinue;
				// 1.3.3: E chooses in the open window; the same press must not open the sign again (that would wipe the answer)
				if (auto p = Estates::BySign(e->objectActivated.get()); p && !open) OpenEstate(p->id);
				return RE::BSEventNotifyControl::kContinue;
			}
		} g_activate;
		// 1.3.1: a new game's character creation (race change) can take the power away again after kNewGame gave it
		// (Nexus report, 1.7): give it back when a race switch completes, the race menu closes or a loading screen ends
		struct RaceSink : RE::BSTEventSink<RE::TESSwitchRaceCompleteEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const RE::TESSwitchRaceCompleteEvent* e, RE::BSTEventSource<RE::TESSwitchRaceCompleteEvent>*) override
			{
				if (e && e->subject && e->subject->IsPlayerRef())
					SKSE::GetTaskInterface()->AddTask([] { GivePower("race switch"); });
				return RE::BSEventNotifyControl::kContinue;
			}
		} g_race;
		struct PowerMenuSink : RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* e, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (e && !e->opening && (e->menuName == RE::RaceSexMenu::MENU_NAME || e->menuName == RE::LoadingMenu::MENU_NAME)) {
					const char* why = e->menuName == RE::RaceSexMenu::MENU_NAME ? "race menu closed" : "loading screen";
					SKSE::GetTaskInterface()->AddTask([why] { GivePower(why); });
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		} g_powerMenu;
	}

	namespace
	{
		// Prisma UI hands the page keyboard and mouse, but not the controller: while the book is open we forward the
		// gamepad ourselves (same way as Heartbound's UI.cpp). D-pad / left stick move (held = repeat), LB / RB and
		// stick left / right turn the page, A picks, B / Start / Back go back or close.
		// Esc or B pressed while the book is open: give the page 0.8 s to answer, then close it from here
		void ArmEscape()
		{
			const std::uint32_t gen = ++g_escGen;
			std::thread([gen] {
				std::this_thread::sleep_for(std::chrono::milliseconds(800));
				if (g_answered.load() >= gen || !open) return;
				SKSE::GetTaskInterface()->AddUITask([gen] {
					if (g_answered.load() >= gen || !open) return;
					spdlog::warn("book page did not answer Esc / B - closed by the DLL (page script not running?)");
					Close();
				});
			}).detach();
		}
		void Pad(const char* act)
		{
			const std::string a = act;
			SKSE::GetTaskInterface()->AddUITask([a] { if (open) UiInvoke("padInput('" + a + "');"); });
		}
		// Esc seen by the game's input sink or by the watchdog below: one press is handled once
		std::atomic<long long> g_lastEsc = 0;
		long long NowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
		void OnEscape(const char* from)
		{
			const long long t = NowMs();
			if (t - g_lastEsc.exchange(t) < 300) return;
			if (prisma) { spdlog::info("escape key ({}) -> back (Prisma keeps it from the page)", from); Pad("b"); }
			ArmEscape();
		}
		// 1.3.3 (main-game run 31.12. + user): Prisma UI hands Enter to the page no more than Escape, and in Skyrim's menus
		// you choose with E (Activate) anyway. E / Enter / numpad Enter are read here and sent as "choose"; the page takes
		// one choose per 250 ms, so a key that does reach the page as well buys once. The E that opened the sign does not count.
		std::atomic<long long> g_lastChoose = 0, g_openedAt = 0;
		void OnChoose(const char* from)
		{
			const long long t = NowMs();
			if (t - g_openedAt < 400) return;
			if (t - g_lastChoose.exchange(t) < 250) return;
			spdlog::info("choose key ({}) -> choose", from);
			Pad("choose");
		}
		void MarkOpened() { g_openedAt = NowMs(); }
		// 1.3.3: Esc read straight from Windows while the book is open. Some setups never hand Escape to the game's input
		// sink while a web window has the keyboard (Magelight UI always; reported on 1.6.1170 with 1.3.2), and the player
		// was stuck. Runs only while the book is open and Skyrim is the active window.
		std::atomic<bool> g_watching = false;
		void WatchEscape()
		{
			if (g_watching.exchange(true)) return;
			std::thread([] {
				DWORD pid = 0;
				auto held = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
				bool was = held(VK_ESCAPE);
				bool wasChoose = held('E') || held(VK_RETURN);  // still held from opening the sign: not a choice
				while (open) {
					std::this_thread::sleep_for(std::chrono::milliseconds(40));
					const bool down = held(VK_ESCAPE);
					const bool choose = held('E') || held(VK_RETURN);
					if ((down && !was) || (choose && !wasChoose)) {
						GetWindowThreadProcessId(GetForegroundWindow(), &pid);
						if (pid == GetCurrentProcessId() && open) {
							if (down && !was) OnEscape("watchdog");
							if (choose && !wasChoose) OnChoose("watchdog");
						}
					}
					was = down;
					wasChoose = choose;
				}
				g_watching = false;
			}).detach();
		}
		struct InputSink : RE::BSTEventSink<RE::InputEvent*>
		{
			int stickX = 0, stickY = 0;
			std::chrono::steady_clock::time_point stickSince{}, stickLast{}, padLast{};
			RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* ev, RE::BSTEventSource<RE::InputEvent*>*) override
			{
				if (!ev || !open) return RE::BSEventNotifyControl::kContinue;
				for (auto e = *ev; e; e = e->next) {
					if (e->GetDevice() == RE::INPUT_DEVICE::kKeyboard) {
						// Prisma UI never hands Escape to the page (arrows and Enter it does; handbook 22.12., same fix as Heartbound):
						// read it here and send it as B. Magelight takes the keyboard in UI mode, Esc does not come this way there.
						if (auto b = e->AsButtonEvent(); b && b->IsDown()) {
							const auto code = b->GetIDCode();
							if (code == 0x01) OnEscape("input");
							else if (code == 0x12 || code == 0x1C || code == 0x9C) OnChoose("input");  // E, Enter, numpad Enter
						}
						continue;
					}
					if (e->GetDevice() != RE::INPUT_DEVICE::kGamepad) continue;
					const char* act = nullptr;
					const auto now = std::chrono::steady_clock::now();
					if (auto t = e->AsThumbstickEvent()) {
						if (!t->IsLeft()) continue;
						const int dy = t->yValue > 0.6f ? 1 : (t->yValue < -0.6f ? -1 : 0);
						const int dx = t->xValue > 0.6f ? 1 : (t->xValue < -0.6f ? -1 : 0);
						if (dy != 0 && dy != stickY) { act = dy > 0 ? "up" : "down"; stickSince = stickLast = now; }
						else if (dy != 0 && now - stickSince > std::chrono::milliseconds(400) && now - stickLast > std::chrono::milliseconds(110)) { act = dy > 0 ? "up" : "down"; stickLast = now; }
						else if (dx != 0 && dx != stickX) act = dx > 0 ? "rb" : "lb";
						stickY = dy;
						stickX = dx;
					} else if (auto b = e->AsButtonEvent()) {
						const auto code = b->GetIDCode();
						if (b->IsDown()) {
							switch (code) {
							case 0x0001: act = "up"; break;
							case 0x0002: act = "down"; break;
							case 0x0004: case 0x0100: act = "lb"; break;   // d-pad left, left shoulder
							case 0x0008: case 0x0200: act = "rb"; break;   // d-pad right, right shoulder
							case 0x1000: act = "a"; break;
							case 0x2000: case 0x0010: case 0x0020: act = "b"; break;  // B, Start, Back
							default: break;
							}
						} else if (b->IsHeld() && (code == 0x0001 || code == 0x0002) && b->HeldDuration() > 0.4f && now - padLast > std::chrono::milliseconds(110)) {
							act = code == 0x0001 ? "up" : "down";
							padLast = now;
						}
					}
					if (act) {
						Pad(act);
						if (std::strcmp(act, "b") == 0) ArmEscape();
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		} g_input;
	}

	namespace
	{
		// Magelight calls page listeners on its render thread, inside the frame: copy the text and hand the work to the
		// game thread with its own PostGameTask (SKSE's AddTask from there can hang), the rest runs as with Prisma
		void MlPost(const char* arg, void (*fn)(const char*))
		{
			struct Job { std::string text; void (*fn)(const char*); };
			auto job = new Job{ arg ? arg : "", fn };
			if (ml->PostGameTask([](void* u) { std::unique_ptr<Job> j(static_cast<Job*>(u)); j->fn(j->text.c_str()); }, job) != ML::Result::Ok) delete job;
		}
		void MlEvent(const ML::EventData* e, void*)  // game thread (callbackThread GameThread)
		{
			if (!e || e->view != mlView) return;
			if (e->type == ML::Event::ViewDomReady) { ready = true; spdlog::info("book view ready (Magelight UI)"); }
			else if (e->type == ML::Event::ViewLoadFailed) spdlog::error("Magelight UI could not load the book: {}", e->detail ? e->detail : "");
			else if (e->type == ML::Event::UIModeExited && open) {  // a load boundary or the host closed it: hide like our own close
				open = false;
				ml->ShowView(mlView, false);
			}
		}
	}

	static bool InitMagelight()
	{
		ml = ML::RequestApi4();
		if (!ml) return false;
		if (ml->hostVersionNumber < ML::PackVersion(1, 0, 0)) { spdlog::warn("Magelight UI {} is too old for the book (needs 1.0.0)", ml->hostVersion); ml = nullptr; return false; }
		ML::ModDesc md{};
		md.size = sizeof(md);
		md.modId = "Legende";
		md.displayName = "Legende";
		md.modVersion = ML::PackVersion(1, 0, 0);
		md.minHostVersion = ML::PackVersion(1, 0, 0);
		md.callbackThread = ML::CallbackThread::GameThread;
		md.onEvent = MlEvent;
		if (ml->RegisterMod(&md, &mlMod) != ML::Result::Ok) { spdlog::warn("Magelight UI did not register Legende"); ml = nullptr; return false; }
		// the page stays where Prisma UI reads it, Magelight gets its absolute path (the page reads only its own folder)
		wchar_t exe[MAX_PATH]{};
		GetModuleFileNameW(nullptr, exe, MAX_PATH);
		const auto page = (std::filesystem::path(exe).parent_path() / L"Data" / L"PrismaUI" / L"views" / L"Legende" / L"menu.html").u8string();
		ML::ViewDesc vd{};
		vd.size = sizeof(vd);
		vd.name = "book";
		vd.htmlPath = reinterpret_cast<const char*>(page.c_str());
		vd.fullscreen = true;
		vd.startVisible = false;
		vd.layer = ML::Layer::Panel;
		if (const auto r = ml->CreateViewEx(mlMod, &vd, &mlView); r != ML::Result::Ok) {
			spdlog::error("Magelight UI could not create the book (result {}): {}", static_cast<int>(r), ml->GetLastErrorMessage ? ml->GetLastErrorMessage(mlMod) : "");
			ml = nullptr;
			return false;
		}
		ml->RegisterJSListenerEx(mlView, "lgSend", [](ML::ViewId, const char* a, void*) { MlPost(a, OnCommand); }, nullptr);
		ml->RegisterJSListenerEx(mlView, "pageLog", [](ML::ViewId, const char* a, void*) { MlPost(a, OnPageLog); }, nullptr);
		ml->SetEscapeCapture(mlView, true);  // Escape goes to the page (back one level, then close), as with Prisma
		spdlog::info("Book of Legend runs on Magelight UI {}", ml->hostVersion);
		return true;
	}

	// the player always has the power (also on old saves)
	int GivePower(const char* why)
	{
		auto dh = RE::TESDataHandler::GetSingleton();
		auto power = dh ? dh->LookupForm<RE::SpellItem>(0x890, kEsp) : nullptr;
		auto pc = RE::PlayerCharacter::GetSingleton();
		static bool missingLogged = false;
		if (!power || !pc) {
			if (!missingLogged) { missingLogged = true; spdlog::warn("Book of Legend power: {} not found ({})", power ? "player" : "spell Legende.esp 0x890", why); }
			return -1;
		}
		if (pc->HasSpell(power)) return 0;
		pc->AddSpell(power);
		const bool has = pc->HasSpell(power);
		spdlog::info("Book of Legend power given ({}){}", why, has ? "" : " - but the player still lacks it");
		return has ? 1 : -1;
	}

	void Init()
	{
		if (auto h = RE::ScriptEventSourceHolder::GetSingleton()) {
			h->AddEventSink<RE::TESSpellCastEvent>(&g_cast);
			h->AddEventSink<RE::TESActivateEvent>(&g_activate);
			h->AddEventSink<RE::TESSwitchRaceCompleteEvent>(&g_race);
		}
		if (auto ui = RE::UI::GetSingleton()) ui->AddEventSink<RE::MenuOpenCloseEvent>(&g_powerMenu);
		// [Book] UIHost = auto (Prisma UI if installed, else Magelight UI) | prisma | magelight
		std::string host = "auto";
		{
			CSimpleIniA ini;
			ini.SetUnicode();
			ini.LoadFile(kIni.c_str());
			host = ini.GetValue("Book", "UIHost", "auto");
			for (auto& ch : host) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
		}
		if (host != "magelight")
			prisma = static_cast<PRISMA_UI_API::IVPrismaUI1*>(PRISMA_UI_API::RequestPluginAPI(PRISMA_UI_API::InterfaceVersion::V1));
		if (!prisma && host == "prisma") { spdlog::warn("UIHost = prisma, but Prisma UI is not installed - the Book of Legend is unavailable"); return; }
		if (prisma) {
			view = prisma->CreateView("Legende/menu.html", [](PrismaView v) { prisma->Hide(v); ready = true; spdlog::info("book view ready (Prisma UI)"); });
			prisma->Hide(view);
			prisma->RegisterJSListener(view, "lgSend", OnCommand);
			prisma->RegisterJSListener(view, "pageLog", OnPageLog);
			prisma->SetOrder(view, 8);
		} else if (!InitMagelight()) {
			spdlog::warn("Neither Prisma UI nor Magelight UI is installed - the Book of Legend is unavailable (SKSE menu still works)");
			return;
		}
		if (auto idm = RE::BSInputDeviceManager::GetSingleton()) idm->AddEventSink(&g_input);
	}

	void Open(const std::string& t)
	{
		{ std::scoped_lock l(Lock()); tab = t; estate.clear(); sub.clear(); message.clear(); atSign = false; }
		Show();
	}
	void OpenEstate(const std::string& id)
	{
		{ std::scoped_lock l(Lock()); estate = id; sub.clear(); message.clear(); atSign = true; }
		Show();
	}
	bool IsOpen() { return open; }
	void Redraw() { if (open) Render(); }

	// test entry (LGD_Core.DebugBook): drives the book like a player would, and logs the page it would draw
	void Debug(const std::string& cmd)
	{
		spdlog::info("book debug: {}", cmd);
		// Papyrus hands the string back from its own string table, where the case may differ ("Close"): compare in lower case
		std::string c;
		for (auto ch : cmd) c.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
		if (c.starts_with("open:")) Open(c.substr(5));
		else if (c.starts_with("estate:")) OpenEstate(cmd.substr(7));
		else if (c.starts_with("cmd:")) OnCommand(c.substr(4).c_str());
		else if (c.starts_with("pad:")) Pad(c.substr(4).c_str());
		else if (c == "close") SKSE::GetTaskInterface()->AddUITask([] { Close(); });
		else if (c == "breakpage") SKSE::GetTaskInterface()->AddUITask([] { UiInvoke("window.lgSend=function(){};"); });  // test: a page that never answers
		else if (c == "dump") { const std::string d = Build(); spdlog::info("book dump open={} {}", open, d); }
	}
}
