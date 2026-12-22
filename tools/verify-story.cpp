// Checks src/story.cpp without the editor: conversations come back letter for
// letter, and a changed quest changes nothing else in its files.
//   g++ -std=c++20 -Isrc tools/verify-story.cpp src/story.cpp src/json.cpp -o /tmp/verify-story
//   /tmp/verify-story [a story folder to read as well; it is not changed]
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "story.hpp"

namespace fs = std::filesystem;
static int wrong = 0;
#define EXPECT(x) ((x) ? 0 : (std::printf("line %d: %s\n", __LINE__, #x), ++wrong))

static std::string read(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}
static void write(const fs::path& p, const std::string& s) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << s;
}

static const char* kTalk = R"~(// The miller. A comment stays.
start again if miller.met
start hello

== hello ==
do fact miller.met = 1
miller: Flour? Mind the sacks.
// so does this one
[if has(tool.axe)] miller: And mind that axe.
- [once] Who built this? -> old
- [if count(coin) >= 3] Three coins for a bag. -> sold
- Goodbye. -> end

== old ==
miller: My grandmother.
-> hello

// What a bag costs.
== sold ==
do take coin 3
do quest bread start
-> end

== again ==
miller: Back already?
-> hello
)~";
static const char* kQuests = R"~(// Quests.
{
  "well": { "stages": [ { "id": "look", "goals": [ { "id": "seen", "have": "well.seen" } ] } ] }, // by hand
  "bread": {
    "stages": [
      { "id": "find", "goals": [ { "id": "flour", "have": "has(flour)" } ], "sound": "bell" },
      { "id": "bake", "goals": [ { "id": "fire", "have": "lit", "need": 2 } ], "then": ["give bread 1"] }
    ]
  }
}
)~";
static const char* kWords = R"~(// Words {with braces} "and quotes"
{
  "item": { "bread": "Bread" },
  "quest": {
    "well": { "name": "The well", "look": { "now": "Look." } },
    "bread": {
      "name": "Bread",
      "find": {
        "now": "Find flour.",
        "flour": "Flour"
      },
      "bake": {
        "now": "Bake.",
        "fire": "Fires: {have} of {need}"
      }
    }
  },
  "place": { "mill": "The mill" }
}
)~";

int main(int argc, char** argv) {
    using namespace story;
    const fs::path dir = fs::temp_directory_path() / "verify-story";
    fs::remove_all(dir);
    write(dir / "talk/miller.talk", kTalk), write(dir / "quests.json", kQuests), write(dir / "text/en.json", kWords);
    write(dir / "project/story.txt", "..\n");
    EXPECT(fs::equivalent(Book::folderOf((dir / "project").string()), dir));
    Book b;
    b.open(dir.string());
    EXPECT(b.broken.empty() && b.talks.size() == 1 && b.quests.size() == 2);
    EXPECT(writeTalk(b.talks[0]) == kTalk);
    EXPECT(check(b.talks[0]).empty());

    // A conversation changed, saved, and undone.
    Talk t = b.talks[0];
    t.parts[1].lines[0].text = "My grandmother,\nand hers.";
    t.parts[1].answers.push_back({Line::Answer, "", false, "", "Oh -> really?", "again"});
    EXPECT(b.save(t).empty());
    EXPECT(read(dir / "talk/miller.talk").find("miller: My grandmother, and hers.\n- Oh - really? -> again\n\n// What a bag") != std::string::npos);
    EXPECT(b.undo().empty() && read(dir / "talk/miller.talk") == kTalk && !b.canUndo());

    // What the game couldn't read isn't written.
    t.parts[1].answers[0].to = "nowhere";
    EXPECT(!b.save(t).empty() && read(dir / "talk/miller.talk") == kTalk);

    // Only words: quests.json stays as it was.
    Quest was = b.quests[1], q = was;
    q.stages[0].words = "Find some \"good\" flour.";
    EXPECT(b.save(q, &was).empty() && read(dir / "quests.json") == kQuests);
    std::string expect = kWords;
    expect.replace(expect.find("Find flour."), 11, "Find some \\\"good\\\" flour.");
    EXPECT(read(dir / "text/en.json") == expect);

    // A step more, a goal less: the quest beside it and the comments stay.
    was = q;
    q.stages.insert(q.stages.begin() + 1, Stage{"carry", "Carry it home.", {{"home", "near(home)", "Home", 1}}, {}, "bake", {{"rain", "failed", {}}}, ""});
    q.stages[0].to = "carry";
    q.stages[2].goals[0] = {"oven", "oven.hot", "The oven", 1};
    EXPECT(b.save(q, &was).empty());
    Book c;
    c.open(dir.string());
    EXPECT(c.broken.empty() && c.quests.size() == 2 && c.quests[1] == q);
    const std::string list = read(dir / "quests.json"), words = read(dir / "text/en.json");
    EXPECT(list.find("] } ] }, // by hand") != std::string::npos && list.find("\"sound\": \"bell\"") != std::string::npos);
    EXPECT(words.find("\"fire\"") == std::string::npos && words.find("\"item\": { \"bread\": \"Bread\" }") != std::string::npos);

    // A new quest, a new conversation, and both gone again.
    Quest n;
    n.id = "cat", n.name = "The cat";
    n.stages.push_back({"look", "Where is it?", {{"cat", "cat.found", "The cat", 1}}, {}, "done", {}, ""});
    EXPECT(b.save(n, nullptr).empty());
    c.open(dir.string());
    EXPECT(c.quests.size() == 3 && c.quests[2] == n);
    EXPECT(b.remove(n).empty() && read(dir / "quests.json") == list && read(dir / "text/en.json") == words);
    Talk one;
    one.id = "cat", one.starts = {{"hello", "", ""}};
    one.parts.push_back({"hello", {}, {{Line::Say, "", false, "cat", "Miaow.", ""}}, {}, "end"});
    EXPECT(b.save(one).empty() && fs::exists(dir / "talk/cat.talk"));
    EXPECT(b.undo().empty() && !fs::exists(dir / "talk/cat.talk"));

    // Changed by something else meanwhile: not written over.
    EXPECT(!b.changedOutside());
    write(dir / "talk/miller.talk", std::string(kTalk) + "// new\n");
    EXPECT(b.changedOutside() && !b.save(b.talks[0]).empty());

    if (argc > 1) {
        Book real;
        real.open(argv[1]);
        for (const auto& [file, why] : real.broken) std::printf("%s: %s\n", file.c_str(), why.c_str()), ++wrong;
        for (const Talk& r : real.talks) {
            if (writeTalk(r) != read(fs::path(argv[1]) / "talk" / (r.id + ".talk")))
                std::printf("%s.talk would be written a little differently\n", r.id.c_str());
            for (const Problem& p : check(r)) std::printf("%s: %s\n", r.id.c_str(), p.text.c_str());
        }
        for (const Quest& r : real.quests)
            for (const Problem& p : check(r)) std::printf("%s: %s\n", r.id.c_str(), p.text.c_str());
        std::printf("%zu conversations, %zu quests\n", real.talks.size(), real.quests.size());
    }
    fs::remove_all(dir);
    std::printf("wrong %d\n", wrong);
    return wrong ? 1 : 0;
}
