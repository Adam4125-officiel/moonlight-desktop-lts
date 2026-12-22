#pragma once

// What happens to the app on the host when the user ends the stream
enum class AppAfterStream
{
    FollowSetting, // The "quit app after" setting
    Quit,
    Keep
};

inline bool quitsApp(AppAfterStream choice, bool quitAppAfterSetting)
{
    return choice == AppAfterStream::Quit || (choice == AppAfterStream::FollowSetting && quitAppAfterSetting);
}
