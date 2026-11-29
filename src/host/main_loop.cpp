#include "SDL3/SDL_gpu.h"
#include "SDL3/SDL_init.h"
#include "SDL3/SDL_stdinc.h"
#include "SDL3/SDL_timer.h"
#include <cstddef>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <fileapi.h>
#include <iostream>
#include <libloaderapi.h>
#include <minwinbase.h>
#include <minwindef.h>
#include <winnt.h>
#include "api.h"
#include "imgui/dl_imgui_utils.h"
#include "structs/Camera3d.h"

#if (_WIN32)
    #include <windows.h>
    HMODULE gameLib {};
    ULARGE_INTEGER lastWriteTime{};
#endif

GameApi gameApi {};
static constexpr int width {1280};
static constexpr int height {720};

SDL_Window* window {nullptr};
SDL_GPUDevice* device{nullptr};
Camera3d camera{};

Uint64 lastTime {0};
double deltaTime {0.0f};

double TIME_COUNTER{0.0};
double FRAME_COUNT{0.0};
double targetTimePerFrame {0.16};

bool running {true};
int hotReloadCount {0};

void SetTargetFPS(int fps)
{
    targetTimePerFrame = 1.0/static_cast<double>(fps);
}

#if HOT_RELOAD == 1
void LoadApiFunctions()
{
#if (_WIN32) 
    // Load dynamically imported functions into GameApi 
    CopyFileA(GAME_LIB_PATH, GAME_LIB_PATH ".tmp", false);
    gameLib = LoadLibraryA(GAME_LIB_PATH ".tmp");
    FARPROC onLoad {GetProcAddress(gameLib, "OnLoad")};
    gameApi.OnLoad = reinterpret_cast<void(*)(int&)>(onLoad);
    FARPROC onUpdate {GetProcAddress(gameLib, "OnUpdate")};
    gameApi.OnUpdate = reinterpret_cast<void(*)()>(onUpdate);
    gameApi.OnLoad(hotReloadCount);

    // Get the file attribute data of the lib
    WIN32_FILE_ATTRIBUTE_DATA data {};
    GetFileAttributesExA(GAME_LIB_PATH, GetFileExInfoStandard, &data);
    lastWriteTime.HighPart = data.ftLastWriteTime.dwHighDateTime;
    lastWriteTime.LowPart = data.ftLastWriteTime.dwLowDateTime;

#else
#endif
}

void CheckAndReload()
{
    #if (_WIN32)

    WIN32_FILE_ATTRIBUTE_DATA data {};
    GetFileAttributesExA(GAME_LIB_PATH, GetFileExInfoStandard, &data);
    ULARGE_INTEGER tim {
        .LowPart = data.ftLastWriteTime.dwLowDateTime,
        .HighPart = data.ftLastWriteTime.dwHighDateTime,
    };

    if(tim.QuadPart != lastWriteTime.QuadPart)
    {
        FreeLibrary(gameLib);
        CopyFileA(GAME_LIB_PATH, GAME_LIB_PATH ".tmp", false);
        gameLib = LoadLibraryA(GAME_LIB_PATH);
        FARPROC onLoad {GetProcAddress(gameLib, "OnLoad")};
        gameApi.OnLoad = reinterpret_cast<void(*)(int&)>(onLoad);
        FARPROC onUpdate {GetProcAddress(gameLib, "OnUpdate")};
        gameApi.OnUpdate = reinterpret_cast<void(*)()>(onUpdate);
        gameApi.OnLoad(hotReloadCount);
        lastWriteTime.QuadPart = tim.QuadPart;
    }
    #else
    #endif
}
#endif

bool InitApp() {
    std::cout << "App initialised\n";
    if(!SDL_InitSubSystem(SDL_INIT_VIDEO)){
        SDL_Log("Failed to init video: %s", SDL_GetError());
        return false;
    }

    //SDL_SetHint("SDL_RENDER_VSYNC", "1");
    window = SDL_CreateWindow("Low Level Game", width, height, SDL_WINDOW_RESIZABLE);
    if(!window) {
        SDL_Log("Failed to initialise window: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    //SDL_SetRenderLogicalPresentation(renderer, GAMEWIDTH, GAMEHEIGHT, SDL_LOGICAL_PRESENTATION_LETTERBOX);

    SDL_ShowWindow(window);

    SDL_RaiseWindow(window);

        // Set flags for the shader formats which this program can use
    SDL_GPUShaderFormat gpuFlags {SDL_GPU_SHADERFORMAT_SPIRV|SDL_GPU_SHADERFORMAT_DXIL|SDL_GPU_SHADERFORMAT_MSL};

    // Create a truct which interfaces with a GPU device which meets the criteria establishefd in the flags
    device = SDL_CreateGPUDevice(gpuFlags, true, NULL);
    if (device == nullptr){
        SDL_Log("Coudn't create GPU Device: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    // Links the GPU device to a specific window
    if(!SDL_ClaimWindowForGPUDevice(device, window)){
        SDL_Log("Couldn't claim window for GPU device: %s\n", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    SDL_GPUSwapchainComposition swapchainComposition {SDL_GPU_SWAPCHAINCOMPOSITION_SDR};

    // Check to see if MAILBOX present mode is supported
    bool supportsImmediate {SDL_WindowSupportsGPUPresentMode(device, window, SDL_GPU_PRESENTMODE_IMMEDIATE)};

    // after claiming the window
    SDL_SetGPUSwapchainParameters(device, window, swapchainComposition, supportsImmediate ? SDL_GPU_PRESENTMODE_IMMEDIATE : SDL_GPU_PRESENTMODE_VSYNC);

    InitImgui(device, window);

    #if HOT_RELOAD==1
        LoadApiFunctions();
    #endif

    return SDL_APP_CONTINUE;
}

bool HandleEvent(SDL_Event& event)
{

    ImGui_ImplSDL3_ProcessEvent(&event);
    switch(event.type) {
        case (SDL_EVENT_QUIT) : {
            running = false;
        } break;
    }
    return true;
}

bool UpdateApp(float delta){
    SDL_GPUCommandBuffer* commandBuffer {SDL_AcquireGPUCommandBuffer(device)};
    if (commandBuffer == nullptr) {
        SDL_Log("Could not acquire command buffer from gpu: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    SDL_GPUTexture* swapChainTexture;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(commandBuffer, window, &swapChainTexture, NULL, NULL))
    {
        SDL_Log("Couldn't acquire swapchain texture: %s", SDL_GetError());
        return SDL_APP_FAILURE;
    }
    if (swapChainTexture != nullptr)
    {
        /* PREPARE INFO STRUCTS*/
        SDL_GPUColorTargetInfo targetInfo {
            .texture = swapChainTexture,
            .clear_color = SDL_FColor{0.0f, 0.0f, 0.0f, 1.0f},
            .load_op = SDL_GPU_LOADOP_CLEAR,
            .store_op = SDL_GPU_STOREOP_STORE,
        };
        /* START RENDER PASS*/
        PrepareImgui(commandBuffer);
        SDL_GPURenderPass* renderPass {SDL_BeginGPURenderPass(commandBuffer, &targetInfo, 1, nullptr)};
        /* BIND PIPELINES AND DRAW */
        gameApi.OnUpdate();

        RenderImgui(commandBuffer, renderPass);
        SDL_EndGPURenderPass(renderPass);
        SDL_SubmitGPUCommandBuffer(commandBuffer);
    }
    CheckAndReload();
    return SDL_APP_CONTINUE;
}

void QuitApp(){
    QuitImgui();
    SDL_ReleaseWindowFromGPUDevice(device, window);
    SDL_DestroyWindow(window);
    SDL_DestroyGPUDevice(device);
}

int main (int argc, char* argv[])
{
    InitApp();

    SetTargetFPS(60);
 
    const Uint64 countPerSecond {SDL_GetPerformanceFrequency()};

    SDL_Event event;
    while(running)
    {
        Uint64 currentTime {SDL_GetPerformanceCounter()};
        double deltaTime {static_cast<double>(currentTime - lastTime) / countPerSecond};
        lastTime = currentTime;
        TIME_COUNTER += deltaTime;
        FRAME_COUNT += 1.0;
        if(TIME_COUNTER >= 1.0)
        {
            FRAME_COUNT /= TIME_COUNTER;
            char fpsCount[5];
            sprintf(fpsCount, "%.2f", FRAME_COUNT);
            SDL_SetWindowTitle(window, fpsCount);
            FRAME_COUNT = 0.0;
            TIME_COUNTER = 0.0;
        }
        while(SDL_PollEvent(&event))
        {
            HandleEvent(event);
        }
        //PrepareRenderer();
        UpdateApp(deltaTime);
        //RenderApp();
        
        Uint64 endTime {SDL_GetPerformanceCounter()};
        double frameDiff {static_cast<double>(endTime - currentTime)};
        double frameDelta {frameDiff / (double)countPerSecond};
        
        if(frameDelta < targetTimePerFrame)
        {
            SDL_Delay((targetTimePerFrame - frameDelta) * 1e3);
        }
    }

    QuitApp();

    return 0;
}