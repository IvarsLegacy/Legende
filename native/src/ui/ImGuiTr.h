// Legende 1.2.1 - the ImGui calls of the F1 menu (Menu.cpp, MenuLegende.cpp) through translation.json (Translate.cpp).
// Same names as ImGuiMCP: the label / format is translated, and so is every C-string argument (hold names, stages ...).
// Placeholders are checked when the file is loaded, so a translated format takes the same arguments.
#pragma once

#include <type_traits>
#include <vector>

namespace ImGuiT
{
	template <class T>
	decltype(auto) Arg(T&& v)
	{
		if constexpr (std::is_same_v<std::decay_t<T>, const char*> || std::is_same_v<std::decay_t<T>, char*>) return LGD::Tr(v);
		else return std::forward<T>(v);
	}

	template <class... A> void Text(const char* f, A&&... a) { ImGuiMCP::Text(LGD::Tr(f), Arg(std::forward<A>(a))...); }
	template <class... A> void TextDisabled(const char* f, A&&... a) { ImGuiMCP::TextDisabled(LGD::Tr(f), Arg(std::forward<A>(a))...); }
	template <class... A> void TextWrapped(const char* f, A&&... a) { ImGuiMCP::TextWrapped(LGD::Tr(f), Arg(std::forward<A>(a))...); }
	template <class... A> void BulletText(const char* f, A&&... a) { ImGuiMCP::BulletText(LGD::Tr(f), Arg(std::forward<A>(a))...); }
	template <class... A> void TextColored(const ImGuiMCP::ImVec4 c, const char* f, A&&... a) { ImGuiMCP::TextColored(c, LGD::Tr(f), Arg(std::forward<A>(a))...); }

	inline void TextUnformatted(const char* t, const char* end = nullptr) { ImGuiMCP::TextUnformatted(end ? t : LGD::Tr(t), end); }
	inline void SeparatorText(const char* l) { ImGuiMCP::SeparatorText(LGD::Tr(l)); }
	inline bool Button(const char* l, const ImGuiMCP::ImVec2 size = ImGuiMCP::ImVec2(0, 0)) { return ImGuiMCP::Button(LGD::Tr(l), size); }
	inline bool Checkbox(const char* l, bool* v) { return ImGuiMCP::Checkbox(LGD::Tr(l), v); }
	inline bool RadioButton(const char* l, bool active) { return ImGuiMCP::RadioButton(LGD::Tr(l), active); }
	inline bool CollapsingHeader(const char* l, ImGuiMCP::ImGuiTreeNodeFlags f = 0) { return ImGuiMCP::CollapsingHeader(LGD::Tr(l), f); }
	inline void ProgressBar(float frac, const ImGuiMCP::ImVec2 size = ImGuiMCP::ImVec2(-FLT_MIN, 0), const char* overlay = nullptr)
	{
		ImGuiMCP::ProgressBar(frac, size, overlay && *overlay ? LGD::Tr(overlay) : overlay);
	}
	inline bool SliderInt(const char* l, int* v, int lo, int hi, const char* f = "%d", ImGuiMCP::ImGuiSliderFlags fl = 0)
	{
		return ImGuiMCP::SliderInt(LGD::Tr(l), v, lo, hi, LGD::Tr(f), fl);
	}
	inline bool Combo(const char* l, int* cur, const char* const items[], int n, int h = -1)
	{
		std::vector<const char*> t(static_cast<std::size_t>(n));
		for (int i = 0; i < n; ++i) t[static_cast<std::size_t>(i)] = LGD::Tr(items[i]);
		return ImGuiMCP::Combo(LGD::Tr(l), cur, t.data(), n, h);
	}

	// "Other mods/Links and switches": each part of a section path on its own
	inline std::string Path(const std::string& p)
	{
		std::string out;
		std::size_t a = 0;
		while (true) {
			const auto b = p.find('/', a);
			out += LGD::Tr(p.substr(a, b == std::string::npos ? std::string::npos : b - a));
			if (b == std::string::npos) break;
			out += '/';
			a = b + 1;
		}
		return out;
	}
}
