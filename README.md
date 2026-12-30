# Facet

A small C++20 game engine for tech demos, with a visual blueprint editor. Shapes are described with maths, turned into polygons by
whichever method you choose, and drawn by a deferred HDR renderer. All the engine, editor and shader code is here to read. The only library is GLFW (window and input), included in `third_party`.

## Run

Windows: double click `facet.exe`. Keep it next to the `shaders` folder. It is unsigned, so Windows may
ask you to confirm the first time.

Facet opens in the blueprint editor. The Demos button (or Tab inside a demo) moves to the other demos.

In the demos:

| Key | |
|---|---|
| Tab | next demo |
| Right mouse + WASD, Q/E, Shift | fly |
| C | automatic camera on/off |
| F1 / F2 | hide panel / change quality |
| F5 | reload shaders while running |
| F12 | save a screenshot |

Demos: **wastes** (Dust and Blades, a game, see below), **garage** (build and test a car), **forest** (Old Growth, 7.8 million trees), **swarm** (60,000 cubes that rebuild themselves),
**cavern** (a flight through a crystal cave), **editor** (the blueprint editor), **coast** (diggable islands), **city** (neon rain, 860 lights), **belt** (40,000 asteroids),
**lab** (compare polygon methods), **hello** (the starter to copy).

## Dust and Blades

A laser sword game set in an open desert. The fighting is classic third person sword and powers; the rest is a
wasteland that doesn't treat you as special. Beat four warlords, or just get by.

- **Swords:** hold left mouse to chain swings; the way you move picks the swing. You block by yourself when you
  face an attacker and aren't swinging or running. Blocking drains guard, and an empty guard means a stagger.
  X changes stance: Fast, Medium, or Strong, which breaks guards. Right mouse throws the sword. If blades lock,
  click fast. The menu has a page called How to fight.
- **Moving and powers:** Space jumps, hold it to leap. Shift or Ctrl rolls. E push, Q pull (takes guns away),
  R speed, C lightning, V heal.
- **Command view (T):** the desert from above. Drag to select, right click to move or attack, Shift + right click
  to go there fighting, F follow, G hold. Space stops time, + and - change its speed, Ctrl + number saves a group.
  T or a double click makes you one person again.
- **Wounds:** each body part is hurt separately. Hold H to bandage. Limbs can be lost, and smiths fit metal ones.
- **Losing:** you usually get knocked out and robbed rather than killed. **Skills** go up by using them (K).
- **Money:** bounties from sheriffs, trading between Last Well and Drybone, searching people you beat.
- **People:** hire at the barkeep, and press 1-9 or N to become any of them.
- **The world:** 1.8 km across, with the Greenwood, the Salt Flats, the Ash Fields and the Red Canyons around the old
  desert. M opens the map: wheel zooms, drag moves, click sets a marker. Hold the middle mouse button for a spyglass.
- **Who you are:** Drifters learn fast, Stoneborn are tough but slow, Reedfolk are quick and quiet but fragile, and Tin
  never eat or bleed but only smiths can mend them. Pick one of six starts, from Nobody to Left for dead.
- **Economy:** four towns make and need different things. Prices follow what is on the shelf, so buying a lot pushes the
  price up. You only know the prices you have seen. Traders deliver to your base, and a Shop sells for you.
- **A world that reacts:** Reavers, the Red Order, slavers and townspeople each remember what you do. Towns get attacked
  and can fall; beat the occupiers to free them. Barkeeps have the news.
- **Building (B):** almost anywhere, from stone and iron. Click to place, wheel to turn. Walls join end to end, and
  raiders have to break through them. The people you have selected do the building.
- **Work:** in the command view, right click a rock, farm, well, workshop or yard and the people you selected work
  there until you say otherwise. As one person, F does the same. Labour goes up with practice.
- **Food:** people eat about once a day. Buy food, or have somebody tend a farm. Options can turn hunger off.
- **Sneaking (Z):** guards see you from much closer in front than behind. F from behind knocks them out quietly. F
  again carries them, and sheriffs pay for people you bring in.
- **Slavers:** they cage people they beat. Hold F to pick the lock while nobody looks, or have a friend break it.
- **Tribute:** once you have a base, gangs ask for money. Pay for three days of peace, or fight.
- **Controllers:** plug one in. RT swing, LT lightning, A jump, B roll, X use, Y stance, RB throw, hold LB for
  powers, d-pad up for the command view. Everything can be changed in Options.
- It saves by itself, in `dust-and-blades.save`. Options are in `dust-and-blades.settings`.

Tip: one beginner against a whole bandit camp loses. Hire somebody first.

## Garage

Pick **Garage** with Tab, or run `facet --demo garage`. Click a part on the car or in the list, then click what to fit.

- **Pages (1-6):** Parts, Tune (wheel and tyre sizes, pressures, ride height, load, prices), Dyno, Compare, Checks, Saved.
- **X** spreads the car out, **L** lifts it, **V** hides the body, **Backspace** takes a part off, **Enter** drives.
- **Undo** and **Redo** (Ctrl+Z, Ctrl+Y) step through your last 100 changes.
- **Saved > This is my car today** sets what every change is measured against. Do this first if your car is not standard.
- **Driving:** WASD or a controller, Space handbrake (hold it, press W, then let go for a quick start), C camera, N wet road, M manual gears (E and Q), H driver aids off,
  G everyday driving (gentle pedal, changes up near 2,800 rpm, hold Shift for full power),
  1-5 places to test, **B before/after**. 0-62, braking and laps are timed by themselves.
- **Checks > Save as a build sheet** writes `build-sheet.txt` with parts, rough prices, hours and warnings.

**Garage is also a game of its own**, with a career mode: [garage-windows.zip](https://github.com/willzac2001-hub/facet/releases/download/garage-latest/garage-windows.zip).
Its version, notes and icon are in `games/garage`; publish a new one by raising `games/garage/VERSION`.

How far to trust it: the standard cars are built from published weights, gear ratios, drag and engine figures, and the
Compare page shows published figures next to the simulator's. Part prices, weights and gains are typical estimates. Use it
to compare ideas, not to promise a number. The body shapes are simple likenesses. To add a part, add a line to
`demos/garage_parts.h`; the physics is in `garage_sim.h` and `garage_drive.h`.

## Very large worlds

`src/landscape.h` has two classes you can use in any demo. **Landscape** turns a height function into ground that is fine
near the camera and coarse far away. **Forest** draws near trees one by one; past a set distance, whole patches of forest
become a single voxel solid, built in the background and doubling in size with distance. Both skip what hills hide.
`demos/forest.cpp` is a short example. Raise or lower "Detail in the distance" to trade looks for speed.

The idea of merging distant forest into voxel patches comes from Toni Macaroni's Chlorophyll Engine. This is an
independent and much simpler version: polygons from voxels rather than tracing voxels on the graphics card.

## Blueprints

A project has **objects** and **logic**, shown as tabs.

- An **object** tab is a shape graph. Start with a basic shape, change it, Paint it, wire it into Shape Output.
  The model on the right updates as you drag numbers.
- The **Logic** tab is what happens. Start from a red event node and follow the white wire: On Start > Spawn.

| Do this | To |
|---|---|
| Right click, or Space | search for a node and add it |
| Right drag, wheel | move around, zoom |
| Drag from a pin | connect. Drop on empty space to list only the nodes that fit |
| Alt+click a pin or wire | disconnect |
| Drag a number (Shift faster, Ctrl finer) | change it |
| Click a number | type it, Tab goes to the next |
| Hover a pin while playing | see its value right now |
| C / F / Del | comment box around the selection / fit to view / delete |
| Ctrl+Z, Y, C, X, V, D, A, S | undo, redo, copy, cut, paste, duplicate, select all, save |
| F5 / Esc / F11 | play / stop / full window |

Edits apply while the game is running, so you can tune it live. Wires glow as they fire.

Wire colours: white runs things in order, green is a number, yellow a vector, pink a colour, red true/false,
teal a shape, blue a thing in the world.

Shapes are measured in units of about a metre, up to 64 across. For something bigger, raise Scale in Spawn.
Click Shape Output to choose the polygon method, or have Facet test them all and pick.

Projects are plain text files in `projects/`. **Export C++** writes a normal demo into `demos/`; rebuild Facet
and it is in the list. From a terminal: `facet --open "projects/Crystal Catcher.facet" --play`, or
`facet --export PROJECT.facet demos/mine.cpp`.

To add your own node, add one entry to `src/nodes.cpp`. Search, running and export all pick it up.

## Updates and versions

When a new build is out, a small card offers it in any demo: click **Update now**, or press F9 while driving or
fighting. In the editor, use the button showing the version number. Facet downloads the build from this repo's Releases page, checks it against its published fingerprint, installs it and
restarts. The build it replaced is kept, so the same menu can switch back. From a terminal: `facet --update` and
`facet --go-back`.

- If that doesn't work, close Facet and double-click `update-facet.bat` in its folder.
- Your projects are never changed by an update.
- If you edited an engine file, the update replaces it and puts your copy in `backup/files`. If you plan to change
  the engine itself, use a git clone and `git pull` instead.
- At start, Facet asks GitHub for the newest version number and sends nothing about you. You can turn that off in
  the same menu.

**History** lists every save of the open project (the newest 100) and brings any of them back.

### Publishing a new build

1. Change the number in `VERSION` and add its bullet points to `CHANGELOG.md`. They appear in the update menu.
2. Push to `main`. GitHub builds Facet on Windows, runs the tests, and publishes it if that number is new.

The repo has to be public for the button to work, because Facet downloads without signing in.

## Build

Visual Studio 2022 with "Desktop development with C++": File > Open > Folder, pick this folder, choose
`facet.exe`, press Run. Pick the Release configuration for real speed.

Or from a terminal:

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

Linux needs the X11 and OpenGL development packages. `-DFACET_NATIVE=ON` tunes for your own CPU.

## Choosing the maths

| Method | Good for | Weak at |
|---|---|---|
| Marching Cubes | smooth shapes, low cost | rounds off sharp corners |
| Marching Tetrahedra | simplest rules, no special cases | about 3x the triangles |
| Surface Nets | terrain, rocks, anything rebuilt live | softest result |
| Dual Contouring | machines, buildings, hard edges | about 2x the time of Marching Cubes |
| Greedy Voxels | block worlds | only blocks |
| + `simplify` | removing triangles from flat areas | slower to build, so do it at load time |

To decide with numbers, run `facet --bench 128`, or press B in the lab. V changes the goal between speed,
fewest triangles, accuracy and balanced. The bench also self-tests that meshes are watertight, that
neighbouring chunks join, and that skipping empty space does not change the result.

    MeshSettings s;
    s.mesher   = Mesher::DualContouring;
    s.simplify = 0.05f;               // allowed error, in cells
    MeshData m = polygonize(field, bounds, 96, s);

`Field::lipschitz` says how fast your distance function can change (1 for the shapes in `sdf.h`). It lets the
sampler skip empty space. If you add noise and see holes, raise it to 2 or so; 0 turns skipping off.

## Make a demo in C++

1. Copy `demos/hello.cpp`, rename the class and the last line.
2. Rebuild. Every `.cpp` in `demos/` is found automatically.
3. `facet --demo yourid` starts straight in it. To share it, send `facet.exe` and `shaders/`.

`facet --demo city --shot pic.png --size 1920x1080 --time 12` renders a still without opening a window.

## Where things are

| File | |
|---|---|
| `src/geometry.*` | the polygon methods, simplifier and benchmark |
| `src/renderer.*` | culling, detail levels, shadows, lighting passes |
| `src/nodes.cpp` | every blueprint node |
| `src/blueprint.*` | graphs: saving, running, C++ export |
| `src/world.*` | spawned things, simple physics, events; used by graphs and exported C++ |
| `demos/editor.cpp` | the editor's user interface |
| `src/audio.*` | sound synthesis and mixing |
| `demos/wastes*` | the game: rules in the .h files, everything you see in the .cpp |
| `src/engine.*` | window, camera, demo interface |
| `src/sdf.h`, `src/vecmath.h`, `src/jobs.h` | shapes, vectors and noise, thread pool |
| `shaders/` | everything visual, editable live with F5 |

## Where the speed comes from

- Empty 8x8x8 bricks are skipped after a single distance check.
- Meshing and culling run on all CPU cores; terrain rebuilds in the background.
- 24 byte vertices, and 16 bit indices when they fit.
- Identical objects are drawn together, each with its own culling and detail level.
- Lighting costs depend on pixels, not triangles. Fog, occlusion and reflections run at half resolution.
- Sky and clouds are computed once and reused until the weather or sun changes.

## Not included yet

Sound nodes in blueprints, sound outside Windows, stacking or rotating physics (things fall, bounce and touch, but don't pile up), skinned character animation,
and loading models or textures. In blueprints: breakpoints, and grouping nodes into your own functions
(On Message with Send Message covers the simple cases).

GLFW is under the zlib licence (see `third_party/glfw/LICENSE.md`).
