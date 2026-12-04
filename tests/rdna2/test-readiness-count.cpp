#include "server-auto-ssd-readiness.h"
#include <iostream>
using namespace server_auto_ssd_readiness;
static int checks=0;
#define CHECK(x) do {++checks;if(!(x))throw std::runtime_error("check failed: " #x);}while(false)
int main(int argc,char **argv) {
 try {
    if(argc!=2)throw std::runtime_error("synthetic policy fixture path required");
    const auto policy=server_auto_ssd::read_json(std::filesystem::u8path(argv[1]));
    for(const auto & entry:policy.at("entries"))CHECK(policy_admits(policy,entry.at("model_id").get<std::string>()));
    CHECK(!policy_admits(policy,"not-approved.gguf"));
    auto bad=policy;bad["schema"]=2;CHECK(!policy_admits(bad,policy.at("entries")[0].at("model_id")));
    bad=policy;bad["entries"][1]=bad["entries"][0];CHECK(!policy_admits(bad,policy.at("entries")[0].at("model_id")));
    bad=policy;bad["entries"].erase(1);CHECK(!policy_admits(bad,policy.at("entries")[0].at("model_id")));
    auto six=policy;six["entries"].erase(six["entries"].begin());
    for(const auto&e:six["entries"])CHECK(policy_admits(six,e.at("model_id").get<std::string>()));
    CHECK(!policy_admits(six,"glm-4-9b-chat-1m-Q4_K_M.gguf"));
    for(size_t missing=1;missing<7;++missing){auto wrong=policy;wrong["entries"].erase(wrong["entries"].begin()+missing);for(const auto&e:policy["entries"])CHECK(!policy_admits(wrong,e.at("model_id").get<std::string>()));}
    for(size_t count=0;count<=9;++count){if(count==6||count==7)continue;auto wrong=policy;wrong["entries"]=server_auto_ssd::json::array();for(size_t i=0;i<count;++i)wrong["entries"].push_back(policy["entries"][i%7]);CHECK(!policy_admits(wrong,policy["entries"][1]["model_id"]));}
    auto unknown=six;unknown["entries"][0]["model_id"]="unknown.gguf";CHECK(!policy_admits(unknown,six["entries"][1]["model_id"]));
    auto duplicate=six;duplicate["entries"][1]=duplicate["entries"][0];CHECK(!policy_admits(duplicate,six["entries"][1]["model_id"]));
    auto object_entries=policy;object_entries["entries"]=server_auto_ssd::json::object();CHECK(!policy_admits(object_entries,policy["entries"][1]["model_id"]));
    for(const char * path:{"/completion","/completions","/v1/completions","/chat/completions","/v1/chat/completions"})CHECK(completion_path(path));
    for(const char * path:{"/embeddings","/v1/embeddings","/props","/models/load","/slots","/v1/chat/completions/other"})CHECK(!completion_path(path));
    _putenv_s("MSTY_AUTO_SSD_CACHE_POLICY",argv[1]);_putenv_s("MSTY_AUTO_SSD_CACHE_DISABLED","");
    const std::string name=policy.at("entries")[0].at("model_id");
    CHECK(enabled_for(name));_putenv_s("MSTY_AUTO_SSD_CACHE_DISABLED","1");CHECK(!enabled_for(name));
    _putenv_s("MSTY_AUTO_SSD_CACHE_DISABLED","");_putenv_s("MSTY_AUTO_SSD_CACHE_POLICY","");CHECK(!enabled_for(name));
    registry state;int64_t now=100;int sleeps=0;
    auto clock=[&](){return now;};auto sleep=[&](int64_t ms){CHECK(ms>0 && ms<=25);now+=ms;++sleeps;};
    state.loaded(name,1234,now);const auto cold=state.get(name,1234);CHECK(cold.deadline==2100 && cold.generation!=0);
    auto available=[&](){return state.current(name,cold);};
    CHECK(wait_until(cold,clock,sleep,[](){return false;},available)==outcome::ready);
    CHECK(now==2100 && sleeps==80);
    sleeps=0;CHECK(wait_until(cold,clock,sleep,[](){return false;},available)==outcome::ready);CHECK(sleeps==0);
    state.loaded(name,1234,now);auto next=state.get(name,1234);CHECK(next.generation!=cold.generation);
    now+=1000;const auto overlap=state.fallback(name,1234,now);CHECK(overlap.deadline==next.deadline && overlap.generation==next.generation);
    sleeps=0;CHECK(wait_until(overlap,clock,sleep,[](){return false;},[&](){return state.current(name,overlap);})==outcome::ready);CHECK(sleeps==40);
    state.loaded(name,1234,now);const auto cancel=state.get(name,1234);const auto cancel_at=now+775;
    CHECK(wait_until(cancel,clock,sleep,[&](){return now>=cancel_at;},[](){return true;})==outcome::cancelled);CHECK(now==cancel_at);
    state.loaded(name,1234,now);const auto stopped=state.get(name,1234);const auto stop_at=now+500;
    CHECK(wait_until(stopped,clock,sleep,[](){return false;},[&](){return now<stop_at;})==outcome::unavailable);CHECK(now==stop_at);
    state.unloaded(name);CHECK(!state.current(name,stopped));CHECK(state.get(name,1234).generation==0);
    state.loaded(name,1234,now);const auto reused_port=state.get(name,1234);CHECK(reused_port.generation!=stopped.generation);
    state.loaded(name,5678,now);CHECK(!state.current(name,reused_port));CHECK(state.get(name,1234).generation==0);
    const auto fallback=state.fallback(name,9012,now);CHECK(fallback.port==9012 && fallback.deadline==now+2000);
    const auto repeated=state.fallback(name,9012,now+1000);CHECK(repeated.generation==fallback.generation && repeated.deadline==fallback.deadline);
    // Callback reacquires registry mutex: no readiness mutex can be held by wait.
    now=fallback.deadline-25;CHECK(wait_until(fallback,clock,sleep,[](){return false;},[&](){return state.current(name,fallback);})==outcome::ready);
    CHECK(server_auto_ssd::ram_reserve==2560ull*1024*1024);
    CHECK(server_auto_ssd::admit(1024*1024,server_auto_ssd::ram_reserve+server_auto_ssd::stream_workspace));
    CHECK(!server_auto_ssd::admit(1024*1024,server_auto_ssd::ram_reserve+server_auto_ssd::stream_workspace-1));
    constexpr uint64_t payload=512ull*1024*1024;
    const auto before=server_auto_ssd::ram_reserve+server_auto_ssd::stream_workspace;
    CHECK(server_auto_ssd::admit(payload,before));
    CHECK(!server_auto_ssd::admit(payload,before-server_auto_ssd::stream_workspace));
    CHECK(server_auto_ssd::post_save_admit(before-server_auto_ssd::stream_workspace));
    CHECK(!server_auto_ssd::post_save_admit(server_auto_ssd::ram_reserve-1));
    CHECK(server_auto_ssd::saved_size_matches(payload,payload,payload+8));
    CHECK(!server_auto_ssd::saved_size_matches(payload-1,payload,payload+8));
    CHECK(!server_auto_ssd::saved_size_matches(payload,payload,payload-1));
    CHECK(!server_auto_ssd::saved_size_matches(server_auto_ssd::max_file_limit+1,server_auto_ssd::max_file_limit+1,server_auto_ssd::max_file_limit+1));
    std::cout<<"READINESS_ASSERTIONS_PASSED="<<checks<<"\n";
    return 0;
 }catch(const std::exception & e){std::cerr<<e.what()<<"\n";return 1;}
}
