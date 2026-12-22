#include "apollolaunch.h"

int ApolloLaunch::validateScaleFactor(int scaleFactor)
{
    return scaleFactor >= MIN_SCALE_FACTOR && scaleFactor <= MAX_SCALE_FACTOR ? scaleFactor : DEFAULT_SCALE_FACTOR;
}

ApolloLaunch::Support ApolloLaunch::checkSupport(const ApolloHost& host, const Options& options)
{
    if (!host.isConfirmed ||
            (!options.virtualDisplay && validateScaleFactor(options.scaleFactor) == DEFAULT_SCALE_FACTOR)) {
        return Support::NotApplicable;
    }
    if (!host.virtualDisplayCapable) {
        return Support::NotCapable;
    }
    if (!host.virtualDisplayDriverReady) {
        return Support::DriverNotReady;
    }

    return Support::Available;
}

QString ApolloLaunch::queryParameters(const ApolloHost& host, const Options& options, const QString& appUuid)
{
    if (!host.isConfirmed) {
        return QString();
    }

    // The scale factor doesn't depend on our virtual display option, because the host
    // can also use a virtual display on its own (for this app, or for this client).
    Options effective;
    if (checkSupport(host, options) == Support::Available) {
        effective.virtualDisplay = options.virtualDisplay;
        effective.scaleFactor = validateScaleFactor(options.scaleFactor);
    }

    QString query = "&virtualDisplay=" + QString::number(effective.virtualDisplay ? 1 : 0) +
            "&scaleFactor=" + QString::number(effective.scaleFactor);

    const QString validUuid = ApolloHost::validateAppUuid(appUuid);
    if (!validUuid.isEmpty()) {
        query += "&appuuid=" + validUuid;
    }

    return query;
}
