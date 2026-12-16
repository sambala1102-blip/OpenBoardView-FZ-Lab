#include "platform.h"

#include "Fonts.h"

#include <cmath>
#include <cstring>
#include <deque>
#include <string>
#include <vector>
#include <utility>

#include "imgui/imgui.h"

#include "Renderers/Renderers.h"
#include "DPI.h"
#include "utils.h"

constexpr const float Fonts::MAX_FONT_SIZE;

std::string Fonts::load(std::string customFont) {
	// Font selection
	std::deque<std::string> fontList(
	    {"Roboto", "Liberation Sans", "DejaVu Sans", "Arial", "Helvetica", ""}); // Empty string = use system default font

	if (!customFont.empty()) fontList.push_front(customFont);

	ImGuiIO &io = ImGui::GetIO();

	for (const auto &name : fontList) {
#ifdef _WIN32
		SDL_Log("FZDIAG: Fonts::load trying font=%s", name.c_str());
		std::vector<char> ttf = load_font(name);
		SDL_Log("FZDIAG: Fonts::load font data ready; name=%s size=%u data=%p", name.c_str(), static_cast<unsigned int>(ttf.size()), ttf.empty() ? nullptr : static_cast<const void *>(ttf.data()));

		if (!ttf.empty()) {
			// Keep the vector's allocation alive: ImGui stores this pointer and
			// will read it later when building the font atlas.
			fontData.push_back(std::move(ttf));

			ImFontConfig font_cfg{};
			std::strncpy(font_cfg.Name, name.c_str(), sizeof(font_cfg.Name));
			font_cfg.Name[sizeof(font_cfg.Name) - 1] = '\0';
			font_cfg.FontData = fontData.back().data();
			font_cfg.FontDataSize = static_cast<int>(fontData.back().size());
			font_cfg.FontDataOwnedByAtlas = false;

			SDL_Log("FZDIAG: before ImFontAtlas::AddFont; name=%s data=%p size=%d", name.c_str(), static_cast<void *>(font_cfg.FontData), font_cfg.FontDataSize);
			ImFont *added_font = io.Fonts->AddFont(&font_cfg);
			SDL_Log("FZDIAG: after ImFontAtlas::AddFont; name=%s result=%p", name.c_str(), static_cast<void *>(added_font));
			if (added_font != nullptr) {
				SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Loaded font: %s", name.c_str());
				SDL_Log("FZDIAG: Fonts::load returning font=%s", name.c_str());
				return name;
			} else {
				SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Cannot load font %s", name.c_str());
			}
		} else {
			SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Cannot load font %s: not found", name.c_str());
		}
#else
		const std::string fontpath = get_font_path(name);
		if (fontpath.empty()) {
			SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Cannot load font %s: not found", name.c_str());
			continue;
		}
		// ImGui handles TrueType and OpenType fonts, exclude anything which has a different ext
		if (check_fileext(fontpath, ".ttf") || check_fileext(fontpath, ".otf")) {
			io.Fonts->AddFontFromFileTTF(fontpath.c_str());
			SDL_LogInfo(SDL_LOG_CATEGORY_APPLICATION, "Loaded font: %s, path: %s", name.c_str(), fontpath.c_str());
			return name;
		} else {
			SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Cannot load font %s: file name %s does not have .ttf or .otf extension", name.c_str(), fontpath.c_str());
		}
#endif
	}
	return {};
}

std::string Fonts::reload(std::string customFont) {
	ImGuiIO &io = ImGui::GetIO();
	io.Fonts->Clear();
	// The atlas no longer references the previous buffers after Clear().
	fontData.clear();
	return this->load(customFont);
}
