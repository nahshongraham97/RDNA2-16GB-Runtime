#include "server-auto-ssd.h"
#include <iostream>
using namespace server_auto_ssd;
static int checked=0;
#define CHECK(x) do { ++checked;if(!(x))throw std::runtime_error("check failed: " #x); }while(false)
static void write_json(const fs::path &p,const json &j){std::ofstream f(p,std::ios::binary);f<<j.dump();if(!f)throw std::runtime_error("test JSON write failed");}
static void bytes(const fs::path &p,const std::string&s){std::ofstream f(p,std::ios::binary|std::ios::trunc);f<<s;if(!f)throw std::runtime_error("test payload write failed");}
int main(int argc,char **argv) {
 try {
  if(argc!=3)throw std::runtime_error("expected preview policy and D test dir");
  const auto preview=read_json(fs::u8path(argv[1]));const fs::path base=fs::u8path(argv[2]);fs::create_directories(base);const auto data=base/"cache";fs::create_directories(data);
  auto policy_json=preview;policy_json["cache_dir"]=canonical(data.u8string());
  for(auto &entry:policy_json.at("entries")){
   const auto model_dir=data/"models"/digest(entry.at("model_id").get<std::string>());fs::create_directories(model_dir);
   entry["cache_dir"]=canonical(model_dir.u8string());
  }
  const auto policy_path=base/"policy.json";write_json(policy_path,policy_json);
  CHECK(!admit(0,UINT64_MAX));CHECK(!admit(max_file_limit+1,UINT64_MAX));CHECK(admit(64,stream_workspace+ram_reserve));CHECK(!admit(64,stream_workspace+ram_reserve-1));
  CHECK(admit(64,2304ull*1024*1024)); // Observed 2.25 GiB free-RAM case must remain cache-eligible.
  CHECK(admit(max_file_limit,stream_workspace+ram_reserve,process_ram_limit-stream_workspace));CHECK(!admit(max_file_limit,stream_workspace+ram_reserve,process_ram_limit-stream_workspace+1));
  CHECK(uncached_tokens(100000,28704)==71296);CHECK(uncached_tokens(200000,28704)==171296);CHECK(uncached_tokens(200000,0)==200000);
  CHECK(!exact_prefix(24575,24576,24575));CHECK(!exact_prefix(24576,24576,24576));CHECK(exact_prefix(24577,24576,24576));CHECK(!exact_prefix(25000,24576,24575));
  CHECK(should_split(true,24576,24576));CHECK(!should_split(false,24576,24576));CHECK(!should_split(true,24575,24576));
  size_t reached=24499;while(reached<25000){++reached;if(should_split(true,reached,24576))break;}CHECK(reached==24576);
  CHECK(can_restore(true,false,false,false,false,0,0,0));CHECK(can_restore(true,true,true,true,false,0,0,0));CHECK(!can_restore(true,true,false,true,false,0,0,0));
  CHECK(!can_restore(true,true,true,false,false,0,0,0));CHECK(!can_restore(true,true,true,true,true,0,0,0));CHECK(can_restore(true,true,true,true,false,1,0,0));
  CHECK(!can_restore(true,true,true,true,false,0,1,0));CHECK(!can_restore(true,true,true,true,false,0,0,1));CHECK(!can_restore(false,false,false,false,false,0,0,0));
  std::string reason;policy admitted;
  for(const auto &e:policy_json.at("entries")){
   const auto &id=e.at("identity");for(const auto&kv:id.at("env").items())_putenv_s(kv.key().c_str(),kv.value().get<std::string>().c_str());_putenv_s("MSTY_AUTO_SSD_CACHE_DISABLED","");
   auto resolver=[&](const std::string&name){for(const auto&f:id.at("runtime_files"))if(f.at("name")==name)return f.at("path").get<std::string>();throw std::runtime_error("unexpected module name");};
   const auto model=id.at("model").at("path").get<std::string>();const auto mm=id.at("mmproj").is_null()?std::string():id.at("mmproj").at("path").get<std::string>();
   policy good;const bool configured=good.configure(policy_path.u8string(),model,mm,id.at("config"),id.value("templates",json::object()),reason,resolver);if(!configured)std::cerr<<"CONFIG_REASON="<<reason<<" MODEL="<<model<<"\n";CHECK(configured);CHECK(good.enabled);
   auto wrong_config=id.at("config");wrong_config["n_ctx"]=32;policy bad;CHECK(!bad.configure(policy_path.u8string(),model,mm,wrong_config,id.value("templates",json::object()),reason,resolver));
    _putenv_s("MSTY_AUTO_SSD_CACHE_DISABLED","1");CHECK(bad.configure(policy_path.u8string(),model,mm,id.at("config"),id.value("templates",json::object()),reason,resolver));CHECK(bad.enabled);_putenv_s("MSTY_AUTO_SSD_CACHE_DISABLED","");
   admitted=std::move(good);
  }
  CHECK(admitted.enabled);CHECK(!allowed_model("Impish_QWEN_7B-1M.i1-Q4_K_S.gguf"));
  const std::string prefix(64,'a'),toolhash(64,'b');int called=0;
  CHECK(!admitted.publish(max_file_limit+1,prefix,27013,toolhash,[&](const fs::path&){++called;return size_t(0);},reason));CHECK(called==0);
  {lock held(admitted.dir/"auto-v3.lock");CHECK(bool(held));lock competing(admitted.dir/"auto-v3.lock");CHECK(!bool(competing));CHECK(!admitted.publish(64,prefix,27013,toolhash,[&](const fs::path&){++called;return size_t(0);},reason));CHECK(called==0);}
  CHECK(admitted.publish(64,prefix,27013,toolhash,[&](const fs::path&p){bytes(p,std::string(64,'x'));return size_t(64);},reason));
  json meta;CHECK(admitted.cached_metadata(meta,reason));CHECK(meta.at("tokens")==27013);CHECK(meta.at("fingerprint")==admitted.fingerprint);
  const auto old_state=admitted.state,old_manifest=admitted.manifest;const auto old_hash=sha_file(old_state);const auto original_meta=read_json(old_manifest);
  // Payload corruption is rejected before any native state parser can be called.
  bytes(old_state,std::string(64,'z'));CHECK(!admitted.cached_metadata(meta,reason));bytes(old_state,std::string(64,'x'));CHECK(admitted.cached_metadata(meta,reason));
  auto invalid=original_meta;invalid["fingerprint"]=std::string(64,'0');write_json(old_manifest,invalid);CHECK(!admitted.cached_metadata(meta,reason));write_json(old_manifest,original_meta);
  invalid=original_meta;invalid["state_file"]="../manual-slot-cache.bin";write_json(old_manifest,invalid);CHECK(!admitted.cached_metadata(meta,reason));write_json(old_manifest,original_meta);
  invalid=original_meta;invalid["state_bytes"]=max_file_limit+1;write_json(old_manifest,invalid);CHECK(!admitted.cached_metadata(meta,reason));write_json(old_manifest,original_meta);
  // Failed save retains the complete committed generation and manifest.
  CHECK(!admitted.publish(64,prefix,27013,toolhash,[&](const fs::path&p){bytes(p,"partial");return size_t(0);},reason));CHECK(sha_file(old_state)==old_hash);CHECK(read_json(old_manifest)==original_meta);
  const auto fail_target=data/"blocked-manifest";fs::create_directories(fail_target);admitted.manifest=fail_target;
  CHECK(!admitted.publish(64,prefix,27013,toolhash,[&](const fs::path&p){bytes(p,std::string(64,'y'));return size_t(64);},reason));CHECK(fs::exists(old_state));CHECK(read_json(old_manifest)==original_meta);admitted.manifest=old_manifest;
  const auto manual=data/"manual-slot-cache-pilot.bin";bytes(manual,"preserve manual pilot");
  CHECK(admitted.publish(64,prefix,27013,toolhash,[&](const fs::path&p){bytes(p,std::string(64,'w'));return size_t(64);},reason));CHECK(!fs::exists(old_state));CHECK(fs::exists(admitted.state));CHECK(sha_file(manual)==digest("preserve manual pilot"));
  admitted.max_model=1;called=0;CHECK(!admitted.publish(64,prefix,27013,toolhash,[&](const fs::path&){++called;return size_t(64);},reason));CHECK(called==0);
  CHECK(should_split(true,27013,27013));CHECK(!should_split(true,27012,27013));
  CHECK(safe_lcp_keep(27013,40000,128,true)==27008);CHECK(safe_lcp_keep(27013,40000,1,true)==27013);
  CHECK(safe_lcp_keep(27013,40000,128,false)==0);CHECK(safe_lcp_keep(27013,40000,0,true)==0);
  CHECK(safe_lcp_keep(27013,40000,256,true)==0);CHECK(safe_lcp_keep(1,1,1,true)==0);
  CHECK(allowed_kind("setup"));CHECK(allowed_kind("turn"));CHECK(allowed_kind("tools_append"));
  int kinds=3;for(int k=4096;k<=9*4096;k+=4096){CHECK(allowed_kind("checkpoint_"+std::to_string(k)));++kinds;}CHECK(kinds==12);
  CHECK(!allowed_kind("checkpoint_0"));CHECK(!allowed_kind("checkpoint_128"));CHECK(!allowed_kind("checkpoint_40960"));CHECK(!allowed_kind("../setup"));
  admitted.max_model=max_model_limit;CHECK(admitted.cached_metadata(meta,reason,std::string(64,'c')));
  CHECK(meta.at("tool_schema_sha256")==toolhash);CHECK(meta.at("prefix_mode")=="incremental_pre_prompt_v1");
  const auto saved_setup=admitted.state;admitted.select_kind("tools_append");
  CHECK(admitted.publish(64,prefix,26991,toolhash,[&](const fs::path&p){bytes(p,std::string(64,'q'));return size_t(64);},reason));
  CHECK(admitted.cached_metadata(meta,reason));CHECK(meta.at("kind")=="tools_append");CHECK(meta.at("tokens")==26991);CHECK(fs::exists(saved_setup));
  admitted.select_kind("setup");CHECK(admitted.cached_metadata(meta,reason));CHECK(meta.at("tokens")==27013);
  std::cout<<"ASSERTIONS_PASSED="<<checked<<"\nPOLICY_IDENTITIES_VERIFIED="<<policy_json.at("entries").size()<<" (injected module lookup; no GPU/model calls)\n";return 0;
 }catch(const std::exception&e){std::cerr<<"FAIL after "<<checked<<": "<<e.what()<<"\n";return 1;}
}
