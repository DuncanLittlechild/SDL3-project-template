#ifndef DL_SDL3_PROJECT_TEMPLATE_HOT_RELOADING_H
#define DL_SDL3_PROJECT_TEMPLATE_HOT_RELOADING_H

#if HOT_RELOAD == 1
#include <atomic>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <thread>
SDL_SharedObject* gameLib {};
SDL_PathInfo lastWriteTime{};
std::atomic_bool libLoaded {false};
std::atomic_bool threadRunning {false};
std::atomic_bool loadSuccess {false};
std::thread t;

// Loads API functions
inline bool LoadApiFunctions()
{
    // Load dynamically imported functions into GameApi 
    if(!SDL_CopyFile(GAME_LIB_PATH, GAME_LIB_PATH ".tmp"))
        return false;
    gameLib = SDL_LoadObject(GAME_LIB_PATH ".tmp");
    if(!gameLib)
        return false;

    SDL_FunctionPointer onLoad {SDL_LoadFunction(gameLib, "OnLoad")};
    if(!onLoad)
        return false;
    gameApi.OnLoad = reinterpret_cast<void*(*)(int&)>(onLoad);
    SDL_FunctionPointer onUpdate {SDL_LoadFunction(gameLib, "OnUpdate")};
    if(!onUpdate)
        return false;
    gameApi.OnUpdate = reinterpret_cast<void*(*)()>(onUpdate);
    gameApi.OnLoad(hotReloadCount);

    // Get the file attribute data of the lib
    SDL_PathInfo data {};
    SDL_GetPathInfo(GAME_LIB_PATH, &data);
    lastWriteTime = data;
    return true;
}

// Threaded function to try and hot load the new library, as a way to check it has generated
inline void TryLoadLib()
{
    libLoaded.store(false);
    int retries {0};
    SDL_SharedObject* tmp{nullptr};
    bool loaded {false};
    while(retries++ < 50)
    {
        tmp = SDL_LoadObject(GAME_LIB_PATH);
        if(tmp)
        {
            SDL_UnloadObject(tmp);
            loaded = true;
            break;
        }
        SDL_Delay(16);
    }
    libLoaded.store(true);

    threadRunning.store(false);
    loadSuccess.store(loaded);
}

// Checks the game lib to see if it has been modified. If it has, spins up a thread which
// repeatedly checks the lib to see if it has finished being generated. Once it has,
// the current lib is unloaded and the new lib is loaded.
inline void CheckAndReload()
{
    SDL_PathInfo data {};
    SDL_GetPathInfo(GAME_LIB_PATH, &data);
    if(data.modify_time != lastWriteTime.modify_time)
    {
        if(libLoaded.load())
        {
            libLoaded.store(false);
            t.join();
            if(!loadSuccess.load())
            {
                printf("Failed to load library\n");
            }
            SDL_UnloadObject(gameLib);
            LoadApiFunctions();
            loadSuccess.store(false);
        }
        else if(!threadRunning.load())
        {
            threadRunning.store(true);
            t = std::thread(TryLoadLib);
        }
    }
}

#define CHECKANDRELOAD() CheckAndReload()
#define LOADAPIFUNCTIONS

#else

#endif
#endif // DL_SDL3_PROJECT_TEMPLATE_HOT_RELOADING_H
