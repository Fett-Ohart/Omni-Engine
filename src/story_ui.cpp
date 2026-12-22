// -------------------------------------------------------------------------
// The Story Map (Tools > Story Map, docs/story-map.md): conversations and
// quests that a game keeps as files of its own (story.hpp), drawn as boxes with
// lines between them (boxmap.hpp). The list on the left, the map in the middle,
// and what is written in the picked box on the right.
//
// These files are not part of the project: they are written as soon as a change
// is complete, so a running game that watches them shows it at once, and they
// have an undo of their own. What the game could not read isn't written; it is
// kept here as a draft, with the reason, until it is right.
// -------------------------------------------------------------------------
#include "app.hpp"
#include "app_internal.hpp"

#include <algorithm>
#include <cfloat>
#include <filesystem>
#include <map>
#include <memory>
#include <type_traits>

#include "boxmap.hpp"
#include "platform.hpp"
#include "story.hpp"
#include "theme.hpp"
#include "toolkit.hpp"

#include <imgui.h>

namespace fs = std::filesystem;

struct StoryWindow {
    std::string project;  // whose story this is
    story::Book book;
    bool isQuest = false;
    std::string id;   // the picked conversation or quest
    int box = -1;     // the picked part or stage, -1 = how it begins
    std::map<std::string, story::Talk> talkDrafts;    // not written yet
    std::map<std::string, story::Quest> questDrafts;
    std::string news;  // the last thing worth saying
    bool newsBad = false;
    boxmap::State map;
    double looked = 0.0;
    std::string name, renameOf;  // the part being renamed; new things' names
    std::vector<std::string> conditions, effects, speakers;

    void read() {
        book.open(book.folder());
        lists();
    }
    void lists() {
        conditions = story::conditionsIn(book);
        effects = story::effectsIn(book);
        speakers = story::speakersIn(book);
    }
    void pick(bool quest, const std::string& what) {
        isQuest = quest, id = what, box = -1, renameOf.clear();
        map = {};
    }
};

namespace {

int resizeString(ImGuiInputTextCallbackData* d) {
    if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        auto* s = static_cast<std::string*>(d->UserData);
        s->resize((size_t)d->BufTextLen);
        d->Buf = s->data();
    }
    return 0;
}

bool field(const char* id, std::string& s, const char* hint, float width) {
    ImGui::SetNextItemWidth(width);
    ImGui::InputTextWithHint(id, hint, s.data(), s.capacity() + 1,
                             ImGuiInputTextFlags_CallbackResize, resizeString, &s);
    return ImGui::IsItemDeactivatedAfterEdit();
}

bool words(const char* id, std::string& s, float width) {
    const float wrap = std::max(40.0f, width - ImGui::GetStyle().FramePadding.x * 2.0f);
    const float h = ImGui::CalcTextSize((s + " ").c_str(), nullptr, false, wrap).y;
    ImGui::PushItemFlag(ImGuiItemFlags_AllowDuplicateId, true);  // as in conversations_ui.cpp
    ImGui::InputTextMultiline(id, s.data(), s.capacity() + 1,
                              ImVec2(width, std::max(h, ImGui::GetTextLineHeight() * 2.0f) +
                                                ImGui::GetStyle().FramePadding.y * 2.0f + 2.0f),
                              ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_WordWrap |
                                  ImGuiInputTextFlags_CtrlEnterForNewLine,
                              resizeString, &s);
    ImGui::PopItemFlag();
    return ImGui::IsItemDeactivatedAfterEdit();
}

// A field with everything of its kind that the story has already used, to start
// from: the editor doesn't know the game's rules, but its files do.
bool field(const char* id, std::string& s, const char* hint, float width,
           const std::vector<std::string>& used) {
    const float arrow = ImGui::GetFrameHeight();
    bool changed = field(id, s, hint, width - arrow);
    ImGui::SameLine(0.0f, 0.0f);
    ImGui::SetNextItemWidth(arrow);
    if (ImGui::BeginCombo((std::string(id) + " used").c_str(), "",
                          ImGuiComboFlags_NoPreview | ImGuiComboFlags_HeightLarge)) {
        ImGui::TextDisabled("Used in the story already");
        for (const std::string& u : used)
            if (ImGui::Selectable(u.c_str(), u == s)) s = u, changed = true;
        ImGui::EndCombo();
    }
    return changed;
}

template <typename T>
bool moveOrErase(std::vector<T>& v, int i, int action) {
    if (action == 1 && i > 0) return std::swap(v[i], v[i - 1]), true;
    if (action == 2 && i + 1 < (int)v.size()) return std::swap(v[i], v[i + 1]), true;
    if (action == 3) return v.erase(v.begin() + i), true;
    return false;
}

// A row's "..." menu: 1 up, 2 down, 3 delete. `when` given: its condition too.
int rowMenu(std::string* when, bool* once, bool& changed, std::string& start) {
    int action = 0;
    if (ui::MoreButton("Row actions", ImGui::GetFrameHeight())) ImGui::OpenPopup("##row_more");
    if (!ImGui::BeginPopup("##row_more")) return 0;
    if (when && when->empty() && ImGui::BeginMenu("Only if")) {
        ImGui::SetNextItemWidth(ImGui::GetFontSize() * 16.0f);
        ImGui::InputTextWithHint("##Only if this", "has(food.apple, 3)", start.data(), start.capacity() + 1,
                                 ImGuiInputTextFlags_CallbackResize, resizeString, &start);
        ImGui::SameLine();
        if (ImGui::Button("Set") && !start.empty()) {
            *when = start, start.clear(), changed = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndMenu();
    }
    if (when && !when->empty() && ImGui::Selectable("Always, no condition")) when->clear(), changed = true;
    if (once && ImGui::MenuItem("Only once", nullptr, *once)) *once = !*once, changed = true;
    if (when) ImGui::Separator();
    if (ImGui::Selectable("Move up")) action = 1;
    if (ImGui::Selectable("Move down")) action = 2;
    if (ImGui::Selectable("Delete")) action = 3;
    ImGui::EndPopup();
    return action;
}

bool conditionRow(const char* what, std::string& when, float width, const StoryWindow& w) {
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%s", what);
    ImGui::SameLine();
    const float used = ImGui::CalcTextSize(what).x + ImGui::GetStyle().ItemSpacing.x;
    return field("##Condition", when, "always", width - used, w.conditions);
}

struct Target {
    std::string name, shown;
};

// Where something leads. `make`: the name a new box gets, set when one is wanted.
bool leadsTo(const char* id, std::string& to, const std::vector<Target>& all, float width, std::string* make) {
    bool changed = false;
    const Target* now = nullptr;
    for (const Target& t : all)
        if (t.name == to) now = &t;
    ImGui::SetNextItemWidth(width);
    if (!now) ImGui::PushStyleColor(ImGuiCol_Text, theme::semantics().danger);
    const bool open = ImGui::BeginCombo(id, now ? now->shown.c_str() : to.empty() ? "<pick>" : to.c_str());
    if (!now) ImGui::PopStyleColor();
    if (!open) return false;
    for (const Target& t : all)
        if (ImGui::Selectable((t.shown + "##" + t.name).c_str(), &t == now)) to = t.name, changed = true;
    ImGui::Separator();
    if (make && ImGui::Selectable("+ a new one")) {
        to = *make = "+";
        changed = true;
    }
    ImGui::EndCombo();
    return changed;
}

std::string freeName(const std::string& base, const auto& taken) {
    std::string name = base;
    for (int n = 2; taken(name); ++n) name = base + "_" + std::to_string(n);
    return name;
}

std::string shortened(const std::string& s, size_t n) {
    if (s.size() <= n) return s;
    std::string out = s.substr(0, n);
    while (!out.empty() && ((unsigned char)out.back() & 0xC0) == 0x80) out.pop_back();
    if (!out.empty() && ((unsigned char)out.back() & 0x80)) out.pop_back();
    return out + "...";
}

// ---------------------------------------------------------------------------
// The map
// ---------------------------------------------------------------------------

constexpr size_t kShown = 5;  // of what is said in a part, the first few

std::vector<boxmap::Box> boxesOf(const story::Talk& t, const std::vector<story::Problem>& problems) {
    using story::Line;
    auto where = [&](const std::string& to) {
        if (to.empty() || to == "end") return boxmap::kEnd;
        const int p = t.find(to);
        return p < 0 ? boxmap::kLost : p + 1;
    };
    std::vector<boxmap::Box> out(1);
    out[0].label = t.id + " begins";
    out[0].tone = 1;
    for (const story::Start& s : t.starts)
        if (s.note.empty()) out[0].rows.push_back({s.when.empty() ? "otherwise" : "if " + s.when, where(s.part), 0, !s.when.empty()});
    if (out[0].rows.size() == 1 && !out[0].rows[0].sometimes) out[0].rows[0].text = "always";
    if (out[0].rows.empty() && !t.parts.empty()) out[0].rows.push_back({"always", 1, 1});
    for (const story::Part& p : t.parts) {
        boxmap::Box b;
        b.label = p.name;
        size_t shown = 0, all = 0;
        for (const Line& l : p.lines) {
            if (l.kind == Line::Note) continue;
            if (++all > kShown) continue;
            ++shown;
            b.rows.push_back({l.kind == Line::Do ? l.text : l.who + ": " + l.text, boxmap::kNowhere,
                              l.kind == Line::Do ? 2 : l.when.empty() ? 0 : 1});
        }
        if (all > shown) b.rows.push_back({"and " + std::to_string(all - shown) + " more", boxmap::kNowhere, 1});
        for (const Line& a : p.answers)
            if (a.kind == Line::Answer) b.rows.push_back({a.text, where(a.to), 3, !a.when.empty() || a.once});
        if (!p.asks()) b.rows.push_back({where(p.to) == boxmap::kEnd ? "the end" : "goes on", where(p.to), 1});
        out.push_back(std::move(b));
    }
    for (const story::Problem& p : problems) (p.stops ? out[p.box + 1].bad : out[p.box + 1].hint) = true;
    return out;
}

// What the row of a box says it leads to, to be changed; as boxesOf() lists them.
std::string* leadOf(story::Talk& t, int box, int row) {
    using story::Line;
    if (box == 0) {
        for (story::Start& s : t.starts)
            if (s.note.empty() && row-- == 0) return &s.part;
        return nullptr;
    }
    story::Part& p = t.parts[box - 1];
    size_t all = 0;
    for (const Line& l : p.lines) all += l.kind != Line::Note;
    row -= (int)(all > kShown ? kShown + 1 : all);
    for (Line& a : p.answers)
        if (a.kind == Line::Answer && row-- == 0) return &a.to;
    return row == 0 && !p.asks() ? &p.to : nullptr;
}

std::vector<boxmap::Box> boxesOf(const story::Quest& q, const std::vector<story::Problem>& problems) {
    const int n = (int)q.stages.size();
    auto where = [&](const std::string& to) {
        if (to == "done") return n + 1;
        if (to == "failed") return n + 2;
        const int s = q.find(to);
        return s < 0 ? boxmap::kLost : s + 1;
    };
    std::vector<boxmap::Box> out(1);
    out[0].label = q.name.empty() ? q.id : q.name;
    out[0].tone = 1;
    out[0].rows.push_back({q.start.empty() ? "begins when somebody says so" : "begins by itself", n ? 1 : boxmap::kLost, 1});
    for (const story::Stage& s : q.stages) {
        boxmap::Box b;
        b.label = s.id;
        if (!s.words.empty()) b.rows.push_back({s.words, boxmap::kNowhere, 0});
        for (const story::Goal& g : s.goals) b.rows.push_back({g.words.empty() ? g.have : g.words, boxmap::kNowhere, 1});
        for (const std::string& t : s.then) b.rows.push_back({t, boxmap::kNowhere, 2});
        if (!s.goals.empty()) b.rows.push_back({s.goals.size() > 1 ? "when all of it is done" : "when it is done", where(s.to), 3});
        for (const story::Way& w : s.ways) b.rows.push_back({"if " + w.when, where(w.to), 3, true});
        out.push_back(std::move(b));
    }
    out.push_back({"done", "", {}, 2});
    out.push_back({"failed", "", {}, 3});
    for (const story::Problem& p : problems) (p.stops ? out[p.box + 1].bad : out[p.box + 1].hint) = true;
    return out;
}

std::string* leadOf(story::Quest& q, int box, int row) {
    if (box < 1 || box > (int)q.stages.size()) return nullptr;
    story::Stage& s = q.stages[box - 1];
    row -= (int)(!s.words.empty() + s.goals.size() + s.then.size());
    if (!s.goals.empty() && row-- == 0) return &s.to;
    return row >= 0 && row < (int)s.ways.size() ? &s.ways[row].to : nullptr;
}

// ---------------------------------------------------------------------------
// The picked box, written out
// ---------------------------------------------------------------------------

// Things done, one a line.
bool effects(std::vector<std::string>& all, float width, const StoryWindow& w) {
    bool changed = false;
    std::string none;
    for (int i = 0; i < (int)all.size(); ++i) {
        ImGui::PushID(i);
        changed |= field("##Do", all[i], "give food.apple 1", width - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.x, w.effects);
        ImGui::SameLine();
        const int act = rowMenu(nullptr, nullptr, changed, none);
        ImGui::PopID();
        if (act) {
            changed |= moveOrErase(all, i, act);
            break;
        }
    }
    return changed;
}

bool talkPanel(StoryWindow& w, story::Talk& t, const std::vector<story::Problem>& problems) {
    using story::Line;
    static std::string start;  // a condition being typed in a row's menu
    bool changed = false;
    const float width = ImGui::GetContentRegionAvail().x, more = ImGui::GetFrameHeight();
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    std::vector<Target> parts;
    for (const story::Part& p : t.parts) parts.push_back({p.name, p.name});
    std::string make;
    auto complain = [&](int box) {
        for (const story::Problem& p : problems)
            if (p.box == box) ui::StatusLine(p.stops ? 2 : 1, p.text.c_str());
    };
    // A new part for a line that asked for one ("+"), right behind this one.
    auto made = [&](std::string& to, int behind) {
        if (make.empty()) return;
        make.clear();
        to = freeName("part", [&](const std::string& n) { return t.find(n) >= 0; });
        story::Part p;
        p.name = to;
        p.lines.push_back({Line::Say, "", false, w.speakers.empty() ? t.id : t.id, "...", ""});
        t.parts.insert(t.parts.begin() + std::clamp(behind, 0, (int)t.parts.size()), std::move(p));
    };

    if (w.box < 0) {
        ui::Heading(t.id.c_str(), "How it begins: the first line that fits is taken.");
        complain(-1);
        int act = 0, at = -1, shown = 0;
        for (int i = 0; i < (int)t.starts.size(); ++i) {
            story::Start& s = t.starts[i];
            if (!s.note.empty()) continue;
            ImGui::PushID(i);
            changed |= conditionRow("if", s.when, width, w);
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("begins with");
            ImGui::SameLine();
            if (leadsTo("##Begins with", s.part, parts, ImGui::GetContentRegionAvail().x - more - gap, &make)) changed = true;
            if (!make.empty()) made(s.part, (int)t.parts.size());
            ImGui::SameLine();
            if (const int a = rowMenu(nullptr, nullptr, changed, start)) act = a, at = i;
            ImGui::Spacing();
            ImGui::PopID();
            ++shown;
        }
        if (at >= 0) changed |= moveOrErase(t.starts, at, act);
        if (!shown && !t.parts.empty()) ImGui::TextDisabled("Always with \"%s\".", t.parts[0].name.c_str());
        if (ui::ChipButton("+ Beginning")) {
            // In front: what is asked last is what is left.
            const auto first = std::find_if(t.starts.begin(), t.starts.end(), [](const story::Start& s) { return s.note.empty(); });
            if (first == t.starts.end()) t.starts.push_back({t.parts[0].name, "", ""});
            else t.starts.insert(first, {t.parts[0].name, w.conditions.empty() ? "" : w.conditions[0], ""});
            changed = true;
        }
        return changed;
    }

    story::Part& p = t.parts[w.box];
    if (w.renameOf != p.name && !ImGui::IsAnyItemActive()) w.renameOf = w.name = p.name;
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Part");
    ImGui::SameLine();
    if (field("##Part name", w.name, "name", width * 0.6f)) {
        const std::string name = story::goodName(w.name) ? w.name : story::nameFrom(w.name);
        if (!name.empty() && name != "end" && t.find(name) < 0) {
            for (story::Start& s : t.starts)
                if (s.part == p.name) s.part = name;
            for (story::Part& o : t.parts) {
                if (o.to == p.name) o.to = name;
                for (Line& a : o.answers)
                    if (a.to == p.name) a.to = name;
            }
            p.name = name;
            changed = true;
        }
        w.renameOf.clear();
    }
    bool gone = false;
    ImGui::SameLine();
    if (ui::MoreButton("Part actions", more)) ImGui::OpenPopup("##part_more");
    if (ImGui::BeginPopup("##part_more")) {
        if (t.parts.size() > 1 && ImGui::Selectable("Delete part")) gone = true;
        ImGui::EndPopup();
    }
    if (gone) {  // whoever led here ends instead
        for (story::Part& o : t.parts) {
            if (o.to == p.name) o.to = "end";
            for (Line& a : o.answers)
                if (a.to == p.name) a.to = "end";
        }
        std::erase_if(t.starts, [&](const story::Start& s) { return s.note.empty() && s.part == p.name; });
        t.parts.erase(t.parts.begin() + w.box);
        w.box = -1;
        return true;
    }
    complain(w.box);
    ImGui::Spacing();

    parts.insert(parts.begin(), {"end", "the end"});
    int act = 0, at = -1;
    for (int i = 0; i < (int)p.lines.size(); ++i) {
        Line& l = p.lines[i];
        ImGui::PushID(i);
        if (!l.when.empty()) changed |= conditionRow("only if", l.when, width, w);
        if (l.kind == Line::Say) {
            changed |= field("##Who", l.who, "who", width - more - gap, w.speakers);
        } else if (l.kind == Line::Do) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("do");
            ImGui::SameLine();
            changed |= field("##Do", l.text, "give food.apple 1", ImGui::GetContentRegionAvail().x - more - gap, w.effects);
        } else {
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("%s", shortened(l.text, 60).c_str());
        }
        ImGui::SameLine(width - more);
        if (const int a = rowMenu(l.kind == Line::Note ? nullptr : &l.when, nullptr, changed, start)) act = a, at = i;
        if (l.kind == Line::Say) changed |= words("##Words", l.text, width);
        ImGui::Spacing();
        ImGui::PopID();
    }
    if (at >= 0) changed |= moveOrErase(p.lines, at, act);
    if (ui::ChipButton("+ Words")) {
        std::string who = t.id;
        for (const Line& l : p.lines)
            if (l.kind == Line::Say) who = l.who;
        p.lines.push_back({Line::Say, "", false, who, "...", ""});
        changed = true;
    }
    ui::ChipFlow(ui::ChipButtonWidth("+ Something happens"), false);
    if (ui::ChipButton("+ Something happens")) {
        p.lines.push_back({Line::Do, "", false, "", "", ""});
        changed = true;
    }

    ImGui::Spacing();
    ui::Caption("The player answers");
    act = 0, at = -1;
    const int here = w.box;
    std::string asked;  // an answer that asked for a new part
    int askedBy = -1;
    for (int i = 0; i < (int)p.answers.size(); ++i) {
        Line& a = p.answers[i];
        if (a.kind == Line::Note) continue;
        ImGui::PushID(1000 + i);
        if (!a.when.empty()) changed |= conditionRow("only if", a.when, width, w);
        changed |= field("##Answer", a.text, "what the player says", width - more - gap);
        ImGui::SameLine();
        if (const int x = rowMenu(&a.when, &a.once, changed, start)) act = x, at = i;
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled(a.once ? "once, leads to" : "leads to");
        ImGui::SameLine();
        if (leadsTo("##Leads to", a.to, parts, ImGui::GetContentRegionAvail().x, &make)) changed = true;
        if (!make.empty()) askedBy = i;
        ImGui::Spacing();
        ImGui::PopID();
    }
    if (at >= 0) changed |= moveOrErase(p.answers, at, act);
    if (ui::ChipButton("+ Answer")) {
        p.answers.push_back({Line::Answer, "", false, "", "...", p.asks() ? "end" : p.to});
        changed = true;
    }
    if (!p.asks()) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("without one, goes on to");
        ImGui::SameLine();
        if (leadsTo("##Goes on to", p.to, parts, ImGui::GetContentRegionAvail().x, &make)) changed = true;
    }
    if (!make.empty()) {  // last: it moves the parts about
        std::string to;
        made(to, here + 1);
        story::Part& self = t.parts[here];
        (askedBy >= 0 ? self.answers[askedBy].to : self.to) = to;
        w.box = here + 1;
    }
    return changed;
}

bool questPanel(StoryWindow& w, story::Quest& q, const std::vector<story::Problem>& problems) {
    bool changed = false;
    static std::string none;
    const float width = ImGui::GetContentRegionAvail().x, more = ImGui::GetFrameHeight();
    const float gap = ImGui::GetStyle().ItemSpacing.x;
    auto complain = [&](int box) {
        for (const story::Problem& p : problems)
            if (p.box == box) ui::StatusLine(p.stops ? 2 : 1, p.text.c_str());
    };
    auto newStage = [&](int behind) {
        story::Stage s;
        s.id = freeName("step", [&](const std::string& n) { return q.find(n) >= 0; });
        s.words = "...";
        s.goals.push_back({"goal", w.conditions.empty() ? "" : w.conditions[0], "...", 1});
        s.to = "done";
        q.stages.insert(q.stages.begin() + std::clamp(behind, 0, (int)q.stages.size()), s);
        return s.id;
    };

    if (w.box < 0 || w.box >= (int)q.stages.size()) {
        ui::Heading(q.name.empty() ? q.id.c_str() : q.name.c_str(), ("Rules call it " + q.id + ".").c_str());
        complain(-1);
        ImGui::TextDisabled("Its name in the journal");
        changed |= field("##Quest name", q.name, "A pie for two", width);
        ImGui::Spacing();
        ImGui::TextDisabled("Begins by itself when");
        changed |= field("##Begins", q.start, "never: somebody has to say so", width, w.conditions);
        ImGui::Spacing();
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("Somebody begins it with \"quest %s start\" where something happens in a conversation.", q.id.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if (ui::ChipButton("+ Step")) {
            newStage((int)q.stages.size());
            w.box = (int)q.stages.size() - 1;
            changed = true;
        }
        return changed;
    }

    story::Stage& s = q.stages[w.box];
    std::string make;
    std::vector<Target> all;
    for (const story::Stage& o : q.stages)
        if (o.id != s.id) all.push_back({o.id, o.id + (o.words.empty() ? "" : "   " + shortened(o.words, 40))});
    all.push_back({"done", "done"});
    all.push_back({"failed", "failed"});

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Step %s", s.id.c_str());
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("This name stays: saved games know the step by it.");
    ImGui::SameLine(width - more);
    bool gone = false;
    if (ui::MoreButton("Step actions", more)) ImGui::OpenPopup("##step_more");
    if (ImGui::BeginPopup("##step_more")) {
        if (q.stages.size() > 1 && ImGui::Selectable("Delete step")) gone = true;
        if (w.box > 0 && ImGui::Selectable("Begin with this one")) {
            std::rotate(q.stages.begin(), q.stages.begin() + w.box, q.stages.begin() + w.box + 1);
            w.box = 0;
            changed = true;
        }
        ImGui::EndPopup();
    }
    if (changed) return true;
    if (gone) {  // whoever led here leads on to where this one did
        const std::string id = s.id, on = s.to.empty() || s.to == s.id ? "done" : s.to;
        for (story::Stage& o : q.stages) {
            if (o.to == id) o.to = on == o.id ? "done" : on;
            for (story::Way& way : o.ways)
                if (way.to == id) way.to = on == o.id ? "done" : on;
        }
        q.stages.erase(q.stages.begin() + w.box);
        w.box = -1;
        return true;
    }
    complain(w.box);
    ImGui::TextDisabled("The journal says");
    changed |= words("##Journal", s.words, width);
    ImGui::Spacing();

    ui::Caption("To be done, in any order");
    int act = 0, at = -1, askedBy = -2;
    for (int i = 0; i < (int)s.goals.size(); ++i) {
        story::Goal& g = s.goals[i];
        ImGui::PushID(i);
        changed |= field("##Goal words", g.words, "Apples: {have} of {need}", width - more - gap);
        ImGui::SameLine();
        if (const int a = rowMenu(nullptr, nullptr, changed, none)) act = a, at = i;
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("counts");
        ImGui::SameLine();
        const float need = ImGui::GetFontSize() * 4.5f, of = ImGui::CalcTextSize("up to").x;
        changed |= field("##Counts", g.have, "count(food.apple)", ImGui::GetContentRegionAvail().x - need - of - gap * 2.0f, w.conditions);
        ImGui::SameLine();
        ImGui::TextDisabled("up to");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(need);
        ImGui::InputDouble("##Need", &g.need, 0.0, 0.0, "%g");
        changed |= ImGui::IsItemDeactivatedAfterEdit();
        ImGui::Spacing();
        ImGui::PopID();
    }
    if (at >= 0) changed |= moveOrErase(s.goals, at, act);
    if (ui::ChipButton("+ Goal")) {
        const std::string id = freeName("goal", [&](const std::string& n) {
            return n == "now" || std::any_of(s.goals.begin(), s.goals.end(), [&](const story::Goal& g) { return g.id == n; });
        });
        if (s.to.empty()) s.to = "done";
        s.goals.push_back({id, w.conditions.empty() ? "" : w.conditions[0], "...", 1});
        changed = true;
    }
    if (!s.goals.empty()) {
        ImGui::Spacing();
        ui::Caption("When it is done");
        ImGui::PushID("then");
        changed |= effects(s.then, width, w);
        if (ui::ChipButton("+ Something happens")) s.then.push_back(""), changed = true;
        ImGui::PopID();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("leads to");
        ImGui::SameLine();
        if (leadsTo("##Leads to", s.to, all, ImGui::GetContentRegionAvail().x, &make)) changed = true;
        if (!make.empty()) askedBy = -1;
    }

    ImGui::Spacing();
    ui::Caption("Another way out");
    act = 0, at = -1;
    for (int i = 0; i < (int)s.ways.size(); ++i) {
        story::Way& way = s.ways[i];
        ImGui::PushID(2000 + i);
        changed |= conditionRow("if", way.when, width - more - gap, w);
        ImGui::SameLine();
        if (const int a = rowMenu(nullptr, nullptr, changed, none)) act = a, at = i;
        changed |= effects(way.then, width, w);
        if (ui::ChipButton("+ Something happens")) way.then.push_back(""), changed = true;
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled("leads to");
        ImGui::SameLine();
        if (leadsTo("##Way to", way.to, all, ImGui::GetContentRegionAvail().x, &make)) changed = true;
        if (!make.empty() && askedBy == -2) askedBy = i;
        ImGui::Spacing();
        ImGui::PopID();
    }
    if (at >= 0) changed |= moveOrErase(s.ways, at, act);
    if (ui::ChipButton("+ Way out")) {
        s.ways.push_back({w.conditions.empty() ? "" : w.conditions[0], "done", {}});
        changed = true;
    }
    if (askedBy > -2) {  // last: it moves the steps about
        const int here = w.box;
        const std::string id = newStage(here + 1);
        story::Stage& self = q.stages[here];
        (askedBy >= 0 ? self.ways[askedBy].to : self.to) = id;
        w.box = here + 1;
        changed = true;
    }
    return changed;
}

}  // namespace

void App::drawStoryWindow() {
    if (!showStory_ || !hasProject_) return;
    ImGui::SetNextWindowSize(ImVec2(scaled(1280), scaled(780)), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("Story Map", &showStory_)) {
        ImGui::End();
        return;
    }
    if (!story_) story_ = std::make_shared<StoryWindow>();
    StoryWindow& w = *story_;
    if (w.project != project_.dir) {
        w = {};
        w.project = project_.dir;
        if (const std::string at = story::Book::folderOf(project_.dir); !at.empty()) {
            w.book.open(at);
            w.lists();
        }
    }
    auto pickFolder = [&] {
        const std::string at = platform::pickFolder("Where is the game's story?");
        if (at.empty()) return;
        const std::string dir = w.project;
        w = {};
        w.project = dir;
        if (!story::Book::setFolder(dir, at)) w.news = "Can't write story.txt in the project's folder.", w.newsBad = true;
        w.book.open(at);
        w.lists();
    };
    if (w.book.folder().empty()) {
        if (ui::EmptyState(ui::Glyph::Nodes, "No story yet",
                           "For a game that keeps its conversations and quests as files of its own: "
                           "pick the folder that has them, or shall have them.",
                           "Pick a folder..."))
            pickFolder();
        ImGui::End();
        return;
    }
    story::Book& book = w.book;

    // Somebody else changed a file: another tool, or a text editor.
    if (const double now = ImGui::GetTime(); now - w.looked > 1.0 && !ImGui::IsAnyItemActive()) {
        w.looked = now;
        if (book.changedOutside()) {
            w.read();
            w.news = "Read again: something else changed the files.", w.newsBad = false;
        }
    }
    if (w.id.empty()) {
        if (!book.talks.empty()) w.pick(false, book.talks[0].id);
        else if (!book.quests.empty()) w.pick(true, book.quests[0].id);
    }

    // --- top line -------------------------------------------------------------
    const bool draft = w.isQuest ? w.questDrafts.count(w.id) > 0 : w.talkDrafts.count(w.id) > 0;
    if (ui::GhostButton("Undo", 0.0f, draft || book.canUndo())) {
        if (draft) {
            w.talkDrafts.erase(w.isQuest ? "" : w.id), w.questDrafts.erase(w.isQuest ? w.id : "");
            w.news = "Back to how it was written last.", w.newsBad = false;
        } else {
            w.news = book.undo();
            w.newsBad = !w.news.empty();
            if (!w.newsBad) w.news = "Undone.";
            w.lists();
        }
        w.box = -1;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Takes back the last change made in this window.");
    ImGui::SameLine();
    if (ui::GhostButton("Show all of it")) w.map.fit = w.map.all = true;
    ImGui::SameLine();
    if (ui::GhostButton("Folder...")) pickFolder();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s", book.folder().c_str());
    if (!w.news.empty()) {
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::PushStyleColor(ImGuiCol_Text, w.newsBad ? theme::semantics().warn : theme::semantics().textDim);
        ImGui::TextUnformatted(w.news.c_str());
        ImGui::PopStyleColor();
    }

    const float em = ImGui::GetFontSize();
    const ImVec2 body = ImGui::GetContentRegionAvail();
    const float leftW = std::max(scaled(180.0f), body.x * 0.15f), rightW = std::max(scaled(320.0f), body.x * 0.29f);

    // --- everything there is --------------------------------------------------
    ImGui::BeginChild("##story_list", ImVec2(leftW, body.y));
    ui::Caption("Conversations", std::to_string(book.talks.size()).c_str());
    const ImU32 warn = ImGui::GetColorU32(theme::semantics().warn);
    for (const story::Talk& t : book.talks) {
        const bool open = w.talkDrafts.count(t.id) > 0;
        ImGui::PushID("talk");
        if (ui::ListRow(t.id.c_str(), open ? "not written" : std::to_string(t.parts.size()).c_str(), !w.isQuest && w.id == t.id,
                        ui::Glyph::Comment, open ? warn : 0))
            w.pick(false, t.id);
        ImGui::PopID();
    }
    if (ui::GhostButton("+ Conversation")) w.name.clear(), ImGui::OpenPopup("##new_talk");
    ImGui::Spacing();
    ui::Caption("Quests", std::to_string(book.quests.size()).c_str());
    for (const story::Quest& q : book.quests) {
        const bool open = w.questDrafts.count(q.id) > 0;
        ImGui::PushID("quest");
        if (ui::ListRow(((q.name.empty() ? q.id : q.name) + "##" + q.id).c_str(), open ? "not written" : std::to_string(q.stages.size()).c_str(),
                        w.isQuest && w.id == q.id, ui::Glyph::Flag, open ? warn : 0))
            w.pick(true, q.id);
        ImGui::PopID();
    }
    if (ui::GhostButton("+ Quest")) w.name.clear(), ImGui::OpenPopup("##new_quest");
    if (!book.broken.empty()) {
        ImGui::Spacing();
        ui::Caption("Can't be read");
        for (const auto& [file, why] : book.broken) {
            ui::StatusLine(2, file.c_str());
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("%s", why.c_str());
            ImGui::PopTextWrapPos();
        }
    }
    auto wrote = [&](const std::string& err, const char* good) {
        w.news = err.empty() ? good : err;
        w.newsBad = !err.empty();
        w.lists();
    };
    if (ImGui::BeginPopup("##new_talk")) {
        ImGui::TextUnformatted("Who is it with?");
        field("##New name", w.name, "mara", scaled(200.0f));
        ImGui::SameLine();
        const std::string id = story::nameFrom(w.name);
        const bool taken = std::any_of(book.talks.begin(), book.talks.end(), [&](const story::Talk& t) { return t.id == id; });
        if (ui::PrimaryButton("Make it", 0.0f, !id.empty() && !taken)) {
            story::Talk t;
            t.id = id;
            t.starts.push_back({"hello", "", ""});
            t.parts.push_back({"hello", {}, {{story::Line::Say, "", false, id, "Hello there.", ""}},
                               {{story::Line::Answer, "", false, "", "Goodbye.", "end"}}, "end"});
            wrote(book.save(t), "A new conversation.");
            w.pick(false, id);
            ImGui::CloseCurrentPopup();
        }
        if (taken) ImGui::TextDisabled("There is one already.");
        ImGui::EndPopup();
    }
    if (ImGui::BeginPopup("##new_quest")) {
        ImGui::TextUnformatted("What is it called in the journal?");
        field("##New name", w.name, "A pie for two", scaled(260.0f));
        ImGui::SameLine();
        const std::string id = story::nameFrom(w.name);
        const bool taken = std::any_of(book.quests.begin(), book.quests.end(), [&](const story::Quest& q) { return q.id == id; });
        if (ui::PrimaryButton("Make it", 0.0f, !id.empty() && !taken)) {
            story::Quest q;
            q.id = id, q.name = w.name;
            q.stages.push_back({"begin", "...", {{"goal", id + ".found", "...", 1}}, {}, "done", {}, ""});
            wrote(book.save(q, nullptr), "A new quest.");
            w.pick(true, id);
            ImGui::CloseCurrentPopup();
        }
        if (taken) ImGui::TextDisabled("There is one already.");
        ImGui::EndPopup();
    }
    ImGui::EndChild();
    ImGui::SameLine(0.0f, em * 0.5f);

    // --- the picked one: its map, and its picked box ---------------------------
    auto show = [&](const auto& written, auto& drafts, auto panel, const char* kind) {
        auto one = drafts.count(written.id) ? drafts.at(written.id) : written;
        const auto before = one;
        std::vector<story::Problem> problems = story::check(one);
        const std::vector<boxmap::Box> boxes = boxesOf(one, problems);
        const int most = (int)(boxes.size()) - (w.isQuest ? 3 : 1);
        w.box = std::clamp(w.box, -1, most - 1);
        const boxmap::Result r = boxmap::draw("Map", boxes, w.map, w.box + 1,
                                              ImVec2(body.x - leftW - rightW - em, body.y));
        if (r.clicked >= 0 && r.clicked <= most) w.box = r.clicked - 1, w.renameOf.clear();
        if (r.box >= 0 && r.to != 0)  // the beginning is no part
            if (std::string* to = leadOf(one, r.box, r.row)) {
                if (r.to == boxmap::kEnd) {
                    if (!w.isQuest && r.box > 0) *to = "end";
                } else if (r.to < (int)boxes.size()) {
                    *to = boxes[r.to].label;
                }
            }
        ImGui::SameLine(0.0f, em * 0.5f);
        ImGui::BeginChild("Box", ImVec2(0, body.y));
        bool changed = !(one == before);
        ImGui::PushID(kind);
        ImGui::PushID(written.id.c_str());
        ImGui::PushID(w.box);
        if (!changed) changed = panel(w, one, problems);
        ImGui::PopID(), ImGui::PopID(), ImGui::PopID();
        ImGui::Spacing();
        ImGui::Spacing();
        if (w.box < 0) {
            if (ui::GhostButton(w.isQuest ? "Delete this quest" : "Delete this conversation")) {
                const std::string id = written.id;  // `written` goes with it
                drafts.erase(id);
                wrote(book.remove(written), "Deleted. Undo brings it back.");
                w.pick(false, "");
                ImGui::EndChild();
                return;
            }
        }
        ImGui::EndChild();
        if (!changed) return;
        const std::string id = one.id;
        std::string err;
        if constexpr (std::is_same_v<std::decay_t<decltype(one)>, story::Quest>) {
            const story::Quest old = written;
            err = book.save(one, &old);
        } else {
            err = book.save(one);
        }
        if (err.empty()) drafts.erase(id), wrote("", "Written.");
        else drafts.insert_or_assign(id, one), wrote("Not written yet: " + err, "");
    };
    const auto talk = std::find_if(book.talks.begin(), book.talks.end(), [&](const auto& t) { return t.id == w.id; });
    const auto quest = std::find_if(book.quests.begin(), book.quests.end(), [&](const auto& q) { return q.id == w.id; });
    if (!w.isQuest && talk != book.talks.end()) show(*talk, w.talkDrafts, talkPanel, "talk");
    else if (w.isQuest && quest != book.quests.end()) show(*quest, w.questDrafts, questPanel, "quest");
    else w.id.clear();
    ImGui::End();
}
