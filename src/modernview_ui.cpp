// The modern look's part of the viewport (docs/modern-view.md): the picture
// swap, the outlines and markers drawn over it, and its small panel.
#include "app.hpp"

#include <cmath>
#include <cstdlib>

#include "imgui.h"
#include "theme.hpp"
#include "uiscript.hpp"

namespace {

// The box's twelve edges as pairs of corner numbers (bit 0 x, 1 y, 2 z).
const int kEdges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3},
                           {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};

const char* markerWord(PrimitiveType t) {
    switch (t) {
        case PrimitiveType::SpawnPoint: return "Start";
        case PrimitiveType::Player: return "Player";
        case PrimitiveType::Emitter: return "Particles";
        case PrimitiveType::SoundEmitter: return "Sound";
        case PrimitiveType::PointLight: return "Light";
        case PrimitiveType::Camera: return "Camera";
        case PrimitiveType::Vehicle: return "Vehicle";
        case PrimitiveType::Road: return "Road";
        default: return "";
    }
}

}  // namespace

bool App::modernPossible() const {
    return modernOffered() && !viewportPs2_ && !viewport_.orthographic() && !ModernView::viewerPath().empty();
}

bool App::modernOffered() const {
    return hasProject_ && modern_.look.modern && !ModernView::viewerPath().empty();
}

const char* App::engineHint(bool modern) {
    if (!modern) return "PS2, Xbox and PC, as always.";
#if defined(__linux__)
    if (ModernView::viewerPath().empty()) return "For PC. Its viewer (tyra-pc-modernview) isn't beside this editor yet.";
    return "For PC with Vulkan. Turn it on at the bottom right of the viewport.";
#else
    return "For PC with Vulkan. Its picture shows only in the Linux editor so far.";
#endif
}

void App::setProjectEngine(bool modern) {
    if (!hasProject_ || modern_.look.modern == modern) return;
    if (!modern && modern_.look.on) setModernLook(false);
    modern_.look.modern = modern;
    modern_.saveLook(project_.dir);
}

void App::setModernLook(bool on) {
    if (on && !modern_.look.modern) return;
    if (!on && !modern_.look.on) return;
    if (on && viewportPs2_) {
        viewportPs2_ = false;
        saveGlobalConfig();
    }
    modern_.look.on = on;
    if (!on) modern_.stop();
    modern_.retry();
    if (hasProject_) modern_.saveLook(project_.dir);
}

uint32_t App::modernFrame(uint32_t editorTex, const ImVec2& avail, const std::vector<SceneObject>& objects) {
    modernShown_ = false;
    if (!modern_.look.on || !modernPossible()) return editorTex;
    std::vector<char> hidden(project_.objects().size(), 0);
    for (size_t i = 0; i < hidden.size(); ++i) hidden[i] = isObjectHiddenInEditor(project_.objects()[i]) ? 1 : 0;
    ModernView::View v;
    viewport_.currentCamera(v.eye, v.look);
    // projMatrix()[5] = 1 / tan(half the view's angle)
    v.fovY = 2.0f * std::atan(1.0f / viewport_.projMatrix()[5]);
    const float dpi = ImGui::GetIO().DisplayFramebufferScale.x;
    v.width = (int)(avail.x * dpi), v.height = (int)(avail.y * dpi);
    v.rest = ImGui::GetIO().AppFocusLost;
    const uint32_t tex = modern_.frame(project_, objects, hidden, v);
    modernShown_ = tex != 0;
    return tex ? tex : editorTex;
}

void App::modernOverlay(const ImVec2& pos, const ImVec2& avail, const std::vector<SceneObject>& objects) {
    if (!modern_.look.on || !modernOffered()) return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(pos, ImVec2(pos.x + avail.x, pos.y + avail.y), true);
    auto at = [&](const float w[3], ImVec2& o) {
        float u, v;
        if (!viewport_.projectToImage(w, u, v)) return false;
        o = ImVec2(pos.x + u * avail.x, pos.y + v * avail.y);
        return true;
    };
    if (modernShown_) {
        const theme::Semantics& sem = theme::semantics();
        for (size_t i = 0; i < objects.size() && i < project_.objects().size(); ++i) {
            const SceneObject& o = objects[i];
            if (isObjectHiddenInEditor(project_.objects()[i])) continue;
            const bool sel = isSelected((int)i);
            float lo[3], hi[3];
            if (modern_.bounds(o, lo, hi)) {
                if (!sel) continue;
                float m[16];
                modernObjectMatrix(o, m);
                ImVec2 p[8];
                bool ok[8];
                for (int c = 0; c < 8; ++c) {
                    const float q[3] = {c & 1 ? hi[0] : lo[0], c & 2 ? hi[1] : lo[1], c & 4 ? hi[2] : lo[2]};
                    float w[3];
                    for (int k = 0; k < 3; ++k) w[k] = m[k] * q[0] + m[k + 4] * q[1] + m[k + 8] * q[2] + m[k + 12];
                    ok[c] = at(w, p[c]);
                }
                for (const auto& e : kEdges)
                    if (ok[e[0]] && ok[e[1]]) dl->AddLine(p[e[0]], p[e[1]], ImGui::GetColorU32(sem.accent), scaled(1.5f));
            } else if (const char* word = markerWord(o.type); *word || sel) {
                // Things with no shape of their own: a dot and what it is.
                ImVec2 c;
                if (!at(o.position, c)) continue;
                const float r = scaled(sel ? 6.0f : 4.5f);
                dl->AddCircleFilled(c, r + scaled(1.5f), IM_COL32(0, 0, 0, 140));
                dl->AddCircleFilled(c, r, sel ? ImGui::GetColorU32(sem.accent)
                                              : ImGui::GetColorU32(ImVec4(o.color[0], o.color[1], o.color[2], 1)));
                dl->AddText(ImVec2(c.x + r + scaled(5.0f), c.y - ImGui::GetFontSize() * 0.5f), IM_COL32(255, 255, 255, 220), word);
            }
        }
    }
    std::string say = modern_.problem();
    if (say.empty() && viewportPs2_) say = "";
    else if (say.empty() && viewport_.orthographic()) say = "The modern look needs the perspective view (Num 5).";
    else if (say.empty() && !modernShown_) say = "Starting the modern look...";
    if (!say.empty()) {
        const ImVec2 sz = ImGui::CalcTextSize(say.c_str());
        const ImVec2 p(pos.x + (avail.x - sz.x) * 0.5f, pos.y + avail.y * 0.18f);
        const float pad = scaled(8.0f);
        dl->AddRectFilled(ImVec2(p.x - pad, p.y - pad), ImVec2(p.x + sz.x + pad, p.y + sz.y + pad), IM_COL32(0, 0, 0, 170), pad);
        dl->AddText(p, IM_COL32_WHITE, say.c_str());
    }
    dl->PopClipRect();
}

void App::drawModernPanel(const ImVec2& pos, const ImVec2& avail) {
    if (!modern_.look.on || !modernOffered() || viewportPs2_ || avail.x < 1.0f) return;
    ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);  // stays in the editor's window
    ImGui::SetNextWindowPos(ImVec2(pos.x + avail.x - scaled(16.0f), pos.y + scaled(132.0f)), ImGuiCond_Always,
                            ImVec2(1.0f, 0.0f));
    if (ImGui::Begin("Modern look", nullptr,
                     ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoFocusOnAppearing |
                         ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::PushItemWidth(scaled(170.0f));
        bool keep = false;
        const int minutes = (int)std::lround(modern_.look.hour * 60.0f) % 1440;
        char clock[16];
        std::snprintf(clock, sizeof(clock), "%02d:%02d", minutes / 60, minutes % 60);
        ImGui::SliderFloat("Time of day", &modern_.look.hour, 0.0f, 24.0f, clock);
        keep |= ImGui::IsItemDeactivatedAfterEdit();
        ImGui::DragFloat("Water height", &modern_.look.water, 0.02f, -200.0f, 200.0f, "%.2f");
        keep |= ImGui::IsItemDeactivatedAfterEdit();
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Ground lower than this is under water. Dig below it to make a lake.");
        ImGui::SliderFloat("Grass", &modern_.look.grass, 0.0f, 1.0f, "%.2f");
        keep |= ImGui::IsItemDeactivatedAfterEdit();
        if (keep) modern_.saveLook(project_.dir);
        ImGui::PopItemWidth();
        const bool busy = modern_.walking();
        ImGui::BeginDisabled(busy || !modernShown_);
        if (ImGui::Button(busy ? "Walking in the other window###walk" : "Walk around here###walk")) {
            float eye[3], look[3];
            viewport_.currentCamera(eye, look);
            modern_.walk(project_, look[0], look[2], std::atan2(look[0] - eye[0], look[2] - eye[2]));
        }
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("Opens a window with a character, where the camera is looking.\n"
                              "WASD walks, Shift runs, Space jumps, E uses, Esc closes it.\n"
                              "The logic blocks on your objects run there.");
        if (!modern_.problem().empty() && ImGui::Button("Try again")) modern_.retry();
    }
    ImGui::End();
}
