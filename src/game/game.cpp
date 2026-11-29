#include <iostream>
#include <string>
#include "api.h"

const std::string TEXTGLOB {"After hotloading\n"};
int hotReloadCount {0};

extern "C"{
    GAME_API void* OnLoad(int& i)
    {
        std::cout << "Hot reload no " << ++i << "\n";
        std::cout << TEXTGLOB << "\n";

        return nullptr;
    }

    GAME_API void* OnUpdate()
    {
        //std::cout << "Importing\n";
        return nullptr;
    }
}