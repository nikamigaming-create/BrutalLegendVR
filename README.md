<p align="center">
  <img src="docs/media/banner.jpg" alt="Brütal Legend VR: step into the metal" width="100%">
</p>

<p align="center">
  <b>Don't play as Eddie Riggs. Be him.</b><br>
  A free VR mod for the Steam version of Brütal Legend.
</p>

<p align="center">
  <a href="https://github.com/nikamigaming-create/BrutalLegendVR/releases/tag/v0.1.0-preview.6"><b>Download Preview 6</b></a> ·
  <a href="docs/VR_CONTROLS.md">Controls</a> ·
  <a href="docs/TROUBLESHOOTING.md">Help</a>
</p>

---

You look down. Those are Eddie's hands, and they do what yours do.

There's a very large axe in the right one, and the druids have noticed.

## What it feels like

🪓 **Swing the axe.** Not a button press: your arm, your swing, and the game's
own hits and damage on the other end.

🎸 **The guitar is really there.** Grab the neck, slide your hand along it, and
strum. Your strokes set off the game's own attacks and solos. Hang it where you
like on your body and it stays put.

🤘 **Two fists, one earthquake.** Squeeze both grips for an Earthshaker.

🚗 **Drive the Deuce.** Grab the wheel and turn it.

🔥 **Run the stage.** Give orders, call your build wheel, and take to the air
over your own crowd.

## Coming in the next preview

These are in the source now, and not yet in the Preview 6 download:

- **A new opening.** The hands from the opening film lift off the table and
  become yours. Open the album and it pulls you onto a stage under a burning
  sky, with fire pots, stage lights and smoke.
- **The Guardian of Metal drops by.** He watches you, waves, and has opinions
  about being poked. You can steal his sunglasses. He will want them back.
- **Movies you sit in.** Story scenes play on the big screen in that room.
  Pause one and look around.
- **Weapons on your back.** Axe over the right shoulder, guitar over the left.
  Reach back, squeeze, pull.
- **An axe with weight.** Lazy wrist flicks do nothing. Swing from the arm and
  it bites, holds for a moment, and comes back the other way.
- **Hands that hold on.** Fingers curl joint by joint until they meet the axe,
  the guitar neck, the wheel or the shifter. Elbows and wrists bend like yours.
- **A shifter worth slamming.** Grab the Deuce's shifter, haul it back, and the
  nitro lights.
- **Eddie's mouth.** Pick one of his lines from a wheel and let it fly.

## Get in

You need the Steam version of **Brütal Legend**, a Windows PC, and a PC VR
headset with Touch controllers.

1. Start Brütal Legend normally once, then close it.
2. Download and run
   **[BrutalLegendVR-0.1.0-preview.6-Setup.exe](https://github.com/nikamigaming-create/BrutalLegendVR/releases/tag/v0.1.0-preview.6)**.
3. Open **Brütal Legend VR**, choose your `BrutalLegend.exe`, and press
   **Prepare / repair game**.
4. Connect your headset and press **Play VR**.

Prefer no installer? Grab the ZIP from the same page and run **Setup VR.cmd**.

Your saves are left alone, and **Uninstall VR.cmd** puts the game back the way
it was. The mod contains none of the game's files: it builds Eddie from your
own copy.

## What does this button do?

<p align="center">
  <img src="assets/ui/default-controls.png" alt="Default Touch controls for both hands, solos, driving and stage commands" width="760">
</p>

Hate a button? Change it. Every control can be remapped while you play, with
**Remap Controls.cmd**.

## Before you jump in

This is an early preview, and it's still rough in places.

- Quest Link and Air Link with Touch controllers is the main setup. One tester
  has Virtual Desktop working. SteamVR hasn't been tested on a real headset yet.
- Most testing so far happens in a headset simulator. The full campaign,
  complete stage battles and online play haven't been checked from start to end.
- Weapons unlock when the story gives them to you, so a new game starts with
  empty hands.

Hit a problem? Press **Export support ZIP…** in the launcher and
[open an issue](https://github.com/nikamigaming-create/BrutalLegendVR/issues)
with what you were doing. The [help page](docs/TROUBLESHOOTING.md) covers the
rest.

## Build it yourself

Visual Studio 2022 with Desktop C++, CMake 3.20+ and Python 3.11+:

```powershell
git clone --recursive https://github.com/nikamigaming-create/BrutalLegendVR.git
cd BrutalLegendVR
.\scripts\build.ps1
python -m pip install -r requirements-release.txt
python scripts/blvr_setup.py
```

How it works, runtimes, diagnostics and packaging are in the
[technical notes](docs/TECHNICAL.md).

---

<sub>Made by Nikami. An unofficial fan mod, not affiliated with or endorsed by
the makers of Brütal Legend, which belongs to its respective owners. Original
code and artwork are under the MIT license;
<a href="THIRD_PARTY_NOTICES.md">third-party parts</a> keep their own.</sub>
