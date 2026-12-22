// The story: the counting puzzles and who asks them, Ember's lines, the
// neighbourhood's buildings, Pip and the residents, the quests and what is
// said at each, the bikes and cars, and each room's postcard. Every line of
// speech is the key its recording is looked up by: change one and its voice
// is lost.
#pragma once
#include "model.h"

namespace bb { namespace {

// Story beats are keyed by the line that cues them. The same data drives
// the voiced request, the picture, the counting helper and the solution.
const std::vector<Puzzle> wishes = {
  {
    "fill",
    "Mum",
    "Mum’s pickaxe",
    2,
    5,
    "Two stars are lit. My pickaxe needs five. How many more?",
  },
  {
    "pair",
    "Kit",
    "The wishing boots",
    2,
    4,
    "Four stars on one boot, two on the other. How many more to match?",
  },
  {
    "fade",
    "Kit",
    "The moonstone",
    7,
    3,
    "Seven stars woke up! Three fell asleep. How many are still awake?",
  },
  {
    "join",
    "Ember",
    "The first echo",
    3,
    2,
    "Three gold stars and two blue stars. How many can sing together?",
  },
  {
    "fade",
    "Ember",
    "The second echo",
    8,
    2,
    "I had eight stars. The storm blew two away! How many are left?",
  },
  {
    "fill",
    "Ember",
    "The last echo",
    6,
    10,
    "Six stars are singing. I need ten. How many more?",
  },
  {
    "join",
    "Ember",
    "The first echo",
    4,
    3,
    "Four gold stars and three blue stars. How many can sing together?",
  },
  {
    "fade",
    "Ember",
    "The second echo",
    9,
    4,
    "I had nine stars. The storm blew four away! How many are left?",
  },
  {
    "fill",
    "Ember",
    "The last echo",
    7,
    10,
    "Seven stars are singing. I need ten. How many more?",
  },
};
const std::vector<Text> emberLines = {
  "Pip? I can hear you! Help me sing the stars back.",
  "Rowan! I remember our song. Will you take him my golden scale?",
};
const Text verseLine = "A river, a star, a leaf, a star. Sing it back to me.";
const std::vector<Text> encore = {"The moonstone is singing!", "Take it to Kit. Tell him Ember needs her stars back."};
const std::map<Text, Text> hints = {
  {"join", "Count both colours together."},
  {"pair", "Count the empty stars on the second boot."},
  {"fade", "Count just the stars that are still shining."},
  {"fill", "Count the empty stars."},
};

const std::vector<Text> numberWords = {"One", "Two", "Three", "Four", "Five", "Six", "Seven", "Eight", "Nine", "Ten"};
std::optional<Wish> wish;
int solution(const Puzzle &w) {
  return w.kind == "join" ? w.a + w.b : w.kind == "fade" ? w.a - w.b : w.b - w.a;
}

// Edit this file to change the neighbourhood. Coordinates are [east, south].
// Building rows: id, display name, x, z, wall, roof, trim, interior theme.
static Place story_place(const char *id, const char *name, double x, double z, const char *wall, const char *roof, const char *trim, const char *theme) {
  Place b;
  b.id = id;
  b.name = name;
  b.x = x;
  b.z = z;
  b.wall = wall;
  b.roof = roof;
  b.trim = trim;
  b.theme = theme;
  b.dir = z > 12 ? -1 : 1;
  b.door = z + (z > 12 ? -1 : 1) * 3.55;
  return b;
}
const std::vector<Place> places = {
  story_place("home", "Our house", -9, 0, "ffdf9c", "e46540", "319b98", "home"),
  story_place("bakery", "Honeybun Bakery", -21, 0, "ffb7a3", "99534f", "ae474c", "cafe"),
  story_place("post", "Kit’s Forge", -9, -18, "e9b087", "4f5973", "b44936", "post"),
  story_place("nana", "Gran’s cottage", -21, -18, "ffe3b4", "628eb0", "ad5e73", "home"),
  story_place("book", "Story Nook", 10, 0, "9bd4be", "426c82", "d65b42", "books"),
  story_place("bike", "Bike shop", 21, 0, "fff1c4", "429392", "d35c47", "bike"),
  story_place("aunt", "Poppy’s cottage", 21, -18, "ffc498", "a8474f", "689647", "home"),
  story_place("loft", "Maple House", -9, 18, "ffa78a", "588898", "995a5c", "home"),
  story_place("paint", "Paintbox", -21, 18, "ffdb8d", "c76045", "329698", "art"),
  story_place("cafe", "Pebble Café", 10, 18, "fec7a4", "a75864", "2d827c", "cafe"),
  story_place("bell", "Bell Hall", 21, 18, "a7dfc9", "44778b", "c88143", "books"),
};
static Critter story_player() {
  Critter o;
  o.name = "Pip";
  o.kind = "bun";
  o.fur = "fff1cf";
  o.coat = "408ac1";
  o.accent = "ed5037";
  o.scale = 1;
  return o;
}
const Critter playerStyle = story_player();
// i is the resident's place in the list, as the script's map gave it.
static Critter story_resident(int i, const char *name, const char *role, const char *kind, const char *fur, const char *coat, const char *accent,
                              double x, double z, double scale, const char *hint, const char *chat) {
  Critter o;
  o.name = name;
  o.role = role;
  o.kind = kind;
  o.fur = fur;
  o.coat = coat;
  o.accent = accent;
  o.x = x;
  o.z = z;
  o.scale = scale;
  o.hint = hint;
  o.chat = chat;
  o.i = i;
  o.homeX = x;
  o.homeZ = z;
  o.yaw = 0;
  o.step = 0;
  o.speed = 0;
  return o;
}
std::vector<Critter> residents = {
  story_resident(
    0,
    "Mum",
    "Your mum",
    "bun",
    "fff0d8",
    "ed7967",
    "ffbd42",
    -11.55,
    5.4,
    1.03,
    "I think the hill is waking up.",
    "Do come home for tea. Even knights need buttered toast."),
  story_resident(
    1,
    "Poppy",
    "Your aunt",
    "cat",
    "ffb979",
    "619e70",
    "ed5553",
    20.3,
    -12.63,
    1.06,
    "There’s my favourite little sprout!",
    "The secret to a good garden? Sing to the beans."),
  story_resident(
    2,
    "Bean",
    "Best friend",
    "bear",
    "c58150",
    "f5ab31",
    "4886b1",
    -3.25,
    9.6,
    0.92,
    "Race you over the bridge! Last one there is a turnip.",
    "I was a very fast turnip."),
  story_resident(
    3,
    "Gran",
    "Your grandma",
    "bun",
    "dedaf4",
    "9871bb",
    "ee8461",
    -20,
    -13.2,
    1.02,
    "Take the blue bike for a spin, love. It used to be mine.",
    "You’ve got your mum’s ears. And my sense of adventure."),
  story_resident(
    4,
    "Fig",
    "Your cousin",
    "cat",
    "efa673",
    "4a94bc",
    "f4b13e",
    10.5,
    4.7,
    0.9,
    "Rowan, the old fox, lives near our garden bell.",
    "My favourite book has a map on every page."),
  story_resident(
    5,
    "Bram",
    "Family friend",
    "bear",
    "a36950",
    "45aa9b",
    "ffd344",
    -20.6,
    5.3,
    1.11,
    "Morning buns! Get them while they’re round!",
    "Have a sniff. Cinnamon and a pinch of stardust."),
  story_resident(
    6,
    "Dot",
    "School friend",
    "cat",
    "9cadc6",
    "ea7054",
    "ffca54",
    20.5,
    5.6,
    0.94,
    "That tiny red car has a surprising amount of zoom.",
    "Bikes are the best way to feel the wind in your whiskers."),
  story_resident(
    7,
    "Kit",
    "The blacksmith",
    "bear",
    "ffc47e",
    "49536d",
    "ffb557",
    -10.42,
    -12.46,
    0.99,
    "Your mum kept a pickaxe from the old days.",
    "You can hear the hill sing if you put an ear to the anvil."),
  story_resident(
    8,
    "Clover",
    "Your friend",
    "bun",
    "ffddba",
    "78aa4f",
    "ef7057",
    9.8,
    12.9,
    0.94,
    "If you see Bean, tell him I found his missing sock.",
    "Just the one sock, mind."),
  story_resident(
    9,
    "Rowan",
    "Keeper of the bell",
    "fox",
    "e47b3d",
    "3d7269",
    "803854",
    8.56,
    -16.79,
    1.015,
    "That dragon was once small enough to sleep in my pocket.",
    "I still keep a biscuit in my pocket for her. A very big biscuit."),
};
const std::vector<Quest> quests = {
  {"The Moon Song", "Talk to Mum", "Mum"},
  {"Starlit iron", "Mine three iron outcrops", "ore"},
  {"The village forge", "Bring the iron to Kit", "Kit"},
  {"Suit up", "Assemble your armour", "forge"},
  {"A forgotten tune", "Find Rowan in the garden", "Rowan"},
  {"The fox’s song", "Play Rowan’s lullaby", "Rowan"},
  {"A sword that sings", "Bring the gem to Kit", "Kit"},
  {"The dragon’s lair", "Find the cave east of town", "cave"},
  {"An old promise", "Tell Rowan what happened", "Rowan"},
  {"Keeper of the song", "Explore or revisit Ember", ""},
};
const std::vector<std::vector<Text>> speeches = {
  {
    "Pip! The hill sneezed so hard it shook the jam off our toast.",
    "It was Ember. Every time she sneezes, a star goes out!",
    "We need to get up that hill. Let’s wake my old pickaxe.",
    wishes[0].line,
    "It’s glowing! Mine the three rocks behind our house. Take the iron to Kit.",
  },
  {},
  {
    "Star iron! With this I can make you some sneeze-proof armour.",
    "These boots can walk through dragon fire. But the stars have to match!",
    wishes[1].line,
    "Two happy feet! Try on all three pieces at my anvil.",
  },
  {},
  {
    "My Ember? She used to sleep in my pocket.",
    "We sang the stars to sleep every night. Then a storm stole her song.",
    "She’s been trying to sing it ever since. All that comes out is a sneeze.",
    "This moonstone remembers our tune. Sing it back to me and it’s yours.",
  },
  {},
  {
    "The moonstone! I can hear tiny voices in there.",
    wishes[2].line,
    "That’s just enough to wake the Songblade. Set the stone at my anvil.",
    "Follow the road east to the cave. Dodge the sneezes and help Ember count her stars.",
  },
  {},
  {
    "A golden scale! You heard her sing the last note herself?",
    "Listen. That little rumble is our goodnight song.",
    "Every night for a hundred years. And tonight, once more. Thank you, Pip.",
  },
  {},
};
// type, x, z, yaw, then what the script's map added: i (its place in the
// list), spin and speed.
std::vector<Ride> rides = {
  {"bike", -6.65, 6.4, -0.97, 0, 0, 0},
  {"car", -12.9, 9.8, 1.57, 1, 0, 0},
  {"car", 15.3, -4, 0.1, 2, 0, 0},
  {"bike", 18.9, 6, 0.94, 3, 0, 0},
};

// One keepsake per room. Each entry is also an optional story hook.
const std::map<Text, Text> postcards = {
  {"home", "Mum drew our first front door. Underneath she wrote, “A good home always has room for muddy boots.”"},
  {"bakery",
    "Bram’s first batch of buns rolled all the way down the hill. Gran still calls it the Great Bun Run."},
  {"post", "A tiny dragon asleep by the fire. On the back Kit wrote, “Our first apprentice.”"},
  {"nana", "Gran in her racing days, crossing the bridge on a shiny blue bike. First place, both ears flying."},
  {"book", "Fig drew a map of a tunnel under the river. It starts somewhere under these floorboards…"},
  {"bike", "Dot’s sketch of a bicycle for two has a third seat for a very small passenger."},
  {"aunt", "Aunt Poppy and Mum planted a tiny apple tree together. Now it’s taller than our house."},
  {"loft", "The view from the old loft. Look closely and you can count all the lamps on the riverbank."},
  {"paint", "A paw print signed by Bean. He says the paint was already on his paws when he got here."},
  {"cafe", "Clover’s secret picnic recipe. Two slices of bread, one enormous strawberry and a good friend."},
  {"bell", "The day Gran cast the first flower bell, every bird in Buttonbrook sang along."},
};

// What stop() puts back (keep.h).
static const Kept kept_story{wish, residents, rides};
} }  // namespace bb
