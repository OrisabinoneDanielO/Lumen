#include "operatorharness.h"
#include "outputwindow.h"
#include "rendercheck.h"

#include "lumen/core/data/repository.h"

#include <QJsonObject>

using namespace lumen;
using namespace lumen::app;
using namespace lumen::core::data;
using namespace lumen::core::show;

// Release 0.4: the free-form slide editor. Elements saved with a slide and
// read back, older slides unchanged, move/resize/snap, front and back, undo
// and redo, and the output drawing a text element.
namespace {

std::vector<Element> storedElements(Database &db, const QString &presentationId, int slideIndex = 0)
{
    std::vector<Slide> all;
    const auto groups = Repository<Group>(db).listChildren(presentationId).value();
    for (const Group &g : groups) {
        const auto slides = Repository<Slide>(db).listChildren(g.id).value();
        all.insert(all.end(), slides.begin(), slides.end());
    }
    if (slideIndex >= int(all.size()))
        return {};
    auto elements = Repository<Element>(db).listChildren(all[size_t(slideIndex)].id).value();
    std::sort(elements.begin(), elements.end(), [](const Element &a, const Element &b) { return a.zOrder < b.zOrder; });
    return elements;
}

QRectF frameOf(const QVariantMap &element)
{
    return QRectF(element.value("x").toDouble(), element.value("y").toDouble(), element.value("width").toDouble(),
                  element.value("height").toDouble());
}

} // namespace

class TestSlideEditor : public QObject
{
    Q_OBJECT

private slots:
    void elementsRoundTripAsJson()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        EditorController &editor = *ui.editor;
        QVERIFY(editor.newPresentation(QStringLiteral("Free")));
        QVERIFY(editor.addElement("text"));
        editor.setText(QStringLiteral("Welcome"));
        editor.setStyle("font", "Noto Serif");
        editor.setStyle("size", 120);
        editor.setStyle("colour", "#F2C38B");
        editor.setStyle("align", "right");
        editor.setStyle("outline", 3);
        editor.setStyle("outlineColour", "#112233");
        editor.setFrame(0, 100, 200, 900, 300);
        QVERIFY(editor.addElement("shape"));
        editor.setStyle("shape", "ellipse");
        editor.setStyle("fill", "#5B8DEF");
        const QVariantList before = editor.elements();
        QVERIFY(editor.save());
        QVERIFY(editor.openPresentation(editor.presentationId()));
        QCOMPARE(editor.elements(), before);

        const auto stored = storedElements(ui.database(), editor.presentationId());
        QCOMPARE(int(stored.size()), 2);
        QCOMPARE(stored[0].style.value("outline").toInt(), 3);
        QCOMPARE(stored[0].style.value("font").toString(), QStringLiteral("Noto Serif"));
        QCOMPARE(stored[1].style.value("shape").toString(), QStringLiteral("ellipse"));

        // As composed content for the output: one JSON object per element, bottom first.
        ui.controller->setMode(QStringLiteral("show"));
        auto *plan = qobject_cast<RowModel *>(ui.controller->plan());
        ui.controller->selectItem(plan->rowCount() - 1);
        QVERIFY(ui.controller->goLive(0));
        const Content live = ui.show.scene().layer(Layer::Slide).content;
        QCOMPARE(live.kind, Content::Kind::Composed);
        QCOMPARE(live.elements.size(), 2);
        QCOMPARE(live.elements[0].toObject().value("text").toString(), QStringLiteral("Welcome"));
        QCOMPARE(live.elements[0].toObject().value("style").toObject().value("outline").toInt(), 3);
    }

    // A song opened and saved without a change keeps its slides as they were
    // (no styled elements, so the theme still draws them).
    void oldSlidesLoadUnchanged()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        ui.controller->selectItem(2); // Amazing Grace
        QVERIFY(ui.editor->openSelected());
        QVERIFY(ui.editor->isSong());
        const QString id = ui.editor->presentationId();
        const auto before = storedElements(ui.database(), id);
        QVERIFY(!before.empty());
        for (const Element &e : before)
            QVERIFY(e.style.isEmpty());
        QVERIFY(!ui.editor->canUndo());
        QVERIFY(ui.editor->save());
        const auto after = storedElements(ui.database(), id);
        QCOMPARE(after.size(), before.size());
        for (size_t i = 0; i < before.size(); ++i) {
            QCOMPARE(after[i].content, before[i].content);
            QCOMPARE(after[i].style, before[i].style);
            QCOMPARE(after[i].frame, before[i].frame);
        }
    }

    void moveResizeSnapAndZOrder()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        EditorController &editor = *ui.editor;
        QVERIFY(editor.newPresentation(QStringLiteral("Free")));
        QVERIFY(editor.addElement("text"));
        QVERIFY(editor.addElement("shape"));
        QVERIFY(editor.addElement("shape"));
        QCOMPARE(editor.element(), 2);

        editor.setFrame(2, 300, 100, 400, 200);
        QCOMPARE(frameOf(editor.selected()), QRectF(300, 100, 400, 200));
        // Kept on the slide.
        editor.setFrame(2, 5000, 5000, 400, 200);
        QVERIFY(frameOf(editor.selected()).x() <= 1904);

        // Snap: the centre of the box to the middle of the slide, the left edge to 0.
        QVariantMap snapped = editor.snap(905, 100, 100, 100);
        QCOMPARE(snapped.value("x").toDouble(), 910.0); // centre 960
        QCOMPARE(snapped.value("y").toDouble(), 100.0); // nothing near
        QCOMPARE(editor.guides().size(), 1);
        snapped = editor.snap(7, 535, 300, 100);
        QCOMPARE(snapped.value("x").toDouble(), 0.0);
        QCOMPARE(snapped.value("y").toDouble(), 540.0); // top edge to the middle
        // Far from everything: not moved.
        snapped = editor.snap(300, 200, 100, 100);
        QCOMPARE(snapped.value("x").toDouble(), 300.0);
        QVERIFY(editor.guides().isEmpty());
        // Resizing pulls the right and bottom edges.
        snapped = editor.snap(100, 10, 1810, 1065, true);
        QCOMPARE(snapped.value("width").toDouble(), 1820.0);
        QCOMPARE(snapped.value("height").toDouble(), 1070.0);
        editor.endGesture();
        QVERIFY(editor.guides().isEmpty());

        // Front and back.
        editor.selectElement(0);
        editor.toFront();
        QCOMPARE(editor.element(), 2);
        QCOMPARE(editor.elements().at(2).toMap().value("type").toString(), QStringLiteral("text"));
        editor.toBack();
        QCOMPARE(editor.element(), 0);
        QCOMPARE(editor.elements().at(0).toMap().value("type").toString(), QStringLiteral("text"));
        QVERIFY(editor.removeElement());
        QCOMPARE(editor.elements().size(), 2);
    }

    void undoAndRedo()
    {
        test::OperatorHarness ui;
        QString error;
        QVERIFY2(ui.load(true, &error), qPrintable(error));
        EditorController &editor = *ui.editor;
        QVERIFY(editor.newPresentation(QStringLiteral("Free")));
        QVERIFY(!editor.canUndo() && !editor.canRedo());
        QVERIFY(editor.addElement("shape"));
        QVERIFY(editor.canUndo());
        editor.setFrame(0, 100, 100, 400, 300);
        editor.endGesture();
        // A drag is one step, however many moves.
        editor.setFrame(0, 110, 110, 400, 300);
        editor.setFrame(0, 120, 130, 400, 300);
        editor.setFrame(0, 140, 150, 400, 300);
        editor.endGesture();
        editor.setStyle("fill", "#112233");
        QCOMPARE(frameOf(editor.selected()), QRectF(140, 150, 400, 300));

        editor.undo(); // the colour
        QVERIFY(editor.selected().value("style").toMap().value("fill").toString() != QStringLiteral("#112233"));
        editor.undo(); // the whole drag
        QCOMPARE(frameOf(editor.selected()), QRectF(100, 100, 400, 300));
        QVERIFY(editor.canRedo());
        editor.redo();
        QCOMPARE(frameOf(editor.selected()), QRectF(140, 150, 400, 300));
        editor.undo(); // the drag
        editor.undo(); // the first move
        QCOMPARE(editor.elements().size(), 1);
        editor.undo(); // the element itself
        QCOMPARE(editor.elements().size(), 0);
        QVERIFY(!editor.canUndo());
        editor.undo(); // nothing more: harmless
        editor.redo();
        QCOMPARE(editor.elements().size(), 1);
        // A new change drops what could be redone.
        editor.setStyle("fill", "#445566");
        QVERIFY(!editor.canRedo());
        // Delete is undoable too.
        QVERIFY(editor.removeElement());
        QCOMPARE(editor.elements().size(), 0);
        editor.undo();
        QCOMPARE(editor.elements().size(), 1);
        // Opening again starts a fresh history.
        QVERIFY(editor.save());
        QVERIFY(!editor.canUndo());
    }

    void outputShowsATextElement()
    {
        render::OutputWindow output;
        QVERIFY(output.create());
        output.place(QGuiApplication::primaryScreen(), false, QSize(960, 540));
        QVERIFY(QTest::qWaitForWindowExposed(output.window()));
        const QJsonArray elements{
            QJsonObject{{"type", "shape"}, {"frame", QJsonArray{0, 0, 1920, 1080}}, {"style", QJsonObject{{"fill", "#5B8DEF"}}}},
            QJsonObject{{"type", "text"}, {"frame", QJsonArray{200, 300, 1500, 400}}, {"text", "Free-form"},
                        {"style", QJsonObject{{"size", 120}, {"colour", "#FFFFFF"}, {"outline", 4}, {"outlineColour", "#000000"}, {"align", "left"}}}},
        };
        Scene scene;
        scene.sequence = 1;
        scene.layer(Layer::Slide).content = Content::composed(elements);
        output.setScene(scene);
        QImage frame;
        QTRY_VERIFY((frame = output.grab(), test::near(test::colourAt(frame, 0.05, 0.05), QColor(0x5B, 0x8D, 0xEF), 6)));
        QTRY_COMPARE(output.visibleTexts("elementText-").value("elementText-1").toString(), QStringLiteral("Free-form"));
    }
};

QTEST_MAIN(TestSlideEditor)
#include "tst_slide_editor.moc"
