// Real D-only CPU storage transactions; no model weights, app state or GPU.
#include "server-auto-ssd.h"
#include <cstdio>

using namespace server_auto_ssd;
static unsigned checks=0;
#define CHECK(value) do { ++checks; if(!(value)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#value);throw std::runtime_error("publisher assertion failed"); } } while(0)

static std::string read_bytes(const fs::path &path) {
 std::ifstream in(path,std::ios::binary);return {std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>()};
}
int main() {
#if !defined(_WIN32)
 return 77;
#else
 const auto cwd=fs::absolute(fs::current_path());
 if(cwd.root_name()!=L"D:"){std::fputs("fixture must be on D:\n",stderr);return 1;}
 const auto fixture=cwd/("auto-ssd-stream-fixture-"+publication_nonce());
 try {
  CHECK(!fs::exists(fixture));CHECK(fs::create_directory(fixture));
  policy cache;cache.enabled=true;cache.dir=cache_io_path(fixture);cache.storage_profile_root=cache.dir;
  cache.model_id="cpu-fixture.gguf";cache.fingerprint=digest("cpu-fixture-identity");cache.select_kind("setup");
  const auto prefix=digest("prefix"),tools=digest("tools");
  std::vector<unsigned char> data(256*1024);
  for(size_t i=0;i<data.size();++i)data[i]=static_cast<unsigned char>((i*37+i/17)%251);
  const json frames={{"target_bytes",data.size()},{"checkpoint_bytes",0},{"draft_bytes",0},{"spec_bytes",0},{"has_spec",false}};
  auto save=[&](llama_storage::stream_writer &writer){writer.append(data.data(),data.size());return data.size();};
  std::string reason;
  CHECK(cache.publish_stream(data.size(),frames,prefix,100,tools,save,reason));
  CHECK(reason=="saved");CHECK(fs::exists(cache.state));
  const auto first_state=cache.state;const auto first_pointer=read_bytes(cache.manifest);
  json metadata;CHECK(cache.cached_metadata(metadata,reason));
  CHECK(metadata.at("schema")==4);CHECK(!metadata.contains("state_sha256"));
  CHECK(metadata.at("frames")==frames);CHECK(cache.framed_state && cache.storage_reader);
  CHECK(!metadata.contains("metadata_prefetch")); // Existing manifests stay valid.
  std::vector<unsigned char> actual(data.size());cache.storage_reader->read_at(0,actual.data(),actual.size());CHECK(actual==data);
  CHECK(cache.storage_status().at("stage_intervals_overlap")==true);

  auto throwing=[&](llama_storage::stream_writer &writer)->size_t {writer.append(data.data(),65536);throw std::runtime_error("injected producer failure");};
  CHECK(!cache.publish_stream(data.size(),frames,prefix,100,tools,throwing,reason));
  CHECK(read_bytes(cache.manifest)==first_pointer);CHECK(fs::exists(first_state));
  auto wrong_count=[&](llama_storage::stream_writer &writer){writer.append(data.data(),data.size());return data.size()-1;};
  CHECK(!cache.publish_stream(data.size(),frames,prefix,100,tools,wrong_count,reason));
  CHECK(read_bytes(cache.manifest)==first_pointer);CHECK(fs::exists(first_state));
  auto mismatched_frames=frames;mismatched_frames["checkpoint_bytes"]=1;
  CHECK(!cache.publish_stream(data.size(),mismatched_frames,prefix,100,tools,save,reason));
  CHECK(read_bytes(cache.manifest)==first_pointer);
  CHECK(!cache.publish_stream(data.size(),frames,prefix,10,digest("different-tools"),save,reason));
  CHECK(reason.find("retained larger")!=std::string::npos);CHECK(read_bytes(cache.manifest)==first_pointer);

  cache.storage_reader.reset();
  auto appendix_frames=frames;appendix_frames["target_bytes"]=data.size()-12;appendix_frames["checkpoint_bytes"]=12;
  const json hints=json::array({{data.size()-12,12}});
  CHECK(cache.publish_stream(data.size(),appendix_frames,digest("larger-prefix"),101,tools,save,reason,hints));
  CHECK(cache.state!=first_state);CHECK(!fs::exists(first_state));
  CHECK(cache.cached_metadata(metadata,reason));CHECK(metadata.at("metadata_prefetch")==hints);cache.storage_reader.reset();
  // Unknown lock bytes must be preserved; CREATE_NEW never opens/truncates it.
  const auto lock_path=cache.dir/"auto-v3.lock";
  {std::ofstream out(lock_path,std::ios::binary);out<<"foreign lock sentinel";}
  {server_auto_ssd::lock legacy_restore_lock(lock_path);CHECK(!legacy_restore_lock);}
  CHECK(read_bytes(lock_path)=="foreign lock sentinel");
  CHECK(!cache.publish_stream(data.size(),frames,prefix,102,tools,save,reason));
  CHECK(read_bytes(lock_path)=="foreign lock sentinel");CHECK(fs::remove(lock_path));

  // A corrupt regular manifest self-heals by preserving its exact bytes under
  // a NOreplace quarantine name, never by deleting unknown content.
  const std::string corrupt="{broken-json-but-preserve-these-bytes";
  {std::ofstream out(cache.manifest,std::ios::binary|std::ios::trunc);out<<corrupt;}
  CHECK(cache.publish_stream(data.size(),frames,prefix,103,tools,save,reason));
  CHECK(cache.cached_metadata(metadata,reason));cache.storage_reader.reset();
  unsigned quarantined=0;
  for(const auto &entry:fs::directory_iterator(cache.dir))if(entry.path().filename().u8string().find(".corrupt-")!=std::string::npos) {
   CHECK(read_bytes(entry.path())==corrupt);++quarantined;
  }
  CHECK(quarantined==1);
  CHECK(cache.storage_status().at("manifest_recovery").at("action")=="quarantined_regular_pointer");
  // Legacy verification must retain the SAME input generation through restore,
  // rather than hashing a pathname and releasing it before a second open.
  const std::string legacy_bytes="legacy transport pin fixture";
  const auto legacy_hash=digest(legacy_bytes);
  const std::string legacy_name="auto-v3-"+cache.model_slot+"-"+legacy_hash+".bin";
  const auto legacy_path=cache.dir/legacy_name;
  {std::ofstream out(legacy_path,std::ios::binary);out<<legacy_bytes;}
  json legacy={{"schema",3},{"prefix_mode",prefix_mode},{"kind",cache.kind},{"model_id",cache.model_id},
   {"fingerprint",cache.fingerprint},{"tokens",100},{"state_file",legacy_name},{"state_bytes",legacy_bytes.size()},{"state_sha256",legacy_hash}};
  {std::ofstream out(cache.manifest,std::ios::binary|std::ios::trunc);out<<legacy.dump();}
  cache.select_kind("setup");CHECK(cache.cached_metadata(metadata,reason));CHECK(bool(cache.legacy_reader_pin));
  HANDLE denied=CreateFileW(legacy_path.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
   nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
  CHECK(denied==INVALID_HANDLE_VALUE);
  CHECK(!MoveFileExW(legacy_path.c_str(),(cache.dir/"must-not-replace.bin").c_str(),0));
  CHECK(fs::exists(legacy_path));
  cache.legacy_reader_pin.reset();
  HANDLE allowed=CreateFileW(legacy_path.c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
   nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
  CHECK(allowed!=INVALID_HANDLE_VALUE);CloseHandle(allowed);
  // Owned fixture cleanup only after all held IO/readers/locks have closed.
  CHECK(fixture.parent_path()==cwd);fs::remove_all(fixture);
  std::printf("auto SSD streaming publisher: %u checks PASS\n",checks);return 0;
 }catch(const std::exception &error){std::fprintf(stderr,"%s; fixture retained: %s\n",error.what(),fixture.u8string().c_str());return 1;}
#endif
}
