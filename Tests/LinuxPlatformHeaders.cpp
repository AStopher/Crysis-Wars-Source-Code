// Compile with the Linux x86-64 SDK flags used by the game and by the launcher.
#include <cstddef>
#include <type_traits>
#include <CryModuleDefs.h>
#define eCryModule eCryM_Game
#include <platform.h>

static_assert(sizeof(void*) == 8);
static_assert(sizeof(DWORD) == 4 && std::is_unsigned_v<DWORD>);
static_assert(sizeof(LONG) == 4 && std::is_signed_v<LONG>);
static_assert(std::is_same_v<LPDWORD, DWORD*> && std::is_same_v<PLONG, LONG*>);
static_assert(sizeof(DWORD_PTR) == sizeof(void*) && std::is_unsigned_v<DWORD_PTR>);
static_assert(sizeof(LONG_PTR) == sizeof(void*) && std::is_signed_v<LONG_PTR>);
static_assert(sizeof(SIZE_T) == sizeof(void*) && std::is_unsigned_v<SIZE_T>);
static_assert(std::is_same_v<unsigned __int64, UINT64> && sizeof(UINT64) == 8);
static_assert(sizeof(LARGE_INTEGER) == 8 && offsetof(LARGE_INTEGER, HighPart) == 4);
static_assert(sizeof(FILETIME) == 8 && offsetof(FILETIME, dwHighDateTime) == 4);
static_assert(FILE_ATTRIBUTE_DIRECTORY == 0x10);
