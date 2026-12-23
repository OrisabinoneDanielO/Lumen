pragma Singleton
import QtQuick

// Operator UI colours, sizes and font: design/mockups/Main.html (Dark) and
// design/mockups/Appearance.html (Light, the neon green accent).
//
// Every colour the operator UI draws comes from here (tst_ui_colours fails on
// a colour written anywhere else in app/ui). Two kinds:
//  - UI tokens follow the appearance (mode: "system", "light" or "dark");
//    each is a binding to the active palette, so switching repaints at once.
//  - Slide tokens (slide*, near the end) stand for what the audience sees
//    (a slide's black, its white words) and never follow the appearance.
QtObject {
    id: theme

    // Bundled Inter (fonts/, SIL OFL 1.1). Loading any weight registers the
    // family; each loader adds one weight so Font.Medium/DemiBold/Bold are real.
    readonly property FontLoader interRegular: FontLoader { source: "fonts/Inter-Regular.ttf" }
    readonly property FontLoader interMedium: FontLoader { source: "fonts/Inter-Medium.ttf" }
    readonly property FontLoader interSemiBold: FontLoader { source: "fonts/Inter-SemiBold.ttf" }
    readonly property FontLoader interBold: FontLoader { source: "fonts/Inter-Bold.ttf" }
    readonly property string fontFamily: interRegular.status === FontLoader.Ready ? interRegular.name
                                                                                    : "sans-serif"

    // ---- Appearance ----
    // "system" follows the computer's light/dark setting (and its changes);
    // the window sets this from the saved choice (Plan ▾ → Appearance).
    property string mode: "system"
    // The computer's setting: Qt.styleHints.colorScheme (Qt 6.5+; 1 Light,
    // 2 Dark, 0 Unknown). Without it, or unknown, System means Dark.
    readonly property bool systemLight: Qt.styleHints !== undefined && Qt.styleHints.colorScheme !== undefined
                                        && Qt.styleHints.colorScheme === 1
    readonly property bool dark: mode === "dark" || (mode !== "light" && !systemLight)

    // ---- Glass (Plan ▾ → Appearance → Glass; off by default) ----
    // glassWanted is the operator's switch; glass is whether it is drawn: not
    // with the software renderer (no blur there) nor when the computer asks
    // for less transparency. The windows set these three.
    property bool glassWanted: false
    property bool softwareRenderer: false
    property bool reduceTransparency: false
    // High contrast (the computer's setting, or Plan ▾ → Appearance → High
    // contrast): solid surfaces, stronger borders, no glass.
    property bool highContrast: false
    // Frames got slow with glass on (app::FrameMonitor): off for the session.
    property bool slowFrames: false
    readonly property bool glass: glassWanted && !softwareRenderer && !reduceTransparency && !highContrast
                                  && !slowFrames
    // Why glass is not drawn although it is switched on: "renderer",
    // "transparency", "contrast", "slow" or "".
    readonly property string glassOffReason: !glassWanted ? "" : softwareRenderer ? "renderer"
                                             : reduceTransparency ? "transparency"
                                             : highContrast ? "contrast"
                                             : slowFrames ? "slow" : ""

    // Dark: today's look (design/mockups/Main.html), with the neon green accent and a red Live.
    readonly property var darkPalette: ({
        window: "#0F1115", panel: "#171A20", raised: "#1E222A", sunken: "#12151A",
        border: "#2B303A", selected: "#252B36", rowSelected: "#22304A",
        text: "#E9ECF1", textMuted: "#A3ACBA", textPlaceholder: "#5B6576", link: "#8DB4FF",
        chosenText: "#BFD3FF",
        accent: "#39FF88", accentText: "#5CFF9D", textOnAccent: "#06210F", accentLine: "#AA39FF88",
        live: "#39FF88", liveText: "#5CFF9D", textOnLive: "#06210F", liveLine: "#AA39FF88", // Live is the neon green too (2026-12-23)
        next: "#4C8DFF", nextText: "#4C8DFF", textOnNext: "#0F1115", nextTint: "#1A4C8DFF",
        ok: "#3DCB8A", unknown: "#5A6170",
        warnBackground: "#3A2629", warnBorder: "#7A3D3A", warnText: "#FFC2BA", warnHint: "#EBA49A",
        hoverVeil: "#1FFFFFFF", pressVeil: "#40000000",
        scrim: "#A6000000", scrimSoft: "#99000000", scrimDialog: "#9E050608",
        // Glass (design/mockups/Appearance.html, Dark glass): a warm-neutral
        // backdrop (two stops and three soft glows), the content panels'
        // tint (--content), the toolbar's (a little clearer), the rim
        // (--lg-rim-soft) and the top highlight (--glass-highlight).
        backdropTop: "#1E1A17", backdropBottom: "#0D0C0B",
        backdropGlowA: "#8C8A5A3A", backdropGlowB: "#73704038", backdropGlowC: "#664F4A3E",
        glassTint: "#9E10131A", glassBarTint: "#9914171F",
        glassStroke: "#29FFFFFF", glassHighlight: "#2EFFFFFF",
        // Toolbar capsules and other floating controls: clear glass (the
        // mockup's --lg-tint, warm neutral), a flat rim and a second, inner
        // line; popovers and menus: the same glass, more opaque; the chosen
        // part of a segmented capsule (Show/Edit).
        glassCapsuleTint: "#73262320", glassPopupTint: "#E014171F",
        glassInnerRim: "#14FFFFFF", glassSegmentOn: "#38FFFFFF",
        // The keyboard focus ring (2 px), seen on glass and on solid panels.
        focusRing: "#8DB4FF"
    })
    // Light: the warm neutrals of design/mockups/Appearance.html. The green
    // and red fills are chosen so the words on them pass WCAG AA
    // (docs/decisions.md, 2026-12-23).
    readonly property var lightPalette: ({
        window: "#F3F0EA", panel: "#FFFDF9", raised: "#F4F0E9", sunken: "#ECE7DE",
        border: "#DDD5C9", selected: "#EFE7DA", rowSelected: "#E4ECFB",
        text: "#1D1A16", textMuted: "#6A6358", textPlaceholder: "#9A9184", link: "#1D4ED8",
        chosenText: "#1E40AF",
        accent: "#137A35", accentText: "#166B38", textOnAccent: "#FFFFFF", accentLine: "#AA137A35",
        live: "#137A35", liveText: "#166B38", textOnLive: "#FFFFFF", liveLine: "#AA137A35",
        next: "#2563EB", nextText: "#1D4ED8", textOnNext: "#FFFFFF", nextTint: "#1A2563EB",
        ok: "#1F8A5B", unknown: "#8A8378",
        warnBackground: "#FFEDEA", warnBorder: "#F5B3AA", warnText: "#9E2A1D", warnHint: "#A8402F",
        hoverVeil: "#0D000000", pressVeil: "#1F000000",
        scrim: "#73000000", scrimSoft: "#66000000", scrimDialog: "#6B1D1A16",
        // Light glass: warm neutrals, white tints (--content 72%), a bright
        // rim and highlight.
        backdropTop: "#F6F1E9", backdropBottom: "#E8DFD2",
        backdropGlowA: "#8CFFC9A0", backdropGlowB: "#73F2C2B4", backdropGlowC: "#66E6D2AE",
        glassTint: "#B8FFFFFF", glassBarTint: "#A6FFFFFF",
        glassStroke: "#99FFFFFF", glassHighlight: "#E6FFFFFF",
        glassCapsuleTint: "#73FFFFFF", glassPopupTint: "#EBFFFDF9",
        glassInnerRim: "#80FFFFFF", glassSegmentOn: "#1F1D1A16",
        focusRing: "#1D4ED8"
    })
    // High contrast (Phase 4): the same palettes with solid, more separated
    // surfaces, stronger borders and plainer words. Glass is never drawn then.
    readonly property var darkContrastPalette: Object.assign({}, darkPalette, {
        window: "#05070A", panel: "#0E1014", raised: "#1B1F27", sunken: "#08090C",
        border: "#A3ACBA", selected: "#2C3442", rowSelected: "#203A66",
        text: "#FFFFFF", textMuted: "#D9DEE6", textPlaceholder: "#AEB6C3", link: "#A9C6FF",
        chosenText: "#FFFFFF", accentText: "#8CFFB8", liveText: "#8CFFB8", nextText: "#7FAEFF",
        hoverVeil: "#33FFFFFF", focusRing: "#FFD24A"
    })
    readonly property var lightContrastPalette: Object.assign({}, lightPalette, {
        window: "#FFFFFF", panel: "#FFFFFF", raised: "#F2EEE7", sunken: "#EAE5DC",
        border: "#4F483E", selected: "#E3D9C8", rowSelected: "#D3E1FA",
        text: "#000000", textMuted: "#3A352E", textPlaceholder: "#5E574C", link: "#1238B0",
        chosenText: "#0F2F8F", accentText: "#0B4F26", liveText: "#0B4F26", nextText: "#1238B0",
        hoverVeil: "#1A000000", focusRing: "#1238B0"
    })
    readonly property var active: highContrast ? (dark ? darkContrastPalette : lightContrastPalette)
                                               : (dark ? darkPalette : lightPalette)

    // Surfaces: the window behind everything (and popovers, inputs), panels,
    // raised controls, sunken wells.
    readonly property color window: active.window
    readonly property color panel: active.panel
    readonly property color raised: active.raised
    readonly property color sunken: active.sunken
    readonly property color border: active.border
    readonly property color selected: active.selected
    readonly property color rowSelected: active.rowSelected
    // Words.
    readonly property color text: active.text
    readonly property color textMuted: active.textMuted
    readonly property color textPlaceholder: active.textPlaceholder
    readonly property color link: active.link
    readonly property color chosenText: active.chosenText // a chosen chip or row (on rowSelected)

    // Accent: neon green (2026-12-23). accent fills (primary buttons, chosen
    // rows, toggles, sliders, the active tab, the logo); accentText is the
    // accent as words; textOnAccent is words on an accent fill.
    readonly property color accent: active.accent
    readonly property color accentText: active.accentText
    readonly property color textOnAccent: active.textOnAccent
    readonly property color accentLine: active.accentLine
    // Live: broadcast red, for what is on air (the LIVE label and frame,
    // Next slide, Go live) and for errors. liveText is it as words;
    // textOnLive is words on a live fill.
    readonly property color live: active.live
    readonly property color liveText: active.liveText
    readonly property color textOnLive: active.textOnLive
    readonly property color liveLine: active.liveLine
    // Next/Preview: blue.
    readonly property color next: active.next
    readonly property color nextText: active.nextText
    readonly property color textOnNext: active.textOnNext
    readonly property color nextTint: active.nextTint
    readonly property color ok: active.ok
    readonly property color unknown: active.unknown

    // Caution (Clear All, warnings), tinted with the accent.
    readonly property color warnBackground: active.warnBackground
    readonly property color warnBorder: active.warnBorder
    readonly property color warnText: active.warnText
    readonly property color warnHint: active.warnHint

    // Feedback veils over a control, and the dim behind a dialog.
    readonly property color hoverVeil: active.hoverVeil
    readonly property color pressVeil: active.pressVeil
    readonly property color scrim: active.scrim
    readonly property color scrimSoft: active.scrimSoft
    readonly property color scrimDialog: active.scrimDialog

    // Glass (only drawn while glass is true; see GlassBackdrop, GlassPanel).
    readonly property color backdropTop: active.backdropTop
    readonly property color backdropBottom: active.backdropBottom
    readonly property color backdropGlowA: active.backdropGlowA
    readonly property color backdropGlowB: active.backdropGlowB
    readonly property color backdropGlowC: active.backdropGlowC
    readonly property color glassTint: active.glassTint
    readonly property color glassBarTint: active.glassBarTint
    readonly property color glassStroke: active.glassStroke
    readonly property color glassHighlight: active.glassHighlight
    readonly property color glassCapsuleTint: active.glassCapsuleTint
    readonly property color glassPopupTint: active.glassPopupTint
    readonly property color glassInnerRim: active.glassInnerRim
    readonly property color glassSegmentOn: active.glassSegmentOn
    readonly property color focusRing: active.focusRing
    readonly property int focusRingWidth: 2
    // A panel's own fill: its colour, or clear over glass (GlassPanel draws
    // the tint behind it).
    readonly property color panelFill: glass ? clear : panel
    // A popover's or menu's own fill and edge: solid, or clear over its
    // glass (GlassPopup).
    readonly property color popupFill: glass ? clear : window
    readonly property color popupStroke: glass ? clear : border
    readonly property color clear: "transparent"
    readonly property int glassRadius: 18 // panels (the plan's 14-18; the mockup's capsules are rounder)
    readonly property int glassGap: 8     // between panels and around the window's edge
    readonly property int glassPopupRadius: 16 // popovers and menus with glass

    // Banners over the Preview/Live frames (which show the slide's own
    // colours), so the same in both modes.
    readonly property color problemBanner: "#6E1414"
    readonly property color remoteBanner: "#CC17325A"
    readonly property color remoteProblemBanner: "#CCB3261E"
    readonly property color textOnBanner: "#FFFFFF"

    // ---- Slides: what the audience sees; never follows the appearance ----
    readonly property color slideBackground: "#000000"
    readonly property color slideText: "#FFFFFF"
    readonly property color slideTextOutline: "#000000"
    readonly property color slideEmptyText: "#80FFFFFF"
    readonly property color slideCaption: "#A3ACBA"       // operator words drawn on a slide picture
    readonly property color slideGuide: "#40FFFFFF"       // the editor's title-safe area
    readonly property color slideGuideStrong: "#55FFFFFF" // the theme editor's safe area
    readonly property color slideHandle: "#30FFFFFF"      // an element not chosen in the editor
    readonly property color slideShapeFill: "#39FF88"     // a new shape's fill (a slide colour)
    readonly property color slideThemeSwatch: "#14213D"   // "Theme's" background in the song words picker
    // Feedback drawn over a slide picture.
    readonly property color slideHoverVeil: "#14FFFFFF"
    readonly property color slidePressVeil: "#33000000"
    readonly property color slideButton: "#B3000000"      // the pencil on a slide card
    readonly property color textOnSlideButton: "#FFFFFF"
    // The Black button shows the output's black, in both modes.
    readonly property color blackButton: "#000000"
    readonly property color textOnBlackButton: "#E9ECF1"
    readonly property color hintOnBlackButton: "#A3ACBA"

    // ---- Sizes shared by every control (docs/decisions.md, UI consistency pass) ----
    // Spacing grid: 4 and 8 (and their multiples). Control heights: small
    // (inside lists and popovers), normal (the toolbar, most buttons) and
    // large (Previous/Next and other buttons pressed in a hurry).
    readonly property int space1: 4
    readonly property int space2: 8
    readonly property int space3: 12
    readonly property int space4: 16
    readonly property int controlSmall: 28
    readonly property int controlNormal: 32
    readonly property int controlLarge: 44
    readonly property int controlRadius: 8     // buttons, inputs and rows
    readonly property int controlPadding: 12   // across a button, each side
    // Type scale: title (names, the app), section (upper-case group labels),
    // body (words), caption (hints, notes, small controls).
    readonly property int fontTitle: 16
    readonly property int fontSection: 11
    readonly property int fontBody: 13
    readonly property int fontCaption: 12
    // Popovers: two widths (a form or list; a wider one with a picture or a
    // table), the space inside their edge, and the room they never use up
    // at the window's bottom.
    readonly property int popoverNarrow: 420
    readonly property int popoverWide: 520
    readonly property int popoverPadding: 12
    readonly property int popoverGap: 8

    readonly property int planWidth: 280
    readonly property int previewWidth: 360
    readonly property int libraryHeight: 230
    readonly property int slideMinWidth: 200
}
