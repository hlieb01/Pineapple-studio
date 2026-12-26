extern "C" {
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}
#include <iostream>
#include <string>

int main(int argc,char** argv) {
    if(argc==2 && std::string(argv[1])=="--version") {
        std::cout << LUA_RELEASE << '\n'; return 0;
    }
    if(argc!=2) { std::cerr << "Usage: PineappleLua <file.lua>\n"; return 1; }
    lua_State* state=luaL_newstate();
    if(!state) return 1;
    luaL_openlibs(state);
    int result=luaL_dofile(state,argv[1]);
    if(result!=LUA_OK) std::cerr << (lua_tostring(state,-1)?lua_tostring(state,-1):"Lua error") << '\n';
    lua_close(state);
    return result==LUA_OK?0:1;
}
