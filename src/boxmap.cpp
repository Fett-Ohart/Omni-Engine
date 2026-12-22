#include "boxmap.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <map>

#include "theme.hpp"

namespace boxmap {

namespace {

// At zoom 1, in letters' heights.
constexpr float kWide = 17.0f, kApart = 5.5f, kBetween = 1.6f, kRowH = 1.35f, kHeadH = 1.9f;

float tall(const Box& b) { return kHeadH + (float)b.rows.size() * kRowH + (b.rows.empty() ? 0.0f : 0.5f); }

// Columns by the longest way from the beginning, so that lines run to the
// right; the ones that close a circle don't count. In a column, whoever is led
// to from higher up stands higher up.
std::vector<ImVec2> layOut(const std::vector<Box>& boxes, std::vector<int>& col) {
    const int n = (int)boxes.size();
    col.assign(n, 0);
    std::vector<int> state(n, 0), order;  // 1 = on the way, 2 = done
    std::vector<std::pair<int, int>> back;
    auto walk = [&](int from) {
        std::vector<std::pair<int, size_t>> way = {{from, 0}};
        state[from] = 1;
        while (!way.empty()) {
            const int at = way.back().first;
            if (way.back().second == boxes[at].rows.size()) {
                state[at] = 2;
                order.push_back(at);
                way.pop_back();
                continue;
            }
            const int to = boxes[at].rows[way.back().second++].to;
            if (to < 0 || to >= n) continue;
            if (state[to] == 1) back.emplace_back(at, to);
            if (state[to]) continue;
            state[to] = 1;
            way.emplace_back(to, 0);
        }
    };
    if (n) walk(0);
    std::vector<int> loose;
    for (int i = 0; i < n; ++i)  // nothing leads to these: under the beginning
        if (!state[i]) loose.push_back(i), walk(i);
    for (const int i : loose) col[i] = 1;
    for (auto at = order.rbegin(); at != order.rend(); ++at)
        for (const Row& r : boxes[*at].rows)
            if (r.to >= 0 && r.to < n &&
                std::find(back.begin(), back.end(), std::make_pair(*at, r.to)) == back.end())
                col[r.to] = std::max(col[r.to], col[*at] + 1);
    int last = 0;
    for (int i = 0; i < n; ++i)
        if (boxes[i].tone < 2) last = std::max(last, col[i]);
    for (int i = 0; i < n; ++i)  // the ends stand at the end
        if (boxes[i].tone >= 2) col[i] = last + 1;

    std::map<int, std::vector<int>> columns;
    for (int i = 0; i < n; ++i) columns[col[i]].push_back(i);
    std::vector<ImVec2> at(n);
    std::vector<float> wish(n, 0.0f);
    for (auto& [c, in] : columns) {
        for (const int i : in) {
            float sum = 0.0f;
            int led = 0;
            for (int o = 0; o < n; ++o)
                if (col[o] < c)
                    for (size_t r = 0; r < boxes[o].rows.size(); ++r)
                        if (boxes[o].rows[r].to == i)
                            sum += at[o].y + kHeadH + ((float)r + 0.5f) * kRowH, ++led;
            wish[i] = led ? sum / (float)led : 1e6f;
        }
        std::stable_sort(in.begin(), in.end(), [&](int a, int b) { return wish[a] < wish[b]; });
        float high = -kBetween, middle = 0.0f;
        int led = 0;
        for (const int i : in) {
            high += tall(boxes[i]) + kBetween;
            if (wish[i] < 1e6f) middle += wish[i], ++led;
        }
        float y = (led ? middle / (float)led : 0.0f) - high * 0.5f;
        for (const int i : in) {
            at[i] = {(float)c * (kWide + kApart), y};
            y += tall(boxes[i]) + kBetween;
        }
    }
    return at;
}

void ellipsized(ImDrawList* dl, ImFont* font, float size, ImVec2 at, float width, ImU32 col,
                const std::string& text) {
    if (font->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str()).x <= width) {
        dl->AddText(font, size, at, col, text.c_str());
        return;
    }
    const float dots = font->CalcTextSizeA(size, FLT_MAX, 0.0f, "...").x;
    const char* end = nullptr;
    font->CalcTextSizeA(size, std::max(1.0f, width - dots), 0.0f, text.c_str(), nullptr, &end);
    const std::string cut(text.c_str(), end);
    dl->AddText(font, size, at, col, (cut + "...").c_str());
}

void line(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 col, float w, bool dashed, float unit) {
    const float out = std::max(unit * 1.5f, std::fabs(b.x - a.x) * 0.5f);
    const ImVec2 c(a.x + out, a.y), d(b.x - out, b.y);
    if (!dashed) {
        dl->AddBezierCubic(a, c, d, b, col, w);
    } else {
        ImVec2 p = a;
        constexpr int kParts = 48;
        for (int i = 1; i <= kParts; ++i) {
            const float t = (float)i / kParts, u = 1.0f - t;
            const float w0 = u * u * u, w1 = 3 * u * u * t, w2 = 3 * u * t * t, w3 = t * t * t;
            const ImVec2 q(w0 * a.x + w1 * c.x + w2 * d.x + w3 * b.x,
                           w0 * a.y + w1 * c.y + w2 * d.y + w3 * b.y);
            if (i % 2) dl->AddLine(p, q, col, w);
            p = q;
        }
    }
    const float s = unit * 0.35f;
    dl->AddTriangleFilled(b, ImVec2(b.x - s * 1.4f, b.y - s), ImVec2(b.x - s * 1.4f, b.y + s), col);
}

}  // namespace

Result draw(const char* id, const std::vector<Box>& boxes, State& st, int selected, ImVec2 size) {
    Result out;
    const theme::Semantics& sem = theme::semantics();
    ImGui::PushStyleColor(ImGuiCol_ChildBg, sem.ground);
    ImGui::BeginChild(id, size, ImGuiChildFlags_Borders,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                          ImGuiWindowFlags_NoMove);
    ImGui::PopStyleColor();
    const ImVec2 corner = ImGui::GetWindowPos(), room = ImGui::GetWindowSize();
    std::vector<int> col;
    const std::vector<ImVec2> at = layOut(boxes, col);
    const float em = ImGui::GetFontSize();

    if (st.fit && !boxes.empty() && room.x > em * 10.0f) {
        ImVec2 lo(1e9f, 1e9f), hi(-1e9f, -1e9f);
        for (size_t i = 0; i < boxes.size(); ++i) {
            lo = ImVec2(std::min(lo.x, at[i].x), std::min(lo.y, at[i].y));
            hi = ImVec2(std::max(hi.x, at[i].x + kWide), std::max(hi.y, at[i].y + tall(boxes[i])));
        }
        const float margin = 2.0f;
        st.zoom = std::min(room.x / ((hi.x - lo.x + 2 * margin) * em),
                           room.y / ((hi.y - lo.y + 2 * margin) * em));
        st.zoom = std::clamp(st.zoom, st.all ? 0.2f : 0.7f, 1.0f);
        // All of it in the middle - or, where that would be too small to read,
        // from the beginning on.
        const float wide = (hi.x - lo.x) * em * st.zoom, high = (hi.y - lo.y) * em * st.zoom;
        st.pan.x = wide + 2 * margin * em * st.zoom <= room.x ? (room.x - wide) * 0.5f - lo.x * em * st.zoom
                                                              : margin * em * st.zoom - lo.x * em * st.zoom;
        st.pan.y = high + 2 * margin * em * st.zoom <= room.y
                       ? (room.y - high) * 0.5f - lo.y * em * st.zoom
                       : room.y * 0.5f - (at[0].y + tall(boxes[0]) * 0.5f) * em * st.zoom;
        st.fit = st.all = false;
    }

    ImGuiIO& io = ImGui::GetIO();
    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
        io.MouseWheel != 0.0f) {
        const float was = st.zoom;
        st.zoom = std::clamp(st.zoom * std::pow(1.12f, io.MouseWheel), 0.2f, 2.0f);
        const ImVec2 m(io.MousePos.x - corner.x, io.MousePos.y - corner.y);
        st.pan = ImVec2(m.x - (m.x - st.pan.x) * st.zoom / was, m.y - (m.y - st.pan.y) * st.zoom / was);
    }
    const float u = em * st.zoom;
    auto place = [&](ImVec2 p) { return ImVec2(corner.x + st.pan.x + p.x * u, corner.y + st.pan.y + p.y * u); };
    auto rowAt = [&](size_t b, size_t r) {
        return place(ImVec2(at[b].x, at[b].y + kHeadH + ((float)r + 0.5f) * kRowH));
    };

    if (selected != st.shown && selected >= 0 && selected < (int)boxes.size()) {
        st.shown = selected;
        const ImVec2 a(st.pan.x + at[selected].x * u, st.pan.y + at[selected].y * u);
        const ImVec2 b(a.x + kWide * u, a.y + tall(boxes[selected]) * u);
        if (b.x + u > room.x) st.pan.x -= b.x + u * 2.0f - room.x;
        else if (a.x < u) st.pan.x += u * 2.0f - a.x;
        if (a.y < u) st.pan.y += u * 2.0f - a.y;
        else if (b.y + u > room.y) st.pan.y -= std::min(b.y + u * 2.0f - room.y, a.y - u * 2.0f);
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImFont* font = ImGui::GetFont();
    const ImU32 dot = ImGui::GetColorU32(theme::wash(0.06f));
    const float grid = u * 2.0f;
    for (float x = std::fmod(st.pan.x, grid); x < room.x; x += grid)
        for (float y = std::fmod(st.pan.y, grid); y < room.y; y += grid)
            dl->AddRectFilled(ImVec2(corner.x + x, corner.y + y), ImVec2(corner.x + x + 1.5f, corner.y + y + 1.5f), dot);

    const ImU32 lineCol = ImGui::GetColorU32(sem.textDim), pickCol = ImGui::GetColorU32(sem.accent);
    int over = -1;  // the box under the mouse
    for (size_t i = 0; i < boxes.size(); ++i) {
        const ImVec2 a = place(at[i]), b(a.x + kWide * u, a.y + tall(boxes[i]) * u);
        if (io.MousePos.x >= a.x && io.MousePos.x < b.x && io.MousePos.y >= a.y && io.MousePos.y < b.y) over = (int)i;
    }
    // Lines under the boxes; those of the picked box, and to it, are bright.
    for (int bright = 0; bright < 2; ++bright)
        for (size_t i = 0; i < boxes.size(); ++i)
            for (size_t r = 0; r < boxes[i].rows.size(); ++r) {
                const Row& row = boxes[i].rows[r];
                if (row.to < 0 || row.to >= (int)boxes.size()) continue;
                if (col[row.to] <= col[i]) continue;  // back: only named, below
                const bool lit = (int)i == selected || row.to == selected;
                if (lit != (bright == 1)) continue;
                const ImVec2 from = rowAt(i, r), to = place(ImVec2(at[row.to].x, at[row.to].y + kHeadH * 0.5f));
                line(dl, ImVec2(from.x + kWide * u, from.y), to, lit ? pickCol : lineCol,
                     std::max(1.0f, u * (lit ? 0.14f : 0.09f)), row.sometimes, u);
            }

    // What is submitted first gets the mouse first: dots, boxes, the ground.
    ImGui::SetCursorPos(ImVec2(0, 0));
    for (size_t i = 0; i < boxes.size(); ++i) {
        const Box& box = boxes[i];
        const ImVec2 a = place(at[i]), size_(kWide * u, tall(box) * u), b(a.x + size_.x, a.y + size_.y);
        if (b.x < corner.x || b.y < corner.y || a.x > corner.x + room.x || a.y > corner.y + room.y) continue;
        const float round = u * 0.45f;
        const bool on = (int)i == selected;
        const ImVec4 head = box.tone == 1 ? sem.accentMuted : box.tone == 2 ? sem.ok : box.tone == 3 ? sem.danger : sem.surface;
        dl->AddRectFilled(ImVec2(a.x, a.y + u * 0.15f), ImVec2(b.x, b.y + u * 0.25f), IM_COL32(0, 0, 0, 60), round);
        dl->AddRectFilled(a, b, ImGui::GetColorU32(sem.surface), round);
        dl->AddRectFilled(a, ImVec2(b.x, a.y + kHeadH * u),
                          ImGui::GetColorU32(ImVec4(head.x, head.y, head.z, box.tone >= 1 ? 0.45f : 1.0f)), round,
                          box.rows.empty() ? ImDrawFlags_RoundCornersAll : ImDrawFlags_RoundCornersTop);
        dl->AddRectFilled(a, ImVec2(b.x, a.y + kHeadH * u), ImGui::GetColorU32(theme::wash(0.05f)), round,
                          box.rows.empty() ? ImDrawFlags_RoundCornersAll : ImDrawFlags_RoundCornersTop);
        float subW = 0.0f;
        const float small = u * 0.82f, pad = u * 0.7f;
        if (!box.sub.empty()) {
            subW = font->CalcTextSizeA(small, FLT_MAX, 0.0f, box.sub.c_str()).x;
            dl->AddText(font, small, ImVec2(b.x - pad - subW, a.y + (kHeadH * u - small) * 0.5f),
                        ImGui::GetColorU32(sem.textDim), box.sub.c_str());
        }
        float x = a.x + pad;
        if (box.bad || box.hint) {
            dl->AddCircleFilled(ImVec2(x + u * 0.2f, a.y + kHeadH * u * 0.5f), u * 0.25f,
                                ImGui::GetColorU32(box.bad ? sem.danger : sem.warn));
            x += u * 0.8f;
        }
        ellipsized(dl, font, u, ImVec2(x, a.y + (kHeadH * u - u) * 0.5f), b.x - pad - subW - x - (subW > 0 ? u * 0.5f : 0),
                   ImGui::GetColorU32(sem.text), box.label);
        for (size_t r = 0; r < box.rows.size(); ++r) {
            const Row& row = box.rows[r];
            const ImVec2 m = rowAt(i, r);
            const ImVec4& c = row.tone == 1 ? sem.textDim : row.tone == 2 ? sem.special : row.tone == 3 ? sem.accent : sem.text;
            const float s = u * 0.88f;
            if (row.tone == 3)
                dl->AddTriangleFilled(ImVec2(m.x + pad, m.y - s * 0.25f), ImVec2(m.x + pad + s * 0.35f, m.y),
                                      ImVec2(m.x + pad, m.y + s * 0.25f), ImGui::GetColorU32(sem.accent));
            const float in = pad + (row.tone == 3 ? u * 0.7f : 0.0f);
            ellipsized(dl, font, s, ImVec2(m.x + in, m.y - s * 0.55f), kWide * u - in - u * 1.3f,
                       ImGui::GetColorU32(row.tone == 3 ? sem.text : c), row.text);
            if (row.to == kNowhere) continue;
            const ImVec2 k(b.x, m.y);
            const float half = u * 0.42f;
            if (row.to >= 0 && row.to < (int)boxes.size() && col[row.to] <= col[i])
                ellipsized(dl, font, u * 0.8f, ImVec2(k.x + u * 0.8f, k.y - u * 0.42f), (kApart - 1.0f) * u,
                           on || row.to == selected ? pickCol : lineCol, "< " + boxes[row.to].label);
            ImGui::SetCursorScreenPos(ImVec2(k.x - half * 1.5f, k.y - half * 1.5f));
            const bool pulled = st.pullBox == (int)i && st.pullRow == (int)r;
            ImGui::InvisibleButton(("dot/" + box.label + "/" + std::to_string(r)).c_str(),
                                   ImVec2(half * 3.0f, half * 3.0f));
            const bool hot = ImGui::IsItemHovered() || pulled;
            if (ImGui::IsItemActivated()) st.pullBox = (int)i, st.pullRow = (int)r;
            if (ImGui::IsItemHovered() && st.pullBox < 0)
                ImGui::SetTooltip(row.to == kEnd ? "It is over after this.\nPull this onto a box to lead there instead."
                                  : row.to == kLost ? "It leads to something that isn't there.\nPull this onto a box."
                                                    : "Pull this onto another box to lead there,\nor onto the empty ground to end here.");
            const ImU32 col = ImGui::GetColorU32(row.to == kLost ? sem.danger : hot ? sem.accent : sem.textDim);
            if (row.to == kEnd && !hot) {  // a full stop
                dl->AddRectFilled(ImVec2(k.x - half * 0.7f, k.y - half * 0.7f), ImVec2(k.x + half * 0.7f, k.y + half * 0.7f), col, half * 0.2f);
            } else {
                dl->AddCircleFilled(k, half, ImGui::GetColorU32(sem.surface));
                dl->AddCircle(k, half, col, 0, std::max(1.0f, u * 0.12f));
                if (hot) dl->AddCircleFilled(k, half * 0.5f, col);
            }
        }
        const bool target = st.pullBox >= 0 && over == (int)i;
        dl->AddRect(a, b, on || target ? pickCol : ImGui::GetColorU32(sem.border), round, 0,
                    on || target ? std::max(1.5f, u * 0.14f) : 1.0f);
        ImGui::SetCursorScreenPos(a);
        if (ImGui::InvisibleButton(("box/" + box.label).c_str(), size_)) out.clicked = (int)i;
    }
    ImGui::SetCursorPos(ImVec2(0, 0));
    ImGui::InvisibleButton("ground", ImVec2(std::max(1.0f, room.x), std::max(1.0f, room.y)),
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
    if (ImGui::IsItemActive()) {
        st.pan.x += io.MouseDelta.x;
        st.pan.y += io.MouseDelta.y;
    }

    if (st.pullBox >= 0) {
        if (st.pullBox >= (int)boxes.size() || st.pullRow >= (int)boxes[st.pullBox].rows.size()) {
            st.pullBox = -1;
        } else {
            const ImVec2 from = rowAt((size_t)st.pullBox, (size_t)st.pullRow);
            const ImVec2 a(from.x + kWide * u, from.y);
            line(dl, a, io.MousePos, pickCol, std::max(1.5f, u * 0.14f), false, u);
            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                const float far = std::hypot(io.MousePos.x - a.x, io.MousePos.y - a.y);
                if (far > u) {
                    out.box = st.pullBox, out.row = st.pullRow;
                    out.to = over >= 0 ? over : kEnd;
                } else {
                    out.clicked = st.pullBox;
                }
                st.pullBox = st.pullRow = -1;
            }
        }
    }
    ImGui::EndChild();
    return out;
}

}  // namespace boxmap
