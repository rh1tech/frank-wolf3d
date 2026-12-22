// Locates the game files: a list of directories to look in and a file lookup
// that tolerates the usual case variations of the file names.

#include "wl_def.h"

#include <sys/stat.h>

#define DIR_SEPARATOR_S "/"

#ifndef WOLF_ROOT       // tools/host_game.sh
#define WOLF_ROOT ""
#endif

const char *datadirs[MAXDATADIRS];
int numdatadirs;
const char *datadir = ".";

// Returns a newly allocated string with the N strings of S joined, the program ends if one of them is NULL.
static char *joinstrings (const char *const s[], size_t n)
{
    size_t length = 1;      // start with 1 for the null terminator

    for (size_t i = 0; i < n; i++)
    {
        if (s[i] == NULL)
            Quit("Argument %d of a string join is NULL", (int) i + 1);

        length += strlen(s[i]);
    }

    char *const result = (char *) malloc(length);
    if (result == NULL)
        Quit("Out of memory");

    char *end = result;
    for (size_t i = 0; i < n; i++)
    {
        const size_t len = strlen(s[i]);

        memcpy(end, s[i], len);
        end += len;
    }
    *end = '\0';

    return result;
}

// Joins directory, name and extension to a newly allocated path.
static char *joinpath (const char *dir, const char *name, const char *ext)
{
    const char *const parts[] = { dir, DIR_SEPARATOR_S, name, ext };

    return joinstrings(parts, sizeof(parts) / sizeof(parts[0]));
}

#ifndef S_ISDIR
#define S_ISDIR(mode) (((mode) & S_IFMT) == S_IFDIR)
#endif

// Returns true if the path exists and is not a directory.
static bool fileexists (const char *path)
{
    struct stat statbuf;

    return stat(path, &statbuf) == 0 && !S_ISDIR(statbuf.st_mode);
}

// Returns the file name part of a path, nothing is allocated.
static const char *filepart (const char *path)
{
    const char *last = strrchr(path, '/');


    return last != NULL ? last + 1 : path;
}

// Changes a string to lowercase, only the letters A to Z are affected.
static void lowerstring (char *s)
{
    for (; *s; s++)
        if (*s >= 'A' && *s <= 'Z')
            *s += 'a' - 'A';
}

// Changes a string to uppercase, only the letters a to z are affected.
static void upperstring (char *s)
{
    for (; *s; s++)
        if (*s >= 'a' && *s <= 'z')
            *s -= 'a' - 'A';
}

// Check if a file exists by probing for common case variations of its filename.
// Returns a newly allocated string that the caller is responsible for freeing.
char *FileCaseExists (const char *path)
{
    char *const dup = strdup(path);
    if (dup == NULL)
        Quit("Out of memory");

    // 0: actual path
    if (fileexists(dup))
        return dup;

    char *const filename = (char *) filepart(dup);

    // 1: lowercase filename, e.g. vswap.wl6
    lowerstring(filename);
    if (fileexists(dup))
        return dup;

    // 2: uppercase filename, e.g. VSWAP.WL6
    upperstring(filename);
    if (fileexists(dup))
        return dup;

    // 3: uppercase basename with lowercase extension, e.g. VSWAP.wl6
    char *const ext = strrchr(dup, '.');
    if (ext != NULL && ext > filename)
    {
        lowerstring(ext + 1);
        if (fileexists(dup))
            return dup;
    }

    // 4: lowercase filename with uppercase first letter, e.g. Vswap.wl6
    if (strlen(filename) > 1)
    {
        lowerstring(filename + 1);
        if (fileexists(dup))
            return dup;
    }

    // 5: no luck
    free(dup);
    return NULL;
}

// Builds the list of directories that are searched for game files.
// frank-wolf3d: the ones src/wolf_games.c looks in, in its order.
void BuildDataDirList (void)
{
    static const char *const dirs[] = { WOLF_ROOT "/wolf3d", WOLF_ROOT "/sod", WOLF_ROOT "/spear", WOLF_ROOT "" };

    for (numdatadirs = 0; numdatadirs < (int) lengthof(dirs); numdatadirs++)
        datadirs[numdatadirs] = dirs[numdatadirs];
}

// Returns true if the directory has a file of this name, in any of the case variations.
static bool hasfile (const char *dir, const char *name, const char *ext)
{
    char *const path = joinpath(dir, name, ext);
    char *const found = FileCaseExists(path);
    const bool exists = found != NULL;

    free(found);
    free(path);
    return exists;
}

// Returns true if the directory has all files of a data set.
// The maps are in gamemaps.* or, without Carmack compression, in maptemp.*.
bool DataSetComplete (const char *dir, const char *ext, const char *graphext)
{
    static const char *const extfiles[] = { "vswap.", "maphead." };
    static const char *const graphfiles[] = { "vgahead.", "vgagraph.", "vgadict.", "audiohed.", "audiot." };

    if (!hasfile(dir, "gamemaps.", ext) && !hasfile(dir, "maptemp.", ext))
        return false;

    for (size_t i = 0; i < sizeof(extfiles) / sizeof(extfiles[0]); i++)
        if (!hasfile(dir, extfiles[i], ext))
            return false;

    for (size_t i = 0; i < sizeof(graphfiles) / sizeof(graphfiles[0]); i++)
        if (!hasfile(dir, graphfiles[i], graphext))
            return false;

    return true;
}

// Returns a newly allocated path of a file in the data directory, the caller has to free it.
// If the file exists under a different case, the path of that file is returned.
char *DataFilePath (const char *name, const char *ext)
{
    char *const path = joinpath(datadir, name, ext);
    char *const found = FileCaseExists(path);

    if (found == NULL)
        return path;

    free(path);
    return found;
}

// Returns a newly allocated string that lists the directories, each one in a line of its own.
char *DataDirListString (void)
{
    size_t length = 2;      // start with 2 for the \n and null terminator

    for (int i = 0; i < numdatadirs; i++)
        length += strlen(datadirs[i]) + 3;      // a newline and two spaces of indentation

    char *const result = (char *) malloc(length);
    if (result == NULL)
        Quit("Out of memory");

    char *end = result;
    *end = '\0';

    for (int i = 0; i < numdatadirs; i++)
        end += snprintf(end, result + length - end, "\n  %s", datadirs[i]);

    end += snprintf(end, result + length - end, "\n");

    return result;
}

// Sets the config directory and creates it if it does not exist.
void SetupConfigDir (void)
{
    struct stat statbuf;

    strcpy(configdir, WOLF_ROOT "/wolf3d");
    if (stat(configdir, &statbuf) != 0)
        mkdir(configdir, 0755);
}

// Returns the path of the config file. The string is allocated on the first call and must not be freed.
// frank-wolf3d: one for each game (its high scores are its own), "frank.wl6"
const char *ConfigFilePath (void)
{
    static char *path;

    if (path == NULL)
        path = joinpath(configdir, "frank.", extension);

    return path;
}
