# Lumen.Ui QML module. A static library so the app and the tests load the same
# window. Files sit at the module root so their implicit import sees the qmldir
# (needed for the Theme singleton).

set_source_files_properties(Theme.qml Motion.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_library(lumen_ui STATIC)
qt_add_qml_module(lumen_ui
    URI Lumen.Ui
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/Lumen/Ui
    SOURCES
        colourstore.h
    QML_FILES
        Main.qml
        DragHandle.qml
        DragGhost.qml
        RemoveButton.qml
        ScreensPopover.qml
        ExtrasPage.qml
        QuickFinder.qml
        SettingsWindow.qml
        UpdatePopover.qml
        Theme.qml
        LText.qml
        PopoverHeader.qml
        SectionLabel.qml
        LButton.qml
        LToolTip.qml
        LScrollBar.qml
        LumenLogo.qml
        SearchField.qml
        Toolbar.qml
        LayoutPopover.qml
        MiniLivePanel.qml
        LibraryPreviewPanel.qml
        ServicePlanPanel.qml
        SlideThumb.qml
        SlideGridPanel.qml
        SlideFrame.qml
        BackgroundDrop.qml
        PreviewLivePanel.qml
        LibraryPanel.qml
        EditorPanel.qml
        ScripturePanel.qml
        ThemeEditorPanel.qml
        TimersPopover.qml
        AudioStrip.qml
        AudioPlaylistPopover.qml
        VolumeSlider.qml
        MessagePopover.qml
        StagePopover.qml
        PreServicePopover.qml
        ProjectorsPopover.qml
        PropsArranger.qml
        PropsPopover.qml
        ColourSwatches.qml
        ColourPicker.qml
        StreamPopover.qml
        SharePopover.qml
        RemotePopover.qml
        CuesPopover.qml
        SongWordsDialog.qml
        GlassPanel.qml
        GlassBackdrop.qml
        GlassPopup.qml
        Clipboard.qml
        ContextArea.qml
        ContextMenu.qml
        ContextMenuEntry.qml
        contextmenu.js
        Capsule.qml
        Motion.qml
    RESOURCES
        # Inter 4.1 (SIL Open Font License 1.1, see fonts/OFL.txt), bundled so
        # the operator UI looks the same on every machine.
        fonts/Inter-Regular.ttf
        fonts/Inter-Medium.ttf
        fonts/Inter-SemiBold.ttf
        fonts/Inter-Bold.ttf
        fonts/OFL.txt
        # A busy picture for trying looks in the theme editor; drawn by
        # tests/data/backdrops/make_backdrops.py (self-made).
        images/sample-backdrop.png
)
target_link_libraries(lumen_ui
    PUBLIC Qt6::Quick lumen_slides lumen_slidesplugin
    PRIVATE lumen_warnings)
