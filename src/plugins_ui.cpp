// The Plugins page (docs/plugins.md): the top bar's fifth tab. Two lists that
// look alike and are not: extensions, built into this project's game on every
// console, and plugins, read by a finished PC game when it starts.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>

#include "app.hpp"
#include "app_internal.hpp"
#include "extension.hpp"
#include "gameplugins.hpp"
#include "platform.hpp"
#include "theme.hpp"
#include "toolkit.hpp"
#include "uiscript.hpp"
#include "widgets.hpp"

#include <imgui_internal.h>

namespace fs = std::filesystem;

namespace {

fs::path rememberedAt() {
    const fs::path dir = platform::configDir();
    return dir.empty() ? fs::path() : dir / "plugins-folder.txt";
}

/** Objects of the project that use an extension, by name. */
std::vector<std::string> usersOf(const Project& p, const extension::Info& e) {
    std::vector<std::string> out;
    const auto look = [&](const std::vector<SceneObject>& objects) {
        for (const SceneObject& o : objects) {
            bool uses = false;
            for (const std::string& s : o.scripts)
                uses = uses || std::find(e.objectScripts.begin(), e.objectScripts.end(), s) != e.objectScripts.end();
            for (const FlowNode& n : o.flowGraph.nodes)
                uses = uses || std::find(e.flowNodeKeys.begin(), e.flowNodeKeys.end(), n.type) != e.flowNodeKeys.end();
            if (uses) out.push_back(o.name);
        }
    };
    for (const SceneData& s : p.scenes) look(s.objects);
    for (const Prefab& f : p.prefabs) look(f.objects);
    return out;
}

std::string some(const std::vector<std::string>& names) {
    std::string out;
    for (size_t i = 0; i < names.size() && i < 3; ++i) out += (i ? ", " : "") + names[i];
    if (names.size() > 3) out += " and " + std::to_string(names.size() - 3) + " more";
    return out;
}

void dim(const std::string& text) {
    if (text.empty()) return;
    ImGui::PushStyleColor(ImGuiCol_Text, theme::semantics().textDim);
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(text.c_str());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

/** The first line of a card: the switch, the name, the version. True when the
 * switch was clicked; `on` is then what is wanted. A `locked` one can't be. */
bool cardHead(const std::string& name, const std::string& version, bool* on, bool locked = false) {
    ImGui::BeginDisabled(locked);
    const bool flipped = ui::Switch("##on", on);
    ImGui::EndDisabled();
    uiscript::nameItem(ImGui::GetItemID(), ("Turn " + name).c_str());
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip)) ImGui::SetTooltip(*on ? "On. Click to turn off" : "Off. Click to turn on");
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    {
        ui::FontScope bold(ui::boldFont());
        ImGui::TextUnformatted(name.c_str());
    }
    if (!version.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(theme::semantics().textDim, "%s", version.c_str());
    }
    return flipped;
}

}  // namespace

void App::setGamePluginsRoot(const std::string& root) {
    gamePluginsRoot_ = root;
    pluginsScannedAt_ = -1.0;
    if (const fs::path at = rememberedAt(); !at.empty()) std::ofstream(at, std::ios::binary) << root;
}

void App::drawPluginsPage() {
    const theme::Semantics& sem = theme::semantics();
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    if (!gamePluginsRootRead_) {
        gamePluginsRootRead_ = true;
        if (const fs::path at = rememberedAt(); !at.empty()) {
            std::ifstream f(at, std::ios::binary);
            std::getline(f, gamePluginsRoot_);
        }
    }

    // Read again every two seconds and after any change, but never while a
    // setting is being typed.
    static std::vector<extension::Info> live, off;
    static std::vector<gameplugins::Info> game;
    static std::string scannedFor;
    if (pluginsScannedAt_ < 0.0 || scannedFor != project_.dir ||
        (ImGui::GetTime() - pluginsScannedAt_ > 2.0 && !ImGui::IsAnyItemActive())) {
        live = extension::list(project_.dir);
        off = extension::listOff(project_.dir);
        game = gameplugins::list(gamePluginsRoot_);
        scannedFor = project_.dir;
        pluginsScannedAt_ = ImGui::GetTime();
    }
    const auto done = [&](const std::string& err, const std::string& well) {
        statusMessage_ = err.empty() ? well : err;
        pluginsScannedAt_ = -1.0;
    };

    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::SetNextWindowViewport(vp->ID);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(scaled(24), scaled(20)));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, sem.ground);
    ImGui::Begin("Plugins", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoCollapse |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
                     ImGuiWindowFlags_NoBringToFrontOnFocus);
    {
        // Above the dockspace's own background, as the welcome screen does it.
        char host[40];
        std::snprintf(host, sizeof(host), "WindowOverViewport_%08X", vp->ID);
        if (ImGuiWindow* hw = ImGui::FindWindowByName(host)) ImGui::BringWindowToDisplayBack(hw);
    }
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);

    // A readable column in the middle of a wide window.
    const float wide = ImMin(ImGui::GetContentRegionAvail().x, scaled(860));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + IM_TRUNC((ImGui::GetContentRegionAvail().x - wide) * 0.5f));
    ImGui::BeginChild("##pluginscolumn", ImVec2(wide, 0.0f), ImGuiChildFlags_AutoResizeY);

    ui::Heading("Plugins", "Add to a game without changing the game itself");
    ImGui::Dummy(ImVec2(0, scaled(6)));

    // --- this project --------------------------------------------------------
    {
        ui::Caption("In this project", std::to_string(live.size() + off.size()).c_str());
        dim("Built into your game, so they work on PC, PS2 and Xbox. A change shows the next time you press Run.");
        ImGui::Dummy(ImVec2(0, scaled(4)));
        std::vector<std::pair<const extension::Info*, bool>> all;
        for (const auto& e : live) all.push_back({&e, true});
        for (const auto& e : off) all.push_back({&e, false});
        std::sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first->folder < b.first->folder; });
        for (const auto& [e, isOn] : all) {
            ImGui::PushID((e->folder + (isOn ? "/on" : "/off")).c_str());
            ui::BeginCard("##card");
            bool on = isOn;
            const std::vector<std::string> users = isOn ? usersOf(project_, *e) : std::vector<std::string>();
            if (cardHead(e->name, e->version, &on, !users.empty()))
                done(extension::setOn(project_.dir, e->folder, on), e->name + (on ? " is on" : " is off")),
                    flownode::loadForProject(project_.dir);
            dim(e->description);
            if (!e->problem.empty()) ui::StatusLine(2, e->problem.c_str());
            if (!users.empty()) dim("Used by " + some(users) + ", so it can't be turned off just now.");
            if (ui::GhostButton("Open folder"))
                platform::revealInFileManager(
                    (fs::path(isOn ? extension::rootDir(project_.dir) : extension::offDir(project_.dir)) / e->folder / "extension.json").string());
            uiscript::nameItem(ImGui::GetItemID(), ("Open folder of " + e->name).c_str());
            ui::EndCard();
            ImGui::PopID();
        }
        if (all.empty()) dim("None yet.");
        if (ui::SecondaryButton("Add from a folder...##project")) {
            const std::string picked = pickFolder();
            std::string folder;
            if (!picked.empty()) {
                const std::string err = extension::install(project_.dir, picked, &folder);
                done(err, "Added " + folder);
                if (err.empty()) flownode::loadForProject(project_.dir);
            }
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
            ImGui::SetTooltip("Copies in a folder holding extension.json.\nProject > Scripts makes a new one, or removes one for good.");
    }
    ImGui::Dummy(ImVec2(0, scaled(18)));

    // --- a finished game -----------------------------------------------------
    {
        ui::Caption("In a finished game", gamePluginsRoot_.empty() ? nullptr : std::to_string(game.size()).c_str());
        dim("Read by the game when it starts, so nothing is built again. PC only.");
        ImGui::Dummy(ImVec2(0, scaled(4)));
        const auto choose = [&] {
            if (const std::string picked = pickFolder(); !picked.empty()) setGamePluginsRoot(gameplugins::rootFor(picked));
        };
        if (gamePluginsRoot_.empty()) {
            if (ui::SecondaryButton("Choose the game's folder...")) choose();
        } else {
            dim(gamePluginsRoot_);
            for (gameplugins::Info& p : game) {
                ImGui::PushID(p.folder.c_str());
                ui::BeginCard("##card");
                bool on = p.on;
                if (cardHead(p.name, p.version, &on)) {
                    done(gameplugins::setOn(gamePluginsRoot_, p, on),
                         p.name + (on ? " is on" : " is off") + " from the game's next start");
                    p.on = on;
                }
                dim(p.about + (p.author.empty() ? "" : (p.about.empty() ? "By " : " By ") + p.author + "."));
                if (!p.problem.empty()) ui::StatusLine(2, p.problem.c_str());
                if (!p.settings.empty() && ui::Disclosure("Settings", std::to_string(p.settings.size()).c_str())) {
                    ui::InspectorRows rows(scaled(110), scaled(320));
                    for (gameplugins::Setting& s : p.settings) {
                        using Type = json::Value::Type;
                        bool finished = false;
                        // What it does, in the author's words; the name in the file is in the help.
                        const std::string label = (s.what.empty() ? s.id : s.what) + "###" + s.id;
                        if (s.is.type == Type::Bool) {
                            finished = ui::Switch(label.c_str(), &s.is.boolean);
                        } else if (s.is.type == Type::Number) {
                            // As long as the number needs: 6, 0.5, 2.75.
                            char shown[32];
                            std::snprintf(shown, sizeof shown, "%.6g", s.is.number);
                            if (ui::InputText(label.c_str(), shown, sizeof shown, ImGuiInputTextFlags_CharsScientific)) {
                                char* end = nullptr;
                                const double v = std::strtod(shown, &end);
                                if (end != shown && !*end && std::isfinite(v)) s.is.number = v;
                            }
                            finished = ImGui::IsItemDeactivatedAfterEdit();
                        } else if (s.is.type == Type::String) {
                            char words[256];
                            std::snprintf(words, sizeof words, "%s", s.is.str.c_str());
                            if (ui::InputText(label.c_str(), words, sizeof words)) s.is.str = words;
                            finished = ImGui::IsItemDeactivatedAfterEdit();
                        }
                        if (!s.what.empty()) ui::RowHelp((s.what + "\nCalled \"" + s.id + "\" in the plugin.").c_str());
                        if (finished) done(gameplugins::set(gamePluginsRoot_, p, s.id, s.is), p.name + "'s settings are saved for the game's next start");
                    }
                }
                if (ui::GhostButton("Open folder"))
                    platform::revealInFileManager((fs::path(gamePluginsRoot_) / p.folder / "plugin.json").string());
                uiscript::nameItem(ImGui::GetItemID(), ("Open folder of " + p.name).c_str());
                ui::EndCard();
                ImGui::PopID();
            }
            if (game.empty()) dim("None yet.");
            if (ui::SecondaryButton("Add from a folder...##game")) {
                if (const std::string picked = pickFolder(); !picked.empty())
                    done(gameplugins::install(gamePluginsRoot_, picked), "Added. Turn it on with its switch");
            }
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip))
                ImGui::SetTooltip("Copies in a folder holding plugin.json.\nOnly add plugins from people you trust.");
            ImGui::SameLine();
            if (ui::GhostButton("Another game...")) choose();
        }
    }
    ImGui::EndChild();
    ImGui::End();
}
