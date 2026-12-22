#include "meterednetwork.h"

#include <QNetworkInformation>
#include <QtDebug>

bool LtsMetered::isNetworkMetered()
{
    // Qt's Windows plugin reads the cost of the Internet connection profile (Fixed or Variable is metered)
    // when it is loaded, then follows its changes
    if (!QNetworkInformation::loadBackendByFeatures(QNetworkInformation::Feature::Metered)) {
        qWarning() << "Can't tell whether the network is metered";
        return false;
    }

    bool metered = QNetworkInformation::instance()->isMetered();
    qInfo() << "Metered network:" << metered;
    return metered;
}
