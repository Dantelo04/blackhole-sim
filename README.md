# Black Hole Simulator

A real-time, ray-traced 3D simulation of a Schwarzschild black hole in C++ and OpenGL 4.3, with
interactive demos of **spaghettification** (tidal disruption) and **relativistic orbits**.
It is built to run smoothly on mid-range GPUs such as the **GTX 1650**.

![Free view](docs/hero.jpg)

| Spaghettification | Orbit lab |
|---|---|
| ![Spaghettification](docs/spaghetti.jpg) | ![Orbit lab](docs/orbits.jpg) |

## Run it (Windows)

1. Install **Visual Studio 2022 Community** (free) with the workload **"Desktop development with C++"**.
2. Double-click **`run.bat`**.

The first run compiles everything, which takes about a minute. After that it starts almost
instantly. Nothing needs to be downloaded: all libraries are included in `third_party/`.

* `run.bat clean` rebuilds from scratch (use this after updating Visual Studio).
* The compiled program is `build\Release\BlackHoleSim.exe`, with its `shaders` folder next to it.
  You can copy that whole `Release` folder anywhere.
* On laptops the program asks the NVIDIA driver to use the GTX GPU automatically.

Linux: `./run.sh` (needs `cmake g++ libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl-dev`).

## What you are looking at

Every pixel follows a light ray backwards from the camera along the **exact photon geodesic** of a
non-rotating black hole, so everything below emerges from the physics rather than being painted on:

* **The shadow**, about 2.6× wider than the event horizon, because light passing closer than
  r = 3M spirals in.
* **The lensed far side of the accretion disk**, bent over the top and under the bottom of the hole.
* **Photon rings**: thin bright rings made by light that circled the hole once or more.
* **Relativistic beaming**: the side of the disk moving towards you is brighter (and bluer in the
  *Physical* colour mode).
* **Gravitational lensing of the sky**: stars near the hole smear into arcs and an Einstein ring.
* Particles and orbit trails are lensed too, including the **secondary image** formed by light that
  went around the far side of the hole.

## Demos

| Key | Demo | What it shows |
|---|---|---|
| 1 | **Free view** | The black hole, disk and lensed galaxy. Camera presets and every visual parameter in the UI. |
| 2 | **Spaghettification** | A star, rocky planet or "astronaut" on a parabolic orbit. Inside the tidal radius (red ring) tides beat self-gravity and it is pulled into a long stream; part of it is swallowed and part flung away. Presets: full / partial disruption, swallowed whole, deep plunge. |
| 3 | **Orbit lab** | Launch test particles: circular orbits, the ISCO at 6M, precessing rosettes, zoom-whirl orbits, unstable orbits, plunges, escapes, or a swarm. Live readout of energy, angular momentum, **time dilation** and an **effective-potential plot**. |

## Controls

| Input | Action |
|---|---|
| Left-drag | Orbit the camera |
| Right / middle-drag | Pan  (**C** re-centres) |
| Mouse wheel | Zoom |
| Space | Pause / resume |
| 1 / 2 / 3 | Switch demo |
| R | Restart spaghettification / launch a particle |
| F | Follow the object |
| L | Lensing on/off (see what straight-line light would look like) |
| D | Accretion disk on/off |
| O | Auto-orbit camera |
| H | Hide the UI   (F1: help window) |
| F11 | Fullscreen |
| F12 or P | Screenshot (saved to `screenshots/` as .bmp) |
| F5 | Reload shaders |

## Performance

The **Graphics** tab has Low / Medium / High / Ultra presets. *Auto resolution* is on by default: it
measures GPU time each frame and lowers or raises the internal render scale to hold about 60 fps.
On a GTX 1650 at 1080p, *High* should run at or near full resolution. If it feels slow, choose
*Medium*, or lower *Max ray steps*.

## How it works

| Part | Technique |
|---|---|
| Light rays | `shaders/blackhole.frag`: RK4 integration of d²x/dλ² = −3M h² x / r⁵ (the Cartesian form of the Binet equation u'' + u = 3Mu²), adaptive step ∝ r. Outgoing rays stop at r = 40M and the remaining bend is added analytically. |
| Accretion disk | Thin disk with a Novikov–Thorne-like flux profile, procedural turbulence with Keplerian differential rotation (two cross-faded phases so it never winds up), Doppler + gravitational shift, emission/absorption compositing for every crossing. |
| Sky | Procedural stars, Milky Way and nebulae baked once into an HDR cubemap (`skygen.frag`). |
| Lensed particles | `raytable.comp` integrates 2048 photon paths (one per launch angle) whenever the camera distance changes. Each particle then finds its on-screen image by bisection in that table (`lens.glsl`), giving correct lensing and secondary images for tens of thousands of points. |
| Massive particles | `src/physics.h`: exact Schwarzschild orbits, a = −M x / r³ (1 + 3L²/r²), adaptive RK4 in proper time; CPU, multi-threaded with OpenMP. |
| Spaghettification | Self-gravity modelled as a harmonic pull towards the object's centre (exact for a uniform sphere), released layer by layer once tides win. |
| Post-processing | HDR, physically based bloom (13-tap down / tent up), ACES tone mapping, vignette, film grain. |

Units: G = c = M = 1. The horizon is at r = 2M, the photon sphere at 3M, the ISCO at 6M.
For a 10-solar-mass black hole, 1M is about 15 km and 49 µs.

## Project layout

```
run.bat / run.sh       one-click build and run
CMakeLists.txt
src/                   C++ (app, renderer, physics, demos, UI)
shaders/               GLSL (ray marcher, sky, lensing table, particles, post)
third_party/           GLFW 3.4, GLAD (GL 4.3 core), GLM 1.0.1, Dear ImGui 1.91.9b
```

### Command-line options (handy for screenshots)

`--width W --height H --demo 0|1|2 --preset N --quality 0-3 --sky 512|1024|2048 --simulate T
--yaw A --pitch A --dist D --no-ui --no-vsync --frames N --screenshot file.bmp`
