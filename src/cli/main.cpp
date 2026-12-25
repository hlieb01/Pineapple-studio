#include "tools/commands.h"
#include <iostream>
#include <locale>
#ifdef _WIN32
#include "textio.h"
#include <shellapi.h>
#endif

int main(int argc,char** argv) {
    try { std::locale::global(std::locale("")); } catch(...) {}
    std::filesystem::path root=std::filesystem::current_path();
    std::vector<std::string> args;
#ifdef _WIN32
    int count=0; auto wide=CommandLineToArgvW(GetCommandLineW(),&count);
    if(wide) { for(int i=1;i<count;++i) args.push_back(ToUtf8(wide[i])); LocalFree(wide); }
#else
    for(int i=1;i<argc;++i) args.emplace_back(argv[i]);
#endif
    if(args.size()>=2 && args[0]=="--root") { root=std::filesystem::u8path(args[1]); args.erase(args.begin(),args.begin()+2); }
    if(!args.empty() && args[0]=="--version") {
#ifdef PINEAPPLE_DEBUG_CONSOLE
        std::cout << "PineappleDebugConsole 0.3.0\n";
#else
        std::cout << "PineappleCLI 0.3.0\n";
#endif
        return 0;
    }
#ifdef PINEAPPLE_DEBUG_CONSOLE
    bool interactive=args.empty();
#else
    bool interactive=args.size()==1 && args[0]=="console";
#endif
    if(interactive) {
        std::cout << "PineappleDebugConsole. Type help or exit.\n";
        std::string line;
        while(std::cout << "pineapple> " && std::getline(std::cin,line)) {
            if(line=="exit" || line=="quit") break;
            try { std::cout << RunPineappleCommand(SplitCommand(line),root) << '\n'; }
            catch(const std::exception& e) { std::cout << "Error: " << e.what() << '\n'; }
        }
        return 0;
    }
    if(args.empty()) args={"help"};
    auto result=RunPineappleCommand(args,root); std::cout << result << '\n';
    return result.rfind("Error:",0)==0 || result.rfind("Unknown command",0)==0?1:0;
}
