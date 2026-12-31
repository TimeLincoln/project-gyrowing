// make.c: from the player's own copy of the game to the program. In order: a disc image or Cemu archive is unpacked
// (kit/bin/wwhd-extract), the game's code translated to C (kit/bin/translator), that compiled (kit/cc) and linked with
// the port's own parts, which the package has ready (kit/native). Nothing of the game is in the package.
// After Cubello's (same author). A folder with the game already unpacked is used where it is.
//   home/game   an image's files   home/bin   the program   home/make   while it is being made
//   home/game-folder   where the game's files are
#include "make.h"

#include <stdarg.h>
#include <stdio.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define EXE ".exe"
#define TARGET "x86_64-w64-windows-gnu"
#else
#include <sys/resource.h>
#define EXE ""
#define TARGET "x86_64-linux-gnu"
#endif

#define RPX "code/PRJ_030.rpx"

char kit[FOLDER_MAX], home[FOLDER_MAX];
static char make[FOLDER_MAX + 8];
static SDL_Thread *thread;
static SDL_Mutex *lock;
static SDL_AtomicInt stop, state;
static int percent_now;
static char said_now[256], source[PATH_SIZE], game[PATH_SIZE];
static const char *step_name = "";

static bool say(int percent, const char *format, ...) // false: the maker has been stopped
{
    va_list a;
    va_start(a, format);
    SDL_LockMutex(lock);
    percent_now = percent;
    SDL_vsnprintf(said_now, sizeof said_now, format, a);
    SDL_UnlockMutex(lock);
    va_end(a);
    return !SDL_GetAtomicInt(&stop);
}
static bool fail(const char *format, ...)
{
    va_list a;
    va_start(a, format);
    SDL_LockMutex(lock);
    SDL_vsnprintf(said_now, sizeof said_now, format, a);
    SDL_UnlockMutex(lock);
    va_end(a);
    return false;
}

// ---- files

static SDL_EnumerationResult SDLCALL remove_one(void *unused, const char *folder, const char *name)
{
    char p[PATH_SIZE];
    SDL_PathInfo info;
    SDL_snprintf(p, sizeof p, "%s%s", folder, name);
    // A link is removed, not followed: SDL_RemovePath takes a link, and fails on a folder that holds something.
    if (!SDL_RemovePath(p) && SDL_GetPathInfo(p, &info) && info.type == SDL_PATHTYPE_DIRECTORY) {
        SDL_EnumerateDirectory(p, remove_one, unused);
        SDL_RemovePath(p);
    }
    return SDL_ENUM_CONTINUE;
}
static void remove_tree(const char *folder) // only ever the maker's own folders
{
    SDL_EnumerateDirectory(folder, remove_one, NULL);
    SDL_RemovePath(folder);
}

static const char *copy_to;
static SDL_EnumerationResult SDLCALL copy_one(void *from, const char *folder, const char *name)
{
    char in[PATH_SIZE], out[PATH_SIZE];
    SDL_PathInfo info;
    SDL_snprintf(in, sizeof in, "%s%s", folder, name);
    SDL_snprintf(out, sizeof out, "%s%s", copy_to, in + SDL_strlen(from));
    if (!SDL_GetPathInfo(in, &info))
        return SDL_ENUM_FAILURE;
    if (info.type == SDL_PATHTYPE_DIRECTORY)
        return SDL_CreateDirectory(out) && SDL_EnumerateDirectory(in, copy_one, from) ? SDL_ENUM_CONTINUE : SDL_ENUM_FAILURE;
    return SDL_CopyFile(in, out) ? SDL_ENUM_CONTINUE : SDL_ENUM_FAILURE;
}
static bool copy_tree(const char *from, const char *to)
{
    copy_to = to;
    return (SDL_CreateDirectory(to) && SDL_EnumerateDirectory(from, copy_one, (void *)from)) ||
           fail("Could not write to the game's folder: %s", SDL_GetError());
}

// what a failed step's exit code means, where it is known
static void explain(int code)
{
    if (!SDL_strcmp(step_name, "unpack")) {
        static const char *const why[] = {
            [3] = "The disc key is missing. Put <image name>.key or keys.txt beside the image.",
            [4] = "The disc key is not this image's.",
            [5] = "The Wii U common key is missing. Put common.key beside the image, or add it to keys.txt.",
            [6] = "The Wii U common key is wrong.",
            [7] = "This is not a Wii U disc image or archive.",
            [8] = "The image is damaged.",
            [9] = "The game could not be written. Is the disk full?",
            [10] = "The archive does not hold the game.",
        };
        if (code > 0 && code < (int)SDL_arraysize(why) && why[code]) {
            fail("%s", why[code]);
            return;
        }
    }
    fail("A step failed (%d). See make-error.txt in %s", code, home);
}

// ---- programs

enum { JOBS = 32, ARGS = 64 };
typedef struct {
    SDL_Process *process;
    SDL_IOStream *log;
    char log_file[PATH_SIZE];
#ifdef _WIN32
    HANDLE handle; // SDL does not tell how a program without a console window ended
#endif
} Job;

static bool job_start(Job *j, int number, const char *folder, const char **args)
{
    SDL_snprintf(j->log_file, sizeof j->log_file, "%s/log-%d.txt", make, number);
    j->process = NULL;
    j->log = SDL_IOFromFile(j->log_file, "wb");
    if (!j->log)
        return fail("Could not write to the game's folder: %s", SDL_GetError());
    SDL_Environment *env = SDL_CreateEnvironment(true);
#ifdef _WIN32
    SDL_SetEnvironmentVariable(env, "TEMP", make, true); // the translator unpacks itself there
    SDL_SetEnvironmentVariable(env, "TMP", make, true);
#else
    char libraries[PATH_SIZE];
    SDL_snprintf(libraries, sizeof libraries, "%s/cc/lib", kit);
    SDL_SetEnvironmentVariable(env, "LD_LIBRARY_PATH", libraries, true);
    SDL_SetEnvironmentVariable(env, "TMPDIR", make, true); // the translator unpacks itself there
#endif
    SDL_SetEnvironmentVariable(env, "RECOMP_GAME", "sfz", true);
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)args);
    SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, env);
    SDL_SetStringProperty(p, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, folder);
    SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(p, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_REDIRECT);
    SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_STDOUT_POINTER, j->log);
    SDL_SetBooleanProperty(p, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
#ifdef _WIN32
    SDL_SetBooleanProperty(p, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true); // no console window
#endif
    j->process = SDL_CreateProcessWithProperties(p);
#ifdef _WIN32
    j->handle = j->process ? OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE,
        (DWORD)SDL_GetNumberProperty(SDL_GetProcessProperties(j->process), SDL_PROP_PROCESS_PID_NUMBER, 0)) : NULL;
#endif
    SDL_DestroyProperties(p);
    SDL_DestroyEnvironment(env);
    if (!j->process) {
        SDL_CloseIO(j->log);
        return fail("%s could not be started: %s", args[0] + SDL_strlen(kit), SDL_GetError());
    }
    return true;
}
static bool job_ended(Job *j, bool *good) // good is left alone if it went well
{
    int code = 0;
    if (!SDL_WaitProcess(j->process, false, &code))
        return false;
#ifdef _WIN32
    DWORD ended = 1;
    GetExitCodeProcess(j->handle, &ended);
    CloseHandle(j->handle);
    code = (int)ended;
#endif
    SDL_DestroyProcess(j->process);
    j->process = NULL;
    SDL_CloseIO(j->log);
    if (code == 0)
        SDL_RemovePath(j->log_file);
    else if (*good) { // what it said is kept
        char p[PATH_SIZE];
        *good = false;
        if (SDL_GetAtomicInt(&stop))
            return true;
        SDL_snprintf(p, sizeof p, "%s/make-error.txt", home);
        SDL_CopyFile(j->log_file, p);
        explain(code);
    }
    return true;
}

// Runs count programs, `jobs` at a time; args(i, list, text) writes the i-th one's arguments.
typedef void Args(int i, const char **args, char text[4][PATH_SIZE]);
static bool run(Args *args, int count, int jobs, const char *folder, int from, int to, const char *what)
{
    static Job job[JOBS];
    static char text[4][PATH_SIZE];
    bool good = true;
    int next = 0, running = 0, done = 0;
    SDL_zeroa(job);
    while (running || (good && next < count)) {
        bool go = say(from + (to - from) * done / count, count > 1 ? "%s %d/%d" : "%s", what, done, count);
        for (int i = 0; i < jobs; i++) {
            if (!job[i].process && good && go && next < count) {
                const char *list[ARGS] = {0};
                args(next, list, text);
                good = job_start(&job[i], next++, folder, list);
                running += good;
            } else if (job[i].process) {
                if (!go || !good)
                    SDL_KillProcess(job[i].process, true);
                if (job_ended(&job[i], &good))
                    running--, done++;
            }
        }
        if (!go && !running)
            return false;
        SDL_Delay(15);
    }
    return good;
}

// ---- the game's files

static bool is_folder(const char *folder)
{
    char p[PATH_SIZE];
    SDL_snprintf(p, sizeof p, "%s/" RPX, folder);
    return SDL_GetPathInfo(p, NULL);
}
static bool is_image(const char *file)
{
    const char *dot = SDL_strrchr(file, '.');
    return dot && (!SDL_strcasecmp(dot, ".wux") || !SDL_strcasecmp(dot, ".wud") || !SDL_strcasecmp(dot, ".wua"));
}

bool source_check(const char *what, char *why, size_t size)
{
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(what, &info))
        SDL_strlcpy(why, "This cannot be opened.", size);
    else if (info.type == SDL_PATHTYPE_DIRECTORY ? is_folder(what) : is_image(what))
        return true;
    else
        SDL_strlcpy(why, info.type == SDL_PATHTYPE_DIRECTORY ? "This folder has no " RPX " in it."
                                                             : "Not a .wux, .wud or .wua file.", size);
    return false;
}

bool source_find(const char *folder, char *found, size_t size)
{
    int count = 0;
    bool good = false;
    char **names = SDL_GlobDirectory(folder, NULL, 0, &count);
    for (int i = 0; names && i < count && !good; i++) {
        char why[128];
        if (SDL_strchr(names[i], '/')) // only what is right beside the program
            continue;
        SDL_snprintf(found, size, "%s/%s", folder, names[i]);
        good = source_check(found, why, sizeof why);
    }
    SDL_free(names);
    if (!good)
        found[0] = 0;
    return good;
}

bool game_folder(char *out, size_t size) // where the game's files are, if they are there
{
    char p[PATH_SIZE];
    SDL_snprintf(p, sizeof p, "%s/game-folder", home);
    char *s = SDL_LoadFile(p, NULL);
    SDL_strlcpy(out, s ? s : "", size);
    SDL_free(s);
    for (char *e; (e = SDL_strpbrk(out, "\r\n"));)
        *e = 0;
    if (!out[0] || !is_folder(out))
        SDL_snprintf(out, size, "%s/game", home); // a portable install that has been moved
    return is_folder(out);
}

// ---- the steps

static bool one(Args *args, const char *folder, int from, const char *what, const char *kind)
{
    step_name = kind;
    return run(args, 1, 1, folder, from, from, what);
}

static void unpack_args(int i, const char **a, char t[4][PATH_SIZE])
{
    (void)i;
    SDL_snprintf(t[0], PATH_SIZE, "%s/bin/wwhd-extract" EXE, kit);
    SDL_snprintf(t[1], PATH_SIZE, "%s/game", make);
    a[0] = t[0], a[1] = "extract", a[2] = source, a[3] = t[1];
}
static void translate_args(int i, const char **a, char t[4][PATH_SIZE])
{
    (void)i;
    SDL_snprintf(t[0], PATH_SIZE, "%s/bin/translator" EXE, kit);
    SDL_snprintf(t[1], PATH_SIZE, "%s/" RPX, game);
    a[0] = t[0], a[1] = t[1], a[2] = "gen";
}

typedef struct {
    char *file;
    Uint64 size;
} Source;
static Source *sources;
static int source_count;
static void compile_args(int i, const char **a, char t[4][PATH_SIZE])
{
    SDL_snprintf(t[0], PATH_SIZE, "%s/cc/bin/clang" EXE, kit);
    SDL_snprintf(t[1], PATH_SIZE, "--sysroot=%s/cc/sysroot", kit);
    SDL_snprintf(t[2], PATH_SIZE, "@%s/cc.txt", kit);
    SDL_snprintf(t[3], PATH_SIZE, "o/%d.o", i);
    const char *list[] = {t[0], "--target=" TARGET, t[1], t[2], "-I", "gen", "-c", sources[i].file, "-o", t[3]};
    SDL_memcpy(a, list, sizeof list);
}
static void link_args(int i, const char **a, char t[4][PATH_SIZE])
{
    (void)i;
    SDL_snprintf(t[0], PATH_SIZE, "%s/cc/bin/clang" EXE, kit);
    SDL_snprintf(t[1], PATH_SIZE, "--sysroot=%s/cc/sysroot", kit);
    SDL_snprintf(t[2], PATH_SIZE, "@%s/link.txt", make);
    a[0] = t[0], a[1] = "--target=" TARGET, a[2] = t[1], a[3] = t[2];
}

static int SDLCALL larger(const void *a, const void *b)
{
    Uint64 x = ((const Source *)a)->size, y = ((const Source *)b)->size;
    return x < y ? 1 : x > y ? -1 : 0;
}
static bool find_sources(void)
{
    char p[PATH_SIZE];
    int count = 0;
    SDL_snprintf(p, sizeof p, "%s/gen", make);
    char **names = SDL_GlobDirectory(p, "*.c", 0, &count);
    sources = SDL_calloc((size_t)count + 1, sizeof *sources);
    source_count = 0;
    for (int i = 0; names && i < count; i++) {
        SDL_PathInfo info = {0};
        SDL_snprintf(p, sizeof p, "%s/gen/%s", make, names[i]);
        SDL_GetPathInfo(p, &info);
        SDL_asprintf(&sources[source_count].file, "gen/%s", names[i]);
        sources[source_count++].size = info.size;
    }
    SDL_free(names);
    SDL_qsort(sources, (size_t)source_count, sizeof *sources, larger); // the longest first: they end together
    return source_count > 10 || fail("The translated game is not complete.");
}
// kit/link.txt with the game's objects where it says @GAME@, and the package's folder for @KIT@
static bool write_link_file(void)
{
    char p[PATH_SIZE];
    SDL_snprintf(p, sizeof p, "%s/link.txt", kit);
    char *all = SDL_LoadFile(p, NULL);
    if (!all)
        return fail("The package is not complete.");
    SDL_snprintf(p, sizeof p, "%s/link.txt", make);
    SDL_IOStream *f = SDL_IOFromFile(p, "wb");
    if (!f) {
        SDL_free(all);
        return fail("Could not write to the game's folder: %s", SDL_GetError());
    }
    char *save = NULL;
    for (char *line = SDL_strtok_r(all, "\n", &save); line; line = SDL_strtok_r(NULL, "\n", &save)) {
        if (!SDL_strcmp(line, "@GAME@")) {
            for (int i = 0; i < source_count; i++)
                SDL_IOprintf(f, "\"%s/o/%d.o\"\n", make, i);
        } else if (!SDL_strncmp(line, "@KIT@/", 6)) {
            SDL_IOprintf(f, "\"%s/%s\"\n", kit, line + 6);
        } else {
            SDL_IOprintf(f, "%s\n", line);
        }
    }
    SDL_IOprintf(f, "-o\n\"%s/bin/starfoxzero" EXE "\"\n", make);
    SDL_free(all);
    return SDL_CloseIO(f) || fail("Could not write to the game's folder: %s", SDL_GetError());
}

static bool make_game(void)
{
    char a[PATH_SIZE], b[PATH_SIZE];
    // a compile takes up to about 1.5 GB
    int jobs = SDL_min(SDL_min(SDL_GetNumLogicalCPUCores(), SDL_GetSystemRAM() / 1536), JOBS);
    jobs = SDL_max(jobs, 1);
    SDL_snprintf(make, sizeof make, "%s/make", home);
    SDL_snprintf(a, sizeof a, "%s/make-error.txt", home);
    SDL_RemovePath(a);
    remove_tree(make);
    if (!SDL_CreateDirectory(make))
        return fail("Could not write to the game's folder: %s", SDL_GetError());

    if (source[0] && is_image(source)) {
        if (!one(unpack_args, make, 0, "Unpacking the game (this is the long part for a disc image)", "unpack"))
            return false;
        SDL_snprintf(a, sizeof a, "%s/game", make);
        SDL_snprintf(b, sizeof b, "%s/game", home);
        if (!is_folder(a))
            return fail("That is not Star Fox Zero.");
        remove_tree(b);
        if (!SDL_RenamePath(a, b))
            return fail("Could not write to the game's folder: %s", SDL_GetError());
        SDL_strlcpy(game, b, sizeof game);
    } else if (source[0]) {
        SDL_strlcpy(game, source, sizeof game);
    } else if (!game_folder(game, sizeof game)) {
        return fail("The game's files are not there.");
    }

    SDL_snprintf(a, sizeof a, "%s/o", make);
    SDL_snprintf(b, sizeof b, "%s/bin", make);
    if (!SDL_CreateDirectory(a) || !SDL_CreateDirectory(b))
        return fail("Could not write to the game's folder: %s", SDL_GetError());
    char from[PATH_SIZE], to[PATH_SIZE];
    SDL_snprintf(from, sizeof from, "%s/include", kit);
    SDL_snprintf(to, sizeof to, "%s/include", make);
    if (!copy_tree(from, to))
        return false;
    step_name = "translate";
    if (!one(translate_args, make, 10, "Translating the game's code", "translate"))
        return false;
    step_name = "compile";
    if (!find_sources() || !run(compile_args, source_count, jobs, make, 20, 95, "Compiling") || !write_link_file())
        return false;
    step_name = "link";
    if (!one(link_args, make, 96, "Putting it together", "link"))
        return false;
    if (!say(98, "Finishing"))
        return false;
    SDL_snprintf(a, sizeof a, "%s/files", kit);
    if (!copy_tree(a, b))
        return false;
    SDL_snprintf(a, sizeof a, "%s/bin", home);
    remove_tree(a);
    if (!SDL_RenamePath(b, a))
        return fail("Could not write to the game's folder: %s", SDL_GetError());
    SDL_snprintf(a, sizeof a, "%s/game-folder", home);
    if (!SDL_SaveFile(a, game, SDL_strlen(game)))
        return fail("Could not write to the game's folder: %s", SDL_GetError());
    return say(100, "Done");
}

static int SDLCALL make_thread(void *unused)
{
    (void)unused;
#ifndef _WIN32 // (Windows: the launcher lowers its own class)
    setpriority(PRIO_PROCESS, 0, 10); // this thread, and so its programs
#endif
    bool good = make_game();
    for (int i = 0; i < source_count; i++)
        SDL_free(sources[i].file);
    SDL_free(sources);
    sources = NULL, source_count = 0;
    remove_tree(make);
    SDL_SetAtomicInt(&state, good ? MAKE_DONE : MAKE_FAILED);
    return 0;
}
void make_start(const char *what)
{
    if (!lock)
        lock = SDL_CreateMutex();
    SDL_strlcpy(source, what, sizeof source);
    SDL_SetAtomicInt(&stop, 0);
    SDL_SetAtomicInt(&state, MAKE_BUSY);
    thread = SDL_CreateThread(make_thread, "make", NULL);
    if (!thread)
        fail("%s", SDL_GetError()), SDL_SetAtomicInt(&state, MAKE_FAILED);
}
int make_state(int *percent, char *said, size_t size)
{
    SDL_LockMutex(lock);
    *percent = percent_now;
    SDL_strlcpy(said, said_now, size);
    SDL_UnlockMutex(lock);
    int now = SDL_GetAtomicInt(&state);
    if (now != MAKE_BUSY && thread)
        SDL_WaitThread(thread, NULL), thread = NULL;
    return now;
}
void make_stop(void)
{
    SDL_SetAtomicInt(&stop, 1);
    if (thread)
        SDL_WaitThread(thread, NULL), thread = NULL;
}
