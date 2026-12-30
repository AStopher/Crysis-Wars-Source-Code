#pragma once

#include <string>

namespace cry::downloads
{
    // For a validated, worker-owned ZIP. Retail ExtractPack alone can retain
    // the file until process exit. Open and close our own mount around it.
    template<class Pak>
    int ExtractHttpsMap(Pak& pak, const char* archive)
    {
        if (!archive || !*archive) return 0;
        // A regular file already occupies this path. Its virtual children
        // cannot shadow the actual game's files or another download's mount.
        const std::string binding = std::string(archive) + '/';
        if (binding.size() >= Pak::g_nMaxPath ||
            !pak.OpenPack(binding.c_str(), archive, Pak::FLAGS_PATH_REAL)) return 0;

        struct Mount
        {
            Pak& pak;
            const char* archive;
            bool& closed;
            ~Mount() { closed = pak.ClosePack(archive, Pak::FLAGS_PATH_REAL); }
        };
        bool closed = false;
        int extracted = 0;
        try
        {
            const Mount mount{pak, archive, closed};
            extracted = pak.ExtractPack(archive);
        }
        catch (...) { return 0; }
        return closed ? extracted : 0;
    }
}
