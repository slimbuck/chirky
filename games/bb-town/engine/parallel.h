// The main thread and two helpers claim disjoint chunks. Scenery starts
// before JS finishes the poses. Once the dynamic pools and palette are
// stable, any available helper may also build live chunks. Draw order
// still follows the original pool order, independent of worker completion.
struct TownJobs {
  vector<Chunk*> chunks;
  atomic<size_t> next{0};
  vector<Chunk*> live;
  atomic<size_t> nextLive{0};
  mutex lock;
  condition_variable gate;
  // abandoned: the frame's live geometry is never coming, because the game
  // is being unloaded part-way through a frame.
  bool ready=false, abandoned=false;
  void actors(unsigned char *hidden){
    for(;;){
      size_t i=nextLive.fetch_add(1,memory_order_relaxed);
      if(i>=live.size()) break;
      live[i]->select(hidden);
    }
  }
  void publish(unsigned char *hidden){
    live.clear();
    for(auto &pool:pools[0])for(unsigned j=0;j<pool.used;j++)live.push_back(&pool.chunks[j]);
    nextLive.store(0);
    {
      lock_guard<mutex> g(lock);
      ready=true;
    }
    gate.notify_all();
    // The caller starts with live geometry, then helps finish scenery.
    actors(hidden);
  }
  void reset(){
    // Both helpers joined the previous frame before reset.
    ready=false;
    if(chunks.empty()){
      for(auto &pool:pools[1])for(unsigned j=0;j<pool.used;j++)chunks.push_back(&pool.chunks[j]);
      // The order of selection is independent of submission order.
      sort(chunks.begin(),chunks.end(),[](Chunk*a,Chunk*b){return a->capacity+a->sourceVertices > b->capacity+b->sourceVertices;});
    }
    next.store(0);
  }
  void process(unsigned char *hidden){
    for(;;){
      size_t i=next.fetch_add(1,memory_order_relaxed);
      if(i>=chunks.size())break;
      chunks[i]->select(hidden);
    }
    unique_lock<mutex> g(lock);
    gate.wait(g,[&]{return ready || abandoned;});
    if(abandoned)return;
    g.unlock();
    actors(hidden);
  }
};
#ifdef __EMSCRIPTEN__
// One thread: the caller selects everything itself in TownJobs::process.
class TownVisibility {
public:
  explicit TownVisibility(TownJobs &) {}
  void begin(unsigned char *) {}
  void joinFrame() {}
};
#else
class TownVisibility {
  TownJobs &jobs;
  std::mutex mutex;
  condition_variable gate;
  unsigned char *work = nullptr;
  float *uniforms = nullptr;
  bool stopping = false;
  thread helper;
  void run() {
    unique_lock<std::mutex> guard(mutex);
    for (;;) {
      gate.wait(guard, [&] { return work || stopping; });
      if (stopping)
        return;
      u = uniforms;
      guard.unlock();
      jobs.process(work);
      guard.lock();
      work = nullptr;
      gate.notify_one();
    }
  }

public:
  explicit TownVisibility(TownJobs &j) : jobs(j), helper([this] { run(); }) {}
  void begin(unsigned char *hidden) {
    lock_guard<std::mutex> guard(mutex);
    uniforms = u;
    work = hidden;
    gate.notify_one();
  }
  void joinFrame() {
    unique_lock<std::mutex> guard(mutex);
    gate.wait(guard, [&] { return work == nullptr; });
  }
  ~TownVisibility() {
    // A helper part-way through a frame is waiting for the rest of it.
    {
      lock_guard<std::mutex> guard(jobs.lock);
      jobs.abandoned = true;
    }
    jobs.gate.notify_all();
    {
      lock_guard<std::mutex> guard(mutex);
      stopping = true;
      gate.notify_one();
    }
    helper.join();
  }
};
#endif
