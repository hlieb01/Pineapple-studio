#include <angelscript.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>

namespace {
void PrintNumber(int value) { std::cout << value << '\n'; }
void Message(const asSMessageInfo* message,void*) {
    std::cerr << message->section << ':' << message->row << ':' << message->col
              << ": " << message->message << '\n';
}
}
int main(int argc,char** argv) {
    if(argc==2 && std::string(argv[1])=="--version") {
        std::cout << "PineappleScript / AngelScript " << asGetLibraryVersion() << '\n';
        return 0;
    }
    if(argc!=2) { std::cerr << "Usage: PineappleScript <file.as>\n"; return 1; }
    std::ifstream input(argv[1],std::ios::binary);
    if(!input) { std::cerr << "Cannot open script\n"; return 1; }
    std::string source((std::istreambuf_iterator<char>(input)),{});
    auto* engine=asCreateScriptEngine();
    if(!engine) return 1;
    engine->SetMessageCallback(asFUNCTION(Message),nullptr,asCALL_CDECL);
    if(engine->RegisterGlobalFunction("void print(int)",asFUNCTION(PrintNumber),asCALL_CDECL)<0) {
        engine->ShutDownAndRelease(); return 1;
    }
    auto* module=engine->GetModule("game",asGM_ALWAYS_CREATE);
    if(module->AddScriptSection(argv[1],source.c_str(),source.size())<0 || module->Build()<0) {
        engine->ShutDownAndRelease(); return 1;
    }
    auto* main=module->GetFunctionByDecl("void main()");
    if(!main) { std::cerr << "Missing void main()\n"; engine->ShutDownAndRelease(); return 1; }
    auto* context=engine->CreateContext();
    int result=context->Prepare(main);
    if(result>=0) result=context->Execute();
    if(result==asEXECUTION_EXCEPTION) std::cerr << context->GetExceptionString() << '\n';
    context->Release(); engine->ShutDownAndRelease();
    return result==asEXECUTION_FINISHED?0:1;
}
