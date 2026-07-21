#include "AppController.h"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName(QStringLiteral("PaperLearning"));
    QGuiApplication::setApplicationName(QStringLiteral("PaperLearning"));
    QQuickStyle::setStyle(QStringLiteral("Fusion"));

    AppController controller;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("app"), &controller);
    engine.loadFromModule(QStringLiteral("PaperLearning"), QStringLiteral("Main"));
    if (engine.rootObjects().isEmpty()) {
        return -1;
    }
    return app.exec();
}
