#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <QTest>

// Liquid glass Phase 0 (docs/plans/appearance-liquid-glass.md): every colour
// the operator UI draws comes from Theme.qml, so Light mode has no dark
// patches. Fails when a colour is written into any other app/ui/*.qml file:
// "#RRGGBB" / "#AARRGGBB" (in double or single quotes), a named colour given
// to a colour property ("white", "black"...), or Qt.rgba/hsla/hsva with
// numbers. The few justified exceptions (colour choices offered for slides,
// which are data rather than UI) are listed, with a reason each, in
// tests/data/ui-colour-allowlist.txt; an entry no longer used fails too, so
// the list stays small.
namespace {

struct Found
{
    int line;
    QString literal; // "#AABBCC" upper case, or the colour's name
};

// The line without a trailing // comment (outside quotes).
QString withoutComment(const QString &line)
{
    QChar quote;
    for (qsizetype i = 0; i < line.size(); ++i) {
        const QChar c = line.at(i);
        if (!quote.isNull()) {
            if (c == u'\\')
                ++i;
            else if (c == quote)
                quote = QChar();
        } else if (c == u'"' || c == u'\'') {
            quote = c;
        } else if (c == u'/' && i + 1 < line.size() && line.at(i + 1) == u'/') {
            return line.left(i);
        }
    }
    return line;
}

QList<Found> colourLiterals(const QString &source)
{
    static const QRegularExpression hex(QStringLiteral(
        "[\"']#([0-9A-Fa-f]{8}|[0-9A-Fa-f]{6}|[0-9A-Fa-f]{4}|[0-9A-Fa-f]{3})[\"']"));
    static const QRegularExpression named(QStringLiteral(
        "(?:[cC]olor|colour)\\s*:[^\\n]*?\"(white|black|red|green|blue|yellow|orange|gray|grey|purple|pink|cyan|magenta|navy|silver|maroon)\""));
    static const QRegularExpression rgba(QStringLiteral("Qt\\.(rgba|hsla|hsva)\\(\\s*[0-9.]"));
    QList<Found> found;
    const QStringList lines = source.split(u'\n');
    for (int i = 0; i < lines.size(); ++i) {
        const QString line = withoutComment(lines.at(i));
        for (auto it = hex.globalMatch(line); it.hasNext();)
            found.append({i + 1, u'#' + it.next().captured(1).toUpper()});
        for (auto it = named.globalMatch(line); it.hasNext();)
            found.append({i + 1, it.next().captured(1)});
        for (auto it = rgba.globalMatch(line); it.hasNext();)
            found.append({i + 1, QStringLiteral("Qt.") + it.next().captured(1)});
    }
    return found;
}

} // namespace

class TestUiColours : public QObject
{
    Q_OBJECT

private slots:
    // The scanner itself: what it must catch and what it must leave alone.
    void scannerFindsColours()
    {
        const QString qml = QStringLiteral(
            "color: \"#1B1F2B\"\n"
            "border.color: x ? Theme.next : \"#30ffffff\"\n"
            "text: \"<font color='#A3ACBA'>\" + y\n"
            "styleColor: \"black\"\n"
            "color: Qt.rgba(0, 0, 0, 0.5)\n"
            "objectName: \"black\" // not a colour\n"
            "variant: \"black\"\n"
            "color: Theme.text // was \"#FFFFFF\"\n"
            "color: Qt.rgba(q.r, q.g, q.b, a)\n"
            "text: \"#1 hit\"\n");
        const QList<Found> found = colourLiterals(qml);
        QStringList seen;
        for (const Found &f : found)
            seen << QStringLiteral("%1:%2").arg(f.line).arg(f.literal);
        QCOMPARE(seen, (QStringList{"1:#1B1F2B", "2:#30FFFFFF", "3:#A3ACBA", "4:black", "5:Qt.rgba"}));
    }

    void noColourOutsideTheme()
    {
        // The allowlist: "<File.qml> <literal> <reason>" per line.
        QFile list(QStringLiteral(LUMEN_COLOUR_ALLOWLIST));
        QVERIFY2(list.open(QIODevice::ReadOnly | QIODevice::Text), qPrintable(list.fileName()));
        QSet<QString> allowed;
        for (const QString &raw : QString::fromUtf8(list.readAll()).split(u'\n')) {
            const QString line = raw.trimmed();
            if (line.isEmpty() || line.startsWith(u'#')) // a comment (entries start with a file name)
                continue;
            const QStringList parts = line.split(QRegularExpression(QStringLiteral("\\s+")));
            QVERIFY2(parts.size() >= 3, qPrintable(QStringLiteral("allowlist line needs a reason: ") + line));
            const QString literal = parts.at(1).startsWith(u'#') ? parts.at(1).toUpper() : parts.at(1);
            allowed.insert(parts.at(0) + u' ' + literal);
        }

        const QDir ui(QStringLiteral(LUMEN_UI_DIR));
        const QStringList files = ui.entryList({QStringLiteral("*.qml")}, QDir::Files, QDir::Name);
        QVERIFY(files.contains(QStringLiteral("Theme.qml")));
        QVERIFY(files.size() > 20);
        QStringList problems;
        QSet<QString> used;
        for (const QString &name : files) {
            if (name == QLatin1String("Theme.qml"))
                continue;
            QFile file(ui.filePath(name));
            QVERIFY(file.open(QIODevice::ReadOnly | QIODevice::Text));
            for (const Found &f : colourLiterals(QString::fromUtf8(file.readAll()))) {
                const QString key = name + u' ' + f.literal;
                if (allowed.contains(key))
                    used.insert(key);
                else
                    problems << QStringLiteral("%1:%2 %3 (use a Theme token)").arg(name).arg(f.line).arg(f.literal);
            }
        }
        for (const QString &key : allowed)
            if (!used.contains(key))
                problems << QStringLiteral("allowlist entry no longer used: %1").arg(key);
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join(u'\n')));
    }
};

QTEST_GUILESS_MAIN(TestUiColours)
#include "tst_ui_colours.moc"
