#include "platform/windows/agent_quota/agent_quota_cache.h"
#include <windows.h>
#include <algorithm>
#include <cctype>
#include <fstream>

namespace lume::agent_quota {
Json ReadJson(const std::filesystem::path& path){
    std::error_code error;
    const auto size=std::filesystem::file_size(path,error);
    if(error||size>1024*1024)return {};
    std::ifstream in(path,std::ios::binary);
    std::string bytes(static_cast<size_t>(size),'\0');
    if(!in.read(bytes.data(),static_cast<std::streamsize>(size)))return {};
    return Json::parse(bytes,nullptr,false);
}
const Json& Field(const Json& value,const char* key){
    static const Json missing;
    auto it=value.find(key);
    return it==value.end()?missing:*it;
}
std::string String(const Json& value){return value.is_string()?value.get<std::string>():std::string{};}
std::optional<double> Number(const Json& value){
    if(value.is_number())return value.get<double>();
    return {};
}
std::optional<double> Epoch(const Json& value){
    const auto iso=String(value);
    SYSTEMTIME utc{};
    if(sscanf_s(iso.c_str(),"%4hu-%2hu-%2huT%2hu:%2hu:%2hu",&utc.wYear,&utc.wMonth,&utc.wDay,&utc.wHour,&utc.wMinute,&utc.wSecond)!=6)return {};
    // Both providers emit ISO 8601 timestamps, with optional fractions and
    // either a UTC designator or an explicit offset.
    size_t pos=19;
    if(iso.size()<=pos)return {};
    if(iso[pos]=='.'){
        const auto start=++pos;
        while(pos<iso.size()&&iso[pos]>='0'&&iso[pos]<='9')++pos;
        if(pos==start)return {};
    }
    int offset=0;
    if(pos+1==iso.size()&&iso[pos]=='Z'){}
    else if(pos+6==iso.size()&&(iso[pos]=='+'||iso[pos]=='-')&&iso[pos+3]==':'){
        int hours=0,minutes=0;
        if(sscanf_s(iso.c_str()+pos+1,"%2d:%2d",&hours,&minutes)!=2||hours<0||hours>23||minutes<0||minutes>59)return {};
        offset=(hours*60+minutes)*60*(iso[pos]=='+'?1:-1);
    }else return {};
    FILETIME ft{};
    if(!SystemTimeToFileTime(&utc,&ft))return {};
    ULARGE_INTEGER time{};
    time.LowPart=ft.dwLowDateTime;time.HighPart=ft.dwHighDateTime;
    return static_cast<double>(time.QuadPart/10000000)-11644473600.-offset;
}
namespace {
std::wstring Countdown(std::optional<double> reset,double now){
    if(!reset)return {};
    if(*reset<=now)return L"已重置";
    if(*reset>253402300799.)return {};
    const auto minutes=static_cast<long long>((*reset-now)/60),hours=minutes/60;
    if(hours>=24)return std::to_wstring(hours/24)+L"天"+std::to_wstring(hours%24)+L"时后";
    if(hours)return std::to_wstring(hours)+L"时"+std::to_wstring(minutes%60)+L"分后";
    return std::to_wstring(minutes)+L"分后";
}
struct Group {const char* key;const wchar_t* label;std::uint32_t color;};
constexpr Group groups[]={{"gemini",L"Gemini",0x58b3ff},{"ag-claude",L"AG Claude",0xb89bff},
                          {"codex",L"Codex",0x79e6b3},{"claude",L"Claude",0xffb488}};
void ReadBucket(Item& item,const Json& data,bool gemini,bool week,double now){
    const auto& quota=Field(data,"quota");
    if(!quota.is_object())return;
    for(auto it=quota.begin();it!=quota.end();++it){
        auto key=it.key();
        std::transform(key.begin(),key.end(),key.begin(),[](unsigned char c){return static_cast<char>(std::tolower(c));});
        const auto has=[&](const char* text){return key.find(text)!=std::string::npos;};
        if(has("gemini")!=gemini||(!gemini&&!has("3p")&&!has("anthropic")&&!has("claude")))continue;
        if(!(week?(has("week")||has("7d")):(has("5h")||has("five"))))continue;
        if(auto fraction=Number(Field(*it,"remaining_fraction")))item.pct=std::clamp(*fraction,0.,1.)*100;
        auto reset=Number(Field(*it,"reset_epoch"));
        if(!reset)reset=Epoch(Field(*it,"reset_time"));
        if(!reset)if(auto seconds=Number(Field(*it,"reset_in_seconds")))reset=Number(Field(data,"updated")).value_or(0)+*seconds;
        if(reset&&*reset>=now)item.sub=Countdown(reset,now);
        return;
    }
}
}
Snapshot BuildSnapshotFromDisk(const std::filesystem::path& directory){
    Snapshot result;
    SYSTEM_POWER_STATUS power{};
    if(GetSystemPowerStatus(&power)&&!(power.BatteryFlag&128)&&power.BatteryLifePercent<=100){
        result.hasBattery=true;result.onAC=power.ACLineStatus==1;result.batteryPct=power.BatteryLifePercent;
    }
    const auto gemini=ReadJson(directory/"gemini.json"),codex=ReadJson(directory/"codex.json"),claude=ReadJson(directory/"claude.json");
    const auto config=ReadJson(directory/"config.json");
    const auto& show=Field(config,"show");
    std::vector<std::string> order;
    if(show.is_array())for(const auto& entry:show){
        auto key=String(entry);
        if(key=="3p"||key=="antigravity-claude")key="ag-claude";
        if(std::find(order.begin(),order.end(),key)==order.end())order.push_back(key);
    }
    if(!show.is_array())for(const auto& group:groups)order.emplace_back(group.key);
    const double now=Now();
    bool allDemo=true;
    for(const auto& key:order)for(const auto& group:groups){
        if(key!=group.key)continue;
        const auto& data=key=="codex"?codex:key=="claude"?claude:gemini;
        for(bool week:{false,true}){
            Item item;
            item.label=std::wstring(group.label)+(week?L" 周":L" 5h");
            item.id=std::wstring(key.begin(),key.end())+(week?L"-weekly":L"-5h");
            item.color=group.color;item.demo=Field(data,"source")=="demo";
            if(key=="gemini"||key=="ag-claude")ReadBucket(item,data,key=="gemini",week,now);
            else {
                const auto& window=Field(data,week?(key=="codex"?"weekly":"seven_day"):"five_hour");
                auto reset=Number(Field(window,"resets_at"));
                if(auto used=Number(Field(window,"used_percentage")))item.pct=reset&&*reset<now?100.:std::max(0.,100.-*used);
                item.sub=Countdown(reset,now);
            }
            if(item.pct){result.live=true;allDemo=allDemo&&item.demo;}
            result.items.push_back(std::move(item));
        }
    }
    result.demo=result.live&&allDemo;
    return result;
}
}
