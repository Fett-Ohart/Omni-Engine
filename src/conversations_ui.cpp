// -------------------------------------------------------------------------
// The Conversations window (Tools > Conversations, docs/conversations.md):
// parts on the left, the selected part written out like a script in the
// middle, and on the right a player to try it (talks::Player) and its look.
//
// Conversations are project-wide data: edits go through commitChange() like
// the credits rolls, whose window (credits_ui.cpp) explains the undo rule.
// -------------------------------------------------------------------------
#include "app.hpp"
#include "app_internal.hpp"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "audiopreview.hpp"
#include "boxmap.hpp"
#include "platform.hpp"
#include "theme.hpp"
#include "toolkit.hpp"

#include <imgui.h>

namespace fs = std::filesystem;

namespace {

int resizeString(ImGuiInputTextCallbackData* d) {
    if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        auto* s = static_cast<std::string*>(d->UserData);
        s->resize((size_t)d->BufTextLen);
        d->Buf = s->data();
    }
    return 0;
}

// A text field over a std::string. The label is the ID (and what --ui-script
// clicks by); `hint` shows while it is empty.
bool field(const char* id, std::string& s, const char* hint, float width) {
    ImGui::SetNextItemWidth(width);
    return ImGui::InputTextWithHint(id, hint, s.data(), s.capacity() + 1,
                                    ImGuiInputTextFlags_CallbackResize, resizeString, &s);
}

bool words(const char* id, std::string& s, float width) {
    const float wrap = std::max(40.0f, width - ImGui::GetStyle().FramePadding.x * 2.0f);
    const float h = ImGui::CalcTextSize((s + " ").c_str(), nullptr, false, wrap).y;
    const float line = ImGui::GetTextLineHeight();
    // While its window is still being laid out, ImGui hands in a multi-line field
    // twice (the field and the child holding it): not two widgets with one id.
    ImGui::PushItemFlag(ImGuiItemFlags_AllowDuplicateId, true);
    const bool edited = ImGui::InputTextMultiline(
        id, s.data(), s.capacity() + 1,
        ImVec2(width, std::max(h, line * 2.0f) + ImGui::GetStyle().FramePadding.y * 2.0f + 2.0f),
        ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_WordWrap |
            ImGuiInputTextFlags_CtrlEnterForNewLine,
        resizeString, &s);
    ImGui::PopItemFlag();
    return edited;
}

std::string preview(const std::string& s, size_t n) {
    std::string out = s.substr(0, n);
    std::replace(out.begin(), out.end(), '\n', ' ');
    while (!out.empty() && ((unsigned char)out.back() & 0xC0) == 0x80 && s.size() > n)
        out.pop_back();  // never half a UTF-8 letter
    return s.size() > n ? out + "..." : out;
}

template <typename T>
bool moveOrErase(std::vector<T>& v, int i, int action) {
    if (action == 1 && i > 0) return std::swap(v[i], v[i - 1]), true;
    if (action == 2 && i + 1 < (int)v.size()) return std::swap(v[i], v[i + 1]), true;
    if (action == 3) return v.erase(v.begin() + i), true;
    return false;
}

// The parts as boxes; box 0 is the first part. Steps come first in a box, then
// the answers, one row each.
std::vector<boxmap::Box> mapOf(const talks::Conversation& c, const std::vector<talks::Problem>& problems) {
    using talks::Step;
    auto where = [&](const std::string& part) {
        if (part.empty()) return boxmap::kEnd;
        const int i = c.partIndex(part);
        return i < 0 ? boxmap::kLost : i;
    };
    std::vector<boxmap::Box> out;
    for (const talks::Part& p : c.parts) {
        boxmap::Box b;
        b.label = p.name;
        b.tone = out.empty() ? 1 : 0;
        for (const Step& s : p.steps) {
            const bool some = !s.cond.what.empty();
            switch (s.kind) {
                case Step::Say: b.rows.push_back({s.who.empty() ? s.text : s.who + ": " + s.text, boxmap::kNowhere, some ? 1 : 0}); break;
                case Step::SetValue: b.rows.push_back({"remember " + s.target, boxmap::kNowhere, 2}); break;
                case Step::AddValue: b.rows.push_back({"add to " + s.target, boxmap::kNowhere, 2}); break;
                case Step::SendEvent: b.rows.push_back({"event " + s.target, boxmap::kNowhere, 2}); break;
                case Step::PlaySound: b.rows.push_back({"sound " + s.target, boxmap::kNowhere, 2}); break;
                default: b.rows.push_back({some ? "if " + s.cond.what : "goes on", where(s.target), 1, some}); break;
            }
        }
        for (const talks::Answer& a : p.answers) b.rows.push_back({a.text, where(a.part), 3, !a.cond.what.empty()});
        out.push_back(std::move(b));
    }
    for (const talks::Problem& p : problems)
        if (p.part >= 0 && p.part < (int)out.size()) out[p.part].hint = true;
    return out;
}

ImU32 colour(const float* c, float a) {
    return ImGui::GetColorU32(ImVec4(c[0], c[1], c[2], a));
}

}  // namespace

// What a conversation can remember: saved values, then facts. A new saved value
// is made right here, because "remember that they met" should not need a trip
// to another window.
bool App::talkValueCombo(const char* id, std::string& value, float width) {
    bool changed = false;
    ImGui::SetNextItemWidth(width);
    if (!ImGui::BeginCombo(id, value.empty() ? "<pick>" : value.c_str())) return false;
    ImGui::SeparatorText("Saved values");
    for (const SaveValue& v : project_.saveValues)
        if (ImGui::Selectable((v.name + "##sv").c_str(), v.name == value)) {
            value = v.name;
            changed = true;
        }
    bool heading = false;
    for (const facts::Fact& f : project_.facts) {
        if (f.isComputed() || f.isPosition()) continue;
        if (!heading) ImGui::SeparatorText("World facts");
        heading = true;
        if (ImGui::Selectable((f.name + "##fact").c_str(), f.name == value)) {
            value = f.name;
            changed = true;
        }
    }
    ImGui::Separator();
    static std::string fresh;
    field("##New saved value", fresh, "new saved value", scaled(150.0f));
    ImGui::SameLine();
    const bool known = talks::resolveInText(project_, fresh).kind != talks::RefKind::None;
    if (ui::GhostButton("Add value", 0.0f, !fresh.empty() && !known)) {
        project_.saveValues.push_back(SaveValue{fresh, 0.0f});
        value = fresh;
        fresh.clear();
        changed = true;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndCombo();
    return changed;
}

// "only if [value] [at least] [1]", with a way to take it off again.
bool App::talkCondRow(talks::Cond& c) {
    bool changed = false;
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("only if");
    ImGui::SameLine();
    changed |= talkValueCombo("##Condition value", c.what, scaled(150.0f));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(scaled(100.0f));
    if (ImGui::BeginCombo("##cmp", facts::cmpLabel(c.cmp))) {
        for (const facts::CmpInfo& i : facts::cmpInfos())
            if (ImGui::Selectable(i.label, i.op == c.cmp)) {
                c.cmp = i.op;
                changed = true;
            }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(scaled(70.0f));
    ImGui::DragFloat("##than", &c.value, 0.1f, 0.0f, 0.0f, "%g");
    changed |= ImGui::IsItemDeactivatedAfterEdit();
    return changed;
}

bool App::talkSoundCombo(const char* id, std::string& sound, const char* none, bool mayBeNone) {
    if (!ImGui::BeginCombo(id, sound.empty() ? none : fs::path(sound).filename().string().c_str()))
        return false;
    bool changed = false;
    if (mayBeNone && ImGui::Selectable(none, sound.empty())) {
        sound.clear();
        changed = true;
    }
    for (const std::string& snd : project_.sounds)
        if (ImGui::Selectable(snd.c_str(), snd == sound)) {
            sound = snd;
            changed = true;
        }
    if (project_.sounds.empty())
        ImGui::TextDisabled("Import a sound on the Project panel's Audio page first.");
    ImGui::EndCombo();
    return changed;
}

bool App::talkPartCombo(const char* id, const talks::Conversation& c, std::string& part,
                        float width) {
    bool changed = false;
    const bool lost = !part.empty() && c.partIndex(part) < 0;
    ImGui::SetNextItemWidth(width);
    if (lost) ImGui::PushStyleColor(ImGuiCol_Text, theme::semantics().danger);
    const bool open = ImGui::BeginCombo(id, part.empty() ? "end the conversation" : part.c_str());
    if (lost) ImGui::PopStyleColor();
    if (!open) return false;
    if (ImGui::Selectable("end the conversation", part.empty())) {
        part.clear();
        changed = true;
    }
    for (const talks::Part& p : c.parts)
        if (ImGui::Selectable((p.name + "##part").c_str(), p.name == part)) {
            part = p.name;
            changed = true;
        }
    ImGui::EndCombo();
    return changed;
}

std::vector<App::ToolRef> App::conversationStartedBy(const std::string& name) const {
    std::vector<ToolRef> out;
    for (int si = 0; si < (int)project_.scenes.size(); ++si)
        for (int oi = 0; oi < (int)project_.scenes[si].objects.size(); ++oi) {
            const SceneObject& o = project_.scenes[si].objects[oi];
            ToolRef ref;
            ref.scene = si;
            ref.object = oi;
            if (o.conversation == name) {
                ref.text = "talking to " + o.name;
                out.push_back(ref);
            }
            for (const FlowNode& n : o.flowGraph.nodes)
                if (n.type == "StartConversation" && n.str == name) {
                    ref.text = "a Start Conversation node in " + o.name;
                    out.push_back(ref);
                    break;
                }
        }
    return out;
}

void App::openConversation(const std::string& name) {
    showConversations_ = true;
    pendingFocusWindow_ = "Conversations";
    for (int i = 0; i < (int)project_.conversations.size(); ++i)
        if (project_.conversations[i].name == name) {
            selectedTalk_ = i;
            talkPart_ = 0;
            talkTry_ = {};
        }
}

// The box as the game lays it out (conversation_codegen.inc, draw()), in the
// editor's own font: the shape is right, the exact line breaks are the game's.
void App::drawTalkPreview(const talks::Conversation& c, float w) {
    const float h = w * 9.0f / 16.0f;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 o = ImGui::GetCursorScreenPos();
    const theme::Semantics& sem = theme::semantics();
    dl->AddRectFilled(o, ImVec2(o.x + w, o.y + h), IM_COL32(92, 116, 128, 255),
                      ImGui::GetStyle().FrameRounding);
    dl->PushClipRect(o, ImVec2(o.x + w, o.y + h), true);
    ImFont* font = ImGui::GetFont();
    const float size = (float)c.textSize * h / 448.0f, lineH = size * 1.35f, pad = size * 0.8f;
    const float bx = o.x + w * 0.07f, bw = w * 0.86f, bh = lineH * 3.0f + pad * 2.0f;
    const float by = o.y + h * 0.93f - bh;
    auto width = [&](const std::string& s) {
        return font->CalcTextSizeA(size, FLT_MAX, 0.0f, s.c_str()).x;
    };
    if (!talkTry_.active) {
        const char* t = "Press Try it";
        const ImVec2 ts = ImGui::CalcTextSize(t);
        dl->AddText(ImVec2(o.x + (w - ts.x) * 0.5f, o.y + (h - ts.y) * 0.5f),
                    IM_COL32(255, 255, 255, 170), t);
    } else {
        dl->AddRectFilled(ImVec2(bx, by), ImVec2(bx + bw, by + bh), colour(c.boxColor, c.boxOpacity));
        if (!talkTry_.who.empty()) {
            const float pw = width(talkTry_.who) + pad * 1.4f;
            dl->AddRectFilled(ImVec2(bx, by - size * 1.5f), ImVec2(bx + pw, by),
                              colour(c.nameColor, 1.0f));
            dl->AddText(font, size, ImVec2(bx + pad * 0.7f, by - size * 1.25f), IM_COL32_WHITE,
                        talkTry_.who.c_str());
        }
        const ImVec4 clip(bx, by, bx + bw, by + bh);
        dl->AddText(font, size, ImVec2(bx + pad, by + pad), IM_COL32_WHITE, talkTry_.text.c_str(),
                    nullptr, bw - pad * 2.0f, &clip);
        if (!talkTry_.answers.empty() && talkTry_.part >= 0 &&
            talkTry_.part < (int)c.parts.size()) {
            const talks::Part& part = c.parts[talkTry_.part];
            float aw = 0.0f;
            for (int a : talkTry_.answers)
                if (a < (int)part.answers.size()) aw = std::max(aw, width(part.answers[a].text));
            aw = std::min(aw + pad * 3.0f, bw);
            const float row = size * 1.6f, ah = row * (float)talkTry_.answers.size() + pad;
            const float ax = bx + bw - aw, ay = by - ah - size * 1.7f;
            dl->AddRectFilled(ImVec2(ax, ay), ImVec2(ax + aw, ay + ah),
                              colour(c.boxColor, c.boxOpacity));
            for (int i = 0; i < (int)talkTry_.answers.size(); ++i) {
                const int a = talkTry_.answers[i];
                if (a >= (int)part.answers.size()) continue;
                const float y = ay + pad * 0.5f + row * (float)i;
                if (i == 0)
                    dl->AddRectFilled(ImVec2(ax + pad * 0.4f, y), ImVec2(ax + aw - pad * 0.4f, y + row),
                                      colour(c.nameColor, 1.0f));
                dl->AddText(font, size, ImVec2(ax + pad * 1.4f, y + size * 0.25f),
                            i == 0 ? IM_COL32_WHITE : IM_COL32(255, 255, 255, 170),
                            part.answers[a].text.c_str());
            }
        }
    }
    dl->PopClipRect();
    dl->AddRect(o, ImVec2(o.x + w, o.y + h), ImGui::GetColorU32(sem.border),
                ImGui::GetStyle().FrameRounding);
    ImGui::Dummy(ImVec2(w, h));
}

void App::drawConversationsWindow() {
    if (!showConversations_ || !hasProject_) return;
    ImGui::SetNextWindowSize(ImVec2(scaled(1180), scaled(760)), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Conversations", &showConversations_)) {
        ImGui::End();
        return;
    }
    const theme::Semantics& sem = theme::semantics();
    const float em = ImGui::GetFontSize();
    auto& all = project_.conversations;
    bool changed = false;

    auto unique = [&](const std::string& base) {
        std::string name = base;
        for (int n = 2;; ++n) {
            bool taken = false;
            for (const auto& c : all) taken |= c.name == name;
            if (!taken) return name;
            name = base + " " + std::to_string(n);
        }
    };
    auto add = [&] {
        talks::Conversation c = talks::starter(unique("conversation"));
        if (selectedTalk_ >= 0 && selectedTalk_ < (int)all.size()) {
            // The next one should look like the last one.
            const talks::Conversation& like = all[selectedTalk_];
            talks::Conversation styled = like;
            styled.name = c.name;
            styled.parts = c.parts;
            c = styled;
        }
        all.push_back(std::move(c));
        selectedTalk_ = (int)all.size() - 1;
        talkPart_ = 0;
        talkTry_ = {};
        changed = true;
    };

    if (all.empty()) {
        if (ui::EmptyState(ui::Glyph::Comment, "Nobody talks yet",
                           "A conversation is what a character says and what the player may "
                           "answer. It works on PS2, Xbox and PC.",
                           "+ New conversation"))
            add();
        if (changed) commitChange();
        ImGui::End();
        return;
    }
    selectedTalk_ = std::clamp(selectedTalk_, 0, (int)all.size() - 1);

    for (int i = 0; i < (int)all.size(); ++i) {
        ImGui::PushID(i);
        const std::string detail = std::to_string(all[i].parts.size());
        ui::ChipFlow(ui::PillTabWidth(all[i].name.c_str(), detail.c_str()), i == 0);
        if (ui::PillTab(all[i].name.c_str(), detail.c_str(), i == selectedTalk_) &&
            i != selectedTalk_) {
            selectedTalk_ = i;
            talkPart_ = 0;
            talkTry_ = {};
        }
        ImGui::PopID();
    }
    ui::ChipFlow(ImGui::GetFrameHeight(), false);
    if (ui::ToolIconButton("+ New conversation", ui::ToolIcon::Plus)) add();
    ui::ChipFlow(ImGui::GetFrameHeight(), false);
    if (ui::MoreButton("Conversation actions", ImGui::GetFrameHeight()))
        ImGui::OpenPopup("##talk_more");

    bool gone = false;
    if (ImGui::BeginPopup("##talk_more")) {
        talks::Conversation& c = all[selectedTalk_];
        if (ImGui::IsWindowAppearing()) talkName_ = c.name;
        field("##Name", talkName_, "name", scaled(200.0f));
        if (ImGui::IsItemDeactivatedAfterEdit() && !talkName_.empty() && talkName_ != c.name) {
            talks::rename(project_, c.name, unique(talkName_));
            changed = true;
        }
        ImGui::Separator();
        if (ImGui::Selectable("Open a text file...")) talkImport_ = true;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Replaces every part with a conversation written in a text\n"
                              "file (docs/conversations.md, \"As a text file\").");
        if (ImGui::Selectable("Save as a text file")) {
            std::string file = c.name;
            for (char& ch : file)
                if (!std::isalnum((unsigned char)ch) && ch != '-' && ch != '_') ch = '_';
            const fs::path to = fs::path(project_.dir) / "talks" / (file + ".txt");
            std::error_code ec;
            fs::create_directories(to.parent_path(), ec);
            std::ofstream out(to, std::ios::binary);
            out << talks::toText(c);
            statusMessage_ = out ? "Saved talks/" + file + ".txt" : "Cannot write " + to.string();
        }
        if (ImGui::Selectable("Duplicate")) {
            talks::Conversation copy = c;
            copy.name = unique(copy.name);
            all.push_back(std::move(copy));
            selectedTalk_ = (int)all.size() - 1;
            changed = gone = true;
        }
        ImGui::Separator();
        ImGui::PushStyleColor(ImGuiCol_Text, sem.danger);
        if (!gone && ImGui::Selectable("Delete conversation")) {
            all.erase(all.begin() + selectedTalk_);
            selectedTalk_ = 0;
            changed = gone = true;
        }
        ImGui::PopStyleColor();
        ImGui::EndPopup();
    }
    if (gone) {
        talkPart_ = 0;
        talkTry_ = {};
        commitChange();
        ImGui::End();
        return;
    }
    talks::Conversation& c = all[selectedTalk_];
    if (talkImport_) {
        talkImport_ = false;
        const std::string file = platform::pickFile(
            "Open a conversation", {{"Text file (*.txt)", {"*.txt"}}, {"All files (*.*)", {"*.*"}}});
        if (!file.empty()) {
            std::ifstream in(file, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            const std::string err = talks::fromText(text.str(), c);
            statusMessage_ = err.empty() ? "Opened " + fs::path(file).filename().string()
                                         : fs::path(file).filename().string() + ", " + err;
            changed |= err.empty();
            talkPart_ = 0;
            talkTry_ = {};
        }
    }

    // Who starts it. Nobody is the usual reason a conversation "does not work".
    const std::vector<ToolRef> starts = conversationStartedBy(c.name);
    if (starts.empty()) {
        ui::StatusLine(1, "Nobody starts this yet: select a character, then Properties > "
                          "Gameplay > Conversation.");
    } else {
        std::string line = "Started by " + starts[0].text;
        if (starts.size() > 1) line += " +" + std::to_string(starts.size() - 1);
        ImGui::TextDisabled("%s", line.c_str());
    }
    static const char* const kViews[] = {"Write", "Map"};
    int view = talkMap_ ? 1 : 0;
    if (ui::Segmented("##talk_view", kViews, 2, &view)) talkMap_ = view == 1;
    ImGui::Spacing();

    const std::vector<talks::Problem> problems = talks::check(project_, c);
    const ImVec2 body = ImGui::GetContentRegionAvail();
    const float leftW = std::max(scaled(170.0f), body.x * 0.18f);
    const float rightW = std::max(scaled(280.0f), body.x * 0.32f);

    if (talkMap_) {
        if (talkMapOf_ != selectedTalk_) talkMapOf_ = selectedTalk_, talkMapState_ = {};
        talkPart_ = std::clamp(talkPart_, 0, std::max(0, (int)c.parts.size() - 1));
        const boxmap::Result r = boxmap::draw("Map", mapOf(c, problems), talkMapState_, talkPart_,
                                              ImVec2(body.x - rightW - em, body.y));
        if (r.clicked >= 0) talkPart_ = r.clicked;
        // Led back to the first part is fine here, unlike to a beginning that isn't one.
        if (r.box >= 0 && r.box < (int)c.parts.size() && (r.to == boxmap::kEnd || r.to >= 0)) {
            talks::Part& from = c.parts[r.box];
            const std::string to = r.to < 0 ? "" : c.parts[r.to].name;
            const int steps = (int)from.steps.size();
            if (r.row < steps) from.steps[r.row].target = to;
            else if (r.row - steps < (int)from.answers.size()) from.answers[r.row - steps].part = to;
            changed = true;
        }
        ImGui::SameLine(0.0f, em);
    } else {
        // --- the parts ----------------------------------------------------------
        ImGui::BeginChild("##talk_parts", ImVec2(leftW, body.y));
        ui::Caption("Parts");
        for (int i = 0; i < (int)c.parts.size(); ++i) {
            ImGui::PushID(i);
            bool bad = false;
            for (const talks::Problem& pr : problems) bad |= pr.part == i;
            if (ui::ListRow(c.parts[i].name.c_str(), i == 0 ? "starts here" : "", i == talkPart_,
                            ui::Glyph::Comment, bad ? ImGui::GetColorU32(sem.warn) : 0))
                talkPart_ = i;
            if (ImGui::IsItemHovered() && !c.parts[i].steps.empty())
                ImGui::SetTooltip("%s", preview(c.parts[i].steps[0].text, 80).c_str());
            ImGui::PopID();
        }
        if (ui::GhostButton("+ Part")) {
            std::string name = "part";
            for (int n = 2; c.partIndex(name) >= 0; ++n) name = "part " + std::to_string(n);
            c.parts.push_back({name, {}, {}});
            talkPart_ = (int)c.parts.size() - 1;
            changed = true;
        }
        ImGui::EndChild();
        ImGui::SameLine(0.0f, em);
        if (c.parts.empty()) c.parts.push_back({"start", {}, {}});
        talkPart_ = std::clamp(talkPart_, 0, (int)c.parts.size() - 1);

        // --- the selected part, written out -------------------------------------
        ImGui::BeginChild("##talk_part", ImVec2(body.x - leftW - rightW - em * 2.0f, body.y));
        {
            talks::Part& part = c.parts[talkPart_];
            const float w = ImGui::GetContentRegionAvail().x;
            if (talkRenameOf_ != part.name && !ImGui::IsAnyItemActive()) {
                talkRenameOf_ = part.name;
                talkPartName_ = part.name;
            }
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("Part");
            ImGui::SameLine();
            field("##Part name", talkPartName_, "name", scaled(160.0f));
            if (ImGui::IsItemDeactivatedAfterEdit()) {
                if (!talkPartName_.empty() && c.partIndex(talkPartName_) < 0) {
                    for (talks::Part& p : c.parts) {
                        for (talks::Step& s : p.steps)
                            if (s.kind == talks::Step::GoTo && s.target == part.name)
                                s.target = talkPartName_;
                        for (talks::Answer& a : p.answers)
                            if (a.part == part.name) a.part = talkPartName_;
                    }
                    part.name = talkPartName_;
                    changed = true;
                }
                talkRenameOf_.clear();
            }
            int partAction = 0;
            ImGui::SameLine();
            if (ui::MoreButton("Part actions", ImGui::GetFrameHeight())) ImGui::OpenPopup("##part_more");
            if (ImGui::BeginPopup("##part_more")) {
                if (ImGui::Selectable("Move up")) partAction = 1;
                if (ImGui::Selectable("Move down")) partAction = 2;
                if (c.parts.size() > 1 && ImGui::Selectable("Delete part")) partAction = 3;
                ImGui::EndPopup();
            }

            // One row's "..." menu; returns 1 up, 2 down, 3 delete.
            auto rowMenu = [&](talks::Cond& cond) {
                int action = 0;
                if (ui::MoreButton("Row actions", ImGui::GetFrameHeight())) ImGui::OpenPopup("##row_more");
                if (ImGui::BeginPopup("##row_more")) {
                    if (cond.what.empty()) {
                        ImGui::SeparatorText("Only if");
                        if (talkValueCombo("##Only if this value", cond.what, scaled(170.0f))) changed = true;
                    } else if (ImGui::Selectable("Always, no condition")) {
                        cond = {};
                        changed = true;
                    }
                    ImGui::Separator();
                    if (ImGui::Selectable("Move up")) action = 1;
                    if (ImGui::Selectable("Move down")) action = 2;
                    if (ImGui::Selectable("Delete")) action = 3;
                    ImGui::EndPopup();
                }
                return action;
            };
            auto complain = [&](int step) {
                for (const talks::Problem& pr : problems)
                    if (pr.part == talkPart_ && pr.step == step) ui::StatusLine(1, pr.text.c_str());
            };
            complain(-1);
            ImGui::Spacing();

            const float more = ImGui::GetFrameHeight();
            const float gap = ImGui::GetStyle().ItemSpacing.x;
            int stepAction = 0, stepAt = -1;
            for (int i = 0; i < (int)part.steps.size(); ++i) {
                talks::Step& s = part.steps[i];
                ImGui::PushID(i);
                if (!s.cond.what.empty() && talkCondRow(s.cond)) changed = true;
                const float right = ImGui::GetCursorPosX() + w - more;
                switch (s.kind) {
                    case talks::Step::Say: {
                        field("##Who", s.who, "nobody (narration)", scaled(150.0f));
                        changed |= ImGui::IsItemDeactivatedAfterEdit();
                        if (ImGui::IsItemHovered())
                            ImGui::SetTooltip("The name shown. \"You\" = the player speaks. The name of\n"
                                              "another object in the scene moves that one's mouth.");
                        ImGui::SameLine();
                        ImGui::SetNextItemWidth(scaled(110.0f));
                        if (ImGui::BeginCombo("##Mood", talks::moodName(s.mood), ImGuiComboFlags_None)) {
                            for (int m = 0; m < talks::kMoodCount; ++m)
                                if (ImGui::Selectable(talks::moodName(m), m == s.mood)) {
                                    s.mood = m;
                                    changed = true;
                                }
                            ImGui::EndCombo();
                        }
                        ImGui::SameLine();
                        ImGui::SetNextItemWidth(scaled(150.0f));
                        changed |= talkSoundCombo("##Recording", s.target, "no recording", true);
                        if (ImGui::IsItemHovered())
                            ImGui::SetTooltip("A recording of these words, heard while they are on screen.\n"
                                              "Import it on the Project panel's Audio page.");
                        break;
                    }
                    case talks::Step::SetValue:
                    case talks::Step::AddValue: {
                        ImGui::AlignTextToFramePadding();
                        const bool set = s.kind == talks::Step::SetValue;
                        if (ui::ChipButton(set ? "set" : "add to")) {
                            s.kind = set ? talks::Step::AddValue : talks::Step::SetValue;
                            changed = true;
                        }
                        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Click to switch between set and add");
                        ImGui::SameLine();
                        changed |= talkValueCombo("##Value", s.target, scaled(160.0f));
                        ImGui::SameLine();
                        ImGui::SetNextItemWidth(scaled(80.0f));
                        ImGui::DragFloat("##amount", &s.value, 0.1f, 0.0f, 0.0f, "%g");
                        changed |= ImGui::IsItemDeactivatedAfterEdit();
                        break;
                    }
                    case talks::Step::SendEvent:
                        ImGui::AlignTextToFramePadding();
                        ImGui::TextUnformatted("send event");
                        ImGui::SameLine();
                        field("##Event", s.target, "event name", scaled(180.0f));
                        changed |= ImGui::IsItemDeactivatedAfterEdit();
                        if (ImGui::IsItemHovered())
                            ImGui::SetTooltip("An On Event node with this name starts anything else:\n"
                                              "a cutscene, a camera, an animation, a door.");
                        break;
                    case talks::Step::PlaySound:
                        ImGui::AlignTextToFramePadding();
                        ImGui::TextUnformatted("play sound");
                        ImGui::SameLine();
                        ImGui::SetNextItemWidth(scaled(220.0f));
                        changed |= talkSoundCombo("##Sound", s.target, "<pick>", false);
                        break;
                    case talks::Step::GoTo:
                        ImGui::AlignTextToFramePadding();
                        ImGui::TextUnformatted("go to");
                        ImGui::SameLine();
                        changed |= talkPartCombo("##Go to part", c, s.target, scaled(180.0f));
                        break;
                }
                ImGui::SameLine();
                ImGui::SetCursorPosX(right);
                if (const int a = rowMenu(s.cond)) stepAction = a, stepAt = i;
                if (s.kind == talks::Step::Say) {
                    words("##Words", s.text, w);
                    changed |= ImGui::IsItemDeactivatedAfterEdit();
                }
                complain(i);
                ImGui::Spacing();
                ImGui::PopID();
            }
            if (stepAt >= 0) changed |= moveOrErase(part.steps, stepAt, stepAction);

            auto addStep = [&](int kind) {
                talks::Step s;
                s.kind = kind;
                if (kind == talks::Step::Say)  // the last one who spoke here goes on
                    for (const talks::Part& p : c.parts)
                        for (const talks::Step& o : p.steps)
                            if (o.kind == talks::Step::Say && !o.who.empty()) s.who = o.who;
                part.steps.push_back(std::move(s));
                changed = true;
            };
            static const std::pair<const char*, int> kAdd[] = {
                {"+ Words", talks::Step::Say},         {"+ Remember", talks::Step::SetValue},
                {"+ Send event", talks::Step::SendEvent}, {"+ Sound", talks::Step::PlaySound},
                {"+ Go to part", talks::Step::GoTo}};
            for (size_t k = 0; k < std::size(kAdd); ++k) {
                ui::ChipFlow(ui::ChipButtonWidth(kAdd[k].first), k == 0);
                if (ui::ChipButton(kAdd[k].first)) addStep(kAdd[k].second);
            }

            ImGui::Spacing();
            ui::Caption("The player answers");
            int answerAction = 0, answerAt = -1;
            for (int i = 0; i < (int)part.answers.size(); ++i) {
                talks::Answer& a = part.answers[i];
                ImGui::PushID(1000 + i);
                if (!a.cond.what.empty() && talkCondRow(a.cond)) changed = true;
                const float right = ImGui::GetCursorPosX() + w - more;
                const float partW = scaled(190.0f);
                const float arrow = ImGui::CalcTextSize("->").x;
                field("##Answer", a.text, "what the player says", w - partW - more - arrow - gap * 3.0f);
                changed |= ImGui::IsItemDeactivatedAfterEdit();
                ImGui::SameLine();
                ImGui::TextDisabled("->");
                ImGui::SameLine();
                changed |= talkPartCombo("##Leads to", c, a.part, partW);
                ImGui::SameLine();
                ImGui::SetCursorPosX(right);
                if (const int act = rowMenu(a.cond)) answerAction = act, answerAt = i;
                complain((int)part.steps.size() + i);
                ImGui::PopID();
            }
            if (part.answers.empty()) {
                const bool jumps = !part.steps.empty() && part.steps.back().kind == talks::Step::GoTo &&
                                   part.steps.back().cond.what.empty();
                if (!jumps) ImGui::TextDisabled("No answers: the conversation ends here.");
            }
            if (answerAt >= 0) changed |= moveOrErase(part.answers, answerAt, answerAction);
            if (ui::ChipButton("+ Answer")) {
                part.answers.push_back({});
                changed = true;
            }
            if (part.answers.size() > 6)
                ui::StatusLine(1, "The game shows six answers at most.");

            if (partAction) {
                changed |= moveOrErase(c.parts, talkPart_, partAction);
                if (partAction == 1 && talkPart_ > 0) --talkPart_;
                if (partAction == 2 && talkPart_ + 1 < (int)c.parts.size()) ++talkPart_;
                talkRenameOf_.clear();
            }
        }
        ImGui::EndChild();
        ImGui::SameLine(0.0f, em);

    }

    // --- try it, and how it looks -------------------------------------------
    ImGui::BeginChild("##talk_try", ImVec2(0, body.y));
    {
        const float w = ImGui::GetContentRegionAvail().x;
        drawTalkPreview(c, w);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("The game breaks the lines for its own font and shows three at a\n"
                              "time; longer words go on after a press.");
        if (!talkTry_.active) {
            if (ui::PrimaryButton("Try it")) {
                // Fresh from the project the first time, then remembering, the
                // way talking to somebody twice does.
                // A saved value wins over a fact of the same name, as in the game.
                for (const SaveValue& v : project_.saveValues)
                    talkTry_.values.emplace(v.name, v.value);
                for (const facts::Fact& f : project_.facts)
                    if (!f.isComputed() && !f.isPosition()) talkTry_.values.emplace(f.name, f.value);
                talkTry_.log.clear();
                talkTry_.start(project_, c);
            }
        } else {
            if (talkTry_.answers.empty()) {
                if (ui::PrimaryButton("Next")) talkTry_.go(project_, c);
            } else {
                const int at = talkTry_.part;
                const std::vector<int> offered = talkTry_.answers;
                for (int i = 0; i < (int)offered.size(); ++i) {
                    if (at < 0 || at >= (int)c.parts.size() ||
                        offered[i] >= (int)c.parts[at].answers.size())
                        continue;
                    ImGui::PushID(i);
                    if (ui::SecondaryButton(
                            (c.parts[at].answers[offered[i]].text + "##try").c_str(), w)) {
                        talkTry_.choose(project_, c, i);
                        ImGui::PopID();
                        break;
                    }
                    ImGui::PopID();
                }
            }
            if (ui::GhostButton("Stop")) talkTry_.active = false;
        }
        if (!talkTry_.voice.empty()) {
            if (!clipPlayer_) clipPlayer_ = std::make_unique<audiopreview::ClipPlayer>();
            clipPlayer_->play((fs::path(project_.dir) / talkTry_.voice).string(), talkTry_.voice);
            talkTry_.voice.clear();
        }
        ImGui::SameLine();
        if (ui::GhostButton("Forget everything", 0.0f, !talkTry_.values.empty())) talkTry_ = {};
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("Trying remembers between tries, like the game. This starts over.");
        const size_t from = talkTry_.log.size() > 4 ? talkTry_.log.size() - 4 : 0;
        for (size_t i = from; i < talkTry_.log.size(); ++i)
            ImGui::TextDisabled("%s", talkTry_.log[i].c_str());

        ImGui::Spacing();
        ui::Caption("Look");
        const ui::InspectorRows rows(scaled(110.0f), scaled(190.0f));
        if (ui::BeginCombo("Font", c.font.empty() ? "Default" : c.font.c_str())) {
            for (const GameFont& f : project_.fonts)
                if (ImGui::Selectable(f.name.c_str(), f.name == c.font)) {
                    c.font = f.name;
                    changed = true;
                }
            ImGui::EndCombo();
        }
        ui::SliderInt("Text size", &c.textSize, 10, 48);
        changed |= ImGui::IsItemDeactivatedAfterEdit();
        ui::SliderFloat("Letters a second", &c.textSpeed, 0.0f, 120.0f, "%.0f");
        changed |= ImGui::IsItemDeactivatedAfterEdit();
        ui::RowHelp("How fast the words appear. 0 = all at once.");
        ui::ColorHex("Box colour", c.boxColor);
        changed |= ImGui::IsItemDeactivatedAfterEdit();
        ui::SliderFloat("Box opacity", &c.boxOpacity, 0.0f, 1.0f, "%.2f");
        changed |= ImGui::IsItemDeactivatedAfterEdit();
        ui::ColorHex("Name colour", c.nameColor);
        changed |= ImGui::IsItemDeactivatedAfterEdit();
        changed |= ui::Switch("Player stands still", &c.holdPlayer);
        changed |= ui::Switch("Character turns to the player", &c.facePlayer);
    }
    ImGui::EndChild();

    if (changed) commitChange();
    ImGui::End();
}
