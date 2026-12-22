#include "gameplugins.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace gameplugins {
namespace {

std::string readAll(const fs::path& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

json::Value object() {
    json::Value v;
    v.type = json::Value::Type::Object;
    return v;
}

json::Value yes(bool on) {
    json::Value v;
    v.type = json::Value::Type::Bool;
    v.boolean = on;
    return v;
}

void put(json::Value& in, const std::string& key, json::Value v) {
    for (auto& m : in.obj)
        if (m.first == key) {
            m.second = std::move(v);
            return;
        }
    in.obj.emplace_back(key, std::move(v));
}

// Changes what plugins.json says about one plugin. A file that can't be read
// is left alone: it holds the choices for all of them.
template <class F>
std::string change(const std::string& root, const Info& p, F&& f) {
    const fs::path at = fs::path(root) / "plugins.json";
    std::error_code ec;
    json::Value all = object();
    if (fs::exists(at, ec) && (!json::parse(plainJson(readAll(at)), all) || all.type != json::Value::Type::Object))
        return "plugins.json in " + root + " has a mistake in it, so it was left alone";
    json::Value one = object();
    if (const json::Value* had = all.find(p.folder); had && had->type == json::Value::Type::Object) one = *had;
    f(one);
    put(all, p.folder, one);
    const fs::path fresh = fs::path(root) / "plugins.json.new";
    {
        std::ofstream out(fresh, std::ios::binary);
        out << "{";
        for (size_t i = 0; i < all.obj.size(); ++i)
            out << (i ? "," : "") << "\n  \"" << json::escape(all.obj[i].first) << "\": " << json::write(all.obj[i].second);
        out << "\n}\n";
        if (!out.flush()) return "cannot write into " + root;
    }
    fs::rename(fresh, at, ec);
    return ec ? "cannot write plugins.json: " + ec.message() : "";
}

}  // namespace

std::string plainJson(const std::string& text) {
    std::string out;
    bool inside = false;
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (inside) {
            out += c;
            if (c == '\\' && i + 1 < text.size()) out += text[++i];
            else if (c == '"') inside = false;
        } else if (c == '/' && i + 1 < text.size() && text[i + 1] == '/') {
            while (i + 1 < text.size() && text[i + 1] != '\n') ++i;
        } else {
            if (c == '"') inside = true;
            if (c == '}' || c == ']') {
                size_t k = out.size();
                while (k > 0 && std::isspace((unsigned char)out[k - 1])) --k;
                if (k > 0 && out[k - 1] == ',') out.erase(k - 1, 1);
            }
            out += c;
        }
    }
    return out;
}

std::string rootFor(const std::string& picked) {
    fs::path p = fs::path(picked).lexically_normal();
    if (!p.has_filename()) p = p.parent_path();  // a trailing slash
    return p.filename() == "plugins" ? p.string() : (p / "plugins").string();
}

std::vector<Info> list(const std::string& root) {
    std::vector<Info> out;
    std::error_code ec;
    if (root.empty() || !fs::is_directory(root, ec)) return out;
    json::Value chosen;
    if (!json::parse(plainJson(readAll(fs::path(root) / "plugins.json")), chosen)) chosen = {};
    for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code no;
        if (!it->is_directory(no)) continue;
        Info p;
        p.folder = p.name = it->path().filename().string();
        json::Value j;
        if (!fs::exists(it->path() / "plugin.json", no)) {
            p.problem = "plugin.json is missing";
        } else if (!json::parse(plainJson(readAll(it->path() / "plugin.json")), j) || j.type != json::Value::Type::Object) {
            p.problem = "plugin.json has a mistake in it";
        } else {
            const auto words = [&](const char* key, const std::string& other) {
                const json::Value* v = j.find(key);
                return v ? v->stringOr(other) : other;
            };
            p.name = words("name", p.folder), p.version = words("version", "");
            p.about = words("about", ""), p.author = words("author", "");
            if (const json::Value* s = j.find("settings"))
                for (const auto& [id, v] : s->obj)
                    if (const json::Value* is = v.find("is")) {
                        const json::Value* what = v.find("what");
                        p.settings.push_back({id, what ? what->stringOr("") : "", *is});
                    }
        }
        if (const json::Value* c = chosen.find(p.folder)) {
            if (const json::Value* on = c->find("on")) p.on = on->boolOr(false);
            if (const json::Value* s = c->find("settings"))
                for (Setting& one : p.settings)
                    if (const json::Value* v = s->find(one.id); v && v->type == one.is.type) one.is = *v;
        }
        out.push_back(std::move(p));
    }
    std::sort(out.begin(), out.end(), [](const Info& a, const Info& b) { return a.folder < b.folder; });
    return out;
}

std::string setOn(const std::string& root, const Info& p, bool on) {
    return change(root, p, [&](json::Value& one) { put(one, "on", yes(on)); });
}

std::string set(const std::string& root, const Info& p, const std::string& setting, const json::Value& v) {
    return change(root, p, [&](json::Value& one) {
        if (!one.find("on")) put(one, "on", yes(p.on));
        json::Value all = object();
        if (const json::Value* had = one.find("settings"); had && had->type == json::Value::Type::Object) all = *had;
        put(all, setting, v);
        put(one, "settings", all);
    });
}

std::string install(const std::string& root, const std::string& source) {
    std::error_code ec;
    const fs::path src = fs::weakly_canonical(fs::path(source), ec);
    if (ec || !fs::exists(src / "plugin.json", ec)) return "There is no plugin.json in that folder, so it isn't a plugin";
    const fs::path dst = fs::path(root) / src.filename();
    if (fs::exists(dst, ec)) return "There is already a plugin called " + src.filename().string();
    const std::string rel = fs::relative(fs::weakly_canonical(fs::path(root), ec), src, ec).generic_string();
    if (!ec && !rel.empty() && rel.rfind("..", 0) != 0) return "That folder has the game's plugins folder in it";
    fs::create_directories(root, ec);
    if (ec) return "cannot make " + root + ": " + ec.message();
    fs::copy(src, dst, fs::copy_options::recursive, ec);
    return ec ? "copy failed: " + ec.message() : "";
}

}  // namespace gameplugins
