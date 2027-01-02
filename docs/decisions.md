# Decisions

Choices made while building, with the reasons. The fixed decisions are in `CLAUDE.md` and the design doc.

## Batch 9: media

### Videos are decoded in the render process

The UI process only sends file paths (and preload requests) over the render link. `lumen-render` opens, decodes and draws each video itself, with Qt Multimedia's FFmpeg backend.

- **Why:** the decoded frames stay on the GPU next to the compositor (VA-API, D3D11 or VideoToolbox textures), with no copy of 1080p frames between processes. A UI crash or freeze cannot stop a video, which is the same reason the renderer is separate in the first place.
- **Cost:** the UI does not see the frames. Preview and Live show a thumbnail of the video (made on import), not the moving picture.
- The UI process decodes one frame per file when importing, only to make the thumbnail and read the length.

### Preload in Preview

When the slide in Preview (the one Space sends next) is a video, the UI asks the renderer to `preload` it. The renderer opens it in a hidden player and decodes the first frame, and keeps the last two. Measured with `tst_video_start` (renderer receiving the scene to first frame, offscreen): 1080p VP9 took about 145 ms cold and 25 to 32 ms preloaded. The requirement is under 200 ms from the click; the UI adds under 50 ms (batch 5).

### Reference PC

The "2-hour loop with zero dropped frames" test runs on the developer's laptop: Intel i5-1155G7 with Iris Xe graphics, 16 GB RAM, Fedora 45, Wayland, OpenGL RHI, VA-API (intel-media-driver). The result is in `docs/test-results/`.

### Codecs

On Fedora the free Intel driver decodes VP9 (and AV1/HEVC on newer chips) in hardware but H.264 is decoded in software (OpenH264), because of patents. Windows (D3D11/DXVA) and macOS (VideoToolbox) decode H.264 in hardware. The soak test uses a VP9 loop so the reference run uses the hardware path; `LUMEN_REQUIRE_HW=1` makes it fail if any frame does not.

### How dropped frames are counted

Each frame's presentation time says where it sits in the video. If the next frame shown is more than 1.5 frame lengths later, the frames in between were skipped. A jump back to the start is a loop; frames missing before the end or after the start count as dropped. A gap of more than 100 ms between shown frames counts as a stall.

### Motion backgrounds

**Use as background** plays a video looped and muted on the Background layer. While the operator has chosen a background, themed items no longer replace it with their theme's background; Clear Background (F1) hands control back to the themes. Videos sent as slides go on the Media layer with sound and play once; Clear Slide stops them too.

## Batch 10: presentations

### Slides come in as pictures

As the design doc says, imported decks become one picture per slide (1920 wide, or fitted to 1080 high for upright pages), shown on the Media layer like any picture. Text in them cannot be edited in Lumen; the native slide editor is for Lumen's own slides.

### PowerPoint: office program if installed, else Lumen's own drawing

No free library draws `.pptx` slides faithfully. Chosen with the user:

1. On Windows with PowerPoint installed, PowerPoint converts the deck to PDF (through its automation interface, without a window). Not tested yet: no test machine has PowerPoint.
2. Otherwise, if LibreOffice is installed, it converts the deck to PDF, with a profile of its own so a LibreOffice the user has open is untouched.
3. Otherwise, or if the converted PDF has the wrong number of pages, Lumen draws each `.pptx` slide itself: backgrounds, pictures, filled shapes and text with sizes, colours, bullets and alignment taken from the slide, its layout, master and theme. Charts, tables, SmartArt and effects are not drawn. The import report says the slides were drawn by Lumen.

The PDF is drawn with Qt PDF. `.ppt` and `.odp` files need an office program; Keynote files need exporting to PDF first.

### Show order and hidden slides

The order comes from the slide list in `ppt/presentation.xml`, not from the slide file names inside the zip (they keep their creation order when slides are moved). Hidden slides are left out, as in a slide show; the report says how many.

### Reading the zip

`.pptx` files are zip archives. Qt's own zip reader (`QZipReader`) is private API, so it may change between Qt versions; it is used in one file (`pptxreader.cpp`) to keep any change small. The build needs Qt's private Gui headers (`qt6-qtbase-private-devel` on Fedora; included in the official Qt installers).

### Sample decks

`tests/data/decks/make_decks.py` writes the sample decks with the Python standard library. Each slide has its own background colour and the slide files are named out of order, so the tests check the order from pixels, both through LibreOffice and through Lumen's own drawing.

## Batch 11: plans, .lumen files, autosave and backups

### Saving

Every change to a plan or the library is written to SQLite inside a transaction as it is made; there is no unsaved state to lose. The library now uses `synchronous = FULL`, so a change is on disk when its transaction ends even if the power fails straight after (church buildings lose power). The "autosave every 30 seconds" requirement covers what is not data: which plan and item are open. That is saved to `library.db.session.json` every 30 seconds and whenever a plan is opened, and reopened on the next start, so a restart after a crash comes back where the operator was.

### Backups

A backup is a complete copy of the library database (SQLite `VACUUM INTO`, which works while the library is open). One is made at start-up and then checked hourly; a new one is made once a day has passed since the last. The newest 14 are kept, in `backups` beside the library by default (setting `backups/folder`; a second drive or USB stick is safer). Media files are not copied: they stay where they are, and the `.lumen` export bundles them when they need to travel.

Restoring cannot swap the database under a running app, so it restarts: the choice is recorded beside the library, and on start-up (before the library is opened) the backup is checked and copied into place. The replaced library is kept as `library-before-restore-<time>.db`, so a restore can itself be undone. If the library fails SQLite's check at start-up it is set aside as `library-damaged.db` and Lumen starts with an empty one, so a service can still run, and the backups are there to restore.

### .lumen files

A zip archive with `lumen.json` (the plan and its presentations) and the media files; the format is in `docs/lumen-file.md`. Importing always adds a new plan and reuses presentations and media the library already has, so importing a weekly plan from the worship leader does not pile up duplicate songs. Themes are referred to by name. Large videos are read into memory while exporting (Qt's zip writer works that way); fine for typical files, to revisit if multi-gigabyte videos become common.

### Plan menu

The mockups show no plan controls, so the "+ Add" button in the Service Plan header became a **Plan** menu: New, Open, Rename, Duplicate, Add header, Export, Import, Back up now and Restore. Right-clicking an item moves it, edits its notes or removes it. Notes show under the item in the plan.

## Batch 12: timers, messages, output, AppImage, offline

### What stands in for the MVP gate

The batch's "Done when" is a field trial (10 pilot churches, 4 Sundays, zero output failures) that only people can run. Chosen with the user, the automated stand-in is `tst_rehearsal`: the real operator window drives a real `lumen-render` through a whole service again and again (countdown slide and timer, motion background, every item of the sample service slide by slide, a video, a PowerPoint deck, a message, Logo, Black, Clear All). Any change not on screen within a second, any renderer restart and any dropped video frame is a failure. Routine runs last 90 seconds (about 13 services and 530 changes); `LUMEN_REHEARSAL_SECONDS=3600` runs a full hour. The pilot itself is still the real gate.

### Timers are counted by the renderer

A timer goes to the output as wall-clock times (when a countdown ends, when a count-up started, or the value it is paused at), not as a stream of numbers. The render process works out what to show from its own clock every frame, so a timer keeps time if the operator window freezes, and the UI only sends something when the operator starts, pauses or resets it. Countdowns stop at 0:00. The three default timers are "Service start" (a countdown to 10:00), "Sermon" (30 minutes) and "Elapsed". Whether a timer is running is not saved; after a restart countdowns are back at their full time (countdowns to a time of day are unaffected).

### Messages

Basic messages (this batch) are a line of text in the top banner on the Messages layer, with the last eight kept for reuse. Templates with fields ("Parent of {number}") are batch 14.

### The output is on by default

The audience output starts with the app (setting `output/enabled`, default on; `--no-output` to skip it; `--output` starts it even when the setting is off). The **Main** light in the toolbar turns it off and on.

### Linux AppImage only

Chosen with the user: batch 12 builds an AppImage (with linuxdeploy) and leaves Windows and macOS installers, Flatpak, .deb and .rpm for later. AppImages need a glibc at least as new as the build machine's, so the CI job builds on Ubuntu 22.04. The AppImage has not been built on this laptop yet: running the downloaded linuxdeploy tools needs the user's permission.

### Offline check

`tests/offline_check.sh` (a CTest test on Linux) runs the real app and output under `strace` and fails on any internet socket (`AF_INET`/`AF_INET6`); local sockets for the render link, D-Bus and the display are allowed. It then runs both again in a network namespace with no network at all.

### Tests and stray renderers

Tests start renderers with `--watch-pid=<test pid>`, so a test that crashes or times out cannot leave a renderer playing video in the background (as happened during the batch 9 soak).

## Batch 13: stage display

### Its own render process

The stage display is a second `lumen-render`, started with `--stage` (server `<name>-stage`), not a second window of the audience renderer. A problem on the stage (a crash, a hung driver on that screen) cannot touch the audience output, which is the reason the renderer is separate in the first place. It costs one more process; both are small next to the video they decode.

### Stage state, not a second scene

The operator side sends a stage state (the item and slide on air, the next slide, group, key, notes, arrangement with the current part, a timer, a message, the layout; see `protocol.h`), not the audience layers. The stage renderer draws `render/Stage.qml`, laid out as `design/mockups/Stage.html`, and counts the clock and the timer from its own clock, like the audience timers. The state is sent only when it changes.

### Screens

The operator window is on the primary screen and the audience output on the first other one, so the stage goes on the second other screen; with fewer screens it opens as a window. It is off by default (setting `stage/enabled`) and turned on from the Stage popover (click the Stage light in the toolbar).

### Layouts

Three built-in layouts: Default (the mockup), Lyrics (now and next, large, for singers) and Clock (time and timer, large, for the speaker). The data model's StageLayout (stored widgets) waits for the layout editor in the full editor (batch 16).

### Messages to the stage

A message sent from the Stage popover shows only on the stage, never on the audience output; the audience banner (Message in the toolbar) is separate.

## Batch 14: props, lower thirds, messages with fields

### One props item, two parts

The Props layer holds one piece of content, so a prop is composed of two independent parts: a lower third (a name and a title) and a bug (a logo in a corner). The Props popover puts either up or takes it down without touching the other. Nothing else in the operator window writes to the Props layer, so props stay up across slides, items, Clear Slide, messages, Logo and Black; only Clear Props (F3), Clear All, taking them down, or deleting one removes them. What is up is read back from the scene, so the popover always agrees with the output.

Props are stored in the library in a new `props` table (schema version 4) with their settings as JSON. `tst_database`'s list of tables and `tst_repositories`' create-read-update-delete checks were extended for it (no earlier check was loosened).

### Lower third look

A dark band with an orange accent bar at the bottom left, the name in bold above the title, in Noto Sans like the slides. Themes for lower thirds (the theme target exists since batch 2) come with the full editor (batch 16).

### Message templates

Templates are Message rows ("Parent of {number}, please come to the nursery"); the fields are the names in braces, worked out from the text, so adding a template needs no separate field list. A message with an empty field is not shown. Three come built in (nursery, car lights, welcome). Any message can run as a ticker, scrolling across the banner, instead of standing still.

## Batch 15: stream output with alpha, key and fill, NDI

### A render process of its own, drawn off screen

The stream output is a third `lumen-render`, started with `--stream`. It draws only the Slide and Props layers (Background, Media, Messages and Masks are left out and decode nothing) on transparency, off screen, with Qt Quick's software renderer straight into a picture with an alpha channel. The stream carries text and pictures, never video, so software drawing is cheap, repaints only what changed, and leaves each frame in memory where key and fill and NDI need it (a GPU renderer would need a read-back from the graphics card every frame). Black takes the stream to full transparency; Logo does not apply to it.

The app's bridge to the stream follows the show (`OutputBridge::follow`) but never adopts the stream's scene, so only the main output's renderer decides what is on air after a UI crash.

### Key and fill

For switchers without alpha input: the fill is the picture over black, the key its transparency as grey. They show in two windows, or fullscreen on two spare screens (after the audience output's and the stage's).

### NDI: the user's runtime, loaded at run time; experimental

Chosen with the user: no proprietary SDK ships with Lumen (it is GPL-3.0). The NDI plugin loads the NDI Runtime the user has installed and calls its exported C functions, declared in `render/ndisink.cpp`. It has not been tested with a real runtime (none was available), so it is behind the `experimental/ndi` setting, off by default, and the Stream popover says so. Without the runtime it only reports that it is missing (tested).

### SDI (DeckLink): not yet

Blackmagic's DeckLink API is a set of C++ COM interfaces whose declarations come only with the DeckLink SDK; there is nothing to compile against without it, and no card to test with. The stream output's frames are ready for a DeckLink sink when the SDK is available.

## Batch 16: the slide editor

### Drafts and Save

The editor works on a draft of one presentation and writes nothing until Save; Cancel throws the draft away. Save replaces the presentation's groups, slides and elements in one transaction and keeps its id, so plans that use it carry on (a plan item's chosen arrangement falls back to the default if the arrangement was rebuilt). Edit mode still never reaches the screen; it hides the Preview and Live panel, as in the editor mockup, and keeps the service plan to pick what to edit.

### Composed slides

Slides presentations made or changed in the editor hold positioned elements (text, shape, image, video, clock, timer) on a 1920 x 1080 grid. Every element the editor makes carries a style, and a slide with any styled element is sent to the output as composed content: the element list, drawn by `ComposedSlide.qml` in the shared Lumen.Slides module, so the output, the Preview and Live frames and the editor canvas look the same. Clocks and countdowns are counted from the renderer's own clock (the countdown rule is also in `timertext.js`, matching `core::show::timerText`). Older slides (songs, scripture, imported decks, the sample service's slides) have no styled elements and keep their look.

### Songs

Songs are edited as lyrics text, as in the mockup: a blank line starts a slide within a group and a line like [Verse 2] starts a group. The editor turns that into the song importer's terms ("---" between slides) and saves through the same parsing and auto-split rules as importing, then rebuilds the default arrangement and the search entry. Song slides keep their theme's look; the Insert tools are for slides presentations.

### On by default

After batch 16 the user chose to show Edit mode by default; `experimental/editor` set to false hides it again.

## Batch 17: songs from EasyWorship, ProPresenter and OpenLP

### Test libraries, not real ones

No real libraries were available, so (as the user chose) the tests use libraries written by `tests/data/libraries/make_libraries.py` in each program's layout: OpenLP's `songs.sqlite` (songs, authors, authors_songs; lyrics as OpenLP's verse XML with a verse order), EasyWorship 6/7's `Songs.db` and `SongWords.db` (lyrics as RTF), and ProPresenter 6 and 5 XML documents. They show the importers read those layouts; real libraries may hold things the test files do not (other RTF, older or newer schema versions). The first real libraries should be tried as soon as there are any, and their quirks added to the test files.

### What is read

- OpenLP: title, authors (display names), copyright, CCLI number, verses by type (v, c, b, p, i, e, o) with OpenLP's [---] slide breaks, and the verse order.
- EasyWorship: title, authors (split at ; , / and "and"), copyright with the administrator, the reference number as the CCLI number, and the lyrics: RTF turned into text (Windows-1252 and \u characters decoded), section names on their own line, a blank line between slides (the editor's rule, now shared in `slideBreaksFromBlankLines`).
- ProPresenter 5 and 6: the CCLI fields, each group as a section (common names such as "Verse 1" or "Chorus" become Lumen's labels), each slide's text (plain text where stored, else the RTF), and the first arrangement as the play order.

### ProPresenter 7 and SongSelect

ProPresenter 7 stores documents as protocol buffers with no published schema; a reader built from guesses could only be tested against files built from the same guesses. The importer says so and points to ProPresenter's text export. SongSelect waits for the CCLI partner agreement, as the design doc says.

## Batch 18: sharing plans and songs on the local network

### Direct, with a code, off by default

Computers talk directly over TCP on the local network; there is no server and nothing leaves the building (CLAUDE.md allows LAN features). Sharing is off until the operator turns it on, and then the computer shows a six-digit code that another computer must give to see or send anything, so other people on a church's Wi-Fi cannot browse the library. After five wrong codes a computer has to wait a minute (six digits cannot be guessed like that). The offline check still passes, because a computer that is not sharing announces nothing.

### Finding each other

Sharing computers announce themselves every two seconds on a local multicast group (239.255.76.77, UDP 45459); the Share popover listens while it is open, so a computer can find others without sharing itself. Where multicast is blocked (some guest Wi-Fi, a loopback-only test), the address can be typed in; the popover shows it on the shared computer.

### What travels

A `.lumen` file (batch 11): a plan with its songs, slides and media, or chosen songs without a plan (the file then has no "plan" and importing adds none). Importing reuses songs and media the library already has, so copying next week's plan does not duplicate the songs. Transfers wait in a local event loop, so the window keeps drawing; the outputs are separate processes and are never affected.

### Two PCs, no internet

`tst_sharing` runs a second process with its own library as the other PC: a plan is copied from it, songs are copied, and a plan is sent to it, over TCP. CTest also runs it as `tst_sharing_offline`, inside a network namespace with nothing but loopback (`tests/no_network.sh`), where the exchange works and only multicast discovery is skipped. On the real network the discovery test found the other computer. Two physical PCs have not been tried yet.

## Batch 19: phone remote, OSC, MIDI and the HTTP API

### One set of commands

The phone remote, the HTTP API, OSC and MIDI all go through `LiveControl`, which calls the same operator actions as the keyboard and the window. So they behave the same, and, like the keyboard, never send anything live in Edit mode.

### The phone remote is a web page

Lumen serves one self-contained page (`app/operator/remote/remote.html`, built in) from a small HTTP server of its own on the local network: no app to install, nothing from the internet. The page polls `/api/state` and posts commands. Off by default; when on, it shows a six-digit code (as with sharing; five wrong codes and a minute's wait), which the phone gives once (`?code=` in the link works too, for a QR code later). A small built-in server was chosen over Qt HttpServer to add no module for CI and the installers to carry.

### OSC

UDP (port 8000 by default), messages and bundles, int/float/string/bool arguments. Numbers are 1-based (`/lumen/slide 1` is the first slide), as people count; the HTTP API is 0-based like JSON arrays. A button that sends 1 on press and 0 on release acts once. No code: OSC tools have no way to send one, so it is off by default and should be turned on only on a trusted network.

### MIDI

RtMidi 6.0.0 (MIT, `thirdparty/rtmidi`, unchanged) gives MIDI input on Linux (ALSA), Windows (Windows Multimedia) and macOS (CoreMIDI); without ALSA headers Linux builds without MIDI and the popover says so. Every MIDI input is listened to, and new devices are picked up within three seconds. Default notes (C4 next, B3 previous, D4/A3 next/previous item, E4 clear slide, F4 clear all, G4 black, A4 logo; program change N selects item N); a note acts on press, a control change on its rise past 64 (foot pedals). Learn gives an action the next message and takes that message from any other action. The test drives Lumen from a virtual MIDI device (an ALSA virtual port); no hardware controller has been tried.

## Batch 20: timecode cues

### The render process runs the cues

The operator side sends the whole timeline at once (the track, and every cue's slide as content) as cued content on the Slide layer. The render process plays the track and, every frame, shows the cue whose time has come, with a cut: a cue appears on the first frame at or after its time, without waiting on the operator window, which could be busy. Slides only go forward within a run.

### Keeping to the audio

Qt's media player reports the track's position in steps of one audio buffer (about 85 ms here), each the end of the buffer just handed to the sound card. So the timeline's clock is the render clock, started when playing starts, and eased towards the middle of each step; a difference over 250 ms (a stall or a seek) is jumped. Measured here: every cue on its frame (0 to 15 ms after its time at 60 frames per second), the clock within 34 ms of the audio's reported position. The audio device's own delay is not known to Qt, so a sound system with a long delay will hear slides early by that delay; a per-output offset can be added if churches need it. Without a track, or without an audio device, the render clock alone keeps time.

### Cues are kept with the item

In the presentation's metadata ("timeline": the backing track's media asset and the cues as times and slides in play order). A changed arrangement can point cues at other slides; the Cues popover shows each cue's slide so this is visible. `.lumen` files carry the track and the cues.

### External timecode

Following an external clock (MIDI timecode or LTC from a playback system) is not in this batch; the cue runner takes its clock from one place, so MTC through the MIDI input (batch 19) is the natural next step.

## No sample content in the app

The app once had `--design-preview`, which loaded the mockup's sample service into a temporary library to compare the window with `design/mockups`. It was removed before the first release so the app ships no sample or mock content: a first start shows an empty library. The sample service is now test data only (`tests/support/sampleservice.cpp`), used by the operator tests.

## The screen setup

Which screen shows the main output and which the stage display used to follow a fixed rule (the first screen that is not the operator's, then the next), changeable only with a command-line option. Volunteers could not tell which screen was which, so a **Screens** panel now opens the first time a set of screens is connected: each screen shows its number in large type, and the operator gives each a role. The roles are remembered per set of screens (by connector, monitor model and size), meeting the design doc's "output windows restore to the right screens automatically".

- The labels are drawn by the renderer on the screens it is on (protocol v10 "identify") and by the operator window elsewhere, so a label never hides behind a fullscreen output.
- A running output moves with the protocol's "screen" command instead of restarting, so the picture is kept. Showing windows do not move between screens reliably on every platform, so the renderer hides, moves and shows the window again: a blink, only during setup.
- The operator window stays on the primary screen; choosing the operator's screen is left to the system's display settings.

## Update checks

The design doc makes update checks optional and forbids updating during a service. Lumen's check is off by default (so a fresh install makes no network connection: `offline_check` still passes) and runs only when the operator asks or turns on "Check when Lumen starts". It reads GitHub's "latest release" for the repository (drafts and pre-releases are left out) and compares versions. It never downloads or installs: "Download" opens the release page in the browser, and the operator installs the new version when it suits them, never in the middle of a service. The request carries only a `LumenPresenter/<version>` user agent. Rolling back is installing the previous release from the Releases page.

## Following MIDI timecode

Production teams run backing tracks and lights from one timecode, so timecode cues can follow MIDI timecode (MTC) from another device instead of Lumen's own track. The render process listens to MIDI and decodes the timecode itself (`core/midi/mtcinput`, `core/show/timecode`), following the design rule that whatever counts time for the audience lives there: the slides keep following even if the operator window freezes. The operator window listens only while recording cues, to time them by the timecode.

- The decoder takes eight quarter frames (two frames' worth) for a position and adds the 1¾ frames they took to arrive; between positions the render clock carries on, and small differences are eased out as with audio. A gap of more than 250 ms means the timecode stopped, and the timeline stops with it. A full-frame message, or a position more than four frames from the expected one, is a locate: cues may then go back.
- Cue time 0 is a timecode the operator gives (usually 01:00:00:00, the convention for program start). Pieces arriving out of order, as when the sender plays backwards, are ignored until a clean run.
- LTC (timecode as audio) is not read yet.

## One click for media; cues out of the way; a window that fits

After trying 0.1.0 the user asked that a chosen video start at once, found timecode cues confusing, and found the window not responsive.

- A video or picture clicked in the Media tab, or a media item clicked in the plan, now goes live at once; other items still only show their slides until one is clicked (a song's slides are many, a video is one). Edit mode never goes live. Pointing at a video card has the output open it ahead of time.
- The Cues button is hidden unless `experimental/timecodeCues` is on; the feature, its timecode following (MIDI) and tests are kept. LTC following was built on a branch (`ltc-follow`) and is parked there, not merged.
- Panel sizes follow the window, and the borders between panels drag (double-click: default). The toolbar drops its F-key hints below 1500 px and shortens the Clear buttons below 1250 px, so all buttons and the output lights fit down to the 1024 x 640 minimum (they used to hide the output lights below 1360 px). Preview and Live shrink so the Previous / Next buttons always show. Buttons and slide thumbnails react to the pointer. `tst_mainwindow` checks the layout at five sizes.

## Preview first; scripture beside the window; transitions

A second round of the user's testing:

- A click puts a song, video, picture, scripture or plan item in Preview; a double-click (Shift+Enter for scripture) puts it on the screen at once. This replaces one-click-live for media, which the user found too quick.
- Scripture opens in a window of its own and stays open, so the operator window stays usable and passages can be looked up one after another. Typing ahead suggests the passage (`completeReference`): exact names and abbreviations first, then the most read book whose name starts with the typing (so `j` is John); Space takes the book, chapter and verse in turn, and types an ordinary space once a verse is typed (so `jn 3 16-18` still works).
- Each video plays once (stopping on its last frame) or loops until cleared. The choice is the presentation's `videoLoop`, Play once by default; the import's own "short clip" flag still marks motion backgrounds.
- Transitions: Fade, Push, Push up, Wipe and Zoom, drawn by the renderer from each layer's progress, chosen in the Transition box (which only showed "Cut" before) and remembered. Only a real change of transition changes the scene, so a cut at start sends nothing.

## The safety keys always work (QA pass, 2026-11-26)

F1 to F7 (Clear background, slide, props, messages, all; Logo; Black) are application-wide shortcuts: they work while the library search, a popover, the scripture window or the Screens setup has the keyboard. Before, batch 5 blocked every shortcut while typing in the search box, and the Screens setup blocked all keys. Characters (letters, numbers, Space) still never change the screen while typing, but a key that blacks the screen must never sometimes do nothing. `tst_operator_window::shortcutsPauseWhileSearching` and `tst_screens::panelInTheWindow` were updated to say so.

Page Down and Page Up skip headers (no slides, so Space would do nothing there) and return to the plan from a library song or scripture; batch 5's `pageDownSelectsTheNextItemWithoutGoingLive` expected Page Up to land on a header and was updated. The full report is [qa/2026-11-26.md](qa/2026-11-26.md).

## Outputs report back

The operator window asks each output for its status once a second with `RenderLink::ask`, which never waits (a busy or frozen output cannot stall the operator window). The status says which videos could not be played (the renderer's media players report errors; an error is kept until that video is off the screen) and which screen the output is really on. Live and Preview show a failing video; the screen setup compares the real screen with the one given, and on Wayland offers to run the outputs through XWayland (`-platform xcb`, setting `output/xwayland`), as the design doc's placement fallback.


## A slide card goes live on one click (QA pass, 2026-11-26)

Songs, media, scripture and plan items go to Preview on a click and live on a double-click, but a slide card in the grid still goes live on a single click. The slide grid is the live surface: once an item is chosen its slides are what the operator fires, one after another, as in ProPresenter and EasyWorship, and a double-click there would slow every slide of every song. Preview already shows the next slide. Kept as it is.

## Scripture side by side, fit and reference position

From the Scripture mockup: a second translation side by side, Verses per slide "Fit to slide", and the reference below the text, above it, or with the text in the lower third (for a stream or camera picture). Side by side slides are composed content (two text columns and a footer, laid out in the theme's text areas, see `sideBySideElements`), so they need no new renderer support; added to the plan they are stored as styled text elements, so scripture presentations may now be composed like editor slides. The reference position is stored in the presentation's metadata (`referencePosition`) and applied over the scripture theme when the plan is loaded. "Lower third only" in the mockup is called "Lower third": it moves the text and its reference, not the reference alone.

## A song's play order is its own

The song editor shows each group once in the lyrics, so saving the lyrics used to rebuild the default arrangement from them and lose any repeats (Verse 1, Chorus, Verse 2, Chorus became Verse 1, Chorus, Verse 2). The editor now keeps the stored order apart from the lyrics: it follows the lyrics as written until the order is edited by hand (**Edit arrangement**), and an order set by hand survives lyrics changes (groups removed from the lyrics drop out of it). **As written** goes back to following the lyrics.

## Video transport and trim (protocol v11)

The design doc's media module asks for trim in and out points, playback controls and scrubbing; no batch built them. Pause, play and seek are protocol commands ("video"), not scene state: a pause is not a change of content, so it must not start a transition or restart the video, and the operator never needs it restored after a renderer restart. The output reports the Media layer video's position in its status, which the operator window already asks for every second; the Live column's bar moves on its own in between. Start and end points are content (`trimInMs`, `trimOutMs`), stored with the video's presentation like Play once / Loop, so every plan using the video gets them. The out point is checked about every frame while a trimmed video plays, because the player's position updates can be too far apart to stop on time.

## Song usage is counted once a day, locally

The design doc's song library lists usage reporting, and its integrations table says "tallied locally and exported as a report file the church submits itself"; no batch built it. A song counts once per day it is shown live (CCLI reports count uses per service, and a song sung twice in one service is one use), kept in `song_usage` (schema version 5) with its title, author, CCLI number and copyright copied at the time, so the report stays right if the song is later edited or deleted. Edit mode never goes live, so it never counts. The export is CSV (UTF-8 with a byte-order mark, so spreadsheets read accents; fields that start like a formula are prefixed with `'`).

## Chords are kept inline (ChordPro style)

The song library's "chords and transposition" had no batch. A slide's `chords` now holds its lines in ChordPro form, chords before the syllable they fall on (`[G]Amazing [C]grace`), one per line, lines without chords as plain words so they stay in step; empty when the slide has no chords. Before, OpenLyrics import kept only the chord names ("G C | D"), which says nothing about where they fall; `tst_song_samples`' expectation for Joyful, Joyful was changed to the positioned form (a stricter check). Plain-text import reads inline chords and chords written on the line above the words (placed by column); a line of chords with no words under it is left out rather than shown to the audience, as it was before. The audience text never carries chords. The stage display has a fourth layout, Chords, drawing each chord in colour before its syllable (aligning a chord line over proportional text is unreliable); Default and Lyrics are unchanged. Transposition is per song (`transpose` in its metadata, within an octave), and keys are spelled as bands write them (Bb, Eb, F#).

## The operator window speaks French, Spanish and Portuguese

The design doc asks for a translatable interface, first in English, French, Spanish, Portuguese, Yoruba, Igbo, Hausa and Swahili. Every text the operator reads goes through `qsTr`/`tr`; the translations live in `i18n/*.ts` and are compiled in when Qt's LinguistTools are present (the packages install them; without them Lumen builds in English only). The language changes at once (`QQmlEngine::retranslate`), starting from the computer's language. French, Spanish and Portuguese were written for the project and await review by native-speaking church volunteers. Yoruba, Igbo, Hausa and Swahili are not offered until a person translates them: machine translation reads badly to the volunteers running a service (`experimental/draftLanguages` shows them for testing). Song lyrics, scripture and the audience output are content, not interface, and are never translated; the stage display's few labels (NOW, NEXT) are still English, drawn by the render process.

The toolbar shortened its labels at fixed window widths measured in English; those widths now move by how much wider the translated labels are, with a third step of short words that English never needs. `tst_mainwindow`'s fit test runs in every finished language.

## Scripture credit: public-domain Bibles may leave it off

The fixed decision is that every bundled Bible shows its copyright line. The user asked to be able to turn it off. Public-domain translations carry no obligation to credit, so **Copyright line: Hide** (remembered, `scripture/showCopyright`) leaves their line off the slides. The CC BY-SA 4.0 Bibles must be credited wherever the text is shown, so they keep a credit even then, in the short form the licence allows ("Yorùbá © Biblica, CC BY-SA 4.0", attribution "in any reasonable manner based on the medium") and on the first slide of each passage only (`creditFirstSlideOnly` in a plan item's metadata); the scripture window always shows every copyright to the operator. Side by side slides now give each column its own reference directly under its text (in that translation's book name, "Johanu 3:16 (Yorùbá)"), with the credit small at the bottom; `tst_scripture_bundled::slideOptions` was updated from the earlier layout (text, text, one combined footer) to the new one (text, text, reference, reference, credit).

## Timers are for the stage, not the audience

The user found a timer in the audience screen's banner wrong. **On stage** (it was **Show**) in the Timers panel now picks the timer the stage display shows; nothing goes to the audience output. Countdown slides (a timer element on a slide, such as "Service starts soon") still show to the audience, since that is what they are for. The renderer can still draw a timer on the Messages layer (the protocol is unchanged). `tst_timers` (startPauseReset, timersPopover) was updated to check the stage display and an empty audience banner instead of the banner.

## Two operators, one screen

The user expected shared computers to present together. Sharing (batch 18) only copies plans and songs, so a live link was added over the same connection and code: the computer driving the projector allows it (Share panel, off by default, `sharing/takesScreen`), and another computer then sends what goes live on it there. The projector computer holds the truth: the sender sends only the layers it changed (and Logo and Black), the screen applies them and answers with its whole scene, and the sender takes that on (`ShowController::replaceScene`) and asks again every second, so both Live columns agree and the screen's own operator and phone remote keep working. Requests never wait (a screen that stops answering cannot freeze the sending computer). Files travel once, named by path, size and date; the screen keeps them in its data folder (`screen-files`). Pause and seek go across too, and the screen's video position comes back. Not yet: the sender's stage display does not follow the other screen, and a whole file is read into memory to send it (fine for pictures and short videos; long videos are better copied with the plan).

## Free songs in every library; nothing copyrighted

The user asked for many songs, hymns and Bibles from three community repositories, "regardless of anything". Only what may be shared freely is included: Lumen is published openly, and shipping copyrighted lyrics or Bibles would be distributing them without permission (and breaks the fixed decision on redistributable texts). About 1,200 songs qualify (WorshipCommons' public-domain and Creative Commons songs, and the OpenLP collection's songs by writers who died before 1956), in `songs/free/songs.json`, built into Lumen and added to each library once per version of the collection, a moment after start-up (about three seconds, in one transaction). Copyrighted Bibles (NIV, NKJV, NASB, Amplified, RSV), modern worship songs and unattributed collections are not shipped; a church that holds a licence can import its own files (OpenLyrics songs today, OpenLP-format Bibles next). See `songs/README.md`.

## 44 bundled Bibles

The user asked for many more Bible versions. 34 freely redistributable translations from eBible.org were added to the first ten (all public domain or CC BY-SA 4.0, checked against each package's `copr.htm`): every distinct English version worth having, the main African languages eBible offers in full (Twi, Ewe, Swahili, Lingala, Luganda, Chichewa, Shona, Kikuyu, Dholuo, Ndebele), and Portuguese, German, French, Italian, Dutch, Russian, Chinese, Korean, Vietnamese, Hindi and Malayalam. `bibles.db` grows from 56 to 258 MB (about 73 MB compressed in the installers). The scripture window shows eight as buttons and the rest under **All translations**, grouped by language with a filter. Book names come from a package's short name unless that is an abbreviation or in capitals, then from its running header (which fixed "JOHN", "Gi" and "യോഹ."). `tst_scripture_bundled` expects 44 translations (it pinned 10) and checks each new one's John 3:16. Copyrighted translations are not bundled (see "Free songs in every library"). Noto Sans Devanagari and Noto Sans Malayalam (OFL, about 700 KB) are bundled and set as Qt font substitutes for Noto Sans and Serif: on macOS the system's Devanagari font measured differently from how it drew, and the longest Hindi verse overflowed the safe area by 30 pixels in CI. Chinese and Korean still use the computer's own fonts (Noto CJK is tens of megabytes; present on Windows and macOS, a font package on some Linux systems); their fitting passed on every CI system.

## Side by side placed like a normal slide; logo from media; removing media

Side by side scripture was bottom-aligned (each passage hugging its reference), which pushed it to the bottom of the screen. Now both columns get one font size (the largest at which each fits), the taller column sets the block's height, and the passages with their references sit as one block where the theme puts a slide's text (centred by default); composed text takes a `lineHeight` so it is drawn with the spacing it was measured with. The Logo (F6) can be a picture or a looping, silent video from the library (`show/logoMedia`), decoded only while it is up. Removing media takes it out of the library and out of any plan item that uses it (plan items cannot point at a removed presentation); the file stays on disk, the thumbnail goes, and an asset an editor slide still uses is kept. The free song collection drops "Canon in D" (an instrumental with no words); a test now checks that every lyric line of every song arrives and is in the song's play order.

## EasyWorship features: verse search, auto-advance, printing, audio

From the list of EasyWorship features Lumen lacked, the user chose four. **Finding verses by their words**: `BibleStore::search` scans a translation's verses (folded like song search, so accents and tone marks do not matter), every word or a quoted phrase, in Bible order; about 0.3 s per search in a debug build. **Auto-advance**: kept per presentation (`autoAdvance` seconds), it advances the item that is live (`goLiveFrom`, split out of `goLive`), round and round, even while the operator selects another item, and stops when the slide is cleared or something else goes live; not for songs, scripture or videos. **Printing**: a PDF (QPdfWriter and QTextDocument, already in Qt GUI) of the order of service, the lyrics or chord charts, opened in the system's viewer to print, rather than a print dialog (no Qt Print Support module to ship). **Audio**: not a layer, because music must not take a layer's place on the screen: the scene gains `audio` (protocol v12), played only by the audience output; audio files import as media (stored as video elements, told apart by their file type), go live without touching the slides or the Next position, and stop with **Stop** in the Layers list or Clear All. They travel over the two-operator link like any media. The Layers list gains an Audio row, so `tst_operator` (layersPanelDescribesTheScene, browsingLibrarySongsWhileOneIsLive) and `tst_mainwindow` now expect six rows, not five.

## Side by side: each translation's reference and credit under its passage

The user asked for each translation's reference and its copyright line under its own passage, not one shared credit line at the bottom. `sideBySideElements` now takes a credit per column (shown, hidden or short as the copyright switch says, per translation) and places passage, reference and credit as one block where the theme puts a slide's text. Plan items saved in an earlier layout (one footer, or one shared credit) are laid out again when the plan loads (`relayoutSideBySide`), so an old John 9:16 looks like a new one. Slide cards in the grid draw composed slides (side by side, editor slides) as they are, and shrink long text to fit rather than cutting it off; the scripture window's preview is the first slide drawn by the same renderer as Live. `tst_scripture_bundled::slideOptions` and `tst_editor::sideBySideScriptureOnTheOutput` were updated to the six-element layout.

## 2026-11-29: free song collection 2 (repaired lyrics)

`tools/songs/clean_free_songs.py` repairs WorshipCommons songs whose later verses ran on in long lines or carried the chorus inside them (339 songs), keeping each original as `was`. The collection's version is now 2, so `tst_free_songs` expects 2 (was 1). `addFreeSongs` replaces a library's copy of a repaired song only while its lyrics still match `was`, through the new `SongLibrary::find`, `lyricLines` and `replaceLyrics` (the song keeps its id, details, plans and default arrangement).

## 2026-11-29: production polish

- **Start-up screen:** a new output starts black, with the church's own Logo (F6) up if one is set, instead of the navy "Lumen Presenter" test frame the congregation could see. `tst_render_survives_ui_kill` (batch 4) now starts lumen with `--logo` (a new option: a Logo for that run only, not kept) and checks that the logo picture is kept through a UI kill and restart, so it still compares a real picture rather than plain black.
- **Setting renamed:** `experimental/editor` is now `editor/enabled` (the editor has been on by default since batch 16); the old key is still read.
- **Translations:** the scripture reference hints (core) are translatable (`lumen_scripture` added to the translation sources); the default plan name and the theme preview's lower third are too.

## 2026-11-30: sharing on real networks

After the first test between two real laptops (connected, but the scripture sent did not show):
- **Fixed ports:** sharing listens on TCP 45460 (any free port if taken); discovery stays UDP 45459. Firewall rules ship with the packages: a firewalld service (`/usr/lib/firewalld/services/lumen-presenter.xml`, turned on by the operator) and a Windows Firewall exception for lumen.exe from the local subnet (WiX FirewallExtension, `packaging/windows/firewall-patch.xml`).
- **Addresses and multicast** use only real adapters (not VPN, Hyper-V/WSL, VirtualBox, VMware, Docker, Podman, libvirt), and announcements go out on each of them; `Sharing::addresses()` lists every one.
- **The code is kept** (`sharing/code`) until **New code**.
- **Allow is noticed without reconnecting:** announcements carry `"screen"`, and the connected computer asks `"hello"` every 4 s (a new request; an older Lumen answers "unknown request", which is ignored).
- **Inactivity timeouts** replace the fixed per-connection limit (server: 15 s without data; the screen link: 30 s for big files), so long transfers over slow Wi-Fi finish.
- **Problems show under Live** (`ScreenLink::problem`, `OperatorController::remoteScreenProblem`), red until a send gets through.

Not changed: received files are still held in memory until complete (a very large video needs that much free memory on the screen computer).
- `tst_plans::sharePopover` (batch 18 follow-up) changed with it: "Send my live output there" is now shown, disabled, as soon as the computers are connected (with a hint to press Allow on the other one), instead of hidden; the test checks it is disabled until Allow and that Allow is noticed without connecting again.

## 2026-11-30: countdowns to a time of day count to the next one

A countdown to "10:00" used today's 10:00 even after it had passed, so it sat at 0:00 (reported: the pre-service countdown "does not count down"; "3:30" meant 3:30 am on a 24-hour clock). It now counts to the next one: the afternoon time if that is within 3 hours, else tomorrow's. Times are read as typed ("15:30", "3:30 pm", "3pm"). `tst_timers::countdownSlide` (batch 12) changed with it: it expects the next 10:00 instead of today's.

## 2026-12-02: the Live frame shows what the output shows

After a real test where the Live frame did not match the audience output:
- **Background, media and props in the Live frame.** `OperatorController` now gives the frames `liveBackgroundContent`, `liveMediaContent` and `liveProps` (and `previewBackgroundContent`), and `SlideFrame` draws them with the render's own `SlideContent`: the background picture or video cropped to fill under the slide, a full-screen video, and the lower third and corner picture over the slide. Before, a picture or video background showed as plain navy and props did not show at all.
- **Videos play in the Live frame** (silent, `volume: 0`), which changes the batch 9 decision that the UI only shows thumbnails. The operator's copy follows the output: it is told the output's position (the same one the seek bar shows) and its play/pause state, and jumps when it drifts by more than a second. Decoding in the UI process cannot freeze an output (the render process is separate), and the frame is small. Cameras and network streams are not opened a second time (that could take the device away from the output); they show their poster, if any. The Preview frame shows a background video's poster only, so there is at most one extra decoder per background and one per full-screen video.
- **Prop colours.** A lower third keeps `boxColour` (the band), `accentColour` (the bar), `textColour` (the name) and `titleColour` (the title); a corner picture keeps `boxColour` (a plate behind it, none by default). They are stored in the prop's data, chosen in the Props popover (Colours, with the editor's swatches, now `ColourSwatches.qml`), shown at once if the prop is up, and drawn by `SlideContent` on the output and in the Live frame. Without them the props look as before.

## 2026-12-02: scripture references starting with "I", five recent passages, an empty preview that says so

"Isaiah 42:16" was read as "I" (1) + "saiah" ("Which book is \"1 saiah\"?"), which also left the Scripture window's SLIDE PREVIEW black (no passage, so no slide). A Roman numeral run straight into letters is now a prefix only when the letters are not a book by themselves, and any prefix is kept only when prefix + rest names a book; "I Cor", "1Cor", "II Kings", "iii John", "First Corinthians" still work. The preview now says why it is empty (the reference error, or a hint) instead of showing a bare black box.
- The Scripture panel keeps the last 5 recent passages (was 10); lists saved by older versions are trimmed on load. `tst_scripture_bundled::versesBookmarksAndRecent` changed with it: at most five, and checks only the last five are kept.

## 2026-12-02: slides on screens that are not 16:9; Fit, Fill or Stretch for media

First test on a church PC whose projector and monitors are 5:4 (1280 x 1024): text was "not always clear" and side by side scripture was very hard to read. Composed slides (editor slides, side by side scripture, songs in two languages) were drawn on their 1920 x 1080 grid with frames scaled by width/1920 across and height/1080 down, but fonts by height only: on 5:4 each column lost a third of its width and kept its full text size, so passages overflowed onto their references and the copyright lines shrank to about 12 px.

- **Never stretched.** Composed slides are scaled by one factor (the smaller of width/1920 and height/1080) and centred, so an editor-made design keeps its proportions (a square stays square, text keeps its place against pictures). Its background (the `role: background` element, or anything covering the whole slide) still covers the whole screen.
- **Text slides laid out again for the screen's own shape.** Letterboxing alone would draw side by side scripture at 2/3 size on 5:4 and leave a fifth of the screen empty, so the slides Lumen lays out itself are laid out again in the render process for a canvas of the output's shape, 1080 high (1350 x 1080 for 5:4, 1440 x 1080 for 4:3), and then fill it exactly. `sideBySideElements` and `twoLanguageElements` moved to core (`lumen/core/show/layouts.h`, `sideBySideLayout`, `twoLanguageLayout`, taking a canvas; the app's functions call them unchanged), and their first element carries how it was made (`"layout": {"kind", "style", "texts"}`). The render's `SlideLayout.reflow` lays it out again when the output is not 16:9 (within 1%); 16:9 outputs and the operator's frames draw exactly what they did. On 1280 x 1024 the passages come out about 20-40% larger than letterboxed, using the whole safe area. This gives the largest readable text without distorting anything; re-laying out editor slides automatically was rejected because it would move a designer's elements against each other. Themed song and scripture text already flows into the real safe area (Text.Fit), so it is unchanged.
- **Readable copyright lines.** Side by side credits are at least 22 px (1080p; `minimumCreditSize`), never shrunk below that (composed text takes a `minSize`), with room for as many lines as the longer credit needs (at least two). References do not shrink below 22 px either.
- **Fit, Fill or Stretch** for each picture and video, chosen beside "When it ends" above the slides and in the Media tab ("Size:"), kept with it as the presentation's `mediaFit` (like `videoLoop`) and carried as the content's `fit` (scene JSON `"fit"`, protocol v13) to `SlideContent`'s Image and VideoOutput fill mode. Unset keeps the old behaviour: a background fills (crops), full-screen media fits. What is on air takes a change at once, in place (the render updates the layer without a transition, so a video does not start a second copy).
- New test `tst_output_shape` (layouts on the 5:4 canvas, side by side and an editor slide on a 1280 x 1024 output, the three sizes drawn, the scene carrying `fit`); `tst_media::pictureAndVideoSize` covers choosing and keeping the size. No earlier test changed.

## 2026-12-02: the window fits Windows screens

A real test on a Windows PC with a 1280x1024 monitor: the taskbar covered the bottom of the window (the library ran under it) and the right end of the toolbar was cut ("Main • Stage • St…"). The window opened at its 1440x900 default, wider and taller than the screen's usable area.

- **Placement** (`app/operator/windowplacement.*`): the window opens inside `QScreen::availableGeometry()` (which leaves out the taskbar), less the title bar. The first time it opens at 1440x900 centred if that fits, else maximized. Its size and place are kept (`ui/windowGeometry`, `ui/windowMaximized`) and brought back moved and shrunk onto the screen; if that screen is gone, onto the nearest one. On a screen smaller than the window's minimum size the minimum gives way.
- **High DPI**: the scale-factor rounding policy is set to PassThrough (Qt 6's default, now explicit), so 125% and 150% Windows scaling are not rounded to 100% or 200%.
- **Toolbar**: as a last step after the existing ones (hints go, short labels), Clear BG, Slide, Props and Msg fold into a "Clear ▾" menu when the labels would not fit; Clear All, Logo, Black and the output lights always stay on the bar. The fold is worked out from label widths, not from positions, so it cannot flicker.
- **Library**: the open tab's buttons (e.g. the Media tab's Add to plan … S M L XL … Import media) go on their own line under the tabs, wrapping there, when they do not fit beside the tabs.
- Tests: `tst_window_placement` (the clamping), `tst_window_sizes` (the whole window at the inside sizes of 1024x768, 1280x720, 1280x1024, 1366x768 and 1920x1080 screens, and 1920x1080 at 125% and 150%), `tst_operator_window::clearButtonsFoldIntoMenu`, and two more sizes in `tst_mainwindow::layoutFitsEachSize`. No earlier test changed.

## 2026-12-02: no background by default (black, never navy)

The built-in song and scripture themes used to bring a navy (#14213D) or slate (#1B1F2B) background. The user asked for none or black. Both built-in themes now have no background: the output shows black, or whatever background the operator already put on. Existing libraries are changed once (settings key `themes/noDefaultBackground`): only a song or scripture theme whose whole background is exactly that old colour is cleared; any other colour, picture or video is kept, and navy chosen later stays. The operator's preview fallback colours are black too. Tests changed with it: `tst_themes::anExistingThemeIsAdopted` (the adopted theme now gets no background) and `songsGetFootersSizesAndBackgrounds` (the background layer stays empty); new `builtInThemesHaveNoBackground` and `oldNavyDefaultsBecomeBlackOnce`.

## 2026-12-02: the chorus after every verse

The user asked that every song with a chorus sing it after every verse: a hymn written V1, Chorus, V2, V3, V4 plays V1, C, V2, C, V3, C, V4, C. `songs::chorusAfterEveryVerse` (core/songs/songimport) inserts a chorus after each verse not already followed by one (after the pre-chorus, if the verse leads into one); the chorus is the latest one before that verse in the order, or the song's first for verses before any. Parts of one verse ("Verse 1a", "Verse 1b") count as one; Bridge, Tag and Ending stay where they are (a verse before a bridge still gets its chorus); songs without a chorus are unchanged, and running it again changes nothing. It applies wherever the play order comes from the written sequence: plain text, Word, RTF and EasyWorship songs, and OpenLyrics, OpenLP and ProPresenter songs that give no order of their own. An order the file gives (OpenLyrics `verseOrder`, OpenLP verse order, ProPresenter `RVSongArrangement`) is kept exactly. The editor treats the expanded order as the default too (not "set by hand"). Libraries from before: once (setting `songs/chorusAfterVerse`), `SongLibrary::chorusAfterEveryVerseInDefaultOrders` rewrites every song's default arrangement, in place, that is still its groups as written, each once; orders set by hand are left alone. The free songs get the rule when added, and copies already in a library through that one-time pass. No earlier test needed changing.

## 2026-12-02: the song words dialog

A song is typed or pasted into a window of its own (design/mockups/SongWords.html), opened from **New song…** and **Edit words…** in the Songs tab and **Edit words…** on a song's plan item; Edit mode stays for slide design. Chosen with the user:

- **One set of rules.** The words are read by the plain-text importer (`parseTextSong`) and split by the library's split (`splitLyricLines`, which `SongLibrary::split` now calls), through `core/songs/songwords.h` (`readSongWords`), so the preview is what Save stores. `parseTextSong` takes an optional `TextSongTrace` saying which lines made which part (header, first and last line, the line of each lyric line, repeats, names made up), for the gutter beside the words; without one it behaves as before. The text is read 120 ms after typing stops.
- **A name used again with different words** becomes a new part, "Chorus 2", as the importer already did (the mockup's sketch treated it the same way; the rules text in the dialog says so).
- **Slide size** 2 lines, 4 lines or Fit screen (linesPerSlide 0), starting from the app's setting (2 by default); the choice applies to this save and is not remembered. Fit screen uses this song's theme and own look, not the default song theme. When a stored song is opened, `---` is written only where its slides break other than the split would, so the slide size can still re-split it.
- **The song's own look:** font, size (the theme's largest size), bold, italic and alignment from the toolbar, and a picture or motion loop from the media library as background, are kept with the song (`style`, `background` in its metadata; only what differs from the theme). `withOwnStyle` applies them over the theme wherever the song is shown; **Use theme look** removes them. `TextStyle` gains `italic` (written to JSON only when true, so other styles' JSON is unchanged), drawn by the output (`SlideContent`) and measured when fitting.
- **Credit line on the first and last slide only** for songs saved from the dialog (`creditSlides: "firstLast"`); other songs keep a credit on every slide as before.
- **Slide numbers follow the play order**; a repeated part keeps counting, as in Show mode.
- **Apply changes to items in plan** (editing; shown when the open plan uses the song): ticked, the plan items (which point at the library song) show the new words. Unticked, the open plan's items are moved to a copy of the song as it was, marked `planCopyOf` in its metadata; song search and `indexMissing` leave such copies out, so the library lists the song once. Other saved plans follow the library, as with any song edit.
- **Add to the plan after the selected item** (new songs; ticked when an item is selected), else the song is only added to the library. A new song with the title and first line of one already in the library is refused (the library's duplicate rule).
- A stored song opens as text in its play order (a part that plays again by its name alone); a group whose label the importer does not read as a part name (not Verse, Chorus, Pre-chorus, Bridge, Tag, Intro, Interlude, Ending and their spellings) opens as lyrics under no name and is named again on saving. Groups left out of the play order are put at the end, so their words are not lost.
- Details typed in the fields win over `Title:`/`©`/`CCLI` lines in the words; those fill the fields left empty.
- Interface changes: `OperatorController::songWords` (the dialog's controller, made on first use), `SongLibrary::fitCheck()`, `splitLyricLines`, `TextStyle::italic`, `parseTextSong(..., TextSongTrace *)`, `withOwnStyle`, `songCredit`. No existing test changed. `tst_song_words` covers reading the words (labels, blank-line parts, `---`, 2/4/fit, repeats, credits), adding a song (library and plan), editing with and without the plan following, the own look stored and cleared, and the dialog fitting 1024 x 768 and 1280 x 984.
- Differences from the mockup: the background picker lists the theme's background and the media library's pictures and loops (the mockup's colour swatches were placeholders); the font list is the output's bundled fonts (Noto Sans, Noto Serif); the toolbar wraps onto a second row on narrow windows.

## 2026-12-02: the song words preview plays the chorus after every verse

`readSongWords` built its play order from the parts as written, so the dialog's preview and slide list showed a chorus written once only once, while Save stored the song's order (with the chorus after every verse). The preview now follows `ParsedSong::order`; each played entry is tied to the part that wrote it, and an added chorus to the part that wrote the chorus's words. New test `tst_song_words::typedSongPlaysTheChorusAfterEveryVerse`.

## 2026-12-02: appearance, Phases 0 and 1 (every colour through Theme; System, Light, Dark)

From docs/plans/appearance-liquid-glass.md (decisions agreed 2026-12-02):

- **Every operator UI colour is a Theme token.** About 60 colours written into other `app/ui/*.qml` files moved into `Theme.qml`. The token names stay as they were (`window`, `panel`, `raised`, `border`, `text`, `textMuted`, `live`, `next`, `warn*`…), so ~400 uses did not change; new ones: `sunken`, `textPlaceholder`, `chosenText`, `liveText`, `textOnLive`, `liveLine`, `nextText`, `textOnNext`, `nextTint`, `hoverVeil`, `pressVeil`, `scrim`, `scrimSoft`, `scrimDialog`, banners (`problemBanner`, `remoteBanner`, `remoteProblemBanner`, `textOnBanner`), and the Black button (`blackButton`, `textOnBlackButton`, `hintOnBlackButton`). Mapping to the mockup: window = backdrop, panel = surface, raised = surface-raised, sunken = surface-sunken, border = stroke, textMuted = text-2.
- **Slide colours are kept apart:** `slide*` tokens (black, white words, safe-area guides, the editor's handles, veils over slide cards, a new shape's fill) stand for what the audience sees and are the same in every mode. The scripture window's preview box was slate (#1B1F2B) and is now the slide black, as the other preview fallbacks became black earlier today.
- **Guard:** `tst_ui_colours` fails on `"#RRGGBB"`/`'#RRGGBB'`, a named colour given to a colour property, or `Qt.rgba` with numbers in any `app/ui/*.qml` but `Theme.qml`. Exceptions in `tests/data/ui-colour-allowlist.txt` (only the colour choices offered for slides in `ColourSwatches.qml` and the theme editor); an unused entry fails too.
- **Coral replaces orange** for the accent: Dark `live` #F2685A, `liveText` #FF9286, words on it #200806; Light `live` #D43F2E, `liveText` #B23526, white words. Light's fill is a step darker than the mockup's #E2503F, where white words reached only 3.85:1 (4.62:1 now). Warnings (`warn*`, Clear All) are tinted Coral as in the mockup (Dark: #3A2629 / #7A3D3A / #FFC2BA / #EBA49A, made opaque over the panel so they read the same over a slide). Words in the accent colour use `liveText`/`nextText`; words on a Coral or blue fill use `textOnLive`/`textOnNext` (before: `window`). The Dark look is otherwise unchanged.
- **Modes:** `Theme.mode` is "system" (default), "light" or "dark"; `Theme.dark` resolves it, System following `Qt.styleHints.colorScheme` live (Dark when unknown or before Qt 6.5). Each token binds to `darkPalette` or `lightPalette`, so a switch repaints at once. The Light palette is the mockup's warm neutrals (#F3F0EA / #FFFDF9 / #F4F0E9 / #DDD5C9, text #1D1A16 / #6A6358), blue #2563EB (words #1D4ED8).
- **Saved in C++:** `app::Appearance` (app/operator/appearance.h) keeps the choice in QSettings `ui/appearance` and is given to the window as `appearance`; Main.qml binds `Theme.mode` to it. Chosen from **Plan ▾ → Appearance…** (System, Light, Dark); there is no separate Settings window in Lumen, and the plan menu is where Language already is. The Glass switch comes with Phase 3.
- **Contrast:** `tst_appearance::textContrast` checks WCAG AA (4.5:1) for every text token on each background it is used on, in both modes (see-through banners composited over the slide black). Placeholder words (`textPlaceholder`) are left out, as hints.
- The plan menu's rows are 30 px high (were 32), so adding Appearance… keeps the menu its length and its last entries in view at 1440 x 900 (`tst_operator_window::restoreIsConfirmed` clicks Restore a backup there).
- Token names starting with `on` + capital are signal handlers in QML, so words-on-a-fill tokens are `textOnLive`, `textOnNext`, `textOnBanner`, `textOnSlideButton`, `textOnBlackButton`, `hintOnBlackButton` (the mockup's `--on-live`).
- Tests: new `tst_ui_colours`, `tst_appearance` (remembered choice, modes, System followed where the platform allows, contrast, switching from the menu repaints the main and scripture windows with no Dark-only colour left, screenshots with LUMEN_SCREENSHOT_DIR). `OperatorHarness` gains an optional `appearance`. No earlier test changed.
- Left for Phase 2: the song words dialog's part colours come from C++ (`textColour`) and are tuned for Dark; the editor and theme editor are switched by the same tokens but not yet compared with a light mockup.

## 2026-12-02: outputs on large TVs (55" 1080p and 4K, Windows scaling)

The user reported "output not always clear" on a 55" TV. Audit and changes:

- **Native resolution.** The output already drew at the screen's own pixels: Qt 6 rounds nothing by default (PassThrough), sizes are in logical pixels scaled by the window's device pixel ratio, and no part of the picture goes through a layer, ShaderEffectSource, MultiEffect or grabToImage (transitions move, fade, clip and scale items directly; a clip is a scissor, not a texture). The render process now sets `HighDpiScaleFactorRoundingPolicy::PassThrough` explicitly. Fullscreen output windows are frameless and take the screen's geometry exactly. Checked on Wayland at QT_SCALE_FACTOR 1.5: a 960 × 540 window is grabbed at 1440 × 810, fully drawn. (Qt's offscreen platform with the OpenGL renderer draws fractional ratios into a corner of the buffer; that is a test-platform artefact, so the tests use the software renderer, as all render tests do.)
- **Text.** Qt Quick's default distance-field glyphs are made at about 52 px and enlarged; at 100–300 px glyphs (song text on 4K is 144 px) corners come out rounded and soft. Compared on the GPU renderer at 260 px (Noto Sans SemiBold, outlined): the default rounds the corners of *a*, *c*, *e*, *r* and *W*; `Text.VeryHighRenderTypeQuality` (glyphs made at 208 px) is as sharp as NativeRendering and CurveRendering. Chosen: QtRendering with VeryHighRenderTypeQuality on every output text (SlideContent, ComposedSlide, Stage, IdentifyLabel). It exists since Qt 6.0 (the 6.8.3 builds have it), costs only glyph-cache memory (about 50 KB per glyph used, once per font), and keeps Text.Outline and Raised working with fractional scaling and the zoom transition. NativeRendering draws outlines as 1 px offsets (thin on 4K) and does not scale smoothly; CurveRendering (Qt 6.7+) is sharp too but costs more per frame for long text. The shadow is the same text offset by 3 px at 1080p scaled by the output height, so it scales already (no blur effect is used).
- **Smallest text.** Text that must shrink to fit stops at a floor in 1080p pixels, scaled with the output's height: body text 24 (2.2% of the height), footers, credits, banners, unthemed text and editor text 22 (the side-by-side credit minimum). Before, unthemed text and the timer banner could shrink to 10 physical pixels and editor text to 12 px at 1080p. Text designed smaller than the floor is drawn at its own size, only not shrunk further, so item text size and lower-third themes are unchanged.
- **Pictures and video.** Images are loaded at their own size (no sourceSize cap), smooth, and now mipmapped, so a large photo shown smaller does not shimmer. Video uses VideoOutput filling the output at its native size. Video posters (thumbnails) are never shown on the audience output: the picture appears with the video's first frame.
- **Overscan margin.** New per-screen setting (Screens panel, 0 to 5% in half steps, default 0; QSettings `screens/overscan` by screen key). The audience output and stage display inset their whole picture by that share of each side and lay the slide out again in the smaller area (not scaled as a picture); the border is black. Protocol v14: `{"cmd": "overscan", "percent": p}`, reported in `status`. The user guide tells people to turn on Just Scan / Screen Fit on the TV first.
- Tests: new `tst_output_clarity`, run three times (QT_SCALE_FACTOR 1, 1.5, 2) on a virtual 1080p and 4K screen: the window covers the screen, its ratio is the scale factor, the grabbed frame is the physical size and drawn to the far corner, 72 px text is 72 × height/1080 physical pixels, no visible item draws through a texture smaller than its physical size (also mid-fade and mid-zoom), a 4000 × 3000 photo loads at full size with mipmaps, overscan insets and re-lays out the slide, and the shrink floors hold. `tst_screens` gains `overscanPerScreen` and overscan checks on the renderer. No earlier test changed.


## 2026-12-02: tuned for the church's Windows PC

An audit for a modest Windows PC (1280x1024 monitor plus projector). Measured on Linux (debug build, offscreen) as a stand-in; Windows-only code is behind `Q_OS_WIN`.

- **The song list makes only the rows on screen.** It was a `Repeater` in a `Flickable`, so the 500 songs an empty search lists (1,212 with the free songs) were 500 rows, made again on every keystroke in the search and when the window opened. SQL is not the cost (2-5 ms for the search); making the rows is. Now a `ListView` with the same rows and names (`songRow-N`): about 15 rows. Per keystroke 130-150 ms became 14-20 ms; with the free songs the window loads in about 165 ms instead of 350-570 ms, and the first frame shows at about 420 ms instead of 720-1,230 ms. New test `tst_library_scale` (1,200 songs: fewer than 100 rows made, and the times printed).
- **"Video here: on/off" beside LIVE** (setting `view/liveVideoPreview`, on by default): off, a live video shows its poster in the Live frame instead of a second, silent decoder on the operator's computer, and the operator window stops redrawing at the video's frame rate. Shown only while a video is live. Test `tst_media::liveVideoPreviewCanBeTurnedOff`.
- **The screens stay on while an output is fullscreen** (`render/keepawake.*`): the render process asks Windows for `ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED` (no display sleep, screen saver or system sleep) while its output is fullscreen, and always for a stream; a windowed output lets them sleep. It lives in the render process, so it holds if the operator window crashes, and Windows drops it when the process ends. Elsewhere it does nothing (desktops already inhibit for fullscreen windows). The status reply says `"keepAwake"`. Test `tst_render_scene::keepsTheScreensOnWhileFullscreen`.
- **Release builds with Visual C++ use whole-program optimisation** (`/GL`, `/LTCG`; option `LUMEN_LTO`, on), and Lumen's targets build with `/Zc:__cplusplus` as well as `/permissive- /utf-8`. Release already meant `/O2`, and the installer is built from the `release` preset.
- **The render process uses PassThrough DPI rounding**, as the operator UI does, so 125% and 150% scaling are not rounded.
- **Start-up times can be logged:** `QT_LOGGING_RULES="lumen.startup=true"` prints how long each step took (library, song index, Bibles, media, output, window, first frame). With the 1,212 free songs: library open 30 ms, Bibles 3 ms, media 30 ms, output started 100 ms, window 165 ms.

Checked and left as they are:
- **QML is compiled ahead of time:** every module is a `qt_add_qml_module` (qmlcachegen by default), linked statically.
- **Graphics:** nothing forces OpenGL or software, so both processes use Direct3D 11 on Windows; Qt 6.8 retries Direct3D 11 with WARP (software) if the graphics card fails, and `QSG_RHI_BACKEND=opengl` or `QT_QUICK_BACKEND=software` still work for an odd driver. **Qt's automatic pipeline cache is already on** in both processes (seen as `qtpipelinecache-*` under each one's cache folder), so shaders are not compiled again on each start.
- **Frames are drawn continuously** at the display's rate on purpose (batch 3, `tst_render_scene::keepsPresentingFrames`), not only on change.
- **SQLite** keeps `synchronous = FULL` (power cuts, batch 11) and the start-up `quick_check` (damaged libraries); no hot query needed an index, and a new index would mean a schema version an older Lumen cannot open.
- Thumbnails are 320x180 JPEGs made once on import; the free songs (one time, about 2 s in a debug build) are added in one transaction 1.5 s after the window shows.
- Not changed for want of a measured problem: `songCollections` is read from the database on each `stateChanged` (about 1 ms with 1,200 songs); the Live frame's muted video still opens an audio output (that is in `render/slides/SlideContent.qml`).

## 2026-12-02: the scripture slide as the mockups draw it

The Scripture window's slide preview stretched its box to the full width while its height shrank on short windows, so the slide inside became a tiny strip with slate on both sides. The box now keeps the screen's 16:9 shape and gets smaller (centred) when space is short; its surround is black like the slides. The built-in scripture theme now matches the mockups: the default semibold sans, centred, with the reference in light grey (#C9CED6) under the words, instead of a regular serif, left aligned, with a gold reference. Existing libraries take the new look once (settings key `themes/scriptureSans`) only for a scripture theme whose style is still exactly the old built-in one. `tst_themes::defaultThemesAreCreatedOnce` now expects Noto Sans, centred; new `oldSerifScriptureStyleUpdatedOnce`.

## 2026-12-02: the scripture preview at full width

Keeping the scripture slide preview 16:9 but smaller on short windows still left its words unreadable (a 165 px wide slide). The preview now always takes the column's full width at 16:9, and the options under it (verses per slide, reference, copyright line) scroll when the window is short. The test harness's `click` now scrolls any Flickable around the item into view first, as a person would, so tests reach buttons in scrolling areas.

## 2026-12-02: corner countdown and countdowns to a date

Asked for: "a timer in the corner of the screen with a picture, to say something like countdown to the New Year".

- **A new timer kind, countdown to a date and time** (`TimerMode::CountdownToDateTime`, spec mode `countdownToDateTime`), beside the countdown to a time of day, which is unchanged (it still counts to the next time that time comes round). The target is kept as **milliseconds since 1970 UTC** (`timers.target_at_ms`) and sent as `endsAtMs`, so the render process counts to a fixed moment on its own clock and a change to or from summer time on the way is just an hour more or less of real time (`tst_timers::dateTimeCountdownIsSummerTimeSafe`). Dates are typed day first (`31/12/2026`, `31.12.26`), or year first (`2026-12-31`); without a year, and for the presets New Year and Christmas, it is the next one still to come. A moment already past is refused.
- **Days in front** from a day away: `12d 04:31:09`. The letter "d" rather than "days", because the render process has no translations and the output must read the same in every language; under a day it is `4:31:09` and `4:59` as for every countdown. An optional **finish text** ("Happy New Year!") replaces `0:00` once it is over. Only this kind shows days, so other timers' text is unchanged. `core::show::timerText` (C++) and `render/slides/timertext.js` (QML) follow the same rules.
- **The corner countdown is a third prop kind** (`PropKind::Countdown`, the scene's `prop.countdown`), next to the lower third and the corner picture, so it stays up across slides, one of each kind can be up at once, and Clear Props / Clear All take it down with the rest. It keeps the timer's id; the scene carries the timer's spec, which the Props controller sends again when the timer is started, paused or reset (and takes down if the timer is removed). The time is worked out in `SlideContent` from `wallMs`, the render process's clock, as composed slides do, and the operator's Live frame ticks its own copy.
- **Size from a 16:9 height**: the plate, picture and text are shares of `min(height, width x 9/16)`, so on a 5:4 projector the countdown takes the same share of the width as on 16:9, and the plate never grows wider than the screen (the heading is cut short with "..." first). The output's overscan inset applies to the whole picture, so it stays inside it. Colours are the prop colour keys: `boxColour` (the plate, dark by default so the time reads over any slide), `titleColour` (the heading), `textColour` (the time).
- **Schema version 6** rebuilds the `timers` and `props` tables (SQLite cannot change a CHECK constraint) to allow the new mode and kind and add `target_at_ms` and `finish_text`. As with any schema version, an older Lumen will not open a library this version has opened. **Protocol version 15**: a v14 renderer would refuse a prop with only a countdown, or the new timer mode.
- Tests: `tst_timers` (text with days, past target, finish text, date parsing and presets, summer time, adding in the popover), `tst_props` (stored and read back, shown on the Props layer and in `liveProps`, follows its timer, Clear Props; drawn by the render process in the right corner at 1920x1080, 1280x1024 and with 5% overscan, counting between frames), `tst_repositories` (both new rows).

## 2026-12-02: scripture options in view; Enter twice shows

The slide options (Verses per slide, Reference, Copyright line) moved from under the slide preview, where a short window scrolled them out of sight, to a row under "Side by side with" that wraps; the preview keeps the column's full width. In the Scripture window Enter sends the passage to Preview and Enter again on the same slide puts it on the screen (Shift+Enter still does it at once); the button reads "Show now (Enter again)". `tst_scripture_bundled::quickSearchInTheWindow` checks Enter twice.

## 2026-12-02: the scripture reference just under the words

On a single-translation slide the reference sat at the bottom of the safe area however short the verse, far from the words. A new text style option, `footerFollowsText` (in JSON only when true), puts the footer just under (or over) the words where the body draws them, by the theme's vertical alignment; the words' placement and fitting are unchanged. The built-in scripture theme turns it on. Existing libraries take it once (settings key `themes/scriptureSans2`) for a scripture theme still in either earlier built-in look (serif, or the first sans look). New `tst_theme_fit::scriptureReferenceFollowsTheWords`.

## 2026-12-02: appearance, Phase 3 first step (Glass on/off; the main and scripture windows)

From docs/plans/appearance-liquid-glass.md (decisions agreed 2026-12-02: glass off by default, Dark glass the reference, a warm-neutral backdrop, never a blurred copy of the live slide):

- **The switch:** Plan ▾ → Appearance… → **Glass** (beside System, Light, Dark), saved by `app::Appearance` in QSettings `ui/glass`, **off by default**. Main.qml binds `Theme.glassWanted`; `Theme.glass` is what is drawn.
- **Fallbacks:** glass is not drawn with Qt Quick's software renderer (`QQuickWindow::graphicsApi()`, `sceneGraphBackend()` or `QT_QUICK_BACKEND`/`QMLSCENE_DEVICE` asking for it, or `GraphicsInfo.api` once a window draws) nor when the computer asks for less transparency: Windows `HKCU\…\Themes\Personalize\EnableTransparency = 0` (read with QSettings, no Windows headers), macOS `com.apple.universalaccess reduceTransparency` (CoreFoundation; what `accessibilityDisplayShouldReduceTransparency` reads), elsewhere never; read at start and whenever Lumen becomes active; `LUMEN_REDUCE_TRANSPARENCY=1/0` overrides. The operator's choice is kept, and the Glass entry says "Off: basic graphics" or "Off: less transparency set". Panels are then their solid tokens. (The plan's "when frames get slow" fallback is not done.)
- **Backdrop (`GlassBackdrop.qml`):** a gradient (Dark #1E1A17 → #0D0C0B; Light #F6F1E9 → #E8DFD2) with three soft warm glows (amber, rose, sand), nothing that moves. The glows are drawn at a quarter of the window size and blurred by MultiEffect into two `ShaderEffectSource { live: false }` textures: the backdrop's, and the panels' (blurrier, a little more saturated; with the gradient under it so it is opaque). They are made again only 250 ms after the window's size stops changing, or when the mode changes; meanwhile the cached textures are stretched. One backdrop per window (a texture belongs to one window), loaded by URL only while glass is on, so a Qt without QtQuick.Effects only loses the glass (the .deb now depends on `qml6-module-qtquick-effects`).
- **`GlassPanel.qml`:** the panels' blurred texture, positioned so its part under the panel shows (three strips that leave out the corner squares, so nothing shows outside the rounded corners; no custom shader, so no Qt Shader Tools dependency), then the tint (Dark `#9E10131A` = the mockup's `--content` 62%; Light white 72%), a 1 px rim (`--lg-rim-soft`) and a brighter top edge (`--glass-highlight`), radius 18 (the plan's 14-18; the mockup's 26 cut into the panels' rows). The toolbar uses a slightly clearer tint (Dark 60%, Light 65%). It sits behind each panel's content (Loader, z -1, active only with glass), so words draw over it at full opacity, and **Preview, Live and slide cards draw over it and stay solid**: glass is never over a slide or a video.
- **Applied to:** toolbar, service plan, slide grid, Preview/Live column, library and the scripture window's dialog, in Dark glass and Light glass. With glass the panels float 8 px apart and from the window edge; the panels' 1 px dividing lines are hidden (the rim replaces them). Popovers, menus, the editor, toolbar capsules, the rim/sheen shader and motion are left for later steps.
- **Contrast:** `tst_appearance::glassTextContrast` takes each tint over the backdrop's lightest and darkest points (each gradient stop, and each glow at full strength over each stop) and checks text, textMuted, link, liveText and nextText ≥ 4.5:1 in both modes. The Dark toolbar tint was raised from 55% to 60% for nextText (4.59:1 now).
- **Speed** (debug build, offscreen OpenGL on llvmpipe, 1440 × 900, `tst_glass::frameTimeWithAndWithoutGlass`): glass off a frame every 16.8 ms, 1.2 ms from frame start to presented, CPU 1.9 ms a frame; glass on 17.7 ms, 2.2 ms, CPU 2.5 ms; idle with glass, 0 frames a second (nothing is re-blurred or redrawn). Space to screen with glass on (`tst_send_live_latency_glass`): median 13.4 ms, 95th percentile 34.2 ms (glass off in the same run: 14.2 / 16.7 ms), under the 50 ms limit.
- **Tests:** new `tst_glass` (runs with `QT_QUICK_BACKEND=rhi`, skipped where no GPU renderer can draw, checked by `tests/support/gpuprobe.h` with a throwaway window whose `sceneGraphError` is connected: on CI's offscreen runners it may skip): glass items only while on, in both windows; no glass over Preview/Live/visible slide cards and the frames' pixels unchanged; one blur per settled resize and per mode change; frame time; screenshots (main/scripture × dark, dark-glass, light-glass, light). `tst_appearance` gains `glassChoiceIsRemembered`, `glassFallsBack` (software renderer, reduce transparency, the menu's reason), `glassTextContrast`. `tst_send_live_latency` runs a second time as `tst_send_live_latency_glass` (LUMEN_TEST_GLASS=1). No earlier test changed in what it checks.

## 2026-12-02: glass without gradients

The user asked for no gradients in the glass look. The backdrop behind the glass panels is now one flat warm-neutral colour (`Theme.backdropTop`) with no glows; the cached blur and the panels are unchanged (they now sample a flat colour). Contrast checks still hold (the flat colour is within the range they test).

## 2026-12-02: Props popover fits; the song window follows the look

The Props popover's content was laid out at its own widest child's width, so long picture names pushed every row past the popover's right edge; it is now pinned to the popover's width, and the corner countdown's pictures are small thumbnails (the library's own) with the chosen picture's name under them. The song words window now follows the appearance: with Glass on it is one glass panel over the main window's backdrop (only while open), its sections use the glass-aware fill, and the part names use a darker shade of the part colour in Light (the pale tint was made for Dark). New `tst_glass::songWordsWindowFollowsTheLook`.

## 2026-12-02: Lumen keeps its own copy of imported media

A real report: a picture dropped on a song showed black on the projector. The song's background pointed at a screenshot that had since been deleted from its folder; Lumen only remembered where imported files were. Now `MediaLibrary` copies each imported picture, video and audio file into Lumen's data folder (`media/<fingerprint>/<its own name>`, so names shown stay the same and a file is copied once), and stores the copy's path. Media imported before is copied once at start (settings key `media/keptCopies`) while the originals still exist, and song and theme backgrounds that named the old paths are pointed at the copies. A media card whose file is gone says "File missing". Removing media leaves the copy (a song may still use it as its background). Tests that compared played paths with the test files' paths now compare file names (`tst_media::isMedia`); new `importedFilesAreKeptByLumen` and `tst_song_background_output` (a picture dropped on a song reaches the real output, with a name like a screenshot's).


## 2026-12-02: appearance, Phase 3 finished (capsules, glass popovers and menus, the editor, slow frames)

From docs/plans/appearance-liquid-glass.md, with the user's later rules: **no gradients anywhere**, glass **off by default**, Preview/Live frames, slide cards and video previews always solid, going live / Next / Previous never animated.

- **Capsules** (`Capsule.qml`, `GlassPanel` kind `capsule`): with glass on, the toolbar itself is clear and its groups float as clear-glass capsules: brand, Show/Edit, Timers/Props/Message, the Clear/Logo/Black group and the output lights; the tile sizes (S/M/L/XL) and Previous/Next are capsules too. A capsule is a tint (`glassCapsuleTint`, clearer than the panels), a flat 1 px rim (`glassStroke`) and a second inner 1 px line (`glassInnerRim`); it samples no blurred texture (what is behind shows through the tint, so it costs a rectangle). Plain buttons in a capsule (`LButton.capsule`) lose their own fill and become pills; Clear All, Black, Logo/Message when on and Next keep theirs; the chosen Show/Edit segment is `glassSegmentOn`. With glass off nothing is padded or drawn: the layout is exactly as before (`tst_glass::toolbarCapsulesOnlyWithGlass` compares the button's place). The toolbar folds its Clear buttons a little earlier with glass (the capsules' padding is counted).
- **Popovers and menus** (`GlassPopup.qml`): every toolbar and plan popover (Timers, Props, Message, Stage, Stream, Share, Remote, Updates, Cues, the Screens setup), the Plan ▾ and item menus, Clear ▾, the transition menu and the output-off confirmation. Solid without glass (the window colour, a 1 px border, as before); with glass the blurred backdrop and `glassPopupTint` (88% dark, 92% light: more opaque than the panels), radius 16. The toolbar popovers open just under the toolbar (`Main.popoverTop`, which follows the glass margin) and the scrolling ones cap their height at the room left in the window (`roomBelow`). Checked open at 1024 × 768 and 1920 × 1080 (`popoversAreGlassAndFit`: inside the window, nothing running off their right edge, glass behind). The Props popover's "No props yet" line now wraps: unwrapped, it made every row wider than the popover.
- **The editor and the theme editor:** Edit mode is one glass panel in the slides' place (only while shown), its canvas, slide cards and text wells solid; the theme editor is a glass dialog, its preview in the slide's real colours.
- **Frames get slow** (`app::FrameMonitor`): while glass is drawn, each frame of the operator window is timed from `beforeFrameBegin` to `afterFrameEnd` (render thread; idle time never counts). When the median of the last three seconds (at least 20 frames, after a one-second warm-up) is over 25 ms, or 1.5 frames of the screen's rate where that is slower, glass is off for the rest of the session and Plan ▾ → Appearance → Glass says "Off: this computer is slow to draw it". It never comes back on in that session, not even when the switch is turned off and on. Tested with numbers fed in (`tst_appearance::slowFramesFallback`) and with a 35 ms slow source in the real window's render pass (`tst_glass::slowFramesTurnGlassOffOnce`: median 35.9 ms, off once).
- **Motion** (`Motion.qml`, after Emil Kowalski): 150 ms hover and press, 200 ms popovers, 250 ms at most, `Easing.Bezier` 0.23, 1, 0.32, 1; transform and opacity only. Buttons press to 97% and their hover veil fades; popovers and menus grow from their control (scale 0.96 → 1 with a fade). Nothing animates for Previous/Next (`pressMotion: false`), going live, item changes, or for 400 ms after a window opens (main, scripture, song words). Popovers close at once (no exit animation).
- **Speed** (debug build, offscreen OpenGL on llvmpipe, 1440 × 900): glass off 1.0 ms to sync and render a frame, CPU 1.6 ms; glass on 1.6 ms, CPU 2.7 ms; idle with glass 0 frames a second. Space to screen with glass on: median 12.6 ms, 95th percentile 17.8 ms; click 13.1 / 38.9 ms (glass off in the same run: Space 17.9 / 20.2, click 13.4 / 15.7), under the 50 ms limit.

## 2026-12-02: appearance, Phase 4 (focus, contrast, high contrast, reduce motion)

- **Keyboard:** buttons, Show/Edit and menu lines take the keyboard with Tab and show a 2 px ring in `focusRing` (dark #8DB4FF, light #1D4ED8) with a thin line of the window colour inside it, drawn on the control's own edge so a scrolling list never cuts it off. Enter or Return presses the focused control; **Space is left to the window, so it is always Next slide**, even from a focused button; Escape closes a popover or menu and gives the keyboard back to the show. Checked on glass by the ring's pixels (`tst_glass::focusRingOnGlass`) and without (`tst_appearance::focusRingWithTab`).
- **Contrast:** words on the toolbar capsules, the chosen Show/Edit segment, capsules inside a glass panel, popovers and the bare backdrop (the plan's name) are checked at 4.5:1 in Dark and Light glass, and the focus ring at 3:1 on each (`capsuleAndPopoverContrast`). Live, Next and OK are at least 90° apart in hue (Next and OK 60°), each 3:1 on the surfaces, and the problem banner is clearly darker than Live (`stateColoursStandApart`).
- **High contrast:** follows the computer (Qt 6.10+'s contrast preference; on Qt 6.8, Windows `SPI_GETHIGHCONTRAST` and macOS "Increase contrast") or Plan ▾ → Appearance → High contrast (as the computer, on, off; QSettings `ui/highContrast`). It uses `darkContrastPalette`/`lightContrastPalette`: opaque surfaces, borders at 3:1 or more, words at 7:1, and no glass ("Off: high contrast").
- **Reduce motion:** follows the computer (Windows `SPI_GETCLIENTAREAANIMATION`, macOS "Reduce motion", KDE animation speed "instant", GNOME `enable-animations` read with gsettings in the background) or Plan ▾ → Appearance → Reduce motion (QSettings `ui/reduceMotion`); every duration is then 0. `LUMEN_REDUCE_MOTION` and `LUMEN_HIGH_CONTRAST` override the computer; the tests set both to 0 so results never depend on the machine.
- Qt APIs newer than 6.8.3 (the contrast preference) are behind `QT_VERSION_CHECK(6, 10, 0)`.

## 2026-12-02: the glass tests on CI (macOS crash, Windows output)

On CI (Qt 6.8.3) macOS crashed inside the GPU probe's window in `tst_glass` and `tst_send_live_latency_glass` (offscreen platform with Qt RHI), and Windows' failure output was lost because the rerun step forced the software renderer (every glass case skipped). The probe is now its own program, `lumen_gpu_probe`, run as a child process: it draws what glass uses (a MultiEffect blur, a cached `live: false` texture, a shader effect) and must present three frames; a crash, abort, scene graph error or software fallback there only makes the tests skip, with the probe's reason. `tst_glass` prints unbuffered and reports scene graph errors as warnings. The CI rerun step now reruns failed tests through `ctest -R <name> -V`, with each test's own environment.

## 2026-12-02: popovers keep the mouse wheel

A real report: scrolling the Props popover's list also scrolled Preview and Live behind it. With a touchpad (pixel steps in a begin/update/end gesture), once the popover's list reached its end the rest of the gesture went on to the Preview/Live column underneath. Every popover is a `GlassPopup`, which now has a full-size `MouseArea` under its content that accepts any wheel event its own content does not take. `tst_props::popoverKeepsTheWheel` scrolls past the end of the Props list with a mouse wheel and a touchpad gesture and checks the column behind does not move (it fails without the guard).

## 2026-12-02: see-through prop boxes

Asked for so a picture or video behind shows through a lower third or corner countdown. Each prop has a box opacity (prop data `boxOpacity`, 25, 50, 75 or 100 percent; absent means solid), chosen in the Props popover under Colours ("See-through: Solid 75% 50% 25%") with `PropsController::setBoxOpacity`. The renderer multiplies the box colour's alpha by it (`SlideContent.boxFill`), for the lower third's band, the corner countdown's box and the corner picture's plate. Saving a prop's data and refreshing it on the output when it is up is now one helper (`PropsController::store`). New `tst_props::boxOpacityIsKeptAndShown` and `rendererDrawsASeeThroughBox` (black at 50% over white is mid grey).

## 2026-12-02: backgrounds for all songs and all passages

Two real reports: a picture dropped on a passage from the Scripture window did nothing (those passages are not kept in the library, so the background had nowhere to go), and the user asked for one picture or video behind every song and another behind every passage. Both use the default song and scripture themes' backgrounds: the Media tab's **For all songs** and **For all scriptures** (`OperatorController::useForAllSongs`, `useForAllScriptures`, `clearBackgroundForAll`, `backgroundForAll`, through `setThemeBackground`), and a picture dropped on a Scripture-window passage sets the scripture theme's background. What is live follows at once when it is of that kind and has no background of its own; a song's own background always stays (`refreshThemes` no longer replaces it). A Scripture-window passage takes the scripture theme's background as it is when shown. New `tst_media::backgroundForAllSongsAndScriptures` and `tst_scripture_bundled::pictureBehindAPassage`.

## 2026-12-02: a Bible added from a file: no licence reminder on the slides

A Bible added from a file without a notice of its own put "<name>. Added from a file: check its licence before public use." on every slide, and the user asked for it off the screen. Such a Bible's line on the slides is now its file's own notice, or nothing (the reference already names it, "John 1:1 (NKJV)"); Bibles added before this lose the reminder from their slides too. The reminder stays for the operator, under the Scripture window's preview. Lumen still never ships or fetches copyrighted Bibles; checking a Bible added by hand stays the church's responsibility. `tst_scripture_bundled` checks the reminder is shown to the operator and not on the slides (it expected it in the line before).

## 2026-12-02: props step aside from the words

Asked for: when a verse or song's words would run into a prop on screen (lower third, corner picture, corner countdown), the prop disappears until a slide whose words leave it clear goes up. Each slide layer measures where its words are drawn (`SlideContent.wordsAreas`: the painted part of the body and footer for themed text, of each text element for composed slides such as side by side; not their boxes), the output's `LayerStack` hands them to the Props layer (`avoid`), and each prop fades out (200 ms) while it overlaps any of them and back in when it does not. The operator's Live frame does the same. Nothing is stored; the prop stays up and reappears by itself. New `tst_props::propsStepAsideFromTheWords` (short words keep the lower third and corner countdown; words filling the screen hide both; short words again bring them back).

## 2026-12-03: every new control checked on Windows sizes

The user asked that all of the recent changes fit on Windows with nothing cut off or spilling. `tst_window_sizes` (run on Windows CI with Windows' fonts, at 1024x768 to 1920x1080 and 125%/150% scaling) now also checks the Media tab's For all songs / For all scriptures and Size buttons and the Songs tools row (New song…, Edit words…, Second language…, Collections); new `tst_scripture_bundled::scriptureWindowFitsSmall` checks the Scripture window's options and preview at 640x420, 900x600 and full screen, and that the whole preview shows as the window opens (it now opens 900x660: at 600 high the preview's bottom was hidden); new `tst_props::popoverContentStaysInside` checks nothing in the Props popover (every Colours section open, three props) passes its sides at 1024x768. `tst_props::popoverKeepsTheWheel` finds a window height where the column behind can scroll, and skips with the reason where it cannot (Windows' smaller fonts).

## 2026-12-03: the most used translations first

Asked for: in the Scripture window, the translations used most always come first. Each time a passage is shown, previewed or added, its translation (and a side-by-side one) is counted (`ScriptureController::translationUses`, settings `scripture/translationUses`); the Translation and Side by side rows put the most used first, then those used lately, then the bundled order. The order is taken when the window opens, so buttons do not move under the pointer during a service. New `tst_scripture_bundled::mostUsedTranslationsFirst`.

## 2026-12-03: popovers open under their button

Asked for: Timers, Props and Message open under the button clicked, not on the right over Preview and Live. `Main.popoverX` places each under its toolbar button (Toolbar exposes `timersItem`, `propsItem`, `messageItem`), moved left only as far as needed to stay inside the window, and worked out again as it opens and whenever the bar lays itself out (after a resize). Stage and Stream still open at the right, under the output lights they come from. New `tst_props::popoversOpenUnderTheirButton` (1920 and 1024 wide); `popoverKeepsTheWheel` moves the popover over the Preview/Live column to test there; `tst_operator_window::clickingOutsideCloses` clicks a slide whose middle the popover does not cover.

## 2026-12-03: the reference by the verse in every theme; props shrink before they go

The reference still sat at the bottom on the user's own scripture theme (changed by hand, so the one-time update of built-in looks rightly left it). `scriptureStyle` now sets `footerFollowsText` for every scripture slide, whatever its theme: the reference sits directly under the verse (over it for Above). And props no longer vanish at the first touch: a prop that would cover the words is first drawn at 85%, then 70% of its size, kept at its corner (`SlideContent.fitScale`); only if even that still covers them does it step aside, coming back when the words leave room. New `tst_themes::scriptureReferenceAlwaysByTheWords`; `tst_props::propsStepAsideFromTheWords` adds words touching the top of the lower third (it shrinks and stays).

## 2026-12-03: how messages look; the centre text prop

Asked for: choosing where a message goes and how big it is, its text and background colours, a see-through background, and the speed of a scrolling message. The Message popover's **Look** has Place (Top, Bottom), Size (S, M, L), Text and Background colours (the slide colour swatches), See-through (Solid, 75%, 50%, 25%, None) and Scroll speed (Slow, Normal, Fast); Still / Scroll replaces the Ticker toggle. They are kept in the settings (`messages/place`, `size`, `textColour`, `boxColour`, `boxOpacity`, `ticker`, `speed`; `OperatorController::messageOptions` / `setMessageOption`) and every message (typed, recent or from a template) carries them in its style (`place`, `textSize` (not `size`, which marks themed text), `textColour`, `boxColour`, `boxOpacity`, and `ticker`/`speed`). Sizes are shares of a 16:9 height (`min(height, width·9/16)`), so a 5:4 projector shows the same share of its width; a message without a look (an older operator) draws the black 70% banner at the top as before. The default banner is now black at 75%. A ticker's speed is a share of the screen width per second (Slow 8%, Normal 15%, Fast 25%; it was 20%, a little fast to read) and its place is worked out from the render clock (`SceneModel.frameMs`, each content's `shownMs`) instead of a QML animation, so it moves at its speed on any machine and the tests can step it. A message's banner is added to the areas props avoid (`LayerStack.messageAreas`): a lower third under a large bottom message, or a corner prop under a top one, steps aside; the message itself always shows. The operator's Live frame does not draw messages (it never did), so there props do not step aside for one.

Also asked for: a prop in the centre with topics and text while a lower third shows at the left. New prop kind **centre text** (`PropKind::Centre`, part `centre`: `heading`, `text`, `place` top/middle/bottom, `size` S/M/L; colour keys boxColour, accentColour (a bar along its top), titleColour, textColour, and boxOpacity). It is drawn centred across the screen, at most about 62% of a 16:9 width; at the bottom it sits above any lower third, corner countdown or corner picture under its columns, and at the top below a corner one, so they never overlap (checked at 1920x1080 and 1280x1024, with overscan). It shrinks then steps aside from the words like the other props (`fitScale`, which now also takes centred anchors). **Schema version 7** rebuilds `props` for the new kind (as in version 6; an older Lumen will not open a library this one has opened, and 0.3.0 already changes the library format). **Protocol version 16**: a v15 renderer would refuse a prop with only a centre text. New tests in `tst_props` (options kept and sent, the look drawn at top and bottom with colours and see-through, ticker speeds on the manual clock, props stepping aside from a message, the Message popover fitting at 1024x768, the centre text kept, shown with a lower third without overlapping, stepping aside, and in the popover), `tst_repositories::crudCentreProp`, and `tst_window_sizes` checks the Look and centre text rows; `tst_props::popoverContentStaysInside` now has four props open.

## 2026-12-03: centre text on the lower third's row; lower thirds with sizes, sides and a logo

Asked for: a centre text at the bottom on the same line as the lower third; every lower third with size options; lower thirds on the left or the right; a church logo beside a lower third, taking its size. A bottom centre text now shares the lower third's row (bottoms in line), centred in the room between the lower third and the other side (or a bottom corner prop) and narrowed to fit; only when that room is under 30% of the height does it sit above them. A lower third's data may hold `size` (s, m, l; everything in it scales, its bottom edge stays where a medium one's is), `side` (right; left when absent) and `logo` (a copy of the picture, sent as a file URL), drawn inside the band beside the words at their height. `PropsController::addLowerThird(line1, line2, size, side, logo)` (the last three optional), `setSize` (lower third, corner countdown, centre text), `setSide`, `setLogo`; the Props popover has S/M/L, Left/Right and Logo… when adding, and Size, Side and Logo rows under each prop's Colours. New `tst_props::lowerThirdSizeSideAndLogo` and `rendererDrawsLowerThirdSizesSidesAndLogo`; `rendererDrawsCentreWithLowerThird` now expects the shared row at 1920 (it expected the centre text above).

## 2026-12-03: props without a bar; a lower third and centre text as a pair

Asked for: no coloured bar on props, more room between a lower third's logo and its words, and a lower third and centre text that size themselves together so the output looks coherent. The lower third's edge bar and the centre text's top bar are gone (and their "Bar" colour from the Props popover; `accentColour` is still accepted in stored data, unused); the logo's gap to the words doubled. When a centre text shares the lower third's row it takes the lower third's size (S/M/L) and both are as tall as the taller, the words centred in each; alone it keeps its own size. `tst_props::centreTextPopover` no longer clicks a Bar swatch (it checks there is none); `rendererDrawsLowerThirdSizesSidesAndLogo` checks the pair's heights match and a small centre text next to a large lower third grows with it.

## 2026-12-03: a lower third and centre text as a balanced pair

The pair still looked off: the centre text sat beside a long lower third rather than in the middle, and the lower third's larger name made it look bigger. Shown together at the bottom, the centre text is now in the true middle of the screen; it uses the lower third's text sizes (topic as the name, text as the title), padding and corners, and both are as tall as the taller. If they do not fit side by side at full size (a long name, a logo), both shrink by the same scale, measured at full size, down to 60% (`centreBox.pairScale`); the lower third is never wider than the room beside the centre text, and its lines shrink a little or are cut short only as a last resort. Without a lower third, a bottom centre text is centred in the room left by a bottom corner prop. `tst_props::rendererDrawsLowerThirdSizesSidesAndLogo` checks the user's case (a long name with a logo): centre text at the middle, same text sizes and height, not touching.

## 2026-12-03: a countdown whose timer was removed; props in small previews

The user's Countdown to Christmas showed its heading with no time: its timer had been removed. Showing a corner countdown whose timer is gone is now refused with how to fix it ("choose one under Colours → Timer"), and a countdown's row has a Timer choice (`PropsController::setCountdownTimer`). And the operator's Live frame cut the lower third short ("Pst. …"): props' text had minimum pixel sizes (10/8 px) that only ever applied to small previews and made the words too big for them; they are gone (an output is never small enough to need them). New `tst_props::countdownWhoseTimerWasRemoved` and `lowerThirdNotCutInASmallPreview`.

## 2026-12-03: the corner countdown's picture beside its words

A corner countdown's picture was as tall as the heading and time together and up to 3x as wide, pinned to the top: a wide picture looked far too big and out of line. It is now 80% of the words' height, centred beside them, and never wider than 1.6x its height (a wider picture is shown smaller). New `tst_props::countdownPictureSitsBesideTheWords`.

## 2026-12-03: the Props and Timers popovers made clear; every prop resizable

Asked for: "All props should be able to be resized; look at the timers and props menus, clarify everything there; some things are confusing or in the wrong place."

- **Props, each prop's row**: its kind (LOWER THIRD, CENTRE TEXT, CORNER PICTURE, CORNER COUNTDOWN; ON AIR under it while up), name and summary, an explicit **Show / Hide** (`propShow-N`; a click on the row still toggles), **Edit** and **Remove**. **Edit** replaces "Colours" (it already held size, timer, side, logo and see-through) and keeps the objectName `propColours-N`, so the tests that open it are unchanged. Its panel is in one order: the **words** (new: editable, saved on Enter or leaving the box), the place (Side, Corner or Place), **Size S/M/L**, then the timer, logo or picture (new: a corner picture's or countdown's picture can be changed), then colours (labelled "Name colour", "Box colour"...) and See-through. Open panels are kept by the prop's id (new model column `propId`), since props are listed by name and renaming one can move it.
- New `PropsController::setText(row, key, value)` (lower third `line1` (never empty) and `line2`; centre text `heading` and `text` (not both empty); corner countdown `heading`; the prop's name follows as when added), `setCorner` (corner picture, countdown), `setPlace` (centre text), `setPicture` (corner picture, never none; countdown, empty for none; copied as when added) and `fileUrl` (a library path as a file URL for `addBug`). All go through `store()`, so a prop that is up changes on the output at once. The "timer was removed" message now says "Edit → Timer".
- **Every prop resizable**: a corner picture now has S/M/L (8, 12, 18% of the height; `addBug(image, corner, size = "m")`, `setSize` accepts it). One stored before keeps its number (0.12), which the renderer still draws and the popover shows as M; choosing a size replaces it. **Protocol version 17** (a v16 renderer would draw a corner picture sized "m" with no height).
- **+ New prop**: the four stacked "ADD ..." sections became one area with four tabs (`newPropTab-lowerThird`, `-centre`, `-bug`, `-countdown`), one form at a time, each in the order words → picture/timer/logo → place → size → **Add**. A corner picture is no longer added the moment a file is chosen: choose it (library thumbnails `bugPicture-N` or `bugPictureFile`), the corner and the size, then **Add corner picture** (`propAddBug`); Add without a picture says why. The existing objectNames stay on their controls. Tests that reach a form other than the lower third's now click its tab first: `tst_props::cornerCountdownPopover` and `centreTextPopover`, and `tst_window_sizes` (which now checks every tab's rows and the Timers popover's rows at every size). `tst_props::popoverContentStaysInside` opens each tab with every Edit panel open.
- **Timers**: Start/Pause/Reset only for countdowns for a set time and count-up clocks (as before), the buttons on a line under the name and time, Remove beside the time. **On stage** → **On stage display**, **Off the stage** → **Off the stage display**, with a line saying the stage display faces the pastor and band and the audience sees a timer through Props → Corner countdown or a countdown slide. **Show in a corner…** (`timerCorner-N`) closes Timers and opens Props on the Corner countdown form with that timer chosen (`TimersPopover.cornerRequested`, `PropsPopover.newCountdownWith`, `TimerController::timerId`). "BEFORE THE SERVICE" → **COUNTDOWN SLIDE BEFORE THE SERVICE**, with a line on what it does. Under ADD A TIMER a line says what the chosen mode does, and the value box asks for "Minutes, e.g. 5" or "Time of day, e.g. 10:30".
- New tests: `tst_props::propsAreEditable`, `cornerPictureSizes`, `rendererDrawsCornerPictureSizes`, `propsPopoverEditAndTabs`; `tst_timers::timersPopoverExplainsItself`. With `LUMEN_SCREENSHOT_DIR`, `popoverContentStaysInside` saves the Props popover for each tab (`props-popover-<tab>-edit.png`, `-form.png`) and `timersPopoverExplainsItself` saves `timers-popover.png`.

## 2026-12-03: props never shrink too small to read

With side-by-side verses the props shrank until they were too small to read. A prop making room for the words now shrinks one step only, to 85%, and otherwise steps aside (it went down to 70% before); a lower third and centre text shrinking together to fit side by side stop at 75% (it was 60%), cutting a long line short only as a last resort. `tst_props::propsStepAsideFromTheWords` now expects the 85% step (it accepted 70%).

## 2026-12-03: full screen, the sermon and the minister together

Asked for: "the middle prop with the sermon stuff and the lower third prop with the minister and title can be a full screen where sermon details is first and the minister details second, central and very bold".

- **Full screen** (`propFullScreen`, top of the Props popover; `PropsController::showFullScreen`, `hideFullScreen`, `toggleFullScreen`, `canFullScreen`, `fullScreenShown`) puts one card on the Props layer: the centre text's topic (Black weight, largest) and text, a space, then the lower third's logo, name (Bold) and title, centred. It uses the centre text and lower third that are up, else the first of each in the list (props are listed by name; the library keeps no "most recent"): simple, and the operator decides which by putting them up first. Disabled without one of each; while up it reads **Back to props**.
- **Props JSON**: `prop.fullScreen` {`id`, `centreId`, `lowerId`, `heading`, `text`, `line1`, `line2`, `logo` (file URL), `titleColour`, `textColour` (the centre text's), `nameColour`, `roleColour` (the lower third's text and title colours), `boxColour`, `boxOpacity` (the centre text's, for the scrim)}, alone on the layer, so the other props are hidden while it is up. The props that were up are kept by the controller and put back by Back to props; showing any prop ends the card and brings them back with it; Clear Props (or Clear All) takes it down and forgets them. Editing the centre text or lower third it uses updates it at once. **Protocol version 17** (already raised for corner picture sizes) covers it; `Scene` accepts a prop with only `fullScreen`.
- **Render** (`SlideContent`: `fullScreenScrim`, `fullScreenCard`): sizes are shares of `min(h, w x 9/16)`, so a 5:4 projector shows it as a 16:9 screen does; text wraps within 84% of the width (topic up to 3 lines, text 4, name and title 2) and the whole card shrinks to 90% of the height if it must; the output's overscan inset applies as for everything else. **Backgrounds and videos keep showing**: the scrim is the centre text's box colour (black by default) at its see-through, 55% by default and never above 85% (a "Solid" box would otherwise hide the video).
- It **does not step aside** from slide words (it is deliberately full screen) and **stays up when a song or verse goes live**, since the Props layer is above the slide layer; the user guide says to take it down first when the words should show. The operator's Live frame draws it (`SlideFrame.hasProps`), and the Layers row reads "Full screen: <topic>".
- Tests: `tst_props::fullScreenCard` (needs both, JSON, alone on the layer, edits follow, Back restores the props before, Clear Props, showing a prop ends it, Live frame), `fullScreenButton` (disabled, then on, label), `rendererDrawsFullScreen` at 1920x1080, 1280x1024 and with 5% overscan (order top to bottom, centred, weights and sizes, inside the picture, the scrim darkens a known background to 45% and it still shows).

## 2026-12-03: full screen hides the slide; bars without logos; one bottom line; the song window's accent

From the user's checks: (1) with the full-screen card up, a song's words showed through it; the output's `LayerStack` (and the operator's Live frame) now hide the Slide layer while a full-screen card is on the Props layer, and show it again when the card comes down; the background picture or video still shows under the card's scrim. (2) The full-screen card shows no logo. (3) A lower third without a logo has its edge bar again (in its accent colour); with a logo, the logo takes that place. (4) Bottom corner props (countdown, picture) stand on the lower third's bottom line when a lower third or bottom centre text is up. (5) The song words window used blue (`Theme.next`) for its Save button, current slide, selections and focus; it now uses the app's Coral like every other window (the parts' own colours stay). (6) File windows are not opened on the offscreen platform (tests, CI): a Windows CI test hit "From a file…" and waited on a dialog nobody could close. New `tst_props::fullScreenHidesWordsBarAndBottomLine`, `tst_song_words::songWindowInLight`.

## 2026-12-03: the theme editor finished (backgrounds, new and delete, what a theme is for, more text options)

A review of Library > Themes found it could only set a colour background (a theme whose background was a picture or video, such as one set by **For all songs**, showed as none, and choosing a colour silently replaced the video), could not make a theme from scratch or delete one, did not say clearly what a theme is for, and lacked options TextStyle already had. Now:

- **Backgrounds:** None, the colour swatches, or a picture or motion video from the media library (thumbnails, as in the Props popover's picture choice), plus **From a file…** (imported into the media library first, `setBackgroundFile`; no file window on the offscreen platform). `ThemeController` exposes the whole background (`backgroundKind` none/colour/image/video, `backgroundPath`, `backgroundPicture` (the picture, or the video's poster), `backgroundName`, `mediaChoices`) and has `setBackgroundColour`, `setBackgroundMedia(mediaRow)`, `setBackgroundFile`, `clearBackground`; `setBackground(colour)` stays as another name for `setBackgroundColour`. **Interface change:** `hasBackground` is now true for any background (it was true only for a colour); `background` is still the colour, invalid for a picture or video. Style changes never touch the background. `backgroundOfMedia` moved from `operatorcontroller.cpp` to `themes.h` to be shared. The editor calls `refresh()` when it opens, so a theme changed elsewhere (For all songs) shows as it is.
- **New theme** makes a theme in the built-in look for the chosen theme's kind (named "New song theme", "New song theme 2", ...). **Delete theme…** asks first. Judgement call on the default: deleting a kind's default makes another theme of that kind the default; the only theme of a kind with a default (songs, scripture, lower thirds) cannot be deleted (`canDeleteTheme`, `deleteTheme` in `themes.h`). Songs that used a deleted theme lose the link (the schema's `ON DELETE SET NULL`) and fall back to the default; what is in the plan is restyled at once (`refreshThemes`).
- **For** (Songs / Scripture / Lower thirds) is shown on each theme and in the editor. It can be changed for any theme that is not a default (a default stays with its kind, or that kind would have none); a theme still in its kind's built-in look takes the new kind's built-in look, a changed look is kept.
- **Words:** Italic and ALL CAPS beside Bold, and Line spacing (0.8x to 2.0x, steps of 0.1 in the editor, stored to the nearest 0.05). ALL CAPS is a new `TextStyle::uppercase` (in JSON only when true, so older files and Lumens read the same), drawn with `Font.AllUppercase` by `SlideContent` and measured the same way by `fitText` (`QFont::AllUppercase`), so fitting stays right; the stored words are unchanged. Not yet carried into composed layouts (side by side, two languages), which keep their own styles.
- **Reference / credits line** replaces "Footer" everywhere in the editor: where (below, above, off), placed **Right by the words** (`footerFollowsText`, now offered for song and lower third themes too) or **At the edge of the screen**, size, and colour (four swatches). Scripture is always right by the verse (`scriptureStyle`), and the editor's preview uses `scriptureStyle` for scripture themes so it shows what the output shows.
- **Preview:** the theme's background is drawn behind the words (colour, picture, or a video's poster with a "Motion video" note); **Words to try it with** offers the built-in sample, the first slide of up to four songs in the plan, John 3:16 and Psalm 23:1-3 (World English Bible, public domain).
- **Layout:** list, form and preview columns narrow at 1024 wide so the preview keeps at least 240 px; the theme list scrolls and New / Duplicate / Delete stay at its foot. Selected swatches and the name field use the app's Coral (`Theme.live`) instead of blue (as the song window did on 2026-12-03). New colours offered for the reference line are slide colours (allowlist); the operator UI uses Theme tokens only.

Tests: `tst_themes::newTextOptionsRoundTrip`, `uppercaseIsFitted`, `backgroundKindsInTheEditor` (none/colour/picture/video shown, set, cleared and reverted; a video kept when the font is changed and saved; From a file), `forAllSongsShownInTheEditor`, `newAndDeleteThemes` (names, default protection, a new default, songs fall back), `whatAThemeIsFor`, `textOptionsDrawnAndUsed` (italic, ALL CAPS, line spacing and reference colour drawn in the preview; a song theme's reference right by the words; used by a song in the plan), `previewShowsBackgroundAndWords`, `newAndDeleteInTheWindow`; `tst_window_sizes::everythingFits` now checks the theme editor at every size and saves `theme-editor-<size>.png`; `tst_themes::screenshots` adds `theme-editor-background.png`, and `tst_themes` joins the Windows layout screenshots step.

## 2026-12-03: a message's place and speed in view

The user did not find where a message shows or how fast it scrolls: both were behind the Message popover's "Look" button. "Where: Top / Bottom" now sits in the popover above Still / Scroll, and "Scroll speed: Slow / Normal / Fast" under it (greyed while Still); size, colours and see-through stay behind the button, now called "Colours & size…". New `tst_props::messageWhereAndSpeedInView`.

## 2026-12-03: more transitions

Asked for: "can you add more transitions too?" Added nine kinds to `TransitionKind` (scene JSON names in brackets): Push from left (`pushLeft`), Push down (`pushDown`), Wipe right to left (`wipeLeft`), Wipe up (`wipeUp`), Wipe down (`wipeDown`), Dip to black (`dipBlack`), Dip to white (`dipWhite`), Zoom out (`zoomOut`) and Slide over (`slideOver`). **Protocol version 18**; the six older kinds keep their names, so older scene JSON reads the same. In the menu, Push now reads "Push from right" and Wipe "Wipe left to right" (same keys), so each direction is clear; the menu has two columns so fifteen kinds fit at 1024 × 768.

- **Cheap on purpose.** `LayerStack.qml` changes only `x`, `y`, `scale`, `opacity` and clip rectangles (a scissor), plus one plain Rectangle for the dips. No ShaderEffect, MultiEffect, layer or blur, so nothing is drawn into a texture and a video under a transition is not processed again each frame.
- **Iris skipped.** A circular reveal needs a non-rectangular mask: Qt Quick's `clip` is rectangular only (rounded corners and radius are not clipped, a rotated clip is still a rectangle), so it would need OpacityMask/MultiEffect masking or a ShaderEffect over the video, which this request ruled out.
- **Dips** follow how a video switcher dips: the old stays fully up under a black (or white) rectangle that is fully up halfway, then the new is under it as it clears. The rectangle sits in that layer, so it covers that layer and the layers below (a song's background dips with its words) while props and messages above stay up.
- **Zoom out** draws the old over the new, shrinking to 80% and fading; an opaque new (a colour fill) stays fully up under it, otherwise it fades in (the same opaque logic as Fade's exact crossfade, which is unchanged).
- **Slide over**: the old stays where it is under the new; when the new is see-through (words) the old fades out, so two sets of words never sit on top of each other.
- The wipes keep the new content in place on screen (the clip item moves; the content is offset back), so the moving edge uncovers it rather than dragging it.
- **Durations**: the one Fast / Normal / Slow choice (300 / 600 / 1000 ms, Normal at first) applies to every kind, as before; a dip spends half of it going down and half coming up.
- The editor's per-slide "SLIDE TRANSITION" still offers Theme default / Cut / Dissolve: per-slide transitions are stored with the slide but not yet used on air, so offering more kinds there would promise something that does not happen.

Tests: `tst_show_controller::everyTransitionKindRoundTrips` (each name, each kind on every layer through scene JSON, older JSON, unknown kinds refused), `tst_render_layers::moreTransitions` (each new kind at 0, 0.5 and 1: positions, scale, opacity, clip and dip, and the pixels; also with 5% overscan), `slideOverFadesSeeThroughOld`, `tst_operator_window::everyTransitionInTheMenu` (names, inside the window, clicked, stored in settings, used for the Slide and Media layers).

## 2026-12-03: plan templates, the run sheet, and plans from OpenLP or a list

- **Schema version 8** (`0008_plan_extras.sql`): `plan_items.duration_seconds` (a planned length, 0: none; `PlanItem::durationSeconds`, `ItemView::durationSeconds`) and a new `plan_templates` table (id, name, items as JSON). A template is not a plan: it never shows in Open plan, and it holds no foreign keys, so a song can still be deleted from the library; a plan made from the template then leaves it out and says how many were left out (`plans::newFromTemplate` → `skipped`), and an arrangement deleted since falls back to the song's default order. Templates keep presentations, arrangements, headers, notes and lengths in order, never what is live. As with any schema version, an older Lumen will not open a library this one has opened.
- **Templates** (Plan ▾): **Save as template…** (named after the plan unless renamed) and **New from template ▸**, where choosing a template offers New plan from this template, Rename template… and Delete template… (asks first). The new plan takes the template's name and today's date. `OperatorController::planTemplates`, `saveAsTemplate`, `newFromTemplate`, `renameTemplate`, `deleteTemplate`; `plans::saveTemplate`, `listTemplates`, `renameTemplate`, `removeTemplate`, `newFromTemplate`.
- **Lengths**: an item's menu (right-click) has **Length…** ("5" is minutes, "4:30", "1:05:00", "5 min"; empty clears it). Shown on the run sheet only, so the plan column stays as it was.
- **Run sheet** (Plan ▾ → Run sheet…): an optional start time, then **Save as PDF…** (opens to print, like Print) or **Save as text…**. Each item in order with its number, kind (Song, Scripture, Presentation, Video or picture, Countdown), title, a song's key and order, length, start time (when a start is given and items have lengths; each start is the one before plus its length) and notes; headers divide it, in capitals. Written with QTextDocument and QPdfWriter (no new dependency; `runSheetText`, `runSheetHtml`, `writeRunSheet` in `planprint.h`, sharing the PDF writer with Print). `exportRunSheet(url, format, start)`, and `exportRunSheetTo(path, …)` for tests.
- **Import plan…** now also reads service orders made elsewhere, offline (`planimport.h`): **OpenLP 3** service files (.osz, the zip holding `service_data.osj`, or the .osj itself; OpenLP 2's pickled `.osd` is refused with "open it in OpenLP 3 and save it again", since reading Python pickles is unsafe), and **lists** (.txt: one item per line, `# Worship` a header, `Note: …` notes on the item above; .csv: the first field the item, the rest notes; a CSV whose first row names a Title column, as Planning Center's plan export does, also reads Type, Length and Notes). The plan is named after the file. Songs are matched in the library by title, folded as song search folds it (case, accents and punctuation ignored; a bracketed suffix may be left off); scripture references ("John 3:16-18", OpenLP's "John 3:16-18 (KJV)") are looked up with the scripture parser in the chosen translation and added as from the Scripture panel (`OperatorController::setScriptureAdder`, set by `ScriptureController`). Whatever is not found becomes a header in its place, and the plan's message line names the songs not in the library and the scripture not found; OpenLP custom slides, pictures, media and presentations become headers with a note to add them from the library, and are named too. Planning Center "Item" rows not found become headers without being reported (they are usually Welcome, Sermon, Offering).
- File windows for these are not opened on the offscreen platform (tests, CI); the Import plan entry follows the same rule now.
- Not done: lengths and templates are not carried in `.lumen` files or library sharing yet; the run sheet has no per-item start times of its own (only a service start plus lengths).

Tests: new `tst_plan_extras` (lengths parsed and written; templates saved, kept apart from plans, unchanged by later edits, made into a plan with notes and lengths, renamed, deleted, a deleted song skipped; the template pages in the plan menu at 1024x697; run sheet text with titles in order, start times, key, notes and lengths, and its PDF read back with QtPdf, titles in order; the Run sheet page fits and opens no file window offscreen; OpenLP .osz and .osj imports with a song not in the library and custom slides reported, an old .osd refused; a .txt list and a Planning Center CSV with headers, lengths, notes and missing songs reported).
## 2026-12-03: scripture emphasis and verse-by-verse auto-advance

Asked for: emphasising a word or phrase of a passage while it shows (or in the Scripture window before showing it), kept with the plan item; and auto-advance for readings of several slides, with a pace, Pause/Resume, stopping at the last slide or when the operator takes over.

- **Emphasis as spans, never markup.** A slide's emphasis is a list of spans over its plain text (`lumen/core/show/emphasis.h`: `{"start", "length", "bold", "underline", "colour": "#RRGGBB"}`, normalised: in order, not overlapping). The words are only ever turned into Qt styled text by `emphasisMarkup`, which escapes them (`&`, `<`, `>`, `"`, runs of spaces, line breaks as `<br>`) and writes only `<b>`, `<u>` and `<font color="#rrggbb">` from validated colours; text that looks like markup stays literal. Slides with no emphasis are drawn as plain text exactly as before.
- **Highlight = coloured words.** "Highlight colour" colours the words (five swatches: yellow, gold, orange, light blue, light green) rather than painting a box behind them: a background highlight needs Qt rich text, which does not take `fontSizeMode: Text.Fit` and `lineHeight` the way plain and styled text do, so the fitted size could overflow. Bold and underline are toggles (off if the whole selection already has it); a colour chosen again on the same words takes it off; **Clear emphasis** clears the selection, or the whole slide when nothing is selected. With no selection, Bold/Underline/colour apply to the word the cursor is in.
- **Protocol version 19** (18 was taken by the new transition kinds): text content carries `"emphasis"`, and the stage state `"nowEmphasis"` (the same spans over `"now"`). The renderer (`SlideContent`, the stage display's NOW) builds the styled text itself through `SlideLayout.emphasised`; the shadow copy uses bold/underline only, no colours. The operator's Preview and Live frames and the Scripture window's preview draw it the same way.
- **Kept**: on the item (`SlideView::emphasis`); for a passage added to the plan, in its presentation's metadata as `"emphasis": {slide id: spans}` (written by **Add to plan** and by every change while the plan item shows, so re-showing and reopening the plan keep it). The Scripture window also remembers emphasis by the slide's words for the session, so a passage looked up and shown again keeps it. Side by side (two translations) slides are laid out by position and take no emphasis (the window says so).
- **Where emphasis goes**: the slide on air while a scripture item (kind BIBLE, from the window or the plan) is on the screen, else the window preview's first slide. The Scripture window's new EMPHASIS section shows those words in a selectable box with Bold, Underline, the swatches and Clear emphasis. A change on air re-sends that slide (with the slide layer's usual transition), so the output and stage display show it at once.
- **Auto-advance** (`OperatorController::startReading`, `pauseReading`, `resumeReading`, `stopReading`, `readingPace`, `readingProgress`): only for the scripture item on air with a slide after the live one. Pace is **By length** (default: the slide's words at 2.5 a second, rounded, 5 to 60 s; `readingSecondsFor`) or 5 to 60 s a slide in steps of 5, remembered (`scripture/readingPace`). It shows the last slide and stops there. It stops when the operator takes over: any slide sent live other than by auto-advance (Next, Previous, a click, another item, the window's Show now or Verse ▶), Black, Clear Slide or Clear All. Emphasis changes do not stop it. Pause keeps the time already spent on the slide. The window shows a progress bar and "Slide 2 of 5: next in 6 s" to the operator only; nothing is drawn on the output. This is separate from the existing looping auto-advance for songs and decks (`setShownAutoAdvance`), which still excludes scripture.
- Tests: new `tst_scripture_extras` (spans, escaping, scene round trip, live and stage emphasis, kept on re-show and with the plan item after the plan is read again, the renderer's body text, pace, stops at the last slide, Pause/Resume, stops on Next, Black, Clear Slide and another item, the window's controls, and that they stay inside the window at 640x420 and 900x660). `tests/data/ui-colour-allowlist.txt` lists the five emphasis swatches.
## 2026-12-03: feature audit

A check of every feature in the user guide as an operator uses it, in the real operator window (and a real `lumen-render` where the output matters). Found and fixed:
- **The plan bar at 1024 wide:** once the plan was changed, Undo appeared and pushed Plan ▾ past the plan panel, over the slides. Short of room, Undo shows just ↶, + Add just +, the PLAN label steps back, and the buttons may narrow; their accessible names keep the words.
- **Timers popover in French, Spanish, Portuguese:** the four kinds in one row made the column wider than the popover (close button, explanation and timers cut at the right). The kinds wrap; the column is the popover's width.
- **Message popover in Spanish:** Show was pushed past the popover's side; Colours & size… may narrow.
- **The translation chosen last** is chosen again at the next start (settings `scripture/translation`). The most used came first among the buttons, but WEB was chosen after every restart.
- Spanish: *el* monitor de escenario.

New `tst_feature_audit`: the set-up survives a restart (plan, a song's key, a video's fit and play-once, props with size/side/place/see-through, a corner countdown to a date, timers, a new theme, the message look); every popover, menu, window region, Props Edit panel and + New prop form, the theme editor, the song words window and the scripture window fit at 1024x697 in English, French, Spanish and Portuguese; Space is Next again after typing in a popover or closing a window; a service on a real output (keyboard, lower third, message, F3–F7). `tst_scripture_bundled::chosenTranslationKeptForNextStart`.

## 2026-12-06: remembered settings, safety keys in the theme editor

- **Safety keys in the theme editor:** F1–F7 (Clear, Logo, Black) were turned off while the theme editor was open; they are emergency keys, so now nothing turns them off. Ctrl+B (scripture) normally goes through the show's key handling, which the theme editor sits outside of, so a window shortcut stands in while it is open. Typing in the editor's fields still never reaches the show's single-letter keys or Space (the editor is not inside the show's key scope). Test: `tst_feature_audit::safetyKeysInTheThemeEditor`.
- **Scripture window choices kept for the next start**, like `scripture/translation`: `scripture/versesPerSlide`, `scripture/referencePosition`, `scripture/secondTranslation` (side by side, by translation id; empty is off; a Bible no longer there means off) and `scripture/showCopyright`. Test: `tst_scripture_bundled::windowChoicesKeptForNextStart` (its `init` now clears all five keys).
- **Panel sizes kept**: the shares the plan, Preview/Live and library borders were dragged to are saved by `Appearance::setPanelShare` in `ui/panels/<name>` (only when an Appearance is given, so tests without one keep the defaults). A saved share is clamped to the border's drag range, and the pixel sizes are clamped so the slides keep at least 400 px across and the panels above the library at least 460 px down (this applies while dragging too): a share saved on a big window never cuts content on a small one. Tests: `tst_window_sizes::draggedPanelSizesKept`, `savedPanelSizesFitSmallWindows` (the biggest and out-of-range shares at 1024x697, 1280x650, 1024x640).
- **Translations:** `update_translations` found 93 new strings (Undo, plan templates, run sheet, OpenLP and list import, scripture emphasis and auto-advance); all are translated in French, Spanish and Portuguese. Yorùbá, Igbo, Hausa and Swahili are left untranslated for now.

## 2026-12-07: move and resize props (for 0.3.1)

Asked for: operators can move and resize props freely.

- **Kept in the prop's JSON data** (no schema change): `layout` {`x`, `y`, `w`} as shares of the output (the box's top-left and its width; its height follows what is in it), `scale` (0.5 to 2, not stored at 1) and `stayPut` (true or absent). No layout keeps the preset place (side, corner, place) exactly as before. `PropsController::setLayout` clamps x and y to 0..1 and w to 0.01..1; `setScale(percent)` clamps to 50..200 and grows a custom width with the size; `clearLayout`, `setStayPut`, `rowOf`, `arrangeParts` (the props up, else the first of each kind) and the `arranging` property are new. Choosing a preset (side, corner, place, or S/M/L) clears the custom layout; S/M/L also clears the size.
- **Renderer** (`SlideContent`): a part with a layout is placed at those shares on every output (and in the operator's frames), whatever the resolution, kept on the screen. Words-avoidance still applies (85% towards its top-left, then it steps aside) unless it stays put. The centre text and lower third are paired on one row only when both are in preset places; a custom one does not move the bottom row's line for corner props. The full-screen card does not use any of this. **Protocol version 20**: a v19 renderer would draw a custom-placed prop at its preset place.
- **Move & resize** (Props popover, beside Full screen): the popover closes and the Preview frame shows the live slide with the props over it (`PropsArranger.qml`, never stepping aside there). Drag a prop to move it; its corner handle (22 px, for touchpads) resizes width and size together. Edges and middles snap within 8 px to the middle lines, the screen's edges and the 5% safe margin (drawn faintly), with a guide line while snapped. Done saves (the live output changes at once), Reset puts the chosen prop back in its preset place, Cancel or Escape changes nothing.
- **Edit panel**: a Size % slider (50 to 200, steps of 10), Stay put, and Preset place when it has a custom one.
- Tests: `tst_props` (`customLayoutIsKeptClampedAndClearedByPresets`, `moveAndResizeInThePreview`: enter, drag, live scene, snap guide, resize, Escape, Reset, slider, Stay put; `rendererDrawsCustomPlace` at 1920x1080 and 1280x720: pixels where placed, stepping aside unless it stays put, no pair with a custom one, 150% bigger); `tst_window_sizes` checks Move & resize in the popover header, the Edit panel's new rows and the Preview's Reset/Cancel/Done at every window size.

## 2026-12-09: timers that were wrong in church (for 0.3.2)

Reported: some timers were wrong during a service on Windows.

- **Countdown to a time of day** (`TimerController::nextTimeOfDay`, new): a time up to 3 hours past is the service that has started and shows 0:00, instead of the next day's (about 24 hours). This replaces the earlier rule "a time already past counts to the next one"; `tst_timers::preServiceCountdown` was changed to match (an hour ago shows 0:00, four hours ago counts to the next one); `tst_timers::countdownSlide` now expects `nextTimeOfDay` (it failed between 10:00 and 13:00). Yesterday's time counts too, so 23:59 seen at 00:10 shows 0:00. The afternoon guess stays ("3:30" at 3:09 pm is 3:30 pm). Uses the controller's clock (`setClock`) instead of the system time, so tests can set the day.
- **Roll-over**: `TimerController::rollOver` (every 250 ms tick) sends banners and countdown slides again and emits `statesChanged` (the stage and corner props follow) when a time-of-day target moves on, so the output, Preview and stage never count to different moments.
- **Output clock**: `SceneModel` reads the system time on every frame and re-anchors when it differs by more than 250 ms (after sleep or a time correction it used to keep the time read at start). `setWallClock` (tests) still fixes it; `setSystemClock` (tests) stands in for the system time.
- **Stage clock** uses the PC's short time format (12-hour where used) instead of a fixed "hh:mm"; `tst_stage` compares with `QLocale().toString(QTime, ShortFormat)`.
- Tests: `tst_timers::timeOfDayTargets` (before, late start, within and after 3 hours, afternoon guess, both sides of midnight, evening), `timeOfDayRollsOver`, `outputClockFollowsSystemTime`.
- **Run sheet past midnight**: a start time on the next day ends in " +1" (`sheetOf`); an item with no length still makes later times "–" (unknown, as before).
- **Length hint**: the plan's length input shows what the typed text means ("1:30" is "1 min 30 s"; `OperatorController::lengthHint`, `lengthHint` in planprint). Media lengths from an hour show "1:15:00" (`clockLengthText`). Tests in `tst_plan_extras::runSheet…`.

## 2026-12-09: any colour (for 0.3.2)

Asked for: more text colours (the Edit panel had 8, the theme editor 4).

- **ColourPicker.qml** (new popup, in the window's overlay so clipped panels never cut it): 24 ready colours for projection, a shade square and hue strip, a #RRGGBB box, the last 8 colours used and up to 12 saved colours (QSettings `colours/recent`, `colours/saved`, JSON lists; right-click removes a saved one). Gives "#RRGGBB".
- **ColourSwatches** ends with a More colours dot (`<name>-more`) that opens it, made on first use; a chosen colour that is not a dot shows as a ringed dot (`<name>-custom`). So every place that used the dots gets it: Edit panel text and shapes, props, messages, scripture emphasis.
- **Theme editor**: text, footer and background colours use ColourSwatches (dot names unchanged: `themeFooterColour-…`, `themeBackground-…`), and an Outline colour row shows when the outline is on.
- The picker's colours are in `tests/data/ui-colour-allowlist.txt` (colours to pick, not UI colours). Test: `tst_themes::moreColoursInTheEditor`.

## 2026-12-14: projector control (PJLink) and alert queue (for 0.3.3)

- **PJLink, class 1, TCP 4352** (`app/operator/pjlink.*`, `projectorcontroller.*`). `PjLinkSession` is one asynchronous connection (QTcpSocket): greeting `PJLINK 0` (open) or `PJLINK 1 <random>` (password: MD5 of random + password goes in front of the first command only), then each command and its reply one at a time; every step waits at most 5 s (`Unreachable` if it never connected, `Timeout` if it went quiet, `WrongPassword` for `PJLINK ERRA` or a password asked for and not given). It is written afresh in C++; how the exchange goes was studied from **OpenLP's PJLink client** (GPL, compatible; no code copied) and credited in `pjlink.h`. A LAN feature, so within the fixed network uses.
- **ProjectorController**: projectors (name, address or `address:port`, optional password) kept in the settings (`projectors/list`; the password is stored as typed, in the PC's own settings file, like the other local settings). Commands: power `POWR 1/0`, query `POWR ?` (off, on, cooling, warming), inputs `INST ?` (11 12 31... named RGB, Video, Digital, Storage, Network) and `INPT nn`, AV mute `AVMT 31/30` (shown as Blank). One session per projector at a time (others queue behind it); status "unreachable" or "wrong password" when a session fails. The Projectors popover polls every 10 s while it is open.
- **UI**: Plan menu, Projectors… opens `ProjectorsPopover` (status dot and word, Power on/off, Input list, Blank, remove, Add projector form, the two options). Not in the toolbar, which is full at small window sizes.
- **Options, both off by default**: "Turn projectors on when Lumen starts" (`projectors/onAtStart`, sent after start-up) and "off when Lumen closes" (`projectors/offAtClose`, sent from `aboutToQuit`, waiting at most 1.5 s in a nested event loop, the one place the UI waits, because the program is closing).
- **Alert queue** (an idea from OpenLP) in `OperatorController`: `addAlert`, `removeAlert(i)`, `clearAlerts`, `alertQueue`. The first alert shows at once on the **Messages layer** (so over the slide, props and any video; large white text on red, never scrolling, flagged `style.alert`), for `alerts/seconds` (default 8) with a 1 s gap, `alerts/repeat` times (default 2), then leaves the queue and the next starts. Removing the one on screen takes it down and starts the next; a message the operator shows by hand is replaced by the next showing and is not taken down by an alert leaving. Hide in the Message popover sends the alert on screen away. The Message popover has an ALERT QUEUE section (add from the text box, repeat 1/2/3/5, show for 5/8/12/20 s, the list with remove, Clear queue). The existing message look, recent list and tests are unchanged.
- Tests: `tst_pjlink` (a fake PJLink server on localhost: spec digest example, open and password logins, wrong or missing password, power on/off/query, input list and select (refused while off), mute, unreachable and silent projector timeouts, start/close options, the popover listing status, and the alert queue: order, repeat count, over video, removal, popover).
- Not verified on a real projector (some models answer `ERR3` for input and mute while warming up, which is ignored).

## 2026-12-14: keep words readable (for 0.3.2)

Seen in church: words over a bright video were hard to read; EasyWorship, with the same loop, drew them with a thick black outline and a shadow.

- **TextStyle `readable`**: "help" (default, not stored), "off", "auto". Theme editor: Keep readable (Off, Help, Choose for me).
- **Measured only over pictures and video** (a plain colour is left as chosen): a picture from its file, read at 64x36 once (`SceneModel::pictureStats`, cached), so the look is set as it goes up and never changes after; a video from a 32x18 grab of its layer twice a second (`backdropStats`). Mean WCAG luminance and its spread (busy) inside the words' safe area.
- **SlideContent**: below 4.5:1 contrast (or busy over 0.18) the words get a halo, eight copies offset in a ring (3 px at 1080p, dark round light words), and the shadow; it goes only above 5.5:1 and busy under 0.12 (no flicker). A soft band (45%) is added only on busy backgrounds (over 0.22). Over video the band fades in and out over half a second. "auto" also picks white or near-black words (fading over video).
- **Theme outline** Thin and Thick now draw that halo (2 and 4 px at 1080p) instead of Qt's 1 px outline only, so they show as thick outlines.
- Not yet: composed slides (two-language columns) use their own renderer and are not measured.
- Test: `tst_output_clarity::readableText` (white, black, busy pictures, a plain colour, Off, Choose for me; also at 150% and 200% scaling).

## 2026-12-14: fonts on this PC and Windows paths (for 0.3.2)

- **Font list:** `ThemeController::fonts()` is Noto Sans and Noto Serif first, then `QFontDatabase::families()` (no names starting with '.', no symbol-only fonts, no case-insensitive duplicates, sorted). `fontList` gives `{name, group}` rows ("bundled", "On this PC"). The editor's Font field is a search box over a scrolling list (120 px, so it fits small windows; the form already scrolls).
- **Output process:** it is on the same PC, so `QFontDatabase` there sees the same families. `SlideContent` checks `Qt.fontFamilies()` and uses Noto Sans when the theme's font is not installed; the fit measurement (`styleFont`) does the same, so measuring and drawing agree.
- **Missing font:** the editor shows "‹Font› is not installed on this PC: Noto Sans is used instead" (`Theme.warnText`); the theme keeps its font name, so it works again on a PC that has it.
- **Paths:** no `toLatin1`/`toLocal8Bit`/`toStdString` on paths, no string-built URLs and no direct FFmpeg calls were found (video goes through Qt Multimedia, which handles UTF-8 and Windows paths); media URLs all use `QUrl::fromLocalFile`. `tst_fonts_paths` imports a song, a picture and a video from "Música Ñandú/詩篇 23" (native separators), checks thumbnails and length, draws the picture and plays the video on the output.

## 2026-12-14: projector recovery and keep awake (for 0.3.2)

Asked for: an output must survive its screen being unplugged, and the PC must not sleep while an output shows.

- **Before**: unplugging the projector let Qt move the fullscreen output window to the primary (operator) screen, covering the operator UI, and it never went back when the projector returned. Only an operator "screen" command moved it.
- **Now** (`OutputWindow`, render process): a fullscreen output remembers its screen as a `ScreenKey` (name, serial, model, geometry; `screenchoice.*`). On `screenRemoved` of that screen the window hides at once (no window is made; a windowed output is the operator's and is left alone), keep awake is released and status reports `"screen": ""`, `"screenLost": true`. On `screenAdded` or any screen's `geometryChanged` a 400 ms debounce runs `recover()`: the matching screen gets the output fullscreen again (fitted to its current geometry). So it returns in under a second; a resolution change on the same screen re-fits it.
- **Matching** (`matchScreen`): same serial and model (a monitor on another port still matches); else same name when either side has no serial; else same place when neither has a serial. A different monitor on the same port does not take the output.
- **Operator**: `ScreenSetup::setLostScreens` (from the once-a-second status) makes the existing placement-warning line in the Screens popover read "Projector disconnected - will return when plugged in" (stage: "Stage display ...").
- **Keep awake** (extends `render/keepawake.*`, which was Windows only): macOS `IOPMAssertionCreateWithName` (`NoDisplaySleep` and `PreventUserIdleSystemSleep`, IOKit and CoreFoundation linked); Linux `org.freedesktop.ScreenSaver` Inhibit/UnInhibit over QtDBus, an optional package (`LUMEN_HAVE_DBUS`, compiled out when missing; a missing service is ignored). `KeepAwake::isInhibiting()` says whether any is on. A lost screen counts as "not showing".
- Tests: `tst_projector` (new; virtual screens plugged in and out with a fake `QPlatformScreen` through `QWindowSystemInterface`, Qt6::GuiPrivate): key matching, unplug hides and never goes fullscreen on the laptop, plug back returns fullscreen, geometry change re-fits, another monitor on the port is ignored, same serial on another port returns, a window is left alone; `tst_render_scene::keepsTheScreensOnWhileFullscreen` checks `isInhibiting`.
- Not verified on real hardware: macOS assertions, Windows, the real DBus inhibit, and how each OS reports a sleeping projector (some keep the screen listed, so nothing is removed).

## 2026-12-14: Copy diagnostics and log file (for 0.3.2)

- **Rolling log.** `core/logfile` (`LogFile`, `installLogFile`, `tailOfLog`): both `lumen` and `lumen-render` install a Qt message handler at start that keeps printing to stderr (via `qFormatLogMessage`) and appends `date time [level] category: message` to `<GenericData>/Lumen/Lumen Presenter/logs/lumen.log` or `lumen-render.log` (the operator's app-local data folder for both; the renderer's own application name would otherwise put its log elsewhere). Rotated at 1 MB, 5 files kept (`.1` to `.4`). A mutex guards the file, a message sent while logging is not logged again, and a folder that cannot be written means nothing is logged, no crash. The renderer logs its graphics API, platform and screens at start.
- **Copy diagnostics.** `app/operator/diagnostics` (`Diagnostics::report()`, `save()`): Lumen and Qt versions, OS/kernel/CPU, the operator window's graphics API (`QQuickWindow::graphicsApi`; the renderer's is taken from its log line; no GPU adapter name is queried, the RHI is not reachable without a window), screens, UI language, output settings and screen assignments, recent warnings from both logs, and the last 500 lines of each log. The home folder is written `~`. There is no existing output-error list, so the warnings come from the logs. `save()` writes `lumen-diagnostics-<date>.txt` to the Desktop (else Documents, else home), puts the path on the clipboard and shows it in the UI (no file dialog).
- **Where the button is.** Lumen has no Settings panel; the button ("Copy diagnostics") is at the bottom of the Updates popover (Plan menu > Check for updates), with the saved path under it. A real Settings panel can take it later.
- Tests: new `tst_diagnostics` (sections, no home path, 500-line tail, saved file and clipboard, unwritable target, rotation to 5 files, unwritable log folder, and the button through `OperatorHarness`). No earlier test changed; `OperatorHarness` gains `diagnosticsOptions`.

## 2026-12-14: upgrade backup, QR code, stage props, plan lengths (for 0.3.2 / 0.3.3)

- **Upgrade backup.** `Database::open` copies a file library whose schema is older than the latest (and not new, version 0) to `backups/before-upgrade-<oldschema>-<date>.sqlite` beside it (after a WAL checkpoint; `-wal` and `-shm` are copied if present; `-2`, `-3` added if the name exists) BEFORE migrating; a failed copy fails the open, so no migration runs without a copy. `Database::upgradeBackup()` gives the path. `main.cpp` passes it to `Main.qml` (`upgradeBackup`), which shows a dismissible notice (`upgradeNotice`) for that run only. Tests: `tst_database::upgradeKeepsACopyFirst` (a schema-7 fixture made by undoing migration 8), `tst_diagnostics::upgradeNoticeShowsOnceWithThePath`. `OperatorHarness` gains `upgradeBackup`. The backups folder is the library's own `backups` folder (also used by scheduled backups; the files do not clash).
- **QR code.** `core/qrcode` (`QrCode::encode`): byte mode, level M, versions 1-10 (213 bytes), all eight masks scored. `RemoteServer::qrCode(address)` returns a PNG data URL; the Remote popover shows the first address's code (`remoteQr`). The picture has its own white margin (no colour literal in QML). Tests: `tst_qrcode` (Reed-Solomon against the tutorial's worked HELLO WORLD 1-M vector; an independent reader in the test checks both format copies' BCH and mask, version bits, per-block error correction and the payload for lengths from 1 to 213, i.e. every version 1-10; finder, timing and dark module). Not scanned with a real phone camera here: no external decoder is available on this machine.
- **Props on the stage.** `OperatorController::stageState` adds `propCountdown` (heading, timer spec, corner) and `propBug` (image, corner) from the output's Props layer; `StageController` drops them unless `showProps` (default on: countdown) or `showBugs` (default off). The countdown's timer is the same wall-clock spec the output uses, counted by `scene.timerText` on the stage's clock, so both read the same. `Stage.qml` draws them in their corner, below the time row and above a message. The switches are in the Stage popover (`stageShowProps`, `stageShowBugs`); not saved between runs. Tests: `tst_stage::propsOnTheStage`, `stageDrawsTheCountdownProp`.
- **Lengths in the plan.** Plan rows carry `length` (`lengthText`), shown at the right of each item. `planTotal` ("Total 1:05:00 · ends at 11:35"; the end only with a start time) is at the foot of the list, `planOverrun` makes it `Theme.warnText` when start + total passes the end time. The start and end are per plan, kept in QSettings (`plans/<id>/start|end`; the plan table has no such field and no migration was added) and edited in Plan menu > Run sheet ("Service starts at", "Service must end by"); the run sheet export uses the same start. An end time earlier than the start counts as the next day. Tests: `tst_plan_extras` (total, end, overrun, invalid time kept out), `tst_window_sizes::everythingFits` (the foot and a length fit at every size, with the plan overrunning).
- **Windows notes.** README and `docs/releases/v0.3.2.md` explain SmartScreen (More info, Run anyway) and allowing Lumen through the firewall on private networks.

## 2026-12-14: flexible layout (for 0.3.2)

Asked for: an operator layout that can be changed, like EasyWorship.

- **Layout button** (top right of the slides panel, so the crowded toolbar is unchanged; three small panels icon) opens the Layout popover (`LayoutPopover.qml`): tick boxes for Service plan, Preview and Live, Library and Small live tile; the layouts Standard (today's), Live focus (big Live, narrow plan, short library) and Compact (library shorter, small live tile on, for 1366x768); the operator's saved layouts (each with a two-click Remove); a name box with "Save layout as…" (no file dialog); "Reset layout" (back to Standard, forgets the kept panels and shares). A tick shows the layout the panels match now.
- **Rules** (`Main.qml`, `setPanel`): the slides always stay. Hiding Preview and Live (it is one panel) brings the library back, and the small live tile (`MiniLivePanel.qml`, bottom right beside the library, a Live thumbnail with the same layers as the Live frame, silent, with Black/Logo shown) appears. Hiding the library brings Preview and Live back. The tile shows when the big panel is hidden or when turned on, and needs the library. So Live or Preview is always on screen. Hidden panels give their space to the slides. Borders stay draggable (their handles go with their panel).
- **Kept** in `Appearance` (QSettings): current panels in `ui/layout/{plan,preview,library,mini}`; dragged shares stay in `ui/panels/*`; saved layouts in `ui/layouts/<name>/{plan,preview,library,mini,planShare,previewShare,libraryShare}`. New `Appearance::layoutFlag/setLayoutFlag/savedLayouts/savedLayout/saveLayout/deleteLayout/resetLayout`. A saved file with Preview and library both off opens with Preview on. Without an Appearance nothing is kept.
- **Tests** (`tst_window_sizes`): `layoutsFit` (each preset, plan hidden, plan and Preview hidden, library hidden, tile on, and the popover itself, at 1024x697, 1280x650, 1366x697, 1536x793, 1280x720 and 1920x1009, in en/fr/es/pt: regions inside the window and apart, bars inside their panel, Live always shown), `hideAndShowEachPanel`, `savedLayoutRestoresAfterRestart` (save, switch, restart with the same settings, Reset, remove), `brokenLayoutKeepsLive`. Scale factors: Qt gives QML the window in device-independent pixels, so 125% and 150% on 1920x1080 are the logical 1536x864 and 1280x720 windows (already how `tst_window_sizes` covers them); no QT_SCALE_FACTOR needed there. The toolbar list in `everythingFits` gained `layoutButton`.
- **Gaps**: the Plan menu (Language, Appearance, Screens, Share, Remote, Updates) lives in the service plan, so it is out of reach while the plan is hidden (show it again from Layout). The small tile is not clickable. The new strings are translated in fr/es/pt.

## 2026-12-14: livestream lyrics (for 0.3.3)

The stream output can show songs and scripture as a lower third while the main output keeps the whole slide. It is a toggle in the Stream popover, "Lyrics as lower third", **off by default**, so the stream draws the Slide layer as before when it is off (the existing `tst_stream` tests are unchanged).

- **Where it is drawn**: only in the stream renderer (`render/StreamScene.qml`). When on, and the Slide layer holds plain text, the Slide layer is left out of the stream and a band is drawn instead: a full-width rectangle at the bottom or top with the band colour at the chosen opacity (see-through elsewhere, so the alpha, key and fill and NDI paths all work as they do). Composed slides (side by side) and other kinds still go out as normal. Props, Black and the other layers are unchanged. The audience output never receives these options, so it shows the full slide (`mainOutputKeepsTheWholeSlide`).
- **How it is told**: a new render command `lyrics` (stream outputs only; any other output answers with an error), sent live when a choice changes and again when the stream starts; no restart. The choices are `on`, `bandColour`, `bandOpacity` (0 to 1), `size` (1080p pixels, 24 to 96, default 44), `position` (`bottom` or `top`), `showFooter` (the reference or footer line under the words) and `style` (the theme's `TextStyle` JSON). Protocol version unchanged (an older renderer answers "Unknown command"). The settings are stored under `stream/*` (`lyricsLowerThird`, `lyricsTheme`, `bandColour`, `bandOpacity`, `textSize`, `position`, `showReference`).
- **Theme**: "Stream lower third" is a theme with the existing lower third target (`ThemeTarget::LowerThird`, no new target or migration): centred, smaller words with an outline. `ensureStreamTheme` makes it once if no lower third theme has that name; it is not a default. The Stream popover's Theme button cycles through the lower third themes, so a user's own lower third theme can be used too; the theme gives font, weight, colour, alignment, outline, line height and footer colour (its safe area is not used: the band sets its own place).
- **Splitting**: the band is two lines tall at the chosen size. `packIntoBand` (core, `textstyle.h`) groups whole lyric lines while they fit the band (`fitText`), and splits a line that does not fit alone with the existing `splitToFit`. The stream shows the parts one after another, 4 seconds each by the render clock from when the slide went up, and stays on the last, so a long verse is never cut off or outside the band. The band's height follows the size (two lines plus padding, plus a footer line when the reference is on).
- **Tests** (`tst_stream`): `lyricsAsLowerThird` (a lower third text element, the footer, transparent pixels above the band, top position, opacity 0), `lyricsPartsFollowOn`, `packIntoBandKeepsPartsInTheBand`, `lyricsOffIsTheOldPicture`, `mainOutputKeepsTheWholeSlide`, `lyricsSettings` (off by default, live, clamped).

## 2026-12-14: more song importers (for 0.3.3)

Asked for (0.3.3 #8): importers for more programs' song files, written in C++ from the file-format knowledge in the OpenLP project's importers (GPL-3, openlp/plugins/songs/lib/importers/); no OpenLP code was copied, and the credit is in the header of `core/src/songs/songformats.cpp` and the user guide. The OpenLP source could not be fetched from this machine (no network to GitLab), so the layouts were written from memory of those importers and checked only against our own sample files made from the documented layouts; real files from each program are still needed.

- **Done:** OpenSong (XML: title, `aka` as alternate title, authors split on `and`, `;`, `&`, `/`, copyright, ccli, key, tempo, `[V1]`/`[C]`/`[P]`/`[B]`/`[T]` tags, leading-space lyric lines, `.` chord and `;` comment lines skipped, `---` slide breaks, `<presentation>` order), SongSelect `.usr` (`[S A<ccli>]` header, `Words` with `/t` between sections and `/n` between lines, `Fields` names) and the SongSelect `.txt` export (title, section headers, authors, `CCLI Song #`, copyright), SongBeamer `.sng` (`#Title`, `#Author`, `#(c)`, `#CCLI`, `#VerseOrder`, `#LangCount`; `---` slides; a slide's first line may name its section; unnamed files become verses), ZionWorx CSV (header row by name or the positional layout id/title/author/copyright/notes/lyrics; verses are paragraphs), VideoPsalm JSON (`Songs`, `Verses`, 0-based `Sequence`), Words of Worship binary (`.wow-song`, `.wsg`; every read is bounds-checked).
- **Not done:** SongShow Plus (.sbsong), PowerSong 1.0, Lyrix, SongPro. Their binary or text layouts were not known well enough to write without the OpenLP source or sample files.
- **Where:** new `core/songformats.*` (`sniffSongFormat`, `parseSongFormat` and one function per format); `SongLibrary::parseFileAll` (files holding several songs: CSV, JSON) with `parseFile` taking the first; `importFiles` scans folders for `.usr .sng .wow-song .wsg` too (not `.csv` or `.json`, which may be anything); the import dialog's filters list each. Detection is by extension and by content (a `.txt` with a `CCLI Song #` line; `[S A..]`; `#Title=`; the Words of Worship magic; OpenLyrics keeps its namespace and is left to its own reader). A `.txt` that sniffs as SongSelect but fails falls back to plain text.
- **`ParsedSong::alternateTitle`** is new; stored as `alternateTitle` in the song's metadata.
- Tests: new `tst_song_formats` with samples in `tests/data/import/<format>/` (made by `make_samples.py`, public-domain hymns): per format title, authors, copyright, CCLI, section labels and order; CSV quoting; Windows-1252, UTF-8 BOM and UTF-16 encodings; malformed and empty input of every format gives an error, every truncation of the Words of Worship file never crashes; the whole import path through `SongLibrary::importFiles`.

## 2026-12-14: announcement loop and presenter notes (for 0.3.3)

- **Loop = the existing Auto time, extended** (no second mechanism). A presentation with several slides (text, pictures, videos) loops when its Auto time (`autoAdvance` in the presentation metadata) is set and it goes live, or when "Start loop" is pressed (SlideGridPanel, next to the Auto buttons; sets 8 s if the item had none). Metadata only, no schema change: `autoAdvance`, new `loopStopAt` ("HH:mm" or "HH:mm:ss"; empty: never) and `loopEnd` ("last" keeps the slide, "clear" clears the Slide and Media layers; props such as the corner countdown stay). Both are on `ItemView`.
- **Controller** (`OperatorController`): `loopRunning`, `loopStatus` ("Looping · next in 5 s", "Looping · video playing", plus " · stops at 12:30"; a one-second tick emits `loopChanged`), `startLoop`, `stopLoop`, `shownLoopStopAt/End`, `setShownLoopStopAt/End`. `restartAdvance` now owns the loop state. A video slide in a loop plays once (not looped, whatever its own setting) and the loop moves on when the output's status says it reached its end (`videoEnded`, within 300 ms of the end or trim-out; a pause part-way holds it). A stop time already past today is ignored.
- **Stops** on: going live with another item (its own `restartAdvance`), Clear Slide, Clear All, cues taking the screen, the Stop buttons (Live panel "liveLoopStop", grid "loopToggle"), the stop time. A theme change or any reload of the views does not touch it.
- **Interface change**: `canAutoAdvance` no longer excludes an item whose first slide is a video (a multi-slide item may now start with one); `tst_operator_window::autoAdvanceLoops` is unchanged and passes.
- **Notes**: `Slide.notes` (already a column and carried through the editor's save) is now read into `SlideView::notes` and edited in the Edit panel ("NOTES (PRIVATE)": This slide; This item in the plan, saved when the box is left through `setSelectedItemNotes`, the existing plan-item notes). No migration. A song's notes follow their slides when the lyrics are edited without changing the slide count, otherwise they are dropped (slides are rebuilt from the words).
- **Where notes show**: `stageState` adds `notes` (the slide's notes) drawn by `Stage.qml` as NOTES / `stageNotes` in the right column, in every layout but Clock; the plan item's notes stay in `detail` (the stage header, default layout; an existing test depends on it). The operator's Live panel shows `liveNotes` (slide notes, then the item's: "liveNotes"). They are never in `Scene` / `toJson(scene)`, so the main output and the stream cannot receive them.
- Tests: new `tst_loop_notes` (default 8 s and advance on time, video waits for its end and pause, stop time with keep / clear and the countdown prop staying, stopping on another item or Clear, surviving a theme save, settings persisting, notes edited, kept, on the stage window and the Live panel, absent from the scene JSON, notes on songs and scripture).
- Not verified: a loop of real videos on the render process (the end is driven by the status the renderer already sends; tested with fed status).

## 2026-12-18: live camera input on the Media layer (for 0.4)

Asked for: a camera or capture card picked in the Media panel and shown Live on the media layer, behind a setting that is off by default.

- **Already there**: Camera ▾ (0.2.3) puts a camera or network camera on the **Background** layer (`camera:<name>` video content, drawn by `SlideContent.qml`'s `QCamera` + `CaptureSession` + `VideoOutput` in the render process; an unplugged camera shows black). That stays as it was, ungated: existing tests and users depend on it. No new render command or scene field was needed.
- **New**: setting `advanced/liveCameraInput` (default off), `OperatorController::liveCameraInput`, toggled by "Live camera input: on/off" in the Camera chooser. Only when on, the chooser offers "Show <camera> live" (`showCameraLive`) which puts the same `camera:<name>` content on the **Media** layer (over the background, under the words); "Stop live camera" (`stopCameraLive`) clears it, and turning the setting off stops it. Off: `showCameraLive` refuses and the live buttons are hidden.
- **No camera**: `showCameraLive` refuses a name not in `QMediaDevices::videoInputs()` and sets `liveCameraMessage` ("X is not connected..."); the chooser's existing "No camera found" text shows. Never another camera, never a crash.
- **Scene**: the Media layer content round-trips through scene JSON like any video (`tst_camera::commandRoundTripsThroughSceneJson`). Protocol unchanged.
- Tests: `tst_camera` (off by default and the UI hidden, no camera gives a message, JSON round trip). Not verified with a real camera on the Media layer here.
- Translations: fr, es, pt for the new strings.
## 2026-12-18: custom stage layouts and screen sets (for 0.4)

- **Stage layouts are placements of elements.** The six elements are `now`, `next`, `clock`, `timer`, `notes` and `message`; a layout is a list of the ones that show, each with a box in per cent of the screen (`x`, `y`, `w`, `h`, kept on the screen, at least 5). The four old layouts (Default, Lyrics, Clock, Chords) are unchanged and still drawn by the renderer's own column layout (`tst_stage` is unchanged). Three new built-in placements (Speaker, Band, Notes) and the operator's own layouts use the new path: the stage state says `"layout": "custom"` with `"elements"`, and `render/Stage.qml` draws only those, each at its box inside the overscan margin (text fits its box; the timer and message draw nothing when there is none). The protocol is additive (an older stage renderer would ignore `elements`); version unchanged.
- **Where it lives**: `StageController` (layout rows gain a `custom` flag; `startDraft`, `setDraftShown`, `setDraftPlace`, `saveDraft(name)`, `deleteLayout`, `layoutKey`). Saved in QSettings by the app, like the other stage settings: `stage/customLayouts` (JSON `[{name, elements}]`) and `stage/layoutKey` (the selection by name: `default`, `speaker`, `custom:Pastor`; the old `stage/layout` index is still written and read when there is no key). Garbage in the settings is dropped. Saving under a name already used replaces it. "Per stage output": there is one stage output, so the choice is the stage's.
- **Placement UI** is the Stage popover's "Make your own layout…": an On/Off button per element and left/top/width/height in steps of 5 per cent (no dragging; the same steppers as the overscan margin). A finished feature, so no off-by-default setting.
- **Screen sets** (`ScreenSetup`): `saveSet(name)`, `recallSet(name)`, `deleteSet(name)`, `setNames`, `setMessage`; stored under `screens/sets` as `{name: {main: {key, name}, stage: {key, name}}}` using the same screen keys as the roles. Recall moves the outputs and also saves the roles for this set of screens. **Missing screens**: an output whose screen is not connected is left where it was (so the audience screen is never blanked by a half-matching set) and `setMessage` names the missing screen; an output the set did not have is turned off. The operator's own screen is never given an output. The **stream** has no screen role in Lumen (it is NDI or a file), so a set holds the main and stage only. The UI is a "SCREEN SETS" row in the Screens popover (Plan, Screens…).
- Tests: `tst_stage_layouts` (presets round trip and stay on screen, custom layout save, load after a restart, delete, bad settings, the stage window draws only the chosen elements, screen set save and recall on three virtual screens with one screen missing). French, Spanish and Portuguese strings added.
## 0.4: free-form slides (undo, snap, front and back)

The slide editor of batch 16 already stored free-form slides: each slide's text boxes, shapes, pictures, videos, clocks and timers are stored as styled elements and sent to the render process as a JSON element list (`ComposedSlide.qml`), while older slides (no styled elements) keep their theme look. So no new storage format was added; a second JSON copy on the slide would only be able to disagree with the elements. What 0.4 adds, in `EditorController`:

- Undo and redo of draft changes to slides (buttons in the style panel; the history ends at Save, Cancel or opening another item). A drag, a resize or a run of typing in one box is one step; the editor calls `endGesture()` on mouse release. Lyrics of songs are not covered.
- Snapping: while moving, a box's left, centre and right edges (and top, middle, bottom) are pulled to the slide's edges and centre lines within 12 px (1080p), and the guide lines are drawn; resizing pulls the right and bottom edges. Holding Alt moves freely.
- "To front" and "To back" beside Forward and Back.

It is finished, so there is no off-by-default setting; the editor stays under `editor/enabled` (on). Tests: `tests/tst_slide_editor.cpp`.
## 2026-12-18: advanced switch, first-start Extras, bilingual second line, video preview (for 0.4)

- **Show advanced options.** `app/operator/extrassettings.*` (`ExtrasSettings`) and a new Plan menu page, Settings... (`planSettings`). One switch, "Show advanced options" (`ui/showAdvanced`, off by default). Off, Settings is short (moving video, the switch). On, it lists the experimental settings in one place, each off by default: timecode cues, NDI output, unfinished translations (`experimental/timecodeCues`, `experimental/ndi`, `experimental/draftLanguages`; same keys as before, so nothing already set is lost). They are read by `main.cpp` while it builds the window, so a change applies at the next start (the page says so). Turning the switch off hides the list but keeps the choices.
- **First-start Extras page.** `ExtrasPage.qml`, a centred card over a dimmed window (as the Screens setup), shown once: More Bible translations, Sample songs and themes, Stage display, Skip / Continue. Gated three ways so it never shows by accident: `ExtrasSettings::setFirstStartAllowed` is only called true by `main.cpp` when not in `--check-install`, not with `--quit-after`, the library is a file, and `songs/freeCollection` is still 0 (a library that has run any version with the free songs is not new; existing users never see it); and `firstStart/done` is set on both Skip and Continue. The test harness never allows it, so no earlier test sees it. What each tick does: Bibles opens the Scripture window (all freely redistributable Bibles are already built in; the window is where a Bible file is added); Samples adds the new `addSampleThemes` (Large print, Serif song, Two languages; by name, once, none a default) and runs the free songs import now (idempotent; it also runs by itself a moment after start); Stage turns the stage display on (same as the Stage popover).
- **Bilingual second line.** `TextStyle::secondUppercase` and `secondLineHeight` (0: same as the words), written to JSON only when not the default and read back with a range check (0.8 to 2.5). `twoLanguageLayout` measures the second line with them and writes `uppercase` / `lineHeight` into the second element's style (reflow keeps them because the theme's style is remembered in the layout). `ComposedSlide.qml` (which `SlideContent.qml` uses for composed slides, where two-language songs are drawn) applies `uppercase` through `font.capitalization`; line spacing was already applied. Theme editor (song themes only): "Second language" ALL CAPS toggle and "Second language spacing" stepper.
- **Preview video.** The Live frame already had a moving-or-still switch (`view/liveVideoPreview`, default moving, the "Video here" button). Plan > Settings now has the same switch as "Moving video in Preview and Live" (it sets the same property, so the two stay in step). Not changed: the Preview frame and the small live tile never played video (posters only), so there is nothing to save there.
- Tests: new `tst_extras_settings` (offscreen): advanced list hidden, shown, kept, ignored unknown keys, the Settings page; Extras page once only, Skip, Continue with a tick, gate off by default; sample themes once; second-line JSON only when non-default, layout, reflow, real ComposedSlide drawing the second line in capitals; theme editor; video setting through the page. Translations (fr, es, pt) added for the new strings; ha, ig, sw, yo fall back to English.
## 2026-12-18: audio player with playlists (for 0.4)

Asked for (0.4): an audio player for background music before the service and walk-in, apart from the slides, with playlists in the library.

- **Setting, off by default**: `audio/enabled` (QSettings). Off, the strip is not built (a `Loader` in `Main.qml`), nothing touches a sound device (the `QMediaPlayer` is created on the first Play, not at start) and the player holds no state in the show. There is no toolbar toggle yet: set `audio/enabled` to true (or `AudioPlayer.enabled`); the strip's ✕ turns it off again. A toggle in a settings page is the next step.
- **Independent of slides**: `AudioPlayer` (`app/operator/audioplayer.*`) has no link to the show controller, so changing slides, Clear, Black and loops never reach it.
- **Storage**: migration `0009_audio_playlists.sql` adds `audio_playlists` and `audio_tracks` (cascade on delete; a track keeps the file path and a title, the files are not copied). `AudioPlaylists` (`core/data/audioplaylists.*`) does create, rename, remove, list, get, add, remove and move; positions are always 0..n-1. It is a small class on the connection rather than a `Repository<T>` entity, like the song usage log and plan templates. A file that has gone missing is skipped with a message when played.
- **Play order** (`PlayOrder`): in sequence or shuffled (every track once before any repeats; repeat all reshuffles and never repeats the track just played at the join), repeat off, all or one. Repeat one only applies when a track ends by itself; the Next button still moves on. Previous at the first track plays it again (the last when repeating all).
- **Fade** (`Fade`): the volume falls in a straight line from the set volume to nothing over `audio/fadeSeconds` (default 3, 0 to 30), then pauses and puts the volume back, so the next Play is at full volume. A 50 ms timer feeds elapsed time to `advanceFade`; tests feed it directly. Play, Pause, Next or a track change cancel a fade.
- **Output**: the strip's output button cycles through "System default" and `QMediaDevices::audioOutputs()` (remembered by device id in `audio/device`; the list is refreshed on each press). Volume uses Qt's logarithmic-to-linear conversion so the slider feels even.
- **Files**: only common audio extensions are added (mp3 wav flac ogg oga opus m4a aac wma aif aiff mka); others are skipped with a message.
- **UI**: `AudioStrip.qml`, a 44 px strip under the toolbar (Previous, Play/Pause, Next, Fade out, title, Shuffle, Repeat, volume, playlist, New, Add songs, output). Playlist and output buttons cycle on click; this is simple on purpose and there is no mockup for the strip yet (the existing mockups have no audio region; it uses the panel colours and button styles of the Toolbar).
- **Not verified**: real playback and device switching (no sound server on this machine or CI); drag-to-reorder tracks and a track list view are not in the UI yet (the data layer and `moveTrack` are done and tested).
- **Tests**: new `tst_audio_player` (offscreen, no sound device): migration, playlist and track CRUD with order and cascade, in-order, repeat and shuffle rules (20 and 50 seeds), fade timing, the player's fade then pause, next, previous and end, playlists kept across sessions, settings off by default and remembered. No existing test changed.
## 2026-12-18: Windows visual and performance checks on CI

- **Display scaling:** `tst_window_sizes` (`everythingFits`, `savedPanelSizesFitSmallWindows`) also runs as `tst_window_sizes_scale_1_25`, `_1_5` and `_2` with `QT_SCALE_FACTOR` set, so every bar, popover and the theme editor are checked for being inside the window and not overlapping with text and pixel snapping at those scales. Window sizes stay logical (a 1920x1080 screen at 200% would give 960 wide, under the 1024 minimum; that case is not tested, the minimum stays).
- **Copy diagnostics** gains a Video section and graphics lines. Qt Multimedia's FFmpeg backend does not say which hardware device it opened, so the renderer logs "video decode: hardware|software" when a video's first frame arrives (GPU texture frames mean hardware) and the operator reads the last such line from `lumen-render.log`. The report also names the hardware decoder expected for the OS (D3D11VA/DXVA2, VideoToolbox, VAAPI), the backend environment overrides, the RHI backend name and every screen's scale factor. Software decode adds a plain-words WARNING.
- **Frame timing:** `VideoStats` counts `gaps` and `lateFrames` (a wall-clock interval over twice the video's frame time); `tst_frame_timing` (label `timing`, so it runs in CI's timing step, not in the soak) plays a looping 25 fps clip for 6 s and fails if more than 5% are late. It skips with a message if no frames arrive or too few are measured.

## 2026-12-18: Classic layout, the default (for 0.3.2)

Asked for: the main window like the EasyWorship photo: Schedule | live slides | large Live output on top, the library at about half height with a preview of the chosen library item beside the table. Classic is now the layout a new profile opens in.

- **Classic preset** (Layout popover, first in the list): plan 17%, slides, and at the top right `LiveOutputPanel.qml` (the big Live picture with "Slide N of M" and < > buttons; no Preview frame, so Space still sends the Preview but the frame is only in Standard, Live focus and Compact); the library at 50% of the height (its `height - 360` floor replaces `height - 460` while the Preview frame is not shown); beside the library table `LibraryPreviewPanel.qml` (30% of the width) instead of the small live tile. New flags `liveOnly` and `libPreview` (and a `libPreviewShare`), kept like the others in `ui/layout/*` and `ui/panels/*` and saved with layouts (`liveOnly`, `libPreview`, `libPreviewShare`; a layout saved before has none, so it stays as it was). The Layout popover has a "Library preview" tick for every layout (the panel needs the library).
- **Default**: a profile with no saved layout flags or shares (`Appearance::hasLayoutChoice()` false) opens in Classic. Any profile that already chose something keeps it (its new flags fall back to off and the old shares). Every change now writes all flags and shares together (`keepLayout`), so a profile that changed one thing does not fall back to Classic for the rest. Reset layout goes to Classic.
- **Library item preview**: `OperatorController::previewLibraryItem(kind, row)` (song, media, deck), `libraryPreview` (title, slides with text, footer, style, elements, thumbnail), `chosenSong`. With the panel on screen, a single click on a song only previews it there (Preview, Live and the slide grid are untouched; `selectedSong` stays -1); double-click, Enter or a drag send it on as before (Enter in the show's key handling calls `LibraryPanel.activateChosen`). With the panel hidden, a click shows the song in the slide grid as before. Edit words, Collections for this song, Second language and Add to plan use `chosenSong` (it is also set by `showSong`). Media and presentation cards still select and show in the grid on a click (existing tests and the Media tab buttons rely on it) and also fill the preview panel; this is the one place the spec's "preview only" is not followed.
- **Collections sidebar**: in the Songs tab, when the library is 760 px wide or more, "All songs" and a "Collections" list sit left of the table (own splitter, `sidebarHandle`, double-click resets; its width is not kept). Narrower, or for the Find & replace and song buttons, the bar is as before. The objectNames `collection-all` and `collection-<name>` belong to whichever is showing (the other has `collectionBar...` / `sidebar...`), so the tests that click them are unchanged.
- **Count and sorting**: "N of M songs" under the table (N the rows shown: search and collection; M all songs, counted when the list is unfiltered and cached while it is filtered). Click a column header to sort (ascending, again for descending; arrow shown); `OperatorController::sortSongsBy`, `songSortColumn`, `songSortDescending`; the order holds through searches. A search still lists by match when no column was chosen.
- **Dividers**: planHandle, previewHandle, libraryHandle, the new libraryPreviewHandle and sidebarHandle all drag (tested). The sizes except the sidebar's are saved with layouts.
- **Test changes** (because Classic is the default): `OperatorHarness::load` now applies the Standard preset when the profile has no layout choice (set `classicLayout = true` to keep the window's own default), so every existing UI test still runs on the layout it was written for; no test line was weakened. `tst_window_sizes::savedLayoutRestoresAfterRestart`: "Reset layout" now ends in Classic (plan share 0.17, `liveOutput` shown, no `previewLive`), and the last start of that test opens in Classic (`classicLayout = true`); it asserted Standard before. New `tst_classic_layout`: a fresh profile opens in Classic and a chosen layout is kept, the preset at 1366x768 and 1920x1080, nothing cut off, Live output counts and steps slides, the preview panel pages without changing Preview/Live, Enter, the sidebar and its fallback, the count, sorting, every divider drag and saving with a layout.
- **Not done**: the sidebar is a flat list (All songs, Collections, each collection), not a tree with "My Collections"; Scriptures (its own window) has no preview here; the preview of a media video shows its poster, not the video.
- `tst_mainwindow` (its own loader, not the harness) also selects Standard in `load`; its checks are unchanged.

## 2026-12-18: Classic layout, second pass (the library like EasyWorship's)

The user said Classic still was not there. Fixed against the 1366x768 screenshot:

- **Table header**: the Title / Author / Copyright / Key row was a `ListView` header that sat above the first row, out of sight until the list was scrolled (it scrolled away when the model filled). It is now a fixed row above the list (`songHeader`, `songHeader-N` unchanged), sortable with the arrow.
- **Song buttons**: with the library preview panel on (Classic), the rows of buttons above the table are gone. Under the table, beside "N of M songs": a small `+` (`libraryAddButton`: New song, Import songs, Import folder) and `⋯` (`libraryMoreButton`: Add to plan, Edit words, Second language, Collections for this song, Find & replace); a right-click on a row chooses it and opens the same `⋯` menu (`librarySongMenu`). The menu entries carry the old objectNames (`newSongButton`, `importSongs`, `importFolder`, `addToPlan`, `editWordsButton`, `secondLanguageButton`, `songCollectionsButton`, `findReplaceButton`) while compact; otherwise the buttons keep them, so only one of each exists. The menus are `GlassPopup`s and close with Escape or a click outside like the other popovers. The search stays at the top.
- **Sidebar**: headings SONGS and COLLECTIONS always show (the second with a `+`, `collectionAdd`, which opens "Collections for this song" with its new-collection box; a collection is made by putting a song in it, so it asks for a chosen song first). "My Collections" is still not a level.
- **Library preview panel**: the `‹ Slide N of M ›` row sits right under the frame, then a "Go live" button (`libraryPreviewGoLive`): song `playSong(row)`, media `playMedia(row)`, presentation `showDeck` + `goLive(0)`, then `activateSlide(shown slide)`.
- **Live output**: "Nothing live" when nothing is on air (new property `OperatorController::onAir`; `liveItem` is -2 for a library song so it was no use); "Next: <first line>" under the frame (`liveOutputNextCaption`) from `previewText`, because Classic has no Preview frame; the NEXT badge on a slide card is now a filled tag (`statusBadge`). No volume slider: the controller has no live-media volume (the only volume is the audio strip's player), so it is skipped.
- **Media and Presentations in Classic**: with the preview panel on, a click on a card only previews it there (`selectedMedia`, Preview, Live and the grid are untouched; the card highlight and the tab's buttons use the previewed one, `mediaRow` / `deckRow`); double-click, Enter and drag send as before. Other layouts unchanged.
- **Preview flow verified in Classic** (tst_classic_layout): a plan item click fills the grid, nothing live, NEXT on slide 1; Space sends slide 1 and NEXT moves to slide 2; a card click goes live at once; ‹ › step live slides; past the last slide Space ends where Standard's does; the library preview never changes Live or NEXT until Go live.

## 2026-12-18: Classic keeps every Live control (liveOnly)

The user reported that Classic's top-right `LiveOutputPanel` had replaced `PreviewLivePanel` and so lost the transitions, video transport, text size, Message button, background drop, loop row, notes, warnings, the live video preview toggle and the props arranger.

- `PreviewLivePanel` has a `liveOnly` property. In it only the Preview frame, its label, `previewProblem` and `previewBackgroundDrop` are hidden; everything else is the Standard panel. It adds "Slide N of M" / "Nothing live", the "Next: <first line>" caption and the override indicator. The Live frame is one frame, not two, so it is as wide as the panel allows while the count, Next caption and Previous / Next still fit without scrolling (as `tst_classic_layout` requires); the panel still scrolls (`previewLiveScroll`) at 1280x720 and 1366x768.
- Main.qml has one panel instance. Its objectName is `liveOutput` in Classic and `previewLive` otherwise. In `liveOnly` mode three items take the Classic names the tests use: `liveOutputFrame` (was `liveFrame`), `liveOutputOverride` (was `liveOverride`), `liveOutputPrevious` / `liveOutputNext` (the Previous / Next capsule buttons, were `previousSlide` / `nextSlide`; no second pair of ‹ › buttons). `liveOutputCount` and `liveOutputNextCaption` exist only in `liveOnly`.
- `LiveOutputPanel.qml` is deleted. New test `tst_classic_layout::classicKeepsEveryLiveControl`; no existing test changed.

## 2026-12-23: audio player playlist panel (for 0.4)

Finishes the audio player UI that the 2026-12-18 entry left as "cycle buttons".

- **Playlist panel**: the strip's "Playlist ▾" button (`audioPlaylistButton`) opens `AudioPlaylistPopover.qml` (a `GlassPopup` loaded in `Main.qml` under the strip, so Escape, a click outside and `closePopovers` close it like the other popovers). It replaces the strip's old playlist-cycle, New and Add songs controls. Playlists are buttons (the chosen one filled); New and Rename show one name line (Enter accepts, Escape cancels; Rename starts with the old name selected); Delete asks again on the second click. The track list shows title and length, the playing track filled; a click plays a track; a handle (⠿) drags it to a new row (a line shows where it will go; on release `AudioPlayer::moveTrack`, the existing data layer, so the database order changes and the playing track stays the playing one); ✕ removes a track. "Add music…" opens a file dialog (not on offscreen, like the other import buttons; there files come through `AudioPlayer::addFiles`, which was already invokable); audio files can also be dropped on the list. Height is `min(content, 560, roomBelow)` and the list scrolls, so it stays inside a 1280x720 window.
- **Strip**: the title now has the elapsed and remaining time beside it and a seek bar under it (`AudioPlayer::positionMs`, `durationMs`, `seek`; fed from `QMediaPlayer`, or `reportPosition` in tests).
- **Track lengths**: not stored in the database (no migration). Kept in memory by file path; learned when a track plays, and when the panel opens `loadDurations()` reads the unknown ones one at a time with a second `QMediaPlayer` that has no audio output. A missing or unreadable file shows no time.
- **Keys**: no new shortcuts.
- Tests (`tst_audio_player`, now also linked with the UI): panel lists playlists and tracks and highlights the playing one; create, rename, delete through the UI; drag reorder changes the database order and keeps the playing track; remove; add through the invokable (and the button doing nothing offscreen); title, time and seek on the strip; popover and strip inside a 1280x720 window with 40 tracks. fr, es, pt strings added; the other languages fall back to English. Not verified here: real playback, real length probing and the file dialog (no sound server or screen).
## 2026-12-23: Classic layout, third pass (volume, collections tree, frame size)

- **Live volume**: `OperatorController::liveVolume` (0..1, saved as `view/liveVolume`, default 1) and `liveSound` (a video or audio item is on air). New videos and audio items start at it (`slideContent`, the audio item). Changing it rewrites the Media layer's (and the scene audio's) `volume` in the scene, so it reaches the render process as the content's `volume`; `LayerModel::show` now treats a volume-only change like a fit-only one (in place, no transition), so the video keeps playing. `VolumeSlider.qml` (objectName `liveVolume`) sits in the video transport row; with audio on air and no video it sits in `soundRow`. This replaces "no volume slider" in the 2026-12-18 second pass.
- **Collections tree**: the COLLECTIONS heading opens and closes the list (arrow ▾ / ▸; the `+` stays its own button); each collection and All songs show their song count at the right (`controller.collectionCounts`, `controller.songTotal`; objectNames `count-<name>`). objectNames `collection-all`, `collection-<name>`, `collectionAdd` are unchanged.
- **Live frame size**: in `liveOnly` the frame width is what the panel's height leaves after the rows around it (measured: label, count, caption, video transport, buttons, tools, loop row, notes), at least 200 px, at most the panel width. No empty strip at 1920x1080; the count and Next caption sit right under the frame; with a video live at 1366x768 and 1280x720 the transport and tools are visible without scrolling.
- Tests (tst_classic_layout): `liveVolumeSliderControlsTheVideo`, `collectionsTreeCountsAndCollapses`, `captionUnderTheFrame`, `videoLiveWithNotesNeedsNoScrolling`. French, Spanish, Portuguese strings for the volume slider.
## UI consistency pass (0.4.1)

One set of sizes, one button, one popover header, so Lumen reads as one app.

- **Sizes (Theme.qml):** spacing grid 4 and 8 (`space1`..`space4`); control heights small 28, normal 32, large 44; one corner radius for controls (8); 12 px across a button. Type scale: title 16, section 11 (upper-case labels), body 13, caption 12 (`fontTitle`, `fontSection`, `fontBody`, `fontCaption`). The text in the editable files uses these instead of 10, 11, 12 and 13 written in place.
- **LButton:** `size` (small, normal, large) sets height, padding and font; `variant` is default, primary, danger (`warn` still works as its old name), ghost or black. Files that set their own `implicitHeight`, `radius` or `fontSize` on a button were changed to `size`. The default button is now 32 high (it was 36).
- **Toolbar:** Show/Edit | Timers, Props, Message | one **Clear ▾** menu (Background F1, Slide F2, Props F3, Message F4, All F5), then Logo and Black, then the outputs. The four Clear buttons and Clear All are no longer on the bar, at any width, so there is no folding and no "BG"/"Msg" short words. The menu items keep the old object names (`clearBackground`, `clearSlide`, `clearProps`, `clearMessages`, `clearAll`; each inside an item named `clearMenu-<layer>`); F1 to F7 are unchanged. A click outside the menu closes it. The tests that clicked the old buttons now go through the menu (the test harness opens it first); `clearButtonsFoldIntoMenu` became `clearMenuHoldsEveryLayer`, and the toolbar lists in `tst_mainwindow` and `tst_window_sizes` name `clearMenuButton`.
- **Popovers:** one header (`PopoverHeader`: the title, the popover's own buttons, a close ✕ named `popoverClose`), two widths (420 for a form, 520 for lists and pictures: `popoverNarrow`, `popoverWide`), 12 px inside the edge, and a height capped to the room left in the window with a scrolling column (Stream, Updates, Screens and Cues scrolled nothing before). Layout is a menu, so it has no header. The Colours picker (still Qt Quick Controls Basic: the native macOS style needs QApplication) has a solid popover surface, a Lumen text box and the same header.
- **Left for later (files not touched here):** Main.qml's "Turn off the output?" box (buttons left-aligned, 30 high), PreviewLivePanel's Previous/Next (use `size: "large"`), LibraryPanel and AudioStrip buttons with their own heights, and the audio playlist popover (header and width).

## 0.4.1: chords on the stage display

- **Option, not a layout only.** Stage popover, CHORDS: "Show chords on stage" (off by default, remembered). When on, Now and Next draw the words with chords above the syllable they fall on, in amber. The Band layout always shows them; the older Chords layout still works. A new layout element "chords" (Current slide with chords) can be placed in custom layouts; it shows them even with the option off. The draft editor therefore lists seven elements, and `tst_stage_layouts` was changed from 6 to 7 for that one count.
- **Chords never reach an audience output.** They travel only in the stage state (`nowChordLines`, `nextChordLines`, `chordsOn`); the scene the main and stream outputs draw has the words alone (tested).
- **Placed by measuring, not by monospace.** `render/ChordBlock.qml` measures the words before each chord with FontMetrics, pushes a chord right if it would touch the one before, and scales the block down to fit its box.
- **Transpose and capo per song.** Both are kept in the song's metadata (`transpose` -11..11, `capo` 0..9), next to the key. Shapes shown = written chord moved by transpose minus capo. Sharps or flats follow the key the shapes are in (the song's key if it has one, otherwise the first chord): Bb not A#, and F#, B, E, A, D keys stay sharp. The header notes "Capo N (shapes in X)". Code: `core/songs/chords` (`chordsForBand`, `parseChordLine`, `capoKey`).
- **Typing chords** in Edit words ("[G]Amazing [C]grace") was already stored as chords; songs without chords are unchanged.

## 2026-12-23: scheduled backups and one-click restore (0.4.1)

- **Files.** `Backups` (app/operator/backups.{h,cpp}) writes `auto-YYYY-MM-DD-HHmm.sqlite` (local time; a second in the same minute gets `-2`, `-3`) with `VACUUM INTO` through `Database::backupTo`, so the copy is consistent while the library is open. Kinds: Auto (also the older `library-*.db`), Manual (`manual-*`, never made by the UI, only recognised), BeforeUpgrade (`before-upgrade-*`, from `Database::open`) and BeforeRestore (`before-restore-*`). Only Auto files are ever pruned: the newest 8 (`keep`), in the library's `backups` folder and in the second folder. Pruning also removes the backup's `.manifest.json` and `.media/`.
- **When.** Interval Daily / Weekly (the setting's default) / Off (`backups/interval`), checked at start and hourly (`backUpIfDue(now)`, clock injectable). The class itself defaults to Daily so earlier code and tests behave as before. `Backups::lastBackup()` (QDateTime, newest Auto or Manual) is for a pre-service check.
- **Second folder** (`backups/extraFolder`, e.g. a USB stick). If it is set and present, each backup is copied there too. If it is missing or the copy fails, `warning()` is set and logged, shown in grey-red text under the Settings entries: no dialog, the local backup stands. (`backups/folder`, the main folder, is unchanged.)
- **Media.** Every backup has `<backup>.manifest.json` (path, hash, size, present, for each media asset). "Include media files" (`backups/includeMedia`, off) also copies the imported-media folder into `<backup>.media/`; `copyTree` skips files already there with the same size and modification time (so the second folder and retries do not copy twice). Each backup has its own `.media/` copy, so it is a lot of disk with 8 kept: that is why it is off.
- **Restore.** Settings > "Restore from a backup…" (and the old Plan menu entry) lists date, kind and contents; choosing one asks to confirm; confirming first writes `before-restore-*.sqlite` of the current library, then records the restore and restarts Lumen (the restart applies it, as before, and keeps the replaced library as `library-before-restore-*.db`). A restart rather than reconnecting live was kept as the simpler, safer way; the confirmation text says so.
- **Settings entries**: `settingBackupInterval` (cycles Weekly, Daily, Off), `settingBackupNow`, `settingBackupFolder` (a folder dialog; not opened on the offscreen platform), `settingBackupFolderClear`, `settingBackupMedia`, `settingRestore`, and the text "Last backup: 2 days ago" (`settingBackupStatus`).
- Tests: `tst_backups` (consistent copy while open, interval logic, pruning that keeps 8 Auto and never touches before-upgrade/manual/before-restore, second folder and missing folder, media manifest/copy/skip, restore with safety copy, Settings entries). `tst_plans`/`tst_operator_window` unchanged. French, Spanish, Portuguese strings.


## 2026-12-23: pre-service check (Plan menu)

- **Plan → "Check before the service…"** (`planPreServiceCheck`) opens `PreServicePopover.qml` (a `GlassPopup`, header, "Check again" `preServiceAgain`, close × `preServiceClose`; scrolls, `min(content, 560, roomBelow)`, so it fits 1024x697). It runs the check as it opens and shows a ✓ / ⚠ / ✗ row each with a plain-words fix. A row with a problem that belongs to a plan item selects that item when clicked (`itemRequested` → `controller.selectItem`).
- **Logic** is `PreServiceCheck` (`app/operator/preservicecheck.{h,cpp}`), reading the app through `Inputs` functions (main.cpp gives the real state, tests give any state; an empty input skips its checks). `results` is a list of `{id, status ok|warn|fail, title, detail, itemIndex}`; `overall` and `problems` summarise it.
- **What it checks**: each output that is on (main and stage: a screen is connected and not unplugged, main/stage not on the operator's screen; stream: running; main off is a warning); every plan item's files (slide media, theme/own background image or video, the item's music, composed-slide file:// URLs) exist; the theme's font is installed (warning: a fallback is used; Noto Sans/Serif are bundled); songs have slides and scripture passages have text; video decoding (`Diagnostics::lastVideoDecode()`, new, from the render log: unknown says "Play a video once to check", software warns); free space where the library is kept (warning under 1 GiB); the newest backup (only if backups are attached; none or older than 3 days warns); the render process answers a `status` request (fail if not).
- New small accessors: `OperatorController::planItems()`, `ScreenSetup::operatorScreen()`, `Diagnostics::lastVideoDecode()`.
- Tests `tst_preservice`: missing media fails naming the item and a row click selects it; all present is ok; missing font warns; output with no screen or unplugged fails; render answering ok / not answering fails; disk, video, backup; popover inside 1024x697 and scrolls. fr, es, pt strings added.
## 2026-12-23: accent is neon green; Live and danger stay red

The Coral accent was used both as the brand colour and as "on air". They are now two things: `accent` (neon green: brand, chosen, primary non-air actions) and `live` (broadcast red: on air, errors, danger). New tokens in `Theme.qml`: `accent`, `accentText`, `textOnAccent`, `accentLine`, per palette (glass looks share the palettes). `live`, `liveText`, `textOnLive`, `liveLine` stay but are red.

| | Dark | Light |
|---|---|---|
| accent | #39FF88 | #1FA34A |
| accentText | #5CFF9D (high contrast #8CFFB8) | #166B38 (high contrast #0B4F26) |
| textOnAccent | #06210F | #04210E (white on this green is only 3.3:1) |
| live | #E5484D | #C62828 |
| liveText | #FF8A8E | #B71C1C |
| textOnLive | #200806 (white on this red is 3.9:1) | #FFFFFF |

| Use | Token |
|---|---|
| Primary buttons that do not send to air (Save, Add, Done, Continue, Show message...) | accent (`LButton` variant `primary`) |
| Next slide, Go live (send to air) | red (`LButton` new variant `live`) |
| Clear / danger / warnings / Output off, validation errors (Timers) | red (`warn*`, `live*`) |
| LIVE label, Live frame (main window, mini Live), live slide thumbnail border and tag, live plan-row dot, live video progress, live volume, loop status, "On screen" / "On the stage" message text, main output role, emphasis "live" label, scripture reference error border | red (`live*`) |
| Chosen/selected rows, chips, toggles and checkboxes, focus and open-menu borders, text selection, sliders and progress in the audio strip and reading bar, active tab underline, drag handles, section headings and info text in popovers, the Lumen mark, "unsaved" note, layout button icon | accent (`accent*`) |
| NEXT (Preview) | blue, unchanged |

Tests: `tst_appearance::modesResolve` now expects the new Dark accent and red Live (it hard-coded the Coral value); `textContrast` adds `accentText` and `textOnAccent`; new `accentIsGreenAndLiveStaysRed`. The mockups (`looks.css`, `Appearance.html`, `Main-light.html`, `Editor-light.html`) use `--accent` the same way.

## 2026-12-23: Live uses the neon green too

The user changed the rule above: everything uses the neon green accent, Live included (the LIVE label and frame, Next slide, Go live). The `live*` tokens now equal the `accent*` tokens in every palette. Problems keep their red (`warn*`, `problemBanner`): warnings, errors, Clear All, "Output off" and the pre-service check's ✗ rows (its ⚠ rows use `warnHint`).

Tests changed with it (tst_appearance): `accentIsGreenAndLiveStaysRed` became `accentIsGreenAndLiveSharesIt` (Live equals the accent; problems stay red and at least 90° of hue from Live); `stateColoursStandApart` keeps Live vs Next apart at 60° (green vs blue; was 90° when Live was red), drops Live vs OK (both green now) and adds Live vs problems at 90°. Every contrast check is unchanged.

## 2026-12-23: The stage's NOW label and timers are green too

The user asked for the stage display's NOW label and timers in the neon green (#39FF88), like Live in the operator window; the screen-identify number follows. Notes, messages and chords stay amber so the band can tell them apart from the timer.

## 2026-12-23: A lower third's bar is green unless chosen

The user asked for the lower third's bar in the neon green. Its default (when no colour is chosen for the prop) is now #39FF88; a colour chosen per prop is kept.

## 2026-12-23: A new shape is filled green

The user asked for a new slide-editor shape to start filled with the neon green (#39FF88) instead of orange. The orange stays among the colours offered to pick.

## 2026-12-25: What "Keep readable" measures behind the words

The mean brightness of a 32x18 picture of the whole backdrop hid its bright parts: a dark video with light rays, or a white cross, averaged as dark, so white words over them got no help. Now only the words' area (the theme's safe area) is measured, as at most 96x54 cells of WCAG relative luminance, for pictures (read at 192x108) and videos (grabbed large enough that the area is about 96x54, twice a second). It costs well under 1 ms.

- `bright` = 95th percentile, `dark` = 5th percentile. 95th rather than 90th: a cross or a few rays often cover less than a tenth of the area.
- `backdropBusy` = local contrast: the standard deviation within a 13x13-cell (letter-sized) window round each cell, averaged. It was the spread of the whole picture, so a smooth gradient read as busy and fine detail was blurred away. SlideContent's thresholds are unchanged.
- `backdropLuma` = the part hardest on the words. Light words (luminance above 0.19): `bright`. Dark words: `dark`. "Choose for me": the side is that of the mean; white gets `bright` but at most 0.19, near-black gets `dark` but at least 0.195. So the pick does not change, and where the worst part is on the wrong side the contrast is under 4.5 and the words are helped.
- Video: the worst of the last six measures is held (3 s), and the "Choose for me" side changes only when the average mean goes above 0.23 or below 0.16, so help does not flicker. Another video or another words' area starts the measures again; the last result stays until the first new one.

Limits: sparks or other bright points much smaller than a letter are averaged into their surroundings at this size; a bright part covering less than about a twentieth of the area does not raise `bright`; the area is the whole safe area, not the lines of text actually drawn; a picture that is cropped or fitted is still measured as if stretched.

Test backgrounds: `tests/data/backdrops`, drawn by `make_backdrops.py` there (no downloaded images).
## 2026-12-25: One component keeps words readable over pictures and video

The user found words hard to read over video, and side by side scripture drawn with a hairline outline and no shadow. `render/slides/ReadableText.qml` now draws the edges of themed words, their footer, and every text of a composed slide.

- **Outline:** the words' picture in the outline colour, drawn again in two rings at most about 1.25 px apart, kept in a texture (`layer`), so it is made once for each change of the words. Qt ShaderTools is not in the toolbox or CI, so there is no dilation shader. The drawn radius stays 1.5 times the theme's value (at 1080p), at most 0.14 of the text's size. The software renderer has no shader effects: it lays the words out again for each copy (8, or 16 for wide outlines), and its shadow is one hard copy.
- **Shadow:** distance 4, blur 3, opacity 0.75, angle 45 (new style keys, written only when changed, with `outlineOpacity`, default 1). Blurred with `MultiEffect`, loaded by URL; hard on the software renderer or without QtQuick.Effects.
- **Keep readable:** over a picture or video, "help" and "auto" now always outline (at least 3) and shadow the words. Judging by average brightness missed dark videos with bright light in them. "off" is the theme's own settings. The soft band still comes only on busy pictures.
- **Composed slides:** side by side and two-language slides follow the theme they were laid out from. Slides designed by hand are drawn as designed (their own outline and shadow, now drawn properly).
- This adds textures to the output's text (the 2026-12-02 note about no layers): they are at the screen's own pixels. Transitions still use none of their own.

Tests changed (tst_output_clarity `readableText`): a dark picture, and "Choose for me" on a white one, now expect the outline (`readableHalo`, the same object name), by the new rule.

tst_extras_settings `outputDrawsTheSecondLineInCapitals` now counts only the words' own items (`elementText-*`): the outline and shadow draw copies of them.

## 2026-12-25: UI wording and colour fixes

- The slide editor's transition is labelled **Fade**, as in Live and the guide (stored value unchanged).
- The "auto split" tag in song words is a neutral colour, not the warning colour: it is not an error.
- The Props Size % handle and the theme editor's chosen font use the accent, not the Next colour.
- A prop's "Stay put" button reads **Never move aside**.
- With nothing on air the Live column says **Nothing live** instead of "Clear", which read like a button. `tst_operator` expects the new text.
- The `tst_output_clarity` runs share a screens file, so they hold a CTest resource lock.

## Layout audit fixes (2026-12-25)

- **Short Standard window (under 760 high):** the library takes 248 px (three songs) from the panels above, where its share is 0.25 or more and the window at least 680 high; the saved share is unchanged. The Songs header drops the "Search" label under 1100 wide.
- **Short Classic window:** the library gives up height (height − 420, never under 39%) so a whole slide shows when the tool row wraps.
- **Media tab under 1320 wide:** For all songs, For all scriptures, Use as logo, Reset logo, Remove and the card sizes move into a "⋯" menu (`mediaMoreButton`, `libraryMediaMenu`); the entries keep the buttons' object names. tst_window_sizes opens the menu to check them.
- **Plan rows:** the planned length sits on the subtitle line.
- **Live column:** Live, then Preview, shrink when a video's transport or notes show; a short panel has tighter gaps. "(Space)" and "(←)" are left out where they do not fit.
- **Popovers:** one way to open them (`openPopover`/`togglePopover`/`openMessage` in Main.qml), closing the others and the Clear menu. Cues stay open.
- **Removing** a projector, screen set, stage layout or audio track takes two clicks (`RemoveButton`, new `label`); tst_pjlink and tst_audio_player click twice.
- **LButton** has a `tip` (shown by `LToolTip`); `PopoverHeader` has `closeName`; `LScrollBar` marks the plan menu and the scripture options as scrolling.
## 2026-12-25: Ready-made looks for words over pictures and video

- New style keys, written only when not the default: `lineBox`, `lineBoxColour` (black), `lineBoxOpacity` (0.6), `backdropDim` (0 to 0.8), `backdropBlur`. Old themes read and draw as before.
- **Box behind lines:** a hidden copy of the words, laid out the same, gives each line's width (`onLineLaidOut`), so the drawn words and their wrapping are untouched. With a box, "Keep readable" adds no outline, shadow or band.
- **Dim and blur** are drawn in the slide, under the words, round the words as drawn (and their footer), never over the whole screen. The dim is twelve rounded rectangles, so it needs no shaders. The blur is a `MultiEffect` on a `ShaderEffectSource` of the layer behind, loaded by URL; on the software renderer, without QtQuick.Effects or where there is no layer to take it from (the operator's small frames), it dims at least 0.35 instead. During a push transition the blurred patch moves with the words and shows a slightly shifted part of the picture.
- **Looks** (`applyLook`, app/operator/themes.cpp) set only the outline, shadow, box, dim, blur and Keep readable settings.
- A wide soft shadow together with an outline was drawn as a shifted hard copy (`MultiEffect` auto padding on the software-GL RHI). The silhouettes now have room for the blur and auto padding is off.
- **New libraries** start with "Like EasyWorship" for the default song and scripture themes (`newLibraryTheme`). Existing themes are not touched; New theme and the sample themes keep the plain built-in look. tst_themes `defaultThemesAreCreatedOnce` now expects the new look.
- The editor's "Show over a busy picture" uses `app/ui/images/sample-backdrop.png`, a copy of the self-made `tests/data/backdrops/cross-glow.png`.

## 2026-12-25: designed slides get Keep readable too — the user's choice

Text, clock and timer elements of a slide designed in the editor now get "help" by default: over a picture or video (a layer below, or an image or video element under them on the slide) an outline of at least 3 and a shadow; the element's own outline is kept when wider. Each element has **Keep readable: Help / Off** in the editor (style key `readable`, missing = help); "off" draws it exactly as designed. Over a plain colour nothing changes. This replaces "Slides designed by hand are drawn as designed" above.

## 2026-12-25: "Soft shadow" is a shadow only

The Soft shadow look (the ProPresenter church favourite: black, 35%, blur 20, straight down) sets Keep readable to Off, because Help always adds an outline over pictures and video, which is not that look. tst_themes `lookButtonsSetTheirSettings` expects "off" for it.

## 2026-12-25: The box behind lines is darker

The user asked for a darker "Box behind lines": the default box strength is 0.8 (was 0.6), so white words read over a white sky. Themes that set their own strength keep it. tst_themes expects 0.8 for the look.

## 2026-12-28: The Scripture window lists slides

The user found the window confusing: the verse rows did nothing, the preview showed only the first slide, and "Verse ▶" looked like "next verse". The rows are now the passage's slides (click previews, double-click shows), the preview pages through them, Previous / Next (Page Up / Page Down) call the show controller's own previous() and next(), and the jump buttons name the verse they show instead. Preview can now be any slide of the item in the grid (`OperatorController::previewSlideAt`), so Next sends what Preview shows. "Show live" sends the previewed slide (the first unless another was chosen). The buttons read "Preview" and "Show live" (were "Preview (Enter)" and "Show now (Enter again)"); object names are unchanged.

**Keep reading** (`scripture/keepReading`, off by default): Next on the live passage's last slide appends one slide with the following verse (two with two verses a slide) rather than replacing the passage, so Previous still goes back through what was read. It stops at the end of the book.
## 2026-12-28: A slide's own transition is used when it goes live

The editor saved a transition per slide but Show never read it: every change used the Live panel's choice. Now a slide with its own (Cut, or Fade 0.5 s) changes the Slide layer that way, however it is sent (click, Next/Previous, loop, remote, MIDI, OSC), in the same scene snapshot as the slide. The editor's "Theme default" means "the Live panel's Transition choice" (themes have no transition of their own). The Media layer, clearing (Clear slide, Clear All) and backing-track cues always use the Live panel's choice.

## 2026-12-28: No taskbar button for a full screen output on Windows

A full screen output (audience or stage, and the key and fill windows) is a tool window on Windows (`Qt::Tool`), so the taskbar and Alt+Tab show only Lumen itself. An output in a window keeps its button. Other systems are unchanged (on macOS a tool window would hide when Lumen is not in front).

## 2026-12-28: Fade is the default transition

The user's choice. A new installation starts with the Live panel's Transition on Fade (it was Cut); anyone who has chosen one keeps it.
## 2026-12-28: Scripture over a video is easier to read (user report after 0.4.2)

- **Long words over a video** (`ReadableText.strong`): with Keep readable on Help or Choose for me, a video behind, and words that are scripture, more than 25 words, or drawn below 60 px at 1080p, the words get a soft dim behind them (0.35, the "Dim" scrim; only under light words; a theme's stronger dim stays) and an outline of 6% of their size, at least 3 and at most 6 (theme values; drawn at 1.5 times). This applies to hand-designed slides too. Still pictures, short large words, boxed lines and "off" are unchanged. Help already reacts within a second to a video turning bright (measured every 0.5 s, the brightest of the last six), so the band thresholds are unchanged.
- **Scripture** (`TextStyle::scripture`, set by `scriptureStyle`, never stored in a theme): measured at least semibold unless Keep readable is off, drawn semibold over a picture or video, and at least 40 px (the lower third keeps 32). Longer passages take more slides; one verse or a fixed number of verses that still does not fit is drawn smaller (floor 24 px; side by side columns likewise).
- **Use this look for every theme** (theme editor, two clicks) copies the outline, shadow, Keep readable, box, dim and blur settings to every theme, so older libraries can upgrade at once. Other settings and unsaved edits are left alone.
- Fixed: side by side slides never showed the theme's dim or blur (inside `ComposedSlide` the name `words` meant the Repeater, not the patch's property).
- `LUMEN_GALLERY_DISPLAY=1` lets `tst_output_clarity looksGallery` use the real display and graphics card (the software renderer draws no video).
- No earlier test expectations changed.

## 2026-12-28: tst_operator_window counts from what starting sent

With Fade as the default transition, starting sends it to the output, so the scene's sequence is no longer 0 after loading. The "nothing went live" checks in tst_operator_window now compare against the sequence right after loading (as tst_operator already does), and the test clears its saved `show` settings so every machine starts like a new installation. The checks are as strict as before: selecting, searching and dropping must still send nothing.

## 2026-12-28: verses per slide on a live passage; the per-slide transition's name

Changing "Verses per slide" while the passage is live now lays it out anew and sends the slide holding the verse that was on the screen, so the output matches the window. Before, the window said "not live" while the old slide was still on air. In Edit nothing is sent (Edit never changes the screen).

The slide editor's per-slide transition "Theme default" is renamed "Live panel's choice", which is what it does.
## 2026-12-28: the Media tab's bar is one line

The "⋯" menu now takes the less used buttons whenever the whole bar does not
fit beside the tabs (it was: windows under 1320 wide), so at 1440 the bar no
longer wraps onto two lines. "Import media…" is now "Import…" with a tip.
Tests that press "For all songs", Remove or a card size open "⋯" first.

## 2027-01-02: redo for the plan, Undo for removals from the library

- **Redo** (Ctrl+Shift+Z, Ctrl+Y, a button beside Undo) redoes an undone plan change. A new change, opening another plan or saving song words that move the plan to a copy forgets it. The shortcuts moved from `ServicePlanPanel.qml` to `Main.qml` and are off while a text field has the keyboard. With both buttons showing, they are arrows only. Their tips name the change ("Undo: remove Amazing Grace").
- **Removing a video, picture or theme** shows an Undo bar for 10 seconds (Ctrl+Z also works). The removed rows are kept in memory (`core/data/removal.h`) and put back with their old ids. The user's files were never deleted; Lumen's thumbnail is now deleted when the time is up (or on exit), not at once, and `tst_media` expects that. Songs cannot be removed from the library in Lumen, so there is nothing to undo for them.
- A plan step that shows something removed since leaves that item out (before, the whole Undo failed).
## 2027-01-02: one search box (Ctrl+K) and one Settings window (Ctrl+,)

- **Quick finder** (Ctrl+K, Ctrl+F, or the magnifying glass in the toolbar): songs (the library's own search), a typed reference, media and presentations by name, and plan items. Enter: Preview; Shift+Enter: live (never in Edit); Alt+Enter or "+ Add": add to the plan. Finding verses by their words reads the whole chosen Bible, so it runs only when its row is picked, not while typing. Themes are not listed (there is nothing to preview).
- **Settings window** (Ctrl+,, or Plan ▾ → Settings… → All settings…). It holds no settings of its own: each control sets the property the menu or popover sets, or opens that popover. The Plan menu's pages and the popovers stay as they were.
- No earlier test expectations changed.
## 2027-01-02: moving from EasyWorship and ProPresenter

ProPresenter 7 documents are now read (they were refused): a small protobuf
wire-format reader in `core/src/songs/propresenter7.cpp`, with field numbers
from the community ProPresenter7-Proto definitions, so no new dependency. The
formats are not published by Renewed Vision and may change. A song is also a
duplicate when its title and set of words match one in the library (before:
title and first line only), so the same song from two programs is added once.
The import report is a new property, `importReport`; `importDetails` is as
before.
## 2027-01-02: one context menu for every list and grid

Right-click, the Menu key and Shift+F10 now open the same menu (`app/ui/ContextMenu.qml`) on every list and grid. Two earlier behaviours change:

- Right-clicking a slide card opened the words editor at once; it now opens the menu, with "Edit words…" in it (the pencil still opens the editor directly).
- Right-clicking a Scripture bookmark removed it at once; it now opens the menu, where "Remove bookmark" takes two clicks like other removals.

The plan item's menu opens at the pointer (it opened at a fixed place in the panel). A right-click on a media or presentation card chooses it first, as on a song row. No earlier test relied on the old behaviours.

## 2027-01-02: Remove song, with Undo

- The song menu (right-click, "⋯") has "Remove song…" (two clicks); Delete on the song last clicked opens the menu with it already asking "Sure?". Not in Edit. This replaces "Songs cannot be removed from the library" above.
- As for media, plan items that show the song are removed from every saved plan, and Undo puts them back with their ids, places and arrangements. A copy of a song made for one plan ("words for this plan only") is its own item and stays. Templates skip the song while it is gone.
- Nothing is sent to the output. A removed song that is live keeps its slides in memory until another item goes live, so Next, Previous, the stage display and a running loop carry on; Page Down goes on from where it was in the plan.
- Songs paired with it as a second language keep the pairing (it shows nothing while the song is gone), so Undo restores it. Song usage already recorded for the CCLI report stays.
