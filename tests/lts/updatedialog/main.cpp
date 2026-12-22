#include <QQmlEngine>
#include <QQuickStyle>
#include <QtQuickTest>

class Setup : public QObject
{
    Q_OBJECT

public slots:
    void applicationAvailable()
    {
        // Like the app
        QQuickStyle::setStyle("Material");
    }

    void qmlEngineAvailable(QQmlEngine* engine)
    {
        engine->addImportPath(QStringLiteral(QUICK_TEST_SOURCE_DIR "/mocks"));
    }
};

QUICK_TEST_MAIN_WITH_SETUP(updatedialog, Setup)

#include "main.moc"
