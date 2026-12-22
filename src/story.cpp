#include "story.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace story {

namespace {

std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

bool begins(const std::string& s, const char* with) { return s.rfind(with, 0) == 0; }

// On one line, whatever was pasted.
std::string flat(std::string s) {
    for (char& c : s)
        if (c == '\n' || c == '\r' || c == '\t') c = ' ';
    return trim(s);
}

bool slurp(const fs::path& file, std::string& out) {
    std::ifstream in(file, std::ios::binary);
    if (!in) return false;
    std::stringstream s;
    s << in.rdbuf();
    out = s.str();
    return true;
}

// Beside it first and then in its place: a game reading along never sees half.
bool spill(const fs::path& file, const std::string& text) {
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    const fs::path part = file.string() + ".part";
    {
        std::ofstream out(part, std::ios::binary);
        out << text;
        if (!out.flush()) return false;
    }
    fs::rename(part, file, ec);
    if (ec) fs::remove(part, ec);
    return !ec;
}

std::string quoted(const std::string& s) { return "\"" + json::escape(s) + "\""; }

std::string number(double v) {
    char b[32];
    std::snprintf(b, sizeof(b), "%g", v);
    return b;
}

}  // namespace

bool goodName(const std::string& s) {
    if (s.empty() || s.size() > 60) return false;
    for (const unsigned char c : s)
        if (!std::isalnum(c) && c != '_') return false;
    return true;
}

std::string nameFrom(const std::string& s) {
    std::string out;
    for (const unsigned char c : s) {
        if (std::isalnum(c) && c < 128) out += (char)std::tolower(c);
        else if (!out.empty() && out.back() != '_') out += '_';
        if (out.size() >= 32) break;
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    return out;
}

// ---------------------------------------------------------------------------
// Conversations
// ---------------------------------------------------------------------------

bool Part::asks() const {
    return std::any_of(answers.begin(), answers.end(),
                       [](const Line& a) { return a.kind == Line::Answer; });
}

int Talk::find(const std::string& part) const {
    for (size_t i = 0; i < parts.size(); ++i)
        if (parts[i].name == part) return (int)i;
    return -1;
}

std::string readTalk(const std::string& file, Talk& out) {
    const std::string id = out.id;
    out = Talk{};
    out.id = id;
    std::istringstream in(file);
    std::string raw;
    int line = 0;
    bool left = false;
    // Comments wait for what comes next: after an empty line and right above a
    // part they are that part's, anywhere else they stay in the line.
    std::vector<std::string> notes;
    bool gap = false, apart = false;
    auto keep = [&] {
        for (std::string& s : notes) {
            Line n;
            n.kind = Line::Note;
            n.text = std::move(s);
            Part& p = out.parts.back();
            (p.asks() ? p.answers : p.lines).push_back(std::move(n));
        }
        notes.clear();
    };
    auto fail = [&](const std::string& w) { return "line " + std::to_string(line) + ": " + w; };
    while (std::getline(in, raw)) {
        ++line;
        if (line == 1 && begins(raw, "\xEF\xBB\xBF")) raw = raw.substr(3);
        std::string s = trim(raw);
        if (s.empty()) {
            gap = true;
            continue;
        }
        if (begins(s, "//")) {
            if (out.parts.empty()) {
                Start n;
                n.note = s;
                out.starts.push_back(std::move(n));
            } else {
                if (notes.empty()) apart = gap;
                notes.push_back(s);
            }
            gap = false;
            continue;
        }
        gap = false;
        if (!notes.empty() && !(apart && begins(s, "=="))) keep();
        if (begins(s, "==")) {
            const size_t e = s.find("==", 2);
            const std::string name =
                trim(e == std::string::npos ? s.substr(2) : s.substr(2, e - 2));
            if (!goodName(name) || name == "end")
                return fail("\"" + name + "\" is no name for a part");
            if (out.find(name) >= 0) return fail("there are two parts called " + name);
            out.parts.emplace_back();
            out.parts.back().name = name;
            out.parts.back().notes.swap(notes);
            left = false;
            continue;
        }
        if (out.parts.empty()) {
            if (!begins(s, "start ")) return fail("expected \"start ...\" or \"== a part ==\"");
            s = trim(s.substr(6));
            const size_t sp = s.find(' ');
            Start st;
            st.part = s.substr(0, sp);
            if (sp != std::string::npos) {
                const std::string rest = trim(s.substr(sp));
                if (!begins(rest, "if ")) return fail("expected \"start " + st.part + " if ...\"");
                st.when = trim(rest.substr(3));
            }
            out.starts.push_back(std::move(st));
            continue;
        }
        Part& p = out.parts.back();
        if (begins(s, "->")) {
            if (p.asks() || left) return fail("this part already says where it goes");
            p.to = trim(s.substr(2));
            left = true;
            continue;
        }
        if (left) return fail("nothing after the -> is ever reached");
        Line l;
        if (begins(s, "- ")) l.kind = Line::Answer, s = trim(s.substr(2));
        while (!s.empty() && s[0] == '[') {
            const size_t e = s.find(']');
            if (e == std::string::npos) return fail("a [ is never closed");
            const std::string mark = trim(s.substr(1, e - 1));
            s = trim(s.substr(e + 1));
            if (mark == "once" && l.kind == Line::Answer) l.once = true;
            else if (begins(mark, "if ") && l.when.empty()) l.when = trim(mark.substr(3));
            else return fail("does not know [" + mark + "] here");
        }
        if (l.kind == Line::Answer) {
            const size_t to = s.rfind("->");
            if (to == std::string::npos) return fail("an answer ends with -> and where it leads");
            l.text = trim(s.substr(0, to));
            l.to = trim(s.substr(to + 2));
            p.answers.push_back(std::move(l));
            continue;
        }
        if (p.asks()) return fail("lines come before the answers");
        if (begins(s, "do ")) {
            l.kind = Line::Do;
            l.text = trim(s.substr(3));
        } else {
            const size_t c = s.find(':');
            if (c == std::string::npos || !goodName(s.substr(0, c)))
                return fail("who says this? Write \"name: words\"");
            l.who = s.substr(0, c);
            l.text = trim(s.substr(c + 1));
        }
        p.lines.push_back(std::move(l));
    }
    if (out.parts.empty()) return fail("there is no \"== part ==\" in it");
    keep();
    return "";
}

std::string writeTalk(const Talk& t) {
    std::string out;
    auto line = [&](const Line& l) {
        if (l.kind == Line::Note) {
            out += flat(l.text) + "\n";
            return;
        }
        if (l.kind == Line::Answer) out += "- ";
        if (l.once && l.kind == Line::Answer) out += "[once] ";
        if (const std::string w = flat(l.when); !w.empty()) out += "[if " + w + "] ";
        std::string text = flat(l.text);
        if (l.kind == Line::Answer) {
            for (size_t a; (a = text.find("->")) != std::string::npos;) text.replace(a, 2, "-");
            out += text + " -> " + (l.to.empty() ? "end" : l.to) + "\n";
        } else if (l.kind == Line::Do) {
            out += "do " + text + "\n";
        } else {
            out += l.who + ": " + text + "\n";
        }
    };
    for (const Start& s : t.starts) {
        if (!s.note.empty()) out += flat(s.note);
        else out += "start " + s.part + (flat(s.when).empty() ? "" : " if " + flat(s.when));
        out += "\n";
    }
    for (const Part& p : t.parts) {
        if (!out.empty()) out += "\n";
        for (const std::string& n : p.notes) out += flat(n) + "\n";
        out += "== " + p.name + " ==\n";
        for (const Line& l : p.lines) line(l);
        for (const Line& a : p.answers) line(a);
        if (!p.asks()) out += "-> " + (p.to.empty() ? std::string("end") : p.to) + "\n";
    }
    return out;
}

std::vector<Problem> check(const Talk& t) {
    std::vector<Problem> out;
    auto say = [&](int box, bool stops, std::string text) {
        out.push_back({box, stops, std::move(text)});
    };
    auto known = [&](const std::string& to) {
        return to.empty() || to == "end" || t.find(to) >= 0;
    };
    auto rule = [&](int box, const std::string& when) {
        if (when.find_first_of("[]") != std::string::npos)
            say(box, true, "A condition can't have [ or ] in it.");
        if (std::count(when.begin(), when.end(), '(') != std::count(when.begin(), when.end(), ')'))
            say(box, true, "\"" + when + "\" opens a ( and never closes it.");
    };
    std::vector<int> todo;
    std::set<int> seen;
    bool any = false;
    for (const Start& s : t.starts) {
        if (!s.note.empty()) continue;
        any = true;
        rule(-1, s.when);
        if (const int p = t.find(s.part); p >= 0) todo.push_back(p);
        else say(-1, true, "It starts with \"" + s.part + "\", which isn't there.");
    }
    if (!any && !t.parts.empty()) todo.push_back(0);
    while (!todo.empty()) {
        const int at = todo.back();
        todo.pop_back();
        if (at < 0 || !seen.insert(at).second) continue;
        for (const Line& a : t.parts[at].answers)
            if (a.kind == Line::Answer) todo.push_back(t.find(a.to));
        if (!t.parts[at].asks()) todo.push_back(t.find(t.parts[at].to));
    }
    for (int i = 0; i < (int)t.parts.size(); ++i) {
        const Part& p = t.parts[i];
        if (!seen.count(i)) say(i, false, "Nothing leads here yet.");
        for (const Line& l : p.lines) {
            if (l.kind == Line::Note) continue;
            rule(i, l.when);
            if (trim(l.text).empty())
                say(i, true, l.kind == Line::Do ? "Something is to be done here, but not what."
                                                : "Somebody says nothing here.");
            if (l.kind == Line::Say && !goodName(l.who))
                say(i, true, "Who says \"" + l.text.substr(0, 30) +
                                 "\"? A name of letters, digits and _, without spaces.");
            if (l.kind == Line::Say && begins(trim(l.text), "["))
                say(i, true, "Words can't begin with [.");
        }
        bool sure = !p.asks();
        for (const Line& a : p.answers) {
            if (a.kind == Line::Note) continue;
            rule(i, a.when);
            if (trim(a.text).empty()) say(i, true, "An answer has no words.");
            if (begins(trim(a.text), "[")) say(i, true, "Words can't begin with [.");
            if (!known(a.to)) say(i, true, "An answer leads to \"" + a.to + "\", which isn't there.");
            sure |= a.when.empty() && !a.once;
        }
        if (!sure)
            say(i, false, "Every answer here is only sometimes offered: with none left, the talk ends.");
        if (!p.asks() && !known(p.to))
            say(i, true, "It goes on to \"" + p.to + "\", which isn't there.");
    }
    return out;
}

// ---------------------------------------------------------------------------
// Quests
// ---------------------------------------------------------------------------

int Quest::find(const std::string& stage) const {
    for (size_t i = 0; i < stages.size(); ++i)
        if (stages[i].id == stage) return (int)i;
    return -1;
}

namespace {

std::string listOf(const std::vector<std::string>& all) {
    std::string out = "[";
    for (const std::string& s : all) out += (out.size() > 1 ? ", " : "") + quoted(flat(s));
    return out + "]";
}

std::vector<std::string> texts(const json::Value* v) {
    std::vector<std::string> out;
    if (v)
        for (const json::Value& e : v->arr) out.push_back(e.stringOr(""));
    return out;
}

std::string text(const json::Value& v, const char* key) {
    const json::Value* f = v.find(key);
    return f ? f->stringOr("") : "";
}

// What isn't among `known`, as `, "key": value`.
std::string others(const json::Value& v, std::initializer_list<const char*> known) {
    std::string out;
    for (const auto& [k, m] : v.obj)
        if (std::none_of(known.begin(), known.end(), [&](const char* n) { return k == n; }))
            out += ", " + quoted(k) + ": " + json::write(m);
    return out;
}

Quest questFrom(const std::string& id, const json::Value& v, const json::Value* words) {
    Quest q;
    q.id = id;
    q.start = text(v, "start");
    q.more = others(v, {"start", "stages"});
    if (words) q.name = text(*words, "name");
    if (const json::Value* stages = v.find("stages"))
        for (const json::Value& s : stages->arr) {
            Stage t;
            t.id = text(s, "id");
            const json::Value* say = words ? words->find(t.id) : nullptr;
            if (say) t.words = text(*say, "now");
            if (const json::Value* goals = s.find("goals"))
                for (const json::Value& g : goals->arr) {
                    Goal o;
                    o.id = text(g, "id");
                    o.have = text(g, "have");
                    if (const json::Value* n = g.find("need")) o.need = n->numberOr(1);
                    if (say) o.words = text(*say, o.id.c_str());
                    t.goals.push_back(std::move(o));
                }
            t.then = texts(s.find("then"));
            t.to = text(s, "to");
            if (const json::Value* ways = s.find("ways"))
                for (const json::Value& w : ways->arr)
                    t.ways.push_back({text(w, "when"), text(w, "to"), texts(w.find("then"))});
            t.more = others(s, {"id", "goals", "then", "to", "ways"});
            q.stages.push_back(std::move(t));
        }
    // Left out, a stage leads to the one below it. Said here, so that a stage
    // put in between doesn't change where the others go.
    for (size_t i = 0; i < q.stages.size(); ++i)
        if (q.stages[i].to.empty())
            q.stages[i].to = i + 1 < q.stages.size() ? q.stages[i + 1].id : "done";
    return q;
}

}  // namespace

std::string writeQuest(const Quest& q) {
    std::string out = "{\n";
    if (!flat(q.start).empty()) out += "    \"start\": " + quoted(flat(q.start)) + ",\n";
    out += "    \"stages\": [\n";
    for (size_t i = 0; i < q.stages.size(); ++i) {
        const Stage& s = q.stages[i];
        out += "      { \"id\": " + quoted(s.id);
        if (!s.goals.empty()) {
            out += ", \"goals\": [";
            for (size_t k = 0; k < s.goals.size(); ++k) {
                const Goal& g = s.goals[k];
                out += std::string(k ? "," : "") + "\n          { \"id\": " + quoted(g.id) +
                       ", \"have\": " + quoted(flat(g.have));
                if (g.need != 1) out += ", \"need\": " + number(g.need);
                out += " }";
            }
            out += " ]";
        }
        if (!s.then.empty()) out += ",\n        \"then\": " + listOf(s.then);
        out += s.more;
        if (!s.to.empty() && s.to != (i + 1 < q.stages.size() ? q.stages[i + 1].id : "done"))
            out += ",\n        \"to\": " + quoted(s.to);
        if (!s.ways.empty()) {
            out += ",\n        \"ways\": [";
            for (size_t k = 0; k < s.ways.size(); ++k) {
                const Way& w = s.ways[k];
                out += std::string(k ? "," : "") + "\n          { \"when\": " + quoted(flat(w.when));
                if (!w.then.empty()) out += ", \"then\": " + listOf(w.then);
                out += ", \"to\": " + quoted(w.to) + " }";
            }
            out += " ]";
        }
        out += std::string(" }") + (i + 1 < q.stages.size() ? "," : "") + "\n";
    }
    return out + "    ]" + q.more + "\n  }";
}

std::vector<Problem> check(const Quest& q) {
    std::vector<Problem> out;
    auto say = [&](int box, bool stops, std::string text) {
        out.push_back({box, stops, std::move(text)});
    };
    auto known = [&](const std::string& to) {
        return to == "done" || to == "failed" || q.find(to) >= 0;
    };
    if (q.stages.empty()) say(-1, true, "A quest needs at least one step.");
    if (trim(q.name).empty()) say(-1, false, "It has no name for the journal yet.");
    std::vector<int> todo = {0};
    std::set<int> seen;
    while (!todo.empty()) {
        const int at = todo.back();
        todo.pop_back();
        if (at < 0 || at >= (int)q.stages.size() || !seen.insert(at).second) continue;
        todo.push_back(q.find(q.stages[at].to));
        for (const Way& w : q.stages[at].ways) todo.push_back(q.find(w.to));
    }
    for (int i = 0; i < (int)q.stages.size(); ++i) {
        const Stage& s = q.stages[i];
        if (!seen.count(i)) say(i, false, "Nothing leads here yet.");
        if (trim(s.words).empty()) say(i, false, "The journal has nothing to say here yet.");
        if (s.goals.empty() && s.ways.empty())
            say(i, true, "This step can never end: it needs a goal, or another way out.");
        for (const Goal& g : s.goals) {
            if (trim(g.have).empty()) say(i, true, "A goal doesn't say what counts for it.");
            if (trim(g.words).empty()) say(i, false, "A goal has no words for the journal.");
        }
        for (const std::string& t : s.then)
            if (trim(t).empty()) say(i, true, "Something is to be done here, but not what.");
        for (const Way& w : s.ways) {
            if (trim(w.when).empty()) say(i, true, "Another way out needs its \"when\".");
            if (!known(w.to)) say(i, true, "A way leads to \"" + w.to + "\", which isn't there.");
            for (const std::string& t : w.then)
                if (trim(t).empty()) say(i, true, "Something is to be done here, but not what.");
        }
        if (!s.goals.empty() && !known(s.to))
            say(i, true, "It leads to \"" + s.to + "\", which isn't there.");
    }
    return out;
}

// ---------------------------------------------------------------------------
// Changing a JSON text in place
// ---------------------------------------------------------------------------

std::string withoutComments(const std::string& text) {
    std::string out = text;
    bool in = false;
    for (size_t i = 0; i < out.size(); ++i) {
        if (in) {
            if (out[i] == '\\') ++i;
            else if (out[i] == '"') in = false;
        } else if (out[i] == '"') {
            in = true;
        } else if (out.compare(i, 2, "//") == 0) {
            for (; i < out.size() && out[i] != '\n'; ++i) out[i] = ' ';
        } else if (out.compare(i, 2, "/*") == 0) {
            const size_t end = std::min(out.size(), out.find("*/", i + 2) == std::string::npos
                                                        ? out.size()
                                                        : out.find("*/", i + 2) + 2);
            for (; i < end; ++i)
                if (out[i] != '\n') out[i] = ' ';
            --i;
        }
    }
    return out;
}

namespace {

struct Member {
    size_t key = 0, from = 0, to = 0;  // where the key begins, and its value
};

size_t blank(const std::string& s, size_t i) {
    while (i < s.size() && std::isspace((unsigned char)s[i])) ++i;
    return i;
}

size_t pastText(const std::string& s, size_t i) {
    for (++i; i < s.size() && s[i] != '"'; ++i)
        if (s[i] == '\\') ++i;
    return std::min(s.size(), i + 1);
}

size_t pastValue(const std::string& s, size_t i) {
    if (i < s.size() && s[i] == '"') return pastText(s, i);
    int deep = 0;
    for (; i < s.size(); ++i) {
        if (s[i] == '"') {
            i = pastText(s, i) - 1;
            continue;
        }
        if (s[i] == '{' || s[i] == '[') ++deep;
        if (s[i] == '}' || s[i] == ']') {
            if (deep == 0) return i;
            if (--deep == 0) return i + 1;
        }
        if (deep == 0 && (s[i] == ',' || std::isspace((unsigned char)s[i]))) return i;
    }
    return i;
}

// The members of the object that begins at `at`; `end` is its closing brace.
std::vector<std::pair<std::string, Member>> members(const std::string& s, size_t at, size_t& end) {
    std::vector<std::pair<std::string, Member>> out;
    size_t i = blank(s, at + 1);
    while (i < s.size() && s[i] == '"') {
        Member m;
        m.key = i;
        const size_t e = pastText(s, i);
        json::Value name;
        json::parse(s.substr(i, e - i), name);
        i = blank(s, e);
        if (i >= s.size() || s[i] != ':') break;
        m.from = blank(s, i + 1);
        m.to = pastValue(s, m.from);
        out.emplace_back(name.str, m);
        i = blank(s, m.to);
        if (i < s.size() && s[i] == ',') i = blank(s, i + 1);
    }
    end = i;
    return out;
}

}  // namespace

bool setIn(std::string& text, const std::vector<std::string>& path, const std::string& value) {
    const std::string s = withoutComments(text);
    size_t at = blank(s, 0);
    if (at >= s.size()) {
        text += "{\n}\n";
        return setIn(text, path, value);
    }
    for (size_t k = 0; k < path.size(); ++k) {
        if (s[at] != '{') return false;
        size_t end = 0;
        const auto all = members(s, at, end);
        if (end >= s.size() || s[end] != '}') return false;
        const auto it = std::find_if(all.begin(), all.end(),
                                     [&](const auto& m) { return m.first == path[k]; });
        if (it != all.end()) {
            if (k + 1 < path.size()) {
                at = it->second.from;
                continue;
            }
            text.replace(it->second.from, it->second.to - it->second.from, value);
            return true;
        }
        // Not there: added behind the last one, the way its neighbours stand.
        const std::string in((k + 1) * 2, ' ');
        const bool oneLine = !all.empty() && s.substr(at, end - at).find('\n') == std::string::npos;
        std::string add = quoted(path[k]) + ": ";
        std::string close;
        for (size_t j = k + 1; j < path.size(); ++j) {
            add += oneLine ? "{ " : "{\n" + std::string((j + 1) * 2, ' ');
            add += quoted(path[j]) + ": ";
            close = (oneLine ? std::string(" }") : "\n" + std::string(j * 2, ' ') + "}") + close;
        }
        add += value + close;
        if (all.empty())
            text.replace(at + 1, end - at - 1, "\n" + in + add + "\n" + std::string(k * 2, ' '));
        else
            text.insert(all.back().second.to, oneLine ? ", " + add : ",\n" + in + add);
        return true;
    }
    return false;
}

bool removeIn(std::string& text, const std::vector<std::string>& path) {
    const std::string s = withoutComments(text);
    size_t at = blank(s, 0);
    for (size_t k = 0; k < path.size(); ++k) {
        if (at >= s.size() || s[at] != '{') return false;
        size_t end = 0;
        const auto all = members(s, at, end);
        for (size_t i = 0; i < all.size(); ++i) {
            if (all[i].first != path[k]) continue;
            if (k + 1 < path.size()) {
                at = all[i].second.from;
                break;
            }
            size_t from = all[i].second.key, to = all[i].second.to;
            if (i + 1 < all.size()) to = all[i + 1].second.key;      // up to the next one
            else if (i > 0) from = all[i - 1].second.to;             // and the comma before
            text.erase(from, to - from);
            return true;
        }
        if (k + 1 < path.size() &&
            std::none_of(all.begin(), all.end(), [&](const auto& m) { return m.first == path[k]; }))
            return false;
    }
    return false;
}

// ---------------------------------------------------------------------------
// The folder
// ---------------------------------------------------------------------------

namespace {
constexpr const char* kQuests = "quests.json";
constexpr const char* kWords = "text/en.json";
std::string talkFile(const Talk& t) { return "talk/" + t.id + ".talk"; }
}  // namespace

std::string Book::folderOf(const std::string& projectDir) {
    std::string text;
    if (!slurp(fs::path(projectDir) / "story.txt", text)) return "";
    const std::string first = trim(text.substr(0, text.find('\n')));
    if (first.empty()) return "";
    return (fs::path(projectDir) / fs::path(first)).lexically_normal().string();
}

bool Book::setFolder(const std::string& projectDir, const std::string& folder) {
    std::error_code ec;
    fs::path to = fs::relative(folder, projectDir, ec);
    if (ec || to.empty()) to = folder;  // another drive
    return spill(fs::path(projectDir) / "story.txt", to.generic_string() + "\n");
}

void Book::open(const std::string& folder) {
    if (folder != folder_) undo_.clear();
    folder_ = folder;
    talks.clear(), quests.clear(), broken.clear(), files_.clear();
    std::error_code ec;
    std::vector<fs::path> all;
    for (fs::directory_iterator it(fs::path(folder) / "talk", ec), end; !ec && it != end;
         it.increment(ec))
        if (it->path().extension() == ".talk") all.push_back(it->path());
    std::sort(all.begin(), all.end());
    for (const fs::path& f : all) {
        Talk t;
        t.id = f.stem().string();
        std::string text;
        if (!slurp(f, text)) continue;
        files_[talkFile(t)] = text;
        if (const std::string why = readTalk(text, t); why.empty()) talks.push_back(std::move(t));
        else broken.emplace_back(talkFile(t), why);
    }
    std::string text, words;
    if (slurp(fs::path(folder) / kWords, words)) files_[kWords] = words;
    json::Value say, list;
    if (!words.empty() && !json::parse(withoutComments(words), say))
        broken.emplace_back(kWords, "can't be read: a comma or a bracket is wrong");
    if (!slurp(fs::path(folder) / kQuests, text)) return;
    files_[kQuests] = text;
    if (!json::parse(withoutComments(text), list) || list.type != json::Value::Type::Object) {
        broken.emplace_back(kQuests, "can't be read: a comma or a bracket is wrong");
        return;
    }
    const json::Value* mine = say.find("quest");
    for (const auto& [id, v] : list.obj) quests.push_back(questFrom(id, v, mine ? mine->find(id) : nullptr));
}

bool Book::changedOutside() const {
    if (folder_.empty()) return false;
    std::error_code ec;
    size_t talksNow = 0, talksThen = 0;
    for (fs::directory_iterator it(fs::path(folder_) / "talk", ec), end; !ec && it != end;
         it.increment(ec))
        talksNow += it->path().extension() == ".talk";
    for (const auto& [file, was] : files_) {
        talksThen += begins(file, "talk/");
        std::string is;
        if (!slurp(fs::path(folder_) / file, is) || is != was) return true;
    }
    return talksNow != talksThen;
}

std::string Book::put(const std::vector<std::pair<std::string, std::string>>& files,
                      const std::string& gone) {
    std::vector<Before> step;
    auto look = [&](const std::string& file) {
        Before b;
        b.file = file;
        b.existed = slurp(fs::path(folder_) / file, b.was);
        const auto known = files_.find(file);
        return std::make_pair(b, b.existed ? known != files_.end() && known->second == b.was
                                           : known == files_.end());
    };
    for (const auto& [file, text] : files) {
        auto [b, same] = look(file);
        if (!same) return file + " was changed by something else just now. Read again, nothing was lost there.";
        b.is = text;
        if (!b.existed || b.was != text) step.push_back(std::move(b));
    }
    if (!gone.empty()) {
        auto [b, same] = look(gone);
        if (!same) return gone + " was changed by something else just now.";
        b.exists = false;
        step.push_back(std::move(b));
    }
    for (const Before& b : step) {
        std::error_code ec;
        const fs::path at = fs::path(folder_) / b.file;
        if (b.exists ? !spill(at, b.is) : !fs::remove(at, ec)) return "Can't write " + at.string();
        if (b.exists) files_[b.file] = b.is;
        else files_.erase(b.file);
    }
    if (!step.empty()) undo_.push_back(std::move(step));
    return "";
}

std::string Book::undo() {
    if (undo_.empty()) return "";
    const std::vector<Before> step = undo_.back();
    for (const Before& b : step) {
        std::string is;
        const bool there = slurp(fs::path(folder_) / b.file, is);
        if (there != b.exists || (there && is != b.is))
            return b.file + " was changed by something else since, so this can't be undone.";
    }
    for (const Before& b : step) {
        std::error_code ec;
        const fs::path at = fs::path(folder_) / b.file;
        if (b.existed ? !spill(at, b.was) : !fs::remove(at, ec)) return "Can't write " + at.string();
    }
    undo_.pop_back();
    open(folder_);
    return "";
}

std::string Book::save(const Talk& t) {
    for (const Problem& p : check(t))
        if (p.stops) return p.text;
    // Never write what couldn't be read back the same.
    const std::string text = writeTalk(t);
    Talk again;
    again.id = t.id;
    if (const std::string why = readTalk(text, again); !why.empty()) return why;
    const std::string err = put({{talkFile(t), text}});
    if (!err.empty()) return err;
    for (Talk& o : talks)
        if (o.id == t.id) {
            o = t;
            return "";
        }
    talks.push_back(t);
    return "";
}

std::string Book::save(const Quest& q, const Quest* old) {
    for (const Problem& p : check(q))
        if (p.stops) return p.text;
    std::string list = files_.count(kQuests) ? files_[kQuests] : std::string();
    std::string words = files_.count(kWords) ? files_[kWords] : std::string();
    // Only the words of a quest may be all that changed: then the list stays as
    // it was written by hand.
    if (!old || writeQuest(*old) != writeQuest(q))
        if (!setIn(list, {q.id}, writeQuest(q))) return "quests.json can't be changed as it is.";
    bool ok = true;
    auto say = [&](std::vector<std::string> path, const std::string& is, const std::string& was) {
        if (is == was) return;
        path.insert(path.begin(), {"quest", q.id});
        if (trim(is).empty()) removeIn(words, path);
        else ok &= setIn(words, path, quoted(is));
    };
    say({"name"}, q.name, old ? old->name : "");
    for (const Stage& s : q.stages) {
        const int at = old ? old->find(s.id) : -1;
        const Stage* was = at < 0 ? nullptr : &old->stages[at];
        say({s.id, "now"}, s.words, was ? was->words : "");
        for (const Goal& g : s.goals) {
            std::string before;
            if (was)
                for (const Goal& o : was->goals)
                    if (o.id == g.id) before = o.words;
            say({s.id, g.id}, g.words, before);
        }
        if (was)
            for (const Goal& o : was->goals)
                if (std::none_of(s.goals.begin(), s.goals.end(),
                                 [&](const Goal& g) { return g.id == o.id; }))
                    removeIn(words, {"quest", q.id, s.id, o.id});
    }
    if (old)
        for (const Stage& s : old->stages)
            if (q.find(s.id) < 0) removeIn(words, {"quest", q.id, s.id});
    json::Value test;
    if (!ok || !json::parse(withoutComments(words), test) || !json::parse(withoutComments(list), test))
        return "text/en.json can't be changed as it is.";
    const std::string err = put({{kQuests, list}, {kWords, words}});
    if (!err.empty()) return err;
    for (Quest& o : quests)
        if (o.id == q.id) {
            o = q;
            return "";
        }
    quests.push_back(q);
    return "";
}

std::string Book::remove(const Talk& t) {
    const std::string err = put({}, talkFile(t));
    if (err.empty()) open(folder_);
    return err;
}

std::string Book::remove(const Quest& q) {
    std::string list = files_[kQuests], words = files_[kWords];
    if (!removeIn(list, {q.id})) return "quests.json can't be changed as it is.";
    removeIn(words, {"quest", q.id});
    const std::string err = put({{kQuests, list}, {kWords, words}});
    if (err.empty()) open(folder_);
    return err;
}

// ---------------------------------------------------------------------------

namespace {
struct Once {
    std::set<std::string> seen;
    std::vector<std::string> all;
    void operator()(const std::string& s) {
        if (!s.empty() && seen.insert(s).second) all.push_back(s);
    }
    std::vector<std::string> sorted() {
        std::sort(all.begin(), all.end());
        return all;
    }
};
}  // namespace

std::vector<std::string> conditionsIn(const Book& b) {
    Once o;
    for (const Talk& t : b.talks) {
        for (const Start& s : t.starts) o(s.when);
        for (const Part& p : t.parts) {
            for (const Line& l : p.lines) o(l.when);
            for (const Line& l : p.answers) o(l.when);
        }
    }
    for (const Quest& q : b.quests) {
        o(q.start);
        for (const Stage& s : q.stages) {
            for (const Goal& g : s.goals) o(g.have);
            for (const Way& w : s.ways) o(w.when);
        }
    }
    return o.sorted();
}

std::vector<std::string> effectsIn(const Book& b) {
    Once o;
    for (const Talk& t : b.talks)
        for (const Part& p : t.parts)
            for (const Line& l : p.lines)
                if (l.kind == Line::Do) o(l.text);
    for (const Quest& q : b.quests)
        for (const Stage& s : q.stages) {
            for (const std::string& t : s.then) o(t);
            for (const Way& w : s.ways)
                for (const std::string& t : w.then) o(t);
        }
    return o.sorted();
}

std::vector<std::string> speakersIn(const Book& b) {
    Once o;
    for (const Talk& t : b.talks) {
        o(t.id);
        for (const Part& p : t.parts)
            for (const Line& l : p.lines)
                if (l.kind == Line::Say) o(l.who);
    }
    return o.sorted();
}

}  // namespace story
