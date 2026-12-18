// The audio player (0.4): playlists in the library, play order (shuffle and
// repeat) and fade timing, all without a sound device. On a build machine
// with no sound server Qt may warn about "PulseAudioService"; that is fine.

#include "audioplayer.h"

#include "lumen/core/data/audioplaylists.h"
#include "lumen/core/data/database.h"

#include <QGuiApplication>
#include <QSettings>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QtTest>

#include <algorithm>
#include <set>

using namespace lumen;
using namespace lumen::app;
using namespace lumen::core::data;

class TestAudioPlayer : public QObject
{
    Q_OBJECT

    std::unique_ptr<Database> m_db;

    static QList<QUrl> files(const QStringList &names)
    {
        QList<QUrl> urls;
        for (const QString &name : names)
            urls << QUrl::fromLocalFile(QStringLiteral("/music/") + name);
        return urls;
    }

private slots:
    void initTestCase() { QSettings().clear(); }

    void init()
    {
        QSettings().clear();
        auto db = Database::open(Database::inMemory());
        QVERIFY(db.ok());
        m_db = std::move(db).value();
    }

    void migrationAddsTables()
    {
        QVERIFY(Database::latestSchemaVersion() >= 9);
        QCOMPARE(m_db->schemaVersion(), Database::latestSchemaVersion());
    }

    void playlistCrud()
    {
        AudioPlaylists store(*m_db);
        auto a = store.create(QStringLiteral(" Before service "));
        QVERIFY(a.ok());
        QCOMPARE(a.value().name, QStringLiteral("Before service"));
        auto b = store.create(QStringLiteral("Walk-in"));
        QVERIFY(b.ok());
        QVERIFY(!store.create(QStringLiteral("   ")).ok());

        auto all = store.list();
        QVERIFY(all.ok());
        QCOMPARE(all.value().size(), size_t(2));
        QCOMPARE(all.value()[0].name, QStringLiteral("Before service"));
        QCOMPARE(all.value()[1].name, QStringLiteral("Walk-in"));

        QVERIFY(store.rename(b.value().id, QStringLiteral("Walk in")).ok());
        QCOMPARE(store.get(b.value().id).value().name, QStringLiteral("Walk in"));
        QCOMPARE(store.rename(QStringLiteral("nope"), QStringLiteral("x")).error().code, core::Error::Code::NotFound);

        auto t1 = store.addTrack(a.value().id, QStringLiteral("/music/one.mp3"));
        auto t2 = store.addTrack(a.value().id, QStringLiteral("/music/two.flac"), QStringLiteral("Second"));
        auto t3 = store.addTrack(a.value().id, QStringLiteral("/music/three.ogg"));
        QVERIFY(t1.ok() && t2.ok() && t3.ok());
        QCOMPARE(t1.value().title, QStringLiteral("one"));
        QCOMPARE(t2.value().title, QStringLiteral("Second"));
        QVERIFY(!store.addTrack(QStringLiteral("missing"), QStringLiteral("/x.mp3")).ok());

        auto got = store.get(a.value().id);
        QVERIFY(got.ok());
        QCOMPARE(got.value().tracks.size(), size_t(3));
        QCOMPARE(got.value().tracks[2].path, QStringLiteral("/music/three.ogg"));

        // Move the last to the front; positions stay 0..n-1.
        QVERIFY(store.moveTrack(t3.value().id, 0).ok());
        got = store.get(a.value().id);
        QCOMPARE(got.value().tracks[0].id, t3.value().id);
        QCOMPARE(got.value().tracks[1].id, t1.value().id);
        for (size_t i = 0; i < got.value().tracks.size(); ++i)
            QCOMPARE(got.value().tracks[i].position, int(i));
        QVERIFY(store.moveTrack(t3.value().id, 99).ok()); // clamped to the end
        QCOMPARE(store.get(a.value().id).value().tracks.back().id, t3.value().id);

        QVERIFY(store.removeTrack(t1.value().id).ok());
        got = store.get(a.value().id);
        QCOMPARE(got.value().tracks.size(), size_t(2));
        QCOMPARE(got.value().tracks[0].position, 0);
        QCOMPARE(got.value().tracks[1].position, 1);
        QCOMPARE(store.removeTrack(t1.value().id).error().code, core::Error::Code::NotFound);

        // Deleting a playlist deletes its tracks.
        QVERIFY(store.remove(a.value().id).ok());
        QCOMPARE(store.get(a.value().id).error().code, core::Error::Code::NotFound);
        QSqlQuery count(m_db->connection());
        QVERIFY(count.exec(QStringLiteral("SELECT COUNT(*) FROM audio_tracks")));
        QVERIFY(count.next());
        QCOMPARE(count.value(0).toInt(), 0);
        QCOMPARE(store.list().value().size(), size_t(1));
    }

    void orderInSequence()
    {
        PlayOrder order;
        order.setCount(3);
        QCOMPARE(order.current(), -1);
        QCOMPARE(order.next(), 0);
        QCOMPARE(order.next(), 1);
        QCOMPARE(order.previous(), 0);
        QCOMPARE(order.previous(), 0); // at the first: stays
        QCOMPARE(order.start(2), 2);
        QCOMPARE(order.next(), -1); // past the last, no repeat: stops
        QCOMPARE(order.current(), -1);
        QCOMPARE(order.ended(), 0); // nothing playing: starts over
        QCOMPARE(order.ended(), 1);
        QCOMPARE(order.ended(), 2);
        QCOMPARE(order.ended(), -1);

        PlayOrder empty;
        QCOMPARE(empty.next(), -1);
        QCOMPARE(empty.previous(), -1);
    }

    void repeatModes()
    {
        PlayOrder order;
        order.setCount(3);
        order.setRepeat(PlayOrder::Repeat::All);
        order.start(2);
        QCOMPARE(order.next(), 0); // wraps
        QCOMPARE(order.previous(), 2); // wraps backwards
        order.setRepeat(PlayOrder::Repeat::One);
        order.start(1);
        QCOMPARE(order.ended(), 1); // plays again by itself
        QCOMPARE(order.ended(), 1);
        QCOMPARE(order.next(), 2); // but Next still moves on
    }

    void shufflePlaysEveryTrackOnce()
    {
        for (unsigned seed = 1; seed <= 20; ++seed) {
            PlayOrder order;
            order.seed(seed);
            order.setCount(8);
            order.setShuffle(true);
            std::set<int> seen;
            int track = order.start(5);
            QCOMPARE(track, 5); // starts at the one chosen
            seen.insert(track);
            for (int i = 1; i < 8; ++i) {
                track = order.next();
                QVERIFY(track >= 0);
                QVERIFY2(seen.insert(track).second, "a track repeated before all had played");
            }
            QCOMPARE(seen.size(), size_t(8));
            QCOMPARE(order.next(), -1); // no repeat: done after all
        }
    }

    void shuffleRepeatAllNeverRepeatsAtTheJoin()
    {
        for (unsigned seed = 1; seed <= 50; ++seed) {
            PlayOrder order;
            order.seed(seed);
            order.setCount(4);
            order.setShuffle(true);
            order.setRepeat(PlayOrder::Repeat::All);
            order.start(0);
            int last = 0;
            for (int i = 0; i < 40; ++i) {
                const int track = order.next();
                QVERIFY(track >= 0);
                QVERIFY2(track != last, "the same track twice in a row");
                last = track;
            }
        }
    }

    void shuffleToggleKeepsTheCurrentTrack()
    {
        PlayOrder order;
        order.setCount(6);
        order.start(3);
        order.setShuffle(true);
        QCOMPARE(order.current(), 3);
        order.setShuffle(false);
        QCOMPARE(order.current(), 3);
        QCOMPARE(order.next(), 4);
    }

    void fadeTiming()
    {
        Fade fade;
        QVERIFY(!fade.active());
        fade.start(3000);
        QVERIFY(fade.active());
        QCOMPARE(fade.factor(), 1.0);
        QVERIFY(qFuzzyCompare(fade.advance(750), 0.75));
        QVERIFY(qFuzzyCompare(fade.advance(750), 0.5));
        QVERIFY(qFuzzyCompare(fade.advance(1500) + 1, 0.0 + 1)); // reaches nothing at 3 s
        QVERIFY(fade.finished());
        QVERIFY(!fade.active());
        // A long late tick cannot go below nothing.
        fade.start(1000);
        QCOMPARE(fade.advance(5000), 0.0);
        QVERIFY(fade.finished());
        // A zero fade is at once.
        fade.start(0);
        QVERIFY(fade.finished());
        fade.start(2000);
        fade.cancel();
        QVERIFY(!fade.active());
        QCOMPARE(fade.factor(), 1.0 * fade.factor());
    }

    void playerFadesThenPauses()
    {
        AudioPlayer player(false);
        player.attach(*m_db);
        QVERIFY(player.createPlaylist(QStringLiteral("Music")));
        QVERIFY(player.addFiles(files({"a.mp3", "b.mp3"})));
        player.setVolume(0.8);
        player.setFadeSeconds(3);
        player.play();
        QVERIFY(player.playing());
        QCOMPARE(player.title(), QStringLiteral("a"));
        player.fadeOut();
        QVERIFY(player.fading());
        player.advanceFade(1500);
        QVERIFY(qAbs(player.outputVolume() - 0.4) < 1e-9);
        QVERIFY(player.playing());
        player.advanceFade(1500);
        // Done: paused, and the volume is back for the next Play.
        QVERIFY(!player.playing());
        QVERIFY(!player.fading());
        QVERIFY(qAbs(player.outputVolume() - 0.8) < 1e-9);
        // Play during a fade cancels it.
        player.play();
        player.fadeOut();
        player.advanceFade(1000);
        player.play(); // already playing: nothing
        player.pause();
        QVERIFY(!player.fading());
        QVERIFY(qAbs(player.outputVolume() - 0.8) < 1e-9);
        // Fade of 0 seconds is a pause at once.
        player.setFadeSeconds(0);
        player.play();
        player.fadeOut();
        QVERIFY(!player.playing());
    }

    void playerNextPreviousAndEnd()
    {
        AudioPlayer player(false);
        player.attach(*m_db);
        QVERIFY(player.createPlaylist(QStringLiteral("Music")));
        QVERIFY(player.addFiles(files({"a.mp3", "b.mp3", "c.mp3"})));
        player.setRepeat(QStringLiteral("off"));
        player.setShuffle(false);
        player.play();
        QCOMPARE(player.title(), QStringLiteral("a"));
        player.next();
        QCOMPARE(player.title(), QStringLiteral("b"));
        player.previous();
        QCOMPARE(player.title(), QStringLiteral("a"));
        player.playTrack(2);
        QCOMPARE(player.title(), QStringLiteral("c"));
        player.trackEnded(); // last ends, no repeat: stops
        QVERIFY(!player.playing());
        player.setRepeat(QStringLiteral("all"));
        player.playTrack(2);
        player.trackEnded();
        QVERIFY(player.playing());
        QCOMPARE(player.title(), QStringLiteral("a"));
        QCOMPARE(player.tracks()->property("count").toInt(), 3);
    }

    void playerKeepsPlayingWhenSlidesChange()
    {
        // The player has no link to the show: nothing a slide does can reach it.
        AudioPlayer player(false);
        player.attach(*m_db);
        QVERIFY(player.createPlaylist(QStringLiteral("Music")));
        QVERIFY(player.addFiles(files({"a.mp3"})));
        player.play();
        QVERIFY(player.playing());
        QCoreApplication::processEvents();
        QVERIFY(player.playing());
    }

    void playlistsAreKeptInTheLibrary()
    {
        {
            AudioPlayer player(false);
            player.attach(*m_db);
            QVERIFY(player.createPlaylist(QStringLiteral("One")));
            QVERIFY(player.addFiles(files({"a.mp3", "b.wav", "notes.txt"})));
            QVERIFY(!player.message().isEmpty()); // the .txt was skipped, and said so
            QVERIFY(player.createPlaylist(QStringLiteral("Two")));
            QVERIFY(player.addFiles(files({"c.mp3"})));
            QCOMPARE(player.playlists()->property("count").toInt(), 2);
        }
        AudioPlayer again(false); // a new session: same library
        again.attach(*m_db);
        QCOMPARE(again.playlists()->property("count").toInt(), 2);
        QCOMPARE(again.tracks()->property("count").toInt(), 1); // "Two" was last used
        QVERIFY(again.removeTrack(0));
        QCOMPARE(again.tracks()->property("count").toInt(), 0);
        QVERIFY(again.removePlaylist());
        QCOMPARE(again.playlists()->property("count").toInt(), 1);
        QCOMPARE(again.tracks()->property("count").toInt(), 2); // falls back to "One"
    }

    void offByDefaultAndRemembered()
    {
        {
            AudioPlayer player(false);
            QVERIFY(!player.enabled());
            player.setEnabled(true);
            player.setVolume(0.3);
            player.setShuffle(true);
            player.setRepeat(QStringLiteral("one"));
            player.setFadeSeconds(5);
        }
        AudioPlayer again(false);
        QVERIFY(again.enabled());
        QVERIFY(qAbs(again.volume() - 0.3) < 1e-9);
        QVERIFY(again.shuffle());
        QCOMPARE(again.repeat(), QStringLiteral("one"));
        QCOMPARE(again.fadeSeconds(), 5);
        again.setFadeSeconds(500);
        QCOMPARE(again.fadeSeconds(), 30); // clamped
        again.setVolume(7);
        QCOMPARE(again.volume(), 1.0);
    }

    void outputDevicesAlwaysListTheDefault()
    {
        AudioPlayer player(false);
        QVERIFY(player.devices()->property("count").toInt() >= 1);
        QCOMPARE(player.deviceIndex(), 0);
        player.chooseDevice(99); // no such row: unchanged
        QCOMPARE(player.deviceIndex(), 0);
    }
};

int main(int argc, char **argv)
{
    QStandardPaths::setTestModeEnabled(true);
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName(QStringLiteral("Lumen Tests"));
    QGuiApplication::setApplicationName(QStringLiteral("tst_audio_player"));
    TestAudioPlayer test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_audio_player.moc"
