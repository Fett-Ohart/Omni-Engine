// TyraX PS3 target: does the C++ library's threading, and its way with files,
// work on this console? Prints one line a check, with what is expected
// (docs/ps3-target.md). Nothing is drawn.
#include <thread>
#include <future>
#include <mutex>
#include <condition_variable>
#include <shared_mutex>
#include <vector>
#include <deque>
#include <cstdio>
#include <atomic>
#include <chrono>
#include <string>
#include <filesystem>
#include <fstream>
#include <stdexcept>
struct Slow{Slow(){std::this_thread::sleep_for(std::chrono::milliseconds(30));n++;} static std::atomic<int> n;}; std::atomic<int> Slow::n{0};
struct Bye{~Bye(){byes++;} int x=0; static std::atomic<int> byes;}; std::atomic<int> Bye::byes{0};
int main(){
  auto T=[]{return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();};
  std::mutex m; long sum=0; std::vector<std::thread> t;
  for(int i=0;i<6;i++) t.emplace_back([&]{thread_local Bye b; b.x=1; static Slow s; for(int k=0;k<20000;k++){std::lock_guard g(m);sum++;}
     for(int k=0;k<200;k++) try{ throw std::runtime_error(std::to_string(k)); }catch(std::exception&e){ if(e.what()!=std::to_string(k)) printf("BAD\n"); }});
  for(auto&x:t)x.join(); printf("T sum %ld want 120000, slow %d want 1, byes %d want 6\n",sum,(int)Slow::n,(int)Bye::byes);
  auto f=std::async(std::launch::async,[]{std::this_thread::sleep_for(std::chrono::milliseconds(50));return std::string("ok");});
  bool early=f.wait_for(std::chrono::milliseconds(5))==std::future_status::ready; std::string got=f.get(); printf("T future %s early %d\n",got.c_str(),early);
  auto g=std::async(std::launch::async,[]()->int{throw std::runtime_error("thrown");}); try{g.get();}catch(std::exception&e){printf("T exception %s\n",e.what());}
  for(int us:{1000,20000}){double t0=T(); std::this_thread::sleep_for(std::chrono::microseconds(us)); double t1=T(); std::unique_lock l(m); std::condition_variable never; never.wait_for(l,std::chrono::microseconds(us)); printf("T %d us: slept %.0f, waited %.0f\n",us,(t1-t0)*1e6,(T()-t1)*1e6);}
  std::condition_variable cv; std::deque<int> q; long total=0; bool end=false;
  std::thread w([&]{for(;;){std::unique_lock l(m);cv.wait(l,[&]{return end||!q.empty();}); if(q.empty())return; total+=q.front();q.pop_front();}});
  for(int i=1;i<=5000;i++){{std::lock_guard l(m);q.push_back(i);}cv.notify_one();} {std::lock_guard l(m);end=true;}cv.notify_all();w.join(); printf("T queue %ld want 12502500\n",total);
  std::vector<std::future<int>> many; for(int i=0;i<20;i++) many.push_back(std::async(std::launch::async,[i]{return i;})); int s=0; for(auto&x:many)s+=x.get(); printf("T many %d want 190\n",s);
  std::once_flag o; int c=0; for(int i=0;i<3;i++)std::call_once(o,[&]{c++;}); printf("T once %d\n",c);
  std::shared_mutex sm; {std::shared_lock a(sm);} {std::unique_lock b(sm);} std::recursive_mutex r; r.lock();r.lock();r.unlock();r.unlock();
  double a=T(); for(int i=0;i<100000;i++){m.lock();m.unlock();} printf("T lock %.0f ns\n",(T()-a)*1e4);
  {  // memory: large pieces have pages of their own (src/ps3_large.cpp)
    std::atomic<int> wrong{0}; std::vector<std::thread> users;
    for(int i=0;i<4;i++) users.emplace_back([&,i]{ unsigned r=i+1; struct P{unsigned* p=nullptr; size_t n=0; unsigned v=0;}; P have[8];
      for(int k=0;k<600;k++){ P& h=have[(r=r*1103515245U+12345U)>>16&7]; const size_t n=((r>>8)%5?(r>>4)%3000:(r>>4)%1500000)/4+1; const bool grow=h.p&&(r>>20&1);
        for(size_t j=0;j<h.n;j+=97) if(h.p[j]!=h.v+j) wrong++;
        if(grow){ h.p=static_cast<unsigned*>(std::realloc(h.p,n*4)); for(size_t j=0;j<std::min(n,h.n);j+=97) if(h.p[j]!=h.v+j) wrong++; }
        else { std::free(h.p); h.p=static_cast<unsigned*>(k%3?std::malloc(n*4):std::calloc(n,4)); if(k%3==0) for(size_t j=0;j<n;j+=97) if(h.p[j]) wrong++; }
        if(!h.p){ wrong++; h.n=0; continue; } h.n=n; h.v=r; for(size_t j=0;j<n;j++) h.p[j]=h.v+j; }
      for(P& h:have) std::free(h.p); });
    for(auto& u:users) u.join(); printf("T memory: %d wrong want 0\n",(int)wrong);
    std::vector<void*> big, small; size_t mb=0;
    while(void* p=std::malloc(3<<20)){ big.push_back(p), mb+=3; for(int k=0;k<4;k++) small.push_back(std::malloc(1000)); }
    for(void* p:big) std::free(p); void* whole=std::malloc((mb-6)<<20); printf("T memory: %d MB in pieces of 3, then %d MB in one: %s\n",(int)mb,(int)mb-6,whole?"yes":"no");
    std::free(whole); for(void* p:small) std::free(p);
  }
  namespace fs=std::filesystem; std::error_code e;
  std::string at="/app_home/tree"; fs::create_directories(at+"/a/b",e); printf("T mkdirs %s\n",e.message().c_str());
  std::ofstream(at+"/a/x.txt")<<"hello"; printf("T size %d exists %d\n",(int)fs::file_size(at+"/a/x.txt",e),(int)fs::exists(at+"/a/x.txt",e));
  for(auto&d:fs::recursive_directory_iterator(at,e)) printf("T entry %s dir %d\n",d.path().c_str(),(int)d.is_directory()); printf("T iter %s\n",e.message().c_str());
  fs::rename(at+"/a/x.txt",at+"/a/y.txt",e); printf("T rename %s\n",e.message().c_str());
  auto wt=fs::last_write_time(at+"/a/y.txt",e); printf("T time %lld %s\n",(long long)wt.time_since_epoch().count(),e.message().c_str());
  printf("T absolute %s\n",fs::absolute("abc",e).c_str());
  printf("T remove %d %s\n",(int)fs::remove_all(at,e),e.message().c_str()); printf("T end\n"); fflush(stdout); return 0; }
