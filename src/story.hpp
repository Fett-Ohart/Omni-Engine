// -------------------------------------------------------------------------
// Story files (Tools > Story Map, docs/story-map.md): the conversations and
// quests of a game that keeps them as files of its own, next to the project or
// anywhere else, instead of inside the .tyra file.
//
//   story.txt           in the project's folder; its first line says where the
//                       story is (".." = the folder above). No such file = the
//                       project has no story and nothing here does anything.
//   <story>/talk/*.talk conversations, written like a play
//   <story>/quests.json quests, as stages with goals
//   <story>/text/en.json the words of the quests, under "quest"
//
// Plain data, reading and writing; the window is story_ui.cpp. Whoever writes
// the files by hand must not lose anything here: a .talk keeps its comments,
// and in the .json files only what changed is replaced.
// -------------------------------------------------------------------------
#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "json.hpp"

namespace story {

// One line of a part: words, something done, an answer - or a comment.
struct Line {
    enum Kind { Say = 0, Do = 1, Answer = 2, Note = 3 };
    int kind = Say;
    std::string when;   // "" = always; the game's own words ("has(food.apple, 3)")
    bool once = false;  // Answer: only the first time
    std::string who;    // Say
    std::string text;   // Say and Answer: the words. Do: what. Note: with its //
    std::string to;     // Answer: a part, or "end"
    bool operator==(const Line&) const = default;
};

struct Part {
    std::string name;
    std::vector<std::string> notes;  // comments that stand above it
    std::vector<Line> lines;    // in order, before the answers
    std::vector<Line> answers;  // and their comments
    std::string to = "end";     // where it goes on without answers
    bool operator==(const Part&) const = default;
    bool asks() const;  // has at least one answer
};

struct Start {
    std::string part, when;  // the first whose `when` holds is taken
    std::string note;        // not empty: a comment, and nothing else is set
    bool operator==(const Start&) const = default;
};

struct Talk {
    std::string id;  // the file's name without .talk
    std::vector<Start> starts;
    std::vector<Part> parts;
    int find(const std::string& part) const;
    bool operator==(const Talk&) const = default;
};

// "" or "line N: what is wrong". What it can't read it says, and never drops.
std::string readTalk(const std::string& file, Talk& out);
std::string writeTalk(const Talk& t);

struct Goal {
    std::string id, have, words;
    double need = 1;
    bool operator==(const Goal&) const = default;
};
struct Way {
    std::string when, to;
    std::vector<std::string> then;
    bool operator==(const Way&) const = default;
};
struct Stage {
    std::string id;     // stays: saved games know the stage by it
    std::string words;  // what the journal says meanwhile
    std::vector<Goal> goals;
    std::vector<std::string> then;
    std::string to;  // a stage, "done" or "failed"
    std::vector<Way> ways;
    std::string more;  // members the editor doesn't know, as they were
    bool operator==(const Stage&) const = default;
};
struct Quest {
    std::string id, name;
    std::string start;  // begins by itself when this holds; "" = only when told
    std::vector<Stage> stages;
    std::string more;
    int find(const std::string& stage) const;
    bool operator==(const Quest&) const = default;
};

std::string writeQuest(const Quest& q);  // the value, indented for quests.json

// A part, a stage or a goal needs a name of letters, digits and _.
bool goodName(const std::string& s);
// `s` made into one: "The old mill" -> "the_old_mill".
std::string nameFrom(const std::string& s);

struct Problem {
    int box = -1;       // the part or stage, -1 = the conversation or quest itself
    bool stops = true;  // the game could not read it like this
    std::string text;
};
std::vector<Problem> check(const Talk& t);
std::vector<Problem> check(const Quest& q);

// Replaces, adds or removes one member of a JSON text and leaves every other
// letter of it alone, comments too. `path` names the members from the outside
// in; what is missing on the way is added.
bool setIn(std::string& text, const std::vector<std::string>& path, const std::string& value);
bool removeIn(std::string& text, const std::vector<std::string>& path);
// JSON with // and /* */ comments blanked out, letter for letter.
std::string withoutComments(const std::string& text);

// The story folder, read.
class Book {
public:
    std::vector<Talk> talks;
    std::vector<Quest> quests;
    std::vector<std::pair<std::string, std::string>> broken;  // a file and why

    // Where the project's story is, from its story.txt; "" = it has none.
    static std::string folderOf(const std::string& projectDir);
    static bool setFolder(const std::string& projectDir, const std::string& folder);

    void open(const std::string& folder);
    const std::string& folder() const { return folder_; }
    // True when somebody else changed a file since.
    bool changedOutside() const;

    // Writes one conversation or quest. "" or why not; then nothing was
    // written. `old` is it as it was, for the words no longer needed.
    std::string save(const Talk& t);
    std::string save(const Quest& q, const Quest* old);
    std::string remove(const Talk& t);
    std::string remove(const Quest& q);

    bool canUndo() const { return !undo_.empty(); }
    std::string undo();  // the last thing written; "" or why not

private:
    struct Before {
        std::string file, was, is;
        bool existed = true, exists = true;
    };
    std::string folder_;
    std::map<std::string, std::string> files_;  // as last read or written
    std::vector<std::vector<Before>> undo_;

    std::string put(const std::vector<std::pair<std::string, std::string>>& files,
                    const std::string& gone = {});
};

// Everything written so far of one kind, each once: what a new line may be
// started from. The editor knows no rules or effects itself; the files do.
std::vector<std::string> conditionsIn(const Book& b);
std::vector<std::string> effectsIn(const Book& b);
std::vector<std::string> speakersIn(const Book& b);

}  // namespace story
