#pragma once

namespace LtsMetered {

// Whether Windows says the PC's Internet connection is metered. Unknown counts as not metered.
// Call it from the GUI thread.
bool isNetworkMetered();

}
