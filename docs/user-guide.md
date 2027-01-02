# Lumen Presenter user guide

How to use each part of Lumen. For building and contributing, see the [README](../README.md) and [CONTRIBUTING](../CONTRIBUTING.md).

## Installing

- **Windows:** run the `.msi`. Lumen Presenter is added to the Start menu and the desktop. The installer is not signed yet: if SmartScreen stops it, choose **More info → Run anyway**.
- **macOS:** open the `.dmg` and drag Lumen Presenter to Applications. It is not notarised yet, so the first time macOS blocks it: on macOS 15 or newer, open **System Settings → Privacy & Security** and click **Open Anyway**; on older versions, right-click the app and choose **Open**.
- **Linux:** the AppImage runs on any distribution (make it executable and double-click it). There are also a Flatpak, a `.deb` for Debian 13 and Ubuntu 25.04 or newer, and an `.rpm` for Fedora.

Step-by-step instructions for each system are in the [README](../README.md#install). Everything Lumen needs is included, the Bibles too, and it never needs the internet. To check an installation, run `lumen --check-install` (on Windows, `lumen.exe --check-install > check.txt`); every line should start with `ok`.

## Appearance

**Plan ▾ → Appearance…** chooses how Lumen's own windows look (the slides on the screens never change):

- **System** (the default) follows the computer's light or dark setting; **Light** and **Dark** keep one.
- **Glass** (off at first): the panels float as frosted glass over a calm, flat backdrop, and the toolbar's groups, Show/Edit, the tile sizes and Previous/Next become capsules. Preview, Live and the slides stay solid. Lumen turns glass off by itself, and says why here, when the computer only has basic graphics, when Windows' transparency effects or macOS's Reduce transparency are off, when high contrast is on, or when the computer is slow to draw it.
- **Reduce motion** (as the computer, On or Off): buttons and menus then appear without any movement. Going live, Next and Previous never animate.
- **High contrast**: solid panels, stronger borders and darker text.

The highlight colour and **Live** are neon green (a deeper green in Light mode). Warnings, errors and Clear All stay red, so a problem never looks like "OK".

## Show and Edit

**Show** runs the service. **Edit** is for designing: slides with text, pictures, shapes, clocks and countdowns; a song's arrangement (the order its parts play); a slide's own background and transition; the item's theme. Nothing done in Edit reaches the screens. To type or paste a song's words, use **New song…** or **Edit words…** on the Songs tab instead.

## Starting

Start Lumen from the Start menu, Applications or your desktop's app list (or `lumen` in a terminal). The first time, the library is empty: import songs (from files or another program), add media and decks, and make a plan for the service. The bundled Bibles are there from the start.

## The window

**Plan ▾ → Language…** shows the window in English, French, Spanish or Portuguese; it changes at once. Lumen starts in your computer's language when it has it. Yoruba, Igbo, Hausa and Swahili are waiting for translators (see `i18n/README.md`).

Clicking outside an open menu or panel closes it, and that click does nothing else, so a stray click never changes the screen; the toolbar (Clear, Logo, Black) always acts at once. Drag the borders between the service plan, the slides, the Preview and Live column and the library to give each the room you want; double-click a border for the default. On smaller windows the toolbar shortens its labels (the F-key shortcuts still work), and Preview, Live and the Previous / Next buttons always stay in view; the layers and controls below them scroll.

The default layout is **Classic**, as in EasyWorship: the service plan, the slides and Live on top, and the library underneath. The song list has Title, Author, Copyright and Key columns (click one to sort), a sidebar of songs and collections (collections as a tree with song counts), "N of M songs", a **+** and a **⋯** menu, and right-click. Clicking a song, picture or presentation shows it in **Preview** at the bottom right without touching Live; **Go live** sends it at the slide shown. Live says "Slide N of M" or "Nothing live", what Space sends next, and has Transition, A−, A+ and Message in one row. A volume slider sets the sound of what is live. **Standard**, **Live focus** and **Compact** are still in the Layout menu; panels can be hidden and layouts saved.

**Right-click menus.** Right-click (or press the Menu key or **Shift+F10** on the chosen item) for the actions on a plan item, slide, song, picture or video, presentation, verse, bookmark or recent passage, theme, prop, timer, cue, projector, playlist and track, message or screen set. Arrows move, Enter chooses, Escape or a click elsewhere closes. Removing from a menu takes two clicks ("Sure?"), except Remove from plan.

**Plan ▾ → Settings…** is the page for options: **Moving video in Preview and Live** (turn it off on a slow computer), **Audio player**, **Automatic backups** and **Show advanced options** (experimental settings, applied the next time Lumen starts). On a brand-new install a short welcome page is shown once; it is not shown when upgrading.

**Live camera over the slides** is in the **Camera ▾** menu of the library and is off until you turn it on. Words over a picture or video that would be hard to read can get a thick outline and a shadow; set it per theme.

## Check before the service

**Plan ▾ → Check before the service…** looks at the whole show in one list: whether the outputs are on and on their screens, whether the output program is answering, files missing from the plan, songs without slides and passages not found, fonts not installed, whether video is decoded by the graphics card, free disk space and how old the last backup is. Each row is marked ✓ (fine), ⚠ (look at it) or ✗ (will not work) and says how to fix it. Clicking a row about a plan item selects that item. **Check again** runs it again after you fix something.

## When a video cannot be played

If the output cannot play a video (the file was moved, or its format is not supported), a red bar on **Live** names it and says why, while the audience sees what is under it. A video in **Preview** that cannot be opened is flagged there before it goes live.

## Transitions

The **Transition** box under Previous and Next chooses how slides and full-screen media change, at Fast, Normal or Slow speed (0.3, 0.6 or 1 second). It starts as Fade at Normal speed, and the choice is remembered.

- **Cut**: at once.
- **Fade**: the old fades into the new.
- **Dip to black** / **Dip to white**: the picture fades to black (or white) by halfway, then the new fades up out of it. The background goes with it; props and messages stay up.
- **Push from right**, **Push from left**, **Push up** (from below), **Push down** (from above): the new slide slides in and pushes the old out the other side.
- **Wipe left to right**, **Wipe right to left**, **Wipe up**, **Wipe down**: a straight edge moves across, uncovering the new over the old.
- **Zoom**: the new grows in as the old fades. **Zoom out**: the old shrinks and fades away, showing the new.
- **Slide over**: the new slides in from the right over the old, which stays put (words fade out under it so two sets of words do not mix).

They only move, scale, clip and fade the picture, so they run smoothly even on a modest PC with built-in graphics.

A slide can have its own transition (Edit, **Slide transition**: Cut or Fade), used whenever that slide goes live. **Live panel's choice** means the Transition box's choice.

## Screens

The first time Lumen starts with more than one screen connected (and whenever a new screen is plugged in), each screen shows its number, name and role in large type, and the **Screens** panel opens:

- The screen with the operator window is marked **this screen**.
- For each other screen choose **Main output** (the audience), **Stage** (the stage display: current and next slide, clock, timers and messages) or **Not used**. Each role goes to one screen; giving it to another screen takes it from the first.
- The outputs move as you choose. Giving a screen the Stage role turns the stage display on; taking it away turns it off.
- **Done** closes the panel. Lumen remembers the roles for this set of screens and puts the outputs back on them at the next start without asking.

Open it again any time with **Plan ▾ → Screens…**.

### Large TVs

Lumen draws each output at the screen's own pixels, also on a 4K TV that Windows scales by 150% or 200%, so text stays sharp at any size. For the clearest picture on a TV:

- **Turn off overscan on the TV.** Many TVs enlarge an HDMI picture slightly and cut off its edges, which also softens it. In the TV's picture settings choose **Just Scan** (LG), **Screen Fit** or **Fit to Screen** (Samsung), **Full Pixel** or **Full** (Sony), **Dot by Dot** (Sharp), or set **Picture size**/**Aspect ratio** to **Original**/**1:1**. Setting the TV's input to **PC** or **Game** mode often does the same and turns off sharpening.
- **Use the TV's own resolution** (Windows: Settings → System → Display → Display resolution: the one marked *Recommended*, usually 3840 × 2160 or 1920 × 1080).
- If the TV cannot turn overscan off, use **Overscan margin** in the Screens panel (under each screen, − and +, 0 to 5% of each side). The whole slide moves in by that much and is laid out again in the smaller area, so it stays sharp; the border is black. It is remembered for that screen and is 0 by default.
- Viewing distance: a 55" TV shows song lyrics at the default sizes comfortably to about 8–10 m. Further back, use a larger screen or a projector, or make the text bigger (**Text size** in Preview, or the theme's **Largest size**). Text never shrinks below about 2% of the screen's height to fit.

Lumen checks where each output really is. Some desktops (Linux on Wayland, such as GNOME and KDE) decide for themselves where a window goes; if an output is not on the screen it was given, the Live frame and the Screens panel say so, and on Wayland the Screens panel offers **Place outputs through XWayland**, which lets Lumen put each output on its screen (the outputs restart once to take it).

## Updates

Lumen never looks for updates or installs anything unless you ask. **Plan ▾ → Check for updates…** asks GitHub, where Lumen is published, whether a newer version exists; if there is one, **Download** opens its page in your browser, and you install it as you installed Lumen (your library is kept). Turn on **Check when Lumen starts** to check once a little after each start; the Plan menu then says when a newer version is available. A check sends nothing about you or the computer. If something goes wrong, **Plan ▾ → Check for updates… → Copy diagnostics** saves a report (graphics, display scaling, whether video is decoded by the graphics card) to send with a problem report.

## The audience output

The audience output runs in its own process, `lumen-render`, so a crash in the operator UI never freezes the screen. It starts with the app, fullscreen on the screen chosen in **Screens** (at first, the first screen that is not the operator's); with one screen it opens as a window. `--render-option=--screen=N` overrides the choice. Click **Main** in the toolbar to turn it off or on (remembered), or start with `--no-output`.

## Running a service

**Auto** above the slides of an announcement deck or slides item (Off, 5 s, 8 s, 10 s, 15 s or 30 s) moves to the next slide on its own once it is live, round and round, until you clear it or send something else; you can pick other items meanwhile. It is kept with the item. In Show mode, click a slide to send it live, or use the keyboard: Space or → next slide, ← previous, Page Down/Up next/previous plan item, F1–F5 clear background/slide/props/messages/all, F6 Logo, F7 Black, C/B/P/E/T jump to Chorus/Bridge/Pre-chorus/Ending/Tag, V then a number for a verse, 1–9 for a section. Edit mode (the slide editor; set `editor/enabled` to false to hide it) edits a draft of the selected item and nothing is stored or shown until **Save**. Slides presentations take text boxes, shapes, pictures, videos, clocks and countdowns, dragged into place on the canvas and styled on the right, with a background picture or motion loop and a transition per slide; **New slides** makes a new presentation in the plan. Songs are edited as lyrics: a blank line starts a slide, a line like [Verse 2] starts a group, and chords go inline before their syllable, `[G]Amazing [C]grace` (the audience never sees them). Imported songs keep their chords: inline, written on the line above the words, or in OpenLyrics. **Slide size** (2 lines, 4 lines or **Fit screen**) says how much goes on a slide, and **Auto-split slides** re-splits every group by it into even slides; Fit screen puts as many lines on a slide as the song theme shows at a size the back of the room can read, shared evenly (5 lines: 3 + 2). Saving and new imports follow it too (setting `songs/linesPerSlide`: 2, 4, or 0 for Fit screen). **Second language…** (Songs tab) pairs a song with the same song in another language (Amazing Grace with *Oore-ọfẹ iyanu*): every slide then shows its lines with the matching lines of the other language under them, smaller and in the theme's footer colour, parts matched by name (Verse 1 with Verse 1), slide by slide; **On its own** undoes it. **Find & replace…** (Songs tab) finds words in every song's lyrics (whole words and matching case if wanted), lists the songs with how often and where, and replaces them in the songs left ticked; chords stay in place, and plans show the new words at once. **Edit arrangement** shows the play order: add a group again (a chorus after every verse), move groups earlier or later, remove them, or go back to **As written**; Save keeps the order, and changing the lyrics later keeps it too.

## Songs

Every library starts with about 1,200 free hymns and songs, with chords, in English and eight other languages (public domain or Creative Commons, from WorshipCommons and the OpenLP collection; see `songs/README.md`). Delete any you do not want. **Import songs…** or **Import folder…** in the library reads plain-text lyrics (`.txt`, with or without `Verse 1`/`Chorus` headers) and OpenLyrics (`.xml`). Sections are split into slides of 2 lines (setting `songs/linesPerSlide`; a `---` line forces a break). Search matches the start of words in titles, authors, CCLI numbers and lyrics, ignoring case and accents. Click a song to show it, then **Add to plan**.

**Remove song…** (right-click the song, or **⋯**; click twice) takes it out of the library, its collections, search and every plan it is in. The Delete key on the song you last clicked asks the same (Delete again, or Enter, removes it). **Undo** in the bar at the bottom, or Ctrl+Z, puts it all back for 10 seconds. The screen never changes: a removed song that is live stays up, and Space carries on through it until you send something else. Not in Edit mode.

### Typing in a song

**New song…** (Songs tab) opens the song words window: type or paste the words on the left and Lumen shows how it reads them as you go. Leave a blank line between parts; a line such as `Verse 2`, `[Chorus]`, `V3:` or `Bridge` names the part under it (or click **+ Verse**, **+ Chorus**… with the cursor in the part). A part with no name becomes the next verse, and words written out again become the chorus. A name on its own (`Chorus`) plays that part again without typing it out; the same name with different words becomes a new part (`Chorus 2`). The strip beside the words shows each part's name and colour and its slide numbers, in the order the song plays (a repeated chorus keeps counting); a part too long for one slide is shared over more (**2 slides**), and `---` (**Break slide here**) chooses where. Chords in `[G]brackets` or on a line above are kept for the stage display. On the right, the slide the cursor is in is drawn in the song's theme and background, with the credit line on the first and last slide; **Slides** shows them all in play order. **Slide size** is 2 lines, 4 lines or **Fit screen**. The font, size, bold, italic, alignment and background chosen here are this song's own (other songs keep the theme's look); **Use theme look** goes back. Fill in the title (needed), author, copyright and CCLI number, then **Add song** (Ctrl+Enter); tick **Add to the plan after the selected item** to put it in the plan too. Esc closes without saving.

**Edit words…** (Songs tab, or right-click a song in the plan) opens a song's words the same way. With **Apply changes to items in plan** ticked, the open plan shows the new words; unticked, the plan keeps the old words and only the library song changes. Boxes, pictures and timing on slides are still made in Edit mode.

## Scripture

Press **Ctrl+B** (Cmd+B on macOS): Scripture opens in a window of its own beside the operator window, and stays open, so you can keep working and look up one passage after another. The reference has three parts that stay put: **book**, **chapter** and **verse(s)**. Type the start of a book and its name fills in (`j` gives John, the rest highlighted so you can keep typing; `ps` Psalms, `1 c` 1 Corinthians); **Space** (or → or Tab) moves on to the chapter, then to the verse; type a range like `16-18` there. The passage shows as you type, cut into slides. **←** goes back a part at a time and **↑** to the book, each highlighted so typing replaces it, so the next passage is just a few keys away. **Enter** puts it in **Preview** (the **Preview** button); **Shift+Enter**, **Enter** again, or **Show live** puts it on the screen; a book alone with Enter is its first verse. Typing quickly in one go (`jn 3 16-18`) works too. **Find words** finds verses by what they say, in the chosen translation: every word you type, anywhere in the verse (`love one another`), or a phrase in quotes (`"in the beginning"`), ignoring accents and tone marks (`olorun` finds Ọlọ́run). Click a verse found to put it in the reference; double-click to show it now. **Side by side with** puts a second translation beside the first on each slide (English and Yoruba, say), each with its own reference directly under it. **Copyright line: Hide** leaves the copyright off the slides for public-domain Bibles (WEB, KJV, BSB, ASV, LSG, RV1909); the CC BY-SA Bibles (Yoruba, Hausa, Igbo, Swahili) keep a short credit ("Yorùbá © Biblica, CC BY-SA 4.0") on the first slide of each passage, because their licence asks for credit. **Verses per slide** is 1, 2 or **Fit to slide** (as many as fit at a readable size); **Reference** puts the reference below the text, above it, or the text and reference in the **Lower third** of the screen, leaving the picture above for a stream or camera. **Add to plan** keeps these choices.

**Moving through a passage.** The list on the left is the passage's slides (`1 · v16`, `2 · v17`, or `v17–18` with two verses a slide). **Click** a slide to look at it (if the passage is already in Preview or live, Preview moves there too); **double-click** it to put it on the screen. The slide on the screen has a green outline and the one Next will show a blue one. **‹ ›** under the preview page through the slides. While the passage is live, **‹ Previous** and **Next ›** at the bottom (or **Page Up** and **Page Down**) step it, exactly as Previous and Next in the main window or on the phone remote do, and the highlight follows. The line under the reference says where things stand, for example `John 3:16–18 · 3 slides · Live: slide 2 (v17)`. **Keep reading** (off unless you turn it on) lets Next on the last slide go on to the following verse, added as one more slide. 44 free Bibles are bundled: 15 English (WEB, KJV, BSB, ASV, Basic English, Darby, Douay-Rheims, Geneva, Young's Literal, Webster, Revised Version, Majority Standard, LSV, ULB, Free Bible Version); Yoruba, Hausa, Igbo, Twi (Akuapem and Asante), Ewe, Swahili (two), Lingala, Luganda, Chichewa, Shona, Kikuyu, Dholuo and Ndebele; French (two), Spanish, Portuguese, German, Italian, Dutch, Russian, Chinese (simplified and traditional), Korean, Vietnamese, Hindi and Malayalam. See `bibles/README.md` for their licences. Eight show as buttons (the one chosen and those used lately); the one chosen is still chosen the next time Lumen starts; **All translations** lists every one by language, with a filter. The build imports them into `bibles.db`. Your own Bibles can be added with **+ Add from folder…** or **+ Add from file…**: USFM, USFX, Zefania XML, OpenSong XML (any file ending, such as `.xmm`) and OpenLP CSV (`books.csv` with `verses.csv`; pick either file or their folder), so Bibles from OpenLP, OpenSong and EasyWorship exports come across. Check that you may use a Bible before showing it in public.

**Other verses, bookmarks and recent passages.** Above the slides, two buttons name the verse before and after the passage (`◀ John 3:15`, `John 3:19 ▶`). They show that one verse **instead of** the passage (to move within the passage, use its slides or Next); once a passage has been sent to the screen with Show live, they put the new verse on the screen too. **☆ Bookmark** keeps the passage (set up the sermon's readings before the service; right-click a bookmark to show it, add it to the plan or remove it). The last passages shown, previewed or added to the plan are under **Recent**. Both are kept between runs.

## Themes

**Library > Themes** edits the look of songs, scripture and lower thirds with a live preview. Each theme shows what it is **For** (Songs, Scripture or Lower thirds); each kind has a default theme, used by every item of that kind without a theme of its own.

- **Words:** font, **Bold**, **Italic**, **ALL CAPS** (the words are shown in capitals and fitted that way; the song keeps its words as typed), largest and smallest size, **Line spacing**, colour, alignment, position, outline, shadow and margins.
- **Looks over pictures and video:** one press sets several things at once, so words stay clear over a busy picture. **Like EasyWorship** (a thick black outline and a small dark shadow; new libraries start with it for songs and scripture), **Soft shadow** (a wide faint shadow all round), **Box behind lines** (a see-through dark box behind each line), **Dim the video** (the picture darkened behind the words only, never the whole screen), **Blur the video** (that part of the picture blurred and a little darker; on a PC without graphics effects it is darkened instead) and **Off** (the words exactly as chosen, nothing added). **More…** shows the fine settings: shadow distance, blur and strength, outline strength, box strength and how much to dim. Tick **Show over a busy picture** under the preview to try a look on a hard background; it is only for the preview.
- **Slides you design** in the slide editor get the same help over a picture or video (an outline and a shadow). To draw some words exactly as designed, select them and set **Keep readable** to **Off**.
- **Background:** **None** (black, or the background already on screen), a colour, or a picture or motion video from the media library (click its thumbnail; **From a file…** imports one first). Changing anything else in the theme keeps the picture or video.
- **Reference / credits line** (a song's title, author and copyright; a passage's reference): below or above the words, or off; **Right by the words** or **At the edge of the screen**; its size and colour. Scripture always has the reference right by the verse.

The preview draws the theme over its background (a video shows its first picture). **Words to try it with** shows it with the built-in sample, the first slide of a song in the plan, or a short or longer verse. **Save** updates every item that uses the theme; leaving with unsaved changes asks first. **New theme** starts a theme in the built-in look for the kind of the theme chosen (change **For** to make it a scripture or lower third theme), **Duplicate theme** copies the one chosen, and **Delete theme…** removes it after asking: songs and items that used it go back to the default theme. Deleting a default theme makes another theme of that kind the default; the only theme of a kind cannot be deleted. A default theme stays with its kind; **Make default** makes another theme the default for its kind.

Text shrinks to fit the theme's safe area and long passages split across slides. The output uses the bundled Noto Sans and Noto Serif fonts (SIL OFL 1.1, `core/fonts/OFL.txt`), which cover Yoruba, Igbo and Hausa letters and tone marks.

## Songs from other software

Songs typed in a word processor import too: Word (`.docx`, and old `.doc` when LibreOffice is installed), LibreOffice (`.odt`) and RTF (`.rtf`, from WordPad or Pages), with their parts recognised as people type them (`VERSE ONE`, `Chorus x2`, `(Repeat Chorus)`, `Verse 1: Amazing grace…`); one song imported opens in the editor to check its parts. **Import songs…** (or **Import folder…**) also reads an OpenLP library (`songs.sqlite`), an EasyWorship 6/7 library (`Songs.db` with `SongWords.db` beside it, in EasyWorship's `Databases/Data` folder) and ProPresenter 5, 6 and 7 documents (`.pro5`, `.pro6`, `.pro`), with their sections, order, authors, copyright and CCLI numbers (a ProPresenter presentation that is not a song comes in as one too, so pick the songs or the songs' folder).

**Moving from EasyWorship:** on the computer with EasyWorship, press **From EasyWorship…** (in the **+** menu in Classic) and choose the library listed; it is found in `C:\Users\Public\Documents\Softouch`. On a Mac or Linux PC, copy that `Softouch` folder across and press **Choose folder…**. **Moving from ProPresenter:** use **Import folder…** on ProPresenter's library folder (usually `Documents/ProPresenter/Libraries`).

After moving a library over from another program, or an import where something failed (and whenever you click the summary above the library), a report says how many were added, how many were already in the library (same title with the same first line or the same words; not added again) and which could not be imported and why; click it to close. Song files from other programs are read too, found by their extension or what they start with: OpenSong (`.xml`, with its `aka` second title, verse order and `---` slide breaks), CCLI SongSelect files (`.usr`, and the `.txt` export with its `CCLI Song #` line), SongBeamer (`.sng`), ZionWorx (a `.csv` export, one song per row), VideoPsalm (`.json`, any number of songs) and Words of Worship (`.wow-song`, `.wsg`). Each keeps its title, authors, copyright, CCLI number, sections and play order; old Windows files (Windows-1252) and UTF-8 or UTF-16 files are both read, and a damaged file is reported without stopping the rest. SongShow Plus, PowerSong, Lyrix and SongPro files are not read yet. The file layouts follow the OpenLP project's importers (GPL-3). SongSelect import waits for the CCLI partner agreement.

## Media


**One background for every song, another for every passage:** pick a picture or video in the Media tab and press **For all songs** or **For all scriptures**. A song with a background of its own keeps it. A picture dropped on a passage from the Scripture window (in Preview) also becomes the background of every passage. To go back to none, choose **None** for the background in that theme (Themes tab).
The **Media** tab in the library imports videos (`.mp4`, `.mov`, `.webm`, `.mkv` and more) and pictures. Each gets a thumbnail; videos of a minute or less are marked as loops. Click a card to put it in **Preview**; double-click it to put it on the screen at once (a video starts playing; Clear Slide or F2 stops it). Items in the service plan and songs in the library work the same way: a click shows them, a double-click sends the first slide live. Audio files (`.mp3`, `.wav`, `.m4a`, `.ogg`, `.flac` and more) import the same way, for background music or a track: sent live, they play beside the slides without changing what is on the screen (Play once or Loop, as for videos), and the **Audio** row under Layers shows what plays, with **Stop**; Clear All (F5) stops it too. Only the main output plays sound. **Use as logo** makes the selected picture or video the **Logo** (F6) instead of Lumen's own (a video loops, silent); it is kept for next time, and **Reset logo** goes back. **Remove**, then **Sure?**, takes a video or picture out of the library and out of any plan that uses it; the file itself stays on your disk. Pointing at a video card opens it on the output ahead of time, so it starts without a pause. Above the slides, **Play once** (stops on the last frame) or **Loop** (until cleared) is kept with each video; a video that is playing takes the choice at once. **Start** and **End** beside them (`1:05`, or seconds) trim the video: it starts there and stops, or loops back, at the end; they are kept with the video too. While a video is on the screen, the Live column has **Pause** / **Play** and a bar showing where it is: click or drag along it to jump. Videos are decoded in the render process with hardware decoding where the system offers it. The video in Preview is opened ahead of time, so it starts at once when it goes live.

## Presentations

The **Presentations** tab imports PowerPoint (`.pptx`, `.ppt`, `.odp`) and PDF files as picture slides, one per slide, in show order (hidden slides are left out). PowerPoint files are converted by PowerPoint (Windows) or LibreOffice when one is installed, so they look exactly as designed; without either, Lumen draws `.pptx` slides itself (backgrounds, pictures, shapes and text, but not charts, tables or effects) and the import report says so. For Keynote, export to PDF first. Optional: install LibreOffice (`sudo dnf install libreoffice-impress`) for exact PowerPoint slides.

## Song usage for your CCLI report

Every song shown live is counted, once a day, on this computer only (songs shown from the library count too). **Plan ▾ → Song usage (CCLI)…** saves the last 3, 6 or 12 months, or everything, as a spreadsheet (`.csv`): title, author, CCLI song number, copyright, times used, and the first and last date. Lumen sends nothing anywhere; you submit the report to CCLI yourself.

## Plans and backups

**Plan ▾ → Print…** makes a PDF of the open plan, which then opens in your PDF viewer to print (or keep): the **Order of service** (items, keys, notes, headers), **Lyrics** (each song's sections once, with its order, and each scripture passage) or **Chord charts** (songs with chords above the words). The **Plan** menu above the service plan makes, opens, renames and duplicates plans, adds headers, and exports or imports a plan as a `.lumen` file (the plan, its slides and its media in one file, for the booth PC or another church). Drag a song, video, picture or presentation from the library onto the plan to put it there (a line shows where it will go), and drag plan items up or down to reorder them; **+ Add** opens the library tab for songs, media or presentations, the scripture window, or a new header. Right-click an item to show or preview it, move it, add notes or remove it. Everything is saved as you go; the open plan and item are remembered every 30 seconds, so Lumen reopens where you were after a crash. Plan lengths show with the total and the time the service ends.

Backups are made on a schedule, in `backups` beside the library. In **Plan ▾ → Settings…**, **Automatic backups** cycles Weekly (the default), Daily and Off; the last 8 automatic backups are kept. **Back up now** makes one at once. **Also copy backups to a folder…** adds a second place (a USB stick or a shared drive; **Stop copying backups to that folder** ends it), and **Include media files in backups** also copies pictures and videos (it uses more space). **Restore from a backup…** puts one back: Lumen restarts with that library and keeps the current one beside it.

### Audio player

**Plan ▾ → Settings… → Audio player** (music before and after the service) shows an **AUDIO** strip with Previous, Play/Pause and Next, the track and a seek bar (click or drag to jump), a volume slider, **Shuffle**, **Repeat** (off, all or one), **Fade out** (3 seconds) and the sound output to use. It keeps playing while slides change. **Playlist ▾** opens the **PLAYLISTS** panel: **New**, **Rename** and **Delete** playlists, and under **TRACKS** **Add music…** or drop audio files, drag a track to reorder it and remove it; each track shows its length.

## Timers and messages

**Timers** in the toolbar starts, pauses and resets countdowns (for a set time, to a time of day, or to a date and time) and count-up clocks. Only countdowns for a set time and count-up clocks have **Start**, **Pause** and **Reset**; a countdown to a time of day or a date always counts. **On stage display** shows one on the stage display, the screen facing the pastor and band (**Off the stage display** takes it off); that never reaches the audience screen. For the audience, **Show in a corner…** opens Props on the **Corner countdown** form with that timer chosen (see Corner countdown below), and **Countdown slide before the service** makes a full-screen countdown slide. When adding a timer, the line under the mode buttons says what each one does, and the box asks for minutes, a time of day or (Until a date) a date. The output counts on its own clock, so a timer keeps time even if the operator window stops. **Alert queue** in the Message popover shows alerts one after another over the slides and video: add them with **Add to queue**, choose how many times each **Repeat**s and how long to **Show for**, and **Clear queue** to stop. **Message** puts a line of text in the banner over the slides and keeps recent ones a click away; pick a template ("Parent of {number}, please come to the nursery"), fill in its fields and show it, standing still (**Still**) or scrolling across (**Scroll**). Clear Msg (F4) takes it down.

**Look** in the Message popover chooses how messages look, and Lumen keeps the choice for next time:

- **Place**: **Top** or **Bottom** of the screen.
- **Size**: **S**, **M** or **L** (the same share of the screen on a 16:9 TV or a 4:3 or 5:4 projector).
- **Text** and **Background**: the colour of the words and of the banner behind them (**Default** goes back to white words on black).
- **See-through**: how solid the banner is: **Solid**, **75%**, **50%**, **25%** or **None** (words only), so a picture or video behind shows through.
- **Scroll speed**: **Slow**, **Normal** or **Fast** for a scrolling message (the same speed on any screen size).

A message already on the screen keeps its look until you show it again. Props under a message's banner (a lower third under a large message at the bottom, a corner countdown under one at the top) step aside while it is up; the message itself always shows.

## Props


**Props** in the toolbar keeps lower thirds (a name and a title), centre texts (below), corner pictures (a church logo in a corner; not the full-screen **Logo**, F6) and corner countdowns (below). Each one in the list has **Show** / **Hide** (a click on the row does the same), **Edit** and **Remove**; **ON AIR** marks those up now.

**Edit** opens everything about a prop, in this order, and a change shows at once if it is up: its **words** (a lower third's name and title, a centre text's topic and text, a corner countdown's heading; Enter or clicking elsewhere keeps them), where it sits (**Side** for a lower third, **Corner** for a corner picture or countdown, **Place** for a centre text), **Size** (**S**, **M**, **L**, for every prop, corner pictures too), then a corner countdown's **Timer**, a lower third's **Logo** or a corner picture's or countdown's **Picture**, then its colours and **See-through**.

To move or resize a prop by hand:

- **Move & resize**, at the top of the Props popover, closes it and draws the props over the **Preview** frame: drag one to move it, drag its corner to resize it, then press **Done** (**Reset** puts the chosen prop back in its preset place; **Cancel** or Escape changes nothing). Later, **Preset place** in the prop's **Edit** panel does the same as Reset.
- **Size %**, in a prop's **Edit** panel, is a slider for sizes between and beyond S, M and L: 50 to 200%, in steps of 10.
- **Never move aside**, in the same panel, keeps the prop where it is and at its size. Otherwise a prop may shrink or step aside so that it does not cover the slide's words.

**+ New prop**, under the list, has a tab for each kind (**Lower third**, **Centre text**, **Corner picture**, **Corner countdown**) and shows one form at a time, always in the same order: the words, then the picture, timer or logo, then where it sits, then the size, then **Add**. A lower third's logo sits beside the words, as tall as them, so it follows the size; a centre text at the bottom shares the lower third's row. A corner picture is chosen from the media library or **From a file…**, and nothing is added until **Add**.

A lower third, a centre text, a corner picture and a corner countdown can be up together, and they stay up while the slides change until you take them down or press Clear Props (F3). A corner picture is copied into Lumen's data folder when added, so moving the original does not break it. **Remove** asks once more (**Sure?**) before deleting a prop, timer or cue.

### Full screen

**Full screen**, at the top of the Props popover, shows the sermon and the minister together across the whole screen: the centre text's topic first (very bold and largest) and its text, then the lower third's name (bold), title and logo, all centred. It uses the centre text and lower third that are up, or else the first of each in the list, so it needs one of each. The picture or video behind keeps showing, darkened so the words read: the centre text's box colour (black unless you chose one) at its see-through (55% unless you chose one). The other props go while it is up; **Back to props** puts back the ones that were up before. Clear Props (F3) takes it down, and showing any prop ends it. It stays up when a song or verse goes live (props are above the slides), and it never steps aside for the slide's words: take it down first if the words should show. Editing the centre text or lower third while it is up changes it at once.

### Centre text

A topic and some text in a box centred across the screen ("Sermon: Walking in faith" over "Hebrews 11:1-6"), for announcements, sermon points or topics, while a speaker's lower third shows at the bottom left.

1. **Props → + New prop → Centre text**: type the topic, then the text (either may be left empty, not both), choose where it goes (**Top**, **Middle** or **Bottom**) and its size (**S**, **M**, **L**), then **Add centre text**.
2. **Show** / **Hide** it in Props. **Edit** changes its words, place and size, the topic, text and box colours, and how see-through the box is.

At the bottom it sits just above a lower third or corner countdown that is up, and at the top just below a corner one, so they never cover each other. Like the other props it gets smaller, then steps aside, while a slide's words would run into it.

### Corner countdown

A small countdown in a corner of the screen, over the slides, such as "Countdown to the New Year" with a picture beside it.

1. **Timers → Until a date**: give it a name, pick **New Year (1 Jan 00:00)** or **Christmas (25 Dec 00:00)**, or type a date (`31/12/2026`) and a time (`11:59 pm`; empty means midnight). Optionally type what to show at zero (`Happy New Year!`), then **Add**. It always counts; there is nothing to start. More than a day away it shows days in front (`12d 04:31:09`), then `4:31:09`, then `4:59`, and `0:00` (or your text) once it is over.
2. **Props → + New prop → Corner countdown** (or **Show in a corner…** beside the timer in Timers): type a heading, choose the timer (any timer works; a countdown to a date is chosen first), a picture from the media library or **From a file…** (or **No picture**), the corner and the size (S, M, L), then **Add corner countdown**.
3. **Show** / **Hide** it in Props. **Edit** changes its heading, corner, size, timer and picture, and the box, heading and time colours. It stays up while the slides change, shows in the Live frame, and comes down with Clear Props (F3) or Clear All.

The output counts the time on its own clock, so it keeps counting even if the operator window stops. It keeps inside the screen's overscan margin and takes the same share of a 4:3 or 5:4 screen as of a 16:9 one.

## Stage display

Click **Stage** at the right of the toolbar, then **Turn on**, for a confidence monitor for the musicians and speaker. It shows the slide on air (NOW) and the next one, the group, key, notes and arrangement, the time of day, a timer and a message to the stage only ("Repeat the last verse"). It runs in its own render process on the screen given the **Stage** role in **Plan ▾ → Screens…** (a window when there is none), in one of these layouts: Default, Lyrics (now and next, large), Clock (time and timer, large), Chords (now and next with chords, for the band), Speaker (clock and timer large, with the slide and message), Band (the slide large, next beside it, a small clock) or Notes (the slide, your notes and the timer). **Make your own layout…** lets you choose which parts show and where (in per cent of the screen), name it and save it; it then appears in the list. In **Plan ▾ → Screens…** you can save **screen sets** (which screen is the main output and which the stage, say "Sunday" and "Midweek") and switch between them in one click. Props, such as the corner countdown, can show on the stage too (**Show props on stage**).

Chords typed in Edit words, like `[G]Amazing [C]grace` or on a line above, show above the words on the stage and never to the audience: turn on **Show chords on stage** in the Stage popover, and set **Transpose (semitones)** and **Capo (fret)**, which are kept per song. Above a song's slides, **-** and **+** also move its key a semitone (the stage shows "Key of A (written in G)"). Presenter notes on a slide show on the stage and in the Live panel, never to the audience.

## Projectors

**Plan ▾ → Projectors…** controls projectors that support PJLink on the same network. **Add projector** with a name, its IP address and a password if it has one; then **Power on** / **Power off**, **Input** and **Blank** / **Show picture**. Under **WITH LUMEN** you can turn projectors on when Lumen starts and off when it closes (both off at first).

## Stream output

Click **Stream** in the toolbar for an output with only the slide text and props, on transparency, for streaming software and video switchers. It shows as key and fill (the picture over black and its transparency as grey, in two windows, or fullscreen on two spare screens) for switchers that take key and fill over HDMI. NDI is experimental (setting `experimental/ndi`): with the free NDI Runtime installed (from ndi.video) the stream is sent as an NDI source with its transparency. Nothing from NDI ships with Lumen. **Lyrics as lower third** in the Stream popover sends songs and scripture as one or two lines at the bottom (or top) of the stream while the main output keeps the whole slide; it is off until turned on. SDI cards (DeckLink) are not supported yet.

## Sharing between computers

No internet needed: **Plan ▾ → Share with other computers…**. On the computer to share, press **Share this computer**; it shows a six-digit code and its address. On the other, pick it from the list (computers on the same network find each other) or type its address, enter the code, and copy its plans or songs, or send it the open plan. Media come along. Sharing is off until turned on. The code stays the same from one day to the next (**New code** changes it), and every address the computer can be reached at is shown, so one that works can be typed on the other computer if it does not appear by itself (some church and guest Wi-Fi networks stop computers finding each other).

**Firewall.** Lumen uses fixed ports on the local network: TCP 45460 (sharing, two operators on one screen), UDP 45459 (finding each other), TCP 8180 (phone remote) and UDP 8000 (OSC). The Windows installer lets Lumen in from the local network. On Linux with firewalld (Fedora and others), the packages add a service to turn on once: `sudo firewall-cmd --permanent --add-service=lumen-presenter` then `sudo firewall-cmd --reload`. On macOS, click **Allow** when macOS asks the first time.

**Two operators, one screen.** A second computer (a laptop running scripture, say) can put its slides on the screen of the computer driving the projector. On the projector computer, share it and press **Allow** next to "Let another computer put slides on this screen". On the laptop, connect to it with its code as above and press **Send my live output there** (if Allow was pressed after connecting, the button turns on by itself within a few seconds): from then on, whatever the laptop sends live (slides, scripture, videos, Clear, Logo, Black) appears on that screen, and its Live column says "On … 's screen" (in red, with the reason, while sends are not getting there: Wi-Fi gone, Allow turned off). Both operators see the same Live view: what either one does, or the phone remote, shows on both within a second. Videos and pictures from the laptop are copied across the first time they are used. **Stop sending** keeps the laptop's slides on the laptop again.

**Before the service.** **Timers → Countdown slide before the service** sets up the countdown in one step: the start time (`10:30`), a video from the library to loop behind it and music to play, then **Add to plan** (it goes first in the plan) or **Show now**. The slide counts down to the start time on the screen; the music starts whenever it goes live and plays until stopped (**Stop** beside Audio in Layers, or Clear All).

**Cameras.** **Media → Camera ▾** shows a camera behind the slides: a webcam, a USB camera, or a camcorder through an HDMI capture card (anything the computer sees as a camera), or a **network camera** on the church network by its address (`rtsp://192.168.1.50/stream`, `http://…/video`, `srt://…`; only addresses on this network are accepted, never the internet). Addresses used before are offered again. **Stop camera** (in Layers or the Camera list) or F1 takes it off; an unplugged camera shows black, never another one.

## Remote control

**Plan ▾ → Remote control and MIDI…**. The phone and tablet remote is a web page Lumen serves on the local network: turn it on, open the address it shows on a phone on the same Wi-Fi, enter the code, and use Next, Previous, Clear, Logo, Black, the plan and the slides (no app, no internet). Its **Songs** tab finds a song in the library by title, words or author and puts it in **Preview**, on the screen (**Show now**) or into the plan (**Add to plan**). Its **Bible** tab looks up a reference (`John 3:16`, `Ps 23`) or finds verses by their words in any installed translation, shows the verses on the phone, and puts the passage in **Preview** or on the screen (**Show now**), as the Scripture window would; looking up changes nothing on the screen. OSC (UDP, port 8000) takes `/lumen/next`, `/lumen/previous`, `/lumen/slide 3`, `/lumen/clear/slide`, `/lumen/black` and more, for show-control software and tablet apps. MIDI controllers (pads, keyboards, foot switches) drive the slides too: by default C4 is Next, B3 Previous, G4 Black, A4 Logo, and a program change picks a plan item; **Learn** gives any action the next key, pad or pedal pressed. The same commands are an HTTP API: `GET /api/state`, `POST /api/next`, `GET /api/scripture?q=john%203:16`, `POST /api/scripture` (`{"reference", "show"}`), `GET /api/songs?q=`, `POST /api/song` (`{"id", "show"}` or `{"id", "addToPlan"}`) and so on, with the code in an `X-Lumen-Code` header. All of these are off until turned on.

**Projectors.** **Plan ▾ → Projectors…** controls projectors that speak PJLink over the network (most business projectors): **Add projector** by its IP address (and password if it has one), then **Power on/off**, **Input** and **Blank** (the projector's own picture off) for each, with its state (On, Off, Warming up, Cooling down, Not reachable). Two options, both off, turn them on when Lumen starts and off when it closes. The PJLink part was studied from OpenLP's implementation.

**Alerts.** In the **Message** popover, **ALERT QUEUE** holds urgent lines ("Parent of child 12, please come to the nursery"): type one, **Add to queue**, and each shows in turn as a red banner over the slides and video, 2 times for 8 seconds (changeable), then the next. ✕ removes one; **Clear queue** removes all.

## Timecode cues (optional)

Timecode cues are off by default. To use them, set `experimental/timecodeCues=true` in Lumen's settings file (`~/.config/Lumen/Lumen Presenter.conf` on Linux, under `[experimental]` as `timecodeCues=true`; the registry on Windows; `~/Library/Preferences` on macOS) and restart: a **Cues** button then appears above the slides.

**Cues** above the slides gives the selected item a backing track (an audio file) and cues: times in the track, each with a slide. **Record** plays the track and turns each slide you send live into a cue at that moment; nudge any cue a frame earlier or later; **Play on output** has the output play the track and change slides on the frame. The cues and the track travel in `.lumen` files. If the track reaches the audience late (through a digital mixer or wireless in-ears), set **Sound delay** to that delay in milliseconds: the slides then follow the track as the audience hears it. It is one setting for the computer, not per song.

**Following MIDI timecode.** When a lighting desk, playback rig or DAW sends MIDI timecode (MTC), choose **Follow: MIDI timecode** instead of a backing track. **Device** is part of the MIDI input's name (empty: any input); **Cue 0:00 at** is the timecode where the song starts (often `01:00:00:00`). **Record**, then start the timecode on the other device and send each slide live at its moment: each cue is timed by the timecode. **Play on output**: the output follows the timecode on its own, changes slides on the frame, stops when the timecode stops, and goes back when the other device jumps back. 24, 25, 29.97 drop-frame and 30 fps are understood.

## Offline

Lumen makes no internet connections (sharing, when turned on, talks only to computers on the local network). `tests/offline_check.sh` checks this on Linux by tracing the app and its output, and by running them with no network at all.
