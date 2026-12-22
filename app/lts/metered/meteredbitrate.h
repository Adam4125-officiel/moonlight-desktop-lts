#pragma once

// The "Lower bitrate" setting, as pure functions: see tests/lts/metered
namespace LtsMetered {

// Stored in the settings: don't renumber
enum Mode {
    Never = 0,
    OnMetered = 1,
    Always = 2,
};

// Moonlight's smallest bitrate (the slider's and the command line's)
constexpr int MinimumKbps = 500;

// The low bitrate: the user's own value, or a quarter of the normal one while lowKbps is 0.
// It never exceeds the normal bitrate, so "Lower bitrate" can't raise it.
inline int lowBitrate(int normalKbps, int lowKbps)
{
    int kbps = lowKbps > 0 ? lowKbps : normalKbps / 4;
    if (kbps < MinimumKbps) {
        kbps = MinimumKbps;
    }
    return kbps < normalKbps ? kbps : normalKbps;
}

// The bitrate to stream with. An unknown network counts as not metered.
// A bitrate given on the command line wins.
inline int chooseBitrate(int normalKbps, int lowKbps, int mode, bool metered, bool fromCommandLine)
{
    bool lower = !fromCommandLine && (mode == Always || (mode == OnMetered && metered));
    return lower ? lowBitrate(normalKbps, lowKbps) : normalKbps;
}

// Only a bitrate lowered because the network is metered is worth a message. With "Always", the user knows.
inline bool shouldTellUser(int normalKbps, int lowKbps, int mode, bool metered, bool fromCommandLine)
{
    return mode == OnMetered && chooseBitrate(normalKbps, lowKbps, mode, metered, fromCommandLine) < normalKbps;
}

}
