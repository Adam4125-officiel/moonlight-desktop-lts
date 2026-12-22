#pragma once

#include <cstdint>

// What MoonlightRestart.exe does when the installer has ended. Without Windows headers, for the unit tests.
namespace RestartPlan {

enum class Result { Installed, WindowsMustRestart, Cancelled, Failed };
enum class Message { None, WindowsMustRestart, NotInstalled, StillRuns, Broken };

struct Situation
{
    // Windows is shutting down or the user is signing out, which may also be why the installer ended
    bool sessionEnds = false;

    // The Moonlight that started the update hangs instead of quitting
    bool oldRuns = false;

    // The recorded install folder has our exe. The record itself is a sign of a complete install: an update removes it
    // before the old files, writes it after the new ones, and a failed update brings back all of it.
    bool installed = false;

    // Moonlight runs already, or that can't be ruled out
    bool running = false;
};

struct Plan
{
    bool start = false;
    Message message = Message::None;
};

// The installer returns Windows error codes, sometimes as an HRESULT
constexpr std::uint32_t errorCode(std::uint32_t exitCode)
{
    return (exitCode & 0xFFFF0000u) == 0x80070000u ? exitCode & 0xFFFFu : exitCode;
}

constexpr Result resultOf(std::uint32_t exitCode)
{
    switch (errorCode(exitCode)) {
    case 0:
        return Result::Installed;
    case 1641: // ERROR_SUCCESS_REBOOT_INITIATED
    case 3010: // ERROR_SUCCESS_REBOOT_REQUIRED
        return Result::WindowsMustRestart;
    case 1602: // ERROR_INSTALL_USEREXIT
        return Result::Cancelled;
    default:
        return Result::Failed;
    }
}

constexpr Plan plan(Result result, const Situation& situation)
{
    if (situation.sessionEnds) {
        return {};
    }

    // Some files are only replaced when Windows restarts. Until then, old and new ones could be mixed.
    if (result == Result::WindowsMustRestart) {
        return { false, Message::WindowsMustRestart };
    }

    if (situation.oldRuns) {
        return { false, Message::StillRuns };
    }
    if (!situation.installed) {
        return { false, Message::Broken };
    }
    return { !situation.running, result == Result::Failed ? Message::NotInstalled : Message::None };
}

}
