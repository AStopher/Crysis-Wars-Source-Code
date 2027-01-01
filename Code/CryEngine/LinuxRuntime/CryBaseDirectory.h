#pragma once

#include <cstddef>

// These writable globals were exported by the original Linux launcher.
// Set up any host-provided base before loading the engine or starting threads.
extern "C"
{
    extern char* fopenwrapper_basedir;
    extern std::size_t fopenwrapper_basedir_maxsize;
    bool CryLinuxEnterGameDirectory() noexcept;
}
