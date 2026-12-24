// Exercise actual map paths and interaction choices, independently of picture hashes.
#include <cassert>
namespace bb { namespace {
// A closed solid has two triangles at each geometric edge. Use position
// rather than vertex id because the faces have different shading normals.
static void checkFenceMesh() {
  const Shape &post = meshNamed("soft");
  using Point3 = std::array<double,3>;
  auto position = [](uint32_t index) {
    size_t i = 6 * index;
    return Point3{vertices[i],vertices[i+1],vertices[i+2]};
  };
  assert(post.nLow == 36);
  for (auto [start, count] : {std::pair{post.start,post.count}, std::pair{post.low,post.nLow}}) {
    std::map<std::pair<Point3,Point3>,int> edges;
    for (int i=start; i<start+count; i+=3) for (int j=0; j<3; ++j) {
      auto a = position(indices[i+j]), b = position(indices[i+(j+1)%3]);
      assert(a != b);
      if (b < a) std::swap(a,b);
      ++edges[{a,b}];
    }
    for (const auto &edge : edges) assert(edge.second == 2);
  }
}
void checkOuting() {
  checkFenceMesh();
  auto walk = [](Spot destination) {
    navigate(destination);
    for (int i = 0; !route.empty() && i < 1500; ++i) simulate(1./60);
    if (dist(hero,destination) > .8) {
      fprintf(stderr,"Cannot reach %s from %.2f, %.2f\n",destination.name.c_str(),hero.x,hero.z);
      abort();
    }
    assert(clear(hero.x, hero.z, .38));
  };
  auto stopAt = [&](const Text &name) {
    openPanel("map");
    for (auto &row : menuRows()) if (row.label == name && row.walk) {
      closePanel();
      walk(*row.walk);
      return;
    }
    abort();
  };
  assert(world->vox.size()==townTileBytes*3);
  assert(world->vox[townVoxel(-37,4,1,true)+3]);
  assert(world->vox[townVoxel(-5,7,-61,true)+3]);
  stopAt("Clock church");
  stopAt("Brook trail");
  assert(!clear(1,-39,.38) && !clear(-5,-63,.38));
  stopAt("Lair");
  assert(nearest() && nearest()->label=="Read warning");
  stage=7;armour=3;
  uiAct();
  assert(battle);
  const Json saved = progress();
  leaveBattle();
  assert(saved["hero"][0].n == hero.x && saved["hero"][1].n == hero.z);
  assert(load(saved) && dist(hero,special.cave)<1 && stage==7 && armour==3);
  assert(world==exterior && clear(hero.x,hero.z,.38));
  assert(dist(hero,special.cave)<1);
  stopAt("High Street");
  stage=0;armour=0;
  for (const auto &b : places) {
    stopAt(b.name);
    if (!nearest() || nearest()->label != "Enter " + b.name) {
      fprintf(stderr,"At %s got %s\n", b.name.c_str(),nearest() ? nearest()->label.c_str() : "nothing");
      abort();
    }
    uiAct();
    assert(indoor == &b);
    if (b.price) {
      walk(Spot(0,1));
      assert(startsWith(nearest()->label,"Buy "));
      purse.money = 0;
      uiAct();
      assert(!purse.food.count(b.id) && !ownsTool(b));
      purse.money = b.price;
      uiAct();
      assert(!purse.money);
      if (b.tool.empty()) assert(purse.food.at(b.id) == 1);
      else {
        assert(ownsTool(b) && !purse.food.count(b.id));
        auto tools = purse.tools;
        purse.money = b.price;
        uiAct();
        assert(purse.money == b.price && purse.tools == tools);
      }
    }
    walk(Spot(0,-2.42));
    assert(nearest()->label == "Pick up postcard");
    walk(Spot(0,4));
    uiAct();
    assert(!indoor);
  }
  stopAt("High Street");
  stopAt(park.name);
  stopAt("Swings");
  assert(!playtime.active());
  uiAct();
  assert(playtime.seat == 0);
  playgroundInput(16);
  assert(!playtime.kicks);
  int before = purse.money;
  for (int i=0; i<300; i++) {
    simulate(1./60);
    if (playtime.ready()) playgroundInput(16);
  }
  assert(playtime.kicks == 4 && purse.money == before+1);
  double height = playtime.height;
  for (int i=0; i<240; i++) simulate(1./60);
  assert(playtime.height < height*.5);
  playgroundInput(32);
  walk(Spot(swingSeat(1).x,park.z-1.25));
  uiAct();
  assert(playtime.seat == 1);
  playgroundInput(32);
  stopAt("Roundabout");
  uiAct();
  assert(playtime.spinning() && !playtime.speed);
  before = purse.money;
  for (int i=0; i<360; i++) {
    if (!(i%10)) playgroundInput(16);
    simulate(1./60);
  }
  assert(purse.money > before && playtime.speed <= 5.4);
  for (int i=0; i<300; i++) simulate(1./60);
  assert(playtime.speed < .2);
  playgroundInput(32);
  assert(!playtime.active());
  stopAt("Picnic blanket");
  auto n = purse.food.size();
  uiAct();
  assert(purse.food.size()+1 == n);
  walk(Spot(coins[0].x,coins[0].z));
  collectCoin();
  assert(includes(purse.found,coins[0].id));
  assert(includes(purse.tools,Text("paint-set")));
  assert(includes(purse.tools,Text("ukulele")));
  Json stored = progress();
  Purse first = purse;
  assert(load(fresh));
  assert(!purse.money && purse.food.empty() && purse.found.empty() && purse.tools.empty());
  Json legacy = fresh;
  // A player saved in the previous shop with two snacks and its postcard.
  for (Text &key : legacy.names) if (key == "tools") key = "unused";
  legacy.set("indoor", "butcher").set("money", 1)
        .set("basket", Json::record().set("butcher", 2))
        .set("cards", Json::list().push("butcher"));
  assert(load(legacy) && resumeIndoor && resumeIndoor->id == "paintbox");
  assert(includes(cards, resumeIndoor->id) && purse.money == 7 && purse.food.empty());
  Json upgraded = play_record(resumeIndoor);
  assert(load(upgraded) && purse.money == 7 && purse.tools.empty());
  Json cafe = fresh;
  cafe.set("indoor", "cafe").set("basket", Json::record().set("cafe", 1).set("greens", 2))
      .set("cards", Json::list().push("cafe")).set("tools", Json::list().push("paint-set"));
  assert(load(cafe) && resumeIndoor && resumeIndoor->id == "music");
  assert(includes(cards, resumeIndoor->id) && purse.money == 3 && purse.food.at("greens") == 2);
  assert(!ownsTool(*resumeIndoor) && includes(purse.tools,Text("paint-set")));
  Json blocked = stored;
  blocked.set("hero", Json::list().push(spinner().x).push(park.z).push(0));
  assert(load(blocked) && clear(hero.x, hero.z, .38));
  assert(load(stored));
  collectCoin();
  assert(purse.tools == first.tools);
  assert(purse.food == first.food && purse.money == first.money && purse.found == first.found);
  puts("Shop doors, postcards, purchases, park rides, picnic and saved purse passed");
}
} }
