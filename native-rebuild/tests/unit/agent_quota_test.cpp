#include "platform/windows/agent_quota/agent_quota_view.h"
#include <windows.h>
#include <objbase.h>
#include <algorithm>
#include <array>
#include <fstream>
#include <iostream>

namespace fs=std::filesystem;
using namespace lume;
struct Fixture {
    fs::path dir;
    ~Fixture(){std::error_code error;fs::remove_all(dir,error);}
};
int main(){
    const auto dir=fs::temp_directory_path()/(L"lume-agent-quota-"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64()));
    if(!fs::create_directory(dir))return 1;
    Fixture fixture{dir};
    std::ofstream(dir/"gemini.json")<<R"({"source":"demo","quota":{"gemini-5h":{"remaining_fraction":0.75},"gemini-weekly":{"remaining_fraction":0.2},"3p-5h":{"remaining_fraction":0.5},"3p-weekly":{"remaining_fraction":0}}})";
    std::ofstream(dir/"codex.json")<<R"({"source":"demo","five_hour":{"used_percentage":36},"weekly":{"used_percentage":99,"resets_at":1}})";
    std::ofstream(dir/"claude.json")<<"{}";
    auto snapshot=agent_quota::BuildSnapshotFromDisk(dir);
    const std::array<std::optional<double>,8> expected{75,20,50,0,64,100,std::nullopt,std::nullopt};
    if(!snapshot.live||!snapshot.demo||snapshot.items.size()!=expected.size())return 2;
    for(size_t i=0;i<expected.size();++i)if(snapshot.items[i].pct!=expected[i]){
        std::cerr<<"Unexpected quota in slot "<<i<<'\n';return 3;
    }
    using namespace platform::windows;
    if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))return 4;
    {
        WidgetCanvas canvas;WidgetBitmap bitmap;
        if(!canvas.Begin(400,318,96))return 5;
        DrawAgentQuota(canvas,400,318,snapshot);
        if(!canvas.Finish(bitmap)||bitmap.width!=400||bitmap.height!=318)return 6;
        // First-row fills must retain the provider blue and low-quota red.
        if(std::find(bitmap.pixels.begin(),bitmap.pixels.end(),0xff58b3ffu)==bitmap.pixels.end()||
           std::find(bitmap.pixels.begin(),bitmap.pixels.end(),0xffff7a7au)==bitmap.pixels.end())return 7;
    }
    CoUninitialize();
    std::ofstream(dir/"config.json")<<R"({"show":["claude","3p","antigravity-claude"]})";
    std::ofstream(dir/"claude.json")<<R"({"five_hour":{"used_percentage":9}})";
    auto selected=agent_quota::BuildSnapshotFromDisk(dir);
    if(selected.demo||selected.items.size()!=4||selected.items[0].label!=L"Claude 5h"||
       selected.items[0].pct!=91||selected.items[2].label!=L"AG Claude 5h")return 8;
    return 0;
}
