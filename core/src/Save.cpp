// Versioned binary save format (stored in the SKSE cosave by the plugin).
#include "Legende/Legende.h"

#include <cstring>

namespace Legende
{
	namespace
	{
		struct W
		{
			std::vector<std::uint8_t>& b;
			template <class T> void pod(T v) { auto p = reinterpret_cast<const std::uint8_t*>(&v); b.insert(b.end(), p, p + sizeof(T)); }
			void str(const std::string& s) { pod<std::uint16_t>(static_cast<std::uint16_t>(s.size())); b.insert(b.end(), s.begin(), s.end()); }
			void axes(const Axes& a) { for (float f : { a.fame, a.aedric, a.daedric, a.law, a.crime, a.dependability, a.ambition }) pod(f); }
			void news(const NewsSpec& n)
			{
				pod(static_cast<std::uint8_t>(n.origin)); pod(n.brisanz); pod(n.reach); pod(static_cast<std::uint8_t>(n.vis));
				pod(n.halfLifeDays); pod<std::uint8_t>(n.witnessedOnly);
				pod<std::uint16_t>(static_cast<std::uint16_t>(n.topics.size()));
				for (auto& t : n.topics) str(t);
			}
		};
		struct R
		{
			const std::vector<std::uint8_t>& b;
			std::size_t p = 0;
			bool ok = true;
			template <class T> T pod()
			{
				T v{};
				if (p + sizeof(T) > b.size()) { ok = false; return v; }
				std::memcpy(&v, b.data() + p, sizeof(T));
				p += sizeof(T);
				return v;
			}
			std::string str()
			{
				auto n = pod<std::uint16_t>();
				if (p + n > b.size()) { ok = false; return {}; }
				std::string s(reinterpret_cast<const char*>(b.data() + p), n);
				p += n;
				return s;
			}
			Axes axes() { Axes a; a.fame = pod<float>(); a.aedric = pod<float>(); a.daedric = pod<float>(); a.law = pod<float>(); a.crime = pod<float>(); a.dependability = pod<float>(); a.ambition = pod<float>(); return a; }
			NewsSpec news()
			{
				NewsSpec n;
				n.origin = static_cast<Hold>(pod<std::uint8_t>()); n.brisanz = pod<float>(); n.reach = pod<std::uint8_t>(); n.vis = static_cast<Vis>(pod<std::uint8_t>());
				n.halfLifeDays = pod<float>(); n.witnessedOnly = pod<std::uint8_t>() != 0;
				auto c = pod<std::uint16_t>();
				for (int i = 0; i < c && ok; ++i) n.topics.push_back(str());
				return n;
			}
		};
	}

	std::vector<std::uint8_t> Core::Save() const
	{
		std::vector<std::uint8_t> buf;
		W w{ buf };
		w.pod<std::uint32_t>('LGND');
		w.pod<std::uint32_t>(kSaveVersion);
		const auto& s = state;
		w.pod(s.ethos); w.axes(s.axes); w.pod(s.fame); w.pod<std::uint8_t>(s.outcast); w.pod(s.nextDeedId);
		w.pod<std::uint32_t>(static_cast<std::uint32_t>(s.deeds.size()));
		for (auto& d : s.deeds) {
			w.pod(d.id); w.str(d.key); w.pod(d.day); w.news(d.news); w.axes(d.axes); w.pod(d.moral); w.pod(d.fameAtTime);
			w.pod<std::uint8_t>(static_cast<std::uint8_t>(d.witnesses.size()));
			for (auto x : d.witnesses) w.pod(x);
			w.pod<std::uint8_t>(d.surfaced); w.pod(d.spreadFrom);
		}
		w.pod<std::uint32_t>(static_cast<std::uint32_t>(s.questsDone.size()));
		for (auto& q : s.questsDone) w.str(q);
		w.pod<std::uint32_t>(static_cast<std::uint32_t>(s.stats.size()));
		for (auto& [k, v] : s.stats) { w.str(k); w.pod(v); }
		w.pod<std::uint32_t>(static_cast<std::uint32_t>(s.dailyCount.size()));
		for (auto& [k, v] : s.dailyCount) { w.str(k); w.pod(v.first); w.pod(v.second); }
		w.str(s.activeTitle);
		w.pod<std::uint32_t>(static_cast<std::uint32_t>(s.ownedTitles.size()));
		for (auto& t : s.ownedTitles) w.str(t);
		w.pod<std::uint32_t>(static_cast<std::uint32_t>(s.nicknameLastTrigger.size()));
		for (auto& [k, v] : s.nicknameLastTrigger) { w.str(k); w.pod(v); }
		w.pod<std::uint32_t>(static_cast<std::uint32_t>(s.warSide.size()));
		for (auto& [k, v] : s.warSide) { w.str(k); w.str(v); }
		return buf;
	}

	bool Core::Load(const std::vector<std::uint8_t>& buf, std::string& err)
	{
		R r{ buf };
		if (r.pod<std::uint32_t>() != 'LGND') { err = "bad magic"; return false; }
		auto ver = r.pod<std::uint32_t>();
		if (ver == 0 || ver > kSaveVersion) { err = "unsupported save version " + std::to_string(ver); return false; }
		State s;
		s.ethos = r.pod<float>(); s.axes = r.axes(); s.fame = r.pod<float>(); s.outcast = r.pod<std::uint8_t>() != 0; s.nextDeedId = r.pod<std::uint32_t>();
		auto n = r.pod<std::uint32_t>();
		for (std::uint32_t i = 0; i < n && r.ok; ++i) {
			Deed d;
			d.id = r.pod<std::uint32_t>(); d.key = r.str(); d.day = r.pod<double>(); d.news = r.news(); d.axes = r.axes();
			d.moral = r.pod<float>(); d.fameAtTime = r.pod<float>();
			auto wc = r.pod<std::uint8_t>();
			for (int k = 0; k < wc; ++k) d.witnesses.push_back(r.pod<std::uint32_t>());
			d.surfaced = r.pod<std::uint8_t>() != 0; d.spreadFrom = r.pod<double>();
			s.deeds.push_back(std::move(d));
		}
		n = r.pod<std::uint32_t>();
		for (std::uint32_t i = 0; i < n && r.ok; ++i) s.questsDone.insert(r.str());
		n = r.pod<std::uint32_t>();
		for (std::uint32_t i = 0; i < n && r.ok; ++i) { auto k = r.str(); s.stats[k] = r.pod<std::int32_t>(); }
		n = r.pod<std::uint32_t>();
		for (std::uint32_t i = 0; i < n && r.ok; ++i) { auto k = r.str(); auto d = r.pod<double>(); s.dailyCount[k] = { d, r.pod<int>() }; }
		s.activeTitle = r.str();
		n = r.pod<std::uint32_t>();
		for (std::uint32_t i = 0; i < n && r.ok; ++i) s.ownedTitles.insert(r.str());
		n = r.pod<std::uint32_t>();
		for (std::uint32_t i = 0; i < n && r.ok; ++i) { auto k = r.str(); s.nicknameLastTrigger[k] = r.pod<double>(); }
		n = r.pod<std::uint32_t>();
		for (std::uint32_t i = 0; i < n && r.ok; ++i) { auto k = r.str(); s.warSide[k] = r.str(); }
		if (!r.ok) { err = "truncated save"; return false; }
		state = std::move(s);
		return true;
	}
}
