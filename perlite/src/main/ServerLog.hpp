#pragma once
#include <string>

namespace perlin::server {
    // Lines look like the Java server's: "[12:34:56] [Server thread/INFO]: text", on the console and in
    // <dir>/latest.log. The previous latest.log is archived as <dir>/YYYY-MM-DD-N.log.gz.
    void StartServerLog(const std::string& dir);
}
