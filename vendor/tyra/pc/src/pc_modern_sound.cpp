// The mixer of pc_modern_sound.hpp.
// Licensed under Apache License 2.0
#include "pc_modern_sound.hpp"

#include <algorithm>
#include <cmath>

namespace Tyra::Platform::Modern::Sound {

namespace {
constexpr size_t kVoices = 64;
constexpr float kLoudness = 2.2F;  // the files are made quiet, with room above
constexpr float kLetGo = 0.4F;     // seconds after which a loop nobody asks for fades
constexpr double kLook = 0.15;     // seconds between looks for a wall
constexpr size_t kLongs[4] = {1433, 1789, 2203, 2621};  // delays of a place 25 m across
constexpr float kMostAcross = 45;
bool worldly(Group g) { return g == Group::Effects || g == Group::Nature || g == Group::Voices; }
}  // namespace

Mixer::Mixer() {
  voices_.reserve(kVoices);
  for (size_t k = 0; k < 4; k++) lines_[k].assign(static_cast<size_t>(static_cast<float>(kLongs[k]) * kMostAcross / 25) + 1, 0);
  fit(across_);
  words_.group = Group::Voices, words_.near = 3, words_.far = 30, words_.vary = 0;
}

void Mixer::set(std::map<std::string, Kind> all) {
  const std::lock_guard lock(busy_);
  voices_.clear(), last_.clear(), kinds_ = std::move(all);
}

void Mixer::add(const std::string& name, Kind kind) {
  const std::lock_guard lock(busy_);
  Kind& k = kinds_[name];
  std::erase_if(voices_, [&](const Voice& v) { return v.kind == &k; });
  last_.erase(&k), k = std::move(kind);
}

Mixer::Voice* Mixer::saying(const std::string& who) {
  const auto v = std::find_if(voices_.begin(), voices_.end(), [&](const Voice& q) { return !q.who.empty() && !q.stops && q.who == who; });
  return v == voices_.end() ? nullptr : &*v;
}

void Mixer::speak(const std::string& who, Words words, const double* at, float loud, bool asks) {
  if (who.empty() || !words || words->empty()) return quiet(who);
  const float wall = at && between ? std::clamp(between(at), 0.0F, 1.0F) : 0;
  const std::lock_guard lock(busy_);
  if (Voice* was = saying(who)) was->stops = true;
  Voice v;
  v.kind = &words_, v.who = who, v.words = std::move(words), v.loud = loud, v.wall = v.wallNow = wall, v.looked = clock_, v.asks = asks;
#if !defined(TYRA_PS3) && !defined(TYRA_XBOX360)
  v.take = v.words.get();
#endif
  if (at) v.placed = true, std::copy(at, at + 3, v.at.begin());
  // Words are never the ones to make room: it is whatever else there is.
  if (voices_.size() >= kVoices) {
    const auto other = std::find_if(voices_.begin(), voices_.end(), [](const Voice& q) { return q.who.empty() && q.key.empty(); });
    if (other == voices_.end()) return;
    voices_.erase(other);
  }
  voices_.push_back(std::move(v));
  if (heard) heard("words of " + who, loud);
}
void Mixer::speaker(const std::string& who, const double at[3]) {
  std::unique_lock lock(busy_);
  Voice* v = saying(who);
  if (!v) return;
  std::copy(at, at + 3, v->at.begin()), v->placed = true;
  if (!between || clock_ - v->looked < kLook) return;
  v->looked = clock_;
  lock.unlock();
  const float wall = std::clamp(between(at), 0.0F, 1.0F);
  lock.lock();
  if ((v = saying(who))) v->wall = wall;
}
void Mixer::quiet(const std::string& who) {
  const std::lock_guard lock(busy_);
  if (Voice* v = saying(who)) v->stops = true;
}
double Mixer::speaking(const std::string& who) const {
  const std::lock_guard lock(busy_);
  const Voice* v = saying(who);
  return v ? std::max(0.0, static_cast<double>(v->size()) - v->from) / kRate : 0;
}
float Mixer::mouth(const std::string& who) const {
  const std::lock_guard lock(busy_);
  const Voice* v = saying(who);
  return v && !held_ ? v->mouth : 0;
}
void Mixer::hold(bool on) {
  const std::lock_guard lock(busy_);
  held_ = on;
}

// The delays as long as the place is wide. What still rang is gone, so it is
// only called when nothing does.
void Mixer::fit(float across) {
  acrossNow_ = across;
  for (size_t k = 0; k < 4; k++) long_[k] = static_cast<size_t>(static_cast<float>(kLongs[k]) * across / 25), head_[k] = 0, damp_[k] = 0, std::fill(lines_[k].begin(), lines_[k].end(), 0.0F);
}

Mixer::Aim Mixer::aim(const Voice& v) const {
  const float all = v.loud * v.kind->loud * volume_[static_cast<size_t>(v.kind->group)] * volume_.back() * kLoudness * (v.kind->group == Group::Music ? 1 - 0.5F * aside_ : v.kind->group == Group::Nature ? 1 - 0.25F * aside_ : 1);
  Aim a;
  const bool inWorld = worldly(v.kind->group);
  const float wet = inWorld ? underNow_ : 0;
  a.open = v.open * (1 - 0.9F * wet);
  if (!v.placed) {
    const float turn = (v.side + 1) * 0.785398F;
    return a.left = all * std::cos(turn) * 1.41421F, a.right = all * std::sin(turn) * 1.41421F, a;
  }
  const double x = v.at[0] - ear_[0], y = v.at[1] - ear_[1], z = v.at[2] - ear_[2];
  const auto off = static_cast<float>(std::sqrt(x * x + y * y + z * z)), n = v.kind->near, f = v.kind->far;
  if (off >= f) return a;
  const float edge = 1 - off / f, g = all * (off <= n ? 1 : n / off) * std::min(1.0F, edge * edge * 3) * (1 - 0.55F * v.wallNow) * (1 - 0.35F * wet);
  // Beside the ear it is in one of them; close by, the head turns it less.
  const float side = off < 0.05F ? 0 : static_cast<float>(x * right_[0] + z * right_[1]) / off * std::min(1.0F, off / 1.5F) * 0.85F;
  const float turn = (side + 1) * 0.785398F;
  a.left = g * std::cos(turn) * 1.41421F, a.right = g * std::sin(turn) * 1.41421F;
  a.open = std::max(0.03F, a.open * (1 - 0.9F * v.wallNow) * std::max(0.06F, std::exp(-1.6F * std::max(0.0F, off - n) / f)));
  return a;
}

bool Mixer::play(const std::string& name, const double* at, const Way& way) {
  const float wall = at && between ? std::clamp(between(at), 0.0F, 1.0F) : 0;
  const std::lock_guard lock(busy_);
  const auto k = kinds_.find(name);
  if (k == kinds_.end()) return false;
  const Kind& kind = k->second;
  auto& [when, take] = last_.try_emplace(&kind, -1e9, kind.takes.size()).first->second;
  if (clock_ - when < kind.rest) return false;
  const auto dice = [&] { return static_cast<float>(dice_()) / static_cast<float>(std::minstd_rand::max()) * 2 - 1; };
  Voice v;
  v.kind = &kind, v.loud = way.loud * (1 + kind.vary * 1.5F * dice()), v.pitch = way.pitch * (1 + kind.vary * dice());
  v.wall = v.wallNow = wall, v.side = std::clamp(way.side, -1.0F, 1.0F), v.wait = static_cast<int>(way.wait * kRate);
  if (at) v.placed = true, std::copy(at, at + 3, v.at.begin());
  const Aim a = aim(v);
  if (std::max(a.left, a.right) < 1e-4F) return false;
  if (voices_.size() >= kVoices) {  // the quietest makes room, if this is louder
    // One that hasn't begun yet is as loud as it will be.
    const auto size = [&](const Voice& p) {
      if (!p.who.empty()) return 1e9F;  // nobody is cut short by a noise
      const Aim b = p.fresh ? aim(p) : Aim{p.gain[0], p.gain[1], 1};
      return b.left + b.right;
    };
    const auto least = std::min_element(voices_.begin(), voices_.end(), [&](const Voice& p, const Voice& q) { return size(p) < size(q); });
    if (size(*least) >= a.left + a.right) return false;
    voices_.erase(least);
  }
  size_t next = dice_() % kind.takes.size();
  if (next == take && kind.takes.size() > 1) next = (next + 1) % kind.takes.size();
  when = clock_, take = next, v.take = &kind.takes[next];
  voices_.push_back(std::move(v));
  if (heard) heard(name, std::max(a.left, a.right));
  return true;
}

void Mixer::keep(const std::string& key, const std::string& name, float loud, const double* at, float pitch, float open) {
  std::unique_lock lock(busy_);
  const auto find = [&] { return std::find_if(voices_.begin(), voices_.end(), [&](const Voice& q) { return q.key == key; }); };
  auto v = find();
  float wall = v == voices_.end() ? 0 : v->wall;
  const bool look = at && between && (v == voices_.end() || clock_ - v->looked > kLook);
  if (look) {  // the sound card needn't wait for the answer
    lock.unlock();
    wall = std::clamp(between(at), 0.0F, 1.0F);
    lock.lock(), v = find();
  }
  if (v == voices_.end()) {
    const auto k = kinds_.find(name);
    if (k == kinds_.end() || loud < 0.005F || voices_.size() >= kVoices) return;
    Voice one;
    one.kind = &k->second, one.key = key, one.take = &k->second.takes[0], one.loud = loud, one.placed = at != nullptr, one.wallNow = wall;
    if (at) std::copy(at, at + 3, one.at.begin());
    if (const Aim a = aim(one); std::max(a.left, a.right) < 1e-4F) return;
    one.fresh = false;  // it fades in
    one.from = static_cast<double>(dice_() % one.size());  // so two of a kind don't go in step
    voices_.push_back(std::move(one)), v = voices_.end() - 1;
    if (heard) heard(name, loud);
  }
  if (look) v->looked = clock_;
  v->asked = 0, v->loud = loud, v->pitch = pitch, v->placed = at != nullptr, v->wall = wall, v->open = std::clamp(open, 0.03F, 1.0F);
  if (at) std::copy(at, at + 3, v->at.begin());
}

void Mixer::ear(const double at[3], float rightX, float rightZ) {
  const std::lock_guard lock(busy_);
  std::copy(at, at + 3, ear_.begin()), right_[0] = rightX, right_[1] = rightZ;
}
void Mixer::ring(float how, float across) {
  const std::lock_guard lock(busy_);
  ring_ = std::clamp(how, 0.0F, 1.0F), across_ = std::clamp(across, 4.0F, kMostAcross);
}
void Mixer::under(float how) {
  const std::lock_guard lock(busy_);
  under_ = std::clamp(how, 0.0F, 1.0F);
}
void Mixer::volume(Group g, float v) {
  const std::lock_guard lock(busy_);
  volume_[static_cast<size_t>(g)] = std::clamp(v, 0.0F, 1.0F);
}
void Mixer::hush() {
  const std::lock_guard lock(busy_);
  voices_.clear();
}
int Mixer::playing() const {
  const std::lock_guard lock(busy_);
  return static_cast<int>(voices_.size());
}

// Four delays that feed each other, each duller every time round.
void Mixer::echo(float in, float& left, float& right) {
  float d[4];
  for (size_t k = 0; k < 4; k++) d[k] = lines_[k][head_[k]];
  const float half = (d[0] + d[1] + d[2] + d[3]) * 0.5F, back = 0.62F + 0.26F * ringNow_;
  for (size_t k = 0; k < 4; k++) {
    damp_[k] += (d[k] - half - damp_[k]) * 0.45F;
    lines_[k][head_[k]] = in + damp_[k] * back;
    if (++head_[k] >= long_[k]) head_[k] = 0;
  }
  left = d[0] - d[2], right = d[1] - d[3];
}

#if defined(TYRA_PS3) || defined(TYRA_XBOX360)
Take::Take(const std::vector<float>& sound) : in(std::make_shared<Inside>()) {
  auto all = std::make_shared<std::vector<int16_t>>(sound.size());
  std::transform(sound.begin(), sound.end(), all->begin(), [](float x) { return static_cast<int16_t>(std::clamp(x * 32768.0F, -32768.0F, 32767.0F)); });
  in->frames = all->size(), in->open = std::move(all);
}
namespace {
constexpr float kLong = 6;  // seconds: longer ones are unpacked as they are heard
}
/** Unpacks some more of whatever long sound has room for it. */
void Mixer::pour(std::unique_lock<std::mutex>& lock) {
  constexpr size_t kPiece = 4096;
  std::array<int16_t, kPiece> some;
  for (bool more = true; more && !over_;) {
    more = false;
    std::erase_if(flows_, [](const auto& f) { return f.expired(); });
    for (size_t k = 0; k < flows_.size() && !over_; k++) {
      const auto f = flows_[k].lock();
      if (!f || f->done || f->got - f->heard + kPiece > Flow::kRoom) continue;
      lock.unlock();  // only this thread touches the file
      if (!f->file) {
        f->file = std::make_unique<OggReader>(f->take->packed);
        if (f->got) f->file->from(f->got);
      }
      size_t n = f->file->read(some.data(), kPiece);
      if (!n && f->loops && f->file->size()) f->file->from(0), n = f->file->read(some.data(), kPiece);
      lock.lock();
      if (!n) f->done = true;
      for (size_t q = 0; q < n; q++) f->next[(f->got + q) % Flow::kRoom] = some[q];
      f->got += n, more = true;
    }
  }
}
bool Mixer::opened(Voice& v) {
  if (v.data || v.flow) return true;
  const auto& t = v.take->in;
  if (!t->open && t->frames > static_cast<size_t>(kLong * kRate)) {
    v.flow = std::make_shared<Flow>(t, static_cast<size_t>(v.from)), v.flow->loops = !v.key.empty();
    flows_.push_back(v.flow), thirsty_ = true;
    if (!unpacker_.joinable()) unpacker_ = std::thread([this] { unpacking(); });
    return news_.notify_one(), true;
  }
  if (t->open) return v.data = t->open, t->heard = clock_, true;
  if (t->asked) return false;
  t->asked = true, wanted_.push_back(t);
  if (!unpacker_.joinable()) unpacker_ = std::thread([this] { unpacking(); });
  news_.notify_one();
  return false;
}
void Mixer::unpacking() {
  std::unique_lock lock(busy_);
  for (;;) {
    news_.wait(lock, [this] { return over_ || !wanted_.empty() || thirsty_; });
    if (over_) return;
    if (thirsty_) {
      thirsty_ = false, pour(lock);
      continue;
    }
    const auto t = wanted_.front();
    wanted_.erase(wanted_.begin());
    lock.unlock();
    auto all = std::make_shared<std::vector<int16_t>>(unpackOgg(t->packed));
    if (all->empty()) std::this_thread::sleep_for(std::chrono::milliseconds(200));  // no room now: asked for again, silent until then
    lock.lock();
    t->asked = false, t->heard = clock_;
    if (!all->empty()) t->frames = all->size(), t->open = std::move(all);
    // Whatever was heard longest ago goes, unless it still sounds.
    for (;;) {
      size_t bytes = 0;
      Take::Inside* oldest = nullptr;
      for (const auto& [name, kind] : kinds_)
        for (const Take& q : kind.takes) {
          if (!q.in || q.in->packed.empty() || !q.in->open) continue;
          bytes += q.in->open->size() * sizeof(int16_t);
          if (q.in->open.use_count() == 1 && q.in != t && (!oldest || q.in->heard < oldest->heard)) oldest = q.in.get();
        }
      if (bytes <= mostOpen || !oldest) break;
      oldest->open.reset();
    }
  }
}
Mixer::~Mixer() {
  {
    const std::lock_guard lock(busy_);
    over_ = true;
  }
  news_.notify_one();
  if (unpacker_.joinable()) unpacker_.join();
}
#endif

void Mixer::render(float* out, int frames) {
  const std::lock_guard lock(busy_);
  std::fill(out, out + 2 * frames, 0.0F);
  static thread_local std::vector<float> wet;
  wet.assign(static_cast<size_t>(frames), 0.0F);
  const float seconds = static_cast<float>(frames) / kRate;
  clock_ += seconds;
  underNow_ += (under_ - underNow_) * std::min(1.0F, seconds * 12);
  const bool words = !held_ && std::any_of(voices_.begin(), voices_.end(), [](const Voice& v) { return !v.who.empty() && !v.stops && v.asks && v.gain[0] + v.gain[1] > 0.02F; });
  aside_ += ((words ? 1.0F : 0.0F) - aside_) * std::min(1.0F, seconds * (words ? 6.0F : 1.5F));
  for (Voice& v : voices_) {
    if (held_ && !v.who.empty() && !v.stops) continue;
    v.asked += seconds;
    const int late = std::min(v.wait, frames);  // it hasn't begun yet
    v.wait -= late;
    if (late == frames) continue;
    v.wallNow += (v.wall - v.wallNow) * std::min(1.0F, seconds * 6);
    Aim a = aim(v);
    if (!v.key.empty() && v.asked > kLetGo) a.left = a.right = 0;
    if (v.stops) a.left = a.right = 0;
    if (v.fresh) v.gain[0] = a.left, v.gain[1] = a.right, v.fresh = false;
    // A loop comes and goes over half a second, the rest follow their place.
    const float slow = std::min(1.0F, seconds * (v.key.empty() ? 30.0F : 5.0F));
    const float to[2] = {v.gain[0] + (a.left - v.gain[0]) * slow, v.gain[1] + (a.right - v.gain[1]) * slow};
    const float step[2] = {(to[0] - v.gain[0]) / static_cast<float>(frames), (to[1] - v.gain[1]) / static_cast<float>(frames)};
#if defined(TYRA_PS3) || defined(TYRA_XBOX360)
    if (!v.words && !opened(v)) continue;  // it starts as soon as it is unpacked
    struct {
      const float* words;
      const int16_t* take;
      size_t many;
      Flow* flow;
      size_t size() const { return many; }
      float operator[](size_t k) const { return words ? words[k] : static_cast<float>(flow ? flow->next[(flow->round * many + k) % Flow::kRoom] : take[k]) / 32768.0F; }
    } const s{v.words ? v.words->data() : nullptr, v.words || v.flow ? nullptr : v.data->data(), v.words ? v.words->size() : v.flow ? v.take->in->frames : v.data->size(), v.words ? nullptr : v.flow.get()};
    if (s.flow) {
      Flow& f = *s.flow;
      if (!s.many) continue;
      f.heard = f.round * s.many + static_cast<size_t>(v.from);
      if (f.got - f.heard < Flow::kRoom / 2 && !f.done) thirsty_ = true, news_.notify_one();
      if (!f.done && f.got < f.heard + static_cast<size_t>(static_cast<double>(frames) * v.pitch) + 2) continue;  // not ready: a gap, not noise
    }
#else
    const auto& s = *v.take;
#endif
    const auto size = static_cast<double>(s.size());
    const bool inWorld = worldly(v.kind->group);
    float loudest = 0;
    const auto first = [&] {  // a long sound's beginning comes round after its end
#if defined(TYRA_PS3) || defined(TYRA_XBOX360)
      if (s.flow) return static_cast<float>(s.flow->next[(s.flow->round + 1) * s.many % Flow::kRoom]) / 32768.0F;
#endif
      return s[0];
    };
    for (int k = late; k < frames; k++) {
      if (v.from >= size) {
        if (v.key.empty()) break;
        v.from -= size;
#if defined(TYRA_PS3) || defined(TYRA_XBOX360)
        if (s.flow) s.flow->round++;
#endif
      }
      const auto i = static_cast<size_t>(v.from);
      const float part = static_cast<float>(v.from - static_cast<double>(i)), next = i + 1 < s.size() ? s[i + 1] : v.key.empty() ? 0 : first();
      const float x = s[i] + (next - s[i]) * part;
      v.dull[0] += (x - v.dull[0]) * a.open, v.dull[1] += (v.dull[0] - v.dull[1]) * std::min(1.0F, a.open * 1.6F);
      loudest = std::max(loudest, std::fabs(x));
      v.gain[0] += step[0], v.gain[1] += step[1];
      out[2 * k] += v.dull[1] * v.gain[0], out[2 * k + 1] += v.dull[1] * v.gain[1];
      if (inWorld) wet[static_cast<size_t>(k)] += v.dull[1] * (v.gain[0] + v.gain[1]) * 0.5F;
      v.from += v.pitch;
    }
    v.mouth += (std::min(1.0F, loudest * 2.5F) - v.mouth) * std::min(1.0F, seconds * 25);
  }
  std::erase_if(voices_, [](const Voice& v) { return v.stops && v.gain[0] + v.gain[1] < 1e-3F ? true : v.key.empty() ? v.from >= static_cast<double>(v.size()) : v.asked > kLetGo && v.gain[0] + v.gain[1] < 2e-4F; });
  // Another size of room: the old one stops ringing first.
  const bool other = std::fabs(across_ - acrossNow_) > 0.15F * acrossNow_;
  if (other && ringNow_ < 0.015F) fit(across_);
  for (int k = 0; k < frames; k++) {
    ringNow_ += ((other ? 0 : ring_) - ringNow_) * (other ? 0.0003F : 0.0001F);
    float l = 0, r = 0;
    echo(wet[static_cast<size_t>(k)] * 0.35F, l, r);
    for (int e = 0; e < 2; e++) {
      float x = out[2 * k + e] + (e ? r : l) * ringNow_ * 0.55F;
      if (const float size = std::fabs(x); size > 0.7F) x = std::copysign(0.7F + 0.28F * std::tanh((size - 0.7F) / 0.28F), x);
      out[2 * k + e] = x;
    }
  }
}

}  // namespace Tyra::Platform::Modern::Sound
