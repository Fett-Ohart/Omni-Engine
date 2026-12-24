#include "conversation.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <set>
#include <sstream>

#include "project.hpp"

namespace talks {

namespace {

const char* const kMoods[kMoodCount] = {"neutral", "smile", "angry", "surprised", "sad"};

std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos) return "";
    return s.substr(a, s.find_last_not_of(" \t\r") - a + 1);
}

std::string numText(float v) {
    char b[32];
    // As short as it can be and still read back as the same number.
    for (int digits = 6; digits <= 9; ++digits) {
        std::snprintf(b, sizeof(b), "%.*g", digits, v);
        if (std::strtof(b, nullptr) == v) break;
    }
    return b;
}

bool readNumber(const std::string& s, float& out) {
    const std::string l = lower(s);
    if (l == "yes" || l == "true" || l == "on") return out = 1.0f, true;
    if (l == "no" || l == "false" || l == "off") return out = 0.0f, true;
    char* end = nullptr;
    const float v = std::strtof(s.c_str(), &end);
    if (s.empty() || !end || *end) return false;
    out = v;
    return true;
}

const char* cmpSign(facts::Cmp c) {
    const char* s = facts::cmpCpp(c);
    return s;
}

std::string condText(const Cond& c) {
    if (c.what.empty()) return "";
    return "[" + c.what + " " + cmpSign(c.cmp) + " " + numText(c.value) + "] ";
}

// "coins >= 5", "met", "not met"
bool parseCond(const std::string& in, Cond& out) {
    const std::string s = trim(in);
    static const std::pair<const char*, facts::Cmp> ops[] = {
        {"==", facts::Cmp::Equal},   {"!=", facts::Cmp::NotEqual},
        {">=", facts::Cmp::AtLeast}, {"<=", facts::Cmp::AtMost},
        {">", facts::Cmp::Greater},  {"<", facts::Cmp::Less},
        {"=", facts::Cmp::Equal}};
    for (const auto& [sign, cmp] : ops) {
        const size_t at = s.find(sign);
        if (at == std::string::npos) continue;
        out.what = trim(s.substr(0, at));
        out.cmp = cmp;
        return !out.what.empty() &&
               readNumber(trim(s.substr(at + std::string(sign).size())), out.value);
    }
    out.value = 0.0f;
    if (lower(s).rfind("not ", 0) == 0) {
        out.what = trim(s.substr(4));
        out.cmp = facts::Cmp::Equal;
    } else {
        out.what = s;
        out.cmp = facts::Cmp::NotEqual;
    }
    return !out.what.empty();
}

// Takes a leading "[condition]" off `s`.
bool takeCond(std::string& s, Cond& out) {
    if (s.empty() || s[0] != '[') return true;
    const size_t end = s.find(']');
    if (end == std::string::npos) return false;
    if (!parseCond(s.substr(1, end - 1), out)) return false;
    s = trim(s.substr(end + 1));
    return true;
}

bool endWord(const std::string& part) { return part.empty() || lower(part) == "end"; }

}  // namespace

int Conversation::partIndex(const std::string& part) const {
    for (size_t i = 0; i < parts.size(); ++i)
        if (parts[i].name == part) return (int)i;
    return -1;
}

const char* moodName(int mood) { return kMoods[mood < 0 || mood >= kMoodCount ? 0 : mood]; }

bool isPlayerName(const std::string& who) {
    const std::string l = lower(trim(who));
    return l == "you" || l == "player";
}

std::string plainText(const std::string& s, bool* lost) {
    if (lost) *lost = false;
    std::string out;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        if (c < 0x80) {
            out += (c >= 32 && c < 127) ? (char)c : ' ';
            ++i;
            continue;
        }
        unsigned cp = 0;
        size_t n = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
        cp = n == 4 ? c & 7u : n == 3 ? c & 15u : n == 2 ? c & 31u : 0u;
        for (size_t k = 1; k < n && i + k < s.size(); ++k)
            cp = (cp << 6) | ((unsigned char)s[i + k] & 63u);
        i += n;
        // U+00C0..U+00FF without their accents ('*' = spelled out below).
        static const char kLatin[] =
            "AAAAAA*CEEEEIIIIDNOOOOOxOUUUUY**aaaaaa*ceeeeiiiidnooooo/ouuuuy*y";
        if (cp >= 0xC0 && cp <= 0xFF && kLatin[cp - 0xC0] != '*') {
            out += kLatin[cp - 0xC0];
            continue;
        }
        switch (cp) {
            case 0x2018: case 0x2019: case 0x201A: case 0x2032: out += '\''; break;
            case 0x201C: case 0x201D: case 0x201E: case 0x2033: out += '"'; break;
            case 0x2013: case 0x2014: case 0x2212: case 0x2011: out += '-'; break;
            case 0x2026: out += "..."; break;
            case 0x00A0: case 0x202F: out += ' '; break;
            case 0x00C6: out += "AE"; break;
            case 0x00E6: out += "ae"; break;
            case 0x00DF: out += "ss"; break;
            case 0x0152: out += "OE"; break;
            case 0x0153: out += "oe"; break;
            case 0x00DE: out += "Th"; break;
            case 0x00FE: out += "th"; break;
            default:
                if (lost) *lost = true;
        }
    }
    return out;
}

Ref resolveValue(const Project& p, const std::string& name) {
    for (size_t i = 0; i < p.saveValues.size(); ++i)
        if (p.saveValues[i].name == name) return {RefKind::SaveValue, (int)i};
    for (size_t i = 0; i < p.facts.size(); ++i)
        if (p.facts[i].name == name && !p.facts[i].isComputed() && !p.facts[i].isPosition())
            return {RefKind::Fact, (int)i};
    return {};
}

Ref resolveInText(const Project& p, const std::string& name) {
    if (const Ref r = resolveValue(p, name); r.kind != RefKind::None) return r;
    for (size_t i = 0; i < p.saveTexts.size(); ++i)
        if (p.saveTexts[i].name == name) return {RefKind::SaveText, (int)i};
    return {};
}

std::string toText(const Conversation& c) {
    std::ostringstream o;
    o << "# " << c.name << "\n";
    for (const Part& part : c.parts) {
        o << "\n: " << part.name << "\n";
        for (const Step& s : part.steps) {
            const std::string cond = condText(s.cond);
            switch (s.kind) {
                case Step::Say:
                    o << cond;
                    if (!s.who.empty()) {
                        o << s.who;
                        if (s.mood) o << " (" << moodName(s.mood) << ")";
                        o << ": ";
                    } else {
                        o << "> ";
                    }
                    for (char ch : s.text) o << (ch == '\n' ? ' ' : ch);
                    if (!s.target.empty()) o << "\n* voice " << s.target;
                    break;
                case Step::SetValue: o << "* " << cond << "set " << s.target << " " << numText(s.value); break;
                case Step::AddValue: o << "* " << cond << "add " << s.target << " " << numText(s.value); break;
                case Step::SendEvent: o << "* " << cond << "send " << s.target; break;
                case Step::PlaySound: o << "* " << cond << "sound " << s.target; break;
                case Step::GoTo:
                    o << cond << "-> " << (s.target.empty() ? "end" : s.target);
                    break;
            }
            o << "\n";
        }
        for (const Answer& a : part.answers)
            o << "? " << condText(a.cond) << a.text << " -> "
              << (a.part.empty() ? "end" : a.part) << "\n";
    }
    return o.str();
}

std::string fromText(const std::string& text, Conversation& out) {
    std::vector<Part> parts;
    std::istringstream in(text);
    std::string raw;
    int line = 0;
    auto bad = [&](const std::string& why) {
        return "line " + std::to_string(line) + ": " + why;
    };
    while (std::getline(in, raw)) {
        ++line;
        if (line == 1 && raw.rfind("\xEF\xBB\xBF", 0) == 0) raw.erase(0, 3);
        std::string s = trim(raw);
        if (s.empty() || s[0] == '#') continue;
        if (s[0] == ':') {
            Part p;
            p.name = trim(s.substr(1));
            if (p.name.empty()) return bad("a part needs a name, like \": start\"");
            if (endWord(p.name)) return bad("\"end\" is not a name for a part: it means stop talking");
            for (const Part& q : parts)
                if (q.name == p.name) return bad("there are two parts named \"" + p.name + "\"");
            parts.push_back(std::move(p));
            continue;
        }
        if (parts.empty()) parts.push_back({"start", {}, {}});
        Part& part = parts.back();
        if (s[0] == '?') {
            s = trim(s.substr(1));
            Answer a;
            if (!takeCond(s, a.cond)) return bad("the condition in [ ] cannot be read");
            const size_t arrow = s.rfind("->");
            if (arrow != std::string::npos) {
                a.part = trim(s.substr(arrow + 2));
                if (endWord(a.part)) a.part.clear();
                s = trim(s.substr(0, arrow));
            }
            if (s.empty()) return bad("the answer has no words");
            a.text = s;
            part.answers.push_back(std::move(a));
            continue;
        }
        if (!part.answers.empty())
            return bad("this comes after the answers; start a new part with \": name\"");
        Step st;
        const bool star = s[0] == '*';
        if (star) s = trim(s.substr(1));
        if (!takeCond(s, st.cond)) return bad("the condition in [ ] cannot be read");
        if (s.rfind("->", 0) == 0) {
            st.kind = Step::GoTo;
            st.target = trim(s.substr(2));
            if (endWord(st.target)) st.target.clear();
            part.steps.push_back(std::move(st));
            continue;
        }
        if (star) {
            const size_t sp = s.find(' ');
            const std::string word = lower(s.substr(0, sp));
            std::string rest = sp == std::string::npos ? "" : trim(s.substr(sp));
            if (word == "set" || word == "add") {
                st.kind = word == "set" ? Step::SetValue : Step::AddValue;
                const size_t last = rest.rfind(' ');
                if (last == std::string::npos || !readNumber(trim(rest.substr(last)), st.value))
                    return bad("write \"* " + word + " name number\"");
                st.target = trim(rest.substr(0, last));
            } else if (word == "send" || word == "sound") {
                st.kind = word == "send" ? Step::SendEvent : Step::PlaySound;
                st.target = rest;
            } else if (word == "voice") {
                // Belongs to the words above it.
                if (part.steps.empty() || part.steps.back().kind != Step::Say || rest.empty())
                    return bad("write \"* voice sound\" right under the words it speaks");
                part.steps.back().target = rest;
                continue;
            } else if (word == "if") {
                // "* if met -> again", the plugin's spelling of "[met] -> again"
                const size_t arrow = rest.find("->");
                if (arrow == std::string::npos || !parseCond(rest.substr(0, arrow), st.cond))
                    return bad("write \"* if something -> part\"");
                st.kind = Step::GoTo;
                st.target = trim(rest.substr(arrow + 2));
                if (endWord(st.target)) st.target.clear();
                part.steps.push_back(std::move(st));
                continue;
            } else {
                return bad("\"" + word + "\" is not one of set, add, send, sound, voice, if");
            }
            if (st.target.empty()) return bad("\"" + word + "\" needs a name after it");
            part.steps.push_back(std::move(st));
            continue;
        }
        if (s.empty()) return bad("there is nothing after the condition");
        if (s[0] == '>') {
            st.text = trim(s.substr(1));
        } else {
            const size_t colon = s.find(": ");
            const size_t at = colon != std::string::npos ? colon
                              : s.back() == ':'          ? s.size() - 1
                                                         : std::string::npos;
            if (at == std::string::npos)
                return bad("write \"Name: words\", or \"> words\" when nobody says it");
            st.who = trim(s.substr(0, at));
            st.text = trim(s.substr(at + 1));
            if (!st.who.empty() && st.who.back() == ')') {
                const size_t open = st.who.rfind('(');
                if (open != std::string::npos) {
                    const std::string m =
                        lower(trim(st.who.substr(open + 1, st.who.size() - open - 2)));
                    for (int k = 0; k < kMoodCount; ++k)
                        if (m == kMoods[k]) {
                            st.mood = k;
                            st.who = trim(st.who.substr(0, open));
                            break;
                        }
                }
            }
        }
        part.steps.push_back(std::move(st));
    }
    if (parts.empty()) return "the file has no conversation in it";
    out.parts = std::move(parts);
    return "";
}

std::vector<Problem> check(const Project& p, const Conversation& c) {
    std::vector<Problem> out;
    if (c.parts.empty()) {
        out.push_back({-1, -1, "Nothing is said yet"});
        return out;
    }
    std::set<int> reached = {0};
    auto target = [&](int pi, int si, const std::string& part) {
        if (part.empty()) return;
        const int i = c.partIndex(part);
        if (i < 0)
            out.push_back({pi, si, "goes to \"" + part + "\", which is not a part"});
        else
            reached.insert(i);
    };
    auto value = [&](int pi, int si, const std::string& name) {
        if (resolveValue(p, name).kind == RefKind::None)
            out.push_back({pi, si, "\"" + name + "\" is not a saved value or fact"});
    };
    auto words = [&](int pi, int si, const std::string& text) {
        bool lost = false;
        plainText(text, &lost);
        if (lost) out.push_back({pi, si, "has letters the game cannot draw; they are left out"});
        for (size_t a = text.find('{'); a != std::string::npos; a = text.find('{', a + 1)) {
            if (a + 1 < text.size() && text[a + 1] == '{') {  // {{icon}}
                a = text.find("}}", a);
                if (a == std::string::npos) break;
                continue;
            }
            const size_t b = text.find('}', a);
            if (b == std::string::npos) break;
            const std::string name = text.substr(a + 1, b - a - 1);
            if (resolveInText(p, name).kind == RefKind::None)
                out.push_back({pi, si, "{" + name + "} is not a saved value, fact or saved text"});
        }
    };
    for (int pi = 0; pi < (int)c.parts.size(); ++pi) {
        const Part& part = c.parts[pi];
        if (part.steps.empty() && part.answers.empty())
            out.push_back({pi, -1, "this part is empty"});
        for (int si = 0; si < (int)part.steps.size(); ++si) {
            const Step& s = part.steps[si];
            if (!s.cond.what.empty()) value(pi, si, s.cond.what);
            switch (s.kind) {
                case Step::Say:
                    if (trim(s.text).empty()) out.push_back({pi, si, "has no words"});
                    words(pi, si, s.text);
                    if (!s.target.empty() &&
                        std::find(p.sounds.begin(), p.sounds.end(), s.target) == p.sounds.end())
                        out.push_back({pi, si, "\"" + s.target + "\" is not in the project's sounds"});
                    break;
                case Step::SetValue:
                case Step::AddValue:
                    if (s.target.empty())
                        out.push_back({pi, si, "names no saved value or fact"});
                    else
                        value(pi, si, s.target);
                    break;
                case Step::SendEvent:
                    if (s.target.empty()) out.push_back({pi, si, "names no event"});
                    break;
                case Step::PlaySound:
                    if (std::find(p.sounds.begin(), p.sounds.end(), s.target) == p.sounds.end())
                        out.push_back({pi, si, s.target.empty()
                                                   ? "names no sound"
                                                   : "\"" + s.target + "\" is not in the project's sounds"});
                    break;
                case Step::GoTo: target(pi, si, s.target); break;
            }
        }
        for (int ai = 0; ai < (int)part.answers.size(); ++ai) {
            const Answer& a = part.answers[ai];
            const int si = (int)part.steps.size() + ai;
            if (trim(a.text).empty()) out.push_back({pi, si, "this answer has no words"});
            words(pi, si, a.text);
            if (!a.cond.what.empty()) value(pi, si, a.cond.what);
            target(pi, si, a.part);
        }
    }
    for (int pi = 0; pi < (int)c.parts.size(); ++pi)
        if (!reached.count(pi)) out.push_back({pi, -1, "nothing leads to this part"});
    return out;
}

std::string renameInText(std::string s, const std::string& from, const std::string& to) {
    const std::string a = "{" + from + "}", b = "{" + to + "}";
    for (size_t at = 0; (at = s.find(a, at)) != std::string::npos;) {
        const size_t end = at + a.size();
        if (at && s[at - 1] == '{' && end < s.size() && s[end] == '}') at = end;  // {{use}} is a button, not a value
        else s.replace(at, a.size(), b), at += b.size();
    }
    return s;
}

void rename(Project& p, const std::string from, const std::string& to) {
    auto object = [&](SceneObject& o) {
        if (o.conversation == from) o.conversation = to;
        for (FlowNode& n : o.flowGraph.nodes) {
            const FlowNodeType* t = flowNodeType(n.type);
            if (t && t->strKind == FlowParamKind::ConversationName && n.str == from) n.str = to;
        }
    };
    for (Conversation& c : p.conversations)
        if (c.name == from) c.name = to;
    for (SceneData& sc : p.scenes)
        for (SceneObject& o : sc.objects) object(o);
    for (Prefab& pf : p.prefabs)
        for (SceneObject& o : pf.objects) object(o);
}

bool Player::holds(const Cond& c) const {
    if (c.what.empty()) return true;
    const auto it = values.find(c.what);
    const float v = it == values.end() ? 0.0f : it->second;
    switch (c.cmp) {
        case facts::Cmp::Equal: return v == c.value;
        case facts::Cmp::NotEqual: return v != c.value;
        case facts::Cmp::AtLeast: return v >= c.value;
        case facts::Cmp::AtMost: return v <= c.value;
        case facts::Cmp::Greater: return v > c.value;
        case facts::Cmp::Less: return v < c.value;
    }
    return false;
}

std::string Player::expand(const Project& p, const std::string& text) const {
    // Once through the words as written, as the game does: what a value puts in
    // is never read again, and {{use}} is a button.
    const std::string s = plainText(text);
    std::map<std::string, std::string> with;
    for (const SaveTextValue& t : p.saveTexts) with[t.name] = t.value;
    for (const auto& [name, v] : values) {
        char b[64];
        std::snprintf(b, sizeof(b), v == (float)(int)v ? "%.0f" : "%.1f", v);
        with[name] = b;
    }
    std::string out;
    for (size_t at = 0; at < s.size();) {
        if (s.compare(at, 2, "{{") == 0) {
            if (const size_t end = s.find("}}", at + 2); end != std::string::npos) {
                out.append(s, at, end + 2 - at), at = end + 2;
                continue;
            }
        }
        if (s[at] == '{') {
            const size_t end = s.find('}', at);
            const auto it = end == std::string::npos ? with.end() : with.find(s.substr(at + 1, end - at - 1));
            if (it != with.end()) {
                out += it->second, at = end + 1;
                continue;
            }
        }
        out += s[at++];
    }
    return out;
}

void Player::advance(const Project& p, const Conversation& c) {
    answers.clear();
    for (int guard = 0; guard < 256; ++guard) {
        if (part < 0 || part >= (int)c.parts.size()) break;
        const Part& now = c.parts[part];
        if (next >= (int)now.steps.size()) {
            for (int i = 0; i < (int)now.answers.size() && answers.size() < 6; ++i)
                if (holds(now.answers[i].cond)) answers.push_back(i);
            if (answers.empty()) break;
            return;
        }
        const Step& s = now.steps[next++];
        if (!holds(s.cond)) continue;
        const bool known = resolveValue(p, s.target).kind != RefKind::None;
        switch (s.kind) {
            case Step::Say: {
                who = plainText(s.who);
                text = expand(p, s.text);
                mood = s.mood;
                voice = s.target;
                // The answers join the last words, as in the game.
                bool more = now.answers.empty();
                for (int i = next; i < (int)now.steps.size(); ++i)
                    more |= (now.steps[i].kind == Step::Say || now.steps[i].kind == Step::GoTo) &&
                            holds(now.steps[i].cond);
                if (more) return;
                break;
            }
            case Step::SetValue:
            case Step::AddValue:
                if (!known) break;
                values[s.target] = (s.kind == Step::AddValue ? values[s.target] : 0.0f) + s.value;
                log.push_back(s.target + " is now " + numText(values[s.target]));
                break;
            case Step::SendEvent: log.push_back("event " + s.target); break;
            case Step::PlaySound: log.push_back("sound " + s.target); break;
            case Step::GoTo:
                part = s.target.empty() ? -1 : c.partIndex(s.target);
                next = 0;
                break;
        }
    }
    active = false;
    who.clear();
    text.clear();
}

void Player::start(const Project& p, const Conversation& c) {
    active = !c.parts.empty();
    part = next = 0;
    who.clear();
    text.clear();
    if (active) advance(p, c);
}

void Player::go(const Project& p, const Conversation& c) {
    if (active && answers.empty()) advance(p, c);
}

void Player::choose(const Project& p, const Conversation& c, int offered) {
    if (!active || offered < 0 || offered >= (int)answers.size() || part >= (int)c.parts.size())
        return;
    const Part& now = c.parts[part];
    if (answers[offered] >= (int)now.answers.size()) return;
    const std::string to = now.answers[answers[offered]].part;
    part = to.empty() ? -1 : c.partIndex(to);
    next = 0;
    advance(p, c);
}

Conversation starter(const std::string& name) {
    Conversation c;
    c.name = name;
    Part start{"start", {}, {}};
    Step hello;
    hello.who = "Villager";
    hello.mood = 1;
    hello.text = "Hello there! What can I do for you?";
    start.steps.push_back(hello);
    start.answers.push_back({"Who are you?", {}, "who"});
    start.answers.push_back({"Goodbye.", {}, ""});
    Part who{"who", {}, {}};
    Step me = hello;
    me.mood = 0;
    me.text = "Someone waiting for you to write what I say.";
    who.steps.push_back(me);
    Step back;
    back.kind = Step::GoTo;
    back.target = "start";
    who.steps.push_back(back);
    c.parts = {start, who};
    return c;
}

}  // namespace talks
