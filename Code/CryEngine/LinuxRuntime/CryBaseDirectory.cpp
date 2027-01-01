#include "CryBaseDirectory.h"

#include <cerrno>
#include <climits>
#include <cstring>
#include <strings.h>
#include <unistd.h>

namespace
{
    char startupDirectory[PATH_MAX];
    int captureError;

    struct CaptureDirectory
    {
        CaptureDirectory()
        {
            // Initialize only our own storage. A host which exports the same ABI
            // may already have initialized its directory before loading the DSO.
            if (!getcwd(startupDirectory, sizeof(startupDirectory)))
            {
                captureError = errno;
                startupDirectory[0] = '\0';
                return;
            }

            char* leaf = std::strrchr(startupDirectory, '/');
            if (leaf && (!strcasecmp(leaf, "/Bin32") || !strcasecmp(leaf, "/Bin64")))
            {
                // For /Bin64 the parent is /, not the empty string.
                leaf[leaf == startupDirectory ? 1 : 0] = '\0';
            }
        }
    } captureDirectory;
}

extern "C"
{
    __attribute__((visibility("default"))) char* fopenwrapper_basedir = startupDirectory;
    __attribute__((visibility("default"))) std::size_t fopenwrapper_basedir_maxsize = sizeof(startupDirectory);

    __attribute__((visibility("default"))) bool CryLinuxEnterGameDirectory() noexcept
    {
        if (!fopenwrapper_basedir || fopenwrapper_basedir[0] != '/')
        {
            errno = fopenwrapper_basedir == startupDirectory && captureError ? captureError : EINVAL;
            return false;
        }
        // Changing process cwd belongs to explicit dedicated startup, not dlopen.
        return chdir(fopenwrapper_basedir) == 0;
    }
}
