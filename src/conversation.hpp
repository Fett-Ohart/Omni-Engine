// -------------------------------------------------------------------------
// Conversations (Tools > Conversations, docs/conversations.md): what a
// character says, what the player may answer, and what the game remembers of
// it. Project-wide data (Project::conversations) compiled into the game, so it
// runs the same on PS2, Xbox and PC.
//
// Plain data plus the pieces both the window and codegen need: the text-file
// form (import / export), the checks, and the text clean-up.
// -------------------------------------------------------------------------
#pragma once

#include <map>
#include <string>
#include <vector>

#include "facts.hpp"

struct Project;

namespace talks {

// "Only if <what> <cmp> <value>". `what` names a saved value or a stored
// (non-computed, non-position) World Fact; "" = always.
struct Cond {
    std::string what;
    facts::Cmp cmp = facts::Cmp::AtLeast;
    float value = 1.0f;
    bool operator==(const Cond&) const = default;
};

// One thing that happens, in order.
struct Step {
    enum Kind {
        Say = 0,        // `who` says `text` with `mood`
        SetValue = 1,   // `target` (saved value / fact) = `value`
        AddValue = 2,   // `target` += `value`
        SendEvent = 3,  // the flow-graph event `target`
        PlaySound = 4,  // the project sound `target` ("res/sfx/x.wav")
        GoTo = 5,       // on to the part `target` ("" = the conversation ends)
        KindCount
    };
    int kind = Say;
    Cond cond;           // the step is skipped while this is false
    std::string who;     // Say: "" = narration, "You" = the player
    std::string text;    // Say
    int mood = 0;        // Say: the Emote list (0 neutral .. 4 sad)
    std::string target;  // Say: a recording of it (a project sound), "" = none;
                         // every other kind: what it is about
    float value = 1.0f;  // SetValue / AddValue
    bool operator==(const Step&) const = default;
};

struct Answer {
    std::string text;
    Cond cond;         // the answer is not offered while this is false
    std::string part;  // "" = the conversation ends
    bool operator==(const Answer&) const = default;
};

// Steps top to bottom, then the answers. No answers = the conversation ends.
struct Part {
    std::string name;
    std::vector<Step> steps;
    std::vector<Answer> answers;
    bool operator==(const Part&) const = default;
};

struct Conversation {
    std::string name = "conversation";
    std::vector<Part> parts;  // it starts at the first

    std::string font;         // Project::fonts entry ("" = the default)
    int textSize = 20;        // pixels on a 448-line picture; scales with it
    float textSpeed = 45.0f;  // letters per second, 0 = all at once
    bool holdPlayer = true;   // the player stands still meanwhile
    bool facePlayer = true;   // the character turns to the player
    float boxColor[3] = {0.06f, 0.08f, 0.11f};
    float boxOpacity = 0.86f;
    float nameColor[3] = {0.05f, 0.45f, 0.45f};  // plate behind the name
    bool operator==(const Conversation&) const = default;

    int partIndex(const std::string& part) const;
};

const char* moodName(int mood);  // "neutral" .. "sad"
constexpr int kMoodCount = 5;

// True when `who` is the player speaking ("You", "Player"): nobody's face moves.
bool isPlayerName(const std::string& who);

// What the game can draw: printable ASCII. Typographic quotes, dashes and
// ellipses become their plain forms, accented Latin letters lose the accent;
// anything else is dropped and reported through `lost`.
std::string plainText(const std::string& utf8, bool* lost = nullptr);

// A {name} in a text is replaced in the game by the value of that saved value,
// fact or saved text. Same precedence as Cond::what: saved values first.
enum class RefKind { None, SaveValue, Fact, SaveText };
struct Ref {
    RefKind kind = RefKind::None;
    int index = -1;  // into Project::saveValues / facts / saveTexts
};
Ref resolveValue(const Project& p, const std::string& name);    // no texts
Ref resolveInText(const Project& p, const std::string& name);

// The text-file form (docs/conversations.md, "As a text file").
std::string toText(const Conversation& c);
// Replaces the parts of `out`. Returns "" or "line N: what is wrong".
std::string fromText(const std::string& text, Conversation& out);

// Mistakes a person would want to hear about, in plain words. `part` / `step`
// say where (-1 = the conversation itself; step >= steps.size() = an answer).
struct Problem {
    int part = -1, step = -1;
    std::string text;
};
std::vector<Problem> check(const Project& p, const Conversation& c);

// Renames a conversation everywhere it is named: itself, objects, prefabs and
// flow nodes.
void rename(Project& p, const std::string& from, const std::string& to);
// The {name} references inside a text.
std::string renameInText(std::string text, const std::string& from, const std::string& to);

// Plays a conversation in the editor ("Try it"), step for step like the game's
// player (src/conversation_codegen.inc - change one, change both). Works on
// its own copy of the values, so trying never edits the project.
struct Player {
    std::map<std::string, float> values;  // saved values and facts by name
    bool active = false;
    std::string who, text;  // on screen now
    int mood = 0;
    std::string voice;         // the recording to play, taken by whoever plays it
    std::vector<int> answers;  // offered answers, as indices into the part's
    int part = 0, next = 0;    // where it is: the part and its next step
    std::vector<std::string> log;  // what happened off screen, oldest first

    void start(const Project& p, const Conversation& c);  // keeps `values`
    void go(const Project& p, const Conversation& c);     // the player presses on
    void choose(const Project& p, const Conversation& c, int offered);

private:
    void advance(const Project& p, const Conversation& c);
    bool holds(const Cond& c) const;
    std::string expand(const Project& p, const std::string& text) const;
};

// The starting point of a new conversation: a greeting and two answers.
Conversation starter(const std::string& name);

}  // namespace talks
