#pragma once

#include "apollohost.h"

// The Apollo parameters of /launch and /resume
namespace ApolloLaunch
{
    // The range of the host's own setting. The host doesn't check what a client sends.
    constexpr int MIN_SCALE_FACTOR = 20;
    constexpr int MAX_SCALE_FACTOR = 200;
    constexpr int DEFAULT_SCALE_FACTOR = 100;

    struct Options
    {
        bool virtualDisplay = false;
        int scaleFactor = DEFAULT_SCALE_FACTOR; // Percent
    };

    enum class Support
    {
        NotApplicable, // Not an Apollo host, or neither option is in use
        Available,
        NotCapable,
        DriverNotReady
    };

    // Returns the default for a value out of range
    int validateScaleFactor(int scaleFactor);

    // Whether the host can do what the options ask for
    Support checkSupport(const ApolloHost& host, const Options& options);

    // Text to append to the launch query. Empty unless Apollo was confirmed over HTTPS, so other
    // hosts get exactly upstream's query.
    QString queryParameters(const ApolloHost& host, const Options& options, const QString& appUuid);
}
