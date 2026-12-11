#include "platform/windows/agent_quota/agent_quota_cache.h"
#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#include <wincred.h>
#include <winhttp.h>
#include <algorithm>
#include <fstream>
#include <memory>

namespace lume::agent_quota {
namespace {
using Internet=std::unique_ptr<void,decltype(&WinHttpCloseHandle)>;
struct Handle {
    HANDLE h=nullptr;
    ~Handle(){if(h&&h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
    void Close(){if(h){CloseHandle(h);h=nullptr;}}
};
constexpr char Meta[]=R"({"metadata":{"ideName":"antigravity","extensionName":"antigravity","locale":"en","ideVersion":"unknown"}})";
constexpr wchar_t Rpc[]=L"/exa.language_server_pb.LanguageServerService/RetrieveUserQuotaSummary";
constexpr size_t MaxBody=1024*1024;
bool HeaderValue(const std::string& value){
    return !value.empty()&&value.size()<=8192&&std::all_of(value.begin(),value.end(),[](unsigned char c){return c>=33&&c<=126;});
}
std::wstring Wide(const std::string& ascii){return {ascii.begin(),ascii.end()};}
Json Request(const wchar_t* host,const wchar_t* path,const wchar_t* agent,const std::wstring& headers,INTERNET_PORT localPort=0,bool secure=true){
    Internet session(WinHttpOpen(agent,localPort?WINHTTP_ACCESS_TYPE_NO_PROXY:WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                 nullptr,nullptr,0),WinHttpCloseHandle);
    const int timeout=localPort?2000:5000;
    if(!session||!WinHttpSetTimeouts(session.get(),timeout,timeout,timeout,timeout))return {};
    if(localPort&&secure){
        DWORD protocol=WINHTTP_PROTOCOL_FLAG_HTTP2;
        WinHttpSetOption(session.get(),WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL,&protocol,sizeof protocol);
    }
    Internet connection(WinHttpConnect(session.get(),localPort?L"127.0.0.1":host,localPort?localPort:INTERNET_DEFAULT_HTTPS_PORT,0),WinHttpCloseHandle);
    if(!connection)return {};
    const DWORD requestFlags=(!localPort||secure)?WINHTTP_FLAG_SECURE:0;
    Internet request(WinHttpOpenRequest(connection.get(),localPort?L"POST":L"GET",path,nullptr,nullptr,nullptr,requestFlags),WinHttpCloseHandle);
    DWORD redirect=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    if(!request||!WinHttpSetOption(request.get(),WINHTTP_OPTION_REDIRECT_POLICY,&redirect,sizeof redirect))return {};
    if(localPort&&secure){
        DWORD flags=SECURITY_FLAG_IGNORE_UNKNOWN_CA|SECURITY_FLAG_IGNORE_CERT_CN_INVALID|SECURITY_FLAG_IGNORE_CERT_DATE_INVALID;
        if(!WinHttpSetOption(request.get(),WINHTTP_OPTION_SECURITY_FLAGS,&flags,sizeof flags))return {};
    }
    const DWORD bytes=localPort?sizeof(Meta)-1:0;
    if(!WinHttpSendRequest(request.get(),headers.c_str(),static_cast<DWORD>(headers.size()),localPort?const_cast<char*>(Meta):nullptr,bytes,bytes,0)
        ||!WinHttpReceiveResponse(request.get(),nullptr))return {};
    DWORD status=0,length=sizeof status;
    if(!WinHttpQueryHeaders(request.get(),WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&status,&length,nullptr)||status!=200)return {};
    std::string body;
    char buffer[8192];DWORD count=0;
    while(WinHttpReadData(request.get(),buffer,sizeof buffer,&count)){
        if(!count)return Json::parse(body,nullptr,false);
        if(body.size()+count>MaxBody)break;
        body.append(buffer,count);
    }
    return {};
}
std::string TokenField(const Json& tokens,const char* snake,const char* camel){
    auto text=String(Field(tokens,snake));
    return text.empty()?String(Field(tokens,camel)):text;
}
Json CodexTokens(const std::filesystem::path& profile){
    auto tokens=Field(ReadJson(profile/".codex"/"auth.json"),"tokens");
    if(HeaderValue(TokenField(tokens,"access_token","accessToken")))return tokens;
    DWORD count=0;PCREDENTIALW* records=nullptr;
    if(!CredEnumerateW(L"Codex Auth*",0,&count,&records))return {};
    std::unique_ptr<void,decltype(&CredFree)> release(records,CredFree);
    for(DWORD i=0;i<count;++i){
        const auto& credential=*records[i];
        auto data=credential.CredentialBlob;
        auto size=credential.CredentialBlobSize;
        if(!data||size<2)continue;
        Json payload;
        if(data[1]==0&&size%2==0){
            std::wstring value(size/2,L'\0');
            memcpy(value.data(),data,size);
            while(!value.empty()&&!value.back())value.pop_back();
            if(!value.empty()&&value.front()==0xFEFF)value.erase(value.begin());
            const int utf8Len=value.empty()?0:WideCharToMultiByte(CP_UTF8,0,value.data(),static_cast<int>(value.size()),nullptr,0,nullptr,nullptr);
            if(utf8Len>0){
                std::string utf8(static_cast<size_t>(utf8Len),'\0');
                WideCharToMultiByte(CP_UTF8,0,value.data(),static_cast<int>(value.size()),utf8.data(),utf8Len,nullptr,nullptr);
                payload=Json::parse(utf8,nullptr,false);
            }
        }else{
            while(size&&!data[size-1])--size;
            payload=Json::parse(data,data+size,nullptr,false);
        }
        tokens=Field(payload,"tokens");
        if(HeaderValue(TokenField(tokens,"access_token","accessToken")))return tokens;
    }
    return {};
}
Json FetchCodex(const std::filesystem::path& profile){
    auto tokens=CodexTokens(profile);
    auto token=TokenField(tokens,"access_token","accessToken"),account=TokenField(tokens,"account_id","accountId");
    if(!HeaderValue(token))return {};
    auto headers=L"Authorization: Bearer "+Wide(token)+L"\r\nAccept: application/json\r\n";
    if(HeaderValue(account))headers+=L"ChatGPT-Account-Id: "+Wide(account)+L"\r\n";
    auto data=Request(L"chatgpt.com",L"/backend-api/wham/usage",L"codex-cli",headers);
    Json result;
    for(auto key:{"primary_window","secondary_window"}){
        const auto& w=Field(Field(data,"rate_limit"),key);
        auto used=Number(Field(w,"used_percent"));
        if(!used)continue;
        auto secs=Number(Field(w,"limit_window_seconds")).value_or(0);
        auto reset=Number(Field(w,"reset_at"));
        if(!reset)if(auto after=Number(Field(w,"reset_after_seconds")))reset=Now()+*after;
        if(reset&&*reset>1e12)*reset/=1000;
        result[secs>0&&secs<=86400?"five_hour":"weekly"]={{"used_percentage",*used},{"window_seconds",secs},{"resets_at",reset?Json(*reset):Json(nullptr)}};
    }
    if(!result.is_null()){result["source"]="api";result["plan"]=Field(data,"plan_type");}
    return result;
}
Json FetchClaude(const std::filesystem::path& profile,const Json& old){
    auto auth=ReadJson(profile/".claude"/".credentials.json");
    const auto& oauth=Field(auth,"claudeAiOauth");
    auto token=String(Field(oauth,"accessToken"));
    auto expires=Number(Field(oauth,"expiresAt"));
    if(!HeaderValue(token)||(expires&&*expires<=Now()*1000))return {};
    auto data=Request(L"api.anthropic.com",L"/api/oauth/usage",L"claude-code/2.1.72",
                      L"Authorization: Bearer "+Wide(token)+L"\r\nanthropic-beta: oauth-2025-04-20\r\n");
    Json result;
    for(auto key:{"five_hour","seven_day"}){
        const auto& window=Field(data,key);
        if(auto used=Number(Field(window,"utilization"))){
            auto reset=Epoch(Field(window,"resets_at"));
            result[key]={{"used_percentage",*used},{"resets_at",reset?Json(*reset):Json(nullptr)}};
        }
    }
    if(!result.is_null()){
        for(auto key:{"five_hour","seven_day"})if(!result.contains(key))result[key]=Field(old,key);
        result["source"]="api";result["model"]=Field(old,"model");
    }
    return result;
}
// Restrict the child's inherited handles to its own standard streams.
struct Attributes {
    std::vector<unsigned char> storage;
    LPPROC_THREAD_ATTRIBUTE_LIST list=nullptr;
    bool Init(HANDLE (&handles)[3]){
        SIZE_T size=0;InitializeProcThreadAttributeList(nullptr,1,0,&size);
        storage.resize(size);
        auto p=reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        if(!InitializeProcThreadAttributeList(p,1,0,&size))return false;
        list=p;
        return UpdateProcThreadAttribute(list,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,handles,sizeof handles,nullptr,nullptr)!=FALSE;
    }
    ~Attributes(){if(list)DeleteProcThreadAttributeList(list);}
};
Json Curl(unsigned port,const std::string& token){
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    Handle input,writer,output,reader,errors;
    if(!CreatePipe(&input.h,&writer.h,&sa,16384)||!CreatePipe(&reader.h,&output.h,&sa,0))return {};
    errors.h=CreateFileW(L"NUL",GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr);
    if(errors.h==INVALID_HANDLE_VALUE)return {};
    HANDLE inherited[]={input.h,output.h,errors.h};
    Attributes attributes;
    if(!attributes.Init(inherited))return {};
    wchar_t system[MAX_PATH]{};
    const auto n=GetSystemDirectoryW(system,MAX_PATH);
    if(!n||n>=MAX_PATH)return {};
    auto exe=std::wstring(system)+L"\\curl.exe";
    auto body=Wide(Meta);
    for(size_t pos=0;(pos=body.find(L'"',pos))!=std::wstring::npos;pos+=2)body.insert(pos,1,L'\\');
    auto cmd=L"\""+exe+L"\" -q -fsS --noproxy * --http2-prior-knowledge --max-time 5 -X POST -H @- --data-binary \""+body+
             L"\" http://127.0.0.1:"+std::to_wstring(port)+Rpc;
    STARTUPINFOEXW si{};si.StartupInfo.cb=sizeof(si);si.StartupInfo.dwFlags=STARTF_USESTDHANDLES;
    si.StartupInfo.hStdInput=input.h;si.StartupInfo.hStdOutput=output.h;si.StartupInfo.hStdError=errors.h;si.lpAttributeList=attributes.list;
    PROCESS_INFORMATION pi{};
    if(!CreateProcessW(exe.c_str(),cmd.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW|EXTENDED_STARTUPINFO_PRESENT,nullptr,nullptr,&si.StartupInfo,&pi))return {};
    Handle process{pi.hProcess},thread{pi.hThread};
    input.Close();output.Close();
    auto headers="Content-Type: application/json\r\nConnect-Protocol-Version: 1\r\nX-Codeium-Csrf-Token: "+token+"\r\n";
    DWORD count=0;
    bool ok=WriteFile(writer.h,headers.data(),static_cast<DWORD>(headers.size()),&count,nullptr)&&count==headers.size();
    writer.Close();
    std::string response;char buffer[8192];
    while(ok&&ReadFile(reader.h,buffer,sizeof buffer,&count,nullptr)&&count){
        ok=response.size()+count<=MaxBody;
        if(ok)response.append(buffer,count);
    }
    reader.Close();
    DWORD code=1;
    if(WaitForSingleObject(process.h,6000)!=WAIT_OBJECT_0||!GetExitCodeProcess(process.h,&code)||code||!ok)return {};
    return Json::parse(response,nullptr,false);
}
Json Buckets(const Json& data){
    Json quota;
    for(const auto& group:Field(Field(data,"response"),"groups")){
        for(const auto& b:Field(group,"buckets")){
            auto id=String(Field(b,"bucketId"));if(id.empty())id=String(Field(b,"bucket_id"));
            if(id.empty())continue;
            auto fraction=Number(Field(b,"remainingFraction"));if(!fraction)fraction=Number(Field(b,"remaining_fraction"));
            auto reset=String(Field(b,"resetTime"));if(reset.empty())reset=String(Field(b,"reset_time"));
            auto epoch=Epoch(reset);
            Json& item=quota[id];
            item["remaining_fraction"]=fraction.value_or(epoch&&*epoch>0?0.:1.);
            if(epoch)item["reset_epoch"]=*epoch;
            if(!reset.empty())item["reset_time"]=reset;
        }
    }
    return quota;
}
std::vector<INTERNET_PORT> ListeningPorts(DWORD pid){
    std::vector<INTERNET_PORT> ports;
    ULONG size=0;
    if(GetExtendedTcpTable(nullptr,&size,FALSE,AF_INET,TCP_TABLE_OWNER_PID_LISTENER,0)!=ERROR_INSUFFICIENT_BUFFER||!size)return ports;
    std::vector<unsigned char> buffer(size);
    if(GetExtendedTcpTable(buffer.data(),&size,FALSE,AF_INET,TCP_TABLE_OWNER_PID_LISTENER,0)!=NO_ERROR)return ports;
    const auto* table=reinterpret_cast<const MIB_TCPTABLE_OWNER_PID*>(buffer.data());
    for(DWORD i=0;i<table->dwNumEntries;++i){
        const auto& row=table->table[i];
        if(row.dwOwningPid!=pid)continue;
        const auto port=static_cast<INTERNET_PORT>(((row.dwLocalPort&0xffu)<<8)|((row.dwLocalPort>>8)&0xffu));
        if(port&&std::find(ports.begin(),ports.end(),port)==ports.end())ports.push_back(port);
    }
    return ports;
}
Json FetchGemini(const std::filesystem::path& profile,const Json& old,const std::function<bool()>& active){
    const auto dir=profile/".gemini"/"antigravity"/"daemon";
    using Hub=std::pair<std::filesystem::file_time_type,std::filesystem::path>;
    std::vector<Hub> hubs;std::error_code error;
    for(std::filesystem::directory_iterator it(dir,error),end;!error&&it!=end;it.increment(error)){
        const auto name=it->path().filename().wstring();
        if(name.size()<10||name.compare(0,4,L"hub_")||name.substr(name.size()-5)!=L".json")continue;
        auto time=it->last_write_time(error);if(!error)hubs.emplace_back(time,it->path());
    }
    std::sort(hubs.rbegin(),hubs.rend());
    for(const auto& hub:hubs){
        if(!active())break;
        auto wide=hub.second.stem().wstring().substr(4);
        if(wide.empty()||wide.size()>5||wide.find_first_not_of(L"0123456789")!=wide.npos)continue;
        auto port=std::stoul(wide);
        auto data=ReadJson(hub.second);
        auto pid=Number(Field(data,"pid"));auto token=String(Field(data,"csrfToken"));
        if(!port||port>65535||!pid||*pid<1||*pid>MAXDWORD||!HeaderValue(token))continue;
        const auto ownerPid=static_cast<DWORD>(*pid);
        Handle process{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,ownerPid)};
        DWORD code=0;
        if(!process.h||!GetExitCodeProcess(process.h,&code)||code!=STILL_ACTIVE)continue;
        const auto headers=L"Content-Type: application/json\r\nConnect-Protocol-Version: 1\r\nX-Codeium-Csrf-Token: "+Wide(token)+L"\r\n";
        const auto primaryPort=static_cast<INTERNET_PORT>(port);
        auto quota=Buckets(Request(nullptr,Rpc,L"agent-widget",headers,primaryPort,false));
        if(quota.empty()&&active())quota=Buckets(Request(nullptr,Rpc,L"agent-widget",headers,primaryPort,true));
        if(quota.empty()&&active()){
            for(const auto sibling:ListeningPorts(ownerPid)){
                if(!active()||sibling==primaryPort)continue;
                quota=Buckets(Request(nullptr,Rpc,L"agent-widget",headers,sibling,true));
                if(!quota.empty())break;
                if(active())quota=Buckets(Request(nullptr,Rpc,L"agent-widget",headers,sibling,false));
                if(!quota.empty())break;
            }
        }
        if(quota.empty()&&active())quota=Buckets(Curl(port,token));
        if(!quota.empty())return {{"quota",std::move(quota)},{"model",Field(old,"model")},{"source","local"}};
    }
    return {};
}
void Save(const std::filesystem::path& path,const Json& data){
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(),ec);
    if(ec)return;
    const auto tmp=path.wstring()+L"."+std::to_wstring(GetCurrentProcessId())+L".tmp";
    std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
    out<<data.dump();out.close();
    if(!out||!MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))DeleteFileW(tmp.c_str());
}
}
void FetchQuotas(const std::filesystem::path& profile,bool force,const std::function<bool()>& active){
    for(const std::string provider:{"gemini","codex","claude"}){
        if(!active())return;
        const auto path=profile/".agent-widget"/(provider+".json");
        auto old=ReadJson(path);
        if(Field(old,"source")=="demo"||(!force&&Now()-Number(Field(old,"updated")).value_or(0)<55))continue;
        auto data=provider=="gemini"?FetchGemini(profile,old,active):provider=="codex"?FetchCodex(profile):FetchClaude(profile,old);
        if(data.is_object()&&active()&&Field(ReadJson(path),"source")!="demo"){
            data["updated"]=static_cast<long long>(Now());
            Save(path,data);
        }
    }
}
}
