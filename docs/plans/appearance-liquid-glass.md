# Plan: light and dark mode, and a Liquid Glass look

Branch: `liquid-glass` (from 0.2.4). Operator windows only: the audience output, stage display and stream keep drawing exactly what the theme says, whatever the operator's appearance.

## Goals

1. **Appearance: System, Light or Dark** (Plan ▾ → Appearance), remembered; System follows the computer's setting and changes with it.
2. **Liquid Glass**: panels, toolbar, popovers and menus as translucent, softly blurred "glass" with a light edge highlight, rounded corners and depth, in both modes; an **On/Off** switch, off by itself where it would be slow or hard to read.
3. Nothing gets harder to read or slower: text contrast at least WCAG AA (4.5:1) in both modes, the keyboard and Space-to-go-live as fast as now, focus visible everywhere.

## Where things stand

- `app/ui/Theme.qml` is a singleton of **fixed dark colours** (window, panel, raised, border, text, live, next, warn…), used about 400 times across the QML.
- About **70 colours are written straight into other QML files** (`"#CC17325A"`, `"#B3000000"`…); they must move into Theme first, or light mode will have dark patches.
- `QtQuick.Effects` (MultiEffect: blur, shadow, mask) is available in every Qt Lumen builds with (6.8 on CI, 6.11 here).
- Tests run with the software renderer (`QT_QUICK_BACKEND=software`), where blur effects are not available: glass needs a plain fallback, which is also what low-end PCs get.
- `design/mockups/*.html` are the UI's reference (CLAUDE.md): the new looks go there first, for approval, before code.

## Phase 0: every colour through Theme (groundwork)

**Status: done 2026-12-02** (branch `liquid-glass-p01`; docs/decisions.md). Existing token names kept; slide colours are `slide*` tokens; guard `tst_ui_colours` with `tests/data/ui-colour-allowlist.txt`.

- Move the ~70 inline colours into named Theme tokens (`overlayScrim`, `liveBanner`, `remoteBanner`, `problemBanner`, `pencilButton`, `dropHighlight`…).
- Name tokens by role, not by colour: `surface`, `surfaceRaised`, `surfaceSunken`, `stroke`, `textPrimary`, `textSecondary`, `accentLive`, `accentNext`, `accentOk`, `warning*`, `scrim`.
- A guard test: no `#RRGGBB` colour in `app/ui/*.qml` outside `Theme.qml` (slide/output colours that come from themes are exempt).
- Done when: the app looks identical, and the guard test passes.

## Phase 1: modes in Theme

**Status: done 2026-12-02** (branch `liquid-glass-p01`). `Theme.mode`/`Theme.dark`, two palettes (Light from the mockup's warm neutrals, Coral in both), `app::Appearance` saved as `ui/appearance` (default System), Plan ▾ → Appearance…; `tst_appearance` checks the switch repaints both windows, the saved choice, and AA contrast. Glass on/off arrives with Phase 3.

- Theme gets `mode` ("system" | "light" | "dark") and `dark` (resolved). System uses `Qt.styleHints.colorScheme` and follows changes live.
- Two palettes (dark: today's values; light: new), and every token becomes a binding to the active palette, so switching repaints at once without restarting.
- The choice lives in C++ (an `AppearanceController`, QSettings `appearance/mode`, `appearance/glass`), exposed to QML; **Plan ▾ → Appearance** offers System / Light / Dark and Glass on/off.
- Things that must not follow the mode: slide thumbnails, Preview/Live frames, the theme editor's preview and the output (they show the real slide colours).
- Done when: switching mode repaints every panel, popover, menu and dialog (scripture window, editor, theme editor, screens setup); the choice survives a restart.

## Phase 2: the light palette

**Status: in part, 2026-12-02** (branch `liquid-glass-p23`). The Light palette (Phase 1) and Light glass are in the app and checked for contrast (`tst_appearance::textContrast`, `glassTextContrast`); the main and scripture windows are screenshotted in Dark, Light, Dark glass and Light glass (`tst_appearance`, `tst_glass` with LUMEN_SCREENSHOT_DIR). Light variants of the Main, Editor and Scripture mockups drawn for approval (branch `mockups-light`: `design/mockups/Main-light.html`, `Editor-light.html`, `Scripture-light.html`, each with a Dark / Light / Light glass / Dark glass switch, flat colours only). Still to do: the user's approval of those mockups, and `tst_mainwindow`'s `fit-*` screenshots per mode at 1024 to 1920 px.

- Design the light palette in the mockups first (`design/mockups`: a light variant of Main, Editor and Scripture), checked for contrast; tune Live orange and Next blue per mode so both pass on their backgrounds.
- Screenshot tests in both modes (extend `tst_mainwindow`'s `fit-*` screenshots and the README screenshot tests with `-light`/`-dark`).
- Done when: the mockups are approved and the app matches them in both modes at 1024 to 1920 px wide.

## Phase 3: Liquid Glass (iPhone style, as in `design/mockups/Appearance.html`)

**Status: first step done 2026-12-02** (branch `liquid-glass-p23`; docs/decisions.md). Plan ▾ → Appearance → Glass (QSettings `ui/glass`, off by default); a warm-neutral `GlassBackdrop` blurred once per window; `GlassPanel` (tint, 1 px rim, top highlight, the cached blurred backdrop under it) behind the toolbar, plan, slides, Preview/Live column, library and the scripture dialog, in Dark glass and Light glass; off with the software renderer or the computer's "reduce transparency", the switch saying why; `tst_glass` (GPU renderer) and `tst_send_live_latency_glass`.

**Status: done 2026-12-02** (branch `glass-finish`; docs/decisions.md). Toolbar capsules (brand, Show/Edit, Timers/Props/Message, the Clear/Logo/Black group, output lights) and capsules for the tile sizes and Previous/Next (`Capsule.qml`, `GlassPanel` kind `capsule`); popovers and menus as more opaque glass (`GlassPopup.qml`: every toolbar and plan popover, the Plan ▾, item, Clear ▾ and transition menus, the output confirm); the editor and the theme editor as glass; the "frames get slow" fallback (`app::FrameMonitor`: off for the session, "Off: this computer is slow to draw it"); motion (`Motion.qml`). Changed from the plan at the user's request: **no gradients anywhere**, so no rim/sheen shader and no hover sheen: the rim is a flat 1 px lighter stroke plus a second inner 1 px line. Glass stays off by default.

The look the user chose is the iPhone's (iOS 26) Liquid Glass: controls float above the content as **clear glass capsules** (less blur than frosted glass, more colour from behind), with a **bright rim** (strongest top-left), a **soft sheen** across the surface and soft depth; the toolbar becomes separate capsules (brand, Show/Edit, Timers/Props/Message, the Clear/Logo/Black group, the output lights), and Show/Edit, tile sizes and Previous/Next are capsules too. Content areas (plan, slides, Preview/Live, library) stay a calmer, more solid frosted layer so text reads easily; popovers and menus are liquid glass but more opaque. In Qt: the blur and tint as below; the rim and sheen as gradients and a small shader (`GlassRim.frag`), optionally a gentle edge refraction (a displacement shader sampling the cached backdrop), all off with the fallbacks.


- **A backdrop** behind the operator window: a soft colour gradient per mode (glass needs something behind it to look like glass). Optionally a calm, blurred picture of what is live, off by default.
- **`GlassPanel.qml`**, one component used everywhere:
  - the backdrop under the panel, blurred (MultiEffect, cached: re-blurred only on resize or mode change, never every frame);
  - a translucent tint (light: white ~55–70%; dark: near-black ~45–60%);
  - a 1 px edge highlight (lighter at the top), a soft shadow, radius 14–18;
  - content on top at full opacity, so text stays crisp.
- Applied to: toolbar, service plan, library, Preview/Live column, popovers (Timers, Message, Props, Share, Remote, Screens), menus, the scripture window.
- **Never over moving pictures**: Preview/Live frames, slide cards and video previews stay solid (blurring video every frame would cost speed and could stutter).
- **Fallbacks**: glass off by itself with the software renderer, on Windows "transparency effects off", macOS "Reduce transparency", or when frames get slow; then panels are solid in the mode's colours.
- Motion: a light hover sheen and a slight press, both off with "reduce motion".
- Done when: the main window, editor and popovers show glass in both modes, with no measurable slowdown (below).

## The warm accent (replacing orange)

The user asked to stop using orange (#F08A24) for a warmer colour. Proposed in the mockup: **Coral** (suggested; red means "on air" on broadcast and stage equipment), Amber or Rose, each with a darker version for text in the light looks and its own colour for text on it. It replaces orange for Live, the primary button, the selected tile size, the brand mark and Clear All's caution tint; Next stays blue. In Theme: `accentLive`, `accentLiveText`, `onAccentLive`, `warning*` per mode.

## Design principles (so it does not look generic)

- **For the volunteer at 9:55 on Sunday:** what is live and what is next first; everything else quieter. Clarity over decoration.
- **One warm accent and one blue; neutrals do the rest,** warmed slightly to suit the accent (not cold blue-grey). Colour only means something (live, next, warning).
- **From real equipment:** Live as a tally light (the one signature glow), Preview/Next in blue, as on broadcast switchers and stage gear.
- **Glass only on floating controls** (toolbar capsules, segmented controls, Previous/Next, popovers); content solid.
- **A backdrop from the church, never colour blobs:** a warm neutral (default), a heavily blurred picture of what is live, or the church's colours (from its logo).
- **Type does the hierarchy:** a small scale, weight before size, tabular figures for times and verse numbers; a typeface with character, bundled under the OFL (compare Inter, IBM Plex Sans, Public Sans, Atkinson Hyperlegible in the mockup).
- **Pro-tool density:** a 4/8 px grid, aligned edges, less padding; three corner sizes (6 buttons, 10 cards, 14 panels; capsules only for floating controls); thin borders, almost no shadow.
- **Real content and human wording;** visible focus; aligned numbers; consistent icon strokes or text labels.
- References: Dieter Rams ("less, but better"), Refactoring UI, Apple's HIG on Liquid Glass (controls, not content), Linear, Rauno Freiberg and Emil Kowalski for interaction detail.

## Motion and detail (after Emil Kowalski's principles)

- Short, ease-out motion (150–250 ms, `cubic-bezier(0.23, 1, 0.32, 1)`), transform and opacity only, interruptible; never slow or bouncy.
- Buttons press to 97%; popovers and menus grow from the control that opened them (scale 0.96 → 1 with a fade, 200 ms).
- Nothing animates for frequent or keyboard actions: going live, Next, Previous, item changes stay instant (and `tst_send_live_latency` keeps them under 50 ms).
- Nothing animates while a window opens; "reduce motion" turns all motion off.
- Restraint: soft borders, one radius per kind of element, focus rings always visible.
- In QML: shared `Motion.qml` (durations, easing as `Easing.Bezier`), `Behavior` only on hover and press states, popover enter/exit transitions, a global switch for reduce motion.

## Phase 4: polish and accessibility

**Status: done 2026-12-02** (branch `glass-finish`), except looking at real Windows PCs and Macs. Text on capsules, popovers and the bare backdrop checked at 4.5:1 in both modes (`tst_appearance::capsuleAndPopoverContrast`); focus rings with Tab on buttons, Show/Edit and menu lines, checked on glass by pixel (`tst_glass::focusRingOnGlass`), with Space still Next slide; Live/Next/OK hues and problem banners told apart (`stateColoursStandApart`); high contrast from the computer (Qt 6.10+, Windows high contrast, macOS Increase contrast) or Plan ▾ → Appearance → High contrast: solid surfaces, stronger borders, no glass; reduce motion likewise. Screenshots in CI per OS remain the existing Windows layout step.

- Contrast of text on glass checked against the lightest and darkest backdrop parts (a minimum tint opacity guarantees AA).
- Focus rings and keyboard navigation visible on glass; the red/orange/blue state colours (Live, Next, problems) unmistakable in both modes.
- High contrast: if the system asks for it, solid surfaces and stronger borders.
- Windows, macOS and Linux (GNOME and KDE, Wayland and X11) looked at by screenshot in CI; on a real Windows PC and Mac when available.

## Phase 5: tests, docs, release

- Tests: mode switching repaints and is remembered; System follows a change; glass off under the software renderer; the colour guard; screenshots per mode; `tst_send_live_latency` (Space to live under 50 ms) still passes with glass on.
- Docs: an Appearance section in the user guide, README screenshots in light and dark, `docs/decisions.md` (tokens, fallbacks), the mockups.
- Release as 0.3.0 (a visible change).

## Decisions (agreed 2026-12-02)

1. Default appearance: **System**: follows the computer's light/dark setting.
2. Glass: **off by default**; switched on in Settings.
3. Backdrop: **plain gradients** (never a blurred copy of the live slide).
4. Scope: the **main window and the scripture window** both get the new look (then the editor).
5. Mockup approved: **Dark glass** is the reference look (design/mockups/Appearance.html).
6. Warm accent: **Coral** (replaces orange).
7. Behind the glass: **warm neutral**.
8. Typeface: **Inter** (unchanged).

## Order and size

Phase 0 and 1 in one session (mostly mechanical, low risk); Phase 2 with the mockups; Phase 3 and 4 in one or two sessions; Phase 5 alongside. Each phase is merged only with all tests passing, and glass stays behind its switch until it is finished, so main can always run a service.
