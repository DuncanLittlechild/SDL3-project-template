#ifndef DL_SDL3_PROJECT_TEMPLATE_API_H
#define DL_SDL3_PROJECT_TEMPLATE_API_H

struct GameData;

// Functions to pass from the executable layer to the game layer
struct EngineApi {

};

// Functions to import from the game layer to the executable layer
struct GameApi {
    void* (*OnLoad)(int& i);
    void* (*OnUpdate)();
};

#endif // DL_SDL3_PROJECT_TEMPLATE_API_H
