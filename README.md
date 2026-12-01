# Just Driving

A hill-climb driving game written in C++17 and Qt Quick, for desktop and
Android. The game lays out a fixed **1920 x 1080** scene and scales it to fit
the window or screen, keeping its 16:9 shape.

The simulation (`src/core`, `src/physics`, `src/vehicle`, `src/terrain`) is
plain C++. `GameController` (`src/quick`) exposes it to the QML scene in
`qml/`, and `TerrainItem` draws the pixel-art ground as a GPU texture.

## Course

The track is a 10 km course built by `src/terrain/procedural.cpp`. The ground
is a function of distance made from three layers of domain-warped sine waves:
long swells, rolling hills and short bumps. Ten zones (Green Valley through
Home Stretch) each set their own amplitudes, wavelengths and gradient, and
neighbouring zones blend over 120 m. The course gets rougher the further you
drive. On top of the waves, each zone places its own mix of set pieces:
big hills (often steeper on one side), flat-topped mesas, deep valleys, runs
of rollers, staircases of ledges and kicker ramps. Nine ravines have a flat
run-up, a takeoff lip and a downhill landing. Last, slopes steeper than a
map allows are eased; the height that loses (or gains) carries on past
each ravine, so the far side always sits where the ravine's shape puts it
(on steep maps it once ended up a 20-30 m wall).

Grazing the Grass also has five plank bridges over 10-18 m gorges
(`src/terrain/bridge.cpp`). Each bridge is a chain of planks pinned to both
cliff edges and simulated in the same physics substeps as the car. The links
stretch a little like rope (an XPBD compliant constraint), so the deck hangs
in a natural sag. It dips about another metre under the car, as the wheels
and the planks push against each other by their masses. Once the car has
passed, it swings back and settles. The ground is sampled every
0.25 m into the same chains the renderer and physics already use. A seed
shifts every wave and picks every set piece, so each seed is a different
course and the same seed is always the same course.

```powershell
.\build\HillClimbQt.exe --seed 42
```

To try a later zone straight away, start part-way along the course:

```powershell
.\build\HillClimbQt.exe --start-at 6900
```

The hand-made "Grassland Gauntlet" course is still available:

```powershell
.\build\HillClimbQt.exe --course :/assets/terrain_10km.json
```

After replacing `data/terrain_10km.npz`, regenerate its JSON with
`python tools/export_terrain.py`.

## Controls

The game opens on a start menu over a looping video of the car driving along a
straight road through Grazing the Grass (`assets/menu/menu_drive.mp4`, played
silently by `qml/MenuVideo.qml` with Qt Multimedia). It is a 16 s clip
recorded from the game, with the car kept on the left. Its last second fades
into its first, so the loop has no seam. The "JUST DRIVING" board drops
in on its chains in the sky above the car, and the menu slides in down the
right-hand side. The menu is drawn as role-playing-game windows
(`qml/RpgWindow.qml`): pixel-art boxes with a gold border and rounded pixel
corners. A small tab names the page. The list window marks the highlighted
choice with a bobbing pointer and a soft band. A box underneath describes the
choice. The Controls page and the pause and game-over box use the same
windows. The video pauses during a race. Without Qt Multimedia the
game still builds and shows a still of the clip instead.

Use `Up`/`Down` (or `W`/`S`) and `Enter`, or
the mouse, to pick **Play**, **Garage**, **Controls** or **Quit**. **Play**
leads to a mode (**Normal**, **Rescue**, **Race**) and then, for Normal and
Rescue, a map: **Grazing the Grass**, **Beachday**, **Swampy Vibe**,
**Arctic Elegance** or **The Real Excursion**. Race is online (see below).
`Esc` steps back a page.

**Garage** picks the car you drive. A showroom window shows the highlighted
car large, and the one you drive is marked *Driving*. The choice is
remembered, and in online races the others see the car you chose.

Cars are bought with coins. Every coin picked up in a run (Normal or
Rescue; online races have none) goes into your wallet as you collect it,
so it is kept however the run ends; a badge by the menu's page name shows
how many you have saved. A whole 10 km run collects about 33,000. The jeep
is free; the others cost:

| Car | Coins |
|---|---|
| Nano | 5,000 |
| Pickup | 12,000 |
| Buggy | 15,000 |
| Monster truck | 20,000 |
| Supercar | 40,000 |

Picking a car you own drives it; picking one you can afford buys it and
drives it; otherwise a note says how many coins you are short. **Upgrades**
(from the garage) are fitted to every car you drive, the ambulance too:

- **Beach tyres** (8,000): wide, soft tyres that float on Beachday's sand.
  They sink about a third as deep and the sand holds them back about a
  third as hard, so on plain gas the car reaches about 50 km/h instead of
  16-29. Quicksand still catches a slow car.
- **Headlights** (10,000): a beam through Arctic Elegance's snowstorms (see
  below).

The wallet, the cars owned and the upgrades are kept in the game's
settings with the car you drive.

- **Jeep:** short and nimble, dressed for each map.
- **Supercar:** about 15% longer, on big off-road tyres, and 30% faster at
  the top (about 70 km/h on gas, 84 km/h boosting, against the jeep's 54
  and 65). Flat out on Grazing the Grass it averages 19% more speed and
  finishes 2 minutes sooner, but crashes more. Its roof is low, so landing
  on it ends the run (it counts as the driver's head).
- **Monster truck:** tyres half again the jeep's (60 px against 40), raised
  up to its fenders, and the most ground clearance. It goes about as fast
  as the jeep and crashes about as often on the Earth maps. It sits tall,
  so in the moon's low gravity it rolls onto its roof more than the others.
- **Buggy:** a light tube frame, 10% faster at the top than the jeep. Its
  roll cage over the driver is its head; its flag's pole does not collide.
- **Nano:** a tiny city car on small tyres (35 px), 10% slower at the top.
- **Pickup:** a lifted pickup truck, long and high, at the jeep's speed. Its
  bumpers' collision circles sit a little higher than drawn, so its long
  overhangs do not dig in at the foot of steep drops.

On every map, driving flat out with endless fuel, the six stall about as
often as each other and finish the same courses. On Grazing the Grass the
supercar is quickest (558 s), then the buggy (622 s), the jeep (676 s), the
pickup and monster truck (about 690 s) and the Nano (742 s).

Each car has a body sprite and a wheel sprite, and a physics shape
(`Physics::CarShape`):

- its wheelbase and the circles that make up its body,
- its tyres' radius,
- its top speed (times the jeep's).

Mass and suspension are the same for every car. The engine's torque and
wheel spin are scaled to the tyres, so bigger tyres alone neither pull
harder nor go faster. The jeep's sprites come from the map's folder. Others
are in `assets/cars/`, cut from a side-view picture by `tools/cut_car.py`.
The script:

- clears the background and paints the background seen through the windows
  as glass (`--clear-gaps` makes small gaps, say between suspension struts,
  transparent instead),
- mirrors the car to face right (`--mirror`) and scales it to its tyres
  (`--tyre`, 40 px by default),
- fits the wheels up into their arches, or with `--keep-wheels` keeps them
  where the picture has them, raised `--raise` px towards the body,
- for a picture whose tyres are drawn too big, sizes the body by its length
  on screen (`--length`) and gives it tyres of `--tyre` px, put at the
  suspension mounts (`--wheel-x`) at a given height (`--wheel-y`) or under
  arches whose openings start at a given height (`--arch-top`),
- with `--open`, makes every gap in an open frame transparent,
- with `--cut-below`, drops what hangs below the body (suspension arms left
  in the air once the wheels are fitted up into the arches),
- splits off a wheel (the wheels are drawn in front of the body),
- prints the sprite numbers, how picture points map onto the body sprite
  (for lights and other overlays), and a starting body shape.

How each was cut:

| Car | Options |
|---|---|
| Supercar | `--mirror` |
| Monster truck | `--tyre 60 --keep-wheels --raise 58 --clear-gaps` |
| Buggy | `--length 380 --tyre 40 --open --wheel-x 460,940 --wheel-y 392` |
| Nano | `--length 330 --tyre 35 --wheel-x 460,928 --arch-top 293` |
| Pickup | `--length 400 --tyre 42 --wheel-x 470,931 --arch-top 262` |
| Ambulance (rescue mode) | `--length 410 --tyre 36 --wheel-x 447,990 --arch-top 295 --cut-below 372` |

The cars are listed in `src/quick/game_controller.cpp`. `--menu-page garage`
opens the menu on the garage.

Each map is much harder than the one above it. Each has its own three-layer
parallax background, car paint and zone signboard (under `assets/beach/`,
`assets/swamp/`, `assets/snow/` and `assets/moon/`; Grazing the Grass uses the
root assets), a map icon on the map page, and its own ground style, drawn as
pixel art by `src/render/terrain_raster.cpp`:

- Grazing the Grass: grass over brown soil.
- Beachday: sand over layered sandstone, with buried shells.
- Swampy Vibe: moss and wet mud, with reeds and cattails, roots and bubbles.
  It is always raining there (`qml/Rain.qml`): pixel-art drops slanting in
  the wind, in two layers (small, faint far drops that drift slowly as the
  camera moves, and bigger, brighter near ones), little splashes where they
  hit the ground, and a light grey-blue gloom over the scene. It is a
  thunderstorm (`qml/Lightning.qml`): the sky flickers with distant
  lightning, and every 15-25 s (first after 10 s) a bolt comes down about
  where the car is headed, give or take 3 m. For 1.4 s before it strikes, a
  column of light reaches down to the spot, the ground there crackles and
  the sky darkens; then a forked pixel bolt cracks down with a white flash
  and sparks. Brake to get out from under it: a bolt that lands on the car
  ends the run with "STRUCK BY LIGHTNING".
- Arctic Elegance: a snow cap over frozen rock, with ice crystals.
  Snowstorms sweep over it (`qml/Snowstorm.qml`). Fronts come and go: the
  first about 12 s in, each building up over 5 s, raging for 24-36 s, then
  dying away over 6 s, with 20-40 s of light snow between them. In a storm,
  pixel-art snow blows across the screen on the wind, and the snow closes in
  around the car (`shaders/snowstorm.frag`). The clear patch around it
  shrinks as a storm builds, fading softly into the snow, until at the
  storm's height it is gone. Then all that can be seen is the car, drawn
  over the snow with the nearest flakes blowing past in front of it, and
  the ground it stands on: a strip under it, the car's length plus a
  little, fading out raggedly into the snow. A cliff or a frozen lake ahead
  stays hidden until the car is on it. Big patches of darker,
  thicker snow and lighter, thinner snow drift past on the wind, fading into
  each other. In the light ones the scenery glimmers through dimly, at
  random, so the snow never traces the shape of the ground. Between storms
  the clear patch is six times the size and the snow thin. Only headlights cut through: a beam from the front of the car,
  following its tilt, clears the snow ahead and lights it up warm. At a
  storm's height it shows just the 3 m ahead of the bumper; in lighter snow
  it reaches about 20 m.
  Headlights are bought in the garage (**Upgrades**). To try them without,
  pass `--headlights`:

  ```powershell
  .\build\HillClimbQt.exe --map 4 --headlights
  ```

  The fog is a fragment shader compiled with Qt Shader Tools. Without them,
  the storm has only its snow.
- The Real Excursion: grey moon dust over cratered rock.

Gravity on the four Earth maps is 1.6 times real gravity
(`Physics::EarthGravity`). Real gravity is 9.81 m/s^2, but at this game's
scale, with big jumps and a car doing 15-18 m/s, it leaves the car hanging in
the air far too long: on real gravity the car spent 35-50% of a run in the
air, in flights of up to 5 s. Now it is 15-40%, and flights rarely pass
3 s. Everything else is set to match:
- The springs are stiffer, so the car sits at the same height.
- The ravines are narrower (by the square root of 1.6), so the jumps still
  clear them.
- The bridges' ropes are stiffer, so the decks sag as before.
- On Beachday the engine and the sand's drag scale with the car's weight, so
  it climbs and tops out on sand as before.

The moon keeps half of real gravity.

Each map's ground also drives differently (`Physics::SurfaceModel`, set in
`TerrainManager::generateCourse`):

- Beachday, sand: a tyre going slower than 7 m/s sinks in, up to 0.22 m when
  stopped, and drags. Park on a slope and pulling away takes effort. At speed
  the tyres ride on top and nothing happens.
- Beachday's soft sand also holds the car back: the engine pushes half as
  hard, and on the ground the car loses a share of its speed every second,
  so the faster it goes, the harder the sand pulls. On plain gas it gathers
  speed slowly and levels off at about 16 km/h, too slow for quicksand and
  steep hills. Boost spins the tyres up to skim the sand: it takes the car
  through 30 km/h in about 0.9 s (0.6 s on grass) and on to about 56 km/h.
  In the air nothing holds it back. Getting anywhere here means boosting,
  which burns fuel faster, so the cans are about twice as close together as
  on other maps. Beach tyres, from the garage, sink and drag about a third
  as much, so the car keeps going on plain gas.
- Beachday also hides quicksand, at the same height as the ground and drawn
  exactly like it, so you cannot see it coming. There are about 30 patches.
  Near the start they are rare and short (about 900 m apart, 5-7 m long).
  They come closer and grow longer the further you go, until near the finish
  they are about 90 m apart and 11-13 m long.
  A tyre that touches a patch going slower than 20 km/h sinks straight in and
  the car is caught; only a car that is faster, or in the air over the patch,
  gets across. Once caught, the car breaks through the surface with a splash
  of sand. It gets no grip and
  is held up by less than its weight, so it sinks among bubbles while the
  controls stop working. After about 2.6 s the run ends with "STUCK IN
  QUICKSAND". While it sinks, a second copy of the ground is drawn over the
  car, so it disappears into the same sand (`qml/Main.qml`,
  `qml/Quicksand.qml`).
- Swampy Vibe, mud: tyres grip 25% better everywhere, but about 35 deep mud
  patches (15-35 m long, on ground no steeper than about 22 degrees) slow
  the car right down. A patch is level with the ground around it but drawn
  as a thick layer of glossy black-green mud with a wet shine, puddles and
  glints. At its edges the mud thins and breaks up into specks among the
  moss over about 5 m, so the two blend. Tyres in mud sink in, and the mud
  drags the tyres and holds back the whole car, while the spinning tyres
  fling clods of mud behind them. A tyre sunk into mud or sand disappears
  into the ground for real: a copy of the ground is drawn over the car in a
  band around the tyres while one is sunk. On the gas the car drops from about 50 km/h to about
  10 km/h in a patch; boosting keeps it near 18 km/h but burns three times
  the usual boost fuel. Mud never traps the car the way quicksand does: it
  always keeps crawling, and the tyres come back up once out of it. Fuel
  cans come sooner when there is mud between them.
- Arctic Elegance, ice: tyres grip a little over half as well as on grass,
  so slopes on this map are capped at about 40 degrees to stay climbable.
  About 25 frozen lakes lie below its cliffs: wherever the ground drops at
  least 4 m into a valley, a lake 12-40 m wide fills a deep chasm. From each
  shore the rock shelves gently under the ice for about a metre, then falls
  away steeply over the next 3.5 m, its walls broken by ledges, to a floor of
  boulders 7-10 m down. A thick slab of ice lies at the waterline (a glaze on
  top, translucent blocks with seams, highlights and cracks, icicles hanging
  beneath). At the shores it blends into the bank: the bank's snow drifts out
  over it, thinning away over about 2 m, and the rock under it is frosted
  where the ice holds it. Below, the water is dithered from teal just under
  the ice to near-black in the deep, with rippling caustics, soft slanting
  shafts of light and the odd bubble. Under the water the rock has a dark
  rim with light catching its edge, and it is wet and dark just beneath.
  The ice is weak. Driving onto it and across is fine, as are small hops,
  but a tyre or the body landing on it from a jump (clear of the ground for
  at least 0.25 s) as hard as a 2.8 m fall (about 9.4 m/s downwards) breaks
  it. Cracks shoot out across the ice to the shores, a 7 m hole opens around
  the impact, and chunks of ice are flung up, then float, tilting and
  bobbing, while water sprays (`qml/IceBreak.qml`). A car that bounces clear
  of its hole drives on, but the hole stays open. One that drops into the
  water sinks to the chasm's floor, seen dimly through the water, and after
  about 2.6 s the run ends with "FELL THROUGH THE ICE". Flying off the cliffs
  at full gas breaks about a third of the lakes (on the others the car
  follows the slope down rather than flying onto the ice); taking the drop
  slowly never does.
- The Real Excursion, moon: half of real gravity (under a third of the
  other maps'), so jumps go much higher and last longer. The engine is eased to 75% so it cannot flip the car over
  backwards, and you will need to keep the car level in the air.
- The Real Excursion also has asteroids falling out of the sky
  (`GameCore::updateAsteroids`, `qml/Asteroids.qml`, sprites in
  `assets/moon/`). One comes every 1.4-3 s, the first 3 s in. Each is one of
  four rocks, 1-2.2 m across, and comes in from high above, slanting up to
  30 degrees either way. It takes 1.8 s to land, tumbling and trailing a
  glowing, smoking tail. All the while, the spot it will hit is marked on
  the ground: a shadow that grows as it comes, and orange corner brackets
  that blink faster and faster. Every rock lands on screen:
  - About one in five is aimed at where the car will be when it lands, if
    the car keeps going as it is, give or take 5 m.
  - The rest land 5-15 m to one side or the other of that spot.
  When a rock hits:
  - A white flash and a starburst light the screen for an instant.
  - A fireball of puffs cools from white through yellow, orange and red to
    smoke that drifts up.
  - The rock breaks into chunks that arc out slowly in the low gravity and
    come to rest on the ground. Sparks fly out.
  - Moon dust rolls out along the ground both ways, following its slope.
  - It leaves a crater that glows at first and fades over 2.2 s.
  - Impacts near the car shake the view.
  A rock that hits the car, on the way down or as it lands, ends the run
  with "HIT BY AN ASTEROID" 1.1 s later, once the blast has played out. To dodge one, brake
  or speed up out from under its mark; in the air you cannot, so watch the
  marks before a jump. Driving blind, a rock hits the car about every
  20-25 s; dodging, about every 25-35 s.
- The Real Excursion also has gravity wells (`TerrainManager::gravityWellAt`,
  `qml/GravityWells.qml`): stretches of the course, 20-35 m long, where
  gravity rises to twice the real figure, four times the moon's.
  - They start about 120 m apart and come every 50 m or so by the end,
    about 45 on a course.
  - Each sits on a hump where the car would take off, if there is one
    nearby. A car flying over one is pulled straight back down, and the car
    spends well under half as much of its time in the air there.
  - The gravity eases in and out over each well's first and last 2 m. The
    engine gets its full torque back inside, since the car is held down.
  - Wells keep clear of ravines, so a jump over one is never cut short, and
    of climbs steeper than about 31 degrees, which the car could not get up.
  - On screen a violet haze rises from the ground over each well, with
    glowing edges and chevrons and streaks falling inside it, and the
    ground glows along the top. "GRAVITY WELL 2G" shows under the zone
    banner while the car is in one.

Each map also has its own zone names and course. On each harder map the hills get
taller and shorter, so steeper. The bumps get bigger, and every zone tilts
further uphill into long climbs. Set pieces get much larger, steeper and
closer together, with more ledges, kickers and valleys. Ravines become more
frequent and wider: 9 jumps up to about 9 m on the first two maps, 17 up to
about 11 m on the next two, and 25 up to about 15 m on The Real Excursion. About 2% of the ground on
Grazing the Grass is steeper than 35 degrees; on the later maps it is about
8%, 14%, 22% and 28%. No slope goes past about 56 degrees. Steeper spots are
smoothly eased to that limit, which the tyres can still grip. The hardest
maps also put fuel cans a little closer together. To start straight on a map,
pass its number (1 to 5):

```powershell
.\build\HillClimbQt.exe --map 5
```

- `D` or `Right Arrow`: accelerate / rotate clockwise in the air
- `A` or `Left Arrow`: brake, reverse / rotate counter-clockwise in the air
- `Space`: boost while driving (uses more fuel)
- `P`: pause or resume
- `R`: restart
- `F11` or `Alt+Enter`: toggle fullscreen
- `Esc`: leave fullscreen; otherwise return to the start menu (steps back a
  page in the menu, and quits from its first page)

When paused or after a run ends, pick **Resume** (or **Try Again**) or **Main
Menu** with `Up`/`Down` and `Enter`, the mouse or a tap.

On a touch screen, hold the on-screen **Brake**, **Boost** and **Gas** pedals
(several at once is fine), and tap **P Pause**, **R Restart** or **Esc Menu**
in the bar at the top. Android's Back button works like `Esc`.

The engine burns fuel the whole time you race: slowly when idling, faster on
the gas and fastest while boosting. A full tank lasts about 42 s on the gas,
roughly 580 m of flat ground at the car's usual speed. Red fuel cans refill
it. Their spacing follows the terrain: a can comes sooner after climbs and
bumpy stretches and later after downhills, so on the gas you reach each one
with about 10-20% of the tank left. Cans and coins are always in the same
places on a given course.

Coins come in groups of 5 to 8, worth 5, 25, 100 or 500 each, in a row that
follows the ground. Bigger values turn up further along the course, and the
larger coins show their value. The
coin counter is the total value collected, and it adds to your score along
with 2.5 points per metre. Reach the finish line at 10,000 m.

## Rescue mode

**Play → Rescue** drives an ambulance, whatever car the garage holds, on
any of the five maps. The patient has to get to hospital: the run is over
only at the hospital at the end of the course, 10 km on, which stands where
the finish line would (`qml/Hospital.qml`, `assets/rescue/hospital.png`).
Its doors are just past the finish, so the ambulance pulls up at the
entrance, and the run ends *Patient delivered!* The patient has 12 minutes:
the time left shows under the dashboard, red and blinking in the last
minute, and when it runs out the run ends *Out of time*. A crash, or
running out of fuel, ends it as in Normal mode.

The ambulance (`assets/cars/ambulance_*.png`) is a box van with its tyres
fitted up into its arches. Its siren lights flash all the way: the red
lamps on the box strobe, then the white ones, in turn, and the beacon over
the cab double-flashes, each lamp glowing past its edges in 4 px steps
(`qml/Car.qml`; the lamps are listed with the car in
`src/quick/game_controller.cpp`). It is not in the garage, and online races
are always in the garage's car. `--play --rescue` starts a rescue run
straight away.

## Name and icon

The game is called **Just Driving**: the window title, the menu's board
and the app's name on Android. Its icon is the jeep's driver, cropped from
the menu screen (`assets/icon/`): the window's icon, the Windows
executable's (`app.rc`, `icon.ico`), and the Android launcher's
(`android/res/mipmap-*/ic_launcher.png`). Settings are still kept under the
game's first name, *Hill Climb Qt*, so nothing saved is lost.

## Sound

Background music plays quietly all the time, each coin picked up chimes,
and in rescue mode the ambulance's siren wails while it is on the road
(`qml/Sounds.qml`, with Qt Multimedia; without it the game is silent).

- **Music:** your own songs. Put MP3 files in `assets/audio/music/` and
  re-run CMake: they are built into the game and play one after another in
  name order, then round again. The folder is kept out of git, so the songs
  are never pushed; without it the game has no music.
- **Coin and siren:** made from scratch by `tools/make_sounds.py` into
  `assets/audio/`: a two-note coin chime, and a siren rising and falling
  between 650 and 1450 Hz that loops without a click. Either can be
  replaced by a WAV file of the same name.

## Online races

**Play → Race** races 2-4 other players over the internet through the race
server in `server/` (Rust; see `server/README.md`). Pick **3 Players**,
**4 Players** or **5 Players** to join that mode's queue.

- **Matchmaking.** Each mode has its own queue, first come first served. As
  soon as enough players are waiting, the ones who have waited longest get
  the race. While you wait, a window shows how many seats are filled and
  your place in line (`qml/MatchmakingPanel.qml`). Esc or Cancel leaves the
  queue.
- **Picking the race.** Of the players in the race, the one who waited
  longest picks its map and length: the whole course or 1, 2, 3 or 5 km
  (tap the arrows, or use the arrow keys and Enter, then **Start Race**).
  The others see who is picking. After 30 s the server picks instead (a
  random map, the whole course). If anyone leaves before the race starts,
  the rest go back to the front of the queue in their order.
- **The race.** It runs on the map picked, from the start to the finish
  line for its length (the whole course ends at the map's own finish line,
  10 km on). Everyone starts together after a countdown, with the
  car held at the line. The first to the finish wins. The others then have
  a minute to finish before the results are shown.
- **Other players.** Their cars are drawn on the course like yours, with
  their names over them in their own colours (`qml/RaceCars.qml`). Anywhere
  near your own car, within about 3-7 m, a car fades to a see-through ghost,
  so cars side by side never hide each other. Cars do not collide. There
  are no coins to collect in an online race, only fuel cans. Players
  off screen show as arrows at its edges, with how far ahead or behind they
  are.
- **Checkpoints.** A flag marks a checkpoint every 250 m. One that would fall
  in a ravine moves back to just before it. A crash does not end your race:
  after a moment you are put back at the last checkpoint you passed (or the
  start) with a full tank, and the race clock keeps running. R takes you
  back there at once. There is no pausing an online race.
- **The HUD** (`qml/RaceHud.qml`) shows your place, the race time, and each
  player's distance with a bar to the finish. It notes each checkpoint you
  pass and, after a crash, where you are going back to. At the end it shows
  the results.
- **Name and server.** The same page has **Name** (the name others see over
  your car, up to 16 characters) and **Server** (the race server to play
  on). Each opens a box to type in, which on a phone brings up the
  keyboard (`qml/TextEntryPanel.qml`). A server address can be just a host,
  such as `192.168.1.20` for a server on your network, which means port
  9001. It can also be `host:port` or a full `ws://` address; one that will
  not work is refused with a note saying why. Both are remembered for next
  time. A new player gets a random name such as `DRIVER 482`.

The game talks to the server over a WebSocket. It uses a small client of its
own on Qt Network (`src/net/websocket_client.cpp`), so no extra Qt module is
needed. The race itself is in `src/net/multiplayer.cpp`: queueing, the
countdown, sending your car 20 times a second, and smoothing the others'
cars by drawing them a tenth of a second behind. Until another server is
set in the menu the game races on the public one, `ws://147.93.170.193:9001`.
On the command line,
`--server ws://host:9001` and `--name` override the menu's settings for that
run, and `--menu-page race` opens the menu on the race page.

To try a race on one machine instead, start a server locally, set the menu's
**Server** to `127.0.0.1`, and fill the queue with test bots (from
`server/`):

```powershell
cargo run --release
cargo run --release --example bots -- --mode 3 --count 2
```

Then choose **Play → Race → 3 Players** in the game.

## Build on this machine

The project builds with CMake and needs Qt 6.8 or newer with the Qt Quick
module. In Qt Creator, open `CMakeLists.txt`, pick a Qt 6 Desktop kit and press
**Run**.

### CMake

From PowerShell in the project directory:

```powershell
$env:Path = "C:\Qt\Tools\mingw1310_64\bin;C:\Qt\Tools\Ninja;C:\Qt\Tools\CMake_64\bin;$env:Path"
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH="C:\Qt\6.11.1\mingw_64"
& "C:\Qt\Tools\CMake_64\bin\cmake.exe" --build build
```

Run:

```powershell
.\build\HillClimbQt.exe
```

To capture a preview frame without playing:

```powershell
.\build\HillClimbQt.exe --screenshot preview.png
```

Add `--play` to skip the start menu, for example to capture a gameplay frame
with `--play --screenshot preview.png`.

### Android

Install the Qt for Android kit with the Qt Maintenance Tool, and set up the
Android SDK, NDK and JDK under **Edit > Preferences > Devices > Android** in
Qt Creator. Then open `CMakeLists.txt`, choose the Android kit, and run on a
connected device or emulator. The game runs fullscreen and locks the screen to
landscape.

From the command line (Qt 6.11.1's `android_arm64_v8a` kit, with the Windows
kit's tools on `PATH`, `JAVA_HOME` set to a JDK 17 or newer):

```powershell
C:\Qt\6.11.1\android_arm64_v8a\bin\qt-cmake.bat -S . -B build-android -G Ninja -DCMAKE_BUILD_TYPE=Release -DQT_HOST_PATH=C:/Qt/6.11.1/mingw_64 -DANDROID_SDK_ROOT=$env:LOCALAPPDATA\Android\Sdk -DANDROID_NDK_ROOT=$env:LOCALAPPDATA\Android\Sdk\ndk\27.1.12297006
cmake --build build-android --target apk
```

That makes an unsigned release APK under
`build-android/android-build/build/outputs/apk/release/`. Sign it with
`zipalign` and `apksigner` from the SDK's build tools (the debug key in
`~/.android/debug.keystore` will do for your own phone) before installing it.
