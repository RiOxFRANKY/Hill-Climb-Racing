#include "net/multiplayer.h"
#include "quick/game_controller.h"
#include "quick/sprite_provider.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QQuickWindow>
#include <QTimer>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    // The game is called Just Driving. Its settings (the garage, the wallet,
    // the online name) are kept under the name it first had, so they carry
    // over: only the name shown changes.
    app.setApplicationName(QStringLiteral("Hill Climb Qt"));
    app.setApplicationDisplayName(QStringLiteral("Just Driving"));
    app.setWindowIcon(QIcon(QStringLiteral(":/assets/icon/icon.png")));
    app.setOrganizationName(QStringLiteral("HCR"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("A basic hill-climb driving game made with Qt."));
    parser.addHelpOption();
    QCommandLineOption screenshotOption(
        QStringList{QStringLiteral("s"), QStringLiteral("screenshot")},
        QStringLiteral("Save a 1920x1080 preview frame and exit."),
        QStringLiteral("file"));
    parser.addOption(screenshotOption);
    QCommandLineOption playOption(
        QStringList{QStringLiteral("p"), QStringLiteral("play")},
        QStringLiteral("Skip the start menu and begin a race straight away."));
    parser.addOption(playOption);
    QCommandLineOption seedOption(
        QStringLiteral("seed"),
        QStringLiteral("Seed for the procedural course (default 1)."),
        QStringLiteral("number"), QStringLiteral("1"));
    parser.addOption(seedOption);
    QCommandLineOption courseOption(
        QStringLiteral("course"),
        QStringLiteral("Drive a course from a JSON file instead, e.g. :/assets/terrain_10km.json."),
        QStringLiteral("file"));
    parser.addOption(courseOption);
    QCommandLineOption startAtOption(
        QStringLiteral("start-at"),
        QStringLiteral("Start this many metres along the course, to try a later zone."),
        QStringLiteral("metres"), QStringLiteral("0"));
    parser.addOption(startAtOption);
    QCommandLineOption menuPageOption(
        QStringLiteral("menu-page"),
        QStringLiteral("Open the start menu on this page: main, mode, map, race or garage."),
        QStringLiteral("page"), QStringLiteral("main"));
    parser.addOption(menuPageOption);
    QCommandLineOption rescueOption(
        QStringLiteral("rescue"),
        QStringLiteral("With --play: a rescue run, in the ambulance to the hospital."));
    parser.addOption(rescueOption);
    QCommandLineOption headlightsOption(
        QStringLiteral("headlights"),
        QStringLiteral("Fit the car with headlights, which cut through Arctic Elegance's snowstorms."));
    parser.addOption(headlightsOption);
    QCommandLineOption mapOption(
        QStringLiteral("map"),
        QStringLiteral("Start on this map: 1 Grazing the Grass (default), 2 Beachday, 3 Swampy Vibe, "
                       "4 Arctic Elegance, 5 The Real Excursion."),
        QStringLiteral("number"), QStringLiteral("1"));
    parser.addOption(mapOption);
    QCommandLineOption serverOption(
        QStringLiteral("server"),
        QStringLiteral("The race server for online races (default ws://147.93.170.193:9001)."),
        QStringLiteral("url"));
    parser.addOption(serverOption);
    QCommandLineOption nameOption(
        QStringLiteral("name"),
        QStringLiteral("Your name in online races (up to 16 characters)."),
        QStringLiteral("name"));
    parser.addOption(nameOption);
    parser.process(app);

    bool seedOk = false;
    const quint32 seed = parser.value(seedOption).toUInt(&seedOk);
    bool startOk = false;
    const double startAt = parser.value(startAtOption).toDouble(&startOk);
    const QString menuPage = parser.value(menuPageOption);
    bool mapOk = false;
    const int map = parser.value(mapOption).toInt(&mapOk);
    if (!seedOk || !startOk || startAt < 0.0 || !mapOk || map < 1 || map > 5
        || !QStringList{QStringLiteral("main"), QStringLiteral("mode"), QStringLiteral("map"), QStringLiteral("race"),
                         QStringLiteral("garage")}.contains(menuPage))
        parser.showHelp(1);
    GameController::setCourse(parser.value(courseOption), seed, startAt, map - 1);
    Net::Multiplayer::setDefaults(parser.value(serverOption), parser.value(nameOption));

    // The scene is scaled to fit the screen; curve-rendered text keeps the
    // pixel fonts sharp at any scale.
    QQuickWindow::setTextRenderType(QQuickWindow::CurveTextRendering);

    QQmlApplicationEngine engine;
    engine.addImageProvider(QStringLiteral("sprites"), new SpriteProvider);
    engine.setInitialProperties({{QStringLiteral("startInGame"), parser.isSet(playOption)},
                                 {QStringLiteral("startMenuPage"), menuPage},
                                 {QStringLiteral("headlights"), parser.isSet(headlightsOption)},
                                 {QStringLiteral("startRescue"), parser.isSet(rescueOption)}});
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("HillClimb", "Main");

    QObject *root = engine.rootObjects().isEmpty() ? nullptr : engine.rootObjects().constFirst();
    auto *stage = root ? root->findChild<QQuickItem *>(QStringLiteral("stage")) : nullptr;
    if (stage && parser.isSet(screenshotOption)) {
        // Grab the design surface itself so the frame is 1920x1080 whatever
        // size the window ended up.
        const QString filePath = QDir::current().absoluteFilePath(parser.value(screenshotOption));
        QTimer::singleShot(1200, stage, [&app, stage, filePath] {
            // The grab size is in logical pixels; undo display scaling.
            const QSize frameSize(1920, 1080);
            const qreal dpr = stage->window()->effectiveDevicePixelRatio();
            const QSharedPointer<QQuickItemGrabResult> grab =
                stage->grabToImage(QSize(qRound(frameSize.width() / dpr), qRound(frameSize.height() / dpr)));
            if (!grab) {
                app.exit(2);
                return;
            }
            QObject::connect(grab.data(), &QQuickItemGrabResult::ready, &app, [&app, grab, filePath, frameSize] {
                QImage image = grab->image();
                if (image.size() != frameSize)
                    image = image.scaled(frameSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
                app.exit(image.save(filePath) ? 0 : 2);
            });
        });
    }

    return app.exec();
}
